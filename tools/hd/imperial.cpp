/* Imperial UI kit: the drawn parts of design/imperial_ui.md, and the Treasurer built from them.
 * GDI+ (anti-aliased), drawn in a 2000 x 1125 design space scaled to the window. */
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "imperial.h"
#pragma comment(lib, "gdiplus.lib")

using namespace Gdiplus;

#define DW 2000.0f
#define DH 1125.0f
#define SHOWN 24

/* ---- tokens --------------------------------------------------------------------------------- */
static const Color c_ink(255, 0x2E, 0x24, 0x18), c_ink2(255, 0x6B, 0x5B, 0x45);
static const Color c_parch(255, 0xF8, 0xF2, 0xE4), c_parch2(255, 0xEF, 0xE5, 0xCF), c_rule(255, 0xDC, 0xCC, 0xAA);
static const Color c_gold(255, 0xC9, 0xA0, 0x4A), c_goldhi(255, 0xF3, 0xDB, 0x94), c_goldlo(255, 0x8A, 0x64, 0x24);
static const Color c_red(255, 0x7B, 0x1E, 0x1B), c_redhi(255, 0xA3, 0x30, 0x29), c_redlo(255, 0x4A, 0x10, 0x0E);
static const Color c_gain(255, 0x3A, 0x8F, 0x5A), c_loss(255, 0xC2, 0x3B, 0x2E), c_est(255, 0xD2, 0x64, 0x1E);
static const Color c_blue(255, 0x3A, 0x6E, 0xA8), c_cream(255, 0xF6, 0xEB, 0xD0);
static const Color c_bronze(255, 0xB8, 0x8A, 0x4E), c_bronzelo(255, 0x7A, 0x55, 0x28), c_bronzeline(255, 0x55, 0x3A, 0x1C);

enum { AL = 0, AC = 1, AR = 2 };

static ULONG_PTR g_tok;
static int g_ok;
static FontFamily *f_disp, *f_body, *f_bodyb;
static Bitmap *t_marble, *t_redm;
static Bitmap *a_bg, *a_portrait, *a_eagle;
/* HD pictures from Game\art\ui\<name>.png (cut from the user's UI sheets), loaded on first use;
 * NULL = draw the vector version */
static Bitmap *ui_art(const char *name);
static int ui_draw(Graphics &g, const char *name, RectF box, int hot, int pressed);
static Bitmap *g_shell;
static int g_shell_w, g_shell_h;
static WCHAR g_game[MAX_PATH];

/* ---- set-up --------------------------------------------------------------------------------- */
static FontFamily *family(const WCHAR *const *names)
{
    for (; *names; names++) {
        if (!**names) continue;
        FontFamily *f = new FontFamily(*names);
        if (f->GetLastStatus() == Ok && f->IsAvailable()) return f;
        delete f;
    }
    return new FontFamily(L"Arial");
}

static float hash2(int x, int y, int p)
{
    unsigned n;
    x = ((x % p) + p) % p; y = ((y % p) + p) % p;
    n = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return (float)((n ^ (n >> 16)) & 0xFFFF) / 65535.0f;
}
static float vnoise(float x, float y, int p)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi, a, b, c, d;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    a = hash2(xi, yi, p); b = hash2(xi + 1, yi, p); c = hash2(xi, yi + 1, p); d = hash2(xi + 1, yi + 1, p);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static float fbm(float x, float y)
{
    float s = 0, a = 0.5f, f = 1;
    for (int o = 0; o < 5; o++) { s += a * vnoise(x * f, y * f, (int)(8 * f)); a *= 0.5f; f *= 2; }
    return s;
}

/* procedural marble: fractal noise bent into veins; tiled mirrored, so no seams */
static Bitmap *marble(int r0, int g0, int b0, int rv, int gv, int bv, float vein_amt, unsigned seed)
{
    const int N = 512;
    Bitmap *bm = new Bitmap(N, N, PixelFormat32bppARGB);
    BitmapData bd;
    Rect r(0, 0, N, N);
    if (bm->LockBits(&r, ImageLockModeWrite, PixelFormat32bppARGB, &bd) != Ok) return bm;
    for (int y = 0; y < N; y++) {
        DWORD *row = (DWORD *)((BYTE *)bd.Scan0 + y * bd.Stride);
        for (int x = 0; x < N; x++) {
            float n = fbm((x + seed % 97) / 64.0f, (y + seed % 61) / 64.0f);
            float v = sinf((x * 0.55f + y * 0.35f) / 34.0f + n * 7.5f);
            float vein = powf(1.0f - fabsf(v), 7.0f) * vein_amt;
            float shade = 0.93f + 0.10f * n;
            float rr = r0 * shade, gg = g0 * shade, bb = b0 * shade;
            rr += (rv - rr) * vein; gg += (gv - gg) * vein; bb += (bv - bb) * vein;
            if (rr > 255) rr = 255; if (gg > 255) gg = 255; if (bb > 255) bb = 255;
            row[x] = 0xFF000000u | ((DWORD)rr << 16) | ((DWORD)gg << 8) | (DWORD)bb;
        }
    }
    bm->UnlockBits(&bd);
    return bm;
}

static Bitmap *load_art(const WCHAR *rel)
{
    WCHAR p[MAX_PATH * 2];
    Bitmap *b;
    _snwprintf(p, MAX_PATH * 2, L"%s%s", g_game, rel);
    p[MAX_PATH * 2 - 1] = 0;
    if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) return NULL;
    b = Bitmap::FromFile(p);
    if (b && b->GetLastStatus() != Ok) { delete b; b = NULL; }
    return b;
}

extern "C" int imp_init(const char *game_dir, const char *ini)
{
    GdiplusStartupInput in;
    WCHAR wini[MAX_PATH], disp[64], body[64];
    if (g_ok) return 1;
    if (GdiplusStartup(&g_tok, &in, NULL) != Ok) return 0;
    MultiByteToWideChar(CP_ACP, 0, game_dir, -1, g_game, MAX_PATH);
    MultiByteToWideChar(CP_ACP, 0, ini, -1, wini, MAX_PATH);
    GetPrivateProfileStringW(L"Style", L"DisplayFont", L"", disp, 64, wini);
    GetPrivateProfileStringW(L"Style", L"BodyFont", L"", body, 64, wini);
    {
        const WCHAR *d[] = { disp, L"Palatino Linotype", L"Book Antiqua", L"Georgia", NULL };
        const WCHAR *b[] = { body, L"Segoe UI", L"Tahoma", NULL };
        const WCHAR *bb[] = { L"Segoe UI Semibold", L"Segoe UI", L"Tahoma", NULL };
        f_disp = family(d); f_body = family(b); f_bodyb = body[0] ? family(b) : family(bb);
    }
    t_marble = marble(0xEC, 0xE6, 0xDA, 0x9A, 0x8E, 0x7C, 0.55f, 11);
    t_redm = marble(0x80, 0x22, 0x1E, 0x45, 0x0E, 0x0C, 0.65f, 29);
    a_bg = load_art(L"ui\\treasurer_bg.jpg");
    if (!a_bg) a_bg = load_art(L"backgrounds\\ratings_Background.jpg");
    a_portrait = load_art(L"ui\\treasurer_portrait.png");
    a_eagle = load_art(L"ui\\eagle.png");
    g_ok = 1;
    return 1;
}

extern "C" void imp_flush(void)
{
    delete g_shell; g_shell = NULL; g_shell_w = g_shell_h = 0;
}

/* ---- primitives ----------------------------------------------------------------------------- */
static void rr_path(GraphicsPath &p, RectF r, float rad)
{
    float d = rad * 2;
    if (rad <= 0) { p.AddRectangle(r); return; }
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
}

static void vgrad3(LinearGradientBrush &b, Color a, Color m, Color z, float mid)
{
    Color cs[3] = { a, m, z };
    REAL pos[3] = { 0.0f, mid, 1.0f };
    b.SetInterpolationColors(cs, pos, 3);
}

static void tex_fill(Graphics &g, Bitmap *t, const GraphicsPath &p, float scale)
{
    TextureBrush tb(t, WrapModeTileFlipXY);
    tb.ScaleTransform(scale, scale);
    g.FillPath(&tb, &p);
}
static void tex_rect(Graphics &g, Bitmap *t, RectF r, float scale)
{
    GraphicsPath p; p.AddRectangle(r); tex_fill(g, t, p, scale);
}

static StringFormat *typo(int al)
{
    static StringFormat *sf[3];
    if (!sf[al]) {
        sf[al] = StringFormat::GenericTypographic()->Clone();
        sf[al]->SetAlignment(al == AL ? StringAlignmentNear : al == AC ? StringAlignmentCenter : StringAlignmentFar);
        sf[al]->SetLineAlignment(StringAlignmentCenter);
        sf[al]->SetFormatFlags(sf[al]->GetFormatFlags() | StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    }
    return sf[al];
}

static float txtw(Graphics &g, const WCHAR *s, FontFamily *f, float px, int style)
{
    Font font(f, px, style, UnitPixel);
    RectF out;
    g.MeasureString(s, -1, &font, PointF(0, 0), typo(AL), &out);
    return out.Width;
}

/* text centred vertically on y */
static float txt(Graphics &g, const WCHAR *s, FontFamily *f, float px, int style, Color c, float x, float y, int al)
{
    Font font(f, px, style, UnitPixel);
    SolidBrush b(c);
    RectF rc(al == AL ? x : al == AC ? x - 3000 : x - 6000, y - px, 6000, px * 2);
    g.DrawString(s, -1, &font, rc, typo(al), &b);
    return txtw(g, s, f, px, style);
}

/* capitals with tracking (fraction of the size) */
static float caps(Graphics &g, const WCHAR *s, FontFamily *f, float px, int style, Color c, float x, float y, int al, float track)
{
    WCHAR ch[2] = { 0, 0 };
    float w = 0, x0;
    int n = (int)wcslen(s), i;
    for (i = 0; i < n; i++) { ch[0] = s[i]; w += txtw(g, ch, f, px, style); }
    w += track * px * (n - 1);
    x0 = al == AL ? x : al == AC ? x - w / 2 : x - w;
    for (i = 0; i < n; i++) {
        ch[0] = s[i];
        txt(g, ch, f, px, style, c, x0, y, AL);
        x0 += txtw(g, ch, f, px, style) + track * px;
    }
    return w;
}

/* display text as a path: gold gradient, dark outline, drop shadow */
static RectF gold_text(Graphics &g, const WCHAR *s, FontFamily *f, float px, int style, float x, float y, int al, float track,
                       Color hi = c_goldhi, Color mid = c_gold, Color lo = c_goldlo)
{
    GraphicsPath p;
    WCHAR ch[2] = { 0, 0 };
    float cx = 0;
    int n = (int)wcslen(s);
    RectF b;
    for (int i = 0; i < n; i++) {
        ch[0] = s[i];
        p.AddString(ch, 1, f, style, px, PointF(cx, 0), StringFormat::GenericTypographic());
        cx += txtw(g, ch, f, px, style) + track * px;
    }
    cx -= track * px;
    p.GetBounds(&b);
    {
        float tx = al == AL ? x : al == AC ? x - cx / 2 : x - cx;
        float ty = y - (b.Y + b.Height / 2);
        Matrix m; m.Translate(tx, ty); p.Transform(&m);
    }
    p.GetBounds(&b);
    {
        GraphicsPath *sh = p.Clone();
        Matrix m; m.Translate(px * 0.02f, px * 0.06f); sh->Transform(&m);
        SolidBrush sb(Color(110, 30, 15, 5)); g.FillPath(&sb, sh);
        delete sh;
    }
    {
        LinearGradientBrush lb(PointF(0, b.Y - 1), PointF(0, b.GetBottom() + 1), hi, lo);
        vgrad3(lb, hi, mid, lo, 0.55f);
        g.FillPath(&lb, &p);
        Pen pen(Color(220, 0x5A, 0x3A, 0x10), px * 0.025f);
        pen.SetLineJoin(LineJoinRound);
        g.DrawPath(&pen, &p);
    }
    return b;
}

static void fmt_num(WCHAR *b, int n, int v, int sign)
{
    WCHAR t[32];
    int a = v < 0 ? -v : v, k = 0, j = 0, len;
    _snwprintf(t, 32, L"%d", a);
    len = (int)wcslen(t);
    if (v < 0) b[j++] = L'-'; else if (sign && v > 0) b[j++] = L'+';
    for (k = 0; k < len && j < n - 2; k++) {
        if (k && (len - k) % 3 == 0) b[j++] = L',';
        b[j++] = t[k];
    }
    b[j] = 0;
}

static void year_str(WCHAR *b, int n, int y) { _snwprintf(b, n, L"%d %s", y < 0 ? -y : y, y < 0 ? L"BC" : L"AD"); b[n - 1] = 0; }
static int key_year(int k) { return k >= 0 ? k / 12 : -((-k + 11) / 12); }
static int key_month(int k) { return k - key_year(k) * 12; }

static void roman(WCHAR *b, int v)
{
    static const int val[] = { 1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1 };
    static const WCHAR *sym[] = { L"M", L"CM", L"D", L"CD", L"C", L"XC", L"L", L"XL", L"X", L"IX", L"V", L"IV", L"I" };
    b[0] = 0;
    for (int i = 0; i < 13 && v > 0; i++) while (v >= val[i]) { wcscat(b, sym[i]); v -= val[i]; }
}

/* ---- ornaments ------------------------------------------------------------------------------ */
static PointF bez(PointF a, PointF c, PointF b, float t)
{
    float u = 1 - t;
    return PointF(u * u * a.X + 2 * u * t * c.X + t * t * b.X, u * u * a.Y + 2 * u * t * c.Y + t * t * b.Y);
}

/* gold laurel along a curve from a to b, bending by `bend` to the left of the direction */
static void imp_laurel(Graphics &g, PointF a, PointF b, float bend, int n, float leaf, Color tone = c_gold)
{
    float dx = b.X - a.X, dy = b.Y - a.Y, len = sqrtf(dx * dx + dy * dy);
    PointF c((a.X + b.X) / 2 - dy / len * bend, (a.Y + b.Y) / 2 + dx / len * bend);
    Pen stem(c_goldlo, leaf * 0.12f);
    stem.SetStartCap(LineCapRound); stem.SetEndCap(LineCapRound);
    g.DrawBezier(&stem, a, PointF(a.X + (c.X - a.X) * 2 / 3, a.Y + (c.Y - a.Y) * 2 / 3),
                 PointF(b.X + (c.X - b.X) * 2 / 3, b.Y + (c.Y - b.Y) * 2 / 3), b);
    for (int i = 1; i <= n; i++) {
        float t = (float)i / (n + 1), sz = leaf * (1.1f - 0.4f * t);
        PointF p = bez(a, c, b, t), q = bez(a, c, b, t + 0.01f);
        float ang = atan2f(q.Y - p.Y, q.X - p.X) * 57.2958f;
        for (int side = -1; side <= 1; side += 2) {
            GraphicsState st = g.Save();
            g.TranslateTransform(p.X, p.Y);
            g.RotateTransform(ang + side * 38.0f);
            RectF lr(0, -sz * 0.21f, sz, sz * 0.42f);
            LinearGradientBrush lb(PointF(0, -sz * 0.21f), PointF(0, sz * 0.21f), c_goldhi, c_goldlo);
            vgrad3(lb, c_goldhi, tone, c_goldlo, 0.5f);
            g.FillEllipse(&lb, lr);
            Pen o(Color(200, 0x6A, 0x48, 0x18), sz * 0.04f);
            g.DrawEllipse(&o, lr);
            g.Restore(st);
        }
    }
    {   /* a last leaf at the tip */
        PointF p = bez(a, c, b, 0.985f), q = b;
        float ang = atan2f(q.Y - p.Y, q.X - p.X) * 57.2958f;
        GraphicsState st = g.Save();
        g.TranslateTransform(b.X, b.Y); g.RotateTransform(ang);
        RectF lr(-leaf * 0.2f, -leaf * 0.18f, leaf * 0.8f, leaf * 0.36f);
        LinearGradientBrush lb(PointF(0, -leaf * 0.2f), PointF(0, leaf * 0.2f), c_goldhi, c_goldlo);
        g.FillEllipse(&lb, lr);
        g.Restore(st);
    }
}

static void imp_wreath(Graphics &g, float cx, float cy, float r, float leaf)
{
    imp_laurel(g, PointF(cx - r * 0.15f, cy + r), PointF(cx - r * 0.55f, cy - r * 0.85f), -r * 0.55f, 6, leaf);
    imp_laurel(g, PointF(cx + r * 0.15f, cy + r), PointF(cx + r * 0.55f, cy - r * 0.85f), r * 0.55f, 6, leaf);
}

static void gold_disc(Graphics &g, float cx, float cy, float r)
{
    GraphicsPath p; p.AddEllipse(cx - r, cy - r, 2 * r, 2 * r);
    PathGradientBrush pb(&p);
    pb.SetCenterPoint(PointF(cx - r * 0.3f, cy - r * 0.35f));
    pb.SetCenterColor(c_goldhi);
    Color sc[1] = { c_goldlo }; int n = 1;
    pb.SetSurroundColors(sc, &n);
    g.FillPath(&pb, &p);
}

static void imp_medallion(Graphics &g, float cx, float cy, float r, Bitmap *art)
{
    SolidBrush sh(Color(70, 30, 15, 5));
    g.FillEllipse(&sh, cx - r + 4, cy - r + 7, 2 * r, 2 * r);
    gold_disc(g, cx, cy, r);
    Pen rim(c_goldlo, r * 0.03f);
    g.DrawEllipse(&rim, cx - r, cy - r, 2 * r, 2 * r);
    for (int i = 0; i < 48; i++) {   /* beaded rim */
        float a = i * 3.14159f * 2 / 48, br = r * 0.035f;
        SolidBrush bb(c_goldhi);
        g.FillEllipse(&bb, cx + cosf(a) * r * 0.9f - br, cy + sinf(a) * r * 0.9f - br, 2 * br, 2 * br);
    }
    float ir = r * 0.8f;
    {
        LinearGradientBrush lb(PointF(0, cy - ir), PointF(0, cy + ir), c_gold, c_goldlo);
        g.FillEllipse(&lb, cx - ir, cy - ir, 2 * ir, 2 * ir);
        Pen o(c_goldlo, r * 0.025f); g.DrawEllipse(&o, cx - ir, cy - ir, 2 * ir, 2 * ir);
    }
    if (art) {
        GraphicsPath cp; cp.AddEllipse(cx - ir + 2, cy - ir + 2, 2 * ir - 4, 2 * ir - 4);
        g.SetClip(&cp);
        g.DrawImage(art, RectF(cx - ir, cy - ir, 2 * ir, 2 * ir));
        g.ResetClip();
    } else {
        imp_wreath(g, cx, cy + ir * 0.04f, ir * 0.86f, ir * 0.22f);
        gold_text(g, L"SPQR", f_disp, ir * 0.25f, FontStyleBold, cx, cy, AC, 0.02f);
    }
}

static void imp_close(Graphics &g, float cx, float cy, float r, int hot, int pressed)
{
    if (ui_draw(g, "btn_close_wreath", RectF(cx - r * 1.3f, cy - r * 1.3f, r * 2.6f, r * 2.6f), hot, pressed)) return;
    SolidBrush sh(Color(70, 30, 15, 5));
    g.FillEllipse(&sh, cx - r + 2, cy - r + 4, 2 * r, 2 * r);
    gold_disc(g, cx, cy, r);
    float ir = r * 0.78f;
    LinearGradientBrush lb(PointF(0, cy - ir), PointF(0, cy + ir), pressed ? c_redlo : hot ? c_redhi : Color(255, 0x98, 0x2A, 0x24),
                           pressed ? c_red : c_redlo);
    g.FillEllipse(&lb, cx - ir, cy - ir, 2 * ir, 2 * ir);
    Pen o(c_goldlo, 1.5f); g.DrawEllipse(&o, cx - ir, cy - ir, 2 * ir, 2 * ir);
    Pen x(c_cream, r * 0.13f); x.SetStartCap(LineCapRound); x.SetEndCap(LineCapRound);
    float k = ir * 0.42f;
    g.DrawLine(&x, cx - k, cy - k, cx + k, cy + k);
    g.DrawLine(&x, cx - k, cy + k, cx + k, cy - k);
}

/* ---- icons (bronze, centred on cx, cy, about s across) ------------------------------------- */
enum { IC_COINS, IC_SCALES, IC_HAMMER, IC_COLUMN, IC_WREATH, IC_CITIZENS };

static void bronze_fill(Graphics &g, GraphicsPath &p, float y0, float y1)
{
    LinearGradientBrush lb(PointF(0, y0 - 1), PointF(0, y1 + 1), Color(255, 0xD8, 0xB0, 0x70), c_bronzelo);
    g.FillPath(&lb, &p);
    Pen o(c_bronzeline, 1.4f); o.SetLineJoin(LineJoinRound);
    g.DrawPath(&o, &p);
}

static void imp_icon(Graphics &g, int kind, float cx, float cy, float s)
{
    float h = s / 2;
    switch (kind) {
    case IC_COINS:
        for (int i = 2; i >= 0; i--) {
            GraphicsPath p;
            float y = cy + h * 0.45f - i * s * 0.2f, x = cx - h * 0.1f + (i == 1 ? h * 0.18f : 0);
            p.AddEllipse(x - h * 0.75f, y - h * 0.28f, s * 0.75f, h * 0.56f);
            bronze_fill(g, p, y - h * 0.28f, y + h * 0.28f);
        }
        break;
    case IC_SCALES: {
        GraphicsPath p;
        p.AddRectangle(RectF(cx - s * 0.04f, cy - h * 0.8f, s * 0.08f, s * 0.85f));
        p.AddRectangle(RectF(cx - h * 0.4f, cy + h * 0.6f, h * 0.8f, s * 0.08f));
        p.AddRectangle(RectF(cx - h * 0.9f, cy - h * 0.62f, h * 1.8f, s * 0.07f));
        bronze_fill(g, p, cy - h, cy + h);
        Pen o(c_bronzeline, 1.2f);
        for (int sd = -1; sd <= 1; sd += 2) {
            float px = cx + sd * h * 0.75f;
            g.DrawLine(&o, px, cy - h * 0.6f, px - h * 0.25f, cy + h * 0.1f);
            g.DrawLine(&o, px, cy - h * 0.6f, px + h * 0.25f, cy + h * 0.1f);
            GraphicsPath pan; pan.AddPie(px - h * 0.32f, cy - h * 0.12f, h * 0.64f, h * 0.45f, 0, 180);
            bronze_fill(g, pan, cy, cy + h * 0.35f);
        }
        break;
    }
    case IC_HAMMER: {
        GraphicsState st = g.Save();
        g.TranslateTransform(cx, cy); g.RotateTransform(-40);
        GraphicsPath p;
        p.AddRectangle(RectF(-s * 0.05f, -h * 0.55f, s * 0.1f, s * 0.95f));
        rr_path(p, RectF(-h * 0.6f, -h * 0.85f, h * 1.2f, h * 0.42f), h * 0.08f);
        bronze_fill(g, p, -h, h);
        g.Restore(st);
        break;
    }
    case IC_COLUMN: {
        GraphicsPath p;
        p.AddRectangle(RectF(cx - h * 0.6f, cy - h * 0.85f, h * 1.2f, h * 0.22f));
        p.AddRectangle(RectF(cx - h * 0.38f, cy - h * 0.6f, h * 0.76f, h * 1.25f));
        p.AddRectangle(RectF(cx - h * 0.65f, cy + h * 0.65f, h * 1.3f, h * 0.22f));
        bronze_fill(g, p, cy - h, cy + h);
        Pen o(c_bronzeline, 1.0f);
        for (int k = -1; k <= 1; k++) g.DrawLine(&o, cx + k * h * 0.2f, cy - h * 0.55f, cx + k * h * 0.2f, cy + h * 0.6f);
        break;
    }
    case IC_WREATH:
        imp_laurel(g, PointF(cx - h * 0.1f, cy + h * 0.8f), PointF(cx - h * 0.55f, cy - h * 0.75f), -h * 0.5f, 3, h * 0.55f, c_bronze);
        imp_laurel(g, PointF(cx + h * 0.1f, cy + h * 0.8f), PointF(cx + h * 0.55f, cy - h * 0.75f), h * 0.5f, 3, h * 0.55f, c_bronze);
        break;
    case IC_CITIZENS:
        for (int i = 1; i >= 0; i--) {
            float ox = cx + (i ? h * 0.42f : -h * 0.22f), oy = cy + (i ? -h * 0.05f : 0);
            GraphicsPath p;
            p.AddEllipse(ox - h * 0.36f, oy - h * 0.95f, h * 0.72f, h * 0.82f);
            p.AddPie(ox - h * 0.78f, oy - h * 0.05f, h * 1.56f, h * 1.6f, 180, 180);
            bronze_fill(g, p, oy - h, oy + h);
        }
        break;
    }
}

/* ---- parts -------------------------------------------------------------------------------- */
static void corner(Graphics &g, float x, float y, float sx, float sy)
{
    Pen p(c_gold, 3.0f);
    g.DrawLine(&p, x, y, x + sx * 18, y);
    g.DrawLine(&p, x, y, x, y + sy * 18);
    SolidBrush b(c_goldlo);
    g.FillRectangle(&b, x - 3.5f, y - 3.5f, 7.0f, 7.0f);
}

static float imp_card(Graphics &g, RectF r, const WCHAR *title)
{
    float tw = 0;
    SolidBrush sh(Color(55, 50, 30, 10));
    g.FillRectangle(&sh, r.X + 3, r.Y + 5, r.Width, r.Height);
    LinearGradientBrush fill(PointF(0, r.Y), PointF(0, r.GetBottom()), c_parch, c_parch2);
    g.FillRectangle(&fill, r);
    Pen outer(c_gold, 3.0f); g.DrawRectangle(&outer, r);
    Pen inner(Color(255, 0xDD, 0xC2, 0x80), 1.0f);
    g.DrawRectangle(&inner, RectF(r.X + 7, r.Y + 7, r.Width - 14, r.Height - 14));
    corner(g, r.X - 4, r.Y - 4, 1, 1); corner(g, r.GetRight() + 4, r.Y - 4, -1, 1);
    corner(g, r.X - 4, r.GetBottom() + 4, 1, -1); corner(g, r.GetRight() + 4, r.GetBottom() + 4, -1, -1);
    if (title) {
        tw = caps(g, title, f_disp, 26, FontStyleBold, c_ink, r.X + 24, r.Y + 30, AL, 0.04f);
        Pen rule(c_rule, 1.5f);
        g.DrawLine(&rule, r.X + 20, r.Y + 52, r.GetRight() - 20, r.Y + 52);
    }
    return r.X + 24 + tw;   /* where the heading ends */
}

static void imp_badge(Graphics &g, const WCHAR *s, Color c, float right, float cy)
{
    float w = caps(g, s, f_bodyb, 18, FontStyleRegular, Color(0, 0, 0, 0), -10000, -10000, AL, 0.03f) + 26;
    GraphicsPath p; rr_path(p, RectF(right - w, cy - 16, w, 32), 6);
    LinearGradientBrush lb(PointF(0, cy - 16), PointF(0, cy + 16), Color(255, (BYTE)min(255, c.GetR() + 30), (BYTE)min(255, c.GetG() + 20), (BYTE)min(255, c.GetB() + 15)), c);
    g.FillPath(&lb, &p);
    caps(g, s, f_bodyb, 18, FontStyleRegular, Color(255, 255, 250, 240), right - w / 2, cy, AC, 0.03f);
}

static void imp_ring(Graphics &g, float cx, float cy, float r, int pct, const WCHAR *caption)
{
    WCHAR b[16];
    Pen track(Color(255, 0xE4, 0xDA, 0xC4), r * 0.2f);
    g.DrawEllipse(&track, cx - r, cy - r, 2 * r, 2 * r);
    Pen arc(c_gain, r * 0.2f); arc.SetStartCap(LineCapRound); arc.SetEndCap(LineCapRound);
    if (pct > 0) g.DrawArc(&arc, cx - r, cy - r, 2 * r, 2 * r, -90.0f, 3.6f * (pct > 100 ? 100 : pct));
    _snwprintf(b, 16, L"%d%%", pct); b[15] = 0;
    txt(g, b, f_disp, r * 0.62f, FontStyleBold, Color(255, 0x2F, 0x6E, 0x48), cx, cy - r * 0.15f, AC);
    txt(g, caption, f_body, r * 0.3f, FontStyleRegular, c_ink2, cx, cy + r * 0.42f, AC);
}

static void imp_stepper_btn(Graphics &g, RectF r, int plus, int hot, int pressed)
{
    {
        RectF b = r; b.Inflate(r.Width * 0.12f, r.Height * 0.12f);
        if (ui_draw(g, plus ? "btn_plus" : "btn_minus", b, hot, pressed)) return;
    }
    GraphicsPath p; rr_path(p, r, 4);
    LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()), pressed ? c_redlo : hot ? Color(255, 0xC0, 0x40, 0x36) : c_redhi,
                           pressed ? c_red : c_redlo);
    g.FillPath(&lb, &p);
    Pen o(c_gold, 2.0f); g.DrawPath(&o, &p);
    Pen m(c_cream, r.Width * 0.12f);
    float cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2, k = r.Width * 0.26f;
    g.DrawLine(&m, cx - k, cy, cx + k, cy);
    if (plus) g.DrawLine(&m, cx, cy - k, cx, cy + k);
}

static void imp_field(Graphics &g, RectF r, const WCHAR *s)
{
    GraphicsPath p; rr_path(p, r, 4);
    LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()), Color(255, 0xE6, 0xDC, 0xC6), c_parch);
    g.FillPath(&lb, &p);
    Pen o(Color(255, 0xC8, 0xB8, 0x94), 1.2f); g.DrawPath(&o, &p);
    txt(g, s, f_bodyb, 20, FontStyleRegular, c_ink, r.X + r.Width / 2, r.Y + r.Height / 2, AC);
}

static void imp_slider(Graphics &g, RectF tr, float frac, int hot)
{
    GraphicsPath p; rr_path(p, tr, tr.Height / 2);
    SolidBrush tb(Color(255, 0xDE, 0xD2, 0xB8)); g.FillPath(&tb, &p);
    Pen o(Color(255, 0xBE, 0xAE, 0x8C), 1.0f); g.DrawPath(&o, &p);
    float kx = tr.X + tr.Width * frac, cy = tr.Y + tr.Height / 2, r = hot ? 14.0f : 12.0f;
    if (kx > tr.X + 2) {
        GraphicsPath fp; rr_path(fp, RectF(tr.X, tr.Y, kx - tr.X, tr.Height), tr.Height / 2);
        LinearGradientBrush fb(PointF(0, tr.Y), PointF(0, tr.GetBottom()), c_goldhi, c_gold);
        g.FillPath(&fb, &fp);
    }
    SolidBrush sh(Color(70, 40, 20, 5)); g.FillEllipse(&sh, kx - r + 1, cy - r + 3, 2 * r, 2 * r);
    gold_disc(g, kx, cy, r);
    Pen ko(c_goldlo, 1.6f); g.DrawEllipse(&ko, kx - r, cy - r, 2 * r, 2 * r);
    SolidBrush dot(Color(255, 0xF8, 0xE8, 0xB8)); g.FillEllipse(&dot, kx - r * 0.3f, cy - r * 0.3f, r * 0.6f, r * 0.6f);
}

static void imp_button(Graphics &g, RectF r, const WCHAR *s, int hot, int pressed)
{
    GraphicsPath p; rr_path(p, r, 14);
    {
        GraphicsPath sp; rr_path(sp, RectF(r.X + 2, r.Y + 5, r.Width, r.Height), 14);
        SolidBrush sb(Color(90, 30, 10, 5)); g.FillPath(&sb, &sp);
    }
    {
        GraphicsPath gp; rr_path(gp, RectF(r.X - 5, r.Y - 5, r.Width + 10, r.Height + 10), 18);
        LinearGradientBrush gb(PointF(0, r.Y - 5), PointF(0, r.GetBottom() + 5), c_goldhi, c_goldlo);
        vgrad3(gb, c_goldhi, c_gold, c_goldlo, 0.5f);
        g.FillPath(&gb, &gp);
        Pen go(Color(255, 0x6A, 0x48, 0x18), 1.2f); g.DrawPath(&go, &gp);
    }
    tex_fill(g, t_redm, p, 0.5f);
    LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()),
                           pressed ? Color(110, 0x30, 0x05, 0x05) : hot ? Color(190, 0xF0, 0x60, 0x48) : Color(160, 0xD0, 0x40, 0x32),
                           pressed ? Color(40, 0, 0, 0) : Color(60, 0x50, 0x08, 0x06));
    g.FillPath(&lb, &p);
    Pen o(c_goldlo, 1.5f); g.DrawPath(&o, &p);
    GraphicsPath ip; rr_path(ip, RectF(r.X + 6, r.Y + 6, r.Width - 12, r.Height - 12), 9);
    Pen io(Color(150, 0xF3, 0xDB, 0x94), 1.2f); g.DrawPath(&io, &ip);
    gold_text(g, s, f_disp, r.Height * 0.56f, FontStyleBold, r.X + r.Width / 2, r.Y + r.Height / 2 + (pressed ? 1.5f : 0), AC, 0.1f,
              Color(255, 0xFF, 0xF0, 0xB8), Color(255, 0xF0, 0xC8, 0x60), Color(255, 0xB0, 0x82, 0x30));
    float cy = r.Y + r.Height / 2;
    imp_laurel(g, PointF(r.X - 14, cy + 4), PointF(r.X - 150, cy - 10), 16, 7, 32);
    imp_laurel(g, PointF(r.GetRight() + 14, cy + 4), PointF(r.GetRight() + 150, cy - 10), -16, 7, 32);
}

/* ---- the temple (cached: it only changes with the size) ------------------------------------ */
static void column(Graphics &g, float x0, float x1, float top, float bot)
{
    float cap_h = 70, base_h = 42, w = x1 - x0, sx0 = x0 + w * 0.14f, sx1 = x1 - w * 0.14f;
    /* shaft */
    tex_rect(g, t_marble, RectF(sx0, top + cap_h, sx1 - sx0, bot - base_h - top - cap_h), 0.6f);
    int flutes = 7;
    float fw = (sx1 - sx0) / flutes;
    for (int i = 0; i < flutes; i++) {
        RectF fr(sx0 + i * fw, top + cap_h + 6, fw, bot - base_h - top - cap_h - 12);
        LinearGradientBrush lb(PointF(fr.X, 0), PointF(fr.GetRight(), 0), Color(70, 80, 60, 40), Color(0, 255, 255, 255));
        Color cs[3] = { Color(80, 90, 70, 50), Color(30, 255, 255, 255), Color(60, 90, 70, 50) };
        REAL pos[3] = { 0, 0.5f, 1 };
        lb.SetInterpolationColors(cs, pos, 3);
        g.FillRectangle(&lb, fr);
    }
    {   /* round the shaft: light from the left */
        LinearGradientBrush lb(PointF(sx0, 0), PointF(sx1, 0), Color(40, 255, 255, 255), Color(90, 40, 30, 20));
        g.FillRectangle(&lb, RectF(sx0, top + cap_h, sx1 - sx0, bot - base_h - top - cap_h));
    }
    /* capital: abacus, volutes, leaves */
    tex_rect(g, t_marble, RectF(x0 - 6, top, w + 12, 18), 0.6f);
    {
        Pen ln(Color(120, 90, 75, 55), 1.2f);
        g.DrawRectangle(&ln, RectF(x0 - 6, top, w + 12, 18));
        GraphicsPath bell;
        bell.AddBezier(PointF(sx0, top + cap_h), PointF(sx0 - 4, top + 40), PointF(x0 + 4, top + 26), PointF(x0, top + 18));
        bell.AddLine(PointF(x0, top + 18), PointF(x1, top + 18));
        bell.AddBezier(PointF(x1, top + 18), PointF(x1 - 4, top + 26), PointF(sx1 + 4, top + 40), PointF(sx1, top + cap_h));
        bell.CloseFigure();
        tex_fill(g, t_marble, bell, 0.6f);
        g.DrawPath(&ln, &bell);
        for (int i = 0; i < 4; i++) {   /* acanthus leaves */
            float lx = sx0 + (sx1 - sx0) * (i + 0.5f) / 4;
            GraphicsPath lp;
            lp.AddBezier(PointF(lx - 9, top + cap_h), PointF(lx - 12, top + 44), PointF(lx - 2, top + 30), PointF(lx, top + 28));
            lp.AddBezier(PointF(lx, top + 28), PointF(lx + 2, top + 30), PointF(lx + 12, top + 44), PointF(lx + 9, top + cap_h));
            lp.CloseFigure();
            LinearGradientBrush lb(PointF(0, top + 28), PointF(0, top + cap_h), Color(255, 0xF2, 0xEC, 0xE0), Color(255, 0xC8, 0xBE, 0xAA));
            g.FillPath(&lb, &lp); g.DrawPath(&ln, &lp);
        }
        for (int sd = 0; sd < 2; sd++) {   /* volutes */
            float vx = sd ? x1 - 2 : x0 + 2, vy = top + 30;
            SolidBrush vb(Color(255, 0xE8, 0xE2, 0xD4));
            g.FillEllipse(&vb, vx - 13, vy - 13, 26.0f, 26.0f);
            Pen vp(Color(170, 100, 85, 60), 1.6f);
            for (float rr = 11; rr > 2; rr -= 3.5f) g.DrawArc(&vp, vx - rr, vy - rr, 2 * rr, 2 * rr, sd ? 180.0f : 0.0f, 300.0f);
        }
    }
    /* base */
    tex_rect(g, t_marble, RectF(x0 - 8, bot - base_h, w + 16, base_h), 0.6f);
    {
        Pen ln(Color(120, 90, 75, 55), 1.2f);
        g.DrawRectangle(&ln, RectF(x0 - 8, bot - base_h, w + 16, base_h));
        g.DrawLine(&ln, x0 - 2, bot - base_h + 14, x1 + 2, bot - base_h + 14);
        g.DrawLine(&ln, x0 - 6, bot - base_h + 26, x1 + 6, bot - base_h + 26);
    }
}

static void band(Graphics &g, RectF r)
{
    tex_rect(g, t_redm, r, 0.5f);
    LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()), Color(40, 255, 200, 180), Color(90, 20, 0, 0));
    g.FillRectangle(&lb, r);
    Pen gp(c_gold, 3.0f);
    g.DrawLine(&gp, r.X, r.Y + 1.5f, r.GetRight(), r.Y + 1.5f);
    g.DrawLine(&gp, r.X, r.GetBottom() - 1.5f, r.GetRight(), r.GetBottom() - 1.5f);
}

static void build_shell(int w, int h)
{
    float s = (float)w / DW < (float)h / DH ? (float)w / DW : (float)h / DH;
    float ox = (w - DW * s) / 2, oy = (h - DH * s) / 2;
    imp_flush();
    g_shell = new Bitmap(w, h, PixelFormat32bppPARGB);
    g_shell_w = w; g_shell_h = h;
    Graphics g(g_shell);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    /* the scene behind, cover-fit to the whole window */
    if (a_bg) {
        float iw = (float)a_bg->GetWidth(), ih = (float)a_bg->GetHeight(), k = w / iw > h / ih ? w / iw : h / ih;
        g.DrawImage(a_bg, RectF((w - iw * k) / 2, (h - ih * k) / 2, iw * k, ih * k));
        SolidBrush haze(Color(70, 250, 244, 232)); g.FillRectangle(&haze, 0, 0, w, h);
    } else {
        LinearGradientBrush sky(PointF(0, 0), PointF(0, (float)h), Color(255, 0xC9, 0xD8, 0xE4), Color(255, 0xD8, 0xCC, 0xB4));
        g.FillRectangle(&sky, 0, 0, w, h);
    }
    g.TranslateTransform(ox, oy);
    g.ScaleTransform(s, s);
    /* drop shadow of the temple */
    {
        SolidBrush sb(Color(60, 30, 20, 10));
        g.FillRectangle(&sb, RectF(108, 120, 1800, 1000));
    }
    /* walls between the columns */
    tex_rect(g, t_marble, RectF(195, 262, 1610, 790), 0.8f);
    { SolidBrush wash(Color(120, 250, 246, 238)); g.FillRectangle(&wash, RectF(195, 262, 1610, 790)); }
    band(g, RectF(190, 214, 1620, 50));
    band(g, RectF(190, 1046, 1620, 46));
    tex_rect(g, t_marble, RectF(96, 1090, 1808, 24), 0.6f);
    { Pen ln(Color(120, 90, 75, 55), 1.2f); g.DrawRectangle(&ln, RectF(96, 1090, 1808, 24)); }
    /* entablature */
    tex_rect(g, t_marble, RectF(92, 100, 1816, 42), 0.6f);
    {
        Pen ln(Color(130, 90, 75, 55), 1.3f);
        g.DrawRectangle(&ln, RectF(92, 100, 1816, 42));
        g.DrawLine(&ln, 92.0f, 110.0f, 1908.0f, 110.0f);
        g.DrawLine(&ln, 92.0f, 130.0f, 1908.0f, 130.0f);
        SolidBrush dent(Color(255, 0xD6, 0xCD, 0xBC));
        for (float x = 112; x < 1890; x += 20) { g.FillRectangle(&dent, RectF(x, 142, 11, 10)); g.DrawRectangle(&ln, RectF(x, 142, 11, 10)); }
        tex_rect(g, t_marble, RectF(110, 152, 1780, 62), 0.6f);
        g.DrawRectangle(&ln, RectF(110, 152, 1780, 62));
    }
    /* pediment */
    {
        GraphicsPath tri;
        PointF pts[3] = { PointF(620, 101), PointF(1000, 16), PointF(1380, 101) };
        tri.AddPolygon(pts, 3);
        tex_fill(g, t_marble, tri, 0.6f);
        PointF in[3] = { PointF(668, 96), PointF(1000, 34), PointF(1332, 96) };
        GraphicsPath it; it.AddPolygon(in, 3);
        SolidBrush shade(Color(40, 60, 40, 20)); g.FillPath(&shade, &it);
        Pen ln(Color(150, 90, 75, 55), 1.5f);
        g.DrawPath(&ln, &tri); g.DrawPath(&ln, &it);
        if (a_eagle) {
            float iw = (float)a_eagle->GetWidth(), ih = (float)a_eagle->GetHeight(), k = 60 / ih;
            g.DrawImage(a_eagle, RectF(1000 - iw * k / 2, 38, iw * k, 60));
        } else if (ui_draw(g, "eagle_spqr", RectF(820, 30, 360, 68), 0, 0)) {
        } else {
            imp_laurel(g, PointF(960, 88), PointF(870, 74), -10, 5, 18);
            imp_laurel(g, PointF(1040, 88), PointF(1130, 74), 10, 5, 18);
            gold_text(g, L"SPQR", f_disp, 26, FontStyleBold, 1000, 72, AC, 0.08f);
        }
    }
    column(g, 112, 200, 222, 1090);
    column(g, 1800, 1888, 222, 1090);
    /* title plaque */
    {
        RectF pr(680, 116, 640, 100);
        SolidBrush sh(Color(80, 30, 10, 5)); g.FillRectangle(&sh, RectF(pr.X + 3, pr.Y + 6, pr.Width, pr.Height));
        tex_rect(g, t_redm, pr, 0.5f);
        LinearGradientBrush lb(PointF(0, pr.Y), PointF(0, pr.GetBottom()), Color(50, 255, 210, 190), Color(100, 25, 0, 0));
        g.FillRectangle(&lb, pr);
        Pen o(c_gold, 4.0f); g.DrawRectangle(&o, pr);
        Pen i(Color(170, 0xF3, 0xDB, 0x94), 1.2f); g.DrawRectangle(&i, RectF(pr.X + 8, pr.Y + 8, pr.Width - 16, pr.Height - 16));
        imp_laurel(g, PointF(668, 178), PointF(530, 160), 18, 7, 30);
        imp_laurel(g, PointF(1332, 178), PointF(1470, 160), -18, 7, 30);
    }
    if (a_portrait || !ui_draw(g, "coin_figure", RectF(295 - 84, 160 - 84, 168, 168), 0, 0))
        imp_medallion(g, 295, 160, 78, a_portrait);
}

/* ---- the Treasurer ------------------------------------------------------------------------- */
struct TrLayout {
    RectF treas, pop, tax, acc, est, chart, trib, exit;
    RectF minus[2], plus[2], field[2], track[2];
    float label_y[2];
    float close_x, close_y, close_r;
    float px0, px1, slot, cy0, cy1;
};

static void tr_layout(TrLayout &L)
{
    L.treas = RectF(218, 285, 507, 205);
    L.pop = RectF(745, 285, 510, 205);
    L.tax = RectF(1275, 285, 510, 205);
    L.acc = RectF(218, 508, 772, 230);
    L.est = RectF(1010, 508, 775, 230);
    L.chart = RectF(218, 757, 1120, 274);
    L.trib = RectF(1358, 757, 427, 274);
    L.exit = RectF(870, 1039, 260, 66);
    for (int i = 0; i < 2; i++) {
        float y = L.tax.Y + (i ? 170 : 98);
        L.label_y[i] = L.tax.Y + (i ? 138 : 68);
        L.minus[i] = RectF(L.tax.X + 25, y - 15, 30, 30);
        L.field[i] = RectF(L.tax.X + 62, y - 15, 72, 30);
        L.plus[i] = RectF(L.tax.X + 141, y - 15, 30, 30);
        L.track[i] = RectF(L.tax.X + 200, y - 4, 280, 8);
    }
    L.close_x = 1838; L.close_y = 168; L.close_r = 34;
    L.px0 = L.chart.X + 110; L.px1 = L.chart.GetRight() - 34;
    L.slot = (L.px1 - L.px0) / SHOWN;
    L.cy0 = L.chart.Y + 56; L.cy1 = L.chart.GetBottom() - 8;
}

static const WCHAR *month_names[12] = { L"January", L"February", L"March", L"April", L"May", L"June", L"July",
                                        L"August", L"September", L"October", L"November", L"December" };

static void ledger(Graphics &g, RectF r, const WCHAR *title, int total, int estimate, const int *amt, const ImpTreasury *d)
{
    static const int icons[5] = { IC_COINS, IC_SCALES, IC_HAMMER, IC_COLUMN, IC_WREATH };
    WCHAR b[64], n[32];
    imp_card(g, r, title);
    fmt_num(n, 32, total < 0 ? -total : total, 0);
    _snwprintf(b, 64, L"%s%s DN %s", total < 0 ? L"-" : L"+", n,
               estimate ? (total < 0 ? L"EST. LOSS" : L"EST. SURPLUS") : (total < 0 ? L"NET LOSS" : L"SURPLUS"));
    b[63] = 0;
    imp_badge(g, b, estimate ? (total < 0 ? c_est : c_gain) : (total < 0 ? c_loss : c_gain), r.GetRight() - 24, r.Y + 30);
    for (int i = 0; i < 5; i++) {
        float cy = r.Y + 79 + i * 34;
        static const char *const art[5] = { "ledger_coins", "ledger_scales", "ledger_hammer", "ledger_column", "ledger_wreath" };
        if (!ui_draw(g, art[i], RectF(r.X + 22, cy - 15, 32, 30), 0, 0)) imp_icon(g, icons[i], r.X + 38, cy, 24);
        int cost = i >= 2, v = amt[i] < 0 ? -amt[i] : amt[i];
        fmt_num(n, 32, v, 0);
        _snwprintf(b, 64, L"(%s) %s Dn", cost ? L"-" : L"+", n); b[63] = 0;
        txt(g, b, f_bodyb, 21, FontStyleRegular, cost ? (v ? c_loss : Color(255, 0xC8, 0x8A, 0x80)) : (v ? c_gain : Color(255, 0x7E, 0xAA, 0x8C)),
            r.X + 62, cy, AL);
        txt(g, d->row_label[i], f_body, 21, FontStyleRegular, c_ink, r.X + 196, cy, AL);
        if (i < 4) { Pen rule(c_rule, 1.0f); g.DrawLine(&rule, r.X + 22, cy + 17, r.GetRight() - 22, cy + 17); }
    }
}

static void chart(Graphics &g, const TrLayout &L, const ImpTreasury *d)
{
    RectF r = L.chart;
    WCHAR b[200], n1[32], n2[32];
    int first = d->nmon > SHOWN ? d->nmon - SHOWN : 0, n = d->nmon - first, i, sel;
    float head_end = imp_card(g, r, L"PROFIT AND LOSS BY MONTH");
    if (!n) {
        txt(g, L"Nothing recorded yet. Each month is added here as it ends, and kept with your saved game.", f_body, 21,
            FontStyleRegular, c_ink2, r.X + r.Width / 2, r.Y + 140, AC);
        txt(g, L"Earlier months are not in the game's records.", f_body, 19, FontStyleRegular, c_ink2,
            r.X + r.Width / 2, r.Y + 172, AC);
        return;
    }
    sel = d->hover_month >= 0 && d->hover_month < n ? first + d->hover_month : d->nmon - 1;
    {   /* info pill */
        const ImpMonth *m = &d->mon[sel];
        WCHAR lead[64], y[16];
        year_str(y, 16, key_year(m->key));
        _snwprintf(lead, 64, L"%s %s:  ", month_names[key_month(m->key)], y); lead[63] = 0;
        fmt_num(n2, 32, m->treasury, 0);
        if (m->known) {
            int v = m->income - m->spend;
            fmt_num(n1, 32, v, 1);
            _snwprintf(b, 200, L"%s %s Dn (taxes earned %d, spent %d)  \x2022  Treasury %s Dn",
                       v >= 0 ? L"Profit" : L"Loss", n1, m->income, m->spend, n2);
        } else {
            _snwprintf(b, 200, L"Treasury: %s Dn  \x2022  the first month recorded has no profit figure", n2);
        }
        b[199] = 0;
        float fs = 19, lw = txtw(g, lead, f_bodyb, fs, FontStyleRegular), bw = txtw(g, b, f_body, fs, FontStyleRegular);
        float px = head_end + 28, py = r.Y + 12, room = r.GetRight() - 20 - px - 30;
        if (lw + bw > room) { float k = room / (lw + bw); fs *= k; lw *= k; bw *= k; }
        float pw = lw + bw + 30;
        GraphicsPath pp; rr_path(pp, RectF(px, py, pw, 38), 5);
        SolidBrush wb(Color(255, 0xFF, 0xFE, 0xFA)); g.FillPath(&wb, &pp);
        Pen po(Color(255, 0xC8, 0xB8, 0x94), 1.2f); g.DrawPath(&po, &pp);
        txt(g, lead, f_bodyb, fs, FontStyleRegular, c_ink, px + 15, py + 19, AL);
        txt(g, b, f_body, fs, FontStyleRegular, c_ink, px + 15 + lw, py + 19, AL);
    }
    int lo = d->mon[first].treasury, hi = lo, nlo = 0, nhi = 0, any = 0;
    for (i = first; i < d->nmon; i++) {
        if (d->mon[i].treasury < lo) lo = d->mon[i].treasury;
        if (d->mon[i].treasury > hi) hi = d->mon[i].treasury;
        if (d->mon[i].known) {
            int v = d->mon[i].income - d->mon[i].spend;
            if (v < nlo) nlo = v;
            if (v > nhi) nhi = v;
            any = 1;
        }
    }
    if (hi == lo) { hi += 1; lo -= 1; }
    if (nhi == nlo) nhi = 1;
    float ty0 = r.Y + 66, ty1 = r.Y + 114, by0 = r.Y + 140, by1 = r.Y + 210;
    float zy = by0 + (by1 - by0) * nhi / (float)(nhi - nlo);
    /* hover band */
    {
        SolidBrush hb(Color(120, 0xE4, 0xD6, 0xB4));
        g.FillRectangle(&hb, RectF(L.px0 + (sel - first) * L.slot, r.Y + 58, L.slot, by1 - r.Y - 50));
    }
    /* grid + axis labels */
    {
        Pen gp(Color(255, 0xE6, 0xDC, 0xC8), 1.0f), zp(Color(255, 0xA8, 0x9A, 0x80), 1.3f);
        g.DrawLine(&gp, L.px0, ty0, L.px1, ty0);
        g.DrawLine(&gp, L.px0, ty1, L.px1, ty1);
        g.DrawLine(&gp, L.px0, by1, L.px1, by1);
        if (zy - by0 > 2) g.DrawLine(&gp, L.px0, by0, L.px1, by0);
        g.DrawLine(&zp, L.px0, zy, L.px1, zy);
        Pen ax(Color(255, 0xA8, 0x9A, 0x80), 1.3f);
        g.DrawLine(&ax, L.px0, ty0 - 6, L.px0, by1);
        fmt_num(n1, 32, hi, 0); _snwprintf(b, 64, L"%s Dn", n1); txt(g, b, f_body, 17, FontStyleRegular, c_ink2, L.px0 - 10, ty0, AR);
        fmt_num(n1, 32, lo, 0); _snwprintf(b, 64, L"%s Dn", n1); txt(g, b, f_body, 17, FontStyleRegular, c_ink2, L.px0 - 10, ty1, AR);
        txt(g, L"0", f_body, 17, FontStyleRegular, c_ink2, L.px0 - 10, zy, AR);
        if (any && nhi > 0 && zy - by0 >= 20) { fmt_num(n1, 32, nhi, 1); _snwprintf(b, 64, L"%s Dn", n1); txt(g, b, f_body, 17, FontStyleRegular, c_ink2, L.px0 - 10, by0, AR); }
        if (any && nlo < 0 && by1 - zy >= 20) { fmt_num(n1, 32, nlo, 1); _snwprintf(b, 64, L"%s Dn", n1); txt(g, b, f_body, 17, FontStyleRegular, c_ink2, L.px0 - 10, by1, AR); }
    }
    {   /* the legend, between the treasury line and the bars */
        float x = L.px1, y = (ty1 + by0) / 2 + 1;
        const WCHAR *lab[3] = { L"Treasury", L"Loss", L"Profit" };
        Color col[3] = { c_blue, c_loss, c_gain };
        for (i = 0; i < 3; i++) {
            float w = txtw(g, lab[i], f_body, 15, FontStyleRegular);
            x -= w; txt(g, lab[i], f_body, 15, FontStyleRegular, c_ink2, x, y, AL);
            x -= 18;
            SolidBrush sb(col[i]); g.FillRectangle(&sb, i ? RectF(x, y - 6, 12, 12) : RectF(x - 2, y - 2, 15, 3.5f));
            x -= 16;
        }
    }
    /* bars */
    for (i = first; i < d->nmon; i++) {
        if (!d->mon[i].known) continue;
        int v = d->mon[i].income - d->mon[i].spend;
        float y2 = by0 + (by1 - by0) * (nhi - v) / (float)(nhi - nlo), bw = L.slot * 0.52f;
        float x = L.px0 + (i - first) * L.slot + (L.slot - bw) / 2;
        RectF br(x, v >= 0 ? y2 : zy, bw, fabsf(y2 - zy) < 2 ? 2 : fabsf(y2 - zy));
        if (v >= 0 && fabsf(y2 - zy) < 2) br.Y = zy - 2;
        LinearGradientBrush lb(PointF(x, 0), PointF(x + bw, 0), v >= 0 ? Color(255, 0x4C, 0xA8, 0x70) : Color(255, 0xD8, 0x50, 0x42),
                               v >= 0 ? Color(255, 0x2C, 0x7A, 0x4A) : Color(255, 0xA8, 0x2C, 0x22));
        g.FillRectangle(&lb, br);
    }
    /* treasury line */
    {
        PointF pts[SHOWN];
        for (i = first; i < d->nmon; i++)
            pts[i - first] = PointF(L.px0 + (i - first) * L.slot + L.slot / 2,
                                    ty1 - (ty1 - ty0) * (d->mon[i].treasury - lo) / (float)(hi - lo));
        Pen glow(Color(70, 0x3A, 0x6E, 0xA8), 7.0f), lp(c_blue, 3.5f);
        glow.SetLineJoin(LineJoinRound); lp.SetLineJoin(LineJoinRound);
        if (n > 1) { g.DrawLines(&glow, pts, n); g.DrawLines(&lp, pts, n); }
        for (i = 0; i < n; i++) {
            float rr = i + first == sel ? 8.0f : 5.5f;
            SolidBrush wb(i + first == sel ? Color(255, 0x5A, 0x9A, 0xD8) : Color(255, 255, 255, 255));
            if (i + first == sel) {
                SolidBrush gl(Color(90, 0xF3, 0xDB, 0x94));
                g.FillEllipse(&gl, pts[i].X - 13, pts[i].Y - 13, 26.0f, 26.0f);
            }
            g.FillEllipse(&wb, pts[i].X - rr, pts[i].Y - rr, 2 * rr, 2 * rr);
            Pen dp(c_blue, 2.2f); g.DrawEllipse(&dp, pts[i].X - rr, pts[i].Y - rr, 2 * rr, 2 * rr);
        }
    }
    /* months, and a bracket under each year */
    {
        static const WCHAR *ml = L"JFMAMJJASOND";
        float my = r.Y + 226, yy = r.Y + 252;
        Pen bp(Color(255, 0xA8, 0x9A, 0x80), 1.2f);
        for (i = first; i < d->nmon; i++) {
            WCHAR c[2] = { ml[key_month(d->mon[i].key)], 0 };
            txt(g, c, f_body, 19, FontStyleRegular, c_ink, L.px0 + (i - first) * L.slot + L.slot / 2, my, AC);
        }
        for (i = first; i < d->nmon;) {
            int y = key_year(d->mon[i].key), j = i;
            while (j + 1 < d->nmon && key_year(d->mon[j + 1].key) == y) j++;
            float x0 = L.px0 + (i - first) * L.slot + 6, x1 = L.px0 + (j - first + 1) * L.slot - 6, xm = (x0 + x1) / 2;
            year_str(b, 64, y);
            float tw = txtw(g, b, f_body, 17, FontStyleRegular);
            if (x1 - x0 > tw + 16) {
                g.DrawLine(&bp, x0, yy - 7, x0, yy); g.DrawLine(&bp, x1, yy - 7, x1, yy);
                g.DrawLine(&bp, x0, yy, xm - tw / 2 - 6, yy); g.DrawLine(&bp, xm + tw / 2 + 6, yy, x1, yy);
                txt(g, b, f_body, 17, FontStyleRegular, c_ink2, xm, yy, AC);
            } else if (x1 - x0 > 30) {
                g.DrawLine(&bp, x0, yy - 7, x0, yy); g.DrawLine(&bp, x1, yy - 7, x1, yy);
                g.DrawLine(&bp, x0, yy, x1, yy);
            }
            i = j + 1;
        }
    }
}

/* what the Emperor took, year by year, and this year's estimate */
#define TRIB_SHOWN 7
static void tribute(Graphics &g, const TrLayout &L, const ImpTreasury *d)
{
    RectF r = L.trib;
    WCHAR b[64], n1[32];
    int n = d->ntrib > TRIB_SHOWN ? TRIB_SHOWN : d->ntrib, first = d->ntrib - n, i, hi = 0, sum = 0;
    int est = d->est_amt[4] < 0 ? -d->est_amt[4] : d->est_amt[4];
    imp_card(g, r, L"TRIBUTE BY YEAR");
    if (!ui_draw(g, "ledger_wreath", RectF(r.GetRight() - 62, r.Y + 12, 38, 36), 0, 0)) imp_icon(g, IC_WREATH, r.GetRight() - 42, r.Y + 30, 30);
    for (i = first; i < d->ntrib; i++) { if (d->trib[i].amount > hi) hi = d->trib[i].amount; sum += d->trib[i].amount; }
    if (est > hi) hi = est;
    if (hi < 1) hi = 1;
    float x0 = r.X + 26, x1 = r.GetRight() - 22, y0 = r.Y + 88, y1 = r.Y + 204;
    int slots = n + 1 < 4 ? 4 : n + 1;                       /* a young city: the bars keep a sensible width */
    float slot = (x1 - x0) / slots;
    {
        Pen gp(Color(255, 0xE6, 0xDC, 0xC8), 1.0f), zp(Color(255, 0xA8, 0x9A, 0x80), 1.3f);
        for (i = 0; i < 3; i++) g.DrawLine(&gp, x0, y0 + (y1 - y0) * i / 3, x1, y0 + (y1 - y0) * i / 3);
        g.DrawLine(&zp, x0, y1, x1, y1);
    }
    for (i = 0; i <= n; i++) {
        int now = i == n, v = now ? est : d->trib[first + i].amount, y = now ? d->year : d->trib[first + i].year;
        float bw = slot * 0.6f, x = x0 + i * slot + (slot - bw) / 2, h = (y1 - y0) * v / (float)hi, px = 17;
        if (h < 2) h = 2;
        RectF br(x, y1 - h, bw, h);
        if (now) {                                            /* not paid yet */
            HatchBrush hb(HatchStyleWideUpwardDiagonal, c_est, Color(255, 0xF6, 0xE2, 0xCC)); g.FillRectangle(&hb, br);
            Pen o(c_est, 1.6f); g.DrawRectangle(&o, br);
        } else {
            LinearGradientBrush lb(PointF(x, 0), PointF(x + bw, 0), Color(255, 0xD9, 0xB2, 0x5C), Color(255, 0x9A, 0x70, 0x28));
            g.FillRectangle(&lb, br);
            Pen o(c_goldlo, 1.2f); g.DrawRectangle(&o, br);
        }
        fmt_num(n1, 32, v, 0);
        float tw = txtw(g, n1, f_bodyb, px, FontStyleRegular);
        if (tw > slot - 4) px *= (slot - 4) / tw;
        txt(g, n1, f_bodyb, px, FontStyleRegular, now ? c_est : c_ink, x + bw / 2, y1 - h - 12, AC);
        year_str(b, 64, y);
        px = 16; tw = txtw(g, b, f_body, px, FontStyleRegular);
        if (tw > slot - 4) px *= (slot - 4) / tw;
        txt(g, b, f_body, px, FontStyleRegular, c_ink, x + bw / 2, y1 + 15, AC);
        if (now) txt(g, L"estimate", f_body, 14, FontStyleRegular, c_est, x + bw / 2, y1 + 31, AC);
    }
    if (n) { fmt_num(n1, 32, sum, 0); _snwprintf(b, 64, n > 1 ? L"%s Dn paid in %d years" : L"%s Dn paid last year", n1, n); }
    else wcscpy(b, L"Each year is added as it ends");
    b[63] = 0;
    txt(g, b, f_body, 16, FontStyleRegular, c_ink2, x0, r.GetBottom() - 22, AL);
}

static void sparkline(Graphics &g, const ImpTreasury *d, float x, float y, float w, float h)
{
    int n = d->nmon < 8 ? d->nmon : 8, first = d->nmon - n, lo, hi, i;
    PointF pts[8];
    if (n < 2) return;
    lo = hi = d->mon[first].treasury;
    for (i = first; i < d->nmon; i++) { if (d->mon[i].treasury < lo) lo = d->mon[i].treasury; if (d->mon[i].treasury > hi) hi = d->mon[i].treasury; }
    if (hi == lo) { hi++; lo--; }
    for (i = 0; i < n; i++) pts[i] = PointF(x + w * i / (n - 1), y + h - h * (d->mon[first + i].treasury - lo) / (float)(hi - lo));
    Color c = d->mon[d->nmon - 1].treasury >= d->mon[first].treasury ? c_gain : c_loss;
    Pen p(c, 2.5f); p.SetLineJoin(LineJoinRound);
    g.DrawLines(&p, pts, n);
    SolidBrush b(c); g.FillEllipse(&b, pts[n - 1].X - 3.5f, pts[n - 1].Y - 3.5f, 7.0f, 7.0f);
}

extern "C" void imp_tr_paint(HDC dc, int w, int h, const ImpTreasury *d)
{
    TrLayout L;
    WCHAR b[160], n[32], y[16], auc[24];
    if (!g_ok || w < 8 || h < 8) return;
    if (!g_shell || g_shell_w != w || g_shell_h != h) build_shell(w, h);
    tr_layout(L);
    Bitmap back(w, h, PixelFormat32bppPARGB);
    Graphics g(&back);
    g.DrawImage(g_shell, Rect(0, 0, w, h));
    float s = (float)w / DW < (float)h / DH ? (float)w / DW : (float)h / DH;
    g.TranslateTransform((w - DW * s) / 2, (h - DH * s) / 2);
    g.ScaleTransform(s, s);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.SetTextRenderingHint(s < 0.75f ? TextRenderingHintAntiAliasGridFit : TextRenderingHintAntiAlias);

    /* plaque text */
    gold_text(g, L"TREASURER", f_disp, 54, FontStyleBold, 1000, 154, AC, 0.08f);
    year_str(y, 16, d->year);
    roman(auc, d->year < 0 ? 754 + d->year : 753 + d->year);
    _snwprintf(b, 160, L"AERARIUM \x2022 CITY FINANCIAL REPORT \x2022 %s (AUC %s)", y, auc); b[159] = 0;
    caps(g, b, f_bodyb, 19, FontStyleRegular, Color(255, 0xF3, 0xE4, 0xC0), 1000, 194, AC, 0.05f);
    imp_close(g, L.close_x, L.close_y, L.close_r, d->hot == IMP_CLOSE, d->pressed == IMP_CLOSE);

    /* treasury */
    imp_card(g, L.treas, L"TREASURY");
    if (!ui_draw(g, "coin_emperor", RectF(L.treas.X + 22, L.treas.Y + 59, 106, 106), 0, 0)) {
        gold_disc(g, L.treas.X + 75, L.treas.Y + 112, 46);
        Pen rim(c_goldlo, 2.0f); g.DrawEllipse(&rim, L.treas.X + 29, L.treas.Y + 66, 92.0f, 92.0f);
        Pen in(Color(160, 0x8A, 0x64, 0x24), 1.2f); g.DrawEllipse(&in, L.treas.X + 37, L.treas.Y + 74, 76.0f, 76.0f);
        gold_text(g, L"Dn", f_disp, 34, FontStyleBold, L.treas.X + 75, L.treas.Y + 112, AC, 0.0f);
    }
    fmt_num(n, 32, d->treasury, 0);
    _snwprintf(b, 64, L"%s Dn", n); b[63] = 0;
    gold_text(g, b, f_disp, 62, FontStyleBold, L.treas.X + 140, L.treas.Y + 112, AL, 0.02f,
              Color(255, 0xF0, 0xD0, 0x80), Color(255, 0xC0, 0x8E, 0x34), Color(255, 0x7A, 0x52, 0x18));
    {
        Pen rule(c_rule, 1.0f); g.DrawLine(&rule, L.treas.X + 20, L.treas.Y + 160, L.treas.GetRight() - 20, L.treas.Y + 160);
        const ImpMonth *m = d->nmon ? &d->mon[d->nmon - 1] : NULL;
        if (m && m->known) {
            fmt_num(n, 32, m->income - m->spend, 1);
            _snwprintf(b, 160, L"City treasury balance \x2022 (%s Dn last month)", n);
        } else wcscpy(b, L"City treasury balance");
        float tw = txt(g, b, f_body, 20, FontStyleRegular, c_ink, L.treas.X + 24, L.treas.Y + 182, AL);
        sparkline(g, d, L.treas.X + 36 + tw, L.treas.Y + 170, 60, 20);
    }

    /* population and labour */
    imp_card(g, L.pop, L"POPULATION & LABOUR");
    if (!ui_draw(g, "bust_pair", RectF(L.pop.X + 26, L.pop.Y + 66, 96, 92), 0, 0)) imp_icon(g, IC_CITIZENS, L.pop.X + 72, L.pop.Y + 112, 74);
    fmt_num(n, 32, d->citizens, 0);
    txt(g, n, f_disp, 58, FontStyleBold, c_ink, L.pop.X + 132, L.pop.Y + 100, AL);
    txt(g, L"Citizens", f_body, 24, FontStyleRegular, c_ink, L.pop.X + 134, L.pop.Y + 140, AL);
    imp_ring(g, L.pop.X + 428, L.pop.Y + 112, 46, d->employed_pct, L"Employed");
    {
        Pen rule(c_rule, 1.0f); g.DrawLine(&rule, L.pop.X + 20, L.pop.Y + 165, L.pop.GetRight() - 20, L.pop.Y + 165);
        int emp = (int)((double)d->citizens * d->employed_pct / 100 + 0.5);
        WCHAR a1[32], a2[32];
        fmt_num(a1, 32, emp, 0); fmt_num(a2, 32, d->citizens - emp, 0);
        _snwprintf(b, 160, L"%s employed \x2022 %s unemployed or dependants", a1, a2); b[159] = 0;
        txt(g, b, f_body, 19, FontStyleRegular, c_ink, L.pop.X + 24, L.pop.Y + 186, AL);
    }

    /* taxation */
    imp_card(g, L.tax, L"TAXATION RATES");
    for (int i = 0; i < 2; i++) {
        const WCHAR *lab = i ? d->ind_label : d->pop_label, *bill = i ? d->ind_bill : d->pop_bill;
        int rate = i ? d->ind_tax : d->pop_tax;
        WCHAR up[48];
        wcsncpy(up, lab, 47); up[47] = 0; CharUpperW(up);
        caps(g, up, f_bodyb, 19, FontStyleRegular, c_ink, L.tax.X + 25, L.label_y[i], AL, 0.02f);
        _snwprintf(b, 64, L"(%s)", bill); b[63] = 0;
        txt(g, b, f_body, 18, FontStyleRegular, c_ink2, L.tax.GetRight() - 24, L.label_y[i], AR);
        imp_stepper_btn(g, L.minus[i], 0, d->hot == (i ? IMP_IND_MINUS : IMP_POP_MINUS), d->pressed == (i ? IMP_IND_MINUS : IMP_POP_MINUS));
        _snwprintf(b, 16, L"%d%%", rate); b[15] = 0;
        imp_field(g, L.field[i], b);
        imp_stepper_btn(g, L.plus[i], 1, d->hot == (i ? IMP_IND_PLUS : IMP_POP_PLUS), d->pressed == (i ? IMP_IND_PLUS : IMP_POP_PLUS));
        imp_slider(g, L.track[i], d->tax_max > 0 ? (float)rate / d->tax_max : 0,
                   d->hot == (i ? IMP_IND_SLIDER : IMP_POP_SLIDER) || d->pressed == (i ? IMP_IND_SLIDER : IMP_POP_SLIDER));
    }

    /* accounts */
    year_str(y, 16, d->year - 1);
    _snwprintf(b, 64, L"%s ACCOUNTS", y); b[63] = 0;
    ledger(g, L.acc, b, d->acc_total, 0, d->acc_amt, d);
    year_str(y, 16, d->year);
    _snwprintf(b, 64, L"%s ESTIMATE", y); b[63] = 0;
    ledger(g, L.est, b, d->est_total, 1, d->est_amt, d);

    chart(g, L, d);
    tribute(g, L, d);
    imp_button(g, L.exit, L"EXIT", d->hot == IMP_EXIT, d->pressed == IMP_EXIT);

    Graphics screen(dc);
    screen.DrawImage(&back, Rect(0, 0, w, h));
}

extern "C" int imp_tr_hit(int w, int h, int x, int y, const ImpTreasury *d, int *val)
{
    TrLayout L;
    float s = (float)w / DW < (float)h / DH ? (float)w / DW : (float)h / DH;
    float dx = (x - (w - DW * s) / 2) / s, dy = (y - (h - DH * s) / 2) / s;
    int i;
    tr_layout(L);
    if (val) *val = -1;
    if ((dx - L.close_x) * (dx - L.close_x) + (dy - L.close_y) * (dy - L.close_y) <= (L.close_r + 4) * (L.close_r + 4)) return IMP_CLOSE;
    if (L.exit.Contains(dx, dy)) return IMP_EXIT;
    for (i = 0; i < 2; i++) {
        RectF m = L.minus[i], p = L.plus[i], t = L.track[i];
        m.Inflate(4, 4); p.Inflate(4, 4);
        if (m.Contains(dx, dy)) return i ? IMP_IND_MINUS : IMP_POP_MINUS;
        if (p.Contains(dx, dy)) return i ? IMP_IND_PLUS : IMP_POP_PLUS;
        if (dx >= t.X - 16 && dx <= t.GetRight() + 16 && dy >= t.Y - 16 && dy <= t.GetBottom() + 16) {
            if (val) {
                float f = (dx - t.X) / t.Width;
                int v = (int)(f * d->tax_max + 0.5f);
                *val = v < 0 ? 0 : v > d->tax_max ? d->tax_max : v;
            }
            return i ? IMP_IND_SLIDER : IMP_POP_SLIDER;
        }
    }
    if (dx >= L.px0 && dx < L.px1 && dy >= L.cy0 && dy <= L.cy1) {
        int shown = d->nmon > SHOWN ? SHOWN : d->nmon, k = (int)((dx - L.px0) / L.slot);
        if (k < shown) { if (val) *val = k; return IMP_CHART; }
    }
    if (dy < 262) return IMP_DRAG;
    return IMP_NONE;
}

extern "C" int imp_tr_slider(int w, int h, int x, int which, int tax_max)
{
    TrLayout L;
    float s = (float)w / DW < (float)h / DH ? (float)w / DW : (float)h / DH;
    float dx = (x - (w - DW * s) / 2) / s;
    int v;
    tr_layout(L);
    v = (int)((dx - L.track[which & 1].X) / L.track[which & 1].Width * tax_max + 0.5f);
    return v < 0 ? 0 : v > tax_max ? tax_max : v;
}

/* ==== the game's other dialogs: one skin for all (design/imperial_ui.md, section 4) ==========
 * Each dialog keeps its own layout.  Its frame becomes a drawn one (marble, a red header band with
 * the title, the close seal), its client parchment; the game's etched boxes become gold cards,
 * its push buttons red marble pills and its spin arrows red steppers.  u = pixels per unit (the
 * dialog's enlargement). */
static void prep(Graphics &g)
{
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
}

extern "C" void imp_dlg_metrics(float u, int *top, int *side, int *bottom)
{
    *top = (int)(u * 46 + 0.5f); *side = (int)(u * 7 + 0.5f); *bottom = (int)(u * 8 + 0.5f);
}

static void seal_pos(int W, int top, float u, float *cx, float *cy, float *r)
{
    float y0 = u * 5, y1 = top - u * 9;
    *r = (y1 - y0) * 0.36f;
    *cy = (y0 + y1) / 2;
    *cx = W - u * 7 - u * 6 - *r;
}

extern "C" int imp_dlg_close_hit(int W, int top, float u, int x, int y)
{
    float cx, cy, r;
    seal_pos(W, top, u, &cx, &cy, &r);
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= (r + 2) * (r + 2);
}

extern "C" void imp_dlg_frame(HDC dc, int W, int H, int top, int side, int bottom, float u, const wchar_t *title, int close)
{
    if (!g_ok) return;
    Graphics g(dc);
    prep(g);
    float y0 = u * 5, y1 = top - u * 9;           /* the red band */
    /* marble all round */
    tex_rect(g, t_marble, RectF(0, 0, (REAL)W, (REAL)H), 0.5f);
    {   /* a little shade towards the edges */
        LinearGradientBrush lb(PointF(0, 0), PointF(0, (REAL)H), Color(0, 0, 0, 0), Color(40, 60, 40, 20));
        g.FillRectangle(&lb, RectF(0, 0, (REAL)W, (REAL)H));
    }
    /* dentils under the band */
    {
        SolidBrush d(Color(90, 90, 70, 45));
        float dy = y1 + u * 2.5f, dh = u * 3.5f, step = u * 7;
        for (float x = side + u * 2; x < W - side - u * 4; x += step) g.FillRectangle(&d, RectF(x, dy, step * 0.55f, dh));
    }
    band(g, RectF((REAL)side, y0, (REAL)(W - 2 * side), y1 - y0));
    /* the title, with sprigs either side */
    {
        WCHAR t[96];
        int i, n = 0;
        float cy = (y0 + y1) / 2, px = (y1 - y0) * 0.5f;
        for (i = 0; title && title[i] && n < 95; i++) if (title[i] != L'&' && title[i] != L'.') t[n++] = towupper(title[i]);
        while (n && t[n - 1] == L' ') n--;
        t[n] = 0;
        if (!n || !wcscmp(t, L"DIALOG")) wcscpy(t, L"SPQR");
        float tw = caps(g, t, f_disp, px, FontStyleBold, Color(0, 0, 0, 0), -10000, -10000, AL, 0.12f);
        float room = W - 2 * side - u * 80;
        if (tw > room && tw > 0) { px *= room / tw; tw = room; }
        float cx = W / 2.0f;
        {   /* a darker plate behind the words */
            GraphicsPath p; rr_path(p, RectF(cx - tw / 2 - u * 16, y0 + u * 3, tw + u * 32, y1 - y0 - u * 6), u * 3);
            SolidBrush pb(Color(70, 30, 4, 2)); g.FillPath(&pb, &p);
            Pen pp(Color(200, 0xC9, 0xA0, 0x4A), u * 0.8f); g.DrawPath(&pp, &p);
        }
        gold_text(g, t, f_disp, px, FontStyleBold, cx, cy + u * 0.5f, AC, 0.12f);
        float lx = cx - tw / 2 - u * 21, rx = cx + tw / 2 + u * 21, ll = u * 50;
        float right_end = W - side - u * 8;
        if (close >= 0) { float scx, scy, sr; seal_pos(W, top, u, &scx, &scy, &sr); right_end = scx - sr - u * 6; }
        if (ll > right_end - rx) ll = right_end - rx;
        if (ll > lx - side - u * 8) ll = lx - side - u * 8;
        if (ll >= u * 22) {
            imp_laurel(g, PointF(lx, cy + u * 3), PointF(lx - ll, cy - u * 2), u * 4, 6, ll * 0.24f);
            imp_laurel(g, PointF(rx, cy + u * 3), PointF(rx + ll, cy - u * 2), -u * 4, 6, ll * 0.24f);
        }
    }
    if (close >= 0) {
        float cx, cy, r;
        seal_pos(W, top, u, &cx, &cy, &r);
        imp_close(g, cx, cy, r, close == 1, close == 2);
    }
    /* gold lines: round the window and round the client */
    {
        Pen o(c_goldlo, u * 1.0f);
        g.DrawRectangle(&o, RectF(u * 0.5f, u * 0.5f, W - u * 1.0f, H - u * 1.0f));
        Pen i1(c_gold, u * 1.4f);
        g.DrawRectangle(&i1, RectF(side - u * 1.2f, top - u * 1.2f, W - 2 * side + u * 2.4f, H - top - bottom + u * 2.4f));
    }
}

static void card_frame(Graphics &g, RectF r, float u)
{
    Pen outer(c_gold, u * 1.3f); g.DrawRectangle(&outer, r);
    Pen inner(Color(255, 0xDD, 0xC2, 0x80), u * 0.6f);
    g.DrawRectangle(&inner, RectF(r.X + u * 2.5f, r.Y + u * 2.5f, r.Width - u * 5, r.Height - u * 5));
    float L = u * 7;
    Pen c(c_gold, u * 1.6f);
    SolidBrush b(c_goldlo);
    for (int i = 0; i < 4; i++) {
        float x = (i & 1) ? r.GetRight() + u * 1.5f : r.X - u * 1.5f, y = (i & 2) ? r.GetBottom() + u * 1.5f : r.Y - u * 1.5f;
        float sx = (i & 1) ? -1.0f : 1.0f, sy = (i & 2) ? -1.0f : 1.0f;
        g.DrawLine(&c, x, y, x + sx * L, y);
        g.DrawLine(&c, x, y, x, y + sy * L);
        g.FillRectangle(&b, x - u * 1.4f, y - u * 1.4f, u * 2.8f, u * 2.8f);
    }
}

extern "C" void imp_dlg_back(HDC dc, int w, int h, float u, const ImpBox *bx, int n)
{
    if (!g_ok) return;
    Graphics g(dc);
    prep(g);
    LinearGradientBrush lb(PointF(0, 0), PointF(0, (REAL)h), c_parch, c_parch2);
    g.FillRectangle(&lb, RectF(0, 0, (REAL)w, (REAL)h));
    {   /* soft edges */
        float e = u * 10;
        LinearGradientBrush l1(PointF(0, 0), PointF(e, 0), Color(40, 120, 90, 40), Color(0, 120, 90, 40));
        g.FillRectangle(&l1, RectF(0, 0, e, (REAL)h));
        LinearGradientBrush l2(PointF((REAL)w, 0), PointF(w - e, 0), Color(40, 120, 90, 40), Color(0, 120, 90, 40));
        g.FillRectangle(&l2, RectF(w - e, 0, e, (REAL)h));
        LinearGradientBrush l3(PointF(0, (REAL)h), PointF(0, h - e), Color(40, 120, 90, 40), Color(0, 120, 90, 40));
        g.FillRectangle(&l3, RectF(0, h - e, (REAL)w, e));
    }
    for (int i = 0; i < n; i++) {
        RectF r((REAL)bx[i].r.left, (REAL)bx[i].r.top, (REAL)(bx[i].r.right - bx[i].r.left), (REAL)(bx[i].r.bottom - bx[i].r.top));
        switch (bx[i].kind) {
        case IMPB_CARD: {
            SolidBrush sh(Color(30, 60, 40, 10));
            g.FillRectangle(&sh, r.X + u, r.Y + u * 2, r.Width, r.Height);
            LinearGradientBrush f(PointF(0, r.Y), PointF(0, r.GetBottom()), Color(255, 0xFB, 0xF7, 0xEC), c_parch2);
            g.FillRectangle(&f, r);
            card_frame(g, r, u);
            break;
        }
        case IMPB_INSET: {   /* a pane the game draws into; small ones (icon cells) stay plain */
            if (r.Width < u * 40 || r.Height < u * 30) break;
            r.Inflate(u * 2.5f, u * 2.5f);
            Pen o(c_gold, u * 1.0f); g.DrawRectangle(&o, r);
            Pen i2(Color(255, 0xE6, 0xD6, 0xAC), u * 0.6f);
            g.DrawRectangle(&i2, RectF(r.X + u * 1.5f, r.Y + u * 1.5f, r.Width - u * 3, r.Height - u * 3));
            break;
        }
        case IMPB_LABEL: {   /* a sunken caption: a gold-edged cream plate */
            GraphicsPath p; rr_path(p, RectF(r.X + u * 0.5f, r.Y + u * 0.5f, r.Width - u, r.Height - u), u * 3);
            LinearGradientBrush f(PointF(0, r.Y), PointF(0, r.GetBottom()), Color(255, 0xF3, 0xE2, 0xB4), Color(255, 0xE2, 0xC8, 0x8A));
            g.FillPath(&f, &p);
            Pen o(c_goldlo, u * 0.9f); g.DrawPath(&o, &p);
            break;
        }
        case IMPB_FIELD: {   /* a bordered value */
            GraphicsPath p; rr_path(p, RectF(r.X + u * 0.5f, r.Y + u * 0.5f, r.Width - u, r.Height - u), u * 2.5f);
            LinearGradientBrush f(PointF(0, r.Y), PointF(0, r.GetBottom()), Color(255, 0xE8, 0xDE, 0xC8), Color(255, 0xFB, 0xF7, 0xEC));
            g.FillPath(&f, &p);
            Pen o(Color(255, 0xBE, 0xA8, 0x7C), u * 0.9f); g.DrawPath(&o, &p);
            break;
        }
        }
    }
}

extern "C" void imp_dlg_button(HDC dc, int w, int h, float u, const wchar_t *text, int state)
{
    if (!g_ok) return;
    Graphics g(dc);
    prep(g);
    int pressed = state & IMPS_PRESSED, hot = state & IMPS_HOT;
    WCHAR t[64];
    int i, n = 0;
    for (i = 0; text && text[i] && n < 63; i++) if (text[i] != L'&') t[n++] = towupper(text[i]);
    t[n] = 0;
    if (!n) {   /* an empty button: a gold stud with a red stone */
        float r = (w < h ? w : h) / 2.0f - u * 1.5f, cx = w / 2.0f, cy = h / 2.0f;
        SolidBrush sh(Color(70, 30, 15, 5)); g.FillEllipse(&sh, cx - r + u * 0.6f, cy - r + u * 1.4f, 2 * r, 2 * r);
        gold_disc(g, cx, cy, r);
        float ir = r * 0.55f;
        LinearGradientBrush lb(PointF(0, cy - ir), PointF(0, cy + ir), pressed ? c_redlo : hot ? Color(255, 0xD0, 0x48, 0x3C) : c_redhi,
                               pressed ? c_red : c_redlo);
        g.FillEllipse(&lb, cx - ir, cy - ir, 2 * ir, 2 * ir);
        Pen o(c_goldlo, u * 0.8f); g.DrawEllipse(&o, cx - ir, cy - ir, 2 * ir, 2 * ir);
        SolidBrush gl(Color(150, 255, 235, 220)); g.FillEllipse(&gl, cx - ir * 0.45f, cy - ir * 0.6f, ir * 0.55f, ir * 0.4f);
    } else {
        float m = u * 2.0f;
        RectF r(m, m, w - 2 * m, h - 2 * m - u * 0.6f);
        if (state & IMPS_WREATH) {   /* the pill sits inside a laurel wreath */
            float wx = u * 13, wy = u * 4;
            r = RectF(wx, wy, w - 2 * wx, h - 2 * wy - u * 0.6f);
            float leaf = r.Height * 0.36f, cy = r.Y + r.Height / 2;
            imp_laurel(g, PointF(r.X + r.Height * 0.55f, r.GetBottom() + u * 2.6f), PointF(r.X - u * 2.5f, r.Y - u * 2.2f), -r.Height * 0.55f, 5, leaf);
            imp_laurel(g, PointF(r.GetRight() - r.Height * 0.55f, r.GetBottom() + u * 2.6f), PointF(r.GetRight() + u * 2.5f, r.Y - u * 2.2f), r.Height * 0.55f, 5, leaf);
            (void)cy;
        }
        float rad = r.Height * 0.32f;
        {
            GraphicsPath sp; rr_path(sp, RectF(r.X + u * 0.5f, r.Y + u * 1.8f, r.Width, r.Height), rad);
            SolidBrush sb(Color(80, 30, 10, 5)); g.FillPath(&sb, &sp);
        }
        {
            GraphicsPath gp; rr_path(gp, RectF(r.X - u * 1.8f, r.Y - u * 1.8f, r.Width + u * 3.6f, r.Height + u * 3.6f), rad + u * 1.8f);
            LinearGradientBrush gb(PointF(0, r.Y - u * 2), PointF(0, r.GetBottom() + u * 2), c_goldhi, c_goldlo);
            vgrad3(gb, c_goldhi, c_gold, c_goldlo, 0.5f);
            g.FillPath(&gb, &gp);
            Pen go(Color(255, 0x6A, 0x48, 0x18), u * 0.5f); g.DrawPath(&go, &gp);
        }
        GraphicsPath p; rr_path(p, r, rad);
        tex_fill(g, t_redm, p, 0.35f);
        LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()),
                               pressed ? Color(110, 0x30, 0x05, 0x05) : hot ? Color(190, 0xF0, 0x60, 0x48) : Color(150, 0xD0, 0x40, 0x32),
                               pressed ? Color(40, 0, 0, 0) : Color(60, 0x50, 0x08, 0x06));
        g.FillPath(&lb, &p);
        if (state & IMPS_DEFAULT) { Pen io(Color(170, 0xF3, 0xDB, 0x94), u * 0.7f); GraphicsPath ip;
            rr_path(ip, RectF(r.X + u * 2, r.Y + u * 2, r.Width - u * 4, r.Height - u * 4), rad * 0.7f); g.DrawPath(&io, &ip); }
        float px = r.Height * 0.78f > u * 17 ? u * 17 : r.Height * 0.78f, tw = caps(g, t, f_disp, px, FontStyleBold, Color(0, 0, 0, 0), -10000, -10000, AL, 0.08f);
        if (tw > r.Width - u * 6 && tw > 0) px *= (r.Width - u * 6) / tw;
        gold_text(g, t, f_disp, px, FontStyleBold, r.X + r.Width / 2, r.Y + r.Height / 2 + (pressed ? u * 0.6f : 0), AC, 0.08f,
                  Color(255, 0xFF, 0xF0, 0xB8), Color(255, 0xF0, 0xC8, 0x60), Color(255, 0xB0, 0x82, 0x30));
    }
    if (state & IMPS_DISABLED) {
        SolidBrush dim(Color(130, 0xF0, 0xEA, 0xDC));
        g.FillRectangle(&dim, RectF(0, 0, (REAL)w, (REAL)h));
    }
}

static void arrow_btn(Graphics &g, RectF r, float u, int dir, int pressed)
{
    GraphicsPath p; rr_path(p, r, u * 2);
    LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()), pressed ? c_redlo : c_redhi, pressed ? c_red : c_redlo);
    g.FillPath(&lb, &p);
    Pen o(c_gold, u * 0.9f); g.DrawPath(&o, &p);
    float cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2 + (pressed ? u * 0.4f : 0);
    float k = (r.Width < r.Height ? r.Width : r.Height) * 0.26f;
    PointF t[3];
    switch (dir) {   /* 0 up, 1 down, 2 left, 3 right */
    case 0: t[0] = PointF(cx, cy - k); t[1] = PointF(cx - k * 1.2f, cy + k * 0.7f); t[2] = PointF(cx + k * 1.2f, cy + k * 0.7f); break;
    case 1: t[0] = PointF(cx, cy + k); t[1] = PointF(cx - k * 1.2f, cy - k * 0.7f); t[2] = PointF(cx + k * 1.2f, cy - k * 0.7f); break;
    case 2: t[0] = PointF(cx - k, cy); t[1] = PointF(cx + k * 0.7f, cy - k * 1.2f); t[2] = PointF(cx + k * 0.7f, cy + k * 1.2f); break;
    default: t[0] = PointF(cx + k, cy); t[1] = PointF(cx - k * 0.7f, cy - k * 1.2f); t[2] = PointF(cx - k * 0.7f, cy + k * 1.2f); break;
    }
    SolidBrush a(c_cream); g.FillPolygon(&a, t, 3);
}

extern "C" void imp_dlg_spin(HDC dc, int w, int h, float u, int horz, int pressed, int disabled)
{
    if (!g_ok) return;
    Graphics g(dc);
    prep(g);
    float gap = u * 1.0f;
    if (horz) {
        float bw = (w - gap) / 2.0f;
        arrow_btn(g, RectF(u * 0.5f, u * 0.5f, bw - u, h - u), u, 2, pressed == 2);
        arrow_btn(g, RectF(bw + gap + u * 0.5f, u * 0.5f, bw - u, h - u), u, 3, pressed == 1);
    } else {
        float bh = (h - gap) / 2.0f;
        arrow_btn(g, RectF(u * 0.5f, u * 0.5f, w - u, bh - u), u, 0, pressed == 1);
        arrow_btn(g, RectF(u * 0.5f, bh + gap + u * 0.5f, w - u, bh - u), u, 1, pressed == 2);
    }
    if (disabled) { SolidBrush dim(Color(130, 0xF0, 0xEA, 0xDC)); g.FillRectangle(&dim, RectF(0, 0, (REAL)w, (REAL)h)); }
}

/* ==== the city Toolbox (design/imperial_ui.md): the game's own buttons on a temple panel ========
 * The pictures are the game's INT_CITY sprites (tb_art.h, made by make_tb_art.py): the icons cut
 * out of their teal marble, the three view pictures, and the relief relit as warm marble (or
 * art\relief.png in the game folder, if there is one).  The report selector and the minimap are
 * the game's live picture, scaled into the panel.  Layout in units u = width / 330. */
#include <shlwapi.h>
#include "tb_art.h"
#pragma comment(lib, "shlwapi.lib")

static Bitmap *tb_pic[TB_ART_N];
static int tb_hd[TB_ART_N];            /* 1: a picture from art\toolbox, 2: an icon from art\ui */
static Bitmap *tb_relief_art;
/* HD header art (art\ui\..., cut from the UI kit); each piece falls back to the drawn one */
static Bitmap *h_ped, *h_ban, *h_mid, *h_capl, *h_capr, *h_close, *h_arrow;

/* HD art for a tile, first found wins: art\toolbox\<tile>.png (this tile only), then art\ui\<icon>.png
 * (the icons cut from the HD sheet, shared with other panels); else the game's own picture.  Any
 * size, on a transparent or plain white background.  The order is the game's: 6 top buttons,
 * 3 views, 15 build icons, the relief. */
static const WCHAR *const tb_file[TB_ART_N] = {
    L"rotate_left", L"rotate_right", L"set_flag", L"city_flag", L"province_flag", L"danger_flag",
    L"view_city", L"view_forum", L"view_province",
    L"zoom_in", L"clear_area", L"housing", L"roads", L"forums",
    L"zoom_out", L"water", L"security", L"industry", L"sanitation",
    L"query", L"entertainment", L"worship", L"education", L"amenities",
    L"relief"
};
static const WCHAR *const tb_sheet[TB_ART_N] = {
    L"rotate_left", L"rotate_right", L"flag_white", L"flag_blue", L"flag_yellow", L"flag_red",
    L"civic", L"citizens", L"terrain",
    L"inspect", L"clear_land", L"housing", L"road", L"forum",
    L"demolish", L"water", L"military", L"commerce", L"health",
    L"help", L"entertainment", L"religion", L"education", L"tree",
    NULL
};

/* an opaque picture on white: the white that reaches its border becomes transparent */
static void key_white(Bitmap *b)
{
    int w = (int)b->GetWidth(), h = (int)b->GetHeight(), n = 0, i;
    BitmapData bd;
    Rect r(0, 0, w, h);
    if (w < 3 || h < 3 || b->LockBits(&r, ImageLockModeRead | ImageLockModeWrite, PixelFormat32bppARGB, &bd) != Ok) return;
    DWORD *px = (DWORD *)bd.Scan0;
    int st = bd.Stride / 4;
    for (i = 0; i < w * h && !n; i++) if ((px[(i / w) * st + i % w] >> 24) < 250) n = 1;
    if (!n) {   /* no transparency of its own */
        unsigned char *seen = (unsigned char *)calloc((size_t)w * h, 1);
        int *stack = (int *)malloc(sizeof(int) * ((size_t)w * h * 4 + 8)), sp = 0;
        if (seen && stack) {
#define WHITE(v) (((v) >> 16 & 255) >= 230 && ((v) >> 8 & 255) >= 230 && ((v) & 255) >= 230)
            for (i = 0; i < w; i++) { stack[sp++] = i; stack[sp++] = (h - 1) * w + i; }
            for (i = 1; i < h - 1; i++) { stack[sp++] = i * w; stack[sp++] = i * w + w - 1; }
            while (sp) {
                int k = stack[--sp], x = k % w, y = k / w;
                DWORD *v = &px[y * st + x];
                if (seen[k] || !WHITE(*v)) continue;
                seen[k] = 1;
                *v &= 0x00FFFFFF;
                if (x > 0 && !seen[k - 1]) stack[sp++] = k - 1;
                if (x < w - 1 && !seen[k + 1]) stack[sp++] = k + 1;
                if (y > 0 && !seen[k - w]) stack[sp++] = k - w;
                if (y < h - 1 && !seen[k + w]) stack[sp++] = k + w;
            }
#undef WHITE
            for (int y = 0; y < h; y++)   /* soften the cut: near-white beside it goes part clear */
                for (int x = 1; x < w - 1; x++) {
                    DWORD v = px[y * st + x];
                    if ((v >> 24) && (seen[y * w + x - 1] || seen[y * w + x + 1])) {
                        int m = (int)((v >> 16 & 255) + (v >> 8 & 255) + (v & 255)) / 3;
                        if (m > 200) px[y * st + x] = (v & 0x00FFFFFF) | ((DWORD)(255 - (m - 200) * 4) << 24);
                    }
                }
        }
        free(seen); free(stack);
    }
    b->UnlockBits(&bd);
}
static int tb_tried;
static Bitmap *tb_shell, *tb_ico[24];
static RECT tb_ico_r[24];
static int tb_sw, tb_sh;

static const WCHAR *const tb_caption[24] = {
    NULL, NULL, NULL, NULL, NULL, NULL,
    L"CITY", L"FORUM", L"PROVINCE",
    L"ZOOM IN", L"CLEAR AREA", L"HOUSING", L"ROADS", L"FORUMS",
    L"ZOOM OUT", L"WATER", L"SECURITY", L"INDUSTRY", L"SANITATION",
    L"QUERY", L"ENTERTAIN", L"WORSHIP", L"EDUCATION", L"AMENITIES"
};

static Bitmap *own_copy(Bitmap *b)   /* a PARGB copy that does not need the source any more */
{
    int w = (int)b->GetWidth(), h = (int)b->GetHeight();
    Bitmap *c = new Bitmap(w, h, PixelFormat32bppPARGB);
    Graphics g(c);
    g.SetInterpolationMode(InterpolationModeNearestNeighbor);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.DrawImage(b, 0, 0, w, h);
    return c;
}

/* a picture from the game folder, copied so the file is not held open while the game runs */
static Bitmap *load_own(const WCHAR *rel)
{
    Bitmap *b = load_art(rel), *c;
    if (!b) return NULL;
    c = own_copy(b);
    delete b;
    return c;
}

static int tb_docked;                  /* under the top bar: 1 at the window's left edge, 2 at its right */
static int hud_w, hud_h;               /* the top bar's drawn size (0: to be built again) */
static int tb_prov;                    /* the province's panel */
/* The province has seven of the buttons; three stand on tiles whose city meaning it does not know:
 * the Trading Post on Forums, the Port on Water, Order Cohort on Sanitation. */
#define TBE_TRADE  (TBE_ICON + 4)
#define TBE_PORT   (TBE_ICON + 6)
#define TBE_COHORT (TBE_ICON + 9)
static int tb_gone(int i)
{
    if (i == TBE_ICON || i == TBE_ICON + 5) return 1;                      /* zoom in, zoom out: the mouse wheel does that */
    return tb_prov && (i == TBE_ICON + 2 || i > TBE_ICON + 10);
}


static const WCHAR *tb_word(int i)
{
    if (tb_prov && i == TBE_TRADE) return L"TRADING POST";
    if (tb_prov && i == TBE_PORT) return L"PORT";
    if (tb_prov && i == TBE_COHORT) return L"ORDER COHORT";
    return tb_caption[i];
}

static Bitmap *tb_ppic[3];             /* the province's own three */

static void tb_load(void)
{
    if (tb_tried) return;
    tb_tried = 1;
    for (int i = 0; i < TB_ART_N; i++) {
        IStream *st = SHCreateMemStream(tb_png[i], tb_png_len[i]);
        if (!st) continue;
        Bitmap *b = Bitmap::FromStream(st);
        if (b && b->GetLastStatus() == Ok) tb_pic[i] = own_copy(b);
        delete b;
        st->Release();
    }
    for (int i = 0; i < TB_ART_N; i++) {
        WCHAR rel[64];
        _snwprintf(rel, 64, L"art\\toolbox\\%s.png", tb_file[i]); rel[63] = 0;
        Bitmap *b = load_art(rel);
        int kind = 1;
        if (!b && tb_sheet[i]) {
            _snwprintf(rel, 64, L"art\\ui\\%s.png", tb_sheet[i]); rel[63] = 0;
            if ((b = load_art(rel)) != NULL) kind = 2;
        }
        if (!b && i == TB_ART_N - 1) b = load_art(L"art\\relief.png");
        if (!b) continue;
        Bitmap *c = new Bitmap((INT)b->GetWidth(), (INT)b->GetHeight(), PixelFormat32bppARGB);
        { Graphics g(c); g.DrawImage(b, 0, 0, (INT)b->GetWidth(), (INT)b->GetHeight()); }
        delete b;
        if (kind == 2 || i < TBE_PIC || (i >= TBE_ICON && i < TB_ART_N - 1)) key_white(c);   /* icons, not pictures */
        delete tb_pic[i];
        tb_pic[i] = own_copy(c);
        delete c;
        tb_hd[i] = kind;
    }
    for (int i = 0; i < 3; i++) {
        static const WCHAR *const f[3] = { L"art\\ui\\camel.png", L"art\\ui\\ship.png", L"art\\ui\\eagle_spqr.png" };
        Bitmap *b = load_art(f[i]);
        if (!b) continue;
        Bitmap *c = new Bitmap((INT)b->GetWidth(), (INT)b->GetHeight(), PixelFormat32bppARGB);
        { Graphics g(c); g.DrawImage(b, 0, 0, (INT)b->GetWidth(), (INT)b->GetHeight()); }
        delete b;
        key_white(c);
        tb_ppic[i] = own_copy(c);
        delete c;
    }
    tb_relief_art = tb_pic[TB_ART_N - 1];
    h_ped = load_own(L"art\\ui\\hdr_pediment.png");
    h_ban = load_own(L"art\\ui\\hdr_banner.png");
    h_mid = load_own(L"art\\ui\\hdr_banner_mid.png");
    h_capl = load_own(L"art\\ui\\hdr_cap_left.png");
    h_capr = load_own(L"art\\ui\\hdr_cap_right.png");
    h_close = load_own(L"art\\ui\\btn_close_wreath.png");
    h_arrow = load_own(L"art\\ui\\arrow_down.png");
    if (!(h_mid && h_capl && h_capr)) { delete h_mid; delete h_capl; delete h_capr; h_mid = h_capl = h_capr = NULL; }
}

static float aspect(Bitmap *b) { return b && b->GetWidth() ? (float)b->GetHeight() / (float)b->GetWidth() : 0; }

/* the text-free banner: three pieces (end caps keep their shape, the middle stretches) or one picture */
static void draw_banner_art(Graphics &g, RectF b)
{
    ImageAttributes at; at.SetWrapMode(WrapModeTileFlipXY);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    if (h_mid) {
        float lw = b.Height / aspect(h_capl), rw = b.Height / aspect(h_capr);
        if (lw + rw > b.Width * 0.6f) { float k = b.Width * 0.6f / (lw + rw); lw *= k; rw *= k; }
        g.DrawImage(h_capl, RectF(b.X, b.Y, lw, b.Height), 0, 0, (REAL)h_capl->GetWidth(), (REAL)h_capl->GetHeight(), UnitPixel, &at);
        g.DrawImage(h_mid, RectF(b.X + lw - 0.5f, b.Y, b.Width - lw - rw + 1, b.Height), 0, 0, (REAL)h_mid->GetWidth(), (REAL)h_mid->GetHeight(), UnitPixel, &at);
        g.DrawImage(h_capr, RectF(b.GetRight() - rw, b.Y, rw, b.Height), 0, 0, (REAL)h_capr->GetWidth(), (REAL)h_capr->GetHeight(), UnitPixel, &at);
    } else g.DrawImage(h_ban, b, 0, 0, (REAL)h_ban->GetWidth(), (REAL)h_ban->GetHeight(), UnitPixel, &at);
}

static const WCHAR *const tb_report_name[10] = {
    L"Geography", L"Land Value", L"Water", L"Security", L"Unrest",
    L"Tax Coverage", L"Entertainment", L"Education", L"Illness", L"Markets"
};

/* the report selector, drawn anew at any size in the game's proportions (name, list arrow, legend
 * button), so a click lands on the same part of the game's own selector */
static void tb_selector(Graphics &g, RectF R, float u, int report, int hot, int pressed)
{
    float h = R.Height, w = R.Width;
    {
        LinearGradientBrush lb(PointF(0, R.Y), PointF(0, R.GetBottom()), Color(255, 0x5A, 0x14, 0x12), Color(255, 0x2A, 0x08, 0x07));
        g.FillRectangle(&lb, R);
        Pen gl(c_gold, u * 0.9f); g.DrawLine(&gl, R.X, R.GetBottom() - u * 0.5f, R.GetRight(), R.GetBottom() - u * 0.5f);
        Pen hl(Color(90, 0xF3, 0xDB, 0x94), u * 0.6f); g.DrawLine(&hl, R.X, R.Y + u * 0.4f, R.GetRight(), R.Y + u * 0.4f);
    }
    /* the name */
    {
        const WCHAR *s = report >= 0 && report < 10 ? tb_report_name[report] : L"Map Report";
        float room = w * 0.68f - u * 8, px = h * 0.5f;
        float tw = caps(g, s, f_disp, px, FontStyleBold, Color(0, 0, 0, 0), -10000, -10000, AL, 0.04f);
        if (tw > room && tw > 0) px *= room / tw;
        caps(g, s, f_disp, px, FontStyleBold, Color(200, 20, 4, 2), R.X + u * 6 + u * 0.8f, R.Y + h / 2 + u * 1.2f, AL, 0.04f);
        caps(g, s, f_disp, px, FontStyleBold, Color(255, 0xFA, 0xEE, 0xD2), R.X + u * 6, R.Y + h / 2 + u * 0.4f, AL, 0.04f);
    }
    /* the list arrow */
    {
        float cx = R.X + w * 0.725f, cy = R.Y + h / 2, s = h * 0.62f;
        if (h_arrow) {
            float k = s / (h_arrow->GetHeight() > h_arrow->GetWidth() ? (float)h_arrow->GetHeight() : (float)h_arrow->GetWidth());
            float aw = h_arrow->GetWidth() * k, ah = h_arrow->GetHeight() * k;
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.DrawImage(h_arrow, RectF(cx - aw / 2, cy - ah / 2, aw, ah));
        } else {
            PointF tri[3] = { PointF(cx - s * 0.32f, cy - s * 0.18f), PointF(cx + s * 0.32f, cy - s * 0.18f), PointF(cx, cy + s * 0.26f) };
            SolidBrush gb(hot ? c_goldhi : c_gold); g.FillPolygon(&gb, tri, 3);
            Pen e(c_goldlo, u * 0.6f); g.DrawPolygon(&e, tri, 3);
        }
        Pen d(Color(200, 0x8A, 0x64, 0x24), u * 0.8f);
        g.DrawLine(&d, R.X + w * 0.775f, R.Y + h * 0.15f, R.X + w * 0.775f, R.Y + h * 0.85f);
    }
    /* the legend button: hold it to show the report on the city map */
    {
        RectF b(R.X + w * 0.80f, R.Y + h * 0.14f, w * 0.18f, h * 0.72f);
        float off = pressed ? u * 0.8f : 0;
        b.Offset(off, off);
        GraphicsPath p; rr_path(p, b, u * 2.2f);
        LinearGradientBrush lb(PointF(0, b.Y), PointF(0, b.GetBottom()), pressed ? Color(255, 0xC8, 0xB8, 0x98) : Color(255, 0xFB, 0xF5, 0xE6),
                               pressed ? Color(255, 0xA8, 0x96, 0x74) : Color(255, 0xDA, 0xCB, 0xA8));
        g.FillPath(&lb, &p);
        Pen e(hot ? c_goldhi : c_gold, u * 1.0f); g.DrawPath(&e, &p);
        float q = b.Height * 0.22f, qx = b.X + b.Width * 0.27f, qy = b.Y + b.Height / 2;
        SolidBrush r1(Color(255, 0xB8, 0x2A, 0x22)), y1(Color(255, 0xE6, 0xB8, 0x2E)), b1(Color(255, 0x2E, 0x58, 0xA8));
        g.FillRectangle(&r1, RectF(qx - q, qy - q, q, q));
        g.FillRectangle(&y1, RectF(qx, qy - q, q, q));
        g.FillRectangle(&b1, RectF(qx - q / 2, qy, q, q));
        caps(g, L"?", f_disp, b.Height * 0.62f, FontStyleBold, c_red, b.X + b.Width * 0.7f, qy + u * 0.4f, AC, 0);
    }
}


struct TbGeo {
    float u, x0, iw, ped, band, foot, ms;
    RectF el[TBE_N], banner, footer, relief, frame;
    int show_relief;
};

static RECT rect_of(RectF r)
{
    RECT q;
    q.left = (LONG)floorf(r.X); q.top = (LONG)floorf(r.Y);
    q.right = (LONG)ceilf(r.GetRight()); q.bottom = (LONG)ceilf(r.GetBottom());
    return q;
}

static void tb_geo(int W, int H, TbGeo *G)
{
    float u = W / 330.0f, m = u * 8, x0 = m, iw = W - 2 * m, g = u * 4, gap = u * 6;
    float ped = u * 30, band = u * 44, t6 = (iw - 5 * g) / 6, tw3 = (iw - 2 * g) / 3;
    tb_load();
    /* the HD pediment stands straight on the HD banner, both as wide as the panel's inside */
    if (h_ped) ped = iw * aspect(h_ped) + u * 2;
    if (h_ban) band = iw * aspect(h_ban);
    else if (h_mid) band = u * 50;
    float picH = tw3 / 2 + u * 14, ban = u * 27, foot = u * 22, gh = u * 58;
    float qh = u * 36;                     /* Query: a bar across the panel */
    float fixed = ped + band + gap + gap + t6 + gap + picH + gap + ban + gap + qh + g + 4 * gh + 3 * g + gap + foot + u * 4;
    int rows = tb_prov ? 2 : 4;            /* of tiles under the bar; the province has a second bar below them */
    if (tb_prov) fixed -= 2 * gh + g - qh;
    float A = H - fixed, msf = iw / 162.0f * 0.9f, ms = msf, rh = 0, y;   /* the map a little narrower than the panel */
    if (A < 186 * msf) {                     /* short window: a smaller map, then lower tiles */
        ms = A / 186.0f;
        if (ms < msf * 0.6f) {
            float cut = (186 * msf * 0.6f - A) / rows;
            if (cut > u * 16) cut = u * 16;
            gh -= cut; A += cut * rows; ms = A / 186.0f;
            if (ms < msf * 0.4f) ms = msf * 0.4f;
        }
    } else {                                  /* tall window: higher tiles first, then the relief */
        float more = (A - 186 * msf) / rows;
        if (more > u * 34) more = u * 34;
        gh += more; A -= more * rows;
        if (A - 186 * msf >= u * 48 + gap) rh = A - 186 * msf - gap;
    }
    G->u = u; G->x0 = x0; G->iw = iw; G->ped = ped; G->band = band; G->foot = foot; G->ms = ms;
    y = ped + band + gap;
    {
        float mw = 162 * ms, hx = (W - mw) / 2;
        G->el[TBE_HEADER] = RectF(hx, y, mw, 24 * ms);
        G->el[TBE_MAP] = RectF(hx, y + 24 * ms, mw, 162 * ms);
        G->frame = RectF(hx, y, mw, 186 * ms);
        y += 186 * ms + gap;
    }
    for (int i = 0; i < 6; i++) G->el[TBE_TOP + i] = RectF(x0 + i * (t6 + g), y, t6, t6);
    y += t6 + gap;
    for (int i = 0; i < 3; i++) G->el[TBE_PIC + i] = RectF(x0 + i * (tw3 + g), y, tw3, picH);
    y += picH + gap;
    G->banner = RectF(x0, y, iw, ban);
    y += ban + gap;
    for (int i = 0, k = 0; i < 15; i++) {
        int e = TBE_ICON + i;
        if (tb_gone(e)) G->el[e] = RectF(-100, -100, 0, 0);
        else if (i == 10) G->el[e] = RectF(x0, y, iw, qh);
        else if (tb_prov && e == TBE_COHORT) G->el[e] = RectF(x0, y + qh + g + rows * (gh + g), iw, qh);
        else { G->el[e] = RectF(x0 + (k % 3) * (tw3 + g), y + qh + g + (k / 3) * (gh + g), tw3, gh); k++; }
    }
    y += qh + g + rows * (gh + g) - g + (tb_prov ? g + qh : 0) + gap;
    G->footer = RectF(x0, H - foot - u * 4, iw, foot);
    G->show_relief = rh > 0;
    if (rh > iw * 112 / 162) rh = iw * 112 / 162;
    G->relief = RectF(x0 + u * 2, y + (G->footer.Y - gap - y - rh) / 2, iw - u * 4, rh);
    {
        float r = band * 0.30f, cx = W - m - u * 22;
        if (h_mid) {   /* inside the banner, clear of its right-hand column */
            float rw = band / aspect(h_capr);
            if (rw > iw * 0.3f) rw = iw * 0.3f;
            r = band * 0.26f; cx = x0 + iw - rw - r - u * 2;
        }
        G->el[TBE_SEAL] = RectF(cx - r, ped + band / 2 - r, 2 * r, 2 * r);
    }
}

extern "C" void imp_tb_view(int province)
{
    if (province != tb_prov) { tb_prov = province; delete tb_shell; tb_shell = NULL; }
}

extern "C" void imp_tb_dock(int docked)
{
    if (docked != tb_docked) {
        tb_docked = docked; delete tb_shell; tb_shell = NULL;
        hud_w = 0;      /* the top bar's button goes to the Toolbox's side */
    }
}

extern "C" void imp_tb_layout(int W, int H, ImpTbLayout *L)
{
    TbGeo G;
    tb_geo(W, H, &G);
    for (int i = 0; i < TBE_N; i++) L->r[i] = rect_of(G.el[i]);
    L->relief = rect_of(G.relief);
    L->show_relief = G.show_relief;
    L->u = G.u;
}

static RectF tb_icon_area(const TbGeo &G, int i)
{
    RectF r = G.el[i];
    float u = G.u;
    if (i < TBE_PIC) r.Inflate(-u * 5, -u * 5);
    else if (i < TBE_ICON) { r = RectF(r.X + u * 3, r.Y + u * 3, r.Width - u * 6, r.Height - u * 17); }
    else if (i == TBE_ICON + 10 || (tb_prov && i == TBE_COHORT)) r = RectF(r.X + r.Width * 0.30f, r.Y + u * 4, u * 40, r.Height - u * 8);
    else { r = RectF(r.X + u * 6, r.Y + u * 4, r.Width - u * 12, r.Height - u * 19); }
    return r;
}

static void tb_tile(Graphics &g, RectF r, float u)
{
    GraphicsPath p; rr_path(p, r, u * 2.5f);
    {
        GraphicsPath sp; rr_path(sp, RectF(r.X + u * 0.8f, r.Y + u * 1.6f, r.Width, r.Height), u * 2.5f);
        SolidBrush sb(Color(110, 20, 4, 2)); g.FillPath(&sb, &sp);
    }
    tex_fill(g, t_marble, p, 0.45f);
    {
        LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()), Color(60, 255, 255, 255), Color(50, 90, 70, 40));
        g.FillPath(&lb, &p);
    }
    Pen o(c_gold, u * 1.3f); g.DrawPath(&o, &p);
    GraphicsPath ip; rr_path(ip, RectF(r.X + u * 2.2f, r.Y + u * 2.2f, r.Width - u * 4.4f, r.Height - u * 4.4f), u * 1.5f);
    Pen in(Color(140, 0xFF, 0xF6, 0xDC), u * 0.6f); g.DrawPath(&in, &ip);
}

static void tb_build(int W, int H)
{
    TbGeo G;
    tb_geo(W, H, &G);
    float u = G.u;
    delete tb_shell;
    for (int i = 0; i < 24; i++) { delete tb_ico[i]; tb_ico[i] = NULL; }
    tb_shell = new Bitmap(W, H, PixelFormat32bppPARGB);
    tb_sw = W; tb_sh = H;
    Graphics g(tb_shell);
    prep(g);
    /* porphyry body, gold rule round it */
    tex_rect(g, t_redm, RectF(0, 0, (REAL)W, (REAL)H), 0.5f);
    {
        LinearGradientBrush lb(PointF(0, 0), PointF((REAL)W, 0), Color(70, 0, 0, 0), Color(70, 0, 0, 0));
        Color cs[3] = { Color(70, 0, 0, 0), Color(0, 0, 0, 0), Color(70, 0, 0, 0) }; REAL ps[3] = { 0, 0.5f, 1 };
        lb.SetInterpolationColors(cs, ps, 3);
        g.FillRectangle(&lb, RectF(0, 0, (REAL)W, (REAL)H));
        Pen o(c_goldlo, u * 1.2f); g.DrawRectangle(&o, RectF(u * 0.6f, u * 0.6f, W - u * 1.2f, H - u * 1.2f));
        Pen i1(c_gold, u * 1.4f); g.DrawRectangle(&i1, RectF(u * 3.5f, G.ped + u * 2, W - u * 7, H - G.ped - u * 5.5f));
    }
    /* the pediment: art\ui\hdr_pediment.png, or a marble gable with a gold cornice, the medallion
     * (or ui\eagle.png) at its apex */
    if (h_ped) {
        float ph = G.iw * aspect(h_ped);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.DrawImage(h_ped, RectF(G.x0, G.ped - ph + u * 0.5f, G.iw, ph));   /* overlaps the banner by half a unit: no seam */
    } else {
        PointF tri[3] = { PointF(u * 2, G.ped + u * 1), PointF(W / 2.0f, u * 1.5f), PointF(W - u * 2, G.ped + u * 1) };
        GraphicsPath p; p.AddPolygon(tri, 3);
        tex_fill(g, t_marble, p, 0.5f);
        LinearGradientBrush lb(PointF(0, 0), PointF(0, G.ped), Color(30, 255, 255, 255), Color(70, 90, 70, 40));
        g.FillPath(&lb, &p);
        Pen e(c_gold, u * 2.0f); e.SetLineJoin(LineJoinMiter); g.DrawPath(&e, &p);
        PointF itri[3] = { PointF(u * 14, G.ped - u * 3), PointF(W / 2.0f, u * 7), PointF(W - u * 14, G.ped - u * 3) };
        Pen ie(Color(160, 0x8A, 0x64, 0x24), u * 0.8f); g.DrawPolygon(&ie, itri, 3);
        float cy = G.ped * 0.6f, r = G.ped * 0.34f;
        if (a_eagle) {
            float iw = (float)a_eagle->GetWidth(), ih = (float)a_eagle->GetHeight(), k = G.ped * 0.8f / ih;
            g.DrawImage(a_eagle, RectF(W / 2.0f - iw * k / 2, G.ped * 0.12f, iw * k, ih * k));
        } else {
            imp_laurel(g, PointF(W / 2.0f - r * 1.2f, cy + r * 0.5f), PointF(W / 2.0f - r * 4.2f, cy + r * 0.9f), -r * 0.4f, 5, r * 0.7f);
            imp_laurel(g, PointF(W / 2.0f + r * 1.2f, cy + r * 0.5f), PointF(W / 2.0f + r * 4.2f, cy + r * 0.9f), r * 0.4f, 5, r * 0.7f);
            gold_disc(g, W / 2.0f, cy, r);
            Pen rim(c_goldlo, u * 0.7f); g.DrawEllipse(&rim, W / 2.0f - r, cy - r, 2 * r, 2 * r);
            gold_text(g, L"SPQR", f_disp, r * 0.62f, FontStyleBold, W / 2.0f, cy, AC, 0.02f,
                      Color(255, 0x7B, 0x1E, 0x1B), Color(255, 0x6A, 0x18, 0x14), Color(255, 0x4A, 0x10, 0x0E));
        }
    }
    /* the title band: coin, CONSTRUCTION, (the seal is drawn live) */
    {
        RectF b(G.x0, G.ped, G.iw, G.band);
        float cy = b.Y + b.Height / 2, cr = b.Height * 0.32f;
        if (h_ban || h_mid) draw_banner_art(g, b);   /* the text-free banner; the title is drawn below */
        else {
            band(g, b);
            imp_medallion(g, b.X + u * 6 + cr, cy, cr, NULL);
        }
        float room = b.Width - 2 * (u * 14 + 2 * cr), px = b.Height * 0.44f;
        if (h_ban || h_mid) {   /* between the columns, clear of the seal */
            room = 2 * (G.el[TBE_SEAL].X - G.el[TBE_SEAL].Width * 0.15f - W / 2.0f) - u * 12;   /* the wreath is drawn 1.25 x the seal */
            px = b.Height * 0.38f;
        }
        float tw = caps(g, L"CONSTRUCTION", f_disp, px, FontStyleBold, Color(0, 0, 0, 0), -10000, -10000, AL, 0.08f);
        if (tw > room && tw > 0) px *= room / tw;
        gold_text(g, L"CONSTRUCTION", f_disp, px, FontStyleBold, W / 2.0f, cy + u * 0.5f, AC, 0.08f);
    }
    /* the report selector and minimap: a dark recess in a double gold frame */
    {
        RectF f = G.frame;
        f.Inflate(u * 3, u * 3);
        SolidBrush sh(Color(120, 20, 4, 2)); g.FillRectangle(&sh, RectF(f.X + u, f.Y + u * 2, f.Width, f.Height));
        SolidBrush bk(Color(255, 24, 16, 10)); g.FillRectangle(&bk, f);
        Pen o(c_gold, u * 1.6f); g.DrawRectangle(&o, f);
        f.Inflate(u * 2.2f, u * 2.2f);
        Pen o2(c_goldlo, u * 0.8f); g.DrawRectangle(&o2, f);
    }
    /* the tiles */
    for (int i = 0; i < 24; i++) {
        RectF r = G.el[i];
        if (tb_gone(i)) continue;
        tb_tile(g, r, u);
        const WCHAR *word = tb_word(i);
        if (i == TBE_ICON + 10 || (tb_prov && i == TBE_COHORT)) caps(g, word, f_bodyb, u * 13, FontStyleRegular, c_ink, r.X + r.Width * 0.30f + u * 48, r.Y + r.Height / 2 + u * 0.5f, AL, 0.1f);
        else if (word) {
            float px = u * 9.5f, cy = r.GetBottom() - u * 8.5f;
            float tw = caps(g, word, f_bodyb, px, FontStyleRegular, Color(0, 0, 0, 0), -10000, -10000, AL, 0.06f);
            if (tw > r.Width - u * 8 && tw > 0) px *= (r.Width - u * 8) / tw;
            Pen rule(Color(120, 0xA0, 0x80, 0x48), u * 0.6f);
            g.DrawLine(&rule, r.X + u * 8, r.GetBottom() - u * 16, r.GetRight() - u * 8, r.GetBottom() - u * 16);
            caps(g, word, f_bodyb, px, FontStyleRegular, c_ink, r.X + r.Width / 2, cy, AC, 0.06f);
        }
        /* the icon, scaled once to its place */
        Bitmap *src = tb_pic[i];
        int own = tb_prov ? i == TBE_TRADE ? 0 : i == TBE_PORT ? 1 : i == TBE_COHORT ? 2 : -1 : -1;
        if (own >= 0 && tb_ppic[own]) src = tb_ppic[own];
        else own = -1;
        if (!src) continue;
        RectF a = tb_icon_area(G, i);
        float iw = (float)src->GetWidth(), ih = (float)src->GetHeight(), k = a.Width / iw < a.Height / ih ? a.Width / iw : a.Height / ih;
        int fill = i >= TBE_PIC && i < TBE_ICON && tb_hd[i] != 2;   /* the views' pictures fill their place; an icon fits */
        if (fill) k = a.Width / iw > a.Height / ih ? a.Width / iw : a.Height / ih;
        else if (!tb_hd[i] && own < 0 && k > 2.6f * u / 4) k = 2.6f * u / 4;   /* game icons: at most 2.6 units per original pixel (4x art) */
        int dw = (int)(iw * k + 0.5f), dh = (int)(ih * k + 0.5f);
        if (fill) { dw = (int)a.Width; dh = (int)a.Height; }
        if (dw < 1 || dh < 1) continue;
        Bitmap *ic = new Bitmap(dw, dh, PixelFormat32bppPARGB);
        {
            Graphics gi(ic);
            gi.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            gi.SetPixelOffsetMode(PixelOffsetModeHighQuality);
            ImageAttributes at; at.SetWrapMode(WrapModeTileFlipXY);
            if (fill) {   /* centre crop */
                float sw = dw / k, sh = dh / k;
                gi.DrawImage(src, RectF(0, 0, (REAL)dw, (REAL)dh), (iw - sw) / 2, (ih - sh) / 2, sw, sh, UnitPixel, &at);
            } else gi.DrawImage(src, RectF(0, 0, (REAL)dw, (REAL)dh), 0, 0, iw, ih, UnitPixel, &at);
        }
        tb_ico[i] = ic;
        tb_ico_r[i].left = (LONG)(a.X + (a.Width - dw) / 2); tb_ico_r[i].top = (LONG)(a.Y + (a.Height - dh) / 2);
        tb_ico_r[i].right = tb_ico_r[i].left + dw; tb_ico_r[i].bottom = tb_ico_r[i].top + dh;
        if (fill) {
            Pen pf(Color(200, 0x8A, 0x64, 0x24), u * 0.8f);
            g.DrawRectangle(&pf, RectF((REAL)tb_ico_r[i].left, (REAL)tb_ico_r[i].top, (REAL)dw, (REAL)dh));
        }
    }
    /* the banner (its words are live) */
    {
        RectF b = G.banner;
        band(g, b);
        float cy = b.Y + b.Height / 2, ll = b.Height * 0.9f;
        imp_laurel(g, PointF(b.X + u * 6 + ll, cy + u), PointF(b.X + u * 6, cy - u), u * 2, 4, ll * 0.3f);
        imp_laurel(g, PointF(b.GetRight() - u * 6 - ll, cy + u), PointF(b.GetRight() - u * 6, cy - u), -u * 2, 4, ll * 0.3f);
    }
    /* the relief: relit marble in a gold frame */
    if (G.show_relief && tb_relief_art) {
        RectF r = G.relief;
        float iw = (float)tb_relief_art->GetWidth(), ih = (float)tb_relief_art->GetHeight();
        float k = r.Width / iw > r.Height / ih ? r.Width / iw : r.Height / ih, sw = r.Width / k, sh = r.Height / k;
        SolidBrush sh2(Color(120, 20, 4, 2)); g.FillRectangle(&sh2, RectF(r.X + u, r.Y + u * 2, r.Width, r.Height));
        ImageAttributes at; at.SetWrapMode(WrapModeTileFlipXY);
        g.DrawImage(tb_relief_art, r, (iw - sw) / 2, (ih - sh) * 0.45f, sw, sh, UnitPixel, &at);
        LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()), Color(30, 255, 240, 210), Color(60, 60, 40, 20));
        g.FillRectangle(&lb, r);
        card_frame(g, r, u * 0.8f);
    }
    /* the footer */
    {
        RectF f = G.footer;
        float tw = caps(g, L"ROMA \x00B7 SPQR", f_disp, f.Height * 0.55f, FontStyleBold, Color(0, 0, 0, 0), -10000, -10000, AL, 0.12f);
        RectF p(W / 2.0f - tw / 2 - u * 14, f.Y, tw + u * 28, f.Height);
        Pen l(c_gold, u * 1.0f);
        g.DrawLine(&l, G.x0 + u * 4, f.Y + f.Height / 2, p.X - u * 3, f.Y + f.Height / 2);
        g.DrawLine(&l, p.GetRight() + u * 3, f.Y + f.Height / 2, G.x0 + G.iw - u * 4, f.Y + f.Height / 2);
        band(g, p);
        gold_text(g, L"ROMA \x00B7 SPQR", f_disp, f.Height * 0.55f, FontStyleBold, W / 2.0f, f.Y + f.Height / 2 + u * 0.4f, AC, 0.12f);
    }
}

extern "C" void imp_tb_paint(HDC dc, int W, int H, const ImpToolbox *t, int part)
{
    if (!g_ok || W < 40 || H < 40) return;
    tb_load();
    if (!tb_shell || tb_sw != W || tb_sh != H) tb_build(W, H);
    TbGeo G;
    tb_geo(W, H, &G);
    float u = G.u;
    Graphics g(dc);
    prep(g);
    ImageAttributes clampa; clampa.SetWrapMode(WrapModeTileFlipXY);
    if (part == 0) {
        g.DrawImage(tb_shell, 0, 0, W, H);
        for (int i = 0; i < 24; i++) {
            RectF r = G.el[i];
            if (tb_gone(i)) continue;
            int sel = (t->sel >> i) & 1, hot = t->hot == i, down = t->pressed == i && hot;
            float off = (sel || down) ? u * 1.0f : 0;
            if (sel || down) {
                GraphicsPath p; rr_path(p, r, u * 2.5f);
                SolidBrush d(Color(sel ? 70 : 45, 70, 30, 8)); g.FillPath(&d, &p);
                Pen gl(Color(230, 0xF3, 0xDB, 0x94), u * 2.2f); g.DrawPath(&gl, &p);
            } else if (hot) {
                GraphicsPath p; rr_path(p, r, u * 2.5f);
                SolidBrush d(Color(45, 255, 236, 190)); g.FillPath(&d, &p);
                Pen gl(c_goldhi, u * 1.6f); g.DrawPath(&gl, &p);
            }
            if (tb_ico[i]) {
                RECT q = tb_ico_r[i];
                g.DrawImage(tb_ico[i], (REAL)q.left + off, (REAL)q.top + off, (REAL)(q.right - q.left), (REAL)(q.bottom - q.top));
            }
        }
        {   /* the banner's words */
            RectF b = G.banner;
            WCHAR num[32], s[96];
            float cy = b.Y + b.Height / 2, room = b.Width - b.Height * 2.2f - u * 12, px = b.Height * 0.46f;
            fmt_num(num, 32, t->treasury, 0);
            if (tb_docked) wcscpy(s, L"BUILD & MANAGE");       /* the treasury is in the top bar */
            else { _snwprintf(s, 96, L"SELECT STRUCTURE \x00B7 TREASURY: %s DN", num); s[95] = 0; }
            float tw = caps(g, s, f_disp, px, FontStyleBold, Color(0, 0, 0, 0), -10000, -10000, AL, 0.05f);
            if (!tb_docked && tw > room && px * room / tw < u * 12.5f) {
                _snwprintf(s, 96, L"TREASURY: %s DN", num); s[95] = 0;
                tw = caps(g, s, f_disp, px, FontStyleBold, Color(0, 0, 0, 0), -10000, -10000, AL, 0.05f);
            }
            if (tw > room && tw > 0) px *= room / tw;
            /* ivory on the porphyry, with a dark edge, so the figure reads at a glance */
            caps(g, s, f_disp, px, FontStyleBold, Color(200, 24, 4, 2), b.X + b.Width / 2 + u * 0.9f, cy + u * 1.3f, AC, 0.05f);
            caps(g, s, f_disp, px, FontStyleBold, Color(255, 0xFA, 0xEE, 0xD2), b.X + b.Width / 2, cy + u * 0.4f, AC, 0.05f);
        }
        {
            RectF s = G.el[TBE_SEAL];
            int hot = t->hot == TBE_SEAL, down = t->pressed == TBE_SEAL && hot;
            if (tb_docked) {   /* a gold button with an arrow towards the edge: put the panel away */
                RectF b(s.X - s.Width * 0.1f, s.Y - s.Height * 0.1f, s.Width * 1.2f, s.Height * 1.2f);
                float cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2 + (down ? u * 0.8f : 0), k = b.Width * 0.2f;
                float m = tb_docked == 2 ? -1.0f : 1.0f;      /* at the right: the arrow mirrored */
#define TBX(x) (cx + m * ((x) - cx))
                if (!ui_draw(g, "btn_round_blank", b, hot, down)) gold_disc(g, cx, cy, b.Width / 2);
                Pen a(Color(255, 0xFA, 0xEE, 0xD2), b.Width * 0.085f), e(Color(170, 30, 6, 4), b.Width * 0.16f);
                a.SetLineJoin(LineJoinRound); a.SetStartCap(LineCapRound); a.SetEndCap(LineCapRound);
                e.SetLineJoin(LineJoinRound); e.SetStartCap(LineCapRound); e.SetEndCap(LineCapRound);
                for (int q = 0; q < 2; q++) {
                    float x = cx - k * 0.75f + q * k * 0.95f;
                    PointF p[3] = { PointF(TBX(x + k * 0.6f), cy - k), PointF(TBX(x - k * 0.15f), cy), PointF(TBX(x + k * 0.6f), cy + k) };
                    g.DrawLines(&e, p, 3);
                }
                for (int q = 0; q < 2; q++) {
                    float x = cx - k * 0.75f + q * k * 0.95f;
                    PointF p[3] = { PointF(TBX(x + k * 0.6f), cy - k), PointF(TBX(x - k * 0.15f), cy), PointF(TBX(x + k * 0.6f), cy + k) };
                    g.DrawLines(&a, p, 3);
                }
#undef TBX
            } else if (h_close) {   /* art\ui\btn_close_wreath.png */
                float k = s.Width * 1.25f / (float)h_close->GetWidth(), cw = h_close->GetWidth() * k, ch = h_close->GetHeight() * k, o = down ? u * 0.8f : 0;
                g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                ImageAttributes ia;
                ColorMatrix cm = { { { hot ? 1.12f : 1, 0, 0, 0, 0 }, { 0, hot ? 1.12f : 1, 0, 0, 0 }, { 0, 0, hot ? 1.12f : 1, 0, 0 }, { 0, 0, 0, 1, 0 }, { 0, 0, 0, 0, 1 } } };
                if (down) { cm.m[0][0] = cm.m[1][1] = cm.m[2][2] = 0.8f; }
                ia.SetColorMatrix(&cm);
                g.DrawImage(h_close, RectF(s.X + s.Width / 2 - cw / 2 + o, s.Y + s.Height / 2 - ch / 2 + o, cw, ch), 0, 0,
                            (REAL)h_close->GetWidth(), (REAL)h_close->GetHeight(), UnitPixel, &ia);
            } else imp_close(g, s.X + s.Width / 2, s.Y + s.Height / 2, s.Width / 2, hot, down);
        }
        if (t->grey) {   /* the game greys its windows while a report is open */
            SolidBrush v(Color(120, 120, 118, 112)); g.FillRectangle(&v, RectF(0, 0, (REAL)W, (REAL)H));
        }
    }
    if (t->art && t->art_w >= 162 && t->art_h >= 186) {
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        if (tb_prov) {      /* the province's map is 120 x 120 in a wide green frame */
            Bitmap map(120, 120, t->art_w * 4, PixelFormat32bppRGB, (BYTE *)(t->art + 45 * t->art_w + 21));
            g.DrawImage(&map, G.el[TBE_MAP], 0, 0, 120, 120, UnitPixel, &clampa);
        } else {
            Bitmap map(162, 162, t->art_w * 4, PixelFormat32bppRGB, (BYTE *)(t->art + 24 * t->art_w));
            g.DrawImage(&map, G.el[TBE_MAP], 0, 0, 162, 162, UnitPixel, &clampa);
        }
        if (part == 0 && tb_prov) {     /* the province's name in place of the selector */
            RectF r = G.el[TBE_HEADER];
            LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()), Color(255, 0x50, 0x14, 0x11), Color(255, 0x2A, 0x09, 0x08));
            g.FillRectangle(&lb, r);
            float px = r.Height * 0.46f, tw = txtw(g, t->place, f_disp, px, FontStyleBold);
            if (tw > r.Width - u * 14 && tw > 0) px *= (r.Width - u * 14) / tw;
            txt(g, t->place, f_disp, px, FontStyleBold, Color(255, 0xFA, 0xEE, 0xD2), r.X + r.Width / 2, r.Y + r.Height / 2, AC);
            if (t->grey) { SolidBrush v(Color(120, 120, 118, 112)); g.FillRectangle(&v, r); }
        } else if (part == 0) {
            if (t->report >= 0 && t->report < 10)
                tb_selector(g, G.el[TBE_HEADER], u, t->report, t->hot == TBE_HEADER, t->pressed == TBE_HEADER);
            else {   /* the game's own selector, if the report is not known */
                Bitmap hdr(162, 24, t->art_w * 4, PixelFormat32bppRGB, (BYTE *)t->art);
                g.DrawImage(&hdr, G.el[TBE_HEADER], 0, 0, 162, 24, UnitPixel, &clampa);
            }
            if (t->hot == TBE_HEADER) { Pen hp(Color(160, 0xF3, 0xDB, 0x94), u * 1.0f); g.DrawRectangle(&hp, G.el[TBE_HEADER]); }
            if (t->grey) { SolidBrush v(Color(120, 120, 118, 112)); g.FillRectangle(&v, G.el[TBE_HEADER]); }
        }
    }
}

/* ---- the ruled table (Merchant) ---- */
static void tile_box(Graphics &g, RectF r, float u)
{
    GraphicsPath sp; rr_path(sp, RectF(r.X + u * 0.6f, r.Y + u * 1.2f, r.Width, r.Height), u * 2.5f);
    SolidBrush sb(Color(55, 60, 35, 10)); g.FillPath(&sb, &sp);
    GraphicsPath p; rr_path(p, r, u * 2.5f);
    LinearGradientBrush f(PointF(0, r.Y), PointF(0, r.GetBottom()), Color(255, 0xFC, 0xF8, 0xEE), Color(255, 0xF2, 0xE8, 0xD0));
    g.FillPath(&f, &p);
    Pen o(Color(255, 0x9A, 0x74, 0x3E), u * 1.3f); g.DrawPath(&o, &p);
    GraphicsPath ip; rr_path(ip, RectF(r.X + u * 1.3f, r.Y + u * 1.3f, r.Width - u * 2.6f, r.Height - u * 2.6f), u * 1.6f);
    Pen hi(Color(170, 0xD9, 0xBE, 0x86), u * 0.6f); g.DrawPath(&hi, &ip);
}

static void crate_icon(Graphics &g, RectF b)
{
    float s = b.Width < b.Height ? b.Width : b.Height, a = s * 0.66f, d = s * 0.3f;
    float x0 = b.X + (b.Width - a - d) / 2, y0 = b.Y + (b.Height - a - d) / 2;
    Pen ol(Color(255, 0x4E, 0x32, 0x16), s * 0.06f); ol.SetLineJoin(LineJoinRound);
    PointF top[4] = { PointF(x0, y0 + d), PointF(x0 + d, y0), PointF(x0 + a + d, y0), PointF(x0 + a, y0 + d) };
    PointF side[4] = { PointF(x0 + a, y0 + d), PointF(x0 + a + d, y0), PointF(x0 + a + d, y0 + a), PointF(x0 + a, y0 + d + a) };
    RectF front(x0, y0 + d, a, a);
    SolidBrush ft(Color(255, 0xC4, 0x8C, 0x50)), tp(Color(255, 0xDA, 0xA8, 0x6C)), sd(Color(255, 0x96, 0x62, 0x30));
    g.FillPolygon(&tp, top, 4); g.FillPolygon(&sd, side, 4); g.FillRectangle(&ft, front);
    Pen pl(Color(255, 0x7A, 0x4E, 0x22), s * 0.04f);
    g.DrawLine(&pl, front.X, front.Y + a / 3, front.GetRight(), front.Y + a / 3);
    g.DrawLine(&pl, front.X, front.Y + a * 2 / 3, front.GetRight(), front.Y + a * 2 / 3);
    Pen br(Color(255, 0x6A, 0x40, 0x1A), s * 0.07f);
    g.DrawLine(&br, front.X + s * 0.04f, front.GetBottom() - s * 0.04f, front.GetRight() - s * 0.04f, front.Y + s * 0.04f);
    g.DrawPolygon(&ol, top, 4); g.DrawPolygon(&ol, side, 4); g.DrawRectangle(&ol, front);
}

static void house_icon(Graphics &g, RectF b)
{
    float s = b.Width < b.Height ? b.Width : b.Height, cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2;
    Pen ol(Color(255, 0x4E, 0x32, 0x16), s * 0.06f); ol.SetLineJoin(LineJoinRound);
    float wl = cx - s * 0.40f, wr = cx + s * 0.40f, wt = cy - s * 0.02f, wb = cy + s * 0.44f;
    RectF ch(cx + s * 0.14f, cy - s * 0.46f, s * 0.15f, s * 0.34f);   /* the furnace chimney */
    SolidBrush cb(Color(255, 0xC9, 0xB0, 0x8A)); g.FillRectangle(&cb, ch); g.DrawRectangle(&ol, ch);
    SolidBrush smoke(Color(120, 0x9A, 0x90, 0x84)); g.FillEllipse(&smoke, ch.X - s * 0.02f, ch.Y - s * 0.16f, s * 0.16f, s * 0.13f);
    RectF wall(wl, wt, wr - wl, wb - wt);
    LinearGradientBrush wb_(PointF(0, wt), PointF(0, wb), Color(255, 0xF4, 0xEA, 0xD4), Color(255, 0xDE, 0xCC, 0xA8));
    g.FillRectangle(&wb_, wall);
    PointF roof[3] = { PointF(wl - s * 0.07f, wt + s * 0.02f), PointF(cx - s * 0.02f, cy - s * 0.36f), PointF(wr + s * 0.07f, wt + s * 0.02f) };
    LinearGradientBrush rb(PointF(0, cy - s * 0.36f), PointF(0, wt), Color(255, 0xC8, 0x56, 0x3A), Color(255, 0x9A, 0x36, 0x22));
    g.FillPolygon(&rb, roof, 3);
    SolidBrush door(Color(255, 0x6A, 0x40, 0x1A)); g.FillRectangle(&door, cx - s * 0.08f, wb - s * 0.26f, s * 0.16f, s * 0.26f);
    SolidBrush win(Color(255, 0x7A, 0x5A, 0x30)); g.FillRectangle(&win, wl + s * 0.10f, wt + s * 0.12f, s * 0.12f, s * 0.10f);
    g.DrawRectangle(&ol, wall); g.DrawPolygon(&ol, roof, 3);
}

static int art_into(Graphics &g, RectF b, const char *name);
extern "C" void imp_dlg_table(HDC dc, float u, const ImpTable *t)
{
    if (!g_ok || !t) return;
    Graphics g(dc);
    prep(g);
    RectF r((REAL)t->r.left, (REAL)t->r.top, (REAL)(t->r.right - t->r.left), (REAL)(t->r.bottom - t->r.top));
    SolidBrush body(Color(255, 0xFB, 0xF7, 0xEC)); g.FillRectangle(&body, r);
    RectF hb(r.X, r.Y, r.Width, (REAL)t->head_h);
    {
        LinearGradientBrush hg(PointF(0, hb.Y), PointF(0, hb.GetBottom()), Color(255, 0xF3, 0xE8, 0xCE), Color(255, 0xE6, 0xD5, 0xAE));
        g.FillRectangle(&hg, hb);
    }
    /* rows: a faint band on every other row, then the rules */
    for (int i = 0; i < t->nrow; i++) {
        if (i & 1) { SolidBrush zb(Color(255, 0xF7, 0xF1, 0xE2)); g.FillRectangle(&zb, RectF(r.X, (REAL)t->row[i], r.Width, (REAL)(t->row[i + 1] - t->row[i]))); }
    }
    {
        Pen rl(Color(255, 0xE0, 0xD1, 0xB0), u * 0.8f);
        for (int i = 1; i < t->nrow; i++) g.DrawLine(&rl, r.X + u * 3, (REAL)t->row[i], r.GetRight() - u * 3, (REAL)t->row[i]);
        Pen cl(Color(255, 0xD6, 0xC2, 0x96), u * 0.9f);
        for (int c = 1; c < t->ncol; c++) g.DrawLine(&cl, (REAL)t->col[c], r.Y + u * 2, (REAL)t->col[c], r.GetBottom() - u * 2);
        Pen hl(c_gold, u * 1.2f); g.DrawLine(&hl, r.X, hb.GetBottom(), r.GetRight(), hb.GetBottom());
        Pen hl2(Color(255, 0xEC, 0xDC, 0xB0), u * 0.6f); g.DrawLine(&hl2, r.X, hb.GetBottom() + u * 1.6f, r.GetRight(), hb.GetBottom() + u * 1.6f);
        Pen bo(c_gold, u * 1.1f); g.DrawRectangle(&bo, r);
    }
    for (int c = 0; c < t->ncol && c < 8; c++) {
        if (!t->head[c]) continue;
        float x0 = (float)t->col[c], x1 = (float)t->col[c + 1], px = hb.Height * 0.5f;
        float tw = caps(g, t->head[c], f_disp, px, FontStyleBold, Color(0, 0, 0, 0), -10000, -10000, AL, 0.06f);
        if (tw > x1 - x0 - u * 6 && tw > 0) px *= (x1 - x0 - u * 6) / tw;
        caps(g, t->head[c], f_disp, px, FontStyleBold, Color(255, 0x86, 0x60, 0x26), (x0 + x1) / 2, hb.Y + hb.Height / 2 + u * 0.5f, AC, 0.06f);
    }
    for (int i = 0; i < t->ntile; i++)
        tile_box(g, RectF((REAL)t->tile[i].left, (REAL)t->tile[i].top, (REAL)(t->tile[i].right - t->tile[i].left), (REAL)(t->tile[i].bottom - t->tile[i].top)), u);
    for (int i = 0; i < t->nicon; i++) {
        RectF b((REAL)t->icon[i].left, (REAL)t->icon[i].top, (REAL)(t->icon[i].right - t->icon[i].left), (REAL)(t->icon[i].bottom - t->icon[i].top));
        if (t->icon_kind[i] == IMPI_CRATE) { if (!art_into(g, b, "crate")) crate_icon(g, b); }
        else house_icon(g, b);
    }
}

extern "C" int imp_art_icon(HDC dc, int x, int y, int w, int h, const char *name)
{
    static struct { char name[32]; Bitmap *b; } cache[64];
    static int n;
    Bitmap *b = NULL;
    int i;
    if (!g_ok || !name || !name[0]) return 0;
    for (i = 0; i < n; i++) if (!strcmp(cache[i].name, name)) { b = cache[i].b; break; }
    if (i == n) {
        WCHAR rel[96];
        _snwprintf(rel, 96, L"art\\ui\\%S.png", name); rel[95] = 0;
        b = load_own(rel);   /* a copy in memory: the file is not held open */
        if (n < 64) { strncpy(cache[n].name, name, 31); cache[n].name[31] = 0; cache[n].b = b; n++; }
    }
    if (!b) return 0;
    if (!dc) return 1;
    Graphics g(dc);
    prep(g);
    float bw = (float)b->GetWidth(), bh = (float)b->GetHeight(), sc = w / bw < h / bh ? w / bw : h / bh;
    g.DrawImage(b, RectF(x + (w - bw * sc) / 2, y + (h - bh * sc) / 2, bw * sc, bh * sc));
    return 1;
}

static int art_into(Graphics &g, RectF b, const char *name)   /* an HD picture into a GDI+ target */
{
    HDC dc;
    int ok;
    if (!imp_art_icon(NULL, 0, 0, 0, 0, name)) return 0;
    dc = g.GetHDC();
    ok = imp_art_icon(dc, (int)b.X - 2, (int)b.Y - 2, (int)b.Width + 4, (int)b.Height + 4, name);
    g.ReleaseHDC(dc);
    return ok;
}

static Bitmap *ui_art(const char *name)
{
    static struct { char name[32]; Bitmap *b; } cache[64];
    static int n;
    int i;
    for (i = 0; i < n; i++) if (!strcmp(cache[i].name, name)) return cache[i].b;
    WCHAR rel[96];
    _snwprintf(rel, 96, L"art\\ui\\%S.png", name); rel[95] = 0;
    Bitmap *b = load_own(rel);
    if (n < 64) { strncpy(cache[n].name, name, 31); cache[n].name[31] = 0; cache[n].b = b; n++; }
    return b;
}

/* an HD picture fitted into box (keeps its shape, centred); hot brightens, pressed darkens and
 * nudges it down; 0 if there is no such picture */
static int ui_draw(Graphics &g, const char *name, RectF box, int hot, int pressed)
{
    Bitmap *b = ui_art(name);
    if (!b) return 0;
    float bw = (float)b->GetWidth(), bh = (float)b->GetHeight(), k = box.Width / bw < box.Height / bh ? box.Width / bw : box.Height / bh;
    float w = bw * k, h = bh * k, o = pressed ? box.Height * 0.03f : 0, m = pressed ? 0.82f : hot ? 1.12f : 1.0f;
    InterpolationMode im = g.GetInterpolationMode();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    RectF d(box.X + (box.Width - w) / 2, box.Y + (box.Height - h) / 2 + o, w, h);
    if (m != 1.0f) {
        ImageAttributes ia;
        ColorMatrix cm = { { { m, 0, 0, 0, 0 }, { 0, m, 0, 0, 0 }, { 0, 0, m, 0, 0 }, { 0, 0, 0, 1, 0 }, { 0, 0, 0, 0, 1 } } };
        ia.SetColorMatrix(&cm);
        g.DrawImage(b, d, 0, 0, bw, bh, UnitPixel, &ia);
    } else g.DrawImage(b, d);
    g.SetInterpolationMode(im);
    return 1;
}

/* ==== the bar along the top ===================================================================
 * People, treasury and the date on dark plates set in a porphyry beam, the date in the middle between
 * laurels, the game's own message at the right.  Units u = height / 34. */
static Bitmap *hud_shell;
struct HudGeo { float u; RectF btn, people, gold, date, msg; };

static void hud_geo(int W, int H, HudGeo *G)
{
    float u = H / 34.0f, y = u * 3.5f, h = H - u * 8;
    float pw = u * 186, dw = u * 232, bw = u * 108, g = u * 8, c = W / 2.0f;
    int right = tb_docked == 2;           /* the button stands on the Toolbox's side */
    float left = c - dw / 2 - g, need = (right ? 0 : u * 6 + bw + g) + pw + u * 12 + pw;
    if (need > left) { float k = left / need; pw *= k; bw *= k; g *= k; }           /* a narrow window */
    G->u = u;
    G->btn = RectF(right ? W - u * 6 - bw : u * 6, y + u * 1.5f, bw, h - u * 3);
    G->gold = RectF(left - pw, y, pw, h);
    G->people = RectF(G->gold.X - g - pw, y, pw, h);
    {   /* set the pair in the middle of what is left between the button (or the edge) and the date */
        float room = G->people.X - (right ? u * 6 : G->btn.GetRight() + g);
        if (room > u * 6) { G->people.X -= room / 3; G->gold.X -= room / 6; }
    }
    G->date = RectF(c - dw / 2, u * 1, dw, H - u * 3);
    float mx = G->date.GetRight() + g * 2;
    G->msg = RectF(mx, y, (right ? G->btn.X - g : W - u * 8) - mx, h);
}

static void hud_plate(Graphics &g, RectF r, float u, float round)
{
    GraphicsPath p; rr_path(p, r, round);
    LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()), Color(235, 0x1C, 0x0B, 0x09), Color(225, 0x3C, 0x16, 0x12));
    g.FillPath(&lb, &p);
    RectF q = r; q.Offset(0, u * 0.9f);
    GraphicsPath sp; rr_path(sp, q, round);
    Pen hi(Color(70, 0xF3, 0xDB, 0x94), u * 0.7f); g.DrawPath(&hi, &sp);
    Pen o(c_gold, u * 1.1f); g.DrawPath(&o, &p);
}

static void hud_build(int W, int H)
{
    HudGeo G;
    hud_geo(W, H, &G);
    float u = G.u;
    delete hud_shell;
    hud_shell = new Bitmap(W, H, PixelFormat32bppPARGB);
    hud_w = W; hud_h = H;
    Graphics g(hud_shell);
    prep(g);
    tex_rect(g, t_redm, RectF(0, 0, (REAL)W, (REAL)H), 0.5f);
    {
        LinearGradientBrush lb(PointF(0, 0), PointF(0, (REAL)H), Color(40, 255, 190, 160), Color(150, 14, 2, 2));
        g.FillRectangle(&lb, RectF(0, 0, (REAL)W, (REAL)H));
        /* a gold cornice below, as on the panels */
        LinearGradientBrush gb(PointF(0, H - u * 3), PointF(0, (REAL)H), c_goldhi, c_goldlo);
        g.FillRectangle(&gb, RectF(0, H - u * 2.4f, (REAL)W, u * 1.5f));
        SolidBrush dk(Color(255, 0x1A, 0x06, 0x05)); g.FillRectangle(&dk, RectF(0, H - u * 0.9f, (REAL)W, u * 0.9f));
        Pen t(Color(150, 0xC9, 0xA0, 0x4A), u * 0.7f); g.DrawLine(&t, 0.0f, u * 0.5f, (REAL)W, u * 0.5f);
    }
    hud_plate(g, G.people, u, u * 3);
    hud_plate(g, G.gold, u, u * 3);
    hud_plate(g, G.msg, u, u * 3);
    /* the date: marble, a little higher than the rest, laurels at its sides */
    {
        RectF r = G.date;
        float lh = r.Height * 0.94f;
        {
            GraphicsPath p; rr_path(p, RectF(r.X + u * 1, r.Y + u * 1.5f, r.Width, r.Height), u * 4);
            SolidBrush sh(Color(120, 10, 2, 2)); g.FillPath(&sh, &p);
        }
        GraphicsPath p; rr_path(p, r, u * 4);
        tex_fill(g, t_marble, p, 0.45f);
        LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()), Color(70, 255, 255, 255), Color(70, 110, 80, 40));
        g.FillPath(&lb, &p);
        Pen o(c_gold, u * 1.5f); g.DrawPath(&o, &p);
        GraphicsPath ip; rr_path(ip, RectF(r.X + u * 2.2f, r.Y + u * 2.2f, r.Width - u * 4.4f, r.Height - u * 4.4f), u * 2.6f);
        Pen in(Color(170, 0xC9, 0xA0, 0x4A), u * 0.6f); g.DrawPath(&in, &ip);
        if (!ui_draw(g, "laurel_left", RectF(r.X + u * 7, r.Y + (r.Height - lh) / 2, u * 34, lh), 0, 0))
            imp_laurel(g, PointF(r.X + u * 36, r.GetBottom() - u * 6), PointF(r.X + u * 12, r.Y + u * 6), u * 5, 6, u * 8);
        if (!ui_draw(g, "laurel_right", RectF(r.GetRight() - u * 41, r.Y + (r.Height - lh) / 2, u * 34, lh), 0, 0))
            imp_laurel(g, PointF(r.GetRight() - u * 36, r.GetBottom() - u * 6), PointF(r.GetRight() - u * 12, r.Y + u * 6), -u * 5, 6, u * 8);
    }
    /* the pictures, a little larger than their plates */
    {
        float k = G.people.Height + u * 5;
        if (!ui_draw(g, "citizens", RectF(G.people.X + u * 2, G.people.Y - u * 3, k * 1.35f, k), 0, 0)) imp_icon(g, IC_CITIZENS, G.people.X + u * 20, G.people.Y + G.people.Height / 2, u * 22);
        if (!ui_draw(g, "coin_emperor", RectF(G.gold.X + u * 4, G.gold.Y - u * 1.5f, G.gold.Height + u * 3, G.gold.Height + u * 3), 0, 0)) gold_disc(g, G.gold.X + u * 18, G.gold.Y + G.gold.Height / 2, u * 12);
        ui_draw(g, "scroll", RectF(G.msg.X + u * 4, G.msg.Y + u * 2, u * 24, G.msg.Height - u * 4), 0, 0);
    }
    caps(g, L"POPULATION", f_bodyb, u * 6.6f, FontStyleRegular, c_gold, G.people.X + u * 47, G.people.Y + u * 6.4f, AL, 0.14f);
    caps(g, L"TREASURY", f_bodyb, u * 6.6f, FontStyleRegular, c_gold, G.gold.X + u * 38, G.gold.Y + u * 6.4f, AL, 0.14f);
}

/* a figure's change, at the right of its plate: an arrow and the amount */
static void hud_delta(Graphics &g, RectF r, float u, int v, const WCHAR *what, float left, float head)
{
    WCHAR n[32];
    Color c = v > 0 ? Color(255, 0x7F, 0xD0, 0x8E) : v < 0 ? Color(255, 0xF0, 0x86, 0x74) : Color(255, 0xB8, 0xA4, 0x88);
    float x = r.GetRight() - u * 6, y = r.Y + r.Height * 0.63f, px = u * 9;
    fmt_num(n, 32, v, 1);
    float tw = txtw(g, n, f_bodyb, px, FontStyleRegular);
    if (x - tw - u * 10 < left) return;                      /* no room beside a long figure */
    txt(g, n, f_bodyb, px, FontStyleRegular, c, x, y, AR);
    if (v) {
        float cx = x - tw - u * 5, k = u * 2.7f, s = v > 0 ? -1.0f : 1.0f;
        PointF p[3] = { PointF(cx, y + s * k), PointF(cx - k, y - s * k * 0.8f), PointF(cx + k, y - s * k * 0.8f) };
        SolidBrush b(c); g.FillPolygon(&b, p, 3);
    }
    tw = caps(g, what, f_bodyb, u * 5.4f, FontStyleRegular, Color(0, 0, 0, 0), -10000, -10000, AL, 0.06f);
    if (x - tw > head + u * 5) caps(g, what, f_bodyb, u * 5.4f, FontStyleRegular, Color(255, 0xA8, 0x90, 0x6C), x, r.Y + u * 6.4f, AR, 0.06f);
}

extern "C" int imp_hud_hit(int W, int H, int x, int y)
{
    HudGeo G;
    hud_geo(W, H, &G);
    return G.btn.Contains((REAL)x, (REAL)y) ? HUD_TOOLBOX : HUD_NONE;
}

extern "C" void imp_hud_paint(HDC dc, int W, int H, const ImpHud *d)
{
    HudGeo G;
    WCHAR b[200], n[32];
    if (!g_ok || W < 100 || H < 12) return;
    if (!hud_shell || hud_w != W || hud_h != H) hud_build(W, H);
    hud_geo(W, H, &G);
    float u = G.u;
    Bitmap back(W, H, PixelFormat32bppPARGB);
    Graphics g(&back);
    prep(g);
    g.DrawImage(hud_shell, 0, 0, W, H);
    {   /* the Toolbox's button */
        RectF r = G.btn;
        int hot = d->hot == HUD_TOOLBOX, down = d->pressed == HUD_TOOLBOX && hot;
        float cy = r.Y + r.Height / 2 + (down ? u * 0.6f : 0), k = u * 3.4f, ax = r.X + u * 11;
        GraphicsPath p; rr_path(p, r, u * 3);
        LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom()), hot && !down ? c_redhi : down ? c_redlo : Color(255, 0x8C, 0x27, 0x21), down ? c_red : c_redlo);
        g.FillPath(&lb, &p);
        Pen o(hot ? c_goldhi : c_gold, u * 1.1f); g.DrawPath(&o, &p);
        Pen a(c_cream, u * 1.7f); a.SetLineJoin(LineJoinRound); a.SetStartCap(LineCapRound); a.SetEndCap(LineCapRound);
        float s = (d->open ? 1.0f : -1.0f) * (tb_docked == 2 ? -1.0f : 1.0f);   /* hide: towards the Toolbox's edge */
        for (int q = 0; q < 2; q++) {
            float x = ax + (q ? u * 2.4f : -u * 2.4f);
            PointF c[3] = { PointF(x + s * k * 0.4f, cy - k), PointF(x - s * k * 0.4f, cy), PointF(x + s * k * 0.4f, cy + k) };
            g.DrawLines(&a, c, 3);
        }
        const WCHAR *t = d->open ? L"HIDE TOOLBOX" : L"SHOW TOOLBOX";
        float px = u * 8, room = r.GetRight() - ax - u * 13, tw = caps(g, t, f_bodyb, px, FontStyleRegular, Color(0, 0, 0, 0), -10000, -10000, AL, 0.05f);
        if (tw > room) px *= room / tw;
        caps(g, t, f_bodyb, px, FontStyleRegular, c_cream, ax + u * 8, cy + u * 0.3f, AL, 0.05f);
    }
    const Color ivory(255, 0xFB, 0xF1, 0xDA);
    {
        RectF r = G.people;
        fmt_num(n, 32, d->people, 0);
        txt(g, n, f_disp, u * 15.5f, FontStyleBold, ivory, r.X + u * 47, r.Y + r.Height * 0.64f, AL);
        if (d->people_known && d->people_d) hud_delta(g, r, u, d->people_d, L"THIS MONTH", r.X + u * 47 + txtw(g, n, f_disp, u * 15.5f, FontStyleBold),
                                                      r.X + u * 47 + caps(g, L"POPULATION", f_bodyb, u * 6.6f, FontStyleRegular, Color(0, 0, 0, 0), -10000, -10000, AL, 0.14f));
    }
    {
        RectF r = G.gold;
        fmt_num(n, 32, d->treasury, 0);
        _snwprintf(b, 64, L"%s Dn", n); b[63] = 0;
        txt(g, b, f_disp, u * 15.5f, FontStyleBold, d->treasury < 0 ? Color(255, 0xFF, 0x9A, 0x86) : ivory, r.X + u * 38, r.Y + r.Height * 0.64f, AL);
        if (d->net_known) hud_delta(g, r, u, d->net, d->net < 0 ? L"LOSS / MONTH" : L"PROFIT / MONTH", r.X + u * 38 + txtw(g, b, f_disp, u * 15.5f, FontStyleBold),
                                    r.X + u * 38 + caps(g, L"TREASURY", f_bodyb, u * 6.6f, FontStyleRegular, Color(0, 0, 0, 0), -10000, -10000, AL, 0.14f));
    }
    {   /* month and year, and how far the year has come */
        RectF r = G.date;
        float c = r.X + r.Width / 2, w = r.Width - u * 96;
        WCHAR y[24], m[24];
        year_str(y, 24, d->year);
        wcscpy(m, month_names[d->month < 0 || d->month > 11 ? 0 : d->month]); CharUpperW(m);
        _snwprintf(b, 64, L"%s  \x2022  %s", m, y); b[63] = 0;
        float px = u * 13, tw = caps(g, b, f_disp, px, FontStyleBold, Color(0, 0, 0, 0), -10000, -10000, AL, 0.04f);
        if (tw > w) px *= w / tw;
        caps(g, b, f_disp, px, FontStyleBold, c_red, c, r.Y + r.Height * 0.43f, AC, 0.04f);
        float pw = w * 0.86f, gap = u * 1.6f, sw = (pw - 11 * gap) / 12, x = c - pw / 2, py = r.Y + r.Height * 0.76f;
        for (int i = 0; i < 12; i++) {
            RectF q(x + i * (sw + gap), py, sw, u * 2.6f);
            SolidBrush f(i < d->month ? c_gold : i == d->month ? c_redhi : Color(110, 0x8A, 0x78, 0x58)); g.FillRectangle(&f, q);
        }
    }
    {   /* the game's message; PAUSED */
        RectF r = G.msg;
        float x = r.X + u * 33, right = r.GetRight() - u * 7, cy = r.Y + r.Height / 2;
        if (d->paused) {
            float px = u * 8.5f, tw = caps(g, L"PAUSED", f_bodyb, px, FontStyleRegular, Color(0, 0, 0, 0), -10000, -10000, AL, 0.1f);
            RectF q(right - tw - u * 22, cy - u * 7.5f, tw + u * 22, u * 15);
            GraphicsPath p; rr_path(p, q, u * 3);
            LinearGradientBrush lb(PointF(0, q.Y), PointF(0, q.GetBottom()), Color(255, 0xE6, 0xC0, 0x66), Color(255, 0xB0, 0x82, 0x32));
            g.FillPath(&lb, &p);
            SolidBrush k(Color(255, 0x3A, 0x12, 0x0C));
            g.FillRectangle(&k, RectF(q.X + u * 6, cy - u * 3.6f, u * 2.4f, u * 7.2f)); g.FillRectangle(&k, RectF(q.X + u * 10.6f, cy - u * 3.6f, u * 2.4f, u * 7.2f));
            caps(g, L"PAUSED", f_bodyb, px, FontStyleRegular, Color(255, 0x3A, 0x12, 0x0C), q.X + u * 16.5f, cy + u * 0.3f, AL, 0.1f);
            right = q.X - u * 6;
        }
        if (right > x + u * 20 && d->msg[0]) {
            FontFamily *ff = d->idle ? f_disp : f_body;
            float px = u * (d->idle ? 12.5f : 10.5f), tw = txtw(g, d->msg, ff, px, FontStyleRegular);
            if (tw > right - x) px *= (right - x) / tw < 0.72f ? 0.72f : (right - x) / tw;
            g.SetClip(RectF(x, r.Y, right - x, r.Height));
            txt(g, d->msg, ff, px, FontStyleRegular, d->idle ? c_gold : ivory, x, cy, AL);
            g.ResetClip();
        }
    }
    Graphics screen(dc);
    screen.DrawImage(&back, 0, 0, W, H);
}

/* ==== the Forum's hall ========================================================================
 * The picture fills the window; the eleven pages are glass plates along its foot: the picture blurred behind a
 * wine-dark tint, a gold line, a small picture and the word.  Units u = width / 620. */
static Bitmap *fr_glass;            /* the blurred foot of the picture */
static int fr_glass_y;

static const struct { int page; const char *art; } fr_btn[11] = {
    { 10, "religion" }, { 11, "terrain" }, { 4, "eagle_spqr" }, { 6, "military" }, { 1, "coin_emperor" },
    { 3, "scroll" }, { 2, "bust_pair" }, { 8, "glyph_people" }, { 7, "amphorae" }, { 5, "help" },
    { 9, NULL }
};

extern "C" void imp_forum_layout(int W, int H, ImpForum *f)
{
    float u = W / 620.0f, m = u * 11, gap = u * 5, h = u * 30, ew = u * 74;
    float y = H - m - 2 * h - gap, w = (W - 2 * m - ew - 5 * gap) / 5;
    f->u = u; f->n = 11;
    for (int i = 0; i < 11; i++) {
        RectF r = i < 10 ? RectF(m + (i % 5) * (w + gap), y + (i / 5) * (h + gap), w, h) : RectF(W - m - ew, y, ew, 2 * h + gap);
        f->b[i].page = fr_btn[i].page;
        SetRect(&f->b[i].r, (int)(r.X + 0.5f), (int)(r.Y + 0.5f), (int)(r.GetRight() + 0.5f), (int)(r.GetBottom() + 0.5f));
    }
    SetRect(&f->band, 0, (int)(y - u * 2), W, H);
}

static void fr_blur(DWORD *p, int w, int h, int r)      /* three box blurs each way */
{
    int big = w > h ? w : h, n = 2 * r + 1;
    DWORD *t = (DWORD *)malloc((size_t)big * 4);
    if (!t) return;
    for (int pass = 0; pass < 6; pass++) {
        int across = pass < 3, lines = across ? h : w, len = across ? w : h, st = across ? 1 : w;
        for (int l = 0; l < lines; l++) {
            DWORD *o = p + (across ? (size_t)l * w : (size_t)l);
            int s[3] = { 0, 0, 0 };
            for (int i = -r; i <= r; i++) { DWORD c = o[(size_t)(i < 0 ? 0 : i >= len ? len - 1 : i) * st]; s[0] += c & 255; s[1] += (c >> 8) & 255; s[2] += (c >> 16) & 255; }
            for (int x = 0; x < len; x++) {
                t[x] = 0xFF000000u | ((DWORD)(s[2] / n) << 16) | ((DWORD)(s[1] / n) << 8) | (DWORD)(s[0] / n);
                DWORD a = o[(size_t)(x + r + 1 >= len ? len - 1 : x + r + 1) * st], b = o[(size_t)(x - r < 0 ? 0 : x - r) * st];
                s[0] += (int)(a & 255) - (int)(b & 255); s[1] += (int)((a >> 8) & 255) - (int)((b >> 8) & 255); s[2] += (int)((a >> 16) & 255) - (int)((b >> 16) & 255);
            }
            for (int x = 0; x < len; x++) o[(size_t)x * st] = t[x];
        }
    }
    free(t);
}

extern "C" void imp_forum_shell(DWORD *px, int W, int H, const ImpForum *f)
{
    if (!g_ok) return;
    float u = f->u;
    int y0 = f->band.top - (int)(u * 6), gh;
    if (y0 < 0) y0 = 0;
    gh = H - y0;
    {
        Bitmap bm(W, H, W * 4, PixelFormat32bppRGB, (BYTE *)px);
        Graphics g(&bm);
        float ys = f->band.top - u * 46;
        LinearGradientBrush lb(PointF(0, ys - 1), PointF(0, (REAL)H), Color(0, 12, 4, 4), Color(130, 12, 4, 4));
        g.FillRectangle(&lb, RectF(0, ys, (REAL)W, H - ys));
    }
    delete fr_glass; fr_glass_y = y0;
    fr_glass = new Bitmap(W, gh, PixelFormat32bppRGB);
    BitmapData bd;
    Rect r(0, 0, W, gh);
    DWORD *t = (DWORD *)malloc((size_t)W * gh * 4);
    if (t) {
        memcpy(t, px + (size_t)y0 * W, (size_t)W * gh * 4);
        fr_blur(t, W, gh, (int)(u * 2.2f) + 1);
        if (fr_glass->LockBits(&r, ImageLockModeWrite, PixelFormat32bppRGB, &bd) == Ok) {
            for (int y = 0; y < gh; y++) memcpy((BYTE *)bd.Scan0 + y * bd.Stride, t + (size_t)y * W, (size_t)W * 4);
            fr_glass->UnlockBits(&bd);
        }
        free(t);
    }
}

static Color mix(Color a, Color b, float t)
{
    #define MX(q) (BYTE)(a.Get##q() + (b.Get##q() - a.Get##q()) * t + 0.5f)
    return Color(MX(A), MX(R), MX(G), MX(B));
    #undef MX
}

extern "C" void imp_forum_paint(DWORD *px, int W, int H, const ImpForum *f)
{
    if (!g_ok || !fr_glass) return;
    Bitmap bm(W, H, W * 4, PixelFormat32bppRGB, (BYTE *)px);
    Graphics g(&bm);
    prep(g);
    float u = f->u, lpx = u * 10.2f;
    {   /* one size of letters for all, the largest at which the longest word fits */
        static float fit; static int fit_w; static WCHAR fit_s[42];
        if (fit_w != W || wcscmp(fit_s, f->b[1].label)) {
            for (int i = 0; i < f->n; i++) {
                float room = (f->b[i].r.right - f->b[i].r.left) - u * (i < 10 && fr_btn[i].art && ui_art(fr_btn[i].art) ? 38 : 12);
                float tw = caps(g, f->b[i].label, f_disp, lpx, FontStyleBold, Color(0, 0, 0, 0), -10000, -10000, AL, 0.06f);
                if (tw > room && tw > 0) lpx *= room / tw;
            }
            fit = lpx; fit_w = W; wcscpy(fit_s, f->b[1].label);
        }
        lpx = fit;
    }
    for (int i = 0; i < f->n; i++) {
        const ImpForumBtn &b = f->b[i];
        int exit = i == 10;
        float h = b.heat < 0 ? 0 : b.heat > 1 ? 1 : b.heat, dy = b.down ? u * 0.8f : 0, rad = u * 5;
        RectF r((REAL)b.r.left, (REAL)b.r.top, (REAL)(b.r.right - b.r.left), (REAL)(b.r.bottom - b.r.top));
        /* shadow, and a glow under the pointer */
        for (int k = 3; k >= 1; k--) {
            RectF q = r; q.Offset(0, u * 1.2f); q.Inflate(u * k * 0.8f, u * k * 0.8f);
            GraphicsPath p; rr_path(p, q, rad + u * k * 0.8f);
            SolidBrush sb(Color(34, 0, 0, 0)); g.FillPath(&sb, &p);
        }
        if (h > 0.01f) for (int k = 4; k >= 1; k--) {
            RectF q = r; q.Inflate(u * k * 0.9f, u * k * 0.9f);
            GraphicsPath p; rr_path(p, q, rad + u * k * 0.9f);
            SolidBrush sb(Color((BYTE)(30 * h), 0xFF, 0xC8, 0x50)); g.FillPath(&sb, &p);
        }
        GraphicsPath p; rr_path(p, r, rad);
        {   /* the glass */
            TextureBrush tb(fr_glass, WrapModeClamp);
            tb.TranslateTransform(0, (REAL)fr_glass_y);
            g.FillPath(&tb, &p);
            Color a = exit ? Color(150, 0x9C, 0x26, 0x20) : Color(92, 0x58, 0x22, 0x20), z = exit ? Color(185, 0x56, 0x10, 0x0E) : Color(150, 0x1E, 0x0A, 0x0C);
            Color ha = exit ? Color(220, 0xC8, 0x40, 0x32) : Color(200, 0xA8, 0x32, 0x28), hz = exit ? Color(225, 0x78, 0x1A, 0x16) : Color(205, 0x5A, 0x14, 0x12);
            a = mix(a, ha, h); z = mix(z, hz, h);
            if (b.down) { Color t = a; a = mix(z, Color(220, 0x20, 0x06, 0x06), 0.5f); z = t; }
            LinearGradientBrush lb(PointF(0, r.Y - 1), PointF(0, r.GetBottom() + 1), a, z);
            g.FillPath(&lb, &p);
        }
        if (!b.down) {   /* light on the upper half */
            g.SetClip(&p);
            LinearGradientBrush lb(PointF(0, r.Y - 1), PointF(0, r.Y + r.Height * 0.5f), Color((BYTE)(52 + 40 * h), 255, 240, 220), Color(4, 255, 240, 220));
            g.FillRectangle(&lb, RectF(r.X, r.Y, r.Width, r.Height * 0.48f));
            g.ResetClip();
        }
        {
            GraphicsPath ip; rr_path(ip, RectF(r.X + u * 2, r.Y + u * 2, r.Width - u * 4, r.Height - u * 4), rad - u * 2);
            Pen in(mix(Color(58, 0xF3, 0xDB, 0x94), Color(130, 0xF3, 0xDB, 0x94), h), u * 0.5f); g.DrawPath(&in, &ip);
            LinearGradientBrush gb(PointF(0, r.Y - 1), PointF(0, r.GetBottom() + 1), mix(c_gold, c_goldhi, 0.35f + 0.65f * h), mix(c_goldlo, c_gold, h));
            Pen o(&gb, u * 1.15f); g.DrawPath(&o, &p);
        }
        float cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2 + dy, px1 = exit ? lpx * 1.25f : lpx;
        if (fr_btn[i].art && ui_draw(g, fr_btn[i].art, RectF(r.X + u * 5, r.Y + u * 4 + dy, u * 22, r.Height - u * 8), h > 0.5f, 0)) cx = (r.X + u * 30 + r.GetRight() - u * 6) / 2;
        gold_text(g, b.label, f_disp, px1, FontStyleBold, cx, cy, AC, 0.06f, mix(Color(255, 0xFB, 0xE9, 0xB8), Color(255, 0xFF, 0xFA, 0xE6), h),
                  mix(Color(255, 0xEC, 0xC8, 0x6C), Color(255, 0xFF, 0xE8, 0xA6), h), mix(Color(255, 0xC0, 0x92, 0x3C), Color(255, 0xE8, 0xBE, 0x62), h));
    }
}
