/*
    SPDX-FileCopyrightText: 2025 Martin Riethmayer <ripper@freakmail.de>
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <input.h>
#include <input_event.h>
#include <plugin.h>

#include <KConfigWatcher>

#include <QHash>
#include <QTimer>

#include <chrono>
#include <memory>

namespace Vergos
{

// KWin's slow keys filter from after Plasma 6.5, on KWin 6.3's API. It
// reads the keys kcm_access and Settings write (kaccessrc [Keyboard]
// SlowKeys, SlowKeysDelay and the three beeps), so it follows Settings >
// Accessibility live, in the session, on the lock screen and on the
// sign-in screen alike. A press is held back until the key has been down
// for the delay, and then sent on to the filters after this one.
class SlowKeys : public KWin::Plugin, public KWin::InputEventFilter
{
    Q_OBJECT

public:
    SlowKeys();

    bool keyboardKey(KWin::KeyboardKeyEvent *event) override;

private:
    struct Key {
        std::chrono::steady_clock::time_point pressed;
        bool accepted = false;
        std::shared_ptr<QTimer> timer;
    };

    void loadConfig(const KConfigGroup &group);
    void ring() const;
    void accept(KWin::KeyboardKeyEvent press);

    KConfigWatcher::Ptr m_configWatcher;
    std::chrono::milliseconds m_delay{500};
    bool m_pressBeep = false;
    bool m_acceptBeep = false;
    bool m_rejectBeep = false;
    bool m_accepting = false;
    // By the key itself: what it types changes with Shift, so a press and
    // its release would not always match.
    QHash<quint32, Key> m_keys;
};

}
