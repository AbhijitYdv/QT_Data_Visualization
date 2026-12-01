#ifndef BARBACKEND_H
#define BARBACKEND_H

#include "xybackend.h"

#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

// Data behind BarChart.qml: at most `maxBars` bars from the X/Y points
// (see XYBackend). More points than maxBars are split into equal groups;
// each bar is its group's average, labelled with the group's first X.
// Same results as GraphController's old bar chart.
class BarBackend : public XYBackend
{
    Q_OBJECT
    Q_PROPERTY(int maxBars READ maxBars WRITE setMaxBars NOTIFY maxBarsChanged)
    Q_PROPERTY(QStringList labels READ labels NOTIFY changed)
    Q_PROPERTY(QVariantList values READ values NOTIFY changed)
    Q_PROPERTY(bool grouped READ grouped NOTIFY changed)
    // Each bar's value, short ("1.55M", "38K"), for labels on the bars.
    Q_PROPERTY(QStringList valueLabels READ valueLabels NOTIFY changed)
    // Category labels to show under the bars: like `labels`, but numbers of
    // 10,000 and up are short ("23K", "1.6M"). `labels` stay exact and unique
    // (they are the axis categories).
    Q_PROPERTY(QStringList displayLabels READ displayLabels NOTIFY changed)

public:
    explicit BarBackend(QAbstractItemModel *model, QObject *parent = nullptr);

    int maxBars() const { return m_maxBars; }
    void setMaxBars(int bars);

    QStringList labels() const { return m_labels; }
    QVariantList values() const { return m_values; }
    bool grouped() const { return m_grouped; }
    QStringList valueLabels() const;
    QStringList displayLabels() const { return m_displayLabels; }
    // Hover: { title, lines } for bar `index`. One point: that row; a grouped
    // bar: the average, how many rows, the X range and the min / max.
    Q_INVOKABLE QVariantMap barInfo(int index) const;

signals:
    void maxBarsChanged();

protected:
    void rebuild() override;

private:
    int m_maxBars = 50;
    QStringList m_labels;
    QVariantList m_values;
    bool m_grouped = false;
    QVector<QPair<int, int>> m_ranges; // [start, end) into points() per bar
    QStringList m_displayLabels;
};

#endif // BARBACKEND_H
