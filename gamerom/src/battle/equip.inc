static u8 hand_flags(u8 id)
{
    if (id == 0xff) return 0;
    u8 t = item_prop[id * 30] & 7;
    return t == 1 ? 0x10 : t == 3 ? 0x08 : 0;
}

static bool hand_can(u8 id)
{
    if (!hand_flags(id)) return FALSE;
    const Char *c = pch(cur_actor);
    u16 mask = item_prop[id * 30 + 1] | item_prop[id * 30 + 2] << 8;
    return c->actor < 16 && (mask >> c->actor & 1);
}

static bool hands_ok(u8 id, u8 other)
{
    if (id == 0xff || other == 0xff) return TRUE;
    if (btl_ent[cur_actor].relic4 & 0x10)
        return !(hand_flags(id) & 0x08) || !(hand_flags(other) & 0x08);
    return (hand_flags(id) | hand_flags(other)) == 0x18;
}

static void hands_changed(void)
{
    btl_core_reequip(cur_actor, pch(cur_actor));
}

static void hand_from_row(u8 k)
{
    Char *c = pch(cur_actor);
    u8 *hand = eq_held == 1 ? &c->weapon : &c->shield, other = eq_held == 1 ? c->shield : c->weapon;
    u8 id = (items[k] == 0xff || !item_qty[k]) ? 0xff : items[k];
    if ((id != 0xff && !hand_can(id)) || !hands_ok(id, other)) {
        sfx_menu(SFX_ERROR);
    } else {
        sfx_menu(SFX_CONFIRM);
        u8 old = *hand;
        if (old == id) *hand = 0xff;
        else {
            *hand = id;
            if (id != 0xff && !--item_qty[k]) items[k] = 0xff;
        }
        add_item(old);
        hands_changed();
    }
    eq_held = 0;
    draw_menu();
}

static bool equip_input(u16 pressed)
{
    u8 *x = &eq_x[cur_actor];
    if (pressed & BUTTON_RIGHT) {
        sfx_menu(SFX_CURSOR);
        if (*x == 1) { *x = 0; eq_win = FALSE; draw_menu(); return FALSE; }
        *x = 1;
    } else if (pressed & BUTTON_LEFT) {
        if (*x) { sfx_menu(SFX_CURSOR); *x = 0; }
    } else if (pressed & BUTTON_DOWN) {
        *x = 0; sfx_menu(SFX_CURSOR); eq_win = FALSE; draw_menu(); return FALSE;
    }
    if (pressed & BTN_CONFIRM) {
        if (char_prop_tbl[pch(cur_actor)->actor * 22 + 21] & 0x10) sfx_menu(SFX_ERROR);
        else if (!eq_held) { sfx_menu(SFX_CONFIRM); eq_held = *x + 1; }
        else if (eq_held == *x + 1) { sfx_menu(SFX_CONFIRM); eq_held = 0; }
        else {
            Char *c = pch(cur_actor);
            u8 t = c->weapon; c->weapon = c->shield; c->shield = t;
            sfx_menu(SFX_CONFIRM); eq_held = 0; hands_changed(); draw_menu();
        }
    }
    if (pressed & BUTTON_B) { sfx_menu(SFX_CONFIRM); eq_held = 0; }
    return FALSE;
}

static void rage_fill(void)
{
    u8 v[8];
    rage_view(rage_top * 2, v);
    for (u16 k = 0; k < 8; k++) { menu_kind[k] = v[k] == 0xff ? ACT_NONE : ACT_RAGE; menu_arg[k] = v[k]; }
}
static void rage_begin(void)
{
    rage_top = cmem[cur_actor].rage[0];
    menu_sel = cmem[cur_actor].rage[1];
    rage_fill();
    menu_n = 8;
    menu_off = 0;
    menu_grid = rage_list = TRUE;
    menu_state = MS_SUB;
    draw_menu(); sfx_menu(SFX_CONFIRM);
}
static bool rage_update(u16 pressed)
{
    bool scrolled = FALSE;
    if (pressed & (BUTTON_LEFT | BUTTON_RIGHT)) { menu_sel ^= 1; sfx_menu(SFX_CURSOR); }
    if (pressed & BUTTON_UP) {
        if (menu_sel >= 2) menu_sel -= 2;
        else if (rage_top) { rage_top--; scrolled = TRUE; }
        sfx_menu(SFX_CURSOR);
    }
    if (pressed & BUTTON_DOWN) {
        if (menu_sel < 6) menu_sel += 2;
        else if (rage_top < RAGE_MAX) { rage_top++; scrolled = TRUE; }
        sfx_menu(SFX_CURSOR);
    }
    if (scrolled) { rage_fill(); draw_menu(); }
    if (pressed & BUTTON_B) { sfx_menu(SFX_CANCEL); open_menu(cur_actor); return FALSE; }
    if (!(pressed & BTN_CONFIRM)) return FALSE;
    if (menu_kind[menu_sel] == ACT_NONE) { sfx_menu(SFX_ERROR); return FALSE; }
    pending = (Action) { TRUE, cur_actor, ACT_RAGE, menu_arg[menu_sel], FALSE, 0, 0 };
    return target_begin(TG_ONE_SIDE);
}

static bool menu_update(u16 pressed)
{
    if (DBGV(battle_autoplay) == 3 && ap_drive) return ap_press();
    if (DBGV(battle_autoplay) && menu_state == MS_CMD) {
        bool r = autoplay_choose();
        if (r) ap_boots();
        return r;
    }
    cur_note();
    if (menu_state == MS_BLITZ) return blitz_update(pressed);
    if (menu_state == MS_TARGET) {
        if ((tgt_flags & (TG_INIT | TG_MANUAL)) == 0x08 && !target_party && btl_type == 2 &&
            (pressed & (BUTTON_LEFT | BUTTON_RIGHT))) {
            u8 want = (pressed & BUTTON_LEFT) ? 1 : 2;
            if (mon_side(target_sel) != want)
                for (u16 i = 0; i < nmon; i++)
                    if (mon_ok(i) && mon_side(i) == want) { sfx_menu(SFX_CURSOR); target_sel = i; target_all = TRUE; break; }
        }
        if (no_target()) {
            menu_state = menu_grid ? MS_SUB : MS_CMD;
            draw_menu(); return FALSE;
        }
        if (tgt_flags & TG_MANUAL) {
            bool lr = (pressed & (BUTTON_Y | BUTTON_Z)) || ((PAD() & BUTTON_A) && (pressed & (BUTTON_LEFT | BUTTON_RIGHT)));
            if (lr) {
                sfx_menu(SFX_CURSOR);
                if (tgt_flags & TG_MULTI) {
                    target_all = !target_all;
                    if (!target_all && !target_party && !mon_ok(target_sel)) { s16 m = mon_rightmost(); if (m >= 0) target_sel = m; }
                }
            } else if (pressed & (BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT)) {
                sfx_menu(SFX_CURSOR);
                tgt_moved = TRUE;
                target_move((pressed & BUTTON_UP) ? 0 : (pressed & BUTTON_DOWN) ? 1 : (pressed & BUTTON_LEFT) ? 2 : 3);
            }
        }
        if (pressed & BUTTON_B) {
            menu_state = menu_grid ? MS_SUB : MS_CMD;
            draw_menu(); sfx_menu(SFX_CANCEL); return FALSE;
        }
        if (pressed & BTN_CONFIRM) {
            target_take();
            sfx_menu(SFX_CONFIRM);
            return TRUE;
        }
        return FALSE;
    }
    if (menu_items && eq_win) return equip_input(pressed);
    if (menu_items && throw_list) {
        u16 n = thr_count(), at = item_top + menu_sel;
        if ((pressed & BUTTON_UP) && at) {
            if (menu_sel) menu_sel--; else { item_top--; draw_menu(); }
            sfx_menu(SFX_CURSOR);
        }
        if ((pressed & BUTTON_DOWN) && at + 1 < n) {
            if (menu_sel < 3) menu_sel++; else { item_top++; draw_menu(); }
            sfx_menu(SFX_CURSOR);
        }
        if (pressed & BUTTON_B) { sfx_menu(SFX_CANCEL); open_menu(cur_actor); return FALSE; }
        if (!(pressed & BTN_CONFIRM)) return FALSE;
        u8 k = thr_at(item_top + menu_sel);
        if (k == 0xff) { sfx_menu(SFX_ERROR); return FALSE; }
        return item_target(ACT_THROW, items[k]);
    }
    if (menu_items) {
        if (pressed & BUTTON_UP) {
            if (menu_sel) menu_sel--;
            else if (item_top) { item_top--; draw_menu(); }
            else { eq_x[cur_actor] = 0; eq_win = TRUE; draw_menu(); }
            sfx_menu(SFX_CURSOR);
        }
        if (pressed & BUTTON_DOWN) {
            if (menu_sel < 3) menu_sel++;
            else if (item_top < 255 - 4) { item_top++; draw_menu(); }
            sfx_menu(SFX_CURSOR);
        }
        if (pressed & BUTTON_B) { sfx_menu(SFX_CANCEL); open_menu(cur_actor); return FALSE; }
        if (!(pressed & BTN_CONFIRM)) return FALSE;
        u8 k = item_top + menu_sel;
        if (eq_held) { hand_from_row(k); return FALSE; }
        if (!item_usable(k)) { sfx_menu(SFX_ERROR); return FALSE; }
        return item_target(ACT_ITEM, items[k]);
    }
    if (rage_list) return rage_update(pressed);
    if (summon_win && (pressed & (BUTTON_DOWN | BUTTON_RIGHT))) {
        summon_win = FALSE;
        magic_fill(); draw_menu(); sfx_menu(SFX_CURSOR);
        return FALSE;
    } else if (summon_win) ;
    else if (magic_list && !lore_list && (pressed & BUTTON_UP) && magic_top == 0 && menu_sel < 2 && summon_ok(cur_actor)) {
        summon_win = TRUE;
        menu_kind[0] = ACT_SPELL; menu_arg[0] = ATK_FIRST_GENJU + pch(cur_actor)->esper;
        menu_n = 1; menu_off = 0; menu_sel = 0;
        draw_menu(); sfx_menu(SFX_CURSOR);
        return FALSE;
    } else if (magic_list && (pressed & (BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT))) {
        u8 at = magic_top * 2 + menu_sel, rows = (magic_all_n + 1) / 2;
        s16 to = at;
        if (pressed & BUTTON_UP) to = at >= 2 ? at - 2 : at;
        else if (pressed & BUTTON_DOWN) { if ((at >> 1) + 1 < rows) to = at + 2 < magic_all_n ? at + 2 : magic_all_n - 1; }
        else if (pressed & BUTTON_LEFT) to = at & 1 ? at - 1 : at;
        else if (at + 1 < magic_all_n && !(at & 1)) to = at + 1;
        if (to != at) {
            u8 r = to >> 1, top = magic_top;
            if (r < magic_top) magic_top = r;
            else if (r >= magic_top + MAGIC_ROWS) magic_top = r - MAGIC_ROWS + 1;
            if (magic_top != top) { magic_fill(); draw_menu(); }
            menu_sel = to - magic_top * 2;
            sfx_menu(SFX_CURSOR);
        }
    } else if (menu_grid) {
        s16 step = (pressed & BUTTON_UP) ? -2 : (pressed & BUTTON_DOWN) ? 2 : (pressed & BUTTON_LEFT) ? -1 : (pressed & BUTTON_RIGHT) ? 1 : 0;
        if (step) {
            u8 sel = menu_sel;
            for (u16 n = 0; n < menu_n; n++) {
                sel = modu(sel + menu_n + step, menu_n);
                if (menu_kind[sel] != ACT_NONE) { menu_sel = sel; break; }
            }
            sfx_menu(SFX_CURSOR);
        }
    } else {
        if (pressed & BUTTON_UP) { menu_sel = menu_sel ? menu_sel - 1 : menu_n - 1; sfx_menu(SFX_CURSOR); }
        if (pressed & BUTTON_DOWN) { menu_sel = menu_sel + 1 < menu_n ? menu_sel + 1 : 0; sfx_menu(SFX_CURSOR); }
    }
    if (menu_state == MS_CMD && (pressed & (BUTTON_LEFT | BUTTON_RIGHT)) && !magitek(cur_actor)) {
        menu_kind[0] = (pressed & BUTTON_LEFT) ? ACT_ROW : ACT_DEF;
        menu_arg[0] = 0;
        menu_n = 1;
        menu_off = 0;
        menu_state = MS_SUB; menu_sel = 0; draw_menu(); sfx_menu(SFX_CURSOR);
        return FALSE;
    }
    if (menu_state == MS_SUB && menu_n == 1 && ((menu_kind[0] == ACT_ROW && (pressed & BUTTON_RIGHT)) ||
                                                (menu_kind[0] == ACT_DEF && (pressed & BUTTON_LEFT))))
        pressed |= BUTTON_B;
    if (pressed & BUTTON_B && menu_state == MS_SUB) {
        sfx_menu(SFX_CANCEL);
        open_menu(cur_actor);
        return FALSE;
    }
    cur_note();
    if (!(pressed & BTN_CONFIRM)) return FALSE;
    u8 kind = menu_kind[menu_sel], arg = menu_arg[menu_sel];
    if ((menu_state == MS_CMD || (menu_grid && !tools_list && kind == ACT_SPELL && arg < 0xfe)) &&
        (menu_off >> menu_sel & 1)) { sfx_menu(SFX_ERROR); return FALSE; }
    if (kind == ACT_SPELL && arg == 0xff) {
        static const u8 magitek_list[8] = { SP_FIRE_BEAM, SP_BOLT_BEAM, SP_ICE_BEAM, SP_BIO_BLAST,
                                            SP_HEAL_FORCE, SP_CONFUSER, SP_XFER, SP_TEK_MISSILE };
        static const u8 others = 0x17;
        bool terra = pch(cur_actor)->actor == 0;
        for (u16 k = 0; k < 8; k++) {
            bool has = terra || (others >> k & 1);
            menu_kind[k] = has ? ACT_SPELL : ACT_NONE;
            menu_arg[k] = magitek_list[k];
        }
        menu_n = 8;
        menu_grid = TRUE;
        menu_off = 0;
        menu_state = MS_SUB; menu_sel = cmem[cur_actor].tek;
        if (menu_kind[menu_sel] == ACT_NONE) menu_sel = 0;
        draw_menu(); sfx_menu(SFX_CONFIRM);
        return FALSE;
    }
    if (kind == ACT_SPELL && (arg == 0xfe || arg == SP_LORE_LIST)) {
        lore_list = arg == SP_LORE_LIST;
        magic_all_n = lore_list ? lores_known(magic_all) : spells_known(pch(cur_actor), magic_all);
        const u8 *p = lore_list ? cmem[cur_actor].lore : cmem[cur_actor].mag;
        magic_top = p[0]; menu_sel = p[1];
        if (magic_top * 2 + menu_sel >= magic_all_n) magic_top = menu_sel = 0;
        magic_fill();
        menu_grid = magic_list = TRUE;
        text_lines(1);
        menu_state = MS_SUB; draw_menu(); sfx_menu(SFX_CONFIRM);
        return FALSE;
    }
    if (kind == ACT_DANCE && arg == 0xff) {
        for (u16 k = 0; k < 8; k++) { menu_kind[k] = (known_dances >> k & 1) ? ACT_DANCE : ACT_NONE; menu_arg[k] = k; }
        menu_n = 8;
        menu_grid = TRUE;
        menu_off = 0;
        menu_state = MS_SUB; menu_sel = cmem[cur_actor].dance;
        if (menu_kind[menu_sel] == ACT_NONE) for (menu_sel = 0; menu_kind[menu_sel] == ACT_NONE; ) menu_sel++;
        draw_menu(); sfx_menu(SFX_CONFIRM);
        return FALSE;
    }
    if (kind == ACT_RAGE && arg == 0xff) { rage_begin(); return FALSE; }
    if (kind == ACT_LEAP || kind == ACT_RUNIC || kind == ACT_MORPH || kind == ACT_REVERT) {
        pending = (Action) { TRUE, cur_actor, kind, 0, FALSE, 0, 0 };
        return target_begin(TG_ONE_SIDE);
    }
    if (kind == ACT_TOOLS && arg == 0xff) {
        u8 n = 0;
        for (u16 k = 0; k < 256 && n < 8; k++)
            if (items[k] != 0xff && item_qty[k] && !(item_prop[items[k] * 30] & 0x07)) { menu_kind[n] = ACT_TOOLS; menu_arg[n++] = items[k]; }
        for (u16 k = n; k < 8; k++) menu_kind[k] = ACT_NONE;
        menu_n = 8;
        menu_grid = tools_list = TRUE;
        menu_off = 0;
        menu_state = MS_SUB; menu_sel = cmem[cur_actor].tool < n ? cmem[cur_actor].tool : 0; draw_menu(); sfx_menu(SFX_CONFIRM);
        return FALSE;
    }
    if (kind == ACT_TOOLS) return item_target(ACT_TOOLS, arg);
    if (kind == ACT_THROW) {
        menu_items = menu_grid = throw_list = TRUE;
        item_top = cmem[cur_actor].thr[0]; menu_sel = cmem[cur_actor].thr[1];
        if (item_top + menu_sel >= thr_count()) item_top = menu_sel = 0;
        menu_state = MS_SUB; draw_menu(); sfx_menu(SFX_CONFIRM);
        return FALSE;
    }
    if (kind == ACT_NONE) { sfx_menu(SFX_ERROR); return FALSE; }
    if (kind == ACT_ROW || kind == ACT_DEF) {
        pending = (Action) { TRUE, cur_actor, kind, 0, TRUE, cur_actor, 0 };
        sfx_menu(SFX_CONFIRM);
        return TRUE;
    }
    if (kind == ACT_BLITZ) { blitz_begin(); return FALSE; }
    if (kind == ACT_SWDTECH && arg == 0xff) {
        u8 m = swdtech_known(pch(cur_actor));
        for (u16 k = 0; k < 8; k++) { menu_kind[k] = (m >> k & 1) ? ACT_SWDTECH : ACT_NONE; menu_arg[k] = k; }
        menu_n = 8;
        menu_grid = TRUE;
        menu_off = 0;
        menu_state = MS_SUB; menu_sel = cmem[cur_actor].swd;
        if (menu_kind[menu_sel] == ACT_NONE) for (menu_sel = 0; menu_sel < 7 && menu_kind[menu_sel] == ACT_NONE; ) menu_sel++;
        draw_menu(); sfx_menu(SFX_CONFIRM);
        return FALSE;
    }
    if (kind == ACT_SWDTECH) {
        pending = (Action) { TRUE, cur_actor, kind, arg, FALSE, 0xff, 0 };
        sfx_menu(SFX_CONFIRM);
        return TRUE;
    }
    if (kind == ACT_DANCE) {
        pending = (Action) { TRUE, cur_actor, kind, arg, FALSE, 0xff, 0 };
        sfx_menu(SFX_CONFIRM);
        return TRUE;
    }
    if (kind == ACT_SPELL && btl_mp_cost(cur_actor, sp_mp(arg)) > pch(cur_actor)->mp) { sfx_menu(SFX_ERROR); return FALSE; }
    if (kind == ACT_ITEM) {
        menu_items = menu_grid = TRUE;
        item_top = cmem[cur_actor].item[0]; menu_sel = cmem[cur_actor].item[1];
        menu_state = MS_SUB; draw_menu(); sfx_menu(SFX_CONFIRM);
        return FALSE;
    }
    pending = (Action) { TRUE, cur_actor, kind, arg, FALSE, 0, 0 };
    return target_begin(kind == ACT_SPELL ? magic_prop[arg][0] : kind == ACT_STEAL || kind == ACT_SKETCH || kind == ACT_POSSESS || kind == ACT_JUMP ? TG_STEAL :
                        kind == ACT_CMDATK ? cmd_atk(arg)->tg : TG_FIGHT);
}

static bool wait_stops_time(void)
{
    return CFG_WAIT && menu_open && (menu_state == MS_SUB || (menu_state == MS_TARGET && pending.kind != ACT_FIGHT));
}
