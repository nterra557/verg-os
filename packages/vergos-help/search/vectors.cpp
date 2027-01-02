#include "vectors.h"

#include "ranking.h"

#include <QCryptographicHash>
#include <QSaveFile>
#include <QStringList>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <numeric>

static_assert(std::endian::native == std::endian::little);

namespace
{
constexpr char Magic[4] = {'W', 'S', 'V', '1'};
constexpr qsizetype Header = 4 + 4 * 4 + 32;
}

QByteArray Vectors::fingerprint(const QStringList &ids)
{
    return QCryptographicHash::hash(ids.join(u'\n').toUtf8(), QCryptographicHash::Sha256);
}

bool Vectors::write(const QString &path, const QStringList &ids, const QVector<QVector<int>> &topics, const QVector<QVector<float>> &vectors)
{
    QByteArray steps;
    QByteArray values;
    QByteArray linkVectors;
    QByteArray linkTopics;
    const auto number = [](QByteArray &to, quint32 value) { to.append(reinterpret_cast<const char *>(&value), 4); };
    const quint32 size = vectors.isEmpty() ? 0 : quint32(vectors.first().size());
    for (qsizetype i = 0; i < vectors.size(); ++i) {
        float largest = 0;
        for (const float value : vectors[i]) {
            largest = std::max(largest, std::abs(value));
        }
        const float step = largest > 0 ? largest / 127.f : 1.f;
        steps.append(reinterpret_cast<const char *>(&step), 4);
        for (const int topic : topics[i]) {
            number(linkVectors, quint32(i));
            number(linkTopics, quint32(topic));
        }
        for (const float value : vectors[i]) {
            values.append(char(qint8(std::lround(value / step))));
        }
    }
    QByteArray head(Magic, 4);
    number(head, size);
    number(head, quint32(vectors.size()));
    number(head, quint32(ids.size()));
    number(head, quint32(linkTopics.size() / 4));
    head += fingerprint(ids);
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(head + linkVectors + linkTopics + steps + values) >= 0 && file.commit();
}

bool Vectors::open(const QString &path, const QStringList &ids)
{
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly) || m_file.size() < Header) {
        return false;
    }
    const uchar *data = m_file.map(0, m_file.size());
    if (!data || std::memcmp(data, Magic, 4) != 0) {
        return false;
    }
    std::memcpy(&m_size, data + 4, 4);
    std::memcpy(&m_count, data + 8, 4);
    std::memcpy(&m_topics, data + 12, 4);
    std::memcpy(&m_links, data + 16, 4);
    if (m_topics != quint32(ids.size()) || QByteArray::fromRawData(reinterpret_cast<const char *>(data) + 20, 32) != fingerprint(ids)
        || m_file.size() != Header + qint64(m_links) * 8 + qint64(m_count) * (4 + qint64(m_size))) {
        return false;
    }
    m_linkVector = reinterpret_cast<const quint32 *>(data + Header);
    m_linkTopic = m_linkVector + m_links;
    m_step = reinterpret_cast<const float *>(m_linkTopic + m_links);
    m_values = reinterpret_cast<const qint8 *>(m_step + m_count);
    return std::all_of(m_linkVector, m_linkVector + m_links, [this](quint32 vector) { return vector < m_count; })
        && std::all_of(m_linkTopic, m_linkTopic + m_links, [this](quint32 topic) { return topic < m_topics; });
}

QVector<float> Vectors::nearest(const QVector<float> &question) const
{
    QVector<float> near(m_topics, -1.f);
    if (question.size() != qsizetype(m_size)) {
        return near;
    }
    // Whole numbers on both sides: the compiler turns the sum into a few
    // instructions every 64 bit processor has.
    float largest = 0;
    for (const float value : question) {
        largest = std::max(largest, std::abs(value));
    }
    const float step = largest > 0 ? largest / 2047.f : 1.f;
    QVector<qint16> asked(m_size);
    for (quint32 d = 0; d < m_size; ++d) {
        asked[d] = qint16(std::lround(question[d] / step));
    }
    const qint16 *a = asked.constData();
    QVector<float> likeness(m_count);
    for (quint32 i = 0; i < m_count; ++i) {
        const qint8 *b = m_values + size_t(i) * m_size;
        qint32 sum = 0;
        for (quint32 d = 0; d < m_size; ++d) {
            sum += qint32(a[d]) * qint32(b[d]);
        }
        likeness[i] = float(sum) * step * m_step[i];
    }
    struct Best {
        std::array<float, Tuning::Agreeing> of;
        int count = 0;
    };
    QVector<Best> best(m_topics);
    for (quint32 i = 0; i < m_links; ++i) {
        Best &topic = best[m_linkTopic[i]];
        const float value = likeness[m_linkVector[i]];
        int at = topic.count < Tuning::Agreeing ? topic.count++ : Tuning::Agreeing;
        // Kept in order, the best first.
        for (; at > 0 && topic.of[at - 1] < value; --at) {
            if (at < Tuning::Agreeing) {
                topic.of[at] = topic.of[at - 1];
            }
        }
        if (at < Tuning::Agreeing) {
            topic.of[at] = value;
        }
    }
    for (quint32 i = 0; i < m_topics; ++i) {
        const Best &topic = best[i];
        if (topic.count > 0) {
            const float average = std::accumulate(topic.of.begin(), topic.of.begin() + topic.count, 0.f) / float(topic.count);
            near[i] = float((1 - Tuning::Agreement) * topic.of[0] + Tuning::Agreement * average);
        }
    }
    return near;
}
