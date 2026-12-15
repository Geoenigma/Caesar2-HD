/* forum.inc - part of c2hd.c: the Forum's main page as a full-colour picture with the buttons drawn live on it.
 *
 * The game's own page is a 620 x 380 picture in 256 colours with blank stone panels; it stamps eleven stones
 * and a label on each, and finds the figure under the pointer in a table (FORUM_X.GD8).  With
 * [Backgrounds] Forum= set, none of that reaches the screen while the main page is up: the window takes the
 * picture's own shape, the picture is shown in full colour at screen resolution, and the buttons are glass
 * plates drawn over it (imperial.cpp, imp_forum_*).  forum_Map.png says which figure stands for which page;
 * a figure and its button light up together.  A click is handed to the game as a click on the stone of the
 * same page, so sounds, reports and rules stay the game's own.  The pages inside the same window (the ratings
 * and the empire map) are drawn by the game as before, and the window goes back to their size meanwhile. */
#define G_FORUM_PAGE   0x4DE37C   /* 0 the hall, 10 the ratings, 11 the empire map */
#define G_FORUM_OPEN   0x54F864   /* BYTE: the page whose report is open */
#define G_FORUM_FIRST  0x4DE388   /* BYTE: 1 = open the Plebs report at the first mouse move */
#define FORUM_DLGPROC  0x4A20B9
#define GAME_STRING    0x462497   /* (group, index, char *out) */
#define FR_TIMER       0xC2F0
#define FR_N           12         /* page numbers 1..11 */

static int g_fr_state;                  /* 0 not tried, 1 ready, -1 the game's own page */
static char g_fr_pic[MAX_PATH];
static int g_fr_iw, g_fr_ih;            /* the picture's own size */
static int g_fr_ax = 50, g_fr_ay = 60;
static BYTE *g_fr_map; static int g_fr_mw, g_fr_mh;   /* page numbers, any size */
static DWORD *g_fr_bg; static int g_fr_w, g_fr_h;     /* the picture at window size, shaded behind the buttons */
static BYTE *g_fr_mask[FR_N];           /* g_fr_w x g_fr_h, soft edges; made on first use */
static float g_fr_heat[FR_N];
static int g_fr_hot, g_fr_down, g_fr_track;
static ImpForum g_fr;

/* a picture at its own size, 0x00RRGGBB; px NULL = only the size */
static int wic_native(const char *path, int *pw, int *ph, DWORD **px)
{
    WCHAR wp[MAX_PATH];
    IWICImagingFactory *fac = NULL; IWICBitmapDecoder *dec = NULL; IWICBitmapFrameDecode *frm = NULL; IWICFormatConverter *cnv = NULL;
    UINT w = 0, h = 0;
    int ok = 0;
    MultiByteToWideChar(CP_ACP, 0, path, -1, wp, MAX_PATH);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&fac))) return 0;
    if (SUCCEEDED(IWICImagingFactory_CreateDecoderFromFilename(fac, wp, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, 0, &frm)) && SUCCEEDED(IWICBitmapFrameDecode_GetSize(frm, &w, &h)) &&
        w > 0 && h > 0 && w <= 16384 && h <= 16384) {
        *pw = (int)w; *ph = (int)h;
        if (!px) ok = 1;
        else if (SUCCEEDED(IWICImagingFactory_CreateFormatConverter(fac, &cnv)) &&
                 SUCCEEDED(IWICFormatConverter_Initialize(cnv, (IWICBitmapSource *)frm, &GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom)) &&
                 (*px = (DWORD *)malloc((size_t)w * h * 4)) != NULL) {
            ok = SUCCEEDED(IWICFormatConverter_CopyPixels(cnv, NULL, w * 4, w * h * 4, (BYTE *)*px));
            if (!ok) { free(*px); *px = NULL; }
        }
    }
    if (cnv) IWICFormatConverter_Release(cnv);
    if (frm) IWICBitmapFrameDecode_Release(frm);
    if (dec) IWICBitmapDecoder_Release(dec);
    IWICImagingFactory_Release(fac);
    return ok;
}

static void fr_path(const char *key, const char *def, char *out)
{
    char rel[MAX_PATH];
    GetPrivateProfileStringA("Backgrounds", key, def, rel, sizeof rel, g_ini);
    if (!rel[0]) out[0] = 0;
    else if (rel[1] == ':' || rel[0] == '\\') lstrcpynA(out, rel, MAX_PATH);
    else { _snprintf(out, MAX_PATH, "%s%s", g_dir, rel); out[MAX_PATH - 1] = 0; }
}

static int pct(const char *key, int def)
{
    int v = GetPrivateProfileIntA("Backgrounds", key, def, g_ini);
    return v < 0 ? 0 : v > 100 ? 100 : v;
}

static int fr_ready(void)
{
    char p[MAX_PATH];
    DWORD *m = NULL;
    size_t i, n;
    if (g_fr_state) return g_fr_state > 0;
    g_fr_state = -1;
    fr_path("Forum", "backgrounds\\forum_Background.jpg", g_fr_pic);
    if (!g_fr_pic[0] || GetFileAttributesA(g_fr_pic) == INVALID_FILE_ATTRIBUTES) return 0;
    if (!g_imp_ready) g_imp_ready = imp_init(g_dir, g_ini) ? 1 : -1;
    if (g_imp_ready < 0 || !wic_native(g_fr_pic, &g_fr_iw, &g_fr_ih, NULL)) return 0;
    g_fr_ax = pct("ForumAlignX", 50); g_fr_ay = pct("ForumAlignY", 60);
    fr_path("ForumMap", "backgrounds\\forum_Map.png", p);
    if (p[0] && GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES && wic_native(p, &g_fr_mw, &g_fr_mh, &m)) {
        n = (size_t)g_fr_mw * g_fr_mh;
        if ((g_fr_map = (BYTE *)malloc(n)) != NULL)
            for (i = 0; i < n; i++) { int v = (int)((m[i] & 0xFF) + 10) / 20; g_fr_map[i] = (BYTE)(v < FR_N ? v : 0); }
        free(m);
    }
    log_line("forum: %s %dx%d, figures %s", g_fr_pic, g_fr_iw, g_fr_ih, g_fr_map ? "mapped" : "not mapped");
    g_fr_state = 1;
    return 1;
}

/* before WM_INITDIALOG has been handled the dialog's procedure is only pending; afterwards it is on record
 * (a message box opened from the Forum has none, and must not be taken for it) */
static int fr_is_forum(HWND h, int placed)
{
    HANDLE p = GetPropA(h, PROP_DLG);
    return (p || placed ? (DWORD)(ULONG_PTR)p : (DWORD)(ULONG_PTR)g_pending_dlg) == FORUM_DLGPROC;
}

/* the window the Forum sits over: the game's main window, not the pane the game names as the owner */
static HWND fr_main_wnd(HWND h)
{
    HWND m = *(HWND *)0x51B9B4;             /* G_MAIN_WND */
    return m && IsWindow(m) && !IsIconic(m) ? m : GetWindow(h, GW_OWNER);
}

/* the client size of a page: the hall takes the picture's shape at the Forum's width, as high as the screen allows */
static void fr_size(HWND h, double f, int page, int *w, int *hh)
{
    HWND own = fr_main_wnd(h);
    MONITORINFO mi;
    RECT r = { 0, 0, 0, 0 };
    int room;
    *w = L2R(PIC_W, f); *hh = L2R(PIC_H, f);
    if (page) return;
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoA(MonitorFromWindow(own ? own : h, MONITOR_DEFAULTTONEAREST), &mi)) return;
    AdjustWindowRectEx(&r, (DWORD)GetWindowLongA(h, GWL_STYLE), FALSE, (DWORD)GetWindowLongA(h, GWL_EXSTYLE));
    room = (mi.rcWork.bottom - mi.rcWork.top) - (r.bottom - r.top);
    *hh = MulDiv(*w, g_fr_ih, g_fr_iw);
    if (*hh > room) *hh = room;
    if (*hh < L2R(PIC_H, f)) *hh = L2R(PIC_H, f);
}

/* the picture at w x h, and the map's masks dropped */
static int fr_picture(int w, int h)
{
    int i;
    if (g_fr_bg && g_fr_w == w && g_fr_h == h) return 1;
    free(g_fr_bg); g_fr_w = w; g_fr_h = h;
    for (i = 0; i < FR_N; i++) { free(g_fr_mask[i]); g_fr_mask[i] = NULL; }
    g_fr_bg = load_picture(g_fr_pic, w, h, g_fr_ax, g_fr_ay);
    if (!g_fr_bg) { g_fr_state = -1; return 0; }
    imp_forum_layout(w, h, &g_fr);
    imp_forum_shell(g_fr_bg, w, h, &g_fr);
    for (i = 0; i < w * h; i++) g_fr_bg[i] |= 0xFF000000u;       /* opaque, for screen grabbers */
    return 1;
}

/* window point -> the page number of the figure there (the crop of load_picture) */
static int fr_figure(int x, int y)
{
    double iw = g_fr_iw, ih = g_fr_ih, cw, ch, u, v;
    int mx, my;
    if (!g_fr_map || g_fr_w < 1 || g_fr_h < 1 || x < 0 || y < 0 || x >= g_fr_w || y >= g_fr_h) return 0;
    if (iw / ih > (double)g_fr_w / g_fr_h) { ch = ih; cw = ih * g_fr_w / g_fr_h; } else { cw = iw; ch = iw * g_fr_h / g_fr_w; }
    u = ((iw - cw) * g_fr_ax / 100 + (x + 0.5) * cw / g_fr_w) / iw;
    v = ((ih - ch) * g_fr_ay / 100 + (y + 0.5) * ch / g_fr_h) / ih;
    mx = (int)(u * g_fr_mw); my = (int)(v * g_fr_mh);
    if (mx < 0 || my < 0 || mx >= g_fr_mw || my >= g_fr_mh) return 0;
    return g_fr_map[(size_t)my * g_fr_mw + mx];
}

/* three box blurs each way: soft edges about r wide */
static void blur8(BYTE *p, int w, int h, int r)
{
    BYTE *t = (BYTE *)malloc((size_t)(w > h ? w : h));
    int pass, i, x, y, n = 2 * r + 1;
    if (!t || r < 1) { free(t); return; }
    for (pass = 0; pass < 3; pass++) {
        for (y = 0; y < h; y++) {
            BYTE *o = p + (size_t)y * w;
            int s = 0;
            for (i = -r; i <= r; i++) s += o[i < 0 ? 0 : i >= w ? w - 1 : i];
            for (x = 0; x < w; x++) { t[x] = (BYTE)(s / n); s += o[x + r + 1 >= w ? w - 1 : x + r + 1] - o[x - r < 0 ? 0 : x - r]; }
            memcpy(o, t, w);
        }
        for (x = 0; x < w; x++) {
            BYTE *o = p + x;
            int s = 0;
#define AT(q) o[(size_t)((q) < 0 ? 0 : (q) >= h ? h - 1 : (q)) * w]
            for (i = -r; i <= r; i++) s += AT(i);
            for (y = 0; y < h; y++) { t[y] = (BYTE)(s / n); s += AT(y + r + 1) - AT(y - r); }
            for (y = 0; y < h; y++) o[(size_t)y * w] = t[y];
#undef AT
        }
    }
    free(t);
}

static const BYTE *fr_mask(int page)
{
    BYTE *m;
    int x, y, any = 0;
    if (page < 1 || page >= FR_N || !g_fr_map) return NULL;
    if (g_fr_mask[page]) return g_fr_mask[page];
    if ((m = (BYTE *)malloc((size_t)g_fr_w * g_fr_h)) == NULL) return NULL;
    for (y = 0; y < g_fr_h; y++)
        for (x = 0; x < g_fr_w; x++) any |= m[(size_t)y * g_fr_w + x] = fr_figure(x, y) == page ? 255 : 0;
    if (!any) { free(m); return NULL; }
    blur8(m, g_fr_w, g_fr_h, g_fr_w / 260 + 1);
    return g_fr_mask[page] = m;
}

static void fr_labels(void)
{
    static const char *const en[FR_N] = { "", "TREASURER", "PERSONAL", "SCRIBE", "ROME", "HELP", "CENTURION", "MERCHANT", "PLEBS", "EXIT", "ORACLE", "EMPIRE MAP" };
    char b[256];
    int i, k;
    for (i = 0; i < g_fr.n; i++) {
        b[0] = 0;
        ((char *(__cdecl *)(int, int, char *))GAME_STRING)(0x1D, g_fr.b[i].page, b);   /* the game's own word, in its language */
        b[40] = 0;
        for (k = 0; b[k]; k++) if ((unsigned char)b[k] < 32) b[k] = ' ';
        if (strlen(b) < 2) strcpy(b, en[g_fr.b[i].page]);
        MultiByteToWideChar(1252, 0, b, -1, g_fr.b[i].label, 41);
    }
}

static int fr_hit(int x, int y)      /* a button, or the figure there */
{
    int i;
    POINT p;
    p.x = x; p.y = y;
    for (i = 0; i < g_fr.n; i++) if (PtInRect(&g_fr.b[i].r, p)) return g_fr.b[i].page;
    if (PtInRect(&g_fr.band, p)) return 0;       /* between the buttons: not the robe behind them */
    return fr_figure(x, y);
}

static int fr_open(void) { int v = *(volatile BYTE *)G_FORUM_OPEN; return v > 0 && v < FR_N ? v : 0; }

/* the hall into the window's store */
static int fr_draw(Scaled *sd)
{
    const BYTE *m[FR_N];
    int i, nm = 0, open = fr_open(), hot = open ? open : g_fr_hot;
    float h[FR_N], top = 0;
    size_t k, n;
    if (!sd->store || !fr_picture(sd->sw, sd->sh)) return 0;
    if (!g_fr.b[0].label[0]) fr_labels();
    n = (size_t)sd->sw * sd->sh;
    for (i = 1; i < FR_N; i++)
        if (g_fr_heat[i] > 0.004f && (m[nm] = fr_mask(i)) != NULL) { h[nm] = g_fr_heat[i]; if (h[nm] > top) top = h[nm]; nm++; }
    if (!nm) memcpy(sd->store, g_fr_bg, n * 4);
    else {   /* the figure a little brighter, the rest of the hall a little darker */
        int base = 256 - (int)(top * 74), w0 = (int)(h[0] * 98), w1 = nm > 1 ? (int)(h[1] * 98) : 0, w2 = nm > 2 ? (int)(h[2] * 98) : 0;
        const BYTE *m0 = m[0], *m1 = nm > 1 ? m[1] : m[0], *m2 = nm > 2 ? m[2] : m[0];
        for (k = 0; k < n; k++) {
            DWORD c = g_fr_bg[k];
            int s = base + ((m0[k] * w0 + m1[k] * w1 + m2[k] * w2) >> 8), r, g, b;
            if (s > 296) s = 296;
            r = ((c >> 16) & 255) * s >> 8; g = ((c >> 8) & 255) * s >> 8; b = (c & 255) * s >> 8;
            sd->store[k] = 0xFF000000u | ((DWORD)(r > 255 ? 255 : r) << 16) | ((DWORD)(g > 255 ? 255 : g) << 8) | (DWORD)(b > 255 ? 255 : b);
        }
    }
    for (i = 0; i < g_fr.n; i++) {
        int pg = g_fr.b[i].page;
        g_fr.b[i].heat = g_fr_heat[pg];
        g_fr.b[i].down = pg == open || (pg == g_fr_down && pg == hot);
    }
    imp_forum_paint(sd->store, sd->sw, sd->sh, &g_fr);
    sd->have = 1;
    return 1;
}

static void store_show(HDC dc, const Scaled *sd)
{
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = sd->sw; bi.bmiHeader.biHeight = -sd->sh;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    SetDIBitsToDevice(dc, 0, 0, sd->sw, sd->sh, 0, 0, 0, sd->sh, sd->store, &bi, DIB_RGB_COLORS);
}

static int fr_show(HWND h, Scaled *sd)
{
    HDC dc;
    if (!fr_draw(sd)) return 0;
    dc = GetDC(h);
    store_show(dc, sd);
    ReleaseDC(h, dc);
    return 1;
}

static int fr_hall(const Scaled *sd) { return sd && sd->forum && sd->page == 0; }

/* the game went to another page: the window takes that page's size, about the same middle */
static void fr_sync(HWND h, Scaled *sd)
{
    int page = *(volatile int *)G_FORUM_PAGE, w, hh, ow, oh, x, y;
    RECT wr, r = { 0, 0, 0, 0 };
    MONITORINFO mi;
    DWORD *st;
    if (page == sd->page) return;
    sd->page = page;
    fr_size(h, sd->f, page, &w, &hh);
    KillTimer(h, FR_TIMER);
    g_fr_hot = g_fr_down = g_fr_track = 0; ZeroMemory(g_fr_heat, sizeof g_fr_heat);
    if (w == sd->sw && hh == sd->sh) return;
    if ((st = (DWORD *)calloc((size_t)w * hh, 4)) == NULL) return;
    free(sd->store); sd->store = st; sd->sw = w; sd->sh = hh; sd->have = 0;
    r.right = w; r.bottom = hh;
    AdjustWindowRectEx(&r, (DWORD)GetWindowLongA(h, GWL_STYLE), FALSE, (DWORD)GetWindowLongA(h, GWL_EXSTYLE));
    ow = r.right - r.left; oh = r.bottom - r.top;
    real_GetWindowRect(h, &wr);
    x = (wr.left + wr.right) / 2 - ow / 2; y = (wr.top + wr.bottom) / 2 - oh / 2;
    mi.cbSize = sizeof mi;
    if (GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi)) {
        if (y + oh > mi.rcWork.bottom) y = mi.rcWork.bottom - oh;
        if (y < mi.rcWork.top) y = mi.rcWork.top;
    }
    real_SetWindowPos(h, NULL, x, y, ow, oh, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
}

static void fr_hover(HWND h, int page)
{
    if (page == g_fr_hot) return;
    g_fr_hot = page;
    SetTimer(h, FR_TIMER, 15, NULL);
}

static void fr_step(HWND h, Scaled *sd)     /* one frame of the fade */
{
    int i, busy = 0, hot = fr_open();
    if (!hot) hot = g_fr_hot;
    for (i = 1; i < FR_N; i++) {
        float t = i == hot ? 1.0f : 0.0f, d = t - g_fr_heat[i];
        if (d == 0) continue;
        if (d < 0.02f && d > -0.02f) g_fr_heat[i] = t; else { g_fr_heat[i] += d * 0.28f; busy = 1; }
    }
    if (!busy) KillTimer(h, FR_TIMER);
#ifdef C2HD_TEST
    {
        static double sum; static int n;
        LARGE_INTEGER a, b, q;
        QueryPerformanceCounter(&a); fr_show(h, sd); QueryPerformanceCounter(&b); QueryPerformanceFrequency(&q);
        sum += (double)(b.QuadPart - a.QuadPart) * 1000 / q.QuadPart; n++;
        if (!busy) { log_line("forum: %d frames, %.1f ms each (%dx%d)", n, sum / n, sd->sw, sd->sh); sum = 0; n = 0; }
        return;
    }
#endif
    fr_show(h, sd);
}

/* the middle of the game's own stone for a page, in real client units */
static LPARAM fr_stone(int page, double f)
{
    static const signed char at[12] = { 10, 6, 11, 1, 3, 2, 8, 9, 7, 4, 5, 9 };   /* the game's 4 x 3 stones */
    int i;
    for (i = 0; i < 12 && at[i] != page; i++) ;
    if (i == 12) return -1;
    return MAKELPARAM(L2R(i % 4 * 155 + 77, f), L2R(284 + i / 4 * 32 + 16, f));
}

/* the hall's mouse and timer; 1 = handled */
static int fr_message(HWND h, Scaled *sd, UINT m, WPARAM wp, LPARAM *lp)
{
    int page;
    switch (m) {
    case WM_TIMER:
        if (wp != FR_TIMER) return 0;
        if (fr_hall(sd)) fr_step(h, sd); else KillTimer(h, FR_TIMER);
        return 1;
    case WM_MOUSEMOVE:
#ifndef C2HD_TEST                                          /* posted moves: the real pointer is elsewhere */
        if (!g_fr_track) {
            TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
            g_fr_track = TrackMouseEvent(&t);
        }
#endif
        fr_hover(h, fr_hit((short)LOWORD(*lp), (short)HIWORD(*lp)));
        return *(volatile BYTE *)G_FORUM_FIRST != 1;       /* the game waits for a move to open the Plebs report */
    case WM_MOUSELEAVE:
        g_fr_track = 0; g_fr_down = 0;
        fr_hover(h, 0);
        return 1;
    case WM_ENABLE:                                         /* a report opens over the Forum, or closes */
        g_fr_hot = g_fr_down = 0; g_fr_track = 0;
        SetTimer(h, FR_TIMER, 15, NULL);
        return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        g_fr_down = g_fr_hot = fr_hit((short)LOWORD(*lp), (short)HIWORD(*lp));
        if (g_fr_down) g_fr_heat[g_fr_down] = 1;
        SetTimer(h, FR_TIMER, 15, NULL);
        fr_show(h, sd);
        return 1;
    case WM_LBUTTONUP:
        page = fr_hit((short)LOWORD(*lp), (short)HIWORD(*lp));
        if (!page || page != g_fr_down) { g_fr_down = 0; fr_show(h, sd); return 1; }
        g_fr_down = 0;
        *lp = fr_stone(page, sd->f);                        /* the game does the rest */
        return 0;
    }
    return 0;
}
