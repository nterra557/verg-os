#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantList>

// Privacy and security > Malware check. The check itself is the
// vergos-filecheck package; an "off" file in this person's settings turns it
// off for them alone, so no password is needed. App Bridge writes the lists
// of matches and of files opened despite one.
class FileCheckSetting : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool on READ on NOTIFY onChanged)
    Q_PROPERTY(QDate rulesDate READ rulesDate CONSTANT)
    // Newest first: file, folder, name, when, and print or did.
    Q_PROPERTY(QVariantList allowed READ allowed NOTIFY listsChanged)
    Q_PROPERTY(QVariantList matches READ matches NOTIFY listsChanged)
    // Check a file: "", checking, clean, match, unchecked or trashed.
    Q_PROPERTY(QString state READ state NOTIFY checkChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY checkChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY checkChanged)
    Q_PROPERTY(QString name READ name NOTIFY checkChanged)
    Q_PROPERTY(QString author READ author NOTIFY checkChanged)
    // Why there is no answer: see vergos-filecheck, and "folder".
    Q_PROPERTY(QString why READ why NOTIFY checkChanged)
    Q_PROPERTY(bool trashFailed READ trashFailed NOTIFY checkChanged)

public:
    explicit FileCheckSetting(QObject *parent = nullptr);
    ~FileCheckSetting() override;

    bool available() const;
    bool on() const;
    QDate rulesDate() const;
    QVariantList allowed() const { return m_allowed; }
    QVariantList matches() const { return m_matches; }
    QString state() const { return m_state; }
    QString fileName() const;
    QString folder() const;
    QString name() const { return m_name; }
    QString author() const { return m_author; }
    QString why() const { return m_why; }
    bool trashFailed() const { return m_trashFailed; }

    Q_INVOKABLE void setOn(bool on);
    Q_INVOKABLE void check(const QUrl &file);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void moveToTrash();
    Q_INVOKABLE void removeAllowed(const QString &print);
    Q_INVOKABLE void clearMatches();

Q_SIGNALS:
    void onChanged();
    void listsChanged();
    void checkChanged();

private:
    void setState(const QString &state);
    void readLists();
    void watch();

    QFileSystemWatcher m_watcher;
    QVariantList m_allowed;
    QVariantList m_matches;
    QProcess *m_process = nullptr;
    QString m_path;
    QString m_state;
    QString m_name;
    QString m_author;
    QString m_why;
    bool m_trashFailed = false;
};
