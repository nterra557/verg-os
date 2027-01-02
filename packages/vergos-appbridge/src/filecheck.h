#pragma once

#include <QObject>
#include <QProcess>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QRectF>
#include <QString>

#include <functional>

// Compares the opened file with known malware (vergos-filecheck) while its
// window is already up, so a clean file shows and costs nothing. A match
// puts MatchedWindow in front instead. That is a gate and never a lock:
// whoever wants the file can go on, and isn't asked about it again.
class FileCheck : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool matched READ matched NOTIFY changed)
    Q_PROPERTY(QString fileName READ fileName CONSTANT)
    Q_PROPERTY(QString folder READ folder CONSTANT)
    // What the rule calls the malware, and who wrote it, named as its
    // licence asks.
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString author READ author NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    static FileCheck *instance();
    static FileCheck *create(QQmlEngine *, QJSEngine *);

    void start(const QString &path);
    // Runs the action once the file is clear: now, when the check ends, or
    // when the person has chosen to go on.
    void whenClear(std::function<void()> action);

    bool matched() const { return m_state == State::Matched; }
    QString fileName() const;
    QString folder() const;
    QString name() const { return m_name; }
    QString author() const { return m_author; }
    QString problem() const { return m_problem; }

    Q_INVOKABLE void openAnyway();
    Q_INVOKABLE void moveToTrash();
    Q_INVOKABLE void close();
    Q_INVOKABLE void setDialogGeometry(QQuickWindow *window, const QRectF &rect, qreal radius);

    // The exit code of --check when the person decided against the file.
    static constexpr int Refused = 10;

Q_SIGNALS:
    void changed();
    void found();
    void cleared();
    // The person chose to open a match before the window behind it was used.
    void overridden();

private:
    enum class State { Idle, Checking, Clear, Matched };

    explicit FileCheck(QObject *parent = nullptr);
    void finished();
    void clear();
    // Keeps the match for Settings > Malware check, with what was done.
    void remember(const char *did);

    QString m_path;
    State m_state = State::Idle;
    QProcess m_process;
    std::function<void()> m_action;
    QString m_name;
    QString m_author;
    QString m_problem;
};
