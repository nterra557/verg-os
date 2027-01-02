#include "app.h"
#include "devices.h"
#include "imagefile.h"
#include "library.h"
#include "printpictures.h"
#include "providers.h"

#include <KJob>
#include <KSystemClipboard>
#include <Purpose/AlternativesModel>
#include <Purpose/Configuration>
#include <Purpose/Job>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QMimeData>
#include <QMimeDatabase>
#include <QQmlComponent>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include <cmath>

namespace
{
PicturesApp *s_instance = nullptr;

QString settingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/vergos-pictures.conf");
}
}

PicturesApp::PicturesApp(QObject *parent)
    : QObject(parent)
{
    s_instance = this;
    m_rowHeight = std::clamp(QSettings(settingsPath(), QSettings::IniFormat).value(QStringLiteral("rowHeight"), 178).toReal(), 110.0, 300.0);
    // One after another, so two changes to the same file can't cross.
    m_pool.setMaxThreadCount(1);
    m_filler.setMaxThreadCount(1);
    m_filler.setThreadPriority(QThread::IdlePriority);
    connect(Library::instance(), &Library::changed, this, &PicturesApp::fillThumbnails);
    connect(Library::instance(), &Library::scanningChanged, this, &PicturesApp::fillThumbnails);
    connect(PluggedIn::instance(), &PluggedIn::changed, this, &PicturesApp::devicesChanged);
}

PicturesApp::~PicturesApp()
{
    m_stop = true;
    m_pool.waitForDone();
    m_filler.waitForDone();
    s_instance = nullptr;
}

PicturesApp *PicturesApp::instance()
{
    if (!s_instance) {
        new PicturesApp(QCoreApplication::instance());
    }
    return s_instance;
}

PicturesApp *PicturesApp::create(QQmlEngine *, QJSEngine *)
{
    PicturesApp *app = instance();
    QQmlEngine::setObjectOwnership(app, QQmlEngine::CppOwnership);
    return app;
}

void PicturesApp::setRowHeight(qreal height)
{
    height = std::clamp(height, 110.0, 300.0);
    if (height != m_rowHeight) {
        m_rowHeight = height;
        QSettings(settingsPath(), QSettings::IniFormat).setValue(QStringLiteral("rowHeight"), height);
        Q_EMIT rowHeightChanged();
    }
}

void PicturesApp::handle(const QStringList &arguments, const QString &workingDirectory)
{
    QStringList rest = arguments.mid(1);
    const qsizetype import = rest.indexOf(QStringLiteral("--import"));
    if (import >= 0) {
        const QString address = rest.value(import + 1);
        openWindow({{QStringLiteral("importing"), PluggedIn::instance()->idFor(address)}, {QStringLiteral("kind"), QStringLiteral("all")}});
        return;
    }
    QStringList pictures;
    QString folder;
    for (const QString &argument : std::as_const(rest)) {
        if (argument.startsWith(QLatin1Char('-'))) {
            continue;
        }
        const QUrl url = QUrl::fromUserInput(argument, workingDirectory, QUrl::AssumeLocalFile);
        if (!url.isLocalFile()) {
            continue;
        }
        const QFileInfo info(url.toLocalFile());
        if (info.isDir()) {
            folder = QDir::cleanPath(info.absoluteFilePath());
        } else {
            pictures.append(QDir::cleanPath(info.absoluteFilePath()));
        }
    }
    if (pictures.isEmpty() && folder.isEmpty()) {
        // A second start brings the library that is open already.
        for (const QPointer<QQuickWindow> &window : std::as_const(m_windows)) {
            if (window && !window->property("fromFiles").toBool()) {
                window->show();
                window->raise();
                window->requestActivate();
                return;
            }
        }
        openWindow({{QStringLiteral("kind"), QStringLiteral("all")}});
        return;
    }
    if (pictures.isEmpty()) {
        openWindow({{QStringLiteral("kind"), QStringLiteral("files")}, {QStringLiteral("folder"), folder}});
        return;
    }
    // Several at once open side by side up to a point; more than that is
    // one window on the first, with the arrows to reach the others.
    const qsizetype windows = pictures.size() > 6 ? 1 : pictures.size();
    for (qsizetype i = 0; i < windows; ++i) {
        openWindow({{QStringLiteral("kind"), QStringLiteral("files")},
                    {QStringLiteral("folder"), QFileInfo(pictures.at(i)).absolutePath()},
                    {QStringLiteral("picture"), pictures.at(i)},
                    {QStringLiteral("fromFiles"), true}});
    }
}

void PicturesApp::openWindow(const QVariantMap &start)
{
    if (!m_engine) {
        return;
    }
    QQmlComponent component(m_engine);
    component.loadFromModule("Vergos.Pictures", "Main");
    QObject *object = component.createWithInitialProperties(start);
    auto *window = qobject_cast<QQuickWindow *>(object);
    if (!window) {
        qWarning().noquote() << component.errorString();
        delete object;
        if (m_windows.isEmpty()) {
            QCoreApplication::exit(1);
        }
        return;
    }
    QQmlEngine::setObjectOwnership(window, QQmlEngine::CppOwnership);
    m_windows.append(window);
    connect(window, &QQuickWindow::visibleChanged, this, [this, window](bool visible) {
        if (!visible && m_windows.removeAll(window) > 0) {
            window->deleteLater();
        }
    });
    window->show();
}

void PicturesApp::closeWindows()
{
    const auto windows = std::exchange(m_windows, {});
    for (const QPointer<QQuickWindow> &window : windows) {
        delete window.data();
    }
}

void PicturesApp::fillThumbnails()
{
    const int turn = ++m_fillTurn;
    if (Library::instance()->scanning()) {
        return;
    }
    // Newest first, so what is at the top of the library is ready first.
    // The ones on screen are asked for by the window itself.
    m_filler.start([this, turn, photos = Library::instance()->photos()] {
        for (const Photo &photo : photos) {
            if (m_stop || turn != m_fillTurn) {
                return;
            }
            if (!ThumbProvider::hasThumbnail(photo.path, photo.stamp)) {
                ThumbProvider::thumbnail(photo.path, photo.stamp);
            }
        }
    });
}

Importer *PicturesApp::importer(const QString &device)
{
    if (device.isEmpty()) {
        return nullptr;
    }
    QPointer<Importer> &importer = m_importers[device];
    if (!importer) {
        importer = new Importer(this);
        QQmlEngine::setObjectOwnership(importer, QQmlEngine::CppOwnership);
        importer->setDevice(device);
    }
    return importer;
}

void PicturesApp::devicesChanged()
{
    const auto known = m_importers;
    for (auto it = known.cbegin(); it != known.cend(); ++it) {
        if (*it && PluggedIn::instance()->device(it.key()).isEmpty() && it.value()->stage() != QLatin1String("copying")) {
            m_importers.remove(it.key());
            // The page showing it goes first.
            QTimer::singleShot(1000, it->data(), &QObject::deleteLater);
        }
    }
    // Phones, cameras and cards say how many new pictures they have. A plain
    // stick or a backup drive is only looked through when it is opened.
    const QVariantList devices = PluggedIn::instance()->devices();
    for (const QVariant &entry : devices) {
        const QVariantMap device = entry.toMap();
        if (device.value(QStringLiteral("kind")) != QLatin1String("stick")) {
            importer(device.value(QStringLiteral("id")).toString());
        }
    }
}

void PicturesApp::askDetails(const QString &path)
{
    QThreadPool::globalInstance()->start([path] {
        const QFileInfo info(path);
        const ImageFile::Details d = ImageFile::details(path);
        const QLocale locale;
        QVariantMap map;
        map[QStringLiteral("name")] = info.fileName();
        const QDateTime when = d.taken.isValid() ? d.taken : info.lastModified();
        map[QStringLiteral("when")] = QCoreApplication::translate("PicturesApp", "%1, %2", "a date, then a time")
                                          .arg(locale.toString(when.date(), QLocale::LongFormat), locale.toString(when.time(), QLocale::ShortFormat));
        map[QStringLiteral("taken")] = d.taken.isValid();
        if (d.size.isValid()) {
            map[QStringLiteral("size")] = QCoreApplication::translate("PicturesApp", "%1 × %2", "width and height of a picture").arg(locale.toString(d.size.width()), locale.toString(d.size.height()));
            map[QStringLiteral("width")] = d.size.width();
            map[QStringLiteral("height")] = d.size.height();
        }
        QStringList facts;
        const double mega = d.size.width() * double(d.size.height()) / 1e6;
        if (mega >= 0.1) {
            facts.append(QCoreApplication::translate("PicturesApp", "%1 megapixels").arg(locale.toString(mega, 'f', mega < 100 ? 1 : 0)));
        }
        facts.append(locale.formattedDataSize(info.size(), 1, QLocale::DataSizeSIFormat));
        if (!d.kind.isEmpty()) {
            facts.append(d.kind);
        }
        map[QStringLiteral("facts")] = facts.join(QStringLiteral(", "));
        QStringList shot;
        if (d.aperture > 0) {
            shot.append(QStringLiteral("f/") + locale.toString(d.aperture, 'g', 3));
        }
        if (d.exposure > 0) {
            shot.append(d.exposure < 0.4 ? QCoreApplication::translate("PicturesApp", "1/%1 s", "shutter speed").arg(qRound(1 / d.exposure))
                                         : QCoreApplication::translate("PicturesApp", "%1 s", "shutter speed").arg(locale.toString(d.exposure, 'g', 3)));
        }
        if (d.iso > 0) {
            shot.append(QStringLiteral("ISO %1").arg(d.iso));
        }
        map[QStringLiteral("shot")] = shot.join(QStringLiteral(", "));
        QStringList camera;
        if (!d.camera.isEmpty()) {
            camera.append(d.camera);
        }
        if (d.focal > 0) {
            camera.append(QCoreApplication::translate("PicturesApp", "%1 mm", "focal length").arg(locale.toString(d.focal, 'g', 3)));
        }
        map[QStringLiteral("camera")] = camera.join(QStringLiteral(", "));
        const QString folder = info.absolutePath();
        const QString pictures = Library::picturesFolder();
        QStringList place;
        if (folder == pictures || folder.startsWith(pictures + QLatin1Char('/'))) {
            place = folder.mid(pictures.size()).split(QLatin1Char('/'), Qt::SkipEmptyParts);
            place.prepend(QCoreApplication::translate("PicturesApp", "Pictures"));
        } else {
            place = folder.startsWith(QDir::homePath() + QLatin1Char('/')) ? folder.mid(QDir::homePath().size() + 1).split(QLatin1Char('/')) : QStringList{folder};
        }
        map[QStringLiteral("folder")] = place.join(QStringLiteral(", "));
        map[QStringLiteral("location")] = d.location;
        map[QStringLiteral("animated")] = d.animated;
        QMetaObject::invokeMethod(qApp, [path, map] {
            if (s_instance) {
                Q_EMIT s_instance->detailsReady(path, map);
            }
        }, Qt::QueuedConnection);
    });
}

void PicturesApp::inBackground(std::function<QString()> work, const QStringList &paths)
{
    ++m_working;
    Q_EMIT workingChanged();
    m_pool.start([this, work = std::move(work), paths] {
        const QString problem = work();
        QMetaObject::invokeMethod(this, [this, problem, paths] {
            --m_working;
            Q_EMIT workingChanged();
            Library::instance()->refresh(paths);
            if (!problem.isEmpty()) {
                Q_EMIT note(problem, false);
            }
        }, Qt::QueuedConnection);
    });
}

void PicturesApp::rotate(const QStringList &paths)
{
    inBackground([paths] {
        QString first;
        for (const QString &path : paths) {
            QString error;
            if (!ImageFile::turn(path, 1, &error) && first.isEmpty()) {
                first = error;
            }
        }
        return first;
    }, paths);
}

void PicturesApp::setFavourite(const QStringList &paths, bool on)
{
    for (const QString &path : paths) {
        Library::setFavourite(path, on);
    }
    Library::instance()->refresh(paths);
}

void PicturesApp::moveToBin(const QStringList &paths)
{
    QList<QPair<QString, QString>> binned;
    int failed = 0;
    for (const QString &path : paths) {
        QString kept;
        if (QFile::moveToTrash(path, &kept)) {
            binned.append({path, kept});
        } else {
            ++failed;
        }
    }
    if (!binned.isEmpty()) {
        m_binned = binned;
    }
    Library::instance()->refresh(paths);
    if (failed > 0) {
        Q_EMIT note(failed == 1 ? tr("1 picture couldn't be moved to the Recycle Bin.") : tr("%n pictures couldn't be moved to the Recycle Bin.", nullptr, failed), !binned.isEmpty());
    } else {
        Q_EMIT note(binned.size() == 1 ? tr("Moved to the Recycle Bin") : tr("%n pictures moved to the Recycle Bin", nullptr, int(binned.size())), true);
    }
}

void PicturesApp::undoBin()
{
    QStringList back;
    const auto binned = std::exchange(m_binned, {});
    for (const auto &[path, kept] : binned) {
        // Never over a file that has taken the name since.
        if (kept.isEmpty() || QFileInfo::exists(path) || !QFile::rename(kept, path)) {
            continue;
        }
        const QFileInfo info(kept);
        QFile::remove(info.dir().absoluteFilePath(QStringLiteral("../info/%1.trashinfo").arg(info.fileName())));
        back.append(path);
    }
    Library::instance()->refresh(back);
    if (back.size() != binned.size()) {
        Q_EMIT note(tr("Some pictures couldn't be put back. They are in the Recycle Bin."), false);
    }
}

void PicturesApp::removeLocation(const QString &path)
{
    inBackground([path] {
        QString error;
        return ImageFile::removeLocation(path, &error) ? QString() : error;
    }, {path});
}

void PicturesApp::copyTo(const QStringList &paths, const QUrl &folder)
{
    if (!folder.isLocalFile()) {
        return;
    }
    const QDir target(folder.toLocalFile());
    ++m_working;
    Q_EMIT workingChanged();
    m_pool.start([this, paths, target] {
        QStringList made;
        for (const QString &path : paths) {
            const QFileInfo info(path);
            QString name = info.fileName();
            for (int i = 2; target.exists(name); ++i) {
                name = QStringLiteral("%1 (%2).%3").arg(info.completeBaseName()).arg(i).arg(info.suffix());
            }
            if (QFile::copy(path, target.filePath(name))) {
                made.append(target.filePath(name));
            }
        }
        QMetaObject::invokeMethod(this, [this, made, asked = paths.size(), target] {
            --m_working;
            Q_EMIT workingChanged();
            Library::instance()->refresh(made);
            Q_EMIT note(made.size() < asked ? tr("Some pictures couldn't be copied there.") : tr("Copied to %1").arg(target.dirName()), false);
        }, Qt::QueuedConnection);
    });
}

void PicturesApp::copyToClipboard(const QStringList &paths)
{
    if (paths.isEmpty()) {
        return;
    }
    auto *mime = new QMimeData;
    QList<QUrl> urls;
    for (const QString &path : paths) {
        urls.append(QUrl::fromLocalFile(path));
    }
    mime->setUrls(urls);
    if (paths.size() == 1) {
        // Pastes as a picture in a document and as a file in a folder.
        mime->setImageData(ImageFile::read(paths.first()));
    }
    KSystemClipboard::instance()->setMimeData(mime, QClipboard::Clipboard);
    Q_EMIT note(tr("Copied"), false);
}

void PicturesApp::showInFiles(const QString &path)
{
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("/org/freedesktop/FileManager1"),
                                                          QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("ShowItems"));
    message << QStringList{QUrl::fromLocalFile(path).toString()} << QString();
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 4000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [path](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        if (call->isError()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
        }
    });
}

bool PicturesApp::canEdit(const QString &path) const
{
    return ImageFile::isPicture(QFileInfo(path).fileName());
}

void PicturesApp::resize(const QString &path, int width, int height)
{
    if (width < 1 || height < 1) {
        return;
    }
    ++m_working;
    Q_EMIT workingChanged();
    m_pool.start([this, path, width, height] {
        const QFileInfo info(path);
        QString error;
        QImage image = ImageFile::read(path, {}, &error);
        QString target;
        if (!image.isNull()) {
            image = image.scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            const QString suffix = ImageFile::copySuffix(path);
            for (int i = 1;; ++i) {
                const QString name = QStringLiteral("%1 (%2 x %3)%4.%5").arg(info.completeBaseName()).arg(width).arg(height).arg(i == 1 ? QString() : QStringLiteral(" %1").arg(i), suffix);
                target = info.dir().filePath(name);
                if (!QFileInfo::exists(target)) {
                    break;
                }
            }
            const QByteArray contents = ImageFile::encode(image, target, path, &error);
            if (contents.isEmpty() || !ImageFile::create(target, contents, &error)) {
                target.clear();
            }
        }
        QMetaObject::invokeMethod(this, [this, target, error] {
            --m_working;
            Q_EMIT workingChanged();
            if (!target.isEmpty()) {
                Library::instance()->refresh({target});
            }
            Q_EMIT note(target.isEmpty() ? error : tr("Saved as %1").arg(QFileInfo(target).fileName()), false);
        }, Qt::QueuedConnection);
    });
}

void PicturesApp::print(const QStringList &paths, QQuickWindow *window)
{
    PrintPictures::run(paths, window);
}

QVariantList PicturesApp::shareTargets(const QStringList &paths)
{
    QVariantList list;
    if (paths.isEmpty()) {
        return list;
    }
    if (!m_share) {
        m_share = new Purpose::AlternativesModel(this);
        m_share->setPluginType(QStringLiteral("Export"));
    }
    QJsonArray urls;
    QMimeDatabase kinds;
    QString mime;
    for (const QString &path : paths) {
        urls.append(QUrl::fromLocalFile(path).toString());
        const QString one = kinds.mimeTypeForFile(path).name();
        mime = mime.isEmpty() || mime == one ? one : QStringLiteral("image/*");
    }
    m_share->setInputData(QJsonObject{{QStringLiteral("urls"), urls}, {QStringLiteral("mimeType"), mime}});
    for (int row = 0; row < m_share->rowCount(); ++row) {
        const QModelIndex index = m_share->index(row);
        if (index.data(Purpose::AlternativesModel::PluginIdRole).toString() == QLatin1String("clipboardplugin")) {
            continue;
        }
        const std::unique_ptr<Purpose::Configuration> config(m_share->configureJob(row));
        if (!config || !config->isReady()) {
            continue;
        }
        list.append(QVariantMap{{QStringLiteral("row"), row}, {QStringLiteral("name"), index.data(Qt::DisplayRole).toString()}});
    }
    return list;
}

void PicturesApp::share(int target)
{
    Purpose::Configuration *config = m_share ? m_share->configureJob(target) : nullptr;
    if (!config || !config->isReady()) {
        delete config;
        Q_EMIT note(tr("That way of sharing isn't available any more. Pick another."), false);
        return;
    }
    Purpose::Job *job = config->createJob();
    config->setParent(job);
    connect(job, &KJob::result, this, [this, job] {
        if (job->error()) {
            if (job->error() != KJob::KilledJobError) {
                Q_EMIT note(job->errorString().isEmpty() ? tr("Sharing didn't finish.") : job->errorString(), false);
            }
            return;
        }
        const QString link = job->output().value(QStringLiteral("url")).toString();
        if (!link.isEmpty()) {
            auto *mime = new QMimeData;
            mime->setText(link);
            KSystemClipboard::instance()->setMimeData(mime, QClipboard::Clipboard);
            Q_EMIT note(tr("Link copied. Paste it wherever you want to share it."), false);
        }
    });
    job->start();
}
