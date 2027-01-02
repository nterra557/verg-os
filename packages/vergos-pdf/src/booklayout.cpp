#include "booklayout.h"

#include <QAbstractTextDocumentLayout>
#include <QCache>
#include <QDir>
#include <QBuffer>
#include <QGuiApplication>
#include <QImageReader>
#include <QPainter>
#include <QScreen>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>
#include <QTextObjectInterface>
#include <QTextTable>

#include <hyphen.h>

#include <algorithm>
#include <cmath>

namespace
{
constexpr int pictureObject = QTextFormat::UserObject + 1;
constexpr int pictureName = QTextFormat::UserProperty + 1;
constexpr int pictureSize = QTextFormat::UserProperty + 2;

QColor see(QColor colour, double alpha)
{
    colour.setAlphaF(float(alpha));
    return colour;
}
}

struct Hyphens::Private {
    HyphenDict *dictionary = nullptr;
    QByteArray encoding;
};

Hyphens::Hyphens(const QString &language)
    : d(std::make_unique<Private>())
{
    const QString asked = QString(language).replace(QLatin1Char('-'), QLatin1Char('_'));
    const QString base = asked.section(QLatin1Char('_'), 0, 0).toLower();
    if (base.isEmpty()) {
        return;
    }
    const QDir folder(QStringLiteral("/usr/share/hyphen"));
    QStringList files = folder.entryList({QStringLiteral("hyph_%1.dic").arg(asked), QStringLiteral("hyph_%1_*.dic").arg(base), QStringLiteral("hyph_%1.dic").arg(base)});
    if (files.isEmpty()) {
        return;
    }
    const QString exact = QStringLiteral("hyph_%1.dic").arg(asked);
    const QString file = files.contains(exact, Qt::CaseInsensitive) ? exact : files.contains(QStringLiteral("hyph_en_US.dic")) ? QStringLiteral("hyph_en_US.dic")
                                                                                                                                 : files.constFirst();
    d->dictionary = hnj_hyphen_load(QFile::encodeName(folder.filePath(file)).constData());
    if (d->dictionary) {
        d->encoding = d->dictionary->cset;
    }
}

Hyphens::~Hyphens()
{
    if (d->dictionary) {
        hnj_hyphen_free(d->dictionary);
    }
}

QList<int> Hyphens::in(const QString &text) const
{
    QList<int> out;
    if (!d->dictionary) {
        return out;
    }
    const bool utf8 = d->encoding.compare("utf-8", Qt::CaseInsensitive) == 0;
    qsizetype at = 0;
    while (at < text.size()) {
        if (!text.at(at).isLetter()) {
            ++at;
            continue;
        }
        qsizetype end = at;
        while (end < text.size() && (text.at(end).isLetter() || text.at(end).isMark())) {
            ++end;
        }
        const QString word = text.mid(at, end - at);
        // Short words, and names in capitals, are left whole.
        if (word.size() >= 6 && word != word.toUpper()) {
            const QString lower = word.toLower();
            QByteArray bytes;
            if (utf8) {
                bytes = lower.toUtf8();
            } else {
                QStringEncoder encoder(d->encoding.constData());
                if (encoder.isValid()) {
                    bytes = encoder(lower);
                }
            }
            if (lower.size() == word.size() && !bytes.isEmpty()) {
                QByteArray marks(bytes.size() + 5, '\0');
                char **rep = nullptr;
                int *pos = nullptr;
                int *cut = nullptr;
                if (hnj_hyphen_hyphenate2(d->dictionary, bytes.constData(), int(bytes.size()), marks.data(), nullptr, &rep, &pos, &cut) == 0) {
                    // One mark a letter.
                    for (int i = 0; i + 1 < word.size(); ++i) {
                        if (((marks.at(i) - '0') & 1) && i + 1 >= 2 && word.size() - (i + 1) >= 3) {
                            out << int(at) + i + 1;
                        }
                    }
                }
                if (rep) {
                    for (qsizetype i = 0; i < word.size(); ++i) {
                        free(rep[i]);
                    }
                }
                free(rep);
                free(pos);
                free(cut);
            }
        }
        at = end;
    }
    return out;
}

// Draws the book's pictures. They are read when a page showing them is, and
// only the last few are kept.
class BookPictures : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    explicit BookPictures(std::shared_ptr<const BookData> book)
        : m_book(std::move(book))
    {
        m_images.setMaxCost(96 * 1024);
    }

    QSizeF intrinsicSize(QTextDocument *, int, const QTextFormat &format) override
    {
        return format.property(pictureSize).toSizeF();
    }

    void drawObject(QPainter *painter, const QRectF &rect, QTextDocument *, int, const QTextFormat &format) override
    {
        const QString name = format.property(pictureName).toString();
        QImage *image = m_images.object(name);
        if (!image) {
            const double ratio = painter->device() ? painter->device()->devicePixelRatioF() : 1;
            image = new QImage(BookFile::image(m_book->picture(name), (rect.size() * ratio).toSize().expandedTo(QSize(1, 1))));
            if (image->isNull()) {
                delete image;
                return;
            }
            // Larger than the whole store would be dropped at once.
            if (!m_images.insert(name, image, int(std::min<qsizetype>(image->sizeInBytes() / 1024 + 1, m_images.maxCost())))) {
                return;
            }
            image = m_images.object(name);
            if (!image) {
                return;
            }
        }
        // Black line drawings with a clear background vanish on dark paper.
        if (darkPaper && image->hasAlphaChannel()) {
            painter->fillRect(rect, QColor(0xf3, 0xf1, 0xec));
        }
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        painter->drawImage(rect, *image);
    }

    // The size a picture asks for, without reading more than its start.
    QSizeF natural(const QString &name)
    {
        const QByteArray bytes = m_book->picture(name);
        QBuffer buffer;
        buffer.setData(bytes);
        QImageReader reader(&buffer);
        QSize size = reader.size();
        if (size.isValid() && (reader.transformation() & QImageIOHandler::TransformationRotate90)) {
            size.transpose();
        }
        if (!size.isValid() || size.isEmpty()) {
            size = BookFile::image(bytes, QSize(4000, 4000)).size();
        }
        return size;
    }

    bool darkPaper = false;

private:
    std::shared_ptr<const BookData> m_book;
    QCache<QString, QImage> m_images;
};

struct BookLayout::Private {
    std::shared_ptr<const BookData> book;
    int section = 0;
    BookSetting setting;
    std::unique_ptr<BookPictures> pictures;
    std::unique_ptr<QTextDocument> document;
    // For each paragraph, where it starts in the document and the places a
    // hyphen was put before, in its own characters.
    QList<int> starts;
    QList<QList<int>> hyphens;
    // The first character on each page.
    QList<int> pages;

    const QList<BookBlock> &blocks() const
    {
        return book->sections.at(section).blocks;
    }

    int blockAt(int at) const
    {
        const auto &all = blocks();
        const auto after = std::upper_bound(all.begin(), all.end(), at, [](int a, const BookBlock &block) {
            return a < block.at;
        });
        return std::max(0, int(after - all.begin()) - 1);
    }

    int toDocument(int at) const
    {
        const int b = blockAt(at);
        const BookBlock &block = blocks().at(b);
        const int inside = std::clamp(at - block.at, 0, int(block.text.size()));
        const QList<int> &cuts = hyphens.at(b);
        return starts.at(b) + inside + int(std::upper_bound(cuts.begin(), cuts.end(), inside) - cuts.begin());
    }

    int fromDocument(int position) const
    {
        const auto after = std::upper_bound(starts.begin(), starts.end(), position);
        const int b = std::max(0, int(after - starts.begin()) - 1);
        const BookBlock &block = blocks().at(b);
        int inside = position - starts.at(b);
        int hidden = 0;
        for (const int cut : hyphens.at(b)) {
            if (inside <= cut + hidden) {
                break;
            }
            ++hidden;
        }
        return block.at + std::clamp(inside - hidden, 0, int(block.text.size()));
    }
};

BookLayout::BookLayout(std::shared_ptr<const BookData> book, int section, const BookSetting &setting, const Hyphens &hyphens)
    : d(std::make_unique<Private>())
{
    d->book = std::move(book);
    d->section = section;
    d->setting = setting;
    d->pictures = std::make_unique<BookPictures>(d->book);
    d->document = std::make_unique<QTextDocument>();
    QTextDocument &document = *d->document;
    document.setUndoRedoEnabled(false);
    document.setDocumentMargin(0);
    document.documentLayout()->registerHandler(pictureObject, d->pictures.get());
    document.setLayoutEnabled(false);

    const double em = setting.size;
    const double room = setting.width;
    const QList<BookBlock> &blocks = d->blocks();
    const bool alone = blocks.size() == 1 && blocks.constFirst().kind == BookBlock::Picture;

    QFont font(setting.family);
    font.setPixelSize(setting.size);
    font.setHintingPreference(QFont::PreferNoHinting);
    document.setDefaultFont(font);

    QTextCursor cursor(&document);
    cursor.beginEditBlock();
    d->starts.reserve(blocks.size());
    bool first = true;
    for (int b = 0; b < blocks.size(); ++b) {
        const BookBlock &block = blocks.at(b);
        if (block.table >= 0) {
            // The whole table at once: its shape first, then each cell.
            int end = b;
            int rows = 0;
            int columns = 0;
            while (end < blocks.size() && blocks.at(end).table == block.table) {
                rows = std::max(rows, blocks.at(end).row + 1);
                columns = std::max(columns, blocks.at(end).column + 1);
                ++end;
            }
            QTextTableFormat shape;
            shape.setWidth(QTextLength(QTextLength::PercentageLength, 100));
            shape.setCellPadding(em * 0.3);
            shape.setCellSpacing(0);
            shape.setBorderCollapse(true);
            shape.setBorder(columns > 1 ? 1 : 0);
            shape.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
            shape.setBorderBrush(QColor(128, 128, 128, 110));
            shape.setTopMargin(em * 0.6);
            shape.setBottomMargin(em * 0.6);
            QTextTable *table = cursor.insertTable(rows, columns, shape);
            int lastRow = -1;
            int lastColumn = -1;
            for (; b < end; ++b) {
                const BookBlock &cell = blocks.at(b);
                QTextCursor in = table->cellAt(cell.row, cell.column).lastCursorPosition();
                if (cell.row == lastRow && cell.column == lastColumn) {
                    in.insertBlock();
                }
                lastRow = cell.row;
                lastColumn = cell.column;
                QTextBlockFormat format;
                format.setAlignment(cell.align == BookBlock::Centre ? Qt::AlignHCenter : cell.align == BookBlock::Right ? Qt::AlignRight : Qt::AlignLeft);
                in.setBlockFormat(format);
                d->starts << in.position();
                d->hyphens << QList<int>();
                insert(in, cell, em, room / columns, setting.height, false);
            }
            --b;
            cursor.movePosition(QTextCursor::End);
            first = false;
            continue;
        }

        if (!first) {
            cursor.insertBlock();
        }
        QTextBlockFormat format;
        format.setLeftMargin(std::min(block.left * em, room * 0.4));
        format.setRightMargin(std::min(block.right * em, room * 0.3));
        format.setTopMargin(first ? 0 : block.before * em);
        format.setAlignment(block.align == BookBlock::Centre ? Qt::AlignHCenter : block.align == BookBlock::Right ? Qt::AlignRight : Qt::AlignLeft);
        double indent = block.first * em;
        if (block.plain && block.kind == BookBlock::Paragraph) {
            // As in a printed book: the first paragraph starts at the edge
            // and the rest are set in, with no gap between.
            const bool follows = b > 0 && blocks.at(b - 1).kind == BookBlock::Paragraph && blocks.at(b - 1).table < 0 && block.before == 0;
            indent = follows ? 1.4 * em : 0;
        }
        if (block.kind == BookBlock::Picture) {
            format.setAlignment(Qt::AlignHCenter);
            format.setLeftMargin(0);
            format.setRightMargin(0);
            indent = 0;
        } else {
            // At least this, so a taller letter or a picture in the line
            // still has its room.
            const double scale = block.runs.isEmpty() ? 1 : block.runs.constFirst().scale;
            const double spacing = block.kind == BookBlock::Heading ? std::min(1.3, setting.spacing) : setting.spacing;
            format.setLineHeight(std::round(em * scale * spacing), QTextBlockFormat::MinimumHeight);
        }
        format.setTextIndent(std::clamp(indent, -format.leftMargin(), room * 0.4));
        if (block.newPage) {
            format.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
        }
        cursor.setBlockFormat(format);
        d->starts << cursor.position();
        const bool split = block.kind == BookBlock::Paragraph && block.align != BookBlock::Centre;
        d->hyphens << (split ? hyphens.in(block.text) : QList<int>());
        insert(cursor, block, em, room, setting.height, alone);
        first = false;
    }
    cursor.endEditBlock();
    document.setLayoutEnabled(true);
    document.setPageSize(QSizeF(setting.width, setting.height));
    keepHeadings();
    findPages();
}

BookLayout::~BookLayout() = default;

void BookLayout::insert(QTextCursor &cursor, const BookBlock &block, double em, double width, double height, bool alone)
{
    const QList<int> cuts = d->hyphens.constLast();
    int at = 0;
    qsizetype cut = 0;
    for (const BookRun &run : block.runs) {
        QTextCharFormat format;
        QFont font(run.flags & BookRun::Mono ? QStringLiteral("monospace") : d->setting.family);
        font.setPixelSize(std::max(8, int(std::lround(em * run.scale * (run.flags & BookRun::Mono ? 0.9 : 1)))));
        font.setHintingPreference(QFont::PreferNoHinting);
        font.setBold(run.flags & BookRun::Bold);
        font.setItalic(run.flags & BookRun::Italic);
        font.setUnderline(run.flags & BookRun::Underline || (!run.link.isEmpty() && !(run.flags & BookRun::Raised)));
        font.setStrikeOut(run.flags & BookRun::Struck);
        font.setCapitalization(run.flags & BookRun::SmallCaps ? QFont::SmallCaps : QFont::MixedCase);
        format.setFont(font);
        if (run.flags & (BookRun::Raised | BookRun::Lowered)) {
            format.setVerticalAlignment(run.flags & BookRun::Raised ? QTextCharFormat::AlignSuperScript : QTextCharFormat::AlignSubScript);
        }
        if (!run.link.isEmpty()) {
            format.setAnchor(true);
            format.setAnchorHref(run.link);
        }
        if (!run.image.isEmpty()) {
            QSizeF size = d->pictures->natural(run.image);
            const QSizeF most(width, height * (block.kind == BookBlock::Picture ? 1 : 0.8) - 2);
            if (size.isEmpty()) {
                size = QSizeF(1, 1);
            } else if (alone || size.width() > most.width() || size.height() > most.height()) {
                size.scale(most, Qt::KeepAspectRatio);
            }
            format.setObjectType(pictureObject);
            format.setProperty(pictureName, run.image);
            format.setProperty(pictureSize, size);
            cursor.insertText(QString(QChar::ObjectReplacementCharacter), format);
            ++at;
            continue;
        }
        QString text;
        text.reserve(run.text.size() + 8);
        for (const QChar c : run.text) {
            while (cut < cuts.size() && cuts.at(cut) < at) {
                ++cut;
            }
            if (cut < cuts.size() && cuts.at(cut) == at) {
                text += QChar(QChar::SoftHyphen);
                ++cut;
            }
            text += c;
            ++at;
        }
        cursor.insertText(text, format);
    }
}

void BookLayout::keepHeadings()
{
    const QAbstractTextDocumentLayout *layout = d->document->documentLayout();
    const double height = d->setting.height;
    const QList<BookBlock> &blocks = d->blocks();
    for (int b = 0; b + 1 < blocks.size(); ++b) {
        if (blocks.at(b).kind != BookBlock::Heading || blocks.at(b).table >= 0 || (b > 0 && blocks.at(b - 1).kind == BookBlock::Heading)) {
            continue;
        }
        // The headings, then what they are over.
        int next = b + 1;
        while (next + 1 < blocks.size() && blocks.at(next).kind == BookBlock::Heading) {
            ++next;
        }
        QTextBlock head = d->document->findBlock(d->starts.at(b));
        const QTextBlock below = d->document->findBlock(d->starts.at(next));
        const auto lineTop = [&](const QTextBlock &block) {
            const double top = layout->blockBoundingRect(block).top();
            return block.layout()->lineCount() > 0 ? top + block.layout()->lineAt(0).y() : top;
        };
        const double top = lineTop(head);
        const bool atTop = std::fmod(top, height) < 1;
        if (!atTop && std::floor(top / height) != std::floor(lineTop(below) / height)) {
            QTextCursor cursor(head);
            QTextBlockFormat format = head.blockFormat();
            format.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
            cursor.setBlockFormat(format);
        }
    }
}

void BookLayout::findPages()
{
    const QAbstractTextDocumentLayout *layout = d->document->documentLayout();
    const int count = std::max(1, d->document->pageCount());
    const double height = d->setting.height;
    d->pages.fill(-1, count);
    for (QTextBlock block = d->document->begin(); block.isValid(); block = block.next()) {
        const double top = layout->blockBoundingRect(block).top();
        for (int i = 0; i < block.layout()->lineCount(); ++i) {
            const QTextLine line = block.layout()->lineAt(i);
            // From the line's foot, as a line is never cut between pages.
            const int page = std::clamp(int((top + line.y() + line.height() / 2) / height), 0, count - 1);
            const int at = d->fromDocument(block.position() + line.textStart());
            if (d->pages.at(page) < 0 || at < d->pages.at(page)) {
                d->pages[page] = at;
            }
        }
    }
    d->pages[0] = 0;
    // The document can end in an empty page after a table.
    while (d->pages.size() > 1 && d->pages.constLast() < 0) {
        d->pages.removeLast();
    }
    for (int i = 1; i < d->pages.size(); ++i) {
        d->pages[i] = std::max(d->pages.at(i), d->pages.at(i - 1));
    }
}

int BookLayout::section() const
{
    return d->section;
}

const BookSetting &BookLayout::setting() const
{
    return d->setting;
}

int BookLayout::pageCount() const
{
    return int(d->pages.size());
}

int BookLayout::pageStart(int page) const
{
    return d->pages.at(std::clamp(page, 0, pageCount() - 1));
}

int BookLayout::pageEnd(int page) const
{
    return page + 1 < pageCount() ? d->pages.at(page + 1) : d->book->sections.at(d->section).length;
}

int BookLayout::pageOf(int at) const
{
    const auto after = std::upper_bound(d->pages.begin(), d->pages.end(), at);
    return std::max(0, int(after - d->pages.begin()) - 1);
}

int BookLayout::at(int page, const QPointF &point, bool exact) const
{
    const QPointF place(point.x(), std::clamp(point.y(), 0.0, double(d->setting.height) - 1) + double(page) * d->setting.height);
    const int position = d->document->documentLayout()->hitTest(place, exact ? Qt::ExactHit : Qt::FuzzyHit);
    return position < 0 ? -1 : d->fromDocument(position);
}

void BookLayout::paint(QPainter *painter, int page, const QColor &ink, bool darkPaper, const QList<BookMark> &marks) const
{
    if (page < 0 || page >= pageCount()) {
        return;
    }
    const double height = d->setting.height;
    const QRectF shown(0, page * height, d->setting.width, height);
    d->pictures->darkPaper = darkPaper;
    painter->save();
    // Room at the sides for letters that lean out of the column and for
    // markers, but never into the page above or below.
    painter->setClipRect(QRectF(-40, 0, d->setting.width + 80, height));
    painter->translate(0, -shown.top());

    QAbstractTextDocumentLayout::PaintContext context;
    context.clip = shown;
    context.palette.setColor(QPalette::Text, ink);
    context.palette.setColor(QPalette::Link, ink);
    for (const BookMark &mark : marks) {
        if (mark.to <= mark.from || mark.to < pageStart(page) || mark.from > pageEnd(page)) {
            continue;
        }
        QAbstractTextDocumentLayout::Selection selection;
        selection.cursor = QTextCursor(d->document.get());
        selection.cursor.setPosition(d->toDocument(mark.from));
        selection.cursor.setPosition(d->toDocument(mark.to), QTextCursor::KeepAnchor);
        selection.format.setBackground(mark.colour);
        context.selections << selection;
    }
    d->document->documentLayout()->draw(painter, context);

    // Bullets and numbers, in the margin beside their first line.
    const QList<BookBlock> &blocks = d->blocks();
    const int from = d->blockAt(pageStart(page));
    const int to = d->blockAt(pageEnd(page));
    painter->setPen(see(ink, 0.75));
    for (int b = from; b <= to; ++b) {
        const BookBlock &block = blocks.at(b);
        if (block.marker.isEmpty() || block.table >= 0) {
            continue;
        }
        const QTextBlock line = d->document->findBlock(d->starts.at(b));
        if (line.layout()->lineCount() == 0) {
            continue;
        }
        const QPointF corner = d->document->documentLayout()->blockBoundingRect(line).topLeft();
        const QTextLine words = line.layout()->lineAt(0);
        const double base = corner.y() + words.y() + words.ascent();
        if (base < shown.top() || base > shown.bottom()) {
            continue;
        }
        QFont font(d->setting.family);
        font.setPixelSize(d->setting.size);
        painter->setFont(font);
        const double wide = QFontMetricsF(font).horizontalAdvance(block.marker);
        const double gap = d->setting.size * 0.5;
        const bool rtl = line.textDirection() == Qt::RightToLeft;
        const double x = rtl ? corner.x() + words.x() + words.width() + gap : corner.x() + words.x() - gap - wide;
        painter->drawText(QPointF(x, base), block.marker);
    }
    painter->restore();
}

#include "booklayout.moc"
