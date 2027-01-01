/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <input.h>
#include <plugin.h>

#include <QDBusMessage>
#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QVariantMap>

#include <memory>

class QQmlEngine;
class QQuickWindow;

namespace KWin
{
class Window;
}

namespace Vergos
{

// The window menu of MenusShell.dc ("Window title bar"): Minimise,
// Maximise, Snap, Move to desktop, Keep on top, Move and Close, drawn with
// the shared VERGOS menu instead of KWin's widget menu. It opens on a
// right click on a title bar KWin draws, on the shortcut KWin calls
// "Window Operations Menu" (Alt+Space in VERGOS), and over D-Bus
// (org.vergos.WindowMenu ShowAtPointer) for the apps that draw their own
// title bar with Vergos.UI.
class WindowMenu : public KWin::Plugin, public KWin::InputEventFilter
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.vergos.WindowMenu")

public:
    WindowMenu();
    ~WindowMenu() override;

    bool pointerButton(KWin::PointerButtonEvent *event) override;

    // Called by WindowMenu.qml when a row is chosen.
    Q_INVOKABLE void act(const QString &action, const QVariant &argument = {});

public Q_SLOTS:
    Q_SCRIPTABLE void ShowAtPointer();
    // A double click on a resize edge, as on Windows: top or bottom stretches
    // the window under the pointer to the screen's height, left or right to
    // its width, a corner fills the screen. For apps that draw their own
    // frame with Vergos.UI (ResizeHandles); edges is Qt::Edges.
    Q_SCRIPTABLE void MaximizeEdgeAtPointer(int edges);
    // Messages turns from a panel at the side into a window and back without
    // a jump, for which Wayland gives an app no way of its own. The next
    // window the caller opens takes a place it has drawn already: it comes
    // up there, with no opening of its own. Giving a place says where the
    // caller's window is, and that it will go without a closing. All within
    // the work area of the window's screen: x, y, width, height, then the
    // work area's own width and height, which are 0 without a window.
    Q_SCRIPTABLE void TakePlace(double x, double y, const QDBusMessage &message);
    Q_SCRIPTABLE QList<double> GivePlace(const QDBusMessage &message);

private:
    void takeOverShortcut();
    void showForActive();
    void show(KWin::Window *window, const QPointF &position);
    QVariantMap describe(KWin::Window *window) const;
    void windowAdded(KWin::Window *window);
    bool ensureView();
    bool edgeDoubleClick(KWin::PointerButtonEvent *event);
    void maximizeForEdges(KWin::Window *window, Qt::Edges edges);

    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QQuickWindow> m_view;
    // The last press in the resize margin of a window that draws its own
    // frame, to tell a double click there.
    QElapsedTimer m_edgeClick;
    // Where the next window of these programs goes, by process.
    QHash<uint, QPointF> m_places;
    QPointer<KWin::Window> m_edgeWindow;
    Qt::Edges m_edgeEdges;
    QPointF m_edgePosition;
    bool m_swallowLeftRelease = false;
    QPointer<KWin::Window> m_window;
    bool m_swallowRelease = false;
};

}
