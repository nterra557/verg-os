#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// The drives as they are, the changes waiting, and what the drives will look
// like once those are made. Nothing here touches a drive: it is the same
// sum disks-apply does again before it writes anything.

struct Volume {
    qint64 start = 0;
    qint64 size = 0;
    qint64 used = -1;
    bool free = false;
    bool encrypted = false;
    bool locked = false;
    // Opened as the PC starts, so it can't be erased or removed.
    bool listed = false;
    // Found by its name when that happens, so it can't be renamed either.
    bool named = false;
    QString dev;
    QString top;
    QString fs;
    QString label;
    QString type;
    QString partuuid;
    QString uuid;
    // Why it has to be left alone; empty when it doesn't.
    QString why;
    QStringList places;
    // "new", "resized", "renamed" or "erased" when a waiting change made it so.
    QString note;
};

struct Drive {
    QString id;
    qint64 seq = 0;
    QString dev;
    qint64 size = 0;
    qint64 sector = 512;
    QString model;
    QString vendor;
    QString kind;
    bool plugged = false;
    bool readonly = false;
    bool system = false;
    bool extended = false;
    QString table;
    // Why the whole drive has to be left alone; empty when it doesn't.
    QString held;
    QList<Volume> volumes;
};

struct Change {
    // "resize", "rename", "check", "format", "remove", "new" or "wipe".
    QString what;
    QString id;
    qint64 seq = 0;
    qint64 start = 0;
    qint64 size = 0;
    QString fs;
    QString name;
    bool lock = false;
    QString password;
    // How it was when the change was asked for, for the words in the list.
    QString subject;
    QString driveName;
    qint64 from = 0;
    qint64 holds = -1;
    bool wasOpen = false;
    bool system = false;

    bool erases() const { return what == QLatin1String("format") || what == QLatin1String("remove") || what == QLatin1String("wipe"); }
};

class Plan
{
public:
    static constexpr qint64 MiB = 1024 * 1024;
    static constexpr qint64 SmallestFree = 8 * MiB;
    static constexpr qint64 SmallestVolume = 32 * MiB;

    static QList<Drive> read(const QJsonObject &look);

    // Takes the drives as they are now. The waiting changes stay if every
    // drive they are about is still laid out the same; if not they are
    // dropped, and this says so by returning false.
    bool setDrives(const QList<Drive> &drives);

    // Adds a change to the list, or returns false if it can't be made.
    bool add(const Change &change);
    void undo();
    void clear();

    const QList<Drive> &before() const { return m_before; }
    const QList<Drive> &after() const { return m_after; }
    const QList<Change> &changes() const { return m_changes; }

    // What disks-apply is told: which drives, how they were shown, and the
    // changes in order.
    QJsonObject request() const;

    static bool canShrink(const QString &fs);
    static bool canGrow(const QString &fs);
    static bool canRename(const Volume &volume);
    static bool canCheck(const Volume &volume);
    // The free space directly after a volume, up to its end.
    static qint64 room(const Drive &drive, const Volume &volume);
    // The old kind of table holds four volumes at most, and one that has an
    // extended one inside is left as it is.
    static bool canAdd(const Drive &drive);
    // Whether a volume can be laid out differently at all.
    static bool canRelayout(const Drive &drive);

private:
    static bool onPaper(QList<Drive> &drives, const Change &change);
    static void tidy(Drive &drive);
    static bool sameLayout(const Drive &a, const Drive &b);

    QList<Drive> m_before;
    QList<Drive> m_after;
    QList<Change> m_changes;
};
