/* Imperial UI kit (imperial.cpp, GDI+): the drawn look of design/imperial_ui.md.  Plain C interface. */
#ifndef IMPERIAL_H
#define IMPERIAL_H
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { int key, treasury, income, spend, known; } ImpMonth;
typedef struct { int year, amount; } ImpTribute;        /* the tribute one year cost (year < 0: BC) */

/* hit-test results for the Treasurer view */
enum {
    IMP_NONE = 0, IMP_CLOSE, IMP_EXIT, IMP_POP_MINUS, IMP_POP_PLUS, IMP_IND_MINUS, IMP_IND_PLUS,
    IMP_POP_SLIDER, IMP_IND_SLIDER, IMP_CHART, IMP_DRAG
};

typedef struct {
    int treasury, citizens, employed_pct;
    int pop_tax, ind_tax, tax_max;           /* rates in percent, 0..tax_max */
    wchar_t pop_label[40], ind_label[40];    /* the game's own words */
    wchar_t pop_bill[48], ind_bill[48];      /* "av. bill 0.34 Dn" */
    int year, month;                         /* game date: year < 0 is BC */
    int acc_total, est_total;
    int acc_amt[5], est_amt[5];              /* signed */
    wchar_t row_label[5][40];
    const ImpMonth *mon; int nmon;           /* whole record; the last 24 are shown */
    const ImpTribute *trib; int ntrib;       /* oldest first; this year's estimate is est_amt[4] */
    int hover_month;                         /* index into the shown months, or -1 */
    int hot, pressed;                        /* IMP_* under the pointer / held down */
} ImpTreasury;

int  imp_init(const char *game_dir, const char *ini);   /* 0 if GDI+ is not available */
void imp_tr_paint(HDC dc, int w, int h, const ImpTreasury *d);
/* what is at client point x, y; *val gets the slider rate (0..tax_max) or the month index */
int  imp_tr_hit(int w, int h, int x, int y, const ImpTreasury *d, int *val);
/* the rate a tax slider (0 population, 1 industry) would take with the pointer at client x */
int  imp_tr_slider(int w, int h, int x, int which, int tax_max);
void imp_flush(void);                                     /* drop cached layers (size change) */

/* ---- the skin for the game's other dialogs (u = pixels per unit, the enlargement) ---- */
enum { IMPB_CARD = 1, IMPB_INSET, IMPB_LABEL, IMPB_FIELD };            /* boxes drawn on the parchment */
typedef struct { RECT r; int kind; } ImpBox;
enum { IMPS_PRESSED = 1, IMPS_HOT = 2, IMPS_DISABLED = 4, IMPS_DEFAULT = 8, IMPS_WREATH = 16 };   /* button states; WREATH: laurels round the pill */
/* a ruled table drawn on the parchment (the Merchant): header band, column and row lines, picture tiles, small icons */
enum { IMPI_CRATE = 1, IMPI_HOUSE };
typedef struct {
    RECT r;                          /* the whole table, header included */
    int ncol, col[9];                /* column edges: col[0] = r.left .. col[ncol] = r.right */
    const wchar_t *head[8];
    int head_h;                      /* the header band */
    int nrow, row[17];               /* row edges below the header: row[0] .. row[nrow] */
    int ntile; RECT tile[32];        /* framed picture tiles (the game draws its icon inside) */
    int nicon; RECT icon[32]; int icon_kind[32];
} ImpTable;
void imp_dlg_table(HDC dc, float u, const ImpTable *t);
/* an HD picture Game\art\ui\<name>.png fitted into x, y, w, h (dc == NULL: only whether it exists); 0 if there is none */
int  imp_art_icon(HDC dc, int x, int y, int w, int h, const char *name);
void imp_dlg_metrics(float u, int *top, int *side, int *bottom);   /* the drawn frame's thickness */
/* the whole window, W x H; close: -1 no seal, 0, 1 hot, 2 pressed */
void imp_dlg_frame(HDC dc, int W, int H, int top, int side, int bottom, float u, const wchar_t *title, int close);
int  imp_dlg_close_hit(int W, int top, float u, int x, int y);       /* window coordinates */
void imp_dlg_back(HDC dc, int w, int h, float u, const ImpBox *b, int n);   /* the client */
void imp_dlg_button(HDC dc, int w, int h, float u, const wchar_t *text, int state);   /* over its background */
void imp_dlg_spin(HDC dc, int w, int h, float u, int horz, int pressed /* 1 up/right, 2 down/left */, int disabled);

/* ---- the city Toolbox: the game's buttons on an imperial panel (real pixels) ---- */
enum {
    TBE_NONE = -1,
    TBE_TOP = 0,          /* 6: rotate x2, set a flag, city / province / danger flags */
    TBE_PIC = 6,          /* 3: go to city, forum, province */
    TBE_ICON = 9,         /* 15: the build icons, the game's rows of 5 */
    TBE_HEADER = 24,      /* the report selector and its legend button */
    TBE_MAP = 25,         /* the minimap */
    TBE_SEAL = 26,        /* the close seal (docked: the hide button) */
    TBE_N = 27
};
typedef struct { RECT r[TBE_N]; RECT relief; int show_relief; float u; } ImpTbLayout;
typedef struct {
    const DWORD *art;     /* the game's Toolbox picture as drawn now, 0x00RRGGBB, art_w x art_h */
    int art_w, art_h;
    unsigned sel;         /* bit i: element i (0..23) shown pressed by the game */
    int hot, pressed;     /* TBE_* under the pointer / held down */
    int treasury, grey;   /* grey: the game has greyed its windows (a report is open) */
    int report;         /* the map report shown: 0 Geography .. 9 Markets, -1 unknown */
    wchar_t place[64];                       /* over the province's map */
} ImpToolbox;
void imp_tb_view(int province);     /* the province's buttons: no housing, no report selector */
void imp_tb_dock(int docked);      /* docked under the top bar (1 at the left edge, 2 at the right): no close seal, no treasury line */
void imp_tb_layout(int W, int H, ImpTbLayout *L);
/* part: 0 everything, 1 the minimap only */
void imp_tb_paint(HDC dc, int W, int H, const ImpToolbox *t, int part);

/* ---- the bar along the top: people, treasury, date, the game's message ---- */
enum { HUD_NONE = 0, HUD_TOOLBOX };
typedef struct {
    int people, people_d, people_known;      /* _d: since the month began */
    int treasury, net, net_known;            /* net: last month's profit or loss */
    int year, month;                         /* year < 0: BC; month 0..11 */
    int paused, open;                        /* open: the Toolbox is shown */
    int hot, pressed;                        /* HUD_* */
    int idle;                                /* msg is only the name of the place */
    wchar_t msg[160];                        /* what the game's status bar says */
} ImpHud;
void imp_hud_paint(HDC dc, int W, int H, const ImpHud *d);
int  imp_hud_hit(int W, int H, int x, int y);

/* ---- the Forum's hall: glass buttons over a full-colour picture ---- */
typedef struct {
    int page;                                /* the game's number for it */
    RECT r;
    wchar_t label[42];
    float heat;                              /* 0..1: under the pointer */
    int down;
} ImpForumBtn;
typedef struct { int n; ImpForumBtn b[12]; RECT band; float u; } ImpForum;
void imp_forum_layout(int W, int H, ImpForum *f);                  /* places and pages; keeps the labels */
void imp_forum_shell(DWORD *px, int W, int H, const ImpForum *f);  /* once per picture: shade behind the buttons, glass */
void imp_forum_paint(DWORD *px, int W, int H, const ImpForum *f);  /* the buttons */

#ifdef __cplusplus
}
#endif
#endif
