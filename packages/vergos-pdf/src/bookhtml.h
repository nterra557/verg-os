#pragma once

#include "bookmodel.h"

#include <QStringList>

#include <memory>

// Turns a book's own pages (HTML of any age, tidy or not) into BookSections.
// It only ever reads text, structure and a handful of styles: scripts, forms,
// frames, sound and anything on the internet are left out as if they were not
// there.
class BookStyles
{
public:
    BookStyles();
    ~BookStyles();
    BookStyles(const BookStyles &) = delete;
    BookStyles &operator=(const BookStyles &) = delete;
    void add(const QString &css);

    struct Private;
    std::unique_ptr<Private> d;
};

namespace BookHtml
{
// `file` is the page's name inside the book, which its links and pictures are
// named from. A drawing written into the page itself is added to `drawings`.
BookSection read(const QString &html, const QString &file, const BookStyles &styles, QHash<QString, QByteArray> *drawings);
// The stylesheets a page names, and any written into it.
QStringList sheets(const QString &html, const QString &file, QString *inPage);
// "../images/a.jpg" named from "text/one.html".
QString resolve(const QString &file, const QString &link);
// Text with its &amp; and the like read.
QString plain(const QString &html);
// Bytes in whatever encoding they say they are in.
QString decode(const QByteArray &bytes);
// Works out the text and places of a section once its runs are in.
void settle(BookSection &section);
}
