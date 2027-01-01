#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QQuickAsyncImageProvider>
#include <QSet>
#include <QThreadPool>
#include <QTimer>
#include <QVariant>

// Reader's home page: what has been opened, the newest first, then the books
// and comics found in the usual folders that haven't been. Titles, writers
// and covers are read in the background and kept, so a shelf seen before is
// there at once.
class Library : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // "all", "books", "comics" or "documents".
    Q_PROPERTY(QString shelf READ shelf WRITE setShelf NOTIFY shownChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY shownChanged)
    Q_PROPERTY(int count READ count NOTIFY shownChanged)
    // Nothing at all, on any shelf.
    Q_PROPERTY(bool empty READ empty NOTIFY shownChanged)
    // The last file left part way through, as one of the rows below, or
    // empty.
    Q_PROPERTY(QVariantMap carryOn READ carryOn NOTIFY carryOnChanged)

public:
    enum Role {
        PathRole = Qt::UserRole + 1,
        UrlRole,
        TitleRole,
        AuthorRole,
        NoteRole,
        CoverRole,
        KindRole,
        OpenedRole,
    };

    static Library *instance();
    static Library *create(QQmlEngine *, QJSEngine *);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString shelf() const;
    void setShelf(const QString &shelf);
    QString search() const;
    void setSearch(const QString &search);
    int count() const;
    bool empty() const;
    QVariantMap carryOn() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void remove(const QString &path);

    struct About {
        QString title;
        QString author;
        int pages = 0;
        bool cover = false;
        bool known = false;
    };
    // The key a file's title and cover are kept under: the file as it is
    // now, so one that changes is read again.
    static QString keyOf(const QString &path);
    static QString coverFile(const QString &key);

Q_SIGNALS:
    void shownChanged();
    void carryOnChanged();

private:
    explicit Library(QObject *parent = nullptr);

    struct Row {
        QString path;
        QString key;
        QString kind;
        bool opened = false;
        About about;
        double fraction = -1;
        int page = 0;
        QString chapter;
    };

    void fill();
    void showRows();
    void look(const QString &path, const QString &key);
    QString note(const Row &row) const;
    QVariantMap map(const Row &row) const;

    QList<Row> m_all;
    QList<int> m_shown;
    QStringList m_found;
    QString m_shelf = QStringLiteral("all");
    QString m_search;
    QThreadPool m_pool;
    QTimer m_settle;
    QSet<QString> m_looking;
};

// "image://cover/<key>", from the store.
class CoverProvider : public QQuickImageProvider
{
public:
    CoverProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &wanted) override;
};
