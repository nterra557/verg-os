#pragma once

#include <QAbstractListModel>
#include <QPointer>
#include <QQmlEngine>
#include <QTimer>
#include <QUrl>

class QDBusMessage;
namespace KIO
{
class ListJob;
}

// What Map network drive offers to pick from: the computers and NAS boxes on
// this network, or the folders one of them shares. Nothing is asked of the
// network until find() or list(), and stop() ends it at once.
//
// kio-extras' smb:/ does the looking: Avahi for NAS boxes and Linux,
// WS-Discovery for Windows. Its list only starts to arrive once Samba's own
// slower search is over, some seconds later, so Avahi is asked here as well
// and most NAS boxes show straight away.
class NetworkPlaces : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    // "idle", "searching", "done", "password" (the computer only lists its
    // folders to people it knows) or "failed" (message says why).
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString message READ message NOTIFY stateChanged)
    // Whether this PC can look at all: kio-extras is only recommended.
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        // Where a computer is, to give to list().
        PlaceRole,
        // A shared folder as a person types it: \\nas\Media.
        AddressRole,
    };

    explicit NetworkPlaces(QObject *parent = nullptr);
    ~NetworkPlaces() override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_places.size()); }
    QString state() const { return m_state; }
    QString message() const { return m_message; }
    bool available() const;

    // Computers and NAS boxes. Ones already listed keep their place and new
    // ones go after them, so nothing moves under the pointer.
    Q_INVOKABLE void find();
    // The folders a computer shares, all at once and in order.
    Q_INVOKABLE void list(const QUrl &computer, const QString &name, const QString &user = QString(), const QString &password = QString());
    Q_INVOKABLE void stop();
    Q_INVOKABLE void clear();

Q_SIGNALS:
    void countChanged();
    void stateChanged();

private Q_SLOTS:
    void avahiFound(const QDBusMessage &message);

private:
    struct Place {
        QString name;
        QUrl url;
        QString address;
    };

    void addComputer(const QString &name, QUrl url);
    void askAvahi();
    void setState(const QString &state, const QString &message = QString());
    KIO::ListJob *start(const QUrl &url);
    void lookThroughKio(int pass);

    QList<Place> m_places;
    QString m_state = QStringLiteral("idle");
    QString m_message;
    // What the computer being listed is called.
    QString m_name;
    QPointer<KIO::ListJob> m_job;
    QTimer m_limit;
    // The browser Avahi keeps for this search, freed with it.
    QString m_browser;
    int m_search = 0;
    bool m_listening = false;
};
