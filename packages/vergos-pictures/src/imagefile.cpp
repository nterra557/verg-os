#include "imagefile.h"

#include <exiv2/exiv2.hpp>

#include <QBuffer>
#include <QColorSpace>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTransform>
#include <QUrl>
#include <QtEndian>

#include <cerrno>
#include <cmath>
#include <cstring>
#include <mutex>
#include <sys/xattr.h>

namespace
{
QString tr(const char *text)
{
    return QCoreApplication::translate("ImageFile", text);
}

const QSet<QString> &rawSuffixes()
{
    static const QSet<QString> list{
        QStringLiteral("3fr"), QStringLiteral("arw"), QStringLiteral("arq"), QStringLiteral("bay"), QStringLiteral("cap"), QStringLiteral("cr2"),
        QStringLiteral("cr3"), QStringLiteral("crw"), QStringLiteral("cs1"), QStringLiteral("dcr"), QStringLiteral("dcs"), QStringLiteral("dng"),
        QStringLiteral("drf"), QStringLiteral("erf"), QStringLiteral("fff"), QStringLiteral("iiq"), QStringLiteral("k25"), QStringLiteral("kdc"),
        QStringLiteral("mdc"), QStringLiteral("mef"), QStringLiteral("mos"), QStringLiteral("mrw"), QStringLiteral("nef"), QStringLiteral("nrw"),
        QStringLiteral("orf"), QStringLiteral("pef"), QStringLiteral("ptx"), QStringLiteral("raf"), QStringLiteral("raw"), QStringLiteral("rw2"),
        QStringLiteral("rwl"), QStringLiteral("rwz"), QStringLiteral("sr2"), QStringLiteral("srf"), QStringLiteral("srw"), QStringLiteral("x3f"),
    };
    return list;
}

const QSet<QString> &suffixes()
{
    static const QSet<QString> list = [] {
        QSet<QString> all{
            QStringLiteral("jpg"),  QStringLiteral("jpeg"), QStringLiteral("jpe"),  QStringLiteral("jfif"), QStringLiteral("png"),  QStringLiteral("apng"),
            QStringLiteral("gif"),  QStringLiteral("webp"), QStringLiteral("bmp"),  QStringLiteral("dib"),  QStringLiteral("tif"),  QStringLiteral("tiff"),
            QStringLiteral("heic"), QStringLiteral("heif"), QStringLiteral("hif"),  QStringLiteral("avif"), QStringLiteral("avifs"), QStringLiteral("jxl"),
            QStringLiteral("jp2"),  QStringLiteral("j2k"),  QStringLiteral("jpf"),  QStringLiteral("jpx"),  QStringLiteral("svg"),  QStringLiteral("svgz"),
            QStringLiteral("ico"),  QStringLiteral("icns"), QStringLiteral("pbm"),  QStringLiteral("pgm"),  QStringLiteral("ppm"),  QStringLiteral("pnm"),
            QStringLiteral("xbm"),  QStringLiteral("xpm"),  QStringLiteral("tga"),  QStringLiteral("psd"),  QStringLiteral("psb"),  QStringLiteral("xcf"),
            QStringLiteral("ora"),  QStringLiteral("kra"),  QStringLiteral("eps"),  QStringLiteral("epsf"), QStringLiteral("epsi"), QStringLiteral("exr"),
            QStringLiteral("hdr"),  QStringLiteral("dds"),  QStringLiteral("pcx"),  QStringLiteral("qoi"),  QStringLiteral("ras"),  QStringLiteral("rgb"),
            QStringLiteral("rgba"), QStringLiteral("sgi"),  QStringLiteral("bw"),   QStringLiteral("mng"),  QStringLiteral("wbmp"), QStringLiteral("pfm"),
        };
        all.unite(rawSuffixes());
        return all;
    }();
    return list;
}

QString suffixOf(const QString &name)
{
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    return dot < 0 ? QString() : name.mid(dot + 1).toLower();
}

// Exiv2's XMP reader keeps state of its own that has to be set up once
// before threads use it, and it reports every oddity on stderr.
void prepareExiv2()
{
    static std::once_flag once;
    std::call_once(once, [] {
        static std::mutex lock;
        Exiv2::LogMsg::setLevel(Exiv2::LogMsg::mute);
        Exiv2::XmpParser::initialize(
            [](void *data, bool take) {
                auto *mutex = static_cast<std::mutex *>(data);
                take ? mutex->lock() : mutex->unlock();
            },
            &lock);
        Exiv2::enableBMFF(true);
    });
}

bool isLocation(const Exiv2::Exifdatum &datum)
{
    return datum.groupName() == "GPSInfo" || datum.key() == "Exif.Image.GPSTag";
}

bool isLocation(const Exiv2::Xmpdatum &datum)
{
    const std::string group = datum.groupName();
    const std::string name = datum.tagName();
    static const QSet<QString> places{
        QStringLiteral("City"),        QStringLiteral("State"),        QStringLiteral("Country"),       QStringLiteral("Location"),
        QStringLiteral("CountryCode"), QStringLiteral("CountryName"),  QStringLiteral("Sublocation"),   QStringLiteral("ProvinceState"),
        QStringLiteral("LocationShown"), QStringLiteral("LocationCreated"), QStringLiteral("WorldRegion"), QStringLiteral("GeoTag"),
    };
    const QString field = QString::fromStdString(name);
    if (group == "exif" && field.startsWith(QLatin1String("GPS"))) {
        return true;
    }
    // Structures come as LocationCreated[1]/Iptc4xmpExt:City.
    const QString first = field.section(QLatin1Char('['), 0, 0).section(QLatin1Char('/'), 0, 0);
    return (group == "photoshop" || group == "iptc" || group == "iptcExt" || group == "lr" || group == "Iptc4xmpCore" || group == "Iptc4xmpExt")
        && places.contains(first);
}

bool isLocation(const Exiv2::Iptcdatum &datum)
{
    static const QSet<QString> places{
        QStringLiteral("City"),        QStringLiteral("SubLocation"), QStringLiteral("ProvinceState"), QStringLiteral("CountryCode"),
        QStringLiteral("CountryName"), QStringLiteral("LocationCode"), QStringLiteral("LocationName"),
    };
    return places.contains(QString::fromStdString(datum.tagName()));
}


template<typename Data, typename Match>
int eraseIf(Data &data, Match match)
{
    int gone = 0;
    for (auto it = data.begin(); it != data.end();) {
        if (match(*it)) {
            it = data.erase(it);
            ++gone;
        } else {
            ++it;
        }
    }
    return gone;
}

template<typename Data, typename Match>
bool hasAny(const Data &data, Match match)
{
    for (const auto &datum : data) {
        if (match(datum)) {
            return true;
        }
    }
    return false;
}

// Only where there are coordinates or a place: cameras without a fix still
// write an empty GPS block with its version in.
bool saysWhere(const Exiv2::Image &image)
{
    const bool exif = hasAny(image.exifData(), [](const Exiv2::Exifdatum &d) {
        const std::string name = d.tagName();
        return d.groupName() == "GPSInfo" && (name == "GPSLatitude" || name == "GPSLongitude" || name == "GPSDestLatitude" || name == "GPSDestLongitude" || name == "GPSAreaInformation");
    });
    return exif || hasAny(image.xmpData(), [](const Exiv2::Xmpdatum &d) { return isLocation(d) && d.count() > 0 && !d.toString().empty(); })
        || hasAny(image.iptcData(), [](const Exiv2::Iptcdatum &d) { return isLocation(d) && !d.toString().empty(); });
}

QDateTime exifDate(const std::string &text)
{
    QString s = QString::fromStdString(text).trimmed().left(19);
    QDateTime when = QDateTime::fromString(s, QStringLiteral("yyyy:MM:dd HH:mm:ss"));
    if (!when.isValid()) {
        when = QDateTime::fromString(s, Qt::ISODate);
    }
    return when.isValid() && when.date().year() > 1825 ? when : QDateTime();
}

double number(const Exiv2::ExifData &data, const char *key)
{
    const auto it = data.findKey(Exiv2::ExifKey(key));
    if (it == data.end() || it->count() == 0) {
        return 0;
    }
    const Exiv2::Rational r = it->toRational();
    return r.second == 0 ? 0 : double(r.first) / r.second;
}

QString words(const Exiv2::ExifData &data, const char *key)
{
    const auto it = data.findKey(Exiv2::ExifKey(key));
    return it == data.end() ? QString() : QString::fromStdString(it->print(&data)).simplified();
}

QByteArray wholeFile(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = tr("This picture can't be read.");
        }
        return {};
    }
    return file.readAll();
}

QByteArray bytesOf(Exiv2::Image &image)
{
    Exiv2::BasicIo &io = image.io();
    if (io.open() != 0) {
        return {};
    }
    const Exiv2::DataBuf buffer = io.read(io.size());
    io.close();
    return QByteArray(reinterpret_cast<const char *>(buffer.c_data()), qsizetype(buffer.size()));
}

// Changes the metadata of a file held in memory and gives back the whole new
// file, or nothing when Exiv2 can't write this kind.
template<typename Change>
QByteArray withMetadata(const QByteArray &contents, Change change)
{
    prepareExiv2();
    try {
        auto image = Exiv2::ImageFactory::open(reinterpret_cast<const Exiv2::byte *>(contents.constData()), size_t(contents.size()));
        image->readMetadata();
        change(*image);
        image->writeMetadata();
        return bytesOf(*image);
    } catch (const std::exception &) {
        return {};
    }
}

bool copyAttributes(const QString &from, int to)
{
    const QByteArray path = QFile::encodeName(from);
    const ssize_t length = listxattr(path.constData(), nullptr, 0);
    if (length <= 0) {
        return true;
    }
    QByteArray names(length, Qt::Uninitialized);
    const ssize_t got = listxattr(path.constData(), names.data(), size_t(names.size()));
    for (ssize_t at = 0; at < got;) {
        const char *name = names.constData() + at;
        at += ssize_t(strlen(name)) + 1;
        if (strncmp(name, "user.", 5) != 0 && strncmp(name, "system.posix_acl", 16) != 0) {
            continue;
        }
        const ssize_t size = getxattr(path.constData(), name, nullptr, 0);
        if (size < 0) {
            continue;
        }
        QByteArray value(size, Qt::Uninitialized);
        const ssize_t read = getxattr(path.constData(), name, value.data(), size_t(value.size()));
        if (read >= 0) {
            fsetxattr(to, name, value.constData(), size_t(read), 0);
        }
    }
    return true;
}

QString whyNot(const QFileDevice &file)
{
    if (file.error() == QFileDevice::ResourceError || errno == ENOSPC || errno == EDQUOT) {
        return tr("There isn't enough room on the drive.");
    }
    if (errno == EACCES || errno == EPERM || errno == EROFS) {
        return tr("You can't change files in this folder.");
    }
    return tr("The picture couldn't be saved here.");
}

// HEIC and AVIF keep the camera's notes in one block Exiv2 can read but not
// write. The location is blanked where it stands: same length, so nothing
// else in the file moves.
QByteArray blankLocation(QByteArray data)
{
    auto *bytes = reinterpret_cast<uchar *>(data.data());
    const qsizetype size = data.size();
    for (qsizetype at = data.indexOf(QByteArrayView("Exif\0\0", 6)); at >= 0; at = data.indexOf(QByteArrayView("Exif\0\0", 6), at + 6)) {
        const qsizetype base = at + 6;
        if (base + 8 > size) {
            break;
        }
        const bool little = data.mid(base, 4) == QByteArray("II*\0", 4);
        if (!little && data.mid(base, 4) != QByteArray("MM\0*", 4)) {
            continue;
        }
        auto u16 = [&](qsizetype o) -> quint32 {
            return o + 2 > size || o < 0 ? 0 : little ? qFromLittleEndian<quint16>(bytes + o) : qFromBigEndian<quint16>(bytes + o);
        };
        auto u32 = [&](qsizetype o) -> quint32 {
            return o + 4 > size || o < 0 ? 0 : little ? qFromLittleEndian<quint32>(bytes + o) : qFromBigEndian<quint32>(bytes + o);
        };
        const qsizetype first = base + u32(base + 4);
        const quint32 count = u16(first);
        for (quint32 i = 0; i < count; ++i) {
            const qsizetype entry = first + 2 + 12 * qsizetype(i);
            if (u16(entry) != 0x8825) {
                continue;
            }
            const qsizetype gps = base + u32(entry + 8);
            const quint32 tags = u16(gps);
            if (gps + 2 + 12 * qsizetype(tags) > size) {
                break;
            }
            static const int widths[] = {0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8};
            for (quint32 t = 0; t < tags; ++t) {
                const qsizetype tag = gps + 2 + 12 * qsizetype(t);
                const quint32 type = u16(tag + 2);
                const quint64 length = type < 13 ? quint64(widths[type]) * u32(tag + 4) : 0;
                if (length > 4) {
                    const qsizetype value = base + u32(tag + 8);
                    if (value > 0 && value + qsizetype(length) <= size) {
                        memset(bytes + value, 0, size_t(length));
                    }
                }
            }
            memset(bytes + gps, 0, 2 + 12 * size_t(tags));
        }
    }
    // The same coordinates again in the XMP packet, as attributes or as
    // elements. Spaces keep it well formed and the same length.
    for (qsizetype at = data.indexOf("exif:GPS"); at >= 0; at = data.indexOf("exif:GPS", at + 8)) {
        const qsizetype name = at + 8;
        qsizetype end = name;
        while (end < size && (isalnum(bytes[end]) != 0)) {
            ++end;
        }
        if (end < size && bytes[end] == '=') {
            const char quote = end + 1 < size ? data.at(end + 1) : '"';
            const qsizetype close = data.indexOf(quote, end + 2);
            if (close > 0 && close - at < 4096) {
                memset(bytes + at, ' ', size_t(close - at + 1));
            }
        } else if (at > 0 && data.at(at - 1) == '<') {
            const QByteArray tag = "</" + data.mid(at, end - at) + ">";
            const qsizetype close = data.indexOf(tag, end);
            if (close > 0 && close - at < 65536) {
                memset(bytes + at - 1, ' ', size_t(close + tag.size() - at + 1));
            }
        }
    }
    return data;
}

bool stillSaysWhere(const QByteArray &contents, bool *readable)
{
    prepareExiv2();
    try {
        auto image = Exiv2::ImageFactory::open(reinterpret_cast<const Exiv2::byte *>(contents.constData()), size_t(contents.size()));
        image->readMetadata();
        *readable = true;
        return saysWhere(*image);
    } catch (const std::exception &) {
        *readable = false;
        return true;
    }
}

constexpr const char *favouriteName = "user.vergos.favourite";
constexpr const char *importedName = "user.vergos.imported";

QString thumbnailRoot()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/thumbnails/");
}
}

bool ImageFile::isPicture(const QString &name)
{
    return !name.startsWith(QLatin1Char('.')) && suffixes().contains(suffixOf(name));
}

QStringList ImageFile::patterns()
{
    QStringList list;
    for (const QString &suffix : suffixes()) {
        list.append(QStringLiteral("*.") + suffix);
    }
    list.sort();
    return list;
}

bool ImageFile::isRaw(const QString &name)
{
    return rawSuffixes().contains(suffixOf(name));
}

ImageFile::Details ImageFile::details(const QString &path, bool brief)
{
    Details d;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    d.size = reader.size();
    if (d.size.isValid() && (reader.transformation() & QImageIOHandler::TransformationRotate90)) {
        d.size.transpose();
    }
    if (!brief) {
        d.kind = QString::fromLatin1(reader.format()).toUpper();
        if (isRaw(path)) {
            d.kind = QStringLiteral("RAW");
        } else if (d.kind == QLatin1String("JPG")) {
            d.kind = QStringLiteral("JPEG");
        } else if (d.kind == QLatin1String("HEIF") && suffixOf(path) == QLatin1String("heic")) {
            d.kind = QStringLiteral("HEIC");
        }
        d.frames = std::max(1, reader.imageCount());
        d.animated = reader.supportsAnimation() && d.frames > 1;
    }

    prepareExiv2();
    try {
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        image->readMetadata();
        const Exiv2::ExifData &exif = image->exifData();
        for (const char *key : {"Exif.Photo.DateTimeOriginal", "Exif.Photo.DateTimeDigitized", "Exif.Image.DateTimeOriginal", "Exif.Image.DateTime"}) {
            const auto it = exif.findKey(Exiv2::ExifKey(key));
            if (it != exif.end()) {
                d.taken = exifDate(it->toString());
                if (d.taken.isValid()) {
                    break;
                }
            }
        }
        if (!d.taken.isValid()) {
            const Exiv2::XmpData &xmp = image->xmpData();
            for (const char *key : {"Xmp.exif.DateTimeOriginal", "Xmp.photoshop.DateCreated", "Xmp.xmp.CreateDate"}) {
                const auto it = xmp.findKey(Exiv2::XmpKey(key));
                if (it != xmp.end()) {
                    d.taken = exifDate(it->toString());
                    if (d.taken.isValid()) {
                        break;
                    }
                }
            }
        }
        if (!d.size.isValid() && image->pixelWidth() > 0) {
            d.size = QSize(int(image->pixelWidth()), int(image->pixelHeight()));
        }
        if (!brief) {
            const QString make = words(exif, "Exif.Image.Make");
            const QString model = words(exif, "Exif.Image.Model");
            d.camera = model.startsWith(make.section(QLatin1Char(' '), 0, 0), Qt::CaseInsensitive) ? model : QStringLiteral("%1 %2").arg(make, model).trimmed();
            d.lens = words(exif, "Exif.Photo.LensModel");
            d.aperture = number(exif, "Exif.Photo.FNumber");
            d.exposure = number(exif, "Exif.Photo.ExposureTime");
            d.focal = number(exif, "Exif.Photo.FocalLengthIn35mmFilm");
            if (d.focal <= 0) {
                d.focal = number(exif, "Exif.Photo.FocalLength");
            }
            const auto iso = Exiv2::isoSpeed(exif);
            if (iso != exif.end() && iso->count() > 0) {
                d.iso = int(iso->toInt64());
            }
            d.location = saysWhere(*image);
        }
    } catch (const std::exception &) {
        // Plenty of kinds have nothing to say; the size is enough.
    }
    return d;
}

QImage ImageFile::read(const QString &path, const QSize &bounds, QString *error)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize whole = reader.size();
    const bool vector = reader.format() == "svg" || reader.format() == "svgz";
    if (bounds.isValid() && whole.isValid() && !whole.isEmpty()) {
        QSize room = bounds;
        if (reader.transformation() & QImageIOHandler::TransformationRotate90) {
            room.transpose();
        }
        const QSize fitted = whole.scaled(room, Qt::KeepAspectRatio);
        if (vector || fitted.width() < whole.width()) {
            reader.setScaledSize(fitted.expandedTo(QSize(1, 1)));
        }
    }
    QImage image = reader.read();
    if (image.isNull()) {
        if (error) {
            *error = QFileInfo::exists(path) ? tr("This picture is damaged or isn't a kind Pictures can open.") : tr("This picture isn't there any more.");
        }
        return {};
    }
    if (bounds.isValid() && (image.width() > bounds.width() || image.height() > bounds.height())) {
        image = image.scaled(bounds, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    const bool see = image.hasAlphaChannel();
    const QImage::Format wanted = see ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32;
    if (image.colorSpace().isValid() && image.colorSpace() != QColorSpace(QColorSpace::SRgb)) {
        // Print colours and greys with a profile only convert when the kind
        // of picture to end up with is named.
        const QImage converted = image.convertedToColorSpace(QColorSpace(QColorSpace::SRgb), see ? QImage::Format_ARGB32 : QImage::Format_RGB32);
        if (!converted.isNull()) {
            image = converted;
        }
    }
    if (image.format() != wanted) {
        image.convertTo(wanted);
    }
    return image;
}

bool ImageFile::canOverwrite(const QString &path)
{
    static const QSet<QByteArray> kinds{"jpeg", "jpg", "png", "webp", "bmp", "tiff", "tif"};
    QImageReader reader(path);
    if (!kinds.contains(reader.format()) || reader.imageCount() > 1) {
        return false;
    }
    // Sixteen bits a colour would come back as eight.
    const QImage::Format format = reader.imageFormat();
    if (format != QImage::Format_Invalid && QImage::toPixelFormat(format).redSize() > 8) {
        return false;
    }
    const QFileInfo info(QFileInfo(path).canonicalFilePath());
    return info.isWritable() && QFileInfo(info.absolutePath()).isWritable();
}

QString ImageFile::copySuffix(const QString &path)
{
    const QString own = suffixOf(path);
    static const QSet<QString> kinds{QStringLiteral("jpg"),  QStringLiteral("jpeg"), QStringLiteral("jpe"), QStringLiteral("jfif"),
                                     QStringLiteral("png"),  QStringLiteral("webp"), QStringLiteral("tif"), QStringLiteral("tiff")};
    if (kinds.contains(own)) {
        return own;
    }
    // Drawings and icons keep clear edges and see-through parts as PNG.
    static const QSet<QString> drawn{QStringLiteral("gif"), QStringLiteral("svg"), QStringLiteral("svgz"), QStringLiteral("ico"), QStringLiteral("icns"),
                                     QStringLiteral("bmp"), QStringLiteral("xpm"), QStringLiteral("xbm"),  QStringLiteral("psd"), QStringLiteral("xcf"),
                                     QStringLiteral("ora"), QStringLiteral("kra"), QStringLiteral("tga"),  QStringLiteral("qoi"), QStringLiteral("apng")};
    return drawn.contains(own) ? QStringLiteral("png") : QStringLiteral("jpg");
}

QByteArray ImageFile::encode(const QImage &image, const QString &target, const QString &original, QString *error)
{
    QByteArray kind = suffixOf(target).toLatin1();
    if (kind == "jpe" || kind == "jfif") {
        kind = "jpg";
    }
    QImage out = image;
    out.setColorSpace(QColorSpace(QColorSpace::SRgb));
    if ((kind == "jpg" || kind == "jpeg" || kind == "bmp") && out.hasAlphaChannel()) {
        // No see-through parts in these: they go on white, as on paper.
        QImage flat(out.size(), QImage::Format_RGB32);
        flat.fill(Qt::white);
        flat.setColorSpace(out.colorSpace());
        QPainter painter(&flat);
        painter.drawImage(0, 0, out);
        painter.end();
        out = flat;
    }
    QByteArray contents;
    QBuffer buffer(&contents);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, kind);
    if (kind == "jpg" || kind == "jpeg") {
        writer.setQuality(95);
        writer.setOptimizedWrite(true);
    } else if (kind == "webp") {
        // 100 is without loss, for a webp that had none.
        writer.setQuality(95);
    }
    if (!writer.write(out)) {
        if (error) {
            *error = tr("Pictures can't write this kind of file.");
        }
        return {};
    }
    buffer.close();
    if (original.isEmpty()) {
        return contents;
    }

    prepareExiv2();
    Exiv2::ExifData exif;
    Exiv2::XmpData xmp;
    Exiv2::IptcData iptc;
    try {
        auto from = Exiv2::ImageFactory::open(QFile::encodeName(original).toStdString());
        from->readMetadata();
        exif = from->exifData();
        xmp = from->xmpData();
        iptc = from->iptcData();
    } catch (const std::exception &) {
        return contents;
    }
    // Only the plain facts go across. Small previews, the camera maker's
    // block (many hold a preview too) and layout tags of the old file would
    // be wrong for the new pixels, or show what an edit took away.
    static const QSet<QString> layout{
        QStringLiteral("ImageWidth"),      QStringLiteral("ImageLength"),     QStringLiteral("BitsPerSample"),   QStringLiteral("Compression"),
        QStringLiteral("PhotometricInterpretation"), QStringLiteral("StripOffsets"), QStringLiteral("SamplesPerPixel"), QStringLiteral("RowsPerStrip"),
        QStringLiteral("StripByteCounts"), QStringLiteral("PlanarConfiguration"), QStringLiteral("SubIFDs"),    QStringLiteral("JPEGTables"),
        QStringLiteral("TileWidth"),       QStringLiteral("TileLength"),      QStringLiteral("TileOffsets"),     QStringLiteral("TileByteCounts"),
        QStringLiteral("InterColorProfile"), QStringLiteral("ExtraSamples"),  QStringLiteral("SampleFormat"),    QStringLiteral("Predictor"),
        QStringLiteral("NewSubfileType"),  QStringLiteral("SubfileType"),     QStringLiteral("ColorMap"),        QStringLiteral("XMLPacket"),
        QStringLiteral("IPTCNAA"),         QStringLiteral("ImageResources"),  QStringLiteral("DNGPrivateData"),  QStringLiteral("PrintImageMatching"),
        QStringLiteral("MakerNote"),       QStringLiteral("DNGVersion"),      QStringLiteral("DNGBackwardVersion"), QStringLiteral("CFAPattern"),
        QStringLiteral("CFARepeatPatternDim"), QStringLiteral("FillOrder"),   QStringLiteral("YCbCrSubSampling"), QStringLiteral("YCbCrCoefficients"),
        QStringLiteral("ReferenceBlackWhite"), QStringLiteral("JPEGInterchangeFormat"), QStringLiteral("JPEGInterchangeFormatLength"),
    };
    eraseIf(exif, [](const Exiv2::Exifdatum &d) {
        const std::string group = d.groupName();
        const bool plain = group == "Image" || group == "Photo" || group == "GPSInfo" || group == "Iop";
        return !plain || layout.contains(QString::fromStdString(d.tagName())) || d.size() > 16384;
    });
    eraseIf(xmp, [](const Exiv2::Xmpdatum &d) {
        const std::string group = d.groupName();
        const bool plain = group == "dc" || group == "photoshop" || group == "iptc" || group == "iptcExt" || group == "xmpRights" || group == "lr" || group == "exif" || group == "aux"
            || (group == "xmp" && d.tagName().rfind("Thumbnails", 0) != 0);
        return !plain || d.size() > 65536;
    });
    if (!exif.empty() || kind == "jpg" || kind == "jpeg") {
        exif["Exif.Image.Orientation"] = uint16_t(1);
        exif["Exif.Photo.PixelXDimension"] = uint32_t(out.width());
        exif["Exif.Photo.PixelYDimension"] = uint32_t(out.height());
        exif["Exif.Photo.ColorSpace"] = uint16_t(1);
    }
    eraseIf(xmp, [](const Exiv2::Xmpdatum &d) { return d.key() == "Xmp.tiff.Orientation"; });

    const QByteArray described = withMetadata(contents, [&](Exiv2::Image &to) {
        if (to.checkMode(Exiv2::mdExif) & Exiv2::amWrite) {
            // A TIFF keeps its layout in the same place; only add to it.
            for (const Exiv2::Exifdatum &d : exif) {
                to.exifData()[d.key()].setValue(&d.value());
            }
        }
        if (to.checkMode(Exiv2::mdXmp) & Exiv2::amWrite) {
            to.setXmpData(xmp);
        }
        if (to.checkMode(Exiv2::mdIptc) & Exiv2::amWrite) {
            to.setIptcData(iptc);
        }
    });
    // Some kinds have nowhere to put any of it (BMP); the picture still counts.
    return described.isEmpty() ? contents : described;
}

bool ImageFile::replace(const QString &path, const QByteArray &contents, QString *error)
{
    // Through a link, the picture it points to is the one to change.
    const QString real = QFileInfo(path).canonicalFilePath();
    if (real.isEmpty() || contents.isEmpty()) {
        if (error) {
            *error = tr("This picture isn't there any more.");
        }
        return false;
    }
    QSaveFile file(real);
    errno = 0;
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = whyNot(file);
        }
        return false;
    }
    copyAttributes(real, file.handle());
    // commit() writes it all the way to the drive before the swap.
    if (file.write(contents) != contents.size() || !file.commit()) {
        if (error) {
            *error = whyNot(file);
        }
        return false;
    }
    return true;
}

bool ImageFile::create(const QString &path, const QByteArray &contents, QString *error)
{
    if (QFileInfo::exists(path)) {
        if (error) {
            *error = tr("There is a file with that name already.");
        }
        return false;
    }
    QSaveFile file(path);
    errno = 0;
    if (contents.isEmpty() || !file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
        if (error) {
            *error = whyNot(file);
        }
        return false;
    }
    return true;
}

bool ImageFile::turn(const QString &path, int quarters, QString *error)
{
    quarters = ((quarters % 4) + 4) % 4;
    if (quarters == 0) {
        return true;
    }
    const QByteArray format = QImageReader(path).format();
    if (format == "jpeg" || format == "jpg") {
        const QByteArray contents = wholeFile(path, error);
        if (contents.isEmpty()) {
            return false;
        }
        const QByteArray turned = withMetadata(contents, [quarters](Exiv2::Image &image) {
            Exiv2::ExifData &exif = image.exifData();
            int now = 1;
            const auto it = exif.findKey(Exiv2::ExifKey("Exif.Image.Orientation"));
            if (it != exif.end() && it->count() > 0) {
                now = int(it->toInt64());
            }
            // A quarter turn clockwise from each of the eight ways up.
            static const int next[] = {6, 6, 7, 8, 5, 2, 3, 4, 1};
            for (int i = 0; i < quarters; ++i) {
                now = next[now >= 1 && now <= 8 ? now : 0];
            }
            exif["Exif.Image.Orientation"] = uint16_t(now);
            // The small preview is turned by the same tag.
            Exiv2::XmpData &xmp = image.xmpData();
            const auto tiff = xmp.findKey(Exiv2::XmpKey("Xmp.tiff.Orientation"));
            if (tiff != xmp.end()) {
                xmp.erase(tiff);
            }
        });
        if (turned.isEmpty()) {
            if (error) {
                *error = tr("This picture can't be turned.");
            }
            return false;
        }
        return replace(path, turned, error);
    }
    if (!canOverwrite(path)) {
        if (error) {
            *error = tr("This kind of picture can't be written over. Use Edit and Save a copy instead.");
        }
        return false;
    }
    QImage image = read(path, {}, error);
    if (image.isNull()) {
        return false;
    }
    image = image.transformed(QTransform().rotate(90 * quarters));
    const QByteArray contents = encode(image, path, path, error);
    return !contents.isEmpty() && replace(path, contents, error);
}

bool ImageFile::removeLocation(const QString &path, QString *error)
{
    const QByteArray contents = wholeFile(path, error);
    if (contents.isEmpty()) {
        return false;
    }
    QByteArray clean = withMetadata(contents, [](Exiv2::Image &image) {
        eraseIf(image.exifData(), [](const Exiv2::Exifdatum &d) { return isLocation(d); });
        eraseIf(image.xmpData(), [](const Exiv2::Xmpdatum &d) { return isLocation(d); });
        eraseIf(image.iptcData(), [](const Exiv2::Iptcdatum &d) { return isLocation(d); });
    });
    bool readable = false;
    if (clean.isEmpty() || stillSaysWhere(clean, &readable)) {
        clean = blankLocation(contents);
    }
    // Never said to be gone without reading the new file back.
    if (stillSaysWhere(clean, &readable) || !readable) {
        if (error) {
            *error = tr("The location can't be taken out of this kind of file. Save a copy as a JPEG without it from Edit.");
        }
        return false;
    }
    return replace(path, clean, error);
}

bool ImageFile::isFavourite(const QString &path)
{
    char value = 0;
    return getxattr(QFile::encodeName(path).constData(), favouriteName, &value, 1) == 1 && value == '1';
}

bool ImageFile::setFavourite(const QString &path, bool on)
{
    const QByteArray name = QFile::encodeName(path);
    if (on) {
        return setxattr(name.constData(), favouriteName, "1", 1, 0) == 0;
    }
    return removexattr(name.constData(), favouriteName) == 0 || errno == ENODATA;
}

QString ImageFile::importedAs(const QString &path)
{
    char value[512];
    const ssize_t got = getxattr(QFile::encodeName(path).constData(), importedName, value, sizeof(value));
    return got > 0 ? QString::fromUtf8(value, got) : QString();
}

void ImageFile::setImportedAs(const QString &path, const QString &key)
{
    const QByteArray value = key.toUtf8();
    setxattr(QFile::encodeName(path).constData(), importedName, value.constData(), size_t(value.size()), 0);
}

QString ImageFile::thumbnailName(const QString &path)
{
    return QString::fromLatin1(QCryptographicHash::hash(QUrl::fromLocalFile(path).toEncoded(), QCryptographicHash::Md5).toHex()) + QStringLiteral(".png");
}

void ImageFile::forgetThumbnails(const QString &path)
{
    const QString name = thumbnailName(path);
    for (const char *size : {"normal", "large", "x-large", "xx-large"}) {
        QFile::remove(thumbnailRoot() + QLatin1String(size) + QLatin1Char('/') + name);
    }
}
