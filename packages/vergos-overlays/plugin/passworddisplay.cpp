#include "passworddisplay.h"

#include "maindisplay.h"

#include <LayerShellQt/Window>

#include <QGuiApplication>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>

#include <algorithm>

namespace
{
class Shared : public QObject
{
    Q_OBJECT

public:
    // Kept for the life of the process, as MainDisplay is.
    static Shared *instance()
    {
        static Shared *shared = new Shared;
        return shared;
    }

    // The display someone clicked on, if any.
    QString chosen;
    int account = -1;

Q_SIGNALS:
    void changed();
    void accountChanged();

private:
    Shared()
    {
        connect(MainDisplay::instance(), &MainDisplay::changed, this, &Shared::changed);
        const auto watch = [this](QScreen *screen) {
            connect(screen, &QScreen::geometryChanged, this, &Shared::changed);
        };
        const auto screens = QGuiApplication::screens();
        for (QScreen *screen : screens) {
            watch(screen);
        }
        connect(qGuiApp, &QGuiApplication::screenAdded, this, [this, watch](QScreen *screen) {
            watch(screen);
            Q_EMIT changed();
        });
        connect(qGuiApp, &QGuiApplication::screenRemoved, this, &Shared::changed);
        connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, &Shared::changed);
    }
};

QScreen *named(const QString &name)
{
    if (name.isEmpty()) {
        return nullptr;
    }
    const auto screens = QGuiApplication::screens();
    for (QScreen *screen : screens) {
        if (screen->name() == name) {
            return screen;
        }
    }
    return nullptr;
}
}

PasswordDisplay::PasswordDisplay(QObject *parent)
    : QObject(parent)
{
    connect(Shared::instance(), &Shared::changed, this, &PasswordDisplay::update);
    connect(Shared::instance(), &Shared::accountChanged, this, &PasswordDisplay::accountChanged);
    update();
}

void PasswordDisplay::setScreenName(const QString &name)
{
    if (m_screenName == name) {
        return;
    }
    m_screenName = name;
    Q_EMIT screenNameChanged();
    update();
}

int PasswordDisplay::account() const
{
    return Shared::instance()->account;
}

void PasswordDisplay::setAccount(int account)
{
    if (Shared::instance()->account != account) {
        Shared::instance()->account = account;
        Q_EMIT Shared::instance()->accountChanged();
    }
}

void PasswordDisplay::take()
{
    if (named(m_screenName) && Shared::instance()->chosen != m_screenName) {
        Shared::instance()->chosen = m_screenName;
        Q_EMIT Shared::instance()->changed();
    }
}

void PasswordDisplay::claimKeyboard(QWindow *window)
{
    auto *quick = qobject_cast<QQuickWindow *>(window);
    if (!quick || m_claiming || !quick->isVisible() || quick->isActive()) {
        return;
    }
    m_claiming = quick;
    LayerShellQt::Window::get(quick)->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
    // The two have to reach KWin with a frame each, or it sees no change. The
    // timer is for a window that draws none: it must never stay without.
    connect(quick, &QQuickWindow::frameSwapped, this, &PasswordDisplay::wantKeyboard,
            static_cast<Qt::ConnectionType>(Qt::QueuedConnection | Qt::SingleShotConnection));
    QTimer::singleShot(200, this, &PasswordDisplay::wantKeyboard);
    quick->update();
}

void PasswordDisplay::wantKeyboard()
{
    if (!m_claiming) {
        return;
    }
    LayerShellQt::Window::get(m_claiming)->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
    static_cast<QQuickWindow *>(m_claiming.data())->update();
    m_claiming = nullptr;
}

void PasswordDisplay::update()
{
    const bool several = QGuiApplication::screens().size() > 1;
    bool here = true;
    m_hadSeveral |= several;
    bool keyboard = m_hadSeveral;
    if (several) {
        const QScreen *mine = named(m_screenName);
        const QScreen *box = named(Shared::instance()->chosen);
        if (!box) {
            box = MainDisplay::instance()->screen();
        }
        const auto screens = QGuiApplication::screens();
        keyboard = mine && mine == box && std::none_of(screens.begin(), screens.end(), [mine](const QScreen *other) {
            return other != mine && other->geometry().intersects(mine->geometry());
        });
        // Displays that show the same picture have their windows on top of
        // each other, and either could be the one that is seen.
        here = !mine || !box || mine == box || mine->geometry().intersects(box->geometry());
    }
    if (m_several != several) {
        m_several = several;
        Q_EMIT severalChanged();
    }
    if (m_keyboard != keyboard) {
        m_keyboard = keyboard;
        Q_EMIT keyboardChanged();
    }
    if (m_here != here) {
        m_here = here;
        Q_EMIT hereChanged();
    }
}

#include "passworddisplay.moc"
