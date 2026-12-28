#include "game.h"
#include "dbg.h"
#include "battle_data.h"

#define VIS_MW 17
#define VIS_MH 15

const AreaMap *cur;
const MapData *md;
bool autosave_req;
u8 autosave_song;
const u16 *fmt_pool, *fmt_ids;
u16 cur_map_id;
s16 cur_map_index = -1;

ModeRAM mode_ram __attribute__((aligned(4))) LOW_RAM;

BGScroll bgs[3];
bool camera_locked;
u8 bank7_page = 7;
s16 scroll_min_x, scroll_max_x, scroll_min_y, scroll_max_y;
s16 shake_y;
static u8 bg2_mult_x, bg2_mult_y;
static s16 bg2_auto_x, bg2_auto_y;

bool map_load_pending;
u16 next_map;
u8 next_x, next_y, next_facing, next_z = 1;
bool next_title;
u8 map_flags;
bool reload_same_map;
u32 field_menu_event;
static bool reload_centre;
static bool entrances_off;

u8 tile_b8, tile_b9, tile_b6;
static u8 party_z = 1;
u8 field_party_z(void) { return party_z; }
static bool step_done;
static bool on_trigger;

#define ID_TINTINABAR 0xe5
bool poison_step(void)
{
    bool any = FALSE;
    for (u16 i = 0; i < NUM_CHARS; i++) {
        if (!(char_flags[i] & 0x40) || (char_flags[i] & 7) != cur_party) continue;
        Char *c = &chars[i];
        if (!(c->status1 & 0xc2) && (c->relic1 == ID_TINTINABAR || c->relic2 == ID_TINTINABAR))
            c->hp = min(c->hp + (c->stamina >> 2), char_max(c, FALSE));
        if (!(c->status1 & 0x04)) continue;
        any = TRUE;
        u16 d = char_max(c, FALSE) >> 5;
        c->hp = c->hp > d ? c->hp - d : 1;
    }
    return any;
}

static void party_stepped(void)
{
    if (steps_taken < 9999999) steps_taken++;
    static u8 poison_n;
    if (poison_step() && !(poison_n++ & 3)) start_mosaic_at(0x0f, 0x0f00);
    switch_set(0x1b5, FALSE);
    switch_set(0x1bf, FALSE);
    step_done = TRUE;
    on_trigger = FALSE;
}

extern u16 battle_counter;
extern u8 rng_ptr1, rng_ptr2, rng_add1, rng_add2;
u8 battle_rng(void)
{
    if (!++rng_ptr1) rng_add1 += 17;
    return rng_tbl[rng_ptr1] + rng_add1;
}
extern u8 rng_f;
u8 field_rand(void) { return rng_tbl[++rng_f]; }
u8 battle_grp_rng(void)
{
    if (!++rng_ptr2) rng_add2 += 0x17;
    return rng_tbl[rng_ptr2] + rng_add2;
}

static u8 field_equip_fx(void);
u16 charm_rate(u16 rate)
{
    const u8 k = field_equip_fx() & 3;
    return k >= 2 ? 0 : k ? rate >> 1 : rate;
}

void check_random_battle(void)
{
    static const u16 rate_tbl[4] = { 0x70, 0x40, 0x160, 0x200 };
    extern u16 battle_rand_form;
    if (map_load_pending || event_running() || battle_pending) return;
    const RandBattleMap *r = rand_battle_maps;
    while (r->map != 0xffff && r->map != cur_map_id) r++;
    extern volatile u8 dbg_fight, dbg_ctl;
    if (DBGV(dbg_ctl) == 2) {
        extern void dbg_save(void);
        dbg_save();
        dbg_ctl = 0;
    }
    extern void dbg_stub_run(void);
    dbg_stub_run();
    if (DBGV(dbg_fight) > NUM_FORMATIONS) dbg_fight = 0;
    if (DBGV(dbg_fight)) {
        battle_rand_form = DBGV(dbg_fight) - 1;
        dbg_fight = 0;
        battle_bg = r->map != 0xffff ? r->bg : battle_bg;
        battle_group = 0;
        battle_pending = TRUE;
        map_flags = 0x80;
        return;
    }
    if (on_trigger || switch_on(0x1cd)) return;
    Obj *p = player();
    if ((p->x | p->y) & 0xfff) return;
    if (!step_done) return;
    step_done = FALSE;
    if (r->map == 0xffff || DBGV(dbg_no_battles)) return;
    const u16 rate = charm_rate(rate_tbl[r->rate & 3]);
    if (!rate) return;
    u32 c = (u32)battle_counter + rate;
    battle_counter = c > 0xff00 ? 0xff00 : c;
    if (battle_rng() >= (battle_counter >> 8)) return;
    battle_counter = 0;
    u16 g = battle_grp_rng();
    battle_rand_form = r->form[g < 0x50 ? 0 : g < 0xa0 ? 1 : g < 0xf0 ? 2 : 3];
    battle_bg = r->bg;
    battle_group = 0;
    battle_pending = TRUE;
    map_flags = 0x80;
}
static bool party_low;

typedef struct {
    VDPPlane plane;
    const u16 *fmt;
    u8 *lo, *hi;
    u16 w, h;
    s16 cam_x, cam_y;
    s16 drawn_mx, drawn_my;
} Layer;
static Layer layers[2];
#define B_MW        (VIS_MW + 1)
#define B_MH        (VIS_MH + 1)

static inline u16 cell_id(const u8 *lo, const u8 *hi, u16 i)
{
    return lo[i] | (((hi[i >> 3] >> (i & 7)) & 1) << 8);
}

u16 map_cell(s16 tx, s16 ty)
{
    return (ty & (md->h1 - 1)) * md->w1 + (tx & (md->w1 - 1));
}

bool map_song_off;
static bool mos_on;
static void blk_get(const Layer *l, u16 t, u16 *o)
{
    u16 e = *(const u16 *)((const u8 *)fmt_ids + (u16)(l->fmt[t >> 4] + ((t & 15) << 1)));
    const u16 *q = (const u16 *)((const u8 *)fmt_pool + (u16)(e & ~1));
    u16 m = 0, f = 0;
    if (e & 1) m = 1, f = TILE_ATTR_HFLIP_MASK;
    for (u16 i = 0; i < 4; i++) o[i ^ m] = (*q++ ^ f) + T_MAP;
}
typedef struct { const u8 *lo, *hi; const u16 *fmt; u16 ibase, mx, wmask, n, stride; u32 add; } MosQRow;
void blk_row(u16 *q0, u16 *q1, const MosQRow *r);
void blk_col(u16 *q0, u16 *q1, const MosQRow *r);
#define T_MAP2 (T_MAP * 0x10001u)

#define MAP_XFER (mos_on ? DMA_QUEUE_COPY : CPU)
static void ovl_touch(s16 mx, s16 my);
static bool fl_plane_new;
static u8 ovl_row(s16 my);
static void ovl_touch_row(u8 m, s16 mx);
static void draw_metatile(Layer *l, s16 mx, s16 my)
{
    if (mos_on && l->plane == BG_B) return;
    u16 t = cell_id(l->lo, l->hi, (my & (l->h - 1)) * l->w + (mx & (l->w - 1)));
    u16 buf[4];
    blk_get(l, t, buf);
    VDP_setTileMapDataRect(l->plane, buf, (mx * 2) & 63, (my * 2) & 31, 2, 2, 2, MAP_XFER);
    if (l->plane == BG_A) ovl_touch(mx, my);
}

static inline bool edge_fill(const Layer *l, s16 mx) { return mx < 0 && cur->width && l->cam_x == layers[0].cam_x; }
static void put_col(const Layer *l, u16 x, u16 y, const u16 *d, u16 h)
{
    u16 h1 = min(h, 32 - y);
    if (mos_on) {
        DMA_copyAndQueueDma(DMA_VRAM, (void *)d, VDP_getPlaneAddress(l->plane, x, y), h1, 128);
        if (h1 < h) DMA_copyAndQueueDma(DMA_VRAM, (void *)(d + h1), VDP_getPlaneAddress(l->plane, x, 0), h - h1, 128);
    } else {
        map_run(l->plane, x, y, d, h1, TRUE);
        if (h1 < h) map_run(l->plane, x, 0, d + h1, h - h1, TRUE);
    }
}
static void draw_col(Layer *l, s16 mx, s16 my0, u16 n)
{
    if (mos_on && l->plane == BG_B) return;
    u16 lc[2 * B_MH], rc[2 * B_MH];
    bool edge = edge_fill(l, mx);
    u16 cx = edge ? 0 : mx & (l->w - 1), w = l->w;
    MosQRow r = { l->lo, l->hi, l->fmt, (my0 & (l->h - 1)) * w + cx, 0, w * l->h - 1, n - 1, w, T_MAP2 };
    blk_col(lc, rc, &r);
    if (!edge && l->plane == BG_A)
        for (u16 j = 0; j < n; j++) ovl_touch(mx, my0 + j);
    u16 x = (mx * 2) & 63, y = (my0 * 2) & 31;
    put_col(l, x, y, lc, 2 * n);
    put_col(l, x + 1, y, edge ? lc : rc, 2 * n);
}
static void draw_row(Layer *l, s16 mx0, s16 my, u16 n)
{
    if (mos_on && l->plane == BG_B) return;
    u16 buf[2 * 2 * B_MW], w = 2 * n;
    u16 wm = l->w - 1, base = (my & (l->h - 1)) * l->w;
    MosQRow r = { l->lo, l->hi, l->fmt, base, mx0 & wm, wm, n - 1, 0, T_MAP2 };
    blk_row(buf, buf + w, &r);
    u16 i = 0;
    if (edge_fill(l, mx0)) {
        u16 o[4];
        blk_get(l, cell_id(l->lo, l->hi, base), o);
        for (; i < n && (s16)(mx0 + i) < 0; i++) {
            buf[2 * i] = buf[2 * i + 1] = o[0];
            buf[w + 2 * i] = buf[w + 2 * i + 1] = o[2];
        }
    }
    u8 ovm = l->plane == BG_A ? ovl_row(my) : 0;
    if (ovm)
        for (; i < n; i++) ovl_touch_row(ovm, mx0 + i);
    u16 x = (mx0 * 2) & 63, y = (my * 2) & 31, w1 = min(w, 64 - x);
    VDP_setTileMapDataRect(l->plane, buf, x, y, w1, 2, w, MAP_XFER);
    if (w1 < w) VDP_setTileMapDataRect(l->plane, buf + w1, 0, y, w - w1, 2, w, MAP_XFER);
}

static void layer_scroll(Layer *l, s16 x, s16 y)
{
    l->cam_x = x;
    l->cam_y = y;
    u16 b = l == &layers[1], vw = VIS_MW + b, vh = VIS_MH + b;
    s16 mx = (x - b * 8) >> 4, my = (y - b * 8) >> 4;
    if (abs(mx - l->drawn_mx) > 1 || abs(my - l->drawn_my) > 1) {
        if (l == &layers[1]) fl_plane_new = TRUE;
        l->drawn_mx = mx;
        l->drawn_my = my;
        for (u16 j = 0; j < vh; j++) draw_row(l, mx, my + j, vw);
        return;
    }
    if (mx != l->drawn_mx) {
        s16 col = mx > l->drawn_mx ? mx + vw - 1 : mx;
        l->drawn_mx = mx;
        draw_col(l, col, l->drawn_my, vh);
    }
    if (my != l->drawn_my) {
        s16 row = my > l->drawn_my ? my + vh - 1 : my;
        l->drawn_my = my;
        draw_row(l, l->drawn_mx, row, vw);
    }
}

void map_redraw(void)
{
    layers[0].drawn_mx = layers[1].drawn_mx = -1000;
    layer_scroll(&layers[0], cam_x(), cam_y());
    layer_scroll(&layers[1], cam2_x(), cam2_y());
}

s16 cam_x(void) { return (s16)(bgs[0].pos_x >> 8) - 8; }
s16 cam_y(void) { return (s16)(bgs[0].pos_y >> 8) + shake_y; }
s16 cam2_x(void) { return (s16)(bgs[1].pos_x >> 8) - 8; }
s16 cam2_y(void) { return (s16)(bgs[1].pos_y >> 8) + shake_y; }

u8 orig_tile(s16 tx, s16 ty)
{
    u16 t = cell_id(map_lo1, map_hi1, map_cell(tx, ty));
    return t < 256 ? t : md->bg1_orig[t - 256];
}
u8 prop1(s16 tx, s16 ty) { return md->tileprop[orig_tile(tx, ty)]; }
u8 prop2(s16 tx, s16 ty) { return md->tileprop[256 + orig_tile(tx, ty)]; }
u8 prop1_cell(u16 cell)
{
    u16 t = cell_id(map_lo1, map_hi1, cell);
    return md->tileprop[t < 256 ? t : md->bg1_orig[t - 256]];
}

void map_set_bg(u8 bg, s16 tx, s16 ty, u8 tile) { map_set_id(bg, tx, ty, tile); }

static u8 fire_lit[8];
static bool fire_new;

void map_set_bg3(s16 tx, s16 ty, u8 t3)
{
    const u8 *e = md->fire;
    fire_new = TRUE;
    for (u16 i = 0; i < md->nfire && i < 64; i++, e += 4)
        if (e[0] == tx && e[1] == ty) {
            if (e[2] == t3) fire_lit[i >> 3] |= 1 << (i & 7);
            else fire_lit[i >> 3] &= ~(1 << (i & 7));
        }
}

typedef struct { u16 tx, mw, lx, x0, ty, mh, ly, y0, wt, wlen, base, end; } FireCtx;
_Static_assert(__builtin_offsetof(FireCtx, ty) == 8 && __builtin_offsetof(FireCtx, end) == 22, "FireCtx");
extern u8 fire_vis(const u8 *e, const FireCtx *c, u16 lit);
extern u16 fire_put(VDPSprite *vs, const u8 *e, const FireCtx *c, u16 lit, u16 n);
#define FIRE_END 48
u16 field_fire_sprites(u16 n)
{
    u16 nf = md->nfire < 64 ? md->nfire : 64;
    if (n >= FIRE_END || !nf) return n;
    u16 cx = (u16)((s16)(bgs[2].pos_x >> 8) - 8 - 16), cy = (u16)((s16)(bgs[2].pos_y >> 8) + shake_y - 16);
    s16 wt = dlg_vram_rows ? (s16)(win_y0 * 8 + 0x80 - 16) : 0x7fff, wb = (s16)((win_y0 + dlg_vram_rows) * 8 + 0x80);
    FireCtx c = { (cx >> 4) + 1, layers[0].w - 1, 15 + ((cx & 15) != 0), 0x80 - (cx & 15), (cy >> 4) + 1, layers[0].h - 1, 13 + ((cy & 15) != 0),
                  0x80 - (cy & 15), wt + 1, dlg_vram_rows ? wb - wt - 1 : 0, T_MAP + md->fire_tile, FIRE_END };
    static u8 seen[8], stx, sty;
    if (fire_new || stx != (u8)c.tx || sty != (u8)c.ty) {
        fire_new = FALSE; stx = c.tx; sty = c.ty;
        for (u16 b = 0; b < nf; b += 8) seen[b >> 3] = fire_vis(md->fire + b * 4, &c, fire_lit[b >> 3]);
    }
    for (u16 b = 0; b < nf && n < FIRE_END; b += 8)
        if (seen[b >> 3]) n = fire_put(&vdpSpriteCache[n], md->fire + b * 4, &c, seen[b >> 3], n);
    return n;
}

#define RAIN_DROPS  32
#define RAIN_GAP    7
#define RAIN_SPEED  6
static u16 rain_attr;
static u8 rain_x[RAIN_DROPS];
static u16 rain_y, rain_seed;
static s16 rain_cx, rain_cy;

static u8 rain_rand(void)
{
    rain_seed = (u16)mulu_hw(rain_seed, 25173) + 13849;
    return rain_seed >> 8;
}

static void rain_init(void)
{
    rain_attr = 0;
    u16 w = cur->rain, base = T_MAP + map_tiles_end + 16;
    if (!(w & 0x8000) || base + 2 > T_UI) return;
    u32 tail = w & 15, body = (w >> 4) & 15, head = (w >> 8) & 15;
    u32 buf[16];
    for (u16 y = 0; y < 16; y++)
        buf[y] = (y < 3 || y > 14 ? 0 : (y < 7 ? tail : y < 12 ? body : head)) << 16;
    VDP_loadTileData(buf, base, 2, CPU);
    for (u16 k = 0; k < RAIN_DROPS; k++) rain_x[k] = rain_rand();
    rain_cx = (s16)(bgs[2].pos_x >> 8); rain_cy = (s16)(bgs[2].pos_y >> 8);
    rain_attr = 0x8000 | (((w >> 12) & 3) << 13) | base;
}

typedef struct { u8 *px; VDPSprite *vs, *rest; u16 r, y, thr, yoff, dx, link, attr, wlo, wlen, seed; } RainCtx;
_Static_assert(__builtin_offsetof(RainCtx, rest) == 8 && __builtin_offsetof(RainCtx, r) == 12 &&
               __builtin_offsetof(RainCtx, link) == 22 && __builtin_offsetof(RainCtx, seed) == 30, "rain_draw.s's offsets");
extern void rain_draw(RainCtx *c);

u16 field_rain_sprites(u16 at, u16 n)
{
    if (!rain_attr) return n;
    u16 r = 64 - n < RAIN_DROPS ? 64 - n : RAIN_DROPS;
    s16 cx = (s16)(bgs[2].pos_x >> 8), cy = (s16)(bgs[2].pos_y >> 8);
    u8 dx = (u8)(cx - rain_cx);
    s16 dy = cy - rain_cy;
    rain_cx = cx; rain_cy = cy;
    s16 step = RAIN_SPEED - dy;
    s16 t = (s16)rain_y + step;
    while (t >= 224) t -= 224;
    while (t < 0) t += 224;
    rain_y = t;
    if (r && at < n) vdpSpriteCache[n] = vdpSpriteCache[at];
    RainCtx c;
    c.px = rain_x; c.vs = &vdpSpriteCache[at]; c.rest = &vdpSpriteCache[n + 1];
    c.r = r; c.y = rain_y; c.thr = step >= 224 ? 0xffff : step > 0 ? (u16)step : 0;
    c.yoff = (u16)(-16 + 0x80 + shake_y); c.dx = dx; c.link = (SPRITE_SIZE(1, 2) << 8) | (n + 1); c.attr = rain_attr;
    if (dlg_vram_rows) {
        s16 wt = (s16)(win_y0 * 8 + 0x80 - 16), wb = (s16)((win_y0 + dlg_vram_rows) * 8 + 0x80);
        c.wlo = (u16)(wt + 1); c.wlen = (u16)(wb - wt - 1);
    } else c.wlo = c.wlen = 0;
    c.seed = rain_seed;
    rain_draw(&c);
    rain_seed = c.seed;
    VDPSprite *lastd = r == 1 ? &vdpSpriteCache[at] : c.rest - 2;
    if (!r) return n;
    if (at < n) {
        lastd->link = n;
        vdpSpriteCache[at + 1 < n ? n - 1 : n].link = 0;
    } else lastd->link = 0;
    u16 end = n + r;
    return end;
}

#define FL_BOX      8
#define FL_SLOTS    24
static u8 fl_target;
static u8 fl_r;
static bool fl_drawn;
static s16 fl_bx, fl_by, fl_cx, fl_cy, fl_cr;
static bool fl_exact;
static u8 fl_set;
static u8 fl_rows[FL_BOX];
static u16 fl_orig[FL_BOX * FL_BOX] LOW_RAM;
static u16 fl_shown[FL_BOX * FL_BOX] LOW_RAM;

void field_flashlight(u8 size) { fl_target = (size & 0x1f) | 0x80; }
extern u16 fl_cells(const s16 *lr, u16 *w, u32 *tb, u16 slot, u16 n);

static void fl_map_words(s16 bx, s16 by, u16 *o)
{
    Layer *l = &layers[1];
    u16 wm = l->w - 1, hm = l->h - 1;
    s16 mx0 = bx >> 1, my0 = by >> 1;
    s16 ox = (bx & 1), oy = (by & 1);
    u16 tmp[(FL_BOX + 2) * (FL_BOX + 2)];
    MosQRow r = { l->lo, l->hi, l->fmt, 0, mx0 & wm, wm, FL_BOX / 2, 0, T_MAP2 };
    for (u16 mj = 0; mj < FL_BOX / 2 + 1; mj++) {
        r.ibase = ((my0 + mj) & hm) * l->w;
        u16 *row = &tmp[mj * 2 * (FL_BOX + 2)];
        blk_row(row, row + FL_BOX + 2, &r);
    }
    for (u16 j = 0; j < FL_BOX; j++)
        for (u16 i = 0; i < FL_BOX; i++) o[j * FL_BOX + i] = tmp[(j + oy) * (FL_BOX + 2) + i + ox];
}

static void fl_put(s16 bx, s16 by, u8 which, const u16 *w)
{
    u16 x = bx & 63;
    u16 sr = vdp_lock();
    VDP_setAutoInc(2);
    for (u16 j = 0; j < FL_BOX; j++, w += FL_BOX) {
        if (!(which & (1 << j))) continue;
        u16 rowa = VDP_BG_B + (((by + j) & 31) << 7);
        *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR((u32)(rowa + (x << 1)));
        for (u16 i = 0; i < FL_BOX; i++) {
            if (x + i == 64) *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR((u32)rowa);
            *(vu16 *)VDP_DATA_PORT = w[i];
        }
    }
    vdp_unlock(sr);
}

static void fl_restore(s16 bx, s16 by)
{
    u8 which = 0;
    for (u16 j = 0; j < FL_BOX; j++) if (fl_rows[j]) which |= 1 << j;
    fl_put(bx, by, which, fl_orig);
}

static void fl_close(void)
{
    if (fl_drawn && !mos_on) fl_restore(fl_bx, fl_by);
    fl_drawn = FALSE;
}

static void field_flashlight_update(void)
{
    if (!(fl_target & 0x80) && !fl_r) { if (fl_drawn) fl_close(); return; }
    u8 want = (fl_target & 0x80) ? (fl_target & 0x1f) * 2 : 0;
    if (fl_r < want) fl_r += 2;
    else if (fl_r > want) fl_r -= 2;
    if (!fl_r) { fl_target = 0; fl_close(); return; }
    if ((cur->win_mask & 3) != 1 || mos_on) { if (fl_drawn) fl_close(); return; }
    Obj *p = &obj[active[0]];
    s16 ccx = (s16)(p->x >> 8) + 8 - cam_x() + cam2_x(), ccy = (s16)(p->y >> 8) - 8 - cam_y() + cam2_y();
    s16 r = fl_r;
    bool moving = fl_drawn && (ccx != fl_cx || ccy != fl_cy || r != fl_cr);
    if (fl_drawn && !fl_plane_new && !moving && fl_exact) return;
    s16 bx = (ccx - r) >> 3, by = (ccy - r) >> 3;
    bool newbox = !fl_drawn || bx != fl_bx || by != fl_by || fl_plane_new;
    if (moving) {
        u8 rows[FL_BOX];
        s16 r2 = r * r;
        for (u16 j = 0; j < FL_BOX; j++) {
            s16 dy = (by + j) * 8 + 4 - ccy;
            u8 m = 0;
            if (dy >= -r && dy <= r) {
                s16 lim = r2 - dy * dy;
                s16 dx = bx * 8 + 4 - ccx;
                for (u16 i = 0; i < FL_BOX; i++, dx += 8)
                    if (dx >= -r && dx <= r && dx * dx <= lim) m |= 1 << i;
            }
            rows[j] = m;
        }
        fl_cx = ccx; fl_cy = ccy;
        bool same = !newbox && !fl_exact;
        for (u16 j = 0; same && j < FL_BOX; j++) if (rows[j] != fl_rows[j]) same = FALSE;
        if (same) return;
        if (newbox) {
            if (fl_drawn && !fl_plane_new) fl_restore(fl_bx, fl_by);
            fl_map_words(bx, by, fl_orig);
        }
        u8 which = 0;
        for (u16 j = 0; j < FL_BOX; j++) {
            u16 *o = &fl_orig[j * FL_BOX], *w = &fl_shown[j * FL_BOX];
            for (u16 i = 0; i < FL_BOX; i++) w[i] = (rows[j] & (1 << i)) ? 0 : o[i];
            if (rows[j] || (!newbox && fl_rows[j])) which |= 1 << j;
            fl_rows[j] = rows[j];
        }
        fl_put(bx, by, which, fl_shown);
        fl_bx = bx; fl_by = by; fl_cr = r; fl_drawn = TRUE; fl_exact = FALSE;
        fl_plane_new = FALSE;
        return;
    }
    if (newbox) {
        if (fl_drawn && !fl_plane_new) fl_restore(fl_bx, fl_by);
        fl_map_words(bx, by, fl_orig);
    }
    u8 hw[64];
    {
        s16 w = r, w2 = r * r, sq = r * r;
        for (s16 dy = 0; dy <= r; dy++) {
            while (w > 0 && w2 > sq) { w2 -= 2 * w - 1; w--; }
            hw[dy] = w;
            sq -= 2 * dy + 1;
        }
    }
    u16 base = T_MAP + map_tiles_end + 16 + fl_set * FL_SLOTS;
    u16 left = !moving && base + FL_SLOTS <= T_UI ? FL_SLOTS : 0, n = 0;
    u32 tb[8];
    u8 rows[FL_BOX], which = 0;
    for (u16 j = 0; j < FL_BOX; j++) {
        s16 lr[21], lmin = 0x7fff, rmax = -0x7fff, lmax = -0x7fff, rmin = 0x7fff, full = 1;
        for (u16 y = 0; y < 8; y++) {
            s16 dy = (by + j) * 8 + y - ccy;
            if (dy < -r || dy > r) { lr[y * 2] = 0x7fff; lr[y * 2 + 1] = -0x7fff; full = 0; continue; }
            s16 h = hw[dy < 0 ? -dy : dy];
            s16 a = ccx - h - bx * 8, b = ccx + h - bx * 8;
            lr[y * 2] = a; lr[y * 2 + 1] = b;
            if (a < lmin) lmin = a;
            if (a > lmax) lmax = a;
            if (b > rmax) rmax = b;
            if (b < rmin) rmin = b;
        }
        lr[16] = lmin; lr[17] = rmax; lr[18] = lmax; lr[19] = rmin; lr[20] = full;
        u16 *o = &fl_orig[j * FL_BOX], *w = &fl_shown[j * FL_BOX];
        for (u16 i = 0; i < FL_BOX; i++) w[i] = o[i];
        u8 m = 0;
        if (rmax >= lmin) {
            n += fl_cells(lr, w, tb, base + n, left - n);
            for (u16 i = 0; i < FL_BOX; i++) if (w[i] != o[i]) m |= 1 << i;
        }
        rows[j] = m;
        if (m || (!newbox && fl_rows[j])) which |= 1 << j;
    }
    VDP_setAutoInc(2);
    fl_put(bx, by, which, fl_shown);
    for (u16 j = 0; j < FL_BOX; j++) fl_rows[j] = rows[j];
    fl_set ^= 1;
    fl_bx = bx; fl_by = by; fl_cx = ccx; fl_cy = ccy; fl_cr = r; fl_drawn = TRUE; fl_exact = !moving;
    fl_plane_new = FALSE;
}

void map_set_id(u8 bg, s16 tx, s16 ty, u16 id)
{
    Layer *l = &layers[bg];
    u16 i = (ty & (l->h - 1)) * l->w + (tx & (l->w - 1));
    l->lo[i] = id;
    if (id >> 8) l->hi[i >> 3] |= 1 << (i & 7);
    else l->hi[i >> 3] &= ~(1 << (i & 7));
    s16 mx = tx & (l->w - 1), my = ty & (l->h - 1);
    s16 dx = (mx - l->drawn_mx) & (l->w - 1), dy = (my - l->drawn_my) & (l->h - 1);
    if (dx < VIS_MW + bg && dy < VIS_MH + bg) draw_metatile(l, l->drawn_mx + dx, l->drawn_my + dy);
}

#define ANIM_TILES_PER_FRAME 64
#define MAX_ANIM 16
static u16 anim_frame_count;
static u16 anim_counter[MAX_ANIM], anim_speed[MAX_ANIM];
static u8 anim_target[MAX_ANIM];
static u16 anim_done[MAX_ANIM];
static u8 anim_buf_f[MAX_ANIM], anim_buf_n[MAX_ANIM];

u16 map_tiles_end;
u16 map_nown;

static void init_anims(void)
{
    map_tiles_end = md->ntiles;
    map_nown = md->nown;
    for (u16 i = 0; i < md->nanim; i++) {
        map_tiles_end = max(map_tiles_end, md->anim[i].first + md->anim[i].ntiles);
        anim_counter[i] = 0;
        anim_speed[i] = md->anim[i].speed;
        anim_target[i] = md->anim[i].seq[0];
        anim_done[i] = md->anim[i].ntiles;
        anim_buf_f[i] = 0xff;
    }
    if (md->nres) map_tiles_end = md->ntiles + md->nres - md->nfont;
}

void field_anim_rate(u8 slot, u8 rate)
{
    u16 v = (u16)(rate & 0x7f) << 4;
    for (u16 i = 0; i < md->nanim; i++) if (md->anim[i].slot == slot) anim_speed[i] = rate & 0x80 ? -v : v;
}

#define MAX_PALANIM 16
static u16 palanim_count[MAX_PALANIM];
static u16 palanim_step[MAX_PALANIM];

#define ANIM_DUE 2
#define ANIM_LINE 150
#define ANIM_WAIT 12
#define ANIM_SKIP 190
static u8 anim_waits;
static bool anim_time(void) { u16 v = vcount(); return v < ANIM_LINE || v >= 224; }
static bool mosaic_running(void);
static void mos_edges(void);
static void anim_piece(const MapAnim *a, u16 i, u8 f, u8 *buf)
{
    u16 np = (a->ntiles + ANIM_PIECE - 1) / ANIM_PIECE;
    if (anim_buf_f[i] != f) { anim_buf_f[i] = f; anim_buf_n[i] = 0; }
    u16 n = anim_buf_n[i];
    tilelz_unpack((const u8 *)a->frames[(u16)(f * np) + n / ANIM_PIECE], buf + n * 32, tile_dicts[cur->page]);
    anim_buf_n[i] = min(n + ANIM_PIECE, a->ntiles);
}
static u16 anim_stream(u16 budget)
{
    u8 *buf = arena + SPR_LISTS, *ahead = NULL;
    u16 due = ANIM_DUE, ai = 0;
    u8 af = 0;
    for (u16 i = 0; i < md->nanim; i++) {
        const MapAnim *a = &md->anim[i];
        if (a->vfr || a->ntiles <= ANIM_RAW_MAX) continue;
        u8 *b = buf, f = anim_target[i];
        buf += a->ntiles * 32;
        u16 done = anim_done[i];
        if (done < a->ntiles) {
            while (due && (anim_buf_f[i] != f || anim_buf_n[i] < a->ntiles)) {
                if (!anim_time() && ++anim_waits < ANIM_WAIT) { due = 0; break; }
                anim_waits = 0;
                anim_piece(a, i, f, b);
                due--;
            }
            if (anim_buf_f[i] != f || anim_buf_n[i] <= done) continue;
            u16 n = min(anim_buf_n[i] - done, budget);
            if (!n) continue;
            VDP_loadTileData((const u32 *)(b + done * 32), T_MAP + a->first + done, n, DMA_QUEUE);
            anim_done[i] += n;
            budget -= n;
        } else if (!ahead) {
            u16 at = anim_counter[i] >> 9, d = (s16)anim_speed[i] < 0 ? -1 : 1;
            for (u16 k = 1; k < a->nsteps; k++) {
                u8 g = a->seq[(at += d) & (a->nsteps - 1)];
                if (g == f) continue;
                if (anim_buf_f[i] != g || anim_buf_n[i] < a->ntiles) { ahead = b; ai = i; af = g; }
                break;
            }
        }
    }
    if (ahead && due == ANIM_DUE && anim_time()) anim_piece(&md->anim[ai], ai, af, ahead);
    return budget;
}

void field_update_anims(void)
{
    if (anim_frame_count++ & 1) {
        for (u16 i = 0; i < md->nanim; i++) {
            const MapAnim *a = &md->anim[i];
            anim_counter[i] += anim_speed[i];
            u8 f = a->seq[(anim_counter[i] >> 9) & (a->nsteps - 1)];
            if (f != anim_target[i]) {
                anim_target[i] = f;
                anim_done[i] = 0;
            }
        }
    }
    static u8 skips;
    u16 v = vcount(), budget = 0;
    if (mosaic_running()) {
        memset(anim_buf_f, 0xff, sizeof(anim_buf_f));
        memset(anim_done, 0, sizeof(anim_done));
    } else if (v < ANIM_SKIP || v >= 224 || ++skips >= ANIM_WAIT) {
        skips = 0;
        budget = anim_stream(ANIM_TILES_PER_FRAME);
    }
    for (u16 i = 0; i < md->nanim && budget; i++) {
        const MapAnim *a = &md->anim[i];
        if (a->vfr || a->ntiles > ANIM_RAW_MAX) continue;
        u16 n = min(a->ntiles - anim_done[i], budget);
        if (!n) continue;
        VDP_loadTileData(a->frames[anim_target[i]] + anim_done[i] * 8,
                         T_MAP + a->first + anim_done[i], n, DMA_QUEUE);
        anim_done[i] += n;
        budget -= n;
    }
    for (u16 i = 0; i < md->npalanim && i < MAX_PALANIM; i++) {
        const PalAnim *a = &md->palanim[i];
        if (++palanim_count[i] < a->frames) continue;
        palanim_count[i] = 0;
        if (++palanim_step[i] == a->nsteps) palanim_step[i] = 0;
        pal_cur[a->slot] = a->colors[palanim_step[i]];
        pal_changed();
    }
}

#define ANIM_COPY_TILES 32
void vram_copy(u16 src, u16 dst, u16 len);
void field_anim_copy(void)
{
    if (hud_wave_on() && !mos_on) hud_wave_base(layers[0].cam_y);
    if (mosaic_running() || !md || !md->nres) return;
    u16 budget = ANIM_COPY_TILES;
    for (u16 i = 0; i < md->nanim && budget; i++) {
        const MapAnim *a = &md->anim[i];
        if (!a->vfr || anim_done[i] >= a->ntiles) continue;
        u16 room = 0xFFFF;
        if (VDP_getEnable()) {
            u8 v = *(vu8 *) VDP_HVCOUNTER_PORT, w;
            while ((w = *(vu8 *) VDP_HVCOUNTER_PORT) != v) v = w;
            if (v < 0xE0) return;
            u16 line = v < 0xE5 ? v - 0xE0 : v - 0xDA;
            if (line + 5 > 38) return;
            room = (u16)((38 - 4 - line) * 76) >> 5;
            if (!room) return;
        }
        u16 n = min(min(a->ntiles - anim_done[i], room), budget);
        vram_copy((T_MAP + a->vfr[anim_target[i]] + anim_done[i]) << 5, (T_MAP + a->first + anim_done[i]) << 5, n << 5);
        anim_done[i] += n;
        budget -= n;
        if (anim_done[i] < a->ntiles && n == room) return;
    }
}

void calc_parallax_rate(void)
{
    s16 sx = bgs[0].mspd_x, sy = bgs[0].mspd_y;
    bgs[1].mspd_x = sx >= 0 ? (sx >> 4) * bg2_mult_x : -((-sx >> 4) * bg2_mult_x);
    bgs[1].mspd_y = sy >= 0 ? (sy >> 4) * bg2_mult_y : -((-sy >> 4) * bg2_mult_y);
}

void update_scroll_rate(Obj *o)
{
    if (camera_locked) {
        if (o != &obj[OBJ_CAMERA]) return;
        bgs[0].mspd_x = o->vx;
        bgs[0].mspd_y = o->vy;
        calc_parallax_rate();
        return;
    }
    Obj *p = player();
    s16 tx = OBJ_TX(p), ty = OBJ_TY(p);
    if (scroll_max_x < 0) bgs[0].mspd_x = p->vx;
    else {
        s16 t = tx;
        if (p->vx < 0) t--;
        bgs[0].mspd_x = (t >= scroll_min_x && t < scroll_max_x) ? p->vx : 0;
    }
    if (scroll_max_y < 0) bgs[0].mspd_y = p->vy;
    else {
        s16 t = ty;
        if (p->vy < 0) t--;
        bgs[0].mspd_y = (t >= scroll_min_y && t < scroll_max_y) ? p->vy : 0;
    }
    if (!bgs[0].mspd_x) bgs[1].mspd_x = 0;
    if (!bgs[0].mspd_y) bgs[1].mspd_y = 0;
    calc_parallax_rate();
}

void field_update_scroll(void)
{
    for (u16 i = 0; i < 2; i++) {
        bgs[i].pos_x += bgs[i].mspd_x + bgs[i].espd_x;
        bgs[i].pos_y += bgs[i].mspd_y + bgs[i].espd_y;
    }
    bgs[2].pos_x += bgs[0].mspd_x + bgs[2].espd_x;
    bgs[2].pos_y += bgs[0].mspd_y + bgs[2].espd_y;
    layer_scroll(&layers[0], cam_x(), cam_y());
    layer_scroll(&layers[1], cam2_x(), cam2_y());
    field_flashlight_update();
}

void field_present(void)
{
    if (mos_on) return;
    VDP_setHorizontalScrollVSync(BG_A, -layers[0].cam_x);
    if (!hud_wave_on()) VDP_setVerticalScrollVSync(BG_A, layers[0].cam_y);
    VDP_setHorizontalScrollVSync(BG_B, -layers[1].cam_x);
    VDP_setVerticalScrollVSync(BG_B, layers[1].cam_y);
}

static void calc_scroll_range(void)
{
    if (!cur->width && !cur->height) {
        scroll_min_x = scroll_min_y = 0;
        scroll_max_x = scroll_max_y = -1;
        return;
    }
    scroll_min_x = 8;
    scroll_max_x = (u8)(cur->width - 7);
    scroll_min_y = 7;
    scroll_max_y = (u8)(cur->height - 7);
}

static void init_scroll_pos(s16 sx, s16 sy)
{
    memset(bgs, 0, sizeof(bgs));
    bgs[0].pos_x = (s32)((sx - 7) * 16) << 8;
    bgs[0].pos_y = (s32)((sy - 7) * 16) << 8;
    s16 b2x = cur->bg2_shift_x * 16 + bg2_mult_x * sx - 0x70;
    s16 b2y = cur->bg2_shift_y * 16 + bg2_mult_y * sy - 0x70;
    bgs[1].pos_x = (s32)(b2x & (md->w2 * 16 - 1)) << 8;
    bgs[1].pos_y = (s32)(b2y & (md->h2 * 16 - 1)) << 8;
    bgs[1].espd_x = bg2_auto_x;
    bgs[1].espd_y = bg2_auto_y;
    bgs[2].pos_x = bgs[0].pos_x;
    bgs[2].pos_y = bgs[0].pos_y;
}

static void update_local_tiles(void)
{
    Obj *p = player();
    s16 tx = OBJ_TX(p), ty = OBJ_TY(p);
    tile_b8 = prop1(tx, ty);
    tile_b9 = prop2(tx, ty);
    tile_b6 = prop1(tx, ty - 1);
}

static const s8 mdir_dx[9] = { 0, 0, 1, 0, -1, 1, 1, -1, -1 };
static const s8 mdir_dy[9] = { 0, -1, 0, 1, 0, -1, 1, 1, -1 };

bool party_below_bridge(void) { return party_low; }

#define T_OVL       (0xfc80 / 32)
#define OVL_TILES   7
typedef struct {
    s16 mx, my;
    u8 lower;
    u8 bank;
    u16 rec;
} OvlPiece;
#define OVL_UNBUILT 0xfffe
static OvlPiece ovl[4];
static struct { s16 mx, my; u8 lower; } ovl_want[4];

void field_ovl_clear(void)
{
    for (u16 i = 0; i < 4; i++) { ovl[i].lower = 0xff; ovl[i].bank = i; ovl[i].rec = OVL_UNBUILT; }
}

#define NB_DX(k) ((s16)((k) % 3) - 1)
#define NB_DY(k) ((s16)((k) / 3) - 2)

static void ovl_set(u16 i, s16 tx, s16 ty, u16 k, bool lower)
{
    s16 x = tx + NB_DX(k), y = ty + NB_DY(k);
    u8 t = orig_tile(x, y);
    ovl_want[i].lower = (cur->ovl_has[t >> 3] >> (t & 7)) & 1 ? lower : 0xff;
    ovl_want[i].mx = x & (md->w1 - 1); ovl_want[i].my = y & (md->h1 - 1);
}
static void ovl_none(u16 i) { ovl_want[i].lower = 0xff; }

static void ovl_commit(void)
{
    OvlPiece old[4];
    memcpy(old, ovl, sizeof(old));
    u8 taken = 0, banks = 0;
    for (u16 i = 0; i < 4; i++) {
        OvlPiece *o = &ovl[i];
        o->lower = ovl_want[i].lower; o->mx = ovl_want[i].mx; o->my = ovl_want[i].my;
        o->rec = OVL_UNBUILT; o->bank = 0xff;
        if (o->lower == 0xff) continue;
        for (u16 j = 0; j < 4; j++) {
            const OvlPiece *b = &old[j];
            if ((taken >> j) & 1 || b->rec == OVL_UNBUILT || b->lower == 0xff || b->mx != o->mx || b->my != o->my)
                continue;
            o->rec = b->rec; o->bank = b->bank;
            taken |= 1 << j; banks |= 1 << b->bank;
            break;
        }
    }
    for (u16 i = 0; i < 4; i++) {
        OvlPiece *o = &ovl[i];
        if (o->bank != 0xff) continue;
        u16 k = 0;
        while ((banks >> k) & 1) k++;
        o->bank = k; banks |= 1 << k;
    }
}

static const u8 ovl_stairs_k[5][3] = { { 7, 5, 8 }, { 5, 7, 8 }, { 7, 10, 11 }, { 7, 10, 9 }, { 7, 3, 6 } };
static const u8 ovl_ahead_k[4][2] = { { 4, 1 }, { 8, 5 }, { 10, 7 }, { 6, 3 } };

static void ovl_compute(Obj *p);
void field_ovl_update(void)
{
    Obj *p = player();
    if (!cur || !cur->ovl_has || OBJ_TYPE(p) != MOVE_USER) return;
    ovl_compute(p);
    ovl_commit();
}
static void ovl_compute(Obj *p)
{
    s16 tx = OBJ_TX(p), ty = OBJ_TY(p);
    u8 d = p->mdir;
    #define PROP(k) prop1(tx + NB_DX(k), ty + NB_DY(k))
    if ((tile_b8 & 0xc0) && !(tile_b8 & 4) && (d == 0 || d >= 5)) {
        const u8 *r = ovl_stairs_k[d ? d - 4 : 0];
        for (u16 j = 0; j < 3; j++) {
            if ((PROP(r[j]) & 4) && party_z == 1) ovl_none(j);
            else ovl_set(j, tx, ty, r[j], FALSE);
        }
        ovl_none(3);
        return;
    }
    if (!(tile_b8 & 4)) ovl_set(0, tx, ty, 7, FALSE);
    else if (party_z == 1) ovl_none(0);
    else ovl_set(0, tx, ty, 7, TRUE);
    bool up;
    if (tile_b8 & 4) up = party_z != 1;
    else {
        u8 z = tile_b8 & 3;
        up = z == 2 ? (tile_b6 & 7) != 1 : z == 3 ? (tile_b6 == 0xf7 || (tile_b6 & 2)) : (tile_b6 == 0xf7 || (tile_b6 & 7) == 1);
    }
    if (up) ovl_set(1, tx, ty, 4, (tile_b8 & 4) != 0);
    else ovl_none(1);
    if (d == 0 || d > 4) { ovl_none(2); ovl_none(3); return; }
    const u8 *r = ovl_ahead_k[d - 1];
    u8 e = PROP(r[0]);
    if (!(e & 4)) ovl_set(2, tx, ty, r[0], FALSE);
    else if ((tile_b8 & 4) ? party_z == 1 : (tile_b8 & 3) == 1) ovl_none(2);
    else ovl_set(2, tx, ty, r[0], TRUE);
    u8 a = PROP(r[1]);
    if (e & 4) {
        u8 b = tile_b8 & 7;
        if (b == 1 || (b != 2 && party_z == 1)) ovl_none(3);
        else ovl_set(3, tx, ty, r[1], TRUE);
    } else {
        u8 z = e & 3;
        bool on = z == 2 ? (a & 7) != 1 : z == 3 ? (a == 0xf7 || (a & 2)) : (a == 0xf7 || (a & 7) == 1);
        if (on) ovl_set(3, tx, ty, r[1], FALSE);
        else ovl_none(3);
    }
    #undef PROP
}

static void ovl_touch(s16 mx, s16 my)
{
    for (u16 i = 0; i < 4; i++)
        if (ovl[i].mx == (mx & (md->w1 - 1)) && ovl[i].my == (my & (md->h1 - 1))) ovl[i].rec = OVL_UNBUILT;
}
static u8 ovl_row(s16 my)
{
    u8 m = 0;
    for (u16 i = 0; i < 4; i++) if (ovl[i].my == (my & (md->h1 - 1))) m |= 1 << i;
    return m;
}
static void ovl_touch_row(u8 m, s16 mx)
{
    for (u16 i = 0; i < 4; i++)
        if ((m >> i & 1) && ovl[i].mx == (mx & (md->w1 - 1))) ovl[i].rec = OVL_UNBUILT;
}

static void ovl_load(u16 i)
{
    OvlPiece *o = &ovl[i];
    const Layer *a = &layers[0], *b = &layers[1];
    u16 t1 = cell_id(a->lo, a->hi, mulu_hw(o->my, a->w) + o->mx);
    s16 bx = (o->mx + cur->bg2_shift_x) & (b->w - 1), by = (o->my + cur->bg2_shift_y) & (b->h - 1);
    u16 t2 = cell_id(b->lo, b->hi, mulu_hw(by, b->w) + bx);
    o->rec = 0xffff;
    for (const u16 *e = cur->ovl_ent, *end = e + cur->novl * 3; e < end && e[0] <= t1; e += 3)
        if (e[0] == t1) {
            if (e[1] == 0xffff) o->rec = e[2];
            else if (e[1] == t2) { o->rec = e[2]; break; }
        }
    if (o->rec == 0xffff) return;
    const u16 *r = &ovl_page_rec[cur->page][o->rec];
    const u8 *pool = ovl_page_pool[cur->page];
    u32 buf[OVL_TILES][8];
    u16 nt = 0;
    for (u16 n = *r++; n; n--) {
        u16 h = *r++;
        if (h & 0x20) { r++; continue; }
        for (u16 k = (h & 4) ? 4 : 1; k; k--, r++) {
            const u8 *p = &pool[(u32)*r << 1];
            u8 rows = *p++;
            for (u16 y = 0; y < 8; y++, rows <<= 1) {
                if (rows & 0x80) { buf[nt][y] = (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; p += 4; }
                else buf[nt][y] = 0;
            }
            nt++;
        }
    }
    DMA_transfer(DMA_QUEUE_COPY, DMA_VRAM, buf, (T_OVL + o->bank * OVL_TILES) * 32, nt * 16, 2);
}

volatile u8 dbg_ovl_off DBG_RAM;
u16 field_ovl_sprites(u16 n, bool lower, s16 wtop, s16 wbot)
{
    if (!cur || !cur->ovl_has || mos_on || DBGV(dbg_ovl_off)) return n;
    s16 W = md->w1 * 16, H = md->h1 * 16;
    for (u16 i = 0; i < 4; i++) {
        OvlPiece *o = &ovl[i];
        if (o->lower != lower) continue;
        if (o->rec == OVL_UNBUILT) ovl_load(i);
        if (o->rec == 0xffff) continue;
        s16 sx = (o->mx * 16 - layers[0].cam_x) & (W - 1), sy = (o->my * 16 - layers[0].cam_y) & (H - 1);
        if (sx >= W - 32) sx -= W;
        if (sy >= H - 32) sy -= H;
        if (sx <= -16 || sx >= 256 || sy <= -16 || sy >= 224) continue;
        const u16 *r = &ovl_page_rec[cur->page][o->rec];
        u16 t = T_OVL + o->bank * OVL_TILES;
        for (u16 k = *r++; k && n < 64; k--) {
            u16 h = *r, big = h & 4, ref = h & 0x20;
            u16 attr = ref ? (u16)((r[1] + T_MAP) | 0x8000) : TILE_ATTR_FULL((h >> 3) & 3, 1, 0, 0, t);
            s16 x = sx + (h & 1) * 8, y = sy + (h & 2) * 4;
            r += big ? 5 : 2;
            if (!(y < wbot && y + (big ? 16 : 8) > wtop)) {
                VDPSprite *vs = &vdpSpriteCache[n];
                vs->y = y + 0x80; vs->size = big ? SPRITE_SIZE(2, 2) : SPRITE_SIZE(1, 1); vs->link = ++n;
                vs->attribut = attr; vs->x = x + 0x80;
            }
            if (!ref) t += big ? 4 : 1;
        }
    }
    return n;
}

static void sprite_priority_after(void)
{
    if (party_low && !(tile_b8 & 4) && !(tile_b6 & 4)) {
        party_low = FALSE;
    }
}

static void sprite_priority_before(u8 d)
{
    if (party_low) return;
    Obj *p = player();
    s16 tx = OBJ_TX(p), ty = OBJ_TY(p);
    u8 dst = prop1(tx + mdir_dx[d], ty + mdir_dy[d]);
    if (dst & 4) {
        if (party_z == 2) party_low = TRUE;
    } else {
        u8 up = prop1(tx + mdir_dx[d], ty + mdir_dy[d] - 1);
        if (up != 0xf7 && (up & 4) && (tile_b6 & 7) == 2) party_low = TRUE;
    }
}

void obj_under_light(Obj *o)
{
    if (!(cur->win_mask & 0x80) || (o->attr_top & 0x30) != 0x30) return;
    u16 c = map_cell(OBJ_TX(o), OBJ_TY(o) - 1);
    if (cell_id(map_lo1, map_hi1, c) >= 256) o->attr_top = (o->attr_top & 0xcf) | 0x20;
}

static void layer_priority_after(void)
{
    Obj *p = player();
    if (p->spr & 0x06) { obj_layer_after(p); return; }
    if (tile_b8 & 4) {
        if (party_z != 1) return;
        p->attr_top |= 0x30;
    } else if (!(p->attr_top & 0x10) && (tile_b8 & 0x08)) {
        p->attr_top |= 0x30;
    }
    if (tile_b8 & 0x10) p->attr_btm |= 0x30;
    obj_under_light(p);
}

static void layer_priority_before(u8 d)
{
    Obj *p = player();
    if (p->spr & 0x06) { obj_layer_after(p); return; }
    u8 dst = prop1(OBJ_TX(p) + mdir_dx[d], OBJ_TY(p) + mdir_dy[d]);
    if (dst & 4) {
        if (party_z == 2) p->attr_top = (p->attr_top & 0xcf) | 0x20;
    } else if ((p->attr_top & 0x10) && !(dst & 0x08)) {
        p->attr_top = (p->attr_top & 0xcf) | 0x20;
    }
    if (!(dst & 0x10)) p->attr_btm = (p->attr_btm & 0xcf) | 0x20;
}

static void init_z_level(void)
{
    update_local_tiles();
    Obj *p = player();
    party_low = FALSE;
    if (tile_b8 & 4) {
        party_z = next_z;
        if (party_z == 2) {
            party_low = TRUE;
            p->attr_top = (p->attr_top & 0xcf) | 0x20;
        } else {
            p->attr_top |= 0x30;
        }
        p->attr_btm = (p->attr_btm & 0xcf) | 0x20;
    } else {
        party_z = tile_b8 & 3;
        p->attr_btm = (p->attr_btm & 0xcf) | 0x20;
        p->attr_top = (p->attr_top & 0xcf) | ((tile_b8 & 0x08) ? 0x30 : 0x20);
    }
    p->z = party_z;
}

#define MAX_DOORS 24
static struct { s16 x, y; u8 kind; } doors[MAX_DOORS];
static u16 ndoors;
static const u8 door_tiles1[2] = { 0x04, 0x14 }, door_tiles2[2] = { 0x06, 0x16 };
static const u8 door_tiles3[6] = { 0x08, 0x09, 0x0a, 0x18, 0x19, 0x1a };

static void draw_door(s16 x, s16 y, u8 kind)
{
    const u8 *t = kind == 0 ? door_tiles1 : kind == 1 ? door_tiles2 : door_tiles3;
    u16 w = kind == 2 ? 3 : 1;
    for (u16 j = 0; j < 2; j++)
        for (u16 i = 0; i < w; i++) map_set_bg(0, x + i, y + j, t[j * w + i]);
}

static bool check_door(Obj *p)
{
    if ((tile_b8 & 4) && party_z == 2) return FALSE;
    if (p->facing & 1) return FALSE;
    s16 tx = OBJ_TX(p), ty = OBJ_TY(p);
    s16 y0 = p->facing == DIR_UP ? ty - 2 : ty;
    u8 t = orig_tile(tx, p->facing == DIR_UP ? ty - 1 : ty + 1);
    s16 x0 = tx;
    u8 kind;
    if (t == 0x15) kind = 0;
    else if (t == 0x17) kind = 1;
    else if (t == 0x1c) { kind = 2; x0--; }
    else return FALSE;
    if (md->tileprop[t] == 0xf7 || !(md->tileprop[t] & 0x20)) return FALSE;
    if (objmap[map_cell(tx, y0 + 1)] != 0xff) return FALSE;
    if (ndoors < MAX_DOORS) doors[ndoors++] = (typeof(doors[0])) { x0, y0, kind };
    draw_door(x0, y0, kind);
    sound_sfx(0x2c);
    return TRUE;
}

extern u8 treasure_bits[64];
u16 found_item, found_gil;

u8 box_group;
static void check_treasure(Obj *p)
{
    if (dlg_state != DLG_CLOSED || event_running()) return;
    if ((tile_b8 & 4) && party_z == 2) return;
    if (!(pad_latched & BTN_CONFIRM)) return;
    static const s8 ox[4] = { 0, 1, 0, -1 }, oy[4] = { -1, 0, 1, 0 };
    s16 fx = (OBJ_TX(p) + ox[p->facing]) & (md->w1 - 1), fy = (OBJ_TY(p) + oy[p->facing]) & (md->h1 - 1);
    if (objmap[map_cell(fx, fy)] != 0xff) return;
    for (u16 k = 0; k < cur->ntreasure; k++) {
        const MapTreasure *t = &cur->treasure[k];
        if (t->x != fx || t->y != fy) continue;
        if (treasure_bits[t->bit >> 3] & (1 << (t->bit & 7))) return;
        treasure_bits[t->bit >> 3] |= 1 << (t->bit & 7);
        bool monster = t->dlg == 0xffff;
        if (monster) box_group = t->item;
        gil = min(gil + t->gil, 9999999);
        found_gil = t->gil;
        if (t->item != 0xff && !monster) add_item(t->item);
        p->move_saved = p->move;
        p->move = (p->move & 0xf0) | MOVE_ACTIVE;
        close_title();
        if (orig_tile(fx, fy) == 0x13) { map_set_bg(0, fx, fy, 0x12); sound_sfx(0xa6); }
        else sound_sfx(0x1b);
        if (monster) event_start(EV_TREASURE_MONSTER);
        else dlg_open_id(0xffff, t->dlg);
        return;
    }
}

static void init_treasures(void)
{
    for (u16 k = 0; k < cur->ntreasure; k++) {
        const MapTreasure *t = &cur->treasure[k];
        if ((treasure_bits[t->bit >> 3] & (1 << (t->bit & 7))) && orig_tile(t->x, t->y) == 0x13) {
            u16 i = t->y * md->w1 + t->x;
            map_lo1[i] = 0x12;
            map_hi1[i >> 3] &= ~(1 << (i & 7));
        }
    }
}

static void check_npcs(Obj *p)
{
    if (event_running() || OBJ_TYPE(p) != MOVE_USER || dlg_state != DLG_CLOSED) return;
    if (!(pad_latched & BTN_CONFIRM)) return;
    static const s8 ox[4] = { 0, 1, 0, -1 }, oy[4] = { -1, 0, 1, 0 };
    s16 fx = OBJ_TX(p) + ox[p->facing], fy = OBJ_TY(p) + oy[p->facing];
    u8 m = objmap[map_cell(fx, fy)];
    Obj *t = NULL;
    if (m != 0xff && (m >> 1) != obj_index(p)) {
        t = &obj[m >> 1];
        if (t->move & 0x40) return;
        u8 b = tile_b8 & 7;
        bool ok;
        if (b == 1) ok = (t->z & 7) != 2;
        else if (b == 2) ok = (t->z & 2) != 0;
        else if (b == 3) ok = !(t->z & 4);
        else ok = party_z == t->z || (party_z == 1 && (t->z & 4));
        if (!ok) t = NULL;
    }
    if (!t) {
        u8 pr = prop1(fx, fy);
        if (pr == 0xf7 || (pr & 7) != 7) return;
        m = objmap[map_cell(fx + ox[p->facing], fy + oy[p->facing])];
        if (m == 0xff) return;
        t = &obj[m >> 1];
    }
    if (OBJ_TYPE(t) == MOVE_ACTIVE) return;
    t->move_saved = t->move;
    t->spr = (t->spr & 0xe7) | (t->facing << 3);
    if (!(t->move & 0x20)) {
        t->facing = (p->facing + 2) & 3;
        t->next = obj_stop_frame[t->facing];
    }
    t->move = (t->move & 0xf0) | MOVE_ACTIVE;
    event_start(t->event);
    p->move_saved = p->move;
    p->move = MOVE_ACTIVE;
    close_title();
}

static const u8 dir_bit[4] = { 0x08, 0x01, 0x04, 0x02 };
static u8 field_equip_fx(void)
{
    u8 fx = 0;
    for (u16 c = 0; c < NUM_CHARS; c++) {
        if (!(obj[c].flags & 0x40) || (obj[c].flags & 7) != cur_party) continue;
        for (const u8 *e = &chars[c].weapon; e <= &chars[c].relic2; e++)
            if (*e != 0xff) fx |= item_prop[*e * 30 + 5];
    }
    return fx;
}

static u8 walk_speed(const Obj *p)
{
    (void)p;
    if (switch_on(0x1c1)) return 2;
    if (!(cfg_ctrl & CFG_DASH_OFF) && !(pad & BUTTON_B)) return 3;
    return (field_equip_fx() & 0x20) ? 3 : 2;
}

static bool check_player_move(Obj *p, u8 d)
{
    p->speed = walk_speed(p);
    s16 tx = OBJ_TX(p), ty = OBJ_TY(p);
    s16 nx = tx + mdir_dx[d], ny = ty + mdir_dy[d];
    u8 dst = prop1(nx, ny);
    if (!(tile_b9 & dir_bit[d - 1])) return FALSE;
    if ((dst & 7) == 7) return FALSE;
    if (tile_b8 & 4) {
        if (party_z & 1) { if (dst & 2) return FALSE; }
        else if (dst & 1) return FALSE;
    } else if ((dst & 3) != 3) {
        if ((tile_b8 & 3) == 3) { if (dst & 4) return FALSE; }
        else if (((tile_b8 & 3) ^ 3) & dst) return FALSE;
    }
    u16 c = map_cell(nx, ny);
    if (objmap[c] != 0xff) {
        if (!(dst & 4)) return FALSE;
        u8 b = tile_b8 & 7;
        if (b == 1) return FALSE;
        if (b != 2 && party_z != 2) return FALSE;
    }
    if (!((dst & 4) && party_z == 2)) objmap[c] = obj_index(p) * 2;
    if ((tile_b8 & 7) < 3) party_z = tile_b8 & 3;
    sprite_priority_before(d);
    layer_priority_before(d);
    p->mdir = d;
    return TRUE;
}

u16 pad_latched;

void update_player_movement(Obj *p)
{
    update_local_tiles();
    sprite_priority_after();
    layer_priority_after();
    p->vx = p->vy = 0;
    bgs[0].mspd_x = bgs[0].mspd_y = bgs[1].mspd_x = bgs[1].mspd_y = 0;
    p->spr |= 1;
    p->z = party_z;
    if (user_control_off || map_load_pending || collision_pending) goto no_move;
    if (!((tile_b8 & 4) && party_z == 2) && (tile_b8 & 0xc0)) {
        s16 tx = OBJ_TX(p), ty = OBJ_TY(p);
        u8 d = 0;
        if (pad & BUTTON_RIGHT) {
            p->facing = DIR_RIGHT;
            if (!(tile_b8 & 0x80)) {
                u8 t = prop1(tx + 1, ty - 1);
                if (t != 0xf7 && (t & 0x40)) d = 5;
            } else {
                u8 t = prop1(tx + 1, ty + 1);
                if (t != 0xf7 && (t & 0x80)) d = 6;
            }
        } else if (pad & BUTTON_LEFT) {
            p->facing = DIR_LEFT;
            if (tile_b8 & 0x80) {
                u8 t = prop1(tx - 1, ty - 1);
                if (t != 0xf7 && (t & 0x80)) d = 8;
            } else {
                u8 t = prop1(tx - 1, ty + 1);
                if (t != 0xf7 && (t & 0x40)) d = 7;
            }
        }
        if (d) {
            p->mdir = d;
            if (!(tile_b8 & 4) && (tile_b8 & 3) != 3) party_z = tile_b8 & 3;
            sprite_priority_before(d);
            layer_priority_before(d);
            p->speed = walk_speed(p);
            obj_calc_move(p);
            update_scroll_rate(p);
            field_ovl_update();
            entrances_off = FALSE;
            party_stepped();
            p->steps = 1;
            return;
        }
    }
    {
        u8 d = 0;
        if (pad & BUTTON_RIGHT) { p->next = 0x47; p->facing = DIR_RIGHT; d = 2; }
        else if (pad & BUTTON_LEFT) { p->next = 0x07; p->facing = DIR_LEFT; d = 4; }
        else if (pad & BUTTON_UP) { p->next = 0x04; p->facing = DIR_UP; d = 1; }
        else if (pad & BUTTON_DOWN) { p->next = 0x01; p->facing = DIR_DOWN; d = 3; }
        if (d && !check_door(p) && check_player_move(p, d)) {
            obj_calc_move(p);
            update_scroll_rate(p);
            entrances_off = FALSE;
            party_stepped();
            p->steps = 1;
            field_ovl_update();
            check_npcs(p);
            pad_latched = 0;
            return;
        }
    }
no_move:
    p->mdir = 0;
    p->steps = 0;
    field_ovl_update();
    check_npcs(p);
    check_treasure(p);
    pad_latched = 0;
}

void push_party_map(void) { }

void check_entrances(void)
{
    extern volatile u8 dbg_no_demo_end;
    if (DEMO_END_ON_LOAD == 2 && cur_map_id == DEMO_END_MAP && !map_load_pending && !event_running() &&
        dlg_state == DLG_CLOSED && !DBGV(dbg_no_demo_end)) { extern void demo_end_card(void); demo_end_card(); return; }
    if (map_load_pending || entrances_off || battle_pending || event_running()) return;
    Obj *p = player();
    if ((OBJ_PX(p) | OBJ_PY(p)) & 15) return;
    if ((tile_b8 & 4) && party_z != 1) return;
    s16 tx = OBJ_TX(p), ty = OBJ_TY(p);
    for (u16 i = 0; i < cur->nent; i++) {
        const MapEntrance *e = &cur->ent[i];
        if (tx < e->x || ty < e->y || tx >= e->x + e->w || ty >= e->y + e->h) continue;
        on_trigger = TRUE;
        if (e->flags & ENT_SET_PARENT)
            parent = (struct parent_map) { cur_map_id, tx, ty, p->mdir ? p->mdir - 1 : p->facing };
        static const s8 dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
        if (e->dest == AREA_WORLD) {
            if (DEMO_END_ON_LOAD == 0 && cur_map_id == DEMO_END_MAP) { extern void demo_end_card(void); demo_end_card(); return; }
            fade_out(0x10);
            while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
            autosave_req = TRUE; autosave_song = song_cur;
            world_run(e->dx, e->dy, ENT_FACING(e->flags));
            pop_char_flags();
            return;
        }
        if (e->dest == AREA_PARENT && parent.map < 3) {
            u8 f = (parent.facing & 3) ^ 2;
            fade_out(0x10);
            while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
            autosave_req = TRUE; autosave_song = song_cur;
            world_run(parent.x + dx[f], parent.y + dy[f], f);
            pop_char_flags();
            return;
        }
        if (e->dest == AREA_PARENT) {
            u8 f = (parent.facing & 3) ^ 2;
            next_map = parent.map;
            next_x = parent.x + dx[f];
            next_y = parent.y + dy[f];
            next_facing = f;
        } else {
            next_map = game_maps[e->dest].id;
            next_x = e->dx;
            next_y = e->dy;
            next_facing = ENT_FACING(e->flags);
        }
        next_title = (e->flags & ENT_TITLE) != 0;
        next_z = (e->flags & ENT_LOWER) ? 2 : 1;
        fade_out(0x10);
        map_flags = 0x80;
        map_load_pending = TRUE;
        autosave_req = TRUE;
        autosave_song = song_cur;
        return;
    }
}

FieldTimer field_timer[4];

void dec_timers(void)
{
    for (u16 i = 0; i < 4; i++) if (field_timer[i].n) field_timer[i].n--;
}
void dec_timers_menu_battle(void)
{
    extern u8 battle_switches[];
    u8 s = battle_switches[8] & 0x9f;
    if (field_timer[0].flags & 0x10) s |= 0x40;
    for (u16 i = 0; i < 4; i++) {
        FieldTimer *t = &field_timer[i];
        if (t->flags & 0x80) continue;
        if (t->n) t->n--;
        else if (t->flags & 0x20) s |= 0x20;
    }
    battle_switches[8] = s;
}

#define T_TIMER (TILE_FONT_INDEX + 85)
static bool timer_tiles;
void timer_tiles_reset(void) { timer_tiles = FALSE; }
void timer_digits(u8 *d)
{
    u16 s = divu_hw(field_timer[0].n, 60);
    u16 m = divu_hw(s, 60);
    s -= (u16)mulu_hw(m, 60);
    d[0] = divu_hw(m, 10); d[1] = m - (u16)mulu_hw(d[0], 10);
    d[2] = divu_hw(s, 10); d[3] = s - (u16)mulu_hw(d[2], 10);
    if (d[0] > 9) d[0] = 9;
}
u16 timer_draw(u16 n, s16 x, s16 y, const u8 *d, u16 pal)
{
    if (!timer_tiles) { VDP_loadTileData(ui_timer_tiles, T_TIMER, 11, DMA_QUEUE); timer_tiles = TRUE; }
    static const u8 xs[5] = { 0, 8, 24, 32, 16 };
    for (u16 k = 0; k < 5 && n < 64; k++) {
        u8 g = k < 4 ? d[k] : 10;
        if (g == 0xff) continue;
        VDP_setSpriteFull(n, x + xs[k], y, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(pal, 1, 0, 0, T_TIMER + g), n + 1);
        n++;
    }
    return n;
}
u16 timer_sprites(u16 n)
{
    if (!(field_timer[0].flags & 0x40)) return n;
    u8 d[4];
    timer_digits(d);
    return timer_draw(n, 200, 204, d, PAL1);
}

void check_timer(void)
{
    if (map_load_pending || event_running()) return;
    Obj *p = player();
    for (u16 i = 0; i < 4; i++) {
        FieldTimer *t = &field_timer[i];
        if (t->n || !t->ev) continue;
        if (!OBJ_ON_TILE(p)) return;
        u32 a = t->ev;
        t->ev = 0;
        event_start(a);
        p->move_saved = p->move;
        p->move = (p->move & 0xf0) | MOVE_ACTIVE;
        close_title();
        return;
    }
}

void check_event_triggers(void)
{
    if (map_load_pending || event_running()) return;
    Obj *p = player();
    if (!OBJ_ON_TILE(p) || OBJ_TYPE(p) != MOVE_USER) return;
    s16 tx = OBJ_TX(p), ty = OBJ_TY(p);
    for (u16 i = 0; i < cur->ntrig; i++) {
        const u8 *t = &cur->trig[i * 5];
        if (t[0] != tx || t[1] != ty) continue;
        p->vx = p->vy = 0;
        p->mdir = 0;
        on_trigger = TRUE;
        event_start(t[2] | (t[3] << 8) | ((u32)t[4] << 16));
        p->move_saved = p->move;
        p->move = (p->move & 0xf0) | MOVE_ACTIVE;
        update_scroll_rate(p);
        close_title();
        return;
    }
}

#define COL_GROUP 16
static void tiles_col_dma_from(const u8 *s, u16 tile, u16 n)
{
    for (u16 j = 0; j < n; j += COL_GROUP, s += COL_GROUP * 32) {
        u16 m = min(COL_GROUP, n - j), a = (tile + j) * 32;
        DMA_doDma(DMA_VRAM, (void *)s, a, m * 8, 4);
        DMA_doDma(DMA_VRAM, (void *)(s + m * 16), a + 2, m * 8, 4);
    }
    VDP_setAutoInc(2);
}
void tiles_col_dma(u16 tile, u16 n)
{
    tiles_col_dma_from(arena, tile, n);
}
static void tiles_block(u16 k)
{
    const u8 *dict = tile_dicts[cur->page];
    if (!md->piece) { tilelz_unpack(md->tiles[k], arena, dict); return; }
    const u8 *const *p = md->tiles + k * (TILE_BLOCK / 16);
    u16 n = min(TILE_BLOCK, md->ntiles + md->nres - k * TILE_BLOCK);
    for (u8 *d = arena; ; d += 16 * 32) {
        tilelz_unpack(*p++, d, dict);
        if (n <= 16) break;
        n -= 16;
    }
}

void field_load_map(void)
{
    u16 id = next_map & 0x1ff;
    if (DBGV(dbg_dice)) rng_f = dbg_dice + id;
    mosaic_off();
    hud_wave(FALSE, 0);
    if (DEMO_END_ON_LOAD == 1 && id == DEMO_END_MAP) { extern void demo_end_card(void); demo_end_card(); return; }
#ifndef DEMO
    if (id == 2 && !reload_same_map) {
        map_load_pending = FALSE;
        trench_run(next_x, next_y);
        pop_char_flags();
        return;
    }
#endif
    if (id == 0 && (map_flags & 3) == 1 && event_running() && !reload_same_map) {
        map_load_pending = FALSE;
        obj_reset_vram();
        obj_field_pals();
        world_flight(next_x, next_y);
        pop_char_flags();
        return;
    }
    if (id < 3 && !reload_same_map) {
        map_load_pending = FALSE;
        obj_reset_vram();
        obj_field_pals();
        extern u8 world_vehicle_next;
        world_vehicle_next = map_flags & 3;
        world_run(next_x, next_y, next_facing);
        pop_char_flags();
        return;
    }
    mosaic_off();
    s16 idx = game_map_index(id);
    if (idx < 0) {
        extern volatile u16 dbg_map_bad;
        if (DBG && !dbg_map_bad) dbg_map_bad = id + 1;
        idx = game_map_index(0x14);
    }
    bool same = reload_same_map;
    screen_off();
    SYS_disableInts();
    close_title();
    brightness = 0;
    if (!same) {
        cur_map_index = idx;
        cur_map_id = id;
        cur = &game_maps[idx];
        md = cur->data;
    }
    bank7_set(cur->page);
    fmt_pool = fmt_tabs[cur->page][0];
    fmt_ids = fmt_tabs[cur->page][1];
    if (!same) {
        ndoors = 0;
        memset(fire_lit, 0, sizeof(fire_lit)); fire_new = TRUE;
        entrances_off = TRUE;
        game_frame = 0;
    }
    obj_sort();
    if (!same) {
        Obj *p = player();
        p->x = (s32)(next_x * 16) << 8;
        p->y = (s32)(next_y * 16) << 8;
    }
    if (!same || !(map_flags & 0x20)) calc_scroll_range();
    s16 sx = next_x, sy = next_y;
    if (same && !reload_centre) { sx = (s16)((bgs[0].pos_x >> 8) / 16) + 7; sy = (s16)((bgs[0].pos_y >> 8) / 16) + 7; }
    if (scroll_max_x >= 0) {
        sx = clamp(sx, scroll_min_x, scroll_max_x);
        sy = clamp(sy, scroll_min_y, scroll_max_y);
    }
    s32 keep_x = bgs[0].pos_x, keep_y = bgs[0].pos_y;
    const s8 *px = (const s8 *)0;
    (void)px;
    bg2_mult_x = cur->bg2_mult_x;
    bg2_mult_y = cur->bg2_mult_y;
    bg2_auto_x = cur->bg2_auto_x * 16;
    bg2_auto_y = cur->bg2_auto_y * 16;
    init_scroll_pos(sx, sy);
    if (same && !reload_centre) {
        s32 dx = keep_x - bgs[0].pos_x, dy = keep_y - bgs[0].pos_y;
        bgs[0].pos_x = bgs[2].pos_x = keep_x; bgs[0].pos_y = bgs[2].pos_y = keep_y;
        bgs[1].pos_x = (bgs[1].pos_x + (dx >> 4) * bg2_mult_x) & (((s32)md->w2 * 16 << 8) - 1);
        bgs[1].pos_y = (bgs[1].pos_y + (dy >> 4) * bg2_mult_y) & (((s32)md->h2 * 16 << 8) - 1);
    }

    if (!event_running()) { extern void get_top_char(void); get_top_char(); }

    u16 nall = md->ntiles + md->nres, fs = nall - md->nfont;
    if (T_MAP + fs > T_UI) SYS_die("map tiles reach the window tiles");
    if (md->nfont && T_MAP + MAP_FONT_REL != TILE_FONT_INDEX + 1) SYS_die("animation frames: the font's space moved");
    for (u16 k = 0; k * TILE_BLOCK < nall; k++) {
        u16 at = k * TILE_BLOCK, n = min(TILE_BLOCK, nall - at);
        u16 lo = fs <= at ? 0 : min(n, fs - at);
        tiles_block(k);
        if (lo) tiles_col_dma(T_MAP + at, lo);
        if (n > lo) tiles_col_dma_from(arena + lo * 32, T_MAP + MAP_FONT_REL + at + lo - fs, n - lo);
    }
    mos_edges();
    aplib_fast(md->map1, map_lo1);
    aplib_fast(md->hi1, map_hi1);
    aplib_fast(md->map2, map_lo2);
    aplib_fast(md->hi2, map_hi2);
    field_ovl_clear();
    layers[0] = (Layer) { BG_A, md->fmt1, map_lo1, map_hi1, md->w1, md->h1, 0, 0, -1000, -1000 };
    layers[1] = (Layer) { BG_B, md->fmt2, map_lo2, map_hi2, md->w2, md->h2, 0, 0, -1000, -1000 };
    init_treasures();
    timer_tiles_reset();
    for (u16 i = 0; i < ndoors; i++) draw_door(doors[i].x, doors[i].y, doors[i].kind);
    init_anims();
    rain_init();
    fl_target = fl_r = 0; fl_drawn = FALSE;
    for (u16 i = 0; i < MAX_PALANIM; i++) palanim_count[i] = palanim_step[i] = 0;

    memset(pal_cur, 0, sizeof(pal_cur));
    memcpy(pal_cur, md->pal, md->npals * 16 * 2);
    pal_cur[16 + UI_SHADOW] = UI_COL_BLACK; pal_cur[16 + UI_TEXT] = UI_COL_WHITE;
    pal_cur[16 + UI_GREY] = UI_COL_GREY; pal_cur[16 + UI_FILL] = UI_COL_FILL;
    ui_pal_set(PAL1);
    obj_reset_vram();
    obj_reset_pal_slots();
    obj_field_pals();
    pal_reload();
    dlg_init();

    switch_set(0x1b6, TRUE);
    memset(objmap, 0xff, md->w1 * md->h1);
    if (!same) {
        event_bits[0x3e] = event_bits[0x3f] = 0;
        obj_init_npcs();
        obj_init_player();
        switch_set(0x1b6, FALSE);
    }
    obj_init_npc_map();
    SYS_enableInts();

    if (map_flags & 0x80) {
        u32 init = cur->init_event;
        if (ff6_event[init] != 0xfe) {
            event_push_startup(init);
            for (u16 guard = 0; guard < 2000 && user_control_off; guard++) {
                event_exec();
                if (!user_control_off) break;
                obj_update_actions();
                obj_move_all();
                game_frame++;
            }
        }
    }
    u8 next_song = map_song_off ? 0 : switch_on(0x1cc) ? song_map : cur->song;
    autosave_due(same, next_song, cur_map_id);
    if (!(map_flags & 0x40)) fade_in(0x10);
    init_z_level();
    field_ovl_update();
    if (map_song_off) map_song_off = FALSE;
    else if (switch_on(0x1cc)) { if (song_map != song_cur) sound_play_song(song_map, 0); }
    else if (cur->song) { SONG_PT_KEEP(cur->song); sound_play_song(song_map = cur->song, 0); }
    map_flags = 0;
    reload_same_map = reload_centre = FALSE;
    map_load_pending = FALSE;
    if (field_menu_event) {
        Obj *p = player();
        p->move_saved = p->move;
        p->move = (p->move & 0xf0) | MOVE_ACTIVE;
        event_start(field_menu_event);
        field_menu_event = 0;
    }
    map_redraw();
    for (u16 i = 0; i < nactive; i++) {
        Obj *o = &obj[active[i]];
        obj_update_frame(o);
        o->frame = o->next;
    }
    obj_draw_all();
    field_present();
    screen_update();
    SYS_doVBlankProcess();
    hud_wave(cur->prop_flags >> 4 & 1, layers[0].cam_y);
    while (vcount() < 224) {}
    VDP_setEnable(TRUE);
    if (next_title && cur->title != MAP_NO_TITLE) show_title(game_texts[cur->title]);
    next_title = FALSE;
}

void autosave_due(bool same, u8 next_song, u16 map_id)
{
    if (!autosave_req) return;
    autosave_req = FALSE;
    bool timer_on = FALSE;
    for (u16 i = 0; i < 4; i++) if (field_timer[i].n || field_timer[i].ev) timer_on = TRUE;
    bool song_new = (next_song && sound_song_changes(next_song)) || (song_cur && song_cur != autosave_song);
    u8 why = (same ? 1 : 0) | ((cfg_menu & CFG_AUTOSAVE_OFF) ? 2 : 0)
        | (steps_taken - autosave_steps < AUTOSAVE_STEPS ? 4 : 0) | (!song_new ? 8 : 0)
        | (event_running() && !event_startup_pending() ? 16 : 0) | (user_control_off ? 32 : 0)
        | (dlg_state != DLG_CLOSED || party_slot[0] == OBJ_NONE ? 64 : 0) | (!autosave_map_ok(map_id) || timer_on ? 128 : 0);
    extern volatile u8 dbg_autosave_why;
    if (DBG) dbg_autosave_why = why;
    if (why) return;
    u8 restart = next_song ? 0 : song_cur;
    sound_stop_song();
    autosave();
    if (restart) sound_play_song(restart, 0);
}

bool autosave_map_ok(u16 id)
{
    if ((id >= 0x84 && id <= 0x99) || (id >= 0x106 && id <= 0x112)) return FALSE;
    return id != DEMO_END_MAP;
}

void field_init(void)
{
    VDP_setScreenWidth256();
    VDP_setPlaneSize(64, 32, TRUE);
}

extern u8 party_zs[8];
static void change_party(void)
{
    party_zs[cur_party & 7] = party_z;
    Obj *t;
    for (u16 tries = 0; tries < 3; tries++) {
        cur_party = cur_party == 3 ? 1 : cur_party + 1;
        t = NULL;
        for (u16 c = 0; c < 16; c++)
            if ((obj[c].flags & OBJ_ENABLED) && (obj[c].flags & 7) == cur_party &&
                (!t || (obj[c].flags & 0x18) < (t->flags & 0x18))) t = &obj[c];
        if (t) break;
    }
    Obj *p = player();
    if (!t || t == p) return;
    party_slot[1] = party_slot[2] = party_slot[3] = OBJ_NONE;
    t->move = t->move_saved = p->move;
    p->move = p->move_saved = 0;
    p->spr = (p->spr & 0xe7) | ((p->facing & 3) << 3);
    party_slot[0] = obj_index(t);
    next_x = OBJ_TX(t);
    next_y = OBJ_TY(t);
    if (t->map == cur_map_id) { reload_same_map = TRUE; reload_centre = TRUE; }
    else { next_map = t->map; next_facing = t->facing; }
    map_flags = 0x80;
    fade_out(0x10);
    map_load_pending = TRUE;
    next_z = party_zs[cur_party] & 3;
}

void field_switch_party(void)
{
    if (!switch_on(0x1ce) || map_load_pending || collision_pending || event_running()) return;
    if (!OBJ_ON_TILE(player())) return;
    change_party();
}

void restore_default_party(void)
{
    extern u8 default_party;
    if (!default_party || default_party == cur_party) return;
    cur_party = default_party - 1;
    change_party();
}

void mos_pixelate(u32 *dst, const u32 *src, u32 n, u32 s);
void mos_pixcol(u8 *dst, const u8 *src, u32 n, u32 s);

#define MOS_SLOTS   255
#define MOS_LIST    ((u16 *)(arena + TILE_BLOCK * 32))
#define MOS_BITS    (arena + TILE_BLOCK * 32 + MOS_SLOTS * 2)
#define MOS_MAXT    800
#define MOS_STAGE   160
#define MOS_REV     (arena + MOS_STAGE * 32)
static u16 mos_n;
static bool mos_seen;
static bool mos_pxok;
static bool mos_exp;

static bool mos_grid;
static volatile u8 mos_pend;
static void mos_vint_in(void);
static void mos_frame(void)
{
    sfx_update();
    screen_update();
    if (mos_pend == 1 && !mos_grid) SYS_setVIntCallback(mos_vint_in);
    SYS_doVBlankProcess();
}

static bool mos_late(u16 from)
{
    u16 v = GET_VCOUNTER;
    return v >= from && v < 224;
}

void mos_visrow(u8 *bits, u8 *seen, const MosQRow *r, u32 nt);

static void mos_visible(u8 *bits, u16 nt)
{
    for (u16 p = 0; p < 2; p++) {
        const Layer *l = &layers[p];
        MosQRow r = { l->lo, l->hi, l->fmt, 0, (l->cam_x >> 4) & (l->w - 1), l->w - 1, VIS_MW - 1, 0, 0 };
        memset(arena, 0, 512);
        for (u16 j = 0; j < VIS_MH; j++) {
            r.ibase = (((l->cam_y >> 4) + j) & (l->h - 1)) * l->w;
            mos_visrow(bits, arena, &r, nt);
        }
    }
}

static bool mosaic_grab(void)
{
    u16 nt = md->ntiles;
    u8 *bits = MOS_BITS;
    memset(bits, 0, (nt + 15) >> 4 << 1);
    mos_visible(bits, nt);
    u16 n = 0;
    for (u16 t = 0; t < nt; t++) {
        if (!bits[t >> 3]) { t |= 7; continue; }
        if (!(bits[t >> 3] & (1 << (t & 7)))) continue;
        if (n == MOS_SLOTS) return FALSE;
        MOS_LIST[n++] = t;
    }
    u32 *o = (u32 *)objmap;
    for (u16 j = 0; j < n; j++, o += 8) {
        SYS_disableInts();
        u16 a = (T_MAP + MOS_LIST[j]) * 32;
        *(vu32 *)VDP_CTRL_PORT = ((u32)(a & 0x3fff) << 16) | (a >> 14);
        for (u16 r = 0; r < 8; r++) o[r] = *(vu32 *)VDP_DATA_PORT;
        SYS_enableInts();
        MOS_LIST[j] |= (o[0] >> 28) << 12;
    }
    mos_n = n;
    return TRUE;
}

static void mosaic_shown(u16 s)
{
    mos_exp = mos_pxok = FALSE;
    for (u16 j0 = 0; j0 < mos_n; ) {
        u32 *d = (u32 *)arena, *run = d;
        u16 runs = 0, first = 0, len = 0, j = j0;
        u16 room = min(MOS_STAGE, (DMA_getMaxTransferSize() - DMA_getQueueTransferSize() - 768) / 32);
        u16 cnt = min(room, mos_n - j0);
        const u32 *t = (const u32 *)objmap + j0 * 8;
        if (s == 1) memcpy(d, t, cnt * 32);
        else mos_pixelate(d, t, cnt, s);
        for (; j < mos_n && j - j0 < cnt && runs < 60; j++, d += 8) {
            u16 tile = MOS_LIST[j] & 0x7ff;
            if (len && tile == first + len) len++;
            else {
                if (len) { DMA_queueDma(DMA_VRAM, run, (T_MAP + first) * 32, len * 16, 2); runs++; }
                run = d; first = tile; len = 1;
            }
        }
        DMA_queueDma(DMA_VRAM, run, (T_MAP + first) * 32, len * 16, 2);
        j0 = j;
        if (j0 < mos_n) mos_frame();
    }
}

#define MOS_GRID_MIN 7
#define T_EDGE0     (0xd800 / 32)
#define T_EDGE1     (0xf680 / 32)
#define EDGE_BASE(h) ((h) <= 4 ? T_EDGE0 + ((h) - 1) * 16 : T_EDGE1 + ((h) - 5) * 16)
#define MOS_VS_N    38
#define MOS_LAT_W   33
#define MOS_LAT_H   29
#define MOS_VS(k)   ((u16 *)(arena + ARENA_SIZE) - (2 - (k)) * MOS_VS_N)
#define MOS_LAT     (arena + ARENA_SIZE - 4 * MOS_VS_N - MOS_LAT_W * MOS_LAT_H)
#define MOS_WORDS   ((u16 *)(arena + 4096))
_Static_assert(4096 + MOS_LAT_W * MOS_LAT_H * 2 <= TILE_BLOCK * 32, "MOS_WORDS");
_Static_assert(TILE_BLOCK * 32 + MOS_SLOTS * 2 + MOS_MAXT / 8 <= ARENA_SIZE - 4 * MOS_VS_N - MOS_LAT_W * MOS_LAT_H &&
               MOS_STAGE * 32 + MOS_MAXT <= TILE_BLOCK * 32, "mosaic arena");
extern bool btl_curtain_on;
u16 *mos_vs_live;
void mos_hint(void);
static bool mos_grid;
static u8 mos_lat_j;
static bool mos_shown_ok;
static u8 mos_vs_k, mos_tile_s = 1;
static volatile u8 mos_pend;
static u8 mos_sub8;
static u16 mos_reg2, mos_reg16;

static void mos_edges(void)
{
    u32 *d = (u32 *)arena;
    for (u16 h = 1; h < 8; h++)
        for (u16 c = 0; c < 16; c++, d += 8) {
            u32 v = (c * 0x11111111u) >> (h * 4);
            for (u16 r = 0; r < 8; r++) d[r] = v;
        }
    VDP_loadTileData((const u32 *)arena, T_EDGE0, 64, DMA);
    VDP_loadTileData((const u32 *)arena + 64 * 8, T_EDGE1, 48, DMA);
}

static void mos_begin(void)
{
    mos_sub8 = 0;
    for (u16 i = 1; i < 64; i++)
        if ((i & 15) && pal_cur[i] == pal_cur[0]) { mos_sub8 = (i >> 4) << 5 | (i & 15); break; }
    mos_lat_j = 0;
    mos_exp = mos_pxok = FALSE;
}

typedef struct { u16 voff, vsh, roff, rsh; } MosPx;
_Static_assert(VIS_MW == 17 && sizeof(MosQRow) == 26 && sizeof(MosPx) == 8, "mosaic.s layout");
static const u8 mos_ox[2][8] = { { 0, 3, 0, 7, 0, 1, 0, 5 }, { 5, 2, 7, 4, 1, 6, 3, 0 } };
#define MOS_PX      ((MosPx (*)[2][16][4])(arena + 512))
void mos_latmix(u8 *out, const u16 *qa, const u16 *qb, const MosPx *pa, const MosPx *pb, u32 sub8);
void mos_latmix_ram(u8 *out, const u16 *qa, const u16 *qb, const MosPx *pa, const MosPx *pb, u32 sub8, const u8 *rev, const u8 *copies);
void mos_words(u16 *d, const u8 *lat, const u16 *xtab, u32 n);
void mos_gridrow(u16 *bm, const u16 *lat, const u16 *cd, u32 nedge);
#define XT(e) (((e) & 15) | (((e) << 8) & 0xe000))
#define XT4(e) XT(e), XT(e + 1), XT(e + 2), XT(e + 3)
#define XT16(e) XT4(e), XT4(e + 4), XT4(e + 8), XT4(e + 12)
#define XT64(e) XT16(e), XT16(e + 16), XT16(e + 32), XT16(e + 48)
static const u16 mos_xtab[256] = { XT64(0), XT64(64), XT64(128), XT64(192) };

static void mos_lattice(u16 j1)
{
    if (!mos_lat_j && mos_shown_ok) {
        memset(MOS_REV, 0xff, MOS_MAXT);
        for (u16 j = 0; j < mos_n; j++) MOS_REV[MOS_LIST[j] & 0x7ff] = j;
    }
    MosPx *p = MOS_PX[0][0][0];
    if (!mos_lat_j && j1 == MOS_LAT_H) mos_pxok = FALSE;
    if (!mos_pxok) for (u16 o = 0; o < 2; o++)
        for (u16 k = 0; k < 2; k++) {
            u16 y = (layers[k].cam_y + (o ? 5 : 0)) & 7;
            for (u16 i = 0; i < 8; i++) {
                u16 x = (layers[k].cam_x + mos_ox[o][i]) & 7;
                for (u16 f = 0; f < 4; f++, p++) {
                    u16 c = f & 1 ? 7 - x : x, w = (f & 2 ? 7 - y : y) * 4;
                    p->voff = T_MAP * 32 + w + (c >> 2) * 2; p->vsh = (3 - (c & 3)) * 4;
                    p->roff = w + (c >> 1); p->rsh = c & 1 ? 0 : 4;
                }
            }
            memcpy(p, p - 32, 256);
            p += 32;
        }
    mos_pxok = TRUE;
    u16 (*q)[2][34] = (void *)arena;
    u8 *out = MOS_LAT + mos_lat_j * MOS_LAT_W;
    for (u16 j = mos_lat_j; j < j1; j++, out += MOS_LAT_W) {
        const u16 *e[2];
        for (u16 k = 0; k < 2; k++) {
            const Layer *l = &layers[k];
            u16 ty = (l->cam_y >> 3) + j, tx = l->cam_x >> 3;
            if (j == mos_lat_j || !(ty & 1)) {
                MosQRow r = { l->lo, l->hi, l->fmt, ((ty >> 1) & (l->h - 1)) * l->w, (tx >> 1) & (l->w - 1), l->w - 1, VIS_MW - 1, 0, 0 };
                blk_row(q[k][0], q[k][1], &r);
            }
            e[k] = &q[k][ty & 1][tx & 1];
        }
        u16 cx = 7 + ((j + (j >> 2)) & 6);
        if (mos_shown_ok) mos_latmix_ram(out, e[0], e[1], MOS_PX[j & 1][0][cx], MOS_PX[j & 1][1][cx], mos_sub8, MOS_REV, objmap);
        else mos_latmix(out, e[0], e[1], MOS_PX[j & 1][0][cx], MOS_PX[j & 1][1][cx], mos_sub8);
        mos_exp = FALSE;
    }
    mos_lat_j = max(mos_lat_j, j1);
}

static void mos_vint_scroll(void)
{
    *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR(VDP_HSCROLL_TABLE);
    *(vu32 *)VDP_DATA_PORT = 0;
    *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VSRAM_ADDR(0);
    *(vu32 *)VDP_DATA_PORT = (u32)(mos_vs_live[0] + 256) << 16 | mos_vs_live[0];
}
static void mos_vint(void)
{
    game_time_vint();
    mos_vint_scroll();
}

static void mos_vblank(void)
{
    if (mos_pend == 1) {
        mos_vs_k ^= 1;
        mos_vs_live = MOS_VS(mos_vs_k);
        if (!mos_grid) {
            *(vu16 *)VDP_CTRL_PORT = 0x8200 | (0xc000 >> 10);
            *(vu16 *)VDP_CTRL_PORT = 0x9010;
            SYS_setHIntCallback(mos_hint);
            SYS_setVIntCallback(mos_vint);
            VDP_setHIntCounter(5);
            VDP_setHInterrupt(TRUE);
            mos_grid = TRUE;
        }
    } else if (mos_pend == 2) {
        *(vu16 *)VDP_CTRL_PORT = 0x8200 | mos_reg2;
        *(vu16 *)VDP_CTRL_PORT = 0x9000 | mos_reg16;
        VDP_setHInterrupt(FALSE);
        SYS_setHIntCallback(NULL);
        SYS_setVIntCallback(game_time_vint);
        mos_grid = FALSE;
        btl_curtain_on = FALSE;
        hud_on = FALSE;
        hud_resume();
        SYS_setVBlankCallback(NULL);
    }
    mos_pend = 0;
    if (mos_grid) mos_vint_scroll();
}

static void mos_vint_in(void)
{
    game_time_vint();
    SYS_setVIntCallback(game_time_vint);
    if (mos_pend == 1) mos_vblank();
}

static void mos_grid_draw(u16 n)
{
    if (!mos_on) {
        mos_on = TRUE;
        mos_reg2 = VDP_getReg(2);
        mos_reg16 = VDP_getReg(0x10);
        btl_curtain_on = TRUE;
        hud_on = TRUE;
        SYS_setVBlankCallback(mos_vblank);
    }
    mos_lattice(MOS_LAT_H);
    if (!mos_exp) { mos_words(MOS_WORDS, MOS_LAT, mos_xtab, MOS_LAT_W * MOS_LAT_H); mos_exp = TRUE; }
    u16 cd[32 + 3 * 32], ne = 0;
    for (u16 c = 0, b0 = 0, s = n; c < 32; c++) {
        while (s <= c * 8) { b0 = s; s += n; }
        cd[c] = (b0 + 7) >> 3 << 1;
        u16 h = s - c * 8;
        if (h < 8) { u16 *e = &cd[32 + 3 * ne++]; e[0] = c * 2; e[1] = (s + 7) >> 3 << 1; e[2] = EDGE_BASE(h); }
    }
    u16 rows = divu(224 + n - 1, n);
    u16 *bm = (u16 *)arena;
    for (u16 r = 0; r < rows; r++, bm += 32) mos_gridrow(bm, MOS_WORDS + ((r * n + 7) >> 3) * MOS_LAT_W, cd, ne);
    DMA_queueDma(DMA_VRAM, arena, 0xc000, rows * 32, 2);
    DMA_queueDma(DMA_VRAM, arena + 2048, 0xc800, rows * 32, 2);
    u16 *vs = MOS_VS(mos_vs_k ^ 1);
    for (u16 i = 0; i < MOS_VS_N; i++) {
        u16 y = i * 6, k = y / n, b = (k + 1) * n;
        vs[i] = b < y + 7 ? 8 * (k + 1) - b : 8 * k - y;
    }
    mos_pend = 1;
}

static void mos_grid_exit(bool rebuild)
{
    if (!mos_on) return;
    if (rebuild) {
        u16 *m = (u16 *)arena;
        memset(m, 0, 4096);
        Layer *l = &layers[1];
        u32 (*q)[B_MW] = (u32 (*)[B_MW])MOS_LIST;
        for (u16 j = 0; j < B_MH; j++) {
            u16 my = l->drawn_my + j;
            MosQRow r = { l->lo, l->hi, l->fmt, (my & (l->h - 1)) * l->w, l->drawn_mx & (l->w - 1), l->w - 1, B_MW - 1, 0, T_MAP2 };
            blk_row((u16 *)q[0], (u16 *)q[1], &r);
            for (u16 k = 0; k < 2; k++) {
                u32 *row = (u32 *)&m[((my * 2 + k) & 31) * 64], *e = q[k];
                for (u16 i = 0, c = l->drawn_mx & 31; i < B_MW; i++, c = (c + 1) & 31) row[c] = *e++;
            }
        }
        u16 r0 = (l->cam_y >> 3) & 31;
        DMA_queueDma(DMA_VRAM, arena + r0 * 128, 0xc000 + r0 * 128, (32 - r0) * 64, 2);
        if (r0) DMA_queueDma(DMA_VRAM, arena, 0xc000, r0 * 64, 2);
        mos_on = FALSE;
        field_present();
        sfx_update();
        screen_update();
        VDP_waitVInt();
        mos_pend = 2;
        mos_vblank();
        VDP_doVBlankScrollProcess();
        SYS_doVBlankProcessEx(IMMEDIATELY);
        return;
    }
    mos_pend = 2;
    mos_on = FALSE;
    field_present();
}

#define MOS_DIRTY   MOS_BITS
#define MOS_SEND    ((u8 *)MOS_LIST)
static s16 mos_vcam[4];
static bool mos_cam_moved(void)
{
    bool m = FALSE;
    for (u16 p = 0; p < 2; p++) {
        s16 x = layers[p].cam_x >> 4, y = layers[p].cam_y >> 4;
        if (mos_vcam[2 * p] != x || mos_vcam[2 * p + 1] != y) m = TRUE;
        mos_vcam[2 * p] = x; mos_vcam[2 * p + 1] = y;
    }
    return m;
}
#define MOS_PIECE   (arena + (TILE_BLOCK - 2 * COL_GROUP) * 32)
static s16 mos_room(void)
{
    return DMA_getQueueSize() >= DMA_QUEUE_SIZE_DEFAULT - 20 ? 0 : (s16)DMA_getMaxTransferSize() - (s16)DMA_getQueueTransferSize() - 768;
}
static HOT void mosaic_vis(u16 s)
{
    u16 nt = md->ntiles, nb = (nt + 15) >> 4 << 1;
    u8 *send = MOS_SEND, *dirty = MOS_DIRTY;
    if ((mos_cam_moved() || mos_tile_s == 1) && !mos_seen) {
        memset(send, 0, nb);
        if (s > 1) mos_visible(send, nt);
    } else memcpy(send, dirty, nb);
    mos_seen = FALSE;
    for (u16 i = 0; i < nb; i++) {
        u8 d = dirty[i];
        if (s == mos_tile_s) { send[i] &= ~d; dirty[i] = d | send[i]; }
        else if (s > 1) dirty[i] = send[i] |= d;
        else { send[i] = d; dirty[i] = 0; }
    }
    const u8 *dict = tile_dicts[cur->page];
    u8 *w = arena;
    u16 nall = nt + md->nres, blk = 0xffff;
    bool held = FALSE;
    mos_exp = FALSE;
    for (u16 t = 0; t < nt; t += COL_GROUP) {
        u16 v = *(const u16 *)(send + (t >> 3));
        if (!v) continue;
        v = v << 8 | v >> 8;
        const u8 *g;
        bool piece = md->piece;
        if (!piece && t / TILE_BLOCK != blk) {
            if (held) { mos_frame(); held = FALSE; }
            tiles_block(blk = t / TILE_BLOCK);
        }
        while (mos_room() < COL_GROUP * 32 || (piece && w > MOS_PIECE) || (held && mos_late(piece ? 176 : 200))) {
            mos_frame();
            held = FALSE;
            w = arena;
        }
        held = TRUE;
        if (piece) tilelz_unpack(md->tiles[t / 16], MOS_PIECE + COL_GROUP * 32, dict), g = MOS_PIECE + COL_GROUP * 32;
        else g = arena + (t % TILE_BLOCK) * 32;
        u16 up = v << 1, up2 = v << 2, dn = v >> 1, dn2 = v >> 2;
        v |= (up & dn) | (up & dn2) | (up2 & dn);
        if (s > 1) *(u16 *)(dirty + (t >> 3)) |= (u16)(v << 8 | v >> 8);
        u16 m = min(COL_GROUP, nall - t) * 16;
        u16 to = (T_MAP + t) * 32;
        do {
            while (!(v & 1)) { v >>= 1; to += 32; g += 16; }
            u16 c = 0;
            do { v >>= 1; c++; } while (v & 1);
            u16 b = c * 16;
            u8 *d = (u8 *)g, *e = d + m;
            if (piece) { d = w; e = w + b; w = e + b; }
            if (piece || s > 1) { mos_pixcol(d, g, c, s); mos_pixcol(e, g + m, c, s); }
            DMA_queueDmaFast(DMA_VRAM, d, to, b >> 1, 4);
            DMA_queueDmaFast(DMA_VRAM, e, to + 2, b >> 1, 4);
            to += c * 32;
            g += b;
        } while (v);
    }
    if (mos_on) mos_frame();
}

static void mosaic_vis_follow(bool grid_ending)
{
    if ((mos_on && !grid_ending) || mos_shown_ok || mos_tile_s == 1) return;
    for (u16 p = 0; p < 2; p++)
        if (mos_vcam[2 * p] != layers[p].cam_x >> 4 || mos_vcam[2 * p + 1] != layers[p].cam_y >> 4) {
            mosaic_vis(mos_tile_s);
            return;
        }
}

static bool mos_fast;
static void mos_set(u16 n)
{
    if (n >= MOS_GRID_MIN) { mos_grid_draw(n); return; }
    u16 s = n >= 4 ? 4 : n >= 2 ? 2 : 1;
    if (mos_fast && s == 2) s = mos_tile_s == 1 ? 4 : 1;
    if (s != mos_tile_s) {
        if (mos_shown_ok) mosaic_shown(s);
        else mosaic_vis(s);
        mos_tile_s = s;
        if (mos_on && mos_shown_ok) mos_frame();
    } else mosaic_vis_follow(TRUE);
    mos_grid_exit(TRUE);
}

void field_battle_mosaic(void)
{
    mos_shown_ok = mosaic_grab();
    mos_seen = !mos_shown_ok;
    mos_fast = !mos_shown_ok;
    mos_begin();
    mos_tile_s = 1;
    while (mos_lat_j < MOS_LAT_H) { mos_lattice(min(mos_lat_j + 2, MOS_LAT_H)); if (mos_late(150)) mos_frame(); }
    u32 t0 = vtimer;
    u16 cur = 1;
    while (TRUE) {
        u32 f = vtimer - t0;
        if (f >= 32) break;
        u16 n = f < 2 ? 1 : f < 5 ? 2 : f < 7 ? 4 : f < 12 ? 7 : f < 16 ? 8 : 9 + (f - 16) / 2;
        if (n != cur) { mos_set(n); cur = n; }
        if (mos_lat_j < MOS_LAT_H && mos_shown_ok) mos_lattice(min(mos_lat_j + 4, MOS_LAT_H));
        mos_frame();
    }
    if (cur != 16) { mos_set(16); mos_frame(); }
    fade_state = 0;
    brightness = 0;
    pal_load(0, 0);
    mos_grid_exit(FALSE);
    mos_frame();
}

static const u8 mosaic_tbl[30] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
                                   15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2 };
static u16 mosaic_counter;
static u8 mosaic_speed, mosaic_size = 1;
static s16 mosaic_cam[2];
static u16 mosaic_t;
static bool mosaic_running(void) { return mos_on || mosaic_counter || mosaic_size != 1; }

static bool mosaic_light;
void start_mosaic_at(u8 speed, u16 counter)
{
    if (counter != 0x1e00 && mosaic_size != 1) return;
    mosaic_light = counter != 0x1e00;
    mosaic_speed = speed;
    mosaic_counter = counter;
    if (mosaic_size == 1) {
        mos_shown_ok = FALSE;
        memset(MOS_DIRTY, 0, MOS_MAXT / 8);
        mos_begin();
        mos_lattice(MOS_LAT_H);
        mos_fast = speed >= 3;
    }
    mosaic_t = vtimer;
}
void start_mosaic(u8 speed) { start_mosaic_at(speed, 0x1e00); }
void field_update_mosaic(void)
{
    if (!mosaic_counter && mosaic_size == 1) return;
    u16 now = vtimer, step = (mosaic_speed + 1) * 16;
    if (!mosaic_light) step = mulu_hw(step, min(now - mosaic_t, 64));
    mosaic_t = now;
    mosaic_counter = mosaic_counter > step ? mosaic_counter - step : 0;
    u8 v = mosaic_counter ? mosaic_tbl[min(mosaic_counter >> 8, 29)] : 1;
    if (mosaic_light) {
        u8 c = mosaic_counter >> 8;
        v = c >= 12 ? 8 : c >= 9 ? 15 : c >= 6 ? 8 : 1;
    }
    bool moved = mos_on && !mosaic_light && (mosaic_cam[0] != layers[0].cam_x || mosaic_cam[1] != layers[0].cam_y);
    if (moved) mos_lat_j = 0;
    if (!mosaic_light && v == mosaic_size) mosaic_vis_follow(FALSE);
    if (v != mosaic_size || moved) {
        mos_set(v);
        mosaic_size = v;
        mosaic_cam[0] = layers[0].cam_x; mosaic_cam[1] = layers[0].cam_y;
    }
}

void mosaic_off(void)
{
    if (!mos_on && !mos_grid) return;
    mos_on = FALSE;
    mos_pend = 2;
    mos_vblank();
    mosaic_counter = 0;
    mosaic_size = mos_tile_s = 1;
}
