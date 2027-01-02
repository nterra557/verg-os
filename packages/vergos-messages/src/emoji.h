#pragma once

#include <QString>
#include <QStringList>
#include <QVariantList>

// The emoji there are, with what they are called in the person's language,
// from the lists behind the emoji panel (Win+.) in plasma-desktop-data.
namespace Emoji
{
// [{icon, emoji}], one for each kind.
QVariantList groups();
// By name or by what they stand for.
QStringList find(const QString &words);
}
