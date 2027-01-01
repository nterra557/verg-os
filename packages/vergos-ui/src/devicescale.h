#pragma once

#include <QQmlEngine>
#include <QQuickItem>

// How many of the screen's real pixels one of the window's pixels covers, for
// what has to line up with them to stay sharp at 125% or 150%. QML's
// Screen.devicePixelRatio is the screen's own scale, which on Wayland can be
// a rounded up whole number.
class DeviceScale : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    // 1 until it is in a window.
    Q_PROPERTY(qreal ratio READ ratio NOTIFY ratioChanged)

public:
    explicit DeviceScale(QQuickItem *parent = nullptr)
        : QQuickItem(parent)
    {
        // Qt tells only items that say they draw something when the scale
        // changes, and on Wayland a window learns its real one, 1.5 and not
        // 2, after it is shown.
        setFlag(ItemHasContents);
    }

    qreal ratio() const { return m_ratio; }

Q_SIGNALS:
    void ratioChanged();

protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    qreal m_ratio = 1;
};
