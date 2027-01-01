#include "providers.h"
#include "imagefile.h"

#include <exiv2/exiv2.hpp>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QPointer>
#include <QRunnable>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QWaitCondition>

#include <atomic>
#include <deque>
#include <memory>
#include <thread>

namespace
{
constexpr int thumbSize = 512;
// Larger than any screen; past it the graphics card may refuse.
constexpr int largest = 12000;

QString storePath()
{
    static const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/thumbnails/x-large/");
    return path;
}

struct Id {
    qint64 stamp = 0;
    QString path;
};

Id parse(const QString &id)
{
    const qsizetype slash = id.indexOf(QLatin1Char('/'));
    return {id.left(slash).toLongLong(), QUrl::fromPercentEncoding(id.mid(slash + 1).toLatin1())};
}

QImage storedThumbnail(const QString &path, qint64 stamp)
{
    QImageReader reader(storePath() + ImageFile::thumbnailName(path), "png");
    if (!reader.canRead() || reader.text(QStringLiteral("Thumb::MTime")).section(QLatin1Char('.'), 0, 0).toLongLong() != stamp / 1000) {
        return {};
    }
    return reader.read();
}

// A camera's own preview: far quicker than developing the whole RAW file.
QImage rawPreview(const QString &path)
{
    try {
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        image->readMetadata();
        const Exiv2::PreviewManager manager(*image);
        for (const Exiv2::PreviewProperties &found : manager.getPreviewProperties()) {
            if (std::max(found.width_, found.height_) < thumbSize) {
                continue;
            }
            const Exiv2::PreviewImage preview = manager.getPreviewImage(found);
            QImage small = QImage::fromData(preview.pData(), int(preview.size()));
            if (small.isNull()) {
                continue;
            }
            int way = 1;
            const auto it = image->exifData().findKey(Exiv2::ExifKey("Exif.Image.Orientation"));
            if (it != image->exifData().end() && it->count() > 0) {
                way = int(it->toInt64());
            }
            if (way == 3 || way == 6 || way == 8) {
                small = small.transformed(QTransform().rotate(way == 3 ? 180 : way == 6 ? 90 : 270));
            }
            return small.scaled(thumbSize, thumbSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
    } catch (const std::exception &) {
    }
    return {};
}

ThumbProvider::Remote s_remote;

class Response : public QQuickImageResponse
{
public:
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    QString errorString() const override { return m_error; }
    void cancel() override { m_cancelled = true; }
    bool cancelled() const { return m_cancelled; }
    void done(const QImage &image, const QString &error = {})
    {
        m_image = image;
        m_error = image.isNull() ? (error.isEmpty() ? QStringLiteral("none") : error) : QString();
        Q_EMIT finished();
    }

private:
    QImage m_image;
    QString m_error;
    std::atomic_bool m_cancelled = false;
};

// Workers that take the newest request first.
class Stack
{
public:
    Stack()
    {
        const int count = std::clamp(QThread::idealThreadCount() / 2, 2, 6);
        for (int i = 0; i < count; ++i) {
            m_threads.emplace_back([this] { work(); });
        }
    }
    void push(Response *response, const Id &id)
    {
        QMutexLocker lock(&m_lock);
        m_waiting.push_back({response, id});
        m_wake.wakeOne();
    }
    void stop()
    {
        {
            QMutexLocker lock(&m_lock);
            m_stop = true;
            m_wake.wakeAll();
        }
        for (std::thread &thread : m_threads) {
            if (thread.joinable()) {
                thread.join();
            }
        }
    }

private:
    struct Job {
        Response *response;
        Id id;
    };
    void work()
    {
        for (;;) {
            Job job;
            {
                QMutexLocker lock(&m_lock);
                while (m_waiting.empty() && !m_stop) {
                    m_wake.wait(&m_lock);
                }
                if (m_stop) {
                    return;
                }
                job = m_waiting.back();
                m_waiting.pop_back();
            }
            // A cancelled one still has to say it is finished, or the
            // window waits for it for ever.
            job.response->done(job.response->cancelled() ? QImage() : ThumbProvider::thumbnail(job.id.path, job.id.stamp));
        }
    }
    std::vector<std::thread> m_threads;
    std::deque<Job> m_waiting;
    QMutex m_lock;
    QWaitCondition m_wake;
    bool m_stop = false;
};

Stack *s_stack = nullptr;
}

ThumbProvider::ThumbProvider()
{
    s_stack = new Stack;
}

ThumbProvider::~ThumbProvider()
{
    s_stack->stop();
    delete s_stack;
    s_stack = nullptr;
}

void ThumbProvider::setRemote(Remote remote)
{
    s_remote = std::move(remote);
}

bool ThumbProvider::hasThumbnail(const QString &path, qint64 stamp)
{
    const QFileInfo info(storePath() + ImageFile::thumbnailName(path));
    return info.exists() && info.lastModified().toMSecsSinceEpoch() >= stamp;
}

QImage ThumbProvider::thumbnail(const QString &path, qint64 stamp)
{
    QImage image = storedThumbnail(path, stamp);
    if (!image.isNull()) {
        return image;
    }
    if (ImageFile::isRaw(path)) {
        image = rawPreview(path);
    }
    if (image.isNull()) {
        image = ImageFile::read(path, QSize(thumbSize, thumbSize));
    }
    // Small previews are never made of the previews themselves.
    if (image.isNull() || path.startsWith(QFileInfo(storePath()).absolutePath().section(QLatin1Char('/'), 0, -2))) {
        return image;
    }
    QDir().mkpath(storePath());
    QFile::setPermissions(storePath(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QSaveFile file(storePath() + ImageFile::thumbnailName(path));
    if (file.open(QIODevice::WriteOnly)) {
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        QImageWriter writer(&file, "png");
        writer.setCompression(30);
        writer.setText(QStringLiteral("Thumb::URI"), QString::fromLatin1(QUrl::fromLocalFile(path).toEncoded()));
        writer.setText(QStringLiteral("Thumb::MTime"), QString::number(stamp / 1000));
        writer.setText(QStringLiteral("Thumb::Size"), QString::number(QFileInfo(path).size()));
        writer.setText(QStringLiteral("Software"), QStringLiteral("VERGOS Pictures"));
        if (writer.write(image)) {
            file.commit();
        }
    }
    return image;
}

QQuickImageResponse *ThumbProvider::requestImageResponse(const QString &id, const QSize &)
{
    auto *response = new Response;
    const Id wanted = parse(id);
    if (wanted.path.startsWith(QLatin1Char('/'))) {
        s_stack->push(response, wanted);
    } else if (s_remote) {
        QPointer<Response> guard(response);
        QMetaObject::invokeMethod(qApp, [guard, path = wanted.path] {
            if (guard) {
                s_remote(path, [guard](const QImage &image) {
                    if (guard) {
                        guard->done(image);
                    }
                });
            }
        }, Qt::QueuedConnection);
    } else {
        QMetaObject::invokeMethod(response, [response] { response->done({}); }, Qt::QueuedConnection);
    }
    return response;
}

PictureProvider::PictureProvider()
{
    // Whole photos are large; two at a time is the one shown and the next.
    m_pool.setMaxThreadCount(2);
}

PictureProvider::~PictureProvider()
{
    m_pool.clear();
    m_pool.waitForDone();
}

QQuickImageResponse *PictureProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    auto *response = new Response;
    const Id wanted = parse(id);
    QSize bounds(largest, largest);
    if (requestedSize.width() > 0 && requestedSize.height() > 0) {
        bounds = requestedSize.boundedTo(bounds);
    }
    m_pool.start([response, wanted, bounds] {
        if (response->cancelled()) {
            response->done({});
            return;
        }
        QString error;
        const QImage image = ImageFile::read(wanted.path, bounds, &error);
        response->done(image, error);
    });
    return response;
}
