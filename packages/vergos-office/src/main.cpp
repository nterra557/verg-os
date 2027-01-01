#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFileInfo>
#include <QApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

#include "office.h"
#include "uilanguage.h"

// Opening Write, Tables or Slides again while its start screen is up brings that
// window forward instead of a second one.
class Remote : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.vergos.Office.Start")

public:
    explicit Remote(QQmlApplicationEngine *engine)
        : QObject(engine)
        , m_engine(engine)
    {
    }

public Q_SLOTS:
    Q_SCRIPTABLE void raise()
    {
        const auto roots = m_engine->rootObjects();
        if (auto window = roots.isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(roots.constFirst())) {
            if (window->visibility() == QWindow::Minimized) {
                window->showNormal();
            }
            window->show();
            window->raise();
            window->requestActivate();
        }
    }

private:
    QQmlApplicationEngine *m_engine;
};

int main(int argc, char *argv[])
{
    // One program under four names: vergos-write, vergos-tables and
    // vergos-slides are links to it, and --write, --tables or --slides pick
    // the same from any name.
    const std::string self = QFileInfo(QString::fromLocal8Bit(argv[0])).fileName().toStdString();
    Office::App which = self == "vergos-tables" ? Office::Tables : self == "vergos-slides" ? Office::Slides : Office::Write;
    bool blank = false;
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--get-language") == 0) {
            // From vergos-office-language.path, when the display language
            // chosen in Settings changes.
            return LanguagePack::ask() ? 0 : 1;
        }
        if (std::strcmp(argv[i], "--tables") == 0) {
            which = Office::Tables;
        } else if (std::strcmp(argv[i], "--slides") == 0) {
            which = Office::Slides;
        } else if (std::strcmp(argv[i], "--write") == 0) {
            which = Office::Write;
        } else if (std::strcmp(argv[i], "--new") == 0) {
            blank = true;
        } else if (std::strcmp(argv[i], "--") != 0 && argv[i][0] != '-') {
            files.emplace_back(argv[i]);
        }
    }
    Office::setApp(which);
    const bool tables = which == Office::Tables;
    const bool slides = which == Office::Slides;

    // VERGOS draws LibreOffice with its KDE look; a session can still
    // choose another.
    setenv("SAL_USE_VCLPLUGIN", "kf6", 0);
    UiLanguage::follow();

    // A file from Files or "Open with", or the launcher's New document. This
    // becomes LibreOffice, which starts without a splash of its own; until
    // its window is there VERGOS shows the app's icon if that takes long.
    if (!files.empty() || blank) {
        Office::waitForWarmUp();
        if (!Office::running()) {
            // Never draws, so the window's right to come to the front, which
            // Files passed on, is left for LibreOffice.
            QCoreApplication core(argc, argv);
            core.setApplicationName(QStringLiteral("vergos-office"));
            core.setOrganizationDomain(QStringLiteral("vergos.example"));
            Office::followSpellingLanguage();
            Office::attachNavigator();
        }
        const std::string soffice = Office::soffice().toStdString();
        std::vector<std::string> arguments{soffice, tables ? "--calc" : slides ? "--impress" : "--writer", "--nologo"};
        arguments.insert(arguments.end(), files.begin(), files.end());
        std::vector<char *> args;
        for (auto &argument : arguments) {
            args.push_back(argument.data());
        }
        args.push_back(nullptr);
        execv(soffice.c_str(), args.data());
        return 127;
    }

    // A QApplication, not a QGuiApplication: only then does the KDE
    // platform theme hand open and save dialogs to the VERGOS file dialog.
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("vergos-office"));
    app.setOrganizationDomain(QStringLiteral("vergos.example"));
    app.setApplicationVersion(QStringLiteral(VERGOS_OFFICE_VERSION));
    // LibreOffice's own ids, which the Write, Tables and Slides launchers are
    // installed under, so the start screen and the documents it opens share
    // one taskbar button.
    app.setDesktopFileName(tables ? QStringLiteral("libreoffice-calc") : slides ? QStringLiteral("libreoffice-impress") : QStringLiteral("libreoffice-writer"));
    app.setWindowIcon(QIcon::fromTheme(tables ? QStringLiteral("org.vergos.tables") : slides ? QStringLiteral("org.vergos.slides") : QStringLiteral("org.vergos.write")));
    Office::followSpellingLanguage();
    Office::attachNavigator();

    const QString service = tables ? QStringLiteral("org.vergos.Tables") : slides ? QStringLiteral("org.vergos.Slides") : QStringLiteral("org.vergos.Write");
    const QString path = QStringLiteral("/Start");
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface()->isServiceRegistered(service)) {
        bus.call(QDBusMessage::createMethodCall(service, path, QStringLiteral("org.vergos.Office.Start"), QStringLiteral("raise")));
        return 0;
    }

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, []() {
        QCoreApplication::exit(1);
    }, Qt::QueuedConnection);
    engine.loadFromModule("Vergos.Office", "Main");
    // Opening it from Start again brings this window forward.
    if (bus.isConnected()) {
        bus.registerObject(path, new Remote(&engine), QDBusConnection::ExportScriptableSlots);
        bus.registerService(service);
    }
    // With LibreOffice not yet running, it starts once behind the start
    // screen, so whatever is picked there opens quickly.
    if (!Office::running()) {
        QTimer::singleShot(300, &app, &Office::warmUp);
    }
    return app.exec();
}

#include "main.moc"
