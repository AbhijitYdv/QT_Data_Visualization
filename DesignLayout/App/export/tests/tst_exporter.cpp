#include "exporter.h"
#include "miniz.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QRegularExpression>
#include <QStandardItemModel>
#include <QUrl>

#include <limits>

// A small model with the same named roles as DatasetTableModel; every
// number cell is row + column, and every 7th one is missing.
class FakeTable : public QStandardItemModel
{
public:
    enum { ValueRole = Qt::UserRole + 2, ColumnTypeRole = Qt::UserRole + 4 };
    FakeTable(const QStringList &headers, const QVector<int> &types, int rows)
        : m_types(types)
    {
        setColumnCount(int(headers.size()));
        setHorizontalHeaderLabels(headers);
        for (int r = 0; r < rows; ++r) {
            QList<QStandardItem *> items;
            for (int c = 0; c < headers.size(); ++c) {
                auto *item = new QStandardItem;
                if (types[c] == 1 && (r * 31 + c) % 7 != 0)
                    item->setData(double(r + c), ValueRole);
                items << item;
            }
            appendRow(items);
        }
    }
    QVariant headerData(int s, Qt::Orientation o, int role) const override
    {
        if (o == Qt::Horizontal && role == ColumnTypeRole)
            return m_types.value(s);
        return QStandardItemModel::headerData(s, o, role);
    }
    QHash<int, QByteArray> roleNames() const override
    {
        auto n = QStandardItemModel::roleNames();
        n[ValueRole] = "value";
        n[ColumnTypeRole] = "columnType";
        return n;
    }
private:
    QVector<int> m_types;
};

class TestExporter : public QObject
{
    Q_OBJECT

    static QImage solid(int w, int h, QColor color)
    {
        QImage img(w, h, QImage::Format_ARGB32);
        img.fill(color);
        return img;
    }

    static const QDateTime &fixedTime()
    {
        static const QDateTime t(QDate(2026, 11, 23), QTime(16, 30));
        return t;
    }

    struct ZipContents {
        QStringList names;
        QList<QByteArray> data;
        bool utf8Names = true;
    };

    // Reads a zip back with miniz's reader, so the test checks a real zip.
    static ZipContents readZip(const QString &path)
    {
        ZipContents out;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return out;
        const QByteArray bytes = f.readAll();
        mz_zip_archive zip;
        mz_zip_zero_struct(&zip);
        if (!mz_zip_reader_init_mem(&zip, bytes.constData(), size_t(bytes.size()), 0))
            return out;
        for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip); ++i) {
            mz_zip_archive_file_stat st;
            mz_zip_reader_file_stat(&zip, i, &st);
            out.names << QString::fromUtf8(st.m_filename);
            if (!(st.m_bit_flag & (1 << 11)))
                out.utf8Names = false;
            size_t size = 0;
            void *p = mz_zip_reader_extract_to_heap(&zip, i, &size, 0);
            out.data << QByteArray(static_cast<const char *>(p), qsizetype(size));
            mz_free(p);
        }
        mz_zip_reader_end(&zip);
        return out;
    }

private slots:
    // ---------- names ----------
    void sanitize_data()
    {
        QTest::addColumn<QString>("in");
        QTest::addColumn<QString>("out");
        QTest::newRow("plain") << "sales" << "sales";
        QTest::newRow("spaces") << "Bar chart" << "Bar_chart";
        QTest::newRow("illegal") << "a/b\\c:d*e?f\"g<h>i|j" << "a_b_c_d_e_f_g_h_i_j";
        QTest::newRow("histogram title") << "Histogram · Price ($)" << "Histogram_·_Price_($)";
        QTest::newRow("repeats collapse") << "a   b" << "a_b";
        QTest::newRow("trim ends") << "  .chart. " << "chart";
        QTest::newRow("unicode kept") << "東京 データ" << "東京_データ";
        QTest::newRow("empty") << "" << "dataset";
        QTest::newRow("only illegal") << "///" << "dataset";
        QTest::newRow("windows reserved") << "con" << "_con";
        QTest::newRow("control chars") << QString("a\tb\nc") << "a_b_c";
    }
    void sanitize()
    {
        QFETCH(QString, in);
        QFETCH(QString, out);
        QCOMPARE(Exporter::sanitize(in), out);
    }

    void sanitizeTruncates()
    {
        const QString name = Exporter::sanitize(QString(100, QLatin1Char('x')));
        QCOMPARE(name.size(), 60);
    }

    void fileStem()
    {
        QCOMPARE(Exporter::fileStem("sales 2024.csv", fixedTime()),
                 QString("DataScope_sales_2024_20261123-1630"));
        QCOMPARE(Exporter::fileStem("", fixedTime()),
                 QString("DataScope_dataset_20261123-1630"));
        QCOMPARE(Exporter::fileStem("weather.data.txt", fixedTime()),
                 QString("DataScope_weather.data_20261123-1630"));
    }

    void suggestedName()
    {
        Exporter e;
        e.setClock(fixedTime());
        QCOMPARE(e.suggestedName("sales.csv", "pdf"), QString("DataScope_sales_20261123-1630.pdf"));
        QCOMPARE(e.suggestedName("sales.csv", ".zip"), QString("DataScope_sales_20261123-1630.zip"));
        QCOMPARE(e.suggestedName("sales.csv", ""), QString("DataScope_sales_20261123-1630"));
    }

    void localPath()
    {
        QTemporaryDir dir;
        const QString p = dir.path();
        QCOMPARE(Exporter::localPath(QVariant(QUrl::fromLocalFile(p))), p);
        QCOMPARE(Exporter::localPath(QVariant(QUrl::fromLocalFile(p).toString())), p);
        QCOMPARE(Exporter::localPath(QVariant(p)), p);
    }

    // ---------- per-card PNG zip ----------
    void writesCardsInOrderAt2x()
    {
        QTemporaryDir dir;
        Exporter e;
        e.setClock(fixedTime());
        QSignalSpy done(&e, &Exporter::exportFinished);
        QSignalSpy failed(&e, &Exporter::exportFailed);

        e.beginCardExport(3);
        QVERIFY(e.busy());
        // Grab callbacks can come back in any order.
        e.addCardImage(2, "Pie chart", QVariant::fromValue(solid(800, 560, Qt::blue)));
        e.addCardImage(0, "Line chart", QVariant::fromValue(solid(800, 560, Qt::red)));
        e.addCardImage(1, "Histogram · Price", QVariant::fromValue(solid(800, 560, Qt::green)));
        QCOMPARE(e.receivedCards(), 3);

        const QString target = QDir(dir.path()).filePath(e.suggestedName("sales.csv", "zip"));
        const QString path = e.finishCardExport(QUrl::fromLocalFile(target));
        QCOMPARE(path, QFileInfo(target).absoluteFilePath());
        QCOMPARE(failed.count(), 0);
        QCOMPARE(done.count(), 1);
        QCOMPARE(done.first().first().toString(), path);
        QVERIFY(!e.busy());
        QVERIFY(e.lastError().isEmpty());

        const ZipContents zip = readZip(path);
        QCOMPARE(zip.names, QStringList({"DataScope_sales_20261123-1630/01_Line_chart.png",
                                         "DataScope_sales_20261123-1630/02_Histogram_·_Price.png",
                                         "DataScope_sales_20261123-1630/03_Pie_chart.png"}));
        QVERIFY(zip.utf8Names);
        const QImage first = QImage::fromData(zip.data.first(), "png");
        QCOMPARE(first.size(), QSize(800, 560));
        QCOMPARE(QColor(first.pixel(10, 10)), QColor(Qt::red));
        QCOMPARE(QColor(QImage::fromData(zip.data.last(), "png").pixel(1, 1)), QColor(Qt::blue));
        // No temp files left next to the zip.
        QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size(), 1);
    }

    void zipExtensionAddedAndFolderFollowsName()
    {
        QTemporaryDir dir;
        Exporter e;
        e.beginCardExport(1);
        e.addCardImage(0, "Bar chart", QVariant::fromValue(solid(10, 10, Qt::white)));
        const QString path = e.finishCardExport(QDir(dir.path()).filePath("my charts"));
        QVERIFY(path.endsWith("my charts.zip"));
        QCOMPARE(readZip(path).names, QStringList({"my_charts/01_Bar_chart.png"}));
    }

    void overwritesExistingZip()
    {
        QTemporaryDir dir;
        const QString target = QDir(dir.path()).filePath("out.zip");
        QFile old(target);
        QVERIFY(old.open(QIODevice::WriteOnly));
        old.write("not a zip");
        old.close();

        Exporter e;
        e.beginCardExport(1);
        e.addCardImage(0, "Line", QVariant::fromValue(solid(10, 10, Qt::white)));
        QVERIFY(!e.finishCardExport(target).isEmpty());
        QCOMPARE(readZip(target).names, QStringList({"out/01_Line.png"}));
    }

    void failedGrabIsSkipped()
    {
        QTemporaryDir dir;
        Exporter e;
        QSignalSpy done(&e, &Exporter::exportFinished);
        e.beginCardExport(2);
        e.addCardImage(0, "Line chart", QVariant());   // grab failed
        e.addCardImage(1, "Bar chart", QVariant::fromValue(solid(10, 10, Qt::white)));
        const QString path = e.finishCardExport(QDir(dir.path()).filePath("a.zip"));
        QVERIFY(!path.isEmpty());
        QCOMPARE(done.count(), 1);
        QCOMPARE(readZip(path).names, QStringList({"a/01_Bar_chart.png"}));
        QVERIFY(e.lastError().contains("1 chart"));
    }

    void allGrabsFailed()
    {
        QTemporaryDir dir;
        Exporter e;
        QSignalSpy failed(&e, &Exporter::exportFailed);
        e.beginCardExport(1);
        e.addCardImage(0, "Line chart", QVariant());
        QVERIFY(e.finishCardExport(QDir(dir.path()).filePath("a.zip")).isEmpty());
        QCOMPARE(failed.count(), 1);
        QVERIFY(!e.busy());
        // No zip is left behind.
        QVERIFY(QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty());
    }

    // ---------- PDF ----------
    static int pdfPageCount(const QString &path)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return -1;
        const QByteArray bytes = f.readAll();
        if (!bytes.startsWith("%PDF"))
            return -1;
        static const QRegularExpression page(QStringLiteral("/Type\\s*/Page(?!s)"));
        return int(QString::fromLatin1(bytes).count(page));
    }

    static void addCards(Exporter &e, int n)
    {
        e.beginCardExport(n);
        for (int i = 0; i < n; ++i)
            e.addCardImage(i, QString("Chart %1").arg(i + 1),
                           QVariant::fromValue(solid(1200, 800, QColor::fromHsv(i * 60, 200, 200))));
    }

    void formatNumber_data()
    {
        QTest::addColumn<double>("value");
        QTest::addColumn<QString>("text");
        QTest::newRow("int") << 42.0 << "42";
        QTest::newRow("decimals") << 3.25 << "3.25";
        QTest::newRow("rounded") << 1.0 / 3.0 << "0.3333";
        QTest::newRow("negative") << -7.5 << "-7.5";
        QTest::newRow("zero") << 0.0 << "0";
        QTest::newRow("tiny negative rounds") << -0.00004 << "-4e-05";
        QTest::newRow("big") << 2.5e10 << "25,000,000,000";
        QTest::newRow("huge") << 2.5e16 << "2.5e+16";
        QTest::newRow("million") << 1234567.0 << "1,234,567";
        QTest::newRow("grouped decimals") << -1550000.25 << "-1,550,000.25";
        QTest::newRow("nan") << std::numeric_limits<double>::quiet_NaN() << "–";
    }
    void formatNumber()
    {
        QFETCH(double, value);
        QFETCH(QString, text);
        QCOMPARE(Exporter::formatNumber(value), text);
    }

    void formatNumberDecimals()
    {
        QCOMPARE(Exporter::formatNumber(1129363.636363, 2), QString("1,129,363.64"));
        QCOMPARE(Exporter::formatNumber(2.5, 0), QString("3"));      // rounds half away from zero
        QCOMPARE(Exporter::formatNumber(1200.0, 0), QString("1,200")); // no "." to trim: zeros stay
    }

    void formatDate()
    {
        QCOMPARE(Exporter::formatDate(QDateTime(QDate(2026, 12, 1), QTime(10, 59))),
                 QString("Dec 1, 2026, 10:59 AM"));
        QCOMPARE(Exporter::formatDate(QDateTime(QDate(2026, 3, 9), QTime(15, 5))),
                 QString("Mar 9, 2026, 3:05 PM"));
    }

    void pdfTwoPages()
    {
        QTemporaryDir dir;
        Exporter e;
        QSignalSpy done(&e, &Exporter::exportFinished);
        addCards(e, 3);
        e.setSummaryImage(QVariant::fromValue(solid(2400, 160, Qt::darkGray)));
        FakeTable model({"name", "price", "qty"}, {0, 1, 1}, 50);
        const QString path = e.finishPdfExport(QUrl::fromLocalFile(QDir(dir.path()).filePath("report")),
                                               &model,
                                               {{"dataset", "sales.csv"}, {"filter", "Region = West"}, {"rows", 50}});
        QVERIFY(path.endsWith("report.pdf"));
        QCOMPARE(done.count(), 1);
        QVERIFY(!e.busy());
        QCOMPARE(pdfPageCount(path), 2);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList({"report.pdf"}));
    }

    void pdfChartsFourToAPage_data()
    {
        QTest::addColumn<int>("charts");
        QTest::addColumn<int>("pages"); // chart pages + 1 summary page
        QTest::newRow("1") << 1 << 2;
        QTest::newRow("4") << 4 << 2;
        QTest::newRow("5") << 5 << 3;
        QTest::newRow("7") << 7 << 3;
        QTest::newRow("9") << 9 << 4;
    }
    void pdfChartsFourToAPage()
    {
        QFETCH(int, charts);
        QFETCH(int, pages);
        QTemporaryDir dir;
        Exporter e;
        addCards(e, charts);
        FakeTable model({"price"}, {1}, 5);
        const QString path = e.finishPdfExport(QDir(dir.path()).filePath("c.pdf"), &model, {{"rows", 5}});
        QCOMPARE(pdfPageCount(path), pages);
    }

    int pagesFor(int rows, int columns, bool withTable)
    {
        QTemporaryDir dir;
        Exporter e;
        addCards(e, 1);
        QStringList heads;
        QVector<int> types;
        for (int c = 0; c < columns; ++c) {
            heads << QString("col_%1").arg(c);
            types << 1;
        }
        FakeTable model(heads, types, rows);
        const QString path = e.finishPdfExport(QDir(dir.path()).filePath("t.pdf"), &model,
                                               {{"rows", rows}, {"includeTable", withTable}});
        return pdfPageCount(path);
    }

    void pdfDataTableAddsPages()
    {
        const int without = pagesFor(50, 3, false);
        QCOMPARE(without, 2);                      // charts + summary
        QVERIFY(pagesFor(50, 3, true) > without);  // + table page(s)
        QVERIFY(pagesFor(500, 3, true) > pagesFor(50, 3, true));
        QCOMPARE(pagesFor(0, 3, true), 3);         // "No rows to show" page
    }

    void pdfDataTableIsCapped()
    {
        // 2,000-row cap: 5,000 rows give as many pages as 2,000.
        QCOMPARE(pagesFor(5000, 2, true), pagesFor(2000, 2, true));
        // 14-column cap: 40 columns don't add table pages (only summary rows).
        QCOMPARE(pagesFor(30, 40, true) - pagesFor(30, 40, false),
                 pagesFor(30, 14, true) - pagesFor(30, 14, false));
    }

    void leftOutChartsAreNotWarnings()
    {
        QTemporaryDir dir;
        Exporter e;
        e.beginCardExport(3);
        e.addCardImage(0, "Line", QVariant::fromValue(solid(10, 10, Qt::white)));
        e.skipCard(1);                       // e.g. map without coordinates
        e.skipCard(1);                       // twice: ignored
        e.addCardImage(1, "Late", QVariant::fromValue(solid(10, 10, Qt::white))); // ignored
        e.addCardImage(2, "Bar", QVariant::fromValue(solid(10, 10, Qt::white)));
        QCOMPARE(e.receivedCards(), 3);
        const QString zip = e.finishCardExport(QDir(dir.path()).filePath("a.zip"));
        QCOMPARE(readZip(zip).names, QStringList({"a/01_Line.png", "a/02_Bar.png"}));
        QVERIFY(e.lastError().isEmpty());

        e.beginCardExport(2);
        e.skipCard(0);
        e.addCardImage(1, "Bar", QVariant::fromValue(solid(10, 10, Qt::white)));
        const QString pdf = e.finishPdfExport(QDir(dir.path()).filePath("a.pdf"), nullptr, {});
        QCOMPARE(pdfPageCount(pdf), 2);
        QVERIFY(e.lastError().isEmpty());

        // Everything left out: nothing to export.
        QSignalSpy failed(&e, &Exporter::exportFailed);
        e.beginCardExport(1);
        e.skipCard(0);
        QVERIFY(e.finishPdfExport(QDir(dir.path()).filePath("b.pdf"), nullptr, {}).isEmpty());
        QCOMPARE(failed.count(), 1);
    }

    void capturingResetsWhenExportEnds()
    {
        QTemporaryDir dir;
        Exporter e;
        QSignalSpy changed(&e, &Exporter::capturingChanged);
        e.setCapturing(true);
        QVERIFY(e.capturing());
        addCards(e, 1);
        QVERIFY(!e.finishCardExport(QDir(dir.path()).filePath("a.zip")).isEmpty());
        QVERIFY(!e.capturing());
        e.setCapturing(true);
        e.beginCardExport(0); // fails: nothing shown
        QVERIFY(!e.capturing());
        QCOMPARE(changed.count(), 4);
    }

    void pdfManyColumnsSpillOver()
    {
        QTemporaryDir dir;
        Exporter e;
        addCards(e, 1);
        QStringList heads;
        QVector<int> types;
        for (int i = 0; i < 120; ++i) {
            heads << QString("column_%1").arg(i);
            types << 1;
        }
        FakeTable model(heads, types, 5);
        const QString path = e.finishPdfExport(QDir(dir.path()).filePath("wide.pdf"), &model, {{"rows", 5}});
        QVERIFY(!path.isEmpty());
        QVERIFY(pdfPageCount(path) >= 3);
    }

    void pdfNoNumberColumns()
    {
        QTemporaryDir dir;
        Exporter e;
        addCards(e, 2);
        FakeTable model({"name", "city"}, {0, 0}, 3);
        const QString path = e.finishPdfExport(QDir(dir.path()).filePath("text.pdf"), &model, {});
        QCOMPARE(pdfPageCount(path), 2);
    }

    void pdfWithoutModel()
    {
        QTemporaryDir dir;
        Exporter e;
        addCards(e, 1);
        QCOMPARE(pdfPageCount(e.finishPdfExport(QDir(dir.path()).filePath("a.pdf"), nullptr, {})), 2);
    }

    void pdfNeedsAChart()
    {
        QTemporaryDir dir;
        Exporter e;
        QSignalSpy failed(&e, &Exporter::exportFailed);
        e.beginCardExport(1);
        e.addCardImage(0, "Line", QVariant());
        QVERIFY(e.finishPdfExport(QDir(dir.path()).filePath("a.pdf"), nullptr, {}).isEmpty());
        QCOMPARE(failed.count(), 1);
        QVERIFY(QDir(dir.path()).entryList(QDir::Files).isEmpty());
    }

    void pdfMissingFolder()
    {
        Exporter e;
        QSignalSpy failed(&e, &Exporter::exportFailed);
        addCards(e, 1);
        QVERIFY(e.finishPdfExport("/no/such/folder/a.pdf", nullptr, {}).isEmpty());
        QCOMPARE(failed.count(), 1);
    }

    void noCardsShown()
    {
        Exporter e;
        QSignalSpy failed(&e, &Exporter::exportFailed);
        e.beginCardExport(0);
        QCOMPARE(failed.count(), 1);
        QVERIFY(!e.busy());
        QVERIFY(!e.lastError().isEmpty());
    }

    void missingFolder()
    {
        Exporter e;
        QSignalSpy failed(&e, &Exporter::exportFailed);
        e.beginCardExport(1);
        e.addCardImage(0, "Line", QVariant::fromValue(solid(10, 10, Qt::white)));
        QVERIFY(e.finishCardExport("/no/such/folder/here/a.zip").isEmpty());
        QCOMPARE(failed.count(), 1);
        QVERIFY(failed.first().first().toString().contains("doesn't exist"));
    }

    void readOnlyFolder()
    {
#ifdef Q_OS_WIN
        QSKIP("Folder permissions work differently on Windows");
#endif
        QTemporaryDir dir;
        QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        if (QFileInfo(dir.path()).isWritable())
            QSKIP("Running as a user that ignores permissions (root)");
        Exporter e;
        QSignalSpy failed(&e, &Exporter::exportFailed);
        e.beginCardExport(1);
        e.addCardImage(0, "Line", QVariant::fromValue(solid(10, 10, Qt::white)));
        QVERIFY(e.finishCardExport(QDir(dir.path()).filePath("a.zip")).isEmpty());
        QCOMPARE(failed.count(), 1);
        QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                              | QFileDevice::ExeOwner);
    }

    void badIndexAndDuplicateCallbacksIgnored()
    {
        QTemporaryDir dir;
        Exporter e;
        e.beginCardExport(1);
        e.addCardImage(5, "Nope", QVariant::fromValue(solid(10, 10, Qt::white)));
        e.addCardImage(-1, "Nope", QVariant::fromValue(solid(10, 10, Qt::white)));
        e.addCardImage(0, "First", QVariant::fromValue(solid(10, 10, Qt::white)));
        e.addCardImage(0, "Second", QVariant::fromValue(solid(10, 10, Qt::white)));
        QCOMPARE(e.receivedCards(), 1);
        const QString path = e.finishCardExport(QDir(dir.path()).filePath("a.zip"));
        QCOMPARE(readZip(path).names, QStringList({"a/01_First.png"}));
    }

    void restartAfterUnfinishedExport()
    {
        Exporter e;
        e.beginCardExport(2);
        e.addCardImage(0, "Line", QVariant::fromValue(solid(10, 10, Qt::white)));
        // Never finished; a new export starts clean.
        e.beginCardExport(1);
        QVERIFY(e.busy());
        QCOMPARE(e.receivedCards(), 0);
    }
};

QTEST_MAIN(TestExporter)
#include "tst_exporter.moc"
