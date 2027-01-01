#include "darkpage.h"

#include <QPaintDevice>
#include <QPaintEngine>
#include <QPainter>

#include <poppler-qt6.h>

#include <algorithm>
#include <cmath>

namespace
{
// The paper and the ink of a dark page. White on black would glare.
constexpr int paper = 0x1e;
constexpr int ink = 0xe6;

// Takes everything a painter is asked to draw and keeps only the places of
// the pictures.
class PictureEngine : public QPaintEngine
{
public:
    PictureEngine()
        : QPaintEngine(QPaintEngine::AllFeatures)
    {
    }
    bool begin(QPaintDevice *) override
    {
        return true;
    }
    bool end() override
    {
        return true;
    }
    void updateState(const QPaintEngineState &) override
    {
    }
    Type type() const override
    {
        return QPaintEngine::User;
    }
    void drawPixmap(const QRectF &rect, const QPixmap &, const QRectF &) override
    {
        add(rect);
    }
    void drawImage(const QRectF &rect, const QImage &, const QRectF &, Qt::ImageConversionFlags) override
    {
        add(rect);
    }
    void drawPath(const QPainterPath &) override
    {
    }
    void drawPolygon(const QPointF *, int, PolygonDrawMode) override
    {
    }
    void drawTextItem(const QPointF &, const QTextItem &) override
    {
    }

    QList<QRectF> found;

private:
    void add(const QRectF &rect)
    {
        const QTransform now = painter()->transform();
        QRectF at = now.mapRect(rect);
        if (painter()->hasClipping()) {
            at &= now.mapRect(painter()->clipBoundingRect());
        }
        // Letters kept as little pictures, bullets and rules are page.
        if (at.width() >= 24 && at.height() >= 24) {
            found.append(at);
        }
    }
};

class PictureDevice : public QPaintDevice
{
public:
    explicit PictureDevice(const QSize &size)
        : m_size(size)
    {
    }
    QPaintEngine *paintEngine() const override
    {
        return &m_engine;
    }
    const QList<QRectF> &found() const
    {
        return m_engine.found;
    }

protected:
    int metric(PaintDeviceMetric what) const override
    {
        switch (what) {
        case PdmWidth:
            return m_size.width();
        case PdmHeight:
            return m_size.height();
        case PdmWidthMM:
            return qRound(m_size.width() * 25.4 / 72);
        case PdmHeightMM:
            return qRound(m_size.height() * 25.4 / 72);
        case PdmNumColors:
            return 0;
        case PdmDepth:
            return 32;
        case PdmDpiX:
        case PdmDpiY:
        case PdmPhysicalDpiX:
        case PdmPhysicalDpiY:
            return 72;
        case PdmDevicePixelRatio:
            return 1;
        case PdmDevicePixelRatioScaled:
            return int(devicePixelRatioFScale());
        default:
            return 0;
        }
    }

private:
    QSize m_size;
    mutable PictureEngine m_engine;
};

// The share of a place on the page that `test` holds for, from some 4000
// points spread over it.
template<typename Test>
double share(const QImage &image, const QRect &where, Test test)
{
    const int step = std::max(1, int(std::sqrt(double(where.width()) * where.height() / 4000)));
    int all = 0;
    int held = 0;
    for (int y = where.top(); y <= where.bottom(); y += step) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = where.left(); x <= where.right(); x += step) {
            ++all;
            held += test(line[x]) ? 1 : 0;
        }
    }
    return all > 0 ? double(held) / all : 0;
}
}

QList<QRectF> DarkPage::pictures(Poppler::Document &document, Poppler::Page &page)
{
    const QSizeF size = page.pageSizeF();
    if (size.isEmpty()) {
        return {};
    }
    PictureDevice device(size.toSize());
    // Poppler sets how it draws on the document, not the page.
    document.setRenderBackend(Poppler::Document::QPainterBackend);
    {
        QPainter painter(&device);
        page.renderToPainter(&painter, 72, 72);
    }
    document.setRenderBackend(Poppler::Document::SplashBackend);
    QList<QRectF> places;
    for (const QRectF &at : device.found()) {
        places.append(QRectF(at.x() / size.width(), at.y() / size.height(), at.width() / size.width(), at.height() / size.height()));
    }
    return places;
}

void DarkPage::apply(QImage &image, const QList<QRectF> &pictures)
{
    if (image.isNull()) {
        return;
    }
    if (image.format() != QImage::Format_RGB32) {
        image = image.convertToFormat(QImage::Format_RGB32);
    }
    const auto dark = [](QRgb c) { return qGray(c) < 96; };
    if (share(image, image.rect(), dark) > 0.5) {
        return;
    }
    // Copied out first, so a picture on top of another is put back as drawn.
    QList<std::pair<QPoint, QImage>> kept;
    for (const QRectF &part : pictures) {
        const QRect where = QRectF(part.x() * image.width(), part.y() * image.height(), part.width() * image.width(), part.height() * image.height())
                                .toAlignedRect()
            & image.rect();
        const auto white = [](QRgb c) { return std::min({qRed(c), qGreen(c), qBlue(c)}) > 232; };
        if (!where.isEmpty() && share(image, where, white) < 0.5) {
            kept.append({where.topLeft(), image.copy(where)});
        }
    }
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const int r = qRed(line[x]);
            const int g = qGreen(line[x]);
            const int b = qBlue(line[x]);
            // Lightness turned over with hue and strength kept, which for
            // the strongest and weakest of the three is this one sum.
            const int turn = 255 - std::max({r, g, b}) - std::min({r, g, b});
            const auto fit = [turn](int c) { return paper + (c + turn) * (ink - paper) / 255; };
            line[x] = qRgb(fit(r), fit(g), fit(b));
        }
    }
    QPainter painter(&image);
    for (const auto &[at, picture] : std::as_const(kept)) {
        painter.drawImage(at, picture);
    }
}
