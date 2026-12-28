static bool anim_live;
static bool dance_anim;
static bool blitz_anim;
static bool script_walk;
static bool acting;
static bool death_sweep;
u8 btl_fight_again;
static bool fight_go(void);
static bool fight_left;
static Action fight_more;
static bool desp_act;
static void desperation(void)
{
    if (!act.by_party || act.kind != ACT_FIGHT || act.target_party || (act.arg & 0x80)) return;
    const BtlEnt *e = &btl_ent[act.who];
    if ((btl_turn >> 8) < 3 || !(e->st[1] & ST2_NEAR_FATAL) || (e->st[1] & (ST2_CONFUSE | ST2_IMAGE)) ||
        (e->st[0] & (ST1_VANISH | ST1_ZOMBIE))) return;
    if (rand8() & 0x0f) return;
    u8 bit = 1 << act.who;
    if (desp_used & bit) return;
    desp_used |= bit;
    u8 actor = pch(act.who)->actor;
    if (actor != 12 && actor >= 11) return;
    act.kind = ACT_SPELL;
    act.arg = 0xf0 + (actor == 12 ? 11 : actor);
    desp_act = TRUE;
    fight_left = FALSE;
}
COLD_OS static void start_action(const Action *a)
{
    act = *a;
    acting = TRUE;
    desp_act = FALSE;
    phase = 0;
    phase_t = 0;
    if (!act.by_party && act.target_party && jumping) {
        bool any = FALSE;
        for (u16 k = 0; k < npty; k++) if (pty_alive(k) && !(jumping >> k & 1)) any = TRUE;
        if (!any) { acting = FALSE; return; }
    }
    if (!act.by_party && act.target_party && act.target < npty) {
        s16 ax, ay;
        mon_center(act.who, &ax, &ay);
        bool left = pty[act.target].x < ax;
        if (left != (mon[act.who].flip ^ mon[act.who].conf)) btl_mon_flip(act.who);
    }
    if (act.by_party && !pty[act.who].ai && (act.kind == ACT_ITEM || act.kind == ACT_THROW)) {
        for (u16 k = 0; k < 256; k++)
            if (items[k] == act.arg && item_qty[k]) { if (!--item_qty[k]) items[k] = 0xff; break; }
    }
    if (!btl_sketch_source) desperation();
    if (!act.target_party && act.target != 0xff && !mon_up(act.target) &&
        !(act_raises(&act) && mon[act.target].alive && !mon[act.target].hidden)) {
        if (act.kind == ACT_ITEM) { acting = FALSE; return; }
        if (DBGV(battle_autoplay) && DBGV(battle_autoplay) != 3 && act.by_party) {
            if (act.kind == ACT_JUMP) jump_ground(act.who);
            acting = FALSE; return;
        }
        u16 m = 0, side[2] = { 0, 0 };
        for (u16 i = 0; i < nmon; i++)
            if (mon_up(i) && !(act.by_party && mon[i].untargetable)) { m |= BTL_MASK(ENT_MON(i));     if (btl_type == 2) side[mon_side(i) == 2] |= BTL_MASK(ENT_MON(i)); }
        if (!m) { if (act.by_party && act.kind == ACT_JUMP) jump_ground(act.who); acting = FALSE; return; }
        if (act.by_party && btl_type == 2 && side[0] && side[1]) m = side[rand8() & 1];
        m = rand_bit(m);
        for (u16 i = 0; i < nmon; i++) if (m & BTL_MASK(ENT_MON(i))) act.target = i;
    }
    if (act.by_party && !act.target_party && act.target == 0xff && btl_type == 2 && !act.side && !act_both(&act)) {
        u8 have = 0;
        for (u16 i = 0; i < nmon; i++) if (mon_up(i)) have |= mon_side(i);
        act.side = have == 3 ? 1 + (rand8() & 1) : have;
    }
    if (act.by_party && !act.target_party && (act.target < nmon || (act.target == 0xff && act.side && !act_both(&act)))) {
        s16 mx = act.side == 1 ? 0 : 255, my;
        if (act.target < nmon) mon_center(act.target, &mx, &my);
        bool right = PTY_RIGHT(act.who);
        if (right ? mx < pty[act.who].x : mx > pty[act.who].x + 16) {
            pty_turn ^= 1 << act.who;
            btl_chars[pty[act.who].slot].facing = PTY_RIGHT(act.who);
        }
    }
    if (act.target_party && act.target != 0xff && (!pty_alive(act.target) || (jumping >> act.target & 1)) && act.kind != ACT_ITEM &&
        !act_raises(&act)) act.target = rand_pty();
    if (mon_short_mp(&act) || (swd_act && !swd_first) || runic_takes(&act)) ;
    else if (act.kind == ACT_SPELL && act.arg != SP_SPECIAL) show_attack_name(act.arg);
    else if (!btl_weapon_follow && act.kind == ACT_ATTACK && act.arg < ATK_BATTLE) show_attack_name(act.arg);
    else if (btl_sketch_source && act.kind == ACT_ATTACK && act.arg == ATK_SPECIAL &&
             !(btl_ent[btl_sketch_source - 1].st[0] & ST1_IMP)) {
        u8 b[10]; show_bar(b, put_name(b, 0, mon[btl_sketch_source - 5].d->special_name, 10), TRUE, FALSE);
    }
    else if (act.kind == ACT_SPELL) { u8 b[10]; show_bar(b, put_name(b, 0, act.by_party ? rage_tbl[pty[act.who].rage].sname : mon[act.who].d->special_name, 10), TRUE, FALSE); }
    else if (act.kind == ACT_STEAL) show_bar(to_ff6("Steal"), 5, TRUE, FALSE);
    else if (act.kind == ACT_CMDATK) { const char *s = cmd_atk(act.arg)->name; show_bar(to_ff6(s), strlen(s), TRUE, FALSE); }
    else if (act.kind == ACT_ITEM || act.kind == ACT_TOOLS || act.kind == ACT_THROW) { u8 b[12]; show_bar(b, put_name(b, 0, &item_name_tbl[act.arg * 12], 12), TRUE, FALSE); }
    walk_x = act.by_party && PTY_RIGHT(act.who) ? 24 : -24; walk_y = 0; walk_n = 8; back_n = 8;
    if (act.by_party && magitek(act.who)) { walk_n = back_n = 24; }
    if (act.by_party && magitek(act.who) && act.kind == ACT_SPELL && !act.target_party &&
        (act.arg == SP_FIRE_BEAM || act.arg == SP_BOLT_BEAM || act.arg == SP_ICE_BEAM)) {
        walk_x = walk_y = 0;
        walk_n = back_n = 1;
    }
    script_walk = act.by_party && (act.kind == ACT_ITEM || btl_sketch_source ||
                  (!magitek(act.who) && (act.kind == ACT_FIGHT || act.kind == ACT_CAPTURE || act.kind == ACT_JUMP || act.kind == ACT_POSSESS || act.kind == ACT_SKETCH || act.kind == ACT_STEAL || act.kind == ACT_TOOLS || act.kind == ACT_THROW || act.kind == ACT_MORPH || act.kind == ACT_REVERT || act.kind == ACT_RUNIC || dance_anim || blitz_anim || (swd_act && swd_first) ||
                                         act.kind == ACT_CMDATK)));
    if (script_walk) {
        walk_x = walk_y = 0;
        walk_n = 1;
    }
    if (!walk_n) walk_n = back_n = 1;
    walk_at = mflash_at = 0;
    if (act.by_party && act.kind == ACT_SPELL && !magitek(act.who) && walk_n > 1) walk_at = 0xffff;
}

#define DEATH_FRAMES 32
static u8 dying;
static u8 dying_own;
static u8 esc_fade;
static const u8 own_map[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
#define DYING_MAP(i) ((dying_own >> (i) & 1) ? own_map : death_map)
static u16 dissolve_tile[8];
static u16 mon_tile0[MAX_MON];
static u8 death_draw;
static u8 death_map[16];

  static __attribute__((noinline)) void redraw_living(void)
{
    for (u16 i = 0; i < nmon; i++) if (mon[i].alive && !mon[i].hidden) draw_monster(i, TRUE);
}

#include "dissolve_masks.h"

static u8 copy_lut_gen;
static bool copy_rows(u8 i, u16 r0, u16 r1, u8 lv)
{
    Mon *m = &mon[i];
    u16 n = m->size, k0 = r0 * n, k1 = min(r1, n) * n;
    if (k1 <= k0) return TRUE;
    return copy_pc(i, k0, k1, lv);
}
static bool copy_defer;
static bool copy_pc(u8 i, u16 k0, u16 k1, u8 lv)
{
    Mon *m = &mon[i];
    const u8 *sk = mon_slot_k[i];
    const u16 vt = mon_gfx(i)->vtiles, n = m->size, cap = (MAX_MAP_CELLS - DISSOLVE_BUF) / 32;
    u8 *lut = mon_lut_buf;
    if (lut_of != (i | (copy_lut_gen << 3))) { mon_lut(i, NULL, lut); lut_of = i | (copy_lut_gen << 3); }
    scratch_take();
    u32 *buf = (u32 *)(BATTLE_SCRATCH + DISSOLVE_BUF);
    for (u16 s = 0; s < vt; ) {
        if (sk[s] < k0 || sk[s] >= k1) { s++; continue; }
        u16 s1 = s + 1;
        while (s1 < vt && s1 - s < cap && sk[s1] >= k0 && sk[s1] < k1) s1++;
        u32 *d = buf;
        for (u16 q = s; q < s1; q++, d += 8) {
            u16 k = sk[q];
            u8 l = span_rowlv ? span_rowlv[divu(k, n)] : span_lv ? span_lv[k - k0] : lv;
            if (l >= 8) { memset(d, 0, 32); continue; }
            mon_conv(i, lut, k, 1, (u8 *)d);
            if (span_cut < 0x7fff) {
                s16 keep = span_cut - (s16)(divu(k, n) << 3);
                if (keep <= 0) memset(d, 0, 32);
                else if (keep < 8) memset(d + keep, 0, (8 - keep) * 4);
            }
            if (!l) continue;
            const u32 (*mk)[16] = dissolve_masks[l - 1];
            u16 r = k * 3 & 7, sh = k & 15;
            for (u16 y = 0; y < 8; y++) if (d[y]) d[y] &= mk[(r + y) & 7][sh];
        }
        if (!DMA_transfer(DMA_QUEUE_COPY, DMA_VRAM, buf, (m->tile + s) * 32, (s1 - s) * 16, 2)) {
            if (copy_defer) return FALSE;
            VDP_loadTileData(buf, m->tile + s, s1 - s, DMA);
        }
        s = s1;
    }
    return TRUE;
}
static void copies_set(u8 mask)
{
    for (u16 i = 0; i < nmon; i++) {
        if (!(copy_mask >> i & 1)) continue;
        mon[i].tile = copy_orig[i];
        if (copy_inplace >> i & 1) mon_load_pc(i, mon[i].tile, NULL, FALSE);
    }
    copy_mask = copy_inplace = 0;
    copy_lut_gen = (copy_lut_gen + 1) & 15;
    u16 free = mon_vram_end;
    for (u16 i = 0; i < nmon; i++) {
        if (!(mask >> i & 1)) continue;
        u16 n = mon_gfx(i)->vtiles;
        copy_orig[i] = mon[i].tile;
        copy_rows_on[i] = 0;
        if (free + n <= T_BAR) { mon[i].tile = free; free += n; }
        else {
            bool shared = FALSE;
            for (u16 j = 0; j < nmon; j++)
                if (!(mask >> j & 1) && mon[j].alive && mon[j].tile == mon[i].tile) shared = TRUE;
            if (shared) continue;
            copy_inplace |= 1 << i;
        }
        copy_mask |= 1 << i;
        {
            u8 rl[16];
            for (u16 ty = 0; ty < mon[i].size; ty++) rl[ty] = wipe_level(i, ty, wipe_y, wipe_dir);
            span_rowlv = rl;
            copy_pc(i, 0, mulu_hw(mon[i].size, mon[i].size), 0);
            span_rowlv = NULL;
        }
        if (mon[i].alive && !mon[i].hidden) draw_monster(i, TRUE);
    }
}

COLD_OS void btl_boss_fade(u8 r, u8 g)
{
    static u8 lv, done;
    u16 s = r * 2 + g;
    u8 want = s < 94 ? lut_boss8[s] : divu(s * 8, 93);
    if (!copy_mask) { lv = done = 0; return; }
    if (want != lv && want > lv && want <= 8) {
        bool kept = boss_kept;
        scratch_take();
        u32 *d = (u32 *)(BATTLE_SCRATCH + DISSOLVE_BUF);
        const u32 *end = (const u32 *)(BATTLE_SCRATCH + MAX_MAP_CELLS);
        const u32 (*mk)[16] = want < 8 ? dissolve_masks[want - 1] : NULL;
        bool all = TRUE;
        for (u16 i = 0; i < nmon && all; i++) {
            if (!(copy_mask >> i & 1)) continue;
            u16 n = mon_gfx(i)->vtiles;
            if (d + n * 8 > end) { all = FALSE; break; }
            u32 *buf = d;
            const u8 *sk = mon_slot_k[i];
            if (!mk) memset(d, 0, n * 32), d += n * 8;
            else {
                if (!kept) {
                    u8 *lut = mon_lut_buf;
                    if (lut_of != (i | (copy_lut_gen << 3))) { mon_lut(i, NULL, lut); lut_of = i | (copy_lut_gen << 3); }
                    mon_conv_pc(i, lut, 0, n, (u8 *)d);
                }
                for (u16 q = 0; q < n; q++, d += 8) {
                    u16 k = sk[q], r0 = k * 3 & 7, sh = k & 15;
                    for (u16 y = 0; y < 8; y++) if (d[y]) d[y] &= mk[(r0 + y) & 7][sh];
                }
            }
            VDP_loadTileData(buf, mon[i].tile, n, DMA_QUEUE);
            scratch_queued();
        }
        if (all) { boss_kept = TRUE; lv = want; done = 0xff; return; }
        lv = 0xff;
    }
    if (want != lv) { lv = want; done = 0; }
    u8 row = 0;
    for (u16 i = 0; i < nmon; i++) {
        if (!(copy_mask >> i & 1)) continue;
        for (u16 ty = 0; ty < mon[i].size; ty++, row++) {
            if (row < done) continue;
            copy_defer = TRUE;
            bool ok = copy_rows(i, ty, ty + 1, lv);
            copy_defer = FALSE;
            if (!ok) return;
            done = row + 1;
        }
    }
    for (u16 i = 0; i < nmon; i++)
        if ((copy_mask & copy_redraw) >> i & 1) draw_monster(i, TRUE);
    copy_redraw &= ~copy_mask;
}
static void dissolve_dying(u16 t)
{
    const u32 (*masks)[16] = dissolve_masks[t / 2 - 1];
    bool reuse = dissolve_kept, all = TRUE;
    scratch_take();
    u32 *d = (u32 *)(BATTLE_SCRATCH + DISSOLVE_BUF);
    const u32 *end = (const u32 *)(BATTLE_SCRATCH + MAX_MAP_CELLS);
    for (u16 i = 0; i < nmon; i++) {
        if (!(dying >> i & 1) || !dissolve_tile[i]) continue;
        u16 n = mon_gfx(i)->vtiles;
        const u8 *sk = mon_slot_k[i];
        if (d + n * 8 > end) { all = FALSE; break; }
        u32 *buf = d;
        if (reuse)
            for (u16 q = 0; q < n; q++, d += 8) {
                u16 k = sk[q];
                u16 r0 = k * 3 & 7, sh = k & 15;
                for (u16 y = 0; y < 8; y++) if (d[y]) d[y] &= masks[(r0 + y) & 7][sh];
            }
        else {
            u8 *lut = mon_lut_buf; lut_of = 0xff;
            mon_lut(i, DYING_MAP(i), lut);
            mon_conv_pc(i, lut, 0, n, (u8 *)d);
            for (u16 q = 0; q < n; q++, d += 8) {
                u16 k = sk[q];
                u16 r0 = k * 3 & 7, sh = k & 15;
                for (u16 y = 0; y < 8; y++) if (d[y]) d[y] &= masks[(r0 + y) & 7][sh];
            }
        }
        VDP_loadTileData(buf, dissolve_tile[i], n, DMA_QUEUE);
        scratch_queued();
    }
    dissolve_kept = all;
}

static void fade_dying(u16 t)
{
    if (death_draw && t >= 2) {
        for (u16 i = 0; i < nmon; i++)
            if ((death_draw >> i & 1) && (dying >> i & 1)) { mon[i].tile = dissolve_tile[i]; draw_monster_pal(i, TRUE, PAL1); }
        death_draw = 0;
    }
    if (t && (t & 3) == 0) dissolve_dying(t / 2);
}

static void dissolve_begin(void);
static void mon_clear_set(void)
{
    u8 c = 0;
    for (u16 i = 0; i < nmon; i++) if (btl_ent[ENT_MON(i)].st[0] & ST1_VANISH) c |= 1 << i;
    mon_clear = c;
}
void btl_mon_clear(u8 m) { if (m < nmon) mon_clear |= 1 << m; }
static u16 raising;
static __attribute__((noinline)) void reraise_check(void)
{
    for (u16 e = 0; e < BTL_N; e++) {
        BtlEnt *b = &btl_ent[e];
        if (!(b->st[0] & ST1_DEAD) || !(b->st[3] & ST4_RERAISE)) continue;
        if (e < 4 ? e >= npty || pty[e].gone : e - 4 >= nmon || !mon[e - 4].alive || mon[e - 4].hidden) continue;
        b->st[3] &= ~ST4_RERAISE;
        raising |= BTL_MASK(e);
        cl_clear(e);
        cl_link(&FL->imm, &(Action) { e < 4, e < 4 ? e : e - 4, ACT_STATUS, BTL_EV_RERAISE, FALSE, 0, 0 });
    }
}
  static __attribute__((noinline)) void kill_dead_monsters(void)
{
    reraise_check();
    mon_clear_set();
    dying = 0;
    const u8 leave = mon_leaving;
    mon_leaving = 0;
    u8 died = 0;
    for (u16 i = 0; i < nmon; i++)
        if (mon[i].alive && !mon[i].hp && !(raising & BTL_MASK(ENT_MON(i))) && (FL->retal[ENT_MON(i)] == 0xff || mon[i].hidden ||
                                           (btl_ent[ENT_MON(i)].st[3] & ST4_HIDE))) {
            mon[i].alive = FALSE;
            if (leave >> i & 1) continue;
            died |= 1 << i;
            if (mon_shown >> i & 1) dying |= 1 << i;
        }
    dying_own = leave & mon_shown;
    dying |= dying_own;
    if (died) sound_sfx(0x2d);
    if (!dying) return;
    dissolve_begin();
}

static __attribute__((noinline)) void dissolve_begin(void)
{
    if (dying & ~dying_own) {
        static const u16 ramp[3] = { 0x7c1f, 0x5415, 0x2c0b };
        for (u16 k = 0; k < 3; k++) {
            u16 c = ramp[k], out = 0;
            for (u16 ch = 0; ch < 3; ch++) out |= lut_q7[(c >> (ch * 5)) & 31] << (1 + ch * 4);
            pal_cur[16 + 8 + k] = out;
        }
        pal_changed();
    }
    death_map[0] = 0;
    for (u16 k = 1; k < 16; k++) {
        u16 c = pal_cur[16 + k], l = (c >> 1 & 7) + (c >> 5 & 7) + (c >> 9 & 7);
        death_map[k] = l < 9 ? 10 : l < 14 ? 9 : 8;
    }
    u16 free = mon_vram_end;
    scratch_take();
    u8 *d = BATTLE_SCRATCH + DISSOLVE_BUF;
    bool all = TRUE;
    for (u16 i = 0; i < nmon; i++) {
        dissolve_tile[i] = 0;
        if (!(dying >> i & 1)) continue;
        u16 n = mon_gfx(i)->vtiles;
        if (free + n > T_BSPR) continue;
        dissolve_tile[i] = free;
        if (d + n * 32 > BATTLE_SCRATCH + MAX_MAP_CELLS) { mon_load_pc(i, free, DYING_MAP(i), FALSE); all = FALSE; }
        else {
            u8 *lut = mon_lut_buf; lut_of = 0xff;
            mon_lut(i, DYING_MAP(i), lut);
            mon_conv_pc(i, lut, 0, n, d);
            VDP_loadTileData((const u32 *)d, free, n, DMA_QUEUE);
            scratch_queued();
            d += n * 32;
        }
        free += n;
        death_draw |= 1 << i;
    }
    dissolve_kept = all;
}

static void bury_dying(void)
{
    for (u16 i = 0; i < nmon; i++) if (dying >> i & 1) draw_monster(i, FALSE);
    redraw_living();
    dying = 0;
}

static void update_action(void)
{
    phase_t++;
    switch (phase) {
    case 0:
        if (act.by_party) {
            if (walk_at == 0xffff && phase_t >= 20 && !msg_busy()) walk_at = phase_t;
            u16 f = walk_at == 0xffff || phase_t < walk_at ? 0 : min(phase_t - walk_at, walk_n);
            pty[act.who].dx = step_at(walk_x, f, walk_n);
            pty[act.who].dy = step_at(walk_y, f, walk_n);
            if (walk_at != 0xffff && walk_at && phase_t >= walk_at + walk_n) { flash_pal_off(); phase = 1; phase_t = 0; break; }
        }
        else {
            if (!mflash_at && !msg_busy()) mflash_at = phase_t;
            u16 f = mflash_at ? phase_t - mflash_at + 1 : 0;
            if (f == 1) mon_flash_prep(act.who);
            else if (f && f <= 14 && (f & 3) == 2) {
                mon_flash(act.who, !(f & 4));
                if (f == 14) flash_pal_off();
                if (name_bar && mon[act.who].y < 5) top_bar_map_q(T_BAR);
            }
            if (f < 20) break;
        }
        if (!walk_at && phase_t >= max(20, walk_n + 4) && !msg_busy()) { flash_pal_off(); phase = 1; phase_t = 0; }
        break;
    case 1:
        if (phase_t == 1) {
            apply_action();
            bool no_mp = !act.by_party && btl_res.no_mp;
            anim_shown = no_mp ? FALSE : play_spell_anim(&act);
            if (!anim_shown && !no_mp && act.kind == ACT_SPELL && act.arg != SP_SPECIAL && spell_flash(act.arg))
                screen_flash(spell_flash(act.arg));
            show_action();
            if (mon_leaving & mon_shown) { dying = dying_own = esc_fade = mon_leaving & mon_shown; dissolve_begin(); }
            show_reflect(&act);
            anim_shown = FALSE;
            if (btl_res.crit) screen_flash(0xe0);
            refresh_window();
        }
        if (esc_fade) {
            fade_dying(min(phase_t, DEATH_FRAMES));
            if (phase_t >= DEATH_FRAMES) { bury_dying(); esc_fade = 0; }
        }
        if (phase_t >= (fight_left ? 30 : 44) && !msg_busy() && !scan_next()) {
            if (act.kind == ACT_SKETCH && btl_sketch_target) {
                u8 m = btl_sketch_target - 1;
                btl_sketch_source = btl_sketch_target;
                btl_ent[act.who].special_prop = btl_ent[m].special_prop;
                btl_ent[act.who].special_anim = mon[m - 4].d->special_anim;
                Action next = { TRUE, act.who, btl_sketch_attack == ATK_BATTLE ? ACT_FIGHT : ACT_ATTACK,
                                btl_sketch_attack, FALSE, 0xff, 0 };
                next = rand_target(next);
                start_action(&next);
                break;
            }
            btl_sketch_source = btl_sketch_target = 0;
            if (fight_left && btl_weapon_spell == 0xff) {
                if (fight_go()) break;
                acting = TRUE;
            }
            phase = 2; phase_t = 0;
            if (act.by_party) {
                BtlChar *b = &btl_chars[pty[act.who].slot];
                b->frame = 0;
                b->action = 0;
                if (script_walk) {
                    walk_x = b->anim_off_x; walk_y = b->off_y;
                    b->anim_off_x = b->off_y = 0;
                    pty[act.who].dx = walk_x; pty[act.who].dy = walk_y;
                }
            }
        }
        break;
    case 2:
        if (act.by_party) {
            u16 f = back_n - min(phase_t, back_n);
            pty[act.who].dx = step_at(walk_x, f, back_n);
            pty[act.who].dy = step_at(walk_y, f, back_n);
        }
        if (phase_t == 1) { if (!death_sweep && btl_weapon_spell == 0xff) check_retal(); kill_dead_monsters(); }
        fade_dying(min(phase_t, DEATH_FRAMES));
        if (phase_t >= max(dying ? DEATH_FRAMES : 16, back_n)) {
            bury_dying();
            if (!death_sweep && act.by_party && act.kind == ACT_JUMP && !(act.arg & 3)) jump_ground(act.who);
            if (!death_sweep && btl_weapon_spell != 0xff) {
                Action next = act;
                next.kind = ACT_ATTACK;
                next.arg = btl_weapon_spell;
                btl_weapon_spell = 0xff;
                btl_weapon_follow = 1;
                if (btl_weapon_own) { btl_weapon_follow = 2; next.target = 0xff; next = rand_target(next); }
                start_action(&next);
                return;
            }
            if (fight_left && !death_sweep && fight_go()) { btl_fight_again = 0; return; }
            acting = death_sweep = FALSE;
            if (act.by_party) pty[act.who].dx = pty[act.who].dy = 0;
            if (!menu_open) refresh_window();
        }
        break;
    }
}

static void check_run_away(u8 i);
static void run_try(bool now);
static bool run_cant;
static bool run_held;
static void run_held_set(u16 held);
static s16 row_dx(u16 i);
static void aw_count(u8 e)
{
    u32 c = (u32)FL->aw_ctr[e] + (btl_ent[e].atb_const >> 1);
    FL->aw_ctr[e] = c;
    if (c <= 0xffff && (c >> 8) < FL->aw_dur[e]) return;
    FL->aw_dur[e] = 0xff;
    act_push(e);
}
