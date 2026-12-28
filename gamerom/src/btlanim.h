#pragma once
#include <genesis.h>

typedef struct {
    bool used;
    u8 actor;
    u8 gfx;
    bool dead, magitek;
    bool out_party;
    s16 pos_x, pos_y;
    s16 off_x, off_y, anim_off_x, jump;
    s16 save_x, save_y;
    u8 frame;
    u8 action;
    u8 counter;
    bool double_speed;
    bool hidden;
    u8 facing;
    u8 mt_anim;
    bool vflip;
} BtlChar;

extern u8 btl_char_ai;
extern BtlChar *btl_chars;
void btl_char_step(u8 slot, s16 *dx, s16 *dy);

void btl_anim_init(void);
void btl_event(u8 n);
extern bool btl_time_stop;
u8 btl_char_pose(BtlChar *c);
u8 btl_action_pose(BtlChar *c, u8 action);
u8 btl_action_pose_rate(BtlChar *c, u8 action, u8 shift);

void btl_anim_vram(u16 tile, u16 xtile, u16 xn, bool mtek);
bool btl_play_attack(u8 anim, u8 attacker, u16 targets, u16 missed, u16 reflected);
bool btl_play_cmd(u16 prop, u8 attacker, u16 targets, bool step);
bool btl_play_sketch(u8 attacker, u16 targets, u16 missed);
typedef struct { const void *pieces; u16 count, attr, width, height; s16 x, y; u16 flip, n, max; } SketchCells;
void btl_sketch_cells(SketchCells *c, u8 monster);
bool btl_play_fight(u8 idx, bool monster, bool special, u8 attacker, u16 targets, u16 missed);
u16 btl_draw_anim(u16 n, bool bg);
u16 btl_draw_anim_back(u16 n, bool deep);
void btl_draw_static(bool on);
#ifndef BTL_PLANE_FX
#define BTL_PLANE_FX 1
#endif
#if BTL_PLANE_FX
bool btl_plane_fx_on(void);
extern u8 btl_bar_gen;
bool btl_bar_cols(u8 *c0, u8 *c1);
#endif
#define ANIM_SPR_MAX 56
extern u16 btl_bg_max;
#ifndef SPR_LINES
#define SPR_LINES 1
#endif
#define SL_SH 3
#define SL_OFS 32
#define SL_LINES 152
#define SL_N ((SL_LINES + SL_OFS + 32) >> SL_SH)
#define SL_BIAS 0x0f1e
#define SL_OVER 0xe0c0
extern u16 btl_sl[SL_N];
_Static_assert(SL_N == 27, "pty_draw.s SL_LONGS");
void sl_add(u16 *to, const u16 *a);
void sl_sub(u16 *to, const u16 *a, const u16 *b);
void sl_begin(u16 *to, const u16 *act, u16 *next, u32 bias);
u32 spr_put(u32 n, const VDPSprite *s, u32 cnt);
extern u16 dbg_spr_line;
static inline bool btl_spr_fit(s16 y, u16 size)
{
    if (!SPR_LINES) return TRUE;
    u16 o = (u16)(y + SL_OFS);
    if (o >= SL_LINES + SL_OFS) return TRUE;
    u16 *a = &btl_sl[(o + 4) >> SL_SH], *e = a + (size & 3), *t = a;
    u16 w = 0x100 + ((size >> 2) & 3) + 1;
    do {
        u16 v = *t + w;
        if (v & SL_OVER) {
            while (t > a) *--t -= w;
            if (DBG) dbg_spr_line++;
            return FALSE;
        }
        *t = v;
    } while (++t <= e);
    return TRUE;
}
void btl_spr_note(u16 n0, u16 n1);
extern u8 btl_boss_step;
extern u16 btl_spr_cap;
extern u8 btl_dragon_horn;
extern u8 btl_fight_block[4];
extern u8 btl_echo_slot, btl_echo_mask, btl_echo_n;
extern u8 btl_behind_bg;
extern u8 btl_esper_hide, btl_esper_noind, btl_char_pal_off;
u8 btl_battle_type(void);

void btl_scene_frame(void);
void btl_scene_dlg(u8 id, bool top);
void btl_scene_window(bool open);
void btl_attack_anim(u8 id);
bool btl_bake_aura(u8 lv);
void btl_aura_colours(const u16 *c);
void btl_glow_work(void);
void btl_esper_regroup(void);
void btl_unbake_aura_side(void);
u32 btl_aura_row(s16 x, s16 y);
void btl_mon_box(u8 m, s16 *cx, s16 *cy, s16 *top, s16 *bottom, u8 *w);
u8 btl_rand(void);
void btl_mon_flip(u8 m);
void btl_mon_jump(u8 m, s16 x, s16 y, bool add);
void btl_mon_vflip(u8 m);
u8 btl_mon_facing(u8 m);
void btl_mon_vis(u8 m, bool show);
void btl_boss_fade(u8 r, u8 g);
void btl_mon_shift(s8 dx);
void btl_mon_imp(u8 m);
void btl_target_pal(u8 target, const u8 *map, const u16 *s);
void btl_target_pal_end(void);
void btl_mon_priority(u8 m, bool high);
void btl_mon_move(u8 m, s16 dx);
void btl_mon_sink(u8 m, s16 dy);
void btl_mon_sink_done(void);
u8 ff6_mask(u8 m);
bool btl_monster_entry_exit(u8 type, u8 mask, bool exiting);
bool btl_band_x(s16 *x);
bool btl_band_y(s16 *y);
#define BTL_FONT_META 3104
u8 *btl_spare(void);
#define SCR_PK 0
#define SCR_PS 336
#define SCR_FREE 656
#define SCR_ECHO 1920
#define BTL_SCROLL_SIZE 304
#if BTL_PLANE_FX
void btl_pf_bg_loaded(void);
void btl_pf_esper_buf(void);
extern u8 btl_pb_on;
bool btl_bbg_restore(u8 *step, u16 n);
#endif
u8 *btl_scroll_ram(void);
