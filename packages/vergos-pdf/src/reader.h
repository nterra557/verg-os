#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QUrl>

#include <functional>
#include <memory>

// What the window is showing, and the way in for every kind of file: a PDF or
// anything else with fixed pages goes to PdfDocument, a book to Book, a comic
// to Comic. With nothing open the window is Reader's home page.
class Reader : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // "" (home), "pages", "book" or "comic".
    Q_PROPERTY(QString kind READ kind NOTIFY kindChanged)
    // A file is being read or turned into pages.
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // Why the last file didn't open, or "".
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString path READ path NOTIFY kindChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY kindChanged)
    // For the Open dialog.
    Q_PROPERTY(QStringList filters READ filters CONSTANT)

public:
    static Reader *instance();
    static Reader *create(QQmlEngine *, QJSEngine *);

    QString kind() const;
    bool busy() const;
    QString error() const;
    QString path() const;
    QString fileName() const;
    QStringList filters() const;

    // PDFs, DjVu and TIFF are open when this returns; the rest say so with
    // kindChanged() when they are.
    Q_INVOKABLE void open(const QUrl &url);
    Q_INVOKABLE void openInNewWindow(const QUrl &url);
    // Back to the home page.
    Q_INVOKABLE void close();
    Q_INVOKABLE bool opens(const QUrl &url) const;
    Q_INVOKABLE void showInFolder(const QString &path) const;
    Q_INVOKABLE void copyFile() const;

    static bool knows(const QString &path);

Q_SIGNALS:
    void kindChanged();
    void busyChanged();
    void errorChanged();

private:
    explicit Reader(QObject *parent = nullptr);
    void setKind(const QString &kind, const QString &path);
    void setBusy(bool busy);
    void setError(const QString &error);
    void openPages(const QString &file, const QString &from);

    QString m_kind;
    QString m_path;
    QString m_error;
    bool m_busy = false;
    // Goes up with every open and close, so a slow one that has been left
    // behind is dropped when it arrives.
    int m_turn = 0;
    // PDFs made from other files, for as long as the window is open.
    std::unique_ptr<QTemporaryDir> m_made;
};
