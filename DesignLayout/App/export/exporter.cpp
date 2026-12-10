#include "exporter.h"

#include "columnstats.h"
#include "miniz.h"

#include <QAbstractItemModel>
#include <QFontMetrics>
#include <QLocale>
#include <QPainter>
#include <QPdfWriter>

#include <cmath>

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QImageWriter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#ifdef Q_OS_WASM
#include <QFile>
#include <QFileDialog>
#endif

namespace {
constexpr int kMaxNameLength = 60;

bool isWindowsReservedName(const QString &name)
{
    static const QRegularExpression reserved(
        QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$"),
        QRegularExpression::CaseInsensitiveOption);
    return reserved.match(name).hasMatch();
}
} // namespace

Exporter::Exporter(QObject *parent)
    : QObject(parent)
{
}

// ---------------- File naming ----------------

QString Exporter::sanitize(const QString &text, const QString &fallback)
{
    QString out;
    out.reserve(text.size());
    for (const QChar c : text) {
        const bool illegal = c.unicode() < 0x20
                             || QStringLiteral("\\/:*?\"<>|").contains(c)
                             || c.isSpace();
        out += illegal ? QLatin1Char('_') : c;
    }

    // "a__b" -> "a_b"; no '_' or '.' at either end (Windows drops trailing dots).
    static const QRegularExpression repeats(QStringLiteral("_{2,}"));
    out.replace(repeats, QStringLiteral("_"));
    while (!out.isEmpty() && (out.front() == QLatin1Char('_') || out.front() == QLatin1Char('.')))
        out.remove(0, 1);
    while (!out.isEmpty() && (out.back() == QLatin1Char('_') || out.back() == QLatin1Char('.')))
        out.chop(1);

    if (out.size() > kMaxNameLength) {
        out.truncate(kMaxNameLength);
        while (!out.isEmpty() && (out.back() == QLatin1Char('_') || out.back() == QLatin1Char('.')))
            out.chop(1);
    }

    if (out.isEmpty())
        return fallback;
    if (isWindowsReservedName(out))
        out.prepend(QLatin1Char('_'));
    return out;
}

QString Exporter::fileStem(const QString &datasetName, const QDateTime &when)
{
    const QString base = QFileInfo(datasetName).completeBaseName();
    return QStringLiteral("DataScope_%1_%2")
        .arg(sanitize(base), when.toString(QStringLiteral("yyyyMMdd-HHmm")));
}

QString Exporter::localPath(const QVariant &urlOrPath)
{
    if (urlOrPath.metaType().id() == QMetaType::QUrl) {
        const QUrl url = urlOrPath.toUrl();
        return url.isLocalFile() ? url.toLocalFile() : url.toString();
    }
    const QString text = urlOrPath.toString();
    if (text.startsWith(QLatin1String("file:")))
        return QUrl(text).toLocalFile();
    return text;
}

QString Exporter::suggestedName(const QString &datasetName, const QString &extension) const
{
    QString ext = extension;
    if (ext.startsWith(QLatin1Char('.')))
        ext.remove(0, 1);
    const QString stem = fileStem(datasetName, now());
    return ext.isEmpty() ? stem : stem + QLatin1Char('.') + ext;
}

QUrl Exporter::defaultFolder() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (dir.isEmpty())
        dir = QDir::homePath();
    return QUrl::fromLocalFile(dir);
}

// ---------------- Per-card PNG export ----------------

void Exporter::beginCardExport(int expectedCards)
{
    m_cards.clear();
    m_received = 0;
    m_summaryImage = QImage();
    if (m_busy) {
        // A previous export never finished (e.g. a grab callback never came back).
        setBusy(false);
    }
    if (expectedCards <= 0) {
        fail(tr("No charts are shown, so there is nothing to export."));
        return;
    }
    m_cards.resize(expectedCards);
    if (!m_lastError.isEmpty()) {
        m_lastError.clear();
        emit lastErrorChanged();
    }
    setBusy(true);
}

void Exporter::addCardImage(int index, const QString &title, const QVariant &image,
                            const QString &caption)
{
    if (index < 0 || index >= m_cards.size()) {
        qWarning() << "Exporter: card index" << index << "out of range" << m_cards.size();
        return;
    }
    Card &card = m_cards[index];
    if (card.received)
        return; // a callback fired twice; keep the first
    card.title = title;
    card.caption = caption;
    if (image.canConvert<QImage>())
        card.image = qvariant_cast<QImage>(image);
    card.received = true;
    ++m_received;
}

void Exporter::skipCard(int index)
{
    if (index < 0 || index >= m_cards.size() || m_cards[index].received)
        return;
    m_cards[index].received = true;
    m_cards[index].leftOut = true;
    ++m_received;
}

QString Exporter::finishCardExport(const QVariant &zipFile)
{
    const QString path = withExtension(localPath(zipFile), QStringLiteral("zip"));

    QString error;
    const bool ok = writeCardZip(path, &error);
    m_cards.clear();
    m_received = 0;

    if (!ok) {
        fail(error);
        return QString();
    }
    if (!error.isEmpty()) {
        // Some cards were skipped: still a success, but say so.
        m_lastError = error;
        emit lastErrorChanged();
    }
    const QString absolute = QFileInfo(path).absoluteFilePath();
    succeed(absolute);
    return absolute;
}

bool Exporter::writeCardZip(const QString &zipPath, QString *error) const
{
    const QFileInfo target(zipPath);
    const QFileInfo parentInfo(target.absolutePath());
    if (zipPath.isEmpty() || !parentInfo.isDir()) {
        *error = tr("The folder \"%1\" doesn't exist.").arg(parentInfo.filePath());
        return false;
    }
    if (!parentInfo.isWritable()) {
        *error = tr("Can't write to \"%1\".").arg(parentInfo.filePath());
        return false;
    }

    // The folder inside the zip is named after the zip itself, so a renamed
    // zip still unpacks to a matching folder.
    const QString folder = sanitize(target.completeBaseName(), QStringLiteral("DataScope_export"));

    // Built in memory, then saved with QSaveFile: the old file (if any) is only
    // replaced once the new one is complete, and Unicode paths work on Windows.
    mz_zip_archive zip;
    mz_zip_zero_struct(&zip);
    if (!mz_zip_writer_init_heap(&zip, 0, 0)) {
        *error = tr("Couldn't start the zip file.");
        return false;
    }

    int written = 0;
    int skipped = 0;
    for (const Card &card : m_cards) {
        if (card.leftOut)
            continue;
        if (!card.received || card.image.isNull()) {
            ++skipped;
            continue;
        }
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        QImageWriter writer(&buffer, "png");
        if (!writer.write(card.image)) {
            *error = tr("Couldn't encode \"%1\": %2").arg(card.title, writer.errorString());
            mz_zip_writer_end(&zip);
            return false;
        }

        const QString name = QStringLiteral("%1/%2_%3.png")
                                 .arg(folder)
                                 .arg(written + 1, 2, 10, QLatin1Char('0'))
                                 .arg(sanitize(card.title, QStringLiteral("chart")));
        // PNG is already compressed, so store it as is (fast, same size).
        if (!mz_zip_writer_add_mem(&zip, name.toUtf8().constData(), png.constData(),
                                   size_t(png.size()), MZ_NO_COMPRESSION)) {
            *error = tr("Couldn't add \"%1\" to the zip.").arg(name);
            mz_zip_writer_end(&zip);
            return false;
        }
        ++written;
    }

    if (written == 0) {
        mz_zip_writer_end(&zip);
        *error = tr("None of the charts could be captured.");
        return false;
    }

    void *data = nullptr;
    size_t size = 0;
    if (!mz_zip_writer_finalize_heap_archive(&zip, &data, &size)) {
        mz_zip_writer_end(&zip);
        *error = tr("Couldn't finish the zip file.");
        return false;
    }

    QSaveFile file(zipPath);
    const bool saved = file.open(QIODevice::WriteOnly)
                       && file.write(static_cast<const char *>(data), qint64(size)) == qint64(size)
                       && file.commit();
    const QString saveError = file.errorString();
    mz_free(data);            // finalize hands the buffer over to us
    mz_zip_writer_end(&zip);

    if (!saved) {
        *error = tr("Couldn't save \"%1\": %2").arg(zipPath, saveError);
        return false;
    }
    if (skipped > 0)
        *error = tr("%n chart(s) could not be captured and were left out.", nullptr, skipped);
    return true;
}

// ---------------- PDF export ----------------

QString Exporter::withExtension(const QString &path, const QString &extension)
{
    if (path.isEmpty()
        || QFileInfo(path).suffix().compare(extension, Qt::CaseInsensitive) == 0)
        return path;
    return path + QLatin1Char('.') + extension;
}

QString Exporter::formatNumber(double value, int maxDecimals)
{
    if (!std::isfinite(value))
        return QStringLiteral("–");
    const double magnitude = std::fabs(value);
    if (magnitude != 0.0 && (magnitude >= 1e15 || magnitude < 1e-4))
        return QString::number(value, 'g', 4);
    // Fixed English format so files read the same everywhere: 1,550,000.25
    static const QLocale english(QLocale::English, QLocale::UnitedStates);
    QString text = english.toString(value, 'f', maxDecimals);
    if (text.contains(QLatin1Char('.'))) {
        while (text.endsWith(QLatin1Char('0')))
            text.chop(1);
        if (text.endsWith(QLatin1Char('.')))
            text.chop(1);
    }
    return text == QLatin1String("-0") ? QStringLiteral("0") : text;
}

QString Exporter::formatDate(const QDateTime &when)
{
    static const QLocale english(QLocale::English, QLocale::UnitedStates);
    return english.toString(when, QStringLiteral("MMM d, yyyy, h:mm AP"));
}

void Exporter::setSummaryImage(const QVariant &image)
{
    m_summaryImage = image.canConvert<QImage>() ? qvariant_cast<QImage>(image) : QImage();
}

QString Exporter::finishPdfExport(const QVariant &pdfFile, QObject *model, const QVariantMap &info)
{
    const QString path = withExtension(localPath(pdfFile), QStringLiteral("pdf"));
    QString error;
    const bool ok = writePdf(path, qobject_cast<QAbstractItemModel *>(model), info, &error);
    m_cards.clear();
    m_received = 0;
    m_summaryImage = QImage();

    if (!ok) {
        fail(error);
        return QString();
    }
    if (!error.isEmpty()) {
        m_lastError = error;
        emit lastErrorChanged();
    }
    const QString absolute = QFileInfo(path).absoluteFilePath();
    succeed(absolute);
    return absolute;
}

namespace {

// Everything below is in PDF device units (dots at kDpi).
constexpr int kDpi = 150;

int mm(double millimetres) { return int(std::lround(millimetres * kDpi / 25.4)); }

QFont pdfFont(double points, bool bold = false)
{
    QFont f;
    f.setPointSizeF(points);
    f.setBold(bold);
    return f;
}

const QColor kInk(0x1b, 0x20, 0x23);
const QColor kMuted(0x5a, 0x63, 0x69);
const QColor kRule(0xd5, 0xd9, 0xdc);
const QColor kStripe(0xf3, 0xf5, 0xf6);
const QColor kTile(0xf6, 0xf7, 0xf8);
const QColor kAccent(0x4f, 0x9a, 0x86);

void drawFooter(QPainter &p, const QRect &page, const QString &dataset, int pageNumber, int pageCount)
{
    p.setFont(pdfFont(8));
    p.setPen(kMuted);
    const QRect footer(page.left(), page.bottom() - mm(5), page.width(), mm(5));
    p.drawText(footer, Qt::AlignLeft | Qt::AlignVCenter,
               dataset.isEmpty() ? QStringLiteral("DataScope")
                                 : QStringLiteral("DataScope · %1").arg(dataset));
    p.drawText(footer, Qt::AlignRight | Qt::AlignVCenter,
               QObject::tr("Page %1 of %2").arg(pageNumber).arg(pageCount));
}

// Draws `image` as large as fits in `box`, centred, keeping its shape.
// Returns where it went.
QRect drawFitted(QPainter &p, const QRect &box, const QImage &image)
{
    if (image.isNull() || box.width() <= 0 || box.height() <= 0)
        return QRect();
    const QSize size = image.size().scaled(box.size(), Qt::KeepAspectRatio);
    const QRect target(box.left() + (box.width() - size.width()) / 2,
                       box.top() + (box.height() - size.height()) / 2,
                       size.width(), size.height());
    p.drawImage(target, image);
    return target;
}

} // namespace

bool Exporter::writePdf(const QString &pdfPath, const QAbstractItemModel *model,
                        const QVariantMap &info, QString *error) const
{
    const QFileInfo target(pdfPath);
    const QFileInfo parentInfo(target.absolutePath());
    if (pdfPath.isEmpty() || !parentInfo.isDir()) {
        *error = tr("The folder \"%1\" doesn't exist.").arg(parentInfo.filePath());
        return false;
    }
    if (!parentInfo.isWritable()) {
        *error = tr("Can't write to \"%1\".").arg(parentInfo.filePath());
        return false;
    }

    QVector<const Card *> cards;
    int skipped = 0;
    for (const Card &card : m_cards) {
        if (card.leftOut)
            continue;
        if (card.received && !card.image.isNull())
            cards << &card;
        else
            ++skipped;
    }
    if (cards.isEmpty()) {
        *error = tr("None of the charts could be captured.");
        return false;
    }

    const QString dataset = info.value(QStringLiteral("dataset")).toString();
    const QString filter = info.value(QStringLiteral("filter")).toString();
    const QString xColumn = info.value(QStringLiteral("xColumn")).toString();
    const QString yColumn = info.value(QStringLiteral("yColumn")).toString();
    const int rows = info.value(QStringLiteral("rows")).toInt();
    const QVector<ColumnStats::ColumnSummary> allColumns = ColumnStats::summarize(model);

    // Summary table: measurements only; ID columns are listed in a note.
    QVector<ColumnStats::ColumnSummary> summary;
    QStringList idColumns;
    for (const ColumnStats::ColumnSummary &c : allColumns) {
        if (c.isId)
            idColumns << c.name;
        else
            summary << c;
    }
    // Tiles for the Y column (when it is a number column).
    const ColumnStats::ColumnSummary *yStats = nullptr;
    for (const ColumnStats::ColumnSummary &c : allColumns) {
        if (c.name == yColumn && c.stats.valid)
            yStats = &c;
    }

    // Saved through QSaveFile: an existing PDF is only replaced once the new one is complete.
    QSaveFile file(pdfPath);
    if (!file.open(QIODevice::WriteOnly)) {
        *error = tr("Couldn't save \"%1\": %2").arg(pdfPath, file.errorString());
        return false;
    }

    QPdfWriter writer(&file);
    writer.setResolution(kDpi);
    writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Landscape,
                                     QMarginsF(12, 12, 12, 12), QPageLayout::Millimeter));
    writer.setTitle(tr("DataScope export – %1").arg(dataset.isEmpty() ? tr("dataset") : dataset));
    writer.setCreator(QStringLiteral("DataScope"));

    QPainter p;
    if (!p.begin(&writer)) {
        *error = tr("Couldn't start the PDF.");
        file.cancelWriting();
        return false;
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect page(0, 0, writer.width(), writer.height());
    const int footerSpace = mm(8);
    const int contentBottom = page.height() - footerSpace;
    auto lineHeightOf = [&](const QFont &f) { return QFontMetrics(f, &writer).height(); };

    // ---- Summary table layout (needed first, for the page count) ----
    const QStringList heads = {tr("Column"), tr("Count"), tr("Missing"), tr("Min"),
                               tr("Q1"), tr("Median"), tr("Q3"), tr("Max")};
    const int rowHeight = int(lineHeightOf(pdfFont(9)) * 1.7);
    const int tableTop = mm(24); // below the heading and its note
    const int rowsPerPage = qMax(1, (contentBottom - tableTop - mm(8)) / rowHeight - 1);
    const int tablePages = summary.isEmpty()
                               ? 1
                               : int((summary.size() + rowsPerPage - 1) / rowsPerPage);
    const int count = int(cards.size());
    const int chartPages = (count + kChartsPerPage - 1) / kChartsPerPage;
    // Optional data table: the rows shown, in the model's (filter + sort) order.
    const bool withTable = info.value(QStringLiteral("includeTable")).toBool() && model
                           && model->columnCount() > 0;
    const int tableRowsTotal = withTable ? model->rowCount() : 0;
    const int tableRows = qMin(tableRowsTotal, kMaxTableRows);
    const int tableColumns = withTable ? qMin(model->columnCount(), kMaxTableColumns) : 0;
    const int dataRowHeight = int(lineHeightOf(pdfFont(7.5)) * 1.5);
    const int dataTop = mm(16);
    const int dataRowsPerPage = qMax(1, (contentBottom - dataTop) / dataRowHeight - 1);
    const int dataPages = withTable ? qMax(1, (tableRows + dataRowsPerPage - 1) / dataRowsPerPage) : 0;

    const int pageCount = chartPages + tablePages + dataPages;

    // ---- Chart grid: up to 4 charts (2 x 2), each with a caption below ----
    const int gap = mm(5);
    const QFont captionTitleFont = pdfFont(9.5, true);
    const QFont captionFont = pdfFont(8);
    const int captionHeight = lineHeightOf(captionTitleFont) + lineHeightOf(captionFont) + mm(2.5);
    auto drawChartGrid = [&](int first, int top) {
        const int n = qMin(kChartsPerPage, count - first);
        const int columns = n == 1 ? 1 : 2;
        const int gridRows = (n + columns - 1) / columns;
        const int cellWidth = (page.width() - gap * (columns - 1)) / columns;
        const int cellHeight = (contentBottom - top - gap * (gridRows - 1)) / gridRows;
        for (int k = 0; k < n; ++k) {
            const Card *card = cards[first + k];
            const int r = k / columns;
            int left = (k % columns) * (cellWidth + gap);
            // A lone chart on the last row is centred.
            if (columns == 2 && k == n - 1 && n % 2 == 1)
                left = (page.width() - cellWidth) / 2;
            const int cellTop = top + r * (cellHeight + gap);
            const QRect imageBox(left, cellTop, cellWidth, cellHeight - captionHeight);
            const QRect placed = drawFitted(p, imageBox, card->image);
            // Thin frame, so a light chart doesn't float on the white page.
            p.setPen(QPen(kRule, mm(0.2)));
            p.setBrush(Qt::NoBrush);
            p.drawRect(placed);

            // Caption under the image, aligned with it.
            int y = placed.bottom() + mm(1.5);
            p.setPen(kInk);
            p.setFont(captionTitleFont);
            const QFontMetrics titleMetrics(captionTitleFont, &writer);
            p.drawText(QRect(placed.left(), y, placed.width(), titleMetrics.height()),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       titleMetrics.elidedText(card->title, Qt::ElideRight, placed.width()));
            y += titleMetrics.height();
            if (!card->caption.isEmpty()) {
                p.setPen(kMuted);
                p.setFont(captionFont);
                const QFontMetrics metrics(captionFont, &writer);
                p.drawText(QRect(placed.left(), y, placed.width(), metrics.height()),
                           Qt::AlignLeft | Qt::AlignVCenter,
                           metrics.elidedText(card->caption, Qt::ElideRight, placed.width()));
            }
        }
    };

    // ---- Page 1: header ----
    int y = 0;
    p.setPen(kInk);
    p.setFont(pdfFont(18, true));
    const int titleHeight = lineHeightOf(p.font());
    p.drawText(QRect(0, y, page.width(), titleHeight), Qt::AlignLeft | Qt::AlignVCenter,
               tr("DataScope export"));
    y += titleHeight + mm(1);

    p.setFont(pdfFont(9.5));
    p.setPen(kMuted);
    const int lineHeight = lineHeightOf(p.font());
    const QString separator = QStringLiteral("   ·   ");
    const QStringList details = {
        tr("Dataset: %1").arg(dataset.isEmpty() ? tr("(none)") : dataset),
        tr("Rows shown: %1").arg(formatNumber(rows)),
        tr("Filter: %1").arg(filter.isEmpty() ? tr("none") : filter),
        tr("Exported: %1").arg(formatDate(now())),
    };
    p.drawText(QRect(0, y, page.width(), lineHeight), Qt::AlignLeft | Qt::AlignVCenter,
               details.join(separator));
    y += lineHeight;
    QStringList columns;
    if (!xColumn.isEmpty())
        columns << tr("X: %1").arg(xColumn);
    if (!yColumn.isEmpty())
        columns << tr("Y: %1").arg(yColumn);
    if (!columns.isEmpty()) {
        p.drawText(QRect(0, y, page.width(), lineHeight), Qt::AlignLeft | Qt::AlignVCenter,
                   tr("Columns: %1").arg(columns.join(separator)));
        y += lineHeight;
    }
    y += mm(1.5);
    p.setPen(QPen(kAccent, mm(0.4)));
    p.drawLine(0, y, page.width(), y);
    y += mm(4);

    // ---- Page 1: summary tiles (text, not a screenshot) ----
    if (yStats) {
        const QList<QPair<QString, QString>> tiles = {
            {tr("Rows shown"), formatNumber(rows)},
            {tr("Min · %1").arg(yColumn), formatNumber(yStats->stats.min)},
            {tr("Max · %1").arg(yColumn), formatNumber(yStats->stats.max)},
            {tr("Average · %1").arg(yColumn), formatNumber(yStats->stats.mean, 2)},
            {tr("Median · %1").arg(yColumn), formatNumber(yStats->stats.median)},
        };
        const int tileGap = mm(3);
        const int tileWidth = (page.width() - tileGap * int(tiles.size() - 1)) / int(tiles.size());
        const QFont labelFont = pdfFont(8);
        const QFont valueFont = pdfFont(14, true);
        const int tileHeight = lineHeightOf(labelFont) + lineHeightOf(valueFont) + mm(4);
        for (int i = 0; i < tiles.size(); ++i) {
            const QRect tile(i * (tileWidth + tileGap), y, tileWidth, tileHeight);
            p.setPen(Qt::NoPen);
            p.setBrush(kTile);
            p.drawRoundedRect(tile, mm(1), mm(1));
            const QRect inner = tile.adjusted(mm(3), mm(2), -mm(3), -mm(2));
            p.setFont(labelFont);
            p.setPen(kMuted);
            const QFontMetrics labelMetrics(labelFont, &writer);
            p.drawText(QRect(inner.left(), inner.top(), inner.width(), labelMetrics.height()),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       labelMetrics.elidedText(tiles[i].first, Qt::ElideRight, inner.width()));
            p.setFont(valueFont);
            p.setPen(kInk);
            p.drawText(QRect(inner.left(), inner.top() + labelMetrics.height(), inner.width(),
                             lineHeightOf(valueFont)),
                       Qt::AlignLeft | Qt::AlignVCenter, tiles[i].second);
        }
        p.setBrush(Qt::NoBrush);
        y += tileHeight + mm(5);
    } else if (!m_summaryImage.isNull()) {
        const int maxHeight = int((contentBottom - y) * 0.15);
        const QSize size = m_summaryImage.size().scaled(page.width(), maxHeight, Qt::KeepAspectRatio);
        drawFitted(p, QRect(0, y, page.width(), size.height()), m_summaryImage);
        y += size.height() + mm(5);
    }

    drawChartGrid(0, y);
    drawFooter(p, page, dataset, 1, pageCount);

    // ---- More charts, 4 to a page ----
    for (int chartPage = 1; chartPage < chartPages; ++chartPage) {
        writer.newPage();
        p.setPen(kInk);
        p.setFont(pdfFont(14, true));
        const int headingHeight = lineHeightOf(p.font());
        p.drawText(QRect(0, 0, page.width(), headingHeight), Qt::AlignLeft | Qt::AlignVCenter,
                   tr("Charts (continued)"));
        drawChartGrid(chartPage * kChartsPerPage, headingHeight + mm(4));
        drawFooter(p, page, dataset, 1 + chartPage, pageCount);
    }

    // ---- Five-number summary ----
    const int firstWidth = int(page.width() * 0.28);
    const int otherWidth = (page.width() - firstWidth) / int(heads.size() - 1);
    auto cellRect = [&](int column, int top) {
        const int left = column == 0 ? 0 : firstWidth + (column - 1) * otherWidth;
        const int width = column == 0 ? firstWidth : otherWidth;
        return QRect(left + mm(2), top, width - mm(4), rowHeight);
    };
    const Qt::Alignment numberAlign = Qt::AlignRight | Qt::AlignVCenter;
    const Qt::Alignment textAlign = Qt::AlignLeft | Qt::AlignVCenter;

    for (int tablePage = 0; tablePage < tablePages; ++tablePage) {
        writer.newPage();
        const int pageNumber = chartPages + 1 + tablePage;
        p.setPen(kInk);
        p.setFont(pdfFont(14, true));
        const int headingHeight = lineHeightOf(p.font());
        p.drawText(QRect(0, 0, page.width(), headingHeight), textAlign,
                   tablePage == 0 ? tr("Five-number summary")
                                  : tr("Five-number summary (continued)"));
        p.setFont(pdfFont(9));
        p.setPen(kMuted);
        p.drawText(QRect(0, headingHeight + mm(1), page.width(), lineHeight * 2),
                   textAlign | Qt::TextWordWrap,
                   tr("Number columns of the %1 rows shown%2. Missing counts empty cells and "
                      "text that isn't a number. Quartiles use linear interpolation, as in "
                      "pandas and Excel's QUARTILE.INC.")
                       .arg(formatNumber(rows),
                            filter.isEmpty() ? QString() : tr(" (filter: %1)").arg(filter)));

        if (summary.isEmpty()) {
            p.setPen(kInk);
            p.setFont(pdfFont(11));
            p.drawText(QRect(0, tableTop, page.width(), rowHeight), textAlign,
                       idColumns.isEmpty()
                           ? tr("This dataset has no number columns, so there is nothing to summarise.")
                           : tr("The only number columns are IDs (%1), so there is nothing to summarise.")
                                 .arg(idColumns.join(QStringLiteral(", "))));
            drawFooter(p, page, dataset, pageNumber, pageCount);
            break;
        }

        // Header row.
        int top = tableTop;
        p.setFont(pdfFont(9, true));
        p.setPen(kInk);
        for (int c = 0; c < heads.size(); ++c)
            p.drawText(cellRect(c, top), c == 0 ? textAlign : numberAlign, heads[c]);
        top += rowHeight;
        p.setPen(QPen(kInk, mm(0.3)));
        p.drawLine(0, top, page.width(), top);

        p.setFont(pdfFont(9));
        const QFontMetrics metrics(p.font(), &writer);
        const int first = tablePage * rowsPerPage;
        const int last = qMin(int(summary.size()), first + rowsPerPage);
        for (int i = first; i < last; ++i) {
            const ColumnStats::ColumnSummary &s = summary[i];
            if ((i - first) % 2 == 1)
                p.fillRect(QRect(0, top, page.width(), rowHeight), kStripe);
            p.setPen(kInk);
            const QRect nameRect = cellRect(0, top);
            p.drawText(nameRect, textAlign, metrics.elidedText(s.name, Qt::ElideRight, nameRect.width()));
            const bool has = s.stats.valid;
            const QStringList cells = {
                formatNumber(s.count),
                formatNumber(s.missing),
                has ? formatNumber(s.stats.min) : QStringLiteral("–"),
                has ? formatNumber(s.stats.q1) : QStringLiteral("–"),
                has ? formatNumber(s.stats.median) : QStringLiteral("–"),
                has ? formatNumber(s.stats.q3) : QStringLiteral("–"),
                has ? formatNumber(s.stats.max) : QStringLiteral("–"),
            };
            for (int c = 0; c < cells.size(); ++c)
                p.drawText(cellRect(c + 1, top), numberAlign, cells[c]);
            top += rowHeight;
        }
        p.setPen(QPen(kRule, mm(0.2)));
        p.drawLine(0, top, page.width(), top);

        // Note on the last table page: which ID columns were left out.
        if (tablePage == tablePages - 1 && !idColumns.isEmpty()) {
            p.setPen(kMuted);
            p.setFont(pdfFont(8.5));
            p.drawText(QRect(0, top + mm(2), page.width(), lineHeight * 2),
                       textAlign | Qt::TextWordWrap,
                       tr("Left out as ID columns (identifiers, not measurements): %1")
                           .arg(idColumns.join(QStringLiteral(", "))));
        }
        drawFooter(p, page, dataset, pageNumber, pageCount);
    }

    // ---- Data table pages (info "includeTable") ----
    for (int dataPage = 0; dataPage < dataPages; ++dataPage) {
        writer.newPage();
        const int pageNumber = chartPages + tablePages + 1 + dataPage;
        p.setPen(kInk);
        p.setFont(pdfFont(14, true));
        const int headingHeight = lineHeightOf(p.font());
        p.drawText(QRect(0, 0, page.width(), headingHeight), Qt::AlignLeft | Qt::AlignVCenter,
                   dataPage == 0 ? tr("Data table") : tr("Data table (continued)"));
        if (dataPage == 0) {
            QStringList notes;
            notes << tr("%1 rows shown%2, in the dashboard's sort order.")
                         .arg(formatNumber(tableRowsTotal),
                              filter.isEmpty() ? QString() : tr(" (filter: %1)").arg(filter));
            if (tableRows < tableRowsTotal)
                notes << tr("Only the first %1 rows are included.").arg(formatNumber(tableRows));
            if (tableColumns < model->columnCount())
                notes << tr("Only the first %1 of %2 columns fit.").arg(tableColumns).arg(model->columnCount());
            p.setFont(pdfFont(9));
            p.setPen(kMuted);
            p.drawText(QRect(0, headingHeight + mm(1), page.width(), lineHeight),
                       Qt::AlignLeft | Qt::AlignVCenter, notes.join(QLatin1Char(' ')));
        }

        if (tableRows == 0) {
            p.setPen(kInk);
            p.setFont(pdfFont(11));
            p.drawText(QRect(0, dataTop, page.width(), dataRowHeight), Qt::AlignLeft | Qt::AlignVCenter,
                       tr("No rows to show."));
            drawFooter(p, page, dataset, pageNumber, pageCount);
            break;
        }

        // Row-number column, then equal widths for the data columns.
        const int numberWidth = mm(12);
        const int columnWidth = (page.width() - numberWidth) / tableColumns;
        auto dataCell = [&](int column, int top) {
            if (column < 0)
                return QRect(mm(1), top, numberWidth - mm(2), dataRowHeight);
            return QRect(numberWidth + column * columnWidth + mm(1), top, columnWidth - mm(2), dataRowHeight);
        };

        int top = dataTop;
        p.setFont(pdfFont(7.5, true));
        p.setPen(kInk);
        const QFontMetrics boldMetrics(p.font(), &writer);
        p.drawText(dataCell(-1, top), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("#"));
        for (int c = 0; c < tableColumns; ++c) {
            const QRect r = dataCell(c, top);
            p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter,
                       boldMetrics.elidedText(model->headerData(c, Qt::Horizontal).toString(),
                                              Qt::ElideRight, r.width()));
        }
        top += dataRowHeight;
        p.setPen(QPen(kInk, mm(0.3)));
        p.drawLine(0, top, page.width(), top);

        p.setFont(pdfFont(7.5));
        const QFontMetrics metrics(p.font(), &writer);
        const int first = dataPage * dataRowsPerPage;
        const int last = qMin(tableRows, first + dataRowsPerPage);
        for (int r = first; r < last; ++r) {
            if ((r - first) % 2 == 1)
                p.fillRect(QRect(0, top, page.width(), dataRowHeight), kStripe);
            p.setPen(kMuted);
            p.drawText(dataCell(-1, top), Qt::AlignRight | Qt::AlignVCenter, QString::number(r + 1));
            p.setPen(kInk);
            for (int c = 0; c < tableColumns; ++c) {
                const QRect cell = dataCell(c, top);
                const QString text = model->data(model->index(r, c), Qt::DisplayRole).toString();
                p.drawText(cell, Qt::AlignLeft | Qt::AlignVCenter,
                           metrics.elidedText(text, Qt::ElideRight, cell.width()));
            }
            top += dataRowHeight;
        }
        p.setPen(QPen(kRule, mm(0.2)));
        p.drawLine(0, top, page.width(), top);
        drawFooter(p, page, dataset, pageNumber, pageCount);
    }

    if (!p.end()) {
        *error = tr("Couldn't finish the PDF.");
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        *error = tr("Couldn't save \"%1\": %2").arg(pdfPath, file.errorString());
        return false;
    }
    if (skipped > 0)
        *error = tr("%n chart(s) could not be captured and were left out.", nullptr, skipped);
    return true;
}

// ---------------- Status ----------------

QDateTime Exporter::now() const
{
    return m_fixedClock.isValid() ? m_fixedClock : QDateTime::currentDateTime();
}

void Exporter::setCapturing(bool capturing)
{
    if (m_capturing == capturing)
        return;
    m_capturing = capturing;
    emit capturingChanged();
}

void Exporter::setBusy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void Exporter::fail(const QString &message)
{
    setCapturing(false);
    m_summaryImage = QImage();
    m_cards.clear();
    m_received = 0;
    m_lastError = message;
    emit lastErrorChanged();
    setBusy(false);
    emit exportFailed(message);
}

void Exporter::succeed(const QString &path)
{
#ifdef Q_OS_WASM
    QFile file(path);
    if (file.open(QIODevice::ReadOnly))
        QFileDialog::saveFileContent(file.readAll(), QFileInfo(path).fileName());
#endif
    setCapturing(false);
    setBusy(false);
    emit exportFinished(path);
}
