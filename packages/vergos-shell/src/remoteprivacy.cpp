/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "remoteprivacy.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QVariantMap>

namespace
{

const QString service = QStringLiteral("org.kde.KWin");
const QString path = QStringLiteral("/Vergos/RemotePrivacy");
const QString interface = QStringLiteral("org.vergos.RemotePrivacy");

}

RemotePrivacy::RemotePrivacy(QObject *parent)
    : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(service, path, interface, QStringLiteral("Changed"), this, SLOT(update(bool,bool)));
    auto get = QDBusMessage::createMethodCall(service, path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
    get << interface;
    auto watcher = new QDBusPendingCallWatcher(bus.asyncCall(get), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        if (!reply.isError()) {
            update(reply.value().value(QStringLiteral("Active")).toBool(), reply.value().value(QStringLiteral("Watched")).toBool());
        }
    });
}

void RemotePrivacy::update(bool active, bool watched)
{
    if (active == m_active && watched == m_watched) {
        return;
    }
    m_active = active;
    m_watched = watched;
    Q_EMIT changed();
}

void RemotePrivacy::setActive(bool active)
{
    QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(service, path, interface, active ? QStringLiteral("Start") : QStringLiteral("Stop")));
}
