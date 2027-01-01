#include "photogrid.h"
#include "monthname.h"

#include <QDateTime>
#include <QLocale>

#include <algorithm>
#include <cmath>

PhotoGrid::PhotoGrid(QObject *parent)
    : QObject(parent)
{
}

void PhotoGrid::setSource(PhotoSource *source)
{
    if (source == m_source) {
        return;
    }
    if (m_source) {
        m_source->disconnect(this);
    }
    m_source = source;
    if (m_source) {
        connect(m_source, &PhotoSource::changed, this, &PhotoGrid::layOut);
    }
    Q_EMIT sourceChanged();
    layOut();
}

void PhotoGrid::setWidth(qreal width)
{
    if (!qFuzzyCompare(width + 1, m_width + 1)) {
        m_width = width;
        layOut();
    }
}

void PhotoGrid::setRowHeight(qreal height)
{
    if (!qFuzzyCompare(height, m_rowHeight)) {
        m_rowHeight = height;
        layOut();
    }
}

void PhotoGrid::setMaxHeight(qreal height)
{
    if (!qFuzzyCompare(height + 1, m_maxHeight + 1)) {
        m_maxHeight = height;
        layOut();
    }
}

void PhotoGrid::setHeadingHeight(qreal height)
{
    if (!qFuzzyCompare(height, m_headingHeight)) {
        m_headingHeight = height;
        layOut();
    }
}

void PhotoGrid::setMonths(bool months)
{
    if (months != m_months) {
        m_months = months;
        layOut();
    }
}

void PhotoGrid::layOut()
{
    m_tiles.clear();
    m_headings.clear();
    m_height = 0;
    if (m_source && m_width > 0) {
        const QList<Photo> &photos = m_source->photos();
        m_tiles.resize(photos.size());
        const QLocale locale;
        qreal y = 0;
        int month = -1;
        int start = 0;
        auto placeRow = [&](int from, int to, qreal shapes, bool full) {
            const int n = to - from;
            qreal height = full ? (m_width - (n - 1) * m_gap) / shapes : std::min(m_rowHeight, (m_width - (n - 1) * m_gap) / shapes);
            if (m_maxHeight > 0) {
                height = std::min(height, m_maxHeight);
            }
            qreal x = 0;
            for (int i = from; i < to; ++i) {
                const qreal w = photos.at(i).shape() * height;
                m_tiles[i] = QRectF(x, y, w, height);
                x += w + m_gap;
            }
            y += height + m_gap;
        };
        qreal shapes = 0;
        for (int i = 0; i < photos.size(); ++i) {
            int here = -2;
            if (m_months) {
                const QDate date = QDateTime::fromMSecsSinceEpoch(photos.at(i).taken).date();
                here = date.year() * 12 + date.month();
                if (here != month) {
                    if (i > start) {
                        placeRow(start, i, shapes, false);
                    }
                    start = i;
                    shapes = 0;
                    m_headings.append({y, monthName(date, locale)});
                    y += m_headingHeight;
                    month = here;
                }
            }
            shapes += photos.at(i).shape();
            if (shapes * m_rowHeight + (i - start) * m_gap >= m_width) {
                placeRow(start, i + 1, shapes, true);
                start = i + 1;
                shapes = 0;
            }
        }
        if (start < photos.size()) {
            placeRow(start, int(photos.size()), shapes, false);
        }
        m_height = std::max(0.0, y - m_gap);
    }
    ++m_revision;
    Q_EMIT laidOut();
}

QRectF PhotoGrid::tile(int index) const
{
    return index >= 0 && index < m_tiles.size() ? m_tiles.at(index) : QRectF();
}

int PhotoGrid::firstAt(qreal y) const
{
    const auto it = std::lower_bound(m_tiles.cbegin(), m_tiles.cend(), y, [](const QRectF &tile, qreal at) { return tile.bottom() < at; });
    return int(it - m_tiles.cbegin());
}

int PhotoGrid::lastAt(qreal y) const
{
    const auto it = std::lower_bound(m_tiles.cbegin(), m_tiles.cend(), y, [](const QRectF &tile, qreal at) { return tile.top() < at; });
    return int(it - m_tiles.cbegin()) - 1;
}

int PhotoGrid::beside(int index, int rows) const
{
    if (index < 0 || index >= m_tiles.size()) {
        return -1;
    }
    const qreal middle = m_tiles.at(index).center().x();
    int at = index;
    for (int left = std::abs(rows); left > 0; --left) {
        const qreal row = m_tiles.at(at).top();
        int next = at;
        while (next >= 0 && next < m_tiles.size() && m_tiles.at(next).top() == row) {
            next += rows > 0 ? 1 : -1;
        }
        if (next < 0 || next >= m_tiles.size()) {
            break;
        }
        const qreal other = m_tiles.at(next).top();
        int best = next;
        for (int i = next; i >= 0 && i < m_tiles.size() && m_tiles.at(i).top() == other; i += rows > 0 ? 1 : -1) {
            if (std::abs(m_tiles.at(i).center().x() - middle) < std::abs(m_tiles.at(best).center().x() - middle)) {
                best = i;
            }
        }
        at = best;
    }
    return at;
}

qreal PhotoGrid::headingY(int heading) const
{
    return heading >= 0 && heading < m_headings.size() ? m_headings.at(heading).y : 0;
}

QString PhotoGrid::headingText(int heading) const
{
    return heading >= 0 && heading < m_headings.size() ? m_headings.at(heading).text : QString();
}

int PhotoGrid::firstHeadingAt(qreal y) const
{
    const auto it = std::lower_bound(m_headings.cbegin(), m_headings.cend(), y, [this](const Heading &h, qreal at) { return h.y + m_headingHeight < at; });
    return int(it - m_headings.cbegin());
}
