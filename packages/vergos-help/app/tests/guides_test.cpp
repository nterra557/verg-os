// Goes through every article in every language as the app shows it, and
// fails on Markdown or HTML left in the words, on a link to a guide or a
// heading there isn't, and on a guide that comes out empty. Then the parts
// the guides lean on, one by one.
//
//   GUIDES=<folder of guides> guides-test

#include "guides.h"
#include "guidetext.h"
#include "wordsearch.h"

#include <QDir>
#include <QRegularExpression>
#include <QTest>

using namespace Markdown;

class GuidesTest : public QObject
{
    Q_OBJECT

    static QString root() { return qEnvironmentVariable("GUIDES", Guides::data() + QStringLiteral("/guides")); }

    static void eachRun(const Blocks &blocks, const std::function<void(const Run &)> &see)
    {
        for (const Block &b : blocks) {
            for (const Run &r : b.runs) {
                see(r);
            }
            for (const auto &row : b.rows) {
                for (const Runs &cell : row) {
                    for (const Run &r : cell) {
                        see(r);
                    }
                }
            }
            eachRun(b.children, see);
        }
    }

    // Each line of words as it reads, code and keys left out: markup is only
    // markup where it stands.
    static void eachLine(const Blocks &blocks, const std::function<void(const QString &)> &see)
    {
        const auto line = [](const Runs &runs) {
            QString text;
            for (const Run &r : runs) {
                text += r.code || r.key ? QStringLiteral("\u25a1") : r.text;
            }
            return text;
        };
        for (const Block &b : blocks) {
            // "1. Download" is what a heading or a table says, not a list.
            see(b.kind == Block::Heading ? QStringLiteral("\u25a1") + line(b.runs) : line(b.runs));
            for (const auto &row : b.rows) {
                for (const Runs &cell : row) {
                    see(QStringLiteral("\u25a1") + line(cell));
                }
            }
            eachLine(b.children, see);
        }
    }

    // What is wrong with an article, a line for each.
    static QStringList faults(const Guides &guides, const Blocks &blocks, const QString &article, QStringList &behind)
    {
        QStringList out;
        static const QRegularExpression left(QStringLiteral(
            "\\*\\*|__|~~|`|:::|\\]\\(|</?[A-Za-z][^>]*>|&(?:[a-z]+|#\\d+);|^\\s*#{1,6}\\s|^\\s*\\|.*\\||^\\s*[-*+]\\s|^\\s*\\d+\\.\\s|(?:^|\\s)\\*\\S|\\S\\*(?:\\s|$)|\\{#|className="));
        eachRun(blocks, [&](const Run &r) {
            if (r.href.isEmpty()) {
                return;
            }
            static const QRegularExpression web(QStringLiteral("^(?:https?://(?!help\\.vergos\\.io)|mailto:)"));
            if (web.match(r.href).hasMatch()) {
                return;
            }
            const QString address = r.href.startsWith(u'#') ? article + r.href : r.href;
            const QVariantMap to = guides.address(address);
            const QString target = to.value(QStringLiteral("article")).toString();
            const QString anchor = to.value(QStringLiteral("anchor")).toString();
            if (!to.value(QStringLiteral("known")).toBool()) {
                out << QStringLiteral("no guide at %1").arg(r.href);
            } else if (!anchor.isEmpty() && guides.heading(target, anchor).isEmpty()) {
                // A translation that is behind the English guide may lack the
                // section, and then opens at its top.
                static const Guides english(root(), {QStringLiteral("en")});
                if (english.heading(target, anchor).isEmpty()) {
                    out << QStringLiteral("no heading at %1").arg(r.href);
                } else {
                    behind << QStringLiteral("%1: %2").arg(article, r.href);
                }
            }
        });
        eachLine(blocks, [&](const QString &text) {
            const auto m = left.match(text);
            if (m.hasMatch()) {
                out << QStringLiteral("left over \"%1\" in \"%2\"").arg(m.captured(), text.left(80));
            }
        });
        if (plain(blocks).size() < 80) {
            out << QStringLiteral("hardly any text");
        }
        return out;
    }

private Q_SLOTS:
    void everyArticle_data()
    {
        QTest::addColumn<QString>("language");
        QVERIFY2(QDir(root()).exists(), "GUIDES has to name the folder of guides");
        QTest::newRow("en") << QStringLiteral("en");
        for (const QString &name : QDir(root()).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (!Guides::subjectIds().contains(name)) {
                QTest::newRow(qPrintable(name)) << name;
            }
        }
    }

    void everyArticle()
    {
        QFETCH(QString, language);
        const Guides guides(root(), {language});
        QCOMPARE(guides.language(), language);
        QStringList wrong;
        QStringList behind;
        int count = 0;
        int translated = 0;
        for (const QString &subject : Guides::subjectIds()) {
            const QVariantList list = guides.articles(subject);
            QVERIFY2(!list.isEmpty(), qPrintable(subject));
            for (const QVariant &entry : list) {
                const QString article = entry.toMap().value(QStringLiteral("article")).toString();
                const QVariantMap guide = guides.open(article);
                ++count;
                translated += guides.file(article).folder == language;
                if (guide.value(QStringLiteral("title")).toString().isEmpty() || entry.toMap().value(QStringLiteral("summary")).toString().isEmpty()) {
                    wrong << article + QStringLiteral(": no title or description");
                }
                for (const QString &fault : faults(guides, guide.value(QStringLiteral("content")).value<Blocks>(), article, behind)) {
                    wrong << article + QStringLiteral(": ") + fault;
                }
            }
        }
        // The front page isn't a guide, but it uses the website's parts.
        QFile index(root() + (language == QLatin1String("en") ? QString() : u'/' + language) + QStringLiteral("/index.mdx"));
        if (index.open(QIODevice::ReadOnly)) {
            QString body;
            Markdown::front(QString::fromUtf8(index.readAll()), &body);
            for (const QString &fault : faults(guides, parse(body), QStringLiteral("index"), behind)) {
                wrong << QStringLiteral("index: ") + fault;
            }
        }
        qInfo("%s: %d guides, %d in the language, %d links to sections the translation lacks", qPrintable(language), count, translated, int(behind.size()));
        QVERIFY2(wrong.isEmpty(), qPrintable(u'\n' + wrong.join(u'\n')));
    }

    void addresses_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("article");
        QTest::addColumn<QString>("anchor");
        QTest::addColumn<bool>("known");
        const auto row = [](const char *text, const char *article, const char *anchor, bool known) {
            QTest::newRow(text) << QString::fromUtf8(text) << QString::fromUtf8(article) << QString::fromUtf8(anchor) << known;
        };
        row("using/displays", "using/displays", "", true);
        row("windows-mode/guide/", "windows-mode/guide", "", true);
        row("using/displays#night-light", "using/displays", "night-light", true);
        row("https://help.vergos.example/using/displays/#night-light", "using/displays", "night-light", true);
        row("https://help.vergos.example/using/displays", "using/displays", "", true);
        row("https://help.vergos.example/de/using/displays/", "using/displays", "", true);
        row("https://help.vergos.example/pt-br/using/displays/?x=1#a", "using/displays", "a", true);
        row("http://HELP.vergos.example/zh-cn/using/displays/index.html", "using/displays", "", true);
        row("https://help.vergos.example", "", "", true);
        row("https://help.vergos.example/fr/", "", "", true);
        row("https://help.vergos.example/using/", "using", "", true);
        row("/de/using/displays/#%C3%BC", "using/displays", "ü", true);
        row("https://help.vergos.example.example.com/using/displays/", "", "", false);
        row("https://github.com/vergos/vergos", "", "", false);
        row("using/nothing-like-this", "", "", false);
        row("../../etc/passwd", "", "", false);
        row("using/../../../etc/passwd", "", "", false);
    }

    void addresses()
    {
        QFETCH(QString, text);
        const Guides guides(root(), {QStringLiteral("en")});
        const QVariantMap to = guides.address(text);
        QTEST(to.value(QStringLiteral("article")).toString(), "article");
        QTEST(to.value(QStringLiteral("anchor")).toString(), "anchor");
        QTEST(to.value(QStringLiteral("known")).toBool(), "known");
    }

    void languages()
    {
        const auto folder = [](const QStringList &list) {
            return Guides(root(), list).language();
        };
        QCOMPARE(folder({QStringLiteral("de-DE"), QStringLiteral("de")}), QStringLiteral("de"));
        QCOMPARE(folder({QStringLiteral("pt-BR"), QStringLiteral("pt")}), QStringLiteral("pt-br"));
        QCOMPARE(folder({QStringLiteral("pt-PT")}), QStringLiteral("pt"));
        QCOMPARE(folder({QStringLiteral("zh-Hans-CN")}), QStringLiteral("zh-cn"));
        QCOMPARE(folder({QStringLiteral("zh-HK")}), QStringLiteral("zh-tw"));
        QCOMPARE(folder({QStringLiteral("nb-NO"), QStringLiteral("nb")}), QStringLiteral("en"));
        QCOMPARE(folder({QStringLiteral("en-GB"), QStringLiteral("de")}), QStringLiteral("en"));
        QCOMPARE(folder({QStringLiteral("nb-NO"), QStringLiteral("sv-SE")}), QStringLiteral("sv"));
    }

    // An English section address opens the same section of a translation.
    void translatedSection()
    {
        const Guides german(root(), {QStringLiteral("de")});
        QCOMPARE(german.file(QStringLiteral("windows-mode/guide")).folder, QStringLiteral("de"));
        const QString there = german.heading(QStringLiteral("windows-mode/guide"), QStringLiteral("your-files"));
        QVERIFY(!there.isEmpty());
        QCOMPARE(there, QStringLiteral("ihre-dateien"));
    }

    void markup()
    {
        const Blocks b = parse(QStringLiteral("One **bold `x**y`** and [a **link**](/using/displays/#a).\n\n"
                                              "1. First\n\n   More of it.\n   - Inside\n2. Second\n\n"
                                              "| A | B |\n| --- | --- |\n| `a|b` | <kbd>Ctrl</kbd> + <kbd>C</kbd> |\n\n"
                                              ":::tip[Try it]\nText\n\n- point\n:::\n\n"
                                              "```sh\nls **x**\n```\n"));
        QCOMPARE(b.size(), 8);
        QCOMPARE(plain(b.at(0).runs), QStringLiteral("One bold x**y and a link."));
        QCOMPARE(b.at(1).kind, Block::Item);
        QCOMPARE(b.at(1).number, 1);
        QCOMPARE(b.at(2).kind, Block::Paragraph);
        QCOMPARE(b.at(2).level, 1);
        QCOMPARE(b.at(3).level, 2);
        QCOMPARE(b.at(4).number, 2);
        QCOMPARE(b.at(4).list, b.at(1).list);
        QCOMPARE(b.at(5).rows.size(), 2);
        QCOMPARE(plain(b.at(5).rows.at(1).at(0)), QStringLiteral("a|b"));
        QVERIFY(b.at(5).rows.at(1).at(1).at(0).key);
        QCOMPARE(b.at(6).kind, Block::Aside);
        QCOMPARE(b.at(6).aside, QStringLiteral("tip"));
        QCOMPARE(b.at(6).children.size(), 2);
        QCOMPARE(b.at(7).code, QStringLiteral("ls **x**"));
    }

    // The website draws these; no guide uses them yet.
    void components()
    {
        const Blocks b = parse(QStringLiteral("import { Steps } from 'x';\n\n<Steps>\n\n1. One\n2. Two\n\n</Steps>\n\n"
                                              "<Tabs>\n<TabItem label=\"Phone\">\n\nText\n\n</TabItem>\n</Tabs>\n\n"
                                              "<Card title=\"Title\" icon=\"star\">\n\tInside\n</Card>\n\n![A picture](x.png)\n"));
        QStringList kinds;
        for (const Block &x : b) {
            kinds << QString::number(x.kind) + plain(x.runs);
        }
        QCOMPARE(kinds, (QStringList{QStringLiteral("2One"), QStringLiteral("2Two"), QStringLiteral("1Phone"), QStringLiteral("1Text"), QStringLiteral("5Title"),
                                     QStringLiteral("1A picture")}));
    }

    void words()
    {
        const Guides english(root(), {QStringLiteral("en")});
        WordSearch search(&english);
        const auto best = [&](const char *question) {
            const QVariantMap a = search.find(QString::fromUtf8(question));
            return a.value(QStringLiteral("results")).toList().value(0).toMap().value(QStringLiteral("id")).toString();
        };
        QCOMPARE(best("night light"), QStringLiteral("using/displays#night-light"));
        QStringList first;
        for (const QVariant &r : search.find(QStringLiteral("how do i sign a pdf"), 3).value(QStringLiteral("results")).toList()) {
            first << r.toMap().value(QStringLiteral("id")).toString();
        }
        QVERIFY2(first.contains(QStringLiteral("apps/pdf#signing")), qPrintable(first.join(u' ')));
        QCOMPARE(best("clipboard history"), QStringLiteral("using/emoji-and-clipboard#clipboard-history"));
        QCOMPARE(search.find(QStringLiteral("zzz qqqq")).value(QStringLiteral("level")).toString(), QStringLiteral("none"));
        const Guides japanese(root(), {QStringLiteral("ja")});
        WordSearch other(&japanese);
        QVERIFY(!other.find(QStringLiteral("スクリーンショット")).value(QStringLiteral("results")).toList().isEmpty());
    }
};

QTEST_GUILESS_MAIN(GuidesTest)
#include "guides_test.moc"
