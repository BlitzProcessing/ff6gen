static void curtain_vblank(void)
{
    if (vcount() >= 0xE0) while (vcount() >= 0xE0);
    while (vcount() < 0xE0);
    SYS_doVBlankProcessEx(IMMEDIATELY);
}

BTL_HOT static void scene_frame(void)
{
    if (btl_curtain_on) {
        curtain_step();
        wipe_update();
        { BP_IN(6); draw_sprites(); BP_OUT(6); }
        dec_timers_menu_battle();
        game_frame++;
        { BP_IN(9); sfx_update(); BP_OUT(9); }
        { BP_IN(10); screen_update(); BP_OUT(10); }
        BTL_VBLANK(curtain_vblank());
        return;
    }
    if (!DBGV(battle_autoplay)) run_held_set(JOY_readJoypad(JOY_1));
    if (anim_live && !battle_over) { BP_IN(2); menu_tick(); BP_OUT(2); }
    wipe_update();
    { BP_IN(4); txt_update(); BP_OUT(4); }
    { BP_IN(5); update_gauges(); BP_OUT(5); }
    { BP_IN(6); draw_sprites(); BP_OUT(6); }
    dec_timers_menu_battle();
    game_frame++;
    { BP_IN(9); sfx_update(); BP_OUT(9); }
    { BP_IN(10); screen_update(); BP_OUT(10); }
    BTL_VBLANK(SYS_doVBlankProcess());
}

static void scene_wait(u16 n)
{
    #define SCENE_PAD() (DBGV(battle_autoplay) == 3 ? JOY_readJoypad(JOY_1) : PAD())
    u16 prev = SCENE_PAD();
    for (u16 t = 0; t < n; t += n != 0xffff) {
        u16 p = SCENE_PAD();
        if (p & ~prev & BTN_CONFIRM) break;
        prev = p;
        scene_frame();
    }
}

#define DLG_LINE(i) (3 + (i) * 16)
static void dlg_settle(u16 r0, u16 r1)
{
    txt_flush(r0, r1);
    while (txt_pending()) scene_frame();
}
static void dlg_line_clear(u16 k)
{
    dlg_settle(0, 0);
    txt_fill(0, k * 16, TXT_W * 8, k * 16 + 16);
}
extern const u8 *char_name_now(u8 c, u16 *n);
#define IS_NAME(c) ((c) >= 0x02 && (c) <= 0x0f)
static u16 scene_code(TextPack *p, u8 c, u16 x, u16 y)
{
    if (IS_NAME(c)) { u16 k; const u8 *s = char_name_now(c - 0x02, &k); return txt_draw(x, y, s, k); }
    if (c != 0x1F) return txt_draw(x, y, &c, 1);
    extern const u8 *dlg_pad_codes(u8 n);
    const u8 *t = dlg_pad_codes(text_pack_next(p));
    u16 n = 0;
    while (n < 8 && t[n]) n++;
    return txt_draw(x, y, t, n);
}
volatile u8 dbg_scene_wait DBG_RAM;
volatile u16 dbg_scene_chars DBG_RAM;
static void scene_page_wait(bool key)
{
    if (DBG) dbg_scene_wait = 1;
    scene_wait(key && !DBGV(battle_autoplay) ? 0xffff : 240);
    if (DBG) dbg_scene_wait = 0;
    if (DBG) dbg_scene_chars = 0;
}
COLD_OS static void scene_dlg(const u8 *s)
{
    u16 x = 4, line = 0;
    bool waited = FALSE;
    if (DBG) dbg_scene_chars = 0;
    TextPack r, start[3];
    text_pack_init(&r, s, FALSE);
    start[0] = r;
    txt_small = FALSE;
    obj_battle_res_text(FALSE);
    scene_frame();
    txt_tiles_end_blank();
    txt_fill(0, 0, TXT_W * 8, 56);
    {
        u8 m = txt_rows_max;
        s16 q = divs_hw((s16)3584 - (s16)DMA_getQueueTransferSize(), 896);
        txt_rows_max = q < 0 ? 0 : q > 3 ? 3 : q;
        txt_flush(0, 7);
        if (txt_pending()) scene_frame();
        txt_rows_max = 4;
        dlg_settle(0, 7);
        txt_rows_max = m;
    }
    txt_tiles_show();
    for (u8 c = text_pack_next(&r); c; c = text_pack_next(&r)) {
        if (c == 0x01) {
            x = 4;
            dlg_settle(line * 2, line * 2 + 1);
            if (line < 2) { start[++line] = r; continue; }
            start[0] = start[1]; start[1] = start[2]; start[2] = r;
            dlg_line_clear(2);
            dlg_settle(4, 5);
            for (u16 k = 0; k < 2; k++) {
                txt_fill(0, k * 16, TXT_W * 8, k * 16 + 16);
                u16 kx = 4;
                TextPack p = start[k];
                for (u8 ch = text_pack_next(&p); ch && ch != 0x01; ch = text_pack_next(&p))
                    if (ch != 0x12) kx = scene_code(&p, ch, kx, DLG_LINE(k));
            }
            txt_rows_max = 4;
            dlg_settle(0, 3);
            txt_rows_max = 3;
            continue;
        }
        if (c == 0x12) { txt_flush(0, 7); scene_page_wait(TRUE); waited = TRUE; continue; }
        waited = FALSE;
        if (IS_NAME(c)) {
            u16 k;
            for (const u8 *s = char_name_now(c - 0x02, &k); k; k--, s++) {
                if (DBG) dbg_scene_chars++;
                x = txt_draw(x, DLG_LINE(line), s, 1);
                txt_flush(line * 2, line * 2 + 1); scene_frame();
            }
            continue;
        }
        if (DBG && c >= 0x20) dbg_scene_chars++;
        x = scene_code(&r, c, x, DLG_LINE(line));
        if (c >= 0x20) { txt_flush(line * 2, line * 2 + 1); scene_frame(); }
    }
    txt_flush(0, 7);
    if (!waited) scene_page_wait(FALSE);
    txt_small = TRUE;
    txt_tiles_begin(btl_spare());
    obj_battle_res_text(TRUE);
}

static bool run_said;

static u16 run_difficulty(bool *cant)
{
    u16 d = 0;
    u8 sides = 0;
    *cant = FALSE;
    for (u16 i = 0; i < nmon; i++) {
        if (!mon[i].alive || mon[i].hidden) continue;
        if (mon[i].d->status & 0x08) *cant = TRUE;
        d += (mon[i].d->status & 0x01) ? 6 : 2;
        if (btl_type == 2) sides |= mon_side(i);
    }
    if (sides == 3) *cant = TRUE;
    return btl_type == 3 || preempt ? 0 : d;
}

static u8 run_diff;
static void run_refresh(void)
{
    run_diff = run_difficulty(&run_cant);
}

static bool can_run_now(void)
{
    bool cant;
    run_difficulty(&cant);
    return can_run && !in_scene && !cant;
}

static bool run_act;
static void run_try(bool now)
{
    if (!now || !run_held) return;
    if (run_cant) { run_act = TRUE; return; }
    for (u16 i = 0; i < npty; i++) if (pty[i].ran) run_act = TRUE;
}

static void check_run_away(u8 i)
{
    if (!run_held || acts_enemy(i)) return;
    u16 d = run_diff;
    if (d) {
        u16 f = ((char_prop_tbl[pch(i)->actor * 22 + 21] & 3) ^ 3) + 2;
        pty[i].run += rnd(f) + 1;
        if (pty[i].run < d) return;
    }
    pty[i].ran = TRUE;
    if (!d) run_try(TRUE);
}

static void run_held_set(u16 held)
{
    extern bool btl_no_run;
    run_held = !battle_over && !in_scene && !(form->prop[3] & 0x01) && !btl_no_run && ((held & (BUTTON_Y | BUTTON_Z)) == (BUTTON_Y | BUTTON_Z) || (held & (BUTTON_A | BUTTON_B)) == (BUTTON_A | BUTTON_B));
}
static bool update_escape(u16 held)
{
    (void)held;
    if (!run_held) { run_said = run_act = FALSE; return FALSE; }
    if (!run_act) return FALSE;
    run_act = FALSE;
    if (run_cant) {
        if (!run_said && !menu_open && !name_bar) show_msg(9, 0, 0);
        run_said = TRUE;
        return FALSE;
    }
    u16 m = 0;
    u8 last = 0;
    for (u16 i = 0; i < npty; i++)
        if (pty_alive(i) && pty[i].ran && pty[i].ready
            && !(btl_ent[i].st[0] & ST1_ZOMBIE) && !(btl_ent[i].st[3] & ST4_HIDE)) {
            m |= 1 << pty[i].slot; last = pty[i].slot;
            pty[i].ready = pty[i].queued = FALSE;
            pty[i].atb = 0;
            if (menu_open && cur_actor == i) close_menu();
        }
    for (u16 i = 0; i < npty; i++) pty[i].ran = FALSE;
    if (m && btl_type == 2) {
        u8 left = 0;
        for (u16 i = 0; i < nmon; i++) if (mon_up(i)) left |= mon_side(i) & 1;
        for (u16 i = 0; i < npty; i++) {
            if (PTY_RIGHT(i) == left) pty_turn ^= 1 << i;
            btl_chars[pty[i].slot].facing = !left;
        }
    }
    if (m) { anim_live = TRUE; btl_play_cmd(303, last, m, FALSE); anim_live = FALSE; }
    bool any_left = FALSE, someone = FALSE;
    for (u16 i = 0; i < npty; i++) {
        if (pty_hp(i) && (m >> pty[i].slot & 1)) {
            pty[i].gone = TRUE;
            char_left |= 1 << i;
            any_left = TRUE;
        }
        if (pty_hp(i)) someone = TRUE;
    }
    if (any_left) refresh_window();
    if (someone) return FALSE;
    for (u16 i = 0; i < npty; i++) if (pch(i)->hp && (char_left >> i & 1)) return TRUE;
    return FALSE;
}

void btl_scene_frame(void) { scene_frame(); }
void btl_scene_dlg(u8 id, bool top) { (void)top; scene_dlg(bdlg_tbl[id]); }
void btl_scene_window(bool open)
{
    in_scene = open;
    if (!open) refresh_window();
}

void btl_attack_anim(u8 id)
{
    (void)id;
    for (u16 k = 0; k < 3; k++) { screen_flash(0xe0); scene_wait(24); }
}

static void aura_put(u16 t, const u32 *rows);
static u16 glow_ground;
static u16 glow_pp;
static u16 glow_party[16];
static u8 glow_tint;
static u16 glow_add(u16 a, u16 b)
{
    u16 o = 0;
    for (u16 ch = 0; ch < 3; ch++) {
        u16 v = ((a >> (1 + ch * 4)) & 7) + ((b >> (1 + ch * 4)) & 7);
        o |= (v > 7 ? 7 : v) << (1 + ch * 4);
    }
    return o;
}
static u16 vram_pixel(u16 x, u16 y)
{
    u16 sr = vdp_lock();
    *(vu32 *)VDP_CTRL_PORT = VDP_READ_VRAM_ADDR(bgb_addr + (((y >> 3) << planeWidthSft) + (x >> 3)) * 2);
    u16 e = *(vu16 *)VDP_DATA_PORT;
    u16 row = (e & 0x1000) ? 7 - (y & 7) : (y & 7), col = (e & 0x800) ? 7 - (x & 7) : (x & 7);
    *(vu32 *)VDP_CTRL_PORT = VDP_READ_VRAM_ADDR((e & 0x7ff) * 32 + row * 4 + (col >> 2) * 2);
    u16 w = *(vu16 *)VDP_DATA_PORT;
    vdp_unlock(sr);
    u16 v = (w >> (12 - (col & 3) * 4)) & 15;
    return pal_cur[((e >> 13) & 3) * 16 + v];
}
static u16 lum3(u16 c) { return (c >> 1 & 7) + (c >> 5 & 7) + (c >> 9 & 7); }
static u16 ground_mean(u16 x, u16 y, u16 dx, u16 dy)
{
    u16 r = 0, g = 0, bl = 0;
    for (u16 k = 0; k < 4; k++) {
        u16 c = vram_pixel(x + k * dx, y + k * dy);
        r += (c >> 1) & 7; g += (c >> 5) & 7; bl += (c >> 9) & 7;
    }
    return ((r + 2) >> 2) << 1 | ((g + 2) >> 2) << 5 | ((bl + 2) >> 2) << 9;
}
static u16 glow_dark;
static u8 glow_mid;
static bool glow_split;
static __attribute__((optimize("Os"))) void glow_sample(void)
{
    glow_ground = ground_mean(112, 104, 9, 7);
    glow_dark = ground_mean(8, 40, 4, 3);
    glow_mid = (lum3(glow_ground) + lum3(glow_dark) + 1) >> 1;
    glow_split = lum3(glow_ground) >= lum3(glow_dark) + 5;
}
static __attribute__((optimize("Os"))) void glow_tint_set(u8 t)
{
    if (t == glow_tint) return;
    glow_tint = t;
    for (u16 k = 1; k < 16; k++) {
        if (k >= 8 && k <= 10) continue;
        pal_cur[16 + k] = glow_add(form->pal[k], t << 9);
    }
    u16 tc = t == 2 ? (7 << 9 | 1 << 5) : t == 1 ? 3 << 9 : 0;
    for (u16 k = 1; k < 15; k++) pal_cur[glow_pp + k] = glow_add(glow_party[k], tc);
    pal_unmod(16, 16);
    pal_unmod(glow_pp, 16);
    pal_changed();
}
extern s16 btl_aura_x0(void), btl_aura_y0(void);
extern u32 btl_aura_row(s16 x, s16 y);
static const u8 glow_order[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
static u8 glow_want, glow_rank;
static s16 glow_cy, glow_cx = -1;
#define GLOW_BUDGET 8
static __attribute__((noinline, optimize("Os"))) u16 glow_cell(s16 cx, s16 cy, const u8 (*rc)[16], const u8 *re)
{
    Mon *m = &mon[0];
    const u8 *map = FORM_MAP(form, 0), *pair = mon_lut_buf;
    u32 d[8], ar[8];
    u8 rr = 0;
    for (u16 r = 0; r < 8; r++) {
        u32 a = ar[r] = btl_aura_row(cx * 8, cy * 8 + r), t = a ^ 0x77777777UL;
        if ((a | a >> 1 | a >> 2) & (t | t >> 1 | t >> 2) & 0x11111111UL) rr |= 1 << r;
    }
    if (!rr) return 1;
    s16 tx = cx - m->x, ty = cy - m->y;
    bool in = tx >= 0 && ty >= 0 && tx < m->size && ty < m->size;
    u16 k = in ? ty * m->size + tx : 0;
    u16 vt = in ? mon_slot_of(0, k) : 0xffff;
    const u32 *src = vt != 0xffff && mon_ix(0)[k] ? mon_tile(0, k) : NULL;
    const u8 *ra = rc[glow_split && lum3(vram_pixel(cx * 8 + 4, cy * 8 + 4)) < glow_mid];
    u8 ring = 0;
    for (u16 r = 0; r < 8; r++) {
        u32 a = ar[r], sv = src ? src[r] : 0, o = 0;
        if (!(rr >> r & 1)) {
            d[r] = (u32)pair[sv >> 24] << 24 | (u32)pair[(sv >> 16) & 255] << 16 | (u16)(pair[(sv >> 8) & 255] << 8 | pair[sv & 255]);
            continue;
        }
        for (u16 j = 0; j < 4; j++, a <<= 8, sv <<= 8) {
            u8 ab = a >> 24, sb = sv >> 24, eh = sb >> 4, el = sb & 15, vh = ab >> 4, vl = ab & 15;
            u8 qh = eh ? re[vh] : ra[vh], ql = el ? re[vl] : ra[vl];
            ring |= qh | ql;
            o = o << 8 | (qh ? qh : map[eh]) << 4 | (ql ? ql : map[el]);
        }
        d[r] = o;
    }
    if (!ring) return 2;
    if (vt != 0xffff) {
        bool was = mon_ix(0)[k] != 0;
        aura_put(m->tile + vt, d);
        slide_used[0][ty] |= 1 << tx;
        if (!was) draw_monster(0, TRUE);
        return 4;
    }
    u16 t0 = aura_borrow ? aura_top - AURA_CELLS : aura_t0, tn = aura_borrow ? AURA_CELLS : aura_tn;
    if (aura_n >= tn || aura_n >= AURA_CELLS) return 2;
    u16 t = t0 + aura_n;
    aura_cell[aura_n][0] = cx; aura_cell[aura_n][1] = cy;
    aura_n++;
    aura_put(t, d);
    bool lk = hud_on || btl_curtain_on;
    u16 sr = lk ? vdp_lock() : 0;
    *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR(bga_addr + ((cy << planeWidthSft) + cx) * 2);
    *(vu16 *)VDP_DATA_PORT = TILE_ATTR_FULL(PAL1, 0, 0, 0, t);
    if (lk) vdp_unlock(sr);
    return 4;
}
static __attribute__((noinline, optimize("Os"))) void glow_work(void)
{
    if (!btl_mon_own || glow_rank > glow_want) return;
    if (lut_of != 0xfe) {
        const u8 *map = FORM_MAP(form, 0);
        for (u16 b = 0; b < 256; b++) mon_lut_buf[b] = map[b >> 4] << 4 | map[b & 15];
        lut_of = 0xfe;
    }
    u8 rc[2][16], re[16];
    for (u16 v = 0; v < 16; v++) {
        bool on = v && v < 7;
        u8 pr = on ? 8 + ((v - 1) >> 1) : 0, dk = on ? 9 + (v > 3) : 0;
        rc[0][v] = glow_split ? (on ? 8 : 0) : pr;
        rc[1][v] = re[v] = glow_split ? dk : pr;
    }
    s16 ax = btl_aura_x0(), ay = btl_aura_y0();
    s16 cx0 = max(ax, 0) >> 3, cx1 = min(32, (ax + 256 + 7) >> 3), cy0 = max(ay, 0) >> 3, cy1 = min(19, (ay + 256 + 7) >> 3);
    s16 budget = GLOW_BUDGET;
    while (budget > 0 && glow_rank <= glow_want) {
        if (glow_cy < cy0) glow_cy = cy0;
        if (glow_cy >= cy1) { glow_rank++; glow_cy = cy0; glow_cx = -1; continue; }
        if (glow_cx < 0) {
            u16 ph = 0;
            while (ph < 4 && glow_order[glow_cy & 3][ph] != glow_rank - 1) ph++;
            if (ph == 4) { glow_cy++; continue; }
            glow_cx = cx0 + ((ph - cx0) & 3);
        }
        if (glow_cx >= cx1) { glow_cy++; glow_cx = -1; continue; }
        budget -= glow_cell(glow_cx, glow_cy, (const u8 (*)[16])rc, re);
        glow_cx += 4;
    }
}
void btl_glow_work(void) { glow_work(); }
static __attribute__((noinline, optimize("Os"))) void esper_glow(u8 lv)
{
    if (!lv) {
        glow_sample();
        glow_pp = (btl_eff_pal == PAL3 ? PAL2 : PAL3) * 16;
        memcpy(glow_party, pal_cur + glow_pp, 32);
        glow_tint = 0;
        aura_n = 0;
        glow_want = 0; glow_rank = 1; glow_cy = 0; glow_cx = -1;
        return;
    }
    glow_tint_set(lv < 6 ? 0 : lv < 11 ? 1 : 2);
    glow_want = lv;
    glow_work();
}
void btl_glow_reset(void) { glow_ground = 0; }
u16 btl_glow_over(u16 c) { if (!glow_ground) glow_sample(); return glow_add(glow_split ? glow_dark : glow_ground, c); }
static u16 col_mean(const u16 *c, u16 n)
{
    u16 o = 0;
    for (u16 ch = 0; ch < 3; ch++) {
        u16 t = 0;
        for (u16 k = 0; k < n; k++) t += (c[k] >> (1 + ch * 4)) & 7;
        o |= (((u16)mulu_hw(t, n == 3 ? 171 : 85) + 256) >> 9) << (1 + ch * 4);
    }
    return o;
}
__attribute__((optimize("Os"))) void btl_aura_colours(const u16 *c)
{
    if (glow_split) {
        pal_cur[16 + 8] = glow_add(glow_ground, col_mean(c, 6));
        pal_cur[16 + 9] = glow_add(glow_dark, col_mean(c, 3));
        pal_cur[16 + 10] = glow_add(glow_dark, col_mean(c + 3, 3));
        pal_load(16 + 8, 3);
        return;
    }
    for (u16 j = 0; j < 3; j++) {
        u16 a = glow_add(glow_ground, c[2 * j]), b = glow_add(glow_ground, c[2 * j + 1]);
        u16 la = (a >> 1 & 7) + (a >> 5 & 7) + (a >> 9 & 7), lb = (b >> 1 & 7) + (b >> 5 & 7) + (b >> 9 & 7);
        pal_cur[16 + 8 + j] = la >= lb ? a : b;
    }
    pal_load(16 + 8, 3);
}
static void aura_put(u16 t, const u32 *rows)
{
    bool lk = hud_on || btl_curtain_on;
    u16 sr = lk ? vdp_lock() : 0;
    *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR(t * 32);
    for (u16 r = 0; r < 8; r++) { *(vu16 *)VDP_DATA_PORT = rows[r] >> 16; *(vu16 *)VDP_DATA_PORT = rows[r]; }
    if (lk) vdp_unlock(sr);
}
bool btl_bake_aura(u8 lv)
{
    if (!btl_mon_own) return FALSE;
    if (!lv) {
        esper_glow(0);
        aura_borrow = aura_tn < 16 && aura_top >= mon_vram_end + AURA_CELLS;
        return aura_borrow || aura_tn;
    }
    esper_glow(lv);
    return TRUE;
}

void btl_esper_regroup(void)
{
    if (!btl_mon_own || btl_eff_pal != PAL1) return;
    for (u16 i = 0; i < npty; i++)
        if (pch(i)->actor == 0) {
            obj_battle_regroup(pty[i].ch, 2);
            btl_eff_pal = PAL3;
            pal_cur[48 + 2] = 0xEEE;
            pal_changed();
            return;
        }
}

__attribute__((noinline, optimize("Os"))) void btl_sparkle(u8 n)
{
    const u8 *map = FORM_MAP(form, 0);
    for (u16 s = 1; s < 16; s++) if (s < 8 || s > 10 || !btl_mon_own) pal_cur[16 + s] = form->pal[s];
    for (u16 v = 1; v < 16; v++)
        if (map[v] && btl_event_pal[n][v] != btl_event_pal[0][v]) pal_cur[16 + map[v]] = btl_event_pal[n][v];
    extern void pal_unmod(u16 first, u16 n);
    pal_unmod(16, 16);
    pal_changed();
}

__attribute__((optimize("Os"))) void btl_unbake_aura_mon(void)
{
    if (!btl_mon_own) return;
    Mon *m = &mon[0];
    const MonsterGfx *g = &monster_gfx[m->d->gfx];
    memcpy(pal_cur + 16, form->pal, 32);
    pal_cur[16] = 0;
    memcpy(pal_cur + glow_pp + 1, glow_party + 1, 28);
    glow_tint = 0;
    pal_changed();
    const u8 *t = g->ix;
    for (u16 ty = 0; ty < 16; ty++) {
        slide_used[0][ty] = 0;
        for (u16 tx = 0; ty < m->size && tx < m->size; tx++, t++)
            if (*t) slide_used[0][ty] |= 1 << tx;
    }
    mon_load_pc(0, m->tile, NULL, FALSE);
    draw_monster(0, TRUE);
}
void btl_unbake_aura_side(void)
{
    for (u16 k = 0; k < aura_n; k++) {
        bool lk = hud_on || btl_curtain_on;
        u16 sr = lk ? vdp_lock() : 0;
        *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR(bga_addr + ((aura_cell[k][1] << planeWidthSft) + aura_cell[k][0]) * 2);
        *(vu16 *)VDP_DATA_PORT = 0;
        if (lk) vdp_unlock(sr);
    }
    aura_n = 0;
    aura_borrow = FALSE;
}

u8 btl_mon_facing(u8 m) { return mon[m].flip ^ mon[m].conf ^ 1; }
u8 btl_slot_obj(u8 slot) { return slot < npty ? pty[slot].ch : 0xff; }

void btl_mon_flip(u8 m)
{
    if (m >= nmon || !mon[m].alive || mon[m].hidden) return;
    draw_monster(m, FALSE);
    mon[m].flip = !mon[m].flip;
    draw_monster(m, TRUE);
}
void btl_mon_vflip(u8 m)
{
    if (m < nmon && m == sink_m && sink_lift) { mon[m].vflip = !mon[m].vflip; return; }
    if (m >= nmon || !mon[m].alive || mon[m].hidden) return;
    draw_monster(m, FALSE);
    mon[m].vflip = !mon[m].vflip;
    draw_monster(m, TRUE);
}

void btl_mon_box(u8 m, s16 *cx, s16 *cy, s16 *top, s16 *bottom, u8 *w)
{
    u8 ww, hh;
    if (m >= nmon) { *cx = *cy = *top = *bottom = 0; *w = 0; return; }
    mon_center(m, cx, cy);
    mon_extent(m, &ww, &hh);
    *top = *cy - hh * 4;
    *bottom = *cy + hh * 4;
    *w = ww;
}

static const u16 item_anim_prop[32] = {
    0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 402, 337, 338, 339, 340, 341, 342, 343, 344,
    345, 346, 347, 348, 349, 350, 351, 352, 353, 354, 355, 356, 357, 358, 359, 0xffff };

static u16 anim_missed(void)
{
    u16 m = 0;
    for (u16 i = 0; i < npty; i++) if (btl_res.miss & BTL_MASK(i)) m |= 1 << pty[i].slot;
    for (u16 i = 0; i < nmon; i++) if (btl_res.miss & BTL_MASK(ENT_MON(i))) m |= 1 << (4 + i);
    return m;
}
COLD_OS static bool play_spell_anim(const Action *a)
{
    if (btl_res.runic) {
        u16 m = 0;
        for (u16 i = 0; i < npty; i++) if (btl_res.runic & BTL_MASK(i)) m |= 1 << pty[i].slot;
        for (u16 i = 0; i < nmon; i++) if (btl_res.runic & BTL_MASK(ENT_MON(i))) m |= 1 << (4 + i);
        u8 at = a->by_party ? pty[a->who].slot : 0x84 + a->who;
        anim_live = TRUE;
        bool shown = btl_play_cmd(275, at, m, FALSE);
        anim_live = FALSE;
        return shown;
    }
    memset(btl_fight_block, 0, 4);
    for (u16 i = 0; i < npty && i < 4; i++) btl_fight_block[pty[i].slot & 3] = btl_res.block[i];
    if (a->kind == ACT_FIGHT || a->kind == ACT_CAPTURE ||
        (btl_cover && !a->by_party && a->kind == ACT_ATTACK && a->arg == ATK_BATTLE)) {
        u16 targets = a->target_party ? (a->target < npty ? 1 << pty[a->target].slot : 0)
                                       : (a->target < nmon && mon[a->target].alive ? 1 << (4 + a->target) : 0);
        u8 idx = a->by_party ? (u8)(rage_act ? rage_tbl[pty[a->who].rage].item + 1 :
                                    (btl_fight_hand == 1 ? pch(a->who)->shield : pch(a->who)->weapon) + 1)
                             : (u8)(mon[a->who].d->prop[26] + 1);
        if (btl_wpn.anim) idx = btl_wpn.anim;
        anim_live = TRUE;
        if (rage_act) btl_play_cmd(293, pty[a->who].slot, targets, FALSE);
        bool cap = (a->kind == ACT_CAPTURE || btl_wpn.cmd == CMD_CAPTURE) && a->by_party && targets;
        const u8 again = btl_fight_again;
        if (cap) { btl_play_cmd(386, pty[a->who].slot, targets, FALSE); btl_fight_again = 1; }
        s16 old_x[4], old_y[4];
        u8 orig = btl_protected;
        if (btl_cover) {
            targets = 1 << ent_anim_bit(btl_coverer);
            BtlChar *o = &btl_chars[pty[orig].slot];
            s16 x = o->pos_x, y = o->pos_y;
            bool right = o->facing;
            u8 k = 0;
            for (u16 i = 0; i < npty; i++) if (btl_cover & BTL_MASK(i)) {
                BtlChar *p = &btl_chars[pty[i].slot];
                old_x[i] = p->pos_x; old_y[i] = p->pos_y;
                p->pos_x = x + (right ? 1 : -1) * (k ? 8 : 16);
                p->pos_y = y + (k == 1 ? 8 : k == 2 ? -8 : 0);
                k++;
            }
        }
        u8 v = btl_wpn.cmd == CMD_THROW ? item_jump_throw_anim[idx] : 0x80;
        bool shown = btl_wpn.cmd == CMD_DICE ? btl_play_cmd(btl_wpn.dice[0] == 0x0f ? 381 : 380, pty[a->who].slot, targets, FALSE)
            : !(v & 0x80) ? btl_play_cmd(312 + (v & 0x0f), pty[a->who].slot, targets, FALSE)
            : btl_play_fight(idx, !a->by_party, FALSE, a->by_party ? pty[a->who].slot : 0x84 + a->who, targets, anim_missed());
        for (u16 i = 0; i < npty; i++) if (btl_cover & BTL_MASK(i)) {
            BtlChar *p = &btl_chars[pty[i].slot];
            p->pos_x = old_x[i]; p->pos_y = old_y[i];
        }
        if (btl_xkill) btl_play_attack(btl_xkill, pty[a->who].slot, targets, 0, 0);
        if (cap) btl_play_cmd(387, pty[a->who].slot, targets, FALSE);
        btl_fight_again = again;
        anim_live = FALSE;
        return shown;
    }
    u16 targets = 0;
    if (act_both(a)) {
        u16 m = action_targets(a) | btl_res.targets;
        for (u16 i = 0; i < BTL_N; i++) if (m & BTL_MASK(i)) targets |= 1 << ent_anim_bit(i);
    } else if (a->target_party) {
        for (u16 i = 0; i < npty; i++)
            if (act_hits(a, i) && !pty[i].gone) targets |= 1 << pty[i].slot;
    } else
        for (u16 i = 0; i < nmon; i++)
            if (act_hits(a, i) && in_side(a, i) && mon[i].alive && !mon[i].hidden &&
                !(a->by_party && mon[i].untargetable)) targets |= 1 << (4 + i);
    u8 attacker = a->by_party ? pty[a->who].slot : 0x84 + a->who;
    bool shown = FALSE;
    u16 reflected = 0;
    for (u16 i = 0; i < BTL_N; i++)
        if (btl_refl_to[i] != 0xff) reflected |= 1 << ent_anim_bit(i);
    anim_live = TRUE;
    if (a->kind == ACT_ITEM) {
        if (a->by_party) btl_play_cmd(282, attacker, targets, FALSE);
        u16 p = a->arg >= 0xe0 ? item_anim_prop[a->arg - 0xe0] : 0xffff;
        if (a->arg < 0xe6 && targets) shown = btl_play_attack(item_prop[a->arg * 30 + 18] & 0x3f, attacker, targets, 0, reflected);
        else if (targets && p != 0xffff) shown = btl_play_cmd(p, attacker, targets, TRUE);
    } else if (a->kind == ACT_JUMP) {
        if (!a->by_party) {
            mon_air &= ~(1 << a->who);
            btl_ent[ENT_MON(a->who)].st[3] &= ~ST4_HIDE;
            shown = btl_play_cmd(btl_res.hit ? 297 : 299, attacker, targets, FALSE);
            btl_mon_jump(a->who, 0, 0, FALSE);
            mon_ground(a->who);
        } else {
        const Char *c = pch(a->who);
        u8 id = (item_prop[c->weapon * 30] & 7) == 1 ? c->weapon : (item_prop[c->shield * 30] & 7) == 1 ? c->shield : 0xff;
        u8 j = id == 0xff ? 0 : item_jump_throw_anim[id + 1] >> 4 & 7;
        btl_dragon_horn = (a->arg & 3) != 0;
        shown = btl_play_cmd(!targets ? 298 : j ? 303 + j : 279, attacker, targets ? targets : 1 << attacker, FALSE);
        btl_dragon_horn = FALSE;
        }
    } else if (a->kind == ACT_TOOLS) {
        if (targets) shown = btl_play_cmd(328 + btl_tool_anim(a->arg), attacker, targets, FALSE);
    } else if (a->kind == ACT_THROW) {
        u8 v = item_jump_throw_anim[a->arg + 1];
        if (!targets) ;
        else if (v & 0x80) shown = btl_play_fight(a->arg + 1, FALSE, FALSE, attacker, targets, anim_missed());
        else shown = btl_play_cmd(312 + (v & 0x0f), attacker, targets, FALSE);
    } else if (a->kind == ACT_CMDATK) {
        const CmdAtk *ca = cmd_atk(a->arg);
        if (targets) {
            if (ca->step && a->by_party) btl_play_cmd(282, attacker, targets, FALSE);
            shown = btl_play_cmd(ca->anim, attacker, targets, FALSE);
        }
    } else if (a->kind == ACT_MORPH || a->kind == ACT_REVERT) {
        shown = btl_play_cmd(a->kind == ACT_MORPH ? 283 : 288, attacker, 1 << attacker, FALSE);
    } else if (a->kind == ACT_RUNIC) {
        shown = btl_play_cmd(292, attacker, 1 << attacker, FALSE);
    } else if (a->kind == ACT_POSSESS) {
        if (!btl_res.hit) btl_play_cmd(282, attacker, targets, FALSE);
        else if (targets) shown = btl_play_cmd(278, attacker, targets, FALSE);
    } else if (a->kind == ACT_SKETCH) {
        shown = btl_play_sketch(attacker, targets, anim_missed());
    } else if (a->kind == ACT_STEAL) {
        if (targets) shown = btl_play_cmd(a->by_party ? 289 : 405, attacker, targets, FALSE);
    } else if ((a->kind == ACT_SPELL && a->arg == SP_SPECIAL) || (a->kind == ACT_ATTACK && a->arg == ATK_SPECIAL)) {
        if (!a->by_party) shown = btl_play_fight(mon[a->who].d->special_anim, TRUE, TRUE, attacker, targets, anim_missed());
        else {
            shown = btl_play_fight(btl_ent[a->who].special_anim, TRUE, TRUE, attacker, targets, anim_missed());
        }
    } else if (a->kind == ACT_ATTACK && a->arg == ATK_BATTLE && !a->by_party) {
        shown = btl_play_fight((u8)(mon[a->who].d->prop[26] + 1), TRUE, FALSE, attacker, targets, anim_missed());
    } else if (a->kind == ACT_ATTACK || a->kind == ACT_SPELL) {
        if (dance_anim) btl_play_cmd(293, attacker, targets, FALSE);
        else if (blitz_anim) btl_play_cmd(291, attacker, targets, FALSE);
        else if (swd_act && swd_first) btl_play_cmd(290, attacker, targets, FALSE);
        else if (a->kind == ACT_SPELL && a->by_party && !SP_MAGITEK(a->arg) && a->arg < 0x51 && targets)
            btl_play_cmd(a->arg < 0x18 ? 284 : a->arg < ATK_FIRST_GENJU ? 285 : 286, attacker, 1 << (attacker & 3), TRUE);
        else if (a->kind == ACT_SPELL && a->by_party && a->arg >= ATK_FIRST_LORE && a->arg < ATK_FIRST_LORE + 24)
            btl_play_cmd(287, attacker, 1 << (attacker & 3), TRUE);
        if (!(swd_act && swd_stance)) shown = btl_play_attack(a->arg, attacker, targets, anim_missed(), reflected);
    }
    dance_anim = blitz_anim = FALSE;
    anim_live = FALSE;
    btl_echo_slot = 0xff;
    return shown;
}

static void run_event(u8 n)
{
    bool was = in_scene;
    in_scene = TRUE;
    btl_event(n);
    in_scene = was;
    refresh_window();
}

static void plane_scroll(void)
{
    hud_vlines(NULL, NULL, 0);
    hud_vwave(NULL, 0);
    hud_bands_off();
    hud_fx(FALSE);
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    VDP_setHorizontalScroll(BG_A, 0);
    VDP_setHorizontalScroll(BG_B, 0);
}

void battle_run(u8 group)
{
    u8 field_song = song_cur, page = bank7_page;
    if (DBG) dbg_form_id = 0xffff;
    battle_active = TRUE;
    battle_result = 0;
    setup(group);
    if (!(form->prop[3] & 0x80) && !(battle_11e4 & 8))
        sound_play_song(cai && cai->song != 0xff ? cai->song : battle_songs[(form->prop[3] >> 3) & 7], 0);
    else if (!song_cur && song_before_battle) {
        sound_play_song(song_before_battle, 0);
        field_song = song_before_battle;
    }
    song_before_battle = 0;
    if (!npty || (!nmon && !enemy_chars)) {
        txt_small = FALSE; txt_tiles_end(); battle_active = FALSE; plane_scroll(); bank7_set(page); gfx_undo(); return; }
    extern bool btl_no_run;
    battle_over = escaped = timed_out = run_said = item_escape = run_held = run_act = btl_no_run = FALSE;
    for (u16 i = 0; i < npty; i++) { pty[i].run = pty[i].dc = 0; pty[i].ran = FALSE; }
    battle_entry();
    if (group == 77) {
        run_event(4);
        if (brightness) fade_out(0x08);
        while (brightness) scene_frame();
        goto done;
    }
    battle_over = escaped = run_said = item_escape = FALSE;
    cur_mem_load();
    victory_t = 0;
    for (u16 i = 0; i < npty; i++) { pty[i].run = pty[i].dc = 0; pty[i].ran = FALSE; }
    nrw = 0;
    run_refresh();
    if (!(form->prop[3] & 0x04)) {
        u8 msg = btl_type == 1 ? 0x23 : btl_type == 2 ? 0x25 : btl_type == 3 ? 0x24 : 0;
        if ((btl_type == 0 || btl_type == 3) && preempt) msg = 0x22;
        if (msg) show_msg(msg, 0, 0);
    }
    u16 end_t = 0, fade_at = 0;
    u32 spoil_exp = 0, spoil_gp = 0;
    u8 rw_k = 0;
    u16 msg_prev = 0xffff;
    joy_prev = 0;
    while (TRUE) {
        extern volatile u8 dbg_case[6];
        if (DBG && dbg_case[0]) {
            btl_targetable = 0;
            for (u16 i = 0; i < BTL_N; i++) if (btl_ent[i].present) btl_targetable |= BTL_MASK(i);
            btl_free_cast = FALSE;
            btl_attack(dbg_case[0] - 1, dbg_case[1], dbg_case[2], dbg_case[3] << 8 | dbg_case[4]);
            dbg_case[0] = 0;
            dbg_case[5]++;
            BTL_VBLANK(SYS_doVBlankProcess());
            continue;
        }
        BP_IN(0);
        zbe++;
        u16 p = PAD();
        if (DBGV(battle_autoplay) == 4 && can_run && !in_scene) {
            bool cant;
            run_difficulty(&cant);
            if (!cant) p |= AP_RUN;
        }
        ap_running = FALSE;
        if (DBGV(battle_autoplay) == 3 && !can_run && !in_scene && (DBGV(dbg_plan[0]) & 1)) p |= AP_RUN;
        if (DBGV(battle_autoplay) == 3 && can_run && !in_scene && (DBGV(dbg_plan[0]) & 1)) {
            bool cant;
            run_difficulty(&cant);
            if (!cant) p |= AP_RUN;
        }
        if (DBGV(battle_autoplay) == 3 && can_run && !in_scene && (ap_stalled() | ap_flee())) {
            bool cant;
            run_difficulty(&cant);
            if (!cant) { p |= AP_RUN; ap_running = TRUE; }
        }
        msg_tick(p & ~msg_prev & BTN_CONFIRM);
        msg_prev = p;
        BP_OUT(0);
        run_held_set(p);
        bool away = !battle_over && !acting && (item_escape || update_escape(p));
        if (!acting) run_refresh();
        if (away) {
            battle_over = escaped = TRUE;
            party_won = FALSE;
            battle_vars[12] |= 0x10;
            if (menu_open) close_menu();
        } else if (!battle_over) {
            if (acting) update_action();
#ifndef SHOWCASE
            { BP_IN(2); menu_tick(); BP_OUT(2); }
#endif
            bool fell = FALSE;
            for (u16 i = 0; i < npty; i++) if (pch(i)->actor == 14 && !pch(i)->hp && !pty[i].gone) fell = TRUE;
            bool ended = !acting && !flow_busy() && (fell || !any_mon_alive() || !any_pty_alive());
            if (!acting && !flow_busy() && !fell && (battle_switches[8] & 0x20)) {
                battle_vars[12] |= 0x20;
                battle_over = timed_out = TRUE;
                party_won = FALSE;
                ended = FALSE;
                if (menu_open) close_menu();
            }
            if (ended && !fell && !any_mon_alive() && gau_appears()) ended = FALSE;
            if (!acting && !ended && !(dlg_hold && msg_busy())) {
                extern void btl_dbg_evanim(u16 mons);
                u16 mons = 0;
                for (u16 m = 0; m < nmon; m++) if (mon[m].alive) mons |= 1 << m;
                btl_dbg_evanim(mons);
                extern void btl_dbg_prop(u16 mons);
#ifdef SHOWCASE
                show_tick(mons);
                if (0)
#else
                btl_dbg_prop(mons);
#endif
                battle_step();
            }
            if (ai_ended) break;
            bool left = FALSE;
            for (u16 i = 0; i < npty; i++) if ((char_left >> i & 1) && !(enemy_chars >> i & 1)) left = TRUE;
            if (ended && !fell && left && !any_pty_alive()) {
                battle_over = escaped = TRUE;
                party_won = FALSE;
                battle_vars[12] |= 0x10;
                if (menu_open) close_menu();
            } else if (ended) {
                battle_over = TRUE;
                party_won = !fell && any_pty_alive();
                for (u16 i = 0; i < npty; i++) jump_ground(i);
                if (menu_open) close_menu();
                if (!party_won) show_msg(fell ? 0x36 : 0x29, 0, 0);
                if (party_won && !(form->prop[1] & 0x02)) {
                    if (!(battle_11e4 & 8)) sound_play_song(0x2f, 0);
                    for (u16 i = 0; i < npty; i++)
                        btl_chars[pty[i].slot].dead = !!(btl_ent[i].st[0] & (ST1_DEAD | ST1_PETRIFY));
                    btl_event(1);
                }
            }
        } else if (++end_t == 90) {
            if (party_won) {
                save_morph();
                win_battle(&spoil_exp, &spoil_gp);
                rw_k = 0;
                if (nrw) reward_msg(0, spoil_exp, spoil_gp);
            } else if (!escaped && !timed_out) battle_switches[8] |= 1;
        } else if (end_t > 90 && !fade_at) {
            if (msg_busy()) {}
            else if (party_won && ++rw_k < nrw) reward_msg(rw_k, spoil_exp, spoil_gp);
            else { fade_at = end_t + 1; fade_out(0x08); }
        } else if (fade_at && end_t > fade_at && !brightness) break;
        if (battle_over && jumping) for (u16 i = 0; i < npty; i++) jump_ground(i);
        if (battle_over) victory_t++;
        { BP_IN(4); txt_update(); BP_OUT(4); }
        { BP_IN(5); update_gauges(); BP_OUT(5); }
        { BP_IN(6); draw_sprites(); BP_OUT(6); }
        dec_timers_menu_battle();
        game_frame++;
        { BP_IN(9); sfx_update(); BP_OUT(9); }
        { BP_IN(10); screen_update(); BP_OUT(10); }
        extern volatile u8 dbg_hp;
        if (DBGV(dbg_hp) == 3) {
            for (u16 k = 0; k < nmon; k++) if (btl_ent[4 + k].present && btl_ent[4 + k].hp) btl_ent[4 + k].hp = 1;
            for (u16 k = 0; k < npty; k++) if ((enemy_chars >> k & 1) && btl_ent[k].hp) btl_ent[k].hp = 1;
            dbg_hp = 0;
            sync_from_core();
        }
        if (DBGV(dbg_hp) == 4) {
            btl_ent[0].st[0] |= ST1_PETRIFY;
            pty[0].ready = pty[0].queued = FALSE;
            pty[0].atb = 0;
            if (menu_open && cur_actor == 0) close_menu();
            dbg_hp = 0;
            sync_from_core();
        }
        if (DBGV(dbg_hp)) {
            for (u16 k = 0; k < npty; k++) {
                if (!pty_alive(k) || (enemy_chars >> k & 1)) continue;
                btl_ent[k].hp = DBGV(dbg_hp) == 1 ? btl_ent[k].max_hp : 1;
                if (DBGV(dbg_hp) == 1) btl_ent[k].mp = btl_ent[k].max_mp;
            }
            dbg_hp = 0;
            sync_from_core();
        }
        dbg_frame();
        BTL_VBLANK(SYS_doVBlankProcess());
    }
done:
    {
        u8 lost = battle_switches[8] & 1;
        memcpy(battle_switches, battle_vars + 4, 0x14);
        battle_switches[8] |= lost;
    }
    battle_result = timed_out ? 4 : escaped ? 3 : party_won ? 1 : 2;
    battle_active = FALSE;
    DMA_waitCompletion();
    bank7_set(page);
    for (u16 i = 0; i < npty; i++) pob(i)->spr = pty[i].spr0;
    gfx_undo();
    txt_small = FALSE;
    txt_vbl();
    frames_want = -1;
    txt_tiles = FALSE;
    extern bool event_next_song(void);
    if (battle_result != 2 && event_next_song()) {
        if (!(form->prop[3] & 0x80) && !(battle_11e4 & 8)) sound_fade_out(0x10);
    } else if (battle_result != 2 && !(battle_11e4 & 8)) sound_play_song(field_song, 0);
    plane_scroll();
    VDP_setWindowOnTop(0);
    dlg_init();
    VDP_resetSprites();
    VDP_updateSprites(1, DMA);
    for (u16 i = 0; i < npty; i++) {
        u8 ch = pty[i].ch;
        if (((pch(i)->actor == 0x10 || pch(i)->actor == 0x11) && (btl_ent[i].st[0] & (ST1_DEAD | ST1_PETRIFY | ST1_ZOMBIE))) ||
            (possessed >> i & 1)) char_flags[ch] = 0;
    }
    for (u16 i = 0; i < npty; i++) {
        pch(i)->status1 = btl_ent[i].st[0];
        pch(i)->status4 = btl_ent[i].st[3] & (ST4_FLOAT | ST4_INTERCEPTOR);
    }
    save_morph();
    const Formation *fm = &formations[form_idx];
    if (battle_result == 1 || ai_ended)
        for (u16 k = 0; k < nmon; k++) if (mon_seen >> k & 1) { u16 id = monster_defs[fm->mon[k]].id; met_bits[id >> 3] |= 1 << (id & 7); }
    if (ai_learn_rage)
        for (u16 k = 0; k < fm->n; k++) {
            u16 id = monster_defs[fm->mon[k]].id;
            if (id < 0x100) known_rage[id >> 3] |= 1 << (id & 7);
        }
    if ((battle_result == 1 || ai_ended) && !(fm->prop[3] & 2) && form_id < 0x200) {
        for (u16 k = 0; k < fm->n; k++)
            if (monster_defs[fm->mon[k]].id < 0x100) { veldt_bits[form_id >> 3] |= 1 << (form_id & 7); break; }
    }
}
