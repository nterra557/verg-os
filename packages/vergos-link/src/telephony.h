#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>

class CallAudio;
class Service;

// Calls on a linked phone, as the Alerts board draws them: a ringing call
// offers Decline, On phone (stop showing it here) and Answer, and goes away
// when the phone stops ringing. Texts are texts.h.
// Packets: kdeconnect.telephony and vergos.call.control.
class Telephony : public QObject
{
    Q_OBJECT

public:
    explicit Telephony(Service *service);

private Q_SLOTS:
    void onActionInvoked(uint id, const QString &key);
    void onClosed(uint id, uint reason);

private:
    struct Shown {
        QString deviceId;
        QString kind; // "call" or "oncall"
        QString callId;
        QString caller;
    };

    void onPacket(const QString &type, const QString &deviceId, const QString &body);
    void showCall(const QString &deviceId, const class QJsonObject &event);
    void endCall(const QString &deviceId, const QString &callId, bool answered = false);
    uint notify(uint replaces, const QString &title, const QString &body, const QStringList &actions, const QVariantMap &hints, int stays = -1);
    QString deviceName(const QString &deviceId) const;
    // Answered here: the call's sound through this computer, and a
    // notification to hang up while it lasts.
    void startAudio(const QString &deviceId, const QString &callId, const QString &caller);
    void stopAudio(const QString &callId);

    struct Call {
        QPointer<CallAudio> audio;
        uint notification = 0;
        QString deviceId;
    };
    QHash<QString, Call> m_calls;

    Service *m_service;
    QHash<uint, Shown> m_shown;
};
