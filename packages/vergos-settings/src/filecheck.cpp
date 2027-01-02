#include "filecheck.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

namespace
{
const QString tool = QStringLiteral("vergos-filecheck");
constexpr int kept = 100;

QString offFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/vergos-filecheck/off");
}

QString stateFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/vergos-filecheck");
}

QString folderText(const QString &file)
{
    const QString path = QFileInfo(file).absolutePath();
    const QString inHome = QDir::home().relativeFilePath(path);
    return inHome == QLatin1String(".") ? FileCheckSetting::tr("Home") : inHome.startsWith(QLatin1String("..")) ? path : inHome;
}

QList<QByteArray> readLines(const QString &list)
{
    QFile file(stateFolder() + QLatin1Char('/') + list);
    return file.open(QIODevice::ReadOnly) ? file.readAll().split('\n') : QList<QByteArray>();
}

QVariantList readList(const QString &list)
{
    QVariantList entries;
    for (const QByteArray &line : readLines(list)) {
        QVariantMap entry = QJsonDocument::fromJson(line).object().toVariantMap();
        const QString file = entry.value(QStringLiteral("file")).toString();
        if (file.isEmpty()) {
            continue;
        }
        entry.insert(QStringLiteral("fileName"), QFileInfo(file).fileName());
        entry.insert(QStringLiteral("folder"), folderText(file));
        entry.insert(QStringLiteral("when"), QDateTime::fromSecsSinceEpoch(entry.value(QStringLiteral("at")).toLongLong()));
        entries.prepend(entry);
    }
    return entries.mid(0, kept);
}
}

FileCheckSetting::FileCheckSetting(QObject *parent)
    : QObject(parent)
{
    readLists();
    watch();
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        readLists();
        watch();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        readLists();
        watch();
    });
}

FileCheckSetting::~FileCheckSetting()
{
    cancel();
}

// The folder tells of files coming and going, the files of lines added.
void FileCheckSetting::watch()
{
    const QString folder = stateFolder();
    QDir().mkpath(folder);
    const QStringList wanted = {folder, folder + QStringLiteral("/allowed"), folder + QStringLiteral("/matches")};
    for (const QString &path : wanted) {
        if (QFileInfo::exists(path) && !m_watcher.files().contains(path) && !m_watcher.directories().contains(path)) {
            m_watcher.addPath(path);
        }
    }
}

void FileCheckSetting::readLists()
{
    m_allowed = readList(QStringLiteral("allowed"));
    m_matches = readList(QStringLiteral("matches"));
    Q_EMIT listsChanged();
}

bool FileCheckSetting::available() const
{
    return !QStandardPaths::findExecutable(tool).isEmpty();
}

bool FileCheckSetting::on() const
{
    return !QFileInfo::exists(offFile());
}

void FileCheckSetting::setOn(bool on)
{
    if (on) {
        QFile::remove(offFile());
    } else {
        QDir().mkpath(QFileInfo(offFile()).absolutePath());
        QFile file(offFile());
        if (file.open(QIODevice::WriteOnly)) {
            file.close();
        }
    }
    Q_EMIT onChanged();
}

// The newest of the dates in SOURCES, which names each project's version.
QDate FileCheckSetting::rulesDate() const
{
    QFile file(QStringLiteral("/usr/share/vergos-filecheck/SOURCES"));
    QDate newest;
    if (file.open(QIODevice::ReadOnly)) {
        static const QRegularExpression date(QStringLiteral(" (\\d{4}-\\d\\d-\\d\\d) "));
        auto found = date.globalMatch(QString::fromUtf8(file.readAll()));
        while (found.hasNext()) {
            newest = std::max(newest, QDate::fromString(found.next().captured(1), Qt::ISODate));
        }
    }
    return newest;
}

QString FileCheckSetting::fileName() const
{
    return QFileInfo(m_path).fileName();
}

QString FileCheckSetting::folder() const
{
    return folderText(m_path);
}

void FileCheckSetting::setState(const QString &state)
{
    m_state = state;
    Q_EMIT checkChanged();
}

void FileCheckSetting::check(const QUrl &file)
{
    cancel();
    m_path = file.toLocalFile();
    m_name.clear();
    m_author.clear();
    m_why.clear();
    m_trashFailed = false;
    if (m_path.isEmpty() || QFileInfo(m_path).isDir()) {
        m_why = m_path.isEmpty() ? QStringLiteral("unreadable") : QStringLiteral("folder");
        setState(QStringLiteral("unchecked"));
        return;
    }
    m_process = new QProcess(this);
    connect(m_process, &QProcess::finished, this, [this] {
        const QJsonObject reply = QJsonDocument::fromJson(m_process->readAllStandardOutput()).object();
        std::exchange(m_process, nullptr)->deleteLater();
        const QString result = reply.value(QLatin1String("result")).toString();
        m_name = reply.value(QLatin1String("name")).toString();
        m_author = reply.value(QLatin1String("author")).toString();
        m_why = reply.value(QLatin1String("why")).toString();
        setState(result == QLatin1String("clean") || result == QLatin1String("match") ? result : QStringLiteral("unchecked"));
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            std::exchange(m_process, nullptr)->deleteLater();
            m_why = QStringLiteral("stopped");
            setState(QStringLiteral("unchecked"));
        }
    });
    setState(QStringLiteral("checking"));
    m_process->start(tool, {QStringLiteral("--asked"), m_path});
}

void FileCheckSetting::cancel()
{
    if (!m_process) {
        return;
    }
    QProcess *process = std::exchange(m_process, nullptr);
    process->disconnect(this);
    process->terminate();
    process->waitForFinished(2000);
    process->deleteLater();
    setState({});
}

void FileCheckSetting::moveToTrash()
{
    const QString path = m_path;
    if (!QFile::moveToTrash(path)) {
        m_trashFailed = true;
        Q_EMIT checkChanged();
        return;
    }
    QFile file(stateFolder() + QStringLiteral("/matches"));
    if (file.open(QIODevice::Append)) {
        file.write(QJsonDocument(QJsonObject{{QStringLiteral("at"), QDateTime::currentSecsSinceEpoch()},
                                             {QStringLiteral("file"), path},
                                             {QStringLiteral("name"), m_name},
                                             {QStringLiteral("did"), QStringLiteral("trashed")}})
                       .toJson(QJsonDocument::Compact)
                   + '\n');
    }
    file.close();
    readLists();
    watch();
    setState(QStringLiteral("trashed"));
}

void FileCheckSetting::removeAllowed(const QString &print)
{
    QByteArray rest;
    for (const QByteArray &line : readLines(QStringLiteral("allowed"))) {
        if (!line.isEmpty() && QJsonDocument::fromJson(line).object().value(QLatin1String("print")).toString() != print) {
            rest += line + '\n';
        }
    }
    QSaveFile file(stateFolder() + QStringLiteral("/allowed"));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(rest);
        file.commit();
    }
    readLists();
    watch();
}

void FileCheckSetting::clearMatches()
{
    QFile::remove(stateFolder() + QStringLiteral("/matches"));
    readLists();
}
