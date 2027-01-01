#include "makepdf.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace
{
// Long enough for a thesis on a slow laptop, and an end for a PostScript
// program that never finishes.
constexpr int longest = 180'000;

QString suffixOf(const QString &path)
{
    return QFileInfo(path).suffix().toLower();
}

bool run(const QString &program, const QStringList &arguments, const QString &folder)
{
    QProcess process;
    process.setWorkingDirectory(folder);
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, arguments);
    if (!process.waitForFinished(longest)) {
        process.kill();
        process.waitForFinished(2000);
        return false;
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}
}

bool MakePdf::wanted(const QString &path)
{
    static const QStringList endings{QStringLiteral("ps"), QStringLiteral("eps"), QStringLiteral("epsi"), QStringLiteral("epsf"),
                                     QStringLiteral("xps"), QStringLiteral("oxps"), QStringLiteral("dvi")};
    return endings.contains(suffixOf(path));
}

QString MakePdf::insidePacked(const QString &path)
{
    static const QStringList endings{QStringLiteral("gz"), QStringLiteral("bz2"), QStringLiteral("xz")};
    if (!endings.contains(suffixOf(path))) {
        return {};
    }
    const QString inside = path.left(path.size() - suffixOf(path).size() - 1);
    static const QStringList kinds{QStringLiteral("pdf"), QStringLiteral("ps"), QStringLiteral("eps"), QStringLiteral("dvi"), QStringLiteral("djvu"),
                                   QStringLiteral("fb2")};
    return kinds.contains(suffixOf(inside)) ? QFileInfo(inside).fileName() : QString();
}

QString MakePdf::make(const QString &path, const QString &to)
{
    const QString kind = suffixOf(path);
    const QTemporaryDir folder;
    if (!QFileInfo::exists(path)) {
        return QCoreApplication::translate("MakePdf", "The file couldn't be found.");
    }
    bool made = false;
    if (kind == QLatin1String("xps") || kind == QLatin1String("oxps")) {
        made = run(QStringLiteral("xpstopdf"), {path, to}, folder.path());
    } else if (kind == QLatin1String("dvi")) {
        if (QStandardPaths::findExecutable(QStringLiteral("dvipdfmx")).isEmpty()) {
            return QCoreApplication::translate("MakePdf", "A DVI file needs TeX's own lettering to be shown. Install TeX Live, then open it again.");
        }
        made = run(QStringLiteral("dvipdfmx"), {QStringLiteral("-q"), QStringLiteral("-o"), to, path}, folder.path());
    } else {
        // -dSAFER keeps the program in the file from reading or writing
        // anything but the pages.
        QStringList arguments{QStringLiteral("-q"),       QStringLiteral("-dSAFER"), QStringLiteral("-dBATCH"),
                              QStringLiteral("-dNOPAUSE"), QStringLiteral("-sDEVICE=pdfwrite"), QStringLiteral("-sOutputFile=") + QString(to).replace(QLatin1Char('%'), QLatin1String("%%"))};
        if (kind != QLatin1String("ps")) {
            arguments << QStringLiteral("-dEPSCrop");
        }
        arguments << QStringLiteral("-f") << path;
        made = run(QStringLiteral("gs"), arguments, folder.path());
    }
    return made && QFileInfo(to).size() > 0 ? QString()
                                            : QCoreApplication::translate("MakePdf", "This file is damaged, or isn't a kind Reader knows.");
}
