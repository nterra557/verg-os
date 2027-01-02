/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <input_event_spy.h>
#include <plugin.h>

#include <KConfigWatcher>

#include <QTimer>

namespace KWin
{
class Output;
}

namespace Vergos
{

// Keeps every monitor of this PC black while someone uses it from elsewhere
// (RustDesk's privacy mode, which needs a newer KWin than ours). Our KWin
// patch 40-vergos-black-monitor does the drawing, after the picture the
// other side sees has been copied; this says when.
//
// It only ever runs while a screen cast shows a monitor, so nobody can be
// left with a black screen: when the last cast ends the session is locked and
// the picture comes back. Holding Esc on this PC's own keyboard for three
// seconds does the same, for whoever is sitting at it.
class RemotePrivacy : public KWin::Plugin, public KWin::InputEventSpy
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.vergos.RemotePrivacy")
    Q_PROPERTY(bool Active READ active)
    Q_PROPERTY(bool Watched READ watched)

public:
    RemotePrivacy();
    ~RemotePrivacy() override;

    bool active() const
    {
        return m_active;
    }
    bool watched() const;

    void keyboardKey(KWin::KeyboardKeyEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

public Q_SLOTS:
    // False when nobody is watching the screen from elsewhere.
    Q_SCRIPTABLE bool Start();
    Q_SCRIPTABLE void Stop();

Q_SIGNALS:
    Q_SCRIPTABLE void Changed(bool active, bool watched);

private:
    void follow();
    void viewersChanged();
    void startByItself();
    void lockAndStop();
    void setBlack(bool black);
    void loadConfig();

    KConfigWatcher::Ptr m_config;
    QTimer m_gone;
    QTimer m_escape;
    QTimer m_locking;
    QTimer m_looking;
    int m_looks = 0;
    bool m_automatic = false;
    bool m_active = false;
    bool m_wasWatched = false;
};

}
