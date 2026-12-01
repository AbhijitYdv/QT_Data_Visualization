#include "barbackend.h"

#include "axisticks.h"

#include <QDateTime>

#include <algorithm>
#include <cmath>

namespace {
QString numberLabel(double x)
{
    if (x == std::floor(x) && std::abs(x) < 1e15)
        return QString::number(static_cast<qint64>(x));
    return QString::number(x, 'g', 4);
}

QString dateLabel(double msecs)
{
    // Same as the old QML: Qt.formatDate(new Date(x), "MM-dd") in local time.
    return QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(msecs))
        .toLocalTime()
        .toString(QStringLiteral("MM-dd"));
}
} // namespace

BarBackend::BarBackend(QAbstractItemModel *model, QObject *parent)
    : XYBackend(model, parent)
{
}

void BarBackend::setMaxBars(int bars)
{
    bars = std::max(1, bars);
    if (bars == m_maxBars)
        return;
    m_maxBars = bars;
    emit maxBarsChanged();
    scheduleRefresh();
}

void BarBackend::rebuild()
{
    m_labels.clear();
    m_values.clear();
    m_ranges.clear();
    m_displayLabels.clear();
    m_xUnit.clear();
    m_grouped = false;

    const QList<QPointF> &pts = points();
    auto addBar = [this](double x, double y) {
        m_labels << (xIsDate() ? dateLabel(x) : numberLabel(x));
        m_values << y;
    };

    const int n = static_cast<int>(pts.size());
    if (n <= m_maxBars) {
        for (int i = 0; i < n; ++i) {
            addBar(pts.at(i).x(), pts.at(i).y());
            m_ranges.append({i, i + 1});
        }
        finishLabels();
        return;
    }

    m_grouped = true;
    const double groupSize = static_cast<double>(n) / m_maxBars;
    for (int g = 0; g < m_maxBars; ++g) {
        const int start = static_cast<int>(g * groupSize);
        const int end = std::min(static_cast<int>((g + 1) * groupSize), n);
        if (start >= end)
            continue;
        double sum = 0.0;
        for (int i = start; i < end; ++i)
            sum += pts.at(i).y();
        addBar(pts.at(start).x(), sum / (end - start));
        m_ranges.append({start, end});
    }
    finishLabels();
}

QVariantMap BarBackend::barInfo(int index) const
{
    if (index < 0 || index >= m_ranges.size())
        return {};
    const auto [start, end] = m_ranges.at(index);
    if (end - start == 1)
        return pointInfo(start);
    const QList<QPointF> &pts = points();
    double lo = pts.at(start).y(), hi = lo;
    for (int i = start; i < end; ++i) {
        lo = std::min(lo, pts.at(i).y());
        hi = std::max(hi, pts.at(i).y());
    }
    const QStringList lines = {
        tr("Average of %1 rows").arg(end - start),
        tr("%1: %2 to %3").arg(xName(), xText(pts.at(start).x()), xText(pts.at(end - 1).x())),
        tr("Min %1 · Max %2").arg(AxisTicks::fullNumber(lo), AxisTicks::fullNumber(hi)),
    };
    return {{QStringLiteral("title"), QStringLiteral("%1: %2").arg(yColumn(),
                                         AxisTicks::fullNumber(m_values.at(index).toDouble()))},
            {QStringLiteral("lines"), lines}};
}

QStringList BarBackend::valueLabels() const
{
    // Same unit as the Y axis, so the labels read straight off it.
    const double unitSize = yAxisFromZero().value(QStringLiteral("unitSize"), 1.0).toDouble();
    QStringList out;
    out.reserve(m_values.size());
    for (const QVariant &v : m_values)
        out << AxisTicks::inUnit(v.toDouble(), unitSize);
    return out;
}

void BarBackend::finishLabels()
{
    // Category labels under the bars: dates as they are; numbers in one unit
    // for all bars (from the largest), small numbers (years, ids) unchanged.
    if (xIsDate()) {
        m_displayLabels = m_labels;
        return;
    }
    const QList<QPointF> &pts = points();
    double largest = 0.0;
    for (const QPointF &p : pts)
        largest = std::max(largest, std::abs(p.x()));
    double size = 1.0;
    AxisTicks::unitFor(largest, &size, &m_xUnit);
    if (m_xUnit.isEmpty()) {
        m_displayLabels = m_labels;
        return;
    }
    for (const QPair<int, int> &range : std::as_const(m_ranges))
        m_displayLabels << AxisTicks::inUnit(pts.at(range.first).x(), size);
}
