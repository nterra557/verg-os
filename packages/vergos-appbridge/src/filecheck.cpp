#include "filecheck.h"
#include "bridge.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

namespace
{
QByteArray fingerprint(const QString &path)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) {
        return {};
    }
    return hash.result().toHex();
}

// Two lists, one JSON object a line, which Settings > Malware check shows
// and clears: "allowed", the files someone has chosen to open despite a
// match, by content so a changed file is asked about again, and "matches".
QString listFile(const char *list)
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/vergos-filecheck/") + QLatin1String(list);
}

void append(const char *list, const QJsonObject &entry)
{
    QDir().mkpath(QFileInfo(listFile(list)).absolutePath());
    QFile file(listFile(list));
    if (file.open(QIODevice::Append)) {
        file.write(QJsonDocument(entry).toJson(QJsonDocument::Compact) + '\n');
    }
}

bool isAllowed(const QByteArray &print)
{
    QFile file(listFile("allowed"));
    if (print.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QList<QByteArray> lines = file.readAll().split('\n');
    return std::any_of(lines.begin(), lines.end(), [&print](const QByteArray &line) {
        return QJsonDocument::fromJson(line).object().value(QLatin1String("print")).toString().toLatin1() == print;
    });
}
}

FileCheck::FileCheck(QObject *parent)
    : QObject(parent)
{
    // However the window goes away, the file was not opened.
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        if (m_state == State::Matched) {
            remember("closed");
        }
    });
}

FileCheck *FileCheck::instance()
{
    static FileCheck *check = new FileCheck(qApp);
    return check;
}

FileCheck *FileCheck::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
    return instance();
}

void FileCheck::start(const QString &path)
{
    m_path = QFileInfo(path).absoluteFilePath();
    const QString tool = QStandardPaths::findExecutable(QStringLiteral("vergos-filecheck"));
    if (tool.isEmpty()) {
        clear();
        return;
    }
    m_state = State::Checking;
    connect(&m_process, &QProcess::finished, this, &FileCheck::finished);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            clear();
        }
    });
    m_process.start(tool, {m_path});
}

void FileCheck::finished()
{
    // Only a match counts. No answer is not a reason to stand in the way.
    const QJsonObject reply = QJsonDocument::fromJson(m_process.readAllStandardOutput()).object();
    if (reply.value(QStringLiteral("result")).toString() != QLatin1String("match") || isAllowed(fingerprint(m_path))) {
        clear();
        return;
    }
    m_name = reply.value(QStringLiteral("name")).toString();
    m_author = reply.value(QStringLiteral("author")).toString();
    Q_EMIT found();
    m_state = State::Matched;
    Q_EMIT changed();
}

void FileCheck::clear()
{
    m_state = State::Clear;
    Q_EMIT changed();
    Q_EMIT cleared();
    if (const auto action = std::exchange(m_action, {})) {
        action();
    }
}

void FileCheck::whenClear(std::function<void()> action)
{
    if (m_state == State::Clear || m_state == State::Idle) {
        action();
        return;
    }
    m_action = std::move(action);
}

QString FileCheck::fileName() const
{
    return QFileInfo(m_path).fileName();
}

QString FileCheck::folder() const
{
    const QString path = QFileInfo(m_path).absolutePath();
    const QString inHome = QDir::home().relativeFilePath(path);
    return inHome == QLatin1String(".") ? tr("Home") : inHome.startsWith(QLatin1String("..")) ? path : inHome;
}

void FileCheck::remember(const char *did)
{
    append("matches", {{QStringLiteral("at"), QDateTime::currentSecsSinceEpoch()},
                       {QStringLiteral("file"), m_path},
                       {QStringLiteral("name"), m_name},
                       {QStringLiteral("did"), QLatin1String(did)}});
}

void FileCheck::openAnyway()
{
    if (m_state != State::Matched) {
        return;
    }
    const QByteArray print = fingerprint(m_path);
    if (!print.isEmpty()) {
        append("allowed", {{QStringLiteral("at"), QDateTime::currentSecsSinceEpoch()},
                           {QStringLiteral("file"), m_path},
                           {QStringLiteral("name"), m_name},
                           {QStringLiteral("print"), QString::fromLatin1(print)}});
    }
    remember("opened");
    const bool waiting = bool(m_action);
    clear();
    if (!waiting) {
        Q_EMIT overridden();
    }
}

void FileCheck::moveToTrash()
{
    if (QFile::moveToTrash(m_path)) {
        remember("trashed");
        m_state = State::Idle;
        close();
        return;
    }
    m_problem = tr("It couldn't be moved to the Recycle Bin. Delete it in Files instead.");
    Q_EMIT changed();
}

void FileCheck::close()
{
    QCoreApplication::exit(Refused);
}

void FileCheck::setDialogGeometry(QQuickWindow *window, const QRectF &rect, qreal radius)
{
    Bridge::shapeWindow(window, rect, radius);
}
