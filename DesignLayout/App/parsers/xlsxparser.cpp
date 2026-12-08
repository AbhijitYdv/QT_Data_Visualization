// Excel workbooks (.xlsx / .xlsm): reads the first sheet that has data.
//
// An .xlsx file is a zip of XML parts. We read only what a table needs:
//   xl/workbook.xml             sheet names, and the 1900 / 1904 date system
//   xl/_rels/workbook.xml.rels  which file holds which sheet
//   xl/sharedStrings.xml        text cells point into this list
//   xl/styles.xml               which number formats are dates
//   xl/worksheets/sheetN.xml    the cells
// The first non-empty row is the header row. Formulas are read as the value
// Excel last calculated. The sheet's name goes in GraphTable::section.
// Old binary .xls files are not supported (dataparser.cpp says so).

#include "formatparsers.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QSet>
#include <QTimeZone>
#include <QXmlStreamReader>

#include <cmath>

#include "miniz.h"

namespace Parsers {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("Parsers", text);
}

// Read-only view of the zip; extracts one part at a time.
class Zip
{
public:
    explicit Zip(const QByteArray &data) : m_data(data)
    {
        mz_zip_zero_struct(&m_zip);
        m_ok = mz_zip_reader_init_mem(&m_zip, m_data.constData(), size_t(m_data.size()), 0);
    }
    ~Zip()
    {
        if (m_ok)
            mz_zip_reader_end(&m_zip);
    }
    Zip(const Zip &) = delete;
    Zip &operator=(const Zip &) = delete;

    bool ok() const { return m_ok; }

    // Empty if the part doesn't exist.
    QByteArray part(const QString &name)
    {
        if (!m_ok)
            return {};
        size_t size = 0;
        void *p = mz_zip_reader_extract_file_to_heap(&m_zip, name.toUtf8().constData(), &size, 0);
        if (!p)
            return {};
        QByteArray out(static_cast<const char *>(p), qsizetype(size));
        mz_free(p);
        return out;
    }

private:
    QByteArray m_data;
    mz_zip_archive m_zip;
    bool m_ok = false;
};

struct Sheet
{
    QString name;
    QString path; // inside the zip, e.g. "xl/worksheets/sheet1.xml"
};

// "worksheets/sheet1.xml" relative to xl/, or "/xl/worksheets/sheet1.xml".
QString resolvePart(const QString &target)
{
    if (target.startsWith(u'/'))
        return target.mid(1);
    QString t = target;
    while (t.startsWith(QStringLiteral("../")))
        t = t.mid(3);
    return t.startsWith(QStringLiteral("xl/")) ? t : QStringLiteral("xl/") + t;
}

// Sheets in workbook order, plus whether dates count from 1904.
QList<Sheet> readSheets(Zip &zip, bool *date1904)
{
    QHash<QString, QString> targetOf; // relationship id -> part
    {
        QXmlStreamReader xml(zip.part(QStringLiteral("xl/_rels/workbook.xml.rels")));
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement() && xml.name() == u"Relationship")
                targetOf.insert(xml.attributes().value(QLatin1String("Id")).toString(),
                                resolvePart(xml.attributes().value(QLatin1String("Target")).toString()));
        }
    }
    QList<Sheet> sheets;
    QXmlStreamReader xml(zip.part(QStringLiteral("xl/workbook.xml")));
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        if (xml.name() == u"workbookPr") {
            const auto v = xml.attributes().value(QLatin1String("date1904"));
            *date1904 = v == u"1" || v == u"true";
        } else if (xml.name() == u"sheet") {
            const auto attrs = xml.attributes();
            QString rid;
            for (const auto &a : attrs) {
                if (a.name() == u"id") // r:id, whatever the prefix
                    rid = a.value().toString();
            }
            const QString path = targetOf.value(rid);
            if (!path.isEmpty())
                sheets.append({attrs.value(QLatin1String("name")).toString(), path});
        }
    }
    return sheets;
}

// All text inside the current element (rich text runs joined; phonetic
// guides skipped). The reader ends on the element's end tag.
QString elementText(QXmlStreamReader &xml)
{
    QString out;
    int depth = 1;
    bool skip = false;
    while (depth > 0 && !xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            ++depth;
            if (xml.name() == u"rPh")
                skip = true;
        } else if (xml.isEndElement()) {
            --depth;
            if (xml.name() == u"rPh")
                skip = false;
        } else if (xml.isCharacters() && !skip) {
            out += xml.text();
        }
    }
    return out;
}

QStringList readSharedStrings(Zip &zip)
{
    QStringList out;
    QXmlStreamReader xml(zip.part(QStringLiteral("xl/sharedStrings.xml")));
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == u"si")
            out << elementText(xml);
    }
    return out;
}

// Built-in Excel number formats that show a date or time.
bool isBuiltInDateFormat(int id)
{
    return (id >= 14 && id <= 22) || (id >= 27 && id <= 36) || (id >= 45 && id <= 47)
           || (id >= 50 && id <= 58);
}

// A custom format code like "yyyy-mm-dd" or "d/m/yy h:mm". Text in quotes,
// [colours] and escaped characters don't count.
bool isDateFormatCode(const QString &code)
{
    bool quoted = false;
    int bracket = 0;
    for (int i = 0; i < code.size(); ++i) {
        const QChar c = code.at(i);
        if (c == u'"') {
            quoted = !quoted;
        } else if (quoted) {
            continue;
        } else if (c == u'\\' || c == u'_' || c == u'*') {
            ++i; // the next character is literal / spacing
        } else if (c == u'[') {
            ++bracket;
        } else if (c == u']') {
            bracket = qMax(0, bracket - 1);
        } else if (bracket == 0) {
            const QChar l = c.toLower();
            if (l == u'y' || l == u'd' || l == u'm' || l == u'h' || l == u's')
                return true;
        }
    }
    return false;
}

// For each cell style index ("s" attribute): does it show a date?
QVector<bool> readDateStyles(Zip &zip)
{
    QHash<int, bool> customIsDate;
    QVector<bool> out;
    QXmlStreamReader xml(zip.part(QStringLiteral("xl/styles.xml")));
    bool inCellXfs = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            if (xml.name() == u"numFmt") {
                customIsDate.insert(xml.attributes().value(QLatin1String("numFmtId")).toInt(),
                                    isDateFormatCode(xml.attributes().value(QLatin1String("formatCode")).toString()));
            } else if (xml.name() == u"cellXfs") {
                inCellXfs = true;
            } else if (inCellXfs && xml.name() == u"xf") {
                const int id = xml.attributes().value(QLatin1String("numFmtId")).toInt();
                out << (customIsDate.contains(id) ? customIsDate.value(id) : isBuiltInDateFormat(id));
            }
        } else if (xml.isEndElement() && xml.name() == u"cellXfs") {
            inCellXfs = false;
        }
    }
    return out;
}

// "BC12" -> column 54 (0-based). -1 if there are no letters.
int columnOf(QStringView ref)
{
    int col = 0;
    int i = 0;
    for (; i < ref.size() && ref.at(i).isLetter(); ++i)
        col = col * 26 + (ref.at(i).toUpper().unicode() - 'A' + 1);
    return i == 0 ? -1 : col - 1;
}

// Excel serial date -> "2024-03-01" or "2024-03-01 14:30:00" (which
// parseDate() reads back). Times alone become "14:30:00".
QString serialToText(double serial, bool date1904)
{
    if (!std::isfinite(serial) || serial < 0 || serial > 2958465) // after 9999-12-31
        return QString::number(serial, 'g', 15);
    qint64 msecs = qint64(std::llround(serial * 86400000.0));
    const qint64 dayMs = 86400000;
    const qint64 days = msecs / dayMs;
    const qint64 timeMs = msecs % dayMs;
    const QTime time = QTime::fromMSecsSinceStartOfDay(int(timeMs));
    const QString timeText = time.toString(time.msec() ? QStringLiteral("HH:mm:ss.zzz")
                                                       : QStringLiteral("HH:mm:ss"));
    if (days == 0 && !date1904)
        return timeText;
    // Day 1 = 1900-01-01, and Excel counts a 29 Feb 1900 that never existed,
    // so from day 61 on the epoch is 1899-12-30.
    const QDate epoch = date1904 ? QDate(1904, 1, 1)
                                 : (days < 61 ? QDate(1899, 12, 31) : QDate(1899, 12, 30));
    const QString dateText = epoch.addDays(days).toString(Qt::ISODate);
    return timeMs == 0 ? dateText : dateText + u' ' + timeText;
}

// Reads one worksheet into rows of text (ragged; finishTable pads them).
QList<QStringList> readCells(const QByteArray &sheetXml, const QStringList &shared,
                             const QVector<bool> &dateStyles, bool date1904, QString *error)
{
    QList<QStringList> rows;
    QXmlStreamReader xml(sheetXml);
    int nextRow = 0;
    QStringList *row = nullptr;
    int nextCol = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        if (xml.name() == u"row") {
            // Empty rows in between keep their place, so row numbers line up.
            const int r = xml.attributes().value(QLatin1String("r")).toInt();
            const int index = r > 0 ? r - 1 : nextRow;
            while (rows.size() < index)
                rows.append(QStringList());
            rows.append(QStringList());
            row = &rows.last();
            nextRow = int(rows.size());
            nextCol = 0;
        } else if (xml.name() == u"c" && row) {
            const auto attrs = xml.attributes();
            const QString type = attrs.value(QLatin1String("t")).toString();
            const int style = attrs.value(QLatin1String("s")).toInt();
            int col = columnOf(attrs.value(QLatin1String("r")));
            if (col < 0)
                col = nextCol;
            nextCol = col + 1;

            QString raw;
            bool hasValue = false;
            int depth = 1;
            while (depth > 0 && !xml.atEnd()) {
                xml.readNext();
                if (xml.isStartElement()) {
                    if (xml.name() == u"v") {
                        raw = xml.readElementText();
                        hasValue = true;
                    } else if (xml.name() == u"is") {
                        raw = elementText(xml);
                        hasValue = true;
                    } else {
                        ++depth;
                    }
                } else if (xml.isEndElement()) {
                    --depth;
                }
            }
            if (!hasValue)
                continue;

            QString value;
            if (type == u"s") {
                const int i = raw.toInt();
                value = i >= 0 && i < shared.size() ? shared.at(i) : QString();
            } else if (type == u"b") {
                value = raw == u"1" ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
            } else if (type == u"str" || type == u"inlineStr" || type == u"e") {
                value = raw; // formula text result, inline text, or an error like #N/A
            } else { // a number (t="n" or no type), maybe shown as a date
                bool ok = false;
                const double d = raw.toDouble(&ok);
                if (!ok)
                    value = raw;
                else if (style >= 0 && style < dateStyles.size() && dateStyles.at(style))
                    value = serialToText(d, date1904);
                else
                    value = QString::number(d, 'g', 15);
            }
            while (row->size() < col)
                row->append(QString());
            if (row->size() == col)
                row->append(value);
            else
                (*row)[col] = value;
        }
    }
    if (xml.hasError())
        *error = tr("This Excel sheet couldn't be read (%1).").arg(xml.errorString());
    return rows;
}

bool isBlankRow(const QStringList &row)
{
    for (const QString &cell : row) {
        if (!cell.trimmed().isEmpty())
            return false;
    }
    return true;
}

} // namespace

GraphTable parseXlsx(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return errorTable(tr("The file couldn't be opened: %1").arg(file.errorString()));
    Zip zip(file.readAll());
    if (!zip.ok())
        return errorTable(tr("This isn't a valid Excel (.xlsx) file."));

    bool date1904 = false;
    const QList<Sheet> sheets = readSheets(zip, &date1904);
    if (sheets.isEmpty())
        return errorTable(tr("This Excel file has no worksheets."));
    const QStringList shared = readSharedStrings(zip);
    const QVector<bool> dateStyles = readDateStyles(zip);

    for (const Sheet &sheet : sheets) {
        QString error;
        QList<QStringList> rows = readCells(zip.part(sheet.path), shared, dateStyles, date1904, &error);
        if (!error.isEmpty())
            return errorTable(error);
        while (!rows.isEmpty() && isBlankRow(rows.first()))
            rows.removeFirst();
        while (!rows.isEmpty() && isBlankRow(rows.last()))
            rows.removeLast();
        if (rows.size() < 2)
            continue; // empty sheet, or a header with no data: try the next one

        GraphTable table;
        table.section = sheet.name;
        QStringList headers = rows.takeFirst();
        int width = int(headers.size());
        for (const QStringList &r : rows)
            width = qMax(width, int(r.size()));
        QSet<QString> seen;
        for (int c = 0; c < width; ++c) {
            QString h = c < headers.size() ? headers.at(c).trimmed() : QString();
            if (h.isEmpty())
                h = tr("Column %1").arg(c + 1);
            const QString base = h;
            for (int n = 2; seen.contains(h); ++n)
                h = QStringLiteral("%1 (%2)").arg(base).arg(n);
            seen.insert(h);
            table.headers << h;
        }
        for (QStringList &r : rows) {
            if (!isBlankRow(r))
                table.rows.append(r);
        }
        finishTable(table);
        return table;
    }
    return errorTable(tr("No sheet in this workbook has a header row and data."));
}

} // namespace Parsers
