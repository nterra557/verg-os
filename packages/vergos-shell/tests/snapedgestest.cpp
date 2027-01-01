/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "snapedges.h"

#include <QTest>

using namespace Vergos::SnapEdges;

class SnapEdgesTest : public QObject
{
    Q_OBJECT

private:
    const QRectF area{0, 0, 1200, 800};

    static QStringList names(const QList<Follower> &found)
    {
        QStringList list;
        for (const Follower &f : found) {
            const char *edge = f.edge == Qt::LeftEdge ? "left" : f.edge == Qt::RightEdge ? "right" : f.edge == Qt::TopEdge ? "top" : "bottom";
            list << QStringLiteral("%1 %2").arg(f.index).arg(QLatin1String(edge));
        }
        list.sort();
        return list;
    }

private Q_SLOTS:
    void threeColumns()
    {
        const QList<QRectF> w{{0, 0, 400, 800}, {400, 0, 400, 800}, {800, 0, 400, 800}};
        QCOMPARE(names(followers(area, w, 0, Qt::RightEdge)), QStringList{"1 left"});
        QCOMPARE(names(followers(area, w, 1, Qt::LeftEdge)), QStringList{"0 right"});
        QCOMPARE(names(followers(area, w, 1, Qt::RightEdge)), QStringList{"2 left"});
        QCOMPARE(names(followers(area, w, 2, Qt::LeftEdge)), QStringList{"1 right"});
        QVERIFY(followers(area, w, 0, Qt::LeftEdge).isEmpty());
    }

    void columnsAlreadyDragged()
    {
        const QList<QRectF> w{{0, 0, 250, 800}, {250, 0, 700, 800}, {950, 0, 250, 800}};
        QCOMPARE(names(followers(area, w, 1, Qt::RightEdge)), QStringList{"2 left"});
    }

    void emptyThird()
    {
        const QList<QRectF> w{{0, 0, 400, 800}, {400, 0, 400, 800}};
        QCOMPARE(names(followers(area, w, 0, Qt::RightEdge)), QStringList{"1 left"});
        QVERIFY(followers(area, w, 1, Qt::RightEdge).isEmpty());
    }

    void halfBesideQuarters()
    {
        const QList<QRectF> w{{0, 0, 600, 800}, {600, 0, 600, 400}, {600, 400, 600, 400}};
        const QStringList both{"1 left", "2 left"};
        QCOMPARE(names(followers(area, w, 0, Qt::RightEdge)), both);
        const QStringList through{"0 right", "2 left"};
        QCOMPARE(names(followers(area, w, 1, Qt::LeftEdge)), through);
        QCOMPARE(names(followers(area, w, 1, Qt::BottomEdge)), QStringList{"2 top"});
    }

    void samePlace()
    {
        const QList<QRectF> w{{0, 0, 400, 800}, {400, 0, 800, 800}, {0, 0, 400, 800}};
        const QStringList both{"1 left", "2 right"};
        QCOMPARE(names(followers(area, w, 0, Qt::RightEdge)), both);
    }

    void freeWindows()
    {
        // Side by side in the middle of the screen: nobody snapped them.
        const QList<QRectF> loose{{100, 100, 300, 300}, {400, 100, 300, 300}};
        QVERIFY(followers(area, loose, 0, Qt::RightEdge).isEmpty());
        // A free window that happens to end where a snapped one starts.
        const QList<QRectF> mixed{{800, 0, 400, 800}, {500, 200, 300, 300}};
        QVERIFY(followers(area, mixed, 0, Qt::LeftEdge).isEmpty());
        // Only itself.
        QVERIFY(followers(area, {QRectF(0, 0, 400, 800)}, 0, Qt::RightEdge).isEmpty());
    }

    void smallGaps()
    {
        const QList<QRectF> w{{0, 0, 594, 795}, {600, 0, 600, 800}};
        QCOMPARE(names(followers(area, w, 0, Qt::RightEdge)), QStringList{"1 left"});
    }

    void moveEdge()
    {
        const QRectF r(400, 0, 400, 800);
        QCOMPARE(withEdge(r, Qt::LeftEdge, 300), QRectF(300, 0, 500, 800));
        QCOMPARE(withEdge(r, Qt::RightEdge, 900), QRectF(400, 0, 500, 800));
        QCOMPARE(edgeOf(withEdge(r, Qt::TopEdge, 50), Qt::BottomEdge), 800.0);
    }
};

QTEST_GUILESS_MAIN(SnapEdgesTest)
#include "snapedgestest.moc"
