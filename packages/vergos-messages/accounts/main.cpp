// vergos-messages-accounts: keeps the messengers connected on this PC signed
// in while Messages is closed, so their messages still pop up. It starts with
// the session once one is connected, and otherwise only while the app asks.

#include "accounts.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDir>
#include <QLocale>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTimer>
#include <QTranslator>

#include <csignal>
#include <sys/signalfd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    // Asked to end, it closes each engine's store first. Before Qt has any
    // threads, so none of them takes the signal instead.
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGTERM);
    sigaddset(&signals, SIGINT);
    pthread_sigmask(SIG_BLOCK, &signals, nullptr);
    ::signal(SIGPIPE, SIG_IGN);

    QCoreApplication app(argc, argv);
    app.setApplicationName(u"vergos-messages-accounts"_s);
    QTranslator translator;
    if (translator.load(QLocale(), u"vergos-messages"_s, u"_"_s, u"/usr/share/vergos/translations"_s)) {
        app.installTranslator(&translator);
    }

    QSocketNotifier asked(::signalfd(-1, &signals, SFD_CLOEXEC), QSocketNotifier::Read);
    QObject::connect(&asked, &QSocketNotifier::activated, &app, &QCoreApplication::quit);

    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/vergos-messages"_s;
    const QString settings = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/vergos/messages-accounts.ini"_s;
    Accounts accounts(data, settings);
    // The name last, once there is something behind it.
    if (!accounts.registerOn(u"/org/vergos/Messages/Accounts"_s) || !QDBusConnection::sessionBus().registerService(u"org.vergos.Messages.Accounts"_s)) {
        qWarning("Already running, or there is no session bus");
        return 1;
    }
    QTimer rest;
    rest.setInterval(60000);
    QObject::connect(&rest, &QTimer::timeout, &app, [&accounts] {
        if (accounts.idle()) {
            QCoreApplication::quit();
        }
    });
    rest.start();
    return app.exec();
}
