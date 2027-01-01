#include "tokenizer.h"

#include <QFile>

#include <limits>

namespace
{
constexpr int LongestWord = 100;

bool isControl(char32_t c)
{
    switch (QChar::category(c)) {
    case QChar::Other_Control:
    case QChar::Other_Format:
    case QChar::Other_Surrogate:
    case QChar::Other_PrivateUse:
        return true;
    default:
        return false;
    }
}

bool isSpace(char32_t c)
{
    return c == U'\t' || c == U'\n' || c == U'\r' || QChar::isSpace(c);
}

bool isPunctuation(char32_t c)
{
    // BERT counts every ASCII symbol, such as $ and +, as punctuation too.
    if ((c >= 33 && c <= 47) || (c >= 58 && c <= 64) || (c >= 91 && c <= 96) || (c >= 123 && c <= 126)) {
        return true;
    }
    return QChar::isPunct(c);
}

// Written without spaces, so BERT takes each one as a word. Kana and Hangul
// are not in its list.
bool isIdeograph(char32_t c)
{
    return (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x20000 && c <= 0x2A6DF)
        || (c >= 0x2A700 && c <= 0x2B73F) || (c >= 0x2B740 && c <= 0x2B81F) || (c >= 0x2B820 && c <= 0x2CEAF)
        || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0x2F800 && c <= 0x2FA1F);
}

QString joined(const QList<uint> &word, int from, int to)
{
    return QString::fromUcs4(reinterpret_cast<const char32_t *>(word.constData()) + from, to - from);
}
}

bool Tokenizer::load(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    m_vocab.clear();
    m_pieces.clear();
    while (!file.atEnd()) {
        QByteArray line = file.readLine();
        while (line.endsWith('\n') || line.endsWith('\r')) {
            line.chop(1);
        }
        const QString piece = QString::fromUtf8(line);
        m_vocab.insert(piece, int(m_pieces.size()));
        m_pieces.append(piece);
    }
    m_unknown = m_vocab.value(QStringLiteral("[UNK]"), -1);
    m_start = m_vocab.value(QStringLiteral("[CLS]"), -1);
    m_end = m_vocab.value(QStringLiteral("[SEP]"), -1);
    return m_unknown >= 0 && m_start >= 0 && m_end >= 0;
}

QVector<int> Tokenizer::ids(const QString &text, int limit) const
{
    QString clean;
    clean.reserve(text.size());
    const auto letters = text.toUcs4();
    for (const uint value : letters) {
        const char32_t c = value;
        if (isSpace(c)) {
            clean += u' ';
        } else if (c == 0 || c == 0xFFFD || isControl(c)) {
            continue;
        } else if (isIdeograph(c)) {
            clean += u' ';
            clean += QChar::fromUcs4(c);
            clean += u' ';
        } else {
            clean += QChar::fromUcs4(c);
        }
    }

    QVector<int> found;
    QList<uint> word;
    const auto finish = [&] {
        if (word.isEmpty()) {
            return;
        }
        QVector<int> cut;
        int from = 0;
        while (word.size() <= LongestWord && from < word.size()) {
            int to = int(word.size());
            int id = -1;
            for (; to > from; --to) {
                const QString piece = joined(word, from, to);
                id = m_vocab.value(from ? QStringLiteral("##") + piece : piece, -1);
                if (id >= 0) {
                    break;
                }
            }
            if (id < 0) {
                break;
            }
            cut.append(id);
            from = to;
        }
        // One part it doesn't know makes the whole word unknown.
        if (from < word.size()) {
            cut = {m_unknown};
        }
        found += cut;
        word.clear();
    };

    const auto plain = clean.normalized(QString::NormalizationForm_D).toUcs4();
    for (const uint value : plain) {
        if (found.size() >= limit) {
            break;
        }
        if (QChar::category(value) == QChar::Mark_NonSpacing) {
            continue;
        }
        const char32_t c = QChar::toLower(value);
        if (isSpace(c)) {
            finish();
        } else if (isPunctuation(c)) {
            finish();
            word.append(c);
            finish();
        } else {
            word.append(c);
        }
    }
    finish();
    if (found.size() > limit) {
        found.resize(limit);
    }
    return found;
}

QStringList Tokenizer::pieces(const QString &text) const
{
    QStringList names;
    const auto found = ids(text, std::numeric_limits<int>::max());
    for (const int id : found) {
        names.append(m_pieces.at(id));
    }
    return names;
}

QVector<qint64> Tokenizer::encode(const QString &text, int limit) const
{
    QVector<qint64> all{m_start};
    const auto found = ids(text, limit - 2);
    for (const int id : found) {
        all.append(id);
    }
    all.append(m_end);
    return all;
}
