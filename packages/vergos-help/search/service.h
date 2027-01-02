#pragma once

#include <QDBusContext>
#include <QDBusMessage>
#include <QObject>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <memory>

class Engine;
class QThread;

// org.vergos.Search1. Questions wait in line for one worker thread. Each
// letter typed asks again, so a caller's newer question takes the place of
// its older one, which gets the error org.vergos.Search1.Error.Superseded.
class Service : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.vergos.Search1")

public:
    explicit Service(std::unique_ptr<Engine> engine, int idleSeconds, QObject *parent = nullptr);
    ~Service() override;

public Q_SLOTS:
    Q_SCRIPTABLE QString Find(const QString &question, const QString &language, const QStringList &missingPages, int limit);
    Q_SCRIPTABLE QString Topic(const QString &id, const QString &language);
    Q_SCRIPTABLE Q_NOREPLY void Warm();

Q_SIGNALS:
    // Nothing for a minute: time to give the memory back.
    void idle();

private:
    struct Job {
        QDBusMessage call;
        QString caller;
        bool isFind = false;
        std::function<QString()> work;
    };
    void take(Job job);
    void next();
    void answered(const QString &reply);

    std::unique_ptr<Engine> m_engine;
    QThread *m_thread;
    QObject *m_worker;
    QTimer m_idle;
    QList<Job> m_waiting;
    Job m_running;
    bool m_busy = false;
    bool m_superseded = false;
};
