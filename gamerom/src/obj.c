#include "game.h"

Obj obj[NUM_OBJ];
u8 active[NUM_OBJ];
u8 nactive;
bool sort_pending;
u16 game_frame;
bool collision_pending;

void push_char_flags(void)
{
    for (u16 i = 0; i < 16; i++) char_flags[i] = (obj[i].flags & 0xe7) | (char_flags[i] & 0x18);
}

void pop_char_flags(void)
{
    for (u16 i = 0; i < 16; i++) obj[i].flags = char_flags[i];
}

const u8 obj_stop_frame[4] = { 0x04, 0x47, 0x01, 0x07 };
const u8 obj_move_frame[16] = {
    0x04, 0x05, 0x04, 0x03, 0x47, 0x48, 0x47, 0x46, 0x01, 0x02, 0x01, 0x00, 0x07, 0x08, 0x07, 0x06 };
static const u8 obj_vehicle_frame[16] = {
    0x04, 0x05, 0x04, 0x03, 0x6e, 0x6f, 0x6e, 0x6f, 0x01, 0x02, 0x01, 0x00, 0x2e, 0x2f, 0x2e, 0x2f };
static const u8 obj_special_frame[8] = { 0, 0, 0x32, 0x28, 0, 0, 0, 0 };
static const u8 jump_tbl[128] = {
    0x02,0x04,0x06,0x08,0x09,0x0a,0x0b,0x0b,0x0b,0x0b,0x0a,0x09,0x08,0x06,0x04,0x02,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0x05,0x09,0x0e,0x11,0x15,0x18,0x1b,0x1e,0x20,0x22,0x24,0x26,0x27,0x28,0x29,0x29,
    0x29,0x29,0x28,0x27,0x26,0x24,0x22,0x20,0x1e,0x1b,0x18,0x15,0x11,0x0e,0x09,0x05,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 };
static const u8 move_mult[6] = { 1, 2, 4, 8, 16, 32 };
static const s8 move_rate_x[16] = { 0, 0x40, 0, -0x40, 0x40, 0x40, -0x40, -0x40, 0x20, 0x40, 0x40, 0x20, -0x20, -0x40, -0x40, -0x20 };
static const s8 move_rate_y[16] = { -0x40, 0, 0x40, 0, -0x40, 0x40, 0x40, -0x40, -0x40, -0x20, 0x20, 0x40, 0x40, 0x20, -0x20, -0x40 };
static const u8 move_facing[16] = { 0, 1, 2, 3, 1, 1, 3, 3, 0, 1, 1, 2, 2, 3, 3, 0 };
static const s8 adj_x[5] = { 0, 0, 1, 0, -1 }, adj_y[5] = { 0, -1, 0, 1, 0 };

u8 obj_index(const Obj *o)
{
    _Static_assert(sizeof(Obj) == 50, "obj_index: the inverse is for 50-byte objects");
    return (u16)mulu_hw((u16)((const u8 *)o - (const u8 *)obj) >> 1, 0x5C29);
}
u8 magitek_loaded;
enum { VEH_NONE, VEH_CHOCO, VEH_MAGITEK, VEH_WCHOCO, VEH_RAFT };
#define CHOCO_TILES (22 * 4)
#define T_CHOCO (T_UI - CHOCO_TILES)
static bool choco_own;
static u16 choco_base;
u8 veh_stale;
static u32 veh_hash[2];
#define veh_drop() (veh_stale = 3)
#define veh_forget() (magitek_loaded = VEH_NONE, choco_own = FALSE)
static inline u8 veh_of(u8 spr) { u8 v = spr & 0x60; return v == 0x60 ? VEH_RAFT : v == 0x40 ? VEH_MAGITEK : v == 0x20 ? VEH_CHOCO : VEH_NONE; }

static u8 slot_pal[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
#define FL_N 8
u8 lut_buf[FL_N][256] __attribute__((aligned(4))) LOW_RAM;
#define pos_lut lut_buf
static u8 pos_obj[4];
u8 obj_guest = OBJ_NONE;
static u8 armor_pos = 0xff;
static u8 armor_at = 0xff;
static u8 armor_kind;
u8 armor_pal = PAL3;
static u8 choco_pal = PAL3;
static bool battle_pals;
static bool world_pals;
#define FIELD_FIXED (!battle_pals && !world_pals && cur)
static u16 fl_key[FL_N];
static u8 fl_pal[FL_N], fl_next;
static void fl_clear(void) { for (u16 k = 0; k < FL_N; k++) fl_key[k] = 0xffff; }

static u16 lut_gen;
HOT static void expand_lut(const u8 *map, u8 *d)
{
    lut_gen++;
    u8 hi[16];
    for (u16 i = 0; i < 16; i++) hi[i] = map[i] << 4;
    for (u16 a = 0; a < 16; a++)
        for (u16 b = 0; b < 16; b++) *d++ = hi[a] | map[b];
}

static const FieldLook *field_look(u8 gfx, u8 fp)
{
    for (u16 i = 0; i < NUM_FIELD_LOOKS; i++)
        if (field_looks[i].gfx == gfx && field_looks[i].pal == fp && (!field_looks[i].area || field_looks[i].area == cur_map_id))
            return &field_looks[i];
    return &field_pal_looks[fp < NUM_FIELD_PAL_LOOKS ? fp : 0];
}
static const u8 *field_lut(u8 gfx, u8 fp, u8 *pal)
{
    u16 key = gfx << 8 | fp;
    for (u16 k = 0; k < FL_N; k++)
        if (fl_key[k] == key) { *pal = fl_pal[k]; return lut_buf[k]; }
    u16 k = fl_next++ & (FL_N - 1);
    const FieldLook *lk = field_look(gfx, fp);
    u8 m[16];
    for (u16 i = 0; i < 16; i++) m[i] = (lk->map[i >> 1] >> ((i & 1) * 4)) & 15;
    expand_lut(m, lut_buf[k]);
    fl_key[k] = key;
    *pal = fl_pal[k] = lk->gpal;
    return lut_buf[k];
}

u8 obj_menu_look(u8 gfx, u8 map[16])
{
    u8 fp = 0;
    for (u16 i = 0; i < NUM_BATTLE_SETS; i++) if (battle_sets[i].gfx == gfx) { fp = battle_sets[i].pal; break; }
    const FieldLook *lk = field_look(gfx, fp);
    for (u16 i = 0; i < 16; i++) map[i] = (lk->map[i >> 1] >> ((i & 1) * 4)) & 15;
    return lk->gpal == 3 ? PAL3 : PAL2;
}

static bool outline_on[4], skin_on[4], vanish_on[4];
static const u16 *recol_on[4];
static const BattleSet *bset[4];
static bool bs_built[4];
static inline u16 bs_cram(u8 k, u8 v) { return (k < 2 ? PAL3 : PAL2) * 16 + (k & 1 ? 7 : 0) + v; }
static inline u8 bs_local(const BattleSet *s, u8 f) { return (s->map[f >> 1] >> ((f & 1) * 4)) & 15; }
static const BattleSet *bs_find(u8 gfx, u8 fp)
{
    for (u16 i = 0; i < NUM_BATTLE_SETS; i++) if (battle_sets[i].gfx == gfx && battle_sets[i].pal == fp) return &battle_sets[i];
    return NULL;
}
static u16 bs_base(u8 k, u8 v)
{
    const BattleSet *s = bset[k];
    u8 f = s->rep[v - 1];
    return recol_on[k] && f && f <= 11 ? pal_from_555(recol_on[k][f - 1]) : s->col[v - 1];
}
static void bs_put(u16 i, u16 c) { if (pal_cur[i] != c) { pal_cur[i] = c; pal_load(i, 1); } }
#define IMP_SET (&battle_sets[NUM_BATTLE_SETS - 3])
static u8 imp_on[4];
#define STATUS_SET(k) (imp_on[k] == 2 ? bs_find(0x12, 8) : IMP_SET)
static const BattleSet *own_set[4];
static void bs_build(u8 k)
{
    if (bs_built[k]) return;
    bs_built[k] = TRUE;
    u8 m[16];
    m[0] = 0;
    for (u16 f = 1; f < 16; f++) {
        u8 v = vanish_on[k] && f != 1 ? 0 : bs_local(bset[k], f);
        m[f] = v ? (k & 1 ? 7 : 0) + v : 0;
    }
    expand_lut(m, pos_lut[k]);
}
static s16 bs_pos(u8 oi)
{
    for (u16 k = 0; k < 4; k++) if (bset[k] && pos_obj[k] == oi) return k;
    return -1;
}
static u8 near_key[4] = { 0xff, 0xff, 0xff, 0xff };
static u16 near_gen[4];
u8 obj_pal_gen;
COLD_OS static const u8 *near_lut(u8 slot, u8 *pal)
{
    u8 e = slot & 3, fp = slot_pal[slot];
    *pal = PAL2;
    if (near_key[e] == fp && near_gen[e] == obj_pal_gen) return lut_buf[4 + e];
    near_key[e] = fp; near_gen[e] = obj_pal_gen;
    const u16 *src = &ff6_sprite_pals[fp * 16];
    u8 m[16];
    m[0] = 0;
    for (u16 i = 1; i < 16; i++) {
        u16 c = src[i], bd = 0xffff;
        for (u16 j = 1; j < 16; j++) {
            u16 q = pal_cur[PAL2 * 16 + j], d = 0;
            for (u16 sh = 1; sh < 12; sh += 4) { s16 x = ((c >> sh) & 7) - ((q >> sh) & 7); d += x * x; }
            if (d < bd) { bd = d; m[i] = j; }
        }
    }
    expand_lut(m, lut_buf[4 + e]);
    return lut_buf[4 + e];
}

static void res_forget(u8 oi);
void obj_status_outline(u8 oi, u16 col)
{
    s16 k = bs_pos(oi);
    if (k < 0) return;
    bool on = col != 0xffff;
    if (!on && !outline_on[k]) return;
    outline_on[k] = on;
    u8 v = bs_local(bset[k], 1);
    if (v) bs_put(bs_cram(k, v), on ? pal_from_555(col) : bs_base(k, v));
}

void obj_status_skin(u8 oi, u16 c6, u16 c7)
{
    s16 k = bs_pos(oi);
    if (k < 0) return;
    bool on = c6 != 0xffff;
    if (!on && !skin_on[k]) return;
    skin_on[k] = on;
    for (u16 f = 6; f < 8; f++) {
        if (!(bset[k]->own & (f == 6 ? 1 : 2))) continue;
        u8 v = bs_local(bset[k], f);
        u16 col = f == 6 ? c6 : c7;
        bs_put(bs_cram(k, v), col != 0xffff ? pal_from_555(col) : bs_base(k, v));
    }
}

s16 obj_own_cram(u8 oi)
{
    s16 k = bs_pos(oi);
    return k < 0 ? -1 : bs_cram(k, 1);
}

void obj_status_recolour(u8 oi, const u16 *pal)
{
    s16 k = bs_pos(oi);
    if (k < 0) return;
    if (!pal && !recol_on[k]) return;
    recol_on[k] = pal;
    for (u16 v = 1; v <= 7; v++) bs_put(bs_cram(k, v), bs_base(k, v));
}

COLD_OS void obj_tint_pal(u8 oi, u16 add, u16 *pal)
{
    s16 k = bs_pos(oi);
    if (k < 0) return;
    memset(pal, 0, 11 * 2);
    for (u16 v = 1; v <= 7; v++) {
        u16 f = bset[k]->rep[v - 1], c = pal_cur[bs_cram(k, v)], out = 0;
        if (!f || f > 11) continue;
        for (u16 ch = 0; ch < 3; ch++) out |= min(((((c >> (1 + ch * 4)) & 7) * 71) >> 4) + ((add >> (ch * 5)) & 31), 31) << (ch * 5);
        pal[f - 1] = out;
    }
}

void obj_status_vanish(u8 oi, bool on)
{
    s16 k = bs_pos(oi);
    if (k < 0 || on == vanish_on[k]) return;
    vanish_on[k] = on;
    bs_built[k] = FALSE;
    res_forget(oi);
    obj[oi].shown_pose = 0xff;
}

#define CHAR_GFX_IMP 0x0f
void obj_status_sheet(u8 oi, u8 on)
{
    s16 k = bs_pos(oi);
    if (k < 0 || on == imp_on[k]) return;
    imp_on[k] = on;
    bset[k] = on ? STATUS_SET(k) : own_set[k];
    pal_unmod(bs_cram(k, 1), 7);
    for (u16 v = 1; v <= 7; v++) bs_put(bs_cram(k, v), bs_base(k, v));
    bs_built[k] = FALSE;
    obj_pal_gen++;
    res_forget(oi);
    obj[oi].shown_pose = 0xff;
}
static inline u8 pose_gfx(const Obj *o)
{
    u8 g = o->gfx;
    if (battle_pals) { s16 k = bs_pos(obj_index(o)); if (k >= 0 && imp_on[k]) g = imp_on[k] == 2 ? 0x12 : CHAR_GFX_IMP; }
    return g;
}

HOT static u32 obj_sig(u8 o)
{
    if (o >= NUM_OBJ_SLOTS) return 0xffffffff;
    return o | (u32)obj[o].gfx << 8 | (u32)slot_pal[(obj[o].attr_top >> 1) & 7] << 16 |
           (u32)veh_of(obj[o].spr) << 24;
}
u8 battle_obj[4] = { OBJ_NONE, OBJ_NONE, OBJ_NONE, OBJ_NONE };
static u32 party_sig(u16 k) { return obj_sig(battle_pals ? battle_obj[k] : party_slot[k]); }
static u32 slot_sig[4];

#define WRAP_K(tiles) ((tiles) >= 32 ? 64 : 16)
static s16 wrap_x(s16 x);
static s16 wrap_y(s16 y);

static void positions_clear(void)
{
    for (u16 k = 0; k < 4; k++) { slot_sig[k] = party_sig(k); bset[k] = NULL; pos_obj[k] = 0xff; bs_built[k] = FALSE; }
    for (u16 e = 0; e < 4; e++) near_key[e] = 0xff;
    armor_pos = 0xff;
}

static void battle_build(void)
{
    const BattleSet *was[4];
    for (u16 k = 0; k < 4; k++) was[k] = bset[k];
    positions_clear();
    bool armor = FALSE;
    for (u16 k = 0; k < 4; k++) {
        u32 s = slot_sig[k];
        if (s == 0xffffffff) continue;
        pos_obj[k] = s;
        bset[k] = own_set[k] = bs_find(s >> 8, s >> 16);
        if (bset[k] && imp_on[k]) bset[k] = STATUS_SET(k);
        if ((s >> 24) == VEH_MAGITEK) armor = TRUE;
    }
    if (armor && armor_at < 4 && slot_sig[armor_at] == 0xffffffff) {
        armor = FALSE; armor_pos = armor_at; armor_kind = VEH_MAGITEK; bset[armor_at] = &battle_sets[NUM_BATTLE_SETS - 1];
    }
    for (u16 j = 0; j < 4; j++) {
        if (slot_sig[j] != 0xffffffff || bset[j]) continue;
        if (armor) { armor = FALSE; armor_pos = j; armor_kind = VEH_MAGITEK; bset[j] = &battle_sets[NUM_BATTLE_SETS - 1]; continue; }
        if (obj_guest < NUM_OBJ_SLOTS) {
            const Obj *o = &obj[obj_guest];
            bset[j] = bs_find(o->gfx, slot_pal[(o->attr_top >> 1) & 7]);
            if (bset[j]) pos_obj[j] = obj_guest;
            break;
        }
    }
    memset(&pal_cur[PAL2 * 16], 0, 32 * 2);
    for (u16 k = 0; k < 4; k++) {
        if (bset[k] != was[k]) pal_unmod(bs_cram(k, 1), 7);
        if (bset[k]) for (u16 v = 1; v <= 7; v++) pal_cur[bs_cram(k, v)] = bset[k]->col[v - 1];
    }
}

u16 obj_legs_tile;
static const BattleSet *world_set;
static void world_build(void)
{
    positions_clear();
    const Obj *o = &obj[active[0]];
    world_set = bs_find(o->gfx, slot_pal[(o->attr_top >> 1) & 7]);
    bset[2] = bset[3] = world_set;
    if (world_set) pos_obj[2] = active[0];
    u16 *d = &pal_cur[PAL2 * 16];
    memset(d, 0, 16 * 2);
    if (world_set)
        for (u16 v = 1; v <= 7; v++) {
            u16 c = world_set->col[v - 1];
            d[v] = c;
            d[7 + v] = (((c >> 1) & 0x777) + 0x111) & 0xeee;
        }
    d[16 + UI_SHADOW] = UI_COL_BLACK; d[16 + UI_TEXT] = UI_COL_WHITE;
    d[16 + UI_GREY] = UI_COL_GREY; d[16 + UI_FILL] = UI_COL_FILL;
}

static void build_pals(bool keep)
{
    if (battle_pals) battle_build();
    else if (world_pals) world_build();
    else {
        positions_clear();
        memcpy(&pal_cur[PAL2 * 16], field_spr_pal, 32 * 2);
    }
    obj_pal_gen++;
    if (!keep) {
        for (u16 i = 0; i < NUM_OBJ; i++) obj[i].shown_pose = 0xff;
        veh_drop();
    }
    pal_changed();
}
void obj_build_pals(void) { build_pals(FALSE); }

static void status_cols_off(void)
{
    obj_pal_gen++;
    for (u16 k = 0; k < 4; k++) {
        skin_on[k] = FALSE; recol_on[k] = NULL;
        outline_on[k] = vanish_on[k] = imp_on[k] = FALSE;
        bs_built[k] = FALSE;
    }
}
void obj_battle_pals(void)
{
    armor_at = 0xff;
    battle_pals = TRUE;
    world_pals = FALSE;
    status_cols_off();
    fl_clear();
    obj_build_pals();
}

void obj_field_pals(void)
{
    battle_pals = world_pals = FALSE;
    obj_guest = OBJ_NONE;
    status_cols_off();
    fl_clear();
    obj_build_pals();
}

void obj_world_pals(void)
{
    battle_pals = FALSE;
    world_pals = TRUE;
    status_cols_off();
    fl_clear();
    obj_build_pals();
}

COLD_OS u32 obj_ff6_colours(u8 first, u8 last)
{
    u32 m = 0;
    if (last > 127) last = 127;
    if (FIELD_FIXED) {
        u32 keep = 0;
        bool edge = first == last && (first & 15) == 1;
        if (edge && first != 1) return 0;
        u16 seen[24], ns = 0;
        for (u16 i = 0; i < NUM_OBJ; i++) {
            const Obj *o = &obj[i];
            if ((o->flags & (OBJ_ENABLED | OBJ_VISIBLE)) != (OBJ_ENABLED | OBJ_VISIBLE)) continue;
            u8 s = (o->attr_top >> 1) & 7;
            u16 key = o->gfx << 8 | s, k;
            for (k = 0; k < ns && seen[k] != key; k++) ;
            if (k < ns) continue;
            if (ns < 24) seen[ns++] = key;
            const FieldLook *lk = field_look(o->gfx, slot_pal[s]);
            bool in = edge || (s >= (first >> 4) && s <= (last >> 4));
            u16 a = edge ? 1 : in && s == (first >> 4) ? first & 15 : 0, z = edge ? 1 : !in ? 0 : s == (last >> 4) ? last & 15 : 15;
            if (lk->gpal < 2) continue;
            u16 sh = lk->gpal == 3 ? 16 : 0;
            for (u16 c = 1; c < 16; c++) {
                u8 e = (lk->map[c >> 1] >> ((c & 1) * 4)) & 15;
                if (!e) continue;
                if (in && c >= a && c <= z) m |= 1ul << (sh + e);
                else if (!edge) keep |= 1ul << (sh + e);
            }
        }
        return m & ~keep;
    }
    for (u16 c = first; c <= last; c++) {
        u8 s = c >> 4, i = c & 15;
        if (!i) continue;
        for (u16 k = 0; k < 4; k++)
            if (bset[k] && pos_obj[k] < NUM_OBJ && ((obj[pos_obj[k]].attr_top >> 1) & 7) == s) {
                u8 v = bs_local(bset[k], i);
                if (v) m |= 1ul << ((k < 2 ? 16 : 0) + (k & 1 ? 7 : 0) + v);
            }
    }
    return m;
}
void obj_mod_outline_off(void) { }

void obj_set_pal_slot(u8 slot, u8 ff6pal)
{
    slot_pal[slot & 7] = ff6pal;
    for (u16 i = 0; i < NUM_OBJ; i++)
        if (((obj[i].attr_top >> 1) & 7) == (slot & 7)) obj[i].shown_pose = 0xff;
    veh_drop();
}

void obj_reset_pal_slots(void)
{
    fl_clear();
    for (u8 s = 0; s < 8; s++)
        if (slot_pal[s] != s) obj_set_pal_slot(s, s);
}

static const u8 *obj_lut(const Obj *o, u8 *pal)
{
    u8 slot = (o->attr_top >> 1) & 7;
    if (FIELD_FIXED) return field_lut(o->gfx, slot_pal[slot], pal);
    s16 k = bs_pos(obj_index(o));
    if (k >= 0) { *pal = k < 2 ? PAL3 : PAL2; bs_build(k); return pos_lut[k]; }
    return near_lut(slot, pal);
}

u8 pose_buf[6][192] __attribute__((aligned(4)));
static u8 now_buf[192] __attribute__((aligned(4)));
static const u8 *pc_l[6];
static u16 pc_gen[6], pc_frame[6];
static u8 pc_gfx[6], pc_pose[6], pc_next;
#define pc_drop(i) (pc_l[i] = NULL)
COLD_OS void obj_bufs_lent(void)
{
    fl_clear();
    for (u16 e = 0; e < 4; e++) near_key[e] = 0xff;
    for (u16 i = 0; i < 6; i++) pc_drop(i);
    lut_gen++;
}

#define SPEC_N 8
#define SPEC_BIG 0x80
typedef struct { u8 cell, gfx, pal, size, id; const u8 *lut; u16 tile, key; } SpecSlot;
static SpecSlot spec[SPEC_N];
static u8 nspec;
#define SPEC_SHOWN 0xa0
_Static_assert(SPEC_N <= 8, "SPEC_SHOWN | i");
static inline void spec_mark(Obj *o, const SpecSlot *q, u8 slot)
{
    if (q->key == 0xffff) return;
    o->shown_pose = SPEC_SHOWN | q->id; o->shown_gfx = o->gfx; o->shown_pal = slot;
}
static u16 spec_used, spec_need;
static const LampMap *lamps;
static bool lamps_in;

#define NRES 4
#define RES_CACHE 3
#define RES_STAND 0x07
u8 res_pi[16];
#define RES_TILE(pi, r) (T_BTL_RES + ((pi) * NRES + (r)) * 6)
_Static_assert(4 * NRES * 6 <= 96, "the party's pose block");
_Static_assert(BTL_FALLBACK_TILES == 5 * 6, "the fallback slots: btlanim.c's POOL_OBJ starts after them");
u8 res_key[4][NRES];
u8 res_pal[4][NRES], res_gfx[4][NRES];
u16 res_age[4][NRES], res_clk;
u8 pty_kept;
u8 res_off;

void obj_reset_vram(void)
{
    for (u16 i = 0; i < NUM_OBJ; i++) { obj[i].shown_pose = 0xff; obj[i].md_pal = PAL3; }
    memset(res_pi, 0xff, sizeof(res_pi));
    veh_forget();
    nspec = 0; spec_used = 0;
    lamps_in = FALSE;
}

#define SL_N 7
static const u8 *sl_lut[SL_N], *sl_loc[SL_N];
static u16 sl_gen[SL_N];
static u8 sl_tab[SL_N][64], sl_next;
extern void sheet3_compose_fast(u8 lut[64], const u8 ff6_lut[256], const u8 local[8]);
extern void sheet3_unpack_fast(const u8 lut[64], const u8 *src, u8 *dst, u32 tiles);
static const u8 *sheet_lut(const SpriteSheet *sh, const u8 *l)
{
    if (sh->bpp4 != 3) return l;
    const u32 *a = (const u32 *)sh->local_ff6;
    for (u16 k = 0; k < SL_N; k++)
        if (sl_lut[k] == l && sl_gen[k] == lut_gen) {
            const u32 *b = (const u32 *)sl_loc[k];
            if (a[0] == b[0] && a[1] == b[1]) return sl_tab[k];
        }
    u16 k = sl_next;
    sl_next = k == SL_N - 1 ? 0 : k + 1;
    sheet3_compose_fast(sl_tab[k], l, sh->local_ff6);
    sl_lut[k] = l; sl_loc[k] = sh->local_ff6; sl_gen[k] = lut_gen;
    return sl_tab[k];
}
static inline void sheet_conv(const SpriteSheet *sh, const u8 *l, const u8 *sl, u16 t, u8 *d)
{
    if (sh->bpp4 != 3) { sprpal_conv(l, sh->tiles + t * 32, d, 1); return; }
    bool small;
    const u8 *p = sheet_at(sh, t, &small);
    if (small) sheet3_unpack_fast(sl, p, d, 1); else sprpal_conv(l, p, d, 1);
}

static u16 spec_frames(const Obj *o) { static const u8 n[4] = { 1, 1, 2, 4 }; return (o->order & 0x20) ? n[(o->order >> 3) & 3] : 1; }
static u16 spec_size(const Obj *o) { return (o->move & 0x20) ? 16 : 4; }

static u8 ice_scene;
COLD_OS static u16 load_special(Obj *o)
{
    const SpriteSheet *sh = &sprite_sheets[o->gfx < NUM_SPRITE_GFX ? o->gfx : 0];
    u16 size = spec_size(o), nf = spec_frames(o), w = size == 16 ? 4 : 2;
    if (!sh->tiles) return 0xffff;
    while (nf > 1 && nf * size > sh->ntiles) nf >>= 1;
    if (sh->ntiles < size) return 0xffff;
    u8 cell = o->event & 0x7f, pal, slot = (o->attr_top >> 1) & 7;
    u16 key = FIELD_FIXED ? (u16)(o->gfx << 8 | slot_pal[slot]) : 0xffff;
    SpecSlot *q;
    if ((o->shown_pose & 0xf8) == SPEC_SHOWN && o->shown_gfx == o->gfx && o->shown_pal == slot &&
        (q = &spec[o->shown_pose & 7])->key == key && key != 0xffff && q->size >= nf * size) return q->tile;
    u8 big = size == 16 ? SPEC_BIG : 0;
    if (key != 0xffff)
        for (u16 i = 0; i < nspec; i++) {
            q = &spec[i];
            if (q->key == key && (q->cell & SPEC_BIG) == big && q->size >= nf * size) { o->md_pal = q->pal; spec_mark(o, q, slot); return q->tile; }
        }
    q = NULL;
    for (u16 i = 0; i < nspec; i++) if ((spec[i].cell & 0x7f) == cell) { q = &spec[i]; break; }
    const u8 *l = obj_lut(o, &pal);
    if (q && q->gfx == o->gfx && q->lut == l && q->pal == pal && (q->cell & SPEC_BIG) == big && q->size >= nf * size) {
        o->md_pal = pal; q->key = key; spec_mark(o, q, slot); return q->tile;
    }
    if (!q || q->size < nf * size) {
        u16 lim = (choco_own && choco_base == T_CHOCO) ? T_CHOCO : T_UI;
        if (o->gfx == ESPER_ICE_GFX) lim -= ESPER_ICE_TILES;
        if (T_MAP + map_tiles_end + spec_used + nf * size > lim) return 0xffff;
        if (!q) { if (nspec >= SPEC_N) return 0xffff; q = &spec[nspec]; q->id = nspec++; }
        q->tile = T_MAP + map_tiles_end + spec_used; q->size = nf * size;
        spec_used += nf * size;
    }
    if (q->key != 0xffff)
        for (u16 i = OBJ_NPC; i < OBJ_CAMERA; i++) if (obj[i].shown_pose == (SPEC_SHOWN | q->id)) obj[i].shown_pose = 0xff;
    q->cell = cell | big; q->gfx = o->gfx; q->lut = l; q->pal = pal; q->key = key;
    o->md_pal = pal;
    u8 *buf = (u8 *)pose_buf;
    for (u16 i = 0; i < 6; i++) pc_drop(i);
    const u8 *sl = sheet_lut(sh, l);
    u16 t0 = 0;
    if (o->gfx == ESPER_ICE_GFX) {
        ice_scene = 0;
        for (u16 i = 1; i < ESPER_ICES; i++) if (esper_ices[i].map == cur_map_id) ice_scene = i;
        t0 = ice_scene * 16;
    }
    for (u16 f = 0; f < nf; f++) {
        for (u16 k = 0; k < size; k++) {
            u16 t = sheet_tile(sh, t0 + f * size + (k % w) * w + k / w);
            if (t == 0xffff) memset(buf + k * 32, 0, 32); else sheet_conv(sh, l, sl, t, buf + k * 32);
        }
        VDP_loadTileData((const u32 *)buf, q->tile + f * size, size, DMA);
    }
    if (o->gfx == ESPER_ICE_GFX && q->tile + 16 + ESPER_ICE_TILES <= T_UI)
        VDP_loadTileData((const u32 *)esper_ices[ice_scene].tiles, q->tile + 16, ESPER_ICE_TILES, DMA);
    spec_mark(o, q, slot);
    return q->tile;
}

COLD_OS static void load_vehicle(u8 kind, u16 dst)
{
    bool wchoco = FALSE;
    const SpriteSheet *sh = &vehicle_sheets[kind == VEH_CHOCO ? VEHICLE_CHOCO : kind == VEH_WCHOCO ? VEHICLE_WORLD_CHOCO :
                                            kind == VEH_RAFT ? VEHICLE_RAFT : VEHICLE_MAGITEK];
    const u8 *l;
    u8 pal;
    if (kind == VEH_WCHOCO) { kind = VEH_CHOCO; wchoco = TRUE; }
    if (FIELD_FIXED && !wchoco)
        l = field_lut(kind == VEH_CHOCO ? 0xfe : kind == VEH_RAFT ? 0xfd : 0xff, kind == VEH_RAFT ? 11 : 7, &pal);
    else if (armor_pos != 0xff && armor_kind == kind && bset[armor_pos]) {
        bs_build(armor_pos);
        l = pos_lut[armor_pos];
        pal = armor_pos < 2 ? PAL3 : PAL2;
    } else l = near_lut(7, &pal);
    if (kind == VEH_CHOCO) choco_pal = pal; else armor_pal = pal;
    u16 k = dst == T_MAGITEK ? 0 : 1;
    u32 h = (u32)sh ^ pal;
    for (u16 i = 0; i < 16; i++) h = (h << 5 | h >> 27) ^ l[i];
    veh_stale &= ~(1 << k);
    bool same = k ? choco_own : magitek_loaded == (wchoco ? VEH_WCHOCO : kind);
    if (same && veh_hash[k] == h) return;
    veh_hash[k] = h;
    for (u16 t = 0; t < sh->ntiles; t += 6) {
        u16 n = sh->ntiles - t < 6 ? sh->ntiles - t : 6;
        sprpal_conv(l, sh->tiles + t * 32, now_buf, n);
        hud_quiet(12);
        SYS_disableInts();
        VDP_loadTileData((const u32 *)now_buf, dst + t, n, DMA);
        SYS_enableInts();
    }
    if (dst == T_MAGITEK) magitek_loaded = wchoco ? VEH_WCHOCO : kind; else choco_own = TRUE;
}
static void load_magitek(void) { if (magitek_loaded != VEH_MAGITEK || (veh_stale & 1)) load_vehicle(VEH_MAGITEK, T_MAGITEK); }
static void load_choco(void)
{
    if (!on_world && (T_MAP + map_tiles_end + spec_need <= T_CHOCO || (T_MAP + map_nown <= T_CHOCO && !spec_need && !spec_used))) {
        choco_base = T_CHOCO;
        if (!choco_own || (veh_stale & 2)) load_vehicle(VEH_CHOCO, T_CHOCO);
    } else {
        choco_base = T_MAGITEK;
        if (magitek_loaded != VEH_CHOCO || (veh_stale & 1)) load_vehicle(VEH_CHOCO, T_MAGITEK);
    }
}

HOT static bool load_pose_to(Obj *o, u16 bufi, u16 dst)
{
    BP_COUNT(BP_POSES);
    u8 pose = (o->frame & 0x80) ? (o->frame & 0x9f) : (o->frame & 0x3f);
    u8 g = pose_gfx(o);
    const SpriteSheet *sh = &sprite_sheets[g < NUM_SPRITE_GFX ? g : 0];
    extern const u8 btl_frame_tiles[32][6];
    const u8 *offs = (pose & 0x80) ? btl_frame_tiles[pose & 0x1f] : &sprite_frames[(pose < 0x3a ? pose : 0) * 6];
    static const u8 order[6] = { 0, 2, 1, 3, 4, 5 };
    u8 *d = bufi == 0xff ? now_buf : pose_buf[bufi];
    if (bufi != 0xff) { pc_drop(bufi); pc_frame[bufi] = game_frame; }
    const u8 *l = obj_lut(o, &o->md_pal);
    const u8 *sl = sheet_lut(sh, l);
    for (u16 k = 0; k < 6; k++, d += 32) {
        u16 t = sheet_tile(sh, offs[order[k]]);
        if (!sh->tiles || t == 0xffff) { memset(d, 0, 32); continue; }
        sheet_conv(sh, l, sl, t, d);
    }
    if (world_pals && obj_legs_tile && world_set && armor_pos == 0xff && pos_obj[2] == obj_index(o)) {
        static u8 legs[64] __attribute__((aligned(4)));
        const u8 *q = (bufi == 0xff ? now_buf : pose_buf[bufi]) + 4 * 32;
        for (u16 i = 0; i < 64; i++) {
            u8 b = q[i], h = b >> 4, l = b & 15;
            legs[i] = (h ? h + 7 : 0) << 4 | (l ? l + 7 : 0);
        }
        DMA_queueDma(DMA_VRAM, legs, obj_legs_tile * 32, 2 * 16, 2);
    }
    if (bufi == 0xff) {
        extern bool btl_curtain_on;
        if (btl_curtain_on) SYS_disableInts();
        VDP_loadTileData((const u32 *)now_buf, dst, 6, CPU);
        if (btl_curtain_on) SYS_enableInts();
        return TRUE;
    }
    return DMA_getQueueTransferSize() + 6 * 32 <= DMA_getMaxTransferSize() &&
           DMA_queueDma(DMA_VRAM, pose_buf[bufi], dst * 32, 6 * 16, 2);
}
static void load_pose(Obj *o, u16 bufi)
{
    if (!load_pose_to(o, bufi, T_OBJ + obj_index(o) * 6)) return;
    o->shown_pose = (o->frame & 0x80) ? (o->frame & 0x9f) : (o->frame & 0x3f);
    o->shown_pal = (o->attr_top >> 1) & 7;
    o->shown_gfx = o->gfx;
}

static bool load_pose_shared(Obj *o)
{
    if (o->frame & 0x80) {
        for (u16 i = 0; i < 6; i++) if (pc_frame[i] != game_frame) { load_pose(o, i); return TRUE; }
        return FALSE;
    }
    u8 pose = o->frame & 0x3f;
    u8 slot = (o->attr_top >> 1) & 7;
    u8 gfx = o->gfx < NUM_SPRITE_GFX ? o->gfx : 0;
    const u8 *l = obj_lut(o, &o->md_pal);
    const SpriteSheet *sh = &sprite_sheets[gfx];
    static const u8 order[6] = { 0, 2, 1, 3, 4, 5 };
    const u8 *offs = &sprite_frames[(pose < 0x3a ? pose : 0) * 6];
    u16 b = 0xff;
    for (u16 i = 0; i < 6; i++)
        if (pc_l[i] == l && pc_gen[i] == lut_gen && pc_gfx[i] == gfx && pc_pose[i] == pose) { b = i; break; }
    if (b == 0xff) {
        for (u16 n = 0, i = pc_next; n < 6; n++, i = i == 5 ? 0 : i + 1) {
            if (pc_frame[i] != game_frame) { b = i; pc_next = i == 5 ? 0 : i + 1; break; }
        }
        if (b == 0xff) return FALSE;
        const u8 *sl = sheet_lut(sh, l);
        u8 *d = pose_buf[b];
        for (u16 k = 0; k < 6; k++, d += 32) {
            u16 t = sheet_tile(sh, offs[order[k]]);
            if (!sh->tiles || t == 0xffff) { memset(d, 0, 32); continue; }
            sheet_conv(sh, l, sl, t, d);
        }
        pc_l[b] = l; pc_gen[b] = lut_gen; pc_gfx[b] = gfx; pc_pose[b] = pose;
    }
    if (DMA_getQueueTransferSize() + 6 * 32 > DMA_getMaxTransferSize() ||
        !DMA_queueDmaFast(DMA_VRAM, pose_buf[b], (T_OBJ + obj_index(o) * 6) * 32, 6 * 16, 2)) return FALSE;
    pc_frame[b] = game_frame;
    o->shown_pose = pose;
    o->shown_pal = slot;
    o->shown_gfx = o->gfx;
    return TRUE;
}

void obj_set_mapcell(Obj *o)
{
    o->mapcell = map_cell(OBJ_TX(o), OBJ_TY(o));
}

static inline bool obj_in_objmap(const Obj *o)
{
    return !(o->move & 0x80) && (o->spr & 0xe0) != 0x80 && !(o->order & 0xc0);
}

void obj_update_sprite_priority(Obj *o)
{
    o->attr_btm = (o->attr_btm & 0xcf) | 0x20;
    u8 z = prop1_cell(o->mapcell) & 7;
    o->z = z;
    o->attr_top = (o->attr_top & 0xcf) | (z >= 1 && z <= 3 ? 0x20 : 0x30);
}

static void fixed_priority(Obj *o)
{
    u8 lp = (o->spr >> 1) & 3;
    if (lp == 1) { o->attr_top |= 0x30; o->attr_btm = (o->attr_btm & 0xcf) | 0x20; }
    else if (lp == 2) { o->attr_top |= 0x30; o->attr_btm |= 0x30; }
    else { o->attr_top = (o->attr_top & 0xcf) | 0x20; o->attr_btm = (o->attr_btm & 0xcf) | 0x20; }
}

void obj_layer_after(Obj *o)
{
    if (o->spr & 0x06) { fixed_priority(o); obj_under_light(o); return; }
    u8 p = prop1_cell(o->mapcell);
    if (p == 0xf7 || (p & 4)) {
        o->attr_top = (o->attr_top & 0xcf) | 0x20;
        o->attr_btm = (o->attr_btm & 0xcf) | 0x20;
        return;
    }
    if (p & 0x08) o->attr_top |= 0x30;
    if (p & 0x10) o->attr_btm |= 0x30;
    obj_under_light(o);
}

void obj_layer_before(Obj *o, u8 p)
{
    if (o->spr & 0x06) { fixed_priority(o); obj_under_light(o); return; }
    if (p == 0xf7 || (p & 4)) {
        o->attr_top = (o->attr_top & 0xcf) | 0x20;
        o->attr_btm = (o->attr_btm & 0xcf) | 0x20;
        return;
    }
    if (!(p & 0x08)) o->attr_top = (o->attr_top & 0xcf) | 0x20;
    if (!(p & 0x10)) o->attr_btm = (o->attr_btm & 0xcf) | 0x20;
}

void obj_init_all(void)
{
    memset(obj, 0, sizeof(obj));
    for (u16 i = 0; i < NUM_OBJ; i++) {
        obj[i].shown_pose = 0xff;
        obj[i].next = obj[i].frame = 0x01;
        obj[i].facing = DIR_DOWN;
        obj[i].speed = 2;
        obj[i].attr_top = obj[i].attr_btm = 0x20;
    }
    for (u16 i = 0; i < 16; i++) obj[i].spr = (obj[i].spr & 0xf8) | 1;
    memset(char_flags, 0, sizeof(char_flags));
    party_slot[0] = party_slot[1] = party_slot[2] = party_slot[3] = OBJ_NONE;
    cur_party = 1;
    nactive = 0;
}

#define ACTIVE_TURN(i) for (u16 i = (game_frame & 3) * 6, _e = i + 6; i < nactive; \
                            i = i >= _e ? i + 4 : i + 1 == _e ? 24 + (game_frame & 3) : i + 1)

HOT void obj_sort(void)
{
    u8 n = 0;
    for (u16 s = 0; s < 4; s++) {
        u8 k = party_slot[s];
        if (k == OBJ_NONE) continue;
        Obj *o = &obj[k];
        if (!(o->flags & OBJ_ENABLED)) {
            for (u16 t = s; t < 4; t++) party_slot[t] = OBJ_NONE;
            break;
        }
        if ((o->flags & 7) != cur_party) continue;
        o->map = cur_map_id;
        active[n++] = k;
    }
    for (u16 i = 0; i < 16; i++) {
        if (i == party_slot[0] || i == party_slot[1] || i == party_slot[2] || i == party_slot[3]) continue;
        Obj *o = &obj[i];
        if (!(o->flags & OBJ_ENABLED) || (o->flags & 7) != cur_party) continue;
        o->map = cur_map_id;
        active[n++] = i;
    }
    active[n++] = OBJ_CAMERA;
    for (u16 i = 0; i < 16; i++) {
        Obj *o = &obj[i];
        if (!(o->flags & OBJ_ENABLED)) continue;
        u8 pty = o->flags & 7;
        if (pty == cur_party) continue;
        if (pty && o->map != cur_map_id) continue;
        active[n++] = i;
    }
    for (u16 i = OBJ_NPC; i < OBJ_CAMERA; i++)
        if (obj[i].flags & OBJ_ENABLED) active[n++] = i;
    nactive = n;
    sort_pending = FALSE;
}

COLD_OS void obj_init_npcs(void)
{
    if (cur_map_id == 7 && switch_on(0x7d) && !switch_on(0x9d) && !switch_on(0x176))
        for (u16 sw = 0x477; sw <= 0x484; sw++) switch_set(sw, FALSE);
    for (u16 i = OBJ_NPC; i < OBJ_CAMERA; i++) {
        memset(&obj[i], 0, sizeof(Obj));
        obj[i].shown_pose = 0xff;
    }
    for (u16 k = 0; k < cur->nnpc && k < 32; k++) {
        const u8 *r = &cur->npc[k * 9];
        Obj *o = &obj[OBJ_NPC + k];
        o->event = r[0] | (r[1] << 8) | ((u32)(r[2] & 3) << 16);
        o->attr_top = o->attr_btm = (r[2] & 0x1c) >> 1;
        o->move = (r[2] & 0x20) << 2;
        u16 sw = (r[2] | (r[3] << 8)) >> 6;
        o->flags = switch_on(0x300 + sw) ? 0xc0 : 0;
        if (cur_map_id == 10 && switch_on(0x1cc) && !(r[4] & 0x7f)) o->flags = 0;
        o->spr = r[4] & 0x80;
        o->x = (s32)((r[4] & 0x7f) * 16) << 8;
        o->y = (s32)((r[5] & 0x3f) * 16) << 8;
        o->speed = r[5] >> 6;
        o->actor = o->gfx = r[6];
        o->move |= r[7] & 0x0f;
        o->order = (r[7] & 0x30) << 2;
        o->spr |= (r[7] & 0xc0) >> 1;
        o->facing = r[8] & 3;
        o->next = o->frame = obj_stop_frame[o->facing];
        o->move |= (r[8] & 0x04) << 3;
        o->spr = (o->spr & 0xf9) | ((r[8] & 0x18) >> 2);
        if (r[8] & 0xe0) o->order |= ((r[8] & 0xe0) >> 5) | ((r[8] & 3) << 3) | 0x20;
        o->map = cur_map_id;
        if ((o->spr & 0xe0) == 0x80) o->move |= 0x10;
        o->spr |= 1;
        obj_set_mapcell(o);
        obj_update_sprite_priority(o);
    }
    spec_need = 0;
    for (u16 k = 0; k < cur->nnpc && k < 32; k++) {
        const Obj *o = &obj[OBJ_NPC + k];
        if ((o->spr & 0xe0) != 0x80) continue;
        u16 n = spec_frames(o) * spec_size(o);
        bool seen = FALSE;
        for (u16 j = 0; j < k; j++) {
            const Obj *p = &obj[OBJ_NPC + j];
            if ((p->spr & 0xe0) == 0x80 && (p->event & 0x7f) == (o->event & 0x7f)) seen = TRUE;
        }
        if (!seen) spec_need += n;
    }
    for (lamps = lamp_maps; lamps->map != cur_map_id; lamps++) if (lamps->map == 0xffff) { lamps = NULL; break; }
    if (lamps) spec_need += LAMP_TILES;
    lamps_in = FALSE;
    obj_sort();
}

void obj_init_player(void)
{
    Obj *p = player();
    if (!(next_facing & 0x80)) {
        p->facing = next_facing & 3;
        p->frame = p->next = obj_stop_frame[p->facing];
    }
    p->mdir = p->steps = 0;
    p->vx = p->vy = 0;
    p->speed = 2;
}

void obj_init_npc_map(void)
{
    u8 pl = PLAYER_OBJ;
    for (u16 i = 0; i < OBJ_CAMERA; i++) {
        Obj *o = &obj[i];
        if (i == pl || o->map != cur_map_id || !(o->flags & OBJ_VISIBLE) || !obj_in_objmap(o)) continue;
        obj_set_mapcell(o);
        objmap[o->mapcell] = i * 2;
    }
    Obj *p = player();
    obj_set_mapcell(p);
    if (!((prop1_cell(p->mapcell) & 4) && p->z == 2)) objmap[p->mapcell] = pl * 2;
}

void obj_calc_move(Obj *o)
{
    u8 d = o->mdir;
    if (!d) { o->vx = o->vy = 0; return; }
    u16 m = move_mult[o->speed < 6 ? o->speed : 2];
    o->vx = move_rate_x[d - 1] * (s16)m;
    o->vy = move_rate_y[d - 1] * (s16)m;
}

extern u8 tile_b8, tile_b9;
void obj_update_frame(Obj *o)
{
    if (o->order & 0x20) {
        u8 speed = (o->spr >> 5) & 3;
        u16 t = game_frame >> (2 + speed);
        u8 add = 0;
        switch ((o->order >> 3) & 3) {
        case 0: add = 0; break;
        case 1: add = (t & 1) ? 0x40 : 0; break;
        case 2: add = t & 1; break;
        default: add = t & 3; break;
        }
        o->next = obj_special_frame[o->order & 7] + add;
        return;
    }
    u8 f = o->facing;
    if (o == player() && tile_b9 != 0xff && (tile_b9 & 0x40)) f = 0;
    f <<= 2;
    u8 veh = o->spr & 0x60;
    if (veh) {
        if (veh == 0x60) { o->next = obj_move_frame[f]; return; }
        u8 step = 0;
        if (o->vx) step = OBJ_PX(o) >> 3;
        else if (o->vy) step = OBJ_PY(o) >> 3;
        o->next = obj_vehicle_frame[(step & 3) + f];
        return;
    }
    if (!(o->spr & 1)) return;
    u8 step;
    if (o == player() && (tile_b8 & 0xc0) && o->vx && o->vy) step = game_frame >> 2;
    else if (o->vx) step = OBJ_PX(o) >> 3;
    else if (o->vy) step = OBJ_PY(o) >> 3;
    else return;
    o->next = obj_move_frame[(step & 3) + f];
}

typedef struct {
    Obj *obj; const u8 *active; u16 n;
    u16 gframe; Obj *player;
    u8 b8, b9;
    const u8 *mframe, *vframe, *sframe, *jtbl;
} MoveCtx;
_Static_assert(__builtin_offsetof(MoveCtx, gframe) == 10 && __builtin_offsetof(MoveCtx, player) == 12 &&
               __builtin_offsetof(MoveCtx, b8) == 16 && __builtin_offsetof(MoveCtx, mframe) == 18 &&
               __builtin_offsetof(MoveCtx, jtbl) == 30, "obj_move.s: MoveCtx");
_Static_assert(__builtin_offsetof(Obj, vx) == 12 && __builtin_offsetof(Obj, vy) == 14 && __builtin_offsetof(Obj, next) == 18 &&
               __builtin_offsetof(Obj, facing) == 24 && __builtin_offsetof(Obj, jump) == 33, "obj_move.s: Obj");
extern void obj_move_loop(const MoveCtx *c);
void obj_move_all(void)
{
    MoveCtx c = { obj, active, nactive, (u16)game_frame, player(), tile_b8, tile_b9,
                  obj_move_frame, obj_vehicle_frame, obj_special_frame, jump_tbl };
    obj_move_loop(&c);
}

static void npc_move_rand(Obj *o)
{
    u8 d = (field_rand() & 3) + 1;
    s16 tx = OBJ_TX(o) + adj_x[d], ty = OBJ_TY(o) + adj_y[d];
    u16 c = map_cell(tx, ty);
    if (objmap[c] != 0xff) goto stop;
    u8 p1 = prop1_cell(c), p2 = md->tileprop[256 + orig_tile(tx, ty)];
    if (!(p2 & 0x80)) goto stop;
    if (o->z == 1) {
        if ((p1 & 7) != 1 && (p1 & 7) != 4) goto stop;
    } else if ((p1 & 7) != 2) goto stop;
    obj_layer_before(o, p1);
    objmap[c] = obj_index(o) * 2;
    o->mdir = d;
    o->facing = d - 1;
    obj_calc_move(o);
    return;
stop:
    o->vx = o->vy = 0;
}

static bool exec_obj_cmd(Obj *o)
{
    const u8 *p = &ff6_event[o->script];
    u8 c = p[0];
    if (c < 0x80) {
        o->next = c;
        o->script++;
        return TRUE;
    }
    if (c < 0xa0) {
        u8 v = c - 0x80;
        o->facing = v & 3;
        o->mdir = (v & 3) + 1;
        o->steps = (v >> 2) + 1;
        o->script++;
        return FALSE;
    }
    if (c < 0xb0) {
        u8 v = c - 0x9c;
        o->mdir = v + 1;
        o->facing = move_facing[v];
        o->steps = 1;
        o->script++;
        return FALSE;
    }
    if (c >= 0xc0 && c <= 0xc5) { o->speed = c - 0xc0; o->script++; return TRUE; }
    switch (c) {
    case 0xc6: o->spr |= 1; o->script++; return TRUE;
    case 0xc7: o->spr &= ~1; o->script++; return TRUE;
    case 0xc8: o->spr = (o->spr & 0xf9) | ((p[1] & 3) << 1); o->script += 2; return TRUE;
    case 0xc9: o->spr |= p[1] & 0xe0; o->script += 2; return TRUE;
    case 0xcc: case 0xcd: case 0xce: case 0xcf:
        o->facing = c - 0xcc;
        o->next = obj_stop_frame[o->facing];
        o->script++;
        return TRUE;
    case 0xd0:
        if (!(o->flags & OBJ_VISIBLE)) {
            o->flags |= OBJ_VISIBLE;
            o->spr &= 0xf9;
            o->attr_top = (o->attr_top & 0xcf) | 0x20;
            o->attr_btm = (o->attr_btm & 0xcf) | 0x20;
            u8 k = obj_index(o);
            if (k < 16) char_flags[k] |= 0x80;
        }
        o->script++;
        return TRUE;
    case 0xd1: {
        o->flags &= 0x7f;
        o->move_saved = 0;
        o->move &= 0xf0;
        if (objmap[o->mapcell] == obj_index(o) * 2) objmap[o->mapcell] = 0xff;
        u8 k = obj_index(o);
        if (k < 16) char_flags[k] &= 0x7f;
        o->script++;
        return TRUE;
    }
    case 0xd5:
        if (objmap[o->mapcell] == obj_index(o) * 2) objmap[o->mapcell] = 0xff;
        o->x = (s32)(p[1] * 16) << 8;
        o->y = (s32)(p[2] * 16) << 8;
        obj_set_mapcell(o);
        obj_update_sprite_priority(o);
        o->script += 3;
        return FALSE;
    case 0xd7: {
        if (objmap[o->mapcell] == obj_index(o) * 2) objmap[o->mapcell] = 0xff;
        Obj *pl = player();
        o->x = pl->x & ~0xff;
        o->y = pl->y & ~0xff;
        obj_set_mapcell(o);
        obj_update_sprite_priority(o);
        o->script++;
        return FALSE;
    }
    case 0xdc: o->jump = 0x0f; o->script++; return TRUE;
    case 0xdd: o->jump = 0x5f; o->script++; return TRUE;
    case 0xe0:
        o->vx = o->vy = 0;
        if (o == &obj[OBJ_CAMERA] || o == player()) update_scroll_rate(o);
        o->wait = p[1];
        o->script += 2;
        return FALSE;
    case 0xe1: case 0xe2: case 0xe3: switch_set((c - 0xe1) * 256 + p[1], TRUE); o->script += 2; return TRUE;
    case 0xe4: case 0xe5: case 0xe6: switch_set((c - 0xe4) * 256 + p[1], FALSE); o->script += 2; return TRUE;
    case 0xf9:
        if (!collision_pending && !event_running()) {
            event_start(p[1] | (p[2] << 8) | ((u32)p[3] << 16));
            o->script += 4;
        }
        return FALSE;
    case 0xfa: if (field_rand() & 0x80) { o->script -= p[1]; return TRUE; } o->script += 2; return TRUE;
    case 0xfb: if (field_rand() & 0x80) { o->script += p[1]; return TRUE; } o->script += 2; return TRUE;
    case 0xfc: o->script -= p[1]; return TRUE;
    case 0xfd: o->script += p[1]; return TRUE;
    default:
        o->script = 0;
        o->move &= 0xf0;
        o->vx = o->vy = 0;
        if (o == &obj[OBJ_CAMERA] || o == player()) update_scroll_rate(o);
        return FALSE;
    }
}

static void exec_obj_script(Obj *o)
{
    if (o->wait) { o->wait--; return; }
    if (o->steps && o->mdir) {
        if (o != &obj[OBJ_CAMERA] && o->mdir < 5) {
            obj_set_mapcell(o);
            u16 c = map_cell(OBJ_TX(o) + adj_x[o->mdir], OBJ_TY(o) + adj_y[o->mdir]);
            if (!(o->move & 0x80)) {
                if (!(o->move & 0x10) && objmap[c] != 0xff) {
                    o->vx = o->vy = 0;
                    if (o == player()) update_scroll_rate(o);
                    return;
                }
                if ((o->spr & 0xe0) != 0x80 && !(o->order & 0xc0)) {
                    objmap[c] = obj_index(o) * 2;
                    obj_layer_before(o, prop1_cell(c));
                }
            }
        }
        obj_calc_move(o);
        if (o == &obj[OBJ_CAMERA] || o == player()) update_scroll_rate(o);
        o->steps--;
        return;
    }
    for (u16 guard = 0; guard < 64 && o->script; guard++)
        if (!exec_obj_cmd(o)) {
            if (o->steps && o->mdir && o->script && (o->move & 0x0f) == MOVE_SCRIPT) exec_obj_script(o);
            return;
        }
}

static void update_active(Obj *o)
{
    o->vx = o->vy = 0;
    if (event_running() || dlg_state != DLG_CLOSED) return;
    if (o == player() && (o->flags & 7) == cur_party) {
        o->move = (o->move & 0xf0) | MOVE_USER;
        return;
    }
    u8 t = o->move_saved & 0x0f;
    if (t == MOVE_USER) t = MOVE_NONE;
    o->move = (o->move & 0xf0) | t;
    if (!(o->move & 0x20)) {
        o->facing = (o->spr >> 3) & 3;
        o->next = obj_stop_frame[o->facing];
    }
}

void obj_update_actions(void)
{
    ACTIVE_TURN(i) {
        u8 k = active[i];
        Obj *o = &obj[k];
        if (!OBJ_ON_TILE(o)) continue;
        if (k != OBJ_CAMERA && obj_in_objmap(o)) {
            if (objmap[o->mapcell] == k * 2) objmap[o->mapcell] = 0xff;
            if (o->flags & OBJ_VISIBLE) {
                obj_set_mapcell(o);
                o->z = prop1_cell(o->mapcell) & 3;
                bool skip = (i == 0 && OBJ_TYPE(o) == MOVE_USER && (prop1_cell(o->mapcell) & 4) && o->z == 2);
                if (!skip) objmap[o->mapcell] = k * 2;
            }
        }
        if (k != OBJ_CAMERA && (o->move & 0x80 || (o->spr & 0xe0) == 0x80 || (o->order & 0xc0) || (o->flags & OBJ_VISIBLE))) {
            obj_set_mapcell(o);
            if (!(i == 0 && OBJ_TYPE(o) == MOVE_USER)) obj_layer_after(o);
            if (obj_check_collisions(o)) continue;
        }
        switch (OBJ_TYPE(o)) {
        case MOVE_SCRIPT: exec_obj_script(o); break;
        case MOVE_USER: if (!user_control_off) update_player_movement(o); break;
        case MOVE_RANDOM: if (!event_running()) npc_move_rand(o); break;
        case MOVE_ACTIVE: update_active(o); break;
        default: if (i == 0) update_active(o); break;
        }
    }
}

u8 coll_npc, coll_char, coll_dir;
bool obj_check_collisions(Obj *o)
{
    if (!(o->move & 0x40) || event_running() || map_load_pending || collision_pending) return FALSE;
    if (obj_index(o) < OBJ_NPC) return FALSE;
    s16 tx = OBJ_TX(o), ty = OBJ_TY(o);
    static const s8 cx[4] = { 0, 1, 0, -1 }, cy[4] = { -1, 0, 1, 0 };
    for (u16 d = 0; d < 4; d++) {
        u8 m = objmap[map_cell(tx + cx[d], ty + cy[d])];
        if (m < 0x20) {
            coll_npc = obj_index(o);
            coll_char = m >> 1;
            coll_dir = d;
            collision_pending = TRUE;
            return TRUE;
        }
    }
    return FALSE;
}

s16 coll_scroll_x, coll_scroll_y;
bool coll_scrolling;

void update_collision_scroll(void)
{
    if (!collision_pending) return;
    Obj *p = player();
    if (!OBJ_ON_TILE(p)) return;
    collision_pending = FALSE;
    Obj *c = &obj[coll_char], *n = &obj[coll_npc];
    s16 cx = (s16)(bgs[0].pos_x >> 12) + 7, cy = (s16)(bgs[0].pos_y >> 12) + 7;
    s16 dx = OBJ_TX(c) - cx, dy = OBJ_TY(c) - cy, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    bool scroll = ax >= 2 || ay >= 2;
    p->vx = p->vy = 0;
    for (u16 i = 0; i < 3; i++) bgs[i].mspd_x = bgs[i].mspd_y = 0;
    if (scroll) {
        s16 sx = ax > ay ? 0x200 : (s16)divu((u32)ax << 9, ay), sy = ax > ay ? (s16)divu((u32)ay << 9, ax) : 0x200;
        if (dx < 0) sx = -sx;
        if (dy < 0) sy = -sy;
        for (u16 i = 0; i < 3; i++) { bgs[i].espd_x = sx; bgs[i].espd_y = sy; bgs[i].mspd_x = bgs[i].mspd_y = 0; }
        coll_scroll_x = OBJ_TX(c);
        coll_scroll_y = OBJ_TY(c);
        coll_scrolling = TRUE;
    }
    c->spr = (c->spr & 0xe7) | (c->facing << 3);
    c->facing = (coll_dir + 2) & 3;
    c->next = obj_stop_frame[c->facing];
    extern u8 default_party;
    default_party = cur_party;
    cur_party = c->flags & 7;
    c->move = (c->move & 0xf0) | MOVE_ACTIVE;
    c->move_saved = c->move;
    party_slot[1] = party_slot[2] = party_slot[3] = OBJ_NONE;
    n->wait = 0;
    n->facing = coll_dir;
    n->next = obj_stop_frame[coll_dir];
    n->move_saved = n->move;
    n->move = (n->move & 0xf0) | MOVE_ACTIVE;
    event_start(n->event);
    p = player();
    p->move_saved = p->move;
    p->move = (p->move & 0xf0) | MOVE_ACTIVE;
    if (scroll) ev.wait_flags |= 0x20;
    sort_pending = TRUE;
    close_title();
}

typedef struct { s16 x, y; u16 attr; u8 size; } Spr;
_Static_assert(160 * sizeof(Spr) == SPR_LISTS && SPR_LISTS <= ARENA_SIZE - 1109, "the draw lists in the arena");
#define spr_high ((Spr *)arena)
#define spr_top  (spr_high + 32)
#define spr_btm  (spr_top + 48)
#define spr_low  (spr_btm + 48)
static u8 nhigh, ntop, nbtm, nlow;
static Spr party_spr[2];
#define party_top party_spr[0]
#define party_btm party_spr[1]
static bool party_drawn;

HOT static s16 wrap_x(s16 x)
{
    x -= cam_x();
    if (!cur->width) { s16 k = WRAP_K(md->w1); x = ((x + k) & (md->w1 * 16 - 1)) - k; }
    return x;
}
HOT static s16 wrap_y(s16 y)
{
    y -= cam_y();
    if (!cur->height) { s16 k = WRAP_K(md->h1); y = ((y + k) & (md->h1 * 16 - 1)) - k; }
    return y;
}

static u16 attr_of(const Obj *o, u8 a, u16 tile, bool flip)
{
    return TILE_ATTR_FULL(o->md_pal, (a & 0x30) == 0x30, 0, flip, tile);
}

typedef struct { s8 dx, dy; u8 kind, size; u16 attr; } VehP;
extern Spr *veh_put(const VehP *p, Spr *top, Spr *btm, u16 x, u16 y, u16 veh, u16 rider, u16 norider);
static const VehP tek_t[16][6] = {
    { { 0, -24, 0, 5, 0x018 }, { 16, -24, 0, 5, 0x818 }, { 8, -30, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x01c }, { 16, -8, 2, 5, 0x81c } },
    { { 0, -24, 0, 5, 0x020 }, { 16, -24, 0, 5, 0x828 }, { 8, -29, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x024 }, { 16, -8, 2, 5, 0x82c } },
    { { 0, -24, 0, 5, 0x018 }, { 16, -24, 0, 5, 0x818 }, { 8, -30, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x01c }, { 16, -8, 2, 5, 0x81c } },
    { { 0, -24, 0, 5, 0x028 }, { 16, -24, 0, 5, 0x820 }, { 8, -29, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x02c }, { 16, -8, 2, 5, 0x824 } },
    { { 0, -24, 0, 5, 0x834 }, { 16, -24, 0, 5, 0x830 }, { 8, -30, 1, 5, 0x800 }, { 0, -8, 2, 5, 0x83c }, { 16, -8, 2, 5, 0x838 } },
    { { 0, -24, 0, 5, 0x844 }, { 16, -24, 0, 5, 0x840 }, { 8, -29, 1, 5, 0x800 }, { 0, -8, 2, 5, 0x84c }, { 16, -8, 2, 5, 0x848 } },
    { { 0, -24, 0, 5, 0x834 }, { 16, -24, 0, 5, 0x830 }, { 8, -30, 1, 5, 0x800 }, { 0, -8, 2, 5, 0x83c }, { 16, -8, 2, 5, 0x838 } },
    { { 0, -24, 0, 5, 0x854 }, { 16, -24, 0, 5, 0x850 }, { 8, -29, 1, 5, 0x800 }, { 0, -8, 2, 5, 0x85c }, { 16, -8, 2, 5, 0x858 } },
    { { 0, -24, 0, 5, 0x000 }, { 16, -24, 0, 5, 0x800 }, { 8, -30, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x004 }, { 16, -8, 2, 5, 0x804 } },
    { { 0, -24, 0, 5, 0x008 }, { 16, -24, 0, 5, 0x810 }, { 8, -29, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x00c }, { 16, -8, 2, 5, 0x814 } },
    { { 0, -24, 0, 5, 0x000 }, { 16, -24, 0, 5, 0x800 }, { 8, -30, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x004 }, { 16, -8, 2, 5, 0x804 } },
    { { 0, -24, 0, 5, 0x010 }, { 16, -24, 0, 5, 0x808 }, { 8, -29, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x014 }, { 16, -8, 2, 5, 0x80c } },
    { { 0, -24, 0, 5, 0x030 }, { 16, -24, 0, 5, 0x034 }, { 8, -30, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x038 }, { 16, -8, 2, 5, 0x03c } },
    { { 0, -24, 0, 5, 0x040 }, { 16, -24, 0, 5, 0x044 }, { 8, -29, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x048 }, { 16, -8, 2, 5, 0x04c } },
    { { 0, -24, 0, 5, 0x030 }, { 16, -24, 0, 5, 0x034 }, { 8, -30, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x038 }, { 16, -8, 2, 5, 0x03c } },
    { { 0, -24, 0, 5, 0x050 }, { 16, -24, 0, 5, 0x054 }, { 8, -29, 1, 5, 0x000 }, { 0, -8, 2, 5, 0x058 }, { 16, -8, 2, 5, 0x05c } },
};
static const VehP choco_t[16][7] = {
    { { 0, -24, 0, 5, 0x018 }, { 0, -28, 1, 5, 0x000 }, { 0, -15, 0, 5, 0x014 }, { 0, -8, 2, 5, 0x01c } },
    { { 0, -24, 0, 5, 0x020 }, { 0, -27, 1, 5, 0x000 }, { 1, -14, 0, 5, 0x814 }, { 0, -8, 2, 5, 0x024 } },
    { { 0, -24, 0, 5, 0x018 }, { 0, -28, 1, 5, 0x000 }, { 0, -15, 0, 5, 0x014 }, { 0, -8, 2, 5, 0x01c } },
    { { 0, -24, 0, 5, 0x820 }, { 0, -27, 1, 5, 0x000 }, { -1, -14, 0, 5, 0x814 }, { 0, -8, 2, 5, 0x824 } },
    { { 8, -24, 0, 5, 0x828 }, { -3, -12, 1, 4, 0x804 }, { -3, -28, 1, 5, 0x800 }, { -8, -24, 2, 5, 0x830 }, { -8, -8, 2, 5, 0x834 }, { 8, -8, 2, 5, 0x82c } },
    { { 8, -24, 0, 5, 0x838 }, { -3, -13, 1, 4, 0x804 }, { -3, -29, 1, 5, 0x800 }, { -8, -24, 2, 5, 0x840 }, { -8, -8, 2, 5, 0x844 }, { 8, -8, 2, 5, 0x83c } },
    { { 8, -24, 0, 5, 0x828 }, { -3, -12, 1, 4, 0x804 }, { -3, -28, 1, 5, 0x800 }, { -8, -24, 2, 5, 0x830 }, { -8, -8, 2, 5, 0x834 }, { 8, -8, 2, 5, 0x82c } },
    { { 8, -24, 0, 5, 0x848 }, { -3, -13, 1, 4, 0x804 }, { -3, -29, 1, 5, 0x800 }, { -8, -24, 2, 5, 0x850 }, { -8, -8, 2, 5, 0x854 }, { 8, -8, 2, 5, 0x84c } },
    { { 0, -24, 0, 5, 0x004 }, { 0, -29, 1, 5, 0x000 }, { 0, -17, 0, 5, 0x000 }, { 0, -8, 2, 5, 0x008 } },
    { { 0, -24, 0, 5, 0x00c }, { 0, -27, 1, 5, 0x000 }, { 1, -16, 0, 5, 0x000 }, { 0, -8, 2, 5, 0x010 } },
    { { 0, -24, 0, 5, 0x004 }, { 0, -29, 1, 5, 0x000 }, { 0, -17, 0, 5, 0x000 }, { 0, -8, 2, 5, 0x008 } },
    { { 0, -24, 0, 5, 0x80c }, { 0, -27, 1, 5, 0x000 }, { -1, -16, 0, 5, 0x000 }, { 0, -8, 2, 5, 0x810 } },
    { { 8, -24, 0, 5, 0x030 }, { 3, -12, 1, 4, 0x004 }, { 3, -28, 1, 5, 0x000 }, { -8, -24, 2, 5, 0x028 }, { -8, -8, 2, 5, 0x02c }, { 8, -8, 2, 5, 0x034 } },
    { { 8, -24, 0, 5, 0x040 }, { 3, -13, 1, 4, 0x004 }, { 3, -29, 1, 5, 0x000 }, { -8, -24, 2, 5, 0x038 }, { -8, -8, 2, 5, 0x03c }, { 8, -8, 2, 5, 0x044 } },
    { { 8, -24, 0, 5, 0x030 }, { 3, -12, 1, 4, 0x004 }, { 3, -28, 1, 5, 0x000 }, { -8, -24, 2, 5, 0x028 }, { -8, -8, 2, 5, 0x02c }, { 8, -8, 2, 5, 0x034 } },
    { { 8, -24, 0, 5, 0x050 }, { 3, -13, 1, 4, 0x004 }, { 3, -29, 1, 5, 0x000 }, { -8, -24, 2, 5, 0x048 }, { -8, -8, 2, 5, 0x04c }, { 8, -8, 2, 5, 0x054 } },
};
HOT static void veh_draw(const Obj *o, const VehP *p, u16 nb, s16 x, s16 y, u16 veh)
{
    if (ntop + 3 > 48 || nbtm + nb > 48) return;
    ntop = ((u8 *)veh_put(p, spr_top + ntop, spr_btm + nbtm, x, y, veh,
                          TILE_ATTR_FULL(o->md_pal, 0, 0, 0, T_OBJ + obj_index(o) * 6), !(o->spr & 0x80)) - (u8 *)spr_top) >> 3;
    nbtm += nb;
}

static void draw_magitek(Obj *o)
{
    s16 x = OBJ_PX(o) - cam_x() - 8;
    if (!cur->width) { s16 k = WRAP_K(md->w1); x = ((x + k) & (md->w1 * 16 - 1)) - k; }
    s16 y = wrap_y(OBJ_PY(o));
    if (x <= -32 || x >= 256 || y <= -16 || y >= 256) return;
    load_magitek();
    veh_draw(o, tek_t[o->facing * 4 + (((o->vx ? OBJ_PX(o) : OBJ_PY(o)) >> 3) & 3)], 2, x, y, TILE_ATTR_FULL(armor_pal, 0, 0, 0, T_MAGITEK));
}

static void draw_raft(Obj *o)
{
    s16 X0 = wrap_x(OBJ_PX(o)), Y0 = wrap_y(OBJ_PY(o));
    if (X0 <= -40 || X0 >= 256 + 8 || Y0 <= -8 || Y0 >= 256) return;
    if (magitek_loaded != VEH_RAFT || (veh_stale & 1)) load_vehicle(VEH_RAFT, T_MAGITEK);
    static const u8 tl[4] = { 0, 4, 0, 4 }, tr[4] = { 2, 6, 2, 6 }, bl[4] = { 1, 5, 1, 5 }, br[4] = { 3, 7, 3, 7 };
    u8 f = o->facing & 3;
    #define RAFT(p) TILE_ATTR_FULL(armor_pal, 0, 0, 0, T_MAGITEK + (p) * 4)
    s16 x1e = X0 - 8, x20 = X0 + 16 - 8, y26 = Y0 - 9 + 1, y24 = y26 - 16, y22 = y24 - 8;
    if (ntop + 3 > 48 || nbtm + 3 > 48) return;
    spr_top[ntop++] = (Spr) { x1e, y24, RAFT(tl[f]), SPRITE_SIZE(2, 2) };
    if (o->spr & 0x80) {
        u16 t = T_OBJ + obj_index(o) * 6;
        bool flip = f == DIR_RIGHT;
        spr_top[ntop++] = (Spr) { X0, y22 + 16, TILE_ATTR_FULL(o->md_pal, 0, 0, flip, t + 4), SPRITE_SIZE(2, 1) };
        spr_top[ntop++] = (Spr) { X0, y22, TILE_ATTR_FULL(o->md_pal, 0, 0, flip, t), SPRITE_SIZE(2, 2) };
    }
    spr_btm[nbtm++] = (Spr) { x20, y26, RAFT(br[f]), SPRITE_SIZE(2, 2) };
    spr_btm[nbtm++] = (Spr) { x1e, y26, RAFT(bl[f]), SPRITE_SIZE(2, 2) };
    spr_btm[nbtm++] = (Spr) { x20, y24, RAFT(tr[f]), SPRITE_SIZE(2, 2) };
    #undef RAFT
}

static void draw_choco(Obj *o)
{
    s16 X0 = wrap_x(OBJ_PX(o)), Y0 = wrap_y(OBJ_PY(o)) - o->jump_y;
    if (X0 <= -40 || X0 >= 256 + 8 || Y0 <= -8 || Y0 >= 256) return;
    load_choco();
    veh_draw(o, choco_t[o->facing * 4 + (((o->vx ? OBJ_PX(o) : OBJ_PY(o)) >> 3) & 3)], o->facing & 1 ? 3 : 1, X0, Y0, TILE_ATTR_FULL(choco_pal, 0, 0, 0, choco_base));
}

u16 obj_put_world_choco(Obj *o, s16 X0, s16 Y0, u16 n, u8 step)
{
    if (magitek_loaded != VEH_WCHOCO || (veh_stale & 1)) load_vehicle(VEH_WCHOCO, T_MAGITEK);
    static const u8 fk[4] = { 0, 1, 0, 2 };
    u8 d = o->facing == DIR_DOWN ? 0 : o->facing == DIR_UP ? 1 : 2;
    VDP_setSpriteFull(n, X0 - 4, Y0 - 16, SPRITE_SIZE(3, 3),
                      TILE_ATTR_FULL(choco_pal, 0, 0, o->facing == DIR_RIGHT, T_MAGITEK + (d * 3 + fk[step & 3]) * 9), n + 1);
    return n + 1;
}

void obj_world_choco(bool on)
{
    armor_pos = on ? 3 : 0xff;
    armor_kind = on ? VEH_CHOCO : VEH_NONE;
    bset[3] = on ? &battle_sets[NUM_BATTLE_SETS - 2] : world_set;
    bs_built[3] = FALSE;
    for (u16 v = 1; v <= 7; v++)
        if (on) pal_cur[PAL2 * 16 + 7 + v] = bset[3]->col[v - 1];
        else if (world_set) { u16 c = world_set->col[v - 1]; pal_cur[PAL2 * 16 + 7 + v] = (((c >> 1) & 0x777) + 0x111) & 0xeee; }
    if (!on) obj[active[0]].shown_pose = 0xff;
    veh_drop();
    pal_changed();
}

extern bool party_below_bridge(void);

typedef struct {
    Obj *obj; const u8 *active; u16 n;
    s16 cx, cy; u16 mx, my;
    u16 tobj; u16 pl;
    s16 wtop, wbot;
    const u8 *tflip, *bflip;
    Spr *high, *top, *btm, *low, *party;
    u8 *nhigh, *ntop, *nbtm, *nlow, *drawn;
    u16 kx, ky;
    s16 cx2, cy2;
    const SpecSlot *spec;
} DrawCtx;
_Static_assert(__builtin_offsetof(DrawCtx, n) == 8 && __builtin_offsetof(DrawCtx, cx) == 10 && __builtin_offsetof(DrawCtx, tobj) == 18 &&
               __builtin_offsetof(DrawCtx, wtop) == 22 && __builtin_offsetof(DrawCtx, tflip) == 26 && __builtin_offsetof(DrawCtx, high) == 34 &&
               __builtin_offsetof(DrawCtx, party) == 50 && __builtin_offsetof(DrawCtx, nhigh) == 54 && __builtin_offsetof(DrawCtx, drawn) == 70 &&
               __builtin_offsetof(DrawCtx, kx) == 74 && __builtin_offsetof(DrawCtx, cx2) == 78 && __builtin_offsetof(DrawCtx, cy2) == 80 &&
               __builtin_offsetof(DrawCtx, spec) == 82 && sizeof(SpecSlot) == 14 && __builtin_offsetof(SpecSlot, tile) == 10 && ESPER_ICE_GFX == 0x99,
               "obj_draw.s: DrawCtx");
_Static_assert(__builtin_offsetof(Obj, spr) == 1 && __builtin_offsetof(Obj, x) == 2 && __builtin_offsetof(Obj, y) == 6 && __builtin_offsetof(Obj, jump_y) == 10 &&
               __builtin_offsetof(Obj, frame) == 17 && __builtin_offsetof(Obj, gfx) == 20 && __builtin_offsetof(Obj, move) == 21 &&
               __builtin_offsetof(Obj, attr_top) == 25 && __builtin_offsetof(Obj, attr_btm) == 26 && __builtin_offsetof(Obj, event) == 36 && __builtin_offsetof(Obj, order) == 40 &&
               __builtin_offsetof(Obj, shown_pose) == 46 && __builtin_offsetof(Obj, shown_pal) == 47 && __builtin_offsetof(Obj, shown_gfx) == 48 &&
               __builtin_offsetof(Obj, md_pal) == 49 && sizeof(Obj) == 50 && sizeof(Spr) == 8 && OBJ_VISIBLE == 0x80,
               "obj_draw.s: Obj / Spr");
_Static_assert(sizeof(bool) == 1, "obj_draw.s: party_drawn is a byte");
extern void obj_draw_loop(const DrawCtx *c);
extern u16 obj_spec_pending(const DrawCtx *c);
HOT u16 obj_draw_slow(Obj *o, u16 k)
{
    if ((o->spr & 0xe0) == 0x80) {
        u16 tile = load_special(o);
        if (tile == 0xffff) return 0;
        const Obj *m = o;
        u16 off = (o->event >> 8) & 0xe0;
        if (o->event & 0x20000) { m = &obj[OBJ_NPC + ((o->event >> 8) & 0x1f)]; off >>= 1; } else off >>= 4;
        s16 dx = (o->event & 0x10000) ? 0 : off, dy = (o->event & 0x10000) ? off : 0;
        s16 sx, sy;
        if (o->move & 0x80) { sx = OBJ_PX(m) - cam2_x() + dx; sy = OBJ_PY(m) - cam2_y() + dy - 8 + 1 - m->jump_y; }
        else { sx = wrap_x(OBJ_PX(m) + dx); sy = wrap_y(OBJ_PY(m) + dy) - 8 + 1 - m->jump_y; }
        u16 big = spec_size(o) == 16, dim = big ? 32 : 16;
        if (sx <= -dim || sx >= 256 || sy <= -dim || sy >= 224) return 0;
        u16 fr = ((game_frame >> 2) >> ((o->spr >> 5) & 3)) & (spec_frames(o) - 1);
        tile += mulu_hw(fr, spec_size(o));
        u8 a = o->gfx == ESPER_ICE_GFX ? o->attr_top | 0x30 : o->attr_top;
        s16 wtop = win_y0 * 8, wbot = dlg_vram_rows ? (win_y0 + dlg_vram_rows) * 8 : -32768;
        #define UNDER_WIN(y) ((y) < wbot && (y) + 32 > wtop)
        if (UNDER_WIN(sy)) a &= ~0x30;
        Spr sp = { sx, sy, attr_of(o, a, tile, (o->event & 0x80) != 0), big ? SPRITE_SIZE(4, 4) : SPRITE_SIZE(2, 2) };
        u8 ord = o->order & 0xc0;
        if (ord == 0x40) { if (nhigh < 32) spr_high[nhigh++] = sp; }
        else if (!ord) { if (ntop < 48) spr_top[ntop++] = sp; }
        else if (nlow < 32) spr_low[nlow++] = sp;
        if (o->gfx == ESPER_ICE_GFX && tile + 16 + ESPER_ICE_TILES <= T_UI) {
            u16 t = tile + 16;
            s16 ix = sx + ESPER_ICE_DX, iy = sy + ESPER_ICE_DY;
            for (u16 h = 0; h < 2 && nlow + 2 <= 32; h++, t += 20, iy += 32) {
                bool hi = !UNDER_WIN(iy);
                spr_low[nlow++] = (Spr) { ix, iy, TILE_ATTR_FULL(esper_ices[ice_scene].pal, hi, 0, 0, t), SPRITE_SIZE(4, 4) };
                spr_low[nlow++] = (Spr) { ix + 32, iy, TILE_ATTR_FULL(esper_ices[ice_scene].pal, hi, 0, 0, t + 16), SPRITE_SIZE(1, 4) };
            }
        }
        #undef UNDER_WIN
        return 0;
    }
    u8 pose = o->frame & 0x3f;
    if (pose != o->shown_pose || ((o->attr_top >> 1) & 7) != o->shown_pal || o->gfx != o->shown_gfx)
        load_pose_shared(o);
    if (!(o->order & 0x20) && (o->spr & 0x60) == 0x40) { draw_magitek(o); return 0; }
    if (!(o->order & 0x20) && (o->spr & 0x60) == 0x20) { draw_choco(o); return 0; }
    if (!(o->order & 0x20) && (o->spr & 0x60) == 0x60) { draw_raft(o); return 0; }
    (void)k;
    return 1;
}

typedef struct { s16 cx, cy; u16 mx, my, attr; s16 wt; u16 wh; } LampCtx;
_Static_assert(__builtin_offsetof(LampCtx, attr) == 8 && __builtin_offsetof(LampCtx, wh) == 12 && sizeof(Spr) == 8, "fld_put.s: LampCtx");
extern u16 lamp_put(Spr *to, const s16 *at, const LampCtx *c, u16 n, u16 room);
static void lamps_draw(u16 mx, u16 my)
{
    u16 t = T_MAP + map_tiles_end + spec_need - LAMP_TILES;
    if (t + LAMP_TILES > T_UI ) return;
    if (!lamps_in) { VDP_loadTileData((const u32 *)lamps->tiles, t, LAMP_TILES, DMA); lamps_in = TRUE; }
    LampCtx c = { cam_x() - 32, cam_y() - 32, mx, my, TILE_ATTR_FULL(lamps->pal, 1, 0, 0, t + ((game_frame & 2) << 3)),
                  win_y0 * 8, dlg_vram_rows ? dlg_vram_rows * 8 + 31 : 0 };
    nhigh = lamp_put(spr_high, lamps->at, &c, lamps->n, 16);
}

HOT void obj_draw_all(void)
{
    if (!FIELD_FIXED)
        for (u16 k = 0; k < 4; k++) if (party_sig(k) != slot_sig[k]) { build_pals(FALSE); break; }
    nhigh = ntop = nbtm = nlow = 0;
    party_drawn = FALSE;
    static u8 late[6], nlate;
    u16 room = dlg_state == DLG_CLOSED ? 2 : 1, nl = 0;
    for (u16 i = 0; i < nlate; i++) {
        if (!room) { late[nl++] = late[i]; continue; }
        room--;
        Obj *o = &obj[late[i]];
        o->frame = o->next;
    }
    nlate = nl;
    ACTIVE_TURN(i) {
        Obj *o = &obj[active[i]];
        if (o->next == o->frame) continue;
        if (!(o->next & 0x80) && (o->next & 0x3f) != o->shown_pose && (o->flags & OBJ_VISIBLE)) {
            if (!room) {
                u16 k = 0;
                while (k < nlate && late[k] != active[i]) k++;
                if (k == nlate && nlate < 6) late[nlate++] = active[i];
                continue;
            }
            room--;
        }
        o->frame = o->next;
    }
    u8 pl = PLAYER_OBJ;
    s16 vcx = cam_x(), vcy = cam_y();
    u16 vmx = cur->width ? 0xffff : md->w1 * 16 - 1, vmy = cur->height ? 0xffff : md->h1 * 16 - 1;
    if (lamps && lamps->map == cur_map_id) lamps_draw(vmx, vmy);
    {
        DrawCtx c;
        c.obj = obj; c.active = active; c.n = nactive;
        c.cx = vcx; c.cy = vcy; c.cx2 = cam2_x(); c.cy2 = cam2_y(); c.mx = vmx; c.my = vmy; c.kx = WRAP_K(md->w1); c.ky = WRAP_K(md->h1);
        c.tobj = T_OBJ; c.pl = pl;
        c.wtop = dlg_vram_rows ? (s16)(win_y0 * 8) : 0;
        c.wbot = dlg_vram_rows ? (s16)((win_y0 + dlg_vram_rows) * 8) : -32768;
        c.tflip = sprite_top_flip; c.bflip = sprite_btm_flip;
        c.high = spr_high; c.top = spr_top; c.btm = spr_btm; c.low = spr_low; c.party = &party_top;
        c.nhigh = &nhigh; c.ntop = &ntop; c.nbtm = &nbtm; c.nlow = &nlow; c.drawn = (u8 *)&party_drawn;
        c.spec = spec;
        if (obj_spec_pending(&c))
            for (u16 i = 0; i < nactive; i++) {
                Obj *o = &obj[active[i]];
                if (active[i] < OBJ_CAMERA && (o->flags & OBJ_VISIBLE) && (o->spr & 0xe0) == 0x80) load_special(o);
            }
        obj_draw_loop(&c);
    }
    extern u16 dlg_sprites(u16 n);
    extern u16 timer_sprites(u16 n);
    u16 n = dlg_sprites(timer_sprites(0));
    u16 ndlg = n;
    extern u16 field_fire_sprites(u16 n);
    n = field_fire_sprites(n);
    extern u16 fld_put(VDPSprite *vs, const Spr *p, u16 count, u16 n, s16 step);
    #define PUTS(p, c, st) (n = fld_put(&vdpSpriteCache[n], (p), (c), n, (st)))
    PUTS(spr_high, nhigh, 8);
    PUTS(spr_top + ntop - 1, ntop, -8);
    s16 wtop = dlg_vram_rows ? (s16)(win_y0 * 8) : 0, wbot = dlg_vram_rows ? (s16)((win_y0 + dlg_vram_rows) * 8) : -32768;
    n = field_ovl_sprites(n, FALSE, wtop, wbot);
    bool below = party_drawn && party_below_bridge();
    if (party_drawn && !below) PUTS(&party_top, 1, 8);
    PUTS(spr_btm + nbtm - 1, nbtm, -8);
    n = field_ovl_sprites(n, TRUE, wtop, wbot);
    if (below) PUTS(&party_top, 1, 8);
    if (party_drawn) PUTS(&party_btm, 1, 8);
    PUTS(spr_low, nlow, 8);
    #undef PUTS
    extern u16 field_rain_sprites(u16 at, u16 n);
    u16 n0 = n;
    n = field_rain_sprites(ndlg, n);
    if (n == 0) { VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0); n = 1; }
    else if (n == n0) VDP_setSpriteLink(n - 1, 0);
    VDP_updateSprites(n, DMA_QUEUE);
}

void obj_battle_resident(const u8 *chs, u16 n)
{
    pty_kept = 0;
    memset(res_pi, 0xff, sizeof(res_pi));
    memset(res_pal, 0xff, sizeof(res_pal));
    memset(res_key, 0xff, sizeof(res_key));
    memset(res_age, 0, sizeof(res_age));
    for (u16 i = 0; i < 4; i++) res_key[i][0] = RES_STAND;
    res_off = 0;
    for (u16 i = 0; i < n && i < 4; i++) if (chs[i] < 16) res_pi[chs[i]] = i;
}
static void res_off_set(u8 bit, bool off)
{
    pty_kept = 0;
    if (off) { res_off |= bit; memset(res_pal, 0xff, sizeof(res_pal)); }
    else res_off &= ~bit;
}
void obj_battle_res_text(bool on) { res_off_set(1, !on); }
void obj_battle_res_esper(bool on) { res_off_set(2, on); }
void obj_battle_regroup(u8 oi, u8 k)
{
    for (u16 j = 0; j < 4; j++) battle_obj[j] = OBJ_NONE;
    battle_obj[k] = oi;
    armor_at = k + 1;
    build_pals(FALSE);
    if (oi < NUM_OBJ) obj[oi].md_pal = k < 2 ? PAL3 : PAL2;
}
u8 obj_battle_pos_used(void)
{
    u8 m = 0;
    for (u16 k = 0; k < 4; k++) if (bset[k]) m |= 1 << k;
    return m;
}
static void res_forget(u8 oi)
{
    u8 pi = oi < 16 ? res_pi[oi] : 0xff;
    if (pi < 4) { memset(res_pal[pi], 0xff, NRES); pty_kept &= ~(1 << pi); }
}

__attribute__((noinline, optimize("Os"))) void obj_battle_gfx(u8 oi, u8 gfx, u8 fp)
{
    s16 k = bs_pos(oi);
    Obj *o = &obj[oi];
    o->gfx = gfx;
    o->attr_top = (o->attr_top & 0xf1) | fp << 1;
    o->attr_btm = (o->attr_btm & 0xf1) | fp << 1;
    if (k >= 0) {
        const BattleSet *s = bs_find(gfx, slot_pal[fp]);
        if (s) {
            own_set[k] = s;
            if (!imp_on[k]) bset[k] = s;
            pal_unmod(bs_cram(k, 1), 7);
            for (u16 v = 1; v <= 7; v++) bs_put(bs_cram(k, v), bs_base(k, v));
            bs_built[k] = FALSE;
        }
        slot_sig[k] = party_sig(k);
        obj_pal_gen++;
    }
    res_forget(oi);
    o->shown_pose = 0xff;
}
#define PUT_C_N 4
struct PutC { u16 n, t; s16 x, y; u8 pose, step, pal, apal, cnt; VDPSprite s[6]; } put_c[PUT_C_N];
_Static_assert(__builtin_offsetof(struct PutC, t) == 2 && __builtin_offsetof(struct PutC, x) == 4 && __builtin_offsetof(struct PutC, pose) == 8 &&
               __builtin_offsetof(struct PutC, step) == 9 && __builtin_offsetof(struct PutC, pal) == 10 && __builtin_offsetof(struct PutC, apal) == 11 &&
               __builtin_offsetof(struct PutC, cnt) == 12 && __builtin_offsetof(struct PutC, s) == 14 && sizeof(struct PutC) == 62 && NRES == 4 &&
               VEH_MAGITEK == 2, "pty_draw.s K_*");

HOT u16 obj_put_at(Obj *o, u8 pose, s16 x, s16 y, u16 n, u16 bufi, u8 step, bool white)
{
    o->frame = pose;
    u8 key = (pose & 0x80) ? (pose & 0x9f) : (pose & 0x3f);
    u8 oi = obj_index(o), pal_slot = (o->attr_top >> 1) & 7;
    u16 t = 0xffff;
    u8 pi = oi < 16 ? res_pi[oi] : 0xff;
    if (bufi < 4) pty_kept &= ~(1 << bufi);
    if (pi < 4 && !res_off) {
        u16 r = NRES;
        for (u16 j = 0; j < NRES; j++) if (res_key[pi][j] == key) { r = j; break; }
        if (r == NRES) {
            r = 1;
            for (u16 j = 2; j < NRES; j++) if ((u16)(res_clk - res_age[pi][j]) > (u16)(res_clk - res_age[pi][r])) r = j;
        }
        if ((res_key[pi][r] == key && res_pal[pi][r] == pal_slot && res_gfx[pi][r] == o->gfx) ||
            load_pose_to(o, bufi, RES_TILE(pi, r))) {
            res_key[pi][r] = key; res_pal[pi][r] = pal_slot; res_gfx[pi][r] = o->gfx;
            res_age[pi][r] = ++res_clk;
            t = RES_TILE(pi, r);
        }
    }
    if (t == 0xffff) {
        u16 fs = T_OBJ + (pi < 4 ? pi : 4) * 6;
        if (key != o->shown_pose || pal_slot != o->shown_pal || o->gfx != o->shown_gfx) {
            if (load_pose_to(o, bufi, fs)) {
                o->shown_pose = (o->frame & 0x80) ? (o->frame & 0x9f) : (o->frame & 0x3f);
                o->shown_pal = (o->attr_top >> 1) & 7;
                o->shown_gfx = o->gfx;
            }
        }
        t = fs;
    }
    u8 pal = white ? PAL0 : o->md_pal;
    bool mt = (o->spr & 0x60) == 0x40;
    if (mt) load_magitek();
    u8 apal = !mt ? 0xff : white ? PAL0 : armor_pal;
    __typeof__(put_c[0]) *pc = bufi < PUT_C_N ? &put_c[bufi] : NULL;
    step &= 0x83;
    if (pc && pc->cnt && n + pc->cnt <= 64 && pc->t == t && pc->x == x && pc->y == y && pc->pose == pose &&
        pc->step == step && pc->pal == pal && pc->apal == apal) {
        BP_COUNT(3);
        return spr_put(n, pc->s, pc->cnt);
    }
    u16 n0 = n;
    #define KEEP() do { if (pc) { pc->t = t; pc->x = x; pc->y = y; pc->pose = pose; pc->step = step;                                   pc->pal = pal; pc->apal = apal; pc->cnt = n - n0;                                   memcpy(pc->s, &vdpSpriteCache[n0], (n - n0) * sizeof(VDPSprite)); } } while (0)
    #define PUT(sx, sy, sz, at) do { if (n < 64) { VDP_setSpriteFull(n, sx, sy, sz, at, n + 1); n++; } } while (0)
    if (mt) {
        static const u16 tl[4] = { 0x2fc8,0x2fe0,0x2fc8,0x2fe8 }, tr[4] = { 0x2fca,0x2fe2,0x2fca,0x2fea };
        static const u16 bl[4] = { 0x2fcc,0x2fe4,0x2fcc,0x2fec }, br[4] = { 0x2fce,0x2fe6,0x2fce,0x2fee };
        #define PIECE(w) ({ u16 _b = ((w) & 0x1ff) - 0x1a0; T_MAGITEK + (((_b & 0xf) >> 1) + ((_b >> 5) << 3)) * 4; })
        u16 k = step & 3;
        s16 ax = x - 8, ytop = y - 2, ybtm = ytop + 16;
        bool fl = (pose & 0x40) != 0;
        s16 lx = fl ? ax + 16 : ax, rx = fl ? ax : ax + 16;
        PUT(lx, ytop, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(apal, 0, 0, fl, PIECE(tl[k])));
        PUT(rx, ytop, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(apal, 0, 0, fl, PIECE(tr[k])));
        PUT(lx, ybtm, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(apal, 0, 0, fl, PIECE(bl[k])));
        PUT(rx, ybtm, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(apal, 0, 0, fl, PIECE(br[k])));
        s16 ry = ytop - 7 + (k & 1);
        PUT(x, ry, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(pal, 0, 0, sprite_top_flip[pose & 0x7f] != 0, t));
        PUT(x, ry + 16, SPRITE_SIZE(2, 1), TILE_ATTR_FULL(pal, 0, 0, sprite_btm_flip[pose & 0x7f] != 0, t + 4));
        #undef PIECE
        KEEP();
        return n;
    }
    if ((pose & 0x9f) == 0x80) {
        PUT(x - 4, y + 8, SPRITE_SIZE(3, 2), TILE_ATTR_FULL(pal, 0, (step & 0x80) != 0, (pose & 0x40) != 0, t));
        KEEP();
        return n;
    }
    bool tflip, bflip;
    if (pose & 0x80) tflip = bflip = (pose & 0x40) != 0;
    else { tflip = sprite_top_flip[pose & 0x7f] != 0; bflip = sprite_btm_flip[pose & 0x7f] != 0; }
    u16 vb = (u16)(step & 0x80) << 5;
    PUT(x, y + (vb >> 8), SPRITE_SIZE(2, 2), TILE_ATTR_FULL(pal, 0, 0, tflip, t) | vb);
    PUT(x, y + 16 - (vb >> 9), SPRITE_SIZE(2, 1), TILE_ATTR_FULL(pal, 0, 0, bflip, t + 4) | vb);
    #undef PUT
    KEEP();
    #undef KEEP
    return n;
}
