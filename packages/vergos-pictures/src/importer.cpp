#include "importer.h"
#include "monthname.h"
#include "devices.h"
#include "imagefile.h"
#include "library.h"

#include <KIO/DeleteJob>
#include <KIO/FileCopyJob>
#include <KIO/ListJob>
#include <KIO/StatJob>
#include <KIO/TransferJob>
#include <KIO/UDSEntry>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThreadPool>

#include <deque>
#include <fcntl.h>
#include <memory>
#include <unistd.h>

namespace
{
const QSet<QString> &filmSuffixes()
{
    static const QSet<QString> list{QStringLiteral("mp4"), QStringLiteral("mov"), QStringLiteral("m4v"),  QStringLiteral("3gp"), QStringLiteral("avi"),
                                    QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("mts"), QStringLiteral("m2ts"), QStringLiteral("mpg")};
    return list;
}

bool isFilm(const QString &name)
{
    return !name.startsWith(QLatin1Char('.')) && filmSuffixes().contains(name.section(QLatin1Char('.'), -1).toLower());
}

QString keyOf(const QString &name, qint64 bytes)
{
    return name.toLower() + QLatin1Char('|') + QString::number(bytes);
}

// Reads the copy from the drive itself, not from what memory still holds of
// writing it.
QByteArray hashOnDrive(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    fsync(file.handle());
    posix_fadvise(file.handle(), 0, 0, POSIX_FADV_DONTNEED);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return hash.addData(&file) ? hash.result() : QByteArray();
}

// Cameras start numbering again after 9999, so a name can be taken by another
// picture already.
QString freeName(const QString &folder, const QString &name)
{
    const QDir dir(folder);
    if (!dir.exists(name)) {
        return dir.filePath(name);
    }
    const QFileInfo info(name);
    for (int i = 2;; ++i) {
        const QString next = QStringLiteral("%1 (%2).%3").arg(info.completeBaseName()).arg(i).arg(info.suffix());
        if (!dir.exists(next)) {
            return dir.filePath(next);
        }
    }
}

struct Fetch {
    QString address;
    std::function<void(const QImage &)> done;
};
std::deque<Fetch> s_fetches;
bool s_fetching = false;
QHash<QString, QImage> s_small;

void nextFetch()
{
    if (s_fetching || s_fetches.empty()) {
        return;
    }
    static QTemporaryDir room(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/tile-XXXXXX"));
    s_fetching = true;
    // The newest is what is on screen now.
    const Fetch fetch = s_fetches.back();
    s_fetches.pop_back();
    const QUrl url(fetch.address);
    const QString file = room.filePath(QStringLiteral("tile.") + url.fileName().section(QLatin1Char('.'), -1));
    KJob *job = KIO::file_copy(url, QUrl::fromLocalFile(file), 0600, KIO::Overwrite | KIO::HideProgressInfo);
    job->setUiDelegate(nullptr);
    QObject::connect(job, &KJob::result, qApp, [fetch, file](KJob *finished) {
        if (finished->error()) {
            s_fetching = false;
            fetch.done({});
            nextFetch();
            return;
        }
        QThreadPool::globalInstance()->start([fetch, file] {
            const QImage image = ImageFile::read(file, QSize(512, 512));
            QFile::remove(file);
            QMetaObject::invokeMethod(qApp, [fetch, image] {
                s_fetching = false;
                if (!image.isNull()) {
                    s_small.insert(fetch.address, image);
                }
                fetch.done(image);
                nextFetch();
            }, Qt::QueuedConnection);
        });
    });
}
}

void Importer::fetchThumbnail(const QString &address, std::function<void(const QImage &)> done)
{
    const auto kept = s_small.constFind(address);
    if (kept != s_small.cend()) {
        done(*kept);
        return;
    }
    if (isFilm(QUrl(address).fileName())) {
        done({});
        return;
    }
    s_fetches.push_back({address, std::move(done)});
    nextFetch();
}

Importer::Importer(QObject *parent)
    : PhotoSource(parent)
    , m_stage(QStringLiteral("looking"))
{
    connect(PluggedIn::instance(), &PluggedIn::located, this, [this](const QString &id, const QString &address, const QString &error) {
        if (id != m_device || m_stage != QLatin1String("looking")) {
            return;
        }
        if (!error.isEmpty()) {
            setStage(QStringLiteral("failed"), error);
        } else {
            located(address);
        }
    });
}

Importer::~Importer()
{
    if (m_job) {
        m_job->kill();
    }
}

void Importer::setDevice(const QString &device)
{
    if (device == m_device) {
        return;
    }
    m_device = device;
    m_name = PluggedIn::instance()->device(device).value(QStringLiteral("name")).toString();
    if (m_name.isEmpty()) {
        m_name = tr("Phone or camera");
    }
    Q_EMIT deviceChanged();
    look();
}

void Importer::setStage(const QString &stage, const QString &problem)
{
    m_stage = stage;
    m_problem = problem;
    Q_EMIT stageChanged();
    Q_EMIT busyChanged();
}

QString Importer::folder() const
{
    if (!m_folder.isEmpty()) {
        return m_folder;
    }
    // A folder for each month of import, as the design has it.
    return Library::picturesFolder() + QLatin1Char('/') + monthName(QDate::currentDate());
}

QString Importer::folderText() const
{
    const QString path = folder();
    const QString home = QDir::homePath() + QLatin1Char('/');
    QStringList parts = (path.startsWith(home) ? path.mid(home.size()) : path).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (path.startsWith(Library::picturesFolder() + QLatin1Char('/'))) {
        parts = path.mid(Library::picturesFolder().size() + 1).split(QLatin1Char('/'), Qt::SkipEmptyParts);
        parts.prepend(tr("Pictures"));
    }
    // The last two places say enough: "Pictures, October 2026".
    return parts.isEmpty() ? path : parts.mid(std::max<qsizetype>(0, parts.size() - 2)).join(QStringLiteral(", "));
}

void Importer::chooseFolder(const QUrl &folder)
{
    if (folder.isLocalFile()) {
        m_folder = folder.toLocalFile();
        Q_EMIT folderChanged();
    }
}

void Importer::look()
{
    if (m_stage == QLatin1String("copying")) {
        return;
    }
    ++m_turn;
    if (m_job) {
        m_job->kill();
    }
    m_listed.clear();
    m_listing = 0;
    m_known = 0;
    m_films = false;
    setPhotos({});
    setStage(QStringLiteral("looking"));
    PluggedIn::instance()->locate(m_device);
}

void Importer::located(const QString &address)
{
    m_address = address;
    const int turn = m_turn;
    if (!address.startsWith(QLatin1Char('/'))) {
        m_canDelete = true;
        listRemote({QUrl(address)});
        return;
    }
    m_canDelete = QFileInfo(address).isWritable();
    QPointer<Importer> self(this);
    QThreadPool::globalInstance()->start([self, turn, address] {
        // Cameras keep everything under DCIM; a plain stick is looked
        // through whole.
        const QString photos = QDir(address).filePath(QStringLiteral("DCIM"));
        QDirIterator it(QFileInfo(photos).isDir() ? photos : address, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        QList<Found> found;
        while (it.hasNext()) {
            const QFileInfo info = it.nextFileInfo();
            if (ImageFile::isPicture(info.fileName()) || isFilm(info.fileName())) {
                found.append({QUrl::fromLocalFile(info.filePath()), info.size(), info.lastModified().toMSecsSinceEpoch()});
            }
        }
        QMetaObject::invokeMethod(qApp, [self, turn, found] {
            if (self && turn == self->m_turn) {
                self->sortOut(found);
            }
        }, Qt::QueuedConnection);
    });
}

void Importer::listRemote(const QList<QUrl> &roots)
{
    // A phone's storages come first, then only the folders pictures live in:
    // walking all of a phone takes minutes.
    static const QSet<QString> wanted{QStringLiteral("dcim"), QStringLiteral("pictures")};
    const int turn = m_turn;
    for (const QUrl &root : roots) {
        ++m_listing;
        const bool inside = std::any_of(wanted.cbegin(), wanted.cend(), [&](const QString &name) {
            return root.path().toLower().split(QLatin1Char('/'), Qt::SkipEmptyParts).contains(name);
        });
        KIO::ListJob *job = inside ? KIO::listRecursive(root, KIO::HideProgressInfo) : KIO::listDir(root, KIO::HideProgressInfo);
        job->setUiDelegate(nullptr);
        auto folders = std::make_shared<QList<QUrl>>();
        connect(job, &KIO::ListJob::entries, this, [this, turn, root, inside, folders](KIO::Job *, const KIO::UDSEntryList &list) {
            if (turn != m_turn) {
                return;
            }
            for (const KIO::UDSEntry &entry : list) {
                const QString name = entry.stringValue(KIO::UDSEntry::UDS_NAME);
                const QString leaf = name.section(QLatin1Char('/'), -1);
                if (leaf.startsWith(QLatin1Char('.')) || name.contains(QLatin1String("/."))) {
                    continue;
                }
                QUrl url(entry.stringValue(KIO::UDSEntry::UDS_URL));
                if (url.isEmpty() || inside) {
                    url = root;
                    url.setPath(root.path() + (root.path().endsWith(QLatin1Char('/')) ? QString() : QStringLiteral("/")) + name);
                }
                if (entry.isDir()) {
                    if (!inside) {
                        folders->append(url);
                    }
                } else if (ImageFile::isPicture(leaf) || isFilm(leaf)) {
                    m_listed.append({url, entry.numberValue(KIO::UDSEntry::UDS_SIZE, 0), entry.numberValue(KIO::UDSEntry::UDS_MODIFICATION_TIME, 0) * 1000});
                }
            }
        });
        connect(job, &KJob::result, this, [this, turn, root, inside, folders](KJob *finished) {
            if (turn != m_turn) {
                return;
            }
            --m_listing;
            if (finished->error() && m_listed.isEmpty() && m_listing == 0) {
                // A phone that is locked, or asks on its own screen first.
                setStage(QStringLiteral("failed"), tr("Unlock the phone, choose to share files if it asks, then try again."));
                return;
            }
            if (!inside) {
                QList<QUrl> next;
                for (const QUrl &folder : std::as_const(*folders)) {
                    if (wanted.contains(folder.fileName().toLower())) {
                        next.append(folder);
                    }
                }
                // Above the storages there is nothing by those names yet:
                // two levels hold the device and its storages.
                const qsizetype depth = root.path().split(QLatin1Char('/'), Qt::SkipEmptyParts).size() - QUrl(m_address).path().split(QLatin1Char('/'), Qt::SkipEmptyParts).size();
                if (next.isEmpty() && depth < 3) {
                    next = *folders;
                }
                if (!next.isEmpty()) {
                    listRemote(next);
                }
            }
            if (m_listing == 0) {
                sortOut(m_listed);
            }
        });
        m_job = job;
    }
}

void Importer::sortOut(const QList<Found> &found)
{
    // Until the library has been through its folders, everything would look
    // new.
    if (Library::instance()->scanning() || !Library::instance()->scanned()) {
        const int turn = m_turn;
        connect(Library::instance(), &Library::scanningChanged, this, [this, turn, found] {
            if (turn == m_turn) {
                sortOut(found);
            }
        }, Qt::SingleShotConnection);
        return;
    }
    QSet<QString> here;
    for (const Photo &photo : Library::instance()->photos()) {
        here.insert(keyOf(QFileInfo(photo.path).fileName(), photo.bytes));
        if (!photo.imported.isEmpty()) {
            here.insert(photo.imported);
        }
    }
    const int turn = m_turn;
    QPointer<Importer> self(this);
    const QStringList roots = Library::instance()->roots();
    QThreadPool::globalInstance()->start([self, turn, found, here, roots]() mutable {
        // Films aren't in the library's list, so the same folders are looked
        // through for them.
        if (std::any_of(found.cbegin(), found.cend(), [](const Found &f) { return isFilm(f.url.fileName()); })) {
            QStringList places = roots;
            places.append(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
            for (const QString &root : std::as_const(places)) {
                QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    const QFileInfo info = it.nextFileInfo();
                    if (isFilm(info.fileName())) {
                        here.insert(keyOf(info.fileName(), info.size()));
                        const QString as = ImageFile::importedAs(info.filePath());
                        if (!as.isEmpty()) {
                            here.insert(as);
                        }
                    }
                }
            }
        }
        QList<Photo> fresh;
        int known = 0;
        bool films = false;
        for (const Found &f : found) {
            const QString name = f.url.fileName();
            if (here.contains(keyOf(name, f.bytes))) {
                ++known;
                continue;
            }
            Photo photo;
            photo.path = f.url.isLocalFile() ? f.url.toLocalFile() : f.url.toString();
            photo.bytes = f.bytes;
            photo.stamp = f.changed;
            photo.taken = f.changed;
            photo.film = isFilm(name);
            films = films || photo.film;
            if (f.url.isLocalFile() && !photo.film) {
                const ImageFile::Details details = ImageFile::details(photo.path, true);
                photo.width = details.size.width();
                photo.height = details.size.height();
                if (details.taken.isValid()) {
                    photo.taken = details.taken.toMSecsSinceEpoch();
                }
            }
            fresh.append(photo);
        }
        std::sort(fresh.begin(), fresh.end(), [](const Photo &a, const Photo &b) { return a.taken != b.taken ? a.taken > b.taken : a.path < b.path; });
        QMetaObject::invokeMethod(qApp, [self, turn, fresh, known, films] {
            if (!self || turn != self->m_turn) {
                return;
            }
            self->m_known = known;
            self->m_films = films;
            self->setPhotos(fresh);
            self->selectAll();
            self->setStage(QStringLiteral("ready"));
        }, Qt::QueuedConnection);
    });
}

void Importer::start(bool deleteAfter)
{
    if (m_stage != QLatin1String("ready") || selectedCount() == 0) {
        return;
    }
    if (!QDir().mkpath(folder())) {
        Q_EMIT finished(0, selectedCount(), 0, tr("You can't add files to that folder."), {});
        return;
    }
    m_queue.clear();
    for (int i = 0; i < count(); ++i) {
        if (isSelected(i)) {
            m_queue.append(at(i));
        }
    }
    m_done = 0;
    m_failed = 0;
    m_left = 0;
    m_deleteAfter = deleteAfter && m_canDelete;
    m_stopping = false;
    m_paths.clear();
    m_gone.clear();
    m_firstProblem.clear();
    setStage(QStringLiteral("copying"));
    Q_EMIT progressed();
    next();
}

void Importer::stop()
{
    m_stopping = true;
    if (m_job && m_stage == QLatin1String("copying")) {
        m_job->kill(KJob::EmitResult);
    }
}

void Importer::next()
{
    if (m_queue.isEmpty() || m_stopping) {
        finish();
        return;
    }
    const Photo photo = m_queue.first();
    const QUrl from = photo.url();
    const QString target = freeName(folder(), from.fileName());

    struct Copy {
        QSaveFile file;
        QCryptographicHash hash{QCryptographicHash::Sha256};
        qint64 got = 0;
        bool full = false;
    };
    auto copy = std::make_shared<Copy>();
    copy->file.setFileName(target);
    if (!copy->file.open(QIODevice::WriteOnly)) {
        failedOne(tr("You can't add files to that folder."));
        return;
    }
    KIO::TransferJob *job = KIO::get(from, KIO::Reload, KIO::HideProgressInfo);
    job->setUiDelegate(nullptr);
    m_job = job;
    connect(job, &KIO::TransferJob::data, this, [copy](KIO::Job *transfer, const QByteArray &data) {
        if (data.isEmpty()) {
            return;
        }
        copy->hash.addData(data);
        copy->got += data.size();
        if (copy->file.write(data) != data.size()) {
            copy->full = true;
            transfer->kill(KJob::EmitResult);
        }
    });
    connect(job, &KJob::result, this, [this, copy, photo, target](KJob *finished) {
        if (copy->full) {
            copy->file.cancelWriting();
            m_stopping = true;
            failedOne(tr("There isn't enough room on the drive."));
            return;
        }
        if (finished->error()) {
            copy->file.cancelWriting();
            if (m_stopping) {
                finish();
                return;
            }
            const bool gone = PluggedIn::instance()->device(m_device).isEmpty();
            m_stopping = gone;
            failedOne(gone ? tr("%1 was unplugged.").arg(m_name) : finished->errorString());
            return;
        }
        if (photo.bytes > 0 && copy->got != photo.bytes) {
            copy->file.cancelWriting();
            failedOne(tr("Some pictures didn't arrive whole."));
            return;
        }
        if (photo.stamp > 0) {
            copy->file.setFileTime(QDateTime::fromMSecsSinceEpoch(photo.stamp), QFileDevice::FileModificationTime);
        }
        if (!copy->file.commit()) {
            failedOne(tr("There isn't enough room on the drive."));
            return;
        }
        const QByteArray sent = copy->hash.result();
        QPointer<Importer> self(this);
        QThreadPool::globalInstance()->start([self, photo, target, sent] {
            const bool same = hashOnDrive(target) == sent;
            if (same) {
                ImageFile::setImportedAs(target, keyOf(photo.name(), photo.bytes));
                if (photo.stamp > 0) {
                    QFile file(target);
                    if (file.open(QIODevice::ReadWrite)) {
                        file.setFileTime(QDateTime::fromMSecsSinceEpoch(photo.stamp), QFileDevice::FileModificationTime);
                    }
                }
            } else {
                // Ours, made a moment ago, and not the picture.
                QFile::remove(target);
            }
            QMetaObject::invokeMethod(qApp, [self, photo, target, same] {
                if (!self) {
                    return;
                }
                if (same) {
                    self->copied(photo, target);
                } else {
                    self->failedOne(tr("Some copies didn't match and were left out."));
                }
            }, Qt::QueuedConnection);
        });
    });
}

void Importer::copied(const Photo &photo, const QString &path)
{
    m_queue.removeFirst();
    ++m_done;
    m_paths.append(path);
    Q_EMIT progressed();
    if (!m_deleteAfter) {
        m_gone.append(photo.path);
        next();
        return;
    }
    KIO::Job *job = KIO::file_delete(photo.url(), KIO::HideProgressInfo);
    job->setUiDelegate(nullptr);
    connect(job, &KJob::result, this, [this, photo](KJob *finished) {
        if (finished->error()) {
            ++m_left;
        }
        m_gone.append(photo.path);
        next();
    });
}

void Importer::failedOne(const QString &problem)
{
    if (!m_queue.isEmpty()) {
        m_queue.removeFirst();
    }
    ++m_failed;
    if (m_firstProblem.isEmpty()) {
        m_firstProblem = problem;
    }
    Q_EMIT progressed();
    next();
}

void Importer::finish()
{
    const QSet<QString> gone(m_gone.begin(), m_gone.end());
    QList<Photo> left = photos();
    left.removeIf([&](const Photo &photo) { return gone.contains(photo.path); });
    m_queue.clear();
    if (!m_deleteAfter) {
        m_known += int(gone.size());
    }
    setPhotos(left);
    setStage(QStringLiteral("ready"));
    Library::instance()->refresh(m_paths);
    Q_EMIT finished(m_done, m_failed, m_left, m_firstProblem, m_paths);
}
