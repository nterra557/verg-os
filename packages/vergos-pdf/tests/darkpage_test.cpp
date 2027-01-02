// A PDF with text, a photo, a chart that is mostly white and a page that is
// dark already, drawn dark.

#include "darkpage.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QPainter>
#include <QPdfWriter>
#include <QTemporaryDir>

#include <poppler-qt6.h>

#include <cstdio>

namespace
{
int failed = 0;

void check(bool ok, const char *what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += ok ? 0 : 1;
}

bool near(QRgb a, QRgb b, int slack)
{
    return std::abs(qRed(a) - qRed(b)) <= slack && std::abs(qGreen(a) - qGreen(b)) <= slack && std::abs(qBlue(a) - qBlue(b)) <= slack;
}
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    const QString file = argc > 1 ? QString::fromLocal8Bit(argv[1]) : dir.filePath(QStringLiteral("t.pdf"));

    QImage photo(300, 200, QImage::Format_RGB32);
    for (int y = 0; y < 200; ++y) {
        for (int x = 0; x < 300; ++x) {
            photo.setPixel(x, y, qRgb(60 + x / 3, 110 + y / 4, 190 - x / 4));
        }
    }
    QImage chart(300, 200, QImage::Format_RGB32);
    chart.fill(Qt::white);
    {
        QPainter p(&chart);
        p.fillRect(40, 120, 30, 60, QColor(200, 40, 40));
    }
    {
        QPdfWriter pdf(file);
        pdf.setResolution(72);
        pdf.setPageSize(QPageSize(QSizeF(600, 800), QPageSize::Point));
        pdf.setPageMargins({});
        QPainter p(&pdf);
        p.fillRect(50, 50, 100, 40, QColor(20, 40, 160));
        p.setFont(QFont(QStringLiteral("Liberation Sans"), 20));
        p.drawText(50, 150, QStringLiteral("Black words on white paper"));
        p.drawImage(QRect(50, 200, 300, 200), photo);
        p.drawImage(QRect(50, 450, 300, 200), chart);
        pdf.newPage();
        p.fillRect(0, 0, 600, 800, QColor(25, 25, 30));
    }

    const std::unique_ptr<Poppler::Document> doc = Poppler::Document::load(file);
    check(bool(doc), "the PDF opens");
    const std::unique_ptr<Poppler::Page> page = doc->page(0);
    const QList<QRectF> pictures = DarkPage::pictures(*doc, *page);
    check(pictures.size() == 2, "both pictures are found");
    const QImage plain = page->renderToImage(144, 144);
    QImage dark = plain;
    QElapsedTimer clock;
    clock.start();
    DarkPage::apply(dark, pictures);
    std::printf("     %lld ms for %d x %d\n", clock.elapsed(), dark.width(), dark.height());
    check(plain.width() == 1200, "drawn at the size asked for");
    check(near(dark.pixel(1100, 1500), qRgb(30, 30, 30), 2), "paper is dark");
    const QRgb heading = dark.pixel(200, 140);
    check(qBlue(heading) > 200 && qBlue(heading) > qRed(heading) + 60, "dark blue is light blue");
    check(near(dark.pixel(400, 600), plain.pixel(400, 600), 0), "the photo is as it was");
    check(near(dark.pixel(600, 1000), qRgb(30, 30, 30), 2), "a chart's white is paper");
    const QRgb bar = dark.pixel(200, 1200);
    check(qRed(bar) > qGreen(bar) + 60, "a chart's red is still red");
    const std::unique_ptr<Poppler::Page> second = doc->page(1);
    QImage night = second->renderToImage(72, 72);
    const QImage before = night.convertToFormat(QImage::Format_RGB32);
    DarkPage::apply(night, DarkPage::pictures(*doc, *second));
    check(night == before, "a dark page is left alone");
    if (argc > 2) {
        dark.save(QString::fromLocal8Bit(argv[2]));
    }
    return failed;
}
