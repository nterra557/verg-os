// vergos-session's Run part: the same box as vergos-rundialog, answering on
// org.vergos.rundialog as KDBusService did, so Win+R reaches it unchanged.

#include "runapp.h"
#include "runcore.h"

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QPointer>
#include <QVariantMap>

namespace
{
const QString busName = QStringLiteral("org.vergos.rundialog");
// Its own connection: /MainApplication is per connection, and every part
// answering as an application needs one.
const QString connectionName = QStringLiteral("vergos-part-rundialog");

QQmlEngine *sharedEngine = nullptr;
QPointer<RunCore> core;

// The two interfaces KDBusService served, both on one object. A second
// vergos-rundialog passes its command line through org.kde.KDBusService;
// the shortcut's desktop file starts a running unique app through
// org.freedesktop.Application.
class KDBusServiceAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KDBusService")

public:
    explicit KDBusServiceAdaptor(QObject *parent)
        : QDBusAbstractAdaptor(parent)
    {
    }

public Q_SLOTS:
    int CommandLine(const QStringList &arguments, const QString &, const QVariantMap &)
    {
        if (core) {
            core->app()->handle(arguments.mid(1));
        }
        return 0;
    }
};

class ApplicationAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Application")

public:
    explicit ApplicationAdaptor(QObject *parent)
        : QDBusAbstractAdaptor(parent)
    {
    }

public Q_SLOTS:
    void Activate(const QVariantMap &)
    {
        if (core) {
            core->app()->handle({});
        }
    }
    void Open(const QStringList &, const QVariantMap &)
    {
        Activate({});
    }
    void ActivateAction(const QString &, const QVariantList &, const QVariantMap &)
    {
        Activate({});
    }
};

QObject *service = nullptr;
}

extern "C" __attribute__((visibility("default"))) bool vergos_part_start()
{
    if (core) {
        return true;
    }
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName);
    // A vergos-rundialog of its own already holds the name (started before
    // the host); that one keeps working.
    if (!bus.isConnected() || !bus.registerService(busName)) {
        QDBusConnection::disconnectFromBus(connectionName);
        return false;
    }
    core = new RunCore;
    if (!core->load(sharedEngine)) {
        delete core;
        bus.unregisterService(busName);
        QDBusConnection::disconnectFromBus(connectionName);
        return false;
    }
    service = new QObject;
    new KDBusServiceAdaptor(service);
    new ApplicationAdaptor(service);
    bus.registerObject(QStringLiteral("/MainApplication"), service, QDBusConnection::ExportAdaptors);
    bus.registerObject(QStringLiteral("/org/vergos/rundialog"), service, QDBusConnection::ExportAdaptors);
    return true;
}

extern "C" __attribute__((visibility("default"))) void vergos_part_stop()
{
    if (!core) {
        return;
    }
    QDBusConnection bus(connectionName);
    bus.unregisterObject(QStringLiteral("/MainApplication"));
    bus.unregisterObject(QStringLiteral("/org/vergos/rundialog"));
    bus.unregisterService(busName);
    QDBusConnection::disconnectFromBus(connectionName);
    delete service;
    service = nullptr;
    delete core;
}

extern "C" __attribute__((visibility("default"))) void vergos_part_load(QQmlEngine *engine)
{
    sharedEngine = engine;
    vergos_part_start();
}

#include "part.moc"
