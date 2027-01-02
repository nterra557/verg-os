#include "onetimecode.h"

#include <QRegularExpression>

QString OneTimeCode::find(const QString &text)
{
    // The number nearest to one of the words phones mark such a text by is
    // the code, not the year, the price or the phone number beside it.
    // In the languages VERGOS speaks. The first half are whole words or
    // their beginnings; the second half are scripts written without spaces,
    // or with endings joined on. The Android app has the same list
    // (Codes.kt).
    static const QRegularExpression words(
        QStringLiteral("\\b(?:code|codes|passcode|otp|m?tan|pin|verification|verify|one[- ]time|2fa|login|sign[- ]in|security"
                       "|c[oó]digo|codice|codi|cod(?:ul)?|k[oó]d(?:u|em|y|unuz|unu|ja|ot|om|it|i)?|koodi\\w{0,2}|kode\\w{0,2}|koden|kodas|kods|mật khẩu|mã|kodea"
                       "|best[aä]tigungscode|sicherheitscode|verifi\\w+|v[eé]rifi\\w+|contrase[nñ]a|senha|parol\\w{0,3}|wachtwoord|hasł\\w{1,3}"
                       "|κωδικ\\w+|код\\w{0,3}|парол\\w{1,3})\\b"
                       "|验证码|驗證碼|校验码|动态码|認証コード|確認コード|コード|パスワード|인증\\s?번호|인증\\s?코드|확인\\s?코드|รหัส|رمز|كود|کد|קוד|कोड|ओटीपी|কোড|குறியீடு"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression numbers(
        QStringLiteral("(?<![\\d+.,:/£$€])(?:\\d{3}[ -]\\d{3}|\\d{4,8})(?![\\d/:]|[.,]\\d|[ -]\\d)"));

    QString best;
    qsizetype bestAway = -1;
    for (auto n = numbers.globalMatch(text); n.hasNext();) {
        const auto number = n.next();
        for (auto w = words.globalMatch(text); w.hasNext();) {
            const auto word = w.next();
            const qsizetype away = word.capturedStart() < number.capturedStart() ? number.capturedStart() - word.capturedEnd()
                                                                                : word.capturedStart() - number.capturedEnd();
            if (bestAway < 0 || away < bestAway) {
                bestAway = away;
                best = number.captured();
            }
        }
    }
    static const QRegularExpression gap(QStringLiteral("[ -]"));
    return best.remove(gap);
}
