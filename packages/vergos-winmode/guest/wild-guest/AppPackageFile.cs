using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Threading;

namespace Vergos.Guest
{
    // A Windows app package someone opened (.msix, .appx, and the bundles
    // that hold one for each kind of processor). Windows' App Installer
    // shows what it is and who made it, installs it with what it depends
    // on, and says why when it can't, such as a package nobody signed.
    //
    // The part of Windows that installs packages is a service, which the
    // drive shared through Remote Desktop isn't there for. So the package is
    // copied onto Windows' own disk first and App Installer opens the copy.
    static class AppPackageFile
    {
        const string Installer = "AppInstaller";
        static readonly object counting = new object();
        // Packages being copied by this process.
        static int copying;

        public static bool Is(string path)
        {
            if (string.IsNullOrEmpty(path)) return false;
            foreach (string end in new[] { ".msix", ".appx", ".msixbundle", ".appxbundle" })
            {
                if (path.EndsWith(end, StringComparison.OrdinalIgnoreCase)) return true;
            }
            return false;
        }

        // Answers at once: a package can be hundreds of megabytes, and the
        // copy goes on by itself, keeping its process until it is done.
        public static Dictionary<string, object> Open(string path, string package)
        {
            lock (counting) { copying++; }
            var copy = new Thread(delegate ()
            {
                try
                {
                    string copied = package;
                    try { copied = OnWindowsDisk(package); }
                    catch (Exception e) { Log.Write("package not copied: " + e.Message); }
                    Process.Start(new ProcessStartInfo(copied, "") { UseShellExecute = true });
                }
                catch (Exception e)
                {
                    Log.Write("package: " + Path.GetFileName(package) + ": " + e.Message);
                }
                finally
                {
                    SessionHelper.Started(path, 0);
                    lock (counting) { copying--; }
                }
            });
            copy.IsBackground = false;
            copy.Start();
            return SessionHelper.Message("launched", "pid", 0L, "warm", false);
        }

        // App Installer keeps one process for every package opened, so one
        // from before this package counts too.
        public static long Running()
        {
            lock (counting) { if (copying > 0) return 1; }
            int session = Process.GetCurrentProcess().SessionId;
            long count = 0;
            foreach (var p in Process.GetProcessesByName(Installer))
            {
                try
                {
                    if (p.SessionId == session) count++;
                }
                catch (Exception) { }
            }
            return count;
        }

        static string OnWindowsDisk(string package)
        {
            string folder = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), @"VERGOS\Packages");
            Directory.CreateDirectory(folder);
            // Earlier ones are done with once App Installer has closed.
            if (Process.GetProcessesByName(Installer).Length == 0)
            {
                foreach (string old in Directory.GetFiles(folder, "*", SearchOption.TopDirectoryOnly))
                {
                    try { File.Delete(old); }
                    catch (Exception) { }
                }
            }
            string copy = Path.Combine(folder, Path.GetFileName(package));
            File.Copy(package, copy, true);
            return copy;
        }
    }
}
