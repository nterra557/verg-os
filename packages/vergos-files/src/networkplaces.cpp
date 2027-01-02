#include "networkplaces.h"

#include "drives.h"

#include <KIO/ListJob>
#include <KProtocolInfo>

#include <QCollator>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QHostInfo>

#include <algorithm>
#include <chrono>

using namespace std::chrono_literals;

namespace
{
const QString avahi = QStringLiteral("org.freedesktop.Avahi");
const QString avahiServer = QStringLiteral("org.freedesktop.Avahi.Server");
const QString avahiBrowser = QStringLiteral("org.freedesktop.Avahi.ServiceBrowser");
constexpr int AnyInterface = -1;
constexpr int IPv4 = 0;
// AVAHI_LOOKUP_RESULT_LOCAL: this PC's own announcement.
constexpr uint FromThisPc = 8;

// kio-extras names a computer found by WS-Discovery this way until it knows
// how the name resolves.
const QLatin1String unresolved(".kio-discovery-wsd");

QString hostOf(const QUrl &url)
{
    QString host = url.host();
    if (host.endsWith(unresolved)) {
        host.chop(unresolved.size());
    }
    return host;
}

// A Windows name stops at 15 letters, so a NAS with a longer one is found
// under both.
bool sameName(const QString &a, const QString &b)
{
    if (a.compare(b, Qt::CaseInsensitive) == 0) {
        return true;
    }
    const QString &shorter = a.size() < b.size() ? a : b;
    const QString &longer = a.size() < b.size() ? b : a;
    return shorter.size() == 15 && longer.startsWith(shorter, Qt::CaseInsensitive);
}
}

NetworkPlaces::NetworkPlaces(QObject *parent)
    : QAbstractListModel(parent)
{
    m_limit.setSingleShot(true);
    connect(&m_limit, &QTimer::timeout, this, [this] {
        const bool folders = m_job && !m_job->url().host().isEmpty();
        stop();
        if (!folders) {
            setState(QStringLiteral("done"));
        } else {
            setState(QStringLiteral("failed"), Drives::notAnswering(m_name));
        }
    });
}

NetworkPlaces::~NetworkPlaces()
{
    stop();
}

int NetworkPlaces::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant NetworkPlaces::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Place &place = m_places.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return place.name;
    case PlaceRole:
        return place.url;
    case AddressRole:
        return place.address;
    }
    return {};
}

QHash<int, QByteArray> NetworkPlaces::roleNames() const
{
    return {{NameRole, "name"}, {PlaceRole, "place"}, {AddressRole, "address"}};
}

bool NetworkPlaces::available() const
{
    return KProtocolInfo::isKnownProtocol(QStringLiteral("smb"));
}

void NetworkPlaces::setState(const QString &state, const QString &message)
{
    if (state != m_state || message != m_message) {
        m_state = state;
        m_message = message;
        Q_EMIT stateChanged();
    }
}

void NetworkPlaces::clear()
{
    if (!m_places.isEmpty()) {
        beginResetModel();
        m_places.clear();
        endResetModel();
        Q_EMIT countChanged();
    }
}

void NetworkPlaces::stop()
{
    ++m_search;
    m_limit.stop();
    if (m_job) {
        // Ends the worker too, so nothing goes on asking the network.
        m_job->kill(KJob::Quietly);
    }
    if (!m_browser.isEmpty()) {
        QDBusConnection::systemBus().send(QDBusMessage::createMethodCall(avahi, m_browser, avahiBrowser, QStringLiteral("Free")));
        m_browser.clear();
    }
    if (m_listening) {
        QDBusConnection::systemBus().disconnect(avahi, QString(), avahiBrowser, QStringLiteral("ItemNew"), this, SLOT(avahiFound(QDBusMessage)));
        m_listening = false;
    }
    if (m_state == QLatin1String("searching")) {
        setState(QStringLiteral("idle"));
    }
}

KIO::ListJob *NetworkPlaces::start(const QUrl &url)
{
    KIO::ListJob *job = KIO::listDir(url, KIO::HideProgressInfo);
    // A login is asked for in the dialog, not in a window of KDE's.
    job->addMetaData(QStringLiteral("no-auth-prompt"), QStringLiteral("true"));
    m_job = job;
    m_limit.start(30s);
    setState(QStringLiteral("searching"));
    return job;
}

void NetworkPlaces::find()
{
    stop();
    lookThroughKio(1);
    askAvahi();
}

void NetworkPlaces::lookThroughKio(int pass)
{
    KIO::ListJob *job = start(QUrl(QStringLiteral("smb:/")));
    connect(job, &KIO::ListJob::entries, this, [this](KIO::Job *, const KIO::UDSEntryList &entries) {
        for (const KIO::UDSEntry &entry : entries) {
            // Workgroups are listed as well, and only SMB1 has any use for them.
            if (entry.stringValue(KIO::UDSEntry::UDS_MIME_TYPE) == QLatin1String("application/x-smb-server")) {
                addComputer(entry.stringValue(KIO::UDSEntry::UDS_NAME), QUrl(entry.stringValue(KIO::UDSEntry::UDS_URL)));
            }
        }
    });
    connect(job, &KJob::result, this, [this, pass] {
        // Windows PCs are asked for in a single packet that can get lost, so
        // it goes out twice.
        if (pass == 1) {
            lookThroughKio(2);
            return;
        }
        stop();
        setState(QStringLiteral("done"));
    });
}

void NetworkPlaces::askAvahi()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    // Before the browser is made: the first answers can come ahead of its
    // path.
    m_listening = bus.connect(avahi, QString(), avahiBrowser, QStringLiteral("ItemNew"), this, SLOT(avahiFound(QDBusMessage)));
    QDBusMessage ask = QDBusMessage::createMethodCall(avahi, QStringLiteral("/"), avahiServer, QStringLiteral("ServiceBrowserNew"));
    ask << AnyInterface << IPv4 << QStringLiteral("_smb._tcp") << QString() << 0U;
    auto *made = new QDBusPendingCallWatcher(bus.asyncCall(ask), this);
    connect(made, &QDBusPendingCallWatcher::finished, this, [this, made, search = m_search] {
        made->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> reply = *made;
        if (reply.isError()) {
            return;
        }
        if (search == m_search) {
            m_browser = reply.value().path();
        } else {
            QDBusConnection::systemBus().send(QDBusMessage::createMethodCall(avahi, reply.value().path(), avahiBrowser, QStringLiteral("Free")));
        }
    });
}

void NetworkPlaces::avahiFound(const QDBusMessage &message)
{
    // interface, protocol, name, type, domain, flags
    const QVariantList item = message.arguments();
    if (item.size() < 6 || (item.at(5).toUInt() & FromThisPc)) {
        return;
    }
    QDBusMessage ask = QDBusMessage::createMethodCall(avahi, QStringLiteral("/"), avahiServer, QStringLiteral("ResolveService"));
    ask << item.at(0).toInt() << item.at(1).toInt() << item.at(2).toString() << item.at(3).toString() << item.at(4).toString() << IPv4 << 0U;
    auto *resolved = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(ask), this);
    connect(resolved, &QDBusPendingCallWatcher::finished, this, [this, resolved, search = m_search] {
        resolved->deleteLater();
        // interface, protocol, name, type, domain, host, protocol, address, port...
        const QVariantList found = resolved->reply().arguments();
        if (search != m_search || resolved->isError() || found.size() < 9) {
            return;
        }
        QUrl url(QStringLiteral("smb:///"));
        url.setHost(found.at(5).toString());
        const int port = found.at(8).toInt();
        if (port > 0 && port != 445) {
            url.setPort(port);
        }
        addComputer(found.at(2).toString(), url);
    });
}

void NetworkPlaces::addComputer(const QString &name, QUrl url)
{
    const QString host = hostOf(url);
    // A mapped drive always goes to the usual port over IPv4 (data/network-drive).
    if (name.isEmpty() || host.isEmpty() || host.contains(QLatin1Char(':')) || (url.port() > 0 && url.port() != 445)) {
        return;
    }
    const QString self = QHostInfo::localHostName();
    if (host.compare(self, Qt::CaseInsensitive) == 0 || host.compare(self + QStringLiteral(".local"), Qt::CaseInsensitive) == 0) {
        return;
    }
    const bool known = std::any_of(m_places.cbegin(), m_places.cend(), [&](const Place &place) {
        return sameName(place.name, name) || hostOf(place.url).compare(host, Qt::CaseInsensitive) == 0;
    });
    if (known) {
        return;
    }
    beginInsertRows(QModelIndex(), count(), count());
    m_places.append({name, url, QString()});
    endInsertRows();
    Q_EMIT countChanged();
}

void NetworkPlaces::list(const QUrl &computer, const QString &name, const QString &user, const QString &password)
{
    clear();
    m_name = name;
    QUrl url = computer;
    url.setPath(QStringLiteral("/"));
    if (!user.isEmpty()) {
        url.setUserName(user, QUrl::DecodedMode);
        url.setPassword(password, QUrl::DecodedMode);
    }
    stop();
    KIO::ListJob *job = start(url);
    auto names = std::make_shared<QStringList>();
    connect(job, &KIO::ListJob::entries, this, [names](KIO::Job *, const KIO::UDSEntryList &entries) {
        for (const KIO::UDSEntry &entry : entries) {
            const QString name = entry.stringValue(KIO::UDSEntry::UDS_NAME);
            // Shares ending in $ are for looking after the computer, and
            // printers have no folder.
            if (name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..") || name.endsWith(QLatin1Char('$')) || !entry.isDir()) {
                continue;
            }
            names->append(name);
        }
    });
    connect(job, &KJob::result, this, [this, job, names] {
        const int error = job->error();
        // Where a name found by WS-Discovery turned out to be.
        const QString host = hostOf(job->url());
        if (error != KJob::NoError) {
            // In the session log, which Report a problem includes.
            qInfo().noquote() << "Shared folders on" << host << "not listed, error" << error << job->errorText();
        }
        stop();
        switch (error) {
        case KJob::NoError:
            break;
        // Samba says a refused login in more than one way, and the last two
        // only come once it has.
        case KIO::ERR_ACCESS_DENIED:
        case KIO::ERR_CANNOT_LOGIN:
        case KIO::ERR_CANNOT_AUTHENTICATE:
        case KIO::ERR_DOES_NOT_EXIST:
        case KIO::ERR_USER_CANCELED:
        case KIO::ERR_PASSWD_SERVER:
            setState(QStringLiteral("password"));
            return;
        default:
            setState(QStringLiteral("failed"), Drives::notAnswering(m_name));
            return;
        }
        QCollator order;
        order.setNumericMode(true);
        order.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(names->begin(), names->end(), order);
        beginResetModel();
        for (const QString &name : std::as_const(*names)) {
            m_places.append({name, QUrl(), QStringLiteral("\\\\") + host + QLatin1Char('\\') + name});
        }
        endResetModel();
        Q_EMIT countChanged();
        setState(QStringLiteral("done"));
    });
}

#include "moc_networkplaces.cpp"
