// vergos-pictures: Pictures, the VERGOS photo app. Shows the pictures on
// this PC by month, opens and edits them, and brings them over from phones,
// cameras and cards. Nothing goes online.
//
//   vergos-pictures                   the library
//   vergos-pictures FILE...           a picture, with the rest of its folder
//   vergos-pictures --import ADDRESS  what is on a device, as AutoPlay asks
//
// One instance: a second start hands its arguments to the running one,
// which opens a window of its own for each picture.

#include "app.h"
#include "devices.h"
#include "importer.h"
#include "library.h"
#include "providers.h"

#include <KDBusService>

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QIcon>
#include <QImageReader>
#include <QQmlEngine>
#include <QQmlIncubationController>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

namespace
{
// Builds what the windows load in the background a little at a time between
// turns of the event loop, whichever of them is open.
class Incubation : public QQmlIncubationController
{
public:
    Incubation()
    {
        m_timer.setInterval(16);
        QObject::connect(&m_timer, &QTimer::timeout, &m_timer, [this]() {
            incubateFor(12);
        });
    }

protected:
    // Runs only while something is being built, so an open app that is
    // doing nothing leaves the processor asleep.
    void incubatingObjectCountChanged(int count) override
    {
        if (count == 0) {
            m_timer.stop();
        } else if (!m_timer.isActive()) {
            m_timer.start();
        }
    }

private:
    QTimer m_timer;
};
}

int main(int argc, char *argv[])
{
    // A QApplication, not a QGuiApplication: only then does the KDE
    // platform theme hand dialogs to the VERGOS ones.
    QApplication app(argc, argv);
    // KDBusService takes the D-Bus name org.vergos.pictures from this
    // domain and name, the name in the desktop file.
    app.setOrganizationDomain(QStringLiteral("vergos.org"));
    app.setOrganizationName(QStringLiteral("vergos"));
    app.setApplicationName(QStringLiteral("pictures"));
    app.setApplicationDisplayName(QStringLiteral("Pictures"));
    app.setApplicationVersion(QStringLiteral(VERGOS_PICTURES_VERSION));
    app.setDesktopFileName(QStringLiteral("org.vergos.pictures"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("vergos-pictures")));
    // Qt stops at 256 MB, about 64 megapixels; cameras and phones go past it.
    QImageReader::setAllocationLimit(2048);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("VERGOS Pictures"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("import"), QStringLiteral("Show what is on a phone, camera or card."), QStringLiteral("address")});
    parser.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Pictures or a folder to open."), QStringLiteral("[files...]"));
    parser.process(app);

    KDBusService service(KDBusService::Unique);

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QQuickWindow::setDefaultAlphaBuffer(true);

    PluggedIn::instance();
    Library::instance();
    PicturesApp *pictures = PicturesApp::instance();
    ThumbProvider::setRemote(&Importer::fetchThumbnail);

    // Declared before the engine, which only borrows it.
    Incubation incubation;
    QQmlEngine engine;
    engine.setIncubationController(&incubation);
    engine.addImageProvider(QStringLiteral("thumb"), new ThumbProvider);
    engine.addImageProvider(QStringLiteral("picture"), new PictureProvider);
    pictures->setEngine(&engine);

    QObject::connect(&service, &KDBusService::activateRequested, pictures, [pictures](const QStringList &arguments, const QString &workingDirectory) {
        pictures->handle(arguments, workingDirectory);
    });
    // Once the event loop runs, which closing or quitting from here needs.
    QMetaObject::invokeMethod(&app, [&] {
        pictures->handle(app.arguments(), QDir::currentPath());
        // After the window is up: the list from last time is shown already.
        QTimer::singleShot(200, Library::instance(), &Library::rescan);
    }, Qt::QueuedConnection);
    const int code = app.exec();
    // The windows go while the engine is still whole.
    pictures->closeWindows();
    return code;
}
