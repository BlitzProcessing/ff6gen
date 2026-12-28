u16 btl_sl[SL_N];
static u16 btl_act_sl[SL_N];
static u16 act_sl_next[SL_N];
static u8 ent_after;
u16 btl_spr_cap = 64;
u16 dbg_spr_line DBG_RAM;

void sl_note(u16 *bands, const VDPSprite *v, u32 n);
_Static_assert(SL_SH == 3 && SL_OFS == 32 && SL_LINES == 152, "glyph.s sl_note's bands");
void btl_spr_note(u16 n0, u16 n1)
{
    if (!SPR_LINES) return;
    if (n1 > n0) sl_note(btl_sl, &vdpSpriteCache[n0], n1 - n0);
}
static void act_rec(u16 n0, u16 n1)
{
    if (!SPR_LINES) return;
    if (n1 > n0) sl_note(act_sl_next, &vdpSpriteCache[n0], n1 - n0);
}

static u8 mon_tail;
static const u8 spr_px[4] = { 8, 16, 24, 32 };
static bool fz_on;
static s16 fz_mon[MAX_MON], fz_pty[4];
static inline s16 pty_key(u16 i) { return btl_chars[pty[i].slot].pos_y + btl_chars[pty[i].slot].off_y + pty[i].dy; }
static inline s16 mon_key(u16 i) { return mon[i].y + mon[i].size; }
bool btl_no_mons(void)
{
    for (u16 i = 0; i < nmon; i++) if ((mon_shown >> i & 1) && mon_gfx(i)->npc) return FALSE;
    return TRUE;
}
static u16 mon_sprites(u16 n, bool hi, bool count)
{
    u8 ord[MAX_MON];
    s16 ob[MAX_MON];
    u16 no = 0, need = 0;
    for (u16 i = 0; i < nmon; i++) {
        if (!((mon_shown & ~mon_clear) >> i & 1) || MP(i) != hi) continue;
        if (count) { need += mon_gfx(i)->npc; continue; }
        s16 b = fz_on ? fz_mon[i] : mon_key(i);
        u16 k = no++;
        while (k && ob[k - 1] <= b) { ord[k] = ord[k - 1]; ob[k] = ob[k - 1]; k--; }
        ord[k] = i; ob[k] = b;
    }
    if (count) return need;
    for (u16 oi = 0; oi < no; oi++) {
        u8 i = ord[oi];
        Mon *m = &mon[i];
        s16 x0 = m->x * 8;
        if (x0 >= 384) x0 -= 512;
        x0 += mon_ox[i] + mon_dx;
        s16 y0 = m->y * 8, cut = 0x7fff;
        if (i == sink_m) {
            y0 += sink_dy;
            if (!sink_rise && !sink_lift) cut = sink_h * 8 - sink_dy;
        }
        if (i == mon_jm) y0 += mon_jy;
        bool flip = (m->flip ^ m->conf) & 1, vf = m->vflip;
        u8 ew = m->size, eh = m->size;
        if (flip || vf) mon_extent(i, &ew, &eh);
        s16 W = ew << 3, H = eh << 3;
        u16 attr = TILE_ATTR_FULL(spr_pal[i], 0, vf, flip, spr_tile[i]);
        bool wv = (wipe_mask >> i & 1) && !(copy_mask >> i & 1);
        const MonsterGfx *g = mon_gfx(i);
        const MonPiece *p = g->pc;
        VDPSprite *v = &vdpSpriteCache[n];
        for (u16 k = g->npc; k && n < 64; k--, p++) {
            u16 sz = p->size;
            if (p->y >= cut) continue;
            s16 pw = spr_px[sz >> 2], ph = spr_px[sz & 3];
            s16 ry = vf ? H - p->y - ph : p->y;
            s16 x = x0 + (flip ? W - p->x - pw : p->x), y = y0 + ry;
            if (x <= -pw || x >= 256 || y >= SL_LINES) continue;
            if (wv && !wipe_vis(i, m->y + (ry >> 3))) continue;
            v->y = y + 0x80; v->size = sz; v->link = ++n; v->attribut = attr + p->tile; v->x = x + 0x80;
            v++;
        }
    }
    return n;
}

#define MC_MAX 20
static VDPSprite mc_spr[MC_MAX];
static u16 mc_sl[SL_N];
static u8 mc_cnt;
static u32 mc_sig = 1;
typedef struct {
    struct { u8 k[40]; VDPSprite s[3]; const u16 *hp; } note[4];
    u32 key;
    u16 sl[SL_N];
    u8 ord[4];
    bool all;
} PtyKeep;
_Static_assert(sizeof(((PtyKeep *)0)->note[0]) == 68, "pty_draw.s N_SIZE");
#define pk (*(PtyKeep *)(BATTLE_SCRATCH + SCR_PK))
_Static_assert(SCR_PK + sizeof(PtyKeep) <= SCR_PS, "pk: before pf_ps");
void btl_draw_static(bool on)
{
    if (on == fz_on) return;
    fz_on = on;
    pk.all = FALSE;
    mc_sig = 1;
    if (!on) return;
    for (u16 i = 0; i < npty; i++) fz_pty[i] = pty_key(i);
    for (u16 i = 0; i < nmon; i++) fz_mon[i] = mon_key(i);
}
u32 mon_sum(u32 s, u32 n);
static u32 mon_sig(void)
{
    u32 s = mon_shown | (u32)mon_prio << 8 | (u32)copy_mask << 16 | (u32)sink_m << 24;
    s ^= (u16)mon_dx ^ (u16)(mon_clear << 8);
    s = (s << 3 | s >> 29) + (u16)sink_dy + ((u32)(u16)mon_jy << 16);
    return mon_sum(s, nmon);
}
static u16 mon_lo(u16 n, bool keep)
{
    VDPSprite *v = &vdpSpriteCache[n];
    if (keep) {
        if (SPR_LINES) sl_add(act_sl_next, mc_sl);
        return spr_put(n, mc_spr, mc_cnt);
    }
    u16 n1 = mon_sprites(n, FALSE, FALSE), c = n1 - n;
    if (c > MC_MAX) { c = 0; mc_sig = 1; }
    mc_cnt = c;
    memcpy(mc_spr, v, c * sizeof(VDPSprite));
    if (SPR_LINES) {
        memset(mc_sl, 0, sizeof(mc_sl));
        if (n1 > n) sl_note(mc_sl, v, n1 - n);
        sl_add(act_sl_next, mc_sl);
    }
    return n1;
}

#if BTL_PLANE_FX
static void plane_hi(u16 n0, u16 n1)
{
    u8 c0, c1;
    bool bar = btl_bar_cols(&c0, &c1);
    s16 bl = c0 * 8, br = (c1 + 1) * 8;
    for (VDPSprite *v = &vdpSpriteCache[n0], *e = &vdpSpriteCache[n1]; v < e; v++) {
        s16 y = v->y - 0x80, h = spr_px[v->size & 3];
        if (y + h > SL_LINES) continue;
        if (bar && y < 40 && y + h > 8) {
            s16 x = v->x - 0x80;
            if (x + spr_px[(v->size >> 2) & 3] > bl && x < br) continue;
        }
        v->attribut |= 0x8000;
    }
}
#endif
static u8 ready_action(const Action *qa)
{
    u8 c2 = act_cmd(qa);
    bool swd_chg = qa->kind == ACT_SWDTECH && (qa->arg & 7) && !(qa->arg & 0x70);
    return (c2 == 0x02 || c2 == 0x19 || c2 == 0x1a || swd_chg) ? 0x09 : 0x0b;
}
typedef struct {
    const BtlChar *bc;
    const u8 *st;
    u32 mask;
    u8 cur, right, turn, act;
    u16 shadow, res;
} PtyCtx;
_Static_assert(offsetof(Mon, x) == 6 && offsetof(Mon, y) == 7 && offsetof(Mon, flip) == 16 && offsetof(Mon, vflip) == 17 &&
               offsetof(Mon, conf) == 19 && sizeof(Mon) == 34 && sizeof(mon_ox[0]) == 2 && sizeof(spr_tile[0]) == 2 &&
               sizeof(spr_pal[0]) == 1, "pty_draw.s M_*");
_Static_assert(offsetof(PtyCtx, mask) == 8 && offsetof(PtyCtx, cur) == 12 && offsetof(PtyCtx, right) == 13 &&
               offsetof(PtyCtx, turn) == 14 && offsetof(PtyCtx, act) == 15 && offsetof(PtyCtx, shadow) == 16 &&
               offsetof(PtyCtx, res) == 18 && offsetof(BtlChar, double_speed) == 25 && RIDER_DY == 2,
               "pty_draw.s C_*");
s32 pty_plain(const PtyCtx *c, u32 i, u32 n);
void pty_order(u8 *ord, const BtlChar *bc, u32 n);
extern u8 pty_kept;
u32 pty_same(const void *notes, const PtyCtx *c, u32 n, const u8 *act, u32 kept);
void pty_note(void *note, const PtyCtx *c, u32 i, u32 act, const VDPSprite *v);
_Static_assert(SLINE(1) - SLINE(0) == 12 && SLINE(3) - SLINE(0) == 36, "pty_draw.s gauge_put's rows");
u32 gauge_put(u32 n, u32 cnt, u32 hide, const u8 *drawn, u32 xy, u32 attrs);
BTL_HOT static void draw_sprites(void)
{
    BP_IN(7);
    if (group_slide) slide_tick();
    bg_wave();
    bg_flow();
    bg_cycle();
    BP_OUT(7);
    u16 n = 0;
    sl_begin(btl_sl, btl_act_sl, act_sl_next, (u32)SL_BIAS << 16 | SL_BIAS);
    u16 n_fx = 0, deep_n = 0;
    if (menu_open) {
        s16 cx, cy;
        bool flip = FALSE;
        if (menu_state == MS_TARGET && target_all) {
            cx = -32; cy = -32;
            if ((game_frame & 1) == !target_party)
                for (u16 i = 0; i < (target_party ? npty : nmon); i++) {
                    s16 x, y;
                    if (target_party ? !pty_ok(i) : !mon_ok(i)) continue;
                    if (!target_party && btl_type == 2 && mon_side(i) != mon_side(target_sel)) continue;
                    cursor_at(target_party, i, &x, &y);
                    bool fl = target_party ? PTY_CUR_R(i) : mon[i].hand_r;
                    VDP_setSpriteFull(n, x, y, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL0, 1, 0, fl, T_CURSOR), n + 1); n++;
                }
        } else if (menu_state == MS_BLITZ) { cx = -32; cy = -32; }
        else if (menu_state == MS_TARGET) {
            cursor_at(target_party, target_sel, &cx, &cy);
            flip = target_party ? PTY_CUR_R(target_sel) : mon[target_sel].hand_r;
        } else if (menu_items && eq_win) { cx = CANVAS_X + EQ_TX - 16 + eq_x[cur_actor] * EQ_LX; cy = CANVAS_Y + SLINE(1) - 2; }
        else if (menu_items) { cx = CANVAS_X - 4; cy = CANVAS_Y + SLINE(menu_sel) - 2; }
        else if (menu_grid) { cx = CANVAS_X - 4 + (menu_sel & 1) * (tools_list ? TOOLS_X : GRID_X);
                             if (!(menu_sel & 1) && (menu_kind[menu_sel] == ACT_SWDTECH || menu_kind[menu_sel] == ACT_DANCE)) cx -= 12 - NAMES_X0;
                             cy = CANVAS_Y + (magic_list ? SLINE5(menu_sel >> 1) : SLINE(menu_sel >> 1)) - 2; }
        else { cx = 16 - 8; cy = CANVAS_Y + SLINE(menu_sel) - 2; }
        VDP_setSpriteFull(n, cx, cy, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL0, 1, 0, flip, T_CURSOR), n + 1); n++;
        u8 magic_max = magic_list && magic_all_n > MAGIC_ROWS * 2 ? (magic_all_n + 1) / 2 - MAGIC_ROWS : 0;
        if ((menu_items && !eq_win) || rage_list || magic_max) {
            u8 pos = menu_items ? item_top : rage_list ? rage_top : magic_top,
               max = menu_items ? 255 - 4 : rage_list ? RAGE_MAX : magic_max;
            u16 step = divu_hw(rage_list || menu_items ? 0x23ff : 0x1aff, max) + 1;
            u8 can = !pos ? 2 : pos == max ? 1 : 0;
            u8 form = (game_frame >> 4) & 1 ? can : 0;
            if (form != scroll_shown) scroll_tiles(form);
            VDP_setSpriteFull(n, 240, 161 + 1 + (u8)(mulu_hw(pos, step) >> 8), SPRITE_SIZE(1, 2),
                              TILE_ATTR_FULL(PAL0, 1, 0, 0, T_SCROLL), n + 1); n++;
        }
        if (cur_actor < npty && !btl_esper_hide && !btl_esper_noind) {
            Pty *p = &pty[cur_actor];
            s16 ay = magitek(cur_actor) ? p->y + RIDER_DY - 7 - 12 : p->y - 7;
            u8 ph = (game_frame >> 3) % 3;
            if (ph != arrow_phase) { arrow_phase = ph; VDP_loadTileData(arrow_tiles[ph], T_ARROW, 2, DMA_QUEUE); }
            VDP_setSpriteFull(n, p->x + p->dx + 2, ay, SPRITE_SIZE(2, 1), TILE_ATTR_FULL(PAL0, 1, 0, 0, T_ARROW), n + 1); n++;
        }
    }
    static const u8 bounce[38] = { 3, 6, 8, 10, 11, 13, 14, 15, 15, 16, 16, 16, 16, 16, 15, 15,
                                   14, 13, 11, 10, 8, 6, 3, 0, 3, 4, 5, 6, 7, 7, 8, 8, 7, 7, 6, 5, 4, 3 };
    for (u16 k = 0; k < MAX_NUMS; k++) {
        if (!nums[k].t) continue;
        u16 age = NUM_LIFE - nums[k].t--;
        s16 by = age < 38 ? bounce[age] : 0;
        if (nums[k].v == NUM_MISS) {
            if (n < 60) { VDP_setSpriteFull(n, nums[k].x - 8, nums[k].y + 4 - by, SPRITE_SIZE(2, 1), TILE_ATTR_FULL(PAL0, 1, 0, 0, T_MISS), n + 1); n++; }
            continue;
        }
        u8 dig[5]; u16 nd = 0, v = nums[k].v;
        do { dig[nd++] = v % 10; v /= 10; } while (v && nd < 5);
        s16 x = nums[k].x - nd * 4;
        for (s16 d = nd - 1; d >= 0 && n < 60; d--, x += 8) {
            VDP_setSpriteFull(n, x, nums[k].y + 4 - by, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(nums[k].heal ? heal_pal : PAL0, 1, 0, 0, (nums[k].heal ? T_HEAL : T_DIGIT) + dig[d]), n + 1);
            n++;
        }
    }
    frames_want = !menu_grid && !in_scene;
    if (timer_shown) {
        if (timer_wait) timer_wait--;
        else { timer_wait = 60; timer_digits(timer_d); if (!timer_d[0]) timer_d[0] = 0xff; }
        if (!menu_open && !menu_grid && !in_scene && !btl_curtain_on && n < 59) n = timer_draw(n, 32, 209, timer_d, PAL0);
    }
    if (!in_scene && !menu_grid && !btl_curtain_on && !gauge_off)
        n = gauge_put(n, npty, pane_hide, gauge_drawn, (u32)(CANVAS_X + 184 + 0x80) << 16 | (CANVAS_Y + SLINE(0) + 0x80),
                      (u32)TILE_ATTR_FULL(ready_pal, 1, 0, 0, T_GAUGE) << 16 | TILE_ATTR_FULL(PAL0, 1, 0, 0, T_GAUGE));
    btl_spr_note(0, n);
    btl_spr_cap = 64 - ent_after;
#if BTL_PLANE_FX
    const u16 hi0 = n;
    u16 hi1 = n, hs0 = n, hs1 = n;
#endif
    { BP_IN(8); n = btl_draw_anim(n, FALSE); BP_OUT(8); }
    const u16 nf = n;
    u16 mon_end = 0;
    bool mon_keep = FALSE;
    { BP_IN(18); if (!btl_char_pal_off) status_pals(); BP_OUT(18); }
    BP_IN(19);
    PtyCtx cx = { btl_chars, btl_ent[0].st,
                  (u32)(ST1_POISON | ST1_BLIND) << 24 | (u32)(ST2_SLEEP | ST2_CONFUSE | ST2_BERSERK | ST2_SILENCE) << 16 |
                  ST4_RAGE | ST4_CONTROL | ST4_FLOAT,
                  cur_actor, char_right_tbl[btl_type], pty_turn, 0, TILE_ATTR_FULL(PAL0, 0, 0, 0, T_SHADOW), T_BTL_RES };
    extern u8 btl_esp_hide;
    const bool plain = !btl_esp_hide && !btl_esper_hide && !escaped && !run_held && btl_echo_slot == 0xff;
    const u8 actor = acting && act.by_party ? act.who : 0xff;
    u8 wact[4];
    u8 slots = 0;
    for (u16 i = 0; i < npty; i++) {
        slots |= 1 << pty[i].slot;
        wact[i] = i != actor && FL->st[i] != FS_IDLE && FL->head[i] != 0xff ? ready_action(&FL->cl[FL->head[i]]) : 0;
    }
    const u32 pkey = (u32)cur_actor << 24 | (u32)pty_turn << 16 | (u16)(actor << 8) | npty << 5 | (phase == 1) << 4 | btl_type;
    if (pk.key != pkey) { pk.key = pkey; pty_kept = 0; }
    const u8 same = plain && pty_kept ? pty_same(pk.note, &cx, npty, wact, pty_kept) : 0, every = (1 << npty) - 1;
    if (same != every) pk.all = FALSE;
    const u16 at_pass = !(btl_behind_bg & slots) ? 0 : (btl_behind_bg & slots) == slots ? 1 : 2;
    for (u16 pass = 0; pass < 2; pass++) {
    if (pass) {
        u16 s0 = n;
#if BTL_PLANE_FX
        hi1 = n; hs0 = n;
#endif
        act_rec(s0, n);
        {
            if (mon_prio & mon_shown) { u16 m0 = n; n = mon_sprites(n, TRUE, FALSE); act_rec(m0, n); }
            u32 sg = mon_sig();
            mon_keep = sg == mc_sig && !wipe_mask;
            mc_sig = sg;
            s16 cap = 64 - (s16)(mon_keep ? mc_cnt : mon_sprites(0, FALSE, TRUE)) - mon_tail;
            btl_bg_max = cap < (s16)n ? n : cap > ANIM_SPR_MAX ? ANIM_SPR_MAX : cap;
        }
        u16 e0 = n;
#if BTL_PLANE_FX
        hs1 = n;
#endif
        BP_IN(8); n = btl_draw_anim_back(btl_draw_anim(n, TRUE), FALSE); BP_OUT(8);
        n_fx += n - e0;
        n = mon_end = mon_lo(n, mon_keep);
        { u16 d0 = n; n = btl_draw_anim_back(n, TRUE); deep_n = n - d0; n_fx += deep_n; }
    }
    if (pass && !btl_behind_bg) break;
    u8 *ord = pk.ord;
    u16 np0 = n;
    const bool whole = pk.all && at_pass < 2 && n + 3 * npty < 64;
    if (whole) {
        if (at_pass == pass) {
            for (u16 oi = 0; oi < npty; oi++) n = spr_put(n, pk.note[ord[oi]].s, 3);
            if (SPR_LINES) sl_add(act_sl_next, pk.sl);
        }
        goto listed;
    }
    if (!fz_on) pty_order(ord, btl_chars, npty);
    else for (u16 i = 0; i < npty; i++) {
        static s16 oy[4];
        s16 y = fz_pty[i];
        u16 k = i;
        while (k && oy[k - 1] < y) { ord[k] = ord[k - 1]; oy[k] = oy[k - 1]; k--; }
        ord[k] = i; oy[k] = y;
    }
    for (u16 oi = 0; oi < npty; oi++) {
        s16 i = ord[oi];
        if (btl_behind_bg && ((btl_behind_bg >> pty[i].slot) & 1) != pass) continue;
        if ((same & pty_kept) >> i & 1 && n < 61) { n = spr_put(n, pk.note[i].s, 3); continue; }
        if (plain && (i != actor || (phase == 1 && (btl_chars[pty[i].slot].frame | btl_chars[pty[i].slot].action)))) {
            cx.act = wact[i];
            s32 r = pty_plain(&cx, i, n);
            if (r >= 0) {
                if (r - n == 3) { pty_note(&pk.note[i], &cx, i, wact[i], &vdpSpriteCache[n]); pty_kept |= 1 << i; }
                else pty_kept &= ~(1 << i);
                n = r;
                continue;
            }
        }
        pty_kept &= ~(1 << i);
        Pty *p = &pty[i];
        Char *c = pch(i);
        if ((p->gone && !(ai_hidden >> i & 1)) || ((btl_behind_bg >> p->slot) & 1) != pass) continue;
        if (btl_esp_hide >> p->slot & 1) continue;
        if (btl_esper_hide) continue;
        BP_IN(21);
        Obj *ob = &obj[p->ch];
        const bool mt = (ob->spr & 0x60) == 0x40;
        const u8 *st = btl_ent[i].st;
        BtlChar *b = &btl_chars[p->slot];
        const u16 hp = (st[0] & ST1_ZOMBIE) ? btl_ent[i].max_hp : c->hp;
        u8 pose = 0x07;
        bool run_pose = FALSE;
        bool own_act = acting && act.by_party && act.who == i;
        bool step_out = own_act && phase == 0 && (walk_x | walk_y) && walk_at != 0xffff && phase_t >= walk_at &&
                        phase_t < walk_at + walk_n;
        bool step_back = own_act && phase == 2 && (walk_x | walk_y) && phase_t < back_n;
        bool held = own_act && (phase < 2 || step_back);
        bool self_hit = own_act && phase == 1 && act.target_party && act_hits(&act, i);
        if (self_hit) held = FALSE;
        if (!hp) pose = 0x80;
        else if (p->hit) { pose = 0x0b; p->hit--; }
        else if (own_act && phase == 1 && !self_hit) pose = act.kind == ACT_SPELL || act.kind == ACT_CMDATK ||
                                              ((rage_act || dance_act) && act.kind == ACT_ATTACK) ? 0x10 :
                                              act.kind == ACT_STEAL || act.kind == ACT_TOOLS || act.kind == ACT_THROW || act.kind == ACT_MORPH || act.kind == ACT_REVERT || act.kind == ACT_RUNIC || swd_act ||
                                              act.kind == ACT_FIGHT || act.kind == ACT_CAPTURE || act.kind == ACT_JUMP ||
                                              (act.kind == ACT_ATTACK && act.arg >= ATK_FIRST_BLITZ &&
                                               act.arg < ATK_FIRST_BLITZ + BLITZ_N) ? 0x07 :
                                              0x0c + (phase_t / 4) % 3;
        else if (step_out) pose = 0x06 + (phase_t / 4) % 3;
        else if (step_back) pose = 0x46 + (phase_t / 4) % 3;
        else if (held) pose = 0x07;
        else if (hp * 8 <= btl_ent[i].max_hp) pose = 0x09;
        else if (cur_actor == i) pose = 0x0a;
        else if (FL->st[i] != FS_IDLE && FL->head[i] != 0xff) {
            u8 sp = btl_action_pose(b, ready_action(&FL->cl[FL->head[i]]));
            if (sp) pose = sp;
        }
        if (hp && !p->hit && !held) {
            u8 sa = (st[1] & ST2_SLEEP) ? 0x0a : (st[1] & ST2_CONFUSE) ? 0x25 : (st[3] & ST4_CONTROL) ? 0x09 :
                    (st[0] & ST1_POISON) ? 0x0a : 0;
            if (sa) { u8 sp = btl_action_pose(b, sa); if (sp) pose = sp; }
            if (run_held && !(st[0] & (ST1_DEAD | ST1_PETRIFY | ST1_ZOMBIE)) && !(st[1] & ST2_SLEEP) &&
                !(st[2] & ST3_STOP) && !(st[3] & ST4_MORPH)) {
                u8 sp = btl_action_pose_rate(b, 0x03, 2);
                if (sp) pose = sp;
                run_pose = TRUE;
            }
        }
        if (mt) pose = !hp ? 0x09 : step_back || run_pose ? 0x47 : 0x07;
        if (escaped && hp) {
            p->dx = PTY_RIGHT(i) ? max(p->dx - 3, -120) : min(p->dx + 3, 120);
            pose = mt ? 0x47 : 0x46 + (victory_t / 4) % 3;
        }
        if (p->row_walk) {
            p->row_walk += p->row_walk > 0 ? -1 : 1;
            p->dx = -divs(muls_hw(row_dx(i), p->row_walk), 6);
            pose = 0x06 + (game_frame / 4) % 3;
        }
        u8 bp = btl_char_pose(b);
        if (b->hidden || bp == 0xff) continue;
        if (bp) pose = bp;
        s16 bx = b->pos_x - p->x + b->off_x + b->anim_off_x;
        s16 by = b->pos_y - (p->y + (mt ? RIDER_DY : 8)) + b->off_y + b->jump;
        s16 y = p->y + p->dy + by;
        if ((st[3] & ST4_FLOAT) && !bp && hp && !mt) {
            static const u8 float_dy[8] = { 5, 6, 7, 8, 8, 7, 6, 5 };
            y -= float_dy[(game_frame & 0x38) >> 3];
        }
        bool moving = step_out || step_back || (escaped && hp) || b->mt_anim == 1 || (run_pose && mt);
        if (PTY_RIGHT(i)) pose ^= 0x40;
        BP_OUT(21);
        BP_IN(22);
        s16 px = p->x + p->dx + bx;
        if (hp) {
            u8 cn = btl_ent[i].condemn, k = status_icon(st);
            if (cn) n = draw_condemn_num(n, cn, mt, pose, px, y);
            if (k) n = draw_status_icon(n, k, p->slot, mt, pose, px, y);
        }
        BP_OUT(22);
        BP_IN(23);
        u16 n_ch = n;
        n = obj_put_at(ob, pose, px, y, n, i, (moving ? (game_frame >> 3) & 3 : 0) | (b->vflip ? 0x80 : 0), FALSE);
        if (btl_echo_slot == p->slot) n = draw_echo(n_ch, n);
        BP_OUT(23);
        if (!mt && n < 64) {
            s16 sy = p->y + p->dy + by - b->jump + 16;
            if (sy > 0x97) sy = 0x97;
            VDP_setSpriteFull(n, px, sy, SPRITE_SIZE(2, 1), TILE_ATTR_FULL(PAL0, 0, 0, 0, T_SHADOW), n + 1);
            n++;
        }
    }
listed:
    if (btl_party_hi) for (u16 k = np0; k < n; k++) vdpSpriteCache[k].attribut |= 0x8000;
    if (whole) ;
    else if (pty_kept == every && n - np0 == 3 * npty) {
        memset(pk.sl, 0, sizeof(pk.sl));
        sl_note(pk.sl, &vdpSpriteCache[np0], n - np0);
        if (SPR_LINES) sl_add(act_sl_next, pk.sl);
        pk.all = TRUE;
    }
    else act_rec(np0, n);
    if (pass) break;
    if (npc.ch != 0xff && !btl_chars[npc.slot].hidden) {
        BtlChar *b = &btl_chars[npc.slot];
        u8 bp = btl_char_pose(b);
        if (bp != 0xff) {
            u16 c0 = n;
            n = obj_put_at(&obj[npc.ch], bp ? bp : 0x80 | 0x05, b->pos_x + b->off_x + b->anim_off_x,
                           b->pos_y - 8 + b->off_y + b->jump, n, MAX_PTY, 0, FALSE);
            act_rec(c0, n);
        }
    }
    }
    BP_OUT(19);
#if BTL_PLANE_FX
    if (btl_plane_fx_on()) { plane_hi(hi0, hi1); plane_hi(hs0, hs1); }
#endif
    if (!in_scene && !menu_grid && !btl_curtain_on) n = pst_draw(n);
    memcpy(btl_act_sl, act_sl_next, sizeof(btl_act_sl));
    ent_after = n - nf - n_fx;
    mon_tail = mon_end ? n - mon_end - deep_n : 0;
    if (n == 0) { VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0); n = 1; }
    else VDP_setSpriteLink(n - 1, 0);
    { BP_IN(20); VDP_updateSprites(n, DMA_QUEUE); BP_OUT(20); }
}
