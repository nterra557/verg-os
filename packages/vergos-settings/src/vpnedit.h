#pragma once

#include "netshared.h"

#include <QString>
#include <QVariantMap>

// Changing what is inside a saved WireGuard or OpenVPN connection: what the
// form in Settings shows of NetworkManager's profile, and the profile that
// comes back from the form. Everything the form doesn't have (the other
// peers, routes, certificates, options from the provider's file) is handed
// back as it came.
namespace VpnEdit
{
using Strings = QMap<QString, QString>;

// The nested types have to be known to QtDBus before a profile that holds
// them can be sent.
void registerTypes();

// "wireguard", "openvpn", or "" for a VPN of another make, which can't be
// edited here.
QString kind(const NetShared::Profile &profile);

// {kind, endpoint, publicKey, address, dns, allowedIps, hasPresharedKey,
// morePeers (true when there are others, which the form leaves alone)}. No
// secret is in it.
QVariantMap details(const NetShared::Profile &profile);

// {privateKey, presharedKey} or {password}, from GetSecrets' answer.
QVariantMap secrets(const NetShared::Profile &profile, const NetShared::Profile &secrets);

// The profile with the form's details in it. secrets is GetSecrets' answer:
// NetworkManager keeps the saved ones only when it is handed none at all, so
// they always go back with the rest. A detail that isn't in the map stays
// as it is.
NetShared::Profile edited(NetShared::Profile profile, const NetShared::Profile &secrets, const QVariantMap &details);
}
