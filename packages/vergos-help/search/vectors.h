#pragma once

#include <QByteArray>
#include <QFile>
#include <QString>
#include <QVector>

// The topics' vectors, one byte a number, read straight from the file.
//
// Little endian: "WSV1", then as 32 bit numbers how many numbers a vector has,
// how many vectors, topics and links there are; the 32 byte SHA-256 of the
// topics' ids; each link's vector and each link's topic; the size of one step
// of each vector; and then the vectors. Several topics can be asked for in
// the same words, and then they share the vector.
class Vectors
{
public:
    static QByteArray fingerprint(const QStringList &ids);
    // topics[n] are the topics vectors[n] stands for.
    static bool write(const QString &path, const QStringList &ids, const QVector<QVector<int>> &topics, const QVector<QVector<float>> &vectors);

    // False when the file is damaged or was made for other topics.
    bool open(const QString &path, const QStringList &ids);
    int count() const { return int(m_count); }

    // For each topic, how near it is: its nearest vector, with some of the
    // average of its five nearest, -1 without any.
    QVector<float> nearest(const QVector<float> &question) const;

private:
    QFile m_file;
    quint32 m_size = 0;
    quint32 m_count = 0;
    quint32 m_topics = 0;
    quint32 m_links = 0;
    const quint32 *m_linkVector = nullptr;
    const quint32 *m_linkTopic = nullptr;
    const float *m_step = nullptr;
    const qint8 *m_values = nullptr;
};
