#include "game.h"
#include "textpack.h"

#define TXT_X 1
#define BTL_TXT_X 2
static u8 txt_x0 = TXT_X;
#define TXT_SPR_X 16
#define T_TEXT (T_UI + UI_WIN_NTILES)
#define LINE_H 16
#define TEXT_X0 2
#define TEXT_Y0 1

#define CV_ROWS 4
u8 txtbuf[CV_ROWS * TXT_W * 32] __attribute__((aligned(4))) LOW_RAM;
_Static_assert(sizeof(txtbuf) == TXTBUF_SIZE, "TXTBUF_SIZE");
static u8 cv_r0;
static u8 cv_dirty;
static bool cv_live;
static u16 cv_qt;
static bool cv_queued(void) { return cv_qt && (cv_qt = DMA_getQueueSize() >= cv_qt ? cv_qt : 0); }
static u16 pen_x, pen_y;
DlgState dlg_state;
bool dlg_text_only;
static u8 txt_spr_w[14];
static bool dlg_line_start, dlg_wrapped;
static u8 dlg_prev;
static u16 dlg_timer;
static u16 key_timer;
static u8 key_auto;
static u8 win_step;
static u8 tab_n;
static u8 erase_n;
static bool erase_close;
#define MAX_CHOICE 8
static u16 choice_x[MAX_CHOICE], choice_y[MAX_CHOICE];
static u8 nchoice;
static bool choice_on;
u8 choice_sel;
u16 win_y0;
u16 dlg_vram_rows;
static u16 title_timer;
extern u16 found_item, found_gil;
typedef struct { TextPack pack; u8 buf[16]; u8 n, c; bool ready; } TextRd;
static TextRd rd;

#include "status_icons_font.h"
#define SICON0 0xcb
#define I_(k) (0xc0 + (k))
#define SP 0x7f
static const u8 pad_tok[][2][8] = {
    { { I_(2) }, { I_(2) } },
    { { I_(1) }, { I_(1) } },
    { { I_(0) }, { I_(0) } },
    { { I_(3) }, { 0x32, 0x4d, 0x3a, 0x4b, 0x4d } },
    { { I_(4), SP, 0x3a, 0x47, 0x3d, SP, I_(5) },
      { I_(0), SP, 0x3a, 0x47, 0x3d, SP, I_(1) } },
    { { I_(0), SP, 0x48, 0x4b, SP, I_(3) }, { I_(0) } },
    { { I_(4), SP, 0x48, 0x4b, SP, I_(5) }, { I_(0), 0x6a, I_(7), 0x60, I_(8) } },
    { { I_(4), SP, 0x3a, 0x47, 0x3d, SP, I_(5) }, { I_(0), 0x6a, I_(7), 0x60, I_(8) } },
    { { I_(4), 0x60, I_(5) }, { I_(0), 0x6a, I_(7), 0x60, I_(8) } },
    { { I_(3) }, { I_(0) } },
};
#undef I_
#undef SP
const u8 *dlg_pad_codes(u8 n)
{
    return n < sizeof(pad_tok) / sizeof(pad_tok[0]) ? pad_tok[n][pad_six() ? 0 : 1] : pad_tok[0][0];
}
static void tr_push_codes(TextRd *r, const u8 *s)
{
    u16 len = 0;
    while (len < 8 && s[len]) len++;
    for (u16 i = 0; i < len; i++) r->buf[len - 1 - i] = s[i];
    r->n = len;
}
extern const u8 char_name_tbl[64 * 6];
const u8 *char_name_now(u8 c, u16 *n)
{
    const u8 *s = chars[c].name[0] ? chars[c].name : &char_name_tbl[c * 6];
    u16 len = 0;
    while (len < 6 && s[len] && s[len] != 0xff) len++;
    *n = len;
    return s;
}
static void tr_push_name(TextRd *r, u8 c)
{
    u16 len;
    const u8 *s = char_name_now(c, &len);
    for (u16 i = 0; i < len; i++) r->buf[len - 1 - i] = s[i];
    r->n = len;
}
static void tr_fill(TextRd *r)
{
    while (!r->n) {
        if (r->ready) return;
        u8 c = text_pack_next(&r->pack);
        if (c >= 0x02 && c <= 0x0f) {
            tr_push_name(r, c - 0x02);
        } else if (c == 0x1f) {
            u8 n = text_pack_next(&r->pack);
            if (n < sizeof(pad_tok) / sizeof(pad_tok[0])) tr_push_codes(r, pad_tok[n][pad_six() ? 0 : 1]);
            else if (n >= 0x20 && n - 0x20 < STATUS_ICONS_FONT) { r->buf[0] = SICON0 + n - 0x20; r->n = 1; }
        } else if (c == 0x19) {
            u16 v = found_gil, len = 0;
            do { r->buf[len++] = 0x54 + modu(v, 10); v = divu(v, 10); } while (v);
            r->n = len;
        } else { r->c = c; r->ready = TRUE; return; }
    }
}
static u8 tr_peek(TextRd *r) { tr_fill(r); return r->n ? r->buf[r->n - 1] : r->c; }
static u8 tr_next(TextRd *r) { tr_fill(r); if (r->n) return r->buf[--r->n]; r->ready = FALSE; return r->c; }
static u8 tr_arg(TextRd *r) { return text_pack_next(&r->pack); }

static u16 vram_index(u16 tx, u16 ty)
{
    if (!dlg_text_only) return ty * TXT_W + tx;
    return ((ty >> 2) * 7 + (tx >> 2)) * 16 + (tx & 3) * 4 + (ty & 3);
}
static u8 cv_fill(void) { return dlg_text_only && cv_live ? 0 : UI_FILL; }
static u8 *cv_base = txtbuf;
HOT static u32 *cv_tile(u16 tx, u16 ty) { return (u32 *)&cv_base[((ty - cv_r0) * TXT_W + tx) * 32]; }
void txt_canvas_target(u8 *buf) { cv_base = buf ? buf : txtbuf; }
HOT static bool cv_has(u16 ty) { return ty >= cv_r0 && ty < cv_r0 + CV_ROWS; }
static void cv_send(u16 tx0, u16 tx1, u16 ty0, u16 ty1, TransferMethod tm)
{
    for (u16 ty = ty0; ty <= ty1; ty++) {
        if (!cv_has(ty)) continue;
        if (!dlg_text_only) VDP_loadTileData(cv_tile(tx0, ty), T_TEXT + ty * TXT_W + tx0, tx1 - tx0 + 1, tm);
        else for (u16 tx = tx0; tx <= tx1; tx++) VDP_loadTileData(cv_tile(tx, ty), T_TEXT + vram_index(tx, ty), 1, tm);
    }
    if (tm == DMA_QUEUE) cv_qt = DMA_getQueueSize();
}

static const u32 fill_row[TXT_W / 4 * 8] = { [0 ... TXT_W / 4 * 8 - 1] = UI_FILL * 0x11111111u };
static void cv_vram_fill(u16 ty)
{
    u8 f = cv_fill() * 0x11;
    if (!dlg_text_only) {
        for (u16 k = 0; k < 4; k++)
            VDP_loadTileData(fill_row, T_TEXT + ty * TXT_W + k * TXT_W / 4, TXT_W / 4, DMA_QUEUE);
        cv_qt = DMA_getQueueSize();
    }
    else for (u16 tx = 0; tx < TXT_W; tx++) VDP_fillTileData(f, T_TEXT + vram_index(tx, ty), 1, TRUE);
}

static void cv_at(u16 ty0, u16 ty1)
{
    if (ty0 >= cv_r0 && ty1 < cv_r0 + CV_ROWS) return;
    u16 n0 = min(ty0, TXT_H - CV_ROWS);
    if (cv_queued()) DMA_flushQueue();
    for (u16 k = 0; k < CV_ROWS; k++) {
        u16 ty = cv_r0 + k;
        if ((cv_dirty >> k & 1) && cv_live && (ty < n0 || ty >= n0 + CV_ROWS)) cv_send(0, TXT_W - 1, ty, ty, DMA);
    }
    u32 *c = (u32 *)txtbuf, f = cv_fill() * 0x11111111u;
    const u16 rw = TXT_W * 8;
    s16 d = (s16)n0 - cv_r0;
    u8 dirty = 0;
    if (d > 0) {
        for (u16 k = 0; k < CV_ROWS; k++) {
            u32 *dst = c + k * rw;
            if (k + d < CV_ROWS) { memcpy(dst, c + (k + d) * rw, rw * 4); dirty |= (cv_dirty >> (k + d) & 1) << k; }
            else for (u16 i = 0; i < rw; i++) dst[i] = f;
        }
    } else {
        for (s16 k = CV_ROWS - 1; k >= 0; k--) {
            u32 *dst = c + k * rw;
            if (k + d >= 0) { memcpy(dst, c + (k + d) * rw, rw * 4); dirty |= (cv_dirty >> (k + d) & 1) << k; }
            else for (u16 i = 0; i < rw; i++) dst[i] = f;
        }
    }
    cv_dirty = dirty;
    cv_r0 = n0;
}
void txt_canvas_home(void)
{
    cv_live = FALSE;
    cv_dirty = 0;
    cv_at(0, CV_ROWS - 1);
}
u16 txt_gen;

volatile u16 dbg_dlg_chars DBG_RAM;

enum { CLR_NOW, CLR_DONE, CLR_DEFER };
static u8 cv_pend;
static void cv_vram_fill(u16 ty);
static void cv_pend_fill(u16 n)
{
    for (u16 ty = 0; ty < TXT_H && n; ty++)
        if (cv_pend >> ty & 1) { cv_vram_fill(ty); cv_pend &= ~(1 << ty); n--; }
}
static void dlg_clear(u8 vram)
{
    txt_gen++;
    if (DBG) dbg_dlg_chars = 0;
    if (cv_queued()) DMA_flushQueue();
    cv_live = TRUE;
    cv_r0 = 0;
    cv_dirty = 0;
    u32 fill = cv_fill() * 0x11111111u;
    memsetU32((u32 *)txtbuf, fill, CV_ROWS * TXT_W * 8);
    cv_pend = vram == CLR_DEFER ? (1 << TXT_H) - 1 : 0;
    if (vram == CLR_NOW) {
        if (!dlg_text_only) VDP_fillTileData(cv_fill() * 0x11, T_TEXT, TXT_TILES, TRUE);
        else VDP_fillTileData(0, T_TEXT, TXT_TILES, TRUE);
    }
    memset(txt_spr_w, 0, sizeof(txt_spr_w));
    pen_x = TEXT_X0;
    pen_y = TEXT_Y0;
    dlg_line_start = TRUE;
}
static u8 txt_dirty;
static bool txt_batch;
u8 txt_ink = UI_TEXT;

const u32 ft_nib[256] __attribute__((used)) = {
    0x00000000, 0x0000000f, 0x000000f0, 0x000000ff, 0x00000f00, 0x00000f0f, 0x00000ff0, 0x00000fff,
    0x0000f000, 0x0000f00f, 0x0000f0f0, 0x0000f0ff, 0x0000ff00, 0x0000ff0f, 0x0000fff0, 0x0000ffff,
    0x000f0000, 0x000f000f, 0x000f00f0, 0x000f00ff, 0x000f0f00, 0x000f0f0f, 0x000f0ff0, 0x000f0fff,
    0x000ff000, 0x000ff00f, 0x000ff0f0, 0x000ff0ff, 0x000fff00, 0x000fff0f, 0x000ffff0, 0x000fffff,
    0x00f00000, 0x00f0000f, 0x00f000f0, 0x00f000ff, 0x00f00f00, 0x00f00f0f, 0x00f00ff0, 0x00f00fff,
    0x00f0f000, 0x00f0f00f, 0x00f0f0f0, 0x00f0f0ff, 0x00f0ff00, 0x00f0ff0f, 0x00f0fff0, 0x00f0ffff,
    0x00ff0000, 0x00ff000f, 0x00ff00f0, 0x00ff00ff, 0x00ff0f00, 0x00ff0f0f, 0x00ff0ff0, 0x00ff0fff,
    0x00fff000, 0x00fff00f, 0x00fff0f0, 0x00fff0ff, 0x00ffff00, 0x00ffff0f, 0x00fffff0, 0x00ffffff,
    0x0f000000, 0x0f00000f, 0x0f0000f0, 0x0f0000ff, 0x0f000f00, 0x0f000f0f, 0x0f000ff0, 0x0f000fff,
    0x0f00f000, 0x0f00f00f, 0x0f00f0f0, 0x0f00f0ff, 0x0f00ff00, 0x0f00ff0f, 0x0f00fff0, 0x0f00ffff,
    0x0f0f0000, 0x0f0f000f, 0x0f0f00f0, 0x0f0f00ff, 0x0f0f0f00, 0x0f0f0f0f, 0x0f0f0ff0, 0x0f0f0fff,
    0x0f0ff000, 0x0f0ff00f, 0x0f0ff0f0, 0x0f0ff0ff, 0x0f0fff00, 0x0f0fff0f, 0x0f0ffff0, 0x0f0fffff,
    0x0ff00000, 0x0ff0000f, 0x0ff000f0, 0x0ff000ff, 0x0ff00f00, 0x0ff00f0f, 0x0ff00ff0, 0x0ff00fff,
    0x0ff0f000, 0x0ff0f00f, 0x0ff0f0f0, 0x0ff0f0ff, 0x0ff0ff00, 0x0ff0ff0f, 0x0ff0fff0, 0x0ff0ffff,
    0x0fff0000, 0x0fff000f, 0x0fff00f0, 0x0fff00ff, 0x0fff0f00, 0x0fff0f0f, 0x0fff0ff0, 0x0fff0fff,
    0x0ffff000, 0x0ffff00f, 0x0ffff0f0, 0x0ffff0ff, 0x0fffff00, 0x0fffff0f, 0x0ffffff0, 0x0fffffff,
    0xf0000000, 0xf000000f, 0xf00000f0, 0xf00000ff, 0xf0000f00, 0xf0000f0f, 0xf0000ff0, 0xf0000fff,
    0xf000f000, 0xf000f00f, 0xf000f0f0, 0xf000f0ff, 0xf000ff00, 0xf000ff0f, 0xf000fff0, 0xf000ffff,
    0xf00f0000, 0xf00f000f, 0xf00f00f0, 0xf00f00ff, 0xf00f0f00, 0xf00f0f0f, 0xf00f0ff0, 0xf00f0fff,
    0xf00ff000, 0xf00ff00f, 0xf00ff0f0, 0xf00ff0ff, 0xf00fff00, 0xf00fff0f, 0xf00ffff0, 0xf00fffff,
    0xf0f00000, 0xf0f0000f, 0xf0f000f0, 0xf0f000ff, 0xf0f00f00, 0xf0f00f0f, 0xf0f00ff0, 0xf0f00fff,
    0xf0f0f000, 0xf0f0f00f, 0xf0f0f0f0, 0xf0f0f0ff, 0xf0f0ff00, 0xf0f0ff0f, 0xf0f0fff0, 0xf0f0ffff,
    0xf0ff0000, 0xf0ff000f, 0xf0ff00f0, 0xf0ff00ff, 0xf0ff0f00, 0xf0ff0f0f, 0xf0ff0ff0, 0xf0ff0fff,
    0xf0fff000, 0xf0fff00f, 0xf0fff0f0, 0xf0fff0ff, 0xf0ffff00, 0xf0ffff0f, 0xf0fffff0, 0xf0ffffff,
    0xff000000, 0xff00000f, 0xff0000f0, 0xff0000ff, 0xff000f00, 0xff000f0f, 0xff000ff0, 0xff000fff,
    0xff00f000, 0xff00f00f, 0xff00f0f0, 0xff00f0ff, 0xff00ff00, 0xff00ff0f, 0xff00fff0, 0xff00ffff,
    0xff0f0000, 0xff0f000f, 0xff0f00f0, 0xff0f00ff, 0xff0f0f00, 0xff0f0f0f, 0xff0f0ff0, 0xff0f0fff,
    0xff0ff000, 0xff0ff00f, 0xff0ff0f0, 0xff0ff0ff, 0xff0fff00, 0xff0fff0f, 0xff0ffff0, 0xff0fffff,
    0xfff00000, 0xfff0000f, 0xfff000f0, 0xfff000ff, 0xfff00f00, 0xfff00f0f, 0xfff00ff0, 0xfff00fff,
    0xfff0f000, 0xfff0f00f, 0xfff0f0f0, 0xfff0f0ff, 0xfff0ff00, 0xfff0ff0f, 0xfff0fff0, 0xfff0ffff,
    0xffff0000, 0xffff000f, 0xffff00f0, 0xffff00ff, 0xffff0f00, 0xffff0f0f, 0xffff0ff0, 0xffff0fff,
    0xfffff000, 0xfffff00f, 0xfffff0f0, 0xfffff0ff, 0xffffff00, 0xffffff0f, 0xfffffff0, 0xffffffff,
};
static u32 fill8(u8 c)
{
    u32 v = c | c << 4;
    v |= v << 8;
    return v | v << 16;
}

#define ICON0 0xc0
enum { IC_A, IC_B, IC_C, IC_X, IC_Y, IC_Z, IC_PAD, IC_LEFT, IC_RIGHT, IC_UP, IC_DOWN, IC_N };
static const u8 btn_icon[IC_N][22] = {
    { 0xe0, 0x03, 0xf0, 0x07, 0x78, 0x0f, 0xb8, 0x0e, 0xd8, 0x0d, 0x18, 0x0c, 0xd8, 0x0d, 0xf0, 0x07, 0xe0, 0x03, 0x00, 0x00, 0x00, 0x00 },
    { 0xe0, 0x03, 0xf0, 0x07, 0x38, 0x0c, 0xd8, 0x0d, 0x38, 0x0c, 0xd8, 0x0d, 0x38, 0x0c, 0xf0, 0x07, 0xe0, 0x03, 0x00, 0x00, 0x00, 0x00 },
    { 0xe0, 0x03, 0xf0, 0x07, 0x18, 0x0e, 0xf8, 0x0d, 0xf8, 0x0d, 0xf8, 0x0d, 0x18, 0x0e, 0xf0, 0x07, 0xe0, 0x03, 0x00, 0x00, 0x00, 0x00 },
    { 0xe0, 0x03, 0xf0, 0x07, 0xd8, 0x0d, 0xb8, 0x0e, 0x78, 0x0f, 0xb8, 0x0e, 0xd8, 0x0d, 0xf0, 0x07, 0xe0, 0x03, 0x00, 0x00, 0x00, 0x00 },
    { 0xe0, 0x03, 0xf0, 0x07, 0xd8, 0x0d, 0xb8, 0x0e, 0x78, 0x0f, 0x78, 0x0f, 0x78, 0x0f, 0xf0, 0x07, 0xe0, 0x03, 0x00, 0x00, 0x00, 0x00 },
    { 0xe0, 0x03, 0xf0, 0x07, 0x18, 0x0c, 0xb8, 0x0f, 0x78, 0x0f, 0xf8, 0x0e, 0x18, 0x0c, 0xf0, 0x07, 0xe0, 0x03, 0x00, 0x00, 0x00, 0x00 },
    { 0xc0, 0x01, 0xc0, 0x01, 0xc0, 0x01, 0xf8, 0x0f, 0x78, 0x0f, 0xf8, 0x0f, 0xc0, 0x01, 0xc0, 0x01, 0xc0, 0x01, 0x00, 0x00, 0x00, 0x00 },
    { 0x80, 0x00, 0x80, 0x01, 0x80, 0x03, 0x80, 0x07, 0x80, 0x0f, 0x80, 0x07, 0x80, 0x03, 0x80, 0x01, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00 },
    { 0x00, 0x08, 0x00, 0x0c, 0x00, 0x0e, 0x00, 0x0f, 0x80, 0x0f, 0x00, 0x0f, 0x00, 0x0e, 0x00, 0x0c, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00 },
    { 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0xc0, 0x01, 0xe0, 0x03, 0xf0, 0x07, 0xf8, 0x0f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
    { 0x00, 0x00, 0x00, 0x00, 0xf8, 0x0f, 0xf0, 0x07, 0xe0, 0x03, 0xc0, 0x01, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } };
static const u8 btn_icon_w[IC_N] = { 11, 11, 11, 11, 11, 11, 11, 7, 7, 11, 11 };
_Static_assert(SICON0 == ICON0 + IC_N && SICON0 + STATUS_ICONS_FONT <= 0x100, "the status icons' glyph codes");
static u8 font_w(u8 code)
{
    if (code >= SICON0) return code - SICON0 < STATUS_ICONS_FONT ? 10 : 0;
    return code >= ICON0 ? btn_icon_w[code - ICON0] : ui_font_width[code];
}
void glyph_rows(u32 *p, const u8 *g, u16 nr, u16 first, u16 sh8, u32 ink, u32 shade);
_Static_assert(TXT_W * 32 == 896, "glyph.s TXT_ROW_B");
static u16 glyph(u8 code)
{
    if (code >= SICON0 && code - SICON0 >= STATUS_ICONS_FONT) return 0;
    const u8 *g = code >= SICON0 ? status_icon_font[code - SICON0] : code >= ICON0 ? btn_icon[code - ICON0] : &ui_font[(code - 0x20) * 22];
    u16 sh = pen_x & 7, tx0 = pen_x >> 3;
    u32 ink = fill8(txt_ink), shade = fill8(UI_SHADOW);
    u16 ty0 = pen_y >> 3, ty1 = min((pen_y + 11) >> 3, TXT_H - 1);
    cv_at(ty0, ty1);
    u16 nk = tx0 < TXT_W ? min(3, TXT_W - tx0) : 0, nr = pen_y < TXT_H * 8 ? min(12, TXT_H * 8 - pen_y) : 0;
    u32 *p = nk && nr ? cv_tile(tx0, ty0) + (pen_y & 7) : 0;
    if (nk == 3 && !dlg_text_only) { glyph_rows(p, g, nr, 8 - (pen_y & 7), 8 - sh, ink, shade); nr = 0; }
    u16 prev = 0, y = pen_y;
    for (u16 r = 0; r < nr; r++, y++) {
        u16 bits = r < 11 ? g[r * 2] | (g[r * 2 + 1] << 8) : 0;
        if (bits | prev) {
            u16 ta = bits >> sh, sa = prev >> (sh + 1);
            u8 t8[3] = { ta >> 8, ta, bits << (8 - sh) }, s8[3] = { sa >> 8, sa, prev << (7 - sh) };
            for (u16 k = 0; k < nk; k++) {
                u8 t = t8[k], s = s8[k];
                if (!(t | s)) continue;
                if (dlg_text_only) {
                    u16 tx = tx0 + k, sp = (y >> 5) * 7 + (tx >> 2);
                    if (txt_spr_w[sp] <= (tx & 3)) txt_spr_w[sp] = (tx & 3) + 1;
                }
                u32 *q = p + k * 8, v = *q, tm = ft_nib[t];
                s &= ~t;
                if (!s) { *q = (v & ~tm) | (ink & tm); continue; }
                u32 x = v ^ ink;
                u32 z = ~(((x & 0x77777777) + 0x77777777) | x | 0x77777777) & 0x88888888;
                u32 sm = ft_nib[s] & ~(z | (z - (z >> 3)));
                *q = (v & ~(tm | sm)) | (ink & tm) | (shade & sm);
            }
        }
        prev = bits;
        p++;
        if ((y & 7) == 7) p += TXT_W * 8 - 8;
    }
    if (!txt_batch) cv_send(tx0, min(tx0 + 2, TXT_W - 1), ty0, ty1, DMA_QUEUE);
    else if (cv_live) for (u16 ty = ty0; ty <= ty1; ty++) cv_dirty |= 1 << (ty - cv_r0);
    return font_w(code);
}
static u16 word_width(TextRd r)
{
    u16 w = 0;
    for (u8 c = tr_peek(&r); (c >= 0x20 && c < 0x7f) || c >= ICON0; c = tr_peek(&r)) w += font_w(tr_next(&r));
    return w;
}
static bool newline(void)
{
    pen_x = TEXT_X0;
    pen_y += LINE_H;
    dlg_line_start = TRUE;
    return pen_y + LINE_H <= TXT_H * 8 + TEXT_Y0;
}
static u8 text_map_pending;
static u32 text_map_vt;
extern bool btl_curtain_on;
volatile bool hud_on;
const u16 hud_shade[2][6] = { { 0xE22, 0xC22, 0xA22, 0x822, 0, 0xE22 }, { 0x866, 0x844, 0x822, 0x622, 0, 0x866 } };
volatile u16 hud_col[6];
u8 ui_pal = PAL3;
u32 hud_cram_cmd = VDP_WRITE_CRAM_ADDR((PAL3 * 16 + UI_FILL) * 2);
void ui_pal_set(u8 pal)
{
    ui_pal = pal;
    hud_cram_cmd = VDP_WRITE_CRAM_ADDR((pal * 16 + UI_FILL) * 2);
}
static volatile u8 hud_row[29];
static volatile u8 hud_row0;
static bool hud_want;
static u8 hud_y0, hud_h;
static bool hud_bar_on;

#define HUD_EV 41
typedef struct { u8 ln[HUD_EV + 2], sk[HUD_EV], reg[HUD_EV], pad; } HudSched;
_Static_assert(__builtin_offsetof(HudSched, sk) == 43 && __builtin_offsetof(HudSched, reg) == 84, "hints.s H_SK, H_REG");
HudSched hud_s;
const u8 *volatile hud_p = hud_s.ln;
volatile bool hud_off;
volatile u16 hud_f, hud_i;
static void hud_top(void) { hud_p = hud_s.ln; hud_off = FALSE; }
volatile u32 hud_regw[4];
#define HUD_V_NONE 0x7f
static const s8 *hud_wt;
static u8 hud_wph;
static volatile s8 hud_v0 = HUD_V_NONE, hud_v0_n = HUD_V_NONE;
#define HUD_FX_LINE 151
static bool hud_fx_en;
volatile bool hud_fx_on, hud_fx_go;
static volatile u16 hud_fx_top[4];
volatile u16 hud_fx_win[4];
volatile bool hud_fx_on_n, hud_fx_new;
volatile u16 hud_fx_top_n[4], hud_fx_win_n[4];
static u8 hud_vl[8], hud_vn;
static s8 hud_vv[8];
static volatile s8 hud_bgv_v;
static HudSched hud_s_n;
static volatile u8 hud_row0_n;
static volatile u32 hud_regw_n[4];
static volatile bool hud_sched_new;
static bool hud_cur, hud_cur_grad;
static u8 hud_cur_n, hud_cur_line[4];
static u32 hud_cur_reg[4];
static volatile u32 hud_cur_reg0, hud_cur_reg0_n;
void hud_hint(void);

void fw_hint(void); void fw_hint_win(void);
extern const s8 fw_seq[2][272];
const s8 *volatile fw_p;
const s16 fw_tab[16] = { 0, 1, 1, 2, 2, 2, 1, 1, 0, -1, -1, -2, -2, -2, -1, -1 };
static bool fw_on;
volatile s16 fw_next, fw_base;
volatile u8 fw_shn, fw_shc, fw_sh[29], fw_left;
static u8 fw_ch;
static void fw_top(void)
{
    u8 ph = (vtimer >> 1) + fw_base;
    fw_p = &fw_seq[ph & 1][ph & 14];
    fw_next = fw_base + fw_tab[(ph + 2) & 15];
    *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VSRAM_ADDR(0);
    *(vu16 *)VDP_DATA_PORT = fw_base + max(0, fw_tab[ph & 15]);
}
bool hud_wave_on(void) { return fw_on; }
void hud_wave_base(s16 y)
{
    if (!hud_on || btl_curtain_on || y == fw_base) return;
    SYS_disableInts();
    fw_base = y;
    fw_top();
    SYS_enableInts();
}

void blue_hint(void); void blue_sync(void);
FxTab fx_tab;
typedef struct { u32 cmd; const u32 *col; } BlueSeq;
extern const BlueSeq blue_seq[184], blue_wide[152];
const void *volatile blue_p;
volatile u16 blue_o;
volatile u8 blue_k;
volatile u16 hud_fx_c0;
static volatile u8 blue_ph;
static volatile bool blue_on, blue_new, blue_flat, blue_aside, blue_solid;
static volatile s8 blue_s;
bool hud_bands_ok(void) { return hud_on && hud_fx_en && !hud_wt && !hud_cur && !fw_on; }
bool hud_bands_flat(void) { return blue_on && blue_flat; }
void hud_bands_aside(bool on) { if (on != blue_aside) { blue_aside = on; blue_new = TRUE; } }
void hud_bands_off(void)
{
    extern void pal0_resend(void);
    if (blue_on) { blue_on = blue_flat = FALSE; pal0_resend(); }
}
static __attribute__((noinline)) void blue_make(void)
{
    extern const u8 lut_q7[32];
    extern u16 pal0_now(u16 i);
    u16 c[16], any = 0;
    s16 sub = blue_s;
    bool wide = blue_ph == 0xff;
    for (u16 i = 0; i < 16; i++) { c[i] = pal0_now(i); if (i != UI_FILL) any |= c[i]; }
    blue_flat = !any;
    blue_solid = blue_flat && blue_aside;
    if (blue_solid) {
        u16 *d = fx_tab.blue;
        for (u16 k = 0; k < (wide ? 19 : 8); k++) {
            s16 v = (wide ? k : k < 4 ? k * 4 + 1 : 29 - k * 4) - sub;
            d[k] = lut_q7[clamp(v, 0, 31)] << 9;
        }
        if (wide) for (u16 k = 19; k < 48; k++) d[k] = k < 38 ? d[37 - k] : 0;
        else for (u16 k = 8; k < 48; k++) d[k] = d[k - 8];
        return;
    }
    u16 hb = lut_q7[clamp((wide ? 10 : 8) - sub, 0, 31)] << 9, wb = lut_q7[clamp((wide ? 17 : 14) - sub, 0, 31)] << 9;
    for (u16 i = 0; i < 16; i++) {
        u16 b = c[i] & 0x0E00, r = c[i] & 0x00EE;
        bool own = i == UI_FILL;
        fx_tab.blue[i] = own ? c[i] : r | min(b + hb, 0x0E00);
        fx_tab.blue[16 + i] = own ? c[i] : r | min(b + wb, 0x0E00);
        fx_tab.blue[32 + i] = c[i];
    }
}
void hud_bands(s8 sub, u8 ph)
{
    if (!blue_on || sub != blue_s) { blue_s = sub; blue_new = TRUE; }
    blue_ph = ph;
    blue_on = TRUE;
}
void hud_bands_tint(void) { if (blue_on) blue_new = TRUE; }
void hud_vint(void)
{

    if (hud_fx_new) {
        for (u16 k = 0; k < 4; k++) { hud_fx_top[k] = hud_fx_top_n[k]; hud_fx_win[k] = hud_fx_win_n[k]; }
        hud_fx_on = hud_fx_on_n;
        hud_fx_new = FALSE;
    }
    if (btl_curtain_on && !hud_cur) return;
    if (!hud_on) return;
    if (fw_on) {
        fw_top();
        SYS_setHIntCallback(fw_ch ? fw_hint_win : fw_hint);
        fw_left = fw_ch;
        fw_shn = 0;
        fw_shc = fw_sh[0];
        *(vu32 *)VDP_CTRL_PORT = hud_cram_cmd;
        *(vu16 *)VDP_DATA_PORT = hud_col[fw_sh[0] - 1];
        *(vu16 *)VDP_CTRL_PORT = 0x8A01;
        return;
    }
    if (hud_sched_new) {
        hud_s = hud_s_n;
        memcpy((u8 *)hud_regw, (const u8 *)hud_regw_n, sizeof(hud_regw));
        hud_row0 = hud_row0_n;
        hud_cur_reg0 = hud_cur_reg0_n;
        hud_v0 = hud_v0_n;
        hud_sched_new = FALSE;
    }
    if (hud_v0 != HUD_V_NONE || hud_vn) {
        *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VSRAM_ADDR(2);
        *(vu16 *)VDP_DATA_PORT = (s16)(hud_v0 != HUD_V_NONE ? hud_v0 : hud_bgv_v);
    }
    if (hud_cur_reg0) *(vu32 *)VDP_CTRL_PORT = hud_cur_reg0;
    hud_fx_go = hud_fx_on;
    if (hud_fx_on) {
        extern u16 pal_out[64];
        hud_fx_c0 = pal_out[0];
        *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_CRAM_ADDR(1 * 2);
        *(vu32 *)VDP_DATA_PORT = *(const vu32 *)&hud_fx_top[0];
        *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_CRAM_ADDR(8 * 2);
        *(vu32 *)VDP_DATA_PORT = *(const vu32 *)&hud_fx_top[2];
    }
    u8 k = hud_row0 ? hud_row0 : 5;
    *(vu32 *)VDP_CTRL_PORT = hud_cram_cmd;
    *(vu16 *)VDP_DATA_PORT = hud_col[k - 1];
    *(vu16 *)VDP_CTRL_PORT = 0x8A00 | hud_s.ln[0];
    hud_top();
    if (blue_on && !fw_on && !hud_cur && !hud_wt) {
        extern u16 pal_out[64];
        u32 *o = (u32 *)pal_out;
        if (blue_new) { blue_new = FALSE; blue_make(); }
        bool wide = blue_ph == 0xff;
        *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_CRAM_ADDR(0);
        if (blue_solid) {
            u16 ph = wide ? 0 : blue_ph, e = ph >> 2;
            *(vu16 *)VDP_DATA_PORT = pal_out[0] = fx_tab.blue[e];
            for (u16 i = 1; i < 16; i++) *(vu16 *)VDP_DATA_PORT = pal_out[i] = i == UI_FILL ? pal_cur[i] : 0;
            blue_p = &fx_tab.blue[e + 1];
            blue_o = ph + 6;
            blue_k = 3 - (ph & 3);
            hud_fx_c0 = 0;
        } else {
            for (u16 p = 0; p < 8; p++)
                *(vu32 *)VDP_DATA_PORT = o[p] = wide ? *blue_wide[p].col : *blue_seq[(blue_ph - ((blue_ph - p) & 7)) & 31].col;
            blue_p = wide ? &blue_wide[1] : &blue_seq[(blue_ph + 1) & 31];
            hud_fx_c0 = fx_tab.blue[32];
        }
        for (u16 k = 0; k < 2; k++) { hud_fx_win[k] = pal_cur[1 + k]; hud_fx_win[2 + k] = pal_cur[8 + k]; }
        hud_fx_go = TRUE;
        while (*hud_p < 150) hud_p++;
        *(vu16 *)VDP_CTRL_PORT = 0x8A00;
        SYS_setHIntCallback(blue_solid ? blue_sync : blue_hint);
    }
}

static u8 hud_bn[HUD_EV], hud_bsk[HUD_EV], hud_bnn;
static s8 hud_bv0 = HUD_V_NONE;
static bool hud_bdirty = TRUE;
static void hud_base(void)
{
    u8 hn[8], hs[8], nh = 0;
    if (!hud_cur || hud_cur_grad)
        for (u16 r = 1; r < 28 && nh < 7; r++) { u8 v = hud_row[r]; if (v) { hn[nh] = 8 * r - 1; hs[nh++] = v; } }
    hn[nh] = 255;
    u8 wl[36], wv[36];
    u16 nw = 0;
    s8 v0 = HUD_V_NONE;
    if (hud_wt) {
        static const s8 *ct;
        static u8 cn, ck[8];
        if (ct != hud_wt) {
            ct = hud_wt; cn = 0;
            for (u16 k = 0; k < 32 && cn < 8; k++) if (hud_wt[k] != hud_wt[(k - 1) & 31]) ck[cn++] = k;
        }
        u8 r[8];
        u16 a = 0;
        while (a < cn && ck[a] < (hud_wph & 31)) a++;
        for (u16 k = 0, j = a; k < cn; k++, j++) { if (j >= cn) j -= cn; r[k] = (ck[j] - hud_wph) & 31; }
        v0 = hud_wt[hud_wph & 31];
        for (u16 b = 0; b < 152; b += 32)
            for (u16 k = 0; k < cn && nw < 23; k++) {
                u16 l = b + r[k];
                if (!l || l >= 151) continue;
                s8 v = hud_wt[(hud_wph + l) & 31];
                if (l == 1) v0 = v;
                else { wl[nw] = l - 1; wv[nw++] = v + 8; }
            }
        if (hud_wt[(hud_wph + 150) & 31] && !hud_vn) { wl[nw] = 151; wv[nw++] = 8; }
    }
    for (u16 k = 0; k < hud_vn; k++) { wl[nw] = hud_vl[k]; wv[nw++] = hud_vv[k] + 8; }
    if (hud_fx_en) {
        u16 j = 0;
        while (j < nw && wl[j] < HUD_FX_LINE) j++;
        if ((j == nw || wl[j] != HUD_FX_LINE) && nw < 35) {
            for (u16 m = nw; m > j; m--) { wl[m] = wl[m - 1]; wv[m] = wv[m - 1]; }
            wl[j] = HUD_FX_LINE; wv[j] = 0; nw++;
        }
    }
    wl[nw] = 255;
    for (u16 a = 0, w = 0; a < nh; a++) {
        while (w < nw && wl[w] + 1 < hn[a]) w++;
        if (w == nw || wl[w] == hn[a] || wl[w] > hn[a] + 1) continue;
        if (wl[w] >= 152) hn[a] = wl[w];
        else if (wl[w + 1] != hn[a]) wl[w] = hn[a];
    }
    u16 i = 0, w = 0, nn = 0;
    while ((hn[i] != 255 || wl[w] != 255) && nn < HUD_EV - 5) {
        u8 l = hn[i] < wl[w] ? hn[i] : wl[w], k = 0;
        if (hn[i] == l) k = hs[i++];
        if (wl[w] == l) k |= wv[w++] << 3;
        hud_bn[nn] = l; hud_bsk[nn++] = k;
    }
    hud_bnn = nn;
    hud_bv0 = v0;
}

COLD_OS static void hud_sched_build(void)
{
    if (hud_bdirty) { hud_bdirty = FALSE; hud_base(); }
    u8 nc = hud_cur ? hud_cur_n : 0;
    hud_sched_new = FALSE;
    asm volatile ("" ::: "memory");
    u8 *lp = hud_s_n.ln, *sp = hud_s_n.sk, *rp = hud_s_n.reg;
    const u8 *bn = hud_bn, *bs = hud_bsk, *be = hud_bn + hud_bnn;
    u16 j = 0, k = 0;
    u8 prev = 0, first = 255;
    sp[0] = rp[0] = 0;
    while ((bn < be || j < nc) && k < HUD_EV - 1) {
        u8 l = bn < be ? *bn : 255, c = j < nc ? hud_cur_line[j] : 255, sk = 0, rg = 0;
        if (c <= l) { l = c; rg = ++j; }
        if (bn < be && *bn == l) { sk = *bs++; bn++; }
        if (!k) { if (l < 3) l = 3; if (!(l & 1)) l--; first = (l - 1) / 2; }
        else if (l <= prev) l = prev + 1;
        prev = l;
        k++;
        lp[k] = l; sp[k] = sk; rp[k] = rg;
    }
    lp[0] = first;
    memset(lp + k + 1, 255, HUD_EV + 1 - k);
    memcpy((u8 *)hud_regw_n, hud_cur_reg, sizeof(hud_regw));
    hud_v0_n = hud_wt ? hud_bv0 : HUD_V_NONE;
    hud_row0_n = !hud_cur || hud_cur_grad ? hud_row[0] : 0;
    asm volatile ("" ::: "memory");
    hud_sched_new = TRUE;
    if (!hud_on) {
        SYS_disableInts();
        hud_s = hud_s_n;
        memcpy((u8 *)hud_regw, (const u8 *)hud_regw_n, sizeof(hud_regw));
        hud_v0 = hud_v0_n;
        hud_row0 = hud_row0_n;
        hud_cur_reg0 = hud_cur_reg0_n;
        hud_sched_new = FALSE;
        SYS_enableInts();
    }
}
static void hud_schedule(void) { hud_bdirty = TRUE; hud_sched_build(); }
void hud_fx(bool on)
{
    if (on == hud_fx_en) return;
    hud_fx_en = on;
    hud_fx_on = hud_fx_on_n = hud_fx_new = FALSE;
    hud_schedule();
}
bool hud_fx_wanted(void) { return hud_fx_en; }
void hud_vwave(const s8 *t, u8 ph)
{
    if (!t) {
        if (!hud_wt) return;
        hud_wt = NULL;
        SYS_disableInts();
        hud_v0 = hud_v0_n = HUD_V_NONE;
        *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VSRAM_ADDR(2);
        *(vu16 *)VDP_DATA_PORT = 0;
        SYS_enableInts();
        hud_schedule();
        return;
    }
    if (t == hud_wt && ph == hud_wph) return;
    hud_wt = t;
    hud_wph = ph;
    hud_schedule();
}
void hud_bgv(s8 y)
{
    static s8 sent;
    hud_bgv_v = y;
    if (hud_wt || y == sent || hud_vn) return;
    sent = y;
    SYS_disableInts();
    *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VSRAM_ADDR(2);
    *(vu16 *)VDP_DATA_PORT = y;
    SYS_enableInts();
}
void hud_vlines(const u8 *line, const s8 *v, u8 n)
{
    hud_vn = 0;
    for (u16 k = 0; k < n && k < 8; k++) { hud_vl[k] = line[k]; hud_vv[k] = v[k]; }
    hud_vn = n < 8 ? n : 8;
    if (!n) {
        SYS_disableInts();
        *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VSRAM_ADDR(2);
        *(vu16 *)VDP_DATA_PORT = hud_wt ? 0 : hud_bgv_v;
        SYS_enableInts();
    }
    hud_schedule();
}
void hud_curtain(u32 reg0, const u8 *line, const u32 *reg, u8 n, bool grad)
{
    hud_cur_n = n;
    memcpy(hud_cur_line, line, n);
    memcpy(hud_cur_reg, reg, 4 * n);
    if (grad != hud_cur_grad) hud_bdirty = TRUE;
    hud_cur_grad = grad;
    SYS_disableInts();
    hud_cur_reg0_n = reg0;
    SYS_enableInts();
    if (hud_cur) { hud_sched_build(); return; }
    hud_cur = TRUE;
    hud_on = FALSE;
    hud_schedule();
    SYS_disableInts();
    hud_on = TRUE;
    SYS_setHIntCallback(hud_hint);
    VDP_setHIntCounter(255);
    hud_top();
    VDP_setHInterrupt(TRUE);
    SYS_enableInts();
}
void hud_curtain_end(void)
{
    hud_cur = FALSE;
    hud_cur_n = 0;
    hud_cur_reg0_n = 0;
    hud_schedule();
    SYS_disableInts();
    hud_cur_reg0 = 0;
    SYS_enableInts();
    hud_on = FALSE;
    hud_resume();
}
void hud_resume(void)
{
    SYS_disableInts();
    hud_on = hud_want;
    SYS_setHIntCallback(!hud_want ? NULL : fw_on ? fw_hint_win : hud_hint);
    VDP_setHIntCounter(fw_on ? 1 : hud_s.ln[0]);
    fw_shn = 0;
    hud_top();
    VDP_setHInterrupt(hud_want);
    SYS_enableInts();
}
static void hud_rebuild(void)
{
    u8 row[29];
    memset(row, 0, sizeof(row));
    if (hud_bar_on) { row[1] = 6; row[5] = 5; }
    if (hud_h >= 8) {
        static const u8 off10[4] = { 0, 2, 4, 7 };
        for (u16 k = 0; k < 4; k++) row[hud_y0 + (hud_h == 10 ? off10[k] : hud_h * k / 4)] = k + 1;
    }
    else if (hud_h) row[hud_y0] = 6;
    if (hud_h && hud_y0 + hud_h < 28) row[hud_y0 + hud_h] = 5;
    memcpy((u8 *)hud_row, row, sizeof(row));
    u8 ch = 0;
    for (u16 r = 0, k = 5; r < 29; r++) { if (row[r]) { if (r && row[r] != k) ch++; k = row[r]; } fw_sh[r] = k; }
    fw_ch = ch;
    hud_schedule();
    bool want = hud_h || hud_bar_on || fw_on;
    if (want == hud_want && (hud_on || btl_curtain_on || !want)) return;
    hud_want = want;
    if (!btl_curtain_on && !hud_cur) hud_resume();
    if (!want) pal_changed();
}
void hud_wave(bool on, s16 y)
{
    fw_base = y;
    if (on == fw_on) return;
    fw_on = on;
    hud_want = !on;
    hud_rebuild();
    if (!on && hud_want) hud_resume();
}
void hud_quiet(u16 need)
{
    if (!hud_on || (btl_curtain_on && !hud_cur)) return;
    u16 first = 0, last = 0;
    for (u16 r = 1; r < 28; r++) if (hud_row[r]) { if (!first) first = 8 * r - 1; last = 8 * r - 1; }
    if (!first) return;
    first >>= 1;
    u16 v = vcount();
    if (v >= 0xE0 || v + need < first || v > last) return;
    while ((v = vcount()) <= last && v < 0xE0);
}
void hud_set(u16 y0, u16 h) { hud_y0 = y0; hud_h = h; hud_rebuild(); }
void hud_bar(bool on) { hud_bar_on = on; hud_rebuild(); }
void hud_clear(void) { hud_h = 0; hud_bar_on = FALSE; hud_rebuild(); }
static void map_run_raw(u16 addr, const u16 *d, u16 n, u16 inc)
{
    if (inc != 2) VDP_setAutoInc(inc);
    *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR((u32)addr);
    vu16 *p = (vu16 *)VDP_DATA_PORT;
    while (n--) *p = *d++;
    if (inc != 2) VDP_setAutoInc(2);
}
void map_run(VDPPlane plane, u16 x, u16 y, const u16 *d, u16 n, bool col)
{
    if (!n) return;
    u16 inc = col ? (plane == WINDOW ? windowWidth : planeWidth) * 2 : 2;
    u16 a = VDP_getPlaneAddress(plane, x, y);
    for (; n > 8; n -= 8, d += 8, a += inc << 3) VDP_SAFE(map_run_raw(a, d, 8, inc));
    VDP_SAFE(map_run_raw(a, d, n, inc));
}
COLD_OS static void win_frame(u16 y0, u16 h)
{
    hud_set(y0, h);
    #define W(t) TILE_ATTR_FULL(ui_pal, 1, 0, 0, T_UI + (t))
    u16 b[32];
    for (u16 i = 0; i < 32; i++) b[i] = W(0);
    for (u16 r = 1; r < h - 1; r++) map_run(WINDOW, 0, y0 + r, b, 32, FALSE);
    b[0] = W(16); b[31] = W(19);
    for (u16 i = 1; i < 31; i++) b[i] = W(17 + (i & 1));
    map_run(WINDOW, 0, y0, b, 32, FALSE);
    b[0] = W(24); b[31] = W(27);
    for (u16 i = 1; i < 31; i++) b[i] = W(25 + (i & 1));
    map_run(WINDOW, 0, y0 + h - 1, b, 32, FALSE);
    if (h > 2) {
        for (u16 j = 1; j < h - 1; j++) b[j - 1] = W(20 + 2 * (j & 1));
        map_run(WINDOW, 0, y0 + 1, b, h - 2, TRUE);
        for (u16 j = 1; j < h - 1; j++) b[j - 1] = W(21 + 2 * (j & 1));
        map_run(WINDOW, 31, y0 + 1, b, h - 2, TRUE);
    }
    #undef W
    text_map_pending = h - 2;
    text_map_vt = vtimer;
}
static void map_text_cells(void)
{
    u16 t = TILE_ATTR_FULL(ui_pal, 1, 0, 0, T_TEXT);
    for (u16 r = 0; r < text_map_pending; r++) {
        u16 b[TXT_W];
        for (u16 i = 0; i < TXT_W; i++) b[i] = t++;
        map_run(WINDOW, txt_x0, win_y0 + 1 + r, b, TXT_W, FALSE);
    }
    text_map_pending = 0;
}
static void dlg_open_text(const u8 *text, u16 flags)
{
    close_title();
    text_pack_init(&rd.pack, text, TRUE);
    rd.n = 0; rd.ready = FALSE;
    dlg_prev = 0;
    nchoice = choice_sel = 0;
    choice_on = FALSE;
    dlg_timer = key_timer = 0;
    key_auto = 0;
    dlg_text_only = (flags & 0x4000) != 0;
    dlg_clear(dlg_text_only ? CLR_NOW : CLR_DEFER);
    win_y0 = (flags & 0x8000) ? 28 - WIN_ROWS : 0;
    tab_n = 0;
    dlg_state = DLG_TYPING;
    if (!dlg_text_only) {
        dlg_vram_rows = WIN_ROWS;
        win_step = 0;
        dlg_state = DLG_OPENING;
    }
}
static void win_anim(u16 h)
{
    bool bottom = win_y0 != 0;
    if (h) win_frame(bottom ? 28 - h : 0, h);
    text_map_pending = 0;
    if (bottom && h) VDP_setWindowOnBottom(h);
    else VDP_setWindowOnTop(bottom ? 0 : h);
}
u8 ascii_ff6(char c)
{
    return c >= 'A' && c <= 'Z' ? 0x20 + c - 'A' : c >= 'a' && c <= 'z' ? 0x3a + c - 'a' :
           c >= '0' && c <= '9' ? 0x54 + c - '0' : c == '.' ? 0x65 : c == ',' ? 0x66 : c == '?' ? 0x5f :
           c == '!' ? 0x5e : c == '(' ? 0x6b : c == ')' ? 0x6c : c == '-' ? 0x64 : c == '/' ? 0x60 : c == ':' ? 0x61 :
           c == '\'' ? 0x63 : c == '#' ? 0x69 : c == '\n' ? 0x01 : 0x7f;
}
void dlg_open_ascii(const char *s, u16 flags)
{
    static u8 buf[96];
    u16 n = 0;
    for (; *s && n < sizeof(buf) - 1; s++) buf[n++] = ascii_ff6(*s);
    buf[n] = 0;
    dlg_open_text(buf, flags);
}
bool txt_tiles;

static bool txt_defer;
static u8 ft_hold[(BTL_FT_SLOTS + 7) / 8];
static bool ft_wait;
static void ft_apply(void);
static u32 ft_mask;
static void ft_fill(u16 x0, u16 y0, u16 x1, u16 y1);
void txt_window(u16 h)
{
    txt_gen++;
    dlg_text_only = FALSE;
    dlg_state = DLG_CLOSED;
    win_y0 = 28 - h;
    txt_tiles = FALSE;
    ft_mask = 0;
    dlg_clear(CLR_NOW);
    win_frame(win_y0, h);
    map_text_cells();
    VDP_setWindowOnBottom(h);
    dlg_vram_rows = h;
    txt_dirty = 0;
}
  HOT __attribute__((noclone)) void txt_fill(u16 x0, u16 y0, u16 x1, u16 y1)
{
    txt_gen++;

    if (txt_tiles && txt_small) { ft_fill(x0, y0, x1, y1); return; }
    x1 = min(x1, TXT_W * 8);
    y1 = min(y1, TXT_H * 8);
    if (x0 >= x1 || y0 >= y1) return;
    u16 ty0 = y0 >> 3, ty1 = (y1 - 1) >> 3;
    if (ty1 - ty0 < CV_ROWS) cv_at(ty0, ty1);
    else if (cv_live && !x0 && x1 == TXT_W * 8)
        for (u16 ty = ty0; ty <= ty1; ty++) if (!cv_has(ty)) cv_vram_fill(ty);
    const u32 f = UI_FILL * 0x11111111u;
    const bool whole_w = !x0 && x1 == TXT_W * 8;
    for (u16 ty = y0 >> 3; ty <= (y1 - 1) >> 3; ty++) {
        u16 ya = max(y0, ty * 8) & 7, yb = min(y1, ty * 8 + 8) - ty * 8;
        if (whole_w && !ya && yb == 8 && cv_has(ty)) {
            memsetU32(cv_tile(0, ty), f, TXT_W * 8);
            if (cv_live) cv_dirty |= 1 << (ty - cv_r0);
            continue;
        }
        if (cv_has(ty))
        for (u16 tx = x0 >> 3; tx <= (x1 - 1) >> 3; tx++) {
            u16 xa = max(x0, tx * 8) - tx * 8, xb = min(x1, tx * 8 + 8) - tx * 8;
            u32 *p = cv_tile(tx, ty) + ya;
            if (!xa && xb == 8) {
                for (u16 y = ya; y < yb; y++) *p++ = f;
                continue;
            }
            u32 m = (0xffffffffu >> (xa * 4)) & ~(xb < 8 ? 0xffffffffu >> (xb * 4) : 0);
            for (u16 y = ya; y < yb; y++, p++) *p = (*p & ~m) | (f & m);
        }
        if (cv_live && cv_has(ty)) cv_dirty |= 1 << (ty - cv_r0);
    }
}
#define SMALL_ICON0 0xf0
const u8 small_icon[4][16] __attribute__((used)) = {
    { 0x7c, 0x7c, 0xfe, 0xee, 0xfe, 0xd6, 0xfe, 0xc6, 0xfe, 0xd6, 0xfe, 0xd6, 0x7c, 0x7c, 0x00, 0x00 },
    { 0x7c, 0x7c, 0xfe, 0xce, 0xfe, 0xd6, 0xfe, 0xce, 0xfe, 0xd6, 0xfe, 0xce, 0x7c, 0x7c, 0x00, 0x00 },
    { 0x7c, 0x7c, 0xfe, 0xe6, 0xfe, 0xde, 0xfe, 0xde, 0xfe, 0xde, 0xfe, 0xe6, 0x7c, 0x7c, 0x00, 0x00 },
    { 0x00, 0x00, 0x03, 0x03, 0x06, 0x06, 0x8c, 0x8c, 0xd8, 0xd8, 0x70, 0x70, 0x20, 0x20, 0x00, 0x00 },
};
static inline const u8 *small_glyph(u8 code)
{
    return code >= SMALL_ICON0 && code < SMALL_ICON0 + 4 ? small_icon[code - SMALL_ICON0] : &ui_small_font[(code - 0x20) * 16];
}
bool txt_small;
static u16 glyph_small(u8 code)
{
    if (code == 0x7f) return 8;
    const u8 *g = small_glyph(code);
    u16 sh = pen_x & 7, tx0 = pen_x >> 3;
    u32 ink = fill8(txt_ink), shade = fill8(UI_SHADOW), grey = fill8(UI_GREY);
    s16 ya = (s16)pen_y < 0 ? 0 : pen_y;
    u16 ty0 = ya >> 3, ty1 = min((u16)(((s16)pen_y + 7) >> 3), TXT_H - 1);
    cv_at(ty0, ty1);
    bool two = sh && tx0 + 1 < TXT_W;
    u16 cur = 0xffff;
    u32 *base = 0;
    for (u16 r = 0; r < 8 && tx0 < TXT_W; r++) {
        u16 y = pen_y + r;
        if ((s16)y < 0) continue;
        if (y >= TXT_H * 8) break;
        u8 lo = g[r * 2], hi = g[r * 2 + 1];
        if (!(lo | hi)) continue;
        if (!cv_has(y >> 3)) break;
        u16 t = (u16)(lo & hi) << 8 >> sh, s = (u16)(lo & ~hi) << 8 >> sh, e = (u16)(hi & ~lo) << 8 >> sh;
        if ((y >> 3) != cur) { cur = y >> 3; base = cv_tile(tx0, cur); }
        u32 *p = base + (y & 7);
        u32 tm = ft_nib[t >> 8], sm = ft_nib[s >> 8], em = ft_nib[e >> 8];
        *p = (*p & ~(tm | sm | em)) | (ink & tm) | (shade & sm) | (grey & em);
        if (two && (u8)(t | s | e)) {
            p += 8;
            tm = ft_nib[(u8)t]; sm = ft_nib[(u8)s]; em = ft_nib[(u8)e];
            *p = (*p & ~(tm | sm | em)) | (ink & tm) | (shade & sm) | (grey & em);
        }
    }
    if (!txt_batch) cv_send(tx0, min(tx0 + 1, TXT_W - 1), ty0, ty1, DMA_QUEUE);
    else if (cv_live) for (u16 ty = ty0; ty <= ty1; ty++) if (cv_has(ty)) cv_dirty |= 1 << (ty - cv_r0);
    return 8;
}
u8 txt_char_w(u8 code) { return txt_small ? 8 : ui_font_width[code]; }

typedef struct {
    u16 nslots, hsize, cells;
    u16 b1, n1, b2;
    u8 rows, w, x0, y0;
    u8 pal;
    u8 raw_r0, raw_r1, raw_c0, raw_c1;
    VDPPlane plane;
    bool claim;
    u16 next, scan;
    bool any;
    u32 *key;
    u16 *ref;
    u16 *part;
    u16 *cell;
    u16 *hash;
    u8 *dirty;
} FtCtx;
#define FT_PAL_BANDS 0xff
static FtCtx *ft;
#define FT_META_SIZE(ns, hs, cells) (sizeof(FtCtx) + (ns) * 6 + (hs) * 2 + (cells) * 7)
#define FT_B_ROWS 9
#define FT_B_WROWS 7
#define FT_B_SIZE FT_META_SIZE(BTL_FT_SLOTS, 256, FT_B_ROWS * TXT_W)
#define FT_B_BYTES FT_B_SIZE
#include "btlanim.h"
_Static_assert(FT_B_SIZE <= BTL_FONT_META, "the battle windows' font tables in btl_spare");
#define FT_PART(code, ink, first, bottom) ((u16)((code) - 0x20) << 8 | ((ink) & 15) << 4 | (first) << 1 | (bottom))
HOT static void ft_vdp(bool on)
{
    extern bool btl_curtain_on;
    if (btl_curtain_on) { if (on) SYS_disableInts(); else SYS_enableInts(); }
}
HOT static u16 ft_tile(u16 slot) { return slot < ft->n1 ? ft->b1 + slot : ft->b2 + slot - ft->n1; }
static u8 ft_raw_cl;
HOT static bool ft_raw(u16 cx, u16 cy)
{
    return cy >= ft->raw_r0 && cy < ft->raw_r1 && cx >= ft->raw_c0 && cx < (cy == ft->raw_r1 - 1 ? ft_raw_cl : ft->raw_c1);
}
static u16 ft_run[32], ft_run_x, ft_run_y, ft_run_n;
static void ft_run_flush(void)
{
    if (!ft_run_n) return;
    ft_vdp(TRUE);
    map_run(ft->plane, ft_run_x, ft_run_y, ft_run, ft_run_n, FALSE);
    ft_vdp(FALSE);
    ft_run_n = 0;
}
HOT static void ft_show(u16 c, u16 cx, u16 cy, bool now)
{
    if ((ft_mask >> cx & 1 && ft->plane != BG_B) || (ft->claim && !(ft->dirty[c] & 2))) return;
    u16 x = ft->x0 + cx, y = ft->y0 + cy, pal = ft->pal == FT_PAL_BANDS ? BAND_PAL(y) : ft->pal;
    if (now) {
        ft_vdp(TRUE);
        VDP_setTileMapXY(ft->plane, TILE_ATTR_FULL(pal, 1, 0, 0, ft_tile(ft->cell[c])), x, y);
        ft_vdp(FALSE);
        return;
    }
    if (ft_run_n && (y != ft_run_y || x != ft_run_x + ft_run_n || ft_run_n == 32)) ft_run_flush();
    if (!ft_run_n) { ft_run_x = x; ft_run_y = y; }
    ft_run[ft_run_n++] = TILE_ATTR_FULL(pal, 1, 0, 0, ft_tile(ft->cell[c]));
}
void ft_rows(u32 *t, const u8 *g, u32 n, u32 ink, u32 shade, u32 grey);
static void ft_draw(u32 *t, u16 part)
{
    if (!part) return;
    const u8 *g = small_glyph((part >> 8) + 0x20);
    u16 first = (part >> 1) & 7;
    if (part & 1) t += first;
    else g += first * 2;
    ft_rows(t, g, 8 - first, fill8((part >> 4) & 15), fill8(UI_SHADOW), fill8(UI_GREY));
}
HOT static u16 ft_h(u16 top, u16 bot)
{
    return (top ^ top >> 7 ^ bot >> 3 ^ bot << 2) & (ft->hsize - 1);
}
static void ft_rehash(void)
{
    memset(ft->hash, 0xff, ft->hsize * 2);
    for (u16 sl = 1; sl < ft->next; sl++) {
        u32 key = ft->key[sl];
        if (!key || !ft->ref[sl]) continue;
        u16 h = ft_h(key >> 16, key);
        while (ft->hash[h] != 0xffff) h = (h + 1) & (ft->hsize - 1);
        ft->hash[h] = sl;
    }
}
void txt_glyph8(u32 *t, u8 code, u8 ink)
{
    for (u16 r = 0; r < 8; r++) t[r] = 0;
    ft_draw(t, FT_PART(code, ink, 0, 0));
}

#include "luts.h"
void ft_letter_tile(const u8 *g, const u16 *tbl);
_Static_assert(UI_TEXT == 2 && UI_SHADOW == 1 && UI_FILL == 10 && UI_GREY == 9, "tools/luts.py lut_ft_row's colours");

HOT static u16 ft_get(u16 top, u16 bot, u16 v)
{
    u16 tk = top | (v & 1), bk = bot ^ (v >> 1);
    u32 key = (u32)tk << 16 | bk;
    if (!key) return 0;
    u16 m = ft->hsize - 1, h0 = ft_h(tk, bk), h = h0;
    for (u16 k = 0; k <= m; k++, h = (h + 1) & m) {
        u16 sl = ft->hash[h];
        if (sl == 0xffff) break;
        if (ft->key[sl] == key) return sl;
    }
    if (ft->hash[h] != 0xffff) { ft_rehash(); for (h = h0; ft->hash[h] != 0xffff; h = (h + 1) & m) {} }
    u16 sl;
    if (ft->next < ft->nslots) sl = ft->next++;
    else {
        for (u16 pass = 0; pass < 2; pass++) {
            for (u16 k = 0; k < ft->nslots; k++) {
                ft->scan = ft->scan + 1 < ft->nslots ? ft->scan + 1 : 1;
                if (!ft->ref[ft->scan] && !(ft->scan < BTL_FT_SLOTS && ft_hold[ft->scan >> 3] >> (ft->scan & 7) & 1)) break;
            }
            if (!ft->ref[ft->scan] && !(ft->scan < BTL_FT_SLOTS && ft_hold[ft->scan >> 3] >> (ft->scan & 7) & 1)) break;
            if (!ft_wait) break;
            ft_apply();
        }
        sl = ft->scan;
        if (ft->ref[sl]) return 0;
    }
    ft->key[sl] = key;
    ft->hash[h] = sl;
    BP_COUNT(BP_GLYPHS);
    u16 ink = (top >> 4) & 15;
    if (!v && !bot && !(top & 15) && (ink == UI_TEXT || ink == UI_GREY)) {
        u16 k = top >> 8;
        const u8 *g = small_glyph(k + 0x20);
        const u16 *tb = lut_ft_row + (ink == UI_GREY ? 256 : 0);
        const u32 *w = ink == UI_TEXT && k < UI_SMALL_GLYPHS && ui_small_white_idx[k] != 0xff
                       ? &ui_small_white[ui_small_white_idx[k] * 8] : NULL;
        ft_vdp(TRUE);
        VDP_setAutoInc(2);
        VDP_SAFE(({ *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR((u32)ft_tile(sl) * 32);
                    if (w) for (u16 r = 0; r < 8; r++) *(vu32 *)VDP_DATA_PORT = w[r];
                    else ft_letter_tile(g, tb); }));
        ft_vdp(FALSE);
        return sl;
    }
    u32 t[8], f = fill8(band_fx[v]);
    for (u16 r = 0; r < 8; r++) t[r] = f;
    ft_draw(t, top);
    ft_draw(t, bot);
    ft_vdp(TRUE);
    VDP_setAutoInc(2);
    VDP_SAFE(({ *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR((u32)ft_tile(sl) * 32);
                for (u16 r = 0; r < 8; r++) *(vu32 *)VDP_DATA_PORT = t[r]; }));
    ft_vdp(FALSE);
    return sl;
}
static void ft_cell_set(u16 cx, u16 cy, u16 top, u16 bot)
{
    if (ft_raw(cx, cy)) return;
    u16 c = mulu_hw(cy, ft->w) + cx;
    ft->part[c * 2] = top;
    ft->part[c * 2 + 1] = bot;
    ft->dirty[c] |= 1;
    ft->any = TRUE;
}
static void ft_apply(void)
{
    if (!ft_wait) return;
    ft_wait = FALSE;
    memset(ft_hold, 0, sizeof(ft_hold));
    u16 c = 0;
    for (u16 cy = 0; cy < ft->rows; cy++)
        for (u16 cx = 0; cx < ft->w; cx++, c++)
            if (ft->dirty[c] & 4) { ft->dirty[c] &= ~4; ft_show(c, cx, cy, FALSE); }
    ft_run_flush();
}
u16 ft_scan(u8 *dirty, const u32 *part, const u16 *cell, const u32 *key, u32 vk, u32 n);
static void ft_commit(void)
{
    if (!ft->any) return;
    ft->any = FALSE;
    u16 c0 = 0;
    const u16 w = ft->w;
    for (u16 cy = 0; cy < ft->rows; cy++, c0 += w) {
        u16 v = ft->pal == FT_PAL_BANDS ? band_fv[BAND(ft->y0 + cy)] : 0;
        const u32 vk = (u32)(v & 1) << 16 | v >> 1;
        for (u16 cx = 0; cx < w; cx++) {
            u16 c = c0 + cx;
            cx += ft_scan(&ft->dirty[c], (const u32 *)&ft->part[c * 2], &ft->cell[c], ft->key, vk, w - cx);
            if (cx >= w) break;
            c = c0 + cx;
            u16 slot = ft_get(ft->part[c * 2], ft->part[c * 2 + 1], v);
            if (ft->cell[c] == slot) continue;
            ft->ref[slot]++;
            u16 old = ft->cell[c];
            ft->ref[old]--;
            ft->cell[c] = slot;
            if (txt_defer) {
                if (!ft->ref[old] && old < BTL_FT_SLOTS) ft_hold[old >> 3] |= 1 << (old & 7);
                ft->dirty[c] |= 4;
                ft_wait = TRUE;
                continue;
            }
            ft_show(c, cx, cy, TRUE);
        }
    }
}
static bool ft_rows_any(const u8 *g, u16 r0, u16 r1)
{
    for (u16 r = r0; r <= r1; r++) if (g[r * 2] | g[r * 2 + 1]) return TRUE;
    return FALSE;
}

static void ft_glyph(u16 x, s16 y, u8 code)
{
    u16 cx = (x + 4) >> 3, ph = y & 7;
    s16 ty = y >> 3;
    if (code == 0x7f || cx >= ft->w) return;
    const u8 *g = small_glyph(code);
    if (ty >= 0 && ty < ft->rows && ft_rows_any(g, 0, 7 - ph)) {
        if (ph) ft_cell_set(cx, ty, ft->part[(mulu_hw(ty, ft->w) + cx) * 2], FT_PART(code, txt_ink, ph, 1));
        else ft_cell_set(cx, ty, FT_PART(code, txt_ink, 0, 0), 0);
    }
    if (ph && ty + 1 >= 0 && ty + 1 < ft->rows && ft_rows_any(g, 8 - ph, 7))
        ft_cell_set(cx, ty + 1, FT_PART(code, txt_ink, 8 - ph, 0), ft->part[(mulu_hw(ty + 1, ft->w) + cx) * 2 + 1]);
}
static void ft_span(u16 part, u16 *a, u16 *b)
{
    u16 first = (part >> 1) & 7;
    if (part & 1) { *a = first; *b = 8; }
    else { *a = 0; *b = 8 - first; }
}
static void ft_fill(u16 x0, u16 y0, u16 x1, u16 y1)
{
    u16 cx0 = (x0 + 3) >> 3, cx1 = min((x1 + 4) >> 3, ft->w), cy1 = min((y1 + 7) >> 3, ft->rows);
    if (!((y0 | y1) & 7) && ft->raw_r1 <= ft->raw_r0) {
        for (u16 cy = y0 >> 3; cy < cy1; cy++) {
            u16 c = mulu_hw(cy, ft->w) + cx0;
            u32 *pp = (u32 *)&ft->part[c * 2];
            for (u16 cx = cx0; cx < cx1; cx++, c++, pp++)
                if (*pp) { *pp = 0; ft->dirty[c] |= 1; ft->any = TRUE; }
        }
        return;
    }
    for (u16 cy = y0 >> 3; cy < cy1; cy++) {
        u16 *pp = &ft->part[(mulu_hw(cy, ft->w) + cx0) * 2];
        for (u16 cx = cx0; cx < cx1; cx++, pp += 2) {
            u16 p0 = pp[0], p1 = pp[1];
            if (!(p0 | p1)) continue;
            u16 a, b;
            if (p0) { ft_span(p0, &a, &b); if (cy * 8 + a < y1 && cy * 8 + b > y0) p0 = 0; }
            if (p1) { ft_span(p1, &a, &b); if (cy * 8 + a < y1 && cy * 8 + b > y0) p1 = 0; }
            if (p0 != pp[0] || p1 != pp[1]) ft_cell_set(cx, cy, p0, p1);
        }
    }
}
static void ft_begin(u8 *meta, const FtCtx *c)
{
    txt_gen++;
    ft_vdp(TRUE);
    DMA_flushQueue();
    ft_vdp(FALSE);
    ft = (FtCtx *)meta;
    memset(meta, 0, FT_META_SIZE(c->nslots, c->hsize, c->cells));
    *ft = *c;
    ft->key = (u32 *)(meta + sizeof(FtCtx));
    ft->ref = (u16 *)(ft->key + c->nslots);
    ft->part = ft->ref + c->nslots;
    ft->cell = ft->part + c->cells * 2;
    ft->hash = ft->cell + c->cells;
    ft->dirty = (u8 *)(ft->hash + c->hsize);
    memset(ft->hash, 0xff, c->hsize * 2);
    ft->ref[0] = c->cells;
    ft->next = 1;
    u32 t[8], f = fill8(UI_FILL);
    for (u16 r = 0; r < 8; r++) t[r] = f;
    ft_vdp(TRUE);
    VDP_loadTileData(t, ft_tile(0), 1, CPU);
    ft_vdp(FALSE);
    if (c->pal == FT_PAL_BANDS)
        for (u16 cy = 0; cy < ft->rows; cy++) {
            u16 v = band_fv[BAND(ft->y0 + cy)];
            if (!v) continue;
            u16 sl = ft_get(0, 0, v);
            for (u16 cx = 0; cx < ft->w; cx++) {
                if (ft_raw(cx, cy)) continue;
                ft->cell[mulu_hw(cy, ft->w) + cx] = sl;
                ft->ref[sl]++; ft->ref[0]--;
            }
        }
    txt_tiles = TRUE;
    txt_dirty = 0;
    if (!c->claim && c->raw_r1 <= c->raw_r0 && c->pal != FT_PAL_BANDS && (c->plane == BG_B || !ft_mask)) {
        ft_vdp(TRUE);
        VDP_fillTileMapRect(c->plane, TILE_ATTR_FULL(c->pal, 1, 0, 0, ft_tile(0)), c->x0, c->y0, c->w, c->rows);
        ft_vdp(FALSE);
    } else if (!c->claim)
        for (u16 cy = 0; cy < ft->rows; cy++)
            for (u16 cx = 0; cx < ft->w; cx++) if (!ft_raw(cx, cy)) ft_show(mulu_hw(cy, ft->w) + cx, cx, cy, FALSE);
    ft_run_flush();
}

#define FT_M_SLOTS (TXT_TILES + MAGITEK_TILES)
#define FT_M_SIZE FT_META_SIZE(FT_M_SLOTS, 512, 26 * MENU_TW)
_Static_assert(FT_M_SIZE + MENU_OV_MAX <= MENU_META_SIZE, "the menu's tables in its scratch, then menu.c MenuOv");
void txt_tiles_begin_menu(u8 *meta, u16 t_bm, u8 r0, u8 r1, u8 c0, u8 c1, u8 cl)
{
    txt_defer = FALSE; ft_wait = FALSE; memset(ft_hold, 0, sizeof(ft_hold));
    FtCtx c = { .nslots = FT_M_SLOTS, .hsize = 512, .cells = 26 * MENU_TW, .b1 = T_TEXT, .n1 = TXT_TILES,
                .b2 = T_MAGITEK, .rows = 26, .w = MENU_TW, .x0 = 2, .y0 = 1, .pal = FT_PAL_BANDS, .plane = WINDOW,
                .raw_r0 = r0, .raw_r1 = r1, .raw_c0 = c0, .raw_c1 = c1, .claim = TRUE };
    ft_raw_cl = cl;
    ft_mask = 0;
    ft_begin(meta, &c);
}
HOT void txt_tiles_row(u16 *out, u16 cx, u16 cy, u16 n, u16 t_bm, u16 attr)
{
    if (!txt_tiles) {
        u16 t = t_bm + cy * TXT_W;
        for (; n; n--, cx++) *out++ = attr | (t + (cx >= MENU_DX ? cx - MENU_DX : 0));
        return;
    }
    u16 c = cy * MENU_TW + cx;
    const u16 *cell = ft->cell + c;
    u8 *dirty = ft->dirty + c;
    bool rawrow = cy >= ft->raw_r0 && cy < ft->raw_r1;
    u16 rc0 = ft->raw_c0, rc1 = cy == ft->raw_r1 - 1 ? ft_raw_cl : ft->raw_c1;
    u16 rt = t_bm + cy * TXT_W - rc0;
    u16 b1 = ft->b1, n1 = ft->n1, b2 = ft->b2 - n1;
    for (; n; n--, cx++, cell++, dirty++) {
        if (rawrow && cx >= rc0 && cx < rc1) *out++ = attr | (u16)(rt + cx);
        else {
            u16 sl = *cell;
            *dirty |= 2;
            *out++ = attr | (u16)(sl < n1 ? b1 + sl : b2 + sl);
        }
    }
}
#define BTL_TXT_B 32
static bool ft_win_held;
static void ft_win_open(u32 cols)
{
    if (!txt_tiles || ft->plane != BG_B || ft_win_held) return;
    for (u16 c = 0; c < TXT_W; ) {
        if (!(cols >> c & 1)) { c++; continue; }
        u16 e = c;
        while (e < TXT_W && (cols >> e & 1)) e++;
        for (u16 r = 0; r < FT_B_WROWS; r++) VDP_fillTileMapRect(WINDOW, 0, txt_x0 + c, ft->y0 + r, e - c, 1);
        c = e;
    }
}
void txt_tiles_hold(bool on)
{
    if (!on && !ft_win_held) return;
    ft_win_held = on;
    if (!on) ft_win_open(~ft_mask);
}
const u16 txt_tiles_battle_bytes = FT_B_BYTES;
void txt_tiles_begin(u8 *meta)
{
    txt_defer = TRUE; ft_wait = FALSE; memset(ft_hold, 0, sizeof(ft_hold));
    txt_x0 = BTL_TXT_X;
    cv_live = FALSE;
    _Static_assert(BTL_FT_SLOTS >= 4 * TXT_W + 1 && T_BTL_RES + 96 == T_TEXT + TXT_TILES, "the battle text area");
    FtCtx c = { .nslots = BTL_FT_SLOTS, .hsize = 256, .cells = FT_B_ROWS * TXT_W, .b1 = T_TEXT, .n1 = BTL_FT_SLOTS,
                .rows = FT_B_ROWS, .w = TXT_W, .x0 = txt_x0 + BTL_TXT_B, .y0 = win_y0 + 1, .pal = ui_pal, .plane = BG_B };
    ft_begin(meta, &c);
    if (ft_win_held)
        VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(ui_pal, 1, 0, 0, T_UI), txt_x0, win_y0 + 1, TXT_W, FT_B_WROWS);
    ft_win_open(~ft_mask);
}
static void win_text_cells(bool text)
{
    for (u16 a = 0; a < TXT_W; ) {
        if (ft_mask >> a & 1) { a++; continue; }
        u16 b = a + 1;
        while (b < TXT_W && !(ft_mask >> b & 1)) b++;
        ft_vdp(TRUE);
        if (!text) VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(ui_pal, 1, 0, 0, T_UI), txt_x0 + a, win_y0 + 1, b - a, FT_B_WROWS);
        else for (u16 ty = 0; ty < FT_B_WROWS; ty++)
            VDP_SAFE(VDP_fillTileMapRectInc(WINDOW, TILE_ATTR_FULL(ui_pal, 1, 0, 0, T_TEXT + ty * TXT_W + a), txt_x0 + a,
                                            win_y0 + 1 + ty, b - a, 1));
        ft_vdp(FALSE);
        a = b;
    }
}
void txt_tiles_end(void)
{
    txt_defer = FALSE; ft_wait = FALSE; memset(ft_hold, 0, sizeof(ft_hold));
    if (!txt_tiles) return;
    txt_tiles = FALSE;
    cv_live = TRUE;
    win_text_cells(TRUE);
}
void txt_tiles_end_blank(void)
{
    txt_defer = FALSE; ft_wait = FALSE; memset(ft_hold, 0, sizeof(ft_hold));
    if (!txt_tiles) return;
    txt_tiles = FALSE;
    cv_live = TRUE;
    win_text_cells(FALSE);
}
void txt_tiles_show(void)
{
    win_text_cells(TRUE);
}
bool txt_pending(void) { return (cv_live && cv_dirty) || cv_queued(); }
void txt_tiles_mask(u32 m)
{
    u32 back = ft_mask & ~m;
    ft_mask = m;
    if (!txt_tiles || !back) return;
    if (ft->plane == BG_B) {
        ft_win_open(back);
        return;
    }
    for (u16 cy = 0; cy < ft->rows; cy++)
        for (u16 cx = 0; cx < ft->w; cx++) if (back >> cx & 1) ft_show(mulu_hw(cy, ft->w) + cx, cx, cy, FALSE);
    ft_run_flush();
}
void (*txt_hook)(u16 x, u8 code);
static void txt_code(u8 code)
{
    if (code < 0x20) return;
    if (code == 0xff) code = 0x7f;
    if (txt_hook) { txt_hook(pen_x, code); pen_x += 8; return; }
    if (txt_tiles && txt_small) { ft_glyph(pen_x, pen_y, code); pen_x += 8; }
    else pen_x += txt_small ? glyph_small(code) : glyph(code);
}
u32 ft_letters(const u8 *s, u32 n, u32 *part, u8 *dirty, s32 left, u32 ink, u32 ph, u32 w, u32 rows);
static bool ft_text(u16 x, s16 y, const u8 *s, u16 n)
{
    s16 ty = y >> 3;
    if (ft->raw_r1 > ft->raw_r0 && ty < ft->raw_r1 && ty + 1 >= ft->raw_r0) return FALSE;
    u16 cx = (x + 4) >> 3;
    s16 c = (s16)mulu_hw((u16)ty, ft->w) + (s16)cx;
    u16 in = (ty >= 0 && ty < ft->rows) | (ty >= -1 && ty + 1 < ft->rows) << 1;
    u32 k = ft_letters(s, n, (u32 *)ft->part + c, ft->dirty + c, (s16)(ft->w - cx), (txt_ink & 15) << 4, y & 7, ft->w, in);
    pen_x = x + (u16)k * 8;
    pen_y = y;
    if (in) ft->any = TRUE;
    return TRUE;
}
  __attribute__((noclone)) u16 txt_draw(u16 x, u16 y, const u8 *s, u16 n)
{
    txt_gen++;
    if (txt_tiles && txt_small && !txt_hook && ft_text(x, y, s, n)) return pen_x;
    txt_batch = TRUE;
    pen_x = x;
    pen_y = y;
    for (u16 i = 0; i < n && s[i]; i++) txt_code(s[i]);
    txt_batch = FALSE;
    return pen_x;
}
u16 txt_draw_ascii(u16 x, u16 y, const char *s)
{
    u8 buf[32];
    u16 n = 0;
    for (; *s && n < 31; s++) buf[n++] = ascii_ff6(*s);
    buf[n] = 0;
    return txt_draw(x, y, buf, n);
}
u16 txt_draw_packed(u16 x, u16 y, const u8 *s, u16 n)
{
    txt_gen++;
    pen_x = x; pen_y = y;
    TextPack r;
    text_pack_init(&r, s, FALSE);
    if (txt_tiles && txt_small && !txt_hook) {
        u8 buf[32];
        for (u16 k; n; n -= k) {
            for (k = 0; k < min(n, 32); k++) if (!(buf[k] = text_pack_next(&r))) break;
            txt_draw(pen_x, y, buf, k);
            if (k < 32) break;
        }
        return pen_x;
    }
    txt_batch = TRUE;
    for (u16 i = 0; i < n; i++) {
        u8 c = text_pack_next(&r);
        if (!c) break;
        txt_code(c);
    }
    txt_batch = FALSE;
    return pen_x;
}
void txt_rows_to_vram(u16 r0, u16 n, u16 tile)
{
    cv_at(r0, r0 + n - 1);
    VDP_loadTileData(cv_tile(0, r0), tile, n * TXT_W, DMA);
}
HOT void txt_draw_num(u16 x_right, u16 y, u16 v)
{
    u8 buf[6];
    u16 n = 0, w = 0;
    do {
        u32 qr = v;
        __asm__ ("divu.w #10,%0" : "+d" (qr) : : "cc");
        buf[n++] = 0x54 + (qr >> 16);
        v = (u16)qr;
    } while (v && n < 5);
    u8 rev[6];
    for (u16 i = 0; i < n; i++) { rev[i] = buf[n - 1 - i]; w += txt_char_w(rev[i]); }
    txt_draw(x_right - w, y, rev, n);
}
  __attribute__((noinline)) void txt_flush(u16 r0, u16 r1)
{
    if (txt_tiles) { ft_commit(); return; }
    for (u16 r = r0; r <= min(r1, TXT_H - 1); r++) if (cv_has(r)) cv_dirty |= 1 << (r - cv_r0);
}
void txt_vbl(void) { if (txt_tiles && txt_defer) { ft_commit(); ft_apply(); } }
u8 txt_rows_max = 3;
void txt_update(void)
{
    if (txt_tiles) { ft_commit(); return; }
    if (!cv_live) return;
    for (u16 k = 0, n = 0; k < CV_ROWS && n < txt_rows_max; k++)
        if (cv_dirty >> k & 1) { cv_send(0, TXT_W - 1, cv_r0 + k, cv_r0 + k, DMA_QUEUE); cv_dirty &= ~(1 << k); n++; }
}
void dlg_open_id(u16 n, u16 flags)
{
    pal_unmod(ui_pal * 16 + UI_SHADOW, 1);
    pal_unmod(ui_pal * 16 + UI_TEXT, 1);
    if (n == 0xffff) { dlg_open_text(game_texts[flags], 0); return; }
    const u8 *ptrs = &ff6_event[FF6_DLG_PTRS];
    u16 bank_inc = ff6_event[FF6_DLG_BANK_INC] | (ff6_event[FF6_DLG_BANK_INC + 1] << 8);
    const u8 *text = &ff6_dlg[ptrs[n * 2] | (ptrs[n * 2 + 1] << 8)];
    if (n >= bank_inc) text += 0x10000;
    dlg_open_text(text, flags);
}
void dlg_close(void)
{
    hud_set(0, 0);
    if (!dlg_text_only) VDP_setWindowOnTop(0);
    dlg_text_only = FALSE;
    dlg_vram_rows = 0;
    dlg_state = DLG_CLOSED;
}
u16 dlg_sprites(u16 n)
{
    if (dlg_state == DLG_CLOSED || !dlg_text_only) return n;
    s16 y0 = win_y0 * 8 + 8;

    for (u16 s = 0, col = 0, y = y0; s < 14 && n < 64; s++) {
        if (txt_spr_w[s]) {
            VDP_setSpriteFull(n, TXT_SPR_X + col * 32, y, SPRITE_SIZE(txt_spr_w[s], 4),
                              TILE_ATTR_FULL(ui_pal, 1, 0, 0, T_TEXT + s * 16), n + 1);
            n++;
        }
        if (++col == 7) { col = 0; y += 32; }
    }
    return n;
}
static void draw_choice_cursor(u16 i, bool on)
{
    static const u8 gfx[12] = { 0x20, 0x30, 0x38, 0x3c, 0x3e, 0x3f, 0x3e, 0x3c, 0x38, 0x30, 0x20, 0x00 };
    u16 x0 = choice_x[i], y0 = choice_y[i];
    if (cv_queued()) DMA_flushQueue();
    VDP_waitDMACompletion();
    bool vl = hud_on;
    u16 vsr = vl ? vdp_lock() : 0;
    for (u16 ty = y0 >> 3; ty <= min((y0 + 11) >> 3, TXT_H - 1); ty++)
        for (u16 tx = x0 >> 3; tx <= min((x0 + 7) >> 3, TXT_W - 1); tx++) {
            u32 t[8], addr = (u32)(T_TEXT + vram_index(tx, ty)) * 32;
            VDP_setAutoInc(2);
            *(vu32 *)VDP_CTRL_PORT = VDP_READ_VRAM_ADDR(addr);
            for (u16 r = 0; r < 8; r++) t[r] = *(vu32 *)VDP_DATA_PORT;
            for (u16 r = 0; r < 8; r++) {
                s16 gy = ty * 8 + r - y0;
                if (gy < 0 || gy >= 12) continue;
                for (u16 px = 0; px < 8; px++) {
                    s16 gx = tx * 8 + px - x0;
                    if (gx < 0 || gx >= 8) continue;
                    u8 c = dlg_text_only ? 0 : UI_FILL;
                    if (on && (gfx[gy] & (0x80 >> gx))) c = UI_TEXT;
                    else if (on && ((gfx[gy] >> 1) & (0x80 >> gx))) c = UI_SHADOW;
                    u16 sh = (7 - px) * 4;
                    t[r] = (t[r] & ~(0xful << sh)) | ((u32)c << sh);
                }
            }
            *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR(addr);
            for (u16 r = 0; r < 8; r++) *(vu32 *)VDP_DATA_PORT = t[r];
            if (cv_has(ty)) memcpy(cv_tile(tx, ty), t, 32);
        }
    if (vl) vdp_unlock(vsr);
}
volatile u8 dlg_autoplay DBG_RAM;
void dlg_update(u16 pressed)
{
    if (dlg_state == DLG_CLOSED) return;
    if (dlg_state == DLG_OPENING) {
        if (++win_step < 5) { win_anim(win_step * 2); cv_pend_fill(2); return; }
        if (cv_pend) { cv_pend_fill(TXT_H); DMA_flushQueue(); }
        win_frame(win_y0, WIN_ROWS);
        if (win_y0) VDP_setWindowOnBottom(WIN_ROWS); else VDP_setWindowOnTop(WIN_ROWS);
        dlg_state = DLG_TYPING;
        return;
    }
    if (dlg_state == DLG_CLOSING) {
        if (win_step) { win_anim(--win_step * 2); return; }
        dlg_close();
        return;
    }
    if (text_map_pending && vtimer != text_map_vt) map_text_cells();
    if (dlg_state == DLG_ERASE) {
        if (erase_n) {
            if (erase_n <= TXT_H) {
                u16 r = TXT_H - erase_n;
                if (dlg_text_only && cv_queued()) DMA_flushQueue();
                cv_vram_fill(r);
                if (cv_has(r)) { u32 *c = cv_tile(0, r), f = cv_fill() * 0x11111111u; for (u16 i = 0; i < TXT_W * 8; i++) c[i] = f; }
            }
            erase_n--;
            return;
        }
        choice_on = FALSE;
        if (!erase_close) nchoice = choice_sel = 0;
        if (!erase_close) { dlg_clear(CLR_DONE); dlg_state = DLG_TYPING; }
        else if (dlg_text_only) dlg_close();
        else { win_step = 5; dlg_state = DLG_CLOSING; }
        return;
    }
    if (dlg_timer) { dlg_timer--; return; }
    if (tab_n) { tab_n--; pen_x += ui_font_width[0x7f]; return; }
    if ((dlg_state == DLG_WAIT_CLOSE || dlg_state == DLG_TIMED || dlg_state == DLG_WAIT_PAGE || dlg_state == DLG_WAIT_KEY)
        && nchoice > 1) {
        if (!choice_on) { draw_choice_cursor(choice_sel, TRUE); choice_on = TRUE; }
        u8 sel = choice_sel;
        if ((pressed & (BUTTON_UP | BUTTON_LEFT)) && sel > 0) sel--;
        if ((pressed & (BUTTON_DOWN | BUTTON_RIGHT)) && sel + 1 < nchoice) sel++;
        if (sel != choice_sel) {
            draw_choice_cursor(choice_sel, FALSE);
            choice_sel = sel;
            draw_choice_cursor(choice_sel, TRUE);
        }
    }
    if (DBGV(dlg_autoplay)) {
        static u8 wait_t;
        bool waiting = dlg_state == DLG_WAIT_PAGE || dlg_state == DLG_WAIT_CLOSE || dlg_state == DLG_TIMED;
        wait_t = waiting ? wait_t + 1 : 0;
        if (wait_t == (DBGV(dlg_autoplay) == 2 ? 2 : 8)) { pressed |= BTN_CONFIRM; wait_t = 0; }
    }
    if (key_auto && !--key_auto && (dlg_state == DLG_WAIT_PAGE || dlg_state == DLG_WAIT_CLOSE)) {
        pressed |= BTN_CONFIRM;
    }
    if (dlg_state == DLG_TIMED) {
        if ((pressed & BTN_CONFIRM) || !--key_timer) dlg_state = DLG_TYPING;
        return;
    }
    if (dlg_state != DLG_TYPING) {
        if (!(pressed & BTN_CONFIRM)) return;
        if (dlg_state == DLG_WAIT_CLOSE || dlg_state == DLG_WAIT_PAGE) {
            erase_close = dlg_state == DLG_WAIT_CLOSE;
            erase_n = 9;
            dlg_state = DLG_ERASE;
            return;
        }
        dlg_state = DLG_TYPING;
    }
    u8 c = tr_peek(&rd);
    if (c < 0x20) {
        tr_next(&rd);
        switch (c) {
        case 0x00:
            dlg_state = DLG_WAIT_CLOSE;
            if (nchoice > 1 && !choice_on) { draw_choice_cursor(choice_sel, TRUE); choice_on = TRUE; }
            break;
        case 0x01: if (!newline()) dlg_state = DLG_WAIT_PAGE; break;
        case 0x10: dlg_timer = 60; break;
        case 0x11: dlg_timer = tr_arg(&rd) * 15; break;
        case 0x12: key_auto = 2; break;
        case 0x13: dlg_state = DLG_WAIT_PAGE; break;
        case 0x14: tab_n = tr_arg(&rd); break;
        case 0x15:
            if (nchoice < MAX_CHOICE) { choice_x[nchoice] = ((pen_x - TEXT_X0) & ~15) + TEXT_X0; choice_y[nchoice++] = pen_y; }
            pen_x += ui_font_width[0xff];
            break;
        case 0x16: key_timer = tr_arg(&rd) * 15; if (key_timer) dlg_state = DLG_TIMED; break;
        default: break;
        }
        return;
    }
    if (c == 0x7f && dlg_line_start && dlg_wrapped) { tr_next(&rd); return; }
    if (c != 0x7f) dlg_wrapped = FALSE;
    if (c != 0x7f && (dlg_line_start || dlg_prev == 0x7f) && pen_x > TEXT_X0 &&
        pen_x + word_width(rd) > TXT_W * 8 - 2) {
        dlg_wrapped = TRUE;
        if (!newline()) dlg_state = DLG_WAIT_PAGE;
        return;
    }
    tr_next(&rd);
    dlg_prev = c;
    dlg_line_start = FALSE;
    pen_x += glyph(c);
    if (DBG) dbg_dlg_chars++;
}
COLD_OS void show_title(const u8 *text)
{
    dlg_text_only = FALSE;
    dlg_clear(CLR_NOW);
    u16 w = 0;
    TextPack r;
    text_pack_init(&r, text, FALSE);
    for (u8 c = text_pack_next(&r); c; c = text_pack_next(&r)) w += ui_font_width[c];
    pen_x = (TXT_W * 8 - w) / 2 + 8 * (2 - txt_x0);
    pen_y = 3;
    text_pack_init(&r, text, FALSE);
    for (u8 c = text_pack_next(&r); c; c = text_pack_next(&r)) pen_x += glyph(c);
    win_y0 = 0;
    win_frame(0, 4);
    VDP_setWindowOnTop(4);
    dlg_vram_rows = 4;
    title_timer = 100;
}
void update_title(void)
{
    if (text_map_pending && dlg_state == DLG_CLOSED && vtimer != text_map_vt) map_text_cells();
    if (title_timer && !--title_timer && dlg_state == DLG_CLOSED) { VDP_setWindowOnTop(0); dlg_vram_rows = 0; hud_set(0, 0); }
}
void close_title(void)
{
    if (title_timer) {
        title_timer = 0;
        if (dlg_state == DLG_CLOSED) { VDP_setWindowOnTop(0); dlg_vram_rows = 0; hud_set(0, 0); }
    }
}
void dlg_init(void)
{
    hud_clear();
    txt_tiles = FALSE;
    txt_x0 = TXT_X;
    VDP_loadTileData(ui_win_tiles, T_UI, UI_WIN_NTILES, DMA);
    VDP_setWindowOnTop(0);
    dlg_state = DLG_CLOSED;
    dlg_text_only = FALSE;
    dlg_vram_rows = 0;
    title_timer = 0;
}
