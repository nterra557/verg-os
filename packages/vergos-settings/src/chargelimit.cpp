#include "chargelimit.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

namespace
{
const QString supplies = QStringLiteral("/sys/class/power_supply");
const QString helper = QStringLiteral("/usr/libexec/vergos/settings-charge-limit");
const QString savedFile = QStringLiteral("/var/lib/vergos/charge-limit");
const QString refusedFile = QStringLiteral("/var/lib/vergos/charge-limit-refused");
const QString dellAttributes = QStringLiteral("/sys/class/firmware-attributes/dell-wmi-sysman/attributes");

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray();
}

bool dellSupported()
{
    return readFile(dellAttributes + QStringLiteral("/PrimaryBattChargeCfg/possible_values")).split(';').contains(QByteArrayLiteral("Custom"))
        && QFile::exists(dellAttributes + QStringLiteral("/PrimaryBattChargeCfg/current_value"))
        && QFile::exists(dellAttributes + QStringLiteral("/CustomChargeStart/current_value"))
        && QFile::exists(dellAttributes + QStringLiteral("/CustomChargeStop/current_value"));
}
}

ChargeLimit::ChargeLimit(QObject *parent)
    : QObject(parent)
{
    refresh();
}

void ChargeLimit::refresh()
{
    m_available = false;
    m_limit = 0;
    bool hasBattery = false;
    const QStringList names = QDir(supplies).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &name : names) {
        const QString dir = supplies + QLatin1Char('/') + name;
        if (readFile(dir + QStringLiteral("/type")) != "Battery" || readFile(dir + QStringLiteral("/scope")) == "Device") {
            continue;
        }
        hasBattery = true;
        const QFileInfo end(dir + QStringLiteral("/charge_control_end_threshold"));
        // A value nobody may write is the firmware's to decide.
        if (!end.exists() || !(end.permissions() & QFile::WriteOwner)) {
            continue;
        }
        m_available = QFile::exists(helper);
        const int percent = readFile(end.filePath()).toInt();
        if (percent > 0 && percent < 100 && (m_limit == 0 || percent < m_limit)) {
            m_limit = percent;
        }
    }
    // Some Dell laptops keep the charge settings in the BIOS instead. Its
    // current values are root-only, so the helper's remembered limit is the
    // one Settings can show.
    if (!m_available && hasBattery && dellSupported()) {
        m_available = QFile::exists(helper);
        const int saved = readFile(savedFile).toInt();
        if (saved > 0 && saved < 100) {
            m_limit = saved;
        }
    }

    // These two drivers only take 80.
    const bool onlyEighty = QFile::exists(QStringLiteral("/sys/module/lg_laptop")) || QFile::exists(QStringLiteral("/sys/module/toshiba_acpi"));
    const QList<QByteArray> refused = readFile(refusedFile).split('\n');
    m_choices.clear();
    for (const int percent : {60, 70, 80, 90}) {
        if (percent == m_limit || (!refused.contains(QByteArray::number(percent)) && (percent == 80 || !onlyEighty))) {
            m_choices.append(percent);
        }
    }
    Q_EMIT changed();
}

void ChargeLimit::setLimit(int percent)
{
    if (m_busy || percent == m_limit) {
        return;
    }
    m_busy = true;
    Q_EMIT changed();
    auto process = new QProcess(this);
    const auto finish = [this, process, percent](int code) {
        process->deleteLater();
        m_busy = false;
        refresh();
        if (code == 126 || code == 127) {
            Q_EMIT failed(tr("Nothing was changed because the password was not given."));
        } else if (code == 4 && percent > 0) {
            Q_EMIT failed(tr("This laptop doesn't take a limit of %1%, so nothing was changed.").arg(percent));
        } else if (code != 0) {
            Q_EMIT failed(tr("The setting could not be changed."));
        } else {
            Q_EMIT failed(QString());
        }
    };
    connect(process, &QProcess::finished, this, finish);
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finish(1);
        }
    });
    process->start(QStringLiteral("pkexec"), {helper, percent > 0 ? QString::number(percent) : QStringLiteral("off")});
}
