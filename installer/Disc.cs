// Reads the owner's Caesar II disc: a CD image (.iso, .bin, .cue, .img, .mdf), a CD drive or a folder.
// Nothing is mounted and nothing is ever written to the disc or the image.
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;

abstract class Disc : IDisposable
{
    // files under "folder" (with sub-folders), as paths relative to it
    public abstract List<string> List(string folder);
    public abstract bool Has(string path);
    public abstract long Size(string path);
    public abstract byte[] Read(string path);
    public virtual void Dispose() { }

    public static Disc Open(string path)
    {
        if (Directory.Exists(path)) return new FolderDisc(path);
        if (!File.Exists(path)) throw new UserError("There is no file or folder called\n" + path);
        if (Path.GetExtension(path).Equals(".cue", StringComparison.OrdinalIgnoreCase))
        {
            Match m = Regex.Match(File.ReadAllText(path, Encoding.Default), "FILE\\s+\"?(.+?)\"?\\s+(BINARY|MOTOROLA|WAVE)", RegexOptions.IgnoreCase);
            if (!m.Success) throw new UserError("This .cue file does not name an image file. Choose the .bin file instead.");
            string bin = Path.Combine(Path.GetDirectoryName(path), Path.GetFileName(m.Groups[1].Value));
            if (!File.Exists(bin)) throw new UserError("The image that belongs to this .cue file is missing:\n" + bin);
            path = bin;
        }
        return new ImageDisc(path);
    }
}

class UserError : Exception { public UserError(string s) : base(s) { } }

class FolderDisc : Disc
{
    readonly string root;
    public FolderDisc(string r) { root = r; }
    public override List<string> List(string folder)
    {
        List<string> o = new List<string>();
        string d = Path.GetFullPath(Path.Combine(root, folder)).TrimEnd('\\');
        if (Directory.Exists(d))
            foreach (string f in Directory.GetFiles(d, "*", SearchOption.AllDirectories)) o.Add(f.Substring(d.Length + 1));
        return o;
    }
    public override bool Has(string p) { return File.Exists(Path.Combine(root, p)); }
    public override long Size(string p) { return new FileInfo(Path.Combine(root, p)).Length; }
    public override byte[] Read(string p) { return File.ReadAllBytes(Path.Combine(root, p)); }
}

class ImageDisc : Disc   // ISO 9660, with the Joliet names Windows shows when there are any
{
    class Entry { public string Path; public uint Lba; public uint Size; }
    readonly FileStream f;
    int sector, head;                       // bytes per sector in the image, and bytes before its 2048 data bytes
    readonly Dictionary<string, Entry> files = new Dictionary<string, Entry>(StringComparer.OrdinalIgnoreCase);

    public ImageDisc(string path)
    {
        f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
        try
        {
            int[,] kinds = { { 2048, 0 }, { 2352, 16 }, { 2352, 24 }, { 2336, 8 }, { 2448, 16 }, { 2448, 24 } };
            bool ok = false;
            for (int k = 0; k < kinds.GetLength(0) && !ok; k++)
            {
                sector = kinds[k, 0]; head = kinds[k, 1];
                ok = f.Length >= 17L * sector && Magic(Data(16, 2048));
            }
            if (!ok) throw new UserError("This file is not a CD image the installer can read.\nUse an .iso, .bin or .cue image of your disc.");
            byte[] vol = null;
            bool joliet = false;
            for (uint s = 16; s < 48; s++)
            {
                byte[] d = Data(s, 2048);
                if (!Magic(d) || d[0] == 255) break;
                if (d[0] == 1 && vol == null) vol = d;
                if (d[0] == 2 && d[88] == 0x25 && d[89] == 0x2F) { vol = d; joliet = true; }
            }
            if (vol == null) throw new UserError("This CD image has no file list. It may be damaged.");
            Walk(BitConverter.ToUInt32(vol, 158), BitConverter.ToUInt32(vol, 166), "", joliet, 0);
        }
        catch { f.Dispose(); throw; }
    }

    static bool Magic(byte[] d) { return Encoding.ASCII.GetString(d, 1, 5) == "CD001"; }

    byte[] Data(uint lba, uint size)
    {
        byte[] o = new byte[size];
        int done = 0;
        if (sector == 2048)                  // plain image: one read
        {
            f.Position = (long)lba * 2048;
            while (done < size) { int n = f.Read(o, done, (int)size - done); if (n <= 0) throw Short(); done += n; }
            return o;
        }
        while (done < size)
        {
            f.Position = (long)lba++ * sector + head;
            int end = Math.Min((int)size, done + 2048);
            while (done < end) { int n = f.Read(o, done, end - done); if (n <= 0) throw Short(); done += n; }
        }
        return o;
    }
    static UserError Short() { return new UserError("The CD image ends too early. It is probably an incomplete copy."); }

    void Walk(uint lba, uint size, string dir, bool joliet, int depth)
    {
        if (depth > 16 || size > 16 << 20) throw new UserError("The CD image has a damaged file list.");
        byte[] d = Data(lba, size);
        for (int p = 0; p < d.Length; )
        {
            int len = d[p];
            if (len == 0) { p = (p / 2048 + 1) * 2048; continue; }
            if (len < 34 || p + len > d.Length || 33 + d[p + 32] > len) throw new UserError("The CD image has a damaged file list.");
            int n = d[p + 32];
            if (!(n == 1 && d[p + 33] < 2))  // not "." or ".."
            {
                string name = (joliet ? Encoding.BigEndianUnicode : Encoding.ASCII).GetString(d, p + 33, n);
                int v = name.IndexOf(';');
                if (v >= 0) name = name.Substring(0, v);
                name = name.TrimEnd('.');
                if (name.Length == 0 || name.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0) throw new UserError("The CD image has a damaged file list.");
                uint at = BitConverter.ToUInt32(d, p + 2) + d[p + 1], bytes = BitConverter.ToUInt32(d, p + 10);
                if ((d[p + 25] & 2) != 0) Walk(at, bytes, dir + name + "\\", joliet, depth + 1);
                else { Entry e = new Entry(); e.Path = dir + name; e.Lba = at; e.Size = bytes; files[e.Path] = e; }
            }
            p += len;
        }
    }

    public override List<string> List(string folder)
    {
        string pre = folder.TrimEnd('\\') + "\\";
        List<string> o = new List<string>();
        foreach (Entry e in files.Values)
            if (e.Path.StartsWith(pre, StringComparison.OrdinalIgnoreCase)) o.Add(e.Path.Substring(pre.Length));
        return o;
    }
    public override bool Has(string p) { return files.ContainsKey(p); }
    public override long Size(string p) { return files[p].Size; }
    public override byte[] Read(string p)
    {
        Entry e;
        if (!files.TryGetValue(p, out e)) throw new UserError("The disc has no file " + p + ".");
        return Data(e.Lba, e.Size);
    }
    public override void Dispose() { f.Dispose(); }
}
