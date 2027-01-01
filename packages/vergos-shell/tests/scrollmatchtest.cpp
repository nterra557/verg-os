/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../scrollmatch/toolkit.h"

#include <QCoreApplication>
#include <QFile>
#include <QTest>

using namespace Vergos;

class ScrollMatchTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void apps_data()
    {
        QTest::addColumn<QByteArray>("maps");
        QTest::addColumn<QByteArray>("linked");
        QTest::addColumn<double>("factor");
        QTest::newRow("Brave") << QByteArray("/opt/brave.com/brave/chrome_100_percent.pak libgtk-3.so") << QByteArray("libc.so.6") << 0.4;
        QTest::newRow("Firefox") << QByteArray("/usr/lib/firefox/libxul.so libgtk-3.so") << QByteArray() << 0.42;
        QTest::newRow("Writer") << QByteArray("libmergedlo.so libQt6Widgets.so.6") << QByteArray() << 0.96;
        QTest::newRow("Files") << QByteArray("libQt6Quick.so.6") << QByteArray("libQt6Quick.so.6\0libQt6Widgets.so.6") << 4.0;
        QTest::newRow("Kate, Quick from the style") << QByteArray("libQt6Quick.so.6") << QByteArray("libQt6Widgets.so.6") << 0.88;
        QTest::newRow("GTK 4") << QByteArray("libgtk-4.so.1") << QByteArray("libgtk-4.so.1") << 1.92;
        QTest::newRow("GTK 3 in Python") << QByteArray("libgtk-3.so.0") << QByteArray("libc.so.6") << 0.56;
        QTest::newRow("unknown") << QByteArray("libSDL2.so") << QByteArray("libSDL2.so") << 0.0;
    }
    void apps()
    {
        QFETCH(QByteArray, maps);
        QFETCH(QByteArray, linked);
        QFETCH(double, factor);
        QCOMPARE(Toolkit::fromLibraries(maps, linked) + 1, factor + 1);
    }
    void leftAlone()
    {
        QCOMPARE(Toolkit::fromNames(QStringLiteral("vergos-rdp excel")), Toolkit::unchanged);
        QCOMPARE(Toolkit::fromNames(QStringLiteral("steam_app_1091500 ")), Toolkit::unchanged);
        QVERIFY(Toolkit::fromNames(QStringLiteral("org.vergos.terminal org.vergos.terminal")) < 1);
        QCOMPARE(Toolkit::fromNames(QStringLiteral("brave-browser")) + 1, 1.0);
    }
    void linkedNames()
    {
        QFile self(QCoreApplication::applicationFilePath());
        QVERIFY(self.open(QIODevice::ReadOnly));
        const QByteArray elf = self.readAll();
        QVERIFY(Toolkit::linkedNames(elf).contains("libQt6Test.so"));
        // Cut short or not a program at all.
        for (const qsizetype size : {0, 4, 6, 60, 64, 4096}) {
            Toolkit::linkedNames(QByteArrayView(elf).first(size));
        }
        QVERIFY(Toolkit::linkedNames("#!/bin/sh").isEmpty());
    }
    void gone()
    {
        QCOMPARE(Toolkit::ofProcess(-1) + 1, 1.0);
    }
};

QTEST_GUILESS_MAIN(ScrollMatchTest)
#include "scrollmatchtest.moc"
