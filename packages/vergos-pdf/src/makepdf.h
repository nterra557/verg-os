#pragma once

#include <QString>

// PostScript, XPS and DVI are descriptions of pages, so they are turned into
// a PDF in the cache and shown like any other.
namespace MakePdf
{
bool wanted(const QString &path);
// The name without a .gz or the like on the end; "" when it has none.
QString insidePacked(const QString &path);
// Runs on a worker thread. Leaves the pages at `to`, or returns why not.
QString make(const QString &path, const QString &to);
}
