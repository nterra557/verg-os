#include "words.h"

#include <algorithm>

namespace
{
bool isJoined(char32_t c)
{
    switch (QChar::script(c)) {
    case QChar::Script_Han:
    case QChar::Script_Hiragana:
    case QChar::Script_Katakana:
    case QChar::Script_Hangul:
        return true;
    default:
        // The long vowel mark belongs to both kana scripts.
        return c == 0x30FC;
    }
}

bool isMark(char32_t c)
{
    const auto category = QChar::category(c);
    return category == QChar::Mark_NonSpacing || category == QChar::Mark_SpacingCombining;
}

QString singular(const QString &word)
{
    if (word.size() > 3 && word.endsWith(u's') && !word.endsWith(u"ss") && !word.endsWith(u"us")) {
        return word.chopped(1);
    }
    return word;
}
}

QStringList Words::split(const QString &text, bool english, For use)
{
    QStringList found;
    QString word;
    QList<char32_t> run;

    const auto endWord = [&] {
        if (!word.isEmpty()) {
            found.append(english ? singular(word) : word);
            word.clear();
        }
    };
    const auto endRun = [&] {
        for (int i = 0; i < run.size(); ++i) {
            if (use == For::Index || run.size() == 1) {
                found.append(QString::fromUcs4(&run[i], 1));
            }
            if (i + 1 < run.size()) {
                found.append(QString::fromUcs4(&run[i], 2));
            }
        }
        run.clear();
    };

    // Full width letters and half width kana become the ordinary ones. Hangul
    // is put back together afterwards, so a pair is two syllables.
    QString marked;
    const auto apart = text.normalized(QString::NormalizationForm_KD).toUcs4();
    char32_t before = 0;
    for (const uint c : apart) {
        // Accents go, but Hindi's vowels and kana's voicing are marks too, and
        // make a different word.
        const auto script = QChar::script(before);
        const bool keeps = script == QChar::Script_Devanagari || script == QChar::Script_Hiragana || script == QChar::Script_Katakana;
        if (isMark(c) && !keeps) {
            continue;
        }
        marked += QChar::fromUcs4(c);
        if (!isMark(c)) {
            before = c;
        }
    }

    const auto letters = marked.normalized(QString::NormalizationForm_C).toUcs4();
    for (const uint value : letters) {
        char32_t c = QChar::toLower(value);
        if (c == U'\'' || c == 0x2019) {
            continue;
        }
        if (c == 0x0131) {
            c = U'i';
        }
        if (isJoined(c)) {
            endWord();
            run.append(c);
        } else if (QChar::isLetterOrNumber(c) || isMark(c)) {
            endRun();
            word += QChar::fromUcs4(c);
        } else {
            endWord();
            endRun();
        }
    }
    endWord();
    endRun();
    return found;
}

double Words::likeness(const QString &asked, const QString &written)
{
    if (asked == written) {
        return 1;
    }
    const auto shortest = std::min(asked.size(), written.size());
    const auto longest = std::max(asked.size(), written.size());
    if (shortest < 4) {
        return 0;
    }
    qsizetype same = 0;
    while (same < shortest && asked[same] == written[same]) {
        ++same;
    }
    // Still being typed, or the first part of a longer word.
    if (same == asked.size()) {
        return 0.8;
    }
    return same >= 4 && same * 10 >= longest * 7 ? 0.6 : 0;
}
