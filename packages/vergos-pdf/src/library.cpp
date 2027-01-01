#include "library.h"

#include "bookfile.h"
#include "comic.h"
#include "history.h"
#include "makepdf.h"
#include "pagesource.h"

#include <poppler-qt6.h>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCoreApplication>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <cmath>

namespace
{
const QSize coverSize(420, 640);

QString store()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/shelf");
}

QString kindOf(const QString &path)
{
    if (BookFile::isBook(path)) {
        return QStringLiteral("book");
    }
    return ComicFile::isComic(path) ? QStringLiteral("comic") : QStringLiteral("document");
}

// Read once for each file as it is; written before it is read, so a file that
// brings Reader down is left alone the next time.
Library::About kept(const QString &key)
{
    Library::About out;
    QFile file(store() + QLatin1Char('/') + key + QStringLiteral(".json"));
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
        out.title = o.value(QStringLiteral("title")).toString();
        out.author = o.value(QStringLiteral("author")).toString();
        out.pages = o.value(QStringLiteral("pages")).toInt();
        out.cover = o.value(QStringLiteral("cover")).toBool();
        out.known = true;
    }
    return out;
}

void keep(const QString &key, const Library::About &about)
{
    QSaveFile file(store() + QLatin1Char('/') + key + QStringLiteral(".json"));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(QJsonObject{{QStringLiteral("title"), about.title},
                                             {QStringLiteral("author"), about.author},
                                             {QStringLiteral("pages"), about.pages},
                                             {QStringLiteral("cover"), about.cover}})
                       .toJson(QJsonDocument::Compact));
        file.commit();
    }
}

QImage firstPage(const QString &path, int *pages)
{
    if (const std::unique_ptr<PageSource> source = PageSource::open(path)) {
        *pages = source->pageCount();
        return source->render(0, source->pageSize(0).scaled(coverSize, Qt::KeepAspectRatio).toSize().expandedTo(QSize(1, 1)));
    }
    const std::unique_ptr<Poppler::Document> document = Poppler::Document::load(path);
    if (!document || document->isLocked()) {
        return {};
    }
    *pages = document->numPages();
    document->setRenderHint(Poppler::Document::Antialiasing);
    document->setRenderHint(Poppler::Document::TextAntialiasing);
    const std::unique_ptr<Poppler::Page> page = document->page(0);
    if (!page || page->pageSizeF().isEmpty()) {
        return {};
    }
    const QSizeF size = page->pageSizeF();
    const double dpi = 72 * std::min(coverSize.width() / size.width(), coverSize.height() / size.height());
    return page->renderToImage(dpi, dpi);
}
}

Library *Library::instance()
{
    static Library *library = new Library;
    return library;
}

Library *Library::create(QQmlEngine *, QJSEngine *)
{
    Library *library = instance();
    QJSEngine::setObjectOwnership(library, QJSEngine::CppOwnership);
    return library;
}

Library::Library(QObject *parent)
    : QAbstractListModel(parent)
{
    m_pool.setMaxThreadCount(2);
    m_pool.setThreadPriority(QThread::LowPriority);
    m_settle.setSingleShot(true);
    m_settle.setInterval(60);
    connect(&m_settle, &QTimer::timeout, this, &Library::fill);
    connect(History::instance(), &History::recentChanged, &m_settle, qOverload<>(&QTimer::start));
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
        m_pool.clear();
        m_pool.waitForDone();
    });
}

QString Library::keyOf(const QString &path)
{
    const QFileInfo info(path);
    const QString whole = QStringLiteral("%1\n%2\n%3").arg(path).arg(info.lastModified().toSecsSinceEpoch()).arg(info.size());
    return QString::fromLatin1(QCryptographicHash::hash(whole.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QString Library::coverFile(const QString &key)
{
    return store() + QLatin1Char('/') + key + QStringLiteral(".jpg");
}

void Library::refresh()
{
    fill();
    // The usual places, a few folders down. PDFs are left out: they are
    // mostly letters and receipts, and only the ones opened here belong.
    m_pool.start([this]() {
        QStringList found;
        QSet<QString> seen;
        QStringList places;
        for (const auto place : {QStandardPaths::DocumentsLocation, QStandardPaths::DownloadLocation, QStandardPaths::DesktopLocation}) {
            places << QStandardPaths::writableLocation(place);
        }
        places << QDir::homePath() + QStringLiteral("/Books") << QDir::homePath() + QStringLiteral("/Comics");
        for (const QString &place : std::as_const(places)) {
            // With no Desktop folder and the like, Qt answers with home.
            if (QDir(place) == QDir::home() || !QDir(place).exists()) {
                continue;
            }
            QStringList folders{place};
            for (int depth = 0; depth < 4 && !folders.isEmpty(); ++depth) {
                QStringList below;
                for (const QString &folder : std::as_const(folders)) {
                    const QFileInfoList inside = QDir(folder).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
                    for (const QFileInfo &one : inside) {
                        const QString path = one.absoluteFilePath();
                        if (one.isDir()) {
                            below << path;
                        } else if (!seen.contains(path) && (BookFile::isBook(path) || ComicFile::isComic(path)) && found.size() < 2000) {
                            seen.insert(path);
                            found << path;
                        }
                    }
                }
                folders = below;
            }
        }
        QMetaObject::invokeMethod(this, [this, found]() {
            if (found != m_found) {
                m_found = found;
                fill();
            }
        }, Qt::QueuedConnection);
    });
}

void Library::fill()
{
    QList<Row> rows;
    QSet<QString> seen;
    const auto add = [&](const QString &path, bool opened) {
        if (seen.contains(path) || !QFileInfo(path).isFile()) {
            return;
        }
        seen.insert(path);
        Row row;
        row.path = path;
        row.key = keyOf(path);
        row.kind = kindOf(path);
        row.opened = opened;
        row.about = kept(row.key);
        if (opened) {
            const QVariantMap about = History::instance()->about(path);
            row.fraction = about.value(QStringLiteral("fraction"), -1).toDouble();
            row.page = about.value(QStringLiteral("page")).toInt();
            row.chapter = about.value(QStringLiteral("chapter")).toString();
            const int pages = about.value(QStringLiteral("pages")).toInt();
            if (pages > 0) {
                row.about.pages = pages;
                if (row.kind == QLatin1String("document")) {
                    row.fraction = pages > 1 ? double(row.page) / (pages - 1) : 1;
                }
            }
        }
        rows << row;
    };
    const QStringList files = History::instance()->files();
    for (const QString &path : files) {
        add(path, true);
    }
    const QStringList hidden = History::instance()->hidden();
    for (const QString &path : std::as_const(m_found)) {
        if (!hidden.contains(path)) {
            add(path, false);
        }
    }
    m_all = rows;
    for (const Row &row : std::as_const(m_all)) {
        if (!row.about.known) {
            look(row.path, row.key);
        }
    }
    showRows();
    Q_EMIT carryOnChanged();
}

void Library::look(const QString &path, const QString &key)
{
    if (m_looking.contains(key)) {
        return;
    }
    m_looking.insert(key);
    m_pool.start([this, path, key]() {
        QDir().mkpath(store());
        About about;
        about.known = true;
        keep(key, about);
        QImage cover;
        const QString kind = kindOf(path);
        if (kind == QLatin1String("book")) {
            const BookFile::About book = BookFile::about(path);
            about.title = book.title;
            about.author = book.author;
            cover = book.cover;
        } else if (kind == QLatin1String("comic")) {
            const std::shared_ptr<ComicData> comic = ComicFile::read(path);
            about.pages = int(comic->pages.size());
            cover = ComicFile::page(*comic, 0, coverSize);
        } else if (MakePdf::insidePacked(path).isEmpty() && !MakePdf::wanted(path)) {
            cover = firstPage(path, &about.pages);
        }
        if (!cover.isNull()) {
            if (cover.width() > coverSize.width() || cover.height() > coverSize.height()) {
                cover = cover.scaled(coverSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            if (cover.hasAlphaChannel()) {
                QImage flat(cover.size(), QImage::Format_RGB32);
                flat.fill(Qt::white);
                QPainter(&flat).drawImage(0, 0, cover);
                cover = flat;
            }
            QSaveFile file(coverFile(key));
            about.cover = file.open(QIODevice::WriteOnly) && cover.save(&file, "JPG", 88) && file.commit();
        }
        keep(key, about);
        QMetaObject::invokeMethod(this, [this, key, about]() {
            m_looking.remove(key);
            for (int i = 0; i < m_all.size(); ++i) {
                if (m_all.at(i).key == key) {
                    const int pages = m_all.at(i).about.pages;
                    m_all[i].about = about;
                    if (pages > 0) {
                        m_all[i].about.pages = pages;
                    }
                    const qsizetype row = m_shown.indexOf(i);
                    if (row >= 0) {
                        Q_EMIT dataChanged(index(int(row)), index(int(row)));
                    }
                }
            }
            Q_EMIT carryOnChanged();
        }, Qt::QueuedConnection);
    });
}

void Library::showRows()
{
    QList<int> shown;
    for (int i = 0; i < m_all.size(); ++i) {
        const Row &row = m_all.at(i);
        if (m_shelf != QLatin1String("all") && m_shelf != row.kind + QLatin1Char('s')) {
            continue;
        }
        if (!m_search.isEmpty() && !row.about.title.contains(m_search, Qt::CaseInsensitive) && !row.about.author.contains(m_search, Qt::CaseInsensitive)
            && !QFileInfo(row.path).fileName().contains(m_search, Qt::CaseInsensitive)) {
            continue;
        }
        shown << i;
    }
    beginResetModel();
    m_shown = shown;
    endResetModel();
    Q_EMIT shownChanged();
}

int Library::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_shown.size());
}

QHash<int, QByteArray> Library::roleNames() const
{
    return {{PathRole, "path"}, {UrlRole, "url"},     {TitleRole, "title"}, {AuthorRole, "author"},
            {NoteRole, "note"}, {CoverRole, "cover"}, {KindRole, "kind"},   {OpenedRole, "opened"}};
}

QVariantMap Library::map(const Row &row) const
{
    // Files are known by their names; a book by its title, once it is read.
    const QString name = QFileInfo(row.path).fileName();
    const bool book = row.kind == QLatin1String("book");
    return {{QStringLiteral("path"), row.path},
            {QStringLiteral("url"), QUrl::fromLocalFile(row.path)},
            {QStringLiteral("title"), book && !row.about.title.isEmpty() ? row.about.title : name},
            {QStringLiteral("author"), row.about.author},
            {QStringLiteral("note"), note(row)},
            {QStringLiteral("cover"), row.about.cover ? QStringLiteral("image://cover/") + row.key : QString()},
            {QStringLiteral("kind"), row.kind},
            {QStringLiteral("opened"), row.opened},
            {QStringLiteral("fraction"), std::max(0.0, row.fraction)},
            {QStringLiteral("page"), row.page},
            {QStringLiteral("pages"), row.about.pages},
            {QStringLiteral("chapter"), row.chapter}};
}

QVariant Library::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_shown.size()) {
        return {};
    }
    return map(m_all.at(m_shown.at(index.row()))).value(QString::fromLatin1(roleNames().value(role)));
}

QString Library::note(const Row &row) const
{
    const int pages = row.about.pages;
    if (row.kind == QLatin1String("book")) {
        if (row.fraction >= 1) {
            return tr("Book, finished");
        }
        const int percent = int(std::floor(row.fraction * 100));
        return percent > 0 ? tr("Book, %1% read").arg(percent) : tr("Book");
    }
    if (row.kind == QLatin1String("comic")) {
        if (row.fraction >= 1) {
            return tr("Comic, finished");
        }
        if (row.fraction >= 0 && row.page > 0) {
            return tr("Comic, page %1 of %2").arg(row.page + 1).arg(pages);
        }
        return pages == 0 ? tr("Comic") : pages == 1 ? tr("Comic, 1 page") : tr("Comic, %n pages", nullptr, pages);
    }
    // The same in every language.
    QString kind = QFileInfo(row.path).suffix().toUpper();
    if (kind == QLatin1String("DJVU") || kind == QLatin1String("DJV")) {
        kind = QStringLiteral("DjVu");
    } else if (kind == QLatin1String("TIF")) {
        kind = QStringLiteral("TIFF");
    }
    return pages == 0 ? kind : pages == 1 ? tr("%1, 1 page").arg(kind) : tr("%1, %n pages", nullptr, pages).arg(kind);
}

QString Library::shelf() const
{
    return m_shelf;
}

void Library::setShelf(const QString &shelf)
{
    if (shelf != m_shelf) {
        m_shelf = shelf;
        showRows();
    }
}

QString Library::search() const
{
    return m_search;
}

void Library::setSearch(const QString &search)
{
    const QString tidy = search.trimmed();
    if (tidy != m_search) {
        m_search = tidy;
        showRows();
    }
}

int Library::count() const
{
    return int(m_shown.size());
}

bool Library::empty() const
{
    return m_all.isEmpty();
}

QVariantMap Library::carryOn() const
{
    for (const Row &row : m_all) {
        if (row.opened && row.fraction >= 0 && row.fraction < 1 && (row.kind != QLatin1String("document") || row.page > 0)) {
            return map(row);
        }
    }
    return {};
}

void Library::remove(const QString &path)
{
    // One found in a folder would be found again.
    if (m_found.contains(path)) {
        History::instance()->hide(path);
    }
    History::instance()->removeRecent(path);
    fill();
}

CoverProvider::CoverProvider()
    : QQuickImageProvider(QQuickImageProvider::Image, QQuickImageProvider::ForceAsynchronousImageLoading)
{
}

QImage CoverProvider::requestImage(const QString &id, QSize *size, const QSize &)
{
    // Keys are digests, so nothing else can be asked for.
    static const QRegularExpression digest(QStringLiteral("^[0-9a-f]{40}$"));
    const QImage image = digest.match(id).hasMatch() ? QImage(Library::coverFile(id)) : QImage();
    if (size) {
        *size = image.size();
    }
    return image;
}
