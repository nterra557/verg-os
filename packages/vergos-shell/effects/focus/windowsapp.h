/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <wayland/surface.h>
#include <window.h>

// Shared by the corner effect and the Windows mode border, so both agree on
// which windows are Windows mode's.
namespace KWin::Vergos
{

// A window of vergos-rdp, the Windows mode client: vergos-winmode-<app> for
// the apps Windows mode knows, windows-<program> for the rest.
inline bool isWindowsApp(const Window *window)
{
    const QString app = window->desktopFileName();
    return app.startsWith(QLatin1String("vergos-winmode-")) || app.startsWith(QLatin1String("windows-"));
}

// vergos-rdp marks a window solid (its opaque region) only while it shows a
// Windows app's own rectangular picture: never while it is a layered window such as a splash screen with its own shape and see-through
// pixels, or a menu.
inline bool isSolid(const Window *window)
{
    const SurfaceInterface *surface = window->surface();
    return surface && !surface->opaque().isEmpty();
}

}
