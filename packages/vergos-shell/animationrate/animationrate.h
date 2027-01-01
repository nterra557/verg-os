/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <plugin.h>

namespace KWin
{
class Output;
}

namespace Vergos
{

// What KWin draws with Qt Quick (Task view, the Alt+Tab switcher, the snap
// layouts) is moved on by Qt's animation clock, not by the monitor. KWin
// tells Qt nothing about how fast its monitors are, so Qt assumes 60 Hz, and
// on a faster monitor those animations are choppy beside the rest.
//
// The clock follows the fastest monitor in use: there is one for all of
// KWin, and a slower monitor simply shows fewer of its steps. It only runs
// while something is moving.
class AnimationRate : public KWin::Plugin
{
    Q_OBJECT

public:
    AnimationRate();

private:
    void watch(KWin::Output *output);
    void update();
};

}
