#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QImage>
#include <QSize>
#include <QString>
#include <QStringList>

// Picture files on disk: which ones Pictures opens, what they say about
// themselves, and the few ways it writes to them. Every write makes the
// whole new file beside the old one and swaps it in at the end, so a crash,
// a full disk or a pulled plug leaves the picture as it was.
namespace ImageFile
{
// By name, so a folder of thousands is sorted out without opening any.
bool isPicture(const QString &name);
// Names of the kinds offered in Open.
QStringList patterns();
bool isRaw(const QString &name);

struct Details {
    // As it is shown, after any turn the camera recorded.
    QSize size;
    // When it was taken, by the camera's clock. Not valid if it doesn't say.
    QDateTime taken;
    QString camera;
    QString lens;
    double aperture = 0;
    // Seconds.
    double exposure = 0;
    int iso = 0;
    double focal = 0;
    bool location = false;
    // More than one page or frame, which saving over it would lose.
    int frames = 1;
    bool animated = false;
    QString kind;
};
// `brief` reads only the size and the date, for the library.
Details details(const QString &path, bool brief = false);

// The picture the right way up in sRGB, no larger than `bounds` when that
// is given. Null with `error` set when it can't be read.
QImage read(const QString &path, const QSize &bounds = {}, QString *error = nullptr);

// Whether Save can write over this file without losing anything it holds.
bool canOverwrite(const QString &path);
// The kind a copy is written as: its own when that can be written.
QString copySuffix(const QString &path);

// Encodes `image` for a file named `target`, with what `original` says about
// the picture (when, where, which camera). Never its small preview or the
// camera's own notes, which can hold the picture as it was before the edit.
QByteArray encode(const QImage &image, const QString &target, const QString &original, QString *error);

// Swaps in new contents, keeping the file's permissions and attributes.
bool replace(const QString &path, const QByteArray &contents, QString *error);
// Writes a file that must not exist yet.
bool create(const QString &path, const QByteArray &contents, QString *error);

// Turns the picture by quarter turns clockwise and writes that back,
// without encoding a JPEG again.
bool turn(const QString &path, int quarters, QString *error);
// Takes out where the picture was taken, and checks that it is gone.
bool removeLocation(const QString &path, QString *error);

bool isFavourite(const QString &path);
bool setFavourite(const QString &path, bool on);
// What an imported picture was called on the camera and how large it was
// there, kept with the file so it is known again after a rename or an edit.
QString importedAs(const QString &path);
void setImportedAs(const QString &path, const QString &key);

// Small previews of the picture other apps and Files have kept.
void forgetThumbnails(const QString &path);
QString thumbnailName(const QString &path);
}
