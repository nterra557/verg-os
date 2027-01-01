#include "commandsource.h"

#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class CommandSourceTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void answers()
    {
        CommandSource source;
        QSignalSpy spy(&source, &CommandSource::newData);
        source.connectSource(QStringLiteral("echo hello; echo bad >&2; exit 3 #1"));
        QVERIFY(spy.wait());
        const QVariantMap data = spy.at(0).at(1).toMap();
        QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("echo hello; echo bad >&2; exit 3 #1"));
        QCOMPARE(data.value(QStringLiteral("stdout")).toString(), QStringLiteral("hello\n"));
        QCOMPARE(data.value(QStringLiteral("stderr")).toString(), QStringLiteral("bad\n"));
        QCOMPARE(data.value(QStringLiteral("exit code")).toInt(), 3);
    }

    void keepsNothingAfterwards()
    {
        CommandSource source;
        int answers = 0;
        connect(&source, &CommandSource::newData, &source, [&](const QString &name) {
            source.disconnectSource(name);
            if (++answers < 50) {
                source.connectSource(QStringLiteral("true #%1").arg(answers));
            }
        });
        source.connectSource(QStringLiteral("true #0"));
        QTRY_COMPARE(answers, 50);
        QVERIFY(source.connectedSources().isEmpty());
        QCOMPARE(CommandSource::runningCount(), 0);
        QTRY_VERIFY(source.findChildren<QObject *>().size() <= 1);
    }

    void sameCommandRunsAgain()
    {
        CommandSource source;
        QSignalSpy spy(&source, &CommandSource::newData);
        for (int i = 1; i <= 3; ++i) {
            source.connectSource(QStringLiteral("echo again"));
            QTRY_COMPARE(spy.size(), i);
            source.disconnectSource(QStringLiteral("echo again"));
        }
    }

    void lettingGoEndsTheCommand()
    {
        QTemporaryDir dir;
        const QString mark = dir.filePath(QStringLiteral("mark"));
        CommandSource source;
        QSignalSpy spy(&source, &CommandSource::newData);
        const QString command = QStringLiteral("read x; touch '%1'").arg(mark);
        source.connectSource(command);
        QTest::qWait(200);
        QElapsedTimer timer;
        timer.start();
        source.disconnectSource(command);
        QVERIFY(timer.elapsed() < 100);
        QTest::qWait(400);
        QVERIFY(!QFile::exists(mark));
        QCOMPARE(spy.size(), 0);
        QCOMPARE(CommandSource::runningCount(), 0);
    }

    void goingAwayWhileRunning()
    {
        QElapsedTimer timer;
        {
            CommandSource source;
            source.connectSource(QStringLiteral("exec sleep 30"));
            QTest::qWait(100);
            timer.start();
        }
        QVERIFY(timer.elapsed() < 100);
        QCOMPARE(CommandSource::runningCount(), 0);
    }

    void twoShareOneRun()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("runs"));
        const QString command = QStringLiteral("echo x >> '%1'; sleep 0.3; cat '%1'").arg(file);
        CommandSource first;
        CommandSource second;
        QSignalSpy one(&first, &CommandSource::newData);
        QSignalSpy two(&second, &CommandSource::newData);
        first.connectSource(command);
        second.connectSource(command);
        QCOMPARE(CommandSource::runningCount(), 1);
        first.disconnectSource(command);
        QVERIFY(two.wait());
        QCOMPARE(one.size(), 0);
        QCOMPARE(two.at(0).at(1).toMap().value(QStringLiteral("stdout")).toString(), QStringLiteral("x\n"));
    }

    void repeats()
    {
        CommandSource source;
        QSignalSpy spy(&source, &CommandSource::newData);
        source.setInterval(100);
        source.setConnectedSources({QStringLiteral("echo tick")});
        QTRY_VERIFY(spy.size() >= 3);
        source.setConnectedSources({});
        const int before = spy.size();
        QTest::qWait(300);
        QCOMPARE(spy.size(), before);
    }

    void listChanges()
    {
        CommandSource source;
        QSignalSpy spy(&source, &CommandSource::newData);
        QSignalSpy changed(&source, &CommandSource::connectedSourcesChanged);
        source.setConnectedSources({QStringLiteral("echo a"), QStringLiteral("exec sleep 30")});
        source.setConnectedSources({QStringLiteral("echo a"), QStringLiteral("echo b")});
        QCOMPARE(changed.size(), 2);
        QTRY_COMPARE(spy.size(), 2);
        QCOMPARE(source.connectedSources(), QStringList({QStringLiteral("echo a"), QStringLiteral("echo b")}));
    }
};

QTEST_GUILESS_MAIN(CommandSourceTest)
#include "commandsourcetest.moc"
