#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QSet>
#include <QStringList>

// What isn't set up on this PC yet, for the front page. Each is read where
// its own app or Settings reads it: nothing is changed, nothing asks for a
// password, and a service that isn't running is left alone unless it only
// ever runs on demand (fprintd). Something this PC can't do is never listed.
class SetupState : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Any of "backup", "fingerprint", "phone", "mail", "windows", in the
    // order they are shown.
    Q_PROPERTY(QStringList missing READ missing NOTIFY changed)

public:
    explicit SetupState(QObject *parent = nullptr);

    QStringList missing() const { return m_missing; }

    // Looks again; called as the window comes to the front.
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    void set(const QString &id, bool missing);
    void show();
    void readFingerprint();
    void readPhone();

    QSet<QString> m_found;
    QStringList m_missing;
    // Answers still on their way. The first list waits for them for a
    // moment, so rows don't drop in one by one as the window opens.
    int m_waiting = 0;
    bool m_shown = false;
};
