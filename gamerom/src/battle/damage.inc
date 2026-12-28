static void add_num(s16 x, s16 y, u16 v, bool heal)
{
    for (u16 i = 0; i < MAX_NUMS; i++)
        if (!nums[i].t) { nums[i] = (typeof(nums[0])) { x, y, v, NUM_LIFE, heal }; return; }
}

static void mon_extent(u8 i, u8 *w, u8 *h)
{
    static u8 ext_gfx[MAX_MON] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff }, ext_w[MAX_MON], ext_h[MAX_MON];
    if (ext_gfx[i] == mon_gfxi[i] && ext_w[i]) { *w = ext_w[i]; *h = ext_h[i]; return; }
    Mon *m = &mon[i];
    const u8 *t = mon_ix(i);
    u8 ww = 0, hh = 0;
    for (u16 ty = 0; ty < m->size; ty++) {
        u8 rw = 0;
        for (u16 tx = 0; tx < m->size; tx++, t++)
            if (*t) rw = tx + 1;
        if (!rw) break;
        if (rw > ww) ww = rw;
        hh = ty + 1;
    }
    *w = ww ? ww : m->size;
    *h = hh ? hh : m->size;
    ext_gfx[i] = mon_gfxi[i]; ext_w[i] = *w; ext_h[i] = *h;
}

BTL_HOT static void mon_center(u8 i, s16 *x, s16 *y)
{
    Mon *m = &mon[i];
    const u8 *t = mon_ix(i);
    u8 x0 = 0xff, x1 = 0, y0 = 0xff, y1 = 0;
    for (u16 ty = 0; ty < m->size; ty++)
        for (u16 tx = 0; tx < m->size; tx++, t++)
            if (*t) {
                if (tx < x0) x0 = tx;
                if (tx > x1) x1 = tx;
                if (ty < y0) y0 = ty;
                y1 = ty;
            }
    if (x0 == 0xff) { x0 = y0 = 0; x1 = y1 = m->size - 1; }
    if (m->flip ^ m->conf) { u8 w, h; mon_extent(i, &w, &h); u8 f0 = w - 1 - x1; x1 = w - 1 - x0; x0 = f0; }
    *x = m->x * 8 + (x0 + x1 + 1) * 4;
    *y = m->y * 8 + (y0 + y1 + 1) * 4;
}

static u8 mon_side(u8 i)
{
    s16 x, y;
    mon_center(i, &x, &y);
    return x < 128 ? 1 : 2;
}
static bool in_side(const Action *a, u8 i)
{
    return btl_type != 2 || !a->by_party || a->target_party || a->target != 0xff || !a->side || mon_side(i) == a->side;
}

static u8 ff6_cmd(const Action *a)
{
    if (btl_sketch_source) return btl_ai_command(a->kind == ACT_FIGHT ? ATK_BATTLE : a->arg);
    if (a->kind == ACT_ITEM) return 0x01;
    if (a->kind == ACT_TOOLS) return 0x09;
    if (a->kind == ACT_THROW) return 0x08;
    if (a->kind == ACT_STEAL) return 0x05;
    if (a->kind == ACT_SKETCH) return CMD_SKETCH;
    if (a->kind == ACT_CAPTURE) return 0x06;
    if (a->kind == ACT_JUMP) return CMD_JUMP;
    if (a->kind == ACT_POSSESS) return 0x1c;
    if (a->kind == ACT_CMDATK) return a->arg;
    if (a->kind == ACT_LEAP) return 0x11;
    if (a->kind == ACT_MORPH) return 3;
    if (a->kind == ACT_REVERT) return 4;
    if (a->kind == ACT_RUNIC) return 0x0b;
    if (rage_act) return 0x10;
    if (swd_act) return 0x07;
    if (a->kind == ACT_SPELL) return SP_MAGITEK(a->arg) ? 0x1d : 0x02;
    return 0x00;
}

#define ENT_MON(m) (4 + (m))
static bool monster_first(u8 i) { return (mon[i].d->status & 0x02) && !mon[i].hidden; }
static bool mon_up(u8 i) { return mon[i].alive && !mon[i].hidden && !(mon_air >> i & 1) && !(btl_ent[ENT_MON(i)].st[0] & ST1_DEAD); }

static bool tgt_present(bool party, u8 k)
{
    const BtlEnt *b = &btl_ent[party ? k : ENT_MON(k)];
    if (party ? k >= npty || pty[k].gone || (!pch(k)->hp && !(b->st[0] & ST1_ZOMBIE))
              : k >= nmon || !mon[k].alive || mon[k].hidden) return FALSE;
    return !(b->st[0] & (party ? ST1_DEAD : ST1_DEAD | ST1_PETRIFY | ST1_ZOMBIE)) && !(b->st[3] & ST4_HIDE);
}

static bool act_raises(const Action *a)
{
    if (a->kind == ACT_ITEM) return item_prop[a->arg * 30 + 21] & (ST1_DEAD | ST1_PETRIFY | ST1_ZOMBIE);
    return (a->kind == ACT_SPELL || a->kind == ACT_ATTACK) && (magic_prop[a->arg][2] & 0x04);
}

static bool act_both(const Action *a)
{
    if (a->target != 0xff || (!a->by_party && a->side)) return FALSE;
    if (a->kind == ACT_SPELL ? a->arg >= 0xfe || a->arg == SP_SPECIAL : a->kind != ACT_ATTACK) return FALSE;
    return (magic_prop[a->arg][0] & 0x0c) == 0x04;
}

static Action rand_target(Action a);
static u16 action_targets(const Action *a)
{
    u16 m = 0;
    bool keep = act_raises(a);
    if (act_both(a)) {
        for (u16 i = 0; i < npty; i++) if (tgt_present(TRUE, i)) m |= BTL_MASK(i);
        for (u16 i = 0; i < nmon; i++) if (mon_up(i) && tgt_present(FALSE, i) && !mon[i].untargetable) m |= BTL_MASK(ENT_MON(i));
        return m;
    }
    if (a->target_party) {
        for (u16 i = 0; i < npty; i++)
            if (act_hits(a, i) && (tgt_present(TRUE, i) || (keep && !pty[i].gone))) m |= BTL_MASK(i);
    } else
        for (u16 i = 0; i < nmon; i++)
            if (act_hits(a, i) && in_side(a, i) &&
                (a->by_party ? (keep ? mon[i].alive && !mon[i].hidden : mon_up(i) && tgt_present(FALSE, i)) && !mon[i].untargetable
                             : mon[i].alive && !mon[i].hidden))
                m |= BTL_MASK(ENT_MON(i));
    return m;
}

static void cl_clear(u8 e);
static void check_retal(void);
static void terra_magic(u8 who);
static void sync_from_core(void)
{
    for (u16 i = 0; i < npty; i++) {
        Char *c = pch(i);
        if ((jumping >> i & 1) && (btl_ent[i].st[3] & ST4_HIDE) && !btl_ent[i].hp) {
            btl_ent[i].hp = 1;
            btl_ent[i].st[0] &= ~ST1_DEAD;
            jumping |= 0x10 << i;
        }
        c->hp = btl_ent[i].hp;
        c->mp = btl_ent[i].mp;
        const bool down = !c->hp && !pty_zombie(i);
        if (down || !btl_can_act(i)) { pty[i].atb = down ? 0 : pty[i].atb; pty[i].ready = pty[i].queued = FALSE; }
        if (down || (btl_ent[i].st[0] & ST1_PETRIFY) || (btl_ent[i].st[1] & ST2_SLEEP)) cl_clear(i);
    }
    bool turned = FALSE;
    for (u16 m = 0; m < nmon; m++) {
        mon[m].hp = btl_ent[ENT_MON(m)].hp;
        if (mon[m].alive && (btl_ent[ENT_MON(m)].st[0] & ST1_PETRIFY || btl_ent[ENT_MON(m)].st[1] & ST2_SLEEP)) cl_clear(ENT_MON(m));
        bool c = !!(btl_ent[ENT_MON(m)].st[1] & ST2_CONFUSE);
        if (c != mon[m].conf && mon[m].alive && !mon[m].hidden) { draw_monster(m, FALSE); turned = TRUE; }
        mon[m].conf = c;
    }
    if (turned) redraw_living();
}

void btl_char_step(u8 slot, s16 *dx, s16 *dy)
{
    for (u16 i = 0; i < npty; i++) if (pty[i].slot == slot) { *dx = pty[i].dx; *dy = pty[i].dy; return; }
    *dx = *dy = 0;
}

static bool anim_shown;
static void show_result_of(const BtlResult *r)
{
    for (u16 t = 0; t < BTL_N; t++) {
        bool party = t < 4;
        if (party ? t >= npty : t - 4 >= nmon) continue;
        if (party && (jumping >> t & 1) && (btl_ent[t].st[3] & ST4_HIDE)) continue;
        u16 tk = r->taken[t], hl = r->healed[t];
        s16 x, y;
        if (party) { x = pty[t].x + 4; y = pty[t].y + 8; } else mon_center(t - 4, &x, &y);
        if (r->miss & BTL_MASK(t)) add_num(x, y, NUM_MISS, FALSE);
        if (tk != BTL_NONE) { add_num(x, y, tk, FALSE); if (party && tk && !anim_shown) pty[t].hit = 16; }
        if (hl != BTL_NONE) add_num(x, y - (tk != BTL_NONE ? 12 : 0), hl, TRUE);
    }
    sync_from_core();
}

static bool desp_act;
static bool act_free;
static bool mon_short_mp(const Action *a)
{
    if (a->by_party || act_free) return FALSE;
    u8 id;
    if (a->kind == ACT_ATTACK && a->arg < ATK_BATTLE) id = a->arg;
    else if (a->kind == ACT_SPELL && a->arg != SP_SPECIAL) id = a->arg;
    else return FALSE;
    return btl_ent[ENT_MON(a->who)].mp < magic_prop[id][5];
}
static bool runic_takes(const Action *a)
{
    u8 id;
    if (a->kind == ACT_SPELL && a->arg != SP_SPECIAL && a->arg != 0xff && a->arg != 0xfe) id = a->arg;
    else if (a->kind == ACT_ATTACK && a->arg < ATK_BATTLE) id = a->arg;
    else return FALSE;
    return (magic_prop[id][3] & 0x08) && btl_runic_holders();
}
static s16 row_dx(u16 i);
static void row_walk(u8 i)
{
    Pty *p = &pty[i];
    bool back = btl_ent[i].aa1 & 0x20;
    p->x += back ? row_dx(i) : -row_dx(i);
    btl_chars[p->slot].pos_x = p->x;
    p->row_walk = back ? 6 : -6;
}
COLD_OS static void apply_action(void)
{
    Action *a = &act;
    u8 who = a->by_party ? a->who : ENT_MON(a->who), cmd, id;
    switch (a->kind) {
    case ACT_FIGHT: cmd = CMD_FIGHT; id = ATK_BATTLE; break;
    case ACT_STEAL: cmd = CMD_STEAL; id = 0; break;
    case ACT_SKETCH: cmd = CMD_SKETCH; id = 0; break;
    case ACT_CAPTURE: cmd = CMD_CAPTURE; id = ATK_BATTLE; break;
    case ACT_POSSESS: cmd = CMD_POSSESS; id = 0; break;
    case ACT_JUMP:
        cmd = CMD_JUMP; id = ATK_BATTLE;
        btl_jump_left = btl_jump_spear = 0;
        if (!a->by_party) break;
        btl_jump_left = a->arg & 3;
        btl_jump_spear = (u8)(pch(a->who)->weapon - 0x1d) < 0x25 - 0x1d || (u8)(pch(a->who)->shield - 0x1d) < 0x25 - 0x1d;
        break;
    case ACT_MORPH: case ACT_REVERT:
    {
        bool was = btl_ent[who].st[3] & ST4_MORPH;
        btl_self_status(who, 27, a->kind == ACT_MORPH);
        bool now = btl_ent[who].st[3] & ST4_MORPH;
        if (was == now) return;
        if (!act_counter) pty[who].atb = ATB_FULL;
        if (now && morph_who == 0xff) {
            morph_who = who;
            morph_time = 0xffff;
            morph_rate = min((morph_counter ? divu_hw(0xffff, morph_counter) : 0xffff) >> 3, 0x7ff) + 1;
        } else if (!(btl_ent[who].st[3] & ST4_MORPH)) {
            save_morph();
            if (menu_open && cur_actor == who && menu_state == MS_CMD)
                for (u16 k = 0; k < menu_n; k++) if (menu_kind[k] == ACT_REVERT) {
                    menu_kind[k] = ACT_MORPH;
                    if (morph_counter <= 15) menu_off |= 1 << k;
                    draw_menu();
                    break;
                }
        }
        return;
    }
    case ACT_RUNIC: btl_attack(who, CMD_RUNIC, 0, 0); return;
    case ACT_ITEM: cmd = CMD_ITEM; id = a->arg; break;
    case ACT_TOOLS: cmd = CMD_TOOLS; id = a->arg; break;
    case ACT_THROW: cmd = CMD_THROW; id = a->arg; break;
    case ACT_CMDATK: cmd = a->arg; id = cmd_atk(a->arg)->atk; break;
    case ACT_ATTACK: id = a->arg; cmd = swd_act ? CMD_BUSHIDO : id >= ATK_BATTLE ? CMD_FIGHT : CMD_MAGIC; break;
    default:
        if (a->arg == SP_SPECIAL) { cmd = CMD_FIGHT; id = ATK_SPECIAL; }
        else { id = a->arg; cmd = a->by_party && SP_MAGITEK(a->arg) ? CMD_MAGITEK :
                                  a->by_party && id >= ATK_FIRST_LORE && id < ATK_FIRST_LORE + 24 ? BATTLE_CMD_LORE : CMD_MAGIC; }
    }
    if (btl_sketch_source) cmd = btl_ai_command(id);
    if (rage_act) cmd = BATTLE_CMD_RAGE;
    u16 targets = action_targets(a);
    btl_back_mask = 0;
    if (!a->by_party && btl_type == 2)
        for (u16 i = 0; i < npty; i++)
            if ((targets & BTL_MASK(i)) && (mon_side(a->who) == 1) == PTY_RIGHT(i)) btl_back_mask |= BTL_MASK(i);
    if (a->by_party && btl_type == 3)
        for (u16 m = 0; m < nmon; m++) {
            s16 mx, my;
            mon_center(m, &mx, &my);
            bool m_right = (mon[m].flip ^ mon[m].conf) & 1, from_left = pty[a->who].x < mx;
            if ((targets & BTL_MASK(ENT_MON(m))) && from_left == m_right) btl_back_mask |= BTL_MASK(ENT_MON(m));
        }
    if (a->by_party && cmd == CMD_MAGIC && !desp_act && !btl_sketch_source) terra_magic(a->who);
    if (a->by_party)
        for (u16 t = 0; t < nmon; t++)
            if (targets & BTL_MASK(ENT_MON(t))) {
                mon[t].retal_from = a->who;
                mon[t].retal_cmd = ff6_cmd(a);
                mon[t].retal_elem = cmd == CMD_ITEM ? 0 : cmd == CMD_TOOLS || cmd == CMD_THROW ? item_prop[id * 30 + 15] : magic_prop[id][1];
            }
    for (u16 t = 0; t < npty; t++)
        if (pty[t].ai_retal && (targets & BTL_MASK(t))) pty[t].retal_from = a->by_party ? a->who : 0x80 | a->who;
    btl_free_cast = act_free;
    btl_targetable = 0;
    for (u16 i = 0; i < npty; i++) if (tgt_present(TRUE, i)) btl_targetable |= BTL_MASK(i);
    for (u16 m = 0; m < nmon; m++) if (tgt_present(FALSE, m) && !mon[m].untargetable) btl_targetable |= BTL_MASK(ENT_MON(m));
    if (a->kind == ACT_SKETCH)
        for (u16 m = 0; m < nmon; m++) if (targets & BTL_MASK(ENT_MON(m))) btl_sketch_id = mon[m].d->id;
    btl_counter = act_counter && !((a->kind == ACT_FIGHT || a->kind == ACT_CAPTURE || a->kind == ACT_JUMP) && (a->arg & 0x80));
    btl_attack(who, cmd, id, targets);
    if ((a->kind == ACT_ATTACK || a->kind == ACT_SPELL) && id != 0xff && magic_prop[id][9] == 0x2b)
        for (u16 i = 0; i < npty; i++) if (btl_res.hit & BTL_MASK(i)) row_walk(i);
    if (btl_weapon_own) {
        Action w = rand_target((Action) { a->by_party, a->who, ACT_ATTACK, btl_weapon_spell, FALSE, 0xff, 0 });
        if (!action_targets(&w)) { btl_weapon_spell = 0xff; btl_weapon_own = FALSE; }
    }
    btl_back_mask = 0;
}
#define offsetof(t, f) __builtin_offsetof(t, f)
extern u8 btl_zbe;
#define OFS(f) offsetof(BtlEnt, f)
const u32 dbg_case_layout[] __attribute__((used)) = {
    (u32)&btl_ent[0], sizeof(BtlEnt), (u32)&btl_res, (u32)&btl_zbe,
    offsetof(BtlResult, targets), offsetof(BtlResult, hit), offsetof(BtlResult, miss), offsetof(BtlResult, taken),
    offsetof(BtlResult, healed), offsetof(BtlResult, crit),
    OFS(present), OFS(aa1), OFS(level), OFS(speed), OFS(vigor), OFS(stamina), OFS(mag), OFS(evade), OFS(mevade),
    OFS(atk), OFS(atk) + 1, OFS(hit), OFS(hit) + 1, OFS(elem), OFS(elem) + 1, OFS(wflags), OFS(wflags) + 1,
    OFS(wspecial), OFS(wspecial) + 1, OFS(def), OFS(mdef), OFS(absorb), OFS(nul), OFS(weak), OFS(half),
    OFS(hp), OFS(mp), OFS(max_hp), OFS(max_mp), OFS(relic1), OFS(relic3), OFS(relic4), OFS(relic5),
    OFS(st), OFS(st) + 1, OFS(st) + 2, OFS(st) + 3, OFS(immune), OFS(immune) + 1, OFS(immune) + 2, OFS(immune) + 3,
    OFS(mflags), OFS(mstatus), OFS(set), OFS(set) + 1, OFS(set) + 2, OFS(set) + 3, OFS(clr), OFS(clr) + 1, OFS(clr) + 2,
    OFS(clr) + 3, OFS(prev_attacker), OFS(retal_flags),
};
#undef OFS
static bool mon_cant_escape(void)
{
    for (u16 i = 0; i < nmon; i++) if (mon[i].alive && !mon[i].hidden && (mon[i].d->status & 0x08)) return TRUE;
    return FALSE;
}

static bool anim_live;
static u16 attack_anim_id(const Action *a)
{
    if (a->kind == ACT_ATTACK) return a->arg;
    if (a->kind == ACT_SPELL && a->arg != SP_SPECIAL) return a->arg;
    if (a->kind == ACT_ITEM && a->arg < 0xe6) return item_prop[a->arg * 30 + 18] & 0x3f;
    return 0xffff;
}
static u8 ent_anim_bit(u8 e) { return e < 4 ? pty[e].slot : 4 + (e - 4); }
static void show_result_of(const BtlResult *r);
static __attribute__((noinline)) void show_reflect(const Action *a)
{
    if (!btl_refl.targets) return;
    u16 id = attack_anim_id(a), missed = 0;
    for (u16 t = 0; t < BTL_N; t++) if (btl_refl.miss & BTL_MASK(t)) missed |= 1 << ent_anim_bit(t);
    if (id != 0xffff)
        for (u16 r = 0; r < BTL_N; r++) {
            u8 t = btl_refl_to[r];
            if (t == 0xff) continue;
            anim_live = TRUE;
            btl_play_attack(id, r < 4 ? pty[r].slot : 0x84 + (r - 4), 1 << ent_anim_bit(t), missed, 0);
            anim_live = FALSE;
        }
    show_result_of(&btl_refl);
}

static void show_action(void)
{
    if (btl_res.no_mp) show_msg(0x28, 0, 0);
    if (btl_res.escape) {
        if (!mon_cant_escape()) item_escape = TRUE;
        else show_msg(btl_res.escape == 1 ? 9 : 10, 0, 0);
    }
    for (u16 k = 0; k < nmon; k++)
        if (btl_res.left & BTL_MASK(ENT_MON(k)) && mon[k].alive && !mon[k].hidden) {
            mon[k].hidden = TRUE;
            if (mon_shown >> k & 1) mon_leaving |= 1 << k;
            else draw_monster(k, FALSE);
        }
    if (act.kind == ACT_POSSESS && btl_res.hit) {
        possessed |= 1 << act.who;
        pty[act.who].gone = TRUE;
        char_left |= 1 << act.who;
        refresh_window();
    }
    if (btl_wpn.nix) {
        Char *c = pch(act.who);
        if (btl_wpn.nix == 1) c->weapon = 0xff; else c->shield = 0xff;
        btl_wpn.nix = 0;
        btl_core_reequip(act.who, c);
    }
    if (act.kind == ACT_STEAL || ((act.by_party || act.kind == ACT_CAPTURE) && btl_res.steal_msg)) {
        if (btl_res.steal_msg == 4) {
            u16 n = min(gil, (u32)(btl_ent[ENT_MON(act.who)].level * 20));
            gil -= n;
            mon_took[act.who] += n;
            show_msg(n ? 0x3f : 1, 0, n);
        }
        else if (btl_res.steal_msg == 1) { add_item(btl_res.stolen); show_msg(3, btl_res.stolen, 0); }
        else show_msg(btl_res.steal_msg == 3 ? 1 : 2, 0, 0);
    }
    if (btl_res.msg != 0xff) show_msg(btl_res.msg, 0, 0);
    show_result_of(&btl_res);
    if (btl_res.scan) show_scan(btl_res.scan - 1);
}
