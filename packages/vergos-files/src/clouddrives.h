#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QSet>
#include <QList>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

class QProcess;
class QSocketNotifier;
class QTimer;

// Cloud drives, as File Explorer shows OneDrive: OneDrive, Google Drive,
// Dropbox and Nextcloud accounts mounted by rclone at a folder in Home through
// data/cloud-drive and the vergos-cloud@ user service, so every app can
// open them. Files lists them with the drives (udi "cloud:<remote>") and
// shows Files On-Demand's status on what is inside: online only, on this
// PC, or always kept here.
//
// Nothing here runs until someone has added a cloud drive: the list is one
// small file read when Files starts.
struct CloudDrive {
    QString remote;
    QString kind;
    QString name;
    QString folder;
    bool connected = false;
    // Google Drive on the key all of rclone's users share.
    bool sharedKey = false;
    QStringList pins;
};

class CloudDrives : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Whether anyone has added a cloud drive, so files elsewhere never ask.
    Q_PROPERTY(bool any READ any NOTIFY changed)
    // Goes up when what is on this PC may have changed, so badges ask again.
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    // The services signed in to: "onedrive", "drive", "dropbox", "nextcloud".
    Q_PROPERTY(QStringList services READ services NOTIFY changed)
    Q_PROPERTY(bool adding READ adding NOTIFY addingChanged)

public:
    static CloudDrives *instance();
    static CloudDrives *create(QQmlEngine *, QJSEngine *);

    QList<CloudDrive> list() const { return m_drives; }
    bool any() const { return !m_drives.isEmpty(); }
    QStringList services() const;
    int revision() const { return m_revision; }
    bool adding() const { return m_add != nullptr; }
    bool isMounted(const CloudDrive &drive) const;
    static QString udi(const QString &remote) { return QStringLiteral("cloud:") + remote; }
    // A service's logo as an icon name, with a plain cloud folder should it
    // be missing. The same on every theme.
    static QString icon(const QString &kind);
    // That icon for a cloud drive's own folder, or empty for any other.
    QString iconAt(const QString &path) const;
    // A file in a cloud drive that is not all on this PC: opening it, or
    // making a preview of it, would download it.
    bool onlineOnly(const QString &path) const;

    // Mounts it (again) and says mounted(udi, folder), or failed().
    void connectDrive(const QString &remote);

    // Add a cloud drive: the helper opens the browser to sign in and
    // reports with addProgress; cancelAdd() stops it and forgets the account.
    Q_INVOKABLE bool canAdd() const;
    // Nextcloud needs the address of the person's server. A server on the
    // local network without https is only signed in to when insecure says
    // they know, after addProgress "insecure" asked.
    Q_INVOKABLE void add(const QString &kind, const QString &address = {}, bool insecure = false);
    // Google Drive needs a key the person made with Google, both parts as
    // Google shows them. add("drive") says addProgress "key" when there is
    // none yet. rekey() signs a drive on rclone's shared key in again.
    Q_INVOKABLE void addWithKey(const QString &id, const QString &secret);
    Q_INVOKABLE void rekey(const QString &udi, const QString &id, const QString &secret);
    Q_INVOKABLE bool usesSharedKey(const QString &udi) const;
    // The udi of the drive a folder is in when it uses the shared key.
    Q_INVOKABLE QString sharedKeyAt(const QUrl &url) const;
    Q_INVOKABLE void cancelAdd();
    // The name of a service, and its logo's address, empty for anything else.
    Q_INVOKABLE QString serviceName(const QString &kind) const;
    Q_INVOKABLE QUrl logo(const QString &kind) const;
    Q_INVOKABLE bool isCloudDrive(const QString &udi) const;
    Q_INVOKABLE bool isConnected(const QString &udi) const;
    Q_INVOKABLE void disconnectDrive(const QString &udi);
    Q_INVOKABLE void removeDrive(const QString &udi);

    // "online", "local", "pinned", "syncing", or "" outside cloud drives.
    Q_INVOKABLE QString status(const QUrl &url);
    // Whether all these are inside a connected cloud drive, and whether all
    // of them are kept on this PC already.
    Q_INVOKABLE bool inCloud(const QList<QUrl> &urls) const;
    Q_INVOKABLE bool allPinned(const QList<QUrl> &urls) const;
    // Always keep on this device, ticked or unticked, and Free up space.
    Q_INVOKABLE void keepOnDevice(const QList<QUrl> &urls, bool keep);
    Q_INVOKABLE void freeUpSpace(const QList<QUrl> &urls);

Q_SIGNALS:
    void changed();
    void revisionChanged();
    void addingChanged();
    // step: "browser" (url is the sign-in page, for when the browser did not
    // open), "insecure" (message), "key" (message, empty the first time),
    // "connecting", "done" (folder opens) or "failed" (message).
    void addProgress(const QString &step, const QUrl &url, const QString &message, const QUrl &folder);
    void mounted(const QString &udi, const QString &folder);
    void failed(const QString &message);

private:
    explicit CloudDrives(QObject *parent = nullptr);
    void load();
    const CloudDrive *driveAt(const QString &path, QString *rel = nullptr) const;
    const CloudDrive *byUdi(const QString &udi) const;
    QProcess *runHelper(const QStringList &args);
    void startAdd(const QString &kind, const QStringList &args, const QByteArray &input = {});
    void changedOnDisk();
    void watchMeta(const QString &dir);
    void readEvents();
    QString cacheRoot() const;

    QList<CloudDrive> m_drives;
    mutable QSet<QString> m_mounts;
    mutable QElapsedTimer m_mountsRead;
    int m_revision = 0;
    QProcess *m_add = nullptr;
    QString m_addFolder;
    QString m_addServer;
    QStringList m_connecting;
    // What rclone keeps about each copy is watched in the folders being
    // shown, so a file turns green once it has downloaded.
    int m_inotify = -1;
    QSocketNotifier *m_notifier = nullptr;
    QHash<int, QString> m_watches;
    QStringList m_watchOrder;
    QTimer *m_settle = nullptr;
};
