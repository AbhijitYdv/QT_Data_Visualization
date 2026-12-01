#include "usmapview.h"
#include "usmapdata.h"

#include <QPainter>
#include <QQuickWindow>

#include <cmath>

namespace {

constexpr double kCell = 12.0;       // hover grid cell, px
constexpr double kHoverRadius = 6.0; // px
constexpr int kMaxDrawn = 20000;     // more points are drawn as an even sample

// Dark (screen) and light (PDF) colours.
struct MapColors { QColor stateFill, stateBorder, stateHover, dot, dotBorder, hoverRing; };
const MapColors kDark{QColor("#232a2e"), QColor("#3a444a"), QColor("#2a3236"),
                      QColor("#4f9a86"), QColor("#171b1e"), QColor("#e6e8ea")};
const MapColors kLight{QColor("#eef1f3"), QColor("#b9c1c6"), QColor("#e2e7ea"),
                       QColor("#2f7f6b"), QColor("#ffffff"), QColor("#1b2023")};

} // namespace

UsMapView::UsMapView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAcceptHoverEvents(true);
    setAntialiasing(true);
}

void UsMapView::setPoints(const QVector<QPointF> &lonLat, const QVector<int> &rows)
{
    m_projected.clear();
    m_projected.reserve(lonLat.size());
    for (const QPointF &p : lonLat)
        m_projected << UsMap::project(p.x(), p.y());
    m_rows = rows;

    m_hoverIndex = -1;
    m_hoverStateIndex = -1;
    m_hoverState.clear();
    updateLayout();
    emit pointsChanged();
    emit hoverChanged();
    update();
}

void UsMapView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        updateLayout();
        update();
    }
}

// Fits the map into the item (keeping its shape), then moves the dots,
// rebuilds the hover grid and redraws the cached state outlines.
void UsMapView::updateLayout()
{
    const UsMap::Outline &outline = UsMap::bundledOutline();
    const QRectF area = boundingRect().adjusted(8, 8, -8, -8);
    if (outline.states.isEmpty() || area.width() <= 0 || area.height() <= 0) {
        m_screen.clear();
        m_grid.clear();
        m_statesImage = QImage();
        return;
    }

    const QRectF b = outline.bounds;
    const double scale = std::min(area.width() / b.width(), area.height() / b.height());
    m_toScreen = QTransform();
    m_toScreen.translate(area.center().x(), area.center().y());
    m_toScreen.scale(scale, -scale); // map y grows north, screen y grows down
    m_toScreen.translate(-b.center().x(), -b.center().y());

    m_screen.resize(m_projected.size());
    m_grid.clear();
    for (int i = 0; i < m_projected.size(); ++i) {
        const QPointF s = m_toScreen.map(m_projected.at(i));
        m_screen[i] = s;
        m_grid[cellKey(int(s.x() / kCell), int(s.y() / kCell))] << i;
    }

    // States, drawn once per size at the screen's pixel ratio.
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    m_statesImage = QImage((size() * dpr).toSize(), QImage::Format_ARGB32_Premultiplied);
    m_statesImage.setDevicePixelRatio(dpr);
    m_statesImage.fill(Qt::transparent);
    const MapColors &colors = m_printTheme ? kLight : kDark;
    QPainter p(&m_statesImage);
    p.setRenderHint(QPainter::Antialiasing);
    p.setTransform(m_toScreen);
    p.setPen(QPen(colors.stateBorder, 0.8 / scale)); // 0.8 px whatever the zoom
    p.setBrush(colors.stateFill);
    for (const UsMap::State &state : outline.states)
        p.drawPath(state.path);
}

void UsMapView::paint(QPainter *painter)
{
    const MapColors &colors = m_printTheme ? kLight : kDark;
    painter->setRenderHint(QPainter::Antialiasing);
    if (!m_statesImage.isNull())
        painter->drawImage(QPointF(0, 0), m_statesImage);

    // The hovered state, slightly lighter.
    const UsMap::Outline &outline = UsMap::bundledOutline();
    if (m_hoverIndex < 0 && m_hoverStateIndex >= 0) {
        painter->save();
        painter->setTransform(m_toScreen, true);
        painter->setPen(QPen(colors.dot, 1.2 / m_toScreen.m11()));
        painter->setBrush(colors.stateHover);
        painter->drawPath(outline.states.at(m_hoverStateIndex).path);
        painter->restore();
    }

    // Dots: smaller as there are more of them; sampled past kMaxDrawn.
    const int n = static_cast<int>(m_screen.size());
    const double r = n > 10000 ? 1.6 : n > 2000 ? 2.5 : 3.5;
    const int step = std::max(1, n / kMaxDrawn);
    QColor fill = colors.dot;
    fill.setAlphaF(n > 2000 ? 0.6 : 0.9);
    painter->setPen(n > 2000 ? Qt::NoPen : QPen(colors.dotBorder, 1.0));
    painter->setBrush(fill);
    for (int i = 0; i < n; i += step)
        painter->drawEllipse(m_screen.at(i), r, r);

    if (m_hoverIndex >= 0) {
        painter->setPen(QPen(colors.hoverRing, 2.0));
        painter->setBrush(colors.dot);
        painter->drawEllipse(m_screen.at(m_hoverIndex), r + 2.5, r + 2.5);
    }
}

quint64 UsMapView::cellKey(int cx, int cy)
{
    return (quint64(quint32(cx)) << 32) | quint32(cy);
}

int UsMapView::nearestPoint(const QPointF &pos) const
{
    const int cx = int(pos.x() / kCell), cy = int(pos.y() / kCell);
    int best = -1;
    double bestDist = kHoverRadius * kHoverRadius;
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dy = -1; dy <= 1; ++dy) {
            const auto it = m_grid.constFind(cellKey(cx + dx, cy + dy));
            if (it == m_grid.constEnd())
                continue;
            for (int i : it.value()) {
                const QPointF d = m_screen.at(i) - pos;
                const double dist = d.x() * d.x() + d.y() * d.y();
                if (dist <= bestDist) {
                    bestDist = dist;
                    best = i;
                }
            }
        }
    }
    return best;
}

void UsMapView::hoverMoveEvent(QHoverEvent *event)
{
    const QPointF pos = event->position();
    const int point = nearestPoint(pos);
    int state = -1;
    if (point < 0)
        state = UsMap::bundledOutline().stateAt(m_toScreen.inverted().map(pos));

    const bool changed = point != m_hoverIndex || state != m_hoverStateIndex;
    m_hoverIndex = point;
    m_hoverStateIndex = state;
    m_hoverState = state >= 0 ? UsMap::bundledOutline().states.at(state).name : QString();
    m_hoverPos = pos; // the tooltip follows the cursor
    emit hoverChanged();
    if (changed)
        update();
}

void UsMapView::hoverLeaveEvent(QHoverEvent *event)
{
    Q_UNUSED(event)
    m_hoverIndex = -1;
    m_hoverStateIndex = -1;
    m_hoverState.clear();
    emit hoverChanged();
    update();
}

void UsMapView::setPrintTheme(bool on)
{
    if (m_printTheme == on)
        return;
    m_printTheme = on;
    m_statesImage = QImage(); // redrawn with the new colours
    updateLayout();
    update();
    emit printThemeChanged();
}
