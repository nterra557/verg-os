#include "emoji.h"

#include <QFile>
#include <QHash>
#include <QLocale>
#include <QMap>
#include <QStandardPaths>
#include <QtEndian>

using namespace Qt::StringLiterals;

namespace
{
struct One {
    QString emoji;
    QString words;
    int group;
};

// A count, then for each: the emoji, its name, its kind, and a count of words
// it stands for. Every text has its length in bytes before it.
class Reader
{
public:
    explicit Reader(const QByteArray &data)
        : m_data(data)
    {
    }
    quint32 number()
    {
        if (m_at + 4 > m_data.size()) {
            m_good = false;
            return 0;
        }
        m_at += 4;
        return qFromLittleEndian<quint32>(m_data.constData() + m_at - 4);
    }
    QString text()
    {
        const qsizetype size = number();
        if (!m_good || size > m_data.size() - m_at) {
            m_good = false;
            return {};
        }
        m_at += size;
        return QString::fromUtf8(m_data.constData() + m_at - size, size);
    }
    bool good() const { return m_good; }

private:
    QByteArray m_data;
    qsizetype m_at = 0;
    bool m_good = true;
};

bool toned(const QString &emoji)
{
    const QList<uint> points = emoji.toUcs4();
    return std::any_of(points.cbegin(), points.cend(), [](uint c) { return c >= 0x1f3fb && c <= 0x1f3ff; });
}

QList<One> load(const QString &language)
{
    QFile file(QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"plasma/emoji/"_s + language + u".dict"_s));
    if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return {};
    }
    Reader in(qUncompress(file.readAll()));
    QList<One> all;
    for (quint32 left = in.number(); left > 0 && in.good(); --left) {
        One one;
        one.emoji = in.text();
        one.words = in.text();
        one.group = int(in.number());
        for (quint32 more = in.number(); more > 0 && in.good(); --more) {
            one.words += u'\n' + in.text();
        }
        // One of each, not one for every colour of skin.
        if (in.good() && !toned(one.emoji)) {
            one.words = one.words.toCaseFolded();
            all.append(one);
        }
    }
    return all;
}

const QList<One> &all()
{
    static const QList<One> list = [] {
        static const QHash<QString, QString> other{{u"nb"_s, u"no"_s}, {u"zh_TW"_s, u"zh_Hant"_s}, {u"zh_HK"_s, u"zh_Hant_HK"_s}};
        const QString name = QLocale().name();
        const QString language = name.section(u'_', 0, 0);
        for (const QString &one : {other.value(name, name), other.value(language, language), u"en"_s}) {
            if (const QList<One> found = load(one); !found.isEmpty()) {
                return found;
            }
        }
        return QList<One>();
    }();
    return list;
}
}

QVariantList Emoji::groups()
{
    QMap<int, QStringList> kinds;
    for (const One &one : all()) {
        kinds[one.group].append(one.emoji);
    }
    QVariantList list;
    for (const QStringList &emoji : std::as_const(kinds)) {
        list.append(QVariantMap{{u"icon"_s, emoji.first()}, {u"emoji"_s, emoji}});
    }
    return list;
}

QStringList Emoji::find(const QString &words)
{
    const QString sought = words.trimmed().toCaseFolded();
    QStringList begin;
    QStringList within;
    for (const One &one : all()) {
        if (one.words.startsWith(sought) || one.words.contains(u'\n' + sought)) {
            begin.append(one.emoji);
        } else if (one.words.contains(sought)) {
            within.append(one.emoji);
        }
    }
    // "cat" is not a telephone, which is for communication.
    return begin.isEmpty() ? within : begin;
}
