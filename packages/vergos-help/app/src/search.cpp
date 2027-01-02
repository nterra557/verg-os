#include "search.h"
#include "guides.h"
#include "wordsearch.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

namespace
{
const QString service = QStringLiteral("org.vergos.Search1");
const QString path = QStringLiteral("/org/vergos/Search1");

// Long enough for the service to start and load its model on a slow disk;
// after this the person is shown what the words find.
constexpr int patience = 4000;
constexpr int most = 6;

// The pages of Settings this PC has no use for, by the same signs Settings
// goes by itself (Pages.qml, exists). It is asked once: none of them come or
// go while Help is open.
const QStringList &missingPages()
{
    static const QStringList pages = [] {
        const auto lacks = [](const char *file) {
            return !QFile::exists(QString::fromLatin1(file));
        };
        // One app's own page, which only makes sense with its app.
        QStringList out{QStringLiteral("windowsapp")};
        if (lacks("/usr/libexec/vergos/startup-ctl")) {
            out << QStringLiteral("startupdisk");
        }
        if (lacks("/usr/bin/vergos-edgewidgets")) {
            out << QStringLiteral("edgewidgets");
        }
        const bool noLink = lacks("/usr/libexec/vergos/vergos-link");
        if (noLink) {
            out << QStringLiteral("phone");
        }
        if (noLink || lacks("/usr/bin/syncthing")) {
            out << QStringLiteral("mirroredfolders");
        }
        QFile swaps(QStringLiteral("/proc/swaps"));
        if (!swaps.open(QIODevice::ReadOnly) || !swaps.readAll().contains("/dev/zram")) {
            out << QStringLiteral("memory");
        }
        return out;
    }();
    return pages;
}

QDBusMessage call(const QString &method, const QVariantList &arguments = {})
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, service, method);
    message.setArguments(arguments);
    return message;
}

QVariantMap object(const QDBusPendingCallWatcher *watcher)
{
    const QDBusPendingReply<QString> reply = *watcher;
    return reply.isError() ? QVariantMap() : QJsonDocument::fromJson(reply.value().toUtf8()).object().toVariantMap();
}
}

Search::Search(QObject *parent)
    : QObject(parent)
{
}

void Search::warm()
{
    QDBusConnection::sessionBus().asyncCall(call(QStringLiteral("Warm")), patience);
}

int Search::find(const QString &question)
{
    const int number = ++m_number;
    auto *watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(
            call(QStringLiteral("Find"), {question, Guides::instance()->language(), missingPages(), most}), patience),
        this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, number, question](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (number != m_number) {
            return;
        }
        QVariantMap answer = object(w);
        if (!answer.contains(QStringLiteral("level"))) {
            if (!m_words) {
                m_words = new WordSearch(Guides::instance(), this);
            }
            answer = m_words->find(question);
        }
        Q_EMIT answered(number, answer);
    });
    return number;
}

int Search::topic(const QString &id)
{
    const int number = ++m_number;
    auto *watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(call(QStringLiteral("Topic"), {id, Guides::instance()->language()}), patience), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, number](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (number == m_number) {
            Q_EMIT topicFound(number, object(w));
        }
    });
    return number;
}
