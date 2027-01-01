#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

class WordSearch;

// Asks the search service (org.vergos.Search1, which D-Bus starts when it is
// needed) and, when it isn't there or takes too long, looks through the
// guides' words here instead. A question is held only while it is being
// answered: nothing writes it to a file or a log.
class Search : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit Search(QObject *parent = nullptr);

    // Loads the service's model before the first question is complete.
    Q_INVOKABLE void warm();
    // answered(question's number, {level, results}) follows. A newer
    // question makes the older one's answer worthless, so it is dropped.
    Q_INVOKABLE int find(const QString &question);
    // One topic by its id; topic() follows with the same number, empty when
    // the service doesn't know it.
    Q_INVOKABLE int topic(const QString &id);

Q_SIGNALS:
    void answered(int number, const QVariantMap &answer);
    void topicFound(int number, const QVariantMap &result);

private:
    WordSearch *m_words = nullptr;
    int m_number = 0;
};
