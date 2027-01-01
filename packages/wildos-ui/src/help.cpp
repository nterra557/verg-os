#include "help.h"

#include <KConfigGroup>
#include <KDesktopFile>
#include <KWaylandExtras>
#include <KWindowSystem>

#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QWindow>

#include <memory>

using namespace Qt::StringLiterals;

namespace
{
const QString opener = u"/usr/libexec/wildos/open-help"_s;
const QString helpApp = u"org.wildos.help"_s;

void run(const QStringList &command, const QString &app, const QString &token)
{
    QProcess process;
    // In a scope of its own, as Start opens apps: opened from the taskbar or
    // from another app, it is not counted as part of that one and outlives it.
    const QString scope = QStandardPaths::findExecutable(u"systemd-run"_s);
    if (!scope.isEmpty()) {
        process.setProgram(scope);
        process.setArguments(QStringList{u"--user"_s, u"--scope"_s, u"--quiet"_s,
                                         u"--unit=app-%1-%2.scope"_s.arg(app, QUuid::createUuid().toString(QUuid::Id128)), u"--"_s}
                             + command);
    } else {
        process.setProgram(command.first());
        process.setArguments(command.mid(1));
    }
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.remove(u"XDG_ACTIVATION_TOKEN"_s);
    if (!token.isEmpty()) {
        environment.insert(u"XDG_ACTIVATION_TOKEN"_s, token);
    }
    process.setProcessEnvironment(environment);
    process.startDetached();
}

// With a token from the window in use, so a window that is already open comes
// to the front instead of only marking its taskbar button.
void start(const QStringList &command, const QString &app)
{
    QWindow *window = QGuiApplication::focusWindow();
    if (!window || !KWindowSystem::isPlatformWayland()) {
        run(command, app, {});
        return;
    }
    const quint32 serial = KWaylandExtras::lastInputSerial(window);
    auto done = std::make_shared<bool>(false);
    auto connection = std::make_shared<QMetaObject::Connection>();
    const auto finish = [done, connection, command, app](const QString &token) {
        if (!*done) {
            *done = true;
            QObject::disconnect(*connection);
            run(command, app, token);
        }
    };
    *connection = QObject::connect(KWaylandExtras::self(), &KWaylandExtras::xdgActivationTokenArrived, qApp, [finish, serial](int arrived, const QString &token) {
        if (quint32(arrived) == serial) {
            finish(token);
        }
    });
    QTimer::singleShot(1000, qApp, [finish] {
        finish({});
    });
    KWaylandExtras::requestXdgActivationToken(window, serial, app);
}

QString desktopFile(const QString &app)
{
    return app.isEmpty() ? QString() : QStandardPaths::locate(QStandardPaths::ApplicationsLocation, app + u".desktop"_s);
}

void startApp(const QString &app, const QStringList &arguments)
{
    const QString file = desktopFile(app);
    if (file.isEmpty()) {
        return;
    }
    QStringList command = QProcess::splitCommand(KDesktopFile(file).desktopGroup().readEntry("Exec", QString()));
    command.removeIf([](const QString &word) {
        return word.size() == 2 && word.startsWith(u'%');
    });
    if (!command.isEmpty()) {
        start(command + arguments, app);
    }
}
}

Help::Help(QObject *parent)
    : QObject(parent)
{
}

QString Help::pageOf(const QString &desktopFileName)
{
    static const QHash<QString, QString> pages{
        {u"org.wildos.archive"_s, u"apps/notes-music-videos-and-archive#archive"_s},
        {u"org.wildos.backup"_s, u"apps/backup"_s},
        {u"org.wildos.calendar"_s, u"using/calendar"_s},
        {u"org.wildos.cooler"_s, u"apps/cooler"_s},
        {u"org.wildos.disks"_s, u"apps/disks"_s},
        {u"org.wildos.edgewidgets"_s, u"using/widgets"_s},
        {u"org.wildos.files"_s, u"using/files"_s},
        {u"rustyfiles"_s, u"using/files"_s},
        {u"org.wildos.games"_s, u"apps/games"_s},
        {u"org.wildos.mail"_s, u"using/mail"_s},
        {u"org.wildos.music"_s, u"apps/notes-music-videos-and-archive#music"_s},
        {u"org.wildos.notes"_s, u"apps/notes-music-videos-and-archive#notes"_s},
        {u"org.wildos.pdf"_s, u"apps/pdf"_s},
        {u"org.wildos.pictures"_s, u"apps/pictures"_s},
        {u"org.wildos.remote"_s, u"apps/remote"_s},
        {u"org.wildos.report"_s, u"troubleshooting/report-a-problem"_s},
        {u"org.wildos.screenshot"_s, u"apps/capture"_s},
        {u"org.wildos.store"_s, u"apps/the-store"_s},
        {u"org.wildos.taskmanager"_s, u"apps/task-manager"_s},
        {u"org.wildos.videos"_s, u"apps/notes-music-videos-and-archive#videos"_s},
        {u"org.wildos.voice"_s, u"apps/voice"_s},
        {u"org.wildos.winmode"_s, u"windows-mode/guide"_s},
        {u"libreoffice-calc"_s, u"apps/write-tables-and-slides"_s},
        {u"libreoffice-impress"_s, u"apps/write-tables-and-slides"_s},
        {u"libreoffice-writer"_s, u"apps/write-tables-and-slides"_s},
    };
    return pages.value(desktopFileName);
}

QString Help::page() const
{
    return pageOf(QGuiApplication::desktopFileName());
}

void Help::open(const QString &article) const
{
    start(article.isEmpty() ? QStringList{opener} : QStringList{opener, article}, helpApp);
}

bool Help::installed() const
{
    return !desktopFile(helpApp).isEmpty();
}

QVariantMap Help::entry(const QString &topic) const
{
    // Read each time: it is a few kilobytes, asked for when somebody chooses
    // Show me, and an update can replace it while the taskbar runs.
    const QString other = qEnvironmentVariable("WILDOS_SHOWME");
    QFile file(other.isEmpty() ? u"/usr/share/wildos-help/showme.json"_s : other);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object().value(topic).toObject().toVariantMap();
}

void Help::showMe(const QString &topic) const
{
    const QVariantMap entry = this->entry(topic);
    const QString page = entry.value(u"page"_s).toString();
    if (!page.isEmpty()) {
        start({u"wildos-settings"_s, u"--page"_s, page, u"--show"_s, topic}, u"org.wildos.settings"_s);
    } else {
        startApp(entry.value(u"app"_s).toString(), {u"--show"_s, topic});
    }
}

void Help::openPage(const QString &page) const
{
    start({u"wildos-settings"_s, u"--page"_s, page}, u"org.wildos.settings"_s);
}

void Help::openApp(const QString &app) const
{
    startApp(app, {});
}

QString Help::appName(const QString &app) const
{
    const QString file = desktopFile(app);
    return file.isEmpty() ? QString() : KDesktopFile(file).readName();
}

QString Help::appIcon(const QString &app) const
{
    const QString file = desktopFile(app);
    return file.isEmpty() ? QString() : KDesktopFile(file).readIcon();
}
