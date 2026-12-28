#include "game.h"
#include "dbg.h"
#include "battle_data.h"

volatile u8 dbg_ctl DBG_RAM;
volatile u8 dbg_compat[12] DBG_RAM;
#if DBG
#ifndef CMPT_PAGE
#define CMPT_PAGE 8
#endif
#define CMPT_STR2(x) #x
#define CMPT_STR(x) CMPT_STR2(x)
#if CMPT_PAGE > 11
static const u8 ssf_filler[0x7FFFC] __attribute__((section(".page" CMPT_STR(CMPT_PAGE) ".a"), used)) = { 0x55 };
#endif
static const u8 ssf_marker[4] __attribute__((section(".page" CMPT_STR(CMPT_PAGE) ".b"), used)) = { 'P', 'G', '8', '!' };
#define CMPT_SRAM 0x7FE0
static DBG_CODE bool page8_ok(void)
{
    const volatile u8 *m = (const volatile u8 *)ssf_marker;
    return m[0] == 'P' && m[1] == 'G' && m[2] == '8' && m[3] == '!';
}
DBG_CODE void dbg_compat_test(void)
{
    volatile u8 *r = dbg_compat;
    const volatile u8 *rom2 = (const volatile u8 *)0x200000;
    u8 before = rom2[0];
    SYS_setBank(7, CMPT_PAGE);
    r[4] = page8_ok();
    SYS_setBank(7, 7);
    r[5] = !page8_ok();
    sram_on(FALSE);
    u8 n = (SRAM_readByte(CMPT_SRAM + 1) == 'S' && SRAM_readByte(CMPT_SRAM + 2) == 'R') ? SRAM_readByte(CMPT_SRAM) : 0;
    SRAM_writeByte(CMPT_SRAM, n + 1);
    SRAM_writeByte(CMPT_SRAM + 1, 'S');
    SRAM_writeByte(CMPT_SRAM + 2, 'R');
    r[6] = SRAM_readByte(CMPT_SRAM) == (u8)(n + 1) && SRAM_readByte(CMPT_SRAM + 2) == 'R';
    r[7] = n + 1;
    r[11] = rom2[1];
    sram_off();
    SYS_setBank(7, CMPT_PAGE);
    sram_on(FALSE);
    SRAM_writeByte(CMPT_SRAM + 4, 0xA5);
    SRAM_writeByte(CMPT_SRAM + 5, 0x5A);
    r[8] = SRAM_readByte(CMPT_SRAM + 4) == 0xA5 && SRAM_readByte(CMPT_SRAM + 5) == 0x5A;
    sram_off();
    r[9] = page8_ok();
    SYS_setBank(7, 7);
    r[10] = rom2[0] == before;
    r[0] = 'C'; r[1] = 'M'; r[2] = 'P'; r[3] = 'T';
}
const volatile u8 dbg_compat_show[8] __attribute__((used, aligned(2))) = { 0, 0, 0, 0, 'S', 'H', 'O', 'W' };
DBG_CODE void dbg_compat_screen(void)
{
    static const char *const name[8] = { "PAGE 8 READ", "WINDOW BACK", "SRAM R/W", "BOOT COUNT", "SRAM R/W PAGED",
                                          "PAGE 8 AFTER SRAM", "ROM 200000 AFTER", "200001 WITH SRAM" };
    char s[32];
    VDP_setBackgroundColor(0);
    VDP_drawText("FF6GEN COMPAT TEST", 2, 2);
    bool all = TRUE;
    for (int i = 0; i < 8; i++) {
        u8 v = dbg_compat[4 + i];
        if ((i < 3 || (i > 3 && i < 7)) && v != 1) all = FALSE;
        const char *st = i == 3 || i == 7 ? "  " : v == 1 ? "OK" : "NO";
        memset(s, ' ', 24);
        for (u16 k = 0; name[i][k]; k++) s[k] = name[i][k];
        s[19] = st[0]; s[20] = st[1];
        s[22] = "0123456789ABCDEF"[v >> 4]; s[23] = "0123456789ABCDEF"[v & 15];
        s[24] = 0;
        VDP_drawText(s, 2, 4 + i);
    }
    VDP_drawText(all ? "RESULT: ALL PASS" : "RESULT: FAIL", 2, 13);
    for (;;) SYS_doVBlankProcess();
}
#endif
volatile u8 dbg_form_bad DBG_RAM;
volatile u8 dbg_autosave_why DBG_RAM;
volatile u16 dbg_map_bad DBG_RAM;
volatile u8 dbg_ev_bad[4] DBG_RAM;
volatile u8 dbg_fight DBG_RAM;
volatile u8 dbg_no_battles DBG_RAM;
volatile u8 dbg_god DBG_RAM;
volatile u8 dbg_evade DBG_RAM;
volatile u8 dbg_solo DBG_RAM;
volatile u8 dbg_mute DBG_RAM;
volatile u8 dbg_no_demo_end DBG_RAM;
volatile u8 dbg_case[6] DBG_RAM;
volatile u16 dbg_log_n DBG_RAM;
volatile u8 dbg_calls[DBG_LOG_N][6] DBG_RAM;
DBG_CODE void dbg_log_put(u8 kind, u8 a, u32 b, u8 c)
{
    if (!DBG) return;
    volatile u8 *e = dbg_calls[dbg_log_n++ % DBG_LOG_N];
    e[0] = kind; e[1] = a; e[2] = b >> 16; e[3] = b >> 8; e[4] = b; e[5] = c;
}
volatile u8 dbg_sfx_miss[32] DBG_RAM;
volatile u8 dbg_dice DBG_RAM, dbg_dice_n DBG_RAM, dbg_dice_seed DBG_RAM;
DBG_CODE u8 dbg_battle_clock(void) { return (u8)(dbg_dice + dbg_dice_n * 7) % 60; }
volatile u8 dbg_hp DBG_RAM;
extern volatile u8 battle_active;
const u16 dbg_obj_size __attribute__((used)) = sizeof(Obj);
const u16 dbg_char_size __attribute__((used)) = sizeof(Char);

#if DBG
static const DbgVar dbg_field[] DBG_CONST = {
    DV("MAP", cur_map_id, DV_DEC),
    DV("PARTY", cur_party, 0),
    DV("LEADER", active[0], 0),
    DV("X", obj[0].x, DV_PLAYER | DV_TILE),
    DV("Y", obj[0].y, DV_PLAYER | DV_TILE),
    DV("Z", obj[0].z, DV_PLAYER),
    DV("FACING", obj[0].facing, DV_PLAYER),
    DV("MOVE", obj[0].move, DV_PLAYER),
    DV("EV PC", ev.pc, 0),
    DV("EV SP", ev.sp, 0),
    DV("EV WAIT", ev.wait_flags, 0),
    DV("EV PAUS", ev.pause, 0),
    DV("DLG", dlg_state, 0),
    DV("LOADING", map_load_pending, 0),
    DV("NEXTMAP", next_map, 0),
    DV("FADE", fade_state, 0),
    DV("BRIGHT", brightness, 0),
    DV("COLLIDE", collision_pending, 0),
    DV("BATTLE", battle_pending, 0),
    DV("GROUP", battle_group, 0),
    DV("BTL BG", battle_bg, 0),
    DV("BOX GRP", box_group, 0),
    DV("SONG", song_cur, 0),
    DV("FRAME", game_frame, 0),
    DV("STEPS", steps_taken, DV_DEC),
    DV("GIL", gil, DV_DEC),
    DV("PAD", pad, 0),
    DV("NO BTL", dbg_no_battles, 0),
    DV_END
};

static const DbgVar dbg_log[] DBG_CONST = {
    DV("LOG 0", debug_log[0], 0), DV("LOG 1", debug_log[1], 0), DV("LOG 2", debug_log[2], 0),
    DV("LOG 3", debug_log[3], 0), DV("LOG 4", debug_log[4], 0), DV("LOG 5", debug_log[5], 0),
    DV("LOG 6", debug_log[6], 0), DV("LOG 7", debug_log[7], 0),
    DV_END
};
#endif

volatile u16 dbg_arena_slot[4] DBG_RAM;
volatile u16 dbg_arena_lv DBG_RAM;
volatile u8 dbg_arena_mt DBG_RAM, dbg_arena_go DBG_RAM;
volatile u8 dbg_arena_eq[24] DBG_RAM;
volatile u32 dbg_arena_eqset DBG_RAM;
volatile u8 dbg_keep DBG_RAM;

#define ARENA_CHAR(k) (16 + (k) * sizeof(Char))
DBG_CODE bool dbg_arena_begin(void)
{
    extern void char_arena(u8 c, u8 lv);
    if (!DBG || !dbg_arena_go) return FALSE;
    dbg_arena_go = 0;
    if (!(dbg_arena_slot[0] | dbg_arena_slot[1] | dbg_arena_slot[2] | dbg_arena_slot[3])) return FALSE;
    sram_dbg_put(0, char_flags, 16);
    for (u16 c = 0; c < NUM_CHARS; c++) char_flags[c] &= ~7;
    for (u16 k = 0; k < 4; k++) {
        u16 c = dbg_arena_slot[k];
        if (!c--) continue;
        sram_dbg_put(ARENA_CHAR(k), &chars[c], sizeof(Char));
        if (char_flags[c] & 7) continue;
        char_flags[c] = (char_flags[c] & 0x20) | 0x40 | k << 3 | cur_party;
        char_arena(c, dbg_arena_lv);
        u8 *eq = &chars[c].weapon;
        for (u16 n = 0; n < 6; n++)
            if (dbg_arena_eqset >> (k * 6 + n) & 1) eq[n] = dbg_arena_eq[k * 6 + n];
        if (dbg_arena_mt) chars[c].status1 |= STATUS1_MAGITEK;
        else chars[c].status1 &= ~STATUS1_MAGITEK;
    }
    return TRUE;
}
DBG_CODE void dbg_arena_end(void)
{
    if (!DBG) return;
    for (s16 k = 3; k >= 0; k--)
        if (dbg_arena_slot[k]) sram_dbg_get(ARENA_CHAR(k), &chars[dbg_arena_slot[k] - 1], sizeof(Char));
    sram_dbg_get(0, char_flags, 16);
}

#if DBG
const DbgPage dbg_pages[] __attribute__((used)) DBG_CONST = {
    { "FIELD", dbg_field },
    { "BATTLE PARTY", dbg_btl_party },
    { "BATTLE MONSTERS", dbg_btl_mon },
    { "BATTLE FLOW", dbg_btl_flow },
    { "LOG", dbg_log },
    { NULL, NULL }
};
#endif

DBG_CODE void dbg_frame(void)
{
    if (!DBG) return;
    if (dbg_hp == 3 && !battle_active) dbg_hp = 0;
    if (dbg_hp && !battle_active) {
        for (u16 i = 0; i < NUM_CHARS; i++) {
            if (!chars[i].max_hp || !chars[i].hp) continue;
            chars[i].hp = dbg_hp == 1 ? chars[i].max_hp : 1;
            if (dbg_hp == 1) chars[i].mp = chars[i].max_mp;
        }
        dbg_hp = 0;
    }
}
