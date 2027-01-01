#include "answers.h"

#include "uilanguage.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace Qt::StringLiterals;

namespace
{
constexpr int longestWait = 2000;
// Fewer letters are the start of a name, never a question.
constexpr int shortest = 3;

QDBusMessage call(const QString &method)
{
    return QDBusMessage::createMethodCall(u"org.vergos.Search1"_s, u"/org/vergos/Search1"_s, u"org.vergos.Search1"_s, method);
}
}

Answers::Answers(QObject *parent)
    : QObject(parent)
{
}

void Answers::setQuestion(const QString &question)
{
    const QString words = question.simplified();
    if (words == m_question) {
        return;
    }
    const bool first = m_question.isEmpty();
    m_question = words;
    if (words.isEmpty()) {
        m_silent = false;
    } else if (first) {
        warm();
    }
    if (words.size() < shortest || m_silent) {
        // What is still on its way belongs to words that are gone.
        ++m_turn;
        m_again = false;
        m_asking = false;
        setWaiting(false);
        show({}, {});
    } else {
        ask();
    }
    Q_EMIT questionChanged();
}

void Answers::setMissing(const QStringList &pages)
{
    if (pages == m_missing) {
        return;
    }
    m_missing = pages;
    Q_EMIT missingChanged();
    // Learnt a moment after the first search began: ask again, without the
    // pages this PC turned out not to have.
    if (m_question.size() >= shortest && !m_silent) {
        ask();
    }
}

void Answers::warm()
{
    QDBusConnection::sessionBus().send(call(u"Warm"_s));
}

void Answers::ask()
{
    setWaiting(true);
    if (m_asking) {
        m_again = true;
        return;
    }
    m_asking = true;
    m_again = false;
    QStringList languages = UiLanguage::chosen();
    const QString language = languages.isEmpty() ? u"en"_s : languages.first().section(u'.', 0, 0);
    QDBusMessage message = call(u"Find"_s);
    message << m_question << language << m_missing << m_limit;
    auto watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, longestWait), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, turn = m_turn](QDBusPendingCallWatcher *reply) {
        take(reply, turn);
    });
}

void Answers::take(QDBusPendingCallWatcher *call, int turn)
{
    call->deleteLater();
    if (turn != m_turn) {
        return;
    }
    m_asking = false;
    const QDBusPendingReply<QString> reply = *call;
    if (reply.isError()) {
        m_silent = true;
        m_again = false;
        setWaiting(false);
        show({}, {});
        return;
    }
    // An answer to a letter or two ago is shown all the same: the list keeps
    // up with the typing, and the last answer is always to the last words.
    if (m_again) {
        ask();
    } else {
        setWaiting(false);
    }
    const QJsonObject answer = QJsonDocument::fromJson(reply.value().toUtf8()).object();
    show(answer.value(u"level"_s).toString(), answer.value(u"results"_s).toArray().toVariantList());
}

void Answers::show(const QString &level, const QVariantList &results)
{
    if (level == m_level && results == m_results) {
        return;
    }
    m_level = level;
    m_results = results;
    Q_EMIT answered();
}

void Answers::setWaiting(bool waiting)
{
    if (waiting != m_waiting) {
        m_waiting = waiting;
        Q_EMIT waitingChanged();
    }
}
