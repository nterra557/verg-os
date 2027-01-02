#include "plan.h"

#include <QJsonArray>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{
constexpr qint64 M = Plan::MiB;

Volume volume(qint64 start, qint64 size, const QString &fs = u"ext4"_s, const QString &why = {})
{
    Volume v;
    v.start = start * M;
    v.size = size * M;
    v.fs = fs;
    v.why = why;
    v.used = 100 * M;
    v.uuid = QString::number(start);
    return v;
}

Drive drive(const QList<Volume> &volumes, bool plugged = false)
{
    Drive d;
    d.id = u"disk"_s;
    d.seq = 7;
    d.size = 10001 * M;
    d.table = u"gpt"_s;
    d.plugged = plugged;
    d.volumes = volumes;
    return d;
}

Change change(const QString &what, qint64 start = 0, qint64 size = 0, const QString &fs = {}, const QString &name = {})
{
    Change c;
    c.what = what;
    c.id = u"disk"_s;
    c.seq = 7;
    c.start = start * M;
    c.size = size * M;
    c.fs = fs;
    c.name = name;
    return c;
}

QString drawn(const Plan &plan)
{
    QStringList out;
    for (const Volume &v : plan.after().first().volumes) {
        out.append(u"%1%2+%3%4"_s.arg(v.free ? u"free "_s : QString()).arg(v.start / M).arg(v.size / M).arg(v.note.isEmpty() ? QString() : u" "_s + v.note));
    }
    return out.join(u", "_s);
}

Volume freeSpace(qint64 start, qint64 size)
{
    Volume v;
    v.free = true;
    v.start = start * M;
    v.size = size * M;
    return v;
}
}

class PlanTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void growsShrinksAndFills()
    {
        Plan plan;
        plan.setDrives({drive({volume(1, 4000), freeSpace(4001, 5999)})});
        QVERIFY(!plan.add(change(u"resize"_s, 1, 9999 + 1)));
        QVERIFY(!plan.add(change(u"resize"_s, 1, 100)));
        QVERIFY(plan.add(change(u"resize"_s, 1, 5000)));
        QCOMPARE(drawn(plan), u"1+5000 resized, free 5001+4999"_s);
        QVERIFY(plan.add(change(u"new"_s, 5001, 4999, u"exfat"_s, u"Cam"_s)));
        QCOMPARE(drawn(plan), u"1+5000 resized, 5001+4999 new"_s);
        QVERIFY(!plan.add(change(u"resize"_s, 1, 6000)));
        plan.undo();
        QCOMPARE(drawn(plan), u"1+5000 resized, free 5001+4999"_s);
        plan.undo();
        QCOMPARE(drawn(plan), u"1+4000, free 4001+5999"_s);
        plan.undo();
        QVERIFY(plan.changes().isEmpty());
    }

    void onlyBesideIt()
    {
        Plan plan;
        plan.setDrives({drive({volume(1, 1000), volume(1001, 1000), freeSpace(2001, 7999)})});
        QVERIFY(!plan.add(change(u"resize"_s, 1, 1500)));
        QVERIFY(plan.add(change(u"remove"_s, 1001)));
        QCOMPARE(drawn(plan), u"1+1000, free 1001+8999"_s);
        QVERIFY(plan.add(change(u"resize"_s, 1, 1500)));
        plan.undo();
        plan.undo();
        QCOMPARE(drawn(plan), u"1+1000, 1001+1000, free 2001+7999"_s);
    }

    void someFormatsCannot()
    {
        Plan plan;
        plan.setDrives({drive({volume(1, 1000, u"xfs"_s), freeSpace(1001, 999), volume(2000, 1000, u"exfat"_s), freeSpace(3000, 7000)})});
        QVERIFY(!plan.add(change(u"resize"_s, 1, 500)));
        QVERIFY(plan.add(change(u"resize"_s, 1, 1500)));
        QVERIFY(!plan.add(change(u"resize"_s, 2000, 500)));
        QVERIFY(!plan.add(change(u"resize"_s, 2000, 1500)));
    }

    void theSystemStays()
    {
        for (const QString &why : {u"system"_s, u"startup"_s, u"held"_s, u"set"_s}) {
            Drive d = drive({volume(1, 1000, u"ext4"_s, why), freeSpace(1001, 8999)});
            d.system = why == u"system"_s;
            Plan plan;
            plan.setDrives({d});
            for (const QString &what : {u"resize"_s, u"rename"_s, u"format"_s, u"remove"_s, u"wipe"_s}) {
                QVERIFY2(!plan.add(change(what, 1, 1500, u"ext4"_s, u"x"_s)), qPrintable(why + what));
            }
            QVERIFY(plan.add(change(u"check"_s, 1)));
        }
    }

    void openedAtStartStays()
    {
        Volume v = volume(1, 1000);
        v.listed = true;
        Plan plan;
        plan.setDrives({drive({v, freeSpace(1001, 8999)})});
        QVERIFY(!plan.add(change(u"remove"_s, 1)));
        QVERIFY(!plan.add(change(u"format"_s, 1, 0, u"ext4"_s)));
        QVERIFY(!plan.add(change(u"wipe"_s)));
        QVERIFY(plan.add(change(u"resize"_s, 1, 2000)));
    }

    void namedAtStartKeepsItsName()
    {
        Volume v = volume(1, 1000);
        v.listed = v.named = true;
        Plan plan;
        QVERIFY(plan.setDrives({drive({v, freeSpace(1001, 8999)})}));
        QVERIFY(!plan.add(change(u"rename"_s, 1, 0, {}, u"Other"_s)));
        QVERIFY(plan.add(change(u"resize"_s, 1, 2000)));
    }

    void heldDrivesStay()
    {
        Drive d = drive({});
        d.table.clear();
        d.held = u"held"_s;
        Plan plan;
        QVERIFY(plan.setDrives({d}));
        QVERIFY(!Plan::canAdd(d));
        QVERIFY(!plan.add(change(u"wipe"_s)));
        QVERIFY(!plan.add(change(u"new"_s, 1, 100, u"ext4"_s)));
    }

    void oldTables()
    {
        Drive d = drive({volume(1, 100), volume(101, 100), volume(201, 100), volume(301, 100), freeSpace(401, 9000)});
        d.table = u"dos"_s;
        Plan plan;
        plan.setDrives({d});
        QVERIFY(!plan.add(change(u"new"_s, 401, 100, u"ext4"_s)));
        QVERIFY(plan.add(change(u"remove"_s, 1)));
        QVERIFY(plan.add(change(u"new"_s, 1, 100, u"ext4"_s)));
        d.extended = true;
        plan.clear();
        plan.setDrives({d});
        QVERIFY(!plan.add(change(u"remove"_s, 1)));
        QVERIFY(plan.add(change(u"format"_s, 1, 0, u"ext4"_s)));
    }

    void unreadableIsNotEmpty()
    {
        Drive d = drive({});
        d.table = u"unreadable"_s;
        Plan plan;
        plan.setDrives({d});
        QVERIFY(!plan.add(change(u"new"_s, 1, 100, u"ext4"_s)));
        QVERIFY(plan.add(change(u"wipe"_s)));
        QCOMPARE(drawn(plan), u"free 1+9999"_s);
    }

    void listGoesWhenTheDriveChanges()
    {
        Plan plan;
        const Drive was = drive({volume(1, 1000), freeSpace(1001, 8999)});
        plan.setDrives({was});
        QVERIFY(plan.add(change(u"resize"_s, 1, 2000)));
        Drive fuller = was;
        fuller.volumes[0].used = 200 * M;
        QVERIFY(plan.setDrives({fuller}));
        QCOMPARE(plan.changes().size(), 1);
        QCOMPARE(plan.after().first().volumes[0].used, 200 * M);
        Drive again = was;
        again.seq = 8;
        QVERIFY(!plan.setDrives({again}));
        QVERIFY(plan.changes().isEmpty());
        QCOMPARE(drawn(plan), u"1+1000, free 1001+8999"_s);
    }

    void tellsTheHelper()
    {
        Plan plan;
        Drive other = drive({volume(1, 50)});
        other.id = u"other"_s;
        plan.setDrives({drive({volume(1, 1000), freeSpace(1001, 8999)}), other});
        Change c = change(u"new"_s, 1001, 500, u"ext4"_s, u"Private"_s);
        c.lock = true;
        c.password = u"p"_s;
        QVERIFY(plan.add(c));
        const QJsonObject said = plan.request();
        QCOMPARE(said[u"drives"].toArray().size(), 1);
        QCOMPARE(said[u"drives"][0][u"seen"].toArray(), (QJsonArray{QJsonArray{M, 1000 * M, QString(), u"1"_s}}));
        QCOMPARE(said[u"changes"][0].toObject(),
                 (QJsonObject{{u"do"_s, u"new"_s}, {u"id"_s, u"disk"_s}, {u"seq"_s, 7}, {u"start"_s, 1001 * M}, {u"size"_s, 500 * M},
                              {u"fs"_s, u"ext4"_s}, {u"lock"_s, true}, {u"name"_s, u"Private"_s}, {u"password"_s, u"p"_s}}));
    }
};

QTEST_GUILESS_MAIN(PlanTest)
#include "plantest.moc"
