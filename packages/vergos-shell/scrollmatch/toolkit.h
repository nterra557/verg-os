/*
    SPDX-FileCopyrightText: 2026 Wild OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QByteArrayView>
#include <QString>

#include <sys/types.h>

namespace Vergos
{

// How much a touchpad scroll is changed on its way to an app, so the same
// movement of the fingers goes about as far everywhere.
//
// Each toolkit turns it into a distance of its own: from 1 pixel for each
// unit in Qt Quick to 12 in Chromium. The distances, and telling the
// toolkit from what the app has loaded, come from ritesh-777's Touchpad
// Speed Control (https://github.com/ritesh-777/touchpad-speed-control-kde),
// measured on KWin 6.3.6.
namespace Toolkit
{
// 1 for an app nothing is known about, or one that is to be left alone.
constexpr double unchanged = 1;

// maps: the process's /proc/PID/maps. linked: the libraries its program
// names. 0 if they say nothing.
double fromLibraries(QByteArrayView maps, QByteArrayView linked);
// By the window's names, lower case, for apps that go their own way. 0 for
// any other.
double fromNames(const QString &names);
// Reads the files of a running process, so not for KWin's main thread.
double ofProcess(pid_t pid);
// The names of the libraries in a 64-bit ELF file's dynamic section.
QByteArrayView linkedNames(QByteArrayView elf);
}

}
