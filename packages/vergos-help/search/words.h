#pragma once

#include <QString>
#include <QStringList>

// Text as search compares it: lower case, accents off, cut into words.
namespace Words
{
// Plurals are folded in English, so "monitors" finds "monitor". Chinese,
// Japanese and Korean, written without spaces or with endings joined on, come
// out as pairs of neighbouring characters; an index also gets the single
// characters, for a question of one character.
enum class For { Question, Index };
QStringList split(const QString &text, bool english, For use);

// How far a question's word matches one in a guide, 0 to 1, for languages
// that change the ends of words.
double likeness(const QString &asked, const QString &written);
}
