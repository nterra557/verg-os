#pragma once

#include <QObject>
#include <QString>

// Gets a messenger's engine from the VERGOS software source, the way the
// Store does. The install card shows it too.
class Installer : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    QString service() const { return m_service; }
    int percent() const { return m_percent; }
    void install(const QString &service, const QString &package);

Q_SIGNALS:
    void changed();
    void finished(const QString &service, bool ok);

private:
    void end(bool ok);

    QString m_service;
    int m_percent = -1;
};
