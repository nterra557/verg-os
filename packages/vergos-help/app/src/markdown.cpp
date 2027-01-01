#include "markdown.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace Markdown
{
namespace
{

QString unquoted(QString value)
{
    value = value.trimmed();
    if (value.size() >= 2 && value.startsWith(u'"') && value.endsWith(u'"')) {
        value = value.mid(1, value.size() - 2);
        value.replace(QLatin1String("\\\""), QLatin1String("\""));
        value.replace(QLatin1String("\\\\"), QLatin1String("\\"));
    } else if (value.size() >= 2 && value.startsWith(u'\'') && value.endsWith(u'\'')) {
        value = value.mid(1, value.size() - 2);
        value.replace(QLatin1String("''"), QLatin1String("'"));
    }
    return value;
}

QString attribute(const QString &tag, const QString &name)
{
    const QRegularExpression re(QStringLiteral("\\b%1=(?:\"([^\"]*)\"|'([^']*)')").arg(name));
    const auto m = re.match(tag);
    return m.captured(1) + m.captured(2);
}

// github-slugger's rule, which Starlight uses: letters, marks, digits, "_"
// and "-" stay, spaces turn into "-", and a repeat gets a number.
QString slug(const QString &heading, QHash<QString, int> &used)
{
    QString base;
    const QString lower = heading.trimmed().toLower();
    for (const QChar c : lower) {
        if (c.isLetterOrNumber() || c.isMark() || c.isSurrogate() || c == u'_' || c == u'-') {
            base += c;
        } else if (c == u' ') {
            base += u'-';
        }
    }
    QString name = base;
    while (used.contains(name)) {
        name = base + u'-' + QString::number(++used[base]);
    }
    used.insert(name, 0);
    return name;
}

qsizetype indentOf(const QString &line)
{
    qsizetype n = 0;
    while (n < line.size() && line.at(n).isSpace()) {
        ++n;
    }
    return n;
}

QString dedented(const QString &line, qsizetype by)
{
    return line.mid(qMin(by, indentOf(line)));
}

const QRegularExpression &headingLine()
{
    static const QRegularExpression re(QStringLiteral("^(#{1,6})\\s+(.*?)\\s*#*\\s*$"));
    return re;
}
const QRegularExpression &itemLine()
{
    static const QRegularExpression re(QStringLiteral("^(\\s*)([-*+]|(\\d{1,9})[.)])(\\s+)(.*)$"));
    return re;
}
const QRegularExpression &tagLine()
{
    static const QRegularExpression re(QStringLiteral("^\\s*<(/?)([A-Z][A-Za-z]*)\\b(.*)$"));
    return re;
}

bool isRule(const QString &line)
{
    static const QRegularExpression re(QStringLiteral("^\\s*(?:-\\s*){3,}$|^\\s*(?:\\*\\s*){3,}$|^\\s*(?:_\\s*){3,}$"));
    return re.match(line).hasMatch();
}

bool startsBlock(const QString &line)
{
    const QString t = line.trimmed();
    return t.startsWith(QLatin1String("```")) || t.startsWith(QLatin1String("~~~")) || t.startsWith(QLatin1String(":::")) || t.startsWith(u'|')
        || t.startsWith(u'>') || headingLine().match(t).hasMatch() || itemLine().match(line).hasMatch() || tagLine().match(line).hasMatch()
        || isRule(line);
}

QStringList cells(const QString &line)
{
    QString row = line.trimmed();
    if (row.startsWith(u'|')) {
        row.remove(0, 1);
    }
    QStringList out;
    QString cell;
    bool code = false;
    for (qsizetype i = 0; i < row.size(); ++i) {
        const QChar c = row.at(i);
        if (c == u'\\' && i + 1 < row.size() && row.at(i + 1) == u'|') {
            cell += u'|';
            ++i;
        } else if (c == u'|' && !code) {
            out << cell.trimmed();
            cell.clear();
        } else {
            code = c == u'`' ? !code : code;
            cell += c;
        }
    }
    if (!cell.trimmed().isEmpty()) {
        out << cell.trimmed();
    }
    return out;
}

class Reader
{
public:
    Blocks read(const QStringList &lines, int level);

private:
    void list(const QStringList &lines, qsizetype &i, int level, Blocks &out);

    QHash<QString, int> m_used;
    int m_lists = 0;
};

Blocks Reader::read(const QStringList &lines, int level)
{
    Blocks out;
    QStringList paragraph;
    const auto flush = [&] {
        if (!paragraph.isEmpty()) {
            Block b;
            b.level = level;
            b.runs = inlineRuns(paragraph.join(u' '));
            if (!b.runs.isEmpty()) {
                out << b;
            }
            paragraph.clear();
        }
    };
    const auto aside = [&](const QString &kind, const QString &title, const QStringList &inner) {
        Block b;
        b.kind = Block::Aside;
        b.level = level;
        b.aside = kind;
        b.runs = inlineRuns(title);
        b.children = read(inner, 0);
        out << b;
    };

    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString &line = lines.at(i);
        const QString t = line.trimmed();
        if (t.isEmpty()) {
            flush();
            continue;
        }
        if (t.startsWith(QLatin1String("```")) || t.startsWith(QLatin1String("~~~"))) {
            flush();
            const QString fence = t.left(3);
            const qsizetype indent = indentOf(line);
            QStringList code;
            for (++i; i < lines.size() && !lines.at(i).trimmed().startsWith(fence); ++i) {
                code << dedented(lines.at(i), indent);
            }
            Block b;
            b.kind = Block::Code;
            b.level = level;
            b.code = code.join(u'\n');
            out << b;
            continue;
        }
        if (t.startsWith(QLatin1String(":::"))) {
            flush();
            static const QRegularExpression open(QStringLiteral("^:::+\\s*(\\w+)\\s*(?:\\[(.*)\\])?"));
            const auto m = open.match(t);
            if (m.hasMatch()) {
                QStringList inner;
                int depth = 1;
                for (++i; i < lines.size(); ++i) {
                    const QString l = lines.at(i).trimmed();
                    if (l.startsWith(QLatin1String(":::"))) {
                        depth += open.match(l).hasMatch() ? 1 : -1;
                        if (depth == 0) {
                            break;
                        }
                    }
                    inner << lines.at(i);
                }
                aside(m.captured(1).toLower(), m.captured(2), inner);
            }
            continue;
        }
        if (const auto m = headingLine().match(t); m.hasMatch()) {
            flush();
            Block b;
            b.kind = Block::Heading;
            b.level = int(m.capturedLength(1));
            b.runs = inlineRuns(m.captured(2));
            b.anchor = slug(plain(b.runs), m_used);
            out << b;
            continue;
        }
        if (t.startsWith(u'|')) {
            flush();
            Block b;
            b.kind = Block::Table;
            b.level = level;
            static const QRegularExpression divider(QStringLiteral("^\\|?\\s*:?-+:?\\s*(\\|\\s*:?-+:?\\s*)*\\|?$"));
            for (; i < lines.size() && lines.at(i).trimmed().startsWith(u'|'); ++i) {
                if (divider.match(lines.at(i).trimmed()).hasMatch()) {
                    continue;
                }
                QList<Runs> row;
                for (const QString &cell : cells(lines.at(i))) {
                    row << inlineRuns(cell);
                }
                b.rows << row;
            }
            --i;
            out << b;
            continue;
        }
        if (t.startsWith(u'>')) {
            flush();
            QStringList inner;
            for (; i < lines.size() && lines.at(i).trimmed().startsWith(u'>'); ++i) {
                inner << dedented(lines.at(i).trimmed().mid(1), 1);
            }
            --i;
            aside(QStringLiteral("note"), {}, inner);
            continue;
        }
        if (isRule(line)) {
            flush();
            continue;
        }
        if (itemLine().match(line).hasMatch()) {
            // A number in the middle of a paragraph ("... since\n2014. It")
            // starts no list, by CommonMark's rule: only 1 can.
            const auto m = itemLine().match(line);
            if (paragraph.isEmpty() || m.captured(3).isEmpty() || m.captured(3) == QLatin1String("1")) {
                flush();
                list(lines, i, level, out);
                --i;
                continue;
            }
        }
        if (t.startsWith(QLatin1String("import ")) && t.contains(QLatin1String(" from "))) {
            continue;
        }
        if (const auto m = tagLine().match(line); m.hasMatch()) {
            flush();
            // A tag's attributes may go on over several lines.
            QString tag = t;
            while (!tag.contains(u'>') && i + 1 < lines.size()) {
                tag += u' ' + lines.at(++i).trimmed();
            }
            const QString name = m.captured(2);
            if (!m.captured(1).isEmpty()) {
                continue;
            }
            if (name == QLatin1String("Aside") || name == QLatin1String("Card")) {
                QStringList inner;
                const QString end = QLatin1String("</") + name + u'>';
                const QString rest = tag.section(u'>', 1).trimmed();
                if (!rest.isEmpty()) {
                    inner << QString(rest).remove(end);
                }
                if (!rest.contains(end)) {
                    for (++i; i < lines.size() && !lines.at(i).contains(end); ++i) {
                        inner << lines.at(i).trimmed();
                    }
                }
                const QString kind = attribute(tag, QStringLiteral("type"));
                aside(kind.isEmpty() ? QStringLiteral("note") : kind, attribute(tag, QStringLiteral("title")), inner);
            } else if (name == QLatin1String("LinkCard") || name == QLatin1String("LinkButton")) {
                Block b;
                b.level = level;
                Run link;
                link.text = attribute(tag, QStringLiteral("title"));
                if (link.text.isEmpty()) {
                    link.text = plain(inlineRuns(tag.section(u'>', 1)));
                }
                link.href = attribute(tag, QStringLiteral("href"));
                link.bold = true;
                b.runs << link;
                const QString description = attribute(tag, QStringLiteral("description"));
                if (!description.isEmpty()) {
                    b.runs << Run{QStringLiteral("  ")};
                    b.runs << inlineRuns(description);
                }
                out << b;
            } else if (name == QLatin1String("TabItem")) {
                Block b;
                b.level = level;
                Run label;
                label.text = attribute(tag, QStringLiteral("label"));
                label.bold = true;
                b.runs << label;
                out << b;
            }
            // CardGrid, Steps, Tabs and the like only wrap what is in them.
            continue;
        }
        paragraph << t;
    }
    flush();
    return out;
}

void Reader::list(const QStringList &lines, qsizetype &i, int level, Blocks &out)
{
    const auto head = itemLine().match(lines.at(i));
    const qsizetype indent = head.capturedLength(1);
    const bool numbered = !head.captured(3).isEmpty();
    const int id = ++m_lists;
    int number = numbered ? head.captured(3).toInt() : 0;

    while (i < lines.size()) {
        const auto m = itemLine().match(lines.at(i));
        if (!m.hasMatch() || m.capturedLength(1) != indent || m.captured(3).isEmpty() == numbered || isRule(lines.at(i))) {
            return;
        }
        // What belongs to the item is indented under its first word. The
        // translations are a space or two out in places, so anything past
        // the marker counts.
        const qsizetype content = indent + m.capturedLength(2) + m.capturedLength(4);
        QStringList inner{m.captured(5)};
        bool blank = false;
        for (++i; i < lines.size(); ++i) {
            const QString &line = lines.at(i);
            if (line.trimmed().isEmpty()) {
                blank = true;
                inner << QString();
                continue;
            }
            if (indentOf(line) > indent) {
                inner << dedented(line, content);
            } else if (!blank && !startsBlock(line)) {
                inner << line;
            } else {
                break;
            }
            blank = false;
        }
        Blocks children = read(inner, level + 1);
        Block item;
        if (!children.isEmpty() && children.first().kind == Block::Paragraph) {
            item = children.takeFirst();
        }
        item.kind = Block::Item;
        item.level = level + 1;
        item.list = id;
        item.number = number;
        out << item << children;
        if (numbered) {
            ++number;
        }
    }
}

// Where the closing mark is, past anything it can't be inside: a code span,
// a link's address, an escaped character.
qsizetype closing(const QString &s, qsizetype from, const QString &mark)
{
    for (qsizetype i = from; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (c == u'\\') {
            ++i;
        } else if (c == u'`') {
            const qsizetype end = s.indexOf(u'`', i + 1);
            i = end < 0 ? i : end;
        } else if (c == u']' && i + 1 < s.size() && s.at(i + 1) == u'(') {
            const qsizetype end = s.indexOf(u')', i + 1);
            i = end < 0 ? i : end;
        } else if (s.mid(i, mark.size()) == mark && i > from) {
            // A single star isn't the first of a pair.
            if (mark.size() == 1 && i + 1 < s.size() && s.at(i + 1) == mark.at(0)) {
                ++i;
                continue;
            }
            return i;
        }
    }
    return -1;
}

struct Entity {
    QLatin1String name;
    char16_t character;
};
constexpr Entity entities[] = {
    {QLatin1String("&amp;"), u'&'},   {QLatin1String("&lt;"), u'<'},     {QLatin1String("&gt;"), u'>'},
    {QLatin1String("&quot;"), u'"'},  {QLatin1String("&apos;"), u'\''},  {QLatin1String("&#39;"), u'\''},
    {QLatin1String("&nbsp;"), u'\u00a0'}, {QLatin1String("&times;"), u'\u00d7'}, {QLatin1String("&hellip;"), u'\u2026'},
};

void add(Runs &runs, const Run &style, const QString &text)
{
    if (text.isEmpty()) {
        return;
    }
    Run run = style;
    run.text = text;
    if (!runs.isEmpty() && !run.key) {
        Run last = runs.last();
        last.text = run.text;
        if (last == run) {
            runs.last().text += text;
            return;
        }
    }
    runs << run;
}

void inlines(const QString &s, const Run &style, Runs &runs)
{
    QString text;
    const auto flush = [&] {
        add(runs, style, text);
        text.clear();
    };
    static const QRegularExpression tag(QStringLiteral("\\G<(/?)([a-zA-Z][a-zA-Z0-9]*)((?:\\s[^<>]*)?)/?>"));

    for (qsizetype i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (c == u'\\' && i + 1 < s.size() && s.at(i + 1).isPunct()) {
            text += s.at(++i);
            continue;
        }
        if (c == u'`') {
            qsizetype ticks = 1;
            while (i + ticks < s.size() && s.at(i + ticks) == u'`') {
                ++ticks;
            }
            const qsizetype end = s.indexOf(QString(ticks, u'`'), i + ticks);
            if (end > 0) {
                flush();
                Run code = style;
                code.code = true;
                add(runs, code, s.mid(i + ticks, end - i - ticks));
                i = end + ticks - 1;
                continue;
            }
        }
        if (c == u'!' && i + 1 < s.size() && s.at(i + 1) == u'[') {
            const qsizetype mid = s.indexOf(QLatin1String("]("), i);
            const qsizetype end = mid < 0 ? -1 : s.indexOf(u')', mid);
            if (end > 0) {
                text += s.mid(i + 2, mid - i - 2);
                i = end;
                continue;
            }
        }
        if (c == u'[') {
            // The matching bracket, then the address.
            qsizetype mid = i;
            int depth = 0;
            for (; mid < s.size(); ++mid) {
                if (s.at(mid) == u'\\') {
                    ++mid;
                } else if (s.at(mid) == u'[') {
                    ++depth;
                } else if (s.at(mid) == u']' && --depth == 0) {
                    break;
                }
            }
            if (mid + 1 < s.size() && s.at(mid + 1) == u'(') {
                const qsizetype end = s.indexOf(u')', mid);
                if (end > 0) {
                    flush();
                    Run link = style;
                    link.href = s.mid(mid + 2, end - mid - 2).section(u' ', 0, 0);
                    inlines(s.mid(i + 1, mid - i - 1), link, runs);
                    i = end;
                    continue;
                }
            }
        }
        if (c == u'<') {
            static const QRegularExpression address(QStringLiteral("\\G<(https?://[^\\s<>]+)>"));
            if (const auto m = address.match(s, i); m.hasMatch()) {
                flush();
                Run link = style;
                link.href = m.captured(1);
                add(runs, link, m.captured(1));
                i += m.capturedLength() - 1;
                continue;
            }
            const auto m = tag.match(s, i);
            if (m.hasMatch()) {
                const QString name = m.captured(2).toLower();
                const qsizetype after = i + m.capturedLength();
                if (name == QLatin1String("br")) {
                    text += QChar::LineSeparator;
                    i = after - 1;
                    continue;
                }
                if (m.captured(1).isEmpty()) {
                    // The element's end, counting any of the same name in it.
                    const QRegularExpression same(QStringLiteral("<(/?)%1\\b[^<>]*>").arg(name), QRegularExpression::CaseInsensitiveOption);
                    qsizetype at = after;
                    qsizetype end = -1;
                    int depth = 1;
                    while (depth > 0) {
                        const auto next = same.match(s, at);
                        if (!next.hasMatch()) {
                            break;
                        }
                        depth += next.captured(1).isEmpty() ? 1 : -1;
                        end = next.capturedStart();
                        at = next.capturedEnd();
                    }
                    if (depth == 0) {
                        flush();
                        Run inside = style;
                        if (name == QLatin1String("kbd")) {
                            inside.key = true;
                            Runs key;
                            inlines(s.mid(after, end - after), style, key);
                            add(runs, inside, plain(key));
                        } else if (!m.captured(3).contains(QLatin1String("aria-hidden=\"true\""))) {
                            inside.bold = inside.bold || name == QLatin1String("b") || name == QLatin1String("strong");
                            inside.italic = inside.italic || name == QLatin1String("i") || name == QLatin1String("em");
                            inside.code = inside.code || name == QLatin1String("code");
                            if (name == QLatin1String("a")) {
                                inside.href = attribute(m.captured(3), QStringLiteral("href"));
                            }
                            inlines(s.mid(after, end - after).trimmed(), inside, runs);
                        }
                        i = at - 1;
                        continue;
                    }
                }
                i = after - 1;
                continue;
            }
        }
        if (c == u'&') {
            bool found = false;
            for (const Entity &e : entities) {
                if (s.mid(i, e.name.size()) == e.name) {
                    text += QChar(e.character);
                    i += e.name.size() - 1;
                    found = true;
                    break;
                }
            }
            if (found) {
                continue;
            }
        }
        if (c == u'*' || c == u'_' || c == u'~') {
            const bool pair = i + 1 < s.size() && s.at(i + 1) == c;
            const QString mark(pair ? 2 : 1, c);
            const qsizetype start = i + mark.size();
            // "_" inside a word (vergos_app) and a star with a space after
            // it are only themselves.
            const bool word = c == u'_' && i > 0 && s.at(i - 1).isLetterOrNumber();
            if (!word && !(c == u'~' && !pair) && start < s.size() && !s.at(start).isSpace()) {
                const qsizetype end = closing(s, start, mark);
                if (end > 0 && !s.at(end - 1).isSpace()) {
                    flush();
                    Run inside = style;
                    inside.struck = inside.struck || c == u'~';
                    inside.bold = inside.bold || (pair && c != u'~');
                    inside.italic = inside.italic || !pair;
                    inlines(s.mid(start, end - start), inside, runs);
                    i = end + mark.size() - 1;
                    continue;
                }
            }
        }
        text += c;
    }
    flush();
}

void collect(const Blocks &blocks, QList<Section> &out)
{
    for (const Block &b : blocks) {
        if (b.kind == Block::Heading) {
            out << Section{b.level, plain(b.runs), b.anchor};
        }
    }
}

}

Front front(const QString &file, QString *body)
{
    Front out;
    QString text = file;
    text.remove(u'\r');
    if (!text.startsWith(QLatin1String("---\n"))) {
        if (body) {
            *body = text;
        }
        return out;
    }
    const qsizetype end = text.indexOf(QLatin1String("\n---"), 3);
    const QStringList lines = text.mid(4, qMax<qsizetype>(0, end - 4)).split(u'\n');
    bool sidebar = false;
    for (const QString &line : lines) {
        const QString key = line.section(u':', 0, 0).trimmed();
        const QString value = line.section(u':', 1);
        const bool nested = line.startsWith(u' ');
        if (!nested) {
            sidebar = key == QLatin1String("sidebar");
        }
        if (!nested && key == QLatin1String("title")) {
            out.title = unquoted(value);
        } else if (!nested && key == QLatin1String("description")) {
            out.description = unquoted(value);
        } else if (nested && sidebar && key == QLatin1String("order")) {
            out.order = value.trimmed().toDouble(&out.ordered);
        }
    }
    if (body) {
        const qsizetype start = text.indexOf(u'\n', end + 1);
        *body = start < 0 ? QString() : text.mid(start + 1);
    }
    return out;
}

Blocks parse(const QString &body)
{
    Reader reader;
    return reader.read(body.split(u'\n'), 0);
}

Runs inlineRuns(const QString &text)
{
    Runs runs;
    inlines(text.trimmed(), {}, runs);
    return runs;
}

QString plain(const Runs &runs)
{
    QString out;
    for (const Run &r : runs) {
        out += r.text;
    }
    return out;
}

QString plain(const Blocks &blocks)
{
    QStringList out;
    for (const Block &b : blocks) {
        if (!b.runs.isEmpty()) {
            out << plain(b.runs);
        }
        if (!b.code.isEmpty()) {
            out << b.code;
        }
        for (const auto &row : b.rows) {
            QStringList line;
            for (const Runs &cell : row) {
                line << plain(cell);
            }
            out << line.join(u' ');
        }
        if (!b.children.isEmpty()) {
            out << plain(b.children);
        }
    }
    return out.join(u'\n');
}

QList<Section> sections(const Blocks &blocks)
{
    QList<Section> out;
    collect(blocks, out);
    return out;
}

}
