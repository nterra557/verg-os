#pragma once

#include "model.h"
#include "topics.h"
#include "vectors.h"

#include <QHash>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>

// Answers questions. Everything is read when it is first needed. All of it
// belongs to one worker thread, but abandon() can be called from anywhere.
class Engine
{
public:
    explicit Engine(const QString &folder);

    // The English model and topics, ready for the first question.
    bool warm();

    // The reply as JSON, or nothing when it was abandoned or can't be given.
    std::optional<QString> find(const QString &question, const QString &language, const QStringList &missingPages, int limit);
    std::optional<QString> topic(const QString &id, const QString &language);

    void abandon();
    void resume();

    // Keeps the nearest results even when nothing is close, for tools/ask.py.
    void keepAll() { m_keepAll = true; }

    // "de_AT.UTF-8" is "de", "zh_HK" is "zh-tw", anything unknown "".
    static QString folderFor(const QString &language);

private:
    const Topics *topicsIn(const QString &folder);

    QString m_folder;
    Model m_model;
    Vectors m_vectors;
    QHash<QString, std::shared_ptr<Topics>> m_topics;
    bool m_vectorsOpen = false;
    bool m_keepAll = false;
};
