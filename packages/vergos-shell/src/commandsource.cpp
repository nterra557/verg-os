#include "commandsource.h"

#include <QProcess>

namespace
{
QHash<QString, CommandRun *> &running()
{
    static QHash<QString, CommandRun *> runs;
    return runs;
}
}

// One run of one command. It is gone once it has answered, or once nobody
// waits for it.
class CommandRun : public QObject
{
    Q_OBJECT

public:
    explicit CommandRun(const QString &command)
        : m_command(command)
        , m_process(new QProcess(this))
    {
        running().insert(command, this);
        connect(m_process, &QProcess::finished, this, &CommandRun::answer);
        connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                answer(127, QProcess::CrashExit);
            }
        }, Qt::QueuedConnection);
        m_process->start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), command});
    }

    void join()
    {
        ++m_waiting;
    }

    void leave()
    {
        if (--m_waiting > 0 || m_answered) {
            return;
        }
        running().remove(m_command);
        m_answered = true;
        // Deleting a running QProcess waits for it to end, which would hold
        // up the whole taskbar, so it goes once it has.
        m_process->disconnect(this);
        if (m_process->state() == QProcess::NotRunning) {
            deleteLater();
            return;
        }
        connect(m_process, &QProcess::finished, this, &QObject::deleteLater);
        m_process->kill();
    }

Q_SIGNALS:
    void answered(const QVariantMap &data);

private:
    void answer(int exitCode, QProcess::ExitStatus exitStatus)
    {
        if (m_answered) {
            return;
        }
        m_answered = true;
        running().remove(m_command);
        deleteLater();
        Q_EMIT answered({
            {QStringLiteral("stdout"), QString::fromLocal8Bit(m_process->readAllStandardOutput())},
            {QStringLiteral("stderr"), QString::fromLocal8Bit(m_process->readAllStandardError())},
            {QStringLiteral("exit code"), exitCode},
            {QStringLiteral("exit status"), int(exitStatus)},
        });
    }

    const QString m_command;
    QProcess *const m_process;
    int m_waiting = 0;
    bool m_answered = false;
};

CommandSource::CommandSource(QObject *parent)
    : QObject(parent)
{
    connect(&m_timer, &QTimer::timeout, this, [this] {
        const QStringList sources = m_sources;
        for (const QString &source : sources) {
            if (m_sources.contains(source)) {
                start(source);
            }
        }
    });
}

CommandSource::~CommandSource()
{
    const QStringList sources = m_sources;
    for (const QString &source : sources) {
        remove(source);
    }
}

QStringList CommandSource::connectedSources() const
{
    return m_sources;
}

void CommandSource::setConnectedSources(const QStringList &sources)
{
    const QStringList before = m_sources;
    for (const QString &source : before) {
        if (!sources.contains(source)) {
            remove(source);
        }
    }
    for (const QString &source : sources) {
        add(source);
    }
    if (m_sources != before) {
        Q_EMIT connectedSourcesChanged();
    }
}

int CommandSource::interval() const
{
    return m_timer.interval();
}

void CommandSource::setInterval(int interval)
{
    if (interval == m_timer.interval()) {
        return;
    }
    m_timer.setInterval(interval);
    if (interval > 0) {
        m_timer.start();
    } else {
        m_timer.stop();
    }
    Q_EMIT intervalChanged();
}

void CommandSource::connectSource(const QString &source)
{
    if (!m_sources.contains(source)) {
        add(source);
        Q_EMIT connectedSourcesChanged();
    }
}

void CommandSource::disconnectSource(const QString &source)
{
    if (m_sources.contains(source)) {
        remove(source);
        Q_EMIT connectedSourcesChanged();
    }
}

int CommandSource::runningCount()
{
    return running().size();
}

void CommandSource::add(const QString &source)
{
    if (source.isEmpty() || m_sources.contains(source)) {
        return;
    }
    m_sources.append(source);
    start(source);
}

void CommandSource::remove(const QString &source)
{
    m_sources.removeAll(source);
    if (CommandRun *run = m_runs.take(source)) {
        run->disconnect(this);
        run->leave();
    }
}

void CommandSource::start(const QString &source)
{
    if (m_runs.value(source)) {
        return;
    }
    CommandRun *run = running().value(source);
    if (!run) {
        run = new CommandRun(source);
    }
    run->join();
    m_runs.insert(source, run);
    connect(run, &CommandRun::answered, this, [this, source](const QVariantMap &data) {
        m_runs.remove(source);
        Q_EMIT newData(source, data);
    });
}

#include "commandsource.moc"
