#include "game.h"
#include "march_data.h"
#include "battle_data.h"
#include "mem.h"

#define T_RING      TILE_USER_INDEX
#define RING_ROWS   ((MARCH_RING + 7) / 8)
#define T_TOWN      (T_RING + RING_ROWS * 32)
#define T_SPR       (T_TOWN + MARCH_TOWN_TILES)
#define T_FONT      (T_SPR + MARCH_SPR_TILES)
#define FONT_TILE(pal, g, half) (T_FONT + (((pal) * MARCH_FONT_TILES + (g)) << 1) + (half))
#define TOWN_V0     (0x38 - 8)
#define LIGHTS_AT   203
#define M_FRAMES    3520
#undef VDP_SAFE
#undef VDP_SAFE_TM
#define VDP_SAFE(call) call
#define VDP_SAFE_TM(tm, call) call
#define xbuf        ((u8 *)arena)
#define rowbuf      ((u16 *)(arena + 0x200))
#define scale_tbl   ((u32 *)(arena + 0xe00))
#define vs_tbl(k)   ((u16 *)(arena + 0x1000 + (k) * 0x200))
#define line_d      ((u8 *)(arena + 0x1400))
#define lit_pal     ((u16 *)(arena + 0x1800))
#define credit_map  ((u16 *)(arena + 0x1980))
#define credit_hs   ((s16 *)(arena + 0x1b80))
#define flakes      ((Flake *)(arena + 0x1c00))
static volatile const u16 *vs_front;
static u8 vs_back;
static u8 band_top[MARCH_BANDS];
static u8 ph[MARCH_BANDS];
__attribute__((used, externally_visible)) u16 march_stat[4];

#define HINT_FIRST  ((MARCH_GROUND - 2) / 2)
#define SKY_SCROLL  132
#if SKY_SCROLL < MARCH_RING || SKY_SCROLL + MARCH_GROUND > 256
#error "the sky's scroll must show only lines below the rings"
#endif
#define S_(x) #x
#define S(x) S_(x)
__attribute__((used, externally_visible)) const u16 *volatile vs_hint;
__attribute__((used, externally_visible)) volatile u16 march_town_v;
void march_hint(void);
__asm__(
    "march_hint_first:\n\t"
    "move.w #0x8A00,0xC00004\n\t"
    "move.l #march_hint,hintCaller+2\n"
    ".globl march_hint\n"
    "march_hint:\n\t"
    "movem.l %d0/%a0,-(%sp)\n\t"
    "moveq #0,%d0\n\t"
    "move.b 0xC00008,%d0\n\t"
    "cmp.b #224,%d0\n\t"
    "bcc.s 1f\n\t"
    "add.w %d0,%d0\n\t"
    "movea.l vs_hint,%a0\n\t"
    "move.l #0x40000010,0xC00004\n\t"
    "move.w (%a0,%d0.w),0xC00000\n\t"
    "movem.l (%sp)+,%d0/%a0\n\t"
    "rte\n"
    "1:\n\t"
    "move.w #0x8A00+" S(HINT_FIRST) ",0xC00004\n\t"
    "move.l #march_hint_first,hintCaller+2\n\t"
    "move.l #0x40000010,0xC00004\n\t"
    "move.w #" S(SKY_SCROLL) ",0xC00000\n\t"
    "move.l #0x40020010,0xC00004\n\t"
    "move.w march_town_v,0xC00000\n\t"
    "movem.l (%sp)+,%d0/%a0\n\t"
    "rte");
#define march_map   ((const u8 *)&mode_ram)
#define MARCH_MAP_BYTES 4096

#define xhi (xbuf + 256)
static void expand(u16 r, u16 c0, u16 n)
{
    const u8 *m = &march_map[((r >> 3) & 63) * 64 + c0];
    u8 *lo = xbuf, *hi = xbuf + 256;
    const u8 *px = march_tile_px + (r & 7) * 8;
    u32 v;
    u16 t;
    n--;
    __asm__ volatile(
        "1:\n\t"
        "moveq #0,%[t]\n\t" "move.b (%[m])+,%[t]\n\t" "lsl.w #6,%[t]\n\t"
        "move.l (%[px],%[t].w),%[v]\n\t" "move.l %[v],(%[lo])+\n\t" "lsl.l #4,%[v]\n\t" "move.l %[v],(%[hi])+\n\t"
        "move.l 4(%[px],%[t].w),%[v]\n\t" "move.l %[v],(%[lo])+\n\t" "lsl.l #4,%[v]\n\t" "move.l %[v],(%[hi])+\n\t"
        "dbra %[n],1b"
        : [m] "+a" (m), [lo] "+a" (lo), [hi] "+a" (hi), [n] "+d" (n), [t] "=&d" (t), [v] "=&d" (v)
        : [px] "a" (px)
        : "cc", "memory");
}
typedef struct { u16 x, y, vx, vy; u8 list, pad; } Flake;
#define SNOW_MAX    28

_Static_assert(0x200 + MARCH_BANDS * 128 <= 0xe00, "the march's rows in the arena");
extern bool march_gen(u32 *tbl, const u32 *spans, const u8 *band_a, const u8 *band_c0, u16 bands);
static void scales_build(void)
{
    extern u8 lut_buf[8][256], pose_buf[6][192];
    extern void obj_bufs_lent(void);
    obj_bufs_lent();
    const u32 spans[] = { (u32)&mode_ram + MARCH_MAP_BYTES, (u32)&mode_ram + sizeof(mode_ram), (u32)txtbuf, (u32)txtbuf + TXTBUF_SIZE,
                          (u32)lut_buf, (u32)lut_buf + 8 * 256, (u32)pose_buf, (u32)pose_buf + 6 * 192,
                          (u32)(scale_tbl + MARCH_BANDS), (u32)arena + 0x1000, (u32)(flakes + SNOW_MAX), (u32)arena + ARENA_SIZE,
                          (u32)line_d + 224 - MARCH_GROUND, (u32)arena + 0x1600, 0 };
    if (!march_gen(scale_tbl, spans, march_band_a, march_band_c0, MARCH_BANDS)) SYS_die("march: scales");
}
static void scale(u8 b, u16 *out)
{
    register const u8 *hi __asm__("a0") = xhi;
    register const u8 *lo __asm__("a1") = xbuf;
    register u8 *o0 __asm__("a2") = (u8 *)out;
    register u8 *o1 __asm__("a3") = (u8 *)(out + 32);
    __asm__ volatile("jsr (%[f])"
        : "+a" (o0), "+a" (o1)
        : [f] "a" (scale_tbl[b]), "a" (hi), "a" (lo)
        : "d0", "cc", "memory");
}
static u16 row_at[MARCH_BANDS];
static void make_row(u8 b, s16 s, u16 g)
{
    expand(s & 511, march_band_c0[b], march_band_nc[b]);
    scale(b, rowbuf + b * 64);
    if (b < MARCH_HAZE)
        sprpal_conv(march_haze_lut + march_haze_lv[b] * 512 + (s & 1) * 256, (const u8 *)(rowbuf + b * 64), (u8 *)(rowbuf + b * 64), 4);
    row_at[b] = (T_RING + (g >> 3) * 32) * 32 + (g & 7) * 4;
}
static void put_row(u8 b, TransferMethod tm)
{
    u16 *out = rowbuf + b * 64;
    if (tm == DMA_QUEUE) {
        DMA_queueDma(DMA_VRAM, out, row_at[b], 32, 32);
        DMA_queueDma(DMA_VRAM, out + 32, row_at[b] + 2, 32, 32);
    } else {
        DMA_doDma(DMA_VRAM, out, row_at[b], 32, 32);
        DMA_doDma(DMA_VRAM, out + 32, row_at[b] + 2, 32, 32);
    }
}
static void build_vs(u8 b, u8 p)
{
    u16 y = band_top[b], y1 = b + 1 < MARCH_BANDS ? band_top[b + 1] : 224;
    u16 *v = vs_tbl(vs_back) + y;
    const u8 *d = line_d + (y - MARCH_GROUND);
    u16 n = march_band_n[b], c = march_band_base[b] - y, cnt = y1 - y - 1, k;
    __asm__ volatile(
        "moveq #0,%[k]\n"
        "1:\n\t"
        "move.b (%[d])+,%[k]\n\t" "add.b %[p],%[k]\n\t"
        "cmp.b %[n],%[k]\n\t" "bcs.s 2f\n\t" "sub.b %[n],%[k]\n"
        "2:\n\t"
        "add.b %[c],%[k]\n\t" "move.w %[k],(%[v])+\n\t" "subq.b #1,%[c]\n\t"
        "dbra %[cnt],1b"
        : [d] "+a" (d), [v] "+a" (v), [c] "+d" (c), [cnt] "+d" (cnt), [k] "=&d" (k)
        : [p] "d" ((u16)p), [n] "d" (n)
        : "cc", "memory");
}
typedef struct { u16 cur[16]; const u16 *tgt; u8 speed, cnt, f1, i0; } Fade;

static void fade_to(Fade *fd, const u16 *tgt, u8 speed)
{
    fd->tgt = tgt; fd->speed = speed; fd->cnt = 1; fd->f1 = 31;
}

static void fade_start(Fade *fd, const u16 *tgt, u8 speed)
{
    memset(fd->cur, 0, sizeof(fd->cur));
    fd->i0 = 0;
    fade_to(fd, tgt, speed);
}
static bool fade_step(Fade *fd)
{
    if (!fd->f1) return FALSE;
    if (fd->cnt) { fd->cnt--; return FALSE; }
    for (u16 i = fd->i0; i < 16; i++) {
        u16 c = fd->cur[i], t = fd->tgt[i], out = 0;
        for (u16 sh = 0; sh < 15; sh += 5) {
            s16 v = (c >> sh) & 31, d = ((t >> sh) & 31) - v;
            if (d < 0) v--;
            else if (d && d >= fd->f1) v++;
            out |= v << sh;
        }
        fd->cur[i] = out;
    }
    fd->f1--;
    fd->cnt = fd->speed - 1;
    return TRUE;
}
#define C53(v) (((v) * 7 + 15) / 31)
static const u8 c53[32] = { C53(0), C53(1), C53(2), C53(3), C53(4), C53(5), C53(6), C53(7), C53(8), C53(9), C53(10),
    C53(11), C53(12), C53(13), C53(14), C53(15), C53(16), C53(17), C53(18), C53(19), C53(20), C53(21), C53(22),
    C53(23), C53(24), C53(25), C53(26), C53(27), C53(28), C53(29), C53(30), C53(31) };
#undef C53
static void put_pal_n(u16 first, const u16 *c, u16 n)
{
    u16 *o = pal_cur + first;
    for (u16 i = 0; i < n; i++, c++) *o++ = c53[*c & 31] << 1 | c53[(*c >> 5) & 31] << 5 | c53[(*c >> 10) & 31] << 9;
    PAL_setColors(first, pal_cur + first, n, DMA_QUEUE);
}
#define put_pal(first, c) put_pal_n(first, c, 16)
static const u8 armor_x[3] = { 0x68, 0x48, 0x78 }, armor_y0[3] = { 0xc0, 0x80, 0x90 };
static const s8 part_dx[6] = { 4, 0, -3, -5, 4, 4 }, part_dy[6] = { -8, 0, -32, -32, 8, 8 };
static const u8 move_delay[3] = { 0x01, 0x0a, 0x07 }, move_frames[3] = { 0x5a, 0x28, 0x2d };
static const s16 move_vel[3] = { -0x60, -0xa0, -0x80 };
static const u8 bob_tbl[] = { 1, 4, 2, 8, 1, 4, 0, 4, 0, 0xff };
typedef struct { u8 k, d, pose, size, h; s16 dx, dy; u16 attr; } Part;
typedef struct {
    Part part[3][6];
    u16 y[3];
    u8 mstate[3], mcnt[3];
    u8 bob_i, bob_d;
} Armors;
static void part_pose(Part *pt, u16 p, s16 dx, s16 dy)
{
    u8 pose = march_anims[p][pt->k][0];
    pt->pose = pose;
    if (pose == 255) return;
    const MarchPose *ps = &march_poses[pose];
    pt->dx = dx + ps->dx; pt->dy = dy + ps->dy;
    pt->size = ps->size; pt->h = ((ps->size & 3) + 1) * 8;
    pt->attr = TILE_ATTR_FULL(PAL3, 1, 0, 0, T_SPR + ps->tile);
}
static void armors_start(Armors *ar)
{
    for (u16 i = 0; i < 3; i++) {
        ar->y[i] = armor_y0[i] << 8; ar->mstate[i] = 0; ar->mcnt[i] = move_delay[i];
        for (u16 p = 0; p < 6; p++) {
            Part *pt = &ar->part[i][p];
            pt->k = 0; pt->d = march_anims[p][0][1] + i * 8;
            part_pose(pt, p, armor_x[i] + part_dx[p], part_dy[p]);
        }
    }
    ar->bob_i = 0; ar->bob_d = 8;
}
static u16 armors_frame(Armors *ar)
{
    u8 bob0 = ar->bob_i;
    bool changed = FALSE;
    for (;;) {
        if (ar->bob_d == 0xff) { ar->bob_i = 0; ar->bob_d = bob_tbl[1]; continue; }
        if (!ar->bob_d) { ar->bob_i += 2; ar->bob_d = bob_tbl[ar->bob_i + 1]; continue; }
        ar->bob_d--; break;
    }
    if (ar->bob_i != bob0) changed = TRUE;
    for (u16 i = 0; i < 3; i++) {
        if (ar->mstate[i] == 0) { if (ar->mcnt[i]) ar->mcnt[i]--; else { ar->mstate[i] = 1; ar->mcnt[i] = move_frames[i]; } }
        else if (ar->mstate[i] == 1 && ar->mcnt[i]) { ar->y[i] += move_vel[i]; ar->mcnt[i]--; changed = TRUE; }
        Part *pt = ar->part[i];
        for (u16 p = 0; p < 6; p++, pt++) {
            if (pt->d && pt->d < 0xfe) pt->d--;
            else if (pt->d != 0xfe) {
                for (;;) {
                    if (pt->d == 0xff) { pt->k = 0; pt->d = march_anims[p][0][1]; }
                    else if (!pt->d) { pt->k++; pt->d = march_anims[p][pt->k][1]; }
                    else if (pt->d == 0xfe) break;
                    else { pt->d--; break; }
                }
                part_pose(pt, p, armor_x[i] + part_dx[p], part_dy[p]);
                changed = TRUE;
            }
        }
    }
    if (!changed) return 0;
    u8 bob = bob_tbl[ar->bob_i] + 1;
    VDPSprite *spr = vdpSpriteCache;
    u16 n = 0;
    for (u16 i = 0; i < 3; i++) {
        u8 ay = (ar->y[i] >> 8) + bob;
        const Part *pt = ar->part[i];
        for (u16 p = 0; p < 6; p++, pt++) {
            if (pt->pose == 255) continue;
            s16 y = (u8)(ay + pt->dy);
            if (y + pt->h > 256) y -= 256;
            else if (y >= 224) continue;
            spr->y = y + 0x80; spr->size = pt->size; spr->link = ++n; spr->attribut = pt->attr;
            spr->x = pt->dx + 0x80;
            spr++;
        }
    }
    return n;
}
#define SNOW_TOP    112
#define SNOW_LINES  212
static u8 n_flakes, rand_n;
static u8 snow_rand(u16 ps) { return rng_tbl[(u8)((u8)ps + ++rand_n)]; }

static u16 other_tasks(u16 ps)
{
    static const u8 fade_speed[9] = { 1, 2, 4, 6, 3, 2, 2, 2, 4 };
    u16 n = 21;
    for (u16 i = 0; i < 9; i++) if (ps < fade_speed[i] * 31 + 2) n++;
    for (u16 i = 0; i < 3; i++) if (ps < move_delay[i] + move_frames[i] + 2) n++;
    if (ps >= LIGHTS_AT) n += 2;
    return n;
}
static void snow_pass(u16 ps, u16 n)
{
    if (n_flakes < SNOW_MAX && n_flakes + other_tasks(ps) < 0x77) {
        Flake *fl = &flakes[n_flakes++];
        fl->list = march_snow_at[ps & 7];
        u8 r = snow_rand(ps);
        fl->x = r << 8; fl->vy = ((r & 15) + 1) << 8;
        r = snow_rand(ps);
        fl->y = r << 8; fl->vy |= r; fl->vx = ((r & 3) + 1) * 0x101;
    }
    if (n_flakes) {
        VDPSprite *spr = vdpSpriteCache + n;
        Flake *fl = flakes;
        u16 cnt = n_flakes - 1, fy, fx, k, y, t, f;
        const u8 *l;
        __asm__ volatile(
            "1:\n\t"
            "move.w 4(%[fl]),%[t]\n\t" "add.w %[t],(%[fl])\n\t"
            "move.w 6(%[fl]),%[t]\n\t" "add.w %[t],2(%[fl])\n\t"
            "cmp.w #64,%[n]\n\t" "bcc.w 9f\n\t"
            "moveq #0,%[fy]\n\t" "move.b 2(%[fl]),%[fy]\n\t"
            "move.b %[fy],%[t]\n\t" "sub.b %[sl1],%[t]\n\t" "cmp.b %[skip],%[t]\n\t" "bls.w 9f\n\t"
            "move.b (%[fl]),%[fx]\n\t"
            "move.l %[tbl],%[l]\n\t" "moveq #0,%[t]\n\t" "move.b 8(%[fl]),%[t]\n\t" "add.w %[t],%[l]\n\t"
            "moveq #0,%[k]\n\t" "move.b (%[l])+,%[k]\n\t" "subq.w #1,%[k]\n\t" "moveq #1,%[f]\n"
            "2:\n\t"
            "moveq #0,%[y]\n\t" "move.b 1(%[l]),%[y]\n\t" "add.b %[fy],%[y]\n\t" "addq.w #1,%[y]\n\t"
            "cmp.w #248,%[y]\n\t" "bls.s 3f\n\t" "sub.w #256,%[y]\n"
            "3:\n\t"
            "cmp.w %[sl],%[y]\n\t" "bge.s 4f\n\t"
            "cmp.w %[top],%[y]\n\t" "blt.s 5f\n\t" "tst.w %[f]\n\t" "beq.s 4f\n"
            "5:\n\t"
            "add.w #0x80,%[y]\n\t" "move.w %[y],(%[spr])+\n\t"
            "addq.w #1,%[n]\n\t" "move.w %[n],(%[spr])+\n\t"
            "moveq #0,%[t]\n\t" "move.b 3(%[l]),%[t]\n\t" "lsl.w #8,%[t]\n\t" "lsl.w #3,%[t]\n\t"
            "moveq #0,%[y]\n\t" "move.b 2(%[l]),%[y]\n\t" "add.w %[y],%[t]\n\t" "add.w %[base],%[t]\n\t"
            "move.w %[t],(%[spr])+\n\t"
            "moveq #0,%[t]\n\t" "move.b (%[l]),%[t]\n\t" "add.b %[fx],%[t]\n\t" "add.w #0x80,%[t]\n\t"
            "move.w %[t],(%[spr])+\n\t"
            "cmp.w #64,%[n]\n\t" "bcc.w 9f\n"
            "4:\n\t"
            "moveq #0,%[f]\n\t" "addq.l #4,%[l]\n\t" "dbra %[k],2b\n"
            "9:\n\t"
            "lea 10(%[fl]),%[fl]\n\t" "dbra %[cnt],1b"
            : [fl] "+a" (fl), [spr] "+a" (spr), [l] "=&a" (l), [cnt] "+d" (cnt), [n] "+d" (n), [fy] "=&d" (fy),
              [fx] "=&d" (fx), [k] "=&d" (k), [y] "=&d" (y), [t] "=&d" (t), [f] "=&d" (f)
            : [tbl] "a" (march_snow), [sl1] "i" (SNOW_LINES - 1), [skip] "i" (231 - (SNOW_LINES - 1)), [sl] "i" (SNOW_LINES), [top] "i" (SNOW_TOP),
              [base] "i" (TILE_ATTR_FULL(PAL3, 1, 0, 0, T_SPR + MARCH_SNOW_TILE))
            : "cc", "memory");
    }
    if (!n) { vdpSpriteCache[0].y = 0; vdpSpriteCache[0].link = 0; n = 1; }
    vdpSpriteCache[n - 1].link = 0;
    VDP_updateSprites(n, DMA_QUEUE);
}

#define TEXT_SHIFT  ((SKY_SCROLL + 1) % 8)
#if TEXT_SHIFT == 0
#error "the credits' glyphs are drawn split over two rows"
#endif
#define TEXT_ROW0   ((SKY_SCROLL + 1 + 3 * 8) / 8)
#define TEXT_ROWS   8
static const u8 credit_scroll[8][4] = {
    { 0, 0, 0, 0 }, { 0, 0, 4, 0 }, { 4, 0, 0, 0 }, { 0, 4, 0, 0 },
    { 0, 4, 4, 0 }, { 4, 4, 0, 0 }, { 4, 0, 4, 0 }, { 0, 4, 0, 4 } };
static const u8 band_row[4] = { 3, 5, 7, 9 };
static const u16 black16[16];
static void credits_draw(const u8 *t)
{
    u16 at = (t[0] | t[1] << 8) - 0x4400;
    u16 pal = t[2] & 4 ? MARCH_FONT_TILES * 2 : 0;
    const u8 *sc = credit_scroll[t[3]];
    for (u16 i = 0; i < 4; i++)
        credit_hs[band_row[i]] = credit_hs[band_row[i] + 1] = sc[i] + 1;
    if (t[2] == 1) {
        memset(credit_map, 0, TEXT_ROWS * 64);
        VDP_setTileMapDataRect(BG_A, credit_map, 0, TEXT_ROW0, 32, TEXT_ROWS, 32, DMA_QUEUE);
        return;
    }
    t += 4;
    u16 row = at >> 6, col = (at >> 1) & 31, c = col, k0 = TEXT_ROWS, k1 = 0;
    for (u8 ch; (ch = *t++);) {
        if (ch == 0xfe) { row += 2; c = col; continue; }
        if (ch == 0xff) { row += 1; c = col; continue; }
        if (row >= 1 && row < TEXT_ROWS && c < 32) {
            u16 *m = credit_map + (row - 1) * 32 + c;
            u16 tl = ch == 1 ? 0 : TILE_ATTR_FULL(PAL0, 0, 0, 0, T_FONT + pal + (ch << 1));
            m[0] = tl; m[32] = tl ? tl + 1 : 0;
            if (row - 1 < k0) k0 = row - 1;
            if (row > k1) k1 = row;
        }
        c++;
    }
    if (k0 <= k1) VDP_setTileMapDataRect(BG_A, credit_map + k0 * 32, 0, TEXT_ROW0 + k0, 32, k1 - k0 + 1, 32, DMA_QUEUE);
    VDP_setHorizontalScrollTile(BG_A, 0, credit_hs, 28, DMA_QUEUE);
}
#define march_load ((const u8 *)&mode_ram + MARCH_MAP_BYTES)
static void font_load(void)
{
    u32 *o = (u32 *)arena;
    for (u16 pal = 0; pal < 2; pal++) {
        u32 add = (MARCH_COLS - 1 + pal * 3) * 0x11111111u;
        for (u16 g = 0; g < MARCH_FONT_TILES; g++) {
            const u8 *src = march_load + MARCH_LOAD_FONT + g * 32;
            u32 row[8];
            for (u16 r = 0; r < 8; r++) {
                u32 v = (u32)src[r * 4] << 24 | (u32)src[r * 4 + 1] << 16 | src[r * 4 + 2] << 8 | src[r * 4 + 3], m = 0;
                for (u16 b = 0; b < 32; b += 4) if (v >> b & 15) m |= 15u << b;
                row[r] = (v + add) & m;
            }
            for (u16 r = 0; r < 8; r++) {
                o[r] = r >= TEXT_SHIFT ? row[r - TEXT_SHIFT] : 0;
                o[8 + r] = r < TEXT_SHIFT ? row[r + 8 - TEXT_SHIFT] : 0;
            }
            o += 16;
        }
    }
    VDP_loadTileData((const u32 *)arena, T_FONT, MARCH_FONT_TILES * 4, DMA);
}
static void swap_vs(void) { vs_front = vs_tbl(vs_back); vs_hint = (const u16 *)vs_front + 1; vs_back ^= 1; }
__attribute__((noinline)) COLD_OS static void planes_zero(void)
{
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    memset(credit_hs, 0, 28 * 2);
    for (u16 b = 0; b < 2; b++) {
        VDP_setHorizontalScrollTile(b ? BG_B : BG_A, 0, credit_hs, 28, DMA);
        VDP_setVerticalScroll(b ? BG_B : BG_A, 0);
    }
}
bool march_run(void)
{
    bool pressed = FALSE;

    const u16 ends = switch_on(0x2fe) ? BUTTON_C | BUTTON_START : (u16)~(BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT);
    for (u16 i = 0, b = 0xff; i < 224 - MARCH_GROUND; i++)
        if (march_line_band[i] != b) band_top[b = march_line_band[i]] = MARCH_GROUND + i;
    VDP_setEnable(FALSE);
    SYS_disableInts();
    close_title();
    planes_zero();
    VDP_setScrollingMode(HSCROLL_TILE, VSCROLL_PLANE);
    VDP_setVerticalScroll(BG_B, TOWN_V0);
    VDP_resetSprites();
    VDP_updateSprites(1, DMA);
    for (u16 r = 0; r < RING_ROWS; r++)
        VDP_fillTileMapRectInc(BG_A, TILE_ATTR_FULL(r < MARCH_HAZE_ROWS ? PAL2 : PAL0, 0, 0, 0, T_RING + r * 32),
                               0, r, 32, 1);
    load_tiles_lz(march_town_tiles, T_TOWN);
    aplib_fast(march_map_ap, (u8 *)march_map);
    aplib_fast(march_load_ap, (u8 *)march_load);
    for (u16 r = 0; r < MARCH_TOWN_ROWS; r++)
        for (u16 x = 0; x < 32; ) {
            if (!march_load[r * 32 + x]) { x++; continue; }
            u16 run[32], n = 0;
            for (; x < 32 && march_load[r * 32 + x]; x++, n++) run[n] = TILE_ATTR_FULL(PAL1, 0, 0, 0, T_TOWN + march_load[r * 32 + x] - 1);
            map_run(BG_B, x - n, MARCH_TOWN_ROW + r, run, n, FALSE);
        }
    march_town_v = TOWN_V0;
    load_tiles_lz(march_spr_tiles, T_SPR);
    font_load();
    scales_build();
    memset(credit_map, 0, TEXT_ROWS * 64);
    VDP_setBackgroundColor(16 + 15);
    s16 yc = 128;
    for (u16 i = 0; i < 224 - MARCH_GROUND; i++)
        line_d[i] = march_line_off[i] - march_line_off[band_top[march_line_band[i]] - MARCH_GROUND];
    for (u8 b = 0; b < MARCH_BANDS; b++) {
        s16 s0 = march_line_off[band_top[b] - MARCH_GROUND] + yc;
        ph[b] = 0;
        for (u16 j = 0; j < march_band_n[b] - 1u; j++) { make_row(b, s0 + j, march_band_base[b] + j); put_row(b, DMA); }
    }
    for (u16 k = 0; k < 2; k++) {
        u16 *v = vs_tbl(k);
        for (u16 y = 0; y < MARCH_GROUND; y++) v[y] = SKY_SCROLL;
        for (u16 y = 224; y < 256; y++) v[y] = SKY_SCROLL;
    }
    vs_back = 0;
    for (u8 b = 0; b < MARCH_BANDS; b++) build_vs(b, ph[b]);
    swap_vs();
    u8 nph[MARCH_BANDS];
    SYS_enableInts();
    memset(pal_cur, 0, sizeof(pal_cur));
    ui_pal_set(PAL3);
    pal_reload();
    fade_state = 0; brightness = 0xf0;
    Fade *fg = (Fade *)(arena + 0x1600), *ft = fg + 1;
    fade_start(fg, march_pal, 2);
    fade_start(ft, march_town_pal, 4);
    Fade *fs = ft + 1;
    fade_start(fs, march_spr_pal, 3);
    Fade *fc = fs + 1;
    memset(fc->cur, 0, sizeof(fc->cur)); fc->i0 = MARCH_COLS; fc->f1 = 0;
    Fade *fh = fc + 1;
    fade_start(fh, march_haze_pal, 2);
    Armors *ar = (Armors *)(fh + 1);
    _Static_assert(0x1600 + 5 * sizeof(Fade) + sizeof(Armors) <= 0x1800, "the march's tasks in the arena");
    armors_start(ar);
    n_flakes = 0; rand_n = 0;
    u16 na = 0;
    u8 cr_i = 0, cr_cnt = 0;
    SYS_disableInts();
    u8 hint0 = VDP_getHIntCounter();
    SYS_setHIntCallback(march_hint);
    VDP_setHIntCounter(0);
    VDP_setHInterrupt(TRUE);
    SYS_enableInts();
    VDP_setEnable(TRUE);
    sound_play_song(0x04, 0);
    u16 prev = 0xffff;
    u32 t0 = vtimer;
    for (u16 f = 0; vtimer - t0 < M_FRAMES * 2; f++) {
        u16 p = JOY_readJoypad(JOY_1);
        if (p & ~prev & ends) { pressed = TRUE; break; }
        prev = p;
        u8 k = f & 7;
        for (u8 q = 0; q < MARCH_BANDS; q += 8) {
            u8 b = q + (q & 8 ? 7 - k : k);
            nph[b] = ph[b] ? ph[b] - 1 : march_band_n[b] - 1;
            make_row(b, march_line_off[band_top[b] - MARCH_GROUND] + yc - 1, march_band_base[b] + nph[b]);
            put_row(b, DMA_QUEUE);
            build_vs(b, nph[b]);
        }
        if (f & 1) {
            u16 ps = f >> 1;
            if (fade_step(fg)) put_pal_n(0, fg->cur, MARCH_COLS);
            if (ps >= LIGHTS_AT) {
                u16 *lit = lit_pal;
                if (ps == LIGHTS_AT) {
                    put_pal(16, march_town_pal + 16); memcpy(lit + 16, pal_cur + 16, 32);
                    put_pal(16, march_town_pal); memcpy(lit, pal_cur + 16, 32);
                }
                PAL_setColors(16, lit + (ps & 1) * 16, 16, DMA_QUEUE);
            }
            else if (fade_step(ft)) put_pal(16, ft->cur);
            march_town_v = TOWN_V0 + (ps >> 6);
            if (fade_step(fs)) put_pal(48, fs->cur);
            u16 n = armors_frame(ar);
            if (n) na = n;
            if (ps >= LIGHTS_AT && cr_cnt != 0xfe) {
                u8 i0 = cr_i;
                if (ps == LIGHTS_AT) cr_cnt = march_credits[0][1];
                if (cr_cnt == 1) fade_to(fc, march_font_pal, 1);
                if (cr_cnt == 0x20) fade_to(fc, black16, 1);
                for (;;) {
                    if (cr_cnt == 0xfe) break;
                    if (cr_cnt == 0xff) { cr_i = 0; cr_cnt = march_credits[0][1]; continue; }
                    if (!cr_cnt) { cr_i++; cr_cnt = march_credits[cr_i][1]; continue; }
                    cr_cnt--; break;
                }
                if (cr_i != i0 || ps == LIGHTS_AT) credits_draw(march_credit_text + march_credits[cr_i][0]);
            }
        } else {
            snow_pass(f >> 1, na);
            if (fade_step(fh)) put_pal(32, fh->cur);
            if (fade_step(fc)) put_pal_n(MARCH_COLS, fc->cur + MARCH_COLS, 6);
        }
        game_frame++;
        sfx_update();
        screen_update();
        SYS_doVBlankProcess();
        if (k == 7) { yc--; swap_vs(); memcpy(ph, nph, sizeof(ph)); }
        if (vtimer - t0 > f + 1u + march_stat[2] + march_stat[3]) march_stat[2 + !(f & 1)]++;
        march_stat[0] = f + 1; march_stat[1] = vtimer - t0;
    }
    fade_out(0x10);
    sound_fade_out(0x10);
    while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); }
    VDP_resetSprites();
    VDP_updateSprites(1, DMA_QUEUE);
    SYS_doVBlankProcess();
    SYS_disableInts();
    VDP_setHInterrupt(FALSE);
    SYS_setHIntCallback(NULL);
    VDP_setHIntCounter(hint0);
    SYS_enableInts();
    planes_zero();
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    VDP_setBackgroundColor(0);
    pal_reload();
    return pressed;
}
