#include "disks.h"

#include "regionlocale.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QRegularExpression>

#include <cmath>
#include <memory>

using namespace Qt::StringLiterals;

namespace
{
constexpr auto Udisks = "org.freedesktop.UDisks2"_L1;
constexpr auto LookHelper = "/usr/libexec/vergos/disks-look"_L1;
constexpr auto ApplyHelper = "/usr/libexec/vergos/disks-apply"_L1;

QString blockPath(const QString &dev)
{
    QString out;
    const QByteArray name = QFileInfo(QFileInfo(dev).canonicalFilePath()).fileName().toUtf8();
    for (const char c : name) {
        out += QChar::fromLatin1(c).isLetterOrNumber() ? QString(QLatin1Char(c)) : u"_%1"_s.arg(uchar(c), 2, 16, QLatin1Char('0'));
    }
    return u"/org/freedesktop/UDisks2/block_devices/"_s + out;
}

QDBusMessage ask(const QString &path, const char *interface, const char *method)
{
    QDBusMessage message = QDBusMessage::createMethodCall(Udisks, path, "org.freedesktop.UDisks2."_L1 + QLatin1String(interface), QLatin1String(method));
    message.setInteractiveAuthorizationAllowed(true);
    return message;
}
}

Disks::Disks(QObject *parent)
    : QObject(parent)
{
    m_settle.setSingleShot(true);
    m_settle.setInterval(350);
    connect(&m_settle, &QTimer::timeout, this, &Disks::refresh);
    QDBusConnection bus = QDBusConnection::systemBus();
    for (const char *signal : {"InterfacesAdded", "InterfacesRemoved"}) {
        bus.connect(Udisks, {}, u"org.freedesktop.DBus.ObjectManager"_s, QLatin1String(signal), this, SLOT(somethingChanged()));
    }
    bus.connect(Udisks, {}, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s, this, SLOT(somethingChanged()));
    refresh();
}

void Disks::somethingChanged()
{
    m_settle.start();
}

void Disks::look(const QStringList &words, Answer answer)
{
    auto *process = new QProcess(this);
    process->setStandardErrorFile(QProcess::nullDevice());
    const auto finish = [process, answer = std::move(answer)] {
        const QJsonObject said = QJsonDocument::fromJson(process->readAllStandardOutput()).object();
        process->deleteLater();
        answer(said);
    };
    connect(process, &QProcess::finished, this, finish);
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finish();
        }
    });
    process->start(u"pkexec"_s, QStringList{LookHelper} + words);
}

void Disks::refresh()
{
    // The helper has the drives to itself while it works, and what it makes
    // of them half way isn't worth showing.
    if (m_work || m_looking) {
        m_again = true;
        return;
    }
    m_looking = true;
    m_again = false;
    look({}, [this](const QJsonObject &said) {
        m_looking = false;
        if (m_work) {
            return;
        }
        const QByteArray now = QJsonDocument(said).toJson(QJsonDocument::Compact);
        if (said.contains(u"drives") && now != m_last) {
            m_last = now;
            if (!m_plan.setDrives(Plan::read(said))) {
                Q_EMIT listDropped();
            }
        }
        m_loaded = true;
        Q_EMIT changed();
        if (m_again) {
            m_settle.start();
        }
    });
}

QVariantList Disks::drives() const
{
    QVariantList out;
    for (const Drive &drive : m_plan.after()) {
        QVariantList volumes;
        for (const Volume &v : drive.volumes) {
            volumes.append(QVariantMap{
                {u"start"_s, v.start},
                {u"size"_s, v.size},
                {u"used"_s, v.used},
                {u"free"_s, v.free},
                {u"encrypted"_s, v.encrypted},
                {u"locked"_s, v.locked},
                {u"listed"_s, v.listed},
                {u"dev"_s, v.dev},
                {u"fs"_s, v.fs},
                {u"label"_s, v.label},
                {u"type"_s, v.type},
                {u"why"_s, v.why},
                {u"places"_s, v.places},
                {u"note"_s, v.note},
                {u"room"_s, v.free ? 0 : Plan::room(drive, v)},
                {u"canShrink"_s, Plan::canShrink(v.fs)},
                {u"canGrow"_s, Plan::canGrow(v.fs)},
                {u"canRename"_s, Plan::canRename(v)},
                {u"canCheck"_s, Plan::canCheck(v)},
            });
        }
        out.append(QVariantMap{
            {u"id"_s, drive.id},
            {u"seq"_s, drive.seq},
            {u"dev"_s, drive.dev},
            {u"size"_s, drive.size},
            {u"model"_s, drive.model},
            {u"kind"_s, drive.kind},
            {u"plugged"_s, drive.plugged},
            {u"readonly"_s, drive.readonly},
            {u"system"_s, drive.system},
            {u"extended"_s, drive.extended},
            {u"table"_s, drive.table},
            {u"held"_s, drive.held},
            {u"canAdd"_s, Plan::canAdd(drive)},
            {u"canRelayout"_s, Plan::canRelayout(drive)},
            {u"volumes"_s, volumes},
        });
    }
    return out;
}

QVariantList Disks::changes() const
{
    QVariantList out;
    for (const Change &c : m_plan.changes()) {
        out.append(QVariantMap{
            {u"what"_s, c.what},
            {u"seq"_s, c.seq},
            {u"start"_s, c.start},
            {u"size"_s, c.size},
            {u"fs"_s, c.fs},
            {u"name"_s, c.name},
            {u"lock"_s, c.lock},
            {u"subject"_s, c.subject},
            {u"driveName"_s, c.driveName},
            {u"from"_s, c.from},
            {u"holds"_s, c.holds},
            {u"wasOpen"_s, c.wasOpen},
            {u"system"_s, c.system},
            {u"erases"_s, c.erases()},
        });
    }
    return out;
}

bool Disks::add(const QVariantMap &asked)
{
    Change change;
    change.what = asked[u"what"_s].toString();
    change.id = asked[u"id"_s].toString();
    change.seq = asked[u"seq"_s].toLongLong();
    change.start = asked[u"start"_s].toLongLong();
    change.size = asked[u"size"_s].toLongLong();
    change.fs = asked[u"fs"_s].toString();
    change.name = asked[u"name"_s].toString().trimmed();
    change.lock = asked[u"lock"_s].toBool();
    change.password = asked[u"password"_s].toString();
    change.subject = asked[u"subject"_s].toString();
    change.driveName = asked[u"driveName"_s].toString();
    for (const Drive &drive : m_plan.after()) {
        for (const Volume &v : drive.volumes) {
            if (drive.id == change.id && drive.seq == change.seq && !v.free && v.start == change.start) {
                change.from = v.size;
                change.holds = v.used;
                change.wasOpen = !v.places.isEmpty();
                change.system = !v.why.isEmpty();
            }
        }
    }
    if (!m_plan.add(change)) {
        return false;
    }
    Q_EMIT changed();
    return true;
}

void Disks::undo()
{
    m_plan.undo();
    Q_EMIT changed();
}

void Disks::clear()
{
    m_plan.clear();
    Q_EMIT changed();
}

void Disks::setState(const QString &state)
{
    m_state = state;
    Q_EMIT stateChanged();
}

void Disks::apply()
{
    if (m_work || m_plan.changes().isEmpty()) {
        return;
    }
    m_steps.clear();
    for (int i = 0; i < m_plan.changes().size(); ++i) {
        m_steps.append(QVariantMap{{u"state"_s, u"waiting"_s}});
    }
    m_work = new QProcess(this);
    m_work->setStandardErrorFile(QProcess::nullDevice());
    connect(m_work, &QProcess::readyReadStandardOutput, this, [this] {
        while (m_work && m_work->canReadLine()) {
            read(m_work->readLine());
        }
    });
    connect(m_work, &QProcess::finished, this, &Disks::ended);
    connect(m_work, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            ended();
        }
    });
    setState(u"asking"_s);
    m_work->start(u"pkexec"_s, {ApplyHelper});
    m_work->write(QJsonDocument(m_plan.request()).toJson(QJsonDocument::Compact) + '\n');
    m_work->closeWriteChannel();
}

void Disks::read(const QByteArray &line)
{
    const QJsonObject said = QJsonDocument::fromJson(line).object();
    if (said.contains(u"refused")) {
        m_steps = {QVariantMap{{u"state"_s, u"refused"_s}, {u"why"_s, said[u"refused"].toString()}, {u"detail"_s, said[u"detail"].toString()}}};
        setState(u"refused"_s);
        return;
    }
    if (said[u"finished"].toBool()) {
        setState(u"done"_s);
        return;
    }
    const int step = said[u"step"].toInt(-1);
    if (step < 0 || step >= m_steps.size()) {
        return;
    }
    m_steps[step] = QVariantMap{{u"state"_s, said[u"state"].toString()},
                                {u"why"_s, said[u"why"].toString()},
                                {u"detail"_s, said[u"detail"].toString()},
                                {u"note"_s, said[u"note"].toString()},
                                {u"partly"_s, said[u"partly"].toString()}};
    setState(said[u"state"].toString() == "failed"_L1 ? u"failed"_s : u"working"_s);
}

void Disks::ended()
{
    if (!m_work) {
        return;
    }
    m_work->deleteLater();
    m_work = nullptr;
    if (m_state == "asking"_L1) {
        // No password, so nothing was started and the list stays.
        m_steps.clear();
        setState({});
    } else {
        if (m_state == "working"_L1) {
            // It stopped without a word. What was under way can't be vouched for.
            for (QVariant &step : m_steps) {
                if (step.toMap()[u"state"_s] == "start"_L1) {
                    step = QVariantMap{{u"state"_s, u"failed"_s}, {u"why"_s, u"tool"_s}};
                }
            }
            setState(u"failed"_s);
        }
    }
    refresh();
}

void Disks::finish()
{
    // A list that was turned down hasn't been started, so it stays to be put
    // right. Looking again drops it if the drives have changed.
    if (m_state != "refused"_L1) {
        m_plan.clear();
    }
    m_steps.clear();
    setState({});
    Q_EMIT changed();
    refresh();
}

void Disks::askLimit(qint64 seq, qint64 start)
{
    look({u"limits"_s, QString::number(seq), QString::number(start)}, [this, seq, start](const QJsonObject &said) {
        Q_EMIT limit(seq, start, said[u"smallest"].isDouble() ? said[u"smallest"].toInteger() : -1);
    });
}

void Disks::askHealth(qint64 seq)
{
    look({u"health"_s, QString::number(seq)}, [this, seq](const QJsonObject &said) {
        Q_EMIT health(seq, said.toVariantMap());
    });
}

void Disks::unlock(const QString &dev, const QString &password)
{
    QDBusMessage message = ask(blockPath(dev), "Encrypted", "Unlock");
    message << password << QVariantMap();
    // Working out a password is slow on purpose.
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, 120000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        if (reply.isError()) {
            Q_EMIT unlocked(reply.error().name().contains("NotAuthorized"_L1) ? u"asked"_s : u"password"_s);
            return;
        }
        QDBusMessage mount = ask(reply.value().path(), "Filesystem", "Mount");
        mount << QVariantMap();
        auto *opened = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(mount, 60000), this);
        connect(opened, &QDBusPendingCallWatcher::finished, this, [this, opened] {
            opened->deleteLater();
            refresh();
            Q_EMIT unlocked({});
        });
    });
}

void Disks::eject(qint64 seq)
{
    const auto drive = std::ranges::find(m_plan.before(), seq, &Drive::seq);
    if (drive == m_plan.before().end()) {
        return;
    }
    // Close what is open, lock what is locked, then let the drive go.
    auto calls = std::make_shared<QList<QDBusMessage>>();
    for (const Volume &v : drive->volumes) {
        for (qsizetype i = 0; i < v.places.size(); ++i) {
            QDBusMessage message = ask(blockPath(v.top), "Filesystem", "Unmount");
            calls->append(message << QVariantMap());
        }
        if (v.encrypted && !v.locked) {
            QDBusMessage message = ask(blockPath(v.dev), "Encrypted", "Lock");
            calls->append(message << QVariantMap());
        }
    }
    const QString dev = drive->dev;
    auto next = std::make_shared<std::function<void()>>();
    *next = [this, calls, next, dev] {
        if (!calls->isEmpty()) {
            auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(calls->takeFirst(), 120000), this);
            connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, next] {
                watcher->deleteLater();
                if (watcher->isError()) {
                    Q_EMIT ejected({}, u"open"_s);
                    *next = nullptr;
                    return;
                }
                (*next)();
            });
            return;
        }
        QDBusMessage get = QDBusMessage::createMethodCall(Udisks, blockPath(dev), u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
        get << u"org.freedesktop.UDisks2.Block"_s << u"Drive"_s;
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(get), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, next] {
            watcher->deleteLater();
            *next = nullptr;
            const QDBusPendingReply<QVariant> reply = *watcher;
            const QString path = reply.isError() ? QString() : reply.value().value<QDBusObjectPath>().path();
            QDBusMessage off = ask(path, "Drive", "PowerOff");
            auto *last = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(off << QVariantMap(), 60000), this);
            connect(last, &QDBusPendingCallWatcher::finished, this, [this, last, path] {
                last->deleteLater();
                if (!last->isError()) {
                    Q_EMIT ejected({}, {});
                    return;
                }
                // A card reader stays on; only the card is let go.
                QDBusMessage out = ask(path, "Drive", "Eject");
                auto *card = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(out << QVariantMap(), 60000), this);
                connect(card, &QDBusPendingCallWatcher::finished, this, [this, card] {
                    card->deleteLater();
                    Q_EMIT ejected({}, card->isError() ? u"stays"_s : QString());
                });
            });
        });
    };
    (*next)();
}

QString Disks::size(qint64 bytes) const
{
    // One decimal only where it says something: 1.8 TB, 9.4 GB, but 250 GB
    // and 2 TB.
    double value = double(std::max<qint64>(0, bytes));
    int power = 0;
    while (value >= 999.5 && power < 5) {
        value /= 1000;
        ++power;
    }
    const bool decimal = power == 4 ? value < 100 : power == 3 && value < 9.95;
    const bool whole = std::abs(value - std::round(value)) < 0.05;
    return RegionLocale::numeric().formattedDataSize(qint64(std::round(value * (decimal && !whole ? 10 : 1)) / (decimal && !whole ? 10 : 1) * std::pow(1000.0, power)),
                                                     decimal && !whole ? 1 : 0, QLocale::DataSizeSIFormat);
}

bool Disks::nameFits(const QString &name, const QString &fs) const
{
    static const QHash<QString, int> room{{u"ext2"_s, 16}, {u"ext3"_s, 16}, {u"ext4"_s, 16}, {u"xfs"_s, 12}, {u"btrfs"_s, 255}, {u"ntfs"_s, 64}, {u"exfat"_s, 15}, {u"vfat"_s, 11}};
    static const QRegularExpression odd(uR"([\x00-\x1f\x7f])"_s);
    static const QRegularExpression notFat(uR"([^\x20-\x7e]|[*?/\\|,;:+=<>\[\]".])"_s);
    const QString trimmed = name.trimmed();
    const auto length = fs == "ntfs"_L1 || fs == "exfat"_L1 ? trimmed.size() : trimmed.toUtf8().size();
    return length <= room.value(fs, 16) && !trimmed.startsWith(u'-') && !trimmed.contains(odd) && !(fs == "vfat"_L1 && trimmed.contains(notFat));
}

void Disks::copy(const QString &text) const
{
    QGuiApplication::clipboard()->setText(text);
}
