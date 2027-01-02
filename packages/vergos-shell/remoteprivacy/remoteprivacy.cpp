/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "remoteprivacy.h"

#include <core/inputdevice.h>
#include <core/output.h>
#include <cursor.h>
#include <effect/effecthandler.h>
#include <input.h>
#include <input_event.h>
#include <main.h>
#include <screenlockerwatcher.h>
#include <workspace.h>

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QDynamicPropertyChangeEvent>
#include <QFile>
#include <QStandardPaths>

#include <algorithm>

namespace Vergos
{

using namespace std::chrono_literals;

namespace
{
const char blackoutProperty[] = "_vergos_blackout";
const char viewersProperty[] = "_vergos_viewers";
const QString objectPath = QStringLiteral("/Vergos/RemotePrivacy");

// Left behind only if KWin stops while the screens are black.
QString markPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/vergos-remote-privacy");
}

void lock()
{
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("/ScreenSaver"),
                                                       QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("Lock"));
    QDBusConnection::sessionBus().asyncCall(call);
}

// RustDesk runs its connection manager for as long as someone is connected.
bool rustDeskConnected()
{
    const QStringList processes = QDir(QStringLiteral("/proc")).entryList({QStringLiteral("[0-9]*")}, QDir::Dirs);
    for (const QString &process : processes) {
        QFile file(QStringLiteral("/proc/%1/cmdline").arg(process));
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QList<QByteArray> words = file.readAll().split('\0');
        const QByteArray program = words.value(0);
        if (program.mid(program.lastIndexOf('/') + 1) != "rustdesk") {
            continue;
        }
        if (words.contains("--cm") || words.contains("--cm-no-ui")) {
            return true;
        }
    }
    return false;
}

// Keys sent by the person who is connected, rather than typed on this PC.
bool fromElsewhere(const KWin::InputDevice *device)
{
    if (!device) {
        return true;
    }
    const QString name = device->name().toLower();
    return name.contains(QLatin1String("rustdesk")) || name.contains(QLatin1String("uinput")) || name.contains(QLatin1String("fake"))
        || name.contains(QLatin1String("eis")) || name.contains(QLatin1String("libei"));
}
}

RemotePrivacy::RemotePrivacy()
    : m_config(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("vergosrc"))))
{
    m_gone.setSingleShot(true);
    m_gone.setInterval(5s);
    connect(&m_gone, &QTimer::timeout, this, &RemotePrivacy::lockAndStop);
    m_escape.setSingleShot(true);
    m_escape.setInterval(3s);
    connect(&m_escape, &QTimer::timeout, this, &RemotePrivacy::lockAndStop);
    m_locking.setSingleShot(true);
    m_locking.setInterval(3s);
    connect(&m_locking, &QTimer::timeout, this, &RemotePrivacy::Stop);
    m_looking.setInterval(1s);
    connect(&m_looking, &QTimer::timeout, this, &RemotePrivacy::startByItself);

    connect(m_config.get(), &KConfigWatcher::configChanged, this, &RemotePrivacy::loadConfig);
    loadConfig();

    connect(KWin::kwinApp()->screenLockerWatcher(), &KWin::ScreenLockerWatcher::locked, this, [this](bool locked) {
        if (locked && m_locking.isActive()) {
            Stop();
        }
    });

    connect(KWin::workspace(), &KWin::Workspace::outputsChanged, this, &RemotePrivacy::follow);
    follow();

    QDBusConnection::sessionBus().registerObject(objectPath, this, QDBusConnection::ExportScriptableContents | QDBusConnection::ExportAllProperties);

    if (QFile::exists(markPath())) {
        QFile::remove(markPath());
        lock();
    }
}

RemotePrivacy::~RemotePrivacy()
{
    QDBusConnection::sessionBus().unregisterObject(objectPath);
}

void RemotePrivacy::loadConfig()
{
    m_automatic = m_config->config()->group(QStringLiteral("RemotePrivacy")).readEntry("Automatic", false);
}

bool RemotePrivacy::watched() const
{
    // Without graphics acceleration KWin draws straight to the monitor and
    // can't keep it black, so this must not say it does.
    if (!KWin::effects || !KWin::effects->isOpenGLCompositing()) {
        return false;
    }
    const QList<KWin::Output *> outputs = KWin::workspace()->outputs();
    return std::ranges::any_of(outputs, [](const KWin::Output *output) {
        return output->property(viewersProperty).toInt() > 0;
    });
}

void RemotePrivacy::follow()
{
    const QList<KWin::Output *> outputs = KWin::workspace()->outputs();
    for (KWin::Output *output : outputs) {
        output->removeEventFilter(this);
        output->installEventFilter(this);
    }
    if (m_active) {
        // A monitor plugged in meanwhile is one more that would show it all.
        setBlack(true);
    }
    viewersChanged();
}

bool RemotePrivacy::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::DynamicPropertyChange
        && static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == viewersProperty) {
        QMetaObject::invokeMethod(this, &RemotePrivacy::viewersChanged, Qt::QueuedConnection);
    }
    return KWin::Plugin::eventFilter(watched, event);
}

void RemotePrivacy::viewersChanged()
{
    const bool now = watched();
    if (now == m_wasWatched) {
        return;
    }
    m_wasWatched = now;
    if (now) {
        m_gone.stop();
        if (m_automatic && !m_active) {
            // The connection manager can come up a moment after the picture.
            m_looks = 0;
            m_looking.start();
            startByItself();
        }
    } else {
        m_looking.stop();
        if (m_active) {
            // Changing resolution or monitor ends one cast and starts another.
            m_gone.start();
        }
    }
    Q_EMIT Changed(m_active, now);
}

void RemotePrivacy::startByItself()
{
    if (rustDeskConnected()) {
        m_looking.stop();
        Start();
    } else if (++m_looks > 10) {
        m_looking.stop();
    }
}

bool RemotePrivacy::Start()
{
    if (m_active) {
        return true;
    }
    if (!watched()) {
        return false;
    }
    QFile mark(markPath());
    if (mark.open(QIODevice::WriteOnly)) {
        mark.close();
    }
    m_active = true;
    setBlack(true);
    KWin::input()->installInputEventSpy(this);
    Q_EMIT Changed(true, true);
    return true;
}

void RemotePrivacy::lockAndStop()
{
    if (!m_active) {
        return;
    }
    if (KWin::kwinApp()->screenLockerWatcher()->isLocked()) {
        Stop();
        return;
    }
    // Black until the lock screen is up, or what was open would flash by.
    m_locking.start();
    lock();
}

void RemotePrivacy::Stop()
{
    m_gone.stop();
    m_escape.stop();
    m_locking.stop();
    if (!m_active) {
        return;
    }
    m_active = false;
    KWin::input()->uninstallInputEventSpy(this);
    setBlack(false);
    QFile::remove(markPath());
    Q_EMIT Changed(false, watched());
}

void RemotePrivacy::setBlack(bool black)
{
    const QList<KWin::Output *> outputs = KWin::workspace()->outputs();
    for (KWin::Output *output : outputs) {
        output->setProperty(blackoutProperty, black);
    }
    // Moves the pointer off its own hardware plane, or back on to it.
    Q_EMIT KWin::Cursors::self()->currentCursorChanged(KWin::Cursors::self()->currentCursor());
    if (KWin::effects) {
        KWin::effects->addRepaintFull();
    }
}

void RemotePrivacy::keyboardKey(KWin::KeyboardKeyEvent *event)
{
    if (fromElsewhere(event->device)) {
        return;
    }
    if (event->key != Qt::Key_Escape || event->state == KWin::KeyboardKeyState::Released) {
        m_escape.stop();
    } else if (event->state == KWin::KeyboardKeyState::Pressed) {
        m_escape.start();
    }
}

}

#include "moc_remoteprivacy.cpp"
