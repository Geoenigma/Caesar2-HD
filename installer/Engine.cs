// The install itself: the same steps as make_install.ps1, without needing PowerShell, Python or a mounted disc.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using Microsoft.Win32;

static class App
{
    public const string Name = "Caesar II HD";
    public const string Launcher = "Caesar2HD.exe";
    public const string ListFile = "installed_files.txt";   // what the uninstaller may delete
    public const string UninstallExe = "Uninstall.exe";
    public const string Key = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\Caesar2HD";
    public const string Site = "https://github.com/Geoenigma/Caesar2-HD";

    public static string Version
    {
        get { return ((AssemblyInformationalVersionAttribute)Attribute.GetCustomAttribute(Assembly.GetExecutingAssembly(), typeof(AssemblyInformationalVersionAttribute))).InformationalVersion; }
    }
    public static Stream Resource(string n) { return Assembly.GetExecutingAssembly().GetManifestResourceStream(n); }
    public static string Hex(byte[] h) { return BitConverter.ToString(h).Replace("-", "").ToLowerInvariant(); }
    public static string Md5(byte[] b) { using (MD5 m = MD5.Create()) return Hex(m.ComputeHash(b)); }
    public static string DesktopLink { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), Name + ".lnk"); } }
    public static string StartLink { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), Name + ".lnk"); } }

    // the game of this folder, when it is running
    public static bool Running(string dir)
    {
        foreach (string n in new[] { "CAESAR2", "CAESAR2_WIDE", "Caesar2HD" })
            foreach (Process p in Process.GetProcessesByName(n))
                try { if (Path.GetDirectoryName(p.MainModule.FileName).Equals(dir, StringComparison.OrdinalIgnoreCase)) return true; }
                catch { }
        return false;
    }
}

class Engine
{
    const string GameHash = "af6401537c103290bf5cdbd205621f01c4d88f0a25c28584fd7c70e19f84dd01";
    public Action<int, string> Progress = delegate { };
    readonly SortedDictionary<string, string> made = new SortedDictionary<string, string>(StringComparer.OrdinalIgnoreCase);   // relative path -> MD5 for saved games, "" for the rest
    string dest, work;

    // null when the disc is the right one, else the reason
    public static string Check(string source)
    {
        try
        {
            using (Disc d = Disc.Open(source))
            {
                const string exe = @"C2WIN95\HD\CAESAR2.EXE";
                if (!d.Has(exe)) return "This is not a Caesar II disc for Windows 95.";
                using (SHA256 s = SHA256.Create())
                    if (App.Hex(s.ComputeHash(d.Read(exe))) != GameHash) return "This disc holds a different version. Version 1.01 for Windows 95 is needed.";
                foreach (string n in new[] { @"CD.DAT", @"System\WING\WING32.DL_" })
                    if (!d.Has(n)) return "The disc is incomplete: " + n + " is missing.";
            }
            return null;
        }
        catch (UserError e) { return e.Message.Replace("\n", " "); }
        catch (Exception e) { return "The disc cannot be read: " + e.Message; }
    }

    public void Run(string source, string target, bool desktop, bool start, bool register)
    {
        if (!Environment.Is64BitOperatingSystem) throw new UserError("The installer needs a 64-bit version of Windows 10 or 11.");
        dest = Path.GetFullPath(target).TrimEnd('\\');
        if (App.Running(dest)) throw new UserError("Caesar II is running from this folder. Close the game and try again.");
        bool created = !Directory.Exists(dest);
        work = Path.Combine(Path.GetTempPath(), "c2hd_" + Guid.NewGuid().ToString("N"));
        bool ok = false;
        try
        {
            Directory.CreateDirectory(dest);
            Directory.CreateDirectory(work);
            DriveInfo drive = new DriveInfo(Path.GetPathRoot(dest));
            if (drive.AvailableFreeSpace < 400L << 20) throw new UserError("There is not enough free space on drive " + drive.Name + " (400 MB needed).");
            using (Disc d = Disc.Open(source)) CopyGame(d);
            Unpack();
            Patch();
            Manual();
            Finish(desktop, start, register);
            ok = true;
        }
        finally
        {
            try { Directory.Delete(work, true); } catch { }
            if (!ok && created) try { Directory.Delete(dest, true); } catch { }   // only a folder this run made
        }
        Progress(100, "Done");
    }

    // ---- files -------------------------------------------------------------------------------------
    // The player's own: kept when the folder already holds them.
    static bool Keep(string rel)
    {
        string r = rel.ToUpperInvariant();
        return r.StartsWith("SAVE\\") || r == "CAESAR2.INF" || r == "HISTORY.DAT" || r == "C2HD.INI";
    }
    void Write(string rel, byte[] data)
    {
        string p = Path.Combine(dest, rel);
        bool save = rel.StartsWith("SAVE\\", StringComparison.OrdinalIgnoreCase);
        made[rel] = save ? App.Md5(data) : "";
        if (File.Exists(p))
        {
            if (Keep(rel)) return;
            File.SetAttributes(p, FileAttributes.Normal);
        }
        else Directory.CreateDirectory(Path.GetDirectoryName(p));
        File.WriteAllBytes(p, data);
    }

    void CopyGame(Disc d)
    {
        // the game folder is the disc's HD folder; media go to C2Win95\, where the game looks when no CD drive is set
        List<string[]> todo = new List<string[]>();
        foreach (string f in d.List(@"C2WIN95\HD")) if (!f.Equals("CAESAR2.EXE", StringComparison.OrdinalIgnoreCase)) todo.Add(new[] { @"C2WIN95\HD\" + f, f });
        foreach (string s in new[] { "DATA", "PL8", "RAW", "SMK" })
            foreach (string f in d.List(@"C2WIN95\" + s)) todo.Add(new[] { @"C2WIN95\" + s + "\\" + f, @"C2Win95\" + s + "\\" + f });
        foreach (string f in d.List(@"C2WIN95\SAVE")) todo.Add(new[] { @"C2WIN95\SAVE\" + f, @"SAVE\" + f });
        todo.Add(new[] { "CD.DAT", "CD.DAT" });
        // the game also opens these from data\, with no second place to look
        foreach (string f in new[] { "C2_START.DAT", "NTEXTS.TXT" }) todo.Add(new[] { @"C2WIN95\HD\" + f, @"data\" + f });
        foreach (string f in d.List(@"C2WIN95\DATA"))
        {
            string x = Path.GetExtension(f).ToUpperInvariant();
            if (f.IndexOf('\\') < 0 && (x == ".LBM" || x == ".PAL")) todo.Add(new[] { @"C2WIN95\DATA\" + f, @"data\" + f });
        }
        long all = 1, done = 0;
        foreach (string[] t in todo) all += d.Size(t[0]);
        foreach (string[] t in todo)
        {
            Progress((int)(45 * done / all), "Copying the game from your disc");
            Write(t[1], d.Read(t[0]));
            done += d.Size(t[0]);
        }
        File.WriteAllBytes(Path.Combine(work, "CAESAR2.EXE"), d.Read(@"C2WIN95\HD\CAESAR2.EXE"));
        File.WriteAllBytes(Path.Combine(work, "WING32.DL_"), d.Read(@"System\WING\WING32.DL_"));
    }

    void Unpack()
    {
        using (Stream s = App.Resource("payload.zip"))
        using (ZipArchive z = new ZipArchive(s, ZipArchiveMode.Read))
        {
            int i = 0;
            foreach (ZipArchiveEntry e in z.Entries)
            {
                Progress(45 + 22 * i++ / z.Entries.Count, "Adding the HD pictures");
                string n = e.FullName.Replace('/', '\\');
                byte[] b = new byte[e.Length];
                using (Stream r = e.Open()) for (int at = 0; at < b.Length; ) { int k = r.Read(b, at, b.Length - at); if (k <= 0) throw new InvalidDataException("The installer file is damaged. Download it again."); at += k; }
                if (n.StartsWith("game\\")) Write(n.Substring(5), b);
                else
                {
                    string p = Path.Combine(work, n);
                    Directory.CreateDirectory(Path.GetDirectoryName(p));
                    File.WriteAllBytes(p, b);
                }
            }
        }
    }

    void Patch()
    {
        Progress(68, "Preparing the game for modern Windows");
        // the shipped speed table runs a year in a third of a second on today's computers
        Python("tools\\tune_speed.py", Path.Combine(dest, "data\\C2_START.DAT"));
        Exec(Path.Combine(Environment.SystemDirectory, "expand.exe"), work, "WING32.DL_", "WING32.DLL");   // bare names: expand.exe cannot open paths with accents
        byte[] w = File.ReadAllBytes(Path.Combine(work, "WING32.DLL"));
        if (w.Length < 0xA57 || w[0xA55] != 0x75 || w[0xA56] != 0x11) throw new UserError("WING32.DLL on the disc is not the expected version.");
        w[0xA55] = w[0xA56] = 0x90;         // drop its "must live in the system directory" check
        Write("WING32.DLL", w);
        foreach (string exe in new[] { "CAESAR2.EXE", "CAESAR2_WIDE.EXE" })
        {
            string o = Path.Combine(work, "out_" + exe);
            if (exe == "CAESAR2.EXE") Python("patches\\patch_exe.py", Path.Combine(work, "CAESAR2.EXE"), o);
            else Python("patches\\patch_exe.py", Path.Combine(work, "CAESAR2.EXE"), o, "--widescreen");
            Write(exe, File.ReadAllBytes(o));
        }
    }

    void Manual()
    {
        // the manual's pictures are the game's own, so they are made here from the player's disc
        string root = Path.Combine(work, "man");
        Progress(72, "Making the illustrated manual");
        Python("tools\\export_buildings.py", dest, Path.Combine(root, "BuildingExport"), "--zooms", "0");
        Progress(76, "Making the illustrated manual");
        Python("tools\\export_manual_assets.py", dest, Path.Combine(root, "AssetExport"));
        Progress(94, "Making the illustrated manual");
        Python("tools\\make_manual_images.py", root);
        string img = Path.Combine(root, "Manual\\img");
        foreach (string f in Directory.GetFiles(img, "*", SearchOption.AllDirectories)) Write("Manual\\img\\" + f.Substring(img.Length + 1), File.ReadAllBytes(f));
        string info = Path.Combine(work, "c2info.txt");
        Python("tools\\hd\\make_info.py", Path.Combine(dest, "C2Win95\\DATA\\C2.HLP"), Path.Combine(work, "Manual"), info);
        Write("c2info.txt", File.ReadAllBytes(info));
    }

    void Finish(bool desktop, bool start, bool register)
    {
        Progress(97, "Finishing");
        using (Stream s = App.Resource(App.UninstallExe))
        using (MemoryStream m = new MemoryStream()) { s.CopyTo(m); Write(App.UninstallExe, m.ToArray()); }
        made[App.ListFile] = "";
        string list = Path.Combine(dest, App.ListFile);
        if (File.Exists(list))               // an update keeps what earlier versions installed on the list
            foreach (string l in File.ReadAllLines(list)) { string[] f = l.Split('|'); if (!made.ContainsKey(f[0])) made[f[0]] = f.Length > 1 ? f[1] : ""; }
        StringBuilder b = new StringBuilder();
        foreach (KeyValuePair<string, string> k in made) b.Append(k.Key).Append('|').Append(k.Value).Append("\r\n");
        File.WriteAllText(list, b.ToString(), Encoding.UTF8);
        if (desktop) Link(App.DesktopLink);
        if (start) Link(App.StartLink);
        if (register)
            using (RegistryKey k = Registry.CurrentUser.CreateSubKey(App.Key))
            {
                string un = "\"" + Path.Combine(dest, App.UninstallExe) + "\"";
                k.SetValue("DisplayName", App.Name);
                k.SetValue("DisplayVersion", App.Version);
                k.SetValue("DisplayIcon", Path.Combine(dest, App.UninstallExe));
                k.SetValue("Publisher", "Caesar2-HD");
                k.SetValue("URLInfoAbout", App.Site);
                k.SetValue("InstallLocation", dest);
                k.SetValue("UninstallString", un);
                k.SetValue("QuietUninstallString", un + " /S");
                k.SetValue("EstimatedSize", 180 * 1024, RegistryValueKind.DWord);
                k.SetValue("NoModify", 1, RegistryValueKind.DWord);
                k.SetValue("NoRepair", 1, RegistryValueKind.DWord);
            }
    }

    void Link(string file)
    {
        Type t = Type.GetTypeFromProgID("WScript.Shell");
        object sh = Activator.CreateInstance(t);
        object l = t.InvokeMember("CreateShortcut", BindingFlags.InvokeMethod, null, sh, new object[] { file });
        string[,] v = { { "TargetPath", Path.Combine(dest, App.Launcher) }, { "WorkingDirectory", dest }, { "IconLocation", Path.Combine(dest, App.UninstallExe) + ",0" }, { "Description", App.Name } };
        for (int i = 0; i < 4; i++) l.GetType().InvokeMember(v[i, 0], BindingFlags.SetProperty, null, l, new object[] { v[i, 1] });
        l.GetType().InvokeMember("Save", BindingFlags.InvokeMethod, null, l, null);
    }

    // ---- helper programs ---------------------------------------------------------------------------
    void Python(string script, params string[] a)
    {
        List<string> l = new List<string> { "-X", "utf8", "-I", Path.Combine(work, script) };
        l.AddRange(a);
        Exec(Path.Combine(work, "python\\python.exe"), work, l.ToArray());
    }

    static void Exec(string exe, string dir, params string[] a)
    {
        StringBuilder line = new StringBuilder();
        foreach (string s in a) line.Append('"').Append(s.TrimEnd('\\')).Append("\" ");
        ProcessStartInfo i = new ProcessStartInfo(exe, line.ToString());
        i.UseShellExecute = false; i.CreateNoWindow = true; i.WorkingDirectory = dir;
        i.RedirectStandardOutput = i.RedirectStandardError = true;
        StringBuilder log = new StringBuilder();
        using (Process p = new Process())
        {
            p.StartInfo = i;
            DataReceivedEventHandler h = delegate(object o, DataReceivedEventArgs e) { if (e.Data != null) lock (log) log.AppendLine(e.Data); };
            p.OutputDataReceived += h; p.ErrorDataReceived += h;
            p.Start(); p.BeginOutputReadLine(); p.BeginErrorReadLine();
            p.WaitForExit();
            if (p.ExitCode != 0)
            {
                string s = log.ToString().Trim();
                throw new Exception(Path.GetFileName(a[0] == "-X" ? a[3] : exe) + " failed (" + p.ExitCode + "): " + s.Substring(Math.Max(0, s.Length - 600)));
            }
        }
    }
}
