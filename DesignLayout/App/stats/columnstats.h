#ifndef COLUMNSTATS_H
#define COLUMNSTATS_H

#include <QString>
#include <QVector>

class QAbstractItemModel;

// Per-column numbers for the PDF summary page (and later the data checker).
// No QObject or UI here, so it is safe on any thread and unit-tested on its
// own (tests/tst_columnstats.cpp).
namespace ColumnStats {

// Quartiles use linear interpolation between the two nearest values (the
// method pandas, NumPy and Excel's QUARTILE.INC use by default), so the
// numbers match what someone checking the data in those tools would get.
struct FiveNumber
{
    bool valid = false; // false when there are no values
    double min = 0.0;
    double q1 = 0.0;
    double median = 0.0;
    double q3 = 0.0;
    double max = 0.0;
    double mean = 0.0;
};

struct ColumnSummary
{
    QString name;
    int count = 0;    // cells with a usable number
    int missing = 0;  // empty cells, or text that isn't a number
    FiveNumber stats;
    // An identifier rather than a measurement: named like one ("id", "row",
    // "user_id", ...) or holding 1, 2, 3 ... (or 0, 1, 2 ...) in row order.
    // A five-number summary of it means nothing, so the PDF leaves it out.
    bool isId = false;
};

// The name test used for isId ("id", "ID", "row #", "index", "customer_id" ...).
bool looksLikeIdName(const QString &name);
// The value test used for isId: whole numbers counting up by 1 from 0 or 1.
bool looksLikeRowNumbers(const QVector<double> &valuesInRowOrder);

// NaN and infinite values are ignored.
FiveNumber fiveNumber(QVector<double> values);

// One summary per number column of `model`, in column order. Reads the roles
// the dataset model publishes by name ("columnType" on the header, "value" on
// each cell), so it works on the filtered rows that the charts show.
// Date and text columns are left out.
QVector<ColumnSummary> summarize(const QAbstractItemModel *model);

} // namespace ColumnStats

#endif // COLUMNSTATS_H
