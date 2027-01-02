#pragma once

#include <QString>
#include <QVariant>

// What Read aloud reads from: the pages of a document, or the sections of a
// book, each a part with pieces to speak in order ({ text, paragraph } and
// whatever the view needs to show which piece it is).
class ReadingSource
{
public:
    virtual ~ReadingSource() = default;
    virtual int readingParts() const = 0;
    virtual QVariantList readingPieces(int part, int first = 0, int last = -1) = 0;
    // The file, and the language it says it is in, if it does.
    virtual QString readingFile() const = 0;
    virtual QString readingLanguage() const = 0;
};
