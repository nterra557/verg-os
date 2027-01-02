#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

// Where the battery stops charging (Settings > System > Power and battery),
// on laptops whose driver lets it be set. Read from the kernel's own files,
// so a limit set in the laptop's firmware or by KDE shows as it is; changed
// by the root helper settings-charge-limit, which also remembers it for the
// next start-up. Dell laptops that keep the settings only in the BIOS
// (dell-wmi-sysman) are read through that remembered limit, as their current
// value files are root-only.
class ChargeLimit : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool available READ available NOTIFY changed)
    // Per cent, or 0 when the battery charges to full.
    Q_PROPERTY(int limit READ limit NOTIFY changed)
    // The limits this laptop can be given, without any it turned down.
    Q_PROPERTY(QVariantList choices READ choices NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)

public:
    explicit ChargeLimit(QObject *parent = nullptr);

    bool available() const { return m_available; }
    int limit() const { return m_limit; }
    QVariantList choices() const { return m_choices; }
    bool busy() const { return m_busy; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setLimit(int percent);

Q_SIGNALS:
    void changed();
    void failed(const QString &message);

private:
    bool m_available = false;
    int m_limit = 0;
    QVariantList m_choices;
    bool m_busy = false;
};
