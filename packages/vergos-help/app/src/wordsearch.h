#pragma once

#include "guides.h"

#include <QHash>
#include <QList>
#include <QTimer>

// Finds guides by the words in them, for when the search service isn't there
// to answer. It reads the guides the first time it is asked and forgets them
// again a minute after the last question.
class WordSearch : public QObject
{
    Q_OBJECT

public:
    explicit WordSearch(const Guides *guides, QObject *parent = nullptr);

    // In the shape org.vergos.Search1 answers with. Words can't tell whether
    // a guide answers the question, so it is never "sure".
    QVariantMap find(const QString &question, int limit = 5);

    static QStringList words(const QString &text);

private:
    struct Topic {
        QString article;
        QString anchor;
        QString title;
        QString articleTitle;
        QStringList titleWords;
        QHash<QString, int> words;
    };
    void read();

    const Guides *m_guides;
    QList<Topic> m_topics;
    QTimer m_forget;
};
