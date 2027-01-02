#pragma once

#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQmlEngine>
#include <QQuickAsyncImageProvider>
#include <QSize>
#include <QSet>
#include <QStringList>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QWaitCondition>

#include <atomic>
#include <memory>

// A comic's pages, in the order they are read.
struct ComicData {
    QString path;
    QString title;
    QStringList pages;
    // The file has to be unpacked from its start to reach a page, as with
    // most CBRs, so all of it is put in a folder in the cache while open.
    bool inOrder = false;
    // ComicInfo.xml says it is a manga.
    bool rightToLeft = false;
    QString error;
};

namespace ComicFile
{
bool isComic(const QString &path);
std::shared_ptr<ComicData> read(const QString &path);
QImage page(const ComicData &comic, int index, const QSize &within);
}

class Comic : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(QString path READ path NOTIFY loadedChanged)
    Q_PROPERTY(QString title READ title NOTIFY loadedChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY loadedChanged)
    // Goes up with every comic opened, so no picture of the one before is
    // shown again.
    Q_PROPERTY(int generation READ generation NOTIFY loadedChanged)

    Q_PROPERTY(bool twoPages READ twoPages WRITE setTwoPages NOTIFY viewChanged)
    Q_PROPERTY(bool rightToLeft READ rightToLeft WRITE setRightToLeft NOTIFY viewChanged)
    // The first page showing, and the one beside it or -1.
    Q_PROPERTY(int page READ page NOTIFY pageChanged)
    Q_PROPERTY(int beside READ beside NOTIFY pageChanged)
    Q_PROPERTY(bool atStart READ atStart NOTIFY pageChanged)
    Q_PROPERTY(bool atEnd READ atEnd NOTIFY pageChanged)

public:
    static Comic *instance();
    static Comic *create(QQmlEngine *, QJSEngine *);

    void show(std::shared_ptr<ComicData> comic);
    void close();

    bool loaded() const;
    QString path() const;
    QString title() const;
    int pageCount() const;
    int generation() const;
    bool twoPages() const;
    void setTwoPages(bool two);
    bool rightToLeft() const;
    void setRightToLeft(bool rtl);
    int page() const;
    int beside() const;
    bool atStart() const;
    bool atEnd() const;

    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void goToPage(int page);
    // A page's shape, once it has been drawn: a wide one is two pages
    // already, and is shown by itself.
    Q_INVOKABLE void learnt(int page, bool wide);
    Q_INVOKABLE void remember();

    // For the picture provider, on a worker thread.
    QImage picture(int generation, int page, const QSize &within);

Q_SIGNALS:
    void loadedChanged();
    void viewChanged();
    void pageChanged();

private:
    explicit Comic(QObject *parent = nullptr);
    void unpack();
    int startOf(int page) const;
    bool wide(int page) const;
    void setPage(int page);

    // Everything the workers read.
    mutable QMutex m_lock;
    QWaitCondition m_came;
    std::shared_ptr<ComicData> m_comic;
    std::shared_ptr<QTemporaryDir> m_folder;
    int m_unpacked = 0;
    bool m_unpacking = false;
    std::atomic_int m_generation{0};

    QThreadPool m_unpacker;
    QSet<int> m_wide;
    bool m_two = true;
    bool m_rtl = false;
    int m_page = 0;
};

// "image://comic/<generation>/<page>", at the size asked for.
class ComicProvider : public QQuickAsyncImageProvider
{
public:
    ComicProvider();
    ~ComicProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &size) override;

private:
    QThreadPool m_pool;
};
