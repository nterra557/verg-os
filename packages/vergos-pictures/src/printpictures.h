#pragma once

#include <QQuickWindow>
#include <QStringList>

namespace PrintPictures
{
// One picture to a page, in the Print dialog of VERGOS's apps with the size
// on paper added to its choices. The page beside them shows each one as it
// will come out.
void run(const QStringList &paths, QQuickWindow *window);
}
