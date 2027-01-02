#include "firstsetup.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

FirstSetup::FirstSetup(QObject *parent)
    : QObject(parent)
{
    refresh();
}

void FirstSetup::applyDetect(const QByteArray &json)
{
    const auto doc = QJsonDocument::fromJson(json);
    const auto obj = doc.object();
    m_online = obj.value(QStringLiteral("online")).toBool();
    m_chrome = obj.value(QStringLiteral("chrome")).toBool();
    m_opera = obj.value(QStringLiteral("opera")).toBool();
    m_items.clear();
    for (const auto &value : obj.value(QStringLiteral("items")).toArray()) {
        m_items.append(value.toObject().toVariantMap());
    }
}

void FirstSetup::refresh()
{
    QProcess detect;
    detect.start(QStringLiteral("vergos-welcome-setup"), {QStringLiteral("detect"), QStringLiteral("--json")});
    if (!detect.waitForFinished(15000) || detect.exitCode() != 0) {
        m_error = QStringLiteral("Could not check this PC's hardware.");
        Q_EMIT changed();
        return;
    }
    m_error.clear();
    applyDetect(detect.readAllStandardOutput());
    Q_EMIT changed();
}

void FirstSetup::install(bool drivers, bool libreoffice, bool multimedia, bool chrome, bool opera)
{
    if (m_busy) {
        return;
    }
    if (!drivers && !libreoffice && !multimedia && !chrome && !opera) {
        Q_EMIT finished(true);
        return;
    }
    if (!m_online && (drivers || libreoffice || multimedia || chrome || opera)) {
        // Drivers already in the image can stay; network installs are skipped.
        if (!libreoffice && !multimedia && !chrome && !opera) {
            Q_EMIT finished(true);
            return;
        }
    }

    m_busy = true;
    m_progress = 5;
    m_progressText = QStringLiteral("Installing");
    m_error.clear();
    Q_EMIT changed();

    if (m_process) {
        m_process->deleteLater();
    }
    m_process = new QProcess(this);
    QStringList args{QStringLiteral("install"), QStringLiteral("--progress")};
    if (drivers)
        args << QStringLiteral("--drivers");
    if (libreoffice)
        args << QStringLiteral("--libreoffice");
    if (multimedia)
        args << QStringLiteral("--multimedia");
    if (chrome)
        args << QStringLiteral("--chrome");
    if (opera)
        args << QStringLiteral("--opera");

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        const auto lines = QString::fromUtf8(m_process->readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            const auto parts = line.split(QLatin1Char(' '));
            if (parts.size() >= 2 && parts[0] == QLatin1String("progress")) {
                m_progress = parts[1].toInt();
                if (parts.size() >= 3)
                    m_progressText = parts[2];
                Q_EMIT changed();
            }
        }
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_busy = false;
        const bool ok = status == QProcess::NormalExit && code == 0;
        if (!ok) {
            const auto err = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
            m_error = err.isEmpty() ? QStringLiteral("The drivers and apps could not be installed.") : err;
        } else {
            m_progress = 100;
        }
        refresh();
        Q_EMIT finished(ok);
    });
    m_process->start(QStringLiteral("vergos-welcome-setup"), args);
}
