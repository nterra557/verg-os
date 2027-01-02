#pragma once

#include "words.h"

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

// The topics of one language and the words in them, made by tools/answers.py.
class Topics
{
public:
    struct Topic {
        QString id;
        QString name;
        QString page;
        QString steps;
        QJsonObject shown;
        bool isPage = false;
        bool last = false;
        // The topic this one only points at, or -1.
        int to = -1;
    };

    bool load(const QString &path);
    bool isEnglish() const { return m_english; }
    int count() const { return int(m_topics.size()); }
    const Topic &at(int topic) const { return m_topics.at(topic); }
    int find(const QString &id) const { return m_byId.value(id, -1); }
    QStringList ids() const;

    // For each topic, the share of the question's words it has, 0 to 1, a
    // rarer word counting for more. In other languages, a word counts for
    // less in the text than in a heading, and for less with another ending.
    QVector<double> wordShares(const QString &question) const;

    // The question with its last word finished, the likeliest first, while
    // that word is still being typed: nothing when it is a word already.
    QStringList finished(const QString &question, int limit) const;

private:
    struct Place {
        int topic;
        float worth;
    };
    void addWords(int topic, const QString &text, double worth);

    QVector<Topic> m_topics;
    QHash<QString, int> m_byId;
    // Each word and the topics it is in.
    QHash<QString, QVector<Place>> m_places;
    bool m_english = false;
};
