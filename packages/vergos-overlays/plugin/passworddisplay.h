#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QWindow>

// Which display holds the password box, on the sign-in and lock screens.
//
// Both screens draw a window of their own on every display, and the sign-in
// screen gives each window a QML engine of its own, so nothing in QML alone
// can say which one goes ahead. Every window makes one of these; they share
// one answer. The box is on the main display until someone clicks on
// another one, and moves along when the display it is on goes away.
//
// Whenever there is doubt, `here` is true: two password boxes are untidy, a
// computer that shows none can't be used.
class PasswordDisplay : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // The display this window is on: Screen.name, the connector's name.
    Q_PROPERTY(QString screenName READ screenName WRITE setScreenName NOTIFY screenNameChanged)
    Q_PROPERTY(bool here READ here NOTIFY hereChanged)
    // Whether this window should ask for the keyboard. Not while another
    // display shows the same picture: KWin gives it to the window on top,
    // which is the one that is seen. And not on a computer that has had a
    // single display all along, where it needs no asking.
    Q_PROPERTY(bool keyboard READ keyboard NOTIFY keyboardChanged)
    // More than one display, so the box can be somewhere else.
    Q_PROPERTY(bool several READ several NOTIFY severalChanged)
    // The account picked on the sign-in screen, -1 until one is, so it stays
    // picked when the box moves.
    Q_PROPERTY(int account READ account WRITE setAccount NOTIFY accountChanged)

public:
    explicit PasswordDisplay(QObject *parent = nullptr);

    QString screenName() const { return m_screenName; }
    void setScreenName(const QString &name);
    bool here() const { return m_here; }
    bool keyboard() const { return m_keyboard; }
    bool several() const { return m_several; }
    int account() const;
    void setAccount(int account);

    // Brings the box to this display.
    Q_INVOKABLE void take();
    // Has KWin give the keyboard to the sign-in screen's window on this
    // display. KWin turns requestActivate down while no key has been pressed
    // yet, but hands the keyboard to a layer surface that starts to want it.
    Q_INVOKABLE void claimKeyboard(QWindow *window);

Q_SIGNALS:
    void screenNameChanged();
    void hereChanged();
    void keyboardChanged();
    void severalChanged();
    void accountChanged();

private:
    void update();
    void wantKeyboard();

    // The window told not to want the keyboard for a moment.
    QPointer<QWindow> m_claiming;
    QString m_screenName;
    bool m_here = true;
    bool m_keyboard = false;
    bool m_several = false;
    bool m_hadSeveral = false;
};
