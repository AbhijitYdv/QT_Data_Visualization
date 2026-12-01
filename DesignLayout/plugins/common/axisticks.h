#ifndef AXISTICKS_H
#define AXISTICKS_H

#include <QList>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <cmath>

// Round axis ticks in a unit, for the chart plugins:
//   0, 2, 4 ... 10 with the axis titled "population (millions)",
//   instead of 9.24305e+06, 7.31123e+06 ...
// QtCharts' ValueAxis can only format labels with printf, so the views draw
// these on a CategoryAxis (labels placed on the tick values).
// Header-only: no QObject, unit-tested in common/tests/tst_xyplot.cpp.
namespace AxisTicks {

struct Axis
{
    double min = 0.0;
    double max = 1.0;
    QList<double> values; // tick positions, min..max
    QStringList labels;   // one per value, in `unit` ("2" for 2,000,000 in millions)
    QString unit;         // "thousands" / "millions" / "billions" / "trillions", or ""
    double unitSize = 1.0; // what one label step of 1 means (1e6 for millions)
};

// The unit for numbers up to `largest`: 10,000+ in thousands, then millions,
// billions, trillions; smaller numbers have no unit (size 1, "").
inline void unitFor(double largest, double *size, QString *name)
{
    struct Unit { double from; double size; const char *name; };
    static const Unit units[] = {{1e12, 1e12, "trillions"}, {1e9, 1e9, "billions"},
                                 {1e6, 1e6, "millions"}, {1e4, 1e3, "thousands"}};
    for (const Unit &u : units) {
        if (largest >= u.from) {
            *size = u.size;
            *name = QString::fromLatin1(u.name);
            return;
        }
    }
    *size = 1.0;
    name->clear();
}

// A number in a unit with at most 3 significant digits and no suffix, for
// labels next to an axis titled with that unit: 8,804,000 in millions -> "8.8",
// 23,000 in millions -> "0.023", 676,000 in thousands -> "676".
inline QString inUnit(double value, double unitSize)
{
    if (!std::isfinite(value))
        return QStringLiteral("–");
    const double v = value / (unitSize > 0.0 ? unitSize : 1.0);
    if (v == 0.0)
        return QStringLiteral("0");
    const double magnitude = std::fabs(v);
    // 3 significant digits, but whole numbers stay whole (676, 2024).
    const int digits = magnitude >= 100 ? 0 : std::max(0, 2 - int(std::floor(std::log10(magnitude))));
    QString text = QString::number(v, 'f', std::min(digits, 6));
    if (text.contains(QLatin1Char('.'))) {
        while (text.endsWith(QLatin1Char('0')))
            text.chop(1);
        if (text.endsWith(QLatin1Char('.')))
            text.chop(1);
    }
    return text == QLatin1String("-0") ? QStringLiteral("0") : text;
}

// " (millions)" for an axis title, "" when there is no unit.
inline QString unitSuffix(const QString &unit)
{
    return unit.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(unit);
}

// The smallest "nice" step (1, 2, 2.5 or 5 x 10^k) that is at least `rough`.
inline double niceStep(double rough)
{
    if (!(rough > 0.0) || !std::isfinite(rough))
        return 1.0;
    const double power = std::pow(10.0, std::floor(std::log10(rough)));
    for (const double m : {1.0, 2.0, 2.5, 5.0, 10.0}) {
        if (m * power >= rough * (1.0 - 1e-9))
            return m * power;
    }
    return 10.0 * power;
}

// Fewest decimals that show `x` exactly (up to `maxDecimals`).
inline int decimalsFor(double x, int maxDecimals = 3)
{
    for (int d = 0; d < maxDecimals; ++d) {
        const double scaled = x * std::pow(10.0, d);
        if (std::fabs(scaled - std::round(scaled)) < 1e-6)
            return d;
    }
    return maxDecimals;
}

// "2M", "250K", "1.5B", "0.25", "-40". The unit comes from the largest
// value on the axis, so every label on one axis uses the same unit.
inline QString shortLabel(double value, double step, double largest)
{
    if (std::fabs(value) < step * 1e-9)
        return QStringLiteral("0");
    struct Unit { double size; const char *suffix; };
    static const Unit units[] = {{1e12, "T"}, {1e9, "B"}, {1e6, "M"}, {1e4, "K"}};
    double size = 1.0;
    QString suffix;
    for (const Unit &u : units) {
        if (largest >= u.size) {
            size = u.size >= 1e4 && u.size < 1e6 ? 1e3 : u.size; // 10K+ shown in thousands
            suffix = QString::fromLatin1(u.suffix);
            break;
        }
    }
    QString text = QString::number(value / size, 'f', decimalsFor(step / size));
    if (text.contains(QLatin1Char('.'))) { // "1.0" -> "1", "1.50" -> "1.5"
        while (text.endsWith(QLatin1Char('0')))
            text.chop(1);
        if (text.endsWith(QLatin1Char('.')))
            text.chop(1);
    }
    return text + suffix;
}

// Ticks covering lo..hi with at most `maxTicks` labels.
inline Axis nice(double lo, double hi, int maxTicks = 6)
{
    Axis axis;
    if (!std::isfinite(lo) || !std::isfinite(hi))
        lo = 0.0, hi = 1.0;
    if (lo > hi)
        std::swap(lo, hi);
    if (hi - lo < 1e-12 * std::max(1.0, std::fabs(hi))) {
        // One value: give it some room either side.
        const double room = lo == 0.0 ? 1.0 : std::fabs(lo) * 0.1;
        lo -= room;
        hi += room;
    }
    maxTicks = std::max(2, maxTicks);
    const double step = niceStep((hi - lo) / (maxTicks - 1));
    axis.min = std::floor(lo / step + 1e-9) * step;
    axis.max = std::ceil(hi / step - 1e-9) * step;

    const double largest = std::max(std::fabs(axis.min), std::fabs(axis.max));
    unitFor(largest, &axis.unitSize, &axis.unit);
    const int decimals = decimalsFor(step / axis.unitSize);
    const int count = int(std::lround((axis.max - axis.min) / step));
    for (int i = 0; i <= count; ++i) {
        double v = axis.min + i * step;
        if (std::fabs(v) < step * 1e-9)
            v = 0.0;
        // Plain numbers in the axis unit (the unit goes in the axis title).
        QString label = std::fabs(v) < step * 1e-9
                            ? QStringLiteral("0")
                            : QString::number(v / axis.unitSize, 'f', decimals);
        if (label.contains(QLatin1Char('.'))) {
            while (label.endsWith(QLatin1Char('0')))
                label.chop(1);
            if (label.endsWith(QLatin1Char('.')))
                label.chop(1);
        }
        if (!axis.labels.isEmpty() && axis.labels.last() == label)
            continue; // CategoryAxis needs unique labels
        axis.values << v;
        axis.labels << label;
    }
    return axis;
}

// A number in full for tooltips: "1,550,000", "-74.906", "0.25"
// (thousands separators, up to 4 decimals, no trailing zeros).
inline QString fullNumber(double value, int maxDecimals = 4)
{
    if (!std::isfinite(value))
        return QStringLiteral("–");
    if (value != 0.0 && (std::fabs(value) >= 1e15 || std::fabs(value) < 1e-4))
        return QString::number(value, 'g', 4);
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

// A number in at most 3 significant digits with a unit, for labels on bars:
// "1.55M", "38K", "2.8K", "950", "0.25", "-12.5K".
inline QString compact(double value)
{
    if (!std::isfinite(value))
        return QStringLiteral("–");
    if (value == 0.0)
        return QStringLiteral("0");
    struct Unit { double size; const char *suffix; };
    static const Unit units[] = {{1e12, "T"}, {1e9, "B"}, {1e6, "M"}, {1e3, "K"}, {1.0, ""}};
    const double magnitude = std::fabs(value);
    for (int u = 0; u < 5; ++u) {
        if (magnitude < units[u].size && units[u].size != 1.0)
            continue;
        const double scaled = magnitude / units[u].size;
        // 3 significant digits; 999,999 rounds to 1000K, which reads as 1M.
        const int digits = scaled >= 100 ? 0 : scaled >= 10 ? 1 : 2;
        const double rounded = std::round(scaled * std::pow(10.0, digits)) / std::pow(10.0, digits);
        if (rounded >= 1000.0 && u > 0)
            return compact((value < 0 ? -1.0 : 1.0) * units[u - 1].size);
        QString text = QString::number(rounded, 'f', magnitude < 1.0 ? 3 : digits);
        if (text.contains(QLatin1Char('.'))) {
            while (text.endsWith(QLatin1Char('0')))
                text.chop(1);
            if (text.endsWith(QLatin1Char('.')))
                text.chop(1);
        }
        return (value < 0 ? QStringLiteral("-") : QString()) + text + QString::fromLatin1(units[u].suffix);
    }
    return QString::number(value, 'g', 3);
}

// For QML: { min, max, values, labels }.
inline QVariantMap toVariant(const Axis &axis)
{
    QVariantList values;
    for (const double v : axis.values)
        values << v;
    return {{QStringLiteral("min"), axis.min},
            {QStringLiteral("max"), axis.max},
            {QStringLiteral("values"), values},
            {QStringLiteral("labels"), axis.labels},
            {QStringLiteral("unit"), axis.unit},
            {QStringLiteral("unitSize"), axis.unitSize}};
}

} // namespace AxisTicks

#endif // AXISTICKS_H
