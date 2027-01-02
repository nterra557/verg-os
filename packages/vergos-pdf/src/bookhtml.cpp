#include "bookhtml.h"

#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <QTextDocumentFragment>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <optional>

namespace
{
struct Tag {
    QString name;
    QHash<QString, QString> attributes;
    bool closing = false;
    bool empty = false;
};

const QSet<QString> &blockTags()
{
    static const QSet<QString> tags{
        QStringLiteral("p"),       QStringLiteral("div"),     QStringLiteral("section"),    QStringLiteral("article"), QStringLiteral("header"),
        QStringLiteral("footer"),  QStringLiteral("aside"),   QStringLiteral("blockquote"), QStringLiteral("h1"),      QStringLiteral("h2"),
        QStringLiteral("h3"),      QStringLiteral("h4"),      QStringLiteral("h5"),         QStringLiteral("h6"),      QStringLiteral("ul"),
        QStringLiteral("ol"),      QStringLiteral("li"),      QStringLiteral("dl"),         QStringLiteral("dt"),      QStringLiteral("dd"),
        QStringLiteral("pre"),     QStringLiteral("table"),   QStringLiteral("tr"),         QStringLiteral("td"),      QStringLiteral("th"),
        QStringLiteral("caption"), QStringLiteral("figure"),  QStringLiteral("figcaption"), QStringLiteral("body"),    QStringLiteral("html"),
        QStringLiteral("center"),  QStringLiteral("address"), QStringLiteral("main"),       QStringLiteral("nav"),     QStringLiteral("hgroup"),
        QStringLiteral("details"), QStringLiteral("summary"), QStringLiteral("thead"),      QStringLiteral("tbody"),   QStringLiteral("tfoot"),
    };
    return tags;
}

const QSet<QString> &silentTags()
{
    static const QSet<QString> tags{
        QStringLiteral("script"), QStringLiteral("style"), QStringLiteral("head"),   QStringLiteral("noscript"), QStringLiteral("iframe"),
        QStringLiteral("object"), QStringLiteral("video"), QStringLiteral("audio"),  QStringLiteral("template"), QStringLiteral("canvas"),
        QStringLiteral("form"),   QStringLiteral("select"), QStringLiteral("button"), QStringLiteral("textarea"), QStringLiteral("rp"),
        QStringLiteral("rt"),
    };
    return tags;
}

const QSet<QString> &voidTags()
{
    static const QSet<QString> tags{
        QStringLiteral("br"),  QStringLiteral("img"),    QStringLiteral("hr"),    QStringLiteral("link"),  QStringLiteral("meta"),  QStringLiteral("input"),
        QStringLiteral("wbr"), QStringLiteral("source"), QStringLiteral("track"), QStringLiteral("embed"), QStringLiteral("param"), QStringLiteral("area"),
        QStringLiteral("col"), QStringLiteral("base"),   QStringLiteral("image"),
    };
    return tags;
}

QString entity(const QString &name)
{
    if (name.startsWith(QLatin1Char('#'))) {
        const bool hex = name.size() > 1 && name.at(1).toLower() == QLatin1Char('x');
        bool ok = false;
        const uint code = QStringView(name).mid(hex ? 2 : 1).toUInt(&ok, hex ? 16 : 10);
        if (!ok || code == 0 || code > 0x10ffff || (code >= 0xd800 && code < 0xe000)) {
            return {};
        }
        const char32_t one = code;
        return QString::fromUcs4(&one, 1);
    }
    static thread_local QHash<QString, QString> known{
        {QStringLiteral("amp"), QStringLiteral("&")},
        {QStringLiteral("lt"), QStringLiteral("<")},
        {QStringLiteral("gt"), QStringLiteral(">")},
        {QStringLiteral("quot"), QStringLiteral("\"")},
        {QStringLiteral("apos"), QStringLiteral("'")},
        {QStringLiteral("nbsp"), QString(QChar::Nbsp)},
        {QStringLiteral("shy"), QString(QChar::SoftHyphen)},
    };
    auto found = known.constFind(name);
    if (found == known.constEnd()) {
        // Qt knows the rest of HTML's names.
        const QString written = QStringLiteral("&%1;").arg(name);
        const QString read = QTextDocumentFragment::fromHtml(written).toPlainText();
        found = known.insert(name, read == written ? QString() : read);
    }
    return found.value();
}

QString unescape(const QString &text)
{
    if (!text.contains(QLatin1Char('&'))) {
        return text;
    }
    QString out;
    out.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) != QLatin1Char('&')) {
            out += text.at(i);
            continue;
        }
        const qsizetype end = text.indexOf(QLatin1Char(';'), i);
        if (end > i + 1 && end - i < 34) {
            const QString read = entity(text.mid(i + 1, end - i - 1));
            if (!read.isEmpty()) {
                out += read;
                i = end;
                continue;
            }
        }
        out += QLatin1Char('&');
    }
    return out;
}

// Steps through HTML a tag or a stretch of text at a time.
class Tokens
{
public:
    explicit Tokens(const QString &html)
        : m_html(html)
    {
    }

    enum Kind { End, Text, Element };

    Kind next(QString &text, Tag &tag)
    {
        const qsizetype size = m_html.size();
        while (m_at < size) {
            if (m_html.at(m_at) != QLatin1Char('<')) {
                qsizetype end = m_html.indexOf(QLatin1Char('<'), m_at);
                if (end < 0) {
                    end = size;
                }
                text = unescape(m_html.mid(m_at, end - m_at));
                m_at = end;
                return Text;
            }
            const QStringView rest = QStringView(m_html).mid(m_at);
            if (rest.startsWith(QLatin1String("<!--"))) {
                skipPast(QStringLiteral("-->"));
                continue;
            }
            if (rest.startsWith(QLatin1String("<![CDATA["))) {
                const qsizetype from = m_at + 9;
                skipPast(QStringLiteral("]]>"));
                text = m_html.mid(from, std::max<qsizetype>(0, m_at - 3 - from));
                return Text;
            }
            if (rest.startsWith(QLatin1String("<!")) || rest.startsWith(QLatin1String("<?"))) {
                skipPast(QStringLiteral(">"));
                continue;
            }
            const QChar after = rest.size() > 1 ? rest.at(1) : QChar();
            if (!after.isLetter() && after != QLatin1Char('/')) {
                text = QStringLiteral("<");
                ++m_at;
                return Text;
            }
            m_start = m_at;
            readTag(tag);
            return Element;
        }
        return End;
    }

    // Where the tag just read began, and where reading has got to.
    qsizetype start() const
    {
        return m_start;
    }
    qsizetype at() const
    {
        return m_at;
    }
    // Everything up to and past a closing tag.
    void skipElement(const QString &name)
    {
        const qsizetype end = m_html.indexOf(QStringLiteral("</") + name, m_at, Qt::CaseInsensitive);
        if (end < 0) {
            m_at = m_html.size();
            return;
        }
        m_at = end;
        skipPast(QStringLiteral(">"));
    }

private:
    void skipPast(const QString &what)
    {
        const qsizetype end = m_html.indexOf(what, m_at);
        m_at = end < 0 ? m_html.size() : end + what.size();
    }

    void readTag(Tag &tag)
    {
        tag = {};
        const qsizetype size = m_html.size();
        ++m_at;
        if (m_at < size && m_html.at(m_at) == QLatin1Char('/')) {
            tag.closing = true;
            ++m_at;
        }
        const qsizetype from = m_at;
        while (m_at < size && !m_html.at(m_at).isSpace() && m_html.at(m_at) != QLatin1Char('>') && m_html.at(m_at) != QLatin1Char('/')) {
            ++m_at;
        }
        tag.name = m_html.mid(from, m_at - from).toLower();
        // xhtml:p and svg:image are p and image.
        tag.name = tag.name.mid(tag.name.indexOf(QLatin1Char(':')) + 1);
        while (m_at < size) {
            const QChar c = m_html.at(m_at);
            if (c == QLatin1Char('>')) {
                ++m_at;
                return;
            }
            if (c == QLatin1Char('/')) {
                tag.empty = m_at + 1 < size && m_html.at(m_at + 1) == QLatin1Char('>');
                ++m_at;
                continue;
            }
            if (c.isSpace()) {
                ++m_at;
                continue;
            }
            const qsizetype nameFrom = m_at;
            while (m_at < size && !m_html.at(m_at).isSpace() && !QStringLiteral("=>/").contains(m_html.at(m_at))) {
                ++m_at;
            }
            const QString name = m_html.mid(nameFrom, m_at - nameFrom).toLower();
            while (m_at < size && m_html.at(m_at).isSpace()) {
                ++m_at;
            }
            QString value;
            if (m_at < size && m_html.at(m_at) == QLatin1Char('=')) {
                ++m_at;
                while (m_at < size && m_html.at(m_at).isSpace()) {
                    ++m_at;
                }
                if (m_at < size && (m_html.at(m_at) == QLatin1Char('"') || m_html.at(m_at) == QLatin1Char('\''))) {
                    const QChar quote = m_html.at(m_at++);
                    qsizetype end = m_html.indexOf(quote, m_at);
                    if (end < 0) {
                        end = size;
                    }
                    value = m_html.mid(m_at, end - m_at);
                    m_at = std::min(size, end + 1);
                } else {
                    const qsizetype valueFrom = m_at;
                    while (m_at < size && !m_html.at(m_at).isSpace() && m_html.at(m_at) != QLatin1Char('>')) {
                        ++m_at;
                    }
                    value = m_html.mid(valueFrom, m_at - valueFrom);
                }
            } else if (m_at == nameFrom) {
                // Something no attribute starts with.
                ++m_at;
                continue;
            }
            if (!name.isEmpty()) {
                tag.attributes.insert(name, unescape(value));
            }
        }
    }

    const QString &m_html;
    qsizetype m_at = 0;
    qsizetype m_start = 0;
};

struct Element {
    QString tag;
    QStringList classes;
    QString id;
};

// One part of a selector: "p", ".note", "p.note", "#ch1".
struct Simple {
    QString tag;
    QStringList classes;
    QString id;
    bool matches(const Element &e) const
    {
        if (!tag.isEmpty() && tag != e.tag) {
            return false;
        }
        if (!id.isEmpty() && id != e.id) {
            return false;
        }
        return std::all_of(classes.begin(), classes.end(), [&](const QString &c) {
            return e.classes.contains(c);
        });
    }
};

using Declarations = QList<std::pair<QString, QString>>;

struct Rule {
    QList<Simple> parts;
    int weight = 0;
    Declarations declarations;

    bool matches(const QList<Element> &path) const
    {
        if (path.isEmpty() || !parts.constLast().matches(path.constLast())) {
            return false;
        }
        qsizetype part = parts.size() - 2;
        for (qsizetype i = path.size() - 2; i >= 0 && part >= 0; --i) {
            if (parts.at(part).matches(path.at(i))) {
                --part;
            }
        }
        return part < 0;
    }
};

Declarations readDeclarations(QStringView text)
{
    Declarations out;
    for (const QStringView one : text.split(QLatin1Char(';'))) {
        const qsizetype colon = one.indexOf(QLatin1Char(':'));
        if (colon <= 0) {
            continue;
        }
        QString value = one.mid(colon + 1).trimmed().toString().toLower();
        value.remove(QStringLiteral("!important"));
        out.append({one.left(colon).trimmed().toString().toLower(), value.trimmed()});
    }
    return out;
}

// The styles in force for one element, as handed down to those inside it.
struct Look {
    int flags = 0;
    double scale = 1;
    BookBlock::Align align = BookBlock::Natural;
    double left = 0;
    double right = 0;
    double first = 0;
    double before = 0;
    double after = 0;
    bool plain = true;
    bool hidden = false;
    bool newPage = false;
    bool pre = false;
    bool noMarker = false;
};

// A CSS length in ems. Percentages are of a line about 30 ems wide.
std::optional<double> ems(const QString &value, bool percentOfFont = false)
{
    static const QRegularExpression number(QStringLiteral("^([+-]?[0-9]*\\.?[0-9]+)\\s*([a-z%]*)$"));
    const QRegularExpressionMatch match = number.match(value);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    const double n = match.captured(1).toDouble();
    const QString unit = match.captured(2);
    if (unit == QLatin1String("em") || unit == QLatin1String("rem")) {
        return n;
    }
    if (unit == QLatin1String("%")) {
        return percentOfFont ? n / 100 : n / 100 * 30;
    }
    if (unit == QLatin1String("px") || unit.isEmpty()) {
        return n / 16;
    }
    if (unit == QLatin1String("pt")) {
        return n / 12;
    }
    if (unit == QLatin1String("ex")) {
        return n / 2;
    }
    if (unit == QLatin1String("in")) {
        return n * 6;
    }
    if (unit == QLatin1String("cm")) {
        return n * 2.36;
    }
    if (unit == QLatin1String("mm")) {
        return n * 0.236;
    }
    return std::nullopt;
}

void setFlag(Look &look, int flag, bool on)
{
    look.flags = on ? look.flags | flag : look.flags & ~flag;
}

struct Box {
    std::optional<double> top, right, bottom, left;
};

void apply(const Declarations &declarations, Look &look, Box &box, bool block)
{
    for (const auto &[name, value] : declarations) {
        if (name == QLatin1String("font-weight")) {
            setFlag(look, BookRun::Bold, value == QLatin1String("bold") || value == QLatin1String("bolder") || value.toInt() >= 600);
        } else if (name == QLatin1String("font-style")) {
            setFlag(look, BookRun::Italic, value == QLatin1String("italic") || value == QLatin1String("oblique"));
        } else if (name == QLatin1String("font-variant") || name == QLatin1String("font-variant-caps")) {
            setFlag(look, BookRun::SmallCaps, value.contains(QLatin1String("small-caps")));
        } else if (name == QLatin1String("text-decoration") || name == QLatin1String("text-decoration-line")) {
            setFlag(look, BookRun::Underline, value.contains(QLatin1String("underline")));
            setFlag(look, BookRun::Struck, value.contains(QLatin1String("line-through")));
        } else if (name == QLatin1String("vertical-align")) {
            setFlag(look, BookRun::Raised, value == QLatin1String("super"));
            setFlag(look, BookRun::Lowered, value == QLatin1String("sub"));
        } else if (name == QLatin1String("font-family")) {
            setFlag(look, BookRun::Mono, value.contains(QLatin1String("monospace")) || value.contains(QLatin1String("courier")));
        } else if (name == QLatin1String("font-size")) {
            static const QHash<QString, double> named{{QStringLiteral("smaller"), 0.85}, {QStringLiteral("larger"), 1.2}, {QStringLiteral("small"), 0.85},
                                                      {QStringLiteral("x-small"), 0.75}, {QStringLiteral("large"), 1.2}, {QStringLiteral("x-large"), 1.5},
                                                      {QStringLiteral("xx-large"), 1.8}};
            if (named.contains(value)) {
                look.scale *= named.value(value);
            } else if (const auto size = ems(value, true)) {
                look.scale = value.endsWith(QLatin1String("rem")) || value.endsWith(QLatin1String("px")) || value.endsWith(QLatin1String("pt")) ? *size
                                                                                                                                              : look.scale * *size;
            }
        } else if (name == QLatin1String("display")) {
            look.hidden = look.hidden || value == QLatin1String("none");
        } else if (name == QLatin1String("visibility")) {
            look.hidden = look.hidden || value == QLatin1String("hidden");
        } else if (name == QLatin1String("text-align")) {
            look.align = value == QLatin1String("center") ? BookBlock::Centre
                : value == QLatin1String("right") || value == QLatin1String("end") ? BookBlock::Right
                                                                                   : BookBlock::Natural;
        } else if (name == QLatin1String("white-space")) {
            look.pre = value.startsWith(QLatin1String("pre"));
        } else if (name.startsWith(QLatin1String("list-style"))) {
            look.noMarker = value.contains(QLatin1String("none"));
        } else if (!block) {
            continue;
        } else if (name == QLatin1String("text-indent")) {
            if (const auto by = ems(value)) {
                look.first = *by;
                look.plain = false;
            }
        } else if (name == QLatin1String("page-break-before") || name == QLatin1String("break-before")) {
            look.newPage = value == QLatin1String("always") || value == QLatin1String("page") || value == QLatin1String("left") || value == QLatin1String("right");
        } else if (name == QLatin1String("margin")) {
            const QStringList sides = value.simplified().split(QLatin1Char(' '));
            const qsizetype n = sides.size();
            box.top = ems(sides.at(0));
            box.right = ems(sides.at(n > 1 ? 1 : 0));
            box.bottom = ems(sides.at(n > 2 ? 2 : 0));
            box.left = ems(sides.at(n > 3 ? 3 : n > 1 ? 1 : 0));
        } else if (name == QLatin1String("margin-top")) {
            box.top = ems(value);
        } else if (name == QLatin1String("margin-right")) {
            box.right = ems(value);
        } else if (name == QLatin1String("margin-bottom")) {
            box.bottom = ems(value);
        } else if (name == QLatin1String("margin-left")) {
            box.left = ems(value);
        }
    }
}

QString marker(int number, const QString &type)
{
    if (type == QLatin1String("a") || type == QLatin1String("A")) {
        const QChar letter(ushort((type == QLatin1String("a") ? 'a' : 'A') + (number - 1) % 26));
        return QString(letter) + QLatin1Char('.');
    }
    if (type == QLatin1String("i") || type == QLatin1String("I")) {
        static const std::pair<int, const char *> romans[] = {{100, "c"}, {90, "xc"}, {50, "l"}, {40, "xl"}, {10, "x"}, {9, "ix"}, {5, "v"}, {4, "iv"}, {1, "i"}};
        QString out;
        for (const auto &[value, letters] : romans) {
            for (; number >= value; number -= value) {
                out += QLatin1String(letters);
            }
        }
        return (type == QLatin1String("I") ? out.toUpper() : out) + QLatin1Char('.');
    }
    return QString::number(number) + QLatin1Char('.');
}
}

struct BookStyles::Private {
    QList<Rule> rules;
};

BookStyles::BookStyles()
    : d(std::make_unique<Private>())
{
}

BookStyles::~BookStyles() = default;

void BookStyles::add(const QString &sheet)
{
    static const QRegularExpression comments(QStringLiteral("/\\*.*?\\*/"), QRegularExpression::DotMatchesEverythingOption);
    QString css = sheet;
    css.remove(comments);
    qsizetype at = 0;
    while (at < css.size()) {
        const qsizetype open = css.indexOf(QLatin1Char('{'), at);
        if (open < 0) {
            return;
        }
        QString selector = css.mid(at, open - at).trimmed();
        // "@import ...;" stands before the rule it was read with.
        selector = selector.mid(selector.lastIndexOf(QLatin1Char(';')) + 1).trimmed();
        // Past the matching brace, for @media and the like.
        qsizetype close = open + 1;
        for (int depth = 1; close < css.size(); ++close) {
            if (css.at(close) == QLatin1Char('{')) {
                ++depth;
            } else if (css.at(close) == QLatin1Char('}') && --depth == 0) {
                break;
            }
        }
        const QStringView body = QStringView(css).mid(open + 1, std::max<qsizetype>(0, close - open - 1));
        at = close + 1;
        if (selector.startsWith(QLatin1Char('@'))) {
            continue;
        }
        const Declarations declarations = readDeclarations(body);
        if (declarations.isEmpty()) {
            continue;
        }
        for (const QString &one : selector.split(QLatin1Char(','))) {
            Rule rule;
            rule.declarations = declarations;
            bool usable = true;
            QString spaced = one;
            spaced.replace(QLatin1Char('>'), QLatin1Char(' '));
            for (const QString &part : spaced.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
                // First letters, hovering and attributes have no place here.
                if (part.contains(QLatin1Char(':')) || part.contains(QLatin1Char('[')) || part.contains(QLatin1Char('+')) || part.contains(QLatin1Char('~'))) {
                    usable = false;
                    break;
                }
                static const QRegularExpression piece(QStringLiteral("([.#]?)([^.#]+)"));
                Simple simple;
                for (auto it = piece.globalMatch(part); it.hasNext();) {
                    const QRegularExpressionMatch match = it.next();
                    if (match.captured(1) == QLatin1String(".")) {
                        simple.classes << match.captured(2);
                        rule.weight += 100;
                    } else if (match.captured(1) == QLatin1String("#")) {
                        simple.id = match.captured(2);
                        rule.weight += 10000;
                    } else if (match.captured(2) != QLatin1String("*")) {
                        simple.tag = match.captured(2).toLower();
                        rule.weight += 1;
                    }
                }
                rule.parts << simple;
            }
            if (usable && !rule.parts.isEmpty()) {
                d->rules << rule;
            }
        }
    }
}

namespace
{
class Builder
{
public:
    Builder(const QString &html, const QString &file, const BookStyles &styles, QHash<QString, QByteArray> *drawings)
        : m_html(html)
        , m_tokens(html)
        , m_rules(styles.d->rules)
        , m_drawings(drawings)
    {
        m_section.file = file;
        std::stable_sort(m_rules.begin(), m_rules.end(), [](const Rule &a, const Rule &b) {
            return a.weight < b.weight;
        });
    }

    BookSection run()
    {
        QString text;
        Tag tag;
        for (;;) {
            const Tokens::Kind kind = m_tokens.next(text, tag);
            if (kind == Tokens::End) {
                break;
            }
            if (kind == Tokens::Text) {
                addText(text);
            } else if (tag.closing) {
                close(tag.name);
            } else {
                open(tag);
            }
        }
        flush();
        BookHtml::settle(m_section);
        for (const auto &[name, block] : std::as_const(m_anchors)) {
            if (!m_section.anchors.contains(name)) {
                m_section.anchors.insert(name, block < m_section.blocks.size() ? m_section.blocks.at(block).at : std::max(0, m_section.length - 1));
            }
        }
        return std::move(m_section);
    }

private:
    struct Level {
        Element element;
        Look look;
        QString link;
        bool block = false;
        // For lists: the number the next item gets, 0 for bullets.
        int number = 0;
        QString numbering;
    };

    Look current() const
    {
        return m_levels.isEmpty() ? Look() : m_levels.constLast().look;
    }

    void open(const Tag &tag)
    {
        const QString &name = tag.name;
        const QString id = tag.attributes.value(QStringLiteral("id"), name == QLatin1String("a") ? tag.attributes.value(QStringLiteral("name")) : QString());
        if (silentTags().contains(name)) {
            if (!tag.empty) {
                m_tokens.skipElement(name);
            }
            return;
        }
        if (name == QLatin1String("svg")) {
            drawing(tag);
            return;
        }
        if (name == QLatin1String("math")) {
            const QString spoken = tag.attributes.value(QStringLiteral("alttext"));
            if (!spoken.isEmpty() && !tag.empty) {
                addText(spoken);
                m_tokens.skipElement(name);
                return;
            }
        }
        // A list item, row, cell or paragraph left open ends where the next
        // one starts.
        if (name == QLatin1String("li") || name == QLatin1String("tr") || name == QLatin1String("td") || name == QLatin1String("th")
            || name == QLatin1String("dt") || name == QLatin1String("dd") || (blockTags().contains(name) && inside(QStringLiteral("p")))) {
            closeLeftOpen(name);
        }

        const bool block = blockTags().contains(name);
        if (block) {
            flush();
        }
        if (!id.isEmpty()) {
            anchor(id);
        }

        if (name == QLatin1String("br")) {
            if (!m_block.runs.isEmpty()) {
                append(QString(QChar::LineSeparator), current(), {}, {});
                m_space = true;
            }
            return;
        }
        if (name == QLatin1String("pagebreak")) {
            flush();
            m_newPage = true;
            return;
        }
        if (name == QLatin1String("hr")) {
            flush();
            BookBlock rule;
            rule.kind = BookBlock::Rule;
            rule.plain = false;
            rule.align = BookBlock::Centre;
            rule.before = 1;
            rule.after = 1;
            BookRun run;
            run.text = QString(QChar(0x2042));
            rule.runs << run;
            m_section.blocks << rule;
            return;
        }
        if (name == QLatin1String("img") || name == QLatin1String("image")) {
            QString source = tag.attributes.value(QStringLiteral("src"));
            if (source.isEmpty()) {
                source = tag.attributes.value(QStringLiteral("xlink:href"), tag.attributes.value(QStringLiteral("href")));
            }
            picture(source);
            return;
        }
        if (voidTags().contains(name)) {
            return;
        }

        Level level;
        level.element = {name, tag.attributes.value(QStringLiteral("class")).split(QLatin1Char(' '), Qt::SkipEmptyParts), id};
        level.block = block;
        level.link = m_levels.isEmpty() ? QString() : m_levels.constLast().link;
        Look look = current();
        if (block) {
            // These belong to the element they are set on.
            look.before = 0;
            look.after = 0;
            look.newPage = false;
        }
        defaults(name, tag, look, level);
        Box box;
        m_path << level.element;
        for (const Rule &rule : std::as_const(m_rules)) {
            if (rule.matches(m_path)) {
                apply(rule.declarations, look, box, block);
            }
        }
        const QString inlineStyle = tag.attributes.value(QStringLiteral("style"));
        if (!inlineStyle.isEmpty()) {
            apply(readDeclarations(inlineStyle), look, box, block);
        }
        if (block) {
            if (box.top || box.bottom) {
                look.plain = false;
            }
            look.before = std::clamp(box.top.value_or(look.before), 0.0, 6.0);
            look.after = std::clamp(box.bottom.value_or(look.after), 0.0, 6.0);
            // A margin on the page itself is for paper; Reader has its own.
            if (name != QLatin1String("body") && name != QLatin1String("html")) {
                look.left = std::clamp(look.left + box.left.value_or(0), 0.0, 8.0);
                look.right = std::clamp(look.right + box.right.value_or(0), 0.0, 8.0);
            }
            if (look.before > 0) {
                m_gap = std::max(m_gap, look.before);
            }
            if (look.newPage) {
                m_newPage = true;
            }
        }
        look.scale = std::clamp(look.scale, 0.7, 2.2);
        level.look = look;
        m_levels << level;
        if (tag.empty) {
            close(name);
        }
    }

    void defaults(const QString &name, const Tag &tag, Look &look, Level &level)
    {
        if (name == QLatin1String("b") || name == QLatin1String("strong")) {
            look.flags |= BookRun::Bold;
        } else if (name == QLatin1String("i") || name == QLatin1String("em") || name == QLatin1String("cite") || name == QLatin1String("dfn")
                   || name == QLatin1String("var")) {
            look.flags |= BookRun::Italic;
        } else if (name == QLatin1String("u") || name == QLatin1String("ins")) {
            look.flags |= BookRun::Underline;
        } else if (name == QLatin1String("s") || name == QLatin1String("strike") || name == QLatin1String("del")) {
            look.flags |= BookRun::Struck;
        } else if (name == QLatin1String("sup")) {
            look.flags |= BookRun::Raised;
        } else if (name == QLatin1String("sub")) {
            look.flags |= BookRun::Lowered;
        } else if (name == QLatin1String("small")) {
            look.scale *= 0.85;
        } else if (name == QLatin1String("big")) {
            look.scale *= 1.2;
        } else if (name == QLatin1String("code") || name == QLatin1String("tt") || name == QLatin1String("kbd") || name == QLatin1String("samp")) {
            look.flags |= BookRun::Mono;
        } else if (name == QLatin1String("pre")) {
            look.flags |= BookRun::Mono;
            look.pre = true;
            look.before = look.after = 0.8;
        } else if (name == QLatin1String("center")) {
            look.align = BookBlock::Centre;
        } else if (name == QLatin1String("a")) {
            const QString to = tag.attributes.value(QStringLiteral("href"));
            level.link = to.isEmpty() ? QString() : BookHtml::resolve(m_section.file, to);
        } else if (name == QLatin1String("blockquote")) {
            look.left += 1.6;
            look.right += 1.6;
            look.before = look.after = 0.8;
        } else if (name == QLatin1String("ul") || name == QLatin1String("ol")) {
            look.left += 1.6;
            look.first = 0;
            look.before = look.after = 0.5;
            look.noMarker = false;
            look.plain = false;
            if (name == QLatin1String("ol")) {
                level.number = std::max(1, tag.attributes.value(QStringLiteral("start"), QStringLiteral("1")).toInt());
                level.numbering = tag.attributes.value(QStringLiteral("type"));
            }
        } else if (name == QLatin1String("li")) {
            look.first = 0;
            look.after = 0.25;
            for (qsizetype i = m_levels.size() - 1; i >= 0; --i) {
                Level &list = m_levels[i];
                if (list.element.tag == QLatin1String("ol") || list.element.tag == QLatin1String("ul")) {
                    if (!look.noMarker) {
                        m_marker = list.number > 0 ? marker(list.number, list.numbering) : QString(QChar(0x2022));
                    }
                    if (list.number > 0) {
                        ++list.number;
                    }
                    break;
                }
            }
        } else if (name == QLatin1String("dd")) {
            look.left += 1.6;
            look.plain = false;
        } else if (name == QLatin1String("dt")) {
            look.flags |= BookRun::Bold;
            look.plain = false;
        } else if (name == QLatin1String("figure") || name == QLatin1String("figcaption") || name == QLatin1String("caption")) {
            look.align = BookBlock::Centre;
            look.plain = false;
            look.before = look.after = 0.4;
        } else if (name.size() == 2 && name.at(0) == QLatin1Char('h') && name.at(1).isDigit()) {
            static constexpr double sizes[] = {1.55, 1.4, 1.2, 1.05, 1, 1};
            const int level_ = std::clamp(name.at(1).digitValue(), 1, 6);
            look.scale = sizes[level_ - 1];
            look.flags |= level_ > 2 ? BookRun::Bold : 0;
            look.first = 0;
            look.before = level_ < 3 ? 0.6 : 1.2;
            look.after = level_ < 3 ? 1.1 : 0.6;
        } else if (name == QLatin1String("table")) {
            if (m_table < 0) {
                m_table = m_tables++;
                m_row = -1;
                m_tableDepth = 0;
            } else {
                ++m_tableDepth;
            }
            look.first = 0;
            look.plain = false;
        } else if (name == QLatin1String("tr") && m_table >= 0 && m_tableDepth == 0) {
            ++m_row;
            m_column = -1;
        } else if ((name == QLatin1String("td") || name == QLatin1String("th")) && m_table >= 0 && m_tableDepth == 0) {
            m_row = std::max(0, m_row);
            ++m_column;
            if (name == QLatin1String("th")) {
                look.flags |= BookRun::Bold;
            }
        }
        const QString align = tag.attributes.value(QStringLiteral("align")).toLower();
        if (align == QLatin1String("center")) {
            look.align = BookBlock::Centre;
        } else if (align == QLatin1String("right")) {
            look.align = BookBlock::Right;
        }
    }

    bool inside(const QString &name) const
    {
        for (qsizetype i = m_levels.size() - 1; i >= 0; --i) {
            if (m_levels.at(i).element.tag == name) {
                return true;
            }
            if (m_levels.at(i).block && name == QLatin1String("p")) {
                return false;
            }
        }
        return false;
    }

    void closeLeftOpen(const QString &name)
    {
        const auto sameKind = [&](const QString &open) {
            if (open == QLatin1String("p")) {
                return true;
            }
            if (name == QLatin1String("li")) {
                return open == name;
            }
            if (name == QLatin1String("dt") || name == QLatin1String("dd")) {
                return open == QLatin1String("dt") || open == QLatin1String("dd");
            }
            if (name == QLatin1String("td") || name == QLatin1String("th")) {
                return open == QLatin1String("td") || open == QLatin1String("th");
            }
            return name == QLatin1String("tr") && open == name;
        };
        for (qsizetype i = m_levels.size() - 1; i >= 0; --i) {
            const QString open = m_levels.at(i).element.tag;
            if (sameKind(open)) {
                close(open);
                if (open != QLatin1String("p")) {
                    return;
                }
                i = m_levels.size();
                continue;
            }
            if (open == QLatin1String("ul") || open == QLatin1String("ol") || open == QLatin1String("table") || open == QLatin1String("dl")) {
                return;
            }
        }
    }

    void close(const QString &name)
    {
        qsizetype at = m_levels.size() - 1;
        while (at >= 0 && m_levels.at(at).element.tag != name) {
            --at;
        }
        // A closing tag with nothing to close.
        if (at < 0) {
            return;
        }
        while (m_levels.size() > at) {
            const Level level = m_levels.constLast();
            if (level.block) {
                flush();
                m_gap = std::max(m_gap, level.look.after);
                // An empty item keeps its number to itself.
                if (level.element.tag == QLatin1String("li")) {
                    m_marker.clear();
                }
                if (level.element.tag == QLatin1String("table")) {
                    if (m_tableDepth > 0) {
                        --m_tableDepth;
                    } else {
                        m_table = -1;
                    }
                }
            }
            m_levels.removeLast();
            m_path.removeLast();
        }
    }

    void anchor(const QString &id)
    {
        if (m_block.runs.isEmpty()) {
            m_anchors.append({id, m_section.blocks.size()});
        } else {
            m_marks.append({id, m_written});
        }
    }

    void addText(const QString &text)
    {
        const Look look = current();
        if (look.hidden) {
            return;
        }
        if (look.pre) {
            QString kept = text;
            kept.remove(QLatin1Char('\r'));
            kept.replace(QLatin1Char('\n'), QChar::LineSeparator);
            kept.replace(QLatin1Char('\t'), QStringLiteral("    "));
            if (m_block.runs.isEmpty() && kept.startsWith(QChar::LineSeparator)) {
                kept.remove(0, 1);
            }
            append(kept, look, link(), {});
            m_space = false;
            return;
        }
        QString out;
        out.reserve(text.size());
        for (const QChar c : text) {
            // Every space but a no-break one runs together with its
            // neighbours.
            if (c == QLatin1Char(' ') || c == QLatin1Char('\n') || c == QLatin1Char('\t') || c == QLatin1Char('\r') || c == QLatin1Char('\f')) {
                if (!m_space && !(m_block.runs.isEmpty() && out.isEmpty())) {
                    out += QLatin1Char(' ');
                    m_space = true;
                }
            } else {
                out += c;
                m_space = false;
            }
        }
        append(out, look, link(), {});
    }

    QString link() const
    {
        return m_levels.isEmpty() ? QString() : m_levels.constLast().link;
    }

    void append(const QString &text, const Look &look, const QString &link, const QString &image)
    {
        if (text.isEmpty()) {
            return;
        }
        BookRun run;
        run.text = text;
        run.flags = look.flags;
        run.scale = look.scale;
        run.link = link;
        run.image = image;
        if (m_block.runs.isEmpty()) {
            begin(look);
        }
        m_written += int(text.size());
        if (!m_block.runs.isEmpty() && image.isEmpty()) {
            BookRun &last = m_block.runs.last();
            if (last.image.isEmpty() && last.flags == run.flags && last.scale == run.scale && last.link == run.link) {
                last.text += text;
                return;
            }
        }
        m_block.runs << run;
    }

    // The paragraph takes its shape from the block it is written in.
    void begin(const Look &look)
    {
        m_written = 0;
        Look shape = look;
        QString tag;
        for (qsizetype i = m_levels.size() - 1; i >= 0; --i) {
            if (m_levels.at(i).block) {
                shape = m_levels.at(i).look;
                tag = m_levels.at(i).element.tag;
                break;
            }
        }
        for (qsizetype i = m_levels.size() - 1; i >= 0; --i) {
            const QString &t = m_levels.at(i).element.tag;
            if (t.size() == 2 && t.at(0) == QLatin1Char('h') && t.at(1).isDigit()) {
                m_block.kind = BookBlock::Heading;
                m_block.level = std::clamp(t.at(1).digitValue(), 1, 6);
                break;
            }
        }
        if (shape.pre) {
            m_block.kind = BookBlock::Code;
        }
        m_block.align = shape.align;
        m_block.left = shape.left;
        m_block.right = shape.right;
        m_block.first = shape.first;
        m_block.plain = shape.plain;
        m_block.table = m_table;
        m_block.row = std::max(0, m_row);
        m_block.column = std::max(0, m_column);
        m_block.head = inside(QStringLiteral("th")) || inside(QStringLiteral("thead"));
        m_block.marker = m_marker;
        m_marker.clear();
    }

    void flush()
    {
        // A space at the end of a line is only the gap between two tags.
        while (!m_block.runs.isEmpty() && m_block.kind != BookBlock::Code) {
            QString &text = m_block.runs.last().text;
            while (!text.isEmpty() && (text.back() == QLatin1Char(' ') || text.back() == QChar::LineSeparator)) {
                text.chop(1);
            }
            if (!text.isEmpty()) {
                break;
            }
            m_block.runs.removeLast();
        }
        m_space = false;
        if (m_block.runs.isEmpty()) {
            for (const auto &[id, at] : std::as_const(m_marks)) {
                m_anchors.append({id, m_section.blocks.size()});
            }
            m_marks.clear();
            m_block = {};
            return;
        }
        if (m_block.runs.size() == 1 && !m_block.runs.constFirst().image.isEmpty()) {
            m_block.kind = BookBlock::Picture;
            m_block.first = 0;
        }
        if (!m_block.plain || m_block.kind != BookBlock::Paragraph) {
            m_block.before = m_gap;
        } else {
            m_block.before = m_gap > 0.5 ? m_gap : 0;
        }
        m_gap = 0;
        m_block.newPage = m_newPage && !m_section.blocks.isEmpty();
        m_newPage = false;
        const int index = int(m_section.blocks.size());
        m_section.blocks << m_block;
        for (const auto &[id, at] : std::as_const(m_marks)) {
            m_late.append({id, index, at});
        }
        m_marks.clear();
        m_block = {};
    }

    void picture(const QString &source)
    {
        if (source.isEmpty() || current().hidden) {
            return;
        }
        QString name;
        if (source.startsWith(QLatin1String("data:"), Qt::CaseInsensitive)) {
            const qsizetype comma = source.indexOf(QLatin1Char(','));
            if (comma < 0 || !source.left(comma).contains(QLatin1String("base64"), Qt::CaseInsensitive) || !m_drawings) {
                return;
            }
            name = drawingName();
            m_drawings->insert(name, QByteArray::fromBase64(source.mid(comma + 1).toLatin1()));
        } else {
            name = BookHtml::resolve(m_section.file, source);
            // Nothing is fetched for a book: a picture on the internet
            // is left out.
            if (name.contains(QLatin1String("://"))) {
                return;
            }
        }
        append(QString(QChar::ObjectReplacementCharacter), current(), link(), name);
        m_space = false;
    }

    void drawing(const Tag &tag)
    {
        const qsizetype from = m_tokens.start();
        if (tag.empty) {
            return;
        }
        m_tokens.skipElement(QStringLiteral("svg"));
        const QString drawn = m_html.mid(from, m_tokens.at() - from);
        static const QRegularExpression wrapped(QStringLiteral("<(?:\\w+:)?image[^>]*?href\\s*=\\s*[\"']([^\"']+)"), QRegularExpression::CaseInsensitiveOption);
        const QRegularExpressionMatch match = wrapped.match(drawn);
        if (match.hasMatch()) {
            picture(unescape(match.captured(1)));
        } else if (m_drawings) {
            const QString name = drawingName();
            m_drawings->insert(name, drawn.toUtf8());
            append(QString(QChar::ObjectReplacementCharacter), current(), link(), name);
        }
    }

    QString drawingName() const
    {
        return QStringLiteral("drawing:%1").arg(m_drawings->size());
    }

    const QString &m_html;
    Tokens m_tokens;
    QList<Rule> m_rules;
    QHash<QString, QByteArray> *m_drawings;
    BookSection m_section;
    QList<Level> m_levels;
    QList<Element> m_path;
    BookBlock m_block;
    int m_written = 0;
    bool m_space = false;
    bool m_newPage = false;
    double m_gap = 0;
    QString m_marker;
    int m_tables = 0;
    int m_table = -1;
    int m_tableDepth = 0;
    int m_row = -1;
    int m_column = -1;
    // Named places before a paragraph, and inside one.
    QList<std::pair<QString, qsizetype>> m_anchors;
    QList<std::pair<QString, int>> m_marks;
    struct Late {
        QString id;
        int block;
        int at;
    };

public:
    QList<Late> m_late;
};
}

QString BookSection::text() const
{
    QString out;
    out.reserve(length);
    for (const BookBlock &block : blocks) {
        out += block.text;
        out += QLatin1Char('\n');
    }
    return out;
}

void BookHtml::settle(BookSection &section)
{
    int at = 0;
    for (BookBlock &block : section.blocks) {
        block.at = at;
        block.text.clear();
        for (const BookRun &run : std::as_const(block.runs)) {
            block.text += run.text;
        }
        at += int(block.text.size()) + 1;
    }
    section.length = at;
}

BookSection BookHtml::read(const QString &html, const QString &file, const BookStyles &styles, QHash<QString, QByteArray> *drawings)
{
    Builder builder(html, file, styles, drawings);
    BookSection section = builder.run();
    for (const auto &late : std::as_const(builder.m_late)) {
        const BookBlock &block = section.blocks.at(late.block);
        section.anchors.insert(late.id, block.at + std::min(late.at, int(block.text.size())));
    }
    return section;
}

QStringList BookHtml::sheets(const QString &html, const QString &file, QString *inPage)
{
    QStringList out;
    // Only the top of the page can name them.
    qsizetype end = html.indexOf(QStringLiteral("<body"), 0, Qt::CaseInsensitive);
    const QString head = html.left(end < 0 ? std::min<qsizetype>(html.size(), 20000) : end);
    Tokens tokens(head);
    QString text;
    Tag tag;
    for (Tokens::Kind kind = tokens.next(text, tag); kind != Tokens::End; kind = tokens.next(text, tag)) {
        if (kind != Tokens::Element || tag.closing) {
            continue;
        }
        if (tag.name == QLatin1String("link") && tag.attributes.value(QStringLiteral("rel")).contains(QLatin1String("stylesheet"), Qt::CaseInsensitive)) {
            out << resolve(file, tag.attributes.value(QStringLiteral("href")));
        } else if (tag.name == QLatin1String("style") && !tag.empty) {
            const qsizetype from = tokens.at();
            tokens.skipElement(tag.name);
            if (inPage) {
                *inPage += head.mid(from, tokens.at() - from).section(QStringLiteral("</"), 0, 0);
            }
        }
    }
    return out;
}

QString BookHtml::resolve(const QString &file, const QString &link)
{
    const QUrl to(link);
    if (!to.scheme().isEmpty() && to.scheme().size() > 1) {
        return link;
    }
    if (link.startsWith(QLatin1Char('#'))) {
        return file + QUrl::fromPercentEncoding(link.toUtf8());
    }
    const qsizetype hash = link.indexOf(QLatin1Char('#'));
    const QString path = QUrl::fromPercentEncoding((hash < 0 ? link : link.left(hash)).toUtf8());
    const QString part = hash < 0 ? QString() : QUrl::fromPercentEncoding(link.mid(hash).toUtf8());
    QStringList steps;
    if (!path.startsWith(QLatin1Char('/'))) {
        steps = file.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (!steps.isEmpty()) {
            steps.removeLast();
        }
    }
    for (const QString &step : path.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (step == QLatin1String("..")) {
            if (!steps.isEmpty()) {
                steps.removeLast();
            }
        } else if (step != QLatin1String(".")) {
            steps << step;
        }
    }
    return steps.join(QLatin1Char('/')) + part;
}

QString BookHtml::plain(const QString &html)
{
    QString out;
    Tokens tokens(html);
    QString text;
    Tag tag;
    for (Tokens::Kind kind = tokens.next(text, tag); kind != Tokens::End; kind = tokens.next(text, tag)) {
        if (kind == Tokens::Text) {
            out += text;
        }
    }
    return out.simplified();
}

QString BookHtml::decode(const QByteArray &bytes)
{
    if (const auto marked = QStringConverter::encodingForData(bytes, u'<')) {
        QStringDecoder decoder(*marked);
        return decoder(bytes);
    }
    static const QRegularExpression said(QStringLiteral("(?:encoding|charset)\\s*=\\s*[\"']?([A-Za-z0-9_-]+)"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = said.match(QString::fromLatin1(bytes.left(1024)));
    if (match.hasMatch() && match.captured(1).compare(QLatin1String("utf-8"), Qt::CaseInsensitive) != 0) {
        QStringDecoder decoder(match.captured(1).toLatin1().constData());
        if (decoder.isValid()) {
            return decoder(bytes);
        }
    }
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString text = utf8(bytes);
    // A page that says nothing and isn't UTF-8 is an old Windows one.
    if (!utf8.hasError()) {
        return text;
    }
    QStringDecoder windows("windows-1252");
    return windows.isValid() ? QString(windows(bytes)) : QString::fromLatin1(bytes);
}
