static u8 menu_n, menu_sel, menu_kind[8], menu_arg[8];
static u8 menu_off;
enum { MS_CMD, MS_SUB, MS_TARGET, MS_BLITZ };
static u8 menu_state, target_sel;
static u8 cur_actor = 0xff;
static bool menu_grid;
static bool rage_list;
static u8 rage_top;
static bool summon_win;
static u8 summoned;
#define ATK_FIRST_GENJU 0x36
#define IS_SUMMON(id) ((id) >= ATK_FIRST_GENJU && (id) < ATK_FIRST_GENJU + 27)
static bool lore_list;
static bool magic_list;
static u8 magic_all[54], magic_all_n, magic_top;
#define MAGIC_ROWS 4
#define SLINE5(i)    (4 + (i) * 11)
static void text_lines(u8 mode);
static bool bz_lines;
typedef struct { u8 cmd, mag[2], lore[2], rage[2], item[2], thr[2], tek, tool, dance, swd, id; } CurMem;
static CurMem cmem[4];
#define RAGE_MAX (256 / 2 - 4)
extern u8 known_rage[32];
static void rage_view(u16 n, u8 *out)
{
    u8 k = 0;
    for (u16 id = 0; id < 255 && k < 8; id++)
        if (known_rage[id >> 3] >> (id & 7) & 1) { if (n) n--; else out[k++] = id; }
    while (k < 8) out[k++] = 0xff;
}
static u8 rage_count(void)
{
    u8 n = 0;
    for (u16 k = 0; k < 32; k++) for (u8 b = known_rage[k]; b; b &= b - 1) n++;
    return n > 255 ? 255 : n;
}
static bool menu_items;
static u8 item_top;
static bool throw_list;
static bool eq_win;
static u8 eq_x[4];
static u8 eq_held;
static bool item_escape;
static bool target_lock;
#define GRID_X 116
#define NAMES_X0 4
#define TOOLS_X 108
static bool tools_list;
static u8 mq_seq;
static bool menu_open;

static u16 pane_gen = 0xffff;
static bool pane_party_ok, pane_mon_ok;
static u16 pane_hp[MAX_PTY];
static const MonsterDef *pane_mon[4];
static u8 pane_mon_n;
static void pane_check(void)
{
    if (txt_gen != pane_gen) pane_party_ok = pane_mon_ok = FALSE;
}

static s8 frames_split = -1;
static s8 frames_want = -1;
static void win_box(u16 c0, u16 c1, u16 y0, u16 y1)
{
    #define W(t) TILE_ATTR_FULL(PAL0, 1, 0, 0, T_UI + (t))
    u16 b[32], n = c1 - c0 + 1;
    b[0] = W(16); b[n - 1] = W(19);
    for (u16 i = c0 + 1; i < c1; i++) b[i - c0] = W(17 + (i & 1));
    map_run(WINDOW, c0, y0, b, n, FALSE);
    b[0] = W(24); b[n - 1] = W(27);
    for (u16 i = c0 + 1; i < c1; i++) b[i - c0] = W(25 + (i & 1));
    map_run(WINDOW, c0, y1, b, n, FALSE);
    for (u16 j = y0 + 1; j < y1; j++) b[j - y0 - 1] = W(20 + 2 * (j & 1));
    map_run(WINDOW, c0, y0 + 1, b, y1 - y0 - 1, TRUE);
    for (u16 j = y0 + 1; j < y1; j++) b[j - y0 - 1] = W(21 + 2 * (j & 1));
    map_run(WINDOW, c1, y0 + 1, b, y1 - y0 - 1, TRUE);
    #undef W
}
#define EQ_BOX_Y1 (28 - WIN_H + 4)
static void battle_frames(bool split)
{
    s8 key = (split ? 1 : (menu_items && eq_win && txt_tiles) ? 2 : 0) | (bz_lines ? 4 : 0);
    if (frames_split == key) return;
    bool was_box = frames_split >= 0 && (frames_split & 3) == 2;
    frames_split = key;
    u16 y0 = 28 - WIN_H, y1 = 27, yb = y0 - (bz_lines ? 1 : 0);
    static bool tall;
    if (tall != bz_lines) {
        tall = bz_lines;
        VDP_setWindowOnBottom(28 - yb);
        hud_set(yb, 28 - yb);
    }
    if (was_box)
        VDP_fillTileMapRect(WINDOW, 0, 2, y0 + 1, TXT_W, EQ_BOX_Y1 - y0);
    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 0, T_UI), 1, yb + 1, 1, y1 - yb - 1);
    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 0, T_UI), 30, yb + 1, 1, y1 - yb - 1);
    if (bz_lines) VDP_fillTileMapRect(WINDOW, 0, 2, y0, TXT_W, 1);
    txt_tiles_mask((key & 3) == 1 ? 3ul << 10 : 0);
    if ((key & 3) == 1) { win_box(0, 12, y0, y1); win_box(13, 31, y0, y1); }
    else if (txt_tiles) win_box(0, 31, yb, y1);
    else {
        for (u16 c = 12; c <= 13; c++) {
            u16 b[32];
            for (u16 j = y0 + 1; j < y1; j++) b[j - y0 - 1] = TILE_ATTR_FULL(PAL0, 1, 0, 0, T_UI + UI_WIN_NTILES + (j - y0 - 1) * TXT_W + c - 2);
            map_run(WINDOW, c, y0 + 1, b, y1 - y0 - 1, TRUE);
        }
        win_box(0, 31, yb, y1);
    }
    if ((key & 3) == 2) win_box(1, 30, y0, EQ_BOX_Y1);
}

static u8 pane_hide;
static u8 ai_hidden;
static u8 pane_row(u8 i) { u8 r = 0; for (u16 k = 0; k < i; k++) r += !(pane_hide >> k & 1); return r; }
static void draw_max_hp(u8 i)
{
    static const u8 tilde = 0x6e;
    u16 y = LINE(pane_row(i));
    txt_fill(PANE_X + HP_RIGHT, y, PANE_X + HP_RIGHT + 40, y + 8);
    txt_draw(PANE_X + HP_RIGHT, y, &tilde, 1);
    txt_draw_num(PANE_X + HP_RIGHT + 40, y, btl_ent[i].max_hp);
}
static bool draw_party_pane(void)
{
    pane_check();
    bool drew = FALSE;
    if (!pane_party_ok) {
        txt_fill(PANE_X, 0, 224, 56);
        for (u16 i = 0; i < npty; i++) {
            Char *c = pch(i);
            if (pane_hide >> i & 1) continue;
            if (!(cai && (cai->flags & 0x01))) txt_draw(PANE_X, LINE(pane_row(i)), c->name, 6);
            txt_draw_num(PANE_X + HP_RIGHT, LINE(pane_row(i)), c->hp);
            pane_hp[i] = c->hp;
            if (gauge_off) draw_max_hp(i);
        }
        pane_party_ok = drew = TRUE;
    } else
        for (u16 i = 0; i < npty; i++) {
            if (pch(i)->hp == pane_hp[i] || (pane_hide >> i & 1)) continue;
            pane_hp[i] = pch(i)->hp;
            u16 x = PANE_X + 1;
            for (u16 k = 0; k < 6 && pch(i)->name[k]; k++) x += txt_char_w(pch(i)->name[k] == 0xff ? 0x7f : pch(i)->name[k]);
            txt_fill(x, LINE(pane_row(i)), PANE_X + HP_RIGHT + 4, LINE(pane_row(i)) + 8);
            txt_draw_num(PANE_X + HP_RIGHT, LINE(pane_row(i)), pane_hp[i]);
            if (gauge_off) draw_max_hp(i);
            drew = TRUE;
        }
    pane_gen = txt_gen;
    return drew;
}
static bool draw_monster_pane(void)
{
    pane_check();
    const MonsterDef *seen[4];
    u16 n = 0;
    for (u16 i = 0; i < nmon && n < 4; i++) {
        if (!mon[i].alive || mon[i].hidden) continue;
        bool dup = FALSE;
        for (u16 k = 0; k < n; k++) if (seen[k] == mon[i].d) dup = TRUE;
        if (!dup) seen[n++] = mon[i].d;
    }
    bool same = pane_mon_ok && n == pane_mon_n;
    for (u16 k = 0; same && k < n; k++) same = seen[k] == pane_mon[k];
    if (same) { pane_gen = txt_gen; return FALSE; }
    txt_fill(0, 0, PANE_X, 56);
    for (u16 k = 0; k < n; k++) { txt_draw(0, LINE(k), seen[k]->name, 10); pane_mon[k] = seen[k]; }
    pane_mon_n = n;
    pane_mon_ok = TRUE;
    pane_gen = txt_gen;
    return TRUE;
}

static void refresh_window(void);
static void draw_message_ff6(const u8 *s, u16 n);

static bool bar_narrow;
#if BTL_PLANE_FX
u8 btl_bar_gen;
bool btl_bar_cols(u8 *c0, u8 *c1) { *c0 = bar_narrow ? 7 : 1; *c1 = bar_narrow ? 24 : 30; return name_bar; }
#endif
static void top_bar_map_q(u16 t)
{
#if BTL_PLANE_FX
    btl_bar_gen++;
#endif
    hud_bar(TRUE);
    #define W(k) TILE_ATTR_FULL(PAL0, 1, 0, 0, T_UI + (k))
    u16 c0 = bar_narrow ? 7 : 1, c1 = bar_narrow ? 24 : 30, w = c1 - c0 + 1;
    u16 *m = (u16 *)(BATTLE_SCRATCH + BAR_MAP);
    for (u16 i = 0; i < w; i++) {
        u16 c = c0 + i;
        bool l = c == c0, r = c == c1;
        m[i] = l ? W(16) : r ? W(19) : W(17 + (c & 1));
        m[w + i] = l ? W(20) : r ? W(21) : TILE_ATTR_FULL(PAL0, 1, 0, 0, t + c - 2);
        m[2 * w + i] = l ? W(22) : r ? W(23) : TILE_ATTR_FULL(PAL0, 1, 0, 0, t + TXT_W + c - 2);
        m[3 * w + i] = l ? W(24) : r ? W(27) : W(25 + (c & 1));
    }
    #undef W
    VDP_setTileMapDataRect(BG_A, m, c0, 1, w, 4, w, DMA_QUEUE);
}
static bool bar_room(u16 t) { return t >= mon_vram_end && t + 2 * TXT_W <= T_BSPR; }
static bool top_bar_at(const u8 *s, u16 n, u16 t, bool centre, bool packed)
{
    if (!packed) while (n && (s[n - 1] == 0xff || !s[n - 1])) n--;
    if (!bar_room(t)) {
        if (!packed) draw_message_ff6(s, n);
        else { txt_fill(0, 0, PANE_X, 56); txt_draw_packed(4, LINE(1), s, n); txt_flush(0, 7); }
        return FALSE;
    }
    bool clean = txt_gen == pane_gen;
    txt_canvas_home();
    scratch_take();
    {
        u32 *p = (u32 *)(BATTLE_SCRATCH + BAR_BUF), f = UI_FILL * 0x11111111u;
        for (u16 k = 2 * TXT_W * 8 / 8; k; k--) { *p++ = f; *p++ = f; *p++ = f; *p++ = f; *p++ = f; *p++ = f; *p++ = f; *p++ = f; }
    }
    txt_canvas_target(BATTLE_SCRATCH + BAR_BUF);
    bool small = txt_small;
    txt_small = FALSE;
    u16 x = 4;
    if (centre) {
        u16 w = 0;
        for (u16 i = 0; i < n && s[i]; i++) if (s[i] >= 0x20) w += txt_char_w(s[i] == 0xff ? 0x7f : s[i]);
        x = (TXT_W * 8 - w) / 2;
    }
    if (packed) txt_draw_packed(x, 2, s, n);
    else txt_draw(x, 2, s, n);
    txt_small = small;
    txt_canvas_target(NULL);
    dissolve_kept = FALSE;
    VDP_loadTileData((const u32 *)(BATTLE_SCRATCH + BAR_BUF), t, 2 * TXT_W, DMA_QUEUE);
    if (clean) pane_gen = txt_gen;
    bar_narrow = centre;
    top_bar_map_q(t);
    scratch_queued();
    return TRUE;
}
static u8 *to_ff6(const char *s)
{
    static u8 buf[32];
    u16 n = 0;
    for (; *s && n < 31; s++) buf[n++] = ascii_ff6(*s);
    buf[n] = 0;
    return buf;
}

static void clear_name_bar(void)
{
    if (!name_bar) return;
    name_bar = FALSE;
#if BTL_PLANE_FX
    btl_bar_gen++;
#endif
    VDP_clearTileMapRect(BG_A, 0, 1, 32, 4);
    hud_bar(FALSE);
    redraw_living();
}

static const u8 msg_speed_tbl[8] = { 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90 };
static u16 msg_t;
static bool msg_key;
static bool msg_busy(void) { return name_bar && (msg_t || msg_key); }
static bool dlg_hold;
static u8 mdlg_type, mdlg_end;
static u8 mdlg_x, mdlg_wait;
static bool mdlg_tight;
static void show_bar(const u8 *s, u16 n, bool name, bool key)
{
    mdlg_end = 0;
    name_bar = top_bar_at(s, n, T_BAR, name, FALSE);
    msg_t = msg_speed_tbl[(cfg_battle >> 4) & 7];
    msg_key = key;
}
static u8 mdlg_buf[96];
static u8 mdlg_at, mdlg_len;
static void mdlg_page(void)
{
    u8 *s = mdlg_buf + mdlg_at;
    u16 n = 0, t = 0;
    while (mdlg_at + n < mdlg_len && s[n] != 0x01) { t += s[n] == 0x12 ? 60 : s[n] >= 0x20; n++; }
    mdlg_end = 0;
    u16 shown = n;
    if (bar_room(T_BAR)) {
        u16 w = 0;
        bool small = txt_small;
        txt_small = FALSE;
        for (u16 i = 0; i < n; i++) if (s[i] >= 0x20) w += txt_char_w(s[i]);
        txt_small = small;
        mdlg_type = mdlg_at; mdlg_end = mdlg_at + n; mdlg_wait = 0;
        mdlg_tight = w > TXT_W * 8 - 4;
        mdlg_x = w <= TXT_W * 8 - 8 ? 4 : w < TXT_W * 8 ? (TXT_W * 8 - w) >> 1 : 0;
        shown = 0;
    }
    mdlg_at += n + 1;
    name_bar = top_bar_at(s, shown, T_BAR, FALSE, FALSE);
    msg_t = t + (mdlg_at < mdlg_len ? 16 : msg_speed_tbl[(cfg_battle >> 4) & 7]);
    msg_key = FALSE; dlg_hold = name_bar;
}
static void mdlg_letter(void)
{
    if (mdlg_wait) { mdlg_wait--; return; }
    u8 c = mdlg_buf[mdlg_type++];
    if (c == 0x12) { mdlg_wait = 59; return; }
    if (c < 0x20) return;
    bool clean = txt_gen == pane_gen, small = txt_small;
    txt_canvas_home();
    txt_canvas_target(BATTLE_SCRATCH + BAR_BUF);
    txt_small = FALSE;
    u16 x0 = mdlg_x, x1 = txt_draw(x0, 2, &c, 1);
    txt_small = small;
    txt_canvas_target(NULL);
    if (clean) pane_gen = txt_gen;
    mdlg_x = c == 0x7f && mdlg_tight ? x1 - 1 : x1;
    u16 c0 = x0 >> 3, c1 = (x1 + 1) >> 3;
    if (c1 >= TXT_W) c1 = TXT_W - 1;
    for (u16 r = 0; r < 2; r++)
        VDP_loadTileData((const u32 *)(BATTLE_SCRATCH + BAR_BUF + (r * TXT_W + c0) * 32), T_BAR + r * TXT_W + c0,
                         c1 - c0 + 1, DMA_QUEUE);
}
static void msg_tick(bool pressed)
{
    if (!name_bar) { msg_t = 0; msg_key = FALSE; dlg_hold = FALSE; mdlg_len = 0; mdlg_end = 0; return; }
    if (mdlg_type < mdlg_end) mdlg_letter();
    if (msg_key && (pressed || (DBGV(battle_autoplay) && !msg_t))) msg_key = FALSE;
    if (msg_t) msg_t--;
    if (!msg_t && !msg_key) {
        if (dlg_hold && mdlg_at < mdlg_len) { mdlg_page(); return; }
        mdlg_len = 0;
        clear_name_bar();
    }
}
static u16 put_name(u8 *b, u16 n, const u8 *nm, u16 len)
{
    u16 k = 0;
    while (k < len && nm[k] && nm[k] != 0xff) k++;
    while (k && nm[k - 1] == 0x7f) k--;
    for (u16 i = 0; i < k; i++) b[n++] = nm[i];
    return n;
}
#define ATK_FIRST_SWDTECH 0x55
static u16 put_attack_name(u8 *b, u16 n, u8 id)
{
    if (id >= ATK_FIRST_SWDTECH && id < ATK_FIRST_SWDTECH + 8)
        return put_name(b, n, &swd_name_tbl[(id - ATK_FIRST_SWDTECH) * 12], 12);
    return put_name(b, n, &attack_name_tbl[id * 10], 10);
}
static u16 put_num(u8 *b, u16 n, u32 v)
{
    u8 d[8], k = 0;
    do { u16 r; v = udiv32(v, 10, &r); d[k++] = r; } while (v && k < 8);
    while (k) b[n++] = 0x54 + d[--k];
    return n;
}
COLD_OS static void show_msg(u8 id, u32 v0, u32 v1)
{
    static u8 buf[48];
    u16 n = 0;
    bool key = FALSE;
    TextPack r;
    text_pack_init(&r, attack_msg_tbl[id], FALSE);
    for (u8 c = text_pack_next(&r); c && n < 36; c = text_pack_next(&r))
        switch (c) {
        case 0x07: key = TRUE; break;
        case 0x01: buf[n++] = 0x7f; break;
        case 0x10: n = put_num(buf, n, v0); break;
        case 0x11: n = put_num(buf, n, v1); break;
        case 0x0e: n = put_name(buf, n, &item_name_tbl[(v0 & 0xff) * 12], 12); break;
        case 0x0f: n = put_attack_name(buf, n, v0 & 0xff); break;
        case 0x02: n = put_name(buf, n, pch(v1)->name, 6); break;
        default: buf[n++] = c;
        }
    show_bar(buf, n, FALSE, key);
}
static u8 scan_who = 0xff, scan_k;
static bool scan_next(void)
{
    if (scan_who == 0xff) return FALSE;
    const BtlEnt *e = &btl_ent[scan_who];
    u8 w = e->weak & ~(e->half | e->absorb | e->nul);
    for (; scan_k < 11; scan_k++) {
        u8 k = scan_k;
        if (k == 0) { show_msg(52, e->level, 0); scan_k++; return TRUE; }
        if (k == 1) { show_msg(48, e->hp, e->max_hp); scan_k++; return TRUE; }
        if (k == 2) { if (e->max_mp) { show_msg(49, e->mp, e->max_mp); scan_k++; return TRUE; } continue; }
        if (w >> (k - 3) & 1) { show_msg(21 + k - 3, 0, 0); scan_k++; return TRUE; }
    }
    scan_who = 0xff;
    return FALSE;
}
static void show_scan(u8 t) { scan_who = t; scan_k = 0; }
static void show_attack_name(u8 id)
{
    u8 buf[48];
    u16 n = put_attack_name(buf, 0, id);
    if (n) show_bar(buf, n, TRUE, FALSE);
}
#ifdef SHOWCASE
static void mon_clear_set(void);
#ifdef SHOW_LIST
static const u8 show_list[][2] DBG_CONST = { SHOW_LIST };
#else
static const u8 show_list[][2] DBG_CONST = { { 14, 1 }, { 10, 0 }, { 47, 3 }, { 51, 2 }, { 48, 2 }, { 49, 2 }, { 53, 2 }, { 15, 1 }, { 26, 1 }, { 44, 1 }, { 16, 1 }, { 17, 0 }, { 18, 0 }, { 21, 0 }, { 25, 1 }, { 29, 1 }, { 31, 2 }, { 42, 0 }, { 56, 0 }, { 71, 3 }, { 77, 3 }, { 58, 0 }, { 60, 0 }, { 61, 0 }, { 63, 3 }, { 72, 3 }, { 74, 3 }, { 75, 3 }, { 76, 3 }, { 78, 3 }, { 62, 0 }, { 57, 0 }, { 54, 0 }, { 55, 0 }, { 73, 3 }, { 59, 0 }, { 67, 0 }, { 158, 1 }, { 201, 0 }, { 147, 3 }, { 152, 0 }, { 160, 0 }, { 154, 3 }, { 153, 1 }, { 149, 0 }, { 151, 0 }, { 164, 2 }, { 97, 3 }, { 88, 1 }, { 91, 1 }, { 212, 1 }, { 207, 1 }, { 227, 1 }, { 114, 1 }, { 115, 1 }, { 109, 1 }, { 122, 3 }, { 232, 1 }, { 235, 1 }, { 174, 1 }, { 226, 1 }, { 192, 0 }, { 206, 1 }, { 213, 1 } };
#endif
#define SHOW_N ((u16)(sizeof(show_list) / 2))
u16 show_pad;
static DBG_CODE bool show_wait(u16 n, s16 *step, bool *hold)
{
    if (show_pad & BUTTON_START) { *hold = !*hold; show_pad &= ~BUTTON_START; }
    if (show_pad & (BUTTON_B | BUTTON_LEFT)) *step = -1;
    else if (!(show_pad & (BUTTON_A | BUTTON_C | BUTTON_RIGHT))) return *hold || n;
    show_pad = 0;
    *hold = FALSE;
    return FALSE;
}
static DBG_CODE void show_tick(u16 mons)
{
    static u16 at, wait = 60; static u8 phase; static s16 step; static bool hold;
    static u8 one; static BtlChar home[4];
    if (!home[0].pos_x) memcpy(home, btl_chars, sizeof(home));
    if (phase == 1) {
        if (show_pad & (BUTTON_A | BUTTON_B | BUTTON_C | BUTTON_LEFT | BUTTON_RIGHT)) { phase = 0; wait = 0; step = 1; return; }
        if (wait) { if (!hold) wait--; if (show_pad & BUTTON_START) { hold = !hold; show_pad &= ~BUTTON_START; } return; }
        clear_name_bar();
        u8 id = at < SHOW_N ? show_list[at][0] : at - SHOW_N, to;
        if (at < SHOW_N && show_list[at][1] != 255) to = show_list[at][1];
        else {
            u8 b = magic_prop[id][0];
            to = b == 0 || b == 4 || (b & 0x6c) > 0x40 ? 0 : b & 0x40 ? 1 : b & 0x2c ? 3 : 2;
        }
        do one = one == 5 ? 0 : one + 1; while (!(mons >> one & 1));
        u8 who = id >= 85 && id < 93 ? 2 : id >= 93 && id < 101 ? 1 : id >= 139 && id < 163 ? 3 : 0;
        u16 tg = to == 0 ? mons << 4 : to == 1 ? 0x10 << one : to == 2 ? 1 : 0x0f;
        for (u8 k = 0, n = id == 88 || id == 91 ? 4 : 1; k < n; k++) {
            btl_swd_pass = k;
            btl_play_attack(id, who, tg, 0, 0);
            if (n > 1) { do one = one == 5 ? 0 : one + 1; while (!(mons >> one & 1)); tg = 0x10 << one; }
        }
        btl_swd_pass = 0;
        memcpy(btl_chars, home, sizeof(home));
        memset(mon_ox, 0, sizeof(mon_ox));
        mon_dx = mon_jy = 0;
        mon_clear_set();
        for (u8 m = 0; m < 6; m++) if (mons >> m & 1) { mon_imp(m, FALSE); btl_mon_vis(m, TRUE); }
        brightness = 0xf0; pal_changed();
        phase = 0; wait = 45; step = 1;
        return;
    }
    if (show_wait(wait, &step, &hold)) { if (wait) wait--; return; }
    if (step) at = step < 0 ? (at ? at - 1 : 0) : at + 1;
    if (at >= SHOW_N) {
        for (;;) {
            u16 id = at - SHOW_N; bool in = id == 216 || id == 219 || id == 238 || id == 239 || id == 249;
            for (u16 k = 0; k < SHOW_N; k++) if (show_list[k][0] == id) in = TRUE;
            if (id > 253) { at = 0; break; }
            if (!in) break;
            if (step < 0 && !id) { at = SHOW_N - 1; break; }
            at += step < 0 ? -1 : 1;
        }
    }
    show_attack_name(at < SHOW_N ? show_list[at][0] : at - SHOW_N);
    phase = 1; wait = 55;
}
#endif

enum { RW_EXP, RW_AP, RW_LEVEL, RW_LEARN, RW_ITEM, RW_GP, RW_DANCE, RW_BLITZ, RW_SWD, RW_LORE };
#define MAX_RW 24
static struct { u8 kind, who, spell; } rw[MAX_RW];
static u8 nrw;
static void rw_add(u8 kind, u8 who, u8 spell) { if (nrw < MAX_RW) rw[nrw++] = (typeof(rw[0])) { kind, who, spell }; }
static void reward_msg(u8 k, u32 exp, u32 gp)
{
    switch (rw[k].kind) {
    case RW_EXP: show_msg(0x27, exp, 0); break;
    case RW_LEVEL: show_msg(0x2e, 0, rw[k].who); break;
    case RW_LEARN: show_msg(0x32, rw[k].spell, rw[k].who); break;
    case RW_AP: show_msg(0x35, rw[k].spell, 0); break;
    case RW_ITEM: show_msg(rw[k].who == 1 ? 0x20 : 0x21, rw[k].spell, rw[k].who); break;
    case RW_GP: show_msg(0x26, 0, gp); break;
    case RW_DANCE: show_msg(0x40, 0, 0); break;
    case RW_BLITZ: show_msg(0x33, 0, 0); break;
    case RW_SWD: show_msg(0x42, 0, 0); break;
    case RW_LORE: show_msg(0x2d, rw[k].spell, 0); break;
    }
}
static void draw_message_ff6(const u8 *s, u16 n)
{
    txt_fill(0, 0, PANE_X, 56);
    txt_draw(4, LINE(1), s, n);
    txt_flush(0, 7);
}
static void refresh_window(void)
{
    bool drew = FALSE;
    if (!menu_open) drew |= draw_monster_pane();
    if (!menu_grid) drew |= draw_party_pane();
    if (drew) txt_flush(0, 7);
}
static const char *cmd_name(u8 kind, u8 arg)
{
    switch (kind) {
    case ACT_FIGHT: return "Attack";
    case ACT_STEAL: return "Steal";
    case ACT_SKETCH: return "Sketch";
    case ACT_CAPTURE: return "Mug";
    case ACT_JUMP: return "Jump";
    case ACT_ROW: return "Row";
    case ACT_MORPH: return "Morph";
    case ACT_REVERT: return "Revert";
    case ACT_DEF: return "Def.";
    case ACT_DANCE: return "Dance";
    case ACT_RAGE: return "Rage";
    case ACT_LEAP: return "Leap";
    case ACT_RUNIC: return "Runic";
    case ACT_BLITZ: return "Blitz";
    case ACT_SWDTECH: return "Bushido";
    case ACT_SPELL: return arg == 0xff ? "Magitek" : arg == 0xfe ? "Magic" : arg == SP_LORE_LIST ? "Lore" : "";
    case ACT_ITEM: return "Item";
    case ACT_TOOLS: return "Tools";
    case ACT_THROW: return "Throw";
    case ACT_POSSESS: return "Possess";
    case ACT_CMDATK: return cmd_atk(arg)->name;
    }
    return "";
}
static bool item_usable(u8 k)
{
    if (items[k] == 0xff || !item_qty[k]) return FALSE;
    const u8 *ip = &item_prop[items[k] * 30];
    return (ip[0] & 0x20) != 0;
}

static bool item_throwable(u8 k) { return items[k] != 0xff && item_qty[k] && (item_prop[items[k] * 30] & 0x10); }
static u8 thr_at(u16 n)
{
    for (u16 k = 0; k < 256; k++) if (item_throwable(k) && !n--) return k;
    return 0xff;
}
static u16 thr_count(void)
{
    u16 n = 0;
    for (u16 k = 0; k < 256; k++) n += item_throwable(k);
    return n;
}
static u8 list_slot(u16 row) { return throw_list ? thr_at(row) : (u8)row; }
#define ITEM_COLON 120
static void draw_item_rows(void)
{
    txt_fill(0, 0, TXT_W * 8, 56);
    for (u16 r = 0; r < 4; r++) {
        u8 k = list_slot(item_top + r);
        if (k == 0xff || items[k] == 0xff || !item_qty[k]) continue;
        u8 id = items[k];
        txt_ink = throw_list || item_usable(k) ? UI_TEXT : UI_GREY;
        if (item_icon_tbl[id]) txt_draw(12, LINE(r), &item_icon_tbl[id], 1);
        txt_draw(20, LINE(r), &item_name_tbl[id * 12], 12);
        txt_draw_ascii(ITEM_COLON, LINE(r), ":");
        txt_draw_num(ITEM_COLON + 24, LINE(r), item_qty[k]);
        txt_ink = UI_TEXT;
    }
}
static void draw_item_list(void) { draw_item_rows(); txt_flush(0, 7); }

#define EQ_LX 120
#define EQ_TX (16 - CANVAS_X)
#define EQ_TY LINE(1)
static void draw_equip_list(void)
{
    draw_item_rows();
    txt_fill(0, 0, TXT_W * 8, LINE(3));
    txt_draw_ascii(EQ_TX + 8, LINE(0), "R-Hand");
    txt_draw_ascii(EQ_TX + 8 + EQ_LX, LINE(0), "L-Hand");
    const Char *c = pch(cur_actor);
    for (u16 h = 0; h < 2; h++) {
        u8 id = h ? c->shield : c->weapon;
        if (id == 0xff) continue;
        if (item_icon_tbl[id]) txt_draw(EQ_TX + h * EQ_LX, EQ_TY, &item_icon_tbl[id], 1);
        txt_draw(EQ_TX + 8 + h * EQ_LX, EQ_TY, &item_name_tbl[id * 12], 12);
    }
    txt_flush(0, 7);
}
COLD_OS static void draw_menu(void)
{
    if (menu_items && eq_win) { draw_equip_list(); return; }
    if (menu_items) { draw_item_list(); return; }
    if (menu_grid) {
        txt_fill(0, 0, TXT_W * 8, magic_list ? LINE(MAGIC_ROWS) + 8 : 56);
        for (u16 i = 0; i < menu_n; i++)
            if (menu_kind[i] == ACT_DANCE) {
                const u8 *nm = &dance_name_tbl[menu_arg[i] * 12];
                u16 n = 0;
                while (n < 12 && nm[n]) n++;
                txt_draw(i & 1 ? 12 + GRID_X : NAMES_X0, LINE(i >> 1), nm, n);
            } else if (menu_kind[i] == ACT_RAGE) {
                const u8 *nm = rage_tbl[menu_arg[i]].name;
                u16 n = 0;
                while (n < 10 && nm[n]) n++;
                txt_draw(12 + (i & 1) * GRID_X, LINE(i >> 1), nm, n);
            } else if (menu_kind[i] == ACT_SWDTECH) {
                const u8 *nm = &swd_name_tbl[menu_arg[i] * 12];
                u16 n = 0;
                while (n < 12 && nm[n]) n++;
                txt_draw(i & 1 ? 12 + GRID_X : NAMES_X0, LINE(i >> 1), nm, n);
            } else if (menu_kind[i] == ACT_TOOLS) {
                u8 id = menu_arg[i];
                if (item_icon_tbl[id]) txt_draw(12 + (i & 1) * TOOLS_X, LINE(i >> 1), &item_icon_tbl[id], 1);
                txt_draw(20 + (i & 1) * TOOLS_X, LINE(i >> 1), &item_name_tbl[id * 12], 12);
            } else if (menu_kind[i] != ACT_NONE) {
                txt_ink = (menu_off >> i & 1) ? UI_GREY : UI_TEXT;
                u8 sid = menu_kind[i] == ACT_SPELL ? menu_arg[i] : 0xff;
                if (sid < MAGIC_NAME_COUNT)
                    txt_draw_packed(12 + (i & 1) * GRID_X, LINE(i >> 1), &magic_name[magic_name_ofs[sid]], MAGIC_NAME_SIZE);
                else if (menu_kind[i] == ACT_SPELL && sid < 0xfe) {
                    u8 nb[12];
                    txt_draw(12 + (i & 1) * GRID_X, LINE(i >> 1), nb, put_attack_name(nb, 0, sid));
                } else txt_draw_ascii(12 + (i & 1) * GRID_X, LINE(i >> 1), cmd_name(menu_kind[i], menu_arg[i]));
                u8 mp = menu_kind[i] == ACT_SPELL ? btl_mp_cost(cur_actor, sp_mp(menu_arg[i])) : 0;
                if (mp) txt_draw_num((i & 1) * GRID_X + GRID_X - 8, LINE(i >> 1), mp);
                txt_ink = UI_TEXT;
            }
        if (magic_list) {
            txt_draw_ascii(12 + GRID_X, LINE(MAGIC_ROWS), "MP");
            txt_draw_num(GRID_X * 2 - 8, LINE(MAGIC_ROWS), pch(cur_actor)->mp);
        }
        txt_flush(0, 7);
        return;
    }
    txt_fill(0, 0, PANE_X, 56);
    for (u16 i = 0; i < menu_n; i++) {
        txt_ink = (menu_off >> i & 1) ? UI_GREY : UI_TEXT;
        txt_draw_ascii(CMD_TEXT_X, LINE(i), cmd_name(menu_kind[i], menu_arg[i]));
    }
    txt_ink = UI_TEXT;
    txt_flush(0, 7);
}
