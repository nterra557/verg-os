/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "animationrate.h"

#include <core/output.h>
#include <workspace.h>

#include <QGuiApplication>
#include <QScreen>

#include <private/qabstractanimation_p.h>
#include <qpa/qwindowsysteminterface.h>

namespace Vergos
{

AnimationRate::AnimationRate()
{
    connect(KWin::workspace(), &KWin::Workspace::outputAdded, this, [this](KWin::Output *output) {
        watch(output);
        update();
    });
    connect(KWin::workspace(), &KWin::Workspace::outputsChanged, this, &AnimationRate::update);
    // A screen is added to Qt on its own signal, which may come after ours.
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &AnimationRate::update);
    const auto outputs = KWin::workspace()->outputs();
    for (KWin::Output *output : outputs) {
        watch(output);
    }
    update();
}

void AnimationRate::watch(KWin::Output *output)
{
    connect(output, &KWin::Output::currentModeChanged, this, &AnimationRate::update);
}

void AnimationRate::update()
{
    // In millihertz.
    int fastest = 60000;
    const auto outputs = KWin::workspace()->outputs();
    for (const KWin::Output *output : outputs) {
        fastest = std::max<int>(fastest, output->refreshRate());
    }

    // Whole milliseconds, so rounded down: a clock a little faster than the
    // monitor gives every frame a step of its own.
    QUnifiedTimer::instance()->setTimingInterval(std::max(1, 1000000 / fastest));

    // Windows drawn by Qt itself, as the switcher is, take their rate from
    // the first screen.
    const auto screens = qGuiApp->screens();
    for (QScreen *screen : screens) {
        QWindowSystemInterface::handleScreenRefreshRateChange(screen, fastest / 1000.0);
    }
}

}

#include "moc_animationrate.cpp"
