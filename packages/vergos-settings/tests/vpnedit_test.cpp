#include "vpnedit.h"

#include <QTest>

using NetShared::Profile;
using NetShared::unpack;

// Editing a saved VPN: what was not touched goes back as it came, secrets
// included.
class VpnEditTest : public QObject
{
    Q_OBJECT

    using Peers = QList<QVariantMap>;

    static QVariantMap address(const QString &host, uint prefix)
    {
        return {{QStringLiteral("address"), host}, {QStringLiteral("prefix"), prefix}};
    }

    static Profile wireguard()
    {
        const Peers peers{{{QStringLiteral("public-key"), QStringLiteral("one")},
                           {QStringLiteral("endpoint"), QStringLiteral("a.example:1")},
                           {QStringLiteral("allowed-ips"), QStringList{QStringLiteral("0.0.0.0/0")}},
                           {QStringLiteral("preshared-key-flags"), 0u}},
                          {{QStringLiteral("public-key"), QStringLiteral("two")}, {QStringLiteral("endpoint"), QStringLiteral("b.example:2")}}};
        return {{QStringLiteral("connection"), {{QStringLiteral("type"), QStringLiteral("wireguard")}, {QStringLiteral("id"), QStringLiteral("Work")}}},
                {QStringLiteral("wireguard"), {{QStringLiteral("mtu"), 1380u}, {QStringLiteral("peers"), QVariant::fromValue(peers)}}},
                {QStringLiteral("ipv4"),
                 {{QStringLiteral("method"), QStringLiteral("manual")},
                  {QStringLiteral("address-data"), QVariant::fromValue(Peers{address(QStringLiteral("10.0.0.2"), 24)})},
                  {QStringLiteral("dns-data"), QStringList{QStringLiteral("10.0.0.1")}},
                  {QStringLiteral("dns-search"), QStringList{QStringLiteral("~")}}}},
                {QStringLiteral("ipv6"), {{QStringLiteral("method"), QStringLiteral("disabled")}}}};
    }

    static Profile wireguardSecrets()
    {
        const Peers peers{{{QStringLiteral("public-key"), QStringLiteral("one")}, {QStringLiteral("preshared-key"), QStringLiteral("psk1")}},
                          {{QStringLiteral("public-key"), QStringLiteral("two")}, {QStringLiteral("preshared-key"), QStringLiteral("psk2")}}};
        return {{QStringLiteral("wireguard"), {{QStringLiteral("private-key"), QStringLiteral("priv")}, {QStringLiteral("peers"), QVariant::fromValue(peers)}}}};
    }

    static Peers peers(const Profile &p)
    {
        return unpack<Peers>(p.value(QStringLiteral("wireguard")).value(QStringLiteral("peers")));
    }

private Q_SLOTS:
    void shown()
    {
        const QVariantMap d = VpnEdit::details(wireguard());
        QCOMPARE(d.value(QStringLiteral("endpoint")).toString(), QStringLiteral("a.example:1"));
        QCOMPARE(d.value(QStringLiteral("address")).toString(), QStringLiteral("10.0.0.2/24"));
        QVERIFY(d.value(QStringLiteral("hasPresharedKey")).toBool());
        QVERIFY(d.value(QStringLiteral("morePeers")).toBool());
        QVERIFY(!d.contains(QStringLiteral("privateKey")));
        const QVariantMap s = VpnEdit::secrets(wireguard(), wireguardSecrets());
        QCOMPARE(s.value(QStringLiteral("privateKey")).toString(), QStringLiteral("priv"));
        QCOMPARE(s.value(QStringLiteral("presharedKey")).toString(), QStringLiteral("psk1"));
    }

    void savedUntouched()
    {
        const Profile before = wireguard();
        const Profile after = VpnEdit::edited(before, wireguardSecrets(), VpnEdit::details(before));
        QCOMPARE(after.value(QStringLiteral("ipv4")), before.value(QStringLiteral("ipv4")));
        QCOMPARE(after.value(QStringLiteral("ipv6")), before.value(QStringLiteral("ipv6")));
        QCOMPARE(after.value(QStringLiteral("connection")), before.value(QStringLiteral("connection")));
        QCOMPARE(after.value(QStringLiteral("wireguard")).value(QStringLiteral("private-key")).toString(), QStringLiteral("priv"));
        QCOMPARE(after.value(QStringLiteral("wireguard")).value(QStringLiteral("mtu")).toUInt(), 1380u);
        QCOMPARE(peers(after).at(0).value(QStringLiteral("preshared-key")).toString(), QStringLiteral("psk1"));
        QCOMPARE(peers(after).at(1).value(QStringLiteral("preshared-key")).toString(), QStringLiteral("psk2"));
    }

    // The preshared key follows the server when its public key is changed.
    void newServer()
    {
        const Profile after = VpnEdit::edited(wireguard(), wireguardSecrets(),
                                              {{QStringLiteral("publicKey"), QStringLiteral("three")}, {QStringLiteral("endpoint"), QStringLiteral("c.example:3")}});
        QCOMPARE(peers(after).at(0).value(QStringLiteral("public-key")).toString(), QStringLiteral("three"));
        QCOMPARE(peers(after).at(0).value(QStringLiteral("preshared-key")).toString(), QStringLiteral("psk1"));
        QCOMPARE(peers(after).at(1).value(QStringLiteral("public-key")).toString(), QStringLiteral("two"));
    }

    void newSecrets()
    {
        const Profile after = VpnEdit::edited(wireguard(), wireguardSecrets(),
                                              {{QStringLiteral("privateKey"), QStringLiteral("new")}, {QStringLiteral("presharedKey"), QString()}});
        QCOMPARE(after.value(QStringLiteral("wireguard")).value(QStringLiteral("private-key")).toString(), QStringLiteral("new"));
        QVERIFY(!peers(after).at(0).contains(QStringLiteral("preshared-key")));
        QVERIFY(!peers(after).at(0).contains(QStringLiteral("preshared-key-flags")));
        QCOMPARE(peers(after).at(1).value(QStringLiteral("preshared-key")).toString(), QStringLiteral("psk2"));
    }

    void addressesAndDns()
    {
        const Profile after = VpnEdit::edited(wireguard(), wireguardSecrets(),
                                              {{QStringLiteral("address"), QStringLiteral("10.0.0.3, fd00::3/64")}, {QStringLiteral("dns"), QStringLiteral("fd00::1")}});
        const QVariantMap v4 = after.value(QStringLiteral("ipv4"));
        const QVariantMap v6 = after.value(QStringLiteral("ipv6"));
        QCOMPARE(unpack<Peers>(v4.value(QStringLiteral("address-data"))), Peers{address(QStringLiteral("10.0.0.3"), 32)});
        QCOMPARE(unpack<Peers>(v6.value(QStringLiteral("address-data"))), Peers{address(QStringLiteral("fd00::3"), 64)});
        QCOMPARE(v6.value(QStringLiteral("method")).toString(), QStringLiteral("manual"));
        QCOMPARE(v6.value(QStringLiteral("dns-data")).toStringList(), QStringList{QStringLiteral("fd00::1")});
        QCOMPARE(v6.value(QStringLiteral("dns-search")).toStringList(), QStringList{QStringLiteral("~")});
        QVERIFY(v4.value(QStringLiteral("dns-data")).toStringList().isEmpty());
        QVERIFY(!v4.contains(QStringLiteral("dns-search")));
    }

    void openVpn()
    {
        const Profile before{{QStringLiteral("connection"), {{QStringLiteral("type"), QStringLiteral("vpn")}}},
                             {QStringLiteral("vpn"),
                              {{QStringLiteral("service-type"), QStringLiteral("org.freedesktop.NetworkManager.openvpn")},
                               {QStringLiteral("data"),
                                QVariant::fromValue(VpnEdit::Strings{{QStringLiteral("remote"), QStringLiteral("a:1194")}, {QStringLiteral("ca"), QStringLiteral("/ca.pem")}})}}}};
        const Profile secrets{{QStringLiteral("vpn"),
                               {{QStringLiteral("secrets"),
                                 QVariant::fromValue(VpnEdit::Strings{{QStringLiteral("password"), QStringLiteral("old")}, {QStringLiteral("cert-pass"), QStringLiteral("key")}})}}}};
        const auto strings = [](const Profile &p, const char *key) {
            return unpack<VpnEdit::Strings>(p.value(QStringLiteral("vpn")).value(QString::fromLatin1(key)));
        };
        const Profile kept = VpnEdit::edited(before, secrets, {{QStringLiteral("endpoint"), QStringLiteral("b:443:tcp")}});
        QCOMPARE(strings(kept, "data").value(QStringLiteral("remote")), QStringLiteral("b:443:tcp"));
        QCOMPARE(strings(kept, "data").value(QStringLiteral("ca")), QStringLiteral("/ca.pem"));
        QCOMPARE(strings(kept, "secrets").value(QStringLiteral("password")), QStringLiteral("old"));
        const Profile changed = VpnEdit::edited(before, secrets, {{QStringLiteral("password"), QStringLiteral(" new ")}});
        QCOMPARE(strings(changed, "secrets").value(QStringLiteral("password")), QStringLiteral(" new "));
        QCOMPARE(strings(changed, "secrets").value(QStringLiteral("cert-pass")), QStringLiteral("key"));
    }
};

QTEST_GUILESS_MAIN(VpnEditTest)
#include "vpnedit_test.moc"
