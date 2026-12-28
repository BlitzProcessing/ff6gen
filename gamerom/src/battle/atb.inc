BTL_HOT static void update_atb(void)
{
    static u8 tick, dc_slot;
    if (++tick & 1) return;
    btl_turn++;
    {
        u8 ev, w = btl_dec_counters(&ev);
        if (w != 0xff) cl_link(&FL->imm, &(Action) { w < 4, w < 4 ? w : w - 4, ACT_STATUS, ev, FALSE, 0, 0 });
    }
    if (morph_who != 0xff) {
        u8 i = morph_who;
        if (!(btl_ent[i].st[3] & ST4_MORPH)) save_morph();
        else {
            u8 borrow;
            asm ("sub.w %2,%0\n\tscs %1" : "+d"(morph_time), "=d"(borrow) : "d"(morph_rate) : "cc");
            if (borrow) {
                morph_time = 0;
                save_morph();
                if (FL->retal[i] == 0xff) q_push(FL->retq, &FL->retq_w, i);
                cl_link(&FL->retal[i], &(Action) { TRUE, i, ACT_REVERT, 0, TRUE, i, 0 });
            }
        }
    }
    u8 k = dc_slot++ & 15;
    if (k < npty && pty_alive(k)) {
        u16 c = pty[k].dc + (btl_ent[k].dc_add ? btl_ent[k].dc_add : 64);
        pty[k].dc = c;
        if (c > 255 && !btl_ent[k].stop_ctr) check_run_away(k);
    } else if (k == 15 && run_held)
        run_try(run_cant || !(dc_slot & 0x70));
    for (u16 i = 0; i < npty; i++) {
        Pty *p = &pty[i];
        if (!pty_alive(i) || !btl_can_act(i)) continue;
        bool no_menu = p->ai || pty_zombie(i) || (btl_ent[i].st[1] & (ST2_CONFUSE | ST2_BERSERK)) || (btl_ent[i].st[2] & ST3_DANCE) ||
                       (btl_ent[i].st[3] & ST4_RAGE);
        if (p->ready && no_menu) {
            p->ready = FALSE;
            if (menu_open && cur_actor == i) close_menu();
            aw_push(i);
        }
        if (FL->st[i] == FS_COUNT) { aw_count(i); continue; }
        if (p->ready || FL->st[i] != FS_IDLE) continue;
        u32 a = p->atb + btl_ent[i].atb_const;
        if (a < ATB_FULL) { p->atb = a; continue; }
        p->atb = ATB_FULL;
        run_try(TRUE);
        FL->aw_ctr[i] = 0;
        if (no_menu) aw_push(i);
        else { p->ready = TRUE; p->mq = ++mq_seq; }
    }
    for (u16 i = 0; i < nmon; i++) {
        Mon *m = &mon[i];
        if (!m->alive || m->hidden) continue;
        u8 e = ENT_MON(i);
        if (!btl_can_act(e)) continue;
        if (FL->st[e] == FS_COUNT) { aw_count(e); continue; }
        if (FL->st[e] != FS_IDLE) continue;
        u32 a = m->atb + btl_ent[e].atb_const;
        if (a < ATB_FULL) { m->atb = a; continue; }
        m->atb = ATB_FULL;
        FL->aw_ctr[e] = 0;
        aw_push(e);
    }
}

static void scene_dlg(const u8 *s);
static void scene_frame(void);
static void run_event(u8 n);

static void ai_special(const Action *a)
{
    if (a->kind == ACT_MON_SFX) {
        sound_sfx(a->arg);
        return;
    }
    if (a->kind == ACT_MISC) { const u8 b[2] = { a->arg, a->target }; ai_misc(a->who, b); return; }
    if (a->kind == ACT_DLG) {
        u16 id = a->arg | a->target << 8;
        for (const MonsterDlg *d = monster_dlgs; d->id != 0xffff; d++) {
            if (d->id != id) continue;
            u16 n = 0, w = 0;
            bool one = TRUE, small = txt_small;
            txt_small = FALSE;
            TextPack r;
            text_pack_init(&r, d->text, FALSE);
            for (u8 c = text_pack_next(&r); c; c = text_pack_next(&r)) {
                if (c >= 0x02 && c <= 0x0f) {
                    extern const u8 *char_name_now(u8 c, u16 *n);
                    u16 k;
                    for (const u8 *s = char_name_now(c - 0x02, &k); k; k--, s++) {
                        if (n < sizeof(mdlg_buf)) mdlg_buf[n++] = *s; else one = FALSE;
                        if ((w += txt_char_w(*s)) > TXT_W * 8) one = FALSE;
                    }
                    continue;
                }
                if (n < sizeof(mdlg_buf)) mdlg_buf[n++] = c; else one = FALSE;
                if (c == 0x01) w = 0;
                else if (c >= 0x20) { if ((w += txt_char_w(c)) > TXT_W * 8) one = FALSE; }
                else if (c != 0x12) one = FALSE;
            }
            txt_small = small;
            if (one) {
                mdlg_at = 0; mdlg_len = n;
                mdlg_page(); return;
            }
            mdlg_len = 0;
            if (menu_open) close_menu();
            in_scene = TRUE; scene_dlg(d->text); in_scene = FALSE; refresh_window();
        }
        return;
    }
    if (menu_open && a->kind != ACT_ENTRY && a->kind != ACT_STATUS) close_menu();
    if (a->kind == ACT_ENTRY) {
        u8 op = a->arg & 7, type = a->arg >> 3;
        u8 mask = a->target ? a->target : 1 << a->who, out = 0, in = 0;
        bool kill = a->target == 0xff, boss = kill && type == 12;
        if (op == 4) end_hold = TRUE;
        for (u16 k = 0; k < nmon && k < MAX_MON; k++) {
            if (!(mask >> k & 1)) continue;
            Mon *m = &mon[k];
            if (op == 0 || op == 2) {
                if (m->alive && !m->hidden) continue;
                if (op == 0) m->hp = btl_ent[ENT_MON(k)].hp = m->d->hp;
                if (!m->alive) m->tile = mon_tile0[k];
                m->alive = TRUE;
                m->hidden = FALSE;
                end_hold = FALSE;
                btl_ent[ENT_MON(k)].st[0] &= ~(ST1_DEAD | ST1_PETRIFY | ST1_IMP | ST1_ZOMBIE);
                btl_ent[ENT_MON(k)].st[3] &= ~ST4_HIDE;
                in |= 1 << k;
            } else if (m->alive && !m->hidden) {
                if (kill) m->hp = 0;
                else m->hidden = TRUE;
                out |= 1 << k;
            }
        }
        u8 set = out ? out : in;
        for (u16 k = 0; k < nmon; k++) if (set >> k & 1) mon_imp(k, FALSE);
        wipe_mask = set; wipe_entry = !out; wipe_dir = 0; wipe_y = 0x7fff;
        wipe_horz = type == 11; wipe_x = 0x7fff; wipe_ph = 0;
        wipe_soft = type == 8 ? 1 : type == 9 ? 2 : 0; wipe_off = 0;
        copies_set(set);
        btl_boss_step = boss;
        bool shown = set && btl_monster_entry_exit(type, set, out != 0);
        btl_boss_step = 0;
        wipe_mask = 0; wipe_soft = 0;
        if (kill && shown)
            for (u16 k = 0; k < nmon; k++) if (mon[k].alive && !mon[k].hp) { mon[k].alive = FALSE; draw_monster(k, FALSE); }
        copies_set(0);
        mon_dx = 0;
        if (kill && !shown) {
            kill_dead_monsters();
            for (u16 t = 1; t <= DEATH_FRAMES; t++) { fade_dying(t); scene_frame(); }
            bury_dying();
        }
        for (u16 k = 0; k < nmon; k++) if (set >> k & 1) draw_monster(k, mon[k].alive && !mon[k].hidden);
        redraw_living();
        refresh_window();
    } else if (a->kind == ACT_EVENT) {
        run_event(a->arg);
    } else if (a->kind == ACT_END) { ai_ended = TRUE; ai_learn_rage |= a->arg; }
    else if (a->kind == ACT_STATUS) {
        u8 e = a->by_party ? a->who : ENT_MON(a->who);
        if (a->by_party ? !pty_alive(a->who) : !mon[a->who].alive) return;
        btl_status_action(e, a->arg);
        show_result_of(&btl_res);
        if (!a->by_party && !mon[a->who].hp) {
            kill_dead_monsters();
            for (u16 t = 1; t <= DEATH_FRAMES; t++) { fade_dying(t); scene_frame(); }
            bury_dying();
        }
        refresh_window();
    }
}

static u8 default_dance = 0xff;
static u8 rand_dance(u8 i)
{
    if (pty[i].dance == 0xff) {
        u8 n = 0, list[8];
        for (u16 k = 0; k < 8; k++) if (known_dances >> k & 1) list[n++] = k;
        pty[i].dance = n ? list[rnd(n)] : 0;
    }
    static const u8 rate[3] = { 0x10, 0x30, 0x90 };
    u8 r = rand8(), k = 0;
    for (s16 x = 2; x >= 0; x--) if (r < rate[x]) k++;
    return dance_prop[pty[i].dance][k];
}

static const u8 dance_bg[8] = { 0x00, 0x03, 0x02, 0x2b, 0x0b, 0x23, 0x0a, 0x12 };
static const u8 dance_no_bg[56] = { 0,0,0,0,0,0,0,1,0,0,0,0,0,1,0,1, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
                                    1,1,0,0,0,1,0,0,0,1,0,0,1,0,0,0, 0,0,1,1,1,1,1,1 };
static void bbg_draw(const BattleBG *bg);
static bool loading;
static NO_INLINE void load_vint(void)
{
    if (!loading) return;
    SYS_enableInts();
    asm volatile ("nop\n\tnop" ::: "memory");
    SYS_disableInts();
}
static void bbg_fade(const u16 *src, u8 lv)
{
    for (u16 i = 0; i < 16; i++) {
        if (i == UI_SHADOW || i == UI_TEXT || i == UI_HEAL || i == UI_GREY || i == UI_FILL) continue;
        u16 c = src[i], o = 0;
        for (u16 k = 1; k < 12; k += 4) o |= (((c >> k) & 7) * (31 - lv) + 15) / 31 << k;
        pal_cur[i] = o;
    }
    pal_changed();
}
static void dance_bg_change(u8 nb)
{
    if (bbg_shown >= sizeof(dance_no_bg) || dance_no_bg[bbg_shown] || !battle_bgs[nb].ntiles) return;
    u16 src[16];
    pal_unmod(0, 16);
    memcpy(src, pal_cur, sizeof(src));
    for (u8 lv = 0; lv < 0x20; lv += 2) { bbg_fade(src, lv); scene_frame(); }
    bbg_draw(&battle_bgs[nb]);
    mon_cache_reload();
#if BTL_PLANE_FX
    btl_pf_bg_loaded();
#endif
    bbg_shown = nb;
    memcpy(src, pal_cur, sizeof(src));
    bbg_fade(src, 0x1e);
    for (s8 lv = 0x1e; lv >= 0; lv -= 2) { bbg_fade(src, lv); scene_frame(); }
}
static bool dance_cmd(const Action *a, Action *out)
{
    u8 i = a->who;
    btl_ent[i].st[2] |= ST3_DANCE;
    if (pty[i].dance == 0xff) pty[i].dance = default_dance;
    u8 dn = pty[i].dance;
    if (battle_bg_dance[btl_bg & 0x3f] != dn) {
        if (rand8() & 1) { btl_bg = dance_bg[dn & 7]; dance_bg_change(btl_bg); }
        else {
            btl_ent[i].st[2] &= ~ST3_DANCE;
            show_msg(6, 0, 0);
            anim_live = TRUE;
            btl_play_cmd(379, pty[i].slot, 1 << pty[i].slot, FALSE);
            anim_live = FALSE;
            return FALSE;
        }
    }
    const u8 *mp = magic_prop[a->arg];
    *out = (Action) { TRUE, i, ACT_ATTACK, a->arg, !(mp[0] & 0x40), 0xff, 0 };
    dance_anim = TRUE;
    if (!(mp[0] & 0x0c)) {
        u8 n = 0, list[MAX_MON];
        if (out->target_party) { for (u16 k = 0; k < npty; k++) if (pty_alive(k)) list[n++] = k; }
        else for (u16 k = 0; k < nmon; k++) if (mon[k].alive && !mon[k].hidden) list[n++] = k;
        if (n) out->target = list[rnd(n)];
    }
    return TRUE;
}

static u8 rand_rage(u8 i)
{
    Pty *p = &pty[i];
    if (p->rage == 0xff) {
        u8 v[8];
        p->rage = 0;
        rage_view(rnd(rage_count()), v);
        if (v[0] != 0xff) p->rage = v[0];
    }
    return rage_tbl[p->rage].atk[rand8() & 1];
}

static Action rand_target(Action a);
static bool rage_cmd(const Action *a, Action *out)
{
    u8 i = a->who;
    btl_ent[i].st[3] |= ST4_RAGE;
    btl_core_rage(i, &rage_tbl[pty[i].rage == 0xff ? 0 : pty[i].rage]);
    u8 id = a->arg;
    if (id == ATK_BATTLE) *out = (Action) { TRUE, i, ACT_FIGHT, 0, FALSE, 0, 0 };
    else if (id == ATK_SPECIAL) *out = (Action) { TRUE, i, ACT_SPELL, SP_SPECIAL, FALSE, 0xff, 0 };
    else *out = (Action) { TRUE, i, ACT_ATTACK, id, FALSE, 0xff, 0 };
    dance_anim = FALSE;
    *out = rand_target(*out);
    return TRUE;
}

static void leap_cmd(const Action *a)
{
    u8 i = a->who, alive = 0;
    for (u16 k = 0; k < npty; k++) alive += pty_hp(k);
    if (alive < 2 || (form->prop[1] & 0x08)) { show_msg(5, 0, 0); return; }
    u16 targets = 0;
    for (u16 m = 0; m < nmon; m++) if (mon[m].alive && !mon[m].hidden) targets |= 1 << (4 + m);
    if (targets) targets = rand_bit(targets);
    anim_live = TRUE;
    btl_play_cmd(301, pty[i].slot, targets, FALSE);
    anim_live = FALSE;
    btl_ent[i].st[3] |= ST4_HIDE;
    pty[i].gone = TRUE;
    char_left |= 1 << i;
    char_flags[pty[i].ch] = 0;
    event_bits[0x5f] &= ~0x08;
    ai_ended = ai_learn_rage = TRUE;
    party_won = TRUE;
    refresh_window();
}

COLD_OS static void run_action(const Action *a, bool counter);
static bool act_counter;
static s8 fight_next(const BtlEnt *e, s8 w)
{
    for (; w >= 0; w--) if (e->atk[(w + 1) & 1]) return w;
    return -1;
}
static __attribute__((noinline)) bool fight_pass(const Action *a, Action *out)
{
    const BtlEnt *e = &btl_ent[a->who];
    bool x = e->relic4 & 0x01;
    *out = *a;
    s8 w = a->arg & 0x80 ? (s8)(a->arg & 0x7f) : fight_next(e, x ? 7 : 1);
    if (w < 0) { out->arg = 0; return TRUE; }
    if ((a->arg & 0x80) && x) *out = rand_target((Action) { TRUE, a->who, a->kind, a->arg, FALSE, 0xff, 0 });
    btl_fight_hand = (w + 1) & 1;
    s8 n = fight_next(e, w - 1);
    fight_left = n >= 0;
    if (fight_left) fight_more = (Action) { TRUE, a->who, a->kind, 0x80 | n, out->target_party, out->target, 0 };
    return TRUE;
}
static __attribute__((noinline)) bool fight_go(void)
{
    Action a = fight_more;
    acting = FALSE;
    run_action(&a, act_counter);
    if (!acting) return FALSE;
    btl_fight_again = 1;
    phase = 1;
    return TRUE;
}
COLD_OS static void run_action(const Action *a, bool counter)
{
    Action d;
    if (a->kind == ACT_STATUS && a->arg == BTL_EV_DOOM) {
        d = (Action) { TRUE, a->who, ACT_ATTACK, 0x0d, a->by_party, a->who, 0 };
        d.by_party = a->by_party;
        a = &d;
    }
    bool raise = FALSE;
    if (a->kind == ACT_STATUS && a->arg == BTL_EV_RERAISE) {
        d = (Action) { a->by_party, a->who, ACT_ATTACK, 0x30, a->by_party, a->who, 0 };
        raising &= ~BTL_MASK(a->by_party ? a->who : ENT_MON(a->who));
        raise = TRUE;
        a = &d;
    }
    btl_sketch_source = btl_sketch_target = 0;
    btl_weapon_follow = 0;
    btl_weapon_spell = 0xff;
    fight_left = FALSE;
    btl_fight_again = 0;
    act_free = a == &d;
    if (a->kind != ACT_DANCE && a->kind != ACT_RAGE) dance_anim = FALSE;
    if (a->kind >= ACT_DLG) { ai_special(a); return; }
    if (!raise && (a->by_party ? !pty_alive(a->who) : !mon[a->who].alive || mon[a->who].hidden)) {
        if (a->kind == ACT_JUMP && a->by_party) jump_ground(a->who);
        return;
    }
    if (a->by_party && (btl_ent[a->who].st[0] & ST1_IMP)) {
        u8 c = act_cmd(a);
        if (c < 0x1e && !(IMP_CMDS >> c & 1)) {
            bool one = !a->target_party && a->target < nmon;
            d = (Action) { TRUE, a->who, ACT_FIGHT, 0, FALSE, one ? a->target : 0xff, 0 };
            if (!one) d = rand_target(d);
            a = &d;
        }
    }
    bool bz = FALSE, rg = FALSE, dn = FALSE;
    if (a->kind == ACT_LEAP) { leap_cmd(a); return; }
    if (a->kind == ACT_REVERT && !(btl_ent[a->who].st[3] & ST4_MORPH)) return;
    if (a->kind == ACT_MORPH || a->kind == ACT_REVERT || a->kind == ACT_RUNIC) {
        d = *a;
        d.target_party = TRUE;
        d.target = a->who;
        a = &d;
    }
    if (a->kind == ACT_RAGE) {
        if (!rage_cmd(a, &d)) return;
        a = &d;
        rg = TRUE;
    }
    if (a->kind == ACT_DANCE) {
        if (!dance_cmd(a, &d)) return;
        a = &d;
        dn = TRUE;
    }
    if (a->kind == ACT_BLITZ) {
        if (!blitz_cmd(a, &d)) return;
        a = &d;
        bz = TRUE;
    }
    bool sw = FALSE;
    if (a->kind == ACT_SWDTECH) {
        if (!swd_cmd(a, &d)) return;
        a = &d;
        sw = TRUE;
    }
    if (a->kind == ACT_ROW || a->kind == ACT_DEF) {
        btl_attack(a->who, a->kind == ACT_ROW ? CMD_ROW : CMD_DEF, 0, 0);
        if (a->kind == ACT_ROW) {
            row_walk(a->who);
        }
        return;
    }
    if (!a->target_party && a->kind != ACT_ITEM && !any_mon_alive()) {
        if (a->kind == ACT_JUMP && a->by_party) jump_ground(a->who);
        return;
    }
    if (a->target_party && !a->by_party && !any_pty_alive()) return;
    btl_fight_hand = 0xff;
    if (a->by_party && (a->kind == ACT_FIGHT || a->kind == ACT_CAPTURE) && !rg && pch(a->who)->actor != 13) {
        if (!fight_pass(a, &d)) return;
        a = &d;
    }
    if (a->kind == ACT_JUMP && a->by_party) { jump_land(a, &d); a = &d; }
    act_counter = counter;
    blitz_anim = bz;
    swd_act = sw;
    rage_act = rg;
    dance_act = dn;
    start_action(a);
    while (!acting && fight_left) {
        Action m = fight_more;
        fight_pass(&m, &d);
        start_action(&d);
    }
}

static u16 joy_prev;
static bool menu_ready(u8 i)
{
    return !menus_shut && pty[i].ready && pty_alive(i) && !pty[i].ai && btl_can_act(i) && !pty_zombie(i) && !(btl_ent[i].st[1] & (ST2_CONFUSE | ST2_BERSERK));
}

static void pass_turn(bool back)
{
    if (back) pty[cur_actor].mq = ++mq_seq;
    else {
        s16 last = -1, first = -1;
        for (u16 i = 0; i < npty; i++) {
            if (!menu_ready(i)) continue;
            if (last < 0 || (s8)(pty[i].mq - pty[last].mq) > 0) last = i;
            if (first < 0 || (s8)(pty[i].mq - pty[first].mq) < 0) first = i;
        }
        if (last >= 0) pty[last].mq = pty[first].mq - 1;
    }
    sfx_menu(SFX_CURSOR);
    close_menu_quiet();
    pane_owed = TRUE;
}

BTL_HOT static void menu_tick(void)
{
    u16 p = PAD(), pressed = p & ~joy_prev;
    joy_prev = p;
    if (menu_open && menu_state == MS_CMD && !DBGV(battle_autoplay) && (pressed & (BUTTON_A | BUTTON_X)))
        pass_turn((pressed & BUTTON_A) || !pad_six());
    else if (menu_open && menu_update(pressed)) {
        Action a = pending;
        u8 i = cur_actor;
        pty[i].ready = FALSE;
        close_menu();
        if (a.kind == ACT_DANCE) {
            pty[i].dance = default_dance = a.arg;
            a.arg = rand_dance(i);
        }
        if (a.kind == ACT_RAGE) {
            pty[i].rage = a.arg;
            a.arg = rand_rage(i);
        }
        if (a.kind == ACT_SPELL && IS_SUMMON(a.arg))
            summoned |= 1 << pty[i].slot;
        aw_push(i);
        cl_link(&FL->head[i], &a);
    }
    if (!wait_stops_time()) update_atb();
    if (!menu_open && !battle_over) {
        s16 top = -1;
        for (u16 i = 0; i < npty; i++)
            if (menu_ready(i) && (top < 0 || (s8)(pty[i].mq - pty[top].mq) < 0)) top = i;
        if (top >= 0) open_menu_new(top);
        else if (pane_owed) refresh_window();
        pane_owed = FALSE;
    }
    if (menu_open && !menu_ready(cur_actor)) close_menu();
}

static u8 act_targeting(const Action *a)
{
    switch (a->kind) {
    case ACT_ATTACK: return magic_prop[a->arg][0];
    case ACT_SPELL: return SP_PROP(a->arg)[0];
    default: return magic_prop[ATK_BATTLE][0];
    }
}

COLD_OS static __attribute__((noinline)) Action rand_target(Action a)
{
    u8 tf = a.kind == ACT_SKETCH ? TG_STEAL : act_targeting(&a), e = a.by_party ? a.who : ENT_MON(a.who);
    bool mons = !a.by_party;
    if (a.by_party && (enemy_chars >> a.who & 1)) mons = !mons;
    if (tf & 0x40) mons = !mons;
    if (a.kind != ACT_SKETCH && (btl_ent[e].st[1] & ST2_CONFUSE)) mons = !mons;
    if (btl_sketch_source && (tf & 0x7f) == TG_ONE_SIDE) {
        a.target_party = a.by_party; a.target = a.who; return a;
    }
    bool both = (btl_ent[e].st[0] & ST1_ZOMBIE) || (tf & 0x0c) == 0x04;
    u8 n = 0, list[MAX_PTY + MAX_MON];
    for (u16 k = 0; k < npty; k++)
        if ((both || mons == ((enemy_chars >> k & 1) != 0)) && tgt_present(TRUE, k)) list[n++] = k;
    if (both || mons) for (u16 k = 0; k < nmon; k++)
        if (tgt_present(FALSE, k) && !(a.by_party && mon[k].untargetable)) list[n++] = 0x80 | k;
    if (!n) return a;
    u8 tp = a.kind == ACT_ATTACK ? magic_prop[a.arg][0] : 0;
    bool all = (tp & 0x0c) || ((tp & 0x20) && (rand8() & 1));
    if (all && !both) { a.target_party = !mons; a.target = 0xff; return a; }
    u8 t = list[rnd(n)];
    a.target_party = !(t & 0x80);
    a.target = all ? 0xff : t & 0x7f;
    return a;
}
static void rand_monster_action(u8 i)
{
    const u8 *c = mon[i].d->control;
    u8 id = 0xff;
    for (s16 j = rand8() & 3; j >= 0 && id == 0xff; j--) id = c[j];
    for (s16 j = 3; j >= 0 && id == 0xff; j--) id = c[j];
    if (btl_ent[ENT_MON(i)].st[1] & ST2_BERSERK) id = ATK_BATTLE;
    if (id == 0xff) return;
    Action a = { FALSE, i, id == ATK_BATTLE ? ACT_FIGHT : ACT_ATTACK, id, TRUE, 0, 0 };
    a = rand_target(a);
    cl_add_cmd(&a);
}
COLD_OS static void rand_char_action(u8 i)
{
    const Char *c = pch(i);
    bool berserk = (btl_ent[i].st[1] & (ST2_BERSERK | ST2_CONFUSE)) != ST2_CONFUSE, mt = magitek(i);
    Action opt[5];
    bool ok[5];
    opt[4] = (Action) { TRUE, i, ACT_FIGHT, 0, FALSE, 0, 0 };
    ok[4] = TRUE;
    for (s16 k = 3; k >= 0; k--) {
        u8 cmd = c->cmd[k];
        if (mt && cmd == BATTLE_CMD_FIGHT) cmd = 0x1d;
        opt[k] = (Action) { TRUE, i, ACT_FIGHT, 0, FALSE, 0, 0 };
        ok[k] = !berserk || cmd == BATTLE_CMD_FIGHT || cmd == 0x1d || cmd == BATTLE_CMD_RAGE;
        if (!ok[k]) continue;
        switch (cmd) {
        case BATTLE_CMD_FIGHT: if (dragoon_boots(c)) opt[k].kind = ACT_JUMP; break;
        case 3:
            ok[k] = !mt && (battle_vars[12] & 4) && morph_counter > 15 && !(btl_ent[i].st[3] & ST4_MORPH);
            opt[k].kind = ACT_MORPH;
            break;
        case CMD_SKETCH: if (mt) ok[k] = FALSE; else opt[k].kind = ACT_SKETCH; break;
        case BATTLE_CMD_STEAL: if (mt) ok[k] = FALSE; else opt[k].kind = thief_glove(c) ? ACT_CAPTURE : ACT_STEAL; break;
        case 0x14: opt[k].kind = ACT_ROW; break;
        case 0x07:
            if (mt || !swdtech_known(c) || !((btl_ent[i].wflags[0] | btl_ent[i].wflags[1]) & 0x02)) ok[k] = FALSE;
            else { opt[k].kind = ACT_SWDTECH; opt[k].arg = rand_swd(i); opt[k].target = 0xff; }
            break;
        case 0x1d: opt[k].kind = ACT_SPELL; opt[k].arg = SP_FIRE_BEAM + rnd(3); break;
        case BATTLE_CMD_LORE: {
            u8 list[24], n = lores_known(list);
            if ((btl_ent[i].st[1] & ST2_SILENCE) || !n) ok[k] = FALSE;
            else { opt[k].kind = ACT_SPELL; opt[k].arg = list[n - 1 - rnd(n)]; }
            break;
        }
        case BATTLE_CMD_MAGIC: {
            u8 list[54], n = spells_known(c, list);
            if ((btl_ent[i].st[1] & ST2_SILENCE) || !n) ok[k] = FALSE;
            else { opt[k].kind = ACT_SPELL; opt[k].arg = list[n - 1 - rnd(n)]; }
            break;
        }
        case BATTLE_CMD_TOOLS: {
            u8 own[8], n = 0;
            if (!mt)
                for (u16 t = 0; t < 8; t++)
                    for (u16 q = 0; q < 256; q++) if (items[q] == 0xa3 + t && item_qty[q]) { own[n++] = 0xa3 + t; break; }
            if (!n) ok[k] = FALSE;
            else { opt[k].kind = ACT_TOOLS; opt[k].arg = own[rnd(n)]; }
            break;
        }
        case BATTLE_CMD_BLITZ:
            if (mt || !blitz_known(c)) ok[k] = FALSE;
            else { opt[k].kind = ACT_BLITZ; opt[k].arg = rand_blitz(i); opt[k].target = 0xff; }
            break;
        case BATTLE_CMD_RAGE:
            if (mt) ok[k] = FALSE;
            else { opt[k].kind = ACT_RAGE; opt[k].arg = rand_rage(i); opt[k].target = 0xff; }
            break;
        case BATTLE_CMD_DANCE:
            if (mt || !known_dances) ok[k] = FALSE;
            else { opt[k].kind = ACT_DANCE; opt[k].arg = rand_dance(i); opt[k].target = 0xff; }
            break;
        default: ok[k] = FALSE;
        }
    }
    u8 n = 0;
    for (u16 k = 0; k < 5; k++) n += ok[k];
    s16 y = rnd(n);
    Action a = opt[4];
    for (s16 k = 4; k >= 0; k--) if (ok[k] && --y < 0) { a = opt[k]; break; }
    if (a.kind == ACT_ROW || a.kind == ACT_DANCE || a.kind == ACT_BLITZ || a.kind == ACT_SWDTECH || a.kind == ACT_RAGE) { cl_add_cmd(&a); return; }
    a = rand_target(a);
    if (a.kind == ACT_SPELL && (SP_PROP(a.arg)[0] & 0x0c)) a.target = 0xff;
    cl_add_cmd(&a);
}

COLD_OS static bool gau_appears(void)
{
    if (gau_pty == 0xff || !(battle_11e4 & 1)) return FALSE;
    battle_11e4 &= ~1;
    if (rand8() >= 0xa0) return FALSE;
    u16 alive = 0;
    for (u16 i = 0; i < npty; i++) alive += pty_hp(i);
    if (!(battle_vars[13] & 2) && alive < 2) return FALSE;
    gau_enemy = TRUE;
    for (u16 i = 0; i < npty; i++) if (pty_alive(i) && !(jumping >> i & 1)) cl_clear(i);
    if (menu_open) close_menu();
    cl_link(&FL->imm, &(Action) { TRUE, gau_pty, ACT_EVENT, 27, FALSE, 0, 0 });
    return TRUE;
}

static void exec_ai(u8 e, bool retal)
{
    if (e < 4) { ai_exec(e, retal); if (retal) pty[e].retal_from = 0xff; return; }
    u8 i = e - 4;
    if (!retal && (btl_ent[e].st[1] & (ST2_CONFUSE | ST2_BERSERK))) rand_monster_action(i);
    else ai_exec(e, retal);
    if (retal) mon[i].retal_from = 0xff;
}

static void end_turn(u8 e)
{
    FL->st[e] = FS_IDLE;
    FL->aw_dur[e] = 0xff;
    FL->aw_ctr[e] = 0;
    if (e < 4) { pty[e].atb = 0; pty[e].ready = FALSE; }
    else mon[e - 4].atb = 0;
}

COLD_OS static __attribute__((noinline)) void jump_up(u8 e)
{
    const Action *h = &FL->cl[FL->head[e]];
    Pty *p = &pty[e];
    u16 tg = 0;
    if (!h->target_party && h->target < nmon && mon_up(h->target)) tg = 1 << (4 + h->target);
    else if (h->target_party && h->target < npty) tg = 1 << pty[h->target].slot;
    for (u16 m = 0; m < nmon && !tg; m++) if (mon_up(m)) tg = 1 << (4 + m);
    if (!tg) tg = 1 << p->slot;
    jumping |= 1 << e;
    btl_ent[e].st[3] |= ST4_HIDE;
    anim_live = TRUE;
    btl_play_cmd(280, p->slot, tg, FALSE);
    anim_live = FALSE;
    BtlChar *b = &btl_chars[p->slot];
    b->frame = b->action = 0;
    b->off_x = b->off_y = b->anim_off_x = b->jump = 0;
    b->hidden = TRUE;
}

COLD_OS static __attribute__((noinline)) void jump_ground(u8 who)
{
    if (!(jumping & (0x11 << who))) return;
    bool dies = jumping & (0x10 << who);
    jumping &= ~(0x11 << who);
    btl_ent[who].st[3] &= ~ST4_HIDE;
    BtlChar *b = &btl_chars[pty[who].slot];
    b->hidden = FALSE;
    b->off_x = b->off_y = b->anim_off_x = b->jump = 0;
    if (dies) { btl_self_status(who, 7, TRUE); sync_from_core(); if (!menu_open) refresh_window(); }
}

COLD_OS static __attribute__((noinline)) void mon_jump_up(u8 i)
{
    btl_ent[ENT_MON(i)].st[3] |= ST4_HIDE;
    mon_flash_prep(i);
    for (u16 f = 1; f < 24; f++) {
        if (f <= 14 && (f & 3) == 2) mon_flash(i, !(f & 4));
        if (f == 14) flash_pal_off();
        scene_frame();
    }
    anim_live = TRUE;
    btl_play_cmd(295, 0x84 + i, 1 << (4 + i), FALSE);
    anim_live = FALSE;
    mon_air |= 1 << i;
    draw_monster(i, FALSE);
    btl_mon_jump(i, 0, 0, FALSE);
}
static void mon_ground(u8 i)
{
    mon_air &= ~(1 << i);
    btl_ent[ENT_MON(i)].st[3] &= ~ST4_HIDE;
    draw_monster(i, mon[i].alive && !mon[i].hidden);
}

COLD_OS static __attribute__((noinline)) void jump_land(const Action *a, Action *out)
{
    u8 who = a->who, hand, n;
    BtlEnt *e = &btl_ent[who];
    *out = *a;
    if (!(a->arg & 0x80)) {
        hand = !e->atk[1] ? 0 : !e->atk[0] ? 1 : btl_rand() & 1;
        n = 0;
        if (e->relic1 & 0x80) { u8 r = btl_rand(); n = r < 0x10 ? 3 : r < 0x40 ? 2 : 1; }
        e->st[3] &= ~ST4_HIDE;
        out->arg = 0x80 | hand << 2 | n;
    } else {
        hand = a->arg >> 2 & 1;
        n = a->arg & 3;
        *out = rand_target((Action) { TRUE, who, ACT_JUMP, a->arg, FALSE, 0xff, 0 });
    }
    btl_fight_hand = hand;
    if (n) cl_link(&FL->imm, &(Action) { TRUE, who, ACT_JUMP, 0x80 | hand << 2 | (n - 1), FALSE, 0xff, 0 });
}

static void queue_action(u8 e)
{
    if (FL->aw_dur[e] == 0xff) FL->aw_dur[e] = 0;
    btl_ent[e].aa1 &= ~0x02;
    btl_ent[e].retal_flags &= ~0x05;
    if (e >= 4 && FL->head[e] == 0xff) cl_link(&FL->head[e], &(Action) { FALSE, e - 4, ACT_RANDOM, 0, FALSE, 0, 0 });
    else if (e < 4 && pty[e].ai) exec_ai(e, FALSE);
    else if (FL->head[e] != 0xff && e < 4)
        for (u8 y = FL->head[e]; ; y = FL->link[y]) { cmd_delay(e, &FL->cl[y]); if (FL->link[y] == y) break; }
    else if (btl_ent[e].st[2] & ST3_DANCE)
        cl_add_cmd(&(Action) { TRUE, e, ACT_DANCE, rand_dance(e), FALSE, 0xff, 0 });
    else if (btl_ent[e].st[3] & ST4_RAGE)
        cl_add_cmd(&(Action) { TRUE, e, ACT_RAGE, rand_rage(e), FALSE, 0xff, 0 });
    else if (e < 4) rand_char_action(e);
    if (e < 4 && FL->head[e] != 0xff && FL->cl[FL->head[e]].kind == ACT_JUMP && !(FL->cl[FL->head[e]].arg & 0x80)) jump_up(e);
    if (e >= 4 && FL->head[e] != 0xff && FL->cl[FL->head[e]].kind == ACT_JUMP) mon_jump_up(e - 4);
    FL->st[e] = FS_COUNT;
}

static void exec_action(u8 e)
{
    FL->acting = 0xff;
    while (FL->head[e] != 0xff && FL->cl[FL->head[e]].kind == ACT_RANDOM) {
        cl_take(&FL->head[e]);
        exec_ai(e, FALSE);
    }
    if (e >= 4 && FL->head[e] != 0xff && FL->cl[FL->head[e]].kind == ACT_JUMP && !(mon_air >> (e - 4) & 1)) {
        FL->aw_ctr[e] = 0;
        aw_push(e);
        return;
    }
    u8 k = cl_take(&FL->head[e]);
    Action a = FL->cl[k & (CL_N - 1)];
    if (FL->head[e] != 0xff) FL->acting = e;
    else {
        end_turn(e);
        if (k != 0xff) menus_shut = FALSE;
    }
    if (k != 0xff) run_action(&a, FALSE);
}

static void exec_retal(u8 e)
{
    FL->retaling = 0xff;
    FL->counter = TRUE;
    while (FL->retal[e] != 0xff && FL->cl[FL->retal[e]].kind == ACT_RANDOM) {
        cl_take(&FL->retal[e]);
        exec_ai(e, TRUE);
    }
    FL->counter = FALSE;
    u8 k = cl_take(&FL->retal[e]);
    Action a = FL->cl[k & (CL_N - 1)];
    if (FL->retal[e] != 0xff) FL->retaling = e;
    if (k != 0xff) run_action(&a, TRUE);
}

static void terra_magic(u8 who)
{
    if (pty[who].ch != 0 || !(battle_vars[12] & 0x02)) return;
    battle_vars[12] &= ~0x02;
    cl_link(&FL->imm, &(Action) { TRUE, who, ACT_EVENT, 6, FALSE, 0, 0 });
    btl_undodge = TRUE;
}

static void check_retal(void)
{
    if (btl_retort_hit && !act_counter)
        for (u16 i = 0; i < npty; i++) {
            if (!(btl_retort_hit >> i & 1) || !pty_alive(i) || FL->retal[i] != 0xff) continue;
            u8 f = btl_retort_from[i];
            FL->counter = TRUE;
            cl_add(&(Action) { TRUE, i, ACT_SWDTECH, ATK_RETORT - 0x55, f < 4, f < 4 ? f : f - 4, 0 });
            FL->counter = FALSE;
        }
    u8 dog = btl_dog;
    if (dog < npty && btl_dog_from >= 4 && !act_counter && !(btl_retort_hit & (1 << dog)) &&
        !pty[dog].ai_retal && FL->retal[dog] == 0xff && (btl_res.hit & BTL_MASK(dog))) {
        u8 r = btl_rand();
        if (r & 1) {
            FL->counter = TRUE;
            cl_add(&(Action) { TRUE, dog, ACT_SPELL, 0xfc + ((r >> 1) & 1), FALSE, btl_dog_from - 4, 0 });
            FL->counter = FALSE;
        }
    }
    btl_dog = 0xff;
    btl_retort_hit = 0;
    for (u16 i = 0; i < npty; i++) {
        if (pty[i].retal_from == 0xff) continue;
        bool dead = !pch(i)->hp;
        if ((act_counter && !dead) || FL->retal[i] != 0xff || pty[i].gone) { pty[i].retal_from = 0xff; continue; }
        FL->counter = TRUE;
        cl_add(&(Action) { TRUE, i, ACT_RANDOM, 0, FALSE, 0, 0 });
        FL->counter = FALSE;
    }
    for (u16 i = 0; i < nmon; i++) {
        Mon *m = &mon[i];
        u8 e = ENT_MON(i);
        if (m->retal_from == 0xff) continue;
        if (m->d->ai[m->d->ai_retal] == AI_END) { m->retal_from = 0xff; continue; }
        if ((m->alive && m->hp && act_counter) || (!m->alive && m->hp) || FL->retal[e] != 0xff) { m->retal_from = 0xff; continue; }
        FL->counter = TRUE;
        cl_add(&(Action) { FALSE, i, ACT_RANDOM, 0, FALSE, 0, 0 });
        FL->counter = FALSE;
    }
}

static bool flow_busy(void)
{
    return FL->imm != 0xff || FL->retaling != 0xff || FL->retq_r != FL->retq_w;
}

static void battle_step(void)
{
    if (FL->imm != 0xff) {
        u8 k = cl_take(&FL->imm);
        Action a = FL->cl[k];
        run_action(&a, TRUE);
        return;
    }
    if (FL->retaling != 0xff) { exec_retal(FL->retaling); return; }
    if (FL->retq_r != FL->retq_w) {
        u8 e = FL->retq[FL->retq_r++ & (QN - 1)];
        if (FL->retal[e] != 0xff) exec_retal(e);
        return;
    }
    for (u16 i = 0; i < nmon; i++)
        if (mon[i].alive && !mon[i].hp && (FL->retal[ENT_MON(i)] == 0xff || mon[i].hidden ||
                                           (btl_ent[ENT_MON(i)].st[3] & ST4_HIDE))) {
            memset(&act, 0, sizeof(act));
            act.who = i;
            death_sweep = acting = TRUE;
            phase = 2; phase_t = 0; back_n = 0;
            return;
        }
    while (FL->awq_r != FL->awq_w) {
        u8 e = FL->awq[FL->awq_r++ & (QN - 1)];
        if (FL->st[e] == FS_AWQ) { queue_action(e); return; }
    }
    if (FL->acting != 0xff) { exec_action(FL->acting); return; }
    while (FL->actq_r != FL->actq_w) {
        u8 e = FL->actq[FL->actq_r++ & (QN - 1)];
        if (FL->st[e] == FS_ACTQ) { exec_action(e); return; }
    }
    end_hold = FALSE;
}

static u8 status_icon(const u8 *st)
{
    return (st[1] & ST2_SLEEP) ? 6 : (st[1] & ST2_CONFUSE) ? 2 : (st[1] & ST2_BERSERK) || (st[3] & ST4_RAGE) ? 4 :
           (st[0] & ST1_POISON) ? 1 : (st[0] & ST1_BLIND) ? 3 : (st[1] & ST2_SILENCE) ? 5 : 0;
}

static u16 draw_status_icon(u16 n, u8 k, u8 s, bool mt, u8 pose, s16 x, s16 y)
{
    static const s8 off[2][6][2] = { { { 0, -8 }, { 0, -8 }, { -1, -6 }, { 0, -8 }, { -8, -8 }, { -16, -8 } },
                                     { { 0, -3 }, { 0, -3 }, { -1, -1 }, { 0, -3 }, { -8, -3 }, { -16, -3 } } };
    static const u8 flip_x[6] = { 0, 0, 2, 0, 16, 32 };
    if (n >= 64) return n;
    u8 key = (k - 1) << 2 | ((game_frame >> 3) & 3);
    if (icon_shown[s] != key) {
        VDP_loadTileData(&status_icon_tiles[key * 32], T_STATUS + s * 4, 4, DMA_QUEUE);
        icon_shown[s] = key;
    }
    bool kneel = (pose & ~0x40) == 0x09, fl = pose & 0x40;
    s16 sx = x + off[kneel][k - 1][0] + (fl ? flip_x[k - 1] : 0);
    s16 sy = y + off[kneel][k - 1][1] - (mt ? 12 : 0);
    if (sy > 0x97) sy = 0x97;
    VDP_setSpriteFull(n, sx, sy, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL0, 0, 0, fl != 0, T_STATUS + s * 4), n + 1);
    return n + 1;
}

#define echo_h ((VDPSprite (*)[2])(BATTLE_SCRATCH + SCR_ECHO))
_Static_assert(SCR_ECHO >= 1536 + 2 * 6 * 32 && SCR_ECHO + 8 * 2 * sizeof(VDPSprite) <= DISSOLVE_BUF, "echo_h: after GAUGE_TPL");
static u16 draw_echo(u16 n0, u16 n)
{
    if (n - n0 < 2) return n;
    if (!(game_frame & btl_echo_mask)) {
        for (u16 k = 7; k; k--) { echo_h[k][0] = echo_h[k - 1][0]; echo_h[k][1] = echo_h[k - 1][1]; }
        echo_h[0][0] = vdpSpriteCache[n0]; echo_h[0][1] = vdpSpriteCache[n0 + 1];
        if (btl_echo_n < 8) btl_echo_n++;
    }
    for (u16 k = game_frame & 1; k < btl_echo_n && n < 63; k += 2)
        for (u16 j = 0; j < 2; j++) { vdpSpriteCache[n] = echo_h[k][j]; vdpSpriteCache[n].link = n + 1; n++; }
    return n;
}

static u16 draw_condemn_num(u16 n, u8 c, bool mt, u8 pose, s16 x, s16 y)
{
    if (n >= 62) return n;
    u8 v = c - 1, t = 0;
    while (v >= 10) { v -= 10; t++; }
    if ((pose & ~0x40) == 0x09) y += 5;
    y -= 8 + (mt ? 12 : 0);
    if (y > 0x97) y = 0x97;
    VDP_setSpriteFull(n, x, y, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(PAL0, 1, 0, 0, T_DIGIT + t), n + 1);
    VDP_setSpriteFull(n + 1, x + 8, y, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(PAL0, 1, 0, 0, T_DIGIT + v), n + 2);
    return n + 2;
}

#include "status_icons.h"
_Static_assert(UI_SHADOW == 1 && UI_TEXT == 2 && UI_GREY == 9, "tools/gfx/status_icons.py status_icon_tile's colours");
#define BTL_VBLANK(call) do { BP_VBLANK(call); if (frames_want >= 0) battle_frames(frames_want); txt_vbl(); } while (0)
#define T_PSTAT (T_DIGIT + 10)
u32 pst_idle(const u8 *st, const u32 *key, u32 n);
static u16 pst_draw(u16 n)
{
    bool tick = !(game_frame & 63);
    if (!tick && !pst_has && pst_idle(btl_ent[0].st, pst_key, npty)) return n;
    for (u16 i = 0; i < npty && n < 64; i++) {
        if (pane_hide >> i & 1) continue;
        const u8 *st = btl_ent[i].st;
        if (st[0] & ST1_DEAD) continue;
        u32 kk = (u32)st[0] << 24 | (u32)st[1] << 16 | st[2] << 8 | st[3];
        u8 k = pst_k[i];
        if (kk != pst_key[i] || tick) {
            pst_key[i] = kk;
            u8 next = 0xff, c = k;
            bool on = FALSE;
            for (u16 j = 1; j <= STATUS_ICONS; j++) {
                if (++c == STATUS_ICONS) c = 0;
                u8 b = status_icon_bit[c];
                if (st[b >> 6] & (1 << (b & 7))) { if (next == 0xff) next = c; if (c == k) on = TRUE; }
            }
            if (next == 0xff) { pst_has &= ~(1 << i); continue; }
            pst_has |= 1 << i;
            if (!on || tick) pst_k[i] = k = next;
        } else if (!(pst_has >> i & 1)) continue;
        if (pst_loaded[i] != k) {
            VDP_loadTileData(status_icon_tile[k], T_PSTAT + i, 1, DMA_QUEUE);
            pst_loaded[i] = k;
        }
        VDP_setSpriteFull(n, CANVAS_X + 144, CANVAS_Y + SLINE(pane_row(i)), SPRITE_SIZE(1, 1),
                          TILE_ATTR_FULL(PAL0, 1, 0, 0, T_PSTAT + i), n + 1);
        n++;
    }
    return n;
}

static inline __attribute__((always_inline)) u16 glow(u16 col, u16 t)
{
    u16 d = (t & 0x3c) >> 1;
    if (t & 0x40) d = 31 - d;
    s16 r = (col & 31) - d, g = ((col >> 5) & 31) - d, b = (col >> 10) - d;
    return (r > 0 ? r : 0) | (g > 0 ? g : 0) << 5 | (b > 0 ? b : 0) << 10;
}

u32 status_same(const u8 *st, u32 n, u32 *kept);
_Static_assert(sizeof(BtlEnt) == 88 && offsetof(BtlEnt, condemn) - offsetof(BtlEnt, st) == 28 && offsetof(BtlEnt, st) - offsetof(BtlEnt, max_hp) == 8, "pty_draw.s E_*");
_Static_assert(offsetof(Pty, dx) == 8 && offsetof(Pty, dy) == 10 && offsetof(Pty, gone) == 14 && offsetof(Pty, hit) == 15 &&
               offsetof(Pty, slot) == 45 && offsetof(Pty, row_walk) == 48 && sizeof(Pty) == 50, "pty_draw.s P_*");
_Static_assert(offsetof(Char, hp) == 10 && offsetof(Char, max_hp) == 12 && sizeof(Char) == 38, "pty_draw.s H_*");
_Static_assert(offsetof(BtlChar, pos_x) == 6 && offsetof(BtlChar, pos_y) == 8 && offsetof(BtlChar, off_x) == 10 &&
               offsetof(BtlChar, off_y) == 12 && offsetof(BtlChar, anim_off_x) == 14 && offsetof(BtlChar, jump) == 16 &&
               offsetof(BtlChar, frame) == 22 && offsetof(BtlChar, action) == 23 && offsetof(BtlChar, counter) == 24 &&
               offsetof(BtlChar, hidden) == 26 && offsetof(BtlChar, mt_anim) == 28 && offsetof(BtlChar, vflip) == 29 &&
               sizeof(BtlChar) == 30, "pty_draw.s B_*");
static void status_pals(void)
{
    if (DBGV(battle_test_st[4]) && DBGV(battle_test_st[4]) <= npty) {
        BtlEnt *te = &btl_ent[DBGV(battle_test_st[4]) - 1];
        memcpy(te->st, (const u8 *)DBGV(battle_test_st), 4);
        if ((te->st[1] & ST2_CONDEMNED) && !te->condemn) te->condemn = 30;
        battle_test_st[4] = 0;
    }
    extern u8 btl_imp_gfx, btl_morph_gfx; extern bool btl_anim_on;
    #define SP_GLOBALS ((u32)(btl_time_stop | btl_anim_on << 1) << 24 | (u32)btl_imp_gfx << 16 | (u32)btl_morph_gfx << 8 | obj_pal_gen)
    static u32 same[8], same_g;
    static u8 same_n;
    if (status_same(btl_ent[0].st, npty, same) && same_n == npty && same_g == SP_GLOBALS) return;
    static const u16 col[6] = { 0x6a60, 0x031f, 0x0b64, 0x7c1f, 0x001a, 0x7fff };
    static const u8 bit[6] = { ST3_REFLECT, ST3_SAFE, ST3_SHELL, ST3_STOP, ST3_HASTE, ST3_SLOW };
    static const u16 petrify_pal[11] = { 0x0842, 0x6b5a, 0x18c6, 0x4210, 0x294a, 0x6b5a, 0x4e73, 0x6318, 0x3def, 0x4e73, 0x294a };
    static const u16 frozen_pal[11] = { 0x44c6, 0x7fff, 0x3c60, 0x7ef7, 0x7dad, 0x7fff, 0x7f18, 0x7e52, 0x7d8c, 0x7e52, 0x7d29 };
    for (u16 i = 0; i < npty; i++) {
        static const u16 skin[3][2] = { { 0x7edb, 0x4dd3 }, { 0x3af5, 0x3210 }, { 0x013f, 0x001f } };
        const u8 *st = btl_ent[i].st;
        u8 shown[4] = { 0, 0, 0, 0 };
        if (btl_time_stop) { shown[0] = st[0] & (ST1_IMP | ST1_VANISH | ST1_MAGITEK); st = shown; }
        u8 ch = pty[i].ch;
        if (SW->pty >> i & 1) { sp_key[i] = 0xffffffff; continue; }
        {
            if (!btl_anim_on) btl_imp_gfx = (btl_imp_gfx & ~(1 << i)) | ((st[0] & ST1_IMP) ? 1 << i : 0);
            u8 bit = 1 << pty[i].slot;
            if (!btl_anim_on) btl_morph_gfx = (btl_morph_gfx & ~bit) | ((st[3] & ST4_MORPH) ? bit : 0);
            obj_status_sheet(ch, (btl_imp_gfx >> i & 1) ? 1 : (btl_morph_gfx & bit) ? 2 : 0);
        }
        bool van = (st[0] & ST1_VANISH) != 0;
        if (van != (vanish_shown >> i & 1)) {
            vanish_shown ^= 1 << i;
            vanish_t[i] = 60;
            obj_status_vanish(ch, van);
        }
        if (vanish_t[i]) {
            vanish_t[i]--;
            obj_status_recolour(ch, NULL);
            obj_status_outline(ch, glow(0x7fff, (vanish_t[i] >> 2) * 8 + 0x40));
            obj_status_skin(ch, 0xffff, 0xffff);
            sp_key[i] = 0xffffffff;
            continue;
        }
        u32 key = (u32)st[0] | (u32)st[1] << 8 | (u32)st[3] << 16 | (u32)(pch(i)->hp != 0) << 24;
        if (sp_key[i] == key && sp_st3[i] == st[2] && sp_ch[i] == ch && sp_gen == obj_pal_gen && !sp_glow[i]) continue;
        sp_key[i] = key; sp_st3[i] = st[2]; sp_ch[i] = ch;
        u16 c = 0xffff;
        bool stone = st[0] & ST1_PETRIFY;
        obj_status_recolour(ch, stone ? petrify_pal : (st[3] & ST4_FROZEN) ? frozen_pal : NULL);
        s16 sk = stone ? -1 : (st[0] & ST1_POISON) ? 0 : (st[0] & ST1_ZOMBIE) ? 1 : (st[1] & ST2_BERSERK) ? 2 : -1;
        if (pch(i)->hp && !stone && sk < 0)
            for (u16 k = 0; k < 6; k++)
                if (st[2] & bit[k]) { c = glow(col[k], game_frame + pty[i].slot * 8); break; }
        sp_glow[i] = c != 0xffff;
        obj_status_outline(ch, c);
        obj_status_skin(ch, sk >= 0 ? skin[sk][0] : 0xffff, sk >= 0 ? skin[sk][1] : 0xffff);
    }
    sp_gen = obj_pal_gen;
    same_g = SP_GLOBALS;
    same_n = npty;
    for (u16 i = 0; i < npty; i++) if (sp_glow[i] | vanish_t[i] || sp_key[i] == 0xffffffff) same_n = 0;
}
