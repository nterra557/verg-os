/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "lightchoice.h"

#include <QTest>

using Vergos::LightChoice;

class LightChoiceTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void savingPowerIsNoChoice()
    {
        LightChoice choice;
        QCOMPARE(choice.changed(0, false, 5000), std::nullopt);
        QCOMPARE(choice.changed(2, false, 9000), std::nullopt);
        choice.keyPressed(10000);
        QCOMPARE(choice.changed(0, false, 40000), std::nullopt);
    }

    void aLightKeyIs()
    {
        LightChoice choice;
        choice.keyPressed(10000);
        QCOMPARE(choice.changed(1, false, 10040), std::optional<bool>(false));
        QCOMPARE(choice.changed(0, false, 10080), std::optional<bool>(true));
    }

    void soIsAKeyTheKeyboardHandles()
    {
        LightChoice choice;
        QCOMPARE(choice.changed(0, true, 10), std::optional<bool>(true));
        QCOMPARE(choice.changed(3, true, 20), std::optional<bool>(false));
    }
};

QTEST_GUILESS_MAIN(LightChoiceTest)

#include "lightchoicetest.moc"
