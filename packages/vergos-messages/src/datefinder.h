#pragma once

#include <QDateTime>
#include <QLocale>
#include <QString>

// The day and time a message talks about ("Saturday at 09:30", "tomorrow
// 7pm", "2 January, 14:00"), for Add to Calendar. It wants both a day and a
// clear time, so a chat full of numbers offers nothing. Days are read in
// the locale's language and in English.
namespace DateFinder
{
// Invalid when there is none, or it was before the message was sent.
QDateTime find(const QString &text, const QDateTime &sent, const QLocale &locale);
}
