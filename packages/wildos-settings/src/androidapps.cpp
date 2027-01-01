#include "androidapps.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>

namespace
{
const QString tool = QStringLiteral("/usr/bin/wildos-android");
}

AndroidApps::AndroidApps(QObject *parent)
    : QObject(parent)
    , m_poll(new QTimer(this))
{
    m_poll->setInterval(2000);
    connect(m_poll, &QTimer::timeout, this, &AndroidApps::refresh);
    refresh();
    m_poll->start();
}

bool AndroidApps::installed() const
{
    return QFile::exists(tool);
}

void AndroidApps::applyStatus(const QVariantMap &status)
{
    const bool enabled = status.value(QStringLiteral("enabled")).toBool();
    const bool initialised = status.value(QStringLiteral("initialised")).toBool();
    const bool nvidia = status.value(QStringLiteral("nvidia")).toBool();
    const QString session = status.value(QStringLiteral("session")).toString();
    QString detail;
    if (!installed()) {
        detail = tr("Android app support is not installed on this PC.");
    } else if (!enabled) {
        detail = tr("Off. Nothing Android runs, and no Android system is downloaded, until you turn this on.");
    } else if (nvidia) {
        detail = tr("On. This PC has NVIDIA graphics, so Android apps use software rendering and games will be slow.");
    } else {
        detail = tr("On. Double-click an APK to install it. Installed apps appear in Start.");
    }
    if (enabled == m_enabled && initialised == m_initialised && nvidia == m_nvidia && session == m_session && detail == m_detail) {
        return;
    }
    m_enabled = enabled;
    m_initialised = initialised;
    m_nvidia = nvidia;
    m_session = session;
    m_detail = detail;
    Q_EMIT changed();
}

void AndroidApps::refresh()
{
    if (!installed() || m_busy) {
        if (!installed()) {
            applyStatus({});
        }
        return;
    }
    auto process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process](int code) {
        process->deleteLater();
        if (code != 0) {
            return;
        }
        const auto doc = QJsonDocument::fromJson(process->readAllStandardOutput());
        applyStatus(doc.object().toVariantMap());
    });
    process->start(tool, {QStringLiteral("status"), QStringLiteral("--json")});
}

void AndroidApps::setEnabled(bool on)
{
    if (!installed() || m_busy || on == m_enabled) {
        return;
    }
    m_busy = true;
    Q_EMIT changed();
    m_process = new QProcess(this);
    connect(m_process, &QProcess::finished, this, [this](int code) { finished(code); });
    m_process->start(tool, {on ? QStringLiteral("enable") : QStringLiteral("disable"), QStringLiteral("--gui")});
}

void AndroidApps::finished(int code)
{
    if (m_process) {
        m_process->deleteLater();
        m_process = nullptr;
    }
    m_busy = false;
    if (code == 126 || code == 127) {
        Q_EMIT failed(tr("The password was not given."));
    } else if (code != 0) {
        Q_EMIT failed(tr("Android apps could not be changed. The dialog from Android apps has the details."));
    }
    Q_EMIT changed();
    refresh();
}
