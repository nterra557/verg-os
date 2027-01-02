#include "reader.h"

#include "book.h"
#include "comic.h"
#include "document.h"
#include "history.h"
#include "makepdf.h"
#include "packed.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMimeData>
#include <QProcess>
#include <QStandardPaths>
#include <QThreadPool>

namespace
{
QString pathOf(const QUrl &url)
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

QStringList endingsOf(const char *list)
{
    return QString::fromLatin1(list).split(QLatin1Char(' '));
}

const QStringList &pageEndings()
{
    static const QStringList endings = endingsOf("pdf djvu djv tif tiff ps eps epsi epsf xps oxps dvi");
    return endings;
}

const QStringList &bookEndings()
{
    static const QStringList endings = endingsOf("epub fb2 fbz mobi azw azw3 prc");
    return endings;
}

const QStringList &comicEndings()
{
    static const QStringList endings = endingsOf("cbz cbr cb7 cbt");
    return endings;
}

QString filter(const QString &name, const QStringList &endings)
{
    QStringList patterns;
    for (const QString &ending : endings) {
        patterns << QStringLiteral("*.") + ending;
    }
    return QStringLiteral("%1 (%2)").arg(name, patterns.join(QLatin1Char(' ')));
}
}

Reader *Reader::instance()
{
    static Reader *reader = new Reader;
    return reader;
}

Reader *Reader::create(QQmlEngine *, QJSEngine *)
{
    Reader *reader = instance();
    QJSEngine::setObjectOwnership(reader, QJSEngine::CppOwnership);
    return reader;
}

Reader::Reader(QObject *parent)
    : QObject(parent)
{
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
        m_made.reset();
    });
    // A PDF saved under another name, or a signed copy, is the file now.
    connect(PdfDocument::instance(), &PdfDocument::loadedChanged, this, [this]() {
        const QString path = PdfDocument::instance()->path();
        if (m_kind == QLatin1String("pages") && !path.isEmpty() && path != m_path) {
            m_path = path;
            Q_EMIT kindChanged();
        }
    });
}

QString Reader::kind() const
{
    return m_kind;
}

bool Reader::busy() const
{
    return m_busy;
}

QString Reader::error() const
{
    return m_error;
}

QString Reader::path() const
{
    return m_path;
}

QString Reader::fileName() const
{
    return m_path.isEmpty() ? QString() : QFileInfo(m_path).fileName();
}

QStringList Reader::filters() const
{
    const QStringList packed{QStringLiteral("fb2.zip"), QStringLiteral("pdf.gz"), QStringLiteral("ps.gz")};
    return {filter(tr("Everything Reader opens"), pageEndings() + bookEndings() + comicEndings() + packed), filter(tr("PDF files"), {QStringLiteral("pdf")}),
            filter(tr("Books"), bookEndings() + QStringList{QStringLiteral("fb2.zip")}), filter(tr("Comics"), comicEndings()), tr("All files (*)")};
}

bool Reader::knows(const QString &path)
{
    const QString ending = QFileInfo(path).suffix().toLower();
    return pageEndings().contains(ending) || bookEndings().contains(ending) || comicEndings().contains(ending) || !MakePdf::insidePacked(path).isEmpty()
        || path.endsWith(QLatin1String(".fb2.zip"), Qt::CaseInsensitive);
}

bool Reader::opens(const QUrl &url) const
{
    return url.isLocalFile() && knows(url.toLocalFile());
}

void Reader::setKind(const QString &kind, const QString &path)
{
    m_kind = kind;
    m_path = path;
    Q_EMIT kindChanged();
}

void Reader::setBusy(bool busy)
{
    if (busy != m_busy) {
        m_busy = busy;
        Q_EMIT busyChanged();
    }
}

void Reader::setError(const QString &error)
{
    if (error != m_error) {
        m_error = error;
        Q_EMIT errorChanged();
    }
}

void Reader::open(const QUrl &url)
{
    const QString path = QFileInfo(pathOf(url)).absoluteFilePath();
    const int turn = ++m_turn;
    setError({});
    const auto finish = [this, turn](const std::function<void()> &work) {
        QMetaObject::invokeMethod(this, [this, turn, work]() {
            if (turn == m_turn) {
                setBusy(false);
                work();
            }
        }, Qt::QueuedConnection);
    };

    const QString inside = MakePdf::insidePacked(path);
    if (BookFile::isBook(path)) {
        setBusy(true);
        QThreadPool::globalInstance()->start([this, path, finish]() {
            const std::shared_ptr<BookData> book = BookFile::read(path);
            finish([this, path, book]() {
                if (!book->error.isEmpty()) {
                    setError(book->error);
                    return;
                }
                History::instance()->opened(path);
                Book::instance()->show(path, book);
                setKind(QStringLiteral("book"), path);
            });
        });
        return;
    }
    if (ComicFile::isComic(path)) {
        setBusy(true);
        QThreadPool::globalInstance()->start([this, path, finish]() {
            const std::shared_ptr<ComicData> comic = ComicFile::read(path);
            finish([this, path, comic]() {
                if (!comic->error.isEmpty()) {
                    setError(comic->error);
                    return;
                }
                History::instance()->opened(path);
                Comic::instance()->show(comic);
                setKind(QStringLiteral("comic"), path);
            });
        });
        return;
    }
    if (inside.isEmpty() && !MakePdf::wanted(path)) {
        openPages(path, {});
        return;
    }

    if (!m_made) {
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        QDir().mkpath(cache);
        m_made = std::make_unique<QTemporaryDir>(cache + QStringLiteral("/made-XXXXXX"));
    }
    setBusy(true);
    const QString unpacked = m_made->filePath(QStringLiteral("%1-%2").arg(turn).arg(inside));
    const QString pdf = m_made->filePath(QStringLiteral("%1.pdf").arg(turn));
    QThreadPool::globalInstance()->start([this, path, inside, unpacked, pdf, finish]() {
        QString from = path;
        QString error;
        if (!inside.isEmpty()) {
            from = unpacked;
            if (!Packed::unpackOne(path, unpacked)) {
                error = tr("This file is damaged, or isn't a kind Reader knows.");
            }
        }
        std::shared_ptr<BookData> book;
        if (error.isEmpty() && BookFile::isBook(from)) {
            book = BookFile::read(from);
            error = book->error;
        } else if (error.isEmpty() && MakePdf::wanted(from)) {
            error = MakePdf::make(from, pdf);
            from = pdf;
        }
        finish([this, path, from, error, book]() {
            if (!error.isEmpty()) {
                setError(error);
            } else if (book) {
                History::instance()->opened(path);
                Book::instance()->show(path, book);
                setKind(QStringLiteral("book"), path);
            } else {
                openPages(from, path);
            }
        });
    });
}

void Reader::openPages(const QString &file, const QString &from)
{
    PdfDocument *document = PdfDocument::instance();
    const QString error = from.isEmpty() ? document->open(QUrl::fromLocalFile(file)) : document->openMade(file, from);
    if (error.isEmpty() || error == QLatin1String("locked")) {
        setKind(QStringLiteral("pages"), document->path());
    } else {
        setError(error);
    }
}

void Reader::openInNewWindow(const QUrl &url)
{
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {pathOf(url)});
}

void Reader::close()
{
    ++m_turn;
    setBusy(false);
    setError({});
    Book::instance()->close();
    Comic::instance()->close();
    PdfDocument::instance()->close();
    setKind({}, {});
}

void Reader::showInFolder(const QString &path) const
{
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("/org/freedesktop/FileManager1"),
                                                          QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("ShowItems"));
    message << QStringList{QUrl::fromLocalFile(path).toString()} << QString();
    QDBusConnection::sessionBus().asyncCall(message);
}

void Reader::copyFile() const
{
    if (!m_path.isEmpty()) {
        auto *data = new QMimeData;
        data->setUrls({QUrl::fromLocalFile(m_path)});
        QGuiApplication::clipboard()->setMimeData(data);
    }
}
