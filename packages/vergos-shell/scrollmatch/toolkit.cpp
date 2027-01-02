/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "toolkit.h"

#include <QFile>

#include <cstring>

namespace Vergos::Toolkit
{

namespace
{
// Pixels for each unit of finger movement that every app is brought to: about
// what Qt Widgets and LibreOffice do by themselves. Browsers go a good deal
// further than this and Qt Quick a good deal less.
constexpr double target = 4;

constexpr double chromium = target * 0.1;
constexpr double firefox = target * 0.105;
constexpr double gtk3 = target * 0.14;
constexpr double qtWidgets = target * 0.22;
constexpr double libreOffice = target * 0.24;
constexpr double gtk4 = target * 0.48;
constexpr double qtQuick = target;

struct Named {
    const char *name;
    double factor;
};
// A scroll is something else here: Windows and other computers count it in
// wheel notches, and games, videos and the like turn or change with it.
const Named named[] = {
    {"vergos-rdp", unchanged},
    {"vergos-winmode", unchanged},
    {"org.vergos.remote", unchanged},
    {"org.vergos.videos", unchanged},
    {"org.vergos.games", unchanged},
    {"steam_app_", unchanged},
    {"gamescope", unchanged},
    {".exe", unchanged},
    // Qt Quick around it, but the text moves by lines as in Qt Widgets.
    {"org.vergos.terminal", qtWidgets},
};

template<typename T>
T at(QByteArrayView data, quint64 offset)
{
    T value{};
    if (offset <= quint64(data.size()) && quint64(data.size()) - offset >= sizeof(T)) {
        std::memcpy(&value, data.data() + offset, sizeof(T));
    }
    return value;
}
}

double fromNames(const QString &names)
{
    for (const Named &app : named) {
        if (names.contains(QLatin1String(app.name))) {
            return app.factor;
        }
    }
    return 0;
}

double fromLibraries(QByteArrayView maps, QByteArrayView linked)
{
    if (maps.contains("chrome_100_percent.pak") || maps.contains("libcef.so") || maps.contains("libQt6WebEngineCore")) {
        return chromium;
    }
    if (maps.contains("libxul.so")) {
        return firefox;
    }
    // It scrolls by its own rules, whichever toolkit draws its window.
    if (maps.contains("libmergedlo.so") || maps.contains("libvcllo.so")) {
        return libreOffice;
    }
    // What the program names comes before what is loaded: the style alone
    // brings Qt Quick into every Qt app.
    if (linked.contains("libQt6Quick.so")) {
        return qtQuick;
    }
    if (linked.contains("libQt6Widgets.so") || linked.contains("libQt5Widgets.so")) {
        return qtWidgets;
    }
    // A script's program is its interpreter, which names neither.
    const bool qt = maps.contains("libQt");
    if (linked.contains("libgtk-4.so") || (maps.contains("libgtk-4.so") && !qt)) {
        return gtk4;
    }
    if (linked.contains("libgtk-3.so") || (maps.contains("libgtk-3.so") && !qt)) {
        return gtk3;
    }
    return 0;
}

QByteArrayView linkedNames(QByteArrayView elf)
{
    if (!elf.startsWith("\x7f"
                        "ELF\x02\x01")) {
        return {};
    }
    const quint64 sections = at<quint64>(elf, 40);
    const quint64 size = at<quint16>(elf, 58);
    const quint64 count = at<quint16>(elf, 60);
    for (quint64 i = 0; i < count; ++i) {
        const quint64 section = sections + i * size;
        constexpr quint32 dynamic = 6;
        if (at<quint32>(elf, section + 4) != dynamic) {
            continue;
        }
        const quint64 names = sections + at<quint32>(elf, section + 40) * size;
        const quint64 from = at<quint64>(elf, names + 24);
        const quint64 length = at<quint64>(elf, names + 32);
        if (from > quint64(elf.size()) || length > quint64(elf.size()) - from) {
            return {};
        }
        return elf.sliced(from, length);
    }
    return {};
}

double ofProcess(pid_t pid)
{
    const QString folder = QStringLiteral("/proc/%1/").arg(pid);
    QFile maps(folder + QStringLiteral("maps"));
    if (pid <= 0 || !maps.open(QIODevice::ReadOnly)) {
        return 0;
    }
    const QByteArray loaded = maps.readAll();
    QFile program(folder + QStringLiteral("exe"));
    QByteArrayView linked;
    if (program.open(QIODevice::ReadOnly)) {
        if (const uchar *bytes = program.map(0, program.size())) {
            linked = linkedNames(QByteArrayView(bytes, program.size()));
        }
    }
    return fromLibraries(loaded, linked);
}

}
