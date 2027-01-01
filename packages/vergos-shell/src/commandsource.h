#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

class CommandRun;

// Runs commands for the taskbar and says what they printed. It stands in for
// Plasma's DataSource with the "executable" engine and is used the same way:
// connectSource(command), then newData(command, data) with stdout, stderr,
// "exit code" and "exit status" once it has finished.
//
// The DataSource keeps every command it is ever given, and so does every
// other DataSource in the shell each time one of them lets a command go, so
// plasmashell grew for as long as somebody stayed signed in. This one keeps
// a command only while it is connected.
//
// A command that is already running for another CommandSource (a taskbar on a
// second screen) is shared rather than started twice.
class CommandSource : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QStringList connectedSources READ connectedSources WRITE setConnectedSources NOTIFY connectedSourcesChanged)
    // Milliseconds between runs of whatever is connected; 0 runs it once.
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY intervalChanged)

public:
    explicit CommandSource(QObject *parent = nullptr);
    ~CommandSource() override;

    QStringList connectedSources() const;
    void setConnectedSources(const QStringList &sources);

    int interval() const;
    void setInterval(int interval);

    Q_INVOKABLE void connectSource(const QString &source);
    // Ends the command if it is still running and nobody else waits for it.
    Q_INVOKABLE void disconnectSource(const QString &source);

    // How many commands are running, for the tests.
    static int runningCount();

Q_SIGNALS:
    void newData(const QString &sourceName, const QVariantMap &data);
    void connectedSourcesChanged();
    void intervalChanged();

private:
    void add(const QString &source);
    void remove(const QString &source);
    void start(const QString &source);

    QStringList m_sources;
    QHash<QString, QPointer<CommandRun>> m_runs;
    QTimer m_timer;
};
