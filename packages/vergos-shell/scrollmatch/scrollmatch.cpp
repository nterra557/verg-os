/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "scrollmatch.h"
#include "toolkit.h"

#include <core/inputdevice.h>
#include <pointer_input.h>

#include <KConfigGroup>
#include <KSharedConfig>

#include <QPointer>

namespace Vergos
{

namespace
{
const char factorProperty[] = "_vergos_scroll_factor";
const QString group = QStringLiteral("Vergos-ScrollMatch");
}

ScrollMatch::ScrollMatch()
    : KWin::InputEventFilter(KWin::InputFilterOrder::WindowAction)
    , m_config(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kwinrc"))))
{
    m_reader.setMaxThreadCount(1);
    readConfig();
    connect(m_config.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &changed) {
        if (changed.name() == group) {
            readConfig();
        }
    });
    KWin::input()->installInputEventFilter(this);
}

ScrollMatch::~ScrollMatch()
{
    m_reader.waitForDone();
    if (KWin::input()) {
        KWin::input()->uninstallInputEventFilter(this);
    }
}

void ScrollMatch::readConfig()
{
    m_on = m_config->config()->group(group).readEntry("Enabled", true);
}

void ScrollMatch::look(KWin::Window *window)
{
    if (!window || window->isDeleted() || window->property(factorProperty).isValid()) {
        return;
    }
    window->setProperty(factorProperty, Toolkit::unchanged);
    // The desktop's own panels and menus stay as they are. An X11 app gets
    // its scrolling from Xwayland, in steps nobody has measured.
    if (window->isInternal() || !(window->isNormalWindow() || window->isDialog()) || window->inherits("KWin::X11Window")) {
        return;
    }
    const QString names = (window->resourceClass() + QLatin1Char(' ') + window->desktopFileName()).toLower();
    if (const double factor = Toolkit::fromNames(names); factor > 0) {
        window->setProperty(factorProperty, factor);
        return;
    }
    m_reader.start([this, window = QPointer<KWin::Window>(window), pid = window->pid()] {
        const double factor = Toolkit::ofProcess(pid);
        if (factor <= 0) {
            return;
        }
        QMetaObject::invokeMethod(
            this,
            [window, factor] {
                if (window) {
                    window->setProperty(factorProperty, factor);
                }
            },
            Qt::QueuedConnection);
    });
}

bool ScrollMatch::pointerMotion(KWin::PointerMotionEvent *event)
{
    Q_UNUSED(event)
    if (m_on) {
        look(KWin::input()->pointer()->hover());
    }
    return false;
}

bool ScrollMatch::pointerAxis(KWin::PointerAxisEvent *event)
{
    // Sideways stays as it is: apps go back and forward on it past a
    // distance of their own. Ctrl zooms, by the same measure everywhere.
    if (!m_on || event->source != KWin::PointerAxisSource::Finger || event->orientation != Qt::Vertical || event->delta == 0
        || event->modifiers != Qt::NoModifier) {
        return false;
    }
    KWin::Window *window = KWin::input()->pointer()->hover();
    look(window);
    if (window) {
        event->delta *= window->property(factorProperty).toDouble();
    }
    return false;
}

}
