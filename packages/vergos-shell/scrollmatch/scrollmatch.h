/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <input.h>
#include <input_event.h>
#include <plugin.h>
#include <window.h>

#include <KConfigWatcher>

#include <QThreadPool>

namespace Vergos
{

// Two fingers on the touchpad scroll about as far in every app. KWin's own
// scrolling speed for the touchpad still comes first, so one setting moves
// them all.
class ScrollMatch : public KWin::Plugin, public KWin::InputEventFilter
{
    Q_OBJECT

public:
    ScrollMatch();
    ~ScrollMatch() override;

    bool pointerMotion(KWin::PointerMotionEvent *event) override;
    bool pointerAxis(KWin::PointerAxisEvent *event) override;

private:
    void readConfig();
    // Works out the app's factor before the fingers first scroll it.
    void look(KWin::Window *window);

    KConfigWatcher::Ptr m_config;
    QThreadPool m_reader;
    bool m_on = true;
};

}
