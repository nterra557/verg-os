#pragma once

#include <QRegularExpression>
#include <QString>

// What Mail works out from a message's markup before it is shown.
namespace MailMarkup
{
// litehtml knows the words bold and normal, but reads the numbers 600 and
// 700, which most senders write, as normal. Only inside tags and style
// sheets, so a message that talks about CSS keeps its words.
inline QString boldWeights(const QString &html)
{
    static const QRegularExpression markup(QStringLiteral(R"(<style\b.*?</style\s*>|<[a-z](?:"[^"]*"|'[^']*'|[^'">])*>)"),
                                           QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression weight(QStringLiteral(R"((\bfont-weight\s*:\s*|\bfont\s*:[^;"'{}<>]*?(?<![\w.#-]))[67]00(?![\w.%]))"),
                                           QRegularExpression::CaseInsensitiveOption);
    QString out;
    qsizetype copied = 0;
    for (auto it = markup.globalMatch(html); it.hasNext();) {
        const auto m = it.next();
        QString piece = m.captured(0);
        if (!piece.contains(QLatin1String("00"))) {
            continue;
        }
        piece.replace(weight, QStringLiteral("\\1bold"));
        out += QStringView(html).mid(copied, m.capturedStart() - copied);
        out += piece;
        copied = m.capturedEnd();
    }
    out += QStringView(html).mid(copied);
    return out;
}

// Where a long word in preformatted text may go on to the next line. A
// private character, taken out again before anything is drawn or copied.
inline constexpr QChar breakMark{0xf8f0};

// litehtml only starts a new line between words, so in <pre> a word longer
// than the pane (a path, a key) would still run off its edge. Those get
// marks: after punctuation where there is some, else every 16 letters.
inline QString breakLongWords(const QString &html)
{
    static const QRegularExpression block(QStringLiteral(R"(<pre\b(?:"[^"]*"|'[^']*'|[^'">])*>(.*?)</pre\s*>)"),
                                          QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    // A tag or comment, or a word long enough to matter.
    static const QRegularExpression piece(QStringLiteral(R"(<!--.*?-->|</?[a-z](?:"[^"]*"|'[^']*'|[^'">])*>|(?:&[#\w]+;|[^\s<]){25,})"),
                                          QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression letter(QStringLiteral("&[#\\w]+;|."));
    if (!html.contains(QLatin1String("<pre"), Qt::CaseInsensitive)) {
        return html;
    }
    QString out;
    qsizetype copied = 0;
    for (auto it = block.globalMatch(html); it.hasNext();) {
        const auto pre = it.next();
        const QString inside = pre.captured(1);
        out += QStringView(html).mid(copied, pre.capturedStart(1) - copied);
        copied = pre.capturedEnd(1);
        qsizetype done = 0;
        for (auto words = piece.globalMatch(inside); words.hasNext();) {
            const auto word = words.next();
            out += QStringView(inside).mid(done, word.capturedStart() - done);
            done = word.capturedEnd();
            if (word.captured(0).startsWith(QLatin1Char('<'))) {
                out += word.captured(0);
                continue;
            }
            int since = 0;
            for (auto letters = letter.globalMatch(word.captured(0)); letters.hasNext();) {
                const auto l = letters.next();
                out += l.captured(0);
                ++since;
                const bool pause = since >= 4 && l.capturedLength() == 1 && QStringLiteral("/.,:;=?_-").contains(l.captured(0));
                if (letters.hasNext() && (pause || since >= 16)) {
                    out += breakMark;
                    since = 0;
                }
            }
        }
        out += QStringView(inside).mid(done);
    }
    out += QStringView(html).mid(copied);
    return out;
}

// An address as it is written in HTML, as the address itself.
inline QString address(QString written)
{
    return written.replace(QLatin1String("&amp;"), QLatin1String("&"), Qt::CaseInsensitive);
}

// What gives a web picture away as a tracker: one or two pixels in size,
// hidden, or an address shaped like the open-tracking services'. A logo's
// line-height or min-height of 0 is neither its width nor its height.
inline bool trackerTag(const QString &tag, const QString &url)
{
    static const QRegularExpression tiny(QStringLiteral(R"(\s(width|height)\s*=\s*["']?[0-2](px)?["'\s>/])"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tinyStyle(QStringLiteral(R"((?<![\w-])(width|height)\s*:\s*[0-2]px|display\s*:\s*none|visibility\s*:\s*hidden)"),
                                              QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression trackUrl(QStringLiteral(R"((/open(\.gif|\.php|\.aspx)?(\?|/|$)|/track(ing)?/|/pixel|/beacon|/wf/open|/e/o/|/o\.gif|mailtrack|list-manage\.com/track|/emimp/|/imp\?))"),
                                             QRegularExpression::CaseInsensitiveOption);
    return tiny.match(tag).hasMatch() || tinyStyle.match(tag).hasMatch() || trackUrl.match(url).hasMatch();
}
}
