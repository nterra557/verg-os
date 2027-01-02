#include "pagesource.h"

#include <QFile>
#include <QFileInfo>

#include <libdjvu/ddjvuapi.h>
#include <libdjvu/miniexp.h>
#include <tiffio.h>

#include <algorithm>
#include <cmath>

namespace
{
class DjvuSource : public PageSource
{
public:
    explicit DjvuSource(const QString &path)
    {
        m_context = ddjvu_context_create("vergos-pdf");
        if (!m_context) {
            return;
        }
        ddjvu_cache_set_size(m_context, 48UL * 1024 * 1024);
        m_document = ddjvu_document_create_by_filename_utf8(m_context, path.toUtf8().constData(), 1);
        if (!m_document) {
            return;
        }
        while (!ddjvu_document_decoding_done(m_document)) {
            wait();
        }
        if (!ddjvu_document_decoding_error(m_document)) {
            m_pages = ddjvu_document_get_pagenum(m_document);
        }
    }

    ~DjvuSource() override
    {
        if (m_document) {
            ddjvu_document_release(m_document);
        }
        if (m_context) {
            ddjvu_context_release(m_context);
        }
    }

    int pageCount() const override
    {
        return m_pages;
    }

    QSizeF pageSize(int page) override
    {
        ddjvu_pageinfo_t info;
        ddjvu_status_t status;
        while ((status = ddjvu_document_get_pageinfo(m_document, page, &info)) < DDJVU_JOB_OK) {
            wait();
        }
        if (status != DDJVU_JOB_OK || info.dpi <= 0) {
            return QSizeF(595, 842);
        }
        return QSizeF(info.width, info.height) * 72.0 / info.dpi;
    }

    QImage render(int index, const QSize &size) override
    {
        ddjvu_page_t *page = ddjvu_page_create_by_pageno(m_document, index);
        if (!page) {
            return {};
        }
        while (!ddjvu_page_decoding_done(page)) {
            wait();
        }
        QImage out;
        if (!ddjvu_page_decoding_error(page)) {
            out = QImage(size, QImage::Format_RGB32);
            out.fill(Qt::white);
            unsigned int masks[4] = {0xff0000, 0xff00, 0xff, 0xff000000};
            ddjvu_format_t *format = ddjvu_format_create(DDJVU_FORMAT_RGBMASK32, 4, masks);
            ddjvu_format_set_row_order(format, 1);
            ddjvu_format_set_y_direction(format, 1);
            const ddjvu_rect_t area{0, 0, unsigned(size.width()), unsigned(size.height())};
            // A blank page draws nothing and says so; it stays white.
            ddjvu_page_render(page, DDJVU_RENDER_COLOR, &area, &area, format, out.bytesPerLine(), reinterpret_cast<char *>(out.bits()));
            ddjvu_format_release(format);
        }
        ddjvu_page_release(page);
        return out;
    }

    QList<PageWord> words(int page) override
    {
        QList<PageWord> out;
        ddjvu_pageinfo_t info;
        while (ddjvu_document_get_pageinfo(m_document, page, &info) < DDJVU_JOB_OK) {
            wait();
        }
        miniexp_t text;
        while ((text = ddjvu_document_get_pagetext(m_document, page, "word")) == miniexp_dummy) {
            wait();
        }
        if (info.width > 0 && info.height > 0 && miniexp_listp(text)) {
            collect(text, info, out, 0);
        }
        ddjvu_miniexp_release(m_document, text);
        return out;
    }

    QVariantList outline() override
    {
        QVariantList out;
        miniexp_t tree;
        while ((tree = ddjvu_document_get_outline(m_document)) == miniexp_dummy) {
            wait();
        }
        if (miniexp_listp(tree) && miniexp_consp(tree)) {
            for (miniexp_t item = miniexp_cdr(tree); miniexp_consp(item); item = miniexp_cdr(item)) {
                entry(miniexp_car(item), 0, out);
            }
        }
        ddjvu_miniexp_release(m_document, tree);
        return out;
    }

private:
    void wait()
    {
        ddjvu_message_wait(m_context);
        while (ddjvu_message_peek(m_context)) {
            ddjvu_message_pop(m_context);
        }
    }

    static miniexp_t after(int n, miniexp_t list)
    {
        for (; n > 0 && miniexp_consp(list); --n) {
            list = miniexp_cdr(list);
        }
        return list;
    }

    // (word x1 y1 x2 y2 "text"), inside lines, paragraphs and so on, with y
    // counted from the foot of the page.
    static void collect(miniexp_t e, const ddjvu_pageinfo_t &info, QList<PageWord> &out, int depth)
    {
        if (!miniexp_consp(e) || depth > 12) {
            return;
        }
        int box[4] = {0, 0, 0, 0};
        for (int i = 0; i < 4; ++i) {
            const miniexp_t n = miniexp_nth(i + 1, e);
            if (!miniexp_numberp(n)) {
                return;
            }
            box[i] = miniexp_to_int(n);
        }
        for (miniexp_t inner = after(5, e); miniexp_consp(inner); inner = miniexp_cdr(inner)) {
            const miniexp_t one = miniexp_car(inner);
            if (miniexp_stringp(one)) {
                const QString text = QString::fromUtf8(miniexp_to_str(one)).trimmed();
                if (!text.isEmpty()) {
                    const double w = info.width;
                    const double h = info.height;
                    out.append({text, QRectF(box[0] / w, 1 - box[3] / h, (box[2] - box[0]) / w, (box[3] - box[1]) / h), true});
                }
            } else {
                collect(one, info, out, depth + 1);
            }
        }
    }

    void entry(miniexp_t e, int level, QVariantList &out)
    {
        if (!miniexp_consp(e) || level > 12) {
            return;
        }
        const char *title = miniexp_to_str(miniexp_nth(0, e));
        const char *to = miniexp_to_str(miniexp_nth(1, e));
        int page = -1;
        if (to && to[0] == '#') {
            page = ddjvu_document_search_pageno(m_document, to + 1);
        }
        out << QVariantMap{{QStringLiteral("title"), QString::fromUtf8(title ? title : "")},
                           {QStringLiteral("level"), level},
                           {QStringLiteral("page"), page >= 0 && page < m_pages ? page : -1},
                           {QStringLiteral("top"), 0.0}};
        for (miniexp_t inner = after(2, e); miniexp_consp(inner); inner = miniexp_cdr(inner)) {
            entry(miniexp_car(inner), level + 1, out);
        }
    }

    ddjvu_context_t *m_context = nullptr;
    ddjvu_document_t *m_document = nullptr;
    int m_pages = 0;
};

class TiffSource : public PageSource
{
public:
    explicit TiffSource(const QString &path)
    {
        // Odd tags are common, and libtiff would print a line for each.
        TIFFSetWarningHandler(nullptr);
        TIFFSetErrorHandler(nullptr);
        m_tiff = TIFFOpen(QFile::encodeName(path).constData(), "r");
        if (m_tiff) {
            m_pages = int(TIFFNumberOfDirectories(m_tiff));
        }
    }

    ~TiffSource() override
    {
        if (m_tiff) {
            TIFFClose(m_tiff);
        }
    }

    int pageCount() const override
    {
        return m_pages;
    }

    QSizeF pageSize(int page) override
    {
        const QSize pixels = select(page);
        if (pixels.isEmpty()) {
            return QSizeF(595, 842);
        }
        float x = 0;
        float y = 0;
        uint16_t unit = RESUNIT_INCH;
        TIFFGetField(m_tiff, TIFFTAG_XRESOLUTION, &x);
        TIFFGetField(m_tiff, TIFFTAG_YRESOLUTION, &y);
        TIFFGetFieldDefaulted(m_tiff, TIFFTAG_RESOLUTIONUNIT, &unit);
        if (unit == RESUNIT_CENTIMETER) {
            x *= 2.54F;
            y *= 2.54F;
        }
        // Without a believable size of its own, about a sheet of paper wide.
        if (unit == RESUNIT_NONE || x < 20 || y < 20 || x > 5000 || y > 5000) {
            x = y = float(std::max(96.0, pixels.width() / 8.27));
        }
        QSizeF size(pixels.width() * 72.0 / x, pixels.height() * 72.0 / y);
        if (sideways()) {
            size.transpose();
        }
        return size;
    }

    QImage render(int page, const QSize &size) override
    {
        const QSize pixels = select(page);
        // A picture larger than this would fill the memory once unpacked.
        if (pixels.isEmpty() || qint64(pixels.width()) * pixels.height() > 200'000'000) {
            return {};
        }
        QImage image(pixels, QImage::Format_RGBA8888_Premultiplied);
        if (image.isNull()
            || !TIFFReadRGBAImageOriented(m_tiff, uint32_t(pixels.width()), uint32_t(pixels.height()), reinterpret_cast<uint32_t *>(image.bits()),
                                          ORIENTATION_TOPLEFT, 0)) {
            return {};
        }
        QImage out(size, QImage::Format_RGB32);
        out.fill(Qt::white);
        if (sideways()) {
            image = image.transformed(QTransform().rotate(m_orientation == ORIENTATION_LEFTBOT ? -90 : 90));
        }
        image = image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < out.height(); ++y) {
            const auto *from = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            auto *to = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < out.width(); ++x) {
                const int white = 255 - qAlpha(from[x]);
                to[x] = qRgb(qRed(from[x]) + white, qGreen(from[x]) + white, qBlue(from[x]) + white);
            }
        }
        return out;
    }

private:
    QSize select(int page)
    {
        uint32_t w = 0;
        uint32_t h = 0;
        m_orientation = ORIENTATION_TOPLEFT;
        if (!TIFFSetDirectory(m_tiff, tdir_t(page)) || !TIFFGetField(m_tiff, TIFFTAG_IMAGEWIDTH, &w) || !TIFFGetField(m_tiff, TIFFTAG_IMAGELENGTH, &h)
            || w > 100000 || h > 100000) {
            return {};
        }
        TIFFGetFieldDefaulted(m_tiff, TIFFTAG_ORIENTATION, &m_orientation);
        return QSize(int(w), int(h));
    }

    // libtiff turns a page over but never on its side.
    bool sideways() const
    {
        return m_orientation == ORIENTATION_RIGHTTOP || m_orientation == ORIENTATION_LEFTBOT;
    }

    TIFF *m_tiff = nullptr;
    int m_pages = 0;
    uint16_t m_orientation = ORIENTATION_TOPLEFT;
};
}

std::unique_ptr<PageSource> PageSource::open(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return nullptr;
    }
    const QByteArray start = file.read(8);
    std::unique_ptr<PageSource> out;
    if (start.startsWith("AT&TFORM")) {
        out = std::make_unique<DjvuSource>(path);
    } else if (start.startsWith("II*") || start.startsWith(QByteArray("MM\0*", 4)) || start.startsWith("II+") || start.startsWith(QByteArray("MM\0+", 4))) {
        out = std::make_unique<TiffSource>(path);
    }
    return out && out->pageCount() > 0 ? std::move(out) : nullptr;
}
