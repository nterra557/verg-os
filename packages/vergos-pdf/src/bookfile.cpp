#include "bookfile.h"

#include "bookhtml.h"
#include "packed.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QLocale>
#include <QMap>
#include <QPainter>
#include <QSvgRenderer>
#include <QXmlStreamReader>

#include <mobi.h>

#include <algorithm>

namespace
{
QString tr(const char *text)
{
    return QCoreApplication::translate("BookFile", text);
}

QString unreadable()
{
    return tr(QT_TRANSLATE_NOOP("BookFile", "This book is damaged, or isn't a kind Reader knows."));
}

QString protectedBook()
{
    return tr(QT_TRANSLATE_NOOP("BookFile", "This book is copy protected, so it only opens in the shop's own app."));
}

struct Item {
    QString file;
    QString type;
    QString properties;
};

// What an EPUB's package file says.
struct Package {
    QString title;
    QString author;
    QString language;
    bool rightToLeft = false;
    QMap<QString, Item> items;
    QStringList spine;
    QString contents;
    QString cover;
};

Package readPackage(const QByteArray &opf, const QString &file)
{
    Package out;
    QXmlStreamReader xml(BookHtml::decode(opf));
    QString coverId;
    QString ncx;
    QStringList authors;
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement) {
            continue;
        }
        const auto name = xml.name();
        const QXmlStreamAttributes a = xml.attributes();
        if (name == u"title" && out.title.isEmpty()) {
            out.title = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
        } else if (name == u"creator") {
            const QString author = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
            if (!author.isEmpty() && !authors.contains(author)) {
                authors << author;
            }
        } else if (name == u"language" && out.language.isEmpty()) {
            out.language = xml.readElementText().trimmed();
        } else if (name == u"meta" && a.value(u"name") == u"cover") {
            coverId = a.value(u"content").toString();
        } else if (name == u"item") {
            const Item item{BookHtml::resolve(file, a.value(u"href").toString()), a.value(u"media-type").toString(), a.value(u"properties").toString()};
            out.items.insert(a.value(u"id").toString(), item);
            if (item.properties.split(QLatin1Char(' ')).contains(QLatin1String("nav"))) {
                out.contents = item.file;
            }
            if (item.properties.split(QLatin1Char(' ')).contains(QLatin1String("cover-image"))) {
                out.cover = item.file;
            }
        } else if (name == u"spine") {
            out.rightToLeft = a.value(u"page-progression-direction") == u"rtl";
            ncx = a.value(u"toc").toString();
        } else if (name == u"itemref") {
            out.spine << a.value(u"idref").toString();
        }
    }
    out.author = QLocale().createSeparatedList(authors);
    if (out.cover.isEmpty() && out.items.contains(coverId)) {
        out.cover = out.items.value(coverId).file;
    }
    if (out.contents.isEmpty()) {
        out.contents = out.items.value(ncx).file;
    }
    if (out.contents.isEmpty()) {
        for (const Item &item : std::as_const(out.items)) {
            if (item.type == QLatin1String("application/x-dtbncx+xml")) {
                out.contents = item.file;
            }
        }
    }
    return out;
}

struct Pointer {
    QString title;
    int level;
    QString link;
};

QList<Pointer> readNcx(const QString &text, const QString &file)
{
    QList<Pointer> out;
    QXmlStreamReader xml(text);
    int level = -1;
    QString title;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            if (xml.name() == u"navPoint") {
                ++level;
                title.clear();
            } else if (xml.name() == u"text" && level >= 0) {
                title = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
            } else if (xml.name() == u"content" && level >= 0) {
                out.append({title, level, BookHtml::resolve(file, xml.attributes().value(u"src").toString())});
            } else if (xml.name() == u"pageList") {
                xml.skipCurrentElement();
            }
        } else if (token == QXmlStreamReader::EndElement && xml.name() == u"navPoint") {
            --level;
        }
    }
    return out;
}

QList<Pointer> readNav(const QString &text, const QString &file)
{
    QList<Pointer> out;
    // The page is XHTML, so it is read as such; a named space or dash in it
    // would stop the reader, and those are the ones books use.
    QString tidy = text;
    tidy.replace(QStringLiteral("&nbsp;"), QStringLiteral("\u00a0"));
    tidy.replace(QStringLiteral("&mdash;"), QStringLiteral("\u2014"));
    tidy.replace(QStringLiteral("&ndash;"), QStringLiteral("\u2013"));
    tidy.replace(QStringLiteral("&rsquo;"), QStringLiteral("\u2019"));
    tidy.replace(QStringLiteral("&hellip;"), QStringLiteral("\u2026"));
    QXmlStreamReader xml(tidy);
    int level = -1;
    bool wanted = false;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            if (xml.name() == u"nav") {
                const QXmlStreamAttributes attributes = xml.attributes();
                const QString type = attributes.value(u"http://www.idpf.org/2007/ops", u"type").toString();
                wanted = type.isEmpty() ? out.isEmpty() : type.contains(QLatin1String("toc"));
                level = -1;
            } else if (wanted && xml.name() == u"ol") {
                ++level;
            } else if (wanted && xml.name() == u"a" && level >= 0) {
                const QString link = xml.attributes().value(u"href").toString();
                const QString title = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
                out.append({title, level, BookHtml::resolve(file, link)});
            }
        } else if (token == QXmlStreamReader::EndElement) {
            if (xml.name() == u"nav") {
                wanted = false;
            } else if (wanted && xml.name() == u"ol") {
                --level;
            }
        }
    }
    return out;
}

// Some books are a single page hundreds of thousands of letters long. Laid
// out in one go that is a wait at every change of size, so it is cut where a
// chapter or a paragraph starts.
constexpr int longSection = 120000;

void addSection(BookData &book, BookSection &&section)
{
    // Anything with nothing to show would be an empty page.
    if (section.blocks.isEmpty()) {
        if (!book.sections.isEmpty()) {
            // Links to it still lead somewhere.
            BookSection &before = book.sections.last();
            before.anchors.insert(QStringLiteral("file:") + section.file, std::max(0, before.length - 1));
        }
        return;
    }
    const bool long_ = section.length > longSection;
    QList<qsizetype> cuts{0};
    int from = 0;
    for (qsizetype i = 1; i < section.blocks.size(); ++i) {
        const BookBlock &block = section.blocks.at(i);
        const bool chapter = block.newPage || (long_ && block.kind == BookBlock::Heading && block.level <= 2);
        const bool tooLong = block.at - from > longSection;
        if (block.table < 0 && ((chapter && block.at - from > 200) || tooLong)) {
            cuts << i;
            from = block.at;
        }
    }
    cuts << section.blocks.size();
    for (qsizetype c = 0; c + 1 < cuts.size(); ++c) {
        BookSection part;
        part.file = section.file;
        part.blocks = section.blocks.mid(cuts.at(c), cuts.at(c + 1) - cuts.at(c));
        const int start = part.blocks.constFirst().at;
        part.blocks.first().newPage = false;
        BookHtml::settle(part);
        for (auto it = section.anchors.constBegin(); it != section.anchors.constEnd(); ++it) {
            const bool last = c + 2 == cuts.size();
            if (it.value() >= start && (it.value() < start + part.length || last)) {
                part.anchors.insert(it.key(), it.value() - start);
            }
        }
        book.sections << part;
    }
}

// A book with no list of its own gets one from its headings.
void contentsFromHeadings(BookData &book)
{
    int top = 7;
    for (const BookSection &section : std::as_const(book.sections)) {
        for (const BookBlock &block : section.blocks) {
            if (block.kind == BookBlock::Heading) {
                top = std::min(top, block.level);
            }
        }
    }
    for (int s = 0; s < book.sections.size(); ++s) {
        for (const BookBlock &block : std::as_const(book.sections.at(s).blocks)) {
            const QString title = QString(block.text).remove(QChar::ObjectReplacementCharacter).simplified();
            if (block.kind == BookBlock::Heading && block.level <= top + 1 && !title.isEmpty()) {
                book.contents.append({title.left(200), block.level - top, s, block.at});
            }
        }
    }
}

using Files = std::function<QByteArray(const QString &)>;

void readParts(BookData &book, const Package &package, const Files &file)
{
    auto drawings = std::make_shared<QHash<QString, QByteArray>>();
    QHash<QString, std::shared_ptr<BookStyles>> styles;
    QStringList spine = package.spine;
    if (spine.isEmpty()) {
        for (auto it = package.items.constBegin(); it != package.items.constEnd(); ++it) {
            if (it->type.contains(QLatin1String("html"))) {
                spine << it.key();
            }
        }
    }
    for (const QString &id : std::as_const(spine)) {
        const Item item = package.items.value(id);
        if (item.file.isEmpty()) {
            continue;
        }
        const QByteArray bytes = file(item.file);
        if (bytes.isEmpty()) {
            continue;
        }
        if (item.type.startsWith(QLatin1String("image/"))) {
            const QString page = QStringLiteral("<img src=\"/%1\"/>").arg(item.file.toHtmlEscaped());
            addSection(book, BookHtml::read(page, item.file, BookStyles(), drawings.get()));
            continue;
        }
        const QString html = BookHtml::decode(bytes);
        QString own;
        const QStringList sheets = BookHtml::sheets(html, item.file, &own);
        const QString key = sheets.join(QLatin1Char('\n')) + QLatin1Char('\n') + own;
        std::shared_ptr<BookStyles> &style = styles[key];
        if (!style) {
            style = std::make_shared<BookStyles>();
            for (const QString &sheet : sheets) {
                style->add(BookHtml::decode(file(sheet)));
            }
            style->add(own);
        }
        addSection(book, BookHtml::read(html, item.file, *style, drawings.get()));
    }
    if (!package.contents.isEmpty()) {
        const QString text = BookHtml::decode(file(package.contents));
        const bool ncx = package.contents.endsWith(QLatin1String(".ncx"), Qt::CaseInsensitive) || text.contains(QLatin1String("<navMap"));
        for (const Pointer &pointer : ncx ? readNcx(text, package.contents) : readNav(text, package.contents)) {
            const auto [section, at] = book.place(pointer.link);
            if (section >= 0 && !pointer.title.isEmpty()) {
                book.contents.append({pointer.title, pointer.level, section, at});
            }
        }
    }
    if (book.contents.isEmpty()) {
        contentsFromHeadings(book);
    }
    book.picture = [drawings, file](const QString &name) {
        return drawings->contains(name) ? drawings->value(name) : file(name);
    };
}

void take(BookData &book, const Package &package)
{
    book.title = package.title;
    book.author = package.author;
    book.language = package.language;
    book.cover = package.cover;
    const QString language = package.language.section(QLatin1Char('-'), 0, 0).toLower();
    book.rightToLeft = package.rightToLeft || language == QLatin1String("ar") || language == QLatin1String("he") || language == QLatin1String("fa")
        || language == QLatin1String("ur");
}

QString packageOf(const QByteArray &container)
{
    QXmlStreamReader xml(container);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == u"rootfile") {
            return xml.attributes().value(u"full-path").toString();
        }
    }
    return {};
}

const QString containerFile = QStringLiteral("META-INF/container.xml");
const QString encryptionFile = QStringLiteral("META-INF/encryption.xml");

// Shops lock the words themselves. Lettering that is only scrambled doesn't
// matter here, as Reader uses its own.
bool isLocked(const QByteArray &encryption)
{
    QXmlStreamReader xml(encryption);
    QString method;
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement) {
            continue;
        }
        if (xml.name() == u"EncryptionMethod") {
            method = xml.attributes().value(u"Algorithm").toString();
        } else if (xml.name() == u"CipherReference" && !method.contains(QLatin1String("obfuscation")) && !method.contains(QLatin1String("ns.adobe.com/pdf/enc"))) {
            return true;
        }
    }
    return false;
}

bool isText(const QString &name)
{
    static const QStringList endings{QStringLiteral("html"), QStringLiteral("htm"), QStringLiteral("xhtml"), QStringLiteral("xml"),
                                     QStringLiteral("css"),  QStringLiteral("opf"), QStringLiteral("ncx")};
    return endings.contains(QFileInfo(name).suffix().toLower());
}

void readEpub(const QString &path, BookData &book)
{
    // Every page in one pass; pictures wait until they are looked at.
    auto files = std::make_shared<QHash<QString, QByteArray>>(Packed::readAll(path, isText));
    if (isLocked(files->value(encryptionFile))) {
        book.error = protectedBook();
        return;
    }
    const QString opf = packageOf(files->value(containerFile));
    const Files file = [files, path](const QString &name) {
        const auto found = files->constFind(name);
        return found != files->constEnd() ? *found : Packed::read(path, name);
    };
    const QByteArray bytes = opf.isEmpty() ? QByteArray() : file(opf);
    if (bytes.isEmpty()) {
        book.error = unreadable();
        return;
    }
    const Package package = readPackage(bytes, opf);
    take(book, package);
    readParts(book, package, file);
    // Only the pictures are asked for from here on.
    files->clear();
}

QByteArray fictionBytes(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    if (file.peek(2) == "PK") {
        const auto inside = Packed::readAll(path, [](const QString &name) {
            return name.endsWith(QLatin1String(".fb2"), Qt::CaseInsensitive);
        });
        return inside.isEmpty() ? QByteArray() : *inside.constBegin();
    }
    return file.size() > Packed::largestFile ? QByteArray() : file.readAll();
}

struct Fiction {
    QString title;
    QStringList authors;
    QString language;
    QString cover;
    QStringList pages;
    QHash<QString, QByteArray> pictures;
};

QString href(const QXmlStreamAttributes &attributes)
{
    for (const QXmlStreamAttribute &a : attributes) {
        if (a.name() == u"href") {
            return a.value().toString();
        }
    }
    return {};
}

// FB2 is XML with words of its own, put here into the HTML it matches. One
// page for each part at the top of the book.
Fiction readFiction(const QByteArray &bytes, bool all)
{
    Fiction out;
    QXmlStreamReader xml(BookHtml::decode(bytes));
    QStringList path;
    QString page;
    int depth = 0;
    int parts = 0;
    static const QHash<QString, QString> same{
        {QStringLiteral("p"), QStringLiteral("p")},           {QStringLiteral("emphasis"), QStringLiteral("em")}, {QStringLiteral("strong"), QStringLiteral("strong")},
        {QStringLiteral("cite"), QStringLiteral("blockquote")}, {QStringLiteral("epigraph"), QStringLiteral("blockquote")},
        {QStringLiteral("poem"), QStringLiteral("blockquote")}, {QStringLiteral("stanza"), QStringLiteral("div")}, {QStringLiteral("v"), QStringLiteral("div")},
        {QStringLiteral("text-author"), QStringLiteral("div")}, {QStringLiteral("code"), QStringLiteral("code")},
        {QStringLiteral("strikethrough"), QStringLiteral("s")}, {QStringLiteral("sup"), QStringLiteral("sup")}, {QStringLiteral("sub"), QStringLiteral("sub")},
        {QStringLiteral("table"), QStringLiteral("table")},   {QStringLiteral("tr"), QStringLiteral("tr")},       {QStringLiteral("td"), QStringLiteral("td")},
        {QStringLiteral("th"), QStringLiteral("th")},         {QStringLiteral("annotation"), QStringLiteral("div")},
    };
    const auto finish = [&]() {
        if (!page.trimmed().isEmpty()) {
            out.pages << page;
        }
        page.clear();
    };
    bool body = false;
    bool heading = false;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::Characters && body) {
            page += xml.text().toString().toHtmlEscaped();
            continue;
        }
        if (token != QXmlStreamReader::StartElement && token != QXmlStreamReader::EndElement) {
            continue;
        }
        const QString name = xml.name().toString();
        const bool start = token == QXmlStreamReader::StartElement;
        if (start) {
            path << name;
        }
        const bool info = path.contains(QLatin1String("title-info")) && !path.contains(QLatin1String("src-title-info"));
        if (start && info && !body) {
            if (name == QLatin1String("book-title")) {
                out.title = xml.readElementText().simplified();
                path.removeLast();
            } else if (name == QLatin1String("lang")) {
                out.language = xml.readElementText().simplified();
                path.removeLast();
            } else if (name == QLatin1String("author")) {
                QStringList names;
                while (xml.readNextStartElement()) {
                    const QString part = xml.name().toString();
                    const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
                    if (part.endsWith(QLatin1String("-name")) && !text.isEmpty()) {
                        names << text;
                    }
                }
                path.removeLast();
                if (!names.isEmpty()) {
                    out.authors << names.join(QLatin1Char(' '));
                }
            } else if (name == QLatin1String("image") && path.contains(QLatin1String("coverpage"))) {
                out.cover = href(xml.attributes()).mid(1);
            }
        } else if (name == QLatin1String("body")) {
            if (start && !all) {
                // The cover comes after the words.
                xml.skipCurrentElement();
                path.removeLast();
                continue;
            }
            finish();
            body = start;
            depth = 0;
        } else if (start && name == QLatin1String("binary")) {
            const QString id = xml.attributes().value(u"id").toString();
            const QByteArray data = xml.readElementText().toLatin1();
            path.removeLast();
            if (all || id == out.cover) {
                out.pictures.insert(id, QByteArray::fromBase64(data));
            }
            continue;
        } else if (body) {
            const QString id = xml.attributes().value(u"id").toString().toHtmlEscaped();
            const QString named = id.isEmpty() ? QString() : QStringLiteral(" id=\"%1\"").arg(id);
            if (name == QLatin1String("section")) {
                if (start) {
                    if (depth == 0) {
                        finish();
                        ++parts;
                    }
                    ++depth;
                    page += QStringLiteral("<div%1>").arg(named);
                } else {
                    page += QStringLiteral("</div>");
                    --depth;
                }
            } else if (name == QLatin1String("title")) {
                heading = start;
                const int level = std::clamp(depth + 1, 1, 6);
                page += start ? QStringLiteral("<h%1%2>").arg(level).arg(named) : QStringLiteral("</h%1>").arg(level);
            } else if (heading && name == QLatin1String("p")) {
                // The lines of one heading, kept as one.
                page += start ? QString() : QStringLiteral("<br/>");
            } else if (name == QLatin1String("subtitle")) {
                page += start ? QStringLiteral("<h5%1 align=\"center\">").arg(named) : QStringLiteral("</h5>");
            } else if (name == QLatin1String("empty-line")) {
                page += start ? QStringLiteral("<p>&nbsp;</p>") : QString();
            } else if (name == QLatin1String("image")) {
                if (start) {
                    page += QStringLiteral("<img src=\"/%1\"/>").arg(href(xml.attributes()).mid(1).toHtmlEscaped());
                }
            } else if (name == QLatin1String("a")) {
                if (start) {
                    const QString to = href(xml.attributes()).toHtmlEscaped();
                    page += xml.attributes().value(u"type") == u"note" ? QStringLiteral("<a href=\"%1\"><sup>").arg(to) : QStringLiteral("<a href=\"%1\">").arg(to);
                    path.last() = xml.attributes().value(u"type") == u"note" ? QStringLiteral("a:note") : name;
                } else {
                    page += path.constLast() == QLatin1String("a:note") ? QStringLiteral("</sup></a>") : QStringLiteral("</a>");
                }
            } else if (same.contains(name)) {
                page += start ? QStringLiteral("<%1%2>").arg(same.value(name), named) : QStringLiteral("</%1>").arg(same.value(name));
            }
        }
        if (!start && !path.isEmpty()) {
            path.removeLast();
        }
    }
    return out;
}

void readFb2(const QString &path, BookData &book)
{
    const Fiction fiction = readFiction(fictionBytes(path), true);
    if (fiction.pages.isEmpty()) {
        book.error = unreadable();
        return;
    }
    book.title = fiction.title;
    book.author = QLocale().createSeparatedList(fiction.authors);
    book.language = fiction.language;
    book.cover = fiction.cover;
    const BookStyles styles;
    // Notes are named without a page, so every page answers to one name.
    for (const QString &page : fiction.pages) {
        addSection(book, BookHtml::read(page, QStringLiteral("book"), styles, nullptr));
    }
    contentsFromHeadings(book);
    book.picture = [pictures = fiction.pictures](const QString &name) {
        return pictures.value(name);
    };
}

struct MobiFree {
    void operator()(MOBIData *m) const
    {
        mobi_free(m);
    }
    void operator()(MOBIRawml *m) const
    {
        mobi_free_rawml(m);
    }
};

QString mobiText(char *text)
{
    const QString out = BookHtml::plain(QString::fromUtf8(text));
    free(text);
    return out;
}

void readMobi(const QString &path, BookData &book)
{
    const std::unique_ptr<MOBIData, MobiFree> m(mobi_init());
    if (!m || mobi_load_filename(m.get(), QFile::encodeName(path).constData()) != MOBI_SUCCESS) {
        book.error = unreadable();
        return;
    }
    if (mobi_is_encrypted(m.get())) {
        book.error = protectedBook();
        return;
    }
    const std::unique_ptr<MOBIRawml, MobiFree> raw(mobi_init_rawml(m.get()));
    if (!raw || mobi_parse_rawml(raw.get(), m.get()) != MOBI_SUCCESS) {
        book.error = unreadable();
        return;
    }
    // libmobi puts a Kindle book back into the parts it was made from, and
    // names them to match the links inside.
    auto files = std::make_shared<QHash<QString, QByteArray>>();
    QString opf;
    const auto add = [&](const MOBIPart *part, const QString &kind) {
        for (; part; part = part->next) {
            if (!part->data || part->size == 0) {
                continue;
            }
            const QByteArray data(reinterpret_cast<const char *>(part->data), qsizetype(part->size));
            const QString ending = QString::fromLatin1(mobi_get_filemeta_by_type(part->type).extension);
            const QString name = QStringLiteral("%1%2.%3").arg(kind).arg(part->uid, 5, 10, QLatin1Char('0')).arg(ending);
            if (part->type == T_OPF) {
                opf = name;
            }
            files->insert(name, data);
        }
    };
    add(raw->markup, QStringLiteral("part"));
    // The first is the book's words again, unsorted.
    add(raw->flow ? raw->flow->next : nullptr, QStringLiteral("flow"));
    add(raw->resources, QStringLiteral("resource"));
    const Files file = [files](const QString &name) {
        return files->value(name);
    };
    Package package = readPackage(files->value(opf), opf);
    if (package.spine.isEmpty()) {
        QStringList names = files->keys();
        names.sort();
        for (const QString &name : std::as_const(names)) {
            if (name.startsWith(QLatin1String("part"))) {
                package.items.insert(name, {name, QStringLiteral("application/xhtml+xml"), {}});
                package.spine << name;
            }
        }
    }
    take(book, package);
    if (book.title.isEmpty()) {
        book.title = mobiText(mobi_meta_get_title(m.get()));
    }
    if (book.author.isEmpty()) {
        book.author = mobiText(mobi_meta_get_author(m.get()));
    }
    readParts(book, package, file);
}

QString ending(const QString &path)
{
    const QString name = QFileInfo(path).fileName().toLower();
    if (name.endsWith(QLatin1String(".fb2.zip")) || name.endsWith(QLatin1String(".fbz"))) {
        return QStringLiteral("fb2");
    }
    const QString suffix = QFileInfo(name).suffix();
    return suffix == QLatin1String("prc") || suffix == QLatin1String("azw") || suffix == QLatin1String("azw3") ? QStringLiteral("mobi") : suffix;
}
}

std::pair<int, int> BookData::place(const QString &link) const
{
    const qsizetype hash = link.indexOf(QLatin1Char('#'));
    const QString file = hash < 0 ? link : link.left(hash);
    const QString part = hash < 0 ? QString() : link.mid(hash + 1);
    std::pair<int, int> start{-1, 0};
    for (int i = 0; i < sections.size(); ++i) {
        const BookSection &section = sections.at(i);
        if (section.file == file) {
            if (part.isEmpty()) {
                return {i, 0};
            }
            const auto at = section.anchors.constFind(part);
            if (at != section.anchors.constEnd()) {
                return {i, *at};
            }
            if (start.first < 0) {
                start = {i, 0};
            }
        } else if (const auto gone = section.anchors.constFind(QStringLiteral("file:") + file); gone != section.anchors.constEnd() && start.first < 0) {
            // A page that had nothing on it.
            start = i + 1 < sections.size() ? std::pair{i + 1, 0} : std::pair{i, *gone};
        }
    }
    return start;
}

qint64 BookData::length() const
{
    qint64 out = 0;
    for (const BookSection &section : sections) {
        out += section.length;
    }
    return out;
}

bool BookFile::isBook(const QString &path)
{
    const QString kind = ending(path);
    return kind == QLatin1String("epub") || kind == QLatin1String("fb2") || kind == QLatin1String("mobi");
}

std::shared_ptr<BookData> BookFile::read(const QString &path)
{
    auto book = std::make_shared<BookData>();
    const QString kind = ending(path);
    if (!QFileInfo::exists(path)) {
        book->error = tr(QT_TRANSLATE_NOOP("BookFile", "The file couldn't be found."));
        return book;
    }
    if (kind == QLatin1String("fb2")) {
        readFb2(path, *book);
    } else if (kind == QLatin1String("mobi")) {
        readMobi(path, *book);
    } else {
        readEpub(path, *book);
    }
    if (book->error.isEmpty() && book->sections.isEmpty()) {
        book->error = unreadable();
    }
    if (book->title.isEmpty()) {
        book->title = QFileInfo(path).completeBaseName();
    }
    if (book->picture) {
        // A cover is often a photo inside a drawing, which Qt's drawings
        // leave blank, so the photo is used by itself.
        book->picture = [inner = book->picture](const QString &name) {
            const QByteArray bytes = inner(name);
            if (!name.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
                return bytes;
            }
            static const QRegularExpression photo(QStringLiteral("<(?:\\w+:)?image[^>]*?href\\s*=\\s*[\"'](?!data:)([^\"']+)"), QRegularExpression::CaseInsensitiveOption);
            const QRegularExpressionMatch match = photo.match(QString::fromUtf8(bytes));
            const QByteArray held = match.hasMatch() ? inner(BookHtml::resolve(name, BookHtml::plain(match.captured(1)))) : QByteArray();
            return held.isEmpty() ? bytes : held;
        };
    }
    return book;
}

BookFile::About BookFile::about(const QString &path)
{
    About out;
    const QString kind = ending(path);
    if (kind == QLatin1String("epub")) {
        const auto files = Packed::readAll(path, [](const QString &name) {
            return name == containerFile || name.endsWith(QLatin1String(".opf"), Qt::CaseInsensitive);
        });
        const QString opf = packageOf(files.value(containerFile));
        if (opf.isEmpty() || !files.contains(opf)) {
            return out;
        }
        const Package package = readPackage(files.value(opf), opf);
        out.title = package.title;
        out.author = package.author;
        out.ok = true;
        if (!package.cover.isEmpty()) {
            out.cover = image(Packed::read(path, package.cover), QSize(600, 900));
        }
    } else if (kind == QLatin1String("fb2")) {
        const Fiction fiction = readFiction(fictionBytes(path), false);
        out.title = fiction.title;
        out.author = QLocale().createSeparatedList(fiction.authors);
        out.ok = !fiction.title.isEmpty();
        out.cover = image(fiction.pictures.value(fiction.cover), QSize(600, 900));
    } else {
        const auto book = read(path);
        out.title = book->title;
        out.author = book->author;
        out.ok = book->error.isEmpty();
        if (out.ok && !book->cover.isEmpty()) {
            out.cover = image(book->picture(book->cover), QSize(600, 900));
        }
    }
    return out;
}

QImage BookFile::image(const QByteArray &bytes, const QSize &within)
{
    if (bytes.isEmpty()) {
        return {};
    }
    const QByteArray start = bytes.left(400).trimmed();
    if (start.startsWith("<svg") || (start.startsWith("<?xml") && bytes.left(2000).contains("<svg"))) {
        QSvgRenderer svg(bytes);
        if (!svg.isValid()) {
            return {};
        }
        QSize size = svg.defaultSize();
        if (size.isEmpty()) {
            size = QSize(400, 400);
        }
        // Drawings are sharp at any size, so twice what they ask for.
        size = (size * 2).boundedTo(size.scaled(within, Qt::KeepAspectRatio));
        QImage out(size, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        QPainter painter(&out);
        svg.render(&painter);
        return out;
    }
    QBuffer buffer;
    buffer.setData(bytes);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.isValid() && (size.width() > within.width() || size.height() > within.height())) {
        reader.setScaledSize(size.scaled(within, Qt::KeepAspectRatio));
    }
    QImage out = reader.read();
    if (!out.isNull() && (out.width() > within.width() || out.height() > within.height())) {
        out = out.scaled(within, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return out;
}
