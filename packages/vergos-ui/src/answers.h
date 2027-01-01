#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantList>

class QDBusPendingCallWatcher;

// What the search service on this PC (org.vergos.Search1, vergos-help) has
// for a question in everyday words, for the search boxes of Start and
// Settings. It asks at every key, one question at a time, so a slow PC skips
// the letters in between, and never blocks. Without the service, or when it
// takes too long, there are no answers and the search box shows what it
// always did.
//
// The answers to the last question stay while the next one is on its way, so
// a list does not empty and fill again at every key; `waiting` says when that
// is.
class Answers : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString question READ question WRITE setQuestion NOTIFY questionChanged)
    // Pages of Settings this PC doesn't have.
    Q_PROPERTY(QStringList missing READ missing WRITE setMissing NOTIFY missingChanged)
    Q_PROPERTY(int limit MEMBER m_limit)
    Q_PROPERTY(bool waiting READ waiting NOTIFY waitingChanged)
    // "sure", "maybe", "none", or empty when nobody answered.
    Q_PROPERTY(QString level READ level NOTIFY answered)
    Q_PROPERTY(QVariantList results READ results NOTIFY answered)

public:
    explicit Answers(QObject *parent = nullptr);

    QString question() const { return m_question; }
    void setQuestion(const QString &question);
    QStringList missing() const { return m_missing; }
    void setMissing(const QStringList &pages);
    bool waiting() const { return m_waiting; }
    QString level() const { return m_level; }
    QVariantList results() const { return m_results; }

Q_SIGNALS:
    void questionChanged();
    void missingChanged();
    void waitingChanged();
    void answered();

private:
    void ask();
    void warm();
    void take(QDBusPendingCallWatcher *call, int turn);
    void show(const QString &level, const QVariantList &results);
    void setWaiting(bool waiting);

    QString m_question;
    QStringList m_missing;
    QString m_level;
    QVariantList m_results;
    int m_limit = 5;
    // Goes up when the box is emptied, so a late answer is dropped.
    int m_turn = 0;
    bool m_asking = false;
    // The words have changed since the question on its way was asked.
    bool m_again = false;
    bool m_waiting = false;
    // The service didn't answer, so nothing waits for it until the box has
    // been emptied and typed in again.
    bool m_silent = false;
};
