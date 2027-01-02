#include "vpnedit.h"

#include <QDBusMetaType>
#include <QRegularExpression>

using NetShared::Profile;
using NetShared::unpack;

namespace
{
const QString wireguard = QStringLiteral("wireguard");
const QString vpn = QStringLiteral("vpn");
const QString peersKey = QStringLiteral("peers");
const QString publicKey = QStringLiteral("public-key");
const QString privateKey = QStringLiteral("private-key");
const QString presharedKey = QStringLiteral("preshared-key");
const QString addressData = QStringLiteral("address-data");
const QString dnsSearch = QStringLiteral("dns-search");
const QStringList families{QStringLiteral("ipv4"), QStringLiteral("ipv6")};

using Peers = QList<QVariantMap>;

Peers peersOf(const Profile &profile)
{
    return unpack<Peers>(profile.value(wireguard).value(peersKey));
}

QStringList split(const QVariant &text)
{
    return text.toString().split(QRegularExpression(QStringLiteral("[,;\\s]+")), Qt::SkipEmptyParts);
}

bool isIpv6(const QString &address)
{
    return address.contains(QLatin1Char(':'));
}

QStringList addressesOf(const Profile &profile, const QString &family)
{
    QStringList list;
    for (const QVariantMap &entry : unpack<QList<QVariantMap>>(profile.value(family).value(addressData))) {
        list << entry.value(QStringLiteral("address")).toString() + QLatin1Char('/') + QString::number(entry.value(QStringLiteral("prefix")).toUInt());
    }
    return list;
}

QStringList ofFamily(const QStringList &entries, const QString &family)
{
    QStringList list;
    for (const QString &entry : entries) {
        if (isIpv6(NetShared::serverAddress(entry)) == (family == QLatin1String("ipv6"))) {
            list << entry;
        }
    }
    return list;
}

void setAddresses(QVariantMap &ip, const QStringList &addresses)
{
    QList<QVariantMap> data;
    for (const QString &address : addresses) {
        const QString host = address.section(QLatin1Char('/'), 0, 0);
        const QString prefix = address.section(QLatin1Char('/'), 1, 1);
        data << QVariantMap{{QStringLiteral("address"), host}, {QStringLiteral("prefix"), prefix.isEmpty() ? (isIpv6(host) ? 128u : 32u) : prefix.toUInt()}};
    }
    // The older form of the same list, which would speak against it.
    ip.remove(QStringLiteral("addresses"));
    ip.insert(addressData, QVariant::fromValue(data));
    ip.insert(QStringLiteral("method"), addresses.isEmpty() ? QStringLiteral("disabled") : QStringLiteral("manual"));
    if (addresses.isEmpty()) {
        ip.remove(QStringLiteral("gateway"));
    }
}

// As NetworkManager's import of a WireGuard file does it: with servers of
// its own the VPN answers every lookup, so none goes out beside it.
void setDns(QVariantMap &ip, const QStringList &servers, bool everyLookup)
{
    ip.remove(QStringLiteral("dns"));
    ip.insert(QStringLiteral("dns-data"), servers);
    if (!everyLookup) {
        return;
    }
    const QStringList all{QStringLiteral("~")};
    const QStringList search = unpack<QStringList>(ip.value(dnsSearch));
    if (!servers.isEmpty() && search.isEmpty()) {
        ip.insert(dnsSearch, all);
    } else if (servers.isEmpty() && search == all) {
        ip.remove(dnsSearch);
    }
}
}

void VpnEdit::registerTypes()
{
    qDBusRegisterMetaType<Profile>();
    qDBusRegisterMetaType<QList<QVariantMap>>();
    qDBusRegisterMetaType<Strings>();
}

QString VpnEdit::kind(const Profile &profile)
{
    const QString type = profile.value(QStringLiteral("connection")).value(QStringLiteral("type")).toString();
    if (type == wireguard) {
        return wireguard;
    }
    if (type == vpn && profile.value(vpn).value(QStringLiteral("service-type")).toString().endsWith(QLatin1String(".openvpn"))) {
        return QStringLiteral("openvpn");
    }
    return {};
}

QVariantMap VpnEdit::details(const Profile &profile)
{
    const QString made = kind(profile);
    if (made.isEmpty()) {
        return {};
    }
    const QString comma = QStringLiteral(", ");
    QStringList addresses;
    QStringList dns;
    for (const QString &family : families) {
        addresses << addressesOf(profile, family);
        dns << NetShared::profileDns(profile, family);
    }
    QVariantMap result{{QStringLiteral("kind"), made}, {QStringLiteral("dns"), dns.join(comma)}};
    if (made == wireguard) {
        const Peers peers = peersOf(profile);
        const QVariantMap peer = peers.value(0);
        result.insert(QStringLiteral("address"), addresses.join(comma));
        result.insert(QStringLiteral("endpoint"), peer.value(QStringLiteral("endpoint")).toString());
        result.insert(QStringLiteral("publicKey"), peer.value(publicKey).toString());
        result.insert(QStringLiteral("allowedIps"), unpack<QStringList>(peer.value(QStringLiteral("allowed-ips"))).join(comma));
        // NetworkManager names the flags only for a peer that has the key.
        result.insert(QStringLiteral("hasPresharedKey"), peer.contains(QStringLiteral("preshared-key-flags")));
        result.insert(QStringLiteral("morePeers"), peers.size() > 1);
    } else {
        result.insert(QStringLiteral("endpoint"), unpack<Strings>(profile.value(vpn).value(QStringLiteral("data"))).value(QStringLiteral("remote")));
    }
    return result;
}

QVariantMap VpnEdit::secrets(const Profile &profile, const Profile &secrets)
{
    if (kind(profile) == QLatin1String("openvpn")) {
        return {{QStringLiteral("password"), unpack<Strings>(secrets.value(vpn).value(QStringLiteral("secrets"))).value(QStringLiteral("password"))}};
    }
    const QString first = peersOf(profile).value(0).value(publicKey).toString();
    QString shared;
    for (const QVariantMap &peer : peersOf(secrets)) {
        if (peer.value(publicKey).toString() == first) {
            shared = peer.value(presharedKey).toString();
        }
    }
    return {{QStringLiteral("privateKey"), secrets.value(wireguard).value(privateKey).toString()}, {QStringLiteral("presharedKey"), shared}};
}

Profile VpnEdit::edited(Profile profile, const Profile &secrets, const QVariantMap &details)
{
    const auto has = [&details](const char *key) {
        return details.contains(QString::fromLatin1(key));
    };
    const auto text = [&details](const char *key) {
        return details.value(QString::fromLatin1(key)).toString().trimmed();
    };
    const bool isWireGuard = kind(profile) == wireguard;

    if (isWireGuard) {
        QVariantMap &wg = profile[wireguard];
        const QString saved = secrets.value(wireguard).value(privateKey).toString();
        if (has("privateKey")) {
            wg.insert(privateKey, text("privateKey"));
        } else if (!saved.isEmpty()) {
            wg.insert(privateKey, saved);
        }

        QMap<QString, QString> shared;
        for (const QVariantMap &peer : peersOf(secrets)) {
            shared.insert(peer.value(publicKey).toString(), peer.value(presharedKey).toString());
        }
        Peers peers = peersOf(profile);
        if (peers.isEmpty()) {
            peers << QVariantMap{{QStringLiteral("persistent-keepalive"), 25u}};
        }
        for (QVariantMap &peer : peers) {
            const QString key = shared.value(peer.value(publicKey).toString());
            if (!key.isEmpty()) {
                peer.insert(presharedKey, key);
            }
        }
        QVariantMap &peer = peers.first();
        if (has("publicKey")) {
            peer.insert(publicKey, text("publicKey"));
        }
        if (has("endpoint")) {
            peer.insert(QStringLiteral("endpoint"), text("endpoint"));
        }
        if (has("allowedIps")) {
            peer.insert(QStringLiteral("allowed-ips"), split(details.value(QStringLiteral("allowedIps"))));
        }
        if (has("presharedKey")) {
            const QString key = text("presharedKey");
            if (key.isEmpty()) {
                peer.remove(presharedKey);
                peer.remove(QStringLiteral("preshared-key-flags"));
            } else {
                peer.insert(presharedKey, key);
                // Kept with the connection, unless it was kept elsewhere.
                if (!peer.contains(QStringLiteral("preshared-key-flags"))) {
                    peer.insert(QStringLiteral("preshared-key-flags"), 0u);
                }
            }
        }
        wg.insert(peersKey, QVariant::fromValue(peers));
    } else {
        QVariantMap &settings = profile[vpn];
        if (has("endpoint")) {
            Strings data = unpack<Strings>(settings.value(QStringLiteral("data")));
            data.insert(QStringLiteral("remote"), text("endpoint"));
            settings.insert(QStringLiteral("data"), QVariant::fromValue(data));
        }
        Strings kept = unpack<Strings>(secrets.value(vpn).value(QStringLiteral("secrets")));
        if (has("password")) {
            kept.insert(QStringLiteral("password"), details.value(QStringLiteral("password")).toString());
        }
        if (!kept.isEmpty()) {
            settings.insert(QStringLiteral("secrets"), QVariant::fromValue(kept));
        }
    }

    for (const QString &family : families) {
        if (isWireGuard && has("address")) {
            const QStringList wanted = ofFamily(split(details.value(QStringLiteral("address"))), family);
            if (wanted != addressesOf(profile, family)) {
                setAddresses(profile[family], wanted);
            }
        }
        if (has("dns")) {
            const QStringList wanted = ofFamily(split(details.value(QStringLiteral("dns"))), family);
            if (wanted != NetShared::profileDns(profile, family)) {
                setDns(profile[family], wanted, isWireGuard);
            }
        }
    }
    return profile;
}
