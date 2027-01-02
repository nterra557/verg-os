#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickAsyncImageProvider>
#include <QThreadPool>

#include <functional>

// Small pictures for the grid and the strip, from the same store on disk as
// Files (~/.cache/thumbnails/x-large) and made when missing. The newest
// request is served first and one scrolled past is dropped, so what is on
// screen always comes before what was.
class ThumbProvider : public QQuickAsyncImageProvider
{
public:
    ThumbProvider();
    ~ThumbProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    // The stored small picture, made now if there is none. Any thread.
    static QImage thumbnail(const QString &path, qint64 stamp);
    static bool hasThumbnail(const QString &path, qint64 stamp);
    // For a picture on a phone, which arrives another way: its address and
    // whom to tell.
    using Remote = std::function<void(const QString &address, std::function<void(const QImage &)> done)>;
    static void setRemote(Remote remote);
};

// The picture itself, at the size asked for.
class PictureProvider : public QQuickAsyncImageProvider
{
public:
    PictureProvider();
    ~PictureProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    QThreadPool m_pool;
};
