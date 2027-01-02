/*
    SPDX-FileCopyrightText: 2025 Martin Riethmayer <ripper@freakmail.de>
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "slowkeys.h"

#include <effect/effect.h>
#include <effect/effecthandler.h>

#include <functional>

namespace Vergos
{

SlowKeys::SlowKeys()
    // Ahead of sticky keys, as in KWin's own order, so a brushed Shift is
    // never latched.
    : KWin::InputEventFilter(KWin::InputFilterOrder::BounceKeys)
    , m_configWatcher(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kaccessrc"))))
{
    const QLatin1String groupName("Keyboard");
    connect(m_configWatcher.get(), &KConfigWatcher::configChanged, this, [this, groupName](const KConfigGroup &group) {
        if (group.name() == groupName) {
            loadConfig(group);
        }
    });
    loadConfig(m_configWatcher->config()->group(groupName));
}

void SlowKeys::loadConfig(const KConfigGroup &group)
{
    KWin::input()->uninstallInputEventFilter(this);

    if (group.readEntry<bool>("SlowKeys", false)) {
        KWin::input()->installInputEventFilter(this);
        m_delay = std::chrono::milliseconds(group.readEntry<int>("SlowKeysDelay", 500));
        m_pressBeep = group.readEntry<bool>("SlowKeysPressBeep", false);
        m_acceptBeep = group.readEntry<bool>("SlowKeysAcceptBeep", false);
        m_rejectBeep = group.readEntry<bool>("SlowKeysRejectBeep", false);
    } else {
        m_keys.clear();
    }
}

void SlowKeys::ring() const
{
    if (KWin::effects) {
        if (auto effect = KWin::effects->provides(KWin::Effect::SystemBell)) {
            effect->perform(KWin::Effect::SystemBell, {});
        }
    }
}

bool SlowKeys::keyboardKey(KWin::KeyboardKeyEvent *event)
{
    if (m_accepting) {
        return false;
    }
    const auto now = std::chrono::steady_clock::now();
    const quint32 code = event->nativeScanCode;

    switch (event->state) {
    case KWin::KeyboardKeyState::Pressed: {
        Key &key = m_keys[code];
        key.pressed = now;
        key.accepted = false;
        // Taken from the timer and not from key repeat: Super, Shift, Ctrl
        // and Alt never repeat, so Super alone never opened Start (#766),
        // and with repeat off no key would be taken at all.
        key.timer = std::make_shared<QTimer>();
        key.timer->setSingleShot(true);
        key.timer->setTimerType(Qt::PreciseTimer);
        connect(key.timer.get(), &QTimer::timeout, this, [this, press = *event] {
            accept(press);
        });
        key.timer->start(m_delay);
        if (m_pressBeep) {
            ring();
        }
        return true;
    }
    case KWin::KeyboardKeyState::Repeated: {
        const auto it = m_keys.find(code);
        if (it == m_keys.end()) {
            return false;
        }
        if (!it->accepted || now - it->pressed < m_delay) {
            return true;
        }
        it->pressed = now;
        return false;
    }
    case KWin::KeyboardKeyState::Released: {
        const auto it = m_keys.find(code);
        if (it == m_keys.end()) {
            return false;
        }
        const bool accepted = it->accepted;
        m_keys.erase(it);
        if (!accepted && m_rejectBeep) {
            ring();
        }
        return !accepted;
    }
    }
    return false;
}

void SlowKeys::accept(KWin::KeyboardKeyEvent press)
{
    const auto it = m_keys.find(press.nativeScanCode);
    if (it == m_keys.end()) {
        return;
    }
    it->accepted = true;
    it->pressed = std::chrono::steady_clock::now();
    if (m_acceptBeep) {
        ring();
    }
    // The keyboard may have been unplugged while the key was held.
    press.device = nullptr;
    press.timestamp = std::chrono::duration_cast<std::chrono::microseconds>(it->pressed.time_since_epoch());
    m_accepting = true;
    KWin::input()->processFilters(std::bind(&KWin::InputEventFilter::keyboardKey, std::placeholders::_1, &press));
    m_accepting = false;
}

}

#include "moc_slowkeys.cpp"
