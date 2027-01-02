#pragma once

#include "bookfile.h"

#include <QColor>
#include <QFont>
#include <QTextDocument>

#include <memory>

class QPainter;
class QTextCursor;

// How the words are set: the reader's choices and the room for one page.
struct BookSetting {
    QString family;
    int size = 19;
    double spacing = 1.6;
    int width = 0;
    int height = 0;
    bool operator==(const BookSetting &) const = default;
};

// A stretch of a section drawn over a colour: a match, what is being read
// aloud, a selection.
struct BookMark {
    int from = 0;
    int to = 0;
    QColor colour;
};

// Splits words at the ends of lines, with the patterns LibreOffice's language
// packs bring. Without any for the book's language, words stay whole.
class Hyphens
{
public:
    explicit Hyphens(const QString &language);
    ~Hyphens();
    Hyphens(const Hyphens &) = delete;
    Hyphens &operator=(const Hyphens &) = delete;
    // The characters of the text a word can be split before.
    QList<int> in(const QString &text) const;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

// One section set in pages. Every place in and out is in the section's own
// characters, not the document's, which also holds the hyphens.
class BookLayout
{
public:
    BookLayout(std::shared_ptr<const BookData> book, int section, const BookSetting &setting, const Hyphens &hyphens);
    ~BookLayout();
    BookLayout(const BookLayout &) = delete;
    BookLayout &operator=(const BookLayout &) = delete;

    int section() const;
    const BookSetting &setting() const;
    int pageCount() const;
    int pageStart(int page) const;
    int pageEnd(int page) const;
    int pageOf(int at) const;
    // The character nearest a point on a page; -1 for a point well clear of
    // any words when `exact`.
    int at(int page, const QPointF &point, bool exact = false) const;
    void paint(QPainter *painter, int page, const QColor &ink, bool darkPaper, const QList<BookMark> &marks) const;

private:
    void insert(QTextCursor &cursor, const BookBlock &block, double em, double width, double height, bool alone);
    // A heading never ends a page.
    void keepHeadings();
    void findPages();

    struct Private;
    std::unique_ptr<Private> d;
};
