#include "library.h"
#include "monthname.h"
#include "imagefile.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QLocale>
#include <QMutex>
#include <QPointer>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

namespace
{
Library *s_instance = nullptr;
constexpr quint32 indexVersion = 1;

QString indexPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/vergos-pictures/library");
}

QString settingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/vergos-pictures.conf");
}

// Names of favourites on drives that have nowhere to keep the mark, such as
// a memory stick.
QMutex s_marksLock;
QSet<QString> &marks()
{
    static QSet<QString> set = [] {
        const QStringList saved = QSettings(settingsPath(), QSettings::IniFormat).value(QStringLiteral("favourites")).toStringList();
        return QSet<QString>(saved.begin(), saved.end());
    }();
    return set;
}

bool newestFirst(const Photo &a, const Photo &b)
{
    return a.taken != b.taken ? a.taken > b.taken : a.path < b.path;
}

QString cleanFolder(const QString &path)
{
    const QString real = QFileInfo(path).canonicalFilePath();
    return real.isEmpty() ? QDir::cleanPath(path) : real;
}

bool within(const QString &path, const QString &folder)
{
    return path.startsWith(folder) && (path.size() == folder.size() || path.at(folder.size()) == QLatin1Char('/'));
}

bool same(const QFileInfo &info, const Photo &photo)
{
    return info.lastModified().toMSecsSinceEpoch() == photo.stamp && info.size() == photo.bytes;
}
}

Library::Library(QObject *parent)
    : QObject(parent)
{
    s_instance = this;
    m_pool.setMaxThreadCount(1);
    m_pool.setThreadPriority(QThread::LowPriority);
    m_settle.setSingleShot(true);
    // A camera app or a download writes many files in a burst.
    m_settle.setInterval(800);
    connect(&m_settle, &QTimer::timeout, this, &Library::rescan);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));

    m_roots.append(cleanFolder(picturesFolder()));
    const QStringList more = QSettings(settingsPath(), QSettings::IniFormat).value(QStringLiteral("folders")).toStringList();
    for (const QString &folder : more) {
        if (!folder.isEmpty() && !m_roots.contains(folder)) {
            m_roots.append(folder);
        }
    }
    load();
}

Library::~Library()
{
    m_stop = true;
    m_pool.waitForDone();
    s_instance = nullptr;
}

Library *Library::instance()
{
    if (!s_instance) {
        new Library(QCoreApplication::instance());
    }
    return s_instance;
}

Library *Library::create(QQmlEngine *, QJSEngine *)
{
    Library *library = instance();
    QQmlEngine::setObjectOwnership(library, QQmlEngine::CppOwnership);
    return library;
}

QString Library::picturesFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
}

void Library::addFolder(const QUrl &folder)
{
    const QString path = cleanFolder(folder.toLocalFile());
    if (!folder.isLocalFile() || !QFileInfo(path).isDir()) {
        return;
    }
    for (const QString &root : std::as_const(m_roots)) {
        if (within(path, root)) {
            return;
        }
    }
    // A folder that holds one already here takes its place.
    m_roots.removeIf([&](const QString &root) { return root != m_roots.first() && within(root, path); });
    m_roots.append(path);
    saveRoots();
    Q_EMIT rootsChanged();
    rescan();
}

void Library::removeFolder(const QString &folder)
{
    const qsizetype at = m_roots.indexOf(folder);
    if (at < 1) {
        return;
    }
    m_roots.removeAt(at);
    saveRoots();
    Q_EMIT rootsChanged();
    rescan();
}

void Library::saveRoots() const
{
    QSettings(settingsPath(), QSettings::IniFormat).setValue(QStringLiteral("folders"), m_roots.mid(1));
}

bool Library::favourite(const QString &path)
{
    if (ImageFile::isFavourite(path)) {
        return true;
    }
    QMutexLocker lock(&s_marksLock);
    return marks().contains(path);
}

bool Library::setFavourite(const QString &path, bool on)
{
    const bool kept = ImageFile::setFavourite(path, on);
    QMutexLocker lock(&s_marksLock);
    const bool listed = marks().contains(path);
    if ((on && !kept) != listed) {
        if (listed) {
            marks().remove(path);
        } else {
            marks().insert(path);
        }
        QSettings(settingsPath(), QSettings::IniFormat).setValue(QStringLiteral("favourites"), QStringList(marks().begin(), marks().end()));
    }
    return true;
}

Photo Library::describe(const QString &path)
{
    Photo photo;
    const QFileInfo info(path);
    if (!info.isFile()) {
        return photo;
    }
    photo.path = path;
    photo.stamp = info.lastModified().toMSecsSinceEpoch();
    photo.bytes = info.size();
    const ImageFile::Details details = ImageFile::details(path, true);
    photo.width = details.size.width();
    photo.height = details.size.height();
    photo.taken = details.taken.isValid() ? details.taken.toMSecsSinceEpoch() : photo.stamp;
    photo.favourite = favourite(path);
    photo.imported = ImageFile::importedAs(path);
    return photo;
}

QList<Photo> Library::folder(const QString &path, const QString &also)
{
    QCollator order;
    order.setNumericMode(true);
    order.setCaseSensitivity(Qt::CaseInsensitive);
    QStringList names = QDir(path).entryList(QDir::Files | QDir::Readable, QDir::NoSort);
    const QString kept = also.isEmpty() ? QString() : QFileInfo(also).fileName();
    names.removeIf([&](const QString &name) { return name != kept && !ImageFile::isPicture(name); });
    std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) { return order.compare(a, b) < 0; });
    // Only names and dates here: sizes are not needed to step through them,
    // and a folder of thousands has to open at once.
    QList<Photo> photos;
    photos.reserve(names.size());
    for (const QString &name : std::as_const(names)) {
        Photo photo;
        photo.path = QDir(path).filePath(name);
        const QFileInfo info(photo.path);
        photo.stamp = info.lastModified().toMSecsSinceEpoch();
        photo.taken = photo.stamp;
        photo.bytes = info.size();
        photo.favourite = favourite(photo.path);
        photos.append(photo);
    }
    return photos;
}

Library::Scan Library::scan(const QStringList &roots, const QList<Photo> &known, const std::atomic_bool &stop)
{
    QHash<QString, int> places;
    places.reserve(known.size());
    for (int i = 0; i < known.size(); ++i) {
        places.insert(known.at(i).path, i);
    }
    Scan result;
    for (const QString &root : roots) {
        result.folders.append(root);
        // Links are not followed, so one that points back up can't go round.
        QDirIterator it(root, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            if (stop) {
                return {};
            }
            const QFileInfo info = it.nextFileInfo();
            const QString path = info.filePath();
            if (info.isDir()) {
                if (!info.isSymLink()) {
                    result.folders.append(path);
                }
                continue;
            }
            if (!ImageFile::isPicture(info.fileName())) {
                continue;
            }
            const int at = places.value(path, -1);
            if (at >= 0 && same(info, known.at(at))) {
                Photo photo = known.at(at);
                photo.favourite = favourite(path);
                result.photos.append(photo);
            } else {
                const Photo photo = describe(path);
                if (photo.valid()) {
                    result.photos.append(photo);
                }
            }
        }
    }
    std::sort(result.photos.begin(), result.photos.end(), newestFirst);
    return result;
}

void Library::rescan()
{
    if (m_scanning) {
        m_again = true;
        return;
    }
    m_scanning = true;
    Q_EMIT scanningChanged();
    m_pool.start([this, roots = m_roots, known = m_photos] {
        const Scan found = scan(roots, known, m_stop);
        if (!m_stop) {
            QMetaObject::invokeMethod(this, [this, found] { finish(found); }, Qt::QueuedConnection);
        }
    });
}

void Library::finish(const Scan &scan)
{
    m_scanning = false;
    if (m_again) {
        // Something changed while it looked, perhaps made by us: the list
        // from before that would undo it on screen.
        m_again = false;
        rescan();
        return;
    }
    const QStringList watched = m_watcher.directories();
    const QSet<QString> now(scan.folders.begin(), scan.folders.end());
    const QSet<QString> before(watched.begin(), watched.end());
    const QSet<QString> gone = before - now;
    const QSet<QString> fresh = now - before;
    if (!gone.isEmpty()) {
        m_watcher.removePaths(QStringList(gone.begin(), gone.end()));
    }
    if (!fresh.isEmpty()) {
        m_watcher.addPaths(QStringList(fresh.begin(), fresh.end()));
    }
    m_scanned = true;
    if (scan.photos != m_photos) {
        setPhotos(scan.photos);
        save();
    }
    Q_EMIT scanningChanged();
}

void Library::refresh(const QStringList &paths)
{
    QList<Photo> photos = m_photos;
    const QSet<QString> wanted(paths.begin(), paths.end());
    photos.removeIf([&](const Photo &photo) { return wanted.contains(photo.path); });
    for (const QString &path : paths) {
        const bool ours = std::any_of(m_roots.cbegin(), m_roots.cend(), [&](const QString &root) { return within(path, root); });
        if (!ours) {
            continue;
        }
        const Photo photo = describe(path);
        if (photo.valid()) {
            photos.append(photo);
        }
    }
    std::sort(photos.begin(), photos.end(), newestFirst);
    if (m_scanning) {
        m_again = true;
    }
    if (photos != m_photos) {
        setPhotos(photos);
        save();
    }
    Q_EMIT refreshed(paths);
}

void Library::setPhotos(const QList<Photo> &photos)
{
    m_photos = photos;
    struct Folder {
        int count = 0;
        QString cover;
    };
    QMap<QString, Folder> found;
    for (const Photo &photo : photos) {
        Folder &folder = found[photo.path.left(photo.path.lastIndexOf(QLatin1Char('/')))];
        if (folder.count++ == 0) {
            folder.cover = photo.thumb();
        }
    }
    m_folders.clear();
    for (auto it = found.cbegin(); it != found.cend(); ++it) {
        QString place;
        for (const QString &root : std::as_const(m_roots)) {
            if (within(it.key(), root)) {
                place = it.key().mid(root.size() + 1);
                if (place.contains(QLatin1Char('/'))) {
                    place = place.left(place.lastIndexOf(QLatin1Char('/'))).replace(QLatin1Char('/'), QStringLiteral(" › "));
                } else {
                    place.clear();
                }
                break;
            }
        }
        m_folders.append(QVariantMap{
            {QStringLiteral("path"), it.key()},
            {QStringLiteral("name"), QFileInfo(it.key()).fileName()},
            {QStringLiteral("place"), place},
            {QStringLiteral("count"), it->count},
            {QStringLiteral("cover"), it->cover},
            {QStringLiteral("own"), m_roots.indexOf(it.key()) > 0},
        });
    }
    Q_EMIT changed();
}

void Library::load()
{
    QFile file(indexPath());
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_6_8);
    quint32 version = 0;
    quint32 count = 0;
    in >> version >> count;
    if (version != indexVersion || count > 5'000'000) {
        return;
    }
    QList<Photo> photos;
    for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
        Photo p;
        in >> p.path >> p.taken >> p.stamp >> p.bytes >> p.width >> p.height >> p.favourite >> p.imported;
        // A folder taken out since is not shown for a moment first.
        if (std::any_of(m_roots.cbegin(), m_roots.cend(), [&](const QString &root) { return within(p.path, root); })) {
            photos.append(p);
        }
    }
    if (in.status() == QDataStream::Ok) {
        setPhotos(photos);
    }
}

void Library::save() const
{
    QDir().mkpath(QFileInfo(indexPath()).absolutePath());
    QSaveFile file(indexPath());
    if (!file.open(QIODevice::WriteOnly)) {
        return;
    }
    QDataStream out(&file);
    out.setVersion(QDataStream::Qt_6_8);
    out << indexVersion << quint32(m_photos.size());
    for (const Photo &p : m_photos) {
        out << p.path << p.taken << p.stamp << p.bytes << p.width << p.height << p.favourite << p.imported;
    }
    file.commit();
}

LibraryView::LibraryView(QObject *parent)
    : PhotoSource(parent)
{
    connect(Library::instance(), &Library::changed, this, &LibraryView::fill);
    connect(Library::instance(), &Library::scanningChanged, this, &PhotoSource::busyChanged);
    connect(Library::instance(), &Library::refreshed, this, [this] {
        if (m_kind == QLatin1String("files")) {
            readFolder();
        }
    });
    m_settle.setSingleShot(true);
    m_settle.setInterval(400);
    connect(&m_settle, &QTimer::timeout, this, &LibraryView::readFolder);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
}

bool LibraryView::busy() const
{
    return m_kind == QLatin1String("files") ? m_reading > 0 : Library::instance()->scanning();
}

void LibraryView::setKind(const QString &kind)
{
    if (kind == m_kind) {
        return;
    }
    m_kind = kind;
    clearSelection();
    Q_EMIT viewChanged();
    fill();
}

void LibraryView::setFolder(const QString &folder)
{
    if (folder == m_folder) {
        return;
    }
    m_folder = folder;
    clearSelection();
    Q_EMIT viewChanged();
    fill();
}

void LibraryView::setWords(const QString &words)
{
    if (words != m_words) {
        m_words = words;
        clearSelection();
        Q_EMIT viewChanged();
        fill();
    }
}

void LibraryView::fill()
{
    const QList<Photo> &all = Library::instance()->photos();
    if (m_kind == QLatin1String("files")) {
        const QStringList watched = m_watcher.directories();
        if (watched != QStringList{m_folder}) {
            if (!watched.isEmpty()) {
                m_watcher.removePaths(watched);
            }
            if (!m_folder.isEmpty()) {
                m_watcher.addPath(m_folder);
            }
            readFolder();
        }
        return;
    }
    const QStringList words = m_words.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (m_kind == QLatin1String("all") && words.isEmpty()) {
        setPhotos(all);
        return;
    }
    QList<Photo> some;
    if (m_kind == QLatin1String("all")) {
        some = all;
    } else if (m_kind == QLatin1String("favourites")) {
        std::copy_if(all.cbegin(), all.cend(), std::back_inserter(some), [](const Photo &p) { return p.favourite; });
    } else if (m_kind == QLatin1String("folder")) {
        const qsizetype length = m_folder.size();
        std::copy_if(all.cbegin(), all.cend(), std::back_inserter(some), [&](const Photo &p) {
            return p.path.size() > length && p.path.at(length) == QLatin1Char('/') && p.path.startsWith(m_folder) && p.path.indexOf(QLatin1Char('/'), length + 1) < 0;
        });
    }
    if (!words.isEmpty()) {
        const QLocale locale;
        const QStringList roots = Library::instance()->roots();
        some.removeIf([&](const Photo &p) {
            QString text = p.path;
            for (const QString &root : roots) {
                if (within(p.path, root)) {
                    text = p.path.mid(root.size());
                    break;
                }
            }
            text += QLatin1Char(' ') + monthName(QDateTime::fromMSecsSinceEpoch(p.taken).date(), locale);
            return !std::all_of(words.cbegin(), words.cend(), [&](const QString &word) { return text.contains(word, Qt::CaseInsensitive); });
        });
    }
    setPhotos(some);
}

void LibraryView::readFolder()
{
    const int turn = ++m_turn;
    ++m_reading;
    Q_EMIT busyChanged();
    // A folder on a network drive can take its time.
    QPointer<LibraryView> self(this);
    QThreadPool::globalInstance()->start([self, turn, folder = m_folder, also = m_also] {
        const QList<Photo> photos = Library::folder(folder, also);
        QMetaObject::invokeMethod(qApp, [self, turn, photos] {
            if (!self) {
                return;
            }
            --self->m_reading;
            if (turn == self->m_turn) {
                self->setPhotos(photos);
            }
            Q_EMIT self->busyChanged();
        }, Qt::QueuedConnection);
    });
}
