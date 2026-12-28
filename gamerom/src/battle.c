#include "game.h"
#include "textpack.h"
#include "battle_data.h"
#include "btlanim.h"
#include "luts.h"
#include "btlcore.h"
#include "dbg.h"
#include "menu_data.h"

bool btl_mon_own;
u8 btl_eff_pal = PAL1;
#define BTL_HOT __attribute__((optimize("O3")))

#define WIN_H        9
#define CANVAS_X     16
#define CANVAS_Y     ((28 - WIN_H + 1) * 8)
#define SLINE(i)     (3 + (i) * 12)
#define LINE(i)      ((i) * 16)
#define PANE_X       96
#define CMD_TEXT_X   4
#define HP_RIGHT     88
#define MAX_MON 6
#define MAX_PTY 4
#define ATB_FULL 0xffff

#define T_BBG   TILE_USER_INDEX
#define T_MON   (T_BBG + 320)
#define T_BSPR  (T_UI - 92)
#define T_DIGIT T_BSPR
#define T_CURSOR (T_BSPR + 20)
#define T_GAUGE (T_BSPR + 24)
#define T_ARROW (T_BSPR + 48)
#define T_HEAL  (T_BSPR + 50)
#define T_SCROLL (T_BSPR + 70)
#define T_MISS  (T_BSPR + 72)
#define T_STATUS (T_BSPR + 74)
#define T_SHADOW (T_BSPR + 90)
#define BATTLE_SCRATCH mode_ram.b.gfx
#define DISSOLVE_BUF 2048
typedef struct {
    const MonsterDef *d;
    u16 hp;
    u8 x, y, size;
    u8 pal;
    u16 tile;
    u16 atb;
    bool alive, hidden;
    bool flip;
    bool vflip;
    bool untargetable;
    bool conf;
    u8 turn;
    u8 vigor;
    u16 ai_loop[2];
    u8 ai_cnt[2];
    u8 retal_from, retal_cmd, retal_elem;
    u8 var;
    bool hand_r;
} Mon;
typedef struct {
    u8 ch;
    u16 atb;
    s16 x, y;
    s16 dx, dy;
    bool ready, queued;
    bool gone;
    u8 hit;
    u8 run;
    u8 dc;
    bool ran;
    EquipStats st;
    const u8 *ai;
    u16 ai_retal;
    u16 ai_loop[2];
    u8 ai_cnt[2];
    u8 var;
    u8 retal_from;
    u8 spr0;
    u8 slot;
    u8 dance;
    u8 rage;
    s8 row_walk;
    u8 mq;
} Pty;
volatile u8 battle_autoplay DBG_RAM;
volatile u8 battle_active __attribute__((used)), battle_result __attribute__((used));

#define PAD() (DBGV(battle_autoplay) ? 0 : JOY_readJoypad(JOY_1))
volatile u8 battle_test_type DBG_RAM;
volatile u8 battle_test_spell DBG_RAM;
volatile u8 battle_test_tool DBG_RAM;
volatile u8 battle_test_throw DBG_RAM;
volatile u8 battle_test_act[8] DBG_RAM;
volatile u8 battle_test_attack DBG_RAM;
volatile u8 battle_test_st[5] DBG_RAM;
static u8 pst_k[4], pst_loaded[4];
static u32 pst_key[4];
static u8 pst_has;
static u8 vanish_shown, vanish_t[4];
static u32 sp_key[4];
static u8 sp_st3[4], sp_ch[4], sp_glow[4], sp_gen;
static u8 icon_shown[4];
__attribute__((used)) Mon mon[MAX_MON];
static u8 btl_bg;
static u8 bbg_shown;
extern u8 known_dances;
extern u8 known_lore[3];
Pty pty[MAX_PTY];
static u8 nmon, npty;
static u8 morph_who;
static bool act_counter;
static u16 morph_time, morph_rate;
static void save_morph(void)
{
    if (morph_who != 0xff) morph_counter = mulu_hw(morph_counter, morph_time >> 8) >> 8;
    morph_who = 0xff;
    morph_time = 0;
}
static const Formation *form;
static u16 form_idx;
static u16 form_id;
static bool can_run;
static u8 btl_type;
static bool preempt;
u8 btl_battle_type(void) { return btl_type; }
#define BACK (btl_type == 1)
static const u8 char_y_tbl[4][4] = { { 68, 86, 104, 122 }, { 68, 86, 104, 122 }, { 68, 86, 104, 122 }, { 78, 122, 78, 122 } };
static const u16 char_ang_tbl[4][4] = { { 0x170, 0x170, 0x170, 0x170 }, { 0x090, 0x090, 0x090, 0x090 },
                                        { 0x100, 0x100, 0x100, 0x100 }, { 0x170, 0x170, 0x090, 0x090 } };
static const s8 char_row_tbl[4][4] = { { 12, 12, 12, 12 }, { -12, -12, -12, -12 }, { 0, 0, 0, 0 }, { 12, 12, -12, -12 } };
static const u8 char_right_tbl[4] = { 0x0, 0xf, 0x5, 0xc };
static const u8 char_cur_tbl[4] = { 0x0, 0xf, 0x0, 0xc };
static u8 pty_turn;
#define PTY_RIGHT(i) (((char_right_tbl[btl_type] >> pty[i].slot) ^ (pty_turn >> (i))) & 1)
#define PTY_CUR_R(i) ((char_cur_tbl[btl_type] >> pty[i].slot) & 1)
static bool battle_over, party_won, escaped, timed_out;
extern void timer_digits(u8 *d);
extern u16 timer_draw(u16 n, s16 x, s16 y, const u8 *d, u16 pal);
extern void timer_tiles_reset(void);
static bool timer_shown;
static u8 timer_wait, timer_d[4];
static u16 victory_t;
enum { ACT_FIGHT, ACT_SPELL, ACT_ITEM, ACT_STEAL, ACT_NONE, ACT_ATTACK,
       ACT_DANCE, ACT_ROW, ACT_DEF, ACT_TOOLS, ACT_BLITZ,
       ACT_CMDATK, ACT_UNEQUIP, ACT_SWDTECH,
       ACT_RAGE, ACT_LEAP, ACT_RUNIC, ACT_THROW, ACT_POSSESS, ACT_CAPTURE, ACT_MORPH, ACT_REVERT, ACT_SKETCH, ACT_JUMP };
static u8 jumping;
static __attribute__((noinline)) void jump_ground(u8 who);
static bool swd_act;
static bool rage_act;
static bool dance_act;
static bool swd_first;
static bool swd_stance;
enum { SP_FIRE = 0x00, SP_BLIZZARD = 0x01, SP_CURE = 0x2d, SP_POISONA = 0x32, SP_EL_NINO = 0x6f,
       SP_FIRE_BEAM = 0x83, SP_BOLT_BEAM = 0x84, SP_ICE_BEAM = 0x85, SP_BIO_BLAST = 0x86, SP_HEAL_FORCE = 0x87,
       SP_CONFUSER = 0x88, SP_XFER = 0x89, SP_TEK_MISSILE = 0x8a, SP_NET = 0xad, SP_MEGA_VOLT = 0xb8, SP_SNOWSTORM = 0xba,
       SP_SPECIAL = 0xef };
#define SP_MAGITEK(id) ((id) >= SP_FIRE_BEAM && (id) <= SP_TEK_MISSILE)
#define EL_FIRE 0x01
#define EL_ICE 0x02
#define EL_BOLT 0x04
#define EL_WATER 0x80
static u16 spell_flash(u8 id)
{
    static const u8 ids[9] = { SP_FIRE_BEAM, SP_BOLT_BEAM, SP_ICE_BEAM, SP_HEAL_FORCE, SP_MEGA_VOLT, SP_EL_NINO, SP_SNOWSTORM, SP_FIRE, SP_CURE };
    static const u8 fl[9] = { 0x20, 0x60, 0xc0, 0x40, 0x60, 0x80, 0xe0, 0x20, 0x40 };
    for (u16 k = 0; k < 9; k++) if (ids[k] == id) return fl[k];
    return id == SP_BLIZZARD ? 0xc0 : 0;
}
#define SP_PROP(k) magic_prop[k]
#define sp_power(k) SP_PROP(k)[6]
#define sp_element(k) SP_PROP(k)[1]
#define sp_flags(k) SP_PROP(k)[0]
#define sp_mp(k) ((k) == 0x99 ? atk_mp(0x99) : SP_PROP(k)[5])
#define sp_hit(k) SP_PROP(k)[8]
#define sp_heal(k) (SP_PROP(k)[4] & 0x01)
#define sp_all(k) (SP_PROP(k)[0] & 0x0c)
#define sp_nodef(k) (SP_PROP(k)[2] & 0x20)
#define sp_nosplit(k) (SP_PROP(k)[2] & 0x40)
u8 known_spells(u8 actor, u8 *ids)
{
    if (actor >= 12) return 0;
    const u8 *p = &spell_pct[actor * 54];
    static const u8 lo[3] = { 0x2d, 0x00, 0x18 }, hi[3] = { 0x35, 0x17, 0x2c };
    u8 n = 0;
    for (u16 g = 0; g < 3; g++)
        for (u16 id = lo[g]; id <= hi[g]; id++)
            if (p[id] == 0xff) ids[n++] = id;
    return n;
}
void update_abilities(const Char *c)
{
    if (c->actor != 0 && c->actor != 6) return;
    const u8 (*t)[2] = natural_magic_tbl[c->actor ? 1 : 0];
    for (u16 k = 0; k < 16 && t[k][1] <= c->level; k++) spell_pct[c->actor * 54 + t[k][0]] = 0xff;
}
static inline u8 spell_by_id(u8 id) { return id; }
#define BATTLE_CMD_FIGHT 0
#define BATTLE_CMD_ITEM 1
#define BATTLE_CMD_MAGIC 2
#define BATTLE_CMD_STEAL 5
#define BATTLE_CMD_DANCE 0x13
#define BATTLE_CMD_RAGE 0x10
#define BATTLE_CMD_LEAP 0x11
#define BATTLE_CMD_TOOLS 9
#define BATTLE_CMD_THROW 8
#define BATTLE_CMD_POSSESS 0x1c
#define BATTLE_CMD_LORE 0x0c
#define ATK_FIRST_LORE 0x8b
#define SP_LORE_LIST 0xfd
static u8 possessed;
static u8 char_left;
typedef struct { u8 cmd, atk, tg; u16 anim; bool step; const char *name; } CmdAtk;
static const CmdAtk cmd_atks[] = {
    { 0x1a, 0x2e, 0x2e, 302, TRUE, "Health" },
    { 0x1b, 0x82, 0x6e, 130, FALSE, "Shock" },
};
static const CmdAtk *cmd_atk(u8 cmd)
{
    for (u16 k = 0; k < sizeof(cmd_atks) / sizeof(cmd_atks[0]); k++) if (cmd_atks[k].cmd == cmd) return &cmd_atks[k];
    return NULL;
}
typedef struct {
    bool by_party;
    u8 who;
    u8 kind, arg;
    bool target_party;
    u8 target;
    u8 side;
} Action;
static bool act_hits(const Action *a, u8 i)
{
    return a->target == i || (a->target == 0xff && (a->by_party || !a->side || (a->side >> i & 1)));
}
static bool play_spell_anim(const Action *a);
static Action act;

#define RIDER_DY 2
static s16 walk_x, walk_y;
static u16 walk_n, back_n;
static inline s16 step_at(s16 d, u16 f, u16 n)
{
    if (!n) return 0;
    s32 p = muls_hw(d, (s16)f);
    asm ("divs.w %1, %0" : "+d" (p) : "d" ((s16)n) : "cc");
    return (s16)p;
}
static u16 walk_at;
static u16 mflash_at;
static bool in_scene;
static const CharAIDef *cai;
static bool ai_ended;
static bool ai_learn_rage;
extern u8 battle_11e4;
extern u8 song_before_battle;
#define CH_GAU 11
static u8 gau_pty;
static bool gau_enemy;
u8 btl_enemy_chars;
#define enemy_chars btl_enemy_chars
u8 btl_char_ai;
static u8 ai_placed;
static struct { u8 ch, slot; } npc;
static u8 phase;
static u16 phase_t;
#define MAX_NUMS 8
#define NUM_LIFE 64
#define NUM_MISS 0xffff
static struct { s16 x, y; u16 v; u8 t; bool heal; } nums[MAX_NUMS];

#define zbe btl_zbe
extern u8 btl_zbe;
static u8 rand8(void) { return btl_rand(); }
static u16 rnd(u16 n) { return (u16)(mulu_hw(rand8(), n) >> 8); }
static Char *pch(u8 i) { return &chars[pty[i].ch]; }
static Obj *pob(u8 i) { return &obj[pty[i].ch]; }
static bool pty_hp(u8 i) { return pch(i)->hp > 0 && !pty[i].gone; }
static bool pty_zombie(u8 i) { return (btl_ent[i].st[0] & ST1_ZOMBIE) != 0; }
static __attribute__((noinline)) bool pty_alive(u8 i) { return (pch(i)->hp > 0 || pty_zombie(i)) && !pty[i].gone; }
static bool magitek(u8 i) { return (pob(i)->spr & 0x60) == 0x40; }
static bool end_hold;
static bool any_mon_alive(void)
{

    if (end_hold || gau_enemy) return TRUE;
    for (u16 i = 0; i < nmon; i++) if (mon[i].alive && !mon[i].hidden) return TRUE;
    for (u16 i = 0; i < npty; i++) if ((enemy_chars >> i & 1) && pty_alive(i)) return TRUE;
    return FALSE;
}
static bool acts_enemy(u8 i) { return (enemy_chars >> i & 1) || (gau_enemy && i == gau_pty); }
static bool any_pty_alive(void)
{
    for (u16 i = 0; i < npty; i++)
        if (!acts_enemy(i) && pty_alive(i) && !(btl_ent[i].st[0] & (ST1_PETRIFY | ST1_ZOMBIE))) return TRUE;
    return FALSE;
}
#include "battle/gfx.inc"
#include "battle/window.inc"
#include "battle/damage.inc"
#include "battle/ai.inc"
#include "battle/commands.inc"
#include "battle/target.inc"
#include "battle/equip.inc"
#include "battle/action.inc"
#include "battle/atb.inc"
#include "battle/sprites.inc"

u8 battle_11e4;

u16 battle_rand_form = 0xffff;
bool battle_keeps_song(u8 group)
{
    if (battle_11e4 & 8) return TRUE;
    if (battle_rand_form != 0xffff) return (formations[battle_rand_form].prop[3] & 0x80) != 0;
    return (formations[event_battle_forms[group][0]].prop[3] & formations[event_battle_forms[group][1]].prop[3] & 0x80) != 0;
}
COLD_OS static void init_gauges(void)
{
    u16 free_bits = 0x3ff;
    u8 empty = (4 - npty) + (MAX_MON - nmon);
    for (u16 i = 0; i < npty + nmon; i++) {
        u8 k;
        do k = rnd(10); while (!(free_bits & (1 << k)));
        free_bits &= ~(1 << k);
        u8 spd = i < npty ? pty[i].st.speed : mon[i - npty].d->speed;
        u16 v;
        if (i < npty && (preempt || btl_type == 3)) v = 255;
        else if (i < npty && btl_type != 0) v = k * 8 + 1;
        else if (i >= npty && (preempt || btl_type == 3)) v = 2;
        else {
            v = spd + rnd(spd) + k * 8 + empty * 16;
            v = min(v, 255) + 1;
            v = min(v, 255);
        }
        if (i < npty) pty[i].atb = v << 8;
        else mon[i - npty].atb = v << 8;
    }
    for (u16 i = 0; i < nmon; i++)
        if (monster_first(i)) { mon[i].atb = ATB_FULL; FL->aw_ctr[ENT_MON(i)] = 0xff00; aw_push(ENT_MON(i)); }
}
static s16 char_x_ang(s16 y, u16 ang)
{
    u8 yy = y + 0x68;
    s16 d = (ang & 0x1ff) - 0x100;
    if (d >= 0) return 0x78 + (((u16)yy * d) >> 8);
    return 0x78 + ~(s16)(((u16)yy * (u16)~d) >> 8);
}
static s16 ai_x(const u8 *e) { return char_x_ang(e[4] * 2, e[3] * 2 + 0x80); }

static s16 char_x(u8 slot, bool back_row)
{
    u16 ang = char_ang_tbl[btl_type][slot];
    if (back_row) ang += char_row_tbl[btl_type][slot];
    return char_x_ang(char_y_tbl[btl_type][slot], ang);
}
static s16 row_dx(u16 i)
{
    return char_x(pty[i].slot, TRUE) - char_x(pty[i].slot, FALSE);
}

#define RIDER_X 0
#define RIDER_Y 0
static void rider_pos(Pty *p, bool back_row)
{
    p->x = char_x(p->slot, back_row) + RIDER_X;
    p->y = char_y_tbl[btl_type][p->slot] + RIDER_Y;
}
static struct { u8 ch, gfx, attr; } gfx_was[2] = { { 0xff, 0, 0 }, { 0xff, 0, 0 } };
static __attribute__((noinline, optimize("Os"))) void ch_gfx(u8 c, u8 gfx)
{
    static const u8 tbl[24] = { 2, 1, 4, 4, 0, 0, 0, 3, 3, 4, 5, 3, 3, 5, 1, 0, 0, 3, 6, 1, 0, 3, 3, 0 };
    extern void obj_battle_gfx(u8 oi, u8 gfx, u8 fp);
    if (gfx >= 24 || obj[c].gfx == gfx) return;
    for (u16 k = 0; k < 2; k++) {
        if (gfx_was[k].ch == c) break;
        if (gfx_was[k].ch != 0xff) continue;
        gfx_was[k].ch = c; gfx_was[k].gfx = obj[c].gfx; gfx_was[k].attr = obj[c].attr_top & 0x0e;
        break;
    }
    obj_battle_gfx(c, gfx, tbl[gfx]);
}
static void gfx_undo(void)
{
    for (u16 k = 0; k < 2; k++) {
        if (gfx_was[k].ch == 0xff) continue;
        Obj *o = &obj[gfx_was[k].ch];
        o->gfx = gfx_was[k].gfx;
        o->attr_top = (o->attr_top & 0xf1) | gfx_was[k].attr;
        o->attr_btm = (o->attr_btm & 0xf1) | gfx_was[k].attr;
        gfx_was[k].ch = 0xff;
    }
}
__attribute__((noinline, optimize("Os"))) void btl_ev_gfx(u8 slot, u8 gfx)
{
    if (npc.ch != 0xff && npc.slot == slot) { ch_gfx(npc.ch, gfx); return; }
    for (u16 i = 0; i < npty; i++) if (pty[i].slot == slot) ch_gfx(pty[i].ch, gfx);
}
COLD_OS static void add_pty(u8 c, u16 pos)
{
    Pty *p = &pty[npty];
    p->ch = c;
    p->slot = pos;
    p->ready = p->queued = FALSE;
    p->dance = 0xff;
    p->rage = 0xff;
    p->dx = 0;
    p->hit = 0;
    p->gone = FALSE;
    p->ai = NULL;
    p->ai_retal = 0;
    p->ai_loop[0] = p->ai_loop[1] = 0;
    p->ai_cnt[0] = p->ai_cnt[1] = 0xff;
    p->var = 0;
    p->retal_from = 0xff;
    p->spr0 = obj[c].spr;
    if (chars[c].status1 & 0x08) obj[c].spr = (obj[c].spr & ~0x60) | 0x40;
    bool mt = (obj[c].spr & 0x60) == 0x40;
    if (mt) rider_pos(p, (char_flags[c] & 0x20) != 0);
    else {
        p->y = 68 + pos * 18;
        p->x = char_x(pos, (char_flags[c] & 0x20) != 0);
    }
    p->row_walk = 0;
    if (!chars[c].max_hp) { chars[c].level = 3; chars[c].hp = chars[c].max_hp = 50; chars[c].vigor = 30; chars[c].speed = 30; }
    if (!chars[c].hp) chars[c].hp = 1;
    if (DBGV(battle_autoplay) == 1 || DBGV(battle_autoplay) == 4) chars[c].hp = chars[c].max_hp;
    update_equip(&chars[c], &p->st);
    pob(npty)->shown_pose = 0xff;
    npty++;
}

#define CURTAIN_FRAMES 26
#define CURTAIN_FADE 15
static u16 cur_on, cur_off;
#define CUR_OPEN ((u32)cur_on << 16 | 0x8700)
#define CUR_SHUT ((u32)cur_off << 16 | 0x8710)
#define CUR_BELOW ((u32)cur_on << 16 | 0x8710)
static s16 cur_k = CURTAIN_FRAMES;
bool btl_curtain_on;
static void curtain_set(void)
{
    s16 top = 73 - 3 * cur_k, bot = 79 + 3 * cur_k;

    u8 line[3], n = 0;
    u32 reg[3];
    if (top > 1) { line[n] = top - 1; reg[n++] = CUR_OPEN; }
    if (bot < 152) { line[n] = bot - 1; reg[n++] = CUR_SHUT; line[n] = 152; reg[n++] = CUR_BELOW; }
    hud_curtain(top > 1 ? CUR_SHUT : CUR_OPEN, line, reg, n, FALSE);
}
static void curtain_start(void)
{
    u8 r1 = VDP_getReg(0x01);
    cur_on = 0x8100 | r1 | 0x40;
    cur_off = 0x8100 | (r1 & ~0x40);
    cur_k = 0;
    btl_curtain_on = TRUE;
    curtain_set();
}
static void curtain_step(void)
{
    if (cur_k >= CURTAIN_FRAMES) return;
    if (++cur_k < CURTAIN_FRAMES) { curtain_set(); return; }
    SYS_disableInts();
    *(vu32 *)VDP_CTRL_PORT = CUR_OPEN;
    btl_curtain_on = FALSE;
    SYS_enableInts();
    hud_curtain_end();
    txt_tiles_hold(FALSE);
}
static const u8 char_entry_first[17] = { 0, 1, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

static void entry_shown(void)
{
    for (u16 i = 0; i < npty; i++)
        if (!(ai_hidden >> i & 1)) btl_chars[pty[i].slot].hidden = FALSE;
}
static void battle_entry(void)
{
    u8 type = form->prop[0] & 0x0f, shown = 0;
    for (u16 k = 0; k < nmon && k < MAX_MON; k++) if (mon[k].alive && !mon[k].hidden) shown |= 1 << k;
    curtain_start();
    wipe_mask = shown; wipe_entry = TRUE; wipe_dir = 0;
    wipe_horz = type == 11; wipe_x = 0x7fff; wipe_ph = 0;
    for (u16 k = 0; k < nmon && k < MAX_MON; k++) if (shown >> k & 1) draw_monster(k, TRUE);
    if (char_entry_first[type]) { btl_event(0); entry_shown(); }
    memset(slide_lead, 0xff, sizeof(slide_lead)); memset(slide_off, 0, sizeof(slide_off));
    for (u16 k = 0; k < nmon && k < 6; k++) slide_g[k] = btl_type == 2 ? mon_side(k) : btl_type == 3 ? 1 + !mon[k].flip : 0;
    for (u16 k = 0; k < nmon && k < 6; k++)
        if (slide_lead[slide_grp(k)] == 0xff && (shown >> k & 1)) slide_lead[slide_grp(k)] = k;
    group_slide = TRUE;
    memset(slide_tx, 0, sizeof(slide_tx));
    if (!btl_monster_entry_exit(type, shown, FALSE)) wipe_mask = 0;
    if (group_slide)
        for (u16 n = 0; n < 60; n++) {
            bool done = TRUE;
            for (u16 k = 0; k < nmon && k < 6; k++) if (slide_tx[k] != slide_off[slide_grp(k)] >> 3) done = FALSE;
            if (done) break;
            scene_frame();
        }
    if (group_slide)
        for (u16 k = 0; k < nmon && k < 6; k++) if (slide_tx[k]) { mon[k].x = (mon[k].x - slide_tx[k]) & 63; slide_tx[k] = 0; }
    group_slide = FALSE;
    if (!char_entry_first[type]) { wipe_mask = 0; copies_set(0); redraw_living(); btl_event(0); entry_shown(); }
    wipe_mask = 0;
    copies_set(0);
    memset(mon_ox, 0, sizeof(mon_ox));
    btl_mon_shift(0);
    redraw_living();
    while (cur_k < CURTAIN_FRAMES) scene_frame();
    txt_tiles_hold(FALSE);
    refresh_window();
}

static __attribute__((noinline, optimize("Os"))) void choose_battle_type(void)
{
    u8 allowed = (form->prop[0] ^ 0xf0) & 0xf0, alive = 0;
    for (u16 i = 0; i < npty; i++) if (pty_hp(i)) alive++;
    if (btl_party_relic2 & 0x02) {
        if (allowed & 0xb0) allowed &= 0xb0;
        if (allowed & 0xd0) allowed &= 0xd0;
    }
    if (alive < 3 && (allowed & 0x70)) allowed &= 0x70;
    static const u8 rate[4] = { 0x1e, 0x07, 0x07, 0xcf };
    u8 cum[4], sum = 0;
    for (s16 y = 3, k = 0; y >= 0; y--, k++) {
        if (allowed & (0x80 >> k)) sum += rate[k] + 1;
        cum[y] = sum;
    }
    u8 r = rnd(sum);
    s16 x = 3;
    while (x > 0 && r >= cum[x]) x--;
    btl_type = x;
    if (DBGV(battle_test_type)) btl_type = (DBGV(battle_test_type) - 1) & 3;
    preempt = FALSE;
    menus_shut = FALSE;
    for (u16 i = 0; i < nmon; i++) if (monster_first(i)) menus_shut = TRUE;
    if (btl_type) battle_11e4 &= ~1;
    if (btl_type == 0 || btl_type == 3) {
        if (!menus_shut && !(form->prop[3] & 0x04)) {
            u8 chance = (btl_type * 8) | 0x20;
            if (btl_party_relic2 & 0x01) chance <<= 1;
            if (rand8() < chance) preempt = TRUE;
        }
    }
    for (u16 i = 0; i < npty; i++) {
        BtlEnt *e = &btl_ent[i];
        if (btl_type == 1) e->aa1 ^= 0x20;
        else if (btl_type == 2) e->aa1 &= ~0x20;
        if (magitek(i)) rider_pos(&pty[i], (e->aa1 & 0x20) != 0);
        else if (i != gau_pty && !((enemy_chars | ai_placed) >> i & 1)) {
            pty[i].y = char_y_tbl[btl_type][pty[i].slot];
            pty[i].x = char_x(pty[i].slot, (e->aa1 & 0x20) != 0);
        }
    }
    for (u16 i = 0; i < nmon; i++) {
        Mon *m = &mon[i];
        u8 w, h;
        mon_extent(i, &w, &h);
        m->hand_r = TRUE;
        if (btl_type == 1) { m->x = (32 - m->x - w) & 31; m->flip = TRUE; m->hand_r = FALSE; }
        else if (btl_type == 2 && (m->x + w) * 8 >= 0x68) { m->x = (8 - m->x - w) & 31; m->flip = TRUE; m->hand_r = FALSE; }
        else if (btl_type == 3) {
            m->x = (m->x + 6) & 31;
            if (m->x * 8 + w * 4 < 0x80) { m->flip = TRUE; m->hand_r = FALSE; }
        }
    }
}
static void text_lines(u8 mode)
{
    bool five = mode == 1;
    static const u8 at[4] = { CANVAS_Y - 9, CANVAS_Y + SLINE(1) - 3, CANVAS_Y + SLINE(2) - 3, CANVAS_Y + SLINE(3) - 3 };
    static const s8 v[4] = { LINE(0) - SLINE(0), LINE(1) - SLINE(1), LINE(2) - SLINE(2), LINE(3) - SLINE(3) };
    static const u8 at5[5] = { CANVAS_Y - 9, CANVAS_Y + SLINE5(1) - 3, CANVAS_Y + SLINE5(2) - 3, CANVAS_Y + SLINE5(3) - 3,
                               CANVAS_Y + SLINE5(4) - 3 };
    static const s8 v5[5] = { LINE(0) - SLINE5(0), LINE(1) - SLINE5(1), LINE(2) - SLINE5(2), LINE(3) - SLINE5(3),
                              LINE(4) - SLINE5(4) };
    _Static_assert(CANVAS_Y == 160, "text_lines: the window's place");
    _Static_assert(SLINE5(4) + 8 == 56, "the 5th line ends on the window's last text line");
    if (mode == 2) {
        static const u8 at8[1] = { CANVAS_Y - 9 };
        static const s8 v8[1] = { 8 };
        hud_vlines(at8, v8, 1);
        return;
    }
    if (!five) txt_fill(0, LINE(3) + 8, TXT_W * 8, LINE(4) + 8);
    if (five) hud_vlines(at5, v5, 5); else hud_vlines(at, v, 4);
}
static void bbg_draw(const BattleBG *bg)
{
    bank7_lend(11);
    for (u16 k = 0; k * TILE_BLOCK < bg->ntiles; k++) {
        aplib_fast(bg->tiles[k], arena);
        VDP_loadTileData((const u32 *)arena, T_BBG + k * TILE_BLOCK, min(TILE_BLOCK, bg->ntiles - k * TILE_BLOCK), DMA);
        load_vint();
    }
    aplib_fast(bg->map, arena);
    const u16 *bmap = (const u16 *)arena;
    #define BW(w, vf) TILE_ATTR_FULL(PAL0, 0, (vf), ((w) >> 11) & 1, T_BBG + ((w) & 0x7ff))
    u16 row[32];
    u16 nrows = BATTLE_BG_ROWS;
#ifdef BBG_CYCLE
    if (bg == &battle_bgs[BBG_CYCLE]) nrows += 4;
#endif
#define SRC(y) ((y) < BATTLE_BG_ROWS ? (y) : (y) - BATTLE_BG_ROWS)
    for (u16 y = 0; y < nrows; y++) {
        for (u16 x = 0; x < 32; x++) row[x] = BW(bmap[SRC(y) * 32 + x], (bmap[SRC(y) * 32 + x] >> 12) & 1);
        VDP_SAFE(map_run(BG_B, 0, y, row, 32, FALSE));
    }
    if (planeWidth > 32)
        for (u16 y = 0; y < nrows; y++) {
            const u16 *m = &bmap[SRC(y) * 32];
            u16 l[2] = { BW(m[0], (m[0] >> 12) & 1), BW(m[1], (m[1] >> 12) & 1) },
                r[2] = { BW(m[30], (m[30] >> 12) & 1), BW(m[31], (m[31] >> 12) & 1) };
            VDP_SAFE(map_run(BG_B, 32, y, l, 2, FALSE));
            VDP_SAFE(map_run(BG_B, planeWidth - 2, y, r, 2, FALSE));
        }
    for (u16 x = 0; x < 32; x++) row[x] = BW(bmap[x], !((bmap[x] >> 12) & 1));
    VDP_SAFE(map_run(BG_B, 0, planeHeight - 1, row, 32, FALSE));
    if (planeWidth > 32)
    {
        VDP_SAFE(map_run(BG_B, 32, planeHeight - 1, row, 2, FALSE));
        VDP_SAFE(map_run(BG_B, planeWidth - 2, planeHeight - 1, row + 30, 2, FALSE));
    }
    #undef BW
#undef SRC
    memcpy(pal_cur, bg->pal, 32);
    bank7_back(11);
    pal_cur[UI_SHADOW] = UI_COL_BLACK; pal_cur[UI_TEXT] = UI_COL_WHITE; pal_cur[UI_HEAL] = UI_COL_HEAL;
    pal_cur[UI_GREY] = UI_COL_GREY; pal_cur[UI_FILL] = UI_COL_FILL;
}
#if BTL_PLANE_FX

__attribute__((noinline, optimize("Os"))) bool btl_bbg_restore(u8 *step, u16 n)
{
    const BattleBG *bg = &battle_bgs[bbg_shown];
    u16 nb = divu_hw(min(n, bg->ntiles) + TILE_BLOCK - 1, TILE_BLOCK);
    u8 *buf = BATTLE_SCRATCH + DISSOLVE_BUF;
    _Static_assert(MAX_MAP_CELLS - DISSOLVE_BUF >= TILE_BLOCK * 32, "a background tile block in the scratch");
    if (*step < nb) {
        u16 k = *step, c = min(TILE_BLOCK, bg->ntiles - k * TILE_BLOCK);
        if (DMA_getQueueTransferSize() + c * 32 > DMA_getMaxTransferSize() || DMA_getQueueSize() + 1 > DMA_QUEUE_SIZE_DEFAULT - 8) return FALSE;
        scratch_take();
        bank7_lend(11);
        aplib_fast(bg->tiles[k], buf);
        bank7_back(11);
        DMA_queueDma(DMA_VRAM, buf, (T_BBG + k * TILE_BLOCK) * 32, c * 16, 2);
        scratch_queued();
        ++*step;
        return FALSE;
    }
    if (DMA_getQueueTransferSize() + 21 * 66 > DMA_getMaxTransferSize() || DMA_getQueueSize() + 21 > DMA_QUEUE_SIZE_DEFAULT - 8) return FALSE;
    scratch_take();
    bank7_lend(11);
    aplib_fast(bg->map, buf);
    bank7_back(11);
    const u16 *bm = (const u16 *)buf;
    u16 *rw = (u16 *)(buf + 2048);
    #define BW(w) TILE_ATTR_FULL(PAL0, 0, ((w) >> 12) & 1, ((w) >> 11) & 1, T_BBG + ((w) & 0x7ff))
    for (u16 r = 0; r <= BATTLE_BG_ROWS; r++, rw += 33) {
        rw[0] = r ? BW(bm[(r - 1) * 32 + 31]) : 0;
        if (r < BATTLE_BG_ROWS) for (u16 x = 0; x < 32; x++) rw[1 + x] = BW(bm[r * 32 + x]);
        if (!r) DMA_queueDma(DMA_VRAM, rw + 1, VDP_getPlaneAddress(BG_B, 0, 0), 32, 2);
        else DMA_queueDma(DMA_VRAM, rw, VDP_getPlaneAddress(BG_B, planeWidth - 1, r - 1), r < BATTLE_BG_ROWS ? 33 : 1, 2);
    }
    #undef BW
    scratch_queued();
    *step = 0xff;
    return TRUE;
}
#endif
COLD_OS static void setup(u8 group)
{
    BP_START();
    zbe = BATTLE_CLOCK << 2;
    if (DBG) { dbg_dice_seed = zbe; dbg_dice_n++; }
    btl_type = 0;
    extern u8 battle_grp_rng(void);
    u16 f = battle_rand_form != 0xffff ? battle_rand_form : event_battle_forms[group][battle_grp_rng() >= 0xc0 ? 1 : 0];
    battle_rand_form = 0xffff;
    if (f == 0xffff) {
        extern volatile u8 dbg_form_bad;
        if (DBG && !dbg_form_bad) dbg_form_bad = group ? group : 0xff;
        f = 0;
    }
    form = &formations[f];
    extern volatile u8 dbg_solo, dbg_keep;
    u8 m = DBGV(dbg_solo) && DBGV(dbg_solo) <= form->n ? 1 << (DBGV(dbg_solo) - 1) : DBGV(dbg_keep);
    if (m & ((1 << form->n) - 1)) {
        static Formation keep DBG_RAM;
        u8 j = 0;
        keep = *form;
        keep.shown = 0;
        for (u8 k = 0; k < form->n; k++) {
            if (!(m >> k & 1)) continue;
            keep.mon[j] = form->mon[k]; keep.pos[j] = form->pos[k]; keep.pos0[j] = form->pos0[k];
            keep.mapi[j] = form->mapi[k];
            if (form->shown >> k & 1) keep.shown |= 1 << j;
            j++;
        }
        keep.n = j;
        if (!keep.shown) keep.shown = 1;
        form = &keep;
    }
    form_idx = f; form_id = form->id;
    can_run = !(form->prop[1] & 0x02) && !(form->prop[3] & 0x04);
    cai = (form->prop[1] & 0x80) ? char_ai_defs[form->prop[2]] : NULL;
    ai_ended = ai_learn_rage = FALSE;
    gau_pty = 0xff; gau_enemy = FALSE; enemy_chars = 0;
    btl_golem_hp = 0;
    summoned = 0;
    possessed = char_left = 0;
    {
        u16 n = 0;
        for (u16 c = 0; c < 16; c++) n += (char_flags[c] & 7) == cur_party && (char_flags[c] & 0x40);
        if ((event_bits[0x5f] & 0x08) || form->n >= 6 || n >= 4) battle_11e4 &= ~1;
        if ((battle_11e4 & 1) && char_ai_defs[0x0a]) cai = char_ai_defs[0x0a];
    }
    fade_state = 0;
    brightness = 0;

    pal_changed();
    screen_update();
    BTL_VBLANK(SYS_doVBlankProcess());
    bank7_set(7);
    screen_off();
    SYS_disableInts();
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    VDP_setScrollingMode(HSCROLL_LINE, VSCROLL_PLANE);
    {
        static const s16 zero[224];
        VDP_setHorizontalScrollLine(BG_A, 0, (s16 *)zero, 224, DMA);
        VDP_setHorizontalScrollLine(BG_B, 0, (s16 *)zero, 224, DMA);
        static const s16 half[224 - 152] = { [0 ... 224 - 152 - 1] = 256 };
        VDP_setHorizontalScrollLine(BG_B, 152, (s16 *)half, 224 - 152, DMA);
    }
    bg_wave_sent = 0xff; bg_aside = 0;
    VDP_setVerticalScroll(BG_A, 0); VDP_setVerticalScroll(BG_B, 0);
    VDP_setWindowOnTop(0);
    VDP_resetSprites();
    u8 bgi = (battle_bg & 0x3f) != 0x3f ? battle_bg & 0x3f : cur->battle_bg;
    if (cai && cai->bg != 0xff) bgi = cai->bg;
    btl_bg = bgi;
    if (!battle_bgs[bgi].ntiles) bgi = cur->battle_bg;
    const BattleBG *bg = &battle_bgs[bgi];
    bbg_shown = bgi;
    loading = TRUE;
    load_vint();
    if (bg->ntiles) bbg_draw(bg);
    load_vint();
    pal_cur[UI_SHADOW] = UI_COL_BLACK; pal_cur[UI_TEXT] = UI_COL_WHITE; pal_cur[UI_HEAL] = UI_COL_HEAL;
    pal_cur[UI_GREY] = UI_COL_GREY; pal_cur[UI_FILL] = UI_COL_FILL;
    nmon = form->n;
    end_hold = FALSE;
    memset(battle_vars, 0, sizeof(battle_vars));
    aps_sum = aps_t = 0;
    memset(aph_t, 0, sizeof aph_t);
    ap_drive = FALSE;
    memset(plan_i, 0, sizeof(plan_i));
    if (DBG) dbg_form_id = form->id;
    memcpy(battle_vars + 4, battle_switches, 0x14);
    battle_vars[11] &= ~0x80;
    battle_vars[12] &= ~0x91;
    dec_timers_menu_battle();
    timer_shown = (battle_switches[8] & 0x40) != 0; timer_wait = 0; timer_tiles_reset();
    memset(BTL_CORE, 0, sizeof(BtlCore));
    btl_timer_reset();
    aw_amp[0] = aw_amp[1] = 0xff;
    flow_init();
    default_dance = 0xff;
    raising = 0;
    mon_seen = 0;
    mc_n = 0; mc_off = 0;
    u8 gfx_used[MAX_MON];
    u16 gfx_tile[MAX_MON];
    u8 gfx_slot[MAX_MON];
    u16 slot_next = 0;
    memset(gfx_used, 0xff, sizeof(gfx_used));
    u16 next = T_MON;
    btl_mon_own = (form->id == 447 || form->id == 448) && nmon == 1;
    for (u16 i = 0; i < nmon; i++) {
        Mon *m = &mon[i];
        m->d = &monster_defs[form->mon[i]];
        m->hp = m->d->hp;
        m->vigor = 0x38 + (rand8() & 7);
        btl_core_monster(ENT_MON(i), m->d->prop, m->vigor);
        btl_set_steal(ENT_MON(i), m->d->items[0], m->d->items[1]);
        m->hp = btl_ent[ENT_MON(i)].hp;
        m->alive = TRUE;
        m->hidden = !(form->shown >> i & 1);
        m->flip = m->conf = FALSE;
        m->untargetable = cai && !(ff6_mask(cai->targets) >> i & 1);
        m->turn = 0;
        m->ai_loop[0] = 0;
        m->ai_loop[1] = m->d->ai_retal;
        m->ai_cnt[0] = m->ai_cnt[1] = 0xff;
        m->retal_from = 0xff;
        m->var = 0;
        const MonsterGfx *g = &monster_gfx[m->d->gfx];
        mon_gfxi[i] = m->d->gfx;
        mon_tl[i] = mon_cache(m->d->gfx);
        m->size = g->size;
        slide_rows(i);
        u8 pos = form->pos0[i];
        m->x = pos >> 4;
        m->y = pos & 15;
        u16 k = 0;
        while (gfx_used[k] != 0xff && gfx_used[k] != m->d->gfx) k++;
        if (gfx_used[k] != m->d->gfx) {
            gfx_used[k] = m->d->gfx;
            gfx_tile[k] = next;
            if (slot_next + g->vtiles > SLOT_POOL) SYS_die("monster slots over SLOT_POOL");
            gfx_slot[k] = slot_next;
            mon_slots_build(i, mon_slot_pool + slot_next);
            slot_next += g->vtiles;
            mon_slot_k[i] = mon_slot_pool + gfx_slot[k];
            mon_load_pc(i, next, NULL, FALSE);
            load_vint();
            next += g->vtiles;
        }
        mon_slot_k[i] = mon_slot_pool + gfx_slot[k];
        m->pal = PAL1;
        m->tile = mon_tile0[i] = gfx_tile[k];
    }
    memcpy(pal_cur + 16, form->pal, 32);
    btl_eff_pal = btl_mon_own && form->id == 448 ? PAL2 : PAL1;
    { extern void btl_glow_reset(void); btl_glow_reset(); }
    pal_cur[16] = 0;
    npty = 0;
    pty_turn = 0;
    npc.ch = 0xff;
    pane_hide = ai_hidden = 0;
    ai_placed = 0;
    if (cai && (cai->flags & 0x80)) {
        for (u16 slot = 0; slot < 4; slot++) {
            u8 prop = cai->slot[slot][0], c = 0;
            if (prop == 0xff) continue;
            while (c < NUM_CHARS && chars[c].actor != (prop & 0x3f)) c++;
            if (c == NUM_CHARS) continue;
            if (cai->slot[slot][1] != 0xff) ch_gfx(c, cai->slot[slot][1]);
            if (prop & 0x80) { npc.ch = c; npc.slot = slot; continue; }
            add_pty(c, slot);
            pty[npty - 1].ai = cai->ai[slot];
            pty[npty - 1].ai_retal = cai->ai_retal[slot];
            if (cai->slot[slot][3] != 0xff) {
                pty[npty - 1].x = ai_x(cai->slot[slot]); pty[npty - 1].y = cai->slot[slot][4] * 2;
                ai_placed |= 1 << (npty - 1);
            }
        }
    } else {
        for (u16 slot = 0; slot < 4; slot++)
            for (u16 c = 0; c < 16 && npty < MAX_PTY; c++) {
                if ((char_flags[c] & 7) != cur_party || !(char_flags[c] & 0x40)) continue;
                if (((char_flags[c] >> 3) & 3) != slot) continue;
                add_pty(c, slot);
            }
        for (u16 k = 0; cai && k < 4; k++) {
            u8 prop = cai->slot[k][0], c = 0;
            if (prop == 0xff) continue;
            while (c < NUM_CHARS && chars[c].actor != (prop & 0x3f)) c++;
            if (c == NUM_CHARS) continue;
            s16 in = -1;
            for (u16 i = 0; i < npty; i++) if (pty[i].ch == c) in = i;
            if (in >= 0) {
                pty[in].ai = cai->ai[k]; pty[in].ai_retal = cai->ai_retal[k];
                if (prop & 0x80) { pty[in].gone = TRUE; pane_hide |= 1 << in; ai_hidden |= 1 << in; }
                continue;
            }
            u8 used = 0;
            for (u16 i = 0; i < npty; i++) used |= 1 << pty[i].slot;
            u8 slot = 0;
            while (slot < 4 && (used >> slot & 1)) slot++;
            if (slot == 4 || npty >= MAX_PTY) continue;
            if (cai->slot[k][1] != 0xff) ch_gfx(c, cai->slot[k][1]);
            add_pty(c, slot);
            pty[npty - 1].ai = cai->ai[k];
            pty[npty - 1].ai_retal = cai->ai_retal[k];
            if (c == CH_GAU && (prop & 0x40)) gau_pty = npty - 1;
            else if (prop & 0x40) {
                enemy_chars |= 1 << (npty - 1);
                pty_turn |= 1 << (npty - 1);
                pane_hide |= 1 << (npty - 1);
                if (cai->slot[k][3] != 0xff) { pty[npty - 1].x = ai_x(cai->slot[k]); pty[npty - 1].y = cai->slot[k][4] * 2; }
            }
            if ((prop & 0x80) && cai->slot[k][3] != 0xff) {
                pty[npty - 1].x = ai_x(cai->slot[k]);
                pty[npty - 1].y = cai->slot[k][4] * 2;
                ai_placed |= 1 << (npty - 1);
            }
            if (prop & 0x80) { pty[npty - 1].gone = TRUE; pane_hide |= 1 << (npty - 1); ai_hidden |= 1 << (npty - 1); }
        }
    }
    if (cai && (cai->flags & 0x01)) pane_hide = 0x0f;
    btl_party_relic2 = 0;
    for (u16 i = 0; i < 4; i++)
        if (i < npty) btl_core_char(i, pch(i), char_flags[pty[i].ch] & 0x20);
        else btl_core_absent(i);
    for (u16 i = nmon; i < MAX_MON; i++) btl_core_absent(ENT_MON(i));
    choose_battle_type();
    mon_vram_end = next;
    mon_imp_on = 0; imp_nblk = 0;
    mon_offsets_init();
    load_vint();
    for (u16 i = 0; i < nmon; i++) draw_monster(i, !mon[i].hidden);
    load_vint();
    sync_from_core();
    mon_clear_set();
    memset(btl_mon_timer, 0, sizeof(btl_mon_timer));
    btl_anim_init();
    btl_char_ai = 0;
    for (u16 i = 0; i < npty; i++) {
        BtlChar *b = &btl_chars[pty[i].slot];
        b->used = TRUE;
        b->actor = pch(i)->actor;
        b->gfx = pob(i)->gfx;
        b->dead = !pch(i)->hp && !pty_zombie(i);
        b->magitek = magitek(i);
        b->facing = PTY_RIGHT(i);
        b->pos_x = pty[i].x;
        b->pos_y = pty[i].y + (b->magitek ? RIDER_DY : 8);
        b->hidden = TRUE;
        b->out_party = (ai_hidden >> i & 1) != 0;
        if (ai_placed >> i & 1) btl_char_ai |= 1 << pty[i].slot;
    }
    if (npc.ch != 0xff) {
        BtlChar *b = &btl_chars[npc.slot];
        b->used = TRUE;
        b->actor = chars[npc.ch].actor;
        b->gfx = obj[npc.ch].gfx;
        b->hidden = b->out_party = TRUE;
        b->pos_x = char_x(npc.slot, FALSE);
        b->facing = (char_right_tbl[btl_type] >> npc.slot) & 1;
        b->pos_y = char_y_tbl[btl_type][npc.slot] + 8;
        const u8 *e = cai->slot[npc.slot];
        if (e[3] != 0xff) { b->pos_x = ai_x(e); b->pos_y = e[4] * 2 + 8; btl_char_ai |= 1 << npc.slot; }
        obj[npc.ch].shown_pose = 0xff;
    }
    u16 copies = 0;
    u16 extra = 0;
    for (u16 i = 0; i < nmon; i++) {
        copies += mon[i].size * mon[i].size;
        u8 ew, eh;
        mon_extent(i, &ew, &eh);
        if ((ew + 1) * eh > mon[i].size * mon[i].size) extra += (ew + 1) * eh - mon[i].size * mon[i].size;
    }
    if ((s16)(T_BAR - mon_vram_end - copies - extra) >= 128) copies += extra;
    copy_top = mon_vram_end + copies;
    sink_m = 0xff; sink_rise = sink_hold = FALSE;
    s16 room = (s16)(T_BAR - mon_vram_end - copies) >> 3;
    u16 xn = room > 0 ? min(room, 16) : 0;
    bool mtek = TRUE;
    for (u16 i = 0; i < npty; i++) if (magitek(i)) mtek = FALSE;
    btl_anim_vram(bg->ntiles <= 320 - 128 ? T_BBG + 320 - 128 : 0, T_BAR - xn * 8, xn, mtek);
    aura_t0 = copy_top;
    aura_tn = room > (s16)xn ? (room - xn) * 8 : 0;
    aura_n = 0;
    aura_borrow = FALSE;
    aura_top = min(copy_top, T_BAR - xn * 8);
    init_gauges();
    gauge_off = cfg_menu & 0x80;
    mon_leaving = esc_fade = 0;
    obj_reset_vram();
    obj_guest = npc.ch != 0xff ? npc.ch : OBJ_NONE;
    extern u8 battle_obj[4];
    for (u16 k = 0; k < 4; k++) battle_obj[k] = k < npty ? pty[k].ch : OBJ_NONE;
    load_vint();
    obj_battle_resident(battle_obj, npty);
    load_vint();
    obj_battle_pals();
    if (btl_eff_pal == PAL2) {
        memset(pal_cur + 32, 0, 32);
        pal_cur[34] = 0xEEE;
        pal_changed();
    }
    hud_fx(TRUE);
    ui_pal_set(PAL0);
    VDP_loadTileData(ui_win_tiles, T_UI, UI_WIN_NTILES, DMA);
    make_sprite_tiles();
    load_vint();
    pty_kept = 0;
    memset(gauge_drawn, 0xff, sizeof(gauge_drawn));
    gauge_tpl_ok = FALSE;
    update_gauges();
    txt_window(WIN_H);
    txt_small = TRUE;
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL0, 1, 0, 0, T_UI), 34, 19, 28, 12);
    txt_tiles_hold(TRUE);
    txt_tiles_begin(btl_spare());
    load_vint();
    text_lines(0); bz_lines = FALSE;
    frames_split = -1;
    battle_frames(TRUE);
    frames_want = -1;
    menu_open = FALSE;
    cur_actor = 0xff;
    acting = FALSE;
    scan_who = 0xff;
    btl_strago = 0xff;
    for (u16 i = 0; i < npty; i++) if (pch(i)->actor == 7) btl_strago = i;
    memset(btl_lore_new, 0, 3);
    memset(nums, 0, sizeof(nums));
    refresh_window();
    battle_switches[8] &= ~1;
    loading = FALSE;
    SYS_enableInts();
    pal_reload();
    screen_update();
    BTL_VBLANK(SYS_doVBlankProcess());
    VDP_setEnable(TRUE);
    fade_in(0x10);
}
static void level_up(Char *c)
{
    while (c->level < 99) {
        u32 need = 0;
        for (u16 l = 0; l < c->level; l++) need += level_up_exp[l];
        if (c->exp < need * 8) break;
        c->level++;
        u16 inc[2] = { level_up_hp[c->level - 2], level_up_mp[c->level - 2] };
        u8 b = c->esper < 27 ? esper_prop[c->esper][10] : 0xff;
        if (b <= 5) {
            static const u8 k[3] = { 0x1a, 0x4e, 0x80 };
            u16 *p = &inc[b >= 3];
            u16 add = (u8)*p * k[b % 3] >> 8;
            *p += add ? add : 1;
        } else if (b == 6) inc[0] += inc[0];
        else if (b >= 9 && b <= 16) {
            u8 *s = &c->vigor + ((b - 9) >> 1);
            *s = min(*s + ((b & 1) ? 1 : 2), 128);
        }
        c->max_hp = min(c->max_hp + inc[0], 9999);
        c->max_mp = min(c->max_mp + inc[1], 999);
    }
}
#define ST1_GONE (ST1_DEAD | ST1_PETRIFY | ST1_ZOMBIE)
static bool won_alive(u8 i)
{
    return !pty[i].gone && btl_ent[i].present && !(btl_ent[i].st[0] & ST1_GONE);
}
static bool inc_learn_magic(u8 *pct, u8 spell, u8 rate, u8 ap)
{
    if (!rate || spell >= 54 || pct[spell] == 0xff) return FALSE;
    u16 sum = pct[spell] + (u8)(rate * ap);
    pct[spell] = sum >= 100 ? 0x80 : sum;
    return TRUE;
}
static void win_battle(u32 *exp_out, u32 *gp_out)
{
    u32 exp = 0, gp = 0;
    u16 alive = 0;
    nrw = 0;
    u8 ap = form_id < 0x200 ? battle_magic_points[form_id] : 0;
    bool morph_on = battle_vars[12] & 0x08, ap_shown = FALSE;
    for (u16 i = 0; i < nmon; i++)
        if (btl_ent[ENT_MON(i)].st[0] & ST1_GONE) {
            if (!(battle_11e4 & 2)) exp += mon[i].d->exp;
            gp += mon[i].d->gil + mon_took[i];
        }
    for (u16 i = 0; i < npty; i++) alive += won_alive(i);
    exp = alive ? udiv32(exp, alive, NULL) : 0;
    if (exp) rw_add(RW_EXP, 0, 0);
    bool doubled = FALSE;
    for (u16 i = 0; i < npty; i++) {
        if (!won_alive(i)) continue;
        if ((btl_ent[i].relic5 & 0x10) && !doubled) { doubled = TRUE; gp <<= 1; }
        Char *c = pch(i);
        if (c->actor == 0 && morph_on) {
            ap_shown = TRUE;
            morph_counter = min(morph_counter + ap * 2, 0xff);
        }
        for (u16 n = (btl_ent[i].relic5 & 0x08) ? 2 : 1; n; n--)
            c->exp = min(c->exp + exp, 15000000);
        if (c->actor >= 12) continue;
        u8 *pct = &spell_pct[c->actor * 54];
        for (const u8 *e = &c->weapon; e <= &c->relic2; e++)
            if (*e != 0xff) ap_shown |= inc_learn_magic(pct, item_prop[*e * 30 + 4], item_prop[*e * 30 + 3], ap) && morph_on;
        if (c->esper < 27)
            for (u16 k = 0; k < 5; k++)
                if (esper_prop[c->esper][k * 2 + 1] != 0xff)
                    ap_shown |= inc_learn_magic(pct, esper_prop[c->esper][k * 2 + 1], esper_prop[c->esper][k * 2], ap) && morph_on;
    }
    if (ap_shown && ap) rw_add(RW_AP, 0, ap);
    for (u16 i = 0; i < npty; i++) {
        if (!won_alive(i)) continue;
        Char *c = pch(i);
        u8 old = c->level;
        level_up(c);
        if (c->level != old) rw_add(RW_LEVEL, i, 0);
        if (c->actor == 0 || c->actor == 6)
            for (u16 k = 0; k < 16; k++) {
                const u8 *e = natural_magic_tbl[c->actor ? 1 : 0][k];
                u8 *b = &spell_pct[c->actor * 54 + e[0]];
                if (e[1] > old && e[1] <= c->level && *b != 0xff) *b = 0x80;
            }
        if (c->actor < 12)
            for (s16 id = 53; id >= 0; id--) {
                u8 *b = &spell_pct[c->actor * 54 + id];
                if (*b == 0x80) { *b = 0xff; rw_add(RW_LEARN, i, id); }
            }
        if (c->level == old) continue;
        if (c->actor == 2) {
            u8 now = swdtech_known(c), lv = c->level;
            c->level = old;
            if (now != swdtech_known(c)) rw_add(RW_SWD, i, 0);
            c->level = lv;
        }
        if (c->actor == 5) {
            u8 now = blitz_known(c), lv = c->level;
            c->level = old;
            if (now != blitz_known(c)) rw_add(RW_BLITZ, i, 0);
            c->level = lv;
        }
    }
    for (s16 k = 23; k >= 0; k--)
        if (btl_lore_new[k >> 3] & (1 << (k & 7))) { known_lore[k >> 3] |= 1 << (k & 7); rw_add(RW_LORE, 0, ATK_FIRST_LORE + k); }
    for (u16 i = 0; i < npty; i++)
        if (pch(i)->actor == 10) {
            u8 d = battle_bg_dance[btl_bg & 0x3f];
            if (d < 8 && !(known_dances & (1 << d))) { known_dances |= 1 << d; rw_add(RW_DANCE, 0, 0); }
        }
    u8 drop[6], dropn[6], nd = 0;
    for (s16 i = nmon - 1; i >= 0; i--) {
        if (!(btl_ent[ENT_MON(i)].st[0] & ST1_GONE)) continue;
        u8 it = mon[i].d->items[rand8() < 0x20 ? 2 : 3];
        if (it == 0xff) continue;
        u16 k = 0;
        while (k < nd && drop[k] != it) k++;
        if (k == nd) { if (nd == 6) continue; drop[nd] = it; dropn[nd++] = 0; }
        dropn[k]++;
    }
    for (u16 k = 0; k < nd; k++) {
        for (u16 q = 0; q < dropn[k]; q++) add_item(drop[k]);
        rw_add(RW_ITEM, dropn[k], drop[k]);
    }
    if (gp) rw_add(RW_GP, 0, 0);
    gil = min(gil + gp, 9999999);
    *exp_out = exp;
    *gp_out = gp;
}
static const u8 battle_songs[8] = { 0x24, 0x14, 0x33, 0x2e, 0x1a, 0x3b, 0, 0 };
#include "battle/events.inc"

#define DBG_PTY(k) \
    DV("P" #k " HP", btl_ent[k].hp, DV_DEC), DV("P" #k " ATB", pty[k].atb, DV_DEC), \
    DV("P" #k " X", pty[k].x, DV_DEC | DV_SIGN), DVP("P" #k " POSX", btl_chars, (k) * sizeof(BtlChar) + __builtin_offsetof(BtlChar, pos_x), 2, DV_DEC | DV_SIGN), \
    DV("P" #k " AA1", btl_ent[k].aa1, 0), DV("P" #k " ST", btl_ent[k].st, 0), \
    DV("P" #k " FS", FL->st[k], 0), DV("P" #k " WAIT", FL->aw_dur[k], 0),     DVP("P" #k " AOX", btl_chars, (k) * sizeof(BtlChar) + __builtin_offsetof(BtlChar, anim_off_x), 2, DV_DEC | DV_SIGN),     DV("P" #k " DX", pty[k].dx, DV_DEC | DV_SIGN)
#if DBG
const DbgVar dbg_btl_party[] DBG_CONST = {
    DBG_PTY(0), DBG_PTY(1), DBG_PTY(2), DBG_PTY(3),
    DV("NPTY", npty, 0), DV("ACTOR", cur_actor, 0), DV("MENU", menu_state, 0),
    DV("RUNHELD", run_held, 0), DV("P0 RUN", pty[0].run, DV_DEC), DV("P0 RAN", pty[0].ran, 0), DV("P0 DC", pty[0].dc, 0),
    DV("P0 READY", pty[0].ready, 0),
    DV_END
};
#define DBG_MON(k) \
    DV("M" #k " HP", mon[k].hp, DV_DEC), DV("M" #k " ATB", mon[k].atb, DV_DEC), \
    DV("M" #k " LIVE", mon[k].alive, 0), DV("M" #k " HIDE", mon[k].hidden, 0), \
    DV("M" #k " ST", btl_ent[4 + (k)].st, 0), DV("M" #k " FS", FL->st[4 + (k)], 0)
const DbgVar dbg_btl_mon[] DBG_CONST = {
    DBG_MON(0), DBG_MON(1), DBG_MON(2), DBG_MON(3), DBG_MON(4), DBG_MON(5),
    DV("NMON", nmon, 0), DV("F IDX", form_idx, DV_DEC), DV("F ID", form_id, 0),
    DV("RAND F", battle_rand_form, 0),
    DV_END
};
const DbgVar dbg_btl_flow[] DBG_CONST = {
    DV("ACTING", acting, 0), DV("PHASE", phase, 0),
    DV("A PARTY", act.by_party, 0), DV("A WHO", act.who, 0), DV("A KIND", act.kind, 0), DV("A ARG", act.arg, 0),
    DV("A TPRTY", act.target_party, 0), DV("A TARG", act.target, 0),
    DV("FL ACT", FL->acting, 0), DV("FL IMM", FL->imm, 0), DV("FL RET", FL->retaling, 0),
    DV("AWQ R", FL->awq_r, 0), DV("AWQ W", FL->awq_w, 0), DV("ACTQ R", FL->actq_r, 0), DV("ACTQ W", FL->actq_w, 0),
    DV("RETQ R", FL->retq_r, 0), DV("RETQ W", FL->retq_w, 0),
    DV("WON", party_won, 0), DV("ESCAPED", escaped, 0), DV("OVER", battle_over, 0),
    DV("BTL BG", btl_bg, 0), DV("AUTO", battle_autoplay, 0),
    DV_END
};
#endif
