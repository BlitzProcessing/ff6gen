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
static void mon_ground(u8 i);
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
    jumping = mon_air = 0;
    memset(mon_took, 0, sizeof(mon_took));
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
    if (e >= 4 && (mon_air >> (e - 4) & 1)) mon_ground(e - 4);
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
    if (!(v & 0x80)) { cur = 0; v &= ~0x40; }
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
            else if (!ch && (c == 0x05 || c == CMD_CAPTURE || c == CMD_JUMP)) {
                Action j = ai_action(i, c == 0x05 ? ACT_STEAL : c == CMD_CAPTURE ? ACT_CAPTURE : ACT_JUMP, 0, t, TG_STEAL);
                cl_add_cmd(&j);
            }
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
