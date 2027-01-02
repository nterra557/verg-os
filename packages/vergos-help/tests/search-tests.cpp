#include "engine.h"
#include "ranking.h"
#include "tokenizer.h"
#include "vectors.h"
#include "words.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

class SearchTests : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // The reference is Hugging Face's own tokenizers library (its JavaScript
    // build, 0.3.0) with the model's settings.
    void tokenizerMatchesTheReference()
    {
        Tokenizer tokenizer;
        QVERIFY(tokenizer.load(QStringLiteral(VOCABULARY)));
        QFile file(QStringLiteral(REFERENCE));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonArray all = QJsonDocument::fromJson(file.readAll()).array();
        QVERIFY(all.size() >= 200);
        int wrong = 0;
        for (const auto &value : all) {
            const QString text = value[QLatin1String("text")].toString();
            QStringList expected;
            for (const auto &piece : value[QLatin1String("pieces")].toArray()) {
                expected.append(piece.toString());
            }
            const QStringList got = tokenizer.pieces(text);
            if (got != expected) {
                ++wrong;
                qWarning().noquote() << text << "\n  expected" << expected.join(u' ') << "\n  got     " << got.join(u' ');
            }
        }
        QCOMPARE(wrong, 0);
    }

    void encodingIsFramedAndCut()
    {
        Tokenizer tokenizer;
        QVERIFY(tokenizer.load(QStringLiteral(VOCABULARY)));
        QCOMPARE(tokenizer.encode(QStringLiteral("hello world"), 64), (QVector<qint64>{101, 7592, 2088, 102}));
        QCOMPARE(tokenizer.encode(QString(), 64), (QVector<qint64>{101, 102}));
        const auto cut = tokenizer.encode(QStringLiteral("one two three four five six"), 5);
        QCOMPARE(cut.size(), 5);
        QCOMPARE(cut.last(), 102);
    }

    void words_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<bool>("english");
        QTest::addColumn<QStringList>("expected");
        QTest::newRow("plurals") << QStringLiteral("Two Monitors, less glass") << true << QStringList{"two", "monitor", "less", "glass"};
        QTest::newRow("apostrophe") << QStringLiteral("won’t won't") << true << QStringList{"wont", "wont"};
        QTest::newRow("accents") << QStringLiteral("Écran allumé") << false << QStringList{"ecran", "allume"};
        QTest::newRow("turkish") << QStringLiteral("ışık") << false << QStringList{"isik"};
        QTest::newRow("hindi") << QStringLiteral("फ़ाइल हटाएँ") << false << QStringList{QStringLiteral("फ़ाइल"), QStringLiteral("हटाएँ")};
        QTest::newRow("japanese") << QStringLiteral("画面を") << false << QStringList{QStringLiteral("画面"), QStringLiteral("面を")};
        QTest::newRow("voiced") << QStringLiteral("がか") << false << QStringList{QStringLiteral("がか")};
        QTest::newRow("korean") << QStringLiteral("화면 밝기") << false << QStringList{QStringLiteral("화면"), QStringLiteral("밝기")};
        QTest::newRow("one") << QStringLiteral("音") << false << QStringList{QStringLiteral("音")};
        QTest::newRow("mixed") << QStringLiteral("U盘启动") << false << QStringList{"u", QStringLiteral("盘启"), QStringLiteral("启动")};
    }
    void words()
    {
        QFETCH(QString, text);
        QFETCH(bool, english);
        QFETCH(QStringList, expected);
        for (QString &word : expected) {
            word = word.normalized(QString::NormalizationForm_C);
        }
        QCOMPARE(Words::split(text, english, Words::For::Question), expected);
    }

    void otherEndingsCountForLess()
    {
        const auto like = [](const char *a, const char *b) { return Words::likeness(QString::fromUtf8(a), QString::fromUtf8(b)); };
        QCOMPARE(like("экран", "экран"), 1.0);
        QVERIFY(like("экрана", "экраном") > 0);
        QVERIFY(like("druck", "drucker") > like("drucken", "drucker"));
        QCOMPARE(like("haus", "maus"), 0.0);
        QCOMPARE(like("a", "aber"), 0.0);
    }

    void scoreIsVectorPlusAFifthOfTheWords()
    {
        QCOMPARE(Ranking::score(0.5, 1, false, false), 0.7);
        QCOMPARE(Ranking::score(0.5, 0.5, false, false), 0.6);
        QVERIFY(Ranking::score(0.5, 0.5, true, false) < 0.6);
        QVERIFY(Ranking::rarity(600, 3) > Ranking::rarity(600, 100));
        QVERIFY(Ranking::rarity(600, 600) < 0.01);
    }

    void levels()
    {
        QCOMPARE(Ranking::name(Ranking::level(Tuning::Sure, true)), QStringLiteral("sure"));
        QCOMPARE(Ranking::name(Ranking::level(Tuning::Maybe, true)), QStringLiteral("maybe"));
        QCOMPARE(Ranking::name(Ranking::level(Tuning::Maybe - 0.01, true)), QStringLiteral("none"));
        QCOMPARE(Ranking::name(Ranking::level(1, false)), QStringLiteral("maybe"));
    }

    void oneNameOnce()
    {
        const QStringList names{"night light", "sound", "Night light", "files"};
        const auto best = Ranking::grouped({{0, 0.5}, {1, 0.4}, {2, 0.9}, {3, 0.1}}, [&](int i) { return names[i]; }, 2);
        QCOMPARE(best.size(), 2);
        QCOMPARE(best[0].topic, 2);
        QCOMPARE(best[1].topic, 1);
    }

    void pointersGiveWay()
    {
        const auto to = [](int i) { return i == 0 ? 1 : -1; };
        QVector<Ranked> close{{0, 0.9}, {1, 0.5}};
        Ranking::follow(close, to, true);
        QCOMPARE(close.size(), 1);
        QCOMPARE(close[0].topic, 1);
        QCOMPARE(close[0].score, 0.9);
        QVector<Ranked> far{{0, 0.9}, {1, 0.1}};
        Ranking::follow(far, to, true);
        QCOMPARE(far.size(), 2);
    }

    void vectorsSurviveTheirFile()
    {
        QTemporaryDir folder;
        const QString path = folder.filePath(QStringLiteral("v.bin"));
        QVector<float> a(384, 0), b(384, 0);
        a[0] = 1;
        b[1] = 0.6f;
        b[2] = -0.8f;
        const QStringList ids{"one", "two", "three"};
        QVERIFY(Vectors::write(path, ids, {{0}, {1, 2}}, {a, b}));
        Vectors vectors;
        QVERIFY(vectors.open(path, ids));
        const auto near = vectors.nearest(b);
        QVERIFY(std::abs(near[0]) < 0.01);
        QVERIFY(std::abs(near[1] - 1) < 0.01);
        QCOMPARE(near[1], near[2]);
        Vectors other;
        QVERIFY(!other.open(path, {"one", "two", "four"}));
    }

    void agreementBeatsOneLuckyPhrasing()
    {
        QTemporaryDir folder;
        const QString path = folder.filePath(QStringLiteral("v.bin"));
        const auto leaning = [](float alike) {
            QVector<float> v(384, 0);
            v[0] = alike;
            v[1] = std::sqrt(1 - alike * alike);
            return v;
        };
        QVector<QVector<float>> all{leaning(0.8f)};
        QVector<QVector<int>> of{{0}};
        for (int i = 0; i < 6; ++i) {
            all.append(leaning(i == 3 ? 0.1f : 0.0f));
            of.append(QVector<int>{0});
        }
        for (int i = 0; i < 6; ++i) {
            all.append(leaning(0.7f));
            of.append(QVector<int>{1});
        }
        const QStringList ids{"lucky", "agreed"};
        QVERIFY(Vectors::write(path, ids, of, all));
        Vectors vectors;
        QVERIFY(vectors.open(path, ids));
        const auto near = vectors.nearest(leaning(1));
        QVERIFY(std::abs(near[0] - (0.4 * 0.8 + 0.6 * 0.9 / 5)) < 0.01);
        QVERIFY(std::abs(near[1] - 0.7) < 0.01);
        QVERIFY(Ranking::score(0.5, 0, false, true) > Ranking::score(0.5, 0, false, false));
    }

    void languages()
    {
        QCOMPARE(Engine::folderFor(QStringLiteral("en_GB.UTF-8")), QStringLiteral("en"));
        QCOMPARE(Engine::folderFor(QString()), QStringLiteral("en"));
        QCOMPARE(Engine::folderFor(QStringLiteral("de_AT")), QStringLiteral("de"));
        QCOMPARE(Engine::folderFor(QStringLiteral("pt_BR")), QStringLiteral("pt-br"));
        QCOMPARE(Engine::folderFor(QStringLiteral("pt_PT@euro")), QStringLiteral("pt"));
        QCOMPARE(Engine::folderFor(QStringLiteral("zh_HK")), QStringLiteral("zh-tw"));
        QCOMPARE(Engine::folderFor(QStringLiteral("zh_CN")), QStringLiteral("zh-cn"));
    }
};

QTEST_APPLESS_MAIN(SearchTests)
#include "search-tests.moc"
