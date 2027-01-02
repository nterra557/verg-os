#include "packed.h"

#include <QFile>

#include <archive.h>
#include <archive_entry.h>

namespace
{
constexpr size_t blockSize = 128 * 1024;

struct Handle {
    archive *a = archive_read_new();
    Handle() = default;
    ~Handle()
    {
        archive_read_free(a);
    }
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
};

bool openArchive(archive *a, const QString &path)
{
    archive_read_support_filter_all(a);
    archive_read_support_format_zip(a);
    archive_read_support_format_rar(a);
    archive_read_support_format_rar5(a);
    archive_read_support_format_7zip(a);
    archive_read_support_format_tar(a);
    return archive_read_open_filename(a, QFile::encodeName(path).constData(), blockSize) == ARCHIVE_OK;
}

QString nameOf(archive_entry *entry)
{
    if (const char *utf8 = archive_entry_pathname_utf8(entry)) {
        return QString::fromUtf8(utf8);
    }
    return QString::fromLocal8Bit(archive_entry_pathname(entry));
}

bool nextEntry(archive *a, archive_entry **entry)
{
    const int result = archive_read_next_header(a, entry);
    return result == ARCHIVE_OK || result == ARCHIVE_WARN;
}

QByteArray readEntry(archive *a)
{
    QByteArray out;
    const void *data = nullptr;
    size_t size = 0;
    la_int64_t offset = 0;
    for (;;) {
        const int result = archive_read_data_block(a, &data, &size, &offset);
        if (result == ARCHIVE_EOF) {
            return out;
        }
        if (result != ARCHIVE_OK && result != ARCHIVE_WARN) {
            return {};
        }
        if (offset + qint64(size) > Packed::largestFile) {
            return {};
        }
        if (offset > out.size()) {
            out.resize(offset, '\0');
        }
        out.append(static_cast<const char *>(data), qsizetype(size));
    }
}
}

Packed::Listing Packed::list(const QString &path)
{
    Listing out;
    Handle handle;
    if (!openArchive(handle.a, path)) {
        return out;
    }
    archive_entry *entry = nullptr;
    while (nextEntry(handle.a, &entry)) {
        if (archive_entry_filetype(entry) == AE_IFDIR) {
            continue;
        }
        if (archive_entry_is_data_encrypted(entry) > 0) {
            out.locked = true;
        }
        out.names << nameOf(entry);
    }
    if (archive_read_has_encrypted_entries(handle.a) > 0) {
        out.locked = true;
    }
    out.inOrder = (archive_format(handle.a) & ARCHIVE_FORMAT_BASE_MASK) != ARCHIVE_FORMAT_ZIP;
    out.ok = !out.names.isEmpty();
    return out;
}

void Packed::each(const QString &path, const std::function<bool(const QString &)> &wanted,
                  const std::function<bool(const QString &, const QByteArray &)> &take)
{
    Handle handle;
    if (!openArchive(handle.a, path)) {
        return;
    }
    archive_entry *entry = nullptr;
    while (nextEntry(handle.a, &entry)) {
        const QString name = nameOf(entry);
        if (archive_entry_filetype(entry) != AE_IFREG || !wanted(name)) {
            continue;
        }
        if (!take(name, readEntry(handle.a))) {
            return;
        }
    }
}

QByteArray Packed::read(const QString &path, const QString &name)
{
    QByteArray out;
    each(path, [&](const QString &n) { return n == name; }, [&](const QString &, const QByteArray &data) {
        out = data;
        return false;
    });
    return out;
}

QHash<QString, QByteArray> Packed::readAll(const QString &path, const std::function<bool(const QString &)> &wanted)
{
    QHash<QString, QByteArray> out;
    each(path, wanted, [&](const QString &name, const QByteArray &data) {
        out.insert(name, data);
        return true;
    });
    return out;
}

bool Packed::unpackOne(const QString &path, const QString &to)
{
    Handle handle;
    archive_read_support_filter_all(handle.a);
    archive_read_support_format_raw(handle.a);
    archive_entry *entry = nullptr;
    QFile file(to);
    if (archive_read_open_filename(handle.a, QFile::encodeName(path).constData(), blockSize) != ARCHIVE_OK || !nextEntry(handle.a, &entry)
        || !file.open(QIODevice::WriteOnly)) {
        return false;
    }
    const void *data = nullptr;
    size_t size = 0;
    la_int64_t offset = 0;
    for (;;) {
        const int result = archive_read_data_block(handle.a, &data, &size, &offset);
        if (result == ARCHIVE_EOF) {
            return file.flush();
        }
        if (result != ARCHIVE_OK || offset + qint64(size) > largestFile || file.write(static_cast<const char *>(data), qint64(size)) != qint64(size)) {
            return false;
        }
    }
}
