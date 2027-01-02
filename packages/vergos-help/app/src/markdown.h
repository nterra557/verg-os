#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// The Markdown the guides are written in, read into blocks the app can lay
// out: CommonMark's everyday parts, tables, Starlight's asides (:::note) and
// the few components the guides use (Aside, LinkCard, Card, Steps, Tabs).
// The guides' own test (tests/guides_test.cpp) reads every article in every
// language through this and fails on anything left over.
namespace Markdown
{

struct Run {
    QString text;
    bool bold = false;
    bool italic = false;
    bool struck = false;
    bool code = false;
    bool key = false;
    QString href;

    bool operator==(const Run &) const = default;
};
using Runs = QList<Run>;

struct Block {
    enum Kind { Heading, Paragraph, Item, Code, Table, Aside };

    Kind kind = Paragraph;
    // A heading's level, or how many lists the block is inside.
    int level = 0;
    // The heading's address on its page, as help.vergos.example gives it.
    QString anchor;
    Runs runs;
    // Which list an item belongs to, and its number (0 for a bullet).
    int list = 0;
    int number = 0;
    QString code;
    // A table's rows; the first is its heading.
    QList<QList<Runs>> rows;
    // "note", "tip", "caution" or "danger".
    QString aside;
    QList<Block> children;
};
using Blocks = QList<Block>;

struct Front {
    QString title;
    QString description;
    double order = 0;
    bool ordered = false;
};

// Splits the "---" lines at the top from the text under them.
Front front(const QString &file, QString *body = nullptr);

Blocks parse(const QString &body);
Runs inlineRuns(const QString &text);
QString plain(const Runs &runs);
QString plain(const Blocks &blocks);

// Every heading in order, with its level and address.
struct Section {
    int level = 0;
    QString title;
    QString anchor;
};
QList<Section> sections(const Blocks &blocks);

}
