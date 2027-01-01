#pragma once

#include <QString>

// Who keeps a conversation: vergos-link the texts of a phone, and
// vergos-messages-accounts those of a messenger, whose ids begin with the
// service ("telegram:4711"). Both are spoken to in the same way.
struct Source {
    QString service;
    QString path;
    QString interface;
};

inline const Source TextSource{QStringLiteral("org.vergos.Link"), QStringLiteral("/org/vergos/Link/Messages"), QStringLiteral("org.vergos.Link.Messages")};
inline const Source MessengerSource{QStringLiteral("org.vergos.Messages.Accounts"), QStringLiteral("/org/vergos/Messages/Accounts"),
                                    QStringLiteral("org.vergos.Messages.Accounts")};

inline const Source &sourceOf(const QString &conversation)
{
    return conversation.contains(QLatin1Char(':')) ? MessengerSource : TextSource;
}
