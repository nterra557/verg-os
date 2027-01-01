// Gives VERGOS's own apps KDE's crash handler, so a crash leaves the short
// trace Report a problem shows: the functions the app stopped in, never its
// memory (VERGOS's KCrash, build/patches/kcrash). Plasma, KWin and KDE's
// apps already have KCrash loaded and set up their own, so they are left as
// they are. In Files, the Store and others of ours KIO loads KCrash and
// nobody sets it up, so there it is.
//
// KCrash is opened at run time rather than linked: Vergos.UI is a QML
// plugin that KDE programs load too, and their own KCrash set-up must stay
// the only one.

#include <QCoreApplication>
#include <QFileInfo>
#include <QtGlobal>

#include <csignal>
#include <dlfcn.h>

namespace {

constexpr auto kLibrary = "libKF6Crash.so.6";

void installCrashTrace()
{
    if (!QCoreApplication::instance() || qEnvironmentVariableIsSet("KCRASH_AUTO_RESTARTED"))
        return;
    if (void *loaded = dlopen(kLibrary, RTLD_NOW | RTLD_NOLOAD)) {
        dlclose(loaded);
        struct sigaction now;
        if (!QFileInfo(QCoreApplication::applicationFilePath()).fileName().startsWith(QLatin1String("vergos-"))
            || sigaction(SIGSEGV, nullptr, &now) != 0 || (now.sa_flags & SA_SIGINFO) || now.sa_handler != SIG_DFL)
            return;
    }
    void *kcrash = dlopen(kLibrary, RTLD_NOW | RTLD_LOCAL);
    if (!kcrash)
        return;
    // KCrash::initialize(), from the library's stable C++ ABI.
    auto initialize = reinterpret_cast<void (*)()>(dlsym(kcrash, "_ZN6KCrash10initializeEv"));
    if (initialize)
        initialize();
}

}

// Runs when the plugin is loaded, after the application object exists.
Q_COREAPP_STARTUP_FUNCTION(installCrashTrace)
