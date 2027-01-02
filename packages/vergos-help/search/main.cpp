#include "engine.h"
#include "lockdown.h"
#include "service.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QTimer>

namespace
{
constexpr int IdleSeconds = 60;

// Qt's own warnings can quote a message from the bus, and a message holds
// a question.
void sayNothing(QtMsgType, const QMessageLogContext &, const QString &)
{
}
}

int main(int argc, char **argv)
{
    keepOutOfCrashReports();
    qInstallMessageHandler(sayNothing);
    QCoreApplication app(argc, argv);

    const QString folder = qEnvironmentVariable("VERGOS_SEARCH_DATA", QStringLiteral(VERGOS_HELP_DATA));
    auto engine = std::make_unique<Engine>(folder);
    if (qEnvironmentVariableIsSet("VERGOS_SEARCH_KEEP_ALL")) {
        engine->keepAll();
    }
    bool given = false;
    const int seconds = qEnvironmentVariableIntValue("VERGOS_SEARCH_IDLE", &given);
    Service service(std::move(engine), given ? seconds : IdleSeconds);

    auto bus = QDBusConnection::sessionBus();
    const auto name = QStringLiteral("org.vergos.Search1");
    if (!bus.registerObject(QStringLiteral("/org/vergos/Search1"), &service, QDBusConnection::ExportScriptableSlots)) {
        return 1;
    }
    // Before the name, so no question is ever heard without it.
    if (!lockDown()) {
        return 1;
    }
    if (!bus.registerService(name)) {
        return 1;
    }

    QObject::connect(&service, &Service::idle, &app, [&] {
        // Whatever arrives from here on starts the service again.
        bus.unregisterService(name);
        QTimer::singleShot(100, &app, &QCoreApplication::quit);
    });
    return app.exec();
}
