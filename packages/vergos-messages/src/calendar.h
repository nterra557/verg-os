#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>

// Puts an event in the person's own calendar, the one the Calendar app
// adds to.
class Calendar : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // An hour long, with the conversation's name and words. added() tells
    // how it went.
    void add(const QString &message, const QString &title, const QString &notes, const QDateTime &start);

Q_SIGNALS:
    void added(const QString &message, const QDateTime &start, bool ok);
};
