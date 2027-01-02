#pragma once

#include <QImage>
#include <QList>
#include <QRectF>

namespace Poppler
{
class Document;
class Page;
}

// Dark pages: a page drawn as usual, then made light on dark for the screen
// only. Each colour keeps its hue and trades light for dark, so a blue
// heading stays blue. Photos are left as they are.
namespace DarkPage
{
// Where the page's pictures are, as fractions of the page. Nothing is drawn.
// Leaves the document on Poppler's own drawing (Splash).
QList<QRectF> pictures(Poppler::Document &document, Poppler::Page &page);

// A picture that is mostly white, such as a scanned page or a chart, counts
// as page. A page that is dark already is not touched.
void apply(QImage &image, const QList<QRectF> &pictures);
}
