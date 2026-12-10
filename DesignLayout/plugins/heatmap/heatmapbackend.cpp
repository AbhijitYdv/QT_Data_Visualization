#include "heatmapbackend.h"

HeatmapBackend::HeatmapBackend(QAbstractItemModel *model, QObject *parent)
    : SeriesBackend(model, parent)
{
    setMode(SeriesBackend::Sample);
}

QVariantList HeatmapBackend::densityPoints() const
{
    QVariantList flat;
    const QList<QPointF> &pts = plotted();
    flat.reserve(pts.size() * 2);
    for (const QPointF &p : pts) {
        flat.append(p.x());
        flat.append(p.y());
    }
    return flat;
}
