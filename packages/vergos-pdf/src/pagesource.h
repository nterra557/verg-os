#pragma once

#include <QImage>
#include <QList>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QVariant>

#include <memory>

// A document of fixed pages that isn't a PDF, shown in the same view: DjVu,
// and TIFF with its many pages. Only ever used under PdfDocument's lock.
struct PageWord {
    QString text;
    // In fractions of the page.
    QRectF box;
    bool spaceAfter = true;
};

class PageSource
{
public:
    virtual ~PageSource() = default;
    virtual int pageCount() const = 0;
    // In points, 72 to the inch.
    virtual QSizeF pageSize(int page) = 0;
    virtual QImage render(int page, const QSize &size) = 0;
    virtual QList<PageWord> words(int)
    {
        return {};
    }
    // As PdfDocument::outline().
    virtual QVariantList outline()
    {
        return {};
    }

    // Null when the file isn't one of these, or is damaged.
    static std::unique_ptr<PageSource> open(const QString &path);
};
