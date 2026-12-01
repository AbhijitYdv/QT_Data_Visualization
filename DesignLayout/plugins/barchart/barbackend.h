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
    // Each bar's value in the Y axis unit ("8.8", "0.023" with the axis titled
    // "population (millions)"), for labels on the bars.
    Q_PROPERTY(QStringList valueLabels READ valueLabels NOTIFY changed)
    // Category labels to show under the bars, in `xUnit` for big numbers
    // ("23", "193" with xUnit "thousands"). `labels` stay exact and unique
    // (they are the axis categories).
    Q_PROPERTY(QStringList displayLabels READ displayLabels NOTIFY changed)
    Q_PROPERTY(QString xUnit READ xUnit NOTIFY changed)
    // Bars ordered largest first instead of by X.
    Q_PROPERTY(bool sortByValue READ sortByValue WRITE setSortByValue NOTIFY changed)

public:
    explicit BarBackend(QAbstractItemModel *model, QObject *parent = nullptr);

    int maxBars() const { return m_maxBars; }
    void setMaxBars(int bars);

    QStringList labels() const { return m_labels; }
    QVariantList values() const { return m_values; }
    bool grouped() const { return m_grouped; }
    QStringList valueLabels() const;
    QStringList displayLabels() const { return m_displayLabels; }
    QString xUnit() const { return m_xUnit; }
    bool sortByValue() const { return m_sortByValue; }
    void setSortByValue(bool on);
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
    QString m_xUnit;
    QVector<double> m_rawValues; // each bar's data value (m_values: plot units)
    bool m_sortByValue = false;
    void finishLabels(); // displayLabels / xUnit, once the bars are built
};

#endif // BARBACKEND_H
