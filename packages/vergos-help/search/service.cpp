#include "service.h"

#include "engine.h"

#include <QDBusConnection>
#include <QThread>

namespace
{
void refuse(const QDBusMessage &call, const char *name, const char *why)
{
    if (call.type() == QDBusMessage::MethodCallMessage) {
        QDBusConnection::sessionBus().send(call.createErrorReply(QStringLiteral("org.vergos.Search1.Error.") + QLatin1String(name),
                                                                 QLatin1String(why)));
    }
}

void supersede(const QDBusMessage &call)
{
    refuse(call, "Superseded", "A newer question took its place");
}
}

Service::Service(std::unique_ptr<Engine> engine, int idleSeconds, QObject *parent)
    : QObject(parent)
    , m_engine(std::move(engine))
    , m_thread(new QThread(this))
    , m_worker(new QObject)
{
    m_worker->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread->start();
    m_idle.setSingleShot(true);
    m_idle.setInterval(idleSeconds * 1000);
    connect(&m_idle, &QTimer::timeout, this, &Service::idle);
    m_idle.start();
}

Service::~Service()
{
    m_engine->abandon();
    m_thread->quit();
    m_thread->wait();
}

QString Service::Find(const QString &question, const QString &language, const QStringList &missingPages, int limit)
{
    setDelayedReply(true);
    const QString caller = message().service();
    m_waiting.removeIf([&](const Job &job) {
        const bool older = job.isFind && job.caller == caller;
        if (older) {
            supersede(job.call);
        }
        return older;
    });
    if (m_busy && m_running.isFind && m_running.caller == caller && !m_superseded) {
        m_superseded = true;
        supersede(m_running.call);
        m_engine->abandon();
    }
    take({message(), caller, true, [this, question, language, missingPages, limit] {
        return m_engine->find(question, language, missingPages, limit).value_or(QString());
    }});
    return QString();
}

QString Service::Topic(const QString &id, const QString &language)
{
    setDelayedReply(true);
    take({message(), message().service(), false, [this, id, language] { return m_engine->topic(id, language).value_or(QString()); }});
    return QString();
}

void Service::Warm()
{
    take({QDBusMessage(), QString(), false, [this] {
        m_engine->warm();
        return QString();
    }});
}

void Service::take(Job job)
{
    m_idle.stop();
    m_waiting.append(std::move(job));
    next();
}

void Service::next()
{
    if (m_busy) {
        return;
    }
    if (m_waiting.isEmpty()) {
        m_idle.start();
        return;
    }
    m_running = m_waiting.takeFirst();
    m_busy = true;
    m_superseded = false;
    // The worker has nothing under way here, so this can't undo an abandon().
    m_engine->resume();
    QMetaObject::invokeMethod(m_worker, [this, work = m_running.work] {
        const QString reply = work();
        QMetaObject::invokeMethod(this, [this, reply] { answered(reply); }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void Service::answered(const QString &reply)
{
    if (!m_superseded) {
        if (reply.isEmpty()) {
            refuse(m_running.call, "Failed", "Nothing to answer with");
        } else {
            QDBusConnection::sessionBus().send(m_running.call.createReply(reply));
        }
    }
    m_running = {};
    m_busy = false;
    next();
}
