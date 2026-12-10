#ifndef HEATMAPBACKEND_H
#define HEATMAPBACKEND_H

#include "seriesbackend.h"

#include <QVariantList>

// Backend for the heatmap: the same X/Y points as the scatter plot (an even
// sample of at most maxPoints rows), handed to QML for the density drawing.
class HeatmapBackend : public SeriesBackend
{
    Q_OBJECT

public:
    explicit HeatmapBackend(QAbstractItemModel *model, QObject *parent = nullptr);

    // The plotted points as one flat list: [x0, y0, x1, y1, ...].
    // X is in milliseconds since 1970 when the X column holds dates.
    Q_INVOKABLE QVariantList densityPoints() const;
};

#endif // HEATMAPBACKEND_H
