#ifndef USMAPVIEW_H
#define USMAPVIEW_H

#include <QHash>
#include <QImage>
#include <QPointF>
#include <QQuickPaintedItem>
#include <QStringList>
#include <QTransform>
#include <QVector>

// Draws the lower 48 states with one dot per data point, using QPainter.
// Points that land on (nearly) the same spot are drawn as one marker with a
// count ("7"), and when there are few places each marker gets its label
// ("Glassboro"). With `fitToPoints` (exports) the map zooms in to the points
// and a small inset shows where that is in the US.
//
// Filled by MapBackend::fillMap(item) (map plugin). The state outlines are
// drawn once into a cached image and only redrawn when the item is resized;
// the dots are drawn on top. Hovering finds the nearest dot within 6 px
// (through a grid, so it stays fast with many points), or else the state
// under the cursor.
class UsMapView : public QQuickPaintedItem
{
    Q_OBJECT
    // Light colours (for PDF exports); redraws the cached outlines when changed.
    Q_PROPERTY(bool printTheme READ printTheme WRITE setPrintTheme NOTIFY printThemeChanged)
    Q_PROPERTY(bool fitToPoints READ fitToPoints WRITE setFitToPoints NOTIFY fitToPointsChanged)
    Q_PROPERTY(int pointCount READ pointCount NOTIFY pointsChanged)
    Q_PROPERTY(int placeCount READ placeCount NOTIFY pointsChanged) // markers after grouping
    Q_PROPERTY(int hoveredRow READ hoveredRow NOTIFY hoverChanged)       // table row, or -1
    Q_PROPERTY(QString hoveredState READ hoveredState NOTIFY hoverChanged)
    Q_PROPERTY(QPointF hoverPosition READ hoverPosition NOTIFY hoverChanged)
    // Hovered marker: how many rows it holds and its label ("Glassboro").
    Q_PROPERTY(int hoveredCount READ hoveredCount NOTIFY hoverChanged)
    Q_PROPERTY(QString hoveredLabel READ hoveredLabel NOTIFY hoverChanged)
    // Click to filter: the label value every row under the cursor shares
    // ("Glassboro"), or "" when there isn't exactly one (no label column,
    // blank, or a marker covering several places).
    Q_PROPERTY(QString hoveredValue READ hoveredValue NOTIFY hoverChanged)

public:
    bool printTheme() const { return m_printTheme; }
    void setPrintTheme(bool on);
    bool fitToPoints() const { return m_fitToPoints; }
    void setFitToPoints(bool on);
    int placeCount() const { return static_cast<int>(m_groups.size()); }
    explicit UsMapView(QQuickItem *parent = nullptr);

    // lonLat: x = longitude, y = latitude; rows: the table row of each point.
    // labels: optional text per point (empty = none).
    void setPoints(const QVector<QPointF> &lonLat, const QVector<int> &rows,
                   const QStringList &labels = {});

    int pointCount() const { return static_cast<int>(m_rows.size()); }
    int hoveredRow() const { return m_hoverIndex < 0 ? -1 : m_rows.at(m_hoverIndex); }
    QString hoveredState() const { return m_hoverState; }
    QPointF hoverPosition() const { return m_hoverPos; }
    int hoveredCount() const { return m_hoverIndex < 0 ? 0 : m_hoverCount; }
    QString hoveredLabel() const { return m_hoverIndex < 0 ? QString() : m_hoverLabel; }
    QString hoveredValue() const { return m_hoverIndex < 0 ? QString() : m_hoverValue; }

    void paint(QPainter *painter) override;

signals:
    void printThemeChanged();
    void fitToPointsChanged();
    void pointsChanged();
    void hoverChanged();

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;

private:
    void updateLayout();          // transform, screen positions, grid, cache
    int nearestPoint(const QPointF &pos) const;
    static quint64 cellKey(int cx, int cy);

    QVector<QPointF> m_projected; // map units (y north)
    QVector<QPointF> m_screen;    // item pixels
    QVector<int> m_rows;
    QTransform m_toScreen;        // map units -> item pixels
    QHash<quint64, QVector<int>> m_grid; // cell -> point indexes
    bool m_printTheme = false;
    bool m_fitToPoints = false;
    QStringList m_labels;         // per point
    struct Marker { QPointF pos; int count = 1; QString label; int first = -1; double radius = 3.5;
                    QString value; }; // value: the one label all members share, else ""

    int markerAt(const QPointF &pos) const; // hovered marker, or -1
    QVector<Marker> m_groups;     // markers after grouping (few-enough points only)
    QRectF m_view;                // map units shown (whole map, or zoomed to the points)
    QRectF m_insetRect;           // inset position in item pixels (empty = none)
    QImage m_statesImage;         // cached outlines at the current size

    int m_hoverIndex = -1;
    int m_hoverCount = 0;
    QString m_hoverLabel;
    QString m_hoverValue;
    int m_hoverMarker = -1;
    int m_hoverStateIndex = -1;
    QString m_hoverState;
    QPointF m_hoverPos;
};

#endif // USMAPVIEW_H
