#include "topics.h"

#include "ranking.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

#include <algorithm>

bool Topics::load(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonObject all = QJsonDocument::fromJson(qUncompress(file.readAll())).object();
    const QJsonArray topics = all.value(QLatin1String("topics")).toArray();
    m_english = all.value(QLatin1String("language")).toString() == QLatin1String("en");
    m_topics.reserve(topics.size());
    for (const QJsonValue &value : topics) {
        const QJsonObject from = value.toObject();
        Topic topic;
        topic.id = from.value(QLatin1String("id")).toString();
        topic.name = from.value(QLatin1String("name")).toString();
        topic.page = from.value(QLatin1String("page")).toString();
        topic.isPage = from.value(QLatin1String("kind")).toString() == QLatin1String("page");
        topic.last = from.value(QLatin1String("last")).toBool();
        for (const char *key : {"id", "kind", "title", "where", "page", "pageTitle", "app", "article", "anchor", "steps", "cut", "show"}) {
            topic.shown.insert(QLatin1String(key), from.value(QLatin1String(key)));
        }
        const int number = int(m_topics.size());
        m_byId.insert(topic.id, number);
        m_topics.append(topic);
        const QString words = from.value(QLatin1String("words")).toString();
        if (m_english) {
            addWords(number, words, 1);
        } else {
            addWords(number, from.value(QLatin1String("title")).toString(), Tuning::InTitle);
            addWords(number, from.value(QLatin1String("heading")).toString(), Tuning::InHeading);
            addWords(number, words, Tuning::InBody);
        }
    }
    for (int i = 0; i < m_topics.size(); ++i) {
        m_topics[i].to = m_byId.value(topics.at(i).toObject().value(QLatin1String("to")).toString(), -1);
    }
    return !m_topics.isEmpty();
}

QStringList Topics::ids() const
{
    QStringList all;
    all.reserve(m_topics.size());
    for (const Topic &topic : m_topics) {
        all.append(topic.id);
    }
    return all;
}

void Topics::addWords(int topic, const QString &text, double worth)
{
    const QStringList words = Words::split(text, m_english, Words::For::Index);
    for (const QString &word : words) {
        QVector<Place> &places = m_places[word];
        // Topics come in order and headings before text, so a second time in
        // the same topic is always the last entry, and never worth more.
        if (places.isEmpty() || places.last().topic != topic) {
            places.append({topic, float(worth)});
        }
    }
}

QVector<double> Topics::wordShares(const QString &question) const
{
    QVector<double> shares(m_topics.size(), 0);
    QStringList asked = Words::split(question, m_english, Words::For::Question);
    asked.removeDuplicates();
    double all = 0;
    for (const QString &word : std::as_const(asked)) {
        QHash<int, double> has;
        if (m_english) {
            const auto places = m_places.constFind(word);
            if (places != m_places.constEnd()) {
                for (const Place &place : *places) {
                    has.insert(place.topic, place.worth);
                }
            }
        } else {
            for (auto it = m_places.constBegin(); it != m_places.constEnd(); ++it) {
                const double alike = Words::likeness(word, it.key());
                if (alike > 0) {
                    for (const Place &place : it.value()) {
                        double &best = has[place.topic];
                        best = std::max(best, alike * place.worth);
                    }
                }
            }
        }
        const double rarity = Ranking::rarity(count(), int(has.size()));
        all += rarity;
        for (auto it = has.constBegin(); it != has.constEnd(); ++it) {
            shares[it.key()] += rarity * it.value();
        }
    }
    if (all > 0) {
        for (double &share : shares) {
            share /= all;
        }
    }
    return shares;
}

QStringList Topics::finished(const QString &question, int limit) const
{
    qsizetype start = question.size();
    while (start > 0 && (question[start - 1].isLetterOrNumber() || question[start - 1].isMark())) {
        --start;
    }
    const QString begun = question.mid(start).toLower();
    if (begun.size() < 2 || m_places.contains(begun) || m_places.contains(Words::split(begun, m_english, Words::For::Question).value(0))) {
        return {};
    }
    const QString before = question.left(start);
    const QVector<double> shares = wordShares(before);
    struct Guess {
        QString word;
        double fits;
        qsizetype topics;
    };
    QVector<Guess> guesses;
    for (auto it = m_places.constBegin(); it != m_places.constEnd(); ++it) {
        if (!it.key().startsWith(begun)) {
            continue;
        }
        double fits = 0;
        for (const Place &place : it.value()) {
            fits = std::max(fits, shares[place.topic]);
        }
        guesses.append({it.key(), fits, it.value().size()});
    }
    // The word itself settles what is left, so equals never change places.
    std::sort(guesses.begin(), guesses.end(), [](const Guess &a, const Guess &b) {
        return a.fits != b.fits ? a.fits > b.fits : a.topics != b.topics ? a.topics > b.topics : a.word < b.word;
    });
    QStringList out;
    for (const Guess &guess : guesses.first(std::min<qsizetype>(limit, guesses.size()))) {
        out.append(before + guess.word);
    }
    return out;
}
