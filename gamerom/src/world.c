#include "game.h"
#include "dbg.h"
#include "world_data.h"
#include "battle_data.h"
#include "ff6_event.h"
#include "vehicle.h"
#include "airship_data.h"

static u16 wx, wy;
static s8 wvx, wvy;
static bool wscript_on, leader_hidden;
static u8 wspeed = 0x10;
static bool wship;
static u8 wship_f, wship_c;
#define T_CASTLE (T_MAP + WORLD_NTILES)
#define T_MINI (T_CASTLE + WORLD_CASTLE_NTILES)
#define T_LEGS (T_MINI + 65)
#define T_AIRMARK (T_LEGS + 2)
#define T_AIR T_OBJ
#define T_AIR_SMOKE (T_AIR + 30)
#define T_AIR_FR8 (T_AIR + 46)
#define T_AIR_SE (T_AIR_FR8 + 96)
#define T_AIR_SHADOW T_CASTLE
#define T_AIR_DIR (T_CASTLE + 24)
#define T_AIR_PARK T_CASTLE
_Static_assert(30 + 16 <= NUM_OBJ_SLOTS * 6, "the flying frames and the puffs: inside the objects' tiles");
_Static_assert(30 <= WORLD_CASTLE_NTILES && 25 <= WORLD_CASTLE_NTILES, "the parked frames, the shadow: inside the castle's room");
static bool fl_air;
static u8 wfacing;
static bool arrived;
static u8 wveh;
u8 world_vehicle_next;
bool on_world;
u8 world_tx(void) { return wx >> 4; }
u8 world_ty(void) { return wy >> 4; }
u8 world_facing(void) { return wfacing; }
u8 world_vehicle(void) { return wveh; }
static s16 cam_mx, cam_my;

static u16 mod_on;
static void modify_map(void)
{
    mod_on = 0;
    for (u16 i = 0; i < WORLD_NMODS; i++)
        if ((event_bits[world_mods[i][0]] >> (world_mods[i][1] & 7)) & 1) mod_on |= 1 << i;
}
#define WC_SLOTS 6
static u16 wc_tag[WC_SLOTS];
static u8 wc_next, wc_last;
static void wc_reset(void) { for (u16 k = 0; k < WC_SLOTS; k++) wc_tag[k] = 0xffff; wc_next = wc_last = 0; }
static u8 world_at(u8 x, u8 y)
{
    if (mod_on)
        for (s16 i = WORLD_NMODS - 1; i >= 0; i--) {
            if (!((mod_on >> i) & 1)) continue;
            const u16 *d = world_mods[i];
            u8 dx = x - d[2], dy = y - d[3], w = d[1] >> 4;
            if (dx < w && dy < d[4]) return world_mod_tiles[d[5] + dy * w + dx];
        }
    u8 c = (y & 0xf0) | x >> 4;
    u16 k = wc_last;
    if (wc_tag[k] != c) {
        for (k = 0; k < WC_SLOTS && wc_tag[k] != c; k++) {}
        if (k == WC_SLOTS) {
            k = wc_next;
            wc_next = wc_next + 1 < WC_SLOTS ? wc_next + 1 : 0;
            tilelz_unpack(world_chunks[c], arena + k * 256, world_chunk_dict);
            wc_tag[k] = c;
        }
        wc_last = k;
    }
    return arena[k * 256 + ((y & 15) << 4) + (x & 15)];
}

static u8 lm_on;
static u8 lm_nearest(void)
{
    u8 cx = wx >> 4, cy = wy >> 4, best = 0;
    u16 bd = 0xffff, cd = 0xffff;
    for (u16 i = 0; i < WORLD_LM_SITES; i++) {
        s8 dx = world_lm_sites[i][0] - cx, dy = world_lm_sites[i][1] - cy;
        u16 d = abs(dx) + abs(dy);
        if (d < bd) { bd = d; best = world_lm_sites[i][2]; }
        if (world_lm_sites[i][2] == lm_on && d < cd) cd = d;
    }
    return lm_on && cd <= bd + 1 ? lm_on : best;
}
static void lm_colours(void)
{
    if (!lm_on) return;
    for (u16 i = 0; i < 5; i++) pal_cur[PAL3 * 16 + 11 + i] = world_lm_col[lm_on - 1][i];
    pal_changed();
}
static const u16 *meta_words(u8 m) { return lm_on && world_lm_kind[m] == lm_on ? &world_lm_meta[m * 4] : &world_meta[m * 4]; }

static u16 tile_prop(s16 dx, s16 dy)
{
    u8 x = (wx >> 4) + dx, y = (wy >> 4) + dy;
    return world_tile_prop[world_at(x, y)];
}

static TransferMethod put_tm = DMA_QUEUE;
#define col_buf ((u16 (*)[2 * 32])(arena + 0x1000))
#define row_buf ((u16 (*)[64 * 2])(arena + 0x1100))
static u8 col_n, row_n;
static void put_column(s16 mx)
{
    u16 *buf = col_buf[col_n++ & 1];
    for (u16 r = 0; r < 16; r++) {
        s16 my = cam_my + ((r - cam_my) & 15);
        const u16 *m = meta_words(world_at(mx, my));
        buf[r * 2] = m[0] + T_MAP; buf[r * 2 + 1] = m[2] + T_MAP;
        buf[32 + r * 2] = m[1] + T_MAP; buf[32 + r * 2 + 1] = m[3] + T_MAP;
    }
    for (u16 k = 0; k < 2; k++) {
        u16 a = VDP_getPlaneAddress(BG_B, ((mx * 2) & 63) + k, 0);
        if (put_tm == DMA) DMA_doDma(DMA_VRAM, buf + k * 32, a, 32, 128);
        else DMA_queueDma(DMA_VRAM, buf + k * 32, a, 32, 128);
    }
}
static void put_row(s16 my)
{
    u16 *buf = row_buf[row_n++ & 1];
    for (u16 c = 0; c < 32; c++) {
        s16 mx = cam_mx + ((c - cam_mx) & 31);
        const u16 *m = meta_words(world_at(mx, my));
        buf[c * 2] = m[0] + T_MAP; buf[c * 2 + 1] = m[1] + T_MAP;
        buf[64 + c * 2] = m[2] + T_MAP; buf[64 + c * 2 + 1] = m[3] + T_MAP;
    }
    VDP_setTileMapDataRect(BG_B, buf, 0, (my * 2) & 31, 64, 2, 64, DMA_QUEUE);
}

#define TILT_FIRST 3
#define TS_(x) #x
#define TS(x) TS_(x)
__attribute__((used, externally_visible)) const s8 world_tilt_off[224] = {
    1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -2, -2, -2, -2, -2, -2, -2, -3, -3, -3,
    -3, -3, -3, -3, -4, -4, -4, -4, -4, -4, -5, -5, -5, -5, -5, -5, -6, -6, -6, -6, -6, -6, -7, -7, -7, -7, -7, -7,
    -8, -8, -8, -8, -8, -9, -9, -9, -9, -9, -10, -10, -10, -10, -10, -10, -11, -11, -11, -11, -11, -12, -12, -12,
    -12, -12, -13, -13, -13, -13, -13, -14, -14, -14, -14, -15, -15, -15, -15, -15, -16, -16, -16, -16, -16, -17,
    -17, -17, -17, -18, -18, -18, -18, -18, };
__attribute__((used, externally_visible)) const u8 world_tilt_reg[224] = {
    3, 3, 3, 3, 3, 3, 3, 10, 10, 10, 10, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 19, 19, 19, 19, 19, 19, 19, 19,
    19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21,
    21, 21, 21, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 9, 9, 9, 9,
    9, 9, 9, 9, 9, 9, 9, 9, 9, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 6,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
    5, 5, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 3, 3, 3,
    3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 3, 3, 3, 3, 3, 4, 4, 4, 4, 3, 3, 3, 3, 3, 3, };
__attribute__((used, externally_visible)) volatile u16 world_tilt_base, world_tilt_base_n;
static struct { u8 tilt : 1, mm : 2; } wbits;
#define tilt_on (wbits.tilt)
#define mm_mode (wbits.mm)
void world_tilt_hint(void);
__asm__(
    ".globl world_tilt_hint\n"
    "world_tilt_hint:\n\t"
    "movem.l %d0-%d1/%a0,-(%sp)\n\t"
    "moveq #0,%d0\n\t"
    "move.b 0xC00008,%d0\n\t"
    "cmp.b #223,%d0\n\t"
    "bcc.s 1f\n\t"
    "lea world_tilt_reg,%a0\n\t"
    "move.w #0x8A00,%d1\n\t"
    "move.b (%a0,%d0.w),%d1\n\t"
    "move.w %d1,0xC00004\n\t"
    "lea world_tilt_off+1,%a0\n\t"
    "move.b (%a0,%d0.w),%d1\n\t"
    "ext.w %d1\n\t"
    "add.w world_tilt_base,%d1\n\t"
    "move.l #0x40020010,0xC00004\n\t"
    "move.w %d1,0xC00000\n\t"
    "movem.l (%sp)+,%d0-%d1/%a0\n\t"
    "rte\n"
    "1:\n\t"
    "move.w #0x8A00+" TS(TILT_FIRST) ",0xC00004\n\t"
    "move.w world_tilt_base_n,%d1\n\t"
    "move.w %d1,world_tilt_base\n\t"
    "move.b world_tilt_off,%d0\n\t"
    "ext.w %d0\n\t"
    "add.w %d0,%d1\n\t"
    "move.l #0x40020010,0xC00004\n\t"
    "move.w %d1,0xC00000\n\t"
    "movem.l (%sp)+,%d0-%d1/%a0\n\t"
    "rte");
static void tilt_start(void)
{
    SYS_disableInts();
    world_tilt_base = world_tilt_base_n;
    VDP_setVerticalScroll(BG_B, world_tilt_base + world_tilt_off[0]);
    SYS_setHIntCallback(world_tilt_hint);
    VDP_setHIntCounter(TILT_FIRST);
    VDP_setHInterrupt(TRUE);
    SYS_enableInts();
}
#define ZOOM_Q_AT 8190
_Static_assert(ZOOM_Q_AT == ARENA_SIZE - 2, "the zoom's q: the arena's last word");
#define world_zoom_q (*(volatile s16 *)(arena + ZOOM_Q_AT))
void world_zoom_hint(void);
__asm__(
    ".globl world_zoom_hint\n"
    "world_zoom_hint:\n\t"
    "movem.l %d0-%d1/%a0,-(%sp)\n\t"
    "moveq #0,%d0\n\t"
    "move.b 0xC00008,%d0\n\t"
    "cmp.b #223,%d0\n\t"
    "bcc.s 1f\n\t"
    "addq.w #1,%d0\n"
    "2:\n\t"
    "lea world_tilt_off,%a0\n\t"
    "move.b (%a0,%d0.w),%d1\n\t"
    "ext.w %d1\n\t"
    "add.w %d0,%d1\n\t"
    "sub.w #120,%d1\n\t"
    "move.l arena,%a0\n\t"
    "muls " TS(ZOOM_Q_AT) "(%a0),%d1\n\t"
    "asr.l #8,%d1\n\t"
    "add.w #120,%d1\n\t"
    "sub.w %d0,%d1\n\t"
    "add.w world_tilt_base,%d1\n\t"
    "move.l #0x40020010,0xC00004\n\t"
    "move.w %d1,0xC00000\n\t"
    "movem.l (%sp)+,%d0-%d1/%a0\n\t"
    "rte\n"
    "1:\n\t"
    "move.w world_tilt_base_n,world_tilt_base\n\t"
    "moveq #0,%d0\n\t"
    "bra.s 2b");
static void tilt_stop(void)
{
    SYS_disableInts();
    VDP_setHInterrupt(FALSE);
    SYS_setHIntCallback(NULL);
    VDP_setHIntCounter(255);
    tilt_on = FALSE;
    SYS_enableInts();
}
static s16 tilt_y(s16 y) { return y >= 0 && y < 224 ? y - world_tilt_off[y] : y; }

static s16 wcam_x, wcam_y;
static void lm_redraw(u8 a, u8 b)
{
    for (u16 i = 0; i < WORLD_LM_CELLS; i++) {
        const u8 *e = world_lm_cells[i];
        if (e[2] != a && e[2] != b) continue;
        u8 dx = e[0] - (u8)cam_mx, dy = e[1] - (u8)cam_my;
        if (dx >= 32 || dy >= 16) continue;
        {
            s16 mx = e[0], my = e[1];
            u8 m = world_at(mx, my), k = world_lm_kind[m];
            if (!k || (k != a && k != b)) continue;
            const u16 *w = meta_words(m);
            u16 px = (mx * 2) & 63, py = (my * 2) & 31;
            SYS_disableInts();
            VDP_setTileMapXY(BG_B, w[0] + T_MAP, px, py);
            VDP_setTileMapXY(BG_B, w[1] + T_MAP, px + 1, py);
            VDP_setTileMapXY(BG_B, w[2] + T_MAP, px, py + 1);
            VDP_setTileMapXY(BG_B, w[3] + T_MAP, px + 1, py + 1);
            SYS_enableInts();
        }
    }
}
static bool wflight;
static void camera(bool all)
{
    wcam_x = (s16)wx - 120;
    wcam_y = (s16)wy - 120;
    s16 mx = wcam_x >> 4, my = wcam_y >> 4;
    mx -= 1; my -= 1;
    u8 k = lm_nearest(), lm_old = lm_on;
    bool lm_new = FALSE;
    if (k != lm_on) { lm_on = k; lm_colours(); lm_new = !all; }
    if (all) {
        cam_mx = mx; cam_my = my;
        put_tm = DMA;
        for (s16 c = 0; c < 32; c++) {
            SYS_disableInts();
            put_column(mx + c);
            SYS_enableInts();
        }
        put_tm = DMA_QUEUE;
    } else {
        s8 d;
        while ((d = mx - cam_mx) > 0) { cam_mx++; put_column(cam_mx + 31); }
        while ((d = mx - cam_mx) < 0) { cam_mx--; put_column(cam_mx); }
        while ((d = my - cam_my) > 0) { cam_my++; put_row(cam_my + 15); }
        while ((d = my - cam_my) < 0) { cam_my--; put_row(cam_my); }
        cam_mx = mx; cam_my = my;
        if (lm_new) lm_redraw(lm_old, k);
    }
    if (!wflight || fl_air) VDP_setHorizontalScrollVSync(BG_B, -(wcam_x & 511));
    world_tilt_base_n = wcam_y & 255;
    if (!tilt_on) VDP_setVerticalScrollVSync(BG_B, wcam_y & 255);
}

static u16 mm_put(u16 n);
static void flight_draw(void);
static bool air_park_ok;
static bool wair;
static bool wfl_load;
static u8 air_ph;
static u8 air_t, air_k;
static bool air_wind;
static u8 air_park_k;
static u16 air_frame_at(u16 n, s16 ax, s16 ay, const AirFrame *f, u16 t, u16 pal, bool fl)
{
    if (ax < -48 || ax > 330 || ay < -8 || ay > 256) return n;
    u8 w1 = f->w < 4 ? f->w : 4, w2 = f->w - w1;
    s16 x = ax + f->x0, y = ay + f->y0 + 1;
    VDP_setSpriteFull(n, x + (fl ? 8 * w2 : 0), y, SPRITE_SIZE(w1, f->h), TILE_ATTR_FULL(pal, 1, 0, fl, t), n + 1); n++;
    if (w2) { VDP_setSpriteFull(n, fl ? x : x + 8 * w1, y, SPRITE_SIZE(w2, f->h), TILE_ATTR_FULL(pal, 1, 0, fl, t + w1 * f->h), n + 1); n++; }
    return n;
}
static u16 air_side_at(u16 n, s16 ax, s16 ay, u16 t, u16 pal, bool fl) { return air_frame_at(n, ax, ay, &air_park_fr[0], t, pal, fl); }
static void air_park_load(u8 k)
{
    if (air_park_k == k) return;
    air_park_k = k;
    const AirFrame *f = &air_park_fr[k];
    VDP_loadTileData(air_park_tiles + f->t * 8, T_AIR_PARK, k ? f->w * f->h : 30, DMA_QUEUE);
}
static u16 air_park_at(u16 n, s16 ax, s16 ay) { air_park_load(0); return air_side_at(n, ax, ay, T_AIR_PARK + air_ph * 15, PAL3, FALSE); }
static u16 air_park_put(u16 n)
{
    if (!air_park_ok || !switch_on(0x1b9) || wship) return n;
    s16 dx = ((airship_xy[0] * 16 - wcam_x + 2048) & 4095) - 2048;
    s16 dy = ((airship_xy[1] * 16 - wcam_y + 2048) & 4095) - 2048;
    s16 d = ((airship_xy[1] * 16 - wy + 2048) & 4095) - 2048 + 0x7a;
    static const u8 by_line[4] = { 2, 3, 0, 4 };
    u8 k = d < 0 ? 2 : d >= 0xb2 ? 4 : by_line[divu_hw(air_park_line[d], 0x3c)];
    if (air_wind) {
        if (--air_t == 0) {
            air_ph = air_ph ? 0 : air_k < 0x0f;
            if (air_k < 0x13) air_k++;
            air_t = air_k;
        }
        if (air_k == 0x11) { air_wind = FALSE; air_ph = 0; }
    }
    air_park_load(k);
    return air_frame_at(n, dx + 8 - 11, tilt_y(dy + 8 - 8), &air_park_fr[k], T_AIR_PARK + (k ? 0 : air_ph * 15), PAL3, FALSE);
}
static void draw_leader(void)
{
    if (wflight) { flight_draw(); return; }
    Obj *p = player();
    p->facing = wfacing;
    if (wship) {
        u16 c = wship_c + wspeed;
        if (c >= 0x80) { wship_f ^= 1; c = 0; }
        wship_c = c;
        u8 f = wfacing * 2 + wship_f;
        VDP_setSpriteFull(0, 128 + world_ship_off[f][0], 128 + world_ship_off[f][1] + 1, SPRITE_SIZE(2, 2),
                          TILE_ATTR_FULL(PAL2, 1, 0, 0, T_CASTLE + f * 4), 0);
        VDP_updateSprites(1, DMA_QUEUE);
        return;
    }
    if (wveh) {
        u16 n = obj_put_world_choco(p, 120, 120, 0, ((wvx ? wx : wy) >> 3) & 3);
        if (!n) return;
        n = mm_put(n);
        n = air_park_put(n);
        VDP_setSpriteLink(n - 1, 0);
        VDP_updateSprites(n, DMA_QUEUE);
        return;
    }
    u8 pose = obj_stop_frame[wfacing];
    if (wvx || wvy) {
        pose = obj_move_frame[(((wvx ? wx : wy) >> 3) & 3) + wfacing * 4];
    }
    u16 n = obj_put_at(p, pose, 120, 104 + 1, 0, 0, 0, FALSE);
    u8 fx = (wx + 8) >> 4, fy = (wy + 5) >> 4;
    if (world_tile_prop[world_at(fx, fy)] & 0x20) vdpSpriteCache[n - 1].attribut = (vdpSpriteCache[n - 1].attribut & ~0x7ff) | T_LEGS;
    n = mm_put(n);
    n = air_park_put(n);
    VDP_setSpriteLink(n - 1, 0);
    VDP_updateSprites(n, DMA_QUEUE);
}

#define MM_BUF ((u32 *)(arena + 0x1400))
static void mm_load(TransferMethod tm)
{
    u32 *d = MM_BUF;
    for (u16 r = 0; r < 64 * 8; r++) {
        u16 v = world_minimap[r];
        u32 o = 0;
        for (u16 x = 0; x < 8; x++, v <<= 2) {
            u8 b = v >> 14;
            o = o << 4 | ((!mm_mode && ((x + r) & 1)) ? 0 : 3 + b);
        }
        *d++ = o;
    }
    static const u32 dot[8] = { 0x02000000, 0x21200000, 0x02000000 };
    memcpy(d, dot, sizeof(dot));
    if (tm == DMA) SYS_disableInts();
    VDP_loadTileData(MM_BUF, T_MINI, 65, tm);
    static const u32 mark[8] = { 0, 0, 0x00200000 };
    VDP_loadTileData(mark, T_AIRMARK, 1, tm);
    if (tm == DMA) SYS_enableInts();
}
static void mm_cols(void)
{
    static const u16 col[3] = { 0x222, 0x444, 0x888 };
    u16 *p = &pal_cur[PAL3 * 16 + 3];
    if (p[0] == col[0] && p[1] == col[1] && p[2] == col[2] && p[3] == 0xccc) return;
    memcpy(p, col, sizeof(col));
    p[3] = 0xccc;
    pal_changed();
}
static u16 mm_map(u16 n, bool mark);
u8 world_mm_hide;
static u16 mm_put(u16 n)
{
    if (mm_mode == 2 || wscript_on || world_mm_hide) return n;
    return mm_map(n, TRUE);
}
static u16 mm_map(u16 n, bool mark)
{
    mm_cols();
    if (!(game_frame & 0x10)) {
        VDP_setSpriteFull(n, 0xaf + (wx >> 6), 0x9b + (wy >> 6) + 1, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(PAL3, 1, 0, 0, T_MINI + 64), n + 1);
        n++;
    }
    if (mark && switch_on(0x1b9) && !wship && (game_frame & 0x10)) {
        VDP_setSpriteFull(n, 0xae + (airship_xy[0] >> 2), 0x9b + (airship_xy[1] >> 2), SPRITE_SIZE(1, 1),
                          TILE_ATTR_FULL(PAL3, 1, 0, 0, T_AIRMARK), n + 1);
        n++;
    }
    for (u16 s = 0; s < 4; s++, n++)
        VDP_setSpriteFull(n, 0xb0 + 32 * (s & 1), 0x9c + 32 * (s >> 1) + 1, SPRITE_SIZE(4, 4),
                          TILE_ATTR_FULL(PAL3, 1, 0, 0, T_MINI + 16 * s), n + 1);
    return n;
}

static u8 check_event(void)
{
    u8 tx = wx >> 4, ty = wy >> 4;
    for (u16 i = 0; i < WORLD_NTRIGS; i++) {
        const u8 *t = world_trigs[i];
        if (t[0] != tx || t[1] != ty) continue;
        u32 pc = t[2] | t[3] << 8 | (u32)t[4] << 16;
        for (;;) {
            u8 op = ff6_event[pc++];
            if (op >= 0xb0 && op <= 0xb7) {
                bool jump = FALSE;
                for (u16 k = 0; k <= (op & 7); k++, pc += 2) {
                    u16 w = ff6_event[pc] | ff6_event[pc + 1] << 8;
                    if (switch_on(w & 0x7fff) == ((w & 0x8000) != 0)) jump = TRUE;
                }
                if (jump) pc = ff6_event[pc] | ff6_event[pc + 1] << 8 | (u32)ff6_event[pc + 2] << 16;
                else pc += 3;
            } else if (op == 0xd2) {
                u16 w = ff6_event[pc] | ff6_event[pc + 1] << 8;
                if (game_map_index(w & 0x1ff) < 0) return 1;
                if (w & 0x200) parent = (struct parent_map) { 0, tx, ty, wfacing };
                next_map = w;
                next_x = ff6_event[pc + 2];
                next_y = ff6_event[pc + 3];
                next_facing = (w >> 12) & 3;
                next_title = (w & 0x800) != 0;
                next_z = (w & 0x400) ? 1 : 2;
                map_flags = ff6_event[pc + 4];
                event_start(pc + 5);
                return 2;
            } else {
                if (op != 0xff) KLog_U2("world script: command not ported ", op, " at ", pc - 1);
                return 1;
            }
        }
    }
    return 0;
}

static bool check_entrance(void)
{
    u8 tx = wx >> 4, ty = wy >> 4;
    for (u16 i = 0; i < WORLD_NENTS; i++) {
        const u8 *e = world_ents[i];
        if (e[0] != tx || e[1] != ty) continue;
        u16 w = e[2] | e[3] << 8;
        if (w & 0x200) parent = (struct parent_map) { 0, tx, ty, wfacing };
        next_map = w;
        next_x = e[4];
        next_y = e[5];
        next_facing = (w >> 12) & 3;
        next_title = (w & 0x800) != 0;
        next_z = (w & 0x400) ? 2 : 1;
        map_flags = 0x80;
        return TRUE;
    }
    return FALSE;
}

extern u8 veldt_bits[64];
u8 veldt_idx;
static u16 veldt_battle(void)
{
    u16 x = (veldt_idx + 1) & 0x3f;
    for (u16 n = 0; !veldt_bits[x]; x = (x + 1) & 0x3f)
        if (++n == 64) return 0xffff;
    veldt_idx = x;
    u8 b = veldt_bits[x], k = battle_grp_rng() & 7;
    while (!(b >> k & 1)) k = (k + 1) & 7;
    u16 id = x * 8 + k;
    for (u16 i = 0; i < NUM_FORMATIONS; i++)
        if (formations[i].id == id) return i;
    return 0xffff;
}

static bool check_battle(void)
{
    static const u8 rate_sel[8] = { 3, 2, 1, 2, 3, 0, 3, 3 }, grp_sel[8] = { 0, 1, 2, 1, 0, 3, 0, 0 };
    static const u16 rate_tbl[4] = { 0xc0, 0x60, 0x180, 0 };
    extern u16 battle_rand_form;
    u16 prop = tile_prop(0, 0);
    if (!(prop & 0x40) || switch_on(0x1cd)) return FALSE;
    u8 bgi = (prop >> 8) & 7;
    u8 sec = (wy >> 9) * 8 + (wx >> 9);
    u8 r = (world_battle_rate[sec] >> (2 * rate_sel[bgi])) & 3;
    if (r == 3) return FALSE;
    if (DBGV(dbg_no_battles)) return FALSE;
    extern u16 charm_rate(u16 rate);
    const u16 rate = charm_rate(rate_tbl[r]);
    if (!rate) return FALSE;
    u32 c = (u32)battle_counter + rate;
    battle_counter = c > 0xff00 ? 0xff00 : c;
    if (battle_rng() >= (battle_counter >> 8)) return FALSE;
    u8 g = battle_grp_rng();
    u16 f = world_battle_forms[sec * 4 + grp_sel[bgi]][g < 0x50 ? 0 : g < 0xa0 ? 1 : g < 0xf0 ? 2 : 3];
    extern u8 battle_11e4;
    battle_11e4 = 0;
    if (f == 0xfffe) { f = veldt_battle(); battle_11e4 = 0x0f; }
    if (f == 0xffff) return FALSE;
    battle_counter = 0;
    battle_rand_form = f;
    battle_bg = bgi;
    return TRUE;
}

static void battle_zoom(void)
{
    static const u8 lvl[10] = { 0xd, 0xc, 0xb, 0x9, 0x8, 0x7, 0x5, 0x4, 0x3, 0x1 };
#ifndef ZOOM_FF6
    static const u8 zoom[] = {
        0x85, 0x76, 0x67, 0x59, 0x4c, 0x41, 0x37, 0x2f, 0x28, 0x23, 0x1f, 0x1c, 0x1a, 0x18,
        0x20, 0x34, 0x50, 0x6a, 0x7a,
        0x80, 0x7e, 0x7a, 0x74, 0x6d, 0x66, 0x5e, 0x56, 0x4e, 0x46, 0x3e, 0x36, 0x2e, 0x27, 0x20, 0x1a, 0x14, 0x0e,
        0x09, 0x04, 0x00 };
    _Static_assert(sizeof(zoom) == 40, "the zoom's 40 frames");
#else
    static const u8 zoom[] = {
        0x85, 0x70, 0x5c, 0x3a, 0x2d, 0x23, 0x19, 0x18, 0x1b, 0x29, 0x32, 0x3d, 0x53, 0x5c, 0x64, 0x6d, 0x6d,
        0x6c, 0x69, 0x68, 0x65, 0x5f, 0x5c, 0x58, 0x4e, 0x49, 0x44, 0x38, 0x31, 0x2b, 0x1d, 0x16, 0x0f, 0x00 };
#endif
    sfx_battle();
    VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
    VDP_updateSprites(1, DMA_QUEUE);
    world_zoom_q = 256;
    SYS_disableInts();
    SYS_setHIntCallback(world_zoom_hint);
    VDP_setHIntCounter(0);
    SYS_enableInts();
    for (u16 i = 0; i < sizeof(zoom); i++) {
        world_zoom_q = divu_hw(zoom[i] * 256 + 0x48, 0x90);
        if (i >= sizeof(zoom) - 10) { brightness = lvl[i - (sizeof(zoom) - 10)] << 4; pal_changed(); }
        sfx_update();
        screen_update();
        SYS_doVBlankProcess();
    }
    brightness = 0;
    pal_changed();
    screen_update();
    SYS_doVBlankProcess();
}

static u32 wpc;
static u8 wbusy;
static void chocobo_off(void);
enum { W_NONE, W_MAP, W_BATTLE, W_MENU, W_AIR };
static u8 move(void)
{
    if ((wx | wy) & 15) {
        wx = (wx + wvx) & 4095;
        wy = (wy + wvy) & 4095;
        return W_NONE;
    }
    wvx = wvy = 0;
    if (wveh) {
        arrived = FALSE;
        if (pad & BUTTON_B) { chocobo_off(); return W_NONE; }
    }
    if (arrived) {
        arrived = FALSE;
        u8 ev = check_event();
        if (ev == 2) return W_MAP;
        if (check_entrance()) { autosave_req = !ev; autosave_song = song_cur; return W_MAP; }
        if (!ev && check_battle()) return W_BATTLE;
    }
    if (!wveh && (pad_pressed & BUTTON_A)) return W_MENU;
    if (!wveh && (pad_pressed & BUTTON_C) && switch_on(0x1b9) && (wx >> 4) == airship_xy[0] && (wy >> 4) == airship_xy[1]) {
        if (!switch_on(0x1ba)) return W_AIR;
        wscript_on = TRUE; wpc = 0x0059; wbusy = 0;
        return W_NONE;
    }
    static const s8 dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
    u8 d = (pad & BUTTON_RIGHT) ? 1 : (pad & BUTTON_LEFT) ? 3 : (pad & BUTTON_DOWN) ? 2 : (pad & BUTTON_UP) ? 0 : 0xff;
    if (d == 0xff) return W_NONE;
    wfacing = d;
    u16 ahead = tile_prop(dx[d], dy[d]);
    if (ahead & (wveh ? 0x01 : 0x10)) return W_NONE;
    wvx = dx[d]; wvy = dy[d];
    if (wveh) { wvx *= 2; wvy *= 2; }
    else if (steps_taken < 9999999) steps_taken++;
    if (!wveh && poison_step()) sound_sfx(0xec);
    arrived = TRUE;
    wx = (wx + wvx) & 4095;
    wy = (wy + wvy) & 4095;
    return W_NONE;
}

static const u8 water_ph[16] = { 8, 0, 4, 1, 10, 6, 3, 11, 15, 2, 7, 12, 13, 5, 9, 14 };
static u8 water_n;
static u8 fall_ph;
static u32 water_buf[2];
static void water_roll(void)
{
    water_n++;
    if (!(water_n & 15)) {
        if (++fall_ph == 3) fall_ph = 0;
        DMA_queueDma(DMA_VRAM, (void *)world_fall[fall_ph], (T_MAP + WORLD_FALL_TILE) * 32, 48, 2);
    }
    u8 r = 0;
    while ((u8)(water_ph[r] + water_n) & 15) r++;
    u8 q = ((water_ph[r] + water_n) >> 4) & 15;
    u16 t = WORLD_WATER_TILE + (r < 8 ? 0 : 2), y = r & 7;
    u32 l = world_water[(t - WORLD_WATER_TILE) * 8 + y], rr = world_water[(t + 1 - WORLD_WATER_TILE) * 8 + y];
    if (q >= 8) { u32 x = l; l = rr; rr = x; q -= 8; }
    if (q) { u16 k = q * 4; u32 nl = l << k | rr >> (32 - k); rr = rr << k | l >> (32 - k); l = nl; }
    water_buf[0] = l; water_buf[1] = rr;
    u16 a = (T_MAP + t) * 32 + y * 4;
    DMA_queueDma(DMA_VRAM, (void *)&water_buf[0], a, 2, 2);
    DMA_queueDma(DMA_VRAM, (void *)&water_buf[1], a + 32, 2, 2);
}

static void world_load(void)
{
    wc_reset();
    wvx = wvy = 0;
    arrived = FALSE;
    VDP_setEnable(FALSE);
    SYS_disableInts();
    close_title();
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    VDP_setHorizontalScroll(BG_A, 0); VDP_setVerticalScroll(BG_A, 0);
    VDP_resetSprites();
    obj_reset_vram();
    for (u16 k = 0; world_tiles_lz[k]; k++) {
        tilelz_unpack(world_tiles_lz[k], arena, world_tile_dict);
        tiles_col_dma(T_MAP + k * TILE_BLOCK, min(TILE_BLOCK, WORLD_NTILES - k * TILE_BLOCK));
    }
    mm_load(DMA);
    VDP_loadTileData(air_park_tiles, T_AIR_PARK, 30, DMA);
    air_park_ok = TRUE; air_park_k = 0;
    water_n = 0; fall_ph = 0;
    modify_map();
    tilt_on = TRUE;
    camera(TRUE);
    tilt_start();
    SYS_enableInts();
    memcpy(pal_cur, world_pal, 32 * 2);
    ui_pal_set(PAL3);
    obj_legs_tile = T_LEGS;
    obj_world_pals();
    lm_on = 0;
    lm_on = lm_nearest();
    lm_colours();
    pal_cur[PAL3 * 16 + 7] = air_park_pal[0];
    pal_cur[PAL3 * 16 + 8] = air_park_pal[1];
    mm_cols();
    if (wveh) obj_world_choco(TRUE);
    pal_reload();
    if (wfl_load) { VDP_resetSprites(); VDP_updateSprites(1, DMA_QUEUE); }
    else draw_leader();
    SYS_doVBlankProcess();
    PAL_setColors(0, palette_black, 64, CPU);
    while (vcount() < 224) {}
    VDP_setEnable(TRUE);
    u8 wsong = switch_on(0x1cc) ? song_map : switch_on(0x1bb) ? 0x19 : wair ? 0x35 : wveh ? 0x13 : switch_on(0x1b8) ? 0x19 : 0x06;
    if (autosave_req) { on_world = TRUE; autosave_due(FALSE, switch_on(0x1cc) && song_map == song_cur ? 0 : wsong, 0); }
    if (switch_on(0x1cc)) { if (song_map != song_cur) sound_play_song(song_map, 0); }
    else sound_play_song(song_map = wsong, 0);
    if (!menu_tent) fade_in(0x10);
}

static bool world_battle(void)
{
    battle_zoom();
    tilt_stop();
    VDP_setHorizontalScrollVSync(BG_B, 0);
    VDP_setVerticalScrollVSync(BG_B, 0);
    battle_run(0);
    if (battle_switches[8] & 1) {
        event_start(EV_GAME_OVER);
        next_map = 5; next_x = next_y = 0;
        map_flags = 0x40;
        map_load_pending = TRUE;
        return FALSE;
    }
    extern void get_top_char(void);
    pop_char_flags();
    get_top_char();
    obj_sort();
    world_load();
    return TRUE;
}

static u32 wpc;
static u8 wbusy;
static u8 wpause_n, wpause_t;
static s8 wsub_x, wsub_y;
static u8 wstep_t;
static u8 wsteps;
static u16 castle_y;
static u8 castle_t;
static u8 cloud[6][6];
static const u8 cloud_init[6][6] = {
    { 0x6d, 0x87, 0, 0, 0x40, 0 }, { 0x74, 0x89, 3, 0, 0x30, 0 }, { 0x7c, 0x8b, 2, 0, 0x42, 0 },
    { 0x82, 0x8b, 0, 0, 0x38, 0 }, { 0x89, 0x8b, 1, 0, 0x48, 0 }, { 0x90, 0x87, 0, 0, 0x34, 0 },
};
#define CASTLE_DX (-2)
#define CASTLE_DY (-4)
#define CASTLE_TY (tilt_y(0x64 + CASTLE_DY + 40) - (0x64 + CASTLE_DY + 40))

static void castle_draw(bool on)
{
    u16 n = 0;
    if (on) {
        s16 x = 0x76 + CASTLE_DX, y = (castle_y >> 8) + CASTLE_DY + CASTLE_TY;
        u8 s = world_sine3[castle_t];
        x += s == 3 ? 1 : s;
        u8 rows = 5 - (((castle_y >> 8) - 0x64) >> 3);
        if (rows > 5) rows = 0;
        for (u16 c = 0; c < 5 && rows; c++) {
            u16 t = T_CASTLE + c * 5;
            VDP_setSpriteFull(n, x + c * 8, y, SPRITE_SIZE(1, rows < 4 ? rows : 4), TILE_ATTR_FULL(PAL2, 1, 0, 0, t), n + 1); n++;
            if (rows == 5) { VDP_setSpriteFull(n, x + c * 8, y + 32, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(PAL2, 1, 0, 0, t + 4), n + 1); n++; }
        }
        for (u16 k = 0; k < 6; k++) {
            u8 f = cloud[k][2];
            VDP_setSpriteFull(n, cloud[k][0] + cloud[k][5] + CASTLE_DX, cloud[k][1] + CASTLE_DY + CASTLE_TY, SPRITE_SIZE(2, 2),
                              TILE_ATTR_FULL(PAL2, 1, f & 1, f & 1, T_CASTLE + 25 + (f >> 1) * 4), n + 1); n++;
        }
    }
    if (!n) VDP_setSpriteFull(n++, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
    VDP_setSpriteLink(n - 1, 0);
    VDP_updateSprites(n, DMA_QUEUE);
}

static bool castle_step(bool rise)
{
    if (wbusy != (rise ? 0xfe : 0xfd)) {
        wbusy = rise ? 0xfe : 0xfd;
        castle_y = rise ? 0x8b00 : 0x6400;
        castle_t = 0;
        memcpy(cloud, cloud_init, sizeof(cloud));
        SYS_disableInts();
        VDP_loadTileData(world_castle_tiles, T_CASTLE, WORLD_CASTLE_NTILES, DMA);
        SYS_enableInts();
        air_park_ok = FALSE;
        memcpy(&pal_cur[PAL2 * 16], world_castle_pal, 32);
        pal_changed();
    }
    castle_t++;
    for (u16 k = 0; k < 6; k++) {
        u16 c = cloud[k][3] + cloud[k][4];
        cloud[k][3] = c;
        if (c > 0xff) { cloud[k][2] = (cloud[k][2] + 1) & 3; cloud[k][5] = world_sine3[castle_t] & 1; }
    }
    bool done;
    if (rise) { castle_y -= 0x20; done = castle_y < 0x6400; }
    else { castle_y += 0x20; done = castle_y >= 0x8c00; }
    castle_draw(!done || rise);
    if (done) wbusy = 0;
    return !done;
}

static u8 wscript_step(void)
{
    for (;;) {
        u8 op = wbusy ? wbusy : ff6_event[wpc++];
        switch (op) {
        case 0xd1: leader_hidden = TRUE; castle_draw(FALSE); break;
        case 0xb0 ... 0xbf: {
            u8 k = (op & 7) + 1;
            bool any = op < 0xb8, jump = !any;
            for (u8 i = 0; i < k; i++, wpc += 2) {
                u16 w = ff6_event[wpc] | ff6_event[wpc + 1] << 8;
                bool ok = switch_on(w & 0x7fff) == ((w & 0x8000) != 0);
                if (any) jump |= ok; else jump &= ok;
            }
            if (jump) wpc = ff6_event[wpc] | ff6_event[wpc + 1] << 8 | (u32)ff6_event[wpc + 2] << 16;
            else wpc += 3;
            break;
        }
        case 0xd9: if (brightness) fade_out(0x10); break;
        case 0xda: case 0xdb: case 0xdc: case 0xdd: world_mm_hide = 1; break;
        case 0xde: case 0xdf: world_mm_hide = 0; break;
        case 0xc0: case 0xc1: case 0xc2: case 0xc3: case 0xc4:
            wspeed = 4 << (op - 0xc0);
            break;
        case 0xc5: case 0xc6: case 0xc7:
            airship_xy[0] = ff6_event[wpc]; airship_xy[1] = ff6_event[wpc + 1];
            wpc += 2;
            break;
        case 0xc8: case 0xc9:
            switch_set(ff6_event[wpc] | ff6_event[wpc + 1] << 8, op == 0xc8);
            wpc += 2;
            break;
        case 0xa0: case 0xa1: case 0xa2: case 0xa3: case 0xa4: case 0xa5: case 0xa6: case 0xa7: case 0xa8: case 0xa9:
        case 0xaa: case 0xab: {
            static const s8 sx[12] = { 1, 1, -1, -1, 1, 2, 2, 1, -1, -2, -2, -1 };
            static const s8 sy[12] = { -1, 1, 1, -1, -2, -1, 1, 2, 2, 1, -1, -2 };
            if (!wbusy) { wbusy = op; wstep_t = divu_hw(256, wspeed); }
            s16 fx = wsub_x + sx[op - 0xa0] * wspeed, fy = wsub_y + sy[op - 0xa0] * wspeed;
            wx = (wx + (fx >> 4)) & 4095; wsub_x = fx & 15;
            wy = (wy + (fy >> 4)) & 4095; wsub_y = fy & 15;
            if (!--wstep_t) wbusy = 0;
            return W_NONE;
        }
        case 0x80: case 0x81: case 0x82: case 0x83: case 0x84: case 0x85: case 0x86: case 0x87:
        case 0x88: case 0x89: case 0x8a: case 0x8b: case 0x8c: case 0x8d: case 0x8e: case 0x8f:
        case 0x90: case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97:
        case 0x98: case 0x99: case 0x9a: case 0x9b: case 0x9c: case 0x9d: case 0x9e: case 0x9f: {
            static const s8 dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
            u8 d = op & 3;
            if (!wbusy) { wbusy = op; wsteps = ((op >> 2) & 7) + 1; wstep_t = divu_hw(256, wspeed); }
            wfacing = d;
            s16 fx = wsub_x + dx[d] * wspeed, fy = wsub_y + dy[d] * wspeed;
            wx = (wx + (fx >> 4)) & 4095; wsub_x = fx & 15;
            wy = (wy + (fy >> 4)) & 4095; wsub_y = fy & 15;
            if (!--wstep_t) {
                if (--wsteps) wstep_t = divu_hw(256, wspeed);
                else wbusy = 0;
            }
            return W_NONE;
        }
        case 0xfc:
            if (!wship) {
                wship = TRUE; wship_f = wship_c = 0;
                SYS_disableInts();
                VDP_loadTileData(world_ship_tiles, T_CASTLE, 32, DMA);
                SYS_enableInts();
                air_park_ok = FALSE;
                memcpy(&pal_cur[PAL2 * 16], world_ship_pal, 32);
                pal_changed();
            }
            break;
        case 0xe0:
            if (!wbusy) { wbusy = 0xe0; wpause_n = ff6_event[wpc++]; wpause_t = 0x0f; }
            if (--wpause_t) return W_NONE;
            if (--wpause_n) { wpause_t = 4; return W_NONE; }
            wbusy = 0;
            return W_NONE;
        case 0xfd: case 0xfe:
            castle_step(op == 0xfe);
            return W_NONE;
        case 0xd2: case 0xd3: {
            u16 w = ff6_event[wpc] | ff6_event[wpc + 1] << 8;
            if (w & 0x200) parent = (struct parent_map) { 0, wx >> 4, wy >> 4, wfacing };
            next_map = w;
            next_x = ff6_event[wpc + 2];
            next_y = ff6_event[wpc + 3];
            next_facing = (w >> 12) & 3;
            next_title = (w & 0x800) != 0;
            next_z = (w & 0x400) ? 1 : 2;
            map_flags = ff6_event[wpc + 4] | (op == 0xd3 ? 0x40 : 0);
            ev.pc = wpc + 5;
            wscript_on = FALSE;
            return W_MAP;
        }
        default:
            if (op != 0xff) KLog_U2("world script: command not ported ", op, " at ", wpc - 1);
            wscript_on = FALSE;
            ev.pc = NO_EVENT;
            return W_NONE;
        }
    }
}

static void chocobo_off(void)
{
    Obj *p = player();
    u8 ride_facing = p->facing;
    s16 jx = 104, jy = 88, jv = -3;
    sound_sfx(0xd9);
    if (tile_prop(0, 0) & 0x2000) switch_set(0x1bb, TRUE);
    wveh = 0;
    for (u16 t = 0; ; t++) {
        if (t == 0x30) fade_out(0x10);
        if (jy < 104) { jy += jv; jv++; jx--; }
        u8 pose = t < 9 ? 0x0f : t < 16 ? 0x09 : 0x01;
        p->facing = DIR_DOWN;
        u16 n = obj_put_at(p, pose, jx, jy + 1, 0, 0, 0, FALSE);
        p->facing = ride_facing;
        n = obj_put_world_choco(p, 120, 120, n, 0);
        VDP_setSpriteLink(n - 1, 0);
        VDP_updateSprites(n, DMA_QUEUE);
        game_frame++;
        sfx_update();
        screen_update();
        SYS_doVBlankProcess();
        if (t > 0x30 && !fade_state) break;
    }
    wfacing = 2;
    obj_world_choco(FALSE);
    world_load();
}

#include "vehicle.h"
extern const u16 field_spr_pal[32];
VState flight_vs;
static VScript flight_sc;
static u8 esp_f, esp_c;
static s16 flight_b;
static s32 fl_dx;
#define FL_OFF0 18
#define FL_NOFF 24
#define FL_BUF(k) ((u16 *)(arena + 0x1400 + (k) * FL_NOFF * 32))
#define FL_HS ((s16 *)(arena + 0x1400 + 2 * FL_NOFF * 32))
_Static_assert(0x1400 + 2 * FL_NOFF * 32 + 224 * 2 <= 0x1400 + 65 * 32, "the flight's tables: inside MM_BUF");
__attribute__((used, externally_visible)) const u16 *volatile flight_cur, *volatile flight_nxt;
void flight_hint(void);
__asm__(
    ".globl flight_hint\n"
    "flight_hint:\n\t"
    "movem.l %d0-%d1/%a0-%a1,-(%sp)\n\t"
    "moveq #0,%d0\n\t"
    "move.b 0xC00008,%d0\n\t"
    "cmp.b #223,%d0\n\t"
    "bcc.s 1f\n\t"
    "lea world_tilt_reg,%a0\n\t"
    "move.w #0x8A00,%d1\n\t"
    "move.b (%a0,%d0.w),%d1\n\t"
    "move.w %d1,0xC00004\n\t"
    "lea world_tilt_off+1,%a0\n\t"
    "move.b (%a0,%d0.w),%d0\n"
    "2:\n\t"
    "ext.w %d0\n\t"
    "add.w #" TS(FL_OFF0) ",%d0\n\t"
    "lsl.w #5,%d0\n\t"
    "move.l flight_cur,%a0\n\t"
    "add.w %d0,%a0\n\t"
    "lea 0xC00004,%a1\n\t"
    "move.w #0x8F04,(%a1)\n\t"
    "move.l #0x40020010,(%a1)\n\t"
    "subq.l #4,%a1\n\t"
    "move.l (%a0)+,(%a1)\n\tmove.l (%a0)+,(%a1)\n\tmove.l (%a0)+,(%a1)\n\tmove.l (%a0)+,(%a1)\n\t"
    "move.l (%a0)+,(%a1)\n\tmove.l (%a0)+,(%a1)\n\tmove.l (%a0)+,(%a1)\n\tmove.l (%a0)+,(%a1)\n\t"
    "move.w #0x8F02,0xC00004\n\t"
    "movem.l (%sp)+,%d0-%d1/%a0-%a1\n\t"
    "rte\n"
    "1:\n\t"
    "move.w #0x8A00+" TS(TILT_FIRST) ",0xC00004\n\t"
    "move.l flight_nxt,flight_cur\n\t"
    "move.b world_tilt_off,%d0\n\t"
    "bra.s 2b");

static void flight_tables(void)
{
    s16 b = flight_b;
    s16 dv[16];
    for (u16 c = 0; c < 16; c++)
        dv[c] = (s16)(((s32)b * (s16)(c * 16 + 8 - 128) * 273 + 0x8000) >> 16);
    u16 *p = FL_BUF(flight_cur == FL_BUF(0) ? 1 : 0);
    u16 base = world_tilt_base_n;
    for (s16 o = -FL_OFF0; o < FL_NOFF - FL_OFF0; o++)
        for (u16 c = 0; c < 16; c++) *p++ = (base + o + dv[c]) & 0x3ff;
    flight_nxt = p - FL_NOFF * 16;
    s32 step = (s32)b * 273, acc = -step * 120 + 0x8000;
    u16 h = -(wcam_x & 511);
    s16 *q = FL_HS;
    for (u16 y = 0; y < 224; y++, acc += step) *q++ = h + (s16)(acc >> 16);
    VDP_setHorizontalScrollLine(BG_B, 0, FL_HS, 224, DMA_QUEUE);
}

static void flight_draw_step(void)
{
    u8 per = ((u8)(12 - (flight_vs.speed >> 8)) >> 1) + 1;
    if (--esp_c == 0) { esp_f--; esp_c = per; }
}
static void air_draw(void);
static void flight_draw(void)
{
    if (fl_air) { air_draw(); return; }
    const VState *s = &flight_vs;
    u16 d = s->h >> 8;
    u8 f;
    bool flip;
    static const u8 sector_frame[8] = { 0, 2, 6, 8, 4, 8, 6, 2 };
    u8 sec = (u8)divu_hw(d + 22, 45) & 7;
    if (sec == 0) {
        f = s->rate >= 0xaa ? 2 : s->rate < -0xaa ? 4 : 0;
        f += esp_f & 1;
        flip = f >= 4;
        if (flip) f -= 2;
    } else {
        f = sector_frame[sec] + (esp_f & 1);
        flip = sec >= 5;
    }
    if (veh_hide) { VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0); VDP_updateSprites(1, DMA_QUEUE); return; }
    u8 t = f * 6;
    s16 y = 128 - (s16)(((s->alt >> 8) * 0x51) >> 8) - 12 + 1;
    VDP_setSpriteFull(0, 128 - 8, y, SPRITE_SIZE(2, 3),
                      TILE_ATTR_FULL(world_esper_gpal == 3 ? PAL3 : PAL2, 1, 0, flip, T_CASTLE + t), 0);
    VDP_updateSprites(1, DMA_QUEUE);
}

#define V_LAND 10
#define AIR_SX 120
#define AIR_SY 120
#define AIR_DX (AIR_SX - 0x80)
#define AIR_DY (AIR_SY - 8 - 0xc8)
static bool fl_free;
static bool fl_vev;
static u8 air_ca;
static u8 air_land;
static s16 air_y;
static u16 air_v;
u8 air_flags;
static u16 air_ret_h, air_ret_alt;
static u16 air_rv;
#define AIR_RV_MAX 0x400

typedef struct { u8 f, dur, c, y; s16 v; u16 x; } Puff;
typedef struct {
    Puff p[5];
    u8 ef[5], ex[5], ey[5];
    u8 sx, sy, sf;
    u8 t, base;
    s8 jx, jy;
    u16 k, y16;
} Smoke;
#define SMOKE ((Smoke *)(arena + 0x1c40))
_Static_assert(0x1c40 + sizeof(Smoke) <= 0x1e00, "the smoke's state: in the arena past the flight's tables");
#define PAGE11_CODE __attribute__((noinline, section(".page11.world")))
static void PAGE11_CODE air_smoke(void)
{
    Smoke *m = SMOKE;
    if (veh_smoke == 1) {
        veh_smoke = 2;
        memset(m, 0, sizeof(*m));
        esp_c = 0x0a;
        m->t = 2;
        m->y16 = 0x5900;
        SYS_disableInts();
        VDP_loadTileData(air_smoke_tiles, T_AIR_SMOKE, 16, DMA);
        SYS_enableInts();
        memcpy(&pal_cur[PAL2 * 16], air_smoke_pal, 32);
        pal_changed();
    }
    if (--m->t == 0) {
        m->y16 += 0x20;
        u8 j = air_smoke_j[m->k & (AIR_SMOKE_N - 1)];
        m->k++;
        m->jx = (j & 3) - 1; m->jy = ((j >> 2) & 3) - 1;
        m->t = 3;
    }
    if (--esp_c == 0) { esp_f--; esp_c = 8; }
    m->sf = (esp_f & 1) + 1;
    m->sx = 0x80 + m->jx;
    m->sy = m->jy + (m->y16 >> 8);
    for (u8 i = 0, s = m->base; i < 5; i++, s = s == 4 ? 0 : s + 1) {
        Puff *p = &m->p[s];
        if (p->f && --p->c == 0) {
            if (++p->f >= 0x5f) p->f = 0;
            p->c = p->dur;
        }
        m->ef[i] = p->f;
        p->y += 3;
        m->ey[i] = p->y;
        p->x += p->v;
        m->ex[i] = p->x >> 8;
    }
    m->base = m->base == 4 ? 0 : m->base + 1;
    u8 s = m->base >= 2 ? m->base - 2 : 4;
    Puff *p = &m->p[s];
    u8 j = air_smoke_j[m->k & (AIR_SMOKE_N - 1)];
    if (!p->f && (j & 0x10)) {
        p->f = 0x5b;
        p->dur = p->c = ((j >> 5) & 3) + 1;
        p->v = air_smoke_v[m->k & (AIR_SMOKE_N - 1)];
        p->x = 0x8400;
        p->y = m->sy;
    }
}
static void air_step(void)
{
    if (veh_smoke) { u8 pg = bank7_page; bank7_set(11); air_smoke(); bank7_set(pg); return; }
    u8 per = ((u8)(8 - (flight_vs.speed >> 8)) >> 1) + 1;
    if (--esp_c == 0) { esp_f--; esp_c = per; }
}
static s16 air_ay(s16 Y) { return AIR_SY - 8 + 1 + 7 - ((0xc8 - Y) >> 1); }
extern const u8 trench_sin[91];
static u16 mm_flight(u16 n)
{
    if (mm_mode == 2 || world_mm_hide) return n;
    u16 h = (u16)(flight_vs.h >> 8);
    u16 x = h >= 180 ? h - 180 : h;
    u8 sn = trench_sin[x <= 90 ? x : 180 - x] >> 6, cs = trench_sin[x <= 90 ? 90 - x : x - 90] >> 6;
    s16 px = 0xaf + (wx >> 6), py = 0x9b + (wy >> 6);
    if (h < 90) { px = px - sn + 1; py = py - cs + 1; }
    else if (h < 180) { px = px - sn + 1; py = py + cs + 1; }
    else if (h < 270) { px = px + sn + 1; py = py + cs + 1; }
    else { px = px + sn + 1; py = py - cs + 1; }
    VDP_setSpriteFull(n, px, py + 1, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(PAL3, 1, 0, 0, T_AIR_DIR), n + 1);
    return mm_map(n + 1, FALSE);
}
static void air_draw(void)
{
    const VState *s = &flight_vs;
    u16 n = air_ca != 8 ? mm_flight(0) : 0;
    if (veh_hide && !veh_smoke) goto done;
    if (veh_smoke) {
        const Smoke *m = SMOKE;
        for (u8 i = 0; i < 5; i++) {
            if (!m->ef[i]) continue;
            VDP_setSpriteFull(n, m->ex[i] - 8 + AIR_DX, air_ay(m->ey[i]) - 7 - 8 + 1, SPRITE_SIZE(2, 2),
                              TILE_ATTR_FULL(PAL2, 1, 0, 0, T_AIR_SMOKE + (m->ef[i] - 0x5b) * 4), n + 1);
            n++;
        }
        n = air_side_at(n, m->sx + AIR_DX - 11, air_ay(m->sy), T_AIR + (m->sf - 1) * 15, PAL2,
                        (s->h >> 8) > 180);
        goto shadow;
    }
    s16 ay = air_ay(0x80 - (s16)(((s->alt >> 8) * 0x51) >> 8));
    u8 f = esp_f & 1;
    if (air_ca == 8) {
        f = air_ph;
        ay += 0x80 - air_y;
        if (ay > AIR_SY - 8) ay = AIR_SY - 8;
    }
    u8 sec = (u8)divu_hw((s->h >> 8) + 22, 45) & 7;
    if (sec == 2 || sec == 6) {
        n = air_side_at(n, AIR_SX - 11, ay, T_AIR + f * 15, PAL2, sec == 6);
    } else if (sec == 3 || sec == 5) {
        VDP_setSpriteFull(n, AIR_SX - 16, ay - 22 + 1, SPRITE_SIZE(4, 4),
                          TILE_ATTR_FULL(PAL2, 1, 0, sec == 3, T_AIR_SE + f * 16), n + 1);
        n++;
    } else {
        static const u8 sec_fr[8] = { 0, 2, 0, 0, 6, 0, 0, 4 };
        VDP_setSpriteFull(n, AIR_SX - 12, ay - 7 - 16 + 1, SPRITE_SIZE(3, 4),
                          TILE_ATTR_FULL(PAL2, 1, 0, 0, T_AIR_FR8 + (sec_fr[sec] + f) * 12), n + 1);
        n++;
    }
shadow:;
    u16 prop = world_tile_prop[world_at((u8)(s->x >> 12), (u8)(s->y >> 12))];
    s16 st = 0x28 + ((((s->alt >> 8) * 0x10) >> 8) & 0xfe) - ((prop & 0x0c) >> 1);
    if (st < 0x24) st = 0x24;
    u16 a = T_AIR_SHADOW + ((st - 0x24) >> 1) * 4;
    VDP_setSpriteFull(n, 0x74 + AIR_DX, 0xc8 + AIR_DY + 1, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL2, 1, 0, 0, a), n + 1);
    VDP_setSpriteFull(n + 1, 0x7c + AIR_DX, 0xc8 + AIR_DY + 1, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL2, 1, 0, 1, a), n + 2);
    n += 2;
done:
    if (!n) VDP_setSpriteFull(n++, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
    VDP_setSpriteLink(n - 1, 0);
    VDP_updateSprites(n, DMA_QUEUE);
}

static u8 air_input(void)
{
    VState *s = &flight_vs;
    static const s16 dir_h[16] = { -1, 0, 180, -1, 90, 45, 135, 90, 270, 315, 225, 270, -1, 0, 180, -1 };
    s16 want = dir_h[pad & 15];
    s8 turn = 0;
    if (want >= 0) {
        s32 d = (s32)want * 256 - s->h;
        if (d > 180 * 256) d -= 360 * 256;
        if (d <= -180 * 256) d += 360 * 256;
        s32 ad = d < 0 ? -d : d;
        s16 v = d < 0 ? -s->rate : s->rate;
        s32 run = v > 0 ? (s32)(mulu_hw(v, v + 0x10) >> 5) : 0;
        if (ad <= 0x100 && v <= 0x40 && v >= -0x40) { s->h = (s32)want * 256; s->rate = 0; }
        else if (v < 0 || ad > run + v) turn = d < 0 ? -1 : 1;
    }
    if (turn > 0) { s->rate += 0x20; if (s->rate > 0x200) s->rate = 0x200; }
    else if (turn < 0) { s->rate -= 0x20; if (s->rate < -0x200) s->rate = -0x200; }
    else if (s->rate > 0) s->rate -= 0x10;
    else if (s->rate < 0) s->rate += 0x10;
    bool fwd = (pad & (BUTTON_A | BUTTON_B)) == BUTTON_B, back = (pad & (BUTTON_A | BUTTON_B)) == BUTTON_A;
    if (fwd && !air_rv) { if (s->speed + 0x40 <= 0x800) s->speed += 0x40; }
    else s->speed = s->speed > 0x80 ? s->speed - 0x80 : 0;
    if (back && !s->speed) { if (air_rv + 0x40 <= AIR_RV_MAX) air_rv += 0x40; }
    else air_rv = air_rv > 0x80 ? air_rv - 0x80 : 0;
    if (pad & BUTTON_Y) { if (s->altr + 0x20 <= 0x200) s->altr += 0x20; }
    else if (pad & BUTTON_Z) { if (s->altr - 0x20 >= -0x200) s->altr -= 0x20; }
    else if (s->altr < 0) s->altr += 0x10;
    else if (s->altr >= 0x10) s->altr -= 0x10;
    if (pad_pressed & BUTTON_C) {
        u8 tx = s->x >> 12, ty = s->y >> 12;
        u16 lp = world_tile_prop[world_at(tx, ty)];
        if (lp & 0x02) return 0;
        if (lp & 0x2000) switch_set(0x1bb, TRUE);
        s->rate = 0; s->speed = 0; s->altr = 0; air_rv = 0;
        airship_xy[0] = tx; airship_xy[1] = ty;
        air_land = 3;
        return 1;
    }
    if (pad_pressed & BUTTON_START) {
        mm_mode = mm_mode < 2 ? mm_mode + 1 : 0;
        if (mm_mode < 2) mm_load(DMA_QUEUE);
    }
    if ((pad_pressed & BUTTON_X) || ((pad & (BUTTON_A | BUTTON_B)) == (BUTTON_A | BUTTON_B) &&
                                     (pad_pressed & (BUTTON_A | BUTTON_B)))) return 2;
    return 0;
}

static u8 air_update(void)
{
    VState *s = &flight_vs;
    if (air_ca == 1 && !air_land && air_input() == 2) {
        air_ret_alt = s->alt;
        air_ret_h = (u16)(s->h >> 8) | 0x8000;
        flight_sc = (VScript) { .pc = 0x0068 };
        fl_free = FALSE; fl_vev = TRUE;
    }
    veh_move(s, 0);
    if (air_rv) {
        VState b = *s;
        b.rate = 0; b.altr = 0; b.speed = air_rv; b.flags |= 0x20;
        b.md = (u16)(s->h >> 8) + 180;
        if (b.md >= 360) b.md -= 360;
        veh_move(&b, 0);
        s->x = b.x; s->y = b.y;
    }
    if (air_land & 1) {
        if ((s32)s->alt + s->altr < 0) { s->altr = 0; air_land = 4; return V_LAND; }
        if (s->altr - 0x20 >= -0x200) s->altr -= 0x20;
    }
    return V_NONE;
}

static void air_frame(void)
{
    game_frame++;
    sfx_update();
    screen_update();
    SYS_doVBlankProcess();
}

static void air_landing(void)
{
    air_ca = 8; air_y = 0x80; air_v = 0x100; air_t = 1;
    for (u16 k = 1; ; k++) {
        if (--air_t == 0) { air_ph ^= 1; air_t = 5; }
        u8 v = air_v >> 8;
        air_v += 0x20;
        air_y -= v;
        if (air_y < -8) air_y = -8;
        air_draw();
        if (k == 16) fade_out(0x10);
        air_frame();
        if (k > 16 && !fade_state) break;
    }
    air_ca = 1;
}

static void flight_run(u8 tx, u8 ty, bool board)
{
    extern void mosaic_off(void);
    mosaic_off();
    memset(&flight_vs, 0, sizeof(flight_vs));
    flight_vs.x = (s32)tx * 16 << 8;
    flight_vs.y = (s32)ty * 16 << 8;
    flight_sc = (VScript) { .pc = board ? 0 : ev.pc };
    veh_esper = veh_fade = veh_hide = veh_smoke = 0;
    esp_f = 1; esp_c = 8;
    flight_b = 0; fl_dx = 0;
    fl_free = board; fl_vev = FALSE;
    fl_air = board || ff6_event[flight_sc.pc] != 0xfd;
    air_land = 0; air_ca = 1; air_rv = 0;
    if (fl_air) { esp_c = 1; switch_set(0x1bb, FALSE); }
    air_flags &= ~0x10;
    if (air_ret_h & 0x8000) {
        flight_vs.h = (s32)(air_ret_h & 0x7fff) << 8;
        flight_vs.alt = air_ret_alt;
        air_ret_h = 0;
    }
    u8 r = V_NONE;
    bool cut = FALSE;
    if (!board) {
        u32 pc = flight_sc.pc;
        if (ff6_event[pc] == 0xc7) pc += 3;
        if (ff6_event[pc] == 0xfe) {
            cut = TRUE;
            r = veh_update(&flight_sc, &flight_vs, TRUE);
            if (r == V_NONE) SYS_die("world_flight: a cut scene's script went on flying");
            goto done;
        }
    }
    wx = tx * 16; wy = ty * 16;
    wfacing = 0;
    wveh = 0; world_vehicle_next = 0;
    wship = FALSE;
    wair = fl_air; wfl_load = TRUE;
    world_load();
    wair = wfl_load = FALSE;
    wflight = TRUE;
    on_world = TRUE;
    if (fl_air) {
        static const u32 dir_px[8] = { 0x20000000 };
        SYS_disableInts();
        VDP_loadTileData(air_side_tiles, T_AIR, 30, DMA);
        VDP_loadTileData(air_dir_tiles, T_AIR_FR8, 8 * 12, DMA);
        VDP_loadTileData(air_se_tiles, T_AIR_SE, 2 * 16, DMA);
        VDP_loadTileData(air_shadow_tiles, T_AIR_SHADOW, 24, DMA);
        VDP_loadTileData(dir_px, T_AIR_DIR, 1, DMA);
        SYS_enableInts();
        air_park_ok = FALSE;
        memcpy(&pal_cur[PAL2 * 16], air_side_pal, 32);
    } else {
        VDP_loadTileData(world_esper_tiles, T_CASTLE, 60, DMA);
        memcpy(&pal_cur[PAL2 * 16], field_spr_pal, 32);
        memcpy(&pal_cur[PAL3 * 16 + 1], field_spr_pal + 17, 10 * 2);
    }
    pal_reload();
    if (!fl_air) {
    SYS_disableInts();
    flight_cur = FL_BUF(1);
    flight_tables();
    flight_cur = flight_nxt;
    flight_tables();
    VDP_setScrollingMode(HSCROLL_LINE, VSCROLL_COLUMN);
    VDP_setReg(0, VDP_getReg(0) | 0x20);
    SYS_setHIntCallback(flight_hint);
    SYS_enableInts();
    }
    u32 vt = vtimer;
    for (;;) {
        u16 p = JOY_readJoypad(JOY_1);
        pad_pressed = p & ~pad;
        pad = p;
        u16 n = vtimer - vt;
        vt += n;
        if (n == 0) n = 1;
        if (n > 16) n = 16;
        while (n--) {
            s32 ox = flight_vs.x;
            if (!fl_free) {
                r = veh_update(&flight_sc, &flight_vs, TRUE);
                if (r == V_END) { fl_free = TRUE; r = V_NONE; }
            } else r = air_update();
            pad_pressed = 0;
            fl_dx = ((flight_vs.x - ox + 0x80000) & 0xFFFFF) - 0x80000;
            if (r != V_NONE) break;
            if (veh_fade) { veh_fade = 0; fade_out(0x10); }
            if (!fl_air) flight_draw_step();
            else air_step();
            if (n) screen_update();
        }
        if (r != V_NONE && r != V_LAND) break;
        wx = flight_vs.x >> 8; wy = flight_vs.y >> 8;
        flight_b = divs_hw(-fl_dx, 68);
        if (flight_vs.flags & 0x20) flight_b = 0;
        if (flight_b > 30) flight_b = 30;
        if (flight_b < -30) flight_b = -30;
        camera(FALSE);
        if (!fl_air) flight_tables();
        if (r == V_LAND) { air_landing(); break; }
        flight_draw();
        if (fl_air) water_roll();
        game_frame++;
        sfx_update();
        screen_update();
        SYS_doVBlankProcess();
    }
done:
    if (r == V_MAP) {
        u32 pc = flight_sc.pc;
        u16 w = ff6_event[pc] | ff6_event[pc + 1] << 8;
        if (w & 0x200)
            parent = (struct parent_map) { 0, (u8)(flight_vs.x >> 12), (u8)(flight_vs.y >> 12), parent.facing };
        next_map = w;
        next_x = ff6_event[pc + 2];
        next_y = ff6_event[pc + 3];
        next_facing = (w >> 12) & 3;
        next_title = (w & 0x800) != 0;
        next_z = (w & 0x400) ? 1 : 2;
        map_flags = ff6_event[pc + 4] | (ff6_event[pc - 1] == 0xd3 ? 0x40 : 0);
        ev.pc = fl_vev ? NO_EVENT : pc + 5;
    } else if (r == V_LAND) {
        next_map = 0;
        next_x = airship_xy[0];
        next_y = airship_xy[1];
        next_facing = 2;
        next_title = FALSE;
        next_z = 1;
        map_flags = 0;
        ev.pc = NO_EVENT;
        air_flags |= 0x10;
    } else ev.pc = NO_EVENT;
    if (cut) {
        map_load_pending = TRUE;
        return;
    }
    if (brightness) fade_out(0x10);
    while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
    on_world = FALSE;
    wflight = FALSE;
    fl_air = FALSE;
    tilt_stop();
    VDP_setReg(0, VDP_getReg(0) & ~0x20);
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    VDP_setHorizontalScrollVSync(BG_B, 0);
    VDP_setVerticalScrollVSync(BG_B, 0);
    VDP_resetSprites();
    VDP_updateSprites(1, DMA);
    map_load_pending = TRUE;
}
void world_flight(u8 tx, u8 ty) { u8 pg = bank7_page; bank7_set(11); flight_run(tx, ty, FALSE); bank7_set(pg); }

__attribute__((used, externally_visible)) const u16 *volatile crash_cur, *volatile crash_nxt;
void crash_hint(void);
__asm__(
    ".globl crash_hint\n"
    "crash_hint:\n\t"
    "movem.l %d0/%a0,-(%sp)\n\t"
    "moveq #0,%d0\n\t"
    "move.b 0xC00008,%d0\n\t"
    "cmp.b #223,%d0\n\t"
    "bcc.s 1f\n\t"
    "addq.w #1,%d0\n"
    "2:\n\t"
    "add.w %d0,%d0\n\t"
    "move.l crash_cur,%a0\n\t"
    "move.l #0x40020010,0xC00004\n\t"
    "move.w (%a0,%d0.w),0xC00000\n\t"
    "movem.l (%sp)+,%d0/%a0\n\t"
    "rte\n"
    "1:\n\t"
    "move.l crash_nxt,crash_cur\n\t"
    "moveq #0,%d0\n\t"
    "bra.s 2b");
#define CRASH_TBL(k) ((u16 *)(arena + 0x1400 + (k) * 224 * 2))
#define CRASH_K ((u16 *)(arena + 0x1400 + 2 * 224 * 2))
static void PAGE11_CODE air_crash_p11(void)
{
    VState *s = &flight_vs;
    u16 b660 = 0x8000, b664 = 0, b666 = 0, b66a = 0x0100, b66c = 0x0f00;
    VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
    VDP_updateSprites(1, DMA_QUEUE);
    s->rate = 0; s->altr = 0; s->flags = 0;
    fade_state = 0;
    brightness = 0;
    pal_changed();
    u8 buf = 0;
    SYS_disableInts();
    VDP_setHInterrupt(FALSE);
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    for (u16 l = 0; l < 224; l++) CRASH_TBL(0)[l] = CRASH_TBL(1)[l] = 0;
    crash_cur = crash_nxt = CRASH_TBL(0);
    SYS_setHIntCallback(crash_hint);
    VDP_setHIntCounter(0);
    VDP_setHInterrupt(TRUE);
    SYS_enableInts();
    u16 *kt = CRASH_K;
    for (u16 l = 0; l < 224; l++) kt[l] = divu_hw((u32)(256 - l) << 8, (0x5000 + l * 0xc7) >> 8);
    bool first = TRUE, end = FALSE;
    u32 vt = vtimer;
    while (!end) {
        u16 n = vtimer - vt;
        vt += n;
        if (n == 0 || first) n = 1;
        if (n > 8) n = 8;
        while (n--) {
            s->speed = 0x380;
            u16 z = b660 - 0x42;
            if (z < 0x300) b66c = 0;
            else b660 = z;
            if (b666 & 1) s->h = (s32)(b664 + 1 >= 360 ? b664 + 1 - 360 : b664 + 1) << 8;
            else {
                u8 r = air_crash_r[(b666 >> 1) < AIR_CRASH_N ? b666 >> 1 : AIR_CRASH_N - 1];
                s16 h = (s16)b664 + (r == 3 ? 2 : r) - 1;
                if (h < 0) h += 360;
                if (h >= 360) h -= 360;
                b664 = h;
                s->h = (s32)h << 8;
            }
            b666++;
            veh_move(s, 0);
            if (b66a != b66c) b66a = b66a > b66c ? b66a - 0x40 : b66a + 0x40;
            game_frame++;
            if (!(b66a >> 8)) { end = TRUE; break; }
        }
        u16 x0 = s->x >> 8, y0 = s->y >> 8;
        wx = (x0 - 8) & 4095;
        wy = (((y0 >> 4) - 14) * 16 + 120) & 4095;
        camera(first);
        first = FALSE;
        VDP_setHorizontalScrollVSync(BG_B, -(wcam_x & 511));
        u16 top = (u16)(cam_my * 16);
        u16 *v = CRASH_TBL(buf);
        for (u16 l = 0; l < 224; l++) {
            s16 ty = (s16)y0 - (s16)(mulu_hw(b660, kt[l]) >> 16);
            s16 rel = (s16)((ty - top) & 4095);
            if (rel >= 2048) rel -= 4096;
            if (rel < 0) rel = 0;
            if (rel > 255) rel = 255;
            v[l] = (u16)(top + rel - l) & 0x3ff;
        }
        crash_nxt = v;
        buf ^= 1;
        water_roll();
        brightness = (b66a >> 8) << 4;
        pal_changed();
        sfx_update();
        screen_update();
        SYS_doVBlankProcess();
    }
    SYS_disableInts();
    VDP_setHInterrupt(FALSE);
    SYS_setHIntCallback(NULL);
    SYS_enableInts();
    tilt_start();
}
void air_crash(void) { u8 pg = bank7_page; bank7_set(11); air_crash_p11(); bank7_set(pg); }

static void air_liftoff(void)
{
    air_y = 0x78; air_v = 0x100; air_t = 1; air_k = 0x0a; air_ph = 0; air_wind = FALSE;
    for (;;) {
        if (--air_t == 0) { air_ph ^= 1; if (air_k >= 2) air_k--; air_t = air_k; }
        if (air_k < 2) {
            u8 v = air_v >> 8;
            air_v += 0x20;
            air_y -= v;
            if (air_y < -8) air_y = -8;
        }
        if (air_v == 0x3c0) fade_out(0x10);
        u16 n = air_park_at(0, 0x75, air_y);
        if (!n) VDP_setSpriteFull(n++, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
        VDP_setSpriteLink(n - 1, 0);
        VDP_updateSprites(n, DMA_QUEUE);
        water_roll();
        air_frame();
        if (air_v > 0x3c0 && !fade_state) break;
    }
    air_ph = 0;
}

static void air_landed(void)
{
    air_t = 1; air_k = 0; air_ph = 0;
    air_wind = TRUE;
}

volatile u8 dbg_ride DBG_RAM;

static void world_loop(u8 tx, u8 ty, u8 facing);
void world_run(u8 tx, u8 ty, u8 facing) { u8 pg = bank7_page; bank7_set(11); world_loop(tx, ty, facing); bank7_set(pg); }
static void world_loop(u8 tx, u8 ty, u8 facing)
{
    extern void mosaic_off(void);
    extern void get_top_char(void);
    mosaic_off();
    wx = tx * 16; wy = ty * 16;
    wfacing = facing & 3;
    wveh = world_vehicle_next == 2 ? 2 : 0;
    world_vehicle_next = 0;
    world_load();
    on_world = TRUE;
    if (air_flags & 0x10) { air_flags &= ~0x10; air_landed(); }
    wscript_on = event_running();
    if (wscript_on) { wpc = ev.pc; wbusy = 0; }
    wspeed = 0x10; wsub_x = wsub_y = 0;
    leader_hidden = FALSE;
    wship = FALSE;
    u8 m;
    for (;;) {
        u16 p = JOY_readJoypad(JOY_1);
        pad_pressed = p & ~pad;
        pad = p;
        if (!wscript_on && !fade_state && (pad_pressed & BUTTON_START)) {
            mm_mode = mm_mode < 2 ? mm_mode + 1 : 0;
            if (mm_mode < 2) mm_load(DMA_QUEUE);
        }
        m = wscript_on ? wscript_step() : fade_state ? W_NONE : move();
        if (m == W_MAP) break;
        if (m == W_AIR) { air_liftoff(); break; }
        if (m == W_BATTLE && !world_battle()) break;
        if (m == W_MENU) {
            sfx_menu(SFX_CONFIRM);
            fade_out(0x10);
            while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
            tilt_stop();
            menu_open_black();
            pop_char_flags();
            get_top_char();
            obj_sort();
            world_load();
            if (menu_tent) {
                menu_tent = FALSE;
                wscript_on = TRUE; wpc = 0x004f; wbusy = 0;
            }
        }
        camera(FALSE);
        if (DBGV(dbg_ride)) { dbg_ride = 0; wveh = 2; obj_world_choco(TRUE); }
        {   extern volatile u8 dbg_ctl;
            if (DBGV(dbg_ctl) == 2 && !wscript_on) { extern void dbg_save(void); dbg_save(); dbg_ctl = 0; }
        }
        if (!leader_hidden) draw_leader();
        water_roll();
        game_frame++;
        sfx_update();
        screen_update();
        dbg_frame();
        SYS_doVBlankProcess();
    }
    on_world = FALSE;
    if (m == W_BATTLE) return;
    if (brightness >= 0xf0 || (fade_state & 0x80)) { if (brightness) fade_out(0x10); }
    else if (brightness) {
        brightness = 0; fade_state = 0; pal_changed();
        screen_update(); SYS_doVBlankProcess();
    }
    while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
    tilt_stop();
    VDP_setHorizontalScrollVSync(BG_B, 0);
    VDP_setVerticalScrollVSync(BG_B, 0);
    if (m == W_AIR) {
        air_flags |= 0x10;
        flight_run(wx >> 4, wy >> 4, TRUE);
        return;
    }
    map_load_pending = TRUE;
}
