/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <optional>

#include <QtGlobal>

namespace Vergos
{

// Tells someone turning the keyboard light off, or on, from everything that
// does so by itself: the wait without use, a dimmed or dark screen, the lid,
// sleep. Those all set the light through UPower with no light key pressed.
class LightChoice
{
public:
    // A key for the keyboard light went down; what it does follows at once.
    void keyPressed(qint64 now)
    {
        m_pressed = now;
    }

    // The light changed. byFirmware is a light key the keyboard handles
    // itself, which never shows up as a key press.
    // Whether it was turned off (true) or on (false) by hand, or neither.
    std::optional<bool> changed(int value, bool byFirmware, qint64 now) const
    {
        if (!byFirmware && (m_pressed < 0 || now - m_pressed > window)) {
            return std::nullopt;
        }
        return value <= 0;
    }

private:
    static constexpr qint64 window = 1500;
    qint64 m_pressed = -1;
};

}
