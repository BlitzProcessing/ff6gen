static u8 mon_lut_buf[256] __attribute__((aligned(4))) LOW_RAM;
static u8 lut_of = 0xff;

static __attribute__((noinline, optimize("Os"))) void mon_lut_n(const u8 *n, u8 *lut)
{
    const u32 *nw = (const u32 *)n;
    u32 *lw = (u32 *)lut;
    for (u16 h = 0; h < 16; h++, lw += 4) {
        u32 hi = n[h] * 0x10101010u;
        lw[0] = nw[0] | hi; lw[1] = nw[1] | hi; lw[2] = nw[2] | hi; lw[3] = nw[3] | hi;
    }
}
static __attribute__((noinline, optimize("Os"))) void mon_lut(u8 i, const u8 *lut2, u8 *lut)
{
    const u8 *m = FORM_MAP(form, i);
    u8 n[16] __attribute__((aligned(2)));
    for (u16 k = 0; k < 16; k++) n[k] = lut2 ? lut2[m[k]] : m[k];
    mon_lut_n(n, lut);
}

#define FLASH_BUF (DISSOLVE_BUF + 2048)
#define FLASH_MAX 64
#define BAR_BUF (MAX_MAP_CELLS - 2048)
#define BAR_MAP (BAR_BUF + 2 * TXT_W * 32)
static u16 scratch_q;
static bool dissolve_kept;
static bool boss_kept;
static void scratch_take(void)
{
    dissolve_kept = boss_kept = FALSE;
    if (scratch_q && DMA_getQueueSize() >= scratch_q) DMA_flushQueue();
    scratch_q = 0;
}
static void scratch_queued(void) { scratch_q = DMA_getQueueSize(); }
u8 *btl_scratch_take(void) { scratch_take(); return BATTLE_SCRATCH + DISSOLVE_BUF; }
void btl_scratch_queued(void) { scratch_queued(); }

static const u32 *mon_tl[MAX_MON];
static u8 mon_gfxi[MAX_MON];
#define mon_gfx(i) (&monster_gfx[mon_gfxi[i]])
#define mon_ix(i) (mon_gfx(i)->ix)
static const u32 mon_zero[8];
static inline const u32 *mon_tile(u8 i, u16 k) { u8 j = mon_ix(i)[k]; return j ? mon_tl[i] + (j - 1) * 8 : mon_zero; }
static void mon_conv(u8 i, const u8 *lut, u16 k0, u16 n, u8 *dst)
{
    const u8 *ix = mon_ix(i) + k0;
    for (u16 k = 0; k < n; ) {
        if (!ix[k]) { sprpal_conv(lut, (const u8 *)mon_zero, dst + k * 32, 1); k++; continue; }
        u16 a = k;
        do k++; while (k < n && ix[k]);
        sprpal_conv(lut, (const u8 *)(mon_tl[i] + (ix[a] - 1) * 8), dst + a * 32, k - a);
    }
}
static u8 mc_gfx[MAX_MON], mc_n;
static u16 mc_at[MAX_MON], mc_off;
static const u32 *mon_cache(u8 gfx)
{
    _Static_assert(MON_CACHE <= ARENA_SIZE, "the monster graphics cache in the arena");
    const MonsterGfx *g = &monster_gfx[gfx];
    if (!g->packed) return g->tiles;
    for (u16 k = 0; k < mc_n; k++) if (mc_gfx[k] == gfx) return (const u32 *)(arena + mc_at[k]);
    u16 sz = g->nt * 32;
    if (mc_off + sz > MON_CACHE) SYS_die("monster graphics over MON_CACHE");
    tilelz_unpack(g->packed, arena + mc_off, btl_lz_dict);
    mc_gfx[mc_n] = gfx;
    mc_at[mc_n++] = mc_off;
    mc_off += sz;
    return (const u32 *)(arena + mc_at[mc_n - 1]);
}
static void mon_cache_reload(void)
{
    for (u16 k = 0; k < mc_n; k++) tilelz_unpack(monster_gfx[mc_gfx[k]].packed, arena + mc_at[k], btl_lz_dict);
}

__attribute__((used)) u8 spr_pal[MAX_MON];
__attribute__((used)) u16 spr_tile[MAX_MON];
void btl_sketch_cells(SketchCells *c, u8 i)
{
    const MonsterGfx *g = mon_gfx(i);
    c->pieces = g->pc; c->count = g->npc;
    c->attr = TILE_ATTR_FULL(spr_pal[i], 0, 0, 0, spr_tile[i]);
    c->width = c->height = g->size * 8;
}
#define SLOT_POOL 160
static u8 mon_slot_pool[SLOT_POOL];
static const u8 *mon_slot_k[MAX_MON];
static void mon_slots_build(u8 i, u8 *out)
{
    const u16 sz = mon[i].size;
    const MonsterGfx *g = mon_gfx(i);
    for (u16 k = 0; k < g->npc; k++) {
        const MonPiece *p = &g->pc[k];
        u16 w = ((p->size >> 2) & 3) + 1, h = (p->size & 3) + 1, k0 = mulu_hw(p->y >> 3, sz) + (p->x >> 3);
        for (u16 tx = 0; tx < w; tx++)
            for (u16 ty = 0, kk = k0 + tx; ty < h; ty++, kk += sz) *out++ = kk;
    }
}
static u16 mon_slot_of(u8 i, u16 k)
{
    const u8 *sk = mon_slot_k[i];
    for (u16 s = 0, vt = mon_gfx(i)->vtiles; s < vt; s++) if (sk[s] == k) return s;
    return 0xffff;
}
static void mon_conv_pc(u8 i, const u8 *lut, u16 s0, u16 n, u8 *dst)
{
    const u8 *sk = mon_slot_k[i] + s0;
    for (u16 s = 0; s < n; s++) mon_conv(i, lut, sk[s], 1, dst + s * 32);
}
static void mon_load_lut(u8 i, u16 t, bool queue);
static void mon_load_pc(u8 i, u16 t, const u8 *lut2, bool queue)
{
    lut_of = 0xff;
    mon_lut(i, lut2, mon_lut_buf);
    mon_load_lut(i, t, queue);
}
static void mon_load_lut(u8 i, u16 t, bool queue)
{
    const u8 *lut = mon_lut_buf;
    const u16 vt = mon_gfx(i)->vtiles;
    queue = queue && vt <= FLASH_MAX;
    u8 *d0 = BATTLE_SCRATCH + (queue ? FLASH_BUF : DISSOLVE_BUF), *d = d0;
    const u16 cap = queue ? FLASH_MAX : (MAX_MAP_CELLS - DISSOLVE_BUF) / 32;
    const u8 *sk = mon_slot_k[i];
    scratch_take();
    u16 c = 0;
    for (u16 s = 0; s < vt; s++) {
        mon_conv(i, lut, sk[s], 1, d); d += 32;
        if (++c == cap) { VDP_loadTileData((const u32 *)d0, t, c, DMA); t += c; c = 0; d = d0; }
    }
    if (c) VDP_loadTileData((const u32 *)d0, t, c, queue ? DMA_QUEUE : DMA);
    if (queue) scratch_queued();
}

static void draw_monster_pal(u8 i, bool show, u8 pal);
static void draw_monster(u8 i, bool show) { draw_monster_pal(i, show, mon[i].pal); }
static void redraw_living(void);

static u16 mon_vram_end;
#define T_BAR (T_BSPR - 2 * TXT_W)
static bool name_bar;

static bool flash_ready, flash_pal;
static u16 flash_save[3];
static u16 slide_used[6][16];
static void flash_pal_off(void)
{
    if (!flash_pal) return;
    flash_pal = FALSE;
    memcpy(&pal_cur[16 + 8], flash_save, sizeof(flash_save));
    pal_load(16 + 8, 3);
}
#define AURA_CELLS 64
static u16 aura_t0, aura_tn, aura_n;
static u16 aura_top;
static bool aura_borrow;
static void mon_flash_prep(u8 i)
{
    Mon *m = &mon[i];
    u16 n = m->size * m->size;
    flash_ready = FALSE;
    if (mon_vram_end + n > (name_bar ? T_BAR : T_BSPR) || aura_borrow) return;
    const u8 *map = FORM_MAP(form, i);
    u8 bright[16] = { 0 };
    for (u16 k = 1; k < 16; k++) bright[k] = k == map[1] ? 9 : 8;
    static const u16 ctr[3] = { 0x000, 0xEEE, 0x000 };
    if (!flash_pal) memcpy(flash_save, &pal_cur[16 + 8], sizeof(flash_save));
    memcpy(&pal_cur[16 + 8], ctr, sizeof(ctr));
    pal_load(16 + 8, 3);
    flash_pal = TRUE;
    mon_load_pc(i, mon_vram_end, bright, TRUE);
    flash_ready = TRUE;
}
static void mon_flash(u8 i, bool on)
{
    Mon *m = &mon[i];
    if (!on) { if (!m->alive || m->hidden) redraw_living(); else draw_monster(i, TRUE); return; }
    if (!flash_ready) return;
    u16 tile = m->tile;
    m->tile = mon_vram_end;
    draw_monster_pal(i, TRUE, PAL1);
    m->tile = tile;
}

static void draw_monster_cells(u8 i, bool show, u8 pal);
static u8 mon_seen;
static u8 mon_shown;
static u8 mon_air;
static u16 mon_took[MAX_MON];
static u8 mon_clear;

static void slide_rows(u8 i)
{
    const u8 *t = mon_ix(i);
    const u16 n = mon[i].size;
    for (u16 ty = 0; ty < 16; ty++) {
        slide_used[i][ty] = 0;
        for (u16 tx = 0; ty < n && tx < n; tx++, t++)
            if (*t) slide_used[i][ty] |= 1 << tx;
    }
}

static u8 mon_imp_on;
static u16 imp_own_tile[MAX_MON];
static u8 imp_own_sk[MAX_MON];
static u8 imp_off[MAX_MON];
static u8 imp_sk[8];
static u8 imp_blk_own[MAX_MON];
static u16 imp_blk_tile[MAX_MON];
static u8 imp_nblk;
_Static_assert(MAX_MON <= 8, "mon_imp_on");
static void swap_drop(void);
static void mon_imp(u8 i, bool on)
{
    if (i >= nmon || on == (mon_imp_on >> i & 1)) return;
    swap_drop();
    Mon *m = &mon[i];
    if (on) {
        const MonsterGfx *g = &monster_gfx[MON_GFX_IMP];
        if (g->vtiles > sizeof(imp_sk)) return;
        const u8 *map = FORM_MAP(form, i);
        u16 b = 0;
        while (b < imp_nblk && FORM_MAP(form, imp_blk_own[b]) != map) b++;
        if (b == imp_nblk && mon_vram_end + g->vtiles > T_BAR) return;
        u16 w = 0, h = 0, all = 0;
        while (h < 16 && slide_used[i][h]) all |= slide_used[i][h++];
        while (all >> w) w++;
        imp_own_tile[i] = m->tile;
        imp_own_sk[i] = mon_slot_k[i] - mon_slot_pool;
        mon_imp_on |= 1 << i;
        mon_gfxi[i] = MON_GFX_IMP;
        mon_tl[i] = g->tiles;
        m->size = g->size;
        mon_slots_build(i, imp_sk);
        mon_slot_k[i] = imp_sk;
        if (b == imp_nblk) {
            imp_blk_own[b] = i; imp_blk_tile[b] = mon_vram_end; imp_nblk++;
            m->tile = mon_vram_end;
            mon_vram_end += g->vtiles;
            mon_load_pc(i, m->tile, NULL, TRUE);
        }
        m->tile = imp_blk_tile[b];
        u8 ox = w >= 5 ? (w - 3) >> 1 : 0, oy = h >= 5 ? (h - 3) >> 1 : 0;
        imp_off[i] = ox << 4 | oy;
        m->x = (m->x + ox) & 63;
        m->y += oy;
    } else {
        mon_imp_on &= ~(1 << i);
        mon_gfxi[i] = m->d->gfx;
        mon_tl[i] = mon_cache(m->d->gfx);
        mon_slot_k[i] = mon_slot_pool + imp_own_sk[i];
        m->tile = imp_own_tile[i];
        m->size = monster_gfx[m->d->gfx].size;
        m->x = (m->x - (imp_off[i] >> 4)) & 63;
        m->y -= imp_off[i] & 15;
    }
    slide_rows(i);
    if (mon_shown >> i & 1) draw_monster(i, TRUE);
}
void btl_mon_imp(u8 i) { mon_imp(i, !(mon_imp_on >> i & 1)); }

static u8 copy_mask;
u16 btl_party_hi;
static u8 mon_prio;
#define MP(i) ((mon_prio >> (i)) & 1)
static u8 mon_leaving;
static bool group_slide;
static s16 slide_tx[6];
static __attribute__((noinline)) void draw_monster_pal(u8 i, bool show, u8 pal)
{
    draw_monster_cells(i, show, pal);
}

static u8 wipe_mask;
static bool wipe_entry;
static s8 wipe_dir;
static s16 wipe_y;
static s16 mon_dx;
extern bool btl_curtain_on;

#define WIPE_RAMP 16
static s16 wipe_off;
#define WIPE_SOFT 24
static u8 wipe_soft;
static u8 copy_inplace;
static u16 copy_orig[MAX_MON];
static u16 copy_rows_on[MAX_MON];
static u8 copy_redraw;
static bool copy_rows(u8 i, u16 r0, u16 r1, u8 lv);
static bool copy_pc(u8 i, u16 k0, u16 k1, u8 lv);
static const u8 *span_lv;
static const u8 *span_rowlv;
static bool wipe_horz;
#define WIPE_HRAMP 32
static s16 wipe_x;
#define WIPE_HRAMP_X 56
#define WIPE_HLEAD 72
static u8 wipe_ph;
extern const s8 title_wave[256];

static __attribute__((noinline, optimize("Os"))) u8 wipe_level(u8 i, u16 ty, s16 y, s8 dir)
{
    if (!(wipe_mask >> i & 1)) return 0;
    if (!dir) return wipe_entry ? 8 : 0;
    bool below = wipe_entry == (dir < 0);
    s16 rc = (mon[i].y + ty) * 8 + 4;
    s16 h = below ? y - rc : rc - y;
    h += wipe_soft ? WIPE_SOFT : WIPE_RAMP;
    if (h <= 0) return 0;
    if (h >= 2 * WIPE_SOFT) return 8;
    h = wipe_soft ? h * 43 >> 8 : h >> 2;
    return min(h, 8);
}

s8 btl_wipe_dir(void) { return wipe_dir; }
COLD_OS u8 btl_wipe_state(s16 y)
{
    y += wipe_off;
    u8 seen = 0;
    if (!wipe_dir || !wipe_soft) return 1;
    for (u16 i = 0; i < nmon; i++)
        if (wipe_mask >> i & 1)
            for (u16 ty = 0; ty < mon[i].size; ty++) {
                u8 l = wipe_level(i, ty, y, wipe_dir);
                if (l == (wipe_entry ? 8 : 0)) l = wipe_level(i, ty, y + wipe_dir * 4, wipe_dir);
                seen |= l == (wipe_entry ? 8 : 0) ? 1 : l == (wipe_entry ? 0 : 8) ? 2 : 3;
            }
    return seen == 1 ? 0 : seen == 2 ? 2 : 1;
}

static bool wipe_vis(u8 i, u16 row)
{
    return wipe_horz || wipe_level(i, row - mon[i].y, wipe_y, wipe_dir) < 8;
}

static s16 wipe_edge(u16 row, s16 x, u8 ph)
{
    return x + (title_wave[(u8)(row * 40 + (ph & 0xe0))] * 7 >> 7);
}
static s16 wipe_hramp(void) { return wipe_entry ? WIPE_HRAMP : WIPE_HRAMP_X; }
static s16 wipe_hlead(s8 dir) { return wipe_entry ? 0 : dir < 0 ? -WIPE_HLEAD : dir > 0 ? WIPE_HLEAD : 0; }
static u8 wipe_hlevel(s16 c, s16 e, s8 dir)
{
    if (!dir) return wipe_entry ? 8 : 0;
    s16 h = (dir < 0) != wipe_entry ? c - e : e - c;
    s16 r = wipe_hramp();
    if (h <= -r) return 0;
    if (h >= r) return 8;
    return divu_hw((u16)(h + r) << 2, r) & ~1;
}

static void mon_extent(u8 i, u8 *w, u8 *h);
static void wipe_update_horz(void)
{
    s16 x;
    if (!btl_band_x(&x)) return;
    s16 d = x - wipe_x, ox = wipe_x;
    s8 odir = wipe_dir;
    u8 oph = wipe_ph;
    wipe_x = x;
    if (d && d >= -4 && d <= 4) wipe_dir = d;
    if (!wipe_dir) return;
    wipe_ph += 8;
    for (u16 i = 0; i < nmon; i++) {
        if (!(wipe_mask >> i & 1) || !(copy_mask >> i & 1)) continue;
        Mon *m = &mon[i];
        u16 n = m->size;
        bool fl = (m->flip ^ m->conf) & 1;
        u8 ew = n, eh = n;
        if (fl) mon_extent(i, &ew, &eh);
        u16 wd = ew;
        for (u16 ty = 0; ty < n; ty++) {
            s16 ea = wipe_edge(m->y + ty, ox + wipe_hlead(odir), oph), eb = wipe_edge(m->y + ty, x + wipe_hlead(wipe_dir), wipe_ph);
            s16 lo = odir ? (min(ea, eb) - wipe_hramp()) >> 3 : 0, hi = odir ? (max(ea, eb) + wipe_hramp()) >> 3 : 63;
            u8 lvs[16];
            s16 t0 = 99, t1 = -1;
            for (s16 sx = max(lo - m->x, 0); sx < (s16)wd && sx <= hi - m->x; sx++) {
                s16 c = (m->x + sx) * 8 + 4;
                u8 a = wipe_hlevel(c, ea, odir), b = wipe_hlevel(c, eb, wipe_dir);
                if (a == b) continue;
                s16 tx = fl ? wd - 1 - sx : sx;
                const u32 *tp = mon_tile(i, ty * n + tx);
                if (!(tp[0] | tp[1] | tp[2] | tp[3] | tp[4] | tp[5] | tp[6] | tp[7])) continue;
                if (tx < t0) t0 = tx;
                if (tx > t1) t1 = tx;
            }
            if (t1 < 0) continue;
            for (s16 tx = t0; tx <= t1; tx++) {
                s16 sx = fl ? wd - 1 - tx : tx;
                lvs[tx - t0] = wipe_hlevel((m->x + sx) * 8 + 4, eb, wipe_dir);
            }
            if (!(copy_inplace >> i & 1) && !(copy_rows_on[i] >> ty & 1)) {
                copy_rows_on[i] |= 1 << ty;
                copy_redraw |= 1 << i;
            }
            span_lv = lvs;
            copy_pc(i, ty * n + t0, ty * n + t1 + 1, 0);
            span_lv = NULL;
        }
        if (copy_redraw >> i & 1) draw_monster(i, TRUE);
        copy_redraw &= ~(1 << i);
    }
}

static bool wipe_col;
static void copies_set(u8 mask);
void btl_xfer_wipe(u8 m)
{
    s16 y;
    if (m >= nmon || !mon[m].alive || mon[m].hidden || wipe_mask || !btl_band_y(&y)) return;
    wipe_mask = 1 << m; wipe_entry = FALSE; wipe_dir = 0; wipe_y = 0x7fff; wipe_horz = FALSE;
    wipe_col = TRUE;
    wipe_off = (mon[m].y + mon[m].size) * 8 + WIPE_RAMP - y;
    copies_set(wipe_mask);
    draw_monster(m, TRUE);
}

BTL_HOT static void wipe_update(void)
{
    s16 y;
    if (wipe_mask && wipe_horz) { wipe_update_horz(); return; }
    if (!wipe_mask || !btl_band_y(&y)) return;
    if (wipe_soft && wipe_entry && wipe_y == 0x7fff) {
        s16 lo = 0x7fff, hi = -0x7fff;
        for (u16 i = 0; i < nmon; i++)
            if (wipe_mask >> i & 1) { lo = min(lo, mon[i].y * 8 - WIPE_SOFT); hi = max(hi, (mon[i].y + mon[i].size) * 8 + WIPE_SOFT); }
        wipe_off = wipe_soft == 2 ? max(hi - y, 0) : min(lo - y, 0);
    }
    if (wipe_col || wipe_soft) y += wipe_off;
    s16 d = y - wipe_y, oy = wipe_y;
    s8 odir = wipe_dir;
    wipe_y = y;
    if (d && d >= -4 && d <= 4) wipe_dir = d;
    if (!wipe_dir) return;
    for (u16 i = 0; i < nmon; i++) {
        if (!(wipe_mask >> i & 1)) continue;
        bool redraw = FALSE;
        for (u16 ty = 0; ty < mon[i].size; ty++) {
            u8 a = wipe_level(i, ty, oy, odir), b = wipe_level(i, ty, y, wipe_dir);
            if (a == b) continue;
            if ((a == 8) != (b == 8)) redraw = TRUE;
            if (copy_mask >> i & 1) {
                if (!(copy_inplace >> i & 1) && !(copy_rows_on[i] >> ty & 1)) {
                    copy_rows_on[i] |= 1 << ty;
                    copy_redraw |= 1 << i;
                }
                copy_rows(i, ty, ty + 1, b);
            }
        }
        if (redraw || (copy_redraw >> i & 1)) draw_monster(i, TRUE);
        copy_redraw &= ~(1 << i);
    }
}

static bool group_slide;
static u8 slide_lead[3], slide_grp(u8 m);
static s16 slide_off[3];
static void slide_tick(void);
__attribute__((noinline)) void btl_mon_priority(u8 m, bool high)
{
    if (m >= MAX_MON || MP(m) == high) return;
    mon_prio ^= 1 << m;
    if (m < nmon && (mon_shown >> m & 1)) draw_monster_cells(m, TRUE, mon[m].pal);
}

static u8 sink_m = 0xff;
static bool sink_rise, sink_hold;
static bool sink_lift;
static void sink_end(void);
static bool copy_pc(u8 i, u16 k0, u16 k1, u8 lv);
static s16 span_cut = 0x7fff;

void btl_mon_vis(u8 m, bool show)
{
    if (m >= nmon) return;
    if (!show && (btl_res.left & BTL_MASK(4 + m))
        && mon[m].alive && !mon[m].hidden) return;
    if (m == sink_m && sink_m != 0xff && !show) sink_end();
    if (m == sink_m && sink_rise && show) {
        sink_hold = FALSE; wipe_mask &= ~(1 << m);
        if (copy_mask >> m & 1) copy_rows(m, 0, mon[m].size, 0);
        draw_monster(m, TRUE);
        return;
    }
    if (show && group_slide) {
        slide_tick();
        if (slide_lead[slide_grp(m)] == m && slide_off[slide_grp(m)])
            for (u16 k = 0; k < nmon && k < 6; k++)
                if (k != m && (wipe_mask >> k & 1) && slide_grp(k) == slide_grp(m)) { wipe_mask &= ~(1 << k); draw_monster(k, TRUE); }
    }
    wipe_mask &= ~(1 << m);
    if (show && (copy_mask >> m & 1)) copy_rows(m, 0, mon[m].size, 0);
    draw_monster(m, show && mon[m].alive && !mon[m].hidden);
    if (wipe_col) { wipe_col = FALSE; copies_set(0); }
}

__attribute__((used)) s16 mon_ox[6];
static s16 mon_jy;
static void mon_offsets_init(void)
{
    memset(btl_scroll_ram(), 0, BTL_SCROLL_SIZE);
    memset(mon_ox, 0, sizeof(mon_ox));
    mon_dx = mon_jy = 0;
}

void btl_mon_shift(s8 dx) { mon_dx += dx; }
static u8 mon_jm;
static s16 mon_jy;
void btl_mon_jump(u8 m, s16 x, s16 y, bool add)
{
    if (m >= nmon) return;
    if (!add || mon_jm != m) { mon_ox[m] = mon_jy = 0; mon_jm = m; }
    mon_ox[m] += x;
    mon_jy += y;
}

const s8 bg_vwave_tab[14][32] = {
    { 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0 },
    { 0, 0, -1, -2, -2, -3, -3, -3, -3, -3, -3, -3, -2, -2, -1, 0, 0, 0, 1, 2, 2, 3, 3, 3, 3, 3, 3, 3, 2, 2, 1, 0 },
    { 0, -1, -2, -3, -4, -4, -5, -5, -5, -5, -5, -4, -4, -3, -2, -1, 0, 1, 2, 3, 4, 4, 5, 5, 5, 5, 5, 4, 4, 3, 2, 1 },
    { 0, -1, -3, -4, -5, -6, -7, -7, -7, -7, -7, -6, -5, -4, -3, -1, 0, 1, 3, 4, 5, 6, 7, 7, 7, 7, 7, 6, 5, 4, 3, 1 },
    { 0, -1, -3, -5, -7, -8, -9, -9, -9, -9, -9, -8, -7, -5, -3, -1, 0, 1, 3, 5, 7, 8, 9, 9, 9, 9, 9, 8, 7, 5, 3, 1 },
    { 0, -2, -4, -6, -8, -9, -11, -11, -11, -11, -11, -9, -8, -6, -4, -2, 0, 2, 4, 6, 8, 9, 11, 11, 11, 11, 11, 9, 8, 6, 4, 2 },
    { 0, -2, -5, -7, -9, -11, -12, -13, -13, -13, -12, -11, -9, -7, -5, -2, 0, 2, 5, 7, 9, 11, 12, 13, 13, 13, 12, 11, 9, 7, 5, 2 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 0, -2, -2, -2, -2, -2, -2, -2, -2, -2, -2, -2, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 0, 0 },
    { 0, 0, -2, -2, -4, -4, -4, -4, -4, -4, -4, -4, -4, -2, -2, 0, 0, 0, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, 4, 2, 2, 0 },
    { 0, 0, -2, -4, -4, -6, -6, -6, -6, -6, -6, -6, -4, -4, -2, 0, 0, 0, 2, 4, 4, 6, 6, 6, 6, 6, 6, 6, 4, 4, 2, 0 },
    { 0, 0, -2, -4, -6, -8, -8, -8, -8, -8, -8, -8, -6, -4, -2, 0, 0, 0, 2, 4, 6, 8, 8, 8, 8, 8, 8, 8, 6, 4, 2, 0 },
    { 0, -2, -4, -6, -8, -8, -10, -10, -10, -10, -10, -8, -8, -6, -4, -2, 0, 2, 4, 6, 8, 8, 10, 10, 10, 10, 10, 8, 8, 6, 4, 2 },
    { 0, -2, -4, -6, -8, -10, -12, -12, -12, -12, -12, -10, -8, -6, -4, -2, 0, 2, 4, 6, 8, 10, 12, 12, 12, 12, 12, 10, 8, 6, 4, 2 },
};
#define bg_wave_sin bg_vwave_tab[0]
static const s16 bg_wave_lines[32 + 152] = {
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0,
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0,
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0,
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0,
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0,
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1
};
#define aw_amp (BTL_CORE->wave_amp)
#define aw_ph (BTL_CORE->wave_ph)
static u16 bg_wave_sent = 0xff;
static const s16 bg_flat_lines[152];
void btl_bg_wave(u8 ha, u8 hph, u8 va, u8 vph)
{
    aw_amp[0] = ha; aw_amp[1] = ha == 0xff ? 0xff : va;
    aw_ph[0] = hph; aw_ph[1] = vph;
}
static const s16 bg_shift_lines[4][152] = { { [0 ... 151] = 2 }, { [0 ... 151] = 1 }, { [0 ... 151] = -1 },
                                            { [0 ... 151] = -2 } };
static s8 bg_shift_x;
static s8 bg_shift_y;
static s8 bg_cyc_v;
void btl_bg_scroll(s8 x, s8 y)
{
    bg_shift_x = clamp(x, -2, 2);
    bg_shift_y = y;
    hud_bgv(y + bg_cyc_v);
}
static void bg_flow(void)
{
#ifdef BBG_FLOW
    static u8 sent = 0xff;
    if (btl_bg != BBG_FLOW) { sent = 0xff; return; }
#if BTL_PLANE_FX
    if (btl_pb_on) return;
#endif
    u8 p = ((game_frame >> 3) & 3) ^ 3;
    if (p == sent) return;
    sent = p;
    for (u16 y = 0; y < 4; y++) pal_cur[BBG_FLOW_SLOT + y] = bbg_flow_seq[(p + y) & 3];
    pal_changed();
#endif
}
static void bg_cycle(void)
{
#ifdef BBG_CYCLE
    static u8 sent = 0xff;
    if (btl_bg != BBG_CYCLE) { sent = 0xff; if (bg_cyc_v) { bg_cyc_v = 0; hud_bgv(0); } return; }
#if BTL_PLANE_FX
    if (btl_pb_on) return;
#endif
    s8 v = (game_frame * 6) & 31;
    if (v != bg_cyc_v) { bg_cyc_v = v; hud_bgv(bg_shift_y + v); }
    u8 p = (game_frame >> 2) & 7;
    if (p == sent) return;
    sent = p;
    for (u16 k = 0; k < 8; k++) pal_cur[bbg_cycle_slot[k]] = bbg_cycle_seq[(k + p) & 7];
    pal_changed();
#endif
}
static u8 bg_aside;
static __attribute__((noinline, optimize("Os"))) bool bg_hide(void)
{
    bool want = hud_bands_flat()
#ifdef BBG_CYCLE
        && btl_bg != BBG_CYCLE
#endif
        ;
    if (!want && !bg_aside) return FALSE;
    if (want && (bg_aside == 1 || bg_aside == 2)) { if (bg_aside == 1) { bg_aside = 2; hud_bands_aside(TRUE); } return TRUE; }
    if (!want && bg_aside != 3) { hud_bands_aside(FALSE); bg_aside = 3; return FALSE; }
    for (u16 y = 0; y < BATTLE_BG_ROWS; y++)
        for (u16 s = 0; s < 2; s++) {
            u32 at = VDP_getPlaneAddress(BG_B, s ? 30 : 0, y), v = 0;
            u16 sr = vdp_lock();
            if (!want) { *(vu32 *)VDP_CTRL_PORT = VDP_READ_VRAM_ADDR(at); v = *(vu32 *)VDP_DATA_PORT; }
            *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR(at + 64);
            *(vu32 *)VDP_DATA_PORT = v;
            vdp_unlock(sr);
        }
    bg_aside = want ? 1 : 0;
    return want;
}
static __attribute__((noinline, optimize("Os"))) void bg_wave(void)
{
    bool aside = bg_hide();
#if BTL_PLANE_FX
    if (btl_pb_on) {
        hud_vwave(NULL, 0);
        bg_wave_sent = 0x1ff;
        return;
    }
#endif
    bool wavy = battle_bg_wavy[(btl_bg & 0x3f) >> 5] >> (btl_bg & 31) & 1;
    u8 va = aw_amp[1];
    if (va != 0xff && va) hud_vwave(bg_vwave_tab[va / 2 - 1], aw_ph[1]);
    else hud_vwave(wavy ? bg_wave_sin : NULL, (game_frame >> 2) & 31);
    if (wavy && (btl_bg == 46 || btl_bg == 55)) wavy = FALSE;
    u16 key;
    if (aside) key = 0x200;
    else if (bg_shift_x) key = 0xe2 + bg_shift_x;
    else if (aw_amp[0] != 0xff) key = aw_amp[0] & 0x0e ? 0x400 | aw_amp[0] << 5 | aw_ph[0] : 0xfe;
    else if (wavy) key = (game_frame >> 2) & 31;
    else if (bg_wave_sent != 0xff) key = 0xfe;
    else return;
    if (key == bg_wave_sent) return;
    bg_wave_sent = key;
    const s16 *l;
    u16 step = 152;
    if (key == 0x200) {
        for (u16 y = 0; y < 32; y++) BTL_CORE->wave_lines[y] = 256;
        l = BTL_CORE->wave_lines;
        step = 32;
    } else if (key & 0x400) {
        const s8 *v = bg_vwave_tab[aw_amp[0] / 2 - 1];
        for (u16 y = 0; y < 32; y++) BTL_CORE->wave_lines[y] = (aw_amp[0] & 1) && !(y & 1) ? 0 : -v[(aw_ph[0] + y) & 31];
        l = BTL_CORE->wave_lines;
        step = 32;
    } else l = key == 0xfe ? bg_flat_lines : key >= 0xe0 ? bg_shift_lines[key < 0xe2 ? key - 0xe0 : key - 0xe1]
                                                          : &bg_wave_lines[key];
    for (u16 y = 0; y < 152; y += step) VDP_setHorizontalScrollLine(BG_B, y, (s16 *)l, min(step, 152 - y), DMA_QUEUE);
}
static u16 slide_used[6][16];
static s16 slide_tx[6];
static bool group_slide;
static u8 mon_side(u8 i);
static u8 slide_lead[3];
static s16 slide_off[3];
static u8 slide_g[6];
static u8 slide_grp(u8 m) { return slide_g[m]; }
static void slide_tick(void)
{
    for (u16 k = 0; k < nmon && k < 6; k++) {
        s16 t = slide_off[slide_grp(k)] >> 3, c = slide_tx[k];
        if (t == c) continue;
        if ((t < 0 ? -t : t) <= (c < 0 ? -c : c)) {
            s16 d = t - c;
            t = c + (d > 2 ? 2 : d < -2 ? -2 : d);
        }
        mon[k].x = (mon[k].x + t - c) & 63;
        slide_tx[k] = t;
    }
}
void btl_mon_move(u8 m, s16 dx)
{
    if (m >= 6) return;
    if (group_slide) {
        u8 g = slide_grp(m);
        if (slide_lead[g] == m) slide_off[g] += dx;
        return;
    }
    mon_ox[m] += dx;
}

static u16 copy_top;
#define aura_cell (fx_tab.aura)
_Static_assert(AURA_CELLS == 64, "game.h FxTab");

static u8 sink_w, sink_h;
static s16 sink_dy;
static bool sink_cp;
static u16 sink_own;
static void sink_cut(u8 i, u16 r0, u16 r1)
{
    u16 n = mon[i].size;
    span_cut = sink_h * 8 - sink_dy;
    copy_pc(i, r0 * n, (r1 + 1) * n, 0);
    span_cut = 0x7fff;
}
void btl_mon_sink(u8 i, s16 dy)
{
    if (i >= nmon) return;
    bool gone = !(wipe_mask >> i & 1) && (mon[i].hidden || !(mon_shown >> i & 1));
    if (sink_m != i && (dy == 0 || !mon[i].alive || gone)) return;
    if (sink_m != i) swap_drop();
    Mon *m = &mon[i];
    if (sink_m != i) {
        if (sink_m != 0xff || ((m->flip ^ m->conf) & 1) || aura_borrow) return;
        if (dy < 0) {
            if (wipe_entry && (wipe_mask >> i & 1)) return;
            flash_ready = FALSE;
            sink_m = i; sink_lift = TRUE; sink_dy = dy; return;
        }
        bool rise = wipe_entry && (wipe_mask >> i & 1);
        if (!rise && m->vflip) return;
        flash_ready = FALSE;
        mon_extent(i, &sink_w, &sink_h);
        if (rise) { draw_monster(i, FALSE); sink_hold = TRUE; }
        sink_rise = rise;
        sink_m = i;
        sink_dy = 0;
        if (rise) { sink_dy = dy; return; }
        {
            u16 vt = mon_gfx(i)->vtiles;
            sink_cp = mon_vram_end + vt <= T_BAR;
            if (sink_cp) {
                sink_own = m->tile;
                m->tile = spr_tile[i] = mon_vram_end;
                sink_cut(i, 0, m->size - 1);
            }
        }
    }
    if (sink_lift) {
        sink_dy = min(sink_dy + dy, 0);
        if (sink_dy == 0) { sink_end(); btl_mon_vis(i, mon[i].alive); }
        return;
    }
    s16 old_dy = sink_dy;
    sink_dy = max(sink_dy + dy, 0);
    if (sink_rise) {
        if (sink_dy == 0) { sink_end(); draw_monster(i, mon[i].alive); }
        return;
    }
    if (sink_cp) {
        s16 a = (sink_h * 8 - old_dy - 1) >> 3, b = (sink_h * 8 - sink_dy - 1) >> 3, hi = m->size - 1;
        if (a > b) { s16 t = a; a = b; b = t; }
        sink_cut(i, max(a, 0), min(b, hi));
    }
}
static void sink_end(void)
{
    if (sink_cp && sink_m != 0xff) mon[sink_m].tile = spr_tile[sink_m] = sink_own;
    sink_cp = FALSE;
    sink_m = 0xff;
    sink_rise = sink_hold = sink_lift = FALSE;
}
void btl_mon_sink_done(void)
{
    u8 i = sink_m;
    if (i == 0xff) return;
    sink_end();
    btl_mon_vis(i, mon[i].alive);
}
static void mon_extent(u8 i, u8 *w, u8 *h);
static void draw_monster_cells(u8 i, bool show, u8 pal)
{
    if (mon_air >> i & 1) show = FALSE;
    mon_shown = show ? mon_shown | 1 << i : mon_shown & ~(1 << i);
    mon_seen |= mon_shown;
    spr_pal[i] = pal; spr_tile[i] = mon[i].tile;
}

#define SW (&BTL_CORE->swap)
static void swap_drop(void)
{
    for (u16 i = 0; SW->on; i++, SW->on >>= 1) if (SW->on & 1) { spr_tile[i] = mon[i].tile; spr_pal[i] = mon[i].pal; }
    SW->n = 0;
}
static void mon_swap(u8 i, const u8 *map)
{
    if (i >= nmon) return;
    if (!map) {
        if (SW->on >> i & 1) { SW->on &= ~(1 << i); spr_tile[i] = mon[i].tile; spr_pal[i] = mon[i].pal; }
        return;
    }
    if (!(mon_shown >> i & 1) || copy_mask || aura_borrow || (sink_m != 0xff && sink_cp)) return;
    u16 k = 0;
    const u32 *mw = (const u32 *)map;
    while (k < SW->n && (SW->gfx[k] != mon_gfxi[i] || SW->map[k][0] != mw[0] || SW->map[k][1] != mw[1])) k++;
    if (k == SW->n) {
        const u16 vt = mon_gfx(i)->vtiles;
        if (!SW->on) SW->n = 0;
        k = SW->n;
        if (!k) SW->free = mon_vram_end;
        if (k == BTL_SWAP_N || SW->free + vt > aura_top) return;
        u8 n[16] __attribute__((aligned(4)));
        memcpy(n, map, 8); memcpy(n + 8, map, 8);
        n[0] = 0;
        lut_of = 0xff;
        flash_ready = FALSE;
        mon_lut_n(n, mon_lut_buf);
        mon_load_lut(i, SW->free, TRUE);
        SW->gfx[k] = mon_gfxi[i]; SW->map[k][0] = mw[0]; SW->map[k][1] = mw[1];
        SW->at[k] = SW->free; SW->free += vt; SW->n++;
    }
    SW->on |= 1 << i;
    spr_tile[i] = SW->at[k]; spr_pal[i] = PAL1;
}
void btl_target_pal(u8 target, const u8 *map, const u16 *s)
{
    if (target & 0x80) { mon_swap((target & 0x0f) - 4, map); return; }
    u16 *pal = s ? SW->pal : NULL;
    if (s) for (u16 f = 1; f < 12; f++) pal[f - 1] = s[f & 7];
    for (u16 i = 0; i < npty; i++) {
        if (pty[i].slot != (target & 3) || (!pal && !(SW->pty >> i & 1))) continue;
        SW->pty = pal ? SW->pty | 1 << i : SW->pty & ~(1 << i);
        obj_status_recolour(pty[i].ch, pal);
        obj_pal_gen++;
    }
}
COLD_OS void btl_member_tint(u8 slot, u16 add)
{
    for (u16 i = 0; i < npty; i++) {
        if (pty[i].slot != slot || (SW->pty >> i & 1)) continue;
        obj_tint_pal(pty[i].ch, add, SW->pal);
        SW->pty |= 1 << i;
        obj_status_recolour(pty[i].ch, SW->pal);
    }
}
void btl_target_pal_end(void)
{
    swap_drop();
    for (u16 s = 0; SW->pty && s < 4; s++) btl_target_pal(s, NULL, NULL);
}

static void make_numerals(u32 *t, u16 x0, u16 n)
{
    static const u8 col[16] = { [0xc] = UI_SHADOW, [0xd] = UI_TEXT };
    for (const u8 *s0 = dmg_numerals + x0; n; n--, s0 += 8) {
        const u8 *s = s0;
        for (u16 y = 8; y; y--, s += 96 - 8) {
            u32 w = 0;
            for (u16 x = 8; x; x--) w = w << 4 | col[*s++ & 15];
            *t++ = w;
        }
    }
}

static u8 heal_pal = PAL0, ready_pal = PAL0;

static const u32 arrow_tiles[3][16] = {
    { 0x01111111, 0x12222222, 0x01222222, 0x00122222, 0x00019999, 0x00001991, 0x00000110, 0x00000000,
      0x11100000, 0x22210000, 0x22100000, 0x21000000, 0x10000000, 0x00000000, 0x00000000, 0x00000000 },
    { 0x01111111, 0x19999999, 0x01222222, 0x00122222, 0x00012222, 0x00001221, 0x00000110, 0x00000000,
      0x11100000, 0x99910000, 0x22100000, 0x21000000, 0x10000000, 0x00000000, 0x00000000, 0x00000000 },
    { 0x01111111, 0x12222222, 0x01999999, 0x00199999, 0x00012222, 0x00001221, 0x00000110, 0x00000000,
      0x11100000, 0x22210000, 0x99100000, 0x91000000, 0x10000000, 0x00000000, 0x00000000, 0x00000000 },
};
static u8 arrow_phase;

static u8 scroll_shown = 0xff;
static void scroll_tiles(u8 form)
{
    static const char *const up[2][6] = {
        { "   o   ", "  ooo  ", " oo#oo ", "oo###oo", "o#####o", "ooooooo" },
        { "   #   ", "  ###  ", " ##o## ", "##ooo##", "#ooooo#", "#######" } };
    u32 t[16] = { 0 };
    for (u16 r = 0; r < 12; r++) {
        const char *s = r < 6 ? up[form & 1][r] : up[form >> 1 & 1][11 - r];
        u32 w = 0;
        for (u16 x = 0; x < 7; x++)
            w |= (u32)(s[x] == 'o' ? UI_SHADOW : s[x] == '#' ? UI_TEXT : 0) << (28 - 4 * x);
        t[1 + r] = w;
    }
    VDP_loadTileData(t, T_SCROLL, 2, DMA_QUEUE_COPY);
    scroll_shown = form;
}

static void make_sprite_tiles(void)
{
    u8 *buf = BATTLE_SCRATCH;
    memset(buf, 0, 24 * 32);
    make_numerals((u32 *)buf, 16, 10);
    static const u8 hand_col[16] = { [0xc] = UI_SHADOW, [0xd] = UI_TEXT, [0xe] = UI_TEXT, [0xf] = UI_GREY };
    for (u16 y = 0; y < 12; y++)
        for (u16 x = 0; x < 16; x++) {
            u8 c = hand_col[menu_hand[y * 16 + x] & 15];
            if (!c) continue;
            u8 *p0 = &buf[(20 + (x >> 3) * 2 + ((y + 2) >> 3)) * 32 + ((y + 2) & 7) * 4 + ((x & 7) >> 1)];
            *p0 = (*p0 & ((x & 1) ? 0xf0 : 0x0f)) | (c << ((x & 1) ? 0 : 4));
        }
    VDP_loadTileData((const u32 *)buf, T_DIGIT, 24, DMA);
    VDP_loadTileData(char_shadow_tiles, T_SHADOW, 2, DMA);
    arrow_phase = 0xff;
    scroll_shown = 0xff;
    memset(icon_shown, 0xff, sizeof(icon_shown));
    memset(pst_loaded, 0xff, sizeof(pst_loaded));
    memset(pst_key, 0xff, sizeof(pst_key));
    vanish_shown = 0; memset(vanish_t, 0, sizeof(vanish_t));
    memset(sp_key, 0xff, sizeof(sp_key));
    heal_pal = PAL0;
    _Static_assert(UI_TEXT == 2 && UI_SHADOW == 1 && UI_HEAL == 8, "the healing digits: the text colour's bit moved");
    for (u32 *t = (u32 *)buf, *e = t + 10 * 8; t < e; t++) *t = (*t & 0x11111111) | (*t & 0x22222222) << 2;
    memset(buf + 10 * 32, 0, 10 * 32);
    VDP_loadTileData((const u32 *)buf, T_HEAL, 20, DMA);
    make_numerals((u32 *)buf, 0, 2);
    VDP_loadTileData((const u32 *)buf, T_MISS, 2, DMA);
}

static u8 gauge_drawn[MAX_PTY];
static bool gauge_tpl_ok;
static bool gauge_off;
#define GAUGE_TPL (BATTLE_SCRATCH + 1536)

static void draw_full_gauge(u8 *buf, u8 lit, u8 rim, u8 light, u8 mid)
{
    static const char *const shape[7] = {
        "      LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL      ",
        "     LLL                                LLL     ",
        "    LLM.ffffffffffffffffffffffffffffffff.MLL    ",
        "    LMM.FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF.MML    ",
        "    LLM.ffffffffffffffffffffffffffffffff.MLL    ",
        "     LLL                                LLL     ",
        "      LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL      " };
    memset(buf, 0, 6 * 32);
    for (u16 y = 0; y < 7; y++)
        for (u16 x = 0; x < 46; x++) {
            char k = shape[y][x];
            u8 c = k == 'L' ? light : k == 'M' ? mid : k == 'F' ? lit : k == 'f' ? rim : 0;
            if (c) buf[(x >> 3) * 32 + (y + 1) * 4 + ((x & 7) >> 1)] |= c << ((x & 1) ? 0 : 4);
        }
}

BTL_HOT static void update_gauges(void)
{
    u8 *buf = BATTLE_SCRATCH + 24 * 32;
    if (!gauge_tpl_ok) {
        draw_full_gauge(GAUGE_TPL, UI_TEXT, UI_GREY, UI_TEXT, UI_GREY);
        ready_pal = PAL0;
        draw_full_gauge(GAUGE_TPL + 6 * 32, UI_HEAL, UI_SHADOW, UI_TEXT, UI_GREY);
        gauge_tpl_ok = TRUE;
    }
    for (u16 i = 0; i < npty; i++) {
        bool morph = i == morph_who && (morph_time >> 8);
        bool ready = !morph && pty[i].ready;
        u16 fill = pty_alive(i) ? divu(mulu_hw(morph ? morph_time : pty[i].atb, 44), ATB_FULL) : 0;
        u8 key = fill | (ready ? 0x80 : 0);
        if (gauge_drawn[i] == key) continue;
        gauge_drawn[i] = key;
        u32 *d = (u32 *)(buf + i * 6 * 32);
        memcpy(d, GAUGE_TPL + (ready ? 6 * 32 : 0), 6 * 32);
        if (ready) goto send;
        s16 len = lut_gauge_len[fill];
        for (u16 t = 1; t <= 4; t++, len -= 8) {
            u32 mask = lut_gauge_mask[len >= 8 ? 8 : len <= 0 ? 0 : len];
            for (u16 y = 3; y <= 5; y++) d[t * 8 + y] &= mask;
        }
    send:
        VDP_loadTileData(d, T_GAUGE + i * 6, 6, DMA_QUEUE);
    }
}
