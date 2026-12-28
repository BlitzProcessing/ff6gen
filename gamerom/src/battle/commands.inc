static bool target_party;
static Action pending;

static u16 spells_known(const Char *c, u8 *list)
{
    u8 ids[54], n = 0, m = known_spells(c->actor, ids);
    for (u16 k = 0; k < m; k++) {
        u8 sp = spell_by_id(ids[k]);
        if (sp == 0xff) continue;
        if (list) list[n] = sp;
        n++;
    }
    return n;
}

static u16 lores_known(u8 *list)
{
    u8 n = 0;
    for (u16 k = 0; k < 24; k++)
        if (known_lore[k >> 3] & (1 << (k & 7))) { if (list) list[n] = ATK_FIRST_LORE + k; n++; }
    return n;
}

static bool spell_off(u8 i, u8 sp);
static void magic_fill(void)
{
    u8 at = magic_top * 2;
    menu_n = magic_all_n - at < MAGIC_ROWS * 2 ? magic_all_n - at : MAGIC_ROWS * 2;
    menu_off = 0;
    for (u16 k = 0; k < menu_n; k++) {
        menu_kind[k] = ACT_SPELL; menu_arg[k] = magic_all[at + k];
        if (spell_off(cur_actor, magic_all[at + k])) menu_off |= 1 << k;
    }
}

#define BATTLE_CMD_BLITZ 0x0a
#define ATK_FIRST_BLITZ 0x5d
#define BLITZ_N 8
#define BLITZ_CODE_N 6
#define BLITZ_WINDOW 96
#define BLITZ_HIST 8
enum { BZ_L = 1, BZ_R = 2, BZ_U = 4, BZ_D = 8, BZ_X = 16, BZ_Y = 32 };
#define BZ_A (BZ_X | BZ_Y)
static const u8 blitz_level[BLITZ_N] = { 1, 6, 10, 15, 23, 30, 42, 70 };
const u8 blitz_code[BLITZ_N][BLITZ_CODE_N] = {
    { BZ_L, BZ_R, BZ_L },
    { BZ_D, BZ_D | BZ_L, BZ_L },
    { BZ_X, BZ_Y, BZ_D, BZ_U },
    { BZ_L, BZ_D, BZ_R },
    { BZ_R, BZ_L, BZ_R, BZ_L, BZ_A },
    { BZ_U, BZ_R, BZ_D, BZ_L },
    { BZ_R, BZ_L, BZ_A, BZ_A, BZ_R, BZ_L },
    { BZ_L, BZ_U, BZ_R, BZ_D, BZ_L } };
const char *const blitz_name[BLITZ_N] = { "Pummel", "AuraBolt", "Suplex", "Fire Dance", "Mantra", "Air Blade", "Spiraler", "Bum Rush" };
extern u8 known_blitz;
static u8 bz_hist[BLITZ_HIST], bz_n;
static u16 bz_idle;
u8 blitz_known(const Char *c)
{
    u8 m = 0;
    if (c->actor != 5) return 0;
    for (u16 k = 0; k < BLITZ_N - 1; k++) if (c->level >= blitz_level[k]) m |= 1 << k;
    return m | (known_blitz & 0x80);
}
static u8 bz_mask(u16 pressed)
{
    u8 m = 0;
    if (pressed & BUTTON_LEFT) m |= BZ_L;
    if (pressed & BUTTON_RIGHT) m |= BZ_R;
    if (pressed & BUTTON_UP) m |= BZ_U;
    if (pressed & BUTTON_DOWN) m |= BZ_D;
    if (pressed & BUTTON_A) m |= BZ_X | BZ_Y;
    if (pressed & BUTTON_X) m |= BZ_X;
    if (pressed & BUTTON_Y) m |= BZ_Y;
    return m;
}
static u8 blitz_check(u8 known)
{
    for (u16 len = BLITZ_CODE_N; len; len--)
        for (u16 k = 0; k < BLITZ_N; k++) {
            if (!(known >> k & 1)) continue;
            u16 n = 0;
            while (n < BLITZ_CODE_N && blitz_code[k][n]) n++;
            if (n != len || bz_n < n) continue;
            bool ok = TRUE;
            for (u16 j = 0; j < n && ok; j++) ok = (bz_hist[bz_n - n + j] & blitz_code[k][j]) != 0;
            if (ok) return k;
        }
    return 0xff;
}
static u16 bz_icons(const u8 *steps, u16 n, u16 x, u16 y)
{
    u8 buf[12], m = 0;
    bool six = pad_six();
    for (u16 j = 0; j < n && m < 11; j++) {
        u8 s = steps[j];
        u8 ic = (s & BZ_L) ? 7 : (s & BZ_R) ? 8 : (s & BZ_U) ? 9 : (s & BZ_D) ? 10 : (s & BZ_X) && (s & BZ_Y) ? 0 :
                (s & BZ_X) ? (six ? 3 : 0) : (six ? 4 : 0);
        buf[m++] = 0xc0 + ic;
    }
    return txt_draw(x, y, buf, m);
}
#define BZ_X0 4
static void draw_blitz(void)
{
    u8 known = blitz_known(pch(cur_actor)), row = 0;
    if (!bz_lines) { bz_lines = TRUE; text_lines(2); }
    txt_fill(0, 0, TXT_W * 8, 64);
    for (u16 k = 0; k < BLITZ_N; k++) {
        if (!(known >> k & 1)) continue;
        u8 st[BLITZ_CODE_N], n = 0;
        while (n < BLITZ_CODE_N && blitz_code[k][n]) { st[n] = blitz_code[k][n] == (BZ_D | BZ_L) ? BZ_D : blitz_code[k][n]; n++; }
        if (k == 2 && !pad_six()) st[0] = st[1] = BZ_X | BZ_Y;
        txt_draw_ascii(BZ_X0, row * 8, blitz_name[k]);
        u8 c[2] = { 0x7f, 0xc0 + 2 };
        txt_draw(bz_icons(st, n, BZ_X0 + 88, row * 8), row * 8, c, 2);
        row++;
    }
    txt_flush(0, 7);
}
static void close_menu(void);
static void refresh_window(void);

void btl_ev_target(u8 arg)
{
    for (u16 i = 0; i < npty; i++) {
        if (pch(i)->actor != (arg & 0x3f)) continue;
        bool add = !(arg & 0x80);
        pty[i].gone = !add;
        if (add) btl_chars[pty[i].slot].hidden = FALSE;
        else {
            pty[i].ready = FALSE;
            if (menu_open && cur_actor == i) close_menu();
        }
    }
}
void btl_ev_menu(u8 arg)
{
    for (u16 i = 0; i < npty; i++) {
        if (pch(i)->actor != (arg & 0x3f)) continue;
        if (arg & 0x80) pane_hide |= 1 << i; else pane_hide &= ~(1 << i);
    }
    refresh_window();
}
static void open_menu(u8 i);
static void blitz_begin(void)
{
    bz_n = 0; bz_idle = 0;
    menu_state = MS_BLITZ;
    menu_grid = TRUE;
    draw_blitz();
    sfx_menu(SFX_CONFIRM);
}
static bool blitz_update(u16 pressed)
{
    if (pressed & BUTTON_B) { sfx_menu(SFX_CANCEL); open_menu(cur_actor); return FALSE; }
    if (pressed & BTN_CONFIRM) {
        u8 k = blitz_check(blitz_known(pch(cur_actor)));
        pending = (Action) { TRUE, cur_actor, ACT_BLITZ, k, FALSE, 0xff, 0 };
        sfx_menu(SFX_CONFIRM);
        return TRUE;
    }
    u8 m = bz_mask(pressed);
    if (m) {
        if (bz_n == BLITZ_HIST) { for (u16 j = 1; j < BLITZ_HIST; j++) bz_hist[j - 1] = bz_hist[j]; bz_n--; }
        bz_hist[bz_n++] = m;
        bz_idle = 0;
    } else if (bz_n && ++bz_idle >= BLITZ_WINDOW) bz_n = 0;
    return FALSE;
}
static __attribute__((noinline)) Action rand_target(Action a);
static __attribute__((noinline, optimize("Os"))) bool blitz_cmd(const Action *a, Action *out)
{
    if (a->arg >= BLITZ_N) {
        show_msg(67, 0, 0);
        return FALSE;
    }
    u8 id = ATK_FIRST_BLITZ + a->arg;
    *out = rand_target((Action) { TRUE, a->who, ACT_ATTACK, id, FALSE, 0xff, 0 });
    if (magic_prop[id][9] == 0x30 && out->target == 0xff) {
        u8 n = 0, list[MAX_MON];
        if (out->target_party) { for (u16 k = 0; k < npty; k++) if (tgt_present(TRUE, k)) list[n++] = k; }
        else {
            for (u16 k = 0; k < nmon; k++) if (tgt_present(FALSE, k) && !mon[k].untargetable && !(mon[k].d->status & 0x04)) list[n++] = k;
            if (!n) for (u16 k = 0; k < nmon; k++) if (tgt_present(FALSE, k) && !mon[k].untargetable) list[n++] = k;
        }
        if (n) out->target = list[rnd(n)];
    }
    return TRUE;
}
#define BATTLE_CMD_SWDTECH 0x07
#define BATTLE_CMD_RUNIC 0x0b
#define SWD_N 8
static const u8 swd_level[SWD_N] = { 1, 6, 12, 15, 24, 34, 44, 70 };
extern u8 known_swdtech;
extern u8 known_rage[32];
extern u8 veldt_bits[64];
extern u8 met_bits[48];
u8 swdtech_known(const Char *c)
{
    if (c->actor != 2) return 0;
    u8 m = known_swdtech;
    for (u16 k = 0; k < SWD_N; k++) if (c->level >= swd_level[k]) m |= 1 << k;
    return m;
}
static u8 swd_count(u8 i) { u8 m = swdtech_known(pch(i)), n = 0; while (m) { n += m & 1; m >>= 1; } return n; }
static __attribute__((noinline)) bool swd_cmd(const Action *a, Action *out)
{
    u8 lv = a->arg & 7, pass = a->arg >> 4 & 7, id = ATK_FIRST_SWDTECH + lv;
    swd_first = !pass;
    btl_swd_pass = pass;
    swd_stance = id == ATK_RETORT && !(btl_ent[a->who].retal_flags & 0x01);
    if (swd_stance) { *out = (Action) { TRUE, a->who, ACT_ATTACK, id, TRUE, a->who, 0 }; return TRUE; }
    if (a->target != 0xff && (a->target_party ? pty_alive(a->target) : mon_up(a->target)))
        *out = (Action) { TRUE, a->who, ACT_ATTACK, id, a->target_party, a->target, 0 };
    else *out = rand_target((Action) { TRUE, a->who, ACT_ATTACK, id, FALSE, 0xff, 0 });
    u8 n = lv == 3 || lv == 6 ? 4 : lv == 4 ? 2 : 1;
    if (pass + 1 < n)
        cl_link(&FL->imm, &(Action) { TRUE, a->who, ACT_SWDTECH, lv | (pass + 1) << 4, out->target_party,
                                      lv == 4 ? out->target : 0xff, 0 });
    return TRUE;
}
static u8 rand_swd(u8 i)
{
    return rnd(swd_count(i));
}

static u8 rand_blitz(u8 i)
{
    u8 known = blitz_known(pch(i)), list[BLITZ_N], n = 0;
    for (u16 j = 0; j < BLITZ_N; j++) if (known >> j & 1) list[n++] = j;
    return n ? list[rnd(n)] : 0xff;
}

static bool thief_glove(const Char *c)
{
    return ((item_prop[c->relic1 * 30 + 10] | item_prop[c->relic2 * 30 + 10]) & 0x40) != 0;
}
static bool dragoon_boots(const Char *c)
{
    return ((item_prop[c->relic1 * 30 + 10] | item_prop[c->relic2 * 30 + 10]) & 0x04) != 0;
}

#define IMP_CMDS ((1UL << 0x00) | (1UL << 0x01) | (1UL << 0x02) | (1UL << 0x04) | (1UL << 0x12) | (1UL << 0x14) |                   (1UL << 0x15) | (1UL << 0x16) | (1UL << 0x17) | (1UL << 0x1a) | (1UL << 0x1b))
static __attribute__((noinline)) bool cmd_off(u8 i, u8 cmd)
{
    if ((btl_ent[i].st[0] & ST1_IMP) && (cmd > 0x1f || !(IMP_CMDS >> cmd & 1))) return TRUE;
    if (cmd == 3 && morph_counter <= 15) return TRUE;
    if (cmd == 0x07 && !((btl_ent[i].wflags[0] | btl_ent[i].wflags[1]) & 0x02)) return TRUE;
    if (cmd == 0x0b && !((btl_ent[i].wflags[0] | btl_ent[i].wflags[1]) & 0x80)) return TRUE;
    return (cmd == BATTLE_CMD_MAGIC || cmd == 0x0c || cmd == 0x17) && (btl_ent[i].st[1] & ST2_SILENCE);
}
#define ATK_IMP 0x23
static __attribute__((noinline)) bool spell_off(u8 i, u8 sp)
{
    if (IS_SUMMON(sp) && (summoned >> pty[i].slot & 1)) return TRUE;
    if ((btl_ent[i].st[0] & ST1_IMP) && sp != ATK_IMP) return TRUE;
    return btl_mp_cost(i, sp_mp(sp)) > pch(i)->mp;
}
static bool summon_ok(u8 i)
{
    u8 e = pch(i)->esper;
    return e < 27 && !spell_off(i, ATK_FIRST_GENJU + e);
}

static void cur_note(void)
{
    CurMem *m = &cmem[cur_actor];
    u8 *p = NULL, top = item_top;
    if (menu_state == MS_CMD) m->cmd = menu_sel;
    if (menu_state != MS_SUB || !menu_grid || eq_win || summon_win) return;
    if (menu_items) p = throw_list ? m->thr : m->item;
    else if (rage_list) { p = m->rage; top = rage_top; }
    else if (magic_list) { p = lore_list ? m->lore : m->mag; top = magic_top; }
    if (p) { p[0] = top; p[1] = menu_sel; return; }
    u8 k = menu_kind[menu_sel];
    if (tools_list) m->tool = menu_sel;
    else if (k == ACT_SPELL) m->tek = menu_sel;
    else if (k == ACT_DANCE) m->dance = menu_sel;
    else if (k == ACT_SWDTECH) m->swd = menu_sel;
}
COLD_OS static void open_menu_new(u8 i)
{
    if (!(cfg_menu & 0x40)) for (u16 k = 0; k < 4; k++) { u8 id = cmem[k].id; memset(&cmem[k], 0, sizeof(CurMem)); cmem[k].id = id; }
    open_menu(i);
}
COLD_OS static void cur_mem_load(void)
{
    CurMem old[4];
    memcpy(old, cmem, sizeof(old));
    memset(cmem, 0, sizeof(cmem));
    for (u16 i = 0; i < npty; i++) {
        u8 id = pch(i)->actor + 1;
        for (u16 k = 0; k < 4; k++) if (old[k].id == id) cmem[i] = old[k];
        cmem[i].id = id;
    }
}
COLD_OS static void open_menu(u8 i)
{
    cur_actor = i;
    menu_off = 0;
    menu_open = TRUE;
    menu_state = MS_CMD;
    if (magic_list || bz_lines) { text_lines(0); bz_lines = FALSE; }
    menu_items = tools_list = throw_list = eq_win = rage_list = magic_list = lore_list = summon_win = FALSE; eq_held = 0;
    if (menu_grid) { menu_grid = FALSE; pane_party_ok = pane_mon_ok = FALSE; draw_party_pane(); }
    menu_n = 0;
    Char *c = pch(i);
    bool mt = magitek(i);
    for (u16 k = 0; k < 4; k++) {
        u8 cmd = c->cmd[k], n0 = menu_n;
        if (cmd == BATTLE_CMD_FIGHT) { menu_kind[menu_n] = mt ? ACT_SPELL : dragoon_boots(c) ? ACT_JUMP : ACT_FIGHT;
                                       menu_arg[menu_n++] = mt ? 0xff : 0; }
        else if (cmd == BATTLE_CMD_ITEM) { menu_kind[menu_n] = ACT_ITEM; menu_arg[menu_n++] = 0xff; }
        else if (cmd == BATTLE_CMD_MAGIC && spells_known(c, NULL)) { menu_kind[menu_n] = ACT_SPELL; menu_arg[menu_n++] = 0xfe; }
        else if (cmd == BATTLE_CMD_LORE && !mt && lores_known(NULL)) { menu_kind[menu_n] = ACT_SPELL; menu_arg[menu_n++] = SP_LORE_LIST; }
        else if (cmd == BATTLE_CMD_TOOLS && !mt) { menu_kind[menu_n] = ACT_TOOLS; menu_arg[menu_n++] = 0xff; }
        else if (cmd == BATTLE_CMD_THROW && !mt) { menu_kind[menu_n] = ACT_THROW; menu_arg[menu_n++] = 0xff; }
        else if (cmd == 3 && !mt && (battle_vars[12] & 4)) {
            if (btl_ent[i].st[3] & ST4_MORPH) cmd = 4;
            menu_kind[menu_n] = cmd == 3 ? ACT_MORPH : ACT_REVERT;
            menu_arg[menu_n++] = 0;
        }
        else if (cmd == CMD_SKETCH && !mt) { menu_kind[menu_n] = ACT_SKETCH; menu_arg[menu_n++] = 0; }
        else if (cmd == BATTLE_CMD_STEAL && !mt) { menu_kind[menu_n] = thief_glove(c) ? ACT_CAPTURE : ACT_STEAL; menu_arg[menu_n++] = 0; }
        else if (cmd == BATTLE_CMD_POSSESS && !mt) { menu_kind[menu_n] = ACT_POSSESS; menu_arg[menu_n++] = 0; }
        else if (cmd == BATTLE_CMD_BLITZ && !mt && blitz_known(c)) { menu_kind[menu_n] = ACT_BLITZ; menu_arg[menu_n++] = 0xff; }
        else if (cmd == BATTLE_CMD_SWDTECH && !mt && swdtech_known(c)) { menu_kind[menu_n] = ACT_SWDTECH; menu_arg[menu_n++] = 0xff; }
        else if (cmd == BATTLE_CMD_RUNIC && !mt) { menu_kind[menu_n] = ACT_RUNIC; menu_arg[menu_n++] = 0; }
        else if (cmd == BATTLE_CMD_RAGE && !mt) { menu_kind[menu_n] = ACT_RAGE; menu_arg[menu_n++] = 0xff; }
        else if (cmd == BATTLE_CMD_LEAP && !mt && (battle_11e4 & 2)) { menu_kind[menu_n] = ACT_LEAP; menu_arg[menu_n++] = 0; }
        else if (cmd == BATTLE_CMD_DANCE && !mt && known_dances) { menu_kind[menu_n] = ACT_DANCE; menu_arg[menu_n++] = 0xff; }
        else if (!mt && cmd_atk(cmd)) { menu_kind[menu_n] = ACT_CMDATK; menu_arg[menu_n++] = cmd; }
        if (menu_n > n0 && cmd_off(i, cmd == BATTLE_CMD_FIGHT && mt ? 0x1d : cmd)) menu_off |= 1 << n0;
    }
    if (!menu_n) { menu_kind[menu_n] = ACT_FIGHT; menu_arg[menu_n++] = 0; }
    menu_sel = min(cmem[i].cmd, menu_n - 1);
    draw_menu();
    sfx_menu(SFX_CURSOR);
}

static bool pane_owed;
static void close_menu_quiet(void)
{
    menu_open = FALSE;
    if (menu_grid || menu_items) pane_party_ok = pane_mon_ok = FALSE;
    if (magic_list || bz_lines) { text_lines(0); bz_lines = FALSE; }
    menu_grid = menu_items = tools_list = throw_list = eq_win = rage_list = magic_list = lore_list = summon_win = FALSE; eq_held = 0;
    cur_actor = 0xff;
}

static void close_menu(void)
{
    close_menu_quiet();
    refresh_window();
}

static bool mon_ok(u8 i);
static DBG_CODE void first_target(bool party)
{
    target_party = party;
    target_sel = 0;
    if (party) { if (!pty_alive(cur_actor)) target_sel = 0; else target_sel = cur_actor; }
    else {
        s16 any = -1;
        for (u16 i = 0; i < nmon; i++) {
            if (!mon_ok(i)) continue;
            if (any < 0) any = i;
            if (mon[i].d->hp < 30000) { target_sel = i; return; }
        }
        if (any >= 0) target_sel = any;
    }
}
