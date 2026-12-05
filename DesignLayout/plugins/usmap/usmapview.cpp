#include "usmapview.h"
#include "usmapdata.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>

#include <cmath>

namespace {

constexpr double kCell = 12.0;       // hover grid cell, px
constexpr double kHoverRadius = 6.0; // px
constexpr int kMaxDrawn = 20000;     // more points are drawn as an even sample
constexpr double kGroupRadius = 9.0; // px: points this close become one marker
constexpr int kMaxGrouped = 5000;    // more points: plain dots (dense data reads fine)
constexpr int kMaxLabels = 15;       // more markers than this: no labels

// Dark (screen) and light (PDF) colours.
struct MapColors { QColor stateFill, stateBorder, stateHover, dot, dotBorder, hoverRing,
                   text, halo, insetFill; };
const MapColors kDark{QColor("#232a2e"), QColor("#3a444a"), QColor("#2a3236"),
                      QColor("#4f9a86"), QColor("#171b1e"), QColor("#e6e8ea"),
                      QColor("#e6e8ea"), QColor(27, 32, 35, 220), QColor("#171b1e")};
const MapColors kLight{QColor("#eef1f3"), QColor("#b9c1c6"), QColor("#e2e7ea"),
                       QColor("#2f7f6b"), QColor("#ffffff"), QColor("#1b2023"),
                       QColor("#1b2023"), QColor(255, 255, 255, 230), QColor("#ffffff")};

// "Glassboro", or "Camden +2" when a marker covers places with different labels.
QString markerLabel(const QStringList &labels, const QVector<int> &members)
{
    QHash<QString, int> counts;
    QString best;
    for (const int i : members) {
        const QString l = i < labels.size() ? labels.at(i) : QString();
        if (l.isEmpty())
            continue;
        const int n = ++counts[l];
        if (best.isEmpty() || n > counts.value(best))
            best = l;
    }
    if (counts.size() > 1)
        return QStringLiteral("%1 +%2").arg(best).arg(counts.size() - 1);
    return best;
}

// The label every member has ("Glassboro"), or "" when they differ or any is blank.
QString sharedLabel(const QStringList &labels, const QVector<int> &members)
{
    QString shared;
    for (const int i : members) {
        const QString l = labels.value(i);
        if (l.isEmpty() || (!shared.isEmpty() && l != shared))
            return {};
        shared = l;
    }
    return shared;
}

} // namespace

UsMapView::UsMapView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAcceptHoverEvents(true);
    setAntialiasing(true);
}

void UsMapView::setPoints(const QVector<QPointF> &lonLat, const QVector<int> &rows,
                          const QStringList &labels)
{
    m_labels = labels;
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

    // Whole map, or (exports) just the part with the points.
    m_view = m_fitToPoints ? UsMap::fitToPoints(m_projected, outline.bounds) : outline.bounds;
    const QRectF b = m_view;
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

    // Markers: points on (nearly) the same spot become one, with a count.
    m_groups.clear();
    m_hoverMarker = -1;
    if (m_screen.size() <= kMaxGrouped) {
        const QVector<UsMap::PointGroup> groups = UsMap::groupNearby(m_screen, kGroupRadius);
        m_groups.reserve(groups.size());
        const double r = m_screen.size() > 2000 ? 2.5 : 3.5;
        for (const UsMap::PointGroup &g : groups) {
            const int count = int(g.members.size());
            const double radius = count > 1 ? std::min(16.0, 7.0 + 2.6 * std::log2(double(count))) : r;
            m_groups.append({g.center, count, markerLabel(m_labels, g.members), g.members.first(), radius,
                             sharedLabel(m_labels, g.members)});
        }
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

    // Zoomed in: a small whole-US map in the bottom-left corner, with a box
    // around the part shown.
    m_insetRect = QRectF();
    const QRectF full = outline.bounds;
    if (m_view.width() < full.width() * 0.6) {
        const double insetW = std::max(90.0, width() * 0.24);
        const double insetScale = insetW / full.width();
        const QRectF inset(10, height() - full.height() * insetScale - 10, insetW,
                           full.height() * insetScale);
        m_insetRect = inset;
        p.resetTransform();
        p.setPen(QPen(colors.stateBorder, 1.0));
        p.setBrush(colors.insetFill);
        p.drawRoundedRect(inset.adjusted(-4, -4, 4, 4), 3, 3);
        QTransform t;
        t.translate(inset.center().x(), inset.center().y());
        t.scale(insetScale, -insetScale);
        t.translate(-full.center().x(), -full.center().y());
        p.setTransform(t);
        p.setPen(QPen(colors.stateBorder, 0.4 / insetScale));
        p.setBrush(colors.stateFill);
        for (const UsMap::State &state : outline.states)
            p.drawPath(state.path);
        p.setPen(QPen(colors.dot, 1.6 / insetScale));
        p.setBrush(Qt::NoBrush);
        p.drawRect(m_view);
    }
}

void UsMapView::setFitToPoints(bool on)
{
    if (m_fitToPoints == on)
        return;
    m_fitToPoints = on;
    updateLayout();
    update();
    emit fitToPointsChanged();
    emit pointsChanged(); // placeCount may change with the zoom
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

    const int n = static_cast<int>(m_screen.size());
    const double r = n > 10000 ? 1.6 : n > 2000 ? 2.5 : 3.5;
    if (m_groups.isEmpty() || n > kMaxGrouped) {
        // Dense data: plain dots, smaller as there are more; sampled past kMaxDrawn.
        const int step = std::max(1, n / kMaxDrawn);
        QColor fill = colors.dot;
        fill.setAlphaF(n > 2000 ? 0.6 : 0.9);
        painter->setPen(n > 2000 ? Qt::NoPen : QPen(colors.dotBorder, 1.0));
        painter->setBrush(fill);
        for (int i = 0; i < n; i += step)
            painter->drawEllipse(m_screen.at(i), r, r);
    } else {
        // Markers: a dot per place; places with several points show the count.
        QFont countFont = painter->font();
        countFont.setBold(true);
        countFont.setPixelSize(10);
        QColor fill = colors.dot;
        fill.setAlphaF(0.92);
        for (const Marker &m : std::as_const(m_groups)) {
            const double mr = m.radius;
            painter->setPen(QPen(colors.dotBorder, m.count > 1 ? 1.5 : 1.0));
            painter->setBrush(fill);
            painter->drawEllipse(m.pos, mr, mr);
            if (m.count > 1) {
                painter->setFont(countFont);
                painter->setPen(Qt::white);
                painter->drawText(QRectF(m.pos.x() - mr, m.pos.y() - mr, 2 * mr, 2 * mr),
                                  Qt::AlignCenter, QString::number(m.count));
            }
        }

        // Labels next to the markers, on a soft halo so they read over borders.
        if (m_groups.size() <= kMaxLabels) {
            QFont labelFont = painter->font();
            labelFont.setBold(false);
            labelFont.setPixelSize(11);
            const QFontMetricsF fm(labelFont);
            const QRectF bounds = boundingRect().adjusted(2, 2, -2, -2);
            // Markers are obstacles too; labels are placed one by one, each in the
            // first spot (right, left, above, below) that overlaps nothing placed so far.
            QVector<QRectF> taken;
            for (const Marker &m : std::as_const(m_groups)) {
                const double mr = m.radius;
                taken << QRectF(m.pos.x() - mr, m.pos.y() - mr, 2 * mr, 2 * mr);
            }
            for (const Marker &m : std::as_const(m_groups)) {
                if (m.label.isEmpty())
                    continue;
                const double mr = m.radius;
                const QSizeF size(fm.horizontalAdvance(m.label) + 2, fm.height());
                const QPointF c = m.pos;
                const QRectF spots[] = {
                    QRectF(QPointF(c.x() + mr + 4, c.y() - size.height() / 2), size),
                    QRectF(QPointF(c.x() - mr - 4 - size.width(), c.y() - size.height() / 2), size),
                    QRectF(QPointF(c.x() - size.width() / 2, c.y() - mr - 2 - size.height()), size),
                    QRectF(QPointF(c.x() - size.width() / 2, c.y() + mr + 2), size),
                };
                QRectF chosen;
                for (const QRectF &spot : spots) {
                    if (!bounds.contains(spot))
                        continue;
                    bool free = true;
                    for (const QRectF &t : std::as_const(taken)) {
                        if (t.intersects(spot)) {
                            free = false;
                            break;
                        }
                    }
                    if (free) {
                        chosen = spot;
                        break;
                    }
                }
                if (chosen.isNull())
                    continue; // nowhere free: leave this label out rather than overprint
                taken << chosen;
                QPainterPath path;
                path.addText(QPointF(chosen.left() + 1, chosen.top() + fm.ascent()), labelFont, m.label);
                painter->setPen(QPen(colors.halo, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter->setBrush(Qt::NoBrush);
                painter->drawPath(path);
                painter->setPen(Qt::NoPen);
                painter->setBrush(colors.text);
                painter->drawPath(path);
            }
        }
    }

    if (m_hoverMarker >= 0 && m_hoverMarker < m_groups.size()) {
        const Marker &m = m_groups.at(m_hoverMarker);
        painter->setPen(QPen(colors.hoverRing, 2.0));
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(m.pos, m.radius + 3.0, m.radius + 3.0);
    } else if (m_hoverIndex >= 0) {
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
                const QPointF off = m_screen.at(i) - pos;
                const double dist = off.x() * off.x() + off.y() * off.y();
                if (dist <= bestDist) {
                    bestDist = dist;
                    best = i;
                }
            }
        }
    }
    return best;
}

int UsMapView::markerAt(const QPointF &pos) const
{
    int best = -1;
    double bestD2 = 0.0;
    for (int i = 0; i < m_groups.size(); ++i) {
        const Marker &m = m_groups.at(i);
        const QPointF off = m.pos - pos;
        const double d2 = off.x() * off.x() + off.y() * off.y();
        const double reach = m.radius + 4.0; // a little slack around small dots
        if (d2 <= reach * reach && (best < 0 || d2 < bestD2)) {
            best = i;
            bestD2 = d2;
        }
    }
    return best;
}

void UsMapView::hoverMoveEvent(QHoverEvent *event)
{
    const QPointF pos = event->position();
    // Markers (grouped places) first, else the nearest single dot.
    const int marker = m_groups.isEmpty() ? -1 : markerAt(pos);
    const int point = marker >= 0 ? m_groups.at(marker).first
                                  : (m_groups.isEmpty() ? nearestPoint(pos) : -1);
    m_hoverMarker = marker;
    m_hoverCount = marker >= 0 ? m_groups.at(marker).count : (point >= 0 ? 1 : 0);
    m_hoverLabel = marker >= 0 ? m_groups.at(marker).label
                               : (point >= 0 ? m_labels.value(point) : QString());
    m_hoverValue = marker >= 0 ? m_groups.at(marker).value
                               : (point >= 0 ? m_labels.value(point) : QString());
#if QT_CONFIG(cursor)
    setCursor(m_hoverValue.isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
#endif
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
    m_hoverMarker = -1;
    m_hoverCount = 0;
    m_hoverLabel.clear();
    m_hoverValue.clear();
#if QT_CONFIG(cursor)
    unsetCursor();
#endif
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
