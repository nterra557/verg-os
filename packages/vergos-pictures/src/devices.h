#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

// Phones, cameras, memory cards and sticks plugged in now.
class PluggedIn : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // { id, name, kind: "phone", "camera", "card" or "stick" }
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)

public:
    explicit PluggedIn(QObject *parent);
    static PluggedIn *instance();
    static PluggedIn *create(QQmlEngine *, QJSEngine *);

    QVariantList devices() const { return m_devices; }
    Q_INVOKABLE QVariantMap device(const QString &id) const;
    // The device an address from AutoPlay belongs to: mtp:udi=..., camera:/
    // or the folder a card is mounted at. Empty when there is none.
    QString idFor(const QString &address) const;
    // Where its pictures are; mounts a card first. Answers through located().
    void locate(const QString &id);

Q_SIGNALS:
    void changed();
    void located(const QString &id, const QString &address, const QString &error);

private:
    void look();
    QVariantList m_devices;
};
