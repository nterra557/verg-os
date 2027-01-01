#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QVariantMap>

class QProcess;
class QTimer;

// Apps > Android apps: optional Waydroid support. Off until turned on.
// The wildos-android tool does the work and asks for the administrator
// password; this only reads its status and starts enable or disable.
class AndroidApps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool installed READ installed CONSTANT)
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(bool initialised READ initialised NOTIFY changed)
    Q_PROPERTY(bool nvidia READ nvidia NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString session READ session NOTIFY changed)
    Q_PROPERTY(QString detail READ detail NOTIFY changed)

public:
    explicit AndroidApps(QObject *parent = nullptr);

    bool installed() const;
    bool enabled() const { return m_enabled; }
    bool initialised() const { return m_initialised; }
    bool nvidia() const { return m_nvidia; }
    bool busy() const { return m_busy; }
    QString session() const { return m_session; }
    QString detail() const { return m_detail; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setEnabled(bool on);

Q_SIGNALS:
    void changed();
    void failed(const QString &message);

private:
    void applyStatus(const QVariantMap &status);
    void finished(int code);

    QProcess *m_process = nullptr;
    QTimer *m_poll = nullptr;
    bool m_enabled = false;
    bool m_initialised = false;
    bool m_nvidia = false;
    bool m_busy = false;
    QString m_session;
    QString m_detail;
};
