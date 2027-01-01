#include "guidetext.h"

#include <QAbstractTextDocumentLayout>
#include <QClipboard>
#include <QCoreApplication>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextList>

#include <cmath>

namespace
{
enum Property {
    ChipKind = QTextFormat::UserProperty + 1, // "key" or "code"
    RunNumber, // keeps two key caps side by side from being one
    PanelKind, // "note", "tip", "caution", "danger" or "code"
    PanelText,
    HeadingAnchor,
    HeadingLevel,
    ButtonSection,
    Padding, // a space only there to widen a key cap
};

constexpr QChar gap(0x00a0);
constexpr QChar mark(0x200b);

QVariantMap place(const QRectF &r)
{
    return {{QStringLiteral("x"), r.x()}, {QStringLiteral("y"), r.y()}, {QStringLiteral("width"), r.width()}, {QStringLiteral("height"), r.height()}};
}

QString asideTitle(const QString &kind)
{
    if (kind == QLatin1String("tip")) {
        return QCoreApplication::translate("GuideText", "Tip");
    }
    if (kind == QLatin1String("caution")) {
        return QCoreApplication::translate("GuideText", "Caution");
    }
    if (kind == QLatin1String("danger")) {
        return QCoreApplication::translate("GuideText", "Danger");
    }
    return QCoreApplication::translate("GuideText", "Note");
}
}

GuideText::GuideText(QObject *parent)
    : QObject(parent)
{
    // Several properties change together when the theme or the article does.
    m_rebuild.setSingleShot(true);
    m_rebuild.setInterval(0);
    connect(&m_rebuild, &QTimer::timeout, this, &GuideText::build);
    connect(this, &GuideText::changed, this, [this] {
        if (m_complete) {
            m_rebuild.start();
        }
    });
    m_rearrange.setSingleShot(true);
    m_rearrange.setInterval(0);
    connect(&m_rearrange, &QTimer::timeout, this, &GuideText::arrange);
    connect(this, &GuideText::widthChanged, this, [this] {
        if (m_complete && !m_rebuild.isActive()) {
            fit();
            m_rearrange.start();
        }
    });
}

void GuideText::setContent(const QVariant &content)
{
    m_content = content.value<Markdown::Blocks>();
    if (m_complete) {
        // Without waiting, so the page can go to a heading in it at once.
        build();
    }
}

void GuideText::componentComplete()
{
    m_complete = true;
    build();
    if (parent()) {
        parent()->installEventFilter(this);
    }
}

// A read-only TextEdit keeps every shortcut for itself, so the window's own,
// such as Ctrl+F, would never arrive. The ones it has a use for still do, as
// no shortcut of the window takes them.
bool GuideText::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ShortcutOverride) {
        event->ignore();
        return true;
    }
    return QObject::eventFilter(watched, event);
}

QTextCharFormat GuideText::plainFormat() const
{
    QTextCharFormat f;
    f.setForeground(m_ink);
    return f;
}

QTextBlockFormat GuideText::paragraph(qreal top, qreal bottom) const
{
    QTextBlockFormat f;
    f.setTopMargin(std::round(top * m_size / 14));
    f.setBottomMargin(std::round(bottom * m_size / 14));
    // The design's 1.5 em; the font's own line is about 1.2.
    f.setLineHeight(122, QTextBlockFormat::ProportionalHeight);
    f.setLayoutDirection(m_rightToLeft ? Qt::RightToLeft : Qt::LeftToRight);
    return f;
}

void GuideText::start(QTextCursor &cursor, bool &fresh, const QTextBlockFormat &format) const
{
    if (fresh) {
        cursor.setBlockFormat(format);
        fresh = false;
    } else {
        cursor.insertBlock(format, plainFormat());
    }
}

void GuideText::write(QTextCursor &cursor, const Markdown::Runs &runs, const QTextCharFormat &base)
{
    for (const Markdown::Run &run : runs) {
        QTextCharFormat f = base;
        if (run.bold) {
            f.setFontWeight(m_strong);
        }
        if (run.italic) {
            f.setFontItalic(true);
        }
        if (run.struck) {
            f.setFontStrikeOut(true);
        }
        if (!run.href.isEmpty()) {
            f.setAnchor(true);
            f.setAnchorHref(run.href);
            f.setForeground(m_link);
        }
        f.setProperty(RunNumber, ++m_runs);
        if (run.key) {
            f.setProperty(ChipKind, QStringLiteral("key"));
            f.setProperty(QTextFormat::FontPixelSize, qRound(m_size * 0.86));
            f.setFontWeight(500);
            QTextCharFormat pad = f;
            pad.setProperty(Padding, true);
            pad.setFontLetterSpacingType(QFont::AbsoluteSpacing);
            pad.setFontLetterSpacing(m_size * 0.2);
            cursor.insertText(QString(gap), pad);
            // A cap stays in one piece: "Print Screen" doesn't break.
            QString name = run.text;
            name.replace(u' ', gap);
            cursor.insertText(name, f);
            cursor.insertText(QString(gap), pad);
            continue;
        }
        if (run.code) {
            f.setProperty(ChipKind, QStringLiteral("code"));
            f.setFontFamilies({QStringLiteral("monospace")});
            f.setProperty(QTextFormat::FontPixelSize, qRound(m_size * 0.9));
            f.setFontLetterSpacing(0);
        }
        cursor.insertText(run.text, f);
    }
}

QTextTable *GuideText::panel(QTextCursor &cursor, bool &fresh, qreal padding)
{
    // A table needs an empty line before it, which the layout then leaves out.
    if (!fresh) {
        cursor.insertBlock(QTextBlockFormat(), plainFormat());
    }
    QTextTableFormat f;
    f.setBorder(0);
    f.setBorderStyle(QTextFrameFormat::BorderStyle_None);
    f.setCellSpacing(0);
    f.setCellPadding(std::round(padding * m_size / 14));
    f.setTopMargin(std::round(6 * m_size / 14));
    f.setBottomMargin(std::round(14 * m_size / 14));
    f.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    return cursor.insertTable(1, 1, f);
}

void GuideText::showButton(QTextCursor &cursor, bool &fresh, const QString &section)
{
    if (!m_shows.contains(section)) {
        return;
    }
    QTextBlockFormat f;
    f.setTopMargin(4);
    f.setBottomMargin(8);
    f.setLineHeight(qMax<qreal>(38, std::round(38 * m_size / 14)), QTextBlockFormat::FixedHeight);
    f.setProperty(ButtonSection, section.isEmpty() ? QStringLiteral("#") : section);
    start(cursor, fresh, f);
    // Not quite empty: the layout leaves out an empty line after a table.
    cursor.insertText(QString(mark), plainFormat());
}

void GuideText::write(QTextCursor &cursor, const Markdown::Blocks &blocks, bool &fresh, qreal inset)
{
    using Markdown::Block;
    QString section;
    const bool page = &blocks == &m_content;

    for (qsizetype i = 0; i < blocks.size(); ++i) {
        const Block &b = blocks.at(i);
        const Block *next = i + 1 < blocks.size() ? &blocks.at(i + 1) : nullptr;
        // Lines of one list keep close; the last one gives the paragraph's
        // usual space after it.
        const bool within = b.level > 0 && next && next->level > 0 && next->kind != Block::Heading
            && (b.level > 1 || next->level > 1 || next->list == b.list || next->kind != Block::Item);
        const auto inset2 = [&](QTextBlockFormat &f) {
            m_rightToLeft ? f.setRightMargin(inset) : f.setLeftMargin(inset);
        };

        switch (b.kind) {
        case Block::Heading: {
            if (page && b.level <= 2) {
                showButton(cursor, fresh, section);
                section = b.anchor;
            }
            const bool large = b.level <= 2;
            QTextBlockFormat f = paragraph(i == 0 ? 0 : large ? 24 : 16, 6);
            inset2(f);
            f.setProperty(HeadingAnchor, b.anchor);
            f.setProperty(HeadingLevel, b.level);
            start(cursor, fresh, f);
            QTextCharFormat c = plainFormat();
            c.setProperty(QTextFormat::FontPixelSize, qRound(m_size * (large ? 16 : 14) / 14));
            c.setFontWeight(m_strong);
            write(cursor, b.runs, c);
            break;
        }
        case Block::Paragraph: {
            QTextBlockFormat f = paragraph(0, within ? 6 : 10);
            inset2(f);
            f.setIndent(b.level);
            start(cursor, fresh, f);
            write(cursor, b.runs, plainFormat());
            break;
        }
        case Block::Item: {
            QTextBlockFormat f = paragraph(0, within ? 5 : 10);
            inset2(f);
            start(cursor, fresh, f);
            QTextList *&list = m_lists[b.list];
            if (list) {
                list->add(cursor.block());
            } else {
                QTextListFormat l;
                l.setIndent(b.level);
                if (b.number > 0) {
                    l.setStyle(QTextListFormat::ListDecimal);
                    l.setStart(b.number);
                } else {
                    l.setStyle(b.level > 1 ? QTextListFormat::ListCircle : QTextListFormat::ListDisc);
                }
                list = cursor.createList(l);
            }
            write(cursor, b.runs, plainFormat());
            break;
        }
        case Block::Code: {
            QTextTable *table = panel(cursor, fresh, 12);
            QTextTableFormat t = table->format();
            t.setProperty(PanelKind, QStringLiteral("code"));
            t.setProperty(PanelText, b.code);
            table->setFormat(t);
            QTextCursor inside = table->cellAt(0, 0).firstCursorPosition();
            // Commands read left to right in every language.
            QTextBlockFormat f = paragraph(0, 0);
            f.setLayoutDirection(Qt::LeftToRight);
            f.setAlignment(Qt::AlignLeft | Qt::AlignAbsolute);
            inside.setBlockFormat(f);
            QTextCharFormat c = plainFormat();
            c.setFontFamilies({QStringLiteral("monospace")});
            c.setProperty(QTextFormat::FontPixelSize, qRound(m_size * 0.9));
            c.setFontLetterSpacing(0);
            QString code = b.code;
            inside.insertText(code.replace(u'\n', QChar::LineSeparator), c);
            m_tables << Fitted{table, {}, {}};
            cursor.setPosition(table->lastPosition() + 1);
            fresh = true;
            break;
        }
        case Block::Aside: {
            QTextTable *table = panel(cursor, fresh, 14);
            QTextTableFormat t = table->format();
            t.setProperty(PanelKind, b.aside);
            table->setFormat(t);
            QTextCursor inside = table->cellAt(0, 0).firstCursorPosition();
            bool insideFresh = true;
            const qreal icon = std::round(28 * m_size / 14);
            QTextBlockFormat f = paragraph(0, 3);
            m_rightToLeft ? f.setRightMargin(icon) : f.setLeftMargin(icon);
            start(inside, insideFresh, f);
            QTextCharFormat c = plainFormat();
            c.setFontWeight(m_strong);
            Markdown::Runs title = b.runs;
            if (title.isEmpty()) {
                title << Markdown::Run{asideTitle(b.aside)};
            }
            write(inside, title, c);
            write(inside, b.children, insideFresh, icon);
            // The panel's own padding is enough under its last line.
            QTextBlockFormat last = inside.blockFormat();
            last.setBottomMargin(0);
            inside.setBlockFormat(last);
            m_tables << Fitted{table, {}, {}};
            cursor.setPosition(table->lastPosition() + 1);
            fresh = true;
            break;
        }
        case Block::Table: {
            int columns = 0;
            for (const auto &row : b.rows) {
                columns = qMax(columns, int(row.size()));
            }
            if (columns == 0) {
                break;
            }
            if (!fresh) {
                cursor.insertBlock(QTextBlockFormat(), plainFormat());
            }
            QTextTableFormat t;
            t.setBorder(0);
            t.setBorderStyle(QTextFrameFormat::BorderStyle_None);
            t.setCellSpacing(0);
            t.setCellPadding(0);
            t.setTopMargin(2);
            t.setBottomMargin(std::round(14 * m_size / 14));
            t.setHeaderRowCount(1);
            QTextTable *table = cursor.insertTable(int(b.rows.size()), columns, t);
            Fitted fitted{table, QList<qreal>(columns, 0), QList<qreal>(columns, 0)};
            const qreal between = std::round(18 * m_size / 14);
            // The layout puts the first column on the left in every language.
            const auto column = [&](int col) {
                return m_rightToLeft ? columns - 1 - col : col;
            };
            for (int r = 0; r < b.rows.size(); ++r) {
                for (int col = 0; col < b.rows.at(r).size(); ++col) {
                    const Markdown::Runs &runs = b.rows.at(r).at(col);
                    QTextTableCell cell = table->cellAt(r, column(col));
                    QTextTableCellFormat cf;
                    cf.setTopPadding(std::round((r == 0 ? 4 : 8) * m_size / 14));
                    cf.setBottomPadding(std::round((r == 0 ? 6 : 8) * m_size / 14));
                    const bool last = col == columns - 1;
                    m_rightToLeft ? cf.setLeftPadding(last ? 0 : between) : cf.setRightPadding(last ? 0 : between);
                    cell.setFormat(cf);
                    QTextCursor inside = cell.firstCursorPosition();
                    inside.setBlockFormat(paragraph(0, 0));
                    QTextCharFormat c = plainFormat();
                    if (r == 0) {
                        c.setForeground(m_muted);
                        c.setFontWeight(m_strong);
                        c.setProperty(QTextFormat::FontPixelSize, qRound(m_size * 12.5 / 14));
                    }
                    write(inside, runs, c);
                    const auto [least, natural] = widths(runs, r == 0);
                    fitted.least[column(col)] = qMax(fitted.least.at(column(col)), least + (last ? 0 : between));
                    fitted.natural[column(col)] = qMax(fitted.natural.at(column(col)), natural + (last ? 0 : between));
                }
            }
            m_tables << fitted;
            cursor.setPosition(table->lastPosition() + 1);
            fresh = true;
            break;
        }
        }
    }
    if (page) {
        showButton(cursor, fresh, section);
    }
}

// The narrowest and the widest a cell wants to be: its longest word, and all
// of it on one line.
QPair<qreal, qreal> GuideText::widths(const Markdown::Runs &runs, bool strong) const
{
    qreal least = 0;
    qreal natural = 0;
    for (const Markdown::Run &run : runs) {
        QFont font(run.code ? QStringLiteral("monospace") : m_family);
        font.setPixelSize(qRound(m_size * (run.key ? 0.86 : run.code ? 0.9 : 1)));
        font.setWeight(QFont::Weight(run.bold || strong ? m_strong : run.key ? 500 : 400));
        const QFontMetricsF metrics(font);
        const qreal pad = run.key ? 2 * (metrics.horizontalAdvance(gap) + m_size * 0.2) : 0;
        natural += metrics.horizontalAdvance(run.text) + pad;
        if (run.key) {
            least = qMax(least, metrics.horizontalAdvance(run.text) + pad);
            continue;
        }
        for (const QString &word : run.text.split(u' ', Qt::SkipEmptyParts)) {
            least = qMax(least, metrics.horizontalAdvance(word));
        }
    }
    // Text without spaces between its words, and long addresses, break
    // wherever they have to.
    return {qMin(least, m_size * 9), std::ceil(natural) + 2};
}

void GuideText::fit()
{
    if (!text() || m_width <= 0) {
        return;
    }
    for (const Fitted &f : std::as_const(m_tables)) {
        if (!f.table) {
            continue;
        }
        QTextTableFormat format = f.table->format();
        QList<QTextLength> lengths;
        if (f.least.isEmpty()) {
            lengths << QTextLength(QTextLength::FixedLength, std::floor(m_width));
        } else {
            qreal least = 0;
            qreal natural = 0;
            for (qsizetype i = 0; i < f.least.size(); ++i) {
                least += f.least.at(i);
                natural += f.natural.at(i);
            }
            const qreal room = std::floor(m_width);
            for (qsizetype i = 0; i < f.least.size(); ++i) {
                qreal w = 0;
                if (natural <= room) {
                    w = f.natural.at(i) + (i == (m_rightToLeft ? 0 : f.least.size() - 1) ? room - natural : 0);
                } else if (least >= room) {
                    w = room * f.least.at(i) / least;
                } else {
                    w = f.least.at(i) + (room - least) * (f.natural.at(i) - f.least.at(i)) / qMax<qreal>(1, natural - least);
                }
                lengths << QTextLength(QTextLength::FixedLength, std::floor(w));
            }
        }
        if (format.columnWidthConstraints() != lengths) {
            format.setColumnWidthConstraints(lengths);
            f.table->setFormat(format);
        }
    }
}

void GuideText::build()
{
    m_rebuild.stop();
    QTextDocument *doc = text();
    if (!doc || !m_complete) {
        return;
    }
    m_tables.clear();
    m_lists.clear();
    m_runs = 0;
    doc->setUndoRedoEnabled(false);
    doc->setDocumentMargin(0);
    doc->setIndentWidth(std::round(22 * m_size / 14));
    QTextCursor cursor(doc);
    cursor.beginEditBlock();
    cursor.select(QTextCursor::Document);
    cursor.removeSelectedText();
    cursor.setBlockFormat(QTextBlockFormat());
    cursor.setCharFormat(plainFormat());
    bool fresh = true;
    write(cursor, m_content, fresh, 0);
    if (!fresh) {
        QTextBlockFormat last = cursor.blockFormat();
        last.setBottomMargin(0);
        cursor.setBlockFormat(last);
    }
    fit();
    cursor.endEditBlock();
    connect(doc->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, &m_rearrange, qOverload<>(&QTimer::start), Qt::UniqueConnection);
    arrange();
}

QList<QRectF> GuideText::places(int start, int length) const
{
    QList<QRectF> out;
    const QTextDocument *doc = text();
    const int end = start + length;
    for (QTextBlock block = doc->findBlock(start); block.isValid() && block.position() < end; block = block.next()) {
        const QTextLayout *layout = block.layout();
        const QPointF origin = doc->documentLayout()->blockBoundingRect(block).topLeft();
        const int from = qMax(0, start - block.position());
        const int to = qMin(block.length() - 1, end - block.position());
        for (int i = 0; i < layout->lineCount(); ++i) {
            const QTextLine line = layout->lineAt(i);
            const int a = qMax(from, line.textStart());
            const int b = qMin(to, line.textStart() + line.textLength());
            if (a >= b) {
                continue;
            }
            const qreal x1 = line.cursorToX(a);
            const qreal x2 = line.cursorToX(b);
            const qreal ascent = line.ascent();
            const qreal descent = line.descent();
            out << QRectF(origin.x() + qMin(x1, x2), origin.y() + line.y() + line.ascent() - ascent, qAbs(x2 - x1), ascent + descent);
        }
    }
    return out;
}

void GuideText::arrange()
{
    m_rearrange.stop();
    QTextDocument *doc = text();
    if (!doc) {
        return;
    }
    m_panels.clear();
    m_rules.clear();
    m_chips.clear();
    m_links.clear();
    m_headings.clear();
    m_buttons.clear();
    const auto *layout = doc->documentLayout();

    for (const Fitted &f : std::as_const(m_tables)) {
        if (!f.table) {
            continue;
        }
        const QTextTableFormat format = f.table->format();
        const QString kind = format.stringProperty(PanelKind);
        if (!kind.isEmpty()) {
            // From its text, as the layout's own rectangle for a table starts
            // inside the padding and ends outside the margins.
            const QTextTableCell cell = f.table->cellAt(0, 0);
            const QRectF first = layout->blockBoundingRect(cell.firstCursorPosition().block());
            const QRectF last = layout->blockBoundingRect(cell.lastCursorPosition().block());
            const qreal padding = format.cellPadding();
            QVariantMap m = place(QRectF(0, first.top() - padding, m_width, last.bottom() - first.top() + 2 * padding));
            m.insert(QStringLiteral("kind"), kind);
            m.insert(QStringLiteral("text"), format.stringProperty(PanelText));
            m_panels << m;
            continue;
        }
        for (int row = 1; row < f.table->rows(); ++row) {
            const QTextTableCell cell = f.table->cellAt(row, 0);
            const qreal top = layout->blockBoundingRect(cell.firstCursorPosition().block()).top() - cell.format().toTableCellFormat().topPadding();
            QVariantMap m = place(QRectF(0, std::round(top), m_width, 1));
            m.insert(QStringLiteral("head"), row == 1);
            m_rules << m;
        }
    }

    const QFontMetricsF body(doc->defaultFont());
    const qreal chip = std::round(m_size * 1.5);
    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        const QTextBlockFormat bf = block.blockFormat();
        if (bf.hasProperty(HeadingAnchor) || bf.hasProperty(ButtonSection)) {
            QVariantMap m = place(layout->blockBoundingRect(block));
            if (bf.hasProperty(ButtonSection)) {
                const QString section = bf.stringProperty(ButtonSection);
                m.insert(QStringLiteral("section"), section == QLatin1String("#") ? QString() : section);
                m_buttons << m;
            } else {
                m.insert(QStringLiteral("anchor"), bf.stringProperty(HeadingAnchor));
                m.insert(QStringLiteral("level"), bf.intProperty(HeadingLevel));
                m.insert(QStringLiteral("text"), block.text());
                m_headings << m;
            }
        }
        // Pieces of one key or one link next to each other are one place.
        struct Piece {
            int start = 0;
            int end = 0;
            QString kind;
            QString href;
            int run = 0;
        };
        QList<Piece> pieces;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            const QTextCharFormat cf = fragment.charFormat();
            const Piece piece{fragment.position(), fragment.position() + fragment.length(), cf.stringProperty(ChipKind), cf.anchorHref(), cf.intProperty(RunNumber)};
            if (!pieces.isEmpty() && pieces.last().end == piece.start && pieces.last().href == piece.href && pieces.last().kind == piece.kind
                && (pieces.last().run == piece.run || !piece.href.isEmpty())) {
                pieces.last().end = piece.end;
            } else if (!piece.kind.isEmpty() || !piece.href.isEmpty()) {
                pieces << piece;
            }
        }
        for (const Piece &piece : std::as_const(pieces)) {
            const QList<QRectF> rects = places(piece.start, piece.end - piece.start);
            if (!piece.kind.isEmpty()) {
                for (const QRectF &r : rects) {
                    // Round the capitals' middle, wherever the line's is.
                    const qreal middle = r.y() + r.height() - body.descent() - body.capHeight() / 2;
                    const bool key = piece.kind == QLatin1String("key");
                    const qreal height = key ? chip : std::round(chip * 0.95);
                    const qreal side = key ? 0 : 3;
                    QVariantMap m = place(QRectF(r.x() - side, std::round(middle - height / 2), r.width() + 2 * side, height));
                    m.insert(QStringLiteral("key"), key);
                    m_chips << m;
                }
            }
            if (!piece.href.isEmpty() && !rects.isEmpty()) {
                QRectF all;
                for (const QRectF &r : rects) {
                    all |= r;
                }
                QVariantMap m = place(all);
                m.insert(QStringLiteral("href"), piece.href);
                m.insert(QStringLiteral("text"), plain(piece.start, piece.end));
                m_links << m;
            }
        }
    }
    for (QVariant &v : m_hits) {
        QVariantMap m = v.toMap();
        QVariantList rects;
        for (const QRectF &r : places(m.value(QStringLiteral("start")).toInt(), m.value(QStringLiteral("length")).toInt())) {
            rects << place(r);
        }
        m.insert(QStringLiteral("places"), rects);
        v = m;
    }
    Q_EMIT arranged();
    if (!m_hits.isEmpty()) {
        Q_EMIT hitsChanged();
    }
}

void GuideText::find(const QString &words)
{
    m_hits.clear();
    const QTextDocument *doc = text();
    if (doc && !words.trimmed().isEmpty()) {
        QString all = doc->toRawText();
        all.replace(gap, u' ');
        qsizetype at = 0;
        // More than this lights the whole page anyway.
        while (m_hits.size() < 500 && (at = all.indexOf(words, at, Qt::CaseInsensitive)) >= 0) {
            QVariantList rects;
            for (const QRectF &r : places(int(at), int(words.size()))) {
                rects << place(r);
            }
            m_hits << QVariantMap{{QStringLiteral("start"), int(at)}, {QStringLiteral("length"), int(words.size())}, {QStringLiteral("places"), rects}};
            at += words.size();
        }
    }
    Q_EMIT hitsChanged();
}

QString GuideText::plain(int start, int end) const
{
    const QTextDocument *doc = text();
    QString out;
    if (!doc) {
        return out;
    }
    QTextTableCell before;
    bool first = true;
    for (QTextBlock block = doc->findBlock(start); block.isValid() && block.position() < end; block = block.next()) {
        const QTextTable *table = qobject_cast<QTextTable *>(doc->frameAt(block.position()));
        const QTextTableCell cell = table ? table->cellAt(block.position()) : QTextTableCell();
        if (!first) {
            const bool row = cell.isValid() && before.isValid() && cell.row() == before.row() && !(cell == before);
            out += row ? u'\t' : u'\n';
        }
        first = false;
        before = cell;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            const int a = qMax(start, fragment.position());
            const int b = qMin(end, fragment.position() + fragment.length());
            if (a >= b || fragment.charFormat().boolProperty(Padding)) {
                continue;
            }
            QString piece = fragment.text().mid(a - fragment.position(), b - a);
            if (fragment.charFormat().stringProperty(ChipKind) == QLatin1String("key")) {
                piece.replace(gap, u' ');
            }
            out += piece;
        }
    }
    out.remove(mark);
    out.replace(QChar::LineSeparator, u'\n');
    return out;
}

void GuideText::copy(int start, int end) const
{
    const QString chosen = plain(start, end);
    if (!chosen.isEmpty()) {
        QGuiApplication::clipboard()->setText(chosen);
    }
}
