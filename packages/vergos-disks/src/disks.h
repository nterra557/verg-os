#pragma once

#include "plan.h"

#include <QHash>
#include <QObject>
#include <QProcess>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

class QDBusMessage;

// What the window shows and asks for. It runs as the person and can't write
// to a drive itself: disks-look reads them, and disks-apply makes the
// changes once they have been agreed to and the password given.
class Disks : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // The drives with the waiting changes made to them.
    Q_PROPERTY(QVariantList drives READ drives NOTIFY changed)
    Q_PROPERTY(QVariantList changes READ changes NOTIFY changed)
    Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
    // "", "asking" while the password is asked for, "working", "done",
    // "failed" or "refused" when nothing was started.
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    // How each change went: {state, why, detail, note}.
    Q_PROPERTY(QVariantList steps READ steps NOTIFY stateChanged)

public:
    explicit Disks(QObject *parent = nullptr);

    QVariantList drives() const;
    QVariantList changes() const;
    bool loaded() const { return m_loaded; }
    QString state() const { return m_state; }
    QVariantList steps() const { return m_steps; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool add(const QVariantMap &change);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void apply();
    // The list with its results has been read.
    Q_INVOKABLE void finish();

    // Asks how small a volume can go. The answer comes in limit().
    Q_INVOKABLE void askLimit(qint64 seq, qint64 start);
    Q_INVOKABLE void askHealth(qint64 seq);
    Q_INVOKABLE void unlock(const QString &dev, const QString &password);
    Q_INVOKABLE void eject(qint64 seq);

    // "250 GB", counted as drives are sold.
    Q_INVOKABLE QString size(qint64 bytes) const;
    Q_INVOKABLE bool nameFits(const QString &name, const QString &fs) const;
    Q_INVOKABLE void copy(const QString &text) const;

Q_SIGNALS:
    void changed();
    void stateChanged();
    void limit(qint64 seq, qint64 start, qint64 smallest);
    void health(qint64 seq, const QVariantMap &facts);
    void unlocked(const QString &error);
    void ejected(const QString &name, const QString &error);
    // The drives changed under the list, so it was emptied.
    void listDropped();

private Q_SLOTS:
    void somethingChanged();

private:
    using Answer = std::function<void(const QJsonObject &)>;
    void look(const QStringList &words, Answer answer);
    void read(const QByteArray &line);
    void ended();
    void setState(const QString &state);

    Plan m_plan;
    QByteArray m_last;
    bool m_loaded = false;
    bool m_looking = false;
    bool m_again = false;
    QTimer m_settle;
    QProcess *m_work = nullptr;
    QString m_state;
    QVariantList m_steps;
};
