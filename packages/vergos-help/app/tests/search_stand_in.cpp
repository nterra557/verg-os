// Stands in for the search service, so the app can be tried without the
// model: the same name, path and methods on the session bus, with answers
// made up from the guides' own words. "sure ..." and "nothing ..." at the
// start of a question pick the level; anything else gets "maybe".
//
//   search-stand-in [--slow MS] [--fingerprint none|enrolled] [--phone none|linked]
//
// The last two also stand in for fprintd (on the system bus, which has to be
// a private one) and for the linked devices service.

#include "guides.h"
#include "wordsearch.h"

#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

class Service : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.vergos.Search1")

public:
    explicit Service(int slow)
        : m_words(&m_guides)
        , m_slow(slow)
    {
    }

public Q_SLOTS:
    QString Find(const QString &question, const QString &, const QStringList &, int limit)
    {
        QString level = QStringLiteral("maybe");
        QString asked = question;
        if (question.startsWith(QLatin1String("sure "))) {
            level = QStringLiteral("sure");
            asked = question.mid(5);
        } else if (question.startsWith(QLatin1String("nothing"))) {
            return answer(QStringLiteral("none"), {});
        }
        QJsonArray results;
        for (const QVariant &r : m_words.find(asked, limit).value(QStringLiteral("results")).toList()) {
            results << full(r.toMap().value(QStringLiteral("id")).toString());
        }
        return answer(results.isEmpty() ? QStringLiteral("none") : level, results);
    }

    QString Topic(const QString &id, const QString &)
    {
        return QString::fromUtf8(QJsonDocument(full(id)).toJson(QJsonDocument::Compact));
    }

    Q_NOREPLY void Warm() { }

private:
    QString answer(const QString &level, const QJsonArray &results)
    {
        const QString text = QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("level"), level}, {QStringLiteral("results"), results}}).toJson());
        if (m_slow > 0) {
            setDelayedReply(true);
            const QDBusMessage asked = message();
            QTimer::singleShot(m_slow, this, [asked, text] {
                QDBusConnection::sessionBus().send(asked.createReply(text));
            });
        }
        return text;
    }

    QJsonObject full(const QString &id)
    {
        if (id == QLatin1String("page:phone")) {
            return {{QStringLiteral("id"), id}, {QStringLiteral("kind"), QStringLiteral("page")}, {QStringLiteral("title"), QStringLiteral("Linked devices")},
                    {QStringLiteral("where"), QStringLiteral("Settings, Linked devices")}, {QStringLiteral("page"), QStringLiteral("phone")},
                    {QStringLiteral("app"), QString()}, {QStringLiteral("article"), QString()}, {QStringLiteral("anchor"), QString()},
                    {QStringLiteral("steps"), QStringLiteral("Link your phone or another PC for notifications, the clipboard and files.")},
                    {QStringLiteral("cut"), false}, {QStringLiteral("show"), true}, {QStringLiteral("score"), 1.0}};
        }
        const QString article = id.section(u'#', 0, 0);
        const QString anchor = m_guides.heading(article, id.section(u'#', 1));
        QFile file(m_guides.file(article).path);
        if (!file.open(QIODevice::ReadOnly)) {
            return {};
        }
        QString body;
        const Markdown::Front front = Markdown::front(QString::fromUtf8(file.readAll()), &body);
        // The section's Markdown, to its first paragraph and list.
        QStringList section;
        QString title = front.title;
        bool inside = anchor.isEmpty();
        for (const QString &line : body.split(u'\n')) {
            if (line.startsWith(QLatin1String("## "))) {
                if (inside) {
                    break;
                }
                const auto heads = Markdown::sections(Markdown::parse(line));
                inside = !heads.isEmpty() && heads.first().anchor == anchor;
                title = inside ? heads.first().title : title;
                continue;
            }
            if (inside && !line.startsWith(u'|')) {
                section << line;
            }
        }
        QStringList steps;
        int items = 0;
        for (const QString &line : std::as_const(section)) {
            const bool item = !line.isEmpty() && (line.startsWith(QLatin1String("- ")) || line.at(0).isDigit());
            items += item;
            if (items > 5 || (items == 0 && steps.size() > 2) || line.startsWith(u'#')) {
                break;
            }
            steps << line;
        }
        const QString page = article == QLatin1String("using/displays") ? QStringLiteral("nightlight") : QString();
        const QString app = article == QLatin1String("apps/backup") ? QStringLiteral("org.vergos.backup") : QString();
        return {{QStringLiteral("id"), id}, {QStringLiteral("kind"), QStringLiteral("guide")}, {QStringLiteral("title"), title},
                {QStringLiteral("where"), page.isEmpty() ? app.isEmpty() ? front.title : QStringLiteral("Backup") : QStringLiteral("Settings, System, Display, Night light")},
                {QStringLiteral("page"), page}, {QStringLiteral("pageTitle"), page.isEmpty() ? QString() : QStringLiteral("Night light")}, {QStringLiteral("app"), app},
                {QStringLiteral("article"), article}, {QStringLiteral("anchor"), anchor}, {QStringLiteral("steps"), steps.join(u'\n')}, {QStringLiteral("cut"), items > 5}, {QStringLiteral("show"), !page.isEmpty() || !app.isEmpty()},
                {QStringLiteral("score"), 1.0}};
    }

    Guides m_guides;
    WordSearch m_words;
    int m_slow;
};

class Manager : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "net.reactivated.Fprint.Manager")
public Q_SLOTS:
    QDBusObjectPath GetDefaultDevice() { return QDBusObjectPath(QStringLiteral("/net/reactivated/Fprint/Device/0")); }
};

class Reader : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "net.reactivated.Fprint.Device")
public:
    bool enrolled = false;
public Q_SLOTS:
    QStringList ListEnrolledFingers(const QString &)
    {
        if (!enrolled) {
            sendErrorReply(QStringLiteral("net.reactivated.Fprint.Error.NoEnrolledPrints"), QStringLiteral("No prints"));
            return {};
        }
        return {QStringLiteral("right-index-finger")};
    }
};

class Link : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.vergos.Link")
public:
    bool linked = false;
public Q_SLOTS:
    QList<QVariantMap> Devices()
    {
        QList<QVariantMap> list{{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("type"), QStringLiteral("desktop")}}};
        if (linked) {
            list << QVariantMap{{QStringLiteral("id"), QStringLiteral("b")}, {QStringLiteral("type"), QStringLiteral("phone")}};
        }
        return list;
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCommandLineParser parser;
    const QString slow = QStringLiteral("slow"), finger = QStringLiteral("fingerprint"), phone = QStringLiteral("phone");
    parser.addOptions({{slow, {}, QStringLiteral("ms")}, {finger, {}, QStringLiteral("state")}, {phone, {}, QStringLiteral("state")}});
    parser.process(app);
    qDBusRegisterMetaType<QList<QVariantMap>>();

    QDBusConnection session = QDBusConnection::sessionBus();
    Service service(parser.value(slow).toInt());
    session.registerObject(QStringLiteral("/org/vergos/Search1"), &service, QDBusConnection::ExportAllSlots);
    bool ok = session.registerService(QStringLiteral("org.vergos.Search1"));

    Link link;
    if (parser.isSet(phone)) {
        link.linked = parser.value(phone) == QLatin1String("linked");
        session.registerObject(QStringLiteral("/org/vergos/Link"), &link, QDBusConnection::ExportAllSlots);
        ok = session.registerService(QStringLiteral("org.vergos.Link")) && ok;
    }
    Manager manager;
    Reader reader;
    if (parser.isSet(finger)) {
        reader.enrolled = parser.value(finger) == QLatin1String("enrolled");
        QDBusConnection system = QDBusConnection::systemBus();
        system.registerObject(QStringLiteral("/net/reactivated/Fprint/Manager"), &manager, QDBusConnection::ExportAllSlots);
        system.registerObject(QStringLiteral("/net/reactivated/Fprint/Device/0"), &reader, QDBusConnection::ExportAllSlots);
        ok = system.registerService(QStringLiteral("net.reactivated.Fprint")) && ok;
    }
    if (!ok) {
        qCritical().noquote() << "a name could not be taken on the bus:" << session.lastError().message() << QDBusConnection::systemBus().lastError().message();
        return 1;
    }
    return app.exec();
}

#include "search_stand_in.moc"
