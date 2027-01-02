#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QTimer>

#include <functional>

// One messenger's engine: a program of its own that signs in and talks to
// the service, spoken to in lines of JSON (docs/messages-engines.md). Each
// is a package of its own, so one that is not there is simply not offered.
class Messenger : public QObject
{
    Q_OBJECT

public:
    using Then = std::function<void(const QJsonObject &)>;

    Messenger(const QString &service, const QString &data, QObject *parent);
    ~Messenger() override;

    QString service() const { return m_service; }
    bool installed() const;
    bool running() const { return m_process.state() != QProcess::NotRunning; }
    // What it last said of the account.
    QJsonObject state() const { return m_state; }
    bool ready() const { return m_state.value(QLatin1String("state")).toString() == QLatin1String("ready"); }

    void start();
    void stop();
    void send(const QString &op, QJsonObject request = {});
    // An empty answer when there is none.
    void ask(const QString &op, QJsonObject request, const Then &then);
    // The account's files, once it is signed out. left is what is said of
    // it from then on.
    void forget(const QJsonObject &left = {});

Q_SIGNALS:
    void stateChanged();
    void event(const QJsonObject &event);

private:
    void read();
    void ended();
    QString program() const;
    QByteArray key() const;

    QString m_service;
    QString m_data;
    QProcess m_process;
    QByteArray m_pending;
    QJsonObject m_state;
    QHash<int, Then> m_asked;
    int m_next = 0;
    bool m_wanted = false;
    int m_falls = 0;
    QTimer m_again;
};
