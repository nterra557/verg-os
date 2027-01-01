#pragma once

#include "weblinks.h"

#include <QBuffer>
#include <QImage>
#include <QMimeData>

// A picture copied from an app, for Paste to save as a file.
namespace Clipboard
{
// Files win: many apps put a preview picture beside the files they copy, and
// those paste as the files they are. A browser's Copy image can carry the
// picture's web address too, and there the picture itself is what was meant.
inline bool hasPicture(const QMimeData *data)
{
    if (!data || !data->hasImage() || data->hasFormat(QStringLiteral("x-kde-passwordManagerHint"))) {
        return false;
    }
    const QList<QUrl> urls = data->urls();
    return std::all_of(urls.cbegin(), urls.cend(), [](const QUrl &url) {
        return WebLinks::isWeb(url);
    });
}

// The picture as a PNG file, empty when it cannot be read. One already
// copied as PNG is kept byte for byte, which is quicker for a large
// screenshot and loses nothing.
inline QByteArray picturePng(const QMimeData *data)
{
    QByteArray png = data->data(QStringLiteral("image/png"));
    if (!QImage::fromData(png, "PNG").isNull()) {
        return png;
    }
    const QImage image = qvariant_cast<QImage>(data->imageData());
    png.clear();
    QBuffer buffer(&png);
    if (image.isNull() || !buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
        return {};
    }
    return png;
}
}
