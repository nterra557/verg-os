#include "comic.h"

#include "bookfile.h"
#include "history.h"
#include "packed.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMutexLocker>
#include <QRunnable>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QXmlStreamReader>

#include <algorithm>

namespace
{
const QString twoKey = QStringLiteral("Comic/twoPages");

bool isPicture(const QString &name)
{
    static const QSet<QString> endings{QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("jpe"),  QStringLiteral("png"),
                                       QStringLiteral("gif"), QStringLiteral("webp"), QStringLiteral("avif"), QStringLiteral("bmp"),
                                       QStringLiteral("jxl"), QStringLiteral("jp2"),  QStringLiteral("tif"),  QStringLiteral("tiff"), QStringLiteral("heic")};
    const QString file = name.section(QLatin1Char('/'), -1);
    return !file.startsWith(QLatin1Char('.')) && !name.startsWith(QLatin1String("__MACOSX")) && endings.contains(QFileInfo(file).suffix().toLower());
}
}

bool ComicFile::isComic(const QString &path)
{
    static const QSet<QString> endings{QStringLiteral("cbz"), QStringLiteral("cbr"), QStringLiteral("cb7"), QStringLiteral("cbt")};
    return endings.contains(QFileInfo(path).suffix().toLower());
}

std::shared_ptr<ComicData> ComicFile::read(const QString &path)
{
    auto comic = std::make_shared<ComicData>();
    comic->path = path;
    comic->title = QFileInfo(path).completeBaseName();
    if (!QFileInfo::exists(path)) {
        comic->error = QCoreApplication::translate("ComicFile", "The file couldn't be found.");
        return comic;
    }
    const Packed::Listing listing = Packed::list(path);
    if (listing.locked) {
        comic->error = QCoreApplication::translate("ComicFile", "This comic has a password. Unpack it with Archive first.");
        return comic;
    }
    for (const QString &name : listing.names) {
        if (isPicture(name)) {
            comic->pages << name;
        }
    }
    if (comic->pages.isEmpty()) {
        comic->error = QCoreApplication::translate("ComicFile", "This comic is damaged, or has no pages in it.");
        return comic;
    }
    QCollator order;
    order.setNumericMode(true);
    order.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(comic->pages.begin(), comic->pages.end(), order);
    comic->inOrder = listing.inOrder;
    for (const QString &name : listing.names) {
        if (!listing.inOrder && name.section(QLatin1Char('/'), -1).compare(QLatin1String("ComicInfo.xml"), Qt::CaseInsensitive) == 0) {
            QXmlStreamReader xml(Packed::read(path, name));
            while (!xml.atEnd()) {
                if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == u"Manga") {
                    comic->rightToLeft = xml.readElementText().contains(QLatin1String("RightToLeft"), Qt::CaseInsensitive);
                }
            }
        }
    }
    return comic;
}

QImage ComicFile::page(const ComicData &comic, int index, const QSize &within)
{
    if (index < 0 || index >= comic.pages.size()) {
        return {};
    }
    return BookFile::image(Packed::read(comic.path, comic.pages.at(index)), within);
}

Comic *Comic::instance()
{
    static Comic *comic = new Comic;
    return comic;
}

Comic *Comic::create(QQmlEngine *, QJSEngine *)
{
    Comic *comic = instance();
    QJSEngine::setObjectOwnership(comic, QJSEngine::CppOwnership);
    return comic;
}

Comic::Comic(QObject *parent)
    : QObject(parent)
{
    m_two = QSettings().value(twoKey, true).toBool();
    m_unpacker.setMaxThreadCount(1);
    // The unpacked pages go with the window, half done or not.
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
        close();
        m_unpacker.waitForDone();
    });
}

void Comic::show(std::shared_ptr<ComicData> comic)
{
    const QVariantMap about = History::instance()->about(comic->path);
    {
        QMutexLocker locker(&m_lock);
        m_comic = std::move(comic);
        m_folder.reset();
        m_unpacked = 0;
        m_unpacking = false;
        ++m_generation;
    }
    m_wide.clear();
    m_rtl = about.value(QStringLiteral("rightToLeft"), m_comic->rightToLeft).toBool();
    m_page = std::clamp(about.value(QStringLiteral("page")).toInt(), 0, int(m_comic->pages.size()) - 1);
    if (m_comic->inOrder) {
        unpack();
    }
    m_page = startOf(m_page);
    Q_EMIT loadedChanged();
    Q_EMIT viewChanged();
    Q_EMIT pageChanged();
}

void Comic::unpack()
{
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(cache);
    auto folder = std::make_shared<QTemporaryDir>(cache + QStringLiteral("/comic-XXXXXX"));
    if (!folder->isValid()) {
        return;
    }
    m_folder = folder;
    m_unpacking = true;
    const int generation = m_generation;
    m_unpacker.start([this, folder, generation, comic = m_comic]() {
        QHash<QString, int> places;
        for (int i = 0; i < comic->pages.size(); ++i) {
            places.insert(comic->pages.at(i), i);
        }
        Packed::each(comic->path, isPicture, [&](const QString &name, const QByteArray &data) {
            if (generation != m_generation) {
                return false;
            }
            // Written whole, then named, so a page is never read half there.
            const QString file = folder->filePath(QString::number(places.value(name)));
            QFile out(file + QStringLiteral(".part"));
            if (out.open(QIODevice::WriteOnly) && out.write(data) == data.size()) {
                out.close();
                out.rename(file);
            }
            QMutexLocker locker(&m_lock);
            m_came.wakeAll();
            return true;
        });
        QMutexLocker locker(&m_lock);
        if (generation == m_generation) {
            m_unpacking = false;
        }
        m_came.wakeAll();
    });
}

void Comic::close()
{
    if (!m_comic) {
        return;
    }
    remember();
    {
        QMutexLocker locker(&m_lock);
        m_comic.reset();
        m_folder.reset();
        ++m_generation;
        m_came.wakeAll();
    }
    Q_EMIT loadedChanged();
}

QImage Comic::picture(int generation, int page, const QSize &within)
{
    std::shared_ptr<ComicData> comic;
    std::shared_ptr<QTemporaryDir> folder;
    {
        QMutexLocker locker(&m_lock);
        if (generation != m_generation || !m_comic || page < 0 || page >= m_comic->pages.size()) {
            return {};
        }
        comic = m_comic;
        folder = m_folder;
        while (folder && m_unpacking && generation == m_generation && !QFile::exists(folder->filePath(QString::number(page)))) {
            m_came.wait(&m_lock);
        }
        if (generation != m_generation) {
            return {};
        }
    }
    if (!folder) {
        return ComicFile::page(*comic, page, within);
    }
    QFile file(folder->filePath(QString::number(page)));
    return file.open(QIODevice::ReadOnly) ? BookFile::image(file.readAll(), within) : QImage();
}

bool Comic::loaded() const
{
    return m_comic != nullptr;
}

QString Comic::path() const
{
    return m_comic ? m_comic->path : QString();
}

QString Comic::title() const
{
    return m_comic ? m_comic->title : QString();
}

int Comic::pageCount() const
{
    return m_comic ? int(m_comic->pages.size()) : 0;
}

int Comic::generation() const
{
    return m_generation;
}

bool Comic::twoPages() const
{
    return m_two;
}

void Comic::setTwoPages(bool two)
{
    if (two != m_two) {
        m_two = two;
        QSettings().setValue(twoKey, two);
        m_page = startOf(m_page);
        Q_EMIT viewChanged();
        Q_EMIT pageChanged();
    }
}

bool Comic::rightToLeft() const
{
    return m_rtl;
}

void Comic::setRightToLeft(bool rtl)
{
    if (rtl != m_rtl) {
        m_rtl = rtl;
        Q_EMIT viewChanged();
        remember();
    }
}

int Comic::page() const
{
    return m_page;
}

bool Comic::wide(int page) const
{
    return m_wide.contains(page);
}

// The first page is the cover, alone as on the shelf; after it pages go in
// pairs, starting again after any wide one.
int Comic::startOf(int page) const
{
    if (!m_two || page <= 0) {
        return std::max(0, page);
    }
    int at = 0;
    while (true) {
        const bool pair = at > 0 && at + 1 < pageCount() && !wide(at) && !wide(at + 1);
        const int after = at + (pair ? 2 : 1);
        if (page < after) {
            return at;
        }
        at = after;
    }
}

int Comic::beside() const
{
    return m_two && m_page > 0 && m_page + 1 < pageCount() && !wide(m_page) && !wide(m_page + 1) ? m_page + 1 : -1;
}

bool Comic::atStart() const
{
    return m_page == 0;
}

bool Comic::atEnd() const
{
    return std::max(m_page, beside()) >= pageCount() - 1;
}

void Comic::setPage(int page)
{
    m_page = startOf(std::clamp(page, 0, std::max(0, pageCount() - 1)));
    Q_EMIT pageChanged();
    remember();
}

void Comic::next()
{
    if (!atEnd()) {
        setPage(std::max(m_page, beside()) + 1);
    }
}

void Comic::previous()
{
    if (m_page > 0) {
        setPage(m_page - 1);
    }
}

void Comic::goToPage(int page)
{
    setPage(page);
}

void Comic::learnt(int page, bool wide)
{
    if (wide && !m_wide.contains(page)) {
        m_wide.insert(page);
        Q_EMIT pageChanged();
    }
}

void Comic::remember()
{
    if (m_comic) {
        const int shown = std::max(m_page, beside());
        History::instance()->note(m_comic->path,
                                  {{QStringLiteral("page"), m_page},
                                   {QStringLiteral("pages"), pageCount()},
                                   {QStringLiteral("fraction"), pageCount() > 1 ? double(shown) / (pageCount() - 1) : 1.0},
                                   {QStringLiteral("rightToLeft"), m_rtl}});
    }
}

namespace
{
class ComicResponse : public QQuickImageResponse, public QRunnable
{
public:
    ComicResponse(int generation, int page, const QSize &size)
        : m_generation(generation)
        , m_page(page)
        , m_size(size)
    {
        setAutoDelete(false);
    }

    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    void run() override
    {
        if (!m_cancelled.load()) {
            m_image = Comic::instance()->picture(m_generation, m_page, m_size);
        }
        Q_EMIT finished();
    }

    void cancel() override
    {
        m_cancelled.store(true);
    }

private:
    int m_generation;
    int m_page;
    QSize m_size;
    QImage m_image;
    std::atomic_bool m_cancelled{false};
};
}

ComicProvider::ComicProvider()
{
    m_pool.setMaxThreadCount(4);
}

ComicProvider::~ComicProvider()
{
    m_pool.waitForDone();
}

QQuickImageResponse *ComicProvider::requestImageResponse(const QString &id, const QSize &size)
{
    const QStringList parts = id.split(QLatin1Char('/'));
    const QSize within(size.width() > 0 ? size.width() : 4000, size.height() > 0 ? size.height() : 4000);
    auto *response = new ComicResponse(parts.value(0).toInt(), parts.value(1).toInt(), within);
    m_pool.start(response);
    return response;
}
