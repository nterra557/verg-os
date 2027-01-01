// What Add to Calendar reads out of a message.
#include "datefinder.h"

#include <cstdio>

int main()
{
    const QDateTime sent(QDate(2026, 12, 30), QTime(13, 10)); // a Wednesday
    struct {
        const char *text;
        const char *locale;
        const char *expected;
    } cases[] = {
        {"Yes! Corner Cafe at half nine on Saturday?", "en_GB", "2027-01-02 09:30"},
        {"Quarter to eight tomorrow evening", "en_GB", "2026-12-31 19:45"},
        {"Thursday at seven, usual table?", "en_GB", "2026-12-31 19:00"},
        {"Breakfast at seven tomorrow", "en_GB", "2026-12-31 07:00"},
        {"Dinner on Friday at 8?", "en_GB", "2027-01-01 20:00"},
        {"Come over at 3 o'clock on Sunday", "en_GB", "2027-01-03 15:00"},
        {"Half ten at the car park", "en_GB", ""},
        {"I have about 5 of them for Sunday", "en_GB", ""},
        {"Meet at 10 Downing Street on Friday", "en_GB", nullptr},
        {"Tomorrow at 7pm?", "en_GB", "2026-12-31 19:00"},
        {"Dinner Friday 19:30", "en_GB", "2027-01-01 19:30"},
        {"See you on 2 January, 14:00", "en_GB", "2027-01-02 14:00"},
        {"today at 18.30 then", "en_GB", "2026-12-30 18:30"},
        {"Are you still about later?", "en_GB", ""},
        {"Your code is 482913", "en_GB", ""},
        {"It was heaving by eleven last time though", "en_GB", ""},
        {"See you Saturday", "en_GB", ""},
        {"It costs 9.30 on Saturday", "en_GB", nullptr},
        {"Samstag um 10:15 Uhr", "de_DE", "2027-01-02 10:15"},
        {"samedi à 10h30", "fr_FR", "2027-01-02 10:30"},
        {"morgen um 8:00", "de_DE", "2026-12-31 08:00"},
        {"The match was on Saturday at 15:00 back in 1998 02/01/1998", "en_GB", nullptr},
    };
    int failed = 0;
    for (const auto &c : cases) {
        const QDateTime found = DateFinder::find(QString::fromUtf8(c.text), sent, QLocale(QString::fromLatin1(c.locale)));
        const QByteArray got = found.toString(QStringLiteral("yyyy-MM-dd HH:mm")).toLatin1();
        const bool ok = !c.expected || got == c.expected;
        failed += !ok;
        std::printf("%s  %s -> %s\n", ok ? (c.expected ? "ok  " : "seen") : "FAIL", c.text, got.constData());
    }
    std::printf("%d failed\n", failed);
    return failed;
}
