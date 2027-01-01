#include "devices.h"

#include <Solid/Camera>
#include <Solid/Device>
#include <Solid/DeviceNotifier>
#include <Solid/PortableMediaPlayer>
#include <Solid/StorageAccess>
#include <Solid/StorageDrive>
#include <Solid/StorageVolume>

#include <QCoreApplication>
#include <QDir>
#include <QLocale>
#include <QPointer>
#include <QUrl>

namespace
{
PluggedIn *s_instance = nullptr;

bool plain(const QString &name)
{
    return !name.isEmpty() && name != QLatin1String("Portable Media Player") && name != QLatin1String("Camera");
}
}

PluggedIn::PluggedIn(QObject *parent)
    : QObject(parent)
{
    s_instance = this;
    auto *notifier = Solid::DeviceNotifier::instance();
    connect(notifier, &Solid::DeviceNotifier::deviceAdded, this, &PluggedIn::look);
    connect(notifier, &Solid::DeviceNotifier::deviceRemoved, this, &PluggedIn::look);
    look();
}

PluggedIn *PluggedIn::instance()
{
    if (!s_instance) {
        new PluggedIn(QCoreApplication::instance());
    }
    return s_instance;
}

PluggedIn *PluggedIn::create(QQmlEngine *, QJSEngine *)
{
    PluggedIn *devices = instance();
    QQmlEngine::setObjectOwnership(devices, QQmlEngine::CppOwnership);
    return devices;
}

void PluggedIn::look()
{
    QVariantList found;
    QSet<QString> usb;
    const auto add = [&](const QString &id, const QString &name, const QString &kind) {
        found.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("name"), name}, {QStringLiteral("kind"), kind}});
    };
    for (const Solid::Device &device : Solid::Device::listFromType(Solid::DeviceInterface::PortableMediaPlayer)) {
        const auto *player = device.as<Solid::PortableMediaPlayer>();
        const QStringList ways = player ? player->supportedProtocols() : QStringList();
        if (!ways.contains(QLatin1String("mtp")) && !ways.contains(QLatin1String("afc"))) {
            continue;
        }
        usb.insert(device.udi());
        const QString name = plain(device.product()) ? device.product() : plain(device.description()) ? device.description() : tr("Phone");
        add(device.udi(), name, QStringLiteral("phone"));
    }
    for (const Solid::Device &device : Solid::Device::listFromType(Solid::DeviceInterface::Camera)) {
        // Phones answer as a camera too.
        if (usb.contains(device.udi())) {
            continue;
        }
        add(device.udi(), plain(device.product()) ? device.product() : tr("Camera"), QStringLiteral("camera"));
    }
    for (const Solid::Device &device : Solid::Device::listFromType(Solid::DeviceInterface::StorageAccess)) {
        const auto *volume = device.as<Solid::StorageVolume>();
        if (!volume || volume->isIgnored() || volume->usage() != Solid::StorageVolume::FileSystem) {
            continue;
        }
        const Solid::StorageDrive *drive = nullptr;
        Solid::Device parent = device;
        while (parent.isValid() && !drive) {
            drive = parent.as<Solid::StorageDrive>();
            if (!drive) {
                parent = parent.parent();
            }
        }
        if (!drive || !(drive->isRemovable() || drive->isHotpluggable()) || drive->driveType() == Solid::StorageDrive::CdromDrive) {
            continue;
        }
        static const QSet<Solid::StorageDrive::DriveType> cards{Solid::StorageDrive::SdMmc, Solid::StorageDrive::CompactFlash, Solid::StorageDrive::MemoryStick,
                                                               Solid::StorageDrive::SmartMedia, Solid::StorageDrive::Xd};
        const auto *access = device.as<Solid::StorageAccess>();
        const bool card = cards.contains(drive->driveType()) || (access && access->isAccessible() && QDir(access->filePath()).exists(QStringLiteral("DCIM")));
        const QString size = QLocale().formattedDataSize(qint64(volume->size()), 0, QLocale::DataSizeSIFormat);
        const QString name = !volume->label().isEmpty() ? volume->label() : card ? tr("Memory card, %1").arg(size) : tr("USB drive, %1").arg(size);
        add(device.udi(), name, card ? QStringLiteral("card") : QStringLiteral("stick"));
        if (access) {
            connect(access, &Solid::StorageAccess::accessibilityChanged, this, &PluggedIn::look, Qt::UniqueConnection);
        }
    }
    if (found != m_devices) {
        m_devices = found;
        Q_EMIT changed();
    }
}

QVariantMap PluggedIn::device(const QString &id) const
{
    for (const QVariant &device : m_devices) {
        const QVariantMap map = device.toMap();
        if (map.value(QStringLiteral("id")).toString() == id) {
            return map;
        }
    }
    return {};
}

QString PluggedIn::idFor(const QString &address) const
{
    if (!device(address).isEmpty()) {
        return address;
    }
    const QString place = address.startsWith(QLatin1String("file:")) ? QUrl(address).toLocalFile() : address;
    if (address.startsWith(QLatin1String("mtp:udi="))) {
        QString udi = address.mid(8);
        while (udi.endsWith(QLatin1Char('/'))) {
            udi.chop(1);
        }
        return udi;
    }
    for (const QVariant &entry : m_devices) {
        const QVariantMap map = entry.toMap();
        const QString id = map.value(QStringLiteral("id")).toString();
        if (address.startsWith(QLatin1String("camera:"))) {
            if (map.value(QStringLiteral("kind")) == QLatin1String("camera")) {
                return id;
            }
            continue;
        }
        const Solid::Device device(id);
        const auto *access = device.as<Solid::StorageAccess>();
        // The place given can be the folder of photos on it.
        if (access && access->isAccessible() && !access->filePath().isEmpty()
            && (QDir::cleanPath(place) + QLatin1Char('/')).startsWith(QDir::cleanPath(access->filePath()) + QLatin1Char('/'))) {
            return id;
        }
    }
    return {};
}

void PluggedIn::locate(const QString &id)
{
    Solid::Device device(id);
    if (!device.isValid()) {
        Q_EMIT located(id, {}, tr("It isn't plugged in any more."));
        return;
    }
    if (const auto *player = device.as<Solid::PortableMediaPlayer>()) {
        if (player->supportedProtocols().contains(QLatin1String("mtp"))) {
            Q_EMIT located(id, QStringLiteral("mtp:udi=") + id + QLatin1Char('/'), {});
            return;
        }
        if (player->supportedProtocols().contains(QLatin1String("afc"))) {
            Q_EMIT located(id, QStringLiteral("afc://%1/").arg(player->driverHandle(QStringLiteral("afc")).toString()), {});
            return;
        }
    }
    if (device.is<Solid::Camera>()) {
        Q_EMIT located(id, QStringLiteral("camera:/"), {});
        return;
    }
    auto *access = device.as<Solid::StorageAccess>();
    if (!access) {
        Q_EMIT located(id, {}, tr("Pictures can't read this device."));
        return;
    }
    if (access->isAccessible()) {
        Q_EMIT located(id, access->filePath(), {});
        return;
    }
    connect(access, &Solid::StorageAccess::setupDone, this, [this, id](Solid::ErrorType error, const QVariant &) {
        const Solid::Device mounted(id);
        const auto *now = mounted.as<Solid::StorageAccess>();
        const QString path = now && error == Solid::NoError ? now->filePath() : QString();
        Q_EMIT located(id, path, path.isEmpty() ? tr("This drive couldn't be opened.") : QString());
    }, Qt::SingleShotConnection);
    access->setup();
}
