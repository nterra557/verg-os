#include "messenger.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSaveFile>

using namespace Qt::StringLiterals;

Messenger::Messenger(const QString &service, const QString &data, QObject *parent)
    : QObject(parent)
    , m_service(service)
    , m_data(data + u'/' + service)
{
    m_process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &Messenger::read);
    connect(&m_process, &QProcess::finished, this, &Messenger::ended);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            ended();
        }
    });
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, &Messenger::start);
}

Messenger::~Messenger()
{
    // Its database has to be closed properly.
    m_process.disconnect(this);
    m_process.closeWriteChannel();
    if (running() && !m_process.waitForFinished(5000)) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

QString Messenger::program() const
{
    const QString folder = qEnvironmentVariable("VERGOS_MESSAGES_ENGINES", u"/usr/libexec/vergos-messages"_s);
    return folder + u'/' + m_service;
}

bool Messenger::installed() const
{
    return QFileInfo(program()).isExecutable();
}

QByteArray Messenger::key() const
{
    QFile file(m_data + u"/key"_s);
    if (file.open(QIODevice::ReadOnly)) {
        return file.readAll();
    }
    QByteArray bytes(32, Qt::Uninitialized);
    QRandomGenerator::system()->generate(bytes.begin(), bytes.end());
    const QByteArray made = bytes.toHex();
    QSaveFile save(m_data + u"/key"_s);
    if (!save.open(QIODevice::WriteOnly)) {
        return {};
    }
    save.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    save.write(made);
    return save.commit() ? made : QByteArray();
}

void Messenger::start()
{
    m_wanted = true;
    if (running() || !installed()) {
        return;
    }
    QDir().mkpath(m_data + u"/store"_s);
    QFile::setPermissions(m_data, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QByteArray secret = key();
    if (secret.isEmpty()) {
        m_state = {{u"state"_s, u"broken"_s}};
        Q_EMIT stateChanged();
        return;
    }
    m_pending.clear();
    m_process.start(program(), QStringList());
    send(u"start"_s, {{u"data"_s, m_data + u"/store"_s}, {u"key"_s, QString::fromLatin1(secret)}});
}

void Messenger::stop()
{
    m_wanted = false;
    m_again.stop();
    m_state = {};
    m_process.closeWriteChannel();
}

void Messenger::forget(const QJsonObject &left)
{
    stop();
    if (running() && !m_process.waitForFinished(6000)) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
    QDir(m_data).removeRecursively();
    m_state = left;
}

void Messenger::send(const QString &op, QJsonObject request)
{
    if (!running()) {
        return;
    }
    request.insert(u"op"_s, op);
    m_process.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
}

void Messenger::ask(const QString &op, QJsonObject request, const Then &then)
{
    if (!running()) {
        then({});
        return;
    }
    const int n = ++m_next;
    m_asked.insert(n, then);
    request.insert(u"n"_s, n);
    send(op, request);
}

void Messenger::read()
{
    m_pending += m_process.readAllStandardOutput();
    for (qsizetype end; (end = m_pending.indexOf('\n')) >= 0;) {
        const QJsonObject said = QJsonDocument::fromJson(m_pending.first(end)).object();
        m_pending.remove(0, end + 1);
        const QString type = said.value("type"_L1).toString();
        if (type == "reply"_L1) {
            if (const Then then = m_asked.take(said.value("n"_L1).toInt())) {
                then(said);
            }
        } else if (type == "state"_L1) {
            m_state = said;
            if (ready()) {
                m_falls = 0;
            }
            Q_EMIT stateChanged();
        } else if (!type.isEmpty()) {
            Q_EMIT event(said);
        }
    }
}

void Messenger::ended()
{
    const auto asked = std::exchange(m_asked, {});
    for (const Then &then : asked) {
        then({});
    }
    if (!m_wanted) {
        return;
    }
    // Later each time, so one that cannot run does not keep the PC busy.
    m_again.start(std::min(1000 << std::min(m_falls++, 9), 300000));
    m_state = {{u"state"_s, u"starting"_s}};
    Q_EMIT stateChanged();
}
