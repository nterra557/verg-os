#include "plan.h"

#include <QJsonArray>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
Drive *find(QList<Drive> &drives, const QString &id, qint64 seq)
{
    const auto at = std::ranges::find_if(drives, [&](const Drive &d) {
        return d.id == id && d.seq == seq;
    });
    return at == drives.end() ? nullptr : &*at;
}
}

QList<Drive> Plan::read(const QJsonObject &look)
{
    QList<Drive> out;
    const QJsonArray drives = look[u"drives"].toArray();
    for (const QJsonValue &one : drives) {
        Drive drive;
        drive.id = one[u"id"].toString();
        drive.seq = one[u"seq"].toInteger();
        drive.dev = one[u"dev"].toString();
        drive.size = one[u"size"].toInteger();
        drive.sector = one[u"sector"].toInteger(512);
        drive.model = one[u"model"].toString();
        drive.vendor = one[u"vendor"].toString();
        drive.kind = one[u"kind"].toString();
        drive.plugged = one[u"plugged"].toBool();
        drive.readonly = one[u"readonly"].toBool();
        drive.system = one[u"system"].toBool();
        drive.extended = one[u"extended"].toBool();
        drive.table = one[u"table"].toString();
        drive.held = one[u"held"].toString();
        const QJsonArray volumes = one[u"volumes"].toArray();
        for (const QJsonValue &v : volumes) {
            Volume volume;
            volume.start = v[u"start"].toInteger();
            volume.size = v[u"size"].toInteger();
            volume.free = v[u"free"].toBool();
            volume.used = v[u"used"].isDouble() ? v[u"used"].toInteger() : -1;
            volume.encrypted = v[u"encrypted"].toBool();
            volume.locked = v[u"locked"].toBool();
            volume.listed = v[u"listed"].toBool();
            volume.named = v[u"named"].toBool();
            volume.dev = v[u"dev"].toString();
            volume.top = v[u"top"].toString();
            volume.fs = v[u"fs"].toString();
            volume.label = v[u"label"].toString();
            volume.type = v[u"type"].toString();
            volume.partuuid = v[u"partuuid"].toString();
            volume.uuid = v[u"uuid"].toString();
            volume.why = v[u"why"].toString();
            const QJsonArray places = v[u"places"].toArray();
            for (const QJsonValue &place : places) {
                volume.places.append(place.toString());
            }
            drive.volumes.append(volume);
        }
        out.append(drive);
    }
    return out;
}

bool Plan::sameLayout(const Drive &a, const Drive &b)
{
    const auto facts = [](const Drive &drive) {
        QStringList out;
        for (const Volume &v : drive.volumes) {
            out.append(u"%1 %2 %3 %4 %5 %6 %7"_s.arg(v.start).arg(v.size).arg(v.free).arg(v.partuuid, v.uuid, v.why).arg(v.locked));
        }
        return out;
    };
    return a.size == b.size && a.readonly == b.readonly && a.held == b.held && facts(a) == facts(b);
}

bool Plan::setDrives(const QList<Drive> &drives)
{
    QList<Drive> before = drives;
    const QList<Change> changes = m_changes;
    bool same = true;
    for (const Change &change : changes) {
        const Drive *was = find(m_before, change.id, change.seq);
        const Drive *now = find(before, change.id, change.seq);
        same = same && was && now && sameLayout(*was, *now);
    }
    m_before = drives;
    m_after = drives;
    m_changes.clear();
    if (same) {
        for (const Change &change : changes) {
            if (!add(change)) {
                same = false;
                break;
            }
        }
    }
    if (!same) {
        m_changes.clear();
        m_after = m_before;
    }
    return same;
}

void Plan::tidy(Drive &drive)
{
    QList<Volume> kept;
    std::ranges::copy_if(std::as_const(drive.volumes), std::back_inserter(kept), [](const Volume &v) {
        return !v.free;
    });
    std::ranges::sort(kept, {}, &Volume::start);
    qint64 last = drive.size - MiB;
    if (drive.table == "dos"_L1) {
        last = std::min(drive.size, 0xFFFFFFFFLL * drive.sector);
    }
    last = last / MiB * MiB;
    QList<Volume> out;
    qint64 at = MiB;
    const auto gap = [&](qint64 end) {
        if (end - at >= SmallestFree) {
            Volume free;
            free.free = true;
            free.start = at;
            free.size = end - at;
            out.append(free);
        }
    };
    for (const Volume &volume : std::as_const(kept)) {
        gap(volume.start / MiB * MiB);
        out.append(volume);
        at = std::max(at, (volume.start + volume.size + MiB - 1) / MiB * MiB);
    }
    gap(last);
    drive.volumes = out;
}

bool Plan::canShrink(const QString &fs)
{
    static const QSet<QString> kinds{u"ext2"_s, u"ext3"_s, u"ext4"_s, u"ntfs"_s, u"btrfs"_s};
    return kinds.contains(fs);
}

bool Plan::canGrow(const QString &fs)
{
    return canShrink(fs) || fs == "xfs"_L1;
}

bool Plan::canCheck(const Volume &volume)
{
    return !volume.free && !volume.locked && (canGrow(volume.fs) || volume.fs == "vfat"_L1 || volume.fs == "exfat"_L1);
}

bool Plan::canRename(const Volume &volume)
{
    // The others can only be renamed closed, and closing a locked one locks it.
    return canCheck(volume) && !volume.named && (!volume.encrypted || volume.fs.startsWith("ext"_L1) || volume.fs == "btrfs"_L1);
}

bool Plan::canRelayout(const Drive &drive)
{
    return !drive.readonly && !drive.extended && (drive.table == "gpt"_L1 || drive.table == "dos"_L1);
}

bool Plan::canAdd(const Drive &drive)
{
    if (drive.readonly || drive.extended || !drive.held.isEmpty()) {
        return false;
    }
    const auto count = std::ranges::count_if(drive.volumes, [](const Volume &v) {
        return !v.free;
    });
    return drive.table == "gpt"_L1 || (drive.table == "dos"_L1 && count < 4) || (drive.table.isEmpty() && count == 0);
}

qint64 Plan::room(const Drive &drive, const Volume &volume)
{
    for (const Volume &next : drive.volumes) {
        if (next.start >= volume.start + volume.size) {
            return next.free ? next.start + next.size - volume.start - volume.size : 0;
        }
    }
    return 0;
}

bool Plan::onPaper(QList<Drive> &drives, const Change &change)
{
    Drive *drive = find(drives, change.id, change.seq);
    if (!drive || !drive->held.isEmpty()) {
        return false;
    }
    if (change.what == "wipe"_L1) {
        const bool kept = std::ranges::any_of(drive->volumes, [](const Volume &v) {
            return !v.free && (!v.why.isEmpty() || v.listed);
        });
        if (drive->readonly || drive->system || kept) {
            return false;
        }
        drive->volumes.clear();
        drive->table = u"gpt"_s;
        drive->extended = false;
        tidy(*drive);
        return true;
    }
    if (change.what == "new"_L1) {
        if (!canAdd(*drive)) {
            return false;
        }
        if (drive->table.isEmpty()) {
            // TVs and cameras often know only the old kind.
            drive->table = drive->plugged && change.fs == "exfat"_L1 && drive->size <= 2'000'000'000'000 ? u"dos"_s : u"gpt"_s;
        }
        const bool fits = std::ranges::any_of(drive->volumes, [&](const Volume &v) {
            return v.free && change.start >= v.start && change.start + change.size <= v.start + v.size;
        });
        if (!fits || change.size < SmallestVolume || change.size % MiB || change.start % MiB) {
            return false;
        }
        Volume volume;
        volume.start = change.start;
        volume.size = change.size;
        volume.used = change.lock ? -1 : 0;
        volume.fs = change.fs;
        volume.label = change.name;
        volume.encrypted = volume.locked = change.lock;
        volume.note = u"new"_s;
        drive->volumes.append(volume);
        tidy(*drive);
        return true;
    }
    const auto at = std::ranges::find_if(drive->volumes, [&](const Volume &v) {
        return !v.free && v.start == change.start;
    });
    if (at == drive->volumes.end()) {
        return false;
    }
    Volume &volume = *at;
    if (change.what == "check"_L1) {
        return canCheck(volume);
    }
    if (!volume.why.isEmpty() || drive->readonly) {
        return false;
    }
    if (change.what == "remove"_L1) {
        if (volume.listed || !canRelayout(*drive)) {
            return false;
        }
        drive->volumes.erase(at);
        tidy(*drive);
        return true;
    }
    if (change.what == "format"_L1) {
        if (volume.listed) {
            return false;
        }
        volume.fs = change.fs;
        volume.label = change.name;
        volume.encrypted = volume.locked = change.lock;
        volume.used = change.lock ? -1 : 0;
        volume.places.clear();
        if (volume.note != "new"_L1) {
            volume.note = u"erased"_s;
        }
        return true;
    }
    if (change.what == "rename"_L1) {
        if (!canRename(volume)) {
            return false;
        }
        volume.label = change.name;
        if (volume.note.isEmpty()) {
            volume.note = u"renamed"_s;
        }
        return true;
    }
    if (change.what == "resize"_L1) {
        const bool grows = change.size > volume.size;
        if (volume.locked || !canRelayout(*drive) || change.size == volume.size || change.size <= std::max<qint64>(0, volume.used)
            || change.size > volume.size + room(*drive, volume) || !(grows ? canGrow(volume.fs) : canShrink(volume.fs))) {
            return false;
        }
        volume.size = change.size;
        if (volume.note.isEmpty() || volume.note == "renamed"_L1) {
            volume.note = u"resized"_s;
        }
        tidy(*drive);
        return true;
    }
    return false;
}

bool Plan::add(const Change &change)
{
    QList<Drive> after = m_after;
    if (!onPaper(after, change)) {
        return false;
    }
    m_after = after;
    m_changes.append(change);
    return true;
}

void Plan::undo()
{
    if (m_changes.isEmpty()) {
        return;
    }
    m_changes.removeLast();
    m_after = m_before;
    for (const Change &change : std::as_const(m_changes)) {
        onPaper(m_after, change);
    }
}

void Plan::clear()
{
    m_changes.clear();
    m_after = m_before;
}

QJsonObject Plan::request() const
{
    QJsonArray drives;
    for (const Drive &drive : m_before) {
        const bool about = std::ranges::any_of(m_changes, [&](const Change &c) {
            return c.id == drive.id && c.seq == drive.seq;
        });
        if (!about) {
            continue;
        }
        QJsonArray seen;
        for (const Volume &v : drive.volumes) {
            if (!v.free) {
                seen.append(QJsonArray{v.start, v.size, v.partuuid, v.uuid});
            }
        }
        drives.append(QJsonObject{{u"id"_s, drive.id}, {u"seq"_s, drive.seq}, {u"size"_s, drive.size}, {u"dev"_s, drive.dev}, {u"seen"_s, seen}});
    }
    QJsonArray changes;
    for (const Change &c : m_changes) {
        QJsonObject one{{u"do"_s, c.what}, {u"id"_s, c.id}, {u"seq"_s, c.seq}, {u"start"_s, c.start}};
        if (c.what == "resize"_L1 || c.what == "new"_L1) {
            one[u"size"_s] = c.size;
        }
        if (c.what == "format"_L1 || c.what == "new"_L1) {
            one[u"fs"_s] = c.fs;
            one[u"lock"_s] = c.lock;
        }
        if (c.what == "format"_L1 || c.what == "new"_L1 || c.what == "rename"_L1) {
            one[u"name"_s] = c.name;
        }
        if (!c.password.isEmpty()) {
            one[u"password"_s] = c.password;
        }
        changes.append(one);
    }
    return {{u"drives"_s, drives}, {u"changes"_s, changes}};
}
