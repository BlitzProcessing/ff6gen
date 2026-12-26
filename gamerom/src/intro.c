#include "game.h"
#include "title_flight.h"
#include "title_gfx.h"
#include "mdplus.h"

#define T_BANK   TILE_USER_INDEX
#define T_CLOUD  (T_BANK + BANK_NTILES)
#define T_LIT    (T_CLOUD + CLOUD_NTILES)
#define T_FIRE   (T_LIT + LIT_NTILES)
const u16 t_fire = T_FIRE;
#define F_SPLASH 160
#define F_SPLASH_OUT 455
#define F_FLIGHT 470
#define F_LIGHT  576
#define F_SONG   520
#define F_LOGO   (F_FLIGHT + LOGO_FRAME0)
#define F_WAVE   1655
#define T_TITLE  TILE_USER_INDEX
#define BLANK_LINE 240
#define T_SOLID  (T_TITLE + TITLE_NTILES)
#define LOGO_TOP (LOGO_BOTTOM - LOGO_H)
_Static_assert(TITLE_NTILES + 1 <= BANK_NTILES, "the title's frame over the bank's tiles, under the bolts'");
_Static_assert(LOGO_TOP == 63, "hints.s logo_hint");
extern void title_layout(void), pal_fade(u16 *dst, const u16 *to, u16 n, u8 speed), pal_fades(void), pal_fades_clear(void);
#define F_END    1800
static u16 rows_written;
static u8 lit;
static bool lit_off;
static u8 light_next;
static const u16 *bolt_cur, *bolt_next;
static void bolts_reset(void) { bolt_cur = NULL; bolt_next = cloud_events; }
static u16 bolts_put(u16 f, u16 i0, u16 pal)
{
    while (bolt_next[0] != 0xffff && bolt_next[0] <= f) { bolt_cur = bolt_next; bolt_next += bolt_next[1] * 4 + 2; }
    if (!bolt_cur) return 0;
    u16 n = min(bolt_cur[1], 16);
    const u16 *e = bolt_cur + 2;
    for (u16 i = 0; i < n; i++, e += 4) {
        u16 size = e[3] & 7, flips = e[3] >> 8;
        VDP_setSpriteFull(i0 + i, (s16)e[0], (s16)e[1], SPRITE_SIZE(size, size),
                          TILE_ATTR_FULL(pal, 1, (flips >> 1) & 1, flips & 1, T_CLOUD + e[2]), i + 1 < n ? i0 + i + 1 : 0);
    }
    return n;
}
static u16 lit_cell(u16 r, u16 x)
{
    u16 l = lit_map[r * 32 + x];
    if (!l || lit_off || !(lit >> (l >> 13) & 1)) return 0;
    return TILE_ATTR_FULL(l >> 13, 0, (l >> 12) & 1, (l >> 11) & 1, T_LIT + (l & 0x7ff));
}
static void lit_row(u16 r)
{
    static u16 buf[32];
    for (u16 x = 0; x < 32; x++) buf[x] = lit_cell(r, x);
    VDP_setTileMapDataRow(BG_A, buf, r & 31, 0, 32, CPU);
}
static void rows_to(u16 n)
{
    for (; rows_written < n && rows_written < BANK_ROWS; rows_written++) {
        u16 r = rows_written;
        VDP_setTileMapDataRowEx(BG_B, &bank_map[r * 32], TILE_ATTR_FULL(PAL0, 0, 0, 0, T_BANK), r & 31, 0, 32, CPU);
        lit_row(r);
    }
}
static void relight(u16 pal, u16 top)
{
    for (u16 r = top; r < rows_written; r++)
        if (lit_rows[r] >> pal & 1) lit_row(r);
}

volatile u16 h_top, h_bot, h_step;
static volatile u16 logo_h_next;
void logo_hint(void);
static void logo_vint(void)
{
    u16 h = logo_h_next;
    h_top = LOGO_BOTTOM - h;
    h_bot = h ? LOGO_BOTTOM : 0;
    h_step = h ? divu(LOGO_H << 8, h) : 0;
    *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VSRAM_ADDR(0);
    *(vu16 *)VDP_DATA_PORT = BLANK_LINE;
}

void fire_wave_at(u16 f)
{
    static s16 l[48];
    u8 ph = f - F_WAVE;
    for (u16 k = 0; k < 48; k++) l[k] = -((8 * title_wave[(u8)(ph + 4 * k)]) >> 8);
    VDP_setHorizontalScrollLine(BG_B, 64, l, 48, DMA_QUEUE);
}
static void logo_start(void)
{
    static const u32 solid[8] = { 0x11111111, 0x11111111, 0x11111111, 0x11111111, 0x11111111, 0x11111111, 0x11111111, 0x11111111 };
    VDP_setEnable(FALSE);
    SYS_disableInts();
    VDP_setVerticalScroll(BG_A, BLANK_LINE);
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    VDP_setVerticalScroll(BG_B, 0);
    SYS_enableInts();
    VDP_loadTileData(solid, T_SOLID, 1, CPU);
    VDP_fillTileMapRect(BG_A, TILE_ATTR_FULL(PAL0, 0, 0, 0, T_SOLID), 0, BLANK_LINE / 8, 64, 1);
    load_tiles_lz(title_tiles, T_TITLE);
    load_tiles_lz(fire_tiles, T_FIRE);
    SYS_disableInts();
    title_layout();
    SYS_enableInts();
    memcpy(pal_cur, title_pal, 32);
    pal_cur[2] = title_pal[0];
    for (u16 i = 0; i < TITLE_COPYN; i++) pal_cur[TITLE_COPY0 + i] = title_pal[0];
    for (u16 i = 0; i < 16; i++) pal_cur[16 + i] = pal_cur[48 + i] = title_pal[0];
    for (u16 i = 1; i < 12; i++) pal_cur[16 + i] = bank_pal[i];
    memcpy(pal_cur + 33, fire_fade[0] + 1, 30);
    pal_fades_clear();
    logo_h_next = 0;
    SYS_disableInts();
    SYS_setVIntCallback(logo_vint);
    SYS_setHIntCallback(logo_hint);
    VDP_setHIntCounter(0);
    VDP_setHInterrupt(TRUE);
    SYS_enableInts();
    SYS_doVBlankProcess();
    VDP_setEnable(TRUE);
}
static void logo_stop(void)
{
    SYS_disableInts();
    VDP_setHInterrupt(FALSE);
    SYS_setHIntCallback(NULL);
    SYS_setVIntCallback(game_time_vint);
    SYS_enableInts();
}
static bool intro_frame(void)
{
    static u16 prev;
    u16 p = JOY_readJoypad(JOY_1), pr = p & ~prev;
    prev = p;
    game_frame++;
    sfx_update();
    screen_update();
    SYS_doVBlankProcess();
    return (pr & (BUTTON_C | BUTTON_START)) != 0;
}
bool title_intro(void)
{
    _Static_assert(INTRO_RAM_SIZE <= sizeof(ModeRAM), "intro maps in mode_ram");
    aplib_fast(intro_lz, (u8 *)&mode_ram);
    {
        u16 *k = (u16 *)pal_keys, f = 0;
        for (; *k != 0xffff; k += 2) *k = f += *k;
    }
    SYS_disableInts();
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    VDP_setHorizontalScroll(BG_A, 0); VDP_setVerticalScroll(BG_A, 0);
    VDP_setHorizontalScroll(BG_B, 0); VDP_setVerticalScroll(BG_B, 0);
    VDP_resetSprites();
    VDP_updateSprites(1, DMA);
    load_tiles_lz(splash_tiles, TILE_USER_INDEX);
    VDP_setTileMapDataRectEx(BG_B, splash_map, TILE_ATTR_FULL(PAL0, 0, 0, 0, TILE_USER_INDEX), 0, 0, 32, 28, 32, CPU);
    VDP_loadFont(&font_default, DMA);
    VDP_setTextPlane(BG_A);
    VDP_setTextPalette(PAL1);
    VDP_drawText(!mdplus_sd ? "MD+ music: not detected" : !mdplus_on ? "MD+ music: no tracks found" : mdplus_enabled ? "MD+ music: on" :
                 "MD+ music: off", 2, 25);
    VDP_drawText("Unofficial Genesis port demo", 2, 26);
    {
        const char *v = version_text();
        VDP_drawText(v, 31 - strlen(v), 27);
    }
    SYS_enableInts();
    memset(pal_cur, 0, sizeof(pal_cur));
    memcpy(pal_cur, splash_pal, 32);
    pal_cur[16 + 15] = 0xccc;
    brightness = 0;
    pal_changed();
    const u16 *pk = pal_keys;
    bolts_reset();
    bool sprites_on = FALSE, skipped = FALSE;
    lit = light_next = 0;
    lit_off = FALSE;
    u32 t0 = vtimer;
    u16 f0 = 0;
    #define AT(x) (f0 <= (x) && (x) <= f)
    for (u16 f = 0; f < F_END; f0 = f + 1, f = vtimer - t0) {
        if (f < f0) f = f0;
        if (AT(F_SPLASH)) fade_in(0x10);
        if (AT(F_SPLASH_OUT)) fade_out(0x10);
        if (AT(F_FLIGHT)) {
            VDP_setEnable(FALSE);
            SYS_disableInts();
            VDP_clearPlane(BG_A, TRUE);
            VDP_clearPlane(BG_B, TRUE);
            load_tiles_lz(bank_tiles, T_BANK);
            load_tiles_lz(cloud_tiles, T_CLOUD);
            load_tiles_lz(lit_tiles, T_LIT);
            rows_written = 0;
            rows_to(29);
            SYS_enableInts();
            VDP_setEnable(TRUE);
            memcpy(pal_cur, bank_pal, 32);
            pal_changed();
        }
        if (AT(F_LIGHT)) fade_in(0x0b);
        if (AT(F_SONG)) sound_play_song(0x02, 0);
        if (f >= F_FLIGHT) {
            u16 v = min(1 + (f - 466) / 4, 0x11f) + 1;
            if (!lit_off) {
                VDP_setVerticalScroll(BG_B, v);
                VDP_setVerticalScroll(BG_A, v);
                rows_to((v + 224 + 7) / 8 + 1);
            }
            bool pc = FALSE;
            for (u16 k = 1; k <= 3; k++)
                if (light_next >> k & 1) { lit |= 1 << k; relight(k, v / 8); }
            light_next = 0;
            for (; pk[0] != 0xffff && pk[0] <= f; pk += 2) {
                u16 k = pk[1] & 3;
                bool on = pk[1] >> 2 & 1;
                if (lit_off) continue;
                if (on) {
                    memcpy(pal_cur + k * 16, lit_sets + (pk[1] >> 3) * 16, 32);
                    pc = TRUE;
                    if (!(lit >> k & 1)) light_next |= 1 << k;
                } else {
                    light_next &= ~(1 << k);
                    if (lit >> k & 1) { lit &= ~(1 << k); relight(k, v / 8); }
                }
            }
            if (AT(F_LOGO)) {
                lit_off = TRUE;
                light_next = 0;
                logo_start();
                pc = TRUE;
            }
            if (lit_off) logo_h_next = logo_heights[min(f - F_LOGO, LOGO_FRAMES - 1)];
            if (AT(F_WAVE)) pal_fade(pal_cur + 2, title_pal + 2, 1, 1);
            if (f >= F_WAVE) {
                fire_wave_at(f);
                pal_fades();
                static u8 fire_k;
                u8 k = min((f - F_WAVE) / 2 + 1, 31);
                if (AT(F_WAVE) || k != fire_k) { fire_k = k; memcpy(pal_cur + 33, fire_fade[k] + 1, 30); pc = TRUE; }
            }
            if (pc) pal_changed();
            u16 n = bolts_put(f, 0, lit_off ? PAL1 : PAL0);
            if (n) { VDP_updateSprites(n, DMA_QUEUE); sprites_on = TRUE; }
            else if (sprites_on) { VDP_resetSprites(); VDP_updateSprites(1, DMA_QUEUE); sprites_on = FALSE; }
        }
        if (intro_frame() && f >= F_FLIGHT) {
            skipped = TRUE;
            fade_out(0x10);
            sound_fade_out(0x10);
            while (fade_state) intro_frame();
            break;
        }
    }
    if (lit_off) logo_stop();
    VDP_resetSprites();
    VDP_updateSprites(1, DMA);
    VDP_setVerticalScroll(BG_A, 0);
    VDP_setVerticalScroll(BG_B, 0);
    return skipped;
}

#define F_SCAN   3440
#define F_SCROLL 3441
#define V_TITLE  0x11f
#define V_TOWN   0x206
#define T_TOWN   TILE_USER_INDEX
static u32 att_t0;
static const u16 *att_pk;
static bool scan;
static u8 slot[4];
static u8 att_next;
static u16 off_f[4];
#define ATT_HOLD 12
static u16 scan_r1;
static u8 town_rows[TOWN_ROWS];
u16 title_f(void) { return F_END + (u16)(vtimer - att_t0); }
volatile u16 dbg_title_f DBG_RAM;
bool title_scanning(void) { return scan; }

static const u16 *bg_lit(u16 r) { return r < TOWN_ROW0 ? &lit_map[r * 32] : &town_lit[(r - TOWN_ROW0) * 32]; }
static u8 bg_lit_rows(u16 r) { return r < TOWN_ROW0 ? lit_rows[r] : town_rows[r - TOWN_ROW0]; }

static u16 k_base[4];
static void k_bases(void)
{
    for (u16 k = 1; k <= 3; k++) k_base[k] = slot[k] && !(att_next >> k & 1) ? TILE_ATTR(slot[k], 0, 0, 0) + T_LIT : 0;
}
static inline u16 att_cell(u16 l)
{
    u16 b = k_base[l >> 13];
    return b ? b + (l & 0x1fff) : 0;
}
static void logo_lit_row(u16 r)
{
    u16 buf[32];
    const u16 *l = bg_lit(36 + r);
    bool a = r >= FIRE_ROW0 && r < FIRE_ROW0 + FIRE_ROWS;
    for (u16 x = 0; x < 32; x++) {
        buf[x] = att_cell(l[x]);
        if (a && title_map[r * 32 + x]) buf[x] = title_map[r * 32 + x] + TILE_USER_INDEX;
    }
    VDP_setTileMapDataRow(a ? BG_A : BG_B, buf, r, 0, 32, CPU);
}
static void scan_row(u16 r)
{
    u16 buf[32];
    const u16 *l = bg_lit(r);
    for (u16 x = 0; x < 32; x++) buf[x] = att_cell(l[x]);
    VDP_setTileMapDataRow(BG_A, buf, r & 31, 0, 32, CPU);
    const u16 *t = r >= TOWN_ROW0 ? &town_map[(r - TOWN_ROW0) * 32] : NULL;
    for (u16 x = 0; x < 32; x++)
        buf[x] = t && t[x] ? TILE_ATTR_FULL(PAL2, 0, (t[x] >> 12) & 1, (t[x] >> 11) & 1, T_TOWN + (t[x] & 0x7ff)) : 0;
    VDP_setTileMapDataRow(BG_B, buf, r & 31, 0, 32, CPU);
}
static u16 scan_v(u16 f) { return f < F_SCROLL ? V_TITLE : min(V_TITLE + (f - F_SCROLL) / 4, V_TOWN); }
static void relight_k(u16 k, u16 f)
{
    if (!scan) {
        for (u16 r = 0; r < 28; r++) if (lit_rows[36 + r] >> k & 1) logo_lit_row(r);
        return;
    }
    for (u16 r = (scan_v(f) + 1) / 8; r < scan_r1; r++) if (bg_lit_rows(r) >> k & 1) scan_row(r);
}
void title_attract_start(u16 f, bool load)
{
    if (load) {
        load_tiles_lz(cloud_tiles, T_CLOUD);
        load_tiles_lz(lit_tiles, T_LIT);
    }
    for (u16 i = 1; i < 12; i++) pal_cur[16 + i] = bank_pal[i];
    att_t0 = vtimer - (f - F_END);
    bolts_reset();
    for (att_pk = pal_keys; att_pk[0] != 0xffff && att_pk[0] < f; att_pk += 2) {}
    memset(slot, 0, sizeof(slot));
    memset(off_f, 0, sizeof(off_f));
    att_next = 0;
    k_bases();
    scan = FALSE;
}
static void scan_start(void)
{
    SYS_disableInts();
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    VDP_setHorizontalScroll(BG_A, 0);
    VDP_setHorizontalScroll(BG_B, 0);
    SYS_enableInts();
    load_tiles_lz(town_tiles, T_TOWN);
    for (u16 r = 0; r < TOWN_ROWS; r++) {
        u8 m = 0;
        for (u16 x = 0; x < 32; x++) if (town_lit[r * 32 + x]) m |= 1 << (town_lit[r * 32 + x] >> 13);
        town_rows[r] = m;
    }
    memcpy(pal_cur, bank_pal, 32);
    memset(pal_cur + 16, 0, 32);
    memcpy(pal_cur + 32, town_pal, 32);
    memset(slot, 0, sizeof(slot));
    memset(off_f, 0, sizeof(off_f));
    att_next = 0;
    k_bases();
    pal_changed();
    scan = TRUE;
    scan_r1 = 0;
}
WARM_O2 __attribute__((noinline)) u16 title_attract(u16 i0)
{
    u16 f = title_f();
    if (DBG) dbg_title_f = f;
    if (f >= F_SCAN && !scan) scan_start();
    if (scan) {
        u16 line = scan_v(f) + 1, r0 = line / 8, r1 = (line + 223) / 8 + 1;
        if (scan_r1 < r0) scan_r1 = r0;
        for (; scan_r1 < r1; scan_r1++) scan_row(scan_r1);
        VDP_setVerticalScroll(BG_A, line);
        VDP_setVerticalScroll(BG_B, line);
        static u8 lights;
        lights ^= 1;
        memcpy(pal_cur + 32, town_pal + (lights ? 16 : 0), 32);
        pal_changed();
    }
    for (u16 k = 1; k <= 3; k++) {
        if (att_next >> k & 1) { att_next &= ~(1 << k); k_bases(); relight_k(k, f); }
        if (slot[k] && off_f[k] && f - off_f[k] >= ATT_HOLD) { slot[k] = 0; off_f[k] = 0; k_bases(); relight_k(k, f); }
    }
    bool pc = FALSE;
    for (; att_pk[0] != 0xffff && att_pk[0] <= f; att_pk += 2) {
        u16 k = att_pk[1] & 3;
        if (att_pk[1] >> 2 & 1) {
            if (!slot[k]) {
                static const u8 free_logo[] = { PAL3, 0 }, free_scan[] = { PAL3, PAL1, 0 };
                for (const u8 *p = scan ? free_scan : free_logo; *p && !slot[k]; p++)
                    if (slot[1] != *p && slot[2] != *p && slot[3] != *p) slot[k] = *p;
                if (!slot[k]) continue;
                att_next |= 1 << k;
                k_bases();
            }
            memcpy(pal_cur + slot[k] * 16, lit_sets + (att_pk[1] >> 3) * 16, 32);
            off_f[k] = 0;
            pc = TRUE;
        } else if (slot[k] && !off_f[k]) {
            for (u16 i = 1; i < 16; i++) pal_cur[slot[k] * 16 + i] = pal_cur[0];
            off_f[k] = f;
            pc = TRUE;
        }
    }
    if (pc) pal_changed();
    return bolts_put(f, i0, scan ? PAL0 : PAL1);
}
