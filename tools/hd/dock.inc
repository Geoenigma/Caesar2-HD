/* dock.inc - part of c2hd.c: the Toolbox docked at the left or the right, the bar along the top.
 *
 * The main window's client area is made smaller (WM_NCCALCSIZE): a strip at its top holds the bar (people,
 * treasury, date, the game's message), a strip at its left or right the Toolbox, without its Windows frame.  The
 * game lays its windows out in what is left, as on a smaller monitor; the city and the province then fill
 * it.  The grey status bar is hidden, its words are read for the bar.  Hiding the Toolbox is the game's own
 * Window > Hide Toolbox (menu 152), so its menu and its saved setting stay right.  Battles keep the game's
 * own layout: everything is put back while one is on.  The side is [Style] ToolboxSide; Shift + the Toolbox
 * key or a right-click on the bar's Toolbox button moves it across, and the choice is written back to the ini.
 * Nothing here changes a value of the game. */
#define G_MAIN_WND    0x51B9B4
#define G_WNDS        0x51B4F0   /* HWND: city, province, Toolbox, status */
#define G_SHOWN       0x4D3D74   /* BYTE for each: shown */
#define G_STATUSBAR   0x4D3D6C   /* the Windows status bar in the status window */
#define CMD_TOOLBOX   152
#define DOCK_W        162        /* logical: the Toolbox's own width */
#define HUD_H         34
#define G_WND(i)      (*(HWND *)(G_WNDS + 4 * (i)))
#define PANE_FRAME    (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX)

static int g_dock = 1;                  /* [Style] Layout: 1 docked, 0 classic */
static int g_dock_key = VK_TAB;
static int g_dock_hidden, g_dock_seen, g_dock_busy;
static int g_dock_r;                    /* kept free at the right (the Toolbox there, or room the province cannot use) */
static int g_dock_side;                 /* [Style] ToolboxSide: 0 left, 1 right */
static int g_dock_gap;                  /* the province leaves room beside it: gold along the map */
static int g_dock_drawn = -1;           /* the side the panels were last drawn for */
static void dock_swap(void);
static int g_hud_pop0 = -1;             /* people when the month began, -1 unknown */
static HWND g_hud_wnd;
static ImpHud g_hud;
static LONG g_dock_st[4], g_dock_ex[4]; static int g_dock_bare[4];   /* the frames taken off */

static int trend_net(int key, int *net);       /* that month's profit or loss, from the Treasurer's record */

static void dock_ready(void) { if (!g_imp_ready) g_imp_ready = imp_init(g_dir, g_ini) ? 1 : -1; }

static int dock_want(void)
{
    HWND main = *(HWND *)G_MAIN_WND;
    if (!g_dock || !main || *(volatile BYTE *)G_MAP_MODE == 2) return 0;
    if (!g_dock_seen) {
        if (!((G_WND(0) && IsWindowVisible(G_WND(0))) || (G_WND(1) && IsWindowVisible(G_WND(1))))) return 0;
        dock_ready();
        if (g_imp_ready < 0) { g_dock = 0; return 0; }
        g_dock_seen = 1;
    }
    return 1;
}

static void dock_nccalc(RECT *r)
{
    if (r->right - r->left > (g_dock_l + g_dock_r) * 2) { r->left += g_dock_l; r->right -= g_dock_r; }
    if (r->bottom - r->top > g_dock_t * 2) r->top += g_dock_t;
}

/* the strips on the screen: 1 and the client area in screen coordinates */
static int dock_client(RECT *c)
{
    HWND main = *(HWND *)G_MAIN_WND;
    POINT p = { 0, 0 };
    if (!g_dock_t || !main || IsIconic(main) || !real_GetClientRect(main, c) || !real_ClientToScreen(main, &p)) return 0;
    OffsetRect(c, p.x, p.y);
    return 1;
}

/* behind the bar and the Toolbox, for the moments they are not there */
static void dock_ncpaint(HWND main)
{
    RECT c, w, r;
    HDC dc;
    HBRUSH b;
    if (!dock_client(&c) || !real_GetWindowRect(main, &w) || (dc = GetWindowDC(main)) == NULL) return;
    b = CreateSolidBrush(RGB(0x46, 0x10, 0x0E));
    OffsetRect(&c, -w.left, -w.top);
    SetRect(&r, c.left - g_dock_l, c.top - g_dock_t, c.right + g_dock_r, c.top); real_FillRect(dc, &r, b);
    SetRect(&r, c.left - g_dock_l, c.top, c.left, c.bottom); real_FillRect(dc, &r, b);
    SetRect(&r, c.right, c.top, c.right + g_dock_r, c.bottom); real_FillRect(dc, &r, b);
    DeleteObject(b);
    if (g_dock_gap) {   /* gold along the map */
        int e = L2R(1, g_s);
        b = CreateSolidBrush(RGB(0xC9, 0xA0, 0x4A));
        SetRect(&r, c.left - 2 * e, c.top, c.left - e, c.bottom); real_FillRect(dc, &r, b);
        SetRect(&r, c.right + e, c.top, c.right + 2 * e, c.bottom); real_FillRect(dc, &r, b);
        DeleteObject(b);
    }
    ReleaseDC(main, dc);
}

static void dock_cap(int *w, int *h)      /* the most the exe's own view can draw */
{
    *w = L2R(*(const int *)(0x469331 + 6) * 60, g_s); *h = L2R(*(const int *)(0x469372 + 6) * 15, g_s);
}

/* the place of one of the game's windows while docked, in what SetWindowPos wants */
static int dock_rect(HWND h, RECT *r)
{
    RECT c;
    int i;
    if (!g_dock_t || !h || *(volatile BYTE *)G_MAP_MODE == 2 || !dock_client(&c)) return 0;
    for (i = 0; i < 4 && G_WND(i) != h; i++) { }
    if (i == 4) return 0;
    if (i == 2) {
        if (g_dock_side) SetRect(r, c.right, c.top, c.right + L2R(DOCK_W, g_s), c.bottom);
        else SetRect(r, c.left - L2R(DOCK_W, g_s), c.top, c.left, c.bottom);
        return 1;
    }
    if (i == 3) { SetRect(r, c.left, c.bottom, c.right, c.bottom + L2R(20, g_s)); return 1; }
    SetRect(r, 0, 0, c.right - c.left, c.bottom - c.top);
    if (i == 1 || !zm_on()) {   /* not more than the exe's view can draw */
        int w, hh;
        dock_cap(&w, &hh);
        if (r->right > w) r->right = w;
        if (r->bottom > hh) r->bottom = hh;
    }
    return 1;
}

static void dock_frame(int i, int bare)     /* a window's Windows frame off / on again */
{
    HWND h = G_WND(i);
    if (!h || g_dock_bare[i] == bare) return;
    if (bare) {
        g_dock_st[i] = GetWindowLongA(h, GWL_STYLE); g_dock_ex[i] = GetWindowLongA(h, GWL_EXSTYLE);
        SetWindowLongA(h, GWL_STYLE, g_dock_st[i] & ~PANE_FRAME);
        SetWindowLongA(h, GWL_EXSTYLE, g_dock_ex[i] & ~(WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_DLGMODALFRAME));
    } else {
        SetWindowLongA(h, GWL_STYLE, (GetWindowLongA(h, GWL_STYLE) & ~PANE_FRAME) | (g_dock_st[i] & PANE_FRAME));
        SetWindowLongA(h, GWL_EXSTYLE, g_dock_ex[i]);
    }
    g_dock_bare[i] = bare;
    real_SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

static void dock_put(int i)
{
    HWND h = G_WND(i);
    RECT r, w;
    if (!h || IsIconic(h) || !dock_rect(h, &r) || !real_GetWindowRect(h, &w)) return;
    if (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) { POINT p; p.x = w.left; p.y = w.top; real_ScreenToClient(GetParent(h), &p); OffsetRect(&w, p.x - w.left, p.y - w.top); }
    if (EqualRect(&r, &w)) return;
    real_SetWindowPos(h, NULL, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

/* ---- the bar ---- */
static int hud_gather(ImpHud *d)
{
    HWND sb = *(HWND *)G_STATUSBAR;
    char a[320];
    int key = GI(G_YEAR) * 12 + GI(G_MONTH);
    d->people = GI(G_POPULATION); d->treasury = GI(G_DENARII);
    d->year = GI(G_YEAR); d->month = GI(G_MONTH);
    d->people_known = g_hud_pop0 >= 0; d->people_d = d->people_known ? d->people - g_hud_pop0 : 0;
    d->net = 0; d->net_known = trend_net(key - 1, &d->net);
    d->paused = *(volatile BYTE *)0x4E1918 != 0;
    d->open = G_WND(2) && !g_dock_hidden;
    a[0] = 0;
    if (sb && IsWindow(sb) && LOWORD(SendMessageA(sb, WM_USER + 12 /* SB_GETTEXTLENGTHA */, 0, 0)) < sizeof a) SendMessageA(sb, WM_USER + 2 /* SB_GETTEXTA */, 0, (LPARAM)a);
    {
        char *p = a, *e;
        while (*p == ' ' || *p == '\t') p++;
        for (e = p + strlen(p); e > p && (e[-1] == ' ' || e[-1] == '\t'); ) *--e = 0;
        d->idle = !*p || !_strnicmp(p, "Ready", 5);      /* also "Ready  -  Cost: 5 Dn", left from the last button */
        if (d->idle) {      /* nothing to say: where we are, as the map's window is called */
            HWND w = G_WND(*(volatile BYTE *)G_MAP_MODE == 1);
            p = a; a[0] = 0;
            if (w) GetWindowTextA(w, a, sizeof a);
        }
        MultiByteToWideChar(CP_ACP, 0, p, -1, d->msg, 160); d->msg[159] = 0;
    }
    return 1;
}

static void hud_redraw(void) { if (g_hud_wnd) real_InvalidateRect(g_hud_wnd, NULL, FALSE); }

static LRESULT CALLBACK hud_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    RECT rc;
    int hit;
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &rc);
        hud_gather(&g_hud);
        imp_hud_paint(dc, rc.right, rc.bottom, &g_hud);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_LBUTTONUP: case WM_RBUTTONUP:
        GetClientRect(h, &rc);
        hit = imp_hud_hit(rc.right, rc.bottom, (short)LOWORD(lp), (short)HIWORD(lp));
        if (m == WM_RBUTTONUP) { if (hit == HUD_TOOLBOX && !g_hud.pressed) dock_swap(); }    /* the Toolbox to the other side */
        else if (m == WM_MOUSEMOVE) {
#ifndef C2HD_TEST
            TRACKMOUSEEVENT te;
            te.cbSize = sizeof te; te.dwFlags = TME_LEAVE; te.hwndTrack = h; te.dwHoverTime = 0;
            TrackMouseEvent(&te);
#endif
            if (hit != g_hud.hot) { g_hud.hot = hit; hud_redraw(); }
        } else if (m == WM_LBUTTONUP) {
            int was = g_hud.pressed;
            g_hud.pressed = HUD_NONE;
            if (GetCapture() == h) ReleaseCapture();
            hud_redraw();
            if (was == HUD_TOOLBOX && hit == was) dock_toggle();
        } else if (hit) { g_hud.pressed = g_hud.hot = hit; SetCapture(h); hud_redraw(); }
        return 0;
    case WM_MOUSELEAVE:
        if (g_hud.hot) { g_hud.hot = HUD_NONE; hud_redraw(); }
        return 0;
    case WM_CAPTURECHANGED:
        if (g_hud.pressed) { g_hud.pressed = HUD_NONE; hud_redraw(); }
        return 0;
    case WM_NCDESTROY:
        if (g_hud_wnd == h) g_hud_wnd = NULL;
        break;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void hud_show(const RECT *c)
{
    static int registered;
    HWND main = *(HWND *)G_MAIN_WND;
    RECT w;
    int x = c->left - g_dock_l, y = c->top - g_dock_t, W = c->right + g_dock_r - x, H = g_dock_t;
    if (!registered) {
        WNDCLASSW wc;
        ZeroMemory(&wc, sizeof wc);
        wc.lpfnWndProc = hud_proc; wc.hInstance = g_inst; wc.lpszClassName = L"C2HD_TopBar";
        wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
        registered = RegisterClassW(&wc) != 0;
        if (!registered) return;
    }
    if (!g_hud_wnd) g_hud_wnd = real_CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "C2HD_TopBar", "", WS_POPUP, x, y, W, H, main, NULL, g_inst, NULL);
    if (!g_hud_wnd || !real_GetWindowRect(g_hud_wnd, &w)) return;
    if (w.left != x || w.top != y || w.right - w.left != W || w.bottom - w.top != H)
        real_SetWindowPos(g_hud_wnd, NULL, x, y, W, H, SWP_NOZORDER | SWP_NOACTIVATE);
    if (!IsWindowVisible(g_hud_wnd) && IsWindowVisible(main)) ShowWindow(g_hud_wnd, SW_SHOWNOACTIVATE);
}

/* the maps have no scroll bars while docked: the screen's edges, the arrow keys and the minimap move them */
static int g_dock_bars_off;
static void dock_bars(int show)
{
    int i;
    g_dock_bars_off = !show;
    for (i = 0; i < 2; i++) {
        HWND h = G_WND(i);
        if (h && (show || (GetWindowLongA(h, GWL_STYLE) & (WS_HSCROLL | WS_VSCROLL)))) ShowScrollBar(h, SB_BOTH, show);
    }
}

static BOOL WINAPI hook_SetScrollRange(HWND h, int bar, int lo, int hi, BOOL redraw)
{
    int ours = g_dock_t && g_dock_bars_off && h && (h == G_WND(0) || h == G_WND(1));
    BOOL r = real_SetScrollRange(h, bar, lo, hi, ours ? FALSE : redraw);
    if (ours) ShowScrollBar(h, bar, FALSE);
    return r;
}

/* everything to its place */
static void dock_place(void)
{
    RECT c;
    int i;
    if (!dock_client(&c)) return;
    hud_show(&c);
    dock_bars(0);
    i = *(volatile BYTE *)G_MAP_MODE == 1;         /* both maps lie in the same place: the one in use in front */
    if (G_WND(i) && G_WND(!i) && IsWindowVisible(G_WND(i)) && IsWindowVisible(G_WND(!i))) {
        HWND q = G_WND(i);
        while ((q = GetWindow(q, GW_HWNDPREV)) != NULL && q != G_WND(!i)) { }
        if (q) real_SetWindowPos(G_WND(i), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    for (i = 0; i < 3; i++) { if (i != 0) dock_frame(i, 1); dock_put(i); }
    if (G_WND(3) && IsWindowVisible(G_WND(3))) ShowWindow(G_WND(3), SW_HIDE);
}

static void dock_sync(void)
{
    HWND main = *(HWND *)G_MAIN_WND;
    int want, l = 0, t, r = 0, tb, gap = 0;
    if (g_dock_busy || !main || IsIconic(main)) return;
    g_dock_busy = 1;
    want = dock_want();
    t = want ? L2R(HUD_H, g_s) : 0; tb = want && !g_dock_hidden ? L2R(DOCK_W, g_s) : 0;
    if (g_dock_side) r = tb; else l = tb;
    if (t && *(volatile BYTE *)G_MAP_MODE == 1) {
        RECT c;
        int w, hh;
        real_GetClientRect(main, &c);
        dock_cap(&w, &hh);
        w = c.right + g_dock_l + g_dock_r - tb - w;       /* left over beside the province */
        if (w > 2) {   /* on the side away from the Toolbox, or half on each side */
            gap = 1;
            if (!tb) { l = w / 2; r = w - l; } else if (g_dock_side) l = w; else r = w;
        }
    }
    if (t != g_dock_t || l != g_dock_l || r != g_dock_r || (t && g_dock_drawn != g_dock_side)) {
        int was = g_dock_t;
        g_dock_t = t; g_dock_l = l; g_dock_r = r; g_dock_gap = gap;
        g_dock_drawn = t ? g_dock_side : -1;
        if (!t && was) {            /* a battle: the game's own windows again */
            if (g_hud_wnd) ShowWindow(g_hud_wnd, SW_HIDE);
            dock_bars(1);
            dock_frame(1, 0); dock_frame(2, 0);
            if (G_WND(3) && *(volatile BYTE *)(G_SHOWN + 3)) ShowWindow(G_WND(3), SW_SHOWNOACTIVATE);
        }
        imp_tb_dock(t ? 1 + g_dock_side : 0); g_tb_mw = 0;
        real_SetWindowPos(main, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        if (G_WND(2)) real_InvalidateRect(G_WND(2), NULL, FALSE);
        hud_redraw();
        log_line("dock: left %d, top %d, right %d", l, t, r);
    }
    if (t) dock_place();
    g_dock_busy = 0;
}

/* the Toolbox to the other side of the screen; the choice is kept in the ini */
static void dock_swap(void)
{
    if (!g_dock_t) return;
    g_dock_side = !g_dock_side;
    WritePrivateProfileStringA("Style", "ToolboxSide", g_dock_side ? "right" : "left", g_ini);
    dock_sync();
}

/* the player hid or showed the Toolbox (the game's own command has run) */
static void dock_user(void)
{
    g_dock_hidden = !*(volatile BYTE *)(G_SHOWN + 2);
    dock_sync();
    hud_redraw();
}

static void dock_toggle(void)
{
    HWND main = *(HWND *)G_MAIN_WND;
    if (main && g_dock_t && IsWindowEnabled(main)) SendMessageA(main, WM_COMMAND, CMD_TOOLBOX, 0);
}

static void dock_tick(void)
{
    static DWORD last, gone;
    static ImpHud seen;
    DWORD now = GetTickCount();
    ImpHud d;
    int shown;
    if (!g_dock || now - last < 120) return;
    last = now;
    if (!dock_want() && !g_dock_t) return;
    /* the game hides the Toolbox by itself for a while (Forum, reports): its strip stays.  When it
     * stays away with the maps in front, it was hidden some other way. */
    shown = *(volatile BYTE *)(G_SHOWN + 2) != 0;
    if (shown) { gone = 0; g_dock_hidden = 0; }
    else if (!g_dock_hidden) {
        if (!gone) gone = now ? now : 1;
        else if (now - gone > 3000 && IsWindowEnabled(*(HWND *)G_MAIN_WND)) g_dock_hidden = 1;
    }
    dock_sync();
    if (!g_dock_t || !g_hud_wnd) return;
    d = g_hud;
    hud_gather(&d);
    if (memcmp(&d, &seen, sizeof d)) { seen = d; hud_redraw(); }
}
