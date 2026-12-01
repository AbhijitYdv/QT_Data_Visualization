#include "datasettablemodel.h"
#include "ivisualizationplugin.h"
#include "pluginmanager.h"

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
        // x counts down so sorting by X reverses file order
        t.rows << QStringList{QString("r%1").arg(i),
                              QDate(2024, 1, 1).addDays(i).toString(Qt::ISODate),
                              QString::number(rows - i), QString::number(i * 10)};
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

QList<double> values(QObject *b)
{
    QList<double> out;
    for (const QVariant &v : b->property("values").toList())
        out << v.toDouble();
    return out;
}
} // namespace

class TestBarChart : public QObject
{
    Q_OBJECT

    PluginManager pm;
    IVisualizationPlugin *viz = nullptr;

private slots:
    void initTestCase()
    {
        pm.loadFrom(BAR_PLUGIN_DIR);
        viz = pm.visualization("core.viz.bar");
        QVERIFY2(viz, qPrintable(pm.errors().join('\n')));
    }

    void metadataAndView()
    {
        QCOMPARE(viz->metadata().displayName, QString("Bar chart"));
        QCOMPARE(viz->qmlSource(), QUrl("qrc:/plugins/barchart_plugin/BarChart.qml"));
        QVERIFY(QFile::exists(":/plugins/barchart_plugin/BarChart.qml"));
        QVERIFY(QFile::exists(":/plugins/barchart_plugin/icon.svg"));
        QCOMPARE(viz->defaultConfig().value("maxBars").toInt(), 50);
    }

    void oneBarPerPointSortedByX()
    {
        DatasetTableModel model;
        const GraphTable t = makeTable(5);
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = viz->createBackend(&model, &parent);
        b->setProperty("xColumn", "x");
        b->setProperty("yColumn", "y");
        QMetaObject::invokeMethod(b, "refresh");

        QCOMPARE(b->property("labels").toStringList(), (QStringList{"1", "2", "3", "4", "5"}));
        QCOMPARE(values(b), (QList<double>{40, 30, 20, 10, 0}));
        QCOMPARE(b->property("grouped").toBool(), false);
        QCOMPARE(b->property("dataMinY").toDouble(), 0.0);
        QCOMPARE(b->property("dataMaxY").toDouble(), 40.0);
        QCOMPARE(b->property("minY").toDouble(), -2.0); // padded 5% for the axis
        QCOMPARE(b->property("maxY").toDouble(), 42.0);
    }

    // ---------- hover ----------
    static QVariantMap info(QObject *b, const char *method, int index)
    {
        QVariantMap out;
        QMetaObject::invokeMethod(b, method, Q_RETURN_ARG(QVariantMap, out), Q_ARG(int, index));
        return out;
    }

    void hoverNearestPointAndInfo()
    {
        DatasetTableModel model;
        const GraphTable t = makeTable(5); // x 5..1, y 0..40, labels r0..r4
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = viz->createBackend(&model, &parent);
        b->setProperty("xColumn", "x");
        b->setProperty("yColumn", "y");
        QMetaObject::invokeMethod(b, "refresh");

        // Points sorted by X: (1,40) (2,30) (3,20) (4,10) (5,0); 1 px = 0.1 x, 1 y.
        auto nearest = [&](double x, double y, double maxPx) {
            int i = -2;
            QMetaObject::invokeMethod(b, "nearestPoint", Q_RETURN_ARG(int, i), Q_ARG(double, x),
                                      Q_ARG(double, y), Q_ARG(double, 0.1), Q_ARG(double, 1.0),
                                      Q_ARG(double, maxPx));
            return i;
        };
        QCOMPARE(nearest(2.05, 29.0, 24), 1);  // 0.5 px and 1 px away from (2,30)
        QCOMPARE(nearest(2.6, 25.0, 24), 2);   // closer to (3,20) than (2,30) on screen
        QCOMPARE(nearest(2.6, 25.0, 3), -1);   // nothing within 3 px

        const QVariantMap p = info(b, "pointInfo", 1);
        QCOMPARE(p.value("x").toDouble(), 2.0);
        QCOMPARE(p.value("y").toDouble(), 30.0);
        QCOMPARE(p.value("title").toString(), QString("y: 30"));
        const QStringList lines = p.value("lines").toStringList();
        QCOMPARE(lines.value(0), QString("x: 2"));
        // The rest of that row (r1: day 2024-01-02), X and Y left out.
        QVERIFY(lines.contains("label: r3"));
        for (const QString &line : lines)
            QVERIFY(!line.startsWith("y:")); // Y is the title, not repeated
        QVERIFY(info(b, "pointInfo", 99).isEmpty());

        // One point per bar: barInfo is that point.
        QCOMPARE(info(b, "barInfo", 1).value("title").toString(), QString("y: 30"));
    }

    void hoverDatesAndRowNumbers()
    {
        DatasetTableModel model;
        const GraphTable t = makeTable(3);
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = viz->createBackend(&model, &parent);
        b->setProperty("xColumn", "day");
        b->setProperty("yColumn", "y");
        QMetaObject::invokeMethod(b, "refresh");
        QCOMPARE(info(b, "pointInfo", 0).value("lines").toStringList().value(0),
                 QString("day: Jan 1, 2024"));

        b->setProperty("xColumn", "Row #");
        QMetaObject::invokeMethod(b, "refresh");
        QCOMPARE(info(b, "pointInfo", 2).value("lines").toStringList().value(0), QString("Row #: 3"));
    }

    void labelsUseUnits()
    {
        GraphTable t;
        t.headers = {"x", "y"};
        t.types = {int(CellType::Number), int(CellType::Number)};
        t.rows = {{"2024", "1"}, {"23000", "2"}, {"1550000", "3"}};
        DatasetTableModel model;
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = viz->createBackend(&model, &parent);
        b->setProperty("xColumn", "x");
        b->setProperty("yColumn", "y");
        QMetaObject::invokeMethod(b, "refresh");
        // Exact categories, short display labels (years stay as they are).
        QCOMPARE(b->property("labels").toStringList(), (QStringList{"2024", "23000", "1550000"}));
        // One unit for all bars, from the largest (1,550,000 -> millions).
        QCOMPARE(b->property("xUnit").toString(), QString("millions"));
        QCOMPARE(b->property("displayLabels").toStringList(), (QStringList{"0.00202", "0.023", "1.55"}));
        QCOMPARE(b->property("valueLabels").toStringList(), (QStringList{"1", "2", "3"}));

        // Small numbers (years) keep their exact labels and no unit.
        t.rows = {{"2023", "1500000"}, {"2024", "2500000"}};
        model.setSource(t, allRows(t));
        QMetaObject::invokeMethod(b, "refresh");
        QCOMPARE(b->property("xUnit").toString(), QString());
        QCOMPARE(b->property("displayLabels").toStringList(), (QStringList{"2023", "2024"}));
        // Values in the Y axis unit (0..3 million -> millions).
        QCOMPARE(b->property("valueLabels").toStringList(), (QStringList{"1.5", "2.5"}));
    }

    void hoverGroupedBar()
    {
        DatasetTableModel model;
        const GraphTable t = makeTable(100); // 100 points, 50 bars of 2
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = viz->createBackend(&model, &parent);
        b->setProperty("xColumn", "x");
        b->setProperty("yColumn", "y");
        QMetaObject::invokeMethod(b, "refresh");
        QVERIFY(b->property("grouped").toBool());
        // First bar: x 1 and 2 -> y 990 and 980, average 985.
        const QVariantMap bar = info(b, "barInfo", 0);
        QCOMPARE(bar.value("title").toString(), QString("y: 985"));
        QCOMPARE(bar.value("lines").toStringList(),
                 (QStringList{"Average of 2 rows", "x: 1 to 2", "Min 980 · Max 990"}));
        QVERIFY(info(b, "barInfo", 50).isEmpty());
    }

    void rowNumberXIgnoresTableSort()
    {
        DatasetTableModel model;
        const GraphTable t = makeTable(4);
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = viz->createBackend(&model, &parent);
        b->setProperty("xColumn", "Row #"); // not a column -> row number
        b->setProperty("yColumn", "y");
        QMetaObject::invokeMethod(b, "refresh");
        const QList<double> before = values(b);
        QCOMPARE(before, (QList<double>{0, 10, 20, 30}));

        model.sortByColumn(3); // ascending
        model.sortByColumn(3); // descending
        QMetaObject::invokeMethod(b, "refresh");
        QCOMPARE(values(b), before);
        QCOMPARE(b->property("labels").toStringList(), (QStringList{"1", "2", "3", "4"}));
    }

    void dateLabels()
    {
        DatasetTableModel model;
        const GraphTable t = makeTable(3);
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = viz->createBackend(&model, &parent);
        b->setProperty("xColumn", "day");
        b->setProperty("yColumn", "y");
        QMetaObject::invokeMethod(b, "refresh");
        QVERIFY(b->property("xIsDate").toBool());
        QCOMPARE(b->property("labels").toStringList(), (QStringList{"01-01", "01-02", "01-03"}));
    }

    void largeDataIsGroupedAndAveraged()
    {
        DatasetTableModel model;
        const GraphTable t = makeTable(100);
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = viz->createBackend(&model, &parent);
        b->setProperty("xColumn", "Row #");
        b->setProperty("yColumn", "y");
        QMetaObject::invokeMethod(b, "refresh");
        QVERIFY(b->property("grouped").toBool());
        const QList<double> v = values(b);
        QCOMPARE(v.size(), 50);
        QCOMPARE(v.first(), 5.0);   // avg(0, 10)
        QCOMPARE(v.last(), 985.0);  // avg(980, 990)
        QCOMPARE(b->property("pointCount").toInt(), 100);
    }

    void skipsBadValuesAndFollowsFilter()
    {
        DatasetTableModel model;
        GraphTable t = makeTable(4);
        t.rows[1][3] = "n/a";
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = viz->createBackend(&model, &parent);
        b->setProperty("xColumn", "Row #");
        b->setProperty("yColumn", "y");
        QMetaObject::invokeMethod(b, "refresh");
        // Row 2 (n/a) skipped, but still counted for row numbers.
        QCOMPARE(b->property("labels").toStringList(), (QStringList{"1", "3", "4"}));

        // Filter change in the app = setSource with fewer rows -> auto refresh.
        QSignalSpy changed(b, SIGNAL(changed()));
        model.setSource(t, {0, 3});
        QVERIFY(changed.wait(1000));
        QCOMPARE(values(b), (QList<double>{0, 30}));
    }

    void textOrMissingYGivesNoBars()
    {
        DatasetTableModel model;
        const GraphTable t = makeTable(3);
        model.setSource(t, allRows(t));
        QObject parent;
        QObject *b = viz->createBackend(&model, &parent);
        b->setProperty("yColumn", "label");
        QMetaObject::invokeMethod(b, "refresh");
        QCOMPARE(b->property("pointCount").toInt(), 0);
        b->setProperty("yColumn", "nope");
        QMetaObject::invokeMethod(b, "refresh");
        QCOMPARE(b->property("pointCount").toInt(), 0);

        QObject *noModel = viz->createBackend(nullptr, &parent);
        QCOMPARE(noModel->property("pointCount").toInt(), 0);
    }
};

QTEST_GUILESS_MAIN(TestBarChart)
#include "tst_barchart.moc"
