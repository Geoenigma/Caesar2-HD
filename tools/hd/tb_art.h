/* The Toolbox's fallback pictures, left empty in this repository: they are the original game's icons.
 * The Toolbox uses the HD pictures in art\ui and art\toolbox instead.  make_tb_art.py can rebuild the
 * full file from your own copy of the game (sprites exported by tools\export_manual_assets.py). */
#define TB_ART_N 25
static const unsigned char tb_none[1] = { 0 };
static const unsigned char *const tb_png[TB_ART_N] = {
    tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none,
    tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none, tb_none };
static const unsigned tb_png_len[TB_ART_N] = { 0 };
