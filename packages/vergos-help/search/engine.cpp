#include "engine.h"

#include "ranking.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <thread>

#include <malloc.h>

namespace
{
// A question is a sentence, not a page. BERT's own limit is 512.
constexpr int QuestionPieces = 64;

QString written(const QJsonObject &answer)
{
    return QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Compact));
}
}

Engine::Engine(const QString &folder)
    : m_folder(folder)
{
}

QString Engine::folderFor(const QString &language)
{
    QString tag = language.section(u'.', 0, 0).section(u'@', 0, 0).toLower().replace(u'_', u'-');
    if (tag.isEmpty() || tag == u"c" || tag == u"posix") {
        return QStringLiteral("en");
    }
    if (tag == u"zh-tw" || tag == u"zh-hk" || tag == u"zh-mo" || tag.startsWith(u"zh-hant")) {
        return QStringLiteral("zh-tw");
    }
    if (tag == u"zh" || tag.startsWith(u"zh-")) {
        return QStringLiteral("zh-cn");
    }
    return tag == u"pt-br" ? tag : tag.section(u'-', 0, 0);
}

const Topics *Engine::topicsIn(const QString &folder)
{
    auto &topics = m_topics[folder];
    if (!topics) {
        topics = std::make_shared<Topics>();
        // A name from outside never becomes a path.
        const bool plain = std::all_of(folder.cbegin(), folder.cend(), [](QChar c) { return (c >= u'a' && c <= u'z') || c == u'-'; });
        if (plain) {
            topics->load(m_folder + QStringLiteral("/topics/") + folder + QStringLiteral(".json.z"));
        }
        malloc_trim(0);
    }
    return topics->count() ? topics.get() : nullptr;
}

bool Engine::warm()
{
    const Topics *topics = topicsIn(QStringLiteral("en"));
    if (!topics) {
        return false;
    }
    if (!m_vectorsOpen) {
        m_vectorsOpen = m_vectors.open(m_folder + QStringLiteral("/vectors/en.bin"), topics->ids());
    }
    if (m_vectorsOpen && !m_model.loaded()) {
        // Two threads help an old laptop and leave the rest of it alone.
        m_model.load(m_folder + QStringLiteral("/model"), std::clamp(int(std::thread::hardware_concurrency()), 1, 2));
        // Reading the model leaves as much again behind as it keeps.
        malloc_trim(0);
    }
    return m_vectorsOpen && m_model.loaded();
}

void Engine::abandon()
{
    m_model.abandon();
}

void Engine::resume()
{
    m_model.resume();
}

std::optional<QString> Engine::find(const QString &question, const QString &language, const QStringList &missingPages, int limit)
{
    const QString asked = question.simplified().left(500);
    const Topics *topics = topicsIn(folderFor(language));
    // A language without guides gets the English ones, by their words.
    const bool english = folderFor(language) == u"en";
    if (!topics) {
        topics = topicsIn(QStringLiteral("en"));
    }
    if (!topics) {
        return {};
    }
    QVector<Ranked> all;
    if (!asked.isEmpty()) {
        struct Way {
            QVector<double> shares;
            QVector<float> nearest;
            double less;
        };
        QVector<Way> ways;
        // Other languages match the start of a word as it is.
        QStringList questions{asked};
        if (english) {
            if (!warm()) {
                return {};
            }
            questions += topics->finished(asked, Tuning::Guesses);
        }
        for (const QString &one : std::as_const(questions)) {
            Way way{topics->wordShares(one), {}, ways.isEmpty() ? 0 : Tuning::GuessPenalty};
            if (english) {
                const QVector<float> meaning = m_model.embed(one, QuestionPieces);
                if (meaning.isEmpty()) {
                    return {};
                }
                way.nearest = m_vectors.nearest(meaning);
            }
            ways.append(way);
        }
        const QSet<QString> missing(missingPages.cbegin(), missingPages.cend());
        for (int i = 0; i < topics->count(); ++i) {
            const auto &topic = topics->at(i);
            if (topic.isPage && missing.contains(topic.page)) {
                continue;
            }
            if (!english) {
                if (ways.first().shares[i] > 0) {
                    all.append({i, ways.first().shares[i] - (topic.last ? Tuning::InstallPenalty : 0)});
                }
                continue;
            }
            double score = -1;
            for (const Way &way : std::as_const(ways)) {
                score = std::max(score, Ranking::score(way.nearest[i], way.shares[i], topic.last, topic.isPage) - way.less);
            }
            all.append({i, score});
        }
        Ranking::follow(all, [&](int i) { return topics->at(i).to; }, english);
    }

    const auto best = Ranking::grouped(all, [&](int i) { return topics->at(i).name; }, std::clamp(limit, 1, 50));
    const auto level = best.isEmpty() ? Ranking::Level::None : Ranking::level(best.first().score, english);
    QJsonArray results;
    for (const Ranked &one : best) {
        if (!m_keepAll && Ranking::level(one.score, english) == Ranking::Level::None) {
            break;
        }
        const auto &topic = topics->at(one.topic);
        QJsonObject shown = topic.shown;
        if (!topic.page.isEmpty() && missingPages.contains(topic.page)) {
            shown.insert(QLatin1String("page"), QString());
            shown.insert(QLatin1String("show"), false);
        }
        shown.insert(QLatin1String("score"), std::round(one.score * 1000) / 1000);
        results.append(shown);
    }
    return written({{QStringLiteral("level"), Ranking::name(level)}, {QStringLiteral("results"), results}});
}

std::optional<QString> Engine::topic(const QString &id, const QString &language)
{
    for (const QString &folder : {folderFor(language), QStringLiteral("en")}) {
        const Topics *topics = topicsIn(folder);
        const int at = topics ? topics->find(id) : -1;
        if (at >= 0) {
            QJsonObject shown = topics->at(at).shown;
            shown.insert(QLatin1String("score"), 1.0);
            return written(shown);
        }
    }
    return {};
}
