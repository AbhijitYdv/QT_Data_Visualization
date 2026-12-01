#include "datasettablemodel.h"
#include "ivisualizationplugin.h"
#include "pluginmanager.h"
#include "axisticks.h"
#include "seriesbackend.h"

#include <QLineSeries>
#include <QSignalSpy>
#include <QtTest>

namespace {
// cols: label (text), day (date), x (number), y (number)
GraphTable makeTable(int rows)
{
    GraphTable t;
    t.headers = {"label", "day", "x", "y"};
    t.types = {int(CellType::Text), int(CellType::Date), int(CellType::Number),
               int(CellType::Number)};
    for (int i = 0; i < rows; ++i) {
        t.rows << QStringList{QString("r%1").arg(i),
                              QDate(2024, 1, 1).addDays(i).toString(Qt::ISODate),
                              QString::number(rows - i), QString::number(i % 7)};
    }
    return t;
}

QVector<int> allRows(const GraphTable &t)
{
    QVector<int> r;
    for (int i = 0; i < t.rows.size(); ++i)
        r << i;
    return r;
}
} // namespace

class TestXYPlot : public QObject
{
    Q_OBJECT

    PluginManager pm;

    QObject *backendFor(const QString &id, QAbstractItemModel *model, QObject *parent,
                        const QString &x, const QString &y)
    {
        QObject *b = pm.createBackend(id, model, parent);
        if (!b)
            return nullptr;
        b->setProperty("xColumn", x);
        b->setProperty("yColumn", y);
        QMetaObject::invokeMethod(b, "refresh");
        return b;
    }

private slots:
    // ---------- axis ticks (axisticks.h) ----------
    void niceTicks_data()
    {
        QTest::addColumn<double>("lo");
        QTest::addColumn<double>("hi");
        QTest::addColumn<double>("min");
        QTest::addColumn<double>("max");
        QTest::addColumn<QStringList>("labels");
        QTest::addColumn<QString>("unit");
        // The us-cities export: populations 23,000 .. 9,243,050 from zero.
        QTest::newRow("millions") << 0.0 << 9243050.0 << 0.0 << 10e6
                                  << QStringList{"0", "2", "4", "6", "8", "10"} << "millions";
        QTest::newRow("thousands") << 0.0 << 230000.0 << 0.0 << 250000.0
                                   << QStringList{"0", "50", "100", "150", "200", "250"} << "thousands";
        QTest::newRow("small decimals") << 0.0 << 1.0 << 0.0 << 1.0
                                        << QStringList{"0", "0.2", "0.4", "0.6", "0.8", "1"} << "";
        QTest::newRow("quarter steps") << 0.0 << 2.4 << 0.0 << 2.5
                                       << QStringList{"0", "0.5", "1", "1.5", "2", "2.5"} << "";
        QTest::newRow("negative") << -40.0 << 35.0 << -40.0 << 40.0
                                  << QStringList{"-40", "-20", "0", "20", "40"} << "";
        QTest::newRow("plain hundreds") << 120.0 << 980.0 << 0.0 << 1000.0
                                        << QStringList{"0", "200", "400", "600", "800", "1000"} << "";
        QTest::newRow("billions") << 0.0 << 4.2e9 << 0.0 << 5e9
                                  << QStringList{"0", "1", "2", "3", "4", "5"} << "billions";
        QTest::newRow("1.5M steps") << 0.0 << 2.5e6 << 0.0 << 2.5e6
                                    << QStringList{"0", "0.5", "1", "1.5", "2", "2.5"} << "millions";
    }
    void niceTicks()
    {
        QFETCH(double, lo);
        QFETCH(double, hi);
        QFETCH(double, min);
        QFETCH(double, max);
        QFETCH(QStringList, labels);
        QFETCH(QString, unit);
        const AxisTicks::Axis a = AxisTicks::nice(lo, hi);
        QCOMPARE(a.unit, unit);
        QCOMPARE(a.min, min);
        QCOMPARE(a.max, max);
        QCOMPARE(a.labels, labels);
        QCOMPARE(a.values.size(), a.labels.size());
        QVERIFY(a.values.size() <= 6);
        QCOMPARE(a.values.first(), a.min);
        QCOMPARE(a.values.last(), a.max);
        QVERIFY(a.min <= lo && a.max >= hi);
    }

    void inUnit_data()
    {
        QTest::addColumn<double>("value");
        QTest::addColumn<double>("unitSize");
        QTest::addColumn<QString>("text");
        QTest::newRow("8.8M in millions") << 8804000.0 << 1e6 << "8.8";
        QTest::newRow("1.6M in millions") << 1608000.0 << 1e6 << "1.61";
        QTest::newRow("676K in millions") << 676000.0 << 1e6 << "0.676";
        QTest::newRow("23K in millions") << 23000.0 << 1e6 << "0.023";
        QTest::newRow("676K in thousands") << 676000.0 << 1e3 << "676";
        QTest::newRow("whole stays whole") << 2024.0 << 1.0 << "2024";
        QTest::newRow("small") << 0.25 << 1.0 << "0.25";
        QTest::newRow("negative") << -1250000.0 << 1e6 << "-1.25";
        QTest::newRow("zero") << 0.0 << 1e6 << "0";
    }
    void inUnit()
    {
        QFETCH(double, value);
        QFETCH(double, unitSize);
        QFETCH(QString, text);
        QCOMPARE(AxisTicks::inUnit(value, unitSize), text);
    }

    void units()
    {
        double size = 0;
        QString name;
        AxisTicks::unitFor(9999, &size, &name);
        QCOMPARE(name, QString());
        AxisTicks::unitFor(10000, &size, &name);
        QCOMPARE(name, QString("thousands"));
        QCOMPARE(size, 1e3);
        AxisTicks::unitFor(9.2e6, &size, &name);
        QCOMPARE(name, QString("millions"));
        QCOMPARE(AxisTicks::unitSuffix("millions"), QString(" (millions)"));
        QCOMPARE(AxisTicks::unitSuffix(""), QString());
    }

    void compactNumbers_data()
    {
        QTest::addColumn<double>("value");
        QTest::addColumn<QString>("text");
        QTest::newRow("1.55M") << 1550000.0 << "1.55M";
        QTest::newRow("38K") << 38000.0 << "38K";
        QTest::newRow("2.8K") << 2800.0 << "2.8K";
        QTest::newRow("123K") << 123456.0 << "123K";
        QTest::newRow("rounds up a unit") << 999999.0 << "1M";
        QTest::newRow("950") << 950.0 << "950";
        QTest::newRow("12.5") << 12.5 << "12.5";
        QTest::newRow("0.25") << 0.25 << "0.25";
        QTest::newRow("negative") << -12500.0 << "-12.5K";
        QTest::newRow("zero") << 0.0 << "0";
        QTest::newRow("billions") << 4.2e9 << "4.2B";
    }
    void compactNumbers()
    {
        QFETCH(double, value);
        QFETCH(QString, text);
        QCOMPARE(AxisTicks::compact(value), text);
    }

    void niceTicksSingleValueAndBadInput()
    {
        const AxisTicks::Axis one = AxisTicks::nice(5.0, 5.0);
        QVERIFY(one.min < 5.0 && one.max > 5.0);
        QVERIFY(one.labels.size() >= 2);
        const AxisTicks::Axis zero = AxisTicks::nice(0.0, 0.0);
        QVERIFY(zero.min < 0.0 && zero.max > 0.0);
        const AxisTicks::Axis nan = AxisTicks::nice(qQNaN(), 3.0);
        QCOMPARE(nan.min, 0.0);
        QCOMPARE(nan.max, 1.0);
    }

    void yAxisNeverDipsBelowZeroForPositiveData()
    {
        // Same data as the us-cities line/bar charts: all positive, one big outlier.
        GraphTable t;
        t.headers = {"x", "y"};
        t.types = {int(CellType::Number), int(CellType::Number)};
        t.rows = {{"1", "9243050"}, {"2", "1500000"}, {"3", "23000"}};
        DatasetTableModel m;
        m.setSource(t, allRows(t));
        SeriesBackend b(&m);
        b.setXColumn("x");
        b.setYColumn("y");
        b.refresh();
        QVERIFY(b.minY() < 0.0); // the 5% padding alone would go below 0 ...
        const QVariantMap y = b.yAxis();
        QCOMPARE(y.value("min").toDouble(), 0.0); // ... the axis doesn't
        QVERIFY(y.value("max").toDouble() >= 9243050.0);
        QCOMPARE(y.value("labels").toStringList().first(), QString("0"));
        QCOMPARE(y.value("labels").toStringList().last(), QString("10"));
        QCOMPARE(y.value("unit").toString(), QString("millions"));
        QCOMPARE(y.value("unitSize").toDouble(), 1e6);
        QCOMPARE(b.yAxisFromZero().value("min").toDouble(), 0.0);
    }

    void initTestCase()
    {
        pm.loadFrom(LINE_PLUGIN_DIR);
        pm.loadFrom(AREA_PLUGIN_DIR);
        pm.loadFrom(SCATTER_PLUGIN_DIR);
        QVERIFY2(pm.has("core.viz.line") && pm.has("core.viz.area") && pm.has("core.viz.scatter"),
                 qPrintable(pm.errors().join('\n')));
    }

    void viewsAreEmbedded()
    {
        for (const char *path : {":/plugins/linechart_plugin/LineChart.qml",
                                 ":/plugins/areachart_plugin/AreaChart.qml",
                                 ":/plugins/scatterplot_plugin/ScatterPlot.qml",
                                 ":/plugins/linechart_plugin/icon.svg"})
            QVERIFY2(QFile::exists(path), path);
        QCOMPARE(pm.qmlSource("core.viz.scatter"),
                 QUrl("qrc:/plugins/scatterplot_plugin/ScatterPlot.qml"));
    }

    void thinKeepsPeaks()
    {
        QList<QPointF> pts;
        for (int i = 0; i < 10000; ++i)
            pts << QPointF(i, i == 4321 ? 999 : (i == 777 ? -999 : 0));
        const QList<QPointF> t = SeriesBackend::thin(pts, 2000);
        QVERIFY(t.size() <= 2000);
        bool hi = false, lo = false;
        for (const QPointF &p : t) {
            hi |= p.y() == 999;
            lo |= p.y() == -999;
        }
        QVERIFY(hi && lo);
        QCOMPARE(SeriesBackend::thin(pts.mid(0, 50), 2000).size(), 50); // small: untouched
    }

    void sampleIsEven()
    {
        QList<QPointF> pts;
        for (int i = 0; i < 100; ++i)
            pts << QPointF(i, i);
        const QList<QPointF> s = SeriesBackend::sample(pts, 10);
        QCOMPARE(s.size(), 10);
        QCOMPARE(s.at(1).x(), 10.0);
        QCOMPARE(s.last().x(), 90.0);
    }

    void lineSortsAndPads()
    {
        DatasetTableModel model;
        const GraphTable t = makeTable(5); // x = 5,4,3,2,1  y = 0,1,2,3,4
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = backendFor("core.viz.line", &model, &parent, "x", "y");
        QVERIFY(b);
        QCOMPARE(b->property("pointCount").toInt(), 5);
        QCOMPARE(b->property("plottedCount").toInt(), 5);
        QCOMPARE(b->property("minX").toDouble(), 1.0 - 0.2); // 5% of span 4
        QCOMPARE(b->property("maxX").toDouble(), 5.0 + 0.2);
        QCOMPARE(b->property("dataMinY").toDouble(), 0.0);
        QCOMPARE(b->property("dataMaxY").toDouble(), 4.0);

        QLineSeries series;
        QMetaObject::invokeMethod(b, "fillSeries", Q_ARG(QObject *, &series));
        QCOMPARE(series.count(), 5);
        QCOMPARE(series.at(0), QPointF(1, 4)); // sorted by X
        QCOMPARE(series.at(4), QPointF(5, 0));
    }

    void largeDataLineThinsScatterSamples()
    {
        DatasetTableModel model;
        const GraphTable t = makeTable(20000);
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *line = backendFor("core.viz.line", &model, &parent, "Row #", "y");
        QObject *scatter = backendFor("core.viz.scatter", &model, &parent, "Row #", "y");
        QCOMPARE(line->property("pointCount").toInt(), 20000);
        QVERIFY(line->property("plottedCount").toInt() <= 2000);
        QCOMPARE(scatter->property("plottedCount").toInt(), 5000);
    }

    void dateAxisAndDayPadding()
    {
        DatasetTableModel model;
        GraphTable t = makeTable(1);
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = backendFor("core.viz.area", &model, &parent, "day", "y");
        QVERIFY(b->property("xIsDate").toBool());
        // One point: X padded by one day each side.
        QCOMPARE(b->property("maxX").toDouble() - b->property("minX").toDouble(),
                 2 * 86400000.0);
    }

    void followsModelAndColumns()
    {
        DatasetTableModel model;
        const GraphTable t = makeTable(10);
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = backendFor("core.viz.line", &model, &parent, "Row #", "y");
        QCOMPARE(b->property("pointCount").toInt(), 10);

        QSignalSpy changed(b, SIGNAL(changed()));
        model.setSource(t, {0, 1, 2}); // filter
        QVERIFY(changed.wait(1000));
        QCOMPARE(b->property("pointCount").toInt(), 3);

        b->setProperty("yColumn", "label"); // text: nothing to plot
        QVERIFY(changed.wait(1000));
        QCOMPARE(b->property("pointCount").toInt(), 0);
    }

    void fillSeriesIgnoresNonSeries()
    {
        DatasetTableModel model;
        QObject parent;
        QObject *b = pm.createBackend("core.viz.line", &model, &parent);
        QObject notASeries;
        QMetaObject::invokeMethod(b, "fillSeries", Q_ARG(QObject *, &notASeries));
        QMetaObject::invokeMethod(b, "fillSeries", Q_ARG(QObject *, nullptr));
    }
};

QTEST_MAIN(TestXYPlot)
#include "tst_xyplot.moc"
