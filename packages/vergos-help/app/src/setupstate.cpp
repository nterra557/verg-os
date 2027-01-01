#include "setupstate.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

namespace
{
const QString fprintService = QStringLiteral("net.reactivated.Fprint");
const QString linkService = QStringLiteral("org.vergos.Link");

bool canRun(const char *program)
{
    return !QStandardPaths::findExecutable(QString::fromLatin1(program)).isEmpty();
}

QString config(const QString &name)
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u'/' + name;
}

// Backup's list of drives, which Settings > Recovery reads the same way.
bool backupMissing()
{
    if (!canRun("vergos-backup")) {
        return false;
    }
    const QSettings settings(config(QStringLiteral("vergos/backup.conf")), QSettings::IniFormat);
    return QJsonDocument::fromJson(settings.value(QStringLiteral("drives/list")).toString().toUtf8()).array().isEmpty();
}

// Mail's own list of accounts (vergos-mail, accounts.cpp).
bool mailMissing()
{
    if (!canRun("vergos-mail")) {
        return false;
    }
    QFile file(config(QStringLiteral("vergos-mail/accounts.json")));
    return !file.open(QIODevice::ReadOnly) || QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("accounts")).toArray().isEmpty();
}

QByteArray wholeFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Set up or being set up, as Settings tells (windowsmode.cpp), and only on a
// PC whose processor and memory its own check would let through
// (vergos-winmode, pccheck.h: 4.8 GiB). Inside a virtual machine it is too
// slow to suggest.
bool windowsMissing()
{
    const QString folder = QStringLiteral("/var/lib/vergos/winmode/");
    if (!canRun("vergos-winmode") || QFile::exists(folder + QStringLiteral("domain.xml")) || QFile::exists(folder + QStringLiteral("setting-up"))) {
        return false;
    }
    if (!QFile::exists(QStringLiteral("/dev/kvm"))) {
        return false;
    }
    const QByteArray processor = wholeFile(QStringLiteral("/proc/cpuinfo"));
    const qsizetype flags = processor.indexOf("\nflags");
    if (processor.mid(flags, processor.indexOf('\n', flags + 1) - flags).contains(" hypervisor")) {
        return false;
    }
    for (const QByteArray &line : wholeFile(QStringLiteral("/proc/meminfo")).split('\n')) {
        if (line.startsWith("MemTotal:")) {
            return line.mid(9).trimmed().split(' ').value(0).toLongLong() >= qint64(4.8 * 1024 * 1024);
        }
    }
    return false;
}
}

SetupState::SetupState(QObject *parent)
    : QObject(parent)
{
    refresh();
}

void SetupState::set(const QString &id, bool missing)
{
    if (missing) {
        m_found.insert(id);
    } else {
        m_found.remove(id);
    }
}

void SetupState::show()
{
    m_shown = true;
    QStringList list;
    for (const char *id : {"backup", "fingerprint", "phone", "mail", "windows"}) {
        if (m_found.contains(QLatin1String(id))) {
            list << QString::fromLatin1(id);
        }
    }
    if (list != m_missing) {
        m_missing = list;
        Q_EMIT changed();
    }
}

void SetupState::refresh()
{
    if (m_waiting > 0) {
        return;
    }
    set(QStringLiteral("backup"), backupMissing());
    set(QStringLiteral("mail"), mailMissing());
    set(QStringLiteral("windows"), windowsMissing());
    readFingerprint();
    readPhone();
    if (m_waiting == 0 || m_shown) {
        show();
    } else {
        QTimer::singleShot(500, this, &SetupState::show);
    }
}

void SetupState::readFingerprint()
{
    const auto ask = [this](const QString &path, const QString &interface, const QString &method, const QVariantList &arguments, auto then) {
        QDBusMessage message = QDBusMessage::createMethodCall(fprintService, path, interface, method);
        message.setArguments(arguments);
        ++m_waiting;
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, 5000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, then](QDBusPendingCallWatcher *w) {
            w->deleteLater();
            --m_waiting;
            then(w->reply());
            if (m_waiting == 0) {
                show();
            }
        });
    };
    // No reader, or no fprintd, is an error here, and so no row.
    ask(QStringLiteral("/net/reactivated/Fprint/Manager"), fprintService + QStringLiteral(".Manager"), QStringLiteral("GetDefaultDevice"), {},
        [this, ask](const QDBusMessage &device) {
            if (device.type() != QDBusMessage::ReplyMessage || device.arguments().isEmpty()) {
                set(QStringLiteral("fingerprint"), false);
                return;
            }
            // An empty name is the person's own account, which fprintd
            // answers without asking them to prove who they are.
            ask(device.arguments().constFirst().value<QDBusObjectPath>().path(), fprintService + QStringLiteral(".Device"),
                QStringLiteral("ListEnrolledFingers"), {QString()}, [this](const QDBusMessage &fingers) {
                    const bool none = fingers.errorName() == fprintService + QStringLiteral(".Error.NoEnrolledPrints")
                        || (fingers.type() == QDBusMessage::ReplyMessage && fingers.arguments().value(0).toStringList().isEmpty());
                    set(QStringLiteral("fingerprint"), none);
                });
        });
}

void SetupState::readPhone()
{
    // The daemon runs for the whole session. When it doesn't, whether a
    // phone is linked isn't known, and starting it would only be for this.
    if (!QDBusConnection::sessionBus().interface()) {
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(linkService, QStringLiteral("/org/vergos/Link"), linkService, QStringLiteral("Devices"));
    message.setAutoStartService(false);
    ++m_waiting;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 5000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        --m_waiting;
        const QDBusMessage reply = w->reply();
        bool missing = false;
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            missing = true;
            const auto list = reply.arguments().constFirst().value<QDBusArgument>();
            list.beginArray();
            while (!list.atEnd()) {
                QVariantMap device;
                list >> device;
                if (device.value(QStringLiteral("type")).toString() == QLatin1String("phone")) {
                    missing = false;
                }
            }
            list.endArray();
        }
        set(QStringLiteral("phone"), missing);
        if (m_waiting == 0) {
            show();
        }
    });
}
