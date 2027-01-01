// What a book's own pages become, how they are set in pages, and that
// nothing in a book runs or is fetched. The books are written here.

#include "bookfile.h"
#include "bookhtml.h"
#include "booklayout.h"
#include "packed.h"

#include <QBuffer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>

#include <archive.h>
#include <archive_entry.h>

#include <cstdio>

using namespace Qt::StringLiterals;

namespace
{
int failed = 0;
int passed = 0;

void check(const char *what, bool ok, const QString &got = {})
{
    if (ok) {
        ++passed;
        return;
    }
    std::printf("BAD %s %s\n", what, qPrintable(got));
    ++failed;
}

void zip(const QString &path, const QList<std::pair<QString, QByteArray>> &files)
{
    archive *out = archive_write_new();
    archive_write_set_format_zip(out);
    archive_write_open_filename(out, path.toUtf8().constData());
    for (const auto &[name, bytes] : files) {
        archive_entry *entry = archive_entry_new();
        archive_entry_set_pathname_utf8(entry, name.toUtf8().constData());
        archive_entry_set_size(entry, bytes.size());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_write_header(out, entry);
        archive_write_data(out, bytes.constData(), size_t(bytes.size()));
        archive_entry_free(entry);
    }
    archive_write_free(out);
}

BookSection page(const QString &body, const QString &css = {})
{
    BookStyles styles;
    styles.add(css);
    QHash<QString, QByteArray> drawings;
    return BookHtml::read(u"<html><head><title>No</title></head><body>"_s + body + u"</body></html>"_s, u"text/a.html"_s, styles, &drawings);
}

QByteArray png(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(Qt::red);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

void reading()
{
    const BookSection plain = page(u"<h2 id='one'>Title</h2><p>Some <b>bold</b> and <i>slanted</i>&nbsp;words &amp; more.</p><p>Next<br/>line"_s);
    check("three blocks", plain.blocks.size() == 3, QString::number(plain.blocks.size()));
    check("a heading", plain.blocks.at(0).kind == BookBlock::Heading && plain.blocks.at(0).level == 2);
    check("its words", plain.blocks.at(1).text == u"Some bold and slanted\u00a0words & more."_s, plain.blocks.at(1).text);
    check("bold", plain.blocks.at(1).runs.at(1).flags == BookRun::Bold);
    check("a line break", plain.blocks.at(2).text == u"Next\u2028line"_s, plain.blocks.at(2).text);
    check("a named place", plain.anchors.value(u"one"_s, -1) == 0);

    const BookSection bad = page(u"Before<script>document.write('ran')</script><style>p{}</style><iframe src='http://a.example/'>in</iframe>"
                                 "<img src='http://a.example/x.png'/><object data='x'>o</object><form><input value='v'/></form>after"_s);
    check("nothing that runs", !bad.text().contains(u"ran"_s) && !bad.text().contains(u"p{}"_s), bad.text());
    bool fetched = false;
    for (const BookBlock &block : bad.blocks) {
        for (const BookRun &run : block.runs) {
            fetched = fetched || run.image.contains(u"http"_s);
        }
    }
    check("nothing from the internet", !fetched);

    const BookSection table = page(u"<table><tr><th>A</th><th>B</th></tr><tr><td>1</td><td><p>2</p><p>3</p></td></tr></table><p>After</p>"_s);
    QStringList cells;
    for (const BookBlock &block : table.blocks) {
        cells << u"%1:%2,%3"_s.arg(block.text).arg(block.table < 0 ? -1 : block.row).arg(block.table < 0 ? -1 : block.column);
    }
    check("a table's cells", cells == QStringList{u"A:0,0"_s, u"B:0,1"_s, u"1:1,0"_s, u"2:1,1"_s, u"3:1,1"_s, u"After:-1,-1"_s}, cells.join(u' '));

    const BookSection list = page(u"<ol start='3'><li>c<li>d</ol><ul><li>x</li></ul>"_s);
    check("numbers go on from where they start", list.blocks.at(1).marker.startsWith(u'4'), list.blocks.at(1).marker);
    check("a bullet", !list.blocks.at(2).marker.isEmpty());

    const BookSection styled = page(u"<p class='m'>Middle</p><p class='gone'>Hidden</p>"_s, u".m{text-align:center;font-style:italic} .gone{display:none}"_s);
    check("a stylesheet", styled.blocks.at(0).align == BookBlock::Centre && styled.blocks.at(0).runs.at(0).flags == BookRun::Italic);
    check("what it hides", !styled.text().contains(u"Hidden"_s));

    check("names inside a book", BookHtml::resolve(u"text/one.html"_s, u"../images/a%20b.jpg"_s) == u"images/a b.jpg"_s, BookHtml::resolve(u"text/one.html"_s, u"../images/a%20b.jpg"_s));
    check("not out of it", !BookHtml::resolve(u"text/one.html"_s, u"../../../../etc/passwd"_s).contains(u".."_s));
    check("another encoding", BookHtml::decode("<?xml version=\"1.0\" encoding=\"windows-1251\"?>\xcf\xf0\xe8").endsWith(u"При"_s));
    // Unfinished and hostile pages end.
    page(u"<p><b><i><a href='"_s);
    page(u"<div>"_s.repeated(20000) + u"deep"_s);
    page(u"</p></p></table></ul>&#xffffffff;&#0;&bogus;<!--"_s);
    check("broken pages", true);
}

void files(const QString &folder)
{
    const QByteArray container = "<container><rootfiles><rootfile full-path=\"O/c.opf\"/></rootfiles></container>";
    const QByteArray package = "<package xmlns:dc=\"x\"><metadata><dc:title>A &amp; B</dc:title><dc:creator>Some One</dc:creator><dc:language>en</dc:language><meta name=\"cover\" content=\"pic\"/></metadata>"
                               "<manifest><item id=\"a\" href=\"a.xhtml\" media-type=\"application/xhtml+xml\"/><item id=\"b\" href=\"b.xhtml\" media-type=\"application/xhtml+xml\"/>"
                               "<item id=\"pic\" href=\"p.png\" media-type=\"image/png\"/><item id=\"ncx\" href=\"t.ncx\" media-type=\"application/x-dtbncx+xml\"/></manifest>"
                               "<spine toc=\"ncx\"><itemref idref=\"a\"/><itemref idref=\"b\"/></spine></package>";
    const QByteArray ncx = "<ncx><navMap><navPoint><navLabel><text>First</text></navLabel><content src=\"a.xhtml\"/></navPoint><navPoint><navLabel><text>Deep</text></navLabel><content src=\"b.xhtml#deep\"/></navPoint></navMap></ncx>";
    QByteArray words;
    for (int i = 0; i < 400; ++i) {
        words += "<p>Paragraph " + QByteArray::number(i) + " with extraordinary considerations about communication and understanding.</p>";
    }
    const QString path = folder + u"/a.epub"_s;
    zip(path, {{u"mimetype"_s, "application/epub+zip"}, {u"META-INF/container.xml"_s, container}, {u"O/c.opf"_s, package}, {u"O/t.ncx"_s, ncx}, {u"O/a.xhtml"_s, "<html><body><h1>First</h1>" + words + "</body></html>"}, {u"O/b.xhtml"_s, "<html><body><p>Start.</p><p id='deep'>Deep</p><img src='p.png'/></body></html>"}, {u"O/p.png"_s, png(60, 90)}});
    const std::shared_ptr<BookData> book = BookFile::read(path);
    check("an EPUB opens", book && book->error.isEmpty(), book ? book->error : QString());
    check("its title and writer", book->title == u"A & B"_s && book->author == u"Some One"_s, book->title);
    check("its contents", book->contents.size() == 2 && book->contents.at(1).section == 1 && book->contents.at(1).at > 0);
    check("a link to a place", book->place(u"O/b.xhtml#deep"_s) == std::pair(1, book->contents.at(1).at));
    const BookFile::About about = BookFile::about(path);
    check("its cover", about.ok && !about.cover.isNull() && about.cover.height() > about.cover.width());

    const Hyphens hyphens(u"en"_s);
    BookSetting setting{u"Literata"_s, 19, 1.6, 400, 500};
    const BookLayout layout(book, 0, setting, hyphens);
    check("many pages", layout.pageCount() > 20, QString::number(layout.pageCount()));
    bool joined = layout.pageStart(0) == 0;
    bool found = true;
    for (int p = 1; p < layout.pageCount(); ++p) {
        joined = joined && layout.pageStart(p) >= layout.pageEnd(p - 1) && layout.pageStart(p) - layout.pageEnd(p - 1) <= 1;
        found = found && layout.pageOf(layout.pageStart(p)) == p;
    }
    check("no words lost between pages", joined);
    check("a place is on its page", found);
    // Bigger text, and the same place still has its page.
    setting.size = 30;
    const BookLayout bigger(book, 0, setting, hyphens);
    check("bigger text, more pages", bigger.pageCount() > layout.pageCount());
    const int place = layout.pageStart(10);
    const int there = bigger.pageOf(place);
    check("the place is kept", bigger.pageStart(there) <= place && place <= bigger.pageEnd(there));
    QImage drawn(480, 500, QImage::Format_RGB32);
    drawn.fill(Qt::white);
    QPainter painter(&drawn);
    layout.paint(&painter, 3, Qt::black, false, {});
    painter.end();
    int dark = 0;
    for (int y = 0; y < drawn.height(); ++y) {
        for (int x = 0; x < drawn.width(); ++x) {
            dark += qGray(drawn.pixel(x, y)) < 128;
        }
    }
    check("words are drawn", dark > 1000, QString::number(dark));

    const QString fb2 = folder + u"/b.fb2"_s;
    QFile file(fb2);
    check("written", file.open(QIODevice::WriteOnly));
    file.write("<?xml version=\"1.0\" encoding=\"utf-8\"?><FictionBook xmlns:l=\"x\"><description><title-info><author><first-name>A</first-name><last-name>B</last-name></author><book-title>T</book-title><lang>ru</lang></title-info></description>"
               "<body><section><title><p>One</p></title><p>Words <emphasis>here</emphasis>.</p></section><section><title><p>Two</p></title><p>More.</p></section></body></FictionBook>");
    file.close();
    const auto fiction = BookFile::read(fb2);
    check("an FB2 opens", fiction && fiction->error.isEmpty() && fiction->title == u"T"_s && fiction->author == u"A B"_s && fiction->contents.size() == 2);
    zip(folder + u"/b.fb2.zip"_s, {{u"b.fb2"_s, [&] { QFile f(fb2); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }()}});
    const auto packedFiction = BookFile::read(folder + u"/b.fb2.zip"_s);
    check("and zipped", packedFiction && packedFiction->error.isEmpty() && packedFiction->title == u"T"_s);

    zip(folder + u"/locked.epub"_s, {{u"META-INF/container.xml"_s, container}, {u"META-INF/encryption.xml"_s, "<encryption><EncryptedData><EncryptionMethod Algorithm=\"http://www.w3.org/2001/04/xmlenc#aes128-cbc\"/><CipherData><CipherReference URI=\"O/a.xhtml\"/></CipherData></EncryptedData></encryption>"}, {u"O/c.opf"_s, package}, {u"O/a.xhtml"_s, "junk"}, {u"O/b.xhtml"_s, "junk"}});
    const auto locked = BookFile::read(folder + u"/locked.epub"_s);
    check("a protected book says so", locked && !locked->error.isEmpty());
    zip(folder + u"/empty.epub"_s, {{u"x"_s, "y"}});
    const auto empty = BookFile::read(folder + u"/empty.epub"_s);
    check("so does a broken one", empty && !empty->error.isEmpty());
}
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QTemporaryDir folder;
    reading();
    files(folder.path());
    std::printf("%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
