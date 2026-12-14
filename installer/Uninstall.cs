// Uninstall.exe: removes what the installer added. Saved games stay.
using System;
using System.Diagnostics;
using System.IO;
using System.Windows.Forms;
using Microsoft.Win32;

static class Uninstall
{
    [STAThread]
    static int Main(string[] args)
    {
        Application.EnableVisualStyles();
        bool quiet = Array.IndexOf(args, "/S") >= 0;
        string dir = null;
        foreach (string a in args) if (a.StartsWith("/REMOVE=")) dir = a.Substring(8);
        string me = Application.ExecutablePath;
        if (dir == null)                     // started from the game folder: run from a copy, so this file can go too
        {
            dir = Path.GetDirectoryName(me);
            if (!File.Exists(Path.Combine(dir, App.ListFile))) { Say(quiet, "The list of installed files is missing, so nothing was removed.", MessageBoxIcon.Warning); return 1; }
            if (App.Running(dir)) { Say(quiet, "Caesar II is running. Close the game first.", MessageBoxIcon.Warning); return 1; }
            if (!quiet && MessageBox.Show("Remove " + App.Name + " from this computer?\n\n" + dir + "\n\nYour saved games are kept.", App.Name, MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return 2;
            string copy = Path.Combine(Path.GetTempPath(), "c2hd_uninstall_" + Guid.NewGuid().ToString("N").Substring(0, 8) + ".exe");
            File.Copy(me, copy);
            ProcessStartInfo i = new ProcessStartInfo(copy, "\"/REMOVE=" + dir + "\"" + (quiet ? " /S" : ""));
            i.UseShellExecute = false; i.WorkingDirectory = Path.GetTempPath();
            Process.Start(i);
            return 0;
        }
        System.Threading.Thread.Sleep(1500);  // let the first copy end
        bool left = Remove(dir);
        foreach (string l in new[] { App.DesktopLink, App.StartLink }) if (Points(l, dir)) try { File.Delete(l); } catch { }
        try
        {
            using (RegistryKey k = Registry.CurrentUser.OpenSubKey(App.Key))
                if (k != null && dir.Equals(k.GetValue("InstallLocation") as string, StringComparison.OrdinalIgnoreCase)) Registry.CurrentUser.DeleteSubKey(App.Key, false);
        }
        catch { }
        Say(quiet, App.Name + " was removed." + (left ? "\n\nYour saved games and other files of your own are still in\n" + dir : ""), MessageBoxIcon.Information);
        return 0;
    }

    static void Say(bool quiet, string s, MessageBoxIcon i) { if (!quiet) MessageBox.Show(s, App.Name, MessageBoxButtons.OK, i); }

    static bool Points(string link, string dir)
    {
        if (!File.Exists(link)) return false;
        object sh = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
        object l = sh.GetType().InvokeMember("CreateShortcut", System.Reflection.BindingFlags.InvokeMethod, null, sh, new object[] { link });
        string t = l.GetType().InvokeMember("WorkingDirectory", System.Reflection.BindingFlags.GetProperty, null, l, null) as string;
        return dir.Equals(t, StringComparison.OrdinalIgnoreCase);
    }

    // deletes the files on the list and the folders that are empty afterwards; true = something is left
    static bool Remove(string dir)
    {
        string list = Path.Combine(dir, App.ListFile);
        if (!File.Exists(list)) return Directory.Exists(dir);
        foreach (string line in File.ReadAllLines(list))
        {
            string[] f = line.Split('|');
            if (f[0].Length == 0 || Path.IsPathRooted(f[0]) || f[0].Contains("..")) continue;
            string p = Path.Combine(dir, f[0]);
            try
            {
                if (!File.Exists(p)) continue;
                if (f.Length > 1 && f[1] != "" && App.Md5(File.ReadAllBytes(p)) != f[1]) continue;   // a saved game the player changed
                File.SetAttributes(p, FileAttributes.Normal);
                File.Delete(p);
            }
            catch { }
        }
        try { File.Delete(Path.Combine(dir, "c2hd.log")); } catch { }
        return !Empty(dir);
    }

    static bool Empty(string d)
    {
        if (!Directory.Exists(d)) return true;
        bool all = true;
        if ((File.GetAttributes(d) & FileAttributes.ReparsePoint) != 0) return false;
        foreach (string s in Directory.GetDirectories(d)) all &= Empty(s);
        if (!all || Directory.GetFiles(d).Length > 0) return false;
        try { Directory.Delete(d); return true; } catch { return false; }
    }
}
