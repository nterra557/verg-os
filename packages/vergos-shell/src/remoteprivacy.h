/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QObject>
#include <QQmlEngine>

// Black monitors while this PC is used from elsewhere, for Quick Settings'
// tile. vergos-shell's vergos_remoteprivacy KWin plugin does the work and
// answers on org.kde.KWin /Vergos/RemotePrivacy; without it both are false.
class RemotePrivacy : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool active READ active NOTIFY changed)
    // Someone is watching a monitor of this PC over a screen cast.
    Q_PROPERTY(bool watched READ watched NOTIFY changed)

public:
    explicit RemotePrivacy(QObject *parent = nullptr);

    bool active() const { return m_active; }
    bool watched() const { return m_watched; }

    Q_INVOKABLE void setActive(bool active);

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void update(bool active, bool watched);

private:
    bool m_active = false;
    bool m_watched = false;
};
