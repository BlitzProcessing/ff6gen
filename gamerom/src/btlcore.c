#include "btlcore.h"
#include "battle_data.h"

const u16 btl_core_layout[2] __attribute__((used)) = { MODE_STATE_SIZE - sizeof(BtlCore), sizeof(BtlEnt) };
static u16 battle_counter_3a44;
static u8 dec_slot;

u8 btl_zbe;
u8 btl_rand(void) { return rng_tbl[++btl_zbe]; }
u8 btl_randa(u8 n) { return (u16)btl_rand() * n >> 8; }
static bool rand_carry(void) { return btl_rand() & 1; }
static u8 count_bits(u16 m) { u8 n = 0; for (; m; m &= m - 1) n++; return n; }

typedef struct {
    u8 targeting, elem, f1, f2, f3, mp, power, f7, hit, special;
    u8 status[4];
    u8 hitrate, level;
    u16 dmg;
} Atk;
static Atk A;
u16 btl_sketch_id;
u8 btl_sketch_attack;
u8 btl_sketch_target, btl_sketch_source;

u8 btl_ai_command(u8 id)
{
    static const u8 first[] = { 0x36, 0x51, 0x55, 0x5d, 0x65, 0x7d, 0x82, 0x83, 0x8b, 0xee, 0xf0 };
    static const u8 cmd[] = { 0x19, 0x02, 0x07, 0x0a, 0x02, 0x09, 0x1b, 0x1d, 0x0c, 0x00, 0x02 };
    for (s16 k = sizeof(first) - 1; k >= 0; k--) if (id >= first[k]) return cmd[k];
    return CMD_MAGIC;
}
static u8 zb2, zb3, zba, zbc, zbd, cmd_b5, atk_b6, item_b;
static bool dmg_mod;
static bool miss_if_immune_shown;
static u16 miss_now;
static u8 ntargets;
u8 btl_dog, btl_dog_from;
u16 btl_golem_hp;
static u8 golem_t;
u16 btl_cover;
u8 btl_protected, btl_coverer;
static u8 love[BTL_N], lover[BTL_N];
static u16 controlling, seizing;
static u16 za6;

COLD_OS u8 atk_mp(u8 id)
{
    if (id == 0x99) return game_time[0] * 2 + (game_time[1] >= 30);
    return magic_prop[id][5];
}
u8 btl_mp_cost(u8 who, u8 cost)
{
    if (who >= 4) return cost;
    u8 r = btl_ent[who].relic3;
    if (r & 0x20) cost = (cost + 1) >> 1;
    if (r & 0x40) cost = 1;
    return cost;
}

static void load_magic_prop(u8 id)
{
    const u8 *p = magic_prop[id];
    A.targeting = p[0]; A.elem = p[1]; A.f1 = p[2]; A.f2 = p[3]; A.f3 = p[4];
    A.mp = p[5]; A.power = p[6]; A.f7 = p[7]; A.hit = p[8]; A.special = p[9];
    for (u16 k = 0; k < 4; k++) A.status[k] = p[10 + k];
    A.hitrate = A.level = 0;
    A.dmg = 0;
}

static void init_attacker(u8 a)
{
    BtlEnt *e = &btl_ent[btl_sketch_source ? btl_sketch_source - 1 : a];
    A.hitrate = (A.f1 & 0x01) ? e->vigor : e->mag;
    A.level = btl_ent[a].level;
}

static u8 hand_spell[4][2], weapon_cast;
u8 btl_xkill;
u8 btl_weapon_spell;
u8 btl_weapon_follow;
bool btl_weapon_own;
WpnFx btl_wpn;
static u8 atk_hand;

static void fight_attack_prop(u8 a, u8 hand)
{
    u8 caster = a;
    if (btl_sketch_source) { a = btl_sketch_source - 1; hand = 0; }
    BtlEnt *e = &btl_ent[a];
    atk_hand = hand;
    A.hitrate = e->vigor;
    A.level = btl_ent[caster].level;
    if (e->relic3 & 0x10) A.f3 |= 0x20;
    A.power = e->atk[hand];
    if (a < 4 && btl_fight_hand <= 1 && !(e->relic4 & 1) && (cmd_b5 == CMD_FIGHT || cmd_b5 == CMD_CAPTURE || cmd_b5 == CMD_JUMP))
        weapon_cast = hand_spell[a][hand];
    zb3 |= 0x62;
    zb3 &= ~((e->wflags[hand] & 0x60) ^ 0x20);
    A.elem = e->elem[hand];
    A.hit = e->hit[hand];
    A.special = (e->wspecial[hand] & 0xf0) ? (e->wspecial[hand] >> 4) : 0xff;
    if (A.power && a >= 4 && (e->st[0] & ST1_IMP) && !(e->mflags & 0x40)) A.power = 1;
}

static void item_attack_prop(u8 item)
{
    memset(&A, 0, sizeof(A));
    A.f1 = 0x21; A.f2 = 0x22; A.f3 = 0x20;
    A.special = 0xff;
    const u8 *ip = &item_prop[item * 30];
    A.power = ip[20];
    A.elem = ip[15];
    A.f1 &= ~0x01;
    if (!(ip[27] & 0x80)) A.special = (ip[27] & 0x7f) + 0x48;
    for (u16 k = 0; k < 4; k++) A.status[k] = ip[21 + k];
    u8 fe = ip[19];
    if (fe & 0x80) A.f3 |= 0x80;
    if (fe & 0x20) A.f3 |= 0x04;
    if (fe & 0x10) { A.f2 |= 0x80; fe |= 0x08; }
    if (fe & 0x08) A.f3 |= 0x01;
    if (fe & 0x02) A.f1 |= 0x08;
    if (A.status[0] & ST1_DEAD) A.f1 |= 0x0c;
    if (A.special == 0x4c) A.f2 &= ~0x80;
}

static void calc_dmg(u8 a)
{
    BtlEnt *e = &btl_ent[a];
    if (!(A.f1 & 0x01)) {
        u16 d = A.level >= 1 ? A.power * 4 : A.power;
        A.dmg = d + (mulu_hw(mulu_hw(A.hitrate, A.power), A.level) >> 5);
        return;
    }
    u16 p = a >= 4 ? A.power * 4 : A.power;
    if (!(zb3 & 0x40)) p = (((p >> 1) + p) >> 1) + p;
    u16 s = p + A.hitrate;
    u16 lo = (u16)((u32)s * A.level);
    A.dmg = (u32)lo * A.level >> 8;
    if (a < 4) {
        A.dmg = ((A.power * 2 + A.dmg) >> 1) + A.dmg;
        if (e->relic4 & 0x01) A.dmg >>= 1;
        if (e->relic4 & 0x10) A.dmg -= A.dmg >> 2;
    }
}

static void relic_dmg_effect(u8 a)
{
    BtlEnt *e = &btl_ent[a];
    if (A.f3 & 0x01) return;
    bool phys = (A.f2 & 0x80) ? FALSE : (A.f1 & 0x01);
    u16 add;
    if (phys) {
        if (!(e->relic1 & 0x01)) return;
        add = A.dmg >> 2;
    } else if (e->relic1 & 0x02) add = A.dmg >> 1;
    else if (e->relic3 & 0x02) add = A.dmg >> 2;
    else return;
    u32 d = A.dmg + add;
    A.dmg = d > 0xffff ? 0xffff : d;
}

static u16 apply_mult(u16 d)
{
    if (!zbc) return d;
    if ((zb3 & 0x08) && (A.f1 & 0x10)) return d;
    u32 v = d;
    u16 half = d >> 1;
    for (u8 k = zbc; k; k--) { v += half; if (v > 0xffff) { v = 0xffff; break; } }
    zbc = 0;
    return v;
}

static bool none_set(u8 i, u16 m12, u16 m34)
{
    BtlEnt *e = &btl_ent[i];
    return !((e->st[0] | e->st[1] << 8) & m12) && !((e->st[2] | e->st[3] << 8) & m34);
}

static bool stamina_check(u8 t) { return (btl_rand() & 0x7f) > btl_ent[t].stamina; }

static bool check_miss(u8 a, u8 t)
{
    BtlEnt *e = &btl_ent[t];
    u8 fe = 0;
    bool miss;
    { extern volatile u8 dbg_evade; if (DBGV(dbg_evade) > (t < 4 ? 0 : 1)) goto missed; }
    if ((A.f1 & 0x02) && (e->aa1 & 0x04)) goto missed;
    if (!(A.f2 & 0x02) && (e->st[2] & ST3_REFLECT)) { za6 |= BTL_MASK(t); return TRUE; }
    if ((zb3 & 0x80) && (e->st[0] & ST1_VANISH)) {
        if (!(A.f3 & 0x40)) {
            miss = A.f1 & 0x01;
            goto result;
        }
        e->clr[0] |= ST1_VANISH;
    }
    if ((A.f1 & 0x02) && (e->aa1 & 0x04)) goto missed;
    if ((A.f1 & 0x04) && !(((e->st[0] ^ e->mflags) & 0x80))) goto missed;
    if ((cmd_b5 == CMD_FIGHT || cmd_b5 == CMD_CAPTURE) && A.special == 0xff && ntargets == 1 && t < 4) {
        if ((e->st[3] & ST4_INTERCEPTOR) && rand_carry()) { fe = 0x40; goto missed; }
        if (btl_golem_hp) { fe = 0x20; goto missed; }
    }
    if (A.f3 & 0x20) return FALSE;
    if (A.f3 & 0x40) {
        if (A.hit && e->level % A.hit == 0) return FALSE;
        goto missed;
    }
    if (A.f3 & 0x10) {
        u8 r = (u16)e->mevade * A.hit >> 8;
        if (btl_randa(100) >= r) goto missed;
        miss = !stamina_check(t);
        goto result;
    }
    if (!none_set(t, 0x8040, 0x0210)) return FALSE;
    if ((A.f1 & 0x01) && (btl_back_mask & BTL_MASK(t))) return FALSE;
    if (A.hit == 0xff) return FALSE;
    {
        u8 ee = A.hit, ev;
        if (A.f1 & 0x01) {
            if (e->retal_flags & 0x01) return FALSE;
            if (e->st[1] & ST2_IMAGE) {
                if (btl_rand() < 0x40) e->clr[1] |= ST2_IMAGE;
                goto missed;
            }
            ev = e->evade;
        } else ev = e->mevade;
        if (A.f1 & 0x01) {
            if (btl_ent[a].st[0] & ST1_BLIND) ee >>= 1;
            if (e->relic4 & 0x04) ee >>= 1;
            if (!none_set(t, 0x2003, 0x0404)) { u16 v = ee + (ee >> 2); ee = v > 255 ? 255 : v; }
            if (!none_set(t, 0x4204, 0x0008)) ee -= ee >> 2;
        }
        ee = (u16)ev * ee >> 8;
        miss = btl_randa(100) >= ee;
    }
result:
    if (!miss) return FALSE;
missed:
    if (t < 4 && !(e->st[0] & (ST1_VANISH | ST1_ZOMBIE | ST1_MAGITEK))) {
        u8 g = fe | e->block[(A.f1 & 0x01) ? 0 : 1], n = 0;
        for (u8 b = g; b; b &= b - 1) n++;
        if (n) {
            u8 k = btl_randa(n), i = 0;
            for (; i < 8; i++) if (((g >> i) & 1) && !k--) break;
            btl_res.block[t] = i + 1;
            if (i == 5) {
                memset(A.status, 0, 4);
                golem_t = t;
                return FALSE;
            }
            if (i == 6) {
                memset(A.status, 0, 4);
                btl_dog = t;
                btl_dog_from = a;
                return FALSE;
            }
        }
    }
    weapon_cast = 0;
    zb2 |= 0x02;
    if (miss_if_immune_shown) btl_res.miss |= BTL_MASK(t);
    return TRUE;
}

static void magic_status_effect(u8 t)
{
    BtlEnt *e = &btl_ent[t];
    u8 f8 = e->st[0], f9 = e->st[1], fa = e->st[2], fb = e->st[3];
    u8 fc = 0, fd = 0, fe = 0, ff = 0, f4 = 0, f5 = 0, f6 = 0, f7 = 0;
    u8 mode = (A.f3 & 0x0c) >> 2;
    if (mode == 0 || mode == 2) {
        fc = A.status[0] & ~f8; fd = A.status[1] & ~f9; fe = A.status[2] & ~fa; ff = A.status[3] & ~fb;
    }
    if (mode == 1 || mode == 2) {
        f4 = A.status[0] & f8; f5 = A.status[1] & f9; f6 = A.status[2] & fa; f7 = A.status[3] & fb;
    }
    if (!(A.f1 & 0x01) && (f8 & ST1_VANISH) && !(A.status[0] & ST1_VANISH)) f4 |= ST1_VANISH;
    if ((A.elem & 0x01) && (fb & ST4_FROZEN) && !(A.status[3] & ST4_FROZEN)) f7 |= ST4_FROZEN;
    if (!(zb3 & 0x80)) f4 &= ~ST1_VANISH;
    if ((e->mflags & 0x80) && (A.f1 & 0x08) && (A.f3 & 0x04) && (A.status[0] & (ST1_DEAD | ST1_ZOMBIE)))
        fc |= ST1_DEAD;
    e->set[0] |= fc; e->set[1] |= fd; e->set[2] |= fe; e->set[3] |= ff;
    e->clr[0] |= f4; e->clr[1] |= f5; e->clr[2] |= f6; e->clr[3] |= f7;
    if (A.f7 & 0x01) {
        if (!((fc | f4) & e->immune[0]) && !((fd | f5) & e->immune[1]) &&
            !((fe | f6) & e->immune[2]) && !((ff | f7) & e->immune[3])) {
            miss_now = BTL_MASK(t);
            btl_res.miss |= miss_now;
        }
    }
}

static void set_retal(u8 a, u8 t)
{
    BtlEnt *e = &btl_ent[t];
    if (!(e->prev_attacker & 0x80) || rand_carry()) e->prev_attacker = a | 0x80;
    e->retal_cmd_target = a;
    e->last_cmd = cmd_b5;
    if (atk_b6 != 0xff) { e->last_attack = atk_b6; e->retal_attack_target = a; }
    if (cmd_b5 == CMD_ITEM) { e->last_item = item_b; e->retal_item_target = a; }
    e->last_elem = A.elem;
    e->retal_elem_target = a;
}

static u8 steal_item(u8 a, u8 t);
static void miss_target(u8 t) { miss_now = BTL_MASK(t); btl_res.miss |= miss_now; }
static u8 rand_bit(u8 m)
{
    u8 n = count_bits(m), b = 1;
    if (!n) return 0;
    for (n = btl_randa(n); ; b <<= 1) if ((m & b) && !n--) return b;
}
static COLD_OS __attribute__((noinline)) void target_effect2(u8 a, u8 t)
{
    BtlEnt *s = &btl_ent[a], *e = &btl_ent[t];
    switch (A.special) {
    case 0x1f: e->level = (e->level + 1) >> 1; break;
    case 0x20:
        s->set[3] |= ST4_HIDE; s->set[0] |= ST1_DEAD;
        s->hp = s->mp = 0;
        e->mp = e->max_mp;
        break;
    case 0x21:
        for (u16 k = 0; k < 4; k++) {
            u8 x = s->st[k], y = e->st[k];
            if (k == 3) { x &= ~ST4_INTERCEPTOR; y &= ~ST4_INTERCEPTOR; }
            e->set[k] = s->clr[k] = x & ~y;
            s->set[k] = e->clr[k] = y & ~x;
        }
        break;
    case 0x25: if (e->st[3] & ST4_FLOAT) miss_target(t); break;
    case 0x26:
        e->weak = rand_bit(0xff);
        e->nul = ~e->weak;
        e->absorb = rand_bit(e->nul);
        break;
    case 0x2b: e->aa1 ^= 0x20; break;
    case 0x35:
        if (e->mflags & 0x80) { e->set[0] &= ~ST1_DEAD; e->hp = e->max_hp; }
        break;
    case 0x3b: {
        u8 n = 0, k = 0;
        for (u16 i = 0; i < 4; i++) { n += count_bits(A.status[i]); e->set[i] = e->clr[i] = 0; }
        if (!n) break;
        for (n = btl_randa(n); n >= count_bits(A.status[k]); k++) n -= count_bits(A.status[k]);
        e->set[k] = rand_bit(A.status[k]);
        break;
    }
    case 0x40: e->hp = 1; break;
    }
}

static void target_effect(u8 a, u8 t)
{
    switch (A.special) {
    case 0x55: {
        bool fail = t < 4;
        if (btl_ent[t].mstatus & MONSTER_CANT_SKETCH) { btl_res.msg = 31; fail = TRUE; }
        if (!fail) {
            u16 d = btl_ent[t].level;
            if (btl_ent[a].relic3 & 0x04) d = mulu_hw(d, 170) >> 8;
            u16 q = d ? divu_hw((u16)btl_ent[a].level << 8, d) : 0xffff;
            if (!(q >> 8) && btl_rand() >= (u8)q) fail = TRUE;
        }
        if (fail) { miss_now = BTL_MASK(t); btl_res.miss |= miss_now; }
        else {
            btl_sketch_target = t + 1;
            btl_sketch_attack = monster_sketch[btl_sketch_id][btl_rand() >= 0x40];
        }
        break;
    }
    case 0x03: case 0x0d: {
        BtlEnt *e = &btl_ent[t];
        bool undead = A.special == 0x03 && (e->mflags & 0x80);
        if (cmd_b5 == CMD_JUMP && btl_jump_left) break;
        if (e->aa1 & 0x04) break;
        if (!undead && (btl_rand() >= 0x40 || e->stamina >= (btl_rand() & 0x7f))) break;
        btl_xkill = A.special == 0x03 ? 0x7e : 0xee;
        A.power = 0;
        if (undead) { e->hp = e->max_hp; break; }
        e->set[0] |= ST1_DEAD;
        if (a != t) e->retal_target = a;
        break;
    }
    case 0x04:
        if (btl_ent[t].mflags & 0x10) zbc += 2;
        break;
    case 0x08:
        if (!rand_carry()) break;
        zbc++;
        if ((btl_ent[t].st[3] & ST4_FLOAT) && cmd_b5 == CMD_FIGHT) {
            zbc += 3;
            cmd_b5 = btl_wpn.cmd = CMD_THROW;
        }
        break;
    case 0x2d: love[a] = t + 1; lover[t] = a + 1; break;
    case 0x52: btl_res.stolen = steal_item(a, t); break;
    case 0x23: break;
    case 0x4a: A.dmg = ((btl_rand() & 7) + 1) << 8; break;
    case 0x4b: if (t < 4) btl_res.escape = 1; break;
    case 0x27: case 0x38:
        if (t >= 4) btl_res.left |= BTL_MASK(t);
        break;
    case 0x4c: btl_ent[t].mp = btl_ent[t].max_mp; break;
    case 0x50:
        btl_ent[a].set[3] |= ST4_HIDE; btl_ent[a].set[0] |= ST1_DEAD;
        btl_ent[t].set[3] |= ST4_HIDE; btl_ent[t].set[0] |= ST1_DEAD;
        break;
    case 0x3f:
        if (btl_rand() >= A.hit)
            for (u16 k = 0; k < 4; k++) btl_ent[t].set[k] &= ~A.status[k];
        break;
    case 0x30:
        if (btl_ent[t].mstatus & 0x04) { miss_now = BTL_MASK(t); btl_res.miss |= miss_now; }
        break;
    case 0x56: {
        BtlEnt *e = &btl_ent[t];
        u8 free = ~(e->weak | btl_vars[24]), n = count_bits(free);
        if (!n) { miss_now = BTL_MASK(t); btl_res.miss |= miss_now; break; }
        u8 k = btl_randa(n), b = 0;
        for (; b < 8; b++) if ((free >> b & 1) && !k--) break;
        btl_res.msg = 11 + b;
        u8 m = 1 << b;
        e->weak |= m;
        e->half &= ~m;
        e->absorb &= ~m;
        e->nul &= ~m;
        break;
    }
    case 0x10:
        if (btl_ent[t].mstatus & 0x10) btl_res.msg = 44;
        else btl_res.scan = t + 1;
        break;
    case 0x57:
        if (btl_ent[t].aa1 & 0x04) { miss_now = BTL_MASK(t); btl_res.miss |= miss_now; break; }
        btl_res.msg = 19;
        btl_ent[t].anchored = TRUE;
        break;
    case 0x22:
        if (btl_ent[a].level == btl_ent[t].level) zbc += 14;
        break;
    case 0x17:
        if (!(btl_ent[t].st[1] & ST2_SLEEP)) { miss_now = BTL_MASK(t); btl_res.miss |= miss_now; break; }
        btl_ent[t].hp = btl_ent[t].max_hp;
        btl_ent[t].mp = btl_ent[t].max_mp;
        break;
    default: target_effect2(a, t); break;
    }
}

static u16 calc_dmg_mod(u8 a, u8 t)
{
    BtlEnt *e = &btl_ent[t];
    u16 d = A.dmg;
    if (!dmg_mod) return d;
    d = ((u32)d * (btl_rand() | 0xe0) >> 8) + 1;
    bool phys = (A.f2 & 0x80) ? FALSE : (A.f1 & 0x01);
    if (!(A.f1 & 0x20)) {
        u8 def = phys ? e->def : e->mdef;
        if ((t == btl_dog || t == golem_t) && def != 255) def = 0xc0;
        u8 m = def == 255 ? 0 : 255 - def;
        d = ((u32)d * m >> 8) + 1;
        if (e->st[2] & (phys ? ST3_SAFE : ST3_SHELL)) d = ((u32)d * 170 >> 8) + 1;
        if (phys) {
            if (e->aa1 & 0x02) d >>= 1;
            if (e->aa1 & 0x20) d >>= 1;
        } else if (e->st[3] & ST4_MORPH) d >>= 1;
    }
    if (!(A.f3 & 0x01) && t < 4 && a < 4) d >>= 1;
    return apply_mult(d);
}

static u16 calc_dmg_ratio(u8 t)
{
    BtlEnt *e = &btl_ent[t];
    bool mp = A.f2 & 0x80;
    u16 taken = mp ? btl_res.healed[t] : btl_res.taken[t];
    if (taken == BTL_NONE) taken = 0;
    u16 base;
    bool max = cmd_b5 == CMD_ITEM ? TRUE : (A.f1 & 0x04);
    if (max) base = mp ? e->max_mp : e->max_hp;
    else { u16 cur = mp ? e->mp : e->hp; base = cur > taken ? cur - taken : 0; }
    u16 d = (u32)base * A.power >> 4;
    return d ? d : 1;
}

static void calc_target_dmg(u8 a, u8 t)
{
    BtlEnt *e = &btl_ent[t];
    if (!A.power) return;
    u16 d = (A.f3 & 0x80) ? calc_dmg_ratio(t) : calc_dmg_mod(a, t);
    bool heal = FALSE;
    if (e->st[0] & ST1_PETRIFY) d = 0;
    else {
        heal = A.f3 & 0x01;
        if (A.f1 & 0x08) {
            bool flip = FALSE;
            if (e->mflags & 0x80) {
                if (A.status[0] & (ST1_DEAD | ST1_ZOMBIE)) return;
                heal = FALSE;
                flip = TRUE;
            } else if (e->st[0] & ST1_ZOMBIE) flip = TRUE;
            if (flip && (A.f3 & 0x02)) heal = !heal;
        }
        if (A.elem) {
            if (!(A.elem & ~btl_vars[24])) d = 0;
            else if (e->absorb & A.elem) heal = !heal;
            else if (e->nul & A.elem) d = 0;
            else if (e->half & A.elem) d >>= 1;
            else if ((e->weak & A.elem) && !(d & 0x8000)) d <<= 1;
        }
    }
    if (A.special == 0x02) {
        BtlEnt *s = &btl_ent[a];
        u8 k = divu_hw((u8)((s->hp >> 8) + 1) * s->level, (u8)((s->max_hp >> 8) + 1));
        d = (mulu_hw(d, k) >> 6) + 1;
        if (d >= 501) btl_wpn.anim = d >= 1001 ? 0x5c : 0x5b;
    }
    if ((A.f1 & 0x01) && t != btl_dog && t != golem_t) {
        if (btl_ent[a].st[0] & ST1_ZOMBIE) {
            u8 r = btl_rand();
            if (r < 0x10) e->set[0] |= ST1_POISON;
            else if (r < 0x20) e->set[0] |= ST1_BLIND;
        }
        e->clr[1] |= ((A.status[1] ^ (ST2_SLEEP | ST2_CONFUSE)) & (ST2_SLEEP | ST2_CONFUSE)) & e->st[1];
    }
    bool mp = A.f2 & 0x80;
    if (A.f3 & 0x02) {
        BtlEnt *src = heal ? &btl_ent[a] : e, *dst = heal ? e : &btl_ent[a];
        u16 have = mp ? src->mp : src->hp;
        if (d > have) d = have;
        u16 room = mp ? dst->max_mp - dst->mp : dst->max_hp - dst->hp;
        if (d > room) d = room;
        u16 *slot = heal ? &btl_res.taken[a] : &btl_res.healed[a];
        u32 v = (*slot == BTL_NONE ? 0 : *slot) + d;
        *slot = v > 9999 ? 9999 : v;
    }
    u16 *slot = heal ? &btl_res.healed[t] : &btl_res.taken[t];
    u32 v = (*slot == BTL_NONE ? 0 : *slot) + d;
    *slot = v > 9999 ? 9999 : v;
}

static void start_condemn(BtlEnt *e)
{
    u8 lv = A.level ? A.level : 1;
    s16 v = 60 - (btl_randa(lv) + lv);
    e->condemn = (v < 0 ? 0 : v) + 20;
}

static void update_status_one(u8 i)
{
    BtlEnt *e = &btl_ent[i];
    u16 f4 = e->clr[0] | e->clr[1] << 8, f6 = e->clr[2] | e->clr[3] << 8;
    u16 fc = (e->set[0] | e->set[1] << 8) & (e->immune[0] | e->immune[1] << 8);
    u16 fe = (e->set[2] | e->set[3] << 8) & (e->immune[2] | e->immune[3] << 8);
    u16 f8 = e->st[0] | e->st[1] << 8, fa = e->st[2] | e->st[3] << 8;
    fc |= f8 & ST1_PETRIFY;
    bool low = (e->max_hp >> 3) >= e->hp;
    if (!(f8 & (ST2_NEAR_FATAL << 8))) { if (low) fc |= ST2_NEAR_FATAL << 8; }
    else if (!low) f4 |= ST2_NEAR_FATAL << 8;
    bool speed = FALSE;
    for (s16 b = 15; b >= 0; b--) {
        if (!(fc >> b & 1)) continue;
        switch (b) {
        case 1: f4 |= (f8 | fc) & ST1_DEAD; break;
        case 7:
            f4 |= (f8 | fc) & (ST1_PETRIFY | ST2_CONDEMNED << 8);
            f4 &= ~ST1_DEAD;
        case 6:
            f4 |= (f8 | fc) & (ST1_BLIND | ST1_POISON | ST1_VANISH | (ST2_NEAR_FATAL | ST2_IMAGE | ST2_SILENCE | ST2_BERSERK |
                                                                     ST2_CONFUSE | ST2_SAP | ST2_SLEEP) << 8);
            f6 |= (fa | fe) & ~(ST3_STOP * 0 | (ST4_RERAISE | ST4_HIDE | ST4_INTERCEPTOR) << 8);
            break;
        case 15: e->sleep_ctr = 18; break;
        case 8: start_condemn(e); break;
        case 14: f6 |= ST3_REGEN; break;
        }
    }
    for (s16 b = 15; b >= 0; b--) {
        if (!(fe >> b & 1)) continue;
        switch (b) {
        case 1: f4 |= ST2_SAP << 8; break;
        case 2: f6 |= ST3_HASTE; speed = TRUE; break;
        case 3: f6 |= ST3_SLOW; speed = TRUE; break;
        case 4: e->stop_ctr = 18; break;
        case 7: e->reflect_ctr = 26; break;
        case 9: e->freeze_ctr = 34; break;
        }
    }
    f4 &= e->immune[0] | e->immune[1] << 8;
    f6 &= e->immune[2] | e->immune[3] << 8;
    if (f4 & (ST2_CONDEMNED << 8)) e->condemn = 0;
    if (f6 & (ST3_SLOW | ST3_HASTE)) speed = TRUE;
    fc = (fc | f8) & ~f4;
    fe = (fe | fa) & ~f6;
    if (fc & ST1_ZOMBIE) fc &= ~(ST1_BLIND | ST1_POISON | (ST2_NEAR_FATAL | ST2_SLEEP | ST2_CONFUSE | ST2_BERSERK) << 8);
    e->st[0] = fc; e->st[1] = fc >> 8; e->st[2] = fe; e->st[3] = fe >> 8;
    if (e->st[0] & (ST1_DEAD | ST1_PETRIFY | ST1_ZOMBIE)) {
        if (love[i]) lover[love[i] - 1] = 0;
        if (lover[i]) love[lover[i] - 1] = 0;
        love[i] = lover[i] = 0;
    }
    memset(e->set, 0, 4);
    memset(e->clr, 0, 4);
    if ((e->st[0] & ST1_DEAD) && e->hp) e->hp = 0;
    if (i >= 4 && (e->st[0] & ST1_PETRIFY)) e->hp = 0;
    if (e->st[0] & ST1_ZOMBIE) e->hp = 0;
    if (speed) btl_calc_speed(i);
}

static void update_status(void)
{
    for (u16 i = 0; i < BTL_N; i++) if (btl_ent[i].present) update_status_one(i);
}

static void apply_dmg(u8 a, u8 t)
{
    BtlEnt *e = &btl_ent[t];
    bool mp = A.f2 & 0x80;
    if (btl_res.taken[t] != BTL_NONE && (btl_invincible & BTL_MASK(t))) btl_res.taken[t] = 0;
    u16 tk = btl_res.taken[t], hl = btl_res.healed[t];
    s32 taken = tk == BTL_NONE ? 0 : tk, healed = hl == BTL_NONE ? 0 : hl;
    if (t == btl_dog || t == golem_t) taken = 0;
    s32 net = healed - taken;
    if (DBG)
        dbg_log_put(3, a, (u32)(t | (mp ? 0x80 : 0)) << 16 | ((u16)(s16)net), 0);
    if (!net) return;
    u16 *cur = mp ? &e->mp : &e->hp, max = mp ? e->max_mp : e->max_hp;
    if (net > 0) { u32 v = *cur + net; *cur = v > max ? max : v; return; }
    extern volatile u8 dbg_god;
    extern u8 btl_enemy_chars;
    bool party = t < 4 && !(btl_enemy_chars >> t & 1);
    if (DBGV(dbg_god) && party) return;
    if (*cur > -net) { *cur += net; return; }
    extern volatile u8 battle_autoplay;
    if ((DBGV(battle_autoplay) == 1 || DBGV(battle_autoplay) == 4) && party && !mp) { *cur = 1; return; }
    *cur = 0;
    if (mp && !(e->mflags & 0x01)) return;
    weapon_cast = 0;
    e->hp = 0;
    if (!(e->st[0] & ST1_ZOMBIE)) e->set[0] |= ST1_DEAD;
    if (a != t) e->retal_target = a;
}

static void exec_dmg(u8 a)
{
    for (u16 t = 0; t < BTL_N; t++)
        if (btl_res.taken[t] != BTL_NONE || btl_res.healed[t] != BTL_NONE) {
            apply_dmg(a, t);
            if (t == golem_t && btl_res.taken[t] != BTL_NONE)
                btl_golem_hp = btl_golem_hp > btl_res.taken[t] ? btl_golem_hp - btl_res.taken[t] : 0;
        }
}

#define steal_items (BTL_CORE->steal)
void btl_set_steal(u8 i, u8 rare, u8 common) { steal_items[i][0] = rare; steal_items[i][1] = common; }
static u8 steal_item(u8 a, u8 t)
{
    btl_res.steal_msg = 2;
    if (t < 4) {
        if (a >= 4 && btl_rand() < 0xc0) btl_res.steal_msg = 4;
        return 0xff;
    }
    u8 *s = steal_items[t];
    if (s[0] == 0xff && s[1] == 0xff) { btl_res.steal_msg = 3; return 0xff; }
    s16 chance = btl_ent[a].level + 50;
    bool sure = chance > 255;
    if (!sure) {
        chance -= btl_ent[t].level;
        if (chance < 0) return 0xff;
        sure = chance >= 128;
    }
    if (btl_ent[a].relic3 & 0x01) chance = chance * 2 > 255 ? 255 : chance * 2;
    if (!sure && btl_randa(100) >= chance) return 0xff;
    u8 item = s[btl_rand() < 0x20 ? 0 : 1];
    if (item == 0xff) return 0xff;
    s[0] = s[1] = 0xff;
    btl_res.steal_msg = 1;
    return item;
}

static void res_swap(void)
{
    u16 *x = (u16 *)&btl_res, *y = (u16 *)&btl_refl;
    for (u16 i = 0; i < sizeof(BtlResult) / 2; i++) { u16 v = x[i]; x[i] = y[i]; y[i] = v; }
}
static void calc_reflect(u8 a)
{
    _Static_assert(sizeof(BtlResult) % 2 == 0, "res_swap");
    res_swap();
    A.f2 |= 0x22;
    A.dmg >>= 1;
    u16 tg = 0, hit = 0;
    for (s16 r = BTL_N - 1; r >= 0; r--) {
        if (!(za6 & BTL_MASK(r))) continue;
        u16 cand = btl_targetable & (r < 4 ? 0x3f00 : 0x000f);
        u8 n = count_bits(cand);
        if (!n) continue;
        u8 k = btl_randa(n), t = 0;
        for (; t < BTL_N; t++) if ((cand & BTL_MASK(t)) && !k--) break;
        btl_refl_to[r] = t;
        tg |= BTL_MASK(t);
        if (check_miss(r, t)) continue;
        miss_now = 0;
        set_retal(r, t);
        magic_status_effect(t);
        target_effect(r, t);
        if (miss_now) continue;
        hit |= BTL_MASK(t);
        calc_target_dmg(r, t);
    }
    btl_res.targets = tg;
    btl_res.hit = hit;
    exec_dmg(a);
    res_swap();
}

u16 btl_runic_holders(void)
{
    u16 m = 0;
    for (u16 t = 0; t < BTL_N; t++) {
        BtlEnt *e = &btl_ent[t];
        if (!e->present || !(e->retal_flags & 0x06)) continue;
        if ((e->st[0] & (ST1_DEAD | ST1_PETRIFY)) || (e->st[1] & ST2_SLEEP) || (e->st[2] & ST3_STOP) ||
            (e->st[3] & (ST4_FROZEN | ST4_HIDE))) continue;
        m |= BTL_MASK(t);
    }
    return m;
}
static u16 runic_effect(u16 targets)
{
    if (!(A.f2 & 0x08)) return targets;
    u16 m = btl_runic_holders();
    for (u16 t = 0; t < BTL_N; t++) if (btl_ent[t].present) btl_ent[t].retal_flags &= ~0x04;
    if (!m) return targets;
    memset(A.status, 0, sizeof(A.status));
    A.f1 = 0x60;
    A.f2 = 0x82;
    A.f3 = 0x21;
    A.power = A.mp / count_bits(m);
    A.level = A.hitrate = 0;
    dmg_mod = FALSE;
    zba = 0x04;
    A.f7 &= ~0x03;
    A.special = 0xff;
    btl_res.runic = m;
    return m;
}

static bool can_cover(u8 i)
{
    BtlEnt *e = &btl_ent[i];
    return e->present && !((controlling | seizing) & BTL_MASK(i)) && none_set(i, 0xa0d2, 0x3210);
}

static u16 cover_effect(u8 a, u16 targets)
{
    if ((zb2 & 2) || !targets) return targets;
    s16 t = BTL_N - 1;
    while (t >= 0 && !(targets & BTL_MASK(t))) t--;
    if (t < 0) return targets;
    BtlEnt *e = &btl_ent[t];
    u8 best = 0xff;
    u16 hp = 0;
    if (love[t] && can_cover(love[t] - 1)) {
        best = love[t] - 1;
        za6 |= BTL_MASK(best);
        hp = btl_ent[best].hp;
    }
    if ((e->st[1] & ST2_NEAR_FATAL) && !(e->st[0] & ST1_VANISH) && !(seizing & BTL_MASK(t))) {
        u16 side = (t < 4 ? 0x000f : 0x3f00) & ~(BTL_MASK(t) | BTL_MASK(a));
        for (s16 i = BTL_N - 1; i >= 0; i--) {
            if (!(side & BTL_MASK(i)) || !(btl_ent[i].relic4 & 0x40) || !can_cover(i)) continue;
            za6 |= BTL_MASK(i);
            if (btl_ent[i].hp && btl_ent[i].hp >= hp && !(love[t] && best == love[t] - 1)) {
                hp = btl_ent[i].hp;
                best = i;
            }
        }
    }
    if (best == 0xff) return targets;
    btl_cover = za6;
    btl_protected = t;
    btl_coverer = best;
    return BTL_MASK(best);
}

u8 btl_strago = 0xff, btl_lore_new[3];
static void learn_lore(void)
{
    if (!(A.f2 & 0x04) || btl_strago == 0xff) return;
    const BtlEnt *e = &btl_ent[btl_strago];
    if ((e->st[0] & (ST1_DEAD | ST1_PETRIFY | ST1_BLIND | ST1_ZOMBIE)) || (e->st[1] & (ST2_SLEEP | ST2_CONFUSE | ST2_BERSERK)) ||
        (e->st[2] & ST3_STOP) || (e->st[3] & (ST4_FROZEN | ST4_RAGE | ST4_HIDE))) return;
    u8 k = atk_b6 - 0x8b;
    if (k >= 24) return;
    extern u8 known_lore[3];
    if (known_lore[k >> 3] & (1 << (k & 7))) return;
    btl_lore_new[k >> 3] |= 1 << (k & 7);
}

static COLD_OS __attribute__((noinline)) void weapon_effect(u8 a)
{
    BtlEnt *e = &btl_ent[a];
    switch (A.special) {
    case 0x01:
        if (rand_carry()) break;
        A.special = 0x52;
        if (cmd_b5 == CMD_FIGHT) cmd_b5 = btl_wpn.cmd = CMD_CAPTURE;
        break;
    case 0x02:
        A.f1 |= 0x20;
        zb2 |= 0x02;
        break;
    case 0x06: A.f2 |= 0x80;
    case 0x05:
        A.f1 |= 0x08;
        A.f3 |= 0x02;
        break;
    case 0x0e:
        if (a < 4 && !btl_sketch_source && !btl_counter && !btl_randa(e->hp % 10 + 1)) {
            btl_wpn.nix = atk_hand + 1;
            e->atk[atk_hand] = 0;
            btl_res.msg = 68;
        }
    case 0x07: {
        if ((zb2 & 0x02) || !ntargets) break;
        u16 mp = (btl_rand() & 7) + 12;
        if (e->mp < mp) break;
        e->mp -= mp;
        zb3 &= ~0x02;
        break;
    }
    case 0x09: {
        dmg_mod = FALSE;
        A.f3 |= 0x20;
        u8 r = btl_rand(), d1 = r & 15, d2 = (u16)r % 0x60 >> 4, d3 = 0x0f, n = 1;
        while (d1 > 5) d1 -= 6;
        u16 p = (d1 + 1) * (d2 + 1);
        if (A.hit >= 3) {
            d3 = (u16)game_time[3] % 6;
            p *= d3 + 1;
            if (d1 == d3 && d2 == d3) n += d3;
        }
        u32 d = mulu_hw(p, (u8)(A.level * 2));
        A.dmg = 0;
        while (n--) A.dmg = d + A.dmg > 0xffff ? 0xffff : d + A.dmg;
        btl_wpn.dice[0] = d3; btl_wpn.dice[1] = d2; btl_wpn.dice[2] = d1;
        if (cmd_b5 == CMD_FIGHT) btl_wpn.cmd = CMD_DICE;
        break;
    }
    case 0x0a:
        A.f1 |= 0x20;
        A.dmg += e->max_hp - e->hp;
        break;
    case 0x0b:
        if (btl_rand() >= 0x80) break;
        A.power = 0;
        btl_weapon_spell = 0x65;
        btl_weapon_own = TRUE;
        break;
    case 0x0c:
        A.f1 |= 0x20;
        A.f3 |= 0x01;
        break;
    }
}

static u8 multi_shots;
static COLD_OS __attribute__((noinline)) u16 lore_effect(u8 a, u16 targets)
{
    BtlEnt *e = &btl_ent[a];
    u16 out = 0;
    multi_shots = 0;
    switch (A.special) {
    case 0x11: btl_golem_hp = e->hp; break;
    case 0x49:
        btl_weapon_spell = btl_randa(25);
        btl_weapon_spell += btl_weapon_spell < 11 ? 0x36 : 0x38;
        btl_weapon_own = TRUE;
        break;
    case 0x1a: A.f1 |= 0x60; dmg_mod = FALSE; A.dmg = 1000; break;
    case 0x1b: A.f1 |= 0x60; dmg_mod = FALSE; A.dmg = e->hp; break;
    case 0x1c:
        for (u16 t = 0; t < BTL_N; t++) if (!(btl_ent[t].st[2] & ST3_REFLECT)) out |= BTL_MASK(t);
        break;
    case 0x1d: {
        u16 r = (u16)(gil >> 8) % 10;
        A.hit = (u16)(r << 8 | (u8)gil) % 10;
        break;
    }
    case 0x1e: {
        dmg_mod = FALSE;
        u32 d = steps_taken >> 5;
        A.dmg = d > 0xffff ? 0xffff : d;
        break;
    }
    case 0x29: out = (btl_rand() & 0x0f); out |= (u16)(btl_rand() & 0x3f) << 8; break;
    case 0x2a: {
        u8 n = count_bits(targets), k = 0;
        dmg_mod = FALSE;
        if (!n) break;
        for (u8 r = btl_randa(n); k < BTL_N; k++) if ((targets & BTL_MASK(k)) && !r--) break;
        A.dmg = divu_hw(mulu_hw(btl_ent[k].level, A.power), n);
        break;
    }
    case 0x2c: multi_shots = 8; break;
    case 0x31: {
        u8 b = rand_bit(~btl_vars[24]), k = 0;
        if (!b) { out = 0xffff; break; }
        btl_vars[24] |= b;
        while (b >>= 1) k++;
        btl_res.msg = 55 + k;
        break;
    }
    case 0x3d: dmg_mod = FALSE; A.dmg = e->max_hp - e->hp; break;
    }
    return out;
}
static COLD_OS __attribute__((noinline)) void multi_shot(u8 a)
{
    u16 cand = btl_targetable & (a < 4 ? 0x3f00 : 0x000f), tg = 0, hit = 0;
    u8 n = count_bits(cand);
    A.f2 |= 0x22;
    A.dmg >>= 1;
    for (u8 s = multi_shots; s && n; s--) {
        u8 k = btl_randa(n), t = 0;
        for (; t < BTL_N; t++) if ((cand & BTL_MASK(t)) && !k--) break;
        tg |= BTL_MASK(t);
        if (check_miss(a, t)) continue;
        miss_now = 0;
        set_retal(a, t);
        magic_status_effect(t);
        target_effect(a, t);
        if (miss_now) continue;
        hit |= BTL_MASK(t);
        calc_target_dmg(a, t);
    }
    btl_res.targets = tg;
    btl_res.hit = hit;
    btl_res.miss &= ~hit;
    exec_dmg(a);
    update_status();
}

static void exec_attack(u8 a, u16 targets)
{
    BtlEnt *ae = &btl_ent[a];
    u8 split_n = btl_split_n;
    btl_split_n = 0;
    zbc = zbd;
    if (A.mp && cmd_b5 != CMD_ITEM && ((ae->st[1] & ST2_SILENCE) || ((ae->st[0] & ST1_IMP) && atk_b6 != 0x23))) {
        btl_res.silenced = TRUE;
        return;
    }
    targets = runic_effect(targets);
    if (ae->anchored) { ae->anchored = FALSE; A.f2 |= 0x40; }
    calc_dmg(a);
    relic_dmg_effect(a);
    ntargets = count_bits(targets);
    btl_res.targets = targets = cover_effect(a, targets);
    if (A.mp && cmd_b5 != CMD_ITEM && !btl_sketch_source) {
        if (ae->mp < A.mp) { btl_res.no_mp = TRUE; btl_res.targets = btl_res.hit = 0; return; }
        ae->mp -= A.mp;
    }
    if (atk_b6 == ATK_SPECIAL && (a >= 4 || btl_sketch_source || (ae->st[3] & ST4_RAGE))) {
        zb2 |= 0x02;
        u8 sp = ae->special_prop;
        if (sp & 0x40) { A.power = 0; A.f7 |= 0x01; }
        if (sp & 0x80) A.f3 |= 0x20;
        sp &= 0x3f;
        if (sp >= 0x30) {
            if (sp < 0x32) { A.f3 |= 0x02; if (sp & 1) A.f2 |= 0x80; }
            else { A.f3 |= 0x04; sp = 0x17; }
        }
        if (sp >= 0x20 && sp < 0x30) zbc += sp - 0x20 + 1;
        else if (sp < 0x20) A.status[sp >> 3] |= 1 << (sp & 7);
    }
    if (ae->st[3] & ST4_MORPH) zbc += 2;
    if ((A.f1 & 0x01) && (ae->st[1] & ST2_BERSERK)) zbc++;
    if (!(A.f1 & 0x40) && (split_n ? split_n : ntargets) >= 2) A.dmg >>= 1;
    bool possess_miss = A.special == 0x50 && btl_rand() >= 150;
    if (!(zb3 & 0x20) && (ae->aa1 & 0x20)) A.dmg >>= 1;
    if (A.special == 0x19) { dmg_mod = FALSE; zbc = 0; A.dmg = ae->hp; }
    if (A.special < 0x10) weapon_effect(a);
    u16 out = lore_effect(a, targets);
    if (multi_shots) { multi_shot(a); return; }
    u16 drop = 0;
    if (A.special == 0x15) {
        A.f1 |= 0x60; dmg_mod = FALSE;
        drop = BTL_MASK(a);
        A.dmg = (u8)(ntargets - 1) ? divu_hw(ae->hp, (u8)(ntargets - 1)) : 0xffff;
    } else if (A.special == 0x16) {
        drop = BTL_MASK(a);
        targets &= ~drop; btl_res.targets &= ~drop;
        ae->set[3] |= ST4_HIDE; ae->set[0] |= ST1_DEAD;
        ae->hp = ae->mp = 0;
    }
    u16 hit = possess_miss ? 0 : targets & ~drop & ~out;
    for (s16 t = BTL_N - 1; t >= 0; t--)
        if ((hit & BTL_MASK(t)) && check_miss(a, t)) hit &= ~BTL_MASK(t);
    if (((ae->mflags & 0x40) && (ae->st[0] & ST1_IMP)) || !(zb3 & 0x02) ||
        (!(zb2 & 0x02) && (zba & 0x02) && btl_rand() < 8 && ntargets)) {
        zbc += 2;
        btl_res.crit = TRUE;
    }
    A.dmg = apply_mult(A.dmg);
    if ((A.f2 & 0x40) && !(btl_ent[a].st[0] & ST1_DEAD)) btl_ent[a].set[0] |= ST1_DEAD;
    for (s16 t = BTL_N - 1; t >= 0; t--) {
        if (!(hit & BTL_MASK(t))) continue;
        hit &= ~BTL_MASK(t);
        if (A.special != 0x23 && A.special != 0x57 && a != t) set_retal(a, t);
        if ((A.f1 & 0x01) && (btl_back_mask & BTL_MASK(t))) zbc++;
        miss_now = 0;
        magic_status_effect(t);
        target_effect(a, t);
        if (miss_now) continue;
        hit |= BTL_MASK(t);
        if (t < 4 && a != t && (A.f1 & 0x01) && (btl_ent[t].retal_flags & 0x01)) { btl_retort_hit |= 1 << t; btl_retort_from[t] = a; }
        calc_target_dmg(a, t);
    }
    btl_res.hit = hit;
    exec_dmg(a);
    learn_lore();
    if (!(A.f1 & 0x01) && za6) calc_reflect(a);
    update_status();
}

static void begin(u8 cmd, u8 atk)
{
    memset(&btl_res, 0, sizeof(btl_res));
    for (u16 t = 0; t < BTL_N; t++) btl_res.taken[t] = btl_res.healed[t] = BTL_NONE;
    btl_res.stolen = 0xff;
    btl_res.msg = 0xff;
    btl_dog = golem_t = 0xff;
    btl_cover = za6 = 0;
    memset(btl_refl_to, 0xff, BTL_N);
    memset(&btl_refl, 0, sizeof(btl_refl));
    for (u16 t = 0; t < BTL_N; t++) btl_refl.taken[t] = btl_refl.healed[t] = BTL_NONE;
    btl_refl.stolen = 0xff;
    btl_refl.msg = 0xff;
    memset(&btl_wpn, 0, sizeof(btl_wpn));
    weapon_cast = btl_xkill = 0;
    zb2 = zb3 = 0xff;
    zba = zbc = zbd = 0;
    cmd_b5 = cmd;
    atk_b6 = atk;
    dmg_mod = TRUE;
    miss_if_immune_shown = TRUE;
}

static u8 saw_roll = 0xff;
u8 btl_tool_anim(u8 id)
{
    if (id != ITEM_FIRST_TOOL + 3) return id - ITEM_FIRST_TOOL;
    if (saw_roll == 0xff) saw_roll = btl_rand() & 3;
    return saw_roll ? 3 : 8;
}

bool btl_undodge;
u8 btl_split_n;
u8 btl_swd_pass, btl_retort_hit, btl_retort_from[4];
u8 btl_fight_hand = 0xff;
u8 btl_jump_left, btl_jump_spear;
bool btl_counter;
bool btl_free_cast;
u16 btl_back_mask;
u8 btl_party_relic2;
void btl_attack(u8 a, u8 cmd, u8 id, u16 targets)
{
    begin(cmd, cmd == CMD_ITEM || cmd == CMD_STEAL || cmd == CMD_DEF || cmd == CMD_ROW ? 0xff :
               cmd == CMD_TOOLS ? id - ITEM_FIRST_TOOL : id);
    BtlEnt *ae = &btl_ent[a];
    btl_weapon_spell = 0xff;
    btl_weapon_own = FALSE;
    switch (cmd) {
    case CMD_SKETCH:
        btl_sketch_target = 0;
        load_magic_prop(ATK_BATTLE);
        atk_b6 = 0xff;
        A.f3 |= 0x20;
        A.special = 0x55;
        A.power = A.hit = A.level = A.hitrate = 0;
        exec_attack(a, targets & 0x3f00);
        return;
    case CMD_TOOLS: {
        u8 tool = atk_b6;
        if (id == ITEM_BIO_BLASTER || id == ITEM_FLASH) {
            zbd = 0;
            load_magic_prop(ATK_BIO_BLAST_TOOL + id - ITEM_BIO_BLASTER);
            init_attacker(a);
            A.f2 |= 0x02;
            A.f3 |= 0x20;
            zba &= ~0x08;
            A.mp = 0;
            exec_attack(a, targets);
            return;
        }
        memset(&A, 0, sizeof(A));
        const u8 *ip = &item_prop[id * 30];
        A.f1 = 0x01; A.f2 = 0x22;
        A.special = 0xff;
        A.hitrate = ae->vigor;
        A.level = ae->level;
        A.power = ip[20];
        A.elem = ip[15];
        A.hit = ip[21];
        switch (tool) {
        case 0: A.status[1] = ST2_CONFUSE; break;
        case 3:
            if (btl_tool_anim(id) == 8) {
                atk_b6 = 8;
                A.power = 0;
                A.status[0] |= ST1_DEAD;
                A.f3 = 0x10;
                A.f1 |= 0x02;
            }
        case 5: A.f1 |= 0x20; break;
        case 4: A.special = 0x56; break;
        case 6: A.special = 0x57; break;
        case 7: A.f1 |= 0x40; break;
        }
        saw_roll = 0xff;
        zb3 &= ~0x04;
        exec_attack(a, targets);
        return;
    }
    case CMD_THROW: {
        zbd = 2;
        zb3 &= ~0x10;
        if (id >= ITEM_FIRE_SKEAN && id <= ITEM_BOLT_EDGE) {
            zbd = 0;
            load_magic_prop(ATK_FIRE_SKEAN + id - ITEM_FIRE_SKEAN);
            init_attacker(a);
            A.f2 |= 0x02;
            A.f3 |= 0x20;
            zba &= ~0x08;
            A.mp = 0;
            exec_attack(a, targets);
            return;
        }
        memset(&A, 0, sizeof(A));
        const u8 *ip = &item_prop[id * 30];
        A.f1 = 0x21; A.f2 = 0x22; A.f3 = 0x20;
        A.special = 0xff;
        A.hitrate = ae->vigor;
        A.level = ae->level;
        A.power = ip[20];
        A.elem = ip[15];
        if (id == ITEM_INVIZ_EDGE) A.status[0] |= ST1_VANISH;
        else if (id == ITEM_SHADOW_EDGE) A.status[1] |= ST2_IMAGE;
        zb3 &= ~0x04;
        exec_attack(a, targets);
        return;
    }
    case CMD_BUSHIDO:
        if (id == ATK_RETORT) {
            ae->retal_flags ^= 0x01;
            if (ae->retal_flags & 0x01) return;
        }
        load_magic_prop(id);
        init_attacker(a);
        if (A.special == 0x36) {
            if (btl_swd_pass) { A.f2 |= 0x80; A.power >>= 2; } else A.f2 &= ~0x80;
        }
        A.mp = 0;
        btl_free_cast = FALSE;
        exec_attack(a, targets);
        return;
    case CMD_DEF:
        ae->aa1 |= 0x02;
        return;
    case CMD_RUNIC:
        ae->retal_flags |= 0x04;
        return;
    case CMD_ROW:
        ae->aa1 ^= 0x20;
        return;
    case CMD_POSSESS:
        load_magic_prop(ATK_BATTLE);
        A.f3 |= 0x20;
        A.special = 0x50;
        A.power = A.hit = A.level = A.hitrate = 0;
        exec_attack(a, targets);
        return;
    case CMD_STEAL:
        load_magic_prop(ATK_BATTLE);
        A.f3 |= 0x20;
        A.special = 0x52;
        A.power = A.hit = A.level = A.hitrate = 0;
        exec_attack(a, targets);
        return;
    case CMD_ITEM:
        item_b = id;
        dmg_mod = FALSE;
        zb3 &= ~0x80;
        if (id < 0xe6) {
            cmd_b5 = CMD_MAGIC;
            atk_b6 = item_prop[id * 30 + 18] & 0x3f;
            zbd = 0;
            load_magic_prop(atk_b6);
            init_attacker(a);
            A.f2 |= 0x02;
            A.f3 |= 0x20;
            zba &= ~0x08;
            A.mp = 0;
            exec_attack(a, targets);
            return;
        }
        item_attack_prop(id);
        if (A.special == 0x4d) btl_res.escape = 2;
        exec_attack(a, targets);
        return;
    }
    if (cmd == CMD_JUMP) {
        load_magic_prop(ATK_BATTLE);
        fight_attack_prop(a, btl_fight_hand <= 1 ? btl_fight_hand : !ae->atk[1] ? 0 : !ae->atk[0] ? 1 : rand_carry());
        A.f3 = 0x20;
        zb3 |= 0x20;
        zbd = btl_jump_spear ? 2 : 1;
    } else if (id == ATK_BATTLE || (id == ATK_SPECIAL && a < 4 && !btl_sketch_source && !(ae->st[3] & ST4_RAGE))) {
        load_magic_prop(ATK_BATTLE);
        fight_attack_prop(a, btl_fight_hand <= 1 ? btl_fight_hand : ae->atk[0] || !ae->atk[1] ? 0 : 1);
        zb2 &= ~0x02;
        zba |= 0x02;
    } else {
        load_magic_prop(id);
        init_attacker(a);
        if (btl_undodge) A.f3 |= 0x20;
        btl_undodge = FALSE;
        if (btl_weapon_follow == 2) {
            A.f2 |= 2;
            A.f3 |= 0x20;
            A.mp = 0;
        } else if (btl_weapon_follow) {
            A.f2 = (A.f2 & ~0x0c) | 2;
            zba |= 0x0c;
            if (A.f3 & 0x10) miss_if_immune_shown = FALSE;
            else A.f3 |= 0x20;
            A.mp = 0;
        }
        if (btl_free_cast) { A.f2 = 0x02; A.f3 |= 0x20; }
        if (id == ATK_SPECIAL) {
            fight_attack_prop(a, 0);
            A.special = 0xff;
        }
    }
    if (A.special != 0xff && A.special >= 0x80) A.special = 0xff;
    if (cmd == CMD_CAPTURE && A.power) A.special = 0x52;
    if (btl_sketch_source) ;
    else if ((cmd != CMD_MAGIC && cmd != 0x0c && cmd != 0x17 && cmd != 0x19) || btl_free_cast) A.mp = 0;
    else A.mp = btl_mp_cost(a, id == 0x99 && a < 4 ? atk_mp(id) : A.mp);
    btl_free_cast = FALSE;
    exec_attack(a, targets);
    if (cmd == CMD_JUMP && btl_jump_left) return;
    if ((weapon_cast & 0x40) && btl_rand() < 0x40) btl_weapon_spell = weapon_cast & 0x3f;
}

void btl_self_status(u8 i, u8 st_index, bool set)
{
    begin(CMD_MIMIC, 0xff);
    load_magic_prop(ATK_BATTLE);
    A.power = A.hit = 0;
    A.f3 = 0x20 | (set ? 0 : 0x04);
    A.special = 0xff;
    A.status[st_index >> 3] |= 1 << (st_index & 7);
    zb3 &= ~0x80;
    exec_attack(i, BTL_MASK(i));
}

typedef struct {
    s16 st[4];
    s16 ev, mev;
    u8 atk[2], hit[2], elem[2], wflags[2], wspecial[2], witem[2], wspell[2];
    u8 def, mdef, absorb, nul, weak, half, st2, st3;
    u16 immune12;
    u8 immune3;
    u8 relic[5];
    u8 block[2], hands, run;
} Equip;

static void calc_equip(const Char *c, Equip *q)
{
    static const s8 evade_tbl[16] = { 0, 10, 20, 30, 40, 50, -10, -20, -30, -40, -50 };
    memset(q, 0, sizeof(*q));
    const u8 *p = &char_prop_tbl[c->actor * 22];
    q->atk[0] = q->atk[1] = p[10];
    q->def = p[11]; q->mdef = p[12];
    q->ev = p[13]; q->mev = p[14];
    q->run = (((p[21] & 3) ^ 3) + 2);
    q->st[0] = c->vigor; q->st[1] = c->speed; q->st[2] = c->stamina; q->st[3] = c->mag;
    const u8 eq[6] = { c->weapon, c->shield, c->helmet, c->armor, c->relic1, c->relic2 };
    for (s16 k = 5; k >= 0; k--) {
        const u8 *ip = &item_prop[eq[k] * 30];
        q->immune12 |= ip[6] | ip[7] << 8;
        for (u16 j = 0; j < ITEM_PROTECT3_N; j++)
            if (item_protect3[j][0] == eq[k]) q->immune3 |= item_protect3[j][1];
        q->st3 |= ip[8];
        for (u16 r = 0; r < 5; r++) q->relic[r] |= ip[9 + r];
        if (q->relic[0] & 0x02) {
            if (!(q->relic[2] & 0x02)) q->relic[0] &= ~0x02;
            q->relic[2] |= 0x02;
        }
        u16 boost = ip[16] | ip[17] << 8;
        for (u16 j = 0; j < 4; j++, boost >>= 4) q->st[j] += (boost & 8) ? -(boost & 7) : (boost & 7);
        q->ev += evade_tbl[ip[26] & 15];
        q->mev += evade_tbl[ip[26] >> 4];
        u8 pow = ip[20];
        bool imp_item = (ip[2] & 0x40) != 0, imp = (c->status1 & ST1_IMP) != 0;
        if (imp != imp_item) pow = 1;
        if ((ip[0] & 7) == 1) {
            if (k >= 2) continue;
            u8 h = k == 0 ? 0 : 1;
            q->hands |= (eq[k] == 0xff ? 8 : 2) << (h ? 0 : 1);
            q->elem[h] = ip[15];
            q->atk[h] = min(q->atk[h] + pow, 255);
            q->hit[h] = ip[21];
            q->wspell[h] = ip[18];
            q->wflags[h] = ip[19];
            q->witem[h] = eq[k];
        } else {
            q->st2 |= ip[25];
            q->half |= ip[15];
            q->weak |= ip[24];
            q->absorb |= ip[22];
            q->nul |= ip[23];
            q->def = min(q->def + pow, 255);
            q->mdef = min(q->mdef + ip[21], 255);
        }
        u8 blk = ip[27];
        if (blk & 0x0c) {
            if (blk & 0x04) q->block[0] |= 1 << (blk & 3);
            if (blk & 0x08) q->block[1] |= 1 << (blk & 3);
        }
        if (k < 2) q->wspecial[k] = blk;
    }
    u8 e = q->hands >> 1;
    if (e == 1 || e == 4 || e == 9) q->atk[0] = 0;
    if (e == 2 || e == 8 || e == 12 || e == 6) q->atk[1] = 0;
    if ((e != 6 && e != 9) || !(q->relic[3] & 0x08)) { q->wflags[0] &= ~0x40; q->wflags[1] &= ~0x40; }
    if (q->relic[2] & 0x80) q->st[0] += q->st[0] >> 1;
}

static u8 clamp8(s16 v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static u8 invert_evade(u8 v) { u16 a = v >= 128 ? 255 : v * 2; a = (u8)-a; return a ? a : 255; }

static void fix_immune(BtlEnt *e)
{
    e->aa1 &= ~0x04;
    if (!(e->immune[0] & ST1_DEAD)) { e->immune[0] |= ST1_DEAD; e->aa1 |= 0x04; }
    if (e->nul & 0x08) e->immune[0] &= ~ST1_POISON;
}

#define BATTLE_SPEED (cfg_battle & 7)
void btl_calc_speed(u8 i)
{
    BtlEnt *e = &btl_ent[i];
    u8 k = (e->st[2] & ST3_SLOW) ? 0x20 : (e->st[2] & ST3_HASTE) ? 0x54 : 0x40;
    e->dc_add = k;
    u8 m = k + (k >> 1);
    u16 b = e->speed + 20;
    if (i >= 4) b = (b & 0xff) * (u8)(255 - BATTLE_SPEED * 24) >> 8;
    e->atb_const = mulu_hw(b & 0xff, m) >> 4;
}

static void equip_battle(u8 i, const Equip *qp)
{
    BtlEnt *e = &btl_ent[i];
    const Equip q = *qp;
    e->vigor = clamp8(q.st[0] * 2 > 255 ? 255 : q.st[0] * 2);
    e->speed = clamp8(q.st[1]);
    e->stamina = clamp8(q.st[2]);
    e->mag = clamp8(q.st[3]);
    e->evade = invert_evade(clamp8(q.ev));
    e->mevade = invert_evade(clamp8(q.mev));
    for (u16 h = 0; h < 2; h++) {
        e->atk[h] = q.atk[h]; e->hit[h] = q.hit[h]; e->elem[h] = q.elem[h]; e->wflags[h] = q.wflags[h];
        e->wspecial[h] = q.wspecial[h];
        hand_spell[i][h] = q.wspell[h];
    }
    e->def = q.def; e->mdef = q.mdef;
    e->absorb = q.absorb; e->nul = q.nul; e->weak = q.weak; e->half = q.half;
    u16 im = q.immune12;
    extern volatile u8 dbg_god;
    extern u8 btl_enemy_chars;
    if (DBGV(dbg_god) && !(btl_enemy_chars >> i & 1)) im |= item_prop[0xca * 30 + 6] | item_prop[0xca * 30 + 7] << 8;
    e->immune[0] = ~im; e->immune[1] = ~(im >> 8); e->immune[2] = ~q.immune3; e->immune[3] = 0xff;
    e->relic1 = (q.relic[0] & 0x7f) | (q.relic[1] & 0x80);
    btl_party_relic2 |= q.relic[1];
    e->relic3 = q.relic[2];
    e->relic4 = q.relic[3];
    e->relic5 = q.relic[4];
    e->mflags = (q.relic[4] & 0x80) | 0x10;
    e->block[0] = q.block[0]; e->block[1] = q.block[1];
    fix_immune(e);
}

void btl_core_char(u8 i, const Char *c, u8 row_back)
{
    BtlEnt *e = &btl_ent[i];
    love[i] = lover[i] = 0;
    memset(e, 0, sizeof(*e));
    Equip q;
    calc_equip(c, &q);
    e->present = TRUE;
    e->hp = c->hp; e->mp = c->mp; e->max_hp = char_max(c, FALSE); e->max_mp = char_max(c, TRUE);
    e->level = c->level;
    e->st[0] = c->status1;
    e->set[1] = q.st2;
    e->set[2] = q.st3;
    e->set[3] = c->status4 & (ST4_FLOAT | ST4_INTERCEPTOR);
    equip_battle(i, &q);
    e->aa1 = row_back ? 0x20 : 0;
    e->prev_attacker = e->retal_target = e->retal_cmd_target = e->retal_attack_target = 0xff;
    e->retal_item_target = e->retal_elem_target = 0xff;
    btl_calc_speed(i);
    update_status_one(i);
    steal_items[i][0] = steal_items[i][1] = 0xff;
}

void btl_core_reequip(u8 i, const Char *c)
{
    Equip q;
    calc_equip(c, &q);
    equip_battle(i, &q);
    update_status_one(i);
}

void btl_core_monster(u8 i, const u8 *p, u8 vigor)
{
    BtlEnt *e = &btl_ent[i];
    love[i] = lover[i] = 0;
    memset(e, 0, sizeof(*e));
    e->present = TRUE;
    e->def = p[5]; e->mdef = p[6];
    e->mp = e->max_mp = p[10] | p[11] << 8;
    e->hp = e->max_hp = p[8] | p[9] << 8;
    e->stamina = min((e->max_hp >> 9) + 16, 40);
    e->atk[0] = p[1];
    e->evade = invert_evade(p[3]);
    e->mevade = invert_evade(p[4]);
    e->hit[0] = p[2];
    e->level = p[16];
    e->speed = p[0];
    e->mag = min(p[7] + (p[7] >> 1), 255);
    e->retal_flags = p[30] & 0x82;
    e->mstatus = p[19];
    e->vigor = vigor;
    e->special_prop = p[31];
    e->weak = p[25];
    e->immune[0] = ~p[20]; e->immune[1] = ~p[21]; e->immune[2] = ~p[22]; e->immune[3] = 0xff;
    e->set[0] = p[27]; e->set[1] = p[28];
    e->set[2] = p[29] & ~ST3_DANCE;
    e->set[3] = (p[30] & (ST4_RERAISE | ST4_FLOAT)) | ((p[29] & 0x01) ? ST4_FLOAT : 0);
    e->absorb = p[23]; e->nul = p[24];
    e->mflags = p[18];
    e->prev_attacker = e->retal_target = e->retal_cmd_target = e->retal_attack_target = 0xff;
    e->retal_item_target = e->retal_elem_target = 0xff;
    fix_immune(e);
    btl_calc_speed(i);
    update_status_one(i);
}

void btl_core_rage(u8 i, const RageDef *r)
{
    BtlEnt *e = &btl_ent[i];
    const u8 *p = r->p;
    e->special_anim = r->anim;
    e->special_prop = p[9];
    e->weak |= p[4];
    e->immune[0] &= ~p[0]; e->immune[1] &= ~p[1]; e->immune[2] &= ~p[2];
    e->set[0] = p[5]; e->set[1] = p[6];
    e->set[2] = p[7] & ~ST3_DANCE;
    e->set[3] = (p[8] & (ST4_RERAISE | ST4_FLOAT)) | ((p[7] & 0x01) ? ST4_FLOAT : 0);
    if (p[8] & ST4_RAGE) e->relic4 |= 0x40;
    e->absorb |= p[3];
    fix_immune(e);
    update_status_one(i);
}

void btl_core_absent(u8 i) { memset(&btl_ent[i], 0, sizeof(BtlEnt)); }

u8 btl_alive(u8 i)
{
    BtlEnt *e = &btl_ent[i];
    return e->present && !(e->st[0] & (ST1_DEAD | ST1_PETRIFY)) && !(e->st[3] & ST4_HIDE);
}

bool btl_can_act(u8 i)
{
    BtlEnt *e = &btl_ent[i];
    return !(e->st[0] & ST1_PETRIFY) && !(e->st[1] & ST2_SLEEP) && !(e->st[2] & ST3_STOP) && !(e->st[3] & ST4_FROZEN);
}

u16 btl_timer_counter(void) { return battle_counter_3a44; }
void btl_timer_reset(void) { battle_counter_3a44 = 0; }

u8 btl_dec_counters(u8 *ev)
{
    u8 k = dec_slot++ & 15;
    if (k >= 10) {
        if (k == 11) {
            battle_counter_3a44++;
            for (u16 i = 0; i < BTL_N; i++)
                if (btl_ent[i].present && !(btl_ent[i].st[0] & (ST1_PETRIFY | ST1_DEAD))) btl_mon_timer[i]++;
        }
        return 0xff;
    }
    BtlEnt *e = &btl_ent[k];
    if (!e->present) return 0xff;
    u16 c = e->dc + e->dc_add;
    e->dc = c;
    if (c < 256) return 0xff;
    u8 expired = 0;
    bool newdot = FALSE, doom = FALSE;
    if (e->stop_ctr) {
        if (--e->stop_ctr) return 0xff;
        expired = 0x01;
    } else {
        if (e->st[0] & (ST1_DEAD | ST1_PETRIFY)) return 0xff;
        if (e->condemn >= 2 && --e->condemn == 1) doom = TRUE;
        if (!e->pending && (e->retal_flags & 0x18)) {
            u8 kind = 0;
            if (e->retal_flags & 0x10) { e->retal_flags &= ~0x10; kind = e->st[0] & ST1_POISON; }
            else { e->retal_flags &= ~0x08; kind = (e->st[1] & ST2_SAP) ? ST2_SAP : e->st[2] & ST3_REGEN; }
            if (kind) { e->pending = BTL_EV_DOT; e->dot_kind = kind; newdot = TRUE; }
        }
    }
    if (e->reflect_ctr && !--e->reflect_ctr) expired |= 0x02;
    if (e->freeze_ctr && !--e->freeze_ctr) expired |= 0x04;
    if (e->sleep_ctr && !--e->sleep_ctr) expired |= 0x08;
    if (expired) { e->extra = expired; *ev = BTL_EV_TIMER; if (doom) e->condemn = 2; return k; }
    if (doom) { *ev = BTL_EV_DOOM; return k; }
    if (!e->stop_ctr) {
        u8 n = ++e->dot_ctr & 7;
        if (n == 2) e->retal_flags |= 0x10;
        else if (n == 0 || n == 4) e->retal_flags |= 0x08;
    }
    if (newdot) { *ev = BTL_EV_DOT; return k; }
    return 0xff;
}

void btl_status_action(u8 i, u8 ev)
{
    BtlEnt *e = &btl_ent[i];
    begin(CMD_MIMIC, 0xff);
    load_magic_prop(ATK_BATTLE);
    A.power = A.hit = A.level = A.hitrate = 0;
    A.f3 = 0x20;
    A.special = 0xff;
    zb3 &= ~0x80;
    if (ev == BTL_EV_TIMER) {
        u8 x = e->extra;
        e->extra = 0;
        if (x & 0x01) A.status[2] |= ST3_STOP;
        if (x & 0x02) A.status[2] |= ST3_REFLECT;
        if (x & 0x04) A.status[3] |= ST4_FROZEN;
        if ((x & 0x08) && (e->st[1] & ST2_SLEEP)) A.status[1] |= ST2_SLEEP;
        A.f3 |= 0x04;
        exec_attack(i, BTL_MASK(i));
        return;
    }
    u8 kind = e->dot_kind;
    e->pending = 0;
    if (!e->present) return;
    zb3 &= ~0x90;
    A.f1 = 0x68;
    A.f3 = 0x20 | (kind == ST3_REGEN ? 0x01 : 0);
    if (kind == ST1_POISON) {
        zbd = e->poison_mult;
        e->poison_mult = min(e->poison_mult + 2, 14);
        A.elem = 0x08;
    }
    u16 d = (u32)e->max_hp * e->stamina >> 8 >> 2;
    A.power = d >= 254 ? 255 : d + 2;
    A.level = A.hitrate = 0;
    exec_attack(i, BTL_MASK(i));
}
