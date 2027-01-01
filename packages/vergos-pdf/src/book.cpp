#include "book.h"

#include "bookhtml.h"
#include "history.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QPainter>
#include <QSettings>
#include <QTextBoundaryFinder>

#include <algorithm>
#include <cmath>

namespace
{
constexpr int smallest = 13;
constexpr int largest = 40;

const QString sizeKey = QStringLiteral("Book/textSize");
const QString letteringKey = QStringLiteral("Book/lettering");
const QString spacingKey = QStringLiteral("Book/spacing");
const QString columnsKey = QStringLiteral("Book/pages");
const QString paperKey = QStringLiteral("Book/paper");

// Letter for letter, without case or accents, so a place in it is a place in
// the text.
QString folded(const QString &text)
{
    QString out(text.size(), Qt::Uninitialized);
    for (qsizetype i = 0; i < text.size(); ++i) {
        QChar c = text.at(i);
        const QString parts = c.decomposition();
        if (!parts.isEmpty() && c.decompositionTag() == QChar::Canonical) {
            c = parts.at(0);
        }
        if (c == QChar(0x2019) || c == QChar(0x2018)) {
            c = QLatin1Char('\'');
        } else if (c == QChar(0x201c) || c == QChar(0x201d)) {
            c = QLatin1Char('"');
        } else if (c.isSpace() || c == QChar::LineSeparator) {
            c = QLatin1Char(' ');
        }
        out[i] = c.toLower();
    }
    return out;
}
}

Book *Book::instance()
{
    static Book *book = new Book;
    return book;
}

Book *Book::create(QQmlEngine *, QJSEngine *)
{
    Book *book = instance();
    QJSEngine::setObjectOwnership(book, QJSEngine::CppOwnership);
    return book;
}

Book::Book(QObject *parent)
    : QObject(parent)
{
    const QSettings settings;
    m_textSize = std::clamp(settings.value(sizeKey, 19).toInt(), smallest, largest);
    m_lettering = settings.value(letteringKey, QStringLiteral("book")).toString();
    m_spacing = std::clamp(settings.value(spacingKey, 1.6).toDouble(), 1.2, 2.2);
    m_columns = settings.value(columnsKey, 2).toInt() == 1 ? 1 : 2;
    m_paper = settings.value(paperKey, QStringLiteral("warm")).toString();
    // The next section is set while this one is being read, so turning into
    // it doesn't wait.
    m_ahead.setSingleShot(true);
    m_ahead.setInterval(250);
    connect(&m_ahead, &QTimer::timeout, this, [this]() {
        if (m_book && m_section + 1 < m_book->sections.size()) {
            layout(m_section + 1);
        }
    });
    m_keep.setSingleShot(true);
    m_keep.setInterval(800);
    connect(&m_keep, &QTimer::timeout, this, &Book::remember);
}

void Book::show(const QString &path, std::shared_ptr<BookData> book)
{
    m_book = std::move(book);
    m_path = path;
    m_hyphens = std::make_unique<Hyphens>(m_book->language);
    m_layouts.clear();
    m_returns.clear();
    m_hits.clear();
    m_hit = -1;
    m_selectFrom = m_selectTo = 0;
    m_readSection = -1;
    m_bookmarks.clear();
    const QVariantMap about = History::instance()->about(path);
    for (const QVariant &one : about.value(QStringLiteral("bookmarks")).toList()) {
        const QStringList parts = one.toString().split(QLatin1Char(':'));
        const Place place{parts.value(0).toInt(), parts.value(1).toInt()};
        if (place.section >= 0 && place.section < m_book->sections.size()) {
            m_bookmarks << place;
        }
    }
    m_section = std::clamp(about.value(QStringLiteral("section")).toInt(), 0, int(m_book->sections.size()) - 1);
    m_at = std::clamp(about.value(QStringLiteral("at")).toInt(), 0, std::max(0, m_book->sections.at(m_section).length - 1));
    m_page = 0;
    if (m_width > 0) {
        setAgain();
    }
    Q_EMIT loadedChanged();
    Q_EMIT bookmarksChanged();
    Q_EMIT hitsChanged();
    changed();
}

void Book::close()
{
    if (!m_book) {
        return;
    }
    remember();
    m_book.reset();
    m_layouts.clear();
    m_hits.clear();
    m_path.clear();
    Q_EMIT loadedChanged();
}

bool Book::loaded() const
{
    return m_book != nullptr;
}

QString Book::title() const
{
    return m_book ? m_book->title : QString();
}

QString Book::author() const
{
    return m_book ? m_book->author : QString();
}

QString Book::path() const
{
    return m_path;
}

bool Book::rightToLeft() const
{
    return m_book && m_book->rightToLeft;
}

QVariantList Book::contents() const
{
    QVariantList out;
    if (m_book) {
        for (const BookEntry &entry : std::as_const(m_book->contents)) {
            out << QVariantMap{{QStringLiteral("title"), entry.title},
                               {QStringLiteral("level"), entry.level},
                               {QStringLiteral("section"), entry.section},
                               {QStringLiteral("at"), entry.at}};
        }
    }
    return out;
}

int Book::textSize() const
{
    return m_textSize;
}

void Book::setTextSize(int size)
{
    size = std::clamp(size, smallest, largest);
    if (size != m_textSize) {
        m_textSize = size;
        QSettings().setValue(sizeKey, size);
        setAgain();
        Q_EMIT settingChanged();
    }
}

QString Book::lettering() const
{
    return m_lettering;
}

void Book::setLettering(const QString &lettering)
{
    if (lettering != m_lettering) {
        m_lettering = lettering;
        QSettings().setValue(letteringKey, lettering);
        setAgain();
        Q_EMIT settingChanged();
    }
}

double Book::spacing() const
{
    return m_spacing;
}

void Book::setSpacing(double spacing)
{
    if (!qFuzzyCompare(spacing, m_spacing)) {
        m_spacing = spacing;
        QSettings().setValue(spacingKey, spacing);
        setAgain();
        Q_EMIT settingChanged();
    }
}

int Book::columns() const
{
    return m_columns;
}

void Book::setColumns(int columns)
{
    if (columns != m_columns) {
        m_columns = columns;
        QSettings().setValue(columnsKey, columns);
        Q_EMIT settingChanged();
    }
}

QString Book::paper() const
{
    return m_paper;
}

void Book::setPaper(const QString &paper)
{
    if (paper != m_paper) {
        m_paper = paper;
        QSettings().setValue(paperKey, paper);
        Q_EMIT settingChanged();
    }
}

QColor Book::paperColour() const
{
    return m_paper == QLatin1String("white") ? QColor(0xfb, 0xfa, 0xf8) : m_paper == QLatin1String("dark") ? QColor(0x15, 0x17, 0x1d) : QColor(0xf3, 0xe9, 0xd6);
}

QColor Book::inkColour() const
{
    return m_paper == QLatin1String("white") ? QColor(0x22, 0x21, 0x1f) : m_paper == QLatin1String("dark") ? QColor(0xd9, 0xdb, 0xe1) : QColor(0x3b, 0x30, 0x22);
}

int Book::smallestText() const
{
    return smallest;
}

int Book::largestText() const
{
    return largest;
}

BookSetting Book::setting() const
{
    BookSetting out;
    out.family = m_lettering == QLatin1String("plain") ? QStringLiteral("Albert Sans")
        : m_lettering == QLatin1String("clear")        ? QStringLiteral("Atkinson Hyperlegible")
                                                       : QStringLiteral("Literata");
    out.size = m_textSize;
    out.spacing = m_spacing;
    out.width = m_width;
    out.height = m_height;
    return out;
}

std::shared_ptr<BookLayout> Book::layout(int section) const
{
    const BookSetting wanted = setting();
    for (const auto &one : std::as_const(m_layouts)) {
        if (one->section() == section && one->setting() == wanted) {
            return one;
        }
    }
    auto made = std::make_shared<BookLayout>(m_book, section, wanted, *m_hyphens);
    m_layouts.prepend(made);
    while (m_layouts.size() > 3) {
        m_layouts.removeLast();
    }
    return made;
}

void Book::setRoom(int width, int height, int showing)
{
    width = std::max(width, 120);
    height = std::max(height, 120);
    if (width == m_width && height == m_height && showing == m_showing) {
        return;
    }
    m_width = width;
    m_height = height;
    m_showing = showing;
    setAgain();
}

void Book::setAgain()
{
    if (!m_book || m_width <= 0) {
        return;
    }
    const int page = layout(m_section)->pageOf(m_at);
    m_page = page - page % m_showing;
    changed();
}

void Book::changed()
{
    Q_EMIT placeChanged();
    Q_EMIT bookmarksChanged();
    m_ahead.start();
    m_keep.start();
}

void Book::setPage(int section, int page)
{
    const auto laid = layout(section);
    page = std::clamp(page, 0, laid->pageCount() - 1);
    m_section = section;
    m_page = page - page % m_showing;
    m_at = laid->pageStart(m_page);
    m_selectFrom = m_selectTo = 0;
    changed();
    Q_EMIT marksChanged();
}

void Book::show(Place place)
{
    if (!m_book || m_width <= 0 || place.section < 0 || place.section >= m_book->sections.size()) {
        return;
    }
    setPage(place.section, layout(place.section)->pageOf(place.at));
    m_at = std::max(m_at, std::min(place.at, lastAt()));
}

int Book::lastAt() const
{
    const auto laid = layout(m_section);
    return laid->pageEnd(std::min(m_page + m_showing, laid->pageCount()) - 1) - 1;
}

int Book::section() const
{
    return m_section;
}

int Book::page() const
{
    return m_page;
}

int Book::pageCount() const
{
    return m_book && m_width > 0 ? layout(m_section)->pageCount() : 0;
}

bool Book::atStart() const
{
    return m_section == 0 && m_page == 0;
}

bool Book::atEnd() const
{
    return m_book && m_width > 0 && m_section == m_book->sections.size() - 1 && m_page + m_showing >= pageCount();
}

qint64 Book::before(int section) const
{
    qint64 out = 0;
    for (int i = 0; i < section; ++i) {
        out += m_book->sections.at(i).length;
    }
    return out;
}

qint64 Book::absolute(const Place &place) const
{
    return before(place.section) + place.at;
}

double Book::fraction() const
{
    if (!m_book || m_width <= 0) {
        return 0;
    }
    if (atEnd()) {
        return 1;
    }
    return double(absolute({m_section, layout(m_section)->pageStart(m_page)})) / double(std::max<qint64>(1, m_book->length()));
}

Book::Place Book::placeOf(double fraction) const
{
    qint64 at = qint64(std::clamp(fraction, 0.0, 1.0) * double(m_book->length()));
    for (int i = 0; i < m_book->sections.size(); ++i) {
        const int length = m_book->sections.at(i).length;
        if (at < length || i + 1 == m_book->sections.size()) {
            return {i, int(std::min<qint64>(at, std::max(0, length - 1)))};
        }
        at -= length;
    }
    return {};
}

int Book::entryAt(const Place &place) const
{
    int out = -1;
    for (int i = 0; i < m_book->contents.size(); ++i) {
        const BookEntry &entry = m_book->contents.at(i);
        if (entry.section < place.section || (entry.section == place.section && entry.at <= place.at)) {
            out = i;
        } else {
            break;
        }
    }
    return out;
}

int Book::entry() const
{
    return m_book && m_width > 0 ? entryAt({m_section, layout(m_section)->pageStart(m_page)}) : -1;
}

int Book::minutesLeft() const
{
    if (!m_book || m_width <= 0) {
        return 0;
    }
    const Place here{m_section, layout(m_section)->pageStart(m_page)};
    qint64 end = m_book->length();
    // To the next line of the contents that is as far out as this one.
    const int now = entryAt(here);
    if (now < 0) {
        // The cover and what comes before the first chapter.
        return -1;
    }
    for (int i = now + 1; i < m_book->contents.size(); ++i) {
        const BookEntry &entry = m_book->contents.at(i);
        const qint64 at = absolute({entry.section, entry.at});
        if (entry.level <= m_book->contents.at(now).level && at > absolute(here)) {
            end = at;
            break;
        }
    }
    // 230 words a minute, or for writing without spaces 450 characters.
    const QString language = m_book->language.left(2).toLower();
    const bool characters = language == QLatin1String("zh") || language == QLatin1String("ja") || language == QLatin1String("ko");
    return int(std::ceil(double(end - absolute(here)) / (characters ? 450 : 1300)));
}

void Book::next()
{
    if (!m_book || m_width <= 0 || atEnd()) {
        return;
    }
    if (m_page + m_showing < pageCount()) {
        setPage(m_section, m_page + m_showing);
    } else {
        setPage(m_section + 1, 0);
    }
}

void Book::previous()
{
    if (!m_book || m_width <= 0 || atStart()) {
        return;
    }
    if (m_page > 0) {
        setPage(m_section, m_page - m_showing);
    } else {
        setPage(m_section - 1, layout(m_section - 1)->pageCount() - 1);
    }
}

void Book::toStart()
{
    show(Place{});
}

void Book::toEnd()
{
    if (m_book) {
        const int last = int(m_book->sections.size()) - 1;
        show(Place{last, m_book->sections.at(last).length - 1});
    }
}

void Book::goTo(int section, int at)
{
    m_returns.clear();
    show(Place{section, at});
}

void Book::goToFraction(double fraction)
{
    if (m_book) {
        m_returns.clear();
        show(placeOf(fraction));
    }
}

QString Book::titleAt(double fraction) const
{
    if (!m_book) {
        return {};
    }
    const int line = entryAt(placeOf(fraction));
    return line < 0 ? QString() : m_book->contents.at(line).title;
}

QString Book::follow(const QString &link)
{
    if (!m_book) {
        return {};
    }
    const QString scheme = link.section(QLatin1Char(':'), 0, 0).toLower();
    if (scheme == QLatin1String("http") || scheme == QLatin1String("https") || scheme == QLatin1String("mailto")) {
        return link;
    }
    const auto [section, at] = m_book->place(link);
    if (section >= 0) {
        const Place from{m_section, m_at};
        show(Place{section, at});
        m_returns << from;
        Q_EMIT placeChanged();
    }
    return {};
}

bool Book::canReturn() const
{
    return !m_returns.isEmpty();
}

void Book::goBack()
{
    if (!m_returns.isEmpty()) {
        show(m_returns.takeLast());
    }
}

bool Book::bookmarked() const
{
    if (!m_book || m_width <= 0) {
        return false;
    }
    const int from = layout(m_section)->pageStart(m_page);
    const int to = lastAt();
    return std::any_of(m_bookmarks.begin(), m_bookmarks.end(), [&](const Place &p) {
        return p.section == m_section && p.at >= from && p.at <= to;
    });
}

QVariantList Book::bookmarks() const
{
    QVariantList out;
    if (!m_book) {
        return out;
    }
    for (const Place &place : m_bookmarks) {
        const BookSection &section = m_book->sections.at(place.section);
        QString words;
        for (const BookBlock &block : section.blocks) {
            if (block.at + block.text.size() > place.at) {
                words = block.text.mid(std::max(0, place.at - block.at), 160).remove(QChar::ObjectReplacementCharacter).simplified();
                if (!words.isEmpty()) {
                    break;
                }
            }
        }
        const int line = entryAt(place);
        out << QVariantMap{{QStringLiteral("section"), place.section},
                           {QStringLiteral("at"), place.at},
                           {QStringLiteral("text"), words},
                           {QStringLiteral("title"), line < 0 ? QString() : m_book->contents.at(line).title}};
    }
    return out;
}

void Book::toggleBookmark()
{
    if (!m_book || m_width <= 0) {
        return;
    }
    const int from = layout(m_section)->pageStart(m_page);
    const int to = lastAt();
    const qsizetype taken = m_bookmarks.removeIf([&](const Place &p) {
        return p.section == m_section && p.at >= from && p.at <= to;
    });
    if (taken == 0) {
        m_bookmarks << Place{m_section, from};
        std::sort(m_bookmarks.begin(), m_bookmarks.end(), [](const Place &a, const Place &b) {
            return a.section != b.section ? a.section < b.section : a.at < b.at;
        });
    }
    remember();
    Q_EMIT bookmarksChanged();
}

void Book::removeBookmark(int index)
{
    if (index >= 0 && index < m_bookmarks.size()) {
        m_bookmarks.removeAt(index);
        remember();
        Q_EMIT bookmarksChanged();
    }
}

void Book::remember()
{
    if (!m_book || m_width <= 0) {
        return;
    }
    QVariantList marks;
    for (const Place &place : std::as_const(m_bookmarks)) {
        marks << QStringLiteral("%1:%2").arg(place.section).arg(place.at);
    }
    const int line = entry();
    History::instance()->note(m_path,
                              {{QStringLiteral("section"), m_section},
                               {QStringLiteral("at"), m_at},
                               {QStringLiteral("fraction"), fraction()},
                               {QStringLiteral("chapter"), line < 0 ? QString() : m_book->contents.at(line).title},
                               {QStringLiteral("bookmarks"), marks}});
}

void Book::find(const QString &text)
{
    m_hits.clear();
    m_hit = -1;
    const QString wanted = folded(text.trimmed());
    if (m_book && !wanted.isEmpty()) {
        for (int s = 0; s < m_book->sections.size(); ++s) {
            for (const BookBlock &block : std::as_const(m_book->sections.at(s).blocks)) {
                const QString words = folded(block.text);
                for (qsizetype at = words.indexOf(wanted); at >= 0; at = words.indexOf(wanted, at + wanted.size())) {
                    m_hits.append({s, block.at + int(at), int(wanted.size())});
                }
            }
        }
        // The first from this page on.
        const int from = m_width > 0 ? layout(m_section)->pageStart(m_page) : 0;
        for (int i = 0; i < m_hits.size() && m_hit < 0; ++i) {
            if (m_hits.at(i).section > m_section || (m_hits.at(i).section == m_section && m_hits.at(i).at >= from)) {
                m_hit = i;
            }
        }
        if (m_hit < 0 && !m_hits.isEmpty()) {
            m_hit = 0;
        }
        if (m_hit >= 0) {
            show(Place{m_hits.at(m_hit).section, m_hits.at(m_hit).at});
        }
    }
    Q_EMIT hitsChanged();
    Q_EMIT marksChanged();
}

void Book::stepHit(int step)
{
    if (m_hits.isEmpty()) {
        return;
    }
    m_hit = int((m_hit + step + m_hits.size()) % m_hits.size());
    show(Place{m_hits.at(m_hit).section, m_hits.at(m_hit).at});
    Q_EMIT hitsChanged();
    Q_EMIT marksChanged();
}

int Book::hitCount() const
{
    return int(m_hits.size());
}

int Book::hit() const
{
    return m_hit;
}

int Book::placeAt(int column, const QPointF &point) const
{
    if (!m_book || m_width <= 0 || m_page + column >= pageCount()) {
        return m_book && m_width > 0 ? m_book->sections.at(m_section).length - 1 : -1;
    }
    return layout(m_section)->at(m_page + column, point);
}

QString Book::linkAt(int column, const QPointF &point) const
{
    if (!m_book || m_width <= 0 || m_page + column >= pageCount()) {
        return {};
    }
    const int at = layout(m_section)->at(m_page + column, point, true);
    if (at < 0) {
        return {};
    }
    for (const BookBlock &block : std::as_const(m_book->sections.at(m_section).blocks)) {
        if (at >= block.at && at <= block.at + block.text.size()) {
            int from = block.at;
            for (const BookRun &run : block.runs) {
                // A click falls between two letters, so just past the last
                // one still counts.
                if (!run.link.isEmpty() && at >= from && at <= from + run.text.size()) {
                    return run.link;
                }
                from += int(run.text.size());
            }
            return {};
        }
    }
    return {};
}

void Book::select(int from, int to)
{
    if (from > to) {
        std::swap(from, to);
    }
    if (from != m_selectFrom || to != m_selectTo) {
        m_selectFrom = from;
        m_selectTo = to;
        Q_EMIT marksChanged();
    }
}

void Book::selectWord(int at)
{
    if (!m_book || at < 0) {
        return;
    }
    const QString text = m_book->sections.at(m_section).text();
    QTextBoundaryFinder words(QTextBoundaryFinder::Word, text);
    words.setPosition(std::min<qsizetype>(at + 1, text.size()));
    const qsizetype from = words.toPreviousBoundary();
    const qsizetype to = words.toNextBoundary();
    if (from >= 0 && to > from) {
        select(int(from), int(to));
    }
}

void Book::clearSelection()
{
    select(0, 0);
}

QString Book::selectedText() const
{
    if (!m_book || m_selectTo <= m_selectFrom) {
        return {};
    }
    QString out = m_book->sections.at(m_section).text().mid(m_selectFrom, m_selectTo - m_selectFrom);
    out.replace(QChar::LineSeparator, QLatin1Char('\n'));
    return out.remove(QChar::ObjectReplacementCharacter).remove(QChar::SoftHyphen).trimmed();
}

void Book::copy() const
{
    const QString text = selectedText();
    if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
    }
}

QVariantMap Book::readingStart() const
{
    const bool chosen = m_selectTo > m_selectFrom;
    return {{QStringLiteral("section"), m_section},
            {QStringLiteral("from"), chosen ? m_selectFrom : m_book && m_width > 0 ? layout(m_section)->pageStart(m_page) : 0},
            {QStringLiteral("to"), chosen ? m_selectTo : -1}};
}

void Book::showReading(int section, int from, int to)
{
    m_readSection = section;
    m_readFrom = from;
    m_readTo = to;
    if (m_book && section >= 0 && m_width > 0 && (section != m_section || from < layout(m_section)->pageStart(m_page) || from > lastAt())) {
        show(Place{section, from});
    }
    Q_EMIT marksChanged();
}

int Book::readingParts() const
{
    return m_book ? int(m_book->sections.size()) : 0;
}

QVariantList Book::readingPieces(int part, int first, int last)
{
    QVariantList out;
    if (!m_book || part < 0 || part >= m_book->sections.size()) {
        return out;
    }
    int paragraph = 0;
    for (const BookBlock &block : std::as_const(m_book->sections.at(part).blocks)) {
        const int from = std::max(first, block.at) - block.at;
        const int to = (last < 0 ? int(block.text.size()) : std::min(last - block.at, int(block.text.size())));
        if (from >= to || block.kind == BookBlock::Rule) {
            continue;
        }
        bool any = false;
        int start = from;
        // A long paragraph a few sentences at a time, so a pause starts
        // again close to where it stopped.
        for (int i = from; i < to; ++i) {
            const bool ends = i + 1 == to;
            const bool sentence = i - start >= 320 && to - i > 120 && QStringLiteral(".!?…").contains(block.text.at(i)) && block.text.at(i + 1).isSpace();
            if (!ends && !sentence) {
                continue;
            }
            QString words = block.text.mid(start, i + 1 - start);
            words.remove(QChar::ObjectReplacementCharacter);
            words.remove(QChar::SoftHyphen);
            if (std::any_of(words.begin(), words.end(), [](QChar c) { return c.isLetterOrNumber(); })) {
                out << QVariantMap{{QStringLiteral("text"), words.simplified()},
                                   {QStringLiteral("paragraph"), paragraph},
                                   {QStringLiteral("from"), block.at + start},
                                   {QStringLiteral("to"), block.at + i + 1}};
                any = true;
            }
            start = i + 1;
        }
        paragraph += any;
    }
    return out;
}

QString Book::readingFile() const
{
    return m_path;
}

QString Book::readingLanguage() const
{
    return m_book ? m_book->language : QString();
}

void Book::paint(QPainter *painter, int column)
{
    if (!m_book || m_width <= 0) {
        return;
    }
    const auto laid = layout(m_section);
    const bool dark = m_paper == QLatin1String("dark");
    QList<BookMark> marks;
    for (int i = 0; i < m_hits.size(); ++i) {
        const Hit &hit = m_hits.at(i);
        if (hit.section == m_section) {
            const QColor colour = i == m_hit ? QColor(255, 150, 40, dark ? 150 : 170) : QColor(255, 213, 79, dark ? 80 : 130);
            marks.append({hit.at, hit.at + hit.length, colour});
        }
    }
    if (m_readSection == m_section) {
        marks.append({m_readFrom, m_readTo, QColor(76, 141, 255, dark ? 70 : 55)});
    }
    if (m_selectTo > m_selectFrom) {
        marks.append({m_selectFrom, m_selectTo, QColor(76, 141, 255, 95)});
    }
    laid->paint(painter, m_page + column, inkColour(), dark, marks);
}

BookPage::BookPage(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    Book *book = Book::instance();
    const auto again = [this]() {
        update();
    };
    connect(book, &Book::placeChanged, this, again);
    connect(book, &Book::settingChanged, this, again);
    connect(book, &Book::marksChanged, this, again);
    connect(this, &BookPage::columnChanged, this, again);
}

void BookPage::paint(QPainter *painter)
{
    // The item is wider than the page by the room markers hang in.
    painter->translate((width() - Book::instance()->pageWidth()) / 2, 0);
    Book::instance()->paint(painter, m_column);
}
