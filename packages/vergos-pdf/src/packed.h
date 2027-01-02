#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

#include <functional>

// Files inside another file: the zip a book or comic comes in, or a RAR, 7z
// or tar. Everything is read into memory or handed over a file at a time;
// names from inside are never used as paths on the disk.
namespace Packed
{
// A single file is never read past this, so a small file that unpacks to an
// enormous one can't fill the memory.
constexpr qint64 largestFile = 256LL * 1024 * 1024;

struct Listing {
    QStringList names;
    // Reading one file means unpacking all those before it.
    bool inOrder = false;
    bool locked = false;
    bool ok = false;
};

Listing list(const QString &path);
QByteArray read(const QString &path, const QString &name);
// Every file wanted() says yes to, in one pass.
QHash<QString, QByteArray> readAll(const QString &path, const std::function<bool(const QString &)> &wanted);
// The same, handed over as each comes out; take() returns false to stop.
void each(const QString &path, const std::function<bool(const QString &)> &wanted, const std::function<bool(const QString &, const QByteArray &)> &take);
// A .gz, .bz2 or .xz of one file, written out to `to`.
bool unpackOne(const QString &path, const QString &to);
}
