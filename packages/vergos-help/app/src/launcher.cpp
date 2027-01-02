#include "launcher.h"
#include "guides.h"

#include <KConfigGroup>
#include <KDesktopFile>
#include <KWaylandExtras>
#include <KWindowSystem>

#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <functional>
#include <memory>

namespace
{
QString desktopFile(const QString &id)
{
    if (id.isEmpty() || id.contains(u'/')) {
        return {};
    }
    const QString name = id.endsWith(QLatin1String(".desktop")) ? id : id + QStringLiteral(".desktop");
    return QStandardPaths::locate(QStandardPaths::ApplicationsLocation, name);
}

QString program(const QString &id)
{
    const QString path = desktopFile(id);
    if (path.isEmpty()) {
        return {};
    }
    const QStringList words = QProcess::splitCommand(KDesktopFile(path).desktopGroup().readEntry("Exec"));
    return words.isEmpty() ? QString() : QStandardPaths::findExecutable(words.first());
}

void start(const QString &program, const QStringList &arguments, const QString &token)
{
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    if (!token.isEmpty()) {
        environment.insert(QStringLiteral("XDG_ACTIVATION_TOKEN"), token);
    }
    process.setProcessEnvironment(environment);
    process.startDetached();
}

// Calls `then` with a token from the compositor, or an empty one when it
// has none to give (X11, or no answer in half a second).
void withToken(QObject *context, QQuickItem *from, const std::function<void(const QString &)> &then)
{
    QWindow *window = from ? from->window() : nullptr;
    if (!KWindowSystem::isPlatformWayland() || !window) {
        then({});
        return;
    }
    const quint32 serial = KWaylandExtras::lastInputSerial(window);
    auto connection = std::make_shared<QMetaObject::Connection>();
    auto done = std::make_shared<bool>(false);
    const auto finish = [connection, done, then](const QString &token) {
        if (!*done) {
            *done = true;
            QObject::disconnect(*connection);
            then(token);
        }
    };
    *connection = QObject::connect(KWaylandExtras::self(), &KWaylandExtras::xdgActivationTokenArrived, context,
                                   [serial, finish](int arrived, const QString &token) {
                                       if (quint32(arrived) == serial) {
                                           finish(token);
                                       }
                                   });
    KWaylandExtras::requestXdgActivationToken(window, serial, QString());
    QTimer::singleShot(500, context, [finish] {
        finish({});
    });
}
}

void Launcher::run(const QString &program, const QStringList &arguments, QQuickItem *from)
{
    if (!program.isEmpty()) {
        withToken(this, from, [program, arguments](const QString &token) {
            start(program, arguments, token);
        });
    }
}

void Launcher::openPage(const QString &page, QQuickItem *from)
{
    run(QStandardPaths::findExecutable(QStringLiteral("vergos-settings")), {QStringLiteral("--page"), page}, from);
}

void Launcher::openApp(const QString &desktopId, QQuickItem *from)
{
    run(program(desktopId), {}, from);
}

void Launcher::show(const QString &topic, const QString &page, const QString &desktopId, QQuickItem *from)
{
    if (!page.isEmpty()) {
        run(QStandardPaths::findExecutable(QStringLiteral("vergos-settings")),
            {QStringLiteral("--page"), page, QStringLiteral("--show"), topic}, from);
    } else {
        run(program(desktopId), {QStringLiteral("--show"), topic}, from);
    }
}

void Launcher::openLink(const QString &address, QQuickItem *from)
{
    const QUrl url(address);
    if (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("mailto")) {
        return;
    }
    withToken(this, from, [url](const QString &token) {
        if (!token.isEmpty()) {
            qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
        }
        QDesktopServices::openUrl(url);
        qunsetenv("XDG_ACTIVATION_TOKEN");
    });
}

bool Launcher::canOpen(const QString &page, const QString &desktopId) const
{
    return !page.isEmpty() ? !QStandardPaths::findExecutable(QStringLiteral("vergos-settings")).isEmpty() : !program(desktopId).isEmpty();
}

QString Launcher::appName(const QString &desktopId) const
{
    const QString path = desktopFile(desktopId);
    return path.isEmpty() ? QString() : KDesktopFile(path).readName();
}

QVariantMap Launcher::showable(const QString &topic)
{
    if (!m_read) {
        m_read = true;
        QFile file(Guides::data() + QStringLiteral("/showme.json"));
        if (file.open(QIODevice::ReadOnly)) {
            m_showable = QJsonDocument::fromJson(file.readAll()).object().toVariantHash();
        }
    }
    const QVariantMap entry = m_showable.value(topic).toMap();
    const QString page = entry.value(QStringLiteral("page")).toString();
    const QString app = entry.value(QStringLiteral("app")).toString();
    if (entry.isEmpty() || !canOpen(page, app)) {
        return {};
    }
    return {{QStringLiteral("page"), page}, {QStringLiteral("app"), app}};
}

QVariantMap Launcher::sections(const QString &article)
{
    QVariantMap out;
    showable({});
    for (auto it = m_showable.cbegin(); it != m_showable.cend(); ++it) {
        if (it.key().section(u'#', 0, 0) != article || showable(it.key()).isEmpty()) {
            continue;
        }
        const QString anchor = it.key().section(u'#', 1);
        const QString shown = Guides::instance()->heading(article, anchor);
        if (anchor.isEmpty() || !shown.isEmpty()) {
            out.insert(shown, it.key());
        }
    }
    return out;
}

void Launcher::showTopic(const QString &topic, QQuickItem *from)
{
    const QVariantMap entry = showable(topic);
    if (!entry.isEmpty()) {
        show(topic, entry.value(QStringLiteral("page")).toString(), entry.value(QStringLiteral("app")).toString(), from);
    }
}
