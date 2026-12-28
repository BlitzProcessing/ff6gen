#pragma once
#include <genesis.h>
#if __has_include("settings_gen.h")
#include "settings_gen.h"
#endif
#define LOW_RAM __attribute__((section(".bss.low")))

static inline u16 vcount(void)
{
    u8 a = *(vu8 *) VDP_HVCOUNTER_PORT, b;
    while ((b = *(vu8 *) VDP_HVCOUNTER_PORT) != a) a = b;
    return a;
}
static inline void spr_full(u16 index, s16 x, s16 y, u8 size, u16 attribut, u8 link)
{
    VDPSprite *s = &vdpSpriteCache[index];
    s->y = y + 0x80; s->size = size; s->link = link; s->attribut = attribut; s->x = x + 0x80;
}
static inline void spr_link(u16 index, u8 link) { vdpSpriteCache[index].link = link; }
#define VDP_setSpriteFull spr_full
#define VDP_setSpriteLink spr_link
#define HOT __attribute__((optimize("O3")))
#define COLD_OS __attribute__((optimize("Os")))
#define WARM_O2 __attribute__((optimize("O2")))

#include "game_area.h"
#if defined(CONTENT_DEMO) != defined(DEMO)
#error "the demo's content (convert.ps1 -Demo) needs the demo build (build.ps1 builds with DEMO when game_area.h says CONTENT_DEMO)"
#endif
#include "sheet_pack_ref.h"
#include "ui_gfx.h"
#include "ff6_event.h"
#include "mem.h"

#define UI_HEAL UI_EXTRA
#define UI_COL_HEAL 0x8EA
extern bool menu_compact;
extern u8 band_pal[4], band_fv[4];
extern const u8 band_fx[3];
#define BAND(y) ((y) >= 20 ? 3 : (y) >= 13 ? 2 : (y) >= 7 ? 1 : 0)
#define BAND_PAL(y) band_pal[BAND(y)]
extern volatile bool hud_on;
void map_run(VDPPlane plane, u16 x, u16 y, const u16 *d, u16 n, bool col);
void hud_set(u16 y0, u16 h);
void hud_clear(void);
void hud_bar(bool on);
extern const u16 hud_shade[2][6];
#define WIN_STYLE (cfg_menu & 1)
#define UI_COL_FILL (hud_shade[WIN_STYLE][0])
void hud_resume(void);
void hud_wave(bool on, s16 y);
void hud_wave_base(s16 y);
bool hud_wave_on(void);
void hud_quiet(u16 need);
void hud_vint(void);
void hud_curtain(u32 reg0, const u8 *line, const u32 *reg, u8 n, bool grad);
void hud_curtain_end(void);
void hud_fx(bool on);
bool hud_fx_wanted(void);
void hud_bands(s8 sub, u8 ph);
bool hud_bands_flat(void);
void hud_bands_aside(bool on);
typedef union { u16 blue[48]; s8 wob[128]; u8 aura[64][2]; } FxTab;
extern FxTab fx_tab;
void hud_bands_off(void);
void hud_bands_tint(void);
extern volatile bool hud_fx_on_n, hud_fx_new;
extern volatile u16 hud_fx_top_n[4], hud_fx_win_n[4];
void hud_vwave(const s8 *t, u8 ph);
void hud_bgv(s8 y);
void hud_vlines(const u8 *line, const s8 *v, u8 n);
void btl_bg_scroll(s8 x, s8 y);
extern volatile u16 hud_col[6];
extern u8 ui_pal;
void ui_pal_set(u8 pal);
#define UI_FIELD_ENTRY(i) (ui_pal == PAL1 && ((i) == 16 + UI_SHADOW || (i) == 16 + UI_TEXT || (i) == 16 + UI_GREY || \
                                          (i) == 16 + UI_FILL))
static inline u16 vdp_lock(void)
{
    u16 sr;
    __asm__ volatile ("move.w %%sr,%0\n\tori.w #0x0600,%%sr" : "=d" (sr) :: "cc", "memory");
    return sr;
}
static inline void vdp_unlock(u16 sr) { __asm__ volatile ("move.w %0,%%sr" :: "d" (sr) : "cc", "memory"); }
#define VDP_SAFE(call) ({ bool _vl = hud_on; u16 _vsr = _vl ? vdp_lock() : 0; call; if (_vl) vdp_unlock(_vsr); })
#define VDP_SAFE_TM(tm, call) ({ bool _vl = hud_on && (tm) < DMA_QUEUE; u16 _vsr = _vl ? vdp_lock() : 0; call; if (_vl) vdp_unlock(_vsr); })
#define DMA_doDma(...) VDP_SAFE(DMA_doDma(__VA_ARGS__))
#define DMA_flushQueue(...) VDP_SAFE(DMA_flushQueue(__VA_ARGS__))
#define PAL_getColors(...) VDP_SAFE(PAL_getColors(__VA_ARGS__))
#define PAL_setColor(...) VDP_SAFE(PAL_setColor(__VA_ARGS__))
#define PAL_setColors(i, p, n, tm) VDP_SAFE_TM(tm, PAL_setColors(i, p, n, tm))
#define VDP_clearPlane(...) VDP_SAFE(({ VDP_clearPlane(__VA_ARGS__); VDP_setAutoInc(2); }))
#define VDP_clearText(...) VDP_SAFE(VDP_clearText(__VA_ARGS__))
#define VDP_clearTileMapRect(...) VDP_SAFE(VDP_clearTileMapRect(__VA_ARGS__))
#define VDP_drawText(...) VDP_SAFE(VDP_drawText(__VA_ARGS__))
#define VDP_drawTextBG(...) VDP_SAFE(VDP_drawTextBG(__VA_ARGS__))
#define VDP_fillTileData(...) VDP_SAFE(({ VDP_fillTileData(__VA_ARGS__); VDP_setAutoInc(2); }))
#define VDP_fillTileMapRect(...) VDP_SAFE(VDP_fillTileMapRect(__VA_ARGS__))
#define VDP_fillTileMapRectInc(...) VDP_SAFE(VDP_fillTileMapRectInc(__VA_ARGS__))
#define VDP_loadFont(...) VDP_SAFE(VDP_loadFont(__VA_ARGS__))
#define VDP_loadTileData(d, i, n, tm) VDP_SAFE_TM(tm, VDP_loadTileData(d, i, n, tm))
#define VDP_resetSprites(...) VDP_SAFE(VDP_resetSprites(__VA_ARGS__))
#define VDP_setHorizontalScroll(...) VDP_SAFE(VDP_setHorizontalScroll(__VA_ARGS__))
#define VDP_setHorizontalScrollLine(p, l, v, n, tm) VDP_SAFE_TM(tm, VDP_setHorizontalScrollLine(p, l, v, n, tm))
#define VDP_setHorizontalScrollTile(p, t, v, n, tm) VDP_SAFE_TM(tm, VDP_setHorizontalScrollTile(p, t, v, n, tm))
#define VDP_setTileMapDataRect(p, d, x, y, w, h, wm, tm) VDP_SAFE_TM(tm, VDP_setTileMapDataRect(p, d, x, y, w, h, wm, tm))
#define VDP_setTileMapDataRow(p, d, r, x, w, tm) VDP_SAFE_TM(tm, VDP_setTileMapDataRow(p, d, r, x, w, tm))
#define VDP_setTileMapDataRowEx(p, d, b, r, x, w, tm) VDP_SAFE_TM(tm, VDP_setTileMapDataRowEx(p, d, b, r, x, w, tm))
#define VDP_setTileMapXY(...) VDP_SAFE(VDP_setTileMapXY(__VA_ARGS__))
#define VDP_setVerticalScroll(...) VDP_SAFE(VDP_setVerticalScroll(__VA_ARGS__))
#define VDP_updateSprites(n, tm) VDP_SAFE_TM(tm, VDP_updateSprites(n, tm))

#define T_MAP       TILE_USER_INDEX
#define T_OBJ       (TILE_USER_MAX_INDEX + 1 - NUM_OBJ_SLOTS * 6)
#define T_MAGITEK   (T_OBJ - MAGITEK_TILES)
#define T_UI        (T_MAGITEK - UI_WIN_NTILES - TXT_TILES)
#define NUM_OBJ_SLOTS 0x30
#define MAGITEK_TILES (24 * 4)

#define NUM_OBJ     0x32
#define OBJ_NPC     0x10
#define OBJ_CAMERA  0x30
#define OBJ_NONE    0x31

enum { DIR_UP, DIR_RIGHT, DIR_DOWN, DIR_LEFT };

typedef struct {
    u8 flags;
    u8 spr;
    s32 x, y;
    u8 jump_y;
    s16 vx, vy;
    u8 speed;
    u8 frame, next;
    u8 actor, gfx;
    u8 move;
    u8 move_saved;
    u8 mdir;
    u8 facing;
    u8 attr_top, attr_btm;
    u8 wait;
    u32 script;
    u8 steps;
    u8 jump;
    u8 z;
    u32 event;
    u8 order;
    u16 map;
    u16 mapcell;
    u8 shown_pose;
    u8 shown_pal;
    u8 shown_gfx;
    u8 md_pal;
} Obj;

#define OBJ_VISIBLE 0x80
#define OBJ_ENABLED 0x40
#define MOVE_NONE   0
#define MOVE_SCRIPT 1
#define MOVE_USER   2
#define MOVE_RANDOM 3
#define MOVE_ACTIVE 4
#define OBJ_TYPE(o) ((o)->move & 0x0f)
#define OBJ_PX(o)   ((s16)((o)->x >> 8))
#define OBJ_PY(o)   ((s16)((o)->y >> 8))
#define OBJ_TX(o)   (OBJ_PX(o) >> 4)
#define OBJ_TY(o)   (OBJ_PY(o) >> 4)
#define OBJ_ON_TILE(o) ((((o)->x | (o)->y) & 0xfff) == 0)

extern Obj obj[NUM_OBJ];
extern u8 active[NUM_OBJ];
extern u8 nactive;
extern u8 party_slot[4];
extern u8 cur_party;
void pop_char_flags(void);
extern bool sort_pending;
extern u16 game_frame;

#define PLAYER_OBJ  (nactive ? active[0] : OBJ_CAMERA)
static inline Obj *player(void) { return &obj[PLAYER_OBJ]; }

void obj_init_all(void);
void obj_sort(void);
void obj_init_npcs(void);
void obj_init_player(void);
void obj_update_actions(void);
void obj_move_all(void);
void obj_draw_all(void);
void obj_reset_vram(void);
void obj_update_frame(Obj *o);
void obj_calc_move(Obj *o);
void obj_set_mapcell(Obj *o);
void obj_update_sprite_priority(Obj *o);
void obj_layer_after(Obj *o);
void obj_layer_before(Obj *o, u8 tile_prop);
void obj_build_pals(void);
void obj_battle_pals(void);
void obj_field_pals(void);
void obj_world_pals(void);
u8 obj_menu_look(u8 gfx, u8 map[16]);
void obj_world_choco(bool on);
extern u16 obj_legs_tile;
u16 obj_put_world_choco(Obj *o, s16 X0, s16 Y0, u16 n, u8 step);
void obj_set_pal_slot(u8 slot, u8 ff6pal);
void obj_reset_pal_slots(void);
extern u8 obj_guest;
void obj_init_npc_map(void);
bool obj_check_collisions(Obj *o);
void update_collision_scroll(void);
u8 obj_index(const Obj *o);
extern const u8 obj_stop_frame[4];
extern const u8 obj_move_frame[16];
void world_run(u8 tx, u8 ty, u8 facing);
void world_flight(u8 tx, u8 ty);
void trench_run(u8 tx, u8 ty);
extern bool collision_pending;

#define NUM_CHARS 16
typedef struct {
    u8 actor, gfx;
    u8 name[6];
    u8 level;
    u8 esper;
    u16 hp, max_hp, mp, max_mp;
    u32 exp;
    u8 status1, status4;
    u8 cmd[4];
    u8 vigor, speed, stamina, mag;
    u8 weapon, shield, helmet, armor, relic1, relic2;
} Char;
_Static_assert(sizeof(Char) == 38, "a character is 38 bytes (walk.py reads hp at +10, mp at +14, status1 at +22)");
extern Char chars[NUM_CHARS];
extern u8 cfg_battle, cfg_menu, cfg_ctrl;
#define CFG_DASH_OFF 0x10
bool pad_six(void);
extern bool sram_z80;
static inline void sram_on(bool ro) { SYS_disableInts(); sram_z80 = Z80_getAndRequestBus(TRUE); if (ro) SRAM_enableRO(); else SRAM_enable(); }
static inline void sram_off(void) { SRAM_disable(); if (!sram_z80) Z80_releaseBus(); SYS_enableInts(); }
extern u8 bank7_page;
#ifdef DEMO
static inline void bank7_set(u8 p) { bank7_page = p; }
#else
static inline void bank7_set(u8 p) { bank7_page = p; SYS_setBank(7, p); }
#endif
#ifdef DEMO
static inline void bank7_lend(u8 p) { (void)p; }
static inline void bank7_back(u8 p) { (void)p; }
#else
static inline void bank7_lend(u8 p) { if (p && p != bank7_page) SYS_setBank(7, p); }
static inline void bank7_back(u8 p) { if (p && p != bank7_page) SYS_setBank(7, bank7_page); }
#endif
extern u8 known_dances;
#define CFG_WAIT (cfg_battle & 0x08)
typedef struct { u8 vigor, speed, stamina, mag, bat_pwr, hit, def, mdef, evade, mblock; } EquipStats;
void update_equip(const Char *c, EquipStats *s);
u16 char_max(const Char *c, bool mp);
void char_clamp(Char *c);
#define STATUS1_MAGITEK 0x08

extern const AreaMap *cur;
extern const MapData *md;
extern u16 cur_map_id;
extern s16 cur_map_index;

u8 orig_tile(s16 tx, s16 ty);
u8 prop1(s16 tx, s16 ty);
void field_ovl_clear(void);
void field_ovl_update(void);
u16 field_ovl_sprites(u16 n, bool lower, s16 wtop, s16 wbot);
u8 prop2(s16 tx, s16 ty);
u8 prop1_cell(u16 cell);
void obj_under_light(Obj *o);
u16 map_cell(s16 tx, s16 ty);
void map_set_bg(u8 bg, s16 tx, s16 ty, u8 tile);
void map_set_id(u8 bg, s16 tx, s16 ty, u16 id);
void map_set_bg3(s16 tx, s16 ty, u8 t3);
void map_redraw(void);

typedef struct {
    s32 pos_x, pos_y;
    s16 mspd_x, mspd_y;
    s16 espd_x, espd_y;
} BGScroll;
extern BGScroll bgs[3];
extern bool camera_locked;
extern s16 scroll_min_x, scroll_max_x, scroll_min_y, scroll_max_y;
extern s16 shake_y;
void update_scroll_rate(Obj *o);
void calc_parallax_rate(void);
s16 cam_x(void);
s16 cam_y(void);
s16 cam2_x(void);
s16 cam2_y(void);

extern bool map_load_pending;
extern u16 next_map;
extern u8 next_x, next_y;
extern u8 next_facing;
extern bool next_title;
extern u8 next_z;
extern u8 map_flags;
extern bool reload_same_map;
extern bool map_song_off;
extern struct parent_map { u16 map; u8 x, y, facing; } parent;
void field_load_map(void);
void push_party_map(void);
void check_entrances(void);
void check_event_triggers(void);
typedef struct { u16 n; u32 ev; u8 flags; } FieldTimer;
extern FieldTimer field_timer[4];
void check_timer(void);
void dec_timers(void);
void dec_timers_menu_battle(void);
void update_player_movement(Obj *o);
void field_update_anims(void);
void field_battle_mosaic(void);
void start_mosaic(u8 speed);
void start_mosaic_at(u8 speed, u16 counter);
bool poison_step(void);
void field_update_mosaic(void);
void mosaic_off(void);
extern u16 map_nown;
extern u16 map_tiles_end;
void field_update_scroll(void);
void field_present(void);
void field_init(void);

extern u8 fade_state;
extern u8 brightness;
extern u16 pal_cur[64];
void fade_in(u8 rate);
void screen_off(void);
void fade_out(u8 rate);
void fade_menu(bool in);
void screen_update(void);
void pal_changed(void);
void pal_unmod(u16 first, u16 n);
void pal_load(u16 first, u16 n);
u16 pal_from_555(u16 c);
void obj_status_outline(u8 oi, u16 col);
extern u8 obj_pal_gen;
void obj_status_skin(u8 oi, u16 c6, u16 c7);
void sprpal_conv(const u8 *lut, const u8 *src, u8 *dst, u16 tiles);
void sprpal_conv_hf(const u8 *lutf, const u8 *src, u8 *dst, u16 tiles);
void obj_status_recolour(u8 oi, const u16 *pal);
void obj_tint_pal(u8 oi, u16 add, u16 *pal);
void obj_status_vanish(u8 oi, bool on);
void obj_status_sheet(u8 oi, u8 on);
void pal_offset(u8 first, u8 n, u8 r, u8 g, u8 b, bool sub, u32 skip);
extern bool flash_pending;

#define NO_EVENT 0
typedef struct {
    u32 pc;
    u32 stack[16];
    u32 loop_start[16];
    u8 loop_count[16];
    u8 sp;
    u8 wait_flags;
    u8 wait_obj;
    u16 pause;
} EventState;
extern EventState ev;
extern u8 event_bits[];
extern u8 npc_bits[];
extern u32 gil;
extern u8 game_time[4];
u8 atk_mp(u8 id);
extern u32 steps_taken;
extern void (*vint_hook)(void);
void game_time_vint(void);
#define user_control_off switch_on(0x1cf)
static inline bool event_running(void) { return ev.pc != NO_EVENT; }
bool event_startup_pending(void);
static inline bool switch_on(u16 n) { return (event_bits[n >> 3] >> (n & 7)) & 1; }
void switch_set(u16 n, bool on);
void event_init(void);
void event_start(u32 pc);
void event_exec(void);
void event_push_startup(u32 pc);

extern bool battle_pending;
extern u8 battle_group, battle_bg;
extern u8 battle_switches[];
void run_battle(void);

#define WIN_ROWS 10
#define TXT_W 28
#define TXT_H 8
#define TXT_TILES (TXT_W * TXT_H)
#define MENU_WIDE 1
#define MENU_DX (MENU_WIDE ? 4 : 0)
#define MENU_TW (TXT_W + 2 * MENU_DX)
#define MENU_MOS_BYTES 16384
#define MENU_META (mode_ram.m.state + MENU_MOS_BYTES)
#define MENU_META_SIZE (MODE_STATE_SIZE - MENU_MOS_BYTES + MAX_MAP_CELLS)
#define MENU_OV_MAX 320
typedef enum { DLG_CLOSED, DLG_TYPING, DLG_WAIT_PAGE, DLG_WAIT_KEY, DLG_WAIT_CLOSE, DLG_TIMED,
               DLG_OPENING, DLG_ERASE, DLG_CLOSING } DlgState;
extern DlgState dlg_state;
extern u8 choice_sel;
extern bool dlg_text_only;
void dlg_init(void);
void dlg_open_id(u16 n, u16 flags);
void dlg_update(u16 pressed);
void dlg_close(void);
void show_title(const u8 *text);
void update_title(void);
void close_title(void);
extern u16 win_y0;
extern u8 txtbuf[];
#define TXTBUF_SIZE 3584
extern u16 dlg_vram_rows;

extern u16 pad, pad_pressed;
extern u16 pad_latched;
#define BTN_CONFIRM (BUTTON_C)
#define BTN_CANCEL  (BUTTON_B)
#define BTN_MENU    (BUTTON_A)

extern u8 song_cur;
extern u8 song_map;
void sound_play_song(u8 song, u8 flags);
void sound_play_song_vol(u8 song, u8 flags, u8 vol);
void sound_duck(bool on);
bool sound_song_changes(u8 song);
bool sound_song_at(u8 n);
u8 sound_keep(void);
void sound_put_back(void);
void sound_stop_song(void);
void sound_fade_song(u8 song, u8 dur);
void sound_continue_song(void);
void sound_part_frame(void);
extern u8 song_pt_cont;
#define SONG_PT_KEEP(s) do { if ((s) != 0x20) song_pt_cont = FALSE; } while (0)
void sound_fade_out(u8 dur);
void sound_fade_vol(u8 dur, u8 vol);
void sound_tempo(u8 dur, u8 ratio);
void sound_pitch(u8 dur, u8 ratio);
void sound_overlay(u8 img);
void sound_sfx(u8 id);
void sfx_test_sys(u8 k);
enum { SFX_CURSOR, SFX_CONFIRM, SFX_CANCEL, SFX_ERROR, SFX_SUCCESS };
bool battle_keeps_song(u8 group);
void sfx_battle(void);
void sound_sfx_stop(void);
void sfx_choco(bool on);

bool menu_check(void);
void menu_run(void);
extern u32 field_menu_event;
void menu_open_main(void);
extern bool menu_tent;
void menu_open_black(void);
extern bool on_world;
u8 world_tx(void), world_ty(void), world_facing(void);
const char *version_text(void);
bool save_exists(void);
bool load_game(u8 slot);
#define CFG_AUTOSAVE_OFF 0x08
extern u32 autosave_steps;
void autosave(void);
void journal_recover(void);
extern bool autosave_req;
extern u8 autosave_song;
bool autosave_map_ok(u16 map_id);
void autosave_due(bool same, u8 next_song, u16 map_id);
#ifndef AUTOSAVE_STEPS
#define AUTOSAVE_STEPS 100
#endif
void gstate_check(void);
s8 menu_load(void);
extern bool restore_pending;
#define EV_TREASURE_MONSTER 0x40
extern u8 box_group;
#define EV_GAME_OVER 0x2e566
void sfx_menu(u8 id);
void sfx_vint(void);
void pal_reload(void);
extern u8 items[256], item_qty[256];
void add_item(u8 item);
extern u8 char_flags[16];
u16 obj_put_at(Obj *o, u8 pose, s16 x, s16 y, u16 n, u16 bufi, u8 step, bool white);
void obj_battle_resident(const u8 *chs, u16 n);
void obj_battle_res_text(bool on);
void obj_battle_regroup(u8 oi, u8 k);
u8 obj_battle_pos_used(void);
void obj_battle_res_esper(bool on);
#define BTL_FALLBACK_TILES 30
#define BTL_FT_SLOTS 128
#define T_BTL_RES (T_UI + UI_WIN_NTILES + BTL_FT_SLOTS)
void battle_run(u8 group);
extern u16 battle_counter;
u8 battle_rng(void);
u8 battle_grp_rng(void);
void screen_flash(u8 c);

void dlg_open_ascii(const char *s, u16 flags);
u8 ascii_ff6(char c);
void txt_window(u16 h);
u8 known_spells(u8 actor, u8 *ids);
void update_abilities(const Char *c);
extern u8 spell_pct[12 * 54];
extern u8 espers_owned[4];
extern u8 morph_counter;
u8 field_rand(void);
extern u8 txt_ink;
extern u16 txt_gen;
void txt_fill(u16 x0, u16 y0, u16 x1, u16 y1);
u16 txt_draw(u16 x, u16 y, const u8 *s, u16 n);
extern bool txt_small;
u8 txt_char_w(u8 code);
u16 txt_draw_ascii(u16 x, u16 y, const char *s);
extern void (*txt_hook)(u16 x, u8 code);
void txt_glyph8(u32 *t, u8 code, u8 ink);
void txt_draw_num(u16 x_right, u16 y, u16 v);
void txt_flush(u16 r0, u16 r1);
void txt_vbl(void);
void txt_rows_to_vram(u16 r0, u16 n, u16 tile);
void txt_update(void);
extern u8 txt_rows_max;
extern bool txt_tiles;
void txt_tiles_begin(u8 *meta);
extern const u16 txt_tiles_battle_bytes;
void txt_canvas_home(void);
void txt_canvas_target(u8 *buf);
void txt_tiles_hold(bool on);
void txt_tiles_end(void);
void txt_tiles_end_blank(void);
void txt_tiles_show(void);
bool txt_pending(void);
void txt_tiles_mask(u32 cols);
void txt_tiles_begin_menu(u8 *meta, u16 t_bm, u8 r0, u8 r1, u8 c0, u8 c1, u8 cl);
void txt_tiles_row(u16 *out, u16 cx, u16 cy, u16 n, u16 t_bm, u16 attr);
void sfx_update(void);

#ifdef RELEASE
#define DBG 0
#else
#define DBG 1
#endif
extern volatile u8 dbg_dice, dbg_dice_n, dbg_dice_seed;
u8 dbg_battle_clock(void);
#define BATTLE_CLOCK (DBGV(dbg_dice) ? dbg_battle_clock() : game_time[3])
#define DBGV(x) (DBG ? (x) : 0)
#ifdef RELEASE
#define DBG_RAM __attribute__((section(".bss_dbg")))
#else
#define DBG_RAM __attribute__((used, section(".bss_dbg")))
#endif
#define DBG_CODE __attribute__((noinline, section(".text_dbg")))
#define DBG_CONST __attribute__((section(".rodata_dbg")))
void dbg_log_put(u8 kind, u8 a, u32 b, u8 c);
extern volatile u16 debug_log[8];
u32 spr_put(u32 n, const VDPSprite *s, u32 cnt);
static inline u32 mulu_hw(u16 a, u16 b) { u32 r = a; asm ("mulu.w %1, %0" : "+d" (r) : "d" (b) : "cc"); return r; }
static inline s32 muls_hw(s16 a, s16 b) { s32 r = a; asm ("muls.w %1, %0" : "+d" (r) : "d" (b) : "cc"); return r; }
static inline u32 udiv32(u32 a, u16 b, u16 *rem)
{
    u32 hi = a >> 16, q;
    asm ("divu.w %1, %0" : "+d" (hi) : "d" (b) : "cc");
    u32 lo = (hi & 0xffff0000) | (a & 0xffff);
    q = hi << 16;
    asm ("divu.w %1, %0" : "+d" (lo) : "d" (b) : "cc");
    if (rem) *rem = lo >> 16;
    return q | (lo & 0xffff);
}
static inline u16 divu_hw(u32 a, u16 b) { asm ("divu.w %1, %0" : "+d" (a) : "d" (b) : "cc"); return (u16)a; }
static inline s16 divs_hw(s32 a, s16 b) { asm ("divs.w %1, %0" : "+d" (a) : "d" (b) : "cc"); return (s16)a; }

#define PROF_LINE() ({ u16 _v = GET_VCOUNTER; _v >= 0xEB ? _v - 218 : _v >= 224 ? _v - 224 : _v + 38; })
#define PROF_IN(k)  u16 prof_v##k = PROF_LINE(); u32 prof_t##k = vtimer
#define PROF_OUT(k) (debug_log[k] += (u16)mulu_hw((u16)(vtimer - prof_t##k), 262) + PROF_LINE() - prof_v##k)
#ifdef PROF
extern volatile u16 prof_acc[24];
extern u16 bp_fv;
extern u32 bp_ft;
#define BP_VBLANK(call) do { prof_acc[11] += (u16)mulu_hw((u16)(vtimer - bp_ft), 262) + PROF_LINE() - bp_fv; \
        prof_acc[14] = DMA_getQueueTransferSize(); prof_acc[15] = DMA_getQueueSize(); prof_acc[16]++; \
        call; bp_fv = PROF_LINE(); bp_ft = vtimer; } while (0)
#define BP_IN(k)  u16 bp_v##k = PROF_LINE(); u32 bp_t##k = vtimer
#define BP_OUT(k) (prof_acc[k] += (u16)mulu_hw((u16)(vtimer - bp_t##k), 262) + PROF_LINE() - bp_v##k)
#define BP_COUNT(k) (prof_acc[k]++)
#define BP_SET(k, v) (prof_acc[k] = (v))
#define BP_START() do { bp_fv = PROF_LINE(); bp_ft = vtimer; } while (0)
#else
#define BP_START() do {} while (0)
#define BP_IN(k)  do {} while (0)
#define BP_OUT(k) do {} while (0)
#define BP_COUNT(k) do {} while (0)
#define BP_SET(k, v) do {} while (0)
#define BP_VBLANK(call) call
#endif
enum { BP_INPUT, BP_ACTION, BP_MENU, BP_STEP, BP_TEXT, BP_GAUGES, BP_SPRITES, BP_BGFX, BP_ANIM, BP_SFX, BP_SCREEN,
       BP_FRAME, BP_POSES, BP_GLYPHS, BP_DMA_BYTES, BP_DMA_N, BP_NFRAMES,
       BP_MONFRAMES, BP_STATUSPAL, BP_PARTY, BP_SPRUPD, BP_BAR };
