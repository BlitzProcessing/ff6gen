#include "game.h"
#include "mem.h"
#include "ff6_event.h"
#include "battle_data.h"
#include "trench_data.h"
#include "world_data.h"
#include "vehicle.h"

extern volatile u8 dbg_ev_bad[4];
#ifndef TRENCH_SHADOW
#define TRENCH_SHADOW 0
#endif

#define T_TR        T_MAP

u8 veh_esper, veh_fade, veh_hide, veh_smoke;
u8 airship_xy[2];

static VState vs;
static VScript sc;
static u8 arrows;
static u8 arr_c, arr_f;
#define T_ARROW     T_OBJ

COLD_OS static void draw_arrows(void)
{
    if (!(arrows & 2)) {
        VDP_setSpriteFull(0, 0, 0, SPRITE_SIZE(1, 1), 0, 0);
        VDP_updateSprites(1, DMA_QUEUE);
        return;
    }
    if (++arr_c >= 4) { arr_c = 0; if (++arr_f >= 4) arr_f = 0; }
    u16 a = vs.altr < 0 ? ~vs.altr : vs.altr;
    u8 h = (u8)((u8)(((vs.speed >> 4) & 0xff) * (u8)(a >> 3) >> 8) * 0xf0 >> 8);
    u8 v85 = vs.altr >= 0 ? 0x92 - h : 0x92 + h;
    s16 y = (u8)(0xff - v85) - 8 + 1;
    bool left = switch_on(0x1b7);
    s16 sx = left ? -10 : 10;
    s16 px = left ? 0x60 : 0x98, ox = left ? 0x98 : 0x60;
    u16 dim = TILE_ATTR_FULL(PAL1, 1, 0, !left, T_ARROW + 2);
    VDP_setSpriteFull(0, ox, y, SPRITE_SIZE(1, 2), dim, 1);
    VDP_setSpriteFull(1, ox - sx, y, SPRITE_SIZE(1, 2), dim, 2);
    if (arr_f) VDP_setSpriteFull(2, px + sx * (arr_f - 1), y, SPRITE_SIZE(1, 2), TILE_ATTR_FULL(PAL1, 1, 0, left, T_ARROW), 0);
    else VDP_setSpriteFull(2, 0, 0, SPRITE_SIZE(1, 1), 0, 0);
    VDP_updateSprites(3, DMA_QUEUE);
}
__attribute__((used, externally_visible)) const u16 *volatile trench_vs;
__attribute__((used, externally_visible)) const u16 *volatile trench_hp;
void trench_hint(void), trench_hint_first(void);
#define TRENCH_SKY_V 176
#define TRENCH_WIN_ROWS 9

#define rd8(p)  (ff6_event[p])
#define rd16(p) (ff6_event[p] | ff6_event[(p) + 1] << 8)

COLD_OS static __attribute__((noinline)) u8 sin_abs(u16 d) { return trench_sin[d <= 90 ? d : d <= 180 ? 180 - d : d <= 270 ? d - 180 : 360 - d]; }
static u8 cos_abs(u16 d) { return sin_abs(d < 270 ? d + 90 : d - 270); }
static s16 sin_s(u16 d) { return d < 180 ? sin_abs(d) : -(s16)sin_abs(d); }
static s16 cos_s(u16 d) { return d < 90 || d >= 270 ? cos_abs(d) : -(s16)cos_abs(d); }

COLD_OS static u8 vcmd(VScript *c, u8 *f60, u8 *f61, VState *s, bool live)
{
    for (;;) {
        u8 op = c->busy ? c->op : rd8(c->pc++);
        if (op < 0x80) {
            if (!c->busy) { c->n = rd8(c->pc++); c->busy = 1; c->op = op; }
            *f60 = (op & 1 ? 0x30 : 0) | (op & 4 ? 0x80 : 0);
            *f61 = ((op >> 3) & 0x0f) | (op & 2 ? 0x80 : 0);
            if (c->n) c->n--; else c->busy = 0;
            return V_NONE;
        }
        if (op < 0xc0) {
            u8 k = (op & 7) + 1;
            bool any = op < 0xb8, jump = !any;
            for (u8 i = 0; i < k; i++, c->pc += 2) {
                u16 w = rd16(c->pc);
                bool ok = switch_on(w & 0x7fff) == ((w & 0x8000) != 0);
                if (any) jump |= ok; else jump &= ok;
            }
            if (jump) c->pc = rd8(c->pc) | rd8(c->pc + 1) << 8 | (u32)rd8(c->pc + 2) << 16;
            else c->pc += 3;
            continue;
        }
        switch (op) {
        case 0xc0: s->flags = rd8(c->pc++); continue;
        case 0xc1: s->h = (s32)rd16(c->pc) << 8; c->pc += 2; continue;
        case 0xc2: s->md = rd16(c->pc); c->pc += 2; continue;
        case 0xc3: c->pc += 2; continue;
        case 0xc4: c->pc += 2; continue;
        case 0xfb: if (live) veh_smoke = 1; continue;
        case 0xfc:
            if (!live) return V_END;
            veh_smoke = 0;
            air_crash();
            continue;
        case 0xc7:
            if (live) { airship_xy[0] = rd8(c->pc); airship_xy[1] = rd8(c->pc + 1); }
            c->pc += 2;
            continue;
        case 0xfe:
            if (!live) return V_END;
#ifndef DEMO
            vector_approach();
#endif
            continue;
        case 0xc5: s->alt = rd16(c->pc); c->pc += 2; continue;
        case 0xc6: s->speed = rd16(c->pc); c->pc += 2; continue;
        case 0xc8: case 0xc9:
            if (live) switch_set(rd16(c->pc), op == 0xc8);
            c->pc += 2;
            continue;
        case 0xca: case 0xcb: case 0xcc: case 0xcd: case 0xce: case 0xcf: {
            u8 g = rd8(c->pc), bg = rd8(c->pc + 1);
            c->pc += 2;
            if (!live) return V_END;
            extern u16 battle_rand_form;
            battle_rand_form = event_battle_forms[g][BATTLE_CLOCK < 0x2d ? 0 : 1];
            battle_group = g;
            battle_bg = bg;
            return V_BATTLE;
        }
        case 0xd0: case 0xd1: if (live) veh_hide = op & 1; continue;
        case 0xdf: if (live) world_mm_hide = 0; continue;
        case 0xd9: if (live) veh_fade = 1; continue;
        case 0xfd: if (live) veh_esper = 1; continue;
        case 0xd2: case 0xd3:
            if (!live) return V_END;
            return V_MAP;
        case 0xda: if (live) arrows = 6; continue;
        case 0xdb: if (live) arrows &= ~4; continue;
        case 0xdc: if (live) arrows &= ~2; continue;
        case 0xdd: if (live) world_mm_hide = 1; return V_NONE;
        case 0xde: c->pc += 2; continue;
        case 0xe0:
            if (!c->busy) { c->n = rd8(c->pc++); c->t = 0x0f; c->busy = 1; c->op = op; }
            if (--c->t) return V_NONE;
            if (--c->n) { c->t = 4; return V_NONE; }
            c->busy = 0;
            return V_NONE;
        default:
            if (live && op != 0xff) {
                KLog_U2("trench: vehicle command not ported ", op, " at ", c->pc - 1);
                if (DBG && !dbg_ev_bad[0]) {
                    u32 pc = c->pc - 1;
                    dbg_ev_bad[0] = op; dbg_ev_bad[1] = (pc >> 16) | 0x80; dbg_ev_bad[2] = pc >> 8; dbg_ev_bad[3] = pc;
                }
            }
            return V_END;
        }
    }
}

COLD_OS static void vmove(VState *s, u8 f60, u8 f61)
{
    if (f61 & 1) { s->rate -= 0x20; if (s->rate < -0x200) s->rate = -0x200; }
    else if (f61 & 2) { s->rate += 0x20; if (s->rate > 0x200) s->rate = 0x200; }
    else if (s->rate > 0) s->rate -= 0x10;
    else if (s->rate < 0) s->rate += 0x10;
    if ((f60 & 0x80) && s->speed + 0x40 <= 0x800) s->speed += 0x40;
    if (f61 & 0x80) s->speed = s->speed > 0x80 ? s->speed - 0x80 : 0;
    if (f61 & 8) { if (s->altr - 0x20 >= -0x200) s->altr -= 0x20; }
    else if (f61 & 4) { if (s->altr + 0x20 <= 0x200) s->altr += 0x20; }
    else if (s->altr < 0) s->altr += 0x10;
    else if (s->altr >= 0x10) s->altr -= 0x10;
    s16 ex = (f60 & 0x20) && (f61 & 2) ? 0x200 : (f60 & 0x10) && (f61 & 1) ? -0x200 : 0;
    veh_move(s, ex);
}

COLD_OS void veh_move(VState *s, s16 ex)
{
    s->h += s->rate + ex;
    if (s->h < 0) s->h += 360 * 256;
    if (s->h >= 360 * 256) s->h -= 360 * 256;
    u16 d = (s->flags & 0x20) ? s->md : s->h >> 8;
    s32 mx = mulu_hw(sin_abs(d), s->speed) >> 8, my = mulu_hw(cos_abs(d), s->speed) >> 8;
    s->x += d < 180 ? -mx : mx;
    s->y += d < 90 || d >= 270 ? -my : my;
    s->x &= 0xFFFFF; s->y &= 0xFFFFF;
    s->dist += s->speed - (s->speed >> 8);
    s16 na = s->alt + s->altr;
    if (na >= 0 && na <= 0x7e00) s->alt = na;
}

COLD_OS u8 veh_update(VScript *c, VState *s, bool live)
{
    u8 f60 = 0, f61 = 0;
    u8 r = vcmd(c, &f60, &f61, s, live);
    if (r == V_MAP || (r == V_END && !live)) return r;
    vmove(s, f60, f61);
    return r;
}

#define LA_MAX 64
#define hs_buf      ((s16 *)(arena + 0x400))
#define la_x        ((s16 *)(arena + 0x600))
#define la_y        ((s16 *)(arena + 0x680))
#define la_s        ((u16 *)(arena + 0x700))
static VState ls;
static VScript lc;
static u8 la_head, la_n;
static bool la_end, la_fork;
static void la_reset(void)
{
    ls = vs; lc = sc;
    la_head = la_n = 0;
    la_end = FALSE;
    la_fork = switch_on(0x1b7);
}

COLD_OS static void la_fill(u8 k)
{
    while (k-- && la_n < LA_MAX && !la_end) {
        if (veh_update(&lc, &ls, FALSE) != V_NONE) { la_end = TRUE; break; }
        u8 i = (la_head + la_n++) & (LA_MAX - 1);
        la_x[i] = ls.x >> 8; la_y[i] = ls.y >> 8; la_s[i] = ls.dist >> 8;
    }
}

COLD_OS static void la_step(void)
{
    if (switch_on(0x1b7) != la_fork || !la_n) { la_reset(); la_fill(LA_MAX); return; }
    la_head = (la_head + 1) & (LA_MAX - 1); la_n--;
    la_fill(2);
}

COLD_OS void ground_hint_on(const u16 *v)
{
    VDP_clearPlane(WINDOW, TRUE);
    VDP_setWindowHPos(FALSE, 0);
    VDP_setWindowVPos(FALSE, TRENCH_WIN_ROWS);
    trench_vs = v;
    VDP_setVerticalScroll(BG_A, TRENCH_SKY_V);
    SYS_setHIntCallback(trench_hint_first);
    VDP_setHIntCounter(38);
    VDP_setHInterrupt(TRUE);
}
COLD_OS void ground_hint_off(void)
{
    SYS_disableInts();
    VDP_setHInterrupt(FALSE);
    SYS_setHIntCallback(NULL);
    SYS_enableInts();
    VDP_setWindowVPos(FALSE, 0);
}

typedef struct { s16 cs, sn, x0, y0; u16 sp, head, n; } TrenchH;
_Static_assert(LA_MAX == 64 && TRENCH_LINES == 146 && TRENCH_BEND_MAX == 130, "trench_draw.s");
void trench_h(s16 *hend, const u8 *ring, const TrenchH *g);
COLD_OS static void ground_h(void)
{
    TrenchH g = { cos_s(vs.h >> 8), sin_s(vs.h >> 8), vs.x >> 8, vs.y >> 8, vs.dist >> 8, la_head * 2, la_n };
    trench_h(hs_buf + 224, (const u8 *)la_x + 128, &g);
}

#define T_MASK      T_MAGITEK
#define mask_buf    ((u16 *)(arena + 0x800))
static s8 mask_pose;

s16 veh_bank(const VState *s)
{
    u16 r = s->rate < 0 ? ~s->rate : s->rate;
    u8 t = (u8)((u8)(r >> 3) * (u8)(s->speed >> 4) >> 8) * 0xf0 >> 8;
    return s->rate >= 0 ? -(s16)t : t;
}
#define bank_now() veh_bank(&vs)

COLD_OS static void mask_update(void)
{
    s16 b = bank_now();
    if (b > TRENCH_BANK_MAX) b = TRENCH_BANK_MAX;
    if (b < -TRENCH_BANK_MAX) b = -TRENCH_BANK_MAX;
    s8 p = b + TRENCH_BANK_MAX;
    if (p == mask_pose) return;
    mask_pose = p;
    const u8 *c = GROUND_AT(TRENCH_AT_MASK_R + p * 32), *ct = GROUND_AT(TRENCH_AT_MASK_T + p * 32);
    const u16 solid = TILE_ATTR_FULL(PAL2, 1, 0, 0, T_MASK);
    for (u16 x = 0; x < 32; x++) {
        u8 r = *c++, t = *ct++;
        u16 w = (t & 0x7f) ? TILE_ATTR_FULL(PAL2, 1, 0, t >> 7, T_MASK + (t & 0x7f) - 1) : 0;
        for (u16 y = 0; y < TRENCH_MASK_ROWS; y++) mask_buf[y * 32 + x] = y < r ? solid : y == r ? w : 0;
    }
    VDP_setTileMapDataRect(BG_B, mask_buf, 0, TRENCH_MASK_Y0 / 8, 32, TRENCH_MASK_ROWS, 32, DMA_QUEUE);
}
typedef struct { const u8 *xs, *pat, *ids; } GroundLine;
void trench_tile(u8 *d, const GroundLine *l, u32 x);

_Static_assert(TRENCH_N == 16 && TRENCH_Y0 == GROUND_Y0 && TRENCH_LINES == 146 && TRENCH_BANDS <= 16 &&
               TRENCH_AP_BYTES <= GROUND_XS && GROUND_VS + 16 * 147 * 2 <= sizeof(ModeRAM), "the ground's mode_ram");
COLD_OS void ground_make(const GroundDef *g)
{
    bank7_lend(11);
    aplib_fast(g->ap, GROUND_AT(0));
    bank7_back(11);
    GroundLine *line = (GroundLine *)GROUND_AT(GROUND_LINES);
    static const u8 black[32] = { 0 };
    for (u16 k = 0; k < g->rows * 8; k++) line[k] = (GroundLine) { GROUND_AT(GROUND_XS), GROUND_AT(0), black };
    const u8 *step = GROUND_AT(16 * 256), *band = step + g->bands * 16, *ids = band + 146;
    u8 *xs = GROUND_AT(GROUND_XS);
    u16 look[16];
    u16 y = GROUND_Y0, k = 0;
    u8 at = 0;
    for (u16 b = 0; b < g->bands; b++, xs += 256, ids += g->nc) {
        s32 S = g->scale[b], x = 0x8000 + (128L << 16);
        for (u16 u = 0; u < 128; u++, x += S) xs[u] = x >> 16;
        x = 0x8000 + (128L << 16) - (S << 7);
        for (u16 u = 128; u < 256; u++, x += S) xs[u] = x >> 16;
        const u8 *pat = GROUND_AT(0);
        for (u16 r = 0; r < 16; r++, pat += 256) {
            look[r] = at += *step++;
            line[at] = (GroundLine) { xs, pat, ids };
        }
        for (; k < 146 && band[k] == b; k++, y++)
            for (u16 s = 0; s < 16; s++) ground_vs(s)[k] = look[(g->depth[k] + s) & 15] - y;
    }
    for (u16 s = 0; s < 16; s++) ground_vs(s)[k] = ground_vs(s)[k - 1];
    const u16 *m = (const u16 *)GROUND_AT(g->map_at);
    u16 row[64], t = 1, n = 1, base = g->attr & 0x7ff;
    memset(arena, 0, 32);
    for (u16 r = 0; r < g->rows; r++, line += 8) {
        for (u16 i = 0; i < 32; i++) {
            u16 w = *m++;
            if (w == 0x8000) {
                if (n == 192) { VDP_loadTileData((const u32 *)arena, base, n, DMA); base += n; n = 0; }
                trench_tile(arena + n++ * 32, line, i * 8);
                w = t++;
            }
            row[i] = row[i + 32] = w + g->attr;
        }
        VDP_setTileMapDataRect(BG_A, row, 0, r, 64, 1, 64, DMA);
    }
    VDP_loadTileData((const u32 *)arena, base, n, DMA);
}
_Static_assert(T_TR + TRENCH_TILES <= 0x800 && TRENCH_NC <= 32, "ground_make: the map's words, black");
static const GroundDef trench_ground = { trench_ap, trench_scale, trench_depth, TRENCH_BANDS, TRENCH_MAP_ROWS, TRENCH_NC,
                                         TRENCH_AT_MAP, T_TR };
COLD_OS static void trench_load(void)
{
    VDP_setEnable(FALSE);
    SYS_disableInts();
    close_title();
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    VDP_setScrollingMode(HSCROLL_LINE, VSCROLL_PLANE);
    VDP_setVerticalScroll(BG_B, 0);
    VDP_resetSprites();
    VDP_updateSprites(1, DMA);
    obj_reset_vram();
    VDP_loadTileData(trench_arrow_tiles, T_ARROW, 4, DMA);
    ground_make(&trench_ground);
    VDP_setBackgroundColor(0);
#if TRENCH_SHADOW
    VDP_setHilightShadow(TRUE);
#endif
    memset(hs_buf, 0, 224 * 2);
    VDP_setHorizontalScrollLine(BG_B, 0, hs_buf, 224, DMA);
    VDP_loadTileData((const u32 *)GROUND_AT(TRENCH_AT_MASK), T_MASK, TRENCH_MASK_TILES, DMA);
    mask_pose = -1;
    la_reset();
    la_fill(LA_MAX);
    ground_h();
    mask_update();
    VDP_setHorizontalScrollLine(BG_A, 0, hs_buf, 224, DMA);
    ground_hint_on(ground_vs(vs.dist >> 8));
    SYS_enableInts();
    memset(pal_cur, 0, sizeof(pal_cur));
    memcpy(pal_cur, trench_pal, 32);
    memcpy(pal_cur + 16, trench_arrow_pal, 32);
    ui_pal_set(PAL3);
    pal_reload();
    SYS_doVBlankProcess();
    VDP_setEnable(TRUE);
    if (!switch_on(0x1cc)) sound_play_song(song_map = 0x28, 0);
    fade_in(0x10);
}
COLD_OS static void trench_stop(void)
{
    ground_hint_off();
    VDP_resetSprites();
    VDP_updateSprites(1, DMA);
    VDP_setHilightShadow(FALSE);
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    VDP_setHorizontalScroll(BG_A, 0);
    VDP_setVerticalScroll(BG_A, 0);
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
}

COLD_OS void trench_run(u8 tx, u8 ty)
{
    memset(&vs, 0, sizeof(vs));
    vs.x = (s32)tx * 16 << 8;
    vs.y = (s32)ty * 16 << 8;
    sc = (VScript) { .pc = ev.pc };
    arrows = arr_c = arr_f = 0;
    trench_load();
    u8 r;
    for (;;) {
        u16 p = JOY_readJoypad(JOY_1);
        pad_pressed = p & ~pad;
        pad = p;
        if (arrows & 4) {
            if (pad & BUTTON_RIGHT) switch_set(0x1b7, FALSE);
            else if (pad & BUTTON_LEFT) switch_set(0x1b7, TRUE);
        }
        r = veh_update(&sc, &vs, TRUE);
        if (r == V_BATTLE) {
            sfx_battle();
            fade_out(0x10);
            while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
            trench_stop();
            battle_run(battle_group);
            if (battle_switches[8] & 1) {
                event_start(EV_GAME_OVER);
                next_map = 5; next_x = next_y = 0;
                map_flags = 0x40;
                map_load_pending = TRUE;
                return;
            }
            trench_load();
            continue;
        }
        if (r == V_MAP || r == V_END) break;
        la_step();
        draw_arrows();
        mask_update();
        ground_h();
        VDP_setHorizontalScrollLine(BG_A, 0, hs_buf, 224, DMA_QUEUE);
        const u16 *v = ground_vs(vs.dist >> 8);
        game_frame++;
        sfx_update();
        screen_update();
        SYS_doVBlankProcess();
        trench_vs = v;
    }
    if (r == V_MAP) {
        u32 pc = sc.pc;
        u16 w = rd16(pc);
        if (w & 0x200) parent = (struct parent_map) { 2, vs.x >> 12, vs.y >> 12, 0 };
        next_map = w;
        next_x = rd8(pc + 2);
        next_y = rd8(pc + 3);
        next_facing = (w >> 12) & 3;
        next_title = (w & 0x800) != 0;
        next_z = (w & 0x400) ? 1 : 2;
        map_flags = rd8(pc + 4) | (rd8(pc - 1) == 0xd3 ? 0x40 : 0);
        ev.pc = pc + 5;
    } else ev.pc = NO_EVENT;
    fade_out(0x10);
    while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
    trench_stop();
    map_load_pending = TRUE;
}
