#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

// The WordPiece tokenizer all-MiniLM-L6-v2 was trained with (BERT, uncased).
// It has to cut text exactly as the original does: a word cut differently
// gets other numbers, and the model quietly understands something else.
class Tokenizer
{
public:
    // vocab.txt, one piece a line, its line number being its id.
    bool load(const QString &path);

    // The text's pieces, without the [CLS] and [SEP] around them.
    QStringList pieces(const QString &text) const;

    // Ids ready for the model, [CLS] and [SEP] included, never more than limit.
    QVector<qint64> encode(const QString &text, int limit) const;

private:
    QVector<int> ids(const QString &text, int limit) const;

    QHash<QString, int> m_vocab;
    QStringList m_pieces;
    int m_unknown = -1;
    int m_start = -1;
    int m_end = -1;
};
