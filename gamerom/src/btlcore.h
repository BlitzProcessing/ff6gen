#pragma once
#include "game.h"
#include "mem.h"
#include "battle_data.h"

#define BTL_N 10
extern u16 btl_golem_hp;
extern u8 btl_dog, btl_dog_from;
extern u16 btl_cover;
extern u8 btl_protected, btl_coverer;
#define BTL_MASK(i) ((i) < 4 ? 1u << (i) : 0x100u << ((i) - 4))
#define BTL_NONE 0xffff

enum { ST1_BLIND = 0x01, ST1_ZOMBIE = 0x02, ST1_POISON = 0x04, ST1_MAGITEK = 0x08, ST1_VANISH = 0x10, ST1_IMP = 0x20,
       ST1_PETRIFY = 0x40, ST1_DEAD = 0x80 };
enum { ST2_CONDEMNED = 0x01, ST2_NEAR_FATAL = 0x02, ST2_IMAGE = 0x04, ST2_SILENCE = 0x08, ST2_BERSERK = 0x10,
       ST2_CONFUSE = 0x20, ST2_SAP = 0x40, ST2_SLEEP = 0x80 };
enum { ST3_DANCE = 0x01, ST3_REGEN = 0x02, ST3_SLOW = 0x04, ST3_HASTE = 0x08, ST3_STOP = 0x10, ST3_SHELL = 0x20,
       ST3_SAFE = 0x40, ST3_REFLECT = 0x80 };
enum { ST4_RAGE = 0x01, ST4_FROZEN = 0x02, ST4_RERAISE = 0x04, ST4_MORPH = 0x08, ST4_CONTROL = 0x10, ST4_HIDE = 0x20,
       ST4_INTERCEPTOR = 0x40, ST4_FLOAT = 0x80 };

enum { CMD_FIGHT = 0x00, CMD_ITEM = 0x01, CMD_MAGIC = 0x02, CMD_STEAL = 0x05, CMD_CAPTURE = 0x06, CMD_BUSHIDO = 0x07, CMD_THROW = 0x08,
       CMD_TOOLS = 0x09, CMD_RUNIC = 0x0b, CMD_SKETCH = 0x0d,
       CMD_MIMIC = 0x12, CMD_ROW = 0x14, CMD_DEF = 0x15, CMD_JUMP = 0x16, CMD_POSSESS = 0x1c, CMD_MAGITEK = 0x1d };
#define ITEM_FIRST_TOOL 0xa3
#define ITEM_BIO_BLASTER 0xa4
#define ITEM_FLASH 0xa5
#define ATK_BIO_BLAST_TOOL 0x7d
#define ITEM_FIRE_SKEAN 0xab
#define ITEM_BOLT_EDGE 0xad
#define ITEM_INVIZ_EDGE 0xae
#define ITEM_SHADOW_EDGE 0xaf
#define ATK_FIRE_SKEAN 0x51
#define ATK_BATTLE 0xee
#define ATK_SPECIAL 0xef

typedef struct {
    bool present;
    u8 aa1;
    u8 level, speed, vigor, stamina, mag;
    u8 evade, mevade;
    u8 atk[2], hit[2], elem[2], wflags[2], wspecial[2];
    u8 def, mdef;
    u8 absorb, nul, weak, half;
    u16 hp, mp, max_hp, max_mp;
    u8 relic1, relic3, relic4, relic5;
    u8 st[4];
    u8 set[4], clr[4];
    u8 immune[4];
    u8 mflags, mstatus;
    u8 special_prop, special_anim;
    u8 block[2];
    u8 extra, retal_flags;
    u8 sleep_ctr, stop_ctr, reflect_ctr, freeze_ctr, condemn;
    u8 dc, dc_add, dot_ctr, poison_mult;
    u16 atb_const;
    u8 prev_attacker;
    u8 retal_target, retal_cmd_target, retal_attack_target, retal_item_target, retal_elem_target;
    u8 last_cmd, last_attack, last_item, last_elem;
    u8 pending, dot_kind;
    bool anchored;
} BtlEnt;

typedef struct {
    u16 targets, hit;
    u16 miss;
    u16 taken[BTL_N], healed[BTL_N];
    bool crit;
    bool no_mp;
    bool silenced;
    u8 stolen;
    u8 steal_msg;
    u8 escape;
    u16 left;
    u8 block[4];
    u16 runic;
    u8 msg;
    u8 scan;
} BtlResult;
typedef struct {
    u8 cmd;
    u8 anim;
    u8 dice[3];
    u8 nix;
} WpnFx;
extern WpnFx btl_wpn;
extern u8 btl_xkill;

#define BTL_SWAP_N 3
typedef struct {
    u32 map[BTL_SWAP_N][2];
    u16 at[BTL_SWAP_N], free, pal[11];
    u8 gfx[BTL_SWAP_N], n, on, pty;
} BtlSwap;
typedef struct {
    BtlEnt ent[BTL_N];
    BtlResult res;
    u8 steal[BTL_N][2];
    u16 mon_timer[BTL_N];
    u8 vars[0x24];
    u16 invincible;
    u8 flow[374];
    BtlSwap swap;
    BtlResult refl;
    u8 refl_to[BTL_N];
    u16 targetable;
    s16 wave_lines[32];
    u8 wave_amp[2], wave_ph[2];
} BtlCore;
#define BTL_CORE ((BtlCore *)(mode_ram.b.state + MODE_STATE_SIZE - sizeof(BtlCore)))
#define btl_ent (BTL_CORE->ent)
#define btl_res (BTL_CORE->res)
#define btl_mon_timer (BTL_CORE->mon_timer)
#define btl_vars (BTL_CORE->vars)
#define btl_invincible (BTL_CORE->invincible)
#define btl_refl (BTL_CORE->refl)
#define btl_refl_to (BTL_CORE->refl_to)
#define btl_targetable (BTL_CORE->targetable)

void btl_core_reequip(u8 i, const Char *c);
void btl_core_char(u8 i, const Char *c, u8 row_back);
void btl_core_monster(u8 i, const u8 *prop, u8 vigor);
void btl_core_rage(u8 i, const RageDef *r);
void btl_core_absent(u8 i);
void btl_calc_speed(u8 i);
void btl_set_steal(u8 i, u8 rare, u8 common);
u8 btl_rand(void);
u8 btl_randa(u8 n);

void btl_attack(u8 a, u8 cmd, u8 id, u16 targets);
extern u8 btl_sketch_target, btl_sketch_source, btl_sketch_attack;
extern u16 btl_sketch_id;
u8 btl_ai_command(u8 attack);
u16 btl_runic_holders(void);
extern bool btl_undodge;
extern u8 btl_strago, btl_lore_new[3];
extern u8 btl_split_n;
#define ATK_RETORT 0x56
extern u8 btl_swd_pass, btl_retort_hit, btl_retort_from[4];
extern u8 btl_fight_hand;
extern u8 btl_jump_left, btl_jump_spear;
extern u8 btl_weapon_spell;
extern u8 btl_weapon_follow;
extern bool btl_counter;
extern bool btl_weapon_own;
#define CMD_DICE 0x26
extern bool btl_free_cast;
extern u8 btl_party_relic2;
u8 btl_mp_cost(u8 who, u8 cost);
extern u16 btl_back_mask;
u8 btl_tool_anim(u8 id);
void btl_self_status(u8 i, u8 st_index, bool set);
u8 btl_alive(u8 i);
bool btl_can_act(u8 i);

enum { BTL_EV_DOT = 1, BTL_EV_TIMER = 2, BTL_EV_DOOM = 3, BTL_EV_RERAISE = 4 };
u8 btl_dec_counters(u8 *ev);
void btl_status_action(u8 i, u8 ev);
u16 btl_timer_counter(void);
void btl_timer_reset(void);
