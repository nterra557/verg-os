#pragma once

#include <QByteArray>
#include <QDBusConnection>
#include <QDBusPendingCall>

#include <functional>

// Windows makes its Remote Desktop certificate again every six months, after
// it is renamed, and when it is set up again. VERGOS remembers the last one
// and FreeRDP refuses any other.
//
// Whether a new one is Windows' own is asked of Windows mode's system
// service, which asks Windows through the virtual PC's own channel, never
// over the network the certificate came from. Anything but a clear yes (no
// service, no answer, Windows doesn't know it) is a no.
namespace certificate
{
// Asks about a certificate by its SHA-256 fingerprint.
QDBusPendingCall ask(const QByteArray &sha256, const QDBusConnection &bus = QDBusConnection::systemBus());
// What a finished ask() was told.
bool isWindowsOwn(const QDBusPendingCall &answer);
// ask() and its answer on a thread that may wait, never the main one; no
// when stopped() says to give up first.
bool waitForOwn(const QByteArray &sha256, const std::function<bool()> &stopped, const QDBusConnection &bus = QDBusConnection::systemBus());
}
