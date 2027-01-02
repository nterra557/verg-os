#pragma once

#include "photosource.h"

#include <QPointer>
#include <QRectF>

// Where every picture goes: rows that keep each one's own shape and fill the
// width, under a heading for each month. Only numbers, worked out for the
// whole list at once, so the page is its full length from the start and a
// jump to any place in 20,000 pictures lands exactly.
class PhotoGrid : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(PhotoSource *source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(qreal width MEMBER m_width WRITE setWidth NOTIFY laidOut)
    Q_PROPERTY(qreal rowHeight MEMBER m_rowHeight WRITE setRowHeight NOTIFY laidOut)
    // A row of one or two never grows past this.
    Q_PROPERTY(qreal maxHeight MEMBER m_maxHeight WRITE setMaxHeight NOTIFY laidOut)
    Q_PROPERTY(qreal gap MEMBER m_gap CONSTANT)
    Q_PROPERTY(qreal headingHeight MEMBER m_headingHeight WRITE setHeadingHeight NOTIFY laidOut)
    Q_PROPERTY(bool months MEMBER m_months WRITE setMonths NOTIFY laidOut)
    Q_PROPERTY(qreal height READ height NOTIFY laidOut)
    Q_PROPERTY(int revision READ revision NOTIFY laidOut)
    Q_PROPERTY(int headingCount READ headingCount NOTIFY laidOut)

public:
    explicit PhotoGrid(QObject *parent = nullptr);

    PhotoSource *source() const { return m_source; }
    void setSource(PhotoSource *source);
    void setWidth(qreal width);
    void setRowHeight(qreal height);
    void setMaxHeight(qreal height);
    void setHeadingHeight(qreal height);
    void setMonths(bool months);
    qreal height() const { return m_height; }
    int revision() const { return m_revision; }
    int headingCount() const { return int(m_headings.size()); }

    Q_INVOKABLE QRectF tile(int index) const;
    // The first picture whose row ends below y, and the last whose row
    // starts above it.
    Q_INVOKABLE int firstAt(qreal y) const;
    Q_INVOKABLE int lastAt(qreal y) const;
    // The one a row up or down from this one, nearest across.
    Q_INVOKABLE int beside(int index, int rows) const;
    Q_INVOKABLE qreal headingY(int heading) const;
    Q_INVOKABLE QString headingText(int heading) const;
    Q_INVOKABLE int firstHeadingAt(qreal y) const;

Q_SIGNALS:
    void sourceChanged();
    void laidOut();

private:
    void layOut();

    struct Heading {
        qreal y;
        QString text;
    };
    QPointer<PhotoSource> m_source;
    qreal m_width = 0;
    qreal m_rowHeight = 178;
    qreal m_maxHeight = 0;
    qreal m_gap = 5;
    qreal m_headingHeight = 45;
    bool m_months = true;
    qreal m_height = 0;
    int m_revision = 0;
    QList<QRectF> m_tiles;
    QList<Heading> m_headings;
};
