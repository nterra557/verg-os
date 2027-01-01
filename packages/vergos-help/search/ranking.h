#pragma once

#include <QString>
#include <QVector>

#include <functional>

// Every number that decides what search answers with, in one place.
namespace Tuning
{
// Score = nearness + WordShare x the share of the question's words, where
// nearness is the best vector and the average of the best few, mixed. One
// phrasing that happens to sound alike doesn't beat a topic that several of
// its phrasings agree on.
inline constexpr int Agreeing = 5;
inline constexpr double Agreement = 0.6;
inline constexpr double WordShare = 0.2;
// Taken off guides about installing and getting started: anyone asking
// has VERGOS running already.
inline constexpr double InstallPenalty = 0.04;
// Given to Settings pages: the place to change something beats a passage
// about a special case of it.
inline constexpr double PageBonus = 0.04;
// While the last word is being typed, this many ways to finish it are asked
// too, for a little less than words that were really typed.
inline constexpr int Guesses = 3;
inline constexpr double GuessPenalty = 0.04;
// From Sure up the best answer is "Best match", from Maybe up it is worth
// showing, below that nothing is close. Set from 240 questions: from Sure up
// about nine in ten are right, and most about something else entirely, such
// as the weather, are under Maybe.
inline constexpr double Sure = 0.70;
inline constexpr double Maybe = 0.45;

// Languages other than English go by words alone, so these are shares of the
// question's words, by where in the guide they are.
inline constexpr double InTitle = 1.0;
inline constexpr double InHeading = 0.7;
inline constexpr double InBody = 0.45;
inline constexpr double MaybeByWords = 0.3;
}

struct Ranked {
    int topic = -1;
    double score = 0;
};

namespace Ranking
{
enum class Level { None, Maybe, Sure };

double score(double nearness, double wordShare, bool aboutInstalling, bool page);

// How much a word says: one every topic has says nothing.
double rarity(int topics, int withWord);

Level level(double score, bool english);
QString name(Level level);

// A topic that only points at another one that is close as well gives it its
// score and goes, so the answer is the one with the steps.
void follow(QVector<Ranked> &all, const std::function<int(int)> &to, bool english);

// Best first, each title once. The one kept is the best of its name.
QVector<Ranked> grouped(QVector<Ranked> all, const std::function<QString(int)> &title, int limit);
}
