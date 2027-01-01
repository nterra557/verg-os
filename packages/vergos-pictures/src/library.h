#pragma once

#include "photosource.h"

#include <QFileSystemWatcher>
#include <QQmlEngine>
#include <QThreadPool>
#include <QTimer>
#include <QVariantList>

#include <atomic>

// Every picture in the Pictures folder and any others added to it. The list
// from last time is kept on disk and shown at once; a scan in the background
// then only opens files whose date or size has changed.
class Library : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QStringList roots READ roots NOTIFY rootsChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    // Pictures by folder: { path, name, count, cover, depth }.
    Q_PROPERTY(QVariantList folders READ folders NOTIFY changed)

public:
    explicit Library(QObject *parent);
    ~Library() override;
    static Library *instance();
    static Library *create(QQmlEngine *, QJSEngine *);

    QStringList roots() const { return m_roots; }
    bool scanning() const { return m_scanning; }
    // Whether the folders have been gone through once since the start.
    bool scanned() const { return m_scanned; }
    const QList<Photo> &photos() const { return m_photos; }
    QVariantList folders() const { return m_folders; }
    static QString picturesFolder();

    Q_INVOKABLE void addFolder(const QUrl &folder);
    Q_INVOKABLE void removeFolder(const QString &folder);
    Q_INVOKABLE void rescan();

    // Reads one file again now, for a change made here.
    void refresh(const QStringList &paths);
    // Everything a list shows about a file, from the file.
    static Photo describe(const QString &path);
    // `also` is listed whatever its name says it is.
    static QList<Photo> folder(const QString &path, const QString &also = {});
    // Which files are favourites, on drives that can't keep the mark.
    static bool favourite(const QString &path);
    static bool setFavourite(const QString &path, bool on);

Q_SIGNALS:
    void rootsChanged();
    void scanningChanged();
    void changed();
    // A file the app itself changed, for lists outside the library.
    void refreshed(const QStringList &paths);

private:
    struct Scan {
        QList<Photo> photos;
        QStringList folders;
    };
    static Scan scan(const QStringList &roots, const QList<Photo> &known, const std::atomic_bool &stop);
    void finish(const Scan &scan);
    void setPhotos(const QList<Photo> &photos);
    void load();
    void save() const;
    void saveRoots() const;

    QStringList m_roots;
    QList<Photo> m_photos;
    QVariantList m_folders;
    QFileSystemWatcher m_watcher;
    QTimer m_settle;
    QThreadPool m_pool;
    std::atomic_bool m_stop = false;
    bool m_scanning = false;
    bool m_scanned = false;
    bool m_again = false;
};

// What the window shows: all of the library, the favourites, one folder of
// it, or (`files`) a folder as Files lists it, for a picture opened there.
class LibraryView : public PhotoSource
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString kind MEMBER m_kind WRITE setKind NOTIFY viewChanged)
    Q_PROPERTY(QString folder MEMBER m_folder WRITE setFolder NOTIFY viewChanged)
    // Only those whose name, folder or month has all these words.
    // A picture opened by hand, which can have a name with no ending.
    Q_PROPERTY(QString also MEMBER m_also NOTIFY viewChanged)
    Q_PROPERTY(QString words MEMBER m_words WRITE setWords NOTIFY viewChanged)

public:
    explicit LibraryView(QObject *parent = nullptr);
    void setKind(const QString &kind);
    void setFolder(const QString &folder);
    void setWords(const QString &words);
    bool busy() const override;

Q_SIGNALS:
    void viewChanged();

private:
    void fill();
    void readFolder();

    QString m_kind;
    QString m_folder;
    QString m_words;
    QString m_also;
    QFileSystemWatcher m_watcher;
    QTimer m_settle;
    int m_reading = 0;
    int m_turn = 0;
};
