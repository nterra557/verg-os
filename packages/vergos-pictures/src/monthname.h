#pragma once

#include <QDate>
#include <QLocale>

// "October 2026" as a heading: the form of the month's name that stands on
// its own, in the order each language writes the two. Qt has no pattern
// letter for that form.
inline QString monthName(const QDate &date, const QLocale &locale = QLocale())
{
    const QString year = QString::number(date.year());
    switch (locale.language()) {
    case QLocale::Chinese:
    case QLocale::Japanese:
        return year + QStringLiteral("年%1月").arg(date.month());
    case QLocale::Korean:
        return year + QStringLiteral("년 %1월").arg(date.month());
    case QLocale::Hungarian:
        return year + QStringLiteral(". ") + locale.standaloneMonthName(date.month());
    default:
        break;
    }
    const QString month = locale.standaloneMonthName(date.month());
    return locale.toUpper(month.left(1)) + month.mid(1) + QLatin1Char(' ') + year;
}
