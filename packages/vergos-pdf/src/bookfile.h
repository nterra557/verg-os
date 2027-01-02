#pragma once

#include "bookmodel.h"

#include <QImage>
#include <QStringList>

#include <functional>
#include <memory>

struct BookEntry {
    QString title;
    int level = 0;
    int section = -1;
    int at = 0;
};

// A book read from its file: EPUB, FB2 (plain or zipped), or a Kindle book
// without copy protection.
struct BookData {
    QString title;
    QString author;
    QString language;
    // Pages are turned from left to right, as in Arabic, Hebrew and much
    // Japanese.
    bool rightToLeft = false;
    QList<BookSection> sections;
    QList<BookEntry> contents;
    // Pictures by the names the sections give them, read when asked for.
    std::function<QByteArray(const QString &)> picture;
    QString cover;
    // A sentence, when it couldn't be read.
    QString error;

    // The section and character a "file#part" link leads to.
    std::pair<int, int> place(const QString &link) const;
    qint64 length() const;
};

namespace BookFile
{
bool isBook(const QString &path);
std::shared_ptr<BookData> read(const QString &path);
// Just what the home page shows, without reading the whole book where the
// format allows it.
struct About {
    QString title;
    QString author;
    QImage cover;
    bool ok = false;
};
About about(const QString &path);
QImage image(const QByteArray &bytes, const QSize &within);
}
