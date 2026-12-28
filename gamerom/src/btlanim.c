#include "game.h"
#include "battle_data.h"
#include "btlanim.h"
#include "luts.h"
static SketchCells sketch_cells;
static bool sketch_on, sketch_screen, sketch_map, sketch_quad;
extern u16 sketch_draw(SketchCells *c);
_Static_assert(sizeof(SketchCells) == 22, "sketch_draw.s offsets");
u8 btl_imp_gfx, btl_morph_gfx;
bool btl_anim_on;
static bool play_prop(const u8 *prop, u8 attacker, u16 targets, u16 missed);
static void scroll_wave(u8 b1, u8 b2);
#define N_EVENT_ANIM 20
static bool event_anim(u8 n, u8 at, u16 targets);

#define NUM_THREADS 82
#define POOL_OBJ (T_OBJ + BTL_FALLBACK_TILES)
#define POOL_OBJ_N ((NUM_OBJ_SLOTS * 6 - BTL_FALLBACK_TILES) / 8)
#define POOL_BBG_N 16
#define POOL_X_N 16
#define POOL_M_N 12
#define POOL_HI_N (8 + 10 + 6)
#define POOL_MAX (POOL_OBJ_N + POOL_M_N + POOL_BBG_N + POOL_HI_N + POOL_X_N)
#define OV_ROWS 19
#define OV_EDGE 12
#define OV_BG1 160
#define OV_RES (OV_EDGE + OV_BG1 / 8)
#define DITH_CLEAR 0x10
#define MAX_PICKS 13
#define EFF_FIX 12
extern u8 btl_eff_pal;
extern bool btl_mon_own;
#define EFF_PAL btl_eff_pal
#define EFF_FREE (btl_eff_pal != PAL1)
#define EFF_CRAM(sl) (EFF_PAL * 16 + (sl))
static const u8 eff_fix[EFF_FIX] = { 1, 2, 3, 4, 5, 6, 7, 11, 12, 13, 14, 15 };
#define BG1_THREAD 80
#define BG3_THREAD 81
typedef struct {
    bool active;
    u8 prio;
    u16 pc;
    u8 rate, counter;
    u8 attacker, target;
    u8 align;
    u8 flip;
    u16 loop_pc; u8 loop_n;
    u8 deep;
    u16 ret_pc;
    s16 apx, apy, tpx, tpy;
    u8 vdx, vdy; s8 vxd, vyd; u16 verr; s16 vleft; u8 vtotal;
    u8 idx;
    u8 frame;
    u8 frame_off;
    u8 loop_fc;
    u8 layer;
    u8 fw, fh;
    bool missed;
    u8 back;
    s16 px, py, ox, oy;
    u16 vpos, vmag; u8 vang;
    u8 wave;
} Thread;
_Static_assert(sizeof(Thread) == 56, "Thread: the new fields sit in its padding");
#define MAPS_N 8
#define CELL_EXT 0x8000
#define MID_SHIFT 9
typedef struct {
    bool on, hidden, bpp2;
    bool blank;
    bool nopal;
    u16 base;
    u16 frame_first;
    u8 nframes, fw, fh;
    bool anc; s16 ax, ay;
    u16 pal[8], snes[8];
    u8 palid;
    u8 perm[8];
    u8 pk, pbase, pvar;
    bool exact;
    u8 m[16] __attribute__((aligned(2)));
    u8 pf[128] __attribute__((aligned(2))), pfh[128] __attribute__((aligned(2)));
    const u8 *blk;
    u8 mid, mvalid;
    u32 mids[MAPS_N];
    u32 midb[MAPS_N];
    u8 mused[MAPS_N];
} AnimLayer;
static s16 anc_x(const AnimLayer *L, bool flip);
static void scene_ground(void);
#define CELLS_MAX 32

#define CANON_N 8
#if BTL_PLANE_FX
static u8 canon_gen;
#define CANON_GEN() canon_gen++
#else
#define CANON_GEN() ((void)0)
#endif
typedef struct { s16 all_l, all_r, any_l, any_r; } WinRow;
typedef struct { u8 sl[32], sr[32], ma[16], mb[16]; WinRow band[4]; u16 key[4], last[16], a[16], b[16], cut[16], cut2[16]; } DwScratch;
typedef struct {
    BtlChar chars[4];
    Thread th[NUM_THREADS];
    u8 pal_rgb[3][3];
    bool pal_sub[3];
    u8 bg1_rgb[3];
    u8 bg1_add[3];
    bool bg1_dark;
    u8 bg3_rgb[3];
    bool bg3_dark;
    u16 gnd1;
    u8 dis_see, dis_hide;
    u8 bake;
    u8 bake_lv, bake_max;
    bool bake_side;
    s16 ax0, ay0;
    bool victory;
    bool gfx;
    AnimLayer lay[3];
    u8 step_fwd[4];
    bool pause[3];
    u8 wave_amp[2], wave_freq[2], wave_ph[2];
    u8 lw_type[2], lw_amp[2][2], lw_freq[2][2], lw_ph[2][2], lw_sa[2], lw_sp[2];
    u8 bgw[2];
    bool hrand;
    u8 win_blk;
    u8 ov_res; bool ov_dirty;
    u8 ov_ink;
    u32 ov_b[OV_ROWS], ov_a[OV_ROWS];
    bool bg1_away;
    u8 hrand_t;
    u8 hr_i0;
    bool tpri_on;
    u8 math;
    u8 see_through;
    bool streak;
    u8 streak_x;
    u16 streak_g;
    u8 see_dith;
    bool bg_now;
    u8 cyc[16];
    u16 tile;
    bool mtek;
    bool bg_full;
    u16 xtile; u8 xn;
    u16 cols[EFF_FIX + MAX_PICKS];
    bool picks_only;
    u16 resv;
    u8 npick, pick_slot[MAX_PICKS];
    u16 pal_save[MAX_PICKS];
    struct { u32 key; u16 used, ext; } cache[POOL_MAX];
    u16 frame_no;
    u8 composed;
    u8 sfx;
    u8 esp, esp_on;
    u8 esp_li;
    u8 spr_rgb[3];
    u16 esp_save[16];
    u8 esp_line, esp_res, spr_sub, esp_idle;
    u16 esp_own, esp_col[16];
    u16 esp_pown; u8 esp_sent, esp_pline, esp_map[16];
    u8 win, cshape, csize, cx, cy, cfsize, cfx, cfy, cspeed, cang;
    s16 bio_tx;
    u16 ground;
    u8 blue;
    bool wob_new;
    bool m7;
    u8 ground_lay;
    u8 cw[132], cc[132], crows, cmid, ctop;
    u8 ux, usize, uang; bool udirty;
    u8 vsize, vfsize, uvsize;
    struct { u16 fi; u16 rows; u16 g[16 * 16]; u8 um[8]; u8 rot; } grid[2];
    bool bg_dirty, bg_ran, bg_held, bg_fail;
    bool bg_d1;
    u8 bg_n0, bg_cnt;
    u8 bg_slot[ANIM_SPR_MAX];
    union {
        struct { u8 id; u8 slot : 7, bk : 1; u16 key[4]; u32 st; } cell[CELLS_MAX];
        struct {
            u8 ov_tl[256];
            s16 ov_x, ov_y; u16 ov_fi;
            u8 ov_mid, ov_bg1;
        };
    };
    u32 canon[CANON_N][32];
    u16 canon_key[CANON_N], canon_used[CANON_N];
    u8 cell_rot;
    u8 cell_half : 1;
    u8 cell_wait : 1;
    u8 hold : 2;
    u8 cell_nbk;
    u32 swap;
    u8 bg_slot_old[ANIM_SPR_MAX];
    VDPSprite bg_spr[ANIM_SPR_MAX];
    u32 act[3];
} BtlAnimState;
#include "btlcore.h"
_Static_assert(sizeof(BtlAnimState) + sizeof(BtlCore) <= MODE_STATE_SIZE, "btlanim + btlcore state too big");
#define ST (BATTLE_STATE(BtlAnimState))
BtlChar *btl_chars;

static inline u8 S(u16 a) { return btl_bank_d0[a]; }
static inline u16 S16(u16 a) { return S(a) | (S(a + 1) << 8); }
static bool magitek_mode(void)
{
    for (u16 i = 0; i < 4; i++) if (ST->chars[i].used && ST->chars[i].magitek) return TRUE;
    return FALSE;
}
const u16 btl_anim_layout __attribute__((used)) = sizeof(BtlAnimState);
u8 *btl_spare(void)
{
    _Static_assert(sizeof(BtlAnimState) + BTL_FONT_META + sizeof(BtlCore) <= MODE_STATE_SIZE, "the battle overlay's spare");
    return mode_ram.b.state + sizeof(BtlAnimState);
}
#define BIO_MAX_R 48
#define XFER_MAX_R 32
#define WIN_CAPS (!BTL_PLANE_FX)
#ifndef COMPOSE_MAX
#define COMPOSE_MAX 12
#endif
static u8 *btl_stage(void)
{
#ifdef STAGE_BSS
    static u8 stage[COMPOSE_MAX * 256] __attribute__((aligned(2)));
    return stage;
#else
    _Static_assert(sizeof(BtlAnimState) + BTL_FONT_META + COMPOSE_MAX * 256 + sizeof(BtlCore) <= MODE_STATE_SIZE,
                   "btlanim's staging in the battle overlay");
    return mode_ram.b.state + sizeof(BtlAnimState) + BTL_FONT_META;
#endif
}
u8 *btl_scroll_ram(void)
{
    static u8 scroll[BTL_SCROLL_SIZE] __attribute__((aligned(2)));
    return scroll;
}
static bool fade_cut;
u8 btl_wipe_state(s16 y);
s8 btl_wipe_dir(void);
static bool esper_cut;
static void cidx_reset(void);
#if BTL_PLANE_FX
static void pf_init(void);
static u8 pf_cg;
#endif
void btl_anim_init(void)
{
    esper_cut = FALSE;
    memset(ST, 0, sizeof(BtlAnimState));
    cidx_reset();
#if BTL_PLANE_FX
    pf_init();
#endif
    for (u16 i = 0; i < CELLS_MAX; i++) ST->cell[i].id = 0xff;
    btl_chars = ST->chars;
}
u8 btl_char_pose(BtlChar *c)
{
    u8 f;
    c->counter++;
    if (c->frame) f = c->frame;
    else if (c->action) {
        f = btl_action_frames[c->action * 4 + ((c->counter >> (c->double_speed ? 2 : 3)) & 3)];
        if (f == 0xff) return 0xff;
    } else return 0;
    bool flip = f >= 0x30;
    if (flip) f -= 0x30;
    return 0x80 | (flip ? 0x40 : 0) | (f & 0x1f);
}
u8 btl_action_pose(BtlChar *c, u8 action)
{
    return btl_action_pose_rate(c, action, 3);
}
u8 btl_action_pose_rate(BtlChar *c, u8 action, u8 shift)
{
    u8 f = btl_action_frames[action * 4 + ((c->counter >> shift) & 3)];
    if (f == 0xff) return 0;
    bool flip = f >= 0x30;
    if (flip) f -= 0x30;
    return 0x80 | (flip ? 0x40 : 0) | (f & 0x1f);
}
static void screen_pos(s16 *x, s16 *y)
{
    const AnimLayer *L = &ST->lay[2];
    *x = !L->on ? 128 : L->anc ? L->ax : L->fw * 8;
    *y = !L->on ? 112 : L->anc ? L->ay : L->fh * 8;
}
static void char_pos(const Thread *t, u8 who, bool target, s16 *x, s16 *y)
{
    if (who & 0x80) {
        s16 cx, cy, top, bot; u8 w;
        btl_mon_box((who & 0x0f) - 4, &cx, &cy, &top, &bot, &w);
        switch (t->align & 0xe0) {
        case 0x00: *x = cx; *y = bot + 8 - t->fh * 8; break;
        case 0x40: *x = cx; *y = top; break;
        case 0x80: case 0xc0: {
            s16 d = w * 4 + ((t->align & 0xe0) == 0x80 ? 16 : 32);
            *x = t->flip ? cx - d : cx + d; *y = bot; break;
        }
        case 0xa0: screen_pos(x, y); break;
        default: *x = cx; *y = cy; break;
        }
        return;
    }
    const BtlChar *c = &ST->chars[who & 3];
    s16 mt = magitek_mode() ? -12 : 0, sx, sy;
    btl_char_step(who & 3, &sx, &sy);
    s16 cx = c->pos_x + c->off_x + c->anim_off_x + sx + 8, cy = c->pos_y + c->off_y + sy + 8;
    const s16 by = cy + (c->magitek ? 8 : 0);
    switch (t->align & 0xe0) {
    case 0x00: *x = cx; *y = by + 8 - t->fh * 8 + mt; break;
    case 0x40: *x = cx; *y = by + 8 - 16 + mt; break;
    case 0x80: case 0xc0: {
        s16 d = target ? (c->facing ? -24 : 24) : 0;
        *x = clamp(cx + d, 0, 252); *y = by + mt; break;
    }
    case 0xa0:
        if (target) { screen_pos(x, y); break; }
        *x = cx; *y = by + mt; break;
    case 0xe0: *x = cx - 8; *y = cy + mt - 8; break;
    default: *x = cx; *y = cy - (c->magitek ? 0 : 8) + mt; break;
    }
}
static u8 vec_ang(s16 x1, s16 y1, s16 x2, s16 y2)
{
    s16 ndx = x1 - x2, ndy = y1 - y2;
    u16 ax = abs(ndx), ay = abs(ndy);
    u8 a = btl_arctan[(ay & 0xf8) * 4 + (ax >> 3)];
    if (ndx < 0) return ndy < 0 ? a : (u8)-a;
    return ndy < 0 ? 0x80 - a : 0x80 + a;
}
static u8 vec_angle(const Thread *t) { return vec_ang(min(t->apx, 255), min(t->apy, 255), min(t->tpx, 255), min(t->tpy, 255)); }

static void vec_set(Thread *t, s16 x0, s16 y0, s16 x1, s16 y1)
{
    t->vxd = x1 > x0 ? 1 : x1 < x0 ? -1 : 0;
    t->vyd = y1 > y0 ? 1 : y1 < y0 ? -1 : 0;
    t->vdx = abs(x1 - x0); t->vdy = abs(y1 - y0);
    t->vtotal = max(t->vdx, t->vdy);
    t->vleft = t->vtotal;
    t->verr = 0;
}
COLD_OS static __attribute__((noinline)) void vec_bottom(u8 who, s16 *x, s16 *y)
{
    if (who & 0x80) {
        s16 cx, cy, top, bot; u8 w;
        btl_mon_box((who & 0x0f) - 4, &cx, &cy, &top, &bot, &w);
        *x = cx; *y = bot;
    } else {
        const BtlChar *c = &ST->chars[who & 3];
        s16 dx, dy;
        btl_char_step(who & 3, &dx, &dy);
        *x = c->pos_x + c->off_x + c->anim_off_x + dx + 8;
        *y = c->pos_y + c->off_y + dy + 16;
    }
}
static void vec_step(Thread *t, s16 *px, s16 *py, u8 speed, bool back)
{
    s16 x = *px, y = *py;
    s8 xd = back ? -t->vxd : t->vxd, yd = back ? -t->vyd : t->vyd;
    u16 err = t->verr;
    if (t->vdx >= t->vdy) {
        x += xd * speed;
        if (t->vdy) for (u16 k = 0; k < speed; k++) { err += t->vdy; if (err >= t->vdx) { err -= t->vdx; y += yd; } }
    } else {
        y += yd * speed;
        if (t->vdx) for (u16 k = 0; k < speed; k++) { err += t->vdx; if (err >= t->vdy) { err -= t->vdy; x += xd; } }
    }
    t->verr = err;
    *px = x; *py = y;
}
static s16 vec_jump(Thread *t, u8 height)
{
    if (!t->vtotal) return 0;
    u16 q = lut_recip[t->vtotal];
    u32 p = mulu_hw((u8)t->vleft, q);
    u8 ang = (((p >> 8) & 0xff) >> 1) + 0x80;
    return muls_hw(btl_sine16[ang], height * 2) >> 16;
}
static s16 mvec_x, mvec_y;
static BtlChar *attacker_char(const Thread *t) { return (t->attacker & 0x80) ? NULL : &ST->chars[t->attacker & 3]; }

static void move_char(Thread *t, BtlChar *c, u8 b)
{
    static const s8 mx[8] = { -1, 0, 1, -1, 1, -1, 0, 1 }, my[8] = { 1, 1, 1, 0, 0, -1, -1, -1 };
    u8 d = b >> 5, n = (b & 0x1f) + 1;
    s8 dx = mx[d] * (t->flip ? -1 : 1), dy = my[d];
    c->anim_off_x += dx * n;
    c->off_y += dy * n;
    if (c != attacker_char(t)) return;
    t->apx += dx * n;
    t->apy += dy * n;
}

static void pal_mod_value(u8 *rgb, u8 b, bool rel)
{
    if (!rel) {
        for (u16 k = 0; k < 3; k++) rgb[k] = (b & (0x80 >> k)) ? (b & 0x1f) : 0;
        return;
    }
    u16 k = 0;
    while (k < 3 && !(b & (0x80 >> k))) k++;
    s16 v = rgb[k < 3 ? k : 0] & 0x1f;
    v = (b & 0x10) ? v - (b & 0x0f) : v + (b & 0x0f);
    v = clamp(v, 0, 31);
    for (k = 0; k < 3; k++) if (b & (0x80 >> k)) rgb[k] = v;
}
#define SKIP_UI0 0x0400u
#define SKIP_EFF (EFF_FREE ? 0u : 0x0700u)
static u8 eb_mode, eb, eb_k;
#if BTL_PLANE_FX
extern u8 btl_pb_on;
#define SKIP_PB (btl_pb_on == 1 ? (eb_mode == 2 ? 0xf8f8u : 0x18f8u) : 0u)
#else
#define SKIP_PB 0u
#endif
#define SKIP_CHR 0x80018001u
static void pal_mod(u8 layer, u8 op, u8 b)
{
    u8 *rgb = ST->pal_rgb[layer];
    bool sub, relative;
    switch (op) {
    case 0xaf: case 0xb9: case 0xfb: sub = TRUE; relative = FALSE; break;
    case 0xb0: case 0xba: case 0xfc: sub = FALSE; relative = FALSE; break;
    case 0xb5: case 0xbb: case 0xfd: sub = FALSE; relative = TRUE; break;
    default: sub = TRUE; relative = TRUE; break;
    }
    pal_mod_value(rgb, b, relative);
    ST->pal_sub[layer] = sub;
    static u8 esper_step[4];
    u8 *es = &esper_step[layer & 3];
    u8 hi = max(rgb[0], max(rgb[1], rgb[2])) & 0x1f;
    if (esper_cut && relative && (*es = *es ? *es - 1 : 2) && hi && hi != 31) return;
    if (layer == 0 && (ST->ground_lay & 4)) scene_ground();
    if (layer == 0) { pal_offset(0, 16, rgb[0], rgb[1], rgb[2], sub, SKIP_UI0 | SKIP_PB); hud_bands_tint(); }
    else if (layer == 2 && EFF_FREE) pal_offset(EFF_PAL == PAL2 ? 48 : 32, 16, rgb[0], rgb[1], rgb[2], sub, SKIP_CHR >> 16);
    else if (layer == 1) pal_offset(16, 16, rgb[0], rgb[1], rgb[2], sub, SKIP_EFF);
    else pal_offset(32, 32, rgb[0], rgb[1], rgb[2], sub, SKIP_CHR);
}
static s8 blue_sub;
static u8 blue_sc;
static void blue_tint(bool wide)
{
    extern bool hud_bands_ok(void);
    if (!ST->blue && !btl_pb_on && hud_bands_ok()) {
        if (blue_sub >= (wide ? 17 : 14)) hud_bands_off();
        else hud_bands(blue_sub, wide ? 0xff : blue_sc++ & 31);
        return;
    }
    hud_bands_off();
    if (wide) return;
    u8 k = blue_sub < 0 ? 15 : blue_sub < 16 ? 15 - blue_sub : 0, v = ((u16)mulu_hw(k, k + 1) + 16) >> 5;
    if (v == ST->blue) return;
    ST->blue = v;
    pal_mod(0, 0xb0, 0x20 | v);
}
#define EB_N 4
static void eb_fade(bool party, u8 k)
{
    u8 v = k * 31 / EB_N;
    if (party) pal_mod(2, 0xfb, v ? 0xe0 | v : 0);
    else pal_offset(0, 16, v, v, v, TRUE, SKIP_UI0);
}
u8 btl_esper_hide, btl_esper_noind, btl_char_pal_off;
u8 btl_esp_hide;

#define ESP_TILE POOL_OBJ
_Static_assert(ESPER_MAX_TILES <= POOL_OBJ_N * 8, "an esper image in the pool's first range");
_Static_assert(ESPER_MAX_TILES * 32 <= 6144, "an esper image in the battle's scratch (battle.c btl_scratch_take)");
#define ESPER_BUF_TILES 56
static void cache_evict(u16 k);
static __attribute__((noinline, optimize("Os"))) void esper_set(u8 genju, u8 li)
{
    ST->esp = genju < sizeof(esper_gfx_ix) && esper_gfx_ix[genju] != 0xff ? esper_gfx_ix[genju] + 1 : 0;
    ST->esp_li = li;
    if (!ST->esp) return;
    u16 n = ((esper_gfx[ST->esp - 1].ntiles + 15) >> 4) << 1;
    for (u16 k = ST->esp_res; k < n; k++) { cache_evict(k); ST->cache[k].key = 0; }
    if (n > ST->esp_res) ST->esp_res = n;
}
#if BTL_PLANE_FX
extern u8 btl_pb_on;
static u8 pb_layer_bpp2(void);
static const u16 *pb_layer_pal(void);
#endif
static __attribute__((noinline, optimize("Os"))) u8 esp_line_want(u8 *hide)
{
    *hide = 0;
    if (btl_esper_hide) return PAL3;
#if BTL_PLANE_FX
    if (btl_pb_on == 1) return PAL0;
#endif
    if (eb_mode) return eb_mode == 1 ? PAL3 : PAL0;
    extern bool btl_no_mons(void);
    if (ST->esp_li && EFF_PAL == PAL1 && btl_no_mons()) return PAL1;
    u8 used = obj_battle_pos_used();
    if (!(used & 0x0c) && EFF_PAL != PAL2) return PAL2;
    if (!(used & 0x03) && EFF_PAL != PAL3) return PAL3;
    if (EFF_PAL == PAL2) { *hide = 0x03; return PAL3; }
    *hide = 0x0c;
    return PAL2;
}
#if BTL_PLANE_FX
static u16 col_dist(u16 a, u16 b)
{
    u16 d = 0;
    for (u16 ch = 0; ch < 3; ch++) { s16 x = ((a >> (1 + ch * 4)) & 7) - ((b >> (1 + ch * 4)) & 7); d += x * x; }
    return d;
}
static __attribute__((noinline, optimize("Os"))) u16 esper_pal0(const EsperGfx *g, u8 *map)
{
    static const u8 lay_e[7] = { 3, 4, 5, 6, 7, 11, 12 };
    static const u8 own_e[10] = { 13, 14, 15, 6, 7, 11, 12, 3, 4, 5 };
    u16 nl = eb_mode == 2 ? 0 : pb_layer_bpp2() ? 3 : 7, no = 10 - nl, own = 0;
    const u16 *lp = nl ? pb_layer_pal() : NULL;
    u16 cd[16];
    for (u16 j = 1; j < 16; j++) {
        cd[j] = 0xffff;
        if (g->slots >> j & 1) for (u16 i = 0; i < nl; i++) { u16 d = col_dist(g->pal[j], lp[i + 1]); if (d < cd[j]) cd[j] = d; }
    }
    u8 pick[10];
    for (u16 i = 0; i < no; i++) {
        u16 bj = 0; u32 bs = 0;
        for (u16 c = 1; c < 16; c++) {
            if (!(g->slots >> c & 1) || (own >> c & 1)) continue;
            u32 gain = 0;
            for (u16 j = 1; j < 16; j++) {
                if (!(g->slots >> j & 1)) continue;
                u16 d = col_dist(g->pal[j], g->pal[c]);
                if (d < cd[j]) gain += mulu_hw(cd[j] - d, g->wt[j]);
            }
            if (gain > bs) { bs = gain; bj = c; }
        }
        if (!bj) { no = i; break; }
        own |= 1 << bj; pick[i] = bj;
        for (u16 j = 1; j < 16; j++) { u16 d = col_dist(g->pal[j], g->pal[bj]); if (d < cd[j]) cd[j] = d; }
    }
    for (u16 j = 1; j < 16; j++) {
        map[j] = 0;
        if (!(g->slots >> j & 1)) continue;
        u16 best = 0xffff;
        for (u16 i = 0; i < nl; i++) { u16 d = col_dist(g->pal[j], lp[i + 1]); if (d < best) { best = d; map[j] = lay_e[i]; } }
        for (u16 i = 0; i < no; i++) {
            if (pick[i] == j) { map[j] = own_e[i]; break; }
            u16 d = col_dist(g->pal[j], g->pal[pick[i]]);
            if (d < best) { best = d; map[j] = own_e[i]; }
        }
    }
    u16 m = 0;
    for (u16 i = 0; i < no; i++) { m |= 1 << own_e[i]; ST->esp_col[own_e[i]] = g->pal[pick[i]]; }
    return m;
}
#endif
static void esper_unload(void);
static __attribute__((noinline, optimize("Os"))) bool esper_load(void)
{
    if (!ST->esp) return FALSE;
    u8 hide, line = esp_line_want(&hide);
    if (ST->esp_on && ST->esp_line == line) return TRUE;
    const EsperGfx *g = &esper_gfx[ST->esp - 1];
    u16 done = ST->esp_sent, q = DMA_getQueueTransferSize(), mx = DMA_getMaxTransferSize();
    if (done && line != ST->esp_pline) done = 0;
    u16 room = q < mx ? (mx - q) / 32 : 0;
    if (room < 16 && room < g->ntiles - done) return ST->esp_on;
    if (!done) {
        ST->esp_map[0] = 0; ST->esp_pline = line;
        ST->esp_pown = g->slots;
#if BTL_PLANE_FX
        if (line == PAL0) ST->esp_pown = esper_pal0(g, ST->esp_map);
        else
#endif
        for (u16 v = 1; v < 16; v++) { ST->esp_map[v] = v; ST->esp_col[v] = g->pal[v]; }
    }
    u16 own = ST->esp_pown;
    if (done < g->ntiles) {
        extern u8 *btl_scratch_take(void); extern void btl_scratch_queued(void);
        u8 *buf = btl_scratch_take();
        tilelz_unpack(g->lz, buf, btl_lz_dict);
        u16 n = min(room, g->ntiles - done);
        if (line == PAL0) {
            u8 lut[256];
            for (u16 b = 0; b < 256; b++) lut[b] = ST->esp_map[b >> 4] << 4 | ST->esp_map[b & 15];
            for (u16 i = done * 32, e = (done + n) * 32; i < e; i++) buf[i] = lut[buf[i]];
        }
        if (!DMA_queueDma(DMA_VRAM, buf + done * 32, (ESP_TILE + done) * 32, n * 16, 2)) return ST->esp_on;
        btl_scratch_queued();
        ST->esp_sent = done += n;
        if (done < g->ntiles) return ST->esp_on;
    }
    if (eb == 1) return ST->esp_on;
    ST->esp_sent = 0;
    if (ST->esp_on) esper_unload();
    for (u16 v = 1; v < 16; v++) {
        if (!(own >> v & 1)) continue;
        ST->esp_save[v] = pal_cur[line * 16 + v];
        pal_cur[line * 16 + v] = ST->esp_col[v];
        pal_load(line * 16 + v, 1);
    }
    ST->esp_line = line; ST->esp_own = own; ST->esp_on = 1;
    btl_esp_hide = hide;
    const u8 *rgb = ST->spr_rgb;
    if (rgb[0] | rgb[1] | rgb[2]) pal_offset(line * 16, 16, rgb[0], rgb[1], rgb[2], ST->spr_sub, ~(u32)own);
    return TRUE;
}
static __attribute__((noinline, optimize("Os"))) void esper_unload(void)
{
    if (!ST->esp_on) return;
    ST->esp_on = 0;
    btl_esp_hide = 0;
    u16 base = ST->esp_line * 16;
    for (u16 v = 1; v < 16; v++)
        if (ST->esp_own >> v & 1) { pal_unmod(base + v, 1); pal_cur[base + v] = ST->esp_save[v]; pal_load(base + v, 1); }
    ST->esp_own = 0;
}
static __attribute__((noinline, optimize("Os"))) void esp_check(void)
{
    if (!ST->esp_on) return;
    u8 hide;
    if (esp_line_want(&hide) != ST->esp_line) esper_unload();
}
static void spr_mod(u8 op, u8 b)
{
    if (ST->esp_li) return;
    pal_mod_value(ST->spr_rgb, b, op >= 0xb7);
    ST->spr_sub = op == 0xb1 || op == 0xb8;
    if (!esper_load()) return;
    const u8 *rgb = ST->spr_rgb;
    pal_offset(ST->esp_line * 16, 16, rgb[0], rgb[1], rgb[2], ST->spr_sub, ~(u32)ST->esp_own);
}
static void aura_colours(void)
{
    btl_aura_colours(&ST->lay[1].pal[1]);
    btl_glow_work();
    const u8 *rgb = ST->pal_rgb[1];
    if (rgb[0] | rgb[1] | rgb[2]) pal_offset(16, 16, rgb[0], rgb[1], rgb[2], ST->pal_sub[1], 0);
}
#if BTL_PLANE_FX
static u8 pb_li;
static u8 pb_strip;
static bool pb_fadd;
#define PB_LI pb_li
static bool pb_pearl;
#define PB_PEARL_ON pb_pearl = TRUE
#else
#define PB_PEARL_ON
#define PB_LI 0
#endif
#if BTL_PLANE_FX
static u8 pf_on;
static u8 pf_fdm;
#define PF_FADE_SEE 16
static u8 dm_of(const u8 *rgb) { return max(rgb[0], max(rgb[1], rgb[2])); }
#endif
static u16 col_adj(u8 li, u16 c);
static bool added_see(u8 li);
#define FIG_GLOW (ST->ground_lay == 2 && ST->esp)
#if BTL_PLANE_FX
static u8 pf_add;
#define pf_add_of(li) (pf_add >> (li) & 1)
#else
#define pf_add_of(li) 0
#endif
static bool pick_own(u16 k, u8 li)
{
    const AnimLayer *L = &ST->lay[li];
    return L->on && L->pk && k >= L->pbase && k < L->pbase + L->pk;
}
static u16 pick_raw(u16 k, u8 li)
{
    const AnimLayer *L = &ST->lay[li];
    if (!pick_own(k, li)) return 0xffff;
    u16 c = L->exact ? L->pal[k - L->pbase + 1] : btl_effpal[L->palid][L->pvar][(L->pk == 1 ? 0 : L->pk == 2 ? 1 : 3) + k - L->pbase];
    return col_adj(li, c) == ST->cols[EFF_FIX + k] ? c : 0xffff;
}
WARM_O2 static void lay_fade(u8 li, bool add)
{
    const u8 *rgb = li == 1 ? ST->bg1_rgb : ST->bg3_rgb;
    u16 lit = 0, lit0 = 0;
    u8 dq[3];
    for (u16 ch = 0; ch < 3; ch++) dq[ch] = rgb[ch] < 32 ? lut_q7[rgb[ch]] : divu(rgb[ch] * 7 + 15, 31);
    for (u16 k = 0; k < ST->npick; k++) {
        u16 raw = pf_add_of(li) || (ST->resv >> k & 1) ? 0xffff : pick_raw(k, li);
        if ((li == 2 || FIG_GLOW) && !pick_own(k, li)) continue;
        u16 c = raw != 0xffff ? raw : ST->cols[EFF_FIX + k], out = 0;
        for (u16 ch = 0; ch < 3; ch++) {
            s16 v = (c >> (1 + ch * 4)) & 7, d = dq[ch];
            lit0 = max(lit0, v);
            v = add ? min(v + d, 7) : max(v - d, 0);
            out |= v << (1 + ch * 4);
        }
        for (u16 ch = 0; ch < 3; ch++) lit = max(lit, (out >> (1 + ch * 4)) & 7);
        if (raw != 0xffff && !add && added_see(li) && !(li == 1 && ST->gnd1)) {
            u16 sn = col_adj(li, c), o2 = 0;
            for (u16 ch = 0; ch < 3; ch++) {
                u16 v0 = (c >> (1 + ch * 4)) & 7, v = (out >> (1 + ch * 4)) & 7, s7 = (sn >> (1 + ch * 4)) & 7;
                o2 |= (v0 ? divu_hw(mulu_hw(s7, v) + (v0 >> 1), v0) : 0) << (1 + ch * 4);
            }
            out = o2;
        } else if (raw != 0xffff) out = col_adj(li, out);
        else if (li == 1 && ST->gnd1 && (ST->see_through & 2) && dq[0])
            for (u16 ch = 0; ch < 3; ch++) { u16 g = ST->gnd1 & (0x0e << (ch * 4)); if ((out & (0x0e << (ch * 4))) < g) out = (out & ~(0x0e << (ch * 4))) | g; }
        else if (!add && li == 1 && ST->ground_lay == 2 && !ST->esp)
            for (u16 ch = 0; ch < 3; ch++) { u16 m = 0x0e << (ch * 4), g = ST->ground & m; if ((out & m) < g) out = (out & ~m) | g; }
        u8 sl = ST->pick_slot[k];
        if (pal_cur[EFF_CRAM(sl)] != out) { pal_cur[EFF_CRAM(sl)] = out; pal_load(EFF_CRAM(sl), 1); }
    }
    bool dark = lit < 4;
#if BTL_PLANE_FX
    pf_fdm = add ? 0 : dm_of(rgb);
    if (pf_on == li && !add) dark = (ST->see_through >> li & 1) && !pf_add_of(li) ? lit <= 1 : !lit;
#endif
    if (add && (ST->ground_lay >> li & 1)) dark = FALSE;
    if (ST->cshape == 2) dark = FALSE;
    bool *dk = li == 1 ? &ST->bg1_dark : &ST->bg3_dark;
    if (dark != *dk) { *dk = dark; ST->bg_dirty = ST->bg_now = TRUE; if (li == 1) ST->bg_d1 = TRUE; }
    u16 u = 0, dm = max(rgb[0], max(rgb[1], rgb[2]));
    if (!add && lit0 >= 4) u = min(divu(dm * 7 * 32, (lit0 - 3) * 31 - 15), 32);
    u8 see = min(u, 16), hide = u > 16 ? u - 16 : 0;
    if (ST->see_through >> li & 1) { see = 0; hide = u >> 1; }
    if (see != ST->dis_see || hide != ST->dis_hide) { ST->dis_see = see; ST->dis_hide = hide; ST->bg_dirty = TRUE; if (li == 1) ST->bg_d1 = TRUE; }
}
static void bg3_mod(u8 op, u8 b)
{
    pal_mod_value(ST->bg3_rgb, b, op == 0xb3 || op == 0xb4);
    const AnimLayer *L = &ST->lay[2];
#if BTL_PLANE_FX
    if (PB_LI == 2) { pb_fadd = op == 0xab || op == 0xb3; return; }
#endif
    if (L->on && !L->blank) lay_fade(2, op == 0xab || op == 0xb3);
}
static void streak_colour(const AnimLayer *L, const u8 *add)
{
    u16 c = 0;
    for (u16 ch = 0; ch < 3; ch++)
        c |= min(((ST->streak_g >> (1 + ch * 4)) & 7) + lut_q7[min(add[ch] + (ch == 2 ? 8 : 0), 31)], 7) << (1 + ch * 4);
    u8 k = EFF_CRAM(ST->pick_slot[L->pbase]);
    pal_cur[k] = ST->cols[EFF_FIX + L->pbase] = c;
    pal_load(k, 1);
    bool dark = add[2] < 8;
    if (dark != ST->bg1_dark) { ST->bg1_dark = dark; ST->bg_dirty = ST->bg_now = ST->bg_d1 = TRUE; }
}
static void bg1_mod(u8 op, u8 b)
{
    if (ST->esp && ST->esp_li == 1) {
        pal_mod_value(ST->spr_rgb, b, op >= 0xce);
        ST->spr_sub = op == 0xcc || op == 0xcf;
        if (!esper_load()) return;
        const u8 *rgb = ST->spr_rgb;
        pal_offset(ST->esp_line * 16, 16, rgb[0], rgb[1], rgb[2], ST->spr_sub, ~(u32)ST->esp_own);
        return;
    }
    pal_mod_value(ST->bg1_rgb, b, op >= 0xce);
    u8 sub = max(ST->bg1_rgb[0], max(ST->bg1_rgb[1], ST->bg1_rgb[2]));
    if (ST->bake == 1 && btl_mon_own && (op == 0xcc || op == 0xcf) && ST->grid[0].fi != 0xffff) {
        const Thread *t = &ST->th[BG1_THREAD];
        const AnimLayer *A = &ST->lay[1];
        ST->ax0 = t->px + t->ox - anc_x(A, FALSE);
        ST->ay0 = t->py + t->oy - (A->anc ? A->ay : A->fh * 8);
        ST->bake = 2;
        ST->bake_lv = 0;
        ST->bake_max = max(sub, 1);
        ST->bake_side = btl_bake_aura(0);
        aura_colours();
    }
    if (ST->bake == 2) {
        u16 lv = 16 - min(16, divu_hw(sub * 16 + ST->bake_max - 1, ST->bake_max));
        while (ST->bake_lv < lv) btl_bake_aura(++ST->bake_lv);
        if (!lv && ST->bake_lv == 16) {
            extern void btl_unbake_aura_mon(void);
            btl_unbake_aura_mon();
            if (ST->bake_side) { btl_unbake_aura_side(); ST->bake_side = FALSE; }
            ST->bake = 0;
        }
    }
    const AnimLayer *L = &ST->lay[1];
#if BTL_PLANE_FX
    if (PB_LI == 1) { pb_fadd = op == 0xcd || op == 0xce; return; }
#endif
    if (L->on && !L->blank && !ST->streak) {
        lay_fade(1, op == 0xcd || op == 0xce);
        if (FIG_GLOW && ST->esp_on) {
            const u8 *rgb = ST->bg1_rgb;
            pal_offset(ST->esp_line * 16, 16, rgb[0] + 9, rgb[1], rgb[2], FALSE, ~(u32)ST->esp_own);
        }
        return;
    }
    if (!L->on || (!L->blank && !ST->streak) || (ST->math & 0x81) != 0x01 || btl_mon_own) return;
    u8 add[3];
    for (u16 c = 0; c < 3; c++) {
        u16 sum = 0;
        for (u16 v = 1; v < 8; v++) sum += (L->snes[v] >> (c * 5)) & 0x1f;
        s16 a = divu(sum, 7) - (op == 0xcd || op == 0xce ? -ST->bg1_rgb[c] : ST->bg1_rgb[c]);
        add[c] = clamp(a + 2, 0, 31) & ~3;
    }
    if (add[0] == ST->bg1_add[0] && add[1] == ST->bg1_add[1] && add[2] == ST->bg1_add[2]) return;
    if (ST->streak && L->pk) streak_colour(L, add);
    ST->bg1_add[0] = add[0]; ST->bg1_add[1] = add[1]; ST->bg1_add[2] = add[2];
    pal_offset(0, 32, add[0], add[1], add[2], FALSE, SKIP_UI0 | SKIP_PB | SKIP_EFF << 16);
    pal_offset(32, 32, add[0], add[1], add[2], FALSE, SKIP_CHR);
}
static u8 grad_ad, grad_ae;
static s16 grad_char = -1;
static bool grad_mon_off;
static void rainbow(const Thread *t, u8 b)
{
    if (b == 0xff) {
        pal_offset(16, 16, 0, 0, 0, FALSE, SKIP_EFF);
        if (grad_char >= 0) pal_offset(grad_char, 7, 0, 0, 0, FALSE, 0);
        grad_char = -1;
        grad_mon_off = FALSE;
        return;
    }
    grad_char = -1;
    if (t && !(t->target & 0x80)) {
        extern u8 btl_slot_obj(u8 slot);
        extern s16 obj_own_cram(u8 oi);
        u8 oi = btl_slot_obj(t->target & 3);
        if (oi != 0xff) grad_char = obj_own_cram(oi);
    }
    static const u8 colours[8] = { 0x80, 0x40, 0x60, 0x20, 0xa0, 0xc0, 0x80, 0x20 };
    u16 sum[3] = { 0, 0, 0 };
    u8 ci = grad_ae >> 5, x = grad_ad & 31, col = colours[ci];
    for (u16 y = 1; y < 151; y++) {
        s16 v = (x < 16 ? x : 31 - x) - b;
        if (v > 0) for (u16 c = 0; c < 3; c++) if (col & (0x20 << c)) sum[c] += v;
        x = (x + 1) & 31;
        if (!x) col = colours[ci = (ci + 1) & 7];
    }
    grad_ad++;
    grad_ae++;
    u8 r = divu(sum[0], 150), g = divu(sum[1], 150), bl = divu(sum[2], 150);
    if (!grad_mon_off) pal_offset(16, 16, r, g, bl, FALSE, SKIP_EFF);
    if (grad_char >= 0) pal_offset(grad_char, 7, r, g, bl, FALSE, 0);
}
static s16 sine_mul(u8 ang, u16 v) { return muls_hw(btl_sine16[ang], (v & 0xff) * 2) >> 16; }
static void vec_place(Thread *t)
{
    t->ox = sine_mul(t->vang + 0x40, t->vpos);
    t->oy = sine_mul(t->vang, t->vpos);
}
static void boomerang_pos(Thread *t)
{
    s16 p = sine_mul(t->wave, t->vmag);
    t->ox = sine_mul(t->vang + 0x40, p);
    t->oy = sine_mul(t->vang, p) + sine_mul((u8)(((t->wave + 0x40) << 1) + 0x90), 0x18);
}

static s16 vec_thread_pos(Thread *t, BtlChar *c)
{
    s16 x = sine_mul(t->vang + 0x40, t->vpos), y = sine_mul(t->vang, t->vpos);
    t->ox = x; t->oy = y;
    u16 q = lut_recip[t->vmag > 0xff ? 0xff : t->vmag ? t->vmag : 1];
    u32 p = mulu_hw(t->vpos & 0xff, q);
    s16 j = sine_mul((((p >> 8) & 0xff) >> 1) + 0x80, 0x20);
    if (c) { c->off_x = x; c->off_y = y; c->jump = j; }
    return j;
}
static u8 z72;
static u8 gfx_rand(void) { return rng_tbl[z72++]; }
static void vec_calc(Thread *t)
{
    s16 x1 = min(t->apx, 255), y1 = min(t->apy, 255), x2 = min(t->tpx, 255), y2 = min(t->tpy, 255);
    u16 ax = abs(x1 - x2), ay = abs(y1 - y2);
    t->vang = vec_angle(t);
    t->vmag = btl_hypot[(ay & 0xf8) * 4 + (ax >> 3)];
    t->vpos = 0;
}
static u8 steer_max, steer_n;
static COLD_OS __attribute__((noinline)) bool steer(Thread *t, s16 *x, s16 *y, u8 speed, u8 mask)
{
    s16 x1 = clamp(*x, 0, 255), y1 = clamp(*y, 0, 255), x2 = min(t->tpx, 255), y2 = min(t->tpy, 255);
    s8 d = vec_ang(x1, y1, x2, y2) - t->vang;
    u8 k = min((u8)abs(d), steer_max);
    if (steer_max < 0x10 && !(++steer_n & mask)) steer_max++;
    t->vang += d < 0 ? -k : k;
    if (btl_hypot[(abs(y1 - y2) & 0xf8) * 4 + (abs(x1 - x2) >> 3)] < speed + 4) return FALSE;
    *x += sine_mul(t->vang + 0x40, speed);
    *y += sine_mul(t->vang, speed);
    return TRUE;
}
static s16 target_half(const Thread *t)
{
    if (!(t->target & 0x80)) return 12;
    s16 cx, cy, top, bot; u8 w;
    btl_mon_box((t->target & 0x0f) - 4, &cx, &cy, &top, &bot, &w);
    return (bot - top) >> 1;
}
static void pal_pick(void);
static void magicite_pick(void);
static bool spr_idle; static u16 reflect_mask, wpn_script; static u8 blk_type;
static void layer_map(u8 li);
static void layer_set_map(u8 li, const u8 *m);
static bool col_shown(u8 li, u16 snes);
static u16 layer_col(u8 li, u16 v);
static __attribute__((noinline, optimize("Os"))) void layer_pal(AnimLayer *L, u8 pal)
{
    for (u16 v = 0; v < 8; v++) {
        L->pal[v] = btl_attack_pal[pal][v];
        L->snes[v] = btl_attack_pal_snes[pal][v];
        L->perm[v] = v;
    }
    L->palid = pal < 240 ? pal : 0;
}

static __attribute__((noinline, optimize("Os"))) void target_pal(u8 target)
{
    const u16 *s = ST->lay[0].snes;
    u8 map[8] __attribute__((aligned(4)));
    for (u16 v = 0; v < 8; v++) {
        u16 c = pal_from_555(s[v]), bd = 0xffff;
        for (u16 k = 1; k < 16 && (target & 0x80); k++) {
            u16 p = pal_cur[PAL1 * 16 + k], d = 0;
            for (u16 ch = 1; ch < 12; ch += 4) {
                s16 e = ((c >> ch) & 7) - ((p >> ch) & 7);
                u16 q = mulu_hw(e < 0 ? -e : e, e < 0 ? -e : e);
                d += ch == 5 ? q << 2 : ch == 1 ? q << 1 : q;
            }
            if (d < bd) { bd = d; map[v] = k; }
        }
    }
    btl_target_pal(target, map, s);
}
bool btl_no_run;
static s16 pick_of(u8 sl)
{
    for (u16 k = 0; k < ST->npick; k++) if (ST->pick_slot[k] == sl) return k;
    return -1;
}
#if BTL_PLANE_FX
static u8 pf_li, pf_on;
static u8 disc_tint;
static u8 pf_add;
#endif
static void cycle_pal(bool right, u8 range, u8 b)
{
    u8 id = b >> 4, li = id == 11 ? 0 : (id == 3 || id == 4) ? 1 : id == 1 ? 2 : 3;
    if (ST->cyc[id]) { ST->cyc[id]--; return; }
    ST->cyc[id] = b & 0x0f;
    if (ST->cyc[id]) ST->cyc[id]--;
    if (li == 3 || !ST->lay[li].on || ST->ground_lay == 1 || (li == 1 && FIG_GLOW)) return;
    if (li == 1 && ST->streak) { ST->streak_x += 88; ST->bg_dirty = ST->bg_d1 = TRUE; return; }
    AnimLayer *L = &ST->lay[li];
    u8 first = range >> 4, n = range & 0x0f;
    if (n < 2 || first + n > 8) return;
    u16 p = right ? L->pal[first + n - 1] : L->pal[first], q = right ? L->snes[first + n - 1] : L->snes[first];
    u8 o = right ? L->perm[first + n - 1] : L->perm[first];
    if (right) for (u16 k = first + n - 1; k > first; k--) { L->pal[k] = L->pal[k - 1]; L->snes[k] = L->snes[k - 1]; L->perm[k] = L->perm[k - 1]; }
    else for (u16 k = first; k < first + n - 1; k++) { L->pal[k] = L->pal[k + 1]; L->snes[k] = L->snes[k + 1]; L->perm[k] = L->perm[k + 1]; }
    L->pal[right ? first : first + n - 1] = p;
    L->snes[right ? first : first + n - 1] = q;
    L->perm[right ? first : first + n - 1] = o;
    if (li == 1 && ST->bake == 2) aura_colours();
    if (L->blank) return;
    bool pfc = FALSE;
#if BTL_PLANE_FX
    pfc = (li == pf_on || li == pf_li) && li;
    if (pfc) {
        u8 bit = li == 1 ? 0x01 : 0x04;
        if ((ST->math & bit) && !(ST->math & 0xc0) && !(ST->see_through >> li & 1) && !(ST->ground_lay >> li & 1)) {
            pf_add |= 1 << li;
            ST->see_through |= 1 << li;
            pal_pick();
        }
    }
#endif
    bool dz = FALSE;
    for (u16 k = first; k < first + n; k++) if (L->m[k]) dz = TRUE;
    if (dz) {
        u8 m[16] __attribute__((aligned(4)));
        memcpy(m, L->m, 16);
        for (u16 k = first; k < first + n; k++) { if (m[k] == DITH_CLEAR) m[8 + k] = 0; m[k] = 0; }
        layer_set_map(li, m);
    }
    u16 busy = 0, self = 0;
    for (u16 l = 0; l < 3; l++) {
        if (!ST->lay[l].on) continue;
        for (u16 v = 1; v < 8; v++) {
            if (l == li && v >= first && v < first + n) continue;
            s16 pk = pick_of(ST->lay[l].m[8 + v]);
            if (pk >= 0) { busy |= 1 << pk; if (l == li) self |= 1 << pk; }
            pk = pick_of(ST->lay[l].m[v]);
            if (pk >= 0) { busy |= 1 << pk; if (l == li) self |= 1 << pk; }
        }
    }
    bool own = TRUE, shown = TRUE;
    u16 used = 0;
    for (u16 k = first; k < first + n; k++) {
        s16 pk = pick_of(L->m[8 + k]);
        if (pk < 0 || ((used | busy) >> pk & 1)) own = FALSE; else used |= 1 << pk;
        if (!col_shown(li, L->snes[k])) shown = FALSE;
    }
    if (pfc) shown = TRUE;
    if (!own && shown) {
        u8 take[MAX_PICKS], nt = 0;
        u16 stolen = 0;
        for (u16 pk = 0; pk < ST->npick; pk++) if (!(busy >> pk & 1)) take[nt++] = pk;
        for (s16 pk = ST->npick - 1; pk >= 0 && nt < n; pk--)
            if (((busy & ~self) >> pk & 1) && !(disc_tint && pick_own(pk, 0))) { take[nt++] = pk; stolen |= 1 << pk; }
        if (!nt && disc_tint) return;
        if (nt) {
            u8 m[16] __attribute__((aligned(4)));
            memcpy(m, L->m, 16);
            for (u16 k = 0; k < n; k++) {
                u8 pk = take[nt >= n ? k : divu(k * nt, n)];
                m[8 + first + k] = ST->pick_slot[pk];
                ST->resv |= 1 << pk;
            }
            layer_set_map(li, m);
            for (u16 l = 0; l < 3 && stolen; l++) {
                if (l == li || !ST->lay[l].on) continue;
                bool hit = FALSE;
                for (u16 v = 1; v < 8; v++) {
                    s16 pk = pick_of(ST->lay[l].m[8 + v]), pd = pick_of(ST->lay[l].m[v]);
                    if ((pk >= 0 && (stolen >> pk & 1)) || (pd >= 0 && (stolen >> pd & 1))) hit = TRUE;
                }
                if (hit) layer_map(l);
            }
            own = TRUE;
        }
    }
    if (own) {
        u16 seen = 0;
        u8 lum[MAX_PICKS], mr[MAX_PICKS], mg[MAX_PICKS], mb[MAX_PICKS], mn[MAX_PICKS];
        for (u16 k = first; k < first + n; k++) {
            s16 pk = pick_of(L->m[8 + k]);
            u16 c = layer_col(li, k);
            if (pfc) {
                if (!(seen >> pk & 1)) { mr[pk] = mg[pk] = mb[pk] = mn[pk] = 0; }
                seen |= 1 << pk;
                mr[pk] += (c >> 1) & 7; mg[pk] += (c >> 5) & 7; mb[pk] += (c >> 9) & 7; mn[pk]++;
                continue;
            }
            u8 lv = ((c >> 1) & 7) + ((c >> 5) & 7) + ((c >> 9) & 7);
            if ((seen >> pk & 1) && lv <= lum[pk]) continue;
            seen |= 1 << pk; lum[pk] = lv;
            ST->cols[EFF_FIX + pk] = c;
        }
        if (pfc)
            for (u16 pk = 0; pk < ST->npick; pk++) {
                if (!(seen >> pk & 1)) continue;
                u8 h = mn[pk] >> 1;
                ST->cols[EFF_FIX + pk] = divu(mr[pk] + h, mn[pk]) << 1 | divu(mg[pk] + h, mn[pk]) << 5 | divu(mb[pk] + h, mn[pk]) << 9;
            }
        if (!(ST->bg1_rgb[0] | ST->bg1_rgb[1] | ST->bg1_rgb[2] | ST->bg3_rgb[0] | ST->bg3_rgb[1] | ST->bg3_rgb[2]))
            for (u16 pk = 0; seen; pk++, seen >>= 1) {
                if (!(seen & 1)) continue;
                u8 sl = ST->pick_slot[pk];
                u16 c = ST->cols[EFF_FIX + pk];
                if (pal_cur[EFF_CRAM(sl)] != c) { pal_cur[EFF_CRAM(sl)] = c; pal_load(EFF_CRAM(sl), 1); }
            }
        return;
    }
    layer_map(li);
}
extern const s8 title_wave[256];
static s8 sine8(u8 a, u8 amp)
{
    s8 s = title_wave[a];
    return s < 0 ? -(s8)(mulu_hw((u8)~s, amp) >> 8) : (s8)(mulu_hw(s, amp) >> 8);
}
static u16 frame_end(u16 fi)
{
    u16 a = btl_frame_ptrs[fi], e = btl_frame_ptrs[fi + 1];
    return e < a ? a + 512 : e;
}

static void oval_begin(void);
static u16 circle_cost;
void btl_member_tint(u8 slot, u16 add);
static void circle_init(u8 shape)
{
    disc_tint = 0;
    ST->cshape = shape;
    circle_cost = 0;
    ST->crows = 0;
    ST->udirty = FALSE;
}
u8 *triangle_spans;
static u8 triangle_state[4], triangle_mode;
extern void triangle_build(u8 *spans, const u8 *state, u16 mode);
static void triangle_update(u16 mode)
{
    _Static_assert(__builtin_offsetof(BtlAnimState, cc) == __builtin_offsetof(BtlAnimState, cw) + 132, "cw / cc together hold the triangle's 224 bytes");
    triangle_spans = ST->cw;
    triangle_mode = mode;
    ST->ctop = 2;
    ST->udirty = TRUE;
}

static u8 edge_l(u8 c, u8 h) { return c < h ? 0 : c - h; }
static u8 edge_r(u8 c, u8 h) { return c + h >= 0xff ? 0xff : c + h; }

#ifndef PF_PACE
#define PF_PACE 1
#endif
static u8 pace_acc, pace_d = 1, pace_wait;
static bool pace_on;
static void circle_pace(u8 r)
{
    if (!PF_PACE) return;
    u16 c;
    if (circle_cost) c = circle_cost;
    else if (ST->cshape == 1 && (ST->win & 2)) c = r <= 12 ? 256 : r < 28 ? 256 + (r - 12) * 16 : r <= 116 ? 512 : r < 127 ? 512 + (r - 116) * 8 : 410;
    else if (ST->cshape == 1 && (ST->win & 4)) c = r < 20 ? 384 : 512;
    else if (ST->cshape == 3 && (ST->win & 4)) c = 512;
    else if (ST->cshape == 0 && (ST->win & 4) && ST->bg1_away) c = 512;
    else return;
    c += pace_acc;
    pace_d = c >> 8; pace_acc = c;
    pace_on = TRUE;
}
static void circle_update(void)
{
    if (!(ST->csize & 0x7f)) return;
    if (ST->cshape == 1) ST->cang += 2;
    ST->ux = ST->cx; ST->usize = ST->csize; ST->uang = ST->cang; ST->uvsize = ST->vsize;
    if (ST->cshape == 2) {
        s16 v = (ST->csize & 0x7f) + sine8(ST->cang, ST->csize & 0x7f);
        ST->usize = clamp(v, 1, 127);
        ST->uang = ST->cang += 8;
    }
    ST->cmid = ST->cy;
    ST->ctop = ST->cshape == 2 ? 2 : ST->cshape == 3;
    if (ST->cshape == 2) triangle_spans = ST->cw;
    ST->ov_dirty = TRUE;
    ST->udirty = TRUE;
    circle_pace(ST->csize & 0x7f);
}
static void grid_build(u16 k, u16 fi);
u16 circle_oct(u8 *hw, u16 r);
void blob_rows(u8 *spans, const u8 *hw, const s8 *wave, s16 row, u16 m, u16 ux, u16 ph);
static void blob_spans(const u8 *hw, u8 m)
{
    s16 row = 128 - ST->cmid;
    blob_rows(triangle_spans, hw, title_wave, row, m, ST->ux, (u8)(ST->uang + 4 + row * 4));
}
static void circle_build(void)
{
    ST->udirty = FALSE;
    if (ST->ctop == 2 && ST->cshape != 2) {
        triangle_build(triangle_spans, triangle_state, triangle_mode);
        pf_cg++;
        return;
    }
#if BTL_PLANE_FX
    {
        static u32 s0, s1;
        u32 a = ST->ux | ST->usize << 8 | (u32)ST->uang << 16 | (u32)ST->uvsize << 24;
        u32 b = ST->cshape | ST->cmid << 8 | (u32)ST->ctop << 16 | (u32)ST->cspeed << 24;
        if (a != s0 || b != s1) { s0 = a; s1 = b; pf_cg++; }
    }
#endif
    u8 r = ST->usize & 0x7f;
    u8 bhw[132];
    u8 *hw = ST->cshape == 2 ? bhw : ST->cw, *cen = ST->cc;
    u16 nm = circle_oct(hw, r);
    u8 n = nm >> 8, m = nm;
    u8 lx = ST->ux;
    if (ST->cshape == 1) {
        u8 v = ST->uvsize & 0x7f, amp = ST->cspeed;
        if (v > r && r) amp = udiv32(mulu_hw(amp, r), v, NULL);
        u8 ph = ST->uang;
#if BTL_PLANE_FX
        s8 *const wob = fx_tab.wob; static u8 wob_amp = 0xff, wob_last = 0xff;
        if (ST->wob_new) { ST->wob_new = FALSE; wob_amp = 0xff; }
        if (!(ph & 1) && amp != wob_amp && amp == wob_last) {
            for (u16 a = 0; a < 128; a++) wob[a] = sine8(a << 1, amp);
            wob_amp = amp;
        }
        wob_last = amp;
        if (!(ph & 1) && amp == wob_amp)
            for (u16 k = 0; k < n; k++) { ph += 4; cen[k] = lx = ST->ux + wob[ph >> 1]; }
        else
#endif
        for (u16 k = 0; k < n; k++) { ph += 4; cen[k] = lx = ST->ux + sine8(ph, amp); }
    } else if (ST->cshape != 2) memset(cen, lx, m);
    if (ST->cshape == 1) memset(cen + n, lx, m - n);
    if (ST->cshape == 6) {
        u8 o = 0;
        for (u16 k = 0; k < m; k += 2) { hw[o] = hw[k]; cen[o++] = cen[k]; }
        m = o;
    }
    if (ST->cshape == 4) {
        u8 o = min(m * 2, 128);
        for (s16 k = o - 1; k >= 0; k--) { hw[k] = hw[k >> 1]; cen[k] = cen[k >> 1]; }
        m = o;
    }
    ST->crows = m;
    if (ST->cshape == 2) blob_spans(hw, m);
}
static bool circle_mirror(const Thread *t)
{
    return ((t->attacker & 0x80) ? btl_mon_facing((t->attacker & 0x0f) - 4) : ST->chars[t->attacker & 3].facing) & 1;
}
static COLD_OS void attacker_tint(const Thread *t)
{
    bool on = (ST->csize & 0x7f) >= 12;
    if (on == (disc_tint == 2)) return;
    disc_tint = on ? 2 : 1;
    if (on) btl_member_tint(t->attacker & 3, ST->lay[1].snes[7]); else btl_target_pal(t->attacker & 3, NULL, NULL);
}
static void circle_move(s8 dx, s8 dy, s8 ds, bool size)
{
    if (dx >= 0 || ST->cx >= 0x21) { u8 v = ST->cx + dx; ST->cx = v >= ST->cfx ? ST->cfx : v; }
    u8 v = ST->cy + dy;
    ST->cy = v >= ST->cfy ? ST->cfy : v;
    if (size) {
        v = ST->csize + ds; ST->csize = v >= ST->cfsize ? ST->cfsize : v;
        v = ST->vsize + ds; ST->vsize = v >= ST->vfsize ? ST->vfsize : v;
    }
}

static void win_row(WinRow *w, s16 y, s16 n)
{
    w->all_l = 0; w->all_r = 255; w->any_l = 255; w->any_r = 0;
    for (s16 r = y + 2; r < y + n; r += 4) {
        s16 row = r + 128 - ST->cmid, j = row >= 128 ? row - 128 : ST->ctop ? 0 : 127 - row;
        bool on = r >= 0 && r < 224 && row <= 255 && (row >= 0 || ST->ctop) && j < ST->crows;
        s16 l = on ? edge_l(ST->cc[j], ST->cw[j]) : 255, rr = on ? edge_r(ST->cc[j], ST->cw[j]) : 0;
        if (ST->ctop == 2) {
            l = r >= 0 && r < 224 ? triangle_spans[r >> 1] : 255;
            rr = r >= 0 && r < 224 ? triangle_spans[112 + (r >> 1)] : 0;
        }
        if (l > rr) { w->all_l = 255; w->all_r = 0; continue; }
        if (l > w->all_l) w->all_l = l;
        if (rr < w->all_r) w->all_r = rr;
        if (l < w->any_l) w->any_l = l;
        if (rr > w->any_r) w->any_r = rr;
    }
}
static void thread_stop(Thread *t, u16 op_at)
{
    if (DBG) { debug_log[6] = S(op_at); debug_log[7] = op_at; }
    t->active = FALSE;
}
static inline u8 layer_no(const AnimLayer *L) { return L == &ST->lay[0] ? 0 : L == &ST->lay[1] ? 1 : 2; }
static u16 thread_no(const Thread *t)
{
    _Static_assert(sizeof(Thread) == 56, "thread_no: the inverse is for 56-byte threads");
    return (u16)mulu_hw((u16)((const u8 *)t - (const u8 *)ST->th) >> 3, 0x6DB7);
}

static u16 anim_sfx = 0xffff;
static u8 dir_save_face, dir_save_vflip;
#ifndef BTL_F7_FENCE
#define BTL_F7_FENCE 0
#endif
static bool deep_any;
static bool f7_prev;
static s16 tn_cx, tn_cy;
static u8 tn_xa, tn_ya, tn_r, tn_n;
static bool f7_fence;
static bool vec_own;
static u8 bg_shake;
static void thread_run(Thread *t)
{
    BtlChar *c = attacker_char(t);
    for (u16 guard = 0; guard < 256; guard++) {
        u16 at = t->pc;
        u8 op = S(t->pc++);
        if (op < 0x80) {
            t->frame = op == 0x1f ? 0x1f : (op + t->frame_off) & 0x7f;
            return;
        }
        switch (op) {
        case 0xff:
            t->active = FALSE;
            if (t->layer == 2 && (u16)(at - btl_attack_script_ptrs[0x23a]) < 0x80) magicite_pick();
            return;
        case 0x80: {
            u8 sub = S(t->pc++);
            switch (sub) {
            case 0x7d: {
                u8 off = S(t->pc++);
                if (btl_dragon_horn) t->pc += off;
                break;
            }
            case 0x18: break;
            case 0x19:
                if (sketch_on) {
                    u16 h = sketch_cells.height >> 3;
                    t->py += (16 - h) * 8 - (h == 16 ? 52 : 44);
                }
                break;
            case 0x8b: sfx_test_sys(0x0c); break;
            case 0x1c: if (brightness >= 0x10) brightness -= 0x10; else brightness = 0;
                fade_state = 0; pal_changed(); break;
            case 0x26: btl_char_pal_off = S(t->pc++); break;
            case 0x27:
                btl_esper_hide = S(t->pc++);
                esp_check();
                break;
            case 0x29: btl_esper_noind = S(t->pc++); break;
            case 0x2b: case 0x2c:
                layer_pal(&ST->lay[sub - 0x2a], S(t->pc++));
                ST->lay[sub - 0x2a].nopal = FALSE;
                pal_pick();
                break;
            case 0x2d: {
                u8 ty = btl_battle_type() & 3;
                if (ty == 3) ty = !(t->attacker & 0x80) && (t->attacker & 3) >= 2 ? 1 : 2;
                t->pc = S16(t->pc + ty * 2);
                break;
            }
            case 0x31: case 0x63:
                t->oy = sine8(t->wave, sub == 0x31 ? 0x50 : 0x20);
                t->wave += S(t->pc++);
                break;
            case 0x32: t->pc = S16(t->pc + (t->flip ? 2 : 0)); break;
            case 0x69: disc_tint = !(t->attacker & 0x80); break;
            case 0x17: break;
            case 0x3b: target_pal(t->target); break;
            case 0x3c: btl_target_pal(t->target, NULL, NULL); break;
            case 0x4e: t->frame_off = 0; break;
            case 0x00:
                if (c) { t->tpx = c->pos_x + c->anim_off_x; t->tpy = c->pos_y; }
                break;
            case 0x0f:
                steer_max = 8; steer_n = 0;
                t->vang = (t->flip ? 0xfc : 0x7c) + (gfx_rand() & 7);
                break;
            case 0x3d: {
                s16 x, y;
                vec_bottom(t->target, &x, &y);
                t->tpx = clamp(x + (t->flip ? -0x18 : 0x18), 0, 255);
                t->tpy = y - 8;
                if (c) t->vang = vec_ang(clamp(c->pos_x + c->off_x + c->anim_off_x, 0, 255), clamp(c->pos_y + c->off_y, 0, 255), t->tpx, min(t->tpy, 255)) + 0x28;
                steer_max = 4; steer_n = 0;
                break;
            }
            case 0x3f: {
                s16 px = ST->th[BG1_THREAD].px;
                u8 at8 = (u8)(px - (btl_battle_type() == 2 ? 0 : 8)) >> 3;
                if ((px & 0x100) || (at8 != (u8)t->apx >> 3 && at8 != (u8)-t->apx >> 3)) t->pc -= 3;
                break;
            }
            case 0x4a: memset(ST->step_fwd, 0, sizeof(ST->step_fwd)); break;
            case 0x65:
                if (!(game_frame & 7)) {
                    static const u8 rb[8] = { 0xc0, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc1, 0xc3 };
                    layer_pal(&ST->lay[0], rb[gfx_rand() & 7]);
                    pal_pick();
                }
                break;
            case 0x66: t->ox = t->oy = 0; break;
            case 0x6a: t->py += target_half(t) - t->fh * 8; break;
            case 0x6b: t->py += t->fh * 8 - target_half(t); break;
            case 0x7c: {
                u8 w = t->attacker; t->attacker = t->target; t->target = w;
                s16 v = t->apx; t->apx = t->tpx; t->tpx = v;
                v = t->apy; t->apy = t->tpy; t->tpy = v;
                break;
            }
            case 0x43: case 0x4b: case 0x51: case 0x59: t->pc++; break;
#if BTL_PLANE_FX
            case 0x55:
                if (S(t->pc++)) pb_strip++; else pb_strip = 1;
                ST->bg_dirty = ST->bg_d1 = TRUE;
                break;
#endif
            case 0x1e: t->py = ((t->py - 1) & ~7) + (t->py & 7) + 1; break;
            case 0x23: t->py++; break;
            case 0x20: PB_PEARL_ON; break;
            case 0x1f: case 0x22: case 0x38: case 0x53: case 0x54: case 0x56:
            case 0x5a: case 0x5b: case 0x5c: case 0x64: break;
            case 0x0e: mvec_x = mvec_y = 0; break;
            case 0x0c: {
                const Thread *f = &ST->th[thread_no(t) & ~7];
                t->px = f->px; t->py = f->py; t->ox = f->ox; t->oy = f->oy;
                break;
            }
            case 0x10: t->px = t->tpx; t->py = t->tpy; break;
            case 0x1b: vec_own = TRUE; break;
            case 0x01:
                if (c) c->off_x = c->off_y = 0;
                t->ox = t->oy = 0;
                break;
            case 0x02:
                if (c) { dir_save_face = c->facing; dir_save_vflip = c->vflip; }
                break;
            case 0x03:
                if (c) { c->facing = dir_save_face; c->vflip = dir_save_vflip; }
                break;
            case 0x13:
                if (!(t->target & 0x80)) btl_imp_gfx ^= 1 << (t->target & 3);
                else btl_mon_imp((t->target & 0x0f) - 4);
                break;
            case 0x11: t->vang = gfx_rand(); t->vtotal = 0; break;
            case 0x12: t->vang = 0; t->vtotal = 0; break;
            case 0x4f:
                if (c) { t->px = c->pos_x + c->off_x + c->anim_off_x + 8; t->py = c->pos_y - 8 + c->off_y; }
                break;
            case 0x88:
                if (!(t->target & 0x80)) {
                    const BtlChar *k = &ST->chars[t->target & 3];
                    t->px = k->pos_x + k->off_x + k->anim_off_x + 8; t->py = k->pos_y - 8 + k->off_y;
                }
                break;
            case 0x50: t->pc++; ST->hrand = TRUE; ST->hrand_t++; break;
            case 0x5d: t->oy += sine8(t->wave++ << 2, 0x18); break;
            case 0x0a:
                t->oy = sine8(t->vang ^ t->vtotal, 0x30);
                t->ox = sine8(t->vang + 0x20, 0x30);
                t->vang -= 4;
                break;
            case 0x86: case 0x87: case 0x8c: { u8 id = S(t->pc++); anim_sfx = id ? id : ST->sfx; break; }
            case 0x72: {
                s8 d = S(t->pc);
                if (!t->missed) t->pc += d;
                t->pc++;
                break;
            }
            case 0x6d: break;
            case 0x24: ST->hrand = FALSE; ST->lw_sa[1] = 0xff; break;
            case 0x25: if (!ST->bg1_away) ST->lw_sa[0] = 0xff; break;
            case 0x46:
                if (sketch_on) sketch_map = S(t->pc) == 0x28;
                ST->bg1_away = S(t->pc++) == 0x61; break;
            case 0x3e:
                if (sketch_on) sketch_screen = (S(t->pc) & 1) != 0;
                if (ST->cshape == 3 && !(S(t->pc) & 0x01) && (t->target & 0x80)) {
                    extern void btl_xfer_wipe(u8 m);
                    btl_xfer_wipe((t->target & 0x0f) - 4);
                }
                t->pc++;
                break;
            case 0x47: t->pc++; break;
            case 0x48:
                if (t->target & 0x80) { extern void btl_mon_clear(u8 m); btl_mon_clear((t->target & 0x0f) - 4); }
                break;
            case 0x45: t->pc++; break;
            case 0x15: ST->cx = t->px + t->ox; ST->cy = t->py + t->oy; break;
            case 0x2e: t->px = S(t->pc); t->py = S(t->pc + 1); t->pc += 2; break;
            case 0x44:
                if (t > ST->th) {
                    const Thread *q = t - 1;
                    t->apx = q->apx; t->apy = q->apy; t->tpx = q->tpx; t->tpy = q->tpy; t->flip = q->flip;
                    t->px = q->px; t->py = q->py; t->ox = q->ox; t->oy = q->oy;
                }
                break;
            case 0x6f: case 0x70: break;
            case 0x28: t->pc++; break;
            case 0x1a:
                if (t->target & 0x80) btl_mon_vis((t->target & 0x0f) - 4, S(t->pc) != 0);
                t->pc++;
                break;
            case 0x7f: for (u16 m = 0; m < 6; m++) btl_mon_vis(m, FALSE); break;
            case 0x82:
                btl_mon_shift((s8)S(t->pc++));
                if (btl_boss_step && t->rate == 2 && ++btl_boss_step > 3) { btl_boss_step = 1; t->counter = 1; }
                break;
            case 0x80: {
                u8 b = S(t->pc);
                u8 *rgb = ST->pal_rgb[1];
                for (u16 k = 0; k < 3; k++) if (b & (0x80 >> k)) rgb[k] = min(rgb[k] + (b & 0x0f), 31);
                pal_offset(16, 16, rgb[0], rgb[1], rgb[2], TRUE, SKIP_EFF);
                btl_boss_fade(rgb[0], rgb[1]);
                t->pc += 3;
                break;
            }
            case 0x60:
                if (c && (S(t->pc + 3) & 8)) btl_morph_gfx ^= 1 << (t->attacker & 3);
                t->pc += 4;
                break;
            case 0x61: case 0x62: {
                s8 v = sine8(t->wave | S(t->pc + 2), S(t->pc));
                if (sub == 0x61) t->oy = v; else t->ox = v;
                t->wave += S(t->pc + 1);
                t->pc += 3;
                break;
            }
            case 0x16: t->wave = 0; break;
            case 0x52: case 0x1d: {
                u8 r = sub == 0x52 ? 0x10 : 0x20, a = (u8)(t->wave++ << (sub == 0x52 ? 5 : 3));
                t->ox += sine8(a, r);
                t->oy += sine8(a + 0x40, r);
                break;
            }
            case 0x4c: triangle_state[0] = t->px + t->ox; triangle_state[1] = t->py + t->oy; break;
            case 0x4d: t->apx = triangle_state[0]; t->apy = triangle_state[1]; vec_calc(t); break;
            case 0x49: break;
            case 0x7e:
                if (!(t->target & 0x80)) ST->chars[t->target & 3].vflip ^= 1;
                break;
            case 0x21:
                t->back = ((u8)(t->vang + 0x40) & 0x80) ? t->back | 1 : t->back & ~1;
                t->deep = (t->back & 1) && t->prio == 2;
                if (t->deep) deep_any = TRUE;
                break;
            case 0x33: rainbow(t, S(t->pc++)); break;
            case 0x3a: blue_sub = (s8)S(t->pc++); break;
            case 0x39: blue_sub += (s8)S(t->pc++); blue_tint(FALSE); break;
            case 0x5f: blue_sub += (s8)S(t->pc++); blue_tint(TRUE); break;
            case 0x40: {
                bool m7 = S(t->pc++) == 7;
                if (m7 != ST->m7) { ST->m7 = m7; pal_pick(); }
                break;
            }
            case 0x42: t->pc++; break;
            case 0x41: t->pc += 4; break;
            case 0x5e: case 0x6c: break;
            case 0x57: case 0x58: t->pc++; break;
            case 0x37: hud_bands_off(); if (ST->blue) { blue_sub = 15; blue_tint(FALSE); } rainbow(t, 0xff); break;
            case 0x34: break;
            case 0x35: grad_mon_off = FALSE; break;
            case 0x36:
                grad_mon_off = TRUE;
                pal_offset(16, 16, 0, 0, 0, FALSE, SKIP_EFF);
                break;
            case 0x04:
                t->vang = gfx_rand();
                t->vtotal = gfx_rand();
                break;
            case 0x05: {
                u8 tw = 2;
                if (t->target & 0x80) { s16 cx, cy, top, bot; btl_mon_box((t->target & 0x0f) - 4, &cx, &cy, &top, &bot, &tw); }
                if (c) { t->ox = c->off_x; t->oy = c->off_y; }
                t->px = 0x0400 | (c && c->facing ? 0 : 0x80);
                t->py = tw * 4 + 8;
                break;
            }
            case 0x06:
                (void)gfx_rand();
                tn_xa = 0x10; tn_ya = 0; tn_r = 0; tn_n = 0; tn_cx = tn_cy = 0;
                break;
            case 0x07: tn_cx = t->ox; tn_cy = t->oy; break;
            case 0x08: vec_place(t); break;
            case 0x09: {
                s16 lim = t->py + t->oy + 0x46;
                u8 behind = 0;
                for (u16 k = 0; k < 4; k++) {
                    const BtlChar *k_ = &ST->chars[k];
                    s16 sx, sy;
                    btl_char_step(k, &sx, &sy);
                    if (lim >= k_->pos_y + k_->off_y + sy + 16) behind |= 1 << k;
                }
                btl_behind_bg = behind;
                for (u16 m = 0; m < 6; m++) {
                    s16 cx, cy, top, bot; u8 w;
                    btl_mon_box(m, &cx, &cy, &top, &bot, &w);
                    btl_mon_priority(m, lim < bot);
                }
                break;
            }
            case 0x73: {
                static const u8 face[8] = { 2, 3, 4, 5, 6, 7, 0x1f, 0x1f };
                t->frame_off = face[btl_wpn.dice[S(t->pc++) & 3] & 7];
                break;
            }
            case 0x71: obj_pal_gen++; break;
            default: thread_stop(t, at); return;
            }
            break;
        }
        case 0x81: case 0x82: {
            u8 l = S(t->pc), r = S(t->pc + 1);
            t->pc += 2;
            BtlChar *k = op == 0x81 ? c : (t->target & 0x80) ? NULL : &ST->chars[t->target & 3];
            if (k) k->frame = (k->facing & 1) ? r : l;
            break;
        }
        case 0x8d: case 0x8f:
            if ((t->attacker & 0x80) || ((ST->chars[t->attacker & 3].facing ^ t->flip) & 1)) { t->pc++; break; }
            goto move;
        case 0x9c:
            if ((t->target & 0x80) || (ST->chars[t->target & 3].facing & 1)) { t->pc++; break; }
            goto move;
        case 0x9e: {
            u8 b = S(t->pc + ((t->target & 0x80) ? 0 : (ST->chars[t->target & 3].facing & 1)));
            if (!(t->target & 0x80) && (b & 0x40)) t->flip = !t->flip;
            t->pc += 2;
            break;
        }
        move:
        case 0x83: {
            u8 b = S(t->pc++);
            static const s8 mx[8] = { -1, 0, 1, -1, 1, -1, 0, 1 }, my[8] = { 1, 1, 1, 0, 0, -1, -1, -1 };
            u8 d = b >> 5, n = (b & 0x1f) + 1;
            t->px += mx[d] * (t->flip ? -1 : 1) * n;
            t->py += my[d] * n;
            break;
        }
        case 0x85: t->px = t->apx; t->py = t->apy; break;
        case 0x8b: t->loop_n = S(t->pc); t->loop_pc = t->pc++; t->frame_off = 0; break;
        case 0x9f: {
            u8 n = 1;
            for (u16 k = 0; k < NUM_THREADS; k++) if (ST->th[k].active && !ST->th[k].idx) n += 8;
            t->loop_n = n; t->loop_pc = t->pc++; t->frame_off = 0;
            break;
        }
        case 0x8c:
            if (t->loop_n) { t->loop_n--; t->pc = t->loop_pc + 1; t->frame_off++; }
            else t->frame_off = 0;
            break;
        case 0x88: {
            static const u8 dist[8] = { 3, 3, 2, 1, 0, 2, 3, 4 };
            u8 fi = S(t->pc++) & 7;
            if ((t->attacker & 0x80) || ST->step_fwd[t->attacker & 3] != 1) break;
            bool own = (thread_no(t) & 7) == 0;
            s8 fx = t->flip ? 3 : -3;
            s8 vy = fi < 5 ? -dist[fi] : dist[fi];
            if (magitek_mode()) { vy = 0; fx = t->flip ? 1 : -1; }
            if (own && c) { c->anim_off_x += fx; c->off_y += vy; t->apx += fx; t->apy += vy; }
            t->px += fx;
            t->py += vy;
            break;
        }
        case 0x8e: case 0x9b: {
            u8 b = S(t->pc++), who = op == 0x8e ? t->attacker : t->target;
            if (who & 0x80) break;
            t->back = (b & 0x80) ? b : (b & 0x40) ? 0 : ((ST->chars[who & 3].facing ^ b) & 1);
            break;
        }
        case 0x90:
            t->prio = (S(t->pc++) >> 4) & 3;
            break;
        case 0x99: t->pc++; break;
        case 0xdb: {
            u8 d = S(t->pc++);
            if ((t->attacker & 0x80) || ST->step_fwd[t->attacker & 3]) t->pc += d;
            break;
        }
        case 0x9a:
            t->flip = (t->target & 0x80) ? btl_mon_facing((t->target & 0x0f) - 4) : ST->chars[t->target & 3].facing;
            break;
        case 0x92: {
            u8 speed = S(t->pc), back = S(t->pc + 1);
            vec_place(t);
            t->vpos += speed;
            if (t->vpos >= t->vmag || !back) t->pc += 2;
            else t->pc = t->pc + 1 - back;
            break;
        }
        case 0x93: t->vpos = S(t->pc++); vec_place(t); break;
        case 0xc1: {
            u8 speed = S(t->pc), back = S(t->pc + 1);
            vec_place(t);
            t->vpos += speed;
            if (t->vpos >= 0xf0) t->pc += 2;
            else if (t->vpos >= t->vmag) {
                t->vmag = 0xf0; t->vpos = 0;
                t->px += t->ox; t->ox = 0;
                t->py += t->oy; t->oy = 0;
                t->vang += 0x18;
                t->pc += 2;
            } else t->pc = t->pc + 1 - back;
            break;
        }
        case 0x91: {
            const Thread *q = &ST->th[(t->attacker & 0x0f) * 8];
            t->apx = t->px = q->apx;
            t->apy = t->py = q->apy;
            break;
        }
        case 0x97: {
            u8 tw = 2;
            if (t->target & 0x80) { s16 cx, cy, top, bot; btl_mon_box((t->target & 0x0f) - 4, &cx, &cy, &top, &bot, &tw); }
            s16 w = tw * 4, tx = t->tpx;
            if (t->tpx >= t->apx) tx = min(tx + w, 0xf8); else tx -= w;
            s16 sx = t->tpx;
            t->tpx = tx;
            vec_calc(t);
            t->tpx = sx;
            t->vdx = min(abs(min(tx, 255) - min(t->apx, 255)), 255);
            t->wave = S(t->pc++);
            boomerang_pos(t);
            break;
        }
        case 0x96: {
            u8 back = S(t->pc + 1);
            boomerang_pos(t);
            t->wave += 3 - (t->vdx >> 7);
            if (t->wave >= 0x80) t->pc += 2;
            else {
                if (t->wave >= 0x40) t->back = 1;
                t->pc = t->pc + 1 - back;
            }
            break;
        }
        case 0xa0: case 0xa1: {
            u8 speed = S(t->pc), back = S(t->pc + 1);
            BtlChar *a = attacker_char(t);
            s16 j = vec_thread_pos(t, a);
            bool done;
            if (op == 0xa0) { done = t->vpos >= t->vmag; if (!done) t->vpos += speed; }
            else { done = (s16)(t->vpos - speed) < 0; t->vpos -= speed; }
            if (done) {
                if (a) { a->jump = 0; if (op == 0xa1) a->off_x = a->off_y = 0; }
                t->pc += 2;
            } else {
                t->oy += j;
                t->pc = t->pc + 1 - back;
            }
            break;
        }
        case 0x95:
            vec_calc(t);
            break;
        case 0xf2: {
            s16 tx = t->tpx, ty = t->tpy, ax = t->apx, ay = t->apy;
            t->tpx = ax; t->tpy = ay; t->apx = tx; t->apy = ty;
            vec_calc(t);
            t->tpx = tx; t->tpy = ty; t->apx = ax; t->apy = ay;
            break;
        }
        case 0xa2: if (S(t->pc++) & 0x40) t->flip = !t->flip; break;
        case 0x94: {
            u8 w = 2, h = 3;
            if (t->target & 0x80) {
                s16 cx, cy, top, bot;
                btl_mon_box((t->target & 0x0f) - 4, &cx, &cy, &top, &bot, &w);
                h = (bot - top) >> 3;
            }
            s16 tx = t->tpx, ty = t->tpy;
            u8 hw = (w >> 1) * 4, hh = (h >> 1) * 4;
            s16 rx = tx + (s16)((mulu_hw(gfx_rand(), hw) * 2) >> 8) - hw;
            t->tpx = min(rx, 0xf8);
            s16 ry = ty + (s16)((mulu_hw(gfx_rand(), hh) * 2) >> 8) - hh;
            t->tpy = min(ry, 0xf8);
            vec_calc(t);
            t->tpx = tx; t->tpy = ty;
            break;
        }
        case 0xe9: {
            u8 mx = S(t->pc), my = S(t->pc + 1);
            t->pc += 2;
            s16 x = gfx_rand() & mx;
            t->ox = t->flip ? -x : x;
            t->oy = gfx_rand() & my;
            break;
        }
        case 0xeb: {
            t->pc = S16(t->pc + (t->idx & 7) * 2);
            break;
        }
        case 0xec: {
            t->layer = S(t->pc++) & 3;
            t->frame_off = 0;
            if (t->layer && !spr_idle && !reflect_mask && wpn_script == 0xffff && !blk_type) {
                bool left = FALSE;
                for (u16 k = 0; k < BG1_THREAD; k++) if (ST->th[k].active && !ST->th[k].layer) left = TRUE;
                if (!left) { spr_idle = TRUE; pal_pick(); }
            }
            break;
        }
        case 0x84: t->rate = S(t->pc++); break;
        case 0x86: case 0x87: {
            u8 b = S(t->pc++);
            BtlChar *k = op == 0x86 ? c : (t->target & 0x80) ? NULL : &ST->chars[t->target & 3];
            if (k) move_char(t, k, b);
            else if (op == 0x86) {
                static const s8 ax[8] = { -1, 0, 1, -1, 1, -1, 0, 1 }, ay[8] = { 1, 1, 1, 0, 0, -1, -1, -1 };
                s16 n = (b & 0x1f) + 1;
                btl_mon_jump((t->attacker & 0x0f) - 4, ax[b >> 5] < 0 ? (t->flip ? n : -n) : ax[b >> 5] ? (t->flip ? -n : n) : 0,
                             ay[b >> 5] < 0 ? -n : ay[b >> 5] ? n : 0, TRUE);
            }
            else if (op == 0x87) {
                static const s8 mx[8] = { -1, 0, 1, -1, 1, -1, 0, 1 }, my[8] = { 1, 1, 1, 0, 0, -1, -1, -1 };
                u8 mi = (t->target & 0x0f) - 4;
                if (mx[b >> 5]) btl_mon_move(mi, mx[b >> 5] * (t->flip ? -1 : 1) * ((b & 0x1f) + 1));
                if (my[b >> 5]) btl_mon_sink(mi, my[b >> 5] * ((b & 0x1f) + 1));
            }
            break;
        }
        case 0x98: {
            u8 sp = S(t->pc), r = S(t->pc + 1);
            t->pc += 2;
            if (--t->loop_fc) break;
            t->loop_fc = sp;
            if (++t->frame_off == (r & 0x0f)) t->frame_off = r >> 4;
            break;
        }
        case 0x89:
            t->loop_n = S(t->pc);
            if (esper_cut && t->loop_n == 4 && S(t->pc + 1) == 0xc9 && S(t->pc + 2) == 0x15) t->loop_n = 2;
            t->loop_pc = t->pc++;
            break;
        case 0x8a:
            if (fade_cut && t->loop_n) {
                u8 s = btl_wipe_state(t->py + t->oy);
                if (s == 2) t->loop_n = 0;
                else if (!s && t->loop_n > 3) { t->loop_n -= 3; t->oy += btl_wipe_dir() * 3; }
            }
            if (t->loop_n) { t->loop_n--; t->pc = t->loop_pc + 1; }
            break;
        case 0xbf: t->ret_pc = t->pc + 2; t->pc = S16(t->pc); break;
        case 0xc0: t->pc = t->ret_pc; break;
        case 0xc7: {
            u8 sub = S(t->pc++);
            switch (sub) {
            case 0x00: {
                u8 d = S(t->pc++);
                if (c) { c->facing = d ? 1 : 0; t->flip = c->facing; }
                break;
            }
            case 0x01:
                if (c) {
                    c->pos_x += c->off_x + c->anim_off_x; c->off_x = c->anim_off_x = 0;
                    c->pos_y += c->off_y + c->jump; c->off_y = c->jump = 0;
                    t->apx = c->pos_x; t->apy = c->pos_y;
                }
                break;
            case 0x02: if (c) { c->save_x = c->pos_x; c->save_y = c->pos_y; } break;
            case 0x03:
                if (c) { c->pos_x = c->save_x; c->pos_y = c->save_y; c->off_x = c->anim_off_x = c->off_y = c->jump = 0; }
                break;
            case 0x04: if (c) { t->tpx = c->save_x; t->tpy = c->save_y - 8; } break;
            case 0x06:
                if (c) { c->pos_x = S(t->pc); c->pos_y = S(t->pc + 1) + 8; c->off_x = c->anim_off_x = c->off_y = c->jump = 0; }
                t->pc += 2;
                break;
            case 0x07: case 0x09: {
                static const u8 walk[16] = { 3, 2, 2, 4, 4, 5, 5, 3, 4, 2, 2, 3, 3, 5, 5, 4 };
                static const u8 jump[16] = { 25, 24, 24, 26, 26, 27, 27, 25, 26, 24, 24, 25, 25, 27, 27, 26 };
                u8 k = (vec_angle(t) >> 5) + (t->flip ? 8 : 0);
                if (c) c->action = sub == 0x07 ? walk[k] : jump[k];
                break;
            }
            case 0x08: {
                s8 dx = S(t->pc), dy = S(t->pc + 1);
                t->pc += 2;
                t->tpx += t->flip ? -dx : dx;
                if (!(t->target & 0x80) && t->target == t->attacker) t->tpy = t->apy - 8;
                t->tpy += dy;
                break;
            }
            case 0x0b: {
                u8 cmd = S(t->pc), a = S(t->pc + 1);
                t->pc += 3;
                if (cmd == 0x10) sound_play_song(a, 0);
                else if (cmd == 0x18) sound_sfx(a);
                break;
            }
            case 0x0d: {
                u8 n = S(t->pc++);
                extern void btl_sparkle(u8 n);
                if (n < 5) btl_sparkle(n);
                break;
            }
            case 0x0c: {
                extern void btl_ev_gfx(u8 slot, u8 gfx);
                u8 id = S(t->pc), g = S(t->pc + 1);
                t->pc += 2;
                for (u16 i = 0; i < 4; i++)
                    if (ST->chars[i].used && ST->chars[i].actor == id) { ST->chars[i].gfx = g; btl_ev_gfx(i, g); break; }
                break;
            }
            case 0x0e:
                bg_shake = S(t->pc++);
                if (!bg_shake) btl_bg_scroll(0, 0);
                break;
            case 0x0f: break;
            case 0x11: btl_no_run = TRUE; break;
            case 0x10: {
                u8 id = S(t->pc++);
                for (u16 i = 0; i < 4; i++) if (ST->chars[i].used && ST->chars[i].actor == id) ST->chars[i].out_party = FALSE;
                break;
            }
            default: thread_stop(t, at); return;
            }
            break;
        }
        case 0xc8: { u8 a = S(t->pc++); if (c) c->action = a; break; }
        case 0xc9: { u8 id = S(t->pc++); anim_sfx = id ? id : ST->sfx; break; }
        case 0xca: { u8 v = S(t->pc++); if (c) c->double_speed = v != 0; break; }
        case 0xd0:
            btl_behind_bg = ((S(t->pc) >> 4) & 3) < 3 ? 0x0f : 0;
            t->pc++;
            break;
        case 0xee:
            if (ST->tpri_on) {
                bool hi = ((S(t->pc) >> 4) & 3) >= 3;
                if (t->target & 0x80) btl_mon_priority((t->target & 0x0f) - 4, hi);
                else if (hi) btl_behind_bg &= ~(1 << (t->target & 3));
                else btl_behind_bg |= 1 << (t->target & 3);
            } else if (t->target & 0x80) {
                for (u16 m = 0; m < 6; m++)
                    if (ST->ground || m == (t->target & 0x0f) - 4)
                        btl_mon_priority(m, (S(t->pc) >> 4) >= 2 || ST->cshape == 2);
            }
            t->pc++;
            break;
        case 0xf4: t->back = S(t->pc++) & 1; break;
        case 0xd1:
            btl_draw_static(S(t->pc++) != 0);
            break;
        case 0xd7:
            t->ox = sine8(t->vang, S(t->pc));
            t->oy = sine8(t->vtotal, S(t->pc));
            t->vang += 4;
            t->vtotal += 6;
            t->pc++;
            break;
        case 0xd8: {
            u8 ang = t->px & 0xff, rad = t->px >> 8, x1 = S(t->pc), x2 = S(t->pc + 1), off = S(t->pc + 2);
            if (c) {
                c->off_x = t->ox + sine_mul(ang + 0x40, rad);
                c->off_y = t->oy + sine_mul(ang, rad >> 1);
            }
            u16 jp = t->pc + 2, nx = jp + 1;
            u8 r = rad + x1;
            if (r & 0x80) r = 0;
            if (r >= (u8)t->py) { r = t->py; nx = jp + off + 1; }
            t->pc = nx;
            ang += (c && c->facing) ? x2 : -x2;
            t->px = r << 8 | ang;
            break;
        }
        case 0xda: {
            t->ox = tn_cx + sine_mul(tn_xa, tn_r);
            t->oy = tn_cy + sine_mul(tn_ya, tn_r >> 1);
            tn_xa += S(t->pc);
            tn_ya += S(t->pc + 1);
            t->pc += 2;
            if (tn_r < 0x40) tn_r++;
            tn_n += 2;
            break;
        }
        case 0xd9: {
            u8 pr = (S(t->pc++) >> 4) & 3, a = t->attacker;
            if (a & 0x80) btl_mon_priority((a & 0x0f) - 4, pr >= 2);
            else if (pr < 3) btl_behind_bg |= 1 << (a & 3);
            else btl_behind_bg &= ~(1 << (a & 3));
            break;
        }
        case 0xcb: {
            u8 b = S(t->pc++);
            if (!(t->attacker & 0x80)) { btl_echo_slot = (b & 0x80) ? (t->attacker & 3) : 0xff; btl_echo_mask = b & 0x7f; btl_echo_n = 0; }
            break;
        }
        case 0xe8: case 0xef: {
            s16 x = sine8(t->vang, t->vtotal);
            t->ox = t->flip ? ~x : x;
            t->oy = sine8(t->vang + 0x40, op == 0xef ? t->vtotal >> 1 : t->vtotal);
            t->vtotal += S(t->pc);
            t->vang += S(t->pc + 1);
            t->pc += 2;
            break;
        }
        case 0xd2: {
            u8 x = S(t->pc), y = S(t->pc + 1);
            t->pc += 2;
            t->tpx = t->flip ? (x ^ 0xff) : x;
            t->tpy = y;
            break;
        }
        case 0xe1: case 0xf1: {
            u8 b = S(t->pc++);
            u8 who = op == 0xe1 ? t->attacker : t->target;
            if (!(b & 0x80) && c) c->hidden = !(b & 1);
            else if ((b & 0x80) && (who & 0x80)) btl_mon_vis((who & 0x0f) - 4, b & 1);
            break;
        }
        case 0xbe: t->pc++; break;
        case 0xc5: t->pc = S16(t->pc + (btl_swd_pass & 3) * 2); break;
        case 0xc6: {
            u8 speed = S(t->pc), back = S(t->pc + 1);
            s16 x0 = 0, y0 = 0, x, y;
            if (c) { x0 = c->pos_x + c->off_x + c->anim_off_x; y0 = c->pos_y + c->off_y; }
            x = x0; y = y0;
            if (!c || !steer(t, &x, &y, speed, 3)) { t->pc += 2; break; }
            c->off_x += x - x0; c->off_y += y - y0;
            if (x < 0x10 || x >= 0xf0 || y < 0x10 || y >= 0xf0) steer_max = 0xff;
            t->pc = t->pc + 1 - back;
            break;
        }
        case 0xed: {
            u8 speed = S(t->pc), back = S(t->pc + 1);
            if (steer(t, &t->px, &t->py, speed, 7)) t->pc = t->pc + 1 - back; else t->pc += 2;
            break;
        }
        case 0xe2: case 0xe3: {
            u8 speed = S(t->pc), back = S(t->pc + 1), mi = (t->attacker & 0x0f) - 4;
            vec_step(t, &mvec_x, &mvec_y, speed, op == 0xe3);
            t->vleft -= speed;
            if (t->vleft < 0) {
                t->vleft = t->vtotal;
                if (op == 0xe3) mvec_x = mvec_y = 0;
                btl_mon_jump(mi, mvec_x, mvec_y, FALSE);
                t->pc += 2;
            } else {
                btl_mon_jump(mi, mvec_x, mvec_y + vec_jump(t, 0x20), FALSE);
                t->pc = t->pc + 1 - back;
            }
            break;
        }
        case 0xe5: case 0xe6: {
            u8 speed = S(t->pc), back = S(t->pc + 1), height = S(t->pc + 2);
            if (c) {
                vec_step(t, &c->off_x, &c->off_y, speed, op == 0xe6);
                c->jump = vec_jump(t, height);
                if (!vec_own) { t->ox = c->off_x; t->oy = c->off_y + c->jump; }
            }
            t->vleft -= speed;
            if (t->vleft < 0) {
                t->vleft = t->vtotal;
                if (c) { c->jump = 0; if (op == 0xe6) c->off_x = c->off_y = 0; if (!vec_own) t->oy = c->off_y; }
                t->pc += 3;
            } else t->pc = t->pc + 1 - back;
            break;
        }
        case 0xe7: {
            u8 al = t->align & 0xe0;
            bool front = !(t->attacker & 0x80) && (al == 0x80 || al == 0xc0) && !ST->chars[t->attacker & 3].magitek;
            s16 x0 = t->apx & 0xff, y0 = (t->apy + (front ? 8 : 0)) & 0xff, x1 = t->tpx & 0xff;
            s16 y1 = ((magitek_mode() ? t->tpy - 0x18 : t->tpy) + ((t->target & 0x80) ? 0 : 8)) & 0xff;
            vec_set(t, x0, y0, x1, y1);
            break;
        }
        case 0xe4: {
            s16 x0, y0, x1, y1;
            vec_bottom(t->attacker, &x0, &y0);
            vec_bottom(t->target, &x1, &y1);
            vec_set(t, x0 & 0xff, y0 & 0xff, x1 & 0xff, (y1 + 4) & 0xff);
            break;
        }
        case 0xf9: {
            u8 a = S(t->pc), who = S(t->pc + 1), ch = S(t->pc + 2);
            t->pc += 3;
            u8 k = (ch & 0x80) ? ch : (who ? t->target : t->attacker);
            if (!(k & 0x80) || (ch & 0x80)) ST->chars[k & 3].mt_anim = a;
            break;
        }
        case 0xfa: t->pc = S16(t->pc); break;
        case 0xf8: t->pc = S16(t->pc + (magitek_mode() ? 2 : 0)); break;
        case 0xf0: t->pc = S16(t->pc + 2 * ((t->target & 0x80) ? 4 : (t->target & 3))); break;
        case 0xf3: t->pc = S16(t->pc + 2 * ((t->attacker & 0x80) ? 4 : (t->attacker & 3))); break;
        case 0xc2: {
            u8 b = S(t->pc++);
            if (b & 0x80) ST->pause[1] = FALSE;
            if (b & 0x40) ST->pause[2] = FALSE;
            if (b & 0x20) ST->pause[0] = FALSE;
            break;
        }
        case 0xbd: {
            u8 b = S(t->pc++);
            for (u16 k = 1; k <= 2; k++) {
                bool hide = (b & (0x80 >> (k - 1))) && (b & (0x20 >> (k - 1)));
                const AnimLayer *L = &ST->lay[k];
                if (!sketch_on && hide && !L->hidden && t->layer == k && L->on && t->frame < L->nframes)
                    grid_build(k, L->frame_first + t->frame);
            }
            if (b & 0x80) ST->lay[1].hidden = (b & 0x20) != 0;
            if (b & 0x40) ST->lay[2].hidden = (b & 0x10) != 0;
            break;
        }
        case 0xd4: {
            u8 m = S(t->pc + 1);
            bool solid = m == 1 && S(t->pc + 2) == 0x10 && ST->esp && !ST->esp_li;
            t->pc += 3;
            if (solid) { ST->ground = 0x1000; ST->ground_lay = 2; }
            else if (FIG_GLOW) ST->ground_lay = 0;
            if (m != ST->math || solid) { ST->math = m; pal_pick(); }
            break;
        }
        case 0xa3: case 0xa4: cycle_pal(op == 0xa3, S(t->pc), S(t->pc + 1)); t->pc += 2; break;
        case 0xad: {
            u8 b = S(t->pc++);
            if (!(b & 0xc0)) ST->lw_type[0] = b & 0x3f;
            else if ((b & 0xc0) != 0x40) ST->lw_type[1] = b & 0x3f;
            break;
        }
        case 0xf7:
            f7_fence = TRUE;
            t->pc++;
            break;
        case 0xea:
            if (sketch_on && (S(t->pc) & 0x80)) sketch_quad = (S(t->pc) & 15) == 4;
            {
                u8 b = S(t->pc++), q = b & 15;
                if (q < 4) for (u16 k = 0; k < 2; k++) if (b & (k ? 0x40 : 0x80)) ST->bgw[k] |= lut_bit[q];
            }
            break;
        case 0xd5:
            if (t->target & 0x80) {
                if (S(t->pc) & 1) btl_mon_flip((t->target & 0x0f) - 4);
                if (S(t->pc) & 2) btl_mon_vflip((t->target & 0x0f) - 4);
            }
            t->pc++;
            break;
        case 0xd6: {
            s8 x = S(t->pc), y = S(t->pc + 1);
            btl_bg_scroll(t->flip ? -x : x, y);
            t->pc += 2;
            break;
        }
        case 0xac: scroll_wave(S(t->pc), S(t->pc + 1)); t->pc += 2; break;
        case 0xae: scroll_wave(S(t->pc), 0xff); t->pc++; break;
        case 0xa5:
            ST->cx = S(t->pc); ST->cy = S(t->pc + 1); ST->csize = S(t->pc + 2);
            ST->cfx = S(t->pc + 3); ST->cfy = S(t->pc + 4); ST->cfsize = S(t->pc + 5); ST->cspeed = S(t->pc + 6);
            ST->cang = circle_mirror(t) ? 0xc0 : 0x40;
            ST->vsize = ST->csize; ST->vfsize = ST->cfsize;
            if (ST->win_blk == 6 && !ST->ov_res) oval_begin();
            if (WIN_CAPS && ST->cshape == 1 && ST->cfsize > BIO_MAX_R) ST->cfsize = BIO_MAX_R;
            if (WIN_CAPS && ST->cshape == 3) {
                if ((ST->csize & 0x7f) > XFER_MAX_R) ST->csize = (ST->csize & 0x80) | XFER_MAX_R;
                if (ST->cfsize > XFER_MAX_R) ST->cfsize = XFER_MAX_R;
            }
            t->pc += 7;
            break;
        case 0xa6: circle_move(S(t->pc), S(t->pc + 1), S(t->pc + 2), TRUE); t->pc += 3; break;
        case 0xa9: {
            s8 dx = S(t->pc);
            if (circle_mirror(t)) dx = -dx;
            if (WIN_CAPS && ST->cshape == 1) {
                s16 to = ST->bio_tx - ST->cx;
                if ((dx < 0 && to > dx) || (dx > 0 && to < dx)) dx = (dx < 0) == (to < 0) ? to : 0;
            }
            circle_move(dx, S(t->pc + 1), 0, FALSE);
            t->pc += 2;
            break;
        }
        case 0xdc: triangle_update(0); break;
        case 0xf6: triangle_update(1); break;
        case 0xdd:
            triangle_state[0] = S(t->pc++); triangle_state[1] = S(t->pc++);
            triangle_state[2] = S(t->pc++); triangle_state[3] = S(t->pc++); break;
        case 0xde: triangle_state[0] = t->apx; triangle_state[1] = t->apy; break;
        case 0xdf: triangle_state[0] = t->tpx; triangle_state[1] = t->tpy; break;
        case 0xe0:
            triangle_state[0] += t->flip ? -S(t->pc) : S(t->pc);
            triangle_state[1] += S(t->pc + 1); triangle_state[2] += S(t->pc + 2);
            triangle_state[3] += S(t->pc + 3); t->pc += 4; break;
        case 0xa7: circle_update(); if (disc_tint) attacker_tint(t); break;
        case 0xa8: ST->cx = t->apx; ST->cy = t->apy; break;
        case 0xc3: ST->cx = t->tpx; ST->cy = t->tpy; break;
        case 0xd3:
            if (c) { ST->cx = c->pos_x + c->off_x + c->anim_off_x + 8; ST->cy = c->pos_y - 8 + c->off_y; }
            break;
        case 0xcc: case 0xcd: case 0xce: case 0xcf: bg1_mod(op, S(t->pc++)); break;
        case 0xaa: case 0xab: case 0xb3: case 0xb4: bg3_mod(op, S(t->pc++)); break;
        case 0xb1: case 0xb2: case 0xb7: case 0xb8: spr_mod(op, S(t->pc++)); break;
        case 0xc4: {
            u8 b = S(t->pc++);
            for (u16 li = 1; li <= 2; li++)
                if (b & (li == 1 ? 0x80 : 0x40)) {
                    AnimLayer *A = &ST->lay[li];
                    A->anc = TRUE; A->ax = t->px + t->ox; A->ay = t->py + t->oy;
                }
            break;
        }
        case 0xaf: case 0xb0: case 0xb5: case 0xb6: pal_mod(0, op, S(t->pc++)); break;
        case 0xb9: case 0xba: case 0xbb: case 0xbc: pal_mod(1, op, S(t->pc++)); break;
        case 0xfb: case 0xfc: case 0xfd: case 0xfe: pal_mod(2, op, S(t->pc++)); break;
        default: thread_stop(t, at); return;
        }
    }
    t->active = FALSE;
}
static Thread *thread_create2(u8 k, u8 a, u8 tg, u16 script, const AnimLayer *L)
{
    Thread *t = &ST->th[k];
    memset(t, 0, sizeof(Thread));
    if (L) { t->fw = L->fw; t->fh = L->fh; } else t->fw = t->fh = 1;
    t->rate = (S(script) >> 4) + 1;
    t->align = S(script + 1);
    t->counter = 1;
    t->pc = script + 2;
    t->attacker = a;
    t->target = tg;
    t->flip = (a & 0x80) ? btl_mon_facing((a & 0x0f) - 4) : ST->chars[a & 3].facing;
    char_pos(t, tg, TRUE, &t->tpx, &t->tpy);
    char_pos(t, a, FALSE, &t->apx, &t->apy);
    t->px = t->tpx; t->py = t->tpy;
    t->frame = 0xff;
    t->loop_fc = 1;
    t->prio = 3;
    t->active = TRUE;
    ST->act[k >> 5] |= lut_bit[k & 31];
    return t;
}
static void thread_create(u8 k, u8 a, u16 script) { thread_create2(k, a, a, script, NULL); }
static u8 bg_own[2] = { 0xff, 0xff };
static bool band_only;
#define SKIP_MAX 2
#define SKIP_CAP (SKIP_MAX + pace_on * 3)
static __attribute__((noinline, optimize("Os"))) void shake_step(void);
static void exec_threads(void)
{
    u32 vt = vtimer;
    u16 owe = 0;
    u8 stuck = 0, need = 2; bool once = FALSE;
    bg_own[0] = bg_own[1] = 0xff;
    for (u16 guard = 0; guard < 3600; guard++) {
        u16 n = 0;
        if (pace_wait) {
            pace_wait--;
            n = 1;
            goto paced;
        }
        pace_d = 1;
        u16 run = 0;
        for (u16 k = 0; k < NUM_THREADS; k++) {
            if (!(k & 7)) {
                while (k < NUM_THREADS && !((const u8 *)ST->act)[(k >> 3) ^ 3]) k += 8;
                if (k >= NUM_THREADS) break;
            }
            Thread *t = &ST->th[k];
            if (!t->active || (k < BG1_THREAD && ST->pause[0])) continue;
            n++;
            if (!t->layer || !ST->pause[t->layer]) run++;
            if (--t->counter) continue;
            t->counter = t->rate;
            if (t->layer && ST->pause[t->layer]) continue;
            const AnimLayer *L = &ST->lay[t->layer];
            bool blank0 = L->blank, hid0 = L->hidden, flip0 = t->flip;
            u8 frame0 = t->frame, lay0 = t->layer;
            u16 own0 = bg_own[0] | bg_own[1] << 8;
            s16 pos0 = t->px + t->ox, pos1 = t->py + t->oy;
            thread_run(t);
            if (t->layer) bg_own[t->layer - 1] = t->active ? k : 0xff;
            bool bgl = k >= BG1_THREAD || lay0 || t->layer;
            if (bgl && band_only) continue;
            bool kept = lay0 == t->layer && own0 == (bg_own[0] | bg_own[1] << 8);
            if (bgl && t->active && ((blank0 && L->blank && lay0 == t->layer && t->layer != PB_LI) || (kept && hid0 && L->hidden && flip0 == t->flip &&
                pos0 == t->px + t->ox && pos1 == t->py + t->oy && !(ST->udirty && (ST->win >> t->layer & 1)))
                || (kept && (ST->ov_res || FIG_GLOW) && !hid0 && !L->hidden && frame0 == t->frame && flip0 == t->flip && pos0 == t->px + t->ox &&
                    pos1 == t->py + t->oy && !(ST->udirty && (ST->win >> t->layer & 1))))) continue;
            if (bgl && !(t->layer == 1 && ST->bake == 2 && ST->bake_side)) { ST->bg_ran = ST->bg_dirty = TRUE; if (t->layer != 2) ST->bg_d1 = TRUE; }
        }
        if (n && !run && (ST->pause[0] | ST->pause[1] | ST->pause[2])) memset(ST->pause, 0, sizeof(ST->pause));
        pace_wait = pace_d - 1;
paced:
        if (anim_sfx == 0xff) sound_sfx_stop();
        else if (anim_sfx != 0xffff) sound_sfx(anim_sfx);
        anim_sfx = 0xffff;
        if (!n) return;
        bool fence = BTL_F7_FENCE && f7_fence && !f7_prev;
        f7_prev = f7_fence;
        f7_fence = FALSE;
        if (owe && !fence) { owe--; continue; }
        owe = 0;
        if (bg_shake) shake_step();
        btl_scene_frame();
        u32 now = vtimer;
        u32 took = now - vt;
        vt = now;
        owe = took > 1 ? (took - 1 > SKIP_CAP ? SKIP_CAP : took - 1) : 0;
        if (owe != 1) { stuck = 0; once = FALSE; }
        else if (once) { once = FALSE; if (need < 128) need <<= 2; }
        else if (++stuck >= need) { stuck = 0; once = TRUE; owe = 0; }
    }
}
static bool ev_defer, ev_pending;
static void prop_run(void);
bool btl_time_stop;
static __attribute__((noinline, optimize("Os"))) void shake_step(void)
{
    static const s8 tbl[17] = { -1, -3, -2, -3, -4, -2, -1, -3, -4, -2, -3, -1, -3, -2, -1, -2, -1 };
    u16 k = vtimer & 15;
    btl_bg_scroll(tbl[k] + 2, bg_shake == 0x80 ? 0 : tbl[k + 1]);
}
static void btl_event_run(u8 n);
void btl_event(u8 n)
{
    bool was = btl_time_stop;
    btl_time_stop = n != 1;
    btl_event_run(n);
    btl_time_stop = was;
}
COLD_OS static void btl_event_run(u8 n)
{
    u16 pc = S16(0x9800 + n * 2);
    ST->victory = n == 1;
    for (u16 guard = 0; guard < 512; guard++) {
        u8 op = S(pc++);
        switch (op) {
        case 0xff: return;
        case 0x00: case 0x01: btl_scene_dlg(S(pc++), op == 0x00); break;
        case 0x02: break;
        case 0x03: case 0x04: case 0x05: case 0x06: {
            u8 id = S(pc);
            u16 script = S16(pc + 1);
            pc += 3;
            for (u16 i = 0; i < 4; i++)
                if (ST->chars[i].used && ST->chars[i].actor == id) { thread_create((op - 3) * 8, i, script); break; }
            break;
        }
        case 0x07: case 0x08: case 0x09: case 0x0a: case 0x0b: case 0x0c: {
            u8 m = ((S(pc) + 4) & 0x0f) - 4;
            u16 script = S16(pc + 1);
            pc += 3;
            thread_create((op - 3) * 8, 0x84 + (m % 6), script);
            break;
        }
        case 0x0d: {
            u8 n = S(pc), id = S(pc + 1), tg = S(pc + 2);
            pc += 3;
            u8 at = 0;
            for (u16 i = 0; i < 4; i++) if (ST->chars[i].used && ST->chars[i].actor == id) { at = i; break; }
            if (n >= N_EVENT_ANIM) { btl_attack_anim(n); break; }
            ev_defer = TRUE;
            u16 m = tg & 0x80 ? 0 : (u16)ff6_mask(tg & 0x3f) << 4;
            event_anim(n, at, m ? m : 1 << at);
            ev_defer = FALSE;
            break;
        }
        case 0x0e: memset(ST->th, 0, sizeof(ST->th)); memset(ST->act, 0, sizeof(ST->act)); ev_pending = FALSE; break;
        case 0x0f: if (ev_pending) { ev_pending = FALSE; prop_run(); } else exec_threads(); break;
        case 0x10: btl_scene_window(FALSE); break;
        case 0x11: btl_scene_window(TRUE); break;
        case 0x12: {
            for (u16 i = 0; i < 4; i++) {
                BtlChar *c = &ST->chars[i];
                if (!c->used || c->out_party) continue;
                u8 k = (!ST->victory && magitek_mode()) ? 0x16 : c->dead || (btl_char_ai >> i & 1) ? 0x17 : c->gfx & 0x1f;
                thread_create(i * 8, i, S16(pc + k * 2));
            }
            pc += 0x30;
            break;
        }
        case 0x13: { extern void btl_ev_target(u8); btl_ev_target(S(pc++)); break; }
        case 0x14: { extern void btl_ev_menu(u8); btl_ev_menu(S(pc++)); break; }
        default: if (DBG) { debug_log[6] = op; debug_log[7] = pc - 1; } return;
        }
    }
}
void btl_anim_vram(u16 tile, u16 xtile, u16 xn, bool mtek)
{
    ST->tile = tile; ST->xtile = xtile; ST->xn = min(xn, POOL_X_N); ST->mtek = mtek;
}
static u16 pool_tile(u16 k)
{
    if (k < POOL_OBJ_N) return POOL_OBJ + k * 8;
    k -= POOL_OBJ_N;
    if (ST->mtek) { if (k < POOL_M_N) return T_MAGITEK + k * 8; k -= POOL_M_N; }
    if (ST->tile) { if (k < POOL_BBG_N) return ST->tile + k * 8; k -= POOL_BBG_N; }
    if (k < 8) return 0xd800 / 32 + k * 8;
    if (k < 18) return TILE_FONT_INDEX + 1 + (k - 8) * 8;
    if (k < 24) return 0xf680 / 32 + (k - 18) * 8;
    k -= POOL_HI_N;
    return ST->xtile + k * 8;
}
volatile u16 dbg_pool_cap DBG_RAM;
u16 dbg_pool_miss[2] DBG_RAM;

u16 dbg_anim_drop[4] DBG_RAM;
u16 dbg_anim_hold DBG_RAM;
u16 dbg_cell_norec[2] DBG_RAM;
#if BTL_PLANE_FX
static u8 pf_res;
#endif
static u16 pool_size(void)
{
    u16 n = POOL_OBJ_N + (ST->mtek ? POOL_M_N : 0) + (ST->tile ? POOL_BBG_N : 0) + POOL_HI_N + (ST->xn & ~1);
    n -= ST->ov_res;
#if BTL_PLANE_FX
    n -= pf_res;
#endif
    return DBGV(dbg_pool_cap) && DBGV(dbg_pool_cap) < n ? DBGV(dbg_pool_cap) & ~1 : n;
}
extern u16 btl_party_hi;
static void ov_rd(u16 addr, u16 *v, u16 n)
{
    for (u16 i = 0; i < n; i += 8, addr += 16) {
        u16 sr = vdp_lock();
        *(vu32 *)VDP_CTRL_PORT = VDP_READ_VRAM_ADDR(addr);
        for (u16 k = i; k < i + 8 && k < n; k++) v[k] = *(vu16 *)VDP_DATA_PORT;
        vdp_unlock(sr);
    }
}
static void ov_wr(u16 addr, const u16 *v, u16 n)
{
    for (u16 i = 0; i < n; i += 8, addr += 16) {
        u16 sr = vdp_lock();
        *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR(addr);
        for (u16 k = i; k < i + 8 && k < n; k++) *(vu16 *)VDP_DATA_PORT = v[k];
        vdp_unlock(sr);
    }
}
#define OV_B(x, y) (bgb_addr + (((y) << planeWidthSft) + (x)) * 2)
#define OV_A(x, y) (bga_addr + (((y) << planeWidthSft) + (x)) * 2)
static bool ov_line(s16 r, u8 *l, u8 *rr)
{
    s16 row = r + 128 - ST->cmid, j = row >= 128 ? row - 128 : 127 - row;
    if (row < 0 || row > 255 || j >= ST->crows) return FALSE;
    *l = edge_l(ST->cc[j], ST->cw[j]); *rr = edge_r(ST->cc[j], ST->cw[j]);
    return *l <= *rr;
}
static u16 ov_tb[OV_BG1 / 8];
static u16 ov_cell1(u16 x, u16 y, u16 ink)
{
    if (!(ST->ov_bg1 & 1)) return ink;
    s16 px = x * 8 - ST->ov_x, py = y * 8 - ST->ov_y;
    if (px < 0 || px >= 256 || py < 0 || py >= 256) return ink;
    u16 key = ST->grid[0].g[(py >> 4) * 16 + (px >> 4)];
    if (!key) return ink;
    u16 h = key >> 7 & 1, v = key >> 6 & 1, sl = ST->ov_tl[(key & 0x3f) * 4 + ((((px >> 3) & 1) ^ h) << 1) + (((py >> 3) & 1) ^ v)];
    return sl ? TILE_ATTR_FULL(EFF_PAL, 0, v, h, ov_tb[(sl - 1) >> 3] + ((sl - 1) & 7)) : ink;
}
static u8 ov_phase;
static void ov_row_b(u16 y, u32 b)
{
    u32 ch = (b ^ ST->ov_b[y]) | (ST->ov_bg1 == 3 ? b : 0);
    u16 ink = ST->ov_ink == 1 ? TILE_ATTR_FULL(PAL0, 0, 0, 0, 1) : 0;
    while (ch) {
        u16 x0 = __builtin_ctzl(ch), x1 = x0, v[32];
        u32 m0 = 1UL << x0, m = m0, run = 0;
        while (m && (ch & m)) { run |= m; m <<= 1; x1++; }
        if (run & ~b) ov_rd(OV_B(32 + x0, y), v, x1 - x0);
        m = m0;
        for (u16 x = x0; x < x1; x++, m <<= 1) v[x - x0] = b & m ? ov_cell1(x, y, ink) : v[x - x0] | 0x8000;
        ov_wr(OV_B(x0, y), v, x1 - x0);
        ch &= ~run;
    }
    ST->ov_b[y] = b;
}
#if BTL_PLANE_FX
static void pf_forget(void);
static void pf_clear(bool rel);
static void pf_oval_end(void);
#endif
static void oval_begin(void)
{
#if BTL_PLANE_FX
    pf_clear(TRUE);
    pf_forget();
    DMA_flushQueue();
#endif
    ST->ov_res = OV_RES;
    ST->ov_bg1 = 0; ST->ov_fi = 0xffff;
    ov_phase = 0;
    ST->ov_ink = 1;
    if (!(pal_cur[16] & 0xeee))
        for (u16 k = 17; k < 64; k++)
            if ((k & 15) && k >= 16 && k < 32 && !(k >= 16 + 8 && k <= 16 + 10) && !(pal_cur[k] & 0xeee)) { ST->ov_ink = k; break; }
    for (u16 y = 0; y < OV_ROWS; y++) {
        u16 v[28];
        ov_rd(OV_B(2, y), v, 28);
        ov_wr(OV_B(34, y), v, 28);
        ST->ov_b[y] = ~0UL;
        ov_row_b(y, 0);
        ST->ov_a[y] = 0;
    }
    for (u16 m = 0; m < 6; m++) btl_mon_priority(m, TRUE);
    btl_party_hi = TRUE;
    ST->ov_dirty = TRUE;
}
static void oval_end(void)
{
    if (!ST->ov_res) return;
    static const u16 zero = 0;
    for (u16 y = 0; y < OV_ROWS; y++) {
        u16 v[32];
        ov_rd(OV_B(32, y), v, 32);
        ov_wr(OV_B(0, y), v, 32);
        for (u16 x = 0; x < 32; x++) if (ST->ov_a[y] >> x & 1) ov_wr(OV_A(x, y), &zero, 1);
    }
    btl_party_hi = FALSE;
    ST->ov_res = 0;
#if BTL_PLANE_FX
    pf_oval_end();
#endif
    ov_phase = 0;
    memset(ST->cell, 0, sizeof(ST->cell));
    for (u16 i = 0; i < CELLS_MAX; i++) ST->cell[i].id = 0xff;
}
static bool ov_lines(u16 y, u8 *l, u8 *r, u8 *all_l, u8 *all_r, u8 *any_l, u8 *any_r)
{
    bool full = TRUE;
    *all_l = 0; *all_r = 255; *any_l = 255; *any_r = 0;
    for (u16 k = 0; k < 8; k++) {
        if (!ov_line(y * 8 + k, &l[k], &r[k])) { l[k] = 255; r[k] = 0; full = FALSE; continue; }
        if (l[k] > *all_l) *all_l = l[k];
        if (r[k] < *all_r) *all_r = r[k];
        if (l[k] < *any_l) *any_l = l[k];
        if (r[k] > *any_r) *any_r = r[k];
    }
    return full;
}
static u16 ov_mask(u16 *d, const u8 *l, u16 x, const u16 *nk)
{
    u16 n = 0;
    for (u16 k = 0; k < 8; k++) {
        s16 a = l[k] - x * 8;
        u8 m = 0;
        if (a <= 7) {
            if (a < 0) a = 0;
            m = 0xff >> a;
            n += 8 - a;
        }
        d[k * 2] = nk[m >> 4]; d[k * 2 + 1] = nk[m & 15];
    }
    return n;
}
typedef struct {
    u32 t[OV_EDGE / 2 * 8][8];
    u16 eq[OV_ROWS], bq[OV_ROWS];
    u8 first[OV_ROWS];
    u8 cnt[OV_ROWS][16];
    u8 ym, vs;
} OvPend;
_Static_assert(sizeof(OvPend) <= ARENA_SIZE - MON_CACHE, "Meteor's oval in the arena's tail (battle.py ANIM_RESERVE)");
#define OV_PEND ((OvPend *)(arena + MON_CACHE))
#if BTL_PLANE_FX
#define PF_ROWS 20
#define PF_W 33
#define PF_NT 5
#define PF_WT_AT (MON_CACHE + PF_NT * 256)
#define PF_SH_AT (MON_CACHE + ESPER_BUF_TILES * 32)
#define PF_SH_BYTES ((((PF_ROWS + 1) * PF_W * 2) + 3) & ~3)
#define pf_sh ((u16 (*)[PF_W])(arena + PF_SH_AT))
#define DW_AT0 (PF_SH_AT + PF_SH_BYTES - MON_CACHE)
_Static_assert(PF_WT_AT + 512 <= PF_SH_AT, "the plane layer's tile tables below its shadow");
#else
#define DW_AT0 ((sizeof(OvPend) + 3) & ~3)
#endif
#define DW_AT (MON_CACHE + DW_AT0 >= TILE_BLOCK * 32 ? DW_AT0 : ((TILE_BLOCK * 32 - MON_CACHE + 3) & ~3))
_Static_assert(MON_CACHE + DW_AT + sizeof(DwScratch) <= ARENA_SIZE, "draw_cells' scratch in the arena's tail");
_Static_assert(MON_CACHE + DW_AT >= TILE_BLOCK * 32, "a background's load leaves the scratch alone");
_Static_assert(DW_AT >= sizeof(OvPend), "the scratch past Meteor's oval");
#define DW ((DwScratch *)(arena + MON_CACHE + DW_AT))
static u8 ov_bank;
static u16 ov_vt;
static void oval_prep(void)
{
    static const u16 nib[16] = { 0x0000, 0x0001, 0x0010, 0x0011, 0x0100, 0x0101, 0x0110, 0x0111,
                                 0x1000, 0x1001, 0x1010, 0x1011, 0x1100, 0x1101, 0x1110, 0x1111 };
    OvPend *P = OV_PEND;
    ST->ov_dirty = FALSE;
    u16 ink = ST->ov_ink & 15, nk[16];
    for (u16 i = 0; i < 16; i++) nk[i] = nib[i] * ink;
    u16 ym = ST->cmid >> 3, nt = 0;
    bool vs = !(ST->cmid & 7);
    P->ym = ym; P->vs = vs;
    for (u16 y = 0; y < OV_ROWS; y++) {
        P->eq[y] = P->bq[y] = 0; P->first[y] = nt;
        s16 m = 2 * ym - 1 - y;
        if (vs && y >= ym && m >= 0) continue;
        u8 l[8], r[8], all_l, all_r, any_l, any_r;
        bool full = ov_lines(y, l, r, &all_l, &all_r, &any_l, &any_r);
        if (any_l > 127) continue;
        u16 x = any_l >> 3, mb = 1 << x;
        for (; x < 16; x++, mb <<= 1) {
            if (full && x * 8 >= all_l) { P->bq[y] |= mb; continue; }
            if (nt == OV_EDGE / 2 * 8) break;
            u16 n = ov_mask((u16 *)P->t[nt], l, x, nk);
            if (!n) continue;
            P->eq[y] |= mb; P->cnt[y][x] = n;
            nt++;
        }
    }
    u16 base = pool_size() + (ov_bank ^ 1) * (OV_EDGE / 2);
    for (u16 i = 0, j; i * 8 < nt; i = j) {
        u16 v = pool_tile(base + i);
        for (j = i + 1; j * 8 < nt && pool_tile(base + j) == v + (j - i) * 8; j++) ;
        u16 n = min(j * 8, nt) - i * 8;
        if (!DMA_queueDma(DMA_VRAM, P->t[i * 8], v * 32, n * 16, 2))
            ov_wr(v * 32, (const u16 *)P->t[i * 8], n * 16);
    }
    ov_phase = 1; ov_vt = vtimer;
}
static void oval_show(void)
{
    OvPend *P = OV_PEND;
    ov_phase = 0;
    ov_bank ^= 1;
    u16 base = pool_size() + ov_bank * (OV_EDGE / 2), eb[OV_EDGE / 2], ym = P->ym;
    for (u16 i = 0; i < OV_EDGE / 2; i++) eb[i] = pool_tile(base + i);
    for (u16 y = 0; y < OV_ROWS; y++) {
        s16 m = 2 * ym - 1 - y;
        bool vf = P->vs && y >= ym && m >= 0;
        u16 sy = vf ? m : y, e = P->eq[sy], b = P->bq[sy];
        u32 w = 0, bb = 0, ml = 1, mr = 0x80000000UL;
        u8 kq[16];
        u16 k = P->first[sy];
        for (u16 q = 0, mb = 1; q < 16; q++, mb <<= 1, ml <<= 1, mr >>= 1) {
            kq[q] = k;
            if (e & mb) { w |= ml | mr; k++; }
            if (b & mb) bb |= ml | mr;
        }
        u32 ours = ST->ov_a[y], cut = 0;
        u16 v[16], cv[2][16], lo[2], hi[2];
        for (u16 h = 0; h < 2; h++) {
            u32 span = (w | ours) & (h ? 0xffff0000UL : 0xffffUL);
            lo[h] = hi[h] = 0;
            if (!span) continue;
            lo[h] = __builtin_ctzl(span); hi[h] = 32 - __builtin_clzl(span);
            ov_rd(OV_A(lo[h], y), cv[h], hi[h] - lo[h]);
            u32 mx = 1UL << lo[h];
            for (u16 x = lo[h]; x < hi[h]; x++, mx <<= 1)
                if ((w & mx) && !(ours & mx) && (cv[h][x - lo[h]] & 0x7ff)) {
                    cut |= mx;
                    if (P->cnt[sy][x < 16 ? x : 31 - x] >= 32) bb |= mx;
                }
        }
        w &= ~cut;
        if (bb != ST->ov_b[y] || ST->ov_bg1 == 3) ov_row_b(y, bb);
        for (u16 h = 0; h < 2; h++) {
            if (lo[h] == hi[h]) continue;
            u32 mx = 1UL << lo[h];
            for (u16 x = lo[h]; x < hi[h]; x++, mx <<= 1) {
                u16 c = cv[h][x - lo[h]];
                if (w & mx) {
                    u16 kk = kq[x < 16 ? x : 31 - x];
                    c = TILE_ATTR_FULL(ST->ov_ink >> 4, 1, vf, x >= 16, eb[kk >> 3] + (kk & 7));
                } else if (ours & mx) c = 0;
                v[x - lo[h]] = c;
            }
            ov_wr(OV_A(lo[h], y), v, hi[h] - lo[h]);
        }
        ST->ov_a[y] = w;
    }
    if (ST->ov_bg1 == 3) ST->ov_bg1 = 1;
}
#define QUAD 0x08000000UL
#define QUAD_TAIL 0xf0000000UL
#define C9(k) (((k) & 0xff) | (((k) >> 1) & 0x100))
#define K10(c) (0x100 | ((c) & 0xff) | (((c) & 0x100) << 1))
static const u32 layer_tag[3] = { 0x10000000UL, 0x20000000UL, 0x30000000UL };
static void cache_flush(u8 li)
{
    ST->bg_dirty = ST->bg_d1 = TRUE;
    CANON_GEN();
    for (u16 i = 0; i < CANON_N; i++) if (li == 3 || ((ST->canon_key[i] >> 6) & 3) == li) ST->canon_key[i] = 0;
    for (u16 k = 0; k < POOL_MAX; k++) {
        u32 key = ST->cache[k].key == QUAD_TAIL ? ST->cache[k - 1].key : ST->cache[k].key;
        if (li == 3 || (key & 0xf0000000UL) == layer_tag[li]) ST->cache[k].key = 0;
    }
}
static void map_flush(u8 li, u8 id)
{
    ST->bg_dirty = TRUE;
    if (li != 2) ST->bg_d1 = TRUE;
    CANON_GEN();
    for (u16 i = 0; i < CANON_N; i++) if (((ST->canon_key[i] >> 6) & 3) == li) ST->canon_key[i] = 0;
    for (u16 k = 0; k < POOL_MAX; k++) {
        u16 h = ST->cache[k].key == QUAD_TAIL ? k - 1 : k;
        if ((ST->cache[h].key & 0xf0000000UL) != layer_tag[li]) continue;
        u16 e = ST->cache[h].ext;
        if ((e & CELL_EXT) || (e >> MID_SHIFT & 7) == id) ST->cache[k].key = 0;
    }
}
static void cache_use(u16 k)
{
    ST->cache[k].used = ST->frame_no;
    if (ST->cache[k].key & QUAD) ST->cache[k + 1].used = ST->frame_no;
}
#define CIDX_REBUILD 64
static u8 cidx[256];
static u8 cidx_adds;
static void cidx_reset(void) { memset(cidx, 0xff, 256); cidx_adds = 0; }
static inline u8 cidx_hash(u32 key, u16 ext)
{
    u16 x = (u16)key ^ (u16)(key >> 11) ^ (u16)(key >> 21) ^ ext;
    return (u8)(x ^ x >> 7);
}
static void cidx_put(u16 k)
{
    u8 h = cidx_hash(ST->cache[k].key, ST->cache[k].ext);
    while (cidx[h] != 0xff) h++;
    cidx[h] = k;
}
static void cidx_add(u16 k)
{
    if (++cidx_adds > CIDX_REBUILD) {
        cidx_reset();
        for (u16 i = 0; i < POOL_MAX; i++) {
            u32 key = ST->cache[i].key;
            if (key && key != QUAD_TAIL && i != k) cidx_put(i);
        }
    }
    cidx_put(k);
}
static u16 cidx_find(u32 key, u16 ext)
{
    for (u8 h = cidx_hash(key, ext); cidx[h] != 0xff; h++) {
        u16 k = cidx[h];
        if (ST->cache[k].key == key && ST->cache[k].ext == ext) return k;
    }
    return 0xffff;
}
static void cache_evict(u16 k)
{
    if (ST->cache[k].key & QUAD) ST->cache[k + 1].key = 0;
    else if (ST->cache[k].key == QUAD_TAIL) ST->cache[k - 1].key = 0;
}
static bool col_shown(u8 li, u16 snes)
{
    if (ST->ground_lay >> li & 1) return (snes & 0x7fff) != 0;
    if (li == 2 && ST->ov_res) return (snes & 0x7fff) != 0;
    u8 bit = li == 0 ? 0x10 : li == 1 ? 0x01 : 0x04;
    if (!(ST->math & bit)) return TRUE;
    if (ST->see_through >> li & 1) return (ST->math & 0x40) || (snes & 0x7fff) != 0;
    if (ST->math & 0x80) return FALSE;
    return (snes & 0x1f) >= 20 || ((snes >> 5) & 0x1f) >= 20 || ((snes >> 10) & 0x1f) >= 20;
}
static bool added_see(u8 li)
{
    u8 bit = li == 0 ? 0x10 : li == 1 ? 0x01 : 0x04;
    return (ST->see_through >> li & 1) && (ST->math & bit) && !(ST->math & 0xc0);
}
static u16 col_adj(u8 li, u16 c);
static u16 layer_col(u8 li, u16 v)
{
    return col_adj(li, ST->lay[li].pal[v]);
}
static u16 col_adj(u8 li, u16 c)
{
    if (li == 1 && ST->gnd1) {
        u16 out = 0;
        u16 tw = ST->see_through & 2 ? 1 : 0;
        for (u16 ch = 0; ch < 3; ch++) out |= min((((c >> (1 + ch * 4)) & 7) << tw) + ((ST->gnd1 >> (1 + ch * 4)) & 7), 7) << (1 + ch * 4);
        return out;
    }
    if (ST->ground_lay >> li & 1) {
        u16 out = 0;
        for (u16 ch = 0; ch < 3; ch++) out |= min(((c >> (1 + ch * 4)) & 7) + ((ST->ground >> (1 + ch * 4)) & 7), 7) << (1 + ch * 4);
        return out;
    }
#if BTL_PLANE_FX
    if (pf_add >> li & 1) {
        u16 out = 0;
        for (u16 ch = 0; ch < 3; ch++) { u16 v = (c >> (1 + ch * 4)) & 7; out |= min(v + (v >> 1), 7) << (1 + ch * 4); }
        return out;
    }
#endif
    if (!added_see(li)) return c;
    u16 out = 0;
    for (u16 ch = 0; ch < 3; ch++) out |= min(((c >> (1 + ch * 4)) & 7) * 2, 7) << (1 + ch * 4);
    return out;
}
WARM_O2 static void layer_map(u8 li)
{
    AnimLayer *L = &ST->lay[li];
    u8 m[16] __attribute__((aligned(4)));
    memset(m, 0, sizeof(m));
    if (li == 1 && ST->streak) { if (L->pk) m[11] = ST->pick_slot[L->pbase]; }
    else if (L->pk && L->exact) {
        for (u16 v = 1; v < (L->bpp2 ? 4 : 8); v++)
            if (col_shown(li, L->snes[v])) m[8 + v] = ST->pick_slot[L->pbase + v - 1];
    } else if (L->pk) {
        u16 mp = btl_effmap[L->palid][L->pvar][L->pk - 1];
        u8 bit = li == 0 ? 0x10 : li == 1 ? 0x01 : 0x04;
        bool plain = !(ST->see_through >> li & 1) && !(ST->ground_lay >> li & 1) && !(li == 2 && ST->ov_res) && !esper_cut;
        bool pin_ok = plain && L->pvar == 0 && !(ST->math & bit)
                      && pal_cur[EFF_CRAM(1)] == 0x000 && pal_cur[EFF_CRAM(2)] == 0xEEE;
        u16 pins = pin_ok ? btl_effpin[L->palid][L->pk - 1] : 0;
        u32 dm = (L->pvar == 0 ? pin_ok : L->pvar == 2 ? plain && !(ST->math & bit)
                  : plain && (ST->math & bit) && !(ST->math & 0xc0)) ? btl_effdith[L->palid][L->pvar][L->pk - 1] : 0;
        for (u16 v = 1; v < 8; v++) {
            u8 o = L->perm[v], dj = (dm >> (3 * o)) & 7;
            if (!col_shown(li, L->snes[v])) {
                if (L->pvar == 1 && dj && dj <= L->pk) {
                    m[8 + v] = ST->pick_slot[L->pbase + dj - 1]; m[v] = DITH_CLEAR;
                }
                continue;
            }
            u8 q = (pins >> (2 * o)) & 3;
            if (q) m[8 + v] = q;
            else {
                u8 j = (mp >> (2 * o)) & 3;
                if (j == 3) { if (li != 1 || !FIG_GLOW) continue; j = 0; }
                m[8 + v] = ST->pick_slot[L->pbase + (j < L->pk ? j : L->pk - 1)];
            }
            if (dj == 6) m[v] = DITH_CLEAR;
            else if (dj >= 4) m[v] = dj - 3;
            else if (dj && dj <= L->pk) m[v] = ST->pick_slot[L->pbase + dj - 1];
            if (m[v] == m[8 + v]) m[v] = 0;
        }
        if (li == 1 && ST->gnd1 && L->pk > 1)
            for (u16 v = 1; v < 8; v++) {
                s16 pk = pick_of(m[8 + v]);
                if (pk < 0) continue;
                u16 c = col_adj(li, L->pal[v]), bd = 0xffff, bj = pk;
                for (u16 j = 0; j <= L->pk; j++) {
                    u16 q = j == L->pk ? pk : L->pbase + j, p = ST->cols[EFF_FIX + q], d = 0;
                    for (u16 ch = 0; ch < 3; ch++) { s16 e = ((c >> (1 + ch * 4)) & 7) - ((p >> (1 + ch * 4)) & 7); d += e < 0 ? -e : e; }
                    if (j == L->pk ? d <= bd : d < bd) { bd = d; bj = q; }
                }
                m[8 + v] = ST->pick_slot[bj]; m[v] = 0;
            }
    }
    if (ST->see_dith >> li & 1)
        for (u16 v = 1; v < 8; v++) {
            u16 c = L->snes[v];
            if (!m[8 + v]) continue;
            bool sat = (c & 0x1f) >= 28 && ((c >> 5) & 0x1f) >= 28 && ((c >> 10) & 0x1f) >= 28;
            m[v] = sat ? 0 : DITH_CLEAR;
            if (sat && pal_cur[EFF_CRAM(2)] == 0xEEE) m[8 + v] = 2;
        }
    L->blank = !(ST->esp && ST->esp_li == li);
    for (u16 v = 9; v < 16; v++) if (m[v]) L->blank = FALSE;
    layer_set_map(li, m);
}
WARM_O2 static void layer_set_map(u8 li, const u8 *m)
{
    AnimLayer *L = &ST->lay[li];
    const u32 *mw = (const u32 *)m, *om = (const u32 *)L->m;
    if (om[0] == mw[0] && om[1] == mw[1] && om[2] == mw[2] && om[3] == mw[3]) return;
    memcpy(L->m, m, 16);
    u16 id = 0xffff;
    u32 pk = 0, pb = 0;
    u8 a[8], b[8];
    for (u16 v = 0; v < 8; v++) {
        a[v] = m[8 + v];
        b[v] = !m[v] ? a[v] : m[v] == DITH_CLEAR ? 0 : m[v];
        pk = pk << 4 | (a[v] & 15); pb = pb << 4 | (b[v] & 15);
    }
    for (u16 i = 0; i < MAPS_N; i++)
        if ((L->mvalid >> i & 1) && L->mids[i] == pk && L->midb[i] == pb) { id = i; break; }
    if (!L->mvalid) {
        id = 0;
        cache_flush(li);
    } else {
        if (id == 0xffff) {
            u16 age = 0;
            for (u16 i = 0; i < MAPS_N; i++) {
                u16 a = (L->mvalid >> i & 1) ? (u8)((u8)ST->frame_no - L->mused[i]) + 1 : 0xffff;
                if (a > age) { age = a; id = i; }
            }
            map_flush(li, id);
        } else map_flush(li, 0xff);
    }
    L->mid = id;
    L->mvalid |= 1 << id;
    L->mused[id] = (u8)ST->frame_no;
    L->mids[id] = pk; L->midb[id] = pb;
    if (pk == pb) {
        u32 *pw = (u32 *)L->pf, *hw = (u32 *)L->pfh;
        for (u16 h = 0; h < 8; h++, pw += 2, hw += 2) {
            u32 hi = m[8 + h] * 0x10101010u, lo = m[8 + h] * 0x01010101u;
            pw[0] = mw[2] | hi; pw[1] = mw[3] | hi;
            hw[0] = (mw[2] << 4) | lo; hw[1] = (mw[3] << 4) | lo;
        }
        memcpy(L->pf + 64, L->pf, 64); memcpy(L->pfh + 64, L->pfh, 64);
    } else {
        u8 *pe = L->pf, *po = L->pf + 64, *he = L->pfh, *ho = L->pfh + 64;
        for (u16 l = 0; l < 8; l++) {
            u8 al = a[l] << 4, bl = b[l] << 4;
            for (u16 r = 0; r < 8; r++) {
                *pe++ = al | b[r]; *po++ = bl | a[r];
                *he++ = a[r] << 4 | b[l]; *ho++ = b[r] << 4 | a[l];
            }
        }
    }
    if (L->bpp2)
        for (u16 i = 1; i < 16; i++) {
            u16 j = (i >> 2) * 8 + (i & 3);
            L->pf[i] = L->pf[j]; L->pfh[i] = L->pfh[j]; L->pf[64 + i] = L->pf[64 + j]; L->pfh[64 + i] = L->pfh[64 + j];
        }
}
static bool spr_idle;
static bool no_picks(const AnimLayer *L)
{
    if (!L->on) return TRUE;
    if (L == &ST->lay[0] && spr_idle) return TRUE;
    if (L == &ST->lay[ST->esp_li] && ST->esp) return TRUE;
    if (ST->m7 && L == &ST->lay[1]) return TRUE;
    if (PB_LI && L == &ST->lay[PB_LI]) return TRUE;
    if (L == &ST->lay[2] && FIG_GLOW && ST->lay[1].palid == L->palid) return TRUE;
    if (!L->nopal) return FALSE;
    for (u16 k = 0; k < 3; k++) if (ST->lay[k].on && !ST->lay[k].nopal) return TRUE;
    return FALSE;
}

static void tek_pick(void);
WARM_O2 static __attribute__((noinline)) void pal_pick(void)
{
    if (ST->ground_lay == 1) { tek_pick(); return; }
    static const u8 quota[4][3] = { { 0, 0, 0 }, { 3, 0, 0 }, { 2, 1, 0 }, { 1, 1, 1 } };
    u8 gp[3], gv[3], gl[3], lv[3], ng = 0;
    s8 grp[3] = { -1, -1, -1 };
    for (s16 li = 2; li >= 0; li--) {
        AnimLayer *L = &ST->lay[li];
        L->pk = 0;
        if (no_picks(L)) continue;
        if (li == 1 && btl_mon_own) continue;
        u8 hidden = 0, dim = 0;
        for (u16 v = 1; v < (L->bpp2 ? 4 : 8); v++) {
            u16 c = L->snes[v];
            if (!col_shown(li, c)) hidden |= 1 << v;
            if ((c & 0x1f) < 20 && ((c >> 5) & 0x1f) < 20 && ((c >> 10) & 0x1f) < 20) dim |= 1 << v;
        }
        if (hidden == ((L->bpp2 ? 0x0e : 0xfe)) && !(li == 1 && ST->streak)) continue;
        u8 var = hidden && hidden == dim ? 1 : L->bpp2 ? 2 : 0;
        s16 g = -1;
        lv[li] = var;
        for (u16 j = 0; j < ng; j++) {
            if (gp[j] != L->palid) continue;
            const u16 *c0 = &btl_effpal[L->palid][gv[j]][3], *c1 = &btl_effpal[L->palid][var][3];
            if (gv[j] == var || (!EFF_FREE && c0[0] == c1[0] && c0[1] == c1[1] && c0[2] == c1[2])) g = j;
        }
        if (g < 0) { g = ng++; gp[g] = L->palid; gv[g] = var; gl[g] = li; }
        grp[li] = g;
    }
    u8 base = 0;
    for (u16 li = 0; li < 3; li++) ST->lay[li].exact = FALSE;
    for (u16 g = 0; g < ng; g++) {
        if (EFF_FREE) {
            u8 c = ST->lay[gl[g]].bpp2 ? 3 : 7;
            if (base + c <= ST->npick) {
                extern u16 btl_glow_over(u16 c);
                for (u16 v = 1; v <= c; v++) { u16 col = layer_col(gl[g], v); ST->cols[EFF_FIX + base + v - 1] = btl_mon_own && gl[g] == 2 ? btl_glow_over(col) : col; }
                for (u16 li = 0; li < 3; li++)
                    if (grp[li] == (s8)g) { ST->lay[li].pk = c; ST->lay[li].pbase = base; ST->lay[li].pvar = gv[g]; ST->lay[li].exact = TRUE; }
                base += c;
                continue;
            }
            u8 k = min(3, ST->npick - base);
            if (!k) continue;
            const u16 *cl = &btl_effpal[gp[g]][gv[g]][k == 1 ? 0 : k == 2 ? 1 : 3];
            for (u16 j = 0; j < k; j++) ST->cols[EFF_FIX + base + j] = col_adj(gl[g], cl[j]);
            for (u16 li = 0; li < 3; li++)
                if (grp[li] == (s8)g) { ST->lay[li].pk = k; ST->lay[li].pbase = base; ST->lay[li].pvar = gv[g]; }
            base += k;
            continue;
        }
        u8 k = ST->streak ? 1 + g : quota[ng][g];
        const u16 *cl = &btl_effpal[gp[g]][gv[g]][k == 1 ? 0 : k == 2 ? 1 : 3];
        for (u16 j = 0; j < k; j++) ST->cols[EFF_FIX + base + j] = col_adj(gl[g], cl[j]);
        for (u16 li = 0; li < 3; li++)
            if (grp[li] == (s8)g) { ST->lay[li].pk = k; ST->lay[li].pbase = base; ST->lay[li].pvar = k == 3 ? lv[li] : gv[g]; }
        base += k;
    }
    for (u16 k = base; k < ST->npick; k++) ST->cols[EFF_FIX + k] = 0;
    for (u16 li = 0; li < 3; li++) if (ST->lay[li].on) layer_map(li);
    for (u16 k = 0; k < ST->npick; k++) { pal_cur[EFF_CRAM(ST->pick_slot[k])] = ST->cols[EFF_FIX + k]; pal_load(EFF_CRAM(ST->pick_slot[k]), 1); }
}
static __attribute__((noinline, cold)) void tek_pick(void)
{
    static const u16 col[3] = { 0x0A0A, 0x0A6A, 0x0C4A };
    static const u8 sel[2][8] = { { 0xff, 0xfe, 0xfe, 2, 0xff, 0xff, 0xff, 0xff }, { 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff } };
    for (u16 li = 0; li < 2; li++) {
        if (!ST->lay[li].on) continue;
        u8 m[16] __attribute__((aligned(4)));
        memset(m, 0, 8);
        for (u16 v = 0; v < 8; v++) m[8 + v] = sel[li][v] == 0xff ? 0 : sel[li][v] == 0xfe ? 2 : ST->pick_slot[sel[li][v]];
        ST->lay[li].blank = FALSE;
        layer_set_map(li, m);
    }
    for (u16 k = 0; k < 3; k++) {
        ST->cols[EFF_FIX + k] = pal_cur[EFF_CRAM(ST->pick_slot[k])] = col[k];
        pal_load(EFF_CRAM(ST->pick_slot[k]), 1);
    }
}
static __attribute__((noinline, cold)) void magicite_pick(void)
{
    static const u16 col[3] = { 0x0CEE, 0x0220, 0x0008 };
    static const u8 sel[8] = { 0, 0, 0, 1, 1, 2, 2, 1 };
    u8 m[16] __attribute__((aligned(4)));
    if (!ST->lay[0].on || ST->npick != 3) return;
    memset(m, 0, 9);
    for (u16 v = 1; v < 8; v++) m[8 + v] = ST->pick_slot[sel[v]];
    layer_set_map(0, m);
    for (u16 k = 0; k < 3; k++) {
        ST->cols[EFF_FIX + k] = pal_cur[EFF_CRAM(ST->pick_slot[k])] = col[k];
        pal_load(EFF_CRAM(ST->pick_slot[k]), 1);
    }
}

static const u8 *gfx_src(const AnimLayer *L, u16 o, u16 tn)
{
    (void)o;
    if (tn >= (L->bpp2 ? BTL_GFX2_N : BTL_GFX3_N)) return NULL;
    return L->bpp2 ? btl_gfx2_px + tn * 16 : btl_gfx3_px + tn * 24;
}
void fx_pairs(const u8 *s, const u8 *pf, const u8 *pf2, bool hf, u8 *d);
void fx_pk3(const u8 *s, const u8 *pf, const u8 *pf2, bool hf, u8 *d);
void fx_pk2(const u8 *s, const u8 *pf, const u8 *pf2, bool hf, u8 *d);

static void compose_tile(u32 *d, const AnimLayer *L, u8 blk, bool h, bool v, bool dith, u16 k)
{
    u16 sx = (k >> 1) ^ h, sy = (k & 1) ^ v;
    if (L->blk) {
        u16 piece = blk == 0x2d ? 7 : blk == 0x2b ? 8 : blk == 0x2c ? 9 : blk & 7;
        const u8 *pt = h ? L->pfh : L->pf;
        fx_pairs(L->blk + (piece * 4 + sy * 2 + sx) * 32, pt + (v ? 64 : 0), pt + (v ? 0 : 64), h, (u8 *)d);
        if (v) for (u16 r = 0; r < 4; r++) { u32 x = d[r]; d[r] = d[7 - r]; d[7 - r] = x; }
        return;
    }
    const u16 *tiles = L->bpp2 ? btl_tiles2 : btl_tiles3;
    u16 ntab = L->bpp2 ? 8192 : 12288;
    u16 o = (blk >> 3) * 32 + (blk & 7) * 2 + sy * 16 + sx, i = L->base + o;
    while (i >= ntab) i -= ntab;
    u16 w = tiles[i];
    u16 tn = w & 0x3fff;
    bool th = ((w >> 14) & 1) ^ h, tv = ((w >> 15) & 1) ^ v;
    const u8 *src = gfx_src(L, o, tn);
    if (!src) { d[0] = d[1] = d[2] = d[3] = d[4] = d[5] = d[6] = d[7] = 0; return; }
    const u8 *pt = th ? L->pfh : L->pf;
    (L->bpp2 ? fx_pk2 : fx_pk3)(src, pt + (tv ? 64 : 0), pt + (tv ? 0 : 64), th, (u8 *)d);
    if (tv) for (u16 r = 0; r < 4; r++) { u32 x = d[r]; d[r] = d[7 - r]; d[7 - r] = x; }
    if (dith) for (u16 r = 0; r < 8; r += 2) { d[r] &= 0xf0f0f0f0; d[r + 1] &= 0x0f0f0f0f; }
}
static void compose_block(u32 *d0, const AnimLayer *L, u8 blk, bool h, bool v, bool dith, u16 cs)
{
    for (u16 k = 0; k < 4; k++)
        compose_tile(d0 + ((k >> 1) * cs + (k & 1)) * 8, L, blk, h, v, dith, k);
}
static u16 cache_slot;
static u16 cache_full;
static u16 pool_out;
static u16 entry_age(u16 k)
{
    if (!ST->cache[k].key) return 0xffff;
    return ST->cache[k].used == ST->frame_no ? 0 : (u16)(ST->frame_no - ST->cache[k].used);
}
static bool bolt_layer(const AnimLayer *L)
{
    if (!esper_cut || !L->bpp2 || L->base != BOLT_BASE || L->frame_first != BOLT_FIRST) return FALSE;
    const u32 *m = (const u32 *)L->m;
    return m[2] == BOLT_M && !m[3] && !m[0];
}
static const u32 *bolt_block(const AnimLayer *L, u16 k)
{
    if ((k >> 9) & 1 || !bolt_layer(L)) return NULL;
    u8 j = bolt_idx[k & 0x1ff];
    return j ? bolt_blk[j - 1] : NULL;
}
static void compose_key(u32 *buf, const AnimLayer *L, u16 k, u16 cs)
{
    const u32 *b = bolt_block(L, k);
    if (b) {
        if (cs == 2) memcpy(buf, b, 128);
        else { memcpy(buf, b, 64); memcpy(buf + 32, b + 16, 64); }
        return;
    }
    compose_block(buf, L, k & 0x3f, (k >> 7) & 1, (k >> 6) & 1, (k >> 9) & 1, cs);
}
static u16 cache_get(u32 key, u16 ext)
{
    bool quad = (key & QUAD) != 0;
    u16 n = pool_size(), pick = 0xffff, age = 0, units = quad ? 2 : 1;
    bool can_new = cache_full != ST->frame_no + 1;
    u16 f = cidx_find(key, ext);
    if (f < n) { cache_use(f); cache_slot = f; return pool_tile(f); }
    if (can_new) for (u16 k = ST->esp_res, step = units; k < n; k += step) {
        u16 a = entry_age(k);
        if (quad) a = min(a, entry_age(k + 1));
        if (a && (pick == 0xffff || a > age)) { age = a; pick = k; }
    }
    if (!can_new) { if ((key >> 28) > 1 && pool_out == ST->frame_no + 1) ST->bg_full = TRUE; return 0; }
    if (pick == 0xffff) { if ((key >> 28) > 1) ST->bg_full = TRUE; if (DBG) dbg_pool_miss[0]++; cache_full = pool_out = ST->frame_no + 1; return 0; }
    if (DMA_getQueueTransferSize() + 256 > DMA_getMaxTransferSize()) { cache_full = ST->frame_no + 1; return 0; }
    if (DMA_getQueueTransferSize() + units * 256 > DMA_getMaxTransferSize()) return 0;
    const AnimLayer *L = &ST->lay[(key >> 28) - 1];
    const u32 *bk[4] = { NULL, NULL, NULL, NULL };
    if (quad) { bk[0] = bolt_block(L, K10(key >> 18)); bk[1] = bolt_block(L, K10(key >> 9)); bk[2] = bolt_block(L, K10(key)); bk[3] = bolt_block(L, K10(ext)); }
    else { bk[0] = bolt_block(L, (key >> 14) & 0x3fff); bk[1] = (key & 0x3fff) ? bolt_block(L, key & 0x3fff) : (const u32 *)1; }
    if (bk[0] && bk[1] && (!quad || (bk[2] && bk[3])) && DMA_getQueueSize() + (quad ? 8 : 2) <= DMA_QUEUE_SIZE_DEFAULT - 16) {
        u16 v = pool_tile(pick) * 32;
        if (quad) {
            static const u8 at[4] = { 0, 8, 2, 10 };
            for (u16 q = 0; q < 4; q++) {
                DMA_queueDma(DMA_VRAM, (void *)bk[q], v + at[q] * 32, 32, 2);
                DMA_queueDma(DMA_VRAM, (void *)(bk[q] + 16), v + (at[q] + 4) * 32, 32, 2);
            }
        } else {
            DMA_queueDma(DMA_VRAM, (void *)bk[0], v, 64, 2);
            if ((key & 0x3fff)) DMA_queueDma(DMA_VRAM, (void *)bk[1], v + 128, 64, 2);
        }
        goto stored;
    }
    if (ST->composed >= COMPOSE_MAX) cache_full = ST->frame_no + 1;
    if (ST->composed + units > COMPOSE_MAX) return 0;
    u32 *buf = (u32 *)(btl_stage() + ST->composed * 256);
    u16 bytes;
    if (quad) {
        compose_key(buf, L, K10(key >> 18), 4);
        compose_key(buf + 64, L, K10(key >> 9), 4);
        compose_key(buf + 16, L, K10(key), 4);
        compose_key(buf + 80, L, K10(ext), 4);
        bytes = 512;
    } else {
        u16 kl = (key >> 14) & 0x3fff, kr = key & 0x3fff;
        compose_key(buf, L, kl, 2);
        if (kr) compose_key(buf + 32, L, kr, 2);
        bytes = kr ? 256 : 128;
    }
    if (!DMA_queueDma(DMA_VRAM, buf, pool_tile(pick) * 32, bytes / 2, 2)) return 0;
    ST->composed += units;
stored:
    cache_evict(pick);
    if (quad) { cache_evict(pick + 1); ST->cache[pick + 1].key = QUAD_TAIL; }
    ST->cache[pick].key = key;
    ST->cache[pick].ext = ext;
    cidx_add(pick);
    cache_use(pick);
    cache_slot = pick;
    return pool_tile(pick);
}
typedef struct { u16 n, max; u8 li; s16 x, y; u16 k; bool pending; } Pieces;
#define PIECE_FIT(p, y, size) (btl_spr_fit(y, size) || ((p)->max--, FALSE))
static void piece_put(Pieces *p, s16 x, s16 y, u32 key, u16 ext, u16 size, u16 off)
{
    if (!PIECE_FIT(p, y, size)) return;
    u16 tile = cache_get(key, ext);
    if (!tile) { if (p->li) ST->bg_fail = TRUE; if (DBG) dbg_anim_drop[p->li ? 0 : 1]++; return; }
    ST->bg_slot[p->n] = cache_slot;
    VDP_setSpriteFull(p->n, x, y, size, TILE_ATTR_FULL(EFF_PAL, 0, 0, 0, tile + off), p->n + 1);
    p->n++;
}

static void piece_out(Pieces *p, s16 x, s16 y, u16 kl, u16 kr)
{
    if (p->n >= p->max || x <= -32 || x >= 256 || y <= -16 || y >= 224) return;
    piece_put(p, x, y, layer_tag[p->li] | ((u32)kl << 14) | kr, ST->lay[p->li].mid << MID_SHIFT,
              SPRITE_SIZE(kr ? 4 : 2, 2), 0);
}
static void quad_out(Pieces *p, s16 x, s16 y, u16 tl, u16 tr, u16 bl, u16 br)
{
    if (p->n >= p->max || x <= -32 || x >= 256 || y <= -32 || y >= 224) return;
    u32 key = layer_tag[p->li] | QUAD | (u32)C9(tl) << 18 | (u32)C9(tr) << 9 | C9(bl);
    piece_put(p, x, y, key, C9(br) | ST->lay[p->li].mid << MID_SHIFT, SPRITE_SIZE(4, 4), 0);
}
static void piece_add(Pieces *p, s16 x, s16 y, u16 k)
{
    if (p->pending && y == p->y && x == p->x + 16) { piece_out(p, p->x, y, p->k, k); p->pending = FALSE; return; }
    if (p->pending && y == p->y && x == p->x - 16) { piece_out(p, x, y, k, p->k); p->pending = FALSE; return; }
    if (p->pending) piece_out(p, p->x, p->y, p->k, 0);
    p->x = x; p->y = y; p->k = k; p->pending = TRUE;
}
static s16 anc_x(const AnimLayer *L, bool flip)
{
    if (!L->anc) return L->fw * 8;
    return flip ? 256 - L->ax : L->ax;
}

static u32 aura_col(s16 cx, s16 fy)
{
    if (cx < 0 || cx >= 32) return 0;
    u16 key = ST->grid[0].g[(fy >> 4) * 16 + (cx >> 1)];
    if (!key) return 0;
    const AnimLayer *L = &ST->lay[1];
    bool h = (key >> 7) & 1, vf = (key >> 6) & 1;
    u16 blk = key & 0x3f;
    u16 o = (blk >> 3) * 32 + (blk & 7) * 2 + ((((fy >> 3) & 1) ^ vf) * 16) + ((cx & 1) ^ h), i = L->base + o;
    while (i >= 12288) i -= 12288;
    u16 w = btl_tiles3[i], tn = w & 0x3fff;
    const u8 *g = gfx_src(L, o, tn);
    if (!g) return 0;
    u16 r = (((w >> 15) & 1) ^ vf) ? 7 - (fy & 7) : (fy & 7);
    g += r * 3;
    u8 q[4] = { g[0] & 63, g[1] & 63, g[2] & 63, (g[0] >> 6) << 4 | (g[1] >> 6) << 2 | g[2] >> 6 };
    u32 v = 0;
    for (u16 j = 0; j < 4; j++) v = v << 8 | ((q[j] >> 3) & 7) << 4 | (q[j] & 7);
    if (((w >> 14) & 1) ^ h) {
        v = (v >> 16) | (v << 16);
        v = ((v >> 8) & 0x00ff00ffUL) | ((v << 8) & 0xff00ff00UL);
        v = ((v >> 4) & 0x0f0f0f0fUL) | ((v << 4) & 0xf0f0f0f0UL);
    }
    return v;
}
s16 btl_aura_x0(void) { return ST->ax0; }
s16 btl_aura_y0(void) { return ST->ay0; }
u32 btl_aura_row(s16 x, s16 y)
{
    s16 fy = y - ST->ay0, fx = x - ST->ax0;
    if (fy < 0 || fy >= 256 || fx <= -8 || fx >= 256) return 0;
    s16 cx = fx >> 3;
    u16 off = fx & 7;
    u32 a = aura_col(cx, fy);
    if (!off) return a;
    return a << (off * 4) | aura_col(cx + 1, fy) >> (32 - off * 4);
}
static u8 pss_who = 0xff;
static bool pss_on;
static s16 pss_x0, pss_y0;
static void pss_follow(const Thread *t)
{
    BtlChar *c = &ST->chars[pss_who];
    if (t->frame == 0xff) return;
    if (!pss_on) {
        if (!c->hidden) return;
        pss_on = TRUE;
        pss_x0 = t->px + t->ox; pss_y0 = t->py + t->oy;
    }
    c->hidden = FALSE;
    c->off_x = t->px + t->ox - pss_x0;
    c->off_y = t->py + t->oy - pss_y0;
}
static __attribute__((noinline, optimize("Os"))) void esper_cells(Pieces *p, const Thread *t)
{
    const AnimLayer *L = &ST->lay[ST->esp_li];
    const EsperGfx *g = &esper_gfx[ST->esp - 1];
    u16 a = btl_frame_ptrs[L->frame_first + t->frame], e = frame_end(L->frame_first + t->frame);
    s16 x0 = t->px + t->ox, y0 = t->py + t->oy;
    for (; a + 1 < e; a += 2) {
        u8 b0 = btl_bank_d1[a], b1 = btl_bank_d1[a + 1];
        if (b0 == 0xff) break;
        s16 bx = x0 + (t->flip ? -(b0 & 0xf0) - 16 + anc_x(L, TRUE) : (b0 & 0xf0) - anc_x(L, FALSE));
        s16 by = y0 + ((b0 & 0x0f) << 4) - (L->anc ? L->ay : L->fh * 8);
        u16 hf = ((b1 >> 6) & 1) ^ (t->flip ? 1 : 0), vf = b1 >> 7, ty = ((b1 >> 3) & 7) * 2;
        for (u16 c = 0; c < 2; c++) {
            u16 tx = (b1 & 7) * 2 + c;
            for (u16 k = 0; k < g->npieces; k++) {
                const EsperPiece *pc = &g->pc[k];
                u16 px = pc->x >> 3, py = pc->y >> 3, pw = (pc->size >> 2) + 1, ph = (pc->size & 3) + 1;
                if (tx < px || tx >= px + pw || ty + 1 < py || ty >= py + ph) continue;
                bool top = ty >= py, bot = ty + 1 < py + ph;
                u16 tile = ESP_TILE + pc->tile + (tx - px) * ph + (top ? ty - py : 0);
                s16 x = bx + ((c ^ hf) ? 8 : 0), y = by + (!top && !vf ? 8 : 0) + (!bot && vf ? 8 : 0);
                u16 size = top && bot ? SPRITE_SIZE(1, 2) : SPRITE_SIZE(1, 1);
                if (p->n < p->max && x > -8 && x < 256 && y > -16 && y < 224 && PIECE_FIT(p, y, size)) {
                    VDP_setSpriteFull(p->n, x, y, size, TILE_ATTR_FULL(ST->esp_line, 0, vf, hf, tile), p->n + 1);
                    p->n++;
                }
                break;
            }
        }
    }
}
static void draw_esper(Pieces *p, const Thread *t)
{
    if (!esper_load()) return;
    const AnimLayer *L = &ST->lay[ST->esp_li];
    if (L->nframes > 1) { ST->esp_idle = 0; esper_cells(p, t); return; }
    if (t->frame) return;
    ST->esp_idle = 0;
    const EsperGfx *g = &esper_gfx[ST->esp - 1];
    u16 a = btl_frame_ptrs[L->frame_first];
    u8 b0 = btl_bank_d1[a], b1 = btl_bank_d1[a + 1];
    s16 xr = t->flip ? -(b0 & 0xf0) - 16 + anc_x(L, TRUE) : (b0 & 0xf0) - anc_x(L, FALSE);
    s16 yr = ((b0 & 0x0f) << 4) - (L->anc ? L->ay : L->fh * 8);
    bool hf = ((b1 >> 6) & 1) ^ (t->flip ? 1 : 0);
    s16 bx = (b1 & 7) * 16, fx = t->px + t->ox + xr, fy = t->py + t->oy + yr - ((b1 >> 3) & 7) * 16;
    s16 ax = hf ? fx + 15 + bx : fx - bx;
    if (ST->esp_li) ax = ((ax + 128) & 511) - 128;
    for (u16 k = 0; k < g->npieces && p->n < p->max; k++) {
        const EsperPiece *pc = &g->pc[k];
        s16 x = hf ? ax - pc->x - ((pc->size >> 2) + 1) * 8 + 1 : ax + pc->x, y = fy + pc->y;
        if (x <= -32 || x >= 256 || y <= -32 || y >= 224 || !PIECE_FIT(p, y, pc->size)) continue;
        VDP_setSpriteFull(p->n, x, y, pc->size, TILE_ATTR_FULL(ST->esp_line, 0, 0, hf, ESP_TILE + pc->tile), p->n + 1);
        p->n++;
    }
}
static u16 reflect_mask;
static u8 reflect_layer;
static void draw_thread(Pieces *p, const Thread *t)
{
    u8 li = t->frame == 29 && (reflect_mask & (1 << (t->target & 15))) ? reflect_layer : t->layer;
    const AnimLayer *L = &ST->lay[li];
    if (ST->esp && !ST->esp_li && !t->layer) {
        if (L->on && !L->hidden && t->frame < L->nframes) draw_esper(p, t);
        return;
    }
    if (!L->on || L->hidden || L->blank || t->frame >= L->nframes) return;
    u16 a = btl_frame_ptrs[L->frame_first + t->frame], e = frame_end(L->frame_first + t->frame);
    s16 x0 = t->px + t->ox, y0 = t->py + t->oy;
    p->li = li;
    p->pending = FALSE;
    for (; a + 1 < e; a += 2) {
        u8 b0 = btl_bank_d1[a], b1 = btl_bank_d1[a + 1];
        if (b0 == 0xff) break;
        s16 xr = t->flip ? -(b0 & 0xf0) - 16 + anc_x(L, TRUE) : (b0 & 0xf0) - anc_x(L, FALSE);
        s16 yr = ((b0 & 0x0f) << 4) - (L->anc ? L->ay : L->fh * 8);
        u16 blk = (b1 & 7) | ((b1 >> 3) & 7) * 8;
        u16 hf = ((b1 >> 6) & 1) ^ (t->flip ? 1 : 0), vf = b1 >> 7;
        piece_add(p, x0 + xr, y0 + yr, 0x100 | (hf << 7) | (vf << 6) | blk);
    }
    if (p->pending) piece_out(p, p->x, p->y, p->k, 0);
}
static u8 tile_win(const WinRow *w, s16 x)
{
    if (x + 6 < w->any_l || x + 2 > w->any_r) return 0;
    return x + 2 < w->all_l || x + 6 > w->all_r ? 2 : 1;
}
static const u8 dis_order[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
static bool bg_row(u16 *o, u8 *m, const u16 *g, s16 y, s16 xl, u16 row, bool flip, bool win, bool see)
{
    if (y <= -16 || y >= 224) return FALSE;
    WinRow w = { 0, 0, 0, 0 }, wt = w, wb = w;
    if (win) {
        win_row(&wt, y, 8); win_row(&wb, y + 8, 8);
        w.all_l = max(wt.all_l, wb.all_l); w.all_r = min(wt.all_r, wb.all_r);
        w.any_l = min(wt.any_l, wb.any_l); w.any_r = max(wt.any_r, wb.any_r);
        if (w.any_l > w.any_r) return FALSE;
    }
    bool any = FALSE;
    const u8 *ord = dis_order[row & 3];
    for (u16 i = 0; i < 16; i++) {
        u16 k = g[flip ? 15 - i : i];
        o[i] = 0; m[i] = 0;
        if (!k) continue;
        u8 d = ord[i & 3];
        if (d < ST->dis_hide) continue;
        if (flip) k ^= 0x80;
        if (see || d < ST->dis_see) k |= 0x200;
        if (win) {
            s16 x = xl + (i << 4);
            if (x + 14 < w.any_l || x + 2 > w.any_r) continue;
            if (x + 2 < w.all_l || x + 14 > w.all_r) {
                u8 s = tile_win(&wt, x) | tile_win(&wb, x) << 2 | tile_win(&wt, x + 8) << 4 | tile_win(&wb, x + 8) << 6;
                if (k & 0x200) s = (s & 0x55) << 1 | (s & 0xaa);
                if (!s) continue;
                if (ST->win_blk) {}
                else if (s == 0xaa) k |= 0x200;
                else if (s != 0x55) m[i] = s;
            }
        }
        o[i] = k;
        any = TRUE;
    }
    return any;
}
static void edge_out(Pieces *p, s16 x, s16 y, u16 k, u8 s)
{
    for (u16 c = 0; c < 2; c++, s >>= 4, x += 8) {
        u8 t = s & 3, b = (s >> 2) & 3;
        for (u16 h = 0; h < 2; h++) {
            u8 v = h ? b : t;
            if (!v || (h && v == t)) continue;
            if (p->n >= p->max || x <= -16 || x >= 256 || y <= -16 || y >= 224) return;
            u16 kk = v == 2 ? k | 0x200 : k & ~0x200;
            bool col = !h && v == b;
            piece_put(p, x, y + (h << 3), layer_tag[p->li] | ((u32)kk << 14), ST->lay[p->li].mid << MID_SHIFT,
                      col ? SPRITE_SIZE(1, 2) : SPRITE_SIZE(1, 1), c * 2 + h);
        }
    }
}

static void row_out(Pieces *p, const u16 *o, const u8 *m, s16 xl, s16 y)
{
    for (u16 i = 0; i < 16; i += 2) {
        bool l = o[i] && !m[i], r = o[i + 1] && !m[i + 1];
        if (l && r) piece_out(p, xl + (i << 4), y, o[i], o[i + 1]);
        else if (l) piece_out(p, xl + (i << 4), y, o[i], 0);
        else if (r) piece_out(p, xl + ((i + 1) << 4), y, o[i + 1], 0);
    }
    for (u16 i = 0; i < 16; i++) if (m[i]) edge_out(p, xl + (i << 4), y, o[i], m[i]);
}
#define CELL_TILES 32
WARM_O2 static const u32 *canon_block(const AnimLayer *L, u8 li, u8 blk)
{
    u16 key = 0x8000 | li << 6 | blk, pick = 0, age = 0;
    for (u16 i = 0; i < CANON_N; i++)
        if (ST->canon_key[i] == key) { ST->canon_used[i] = ST->frame_no; return ST->canon[i]; }
    for (u16 i = 0; i < CANON_N; i++) {
        u16 a = ST->canon_key[i] ? (u16)(ST->frame_no - ST->canon_used[i]) : 0xffff;
        if (a > age) { age = a; pick = i; }
    }
    compose_block(ST->canon[pick], L, blk, FALSE, FALSE, FALSE, 2);
    CANON_GEN();
    ST->canon_key[pick] = key;
    ST->canon_used[pick] = ST->frame_no;
    return ST->canon[pick];
}

#define CELL_BACK 0x4000
#ifndef CELL_HOLD
#define CELL_HOLD 3
#endif
_Static_assert(CELL_HOLD <= 3, "ST->hold is 2 bits");
static void cell_find2(u8 li, u8 id, u16 *fi, u16 *bi)
{
    u32 key = layer_tag[li] | QUAD;
    *fi = *bi = 0xffff;
    if (ST->cell_nbk == 0xff) {
        u8 nb = 0;
        for (u16 i = 0; i < CELLS_MAX; i++) if (ST->cell[i].id != 0xff && ST->cell[i].bk) nb++;
        ST->cell_nbk = nb;
    }
    for (u16 j = 0, i = id % CELLS_MAX; j < CELLS_MAX; j++, i = i + 1 == CELLS_MAX ? 0 : i + 1) {
        if (ST->cell[i].id != id) continue;
        u16 k = ST->cell[i].slot, bk = ST->cell[i].bk;
        if (ST->cache[k].key == key && ST->cache[k].ext == (CELL_EXT | (bk ? CELL_BACK : 0) | id)) {
            cache_use(k);
            if (bk) *bi = i; else *fi = i;
            if (*fi != 0xffff && (*bi != 0xffff || !ST->cell_nbk)) return;
        } else ST->cell[i].id = 0xff;
    }
}
static const u32 cell_zero[128] __attribute__((section(".rodata"), aligned(512)))     = { 0 };
static void cell_drop(u16 i)
{
    u16 k = ST->cell[i].slot;
    if ((ST->cache[k].key & QUAD) && ST->cache[k].ext == (CELL_EXT | (ST->cell[i].bk ? CELL_BACK : 0) | ST->cell[i].id))
        ST->cache[k].key = ST->cache[k + 1].key = 0;
    ST->cell[i].id = 0xff;
}
static u16 cell_new(u8 li, u8 id, bool bk)
{
    u16 free = 0xffff, spare = 0xffff;
    for (u16 j = 0, i = id % CELLS_MAX; j < CELLS_MAX; j++, i = i + 1 == CELLS_MAX ? 0 : i + 1) {
        u16 k = ST->cell[i].slot;
        if (ST->cell[i].id == 0xff || ST->cache[k].ext != (CELL_EXT | (ST->cell[i].bk ? CELL_BACK : 0) | ST->cell[i].id)) { free = i; break; }
        if (entry_age(k) > 1) {
            if (!ST->cell[i].bk) { free = i; break; }
            if (spare == 0xffff) spare = i;
        }
    }
    if (free == 0xffff) free = spare;
    if (free == 0xffff) { if (DBG) dbg_cell_norec[bk]++; return 0xffff; }
    u16 n = pool_size() & ~1, pick = 0xffff, age = 0;
    for (u16 k = ST->esp_res; k < n; k += 2) {
        u16 a = min(entry_age(k), entry_age(k + 1));
        if (a > 1 && (pick == 0xffff || a > age)) { age = a; pick = k; }
    }
    if (pick == 0xffff) { if (DBG) dbg_pool_miss[1]++; return 0xffff; }
    if (bk && ST->cell_nbk != 0xff) ST->cell_nbk++;
    cache_evict(pick); cache_evict(pick + 1);
    ST->cache[pick].key = layer_tag[li] | QUAD; ST->cache[pick].ext = CELL_EXT | (bk ? CELL_BACK : 0) | id;
    ST->cache[pick + 1].key = QUAD_TAIL;
    cache_use(pick);
    ST->cell[free].id = id; ST->cell[free].slot = pick; ST->cell[free].bk = bk;
    ST->cell[free].st = 0xffffffffUL;
    return free;
}
static void cell_spr(Pieces *p, u16 ci, s16 cx, s16 cy)
{
    if (!PIECE_FIT(p, cy, SPRITE_SIZE(4, 4))) return;
    ST->bg_slot[p->n] = ST->cell[ci].slot;
    VDP_setSpriteFull(p->n, cx, cy, SPRITE_SIZE(4, 4), TILE_ATTR_FULL(EFF_PAL, 0, 0, 0, pool_tile(ST->cell[ci].slot)), p->n + 1);
    p->n++;
}
static void cell_commit(void)
{
    for (u16 i = 0; ST->swap; i++, ST->swap >>= 1) {
        if (!(ST->swap & 1) || ST->cell[i].id == 0xff || !ST->cell[i].bk) continue;
        u8 id = ST->cell[i].id;
        for (u16 j = 0; j < CELLS_MAX; j++) if (j != i && ST->cell[j].id == id && !ST->cell[j].bk) {
            u16 k = ST->cell[j].slot;
            if ((ST->cache[k].key & QUAD) && ST->cache[k].ext == (CELL_EXT | id)) {
                ST->cell[j].bk = 1;
                ST->cache[k].ext = CELL_EXT | CELL_BACK | id;
            } else ST->cell[j].id = 0xff;
            break;
        }
        ST->cell[i].bk = 0;
        ST->cache[ST->cell[i].slot].ext = CELL_EXT | id;
    }
}
static const u32 block_tiles[4] = { 0x00000505, 0x00005050, 0x05050000, 0x50500000 };
static u32 cell_dirty(const typeof(((BtlAnimState *)0)->cell[0]) *cl, u32 st, const u16 *key)
{
    if (cl->st == 0xffffffffUL) return 0x55555555UL;
    u32 df = st ^ cl->st, nz = (st | st >> 1) & 0x55555555UL;
    u32 dirty = ((st >> 1) | df | df >> 1) & 0x55555555UL;
    for (u16 b = 0; b < 4; b++) if (cl->key[b] != key[b]) dirty |= nz & block_tiles[b];
    return dirty;
}
static u16 tiles_in(u32 m)
{
    u32 n2 = (m + (m >> 2)) & 0x33333333UL, n4 = (n2 + (n2 >> 4)) & 0x0f0f0f0fUL;
    return (n4 + (n4 >> 8) + (n4 >> 16) + (n4 >> 24)) & 0xff;
}
void cell_spans(const u8 *circ, s16 y, u8 *l, u8 *r, s16 *band);
u32 cell_states(const s16 *band, s16 x, u16 keys);
void cell_build(u32 *d, const u32 *const cb[4], const u16 key[4], const u8 *sl, const u8 *sr, s16 cx, u32 dirty, u32 st);
static void draw_cells(Pieces *p, const u16 *g, u16 rows, s16 xl, s16 y0, bool flip, bool see)
{
    const AnimLayer *L = &ST->lay[p->li];
    u16 stage = ST->composed * 256;
    u8 *sbase = btl_stage();
    u16 R0 = ST->cell_rot;
    bool plain = !ST->dis_hide && !ST->dis_see;
    u16 kx = (flip ? 0x80 : 0) | (see ? 0x200 : 0);
    ST->cell_rot = 0xff;
    for (u16 Ri = 0; Ri < 8; Ri++) {
        u16 R = (R0 + Ri) & 7;
        if (!(rows >> (R * 2) & 3)) continue;
        s16 cy = y0 + R * 32;
        if (cy <= -32 || cy >= 224) continue;
        u8 *sl = DW->sl, *sr = DW->sr;
        WinRow *band = DW->band;
        cell_spans(ST->cw, cy, sl, sr, (s16 *)band);
        s16 lo = 255, hi = 0, al = 0, ar = 255;
        for (u16 b = 0; b < 4; b++) {
            if (band[b].any_l < lo) lo = band[b].any_l;
            if (band[b].any_r > hi) hi = band[b].any_r;
            if (band[b].all_l > al) al = band[b].all_l;
            if (band[b].all_r < ar) ar = band[b].all_r;
        }
        if (lo > hi) continue;
        for (u16 C = 0; C < 8; C++) {
            s16 cx = xl + C * 32;
            if (cx <= -32 || cx >= 256 || p->n >= p->max || cx + 31 < lo || cx > hi) continue;
            u16 *key = DW->key;
            bool anyk = FALSE;
            if (plain) {
                const u16 *g0 = &g[R * 32 + (flip ? 15 - C * 2 : C * 2)];
                s16 dc = flip ? -1 : 1;
                u16 k;
                k = g0[0];       key[0] = k ? k ^ kx : 0;
                k = g0[16];      key[1] = k ? k ^ kx : 0;
                k = g0[dc];      key[2] = k ? k ^ kx : 0;
                k = g0[16 + dc]; key[3] = k ? k ^ kx : 0;
                anyk = (key[0] | key[1] | key[2] | key[3]) != 0;
            } else
            for (u16 b = 0; b < 4; b++) {
                u16 row = R * 2 + (b & 1), col = C * 2 + (b >> 1);
                u16 k = g[row * 16 + (flip ? 15 - col : col)];
                if (k) {
                    u8 d = dis_order[row & 3][col & 3];
                    if (d < ST->dis_hide) k = 0;
                    else {
                        if (flip) k ^= 0x80;
                        if (see || d < ST->dis_see) k |= 0x200;
                    }
                }
                key[b] = k; anyk |= k != 0;
            }
            if (!anyk) continue;
            u32 st;
            if (cx >= al && cx + 31 <= ar && cx > -8 && cx + 24 < 256)
                st = (key[0] ? block_tiles[0] : 0) | (key[1] ? block_tiles[1] : 0) | (key[2] ? block_tiles[2] : 0) | (key[3] ? block_tiles[3] : 0);
            else st = cell_states((const s16 *)band, cx, (key[0] != 0) | (key[1] != 0) << 1 | (key[2] != 0) << 2 | (key[3] != 0) << 3);
            if (!st) continue;
            u8 id = (u8)((p->li - 1) << 6 | R << 3 | C);
            u16 fi, bi;
            cell_find2(p->li, id, &fi, &bi);
            if (fi != 0xffff && ST->cell[fi].st == st && ST->cell[fi].key[0] == key[0] && ST->cell[fi].key[1] == key[1] && ST->cell[fi].key[2] == key[2] && ST->cell[fi].key[3] == key[3]) {
                if (bi != 0xffff) cell_drop(bi);
                cell_spr(p, fi, cx, cy);
                continue;
            }
            bool fresh = FALSE;
            u16 ci = bi;
            if (ci == 0xffff) {
                ci = cell_new(p->li, id, fi != 0xffff);
                fresh = ci != 0xffff;
                if (!fresh) ci = fi;
            }
            if (ci == 0xffff) { ST->bg_fail = ST->cell_wait = TRUE; continue; }
            typeof(ST->cell[0]) *cl = &ST->cell[ci];
            u16 base = pool_tile(cl->slot);
            bool ok = TRUE;
            u32 dirty = fresh ? (st | st >> 1) & 0x55555555UL : cell_dirty(cl, st, key);
            u16 need = tiles_in(dirty);
            if (stage + need * 32 > (ci != fi ? COMPOSE_MAX * 256 : min(COMPOSE_MAX * 256, ST->composed * 256 + CELL_TILES * 32))) {
                if (ST->cell_rot == 0xff) ST->cell_rot = R;
                if (DBG) dbg_anim_drop[2]++;
                ST->cell_wait = TRUE;
                if (fresh) cell_drop(ci);
                if (fi != 0xffff) cell_spr(p, fi, cx, cy);
                continue;
            }
            if (fresh && DMA_getQueueTransferSize() + 512 <= DMA_getMaxTransferSize())
                ok = DMA_queueDma(DMA_VRAM, (void *)cell_zero, base * 32, 256, 2);
            else if (fresh) ok = FALSE;
            if (!ok) dirty = 0;
            if (dirty) {
                const u32 *cb[4] = { NULL, NULL, NULL, NULL };
                u32 shown = dirty & (st | st >> 1);
                for (u16 b = 0; b < 4; b++) if (key[b] && (shown & block_tiles[b])) cb[b] = canon_block(L, p->li, key[b] & 0x3f);
                cell_build((u32 *)(sbase + stage), cb, key, sl, sr, cx, dirty, st);
                u32 dm = dirty;
                for (u16 t = 0; dm && ok; ) {
                    if (!(dm & 1)) { dm >>= 2; t++; continue; }
                    u16 t0 = t, at = stage;
                    for (; t < 16 && (dm & 1); t++, dm >>= 2) stage += 32;
                    if (DMA_getQueueTransferSize() + (t - t0) * 32 > DMA_getMaxTransferSize() ||
                        !DMA_queueDmaFast(DMA_VRAM, sbase + at, (base + t0) * 32, (t - t0) * 16, 2)) { ok = FALSE; stage = at; }
                }
                memcpy(cl->key, key, sizeof(cl->key));
                cl->st = ok ? st : 0xffffffffUL;
                if (DBG && !ok) dbg_anim_drop[3]++;
            }
            if (!ok && ci != fi) {
                ST->cell_wait = TRUE;
                if (fi != 0xffff) cell_spr(p, fi, cx, cy);
                continue;
            }
            if (cl->bk) ST->swap |= 1UL << ci;
            cell_spr(p, ci, cx, cy);
        }
    }
    ST->composed = (stage + 255) >> 8;
    if (ST->cell_rot == 0xff) ST->cell_rot = 0;
}
u32 grid_fill(u16 *g, const u8 *s, u32 n, u8 *um);
static void grid_build(u16 k, u16 fi)
{
    typeof(ST->grid[0]) *G = &ST->grid[k - 1];
    if (G->fi == fi) return;
    G->fi = fi;
    G->rot = 0;
    u16 a = btl_frame_ptrs[fi], e = frame_end(fi);
    G->rows = grid_fill(G->g, &btl_bank_d1[a], e > a ? (u16)(e - a) >> 1 : 0, G->um);
}
#define BG_WX(li) (ST->bgw[(li) - 1] & 2)
#define BG_WY(li) (ST->bgw[(li) - 1] & 4)
static s16 grid_wrap(u16 k, s16 y0)
{
    typeof(ST->grid[0]) *G = &ST->grid[k - 1];
    u16 s = y0 > 0 && BG_WY(k) ? min((y0 + 15) >> 4, 15) : 0;
    while (G->rot != s) {
        u16 *last = DW->last;
        bool down = G->rot < s;
        if (down) {
            memcpy(last, &G->g[15 * 16], 32);
            for (u16 r = 15; r; r--) memcpy(&G->g[r * 16], &G->g[(r - 1) * 16], 32);
            memcpy(G->g, last, 32);
            G->rows = (G->rows << 1 | G->rows >> 15) & 0xffff;
            G->rot++;
        } else {
            memcpy(last, G->g, 32);
            for (u16 r = 0; r < 15; r++) memcpy(&G->g[r * 16], &G->g[(r + 1) * 16], 32);
            memcpy(&G->g[15 * 16], last, 32);
            G->rows = (G->rows >> 1 | G->rows << 15) & 0xffff;
            G->rot--;
        }
    }
    return y0 - 16 * s;
}
static bool ov_bg1(const AnimLayer *L, s16 xl, s16 y0)
{
    typeof(ST->grid[0]) *G = &ST->grid[0];
    if (G->rot) grid_wrap(1, -1);
    if ((xl & 7) || (y0 & 7)) { ST->ov_bg1 = 2; return FALSE; }
    if (ST->ov_bg1 && G->fi == ST->ov_fi && L->mid == ST->ov_mid && xl == ST->ov_x && y0 == ST->ov_y) return TRUE;
    memset(ST->ov_tl, 0, sizeof(ST->ov_tl));
    u16 n = 0, base = pool_size() + OV_EDGE;
    for (u16 i = 0; i < 256; i++) {
        u16 key = G->g[i];
        if (!key) continue;
        for (u16 k = 0; k < 4; k++) {
            u8 *sl = &ST->ov_tl[(key & 0x3f) * 4 + k];
            if (*sl) continue;
            if (n == OV_BG1) { ST->ov_bg1 = 2; return FALSE; }
            u32 d[8];
            compose_tile(d, L, key & 0x3f, FALSE, FALSE, FALSE, k);
            ov_wr((pool_tile(base + (n >> 3)) + (n & 7)) * 32, (const u16 *)d, 16);
            *sl = ++n;
        }
    }
    for (u16 i = 0; i < OV_BG1 / 8; i++) ov_tb[i] = pool_tile(base + i);
    ST->ov_fi = G->fi; ST->ov_mid = L->mid; ST->ov_x = xl; ST->ov_y = y0;
    ST->ov_bg1 = 3;
    ST->ov_dirty = TRUE;
    return TRUE;
}
#if BTL_PLANE_FX

#define PF_KEEP 16
#define PF_GROW 4
#define PF_VT 32
#define PF_MAP_ROOM 1536
static u32 pf_nz, pf_mv, pf_mnz;
#define PF_NONE 0xff
#define PF_SLOTS 254
_Static_assert(152 * 2 <= BTL_SCROLL_SIZE, "the plane layer's line scroll area");
_Static_assert(ESPER_BUF_TILES * 32 + PF_SH_BYTES + sizeof(DwScratch) <= ARENA_SIZE - MON_CACHE, "the plane layer's state in the arena's tail");
static u8 *pf_tab(u16 i) { return arena + MON_CACHE + i * 256; }
#define pf_wtab ((u16 (*)[4])(arena + PF_WT_AT))
static u8 pf_wc[8] __attribute__((aligned(4)));
static const u8 *pf_wcur;
static u8 pf_ta[2 * MAPS_N];
static u8 pf_tid[PF_NT], pf_tuse[PF_NT];
static u32 pf_sig[PF_NT][2];
typedef struct {
    const u16 *gr; u16 *dr; const u16 *sh;
    const u8 *wl, *wr, *ps;
    u8 *cur, *cur2;
    const u16 *vt, *et;
    u32 *ew; const u32 *eu;
    u8 *stage, *composed;
    const u32 *cb; u32 *rs;
    s32 room; s16 qroom;
    u16 rv, rn, ck;
    u8 cgn, su, ecur, en, ecells, ekeep;
    u16 st;
    s16 hxr; u16 d, qy;
    s16 ja, jb, wa, wz, ka, kb;
    u16 fl, attr, ecnt;
    const u8 *cgen; const AnimLayer *L;
    const u8 *qt;
    u16 key, k, s; u8 cmax, pad;
    const u8 *cbi; u16 *ckey, *cused;
    const u32 *canon0; u16 li6, frame;
} PfRow;
#ifndef offsetof
#define offsetof(t, f) __builtin_offsetof(t, f)
#endif
_Static_assert(offsetof(PfRow, room) == 64 && offsetof(PfRow, cgn) == 76 && offsetof(PfRow, st) == 82 &&
               offsetof(PfRow, ja) == 90 && offsetof(PfRow, fl) == 102 && offsetof(PfRow, cgen) == 108 &&
               offsetof(PfRow, qt) == 116 && offsetof(PfRow, cmax) == 126 &&
               offsetof(PfRow, cbi) == 128 && offsetof(PfRow, canon0) == 140 && offsetof(PfRow, frame) == 146, "PfRow: cellcopy.s's PR_ offsets");
static PfRow PR;
#define pf_cur PR.cur
#define pf_cur2 PR.cur2
static u8 pf_tgen;
#define pf_hs ((s16 *)btl_scroll_ram())
u16 pf_vt[PF_VT];
static u8 pf_vn;
#define PF_EN 12
_Static_assert(PF_EN * 16 == 192, "cellcopy.s PF_ESLOTS / PF_EWORDS");
static u16 pf_et[2 * PF_EN];
static bool pf_eres;
static u32 pf_eu[2 * PF_EN / 4], pf_ew[2 * PF_EN / 4];
#define pf_en PR.en
#define pf_ecur PR.ecur
#define pf_ps ((u8 (*)[16])(mode_ram.b.gfx + SCR_PS))
_Static_assert(SCR_PS + PF_ROWS * 16 <= SCR_FREE && SCR_FREE <= 768, "pf_ps: before the gauges");
static u32 pf_sok;
#ifndef PF_EREUSE
#define PF_EREUSE 1
#endif
#ifndef PF_EALT
#define PF_EALT 255
#endif
static u8 pf_ealt;
#define pf_ecells PR.ecells
#define pf_ck PR.ck
#define pf_cb PR.cb
#define pf_cgn PR.cgn
static u8 pf_cbi[64];
static u16 pf_n;
static u16 pf_T;
static u16 pf_kbase; static const u8 *pf_kblk; static u8 pf_kf;
static u8 pf_li;
static u8 pf_on;
static bool pf_drawn, pf_full, pf_pend;
static u8 pf_gen;
static s16 pf_hx;
static s16 pf_ox;
static bool pf_mir;
#include "fx_path.h"
#define PF_AUTO 3
static u8 pf_path = PF_AUTO;
static bool pf_yhold;
static bool pf_nowrap;
static bool pf_hr;
static u32 pf_hsig = 0xffffffffUL;
static u16 pf_vs;
#define pf_rs PR.rs
#define pf_rv PR.rv
#define pf_rn PR.rn
#define pf_su PR.su
static struct { u16 fi, rows; s16 ox, c, xl, y0; u8 flip, gen, bar, tg, li, cg, win; u16 n, wk; } pf_last;
#ifndef PF_SPLIT
#define PF_SPLIT 1
#endif
#ifndef PF_SPLIT_N
#define PF_SPLIT_N 3
#endif
#ifndef PF_SPLIT_MIN
#define PF_SPLIT_MIN 160
#endif
#ifndef PF_SLICE_END
#define PF_SLICE_END 200
#endif
typedef struct {
    const AnimLayer *L; const u16 *g;
    u16 grows, prev, cells, bytes, est, done, t0, vs;
    s16 ox, y0, hx;
    u8 on, r, k, li, wkeep;
    bool flip, dith, clear, win, eskip, epend, ok, hr, pair;
} PfSplit;
static void pf_sabort(void);
static PfSplit PS;
static u8 pf_plo[PF_ROWS + 1][2], pf_phi[PF_ROWS + 1][2];
static u32 pf_pmir;
static u16 pf_est;
static u16 pf_st0, pf_sbud;
static s16 pf_shx; static bool pf_shr, pf_spair;
#ifndef PF_SHAPE_N
#define PF_SHAPE_N 3
#endif
static u16 pf_cutvt; static bool pf_cutv;
static bool pf_sran;
static const s8 *pf_kwt; static u8 pf_kwph;
static bool pf_due(void) { return !pf_sran && (PF_SHAPE_N <= 1 || !pf_cutv || (u16)((u16)vtimer - pf_cutvt) >= PF_SHAPE_N); }
static u16 pf_now(void) { return (u16)mulu_hw((u16)vtimer, 262) + PROF_LINE(); }
u16 dbg_pf[20] DBG_RAM;
u16 dbg_pfs[4] DBG_RAM;
bool btl_plane_fx_on(void) { return pf_on != 0; }
static u16 pf_vtile(u16 s) { return pf_vt[s >> 3] + (s & 7); }
static void pf_flush_run(void)
{
    if (!pf_rn) return;
    DMA_queueDma(DMA_VRAM, pf_rs, pf_rv * 32, pf_rn * 16, 2);
    pf_rn = 0;
}
static bool pf_grow(void)
{
    if (!pf_res) pf_T = pool_size();
    if (pf_vn + PF_GROW > PF_VT || pool_size() < ST->esp_res + PF_KEEP + PF_GROW) return FALSE;
    for (u16 i = 0; i < PF_GROW; i++) {
        u16 e = pf_T - 1 - pf_res - i;
        cache_evict(e);
        ST->cache[e].key = 0;
        pf_vt[pf_vn + i] = pool_tile(e);
    }
    pf_res += PF_GROW; pf_vn += PF_GROW;
    ST->bg_dirty = ST->bg_d1 = TRUE;
    return TRUE;
}
static bool pf_egrow(void)
{
    if (pf_eres) return TRUE;
    if (!pf_res) pf_T = pool_size();
    if (pool_size() < ST->esp_res + PF_KEEP + 2 * PF_EN) return FALSE;
    for (u16 i = 0; i < 2 * PF_EN; i++) {
        u16 e = pf_T - 1 - pf_res - i;
        cache_evict(e);
        ST->cache[e].key = 0;
        pf_et[i] = pool_tile(e);
    }
    pf_res += 2 * PF_EN;
    pf_eres = TRUE; pf_en = 0; memset(pf_eu, 0, sizeof(pf_eu)); memset(pf_ew, 0, sizeof(pf_ew)); pf_sok = 0;
    ST->bg_dirty = ST->bg_d1 = TRUE;
    return TRUE;
}
static void pf_forget(void)
{
    memset(pf_ta, 0xff, sizeof(pf_ta));
    memset(pf_tid, 0xff, sizeof(pf_tid));
    pf_cur = pf_cur2 = NULL; pf_wcur = NULL;
    pf_n = 0;
    pf_last.n = 0xffff;
    pf_tgen++;
}
static u8 *pf_table1(const AnimLayer *L, u8 odd)
{
    u8 m = L->mid & (MAPS_N - 1), id = m + odd, t = pf_ta[id];
    u32 a = L->mids[m], b = L->midb[m];
    if (t != 0xff && pf_sig[t][0] == a && pf_sig[t][1] == b) {
        pf_tuse[t] = (u8)ST->frame_no;
        return pf_tab(t);
    }
    if (t == 0xff) {
        u8 age = 0;
        for (u16 i = 0; i < PF_NT; i++) {
            if (pf_tid[i] == 0xff) { t = i; break; }
            u8 g = (u8)ST->frame_no - pf_tuse[i];
            if (t == 0xff || g > age) { age = g; t = i; }
        }
        if (pf_tid[t] != 0xff) pf_ta[pf_tid[t]] = 0xff;
        pf_ta[id] = t; pf_tid[t] = id;
    }
    pf_sig[t][0] = a; pf_sig[t][1] = b;
    pf_tuse[t] = (u8)ST->frame_no;
    memset(pf_tab(t), 0, 256);
    if (pf_wcur == pf_tab(t)) pf_wcur = NULL;
    pf_tgen++;
    if (DBG) dbg_pf[10]++;
    return pf_tab(t);
}
WARM_O2 static void pf_table(const AnimLayer *L, bool dith)
{
    u8 *c = pf_table1(L, 0), *c2 = dith ? pf_table1(L, MAPS_N) : NULL;
    if (c != pf_cur || c2 != pf_cur2) { pf_cur = c; pf_cur2 = c2; pf_tgen++; }
}
void btl_pf_bg_loaded(void)
{
    pf_sabort();
    pf_forget();
}
void btl_pf_esper_buf(void)
{
    pf_sabort();
    pf_forget();
}
static void pf_oval_end(void)
{
    memset(pf_sh, 0, PF_SH_BYTES);
    pf_nz = pf_mv = pf_mnz = 0;
    PS.on = 0; pf_pmir = 0;
    pf_forget();
}
static void pf_init(void)
{
    memset(pf_sh, 0, PF_SH_BYTES);
    pf_nz = pf_mv = pf_mnz = 0; pf_on = pf_res = pf_vn = 0; pf_eres = FALSE; pf_full = pf_pend = FALSE;
    pf_forget(); pf_kblk = NULL; pf_kf = 0xff; pf_ck = 0xffff;
    pf_hsig = 0xffffffffUL; pf_vs = 0; pf_gen = btl_bar_gen; pf_rn = pf_su = 0;
    PS.on = 0; pf_pmir = 0; pf_cutv = FALSE; pf_est = 0; pf_shx = 0; pf_shr = pf_spair = FALSE;
    btl_pb_on = 0; pb_li = 0;
    eb = eb_mode = 0;
}
static bool pf_flushed;
static u8 pf_tile(const AnimLayer *L, u16 blk, u16 q, bool dith, bool odd)
{
    if (pf_flushed || ST->composed >= COMPOSE_MAX || DMA_getQueueSize() + 2 > DMA_QUEUE_SIZE_DEFAULT - 24 ||
        DMA_getQueueTransferSize() + (pf_rn + 1) * 32 + PF_MAP_ROOM > DMA_getMaxTransferSize()) return 0;
    u32 *b = (u32 *)(btl_stage() + ST->composed * 256) + pf_su * 8;
    compose_tile(b, L, blk, odd, FALSE, dith, odd ? q ^ 2 : q);
    if (DBG) dbg_pf[11]++;
    if (!(b[0] | b[1] | b[2] | b[3] | b[4] | b[5] | b[6] | b[7])) return PF_NONE;
    if (pf_n >= PF_SLOTS || (pf_n == pf_vn * 8 && !pf_grow())) {
        u16 used = 0;
        for (u16 i = 0; i < PF_NT; i++) used += pf_tid[i] != 0xff;
        if (used <= 1) { pf_full = TRUE; return 0; }
        pf_forget(); pf_table(L, dith);
        pf_flushed = TRUE;
        if (DBG) dbg_pf[12]++;
        return 0;
    }
    u16 s = pf_n++, vt = pf_vtile(s);
    if (pf_rn && vt == pf_rv + pf_rn && b == pf_rs + pf_rn * 8) pf_rn++;
    else { pf_flush_run(); pf_rs = b; pf_rv = vt; pf_rn = 1; }
    if (++pf_su == 8) { pf_su = 0; ST->composed++; }
    return s + 1;
}
static u16 pf_wcls(const WinRow *b, s16 x0)
{
    s16 x1 = x0 + 7;
    if (x0 < 0) x0 = 0;
    if (x1 > 255) x1 = 255;
    if (x1 < x0 || b->any_l > b->any_r || x1 < b->any_l || x0 > b->any_r) return 0;
    return x0 >= b->all_l && x1 <= b->all_r ? 1 : 2;
}
u32 edge_tile(u32 *d, const u32 *src, s16 step, u16 fl, const u8 *sl, const u8 *sr, s16 x);
bool cut_same(const u8 *a, const u8 *sl, const u8 *sr, s16 x0);
static u16 pf_eslot(u16 e)
{
    u16 vt = e & 0x7ff;
    for (u16 i = 0; i < 2 * PF_EN; i++) if ((u16)(vt - pf_et[i]) < 8) return i * 8 + vt - pf_et[i];
    return 0xffff;
}
static void pf_canon1(const AnimLayer *L, u16 ck)
{
    u8 li = layer_no(L), ci = pf_cbi[ck];
    if (ci && ST->canon_key[ci - 1] == (0x8000 | li << 6 | ck)) {
        pf_cb = ST->canon[ci - 1]; ST->canon_used[ci - 1] = ST->frame_no;
    } else {
        pf_cb = canon_block(L, li, ck);
        pf_cbi[ck] = (pf_cb - ST->canon[0]) / 32 + 1;
    }
    pf_ck = ck; pf_cgn = canon_gen;
}
static u16 pf_edge(const AnimLayer *L, u16 key, u16 k, u16 qy, s16 x0, const u8 *sl, const u8 *sr, bool dith)
{
    if (ST->composed >= COMPOSE_MAX || DMA_getQueueSize() + 2 > DMA_QUEUE_SIZE_DEFAULT - 24 ||
        DMA_getQueueTransferSize() + (pf_rn + 1) * 32 + PF_MAP_ROOM > DMA_getMaxTransferSize()) return 0xffff;
    u16 s = 0xffff;
    for (u16 w = pf_ecur >> 5, bit = pf_ecur & 31; w < 2 * PF_EN / 4; w++, bit = 0) {
        u32 f = ~(pf_eu[w] | pf_ew[w]) >> bit;
        if (f) { while (!(f & 1)) { f >>= 1; bit++; } s = w * 32 + bit; break; }
    }
    if (s == 0xffff) return 0xffff;
    u32 *b = (u32 *)(btl_stage() + ST->composed * 256) + pf_su * 8;
    u16 ck = key & 0x3f;
    if (ck != pf_ck || canon_gen != pf_cgn) pf_canon1(L, ck);
    u16 h = key >> 7 & 1, v = key >> 6 & 1;
    const u32 *src = pf_cb + ((k ^ h) * 2 + (qy ^ v)) * 8 + (v ? 7 : 0);
    if (DBG) dbg_pf[16]++;
    if (!edge_tile(b, src, v ? -4 : 4, h | (dith ? 2 : 0), sl, sr, x0)) return 0;
    pf_ew[s >> 5] |= 1UL << (s & 31);
    pf_ecur = s + 1; pf_en++;
    u16 vt = pf_et[s >> 3] + (s & 7);
    if (pf_rn && vt == pf_rv + pf_rn && b == pf_rs + pf_rn * 8) pf_rn++;
    else { pf_flush_run(); pf_rs = b; pf_rv = vt; pf_rn = 1; }
    if (++pf_su == 8) { pf_su = 0; ST->composed++; }
    return TILE_ATTR_FULL(EFF_PAL, 1, 0, 0, vt);
}
extern const s8 bg_vwave_tab[14][32];
static const s8 *pf_wt; static u8 pf_wph;
#ifndef PF_WAVE2
#define PF_WAVE2 1
#endif
static bool pf_wpair;
#ifndef PF_WAVE_HOLD
#define PF_WAVE_HOLD 0
#endif
static const s8 *pf_hwt; static u8 pf_hwph;
#define PF_WL(l) (pf_spair ? (l) & ~1 : (l))
static void pf_wave(u8 li)
{
    u8 k = li == 1 ? 0 : 1, a = ST->lw_sa[k];
    pf_wt = NULL;
    if (ST->lw_type[k] == (k ? 7 : 6) && a != 0xff && a && ST->cshape != 4) {
        pf_wt = bg_vwave_tab[a / 2 - 1 + ((ST->see_through & ~ST->see_dith) >> li & 1 ? 7 : 0)]; pf_wph = ST->lw_sp[k];
    }
}
#ifndef PF_HSASM
#define PF_HSASM 1
#endif
void pf_hsfill(s16 *hs, s16 hx, const s8 *wt, u16 ph, u16 pair);
#ifdef PF_MAPCHK
u16 dbg_mapchk[8];
#endif
static void pf_hscroll(s16 hx, bool hr)
{
    u8 c0, c1;
    bool bar = btl_bar_cols(&c0, &c1);
    u32 sig = (hx & 0xff) | bar << 8 | hr << 9 | (u32)pf_spair << 10 | (hr ? (u32)ST->hrand_t << 16 : 0) |
              (pf_hwt ? (u32)(((pf_hwt - bg_vwave_tab[0]) / 32 + 1) << 5 | pf_hwph) << 24 : 0);
    if (sig == pf_hsig) return;
    if (DMA_getQueueSize() + 1 > DMA_QUEUE_SIZE_DEFAULT - 8) { pf_pend = TRUE; return; }
#if PF_HSASM
    if (pf_hwt && !hr) pf_hsfill(pf_hs, hx, pf_hwt, pf_hwph, pf_spair);
    else
#endif
    for (u16 l = 0; l < 152; l++) {
        s16 v = hx;
        if (hr) v += (u8)(ST->hrand_t * (rng_tbl[l + 1] & 0x80 ? 8 : 2) + 1 - rng_tbl[l]);
        if (pf_hwt) v -= pf_hwt[(pf_hwph + PF_WL(l)) & 31];
        pf_hs[l] = v;
    }
#ifdef PF_MAPCHK
    if (PF_HSASM && pf_hwt && !hr) {
        u16 bad = 0;
        for (u16 l = 0; l < 152; l++) if (pf_hs[l] != (s16)(hx - pf_hwt[(pf_hwph + PF_WL(l)) & 31])) bad = 1;
        dbg_mapchk[4]++; dbg_mapchk[5] += bad;
    }
#endif
    if (bar) memset(&pf_hs[8], 0, 32 * 2);
    VDP_setHorizontalScrollLine(BG_A, 0, pf_hs, 152, DMA_QUEUE);
    pf_hsig = sig;
}
static void pf_vscroll(u16 v)
{
    if (v == pf_vs) return;
    if (DMA_getQueueSize() + 1 > DMA_QUEUE_SIZE_DEFAULT - 8) { pf_pend = TRUE; return; }
    pf_vs = v;
    DMA_queueDma(DMA_VSRAM, &pf_vs, 0, 1, 2);
}
static const u8 pf_q[4][2][2] = { { { 0, 2 }, { 1, 3 } }, { { 1, 3 }, { 0, 2 } }, { { 2, 0 }, { 3, 1 } }, { { 3, 1 }, { 2, 0 } } };
static inline __attribute__((always_inline)) u16 pf_whole(const AnimLayer *L, u16 key, u16 k, u16 qy, bool dith)
{
    bool odd = dith && ((key ^ key << 1) & 0x80);
    u8 *t = &(odd ? pf_cur2 : pf_cur)[(key & 0x3f) << 2];
    u8 qq = pf_q[(key >> 6) & 3][qy][k], v = t[qq];
    if (!v) {
        v = pf_tile(L, key & 0x3f, qq, dith, odd);
        if (!v) return 0xffff;
        t[qq] = v;
    }
    if (v == PF_NONE) return 0;
    return (TILE_ATTR_FULL(EFF_PAL, 1, 0, 0, 0) | (key & 0x40) << 6 | (key & 0x80) << 4 | pf_vtile(v - 1)) ^ (odd ? 0x0800 : 0);
}
#define PW_FLIP 1
#define PW_DITH 2
#define PW_EKEEP 4
#define PW_ESKIP 8
#define PW_C63 16
#define PW_LINE 32
#define PW_FULL 1
#define PW_NOTOK 2
static u16 pf_p63;
static __attribute__((noinline)) u16 pf_wrow(const AnimLayer *L, const u16 *gr, u16 *dr, const u16 *sh, const WinRow *wb,
    const u8 *wl, const u8 *wr, s16 hxr, u16 d, u16 qy, u16 r, s16 ja, s16 jb, s16 wa, s16 wz, s16 ka, s16 kb, u16 fl)
{
    u16 st = 0;
    const bool flip = fl & PW_FLIP, dith = fl & PW_DITH, ekeep = fl & PW_EKEEP, eskip = fl & PW_ESKIP;
    const u16 fx = flip ? 0x80 : 0;
    pf_p63 = 0;
    if (wz > 31) wz = 31;
    for (s16 j = (fl & PW_C63) ? jb + 1 : ja; j <= jb + 1; j++) {
        if (j == wa && wa <= wz) {
            for (j = wa; j <= wz; ) {
                if (j == ka) { memcpy(&dr[1 + ka], &sh[1 + ka], (kb - ka + 1) * 2); j = kb + 1; continue; }
                u16 ii = (j - d) & 31, i = ii >> 1, k = ii & 1;
                u16 key = gr[flip ? 15 - i : i];
                if (!key) { s16 n = j + 2 - k; j = ka > j && ka < n ? ka : n; continue; }
                key ^= fx;
                bool odd = dith && ((key ^ key << 1) & 0x80);
                u8 *t = &(odd ? pf_cur2 : pf_cur)[(key & 0x3f) << 2];
                const u8 *q = pf_q[(key >> 6) & 3][qy];
                u16 a = (TILE_ATTR_FULL(EFF_PAL, 1, 0, 0, 0) | (key & 0x40) << 6 | (key & 0x80) << 4) ^ (odd ? 0x0800 : 0);
                for (; k < 2 && j <= wz && j != ka; k++, j++) {
                    u8 v = t[q[k]];
                    if (!v) {
                        v = pf_tile(L, key & 0x3f, q[k], dith, odd);
                        if (!v) {
                            if (pf_full) return st | PW_FULL;
                            pf_pend = TRUE; st |= PW_NOTOK;
                            if (DBG) dbg_pf[5]++;
                            dr[1 + j] = sh[1 + j];
                            continue;
                        }
                        t[q[k]] = v;
                    }
                    if (v != PF_NONE) dr[1 + j] = a | pf_vtile(v - 1);
                }
            }
            j = wz;
            continue;
        }
        s16 x0 = j * 8 + hxr;
        u16 jj = j, cl;
        if (j > jb) { if (!hxr || ja) break; x0 = hxr - 8; jj = 31; j = 32; cl = pf_wcls(wb, x0); if (!cl) break; }
        else cl = j >= wa && j <= wz ? 1 : 2;
        u16 ii = (jj - d) & 31, i = ii >> 1, k = ii & 1;
        u16 key = gr[flip ? 15 - i : i];
        if (!key) continue;
        key ^= fx;
        u16 e = 0xffff;
        if (cl == 2) {
            if (!eskip) pf_ecells++;
            bool same = ekeep && j < 32 && cut_same(pf_ps[r], wl, wr, x0);
            if (same || (eskip && j < 32 && sh[1 + j])) {
                e = sh[1 + j];
                u16 s = e ? pf_eslot(e) : 0xffff;
                if (s != 0xffff) pf_ew[s >> 5] |= 1UL << (s & 31);
                dr[1 + j] = e;
                if (!same) st |= PW_NOTOK;
                continue;
            }
            if (eskip && j < 32) {
                st |= PW_NOTOK;
                if (!(wl[4] <= x0 + 4 && x0 + 4 <= wr[4])) continue;
            } else if ((e = pf_edge(L, key, k, qy, x0, wl, wr, dith)) == 0xffff) {
                if (DBG) dbg_pf[17]++;
                st |= PW_NOTOK;
                if (!(wl[4] <= x0 + 4 && x0 + 4 <= wr[4])) continue;
            }
        }
        if (e == 0xffff) {
            e = pf_whole(L, key, k, qy, dith);
            if (e == 0xffff) {
                if (pf_full) return st | PW_FULL;
                pf_pend = TRUE; st |= PW_NOTOK;
                if (DBG) dbg_pf[5]++;
                if (j < 32) { u16 s = pf_eslot(dr[1 + j] = sh[1 + j]); if (s != 0xffff) pf_ew[s >> 5] |= 1UL << (s & 31); }
                continue;
            }
        }
        if (j < 32) dr[1 + j] = e; else pf_p63 = e;
    }
    return st;
}
static void pf_budget(void)
{
    PR.room = (s32)DMA_getMaxTransferSize() - PF_MAP_ROOM - (s32)DMA_getQueueTransferSize() - (s32)pf_rn * 32;
    PR.qroom = (DMA_QUEUE_SIZE_DEFAULT - 24) - 2 - (s16)DMA_getQueueSize();
}
void __attribute__((used, noinline)) pf_aflush(void) { pf_flush_run(); pf_budget(); }
void __attribute__((used, noinline)) pf_acanon(u16 ck) { pf_canon1(PR.L, ck); }
u16 __attribute__((used, noinline)) pf_aislow(u16 key, u16 qq, u16 odd, s16 j)
{
    u8 v = pf_tile(PR.L, key & 0x3f, qq, PR.fl & PW_DITH, odd != 0);
    if (!v) {
        if (pf_full) return 0x100;
        pf_pend = TRUE; PR.st |= PW_NOTOK;
        if (DBG) dbg_pf[5]++;
        PR.dr[1 + j] = PR.sh[1 + j];
    }
    pf_budget();
    return v;
}
u16 __attribute__((used, noinline)) pf_aeslow(u16 key, u16 k, s16 x0, s16 j)
{
    if (DBG) dbg_pf[17]++;
    PR.st |= PW_NOTOK;
    if (PR.wl[4] <= x0 + 4 && x0 + 4 <= PR.wr[4]) {
        u16 e = pf_whole(PR.L, key, k, PR.qy, PR.fl & PW_DITH);
        if (e == 0xffff) {
            if (pf_full) return 1;
            pf_pend = TRUE;
            if (DBG) dbg_pf[5]++;
            u16 s = pf_eslot(PR.dr[1 + j] = PR.sh[1 + j]);
            if (s != 0xffff) pf_ew[s >> 5] |= 1UL << (s & 31);
        } else PR.dr[1 + j] = e;
    }
    pf_budget();
    return 0;
}
#ifdef PF_ASMCHK
u16 dbg_pfchk[5];
static u16 ck_dr[32], ck_n; static u32 ck_sum[64]; static u16 ck_at[64];
static u32 ck_tsum(const u32 *t) { u32 a = 0; for (u16 i = 0; i < 8; i++) a = (a << 3 | a >> 29) ^ t[i]; return a; }
static bool pf_wref(void)
{
    u32 ew[4]; memcpy(ew, pf_ew, sizeof(ew));
    u8 ecur = pf_ecur, su = pf_su, comp = ST->composed;
    s32 room = PR.room; s16 qroom = PR.qroom; u16 rn = pf_rn, rv = pf_rv; u32 *rs = pf_rs;
    const bool flip = PR.fl & PW_FLIP, dith = PR.fl & PW_DITH;
    const u16 fx = flip ? 0x80 : 0;
    ck_n = 0;
    for (s16 j = PR.ja; j <= PR.jb; j++) ck_dr[j] = 0;
    for (s16 j = PR.ja; j <= PR.jb; j++) {
        if (j == PR.wa && PR.wa <= PR.wz) {
            for (j = PR.wa; j <= PR.wz; ) {
                if (j == PR.ka) { for (s16 i = PR.ka; i <= PR.kb; i++) ck_dr[i] = PR.sh[1 + i]; j = PR.kb + 1; continue; }
                u16 ii = (j - PR.d) & 31, i = ii >> 1, k = ii & 1;
                u16 key = PR.gr[flip ? 15 - i : i];
                if (!key) { s16 n = j + 2 - k; j = PR.ka > j && PR.ka < n ? PR.ka : n; continue; }
                key ^= fx;
                bool odd = dith && ((key ^ key << 1) & 0x80);
                u8 *t = &(odd ? pf_cur2 : pf_cur)[(key & 0x3f) << 2];
                const u8 *q = pf_q[(key >> 6) & 3][PR.qy];
                u16 a = (PR.attr | (key & 0x40) << 6 | (key & 0x80) << 4) ^ (odd ? 0x0800 : 0);
                for (; k < 2 && j <= PR.wz && j != PR.ka; k++, j++) {
                    u8 v = t[q[k]];
                    if (!v) return FALSE;
                    if (v != PF_NONE) ck_dr[j] = a | pf_vtile(v - 1);
                }
            }
            j = PR.wz;
            continue;
        }
        s16 x0 = j * 8 + PR.hxr;
        u16 ii = (j - PR.d) & 31, i = ii >> 1, k = ii & 1;
        u16 key = PR.gr[flip ? 15 - i : i];
        if (!key) continue;
        key ^= fx;
        if (PR.ekeep && cut_same(PR.ps, PR.wl, PR.wr, x0)) {
            u16 e = PR.sh[1 + j]; ck_dr[j] = e;
            u16 sl = e ? pf_eslot(e) : 0xffff;
            if (sl != 0xffff) ew[sl >> 5] |= 1UL << (sl & 31);
            continue;
        }
        if (comp >= COMPOSE_MAX || qroom < 0 || room < 32) return FALSE;
        u16 sl = 0xffff;
        for (u16 w = ecur >> 5, bit = ecur & 31; w < 4; w++, bit = 0) {
            u32 f = ~(pf_eu[w] | ew[w]) >> bit;
            if (f) { while (!(f & 1)) { f >>= 1; bit++; } sl = w * 32 + bit; break; }
        }
        if (sl == 0xffff) return FALSE;
        u16 ck = key & 0x3f;
        if (ck != pf_ck || canon_gen != pf_cgn) pf_canon1(PR.L, ck);
        u16 h = key >> 7 & 1, v = key >> 6 & 1;
        const u32 *src = pf_cb + ((k ^ h) * 2 + (PR.qy ^ v)) * 8 + (v ? 7 : 0);
        u32 tb[8];
        if (!edge_tile(tb, src, v ? -4 : 4, h | (dith ? 2 : 0), PR.wl, PR.wr, x0)) { ck_dr[j] = 0; continue; }
        u32 *b = (u32 *)(PR.stage + comp * 256) + su * 8;
        ew[sl >> 5] |= 1UL << (sl & 31);
        ecur = sl + 1;
        u16 vt = pf_et[sl >> 3] + (sl & 7);
        if (rn && vt == rv + rn && b == rs + rn * 8) rn++;
        else { if (rn) qroom--; rs = b; rv = vt; rn = 1; }
        room -= 32;
        if (ck_n < 64) { ck_sum[ck_n] = ck_tsum(tb); ck_at[ck_n] = comp * 8 + su; ck_n++; }
        if (++su == 8) { su = 0; comp++; }
        ck_dr[j] = PR.attr | vt;
    }
    return TRUE;
}
static void pf_wchk(bool ok, u16 r)
{
    if (!ok || (PR.st & (PW_FULL | PW_NOTOK))) { dbg_pfchk[1]++; return; }
    dbg_pfchk[0]++;
    u16 bad = 0;
    for (s16 j = PR.ja; j <= PR.jb && !bad; j++) if (PR.dr[1 + j] != ck_dr[j]) bad = j + 1;
    for (u16 n = 0; n < ck_n && !bad; n++)
        if (ck_tsum((const u32 *)(PR.stage + ck_at[n] * 32)) != ck_sum[n]) bad = 0x100 + n;
    if (bad) { dbg_pfchk[2]++; if (!dbg_pfchk[3]) { dbg_pfchk[3] = bad; dbg_pfchk[4] = r; } }
}
#endif
#ifndef PF_ASM
#define PF_ASM 1
#endif
void pf_rowasm(PfRow *p);
static void pf_rowinit(const AnimLayer *L)
{
    PR.L = L; PR.vt = pf_vt; PR.et = pf_et; PR.ew = pf_ew; PR.eu = pf_eu; PR.stage = btl_stage();
    PR.composed = &ST->composed; PR.cgen = &canon_gen; PR.qt = &pf_q[0][0][0]; PR.cmax = COMPOSE_MAX;
    PR.attr = TILE_ATTR_FULL(EFF_PAL, 1, 0, 0, 0);
    PR.cbi = pf_cbi; PR.ckey = ST->canon_key; PR.cused = ST->canon_used; PR.canon0 = ST->canon[0];
    PR.li6 = 0x8000 | layer_no(L) << 6; PR.frame = ST->frame_no;
}
static u16 pf_wrow_a(const AnimLayer *L, const u16 *gr, u16 *dr, const u16 *sh, const WinRow *wb,
    const u8 *wl, const u8 *wr, s16 hxr, u16 d, u16 qy, u16 r, s16 ja, s16 jb, s16 wa, s16 wz, s16 ka, s16 kb, u16 fl)
{
    if (!PF_ASM || (fl & PW_ESKIP)) return pf_wrow(L, gr, dr, sh, wb, wl, wr, hxr, d, qy, r, ja, jb, wa, wz, ka, kb, fl);
    if (wz > 31) wz = 31;
    PR.gr = gr; PR.dr = dr; PR.sh = sh; PR.wl = wl; PR.wr = wr; PR.ps = pf_ps[r];
    PR.ekeep = (fl & PW_EKEEP) != 0; PR.hxr = hxr; PR.d = d; PR.qy = qy;
    PR.ja = ja; PR.jb = jb; PR.wa = wa; PR.wz = wz; PR.ka = ka; PR.kb = kb; PR.fl = fl;
    PR.st = 0; PR.ecnt = 0;
    pf_budget();
    pf_p63 = 0;
#ifdef PF_ASMCHK
    bool cok = ja <= jb && pf_wref();
#endif
    if (ja <= jb) pf_rowasm(&PR);
#ifdef PF_ASMCHK
    if (ja <= jb) pf_wchk(cok, r);
#endif
    u16 st = PR.st;
    if (DBG) dbg_pf[16] += PR.ecnt;
    if (st & PW_FULL) return st;
    if (hxr && !ja) st |= pf_wrow(L, gr, dr, sh, wb, wl, wr, hxr, d, qy, r, 0, jb, 100, 99, 0x7fff, 0, fl | PW_C63);
    return st;
}
static bool pf_held;
static u8 pf_wl[PF_ROWS + 1], pf_wr[PF_ROWS + 1];
static u32 pf_wok;
#define WM_FULL 1
#define WM_PEND 2
#define WM_MORE 4
static __attribute__((noinline)) bool pf_sstop(void) { return (u16)(pf_now() - pf_st0) >= pf_sbud; }
static __attribute__((unused)) void pf_wshift(s16 y0, bool bar)
{
    u8 *sl = DW->sl, *sr = DW->sr;
    s16 *bd = (s16 *)DW->band;
    const s8 *wt = pf_kwt;
    const bool pair = pf_wpair;
    u8 ph = pf_kwph;
    for (u16 k = 0; k < 4; k++, bd += 4) {
        s16 al = 0, ar = 255, nl = 255, nr = 0;
        bool emp = FALSE;
        for (u16 i = k * 8, e = i + 8; i < e; i++) {
            u8 a = sl[i], b = sr[i];
            if (a > b) { emp = TRUE; continue; }
            s16 y = y0 + i;
            if (y >= 0 && y < 152 && !(bar && y >= 8 && y < 40)) {
                s16 w = wt[(u8)(ph + (pair ? y & ~1 : y)) & 31], x = a + w, z = b + w;
                sl[i] = a = x < 0 ? 0 : x > 255 ? 255 : x;
                sr[i] = b = z < 0 ? 0 : z > 255 ? 255 : z;
            }
            if (a > al) al = a;
            if (b < ar) ar = b;
            if (a < nl) nl = a;
            if (b > nr) nr = b;
        }
        if (emp) { al = 255; ar = 0; }
        bd[0] = al; bd[1] = ar; bd[2] = nl; bd[3] = nr;
    }
}
#ifndef PF_WSASM
#define PF_WSASM 1
#endif
void cell_spans_w(const u8 *circ, s16 y, u8 *l, u8 *r, s16 *band, const s8 *wt, u16 ph, u16 mode);
#ifdef PF_WSCHK
u16 dbg_wschk[3];
#endif
static void pf_wspans(s16 y0, bool bar)
{
    if (!pf_kwt) { cell_spans(ST->cw, y0, DW->sl, DW->sr, (s16 *)DW->band); return; }
#if PF_WSASM
    cell_spans_w(ST->cw, y0, DW->sl, DW->sr, (s16 *)DW->band, pf_kwt, pf_kwph, (pf_wpair ? 1 : 0) | (bar ? 2 : 0));
#ifdef PF_WSCHK
    {
        u8 hl[32], hr[32]; s16 hb[16];
        memcpy(hl, DW->sl, 32); memcpy(hr, DW->sr, 32); memcpy(hb, DW->band, 32);
        cell_spans(ST->cw, y0, DW->sl, DW->sr, (s16 *)DW->band);
        pf_wshift(y0, bar);
        dbg_wschk[0]++;
        { const u8 *a = hl, *b = DW->sl; u16 bad = 0; for (u16 i = 0; i < 32; i++) bad |= (a[i] ^ b[i]) | (hr[i] ^ DW->sr[i]);
          for (u16 i = 0; i < 16; i++) bad |= hb[i] ^ ((s16 *)DW->band)[i];
          if (bad) dbg_wschk[1]++; }
    }
#endif
#else
    cell_spans(ST->cw, y0, DW->sl, DW->sr, (s16 *)DW->band);
    pf_wshift(y0, bar);
#endif
}
#ifndef PF_DIFFASM
#define PF_DIFFASM 1
#endif
typedef struct { u16 lo[2], hi[2], n, any; } PfDiff;
void pf_rowdiff(PfDiff *o, u16 *dr, u16 *sh, u16 first, u16 brow, u16 c0, u16 c1);
#ifdef PF_MAPCHK
static void pf_difftest(void)
{
    static u16 tdr[PF_W + 1] __attribute__((aligned(4))), tsh[PF_W + 2] __attribute__((aligned(4))), mdr[PF_W], msh[PF_W];
    u32 rnd = 12345;
    for (u16 t = 0; t < 600; t++) {
        rnd = rnd * 1103515245UL + 12345;
        u16 brow = t & 1, wide = t >> 1 & 1, first = t >> 2 & 1, off = t >> 3 & 1, mode = (rnd >> 20) & 3;
        u16 c0 = wide ? 1 : 7, c1 = wide ? 30 : 24;
        u16 *sh = tsh + off;
        for (u16 i = 0; i < PF_W; i++) {
            rnd = rnd * 1103515245UL + 12345;
            u16 v = rnd >> 16;
            sh[i] = mode == 0 ? v : (v & 7) ? 0 : v | 1;
            tdr[i] = (mode == 3 && i > 3 && i < 29) || (rnd >> 8 & 3) ? sh[i] : v;
        }
        for (u16 i = 0; i < PF_W; i++) { mdr[i] = tdr[i]; msh[i] = sh[i]; }
        if (brow) for (u16 j = c0; j <= c1; j++) mdr[1 + j] = msh[1 + j] = 0xffff;
        u16 clo[2] = { 1, 1 }, chi[2] = { 0, 0 }, cn = 0, cany = 0;
        for (u16 k = 0; k < (brow ? 2 : 1); k++) {
            u16 a0 = k ? c1 + 2 : first, a1 = brow && !k ? c0 : 32;
            const u16 *p = mdr + a0, *q = msh + a0, *pe = mdr + a1;
            while (p <= pe && *p == *q) { p++; q++; }
            if (p > pe) continue;
            const u16 *qe = msh + a1;
            while (*pe == *qe) { pe--; qe--; }
            clo[k] = p - mdr; chi[k] = pe - mdr; cn += chi[k] - clo[k] + 1;
        }
        if (brow) { for (u16 i = 0; i < PF_W; i++) if (i <= c0 || i > c1 + 1) cany |= mdr[i]; }
        else for (u16 i = 0; i < PF_W; i++) cany |= mdr[i];
        PfDiff D;
        pf_rowdiff(&D, tdr, sh, first, brow, c0, c1);
        bool bad = D.lo[0] != clo[0] || D.lo[1] != clo[1] || D.hi[0] != chi[0] || D.hi[1] != chi[1] || D.n != cn || (D.any != 0) != (cany != 0);
        for (u16 i = 0; i < PF_W; i++) if (mdr[i] != tdr[i] || msh[i] != sh[i]) bad = TRUE;
        dbg_mapchk[6]++; dbg_mapchk[7] += bad;
    }
}
#endif
void pf_rowcopy(u16 *d, const u16 *s, u16 n);
static u16 pf_wcells, pf_wbytes;
static __attribute__((noinline, optimize("no-unswitch-loops"))) u16 pf_wmap(const AnimLayer *L, const u16 *g, u16 grows, s16 c, s16 vs, u16 d, u16 fl,
                                             u8 wkeep, u16 r0)
{
    u8 c0 = 0, c1 = 0;
    const bool bar = btl_bar_cols(&c0, &c1);
    u16 dr[PF_W + 1] __attribute__((aligned(4))), prev = r0 ? PS.prev : 0, res = 0;
    s16 wg = -1;
    if (!r0) pf_wcells = pf_wbytes = 0;
    for (u16 r = r0; r <= PF_ROWS; r++) {
        if (PS.on && r > r0 && pf_sstop()) { PS.r = r; PS.prev = prev; return res | WM_MORE; }
        u16 *sh = pf_sh[r];
        const u32 bit = 1UL << r;
        const bool brow = bar && r >= 1 && r <= 4;
        u16 lr = (r - c) & 31;
        bool empty = r == PF_ROWS || !(grows >> (lr >> 1) & 1);
        u8 o0 = pf_wl[r], o1 = pf_wr[r];
        pf_wl[r] = 0xff; pf_wr[r] = 0;
        const WinRow *wb = NULL;
        if (!empty) {
            if ((r >> 2) != wg) {
                wg = r >> 2;
                pf_wspans(wg * 32 - vs, bar);
            }
            wb = &DW->band[r & 3];
            if (wb->any_l > wb->any_r) empty = TRUE;
        }
        if (empty && !(pf_nz & bit) && !(pf_mnz & bit) && sh[0] == prev) {
            if (r < PF_ROWS) pf_sok &= ~bit;
            prev = 0; continue;
        }
        dr[0] = prev;
        { u32 *z = (u32 *)(dr + 1); for (u16 i = 0; i < 16; i++) z[i] = 0; }
        if (DBG) dbg_pf[13]++;
        const bool sok = pf_sok & bit;
        pf_sok &= ~bit;
        u16 p63 = 0;
        if (!empty) {
            const s16 hxr = brow ? 0 : pf_hx;
            const u8 *wl = &DW->sl[(r & 3) * 8], *wr = &DW->sr[(r & 3) * 8];
            s16 ja = (wb->any_l - hxr) >> 3, jb = (wb->any_r - hxr) >> 3;
            s16 wa = (wb->all_l - hxr + 7) >> 3, wz = wb->all_r >= 255 ? 31 : (wb->all_r - 7 - hxr) >> 3;
            if (ja < 0) ja = 0;
            if (jb > 31) jb = 31;
            if (wa < 0) wa = 0;
            if (pf_nowrap) {
                const s16 e = PS.ox + 31;
                if (ja < PS.ox) ja = PS.ox;
                if (jb > e) jb = e;
                if (wa < ja) wa = ja;
                if (wz > jb) wz = jb;
            }
            u8 n0 = 0xff, n1 = 0;
            if (wa <= wz) { n0 = wa; n1 = wz; }
            s16 ka = 0x7fff, kb = 0;
            if (wkeep && (pf_wok & bit)) { ka = max(wa, o0); kb = min(wz, o1); if (ka > kb) ka = 0x7fff; }
            u16 st = ja > jb ? 0 : pf_wrow_a(L, &g[(lr >> 1) * 16], dr, sh, wb, wl, wr, hxr, d, lr & 1, r, ja, jb, wa, wz, ka, kb,
                               fl | (PF_EREUSE && wkeep >= 2 && sok ? PW_EKEEP : 0) | (pf_kwt && !pf_wpair ? PW_LINE : 0));
            if (st & PW_FULL) return res | WM_FULL;
            p63 = ja > jb ? 0 : pf_p63;
            pf_wl[r] = n0; pf_wr[r] = n1;
            pf_wok |= bit;
            if (!(st & PW_NOTOK) && r < PF_ROWS) {
                u16 *q = (u16 *)pf_ps[r];
                const u16 *a = (const u16 *)wl, *b = (const u16 *)wr;
                q[0] = a[0]; q[1] = a[1]; q[2] = a[2]; q[3] = a[3]; q[4] = b[0]; q[5] = b[1]; q[6] = b[2]; q[7] = b[3];
                pf_sok |= bit;
            }
        }
#if PF_DIFFASM
        prev = p63;
        PfDiff D;
#ifdef PF_MAPCHK
        u16 cdr[PF_W], csh[PF_W], cn = 0, clo[2] = { 1, 1 }, chi[2] = { 0, 0 }, cany = 0;
        for (u16 i = 0; i < PF_W; i++) { cdr[i] = dr[i]; csh[i] = sh[i]; }
        if (brow) for (u16 j = c0; j <= c1; j++) cdr[1 + j] = csh[1 + j] = 0xffff;
        for (u16 k = 0; k < (brow ? 2 : 1); k++) {
            u16 a0 = k ? c1 + 2 : (r ? 0 : 1), a1 = brow && !k ? c0 : 32;
            const u16 *p = cdr + a0, *q = csh + a0, *pe = cdr + a1;
            while (p <= pe && *p == *q) { p++; q++; }
            if (p > pe) continue;
            const u16 *qe = csh + a1;
            while (*pe == *qe) { pe--; qe--; }
            clo[k] = p - cdr; chi[k] = pe - cdr; cn += chi[k] - clo[k] + 1;
        }
        if (brow) { for (u16 i = 0; i < PF_W; i++) if (i <= c0 || i > c1 + 1) cany |= cdr[i]; }
        else for (u16 i = 0; i < PF_W; i++) cany |= cdr[i];
#endif
        pf_rowdiff(&D, dr, sh, r ? 0 : 1, brow, c0, c1);
#ifdef PF_MAPCHK
        dbg_mapchk[0]++; if (brow) dbg_mapchk[3]++;
        if (D.lo[0] != clo[0] || D.lo[1] != clo[1] || D.hi[0] != chi[0] || D.hi[1] != chi[1] || D.n != cn || (D.any != 0) != (cany != 0)) {
            if (!dbg_mapchk[2]) dbg_mapchk[2] = r + 1;
            dbg_mapchk[1]++;
        }
        for (u16 i = 0; i < PF_W; i++) if (cdr[i] != dr[i]) { dbg_mapchk[1]++; break; }
#endif
        const u16 n = D.n;
        if (!n && !brow) continue;
        if (n) {
            u16 b = n * 2;
            if (!PS.on && (DMA_getQueueSize() + 3 > DMA_QUEUE_SIZE_DEFAULT - 8 ||
                DMA_getQueueTransferSize() + pf_rn * 32 + b > DMA_getMaxTransferSize())) {
                pf_pend = TRUE; res |= WM_PEND;
                if (r < PF_ROWS) pf_sok &= ~bit;
                break;
            }
            for (u16 k = 0; k < 2; k++) {
                if (D.lo[k] > D.hi[k]) continue;
                u16 m = D.hi[k] - D.lo[k] + 1;
                pf_rowcopy(&sh[D.lo[k]], &dr[D.lo[k]], m);
#ifdef PF_MAPCHK
                for (u16 i = D.lo[k]; i <= D.hi[k]; i++) csh[i] = cdr[i];
#endif
                if (PS.on) { pf_plo[r][k] = D.lo[k]; pf_phi[r][k] = D.hi[k]; continue; }
                DMA_queueDma(DMA_VRAM, &sh[D.lo[k]], bga_addr + ((r << planeWidthSft) - 1 + D.lo[k]) * 2, m, 2);
                if (DBG) dbg_pf[14]++;
            }
            pf_wcells += n;
            pf_mv &= ~bit;
            pf_wbytes += b;
        }
#ifdef PF_MAPCHK
        for (u16 i = 0; i < PF_W; i++) if (csh[i] != sh[i]) { dbg_mapchk[1]++; break; }
#endif
        if (D.any) pf_nz |= bit; else pf_nz &= ~bit;
#else
        if (brow) for (u16 j = c0; j <= c1; j++) dr[1 + j] = sh[1 + j] = 0xffff;
        prev = p63;
        u16 lo[2] = { 1, 1 }, hi[2] = { 0, 0 }, n = 0;
        for (u16 k = 0; k < (brow ? 2 : 1); k++) {
            u16 a0 = k ? c1 + 2 : (r ? 0 : 1), a1 = brow && !k ? c0 : 32;
            const u16 *p = dr + a0, *q = sh + a0, *pe = dr + a1;
            while (p <= pe && *p == *q) { p++; q++; }
            if (p > pe) continue;
            const u16 *qe = sh + a1;
            while (*pe == *qe) { pe--; qe--; }
            lo[k] = p - dr; hi[k] = pe - dr;
            n += hi[k] - lo[k] + 1;
        }
        if (!n && !brow) continue;
        if (n) {
            u16 b = n * 2;
            if (!PS.on && (DMA_getQueueSize() + 3 > DMA_QUEUE_SIZE_DEFAULT - 8 ||
                DMA_getQueueTransferSize() + pf_rn * 32 + b > DMA_getMaxTransferSize())) {
                pf_pend = TRUE; res |= WM_PEND;
                if (r < PF_ROWS) pf_sok &= ~bit;
                break;
            }
            for (u16 k = 0; k < 2; k++) {
                if (lo[k] > hi[k]) continue;
                u16 m = hi[k] - lo[k] + 1;
                for (u16 *q = &sh[lo[k]], *p = &dr[lo[k]], *e = q + m; q < e; ) *q++ = *p++;
                if (PS.on) { pf_plo[r][k] = lo[k]; pf_phi[r][k] = hi[k]; continue; }
                DMA_queueDma(DMA_VRAM, &sh[lo[k]], bga_addr + ((r << planeWidthSft) - 1 + lo[k]) * 2, m, 2);
                if (DBG) dbg_pf[14]++;
            }
            pf_wcells += n;
            pf_mv &= ~bit;
            pf_wbytes += b;
        }
        u16 any = 0;
        if (brow) { for (u16 i = 0; i < PF_W; i++) if (i <= c0 || i > c1 + 1) any |= dr[i]; }
        else for (const u16 *p = dr, *e = dr + PF_W; p < e; p++) any |= *p;
        if (any) pf_nz |= bit; else pf_nz &= ~bit;
#endif
    }
    return res;
}
static __attribute__((noinline, optimize("Os"))) void pf_schunk(void)
{
    pf_st0 = pf_now();
    if (PS.k + 1 >= PF_SPLIT_N) { pf_sbud = 0xffff; return; }
    s16 dl = PF_SLICE_END - (s16)PROF_LINE();
    u16 left = PS.est > PS.done ? PS.est - PS.done : 0, sh = divu_hw(left, PF_SPLIT_N - PS.k);
    pf_sbud = dl > (s16)sh ? (u16)dl : sh;
}
static __attribute__((noinline, optimize("Os"))) bool pf_scommit(void)
{
    u16 q = 0, b = 0;
    for (u16 r = 0; r <= PF_ROWS; r++) {
        for (u16 k = 0; k < 2; k++) if (pf_plo[r][k] <= pf_phi[r][k]) { q++; b += (pf_phi[r][k] - pf_plo[r][k] + 1) * 2; }
        if (pf_pmir >> r & 1) { q++; b += 62; }
    }
    if (DMA_getQueueSize() + q + 2 > DMA_QUEUE_SIZE_DEFAULT - 8 || DMA_getQueueTransferSize() + b > DMA_getMaxTransferSize()) {
        if (DBG) dbg_pfs[1]++;
        return FALSE;
    }
    for (u16 r = 0; r <= PF_ROWS; r++) {
        u16 *sh = pf_sh[r];
        for (u16 k = 0; k < 2; k++) {
            u16 lo = pf_plo[r][k], hi = pf_phi[r][k];
            if (lo > hi) continue;
            DMA_queueDma(DMA_VRAM, &sh[lo], bga_addr + ((r << planeWidthSft) - 1 + lo) * 2, hi - lo + 1, 2);
            if (DBG) dbg_pf[14]++;
        }
        if (pf_pmir >> r & 1) DMA_queueDma(DMA_VRAM, &sh[1], bga_addr + ((r << planeWidthSft) + 32) * 2, 31, 2);
    }
    if (DBG && b > dbg_pf[7]) dbg_pf[7] = b;
    pf_pmir = 0;
    if (PS.win) for (u16 w = 0; w < 2 * PF_EN / 4; w++) pf_eu[w] = pf_ew[w] | (PS.epend || !PS.ok ? pf_eu[w] : 0);
    else if (!PS.epend && PS.ok) memset(pf_eu, 0, sizeof(pf_eu));
    PS.on = 0;
    if (PF_WAVE_HOLD && PS.win) { pf_hwt = pf_kwt; pf_hwph = pf_kwph; } else { pf_hwt = pf_wt; pf_hwph = pf_wph; }
    if (pf_last.tg == pf_tgen) pf_last.n = pf_n;
    pf_shx = PS.hx; pf_shr = PS.hr; pf_spair = PS.pair;
    pf_hscroll(pf_shx, pf_shr);
    pf_vscroll(PS.vs);
    return TRUE;
}
static __attribute__((noinline, optimize("Os"))) void pf_sabort(void)
{
    if (!PS.on) return;
    for (u16 r = 0; r <= PF_ROWS; r++) {
        const u32 bit = 1UL << r;
        bool any = FALSE;
        for (u16 k = 0; k < 2; k++) {
            u16 lo = pf_plo[r][k], hi = pf_phi[r][k];
            if (lo > hi) continue;
            for (u16 i = lo; i <= hi; i++) pf_sh[r][i] = 0xffff;
            any = TRUE;
        }
        if (any) { pf_nz |= bit; pf_wok &= ~bit; pf_sok &= ~bit; }
        if (pf_pmir & bit) { pf_mv &= ~bit; pf_mnz |= bit; }
    }
    if (PS.win) for (u16 w = 0; w < 2 * PF_EN / 4; w++) pf_eu[w] |= pf_ew[w];
    pf_pmir = 0;
    PS.on = 0;
    pf_last.n = 0xffff;
    pf_pend = TRUE;
    if (DBG) dbg_pfs[2]++;
}
typedef struct { const u8 *t; u16 attr; u8 q[2]; } PfFlip;
_Static_assert(sizeof(PfFlip) == 8 && PF_NONE == 255, "pty_draw.s pf_cells");
u32 pf_cells(u16 *dr, const u16 *gr, const PfFlip *f, u32 x, s32 step);
u32 pf_have(const u16 *gr, const PfFlip *f);
static __attribute__((noinline, optimize("Os"))) void pf_flips(PfFlip *f, u16 qy, bool flip, bool dith)
{
    for (u16 i = 0; i < 4; i++, f++) {
        u16 k = flip ? i ^ 2 : i;
        bool odd = dith && (k == 1 || k == 2);
        f->t = odd ? pf_cur2 : pf_cur;
        f->attr = (TILE_ATTR_FULL(EFF_PAL, 1, 0, 0, 0) | (k & 1) << 12 | (k & 2) << 10) ^ (odd ? 0x0800 : 0);
        f->q[0] = pf_q[k][qy][0]; f->q[1] = pf_q[k][qy][1];
    }
}
static __attribute__((noinline)) bool pf_map(const AnimLayer *L, const u16 *g, u16 grows, s16 ox, s16 y0, bool flip, bool dith, u8 wkeep, u16 r0)
{
    if (!r0) {
        pf_en = pf_ecur = 0; memset(pf_ew, 0, sizeof(pf_ew)); pf_rowinit(L);
#ifdef PF_MAPCHK
        if (!dbg_mapchk[6]) pf_difftest();
#endif
        if (!wkeep) pf_wok = 0;
        if (wkeep < 2) pf_sok = 0;
        bool eskip = wkeep && pf_ecells >= PF_EALT && (pf_ealt ^= 1);
        if (!eskip) pf_ecells = 0;
        PS.L = L; PS.g = g; PS.grows = grows; PS.ox = ox; PS.y0 = y0; PS.flip = flip; PS.dith = dith; PS.clear = FALSE;
        PS.win = TRUE; PS.wkeep = wkeep; PS.eskip = eskip; PS.epend = FALSE;
        PS.on = 0;
        if (PF_SPLIT && pf_est >= PF_SPLIT_MIN) {
            PS.on = 1; PS.k = 0; PS.done = 0; PS.est = pf_est;
            memset(pf_plo, 0xff, sizeof(pf_plo)); memset(pf_phi, 0, sizeof(pf_phi)); pf_pmir = 0;
            pf_schunk();
            if (DBG) dbg_pfs[0]++;
        }
        PS.t0 = pf_now();
    }
    const s16 vs = (-PS.y0) & 7;
    u16 f = pf_wmap(PS.L, PS.g, PS.grows, (PS.y0 + vs) >> 3, vs, (u16)PS.ox & 31,
                    (PS.flip ? PW_FLIP : 0) | (PS.dith ? PW_DITH : 0) | (PS.eskip ? PW_ESKIP : 0), PS.wkeep, r0);
    pf_flush_run();
    if (pf_su) { pf_su = 0; ST->composed++; }
    if (PS.on) PS.done += (u16)(pf_now() - pf_st0);
    if (f & WM_MORE) { PS.k++; return TRUE; }
    const bool ok = !(f & WM_FULL), epend = (f & WM_PEND) != 0;
    if (DBG && pf_wcells && ok) { dbg_pf[8]++; dbg_pf[9] += pf_wcells; }
    if (PS.on) {
        pf_est = PS.done;
        PS.ok = ok; PS.epend = epend; PS.on = 2;
        if (!ok) { pf_sabort(); return FALSE; }
        pf_scommit();
        return TRUE;
    }
    pf_est = pf_now() - PS.t0;
    for (u16 w = 0; w < 2 * PF_EN / 4; w++) pf_eu[w] = pf_ew[w] | (epend || !ok ? pf_eu[w] : 0);
    if (DBG) {
        if (pf_en > dbg_pf[19]) dbg_pf[19] = pf_en;
        if (pf_wcells > dbg_pf[6]) dbg_pf[6] = pf_wcells;
        if (pf_wbytes > dbg_pf[7]) dbg_pf[7] = pf_wbytes;
    }
    return ok;
}
u32 pf_pcells(u16 *dr, const u16 *gr, const void *wt, u32 d, u32 mode);
void pf_vis(u8 *vm, const u16 *gr);
s32 pf_sync(const u16 *p, u16 *q, u32 odd);
static __attribute__((noinline, optimize("Os"))) bool pf_ready(const AnimLayer *L, typeof(((BtlAnimState *)0)->grid[0]) *G, u16 grows, s16 c, bool flip, bool dith)
{
    u32 *wc = (u32 *)pf_wc;
    if (dith) {
        u16 seen = 0;
        PfFlip fl[4];
        pf_flips(fl, 0, flip, dith);
        for (u16 r = 0; r < PF_ROWS; r++) {
            u16 br = ((r - c) & 31) >> 1;
            const u16 *gr = &G->g[br * 16], bit = 1 << br;
            if (!(grows & bit) || (seen & bit)) continue;
            seen |= bit;
            if (pf_have(gr, fl)) continue;
            for (u16 i = 0; i < 16; i++) {
                u16 key = gr[i];
                if (!key) continue;
                key ^= flip ? 0x80 : 0;
                for (u16 k = 0; k < 4; k++) if (pf_whole(L, key, k >> 1, k & 1, dith) == 0xffff) return FALSE;
            }
        }
        return TRUE;
    }
    if (pf_wcur != pf_cur) { pf_wcur = pf_cur; wc[0] = wc[1] = 0; }
    const u32 *um = (const u32 *)G->um;
    if (!((um[0] & ~wc[0]) | (um[1] & ~wc[1]))) return TRUE;
    u32 vm[2] = { 0, 0 };
    u16 seen = ~grows;
    for (u16 r = 0; r < PF_ROWS; r++) {
        u16 br = ((r - c) & 31) >> 1, bit = 1 << br;
        if (seen & bit) continue;
        seen |= bit;
        pf_vis((u8 *)vm, &G->g[br * 16]);
    }
    for (u16 i = 0; i < 8; i++) {
        u8 m = ((u8 *)vm)[i] & ~pf_wc[i];
        for (u16 b = i * 8; m; m >>= 1, b++) {
            if (!(m & 1)) continue;
            u16 *w = pf_wtab[b];
            for (u16 q = 0; q < 4; q++) {
                u8 *t = &pf_cur[b * 4 + (q >> 1 | (q & 1) << 1)], v = *t;
                if (!v) {
                    v = pf_tile(L, b, q >> 1 | (q & 1) << 1, FALSE, FALSE);
                    if (!v) return FALSE;
                    *t = v;
                }
                *w++ = v == PF_NONE ? 0 : TILE_ATTR_FULL(EFF_PAL, 1, 0, 0, 0) | pf_vtile(v - 1);
            }
            pf_wc[i] |= 1 << (b & 7);
        }
    }
    return TRUE;
}
static __attribute__((noinline, optimize("Os"))) bool pf_plain(const AnimLayer *L, typeof(((BtlAnimState *)0)->grid[0]) *G, u16 grows, s16 ox, s16 y0, bool flip, bool dith)
{
    const bool clear = !L;
    const s16 c = (y0 + ((-y0) & 7)) >> 3;
    PfFlip fl[2][4];
    if (!clear) {
        bool all = pf_ready(L, G, grows, c, flip, dith);
        pf_flush_run();
        if (pf_su) { pf_su = 0; ST->composed++; }
        if (!all) {
            if (pf_full) return FALSE;
            pf_pend = pf_held = TRUE;
            if (DBG) dbg_pf[5]++;
            return TRUE;
        }
        if (dith) { pf_flips(fl[0], 0, flip, dith); pf_flips(fl[1], 1, flip, dith); }
    }
    pf_wok = pf_sok = 0;
    PS.on = 0;
    bool epend = FALSE;
    const u16 d = (u16)ox & 31;
    u8 c0 = 0, c1 = 0;
    const bool bar = btl_bar_cols(&c0, &c1), mir = !clear && pf_mir;
    const bool roomy = DMA_getQueueSize() + 2 * (PF_ROWS + 1) + 1 <= DMA_QUEUE_SIZE_DEFAULT - 8 &&
                       DMA_getQueueTransferSize() + (PF_ROWS + 1) * 128 <= DMA_getMaxTransferSize();
    u16 dr[PF_W + 1] __attribute__((aligned(4))), prev = 0, cells = 0, bytes = 0, lr = -c & 31;
    u16 *sh = pf_sh[0], vr = bga_addr;
    u32 bit = 1;
    for (u16 r = 0; r <= PF_ROWS; r++, bit <<= 1, sh += PF_W, vr += 2 << planeWidthSft, lr = (lr + 1) & 31) {
        const bool brow = bar && r >= 1 && r <= 4;
        const bool empty = clear || r == PF_ROWS || !(grows >> (lr >> 1) & 1);
        if (empty && !((pf_nz | pf_mnz) & bit) && sh[0] == prev && !(mir && !(pf_mv & bit))) {
            prev = 0; continue;
        }
        if (!roomy && (DMA_getQueueSize() + 3 > DMA_QUEUE_SIZE_DEFAULT - 8 ||
                       DMA_getQueueTransferSize() + 128 > DMA_getMaxTransferSize())) {
            pf_pend = epend = TRUE;
            break;
        }
        dr[0] = prev;
        u16 wrapc = 0;
        u32 ca = 0;
        if (empty) memset(dr + 1, 0, PF_W * 2);
        else {
            const u16 *gr = &G->g[(lr >> 1) * 16];
            if (dith) ca = pf_cells(dr + 1, flip ? gr + 15 : gr, fl[lr & 1], d, flip ? -2 : 2);
            else ca = pf_pcells(dr + 1, gr, pf_wtab, d, (lr & 1) | (flip ? 2 : 0));
            if (pf_nowrap) {
                wrapc = ox < 0 ? dr[32] : 0;
                if (ox > 0) memset(dr + 1, 0, min(ox, 32) * 2);
                else { s16 k = max(ox + 32, 0); memset(dr + 1 + k, 0, (32 - k) * 2); }
            }
        }
        if (DBG) dbg_pf[13]++;
        u16 n = 0, any = dr[0] | (u16)ca | (u16)(ca >> 16);
        if (brow) {
            PfDiff D;
            pf_rowdiff(&D, dr, sh, 0, 1, c0, c1);
            for (u16 k = 0; k < 2; k++) {
                u16 lo = D.lo[k], m = D.hi[k] + 1 - lo;
                if (lo > D.hi[k]) continue;
                pf_rowcopy(&sh[lo], &dr[lo], m);
                DMA_queueDmaFast(DMA_VRAM, &sh[lo], vr - 2 + lo * 2, m, 2);
                if (DBG) dbg_pf[14]++;
            }
            n = D.n; any = D.any;
        } else {
            const u16 a0 = r ? 0 : 1;
            s32 sp = pf_sync(dr + a0, sh + a0, !a0);
            if (sp >= 0) {
                u16 lo = a0 + (u16)(sp >> 16);
                n = (u16)sp + 1 - (u16)(sp >> 16);
                DMA_queueDmaFast(DMA_VRAM, &sh[lo], vr - 2 + lo * 2, n, 2);
                if (DBG) dbg_pf[14]++;
            }
        }
        prev = pf_nowrap ? wrapc : dr[32];
        if (mir ? r < PF_ROWS && (n || !(pf_mv & bit)) : clear && r < PF_ROWS && (pf_mnz & bit)) {
            DMA_queueDmaFast(DMA_VRAM, &sh[1], vr + 64, 31, 2);
            pf_mv |= bit;
            if (brow || ((ca | ca >> 16) & 0x8000)) pf_mnz |= bit;
            else pf_mnz &= ~bit;
            bytes += 62;
        } else if (n) pf_mv &= ~bit;
        cells += n; bytes += n * 2;
        if (any & 0x8000) pf_nz |= bit; else pf_nz &= ~bit;
    }
    if (!epend) memset(pf_eu, 0, sizeof(pf_eu));
    if (DBG && cells) {
        dbg_pf[8]++; dbg_pf[9] += cells;
        if (cells > dbg_pf[6]) dbg_pf[6] = cells;
        if (bytes > dbg_pf[7]) dbg_pf[7] = bytes;
    }
    return TRUE;
}
static __attribute__((noinline, optimize("Os"))) void pf_sresume(void)
{
    if (PS.on == 2) { pf_scommit(); return; }
    if (PS.win) pf_rowinit(PS.L);
    pf_schunk();
    if (DBG) dbg_pfs[3]++;
    if (!pf_map(NULL, NULL, 0, 0, 0, FALSE, FALSE, 0, PS.r)) { ST->bg_dirty = ST->bg_now = TRUE; if (PS.li == 1) ST->bg_d1 = TRUE; }
}
static void pf_clear(bool rel)
{
    pf_sabort();
    pf_cutv = FALSE;
    if (pf_on || pf_nz || pf_mnz) {
        pf_pend = FALSE;
        pf_plain(NULL, NULL, 0, 0, 0, FALSE, FALSE);
        pf_hr = pf_mir = FALSE; pf_hx = 0; pf_wt = pf_hwt = NULL;
        pf_shx = 0; pf_shr = pf_spair = FALSE;
        pf_hscroll(0, FALSE);
        pf_vscroll(0);
        pf_last.n = 0xffff;
        if (!pf_nz && !pf_mnz && !pf_pend) pf_on = 0;
    }
    if (rel && !pf_on && pf_res) { pf_res = pf_vn = 0; pf_eres = FALSE; pf_forget(); pf_full = FALSE; ST->bg_dirty = ST->bg_d1 = TRUE; }
}
static u16 pf_zfi[2] = { 0xffff, 0xffff }; static u16 pf_zn[2];
static u16 pf_blocks(u8 li)
{
    typeof(ST->grid[0]) *G = &ST->grid[li - 1];
    if (G->fi == 0xffff) return 0;
    if (G->fi != pf_zfi[li - 1]) {
        u16 nb = 0, wide = 0;
        for (u16 r = 0; r < 16; r++) {
            u16 rn = 0;
            for (const u16 *g = &G->g[r * 16], *e = g + 16; g < e; g++) rn += *g != 0;
            nb += rn;
            if (rn > wide) wide = rn;
        }
        pf_zfi[li - 1] = G->fi; pf_zn[li - 1] = wide << 8 | nb;
    }
    return pf_zn[li - 1];
}
static __attribute__((noinline, optimize("Os"))) void pf_span(typeof(((BtlAnimState *)0)->grid[0]) *G, u8 li, bool flip, s16 *a, s16 *b)
{
    static u16 fi = 0xffff; static u8 l0, lo, hi;
    if (G->fi != fi || li != l0) {
        fi = G->fi; l0 = li; lo = 15; hi = 0;
        for (const u16 *g = G->g, *e = g + 256; g < e; g += 16)
            for (u16 i = 0; i < 16; i++) if (g[i]) { if (i < lo) lo = i; if (i > hi) hi = i; }
    }
    *a = (flip ? 15 - hi : lo) * 16;
    *b = (flip ? 15 - lo : hi) * 16 + 15;
}
static u8 pf_pick(void)
{
    u8 found = 0;
    for (u16 w = 0; w < 3; w++) {
        u32 m = ST->act[w];
        for (const Thread *t = &ST->th[w * 32]; m; m >>= 1, t++) {
            if (!(m & 1) || !t->active || !t->layer || bg_own[t->layer - 1] != thread_no(t)) continue;
            if (ST->esp && ST->esp_li == t->layer) continue;
            const AnimLayer *L = &ST->lay[t->layer];
            if (!L->on || L->blank || t->frame >= L->nframes) continue;
            if (L->hidden && ST->grid[t->layer - 1].fi == 0xffff) continue;
            if (t->layer == 1 && (ST->bg1_away || pss_who != 0xff || (ST->bg1_dark && !ST->ground))) continue;
            if (t->layer == 2 && ST->bg3_dark) continue;
            found |= t->layer;
        }
    }
    found &= ~pb_li;
    if (pf_path != PF_AUTO) return found & pf_path;
    if (found != 3) return found;
    if (pf_on) return pf_on;
    return pf_blocks(1) > pf_blocks(2) ? 1 : 2;
}
static bool pf_draw(const AnimLayer *L, typeof(((BtlAnimState *)0)->grid[0]) *G, s16 xl, s16 y0, bool flip, bool see)
{
    u8 li = layer_no(L);
    if (PS.on) {
        if (li != PS.li || pf_drawn) return FALSE;
        pf_drawn = TRUE;
        return TRUE;
    }
    if (pf_sran && pf_on == li && (ST->win >> li & 1) && !pf_drawn) { pf_drawn = TRUE; return TRUE; }
    if (pf_drawn || ST->ov_res || ST->bake || bolt_layer(L)) return FALSE;
    if (ST->dis_see || ST->dis_hide) {
        if (DBG) dbg_pf[3]++;
        if (pf_fdm >= PF_FADE_SEE) see = TRUE;
    }
    if ((ST->win >> li & 1) && pf_last.win && pf_last.li == li && pf_on == li && pf_last.fi == G->fi && (pf_yhold || !pf_due())) y0 = pf_last.y0;
    u8 c0, c1;
    bool bar = btl_bar_cols(&c0, &c1);
    u16 vs = (-y0) & 7;
    if (bar && vs) { if (DBG) dbg_pf[1]++; return FALSE; }
    if (pf_full) { if (DBG) dbg_pf[2]++; return FALSE; }
    bool win = ST->win >> li & 1;
    if (win && ((li == 2 && ST->hrand) || !pf_egrow())) return FALSE;
    u8 kf = L->bpp2 | see << 1 | li << 2;
    if (L->base != pf_kbase || L->blk != pf_kblk || kf != pf_kf) {
        pf_kbase = L->base; pf_kblk = L->blk; pf_kf = kf;
        pf_forget();
    }
    pf_table(L, see);
    if (G->rot) grid_wrap(li, -1);
    s16 c = (y0 + ((-y0) & 7)) >> 3;
    pf_hr = li == 2 && ST->hrand;
    pf_nowrap = !BG_WX(li) && (xl < -8 || xl > 15);
    pf_wave(li);
    pf_wpair = PF_WAVE2 && !(vs & 1);
    const bool due = !win || pf_due();
    if (due) { pf_kwt = pf_wt; pf_kwph = pf_wph; }
    u16 wk = pf_kwt ? ((pf_kwt - bg_vwave_tab[0]) / 32 + 1) << 5 | pf_kwph : 0;
    bool same = pf_last.tg == pf_tgen && pf_last.n == pf_n && pf_last.fi == G->fi && pf_last.rows == G->rows &&
                pf_last.c == c && pf_last.flip == flip && pf_last.gen == btl_bar_gen && pf_last.bar == bar &&
                pf_last.li == li && pf_last.win == win && !pf_pend && pf_on == li &&
                (!win || (pf_last.cg == pf_cg && pf_last.xl == xl && pf_last.y0 == y0 && pf_last.wk == wk));
    if (same && !win && xl != pf_last.xl && !BG_WX(li)) {
        s16 a, b;
        pf_span(G, li, flip, &a, &b);
        if (xl + a < 0 || xl + b > 255 || pf_last.xl + a < 0 || pf_last.xl + b > 255) same = FALSE;
    }
    u8 wkeep = win && pf_last.win && pf_last.tg == pf_tgen && pf_last.fi == G->fi && pf_last.rows == G->rows &&
                 pf_last.c == c && pf_last.flip == flip && pf_last.gen == btl_bar_gen && pf_last.bar == bar &&
                 pf_last.li == li && !pf_pend && pf_on == li && pf_last.ox == (xl >> 3);
    if (wkeep && pf_last.xl == xl) wkeep = 2;
    pf_pend = FALSE;
    s16 ox0 = pf_ox, hx0 = pf_hx; bool mir0 = pf_mir;
    if (!same || bar || win) pf_ox = xl >> 3;
    pf_hx = (xl - pf_ox * 8) & 0xff;
    pf_mir = !win && (pf_hr || pf_hx > 7 || pf_wt);
    if (!same || pf_last.ox != pf_ox || (pf_mir && pf_mv != (1UL << PF_ROWS) - 1)) {
        pf_held = FALSE;
        u16 rows = G->rows;
        if (!BG_WY(li)) {
            if (c < 0) rows &= ~((1U << min((u16)(-c) >> 1, 16)) - 1);
            else if (c > 0) rows &= c > 31 ? 0 : (1U << (16 - ((c + 1) >> 1))) - 1;
        }
        PS.li = li; PS.hx = pf_hx; PS.hr = pf_hr; PS.vs = vs; PS.pair = pf_wpair;
        if (win && due) { pf_cutvt = (u16)vtimer; pf_cutv = TRUE; }
        bool pmok = win ? pf_map(L, G->g, rows, pf_ox, y0, flip, see, wkeep, 0) : pf_plain(L, G, rows, pf_ox, y0, flip, see);
        if (!pmok) { if (DBG) dbg_pf[2]++; return FALSE; }
        if (pf_held) {
            pf_ox = ox0; pf_hx = hx0; pf_mir = mir0;
            if (pf_on != li) { pf_clear(FALSE); pf_pend = TRUE; }
            pf_on = li; pf_drawn = TRUE;
            return TRUE;
        }
        pf_last.fi = G->fi; pf_last.rows = G->rows; pf_last.ox = pf_ox; pf_last.c = c; pf_last.flip = flip;
        pf_last.gen = btl_bar_gen; pf_last.bar = bar; pf_last.n = pf_n; pf_last.tg = pf_tgen; pf_last.li = li;
        pf_last.win = win; pf_last.cg = pf_cg; pf_last.xl = xl; pf_last.y0 = y0; pf_last.wk = wk;
        if (DBG && win) dbg_pf[18]++;
    }
    if (!PS.on) {
        pf_shx = pf_hx; pf_shr = pf_hr; pf_spair = pf_wpair;
        if (PF_WAVE_HOLD && win) { pf_hwt = pf_kwt; pf_hwph = pf_kwph; } else { pf_hwt = pf_wt; pf_hwph = pf_wph; }
        pf_hscroll(pf_shx, pf_shr);
        pf_vscroll(vs);
    }
    pf_on = li;
    pf_drawn = TRUE;
    if (DBG) dbg_pf[0]++;
    return TRUE;
}

#define PB_TILE TILE_USER_INDEX
#define PB_LIT 2
u8 btl_pb_on;
static bool pb_drawn, pb_pend;
static u8 pb_step;
static u8 pb_kb2; static u16 pb_kbase;
static u32 pb_done[2];
static u16 pb_max;
static u32 pb_sig[21];
static u16 pb_save[7];
static u16 pb_gnd;
static s16 pb_hx; static s8 pb_vs;
static u8 pb_pv;
static u16 pb_lfi; static s16 pb_lxl, pb_ly0; static u8 pb_lfl; static u32 pb_lsig;
static const u8 pb_slot[8] = { 0, 3, 4, 5, 6, 7, 11, 12 };
static const u16 pb_zero[33] __attribute__((aligned(128)));
static bool pb_stripd;
#define PB_PEARL 64
#define PB_PEARL_ROWS ((u32 *)BTL_CORE->wave_lines)
void pearl_rows(u32 *out, const u32 rows[8], const u8 *tab, u16 vs4);
static u8 pb_fk;
#define PB_FADE 8
static u8 pb_layer_bpp2(void) { return ST->lay[pb_li].bpp2; }
static const u16 *pb_layer_pal(void) { return ST->lay[pb_li].pal; }
static __attribute__((noinline, optimize("Os"))) bool pb_fade_due(void)
{
    if (pb_fk) return pb_fk <= PB_FADE;
    const u8 *rgb = ST->pal_rgb[0];
    if (rgb[0] | rgb[1] | rgb[2]) return FALSE;
    pb_fk = 1;
    return TRUE;
}
static __attribute__((noinline, optimize("Os"))) void pb_fade_end(void)
{
    if (!pb_fk) return;
    pb_fk = 0;
    pal_unmod(0, 10); pal_unmod(11, 5);
}
static __attribute__((noinline, optimize("Os"))) void pb_start(void)
{
    for (u16 i = 0; i < 7; i++) pb_save[i] = pal_cur[pb_slot[i + 1]];
    {
        u16 used = 0, sum[3] = { 0, 0, 0 };
        for (u16 n = 0; n < 8; n++) {
            u16 bk = 1, bl = 0xffff;
            for (u16 k = 1; k < 16; k++) {
                if (used >> k & 1) continue;
                u16 c = pal_cur[k], l = ((c >> 1) & 7) + ((c >> 5) & 7) + ((c >> 9) & 7);
                if (l < bl) { bl = l; bk = k; }
            }
            used |= 1 << bk;
            for (u16 ch = 0; ch < 3; ch++) sum[ch] += (pal_cur[bk] >> (1 + ch * 4)) & 7;
        }
        pb_gnd = 0;
        for (u16 ch = 0; ch < 3; ch++) pb_gnd |= (sum[ch] >> 3) << (1 + ch * 4);
    }
    pb_done[0] = pb_done[1] = 0; pb_max = 0; pb_kbase = 0xffff;
    memset(pb_sig, 0xff, sizeof(pb_sig));
    pb_hx = -1; pb_vs = -1; pb_lfi = 0xffff; pb_pv = 0xff;
    btl_pb_on = 1;
}
static __attribute__((noinline, optimize("Os"))) void pb_colours(void)
{
    const AnimLayer *L = &ST->lay[pb_li];
    const u8 *rgb = pb_li == 1 ? ST->bg1_rgb : ST->bg3_rgb;
    u8 bit = pb_li == 1 ? 0x01 : 0x04, dq[3];
    bool added = (ST->math & bit) && !(ST->math & 0xc0);
    s8 g[3];
    for (u16 ch = 0; ch < 3; ch++) {
        dq[ch] = rgb[ch] < 32 ? lut_q7[rgb[ch]] : divu(rgb[ch] * 7 + 15, 31);
        s16 x = (pb_gnd >> (1 + ch * 4)) & 7, d = lut_q7[ST->pal_rgb[0][ch] & 0x1f];
        g[ch] = ST->pal_sub[0] ? max(x - d, 0) : min(x + d, 7);
    }
    for (u16 v = 1, n = L->bpp2 ? 4 : 8; v < n; v++) {
        u16 c = L->pal[v], out = 0;
        for (u16 ch = 0; ch < 3; ch++) {
            s16 x = (c >> (1 + ch * 4)) & 7, d = dq[ch];
            x = pb_fadd ? min(x + d, 7) : max(x - d, 0);
            if (added) x = min(x + g[ch], 7);
            out |= x << (1 + ch * 4);
        }
        u8 s = pb_slot[v];
        if (pal_cur[s] != out) { pal_cur[s] = out; pal_load(s, 1); }
    }
}
static __attribute__((noinline, optimize("Os"))) bool pb_zero_map(void)
{
    if (DMA_getQueueSize() + 21 > DMA_QUEUE_SIZE_DEFAULT - 8 || DMA_getQueueTransferSize() + 21 * 66 > DMA_getMaxTransferSize()) return FALSE;
    DMA_queueDma(DMA_VRAM, (void *)pb_zero, VDP_getPlaneAddress(BG_B, 0, 0), 32, 2);
    for (u16 r = 1; r <= 20; r++) DMA_queueDma(DMA_VRAM, (void *)pb_zero, VDP_getPlaneAddress(BG_B, planeWidth - 1, r - 1), r < 20 ? 33 : 1, 2);
    return TRUE;
}
static __attribute__((noinline, optimize("Os"))) void pb_release(void)
{
    if (btl_pb_on != 1) return;
    if (DMA_getQueueSize() + 21 > DMA_QUEUE_SIZE_DEFAULT - 8 || DMA_getQueueTransferSize() + 21 * 66 > DMA_getMaxTransferSize()) return;
    if (ST->esp_on && ST->esp_line == PAL0) esper_unload();
    if (eb_mode != 2) pb_zero_map();
    for (u16 i = 0; i < 7; i++) { pal_cur[pb_slot[i + 1]] = pb_save[i]; pal_load(pb_slot[i + 1], 1); }
    btl_bg_scroll(0, 0);
    pb_step = 0;
    btl_pb_on = 2;
    if (eb_mode == 2) { eb = 3; eb_fade(FALSE, EB_N); return; }
    pb_fade_end();
    {
        const u8 *rgb = ST->pal_rgb[0];
        if (rgb[0] | rgb[1] | rgb[2]) pal_offset(0, 16, rgb[0], rgb[1], rgb[2], ST->pal_sub[0], SKIP_UI0);
    }
}
static u16 pb_lit(const AnimLayer *L);
static bool pb_vis;
static __attribute__((noinline, optimize("Os"))) void pb_tick(void)
{
    if (btl_pb_on == 1 && (!ST->gfx || (!pb_li && eb_mode != 2))) { pb_release(); return; }
    if (btl_pb_on == 2 && btl_bbg_restore(&pb_step, pb_max)) btl_pb_on = 0;
    if (!pb_li || !ST->gfx) return;
    bool v = pb_lit(&ST->lay[pb_li]) >= PB_LIT;
    if (v != pb_vis) { pb_vis = v; ST->bg_dirty = ST->bg_now = TRUE; if (pb_li == 1) ST->bg_d1 = TRUE; }
    if (btl_pb_on != 1 && pb_fk && pb_fk <= PB_FADE) {
        u8 k = pb_fk * 31 / PB_FADE;
        pal_offset(0, 16, k, k, k, TRUE, SKIP_UI0);
        pb_fk++;
        ST->bg_dirty = ST->bg_now = TRUE; if (pb_li == 1) ST->bg_d1 = TRUE;
        return;
    }
    if (btl_pb_on != 1) return;
    pb_colours();
    if (pb_pend) { ST->bg_dirty = ST->bg_now = TRUE; if (pb_li == 1) ST->bg_d1 = TRUE; }
}
static __attribute__((noinline, optimize("Os"))) u16 pb_lit(const AnimLayer *L)
{
    const u8 *rgb = pb_li == 1 ? ST->bg1_rgb : ST->bg3_rgb;
    u16 lit = 0, full = 0;
    for (u16 ch = 0; ch < 3; ch++) {
        s16 d = rgb[ch] < 32 ? lut_q7[rgb[ch]] : 7;
        for (u16 v = 1, n = L->bpp2 ? 4 : 8; v < n; v++) {
            s16 x = (L->pal[v] >> (1 + ch * 4)) & 7;
            if (x > (s16)full) full = x;
            x = pb_fadd ? min(x + d, 7) : max(x - d, 0);
            if (x > (s16)lit) lit = x;
        }
    }
    return lit && full <= PB_LIT ? PB_LIT : lit;
}
static __attribute__((noinline, optimize("Os"))) void pb_find(u16 id)
{
    pb_li = 0; pb_fadd = pb_vis = pb_stripd = pb_pearl = FALSE; pb_strip = 0;
    pb_fade_end();
    for (u16 i = 0; i < FX_PLANEB_N; i++) if (fx_planeb[i] >> 2 == id) pb_li = fx_planeb[i] & 3;
}
static __attribute__((noinline, optimize("Os"))) void pb_draw(AnimLayer *L, typeof(((BtlAnimState *)0)->grid[0]) *G, s16 xl, s16 y0, bool flip)
{
    u8 li = layer_no(L);
    pb_drawn = TRUE;
    if (G->rot) grid_wrap(li, -1);
    u32 use[2] = { 0, 0 };
    for (u16 i = 0; i < 256; i++) { u16 k = G->g[i]; if (k) use[(k >> 5) & 1] |= 1UL << (k & 31); }
    if (!(use[0] | use[1]) || pb_lit(L) < PB_LIT) { pb_drawn = FALSE; return; }
    if (btl_pb_on != 1) {
        if (pb_fade_due()) { pb_drawn = FALSE; return; }
        pb_start();
    }
    if (L->base != pb_kbase || L->bpp2 != pb_kb2) { pb_stripd = FALSE; pb_kbase = L->base; pb_kb2 = L->bpp2; pb_done[0] = pb_done[1] = 0; }
    u32 miss[2] = { use[0] & ~pb_done[0], use[1] & ~pb_done[1] };
    bool strip = pb_strip && !pb_stripd;
    if (miss[0] | miss[1] | strip) {
        u8 sv[256] __attribute__((aligned(2)));
        memcpy(sv, L->pf, 128); memcpy(sv + 128, L->pfh, 128);
        for (u16 l = 0; l < 8; l++)
            for (u16 r = 0; r < 8; r++) {
                L->pf[l * 8 + r] = L->pf[64 + l * 8 + r] = pb_slot[l] << 4 | pb_slot[r];
                L->pfh[l * 8 + r] = L->pfh[64 + l * 8 + r] = pb_slot[r] << 4 | pb_slot[l];
            }
        if (L->bpp2)
            for (u16 i = 1; i < 16; i++) {
                u16 j = (i >> 2) * 8 + (i & 3);
                L->pf[i] = L->pf[j]; L->pfh[i] = L->pfh[j]; L->pf[64 + i] = L->pf[64 + j]; L->pfh[64 + i] = L->pfh[64 + j];
            }
        u8 *u = NULL; u16 half = 0;
        for (u16 b = 0; b < 64; b++) {
            if (!(miss[b >> 5] >> (b & 31) & 1)) continue;
            if (!u || half == 2) {
                if (ST->composed >= COMPOSE_MAX) break;
                u = btl_stage() + ST->composed++ * 256; half = 0;
            }
            if (DMA_getQueueSize() + 1 > DMA_QUEUE_SIZE_DEFAULT - 24 || DMA_getQueueTransferSize() + 128 + PF_MAP_ROOM > DMA_getMaxTransferSize()) break;
            u32 *d = (u32 *)(u + half++ * 128);
            compose_key(d, L, b, 2);
            if (pb_pearl) memcpy(PB_PEARL_ROWS, d, 32);
            DMA_queueDma(DMA_VRAM, d, (PB_TILE + b * 4) * 32, 64, 2);
            pb_done[b >> 5] |= 1UL << (b & 31); miss[b >> 5] &= ~(1UL << (b & 31));
            if (b * 4 + 4 > pb_max) pb_max = b * 4 + 4;
        }
        if (strip && !(miss[0] | miss[1]) && ST->composed + 6 <= COMPOSE_MAX && DMA_getQueueSize() + 1 <= DMA_QUEUE_SIZE_DEFAULT - 24
            && DMA_getQueueTransferSize() + 1024 + PF_MAP_ROOM <= DMA_getMaxTransferSize()) {
            u32 *o = (u32 *)btl_stage() + ST->composed * 64, *w = o + 256;
            u16 lr = (4 - ((y0 + ((-y0) & 7)) >> 3)) & 31;
            ST->composed += 6;
            for (u16 b = 0; b < 16; b++) {
                u16 key = G->g[(lr >> 1) * 16 + b];
                if (key) compose_key(w, L, key & 0xff, 2);
                for (u16 h = 0; h < 2; h++) {
                    u32 r = key ? w[(h * 2 + (lr & 1)) * 8] : 0;
                    for (u16 i = 0; i < 8; i++) *o++ = r;
                }
            }
            DMA_queueDma(DMA_VRAM, o - 256, (PB_TILE + 256) * 32, 512, 2);
            pb_max = 288;
            pb_stripd = TRUE; strip = FALSE;
        }
        miss[0] |= strip;
        memcpy(L->pf, sv, 128); memcpy(L->pfh, sv + 128, 128);
        if (miss[0] | miss[1]) { pb_pend = TRUE; return; }
    }
    if (pb_pearl) {
        u16 v = (-y0) & 7;
        if (v != pb_pv) {
            if (ST->composed + 3 > COMPOSE_MAX || DMA_getQueueSize() + 1 > DMA_QUEUE_SIZE_DEFAULT - 24
                || DMA_getQueueTransferSize() + 608 + PF_MAP_ROOM > DMA_getMaxTransferSize()) { pb_pend = TRUE; return; }
            u32 *d = (u32 *)(btl_stage() + ST->composed * 256);
            ST->composed += 3;
            pearl_rows(d, PB_PEARL_ROWS, btl_pearl_row, v * 4);
            DMA_queueDma(DMA_VRAM, d, (PB_TILE + PB_PEARL) * 32, 304, 2);
            pb_max = max(pb_max, PB_PEARL + 19);
            pb_pv = v;
        }
        xl = y0 = 0;
    }
    if (!pb_pend && pb_lfi == G->fi && pb_lxl == xl && pb_ly0 == y0 && pb_lfl == (flip | G->rot << 1 | (pb_strip >> 3) << 2) && pb_lsig == pb_sig[0]) return;
    if (!pb_pend && pb_lfi == G->fi && pb_lxl == xl && (s16)(pb_ly0 + 7) >> 3 == (s16)(y0 + 7) >> 3 && pb_lfl == (flip | G->rot << 1 | (pb_strip >> 3) << 2)
        && pb_lsig == pb_sig[0]) {
        pb_ly0 = y0; pb_vs = (-y0) & 7;
        btl_bg_scroll(0, pb_vs);
        return;
    }
    pb_lfi = G->fi; pb_lxl = xl; pb_ly0 = y0; pb_lfl = flip | G->rot << 1 | (pb_strip >> 3) << 2;
    pb_pend = FALSE;
    s16 c = (y0 + ((-y0) & 7)) >> 3, ox = xl >> 3, hx = xl - ox * 8;
    s8 vs = (-y0) & 7;
    u16 *o = NULL, room = 0;
    for (u16 q = 0; q <= 20; q++) {
        u16 run[33], *w = run;
        for (u16 e = q ? 0 : 1; e < (q == 20 ? 1 : 33); e++) {
            u16 rr = e ? q : q - 1, j = e ? e - 1 : 63;
            u16 lr = (rr - c) & 31, lc = (j - ox) & 31, oc = flip ? 31 - lc : lc;
            u16 key = G->g[(lr >> 1) * 16 + (oc >> 1)], v = 0;
            if (!key) key = G->g[(lr >> 1) * 16 + ((oc >> 1) ^ 1)];
            if (pb_pearl) v = rr < 19 ? TILE_ATTR_FULL(PAL0, 0, 0, 0, PB_TILE + PB_PEARL + rr) : 0;
            else if (pb_strip && rr >= pb_strip >> 3) v = TILE_ATTR_FULL(PAL0, 0, 0, flip, PB_TILE + 256 + oc);
            else if (key) {
                u16 hb = (key >> 7) & 1, vb = (key >> 6) & 1;
                v = TILE_ATTR_FULL(PAL0, 0, vb, hb ^ flip, PB_TILE + (key & 0x3f) * 4 + (((oc & 1) ^ hb) << 1 | ((lr & 1) ^ vb)));
            }
            *w++ = v;
        }
        u16 n = w - run;
        u32 h = 0x9e37;
        for (u16 i = 0; i < n; i++) h = (h << 5 | h >> 27) ^ run[i];
        if (h == pb_sig[q]) continue;
        if (room < n) {
            if (ST->composed >= COMPOSE_MAX) { pb_pend = TRUE; break; }
            o = (u16 *)(btl_stage() + ST->composed++ * 256); room = 128;
        }
        if (DMA_getQueueSize() + 1 > DMA_QUEUE_SIZE_DEFAULT - 8 || DMA_getQueueTransferSize() + n * 2 > DMA_getMaxTransferSize()) { pb_pend = TRUE; break; }
        memcpy(o, run, n * 2);
        DMA_queueDma(DMA_VRAM, o, q ? VDP_getPlaneAddress(BG_B, planeWidth - 1, q - 1) : VDP_getPlaneAddress(BG_B, 0, 0), n, 2);
        o += n; room -= n;
        pb_sig[q] = h;
    }
    pb_lsig = pb_sig[0];
    if (pb_pearl) hx = 8;
    if (hx != pb_hx) {
        if (DMA_getQueueSize() + 5 > DMA_QUEUE_SIZE_DEFAULT - 8) pb_pend = TRUE;
        else if (pb_pearl) { VDP_setHorizontalScrollLine(BG_B, 0, (s16 *)btl_pearl_hs, 152, DMA_QUEUE); pb_hx = hx; }
        else {
            for (u16 i = 0; i < 32; i++) BTL_CORE->wave_lines[i] = hx;
            for (u16 y = 0; y < 152; y += 32) VDP_setHorizontalScrollLine(BG_B, y, BTL_CORE->wave_lines, min(32, 152 - y), DMA_QUEUE);
            pb_hx = hx;
        }
    }
    if (vs != pb_vs) { btl_bg_scroll(0, vs); pb_vs = vs; }
}
#endif
static __attribute__((noinline, optimize("Os"))) void eb_tick(void)
{
    if (eb == 1) {
        eb_fade(eb_mode == 1, ++eb_k);
        if (eb_k < EB_N) return;
        if (eb_mode == 1) { btl_esper_hide = 1; eb = 2; return; }
#if BTL_PLANE_FX
        if (!pb_zero_map()) { eb_k--; return; }
        for (u16 i = 0; i < 7; i++) pb_save[i] = pal_cur[pb_slot[i + 1]];
        pb_max = 0; btl_pb_on = 1; eb = 2;
#endif
    } else if (eb == 3) {
#if BTL_PLANE_FX
        if (!btl_pb_on) { eb = 4; eb_k = EB_N; }
#endif
    } else if (eb == 4) {
        if (eb_k) eb_k--;
        eb_fade(eb_mode == 1, eb_k);
        if (eb_k) return;
        if (eb_mode == 1) btl_char_pal_off = 0;
        else { pal_unmod(0, 10); pal_unmod(11, 5); }
        eb = eb_mode = 0;
    }
}
static __attribute__((noinline, optimize("Os"))) void eb_end(void)
{
    if (!eb_mode || eb == 4) return;
    if (eb_mode == 1) {
        if (!eb) { eb_mode = 0; return; }
        eb_fade(TRUE, EB_N);
        btl_char_pal_off = 1;
        eb_k = EB_N;
    } else if (eb != 1) return;
    eb = 4;
}
static void draw_bg_thread(Pieces *p, const Thread *t)
{
    const AnimLayer *L = &ST->lay[t->layer];
    if (ST->esp && ST->esp_li == t->layer) {
        if (L->on && t->frame < L->nframes) draw_esper(p, t);
        return;
    }
    if (!L->on || (L->blank && t->layer != PB_LI) || t->frame >= L->nframes) return;
    typeof(ST->grid[0]) *G = &ST->grid[t->layer - 1];
    u16 fi = L->frame_first + t->frame;
    if (L->hidden && G->fi == 0xffff) return;
#if BTL_PLANE_FX
    if (PS.on && t->layer == PS.li) {
        if (!ST->ov_res && !ST->bake && !((t->layer == 1 && ST->bg1_dark && !ST->ground) || (t->layer == 2 && ST->bg3_dark)) &&
            (bool)((ST->win >> t->layer) & 1) == PS.win && !pf_drawn) { pf_drawn = TRUE; return; }
        pf_sabort();
    }
#endif

    if (!L->hidden && !ST->hold) grid_build(t->layer, fi);
    if ((t->layer == 1 && ST->bg1_dark && !ST->ground) || (t->layer == 2 && ST->bg3_dark)) return;
    s16 x0 = t->px + t->ox + (t->flip ? anc_x(L, TRUE) - 16 : -anc_x(L, FALSE)), y0 = t->py + t->oy - (L->anc ? L->ay : L->fh * 8);
    if (t->layer == 1 && ST->streak) x0 += ST->streak_x;
    s16 xl = t->flip ? x0 - 15 * 16 : x0;
#if BTL_PLANE_FX
    if (t->layer == pb_li) {
        if (!pb_drawn) pb_draw(&ST->lay[t->layer], G, xl, y0, t->flip);
        return;
    }
#endif
    bool win = (ST->win >> t->layer) & 1, see = (ST->see_through & ~ST->see_dith) >> t->layer & 1;
    if (t->layer == 1 && ST->ov_res && ST->ov_bg1 != 2 && !see && !t->flip && ov_bg1(L, xl, y0)) return;
#if BTL_PLANE_FX
    if (win && ST->udirty && !ST->hold && (t->layer != pf_li || pf_due())) circle_build();
#else
    if (win && ST->udirty && !ST->hold) circle_build();
#endif
    if (win && !(t->layer == 1 && ST->bake == 2) && !(ST->win_blk >> t->layer & 1)) {
#if BTL_PLANE_FX
        if (t->layer == pf_li && pf_draw(L, G, xl, y0, t->flip, see)) return;
#endif
        p->li = t->layer; draw_cells(p, G->g, G->rows, xl, grid_wrap(t->layer, y0), t->flip, see); return;
    }
    if (G->rot) grid_wrap(t->layer, -1);
    p->li = t->layer;
    u16 bp = fi - BOLT_FIRST;
    if (t->layer == 2 && bp < BOLT_N && !win && !see && !t->flip && !ST->dis_hide && !ST->dis_see && bolt_layer(L) &&
        y0 + bolt_pose_y[bp][0] > -16 && y0 + bolt_pose_y[bp][1] < 224) {
        for (const BoltPiece *q = &bolt_pieces[bolt_pose_at[bp]], *e = &bolt_pieces[bolt_pose_at[bp + 1]]; q < e; q++)
            if (q->k[2]) quad_out(p, xl + q->x, y0 + q->y, q->k[0], q->k[1], q->k[2], q->k[3]);
            else piece_out(p, xl + q->x, y0 + q->y, q->k[0], q->k[1]);
        return;
    }
#if BTL_PLANE_FX
    if (t->layer == pf_li && pf_draw(L, G, xl, y0, t->flip, see)) return;
#endif
    u16 *a = DW->a, *b = DW->b;
    u8 *ma = DW->ma, *mb = DW->mb;
    bool baked = t->layer == 1 && ST->bake == 2;
    bool hr = t->layer == 2 && ST->hrand;
    if (baked && ST->bake_side) return;
    for (u16 row = 0; row < 16; row++) {
        if (!(G->rows >> row & 1)) continue;
        s16 y = y0 + (row << 4);
        const u16 *gr = &G->g[row * 16];
        u16 *cut = DW->cut;
        if (baked) {
            memcpy(cut, gr, sizeof(DW->cut));
            memset(cut, 0, (ST->bake_side ? 16 : 8) * sizeof(u16));
            gr = cut;
        }
        if (!bg_row(a, ma, gr, y, xl, row, t->flip, win, see)) continue;
        if (hr) { row_out(p, a, ma, xl, y); continue; }
        const u16 *gr2 = &G->g[(row + 1) * 16];
        u16 *cut2 = DW->cut2;
        if (baked && row < 15) { memcpy(cut2, gr2, sizeof(DW->cut2)); memset(cut2, 0, (ST->bake_side ? 16 : 8) * sizeof(u16)); gr2 = cut2; }
        if (!(row & 1) && (G->rows >> (row + 1) & 1) && bg_row(b, mb, gr2, y + 16, xl, row + 1, t->flip, win, see)) {
            for (u16 i = 0; i < 16; i += 2)
                if (a[i] && a[i + 1] && b[i] && b[i + 1] && !(ma[i] | ma[i + 1] | mb[i] | mb[i + 1])) {
                    quad_out(p, xl + (i << 4), y, a[i], a[i + 1], b[i], b[i + 1]);
                    a[i] = a[i + 1] = b[i] = b[i + 1] = 0;
                }
            row_out(p, b, mb, xl, y + 16);
            row++;
        }
        row_out(p, a, ma, xl, y);
    }
}
static u16 bg_sl[SL_N], bg_sl1[SL_N];
static u16 sl0[SL_N];
static void sl_merge(const u16 *a)
{
    if (!SPR_LINES) return;
    sl_add(btl_sl, a);
}
static void sl_diff(u16 *to)
{
    if (!SPR_LINES) return;
    sl_sub(to, btl_sl, sl0);
}
static void hr_shift(u16 n)
{
    VDPSprite *v = &vdpSpriteCache[n + ST->hr_i0];
    const VDPSprite *b = &ST->bg_spr[ST->hr_i0];
    for (u16 i = ST->hr_i0; i < ST->bg_cnt; i++, v++, b++) {
        u16 l = clamp(b->y - 128 + 8, 0, 254);
        u8 d = ST->hrand_t * (rng_tbl[l + 1] & 0x80 ? 8 : 2) + 1 - rng_tbl[l];
        v->x = ((b->x - 128 + d) & 0xff) + 128;
    }
}
u16 btl_bg_max = ANIM_SPR_MAX;
u8 btl_boss_step;
#define CELL_15HZ 0
u16 btl_draw_anim(u16 n, bool bg)
{
    if (bg && sketch_on) {
        const Thread *t = &ST->th[BG1_THREAD];
        if (!ST->gfx || !sketch_map || !sketch_quad || !sketch_screen || t->missed) return n;
        sketch_cells.x = t->px + t->ox + (t->flip ? -64 : 64 - sketch_cells.width);
        sketch_cells.y = t->py + t->oy - 64;
        sketch_cells.flip = !t->flip;
        sketch_cells.n = n; sketch_cells.max = btl_bg_max;
        return sketch_draw(&sketch_cells);
    }
#if BTL_PLANE_FX
    if (bg) {
        if (btl_pb_on || pb_li) pb_tick();
        if (eb) eb_tick();
        if (btl_bar_gen != pf_gen) {
            pf_sabort();
            pf_gen = btl_bar_gen;
            for (u16 r = 1; r <= 4; r++) if (pf_nz >> r & 1) for (u16 i = 1; i < PF_W; i++) pf_sh[r][i] = 0xffff;
            if (pf_on) ST->bg_dirty = ST->bg_d1 = ST->bg_now = TRUE;
        }
        if (!ST->gfx) { pf_clear(TRUE); return n; }
        pf_sran = PS.on != 0;
        if (PS.on) pf_sresume();
        if (pf_on) {
            if (pf_pend && !PS.on) { ST->bg_dirty = ST->bg_d1 = ST->bg_now = TRUE; }
            pf_wave(pf_on);
            if (PF_SHAPE_N > 1 && !PS.on && (ST->win >> pf_on & 1) && pf_cutv && pf_due() &&
                (ST->udirty || (pf_wt ? ((pf_wt - bg_vwave_tab[0]) / 32 + 1) << 5 | pf_wph : 0) != pf_last.wk)) {
                ST->bg_dirty = TRUE;
                if (pf_on == 1) ST->bg_d1 = TRUE;
            }
            if (!PF_WAVE_HOLD || !(ST->win >> pf_on & 1)) { pf_hwt = pf_wt; pf_hwph = pf_wph; }
            pf_hscroll(pf_shx, pf_shr);
        }
    }
#endif
#if !BTL_PLANE_FX
    if (bg && eb) eb_tick();
#endif
    if (!ST->gfx) return n;
    if (!bg) {
        ST->frame_no++; ST->composed = 0;
        if (ST->esp_on && btl_esp_hide && ++ST->esp_idle > 8) esper_unload();
        for (u16 i = 0; i < ST->bg_cnt; i++) cache_use(ST->bg_slot[ST->bg_n0 + i]);
    } else {
        if (ST->ov_res) {
            if (ov_phase) { if ((u16)vtimer != ov_vt) oval_show(); }
            else if (ST->ov_dirty) { if (ST->udirty) circle_build(); oval_prep(); }
        }
        bool redo = ST->bg_dirty && (!ST->bg_ran || ST->bg_held || ST->bg_now ||
            (ST->esp && ST->esp_li && ST->lay[ST->esp_li].nframes <= 1));
        if (CELL_15HZ && redo && ST->win && !ST->bg_fail && n == ST->bg_n0 && ST->bg_cnt && (ST->cell_half ^= 1)) {
            memcpy(&vdpSpriteCache[n], ST->bg_spr, ST->bg_cnt * sizeof(VDPSprite));
            sl_merge(bg_sl);
            ST->bg_ran = FALSE;
            return n + ST->bg_cnt;
        }
        ST->bg_now = FALSE;
        ST->bg_ran = FALSE;
#if BTL_PLANE_FX
        const bool kept = ST->bg_cnt || pf_on;
#else
        const bool kept = ST->bg_cnt;
#endif
        if (!redo && kept && n + ST->bg_cnt <= btl_bg_max) {
            spr_put(n, ST->bg_spr, ST->bg_cnt);
            if (ST->hrand) hr_shift(n);
            sl_merge(bg_sl);
            ST->bg_held = ST->bg_dirty;
            return n + ST->bg_cnt;
        }
        ST->bg_fail = ST->bg_full = FALSE;
        ST->cell_wait = FALSE; ST->swap = 0;
        ST->cell_nbk = 0xff;
        memcpy(ST->bg_slot_old, ST->bg_slot, sizeof(ST->bg_slot));
#if BTL_PLANE_FX
        pf_li = pf_pick(); pf_drawn = pf_flushed = pb_drawn = FALSE;
        if (DBG) dbg_pf[15]++;
#endif
    }
    if (bg && SPR_LINES) memcpy(sl0, btl_sl, sizeof(btl_sl));
    Pieces p = { n, bg ? btl_bg_max : btl_spr_cap > ANIM_SPR_MAX ? ANIM_SPR_MAX : btl_spr_cap, 0, 0, 0, 0, FALSE };
    u16 l0 = bg ? 1 : 0;
    bool b3first = bg && ST->esp;
    if (bg && !b3first && !ST->bg_d1 && n == ST->bg_n0 && ST->hr_i0 <= ST->bg_cnt && !(ST->win & 2)) {
        memcpy(&vdpSpriteCache[n], ST->bg_spr, ST->hr_i0 * sizeof(VDPSprite));
        sl_merge(bg_sl1);
        p.n = n + ST->hr_i0;
        l0 = 2;
    }
    for (u16 j = l0; j < (bg ? 3 : 1); j++) {
        u16 li = b3first ? 3 - j : j;
        if (li == 2) { ST->hr_i0 = p.n - n; if (bg) sl_diff(bg_sl1); }
        for (u16 w = 0; w < 3; w++) {
            u32 m = ST->act[w];
            u16 b = 0;
            for (const Thread *t = &ST->th[w * 32]; m; m >>= 1, t++, b++) {
                if (!(m & 0xff)) { m >>= 7; t += 7; b += 7; continue; }
                if (!(m & 1)) continue;
                if (!t->active) { ST->act[w] &= ~(1UL << b); continue; }
                if (t->layer == li) {
                    if (li == 1 && pss_who != 0xff) pss_follow(t);
                    else if (li) { if ((li == 2 || !ST->bg1_away) && bg_own[li - 1] == w * 32 + b) draw_bg_thread(&p, t); }
                    else if (!t->back) draw_thread(&p, t);
                }
            }
        }
    }
#if BTL_PLANE_FX
    if (bg && pf_on && !pf_drawn && !(l0 == 2 && pf_on == 1)) pf_clear(pf_full);
    if (bg && btl_pb_on == 1 && !pb_drawn && !(l0 == 2 && pb_li == 1) && eb_mode != 2) pb_release();
#endif
    if (bg) {
        if (ST->cell_wait && ST->hold < CELL_HOLD) {
            ST->hold++;
            if (DBG) dbg_anim_hold++;
            memcpy(ST->bg_slot, ST->bg_slot_old, sizeof(ST->bg_slot));
            u16 c = ST->bg_cnt;
            if (n + c > btl_bg_max) c = 0;
            spr_put(n, ST->bg_spr, c);
            if (ST->hrand) hr_shift(n);
            if (SPR_LINES) { memcpy(btl_sl, sl0, sizeof(btl_sl)); if (c) sl_merge(bg_sl); }
            ST->bg_dirty = TRUE; ST->bg_held = FALSE;
            return n + c;
        }
        ST->hold = 0;
        cell_commit();
#if BTL_PLANE_FX
        if (pf_on == 1) {
            u8 c0, c1;
            bool bar = btl_bar_cols(&c0, &c1);
            for (VDPSprite *v = &vdpSpriteCache[n], *e = &vdpSpriteCache[p.n]; v < e; v++) {
                s16 y = v->y - 0x80, h = ((v->size & 3) + 1) * 8;
                if (y + h > SL_LINES) continue;
                if (bar && y < 40 && y + h > 8) {
                    s16 x = v->x - 0x80;
                    if (x + (((v->size >> 2) & 3) + 1) * 8 > c0 * 8 && x < (c1 + 1) * 8) continue;
                }
                v->attribut |= 0x8000;
            }
        }
#endif
        ST->bg_n0 = n; ST->bg_cnt = p.n - n;
        memcpy(ST->bg_spr, &vdpSpriteCache[n], ST->bg_cnt * sizeof(VDPSprite));
        sl_diff(bg_sl);
        if (ST->hrand) hr_shift(n);
        ST->bg_dirty = ST->bg_fail && !ST->bg_full;
        ST->bg_d1 = ST->bg_dirty || b3first;
        ST->bg_held = FALSE;
    }
    return p.n;
}
u16 btl_draw_anim_back(u16 n, bool deep)
{
    if (!ST->gfx || (deep && !deep_any)) return n;
    Pieces p = { n, deep ? (n + 12 < ANIM_SPR_MAX ? n + 12 : ANIM_SPR_MAX) : btl_bg_max, 0, 0, 0, 0, FALSE };
    for (u16 w = 0; w < 3; w++) {
        u32 m = ST->act[w];
        const Thread *t = &ST->th[w * 32];
        for (; m; m >>= 1, t++)
            if ((m & 1) && t->active && t->back && !t->deep == !deep && t->layer == 0) draw_thread(&p, t);
    }
    return p.n;
}
static __attribute__((noinline, optimize("Os"))) void scroll_wave(u8 b1, u8 b2)
{
    bool init = b2 != 0xff;

    for (u16 k = 0; k < 2; k++) {
        if (!(b1 & (init ? (k ? 0x20 : 0x80) : (k ? 0x01 : 0x04))) || (!k && ST->bg1_away)) continue;
        u8 dirs = init ? b2 : b1;
        for (u16 d = 0; d < 2; d++) {
            if (!(dirs & (d ? 0x80 : 0x40))) continue;
            if (init) { ST->lw_amp[k][d] = b2 & 0x3f; ST->lw_freq[k][d] = b1 & 0x1f; continue; }
            if (!d) { ST->lw_sa[k] = ST->lw_amp[k][0] & 0x0e; ST->lw_sp[k] = ST->lw_ph[k][0] & 31; }
            ST->lw_ph[k][d] += ST->lw_freq[k][d];
        }
    }
    if (!((b1 & (init ? 0x40 : 0x02)) || ((b1 & (init ? 0x80 : 0x04)) && ST->bg1_away))) return;
    u8 dirs = init ? b2 : b1, ph[2];
    for (u16 d = 0; d < 2; d++) {
        ph[d] = ST->wave_ph[d] & 31;
        if (!(dirs & (d ? 0x80 : 0x40))) continue;
        if (init) { ST->wave_amp[d] = b2 & 0x0e; ST->wave_freq[d] = b1 & 0x1f; }
        else ST->wave_ph[d] += ST->wave_freq[d];
    }
    extern void btl_bg_wave(u8 ha, u8 hph, u8 va, u8 vph);
    if (!init) btl_bg_wave(ST->wave_amp[0] | ST->bg1_away, ph[0], ST->bg1_away ? 0 : ST->wave_amp[1], ph[1]);
}
static __attribute__((noinline, optimize("Os"))) void copy_threads(u8 fn, u16 targets)
{
    u8 copies, delay;
    if ((fn & 0x7f) == 0x59 || (fn & 0x7f) == 0x44) {
        for (u16 k = 0; k < 10 * 8; k++) {
            Thread *t = &ST->th[k];
            if (!t->active) continue;
            t->attacker = t->target;
            t->apx = t->tpx; t->apy = t->tpy;
            if (!(t->target & 0x80)) t->flip = ST->chars[t->target & 3].facing;
        }
        return;
    }
    switch (fn & 0x7f) {
    case 0x20: copies = 5; delay = 8; break;
    case 0x25: case 0x4e: copies = 2; delay = 8; break;
    case 0x56: copies = 2; delay = 7; break;
    case 0x5e: copies = 1; delay = 4; break;
    case 0x47: copies = 3; delay = 3; break;
    case 0x30: copies = 7; delay = 0; break;
    case 0x4a: copies = 7; delay = 1; break;
    case 0x18: copies = 5; delay = 3; break;
    case 0x55: copies = 5; delay = 2; break;
    case 0x24: copies = 5; delay = 6; break;
    case 0x7a: copies = 7; delay = 4; break;
    case 0x78: copies = 3; delay = 3; break;
    case 0x53: copies = 5; delay = 2; break;
    case 0x4d: copies = 2; delay = 16; break;
    case 0x4c: copies = 7; delay = 6; break;
    case 0x31: copies = 2; delay = 0; break;
    case 0x1a: case 0x15: case 0x69: copies = 5; delay = 8; break;
    case 0x22: case 0x70: case 0x72: copies = 5; delay = 0; break;
    case 0x14: copies = 5; delay = 6; break;
    case 0x17: copies = 1; delay = 40; break;
    case 0x57: copies = 3; delay = 16; break;
    case 0x71: copies = 5; delay = 16; break;
    case 0x73: copies = 3; delay = 0; break;
    case 0x67: copies = 3; delay = 8; break;
    case 0x4b: copies = 7; delay = 1; break;
    case 0x6f: copies = 3; delay = 3; break;
    case 0x68: case 0x40: copies = 3; delay = 0; break;
    case 0x1c: copies = 3; delay = 0; break;
    case 0x7d: copies = 2; delay = 5; break;
    case 0x3a: case 0x42: case 0x48:
    case 0x28: {
        static const u8 by_n[7] = { 0, 5, 2, 1, 1, 0, 0 };
        u16 n = 0;
        for (u16 b = targets; b; b &= b - 1) n++;
        copies = by_n[min(n, 6)]; delay = (fn & 0x7f) == 0x42 ? 2 : (fn & 0x7f) == 0x48 ? 16 : 8;
        break;
    }
    default: return;
    }
    for (u16 slot = 0; slot < 10; slot++) {
        Thread *t = &ST->th[slot * 8];
        if (!t->active) continue;
        for (u16 c = 1; c <= copies; c++) {
            ST->th[slot * 8 + c] = ST->th[slot * 8 + c - 1];
            ST->th[slot * 8 + c].idx = c;
            ST->th[slot * 8 + c].counter = ST->th[slot * 8 + c - 1].counter + delay;
            ST->act[(slot * 8 + c) >> 5] |= lut_bit[(slot * 8 + c) & 31];
        }
    }
}
static u16 ground_mean(void)
{
    u16 sum[3] = { 0, 0, 0 }, g = 0x1000;
    for (u16 k = 1; k < 16; k++)
        for (u16 ch = 0; ch < 3; ch++) sum[ch] += (pal_cur[k] >> (1 + ch * 4)) & 7;
    for (u16 ch = 0; ch < 3; ch++) g |= divu(sum[ch] + 7, 15) << (1 + ch * 4);
    return g;
}
static u16 ground_dark(void)
{
    u16 used = 0, sum[3] = { 0, 0, 0 }, g = 0x1000;
    for (u16 n = 0; n < 8; n++) {
        u16 bk = 1, bl = 0xffff;
        for (u16 k = 1; k < 16; k++) {
            if (used >> k & 1) continue;
            u16 c = pal_cur[k], l = ((c >> 1) & 7) + ((c >> 5) & 7) + ((c >> 9) & 7);
            if (l < bl) { bl = l; bk = k; }
        }
        used |= 1 << bk;
        for (u16 ch = 0; ch < 3; ch++) sum[ch] += (pal_cur[bk] >> (1 + ch * 4)) & 7;
    }
    for (u16 ch = 0; ch < 3; ch++) g |= (sum[ch] >> 3) << (1 + ch * 4);
    return g;
}
static void add_ground(void)
{
    ST->ground = ground_mean();
    ST->ground_lay = 2;
}
static void scene_ground(void)
{
    u16 sum[3] = { 0, 0, 0 };
    for (u16 k = 1; k < 16; k++)
        for (u16 ch = 0; ch < 3; ch++) sum[ch] += (pal_cur[k] >> (1 + ch * 4)) & 7;
    u16 g = 0x1000;
    for (u16 ch = 0; ch < 3; ch++) {
        s16 v = divu(sum[ch] + 7, 15), d = lut_q7[ST->pal_rgb[0][ch] & 0x1f];
        v = ST->pal_sub[0] ? v - d : v + d;
        g |= clamp(v, 0, 7) << (1 + ch * 4);
    }
    ST->ground_lay = 6;
    if (g != ST->ground) { ST->ground = g; if (ST->gfx) pal_pick(); }
}

static const u8 genju_init[2][20] = {
    { 1, 5, 4, 7, 18, 0, 2, 3, 14, 19, 17, 23, 26, 21, 25, 13, 6, 9, 11, 24 },
    { 8, 22, 16, 12, 10, 20, 27, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff } };
#define GENJU_SPR0 0x55e6fu
#define GENJU_SPR1 0x58u
#define GENJU_BG1_0 0xaa090u
#define GENJU_BG1_1 0x27u
static bool ev_esper;

#define ESP_HIDE 0x48u
#define ESP_BACK 0x4c00u
static __attribute__((noinline, optimize("Os"))) void esper_class(u8 n)
{
    if (!ST->esp || (eb && eb != 4)) return;
    u8 m = 0;
    if (ESP_HIDE >> n & 1) m = 1;
#if BTL_PLANE_FX
    else if ((ESP_BACK >> n & 1) && !pb_li && !btl_pb_on) m = 2;
#endif
    if (!m) return;
    eb_mode = m; eb = 1; eb_k = 0;
    if (m == 1) btl_char_pal_off = 1;
}
static __attribute__((noinline, optimize("Os"))) void esper_init(u8 fn)
{
    if (ev_esper) {
        static const u8 ev[5] = { 2, 17, 7, 19, 4 };
        u8 g = fn == 0x79 ? (ST->sfx < 5 ? ev[ST->sfx] : 0xff) : fn >= 0x33 && fn <= 0x46 ? genju_init[0][fn - 0x33] :
               fn >= 0x68 && fn <= 0x6e ? genju_init[1][fn - 0x68] : 0xff;
        if (g != 0xff) esper_set(g, 1);
        return;
    }
    if (fn >= 0x33 && fn <= 0x46) {
        if (GENJU_SPR0 >> (fn - 0x33) & 1) { esper_set(genju_init[0][fn - 0x33], 0); esper_class(fn - 0x33); }
        else if (GENJU_BG1_0 >> (fn - 0x33) & 1) esper_set(genju_init[0][fn - 0x33], 1);
    }
    else if (fn >= 0x68 && fn <= 0x6e) {
        if (GENJU_SPR1 >> (fn - 0x68) & 1) esper_set(genju_init[1][fn - 0x68], 0);
        else if (GENJU_BG1_1 >> (fn - 0x68) & 1) esper_set(genju_init[1][fn - 0x68], 1);
    }
    else if (fn == 0x74) esper_set(28, 0);
}
COLD_OS static void init_fn(u8 fn, u8 *win)
{
    esper_init(fn & 0x7f);
    switch (fn & 0x7f) {
    case 0x18: ST->math = 0x02; ST->pause[1] = TRUE; *win |= 2; circle_init(0); break;
    case 0x13: ST->see_through = 2; ST->gnd1 = ground_dark();
    case 0x30: case 0x5b:
        ST->math = 0x01; *win |= 2; circle_init(0); break;
    case 0x20: ST->math = 0; *win |= 6; circle_init(0); break;
    case 0x5d: ST->math = 0x05; *win |= 4; circle_init(0); break;
    case 0x7a: ST->math = 0x02; *win |= 4; circle_init(2); ST->pause[2] = TRUE; break;
    case 0x2f:
        sketch_screen = sketch_map = sketch_quad = FALSE;
        break;
    case 0x09: ST->math = 0x01; ST->pause[1] = TRUE; break;
    case 0x0a: ST->math = 0x04; ST->pause[1] = TRUE; break;
    case 0x66: ST->pause[1] = TRUE; break;
    case 0x3d: ST->math = 0x02; *win |= 2; circle_init(4); circle_cost = 704; break;
    case 0x3e: ST->math = 0x01; *win |= 2; circle_init(0); circle_cost = 558; break;
    case 0x35: ST->math = 0x04; ST->see_through = 4; *win |= 2; circle_init(6); break;
    case 0x39: ST->math = 0x05; ST->see_through = 4; break;
    case 0x36: case 0x43: ST->math = 0x01; *win |= 4; circle_init(0);
        if ((fn & 0x7f) == 0x43) circle_cost = 492;
        break;
    case 0x40: ST->math = 0x04; ST->see_through = 4; break;
    case 0x42: *win |= 4; circle_init(0); circle_cost = 389; break;
    case 0x5a: ST->math = 0x01; *win |= 2; circle_init(2); circle_cost = 510; break;
    case 0x53: ST->pause[1] = TRUE; ST->math = 0x41; ST->see_through = 2; break;
    case 0x67: ST->math = 0x41; ST->see_through = 2; break;
    case 0x31: ST->math = 0x04; ST->pause[1] = TRUE; break;
    case 0x22: ST->pause[1] = TRUE; break;
    case 0x15: case 0x2d: case 0x23: case 0x58: ST->math = 0x04; break;
    case 0x17: case 0x5e: case 0x68: ST->math = 0x01; break;
    case 0x1a: ST->math = 0x04; *win |= 4; circle_init(0); ST->see_through = 4; circle_cost = 494; break;
    case 0x04: ST->math = 0x04; *win |= 2; circle_init(0); break;
    case 0x16: ST->math = 0x01; *win |= 2; circle_init(3); break;
    case 0x4c: ST->math = 0x02; *win |= 2; circle_init(3); break;
    case 0x0e: ST->math = 0x02; *win |= 2; circle_init(2); circle_cost = 612; break;
    case 0x2a: ST->math = 0x02; *win |= 4; circle_init(2); circle_cost = 576; break;
    case 0x29: ST->math = 0x02; *win |= 2; circle_init(6); circle_cost = 458; break;
    case 0x76: ST->math = 0x01; *win |= 2; circle_init(0); break;
    case 0x65: *win |= 4; circle_init(6); circle_cost = 632; break;
    case 0x49: ST->math = 0x01; break;
    case 0x4e: ST->math = 0x05; ST->pause[0] = ST->pause[2] = TRUE; break;
    case 0x51: ST->math = 0x05; ST->see_through = 4; break;
    case 0x1b: case 0x1c: ST->math = 0x01; break;
    case 0x56: ST->math = 0x01; ST->see_through = 2; ST->bake = 1; break;
    case 0x0f: case 0x11: ST->math = 0x01; ST->see_through = 2; break;
    case 0x25: ST->math = 0x03; break;
    case 0x47: ST->math = 0x02; break;
    case 0x38: ST->math = 0x02; esper_set(0, 0); scene_ground(); break;
    case 0x4a: ST->math = 0x02; break;
    case 0x52: ST->math = 0x01; *win |= 2; circle_init(1); ST->gnd1 = ground_dark(); break;
    case 0x03: ST->math = 0x04; *win |= 4; circle_init(1); ST->see_through = 4; break;
    case 0x50: ST->math = 0x01; *win |= 2; circle_init(6); add_ground(); ST->see_through = 2; break;
    case 0x5c: ST->math = 0x01; break;
    case 0x1f: ST->math = 0x02; ST->pause[1] = TRUE; *win |= 2; circle_init(0); ST->tpri_on = TRUE; break;
    case 0x19: ST->math = 0x41; *win |= 2; circle_init(0); ST->see_through = 2; break;
    case 0x54: ST->math = 0x45; *win |= 4; circle_init(0); ST->see_through = 4; break;
    case 0x55: ST->math = 0x04; *win |= 4; circle_init(3); ST->see_through = 4; break;
    case 0x28: ST->math = 0x04; *win |= 6; circle_init(6); ST->win_blk = 6; break;
    case 0x0c: ST->math = 0x04; *win |= 4; circle_init(0);
        ST->pause[1] = ST->pause[2] = TRUE;
        ST->see_through = ST->see_dith = 2; break;
    }
}
static bool layer_load(u8 li, u16 script, u8 pal)
{
    AnimLayer *L = &ST->lay[li];
    memset(L, 0, sizeof(AnimLayer));
    if (script == 0xffff && !li) layer_pal(L, pal);
    if (script == 0xffff) return FALSE;
    const u8 *gp = btl_attack_gfx_prop[script & 0x7fff];
    L->nopal = !pal && !(sketch_on && !li);
    L->bpp2 = gp[0] >> 7;
    L->base = ((((gp[0] >> 6) & 1) << 8) | gp[1]) * 32;
    L->frame_first = gp[2] | (gp[3] << 8);
    L->nframes = gp[0] & 0x3f;
    L->fw = gp[4];
    L->fh = gp[5];
    layer_pal(L, pal);
    for (u16 k = 0; k < EFFDIM_N; k++)
        if (btl_effdim[k][0] == (script & 0x7fff) && btl_effdim[k][1] == pal) L->palid = 245 + k;
    L->on = TRUE;
    L->anc = FALSE;
    if (li) ST->grid[li - 1].fi = 0xffff;
    return TRUE;
}

static bool play_prop(const u8 *prop, u8 attacker, u16 targets, u16 missed);
static u16 wpn_script = 0xffff;
u8 btl_fight_block[4];
u8 btl_dragon_horn;
static u8 blk_type, blk_slot, blk_fw, blk_fh;
static const u8 block_script[7] = { 0x45, 0x46, 0x48, 0x47, 0x40, 0x44, 0x43 };
static const u8 block_pal[7] = { 2, 2, 1, 0, 0, 1, 3 };
static u8 wpn_gfx, wpn_pal;
static u16 hit_spr = 0xffff;
static const u16 event_anim_prop[N_EVENT_ANIM] = { 257, 258, 259, 260, 261, 262, 263, 264, 265, 266, 267, 268, 269,
                                                   270, 271, 294, 384, 385, 273, 273 };
static bool event_anim(u8 n, u8 at, u16 targets)
{
    if (n >= N_EVENT_ANIM) return FALSE;
    esper_cut = n == 0;
    if (!n) btl_esper_regroup();
    ev_esper = n >= 0x05 && n <= 0x0d;
    bool shown = play_prop(&btl_bank_d0[0x7fb2 + event_anim_prop[n] * 14], at, targets, 0);
    ev_esper = FALSE;
    return shown;
}
volatile u8 dbg_evanim DBG_RAM;
DBG_CODE void btl_dbg_evanim(u16 mons)
{
    if (!DBGV(dbg_evanim) || DBGV(dbg_evanim) >= 0x80) return;
    u8 n = DBGV(dbg_evanim) - 1;
    dbg_evanim = 0;
    dbg_evanim = event_anim(n, 0, mons << 4) ? 0x81 : 0x80;
}
volatile u16 dbg_prop DBG_RAM;
volatile u8 dbg_figanim DBG_RAM, dbg_figanim_sp DBG_RAM, dbg_tg DBG_RAM;
DBG_CODE void btl_dbg_prop(u16 mons)
{
    u16 tg = DBGV(dbg_tg) == 1 ? 1 : DBGV(dbg_tg) == 3 ? 0x0f : DBGV(dbg_tg) == 2 ? (mons & -mons) << 4 : mons << 4;
    u8 who = 0;
    if (DBGV(dbg_tg) == 3) { who = 0x84; for (u16 m = mons; m && !(m & 1); m >>= 1) who++; }
    if (DBGV(dbg_prop) && DBGV(dbg_prop) < 0x8000) {
        u16 p = DBGV(dbg_prop) - 1;
        dbg_prop = 0;
        dbg_prop = play_prop(&btl_bank_d0[0x7fb2 + p * 14], who, tg, 0) ? 0x8001 : 0x8000;
    }
    if (DBGV(dbg_figanim) && DBGV(dbg_figanim) < 0x80) {
        u8 k = DBGV(dbg_figanim) - 1;
        dbg_figanim = 0;
        bool shown = DBGV(dbg_figanim_sp) ? btl_play_fight(k, TRUE, TRUE, 0x84, 1, 0) : btl_play_fight(k, FALSE, FALSE, 0, tg, 0);
        dbg_figanim = shown ? 0x81 : 0x80;
    }
}
bool btl_play_attack(u8 anim, u8 attacker, u16 targets, u16 missed, u16 reflected)
{
    reflect_mask = reflected & targets;
    bool shown = play_prop(&btl_bank_d0[0x7fb2 + anim * 14], attacker, targets, missed);
    reflect_mask = 0;
    return shown;
}
bool btl_play_sketch(u8 attacker, u16 targets, u16 missed)
{
    u8 m = 0;
    while (m < 6 && !(targets & (0x10 << m))) m++;
    if (m == 6) return FALSE;
    btl_sketch_cells(&sketch_cells, m);
    sketch_on = TRUE;
    bool shown = play_prop(&btl_bank_d0[0x7fb2 + 300 * 14], attacker, targets, missed);
    sketch_on = sketch_screen = sketch_map = sketch_quad = FALSE;
    return shown;
}
bool btl_play_cmd(u16 prop, u8 attacker, u16 targets, bool step)
{
    bool party = !(attacker & 0x80);
    if (step && party) ST->step_fwd[attacker & 3] = 1;
    bool shown = play_prop(&btl_bank_d0[0x7fb2 + prop * 14], attacker, targets, 0);
    if (party) ST->step_fwd[attacker & 3] = 0;
    return shown;
}

static const u16 mon_exit_prop[18] = { 0, 390, 361, 363, 365, 367, 369, 396, 371, 373, 375, 377, 391, 0, 394, 0, 0, 0 };
static const u16 mon_entry_prop[18] = { 0, 360, 362, 364, 366, 368, 370, 397, 372, 374, 376, 378, 0, 0, 395, 398, 0, 0 };
bool btl_monster_entry_exit(u8 type, u8 mask, bool exiting)
{
    u16 p = type < 18 ? (exiting ? mon_exit_prop : mon_entry_prop)[type] : 0;
    if (!p || !(mask & 0x3f)) return FALSE;
    u8 first = 0;
    while (!(mask >> first & 1)) first++;
    band_only = type == 11;
    fade_cut = type == 8 || type == 9;
    bool shown = play_prop(&btl_bank_d0[0x7fb2 + p * 14], 0x84 + first, (u16)(mask & 0x3f) << 4, 0);
    band_only = fade_cut = FALSE;
    return shown;
}
bool btl_band_y(s16 *y)
{
    const Thread *t = &ST->th[BG1_THREAD + 1];
    if (!ST->gfx || !t->active) return FALSE;
    *y = t->py + t->oy;
    return TRUE;
}
bool btl_band_x(s16 *x)
{
    const Thread *t = &ST->th[BG1_THREAD + 1];
    if (!ST->gfx || !t->active) return FALSE;
    *x = t->px + t->ox;
    return TRUE;
}

u8 btl_behind_bg;
u8 btl_echo_slot = 0xff, btl_echo_mask, btl_echo_n;
bool btl_play_fight(u8 idx, bool monster, bool special, u8 attacker, u16 targets, u16 missed)
{
    const u8 *w = special ? monster_attack_anim_prop[idx < 35 ? idx : 0] : weapon_anim_prop[idx < 93 ? idx : 0];
    u16 hit = w[3];
    if (special && hit >= 0x60) hit += 0x200;
    blk_type = 0;
    if (monster)
        for (u16 s = 0; s < 4; s++)
            if ((targets & (1 << s)) && btl_fight_block[s] && btl_fight_block[s] <= 7) {
                blk_type = btl_fight_block[s]; blk_slot = s;
                const u8 *gp = btl_attack_gfx_prop[block_script[blk_type - 1]];
                blk_fw = gp[4]; blk_fh = gp[5];
                break;
            }
    bool whiff = !(targets & ~missed);
    if (whiff || blk_type) hit = 0xffff;
    hit_spr = (!monster && !special && (w[5] & 0x80) && hit != 0xffff) ? hit : 0xffff;
    if (hit_spr != 0xffff) hit = 0xffff;
    u8 prop[14] = { 0xff, 0xff, hit & 0xff, hit >> 8, 0xff, 0xff, 0, w[4], 0, blk_type ? 0xa0 : whiff ? 0x0d : w[6], 0, 0xff, 0xff, 0 };
    extern u8 btl_fight_hand;
    u8 side = monster ? 0 : (ST->chars[attacker & 3].facing ^ (btl_fight_hand == 1)) & 1;
    wpn_gfx = w[side];
    wpn_script = monster ? 0x62 : w[side];
    if (blk_type) wpn_script = 0xffff;
    wpn_pal = w[2];
    extern u8 btl_fight_again;
    if (!monster) ST->step_fwd[attacker & 3] = 1 + btl_fight_again;
    btl_behind_bg = 0;
    for (u16 k = 0; k < 4; k++)
        if (targets & (1 << k)) {
            for (u16 j = 0; j < 4; j++) if (ST->chars[j].pos_y <= ST->chars[k].pos_y) btl_behind_bg |= 1 << j;
            break;
        }
    bool shown = play_prop(prop, attacker, targets, missed);
    blk_type = 0;
    btl_behind_bg = 0;
    if (!monster) ST->step_fwd[attacker & 3] = 0;
    wpn_script = 0xffff;
    hit_spr = 0xffff;
    return shown;
}
COLD_OS static bool play_prop(const u8 *prop, u8 attacker, u16 targets, u16 missed)
{
    u16 scr[3] = { prop[0] | (prop[1] << 8), prop[2] | (prop[3] << 8), prop[4] | (prop[5] << 8) };
    if (!targets) return FALSE;
    memset(ST->th, 0, sizeof(ST->th));
    memset(ST->act, 0, sizeof(ST->act));
    memset(ST->pause, 0, sizeof(ST->pause));
    deep_any = FALSE;
    memset(ST->cyc, 0, sizeof(ST->cyc));
    memset(ST->bg1_rgb, 0, sizeof(ST->bg1_rgb));
    memset(ST->bg3_rgb, 0, sizeof(ST->bg3_rgb));
    ST->bg3_dark = FALSE;
    ST->gnd1 = 0;
    if (ST->bake_side) btl_unbake_aura_side();
    ST->bake = 0;
    ST->bake_side = FALSE;
    ST->npick = EFF_FREE ? 13 : 3;
    for (u16 k = 0; k < ST->npick; k++) ST->pick_slot[k] = EFF_FREE ? 3 + k : 8 + k;
    ST->resv = 0;
    {
        u16 k = (u16)(prop - &btl_bank_d0[0x7fb2]) / 14;
        ST->picks_only = k == 260 || k == 261 || k == 365 || k == 366;
    }
#if BTL_PLANE_FX
    {
        u32 o = (u32)(prop - &btl_bank_d0[0x7fb2]);
        u16 n = o < FX_PATH_N * 14u ? divu_hw(o, 14) : 0xffff;
        pf_path = n != 0xffff ? fx_path[n >> 2] >> (n & 3) * 2 & 3 : PF_AUTO;
        pb_find(n);
    }
#endif
    memset(ST->bg1_add, 0, sizeof(ST->bg1_add));
    ST->bgw[0] = ST->bgw[1] = 0;
    ST->bg1_dark = FALSE;
    ST->dis_see = ST->dis_hide = 0;
    ST->math = 0;
    ST->tpri_on = FALSE;
    ST->see_through = ST->see_dith = 0;
#if BTL_PLANE_FX
    pf_add = pf_fdm = 0;
#endif
    ST->hrand = FALSE;
    ST->bg1_away = FALSE;
    bg_shake = 0; vec_own = FALSE;
    btl_bg_scroll(0, 0);
    ST->sfx = prop[9];
    ST->win = 0;
    ST->win_blk = 0;
    ST->ground = 0; ST->ground_lay = ST->blue = 0; hud_bands_off();
    ST->bg_cnt = 0;
    ST->esp = 0; ST->esp_li = 0;
    memset(ST->spr_rgb, 0, sizeof(ST->spr_rgb));
    init_fn(prop[10], &ST->win);
    if (ST->tpri_on)
        for (u16 m = 0; m < 6; m++) if (targets >> (4 + m) & 1) btl_mon_priority(m, TRUE);
    pss_who = (prop[10] & 0x7f) == 0x77 && !(attacker & 0x80) ? attacker & 3 : 0xff;
    pss_on = FALSE;
    if ((ST->see_through & 4) && (ST->math & 0x44) == 0x44) btl_behind_bg = 0x0f;
    bool any = FALSE;
    if (scr[2] != 0xffff && btl_attack_script_ptrs[scr[2] & 0x7fff] == 0x5f6c) { scr[2] = 0xffff; anim_sfx = ST->sfx; }
    if (scr[1] == 0x14f) circle_cost = 379;
    if (scr[1] != 0xffff && btl_attack_script_ptrs[scr[1] & 0x7fff] == 0x5fa2) scr[1] = 0xffff;
    ST->streak = scr[1] == 0x16b;
    if (ST->streak) { ST->streak_g = ground_mean(); ST->bg1_dark = TRUE; ST->bgw[0] |= 2; }
#if BTL_PLANE_FX
    pf_yhold = scr[1] == 0x9e;
#endif
    if (scr[1] == 0x9e) btl_behind_bg = 0x0f;
    if (scr[1] == 0x79) { ST->see_through &= ~2; add_ground(); }
    if (scr[1] == 0x81 || scr[1] == 0x172 || scr[1] == 0x25e) ST->see_through |= 2;
    if (scr[1] == 0x25e) {
        add_ground();
        ST->ground = (ST->ground & ~0xe0e) | min((ST->ground & 0xe) + 4, 0xe) | min((ST->ground & 0xe00) + 0x400, 0xe00);
        ST->win |= 2; circle_init(6);
    }
    bool mute3 = scr[2] == 0x18e;
    for (u16 li = 0; li < 3; li++)
        any |= li || wpn_script == 0xffff ? layer_load(li, scr[li], prop[6 + li]) : scr[0] != 0xffff;
    if (wpn_script != 0xffff) any |= layer_load(0, wpn_gfx, wpn_pal);
    if (reflect_mask) {
        reflect_layer = 0;
        if (ST->lay[0].on && (targets & ~reflect_mask)) {
            if (!ST->lay[2].on) reflect_layer = 2;
            else if (!ST->lay[1].on || scr[1] == 0xd6) reflect_layer = 1;
            else reflect_mask = 0;
        }
        if (reflect_mask) {
            any |= layer_load(reflect_layer, 0x42, 1);
            AnimLayer *L = &ST->lay[reflect_layer];
            L->frame_first -= 29;
            L->nframes = 30;
            L->blk = btl_block_tiles;
            L->palid = 244;
            for (u16 v = 0; v < 8; v++) {
                L->pal[v] = btl_block_pal[4][v];
                L->snes[v] = btl_block_pal_snes[4][v];
            }
        }
    }
    if (blk_type) {
        AnimLayer *L = &ST->lay[0];
        memset(L, 0, sizeof(AnimLayer));
        L->on = TRUE;
        L->blk = btl_block_tiles;
        L->frame_first = 278;
        L->nframes = 31;
        L->fw = blk_fw; L->fh = blk_fh;
        for (u16 v = 0; v < 8; v++) { L->pal[v] = btl_block_pal[block_pal[blk_type - 1]][v]; L->snes[v] = btl_block_pal_snes[block_pal[blk_type - 1]][v]; L->perm[v] = v; }
        L->palid = 240 + block_pal[blk_type - 1];
        any = TRUE;
    }
    if (mute3) ST->lay[2].on = FALSE;
    if (!any) return FALSE;
    cache_flush(3);
    ST->npick = EFF_FREE ? 13 : 3;
    for (u16 k = 0; k < ST->npick; k++) ST->pick_slot[k] = EFF_FREE ? 3 + k : 8 + k;
    for (u16 k = 0; k < ST->npick; k++) ST->pal_save[k] = pal_cur[EFF_CRAM(ST->pick_slot[k])];
    spr_idle = !reflect_mask && scr[0] != 0xffff && wpn_script == 0xffff && !blk_type && (prop[11] & prop[12]) == 0xff
               && S(btl_attack_script_ptrs[scr[0] & 0x7fff] + 2) == 0xff;
    ST->m7 = scr[1] == 0x01b7;
    ST->wob_new = TRUE;
    pal_pick();
    u8 first = 0xff, cnt = 1;
    {
        s16 sum = 0, n = 0;
        for (u16 k = 0; k < 10; k++) {
            if (!(targets & (1 << k))) continue;
            s16 cx, cy, top, bot; u8 w;
            if (k >= 4) btl_mon_box(k - 4, &cx, &cy, &top, &bot, &w);
            else cx = ST->chars[k].pos_x + ST->chars[k].off_x + 8;
            sum += cx; n++;
        }
        ST->bio_tx = n ? divs_hw(sum, n) : 128;
    }
    for (u16 k = 0; k < 10; k++) {
        if (!(targets & (1 << k))) continue;
        u8 tg = k < 4 ? k : 0x80 | k;
        if (first == 0xff) first = tg;
        if (reflect_mask & (1 << k)) {
            thread_create2(k * 8, attacker, tg, btl_attack_script_ptrs[0x42], &ST->lay[reflect_layer]);
            continue;
        }
        if (!ST->lay[0].on || (scr[0] & 0x8000)) continue;
        Thread *t = thread_create2(k * 8, attacker, tg, btl_attack_script_ptrs[scr[0] & 0x7fff], &ST->lay[0]);
        t->counter = cnt;
        cnt += prop[13];
        t->missed = (missed >> k) & 1;
    }
    if (wpn_script != 0xffff && first != 0xff) {
        Thread *t = thread_create2((attacker & 0x0f) * 8, attacker, first, btl_attack_script_ptrs[wpn_script], &ST->lay[0]);
        t->px = t->apx;
        t->py = t->apy;
        if (hit_spr != 0xffff)
            for (u16 k = 0; k < 10; k++) {
                if (!(targets & (1 << k)) || ((missed >> k) & 1)) continue;
                Thread *h = thread_create2(k * 8 + 1, attacker, k < 4 ? k : 0x80 | k, btl_attack_script_ptrs[hit_spr], &ST->lay[0]);
                h->counter = 1;
            }
    }
    if (blk_type) {
        Thread *t = thread_create2(blk_slot * 8, attacker, blk_slot, btl_attack_script_ptrs[block_script[blk_type - 1]], &ST->lay[0]);
        t->counter = 1;
    }
    copy_threads(prop[10], targets);
    if (scr[1] == 0xb7 && ST->lay[1].on) {
        ST->lay[2].on = FALSE;
        ST->ground_lay = 1;
        pal_pick();
    }
    for (u16 li = 1; li < 3; li++) {
        if ((!ST->lay[li].on && !(li == 2 && mute3)) || scr[li] == 0xffff) continue;
        Thread *t = thread_create2(BG1_THREAD + li - 1, attacker, first, btl_attack_script_ptrs[scr[li] & 0x7fff], &ST->lay[li]);
        t->layer = li;
        t->missed = !(targets & ~missed);
        if (scr[li] == 0x25e) {
            ST->cx = t->apx + (t->flip ? 64 : -64); ST->cy = t->apy; ST->csize = ST->vsize = 61;
            circle_update();
        }
    }
    u16 ex = prop[11] | (prop[12] << 8);
    if (ex != 0xffff && ST->lay[0].on) {
        u8 fn = prop[10] & 0x7f, n = fn == 0x5b ? 3 : (ex & 0x8000) ? 1 : fn == 0x12 ? 3 : fn == 0x11 ? 6 : 1;
        for (u16 i = 0; i < n; i++) {
            Thread *t = thread_create2((attacker & 0x0f) * 8 + 1 + i, attacker, first != 0xff ? first : attacker,
                                       btl_attack_script_ptrs[ex & 0x7fff], &ST->lay[0]);
            t->counter = 1;
            if (fn == 0x5b) t->idx = i;
            if (fn == 0x11) {
                t->counter = 1 + (i >> 1) * 8;
                t->frame_off = i >> 1;
                t->vang = (i & 1) ? 0x80 : 0;
                t->vtotal = (i & 1) ? 0xff : 0;
            }
        }
    }
    memset(ST->wave_amp, 0, 6);
    memset(ST->lw_amp, 0, 12);
    ST->lw_type[0] = 3; ST->lw_type[1] = 5;
    ST->lw_sa[0] = ST->lw_sa[1] = 0xff;
    if (ev_defer) { ev_pending = TRUE; return TRUE; }
    prop_run();
    if (pss_who != 0xff) {
        BtlChar *c = &ST->chars[pss_who];
        c->off_x = c->off_y = 0;
        if (pss_on) c->hidden = TRUE;
        pss_who = 0xff;
    }
    return TRUE;
}
static void prop_run(void)
{
    pace_wait = pace_acc = 0; pace_on = FALSE;
#if BTL_PLANE_FX
    pf_full = FALSE;
#endif
    ST->gfx = btl_anim_on = TRUE;
    exec_threads();
    ST->gfx = btl_anim_on = FALSE;
#if BTL_PLANE_FX
    pf_clear(TRUE);
#endif
    btl_esper_hide = btl_esper_noind = btl_char_pal_off = 0;
    esper_unload();
    eb_end();
    ST->esp = 0; ST->esp_li = 0; ST->esp_res = 0; ST->esp_sent = 0;
#if BTL_PLANE_FX
    pb_fade_end();
#endif
    oval_end();
    { extern void btl_bg_wave(u8 ha, u8 hph, u8 va, u8 vph); btl_bg_wave(0xff, 0, 0, 0); }
    btl_behind_bg = 0;
    deep_any = FALSE;
    btl_draw_static(FALSE);
    for (u16 m = 0; m < 6; m++) btl_mon_priority(m, FALSE);
    btl_mon_sink_done();
    btl_target_pal_end();
    for (u16 k = 0; k < ST->npick; k++) { pal_cur[EFF_CRAM(ST->pick_slot[k])] = ST->pal_save[k]; pal_load(EFF_CRAM(ST->pick_slot[k]), 1); }
}
