#include "datefinder.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace
{
constexpr auto Flags = QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption;

// As people write it in English: half nine, quarter past two, at seven, 8
// o'clock. Half nine is 9:30. Without a morning or an evening said, one to
// seven is after noon.
QTime spokenTimeIn(const QString &text, QString *rest)
{
    static const QStringList hours = {u"one"_s, u"two"_s, u"three"_s, u"four"_s, u"five"_s, u"six"_s, u"seven"_s, u"eight"_s, u"nine"_s, u"ten"_s, u"eleven"_s, u"twelve"_s};
    static const QRegularExpression spoken(u"(?<![\\p{L}\\d])(?:(half|quarter|ten|twenty|five) (past |to )?|(at |by |around ))("_s + hours.join(u'|')
                                               + u"|1[0-2]|[1-9])(?: ?o'?clock)?(?![\\p{L}\\d:./%-]|\\.\\d)"_s,
                                           Flags);
    static const QRegularExpression late(u"(?<!\\p{L})(evening|tonight|night|dinner|afternoon|supper|drinks)(?!\\p{L})"_s, Flags);
    static const QRegularExpression morning(u"(?<!\\p{L})(morning|breakfast|early|dawn)(?!\\p{L})"_s, Flags);
    QRegularExpressionMatchIterator all = spoken.globalMatch(text);
    while (all.hasNext()) {
        const QRegularExpressionMatch m = all.next();
        const QString part = m.captured(1).toLower();
        const QString way = m.captured(2).trimmed().toLower();
        if (!part.isEmpty() && way.isEmpty() && part != "half"_L1) {
            continue;
        }
        const qsizetype word = hours.indexOf(m.captured(4).toLower());
        int hour = word >= 0 ? int(word) + 1 : m.captured(4).toInt();
        int minutes = part == "half"_L1 ? 30 : part == "quarter"_L1 ? 15 : part == "ten"_L1 ? 10 : part == "twenty"_L1 ? 20 : part == "five"_L1 ? 5 : 0;
        const bool early = morning.match(text).hasMatch();
        if ((hour < 8 && !early) || (hour < 12 && late.match(text).hasMatch())) {
            hour += 12;
        }
        *rest = text;
        rest->replace(m.capturedStart(), m.capturedLength(), u" "_s);
        return QTime(hour, 0).addSecs((way == "to"_L1 ? -60 : 60) * minutes);
    }
    return {};
}

QTime timeIn(const QString &text, QString *rest)
{
    // 24 hour or with am and pm: 09:30, 9.30pm, 7 pm, 14h30, 14 Uhr.
    static const QRegularExpression clock(
        uR"((?<![\d:./£$€])(?:(\d{1,2})[:.h](\d{2})(?:\s?(am|pm|a\.m\.|p\.m\.))?|(\d{1,2})\s?(am|pm|a\.m\.|p\.m\.)|(\d{1,2})\s?(?:uhr|h))(?![\d:.]*\d|\p{L}))"_s, Flags);
    QRegularExpressionMatchIterator all = clock.globalMatch(text);
    while (all.hasNext()) {
        const QRegularExpressionMatch m = all.next();
        int hour = (m.captured(1) + m.captured(4) + m.captured(6)).toInt();
        const int minute = m.captured(2).toInt();
        const QString half = (m.captured(3) + m.captured(5)).toLower();
        if (!half.isEmpty()) {
            if (hour < 1 || hour > 12) {
                continue;
            }
            hour = hour % 12 + (half.startsWith(u'p') ? 12 : 0);
        }
        const QTime time(hour, minute);
        if (time.isValid()) {
            // Not read again as a date: "2.30pm 3 January".
            *rest = text;
            rest->replace(m.capturedStart(), m.capturedLength(), u" "_s);
            return time;
        }
    }
    return spokenTimeIn(text, rest);
}

bool hasWord(const QString &text, const QString &word)
{
    if (word.size() < 2) {
        return false;
    }
    const bool spaced = word.at(0).script() != QChar::Script_Han && word.at(0).script() != QChar::Script_Hangul && word.at(0).script() != QChar::Script_Thai;
    const QString pattern = QRegularExpression::escape(word);
    return QRegularExpression(spaced ? u"(?<!\\p{L})"_s + pattern + u"(?!\\p{L})"_s : pattern, Flags).match(text).hasMatch();
}

bool hasAny(const QString &text, const QStringList &words)
{
    return std::any_of(words.cbegin(), words.cend(), [&](const QString &word) {
        return hasWord(text, word);
    });
}

QDate dayIn(const QString &text, const QDateTime &sent, const QLocale &locale)
{
    const QDate today = sent.date();
    const QList<QLocale> languages = {locale, QLocale(QLocale::English, QLocale::UnitedKingdom)};
    // A day and a month: "2 January", "January 2nd", "2. Januar", "2 de enero".
    for (const QLocale &language : languages) {
        for (int month = 1; month <= 12; ++month) {
            const QStringList names = {language.monthName(month), language.standaloneMonthName(month), language.monthName(month, QLocale::ShortFormat)};
            for (const QString &full : names) {
                const QString name = full.endsWith(u'.') ? full.chopped(1) : full;
                if (name.size() < 3 || name.at(0).isDigit()) {
                    continue;
                }
                const QString word = QRegularExpression::escape(name);
                const QRegularExpression day(u"(?<!\\d)(\\d{1,2})(?:st|nd|rd|th|\\.|er)?\\s(?:of\\s|de\\s)?"_s + word + u"(?!\\p{L})|(?<!\\p{L})"_s + word
                                                 + u"\\.?\\s(\\d{1,2})(?:st|nd|rd|th)?(?!\\d)"_s,
                                             Flags);
                const QRegularExpressionMatch m = day.match(text);
                if (!m.hasMatch()) {
                    continue;
                }
                QDate date(today.year(), month, (m.captured(1) + m.captured(2)).toInt());
                if (date.isValid() && date < today) {
                    date = date.addYears(1);
                }
                if (date.isValid()) {
                    return date;
                }
            }
        }
    }
    static const QRegularExpression numbers(u"(?<![\\d/.])(\\d{1,2})/(\\d{1,2})(?:/\\d{2,4})?(?![\\d/])"_s);
    if (const QRegularExpressionMatch m = numbers.match(text); m.hasMatch()) {
        // 1/2 is the first of February, but not in the US.
        const QString order = locale.dateFormat(QLocale::ShortFormat);
        const bool monthFirst = order.indexOf(u'M') < order.indexOf(u'd');
        QDate date(today.year(), m.captured(monthFirst ? 1 : 2).toInt(), m.captured(monthFirst ? 2 : 1).toInt());
        if (date.isValid() && date < today) {
            date = date.addYears(1);
        }
        if (date.isValid()) {
            return date;
        }
    }
    // "Morgen" is also a German morning, but with a time it is tomorrow.
    static const QStringList tomorrow = {u"tomorrow"_s, u"tmrw"_s, u"demain"_s, u"morgen"_s, u"mañana"_s, u"domani"_s, u"amanhã"_s, u"jutro"_s, u"zítra"_s, u"zajtra"_s,
                                         u"holnap"_s, u"mâine"_s, u"завтра"_s, u"утре"_s, u"сутра"_s, u"sutra"_s, u"imorgon"_s, u"i morgon"_s, u"i morgen"_s, u"huomenna"_s,
                                         u"yarın"_s, u"αύριο"_s, u"demà"_s, u"rytoj"_s, u"rīt"_s, u"homme"_s, u"besok"_s, u"esok"_s, u"bukas"_s, u"ngày mai"_s,
                                         u"明天"_s, u"明日"_s, u"내일"_s, u"غدا"_s, u"พรุ่งนี้"_s, u"कल"_s};
    static const QStringList now = {u"today"_s, u"tonight"_s, u"this evening"_s, u"this afternoon"_s, u"aujourd'hui"_s, u"ce soir"_s, u"heute"_s, u"vandaag"_s, u"vanavond"_s,
                                    u"hoy"_s, u"esta noche"_s, u"oggi"_s, u"stasera"_s, u"hoje"_s, u"dziś"_s, u"dzisiaj"_s, u"dnes"_s, u"ma este"_s, u"astăzi"_s, u"сегодня"_s,
                                    u"сьогодні"_s, u"днес"_s, u"danas"_s, u"idag"_s, u"i dag"_s, u"tänään"_s, u"bugün"_s, u"σήμερα"_s, u"avui"_s, u"hari ini"_s, u"ngayon"_s,
                                    u"hôm nay"_s, u"今天"_s, u"今日"_s, u"오늘"_s, u"اليوم"_s, u"วันนี้"_s, u"आज"_s};
    if (hasAny(text, tomorrow)) {
        return today.addDays(1);
    }
    if (hasAny(text, now)) {
        return today;
    }
    for (const QLocale &language : languages) {
        for (int day = 1; day <= 7; ++day) {
            QStringList names = {language.dayName(day), language.standaloneDayName(day)};
            if (language.language() == QLocale::English) {
                names.append(language.dayName(day, QLocale::ShortFormat));
            }
            if (hasAny(text, names)) {
                const int ahead = (day - today.dayOfWeek() + 7) % 7;
                return today.addDays(ahead == 0 ? 7 : ahead);
            }
        }
    }
    return {};
}
}

QDateTime DateFinder::find(const QString &text, const QDateTime &sent, const QLocale &locale)
{
    if (text.size() > 2000) {
        return {};
    }
    QString rest;
    const QTime time = timeIn(text, &rest);
    if (!time.isValid()) {
        return {};
    }
    const QDate day = dayIn(rest, sent, locale);
    const QDateTime when(day, time);
    return day.isValid() && when > sent ? when : QDateTime();
}
