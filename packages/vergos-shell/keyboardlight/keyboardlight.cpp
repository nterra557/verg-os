/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "keyboardlight.h"

#include <input.h>
#include <input_event.h>

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QFile>

namespace Vergos
{

namespace
{
const QString service = QStringLiteral("org.kde.Solid.PowerManagement");
const QString path = QStringLiteral("/org/kde/Solid/PowerManagement/Actions/KeyboardBrightnessControl");
const QString interface = QStringLiteral("org.kde.Solid.PowerManagement.Actions.KeyboardBrightnessControl");

const QString upower = QStringLiteral("org.freedesktop.UPower");
const QString upowerLight = QStringLiteral("/org/freedesktop/UPower/KbdBacklight");
const QString upowerLightInterface = QStringLiteral("org.freedesktop.UPower.KbdBacklight");

// There while the light was last turned off by hand (kbd-backlight-default).
const QString offNote = QStringLiteral("/var/lib/vergos/keyboard-light-off");

// Until Settings has been changed: the wait Windows laptops commonly ship
// with. Settings shows the same.
constexpr int defaultSeconds = 30;

QDBusMessage call(const QString &method)
{
    return QDBusMessage::createMethodCall(service, path, interface, method);
}

void setBrightness(int value)
{
    // Silent: no brightness pop-up for a light going off or on by itself.
    QDBusMessage message = call(QStringLiteral("setKeyboardBrightnessSilent"));
    message << value;
    QDBusConnection::sessionBus().asyncCall(message);
}
}

KeyboardLight::KeyboardLight()
    : m_configWatcher(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("vergosrc"))))
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &KeyboardLight::turnOff);
    connect(m_configWatcher.get(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == QLatin1String("KeyboardLight")) {
            loadConfig();
        }
    });
    loadConfig();

    m_off = m_noted = QFile::exists(offNote);
    // A light turned through its steps is noted once, where it ends up.
    m_tell.setSingleShot(true);
    m_tell.setInterval(1000);
    connect(&m_tell, &QTimer::timeout, this, &KeyboardLight::tellChoice);
    QDBusConnection::systemBus().connect(upower, upowerLight, upowerLightInterface, QStringLiteral("BrightnessChangedWithSource"),
                                         this, SLOT(lightChanged(int,QString)));
}

KeyboardLight::~KeyboardLight()
{
    if (m_installed) {
        KWin::input()->uninstallInputEventSpy(this);
    }
}

void KeyboardLight::loadConfig()
{
    const int seconds = m_configWatcher->config()->group(QStringLiteral("KeyboardLight")).readEntry("OffAfter", defaultSeconds);
    // A light already off for the old wait comes back on at once.
    activity();
    if (seconds > 0) {
        m_timer.setInterval(seconds * 1000);
        if (!m_installed) {
            KWin::input()->installInputEventSpy(this);
            m_installed = true;
        }
        m_timer.start();
    } else {
        m_timer.stop();
        if (m_installed) {
            KWin::input()->uninstallInputEventSpy(this);
            m_installed = false;
        }
    }
}

void KeyboardLight::activity()
{
    if (m_saved >= 0) {
        setBrightness(m_saved);
        m_saved = -1;
    }
    if (m_installed) {
        m_timer.start();
    }
}

void KeyboardLight::turnOff()
{
    // A PC without a keyboard light has no maximum; one turned off by hand
    // stays as it is. Asked without waiting, so KWin never blocks on it.
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call(QStringLiteral("keyboardBrightness"))), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        const QDBusPendingReply<int> reply = *watcher;
        // Typing again before the answer came back keeps the light on.
        if (reply.isError() || reply.value() <= 0 || m_timer.isActive()) {
            return;
        }
        m_saved = reply.value();
        setBrightness(0);
    });
}

void KeyboardLight::lightChanged(int value, const QString &source)
{
    const bool byFirmware = source == QLatin1String("internal");
    const auto off = m_choice.changed(value, byFirmware, QDateTime::currentMSecsSinceEpoch());
    if (!off) {
        return;
    }
    if (!byFirmware || !*off) {
        choose(*off);
        return;
    }
    // Some laptops turn the light off themselves as the lid closes.
    QDBusMessage lid = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
                                                      QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    lid << QStringLiteral("org.freedesktop.login1.Manager") << QStringLiteral("LidClosed");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(lid), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *watcher;
        if (reply.isError() || !reply.value().variant().toBool()) {
            choose(true);
        }
    });
}

void KeyboardLight::choose(bool off)
{
    m_off = off;
    m_tell.start();
}

void KeyboardLight::tellChoice()
{
    if (m_off == m_noted) {
        return;
    }
    m_noted = m_off;
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
                                                          QStringLiteral("org.freedesktop.systemd1.Manager"), QStringLiteral("StartUnit"));
    message << (m_off ? QStringLiteral("vergos-keyboard-light@off.service") : QStringLiteral("vergos-keyboard-light@on.service"))
            << QStringLiteral("replace");
    message.setInteractiveAuthorizationAllowed(false);
    QDBusConnection::systemBus().asyncCall(message);
}

void KeyboardLight::pointerMotion(KWin::PointerMotionEvent *)
{
    activity();
}

void KeyboardLight::pointerButton(KWin::PointerButtonEvent *)
{
    activity();
}

void KeyboardLight::pointerAxis(KWin::PointerAxisEvent *)
{
    activity();
}

void KeyboardLight::keyboardKey(KWin::KeyboardKeyEvent *event)
{
    switch (event->key) {
    case Qt::Key_KeyboardLightOnOff:
    case Qt::Key_KeyboardBrightnessUp:
    case Qt::Key_KeyboardBrightnessDown:
        m_choice.keyPressed(QDateTime::currentMSecsSinceEpoch());
        break;
    default:
        break;
    }
    activity();
}

void KeyboardLight::touchDown(qint32, const QPointF &, std::chrono::microseconds)
{
    activity();
}

}
