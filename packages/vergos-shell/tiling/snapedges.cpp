/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "snapedges.h"

#include <algorithm>
#include <cmath>

namespace Vergos::SnapEdges
{

namespace
{

constexpr Qt::Edge edges[] = {Qt::LeftEdge, Qt::RightEdge, Qt::TopEdge, Qt::BottomEdge};

Qt::Edge opposite(Qt::Edge edge)
{
    switch (edge) {
    case Qt::LeftEdge:
        return Qt::RightEdge;
    case Qt::RightEdge:
        return Qt::LeftEdge;
    case Qt::TopEdge:
        return Qt::BottomEdge;
    default:
        return Qt::TopEdge;
    }
}

bool near(double a, double b)
{
    return std::abs(a - b) <= tolerance;
}

// Whether two windows are beside each other along an edge, more than corner
// to corner.
bool alongside(const QRectF &a, const QRectF &b, Qt::Edge edge)
{
    const bool upright = edge == Qt::LeftEdge || edge == Qt::RightEdge;
    const double shared = upright ? std::min(a.bottom(), b.bottom()) - std::max(a.top(), b.top())
                                  : std::min(a.right(), b.right()) - std::max(a.left(), b.left());
    return shared > tolerance;
}

}

double edgeOf(const QRectF &rect, Qt::Edge edge)
{
    switch (edge) {
    case Qt::LeftEdge:
        return rect.left();
    case Qt::RightEdge:
        return rect.right();
    case Qt::TopEdge:
        return rect.top();
    default:
        return rect.bottom();
    }
}

QRectF withEdge(const QRectF &rect, Qt::Edge edge, double at)
{
    QRectF r = rect;
    switch (edge) {
    case Qt::LeftEdge:
        r.setLeft(at);
        break;
    case Qt::RightEdge:
        r.setRight(at);
        break;
    case Qt::TopEdge:
        r.setTop(at);
        break;
    default:
        r.setBottom(at);
        break;
    }
    return r;
}

QList<bool> snapped(const QRectF &area, const QList<QRectF> &windows)
{
    QList<bool> in(windows.size(), true);
    // Leaving one window out can leave its neighbour with nothing to lie
    // against, so it runs until nothing changes.
    for (bool changed = true; changed;) {
        changed = false;
        for (int i = 0; i < windows.size(); ++i) {
            if (!in[i]) {
                continue;
            }
            int held = 0;
            for (const Qt::Edge edge : edges) {
                const double at = edgeOf(windows[i], edge);
                bool touches = near(at, edgeOf(area, edge));
                for (int j = 0; j < windows.size() && !touches; ++j) {
                    touches = j != i && in[j] && near(at, edgeOf(windows[j], opposite(edge))) && alongside(windows[i], windows[j], edge);
                }
                held += touches;
            }
            if (held < 3) {
                in[i] = false;
                changed = true;
            }
        }
    }
    return in;
}

QList<Follower> followers(const QRectF &area, const QList<QRectF> &windows, int dragged, Qt::Edge edge)
{
    const QList<bool> in = snapped(area, windows);
    if (dragged < 0 || dragged >= windows.size() || !in[dragged]) {
        return {};
    }
    const double at = edgeOf(windows[dragged], edge);
    QList<Follower> found;
    QList<int> reached{dragged};
    bool across = false;
    // A half beside two quarters takes both of them, and a quarter takes the
    // half and through it the other quarter.
    for (int next = 0; next < reached.size(); ++next) {
        const QRectF from = windows[reached[next]];
        for (int i = 0; i < windows.size(); ++i) {
            if (!in[i] || reached.contains(i) || !alongside(from, windows[i], edge)) {
                continue;
            }
            const bool facing = near(edgeOf(windows[i], opposite(edge)), at);
            if (!facing && !near(edgeOf(windows[i], edge), at)) {
                continue;
            }
            across = across || facing;
            reached << i;
            found << Follower{i, facing ? opposite(edge) : edge};
        }
    }
    return across ? found : QList<Follower>();
}

}
