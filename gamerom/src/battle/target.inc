static u8 tgt_flags;
static bool tgt_moved;
static bool target_all;

static bool mon_ok(u8 i) { return i < nmon && mon[i].alive && !mon[i].hidden && !(mon_air >> i & 1) && !mon[i].untargetable; }
static void mon_hand(u8 i, s16 *x, s16 *y)
{
    u8 w, h;
    mon_extent(i, &w, &h);
    *x = mon[i].hand_r ? (mon[i].x + w) * 8 - 8 : mon[i].x * 8 - 8;
    *y = mon[i].y * 8 + h * 4;
}

static s16 mon_rightmost(void)
{
    s16 best = -1, bx = 0;
    for (u16 i = 0; i < nmon; i++) {
        if (!mon_ok(i)) continue;
        u8 w, h;
        mon_extent(i, &w, &h);
        s16 r = mon[i].x + w;
        if (btl_type == 2 && mon_side(i) == 1) r += 256;
        else if (btl_type) r = -mon[i].x;
        if (best < 0 || r > bx) { best = i; bx = r; }
    }
    return best;
}

COLD_OS static s16 mon_near(u8 dir)
{
    s16 x0, y0, best = -1;
    u16 bd = 0xffff;
    mon_hand(target_sel, &x0, &y0);
    for (u16 i = 0; i < nmon; i++) {
        if (!mon_ok(i) || (btl_type == 2 && mon_side(i) != mon_side(target_sel))) continue;
        s16 x, y;
        mon_hand(i, &x, &y);
        s16 dx = (x >> 3) - (x0 >> 3), dy = (y >> 3) - (y0 >> 3);
        s16 along = dir == 0 ? -dy : dir == 1 ? dy : dir == 2 ? -dx : dx, across = dir < 2 ? dx : dy;
        if (along <= 0 || abs(across) > along) continue;
        u16 d = dx * dx + dy * dy;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static bool pty_ok(u8 i) { return i < npty && !pty[i].gone && !(jumping >> i & 1); }

COLD_OS static void target_init(u8 flags)
{
    tgt_flags = flags;
    tgt_moved = FALSE;
    target_all = FALSE;
    target_lock = flags & TG_ONE_SIDE;
    s16 m = mon_rightmost();
    target_party = !(flags & TG_ENEMY) || m < 0 || flags == TG_ONE_SIDE;
    target_sel = target_party ? cur_actor : m;
    if ((flags & TG_ENEMY) && m < 0 && flags != TG_ONE_SIDE && enemy_chars)
        for (u16 k = 0; k < npty; k++) if ((enemy_chars >> k & 1) && pty_alive(k)) { target_sel = k; break; }
    if (flags != TG_ONE_SIDE && (flags & TG_INIT)) target_all = TRUE;
}

static void target_take(void)
{
    pending.target_party = target_party;
    pending.target = target_all ? 0xff : target_sel;
    pending.side = target_all && !target_party && btl_type == 2 ? mon_side(target_sel) : 0;
}

static void cursor_at(bool party, u8 i, s16 *x, s16 *y)
{
    if (party) { *x = PTY_CUR_R(i) ? pty[i].x + 18 : pty[i].x - 18; *y = pty[i].y + 4; }
    else mon_hand(i, x, y);
}

COLD_OS static void target_move_groups(u8 dir)
{
    s16 to = target_party ? -1 : mon_near(dir), g, d = dir == 2 ? -1 : 1;
    bool party = target_party;
    g = !party ? (btl_type == 2 && mon_side(target_sel) == 1 ? 0 : 2) : btl_type == 3 && pty[target_sel].slot < 2 ? 3 : 1;
    while (to < 0 && (g += d) >= 0 && g < 4) {
        party = g & 1;
        if (target_lock && party != target_party) continue;
        if (party) {
            for (u16 i = 0; i < npty && to < 0; i++)
                if (pty_ok(i) && (btl_type == 3 && pty[i].slot < 2 ? 3 : 1) == g) to = i;
        } else {
            s16 bx = 0;
            for (u16 i = 0; i < nmon; i++) {
                if (!mon_ok(i) || (btl_type == 2 && mon_side(i) == 1 ? 0 : 2) != g) continue;
                u8 w, h;
                mon_extent(i, &w, &h);
                s16 r = d < 0 ? mon[i].x + w : -mon[i].x;
                if (to < 0 || r > bx) { to = i; bx = r; }
            }
        }
    }
    if (to < 0) return;
    target_party = party;
    target_sel = to;
    target_all = FALSE;
}

COLD_OS static void target_move(u8 dir)
{
    if (btl_type >= 2 && dir >= 2) { target_move_groups(dir); return; }
    s16 to = -1;
    bool party = target_party;
    if (party && dir < 2) {
        for (u16 k = 0; k < npty && to < 0; k++) {
            u16 i = (target_sel < npty ? target_sel : 0) + (dir ? k + 1 : npty - k - 1);
            if (i >= npty) i -= npty;
            if (pty_ok(i)) to = i;
        }
    } else if (party) {
        if (dir == (BACK ? 3 : 2) && !target_lock) { to = mon_rightmost(); if (to >= 0) party = FALSE; }
    } else {
        to = mon_near(dir);
        if (to < 0 && btl_type < 2 && dir == (BACK ? 2 : 3) && !target_lock)
            for (u16 i = 0; i < npty && to < 0; i++) if (pty_ok(i)) { to = i; party = TRUE; }
    }
    if (to < 0) return;
    target_party = party;
    target_sel = to;
    target_all = FALSE;
}

static bool item_target(u8 kind, u8 id);
static bool menu_update(u16 pressed);
static void pass_turn(bool back);

static bool can_run_now(void);
static u32 aps_sum;
static u16 aps_t;
static DBG_CODE bool ap_stalled(void)
{
    u32 sum = 0;
    for (u16 k = 0; k < nmon; k++) if (mon[k].alive && !mon[k].hidden) sum += mon[k].hp;
    if (sum < aps_sum || !aps_sum) aps_t = 0;
    else if (aps_t < 0xffff) aps_t++;
    aps_sum = sum;
    return aps_t > 600;
}
static u16 aph_t[MAX_PTY], aph_hp[MAX_PTY];
static bool aph_busy(u16 k)
{
    return aph_t[k] && (u16)(game_frame - aph_t[k]) < 600 && btl_ent[k].hp == aph_hp[k];
}
static s8 aph_mark(s8 r)
{
    if (r > 0 && pending.target_party && pending.target < MAX_PTY) {
        aph_t[pending.target] = game_frame | 1;
        aph_hp[pending.target] = btl_ent[pending.target].hp;
    }
    return r;
}
static u8 held(u8 id)
{
    for (u16 k = 0; k < 256; k++)
        if (items[k] == id && item_qty[k] && (id >= 0xa3 && id <= 0xaa ? TRUE : item_usable(k))) return k;
    return 0xff;
}
static bool mon_confused(u8 k) { return (btl_ent[ENT_MON(k)].st[1] & ST2_CONFUSE) != 0; }
static s8 spell_score(u8 sp, u8 k)
{
    u8 e = sp_element(sp);
    const MonsterDef *d = mon[k].d;
    if (e & (d->absorb | d->nul)) return -1;
    return (e & d->weak) ? 2 : 1;
}
static u16 est_def(u32 d, u8 def) { d = d * (255 - def) / 256 + 1; return d > 9999 ? 9999 : d; }
static DBG_CODE u16 est_fight(u8 i, u8 k)
{
    const BtlEnt *e = &btl_ent[i];
    u32 p = e->atk[0] ? e->atk[0] : e->atk[1], s = p + e->vigor * 2;
    u32 d = (u32)(u16)(s * e->level) * e->level >> 8;
    d = ((p * 2 + d) >> 1) + d;
    if (e->aa1 & 0x20) d >>= 1;
    return est_def(d, btl_ent[ENT_MON(k)].def);
}
static DBG_CODE u8 ap_attack_spell(u8 i, u8 k, u16 *est)
{
    u8 list[54], n = spells_known(pch(i), list), best = 0xff, keep = 0;
    for (u16 j = 0; j < n; j++)
        if (sp_heal(list[j]) && (!keep || sp_mp(list[j]) < keep)) keep = sp_mp(list[j]);
    const BtlEnt *e = &btl_ent[i];
    *est = 0;
    for (u16 j = 0; j < n; j++) {
        u8 sp = list[j];
        if (sp >= 0x18 || sp_heal(sp) || !sp_power(sp) || spell_off(i, sp)) continue;
        if (sp == 0x0c || sp == 0x0d || sp == 0x10 || sp == 0x11 || sp == 0x12 || sp == 0x15 || sp == 0x17) continue;
        if (keep && pch(i)->mp < sp_mp(sp) + keep) continue;
        s8 sc = spell_score(sp, k);
        if (sc < 0) continue;
        u32 d = sp_power(sp) * 4 + ((u32)e->mag * sp_power(sp) * e->level >> 5);
        u16 v = est_def(d * sc, btl_ent[ENT_MON(k)].mdef);
        if (v > *est) *est = v, best = sp;
    }
    return best;
}
static DBG_CODE bool ap_flee(void)
{
    u16 down = 0, n = 0;
    u32 hp = 0, max = 0;
    for (u16 k = 0; k < npty; k++) {
        if (pty[k].gone) continue;
        n++;
        if (!pty_hp(k)) { down++; continue; }
        hp += btl_ent[k].hp;
        max += btl_ent[k].max_hp;
    }
    if (!n) return FALSE;
    if (down * 2 >= n && (held(0xf0) == 0xff || down == n - 1)) return TRUE;
    return hp * 4 < max && held(0xe8) == 0xff && held(0xe9) == 0xff && held(0xea) == 0xff;
}

#define PLAN_N 24
volatile u8 dbg_plan[1 + 4 * PLAN_N] DBG_RAM;
volatile u16 dbg_form_id DBG_RAM;
static u8 plan_i[NUM_CHARS];
enum { PL_FIGHT = 1, PL_MAGIC, PL_ITEM, PL_TOOLS, PL_STEAL, PL_BLITZ, PL_MAGITEK, PL_DEF, PL_SKIP, PL_DANCE, PL_AUTO,
       PL_UNEQUIP, PL_HEALTH, PL_SWDTECH, PL_RUNIC, PL_LORE, PL_SKETCH, PL_MORPH, PL_RAGE, PL_LEAP, PL_MUG, PL_THROW };
static DBG_CODE bool plan_has(u8 i)
{
    if (DBGV(battle_autoplay) < 2 || DBGV(battle_autoplay) > 3) return FALSE;
    u8 c = pch(i) - chars;
    for (u16 j = 0; j < PLAN_N && DBGV(dbg_plan[1 + 4 * j]) != 0xff; j++)
        if (DBGV(dbg_plan[1 + 4 * j]) == c || DBGV(dbg_plan[1 + 4 * j]) == 0xfe) return TRUE;
    return FALSE;
}
static DBG_CODE const volatile u8 *plan_step(u8 c)
{
    const volatile u8 *p = dbg_plan + 1;
    u16 n = 0, at = 0;
    for (u16 w = 0; w < 2 && !n; w++)
        for (u16 j = 0; j < PLAN_N && p[4 * j] != 0xff; j++)
            if (p[4 * j] == (w ? 0xfe : c)) { if (n <= plan_i[c]) at = j; n++; }
    return n ? p + 4 * at : NULL;
}
static bool menu_ready(u8 i);
COLD_OS static DBG_CODE s8 plan_choose(void)
{
    if (DBGV(battle_autoplay) < 2 || DBGV(battle_autoplay) > 3) return 0;
    u8 i = cur_actor, c = pch(i) - chars;
    const volatile u8 *s = plan_step(c);
    if (!s) return 0;
    u8 cmd = s[1], arg = s[2], t = s[3];
    if (cmd == PL_SKIP) {
        bool other = FALSE;
        for (u16 k = 0; k < npty && !other; k++) {
            if (k == i || !menu_ready(k)) continue;
            const volatile u8 *o = plan_step(pch(k) - chars);
            if (!o || o[1] != PL_SKIP) other = TRUE;
        }
        if (!other) return -3;
        if (plan_i[c] < 255) plan_i[c]++;
        return -2;
    }
    if (cmd == PL_AUTO) { if (plan_i[c] < 255) plan_i[c]++; return 0; }
    Action a = { TRUE, i, ACT_FIGHT, 0, FALSE, 0, 0 };
    switch (cmd) {
    case PL_FIGHT: case PL_STEAL: a.kind = cmd == PL_STEAL ? ACT_STEAL : !magitek(i) && dragoon_boots(pch(i)) ? ACT_JUMP : ACT_FIGHT; break;
    case PL_MAGIC: case PL_MAGITEK: a.kind = ACT_SPELL; a.arg = spell_by_id(arg); if (a.arg == 0xff) return 0; break;
    case PL_ITEM: case PL_TOOLS:
        a.kind = cmd == PL_ITEM ? ACT_ITEM : ACT_TOOLS; a.arg = arg;
        if (held(arg) == 0xff) return 0;
        break;
    case PL_BLITZ: a.kind = ACT_BLITZ; a.arg = blitz_known(pch(i)) >> arg & 1 ? arg : 0; a.target = 0xff; break;
    case PL_SWDTECH: a.kind = ACT_SWDTECH; a.arg = min(arg, max(1, swd_count(i)) - 1); break;
    case PL_DEF: a.kind = ACT_DEF; break;
    case PL_DANCE: a.kind = ACT_DANCE; a.arg = arg; break;
    case PL_RUNIC: a.kind = ACT_RUNIC; break;
    case PL_SKETCH: a.kind = ACT_SKETCH; break;
    case PL_MORPH: a.kind = ACT_MORPH; break;
    case PL_LEAP: a.kind = ACT_LEAP; break;
    case PL_MUG: a.kind = ACT_CAPTURE; break;
    case PL_RAGE: a.kind = ACT_RAGE; a.arg = arg; break;
    case PL_THROW: a.kind = ACT_THROW; a.arg = arg; if (held(arg) == 0xff) return 0; break;
    case PL_LORE: {
        u8 list[24], n = lores_known(list), k = 0;
        while (k < n && list[k] != arg) k++;
        if (k == n) return 0;
        a.kind = ACT_SPELL; a.arg = arg;
        break;
    }
    case PL_HEALTH: a.kind = ACT_CMDATK; a.arg = arg ? arg : 0x1a; if (!cmd_atk(a.arg)) return 0; break;
    case PL_UNEQUIP: {
        if (plan_i[c] < 255) plan_i[c]++;
        const Char *ch = pch(i);
        if (!((arg & 1 && ch->weapon != 0xff) || (arg & 2 && ch->shield != 0xff))) return plan_choose();
        pending = (Action) { TRUE, i, ACT_UNEQUIP, arg, FALSE, 0, 0 };
        return 1;
    }
    default: return 0;
    }
    bool on = a.kind == ACT_DEF && !magitek(i);
    for (u16 k = 0; k < menu_n; k++)
        if (!(menu_off >> k & 1) && menu_kind[k] == a.kind &&
            (a.kind != ACT_SPELL || menu_arg[k] == (cmd == PL_MAGITEK ? 0xff : cmd == PL_LORE ? SP_LORE_LIST : 0xfe)) &&
            (a.kind != ACT_CMDATK || menu_arg[k] == a.arg)) on = TRUE;
    if (!on) return 0;
    if (a.kind != ACT_BLITZ && a.kind != ACT_DEF && a.kind != ACT_DANCE) {
        if (t == 0xfe || t == 0xfd) { a.target_party = t == 0xfd; a.target = 0xff; }
        else if (t == 0xfc || ((t & 0x80) && t != 0xff)) {
            u8 low = 0xff;
            if (t != 0xfc && (t & 0x7f) < npty && pty_hp(t & 0x7f)) low = t & 0x7f;
            for (u16 k = 0; k < npty && low == 0xff; k++)
                if (pty_hp(k) && (low == 0xff || btl_ent[k].hp * (u32)btl_ent[low].max_hp < btl_ent[low].hp * (u32)btl_ent[k].max_hp)) low = k;
            a.target_party = TRUE; a.target = low == 0xff ? 0 : low;
        } else if (t < nmon && mon_ok(t) && mon[t].hp) a.target = t;
        else if (t < nmon && mon[t].alive && mon[t].hp) return -1;
        else {
            bool heal = (a.kind == ACT_SPELL && sp_heal(a.arg)) || a.kind == ACT_ITEM;
            first_target(heal);
            a.target_party = target_party; a.target = target_sel;
        }
    }
    if (a.kind == ACT_SPELL && !a.target_party)
        for (u16 k = 0; k < nmon; k++)
            if ((a.target == 0xff || a.target == k) && mon_ok(k) && mon[k].hp && spell_score(a.arg, k) < 0) return 0;
    if (plan_i[c] < 255) plan_i[c]++;
    pending = a;
    return 1;
}

COLD_OS static DBG_CODE s8 autoplay_human(void)
{
    u8 i = cur_actor;
    for (u16 k = 0; k < menu_n; k++)
        if (menu_kind[k] == ACT_DANCE && known_dances && !(menu_off >> k & 1) && !plan_has(i)) return 0;
    bool items_cmd = FALSE, tools_cmd = FALSE, magic_cmd = FALSE;
    for (u16 k = 0; k < menu_n; k++) {
        if (menu_off >> k & 1) continue;
        if (menu_kind[k] == ACT_ITEM) items_cmd = TRUE;
        if (menu_kind[k] == ACT_TOOLS) tools_cmd = TRUE;
        if (menu_kind[k] == ACT_SPELL && menu_arg[k] == 0xfe) magic_cmd = TRUE;
    }
    if (!can_run_now() && plan_has(i) && plan_step(pch(i) - chars)[1] != PL_RUNIC) {
        s8 pl = aph_mark(plan_choose());
        if (pl) return pl;
    }
    for (u16 k = 0; k < npty && items_cmd; k++)
        if (!pty[k].gone && !pch(k)->hp && held(0xf0) != 0xff && !aph_busy(k)) {
            pending = (Action) { TRUE, i, ACT_ITEM, 0xf0, TRUE, k, 0 };
            return aph_mark(1);
        }
    for (u16 k = 0; k < npty && items_cmd; k++)
        if (pty_hp(k) && (btl_ent[k].st[0] & ST1_PETRIFY) && !aph_busy(k))
            for (u16 j = 0; j < 2; j++)
                if (held(0xf4 + j) != 0xff) { pending = (Action) { TRUE, i, ACT_ITEM, 0xf4 + j, TRUE, k, 0 }; return aph_mark(1); }
    for (u16 k = 0; k < npty && items_cmd; k++)
        if (pty_hp(k) && !aph_busy(k)) {
            u8 it = (btl_ent[k].st[0] & ST1_POISON) && held(0xf2) != 0xff ? 0xf2
                  : (btl_ent[k].st[0] & ST1_BLIND) && held(0xf3) != 0xff ? 0xf3 : 0;
            if (it) { pending = (Action) { TRUE, i, ACT_ITEM, it, TRUE, k, 0 }; return aph_mark(1); }
        }
    u8 low = 0xff;
    for (u16 k = 0; k < npty; k++)
        if (pty_hp(k) && btl_ent[k].hp * 3 < btl_ent[k].max_hp && !aph_busy(k) &&
            (low == 0xff || btl_ent[k].hp * (u32)btl_ent[low].max_hp < btl_ent[low].hp * (u32)btl_ent[k].max_hp)) low = k;
    if (low != 0xff && magitek(i) && !plan_has(i)) return 0;
    if (low != 0xff) {
        if (magic_cmd) {
            u8 list[54], n = spells_known(pch(i), list);
            for (u16 j = 0; j < n; j++)
                if (sp_heal(list[j]) && !spell_off(i, list[j])) {
                    pending = (Action) { TRUE, i, ACT_SPELL, list[j], TRUE, low, 0 };
                    return aph_mark(1);
                }
        }
        u16 need = btl_ent[low].max_hp - btl_ent[low].hp;
        static const u8 heal[3] = { 0xe8, 0xe9, 0xea };
        static const u16 amt[3] = { 50, 300, 9999 };
        for (u16 j = 0; j < 3 && items_cmd; j++)
            if ((need <= amt[j] || j == 2) && held(heal[j]) != 0xff) {
                pending = (Action) { TRUE, i, ACT_ITEM, heal[j], TRUE, low, 0 };
                return aph_mark(1);
            }
        for (u16 j = 0; j < 3 && items_cmd; j++)
            if (held(heal[j]) != 0xff) { pending = (Action) { TRUE, i, ACT_ITEM, heal[j], TRUE, low, 0 }; return aph_mark(1); }
    }
    s8 pl = aph_mark(plan_choose());
    if (pl) return pl;
    u8 nm = 0, weak = 0xff, big = 0xff, unconf = 0, fallen = 0;
    u16 other_max = 0;
    for (u16 k = 0; k < nmon; k++) {
        if (!mon_ok(k) || !mon[k].hp || mon[k].d->hp >= 30000) { if (k < form->n && !mon[k].alive) fallen++; continue; }
        nm++;
        if (!mon_confused(k)) { unconf++; if (weak == 0xff || mon[k].hp < mon[weak].hp) weak = k; }
        if (big == 0xff || mon[k].d->hp > mon[big].d->hp) big = k;
    }
    if (!nm) return 0;
    for (u16 k = 0; k < nmon; k++)
        if (k != big && mon_ok(k) && mon[k].hp && mon[k].d->hp < 30000) other_max = max(other_max, mon[k].d->hp);
    u8 tgt = weak;
    if (big != 0xff && !mon_confused(big) && mon[big].d->hp >= 3 * other_max && fallen) tgt = big;
    if (magitek(i)) {
        if (tgt == 0xff) return -1;
        bool bio = nm >= 3 && pch(i)->actor == 0;
        for (u16 k = 0; k < nmon; k++) if (mon_ok(k) && mon[k].hp && spell_score(SP_BIO_BLAST, k) < 0) bio = FALSE;
        u8 b = SP_BOLT_BEAM;
        static const u8 beams[3] = { SP_BOLT_BEAM, SP_FIRE_BEAM, SP_ICE_BEAM };
        for (u16 j = 0; j < 3; j++) if (spell_score(beams[j], tgt) > spell_score(b, tgt)) b = beams[j];
        pending = bio ? (Action) { TRUE, i, ACT_SPELL, SP_BIO_BLAST, FALSE, 0xff, 0 } : (Action) { TRUE, i, ACT_SPELL, b, FALSE, tgt, 0 };
        return 1;
    }
    {
        u8 fin = 0xff, fin_sp = 0xff, fin_mp = 0xff;
        for (u16 k = 0; k < nmon; k++) {
            if (!mon_ok(k) || !mon[k].hp || mon[k].d->hp >= 30000 || mon_confused(k)) continue;
            if ((u32)est_fight(i, k) * 224 / 256 >= mon[k].hp) { fin = k; fin_sp = 0xff; fin_mp = 0; break; }
            if (!magic_cmd) continue;
            u8 list[54], n = spells_known(pch(i), list);
            for (u16 j = 0; j < n; j++) {
                u8 sp = list[j];
                if (sp >= 0x18 || sp_heal(sp) || !sp_power(sp) || spell_off(i, sp) || sp_mp(sp) >= fin_mp) continue;
                if (sp == 0x0c || sp == 0x0d || sp == 0x10 || sp == 0x11 || sp == 0x12 || sp == 0x15 || sp == 0x17) continue;
                s8 sc = spell_score(sp, k);
                if (sc < 0) continue;
                u32 d = sp_power(sp) * 4 + ((u32)btl_ent[i].mag * sp_power(sp) * btl_ent[i].level >> 5);
                if ((u32)est_def(d * sc, btl_ent[ENT_MON(k)].mdef) * 224 / 256 >= mon[k].hp) fin = k, fin_sp = sp, fin_mp = sp_mp(sp);
            }
        }
        if (fin != 0xff) {
            pending = fin_sp == 0xff ? (Action) { TRUE, i, ACT_FIGHT, 0, FALSE, fin, 0 } : (Action) { TRUE, i, ACT_SPELL, fin_sp, FALSE, fin, 0 };
            return 1;
        }
    }
    if (tools_cmd) {
        if (big != 0xff && !mon_confused(big) && mon[big].d->hp >= 150 && held(0xa3) != 0xff) {
            item_target(ACT_TOOLS, 0xa3); target_take(); return 1;
        }
        if (nm >= 2 && unconf == nm) {
            u8 t = held(0xaa) != 0xff ? 0xaa : 0xff;
            if (held(0xa4) != 0xff && tgt != 0xff && (mon[tgt].d->weak & 0x08)) t = 0xa4;
            for (u16 id = 0xa3; id <= 0xaa && t == 0xff; id++) if (held(id) != 0xff && id != 0xa3) t = id;
            if (t != 0xff) { item_target(ACT_TOOLS, t); target_take(); return 1; }
        }
    }
    if (tgt == 0xff && magic_cmd) {
        u8 low_m = 0xff;
        for (u16 k = 0; k < nmon; k++)
            if (mon_ok(k) && mon[k].hp && mon[k].d->hp < 30000 && (low_m == 0xff || mon[k].hp < mon[low_m].hp)) low_m = k;
        u16 est;
        u8 best = low_m == 0xff ? 0xff : ap_attack_spell(i, low_m, &est);
        if (best != 0xff) { pending = (Action) { TRUE, i, ACT_SPELL, best, FALSE, low_m, 0 }; return 1; }
    }
    if (tgt == 0xff) return -1;
    if (magic_cmd) {
        u16 est, fe = est_fight(i, tgt);
        u8 sp = ap_attack_spell(i, tgt, &est);
        if (sp != 0xff && est > fe && mon[tgt].hp > fe) {
            pending = (Action) { TRUE, i, ACT_SPELL, sp, FALSE, tgt, 0 };
            return 1;
        }
    }
    pending = (Action) { TRUE, i, ACT_FIGHT, 0, FALSE, tgt, 0 };
    return 1;
}

#define AP_PACE 5
#define AP_GIVEUP 40
static Action ap_goal;
static bool ap_drive;
static bool ap_running;
static u8 ap_actor, ap_tick, ap_moves;
static DBG_CODE bool ap_cmd_match(u8 k)
{
    if (menu_kind[k] != ap_goal.kind) return FALSE;
    if (ap_goal.kind == ACT_SPELL) return menu_arg[k] == (magitek(cur_actor) ? 0xff : 0xfe);
    if (ap_goal.kind == ACT_TOOLS || ap_goal.kind == ACT_DANCE) return menu_arg[k] == 0xff;
    return TRUE;
}
static DBG_CODE u8 ap_hands_left(void)
{
    const Char *c = pch(cur_actor);
    return (ap_goal.arg & 1 && c->weapon != 0xff ? 1 : 0) | (ap_goal.arg & 2 && c->shield != 0xff ? 2 : 0);
}
static DBG_CODE u16 ap_key(void)
{
    if (ap_goal.kind == ACT_UNEQUIP) {
        u8 left = ap_hands_left();
        if (menu_state == MS_CMD) {
            if (!left) return 0;
            for (u16 k = 0; k < menu_n; k++)
                if (menu_kind[k] == ACT_ITEM) return k == menu_sel ? BTN_CONFIRM : k > menu_sel ? BUTTON_DOWN : BUTTON_UP;
            return 0;
        }
        if (menu_state != MS_SUB || !menu_items) return 0;
        if (!left && !eq_held) return BUTTON_B;
        if (eq_win) {
            if (eq_held) return BUTTON_DOWN;
            u8 x = left & 1 ? 0 : 1;
            return eq_x[cur_actor] == x ? BTN_CONFIRM : x ? BUTTON_RIGHT : BUTTON_LEFT;
        }
        if (!eq_held) return BUTTON_UP;
        u16 k = 0;
        while (k < 255 && items[k] != 0xff && item_qty[k]) k++;
        u16 at = item_top + menu_sel;
        return k == at ? BTN_CONFIRM : k > at ? BUTTON_DOWN : BUTTON_UP;
    }
    if (ap_goal.kind == ACT_DEF || ap_goal.kind == ACT_ROW) {
        if (menu_state == MS_CMD) return ap_goal.kind == ACT_DEF ? BUTTON_RIGHT : BUTTON_LEFT;
        return menu_state == MS_SUB && menu_n == 1 && menu_kind[0] == ap_goal.kind ? BTN_CONFIRM : 0;
    }
    if (menu_state == MS_CMD) {
        s16 c = -1;
        for (u16 k = 0; k < menu_n && c < 0; k++) if (ap_cmd_match(k)) c = k;
        if (c < 0) return 0;
        if (c == menu_sel) return BTN_CONFIRM;
        s16 down = modu(c - menu_sel + menu_n, menu_n);
        return down * 2 <= menu_n ? BUTTON_DOWN : BUTTON_UP;
    }
    if (menu_state == MS_SUB && menu_items) {
        u8 k = held(ap_goal.arg);
        if (k == 0xff) return 0;
        u16 at = item_top + menu_sel;
        return k == at ? BTN_CONFIRM : k > at ? BUTTON_DOWN : BUTTON_UP;
    }
    if (menu_state == MS_SUB && menu_grid) {
        s16 j = -1;
        for (u16 k = 0; k < menu_n && j < 0; k++) if (menu_kind[k] == ap_goal.kind && menu_arg[k] == ap_goal.arg) j = k;
        if (j < 0) return 0;
        if ((j >> 1) != (menu_sel >> 1)) return (j >> 1) < (menu_sel >> 1) ? BUTTON_UP : BUTTON_DOWN;
        return j == menu_sel ? BTN_CONFIRM : j < menu_sel ? BUTTON_LEFT : BUTTON_RIGHT;
    }
    if (menu_state == MS_TARGET) {
        bool all = ap_goal.target == 0xff;
        if (target_party == ap_goal.target_party && (all ? target_all : !target_all && target_sel == ap_goal.target))
            return BTN_CONFIRM;
        if (!(tgt_flags & TG_MANUAL)) return 0;
        if (all) return (tgt_flags & TG_MULTI) && target_party == ap_goal.target_party ? BUTTON_Y : 0;
        if (ap_moves > AP_GIVEUP / 2) return 0;
        s16 x0, y0, x, y;
        cursor_at(target_party, target_sel, &x0, &y0);
        cursor_at(ap_goal.target_party, ap_goal.target, &x, &y);
        s16 dx = x - x0, dy = y - y0;
        if (!dx && !dy) return BUTTON_RIGHT;
        return abs(dx) >= abs(dy) ? (dx < 0 ? BUTTON_LEFT : BUTTON_RIGHT) : (dy < 0 ? BUTTON_UP : BUTTON_DOWN);
    }
    return 0;
}
static bool acting;
static bool wait_stops_time(void);
static DBG_CODE bool ap_press(void)
{
    if (cur_actor != ap_actor) { ap_drive = FALSE; return FALSE; }
    if (acting && wait_stops_time()) return FALSE;
    if (++ap_tick < AP_PACE) return FALSE;
    ap_tick = 0;
    u16 b = ++ap_moves > AP_GIVEUP ? 0 : ap_key();
    if (ap_goal.kind == ACT_UNEQUIP && (!b || (menu_state == MS_CMD && !ap_hands_left()))) {
        ap_drive = FALSE;
        return FALSE;
    }
    if (!b) {
        ap_drive = FALSE;
        pending = ap_goal;
        sfx_menu(SFX_CONFIRM);
        return TRUE;
    }
    u8 ap = DBGV(battle_autoplay);
    battle_autoplay = 0;
    bool done = menu_update(b);
    battle_autoplay = ap;
    if (done) {
        ap_drive = FALSE;
        if (pending.kind != ap_goal.kind || pending.arg != ap_goal.arg) pending = ap_goal;
    }
    return done;
}

#define AP_RUN (BUTTON_Y | BUTTON_Z)
static bool can_run_now(void);
static DBG_CODE void ap_boots(void)
{
    if (pending.kind == ACT_FIGHT && !battle_test_act[cur_actor * 2] && !magitek(cur_actor) && dragoon_boots(pch(cur_actor)))
        pending.kind = ACT_JUMP;
}
COLD_OS static DBG_CODE bool autoplay_choose(void)
{
    u8 i = cur_actor;
    bool only_shell = TRUE;
    for (u16 k = 0; k < nmon; k++) if (mon[k].alive && !mon[k].hidden && mon[k].d->id != 256) only_shell = FALSE;
    if (only_shell && mon_index_by_id(256) != 0xff) { pty[i].ready = FALSE; pty[i].atb = 0; close_menu(); return FALSE; }
    bool live_mon = FALSE;
    for (u16 k = 0; k < nmon; k++) if (mon_up(k)) live_mon = TRUE;
    if (enemy_chars && !live_mon) {
        for (u16 k = 0; k < npty; k++)
            if ((enemy_chars >> k & 1) && pty_hp(k)) { pending = (Action) { TRUE, i, ACT_FIGHT, 0, TRUE, k, 0 }; return TRUE; }
    }
    if (gau_enemy && i != gau_pty) {
        pending = held(0xfe) != 0xff ? (Action) { TRUE, i, ACT_ITEM, 0xfe, TRUE, gau_pty, 0 }
                                     : (Action) { TRUE, i, ACT_FIGHT, 0, TRUE, gau_pty, 0 };
        return TRUE;
    }
    if (DBGV(battle_autoplay) == 3 && !DBGV(battle_test_tool)) {
        static u8 think;
        if (ap_running) return FALSE;
        if ((DBGV(dbg_plan[0]) & 1) && can_run_now() && !plan_has(i)) return FALSE;
        if (!think) think = AP_PACE;
        if (--think) return FALSE;
        s8 h = autoplay_human();
        if (h > 0) {
            ap_boots();
            ap_goal = pending; ap_drive = TRUE; ap_actor = i; ap_tick = ap_moves = 0;
            if (menu_state != MS_CMD) { menu_state = MS_CMD; draw_menu(); }
            return FALSE;
        }
        if (h == -2) { pass_turn(TRUE); return FALSE; }
        if (h == -3) { think = AP_PACE; return FALSE; }
        if (h < 0) { think = 30; return FALSE; }
    }
    if (DBGV(battle_autoplay) == 2 && !DBGV(battle_test_tool) && !DBGV(battle_test_spell)) {
        static u8 think2;
        if (!think2) think2 = 4 + ((game_frame * 37 + i * 11) & 7);
        if (--think2) return FALSE;
    }
    if (DBG && battle_test_act[i * 2]) {
        u8 kind = battle_test_act[i * 2] - 1, arg = battle_test_act[i * 2 + 1];
        if (kind == ACT_ITEM || kind == ACT_TOOLS || kind == ACT_THROW) { item_target(kind, arg); target_take(); return TRUE; }
        pending = (Action) { TRUE, i, kind, arg, FALSE, 0, 0 };
        if (kind == ACT_SPELL && (sp_flags(arg) & TG_INIT)) { target_init(sp_flags(arg)); target_take(); return TRUE; }
        first_target(kind == ACT_SPELL && sp_heal(arg));
        pending.target_party = target_party;
        pending.target = target_sel;
        if (act_raises(&pending)) for (u16 k = 0; k < npty; k++) if (!pty_hp(k) && !pty[k].gone) { pending.target = k; break; }
        return TRUE;
    }
    if (DBGV(battle_test_spell) && !magitek(i)) {
        u8 id = DBGV(battle_test_spell) - 1;
        if (id >= ATK_FIRST_BLITZ && id < ATK_FIRST_BLITZ + BLITZ_N) {
            pending = (Action) { TRUE, i, ACT_BLITZ, id - ATK_FIRST_BLITZ, FALSE, 0xff, 0 };
            return TRUE;
        }
        pending = (Action) { TRUE, i, ACT_SPELL, id, FALSE, 0, 0 };
        first_target(sp_heal(id));
        pending.target_party = target_party;
        pending.target = target_sel;
        return TRUE;
    }
    for (u16 k = 0; k < menu_n; k++)
        if (menu_kind[k] == ACT_ITEM && !(menu_off >> k & 1))
            for (u16 m = 0; m < npty; m++)
                if (pty_hp(m) && (btl_ent[m].st[0] & ST1_PETRIFY))
                    for (u16 j = 0; j < 2; j++)
                        if (held(0xf4 + j) != 0xff) { pending = (Action) { TRUE, i, ACT_ITEM, 0xf4 + j, TRUE, m, 0 }; return TRUE; }
    for (u16 k = 0; k < menu_n; k++)
        if (menu_kind[k] == ACT_BLITZ && !(menu_off >> k & 1)) {
            pending = (Action) { TRUE, i, ACT_BLITZ, 0, FALSE, 0xff, 0 };
            return TRUE;
        }
    for (u16 k = 0; k < menu_n; k++)
        if (menu_kind[k] == ACT_DANCE && !(menu_off >> k & 1)) {
            u8 d = 0;
            while (!(known_dances >> d & 1)) d++;
            pending = (Action) { TRUE, i, ACT_DANCE, d, FALSE, 0xff, 0 };
            return TRUE;
        }
    if (DBGV(battle_autoplay) != 3 && !DBGV(battle_test_tool) && !DBGV(battle_test_throw) && !DBGV(battle_test_spell)) {
        s8 h = autoplay_human();
        if (h > 0) return TRUE;
        if (h < 0) return FALSE;
    }
    if (DBGV(battle_test_tool) == 0xfe) {
        for (u16 k = 0; k < menu_n; k++)
            if (menu_kind[k] == ACT_TOOLS) {
                u8 ap = DBGV(battle_autoplay);
                battle_autoplay = 0;
                menu_sel = k;
                menu_update(BTN_CONFIRM);
                battle_autoplay = ap;
                return FALSE;
            }
    } else if (DBGV(battle_test_tool) && !magitek(i)) {
        item_target(ACT_TOOLS, DBGV(battle_test_tool));
        target_take();
        return TRUE;
    }
    if (DBGV(battle_test_throw) == 0xfe) {
        for (u16 k = 0; k < menu_n; k++)
            if (menu_kind[k] == ACT_THROW) {
                u8 ap = DBGV(battle_autoplay);
                battle_autoplay = 0;
                menu_sel = k;
                menu_update(BTN_CONFIRM);
                battle_autoplay = ap;
                return FALSE;
            }
    } else if (DBGV(battle_test_throw) && !magitek(i)) {
        item_target(ACT_THROW, DBGV(battle_test_throw));
        target_take();
        return TRUE;
    }
    pending = (Action) { TRUE, i, ACT_FIGHT, 0, FALSE, 0, 0 };
    if (magitek(i)) {
        u8 low = 0xff;
        for (u16 k = 0; k < npty; k++) if (pty_hp(k) && pch(k)->hp * 5 < pch(k)->max_hp * 3) low = k;
        if (low != 0xff) { pending.kind = ACT_SPELL; pending.arg = SP_HEAL_FORCE; first_target(TRUE); target_sel = low; }
        else {
            pending.kind = ACT_SPELL;
            pending.arg = DBGV(battle_test_spell) ? DBGV(battle_test_spell) - 1 : SP_BOLT_BEAM;
            first_target(sp_heal(pending.arg));
        }
    } else first_target(FALSE);
    pending.target_party = target_party;
    pending.target = target_sel;
    return TRUE;
}

static bool no_target(void)
{
    return (tgt_flags & TG_ENEMY) && (tgt_flags & TG_INIT) != 0x04 && !enemy_chars && mon_rightmost() < 0
           && !(target_party && tgt_moved);
}
static bool target_begin(u8 flags)
{
    sfx_menu(SFX_CONFIRM);
    target_init(flags);
    if (flags & TG_AUTO) { target_take(); return TRUE; }
    if (no_target()) return FALSE;
    menu_state = MS_TARGET;
    return FALSE;
}
static bool item_target(u8 kind, u8 id)
{
    pending = (Action) { TRUE, cur_actor, kind, id, FALSE, 0, 0 };
    return target_begin(item_prop[id * 30 + 14]);
}
