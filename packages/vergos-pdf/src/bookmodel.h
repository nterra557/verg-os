#pragma once

#include <QHash>
#include <QList>
#include <QString>

// A book as Reader keeps it: its words in sections and paragraphs, with the
// little of the publisher's styling that belongs in any lettering and on any
// paper. Places in it are a section and how many characters into it, so they
// hold whatever the text size and the window.
struct BookRun {
    enum Flag { Bold = 1, Italic = 2, Underline = 4, Struck = 8, Raised = 16, Lowered = 32, SmallCaps = 64, Mono = 128 };
    QString text;
    int flags = 0;
    double scale = 1;
    // Where a link leads: "file#part" inside the book, or a web address.
    QString link;
    // The name of the picture this run is, its text being one character.
    QString image;
    bool operator==(const BookRun &) const = default;
};

struct BookBlock {
    enum Kind { Paragraph, Heading, Picture, Rule, Code };
    enum Align { Natural, Left, Centre, Right, Justified };
    Kind kind = Paragraph;
    int level = 0;
    Align align = Natural;
    // In ems of the text.
    double left = 0;
    double right = 0;
    double first = 0;
    double before = 0;
    double after = 0;
    // The book says nothing about its paragraphs, so Reader's own way is used.
    bool plain = true;
    bool newPage = false;
    // A bullet or number, set in the margin.
    QString marker;
    QList<BookRun> runs;
    // The cell this is in, -1 outside a table.
    int table = -1;
    int row = 0;
    int column = 0;
    bool head = false;
    // Where it starts in its section.
    int at = 0;
    QString text;
};

struct BookSection {
    QString file;
    QList<BookBlock> blocks;
    // Named places, to characters into the section.
    QHash<QString, int> anchors;
    // Each paragraph is followed by one character for its end.
    int length = 0;
    QString text() const;
};
