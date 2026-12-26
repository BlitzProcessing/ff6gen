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
#define sp_mp(k) SP_PROP(k)[5]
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

static u8 mon_lut_buf[256] __attribute__((aligned(4))) LOW_RAM;
static u8 lut_of = 0xff;
static __attribute__((noinline, optimize("Os"))) void mon_lut(u8 i, const u8 *lut2, u8 *lut)
{
    const u8 *m = FORM_MAP(form, i);
    u8 n[16] __attribute__((aligned(2)));
    for (u16 k = 0; k < 16; k++) n[k] = lut2 ? lut2[m[k]] : m[k];
    const u32 *nw = (const u32 *)n;
    u32 *lw = (u32 *)lut;
    for (u16 h = 0; h < 16; h++, lw += 4) {
        u32 hi = n[h] * 0x10101010u;
        lw[0] = nw[0] | hi; lw[1] = nw[1] | hi; lw[2] = nw[2] | hi; lw[3] = nw[3] | hi;
    }
}
#define FLASH_BUF (DISSOLVE_BUF + 2048)
#define FLASH_MAX 64
#define BAR_BUF (MAX_MAP_CELLS - 2048)
#define BAR_MAP (BAR_BUF + 2 * TXT_W * 32)

static u16 scratch_q;
static bool dissolve_kept;
static bool boss_kept;
static void scratch_take(void)
{
    dissolve_kept = boss_kept = FALSE;
    if (scratch_q && DMA_getQueueSize() >= scratch_q) DMA_flushQueue();
    scratch_q = 0;
}
static void scratch_queued(void) { scratch_q = DMA_getQueueSize(); }
u8 *btl_scratch_take(void) { scratch_take(); return BATTLE_SCRATCH + DISSOLVE_BUF; }
void btl_scratch_queued(void) { scratch_queued(); }
static const u32 *mon_tl[MAX_MON];

static u8 mon_gfxi[MAX_MON];
#define mon_gfx(i) (&monster_gfx[mon_gfxi[i]])
#define mon_ix(i) (mon_gfx(i)->ix)
static const u32 mon_zero[8];
static inline const u32 *mon_tile(u8 i, u16 k) { u8 j = mon_ix(i)[k]; return j ? mon_tl[i] + (j - 1) * 8 : mon_zero; }
static void mon_conv(u8 i, const u8 *lut, u16 k0, u16 n, u8 *dst)
{
    const u8 *ix = mon_ix(i) + k0;
    for (u16 k = 0; k < n; ) {
        if (!ix[k]) { sprpal_conv(lut, (const u8 *)mon_zero, dst + k * 32, 1); k++; continue; }
        u16 a = k;
        do k++; while (k < n && ix[k]);
        sprpal_conv(lut, (const u8 *)(mon_tl[i] + (ix[a] - 1) * 8), dst + a * 32, k - a);
    }
}
static u8 mc_gfx[MAX_MON], mc_n;
static u16 mc_at[MAX_MON], mc_off;
static const u32 *mon_cache(u8 gfx)
{
    _Static_assert(MON_CACHE <= ARENA_SIZE, "the monster graphics cache in the arena");
    const MonsterGfx *g = &monster_gfx[gfx];
    if (!g->packed) return g->tiles;
    for (u16 k = 0; k < mc_n; k++) if (mc_gfx[k] == gfx) return (const u32 *)(arena + mc_at[k]);
    u16 sz = g->nt * 32;
    if (mc_off + sz > MON_CACHE) SYS_die("monster graphics over MON_CACHE");
    tilelz_unpack(g->packed, arena + mc_off, btl_lz_dict);
    mc_gfx[mc_n] = gfx;
    mc_at[mc_n++] = mc_off;
    mc_off += sz;
    return (const u32 *)(arena + mc_at[mc_n - 1]);
}
static void mon_cache_reload(void)
{
    for (u16 k = 0; k < mc_n; k++) tilelz_unpack(monster_gfx[mc_gfx[k]].packed, arena + mc_at[k], btl_lz_dict);
}
__attribute__((used)) u8 spr_pal[MAX_MON];
__attribute__((used)) u16 spr_tile[MAX_MON];
void btl_sketch_cells(SketchCells *c, u8 i)
{
    const MonsterGfx *g = mon_gfx(i);
    c->pieces = g->pc; c->count = g->npc;
    c->attr = TILE_ATTR_FULL(spr_pal[i], 0, 0, 0, spr_tile[i]);
    c->width = c->height = g->size * 8;
}
#define SLOT_POOL 160
static u8 mon_slot_pool[SLOT_POOL];
static const u8 *mon_slot_k[MAX_MON];
static void mon_slots_build(u8 i, u8 *out)
{
    const u16 sz = mon[i].size;
    const MonsterGfx *g = mon_gfx(i);
    for (u16 k = 0; k < g->npc; k++) {
        const MonPiece *p = &g->pc[k];
        u16 w = ((p->size >> 2) & 3) + 1, h = (p->size & 3) + 1, k0 = mulu_hw(p->y >> 3, sz) + (p->x >> 3);
        for (u16 tx = 0; tx < w; tx++)
            for (u16 ty = 0, kk = k0 + tx; ty < h; ty++, kk += sz) *out++ = kk;
    }
}
static u16 mon_slot_of(u8 i, u16 k)
{
    const u8 *sk = mon_slot_k[i];
    for (u16 s = 0, vt = mon_gfx(i)->vtiles; s < vt; s++) if (sk[s] == k) return s;
    return 0xffff;
}
static void mon_conv_pc(u8 i, const u8 *lut, u16 s0, u16 n, u8 *dst)
{
    const u8 *sk = mon_slot_k[i] + s0;
    for (u16 s = 0; s < n; s++) mon_conv(i, lut, sk[s], 1, dst + s * 32);
}
static void mon_load_pc(u8 i, u16 t, const u8 *lut2, bool queue)
{
    u8 *lut = mon_lut_buf; lut_of = 0xff;
    mon_lut(i, lut2, lut);
    const u16 vt = mon_gfx(i)->vtiles;
    queue = queue && vt <= FLASH_MAX;
    u8 *d0 = BATTLE_SCRATCH + (queue ? FLASH_BUF : DISSOLVE_BUF), *d = d0;
    const u16 cap = queue ? FLASH_MAX : (MAX_MAP_CELLS - DISSOLVE_BUF) / 32;
    const u8 *sk = mon_slot_k[i];
    scratch_take();
    u16 c = 0;
    for (u16 s = 0; s < vt; s++) {
        mon_conv(i, lut, sk[s], 1, d); d += 32;
        if (++c == cap) { VDP_loadTileData((const u32 *)d0, t, c, DMA); t += c; c = 0; d = d0; }
    }
    if (c) VDP_loadTileData((const u32 *)d0, t, c, queue ? DMA_QUEUE : DMA);
    if (queue) scratch_queued();
}
static void draw_monster_pal(u8 i, bool show, u8 pal);
static void draw_monster(u8 i, bool show) { draw_monster_pal(i, show, mon[i].pal); }
static void redraw_living(void);
static u16 mon_vram_end;
#define T_BAR (T_BSPR - 2 * TXT_W)
static bool name_bar;

static bool flash_ready, flash_pal;
static u16 flash_save[3];
static u16 slide_used[6][16];
static void flash_pal_off(void)
{
    if (!flash_pal) return;
    flash_pal = FALSE;
    memcpy(&pal_cur[16 + 8], flash_save, sizeof(flash_save));
    pal_load(16 + 8, 3);
}
#define AURA_CELLS 64
static u16 aura_t0, aura_tn, aura_n;
static u16 aura_top;
static bool aura_borrow;
static void mon_flash_prep(u8 i)
{
    Mon *m = &mon[i];
    u16 n = m->size * m->size;
    flash_ready = FALSE;
    if (mon_vram_end + n > (name_bar ? T_BAR : T_BSPR) || aura_borrow) return;
    const u8 *map = FORM_MAP(form, i);
    u8 bright[16] = { 0 };
    for (u16 k = 1; k < 16; k++) bright[k] = k == map[1] ? 9 : 8;
    static const u16 ctr[3] = { 0x000, 0xEEE, 0x000 };
    if (!flash_pal) memcpy(flash_save, &pal_cur[16 + 8], sizeof(flash_save));
    memcpy(&pal_cur[16 + 8], ctr, sizeof(ctr));
    pal_load(16 + 8, 3);
    flash_pal = TRUE;
    mon_load_pc(i, mon_vram_end, bright, TRUE);
    flash_ready = TRUE;
}
static void mon_flash(u8 i, bool on)
{
    Mon *m = &mon[i];
    if (!on) { if (!m->alive || m->hidden) redraw_living(); else draw_monster(i, TRUE); return; }
    if (!flash_ready) return;
    u16 tile = m->tile;
    m->tile = mon_vram_end;
    draw_monster_pal(i, TRUE, PAL1);
    m->tile = tile;
}
static void draw_monster_cells(u8 i, bool show, u8 pal);
static u8 mon_seen;
static u8 mon_shown;
static u8 mon_clear;

static void slide_rows(u8 i)
{
    const u8 *t = mon_ix(i);
    const u16 n = mon[i].size;
    for (u16 ty = 0; ty < 16; ty++) {
        slide_used[i][ty] = 0;
        for (u16 tx = 0; ty < n && tx < n; tx++, t++)
            if (*t) slide_used[i][ty] |= 1 << tx;
    }
}

static u8 mon_imp_on;
static u16 imp_own_tile[MAX_MON];
static u8 imp_own_sk[MAX_MON];
static u8 imp_off[MAX_MON];
static u8 imp_sk[8];
static u8 imp_blk_own[MAX_MON];
static u16 imp_blk_tile[MAX_MON];
static u8 imp_nblk;
_Static_assert(MAX_MON <= 8, "mon_imp_on");
static void mon_imp(u8 i, bool on)
{
    if (i >= nmon || on == (mon_imp_on >> i & 1)) return;
    Mon *m = &mon[i];
    if (on) {
        const MonsterGfx *g = &monster_gfx[MON_GFX_IMP];
        if (g->vtiles > sizeof(imp_sk)) return;
        const u8 *map = FORM_MAP(form, i);
        u16 b = 0;
        while (b < imp_nblk && FORM_MAP(form, imp_blk_own[b]) != map) b++;
        if (b == imp_nblk && mon_vram_end + g->vtiles > T_BAR) return;
        u16 w = 0, h = 0, all = 0;
        while (h < 16 && slide_used[i][h]) all |= slide_used[i][h++];
        while (all >> w) w++;
        imp_own_tile[i] = m->tile;
        imp_own_sk[i] = mon_slot_k[i] - mon_slot_pool;
        mon_imp_on |= 1 << i;
        mon_gfxi[i] = MON_GFX_IMP;
        mon_tl[i] = g->tiles;
        m->size = g->size;
        mon_slots_build(i, imp_sk);
        mon_slot_k[i] = imp_sk;
        if (b == imp_nblk) {
            imp_blk_own[b] = i; imp_blk_tile[b] = mon_vram_end; imp_nblk++;
            m->tile = mon_vram_end;
            mon_vram_end += g->vtiles;
            mon_load_pc(i, m->tile, NULL, TRUE);
        }
        m->tile = imp_blk_tile[b];
        u8 ox = w >= 5 ? (w - 3) >> 1 : 0, oy = h >= 5 ? (h - 3) >> 1 : 0;
        imp_off[i] = ox << 4 | oy;
        m->x = (m->x + ox) & 63;
        m->y += oy;
    } else {
        mon_imp_on &= ~(1 << i);
        mon_gfxi[i] = m->d->gfx;
        mon_tl[i] = mon_cache(m->d->gfx);
        mon_slot_k[i] = mon_slot_pool + imp_own_sk[i];
        m->tile = imp_own_tile[i];
        m->size = monster_gfx[m->d->gfx].size;
        m->x = (m->x - (imp_off[i] >> 4)) & 63;
        m->y -= imp_off[i] & 15;
    }
    slide_rows(i);
    if (mon_shown >> i & 1) draw_monster(i, TRUE);
}
void btl_mon_imp(u8 i) { mon_imp(i, !(mon_imp_on >> i & 1)); }
static u8 copy_mask;
u16 btl_party_hi;
static u8 mon_prio;

#define MP(i) ((mon_prio >> (i)) & 1)
static u8 mon_leaving;
static bool group_slide;
static s16 slide_tx[6];
static __attribute__((noinline)) void draw_monster_pal(u8 i, bool show, u8 pal)
{
    draw_monster_cells(i, show, pal);
}
static u8 wipe_mask;
static bool wipe_entry;
static s8 wipe_dir;
static s16 wipe_y;
static s16 mon_dx;
extern bool btl_curtain_on;

#define WIPE_RAMP 16
static s16 wipe_off;
#define WIPE_SOFT 24
static u8 wipe_soft;
static u8 copy_inplace;
static u16 copy_orig[MAX_MON];
static u16 copy_rows_on[MAX_MON];
static u8 copy_redraw;
static bool copy_rows(u8 i, u16 r0, u16 r1, u8 lv);
static bool copy_pc(u8 i, u16 k0, u16 k1, u8 lv);
static const u8 *span_lv;
static const u8 *span_rowlv;
static bool wipe_horz;
#define WIPE_HRAMP 32
static s16 wipe_x;
#define WIPE_HRAMP_X 56
#define WIPE_HLEAD 72
static u8 wipe_ph;
extern const s8 title_wave[256];
static __attribute__((noinline, optimize("Os"))) u8 wipe_level(u8 i, u16 ty, s16 y, s8 dir)
{
    if (!(wipe_mask >> i & 1)) return 0;
    if (!dir) return wipe_entry ? 8 : 0;
    bool below = wipe_entry == (dir < 0);
    s16 rc = (mon[i].y + ty) * 8 + 4;
    s16 h = below ? y - rc : rc - y;
    h += wipe_soft ? WIPE_SOFT : WIPE_RAMP;
    if (h <= 0) return 0;
    if (h >= 2 * WIPE_SOFT) return 8;
    h = wipe_soft ? h * 43 >> 8 : h >> 2;
    return min(h, 8);
}
s8 btl_wipe_dir(void) { return wipe_dir; }
COLD_OS u8 btl_wipe_state(s16 y)
{
    y += wipe_off;
    u8 seen = 0;
    if (!wipe_dir || !wipe_soft) return 1;
    for (u16 i = 0; i < nmon; i++)
        if (wipe_mask >> i & 1)
            for (u16 ty = 0; ty < mon[i].size; ty++) {
                u8 l = wipe_level(i, ty, y, wipe_dir);
                if (l == (wipe_entry ? 8 : 0)) l = wipe_level(i, ty, y + wipe_dir * 4, wipe_dir);
                seen |= l == (wipe_entry ? 8 : 0) ? 1 : l == (wipe_entry ? 0 : 8) ? 2 : 3;
            }
    return seen == 1 ? 0 : seen == 2 ? 2 : 1;
}
static bool wipe_vis(u8 i, u16 row)
{
    return wipe_horz || wipe_level(i, row - mon[i].y, wipe_y, wipe_dir) < 8;
}

static s16 wipe_edge(u16 row, s16 x, u8 ph)
{
    return x + (title_wave[(u8)(row * 40 + (ph & 0xe0))] * 7 >> 7);
}
static s16 wipe_hramp(void) { return wipe_entry ? WIPE_HRAMP : WIPE_HRAMP_X; }
static s16 wipe_hlead(s8 dir) { return wipe_entry ? 0 : dir < 0 ? -WIPE_HLEAD : dir > 0 ? WIPE_HLEAD : 0; }
static u8 wipe_hlevel(s16 c, s16 e, s8 dir)
{
    if (!dir) return wipe_entry ? 8 : 0;
    s16 h = (dir < 0) != wipe_entry ? c - e : e - c;
    s16 r = wipe_hramp();
    if (h <= -r) return 0;
    if (h >= r) return 8;
    return divu_hw((u16)(h + r) << 2, r) & ~1;
}
static void mon_extent(u8 i, u8 *w, u8 *h);
static void wipe_update_horz(void)
{
    s16 x;
    if (!btl_band_x(&x)) return;
    s16 d = x - wipe_x, ox = wipe_x;
    s8 odir = wipe_dir;
    u8 oph = wipe_ph;
    wipe_x = x;
    if (d && d >= -4 && d <= 4) wipe_dir = d;
    if (!wipe_dir) return;
    wipe_ph += 8;
    for (u16 i = 0; i < nmon; i++) {
        if (!(wipe_mask >> i & 1) || !(copy_mask >> i & 1)) continue;
        Mon *m = &mon[i];
        u16 n = m->size;
        bool fl = (m->flip ^ m->conf) & 1;
        u8 ew = n, eh = n;
        if (fl) mon_extent(i, &ew, &eh);
        u16 wd = ew;
        for (u16 ty = 0; ty < n; ty++) {
            s16 ea = wipe_edge(m->y + ty, ox + wipe_hlead(odir), oph), eb = wipe_edge(m->y + ty, x + wipe_hlead(wipe_dir), wipe_ph);
            s16 lo = odir ? (min(ea, eb) - wipe_hramp()) >> 3 : 0, hi = odir ? (max(ea, eb) + wipe_hramp()) >> 3 : 63;
            u8 lvs[16];
            s16 t0 = 99, t1 = -1;
            for (s16 sx = max(lo - m->x, 0); sx < (s16)wd && sx <= hi - m->x; sx++) {
                s16 c = (m->x + sx) * 8 + 4;
                u8 a = wipe_hlevel(c, ea, odir), b = wipe_hlevel(c, eb, wipe_dir);
                if (a == b) continue;
                s16 tx = fl ? wd - 1 - sx : sx;
                const u32 *tp = mon_tile(i, ty * n + tx);
                if (!(tp[0] | tp[1] | tp[2] | tp[3] | tp[4] | tp[5] | tp[6] | tp[7])) continue;
                if (tx < t0) t0 = tx;
                if (tx > t1) t1 = tx;
            }
            if (t1 < 0) continue;
            for (s16 tx = t0; tx <= t1; tx++) {
                s16 sx = fl ? wd - 1 - tx : tx;
                lvs[tx - t0] = wipe_hlevel((m->x + sx) * 8 + 4, eb, wipe_dir);
            }
            if (!(copy_inplace >> i & 1) && !(copy_rows_on[i] >> ty & 1)) {
                copy_rows_on[i] |= 1 << ty;
                copy_redraw |= 1 << i;
            }
            span_lv = lvs;
            copy_pc(i, ty * n + t0, ty * n + t1 + 1, 0);
            span_lv = NULL;
        }
        if (copy_redraw >> i & 1) draw_monster(i, TRUE);
        copy_redraw &= ~(1 << i);
    }
}

static bool wipe_col;
static void copies_set(u8 mask);
void btl_xfer_wipe(u8 m)
{
    s16 y;
    if (m >= nmon || !mon[m].alive || mon[m].hidden || wipe_mask || !btl_band_y(&y)) return;
    wipe_mask = 1 << m; wipe_entry = FALSE; wipe_dir = 0; wipe_y = 0x7fff; wipe_horz = FALSE;
    wipe_col = TRUE;
    wipe_off = (mon[m].y + mon[m].size) * 8 + WIPE_RAMP - y;
    copies_set(wipe_mask);
    draw_monster(m, TRUE);
}
BTL_HOT static void wipe_update(void)
{
    s16 y;
    if (wipe_mask && wipe_horz) { wipe_update_horz(); return; }
    if (!wipe_mask || !btl_band_y(&y)) return;
    if (wipe_soft && wipe_entry && wipe_y == 0x7fff) {
        s16 lo = 0x7fff, hi = -0x7fff;
        for (u16 i = 0; i < nmon; i++)
            if (wipe_mask >> i & 1) { lo = min(lo, mon[i].y * 8 - WIPE_SOFT); hi = max(hi, (mon[i].y + mon[i].size) * 8 + WIPE_SOFT); }
        wipe_off = wipe_soft == 2 ? max(hi - y, 0) : min(lo - y, 0);
    }
    if (wipe_col || wipe_soft) y += wipe_off;
    s16 d = y - wipe_y, oy = wipe_y;
    s8 odir = wipe_dir;
    wipe_y = y;
    if (d && d >= -4 && d <= 4) wipe_dir = d;
    if (!wipe_dir) return;
    for (u16 i = 0; i < nmon; i++) {
        if (!(wipe_mask >> i & 1)) continue;
        bool redraw = FALSE;
        for (u16 ty = 0; ty < mon[i].size; ty++) {
            u8 a = wipe_level(i, ty, oy, odir), b = wipe_level(i, ty, y, wipe_dir);
            if (a == b) continue;
            if ((a == 8) != (b == 8)) redraw = TRUE;
            if (copy_mask >> i & 1) {
                if (!(copy_inplace >> i & 1) && !(copy_rows_on[i] >> ty & 1)) {
                    copy_rows_on[i] |= 1 << ty;
                    copy_redraw |= 1 << i;
                }
                copy_rows(i, ty, ty + 1, b);
            }
        }
        if (redraw || (copy_redraw >> i & 1)) draw_monster(i, TRUE);
        copy_redraw &= ~(1 << i);
    }
}
static bool group_slide;
static u8 slide_lead[3], slide_grp(u8 m);
static s16 slide_off[3];
static void slide_tick(void);

__attribute__((noinline)) void btl_mon_priority(u8 m, bool high)
{
    if (m >= MAX_MON || MP(m) == high) return;
    mon_prio ^= 1 << m;
    if (m < nmon && (mon_shown >> m & 1)) draw_monster_cells(m, TRUE, mon[m].pal);
}
static u8 sink_m = 0xff;
static bool sink_rise, sink_hold;
static bool sink_lift;
static void sink_end(void);
static bool copy_pc(u8 i, u16 k0, u16 k1, u8 lv);
static s16 span_cut = 0x7fff;
void btl_mon_vis(u8 m, bool show)
{
    if (m >= nmon) return;

    if (!show && (btl_res.left & BTL_MASK(4 + m))
        && mon[m].alive && !mon[m].hidden) return;
    if (m == sink_m && sink_m != 0xff && !show) sink_end();
    if (m == sink_m && sink_rise && show) {
        sink_hold = FALSE; wipe_mask &= ~(1 << m);
        if (copy_mask >> m & 1) copy_rows(m, 0, mon[m].size, 0);
        draw_monster(m, TRUE);
        return;
    }
    if (show && group_slide) {
        slide_tick();
        if (slide_lead[slide_grp(m)] == m && slide_off[slide_grp(m)])
            for (u16 k = 0; k < nmon && k < 6; k++)
                if (k != m && (wipe_mask >> k & 1) && slide_grp(k) == slide_grp(m)) { wipe_mask &= ~(1 << k); draw_monster(k, TRUE); }
    }
    wipe_mask &= ~(1 << m);
    if (show && (copy_mask >> m & 1)) copy_rows(m, 0, mon[m].size, 0);
    draw_monster(m, show && mon[m].alive && !mon[m].hidden);
    if (wipe_col) { wipe_col = FALSE; copies_set(0); }
}
__attribute__((used)) s16 mon_ox[6];

static void mon_offsets_init(void)
{
    memset(btl_scroll_ram(), 0, BTL_SCROLL_SIZE);
    memset(mon_ox, 0, sizeof(mon_ox));
    mon_dx = 0;
}
void btl_mon_shift(s8 dx) { mon_dx += dx; }

const s8 bg_vwave_tab[14][32] = {
    { 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0 },
    { 0, 0, -1, -2, -2, -3, -3, -3, -3, -3, -3, -3, -2, -2, -1, 0, 0, 0, 1, 2, 2, 3, 3, 3, 3, 3, 3, 3, 2, 2, 1, 0 },
    { 0, -1, -2, -3, -4, -4, -5, -5, -5, -5, -5, -4, -4, -3, -2, -1, 0, 1, 2, 3, 4, 4, 5, 5, 5, 5, 5, 4, 4, 3, 2, 1 },
    { 0, -1, -3, -4, -5, -6, -7, -7, -7, -7, -7, -6, -5, -4, -3, -1, 0, 1, 3, 4, 5, 6, 7, 7, 7, 7, 7, 6, 5, 4, 3, 1 },
    { 0, -1, -3, -5, -7, -8, -9, -9, -9, -9, -9, -8, -7, -5, -3, -1, 0, 1, 3, 5, 7, 8, 9, 9, 9, 9, 9, 8, 7, 5, 3, 1 },
    { 0, -2, -4, -6, -8, -9, -11, -11, -11, -11, -11, -9, -8, -6, -4, -2, 0, 2, 4, 6, 8, 9, 11, 11, 11, 11, 11, 9, 8, 6, 4, 2 },
    { 0, -2, -5, -7, -9, -11, -12, -13, -13, -13, -12, -11, -9, -7, -5, -2, 0, 2, 5, 7, 9, 11, 12, 13, 13, 13, 12, 11, 9, 7, 5, 2 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 0, -2, -2, -2, -2, -2, -2, -2, -2, -2, -2, -2, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 0, 0 },
    { 0, 0, -2, -2, -4, -4, -4, -4, -4, -4, -4, -4, -4, -2, -2, 0, 0, 0, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, 4, 2, 2, 0 },
    { 0, 0, -2, -4, -4, -6, -6, -6, -6, -6, -6, -6, -4, -4, -2, 0, 0, 0, 2, 4, 4, 6, 6, 6, 6, 6, 6, 6, 4, 4, 2, 0 },
    { 0, 0, -2, -4, -6, -8, -8, -8, -8, -8, -8, -8, -6, -4, -2, 0, 0, 0, 2, 4, 6, 8, 8, 8, 8, 8, 8, 8, 6, 4, 2, 0 },
    { 0, -2, -4, -6, -8, -8, -10, -10, -10, -10, -10, -8, -8, -6, -4, -2, 0, 2, 4, 6, 8, 8, 10, 10, 10, 10, 10, 8, 8, 6, 4, 2 },
    { 0, -2, -4, -6, -8, -10, -12, -12, -12, -12, -12, -10, -8, -6, -4, -2, 0, 2, 4, 6, 8, 10, 12, 12, 12, 12, 12, 10, 8, 6, 4, 2 },
};
#define bg_wave_sin bg_vwave_tab[0]
static const s16 bg_wave_lines[32 + 152] = {
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0,
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0,
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0,
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0,
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0,
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1
};
#define aw_amp (BTL_CORE->wave_amp)
#define aw_ph (BTL_CORE->wave_ph)
static u16 bg_wave_sent = 0xff;
static const s16 bg_flat_lines[152];
void btl_bg_wave(u8 ha, u8 hph, u8 va, u8 vph)
{
    aw_amp[0] = ha; aw_amp[1] = ha == 0xff ? 0xff : va;
    aw_ph[0] = hph; aw_ph[1] = vph;
}
static const s16 bg_shift_lines[4][152] = { { [0 ... 151] = 2 }, { [0 ... 151] = 1 }, { [0 ... 151] = -1 },
                                            { [0 ... 151] = -2 } };
static s8 bg_shift_x;
static s8 bg_shift_y;
static s8 bg_cyc_v;
void btl_bg_scroll(s8 x, s8 y)
{
    bg_shift_x = clamp(x, -2, 2);
    bg_shift_y = y;
    hud_bgv(y + bg_cyc_v);
}
static void bg_flow(void)
{
#ifdef BBG_FLOW
    static u8 sent = 0xff;
    if (btl_bg != BBG_FLOW) { sent = 0xff; return; }
#if BTL_PLANE_FX
    if (btl_pb_on) return;
#endif
    u8 p = ((game_frame >> 3) & 3) ^ 3;
    if (p == sent) return;
    sent = p;
    for (u16 y = 0; y < 4; y++) pal_cur[BBG_FLOW_SLOT + y] = bbg_flow_seq[(p + y) & 3];
    pal_changed();
#endif
}
static void bg_cycle(void)
{
#ifdef BBG_CYCLE
    static u8 sent = 0xff;
    if (btl_bg != BBG_CYCLE) { sent = 0xff; if (bg_cyc_v) { bg_cyc_v = 0; hud_bgv(0); } return; }
#if BTL_PLANE_FX
    if (btl_pb_on) return;
#endif
    s8 v = (game_frame * 6) & 31;
    if (v != bg_cyc_v) { bg_cyc_v = v; hud_bgv(bg_shift_y + v); }
    u8 p = (game_frame >> 2) & 7;
    if (p == sent) return;
    sent = p;
    for (u16 k = 0; k < 8; k++) pal_cur[bbg_cycle_slot[k]] = bbg_cycle_seq[(k + p) & 7];
    pal_changed();
#endif
}
static u8 bg_aside;
static __attribute__((noinline, optimize("Os"))) bool bg_hide(void)
{
    bool want = hud_bands_flat()
#ifdef BBG_CYCLE
        && btl_bg != BBG_CYCLE
#endif
        ;
    if (!want && !bg_aside) return FALSE;
    if (want && (bg_aside == 1 || bg_aside == 2)) { if (bg_aside == 1) { bg_aside = 2; hud_bands_aside(TRUE); } return TRUE; }
    if (!want && bg_aside != 3) { hud_bands_aside(FALSE); bg_aside = 3; return FALSE; }
    for (u16 y = 0; y < BATTLE_BG_ROWS; y++)
        for (u16 s = 0; s < 2; s++) {
            u32 at = VDP_getPlaneAddress(BG_B, s ? 30 : 0, y), v = 0;
            u16 sr = vdp_lock();
            if (!want) { *(vu32 *)VDP_CTRL_PORT = VDP_READ_VRAM_ADDR(at); v = *(vu32 *)VDP_DATA_PORT; }
            *(vu32 *)VDP_CTRL_PORT = VDP_WRITE_VRAM_ADDR(at + 64);
            *(vu32 *)VDP_DATA_PORT = v;
            vdp_unlock(sr);
        }
    bg_aside = want ? 1 : 0;
    return want;
}
static __attribute__((noinline, optimize("Os"))) void bg_wave(void)
{
    bool aside = bg_hide();
#if BTL_PLANE_FX
    if (btl_pb_on) {
        hud_vwave(NULL, 0);
        bg_wave_sent = 0x1ff;
        return;
    }
#endif
    bool wavy = battle_bg_wavy[(btl_bg & 0x3f) >> 5] >> (btl_bg & 31) & 1;
    u8 va = aw_amp[1];
    if (va != 0xff && va) hud_vwave(bg_vwave_tab[va / 2 - 1], aw_ph[1]);
    else hud_vwave(wavy ? bg_wave_sin : NULL, (game_frame >> 2) & 31);
    if (wavy && (btl_bg == 46 || btl_bg == 55)) wavy = FALSE;
    u16 key;
    if (aside) key = 0x200;
    else if (bg_shift_x) key = 0xe2 + bg_shift_x;
    else if (aw_amp[0] != 0xff) key = aw_amp[0] & 0x0e ? 0x400 | aw_amp[0] << 5 | aw_ph[0] : 0xfe;
    else if (wavy) key = (game_frame >> 2) & 31;
    else if (bg_wave_sent != 0xff) key = 0xfe;
    else return;
    if (key == bg_wave_sent) return;
    bg_wave_sent = key;
    const s16 *l;
    u16 step = 152;
    if (key == 0x200) {
        for (u16 y = 0; y < 32; y++) BTL_CORE->wave_lines[y] = 256;
        l = BTL_CORE->wave_lines;
        step = 32;
    } else if (key & 0x400) {
        const s8 *v = bg_vwave_tab[aw_amp[0] / 2 - 1];
        for (u16 y = 0; y < 32; y++) BTL_CORE->wave_lines[y] = (aw_amp[0] & 1) && !(y & 1) ? 0 : -v[(aw_ph[0] + y) & 31];
        l = BTL_CORE->wave_lines;
        step = 32;
    } else l = key == 0xfe ? bg_flat_lines : key >= 0xe0 ? bg_shift_lines[key < 0xe2 ? key - 0xe0 : key - 0xe1]
                                                          : &bg_wave_lines[key];
    for (u16 y = 0; y < 152; y += step) VDP_setHorizontalScrollLine(BG_B, y, (s16 *)l, min(step, 152 - y), DMA_QUEUE);
}
static u16 slide_used[6][16];
static s16 slide_tx[6];
static bool group_slide;
static u8 mon_side(u8 i);
static u8 slide_lead[3];
static s16 slide_off[3];
static u8 slide_g[6];
static u8 slide_grp(u8 m) { return slide_g[m]; }
static void slide_tick(void)
{
    for (u16 k = 0; k < nmon && k < 6; k++) {
        s16 t = slide_off[slide_grp(k)] >> 3, c = slide_tx[k];
        if (t == c) continue;
        if ((t < 0 ? -t : t) <= (c < 0 ? -c : c)) {
            s16 d = t - c;
            t = c + (d > 2 ? 2 : d < -2 ? -2 : d);
        }
        mon[k].x = (mon[k].x + t - c) & 63;
        slide_tx[k] = t;
    }
}
void btl_mon_move(u8 m, s16 dx)
{
    if (m >= 6) return;
    if (group_slide) {
        u8 g = slide_grp(m);
        if (slide_lead[g] == m) slide_off[g] += dx;
        return;
    }
    mon_ox[m] += dx;
}
static u16 copy_top;
#define aura_cell (fx_tab.aura)
_Static_assert(AURA_CELLS == 64, "game.h FxTab");

static u8 sink_w, sink_h;
static s16 sink_dy;
static bool sink_cp;
static u16 sink_own;
static void sink_cut(u8 i, u16 r0, u16 r1)
{
    u16 n = mon[i].size;
    span_cut = sink_h * 8 - sink_dy;
    copy_pc(i, r0 * n, (r1 + 1) * n, 0);
    span_cut = 0x7fff;
}
void btl_mon_sink(u8 i, s16 dy)
{
    if (i >= nmon) return;
    bool gone = !(wipe_mask >> i & 1) && (mon[i].hidden || !(mon_shown >> i & 1));
    if (sink_m != i && (dy == 0 || !mon[i].alive || gone)) return;
    Mon *m = &mon[i];
    if (sink_m != i) {
        if (sink_m != 0xff || ((m->flip ^ m->conf) & 1) || aura_borrow) return;
        if (dy < 0) {
            if (wipe_entry && (wipe_mask >> i & 1)) return;
            flash_ready = FALSE;
            sink_m = i; sink_lift = TRUE; sink_dy = dy; return;
        }
        bool rise = wipe_entry && (wipe_mask >> i & 1);
        if (!rise && m->vflip) return;
        flash_ready = FALSE;
        mon_extent(i, &sink_w, &sink_h);
        if (rise) { draw_monster(i, FALSE); sink_hold = TRUE; }
        sink_rise = rise;
        sink_m = i;
        sink_dy = 0;
        if (rise) { sink_dy = dy; return; }
        {
            u16 vt = mon_gfx(i)->vtiles;
            sink_cp = mon_vram_end + vt <= T_BAR;
            if (sink_cp) {
                sink_own = m->tile;
                m->tile = spr_tile[i] = mon_vram_end;
                sink_cut(i, 0, m->size - 1);
            }
        }
    }
    if (sink_lift) {
        sink_dy = min(sink_dy + dy, 0);
        if (sink_dy == 0) { sink_end(); btl_mon_vis(i, mon[i].alive); }
        return;
    }
    s16 old_dy = sink_dy;
    sink_dy = max(sink_dy + dy, 0);
    if (sink_rise) {
        if (sink_dy == 0) { sink_end(); draw_monster(i, mon[i].alive); }
        return;
    }
    if (sink_cp) {
        s16 a = (sink_h * 8 - old_dy - 1) >> 3, b = (sink_h * 8 - sink_dy - 1) >> 3, hi = m->size - 1;
        if (a > b) { s16 t = a; a = b; b = t; }
        sink_cut(i, max(a, 0), min(b, hi));
    }
}
static void sink_end(void)
{
    if (sink_cp && sink_m != 0xff) mon[sink_m].tile = spr_tile[sink_m] = sink_own;
    sink_cp = FALSE;
    sink_m = 0xff;
    sink_rise = sink_hold = sink_lift = FALSE;
}
void btl_mon_sink_done(void)
{
    u8 i = sink_m;
    if (i == 0xff) return;
    sink_end();
    btl_mon_vis(i, mon[i].alive);
}
static void mon_extent(u8 i, u8 *w, u8 *h);
static void draw_monster_cells(u8 i, bool show, u8 pal)
{
    mon_shown = show ? mon_shown | 1 << i : mon_shown & ~(1 << i);
    mon_seen |= mon_shown;
    spr_pal[i] = pal; spr_tile[i] = mon[i].tile;
}
static void make_numerals(u32 *t, u16 x0, u16 n)
{
    static const u8 col[16] = { [0xc] = UI_SHADOW, [0xd] = UI_TEXT };
    for (const u8 *s0 = dmg_numerals + x0; n; n--, s0 += 8) {
        const u8 *s = s0;
        for (u16 y = 8; y; y--, s += 96 - 8) {
            u32 w = 0;
            for (u16 x = 8; x; x--) w = w << 4 | col[*s++ & 15];
            *t++ = w;
        }
    }
}
static u8 heal_pal = PAL0, ready_pal = PAL0;

static const u32 arrow_tiles[3][16] = {
    { 0x01111111, 0x12222222, 0x01222222, 0x00122222, 0x00019999, 0x00001991, 0x00000110, 0x00000000,
      0x11100000, 0x22210000, 0x22100000, 0x21000000, 0x10000000, 0x00000000, 0x00000000, 0x00000000 },
    { 0x01111111, 0x19999999, 0x01222222, 0x00122222, 0x00012222, 0x00001221, 0x00000110, 0x00000000,
      0x11100000, 0x99910000, 0x22100000, 0x21000000, 0x10000000, 0x00000000, 0x00000000, 0x00000000 },
    { 0x01111111, 0x12222222, 0x01999999, 0x00199999, 0x00012222, 0x00001221, 0x00000110, 0x00000000,
      0x11100000, 0x22210000, 0x99100000, 0x91000000, 0x10000000, 0x00000000, 0x00000000, 0x00000000 },
};
static u8 arrow_phase;

static u8 scroll_shown = 0xff;
static void scroll_tiles(u8 form)
{
    static const char *const up[2][6] = {
        { "   o   ", "  ooo  ", " oo#oo ", "oo###oo", "o#####o", "ooooooo" },
        { "   #   ", "  ###  ", " ##o## ", "##ooo##", "#ooooo#", "#######" } };
    u32 t[16] = { 0 };
    for (u16 r = 0; r < 12; r++) {
        const char *s = r < 6 ? up[form & 1][r] : up[form >> 1 & 1][11 - r];
        u32 w = 0;
        for (u16 x = 0; x < 7; x++)
            w |= (u32)(s[x] == 'o' ? UI_SHADOW : s[x] == '#' ? UI_TEXT : 0) << (28 - 4 * x);
        t[1 + r] = w;
    }
    VDP_loadTileData(t, T_SCROLL, 2, DMA_QUEUE_COPY);
    scroll_shown = form;
}
static void make_sprite_tiles(void)
{
    u8 *buf = BATTLE_SCRATCH;
    memset(buf, 0, 24 * 32);
    make_numerals((u32 *)buf, 16, 10);
    static const u8 hand_col[16] = { [0xc] = UI_SHADOW, [0xd] = UI_TEXT, [0xe] = UI_TEXT, [0xf] = UI_GREY };
    for (u16 y = 0; y < 12; y++)
        for (u16 x = 0; x < 16; x++) {
            u8 c = hand_col[menu_hand[y * 16 + x] & 15];
            if (!c) continue;
            u8 *p0 = &buf[(20 + (x >> 3) * 2 + ((y + 2) >> 3)) * 32 + ((y + 2) & 7) * 4 + ((x & 7) >> 1)];
            *p0 = (*p0 & ((x & 1) ? 0xf0 : 0x0f)) | (c << ((x & 1) ? 0 : 4));
        }
    VDP_loadTileData((const u32 *)buf, T_DIGIT, 24, DMA);
    VDP_loadTileData(char_shadow_tiles, T_SHADOW, 2, DMA);
    arrow_phase = 0xff;
    scroll_shown = 0xff;
    memset(icon_shown, 0xff, sizeof(icon_shown));
    memset(pst_loaded, 0xff, sizeof(pst_loaded));
    memset(pst_key, 0xff, sizeof(pst_key));
    vanish_shown = 0; memset(vanish_t, 0, sizeof(vanish_t));
    memset(sp_key, 0xff, sizeof(sp_key));
    heal_pal = PAL0;
    _Static_assert(UI_TEXT == 2 && UI_SHADOW == 1 && UI_HEAL == 8, "the healing digits: the text colour's bit moved");
    for (u32 *t = (u32 *)buf, *e = t + 10 * 8; t < e; t++) *t = (*t & 0x11111111) | (*t & 0x22222222) << 2;
    memset(buf + 10 * 32, 0, 10 * 32);
    VDP_loadTileData((const u32 *)buf, T_HEAL, 20, DMA);
    make_numerals((u32 *)buf, 0, 2);
    VDP_loadTileData((const u32 *)buf, T_MISS, 2, DMA);
}
static u8 gauge_drawn[MAX_PTY];
static bool gauge_tpl_ok;

static bool gauge_off;
#define GAUGE_TPL (BATTLE_SCRATCH + 1536)
static void draw_full_gauge(u8 *buf, u8 lit, u8 rim, u8 light, u8 mid)
{
    static const char *const shape[7] = {
        "      LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL      ",
        "     LLL                                LLL     ",
        "    LLM.ffffffffffffffffffffffffffffffff.MLL    ",
        "    LMM.FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF.MML    ",
        "    LLM.ffffffffffffffffffffffffffffffff.MLL    ",
        "     LLL                                LLL     ",
        "      LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL      " };
    memset(buf, 0, 6 * 32);
    for (u16 y = 0; y < 7; y++)
        for (u16 x = 0; x < 46; x++) {
            char k = shape[y][x];
            u8 c = k == 'L' ? light : k == 'M' ? mid : k == 'F' ? lit : k == 'f' ? rim : 0;
            if (c) buf[(x >> 3) * 32 + (y + 1) * 4 + ((x & 7) >> 1)] |= c << ((x & 1) ? 0 : 4);
        }
}
BTL_HOT static void update_gauges(void)
{
    u8 *buf = BATTLE_SCRATCH + 24 * 32;
    if (!gauge_tpl_ok) {
        draw_full_gauge(GAUGE_TPL, UI_TEXT, UI_GREY, UI_TEXT, UI_GREY);
        ready_pal = PAL0;
        draw_full_gauge(GAUGE_TPL + 6 * 32, UI_HEAL, UI_SHADOW, UI_TEXT, UI_GREY);
        gauge_tpl_ok = TRUE;
    }
    for (u16 i = 0; i < npty; i++) {
        bool morph = i == morph_who && (morph_time >> 8);
        bool ready = !morph && pty[i].ready;
        u16 fill = pty_alive(i) ? divu(mulu_hw(morph ? morph_time : pty[i].atb, 44), ATB_FULL) : 0;
        u8 key = fill | (ready ? 0x80 : 0);
        if (gauge_drawn[i] == key) continue;
        gauge_drawn[i] = key;
        u32 *d = (u32 *)(buf + i * 6 * 32);
        memcpy(d, GAUGE_TPL + (ready ? 6 * 32 : 0), 6 * 32);
        if (ready) goto send;
        s16 len = lut_gauge_len[fill];
        for (u16 t = 1; t <= 4; t++, len -= 8) {
            u32 mask = lut_gauge_mask[len >= 8 ? 8 : len <= 0 ? 0 : len];
            for (u16 y = 3; y <= 5; y++) d[t * 8 + y] &= mask;
        }
    send:
        VDP_loadTileData(d, T_GAUGE + i * 6, 6, DMA_QUEUE);
    }
}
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
    txt_draw_num(PANE_X + HP_RIGHT + 40, y, pch(i)->max_hp);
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
    return (ip[0] & 0x20) && ip[27] != 0x01;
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
static void add_num(s16 x, s16 y, u16 v, bool heal)
{
    for (u16 i = 0; i < MAX_NUMS; i++)
        if (!nums[i].t) { nums[i] = (typeof(nums[0])) { x, y, v, NUM_LIFE, heal }; return; }
}

static void mon_extent(u8 i, u8 *w, u8 *h)
{
    static u8 ext_gfx[MAX_MON] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff }, ext_w[MAX_MON], ext_h[MAX_MON];
    if (ext_gfx[i] == mon_gfxi[i] && ext_w[i]) { *w = ext_w[i]; *h = ext_h[i]; return; }
    Mon *m = &mon[i];
    const u8 *t = mon_ix(i);
    u8 ww = 0, hh = 0;
    for (u16 ty = 0; ty < m->size; ty++) {
        u8 rw = 0;
        for (u16 tx = 0; tx < m->size; tx++, t++)
            if (*t) rw = tx + 1;
        if (!rw) break;
        if (rw > ww) ww = rw;
        hh = ty + 1;
    }
    *w = ww ? ww : m->size;
    *h = hh ? hh : m->size;
    ext_gfx[i] = mon_gfxi[i]; ext_w[i] = *w; ext_h[i] = *h;
}
BTL_HOT static void mon_center(u8 i, s16 *x, s16 *y)
{
    Mon *m = &mon[i];
    const u8 *t = mon_ix(i);
    u8 x0 = 0xff, x1 = 0, y0 = 0xff, y1 = 0;
    for (u16 ty = 0; ty < m->size; ty++)
        for (u16 tx = 0; tx < m->size; tx++, t++)
            if (*t) {
                if (tx < x0) x0 = tx;
                if (tx > x1) x1 = tx;
                if (ty < y0) y0 = ty;
                y1 = ty;
            }
    if (x0 == 0xff) { x0 = y0 = 0; x1 = y1 = m->size - 1; }
    if (m->flip ^ m->conf) { u8 w, h; mon_extent(i, &w, &h); u8 f0 = w - 1 - x1; x1 = w - 1 - x0; x0 = f0; }
    *x = m->x * 8 + (x0 + x1 + 1) * 4;
    *y = m->y * 8 + (y0 + y1 + 1) * 4;
}
static u8 mon_side(u8 i)
{
    s16 x, y;
    mon_center(i, &x, &y);
    return x < 128 ? 1 : 2;
}
static bool in_side(const Action *a, u8 i)
{
    return btl_type != 2 || !a->by_party || a->target_party || a->target != 0xff || !a->side || mon_side(i) == a->side;
}
static u8 ff6_cmd(const Action *a)
{
    if (btl_sketch_source) return btl_ai_command(a->kind == ACT_FIGHT ? ATK_BATTLE : a->arg);
    if (a->kind == ACT_ITEM) return 0x01;
    if (a->kind == ACT_TOOLS) return 0x09;
    if (a->kind == ACT_THROW) return 0x08;
    if (a->kind == ACT_STEAL) return 0x05;
    if (a->kind == ACT_SKETCH) return CMD_SKETCH;
    if (a->kind == ACT_CAPTURE) return 0x06;
    if (a->kind == ACT_JUMP) return CMD_JUMP;
    if (a->kind == ACT_POSSESS) return 0x1c;
    if (a->kind == ACT_CMDATK) return a->arg;
    if (a->kind == ACT_LEAP) return 0x11;
    if (a->kind == ACT_MORPH) return 3;
    if (a->kind == ACT_REVERT) return 4;
    if (a->kind == ACT_RUNIC) return 0x0b;
    if (rage_act) return 0x10;
    if (swd_act) return 0x07;
    if (a->kind == ACT_SPELL) return SP_MAGITEK(a->arg) ? 0x1d : 0x02;
    return 0x00;
}
#define ENT_MON(m) (4 + (m))
static bool monster_first(u8 i) { return (mon[i].d->status & 0x02) && !mon[i].hidden; }
static bool mon_up(u8 i) { return mon[i].alive && !mon[i].hidden && !(btl_ent[ENT_MON(i)].st[0] & ST1_DEAD); }

static bool tgt_present(bool party, u8 k)
{
    const BtlEnt *b = &btl_ent[party ? k : ENT_MON(k)];
    if (party ? k >= npty || pty[k].gone || (!pch(k)->hp && !(b->st[0] & ST1_ZOMBIE))
              : k >= nmon || !mon[k].alive || mon[k].hidden) return FALSE;
    return !(b->st[0] & (party ? ST1_DEAD : ST1_DEAD | ST1_PETRIFY | ST1_ZOMBIE)) && !(b->st[3] & ST4_HIDE);
}
static bool act_raises(const Action *a)
{
    if (a->kind == ACT_ITEM) return item_prop[a->arg * 30 + 21] & (ST1_DEAD | ST1_PETRIFY | ST1_ZOMBIE);
    return (a->kind == ACT_SPELL || a->kind == ACT_ATTACK) && (magic_prop[a->arg][2] & 0x04);
}
static Action rand_target(Action a);
static u16 action_targets(const Action *a)
{
    u16 m = 0;
    bool keep = act_raises(a);
    if (a->target_party) {
        for (u16 i = 0; i < npty; i++)
            if (act_hits(a, i) && (tgt_present(TRUE, i) || (keep && !pty[i].gone))) m |= BTL_MASK(i);
    } else
        for (u16 i = 0; i < nmon; i++)
            if (act_hits(a, i) && in_side(a, i) &&
                (a->by_party ? (keep ? mon[i].alive && !mon[i].hidden : mon_up(i) && tgt_present(FALSE, i)) && !mon[i].untargetable
                             : mon[i].alive && !mon[i].hidden))
                m |= BTL_MASK(ENT_MON(i));
    return m;
}
static void cl_clear(u8 e);
static void check_retal(void);
static void terra_magic(u8 who);
static void sync_from_core(void)
{
    for (u16 i = 0; i < npty; i++) {
        Char *c = pch(i);
        if ((jumping >> i & 1) && (btl_ent[i].st[3] & ST4_HIDE) && !btl_ent[i].hp) {
            btl_ent[i].hp = 1;
            btl_ent[i].st[0] &= ~ST1_DEAD;
            jumping |= 0x10 << i;
        }
        c->hp = btl_ent[i].hp;
        c->mp = btl_ent[i].mp;
        const bool down = !c->hp && !pty_zombie(i);
        if (down || !btl_can_act(i)) { pty[i].atb = down ? 0 : pty[i].atb; pty[i].ready = pty[i].queued = FALSE; }
        if (down || (btl_ent[i].st[0] & ST1_PETRIFY) || (btl_ent[i].st[1] & ST2_SLEEP)) cl_clear(i);
    }
    bool turned = FALSE;
    for (u16 m = 0; m < nmon; m++) {
        mon[m].hp = btl_ent[ENT_MON(m)].hp;
        if (mon[m].alive && (btl_ent[ENT_MON(m)].st[0] & ST1_PETRIFY || btl_ent[ENT_MON(m)].st[1] & ST2_SLEEP)) cl_clear(ENT_MON(m));
        bool c = !!(btl_ent[ENT_MON(m)].st[1] & ST2_CONFUSE);
        if (c != mon[m].conf && mon[m].alive && !mon[m].hidden) { draw_monster(m, FALSE); turned = TRUE; }
        mon[m].conf = c;
    }
    if (turned) redraw_living();
}
void btl_char_step(u8 slot, s16 *dx, s16 *dy)
{
    for (u16 i = 0; i < npty; i++) if (pty[i].slot == slot) { *dx = pty[i].dx; *dy = pty[i].dy; return; }
    *dx = *dy = 0;
}
static bool anim_shown;
static void show_result_of(const BtlResult *r)
{
    for (u16 t = 0; t < BTL_N; t++) {
        bool party = t < 4;
        if (party ? t >= npty : t - 4 >= nmon) continue;
        if (party && (jumping >> t & 1) && (btl_ent[t].st[3] & ST4_HIDE)) continue;
        u16 tk = r->taken[t], hl = r->healed[t];
        s16 x, y;
        if (party) { x = pty[t].x + 4; y = pty[t].y + 8; } else mon_center(t - 4, &x, &y);
        if (r->miss & BTL_MASK(t)) add_num(x, y, NUM_MISS, FALSE);
        if (tk != BTL_NONE) { add_num(x, y, tk, FALSE); if (party && tk && !anim_shown) pty[t].hit = 16; }
        if (hl != BTL_NONE) add_num(x, y - (tk != BTL_NONE ? 12 : 0), hl, TRUE);
    }
    sync_from_core();
}
static bool desp_act;
static bool act_free;
static bool mon_short_mp(const Action *a)
{
    if (a->by_party || act_free) return FALSE;
    u8 id;
    if (a->kind == ACT_ATTACK && a->arg < ATK_BATTLE) id = a->arg;
    else if (a->kind == ACT_SPELL && a->arg != SP_SPECIAL) id = a->arg;
    else return FALSE;
    return btl_ent[ENT_MON(a->who)].mp < magic_prop[id][5];
}
static bool runic_takes(const Action *a)
{
    u8 id;
    if (a->kind == ACT_SPELL && a->arg != SP_SPECIAL && a->arg != 0xff && a->arg != 0xfe) id = a->arg;
    else if (a->kind == ACT_ATTACK && a->arg < ATK_BATTLE) id = a->arg;
    else return FALSE;
    return (magic_prop[id][3] & 0x08) && btl_runic_holders();
}
COLD_OS static void apply_action(void)
{
    Action *a = &act;
    u8 who = a->by_party ? a->who : ENT_MON(a->who), cmd, id;
    switch (a->kind) {
    case ACT_FIGHT: cmd = CMD_FIGHT; id = ATK_BATTLE; break;
    case ACT_STEAL: cmd = CMD_STEAL; id = 0; break;
    case ACT_SKETCH: cmd = CMD_SKETCH; id = 0; break;
    case ACT_CAPTURE: cmd = CMD_CAPTURE; id = ATK_BATTLE; break;
    case ACT_POSSESS: cmd = CMD_POSSESS; id = 0; break;
    case ACT_JUMP:
        cmd = CMD_JUMP; id = ATK_BATTLE;
        btl_jump_left = a->arg & 3;
        btl_jump_spear = (u8)(pch(a->who)->weapon - 0x1d) < 0x25 - 0x1d || (u8)(pch(a->who)->shield - 0x1d) < 0x25 - 0x1d;
        break;
    case ACT_MORPH: case ACT_REVERT:
    {
        bool was = btl_ent[who].st[3] & ST4_MORPH;
        btl_self_status(who, 27, a->kind == ACT_MORPH);
        bool now = btl_ent[who].st[3] & ST4_MORPH;
        if (was == now) return;
        if (!act_counter) pty[who].atb = ATB_FULL;
        if (now && morph_who == 0xff) {
            morph_who = who;
            morph_time = 0xffff;
            morph_rate = ((morph_counter ? divu_hw(0xffff, morph_counter) : 0xffff) >> 3) + 1;
        } else if (!(btl_ent[who].st[3] & ST4_MORPH)) {
            save_morph();
            if (menu_open && cur_actor == who && menu_state == MS_CMD)
                for (u16 k = 0; k < menu_n; k++) if (menu_kind[k] == ACT_REVERT) {
                    menu_kind[k] = ACT_MORPH;
                    if (morph_counter <= 15) menu_off |= 1 << k;
                    draw_menu();
                    break;
                }
        }
        return;
    }
    case ACT_RUNIC: btl_attack(who, CMD_RUNIC, 0, 0); return;
    case ACT_ITEM: cmd = CMD_ITEM; id = a->arg; break;
    case ACT_TOOLS: cmd = CMD_TOOLS; id = a->arg; break;
    case ACT_THROW: cmd = CMD_THROW; id = a->arg; break;
    case ACT_CMDATK: cmd = a->arg; id = cmd_atk(a->arg)->atk; break;
    case ACT_ATTACK: id = a->arg; cmd = swd_act ? CMD_BUSHIDO : id >= ATK_BATTLE ? CMD_FIGHT : CMD_MAGIC; break;
    default:
        if (a->arg == SP_SPECIAL) { cmd = CMD_FIGHT; id = ATK_SPECIAL; }
        else { id = a->arg; cmd = a->by_party && SP_MAGITEK(a->arg) ? CMD_MAGITEK :
                                  a->by_party && id >= ATK_FIRST_LORE && id < ATK_FIRST_LORE + 24 ? BATTLE_CMD_LORE : CMD_MAGIC; }
    }
    if (btl_sketch_source) cmd = btl_ai_command(id);
    if (rage_act) cmd = BATTLE_CMD_RAGE;
    u16 targets = action_targets(a);
    btl_back_mask = 0;
    if (!a->by_party && btl_type == 2)
        for (u16 i = 0; i < npty; i++)
            if ((targets & BTL_MASK(i)) && (mon_side(a->who) == 1) == PTY_RIGHT(i)) btl_back_mask |= BTL_MASK(i);
    if (a->by_party && btl_type == 3)
        for (u16 m = 0; m < nmon; m++) {
            s16 mx, my;
            mon_center(m, &mx, &my);
            bool m_right = (mon[m].flip ^ mon[m].conf) & 1, from_left = pty[a->who].x < mx;
            if ((targets & BTL_MASK(ENT_MON(m))) && from_left == m_right) btl_back_mask |= BTL_MASK(ENT_MON(m));
        }
    if (a->by_party && cmd == CMD_MAGIC && !desp_act && !btl_sketch_source) terra_magic(a->who);
    if (a->by_party && !a->target_party)
        for (u16 t = 0; t < nmon; t++)
            if (targets & BTL_MASK(ENT_MON(t))) {
                mon[t].retal_from = a->who;
                mon[t].retal_cmd = ff6_cmd(a);
                mon[t].retal_elem = cmd == CMD_ITEM ? 0 : cmd == CMD_TOOLS || cmd == CMD_THROW ? item_prop[id * 30 + 15] : magic_prop[id][1];
            }
    for (u16 t = 0; t < npty; t++)
        if (pty[t].ai_retal && (targets & BTL_MASK(t))) pty[t].retal_from = a->by_party ? a->who : 0x80 | a->who;
    btl_free_cast = act_free;
    btl_targetable = 0;
    for (u16 i = 0; i < npty; i++) if (tgt_present(TRUE, i)) btl_targetable |= BTL_MASK(i);
    for (u16 m = 0; m < nmon; m++) if (tgt_present(FALSE, m) && !mon[m].untargetable) btl_targetable |= BTL_MASK(ENT_MON(m));
    if (a->kind == ACT_SKETCH)
        for (u16 m = 0; m < nmon; m++) if (targets & BTL_MASK(ENT_MON(m))) btl_sketch_id = mon[m].d->id;
    btl_counter = act_counter && !((a->kind == ACT_FIGHT || a->kind == ACT_CAPTURE || a->kind == ACT_JUMP) && (a->arg & 0x80));
    btl_attack(who, cmd, id, targets);
    if (btl_weapon_own) {
        Action w = rand_target((Action) { a->by_party, a->who, ACT_ATTACK, btl_weapon_spell, FALSE, 0xff, 0 });
        if (!action_targets(&w)) { btl_weapon_spell = 0xff; btl_weapon_own = FALSE; }
    }
    btl_back_mask = 0;
}
#define offsetof(t, f) __builtin_offsetof(t, f)
extern u8 btl_zbe;
#define OFS(f) offsetof(BtlEnt, f)
const u32 dbg_case_layout[] __attribute__((used)) = {
    (u32)&btl_ent[0], sizeof(BtlEnt), (u32)&btl_res, (u32)&btl_zbe,
    offsetof(BtlResult, targets), offsetof(BtlResult, hit), offsetof(BtlResult, miss), offsetof(BtlResult, taken),
    offsetof(BtlResult, healed), offsetof(BtlResult, crit),
    OFS(present), OFS(aa1), OFS(level), OFS(speed), OFS(vigor), OFS(stamina), OFS(mag), OFS(evade), OFS(mevade),
    OFS(atk), OFS(atk) + 1, OFS(hit), OFS(hit) + 1, OFS(elem), OFS(elem) + 1, OFS(wflags), OFS(wflags) + 1,
    OFS(wspecial), OFS(wspecial) + 1, OFS(def), OFS(mdef), OFS(absorb), OFS(nul), OFS(weak), OFS(half),
    OFS(hp), OFS(mp), OFS(max_hp), OFS(max_mp), OFS(relic1), OFS(relic3), OFS(relic4), OFS(relic5),
    OFS(st), OFS(st) + 1, OFS(st) + 2, OFS(st) + 3, OFS(immune), OFS(immune) + 1, OFS(immune) + 2, OFS(immune) + 3,
    OFS(mflags), OFS(mstatus), OFS(set), OFS(set) + 1, OFS(set) + 2, OFS(set) + 3, OFS(clr), OFS(clr) + 1, OFS(clr) + 2,
    OFS(clr) + 3, OFS(prev_attacker), OFS(retal_flags),
};
#undef OFS
static bool mon_cant_escape(void)
{
    for (u16 i = 0; i < nmon; i++) if (mon[i].alive && !mon[i].hidden && (mon[i].d->status & 0x08)) return TRUE;
    return FALSE;
}
static bool anim_live;
static u16 attack_anim_id(const Action *a)
{
    if (a->kind == ACT_ATTACK) return a->arg;
    if (a->kind == ACT_SPELL && a->arg != SP_SPECIAL) return a->arg;
    if (a->kind == ACT_ITEM && a->arg < 0xe6) return item_prop[a->arg * 30 + 18] & 0x3f;
    return 0xffff;
}
static u8 ent_anim_bit(u8 e) { return e < 4 ? pty[e].slot : 4 + (e - 4); }
static void show_result_of(const BtlResult *r);
static __attribute__((noinline)) void show_reflect(const Action *a)
{
    if (!btl_refl.targets) return;
    u16 id = attack_anim_id(a), missed = 0;
    for (u16 t = 0; t < BTL_N; t++) if (btl_refl.miss & BTL_MASK(t)) missed |= 1 << ent_anim_bit(t);
    if (id != 0xffff)
        for (u16 r = 0; r < BTL_N; r++) {
            u8 t = btl_refl_to[r];
            if (t == 0xff) continue;
            anim_live = TRUE;
            btl_play_attack(id, r < 4 ? pty[r].slot : 0x84 + (r - 4), 1 << ent_anim_bit(t), missed, 0);
            anim_live = FALSE;
        }
    show_result_of(&btl_refl);
}
static void show_action(void)
{
    if (btl_res.no_mp) show_msg(0x28, 0, 0);
    if (btl_res.escape) {
        if (!mon_cant_escape()) item_escape = TRUE;
        else show_msg(btl_res.escape == 1 ? 9 : 10, 0, 0);
    }
    for (u16 k = 0; k < nmon; k++)
        if (btl_res.left & BTL_MASK(ENT_MON(k)) && mon[k].alive && !mon[k].hidden) {
            mon[k].hidden = TRUE;
            if (mon_shown >> k & 1) mon_leaving |= 1 << k;
            else draw_monster(k, FALSE);
        }
    if (act.kind == ACT_POSSESS && btl_res.hit) {
        possessed |= 1 << act.who;
        pty[act.who].gone = TRUE;
        char_left |= 1 << act.who;
        refresh_window();
    }
    if (btl_wpn.nix) {
        Char *c = pch(act.who);
        if (btl_wpn.nix == 1) c->weapon = 0xff; else c->shield = 0xff;
        btl_wpn.nix = 0;
        btl_core_reequip(act.who, c);
    }
    if (act.kind == ACT_STEAL || (act.by_party && btl_res.steal_msg)) {
        if (btl_res.steal_msg == 1) { add_item(btl_res.stolen); show_msg(3, btl_res.stolen, 0); }
        else show_msg(btl_res.steal_msg == 3 ? 1 : 2, 0, 0);
    }
    if (btl_res.msg != 0xff) show_msg(btl_res.msg, 0, 0);
    show_result_of(&btl_res);
    if (btl_res.scan) show_scan(btl_res.scan - 1);
}
static u8 rand_pty(void)
{
    u8 alive[MAX_PTY], n = 0;
    for (u16 i = 0; i < npty; i++) if (pty_alive(i) && !(jumping >> i & 1)) alive[n++] = i;
    return n ? alive[rnd(n)] : 0;
}
static u8 mon_index_by_id(u16 id)
{
    for (u16 i = 0; i < nmon; i++) if (mon[i].d->id == id) return i;
    return 0xff;
}

#define AI_ATTACK  0xf0
#define AI_TARGET  0xf1
#define AI_DLG     0xf3
#define AI_ENTRY   0xf5
#define AI_EVENT   0xf7
#define AI_SWITCH  0xf9
#define AI_MISC    0xfb
#define AI_COND    0xfc
#define AI_WAIT    0xfd
#define AI_END_IF  0xfe
#define AI_END     0xff
const u8 ai_cmd_size[16] = { 4, 2, 4, 3, 4, 4, 4, 2, 3, 4, 4, 3, 4, 1, 1, 1 };
static u8 battle_vars[0x24];

enum { ACT_DLG = 0x80, ACT_ENTRY, ACT_EVENT, ACT_END, ACT_STATUS,
       ACT_RANDOM,
       ACT_MON_SFX, ACT_MISC };
enum { FS_IDLE, FS_AWQ, FS_COUNT, FS_ACTQ };
#define CL_N 32
#define QN 16
typedef struct {
    Action cl[CL_N];
    u8 link[CL_N];
    u8 head[BTL_N], retal[BTL_N];
    u8 aw_dur[BTL_N];
    u16 aw_ctr[BTL_N];
    u8 st[BTL_N];
    u8 awq[QN], actq[QN], retq[QN];
    u8 awq_r, awq_w, actq_r, actq_w, retq_r, retq_w;
    u8 imm;
    u8 acting, retaling;
    bool counter;
} BtlFlow;
static u16 btl_turn;
static bool menus_shut;
static u8 desp_used;
_Static_assert(sizeof(BtlFlow) <= sizeof(((BtlCore *)0)->flow), "BtlFlow too big");
#define FL ((BtlFlow *)BTL_CORE->flow)
static u8 act_ent(const Action *a) { return a->by_party ? a->who : ENT_MON(a->who); }
static __attribute__((noinline)) void jump_up(u8 e);
static __attribute__((noinline)) void jump_land(const Action *a, Action *out);
static void flow_init(void)
{
    memset(FL, 0xff, sizeof(BtlFlow));
    memset(FL->aw_ctr, 0, sizeof(FL->aw_ctr));
    memset(FL->st, FS_IDLE, sizeof(FL->st));
    FL->awq_r = FL->awq_w = FL->actq_r = FL->actq_w = FL->retq_r = FL->retq_w = 0;
    FL->counter = FALSE;
    morph_who = 0xff;
    morph_time = 0;
    btl_turn = 0;
    desp_used = 0;
    jumping = 0;
}
static void q_push(u8 *q, u8 *w, u8 e) { q[*w & (QN - 1)] = e; (*w)++; }
static void aw_push(u8 e) { FL->st[e] = FS_AWQ; q_push(FL->awq, &FL->awq_w, e); }
static void act_push(u8 e) { FL->st[e] = FS_ACTQ; q_push(FL->actq, &FL->actq_w, e); }
static void cl_link(u8 *head, const Action *a)
{
    u8 k = CL_N - 1;
    while (k && FL->link[k] != 0xff) k--;
    FL->link[k] = k;
    FL->cl[k] = *a;
    if (*head == 0xff) { *head = k; return; }
    u8 y = *head;
    while (FL->link[y] != y) y = FL->link[y];
    FL->link[y] = k;
}
static u8 cl_take(u8 *head)
{
    u8 k = *head;
    if (k == 0xff) return k;
    *head = FL->link[k] == k ? 0xff : FL->link[k];
    FL->link[k] = 0xff;
    return k;
}
static void cl_add(const Action *a)
{
    u8 e = act_ent(a);
    if (FL->counter) {
        if (FL->retal[e] == 0xff) q_push(FL->retq, &FL->retq_w, e);
        cl_link(&FL->retal[e], a);
    } else cl_link(&FL->head[e], a);
}
static void cl_clear(u8 e)
{
    while (cl_take(&FL->head[e]) != 0xff) {}
    if (e < 4 && (jumping & (0x11 << e))) jump_ground(e);
    FL->st[e] = FS_IDLE;
    FL->aw_dur[e] = 0xff;
    if (FL->acting == e) FL->acting = 0xff;
}
static const u8 cmd_delay_tbl[32] = { 16, 16, 32, 0, 0, 16, 16, 16, 16, 16, 16, 16, 32, 16, 16, 16,
                                      16, 16, 16, 16, 16, 16, 224, 32, 16, 16, 32, 32, 16, 16, 0, 0 };
static u8 act_cmd(const Action *a)
{
    switch (a->kind) {
    case ACT_FIGHT: return 0x00;
    case ACT_ITEM: return 0x01;
    case ACT_TOOLS: return 0x09;
    case ACT_THROW: return 0x08;
    case ACT_STEAL: return 0x05;
    case ACT_SKETCH: return CMD_SKETCH;
    case ACT_CAPTURE: return 0x06;
    case ACT_JUMP: return CMD_JUMP;
    case ACT_POSSESS: return 0x1c;
    case ACT_ATTACK: return a->arg >= ATK_BATTLE ? 0x00 : 0x02;
    case ACT_SPELL: return a->by_party && SP_MAGITEK(a->arg) ? 0x1d : 0x02;
    case ACT_DANCE: return 0x13;
    case ACT_RAGE: return 0x10;
    case ACT_LEAP: return 0x11;
    case ACT_MORPH: return 3;
    case ACT_REVERT: return 4;
    case ACT_RUNIC: return 0x0b;
    case ACT_BLITZ: return 0x0a;
    case ACT_SWDTECH: return 0x07;
    case ACT_ROW: return 0x14;
    case ACT_DEF: return 0x15;
    case ACT_CMDATK: return a->arg;
    }
    return 0x1e;
}
#define SWD_CHARGE 32
static void cmd_delay(u8 e, const Action *a)
{
    u8 c = act_cmd(a);
    if (c >= 0x1e) return;
    u16 d = cmd_delay_tbl[c] + FL->aw_dur[e] + 1;
    if (a->kind == ACT_SWDTECH && !(a->arg & 0x70)) d += SWD_CHARGE * (a->arg & 7);
    FL->aw_dur[e] = (d > 0xff ? 0xff : d) - 1;
}
static void cl_add_cmd(const Action *a)
{
    if (!FL->counter) cmd_delay(act_ent(a), a);
    cl_add(a);
}
typedef u16 AITarget;
#define MON_BITS 0x3f00
static u8 ai_size(u8 op) { return op >= 0xf0 ? ai_cmd_size[op - 0xf0] : 1; }

static u8 attack_spell(u8 id)
{
    switch (id) {
    case 0xad: return SP_NET;
    case 0xb8: return SP_MEGA_VOLT;
    case 0xba: return SP_SNOWSTORM;
    case 0xef: return SP_SPECIAL;
    }
    return 0xff;
}
#define TG_MANUAL     0x01
#define TG_ONE_SIDE   0x02
#define TG_INIT       0x0c
#define TG_AUTO       0x10
#define TG_MULTI      0x20
#define TG_ENEMY      0x40
#define TG_FIGHT      0x41
#define TG_STEAL      0x43
static u16 rand_bit(u16 m)
{
    u8 n = 0;
    for (u16 b = m; b; b &= b - 1) n++;
    if (!n) return 0;
    u8 k = rnd(n);
    for (u16 b = 1; b; b <<= 1) if ((m & b) && !k--) return b;
    return 0;
}
u8 ff6_mask(u8 m)
{
    u8 out = 0, j = 0;
    for (u8 s = 0; s < 6; s++) if (form->slots >> s & 1) { if (m >> s & 1) out |= 1 << j; j++; }
    return out;
}
static u8 ff6_index(u8 slot) { return slot < 6 && (form->slots >> slot & 1) ? __builtin_popcount(form->slots & ((1 << slot) - 1)) : 0xff; }
static u8 mask_index(u16 m)
{
    for (u16 k = 0; k < BTL_N; k++) if (m & BTL_MASK(k)) return k;
    return 0xff;
}

COLD_OS static AITarget ai_target(u8 e, u8 code, bool valid)
{
    u16 chars = 0, mons = 0, dead = 0, refl = 0, self = BTL_MASK(e);
    for (u16 k = 0; k < npty; k++) {
        if (pty[k].gone) continue;
        if (!valid || tgt_present(TRUE, k)) chars |= BTL_MASK(k);
    }
    for (u16 k = 0; k < nmon; k++)
        if (!valid || (tgt_present(FALSE, k) && mon[k].hp && !mon[k].untargetable)) mons |= BTL_MASK(ENT_MON(k));
    for (u16 k = 0; k < BTL_N; k++) {
        if (!btl_ent[k].present) continue;
        if (btl_ent[k].st[0] & ST1_DEAD) dead |= BTL_MASK(k);
        if (btl_ent[k].st[2] & ST3_REFLECT) refl |= BTL_MASK(k);
    }
    if (code < 0x30) {
        for (u16 k = 0; k < npty; k++) if (pch(k)->actor == code) return chars & BTL_MASK(k);
        return 0;
    }
    if (code < 0x36) { u8 k = ff6_index(code - 0x30); return k < nmon ? mons & BTL_MASK(ENT_MON(k)) : 0; }
    switch (code) {
    case 0x36: return self;
    case 0x37: return mons & ~self;
    case 0x38: return mons;
    case 0x39: return rand_bit(mons & ~self);
    case 0x3a: return rand_bit(mons);
    case 0x3b: return dead & 0x0f;
    case 0x3c: return rand_bit(dead & 0x0f);
    case 0x3d: return dead & MON_BITS;
    case 0x3e: return rand_bit(dead & MON_BITS);
    case 0x3f: return refl & 0x0f;
    case 0x40: return rand_bit(refl & 0x0f);
    case 0x41: return refl & MON_BITS;
    case 0x42: return rand_bit(refl & MON_BITS);
    case 0x43: return chars;
    case 0x44: return rand_bit(chars);
    case 0x45: {
        u8 p = btl_ent[e].prev_attacker;
        return p == 0xff ? 0 : BTL_MASK(p & 0x7f);
    }
    case 0x46: return chars | mons;
    case 0x48: case 0x49: case 0x4a: case 0x4b:
        return code - 0x48 < npty && btl_ent[code - 0x48].present ? chars & BTL_MASK(code - 0x48) : 0;
    case 0x4c: {
        u16 m = (chars | mons) & ~self;
        return (rand8() & 1) ? m : rand_bit(m);
    }
    }
    return 0;
}
static u8 *ai_var(u8 e) { return e < 4 ? &pty[e].var : &mon[e - 4].var; }
static u8 battle_var(u8 e, u8 v) { return v < 0x24 ? battle_vars[v] : *ai_var(e); }

static bool ai_cond(u8 ent, const u8 *a, AITarget *t, bool *unresp)
{
    bool ch = ent < 4;
    u8 i = ch ? ent : ent - 4;
    BtlEnt *e = &btl_ent[ent];
    u16 alive_mons = 0, present_mons = 0;
    for (u16 k = 0; k < nmon; k++) {
        if (mon[k].alive && mon[k].hp && !mon[k].hidden) alive_mons |= 1 << k;
        present_mons |= 1 << k;
    }
    u8 tg = 0xff;
    switch (a[0]) {
    case 0x06: case 0x07: case 0x08: case 0x09: case 0x0e: case 0x0f: case 0x17: case 0x1a: {
        AITarget v = ai_target(ent, a[1], FALSE);
        if (!v) return a[0] == 0x09 || a[0] == 0x0e;
        tg = mask_index(v);
        *t = a[1] == 0x36 ? 0 : v;
        break;
    }
    }
    switch (a[0]) {
    case 0x01: case 0x02: case 0x03: {
        u8 who = a[0] == 1 ? e->retal_cmd_target : a[0] == 2 ? e->retal_attack_target : e->retal_item_target;
        u8 v = a[0] == 1 ? e->last_cmd : a[0] == 2 ? e->last_attack : e->last_item;
        if (a[0] == 2 && a[1] == 0x5d && v >= 0x5d && v <= 0x64) v = 0x5d;
        if (who == 0xff || (v != a[1] && v != a[2])) return FALSE;
        *t = BTL_MASK(who);
        return TRUE;
    }
    case 0x04:
        if (e->retal_elem_target == 0xff || !(e->last_elem & a[1])) return FALSE;
        *t = BTL_MASK(e->retal_elem_target);
        return TRUE;
    case 0x05: {
        u8 rf = ch ? pty[i].retal_from : mon[i].retal_from;
        if (rf == 0xff) return FALSE;
        *t = (rf & 0x80) ? BTL_MASK(ENT_MON(rf & 0x7f)) : BTL_MASK(rf);
        return TRUE;
    }
    case 0x06: return (u16)a[2] * 128 >= btl_ent[tg].hp;
    case 0x07: return a[2] >= btl_ent[tg].mp;
    case 0x08: case 0x09: {
        AITarget v = *t ? *t : BTL_MASK(tg);
        if (a[2] >= 0x10) {
            AITarget live = 0;
            for (u16 k = 0; k < BTL_N; k++) if (btl_ent[k].present && btl_alive(k)) live |= BTL_MASK(k);
            v &= live;
        }
        u16 bit = 1 << (a[2] & 0x0f);
        for (u16 k = 0; k < BTL_N; k++) {
            if (!(v & BTL_MASK(k))) continue;
            const u8 *st = btl_ent[k].st + (a[2] >= 0x10 ? 2 : 0);
            if (!((st[0] | st[1] << 8) & bit)) v &= ~BTL_MASK(k);
        }
        if (v) *t = rand_bit(v);
        return (v != 0) == (a[0] == 0x08);
    }
    case 0x0b: return (btl_mon_timer[ent] >> 1) >= (a[1] | a[2] << 8);
    case 0x0c: return !(battle_var(ent, a[1]) >= a[2]);
    case 0x0d: return battle_var(ent, a[1]) >= a[2];
    case 0x0e: return !(btl_ent[tg].level >= a[2]);
    case 0x0f: return btl_ent[tg].level >= a[2];
    case 0x10: {
        u16 ids[MAX_MON], n = 0;
        for (u16 k = 0; k < nmon; k++) {
            if (!(alive_mons >> k & 1)) continue;
            u16 j = 0;
            while (j < n && ids[j] != mon[k].d->id) j++;
            if (j == n) ids[n++] = mon[k].d->id;
        }
        return n <= 1;
    }
    case 0x11: case 0x12: {
        if (a[0] == 0x12) *unresp = FALSE;
        if (ch && !a[1]) return TRUE;
        u8 mask = a[1] ? ff6_mask(a[1]) : 1 << i;
        u8 have = a[0] == 0x11 ? alive_mons : present_mons ^ alive_mons;
        return (have & mask) == mask;
    }
    case 0x13: {
        u8 n = 0;
        if (!a[1]) { for (u16 k = 0; k < npty; k++) n += pty_hp(k); return n >= a[2]; }
        for (u16 k = 0; k < nmon; k++) n += alive_mons >> k & 1;
        return a[2] >= n;
    }
    case 0x14: return battle_var(ent, a[1]) >> a[2] & 1;
    case 0x15: return !(battle_var(ent, a[1]) >> a[2] & 1);
    case 0x16: return (btl_timer_counter() >> 1) >= (a[1] | a[2] << 8);
    case 0x17: return TRUE;
    case 0x18: return !(event_bits[0x5f] & 0x08);
    case 0x19: return !ch && ((1 << i) & ff6_mask(a[1]));
    case 0x1a: return btl_ent[tg].weak & a[2];
    case 0x1b: return form->id == (a[1] | a[2] << 8);
    case 0x1c: *unresp = FALSE; return TRUE;
    }
    return FALSE;
}
COLD_OS static __attribute__((noinline)) Action ai_action(u8 i, u8 kind, u8 arg, AITarget t, u8 tg)
{
    Action a = { FALSE, i, kind, arg, TRUE, 0, 0 };
    bool group = (tg & (TG_MULTI | TG_INIT)) != 0;
    if (!t) a.target = (tg & TG_INIT) || ((tg & TG_MULTI) && (rand8() & 1)) ? 0xff : rand_pty();
    else {
        if (!group) {
            t = rand_bit(t);
        }
        if ((t & MON_BITS) && !(t & 0x0f)) {
            a.target_party = FALSE;
            u8 n = 0;
            for (u16 b = t; b; b &= b - 1) n++;
            a.target = n == 1 ? mask_index(t) - 4 : 0xff;
            if (n > 1) a.side = (t & MON_BITS) >> 8;
        } else {
            u8 n = 0;
            for (u16 b = t & 0x0f; b; b &= b - 1) n++;
            a.target = n == 1 ? mask_index(t & 0x0f) : 0xff;
            if (n > 1) a.side = t & 0x0f;
        }
    }
    return a;
}
static void ai_attack(u8 i, u8 id, AITarget t)
{
    u8 kind = ACT_FIGHT, arg = 0;
    if (DBGV(battle_test_attack)) id = DBGV(battle_test_attack);
    if (id != 0xee) {
        u8 sp = attack_spell(id);
        kind = sp == 0xff ? ACT_ATTACK : ACT_SPELL;
        arg = sp == 0xff ? id : sp;
    }
    u8 tg = kind == ACT_SPELL ? SP_PROP(arg)[0] : kind == ACT_ATTACK ? magic_prop[id][0] : TG_FIGHT;
    Action a = ai_action(i, kind, arg, t, tg);
    cl_add_cmd(&a);
}
static void ai_misc(u8 i, const u8 *a)
{
    switch (a[0]) {
    case 0x00: btl_mon_timer[ENT_MON(i)] = 0; break;
    case 0x01: case 0x05: {
        AITarget v = ai_target(ENT_MON(i), a[1], FALSE);
        btl_invincible = a[0] == 1 ? btl_invincible | v : btl_invincible & ~v;
        break;
    }
    case 0x02: ai_ended = TRUE; break;
    case 0x04: btl_timer_reset(); break;
    case 0x06: case 0x07: {
        AITarget v = ai_target(ENT_MON(i), a[1], FALSE);
        for (u16 k = 0; k < nmon && k < MAX_MON; k++) if (v & BTL_MASK(ENT_MON(k))) mon[k].untargetable = a[0] == 0x07;
        break;
    }
    case 0x08: {
        AITarget v = ai_target(ENT_MON(i), a[1], FALSE);
        for (u16 k = 0; k < nmon; k++) if (v & BTL_MASK(ENT_MON(k))) mon[k].atb = ATB_FULL;
        break;
    }
    case 0x0b: case 0x0c:
        btl_self_status(ENT_MON(i), a[1], a[0] == 0x0b);
        sync_from_core();
        break;
    case 0x0d: btl_ent[ENT_MON(i)].st[3] |= ST4_HIDE; break;
    }
}
static void ai_change_var(u8 e, u8 var, u8 v)
{
    u8 cur = battle_var(e, var);
    if (!(v & 0x80)) cur = 0;
    v &= 0x7f;
    u8 val = (v & 0x40) ? cur - (v & 0x3f) : cur + (v & 0x3f);
    if (var < 0x24) battle_vars[var] = val; else *ai_var(e) = val;
}
static Action rand_target(Action a);
static void char_ai_action(u8 i, u8 kind, u8 arg, AITarget t, u8 tg)
{
    Action a;
    if (t) { a = ai_action(i, kind, arg, t, tg); a.by_party = TRUE; }
    else {
        a = rand_target((Action) { TRUE, i, kind, arg, FALSE, 0xff, 0 });
        if (a.kind == ACT_SPELL && sp_all(a.arg)) a.target = 0xff;
    }
    cl_add_cmd(&a);
}
static void char_attack(u8 i, u8 id, AITarget t)
{
    if (id == 0xee) char_ai_action(i, ACT_FIGHT, 0, t, TG_FIGHT);
    else char_ai_action(i, ACT_SPELL, spell_by_id(id), t, SP_PROP(spell_by_id(id))[0]);
}
static void recruit_gau(u8 i)
{
    event_bits[0x5f] |= 0x08;
    u8 c = pty[i].ch;
    char_flags[c] = (char_flags[c] & 0x20) | 0x40 | cur_party | pty[i].slot << 3;
}
COLD_OS static void ai_exec(u8 ent, bool retal)
{
    bool ch = ent < 4;
    u8 i = ch ? ent : ent - 4;
    Mon *m = &mon[ch ? 0 : i];
    Pty *p = &pty[ch ? i : 0];
    const u8 *s = ch ? p->ai : m->d->ai;
    u16 start = retal ? (ch ? p->ai_retal : m->d->ai_retal) : 0;
    if (ch && retal && !start) return;
    if (s[start] == AI_END) return;
    u16 *loopp = ch ? &p->ai_loop[retal] : &m->ai_loop[retal];
    u8 *cntp = ch ? &p->ai_cnt[retal] : &m->ai_cnt[retal];
    u16 pc = start, loop = *loopp;
    u8 want = *cntp, cnt = 0;
    AITarget t = 0;
    const u8 *est = btl_ent[ent].st;
    bool unresp = retal && ((est[1] & (ST2_SLEEP | ST2_CONFUSE | ST2_BERSERK)) || (est[2] & ST3_STOP) || (est[3] & ST4_FROZEN) ||
                            (ch && !pch(i)->hp && pty[i].retal_from == i));
    while (TRUE) {
        u8 op = s[pc];
        if (op < AI_COND && cnt == want) { want = 0xff; pc = loop; op = s[pc]; }
        const u8 *a = s + pc + 1;
        pc += ai_size(op);
        if (unresp && op < AI_COND) goto failed;
        if (op < 0xf0) { if (ch) char_attack(i, op, t); else ai_attack(i, op, t); continue; }
        switch (op) {
        case AI_ATTACK: {
            u8 id = a[rnd(3)];
            if (id != 0xfe) { if (ch) char_attack(i, id, t); else ai_attack(i, id, t); }
            continue;
        }
        case AI_TARGET: t = ai_target(ent, a[0], TRUE); continue;
        case 0xf4: {
            u8 c = a[rnd(3)];
            if (c == 0x00) { if (ch) char_attack(i, 0xee, t); else ai_attack(i, 0xee, t); }
            continue;
        }
        case 0xf6: {
            const u8 it[3] = { a[1], a[1], a[2] };
            u8 id = it[rnd(3)];
            if (id == 0xfe) continue;
            u8 kind = a[0] ? ACT_THROW : ACT_ITEM, tg = item_prop[id * 30 + 14];
            if (ch) {
                if (!t && !a[0]) t = BTL_MASK(ent);
                char_ai_action(i, kind, id, t, tg);
                continue;
            }
            Action act_i = ai_action(i, kind, id, t, tg);
            if (!t && !a[0]) { act_i.target_party = FALSE; act_i.target = i; }
            cl_add_cmd(&act_i);
            continue;
        }
        case 0xf8: ai_change_var(ent, a[0], a[1]); continue;
        case AI_DLG: cl_add(&(Action) { ch, i, ACT_DLG, a[0], FALSE, a[1], 0 }); continue;
        case AI_ENTRY:
            if (!ch) cl_add(&(Action) { FALSE, i, ACT_ENTRY, a[1] | a[0] << 3, FALSE,
                                        a[2] == 0xff ? 0xff : ff6_mask(a[2]), 0 });
            continue;
        case AI_EVENT: cl_add(&(Action) { ch, i, ACT_EVENT, a[0], FALSE, 0, 0 }); continue;
        case AI_SWITCH: {
            u8 *v = a[1] < 0x24 ? &battle_vars[a[1]] : ai_var(ent), b = 1 << a[2];
            *v = a[0] == 0 ? *v ^ b : a[0] == 1 ? *v | b : *v & ~b;
            continue;
        }
        case AI_MISC:
            if (!ch) { cl_add(&(Action) { FALSE, i, ACT_MISC, a[0], FALSE, a[1], 0 }); continue; }
            if (a[0] == 2 || a[0] == 9) cl_add(&(Action) { TRUE, i, ACT_END, a[0] == 9, FALSE, 0, 0 });
            else if (a[0] == 3) recruit_gau(i);
            continue;
        case AI_COND:
            if (ai_cond(ent, a, &t, &unresp)) continue;
        failed:
            t = 0;
            while (s[pc] < AI_END_IF) pc += ai_size(s[pc]);
            if (s[pc++] == AI_END) { cnt = 0xff; goto done; }
            cnt++;
            continue;
        case AI_WAIT: loop = pc; goto done;
        case AI_END_IF: case AI_END: cnt = 0xff; goto done;
        case 0xf2: continue;
        case 0xfa:
            if (a[0] == 9) cl_add(&(Action) { ch, i, ACT_MON_SFX, a[2], FALSE, a[1], 0 });
            continue;
        default: continue;
        }
    }
done:
    *loopp = loop;
    *cntp = cnt;
}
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
static DBG_CODE void first_target(bool party)
{
    target_party = party;
    target_sel = 0;
    if (party) { if (!pty_alive(cur_actor)) target_sel = 0; else target_sel = cur_actor; }
    else {
        s16 any = -1;
        for (u16 i = 0; i < nmon; i++) {
            if (!mon[i].alive || mon[i].hidden || mon[i].untargetable) continue;
            if (any < 0) any = i;
            if (mon[i].d->hp < 30000) { target_sel = i; return; }
        }
        if (any >= 0) target_sel = any;
    }
}
static u8 tgt_flags;
static bool target_all;
static bool mon_ok(u8 i) { return i < nmon && mon[i].alive && !mon[i].hidden && !mon[i].untargetable; }
static void mon_hand(u8 i, s16 *x, s16 *y)
{
    u8 w, h;
    mon_extent(i, &w, &h);
    *x = mon[i].hand_r ? (mon[i].x + w) * 8 - 8 : mon[i].x * 8 - 8;
    *y = mon[i].y * 8 + h * 4;
}
static s16 mon_rightmost(void)
{
    s16 best = -1, bx = 0;
    for (u16 i = 0; i < nmon; i++) {
        if (!mon_ok(i)) continue;
        u8 w, h;
        mon_extent(i, &w, &h);
        s16 r = mon[i].x + w;
        if (btl_type == 2 && mon_side(i) == 1) r += 256;
        else if (btl_type) r = -mon[i].x;
        if (best < 0 || r > bx) { best = i; bx = r; }
    }
    return best;
}
COLD_OS static s16 mon_near(u8 dir)
{
    s16 x0, y0, best = -1;
    u16 bd = 0xffff;
    mon_hand(target_sel, &x0, &y0);
    for (u16 i = 0; i < nmon; i++) {
        if (!mon_ok(i) || (btl_type == 2 && mon_side(i) != mon_side(target_sel))) continue;
        s16 x, y;
        mon_hand(i, &x, &y);
        s16 dx = (x >> 3) - (x0 >> 3), dy = (y >> 3) - (y0 >> 3);
        s16 along = dir == 0 ? -dy : dir == 1 ? dy : dir == 2 ? -dx : dx, across = dir < 2 ? dx : dy;
        if (along <= 0 || abs(across) > along) continue;
        u16 d = dx * dx + dy * dy;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}
static bool pty_ok(u8 i) { return i < npty && !pty[i].gone && !(jumping >> i & 1); }
COLD_OS static void target_init(u8 flags)
{
    tgt_flags = flags;
    target_all = FALSE;
    target_lock = flags & TG_ONE_SIDE;
    s16 m = mon_rightmost();
    target_party = !(flags & TG_ENEMY) || m < 0 || flags == TG_ONE_SIDE;
    target_sel = target_party ? cur_actor : m;
    if ((flags & TG_ENEMY) && m < 0 && flags != TG_ONE_SIDE && enemy_chars)
        for (u16 k = 0; k < npty; k++) if ((enemy_chars >> k & 1) && pty_alive(k)) { target_sel = k; break; }
    if (flags != TG_ONE_SIDE && (flags & TG_INIT)) target_all = TRUE;
}
static void target_take(void)
{
    pending.target_party = target_party;
    pending.target = target_all ? 0xff : target_sel;
    pending.side = target_all && !target_party && btl_type == 2 ? mon_side(target_sel) : 0;
}
static void cursor_at(bool party, u8 i, s16 *x, s16 *y)
{
    if (party) { *x = PTY_CUR_R(i) ? pty[i].x + 18 : pty[i].x - 18; *y = pty[i].y + 4; }
    else mon_hand(i, x, y);
}

COLD_OS static void target_move_groups(u8 dir)
{
    s16 to = target_party ? -1 : mon_near(dir), g, d = dir == 2 ? -1 : 1;
    bool party = target_party;
    g = !party ? (btl_type == 2 && mon_side(target_sel) == 1 ? 0 : 2) : btl_type == 3 && pty[target_sel].slot < 2 ? 3 : 1;
    while (to < 0 && (g += d) >= 0 && g < 4) {
        party = g & 1;
        if (target_lock && party != target_party) continue;
        if (party) {
            for (u16 i = 0; i < npty && to < 0; i++)
                if (pty_ok(i) && (btl_type == 3 && pty[i].slot < 2 ? 3 : 1) == g) to = i;
        } else {
            s16 bx = 0;
            for (u16 i = 0; i < nmon; i++) {
                if (!mon_ok(i) || (btl_type == 2 && mon_side(i) == 1 ? 0 : 2) != g) continue;
                u8 w, h;
                mon_extent(i, &w, &h);
                s16 r = d < 0 ? mon[i].x + w : -mon[i].x;
                if (to < 0 || r > bx) { to = i; bx = r; }
            }
        }
    }
    if (to < 0) return;
    target_party = party;
    target_sel = to;
    target_all = FALSE;
}
COLD_OS static void target_move(u8 dir)
{

    if (btl_type >= 2 && dir >= 2) { target_move_groups(dir); return; }
    s16 to = -1;
    bool party = target_party;
    if (party && dir < 2) {
        for (u16 k = 0; k < npty && to < 0; k++) {
            u16 i = (target_sel < npty ? target_sel : 0) + (dir ? k + 1 : npty - k - 1);
            if (i >= npty) i -= npty;
            if (pty_ok(i)) to = i;
        }
    } else if (party) {
        if (dir == (BACK ? 3 : 2) && !target_lock) { to = mon_rightmost(); if (to >= 0) party = FALSE; }
    } else {
        to = mon_near(dir);
        if (to < 0 && btl_type < 2 && dir == (BACK ? 2 : 3) && !target_lock)
            for (u16 i = 0; i < npty && to < 0; i++) if (pty_ok(i)) { to = i; party = TRUE; }
    }
    if (to < 0) return;
    target_party = party;
    target_sel = to;
    target_all = FALSE;
}
static bool item_target(u8 kind, u8 id);
static bool menu_update(u16 pressed);
static void pass_turn(bool back);
static bool can_run_now(void);

static u32 aps_sum;
static u16 aps_t;
static DBG_CODE bool ap_stalled(void)
{
    u32 sum = 0;
    for (u16 k = 0; k < nmon; k++) if (mon[k].alive && !mon[k].hidden) sum += mon[k].hp;
    if (sum < aps_sum || !aps_sum) aps_t = 0;
    else if (aps_t < 0xffff) aps_t++;
    aps_sum = sum;
    return aps_t > 600;
}
static u16 aph_t[MAX_PTY], aph_hp[MAX_PTY];
static bool aph_busy(u16 k)
{
    return aph_t[k] && (u16)(game_frame - aph_t[k]) < 600 && btl_ent[k].hp == aph_hp[k];
}
static s8 aph_mark(s8 r)
{
    if (r > 0 && pending.target_party && pending.target < MAX_PTY) {
        aph_t[pending.target] = game_frame | 1;
        aph_hp[pending.target] = btl_ent[pending.target].hp;
    }
    return r;
}
static u8 held(u8 id)
{
    for (u16 k = 0; k < 256; k++)
        if (items[k] == id && item_qty[k] && (id >= 0xa3 && id <= 0xaa ? TRUE : item_usable(k))) return k;
    return 0xff;
}
static bool mon_confused(u8 k) { return (btl_ent[ENT_MON(k)].st[1] & ST2_CONFUSE) != 0; }
static s8 spell_score(u8 sp, u8 k)
{
    u8 e = sp_element(sp);
    const MonsterDef *d = mon[k].d;
    if (e & (d->absorb | d->nul)) return -1;
    return (e & d->weak) ? 2 : 1;
}
static u16 est_def(u32 d, u8 def) { d = d * (255 - def) / 256 + 1; return d > 9999 ? 9999 : d; }
static DBG_CODE u16 est_fight(u8 i, u8 k)
{
    const BtlEnt *e = &btl_ent[i];
    u32 p = e->atk[0] ? e->atk[0] : e->atk[1], s = p + e->vigor * 2;
    u32 d = (u32)(u16)(s * e->level) * e->level >> 8;
    d = ((p * 2 + d) >> 1) + d;
    if (e->aa1 & 0x20) d >>= 1;
    return est_def(d, btl_ent[ENT_MON(k)].def);
}
static DBG_CODE u8 ap_attack_spell(u8 i, u8 k, u16 *est)
{
    u8 list[54], n = spells_known(pch(i), list), best = 0xff, keep = 0;
    for (u16 j = 0; j < n; j++)
        if (sp_heal(list[j]) && (!keep || sp_mp(list[j]) < keep)) keep = sp_mp(list[j]);
    const BtlEnt *e = &btl_ent[i];
    *est = 0;
    for (u16 j = 0; j < n; j++) {
        u8 sp = list[j];
        if (sp >= 0x18 || sp_heal(sp) || !sp_power(sp) || spell_off(i, sp)) continue;
        if (sp == 0x0c || sp == 0x0d || sp == 0x10 || sp == 0x11 || sp == 0x12 || sp == 0x15 || sp == 0x17) continue;
        if (keep && pch(i)->mp < sp_mp(sp) + keep) continue;
        s8 sc = spell_score(sp, k);
        if (sc < 0) continue;
        u32 d = sp_power(sp) * 4 + ((u32)e->mag * sp_power(sp) * e->level >> 5);
        u16 v = est_def(d * sc, btl_ent[ENT_MON(k)].mdef);
        if (v > *est) *est = v, best = sp;
    }
    return best;
}
static DBG_CODE bool ap_flee(void)
{
    u16 down = 0, n = 0;
    u32 hp = 0, max = 0;
    for (u16 k = 0; k < npty; k++) {
        if (pty[k].gone) continue;
        n++;
        if (!pty_hp(k)) { down++; continue; }
        hp += btl_ent[k].hp;
        max += btl_ent[k].max_hp;
    }
    if (!n) return FALSE;
    if (down * 2 >= n && (held(0xf0) == 0xff || down == n - 1)) return TRUE;
    return hp * 4 < max && held(0xe8) == 0xff && held(0xe9) == 0xff && held(0xea) == 0xff;
}

#define PLAN_N 24
volatile u8 dbg_plan[1 + 4 * PLAN_N] DBG_RAM;
volatile u16 dbg_form_id DBG_RAM;
static u8 plan_i[NUM_CHARS];
enum { PL_FIGHT = 1, PL_MAGIC, PL_ITEM, PL_TOOLS, PL_STEAL, PL_BLITZ, PL_MAGITEK, PL_DEF, PL_SKIP, PL_DANCE, PL_AUTO,
       PL_UNEQUIP, PL_HEALTH, PL_SWDTECH, PL_RUNIC, PL_LORE, PL_SKETCH, PL_MORPH, PL_RAGE, PL_LEAP, PL_MUG, PL_THROW };
static DBG_CODE bool plan_has(u8 i)
{
    if (DBGV(battle_autoplay) < 2 || DBGV(battle_autoplay) > 3) return FALSE;
    u8 c = pch(i) - chars;
    for (u16 j = 0; j < PLAN_N && DBGV(dbg_plan[1 + 4 * j]) != 0xff; j++)
        if (DBGV(dbg_plan[1 + 4 * j]) == c || DBGV(dbg_plan[1 + 4 * j]) == 0xfe) return TRUE;
    return FALSE;
}
static DBG_CODE const volatile u8 *plan_step(u8 c)
{
    const volatile u8 *p = dbg_plan + 1;
    u16 n = 0, at = 0;
    for (u16 w = 0; w < 2 && !n; w++)
        for (u16 j = 0; j < PLAN_N && p[4 * j] != 0xff; j++)
            if (p[4 * j] == (w ? 0xfe : c)) { if (n <= plan_i[c]) at = j; n++; }
    return n ? p + 4 * at : NULL;
}
static bool menu_ready(u8 i);
COLD_OS static DBG_CODE s8 plan_choose(void)
{
    if (DBGV(battle_autoplay) < 2 || DBGV(battle_autoplay) > 3) return 0;
    u8 i = cur_actor, c = pch(i) - chars;
    const volatile u8 *s = plan_step(c);
    if (!s) return 0;
    u8 cmd = s[1], arg = s[2], t = s[3];
    if (cmd == PL_SKIP) {
        bool other = FALSE;
        for (u16 k = 0; k < npty && !other; k++) {
            if (k == i || !menu_ready(k)) continue;
            const volatile u8 *o = plan_step(pch(k) - chars);
            if (!o || o[1] != PL_SKIP) other = TRUE;
        }
        if (!other) return -3;
        if (plan_i[c] < 255) plan_i[c]++;
        return -2;
    }
    if (cmd == PL_AUTO) { if (plan_i[c] < 255) plan_i[c]++; return 0; }
    Action a = { TRUE, i, ACT_FIGHT, 0, FALSE, 0, 0 };
    switch (cmd) {
    case PL_FIGHT: case PL_STEAL: a.kind = cmd == PL_STEAL ? ACT_STEAL : !magitek(i) && dragoon_boots(pch(i)) ? ACT_JUMP : ACT_FIGHT; break;
    case PL_MAGIC: case PL_MAGITEK: a.kind = ACT_SPELL; a.arg = spell_by_id(arg); if (a.arg == 0xff) return 0; break;
    case PL_ITEM: case PL_TOOLS:
        a.kind = cmd == PL_ITEM ? ACT_ITEM : ACT_TOOLS; a.arg = arg;
        if (held(arg) == 0xff) return 0;
        break;
    case PL_BLITZ: a.kind = ACT_BLITZ; a.arg = blitz_known(pch(i)) >> arg & 1 ? arg : 0; a.target = 0xff; break;
    case PL_SWDTECH: a.kind = ACT_SWDTECH; a.arg = min(arg, max(1, swd_count(i)) - 1); break;
    case PL_DEF: a.kind = ACT_DEF; break;
    case PL_DANCE: a.kind = ACT_DANCE; a.arg = arg; break;
    case PL_RUNIC: a.kind = ACT_RUNIC; break;
    case PL_SKETCH: a.kind = ACT_SKETCH; break;
    case PL_MORPH: a.kind = ACT_MORPH; break;
    case PL_LEAP: a.kind = ACT_LEAP; break;
    case PL_MUG: a.kind = ACT_CAPTURE; break;
    case PL_RAGE: a.kind = ACT_RAGE; a.arg = arg; break;
    case PL_THROW: a.kind = ACT_THROW; a.arg = arg; if (held(arg) == 0xff) return 0; break;
    case PL_LORE: {
        u8 list[24], n = lores_known(list), k = 0;
        while (k < n && list[k] != arg) k++;
        if (k == n) return 0;
        a.kind = ACT_SPELL; a.arg = arg;
        break;
    }
    case PL_HEALTH: a.kind = ACT_CMDATK; a.arg = arg ? arg : 0x1a; if (!cmd_atk(a.arg)) return 0; break;
    case PL_UNEQUIP: {
        if (plan_i[c] < 255) plan_i[c]++;
        const Char *ch = pch(i);
        if (!((arg & 1 && ch->weapon != 0xff) || (arg & 2 && ch->shield != 0xff))) return plan_choose();
        pending = (Action) { TRUE, i, ACT_UNEQUIP, arg, FALSE, 0, 0 };
        return 1;
    }
    default: return 0;
    }
    bool on = a.kind == ACT_DEF && !magitek(i);
    for (u16 k = 0; k < menu_n; k++)
        if (!(menu_off >> k & 1) && menu_kind[k] == a.kind &&
            (a.kind != ACT_SPELL || menu_arg[k] == (cmd == PL_MAGITEK ? 0xff : cmd == PL_LORE ? SP_LORE_LIST : 0xfe)) &&
            (a.kind != ACT_CMDATK || menu_arg[k] == a.arg)) on = TRUE;
    if (!on) return 0;
    if (a.kind != ACT_BLITZ && a.kind != ACT_DEF && a.kind != ACT_DANCE) {
        if (t == 0xfe || t == 0xfd) { a.target_party = t == 0xfd; a.target = 0xff; }
        else if (t == 0xfc || ((t & 0x80) && t != 0xff)) {
            u8 low = 0xff;
            if (t != 0xfc && (t & 0x7f) < npty && pty_hp(t & 0x7f)) low = t & 0x7f;
            for (u16 k = 0; k < npty && low == 0xff; k++)
                if (pty_hp(k) && (low == 0xff || btl_ent[k].hp * (u32)btl_ent[low].max_hp < btl_ent[low].hp * (u32)btl_ent[k].max_hp)) low = k;
            a.target_party = TRUE; a.target = low == 0xff ? 0 : low;
        } else if (t < nmon && mon_ok(t) && mon[t].hp) a.target = t;
        else if (t < nmon && mon[t].alive && mon[t].hp) return -1;
        else {
            bool heal = (a.kind == ACT_SPELL && sp_heal(a.arg)) || a.kind == ACT_ITEM;
            first_target(heal);
            a.target_party = target_party; a.target = target_sel;
        }
    }
    if (a.kind == ACT_SPELL && !a.target_party)
        for (u16 k = 0; k < nmon; k++)
            if ((a.target == 0xff || a.target == k) && mon_ok(k) && mon[k].hp && spell_score(a.arg, k) < 0) return 0;
    if (plan_i[c] < 255) plan_i[c]++;
    pending = a;
    return 1;
}
COLD_OS static DBG_CODE s8 autoplay_human(void)
{
    u8 i = cur_actor;
    for (u16 k = 0; k < menu_n; k++)
        if (menu_kind[k] == ACT_DANCE && known_dances && !(menu_off >> k & 1) && !plan_has(i)) return 0;
    bool items_cmd = FALSE, tools_cmd = FALSE, magic_cmd = FALSE;
    for (u16 k = 0; k < menu_n; k++) {
        if (menu_off >> k & 1) continue;
        if (menu_kind[k] == ACT_ITEM) items_cmd = TRUE;
        if (menu_kind[k] == ACT_TOOLS) tools_cmd = TRUE;
        if (menu_kind[k] == ACT_SPELL && menu_arg[k] == 0xfe) magic_cmd = TRUE;
    }
    if (!can_run_now() && plan_has(i) && plan_step(pch(i) - chars)[1] != PL_RUNIC) {
        s8 pl = aph_mark(plan_choose());
        if (pl) return pl;
    }
    for (u16 k = 0; k < npty && items_cmd; k++)
        if (!pty[k].gone && !pch(k)->hp && held(0xf0) != 0xff && !aph_busy(k)) {
            pending = (Action) { TRUE, i, ACT_ITEM, 0xf0, TRUE, k, 0 };
            return aph_mark(1);
        }
    for (u16 k = 0; k < npty && items_cmd; k++)
        if (pty_hp(k) && (btl_ent[k].st[0] & ST1_PETRIFY) && !aph_busy(k))
            for (u16 j = 0; j < 2; j++)
                if (held(0xf4 + j) != 0xff) { pending = (Action) { TRUE, i, ACT_ITEM, 0xf4 + j, TRUE, k, 0 }; return aph_mark(1); }
    for (u16 k = 0; k < npty && items_cmd; k++)
        if (pty_hp(k) && !aph_busy(k)) {
            u8 it = (btl_ent[k].st[0] & ST1_POISON) && held(0xf2) != 0xff ? 0xf2
                  : (btl_ent[k].st[0] & ST1_BLIND) && held(0xf3) != 0xff ? 0xf3 : 0;
            if (it) { pending = (Action) { TRUE, i, ACT_ITEM, it, TRUE, k, 0 }; return aph_mark(1); }
        }
    u8 low = 0xff;
    for (u16 k = 0; k < npty; k++)
        if (pty_hp(k) && btl_ent[k].hp * 3 < btl_ent[k].max_hp && !aph_busy(k) &&
            (low == 0xff || btl_ent[k].hp * (u32)btl_ent[low].max_hp < btl_ent[low].hp * (u32)btl_ent[k].max_hp)) low = k;
    if (low != 0xff && magitek(i) && !plan_has(i)) return 0;
    if (low != 0xff) {
        if (magic_cmd) {
            u8 list[54], n = spells_known(pch(i), list);
            for (u16 j = 0; j < n; j++)
                if (sp_heal(list[j]) && !spell_off(i, list[j])) {
                    pending = (Action) { TRUE, i, ACT_SPELL, list[j], TRUE, low, 0 };
                    return aph_mark(1);
                }
        }
        u16 need = btl_ent[low].max_hp - btl_ent[low].hp;
        static const u8 heal[3] = { 0xe8, 0xe9, 0xea };
        static const u16 amt[3] = { 50, 300, 9999 };
        for (u16 j = 0; j < 3 && items_cmd; j++)
            if ((need <= amt[j] || j == 2) && held(heal[j]) != 0xff) {
                pending = (Action) { TRUE, i, ACT_ITEM, heal[j], TRUE, low, 0 };
                return aph_mark(1);
            }
        for (u16 j = 0; j < 3 && items_cmd; j++)
            if (held(heal[j]) != 0xff) { pending = (Action) { TRUE, i, ACT_ITEM, heal[j], TRUE, low, 0 }; return aph_mark(1); }
    }
    s8 pl = aph_mark(plan_choose());
    if (pl) return pl;
    u8 nm = 0, weak = 0xff, big = 0xff, unconf = 0, fallen = 0;
    u16 other_max = 0;
    for (u16 k = 0; k < nmon; k++) {
        if (!mon_ok(k) || !mon[k].hp || mon[k].d->hp >= 30000) { if (k < form->n && !mon[k].alive) fallen++; continue; }
        nm++;
        if (!mon_confused(k)) { unconf++; if (weak == 0xff || mon[k].hp < mon[weak].hp) weak = k; }
        if (big == 0xff || mon[k].d->hp > mon[big].d->hp) big = k;
    }
    if (!nm) return 0;
    for (u16 k = 0; k < nmon; k++)
        if (k != big && mon_ok(k) && mon[k].hp && mon[k].d->hp < 30000) other_max = max(other_max, mon[k].d->hp);
    u8 tgt = weak;
    if (big != 0xff && !mon_confused(big) && mon[big].d->hp >= 3 * other_max && fallen) tgt = big;
    if (magitek(i)) {
        if (tgt == 0xff) return -1;
        bool bio = nm >= 3 && pch(i)->actor == 0;
        for (u16 k = 0; k < nmon; k++) if (mon_ok(k) && mon[k].hp && spell_score(SP_BIO_BLAST, k) < 0) bio = FALSE;
        u8 b = SP_BOLT_BEAM;
        static const u8 beams[3] = { SP_BOLT_BEAM, SP_FIRE_BEAM, SP_ICE_BEAM };
        for (u16 j = 0; j < 3; j++) if (spell_score(beams[j], tgt) > spell_score(b, tgt)) b = beams[j];
        pending = bio ? (Action) { TRUE, i, ACT_SPELL, SP_BIO_BLAST, FALSE, 0xff, 0 } : (Action) { TRUE, i, ACT_SPELL, b, FALSE, tgt, 0 };
        return 1;
    }
    {
        u8 fin = 0xff, fin_sp = 0xff, fin_mp = 0xff;
        for (u16 k = 0; k < nmon; k++) {
            if (!mon_ok(k) || !mon[k].hp || mon[k].d->hp >= 30000 || mon_confused(k)) continue;
            if ((u32)est_fight(i, k) * 224 / 256 >= mon[k].hp) { fin = k; fin_sp = 0xff; fin_mp = 0; break; }
            if (!magic_cmd) continue;
            u8 list[54], n = spells_known(pch(i), list);
            for (u16 j = 0; j < n; j++) {
                u8 sp = list[j];
                if (sp >= 0x18 || sp_heal(sp) || !sp_power(sp) || spell_off(i, sp) || sp_mp(sp) >= fin_mp) continue;
                if (sp == 0x0c || sp == 0x0d || sp == 0x10 || sp == 0x11 || sp == 0x12 || sp == 0x15 || sp == 0x17) continue;
                s8 sc = spell_score(sp, k);
                if (sc < 0) continue;
                u32 d = sp_power(sp) * 4 + ((u32)btl_ent[i].mag * sp_power(sp) * btl_ent[i].level >> 5);
                if ((u32)est_def(d * sc, btl_ent[ENT_MON(k)].mdef) * 224 / 256 >= mon[k].hp) fin = k, fin_sp = sp, fin_mp = sp_mp(sp);
            }
        }
        if (fin != 0xff) {
            pending = fin_sp == 0xff ? (Action) { TRUE, i, ACT_FIGHT, 0, FALSE, fin, 0 } : (Action) { TRUE, i, ACT_SPELL, fin_sp, FALSE, fin, 0 };
            return 1;
        }
    }
    if (tools_cmd) {
        if (big != 0xff && !mon_confused(big) && mon[big].d->hp >= 150 && held(0xa3) != 0xff) {
            item_target(ACT_TOOLS, 0xa3); target_take(); return 1;
        }
        if (nm >= 2 && unconf == nm) {
            u8 t = held(0xaa) != 0xff ? 0xaa : 0xff;
            if (held(0xa4) != 0xff && tgt != 0xff && (mon[tgt].d->weak & 0x08)) t = 0xa4;
            for (u16 id = 0xa3; id <= 0xaa && t == 0xff; id++) if (held(id) != 0xff && id != 0xa3) t = id;
            if (t != 0xff) { item_target(ACT_TOOLS, t); target_take(); return 1; }
        }
    }
    if (tgt == 0xff && magic_cmd) {
        u8 low_m = 0xff;
        for (u16 k = 0; k < nmon; k++)
            if (mon_ok(k) && mon[k].hp && mon[k].d->hp < 30000 && (low_m == 0xff || mon[k].hp < mon[low_m].hp)) low_m = k;
        u16 est;
        u8 best = low_m == 0xff ? 0xff : ap_attack_spell(i, low_m, &est);
        if (best != 0xff) { pending = (Action) { TRUE, i, ACT_SPELL, best, FALSE, low_m, 0 }; return 1; }
    }
    if (tgt == 0xff) return -1;
    if (magic_cmd) {
        u16 est, fe = est_fight(i, tgt);
        u8 sp = ap_attack_spell(i, tgt, &est);
        if (sp != 0xff && est > fe && mon[tgt].hp > fe) {
            pending = (Action) { TRUE, i, ACT_SPELL, sp, FALSE, tgt, 0 };
            return 1;
        }
    }
    pending = (Action) { TRUE, i, ACT_FIGHT, 0, FALSE, tgt, 0 };
    return 1;
}
#define AP_PACE 5
#define AP_GIVEUP 40
static Action ap_goal;
static bool ap_drive;
static bool ap_running;
static u8 ap_actor, ap_tick, ap_moves;
static DBG_CODE bool ap_cmd_match(u8 k)
{
    if (menu_kind[k] != ap_goal.kind) return FALSE;
    if (ap_goal.kind == ACT_SPELL) return menu_arg[k] == (magitek(cur_actor) ? 0xff : 0xfe);
    if (ap_goal.kind == ACT_TOOLS || ap_goal.kind == ACT_DANCE) return menu_arg[k] == 0xff;
    return TRUE;
}
static DBG_CODE u8 ap_hands_left(void)
{
    const Char *c = pch(cur_actor);
    return (ap_goal.arg & 1 && c->weapon != 0xff ? 1 : 0) | (ap_goal.arg & 2 && c->shield != 0xff ? 2 : 0);
}
static DBG_CODE u16 ap_key(void)
{
    if (ap_goal.kind == ACT_UNEQUIP) {
        u8 left = ap_hands_left();
        if (menu_state == MS_CMD) {
            if (!left) return 0;
            for (u16 k = 0; k < menu_n; k++)
                if (menu_kind[k] == ACT_ITEM) return k == menu_sel ? BTN_CONFIRM : k > menu_sel ? BUTTON_DOWN : BUTTON_UP;
            return 0;
        }
        if (menu_state != MS_SUB || !menu_items) return 0;
        if (!left && !eq_held) return BUTTON_B;
        if (eq_win) {
            if (eq_held) return BUTTON_DOWN;
            u8 x = left & 1 ? 0 : 1;
            return eq_x[cur_actor] == x ? BTN_CONFIRM : x ? BUTTON_RIGHT : BUTTON_LEFT;
        }
        if (!eq_held) return BUTTON_UP;
        u16 k = 0;
        while (k < 255 && items[k] != 0xff && item_qty[k]) k++;
        u16 at = item_top + menu_sel;
        return k == at ? BTN_CONFIRM : k > at ? BUTTON_DOWN : BUTTON_UP;
    }
    if (ap_goal.kind == ACT_DEF || ap_goal.kind == ACT_ROW) {
        if (menu_state == MS_CMD) return ap_goal.kind == ACT_DEF ? BUTTON_RIGHT : BUTTON_LEFT;
        return menu_state == MS_SUB && menu_n == 1 && menu_kind[0] == ap_goal.kind ? BTN_CONFIRM : 0;
    }
    if (menu_state == MS_CMD) {
        s16 c = -1;
        for (u16 k = 0; k < menu_n && c < 0; k++) if (ap_cmd_match(k)) c = k;
        if (c < 0) return 0;
        if (c == menu_sel) return BTN_CONFIRM;
        s16 down = modu(c - menu_sel + menu_n, menu_n);
        return down * 2 <= menu_n ? BUTTON_DOWN : BUTTON_UP;
    }
    if (menu_state == MS_SUB && menu_items) {
        u8 k = held(ap_goal.arg);
        if (k == 0xff) return 0;
        u16 at = item_top + menu_sel;
        return k == at ? BTN_CONFIRM : k > at ? BUTTON_DOWN : BUTTON_UP;
    }
    if (menu_state == MS_SUB && menu_grid) {
        s16 j = -1;
        for (u16 k = 0; k < menu_n && j < 0; k++) if (menu_kind[k] == ap_goal.kind && menu_arg[k] == ap_goal.arg) j = k;
        if (j < 0) return 0;
        if ((j >> 1) != (menu_sel >> 1)) return (j >> 1) < (menu_sel >> 1) ? BUTTON_UP : BUTTON_DOWN;
        return j == menu_sel ? BTN_CONFIRM : j < menu_sel ? BUTTON_LEFT : BUTTON_RIGHT;
    }
    if (menu_state == MS_TARGET) {
        bool all = ap_goal.target == 0xff;
        if (target_party == ap_goal.target_party && (all ? target_all : !target_all && target_sel == ap_goal.target))
            return BTN_CONFIRM;
        if (!(tgt_flags & TG_MANUAL)) return 0;
        if (all) return (tgt_flags & TG_MULTI) && target_party == ap_goal.target_party ? BUTTON_Y : 0;
        if (ap_moves > AP_GIVEUP / 2) return 0;
        s16 x0, y0, x, y;
        cursor_at(target_party, target_sel, &x0, &y0);
        cursor_at(ap_goal.target_party, ap_goal.target, &x, &y);
        s16 dx = x - x0, dy = y - y0;
        if (!dx && !dy) return BUTTON_RIGHT;
        return abs(dx) >= abs(dy) ? (dx < 0 ? BUTTON_LEFT : BUTTON_RIGHT) : (dy < 0 ? BUTTON_UP : BUTTON_DOWN);
    }
    return 0;
}
static bool acting;
static bool wait_stops_time(void);
static DBG_CODE bool ap_press(void)
{
    if (cur_actor != ap_actor) { ap_drive = FALSE; return FALSE; }
    if (acting && wait_stops_time()) return FALSE;
    if (++ap_tick < AP_PACE) return FALSE;
    ap_tick = 0;
    u16 b = ++ap_moves > AP_GIVEUP ? 0 : ap_key();
    if (ap_goal.kind == ACT_UNEQUIP && (!b || (menu_state == MS_CMD && !ap_hands_left()))) {
        ap_drive = FALSE;
        return FALSE;
    }
    if (!b) {
        ap_drive = FALSE;
        pending = ap_goal;
        sfx_menu(SFX_CONFIRM);
        return TRUE;
    }
    u8 ap = DBGV(battle_autoplay);
    battle_autoplay = 0;
    bool done = menu_update(b);
    battle_autoplay = ap;
    if (done) {
        ap_drive = FALSE;
        if (pending.kind != ap_goal.kind || pending.arg != ap_goal.arg) pending = ap_goal;
    }
    return done;
}
#define AP_RUN (BUTTON_Y | BUTTON_Z)
static bool can_run_now(void);
static DBG_CODE void ap_boots(void)
{
    if (pending.kind == ACT_FIGHT && !battle_test_act[cur_actor * 2] && !magitek(cur_actor) && dragoon_boots(pch(cur_actor)))
        pending.kind = ACT_JUMP;
}
COLD_OS static DBG_CODE bool autoplay_choose(void)
{
    u8 i = cur_actor;
    bool only_shell = TRUE;
    for (u16 k = 0; k < nmon; k++) if (mon[k].alive && !mon[k].hidden && mon[k].d->id != 256) only_shell = FALSE;
    if (only_shell && mon_index_by_id(256) != 0xff) { pty[i].ready = FALSE; pty[i].atb = 0; close_menu(); return FALSE; }
    bool live_mon = FALSE;
    for (u16 k = 0; k < nmon; k++) if (mon_up(k)) live_mon = TRUE;
    if (enemy_chars && !live_mon) {
        for (u16 k = 0; k < npty; k++)
            if ((enemy_chars >> k & 1) && pty_hp(k)) { pending = (Action) { TRUE, i, ACT_FIGHT, 0, TRUE, k, 0 }; return TRUE; }
    }
    if (gau_enemy && i != gau_pty) {
        pending = held(0xfe) != 0xff ? (Action) { TRUE, i, ACT_ITEM, 0xfe, TRUE, gau_pty, 0 }
                                     : (Action) { TRUE, i, ACT_FIGHT, 0, TRUE, gau_pty, 0 };
        return TRUE;
    }
    if (DBGV(battle_autoplay) == 3 && !DBGV(battle_test_tool)) {
        static u8 think;
        if (ap_running) return FALSE;
        if ((DBGV(dbg_plan[0]) & 1) && can_run_now() && !plan_has(i)) return FALSE;
        if (!think) think = AP_PACE;
        if (--think) return FALSE;
        s8 h = autoplay_human();
        if (h > 0) {
            ap_boots();
            ap_goal = pending; ap_drive = TRUE; ap_actor = i; ap_tick = ap_moves = 0;
            if (menu_state != MS_CMD) { menu_state = MS_CMD; draw_menu(); }
            return FALSE;
        }
        if (h == -2) { pass_turn(TRUE); return FALSE; }
        if (h == -3) { think = AP_PACE; return FALSE; }
        if (h < 0) { think = 30; return FALSE; }
    }
    if (DBGV(battle_autoplay) == 2 && !DBGV(battle_test_tool) && !DBGV(battle_test_spell)) {
        static u8 think2;
        if (!think2) think2 = 4 + ((game_frame * 37 + i * 11) & 7);
        if (--think2) return FALSE;
    }
    if (DBG && battle_test_act[i * 2]) {
        u8 kind = battle_test_act[i * 2] - 1, arg = battle_test_act[i * 2 + 1];
        if (kind == ACT_ITEM || kind == ACT_TOOLS || kind == ACT_THROW) { item_target(kind, arg); target_take(); return TRUE; }
        pending = (Action) { TRUE, i, kind, arg, FALSE, 0, 0 };
        first_target(kind == ACT_SPELL && sp_heal(arg));
        pending.target_party = target_party;
        pending.target = target_sel;
        if (act_raises(&pending)) for (u16 k = 0; k < npty; k++) if (!pty_hp(k) && !pty[k].gone) { pending.target = k; break; }
        return TRUE;
    }
    if (DBGV(battle_test_spell) && !magitek(i)) {
        u8 id = DBGV(battle_test_spell) - 1;
        if (id >= ATK_FIRST_BLITZ && id < ATK_FIRST_BLITZ + BLITZ_N) {
            pending = (Action) { TRUE, i, ACT_BLITZ, id - ATK_FIRST_BLITZ, FALSE, 0xff, 0 };
            return TRUE;
        }
        pending = (Action) { TRUE, i, ACT_SPELL, id, FALSE, 0, 0 };
        first_target(sp_heal(id));
        pending.target_party = target_party;
        pending.target = target_sel;
        return TRUE;
    }
    for (u16 k = 0; k < menu_n; k++)
        if (menu_kind[k] == ACT_ITEM && !(menu_off >> k & 1))
            for (u16 m = 0; m < npty; m++)
                if (pty_hp(m) && (btl_ent[m].st[0] & ST1_PETRIFY))
                    for (u16 j = 0; j < 2; j++)
                        if (held(0xf4 + j) != 0xff) { pending = (Action) { TRUE, i, ACT_ITEM, 0xf4 + j, TRUE, m, 0 }; return TRUE; }
    for (u16 k = 0; k < menu_n; k++)
        if (menu_kind[k] == ACT_BLITZ && !(menu_off >> k & 1)) {
            pending = (Action) { TRUE, i, ACT_BLITZ, 0, FALSE, 0xff, 0 };
            return TRUE;
        }
    for (u16 k = 0; k < menu_n; k++)
        if (menu_kind[k] == ACT_DANCE && !(menu_off >> k & 1)) {
            u8 d = 0;
            while (!(known_dances >> d & 1)) d++;
            pending = (Action) { TRUE, i, ACT_DANCE, d, FALSE, 0xff, 0 };
            return TRUE;
        }
    if (DBGV(battle_autoplay) != 3 && !DBGV(battle_test_tool) && !DBGV(battle_test_throw) && !DBGV(battle_test_spell)) {
        s8 h = autoplay_human();
        if (h > 0) return TRUE;
        if (h < 0) return FALSE;
    }
    if (DBGV(battle_test_tool) == 0xfe) {
        for (u16 k = 0; k < menu_n; k++)
            if (menu_kind[k] == ACT_TOOLS) {
                u8 ap = DBGV(battle_autoplay);
                battle_autoplay = 0;
                menu_sel = k;
                menu_update(BTN_CONFIRM);
                battle_autoplay = ap;
                return FALSE;
            }
    } else if (DBGV(battle_test_tool) && !magitek(i)) {
        item_target(ACT_TOOLS, DBGV(battle_test_tool));
        target_take();
        return TRUE;
    }
    if (DBGV(battle_test_throw) == 0xfe) {
        for (u16 k = 0; k < menu_n; k++)
            if (menu_kind[k] == ACT_THROW) {
                u8 ap = DBGV(battle_autoplay);
                battle_autoplay = 0;
                menu_sel = k;
                menu_update(BTN_CONFIRM);
                battle_autoplay = ap;
                return FALSE;
            }
    } else if (DBGV(battle_test_throw) && !magitek(i)) {
        item_target(ACT_THROW, DBGV(battle_test_throw));
        target_take();
        return TRUE;
    }
    pending = (Action) { TRUE, i, ACT_FIGHT, 0, FALSE, 0, 0 };
    if (magitek(i)) {
        u8 low = 0xff;
        for (u16 k = 0; k < npty; k++) if (pty_hp(k) && pch(k)->hp * 5 < pch(k)->max_hp * 3) low = k;
        if (low != 0xff) { pending.kind = ACT_SPELL; pending.arg = SP_HEAL_FORCE; first_target(TRUE); target_sel = low; }
        else {
            pending.kind = ACT_SPELL;
            pending.arg = DBGV(battle_test_spell) ? DBGV(battle_test_spell) - 1 : SP_BOLT_BEAM;
            first_target(sp_heal(pending.arg));
        }
    } else first_target(FALSE);
    pending.target_party = target_party;
    pending.target = target_sel;
    return TRUE;
}
static bool target_begin(u8 flags)
{
    sfx_menu(SFX_CONFIRM);
    target_init(flags);
    if (flags & TG_AUTO) { target_take(); return TRUE; }
    menu_state = MS_TARGET;
    return FALSE;
}
static bool item_target(u8 kind, u8 id)
{
    pending = (Action) { TRUE, cur_actor, kind, id, FALSE, 0, 0 };
    return target_begin(item_prop[id * 30 + 14]);
}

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

static bool anim_live;
static bool dance_anim;
static bool blitz_anim;
static bool script_walk;
static bool acting;
static bool death_sweep;
u8 btl_fight_again;
static bool fight_go(void);
static bool fight_left;
static Action fight_more;
static bool desp_act;
static void desperation(void)
{
    if (!act.by_party || act.kind != ACT_FIGHT || act.target_party || (act.arg & 0x80)) return;
    const BtlEnt *e = &btl_ent[act.who];
    if ((btl_turn >> 8) < 3 || !(e->st[1] & ST2_NEAR_FATAL) || (e->st[1] & (ST2_CONFUSE | ST2_IMAGE)) ||
        (e->st[0] & (ST1_VANISH | ST1_ZOMBIE))) return;
    if (rand8() & 0x0f) return;
    u8 bit = 1 << act.who;
    if (desp_used & bit) return;
    desp_used |= bit;
    u8 actor = pch(act.who)->actor;
    if (actor != 12 && actor >= 11) return;
    act.kind = ACT_SPELL;
    act.arg = 0xf0 + (actor == 12 ? 11 : actor);
    desp_act = TRUE;
    fight_left = FALSE;
}
COLD_OS static void start_action(const Action *a)
{
    act = *a;
    acting = TRUE;
    desp_act = FALSE;
    phase = 0;
    phase_t = 0;
    if (!act.by_party && act.target_party && jumping) {
        bool any = FALSE;
        for (u16 k = 0; k < npty; k++) if (pty_alive(k) && !(jumping >> k & 1)) any = TRUE;
        if (!any) { acting = FALSE; return; }
    }
    if (!act.by_party && act.target_party && act.target < npty) {
        s16 ax, ay;
        mon_center(act.who, &ax, &ay);
        bool left = pty[act.target].x < ax;
        if (left != (mon[act.who].flip ^ mon[act.who].conf)) btl_mon_flip(act.who);
    }
    if (act.by_party && !pty[act.who].ai && (act.kind == ACT_ITEM || act.kind == ACT_THROW)) {
        for (u16 k = 0; k < 256; k++)
            if (items[k] == act.arg && item_qty[k]) { if (!--item_qty[k]) items[k] = 0xff; break; }
    }
    if (!btl_sketch_source) desperation();
    if (!act.target_party && act.target != 0xff && !mon_up(act.target)) {
        if (act.kind == ACT_ITEM) { acting = FALSE; return; }
        if (DBGV(battle_autoplay) && DBGV(battle_autoplay) != 3 && act.by_party) {
            if (act.kind == ACT_JUMP) jump_ground(act.who);
            acting = FALSE; return;
        }
        u16 m = 0, side[2] = { 0, 0 };
        for (u16 i = 0; i < nmon; i++)
            if (mon_up(i) && !(act.by_party && mon[i].untargetable)) { m |= BTL_MASK(ENT_MON(i));     if (btl_type == 2) side[mon_side(i) == 2] |= BTL_MASK(ENT_MON(i)); }
        if (!m) { if (act.by_party && act.kind == ACT_JUMP) jump_ground(act.who); acting = FALSE; return; }
        if (act.by_party && btl_type == 2 && side[0] && side[1]) m = side[rand8() & 1];
        m = rand_bit(m);
        for (u16 i = 0; i < nmon; i++) if (m & BTL_MASK(ENT_MON(i))) act.target = i;
    }
    if (act.by_party && !act.target_party && act.target == 0xff && btl_type == 2 && !act.side) {
        u8 have = 0;
        for (u16 i = 0; i < nmon; i++) if (mon_up(i)) have |= mon_side(i);
        act.side = have == 3 ? 1 + (rand8() & 1) : have;
    }
    if (act.by_party && !act.target_party && (act.target < nmon || (act.target == 0xff && act.side))) {
        s16 mx = act.side == 1 ? 0 : 255, my;
        if (act.target < nmon) mon_center(act.target, &mx, &my);
        bool right = PTY_RIGHT(act.who);
        if (right ? mx < pty[act.who].x : mx > pty[act.who].x + 16) {
            pty_turn ^= 1 << act.who;
            btl_chars[pty[act.who].slot].facing = PTY_RIGHT(act.who);
        }
    }
    if (act.target_party && act.target != 0xff && (!pty_alive(act.target) || (jumping >> act.target & 1)) && act.kind != ACT_ITEM &&
        !act_raises(&act)) act.target = rand_pty();
    if (mon_short_mp(&act) || (swd_act && !swd_first) || runic_takes(&act)) ;
    else if (act.kind == ACT_SPELL && act.arg != SP_SPECIAL) show_attack_name(act.arg);
    else if (!btl_weapon_follow && act.kind == ACT_ATTACK && act.arg < ATK_BATTLE) show_attack_name(act.arg);
    else if (btl_sketch_source && act.kind == ACT_ATTACK && act.arg == ATK_SPECIAL &&
             !(btl_ent[btl_sketch_source - 1].st[0] & ST1_IMP)) {
        u8 b[10]; show_bar(b, put_name(b, 0, mon[btl_sketch_source - 5].d->special_name, 10), TRUE, FALSE);
    }
    else if (act.kind == ACT_SPELL) { u8 b[10]; show_bar(b, put_name(b, 0, act.by_party ? rage_tbl[pty[act.who].rage].sname : mon[act.who].d->special_name, 10), TRUE, FALSE); }
    else if (act.kind == ACT_STEAL) show_bar(to_ff6("Steal"), 5, TRUE, FALSE);
    else if (act.kind == ACT_CMDATK) { const char *s = cmd_atk(act.arg)->name; show_bar(to_ff6(s), strlen(s), TRUE, FALSE); }
    else if (act.kind == ACT_ITEM || act.kind == ACT_TOOLS || act.kind == ACT_THROW) { u8 b[12]; show_bar(b, put_name(b, 0, &item_name_tbl[act.arg * 12], 12), TRUE, FALSE); }
    walk_x = act.by_party && PTY_RIGHT(act.who) ? 24 : -24; walk_y = 0; walk_n = 8; back_n = 8;
    if (act.by_party && magitek(act.who)) { walk_n = back_n = 24; }
    if (act.by_party && magitek(act.who) && act.kind == ACT_SPELL && !act.target_party &&
        (act.arg == SP_FIRE_BEAM || act.arg == SP_BOLT_BEAM || act.arg == SP_ICE_BEAM)) {
        walk_x = walk_y = 0;
        walk_n = back_n = 1;
    }
    script_walk = act.by_party && (act.kind == ACT_ITEM || btl_sketch_source ||
                  (!magitek(act.who) && (act.kind == ACT_FIGHT || act.kind == ACT_CAPTURE || act.kind == ACT_JUMP || act.kind == ACT_POSSESS || act.kind == ACT_SKETCH || act.kind == ACT_STEAL || act.kind == ACT_TOOLS || act.kind == ACT_THROW || act.kind == ACT_MORPH || act.kind == ACT_REVERT || act.kind == ACT_RUNIC || dance_anim || blitz_anim || (swd_act && swd_first) ||
                                         act.kind == ACT_CMDATK)));
    if (script_walk) {
        walk_x = walk_y = 0;
        walk_n = 1;
    }
    if (!walk_n) walk_n = back_n = 1;
    walk_at = mflash_at = 0;
    if (act.by_party && act.kind == ACT_SPELL && !magitek(act.who) && walk_n > 1) walk_at = 0xffff;
}
#define DEATH_FRAMES 32
static u8 dying;
static u8 dying_own;
static u8 esc_fade;
static const u8 own_map[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
#define DYING_MAP(i) ((dying_own >> (i) & 1) ? own_map : death_map)
static u16 dissolve_tile[8];
static u16 mon_tile0[MAX_MON];
static u8 death_draw;
static u8 death_map[16];
  static __attribute__((noinline)) void redraw_living(void)
{
    for (u16 i = 0; i < nmon; i++) if (mon[i].alive && !mon[i].hidden) draw_monster(i, TRUE);
}
#include "dissolve_masks.h"

static u8 copy_lut_gen;
static bool copy_rows(u8 i, u16 r0, u16 r1, u8 lv)
{
    Mon *m = &mon[i];
    u16 n = m->size, k0 = r0 * n, k1 = min(r1, n) * n;
    if (k1 <= k0) return TRUE;
    return copy_pc(i, k0, k1, lv);
}
static bool copy_defer;
static bool copy_pc(u8 i, u16 k0, u16 k1, u8 lv)
{
    Mon *m = &mon[i];
    const u8 *sk = mon_slot_k[i];
    const u16 vt = mon_gfx(i)->vtiles, n = m->size, cap = (MAX_MAP_CELLS - DISSOLVE_BUF) / 32;
    u8 *lut = mon_lut_buf;
    if (lut_of != (i | (copy_lut_gen << 3))) { mon_lut(i, NULL, lut); lut_of = i | (copy_lut_gen << 3); }
    scratch_take();
    u32 *buf = (u32 *)(BATTLE_SCRATCH + DISSOLVE_BUF);
    for (u16 s = 0; s < vt; ) {
        if (sk[s] < k0 || sk[s] >= k1) { s++; continue; }
        u16 s1 = s + 1;
        while (s1 < vt && s1 - s < cap && sk[s1] >= k0 && sk[s1] < k1) s1++;
        u32 *d = buf;
        for (u16 q = s; q < s1; q++, d += 8) {
            u16 k = sk[q];
            u8 l = span_rowlv ? span_rowlv[divu(k, n)] : span_lv ? span_lv[k - k0] : lv;
            if (l >= 8) { memset(d, 0, 32); continue; }
            mon_conv(i, lut, k, 1, (u8 *)d);
            if (span_cut < 0x7fff) {
                s16 keep = span_cut - (s16)(divu(k, n) << 3);
                if (keep <= 0) memset(d, 0, 32);
                else if (keep < 8) memset(d + keep, 0, (8 - keep) * 4);
            }
            if (!l) continue;
            const u32 (*mk)[16] = dissolve_masks[l - 1];
            u16 r = k * 3 & 7, sh = k & 15;
            for (u16 y = 0; y < 8; y++) if (d[y]) d[y] &= mk[(r + y) & 7][sh];
        }
        if (!DMA_transfer(DMA_QUEUE_COPY, DMA_VRAM, buf, (m->tile + s) * 32, (s1 - s) * 16, 2)) {
            if (copy_defer) return FALSE;
            VDP_loadTileData(buf, m->tile + s, s1 - s, DMA);
        }
        s = s1;
    }
    return TRUE;
}
static void copies_set(u8 mask)
{
    for (u16 i = 0; i < nmon; i++) {
        if (!(copy_mask >> i & 1)) continue;
        mon[i].tile = copy_orig[i];
        if (copy_inplace >> i & 1) mon_load_pc(i, mon[i].tile, NULL, FALSE);
    }
    copy_mask = copy_inplace = 0;
    copy_lut_gen = (copy_lut_gen + 1) & 15;
    u16 free = mon_vram_end;
    for (u16 i = 0; i < nmon; i++) {
        if (!(mask >> i & 1)) continue;
        u16 n = mon_gfx(i)->vtiles;
        copy_orig[i] = mon[i].tile;
        copy_rows_on[i] = 0;
        if (free + n <= T_BAR) { mon[i].tile = free; free += n; }
        else {
            bool shared = FALSE;
            for (u16 j = 0; j < nmon; j++)
                if (!(mask >> j & 1) && mon[j].alive && mon[j].tile == mon[i].tile) shared = TRUE;
            if (shared) continue;
            copy_inplace |= 1 << i;
        }
        copy_mask |= 1 << i;
        {
            u8 rl[16];
            for (u16 ty = 0; ty < mon[i].size; ty++) rl[ty] = wipe_level(i, ty, wipe_y, wipe_dir);
            span_rowlv = rl;
            copy_pc(i, 0, mulu_hw(mon[i].size, mon[i].size), 0);
            span_rowlv = NULL;
        }
        if (mon[i].alive && !mon[i].hidden) draw_monster(i, TRUE);
    }
}
COLD_OS void btl_boss_fade(u8 r, u8 g)
{
    static u8 lv, done;
    u16 s = r * 2 + g;
    u8 want = s < 94 ? lut_boss8[s] : divu(s * 8, 93);
    if (!copy_mask) { lv = done = 0; return; }

    if (want != lv && want > lv && want <= 8) {
        bool kept = boss_kept;
        scratch_take();
        u32 *d = (u32 *)(BATTLE_SCRATCH + DISSOLVE_BUF);
        const u32 *end = (const u32 *)(BATTLE_SCRATCH + MAX_MAP_CELLS);
        const u32 (*mk)[16] = want < 8 ? dissolve_masks[want - 1] : NULL;
        bool all = TRUE;
        for (u16 i = 0; i < nmon && all; i++) {
            if (!(copy_mask >> i & 1)) continue;
            u16 n = mon_gfx(i)->vtiles;
            if (d + n * 8 > end) { all = FALSE; break; }
            u32 *buf = d;
            const u8 *sk = mon_slot_k[i];
            if (!mk) memset(d, 0, n * 32), d += n * 8;
            else {
                if (!kept) {
                    u8 *lut = mon_lut_buf;
                    if (lut_of != (i | (copy_lut_gen << 3))) { mon_lut(i, NULL, lut); lut_of = i | (copy_lut_gen << 3); }
                    mon_conv_pc(i, lut, 0, n, (u8 *)d);
                }
                for (u16 q = 0; q < n; q++, d += 8) {
                    u16 k = sk[q], r0 = k * 3 & 7, sh = k & 15;
                    for (u16 y = 0; y < 8; y++) if (d[y]) d[y] &= mk[(r0 + y) & 7][sh];
                }
            }
            VDP_loadTileData(buf, mon[i].tile, n, DMA_QUEUE);
            scratch_queued();
        }
        if (all) { boss_kept = TRUE; lv = want; done = 0xff; return; }
        lv = 0xff;
    }
    if (want != lv) { lv = want; done = 0; }
    u8 row = 0;
    for (u16 i = 0; i < nmon; i++) {
        if (!(copy_mask >> i & 1)) continue;
        for (u16 ty = 0; ty < mon[i].size; ty++, row++) {
            if (row < done) continue;
            copy_defer = TRUE;
            bool ok = copy_rows(i, ty, ty + 1, lv);
            copy_defer = FALSE;
            if (!ok) return;
            done = row + 1;
        }
    }
    for (u16 i = 0; i < nmon; i++)
        if ((copy_mask & copy_redraw) >> i & 1) draw_monster(i, TRUE);
    copy_redraw &= ~copy_mask;
}
static void dissolve_dying(u16 t)
{
    const u32 (*masks)[16] = dissolve_masks[t / 2 - 1];
    bool reuse = dissolve_kept, all = TRUE;
    scratch_take();
    u32 *d = (u32 *)(BATTLE_SCRATCH + DISSOLVE_BUF);
    const u32 *end = (const u32 *)(BATTLE_SCRATCH + MAX_MAP_CELLS);
    for (u16 i = 0; i < nmon; i++) {
        if (!(dying >> i & 1) || !dissolve_tile[i]) continue;
        u16 n = mon_gfx(i)->vtiles;
        const u8 *sk = mon_slot_k[i];
        if (d + n * 8 > end) { all = FALSE; break; }
        u32 *buf = d;
        if (reuse)
            for (u16 q = 0; q < n; q++, d += 8) {
                u16 k = sk[q];
                u16 r0 = k * 3 & 7, sh = k & 15;
                for (u16 y = 0; y < 8; y++) if (d[y]) d[y] &= masks[(r0 + y) & 7][sh];
            }
        else {
            u8 *lut = mon_lut_buf; lut_of = 0xff;
            mon_lut(i, DYING_MAP(i), lut);
            mon_conv_pc(i, lut, 0, n, (u8 *)d);
            for (u16 q = 0; q < n; q++, d += 8) {
                u16 k = sk[q];
                u16 r0 = k * 3 & 7, sh = k & 15;
                for (u16 y = 0; y < 8; y++) if (d[y]) d[y] &= masks[(r0 + y) & 7][sh];
            }
        }
        VDP_loadTileData(buf, dissolve_tile[i], n, DMA_QUEUE);
        scratch_queued();
    }
    dissolve_kept = all;
}
static void fade_dying(u16 t)
{
    if (death_draw && t >= 2) {
        for (u16 i = 0; i < nmon; i++)
            if ((death_draw >> i & 1) && (dying >> i & 1)) { mon[i].tile = dissolve_tile[i]; draw_monster_pal(i, TRUE, PAL1); }
        death_draw = 0;
    }
    if (t && (t & 3) == 0) dissolve_dying(t / 2);
}
static void dissolve_begin(void);
static void mon_clear_set(void)
{
    u8 c = 0;
    for (u16 i = 0; i < nmon; i++) if (btl_ent[ENT_MON(i)].st[0] & ST1_VANISH) c |= 1 << i;
    mon_clear = c;
}
void btl_mon_clear(u8 m) { if (m < nmon) mon_clear |= 1 << m; }
  static __attribute__((noinline)) void kill_dead_monsters(void)
{
    mon_clear_set();
    dying = 0;
    const u8 leave = mon_leaving;
    mon_leaving = 0;
    u8 died = 0;
    for (u16 i = 0; i < nmon; i++)
        if (mon[i].alive && !mon[i].hp && (FL->retal[ENT_MON(i)] == 0xff || mon[i].hidden ||
                                           (btl_ent[ENT_MON(i)].st[3] & ST4_HIDE))) {
            mon[i].alive = FALSE;
            if (leave >> i & 1) continue;
            died |= 1 << i;
            if (mon_shown >> i & 1) dying |= 1 << i;
        }
    dying_own = leave & mon_shown;
    dying |= dying_own;
    if (died) sound_sfx(0x2d);
    if (!dying) return;
    dissolve_begin();
}
static __attribute__((noinline)) void dissolve_begin(void)
{
    if (dying & ~dying_own) {
        static const u16 ramp[3] = { 0x7c1f, 0x5415, 0x2c0b };
        for (u16 k = 0; k < 3; k++) {
            u16 c = ramp[k], out = 0;
            for (u16 ch = 0; ch < 3; ch++) out |= lut_q7[(c >> (ch * 5)) & 31] << (1 + ch * 4);
            pal_cur[16 + 8 + k] = out;
        }
        pal_changed();
    }
    death_map[0] = 0;
    for (u16 k = 1; k < 16; k++) {
        u16 c = pal_cur[16 + k], l = (c >> 1 & 7) + (c >> 5 & 7) + (c >> 9 & 7);
        death_map[k] = l < 9 ? 10 : l < 14 ? 9 : 8;
    }
    u16 free = mon_vram_end;
    scratch_take();
    u8 *d = BATTLE_SCRATCH + DISSOLVE_BUF;
    bool all = TRUE;
    for (u16 i = 0; i < nmon; i++) {
        dissolve_tile[i] = 0;
        if (!(dying >> i & 1)) continue;
        u16 n = mon_gfx(i)->vtiles;
        if (free + n > T_BSPR) continue;
        dissolve_tile[i] = free;
        if (d + n * 32 > BATTLE_SCRATCH + MAX_MAP_CELLS) { mon_load_pc(i, free, DYING_MAP(i), FALSE); all = FALSE; }
        else {
            u8 *lut = mon_lut_buf; lut_of = 0xff;
            mon_lut(i, DYING_MAP(i), lut);
            mon_conv_pc(i, lut, 0, n, d);
            VDP_loadTileData((const u32 *)d, free, n, DMA_QUEUE);
            scratch_queued();
            d += n * 32;
        }
        free += n;
        death_draw |= 1 << i;
    }
    dissolve_kept = all;
}
static void bury_dying(void)
{
    for (u16 i = 0; i < nmon; i++) if (dying >> i & 1) draw_monster(i, FALSE);
    redraw_living();
    dying = 0;
}

static void update_action(void)
{
    phase_t++;
    switch (phase) {
    case 0:
        if (act.by_party) {
            if (walk_at == 0xffff && phase_t >= 20 && !msg_busy()) walk_at = phase_t;
            u16 f = walk_at == 0xffff || phase_t < walk_at ? 0 : min(phase_t - walk_at, walk_n);
            pty[act.who].dx = step_at(walk_x, f, walk_n);
            pty[act.who].dy = step_at(walk_y, f, walk_n);
            if (walk_at != 0xffff && walk_at && phase_t >= walk_at + walk_n) { flash_pal_off(); phase = 1; phase_t = 0; break; }
        }
        else {
            if (!mflash_at && !msg_busy()) mflash_at = phase_t;
            u16 f = mflash_at ? phase_t - mflash_at + 1 : 0;
            if (f == 1) mon_flash_prep(act.who);
            else if (f && f <= 14 && (f & 3) == 2) {
                mon_flash(act.who, !(f & 4));
                if (f == 14) flash_pal_off();
                if (name_bar && mon[act.who].y < 5) top_bar_map_q(T_BAR);
            }
            if (f < 20) break;
        }
        if (!walk_at && phase_t >= max(20, walk_n + 4) && !msg_busy()) { flash_pal_off(); phase = 1; phase_t = 0; }
        break;
    case 1:
        if (phase_t == 1) {
            apply_action();
            bool no_mp = !act.by_party && btl_res.no_mp;
            anim_shown = no_mp ? FALSE : play_spell_anim(&act);
            if (!anim_shown && !no_mp && act.kind == ACT_SPELL && act.arg != SP_SPECIAL && spell_flash(act.arg))
                screen_flash(spell_flash(act.arg));
            show_action();
            if (mon_leaving & mon_shown) { dying = dying_own = esc_fade = mon_leaving & mon_shown; dissolve_begin(); }
            show_reflect(&act);
            anim_shown = FALSE;
            if (btl_res.crit) screen_flash(0xe0);
            refresh_window();
        }
        if (esc_fade) {
            fade_dying(min(phase_t, DEATH_FRAMES));
            if (phase_t >= DEATH_FRAMES) { bury_dying(); esc_fade = 0; }
        }
        if (phase_t >= (fight_left ? 30 : 44) && !msg_busy() && !scan_next()) {
            if (act.kind == ACT_SKETCH && btl_sketch_target) {
                u8 m = btl_sketch_target - 1;
                btl_sketch_source = btl_sketch_target;
                btl_ent[act.who].special_prop = btl_ent[m].special_prop;
                btl_ent[act.who].special_anim = mon[m - 4].d->special_anim;
                Action next = { TRUE, act.who, btl_sketch_attack == ATK_BATTLE ? ACT_FIGHT : ACT_ATTACK,
                                btl_sketch_attack, FALSE, 0xff, 0 };
                next = rand_target(next);
                start_action(&next);
                break;
            }
            btl_sketch_source = btl_sketch_target = 0;
            if (fight_left && btl_weapon_spell == 0xff) {
                if (fight_go()) break;
                acting = TRUE;
            }
            phase = 2; phase_t = 0;
            if (act.by_party) {
                BtlChar *b = &btl_chars[pty[act.who].slot];
                b->frame = 0;
                b->action = 0;
                if (script_walk) {
                    walk_x = b->anim_off_x; walk_y = b->off_y;
                    b->anim_off_x = b->off_y = 0;
                    pty[act.who].dx = walk_x; pty[act.who].dy = walk_y;
                }
            }
        }
        break;
    case 2:
        if (act.by_party) {
            u16 f = back_n - min(phase_t, back_n);
            pty[act.who].dx = step_at(walk_x, f, back_n);
            pty[act.who].dy = step_at(walk_y, f, back_n);
        }
        if (phase_t == 1) { if (!death_sweep && btl_weapon_spell == 0xff) check_retal(); kill_dead_monsters(); }
        fade_dying(min(phase_t, DEATH_FRAMES));
        if (phase_t >= max(dying ? DEATH_FRAMES : 16, back_n)) {
            bury_dying();
            if (!death_sweep && act.by_party && act.kind == ACT_JUMP && !(act.arg & 3)) jump_ground(act.who);
            if (!death_sweep && btl_weapon_spell != 0xff) {
                Action next = act;
                next.kind = ACT_ATTACK;
                next.arg = btl_weapon_spell;
                btl_weapon_spell = 0xff;
                btl_weapon_follow = 1;
                if (btl_weapon_own) { btl_weapon_follow = 2; next.target = 0xff; next = rand_target(next); }
                start_action(&next);
                return;
            }
            if (fight_left && !death_sweep && fight_go()) { btl_fight_again = 0; return; }
            acting = death_sweep = FALSE;
            if (act.by_party) pty[act.who].dx = pty[act.who].dy = 0;
            if (!menu_open) refresh_window();
        }
        break;
    }
}
static void check_run_away(u8 i);
static void run_try(bool now);
static bool run_cant;
static bool run_held;
static void run_held_set(u16 held);
static s16 row_dx(u16 i);
static void aw_count(u8 e)
{
    u32 c = (u32)FL->aw_ctr[e] + (btl_ent[e].atb_const >> 1);
    FL->aw_ctr[e] = c;
    if (c <= 0xffff && (c >> 8) < FL->aw_dur[e]) return;
    FL->aw_dur[e] = 0xff;
    act_push(e);
}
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
        if (boss) btl_anim_rate_max = 1;
        bool shown = set && btl_monster_entry_exit(type, set, out != 0);
        btl_anim_rate_max = 0xff;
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
    btl_sketch_source = btl_sketch_target = 0;
    btl_weapon_follow = 0;
    btl_weapon_spell = 0xff;
    fight_left = FALSE;
    btl_fight_again = 0;
    act_free = a == &d;
    if (a->kind != ACT_DANCE && a->kind != ACT_RAGE) dance_anim = FALSE;
    if (a->kind >= ACT_DLG) { ai_special(a); return; }
    if (a->by_party ? !pty_alive(a->who) : !mon[a->who].alive || mon[a->who].hidden) {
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
            Pty *p = &pty[a->who];
            bool back = btl_ent[a->who].aa1 & 0x20;
            p->x += back ? row_dx(a->who) : -row_dx(a->who);
            btl_chars[p->slot].pos_x = p->x;
            p->row_walk = back ? 6 : -6;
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
    else if (FL->head[e] != 0xff)
        for (u8 y = FL->head[e]; ; y = FL->link[y]) { cmd_delay(e, &FL->cl[y]); if (FL->link[y] == y) break; }
    else if (btl_ent[e].st[2] & ST3_DANCE)
        cl_add_cmd(&(Action) { TRUE, e, ACT_DANCE, rand_dance(e), FALSE, 0xff, 0 });
    else if (btl_ent[e].st[3] & ST4_RAGE)
        cl_add_cmd(&(Action) { TRUE, e, ACT_RAGE, rand_rage(e), FALSE, 0xff, 0 });
    else rand_char_action(e);
    if (e < 4 && FL->head[e] != 0xff && FL->cl[FL->head[e]].kind == ACT_JUMP && !(FL->cl[FL->head[e]].arg & 0x80)) jump_up(e);
    FL->st[e] = FS_COUNT;
}
static void exec_action(u8 e)
{
    FL->acting = 0xff;
    while (FL->head[e] != 0xff && FL->cl[FL->head[e]].kind == ACT_RANDOM) {
        cl_take(&FL->head[e]);
        exec_ai(e, FALSE);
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
_Static_assert(sizeof(BtlEnt) == 88 && offsetof(BtlEnt, condemn) - offsetof(BtlEnt, st) == 28, "pty_draw.s E_*");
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

u16 btl_sl[SL_N];
static u16 btl_act_sl[SL_N];
static u16 act_sl_next[SL_N];
static u8 ent_after;
u16 btl_spr_cap = 64;
u16 dbg_spr_line DBG_RAM;
void sl_note(u16 *bands, const VDPSprite *v, u32 n);
_Static_assert(SL_SH == 3 && SL_OFS == 32 && SL_LINES == 152, "glyph.s sl_note's bands");
void btl_spr_note(u16 n0, u16 n1)
{
    if (!SPR_LINES) return;
    if (n1 > n0) sl_note(btl_sl, &vdpSpriteCache[n0], n1 - n0);
}
static void act_rec(u16 n0, u16 n1)
{
    if (!SPR_LINES) return;
    if (n1 > n0) sl_note(act_sl_next, &vdpSpriteCache[n0], n1 - n0);
}
static u8 mon_tail;
static const u8 spr_px[4] = { 8, 16, 24, 32 };

static bool fz_on;
static s16 fz_mon[MAX_MON], fz_pty[4];
static inline s16 pty_key(u16 i) { return btl_chars[pty[i].slot].pos_y + btl_chars[pty[i].slot].off_y + pty[i].dy; }
static inline s16 mon_key(u16 i) { return mon[i].y + mon[i].size; }
bool btl_no_mons(void)
{
    for (u16 i = 0; i < nmon; i++) if ((mon_shown >> i & 1) && mon_gfx(i)->npc) return FALSE;
    return TRUE;
}
static u16 mon_sprites(u16 n, bool hi, bool count)
{
    u8 ord[MAX_MON];
    s16 ob[MAX_MON];
    u16 no = 0, need = 0;
    for (u16 i = 0; i < nmon; i++) {
        if (!((mon_shown & ~mon_clear) >> i & 1) || MP(i) != hi) continue;
        if (count) { need += mon_gfx(i)->npc; continue; }
        s16 b = fz_on ? fz_mon[i] : mon_key(i);
        u16 k = no++;
        while (k && ob[k - 1] <= b) { ord[k] = ord[k - 1]; ob[k] = ob[k - 1]; k--; }
        ord[k] = i; ob[k] = b;
    }
    if (count) return need;
    for (u16 oi = 0; oi < no; oi++) {
        u8 i = ord[oi];
        Mon *m = &mon[i];
        s16 x0 = m->x * 8;
        if (x0 >= 384) x0 -= 512;
        x0 += mon_ox[i] + mon_dx;
        s16 y0 = m->y * 8, cut = 0x7fff;
        if (i == sink_m) {
            y0 += sink_dy;
            if (!sink_rise && !sink_lift) cut = sink_h * 8 - sink_dy;
        }
        bool flip = (m->flip ^ m->conf) & 1, vf = m->vflip;
        u8 ew = m->size, eh = m->size;
        if (flip || vf) mon_extent(i, &ew, &eh);
        s16 W = ew << 3, H = eh << 3;
        u16 attr = TILE_ATTR_FULL(spr_pal[i], 0, vf, flip, spr_tile[i]);
        bool wv = (wipe_mask >> i & 1) && !(copy_mask >> i & 1);
        const MonsterGfx *g = mon_gfx(i);
        const MonPiece *p = g->pc;
        VDPSprite *v = &vdpSpriteCache[n];
        for (u16 k = g->npc; k && n < 64; k--, p++) {
            u16 sz = p->size;
            if (p->y >= cut) continue;
            s16 pw = spr_px[sz >> 2], ph = spr_px[sz & 3];
            s16 ry = vf ? H - p->y - ph : p->y;
            s16 x = x0 + (flip ? W - p->x - pw : p->x), y = y0 + ry;
            if (x <= -pw || x >= 256 || y >= SL_LINES) continue;
            if (wv && !wipe_vis(i, m->y + (ry >> 3))) continue;
            v->y = y + 0x80; v->size = sz; v->link = ++n; v->attribut = attr + p->tile; v->x = x + 0x80;
            v++;
        }
    }
    return n;
}
#define MC_MAX 20
static VDPSprite mc_spr[MC_MAX];
static u16 mc_sl[SL_N];
static u8 mc_cnt;
static u32 mc_sig = 1;

typedef struct {
    struct { u8 k[40]; VDPSprite s[3]; const u16 *hp; } note[4];
    u32 key;
    u16 sl[SL_N];
    u8 ord[4];
    bool all;
} PtyKeep;
_Static_assert(sizeof(((PtyKeep *)0)->note[0]) == 68, "pty_draw.s N_SIZE");
#define pk (*(PtyKeep *)(BATTLE_SCRATCH + SCR_PK))
_Static_assert(SCR_PK + sizeof(PtyKeep) <= SCR_PS, "pk: before pf_ps");
void btl_draw_static(bool on)
{
    if (on == fz_on) return;
    fz_on = on;
    pk.all = FALSE;
    mc_sig = 1;
    if (!on) return;
    for (u16 i = 0; i < npty; i++) fz_pty[i] = pty_key(i);
    for (u16 i = 0; i < nmon; i++) fz_mon[i] = mon_key(i);
}
u32 mon_sum(u32 s, u32 n);
static u32 mon_sig(void)
{
    u32 s = mon_shown | (u32)mon_prio << 8 | (u32)copy_mask << 16 | (u32)sink_m << 24;
    s ^= (u16)mon_dx ^ (u16)(mon_clear << 8);
    s = (s << 3 | s >> 29) + (u16)sink_dy;
    return mon_sum(s, nmon);
}
static u16 mon_lo(u16 n, bool keep)
{
    VDPSprite *v = &vdpSpriteCache[n];
    if (keep) {
        if (SPR_LINES) sl_add(act_sl_next, mc_sl);
        return spr_put(n, mc_spr, mc_cnt);
    }
    u16 n1 = mon_sprites(n, FALSE, FALSE), c = n1 - n;
    if (c > MC_MAX) { c = 0; mc_sig = 1; }
    mc_cnt = c;
    memcpy(mc_spr, v, c * sizeof(VDPSprite));
    if (SPR_LINES) {
        memset(mc_sl, 0, sizeof(mc_sl));
        if (n1 > n) sl_note(mc_sl, v, n1 - n);
        sl_add(act_sl_next, mc_sl);
    }
    return n1;
}
#if BTL_PLANE_FX
static void plane_hi(u16 n0, u16 n1)
{
    u8 c0, c1;
    bool bar = btl_bar_cols(&c0, &c1);
    s16 bl = c0 * 8, br = (c1 + 1) * 8;
    for (VDPSprite *v = &vdpSpriteCache[n0], *e = &vdpSpriteCache[n1]; v < e; v++) {
        s16 y = v->y - 0x80, h = spr_px[v->size & 3];
        if (y + h > SL_LINES) continue;
        if (bar && y < 40 && y + h > 8) {
            s16 x = v->x - 0x80;
            if (x + spr_px[(v->size >> 2) & 3] > bl && x < br) continue;
        }
        v->attribut |= 0x8000;
    }
}
#endif
static u8 ready_action(const Action *qa)
{
    u8 c2 = act_cmd(qa);
    bool swd_chg = qa->kind == ACT_SWDTECH && (qa->arg & 7) && !(qa->arg & 0x70);
    return (c2 == 0x02 || c2 == 0x19 || c2 == 0x1a || swd_chg) ? 0x09 : 0x0b;
}
typedef struct {
    const BtlChar *bc;
    const u8 *st;
    u32 mask;
    u8 cur, right, turn, act;
    u16 shadow, res;
} PtyCtx;
_Static_assert(offsetof(Mon, x) == 6 && offsetof(Mon, y) == 7 && offsetof(Mon, flip) == 16 && offsetof(Mon, vflip) == 17 &&
               offsetof(Mon, conf) == 19 && sizeof(Mon) == 34 && sizeof(mon_ox[0]) == 2 && sizeof(spr_tile[0]) == 2 &&
               sizeof(spr_pal[0]) == 1, "pty_draw.s M_*");
_Static_assert(offsetof(PtyCtx, mask) == 8 && offsetof(PtyCtx, cur) == 12 && offsetof(PtyCtx, right) == 13 &&
               offsetof(PtyCtx, turn) == 14 && offsetof(PtyCtx, act) == 15 && offsetof(PtyCtx, shadow) == 16 &&
               offsetof(PtyCtx, res) == 18 && offsetof(BtlChar, double_speed) == 25 && RIDER_DY == 2,
               "pty_draw.s C_*");
s32 pty_plain(const PtyCtx *c, u32 i, u32 n);
void pty_order(u8 *ord, const BtlChar *bc, u32 n);
extern u8 pty_kept;
u32 pty_same(const void *notes, const PtyCtx *c, u32 n, const u8 *act, u32 kept);
void pty_note(void *note, const PtyCtx *c, u32 i, u32 act, const VDPSprite *v);
_Static_assert(SLINE(1) - SLINE(0) == 12 && SLINE(3) - SLINE(0) == 36, "pty_draw.s gauge_put's rows");
u32 gauge_put(u32 n, u32 cnt, u32 hide, const u8 *drawn, u32 xy, u32 attrs);
BTL_HOT static void draw_sprites(void)
{
    BP_IN(7);
    if (group_slide) slide_tick();
    bg_wave();
    bg_flow();
    bg_cycle();
    BP_OUT(7);
    u16 n = 0;
    sl_begin(btl_sl, btl_act_sl, act_sl_next, (u32)SL_BIAS << 16 | SL_BIAS);
    u16 n_fx = 0, deep_n = 0;
    if (menu_open) {
        s16 cx, cy;
        bool flip = FALSE;
        if (menu_state == MS_TARGET && target_all) {
            cx = -32; cy = -32;
            if ((game_frame & 1) == !target_party)
                for (u16 i = 0; i < (target_party ? npty : nmon); i++) {
                    s16 x, y;
                    if (target_party ? !pty_ok(i) : !mon_ok(i)) continue;
                    if (!target_party && btl_type == 2 && mon_side(i) != mon_side(target_sel)) continue;
                    cursor_at(target_party, i, &x, &y);
                    bool fl = target_party ? PTY_CUR_R(i) : mon[i].hand_r;
                    VDP_setSpriteFull(n, x, y, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL0, 1, 0, fl, T_CURSOR), n + 1); n++;
                }
        } else if (menu_state == MS_BLITZ) { cx = -32; cy = -32; }
        else if (menu_state == MS_TARGET) {
            cursor_at(target_party, target_sel, &cx, &cy);
            flip = target_party ? PTY_CUR_R(target_sel) : mon[target_sel].hand_r;
        } else if (menu_items && eq_win) { cx = CANVAS_X + EQ_TX - 16 + eq_x[cur_actor] * EQ_LX; cy = CANVAS_Y + SLINE(1) - 2; }
        else if (menu_items) { cx = CANVAS_X - 4; cy = CANVAS_Y + SLINE(menu_sel) - 2; }
        else if (menu_grid) { cx = CANVAS_X - 4 + (menu_sel & 1) * (tools_list ? TOOLS_X : GRID_X);
                             if (!(menu_sel & 1) && (menu_kind[menu_sel] == ACT_SWDTECH || menu_kind[menu_sel] == ACT_DANCE)) cx -= 12 - NAMES_X0;
                             cy = CANVAS_Y + (magic_list ? SLINE5(menu_sel >> 1) : SLINE(menu_sel >> 1)) - 2; }
        else { cx = 16 - 8; cy = CANVAS_Y + SLINE(menu_sel) - 2; }
        VDP_setSpriteFull(n, cx, cy, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL0, 1, 0, flip, T_CURSOR), n + 1); n++;
        u8 magic_max = magic_list && magic_all_n > MAGIC_ROWS * 2 ? (magic_all_n + 1) / 2 - MAGIC_ROWS : 0;
        if ((menu_items && !eq_win) || rage_list || magic_max) {
            u8 pos = menu_items ? item_top : rage_list ? rage_top : magic_top,
               max = menu_items ? 255 - 4 : rage_list ? RAGE_MAX : magic_max;
            u16 step = divu_hw(rage_list || menu_items ? 0x23ff : 0x1aff, max) + 1;
            u8 can = !pos ? 2 : pos == max ? 1 : 0;
            u8 form = (game_frame >> 4) & 1 ? can : 0;
            if (form != scroll_shown) scroll_tiles(form);
            VDP_setSpriteFull(n, 240, 161 + 1 + (u8)(mulu_hw(pos, step) >> 8), SPRITE_SIZE(1, 2),
                              TILE_ATTR_FULL(PAL0, 1, 0, 0, T_SCROLL), n + 1); n++;
        }
        if (cur_actor < npty && !btl_esper_hide && !btl_esper_noind) {
            Pty *p = &pty[cur_actor];
            s16 ay = magitek(cur_actor) ? p->y + RIDER_DY - 7 - 12 : p->y - 7;
            u8 ph = (game_frame >> 3) % 3;
            if (ph != arrow_phase) { arrow_phase = ph; VDP_loadTileData(arrow_tiles[ph], T_ARROW, 2, DMA_QUEUE); }
            VDP_setSpriteFull(n, p->x + p->dx + 2, ay, SPRITE_SIZE(2, 1), TILE_ATTR_FULL(PAL0, 1, 0, 0, T_ARROW), n + 1); n++;
        }
    }
    static const u8 bounce[38] = { 3, 6, 8, 10, 11, 13, 14, 15, 15, 16, 16, 16, 16, 16, 15, 15,
                                   14, 13, 11, 10, 8, 6, 3, 0, 3, 4, 5, 6, 7, 7, 8, 8, 7, 7, 6, 5, 4, 3 };
    for (u16 k = 0; k < MAX_NUMS; k++) {
        if (!nums[k].t) continue;
        u16 age = NUM_LIFE - nums[k].t--;
        s16 by = age < 38 ? bounce[age] : 0;
        if (nums[k].v == NUM_MISS) {
            if (n < 60) { VDP_setSpriteFull(n, nums[k].x - 8, nums[k].y + 4 - by, SPRITE_SIZE(2, 1), TILE_ATTR_FULL(PAL0, 1, 0, 0, T_MISS), n + 1); n++; }
            continue;
        }
        u8 dig[5]; u16 nd = 0, v = nums[k].v;
        do { dig[nd++] = v % 10; v /= 10; } while (v && nd < 5);
        s16 x = nums[k].x - nd * 4;
        for (s16 d = nd - 1; d >= 0 && n < 60; d--, x += 8) {
            VDP_setSpriteFull(n, x, nums[k].y + 4 - by, SPRITE_SIZE(1, 1), TILE_ATTR_FULL(nums[k].heal ? heal_pal : PAL0, 1, 0, 0, (nums[k].heal ? T_HEAL : T_DIGIT) + dig[d]), n + 1);
            n++;
        }
    }
    frames_want = !menu_grid && !in_scene;
    if (timer_shown) {
        if (timer_wait) timer_wait--;
        else { timer_wait = 60; timer_digits(timer_d); if (!timer_d[0]) timer_d[0] = 0xff; }
        if (!menu_open && !menu_grid && !in_scene && !btl_curtain_on && n < 59) n = timer_draw(n, 32, 209, timer_d, PAL0);
    }
    if (!in_scene && !menu_grid && !btl_curtain_on && !gauge_off)
        n = gauge_put(n, npty, pane_hide, gauge_drawn, (u32)(CANVAS_X + 184 + 0x80) << 16 | (CANVAS_Y + SLINE(0) + 0x80),
                      (u32)TILE_ATTR_FULL(ready_pal, 1, 0, 0, T_GAUGE) << 16 | TILE_ATTR_FULL(PAL0, 1, 0, 0, T_GAUGE));
    btl_spr_note(0, n);
    btl_spr_cap = 64 - ent_after;
#if BTL_PLANE_FX
    const u16 hi0 = n;
    u16 hi1 = n, hs0 = n, hs1 = n;
#endif
    { BP_IN(8); n = btl_draw_anim(n, FALSE); BP_OUT(8); }
    const u16 nf = n;
    u16 mon_end = 0;
    bool mon_keep = FALSE;
    { BP_IN(18); if (!btl_char_pal_off) status_pals(); BP_OUT(18); }
    BP_IN(19);
    PtyCtx cx = { btl_chars, btl_ent[0].st,
                  (u32)(ST1_POISON | ST1_BLIND) << 24 | (u32)(ST2_SLEEP | ST2_CONFUSE | ST2_BERSERK | ST2_SILENCE) << 16 |
                  ST4_RAGE | ST4_CONTROL | ST4_FLOAT,
                  cur_actor, char_right_tbl[btl_type], pty_turn, 0, TILE_ATTR_FULL(PAL0, 0, 0, 0, T_SHADOW), T_BTL_RES };
    extern u8 btl_esp_hide;
    const bool plain = !btl_esp_hide && !btl_esper_hide && !escaped && !run_held && btl_echo_slot == 0xff;
    const u8 actor = acting && act.by_party ? act.who : 0xff;
    u8 wact[4];
    u8 slots = 0;
    for (u16 i = 0; i < npty; i++) {
        slots |= 1 << pty[i].slot;
        wact[i] = i != actor && FL->st[i] != FS_IDLE && FL->head[i] != 0xff ? ready_action(&FL->cl[FL->head[i]]) : 0;
    }
    const u32 pkey = (u32)cur_actor << 24 | (u32)pty_turn << 16 | (u16)(actor << 8) | npty << 5 | (phase == 1) << 4 | btl_type;
    if (pk.key != pkey) { pk.key = pkey; pty_kept = 0; }
    const u8 same = plain && pty_kept ? pty_same(pk.note, &cx, npty, wact, pty_kept) : 0, every = (1 << npty) - 1;
    if (same != every) pk.all = FALSE;
    const u16 at_pass = !(btl_behind_bg & slots) ? 0 : (btl_behind_bg & slots) == slots ? 1 : 2;
    for (u16 pass = 0; pass < 2; pass++) {
    if (pass) {
        u16 s0 = n;
#if BTL_PLANE_FX
        hi1 = n; hs0 = n;
#endif
        act_rec(s0, n);
        {
            if (mon_prio & mon_shown) { u16 m0 = n; n = mon_sprites(n, TRUE, FALSE); act_rec(m0, n); }
            u32 sg = mon_sig();
            mon_keep = sg == mc_sig && !wipe_mask;
            mc_sig = sg;
            s16 cap = 64 - (s16)(mon_keep ? mc_cnt : mon_sprites(0, FALSE, TRUE)) - mon_tail;
            btl_bg_max = cap < (s16)n ? n : cap > ANIM_SPR_MAX ? ANIM_SPR_MAX : cap;
        }
        u16 e0 = n;
#if BTL_PLANE_FX
        hs1 = n;
#endif
        BP_IN(8); n = btl_draw_anim_back(btl_draw_anim(n, TRUE), FALSE); BP_OUT(8);
        n_fx += n - e0;
        n = mon_end = mon_lo(n, mon_keep);
        { u16 d0 = n; n = btl_draw_anim_back(n, TRUE); deep_n = n - d0; n_fx += deep_n; }
    }
    if (pass && !btl_behind_bg) break;
    u8 *ord = pk.ord;
    u16 np0 = n;
    const bool whole = pk.all && at_pass < 2 && n + 3 * npty < 64;
    if (whole) {
        if (at_pass == pass) {
            for (u16 oi = 0; oi < npty; oi++) n = spr_put(n, pk.note[ord[oi]].s, 3);
            if (SPR_LINES) sl_add(act_sl_next, pk.sl);
        }
        goto listed;
    }
    if (!fz_on) pty_order(ord, btl_chars, npty);
    else for (u16 i = 0; i < npty; i++) {
        static s16 oy[4];
        s16 y = fz_pty[i];
        u16 k = i;
        while (k && oy[k - 1] < y) { ord[k] = ord[k - 1]; oy[k] = oy[k - 1]; k--; }
        ord[k] = i; oy[k] = y;
    }
    for (u16 oi = 0; oi < npty; oi++) {
        s16 i = ord[oi];
        if (btl_behind_bg && ((btl_behind_bg >> pty[i].slot) & 1) != pass) continue;
        if ((same & pty_kept) >> i & 1 && n < 61) { n = spr_put(n, pk.note[i].s, 3); continue; }
        if (plain && (i != actor || (phase == 1 && (btl_chars[pty[i].slot].frame | btl_chars[pty[i].slot].action)))) {
            cx.act = wact[i];
            s32 r = pty_plain(&cx, i, n);
            if (r >= 0) {
                if (r - n == 3) { pty_note(&pk.note[i], &cx, i, wact[i], &vdpSpriteCache[n]); pty_kept |= 1 << i; }
                else pty_kept &= ~(1 << i);
                n = r;
                continue;
            }
        }
        pty_kept &= ~(1 << i);
        Pty *p = &pty[i];
        Char *c = pch(i);
        if ((p->gone && !(ai_hidden >> i & 1)) || ((btl_behind_bg >> p->slot) & 1) != pass) continue;
        if (btl_esp_hide >> p->slot & 1) continue;
        if (btl_esper_hide) continue;
        BP_IN(21);
        Obj *ob = &obj[p->ch];
        const bool mt = (ob->spr & 0x60) == 0x40;
        const u8 *st = btl_ent[i].st;
        BtlChar *b = &btl_chars[p->slot];
        const u16 hp = (st[0] & ST1_ZOMBIE) ? c->max_hp : c->hp;
        u8 pose = 0x07;
        bool run_pose = FALSE;
        bool own_act = acting && act.by_party && act.who == i;
        bool step_out = own_act && phase == 0 && (walk_x | walk_y) && walk_at != 0xffff && phase_t >= walk_at &&
                        phase_t < walk_at + walk_n;
        bool step_back = own_act && phase == 2 && (walk_x | walk_y) && phase_t < back_n;
        bool held = own_act && (phase < 2 || step_back);
        bool self_hit = own_act && phase == 1 && act.target_party && act_hits(&act, i);
        if (self_hit) held = FALSE;
        if (!hp) pose = 0x80;
        else if (p->hit) { pose = 0x0b; p->hit--; }
        else if (own_act && phase == 1 && !self_hit) pose = act.kind == ACT_SPELL || act.kind == ACT_CMDATK ||
                                              ((rage_act || dance_act) && act.kind == ACT_ATTACK) ? 0x10 :
                                              act.kind == ACT_STEAL || act.kind == ACT_TOOLS || act.kind == ACT_THROW || act.kind == ACT_MORPH || act.kind == ACT_REVERT || act.kind == ACT_RUNIC || swd_act ||
                                              act.kind == ACT_FIGHT || act.kind == ACT_CAPTURE || act.kind == ACT_JUMP ||
                                              (act.kind == ACT_ATTACK && act.arg >= ATK_FIRST_BLITZ &&
                                               act.arg < ATK_FIRST_BLITZ + BLITZ_N) ? 0x07 :
                                              0x0c + (phase_t / 4) % 3;
        else if (step_out) pose = 0x06 + (phase_t / 4) % 3;
        else if (step_back) pose = 0x46 + (phase_t / 4) % 3;
        else if (held) pose = 0x07;
        else if (hp * 8 <= c->max_hp) pose = 0x09;
        else if (cur_actor == i) pose = 0x0a;
        else if (FL->st[i] != FS_IDLE && FL->head[i] != 0xff) {
            u8 sp = btl_action_pose(b, ready_action(&FL->cl[FL->head[i]]));
            if (sp) pose = sp;
        }
        if (hp && !p->hit && !held) {
            u8 sa = (st[1] & ST2_SLEEP) ? 0x0a : (st[1] & ST2_CONFUSE) ? 0x25 : (st[3] & ST4_CONTROL) ? 0x09 :
                    (st[0] & ST1_POISON) ? 0x0a : 0;
            if (sa) { u8 sp = btl_action_pose(b, sa); if (sp) pose = sp; }
            if (run_held && !(st[0] & (ST1_DEAD | ST1_PETRIFY | ST1_ZOMBIE)) && !(st[1] & ST2_SLEEP) &&
                !(st[2] & ST3_STOP) && !(st[3] & ST4_MORPH)) {
                u8 sp = btl_action_pose_rate(b, 0x03, 2);
                if (sp) pose = sp;
                run_pose = TRUE;
            }
        }
        if (mt) pose = !hp ? 0x09 : step_back || run_pose ? 0x47 : 0x07;
        if (escaped && hp) {
            p->dx = PTY_RIGHT(i) ? max(p->dx - 3, -120) : min(p->dx + 3, 120);
            pose = mt ? 0x47 : 0x46 + (victory_t / 4) % 3;
        }
        if (p->row_walk) {
            p->row_walk += p->row_walk > 0 ? -1 : 1;
            p->dx = -divs(muls_hw(row_dx(i), p->row_walk), 6);
            pose = 0x06 + (game_frame / 4) % 3;
        }
        u8 bp = btl_char_pose(b);
        if (b->hidden || bp == 0xff) continue;
        if (bp) pose = bp;
        s16 bx = b->pos_x - p->x + b->off_x + b->anim_off_x;
        s16 by = b->pos_y - (p->y + (mt ? RIDER_DY : 8)) + b->off_y + b->jump;
        s16 y = p->y + p->dy + by;
        if ((st[3] & ST4_FLOAT) && !bp && hp && !mt) {
            static const u8 float_dy[8] = { 5, 6, 7, 8, 8, 7, 6, 5 };
            y -= float_dy[(game_frame & 0x38) >> 3];
        }
        bool moving = step_out || step_back || (escaped && hp) || b->mt_anim == 1 || (run_pose && mt);
        if (PTY_RIGHT(i)) pose ^= 0x40;
        BP_OUT(21);
        BP_IN(22);
        s16 px = p->x + p->dx + bx;
        if (hp) {
            u8 cn = btl_ent[i].condemn, k = status_icon(st);
            if (cn) n = draw_condemn_num(n, cn, mt, pose, px, y);
            if (k) n = draw_status_icon(n, k, p->slot, mt, pose, px, y);
        }
        BP_OUT(22);
        BP_IN(23);
        u16 n_ch = n;
        n = obj_put_at(ob, pose, px, y, n, i, (moving ? (game_frame >> 3) & 3 : 0) | (b->vflip ? 0x80 : 0), FALSE);
        if (btl_echo_slot == p->slot) n = draw_echo(n_ch, n);
        BP_OUT(23);
        if (!mt && n < 64) {
            s16 sy = p->y + p->dy + by - b->jump + 16;
            if (sy > 0x97) sy = 0x97;
            VDP_setSpriteFull(n, px, sy, SPRITE_SIZE(2, 1), TILE_ATTR_FULL(PAL0, 0, 0, 0, T_SHADOW), n + 1);
            n++;
        }
    }
listed:
    if (btl_party_hi) for (u16 k = np0; k < n; k++) vdpSpriteCache[k].attribut |= 0x8000;
    if (whole) ;
    else if (pty_kept == every && n - np0 == 3 * npty) {
        memset(pk.sl, 0, sizeof(pk.sl));
        sl_note(pk.sl, &vdpSpriteCache[np0], n - np0);
        if (SPR_LINES) sl_add(act_sl_next, pk.sl);
        pk.all = TRUE;
    }
    else act_rec(np0, n);
    if (pass) break;
    if (npc.ch != 0xff && !btl_chars[npc.slot].hidden) {
        BtlChar *b = &btl_chars[npc.slot];
        u8 bp = btl_char_pose(b);
        if (bp != 0xff) {
            u16 c0 = n;
            n = obj_put_at(&obj[npc.ch], bp ? bp : 0x80 | 0x05, b->pos_x + b->off_x + b->anim_off_x,
                           b->pos_y - 8 + b->off_y + b->jump, n, MAX_PTY, 0, FALSE);
            act_rec(c0, n);
        }
    }
    }
    BP_OUT(19);
#if BTL_PLANE_FX
    if (btl_plane_fx_on()) { plane_hi(hi0, hi1); plane_hi(hs0, hs1); }
#endif
    if (!in_scene && !menu_grid && !btl_curtain_on) n = pst_draw(n);
    memcpy(btl_act_sl, act_sl_next, sizeof(btl_act_sl));
    ent_after = n - nf - n_fx;
    mon_tail = mon_end ? n - mon_end - deep_n : 0;
    if (n == 0) { VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0); n = 1; }
    else VDP_setSpriteLink(n - 1, 0);
    { BP_IN(20); VDP_updateSprites(n, DMA_QUEUE); BP_OUT(20); }
}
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
        aplib_fast(bg->tiles[k], buf);
        DMA_queueDma(DMA_VRAM, buf, (T_BBG + k * TILE_BLOCK) * 32, c * 16, 2);
        scratch_queued();
        ++*step;
        return FALSE;
    }
    if (DMA_getQueueTransferSize() + 21 * 66 > DMA_getMaxTransferSize() || DMA_getQueueSize() + 21 > DMA_QUEUE_SIZE_DEFAULT - 8) return FALSE;
    scratch_take();
    aplib_fast(bg->map, buf);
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
            gp += mon[i].d->gil;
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
    for (u16 t = 0; t < n; t++) {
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
static u16 scene_code(TextPack *p, u8 c, u16 x, u16 y)
{
    if (c != 0x1F) return txt_draw(x, y, &c, 1);
    extern const u8 *dlg_pad_codes(u8 n);
    const u8 *t = dlg_pad_codes(text_pack_next(p));
    u16 n = 0;
    while (n < 8 && t[n]) n++;
    return txt_draw(x, y, t, n);
}
volatile u8 dbg_scene_wait DBG_RAM;
volatile u16 dbg_scene_chars DBG_RAM;
static void scene_page_wait(void)
{
    if (DBG) dbg_scene_wait = 1;
    scene_wait(240);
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
        if (c == 0x12) { txt_flush(0, 7); scene_page_wait(); waited = TRUE; continue; }
        waited = FALSE;
        if (DBG && c >= 0x20) dbg_scene_chars++;
        x = scene_code(&r, c, x, DLG_LINE(line));
        if (c >= 0x20) { txt_flush(line * 2, line * 2 + 1); scene_frame(); }
    }
    txt_flush(0, 7);
    if (!waited) scene_page_wait();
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
    run_held = !in_scene && !(form->prop[3] & 0x01) && !btl_no_run && ((held & (BUTTON_Y | BUTTON_Z)) == (BUTTON_Y | BUTTON_Z) || (held & (BUTTON_A | BUTTON_B)) == (BUTTON_A | BUTTON_B));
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
    if (a->target_party) {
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
        const Char *c = pch(a->who);
        u8 id = (item_prop[c->weapon * 30] & 7) == 1 ? c->weapon : (item_prop[c->shield * 30] & 7) == 1 ? c->shield : 0xff;
        u8 j = id == 0xff ? 0 : item_jump_throw_anim[id + 1] >> 4 & 7;
        btl_dragon_horn = (a->arg & 3) != 0;
        shown = btl_play_cmd(!targets ? 298 : j ? 303 + j : 279, attacker, targets ? targets : 1 << attacker, FALSE);
        btl_dragon_horn = FALSE;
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
            { BP_IN(2); menu_tick(); BP_OUT(2); }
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
                btl_dbg_prop(mons);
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
