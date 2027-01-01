#include "ranking.h"

#include <QHash>
#include <QSet>

#include <algorithm>
#include <cmath>

double Ranking::score(double nearness, double wordShare, bool aboutInstalling, bool page)
{
    return nearness + Tuning::WordShare * wordShare - (aboutInstalling ? Tuning::InstallPenalty : 0) + (page ? Tuning::PageBonus : 0);
}

double Ranking::rarity(int topics, int withWord)
{
    return std::log((topics + 1.0) / (withWord + 0.5));
}

Ranking::Level Ranking::level(double score, bool english)
{
    if (!english) {
        return score >= Tuning::MaybeByWords ? Level::Maybe : Level::None;
    }
    return score >= Tuning::Sure ? Level::Sure : score >= Tuning::Maybe ? Level::Maybe : Level::None;
}

QString Ranking::name(Level level)
{
    switch (level) {
    case Level::Sure:
        return QStringLiteral("sure");
    case Level::Maybe:
        return QStringLiteral("maybe");
    default:
        return QStringLiteral("none");
    }
}

void Ranking::follow(QVector<Ranked> &all, const std::function<int(int)> &to, bool english)
{
    QHash<int, qsizetype> places;
    for (qsizetype i = 0; i < all.size(); ++i) {
        places.insert(all[i].topic, i);
    }
    QSet<int> gone;
    for (qsizetype i = 0; i < all.size(); ++i) {
        const auto target = places.constFind(to(all[i].topic));
        if (target != places.constEnd() && level(all[*target].score, english) != Level::None) {
            all[*target].score = std::max(all[*target].score, all[i].score);
            gone.insert(all[i].topic);
        }
    }
    all.removeIf([&](const Ranked &one) { return gone.contains(one.topic); });
}

QVector<Ranked> Ranking::grouped(QVector<Ranked> all, const std::function<QString(int)> &title, int limit)
{
    // Equal scores keep the order of the topics, so an answer never flickers
    // between two of them.
    std::stable_sort(all.begin(), all.end(), [](const Ranked &a, const Ranked &b) { return a.score > b.score; });
    QVector<Ranked> kept;
    QSet<QString> names;
    for (const Ranked &one : std::as_const(all)) {
        if (kept.size() >= limit) {
            break;
        }
        const QString name = title(one.topic).simplified().toCaseFolded();
        if (!names.contains(name)) {
            names.insert(name);
            kept.append(one);
        }
    }
    return kept;
}
