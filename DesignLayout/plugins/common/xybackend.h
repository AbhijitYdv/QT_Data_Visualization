#ifndef XYBACKEND_H
#define XYBACKEND_H

#include <QAbstractItemModel>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QVariantMap>
#include <QVector>

// Shared base for every chart that plots one X column against one Y column
// (bar, line, area, scatter). Reads the filtered dataset model through roles
// looked up by name ("value", "sourceRow", "columnType"), so plugins never
// include app headers.
//
// points(): every row whose Y (and X) parses, as (x, y)
//  - X = the X column, sorted ascending; dates are ms since epoch;
//  - X = row number (file order, 1-based) when xColumn isn't a column, e.g. "Row #".
// minX..maxY are padded 5% for axes (same as GraphController::updateRange);
// dataMinY / dataMaxY are the real extremes.
// xAxis / yAxis / yAxisFromZero: round ticks with short labels ("2M") for a
// CategoryAxis (see axisticks.h). yAxis never dips below 0 for data that is
// all positive (or above 0 for all negative); yAxisFromZero always includes 0
// (bars, areas).
//
// Rebuilds once per event-loop turn after the model or the columns change,
// then emits changed(). Subclasses add their own output in rebuild().
class XYBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString xColumn READ xColumn WRITE setXColumn NOTIFY xColumnChanged)
    Q_PROPERTY(QString yColumn READ yColumn WRITE setYColumn NOTIFY yColumnChanged)

    Q_PROPERTY(bool xIsDate READ xIsDate NOTIFY changed)
    Q_PROPERTY(int pointCount READ pointCount NOTIFY changed)
    Q_PROPERTY(double minX READ minX NOTIFY changed)
    Q_PROPERTY(double maxX READ maxX NOTIFY changed)
    Q_PROPERTY(double minY READ minY NOTIFY changed)
    Q_PROPERTY(double maxY READ maxY NOTIFY changed)
    Q_PROPERTY(double dataMinY READ dataMinY NOTIFY changed)
    Q_PROPERTY(double dataMaxY READ dataMaxY NOTIFY changed)
    Q_PROPERTY(QVariantMap xAxis READ xAxis NOTIFY changed)
    Q_PROPERTY(QVariantMap yAxis READ yAxis NOTIFY changed)
    Q_PROPERTY(QVariantMap yAxisFromZero READ yAxisFromZero NOTIFY changed)
    // false when there is nothing to draw; "Export PDF" leaves such charts out.
    Q_PROPERTY(bool applicable READ applicable NOTIFY changed)
    // Log scale for Y: points are plotted as log10(y) (shifted so the lowest
    // decade is 0) on the same round-tick axis, ticks on powers of ten.
    // Values <= 0 can't be shown on a log scale: left out, counted in logSkipped.
    Q_PROPERTY(bool logY READ logY WRITE setLogY NOTIFY changed)
    Q_PROPERTY(int logSkipped READ logSkipped NOTIFY changed)
    // Average and median of Y as [{ name, label: "Average 1.13M", value }]
    // (value in plot units, for drawing the lines).
    Q_PROPERTY(QVariantList refLines READ refLines NOTIFY changed)
    // Why the chart is empty ("" when it has points), e.g. X is a text column.
    Q_PROPERTY(QString emptyReason READ emptyReason NOTIFY changed)
    // Axis titles: the X column ("Row #" for row numbers) and the Y column.
    Q_PROPERTY(QString xTitle READ xName NOTIFY changed)
    Q_PROPERTY(QString yTitle READ yColumn NOTIFY changed)

public:
    explicit XYBackend(QAbstractItemModel *model, QObject *parent = nullptr);

    QString xColumn() const { return m_xColumn; }
    QString yColumn() const { return m_yColumn; }
    void setXColumn(const QString &name);
    void setYColumn(const QString &name);

    bool xIsDate() const { return m_xIsDate; }
    int pointCount() const { return static_cast<int>(m_points.size()); }
    double minX() const { return m_minX; }
    double maxX() const { return m_maxX; }
    double minY() const { return m_minY; }
    double maxY() const { return m_maxY; }
    double dataMinY() const { return m_dataMinY; }
    double dataMaxY() const { return m_dataMaxY; }
    const QList<QPointF> &points() const { return m_points; }
    bool applicable() const { return !m_points.isEmpty(); }
    QVariantMap xAxis() const;
    bool logY() const { return m_logY; }
    void setLogY(bool on);
    int logSkipped() const { return m_logSkipped; }
    QVariantList refLines() const;
    QString emptyReason() const;
    // Y of point i as in the data (points() hold plot units when logY is on).
    double rawY(int index) const { return m_rawY.value(index); }
    // Data value -> plot units (log10 shifted when logY, else unchanged).
    double plotY(double raw) const;
    QVariantMap yAxis() const;
    QVariantMap yAxisFromZero() const;

    // Rebuilds now (normally automatic).
    Q_INVOKABLE void refresh();

    // ---- Hover (dashboard tooltips) ----
    // Index of the point closest to (x, y) on screen, or -1 if none is within
    // maxPx pixels. xPerPx / yPerPx: data units per pixel on each axis.
    Q_INVOKABLE int nearestPoint(double x, double y, double xPerPx, double yPerPx,
                                 double maxPx = 24.0) const;
    // { x, y, title: "price: 1,450", lines: ["date: Nov 1, 2022", "kind: cabbage", ...] }
    // ({} for a bad index). Other columns of the point's row follow X.
    Q_INVOKABLE QVariantMap pointInfo(int index) const;
    // The model row of points()[index] (-1 if out of range).
    int pointRow(int index) const { return m_pointRows.value(index, -1); }
    // X as shown in tooltips: a date ("Nov 1, 2022"), or a number ("1,450").
    QString xText(double x) const;
    QString xName() const; // the X column, or "Row #" for row numbers

signals:
    void xColumnChanged();
    void yColumnChanged();
    void changed();

protected:
    // Called by refresh() after points() is rebuilt, before changed().
    virtual void rebuild() {}
    void scheduleRefresh();

private:
    void buildPoints();
    void updateRange();
    int columnIndex(const QString &name) const;
    int role(const char *name) const;

    QPointer<QAbstractItemModel> m_model;
    QString m_xColumn;
    QString m_yColumn;
    bool m_refreshQueued = false;

    QList<QPointF> m_points;
    QVector<int> m_pointRows; // model row of each point (same order as m_points)
    QVector<double> m_rawY;   // data Y of each point (m_points' Y is in plot units)
    bool m_logY = false;
    int m_logSkipped = 0;
    double m_logBase = 0.0;   // lowest decade (log10) when logY
    QVariantMap logAxis() const;
    bool m_xIsDate = false;
    bool m_sortedByX = false;
    double m_minX = 0.0, m_maxX = 1.0, m_minY = 0.0, m_maxY = 1.0;
    double m_dataMinY = 0.0, m_dataMaxY = 1.0;
};

#endif // XYBACKEND_H
