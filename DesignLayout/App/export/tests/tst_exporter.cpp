#include "exporter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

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

    // ---------- per-card PNGs ----------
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

        const QString path = e.finishCardExport(QUrl::fromLocalFile(dir.path()), "sales.csv");
        QVERIFY(!path.isEmpty());
        QCOMPARE(failed.count(), 0);
        QCOMPARE(done.count(), 1);
        QCOMPARE(done.first().first().toString(), path);
        QVERIFY(!e.busy());
        QVERIFY(e.lastError().isEmpty());

        QCOMPARE(QFileInfo(path).fileName(), QString("DataScope_sales_20261123-1630"));
        const QStringList files = QDir(path).entryList(QDir::Files, QDir::Name);
        QCOMPARE(files, QStringList({"01_Line_chart.png", "02_Histogram_·_Price.png", "03_Pie_chart.png"}));

        const QImage first(QDir(path).filePath(files.first()));
        QCOMPARE(first.size(), QSize(800, 560));
        QCOMPARE(QColor(first.pixel(10, 10)), QColor(Qt::red));
    }

    void secondExportGetsNewFolder()
    {
        QTemporaryDir dir;
        Exporter e;
        e.setClock(fixedTime());
        for (int run = 0; run < 2; ++run) {
            e.beginCardExport(1);
            e.addCardImage(0, "Bar chart", QVariant::fromValue(solid(10, 10, Qt::white)));
            QVERIFY(!e.finishCardExport(dir.path(), "sales.csv").isEmpty());
        }
        QCOMPARE(QDir(dir.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name),
                 QStringList({"DataScope_sales_20261123-1630", "DataScope_sales_20261123-1630_2"}));
    }

    void failedGrabIsSkipped()
    {
        QTemporaryDir dir;
        Exporter e;
        QSignalSpy done(&e, &Exporter::exportFinished);
        e.beginCardExport(2);
        e.addCardImage(0, "Line chart", QVariant());   // grab failed
        e.addCardImage(1, "Bar chart", QVariant::fromValue(solid(10, 10, Qt::white)));
        const QString path = e.finishCardExport(dir.path(), "a.csv");
        QVERIFY(!path.isEmpty());
        QCOMPARE(done.count(), 1);
        QCOMPARE(QDir(path).entryList(QDir::Files), QStringList({"01_Bar_chart.png"}));
        QVERIFY(e.lastError().contains("1 chart"));
    }

    void allGrabsFailed()
    {
        QTemporaryDir dir;
        Exporter e;
        QSignalSpy failed(&e, &Exporter::exportFailed);
        e.beginCardExport(1);
        e.addCardImage(0, "Line chart", QVariant());
        QVERIFY(e.finishCardExport(dir.path(), "a.csv").isEmpty());
        QCOMPARE(failed.count(), 1);
        QVERIFY(!e.busy());
        // The empty folder is cleaned up.
        QVERIFY(QDir(dir.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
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
        QVERIFY(e.finishCardExport("/no/such/folder/here", "a.csv").isEmpty());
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
        QVERIFY(e.finishCardExport(dir.path(), "a.csv").isEmpty());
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
        const QString path = e.finishCardExport(dir.path(), "a.csv");
        QCOMPARE(QDir(path).entryList(QDir::Files), QStringList({"01_First.png"}));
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

QTEST_GUILESS_MAIN(TestExporter)
#include "tst_exporter.moc"
