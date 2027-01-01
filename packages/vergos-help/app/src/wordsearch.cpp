#include "wordsearch.h"

#include <QFile>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace
{
// Written without spaces between words, so pairs of letters stand in for them.
bool unspaced(char32_t c)
{
    switch (QChar::script(c)) {
    case QChar::Script_Han:
    case QChar::Script_Hiragana:
    case QChar::Script_Katakana:
    case QChar::Script_Thai:
        return true;
    default:
        return false;
    }
}
}

WordSearch::WordSearch(const Guides *guides, QObject *parent)
    : QObject(parent)
    , m_guides(guides)
{
    m_forget.setSingleShot(true);
    m_forget.setInterval(60000);
    connect(&m_forget, &QTimer::timeout, this, [this] {
        m_topics = {};
    });
}

QStringList WordSearch::words(const QString &text)
{
    QStringList out;
    QString word;
    QString run;
    const auto endWord = [&] {
        if (!word.isEmpty()) {
            out << word;
            word.clear();
        }
    };
    const auto endRun = [&] {
        if (run.size() == 1) {
            out << run;
        }
        for (qsizetype i = 0; i + 1 < run.size(); ++i) {
            out << run.mid(i, 2);
        }
        run.clear();
    };
    // Decomposed, so an accent someone leaves out doesn't matter.
    const QString plain = text.toLower().normalized(QString::NormalizationForm_KD);
    for (const QChar c : plain) {
        if (c.category() == QChar::Mark_NonSpacing) {
            continue;
        }
        if (unspaced(c.unicode())) {
            endWord();
            run += c;
        } else if (c.isLetterOrNumber() || c.isMark()) {
            endRun();
            word += c;
        } else if (c != u'\'' && c != u'\u2019') {
            endRun();
            endWord();
        }
    }
    endRun();
    endWord();
    return out;
}

void WordSearch::read()
{
    if (!m_topics.isEmpty()) {
        return;
    }
    for (const QString &subject : Guides::subjectIds()) {
        for (const QString &article : m_guides->names(subject)) {
            QFile file(m_guides->file(article).path);
            if (!file.open(QIODevice::ReadOnly)) {
                continue;
            }
            QString body;
            const Markdown::Front front = Markdown::front(QString::fromUtf8(file.readAll()), &body);
            Topic topic{article, {}, front.title, front.title, words(front.title), {}};
            for (const QString &w : words(front.description)) {
                ++topic.words[w];
            }
            const auto keep = [&] {
                for (const QString &w : std::as_const(topic.titleWords)) {
                    ++topic.words[w];
                }
                m_topics << topic;
            };
            const Markdown::Blocks blocks = Markdown::parse(body);
            for (const Markdown::Block &b : blocks) {
                if (b.kind == Markdown::Block::Heading && b.level == 2) {
                    keep();
                    const QString title = Markdown::plain(b.runs);
                    topic = Topic{article, b.anchor, title, front.title, words(title), {}};
                    for (const QString &w : words(front.title)) {
                        ++topic.words[w];
                    }
                    continue;
                }
                for (const QString &w : words(Markdown::plain(Markdown::Blocks{b}))) {
                    ++topic.words[w];
                }
            }
            keep();
        }
    }
}

QVariantMap WordSearch::find(const QString &question, int limit)
{
    read();
    m_forget.start();

    const QStringList asked = words(question);
    // Words of asking rather than of what is asked about. The guides say
    // "you", so "I" would otherwise look like a rare word and a good match.
    static const QSet<QString> asking = [] {
        const QStringList list = QStringLiteral("a an and are at can cant do does dont for from get have how i in is it me my of on or our the this to use want what when where which why will with you your").split(u' ');
        return QSet<QString>(list.begin(), list.end());
    }();
    QSet<QString> wanted(asked.begin(), asked.end());
    if (!(wanted - asking).isEmpty()) {
        wanted -= asking;
    }
    // The rarer a word is, the more it says about what is wanted. A word
    // counts where the guide has it, or one that starts with it or is its
    // start ("backup", "backups").
    struct Hit {
        const Topic *topic;
        double score = 0;
    };
    QList<Hit> hits;
    for (const Topic &t : std::as_const(m_topics)) {
        hits << Hit{&t};
    }
    double most = 0;
    const auto near = [](const QString &a, const QString &b) {
        const qsizetype least = qMin(a.size(), b.size());
        return least >= 4 && qAbs(a.size() - b.size()) <= 3 && a.left(least) == b.left(least);
    };
    for (const QString &word : wanted) {
        QList<double> strength(hits.size(), 0);
        int having = 0;
        for (qsizetype i = 0; i < hits.size(); ++i) {
            const Topic &t = *hits.at(i).topic;
            double s = 0;
            if (t.words.contains(word)) {
                s = 0.7 + 0.1 * qMin(3, t.words.value(word));
            } else {
                for (auto it = t.words.cbegin(); it != t.words.cend(); ++it) {
                    if (near(it.key(), word)) {
                        s = 0.7;
                        break;
                    }
                }
            }
            for (const QString &w : t.titleWords) {
                if (w == word || near(w, word)) {
                    s += 0.8;
                    break;
                }
            }
            strength[i] = s;
            having += s > 0;
        }
        // Squared, or common words outweigh the one the question is about.
        const double rarity = std::pow(std::log(1.0 + double(hits.size()) / (1 + having)), 2);
        most += rarity;
        for (qsizetype i = 0; i < hits.size(); ++i) {
            hits[i].score += rarity * strength.at(i);
        }
    }
    // Of two that match alike, the one whose title says little else.
    for (Hit &h : hits) {
        const auto said = std::count_if(h.topic->titleWords.cbegin(), h.topic->titleWords.cend(), [&](const QString &w) {
            return std::any_of(wanted.cbegin(), wanted.cend(), [&](const QString &word) {
                return w == word || near(w, word);
            });
        });
        h.score += most * 0.3 * said / qMax(qsizetype(1), h.topic->titleWords.size());
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        return a.score > b.score;
    });

    QVariantList results;
    QSet<QString> seen;
    for (const Hit &h : std::as_const(hits)) {
        // Half the question's weight, or it only shares its small words.
        if (results.size() >= limit || most <= 0 || h.score < most * 0.5) {
            break;
        }
        const QString name = h.topic->title.toLower();
        if (seen.contains(name)) {
            continue;
        }
        seen.insert(name);
        results << QVariantMap{{QStringLiteral("id"), h.topic->article + (h.topic->anchor.isEmpty() ? QString() : u'#' + h.topic->anchor)},
                               {QStringLiteral("kind"), QStringLiteral("guide")},
                               {QStringLiteral("title"), h.topic->title},
                               {QStringLiteral("where"), h.topic->anchor.isEmpty() ? QString() : h.topic->articleTitle},
                               {QStringLiteral("article"), h.topic->article},
                               {QStringLiteral("anchor"), h.topic->anchor},
                               {QStringLiteral("score"), h.score / most}};
    }
    return {{QStringLiteral("level"), results.isEmpty() ? QStringLiteral("none") : QStringLiteral("maybe")}, {QStringLiteral("results"), results}};
}
