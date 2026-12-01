#include "columnstats.h"

#include <QAbstractItemModel>

#include <algorithm>
#include <cmath>

namespace ColumnStats {

namespace {

constexpr int kNumberType = 1; // CellType::Number

int roleByName(const QAbstractItemModel *model, const QByteArray &name)
{
    const QHash<int, QByteArray> names = model->roleNames();
    for (auto it = names.cbegin(); it != names.cend(); ++it) {
        if (it.value() == name)
            return it.key();
    }
    return -1;
}

// Value at fraction p (0..1) of sorted values, interpolating between neighbours.
double quantile(const QVector<double> &sorted, double p)
{
    const double pos = p * double(sorted.size() - 1);
    const auto lower = qsizetype(std::floor(pos));
    const auto upper = qsizetype(std::ceil(pos));
    const double fraction = pos - double(lower);
    return sorted[lower] + (sorted[upper] - sorted[lower]) * fraction;
}

} // namespace

FiveNumber fiveNumber(QVector<double> values)
{
    values.erase(std::remove_if(values.begin(), values.end(),
                                [](double v) { return !std::isfinite(v); }),
                 values.end());
    FiveNumber out;
    if (values.isEmpty())
        return out;

    std::sort(values.begin(), values.end());
    out.valid = true;
    out.min = values.first();
    out.q1 = quantile(values, 0.25);
    out.median = quantile(values, 0.5);
    out.q3 = quantile(values, 0.75);
    out.max = values.last();
    return out;
}

QVector<ColumnSummary> summarize(const QAbstractItemModel *model)
{
    QVector<ColumnSummary> out;
    if (!model)
        return out;
    const int typeRole = roleByName(model, "columnType");
    const int valueRole = roleByName(model, "value");
    if (typeRole < 0 || valueRole < 0)
        return out;

    const int rows = model->rowCount();
    for (int c = 0; c < model->columnCount(); ++c) {
        if (model->headerData(c, Qt::Horizontal, typeRole).toInt() != kNumberType)
            continue;

        ColumnSummary column;
        column.name = model->headerData(c, Qt::Horizontal).toString();
        QVector<double> values;
        values.reserve(rows);
        for (int r = 0; r < rows; ++r) {
            const QVariant v = model->data(model->index(r, c), valueRole);
            bool ok = false;
            const double d = v.isValid() ? v.toDouble(&ok) : 0.0;
            if (ok && std::isfinite(d))
                values << d;
            else
                ++column.missing;
        }
        column.count = int(values.size());
        column.stats = fiveNumber(std::move(values));
        out << column;
    }
    return out;
}

} // namespace ColumnStats
