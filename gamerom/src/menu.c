#include "game.h"
#include "mdplus.h"
#include "songs.h"
#include "textpack.h"
#include "battle_data.h"
#include "menu_data.h"
static void menu_time(u16 *tm);
extern u8 battle_11e4;
extern u8 known_rage[32];

#define MOS_RUNS 32
#define SHOP_MAXC 14
typedef struct {
    u16 mos_run[MOS_RUNS][2];
    TextPack desc_rd;
    u16 shop_price[8];
    u8 rare_list[20];
    u8 shop_roster[SHOP_MAXC];
    u8 shop_items[8];
    u8 char_pos[8];
    u8 skill_ink[7];
    u8 mag_known[7];
    s16 sti_xy[4][2];
    u8 sti_bits[4];
    u8 sti_n;
    struct {
        u8 list[28];
        u16 forced;
        u8 n;
        u8 area;
        u8 held, hx, hy;
        u8 shown;
        u8 err;
        u8 p3[2];
        u8 sx, sy, sarea;
    } pty;
    u8 head_of[NUM_CHARS];
} MenuOv;
#define MENU_OV ((MenuOv *)((u8 *)&mode_ram + sizeof(ModeRAM) - sizeof(MenuOv)))
_Static_assert(sizeof(MenuOv) <= MENU_OV_MAX, "MenuOv: game.h MENU_OV_MAX");
_Static_assert(sizeof(ModeRAM) == 26624 && sizeof(MenuOv) == 312 && __builtin_offsetof(MenuOv, shop_items) == 202,
               "walk.py SHOP_ITEMS reads MenuOv.shop_items");
#define mos_run (MENU_OV->mos_run)
#define desc_rd (MENU_OV->desc_rd)
#define shop_price (MENU_OV->shop_price)
#define rare_list (MENU_OV->rare_list)
#define shop_roster (MENU_OV->shop_roster)
#define head_of (MENU_OV->head_of)
#define shop_items (MENU_OV->shop_items)
#define char_pos (MENU_OV->char_pos)
#define skill_ink (MENU_OV->skill_ink)
#define mag_known (MENU_OV->mag_known)
#define sti_xy (MENU_OV->sti_xy)
#define sti_bits (MENU_OV->sti_bits)
#define sti_n (MENU_OV->sti_n)
#define PTY (MENU_OV->pty)

bool menu_tent;
static void menu_invalid(void);
static bool save_ok(void);

#define BM_X 2
#define BM_Y 1
#define BM_H 26
#define T_BM T_MAP
#define LST_BM_ROWS 12
#define LST_W 26
#define T_HAND T_BM
#define T_ARROW (T_HAND + 5)
#define T_SOLID (T_HAND + 13)
#define HAND4_SPR 19
static u8 spr_n = HAND4_SPR + 1;
static u16 pad_prev, pad_new, pad_rep;
#define INK_GREY UI_GREY
#define INK_TEAL 11
#define INK_GRAY UI_GREY
static const u16 band_fill[2][4] = { { 0xE22, 0xC22, 0xA22, 0x822 },
                                     { 0x866, 0x844, 0x822, 0x622 } };
#define T_WIN_ALT (T_OBJ + NUM_OBJ_SLOTS * 6 - 2 * UI_WIN_NTILES)
#define BAND_T(y) (band_fv[BAND(y)] ? T_WIN_ALT + (band_fv[BAND(y)] - 1) * UI_WIN_NTILES : T_UI)
#define W(t, y) TILE_ATTR_FULL(BAND_PAL(y), 1, 0, 0, BAND_T(y) + (t))
bool menu_compact;
static u8 menu_layout;
u8 band_pal[4] = { 0, 1, 2, 3 }, band_fv[4];
const u8 band_fx[3] = { UI_FILL, 3, 4 };
static u16 win_pal[16];
#define UI_SPR (menu_compact ? PAL0 : PAL3)

static u8 mx;
static void menu_spr(u16 i, s16 x, s16 y, u8 sz, u16 a, u8 link)
{
    VDP_setSpriteFull(i, x > -16 ? x + mx * 8 : x, y, sz, a, link);
}
#undef VDP_setSpriteFull
#define VDP_setSpriteFull menu_spr
static void win_span(u16 x, u16 w, u16 *l, u16 *r)
{
    *l = x <= 1 ? x : x + mx;
    *r = x + w - 1 >= 30 ? x + w - 1 + 2 * mx : x + w - 1 + mx;
    if (*r > 31 + 2 * mx) *r = 31 + 2 * mx;
}
extern u8 treasure_bits[64];
u8 field_party_z(void);
static u8 slot_ch[4];
static void find_party(void)
{
    for (u16 slot = 0; slot < 4; slot++) {
        slot_ch[slot] = 0xff;
        for (u16 c = 0; c < 16; c++)
            if ((char_flags[c] & 7) == cur_party && (char_flags[c] & 0x40) && ((char_flags[c] >> 3) & 3) == slot)
                slot_ch[slot] = c;
    }
}
static s16 band_y;
static u16 clip_x;
static s16 clip_y0, clip_y1 = 64;
static struct {
    bool on;
    u8 cell0, rows, top;
    u8 w, sx;
    u16 ring;
    void (*row)(u16 k, s16 y);
} lst;
static u16 desc_t0 = T_BM;
static void put_codes(u16 x, s16 y, const u8 *s, u16 n)
{
    s16 cy = y - band_y;
    if (cy <= clip_y0 - 12 || cy >= clip_y1 || x < clip_x) return;
    txt_draw(x, (u16)cy, s, n);
}
static void put_packed(u16 x, s16 y, const u8 *s, u16 n)
{
    s16 cy = y - band_y;
    if (cy <= clip_y0 - 12 || cy >= clip_y1 || x < clip_x) return;
    txt_draw_packed(x, (u16)cy, s, n);
}
static void put(u16 x, s16 y, const char *s)
{
    s16 cy = y - band_y;
    if (cy <= clip_y0 - 12 || cy >= clip_y1 || x < clip_x) return;
    txt_draw_ascii(x, (u16)cy, s);
}
static u16 px_dx = MENU_DX * 8;
#define PX(col) (((col) - BM_X) * 8 + px_dx)
#define PY(row) (((row) - BM_Y) * 8)

enum { SCROLL_NONE, SCROLL_MAIN, SCROLL_BG1, SCROLL_STATUS, SCROLL_EQUIP, SCROLL_ITEM, SCROLL_CONFIG, SCROLL_SKILLS,
       SCROLL_MTARGET, SCROLL_SHOP, SCROLL_PARTY };
static u8 scroll_mode;
static s16 layer_y(u8 layer, s16 src)
{
    if (scroll_mode == SCROLL_NONE) return src;
    if (scroll_mode == SCROLL_CONFIG)
        return layer >= ML_BG2A && layer < ML_BG3A ? src : src + 5 - 8;
    if (scroll_mode == SCROLL_MTARGET)
        return layer >= ML_BG2A && layer < ML_BG3A ? src : src - 2;
    if (scroll_mode == SCROLL_PARTY) {
        if (layer >= ML_BG2A) return src;
        static const u8 bg1[][2] = { {32, 2}, {8, 0}, {11, 4}, {12, 8}, {12, 12}, {120, 16} };
        s16 line = 0;
        for (u16 k = 0; k < sizeof(bg1) / 2; k++) {
            s16 l = src - bg1[k][1];
            if (l >= line && l < line + bg1[k][0]) return l;
            line += bg1[k][0];
        }
        return src;
    }
    if (scroll_mode == SCROLL_SKILLS) {
        if (layer >= ML_BG3A) return src - 2;
        if (layer >= ML_BG2A) return src;
        static const u8 bg1[][2] = { {63, 0}, {12, 4}, {12, 8}, {10, 12}, {1, 12}, {13, 8} };
        s16 line = 0;
        for (u16 k = 0; k < sizeof(bg1) / 2; k++) {
            s16 l = src - bg1[k][1];
            if (l >= line && l < line + bg1[k][0]) return l;
            line += bg1[k][0];
        }
        return src;
    }
    if (layer < ML_BG2A) return src - 2;
    if (layer < ML_BG3A || scroll_mode == SCROLL_BG1) return src;
    static const u8 main_hdma[][2] = { {15, 0}, {15, 3}, {15, 4}, {15, 5}, {15, 6}, {15, 7}, {15, 8}, {15, 9}, {7, 8}, {8, 0}, {8, 0}, {24, 0} };
    static const u8 status_hdma[][2] = { {39, 0}, {12, 4}, {12, 8}, {12, 12}, {12, 16}, {12, 20}, {12, 24}, {12, 28}, {12, 32},
                                         {12, 36}, {12, 40}, {12, 44}, {12, 48}, {12, 52}, {12, 56}, {12, 60} };
    static const u8 equip_hdma[][2] = { {15, 0}, {12, 4}, {12, 8}, {12, 12}, {12, 16}, {12, 20}, {12, 24}, {12, 28}, {12, 32},
                                        {12, 36}, {12, 40}, {12, 44}, {12, 48}, {12, 52}, {12, 56}, {12, 60}, {12, 64} };
    static const u8 item_hdma[][2] = { {47, 0}, {12, 4}, {12, 8}, {12, 12}, {12, 16}, {12, 20}, {12, 24}, {12, 28}, {12, 32},
                                       {12, 36}, {12, 40}, {12, 44}, {12, 48}, {12, 52}, {12, 56}, {12, 60} };
    static const u8 shop_hdma[][2] = { {47, 4}, {12, 4}, {12, 8}, {12, 12}, {12, 16}, {12, 20}, {12, 24}, {12, 28}, {12, 32},
                                       {12, 36}, {12, 40}, {12, 44}, {12, 48}, {12, 52}, {12, 56}, {12, 60} };
    const u8 (*hdma)[2] = scroll_mode == SCROLL_STATUS ? status_hdma : scroll_mode == SCROLL_EQUIP ? equip_hdma :
                          scroll_mode == SCROLL_ITEM ? item_hdma : scroll_mode == SCROLL_SHOP ? shop_hdma : main_hdma;
    u16 n = scroll_mode == SCROLL_STATUS ? sizeof(status_hdma) / 2 : scroll_mode == SCROLL_EQUIP ? sizeof(equip_hdma) / 2 :
            scroll_mode == SCROLL_ITEM ? sizeof(item_hdma) / 2 : scroll_mode == SCROLL_SHOP ? sizeof(shop_hdma) / 2 :
            sizeof(main_hdma) / 2;
    s16 line = 0;
    for (u16 k = 0; k < n; k++) {
        s16 l = src - hdma[k][1];
        if (l >= line && l < line + hdma[k][0]) return l;
        line += hdma[k][0];
    }
    return src;
}

#define LAYER_ROW(layer, row) ((row) * 8 + (((layer) & 2) ? 256 : 0))
static s16 bg1_dx;

#define TGT_DX (MENU_WIDE ? 24 : 0)
#define TGT_LDX (MENU_WIDE ? 8 : 0)
#define TGT_PDX (MENU_WIDE ? 8 : 0)
#define TGT_WDX (TGT_DX - TGT_PDX)
#define TGT_W(w) (MENU_WIDE ? (w) + 2 : (w))
static void mtext_row(const u8 *t, u8 row)
{
    put_packed(PX(t[1]) + (t[0] < ML_BG2A ? bg1_dx : 0), layer_y(t[0], LAYER_ROW(t[0], row)) - BM_Y * 8, t + 3, 32);
}
static void mtext(const u8 *t) { mtext_row(t, t[2]); }
#define TITLE_DX(dx) (MENU_WIDE ? (dx) : 0)
#define NAME_DX (MENU_WIDE ? 24 : 0)
#define NAME_ROWS 4
#define SHOP_DX (MENU_WIDE ? 16 : 0)
#define SKILL_DX (MENU_WIDE ? 16 : 0)
#define SHOP_OPT_DX (MENU_WIDE ? 16 : 0)
#define SHOP_QTY_DX (MENU_WIDE ? 16 : 0)
#define PTY_DX (MENU_WIDE ? 20 : 0)
#define EQ_POR_DX (MENU_WIDE ? 32 : 0)
#define EQ_NAME_DX (MENU_WIDE ? 40 : 0)
#define EQ_NAME_DY (MENU_WIDE ? 4 : 0)
static void mtext_dx(const u8 *t, s16 dx)
{
    put_packed(PX(t[1]) + dx + (t[0] < ML_BG2A ? bg1_dx : 0), layer_y(t[0], LAYER_ROW(t[0], t[2])) - BM_Y * 8, t + 3, 32);
}
static void mtext_at(const u8 *t, u8 col, const u8 *codes)
{
    put_packed(PX(col) + (t[0] < ML_BG2A ? bg1_dx : 0), layer_y(t[0], LAYER_ROW(t[0], t[2])) - BM_Y * 8, codes, 32);
}
static const u8 *eq_opt_pos(void)
{
    static u8 p[MP_EquipOptionCursorPos_N * 2];
    memcpy(p, MP_EquipOptionCursorPos, sizeof(p));
    if (MENU_WIDE) p[6] += 8;
    return p;
}
static void num_at_x(u16 x, s16 y, u32 v, u16 n, bool zeroes)
{
    u8 buf[8];
    for (u16 i = n; i--; ) {
        u16 d;
        u32 q = udiv32(v, 10, &d);
        buf[i] = (v || i == n - 1 || zeroes) ? 0x54 + d : 0x7f;
        v = q;
    }
    put_codes(x, y, buf, n);
}
static void mnum(u8 layer, u16 col, u16 row, u32 v, u16 n, bool zeroes)
{
    num_at_x(PX(col) + (layer < ML_BG2A ? bg1_dx : 0), layer_y(layer, LAYER_ROW(layer, row)) - BM_Y * 8, v, n, zeroes);
}
static VDPPlane frame_plane = WINDOW;
static void frame(u16 x, u16 y, u16 w, u16 h)
{
    u16 l, r;
    win_span(x, w, &l, &r);
    x = l; w = r - l + 1;
    u16 lim = 32 + 2 * mx, b[64];
    u16 n = x >= lim ? 0 : min(w, lim - x);
    for (u16 k = 0; k < 2; k++) {
        u16 cy = k ? y + h - 1 : y;
        for (u16 i = 0; i < n; i++)
            b[i] = W(i == 0 ? (k ? 24 : 16) : i == w - 1 ? (k ? 27 : 19) : (k ? 25 : 17) + ((x + i) & 1), cy);
        map_run(frame_plane, x, cy, b, n, FALSE);
    }
    if (h > 2)
        for (u16 k = 0; k < 2; k++) {
            u16 cx = k ? x + w - 1 : x;
            if (cx >= lim) continue;
            for (u16 j = 1; j < h - 1; j++) b[j - 1] = W(20 + k + 2 * ((y + j) & 1), y + j);
            map_run(frame_plane, cx, y + 1, b, h - 2, TRUE);
        }
}
static void window_at(const u8 *wp);
static void window(const u8 *wp)
{
    if (wp[0] != ML_BG2A) return;
    window_at(wp);
}
static bool win_blank;
static void window_at(const u8 *wp)
{
    u16 l, r;
    win_span(wp[1], wp[3] + 2, &l, &r);
    u16 row[64], w = r - l - 1;
    if (r <= l + 1 || w > 64) w = 0;
    for (u16 y = wp[2] + 1; w && y <= wp[2] + wp[4]; y++) {
        bool by = !win_blank && y >= BM_Y && y < BM_Y + BM_H;
        u16 fill = W(0, y), *d = row, sx = l + 1;
        if (by) {
            for (; sx < r && sx < BM_X; sx++) *d++ = fill;
            u16 e = min(r, BM_X + MENU_TW);
            if (sx < e) {
                txt_tiles_row(d, sx - BM_X, y - BM_Y, e - sx, txt_tiles ? desc_t0 : T_BM, TILE_ATTR_FULL(BAND_PAL(y), 1, 0, 0, 0));
                d += e - sx;
                sx = e;
            }
        }
        for (; sx < r; sx++) *d++ = fill;
        VDP_setTileMapDataRow(WINDOW, row, y, l + 1, w, CPU);
    }
    frame(wp[1], wp[2], wp[3] + 2, wp[4] + 2);
}
enum { SCR_MAIN, SCR_ITEM, SCR_SLOTS, SCR_CONFIRM, SCR_STATUS, SCR_EQUIP, SCR_ITEM_TARGET, SCR_CONFIG, SCR_SKILLS,
       SCR_MAGIC, SCR_MAGIC_TARGET, SCR_BLITZ, SCR_NAME, SCR_PARTY, SCR_BEAST, SCR_BCARD, SCR_MUSIC, SCR_SHOP_A, SCR_SHOP_B, SCR_SHOP_C };
#define PAGE_B(s) ((s) == SCR_MAGIC || (s) == SCR_BLITZ)
static u8 screen;
enum { SUB_NONE, SUB_CONFIRM_SAVE, SUB_CONFIRM_LOAD };
static u8 sub;
static u8 sel_index;
#define SAVE_SLOTS 10
#define MANUAL_SLOTS 9
typedef struct { bool valid, world; u8 party[4]; Char ch[4]; u8 hours, mins; u32 gil, steps; u16 title; } SlotSum;
#define SUMS ((SlotSum *)arena)
#define SLOT_BUF (arena + 0x1000)
static const SlotSum *view;
static bool load_mode;
static u8 list_sel, list_top;
static u8 list_first;
static s8 load_result;
static bool mp_visible(u8 c, const Char *ch)
{
    if (espers_owned[0] | espers_owned[1] | espers_owned[2] | espers_owned[3]) return TRUE;
    if (c == 12) return TRUE;
    if (c > 12) return FALSE;
    u8 ids[54];
    return known_spells(ch->actor, ids) > 0;
}

static void sti_set(u16 k, s16 x, s16 y, const Char *ch)
{
    u8 s1 = ch ? ch->status1 : 0x80;
    sti_bits[k] = s1 & 0x80 ? 0 : (s1 & 0x70) | (s1 & 0x07) << 1 | (ch->status4 & 0x80);
    sti_xy[k][0] = x;
    sti_xy[k][1] = y + 1;
}
static const u8 *const block_text[4][5] = {
    { MT_CHAR_BLOCK_1_LEVEL, MT_CHAR_BLOCK_1_HP, MT_CHAR_BLOCK_1_MP, MT_CHAR_BLOCK_1_HP_SLASH, MT_CHAR_BLOCK_1_MP_SLASH },
    { MT_CHAR_BLOCK_2_LEVEL, MT_CHAR_BLOCK_2_HP, MT_CHAR_BLOCK_2_MP, MT_CHAR_BLOCK_2_HP_SLASH, MT_CHAR_BLOCK_2_MP_SLASH },
    { MT_CHAR_BLOCK_3_LEVEL, MT_CHAR_BLOCK_3_HP, MT_CHAR_BLOCK_3_MP, MT_CHAR_BLOCK_3_HP_SLASH, MT_CHAR_BLOCK_3_MP_SLASH },
    { MT_CHAR_BLOCK_4_LEVEL, MT_CHAR_BLOCK_4_HP, MT_CHAR_BLOCK_4_MP, MT_CHAR_BLOCK_4_HP_SLASH, MT_CHAR_BLOCK_4_MP_SLASH },
};
static void draw_char_block(u16 slot)
{
    u8 c = view ? view->party[slot] : slot_ch[slot];
    sti_set(slot, 120 + bg1_dx, 21 + slot * 48, c == 0xff ? NULL : view ? &view->ch[slot] : &chars[c]);
    if (c == 0xff) return;
    if (!view) char_clamp(&chars[c]);
    const Char *ch = view ? &view->ch[slot] : &chars[c];
    u16 r = 3 + slot * 6;
    bool mp = mp_visible(c, ch);
    txt_ink = INK_TEAL;
    mtext(block_text[slot][0]);
    mtext(block_text[slot][1]);
    if (mp) mtext(block_text[slot][2]);
    txt_ink = ch->status1 & 0x80 ? INK_GRAY : UI_TEXT;
    if (ch->status1 & 0x80) put_packed(PX(15) + bg1_dx, layer_y(ML_BG1A, r * 8) - BM_Y * 8, MS_MAIN_MENU_WOUNDED, 8);
    mtext(block_text[slot][3]);
    if (mp) mtext(block_text[slot][4]);
    put_codes(PX(8) + bg1_dx, layer_y(ML_BG1A, r * 8) - BM_Y * 8, ch->name, 6);
    if (ch->esper < GENJU_NAME_COUNT) {
        TextPack rd;
        const u8 *nm = &genju_name[genju_name_ofs[ch->esper]];
        text_pack_init(&rd, nm, FALSE);
        u16 n = 0, len = 0;
        for (u8 k; n < GENJU_NAME_SIZE && (k = text_pack_next(&rd)); ) { n++; if (k != 0x7f && k != 0xff) len = n; }
        put_packed(PX(22 - len) + bg1_dx, layer_y(ML_BG1A, (r + 5) * 8) - BM_Y * 8, nm, len);
    }
    mnum(ML_BG1A, 15, r + 2, ch->level, 2, FALSE);
    mnum(ML_BG1A, 13, r + 3, ch->hp, 4, FALSE);
    mnum(ML_BG1A, 18, r + 3, char_max(ch, FALSE), 4, FALSE);
    if (mp) {
        mnum(ML_BG1A, 13, r + 4, ch->mp, 4, FALSE);
        mnum(ML_BG1A, 18, r + 4, char_max(ch, TRUE), 4, FALSE);
    }
    txt_ink = UI_TEXT;
}
#define MAIN_RDX (MENU_WIDE ? 8 : 0)
static void draw_main(void)
{
    for (u16 s = 0; s < 4; s++) draw_char_block(s);
    px_dx += MAIN_RDX;
    if (sub == SUB_CONFIRM_SAVE || sub == SUB_CONFIRM_LOAD) {
        mtext(MT_GAME_LOAD_YES);
        mtext(MT_GAME_LOAD_NO);
        if (sub == SUB_CONFIRM_SAVE) { mtext(MT_GAME_SAVE_MSG_1); mtext(MT_GAME_SAVE_MSG_2); mtext(MT_GAME_SAVE_MSG_3); }
        else { mtext(MT_GAME_LOAD_MSG_1); mtext(MT_GAME_LOAD_MSG_2); }
    } else {
        static const u8 *const opts[6] = { MT_MAIN_MENU_ITEM, MT_MAIN_MENU_SKILLS, MT_MAIN_MENU_EQUIP, MT_MAIN_MENU_RELIC, MT_MAIN_MENU_STATUS, MT_MAIN_MENU_CONFIG };
        for (u16 k = 0; k < 6; k++) mtext(opts[k]);
        txt_ink = save_ok() ? UI_TEXT : INK_GRAY;
        mtext(MT_MAIN_MENU_SAVE);
        txt_ink = UI_TEXT;
    }
    mtext(MT_MAIN_MENU_COLON);
    u16 tm[2];
    menu_time(tm);
    mnum(ML_BG3A, 25, 18, view ? view->hours : tm[0], 2, FALSE);
    mnum(ML_BG3A, 28, 18, view ? view->mins : tm[1], 2, TRUE);
    txt_ink = INK_TEAL;
    mtext(MT_MAIN_MENU_TIME);
    mtext(MT_MAIN_MENU_STEPS);
    mtext(MT_MAIN_MENU_GIL);
    txt_ink = UI_TEXT;
    mnum(ML_BG3A, 23, 22, view ? view->steps : steps_taken, 7, FALSE);
    mnum(ML_BG3A, 23, 25, min(view ? view->gil : gil, 9999999), 7, FALSE);
    px_dx -= MAIN_RDX;
}

#define SLOT_RDX (MENU_WIDE ? 24 : 0)
static const char *const world_names[4] = { "NORTHERN CONTINENT", "SOUTHERN CONTINENT", "TRIANGLE ISLAND", "CRESCENT ISLAND" };
static u8 world_area(u8 x, u8 y)
{
    if (x >= 224) return y < 96 ? 2 : 3;
    return y >= 160 || (y >= 134 && x >= 60 && x < 178);
}
static void put_place(s16 x, s16 y, u16 title)
{
    if (title == MAP_NO_TITLE) return;
    u8 codes[24], n = 0;
    TextPack tp;
    text_pack_init(&tp, game_texts[title], FALSE);
    for (u8 c = text_pack_next(&tp); c && n < sizeof(codes); c = text_pack_next(&tp)) codes[n++] = c;
    put_codes(x, y, codes, n);
}
static void draw_slots(void)
{
    static const u8 *const empty[3] = { MT_SAVE_SLOT_1_EMPTY, MT_SAVE_SLOT_2_EMPTY, MT_SAVE_SLOT_3_EMPTY };
    static const u8 *const time[3] = { MT_SAVE_SLOT_1_TIME, MT_SAVE_SLOT_2_TIME, MT_SAVE_SLOT_3_TIME };
    static const u8 *const colon[3] = { MT_SAVE_SLOT_1_TIME_COLON, MT_SAVE_SLOT_2_TIME_COLON, MT_SAVE_SLOT_3_TIME_COLON };
    static const u8 *const level[3] = { MT_SAVE_SLOT_1_LEVEL, MT_SAVE_SLOT_2_LEVEL, MT_SAVE_SLOT_3_LEVEL };
    static const u8 *const slash[3] = { MT_SAVE_SLOT_1_HP_SLASH, MT_SAVE_SLOT_2_HP_SLASH, MT_SAVE_SLOT_3_HP_SLASH };
    txt_ink = UI_TEXT;
    mtext_dx(load_mode ? MT_NEW_GAME_TITLE : MT_SAVE_TITLE, TITLE_DX(-8));
    for (u16 j = 0; j < 3; j++) {
        u8 k = list_top + j;
        const SlotSum *ss = &SUMS[k];
        u16 r = 8 + j * 7;
        txt_ink = INK_TEAL;
        if (!k) put(MENU_WIDE ? 0 : PX(21), layer_y(ML_BG3A, (r + MENU_WIDE) * 8) + MENU_WIDE * 4 - BM_Y * 8, "Auto");
        else if (MENU_WIDE) num_at_x(0, layer_y(ML_BG3A, (r + 1) * 8) + 4 - BM_Y * 8, k, 2, FALSE);
        else mnum(ML_BG3A, 21, r, k, 2, FALSE);
        txt_ink = UI_TEXT;
        if (!ss->valid) { mtext(empty[j]); continue; }
        mtext(colon[j]);
        mnum(ML_BG3A, 2, r + 3, ss->hours, 2, FALSE);
        mnum(ML_BG3A, 5, r + 3, ss->mins, 2, TRUE);
        u16 s = 0;
        while (s < 4 && ss->party[s] == 0xff) s++;
        if (s < 4) {
            const Char *ch = &ss->ch[s];
            put_codes(PX(3), layer_y(ML_BG1A, r * 8) - BM_Y * 8, ch->name, 6);
            px_dx += SLOT_RDX;
            txt_ink = INK_TEAL;
            mtext(level[j]);
            txt_ink = UI_TEXT;
            u16 hr = MENU_WIDE ? r + 1 : r + 2;
            mtext_row(slash[j], hr);
            mnum(ML_BG3A, 28, r, ch->level, 2, FALSE);
            mnum(ML_BG3A, 21, hr, ch->hp, 4, FALSE);
            mnum(ML_BG3A, 26, hr, char_max(ch, FALSE), 4, FALSE);
            if (MENU_WIDE) {
                static const u8 hp[2] = { 0x27, 0x2f };
                txt_ink = INK_TEAL;
                put_codes(PX(18), layer_y(ML_BG3A, hr * 8) - BM_Y * 8, hp, 2);
                txt_ink = UI_TEXT;
            }
            px_dx -= SLOT_RDX;
        }
        if (MENU_WIDE) {
            txt_ink = INK_TEAL;
            static const u8 gp[2] = { 0x26, 0x2f };
            put_codes(PX(18) + SLOT_RDX, layer_y(ML_BG3A, (r + 2) * 8) - BM_Y * 8, gp, 2);
            txt_ink = UI_TEXT;
            mnum(ML_BG3A, 23 + SLOT_RDX / 8, r + 2, min(ss->gil, 9999999), 7, FALSE);
            s16 ly = layer_y(ML_BG3A, (r + 3) * 8) - BM_Y * 8;
            if (ss->world) put(PX(10), ly, world_names[world_area(ss->title >> 8, ss->title & 0xff)]);
            else put_place(PX(10), ly, ss->title);
        }
        txt_ink = INK_TEAL;
        mtext(time[j]);
        txt_ink = UI_TEXT;
    }
}

#define ITEM_ROWS 10
#define ITEM_COLS (MENU_WIDE ? 2 : 1)
#define ITEM_MAX_TOP (MENU_WIDE ? 118 : 245)
#define ITEM_X(c) (MENU_WIDE ? PX(18 * (c) - 1) : PX(3))
#define ITEM_RING_W (MENU_WIDE ? MENU_TW : LST_W)
#define ITEM_RING_SX (MENU_WIDE ? BM_X : 2 + MENU_DX)
#define ITEM_HAND_X(c) (MENU_WIDE ? 18 * 8 * (c) - 24 : MP_ItemListCursorPos[0])
#define ID_TONIC 0xe8
#define ID_MEGALIXIR 0xef
static bool save_ok(void) { return switch_on(0x1bf) || on_world; }
#define ID_SLEEPING_BAG 0xf6
#define ID_TENT 0xf7
#define ID_WARP_STONE 0xfd
#define ID_DRIED_MEAT 0xfe
enum { IM_LIST, IM_MOVE, IM_OPTIONS, IM_RARE, IM_DETAILS, IM_DETAILS_B };
static u8 item_mode;
static u8 item_sel, item_top;
static u8 item_mark;
static u8 nrare;
static u8 rare_sel;
static bool inv_empty(u8 k) { return items[k] == 0xff || !item_qty[k]; }

static u8 item_ink(u8 k)
{
    if (inv_empty(k) || screen == SCR_SHOP_A) return UI_TEXT;
    u8 id = items[k], t = item_prop[id * 30];
    if (id == ID_MEGALIXIR || id == ID_WARP_STONE) return INK_GRAY;
    if (id == ID_TENT || id == ID_SLEEPING_BAG) return save_ok() ? UI_TEXT : INK_GRAY;
    return (t & 7) == 6 && (t & 0x40) ? UI_TEXT : INK_GRAY;
}

#define DESC_BUF arena
enum { DESC_ITEM, DESC_MAGIC, DESC_SHOP, DESC_SKILL, DESC_RELIC };
static const struct { u8 r0, h, w; s8 y; u8 lw; } desc_area[5] = { { 5, 3, TXT_W, 0, TXT_W }, { 1, 4, TXT_W, 2, 20 },
                                                                   { 14, 3, TXT_W, 0, TXT_W }, { 1, 4, TXT_W, 2, 20 },
                                                                   { 0, 3, TXT_W, 0, TXT_W } };
static const u8 *desc_t;
static u8 desc_k;
static u16 desc_x, desc_y;
static void desc_send(void)
{
    const u8 r0 = desc_area[desc_k].r0, h = desc_area[desc_k].h, w = desc_area[desc_k].w;
    for (u16 r = 0; r < h; r++) VDP_loadTileData((const u32 *)(DESC_BUF + r * w * 32), (u16)(desc_t0 + (r0 + r) * TXT_W), w, DMA_QUEUE);
}
static void desc_start(const u8 *t, u8 k)
{
    desc_k = k;
    memset(DESC_BUF, UI_FILL * 0x11, desc_area[k].h * desc_area[k].w * 32);
    desc_send();
    desc_t = t;
    if (t) text_pack_init(&desc_rd, t, FALSE);
    desc_x = 0;
    desc_y = desc_area[k].y;
}
static void desc_tick(void)
{
    if (!desc_t) return;
    u8 c = text_pack_next(&desc_rd);
    if (!c) { desc_t = NULL; return; }
    if (c == 1) { desc_x = 0; desc_y += 12; return; }
    const u8 h = desc_area[desc_k].h, w = desc_area[desc_k].w;
    txt_canvas_home();
    for (u16 r = 0; r < h; r++) memcpy(txtbuf + r * TXT_W * 32, DESC_BUF + r * w * 32, w * 32);
    txt_small = FALSE;
    desc_x = txt_draw(desc_x, desc_y, &c, 1);
    for (u16 r = 0; r < h; r++) memcpy(DESC_BUF + r * w * 32, txtbuf + r * TXT_W * 32, w * 32);
    desc_send();
}
static void desc_now(u8 k, const u8 *raw, u16 n, const u8 *packed)
{
    desc_start(NULL, k);
    const u8 h = desc_area[k].h, w = desc_area[k].w;
    txt_canvas_home();
    for (u16 r = 0; r < h; r++) memcpy(txtbuf + r * TXT_W * 32, DESC_BUF + r * w * 32, w * 32);
    txt_small = FALSE;
    u16 x = txt_draw(0, desc_area[k].y, raw, n);
    if (packed) txt_draw_packed(x, desc_area[k].y, packed, 32);
    for (u16 r = 0; r < h; r++) memcpy(DESC_BUF + r * w * 32, txtbuf + r * TXT_W * 32, w * 32);
    desc_send();
}

static u8 arr_next;
#define ARR_KEY ((u32 *)(arena + 0x1800))
static u8 arr_nc(u8 c) { return c == 0xff ? 0 : c >= 0x9a && c <= 0xb3 ? c - 0x1a : c; }
static bool arr_before(u8 a, u8 b, const u8 *ids, bool by_name)
{
    if (ARR_KEY[a] != ARR_KEY[b]) return ARR_KEY[a] < ARR_KEY[b];
    if (by_name)
        for (u16 j = 4; j < 12; j++) {
            u8 x = arr_nc(item_name_tbl[ids[a] * 12 + j]), y = arr_nc(item_name_tbl[ids[b] * 12 + j]);
            if (x != y) return x < y;
        }
    return FALSE;
}
static void arrange(u8 order)
{
    u8 *ids = arena + 0x1000, *qty = arena + 0x1100, *ord = arena + 0x1200, *tmp = arena + 0x0e00;
    memcpy(ids, items, 256); memcpy(qty, item_qty, 256);
    memset(items, 0xff, 256); memset(item_qty, 0, 256);
    u16 n = 0;
    for (u16 ic = 0; ic < 17; ic++) {
        u8 want = ic ? ic == 8 ? ITEM_ICON_SPECIAL : 0x78 + ic - 1 : 0;
        for (u16 k = 0; k < 256; k++)
            if (ids[k] != 0xff && qty[k] && item_icon_tbl[ids[k]] == want) ord[n++] = k;
    }
    if (order) {
        for (u16 i = 0; i < n; i++) {
            u8 k = ord[i];
            if (order == 1) {
                const u8 *nm = &item_name_tbl[ids[k] * 12];
                ARR_KEY[k] = (u32)arr_nc(nm[0]) << 24 | (u32)arr_nc(nm[1]) << 16 | arr_nc(nm[2]) << 8 | arr_nc(nm[3]);
            } else ARR_KEY[k] = 255 - qty[k];
        }
        for (u16 w = 1; w < n; w *= 2) {
            for (u16 lo = 0; lo < n; lo += 2 * w) {
                u16 mid = min(lo + w, n), hi = min(lo + 2 * w, n), a = lo, b = mid, o = lo;
                while (a < mid && b < hi) tmp[o++] = arr_before(ord[b], ord[a], ids, order == 1) ? ord[b++] : ord[a++];
                while (a < mid) tmp[o++] = ord[a++];
                while (b < hi) tmp[o++] = ord[b++];
            }
            memcpy(ord, tmp, n);
        }
    }
    for (u16 i = 0; i < n; i++) { items[i] = ids[ord[i]]; item_qty[i] = qty[ord[i]]; }
}
static void desc_note(const char *t)
{
    desc_start(NULL, DESC_ITEM);
    const u8 h = desc_area[DESC_ITEM].h, w = desc_area[DESC_ITEM].w;
    txt_canvas_home();
    for (u16 r = 0; r < h; r++) memcpy(txtbuf + r * TXT_W * 32, DESC_BUF + r * w * 32, w * 32);
    txt_small = FALSE;
    txt_draw_ascii(0, desc_area[DESC_ITEM].y, t);
    for (u16 r = 0; r < h; r++) memcpy(DESC_BUF + r * w * 32, txtbuf + r * TXT_W * 32, w * 32);
    desc_send();
}

static void item_row(u16 r, s16 y);
static void draw_item_details(void);
static void draw_item(void)
{
    if (item_mode == IM_DETAILS_B) clip_x = PX(16);
    txt_ink = INK_TEAL;
    mtext_dx(MT_ITEM_TITLE, TITLE_DX(-16));
    txt_ink = UI_TEXT;
    mtext(MT_ITEM_OPTION_USE);
    mtext(MT_ITEM_OPTION_ARRANGE);
    mtext(MT_ITEM_OPTION_RARE);
    if (item_mode >= IM_DETAILS) {
        draw_item_details();
        return;
    }
    if (item_mode == IM_RARE) {
        if (!lst.on) for (u16 r = 0; r < ITEM_ROWS; r++) item_row(r, 92 + 12 * r - BM_Y * 8);
        if (!MENU_WIDE) mnum(ML_BG3A, 27, 9, nrare, 3, FALSE);
        desc_start(rare_sel < nrare ? &rare_item_desc[rare_item_desc_ofs[rare_list[rare_sel]]] : NULL, DESC_ITEM);
        return;
    }
    if (item_mode != IM_OPTIONS) {
        u16 n = 0;
        for (u16 k = 0; k < 256; k++) if (!inv_empty(k)) n++;
        if (!MENU_WIDE) mnum(ML_BG3A, 27, 9, n, 3, FALSE);
        desc_start(!inv_empty(item_sel) ? &item_desc[item_desc_ofs[items[item_sel]]] : NULL, DESC_ITEM);
    } else desc_start(NULL, DESC_ITEM);
    if (!lst.on) for (u16 r = 0; r < ITEM_ROWS; r++) item_row(item_top + r, 92 + 12 * r - BM_Y * 8);
    txt_ink = UI_TEXT;
}

static u8 bm_used;
#define DET_SPR (HAND4_SPR + 1)
#define DET_NSPR 24
#define STI_SPR DET_SPR
#define STI_MAX 28
#define T_STI (T_OBJ + 4 * 25 + 8)
_Static_assert(STI_SPR + STI_MAX <= 64 && DET_SPR + DET_NSPR <= 64, "the menu's sprites: SGDK's list is 64");
static u8 det_nspr;
static void sti_flush(void)
{
    if (det_nspr) return;
    u16 n = 0;
    for (u16 k = 0; k < 4; k++) {
        u8 b = sti_bits[k];
        for (u16 i = 0; i < 7; i++, b <<= 1) if (b & 0x80) n++;
    }
    if (n > STI_MAX) n = STI_MAX;
    if (!n && !sti_n) return;
    u16 j = 0;
    for (u16 k = 0; k < 4; k++) {
        u8 b = sti_bits[k];
        s16 x = sti_xy[k][0];
        for (u16 i = 0; i < 7 && j < n; i++, b <<= 1) {
            if (!(b & 0x80)) continue;
            j++;
            VDP_setSpriteFull(STI_SPR + j - 1, x, sti_xy[k][1], SPRITE_SIZE(2, 2), TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_STI + i * 4),
                              j < n ? STI_SPR + j : 0);
            x += 10;
        }
    }
    VDP_setSpriteLink(HAND4_SPR, n ? STI_SPR : 0);
    if (!n) VDP_updateSprites(STI_SPR + sti_n, DMA_QUEUE);
    sti_n = n;
    spr_n = n ? STI_SPR + n : HAND4_SPR + 1;
}
static void sti_load(void)
{
    u8 *buf = arena + 0x1c00;
    memset(buf, 0, 7 * 4 * 32);
    static const u8 col[16] = { [0xc] = UI_SHADOW, [0xd] = UI_TEXT, [0xe] = UI_TEXT, [0xf] = UI_GREY };
    for (u16 k = 0; k < 7; k++)
        for (u16 y = 0; y < 16; y++)
            for (u16 x = 0; x < 16; x++) {
                u8 c = col[menu_status_icons[(k * 16 + y) * 16 + x] & 15];
                if (c) buf[k * 128 + ((x >> 3) * 2 + (y >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)] |= c << ((x & 1) ? 0 : 4);
            }
    VDP_loadTileData((const u32 *)buf, T_STI, 7 * 4, DMA);
    sti_n = 0;
    memset(sti_bits, 0, sizeof(sti_bits));
}
#define DET_DX (-17 * 8)
static const u8 elem_code[8] = { 0x7d, 0x7a, 0x76, 0x79, 0x7e, 0x78, 0x7b, 0x7c };
#define det_x ((s16 *)(arena + 0x1780))
#define det_y ((s16 *)(arena + 0x17b0))
#define det_e (arena + 0x17e0)
_Static_assert(DET_NSPR * 2 <= 0x30 && DET_NSPR <= 0x18, "the details' sprite records in the arena");
static u16 det_t;
static void det_load(void)
{
    det_t = T_BM + bm_used * TXT_W;
    bool tt = txt_tiles;
    txt_tiles = FALSE;
    txt_small = FALSE;
    u8 ink = txt_ink;
    txt_ink = UI_TEXT;
    for (u16 k = 0; k < 8; k++) {
        txt_canvas_home();
        memset(txtbuf, 0, 2 * TXT_W * 32);
        txt_draw(0, 2, &elem_code[k], 1);
        u32 t[32];
        static const u8 cell[4][2] = { {0, 0}, {0, 1}, {1, 0}, {1, 1} };
        for (u16 i = 0; i < 4; i++) memcpy(&t[i * 8], txtbuf + (cell[i][1] * TXT_W + cell[i][0]) * 32, 32);
        VDP_loadTileData(t, det_t + k * 4, 4, CPU);
    }
    txt_ink = ink;
    txt_tiles = tt;
}
static void det_icons(u8 bits, u8 col, u8 row)
{
    s16 y = layer_y(ML_BG3A, row * 8 + 4) - 4;
    for (u16 e = 0, n = 0; e < 8 && n < 6; e++) {
        if (!(bits << e & 0x80)) continue;
        u16 x = (col + 2 * n++) * 8;
        if (item_mode == IM_DETAILS_B && col < 16) continue;
        if (det_nspr < DET_NSPR) { det_x[det_nspr] = x; det_y[det_nspr] = y; det_e[det_nspr++] = e; }
    }
}
static void det_sprites(void)
{
    for (u16 i = 0; i < det_nspr; i++)
        VDP_setSpriteFull(DET_SPR + i, det_x[i], det_y[i], SPRITE_SIZE(2, 2), TILE_ATTR_FULL(UI_SPR, 1, 0, 0, det_t + det_e[i] * 4),
                          i + 1 < det_nspr ? DET_SPR + i + 1 : 0);
    VDP_setSpriteFull(HAND4_SPR, -32, -32, SPRITE_SIZE(2, 2), 0, det_nspr ? DET_SPR : 0);
    spr_n = det_nspr ? DET_SPR + DET_NSPR : HAND4_SPR + 1;
    if (!det_nspr) VDP_updateSprites(DET_SPR + DET_NSPR, DMA_QUEUE);
}
static void det_text(const u8 *t)
{
    mtext_dx(t, DET_DX);
}
static s16 det_row(u8 row) { return layer_y(ML_BG3A, row * 8) - BM_Y * 8; }
static void det_put(u8 col, u8 row, const u8 *codes, u16 n) { put_codes(PX(col) + DET_DX, det_row(row), codes, n); }
static void det_num(u8 row, u8 v) { num_at_x(PX(29) + DET_DX, det_row(row), v, 3, FALSE); }
static void set_screen(u8 s);
static void hand_hide(void);
static void arrows(bool up, bool down);
static void det_show(u8 mode)
{
    item_mode = mode;
    det_nspr = 0;
    if (mode < IM_DETAILS) det_sprites();
    else {
        hand_hide();
        arrows(FALSE, FALSE);
        VDP_setSpriteFull(1, -16, -16, SPRITE_SIZE(1, 1), 0, 2);
        VDP_setSpriteFull(2, -16, -16, SPRITE_SIZE(1, 1), 0, 3);
    }
    set_screen(SCR_ITEM);
    if (mode >= IM_DETAILS) det_sprites();
}
static void draw_item_details(void)
{
    u8 id = items[item_sel];
    const u8 *ip = &item_prop[id * 30];
    bool weapon = (ip[0] & 7) == 1;
    det_nspr = 0;
    clip_x = item_mode == IM_DETAILS_B ? PX(16) : 0;
    txt_ink = INK_TEAL;
    if (weapon) { mtext(MT_ITEM_ATTACK_ELEMENT); det_icons(ip[15], 2, 14); }
    else {
        mtext(MT_ITEM_ELEMENT_HALF); mtext(MT_ITEM_ELEMENT_ABSORB); mtext(MT_ITEM_ELEMENT_NULL); mtext(MT_ITEM_ELEMENT_WEAK);
        det_icons(ip[15], 2, 14); det_icons(ip[22], 16, 14); det_icons(ip[23], 2, 18); det_icons(ip[24], 16, 18);
    }
    {
        s16 y = det_row(21);
        u16 x = PX(2), n = 12;
        while (n && item_name_tbl[id * 12 + n - 1] == 0xff) n--;
        if (item_icon_tbl[id]) { put_codes(x, y, &item_icon_tbl[id], 1); x += 8; }
        put_codes(x, y, &item_name_tbl[id * 12], n);
        put(x + n * 8, y, " can be used by:");
    }
    txt_ink = UI_TEXT;
    {
        u16 mask = ip[1] | ip[2] << 8, found = event_bits[0x5c] | event_bits[0x5d] << 8, k = 0;
        for (u16 a = 0; a < 14 && k < 15; a++) {
            if (!(mask >> a & 1)) continue;
            for (u16 c = 0; c < NUM_CHARS; c++)
                if (chars[c].actor == a) {
                    if (found >> c & 1) {
                        put_codes(PX(3 + 10 * (k % 3)), det_row(23 + 2 * (k / 3)),
                                  chars[c].name, 6);
                        k++;
                    }
                    break;
                }
        }
    }
    clip_x = 0;
    if (item_mode != IM_DETAILS_B) return;
    txt_ink = INK_TEAL;
    static const u8 *const lab[] = { MT_ITEM_STRENGTH, MT_ITEM_STAMINA, MT_ITEM_MAG_PWR, MT_ITEM_EVADE, MT_ITEM_MAG_EVADE,
                                     MT_ITEM_SPEED, MT_ITEM_ATTACK_PWR, MT_ITEM_DEFENSE, MT_ITEM_MAG_DEF };
    for (u16 k = 0; k < 9; k++) det_text(lab[k]);
    static const u8 sep = 0x73;
    for (u16 r = 15; r <= 31; r += 2) det_put(27, r, &sep, 1);
    txt_ink = UI_TEXT;
    for (u16 k = 0; k < 4; k++) {
        u8 n = (ip[16 + k / 2] >> (k & 1 ? 4 : 0)) & 15, b[2];
        b[0] = n & 7 ? (n & 8 ? 0x64 : 0x6a) : 0x7f;
        b[1] = 0x54 + (n & 7);
        det_put(30, 15 + 2 * k, b, 2);
    }
    for (u16 k = 0; k < 2; k++) {
        u8 n = (ip[26] >> (k ? 4 : 0)) & 15, b[3] = { 0x7f, 0x7f, 0x54 };
        if (n >= 1 && n <= 10) { b[0] = n <= 5 ? 0x6a : 0x64; b[1] = 0x54 + (n <= 5 ? n : n - 5); b[2] = 0x54; }
        det_put(29, k ? 31 : 27, b, 3);
    }
    if (weapon) {
        if (id == 0x1c || id == 0x16 || id == 0x51 || id == 0x52) det_text(MT_ITEM_UNKNOWN_ATTACK);
        else det_num(23, ip[20]);
        if (ip[19] & 0x80) det_text(MT_ITEM_RUNIC);
        if (ip[19] & 0x40) det_text(MT_ITEM_2HAND);
        if (ip[19] & 0x02) det_text(MT_ITEM_BUSHIDO);
    } else {
        det_num(25, ip[20]);
        det_num(29, ip[21]);
        if (ip[3]) {
            s16 y = det_row(11);
            put_packed(PX(19) + DET_DX, y, &magic_name[magic_name_ofs[ip[4]]], MAGIC_NAME_SIZE);
            u8 b[4] = { 0x61, 0x77, 0x54 + ip[3] / 10 % 10, 0x54 + ip[3] % 10 };
            if (b[2] == 0x54) b[2] = 0x7f;
            put_codes(PX(19 + 9) + DET_DX, y, b, 1);
            put_codes(PX(19 + 10) + DET_DX, y, b + 1, 3);
        }
    }
}
static void item_row(u16 r, s16 y)
{
    if (item_mode == IM_RARE) {
        for (u16 c2 = 0; c2 < 2; c2++) {
            u16 k = r * 2 + c2, px = PX(c2 ? 17 : 3);
            if (k < nrare) put_packed(px, y, &rare_item_name[rare_item_name_ofs[rare_list[k]]], RARE_ITEM_NAME_SIZE);
        }
        return;
    }
    for (u16 c = 0; c < ITEM_COLS; c++) {
        u16 k = r * ITEM_COLS + c, px = ITEM_X(c);
        if (k > 255 || inv_empty(k)) continue;
        u8 id = items[k];
        txt_ink = item_ink(k);
        if (item_icon_tbl[id]) put_codes(px, y, &item_icon_tbl[id], 1);
        put_codes(px + 8, y, &item_name_tbl[id * 12], 12);
        put(px + 13 * 8, y, ":");
        num_at_x(px + 14 * 8, y, item_qty[k], 2, FALSE);
        if (!MENU_WIDE && item_icon_tbl[id]) {
            u8 sym = item_icon_tbl[id] == ITEM_ICON_SPECIAL ? 7 : item_icon_tbl[id] - (0xd8 - 0x60);
            if (sym < ITEM_SYMBOL_NAME_COUNT)
                put_packed(PX(21), y, &item_symbol_name[item_symbol_name_ofs[sym]], ITEM_SYMBOL_NAME_SIZE);
        }
    }
    txt_ink = UI_TEXT;
}

static void draw_item_target(void)
{
    for (u16 sl = 0; sl < 4; sl++) draw_char_block(sl);
    txt_ink = UI_TEXT;
    if (!inv_empty(item_mark)) put_codes(PX(2) - (MENU_WIDE ? 24 : 0), layer_y(ML_BG3A, 3 * 8) - BM_Y * 8, &item_name_tbl[items[item_mark] * 12], 12);
    px_dx -= TGT_LDX;
    mtext(MT_ITEM_OWNED);
    mnum(ML_BG3A, 5, 9, item_qty[item_mark], 2, FALSE);
    px_dx += TGT_LDX;
}

static void draw_status(void)
{
    u8 c = slot_ch[sel_index];
    if (c == 0xff) return;
    const Char *ch = &chars[c];
    EquipStats st;
    update_equip(ch, &st);
    mtext_dx(MT_STATUS_TITLE, TITLE_DX(-16));
    static const u8 *const white[] = { MT_STATUS_HP_SLASH, MT_STATUS_MP_SLASH, MT_STATUS_EVADE_PERCENT,
        MT_STATUS_MAG_EVADE_PERCENT };
    static const u8 *const teal[] = { MT_STATUS_LEVEL, MT_STATUS_HP, MT_STATUS_MP,
        MT_STATUS_STRENGTH, MT_STATUS_STAMINA, MT_STATUS_MAG_PWR, MT_STATUS_EVADE, MT_STATUS_MAG_EVADE,
        MT_STATUS_STRENGTH_SEP, MT_STATUS_SPEED_SEP, MT_STATUS_STAMINA_SEP, MT_STATUS_MAG_PWR_SEP, MT_STATUS_DEFENSE_SEP,
        MT_STATUS_EVADE_SEP, MT_STATUS_ATTACK_PWR_SEP, MT_STATUS_MAG_DEF_SEP, MT_STATUS_MAG_EVADE_SEP,
        MT_STATUS_SPEED, MT_STATUS_ATTACK_PWR, MT_STATUS_DEFENSE, MT_STATUS_MAG_DEF, MT_STATUS_YOUR_EXP, MT_STATUS_LEVEL_UP_EXP };
    txt_ink = UI_TEXT;
    bool mp = mp_visible(c, ch);
#define ST_DX(t) (MENU_WIDE && (t)[1] >= 0x19 ? 16 : 0)
    for (u16 k = 0; k < sizeof(white) / sizeof(white[0]); k++)
        if (mp || white[k] != MT_STATUS_MP_SLASH) mtext_dx(white[k], ST_DX(white[k]));
    txt_ink = INK_TEAL;
    for (u16 k = 0; k < sizeof(teal) / sizeof(teal[0]); k++) {
        const u8 *t = teal[k];
        if (!mp && t == MT_STATUS_MP) continue;
        const char *full = !MENU_WIDE ? 0 : t == MT_STATUS_MAG_PWR ? "Magic" : t == MT_STATUS_ATTACK_PWR ? "Attack" :
                           t == MT_STATUS_MAG_DEF ? "Magic Def" : 0;
        if (full) put(PX(t[1]), layer_y(t[0], LAYER_ROW(t[0], t[2])) - BM_Y * 8, full);
        else mtext_dx(t, ST_DX(t));
    }
    txt_ink = UI_TEXT;
    mnum(ML_BG3A, 12, 26, st.vigor, 3, FALSE);
    mnum(ML_BG3A, 12, 28, st.speed, 3, FALSE);
    mnum(ML_BG3A, 12, 30, st.stamina, 3, FALSE);
    mnum(ML_BG3A + 2, 12, 0, st.mag, 3, FALSE);
    const u16 vc = MENU_WIDE ? 28 : 26;
    mnum(ML_BG3A, vc, 24, st.bat_pwr, 3, FALSE);
    mnum(ML_BG3A, vc, 26, st.def, 3, FALSE);
    mnum(ML_BG3A, vc, 28, st.evade, 3, FALSE);
    mnum(ML_BG3A, vc, 30, st.mdef, 3, FALSE);
    mnum(ML_BG3A + 2, vc, 0, st.mblock, 3, FALSE);
    s16 ny = layer_y(ML_BG1A, 5 * 8) - BM_Y * 8;
    put_codes(PX(3), ny, ch->name, 6);
    if (ch->esper < GENJU_NAME_COUNT)
        put_packed(PX(20), ny, &genju_name[genju_name_ofs[ch->esper]], GENJU_NAME_SIZE);
    sti_set(0, 80, 32, ch);
    if (ch->status1 & 0x80) {
        txt_ink = INK_GRAY;
        put_packed(PX(10), ny, MS_MAIN_MENU_WOUNDED, 8);
        txt_ink = UI_TEXT;
    }
    for (u16 k = 0; k < 4; k++) {
        u8 cmd = ch->cmd[k];
        if (cmd == 2 && !mp_visible(c, ch)) continue;
        if (cmd == 3 || cmd == 19 || (cmd == 17 && !(battle_11e4 & 4))) continue;
        if (cmd >= BATTLE_CMD_NAME_COUNT) continue;
        put_packed(PX(20), layer_y(ML_BG3A, (14 + 2 * k) * 8) - BM_Y * 8, &battle_cmd_name[battle_cmd_name_ofs[cmd]], BATTLE_CMD_NAME_SIZE);
    }
    mnum(ML_BG1A, 15, 7, ch->level, 2, FALSE);
    mnum(ML_BG1A, 13, 8, ch->hp, 4, FALSE);
    mnum(ML_BG1A, 18, 8, char_max(ch, FALSE), 4, FALSE);
    if (mp) {
        mnum(ML_BG1A, 13, 9, ch->mp, 4, FALSE);
        mnum(ML_BG1A, 18, 9, char_max(ch, TRUE), 4, FALSE);
    }
    mnum(ML_BG3A, 7, 18, ch->exp, 8, FALSE);
    u32 need = 0;
    if (ch->level < 99) {
        for (u16 l = 0; l < ch->level; l++) need += level_up_exp[l];
        need = need * 8 > ch->exp ? need * 8 - ch->exp : 0;
    }
    mnum(ML_BG3A, 7, 22, need, 8, FALSE);
}
static const u8 skill_cmd[7] = { 2, 2, 7, 10, 12, 16, 19 };
static const u8 *const skill_text[7] = { MT_SKILLS_LIST_GENJU, MT_SKILLS_LIST_MAGIC, MT_SKILLS_LIST_BUSHIDO,
    MT_SKILLS_LIST_BLITZ, MT_SKILLS_LIST_LORE, MT_SKILLS_LIST_RAGE, MT_SKILLS_LIST_DANCE };
static u8 skill_row;
#define MAG_N 54
#define MAG_ROWS (MENU_WIDE ? 9 : 8)
#define MAG_COLS (MENU_WIDE && !mag_mp_view ? 3 : 2)
#define MAG_MAX_TOP ((MAG_COLS == 3 ? (MAG_N + 2) / 3 : (MAG_N + 1) / 2) - MAG_ROWS)
#define MAG_CELL0 (MENU_WIDE ? 108 : 112)
static const u8 mag_win_wide[5] = { ML_BG2A + 1, 1, 13, 28, 13 };
#define MLIST (arena + 0x1300)
#define MINK (arena + 0x1340)
static u8 mag_top, mag_x, mag_y;
static u8 mag_pick;
static bool mag_mp_view;
#define MAG_IDX() ((u16)mulu_hw(mag_top + mag_y, MAG_COLS) + mag_x)
static void mag_goto(u8 k, u8 y)
{
    u8 cols = MAG_COLS, row = k / cols;
    mag_x = k % cols;
    mag_top = row >= y ? row - y : 0;
    if (mag_top > MAG_MAX_TOP) mag_top = MAG_MAX_TOP;
    mag_y = row - mag_top;
}
#define MAG_COL_S(x) (MAG_COLS == 3 ? 2 + 12 * (x) : 2 + 18 * (x))
static void update_skill_ink(u8 c)
{
    for (u16 k = 0; k < 7; k++) {
        skill_ink[k] = INK_GRAY;
        for (u16 i = 0; i < 4; i++) if (chars[c].cmd[i] == skill_cmd[k]) skill_ink[k] = UI_TEXT;
    }
    if (chars[c].actor == 12) skill_ink[0] = INK_GRAY;
}
static bool skills_valid(u8 c)
{
    update_skill_ink(c);
    bool lit = FALSE;
    for (u16 k = 0; k < 7; k++) if (skill_ink[k] == UI_TEXT) lit = TRUE;
    return lit && !(chars[c].status1 & 0xc2);
}
static bool equip_valid(u8 c, bool relic)
{
    return chars[c].actor < (relic ? 0x0e : 0x0d) && !(chars[c].status1 & 0xc2);
}

static u8 eq_guest = 0xff, eq_saved;
static void eq_restore(void)
{
    if (eq_guest != 0xff) { slot_ch[sel_index] = eq_saved; eq_guest = 0xff; }
}
static bool eq_step(bool fwd, bool relic)
{
    u8 list[20], n = 0, at = 0, cur = slot_ch[sel_index], next = cur, party[4];
    for (u16 s = 0; s < 4; s++) {
        party[s] = eq_guest != 0xff && s == sel_index ? eq_saved : slot_ch[s];
        if (party[s] != 0xff) list[n++] = party[s];
    }
    u16 avail = event_bits[0x5e] | event_bits[0x5f] << 8;
    for (u16 c = 0; c < 16; c++)
        if ((avail >> c & 1) && c != party[0] && c != party[1] && c != party[2] && c != party[3]) list[n++] = c;
    for (u16 i = 0; i < n; i++) if (list[i] == cur) at = i;
    for (u16 k = 1; k < n; k++) {
        u16 i = at + (fwd ? k : n - k);
        if (i >= n) i -= n;
        if (equip_valid(list[i], relic)) { next = list[i]; break; }
    }
    if (next == cur) return FALSE;
    eq_restore();
    for (u16 s = 0; s < 4; s++) if (slot_ch[s] == next) { sel_index = s; return TRUE; }
    eq_saved = slot_ch[sel_index];
    slot_ch[sel_index] = eq_guest = next;
    return TRUE;
}

static void calc_magic_order(u8 c)
{
    static const u8 order[6][3] = { {0x2d, 0x00, 0x18}, {0x2d, 0x18, 0x00}, {0x00, 0x18, 0x2d},
                                    {0x00, 0x2d, 0x18}, {0x18, 0x2d, 0x00}, {0x18, 0x00, 0x2d} };
    u8 o = cfg_ctrl & 7, n = 0, ids[54];
    if (o > 5) o = 0;
    for (u16 g = 0; g < 3; g++) {
        u8 first = order[o][g], cnt = first == 0x00 ? 24 : first == 0x18 ? 21 : 9;
        for (u16 i = 0; i < cnt; i++) MLIST[n++] = first + i;
    }
    memset(mag_known, 0, sizeof(mag_known));
    for (u16 k = known_spells(chars[c].actor, ids); k--; ) mag_known[ids[k] >> 3] |= 1 << (ids[k] & 7);
}
#define MAG_KNOWN(id) ((mag_known[(id) >> 3] >> ((id) & 7)) & 1)
static u8 mp_cost(u8 c, u8 id)
{
    u8 cost = atk_mp(id), r = 0;
    for (const u8 *e = &chars[c].weapon; e <= &chars[c].relic2; e++) r |= item_prop[*e * 30 + 11];
    if (r & 0x40) return 1;
    if (r & 0x20) return (cost + 1) >> 1;
    return cost;
}
static bool spell_castable(u8 c, u8 id)
{
    if (id == 0x12 || id == 0x2a) return FALSE;
    if (!(magic_prop[id][3] & 1)) return FALSE;
    if ((chars[c].status1 & 0x20) && id != 0x23) return FALSE;
    return chars[c].mp >= mp_cost(c, id);
}
static void draw_skill_char(u8 c)
{
    const Char *ch = &chars[c];
    sti_set(0, 80, 79, ch);
    bool mp = mp_visible(c, ch);
    txt_ink = INK_TEAL;
    mtext(MT_SKILLS_CHAR_LEVEL);
    mtext(MT_SKILLS_CHAR_HP);
    if (mp) mtext(MT_SKILLS_CHAR_MP);
    txt_ink = UI_TEXT;
    mtext(MT_SKILLS_CHAR_HP_SLASH);
    if (mp) mtext(MT_SKILLS_CHAR_MP_SLASH);
    mnum(ML_BG1A + 1, 23, 7, ch->level, 2, FALSE);
    mnum(ML_BG1A + 1, 21, 9, ch->hp, 4, FALSE);
    mnum(ML_BG1A + 1, 26, 9, char_max(ch, FALSE), 4, FALSE);
    if (mp) {
        mnum(ML_BG1A + 1, 21, 11, ch->mp, 4, FALSE);
        mnum(ML_BG1A + 1, 26, 11, char_max(ch, TRUE), 4, FALSE);
    }
    put_codes(PX(10), layer_y(ML_BG1A + 1, 7 * 8) - BM_Y * 8, ch->name, 6);
    if (ch->esper < GENJU_NAME_COUNT)
        put_packed(PX(10), layer_y(ML_BG1A + 1, 11 * 8) - BM_Y * 8, &genju_name[genju_name_ofs[ch->esper]], GENJU_NAME_SIZE);
}
static void draw_skills(void)
{
    for (u16 k = 0; k < 7; k++) {
        txt_ink = skill_ink[k];
        mtext_dx(skill_text[k], -SKILL_DX);
    }
    draw_skill_char(slot_ch[sel_index]);
    txt_ink = UI_TEXT;
}

static void magic_row(u16 r, s16 y)
{
    u8 c = slot_ch[sel_index];
    for (u16 x = 0; x < MAG_COLS; x++) {
        u8 k = (u8)mulu_hw(r, MAG_COLS) + x, id = MLIST[k];
        if (k >= MAG_N) break;
        u16 px = MENU_WIDE ? MAG_COL_S(x) * 8 : PX(x ? 16 : 3);
        if (id == 0xff || !MAG_KNOWN(id)) { MLIST[k] = 0xff; MINK[k] = INK_GRAY; continue; }
        txt_ink = MINK[k] = spell_castable(c, id) ? UI_TEXT : INK_GRAY;
        put_packed(px, y, &magic_name[magic_name_ofs[id]], MAGIC_NAME_SIZE);
        if (mag_mp_view) num_at_x(px + 10 * 8, y, mp_cost(c, id), 2, FALSE);
    }
    txt_ink = UI_TEXT;
}
static void draw_magic(void)
{
    u8 c = slot_ch[sel_index];
    draw_skill_char(c);
    txt_ink = INK_TEAL;
    put_packed(PX(MT_SKILLS_MP_COST[1]), 5 * 8 - BM_Y * 8, MT_SKILLS_MP_COST + 3, 32);
    if (!lst.on) for (u16 r = 0; r < MAG_ROWS; r++) magic_row(mag_top + r, MAG_CELL0 + 4 + 12 * r - BM_Y * 8);
    u8 id = MLIST[MAG_IDX()];
    if (id != 0xff && !MAG_KNOWN(id)) id = 0xff;
    txt_ink = UI_TEXT;
    {
        s16 cy = 5 * 8 - BM_Y * 8 - band_y;
        if (cy > clip_y0 - 12 && cy < clip_y1) txt_fill(PX(27), cy, PX(29), cy + 8);
    }
    num_at_x(PX(27), 5 * 8 - BM_Y * 8, mp_cost(slot_ch[sel_index], id), 2, FALSE);
    desc_start(id != 0xff ? &magic_desc[magic_desc_ofs[id]] : NULL, DESC_MAGIC);
}
#define RAGE_COL_S(x) (2 + 18 * (x))
static void rage_row(u16 r, s16 y)
{
    for (u16 x = 0; x < 2; x++) {
        u16 id = r * 2 + x;
        if (id > 254 || !(known_rage[id >> 3] >> (id & 7) & 1)) continue;
        txt_ink = UI_TEXT;
        u16 n = 0;
        while (n < 10 && rage_tbl[id].name[n]) n++;
        put_codes(MENU_WIDE ? RAGE_COL_S(x) * 8 : PX(x ? 19 : 5), y, rage_tbl[id].name, n);
    }
}
static void rage_desc_show(void)
{
    static u8 line[RAGE_DESC_MAX];
    u16 id = (mag_top + mag_y) * 2 + mag_x;
    const u8 *t = NULL;
    if (id < 255 && (known_rage[id >> 3] >> (id & 7) & 1)) {
        bank7_lend(7);
        const u8 *s = &rage_desc[rage_desc_ofs[id]];
        if (*s) { memcpy(line, s, RAGE_DESC_MAX); t = line; }
        bank7_back(7);
    }
    desc_start(t, DESC_MAGIC);
}
static void draw_rage(void)
{
    draw_skill_char(slot_ch[sel_index]);
    if (!lst.on) for (u16 r = 0; r < MAG_ROWS; r++) rage_row(mag_top + r, MAG_CELL0 + 4 + 12 * r - BM_Y * 8);
    rage_desc_show();
    txt_ink = INK_TEAL;
    put_packed(PX(MT_SKILLS_RAGE_TITLE[1]), 5 * 8 - BM_Y * 8, MT_SKILLS_RAGE_TITLE + 3, 32);
    txt_ink = UI_TEXT;
}
static void esper_heads(bool on);
static void esper_self(bool on);
static u8 heads_top = 0xff;
static bool esper_page, esper_detail;
#define ESPER_ROWS 14
static u8 esper_list[ESPER_ROWS * 2];
static void esper_build(void)
{
    memset(esper_list, 0xff, sizeof(esper_list));
    for (u16 e = 0; e < 27; e++)
        if (espers_owned[e >> 3] >> (e & 7) & 1) esper_list[esper_order[e] - 1] = e;
}
static u8 esper_owner(u8 e)
{
    for (u16 c = 0; c < NUM_CHARS; c++) if (chars[c].esper == e) return c;
    return 0xff;
}
static bool esper_done(u8 e)
{
    u8 c = slot_ch[sel_index];
    if (c >= NUM_CHARS || chars[c].actor >= 12) return FALSE;
    const u8 *pct = &spell_pct[chars[c].actor * 54];
    bool any = FALSE;
    for (u16 k = 0; k < 5; k++) {
        u8 sp = esper_prop[e][k * 2 + 1];
        if (sp == 0xff) continue;
        if (pct[sp] != 0xff) return FALSE;
        any = TRUE;
    }
    return any;
}
#define ESP_COL_S(x) (2 + 18 * (x))
static void esper_row(u16 r, s16 y)
{
    for (u16 x = 0; x < 2 && r < ESPER_ROWS; x++) {
        u8 e = esper_list[r * 2 + x];
        if (e == 0xff) continue;
        u16 px = MENU_WIDE ? ESP_COL_S(x) * 8 : PX(x ? 17 : 3);
        txt_ink = UI_TEXT;
        put_packed(px, y, &genju_name[genju_name_ofs[e]], GENJU_NAME_SIZE);
        static const u8 ell = 0x67, done = 0xf3;
        bool d = esper_done(e), own = slot_ch[sel_index] < NUM_CHARS && chars[slot_ch[sel_index]].esper == e;
        static const u8 arrow = 0x75;
        u8 ink = txt_ink;
        if (d || own) txt_ink = UI_TEXT;
        put_codes(px + 8 * 8, y, d ? &done : own ? &arrow : &ell, 1);
        txt_ink = ink;
        num_at_x(px + 9 * 8, y, magic_prop[0x36 + e][5], 3, FALSE);
    }
    txt_ink = UI_TEXT;
}
static u8 esper_cur(void) { return esper_list[(mag_top + mag_y) * 2 + mag_x]; }
static u8 esper_pick;
static u8 esper_err_t, esper_err_o;
static u8 esper_sv[3];
static void esper_desc(void)
{
    const u8 *t = NULL;
    if (esper_err_t) {
        const u8 *nm = chars[esper_err_o].name;
        u16 n = 0;
        while (n < 6 && nm[n] != 0xff && nm[n]) n++;
        desc_now(DESC_MAGIC, nm, n, MS_GENJU_EQUIP_ERROR_MSG);
        return;
    }
    if (!esper_detail) { u8 e = esper_cur(); if (e != 0xff) t = &genju_attack_desc[genju_attack_desc_ofs[e]]; }
    else if (mag_y == 0) t = &genju_attack_desc[genju_attack_desc_ofs[esper_pick]];
    else if (mag_y <= 5) { u8 sp = esper_prop[esper_pick][(mag_y - 1) * 2 + 1]; if (sp != 0xff) t = &magic_desc[magic_desc_ofs[sp]]; }
    else { u8 b = esper_prop[esper_pick][10]; if (b < 17) t = &genju_bonus_desc[genju_bonus_desc_ofs[b]]; }
    desc_start(t, DESC_MAGIC);
}
static void draw_esper(void)
{
    u8 c = slot_ch[sel_index];
    draw_skill_char(c);
    if (!esper_detail) {
        txt_ink = INK_TEAL;
        u8 he = esper_cur(), ho = he != 0xff ? esper_owner(he) : 0xff;
        if (ho == 0xff) put_packed(PX(MT_SKILLS_GENJU_TITLE[1]), 5 * 8 - BM_Y * 8, MT_SKILLS_GENJU_TITLE + 3, 32);
        else {
            const u8 *nm = chars[ho].name;
            u16 n = 0;
            while (n < 6 && nm[n] && nm[n] != 0xff) n++;
            txt_ink = UI_TEXT;
            put_codes(PX(MT_SKILLS_GENJU_TITLE[1]), 5 * 8 - BM_Y * 8, nm, n);
        }
        txt_ink = UI_TEXT;
        if (!lst.on) for (u16 r = 0; r < MAG_ROWS; r++) esper_row(mag_top + r, MAG_CELL0 + 4 + 12 * r - BM_Y * 8);
        esper_desc();
        return;
    }
    s16 y0 = MAG_CELL0 + 4 - BM_Y * 8;
    u8 e = esper_pick;
    txt_ink = UI_TEXT;
    put_packed(PX(MT_GENJU_LEARN_RATE[1]), y0, MT_GENJU_LEARN_RATE + 3, 32);
    put_packed(PX(MT_GENJU_LEARN_PCT[1]), y0, MT_GENJU_LEARN_PCT + 3, 32);
    txt_ink = UI_TEXT;
    put_packed(PX(4), y0, &genju_name[genju_name_ofs[e]], GENJU_NAME_SIZE);
    txt_ink = UI_TEXT;
    const u8 *pct = c < NUM_CHARS && chars[c].actor < 12 ? &spell_pct[chars[c].actor * 54] : NULL;
    for (u16 k = 0; k < 5; k++) {
        u8 rate = esper_prop[e][k * 2], sp = esper_prop[e][k * 2 + 1];
        if (sp == 0xff) continue;
        s16 y = y0 + 12 * (k + 1);
        put_packed(PX(5), y, &magic_name[magic_name_ofs[sp]], MAGIC_NAME_SIZE);
        static const u8 colon = 0x61, times = 0x77, pc = 0x6d;
        put_codes(PX(5 + MAGIC_NAME_SIZE), y, &colon, 1);
        put_codes(PX(5 + MAGIC_NAME_SIZE + 3), y, &times, 1);
        num_at_x(PX(5 + MAGIC_NAME_SIZE + 4), y, rate, 2, FALSE);
        if (pct) {
            u8 v = pct[sp];
            num_at_x(PX(24), y, v == 0xff ? 100 : v, 3, FALSE);
            put_codes(PX(27), y, &pc, 1);
        }
    }
    u8 b = esper_prop[e][10];
    if (b < 17) {
        put_packed(PX(5), y0 + 12 * 6, MS_GENJU_AT_LEVEL_UP, 32);
        put_packed(PX(5 + 14), y0 + 12 * 6, &genju_bonus_name[genju_bonus_name_ofs[b]], GENJU_BONUS_NAME_SIZE);
        u8 lv = chars[c].level;
        if (c < NUM_CHARS && lv >= 1 && lv < 99 && b <= 6) {
            u8 base = b == 6 || b < 3 ? level_up_hp[lv - 1] : level_up_mp[lv - 1];
            static const u8 k[3] = { 0x1a, 0x4e, 0x80 };
            u16 add = b == 6 ? base : (u16)(base * k[b % 3] >> 8);
            if (!add) add = 1;
            static const u8 open[2] = { 0x6b, 0x6a }, close = 0x6c;
            u16 nd = add >= 100 ? 3 : add >= 10 ? 2 : 1;
            put_codes(PX(29), y0 + 12 * 6, open, 2);
            num_at_x(PX(31), y0 + 12 * 6, add, nd, FALSE);
            put_codes(PX(31 + nd), y0 + 12 * 6, &close, 1);
        }
    }
    esper_desc();
}
static void draw_magic_target(void)
{
    for (u16 sl = 0; sl < 4; sl++) draw_char_block(sl);
    u8 id = MLIST[mag_pick];
    txt_ink = UI_TEXT;
    px_dx -= TGT_LDX;
    mtext(MT_SKILLS_MP_NEEDED);
    mtext(MT_SKILLS_MP_NEEDED_2);
    put_packed(PX(2), layer_y(ML_BG3A, 3 * 8) - BM_Y * 8, &magic_name[magic_name_ofs[id]], MAGIC_NAME_SIZE);
    mnum(ML_BG3A, 3, 7, mp_cost(slot_ch[sel_index], id), 2, FALSE);
    px_dx += TGT_LDX;
}

extern const u8 blitz_code[8][6];
u8 blitz_known(const Char *c);
extern const char *const blitz_name[];
#define BLITZ_DX (MENU_WIDE ? 4 : 0)
#define BLITZ_RDX (MENU_WIDE ? -1 : 0)
static u8 blitz_sel;
static void blitz_input(u8 k, u16 x, s16 y)
{
    u8 buf[8], m = 0, n = 0;
    bool six = pad_six();
    for (; n < 6 && blitz_code[k][n]; n++) {
        u8 b = blitz_code[k][n];
        if (b == (8 | 1)) b = 8;
        if (k == 2 && !six && n < 2) b = 16 | 32;
        buf[m++] = 0xc0 + ((b & 1) ? 7 : (b & 2) ? 8 : (b & 4) ? 9 : (b & 8) ? 10 : ((b & 16) && (b & 32)) ? 0 :
                           (b & 16) ? (six ? 3 : 0) : (six ? 4 : 0));
    }
    buf[m++] = 0xc0 + 2;
    put_codes(x, y, buf, m);
}
static void draw_blitz(void)
{
    u8 c = slot_ch[sel_index];
    draw_skill_char(c);
    u8 known = blitz_known(&chars[c]);
    for (u16 k = 0; k < 8; k++) {
        if (!(known >> k & 1)) continue;
        s16 y = 116 + 24 * (k >> 1) - BM_Y * 8;
        if (MENU_WIDE) {
            u16 x = PX((k & 1) ? 18 + BLITZ_RDX : 4 - BLITZ_DX);
            put(x, y, blitz_name[k]);
            blitz_input(k, x + 10 * 8 + 4, y);
        } else blitz_input(k, PX(k & 1 ? 18 : 4), y);
    }
    u8 sel = blitz_sel;
    desc_start(sel < 8 && (known >> sel & 1) ? &blitz_desc[blitz_desc_ofs[sel]] : NULL, DESC_SKILL);
    txt_ink = INK_TEAL;
    put_packed(PX(MT_SKILLS_BLITZ_TITLE[1]), 5 * 8 - BM_Y * 8, MT_SKILLS_BLITZ_TITLE + 3, 32);
    txt_ink = UI_TEXT;
}
static bool mag_a_used;
static bool rage_page;
#define RAGE_ROWS 128
static bool lore_page;
#define LORE_ROWS 24
#define LST_COLS() (rage_page || esper_page ? 2 : lore_page ? 1 : MAG_COLS)
#define LST_MAX() (rage_page ? RAGE_ROWS - MAG_ROWS : lore_page ? LORE_ROWS - MAG_ROWS : esper_page ? (ESPER_ROWS > MAG_ROWS ? ESPER_ROWS - MAG_ROWS : 0) : MAG_MAX_TOP)
extern u8 known_lore[3];
static bool lore_known(u16 k) { return k < LORE_ROWS && (known_lore[k >> 3] >> (k & 7) & 1); }
static void lore_row(u16 r, s16 y)
{
    if (!lore_known(r)) return;
    static const u8 ell = 0x67;
    u16 px = PX(3), n = 10;
    const u8 *nm = &attack_name_tbl[(0x8b + r) * 10];
    while (n && nm[n - 1] == 0xff) n--;
    txt_ink = UI_TEXT;
    put_codes(px, y, nm, n);
    put_codes(px + 10 * 8, y, &ell, 1);
    num_at_x(px + 11 * 8, y, mp_cost(slot_ch[sel_index], 0x8b + r), 3, FALSE);
}
static void lore_desc_show(void)
{
    u16 k = mag_top + mag_y;
    desc_start(lore_known(k) ? &lore_desc[lore_desc_ofs[k]] : NULL, DESC_MAGIC);
}
static void draw_lore(void)
{
    draw_skill_char(slot_ch[sel_index]);
    if (!lst.on) for (u16 r = 0; r < MAG_ROWS; r++) lore_row(mag_top + r, MAG_CELL0 + 4 + 12 * r - BM_Y * 8);
    lore_desc_show();
    txt_ink = INK_TEAL;
    put_packed(PX(MT_SKILLS_LORE_TITLE[1]), 5 * 8 - BM_Y * 8, MT_SKILLS_LORE_TITLE + 3, 32);
    txt_ink = UI_TEXT;
}
static u8 mag_move(void)
{
    u8 r = 0;
    bool a3 = !pad_six() && (pad_prev & BUTTON_A);
    bool pu = (pad_rep & BUTTON_Y) || (a3 && (pad_rep & BUTTON_LEFT)), pd = (pad_rep & BUTTON_Z) || (a3 && (pad_rep & BUTTON_RIGHT));
    if (pu || pd) {
        if (a3) mag_a_used = TRUE;
        u8 t = pu ? (mag_top > MAG_ROWS ? mag_top - MAG_ROWS : 0) : min(mag_top + MAG_ROWS, LST_MAX());
        if (t == mag_top) return 0;
        mag_top = t;
        sfx_menu(SFX_CURSOR);
        return 2;
    }
    if (pad_rep & BUTTON_UP) {
        if (mag_y) { mag_y--; r = 1; }
        else if (mag_top) { mag_top--; r = 2; }
        if (r) sfx_menu(SFX_CURSOR);
        return r;
    }
    if (pad_rep & BUTTON_DOWN) {
        if (mag_y != MAG_ROWS - 1) { mag_y++; r = 1; sfx_menu(SFX_CURSOR); }
        else {
            if (mag_top != LST_MAX()) { mag_top++; r = 2; sfx_menu(SFX_CURSOR); }
            return r;
        }
    }
    u8 m = 0;
    if (pad_rep & BUTTON_LEFT) {
        if (mag_x) { mag_x--; m = 1; }
        else if (mag_y) { mag_y--; mag_x = LST_COLS() - 1; m = 1; }
        else if (mag_top) { mag_top--; mag_x = LST_COLS() - 1; m = 2; }
    } else if (pad_rep & BUTTON_RIGHT) {
        if (mag_x != LST_COLS() - 1) { mag_x++; m = 1; }
        else if (mag_y != MAG_ROWS - 1) { mag_x = 0; mag_y++; m = 1; }
        else if (mag_top != LST_MAX()) { mag_top++; mag_x = 0; m = 2; }
    }
    if (m) sfx_menu(SFX_CURSOR);
    return max(r, m);
}
static bool can_cast(u8 id, const Char *t)
{
    u8 s1 = t->status1;
    if (s1 & 0x80) return id == 0x30 || id == 0x31;
    if (id >= 0x2d && id <= 0x2f) return !(s1 & 0xc2) && t->hp < char_max(t, FALSE);
    if (id == 0x32) return s1 & 0x04;
    if (id == 0x33) return s1 & 0x45;
    if (id == 0x22) return !(t->status4 & 0x80);
    if (id == 0x2c) return ((s1 & 0x7f) | t->status4) & 0x90;
    if (id == 0x23) return TRUE;
    return FALSE;
}
static void cast_effect(u8 from, u8 to, u8 id, bool half)
{
    Char *a = &chars[from], *t = &chars[to];
    if (id < 0x2d || id > 0x2f) {
        const u8 *mp = magic_prop[id];
        u8 mode = (mp[4] & 0x0c) >> 2;
        if (mp[4] & 0x80)
            { const u16 m = char_max(t, FALSE); t->hp = min(t->hp + (mulu_hw(m, mp[6]) >> 4), m); }
        if (mode == 0) { t->status1 |= mp[10]; t->status4 |= mp[13]; }
        else if (mode == 1) { t->status1 &= ~mp[10]; t->status4 &= ~mp[13]; }
        else { t->status1 ^= mp[10]; t->status4 ^= mp[13]; }
        return;
    }
    EquipStats st;
    update_equip(a, &st);
    u8 pw = magic_prop[id][6];
    u32 d = pw * 4 + (mulu_hw(mulu_hw(a->level, st.mag), pw) >> 5);
    if (half) d >>= 1;
    t->hp = min(t->hp + d, char_max(t, FALSE));
}
static void multi_hands(bool on)
{
    static const u8 spr[4] = { 0, 1, 2, HAND4_SPR };
    const u8 link[4] = { 1, 2, 3, sti_n ? STI_SPR : 0 };
    bool vis = on && !((game_frame >> 1) & 1);
    for (u16 s = 0; s < 4; s++) {
        bool v = vis && char_pos[s * 2];
        VDP_setSpriteFull(spr[s], v ? char_pos[s * 2] : -32, v ? char_pos[s * 2 + 1] + 1 - 2 : -32, SPRITE_SIZE(2, 2),
                          TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_HAND), link[s]);
    }
}
u8 cfg_battle = 0x2a, cfg_menu, cfg_ctrl = CFG_DASH_OFF;

#define CFG_ROWS 14
static u8 *const cfg_byte[CFG_ROWS] = { &cfg_battle, 0, 0, &cfg_battle, &cfg_menu, &cfg_ctrl, &cfg_menu, &cfg_menu, &cfg_ctrl,
                                   &cfg_menu, &cfg_menu, &cfg_menu, 0, 0 };
static const u8 cfg_bit[CFG_ROWS] = { 0x08, 0, 0, 0x80, 0x80, CFG_DASH_OFF, 0x40, 0x10, 0x80, 0x01, CFG_AUTOSAVE_OFF, CFG_CD_OFF, 0, 0 };
#define CFG_CD 11
#define CFG_BEAST 12
#define CFG_MUSIC 13
#ifndef CFG_PITCH
#define CFG_PITCH 12
#endif
#define CFG_FIT ((212 - 36 - 8) / CFG_PITCH + 1)
#define CFG_VIS (CFG_ROWS < CFG_FIT ? CFG_ROWS : CFG_FIT)
static u8 cfg_top;
static bool cfg_shown(u16 k) { return k >= cfg_top && k < cfg_top + CFG_VIS; }
static s16 cfg_dy(u16 k) { return CFG_PITCH * ((s16)k - cfg_top) - 16 * (s16)k - 1; }
static const u8 cfg_cd_on[6] = { 0x00, 0x0E, 0x1B, 0x2E, 0x47, 0x00 }, cfg_cd_off[7] = { 0x00, 0x16, 0x1B, 0x2E, 0x3F, 0x3F, 0x00 };
static const u8 cfg_win_label[10] = { 0x00, 0x03, 0x17, 0x36, 0x42, 0x47, 0x3D, 0x48, 0x50, 0x00 };
static const u8 cfg_win_1[5] = { 0x00, 0x0E, 0x17, 0x55, 0x00 }, cfg_win_2[5] = { 0x00, 0x16, 0x17, 0x56, 0x00 };
#define CFG_CX (MENU_WIDE ? 8 : 0)
#define CFG_HX (0x60 + CFG_CX)
static const u8 cfg_cur_pos[CFG_ROWS * 2] = { CFG_HX, 0x21, CFG_HX, 0x31, CFG_HX, 0x41, CFG_HX, 0x51, CFG_HX, 0x61, CFG_HX, 0x71,
                                    CFG_HX, 0x81, CFG_HX, 0x91, CFG_HX, 0xA1, CFG_HX, 0xB1, CFG_HX, 0xC1, CFG_HX, 0xD1, CFG_HX, 0xE1, CFG_HX, 0xF1 };
static const u8 cfg_cur_prop[5] = { 0x81, 0x00, 0x00, 0x01, CFG_ROWS };
static u8 cfg_cur_ram[CFG_ROWS * 2];
#define CFG_ROW(sel) (sel)
static void cfg_mtext(const u8 *t) { mtext_dx(t, t[1] >= 0x0e ? CFG_CX : 0); }
static const u8 cfg_dash_label[8] = { 0x00, 0x03, 0x0F, 0x23, 0x3A, 0x4C, 0x41, 0x00 };
static const u8 cfg_dash_on[6] = { 0x00, 0x0E, 0x0F, 0x2E, 0x47, 0x00 };
static const u8 cfg_dash_off[7] = { 0x00, 0x16, 0x0F, 0x2E, 0x3F, 0x3F, 0x00 };
static const u8 cfg_auto_label[12] = { 0x00, 0x03, 0x19, 0x20, 0x4E, 0x4D, 0x48, 0x4C, 0x3A, 0x4F, 0x3E, 0x00 };
static const u8 cfg_auto_on[6] = { 0x00, 0x0E, 0x19, 0x2E, 0x47, 0x00 }, cfg_auto_off[7] = { 0x00, 0x16, 0x19, 0x2E, 0x3F, 0x3F, 0x00 };
static const u8 *const cfg_text[CFG_ROWS][2] = {
    { MT_CONFIG_ACTIVE, MT_CONFIG_WAIT }, { 0, 0 }, { 0, 0 }, { MT_CONFIG_CMD_WINDOW, MT_CONFIG_CMD_SHORT },
    { MT_CONFIG_GAUGE_ON, MT_CONFIG_GAUGE_OFF }, { cfg_dash_on, cfg_dash_off },
    { MT_CONFIG_RESET, MT_CONFIG_MEMORY }, { MT_CONFIG_OPTIMUM, MT_CONFIG_EMPTY },
    { MT_CONFIG_CTRL_SINGLE, MT_CONFIG_CTRL_MULTI }, { cfg_win_1, cfg_win_2 }, { cfg_auto_on, cfg_auto_off },
    { cfg_cd_on, cfg_cd_off }, { 0, 0 }, { 0, 0 } };
static void cfg_mtext_k(const u8 *t, u16 k)
{
    put_packed(PX(t[1]) + (t[1] >= 0x0e ? CFG_CX : 0) + (t[0] < ML_BG2A ? bg1_dx : 0),
               layer_y(t[0], LAYER_ROW(t[0], t[2]) + cfg_dy(k)) - BM_Y * 8, t + 3, 32);
}
static u8 cfg_row;
static u8 main_mem;
#define CFG_CUR_MEM (cfg_menu & 0x40)
static struct { u8 item, item_top, skill[4], mag[4], mag_y[4]; } cur_mem;
static void mag_goto(u8 k, u8 y);
static void draw_config(void)
{
    static const u8 *const teal[] = { MT_CONFIG_BATTLE_MODE, MT_CONFIG_BATTLE_SPEED, MT_CONFIG_MSG_SPEED,
        MT_CONFIG_CMD_SET, MT_CONFIG_GAUGE, cfg_dash_label, MT_CONFIG_REEQUIP,
        MT_CONFIG_CONTROLLER, MT_CONFIG_CURSOR };
    txt_ink = INK_TEAL;
    if (MENU_WIDE) {
        static const char *const full[CFG_ROWS] = { "Battle Mode", "Battle Speed", "Message Speed", "Command Set", "Gauge",
                                              "Dash", "Cursor", "Reequip", "Controller", "Window", "Autosave", "CD Music", "Bestiary", "Music Player" };
        for (u16 k = 0; k < CFG_ROWS; k++) {
            if (!cfg_shown(k)) continue;
            txt_ink = k == CFG_CD && !mdplus_on ? INK_GRAY : INK_TEAL;
            put(PX(3) - 32, layer_y(ML_BG1A, (5 + 2 * k) * 8 + cfg_dy(k)) - BM_Y * 8, full[k]);
        }
        txt_ink = INK_TEAL;
    } else {
        for (u16 k = 0; k < sizeof(teal) / sizeof(teal[0]); k++) cfg_mtext(teal[k]);
        cfg_mtext(cfg_win_label);
        cfg_mtext(cfg_auto_label);
    }
    mtext_dx(MT_CONFIG_TITLE, TITLE_DX(16));
    txt_ink = UI_TEXT;
    if (!MENU_WIDE) { mtext(MT_CONFIG_FAST); mtext(MT_CONFIG_SLOW); }
    for (u16 r = 0; r < CFG_ROWS; r++) {
        if (!cfg_shown(r)) continue;
        if (r >= CFG_BEAST || (r == CFG_CD && !mdplus_on)) {
            txt_ink = r >= CFG_BEAST ? UI_TEXT : INK_GRAY;
            put(PX(cfg_cd_on[1]) + CFG_CX, layer_y(ML_BG1A, (5 + 2 * r) * 8) + cfg_dy(r) - BM_Y * 8, r >= CFG_BEAST ? "Open" : "None");
            txt_ink = UI_TEXT;
            continue;
        }
        if (r == 1 || r == 2) {
            const u8 *t = r == 1 ? MT_CONFIG_BATTLE_SPEED_NUM : MT_CONFIG_MSG_SPEED_NUM;
            u8 v = r == 1 ? cfg_battle & 7 : (cfg_battle >> 4) & 7, d = 0x55 + v;
            if (MENU_WIDE) {
                s16 y = layer_y(t[0], LAYER_ROW(t[0], t[2]) + cfg_dy(r)) - BM_Y * 8;
                u16 x = PX(t[1]) + CFG_CX;
                static const u8 ball = 0x88;
                txt_ink = INK_TEAL;
                put(x, y, "Fast");
                for (u16 k = 0; k < 6; k++) {
                    txt_ink = k <= v ? UI_TEXT : INK_GRAY;
                    put_codes(x + 40 + 8 * k, y, &ball, 1);
                }
                txt_ink = INK_TEAL;
                put(x + 40 + 8 * 6 + 8, y, "Slow");
                txt_ink = UI_TEXT;
                continue;
            }
            txt_ink = INK_GRAY;
            mtext_dx(t, CFG_CX);
            txt_ink = UI_TEXT;
            put_codes(PX(t[1] + 2 * v) + CFG_CX, layer_y(t[0], LAYER_ROW(t[0], t[2])) - BM_Y * 8, &d, 1);
            continue;
        }
        if (r == 8) {
            static const u8 pad_text[3][9] = {
                { 0x00, 0x0e, 0x15, 0x20, 0x4e, 0x4d, 0x48, 0 },
                { 0x00, 0x13, 0x15, 0x57, 0x64, 0x21, 0x4d, 0x47, 0 },
                { 0x00, 0x19, 0x15, 0x5a, 0x64, 0x21, 0x4d, 0x47, 0 } };
            for (u16 k = 0; k < 3; k++) {
                txt_ink = k == ((cfg_ctrl >> 5) & 3) ? UI_TEXT : INK_GRAY;
                cfg_mtext_k(pad_text[k], r);
            }
            continue;
        }
        bool on = *cfg_byte[r] & cfg_bit[r];
        txt_ink = on ? INK_GRAY : UI_TEXT;
        cfg_mtext_k(cfg_text[r][0], r);
        txt_ink = on ? UI_TEXT : INK_GRAY;
        cfg_mtext_k(cfg_text[r][1], r);
    }
    txt_ink = UI_TEXT;
}
static void render(u8 mask);
static void menu_bands(void);
static void change_config(u8 r, bool right)
{
    if (r >= CFG_BEAST) return;
    if (r == CFG_CD && !mdplus_on) { sfx_menu(SFX_ERROR); return; }
    sfx_menu(SFX_CURSOR);
    if (r == 1 || r == 2) {
        u8 sh = r == 1 ? 0 : 4, v = (cfg_battle >> sh) & 7;
        if (right ? v == 5 : v == 0) return;
        v += right ? 1 : -1;
        cfg_battle = (cfg_battle & ~(7 << sh)) | v << sh;
    } else if (r == 8) {
        u8 v = (cfg_ctrl >> 5) & 3;
        if (right ? v == 2 : v == 0) return;
        cfg_ctrl = (cfg_ctrl & ~0xe0) | (v + (right ? 1 : -1)) << 5;
    } else if (right) *cfg_byte[r] |= cfg_bit[r];
    else *cfg_byte[r] &= ~cfg_bit[r];
    if (r == 9) menu_bands();
    if (r == 11) sound_set_cd(!(cfg_menu & CFG_CD_OFF));
    if (r == 6) { main_mem = 0; memset(&cur_mem, 0, sizeof(cur_mem)); }
    render(0x0f);
}
static void cfg_hand(void)
{
    for (u16 k = 0; k < CFG_ROWS; k++) {
        cfg_cur_ram[2 * k] = cfg_cur_pos[2 * k];
        cfg_cur_ram[2 * k + 1] = cfg_cur_pos[2 * k + 1] + cfg_dy(k);
    }
}
static bool cfg_follow(u8 y)
{
    u8 top = cfg_top;
    if (y < cfg_top) cfg_top = y;
    if (y >= cfg_top + CFG_VIS) cfg_top = y - CFG_VIS + 1;
    cfg_hand();
    return top != cfg_top;
}
static void item_line(u16 x, s16 y, u8 id);
static void hand_px(s16 x, s16 y);
static void list_arrow(u8 top, u8 max, u16 speed_y, u8 speed_x);
extern u8 veldt_bits[64];

static void put_hint(u16 x, s16 y, const char *h)
{
    u8 c[40], k = 0;
    for (; *h && k < sizeof(c); h++) c[k++] = (u8)*h >= 0xf0 ? (u8)*h : ascii_ff6(*h);
    put_codes(x, y, c, k);
}
u8 met_bits[48];
#define BL ((u16 *)(arena + 0x1800))
#define BL_MAX 384
#define BEAST_ROWS 15
#define BEAST_CELL0 32
#define SX(x) ((x) - BM_X * 8)
#define SY(y) ((y) - BM_Y * 8)
static u16 bl_n, bl_sel;
static u8 bl_top, bl_page;
static bool met(u16 id) { return met_bits[id >> 3] >> (id & 7) & 1; }
static const u16 beast_skip[] = { 273, 276, 277, 377, 271, 282, 310, 311 };
static u16 beast_build(void)
{
    const MonsterDef *d = monster_defs;
    u16 m = 0;
    bl_n = 0;
    for (u16 k = 0; k < NUM_MONSTER_DEFS && bl_n < BL_MAX; k++, d++) {
        if (!d->name[0]) continue;
        u16 j = 0;
        while (j < sizeof(beast_skip) / sizeof(beast_skip[0]) && beast_skip[j] != d->id) j++;
        if (j < sizeof(beast_skip) / sizeof(beast_skip[0])) continue;
        BL[bl_n++] = k;
        if (met(d->id)) m++;
    }
    return m;
}
static u8 beast_rows(void) { return (bl_n + 1) >> 1; }
static u8 beast_max(void) { return beast_rows() > BEAST_ROWS ? beast_rows() - BEAST_ROWS : 0; }
static u16 name_len(const u8 *s, u16 n) { u16 k = 0; while (k < n && s[k] && s[k] != 0xff) k++; return k; }
static void beast_row(u16 r, s16 y)
{
    for (u16 c = 0; c < 2; c++) {
        u16 i = r * 2 + c, x = SX(c ? 184 : 40);
        if (i >= bl_n) break;
        const MonsterDef *d = &monster_defs[BL[i]];
        bool m = met(d->id);
        txt_ink = m ? INK_TEAL : INK_GRAY;
        num_at_x(x, y, d->id + 1, 3, TRUE);
        if (m) { txt_ink = UI_TEXT; put_codes(x + 32, y, d->name, name_len(d->name, 10)); }
        else put(x + 32, y, "-----");
    }
    txt_ink = UI_TEXT;
}
static void draw_beast(void)
{
    u16 m = beast_build();
    txt_ink = INK_TEAL;
    put(SX(16), SY(8), "Bestiary");
    put(SX(136), SY(8), "Defeated");
    put(SX(232), SY(8), "of");
    txt_ink = UI_TEXT;
    num_at_x(SX(200), SY(8), m, 3, FALSE);
    num_at_x(SX(256), SY(8), bl_n, 3, FALSE);
}
static void beast_marks(void)
{
    hand_px((bl_sel & 1 ? 164 : 20) - mx * 8, BEAST_CELL0 + 12 * ((bl_sel >> 1) - bl_top));
    u8 mt = beast_max();
    list_arrow(bl_top, mt, mt ? divu_hw(160u * 256, mt) : 0, 36);
}
static void lst_scroll(u8 top);
static void lst_line(s16 k);
static void beast_follow(void)
{
    u8 r = bl_sel >> 1;
    if (r < bl_top) bl_top = r;
    if (r >= bl_top + BEAST_ROWS) bl_top = r - BEAST_ROWS + 1;
}
static void beast_move(void)
{
    const s16 pg = BEAST_ROWS * 2;
    s16 d = 0;
    bool a3 = !pad_six() && (pad_prev & BUTTON_A);
    if ((a3 && (pad_rep & BUTTON_LEFT)) || (pad_rep & BUTTON_Y)) d = -pg;
    else if ((a3 && (pad_rep & BUTTON_RIGHT)) || (pad_rep & BUTTON_Z)) d = pg;
    else if (pad_rep & BUTTON_UP) d = -2;
    else if (pad_rep & BUTTON_DOWN) d = 2;
    else if (pad_rep & BUTTON_LEFT) d = -1;
    else if (pad_rep & BUTTON_RIGHT) d = 1;
    if (!d) return;
    s16 sel = (s16)bl_sel + d;
    if (d == pg || d == -pg) {
        s16 top = bl_top + (d > 0 ? BEAST_ROWS : -BEAST_ROWS), mt = beast_max();
        bl_top = top < 0 ? 0 : top > mt ? mt : top;
        sel = sel < 0 ? 0 : sel >= (s16)bl_n ? (s16)bl_n - 1 : sel;
    }
    if (sel < 0 || sel >= (s16)bl_n || sel == (s16)bl_sel) return;
    sfx_menu(SFX_CURSOR);
    bl_sel = sel;
    beast_follow();
    lst_scroll(bl_top);
}

#define MUS (arena + 0x1800)
static u8 mus_n, mus_sel, mus_top;
static u8 mus_play;
static bool mus_touched;
static void mus_build(void)
{
    mus_n = 0;
    for (u16 id = 1; id < NUM_SONGS; id++) if (song_title[id]) MUS[mus_n++] = id;
}
static u8 mus_max(void) { return mus_n > BEAST_ROWS ? mus_n - BEAST_ROWS : 0; }
static void mus_row(u16 r, s16 y)
{
    if (r >= mus_n) return;
    u8 id = MUS[r], hx[2] = { id >> 4, id & 15 };
    for (u16 k = 0; k < 2; k++) hx[k] = hx[k] < 10 ? 0x54 + hx[k] : 0x20 + hx[k] - 10;
    txt_ink = INK_TEAL;
    put_codes(SX(40), y, hx, 2);
    txt_ink = UI_TEXT;
    put(SX(64), y, song_title[id]);
    if (id == mus_play) { static const u8 ball = 0x88; put_codes(SX(280), y, &ball, 1); }
}
static void draw_music(void)
{
    txt_ink = INK_TEAL;
    put(SX(16), SY(8), !mdplus_on ? "Music Player" : mdplus_enabled ? "CD Music On" : "CD Music Off");
    txt_ink = UI_TEXT;
    put_hint(SX(152), SY(8), "\xf2" "Play  " "\xf0" "Stop  " "\xf1" "Back");
}
static void mus_marks(void)
{
    hand_px(20 - mx * 8, BEAST_CELL0 + 12 * (mus_sel - mus_top));
    u8 mt = mus_max();
    list_arrow(mus_top, mt, mt ? divu_hw(160u * 256, mt) : 0, 36);
}
static void mus_follow(void)
{
    if (mus_sel < mus_top) mus_top = mus_sel;
    if (mus_sel >= mus_top + BEAST_ROWS) mus_top = mus_sel - BEAST_ROWS + 1;
}
static void mus_move(void)
{
    s16 sel = mus_sel, last = mus_n - 1;
    if (pad_rep & BUTTON_UP) sel = sel ? sel - 1 : last;
    else if (pad_rep & BUTTON_DOWN) sel = sel < last ? sel + 1 : 0;
    else if (pad_rep & BUTTON_Y) sel = max(sel - BEAST_ROWS, 0);
    else if (pad_rep & BUTTON_Z) sel = min(sel + BEAST_ROWS, last);
    if (sel == mus_sel) return;
    sfx_menu(SFX_CURSOR);
    mus_sel = sel;
    mus_follow();
    lst_scroll(mus_top);
}
static void mus_mark(u8 id)
{
    u8 was = mus_play;
    if (id == was) return;
    mus_play = id;
    for (u16 r = mus_top; r < mus_top + BEAST_ROWS && r < mus_n; r++) if (MUS[r] == was || MUS[r] == id) lst_line(r);
}
static void mus_back(void)
{
    if (mus_touched) sound_put_back();
    mus_touched = FALSE;
}
extern const u8 ai_cmd_size[16];
#define BC_MOVES (arena + 0x1300)

static u16 beast_moves(const MonsterDef *d)
{
    const u8 *s = d->ai;
    u8 *out = BC_MOVES;
    u16 n = 0;
    for (u16 ends = 0; ends < 2; ) {
        u8 op = *s;
        if (op == 0xff) { ends++; s++; continue; }
        const u8 *a = op == 0xf0 ? s + 1 : s;
        for (u16 k = op == 0xf0 ? 3 : op < 0xf0 ? 1 : 0; k; k--, a++) {
            u16 j = 0;
            if (*a == 0xee || *a == 0xfe || (d->id == 266 && *a < 54)) continue;
            while (j < n && out[j] != *a) j++;
            if (j == n && n < 24) out[n++] = *a;
        }
        s += op < 0xf0 ? 1 : ai_cmd_size[op - 0xf0];
    }
    return n;
}
static void bc_num(u16 x, s16 y, const char *lab, u32 v, u16 n, u16 w)
{
    txt_ink = INK_TEAL;
    put(x, y, lab);
    txt_ink = UI_TEXT;
    num_at_x(x + w - n * 8, y, v, n, FALSE);
}
static void bc_elem(u16 y, const char *lab, u8 bits)
{
    txt_ink = INK_TEAL;
    put(SX(160), SY(y), lab);
    txt_ink = INK_GRAY;
    if (!bits) put(SX(212), SY(y), "-");
    txt_ink = UI_TEXT;
    for (u16 e = 0, x = 208; e < 8; e++) {
        if (!(bits << e & 0x80) || det_nspr >= DET_NSPR) continue;
        det_x[det_nspr] = x - MENU_DX * 8; det_y[det_nspr] = y - 4; det_e[det_nspr++] = e;
        x += 12;
    }
}
static void bc_item(u16 x, s16 y, u8 id)
{
    if (id != 0xff) { item_line(x, y, id); return; }
    txt_ink = INK_GRAY;
    put(x + 8, y, "Nothing");
    txt_ink = UI_TEXT;
}
static void draw_bcard(void)
{
    const MonsterDef *d = &monster_defs[BL[bl_sel]];
    det_nspr = 0;
    txt_ink = INK_TEAL;
    num_at_x(SX(16), SY(8), d->id + 1, 3, TRUE);
    txt_ink = UI_TEXT;
    put_codes(SX(48), SY(8), d->name, name_len(d->name, 10));
    bc_num(SX(160), SY(8), "LV", d->level, 2, 40);
    static const u8 pg[2][7] = { { 0xc7, 0x7f, 0x55, 0x60, 0x56, 0x7f, 0xc8 }, { 0xc7, 0x7f, 0x56, 0x60, 0x56, 0x7f, 0xc8 } };
    put_codes(SX(248), SY(8), pg[bl_page], 7);
    if (!bl_page) {
        bc_num(SX(160), SY(36), "HP", d->hp, 5, 72);      bc_num(SX(240), SY(36), "MP", d->mp, 5, 64);
        bc_num(SX(160), SY(48), "Exp", d->exp, 5, 72);    bc_num(SX(240), SY(48), "Gil", d->gil, 5, 64);
        bc_num(SX(160), SY(60), "Attack", d->atk, 3, 72); bc_num(SX(240), SY(60), "Def", d->def, 3, 64);
        bc_num(SX(160), SY(72), "Magic", d->mag, 3, 72);  bc_num(SX(240), SY(72), "MDef", d->mdef, 3, 64);
        bc_num(SX(160), SY(84), "Speed", d->speed, 3, 72); bc_num(SX(240), SY(84), "Evade", d->evade, 3, 64);
        bc_elem(104, "Weak", d->weak);
        bc_elem(124, "Absorb", d->absorb);
        bc_elem(144, "Immune", d->nul);
        txt_ink = INK_TEAL;
        put(SX(72), SY(176), "Common");
        put(SX(192), SY(176), "Rare");
        put(SX(16), SY(188), "Steal");
        put(SX(16), SY(200), "Drop");
        txt_ink = UI_TEXT;
        for (u16 k = 0; k < 2; k++) {
            bc_item(SX(64), SY(188 + 12 * k), d->items[2 * k + 1]);
            bc_item(SX(184), SY(188 + 12 * k), d->items[2 * k]);
        }
        return;
    }
    static const u8 col[3] = { SX(24), SX(120), SX(216) };
    s16 y = SY(36);
    const u16 *pl = bestiary_place[BL[bl_sel]];
    if (pl[0] != 0xffff) {
        txt_ink = INK_TEAL;
        put(SX(16), y, "Found in");
        txt_ink = UI_TEXT;
        for (u16 k = 0; k < 2 && pl[k] != 0xffff; k++, y += 12) {
            if (pl[k] & 0x8000) put(SX(96), y, world_names[pl[k] & 3]);
            else {
                s16 i = game_map_index(pl[k] & 0x1ff);
                if (i >= 0) put_place(SX(96), y, game_area_titles[i]);
            }
        }
        if (pl[1] != 0xffff && pl[1] & 0x4000) { put(SX(96), y, "..."); y += 12; }
        y += 4;
    }
    u16 n = beast_moves(d), c = 0;
    txt_ink = INK_TEAL;
    put(SX(16), y, "Moves");
    txt_ink = UI_TEXT;
    y += 12;
    for (u16 k = 0; k < n; k++) {
        u8 id = BC_MOVES[k];
        const u8 *nm = id == 0xef ? d->special_name : &attack_name_tbl[(u16)(id * 10)];
        u16 len = name_len(nm, 10);
        if (!len) continue;
        put_codes(col[c], y, nm, len);
        if (++c == 3) { c = 0; y += 12; }
    }
    if (!n) { txt_ink = INK_GRAY; put(col[0], y, "Fight only"); c = 1; }
    if (c) y += 12;
    y += 8;
    txt_ink = INK_TEAL;
    put(SX(16), y, "Status Immunities:");
    txt_ink = UI_TEXT;
    y += 12;
    static const char *const st[24] = { "Dark", "Zombie", "Poison", 0, "Vanish", "Imp", "Petrify", "Death", "Condemned", 0, "Image",
        "Mute", "Berserk", "Muddle", "Seizure", "Sleep", "Dance", "Regen", "Slow", "Haste", "Stop", "Shell", "Safe", "Reflect" };
    c = 0; n = 0;
    for (u16 b = 0; b < 3; b++)
        for (u16 k = 0, v = d->prop[20 + b]; k < 8; k++, v >>= 1) {
            if (!(v & 1) || !st[b * 8 + k]) continue;
            put(col[c], y, st[b * 8 + k]);
            n++;
            if (++c == 3) { c = 0; y += 12; }
        }
    if (!n) { txt_ink = INK_GRAY; put(col[0], y, "None"); }
    txt_ink = UI_TEXT;
}
void mon_pic_send(const u8 *ix, const u32 *tl, const MonPiece *pc, u16 npc, u16 size);
_Static_assert(MON_CACHE <= 0x1300 && MON_PC_MAX <= 16, "the bestiary's picture: the arena, the portraits' sprites");
#define BC_SPR 3
static void beast_pic(bool show)
{
    const MonsterGfx *g = &monster_gfx[monster_defs[BL[bl_sel]].gfx];
    u16 np = show ? g->npc : 0, t = det_t + 32;
    s16 x0 = 256, y0 = 256, x1 = 0, y1 = 0;
    for (u16 k = 0; k < np; k++) {
        const MonPiece *p = &g->pc[k];
        s16 xe = p->x + 8 + ((p->size & 0x0c) << 1), ye = p->y + 8 + ((p->size & 3) << 3);
        if (p->x < x0) x0 = p->x;
        if (p->y < y0) y0 = p->y;
        if (xe > x1) x1 = xe;
        if (ye > y1) y1 = ye;
    }
    if (np) {
        bank7_lend(7);
        const u32 *tl = g->tiles;
        if (g->packed) { tilelz_unpack(g->packed, arena, btl_lz_dict); tl = (const u32 *)arena; }
        memcpy(pal_cur + 32, g->pal, 32);
        SYS_disableInts();
        *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR((u32)t << 5);
        mon_pic_send(g->ix, tl, g->pc, np, g->size);
        SYS_enableInts();
        bank7_back(7);
        pal_changed();
    }
    x0 = 80 - ((x0 + x1) >> 1) - mx * 8;
    y0 = 96 - ((y0 + y1) >> 1);
    for (u16 k = 0; k < 16; k++) {
        const MonPiece *p = &g->pc[k];
        if (k < np) VDP_setSpriteFull(BC_SPR + k, x0 + p->x, y0 + p->y, p->size, TILE_ATTR_FULL(PAL2, 1, 0, 0, t + p->tile), BC_SPR + k + 1);
        else VDP_setSpriteFull(BC_SPR + k, -48, -48, SPRITE_SIZE(1, 1), 0, BC_SPR + k + 1);
    }
}
static void render(u8 mask);
static void beast_card(bool whole)
{
    if (whole) set_screen(SCR_BCARD); else render(0x0f);
    beast_pic(!bl_page);
    det_sprites();
}
static bool beast_step(s16 d)
{
    s16 i = (s16)bl_sel;
    do i += d; while (i >= 0 && i < (s16)bl_n && !met(monster_defs[BL[i]].id));
    if (i < 0 || i >= (s16)bl_n) return FALSE;
    bl_sel = i;
    beast_follow();
    return TRUE;
}
static void beast_load(const u8 *d)
{
    memcpy(met_bits, d, sizeof(met_bits));
    const Formation *f = formations;
    for (u16 k = 0; k < NUM_FORMATIONS; k++, f++) {
        if (f->id >= 0x200 || !(veldt_bits[f->id >> 3] >> (f->id & 7) & 1)) continue;
        for (u16 j = 0; j < f->n; j++) {
            if (!(f->shown >> j & 1)) continue;
            u16 id = monster_defs[f->mon[j]].id;
            met_bits[id >> 3] |= 1 << (id & 7);
        }
    }
}
#define INK_YELLOW 15

#define EQ_LIST_X (MENU_WIDE ? PX(-1) : PX(2))
#define EQ_DS (MENU_WIDE ? 3 : 0)
#define EQ_ROWS 9
#define eq_list SLOT_BUF
static u8 eq_n;
static u8 eq_slot;
static u8 eq_sel, eq_top;
static u8 eq_title;
static bool eq_listing;
static bool relic;
#define RELIC_DESC (MENU_WIDE && eq_title)
static u8 relic_desc_id = 0xfe;
static const u8 imp_item[10] = { 0x66, 0x82, 0x24, 0x65, 0x83, 0x9b, 0x1c, 0x12, 0x16, 0x33 };
static Char *eq_char(void) { return &chars[slot_ch[sel_index]]; }
static u8 *eq_gear(void) { return &eq_char()->weapon; }
static u8 item_type(u8 id) { return item_prop[id * 30] & 7; }
static void item_line(u16 x, s16 y, u8 id)
{
    if (item_icon_tbl[id]) put_codes(x, y, &item_icon_tbl[id], 1);
    put_codes(x + 8, y, &item_name_tbl[id * 12], 12);
}

#define INV_EMPTY(k) (items[k] == 0xff || !item_qty[k])
#define inc_item add_item
static void dec_item(u8 id)
{
    if (id == 0xff) return;
    for (u16 k = 0; k < 256; k++)
        if (!INV_EMPTY(k) && items[k] == id) {
            if (item_qty[k] <= 1) { item_qty[k] = 0; items[k] = 0xff; }
            else item_qty[k]--;
            return;
        }
}
static void get_valid(u8 t0, u8 t1)
{
    const Char *ch = eq_char();
    eq_n = 0;
    for (u16 k = 0; k < (relic ? 256 : 255); k++) {
        u8 id = items[k];
        if (INV_EMPTY(k)) continue;
        u8 t = item_type(id);
        if (t != t0 && t != t1) continue;
        u16 mask = item_prop[id * 30 + 1] | item_prop[id * 30 + 2] << 8;
        if (ch->actor < 16 && (mask >> ch->actor & 1)) eq_list[eq_n++] = k;
    }
    for (u16 p = 0; p + 1 < eq_n; p++)
        for (u16 i = 0; i + 1 < eq_n; i++)
            if (item_prop[items[eq_list[i]] * 30 + 20] < item_prop[items[eq_list[i + 1]] * 30 + 20]) {
                u8 x = eq_list[i]; eq_list[i] = eq_list[i + 1]; eq_list[i + 1] = x;
            }
}
static bool can_equip(u8 k);
static void get_valid_slot(void)
{
    static const u8 types[4][2] = { {1, 3}, {1, 3}, {4, 4}, {2, 2} };
    if (relic) get_valid(5, 5);
    else get_valid(types[eq_slot][0], types[eq_slot][1]);
    if (relic || eq_slot >= 2) return;
    u8 n = 0;
    for (u16 k = 0; k < eq_n; k++)
        if (can_equip(k)) {
            u8 x = eq_list[k];
            for (u16 j = k; j > n; j--) eq_list[j] = eq_list[j - 1];
            eq_list[n++] = x;
        }
}
static u8 eq_effects4(const Char *ch)
{
    u8 r = 0;
    for (const u8 *e = &ch->weapon; e <= &ch->relic2; e++) r |= item_prop[*e * 30 + 12];
    return r;
}
static bool can_equip(u8 k)
{
    if (relic || eq_slot >= 2) return TRUE;
    u8 other = eq_gear()[eq_slot ^ 1];
    if (other == 0xff) return TRUE;
    if (item_type(other) != 3 && (eq_effects4(eq_char()) & 0x10)) return TRUE;
    return item_type(other) != item_type(items[eq_list[k]]);
}
static void remove_all(void)
{
    u8 *g = eq_gear();
    for (u16 k = 0; k < 4; k++) { inc_item(g[k]); g[k] = 0xff; }
}

static u8 best_equip(void)
{
    for (u16 i = 0; i < eq_n; i++) {
        u8 id = items[eq_list[i]], k = 0;
        while (k < sizeof(imp_item) && imp_item[k] != id) k++;
        if (k == sizeof(imp_item)) return id;
    }
    return 0xff;
}
static u8 relic_was[2];
static void relic_note(void) { relic_was[0] = eq_char()->relic1; relic_was[1] = eq_char()->relic2; }
static bool relic_reequip(void)
{
    const Char *ch = eq_char();
    if (ch->relic1 == relic_was[0] && ch->relic2 == relic_was[1]) return FALSE;
    const u8 v[4] = { relic_was[0], relic_was[1], ch->relic1, ch->relic2 };
    for (u16 k = 0; k < 4; k++) if (v[k] == 0xd1 || v[k] == 0xd0 || v[k] == 0xda) return TRUE;
    return FALSE;
}
static u8 best_2hand(void)
{
    for (u16 i = 0; i < eq_n; i++) {
        u8 id = items[eq_list[i]], k = 0;
        while (k < sizeof(imp_item) && imp_item[k] != id) k++;
        if (k == sizeof(imp_item) && (item_prop[id * 30 + 19] & 0x40)) return id;
    }
    return best_equip();
}
static void optimum(void)
{
    u8 fx = eq_effects4(eq_char());
    remove_all();
    static const u8 types[4] = { 1, 3, 4, 2 };
    u8 *g = eq_gear();
    for (u16 k = 0; k < 4; k++) {
        get_valid(types[k], types[k]);
        if (k == 0 && (fx & 0x08)) g[0] = best_2hand();
        else if (k == 1 && (fx & 0x08)) { g[1] = 0xff; continue; }
        else if (k == 1 && (fx & 0x10)) get_valid(1, 1), g[1] = best_equip();
        else g[k] = best_equip();
        dec_item(g[k]);
    }
}
static void stat_vals(const EquipStats *s, u8 *v)
{
    v[0] = s->vigor; v[1] = s->speed; v[2] = s->stamina; v[3] = s->mag; v[4] = s->bat_pwr;
    v[5] = s->def; v[6] = s->evade; v[7] = s->mdef; v[8] = s->mblock;
}
static void draw_equip_new(Char *ch, u8 *g, const u8 *old)
{
    if (!eq_n || !can_equip(eq_sel)) return;
    EquipStats st;
    u8 now[9];
    u8 *slot = &g[relic ? 4 + eq_slot : eq_slot], was = *slot;
    *slot = items[eq_list[eq_sel]];
    update_equip(ch, &st);
    *slot = was;
    stat_vals(&st, now);
    for (u16 k = 0; k < 9; k++) {
        txt_ink = now[k] > old[k] ? INK_YELLOW : now[k] < old[k] ? INK_GRAY : UI_TEXT;
        mnum(ML_BG3A, 27 + EQ_DS, 17 + 2 * k, now[k], 3, FALSE);
    }
    txt_ink = UI_TEXT;
}
static bool eq_new_only;
static void draw_equip(void)
{
    if (slot_ch[sel_index] == 0xff) return;
    Char *ch = eq_char();
    u8 *g = eq_gear();
    if (eq_new_only) {
        EquipStats s0;
        u8 v0[9];
        update_equip(ch, &s0);
        stat_vals(&s0, v0);
        draw_equip_new(ch, g, v0);
        return;
    }
    txt_ink = UI_TEXT;
    if (eq_title) mtext_dx(eq_title == 1 ? MT_EQUIP_TITLE_EQUIP : MT_EQUIP_TITLE_REMOVE,
                           TITLE_DX(eq_title == 1 ? 20 : 16) + (RELIC_DESC ? 16 : 0));
    else if (relic) { mtext(MT_RELIC_OPTION_EQUIP); mtext(MT_RELIC_OPTION_REMOVE); }
    else if (MENU_WIDE) {
        mtext(MT_EQUIP_OPTION_EQUIP); mtext(MT_EQUIP_OPTION_OPTIMUM);
        mtext_at(MT_EQUIP_OPTION_REMOVE, MT_EQUIP_OPTION_REMOVE[1], MT_RELIC_OPTION_REMOVE + 3);
        mtext_at(MT_EQUIP_OPTION_EMPTY, MT_EQUIP_OPTION_EMPTY[1] + 1, MT_EQUIP_OPTION_EMPTY + 3);
    } else { mtext(MT_EQUIP_OPTION_EQUIP); mtext(MT_EQUIP_OPTION_OPTIMUM); mtext(MT_EQUIP_OPTION_REMOVE); mtext(MT_EQUIP_OPTION_EMPTY); }
    txt_ink = INK_TEAL;
    if (relic) { mtext(MT_EQUIP_RELIC1); mtext(MT_EQUIP_RELIC2); }
    else { mtext(MT_EQUIP_RHAND); mtext(MT_EQUIP_LHAND); mtext(MT_EQUIP_HEAD); mtext(MT_EQUIP_BODY); }
    txt_ink = UI_TEXT;
    bool hands_empty = g[0] == 0xff && g[1] == 0xff;
    for (u16 k = relic ? 4 : 0; k < (relic ? 6u : 4u); k++) {
        u16 row = relic ? 11 + (k - 4) * 2 : 7 + k * 2;
        if (g[k] != 0xff || (k < 2 && hands_empty))
            item_line(PX(9), layer_y(ML_BG3A, row * 8) - BM_Y * 8, g[k]);
    }
    put_codes(PX(23) + EQ_NAME_DX, layer_y(ML_BG3A, 13 * 8) + EQ_NAME_DY - BM_Y * 8, ch->name, 6);
    static const u8 *const labels[9] = { MT_EQUIP_STRENGTH, MT_EQUIP_SPEED, MT_EQUIP_STAMINA, MT_EQUIP_MAG_PWR,
        MT_EQUIP_ATTACK_PWR, MT_EQUIP_DEFENSE, MT_EQUIP_EVADE, MT_EQUIP_MAG_DEF, MT_EQUIP_MAG_EVADE };
    txt_ink = INK_TEAL;
    for (u16 k = 0; k < 9; k++) {
        if (MENU_WIDE && (k == 3 || k == 4 || k == 7))
            put(PX(labels[k][1]), layer_y(ML_BG3A, labels[k][2] * 8) - BM_Y * 8, k == 3 ? "Magic" : k == 4 ? "Attack" : "Magic Def");
        else mtext(labels[k]);
        static const u8 arrow[1] = { 0x75 };
        put_codes(PX(26 + EQ_DS), layer_y(ML_BG3A, (17 + 2 * k) * 8) - BM_Y * 8, arrow, 1);
    }
    EquipStats st;
    u8 old[9];
    update_equip(ch, &st);
    stat_vals(&st, old);
    {
        const u8 eq_[6] = { ch->weapon, ch->shield, ch->helmet, ch->armor, ch->relic1, ch->relic2 };
        u8 prot_ = 0;
        for (u16 k = 0; k < 6; k++) prot_ |= item_prop[eq_[k] * 30 + 6];
        ch->status1 &= ~(prot_ & 0x25);
    }
    txt_ink = UI_TEXT;
    for (u16 k = 0; k < 9; k++) mnum(ML_BG3A, 23 + EQ_DS, 17 + 2 * k, old[k], 3, FALSE);
    if (!eq_listing) return;
    for (u16 r = 0; r < EQ_ROWS && eq_top + r < eq_n; r++) {
        txt_ink = can_equip(eq_top + r) ? UI_TEXT : INK_GRAY;
        u8 k = eq_list[eq_top + r];
        item_line(EQ_LIST_X, 104 + 12 * r - BM_Y * 8, items[k]);
        if (MENU_WIDE) {
            put(EQ_LIST_X + 13 * 8, 104 + 12 * r - BM_Y * 8, ":");
            num_at_x(EQ_LIST_X + 14 * 8, 104 + 12 * r - BM_Y * 8, item_qty[k], 2, FALSE);
        }
    }
    draw_equip_new(ch, g, old);
}

extern bool btl_curtain_on;
#define LG_TAB (arena + 0x1400)
#define LG_MAX 255
static u8 lg_n;
static u16 *lst_buf;
static u16 lg_tile(u8 code, u8 ink)
{
    u8 i = ink == UI_TEXT ? 0 : ink == INK_GRAY ? 1 : ink == INK_TEAL ? 2 : 3;
    u8 *e = &LG_TAB[i * 224 + code - 0x20];
    if (!*e) {
        if (lg_n >= LG_MAX || lst.ring + lg_n >= T_UI) return 0;
        u32 t[8];
        txt_glyph8(t, code, ink);
        VDP_loadTileData(t, lst.ring + lg_n, 1, CPU);
        *e = ++lg_n;
    }
    return lst.ring + *e - 1;
}
static void lst_put(u16 x, u8 code)
{
    u16 c = x >> 3;
    if (c < lst.w) lst_buf[c] = code == 0x7f ? 0 : TILE_ATTR_FULL(UI_SPR, 0, 0, 0, lg_tile(code, txt_ink));
}
static void lst_line(s16 k)
{
    u16 buf[MENU_TW + 4];
    memset(buf, 0, sizeof(buf));
    if (k >= lst.top && k < lst.top + lst.rows) {
        lst_buf = buf;
        band_y = 0; clip_x = 0; clip_y0 = 0; clip_y1 = 64;
        bool tt = txt_tiles;
        txt_tiles = FALSE;
        txt_small = TRUE;
        txt_hook = lst_put;
        px_dx = (BM_X + MENU_DX - lst.sx) * 8;
        lst.row(k, 0);
        px_dx = MENU_DX * 8;
        txt_hook = NULL;
        txt_small = FALSE;
        txt_tiles = tt;
    }
    VDP_setTileMapDataRect(BG_A, buf, lst.sx, (2 * k) & 31, lst.w, 1, lst.w, CPU);
}
static volatile u16 lst_v0;
extern volatile u16 lst_hv;
extern volatile u8 lst_hn;
volatile u16 lst_hv;
volatile u8 lst_hn;
void lst_hint(void);
static void lst_vint(void)
{
    *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VSRAM_ADDR(0);
    *(vu16 *)VDP_DATA_PORT = lst_v0;
    lst_hv = lst_v0;
    lst_hn = lst.rows;
    *(vu16 *)VDP_CTRL_PORT = 0x8A00 | ((lst.cell0 + 12) >> 1);
}
static void lst_set_v(void) { lst_v0 = 16 * lst.top - lst.cell0 - 4; }
static void lst_redraw_all(void)
{
    for (u16 i = 0; i < 16; i++) lst_line(lst.top + i);
    lst_set_v();
}
static void lst_scroll(u8 top)
{
    s16 d = (s16)top - lst.top;
    lst.top = top;
    if (d == 1 || d == -1) {
        lst_line(d > 0 ? top + lst.rows - 1 : top);
        lst_set_v();
    } else if (d) lst_redraw_all();
}
static void lst_off(void)
{
    if (!lst.on) return;
    lst.on = FALSE;
    SYS_disableInts();
    VDP_setHInterrupt(FALSE);
    SYS_setHIntCallback(NULL);
    vint_hook = NULL;
    hud_on = FALSE;
    btl_curtain_on = FALSE;
    SYS_enableInts();
    VDP_setWindowOnTop(28);
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    VDP_setVerticalScroll(BG_A, 0);
}
static u8 bm_used = 1;
static void lst_on(const u8 *wp, u8 cell0, u8 rows, void (*row)(u16 k, s16 y), u8 top, u8 w, u8 sx)
{
    static const s16 zero[224];
    lst.on = TRUE;
    lst.cell0 = cell0; lst.rows = rows; lst.row = row; lst.top = top;
    lst.w = w; lst.sx = sx; lst.ring = T_BM + bm_used * TXT_W;
    if (lst.ring + 64 > T_UI) SYS_die("menu: the list's letters overlap T_UI");
    lg_n = 0;
    memset(LG_TAB, 0, 4 * 224);
    VDP_setWindowOnTop(wp[2] + 1);
    VDP_setHorizontalScrollLine(BG_A, 0, (s16 *)zero, 224, DMA);
    VDP_setHorizontalScrollLine(BG_B, 0, (s16 *)zero, 224, DMA);
    VDP_setVerticalScroll(BG_B, 0);
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_SOLID), 0, 0, 32 + 2 * mx, 28);
    u16 l, r;
    win_span(wp[1], wp[3] + 2, &l, &r);
    for (u16 y = wp[2] + 1; y <= wp[2] + wp[4]; y++)
        VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(BAND_PAL(y), 0, 0, 0, BAND_T(y)), l + 1, y, r - l - 1, 1);
    frame_plane = BG_B;
    frame(wp[1], wp[2], wp[3] + 2, wp[4] + 2);
    frame_plane = WINDOW;
    VDP_clearPlane(BG_A, TRUE);
    lst_set_v();
    SYS_disableInts();
    btl_curtain_on = TRUE;
    hud_on = TRUE;
    SYS_setHIntCallback(lst_hint);
    vint_hook = lst_vint;
    lst_vint();
    VDP_setHInterrupt(TRUE);
    SYS_enableInts();
}
static u8 rr0, rr1 = BM_H;
static void draw_shop(void);
static void draw_name(void);
static void draw_party(void);
static void draw_screen(void)
{
    if (screen == SCR_ITEM) draw_item(); else if (screen == SCR_ITEM_TARGET) draw_item_target();
    else if (screen == SCR_SLOTS) draw_slots();
    else if (screen == SCR_STATUS) draw_status(); else if (screen == SCR_EQUIP) draw_equip();
    else if (screen == SCR_CONFIG) draw_config(); else if (screen == SCR_SKILLS) draw_skills();
    else if (screen == SCR_MAGIC) { if (esper_page) draw_esper(); else if (rage_page) draw_rage(); else if (lore_page) draw_lore(); else draw_magic(); } else if (screen == SCR_MAGIC_TARGET) draw_magic_target();
    else if (screen == SCR_BLITZ) draw_blitz();
    else if (screen == SCR_BEAST) draw_beast(); else if (screen == SCR_BCARD) draw_bcard();
    else if (screen == SCR_MUSIC) draw_music();
    else if (screen >= SCR_SHOP_A) draw_shop(); else if (screen == SCR_NAME) draw_name();
    else if (screen == SCR_PARTY) draw_party();
    else draw_main();
}
static void render_cols_(u8 mask, u16 c0);
static void render_cols(u8 mask, u16 c0)
{
    render_cols_(mask, c0);
    sti_flush();
}
static void render_cols_(u8 mask, u16 c0)
{
    clip_x = c0 * 8;
    txt_small = TRUE;
    u16 lim = lst.on ? min(rr1, LST_BM_ROWS) : rr1;
    if (txt_tiles) {
        u16 b0 = 0, b1 = 3;
        while (b0 < 4 && !(mask >> b0 & 1)) b0++;
        while (b1 > b0 && !(mask >> b1 & 1)) b1--;
        u16 ra = max(rr0, b0 * 8), rb = min(lim, b1 * 8 + 8);
        if (b0 < 4 && ra < rb) {
            band_y = 0;
            clip_y0 = ra * 8;
            clip_y1 = rb * 8;
            txt_fill(clip_x, clip_y0, MENU_TW * 8, clip_y1);
            draw_screen();
            txt_flush(0, 7);
        }
        txt_small = FALSE;
        clip_x = 0;
        clip_y0 = 0; clip_y1 = 64;
        return;
    }
    for (u16 b = 0; b * 8 < BM_H; b++) {
        if (!(mask >> b & 1)) continue;
        u16 ra = max(rr0, b * 8), rb = min(lim, b * 8 + 8);
        if (ra >= rb) continue;
        band_y = b * 64;
        clip_y0 = (ra - b * 8) * 8;
        clip_y1 = (rb - b * 8) * 8;
        txt_fill(clip_x, clip_y0, TXT_W * 8, clip_y1);
        draw_screen();
        if (!c0) txt_rows_to_vram(ra - b * 8, rb - ra, T_BM + ra * TXT_W);
        else for (u16 r = ra; r < rb; r++)
            VDP_loadTileData((const u32 *)&txtbuf[((r - b * 8) * TXT_W + c0) * 32], T_BM + r * TXT_W + c0, TXT_W - c0, DMA);
    }
    txt_small = FALSE;
    clip_x = 0;
    clip_y0 = 0; clip_y1 = 64;
}
static u8 lst_top_now(void);
static void render(u8 mask)
{
    render_cols(mask, 0);
    if (lst.on && mask == 0x0f) { lst.top = lst_top_now(); lst_redraw_all(); }
}
static void render_rows_cols(u8 r0, u8 r1, u16 c0)
{
    rr0 = r0; rr1 = r1;
    render_cols(0x0f, c0);
    rr0 = 0; rr1 = BM_H;
}
#define OPT_COL (PX(24) / 8)
static void portraits(bool show);
static void shop_windows(u8 s)
{
    static const u8 *const page[3][6] = {
        { MW_ShopSellTitleWindow, MW_ShopSellMsgWindow, MW_ShopSellOptionsWindow, MW_ShopSellGilWindow, MW_ShopSellListWindow },
        { MW_ShopBuyTitleWindow, MW_ShopBuyMsgWindow, MW_ShopBuyListWindow, MW_ShopBuyCharWindow },
        { MW_ShopQtyTitleWindow, MW_ShopQtyMsgWindow, MW_ShopQtyItemWindow, MW_ShopQtyDescWindow, MW_ShopQtyCharWindow,
          MW_ShopQtyGilWindow } };
    for (u16 k = 0; k < 6 && page[s - SCR_SHOP_A][k]; k++) {
        const u8 *w = page[s - SCR_SHOP_A][k];
        u8 o[5];
        memcpy(o, w, 5);
        if (w == MW_ShopSellOptionsWindow) o[3] -= SHOP_OPT_DX / 8;
        else if (w == MW_ShopSellGilWindow) { o[1] -= SHOP_OPT_DX / 8; o[3] += SHOP_OPT_DX / 8; }
        else if (w == MW_ShopQtyItemWindow) o[3] -= SHOP_QTY_DX / 16;
        else if (w == MW_ShopQtyGilWindow) { o[1] -= SHOP_QTY_DX / 16; o[3] += SHOP_QTY_DX / 16; }
        window_at(o);
    }
}
static bool shop_selling;
static u8 lst_top_now(void) { return screen == SCR_BEAST ? bl_top : screen == SCR_MUSIC ? mus_top : screen == SCR_MAGIC ? mag_top : item_mode == IM_RARE ? 0 : item_top; }
static void set_screen(u8 s)
{
    screen = s;
    u8 lay = s == SCR_PARTY ? 2 : s == SCR_SLOTS || s >= SCR_BEAST || (s == SCR_MAGIC && esper_page) ? 1 : 0;
    if (!(s == SCR_MAGIC && esper_page && !esper_detail)) esper_heads(FALSE);
    esper_self(s == SCR_MAGIC && esper_page);
    if (lay != menu_layout) { menu_layout = lay; menu_compact = lay != 0; menu_bands(); }
    memset(sti_bits, 0, sizeof(sti_bits));
    scroll_mode = s == SCR_MAIN ? SCROLL_MAIN : s == SCR_ITEM || s == SCR_ITEM_TARGET ? SCROLL_ITEM :
                  s == SCR_STATUS ? SCROLL_STATUS : s == SCR_EQUIP ? SCROLL_EQUIP : s == SCR_CONFIG ? SCROLL_CONFIG :
                  s == SCR_SKILLS || PAGE_B(s) ? SCROLL_SKILLS : s == SCR_MAGIC_TARGET ? SCROLL_MTARGET :
                  s >= SCR_SHOP_A ? SCROLL_SHOP : s == SCR_PARTY ? SCROLL_PARTY :
                  s >= SCR_BEAST ? SCROLL_NONE : SCROLL_BG1;
    bg1_dx = s == SCR_ITEM_TARGET || s == SCR_MAGIC_TARGET ? 64 + TGT_DX
           : MENU_WIDE && (s == SCR_MAIN || s == SCR_CONFIRM) ? -8 : 0;
    desc_t = NULL;
    bool lst_scr = (s == SCR_ITEM && item_mode < IM_DETAILS) || PAGE_B(s) || s >= SCR_BEAST;
    if (lst_scr) VDP_setEnable(FALSE);
    SYS_disableInts();
    VDP_clearPlane(WINDOW, TRUE);
    lst_off();
    {
        u8 k = s == SCR_ITEM ? DESC_ITEM : s == SCR_BLITZ ? DESC_SKILL : PAGE_B(s) ? DESC_MAGIC : s == SCR_SHOP_C ? DESC_SHOP :
               s == SCR_EQUIP && RELIC_DESC ? DESC_RELIC : 0xff;
        u8 r0 = k != 0xff ? desc_area[k].r0 : 0, r1 = k != 0xff ? r0 + desc_area[k].h : 0;
        u8 c1 = k != 0xff ? desc_area[k].w : 0;
        u8 c0 = k == DESC_RELIC ? 0 : MENU_WIDE ? 1 : MENU_DX;
        desc_t0 = k != 0xff ? (u16)(T_BM + TXT_W - r0 * TXT_W) : T_BM;
        u8 cl = k == 0xff ? 0 : desc_area[k].lw < c1 ? MENU_DX + desc_area[k].lw : c0 + c1;
        txt_tiles_begin_menu(MENU_META, T_BM, r0, r1, c0, c0 + c1, cl);
        relic_desc_id = 0xfe;
        for (u16 r = r0; r < r1; r++) VDP_fillTileData(UI_FILL * 0x11, (u16)(desc_t0 + r * TXT_W), c1, TRUE);
        bm_used = 1 + r1 - r0;
    }
    static const u8 main_opt_w[5] = { 0x04, 0x17, 0x01, 0x06, 0x0D }, main_time_w[5] = { 0x04, 0x17, 0x10, 0x06, 0x02 },
        main_steps_w[5] = { 0x04, 0x17, 0x14, 0x06, 0x05 }, main_choice_w[5] = { 0x04, 0x17, 0x01, 0x06, 0x0A };
    const u8 *time_w = MENU_WIDE ? main_time_w : MW_MainMenuTimeWindow, *steps_w = MENU_WIDE ? main_steps_w : MW_MainMenuStepsWindow;
    if (s == SCR_MAIN) {
        window(MW_MainMenuCharWindow);
        window(MENU_WIDE ? main_opt_w : MW_MainMenuOptionsWindow);
        window(time_w);
        window(steps_w);
    } else if (s == SCR_SLOTS) {
        window(MW_SaveTitleWindow);
        window(MW_SaveSlot1Window);
        window(MW_SaveSlot2Window);
        window(MW_SaveSlot3Window);
    } else if (s == SCR_CONFIRM) {
        window(MW_MainMenuCharWindow);
        window(MENU_WIDE ? main_choice_w : MW_SaveChoiceWindow);
        window(time_w);
        window(steps_w);
    } else if (s == SCR_EQUIP) {
        window(MW_EquipBtmWindow1);
        window(MW_EquipTopWindow1);
        if (!eq_title) window(MW_EquipOptionsWindow);
        else if (RELIC_DESC) {
            static const u8 desc_w[5] = { ML_BG2A, 1, 0, 24, 3 }, title_w[5] = { ML_BG2A, 27, 1, 2, 2 };
            window(desc_w);
            window(title_w);
        } else {
            u8 t[5];
            memcpy(t, MW_EquipTitleWindow, 5);
            t[0] = ML_BG2A;
            window(t);
        }
        for (u16 k = 1; k < 4; k++) pal_cur[k * 16 + INK_YELLOW] = MENU_COL_YELLOW;
    } else if (s == SCR_STATUS) {
        window(MW_StatusMainWindow);
        window(MW_StatusTitleWindow);
        window(MW_StatusCmdWindow);
    } else if (s == SCR_SKILLS) {
        window(MW_SkillsMagicWindow1);
        window(MW_SkillsCharWindow1);
        window(MW_SkillsDescWindow1);
        u8 o2[5], o1[5];
        memcpy(o2, MW_SkillsOptionsWindow2, 5);
        memcpy(o1, MW_SkillsOptionsWindow1, 5);
        o2[3] -= SKILL_DX / 8;
        o1[3] -= SKILL_DX / 8;
        window(o2);
        window(o1);
    } else if (PAGE_B(s)) {
        window_at(MENU_WIDE && s == SCR_MAGIC ? mag_win_wide : MW_SkillsMagicWindow2);
        window_at(MW_SkillsCharWindow2);
        window_at(MW_SkillsDescWindow2);
        window_at(MW_SkillsMPWindow);
    } else if (s == SCR_MAGIC_TARGET) {
        static const u8 w_char[5] = { ML_BG2A, 10 + TGT_WDX / 8, 1, 19 - TGT_WDX / 8, 24 }, w_name[5] = { ML_BG2A, 1, 1, TGT_W(7), 2 },
                        w_mp[5] = { ML_BG2A, 1, 5, TGT_W(7), 3 };
        window(w_char);
        window(w_name);
        window(w_mp);
    } else if (s == SCR_CONFIG) {
        static const u8 w_cfg[5] = { 0x04, 0x01, 0x02, 0x1C, 0x18 }, w_label[5] = { 0x04, 0x17, 0x00, 0x06, 0x02 };
        window(w_cfg);
        window(w_label);
    } else if (s == SCR_ITEM_TARGET) {
        if (MENU_WIDE) {
            static const u8 w_char[5] = { ML_BG2A, 10 + TGT_WDX / 8, 1, 0x13 - TGT_WDX / 8, 0x18 },
                            w_name[5] = { ML_BG2A, 1, 1, TGT_W(7), 2 }, w_qty[5] = { ML_BG2A, 1, 5, TGT_W(7), 3 };
            window(w_char);
            window(w_name);
            window(w_qty);
        } else {
            window(MW_ItemTargetCharWindow);
            window(MW_ItemTargetItemNameWindow);
            window(MW_ItemTargetQtyWindow);
        }
    } else if (s == SCR_NAME) {
        static const u8 alpha_w[5] = { 0x04, 0x01, 0x08, 0x1c, 0x11 }, msg_w[5] = { 0x04, 0x04, 0x01, 0x19, 0x02 },
                        name_w[5] = { 0x04, 0x04, 0x05, 0x19, 0x02 };
        window(MENU_WIDE ? alpha_w : MW_NameChangeAlphabetWindow);
        {
            static const u8 por_w[5] = { 0x04, 0x01, 0x01, 0x05 - MENU_DX, 0x05 };
            window(por_w);
        }
        window(MENU_WIDE ? msg_w : MW_NameChangeMsgWindow);
        window(MENU_WIDE ? name_w : MW_NameChangeNameWindow);
    } else if (s == SCR_PARTY) {
        window(MW_PartyTopWindow);
        window(MW_PartyBtmWindow);
        window(MW_PartyMidWindow);
        window(MW_PartyMsgWindow);
        window(MW_PartyTitleWindow);
        static const u8 p1[5] = { 0x04, 0x01, 0x13, 0x07, 0x06 }, p2[5] = { 0x04, 0x0A, 0x13, 0x0A, 0x06 },
                        p3[5] = { 0x04, 0x16, 0x13, 0x07, 0x06 };
        if ((PTY.n & 0x7f) >= 3) window(MENU_WIDE ? p3 : MW_Party3Window);
        if ((PTY.n & 0x7f) >= 2) window(MENU_WIDE ? p2 : MW_Party2Window);
        window(MENU_WIDE ? p1 : MW_Party1Window);
    } else if (s >= SCR_BEAST && s < SCR_SHOP_A) {
        static const u8 w_top[5] = { ML_BG2A, 1, 0, 28, 1 }, w_list[5] = { ML_BG2A, 1, 3, 28, 23 },
                        w_pic[5] = { ML_BG2A, 1, 3, 12, 16 }, w_stat[5] = { ML_BG2A, 15, 3, 14, 16 }, w_item[5] = { ML_BG2A, 1, 21, 28, 5 };
        window(w_top);
        if (s != SCR_BCARD || bl_page) window(w_list);
        else { window(w_pic); window(w_stat); window(w_item); }
    } else if (s >= SCR_SHOP_A) {
        win_blank = TRUE;
        shop_windows(s);
        win_blank = FALSE;
    } else {
        window(MW_ItemOptionsWindow);
        window(MW_ItemTitleWindow);
        window(MW_ItemDescWindow);
        window(MW_ItemListWindow);
        if (item_mode == IM_DETAILS_B) {
            static const u8 det_win[5] = { ML_BG2A, 1, 1, 13, 24 };
            window(det_win);
        }
    }
    if (s == SCR_ITEM && item_mode < IM_DETAILS) lst_on(MW_ItemListWindow, 88, ITEM_ROWS, item_row, item_top, ITEM_RING_W, ITEM_RING_SX);
    if (s == SCR_BEAST || s == SCR_MUSIC) {
        static const u8 w_list[5] = { ML_BG2A, 1, 3, 28, 23 };
        bool bst = s == SCR_BEAST;
        if (bst) beast_build(); else mus_build();
        lst_on(w_list, BEAST_CELL0, BEAST_ROWS, bst ? beast_row : mus_row, bst ? bl_top : mus_top, MENU_TW, BM_X);
    }
    if ((s == SCR_ITEM && item_mode >= IM_DETAILS) || s == SCR_BCARD) det_load();
    else if (s == SCR_MAGIC) {
        void (*row)(u16, s16) = esper_page ? esper_row : rage_page ? rage_row : lore_page ? lore_row : magic_row;
        if (esper_detail) ;
        else if (MENU_WIDE) lst_on(mag_win_wide, MAG_CELL0, MAG_ROWS, row, mag_top, MENU_TW, BM_X);
        else lst_on(MW_SkillsMagicWindow2, MAG_CELL0, MAG_ROWS, row, mag_top, LST_W, 2 + MENU_DX);
    }
    else if (s == SCR_SHOP_A && shop_selling) lst_on(MW_ShopSellListWindow, 88, ITEM_ROWS, item_row, item_top, ITEM_RING_W, ITEM_RING_SX);
    SYS_enableInts();
    if (lst_scr) { SYS_doVBlankProcess(); VDP_setEnable(TRUE); }
    render(0x0f);
    if (s >= SCR_SHOP_A) {
        SYS_disableInts();
        shop_windows(s);
        SYS_enableInts();
    }
    portraits(s == SCR_MAIN || s == SCR_CONFIRM || s == SCR_STATUS || s == SCR_EQUIP || s == SCR_ITEM_TARGET ||
              (PAGE_B(s) && !(s == SCR_MAGIC && esper_page)) || s == SCR_MAGIC_TARGET);
}
static u8 portrait_no(u8 g)
{
    static const u8 tbl[27] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 0, 14, 18, 0, 0, 0, 0, 0, 6 };
    return g < 27 ? tbl[g] : 0;
}
static void load_portrait(u8 p, u16 t)
{
    u8 *buf = arena + 0x1c00;
    tilelz_unpack(portrait_lz + portrait_at[p], buf, portrait_dict);
    VDP_loadTileData((const u32 *)buf, t, 25, CPU);
}
static void load_hand(void)
{
    u8 *buf = arena + 0x1c00;
    memset(buf, 0, 13 * 32);
    memset(buf + 13 * 32, UI_SHADOW * 0x11, 32);
    static const u8 hand_col[16] = { [0xc] = UI_SHADOW, [0xd] = UI_TEXT, [0xe] = UI_TEXT, [0xf] = UI_GREY };
    for (u16 y = 0; y < 12; y++)
        for (u16 x = 0; x < 16; x++) {
            u8 c = hand_col[menu_hand[y * 16 + x] & 15];
            if (!c) continue;
            u8 *p0 = &buf[((x >> 3) * 2 + ((y + 2) >> 3)) * 32 + ((y + 2) & 7) * 4 + ((x & 7) >> 1)];
            *p0 = (*p0 & ((x & 1) ? 0xf0 : 0x0f)) | (c << ((x & 1) ? 0 : 4));
        }
    for (u16 t = 0; t < 9; t++)
        for (u16 y = 0; y < 8; y++)
            for (u16 x = 0; x < 8; x++) {
                u16 f = (t - 1) >> 1, low = t && !(t & 1);
                bool lit = !t || (low ? f & 2 : f & 1);
                u8 c = hand_col[menu_arrow[(lit ? 0 : 64) + (low ? 7 - y : y) * 8 + x] & 15];
                buf[(4 + t) * 32 + y * 4 + (x >> 1)] |= c << ((x & 1) ? 0 : 4);
            }
    VDP_loadTileData((const u32 *)buf, T_HAND, 14, DMA);
}
static void hand_px(s16 x, s16 y)
{
    spr_full(0, x + mx * 8, y + 1 - 2, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_HAND), 1);
}
static void hand_hide(void) { VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(2, 2), 0, 1); }
static void arrows(bool up, bool down)
{
    bool on = (game_frame >> 4) & 1;
    VDP_setSpriteFull(1, up && on ? 232 : -16, 52, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_HAND + 4), 2);
    VDP_setSpriteFull(2, down && on ? 232 : -16, 204, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(UI_SPR, 1, 1, 0, T_HAND + 4), 3);
}
static void cfg_arrows(void)
{
    bool on = (game_frame >> 4) & 1, up = cfg_top > 0, down = cfg_top + CFG_VIS < CFG_ROWS;
    VDP_setSpriteFull(1, up && on ? 262 : -16, 28, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_HAND + 4), 2);
    VDP_setSpriteFull(2, down && on ? 262 : -16, 206, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(UI_SPR, 1, 1, 0, T_HAND + 4), 3);
}
static void list_arrow(u8 top, u8 max, u16 speed_y, u8 speed_x)
{
    u8 f = (game_frame >> 4) & 1 ? (top > 0) | (top < max) << 1 : 0;
    VDP_setSpriteFull(2, 0xe8 + (MENU_WIDE ? MENU_DX * 8 + 4 : 0),
 speed_x + (u8)(((u32)speed_y * top) >> 8), SPRITE_SIZE(1, 2),
                      TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_ARROW + f * 2), 3);
}
#define POR_SPR 3

static bool main_esper4_spr(void)
{
    u8 c = view ? view->party[3] : slot_ch[3];
    if (c == 0xff) return FALSE;
    const Char *ch = view ? &view->ch[3] : &chars[c];
    if (ch->esper >= GENJU_NAME_COUNT) return FALSE;
    const u8 *nm = &genju_name[genju_name_ofs[ch->esper]];
    TextPack rd;
    text_pack_init(&rd, nm, FALSE);
    u16 n = 0, len = 0;
    for (u8 k; n < GENJU_NAME_SIZE && (k = text_pack_next(&rd)); ) { n++; if (k != 0x7f && k != 0xff) len = n; }
    txt_canvas_home();
    memset(txtbuf, 0, 8 * 32);
    bool tt = txt_tiles;
    txt_tiles = FALSE;
    txt_small = TRUE;
    txt_ink = ch->status1 & 0x80 ? INK_GRAY : UI_TEXT;
    txt_draw_packed(0, 0, nm, len);
    txt_small = FALSE;
    txt_tiles = tt;
    txt_ink = UI_TEXT;
    u16 t = T_OBJ + 4 * 25;
    VDP_loadTileData((const u32 *)txtbuf, t, 8, CPU);
    s16 x = (22 - len) * 8 + bg1_dx, y = layer_y(ML_BG1A, (3 + 3 * 6 + 5) * 8);
    VDP_setSpriteFull(1, x, y, SPRITE_SIZE(4, 1), TILE_ATTR_FULL(PAL0, 1, 0, 0, t), 2);
    VDP_setSpriteFull(2, x + 32, y, SPRITE_SIZE(4, 1), TILE_ATTR_FULL(PAL0, 1, 0, 0, t + 4), 3);
    return TRUE;
}
static void portraits(bool show)
{
    static const u8 own[PORTRAIT_OWN] = PORTRAIT_SLOTS;
    for (u16 s = 0; s < 4; s++) {
        u8 c = view ? view->party[s] : slot_ch[s];
        const Char *ch = c == 0xff ? NULL : view ? &view->ch[s] : &chars[c];
        u16 n = POR_SPR + s * 4, t = T_OBJ + s * 25;
        if (!show || !ch || ((screen == SCR_STATUS || screen == SCR_EQUIP || PAGE_B(screen)) && s != sel_index)) {
            for (u16 k = 0; k < 4; k++) VDP_setSpriteFull(n + k, -48, -48, SPRITE_SIZE(1, 1), 0, n + k == POR_SPR + 15 ? HAND4_SPR : n + k + 1);
            continue;
        }
        u8 p = (ch->status1 & 0x20) ? 15 : ch->actor == 1 ? 1 : ch->gfx;
        p = portrait_no(p);
        load_portrait(p, t);
        u8 pp = screen == SCR_EQUIP ? 0 : s;
        for (u16 k = 0; k < PORTRAIT_OWN; k++) pal_cur[pp * 16 + own[k]] = portrait_cols[p][k];
        s16 x = bg1_dx > 0 || (!view && (char_flags[c] & 0x20)) ? 26 : 14, y = 0x15 + s * 0x30 + 1;
        if (screen == SCR_STATUS || PAGE_B(screen)) y = 0x38 + 1;
        if (screen == SCR_EQUIP) { x = 0xc8; y = 0x30 + 1; }
        if (screen == SCR_EQUIP && MENU_WIDE) { x += EQ_POR_DX; y -= 7; }
        x += bg1_dx;
        if (bg1_dx > 0) x -= TGT_PDX;
        if (MENU_WIDE && (screen == SCR_MAIN || screen == SCR_CONFIRM)) x -= 8;
        u16 a = TILE_ATTR_FULL(pp, 1, 0, 0, t);
        VDP_setSpriteFull(n, x, y, SPRITE_SIZE(4, 4), a, n + 1);
        VDP_setSpriteFull(n + 1, x + 32, y, SPRITE_SIZE(1, 4), a + 16, n + 2);
        VDP_setSpriteFull(n + 2, x, y + 32, SPRITE_SIZE(4, 1), a + 20, n + 3);
        VDP_setSpriteFull(n + 3, x + 32, y + 32, SPRITE_SIZE(1, 1), a + 24, s == 3 ? HAND4_SPR : n + 4);
    }
    if (show && screen == SCR_EQUIP && slot_ch[sel_index] != 0xff) {
        txt_canvas_home();
        memset(txtbuf, 0, 6 * 32);
        bool tt = txt_tiles;
        txt_tiles = FALSE;
        txt_small = TRUE;
        txt_ink = UI_TEXT;
        txt_draw(0, 0, chars[slot_ch[sel_index]].name, 6);
        txt_small = FALSE;
        txt_tiles = tt;
        u16 t = T_OBJ + 4 * 25;
        VDP_loadTileData((const u32 *)txtbuf, t, 6, CPU);
        s16 y = layer_y(ML_BG3A, 13 * 8) + EQ_NAME_DY;
        VDP_setSpriteFull(1, 23 * 8 + EQ_NAME_DX, y, SPRITE_SIZE(4, 1), TILE_ATTR_FULL(PAL0, 1, 0, 0, t), 2);
        VDP_setSpriteFull(2, 27 * 8 + EQ_NAME_DX, y, SPRITE_SIZE(2, 1), TILE_ATTR_FULL(PAL0, 1, 0, 0, t + 4), 3);
    } else if (show && (screen == SCR_MAIN || screen == SCR_CONFIRM || screen == SCR_MAGIC_TARGET || screen == SCR_ITEM_TARGET)
               && main_esper4_spr()) {
    } else if (screen != SCR_SLOTS) arrows(FALSE, FALSE);
    pal_changed();
}
#define CH_SPR 3
static void sheet4_map(const u8 map[16], const u8 *src, u8 *d)
{
    for (u16 b = 0; b < 32; b++) d[b] = map[src[b] >> 4] << 4 | map[src[b] & 15];
}
static void pose6_tiles(const SpriteSheet *sh, const u8 map[16], const u8 pose[6], u32 *buf)
{
    u8 *d = (u8 *)buf;
    u8 packed_lut[64];
    if (sh->bpp4 == 3) sheet3_compose_map(packed_lut, map, sh->local_ff6);
    for (u16 t = 0; t < 6; t++, d += 32) {
        u16 s = sh->tiles ? sheet_tile(sh, pose[t]) : 0xffff;
        bool small = FALSE;
        if (s == 0xffff) { memset(d, 0, 32); continue; }
        const u8 *p = sh->bpp4 == 3 ? sheet_at(sh, s, &small) : sh->tiles + s * 32;
        if (small) sheet3_unpack(packed_lut, p, d, 1); else sheet4_map(map, p, d);
    }
}
static void pose6_load(const SpriteSheet *sh, const u8 map[16], const u8 pose[6], u16 tile)
{
    u32 buf[48];
    pose6_tiles(sh, map, pose, buf);
    VDP_loadTileData(buf, tile, 6, CPU);
}
static void grey_map(u8 map[16], u8 gpal)
{
    static const u8 lv[8] = { 1, 1, 13, 12, 9, 14, 15, 15 };
    for (u16 f = 1; f < 16; f++) {
        if (!map[f]) continue;
        u16 c = field_spr_pal[(gpal == PAL3 ? 16 : 0) + map[f]];
        map[f] = lv[((c >> 1 & 7) * 2 + (c >> 5 & 7) * 5 + (c >> 9 & 7) + 4) >> 3];
    }
}
static void slot_chars(bool show)
{
    static const u8 pose[6] = { 0x1e, 0x28, 0x2a, 0x1f, 0x29, 0x2b };
    static const u8 ch_x[4] = { 0x50, 0x68, 0x80, 0x98 }, ch_y[3] = { 0x40, 0x78, 0xb0 };
    pal_cur[12] = MENU_COL_GRAY; pal_cur[13] = 0x444; pal_cur[14] = 0xaaa; pal_cur[15] = 0xccc;
    for (u16 r = 0; r < 3; r++)
        for (u16 i = 0; i < 4; i++) {
            u16 n = r * 4 + i, spr = CH_SPR + n;
            u8 k = list_top + r;
            const SlotSum *ss = &SUMS[k];
            const Char *c = &ss->ch[i];
            if (!show || !ss->valid || ss->party[i] == 0xff) {
                VDP_setSpriteFull(spr, -32, -32, SPRITE_SIZE(2, 3), 0, n == 11 ? 0 : spr + 1);
                continue;
            }
            u8 map[16], pal = obj_menu_look(c->gfx, map);
            if (k != list_sel) { grey_map(map, pal); pal = PAL0; }
            pose6_load(&sprite_sheets[c->gfx < NUM_SPRITE_GFX ? c->gfx : 0], map, pose, T_OBJ + n * 6);
            VDP_setSpriteFull(spr, ch_x[i], ch_y[r] + (MENU_WIDE ? 0 : 2), SPRITE_SIZE(2, 3),
                              TILE_ATTR_FULL(pal, 1, 0, 0, T_OBJ + n * 6), n == 11 ? 0 : spr + 1);
        }
    pal_changed();
}
static u8 rep_delay, rep_rate;
static void update_ctrl(void)
{
    u16 p = JOY_readJoypad(JOY_1);
    pad_new = p & ~pad_prev;
    bool same = p == pad_prev;
    pad_prev = p;
    pad_rep = pad_new;
    if (!same) { rep_delay = 8; rep_rate = 3; return; }
    if (rep_delay && --rep_delay) return;
    if (--rep_rate) return;
    rep_rate = 3;
    pad_rep = p;
}
typedef struct { u8 wrap, x, y, cols, rows, sel; s16 px, py; } Cursor;
static Cursor cur_c;
static void cursor_load(const u8 *prop)
{
    cur_c.wrap = prop[0];
    cur_c.x = prop[1];
    cur_c.y = prop[2];
    cur_c.cols = prop[3];
    cur_c.rows = prop[4];
}
static void cursor_move(void)
{
    if (pad_rep & BUTTON_UP) {
        if (cur_c.y) cur_c.y--;
        else if (cur_c.wrap & CURSOR_NO_Y_WRAP) return;
        else cur_c.y = cur_c.rows - 1;
    } else if (pad_rep & BUTTON_DOWN) {
        if (cur_c.y != cur_c.rows - 1) cur_c.y++;
        else if (cur_c.wrap & CURSOR_NO_Y_WRAP) return;
        else cur_c.y = 0;
    } else if (pad_rep & BUTTON_LEFT) {
        if (cur_c.x) cur_c.x--;
        else if (cur_c.wrap & CURSOR_NO_X_WRAP) return;
        else cur_c.x = cur_c.cols - 1;
    } else if (pad_rep & BUTTON_RIGHT) {
        if (cur_c.x != cur_c.cols - 1) cur_c.x++;
        else if (cur_c.wrap & CURSOR_NO_X_WRAP) return;
        else cur_c.x = 0;
    } else return;
    sfx_menu(SFX_CURSOR);
}
static void cursor_update(const u8 *pos)
{
    cur_c.sel = cur_c.cols * cur_c.y + cur_c.x;
    cur_c.px = pos[cur_c.sel * 2];
    cur_c.py = pos[cur_c.sel * 2 + 1];
    if (pos == MP_AbilityCursorPos) cur_c.px += cur_c.x ? BLITZ_RDX * 8 : -BLITZ_DX * 8;
    if (pos == MP_MainMenuCursorPos || pos == MP_SaveConfirmCursorPos) cur_c.px += MAIN_RDX;
    if (pos == MP_NameChangeCursorPos) cur_c.px -= NAME_DX;
    if (pos == MP_ShopBuyMenuCursorPos) cur_c.px -= SHOP_DX;
    if (pos == MP_SkillsCursorPos) cur_c.px -= SKILL_DX;
    if (pos == MP_ShopOptionCursorPos) cur_c.px -= SHOP_OPT_DX;
    if ((pos == MP_OnePartyCursorPos || pos == MP_TwoPartyCursorPos || pos == MP_ThreePartyCursorPos) && cur_c.x != 2 && cur_c.x != 3)
        cur_c.px += cur_c.x < 2 ? -PTY_DX : PTY_DX;
}
static void char_cursor_load(void)
{
    cursor_load(MC_CharSelectCursorProp);
    for (u16 s = 0; s < 4; s++) {
        s16 x = MP_CharSelectCursorPos[s * 2] + bg1_dx - (bg1_dx > 0 ? TGT_PDX : 0);
        char_pos[s * 2] = slot_ch[s] != 0xff ? (x < 1 ? 1 : x) : 0;
        char_pos[s * 2 + 1] = MP_CharSelectCursorPos[s * 2 + 1];
    }
    while (cur_c.y < 4 && !char_pos[cur_c.y * 2]) cur_c.y++;
    cursor_update(char_pos);
}
static void char_cursor_move(void)
{
    u8 y0 = cur_c.y;
    do { cursor_move(); cursor_update(char_pos); } while (!cur_c.px && cur_c.y != y0);
}
static void dec_item(u8 id);
static bool can_use_item(u8 id, const Char *ch)
{
    u8 s1 = ch->status1;
    bool hp_room = ch->hp < char_max(ch, FALSE), mp_room = ch->mp < char_max(ch, TRUE);
    if (s1 & 0x80) return id == 0xf0;
    switch (id) {
    case ID_DRIED_MEAT: case ID_TONIC: case 0xe9: case 0xea:
        return !(s1 & 0xc2) && hp_room;
    case 0xeb: case 0xec: case 0xed:
        return !(s1 & 0xc2) && mp_room;
    case 0xee: return !(s1 & 0xc2) && (hp_room || mp_room);
    case 0xf1: return s1 & 0x02;
    case 0xf2: return s1 & 0x04;
    case 0xf3: return s1 & 0x01;
    case 0xf4: return s1 & 0x40;
    case 0xf5: return s1 & 0x65;
    case 0xf8: return s1 & 0x20;
    case ID_SLEEPING_BAG:
        return (s1 & 0xf7) || (ch->status4 & 0x80) || hp_room || mp_room;
    }
    return FALSE;
}
static void use_item(u8 slot, u8 c)
{
    u8 id = items[slot];
    const u8 *p = &item_prop[id * 30];
    Char *ch = &chars[c];
    u8 f = p[19];
    if (f & 0x20) { ch->status1 &= ~p[21]; ch->status4 &= ~p[24]; }
    const u16 mh = char_max(ch, FALSE), mm = char_max(ch, TRUE);
    if (f & 0x08) ch->hp = min(ch->hp + ((f & 0x80) ? mulu_hw(mh, p[20]) >> 4 : p[20]), mh);
    if (f & 0x10) ch->mp = min(ch->mp + ((f & 0x80) ? mulu_hw(mm, p[20]) >> 4 : p[20]), mm);
    dec_item(id);
}
#define SAVE_MAGIC 0x46364709
#define SAVE_SCHEMA 9
bool sram_z80;
#define SLOT_SIZE 0x0a00
_Static_assert(0x10 + 3 * SLOT_SIZE <= 0x2000, "the first three slots must fit a Sega CD's 8 KB");
_Static_assert(SLOT_SIZE % 16 == 0 && SLOT_SIZE <= 2560, "a slot: at most 2.5 KB");
#define AUTO_AT(i) slot_at(MANUAL_SLOTS + (i))
#define JOURNAL_AT slot_at(MANUAL_SLOTS + 2)
#define AUTO_MAGIC 0x41364709
#define JOURNAL_MAGIC 0x4A364709
#define AUTO_ID 0xFE
#define SRAM_LAST_AUTO 0x80
#define SRAM_SCRATCH (0x10 + (MANUAL_SLOTS + 3) * SLOT_SIZE)
#define SRAM_SIG 0x7FF8
#define SRAM_DBG 0x7F00
_Static_assert(SRAM_SCRATCH <= 0x7F00, "the slots, Auto and the journal reach the debug state");
#define SRAM_LAST 1
extern u8 rng_ptr1, rng_ptr2, rng_add1, rng_add2, rng_f;
extern u16 battle_counter;
extern u16 event_vars[16];
extern u8 world_vehicle(void);
extern u8 default_party, world_vehicle_next;
extern void version_bytes(u8 *out);
extern u8 known_swdtech;
extern u8 known_blitz;
extern u8 known_lore[3];
extern u8 known_rage[32];
extern u8 espers_owned[4];
extern u8 morph_counter;
extern u8 spell_pct[12 * 54];
extern u8 veldt_bits[64];
#define SV_HEAD 24
#define SV_LEN 0x9e8
_Static_assert(SV_HEAD + SV_LEN == SLOT_SIZE, "a save fills its slot");
extern u8 gstate[], gstate_end[];
extern u8 party_zs[8];
enum {
    GS_PARTY = 0x000, GS_CUR_PARTY = 0x004, GS_TIME = 0x006, GS_GIL = 0x00a, GS_STEPS = 0x00e, GS_CFLAGS = 0x012,
    GS_CHARS = 0x022, GS_EVENTS = 0x282, GS_QTY = 0x4c2, GS_PARTY_Z = 0x61b, GS_SPELLS = 0x623, GS_LEN = 0x8eb,
    GS_LIST = GS_CHARS,
};
enum {
    SV_OBJS = 0x8ec, SV_CFG = 0x94c, SV_AIRSHIP = 0x954, SV_TIMERS = 0x958, SV_RESERVE = 0x970,
};
#define CFG_B_FLAGS 0x88
#define CFG_C_FLAGS 0x98
#define SV_CHAR 38
#define SV_OBJ 6
_Static_assert(sizeof(Char) == SV_CHAR && GS_CHARS + 16 * SV_CHAR == GS_EVENTS && (int)GS_LEN <= (int)SV_OBJS &&
               SV_OBJS + 16 * SV_OBJ == SV_CFG && SV_TIMERS + 24 == SV_RESERVE && SV_RESERVE + 4 + sizeof(met_bits) <= SV_LEN, "save offsets");
_Static_assert(sizeof(chars) == 16 * SV_CHAR && sizeof(spell_pct) == 648 && sizeof(party_zs) == 8 &&
               sizeof(parent) == 6 && sizeof(event_vars) == 32 && sizeof(gil) == 4, "the block's sizes (gstate.s)");
void gstate_check(void)
{
    const u8 *g = gstate;
    if ((u16)(gstate_end - g) != GS_LEN || party_slot - g != GS_PARTY || &cur_party - g != GS_CUR_PARTY ||
        game_time - g != GS_TIME || (u8 *)&gil - g != GS_GIL || (u8 *)&steps_taken - g != GS_STEPS ||
        char_flags - g != GS_CFLAGS || (u8 *)chars - g != GS_CHARS || event_bits - g != GS_EVENTS ||
        item_qty - g != GS_QTY || party_zs - g != GS_PARTY_Z || spell_pct - g != GS_SPELLS ||
        ((u32)g & 1)) SYS_die("gstate.s layout");
}
typedef struct { u16 map; u8 x, y, facing, z; } SaveHead;
static u16 slot_at(u8 k) { return 0x10 + k * SLOT_SIZE; }
static u8 *put16(u8 *p, u16 v) { p[0] = v >> 8; p[1] = v; return p + 2; }
static u8 *put32(u8 *p, u32 v) { p = put16(p, v >> 16); return put16(p, v); }
static u16 get16(const u8 *p) { return p[0] << 8 | p[1]; }
static u32 get32(const u8 *p) { return (u32)get16(p) << 16 | get16(p + 2); }

_Static_assert(0x1000 + SLOT_SIZE <= ARENA_SIZE, "the save's staging in the arena");
static void sram_put(u16 at, const u8 *p, u16 n);
static void sram_get(u16 at, u8 *p, u16 n);
static void sram_zero(u16 at, u16 n);
void save_new_game(void)
{
    known_swdtech = known_blitz = morph_counter = 0;
    { extern u8 airship_xy[2]; airship_xy[0] = airship_xy[1] = 0; }
    memset(known_rage, 0, 32); memset(espers_owned, 0, 4);
    known_lore[0] = 0x88; known_lore[1] = 0; known_lore[2] = 0x10;
    {
        static const u8 init_rage[9] = { 11, 14, 19, 21, 25, 46, 54, 57, 66 };
        for (u16 k = 0; k < 9; k++) known_rage[init_rage[k] >> 3] |= 1 << (init_rage[k] & 7);
    }
    memset(spell_pct, 0, sizeof(spell_pct)); memset(veldt_bits, 0, sizeof(veldt_bits));
    memset(met_bits, 0, sizeof(met_bits));
    { extern u8 veldt_idx; veldt_idx = 0; }
    autosave_steps = 0;
}
u32 autosave_steps;
void sram_dbg_put(u16 off, const void *p, u16 n) { sram_put(SRAM_DBG + off, p, n); }
void sram_dbg_get(u16 off, void *p, u16 n) { sram_get(SRAM_DBG + off, p, n); }
_Static_assert(SRAM_DBG + 16 + 4 * sizeof(Char) <= SRAM_SIG && SRAM_SCRATCH <= SRAM_DBG, "the debug state in SRAM");

void sram_validate(void)
{
    bool ok = FALSE;
    sram_on(TRUE);
    for (u16 i = 0; i < 8; i += 2)
        if (SRAM_readByte(SRAM_SIG + i) == 0x1b && SRAM_readByte(SRAM_SIG + i + 1) == 0xe4) ok = TRUE;
    sram_off();
    if (ok) return;
    sram_zero(SRAM_SCRATCH, SRAM_SIG - SRAM_SCRATCH);
    sram_on(FALSE);
    for (u16 i = 0; i < 8; i += 2) { SRAM_writeByte(SRAM_SIG + i, 0x1b); SRAM_writeByte(SRAM_SIG + i + 1, 0xe4); }
    sram_off();
}
static u32 crc32_run(u32 c, const u8 *p, u16 n)
{
    static const u32 t[16] = {
        0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
        0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c };
    while (n--) {
        c ^= *p++;
        c = (c >> 4) ^ t[c & 15];
        c = (c >> 4) ^ t[c & 15];
    }
    return c;
}
static u32 save_crc(const u8 *buf)
{
    return ~crc32_run(crc32_run(0xffffffff, buf + 4, 12), buf + SV_HEAD, SV_LEN);
}
static void save_build(u8 *buf, u8 k, u16 seq)
{
    memset(buf, 0, SLOT_SIZE);
    Obj *pl = player();
    SaveHead h = { cur_map_id, OBJ_TX(pl), OBJ_TY(pl), pl->facing, field_party_z() };
    if (on_world) h = (SaveHead) { 0, world_tx(), world_ty(), world_facing(), 1 };
    buf[4] = SAVE_SCHEMA; buf[5] = k;
    put16(buf + 6, seq); put16(buf + 8, SV_LEN); put16(buf + 10, h.map);
    buf[12] = h.x; buf[13] = h.y; buf[14] = h.facing; buf[15] = h.z;
    version_bytes(buf + 20);
    u8 *d = buf + SV_HEAD;
    if (!on_world) party_zs[cur_party & 7] = field_party_z();
    SYS_disableInts();
    memcpy(d, gstate, GS_LEN);
    SYS_enableInts();
    d[GS_TIME + 3] = 0;
    if (!on_world && PLAYER_OBJ < 16) {
        d[GS_PARTY] = PLAYER_OBJ;
        d[GS_PARTY + 1] = d[GS_PARTY + 2] = d[GS_PARTY + 3] = OBJ_NONE;
    }
    for (u16 i = 0; i < 16; i++) {
        const Obj *o = &obj[i];
        u8 *r = put16(d + SV_OBJS + i * SV_OBJ, o->map);
        r[0] = OBJ_TX(o); r[1] = OBJ_TY(o); r[2] = o->attr_top & 0x0e; r[3] = o->z;
    }
    u8 *c = d + SV_CFG;
    c[0] = (cfg_battle & 7) | (cfg_battle & 0x70);
    c[1] = cfg_menu;
    c[2] = (cfg_ctrl & 7) | ((cfg_ctrl >> 5) & 3) << 4;
    c[3] = cfg_battle & CFG_B_FLAGS; c[4] = cfg_ctrl & CFG_C_FLAGS;
    c[5] = song_cur;
    c[6] = on_world ? world_vehicle() : 0;
    { extern u8 veldt_idx; c[7] = veldt_idx; }
    { extern u8 airship_xy[2]; d[SV_AIRSHIP + 2] = airship_xy[0]; d[SV_AIRSHIP + 3] = airship_xy[1]; }
    put32(d + SV_RESERVE, autosave_steps);
    memcpy(d + SV_RESERVE + 4, met_bits, sizeof(met_bits));
    put32(buf + 16, save_crc(buf));
    put32(buf, SAVE_MAGIC);
}
static void sram_put(u16 at, const u8 *p, u16 n)
{
    while (n) {
        u16 w = n < 32 ? n : 32;
        sram_on(FALSE);
        for (u16 i = 0; i < w; i++) SRAM_writeByte(at++, *p++);
        sram_off();
        n -= w;
    }
}
static void sram_get(u16 at, u8 *p, u16 n)
{
    while (n) {
        u16 w = n < 32 ? n : 32;
        sram_on(TRUE);
        for (u16 i = 0; i < w; i++) *p++ = SRAM_readByte(at++);
        sram_off();
        n -= w;
    }
}
static void sram_zero(u16 at, u16 n)
{
    while (n) {
        u16 w = n < 32 ? n : 32;
        sram_on(FALSE);
        for (u16 i = 0; i < w; i++) SRAM_writeByte(at++, 0);
        sram_off();
        n -= w;
    }
}
static bool head_ok(const u8 *buf, u32 magic, u8 id)
{
    return get32(buf) == magic && buf[4] == SAVE_SCHEMA && buf[5] == id && get16(buf + 8) == SV_LEN;
}
static bool img_fetch(u16 at, u8 *buf, u32 magic, u8 id)
{
    sram_get(at, buf, SLOT_SIZE);
    return head_ok(buf, magic, id) && get32(buf + 16) == save_crc(buf);
}
static bool slot_fetch(u8 k, u8 *buf) { return img_fetch(slot_at(k), buf, SAVE_MAGIC, k); }
static s8 auto_newest(u16 *seq)
{
    u8 h[10];
    s8 best = -1;
    u16 bs = 0;
    for (u8 i = 0; i < 2; i++) {
        sram_get(AUTO_AT(i), h, sizeof(h));
        if (!head_ok(h, AUTO_MAGIC, AUTO_ID + i)) continue;
        u16 s = get16(h + 6), d = s - bs;
        if (best < 0 || (d && d < 0x8000)) { best = i; bs = s; }
    }
    if (seq) *seq = bs;
    return best;
}
static bool row_fetch(u8 e, u8 *buf)
{
    if (e) return slot_fetch(e - 1, buf);
    s8 n = auto_newest(NULL);
    if (n < 0) return FALSE;
    for (u8 j = 0; j < 2; j++) {
        u8 i = j ? n ^ 1 : n;
        if (img_fetch(AUTO_AT(i), buf, AUTO_MAGIC, AUTO_ID + i)) return TRUE;
    }
    return FALSE;
}
static bool slot_sane(u8 *buf)
{
    const u8 *d = buf + SV_HEAD, *m = d + GS_PARTY, *cf = d + GS_CFLAGS, *c = d + SV_CFG;
    for (u16 i = 0; i < 4; i++) {
        if (m[i] == OBJ_NONE) continue;
        if (m[i] >= 16) return FALSE;
        for (u16 j = 0; j < i; j++) if (m[j] == m[i]) return FALSE;
    }
    if (m[0] == OBJ_NONE && get16(buf + 10)) return FALSE;
    u8 cp = d[GS_CUR_PARTY];
    if (cp < 1 || cp > 7) return FALSE;
    if (m[0] != OBJ_NONE && ((cf[m[0]] & (OBJ_ENABLED | 7)) != (OBJ_ENABLED | cp))) return FALSE;
    for (u16 i = 0; i < 16; i++) {
        const Char *r = (const Char *)(d + GS_CHARS + i * SV_CHAR);
        if (r->actor >= sizeof(char_prop_tbl) / 22 || r->level > 99) return FALSE;
        if ((cf[i] & OBJ_ENABLED) && (cf[i] & 7) && !r->level) return FALSE;
    }
    for (u16 i = 0; i < 256; i++) if (d[GS_QTY + i] > 99) return FALSE;
    for (u16 i = 0; i < 648; i++) {
        u8 v = d[GS_SPELLS + i];
        if (v > 99 && v != 0x80 && v != 0xff) return FALSE;
    }
    if ((c[0] & 15) > 5 || c[0] >> 4 > 5 || (c[2] & 15) > 5 || c[2] >> 4 > 2 ||
        (c[3] & ~CFG_B_FLAGS) || (c[4] & ~CFG_C_FLAGS)) return FALSE;
    for (u16 i = 0; i < 8; i++) if (d[GS_PARTY_Z + i] > 3) return FALSE;
    return buf[14] < 4 && buf[15] < 4;
}
static void img_put(u16 at, const u8 *buf, u32 magic)
{
    u8 m[4];
    put32(m, magic);
    sram_zero(at, 4);
    sram_put(at + 4, buf + 4, SLOT_SIZE - 4);
    sram_put(at, m, 4);
}
volatile u8 dbg_saves DBG_RAM;
static void save_game(u8 k)
{
    if (DBG) dbg_saves++;
    u8 *buf = SLOT_BUF;
    u16 seq = 0;
    if (slot_fetch(k, buf)) seq = get16(buf + 6) + 1;
    save_build(buf, k, seq);
    img_put(JOURNAL_AT, buf, JOURNAL_MAGIC);
    img_put(slot_at(k), buf, SAVE_MAGIC);
    sram_zero(JOURNAL_AT, 4);
    u8 last = k + 1;
    sram_put(SRAM_LAST, &last, 1);
}
void journal_recover(void)
{
    u8 *buf = SLOT_BUF, h[10];
    sram_get(JOURNAL_AT, h, sizeof(h));
    if (get32(h) != JOURNAL_MAGIC) return;
    u8 k = h[5];
    if (k < MANUAL_SLOTS && img_fetch(JOURNAL_AT, buf, JOURNAL_MAGIC, k)) img_put(slot_at(k), buf, SAVE_MAGIC);
    sram_zero(JOURNAL_AT, 4);
}
void autosave(void)
{
    if (DBG) dbg_saves++;
    u8 *buf = SLOT_BUF;
    u16 seq;
    s8 n = auto_newest(&seq);
    u8 i = n < 0 ? 0 : n ^ 1;
    autosave_steps = steps_taken;
    save_build(buf, AUTO_ID + i, n < 0 ? 0 : seq + 1);
    img_put(AUTO_AT(i), buf, AUTO_MAGIC);
    u8 last = SRAM_LAST_AUTO;
    sram_put(SRAM_LAST, &last, 1);
}
static bool read_slot(u8 k)
{
    SlotSum *ss = &SUMS[k];
    memset(ss, 0, sizeof(*ss));
    memset(ss->party, 0xff, 4);
    u8 *buf = SLOT_BUF;
    s8 n = k ? 0 : auto_newest(NULL);
    if (n < 0) return FALSE;
    u16 at = k ? slot_at(k - 1) : AUTO_AT(n);
    sram_get(at, buf, SV_HEAD + GS_LIST);
    if (!head_ok(buf, k ? SAVE_MAGIC : AUTO_MAGIC, k ? k - 1 : AUTO_ID + n)) return FALSE;
    const u8 *d = buf + SV_HEAD;
    for (u16 c = 0; c < 16; c++) {
        u8 f = d[GS_CFLAGS + c];
        if ((f & 7) != d[GS_CUR_PARTY] || !(f & 0x40)) continue;
        u8 slot = (f >> 3) & 3;
        if (ss->party[slot] != 0xff) continue;
        ss->party[slot] = c;
        sram_get(at + SV_HEAD + GS_CHARS + c * SV_CHAR, (u8 *)&ss->ch[slot], SV_CHAR);
    }
    ss->hours = d[GS_TIME];
    ss->mins = d[GS_TIME + 1];
    ss->gil = get32(d + GS_GIL);
    ss->steps = get32(d + GS_STEPS);
    {
        u16 map = get16(buf + 10);
        s16 i = game_map_index(map);
        ss->world = map == 0;
        ss->title = !map ? buf[12] << 8 | buf[13] : i >= 0 ? game_area_titles[i] : MAP_NO_TITLE;
    }
    ss->valid = TRUE;
    return TRUE;
}
static bool slot_check(u8 k)
{
    if (row_fetch(k, SLOT_BUF) && slot_sane(SLOT_BUF)) return TRUE;
    memset(&SUMS[k], 0, sizeof(SUMS[k]));
    memset(SUMS[k].party, 0xff, 4);
    return FALSE;
}
static u8 last_slot(void)
{
    u8 k;
    sram_get(SRAM_LAST, &k, 1);
    return k == SRAM_LAST_AUTO ? 0 : k && k <= MANUAL_SLOTS ? k : 0;
}

volatile u8 dbg_save_slot DBG_RAM;
void dbg_save(void)
{
    if (dbg_save_slot == MANUAL_SLOTS) autosave();
    else save_game(dbg_save_slot < MANUAL_SLOTS ? dbg_save_slot : 0);
}

bool save_exists(void)
{
    for (u16 k = 0; k < SAVE_SLOTS; k++) if (read_slot(k)) return TRUE;
    return FALSE;
}

bool load_game(u8 k)
{
    u8 *buf = SLOT_BUF;
    if (!row_fetch(k, buf) || !slot_sane(buf)) return FALSE;
    const u8 *d = buf + SV_HEAD;
    obj_init_all();
    SYS_disableInts();
    memcpy(gstate, d, GS_LEN);
    SYS_enableInts();
    const u8 *c = d + SV_CFG;
    cfg_battle = (c[0] & 0x77) | c[3];
    cfg_menu = c[1];
    sound_set_cd(!(cfg_menu & CFG_CD_OFF));
    cfg_ctrl = (c[2] & 7) | (c[2] >> 4) << 5 | c[4];
    autosave_steps = get32(d + SV_RESERVE);
    beast_load(d + SV_RESERVE + 4);
    { extern u8 veldt_idx; veldt_idx = c[7]; }
    { extern u8 airship_xy[2]; airship_xy[0] = d[SV_AIRSHIP + 2]; airship_xy[1] = d[SV_AIRSHIP + 3]; }
    for (u16 i = 0; i < 16; i++) {
        Obj *o = &obj[i];
        const u8 *r = d + SV_OBJS + i * SV_OBJ;
        o->flags = char_flags[i];
        o->actor = chars[i].actor;
        o->gfx = chars[i].gfx;
        o->move = o->move_saved = 0;
        o->spr = 1;
        o->map = get16(r);
        o->x = (s32)(r[2] * 16) << 8;
        o->y = (s32)(r[3] * 16) << 8;
        o->attr_top = (o->attr_top & 0xf1) | 0x20 | r[4];
        o->attr_btm = (o->attr_btm & 0xf1) | 0x20 | r[4];
        o->z = r[5];
    }
    if (party_slot[0] != OBJ_NONE) obj[party_slot[0]].move = obj[party_slot[0]].move_saved = MOVE_USER;
    obj_sort();
    next_map = get16(buf + 10);
    next_x = buf[12];
    next_y = buf[13];
    next_facing = buf[14];
    next_z = buf[15];
    next_title = FALSE;
    map_flags = 0x80 | (next_map < 3 ? d[SV_CFG + 6] & 3 : 0);
    map_load_pending = TRUE;
    return TRUE;
}
bool menu_check(void)
{
    if (!(pad_pressed & BUTTON_A) || !cur || map_load_pending || fade_state || battle_pending) return FALSE;
    if (event_running() || user_control_off || dlg_state != DLG_CLOSED || collision_pending || switch_on(0x1c2)) return FALSE;
    Obj *p = player();
    if (p->mdir || !OBJ_ON_TILE(p)) return FALSE;
    return TRUE;
}
enum {
    MS_FADE_OUT = 0x00, MS_FADE_IN = 0x01, MS_WAIT_FADE = 0x02,
    MS_FIELD_MENU_RETURN = 0x03, MS_FIELD_MENU_INIT = 0x04, MS_FIELD_MENU_SELECT = 0x05, MS_FIELD_MENU_CHAR = 0x06,
    MS_ITEM_INIT = 0x07, MS_ITEM_SELECT = 0x08, MS_STATUS_INIT = 0x0b, MS_STATUS_WAIT = 0x0c,
    MS_CONFIG_INIT = 0x0d, MS_CONFIG_SELECT = 0x0e, MS_ORDER_SELECT = 0x0f, MS_ORDER_MOVE = 0x10, MS_ORDER_ROW = 0x12,
    MS_SKILLS_INIT = 0x09, MS_SKILLS_SELECT = 0x0a, MS_SKILLS_MAGIC = 0x1a, MS_SKILLS_RAGE = 0x1d, MS_SKILLS_BLITZ = 0x33,
    MS_SKILLS_ESPER = 0x1e, MS_SKILLS_ESPER_ERROR = 0x34, MS_SKILLS_ESPER_DETAIL = 0x4d, MS_MAGIC_TARGET_INIT = 0x3a,
    MS_MAGIC_TARGET_SINGLE = 0x3b, MS_MAGIC_TARGET_RETURN = 0x3c, MS_MAGIC_TARGET_MULTI = 0x3d,
    MS_EQUIP_INIT = 0x35, MS_EQUIP_OPTIONS = 0x36, MS_EQUIP_SLOT_SELECT = 0x55, MS_EQUIP_REMOVE_SELECT = 0x56,
    MS_EQUIP_ITEM_SELECT = 0x57, MS_RELIC_INIT = 0x58, MS_RELIC_OPTIONS = 0x59, MS_RELIC_SLOT_SELECT = 0x5a,
    MS_RELIC_ITEM_SELECT = 0x5b, MS_RELIC_REMOVE_SELECT = 0x5c,
    MS_SAVE_INIT = 0x13, MS_SAVE_SELECT = 0x14, MS_SAVE_CONFIRM_INIT = 0x15, MS_SAVE_CONFIRM_SELECT = 0x16,
    MS_LOAD_INIT = 0x20, MS_LOAD_SELECT = 0x21, MS_LOAD_CONFIRM_INIT = 0x22, MS_LOAD_CONFIRM = 0x23,
    MS_ITEM_OPTIONS = 0x17, MS_ITEM_RARE = 0x18, MS_ITEM_MOVE = 0x19, MS_ITEM_CHAR_INIT = 0x6f,
    MS_ITEM_CHAR_SELECT = 0x70, MS_ITEM_CHAR_RETURN = 0x77, MS_ITEM_DETAILS = 0x64,
    MS_SHOP_INIT = 0x24, MS_SHOP_OPTIONS = 0x25, MS_SHOP_BUY_SELECT = 0x26, MS_SHOP_BUY_QTY = 0x27,
    MS_SHOP_BUY_RETURN = 0x28, MS_SHOP_SELL_SELECT = 0x29, MS_SHOP_SELL_QTY = 0x2a, MS_SHOP_SELL_RETURN = 0x2b,
    MS_NAME_CHANGE_INIT = 0x5d, MS_NAME_CHANGE_SELECT = 0x5f,
    MS_PARTY_INIT = 0x2c, MS_PARTY_SELECT_1 = 0x2d, MS_PARTY_SELECT_2 = 0x2e, MS_PARTY_STATUS_INIT = 0x42,
    MS_PARTY_STATUS_WAIT = 0x43, MS_PARTY_ERROR = 0x69, MS_PARTY_STATUS_RETURN = 0x7d,
    MS_BEAST_INIT = 0x82, MS_BEAST_SELECT = 0x83, MS_BCARD_INIT = 0x84, MS_BCARD = 0x85, MS_BCARD_END = 0x86,
    MS_MUSIC_INIT = 0x87, MS_MUSIC_SELECT = 0x88,
    MS_ESPER_OPEN = 0x80, MS_ESPER_CLOSE = 0x81,
    MS_TERMINATE = 0xff,
};
static u8 menu_state, next_state;
static u8 wait_counter;
static u8 main_sel;
#define CUR_MAIN 0x02
#define CUR_CHAR 0x04
#define CUR_CONFIRM 0x08
#define CUR_POS 0x10
static const u8 *cur_tbl;
static u8 cursors;
static u8 time_shown;
static void menu_time(u16 *tm)
{
    if (field_timer[0].flags & 0x10) {
        u16 s = divu_hw(field_timer[0].n, 60);
        tm[0] = divu_hw(s, 60);
        tm[1] = s - (u16)mulu_hw(tm[0], 60);
    } else { tm[0] = game_time[0]; tm[1] = game_time[1]; }
}
static void esper_back(void)
{
    esper_detail = FALSE; esper_err_t = 0;
    mag_top = esper_sv[0]; mag_x = esper_sv[1]; mag_y = esper_sv[2];
    esper_build();
    set_screen(SCR_MAGIC);
    menu_state = MS_SKILLS_ESPER;
}
static void main_cursor_init(void)
{
    cursors = CUR_MAIN;
    cursor_load(MC_MainMenuCursorProp);
    if (cfg_menu & 0x40) cur_c.y = main_mem;
    cursor_update(MP_MainMenuCursorPos);
}
static void select_main_option(void)
{
    main_sel = cur_c.sel;
    switch (main_sel) {
    case 0:
        sfx_menu(SFX_CONFIRM);
        menu_state = MS_FADE_OUT;
        next_state = MS_ITEM_INIT;
        break;
    case 1: case 2: case 3: case 4:
        sfx_menu(SFX_CONFIRM);
        cursors = CUR_CHAR;
        char_cursor_load();
        menu_state = MS_FIELD_MENU_CHAR;
        break;
    case 6:
        if (save_ok()) {
            sfx_menu(SFX_CONFIRM);
            sound_duck(TRUE);
            menu_state = MS_FADE_OUT;
            next_state = MS_SAVE_INIT;
        } else menu_invalid();
        break;
    default:
        sfx_menu(SFX_CONFIRM);
        menu_state = MS_FADE_OUT;
        next_state = MS_CONFIG_INIT;
        break;
    }
}
static bool slot_move(void)
{
    s16 n = SAVE_SLOTS - list_first + load_mode, r = list_sel == 0xff ? 0 : list_sel - list_first + load_mode;
    if (pad_rep & BUTTON_UP) r = r ? r - 1 : n - 1;
    else if (pad_rep & BUTTON_DOWN) r = r == n - 1 ? 0 : r + 1;
    else return FALSE;
    sfx_menu(SFX_CURSOR);
    list_sel = load_mode && !r ? 0xff : r - load_mode + list_first;
    u8 top = list_top;
    if (list_sel != 0xff) {
        if (list_sel < list_top) list_top = list_sel;
        if (list_sel > list_top + 2) list_top = list_sel - 2;
    } else list_top = list_first;
    slot_chars(TRUE);
    return top != list_top;
}
static bool item_list_move(void)
{
    const s16 last = (ITEM_MAX_TOP + ITEM_ROWS) * ITEM_COLS - 1;
    s16 sel = item_sel, top = item_top;
    bool a3 = !pad_six() && (pad_prev & BUTTON_A);
    if (a3 && (pad_rep & BUTTON_LEFT)) { sel -= ITEM_ROWS * ITEM_COLS; top -= ITEM_ROWS; }
    else if (a3 && (pad_rep & BUTTON_RIGHT)) { sel += ITEM_ROWS * ITEM_COLS; top += ITEM_ROWS; }
    else if (pad_rep & BUTTON_UP) { if (sel >= ITEM_COLS) sel -= ITEM_COLS; }
    else if (pad_rep & BUTTON_DOWN) { if (sel + ITEM_COLS <= last) sel += ITEM_COLS; }
    else if (ITEM_COLS > 1 && (pad_rep & BUTTON_LEFT)) { if (sel) sel--; }
    else if (ITEM_COLS > 1 && (pad_rep & BUTTON_RIGHT)) { if (sel < last) sel++; }
    else if (pad_rep & (ITEM_COLS > 1 ? BUTTON_Y : BUTTON_LEFT)) { sel -= ITEM_ROWS * ITEM_COLS; top -= ITEM_ROWS; }
    else if (pad_rep & (ITEM_COLS > 1 ? BUTTON_Z : BUTTON_RIGHT)) { sel += ITEM_ROWS * ITEM_COLS; top += ITEM_ROWS; }
    top = top < 0 ? 0 : top > ITEM_MAX_TOP ? ITEM_MAX_TOP : top;
    sel = sel < 0 ? item_sel % ITEM_COLS : sel > last ? last - (ITEM_COLS - 1) + item_sel % ITEM_COLS : sel;
    s16 row = sel / ITEM_COLS;
    if (row < top) top = row;
    if (row >= top + ITEM_ROWS) top = row - ITEM_ROWS + 1;
    if (sel == item_sel && top == item_top) return FALSE;
    sfx_menu(SFX_CURSOR);
    item_sel = sel; item_top = top;
    lst_scroll(top);
    return TRUE;
}
static void item_hand(void)
{
    hand_px(ITEM_HAND_X(item_sel % ITEM_COLS), MP_ItemListCursorPos[(item_sel / ITEM_COLS - item_top) * 2 + 1]);
    list_arrow(item_top, ITEM_MAX_TOP, divu_hw(0x70 * 245, ITEM_MAX_TOP), 0x58);
}

static void esper_list_marks(void)
{
    esper_heads(TRUE);
    if (MENU_WIDE) hand_px(ESP_COL_S(mag_x) * 8 - MENU_DX * 8, MAG_CELL0 + 4 + 12 * mag_y);
    else hand_px(MP_GenjuCursorPos[(mag_y * 2 + mag_x) * 2], MP_GenjuCursorPos[(mag_y * 2 + mag_x) * 2 + 1]);
    list_arrow(mag_top, ESPER_ROWS - MAG_ROWS, divu_hw(0x1000 * 19 / 256, ESPER_ROWS - MAG_ROWS), 0x60);
}
static bool shop_state(void);
static bool name_state(void);
static bool party_state(void);
static void do_state(void)
{
    if (shop_state() || name_state() || party_state()) return;
    switch (menu_state) {
    case MS_FADE_OUT:
        fade_menu(FALSE);
        wait_counter = 8;
        menu_state = MS_WAIT_FADE;
        break;
    case MS_FADE_IN:
        fade_menu(TRUE);
        wait_counter = 8;
        menu_state = MS_WAIT_FADE;
        break;
    case MS_WAIT_FADE:
        if (!wait_counter && !fade_state) menu_state = next_state;
        break;
    case MS_FIELD_MENU_INIT:
        hand_hide();
        sub = SUB_NONE;
        if (!brightness) VDP_setEnable(FALSE);
        set_screen(SCR_MAIN);
        VDP_setEnable(TRUE);
        { u16 tm[2]; menu_time(tm); time_shown = tm[1]; }
        main_cursor_init();
        next_state = MS_FIELD_MENU_SELECT;
        menu_state = MS_FADE_IN;
        break;
    case MS_FIELD_MENU_RETURN:
        main_cursor_init();
        menu_state = MS_FIELD_MENU_SELECT;
        break;
    case MS_FIELD_MENU_SELECT:
        if (pad_new & BUTTON_C) {
            select_main_option();
        } else if (pad_new & BUTTON_LEFT) {
            cursors = CUR_CHAR;
            char_cursor_load();
            menu_state = MS_ORDER_SELECT;
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            next_state = MS_TERMINATE;
            menu_state = MS_FADE_OUT;
        }
        break;
    case MS_FIELD_MENU_CHAR:
        if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            cursors = 0;
            menu_state = MS_FIELD_MENU_RETURN;
        } else if (pad_new & BUTTON_C) {
            u8 slot = cur_c.sel;
            if (main_sel == 1) {
                if (skills_valid(slot_ch[slot])) {
                    sfx_menu(SFX_CONFIRM);
                    sel_index = slot;
                    cursors = 0;
                    hand_hide();
                    menu_state = MS_FADE_OUT;
                    next_state = MS_SKILLS_INIT;
                } else menu_invalid();
            } else if (main_sel == 4) {
                sfx_menu(SFX_CONFIRM);
                sel_index = slot;
                cursors = 0;
                hand_hide();
                menu_state = MS_FADE_OUT;
                next_state = MS_STATUS_INIT;
            } else if (equip_valid(slot_ch[slot], main_sel == 3)) {
                sfx_menu(SFX_CONFIRM);
                sel_index = slot;
                cursors = 0;
                hand_hide();
                menu_state = MS_FADE_OUT;
                next_state = main_sel == 2 ? MS_EQUIP_INIT : MS_RELIC_INIT;
            } else menu_invalid();
        }
        break;
    case MS_ORDER_SELECT:
        if (pad_new & (BUTTON_B | BUTTON_RIGHT)) {
            sfx_menu(SFX_CANCEL);
            cursors = 0;
            menu_state = MS_FIELD_MENU_RETURN;
        } else if (pad_new & BUTTON_C) {
            sfx_menu(SFX_CONFIRM);
            sel_index = cur_c.sel;
            menu_state = MS_ORDER_MOVE;
        }
        break;
    case MS_ORDER_MOVE:
        if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            menu_state = MS_ORDER_SELECT;
        } else if (pad_new & BUTTON_C) {
            sfx_menu(SFX_CONFIRM);
            u8 a = slot_ch[sel_index], b = slot_ch[cur_c.sel], dest = cur_c.sel;
            if (cur_c.sel == sel_index) {
                char_flags[a] ^= 0x20;
                portraits(TRUE);
                char_cursor_load();
                cur_c.y = sel_index;
                cursor_update(char_pos);
                wait_counter = 12;
                menu_state = MS_ORDER_ROW;
            } else {
                char_flags[a] = (char_flags[a] & ~0x18) | (cur_c.sel << 3);
                if (b != 0xff) char_flags[b] = (char_flags[b] & ~0x18) | (sel_index << 3);
                for (u8 *p = cur_mem.skill; p < cur_mem.skill + 12; p += 4) {
                    u8 x = p[sel_index]; p[sel_index] = p[dest]; p[dest] = x;
                }
                find_party();
                portraits(FALSE);
                VDP_updateSprites(spr_n, DMA_QUEUE);
                SYS_doVBlankProcess();
                render_rows_cols(1 + 6 * sel_index, 7 + 6 * sel_index, 0);
                render_rows_cols(1 + 6 * dest, 7 + 6 * dest, 0);
                portraits(TRUE);
                pal_load(0, 0);
                char_cursor_load();
                cur_c.y = dest;
                cursor_update(char_pos);
                menu_state = MS_ORDER_SELECT;
            }
        }
        break;
    case MS_ORDER_ROW:
        if (!wait_counter) menu_state = MS_ORDER_SELECT;
        break;
    case MS_CONFIG_INIT:
        cfg_follow(cfg_row);
        set_screen(SCR_CONFIG);
        cursors = CUR_POS;
        cur_tbl = cfg_cur_ram;
        cursor_load(cfg_cur_prop);
        cur_c.y = cfg_row;
        cursor_update(cur_tbl);
        next_state = MS_CONFIG_SELECT;
        menu_state = MS_FADE_IN;
        break;
    case MS_CONFIG_SELECT:
        if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            cursors = 0;
            next_state = MS_FIELD_MENU_INIT;
            menu_state = MS_FADE_OUT;
            break;
        } else if (pad_rep & (BUTTON_LEFT | BUTTON_RIGHT)) change_config(CFG_ROW(cur_c.sel), pad_rep & BUTTON_RIGHT);
        else if (pad_new & BUTTON_C) {
            cfg_row = cur_c.y;
            if (cur_c.sel >= CFG_BEAST) {
                sfx_menu(SFX_CONFIRM);
                cursors = 0;
                hand_hide();
                next_state = cur_c.sel == CFG_BEAST ? MS_BEAST_INIT : MS_MUSIC_INIT;
                menu_state = MS_FADE_OUT;
            } else if (cur_c.sel == 3 && !(cfg_battle & 0x80))
                sfx_menu(SFX_ERROR);
        }
        cfg_arrows();
        break;
    case MS_MUSIC_INIT:
        mus_play = sound_keep();
        mus_touched = FALSE;
        set_screen(SCR_MUSIC);
        mus_marks();
        next_state = MS_MUSIC_SELECT;
        menu_state = MS_FADE_IN;
        break;
    case MS_MUSIC_SELECT:
        if (pad_new & (BUTTON_B | BUTTON_START)) {
            sfx_menu(SFX_CANCEL);
            mus_back();
            hand_hide();
            arrows(FALSE, FALSE);
            next_state = MS_CONFIG_INIT;
            menu_state = MS_FADE_OUT;
            break;
        }
        if (pad_new & BUTTON_C) {
            mus_touched = TRUE;
            sound_play_song(MUS[mus_sel], 0);
            mus_mark(MUS[mus_sel]);
        } else if (pad_new & BUTTON_A) {
            mus_touched = TRUE;
            sound_fade_out(0);
            mus_mark(0);
        } else if (mdplus_on && (pad_new & (BUTTON_LEFT | BUTTON_RIGHT))) {
            sound_set_cd(!mdplus_enabled);
            render(0x01);
        }
        mus_move();
        mus_marks();
        break;
    case MS_BEAST_INIT:
        beast_follow();
        set_screen(SCR_BEAST);
        beast_marks();
        next_state = MS_BEAST_SELECT;
        menu_state = MS_FADE_IN;
        break;
    case MS_BEAST_SELECT:
        if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            hand_hide();
            arrows(FALSE, FALSE);
            next_state = MS_CONFIG_INIT;
            menu_state = MS_FADE_OUT;
            break;
        }
        if (pad_new & BUTTON_C) {
            if (met(monster_defs[BL[bl_sel]].id)) {
                sfx_menu(SFX_CONFIRM);
                hand_hide();
                arrows(FALSE, FALSE);
                bl_page = 0;
                next_state = MS_BCARD_INIT;
                menu_state = MS_FADE_OUT;
                break;
            }
            sfx_menu(SFX_ERROR);
        }
        beast_move();
        beast_marks();
        break;
    case MS_BCARD_INIT:
        beast_card(TRUE);
        next_state = MS_BCARD;
        menu_state = MS_FADE_IN;
        break;
    case MS_BCARD:
        if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            next_state = MS_BCARD_END;
            menu_state = MS_FADE_OUT;
        } else if (pad_new & (BUTTON_LEFT | BUTTON_RIGHT)) {
            sfx_menu(SFX_CURSOR);
            bl_page ^= 1;
            beast_card(TRUE);
        } else if (pad_rep & (BUTTON_UP | BUTTON_DOWN)) {
            if (beast_step(pad_rep & BUTTON_DOWN ? 1 : -1)) { sfx_menu(SFX_CURSOR); beast_card(FALSE); }
        }
        break;
    case MS_BCARD_END:
        det_nspr = 0;
        det_sprites();
        menu_state = MS_BEAST_INIT;
        break;
    case MS_STATUS_INIT:
        sub = SUB_NONE;
        set_screen(SCR_STATUS);
        next_state = MS_STATUS_WAIT;
        menu_state = MS_FADE_IN;
        break;
    case MS_STATUS_WAIT:
        if (pad_new & (BUTTON_RIGHT | BUTTON_LEFT)) {
            u8 was = sel_index;
            do sel_index = (sel_index + ((pad_new & BUTTON_RIGHT) ? 1 : 3)) & 3; while (slot_ch[sel_index] == 0xff);
            if (sel_index != was) {
                sfx_menu(SFX_CURSOR);
                render(0x0f);
                portraits(TRUE);
            }
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            next_state = MS_FIELD_MENU_INIT;
            menu_state = MS_FADE_OUT;
        }
        break;
    case MS_EQUIP_INIT:
    case MS_RELIC_INIT:
        relic = menu_state == MS_RELIC_INIT;
        if (relic) relic_note();
        eq_title = 0;
        eq_listing = FALSE;
        set_screen(SCR_EQUIP);
        cursors = CUR_POS;
        cur_tbl = relic ? MP_RelicOptionCursorPos : eq_opt_pos();
        cursor_load(relic ? MC_RelicOptionCursorProp : MC_EquipOptionCursorProp);
        cursor_update(cur_tbl);
        next_state = relic ? MS_RELIC_OPTIONS : MS_EQUIP_OPTIONS;
        menu_state = MS_FADE_IN;
        break;
    case MS_EQUIP_OPTIONS:
    case MS_RELIC_OPTIONS:
        if (pad_new & BUTTON_C) {
            sfx_menu(SFX_CONFIRM);
            u8 opt = cur_c.sel;
            if (relic) opt = opt ? 2 : 0;
            if (opt == 1 || opt == 3) {
                if (opt == 1) optimum(); else remove_all();
                render(0x0f);
                break;
            }
            eq_title = opt ? 2 : 1;
            set_screen(SCR_EQUIP);
            cur_tbl = relic ? MP_RelicSlotCursorPos : MP_EquipSlotCursorPos;
            cursor_load(relic ? MC_RelicSlotCursorProp : MC_EquipSlotCursorProp);
            cursor_update(cur_tbl);
            menu_state = relic ? (opt ? MS_RELIC_REMOVE_SELECT : MS_RELIC_SLOT_SELECT) :
                         (opt ? MS_EQUIP_REMOVE_SELECT : MS_EQUIP_SLOT_SELECT);
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            if (relic && chars[slot_ch[sel_index]].actor != 0x0d && relic_reequip()) {
                if (cfg_menu & 0x10) remove_all(); else optimum();
            }
            eq_restore();
            cursors = 0;
            next_state = MS_FIELD_MENU_INIT;
            menu_state = MS_FADE_OUT;
        } else if (pad_new & (BUTTON_A | BUTTON_START)) {
            if (eq_step(pad_new & BUTTON_A, relic)) { sfx_menu(SFX_CURSOR); if (relic) relic_note(); set_screen(SCR_EQUIP); }
        }
        break;
    case MS_EQUIP_SLOT_SELECT:
    case MS_RELIC_SLOT_SELECT:
    case MS_EQUIP_REMOVE_SELECT:
    case MS_RELIC_REMOVE_SELECT: {
        bool remove = menu_state == MS_EQUIP_REMOVE_SELECT || menu_state == MS_RELIC_REMOVE_SELECT;
        if (pad_new & BUTTON_C) {
            sfx_menu(SFX_CONFIRM);
            eq_slot = cur_c.sel;
            if (remove) {
                u8 *g = &eq_gear()[relic ? 4 + eq_slot : eq_slot];
                inc_item(*g);
                *g = 0xff;
                render(0x0f);
                break;
            }
            get_valid_slot();
            if (!eq_n) break;
            eq_sel = eq_top = 0;
            eq_listing = TRUE;
            render(0x0f);
            cur_tbl = MP_EquipListCursorPos;
            cursor_load(MC_EquipListCursorProp);
            cursor_update(cur_tbl);
            cursors = 0;
            menu_state = relic ? MS_RELIC_ITEM_SELECT : MS_EQUIP_ITEM_SELECT;
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            eq_title = 0;
            set_screen(SCR_EQUIP);
            cur_tbl = relic ? MP_RelicOptionCursorPos : eq_opt_pos();
            cursor_load(relic ? MC_RelicOptionCursorProp : MC_EquipOptionCursorProp);
            cursor_update(cur_tbl);
            menu_state = relic ? MS_RELIC_OPTIONS : MS_EQUIP_OPTIONS;
        } else if (pad_new & (BUTTON_A | BUTTON_START)) {
            if (eq_step(pad_new & BUTTON_A, relic)) { sfx_menu(SFX_CURSOR); if (relic) relic_note(); set_screen(SCR_EQUIP); }
        }
        break;
    }
    case MS_EQUIP_ITEM_SELECT:
    case MS_RELIC_ITEM_SELECT: {
        bool back = FALSE;
        bool a3 = !pad_six() && (pad_prev & BUTTON_A);
        s16 pg = (pad_rep & BUTTON_Y) || (a3 && (pad_rep & BUTTON_LEFT)) ? -EQ_ROWS :
                 (pad_rep & BUTTON_Z) || (a3 && (pad_rep & BUTTON_RIGHT)) ? EQ_ROWS : 0;
        if (eq_n <= EQ_ROWS) pg = 0;
        if (eq_n && (pg || (pad_rep & (BUTTON_UP | BUTTON_DOWN)))) {
            s16 n = eq_sel + (pg ? pg : (pad_rep & BUTTON_UP) ? -1 : 1);
            if (pg) n = n < 0 ? 0 : n >= eq_n ? eq_n - 1 : n;
            if (n >= 0 && n < eq_n && n != eq_sel) {
                u8 top0 = eq_top;
                eq_sel = n;
                if (pg) {
                    s16 t = eq_top + pg;
                    eq_top = t < 0 ? 0 : t > eq_n - EQ_ROWS ? eq_n - EQ_ROWS : t;
                }
                sfx_menu(SFX_CURSOR);
                if (eq_sel < eq_top) eq_top = eq_sel;
                if (eq_sel >= eq_top + EQ_ROWS) eq_top = eq_sel - EQ_ROWS + 1;
                if (eq_top != top0) render(0x0e);
                else {
                    s16 y0 = layer_y(ML_BG3A, 17 * 8) - BM_Y * 8, y1 = layer_y(ML_BG3A, (17 + 16) * 8) - BM_Y * 8 + 8;
                    eq_new_only = TRUE;
                    render_rows_cols(y0 / 8, (y1 + 7) / 8, PX(27 + EQ_DS) / 8);
                    eq_new_only = FALSE;
                }
            }
        }
        if (pad_new & BUTTON_C) {
            if (eq_n && can_equip(eq_sel)) {
                sfx_menu(SFX_CONFIRM);
                u8 *g = &eq_gear()[relic ? 4 + eq_slot : eq_slot];
                inc_item(*g);
                *g = items[eq_list[eq_sel]];
                dec_item(*g);
                back = TRUE;
            } else menu_invalid();
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            back = TRUE;
        }
        if (back) {
            eq_listing = FALSE;
            render(0x0f);
            cur_tbl = relic ? MP_RelicSlotCursorPos : MP_EquipSlotCursorPos;
            cursor_load(relic ? MC_RelicSlotCursorProp : MC_EquipSlotCursorProp);
            cur_c.y = eq_slot;
            cursor_update(cur_tbl);
            cursors = CUR_POS;
            menu_state = relic ? MS_RELIC_SLOT_SELECT : MS_EQUIP_SLOT_SELECT;
        } else hand_px(MENU_WIDE ? -24 : MP_EquipListCursorPos[0], MP_EquipListCursorPos[(eq_sel - eq_top) * 2 + 1]);
        break;
    }
    case MS_ITEM_INIT:
        item_sel = item_top = 0;
        if (CFG_CUR_MEM) { item_sel = cur_mem.item; item_top = cur_mem.item_top; }
    case MS_ITEM_CHAR_RETURN:
        cursors = 0;
        item_mode = IM_LIST;
        set_screen(SCR_ITEM);
        next_state = MS_ITEM_SELECT;
        menu_state = MS_FADE_IN;
        break;
    case MS_ITEM_SELECT:
    case MS_ITEM_MOVE: {
        if (item_list_move())
            desc_start(!inv_empty(item_sel) ? &item_desc[item_desc_ofs[items[item_sel]]] : NULL, DESC_ITEM);
        cur_mem.item = item_sel; cur_mem.item_top = item_top;
        if (menu_state == MS_ITEM_SELECT) {
            if (pad_new & BUTTON_B) {
                sfx_menu(SFX_CANCEL);
                item_mode = IM_OPTIONS;
                render(0x01);
                cursors = CUR_POS;
                cur_tbl = MP_ItemOptionCursorPos;
                cursor_load(MC_ItemOptionCursorProp);
                cursor_update(cur_tbl);
                arrows(FALSE, FALSE);
                menu_state = MS_ITEM_OPTIONS;
                break;
            } else if (pad_new & BUTTON_C) {
                sfx_menu(SFX_CONFIRM);
                item_mark = item_sel;
                menu_state = MS_ITEM_MOVE;
            }
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            menu_state = MS_ITEM_SELECT;
        } else if (pad_new & BUTTON_C) {
            sfx_menu(SFX_CONFIRM);
            menu_state = MS_ITEM_SELECT;
            if (item_mark != item_sel) {
                u8 a = items[item_mark], q = item_qty[item_mark];
                items[item_mark] = items[item_sel]; item_qty[item_mark] = item_qty[item_sel];
                items[item_sel] = a; item_qty[item_sel] = q;
                render(0x0f);
            } else if (!inv_empty(item_sel)) {
                u8 id = items[item_sel], t = item_prop[id * 30];
                if (id != ID_MEGALIXIR && (t & 7) == 6 && (t & 0x40) && id != ID_WARP_STONE &&
                    ((id != ID_TENT && id != ID_SLEEPING_BAG) || save_ok())) {
                    if (id == ID_TENT) {
                        dec_item(id);
                        menu_tent = TRUE;
                        next_state = MS_TERMINATE;
                        menu_state = MS_FADE_OUT;
                    } else {
                        item_mark = item_sel;
                        next_state = MS_ITEM_CHAR_INIT;
                        menu_state = MS_FADE_OUT;
                    }
                } else if ((t & 7) != 6 && (t & 7)) {
                    det_show(IM_DETAILS);
                    menu_state = MS_ITEM_DETAILS;
                    break;
                }
            }
        }
        item_hand();
        if (menu_state == MS_ITEM_MOVE && item_mark / ITEM_COLS >= item_top && item_mark / ITEM_COLS < item_top + ITEM_ROWS)
            spr_full(1, ITEM_HAND_X(item_mark % ITEM_COLS) + mx * 8,
                     MP_ItemListCursorPos[(item_mark / ITEM_COLS - item_top) * 2 + 1] + 1 - 2,
                     SPRITE_SIZE(2, 2), TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_HAND), 2);
        else VDP_setSpriteFull(1, -16, -16, SPRITE_SIZE(1, 1), 0, 2);
        break;
    }
    case MS_ITEM_DETAILS:
        if (item_mode == IM_DETAILS) {
            if (pad_new & (BUTTON_C | BUTTON_LEFT)) { sfx_menu(SFX_CONFIRM); det_show(IM_DETAILS_B); }
            else if (pad_new & BUTTON_B) {
                sfx_menu(SFX_CANCEL);
                det_show(IM_LIST);
                menu_state = MS_ITEM_SELECT;
            }
        } else if (pad_new & (BUTTON_B | BUTTON_RIGHT)) { sfx_menu(SFX_CANCEL); det_show(IM_DETAILS); }
        break;
    case MS_ITEM_OPTIONS:
        if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            cursors = 0;
            next_state = MS_FIELD_MENU_INIT;
            menu_state = MS_FADE_OUT;
        } else if (pad_new & BUTTON_C) {
            sfx_menu(SFX_CONFIRM);
            if (cur_c.sel == 0) {
                cursors = 0;
                item_mode = IM_LIST;
                render(0x0f);
                menu_state = MS_ITEM_SELECT;
            } else if (cur_c.sel == 1) {
                static const char *const arr_name[3] = { "Sorted by type", "Sorted by name", "Sorted by quantity" };
                u8 o = arr_next;
                arr_next = (u8)(o + 1) % 3;
                arrange(o);
                render(0x0f);
                desc_note(arr_name[o]);
            } else {
                nrare = 0;
                for (u16 b = 0; b < 20; b++) if (event_bits[0x3a + (b >> 3)] >> (b & 7) & 1) rare_list[nrare++] = b;
                rare_sel = 0;
                item_mode = IM_RARE;
                render(0x0f);
                cur_tbl = MP_RareItemCursorPos;
                cursor_load(MC_RareItemCursorProp);
                cursor_update(cur_tbl);
                menu_state = MS_ITEM_RARE;
            }
        }
        break;
    case MS_ITEM_RARE:
        if (cur_c.sel != rare_sel) { rare_sel = cur_c.sel; render(0x01); }
        if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            item_mode = IM_OPTIONS;
            render(0x0f);
            cur_tbl = MP_ItemOptionCursorPos;
            cursor_load(MC_ItemOptionCursorProp);
            cur_c.x = 2;
            cursor_update(cur_tbl);
            menu_state = MS_ITEM_OPTIONS;
        }
        break;
    case MS_ITEM_CHAR_INIT:
        arrows(FALSE, FALSE);
        set_screen(SCR_ITEM_TARGET);
        cursors = CUR_CHAR;
        char_cursor_load();
        next_state = MS_ITEM_CHAR_SELECT;
        menu_state = MS_FADE_IN;
        break;
    case MS_ITEM_CHAR_SELECT:
        if (pad_new & BUTTON_C) {
            u8 c = slot_ch[cur_c.sel];
            if (c != 0xff && !inv_empty(item_mark) && can_use_item(items[item_mark], &chars[c])) {
                sound_sfx(0xc5);
                use_item(item_mark, c);
                render(0x0f);
                if (inv_empty(item_mark)) { cursors = 0; next_state = MS_ITEM_CHAR_RETURN; menu_state = MS_FADE_OUT; }
            } else menu_invalid();
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            cursors = 0;
            next_state = MS_ITEM_CHAR_RETURN;
            menu_state = MS_FADE_OUT;
        }
        break;
    case MS_SKILLS_INIT: {
        bool lit = brightness != 0;
        if (lit) { fade_state = 0; brightness = 0; pal_load(0, 0); VDP_setEnable(FALSE); }
        update_skill_ink(slot_ch[sel_index]);
        mag_mp_view = FALSE;
        set_screen(SCR_SKILLS);
        cursors = CUR_POS;
        cur_tbl = MP_SkillsCursorPos;
        cursor_load(MC_SkillsCursorProp);
        if (CFG_CUR_MEM) cur_c.y = cur_mem.skill[sel_index] ^ 1;
        cursor_update(cur_tbl);
        if (lit) { screen_update(); SYS_doVBlankProcess(); VDP_setEnable(TRUE); }
        next_state = MS_SKILLS_SELECT;
        menu_state = MS_FADE_IN;
        break;
    }
    case MS_SKILLS_SELECT:
        arrows(FALSE, FALSE);
        cur_mem.skill[sel_index] = cur_c.y ^ 1;
        if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            cursors = 0;
            next_state = MS_FIELD_MENU_INIT;
            menu_state = MS_FADE_OUT;
        } else if (pad_new & BUTTON_C) {
            skill_row = cur_c.y;
            if (skill_ink[cur_c.sel] != UI_TEXT || (cur_c.sel != 0 && cur_c.sel != 1 && cur_c.sel != 3 && cur_c.sel != 4 && cur_c.sel != 5))
                menu_invalid();
            else if (cur_c.sel == 0) {
                sfx_menu(SFX_CONFIRM);
                cursors = 0;
                next_state = MS_ESPER_OPEN;
                menu_state = MS_FADE_OUT;
            }
            else if (cur_c.sel == 4) {
                sfx_menu(SFX_CONFIRM);
                mag_top = mag_x = mag_y = 0;
                lore_page = TRUE;
                cursors = 0;
                set_screen(SCR_MAGIC);
                menu_state = MS_SKILLS_RAGE;
            }
            else if (cur_c.sel == 5) {
                sfx_menu(SFX_CONFIRM);
                mag_top = mag_x = mag_y = 0;
                rage_page = TRUE;
                cursors = 0;
                set_screen(SCR_MAGIC);
                menu_state = MS_SKILLS_RAGE;
            } else if (cur_c.sel == 3) {
                sfx_menu(SFX_CONFIRM);
                blitz_sel = 0;
                set_screen(SCR_BLITZ);
                cursors = CUR_POS;
                cur_tbl = MP_AbilityCursorPos;
                cursor_load(MC_AbilityCursorProp);
                cursor_update(cur_tbl);
                menu_state = MS_SKILLS_BLITZ;
            } else {
                sfx_menu(SFX_CONFIRM);
                mag_top = mag_x = mag_y = 0;
                rage_page = lore_page = FALSE;
                calc_magic_order(slot_ch[sel_index]);
                if (CFG_CUR_MEM) mag_goto(cur_mem.mag[sel_index], cur_mem.mag_y[sel_index]);
                cursors = 0;
                set_screen(SCR_MAGIC);
                menu_state = MS_SKILLS_MAGIC;
            }
        } else if (pad_new & (BUTTON_RIGHT | BUTTON_LEFT)) {
            u8 was = sel_index;
            do sel_index = (sel_index + ((pad_new & BUTTON_RIGHT) ? 1 : 3)) & 3;
            while (slot_ch[sel_index] == 0xff || !skills_valid(slot_ch[sel_index]));
            if (sel_index != was) {
                sfx_menu(SFX_CURSOR);
                cursors = 0;
                menu_state = MS_SKILLS_INIT;
            }
        }
        break;
    case MS_SKILLS_MAGIC: {
        u8 mv = mag_move();
        if (mv == 2) lst_scroll(mag_top);
        if (mv) render_rows_cols(4, 5, PX(27) / 8);
        cur_mem.mag[sel_index] = MAG_IDX(); cur_mem.mag_y[sel_index] = mag_y;
        static u16 mag_pad_was;
        bool a_go = pad_six() ? (pad_new & BUTTON_A) : (mag_pad_was & BUTTON_A) && !(pad_prev & BUTTON_A) && !mag_a_used;
        if (!(pad_prev & BUTTON_A)) mag_a_used = FALSE;
        mag_pad_was = pad_prev;
        if (a_go) {
            sfx_menu(SFX_CONFIRM);
            u8 k = MAG_IDX();
            mag_mp_view = !mag_mp_view;
            mag_goto(k, mag_y);
            calc_magic_order(slot_ch[sel_index]);
            render(0x0f);
        } else if (pad_new & BUTTON_C) {
            u8 k = MAG_IDX();
            if (MINK[k] != UI_TEXT) sfx_menu(SFX_ERROR);
            else {
                sfx_menu(SFX_CONFIRM);
                mag_pick = k;
                arrows(FALSE, FALSE);
                hand_hide();
                next_state = MS_MAGIC_TARGET_INIT;
                menu_state = MS_FADE_OUT;
                break;
            }
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            arrows(FALSE, FALSE);
            set_screen(SCR_SKILLS);
            cursors = CUR_POS;
            cur_tbl = MP_SkillsCursorPos;
            cursor_load(MC_SkillsCursorProp);
            cur_c.y = skill_row;
            cursor_update(cur_tbl);
            menu_state = MS_SKILLS_SELECT;
            break;
        }
        if (MENU_WIDE)
            hand_px(MAG_COL_S(mag_x) * 8 - MENU_DX * 8, MAG_CELL0 + 4 + 12 * mag_y);
        else hand_px(MP_MagicCursorPos[(mag_y * 2 + mag_x) * 2], MP_MagicCursorPos[(mag_y * 2 + mag_x) * 2 + 1]);
        list_arrow(mag_top, MAG_MAX_TOP, divu_hw(0x050d * 19, MAG_MAX_TOP), 0x68);
        break;
    }
    case MS_SKILLS_RAGE: {
        u8 mv = mag_move();
        if (mv == 2) lst_scroll(mag_top);
        if (mv) { if (lore_page) lore_desc_show(); else rage_desc_show(); }
        if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            arrows(FALSE, FALSE);
            rage_page = lore_page = FALSE;
            set_screen(SCR_SKILLS);
            cursors = CUR_POS;
            cur_tbl = MP_SkillsCursorPos;
            cursor_load(MC_SkillsCursorProp);
            cur_c.y = skill_row;
            cursor_update(cur_tbl);
            menu_state = MS_SKILLS_SELECT;
            break;
        }
        if (lore_page) hand_px(8, MAG_CELL0 + 4 + 12 * mag_y);
        else if (MENU_WIDE) hand_px(RAGE_COL_S(mag_x) * 8 - MENU_DX * 8, MAG_CELL0 + 4 + 12 * mag_y);
        else hand_px(MP_RageCursorPos[(mag_y * 2 + mag_x) * 2], MP_RageCursorPos[(mag_y * 2 + mag_x) * 2 + 1]);
        if (lore_page) list_arrow(mag_top, LORE_ROWS - MAG_ROWS, divu_hw(0x050d * 19, LORE_ROWS - MAG_ROWS), 0x68);
        else list_arrow(mag_top, RAGE_ROWS - MAG_ROWS, MENU_WIDE ? 0x00ce : 0x00cc, 0x68);
        break;
    }
    case MS_SKILLS_ESPER: {
        u8 mv = mag_move();
        if (mv == 2) lst_scroll(mag_top);
        if (mv) render_rows_cols(4, 5, PX(MT_SKILLS_GENJU_TITLE[1]) / 8);
        static u16 esp_pad_was;
        bool a_go = pad_six() ? (pad_new & BUTTON_A) : (esp_pad_was & BUTTON_A) && !(pad_prev & BUTTON_A) && !mag_a_used;
        if (!(pad_prev & BUTTON_A)) mag_a_used = FALSE;
        esp_pad_was = pad_prev;
        if (a_go || (pad_new & BUTTON_START)) {
            u8 was = sel_index;
            do sel_index = (sel_index + (a_go ? 1 : 3)) & 3;
            while (slot_ch[sel_index] == 0xff || !skills_valid(slot_ch[sel_index]));
            if (sel_index != was) {
                sfx_menu(SFX_CURSOR);
                arrows(FALSE, FALSE);
                next_state = MS_ESPER_OPEN;
                menu_state = MS_FADE_OUT;
                break;
            }
        }
        if (pad_new & BUTTON_X) {
            Char *vc = &chars[slot_ch[sel_index]];
            if (vc->esper == 0xff) sfx_menu(SFX_ERROR);
            else { sfx_menu(SFX_CONFIRM); vc->esper = 0xff; heads_top = 0xff; render(0x0f); }
        }
        if (pad_new & BUTTON_C) {
            sfx_menu(SFX_CONFIRM);
            u8 e = esper_cur();
            if (e != 0xff) {
                esper_pick = e;
                esper_sv[0] = mag_top; esper_sv[1] = mag_x; esper_sv[2] = mag_y;
                esper_detail = TRUE;
                esper_heads(FALSE);
                mag_x = mag_y = 0;
                arrows(FALSE, FALSE);
                set_screen(SCR_MAGIC);
                menu_state = MS_SKILLS_ESPER_DETAIL;
                break;
            }
            chars[slot_ch[sel_index]].esper = 0xff;
            render(0x0f);
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            arrows(FALSE, FALSE);
            next_state = MS_ESPER_CLOSE;
            menu_state = MS_FADE_OUT;
            break;
        }
        if (menu_state == MS_SKILLS_ESPER) esper_list_marks();
        break;
    }
    case MS_ESPER_OPEN:
        mag_top = mag_x = mag_y = 0;
        esper_build();
        esper_page = TRUE; esper_detail = FALSE; esper_err_t = 0;
        esper_self(FALSE);
        set_screen(SCR_MAGIC);
        heads_top = 0xff;
        esper_list_marks();
        next_state = MS_SKILLS_ESPER;
        menu_state = MS_FADE_IN;
        break;
    case MS_ESPER_CLOSE:
        hand_hide();
        esper_page = FALSE;
        set_screen(SCR_SKILLS);
        cursors = CUR_POS;
        cur_tbl = MP_SkillsCursorPos;
        cursor_load(MC_SkillsCursorProp);
        cur_c.y = skill_row;
        cursor_update(cur_tbl);
        next_state = MS_SKILLS_SELECT;
        menu_state = MS_FADE_IN;
        break;
    case MS_SKILLS_ESPER_DETAIL:
        if (pad_rep & (BUTTON_UP | BUTTON_DOWN)) {
            u8 y = mag_y;
            if ((pad_rep & BUTTON_UP) && y) y--;
            else if ((pad_rep & BUTTON_DOWN) && y < 6) y++;
            if (y != mag_y) { mag_y = y; sfx_menu(SFX_CURSOR); render_rows_cols(4, 5, PX(29) / 8); }
        }
        if ((pad_new & BUTTON_C) && mag_y == 0) {
            u8 o = esper_owner(esper_pick);
            if (o != 0xff) { chars[o].esper = 0xff; o = 0xff; }
            if (o != 0xff) {
                sfx_menu(SFX_ERROR);
                esper_err_o = o;
                esper_err_t = 0x20;
                render(0x0f);
                menu_state = MS_SKILLS_ESPER_ERROR;
                break;
            }
            sfx_menu(SFX_CONFIRM);
            chars[slot_ch[sel_index]].esper = esper_pick;
            esper_back();
            break;
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            esper_back();
            break;
        }
        hand_px(PX(mag_y ? 5 : 4) - px_dx, MAG_CELL0 + 4 + 12 * mag_y);
        break;
    case MS_SKILLS_ESPER_ERROR:
        if (esper_err_t && --esper_err_t) break;
        esper_back();
        break;
    case MS_SKILLS_BLITZ:
        if (cur_c.sel != blitz_sel) { blitz_sel = cur_c.sel; render_rows_cols(4, 5, PX(29) / 8); }
        if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            set_screen(SCR_SKILLS);
            cursors = CUR_POS;
            cur_tbl = MP_SkillsCursorPos;
            cursor_load(MC_SkillsCursorProp);
            cur_c.y = skill_row;
            cursor_update(cur_tbl);
            menu_state = MS_SKILLS_SELECT;
        }
        break;
    case MS_MAGIC_TARGET_INIT:
        set_screen(SCR_MAGIC_TARGET);
        cursors = CUR_CHAR;
        char_cursor_load();
        next_state = MS_MAGIC_TARGET_SINGLE;
        menu_state = MS_FADE_IN;
        break;
    case MS_MAGIC_TARGET_SINGLE:
    case MS_MAGIC_TARGET_MULTI: {
        u8 c = slot_ch[sel_index], id = MLIST[mag_pick];
        bool multi = menu_state == MS_MAGIC_TARGET_MULTI;
        if (pad_new & (BUTTON_LEFT | BUTTON_RIGHT | BUTTON_Y | BUTTON_Z)) {
            sfx_menu(SFX_CURSOR);
            if (multi) {
                multi_hands(FALSE);
                cursors = CUR_CHAR;
                char_cursor_load();
                menu_state = MS_MAGIC_TARGET_SINGLE;
            } else if (magic_prop[id][0] & 0x20) {
                cursors = 0;
                hand_hide();
                menu_state = MS_MAGIC_TARGET_MULTI;
            }
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            multi_hands(FALSE);
            cursors = 0;
            next_state = MS_MAGIC_TARGET_RETURN;
            menu_state = MS_FADE_OUT;
            break;
        } else if (pad_new & BUTTON_C) {
            bool any = FALSE;
            for (u16 sl = 0; sl < 4; sl++) {
                u8 t = slot_ch[sl];
                if (t == 0xff || (!multi && sl != cur_c.sel) || !can_cast(id, &chars[t])) continue;
                if (!any) { chars[c].mp -= mp_cost(c, id); sound_sfx(0xc5); any = TRUE; }
                cast_effect(c, t, id, multi);
            }
            if (!any) sfx_menu(SFX_ERROR);
            else {
                render(0x0f);
                if (chars[c].mp < mp_cost(c, id)) {
                    multi_hands(FALSE);
                    cursors = 0;
                    next_state = MS_MAGIC_TARGET_RETURN;
                    menu_state = MS_FADE_OUT;
                    break;
                }
            }
        }
        if (menu_state == MS_MAGIC_TARGET_MULTI) multi_hands(TRUE);
        break;
    }
    case MS_MAGIC_TARGET_RETURN:
        arrows(FALSE, FALSE);
        VDP_setSpriteFull(HAND4_SPR, -32, -32, SPRITE_SIZE(2, 2), 0, 0);
        calc_magic_order(slot_ch[sel_index]);
        cursors = 0;
        set_screen(SCR_MAGIC);
        next_state = MS_SKILLS_MAGIC;
        menu_state = MS_FADE_IN;
        break;
    case MS_SAVE_INIT:
    case MS_LOAD_INIT:
        load_mode = menu_state == MS_LOAD_INIT;
        cursors = 0;
        hand_hide();
        arrows(FALSE, FALSE);
        view = NULL;
        sub = SUB_NONE;
        for (u16 k = 0; k < SAVE_SLOTS; k++) read_slot(k);
        list_first = !SUMS[0].valid;
        list_sel = max(last_slot(), list_first);
        list_top = min(max(list_sel ? list_sel - 1 : 0, list_first), SAVE_SLOTS - 3);
        set_screen(SCR_SLOTS);
        slot_chars(TRUE);
        next_state = load_mode ? MS_LOAD_SELECT : MS_SAVE_SELECT;
        menu_state = MS_FADE_IN;
        break;
    case MS_SAVE_SELECT:
    case MS_LOAD_SELECT:
        if (slot_move()) render(0x0f);
        if (!load_mode && (pad_new & BUTTON_B)) {
            sfx_menu(SFX_CANCEL);
            sound_duck(FALSE);
            arrows(FALSE, FALSE);
            next_state = MS_FIELD_MENU_INIT;
            menu_state = MS_FADE_OUT;
        } else if (pad_new & BUTTON_C) {
            if (list_sel == 0xff) {
                sfx_menu(SFX_CONFIRM);
                load_result = -1;
                next_state = MS_TERMINATE;
                menu_state = MS_FADE_OUT;
            } else if (load_mode && SUMS[list_sel].valid && !slot_check(list_sel)) {
                sfx_menu(SFX_ERROR);
                slot_chars(TRUE);
                render(0x0f);
            } else if (!load_mode && list_sel == 0) {
                sfx_menu(SFX_ERROR);
            } else if (!SUMS[list_sel].valid) {
                if (load_mode) sfx_menu(SFX_ERROR);
                else {
                    sfx_menu(SFX_SUCCESS);
                    save_game(list_sel - 1);
                    read_slot(list_sel);
                    slot_chars(TRUE);
                    render(0x0f);
                }
            } else {
                sfx_menu(SFX_CONFIRM);
                next_state = load_mode ? MS_LOAD_CONFIRM_INIT : MS_SAVE_CONFIRM_INIT;
                menu_state = MS_FADE_OUT;
            }
        }
        if (menu_state == MS_SAVE_SELECT || menu_state == MS_LOAD_SELECT) {
            s16 r = list_sel == 0xff ? 0 : 1 + list_sel - list_top;
            hand_px(MP_GameLoadCursorPos[r * 2], MP_GameLoadCursorPos[r * 2 + 1]);
            arrows(FALSE, FALSE);
            list_arrow(list_top - list_first, SAVE_SLOTS - 3 - list_first, 0x15b7, 0x30);
        } else { arrows(FALSE, FALSE); slot_chars(FALSE); }
        break;
    case MS_SAVE_CONFIRM_INIT:
    case MS_LOAD_CONFIRM_INIT:
        view = &SUMS[list_sel];
        sub = menu_state == MS_SAVE_CONFIRM_INIT ? SUB_CONFIRM_SAVE : SUB_CONFIRM_LOAD;
        set_screen(SCR_CONFIRM);
        cursor_load(MC_SaveConfirmCursorProp);
        cursor_update(MP_SaveConfirmCursorPos);
        cursors = CUR_CONFIRM;
        next_state = menu_state == MS_SAVE_CONFIRM_INIT ? MS_SAVE_CONFIRM_SELECT : MS_LOAD_CONFIRM;
        menu_state = MS_FADE_IN;
        break;
    case MS_SAVE_CONFIRM_SELECT:
    case MS_LOAD_CONFIRM: {
        bool save = menu_state == MS_SAVE_CONFIRM_SELECT;
        if ((pad_new & BUTTON_B) || ((pad_new & BUTTON_C) && cur_c.sel)) {
            sfx_menu((pad_new & BUTTON_B) ? SFX_CANCEL : SFX_CONFIRM);
            cursors = 0;
            next_state = save ? MS_SAVE_INIT : MS_LOAD_INIT;
            menu_state = MS_FADE_OUT;
        } else if (pad_new & BUTTON_C) {
            sfx_menu(save ? SFX_SUCCESS : SFX_CONFIRM);
            cursors = 0;
            if (save) { save_game(list_sel - 1); next_state = MS_SAVE_INIT; }
            else { load_result = list_sel; next_state = MS_TERMINATE; }
            menu_state = MS_FADE_OUT;
        }
        break;
    }
    }
}
static void exec_tasks(void)
{
    if (cursors & CUR_MAIN) {
        cursor_move();
        cursor_update(MP_MainMenuCursorPos);
        main_mem = cur_c.y;
    } else if (cursors & CUR_CHAR) char_cursor_move();
    else if (cursors & CUR_CONFIRM) { cursor_move(); cursor_update(MP_SaveConfirmCursorPos); }
    else if (cursors & CUR_POS) {
        cursor_move();
        if (screen == SCR_CONFIG && cfg_follow(cur_c.y)) render(0x0f);
        cursor_update(cur_tbl);
    }
    if (cursors) hand_px(cur_c.px - ((cursors & CUR_CHAR) && screen == SCR_MAIN && MENU_WIDE ? 16 : 0), cur_c.py);
    u16 tm[2];
    menu_time(tm);
    if (screen == SCR_MAIN && tm[1] != time_shown) {
        time_shown = tm[1];
        render_cols(0x04, PX(23) / 8);
    }
    VDP_updateSprites(spr_n, DMA_QUEUE);
}
static void menu_bands(void)
{
    static const u8 lay_pal[3][4] = { { 0, 1, 2, 3 }, { 0, 0, 1, 1 }, { 0, 1, 1, 1 } };
    static const u8 lay_fv[3][4] = { { 0, 0, 0, 0 }, { 0, 1, 0, 1 }, { 0, 0, 1, 2 } };
    memcpy(band_pal, lay_pal[menu_layout], 4);
    memcpy(band_fv, lay_fv[menu_layout], 4);
    for (u16 k = 0; k < 4; k++) {
        if (menu_compact && k >= 2) { memcpy(pal_cur + k * 16, field_spr_pal + (k - 2) * 16, 32); continue; }
        memcpy(pal_cur + k * 16, win_pal, 32);
        pal_cur[k * 16 + INK_TEAL] = MENU_COL_TEAL;
    }
    for (u16 k = 0; k < 4; k++) pal_cur[band_pal[k] * 16 + band_fx[band_fv[k]]] = band_fill[WIN_STYLE][k];
    for (u16 v = 1; v < 3; v++) {
        if (band_fv[2] < v && band_fv[3] < v) break;
        u32 *t = (u32 *)(arena + 0x1c00);
        u32 to = band_fx[v] * 0x11111111u;
        for (u16 i = 0; i < UI_WIN_NTILES * 8; i++) {
            u32 w = ui_win_tiles[i], o = 0;
            for (u16 s = 0; s < 32; s += 4) o |= ((w >> s & 15) == UI_FILL ? to : w) & (15ul << s);
            t[i] = o;
        }
        VDP_loadTileData(t, T_WIN_ALT + (v - 1) * UI_WIN_NTILES, UI_WIN_NTILES, CPU);
    }
    ui_pal_set(menu_compact ? PAL0 : PAL3);
    pal_changed();
}
static void menu_screen(void)
{
    hud_clear();
    hud_wave(FALSE, 0);
    VDP_setEnable(FALSE);
    SYS_disableInts();
    close_title();
    if (MENU_WIDE) { VDP_setScreenWidth320(); mx = MENU_DX; }
    VDP_clearPlane(WINDOW, TRUE);
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    VDP_resetSprites();
    VDP_setWindowOnTop(28);
    SYS_enableInts();
    dlg_text_only = FALSE;
    pal_reload();
    load_hand();
    sti_load();
    hand_hide();
    arrows(FALSE, FALSE);
    VDP_setSpriteFull(HAND4_SPR, -32, -32, SPRITE_SIZE(2, 2), 0, 0);
    ui_pal_set(PAL3);
    pal_cur[48 + UI_SHADOW] = UI_COL_BLACK;
    pal_cur[48 + UI_TEXT] = UI_COL_WHITE;
    pal_cur[48 + UI_EXTRA] = UI_COL_EXTRA;
    pal_cur[48 + UI_GREY] = UI_COL_GREY;
    pal_cur[48 + UI_BLUE] = UI_COL_FILL;
    memcpy(win_pal, pal_cur + 48, 32);
    menu_compact = FALSE;
    menu_layout = 0;
    menu_bands();
    cursors = 0;
    view = NULL;
    pad_prev = JOY_readJoypad(JOY_1);
    VDP_setEnable(TRUE);
}
#define MOS_CAP 256
#define MOS_ORIG ((u32 *)mode_ram.m.state)
#define MOS_WORK ((u32 *)mode_ram.m.state + MOS_CAP * 8)
_Static_assert(MOS_CAP * 64 <= MENU_MOS_BYTES, "the menu mosaic's copies (the font-tile tables follow: game.h MENU_META)");
void mos_pixelate(u32 *dst, const u32 *src, u32 n, u32 s);
static u8 mos_t;
static u16 mos_n, mos_nrun;
static void mos_scan(u8 *seen, u16 map, u16 w, u16 h)
{
    for (u16 y = 0; y < h; y++) {
        SYS_disableInts();
        *(vu32 *)VDP_CTRL_PORT = VDP_READ_VRAM_ADDR((u32)map + y * w * 2);
        for (u16 x = 0; x < w; x++) { u16 t = *(vu16 *)VDP_DATA_PORT & 0x7ff; seen[t >> 3] |= 1 << (t & 7); }
        SYS_enableInts();
    }
}
static void mos_send(const u32 *buf)
{
    for (u16 r = 0, k = 0; r < mos_nrun; k += mos_run[r][1], r++)
        DMA_queueDma(DMA_VRAM, (void *)(buf + k * 8), mos_run[r][0] * 32, mos_run[r][1] * 16, 2);
}
static void menu_mosaic(void)
{
    DMA_flushQueue();
    u8 *seen = (u8 *)MOS_WORK;
    memset(seen, 0, 256);
    mos_scan(seen, VDP_getWindowAddress(), windowWidth, 28);
    mos_scan(seen, VDP_getBGAAddress(), planeWidth, planeHeight);
    mos_scan(seen, VDP_getBGBAddress(), planeWidth, planeHeight);
    seen[0] &= ~1;
    mos_n = mos_nrun = 0;
    for (u16 t = 1; t < 2048 && mos_n < MOS_CAP; t++) {
        if (!(seen[t >> 3] >> (t & 7) & 1)) continue;
        if (mos_nrun && mos_run[mos_nrun - 1][0] + mos_run[mos_nrun - 1][1] == t) mos_run[mos_nrun - 1][1]++;
        else if (mos_nrun < MOS_RUNS) { mos_run[mos_nrun][0] = t; mos_run[mos_nrun++][1] = 1; }
        else break;
        mos_n++;
    }
    u16 *d = (u16 *)MOS_ORIG;
    for (u16 r = 0; r < mos_nrun; r++) {
        SYS_disableInts();
        *(vu32 *)VDP_CTRL_PORT = VDP_READ_VRAM_ADDR((u32)mos_run[r][0] * 32);
        for (u16 i = mos_run[r][1] * 16; i; i--) *d++ = *(vu16 *)VDP_DATA_PORT;
        SYS_enableInts();
    }
    mos_t = mos_n ? 8 : 0;
}
static void menu_invalid(void)
{
    sfx_menu(SFX_ERROR);
    menu_mosaic();
}

static void mosaic_tick(void)
{
    switch (8 - mos_t--) {
    case 0: mos_pixelate(MOS_WORK, MOS_ORIG, mos_n, 2); mos_send(MOS_WORK); break;
    case 2: mos_pixelate(MOS_WORK, MOS_WORK, mos_n, 4); mos_send(MOS_WORK); break;
    case 5: mos_pixelate(MOS_WORK, MOS_ORIG, mos_n, 2); mos_send(MOS_WORK); break;
    case 7: mos_send(MOS_ORIG); break;
    }
}
static void relic_desc_update(void)
{
    if (!RELIC_DESC) return;
    u8 id = eq_listing ? (eq_n ? items[eq_list[eq_sel]] : 0xff) : eq_gear()[relic ? 4 + (cur_c.sel & 1) : cur_c.sel];
    if (id == relic_desc_id) return;
    relic_desc_id = id;
    desc_start(id != 0xff ? &item_desc[item_desc_ofs[id]] : NULL, DESC_RELIC);
}
static void menu_loop(void)
{
    bool timer_shut = FALSE;
    while (menu_state != MS_TERMINATE) {
        if (mos_t) mosaic_tick();
        else { update_ctrl(); do_state(); }
        exec_tasks();
        if (!mos_t) { relic_desc_update(); desc_tick(); }
        if (wait_counter) wait_counter--;
        dec_timers_menu_battle();
        if (!timer_shut && (field_timer[0].flags & 0x20) && !field_timer[0].n) {
            timer_shut = TRUE;
            next_state = MS_TERMINATE;
            menu_state = MS_FADE_OUT;
        }
        game_frame++;
        sfx_update();
        screen_update();
        SYS_doVBlankProcess();
    }
    mus_back();
    lst_off();
    VDP_resetSprites();
    VDP_updateSprites(1, DMA);
    VDP_setWindowOnTop(0);
    if (mx) {
        SYS_doVBlankProcess();
        VDP_setScreenWidth256();
        mx = 0;
        VDP_clearPlane(WINDOW, TRUE);
    }
}
static u8 shop_id, shop_gfx;
static u8 shop_n;
static u8 shop_qty, shop_max;
static u8 shop_have, shop_worn;
static const u8 *shop_msg;
static bool shop_buying;
static u8 shop_shown;
static u8 shop_item(void) { return shop_buying || !shop_selling ? shop_items[cur_c.y] : items[item_sel]; }
static u16 item_price(u8 id) { return item_prop[id * 30 + 28] | item_prop[id * 30 + 29] << 8; }
static u16 shop_adjust(u16 p)
{
    u8 mod = shop_prop[shop_id * 9] >> 3 & 7;
    bool female = shop_gfx == 0 || shop_gfx == 6 || shop_gfx == 8;
    if (mod == 4) mod = female ? 3 : 1;
    else if (mod == 5) mod = female ? 1 : 3;
    else if (mod == 6) mod = shop_gfx == 4 ? 3 : 0;
    return mod == 1 ? (u16)(p + (p >> 1)) : mod == 2 ? (u16)(p << 1) : mod == 3 ? p >> 1 : p;
}
static u32 shop_total(void)
{
    u16 each = shop_buying ? shop_price[cur_c.y] : item_price(items[item_sel]) >> 1;
    return mulu_hw(each, shop_qty);
}

static u8 shop_equipped(u8 id)
{
    u16 found = event_bits[0x5c] | event_bits[0x5d] << 8;
    u8 n = 0;
    for (u16 c = 0; c < NUM_CHARS; c++) {
        if (!(found >> c & 1) || chars[c].actor >= 14) continue;
        const u8 *g = &chars[c].weapon;
        for (u16 k = 0; k < 6; k++) if (g[k] == id) n++;
    }
    return n;
}
static u8 inv_qty(u8 id)
{
    for (u16 k = 0; k < 256; k++) if (!inv_empty(k) && items[k] == id) return item_qty[k];
    return 0;
}
static void shop_counts(void)
{
    u8 id = shop_item();
    shop_have = shop_buying || !shop_selling ? inv_qty(id) : item_qty[item_sel];
    shop_worn = shop_equipped(id);
}
static void draw_shop(void)
{
    static const u8 *const type_text[5] = { MT_SHOP_TYPE_1, MT_SHOP_TYPE_2, MT_SHOP_TYPE_3, MT_SHOP_TYPE_4, MT_SHOP_TYPE_5 };
    u8 t = shop_prop[shop_id * 9] & 7;
    txt_ink = INK_TEAL;
    if (t >= 1 && t <= 5) mtext(type_text[t - 1]);
    mtext(MT_SHOP_GIL_1);
    txt_ink = UI_TEXT;
    mnum(ML_BG3A, 21, 7, gil, 7, FALSE);
    if (shop_msg) mtext(shop_msg);
    if (screen == SCR_SHOP_A) { mtext_dx(MT_SHOP_OPTIONS_TEXT, -SHOP_OPT_DX); return; }
    txt_ink = INK_TEAL;
    mtext(MT_SHOP_OWNED);
    mtext(MT_SHOP_EQUIPPED);
    txt_ink = UI_TEXT;
    mnum(ML_BG3A, 27, 11, shop_have, 2, FALSE);
    mnum(ML_BG3A, 27, 15, shop_worn, 2, FALSE);
    if (screen == SCR_SHOP_B) {
        for (u16 i = 0; i < 8; i++) {
            if (shop_items[i] == 0xff) continue;
            item_line(PX(2) - SHOP_DX, layer_y(ML_BG3A, (7 + 2 * i) * 8) - BM_Y * 8, shop_items[i]);
            mnum(ML_BG3A, 15, 7 + 2 * i, shop_price[i], 5, FALSE);
        }
        return;
    }
    u8 id = shop_item();
    px_dx -= SHOP_QTY_DX;
    item_line(PX(3), layer_y(ML_BG3A, 7 * 8) - BM_Y * 8, id);
    u8 it = item_type(id);
    if (it && it != 6) {
        mnum(ML_BG3A, 16, 13, item_prop[id * 30 + 20], 3, FALSE);
        txt_ink = INK_TEAL;
        mtext(it == 1 ? MT_SHOP_POWER : MT_SHOP_DEFENSE);
        mtext(MT_SHOP_DOTS);
    }
    txt_ink = INK_TEAL;
    mtext(MT_SHOP_GIL_2);
    txt_ink = UI_TEXT;
    mnum(ML_BG3A, 17, 7, shop_qty, 2, FALSE);
    mnum(ML_BG3A, 12, 9, shop_total(), 7, FALSE);
    px_dx += SHOP_QTY_DX;
}
static void shop_say(const u8 *msg) { shop_msg = msg; render_rows_cols(1, 4, PX(11) / 8); }
static void shop_redraw_qty(void) { render_rows_cols(5, 7, (PX(16) - SHOP_QTY_DX) / 8); render_rows_cols(7, 8, (PX(12) - SHOP_QTY_DX) / 8); }
static void shop_redraw_counts(void) { render_rows_cols(8, 10, PX(27) / 8); render_rows_cols(11, 13, PX(27) / 8); }
static void shop_chars_show(bool on);
static void shop_worn_sprite(void);
static void shop_options(void)
{
    shop_chars_show(FALSE);
    shop_selling = FALSE;
    shop_msg = MT_SHOP_GREETING_MSG;
    set_screen(SCR_SHOP_A);
    cursors = CUR_POS;
    cur_tbl = MP_ShopOptionCursorPos;
    cursor_load(MC_ShopOptionCursorProp);
    cursor_update(cur_tbl);
    arrows(FALSE, FALSE);
    menu_state = MS_SHOP_OPTIONS;
}
static void shop_buy_list(void)
{
    u8 y = cur_c.y;
    shop_buying = TRUE;
    shop_msg = MT_SHOP_BUY_MSG;
    cursors = CUR_POS;
    cur_tbl = MP_ShopBuyMenuCursorPos;
    cursor_load(MC_ShopBuyMenuCursorProp);
    cur_c.rows = shop_n;
    cur_c.y = y < shop_n ? y : 0;
    cursor_update(cur_tbl);
    shop_counts();
    shop_shown = cur_c.y;
    if (screen == SCR_SHOP_B) { shop_say(MT_SHOP_BUY_MSG); menu_state = MS_SHOP_BUY_SELECT; return; }
    set_screen(SCR_SHOP_B);
    shop_chars_show(TRUE);
    menu_state = MS_SHOP_BUY_SELECT;
}
static void shop_sell_list(void)
{
    shop_chars_show(FALSE);
    shop_buying = FALSE;
    shop_selling = TRUE;
    shop_msg = MT_SHOP_SELL_MSG;
    cursors = 0;
    set_screen(SCR_SHOP_A);
    menu_state = MS_SHOP_SELL_SELECT;
}
static void shop_qty_page(const u8 *msg)
{
    shop_qty = 1;
    shop_msg = msg;
    shop_counts();
    cursors = 0;
    arrows(FALSE, FALSE);
    set_screen(SCR_SHOP_C);
    shop_worn_sprite();
    hand_px(8 - SHOP_QTY_DX, 52);
    desc_start(&item_desc[item_desc_ofs[shop_item()]], DESC_SHOP);
}
static void shop_wait(const u8 *msg, u8 state)
{
    shop_say(msg);
    wait_counter = 0x20;
    menu_state = state;
}
static bool shop_qty_move(void)
{
    s16 q = shop_qty;
    if (pad_rep & BUTTON_RIGHT) q++;
    else if (pad_rep & BUTTON_LEFT) q--;
    else if (pad_rep & BUTTON_UP) q = q + 10 > shop_max ? (shop_buying ? q : shop_max) : q + 10;
    else if (pad_rep & BUTTON_DOWN) q = q - 10 < 1 ? 1 : q - 10;
    else return FALSE;
    sfx_menu(SFX_CURSOR);
    if (q < 1 || q > shop_max) return FALSE;
    u8 was = shop_qty;
    shop_qty = q;
    if (shop_buying && shop_total() > gil) shop_qty = was;
    if (shop_qty == was) return FALSE;
    shop_redraw_qty();
    return TRUE;
}

#define SHOP_SPR (HAND4_SPR + 1)
#define SHOP_NSPR 32
#define T_SHOP_ICON (T_OBJ + SHOP_MAXC * 12)
#define HEAD_SPR SHOP_SPR
#define HEAD_N (2 * 9)
#define SELF_SPR (HEAD_SPR + HEAD_N)
#define T_SELF (T_OBJ + SHOP_MAXC * 4)
static bool heads_on, self_on;
static void esper_chain(void)
{
    u8 first = heads_on ? HEAD_SPR : self_on ? SELF_SPR : 0;
    spr_n = self_on ? SELF_SPR + 1 : heads_on ? HEAD_SPR + HEAD_N : HAND4_SPR + 1;
    VDP_setSpriteFull(HAND4_SPR, -32, -32, SPRITE_SIZE(2, 2), 0, first);
    if (!first) VDP_updateSprites(SELF_SPR + 1, DMA_QUEUE);
}
static void esper_self(bool on)
{
    if (on == self_on) return;
    self_on = on;
    if (on) {
        static const u8 pose[6] = { 0x1e, 0x28, 0x2a, 0x1f, 0x29, 0x2b };
        u8 c = slot_ch[sel_index], map[16];
        if (c == 0xff || chars[c].gfx >= NUM_SPRITE_GFX || !sprite_sheets[chars[c].gfx].ntiles) { self_on = FALSE; return; }
        u8 pal = obj_menu_look(chars[c].gfx, map);
        pose6_load(&sprite_sheets[chars[c].gfx], map, pose, T_SELF);
        VDP_setSpriteFull(SELF_SPR, 14 + 12, 0x38 + 1 + 8, SPRITE_SIZE(2, 3), TILE_ATTR_FULL(pal, 1, 0, 0, T_SELF), 0);
    }
    heads_top = 0xff;
    esper_chain();
}
static void esper_heads(bool on)
{
    if (!on) {
        if (!heads_on) return;
        heads_on = FALSE;
        esper_chain();
        return;
    }
    if (!heads_on) {
        static const u8 pose[6] = { 0x1e, 0x28, 0x1f, 0x29, 0x2a, 0x2b };
        memset(head_of, 0xff, sizeof(head_of));
        u8 n = 0;
        for (u16 c = 0; c < NUM_CHARS && n < SHOP_MAXC; c++) {
            if (chars[c].actor >= 14 || chars[c].gfx >= NUM_SPRITE_GFX || !sprite_sheets[chars[c].gfx].ntiles) continue;
            bool held = chars[c].esper != 0xff;
            for (u16 s = 0; s < 4; s++) held |= slot_ch[s] == c;
            if (!held) continue;
            u8 map[16], pal = obj_menu_look(chars[c].gfx, map);
            u32 buf[48];
            pose6_tiles(&sprite_sheets[chars[c].gfx], map, pose, buf);
            u8 ac = chars[c].actor;
            if (ac == 10 || ac == 7 || ac == 8) {
                u32 t[12];
                memcpy(t, (u8 *)buf + 16, 48); memcpy(buf, t, 48);
                memcpy(t, (u8 *)buf + 80, 48); memcpy((u8 *)buf + 64, t, 48);
            }
            memset((u8 *)buf + 32 + 16, 0, 16);
            memset((u8 *)buf + 96 + 16, 0, 16);
            VDP_loadTileData(buf, T_OBJ + n * 4, 4, CPU);
            head_of[c] = n++ | (pal == PAL3 ? 0x80 : 0);
        }
        heads_on = TRUE;
        heads_top = 0xff;
        esper_chain();
    }
    if (heads_top == mag_top) return;
    heads_top = mag_top;
    for (u16 k = 0; k < HEAD_N; k++) {
        u16 r = k >> 1, x = k & 1, spr = HEAD_SPR + k;
        u8 link = k + 1 < HEAD_N ? spr + 1 : self_on ? SELF_SPR : 0;
        u8 e = r < MAG_ROWS ? esper_list[(mag_top + r) * 2 + x] : 0xff, o = e != 0xff ? esper_owner(e) : 0xff;
        u8 h = o != 0xff ? head_of[o] : 0xff;
        if (h == 0xff) { VDP_setSpriteFull(spr, -32, -32, SPRITE_SIZE(2, 2), 0, link); continue; }
        s16 hx = MENU_WIDE ? ESP_COL_S(x) * 8 - MENU_DX * 8 : MP_GenjuCursorPos[x * 2];
        VDP_setSpriteFull(spr, hx + mx * 8 + 12 * 8 - 12, MAG_CELL0 + 12 * r - 1, SPRITE_SIZE(2, 2),
                          TILE_ATTR_FULL(h & 0x80 ? PAL3 : PAL2, 1, 0, 0, T_OBJ + (h & 0x7f) * 4), link);
    }
}
static void shop_worn_sprite(void)
{
    u8 buf[2];
    for (u16 i = 2, v = shop_worn; i--; v /= 10) buf[i] = v || i == 1 ? 0x54 + v % 10 : 0x7f;
    txt_canvas_home();
    memset(txtbuf, 0, 2 * 32);
    bool tt = txt_tiles;
    txt_tiles = FALSE;
    txt_small = TRUE;
    txt_ink = UI_TEXT;
    txt_draw(0, 0, buf, 2);
    txt_small = FALSE;
    txt_tiles = tt;
    u16 t = T_SHOP_ICON + 8;
    VDP_loadTileData((const u32 *)txtbuf, t, 2, CPU);
    VDP_setSpriteFull(1, 27 * 8, layer_y(ML_BG3A, 15 * 8), SPRITE_SIZE(2, 1), TILE_ATTR_FULL(PAL0, 1, 0, 0, t), 2);
}
static u8 shop_nr;
static u8 shop_t;
static bool shop_chars_on;
static bool can_wear(u8 c, u8 id)
{
    u16 mask = item_prop[id * 30 + 1] | item_prop[id * 30 + 2] << 8;
    return chars[c].actor < 16 && (mask >> chars[c].actor & 1);
}

static u8 equip_icon(u8 c, u8 id)
{
    if (!can_wear(c, id)) return 0;
    const u8 *g = &chars[c].weapon;
    u8 t = item_type(id), have;
    if (t == 1 || t == 3) {
        if (g[0] == id || g[1] == id) return 1;
        if (t == 1) {
            if (g[0] != 0xff && item_type(g[0]) == 1) have = g[0];
            else if (g[1] == 0xff) return 2;
            else have = item_type(g[1]) == 1 ? g[1] : g[0];
        } else have = item_type(g[1]) == 3 ? g[1] : item_type(g[0]) == 3 ? g[0] : 0xff;
    } else if (t == 4 || t == 2) {
        have = g[t == 4 ? 2 : 3];
        if (have == id) return 1;
    } else if (t == 5) return g[4] == id || g[5] == id;
    else return 0;
    if (have == 0xff) return 2;
    u8 a = item_prop[have * 30 + 20], b = item_prop[id * 30 + 20];
    return a == b ? 4 : a > b ? 3 : 2;
}
static const u8 icon_col[16] = { [0xc] = UI_SHADOW, [0xd] = UI_TEXT, [0xe] = UI_EXTRA, [0xf] = UI_GREY };
static void party_arrow_tiles(u8 *d)
{
    for (u16 y = 0; y < 8; y++)
        for (u16 x = 0; x < 16; x++) {
            u16 sy = 11 - y, t = 5 + (sy >= 8 ? 2 : 0) + x / 8;
            u8 c = icon_col[menu_shop_icons[t * 64 + (sy & 7) * 8 + (x & 7)] & 15];
            if (c == UI_EXTRA) c = UI_TEXT;
            d[(x / 8) * 32 + y * 4 + (x & 7) / 2] |= c << ((x & 1) ? 0 : 4);
        }
}
static void shop_chars_load(void)
{
    u16 found = event_bits[0x5c] | event_bits[0x5d] << 8;
    shop_nr = 0;
    for (u16 c = 0; c < NUM_CHARS && shop_nr < SHOP_MAXC; c++)
        if ((found >> c & 1) && chars[c].actor < 14 && chars[c].gfx < NUM_SPRITE_GFX && sprite_sheets[chars[c].gfx].ntiles)
            shop_roster[shop_nr++] = c;
    static const u8 pose[2][6] = { { 0x1e, 0x28, 0x2a, 0x1f, 0x29, 0x2b }, { 0x1e, 0x34, 0x36, 0x33, 0x35, 0x37 } };
    for (u16 r = 0; r < shop_nr; r++) {
        const Char *ch = &chars[shop_roster[r]];
        u8 map[16], pal = obj_menu_look(ch->gfx, map);
        const SpriteSheet *sh = &sprite_sheets[ch->gfx < NUM_SPRITE_GFX ? ch->gfx : 0];
        for (u16 a = 0; a < 2; a++) pose6_load(sh, map, pose[a], T_OBJ + r * 12 + a * 6);
        shop_roster[r] |= (pal == PAL3) << 5;
    }
    u32 buf[7 * 8];
    u8 *d = (u8 *)buf;
    memset(buf, 0, sizeof(buf));
    for (u16 t = 0; t < 5; t++)
        for (u16 y = 0; y < 8; y++)
            for (u16 x = 0; x < 8; x++) d[t * 32 + y * 4 + x / 2] |= icon_col[menu_shop_icons[t * 64 + y * 8 + x] & 15] << ((x & 1) ? 0 : 4);
    party_arrow_tiles(d + 5 * 32);
    VDP_loadTileData(buf, T_SHOP_ICON, 7, CPU);
    pal_changed();
}
static void shop_chars_show(bool on)
{
    if (on && !shop_chars_on) { shop_chars_load(); shop_t = 0; }
    shop_chars_on = on;
    spr_n = on ? SHOP_SPR + SHOP_NSPR : HAND4_SPR + 1;
    VDP_setSpriteFull(HAND4_SPR, -32, -32, SPRITE_SIZE(2, 2), 0, on ? SHOP_SPR : 0);
    if (!on) VDP_updateSprites(SHOP_SPR + SHOP_NSPR, DMA_QUEUE);
}
static void shop_chars_draw(void)
{
    static const u8 ix[7] = { 0x10, 0x30, 0x50, 0x70, 0x90, 0xb0, 0xd0 };
    u8 id = shop_items[cur_c.y];
    u16 n = SHOP_SPR, na = 0;
    for (u16 r = 0; r < SHOP_MAXC; r++, n += 2) {
        if (r >= shop_nr) {
            VDP_setSpriteFull(n, -32, -32, SPRITE_SIZE(1, 1), 0, n + 1);
            VDP_setSpriteFull(n + 1, -32, -32, SPRITE_SIZE(1, 1), 0, n + 2);
            continue;
        }
        u8 c = shop_roster[r] & 0x1f, pal = shop_roster[r] & 0x20 ? PAL3 : PAL2;
        bool jump = can_wear(c, id) && (shop_t >> 4 & 1);
        s16 x = ix[r % 7] + 8, y = r < 7 ? 0x9c : 0xb8;
        VDP_setSpriteFull(n, x, y + (jump ? 0 : 1) + 1, SPRITE_SIZE(2, 3),
                          TILE_ATTR_FULL(pal, 1, 0, 0, T_OBJ + r * 12 + (jump ? 6 : 0)), n + 1);
        u8 k = equip_icon(c, id);
        static const u8 tile[5] = { 0, 0, 2, 2, 1 };
        u16 t = T_SHOP_ICON + tile[k] + (k == 2 || k == 3 ? 2 - (shop_t >> 3) % 3 : 0);
        VDP_setSpriteFull(n + 1, k ? ix[r % 7] : -32, (r < 7 ? 0xac : 0xc8) + 1, SPRITE_SIZE(1, 1),
                          TILE_ATTR_FULL(UI_SPR, 1, k == 3, 0, t), n + 2);
        for (u16 s = 0; s < 4 && na < 4; s++)
            if (slot_ch[s] == c) {
                u16 m = SHOP_SPR + 2 * SHOP_MAXC + na++;
                VDP_setSpriteFull(m, x, y - 2 + 0x14 + 4 + 1, SPRITE_SIZE(2, 1), TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_SHOP_ICON + 5),
                                  m + 1 < SHOP_SPR + SHOP_NSPR ? m + 1 : 0);
            }
    }
    for (; na < 4; na++) {
        u16 m = SHOP_SPR + 2 * SHOP_MAXC + na;
        VDP_setSpriteFull(m, -32, -32, SPRITE_SIZE(1, 1), 0, m + 1 < SHOP_SPR + SHOP_NSPR ? m + 1 : 0);
    }
    shop_t++;
}
static bool shop_state(void)
{
    if (shop_chars_on) shop_chars_draw();
    switch (menu_state) {
    case MS_SHOP_INIT:
        for (u16 i = 0; i < 8; i++) {
            u8 id = shop_items[i] = shop_prop[shop_id * 9 + 1 + i];
            if (id != 0xff) shop_price[i] = shop_adjust(item_price(id));
        }
        shop_n = 0;
        while (shop_n < 8 && shop_items[shop_n] != 0xff) shop_n++;
        item_sel = item_top = 0;
        item_mode = IM_LIST;
        shop_options();
        next_state = MS_SHOP_OPTIONS;
        menu_state = MS_FADE_IN;
        return TRUE;
    case MS_SHOP_OPTIONS:
        if (pad_new & BUTTON_C) {
            sfx_menu(SFX_CONFIRM);
            if (cur_c.sel == 0) { cur_c.y = 0; shop_buy_list(); }
            else if (cur_c.sel == 1) shop_sell_list();
            else { cursors = 0; hand_hide(); next_state = MS_TERMINATE; menu_state = MS_FADE_OUT; }
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            cursors = 0;
            hand_hide();
            next_state = MS_TERMINATE;
            menu_state = MS_FADE_OUT;
        }
        return TRUE;
    case MS_SHOP_BUY_SELECT:
        if (cur_c.y != shop_shown) {
            u8 h = shop_have, w = shop_worn;
            shop_shown = cur_c.y;
            shop_counts();
            if (h != shop_have || w != shop_worn) shop_redraw_counts();
        }
        if (pad_new & BUTTON_B) { sfx_menu(SFX_CANCEL); shop_options(); }
        else if (pad_new & BUTTON_C) {
            u8 id = shop_items[cur_c.y];
            u8 total = shop_have + shop_worn;
            shop_max = 99 - total;
            if (!item_type(id) && shop_have) { sfx_menu(SFX_ERROR); shop_wait(MT_SHOP_ONLY_ONE_MSG, MS_SHOP_BUY_RETURN); }
            else if (gil < 0x10000 && shop_price[cur_c.y] > gil) { sfx_menu(SFX_ERROR); shop_wait(MT_SHOP_NOT_ENOUGH_GIL_MSG, MS_SHOP_BUY_RETURN); }
            else if (total >= 99) { sfx_menu(SFX_ERROR); shop_wait(MT_SHOP_TOO_MANY_MSG, MS_SHOP_BUY_RETURN); }
            else {
                sfx_menu(SFX_CONFIRM);
                shop_buying = TRUE;
                shop_qty_page(MT_SHOP_BUY_QTY_MSG);
                menu_state = MS_SHOP_BUY_QTY;
            }
        }
        return TRUE;
    case MS_SHOP_BUY_QTY:
        if (shop_qty_move()) return TRUE;
        if (pad_new & BUTTON_B) { sfx_menu(SFX_CANCEL); desc_t = NULL; shop_buy_list(); }
        else if (pad_new & BUTTON_C) {
            sound_sfx(0xbf);
            u8 id = shop_items[cur_c.y];
            u16 k = 0;
            while (k < 256 && (inv_empty(k) || items[k] != id)) k++;
            if (k == 256) { k = 0; while (k < 256 && !inv_empty(k)) k++; }
            if (k < 256) {
                if (inv_empty(k)) { items[k] = id; item_qty[k] = 0; }
                item_qty[k] += shop_qty;
            }
            gil -= shop_total();
            shop_wait(MT_SHOP_BYE_MSG, MS_SHOP_BUY_RETURN);
            render_rows_cols(5, 7, PX(21) / 8);
        }
        return TRUE;
    case MS_SHOP_BUY_RETURN:
        if (!wait_counter) { desc_t = NULL; shop_buy_list(); }
        return TRUE;
    case MS_SHOP_SELL_SELECT:
        item_list_move();
        if (pad_new & BUTTON_B) { sfx_menu(SFX_CANCEL); shop_options(); return TRUE; }
        if (pad_new & BUTTON_C) {
            if (inv_empty(item_sel)) menu_invalid();
            else {
                sfx_menu(SFX_CONFIRM);
                shop_buying = FALSE;
                shop_qty_page(MT_SHOP_SELL_QTY_MSG);
                shop_max = shop_have;
                menu_state = MS_SHOP_SELL_QTY;
                return TRUE;
            }
        }
        item_hand();
        return TRUE;
    case MS_SHOP_SELL_QTY:
        if (shop_qty_move()) return TRUE;
        if (pad_new & BUTTON_B) { sfx_menu(SFX_CANCEL); desc_t = NULL; shop_sell_list(); }
        else if (pad_new & BUTTON_C) {
            sound_sfx(0xbf);
            gil = min(gil + shop_total(), 9999999);
            if (shop_qty == shop_max) { items[item_sel] = 0xff; item_qty[item_sel] = 0; }
            else item_qty[item_sel] -= shop_qty;
            shop_wait(MT_SHOP_BYE_MSG, MS_SHOP_SELL_RETURN);
            render_rows_cols(5, 7, PX(21) / 8);
        }
        return TRUE;
    case MS_SHOP_SELL_RETURN:
        if (!wait_counter) { desc_t = NULL; shop_sell_list(); }
        return TRUE;
    }
    return FALSE;
}
static u8 name_ch;
static u8 name_sel;
volatile u8 naming_open __attribute__((used));

static const char name_keys_lo[NAME_ROWS][12] = { "1234567890-", "QWERTYUIOP", "ASDFGHJKL'", "^ZXCVBNM,." },
                  name_keys_hi[NAME_ROWS][12] = { "!?#~%/+@()=", "QWERTYUIOP", "ASDFGHJKL\"", "^ZXCVBNM;:" };
#define name_keys (name_shift ? name_keys_hi : name_keys_lo)
static const u8 name_col0[NAME_ROWS] = { 7, 9, 10, 11 };
#define NAME_SHIFT_COL 4
static bool name_shift;
static u8 name_r, name_k;
static u8 name_n(u16 r) { u8 n = 0; while (n < 11 && name_keys[r][n]) n++; return n; }
static u16 name_col(u16 r, u16 k)
{
    if (name_keys[r][0] == '^') return k ? name_col0[r] + 3 * (k - 1) : NAME_SHIFT_COL;
    return name_col0[r] + 3 * k;
}
static u8 name_code(char k)
{
    static const char sym[] = "!?/:\"'-.,@;#+()%~=";
    static const u8 sym_code[] = { 0x5e, 0x5f, 0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b,
                                   0x6c, 0x6d, 0x6e, 0x72 };
    if (k >= '0' && k <= '9') return 0x54 + k - '0';
    if (k >= 'A' && k <= 'Z') return (name_shift ? 0x20 : 0x3a) + k - 'A';
    for (u16 i = 0; sym[i]; i++) if (sym[i] == k) return sym_code[i];
    return 0;
}
static void name_hand(void)
{
    hand_px(name_col(name_r, name_k) * 8 - 16 - mx * 8, 0x58 + 0x10 * name_r);
}
static void draw_name(void)
{
    mtext(MT_NAME_CHANGE_MSG);
    for (u16 i = 0; i < NAME_ROWS; i++)
        for (u16 j = 0; j < name_n(i); j++) {
            s16 y = (5 + i * 2) * 8 + 48 - BM_Y * 8, x = (name_col(i, j) - BM_X) * 8;
            if (name_keys[i][j] == '^') {
                static const u8 shift[5] = { 0x32, 0x41, 0x42, 0x3f, 0x4d };
                txt_ink = name_shift ? INK_TEAL : UI_TEXT;
                put_codes(x, y, shift, 5);
                txt_ink = UI_TEXT;
                continue;
            }
            u8 c = name_code(name_keys[i][j]);
            if (c) put_codes(x, y, &c, 1);
        }
    put_hint(8, 22 * 8 - BM_Y * 8, "\xf2" "Letter  " "\xf1" "Erase  " "\xf0" "Shift  Start:Done");
    const u8 *n = chars[name_ch].name;
    for (u16 k = 0; k < 6 && n[k]; k++) put_codes(PX(16) - NAME_DX + k * 8, 7 * 8 - BM_Y * 8, &n[k], 1);
}
static void name_portrait(void)
{
    static const u8 own[PORTRAIT_OWN] = PORTRAIT_SLOTS;
    const Char *ch = &chars[name_ch];
    u8 p = ch->actor == 1 ? 1 : ch->gfx;
    p = portrait_no(p);
    u16 t = T_OBJ;
    load_portrait(p, t);
    for (u16 k = 0; k < PORTRAIT_OWN; k++) pal_cur[own[k]] = portrait_cols[p][k];
    pal_changed();
    s16 x = 0x10, y = 0x10 + 1;
    u16 a = TILE_ATTR_FULL(PAL0, 1, 0, 0, t), n = POR_SPR;
    spr_full(n, x, y, SPRITE_SIZE(4, 4), a, n + 1);
    spr_full(n + 1, x + 32, y, SPRITE_SIZE(1, 4), a + 16, n + 2);
    spr_full(n + 2, x, y + 32, SPRITE_SIZE(4, 1), a + 20, n + 3);
    spr_full(n + 3, x + 32, y + 32, SPRITE_SIZE(1, 1), a + 24, HAND4_SPR);
}
static void name_arrow(void)
{
    u16 t = (game_frame >> 1) & 1 ? T_HAND + 4 : T_ARROW;
    VDP_setSpriteFull(1, 0x78 + name_sel * 8 + 9 - NAME_DX, 0x40 + 1, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(UI_SPR, 1, 0, 0, t), 2);
}
static void name_letter(u8 op)
{
    u8 *n = chars[name_ch].name;
    if (op == 0) n[name_sel] = name_code(name_keys[name_r][name_k]);
    else {
        n[name_sel] = 0;
        if (op == 1 && name_sel) n[name_sel - 1] = 0;
    }
}
static bool name_state(void)
{
    switch (menu_state) {
    case MS_NAME_CHANGE_INIT:
        name_r = name_k = 0;
        cursors = 0;
        name_shift = !chars[name_ch].name[0];
        set_screen(SCR_NAME);
        name_portrait();
        name_sel = 0;
        while (name_sel < 6 && chars[name_ch].name[name_sel]) name_sel++;
        if (name_sel == 6) name_sel = 5;
        next_state = MS_NAME_CHANGE_SELECT;
        menu_state = MS_FADE_IN;
        return TRUE;
    case MS_NAME_CHANGE_SELECT:
        name_arrow();
        if (pad_rep & (BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT)) {
            if (pad_rep & (BUTTON_LEFT | BUTTON_RIGHT)) {
                u8 n = name_n(name_r);
                name_k = pad_rep & BUTTON_LEFT ? (name_k ? name_k - 1 : n - 1) : (name_k + 1 < n ? name_k + 1 : 0);
            } else {
                u16 c = name_col(name_r, name_k);
                name_r = pad_rep & BUTTON_UP ? (name_r ? name_r - 1 : NAME_ROWS - 1) : (name_r + 1 < NAME_ROWS ? name_r + 1 : 0);
                u8 best = 0;
                for (u16 k = 1; k < name_n(name_r); k++)
                    if (abs((s16)name_col(name_r, k) - (s16)c) < abs((s16)name_col(name_r, best) - (s16)c)) best = k;
                name_k = best;
            }
            sfx_menu(SFX_CURSOR);
        }
        name_hand();
        if (pad_new & BUTTON_START) {
            if (!chars[name_ch].name[0]) { sfx_menu(SFX_ERROR); return TRUE; }
            sfx_menu(SFX_CONFIRM);
            cursors = 0;
            hand_hide();
            VDP_setSpriteFull(1, -16, -16, SPRITE_SIZE(1, 1), 0, 2);
            next_state = MS_TERMINATE;
            menu_state = MS_FADE_OUT;
        } else if ((pad_new & BUTTON_A) ||
                   ((pad_new & BUTTON_C) && name_keys[name_r][name_k] == '^')) {
            sfx_menu(SFX_CURSOR);
            name_shift = !name_shift;
            render_rows_cols(10, 22, 0);
        } else if (pad_new & BUTTON_C) {
            sfx_menu(SFX_CONFIRM);
            bool first = !name_sel;
            name_letter(0);
            if (name_sel != 5) name_sel++;
            render_rows_cols(5, 7, 0);
            if (first && name_shift && name_keys[name_r][name_k] >= 'A' && name_keys[name_r][name_k] <= 'Z') {
                name_shift = FALSE;
                render_rows_cols(10, 22, 0);
            }
        } else if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            if (!name_sel) return TRUE;
            if (name_sel == 5 && chars[name_ch].name[5]) name_letter(0xff);
            else { name_letter(1); name_sel--; }
            render_rows_cols(5, 7, 0);
        }
        return TRUE;
    }
    return FALSE;
}
void name_run(u8 c)
{
    if (c >= NUM_CHARS) return;
    name_ch = c;
    if (brightness) {

        fade_out(0x10);
        while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
    }
    dlg_close();
    VDP_resetSprites();
    menu_screen();
    find_party();
    menu_state = MS_NAME_CHANGE_INIT;
    naming_open = 1 + c;
    menu_loop();
    naming_open = FALSE;
    next_z = field_party_z();
    reload_same_map = TRUE;
    map_flags = 0xe0;
    map_load_pending = TRUE;
}
#define CUR_PTY 0x20
#define PTY_SPR (STI_SPR + 8)
#define T_PTY (T_STI + 7 * 4)
#define T_PTY_ARROW (T_SOLID + 1)
_Static_assert(PTY_SPR + 32 <= 64 && T_PTY + 16 * 6 <= T_WIN_ALT && T_PTY_ARROW + 2 <= T_BM + TXT_W, "the party select's sprites");
static u8 pty_np(void) { return PTY.n & 0x7f; }
static u8 pty_index(void) { return PTY.area ? 16 + cur_c.x * 2 + cur_c.y : cur_c.y * 8 + cur_c.x; }
static const u8 *pty_cur_pos(void)
{
    u8 n = pty_np();
    return !PTY.area ? MP_PartyCharCursorPos : n == 1 ? MP_OnePartyCursorPos : n == 2 ? MP_TwoPartyCursorPos : MP_ThreePartyCursorPos;
}
static bool pty_forced(u8 i) { u8 c = PTY.list[i]; return c < 16 && (PTY.forced >> c & 1); }
static void pty_parties(void)
{
    memset(PTY.list + 16, 0xff, 12);
    for (u16 c = 0; c < 16; c++) {
        u8 f = char_flags[c], p = f & 7;
        if ((f & 0x40) && p && p <= pty_np()) PTY.list[16 + (p - 1) * 4 + (f >> 3 & 3)] = c;
    }
}
static u8 pty_props(u8 i) { return i < 16 ? 0x40 : 0x40 | (((i - 16) >> 2) + 1) | ((i - 16) & 3) << 3; }
static void pty_swap(u8 s, u8 d)
{
    u8 cs = PTY.list[s], cd = PTY.list[d];
    u8 fs = cs < 16 ? char_flags[cs] & 0xdf : pty_props(s), rs = cs < 16 ? char_flags[cs] & 0x20 : 0;
    u8 fd = cd < 16 ? char_flags[cd] & 0xdf : pty_props(d), rd = cd < 16 ? char_flags[cd] & 0x20 : 0;
    if ((fs & 0x40) && cs < 16) char_flags[cs] = fd | rs;
    if ((fd & 0x40) && cd < 16) char_flags[cd] = fs | rd;
    PTY.list[d] = cs;
    PTY.list[s] = cd;
}
static void pty_area_cursor(u8 area, u8 x, u8 y)
{
    u8 n = pty_np();
    PTY.area = area;
    cursor_load(!area ? MC_PartyCharCursorProp : n == 1 ? MC_OnePartyCursorProp : n == 2 ? MC_TwoPartyCursorProp : MC_ThreePartyCursorProp);
    cur_c.x = x;
    cur_c.y = y;
    cursor_update(pty_cur_pos());
}
static bool pty_move(void)
{
    if ((pad_rep & BUTTON_DOWN) && cur_c.y == 1 && !PTY.area) {
        static const u8 to_party[8] = { 0, 1, 1, 2, 3, 4, 4, 5 };
        u8 n = pty_np(), x = cur_c.x;
        pty_area_cursor(0x10, n == 1 ? min(x, 1) : n == 2 ? min(x, 3) : to_party[x], 0);
        sfx_menu(SFX_CURSOR);
        return FALSE;
    }
    if ((pad_rep & BUTTON_UP) && !cur_c.y && PTY.area) {
        static const u8 to_chars[6] = { 0, 1, 3, 4, 6, 7 };
        pty_area_cursor(0, to_chars[cur_c.x], 1);
        sfx_menu(SFX_CURSOR);
        return FALSE;
    }
    cursor_move();
    cursor_update(pty_cur_pos());
    return TRUE;
}
static void draw_party(void)
{
    u8 n = pty_np();
    txt_ink = INK_TEAL;
    mtext(MT_PARTY_TITLE);
    txt_ink = UI_TEXT;
    if (!PTY.err) { mtext(MT_PARTY_MSG); mnum(ML_BG1A, 15, 3, n, 1, FALSE); }
    else if (n != 1) { mtext(MT_PARTY_ERROR_MSG1); mnum(ML_BG1A, 19, 3, n, 1, FALSE); }
    else mtext(MT_PARTY_ERROR_MSG2);
    u8 c = PTY.shown < sizeof(PTY.list) ? PTY.list[PTY.shown] : 0xff;
    const Char *ch = c < 16 ? &chars[c] : NULL;
    sti_set(0, 72, 48, ch);
    if (!ch) return;
    bool mp = mp_visible(c, ch);
    txt_ink = INK_TEAL;
    mtext(MT_PARTY_LEVEL);
    mtext(MT_PARTY_HP);
    if (mp) mtext(MT_PARTY_MP);
    txt_ink = ch->status1 & 0x80 ? INK_GRAY : UI_TEXT;
    if (ch->status1 & 0x80) put_packed(PX(9), layer_y(ML_BG1A, 8 * 8) - BM_Y * 8, MS_MAIN_MENU_WOUNDED, 8);
    put_codes(PX(9), layer_y(ML_BG1A, 10 * 8) - BM_Y * 8, ch->name, 6);
    if (ch->esper < GENJU_NAME_COUNT)
        put_packed(PX(9), layer_y(ML_BG1A, 12 * 8) - BM_Y * 8, &genju_name[genju_name_ofs[ch->esper]], GENJU_NAME_SIZE);
    mtext(MT_PARTY_HP_SLASH);
    if (mp) mtext(MT_PARTY_MP_SLASH);
    mnum(ML_BG1A, 23, 8, ch->level, 2, FALSE);
    mnum(ML_BG1A, 21, 10, ch->hp, 4, FALSE);
    mnum(ML_BG1A, 26, 10, char_max(ch, FALSE), 4, FALSE);
    if (mp) {
        mnum(ML_BG1A, 21, 12, ch->mp, 4, FALSE);
        mnum(ML_BG1A, 26, 12, char_max(ch, TRUE), 4, FALSE);
    }
    txt_ink = UI_TEXT;
}
static void pty_pose(u8 c)
{
    static const u8 pose[6] = { 0x1e, 0x28, 0x2a, 0x1f, 0x29, 0x2b };
    const Char *ch = &chars[c];
    u8 map[16];
    if (obj_menu_look(ch->gfx, map) == PAL3) PTY.p3[c >> 3] |= 1 << (c & 7);
    else PTY.p3[c >> 3] &= ~(1 << (c & 7));
    pose6_load(&sprite_sheets[ch->gfx < NUM_SPRITE_GFX ? ch->gfx : 0], map, pose, T_PTY + c * 6);
}
static void pty_portrait(void)
{
    static const u8 own[PORTRAIT_OWN] = PORTRAIT_SLOTS;
    u8 c = PTY.list[PTY.shown];
    u16 a = TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_OBJ), n = POR_SPR;
    s16 x = -64, y = -64;
    if (c < 16) {
        const Char *ch = &chars[c];
        u8 p = (ch->status1 & 0x20) ? 15 : ch->actor == 1 ? 1 : ch->gfx;
        p = portrait_no(p);
        load_portrait(p, T_OBJ);
        for (u16 k = 0; k < PORTRAIT_OWN; k++) pal_cur[UI_SPR * 16 + own[k]] = portrait_cols[p][k];
        pal_changed();
        x = 0x1a;
        y = 0x2f + 1;
    }
    VDP_setSpriteFull(n, x, y, SPRITE_SIZE(4, 4), a, n + 1);
    VDP_setSpriteFull(n + 1, x + 32, y, SPRITE_SIZE(1, 4), a + 16, n + 2);
    VDP_setSpriteFull(n + 2, x, y + 32, SPRITE_SIZE(4, 1), a + 20, n + 3);
    VDP_setSpriteFull(n + 3, x + 32, y + 32, SPRITE_SIZE(1, 1), a + 24, PTY_SPR);
}
static void pty_sprites(void)
{
    u16 prev = POR_SPR + 3;
    for (u16 pass = 0; pass < 2; pass++)
        for (u16 i = 0; i < 16 + 4 * pty_np(); i++) {
            u8 c = PTY.list[i];
            if (c >= 16 || (!pass && !(PTY.forced >> c & 1))) continue;
            s16 x, y;
            if (i < 16) { x = 0x18 + 0x1c * (i & 7); y = i < 8 ? 0x5c : 0x78; }
            else {
                u8 k = i - 16;
                x = 0x18 + (k & 2 ? 0x20 : 0) + 0x50 * (k >> 2) + (k >> 2 == 0 ? -PTY_DX : k >> 2 == 2 ? PTY_DX : 0);
                y = k & 1 ? 0xb8 : 0x9c;
            }
            u16 n = PTY_SPR + c + (pass ? 0 : 16);
            if (pass) VDP_setSpriteFull(n, x, y + 2, SPRITE_SIZE(2, 3),
                                        TILE_ATTR_FULL(PTY.p3[c >> 3] >> (c & 7) & 1 ? PAL3 : PAL2, 1, 0, 0, T_PTY + c * 6), 0);
            else VDP_setSpriteFull(n, x, y + 0x14 + 4 + 1, SPRITE_SIZE(2, 1), TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_PTY_ARROW), 0);
            VDP_setSpriteLink(prev, n);
            prev = n;
        }
    VDP_setSpriteLink(prev, HAND4_SPR);
    bool on = PTY.held != 0xff && !((game_frame >> 1) & 1);
    VDP_setSpriteFull(1, on ? PTY.hx : -16, on ? PTY.hy + 1 - 2 : -16, on ? SPRITE_SIZE(2, 2) : SPRITE_SIZE(1, 1),
                      TILE_ATTR_FULL(UI_SPR, 1, 0, 0, T_HAND), 2);
}
static void pty_frame(void)
{
    u8 i = pty_index();
    if (i != PTY.shown) {
        PTY.shown = i;
        render_rows_cols(5, 10, 0);
        pty_portrait();
    }
    spr_n = PTY_SPR + 32;
    pty_sprites();
}
static void pty_screen(void)
{
    PTY.shown = pty_index();
    PTY.err = 0;
    set_screen(SCR_PARTY);
    u32 buf[16];
    memset(buf, 0, sizeof(buf));
    party_arrow_tiles((u8 *)buf);
    VDP_loadTileData(buf, T_PTY_ARROW, 2, CPU);
    for (u16 i = 0; i < 16 + 4 * pty_np(); i++) if (PTY.list[i] < 16) pty_pose(PTY.list[i]);
    pal_changed();
    pty_portrait();
    cursors = CUR_PTY;
    PTY.shown = pty_index();
    pty_frame();
    next_state = MS_PARTY_SELECT_1;
    menu_state = MS_FADE_IN;
}
static void pty_exit(void)
{
    for (u16 p = 0; p < pty_np(); p++) {
        u8 k = 0;
        for (u16 s = 0; s < 4; s++) if (PTY.list[16 + p * 4 + s] < 16) k++;
        if (k) continue;
        sfx_menu(SFX_ERROR);
        PTY.err = 1;
        render_rows_cols(1, 3, 0);
        wait_counter = 0x20;
        menu_state = MS_PARTY_ERROR;
        return;
    }
    sfx_menu(SFX_CANCEL);
    next_state = MS_TERMINATE;
    menu_state = MS_FADE_OUT;
}
static bool party_state(void)
{
    switch (menu_state) {
    case MS_PARTY_INIT:
        memset(PTY.list, 0xff, sizeof(PTY.list));
        if (PTY.n & 0x80) for (u16 c = 0; c < 16; c++) char_flags[c] &= 0xf8;
        for (u16 c = 0, k = 0; c < 16; c++)
            if ((char_flags[c] & 0x40) && !(char_flags[c] & 7)) PTY.list[k++] = c;
        pty_parties();
        PTY.held = 0xff;
        pty_area_cursor(0, 0, 0);
        pty_screen();
        return TRUE;
    case MS_PARTY_STATUS_RETURN:
        pty_parties();
        PTY.held = 0xff;
        pty_area_cursor(PTY.sarea, PTY.sx, PTY.sy);
        pty_screen();
        return TRUE;
    case MS_PARTY_SELECT_1:
        if (pty_move()) {
            if (pad_new & BUTTON_C) {
                u8 i = pty_index();
                if (pty_forced(i)) menu_invalid();
                else {
                    sfx_menu(SFX_CONFIRM);
                    PTY.held = i;
                    PTY.hx = cur_c.px + 4;
                    PTY.hy = cur_c.py - 4;
                    menu_state = MS_PARTY_SELECT_2;
                }
            } else if (pad_new & (BUTTON_B | BUTTON_START)) pty_exit();
        }
        pty_frame();
        return TRUE;
    case MS_PARTY_SELECT_2: {
        if (pty_move()) {
            u8 i = pty_index();
            bool a = pad_new & BUTTON_C;
            if (a && pty_forced(i)) menu_invalid();
            else if (a && i != PTY.held) {
                sfx_menu(SFX_CONFIRM);
                pty_swap(PTY.held, i);
                pty_parties();
                PTY.held = PTY.shown = 0xff;
                menu_state = MS_PARTY_SELECT_1;
            } else if (a && PTY.list[i] < 16) {
                sfx_menu(SFX_CONFIRM);
                PTY.sx = cur_c.x;
                PTY.sy = cur_c.y;
                PTY.sarea = PTY.area;
                next_state = MS_PARTY_STATUS_INIT;
                menu_state = MS_FADE_OUT;
            } else {
                if (a) menu_invalid();
                if (pad_new & BUTTON_B) {
                    sfx_menu(SFX_CANCEL);
                    PTY.held = 0xff;
                    menu_state = MS_PARTY_SELECT_1;
                }
            }
        }
        pty_frame();
        return TRUE;
    }
    case MS_PARTY_ERROR:
        if (!wait_counter) {
            PTY.err = 0;
            render_rows_cols(1, 3, 0);
            menu_state = MS_PARTY_SELECT_1;
        }
        pty_frame();
        return TRUE;
    case MS_PARTY_STATUS_INIT:
        slot_ch[0] = PTY.list[PTY.shown];
        slot_ch[1] = slot_ch[2] = slot_ch[3] = 0xff;
        sel_index = 0;
        sub = SUB_NONE;
        cursors = 0;
        hand_hide();
        set_screen(SCR_STATUS);
        next_state = MS_PARTY_STATUS_WAIT;
        menu_state = MS_FADE_IN;
        return TRUE;
    case MS_PARTY_STATUS_WAIT:
        if (pad_new & BUTTON_B) {
            sfx_menu(SFX_CANCEL);
            next_state = MS_PARTY_STATUS_RETURN;
            menu_state = MS_FADE_OUT;
        }
        return TRUE;
    }
    return FALSE;
}
void party_run(u8 n, u16 forced)
{
    extern void push_char_flags(void);
    extern void get_top_char(void);
    party_slot[0] = PLAYER_OBJ < 16 ? PLAYER_OBJ : OBJ_NONE;
    party_slot[1] = party_slot[2] = party_slot[3] = OBJ_NONE;
    push_char_flags();
    if (brightness) {
        fade_out(0x10);
        while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
    }
    dlg_close();
    VDP_resetSprites();
    menu_screen();
    PTY.n = (n & 0x80) | (u8)max(1, min(n & 0x7f, 3));
    PTY.forced = forced;
    menu_state = MS_PARTY_INIT;
    menu_loop();
    for (u16 i = 0; i < 16; i++) obj[i].flags = char_flags[i];
    obj_sort();
    get_top_char();
    next_z = field_party_z();
    reload_same_map = TRUE;
    map_flags = 0xc0;
    map_load_pending = TRUE;
}
void menu_open_main(void)
{
    sfx_menu(SFX_CONFIRM);
    fade_out(0x10);
    while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
    menu_open_black();
}
void menu_open_black(void)
{
    menu_tent = FALSE;
    menu_screen();
    find_party();
    menu_state = MS_FIELD_MENU_INIT;
    menu_loop();
    sound_duck(FALSE);
}
void menu_run(void)
{
    extern void push_char_flags(void);
    push_char_flags();
    arr_next = 0;
    menu_open_main();

    for (u16 i = 0; i < 16; i++) obj[i].flags = char_flags[i];
    next_z = field_party_z();
    reload_same_map = TRUE;
    map_flags = 0x80;
    if (menu_tent) { field_menu_event = 0x00ea; map_flags |= 0x40; }
    map_load_pending = TRUE;
}
void shop_run(u8 k)
{
    shop_id = k < 128 ? k : 0;
    shop_gfx = player()->gfx;
    fade_out(0x10);
    while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
    menu_screen();
    find_party();
    menu_state = MS_SHOP_INIT;
    menu_loop();
    shop_chars_show(FALSE);
    shop_selling = FALSE;
    next_z = field_party_z();
    reload_same_map = TRUE;
    map_flags = 0x80;
    map_load_pending = TRUE;
}
s8 menu_load(void)
{
    dlg_init();
    menu_screen();
    load_result = -1;
    menu_state = MS_LOAD_INIT;
    menu_loop();
    return load_result;
}
