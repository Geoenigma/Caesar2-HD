// The installer window, and the command line:  Setup.exe /S "/CD=<image, drive or folder>" ["/DIR=<folder>"] [/NOSHORTCUTS] [/NOREGISTER]
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

static class Setup
{
    [STAThread]
    static int Main(string[] args)
    {
        string cd = null, dir = DefaultDir();
        bool quiet = false, links = true, reg = true;
        foreach (string a in args)
        {
            string u = a.ToUpperInvariant();
            if (u == "/S") quiet = true;
            else if (u == "/NOSHORTCUTS") links = false;
            else if (u == "/NOREGISTER") reg = false;
            else if (u.StartsWith("/CD=")) cd = a.Substring(4);
            else if (u.StartsWith("/DIR=")) dir = a.Substring(5);
        }
        if (!quiet)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new SetupForm(cd ?? FindDisc(), dir, links, reg));
            return 0;
        }
        try
        {
            string bad = cd == null ? "No disc given (/CD=...)." : Engine.Check(cd);
            if (bad != null) throw new UserError(bad);
            new Engine().Run(cd, dir, links, links, reg);
            Log("Installed to " + dir);
            return 0;
        }
        catch (Exception e) { Log("Failed: " + e); return 1; }
    }

    public static string LogFile { get { return Path.Combine(Path.GetTempPath(), "Caesar2-HD-Setup.log"); } }
    public static void Log(string s) { try { File.AppendAllText(LogFile, DateTime.Now.ToString("s") + "  " + App.Version + "  " + s + "\r\n"); } catch { } }

    static string DefaultDir()
    {
        // the game writes its saves next to itself, so it needs a folder the player may write to
        string p = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", App.Name);
        foreach (char c in p) if (c > 126) return Path.Combine(Path.GetPathRoot(Environment.SystemDirectory), "Games", App.Name);   // the 1995 game cannot open such paths
        return p;
    }

    // a disc in a drive, or an image next to the installer
    static string FindDisc()
    {
        try
        {
            foreach (DriveInfo d in DriveInfo.GetDrives())
                if (d.DriveType == DriveType.CDRom && d.IsReady && File.Exists(Path.Combine(d.Name, @"C2WIN95\HD\CAESAR2.EXE"))) return d.Name;
            string here = Path.GetDirectoryName(Application.ExecutablePath);
            foreach (string x in new[] { "*.iso", "*.cue", "*.bin", "*.img", "*.mdf" })
                foreach (string f in Directory.GetFiles(here, x)) if (Engine.Check(f) == null) return f;
        }
        catch { }
        return "";
    }
}

class SetupForm : Form
{
    static readonly Color Ink = Color.FromArgb(48, 35, 26), Soft = Color.FromArgb(116, 98, 82), Paper = Color.FromArgb(247, 242, 231),
        Red = Color.FromArgb(128, 24, 20), Gold = Color.FromArgb(204, 166, 84), Good = Color.FromArgb(44, 106, 52);
    readonly float k;
    readonly TextBox disc = new TextBox(), folder = new TextBox();
    readonly Label discState = new Label(), step = new Label(), headline = new Label(), detail = new Label();
    readonly CheckBox desktop = new CheckBox(), start = new CheckBox();
    readonly Panel choose = new Panel(), busy = new Panel(), done = new Panel();
    readonly Bar bar = new Bar();
    readonly RomanButton go = new RomanButton(true), play = new RomanButton(true), close = new RomanButton(false);
    readonly System.Windows.Forms.Timer wait = new System.Windows.Forms.Timer(), creep = new System.Windows.Forms.Timer();
    readonly bool register;
    bool working, finished;
    int checking, target;

    int S(int v) { return (int)Math.Round(v * k); }

    public SetupForm(string cd, string dir, bool links, bool reg)
    {
        register = reg;
        using (Graphics g = Graphics.FromHwnd(IntPtr.Zero)) k = g.DpiX / 96f;
        AutoScaleMode = AutoScaleMode.None;
        Text = App.Name + " Setup";
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        FormBorderStyle = FormBorderStyle.FixedSingle; MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        ClientSize = new Size(S(680), S(540));
        BackColor = Paper; ForeColor = Ink; Font = new Font("Segoe UI", 9.75f);
        DoubleBuffered = true;

        Banner top = new Banner();
        top.SetBounds(0, 0, ClientSize.Width, S(176));
        Controls.Add(top);
        foreach (Panel p in new[] { choose, busy, done }) { p.SetBounds(0, S(180), ClientSize.Width, S(290)); p.BackColor = Paper; Controls.Add(p); }
        busy.Visible = done.Visible = false;

        // ---- choices
        Title(choose, "Your Caesar II disc", 18);
        Pick(choose, disc, 48, "Image file…", BrowseImage, "Drive…", BrowseDrive);
        discState.SetBounds(S(32), S(82), S(616), S(22)); discState.ForeColor = Soft; choose.Controls.Add(discState);
        Title(choose, "Install to", 122);
        Pick(choose, folder, 152, "Change…", BrowseFolder, null, null);
        Check(desktop, "Put a shortcut on the desktop", 32, links); Check(start, "Add to the Start menu", 300, links);
        Label need = Text2(choose, "About 180 MB. Your disc is only read, never changed. No part of the original game is in this installer.", 32, 238, 616, 24);
        need.ForeColor = Soft;

        // ---- progress
        step.SetBounds(S(32), S(70), S(616), S(32)); step.Font = new Font("Georgia", 14f); busy.Controls.Add(step);
        bar.SetBounds(S(32), S(112), S(616), S(16)); busy.Controls.Add(bar);
        Text2(busy, "This takes about a minute.", 32, 140, 616, 24).ForeColor = Soft;

        // ---- result
        headline.SetBounds(S(32), S(40), S(616), S(40)); headline.Font = new Font("Georgia", 18f); headline.ForeColor = Red; done.Controls.Add(headline);
        detail.SetBounds(S(32), S(90), S(616), S(190)); done.Controls.Add(detail);

        // ---- buttons
        Panel foot = new Panel();
        foot.SetBounds(0, S(470), ClientSize.Width, S(70)); foot.BackColor = Color.FromArgb(236, 227, 208); Controls.Add(foot);
        go.Text = "Install"; go.SetBounds(S(508), S(15), S(140), S(40)); go.Click += delegate { Begin(); };
        play.Text = "Play now"; play.Bounds = go.Bounds; play.Visible = false; play.Click += delegate { Play(); };
        close.Text = "Cancel"; close.SetBounds(S(356), S(15), S(140), S(40)); close.Click += delegate { Close(); };
        foot.Controls.AddRange(new Control[] { go, play, close });
        AcceptButton = go; CancelButton = close;

        folder.Text = dir;
        wait.Interval = 400; wait.Tick += delegate { wait.Stop(); CheckDisc(); };
        disc.TextChanged += delegate { go.Enabled = false; wait.Stop(); wait.Start(); };
        creep.Interval = 60; creep.Tick += delegate { if (bar.Value < target * 10) bar.Value += Math.Max(1, (target * 10 - bar.Value) / 12); else if (bar.Value < 965) bar.Value += (Environment.TickCount / 60 % 4 == 0) ? 1 : 0; };
        go.Enabled = false;
        disc.Text = cd;
        Shown += delegate { CheckDisc(); if (disc.Text == "") disc.Focus(); else go.Focus(); };
        FormClosing += delegate(object o, FormClosingEventArgs e) { if (working) { e.Cancel = true; MessageBox.Show(this, "The installation is still running. It takes about a minute.", Text, MessageBoxButtons.OK, MessageBoxIcon.Information); } };
    }

    // ---- building blocks
    Label Text2(Control p, string s, int x, int y, int w, int h)
    {
        Label l = new Label(); l.Text = s; l.SetBounds(S(x), S(y), S(w), S(h)); p.Controls.Add(l); return l;
    }
    void Title(Control p, string s, int y) { Label l = Text2(p, s, 32, y, 616, 26); l.Font = new Font("Georgia", 12.5f); l.ForeColor = Red; }
    void Check(CheckBox c, string s, int x, bool on) { c.Text = s; c.Checked = on; c.SetBounds(S(x), S(194), S(260), S(26)); choose.Controls.Add(c); }
    void Pick(Control p, TextBox t, int y, string b1, EventHandler c1, string b2, EventHandler c2)
    {
        int right = 648;
        foreach (object[] b in new[] { new object[] { b2, c2 }, new object[] { b1, c1 } })
        {
            if (b[0] == null) continue;
            int w = ((string)b[0]).Length > 8 ? 108 : 88;
            RomanButton r = new RomanButton(false); r.Text = (string)b[0]; r.Click += (EventHandler)b[1];
            r.SetBounds(S(right - w), S(y) - 1, S(w), S(28)); right -= w + 8;
            p.Controls.Add(r);
        }
        t.SetBounds(S(32), S(y), S(right - 32), S(26)); t.BorderStyle = BorderStyle.FixedSingle; p.Controls.Add(t); t.BringToFront();
    }

    // ---- choices
    void BrowseImage(object o, EventArgs e)
    {
        using (OpenFileDialog d = new OpenFileDialog())
        {
            d.Title = "Choose the CD image of your Caesar II disc";
            d.Filter = "CD images (*.iso, *.cue, *.bin, *.img, *.mdf)|*.iso;*.cue;*.bin;*.img;*.mdf|All files|*.*";
            if (d.ShowDialog(this) == DialogResult.OK) disc.Text = d.FileName;
        }
    }
    void BrowseDrive(object o, EventArgs e)
    {
        using (FolderBrowserDialog d = new FolderBrowserDialog())
        {
            d.Description = "Choose the CD drive with your Caesar II disc"; d.ShowNewFolderButton = false; d.RootFolder = Environment.SpecialFolder.MyComputer;
            if (d.ShowDialog(this) == DialogResult.OK) disc.Text = d.SelectedPath;
        }
    }
    void BrowseFolder(object o, EventArgs e)
    {
        using (FolderBrowserDialog d = new FolderBrowserDialog())
        {
            d.Description = "Choose where to install " + App.Name;
            if (d.ShowDialog(this) != DialogResult.OK) return;
            string p = d.SelectedPath;
            bool game = File.Exists(Path.Combine(p, App.Launcher));
            if (!game && (Directory.GetFileSystemEntries(p).Length > 0 || Path.GetPathRoot(p) == p)) p = Path.Combine(p, App.Name);
            folder.Text = p;
        }
    }
    void CheckDisc()
    {
        wait.Stop();
        string p = disc.Text.Trim().Trim('"');
        int n = ++checking;
        go.Enabled = false;
        if (p == "") { discState.ForeColor = Soft; discState.Text = "Choose a CD image (.iso, .bin, .cue), or put the disc in your CD drive."; return; }
        discState.ForeColor = Soft; discState.Text = "Looking at the disc…";
        ThreadPool.QueueUserWorkItem(delegate
        {
            string bad = Engine.Check(p);
            try
            {
                BeginInvoke((Action)delegate
                {
                    if (n != checking) return;
                    discState.ForeColor = bad == null ? Good : Red;
                    discState.Text = bad ?? "✓  Caesar II for Windows 95, version 1.01";
                    go.Enabled = bad == null;
                });
            }
            catch (InvalidOperationException) { }
        });
    }

    // ---- the work
    void Begin()
    {
        string cd = disc.Text.Trim().Trim('"'), dir;
        try { dir = Path.GetFullPath(folder.Text.Trim().Trim('"')).TrimEnd('\\'); if (dir.Length < 4) throw new ArgumentException(); }
        catch { MessageBox.Show(this, "Please choose a folder to install to.", Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); return; }
        foreach (char c in dir) if (c > 126)
        {
            MessageBox.Show(this, "The 1995 game cannot open folders with accents or other special letters in the name. Please choose another folder, for example C:\\Games\\" + App.Name + ".", Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); return;
        }
        if (Directory.Exists(dir) && Directory.GetFileSystemEntries(dir).Length > 0)
        {
            string q = File.Exists(Path.Combine(dir, App.Launcher))
                ? App.Name + " is already in this folder. Update it?\n\nYour saved games and settings are kept."
                : "This folder already has other files in it. Install here anyway?\n\n" + dir;
            if (MessageBox.Show(this, q, Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
        }
        folder.Text = dir;
        working = true; choose.Visible = false; busy.Visible = true; go.Visible = false; close.Enabled = false;
        step.Text = "Starting"; target = 0; creep.Start();
        Engine en = new Engine();
        BackgroundWorker w = new BackgroundWorker(); w.WorkerReportsProgress = true;
        en.Progress = delegate(int p, string s) { w.ReportProgress(p, s); };
        bool d = desktop.Checked, m = start.Checked;
        w.DoWork += delegate { en.Run(cd, dir, d, m, register); };
        w.ProgressChanged += delegate(object o, ProgressChangedEventArgs e) { target = e.ProgressPercentage; if (step.Text != (string)e.UserState) step.Text = (string)e.UserState; };
        w.RunWorkerCompleted += delegate(object o, RunWorkerCompletedEventArgs e) { End(e.Error, dir); };
        w.RunWorkerAsync();
    }

    void End(Exception bad, string dir)
    {
        working = false; creep.Stop(); busy.Visible = false; done.Visible = true; close.Enabled = true; close.Text = "Close";
        if (bad == null)
        {
            Setup.Log("Installed to " + dir);
            finished = true; headline.Text = "Rome is ready";
            detail.Text = App.Name + " is installed. You no longer need the disc to play.\n\n" + dir + "\n\nMouse wheel zooms, W A S D scrolls the city.\nV shows how far a building reaches, O shows the water.";
            play.Visible = true; AcceptButton = play; play.Focus();
        }
        else
        {
            Setup.Log("Failed: " + bad);
            headline.Text = "The installation did not finish";
            detail.Text = (bad is UserError ? bad.Message : bad is UnauthorizedAccessException ? "Windows does not allow writing to this folder. Choose another one.\n\n" + bad.Message : bad.Message)
                + (bad is UserError ? "" : "\n\nDetails are in " + Setup.LogFile);
            go.Text = "Back"; go.Visible = true; go.Enabled = true;
            go.Click += BackOnce;
        }
    }
    void BackOnce(object o, EventArgs e) { Application.Restart(); }

    void Play()
    {
        try
        {
            ProcessStartInfo i = new ProcessStartInfo(Path.Combine(folder.Text, App.Launcher));
            i.WorkingDirectory = folder.Text; i.UseShellExecute = false; Process.Start(i);
        }
        catch (Exception e) { MessageBox.Show(this, e.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error); return; }
        Close();
    }

    // ---- drawing
    class Banner : Control
    {
        readonly Image pic = Image.FromStream(App.Resource("banner.jpg")), eagle = Image.FromStream(App.Resource("eagle.png"));
        public Banner() { SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint, true); }
        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics; float k = g.DpiX / 96f;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
            Rectangle r = ClientRectangle;
            g.DrawImage(pic, r);
            using (LinearGradientBrush b = new LinearGradientBrush(new Rectangle(0, 0, r.Width, r.Height), Color.Black, Color.Black, 0f))
            {
                ColorBlend c = new ColorBlend(); c.Positions = new[] { 0f, .45f, .8f, 1f };
                c.Colors = new[] { Color.FromArgb(238, 58, 10, 8), Color.FromArgb(205, 58, 10, 8), Color.FromArgb(20, 58, 10, 8), Color.FromArgb(0, 58, 10, 8) };
                b.InterpolationColors = c; g.FillRectangle(b, r);
            }
            float ew = 128 * k; g.DrawImage(eagle, 32 * k, 18 * k, ew, ew * eagle.Height / eagle.Width);
            using (Font t = new Font("Georgia", 25f), v = new Font("Segoe UI", 10.5f))
            using (SolidBrush w = new SolidBrush(Color.FromArgb(255, 246, 224)), gold = new SolidBrush(Gold))
            {
                g.DrawString(App.Name, t, w, 26 * k, 80 * k);
                g.DrawString(App.Version, v, gold, 31 * k, 128 * k);
                g.FillRectangle(gold, 0, r.Height - 3 * k, r.Width, 3 * k);
            }
        }
    }

    class Bar : Control
    {
        int v;
        public int Value { get { return v; } set { v = Math.Min(1000, value); Invalidate(); } }   // 0..1000
        public Bar() { SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint, true); }
        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics; Rectangle r = new Rectangle(0, 0, Width - 1, Height - 1);
            g.Clear(Color.FromArgb(231, 220, 198));
            int w = r.Width * v / 1000;
            if (w > 1) using (LinearGradientBrush b = new LinearGradientBrush(new Rectangle(0, 0, w, Height), Color.FromArgb(166, 40, 32), Red, 90f)) g.FillRectangle(b, 0, 0, w, Height);
            using (Pen p = new Pen(Gold)) g.DrawRectangle(p, r);
        }
    }

    class RomanButton : Button
    {
        readonly bool main; bool over, down;
        public RomanButton(bool m) { main = m; SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint, true); Cursor = Cursors.Hand; }
        protected override void OnMouseEnter(EventArgs e) { over = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { over = down = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseDown(MouseEventArgs e) { down = true; Invalidate(); base.OnMouseDown(e); }
        protected override void OnMouseUp(MouseEventArgs e) { down = false; Invalidate(); base.OnMouseUp(e); }
        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics; Rectangle r = new Rectangle(0, 0, Width - 1, Height - 1);
            Color back = !Enabled ? Color.FromArgb(222, 211, 190) : main ? (down ? Color.FromArgb(100, 16, 14) : over ? Color.FromArgb(150, 34, 28) : Red)
                : (down ? Color.FromArgb(226, 213, 186) : over ? Color.White : Color.FromArgb(252, 248, 238));
            Color fore = !Enabled ? Color.FromArgb(128, 112, 94) : main ? Color.FromArgb(255, 244, 220) : Ink;
            using (SolidBrush b = new SolidBrush(back)) g.FillRectangle(b, r);
            using (Pen p = new Pen(Enabled ? Gold : Color.FromArgb(200, 188, 164))) g.DrawRectangle(p, r);
            if (Focused && ShowFocusCues) { Rectangle f = r; f.Inflate(-3, -3); ControlPaint.DrawFocusRectangle(g, f, fore, back); }
            using (Font f = main ? new Font(Font, FontStyle.Bold) : new Font(Font, FontStyle.Regular))
                TextRenderer.DrawText(g, Text, f, r, fore, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine);
        }
    }
}
