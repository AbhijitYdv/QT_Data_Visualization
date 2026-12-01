#include "columnstats.h"

#include <QStandardItemModel>
#include <QTest>

#include <cmath>
#include <limits>

// A small model that publishes the same named roles as DatasetTableModel.
class FakeDatasetModel : public QStandardItemModel
{
public:
    enum { ValueRole = Qt::UserRole + 2, ColumnTypeRole = Qt::UserRole + 4 };

    FakeDatasetModel(const QStringList &headers, const QVector<int> &types,
                     const QList<QVariantList> &rows)
        : m_types(types)
    {
        setColumnCount(int(headers.size()));
        setHorizontalHeaderLabels(headers);
        for (const QVariantList &row : rows) {
            QList<QStandardItem *> items;
            for (const QVariant &v : row) {
                auto *item = new QStandardItem(v.toString());
                item->setData(v, ValueRole);
                items << item;
            }
            appendRow(items);
        }
    }

    QVariant headerData(int section, Qt::Orientation o, int role) const override
    {
        if (o == Qt::Horizontal && role == ColumnTypeRole)
            return m_types.value(section);
        return QStandardItemModel::headerData(section, o, role);
    }

    QHash<int, QByteArray> roleNames() const override
    {
        auto names = QStandardItemModel::roleNames();
        names[ValueRole] = "value";
        names[ColumnTypeRole] = "columnType";
        return names;
    }

private:
    QVector<int> m_types;
};

class TestColumnStats : public QObject
{
    Q_OBJECT

private slots:
    // Expected values checked against numpy.percentile / pandas.describe.
    void fiveNumber_data()
    {
        QTest::addColumn<QVector<double>>("values");
        QTest::addColumn<QVector<double>>("expected"); // min q1 median q3 max
        QTest::newRow("1..10") << QVector<double>{1, 2, 3, 4, 5, 6, 7, 8, 9, 10}
                               << QVector<double>{1, 3.25, 5.5, 7.75, 10};
        QTest::newRow("unsorted odd") << QVector<double>{9, 1, 5, 3, 7}
                                      << QVector<double>{1, 3, 5, 7, 9};
        QTest::newRow("single") << QVector<double>{7} << QVector<double>{7, 7, 7, 7, 7};
        QTest::newRow("two") << QVector<double>{1, 2} << QVector<double>{1, 1.25, 1.5, 1.75, 2};
        QTest::newRow("negatives") << QVector<double>{-5, -1, 0, 2, 10, 4}
                                   << QVector<double>{-5, -0.75, 1, 3.5, 10};
        QTest::newRow("all same") << QVector<double>{3, 3, 3} << QVector<double>{3, 3, 3, 3, 3};
    }
    void fiveNumber()
    {
        QFETCH(QVector<double>, values);
        QFETCH(QVector<double>, expected);
        const ColumnStats::FiveNumber s = ColumnStats::fiveNumber(values);
        QVERIFY(s.valid);
        QCOMPARE(s.min, expected[0]);
        QCOMPARE(s.q1, expected[1]);
        QCOMPARE(s.median, expected[2]);
        QCOMPARE(s.q3, expected[3]);
        QCOMPARE(s.max, expected[4]);
    }

    void emptyIsInvalid()
    {
        QVERIFY(!ColumnStats::fiveNumber({}).valid);
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();
        QVERIFY(!ColumnStats::fiveNumber({nan, inf, -inf}).valid);
    }

    void nanAndInfinityIgnored()
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const auto s = ColumnStats::fiveNumber({nan, 1, 2, 3, std::numeric_limits<double>::infinity()});
        QCOMPARE(s.min, 1.0);
        QCOMPARE(s.median, 2.0);
        QCOMPARE(s.max, 3.0);
    }

    void summarizeNumberColumnsOnly()
    {
        // name (text), price (number), date (date), qty (number)
        FakeDatasetModel model({"name", "price", "date", "qty"}, {0, 1, 2, 1},
                               {{"a", 10.0, 1.7e12, 1.0},
                                {"b", 20.0, 1.7e12, QVariant()},   // qty missing
                                {"c", QVariant(), 1.7e12, 3.0},    // price missing
                                {"d", 40.0, 1.7e12, 4.0}});
        const auto out = ColumnStats::summarize(&model);
        QCOMPARE(out.size(), 2);

        QCOMPARE(out[0].name, QString("price"));
        QCOMPARE(out[0].count, 3);
        QCOMPARE(out[0].missing, 1);
        QCOMPARE(out[0].stats.min, 10.0);
        QCOMPARE(out[0].stats.median, 20.0);
        QCOMPARE(out[0].stats.max, 40.0);

        QCOMPARE(out[1].name, QString("qty"));
        QCOMPARE(out[1].count, 3);
        QCOMPARE(out[1].missing, 1);
        QCOMPARE(out[1].stats.q1, 2.0);
        QCOMPARE(out[1].stats.median, 3.0);
    }

    void columnWithNoNumbers()
    {
        FakeDatasetModel model({"x"}, {1}, {{QVariant()}, {QVariant()}});
        const auto out = ColumnStats::summarize(&model);
        QCOMPARE(out.size(), 1);
        QCOMPARE(out[0].count, 0);
        QCOMPARE(out[0].missing, 2);
        QVERIFY(!out[0].stats.valid);
    }

    void noRows()
    {
        FakeDatasetModel model({"x", "y"}, {1, 0}, {});
        const auto out = ColumnStats::summarize(&model);
        QCOMPARE(out.size(), 1);
        QCOMPARE(out[0].count, 0);
        QCOMPARE(out[0].missing, 0);
    }

    void modelWithoutRolesGivesNothing()
    {
        QStandardItemModel plain(2, 2);
        QVERIFY(ColumnStats::summarize(&plain).isEmpty());
        QVERIFY(ColumnStats::summarize(nullptr).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestColumnStats)
#include "tst_columnstats.moc"
