// Td without TDLib behind it: what is asked is kept for the test to look at
// and to answer.

#include "faketd.h"

QList<FakeTd::Asked> FakeTd::asked;
Td *FakeTd::td = nullptr;

Td::Td(QObject *parent)
    : QObject(parent)
{
    FakeTd::td = this;
}

Td::~Td() = default;

void Td::start()
{
    ++m_clientId;
}

void Td::send(QJsonObject request, Callback done)
{
    FakeTd::asked.append({request, std::move(done)});
}

QJsonObject Td::execute(const QJsonObject &)
{
    return {{QStringLiteral("entities"), QJsonArray()}};
}

void Td::deliver(const QByteArray &)
{
}
