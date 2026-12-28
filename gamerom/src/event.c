#include "game.h"
#include "battle_data.h"
static u8 average_level(void);

EventState ev;
extern u8 event_bits[0x700 / 8];
u8 *const npc_bits_ptr = event_bits + 0x60;
extern u32 gil;
bool battle_pending;
u8 battle_group, battle_bg;
extern u8 battle_switches[32];
extern u16 event_vars[16];
extern u8 char_flags[16];
extern u16 found_item;

void switch_set(u16 n, bool on)
{
    if (on) event_bits[n >> 3] |= 1 << (n & 7);
    else event_bits[n >> 3] &= ~(1 << (n & 7));
}

#define STUB_BASE 0x800000u
u8 ev_stub[16] __attribute__((used));
#define stub ev_stub
volatile u8 dbg_stub DBG_RAM;

extern volatile u8 dbg_ev_bad[4];
static inline u8 eb(u32 pc) { return pc >= STUB_BASE ? stub[pc - STUB_BASE] : ff6_event[pc]; }
static inline u32 eaddr(u32 pc) { return eb(pc) | (eb(pc + 1) << 8) | ((u32)eb(pc + 2) << 16); }

bool event_next_game_over(void) { return event_running() && eb(ev.pc) == 0xb2 && eaddr(ev.pc + 1) == 0x05ea9; }
bool event_next_song(void) { return event_running() && eb(ev.pc + (event_next_game_over() ? 4 : 0)) == 0xf0; }

void event_init(void)
{
    memset(&ev, 0, sizeof(ev));
}

static bool ev_dlg;
void event_start(u32 pc)
{
    ev_dlg = FALSE;
    ev.pc = pc;
    ev.stack[0] = NO_EVENT;
    ev.loop_start[0] = pc;
    ev.sp = 1;
    ev.loop_count[1] = 1;
    ev.wait_flags = 0;
    ev.pause = 0;
}

void dbg_stub_run(void)
{
    if (DBGV(dbg_stub) && !event_running()) { dbg_stub = 0; event_start(STUB_BASE); }
}

bool event_startup_pending(void) { return (ev.pc == STUB_BASE + 6 || ev.pc == STUB_BASE + 7) && ev.sp == 1; }

void event_push_startup(u32 init)
{
    stub[0] = 0xb2; stub[1] = init; stub[2] = init >> 8; stub[3] = init >> 16;
    stub[4] = 0xd3; stub[5] = 0xcf; stub[6] = 0xfd; stub[7] = 0xfe;
    switch_set(0x1cf, TRUE);
    if (ev.sp == 0) event_start(STUB_BASE);
    else {
        ev.stack[ev.sp] = ev.pc;
        ev.loop_start[ev.sp] = STUB_BASE;
        ev.sp++;
        ev.loop_count[ev.sp] = 1;
        ev.pc = STUB_BASE;
    }
    Obj *p = player();
    p->move_saved = p->move;
}

static u8 obj_num(u8 n)
{
    if (n < 0x31) return n;
    u8 i = n - 0x31;
    if (i >= nactive) return OBJ_NONE;
    u8 k = active[i];
    if (k < OBJ_CAMERA && (obj[k].flags & 7) == cur_party) return k;
    return OBJ_NONE;
}

static void call(u32 ret, u32 target, u8 count)
{
    if (ev.sp >= 15) { ev.pc = NO_EVENT; return; }
    ev.stack[ev.sp] = ret;
    ev.loop_start[ev.sp] = target;
    ev.sp++;
    ev.loop_count[ev.sp] = count;
    ev.pc = target;
}

static void do_return(void)
{
    if (--ev.loop_count[ev.sp]) { ev.pc = ev.loop_start[ev.sp - 1]; return; }
    ev.sp--;
    ev.pc = ev.stack[ev.sp];
    if (ev.sp == 0) {
        Obj *p = player();
        p->move = p->move_saved;
        extern u16 pad_latched;
        if (ev_dlg) pad_latched = 0;
    }
}

static void set_case_bits(u16 mask)
{
    event_bits[0x34] = mask;
    event_bits[0x35] = mask >> 8;
}

static void give_item(u8 item);
static void char_prop(u8 c, u8 actor);

void event_exec(void)
{
    static u8 ev_frame;
    if (!(++ev_frame & 3)) obj_sort();
    if (ev.pause) { ev.pause--; return; }
    if (sort_pending) return;
    event_bits[0x36] = (event_bits[0x36] & 0xe0) | (1 << (player()->facing & 3)) | ((pad & BTN_CONFIRM) ? 0x10 : 0);
    if (ev.wait_flags & 0x80) {
        Obj *o = &obj[ev.wait_obj];
        if (o->move & 0x0f) return;
        ev.wait_flags &= 0x7f;
    } else if (ev.wait_flags & 0x40) {
        if (fade_state) return;
        ev.wait_flags &= 0xbf;
        return;
    } else if (ev.wait_flags & 0x20) {
        extern s16 coll_scroll_x, coll_scroll_y;
        extern bool coll_scrolling;
        if (coll_scrolling) {
            static u16 t;
            s16 x = (s16)(bgs[0].pos_x >> 12) + 7 - coll_scroll_x, y = (s16)(bgs[0].pos_y >> 12) + 7 - coll_scroll_y;
            if ((x < -1 || x > 1 || y < -1 || y > 1) && ++t < 300) return;
            t = 0;
            for (u16 i = 0; i < 3; i++) bgs[i].espd_x = bgs[i].espd_y = 0;
            coll_scrolling = FALSE;
        } else if (bgs[0].espd_x || bgs[0].espd_y) return;
        ev.wait_flags &= 0xdf;
    }
    for (u16 guard = 0; guard < 512; guard++) {
        if (guard && (ev.pause || ev.wait_flags)) return;
        u32 pc = ev.pc;
        if (pc == NO_EVENT) return;
        if (sort_pending) return;
        u8 op = eb(pc);
        u8 a1 = eb(pc + 1), a2 = eb(pc + 2), a3 = eb(pc + 3);
        if (DBG) dbg_log_put(1, op, pc, a1);
        if (op < 0x35) {
            u8 k = obj_num(op);
            Obj *o = &obj[k];
            o->move = (o->move & 0xf0) | MOVE_SCRIPT;
            o->steps = 0;
            o->script = pc + 2;
            bool wait = (a1 & 0x80) && k != OBJ_NONE;
            if (wait) { ev.wait_obj = k; ev.wait_flags |= 0x80; }
            ev.pc = pc + 2 + (a1 & 0x7f);
            if (wait) return;
            continue;
        }
        switch (op) {
        case 0x35: ev.wait_obj = obj_num(a1); if (ev.wait_obj != OBJ_NONE) ev.wait_flags |= 0x80; ev.pc += 2; return;
        case 0x36: obj[obj_num(a1)].move &= ~0x10; ev.pc += 2; break;
        case 0x78: obj[obj_num(a1)].move |= 0x10; ev.pc += 2; break;
        case 0x37: {
            u8 k = obj_num(a1);
            obj[k].gfx = a2;
            if (k < 16) chars[k].gfx = a2;
            ev.pc += 3;
            break;
        }
        case 0x38: camera_locked = TRUE; ev.pc++; break;
        case 0x39: camera_locked = FALSE; ev.pc++; break;
        case 0x3a: { Obj *p = player(); p->move = p->move_saved = MOVE_USER; ev.pc++; break; }
        case 0x3b: player()->move = MOVE_SCRIPT; ev.pc++; break;
        case 0x3c:
            party_slot[0] = obj_num(a1);
            party_slot[1] = a2 < 0x80 ? obj_num(a2) : OBJ_NONE;
            party_slot[2] = a2 < 0x80 && a3 < 0x80 ? obj_num(a3) : OBJ_NONE;
            party_slot[3] = a2 < 0x80 && a3 < 0x80 && eb(pc + 4) < 0x80 ? obj_num(eb(pc + 4)) : OBJ_NONE;
            if (party_slot[1] == OBJ_NONE) party_slot[2] = party_slot[3] = OBJ_NONE;
            sort_pending = TRUE;
            ev.pc += 5;
            break;
        case 0x3d: {
            u8 k = obj_num(a1);
            if (!(obj[k].flags & OBJ_ENABLED)) {
                obj[k].flags = (obj[k].flags & 0x3f) | OBJ_ENABLED;
                if (k < 16) char_flags[k] |= OBJ_ENABLED;
            }
            ev.pc += 2;
            break;
        }
        case 0x3e: {
            u8 k = obj_num(a1);
            Obj *o = &obj[k];
            if (o->flags & OBJ_ENABLED) {
                o->flags &= 0x3f;
                o->move_saved = 0;
                for (u16 s = 0; s < 4; s++)
                    if (party_slot[s] == k) { for (u16 t = s; t < 4; t++) party_slot[t] = OBJ_NONE; break; }
                if (objmap[o->mapcell] == k * 2) objmap[o->mapcell] = 0xff;
                if (k < 16) char_flags[k] &= 0x3f;
            }
            ev.pc += 2;
            break;
        }
        case 0x3f: {
            for (u16 i = 0; i < 16; i++) obj[i].flags = char_flags[i];
            Obj *o = &obj[a1];
            u8 slot = 0;
            if (a2) {
                for (u8 s = 0; s < 4; s++) {
                    bool used = FALSE;
                    for (u16 i = 0; i < 16; i++)
                        if ((obj[i].flags & OBJ_ENABLED) && (obj[i].flags & 7) == a2 && ((obj[i].flags >> 3) & 3) == s) used = TRUE;
                    slot = s;
                    if (!used) break;
                }
            }
            o->flags = (o->flags & 0xe0) | (slot << 3) | (a2 & 7);
            o->move_saved = 0;
            for (u16 s = 0; s < 4; s++)
                if (party_slot[s] == a1) { for (u16 t = s; t < 4; t++) party_slot[t] = OBJ_NONE; break; }
            char_flags[a1] = o->flags;
            ev.pc += 3;
            break;
        }
        case 0x40: char_prop(a1, a2); ev.pc += 3; break;
        case 0x41: {
            u8 k = obj_num(a1);
            Obj *o = &obj[k];
            if ((o->flags & OBJ_ENABLED) && !(o->flags & OBJ_VISIBLE)) {
                o->flags |= OBJ_VISIBLE;
                o->attr_top = (o->attr_top & 0xcf) | 0x20;
                o->attr_btm = (o->attr_btm & 0xcf) | 0x20;
                if (k < 16) char_flags[k] |= OBJ_VISIBLE;
            }
            ev.pc += 2;
            break;
        }
        case 0x42: {
            u8 k = obj_num(a1);
            Obj *o = &obj[k];
            o->flags &= 0x7f;
            o->move_saved = 0;
            if (objmap[o->mapcell] == k * 2) objmap[o->mapcell] = 0xff;
            o->move &= 0xf0;
            if (k < 16) char_flags[k] &= 0x7f;
            ev.pc += 2;
            break;
        }
        case 0x43: {
            Obj *o = &obj[obj_num(a1)];
            o->attr_top = (o->attr_top & 0xf1) | ((a2 & 7) << 1);
            o->attr_btm = (o->attr_btm & 0xf1) | ((a2 & 7) << 1);
            ev.pc += 3;
            break;
        }
        case 0x44: { Obj *o = &obj[obj_num(a1)]; o->spr = (o->spr & 0x1f) | (a2 & 0xe0); ev.pc += 3; break; }
        case 0x45: sort_pending = TRUE; ev.pc++; break;
        case 0x46:
            cur_party = a1;
            party_slot[0] = party_slot[1] = party_slot[2] = party_slot[3] = OBJ_NONE;
            ev.pc += 2;
            break;
        case 0x47: {
            extern void get_top_char(void);
            get_top_char();
            extern void push_char_flags(void);
            push_char_flags();
            ev.pc++;
            break;
        }
        case 0x48: case 0x4b:
            dlg_open_id((a1 | (a2 << 8)) & 0x1fff, a2 << 8);
            ev_dlg = TRUE;
            if (op == 0x48) { ev.pc += 3; break; }
            ev.pc += 3;
            call(ev.pc, 0x0001, 1);
            return;
        case 0x49: if (dlg_state != DLG_CLOSED) return; ev.pc++; break;
        case 0x4a: if (dlg_state != DLG_WAIT_PAGE && dlg_state != DLG_WAIT_CLOSE) return; ev.pc++; break;
        case 0x4c: case 0x4d:
            battle_group = a1;
            battle_bg = a2;
            battle_pending = TRUE;
            map_flags = op == 0x4d ? 0xe0 : 0xc0;
            ev.pc += 3;
            return;
        case 0x8e:
            battle_group = box_group;
            battle_bg = 0x3f;
            battle_pending = TRUE;
            map_flags = 0xc0;
            ev.pc++;
            return;
        case 0x4e: ev.pc++; return;
        case 0x4f: restore_pending = TRUE; ev.pc++; break;
        case 0x50: case 0x52: {
            extern void color_mod(bool sprites, u8 f, u8 first, u8 last);
            color_mod(op == 0x52, a1, op == 0x50 && (u8)((a1 >> 5) - 1) < 2 ? 4 : 0, 127);
            ev.pc += 2;
            return;
        }
        case 0x51: case 0x53: {
            extern void color_mod(bool sprites, u8 f, u8 first, u8 last);
            color_mod(op == 0x53, a1, a2, a3);
            ev.pc += 4;
            return;
        }
        case 0x54: { extern void fixed_color_off(void); fixed_color_off(); ev.pc++; break; }
        case 0x55: { extern void field_flash(u8 c); field_flash(a1); ev.pc += 2; break; }
        case 0x56: case 0x57: { extern void fixed_color(bool sub, u8 v); fixed_color(op == 0x57, a1); ev.pc += 2; break; }
        case 0x58: { extern u8 shake_mode; shake_mode = a1; ev.pc += 2; break; }
        case 0x59: fade_in(a1); ev.pc += 2; break;
        case 0x5a: fade_out(a1); ev.pc += 2; break;
        case 0x96: fade_in(0x10); ev.pc++; break;
        case 0x97: fade_out(0x10); ev.pc++; break;
        case 0x5b: fade_state = 0; ev.pc++; break;
        case 0x5c: ev.wait_flags |= 0x40; ev.pc++; break;
        case 0x5d: case 0x70: case 0x5e: case 0x71: case 0x5f: case 0x72: {
            bool alt = op >= 0x70;
            BGScroll *b = &bgs[op - (alt ? 0x70 : 0x5d)];
            b->espd_x = (s8)a1 < 0 && !alt ? (s16)~((u16)(u8)~a1 << 4) : (s16)(s8)a1 * 16;
            b->espd_y = (s8)a2 < 0 && !alt ? (s16)~((u16)(u8)~a2 << 4) : (s16)(s8)a2 * 16;
            ev.pc += 3;
            break;
        }
        case 0x60: obj_set_pal_slot(a1 - 8, a2); ev.pc += 3; break;
        case 0x61: { extern void filter_pal(u8 f, u8 first, u8 last); filter_pal(a1, a2, a3); ev.pc += 4; break; }
        case 0x62: start_mosaic(a1); ev.pc += 2; break;
        case 0x63: { extern void field_flashlight(u8 size); field_flashlight(a1); ev.pc += 2; break; }
        case 0x64: ev.pc += 3; break;
        case 0x65: { extern void field_anim_rate(u8 slot, u8 rate); field_anim_rate(a1, a2); ev.pc += 3; break; }
        case 0x6a: case 0x6b: {
            u16 w = a1 | (a2 << 8);
            push_party_map();
            if (op == 0x6a) { fade_out(0x10); ev.wait_flags |= 0x40; }
            else fade_state = 0;
            map_load_pending = TRUE;
            map_flags = eb(pc + 5);
            if (w & 0x200) { parent.map = w & 0x1ff; parent.x = a3; parent.y = eb(pc + 4); }
            u16 m = w & 0x1ff;
            next_map = w;
            if (m == 0x1fe) {
                next_map = (w & 0xfe00) | parent.map;
                next_x = parent.x;
                next_y = parent.y;
                next_facing = parent.map < 3 ? parent.facing : (a2 >> 4) & 3;
            } else if (m == 0x1ff) {
                static const s8 dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
                u8 f = (parent.facing & 3) ^ 2;
                next_map = (w & 0xfe00) | parent.map;
                next_x = parent.x + dx[f];
                next_y = parent.y + dy[f];
                next_facing = f;
            } else {
                next_x = a3;
                next_y = eb(pc + 4);
                next_facing = (a2 >> 4) & 3;
            }
            next_title = (a2 & 0x08) != 0;
            next_z = (a2 & 0x04) ? 1 : 2;
            ev.pc += 6;
            return;
        }
        case 0x6c:
            parent.map = a1 | (a2 << 8);
            parent.x = a3;
            parent.y = eb(pc + 4);
            parent.facing = eb(pc + 5);
            ev.pc += 6;
            break;
        case 0x73: case 0x74: {
            u8 x0 = a1, y0 = a2 & 0x3f, bg = a2 >> 6, w = a3, h = eb(pc + 4);
            for (u16 j = 0; j < h; j++)
                for (u16 i = 0; i < w; i++)
                    if (bg < 2) map_set_bg(bg, x0 + i, y0 + j, eb(pc + 5 + j * w + i));
                    else if (bg == 2) map_set_bg3(x0 + i, y0 + j, eb(pc + 5 + j * w + i));
            ev.pc += 5 + w * h;
            if (pc == 0x8e56 && cur_map_id == 0xbb) {
                static const u8 edge[][2] = { { 6, 9 }, { 6, 20 }, { 6, 21 }, { 6, 22 }, { 6, 23 },
                    { 22, 9 }, { 22, 10 }, { 22, 11 }, { 22, 12 }, { 22, 20 }, { 22, 21 }, { 22, 22 }, { 22, 23 } };
                for (u16 i = 0; i < sizeof(edge) / sizeof(edge[0]); i++) {
                    map_set_bg(0, edge[i][0], edge[i][1], 0x1e);
                    map_set_bg(1, edge[i][0], edge[i][1], 0xf4);
                }
            }
            return;
        }
        case 0x75: ev.pc++; return;
        case 0x77:
            if (a1 < NUM_CHARS) {
                Char *ch = &chars[a1];
                u8 avg = average_level();
                if (avg >= ch->level) {
                    u16 hp = ch->max_hp, mp = ch->max_mp;
                    for (u16 x = ch->level - 1; x < avg - 1; x++) { hp += level_up_hp[x]; mp += level_up_mp[x]; }
                    ch->level = avg;
                    ch->hp = ch->max_hp = min(hp, 9999);
                    ch->mp = ch->max_mp = min(mp, 999);
                    update_abilities(ch);
                }
                u32 exp = 0;
                for (u16 l = 1; l < ch->level; l++) exp += level_up_exp[l - 1];
                ch->exp = exp * 8;
            }
            ev.pc += 2;
            break;
        case 0x79:
            for (u16 i = 0; i < 16; i++)
                if ((obj[i].flags & OBJ_ENABLED) && (obj[i].flags & 7) == a1) obj[i].map = a2 | (a3 << 8);
            ev.pc += 4;
            break;
        case 0x7a: obj[obj_num(a1)].event = a2 | (a3 << 8) | ((u32)eb(pc + 4) << 16); ev.pc += 5; break;
        case 0x7b: { extern void restore_default_party(void); restore_default_party(); ev.pc++; break; }
        case 0x7c: obj[obj_num(a1)].move |= 0x40; ev.pc += 2; break;
        case 0x7d: obj[obj_num(a1)].move &= ~0x40; ev.pc += 2; break;
        case 0x7e:
            for (u16 i = 0; i < 16; i++) {
                Obj *o = &obj[i];
                if (!(o->flags & OBJ_ENABLED) || (o->flags & 7) != cur_party) continue;
                if (objmap[o->mapcell] == i * 2) objmap[o->mapcell] = 0xff;
                o->x = (s32)(a1 * 16) << 8;
                o->y = (s32)(a2 * 16) << 8;
                obj_set_mapcell(o);
            }
            next_x = a1; next_y = a2;
            reload_same_map = TRUE;
            map_load_pending = TRUE;
            ev.pc += 3;
            return;
        case 0x7f: { extern void char_name(u8 c, u8 n); char_name(a1, a2); ev.pc += 3; break; }
        case 0x80: give_item(a1); ev.pc += 2; break;
        case 0x81: ev.pc += 2; break;
        case 0x82: { extern u8 default_party; default_party = 1; ev.pc++; break; }
        case 0x84: gil = min(gil + (a1 | (a2 << 8)), 9999999); ev.pc += 3; break;
        case 0x85: {
            u16 n = a1 | (a2 << 8);
            if (ev.pc == 0x8fc9) n = 80;
            switch_set(0x1be, FALSE);
            if (gil >= n) gil -= n; else switch_set(0x1be, TRUE);
            ev.pc += 3;
            break;
        }
        case 0x86: case 0x87: {
            extern u8 espers_owned[4];
            u8 e = a1 - 0x36;
            if (op == 0x86) espers_owned[(e >> 3) & 3] |= 1 << (e & 7);
            else {
                espers_owned[(e >> 3) & 3] &= ~(1 << (e & 7));
                for (u16 c = 0; c < NUM_CHARS; c++) if (chars[c].esper == e) chars[c].esper = 0xff;
            }
            ev.pc += 2;
            break;
        }
        case 0x88: case 0x89: case 0x8a: {
            u8 k = obj_num(a1);
            if (k < 16) {
                u16 s = chars[k].status1 | (chars[k].status4 << 8), v = a2 | (a3 << 8);
                s = op == 0x88 ? (s & v) : op == 0x89 ? (s | v) : (s ^ v);
                chars[k].status1 = s;
                chars[k].status4 = s >> 8;
            }
            ev.pc += 4;
            break;
        }
        case 0x8b: case 0x8c: {
            u8 k = obj_num(a1);
            if (k < 16) {
                Char *c = &chars[k];
                u16 *cur_v = op == 0x8b ? &c->hp : &c->mp, max_v = char_max(c, op == 0x8c);
                if ((a2 & 0x7f) == 0x7f) *cur_v = max_v;
                else {
                    u16 d = op == 0x8b ? 1 << (a2 & 7) : 0;
                    if (!(a2 & 0x80)) *cur_v = min(*cur_v + d, max_v);
                    else if (*cur_v && d) *cur_v = *cur_v > d ? *cur_v - d : 1;
                }
            }
            ev.pc += 3;
            break;
        }
        case 0x8d:
            if (a1 < NUM_CHARS) {
                Char *ch = &chars[a1];
                ch->esper = 0xff;
                for (u8 *e = &ch->weapon; e <= &ch->relic2; e++)
                    if (*e != 0xff) { add_item(*e); *e = 0xff; }
            }
            ev.pc += 2;
            break;
        case 0x91: ev.pause = 15; ev.pc++; return;
        case 0x92: ev.pause = 30; ev.pc++; return;
        case 0x93: ev.pause = 45; ev.pc++; return;
        case 0x94: ev.pause = 60; ev.pc++; return;
        case 0x95: ev.pause = 120; ev.pc++; return;
        case 0xb4: ev.pause = a1; ev.pc += 2; return;
        case 0xb5:
            ev.pause = a1 * 15;
            if (ev.pc == 0x29907) ev.pause = 30 * 15;
            ev.pc += 2;
            return;
        case 0x98: { extern void name_run(u8 c); name_run(a1); ev.pc += 2; return; }
        case 0x99: {
            extern void party_run(u8 n, u16 forced);
            party_run(a1, a2 | a3 << 8);
            ev.pc += 4;
            return;
        }
        case 0x9b: { extern void shop_run(u8 k); shop_run(a1); ev.pc += 2; return; }
        case 0xa0: {
            u8 f = eb(ev.pc + 5);
            FieldTimer *t = &field_timer[(f >> 2) & 3];
            t->n = a1 | eb(ev.pc + 2) << 8;
            t->ev = eb(ev.pc + 3) | eb(ev.pc + 4) << 8 | (u32)(f & 3) << 16;
            t->flags = f;
            ev.pc += 6;
            break;
        }
        case 0xa1: {
            FieldTimer *t = &field_timer[a1 & 3];
            t->n = 0; t->ev = 0; t->flags = 0;
            ev.pc += 2;
            break;
        }
        case 0xa2: ev.pc++; field_ovl_clear(); break;
        case 0xa9: case 0xaa: {
            extern void cutscene(u8 which);
            ev.pc++;
            cutscene(op);
            return;
        }
        case 0xab: ev.pc++; break;
#ifdef DEMO
        case 0xae: ev.pc++; break;
#else
        case 0xae: { extern void train_run(void); ev.pc++; train_run(); return; }
#endif
        case 0xac: ev.pc++; break;
        case 0xb0:
            ev.pc += 2;
            ev.loop_start[ev.sp] = ev.pc;
            ev.sp++;
            ev.loop_count[ev.sp] = a1;
            break;
        case 0xb1:
            if (--ev.loop_count[ev.sp]) ev.pc = ev.loop_start[ev.sp - 1];
            else { ev.sp--; ev.pc++; }
            break;
        case 0xbc:
            if (switch_on(a1 | (a2 << 8))) { ev.sp--; ev.pc += 3; }
            else ev.pc = ev.loop_start[ev.sp - 1];
            return;
        case 0xb2: call(pc + 4, a1 | (a2 << 8) | ((u32)a3 << 16), 1); break;
        case 0xb3: call(pc + 5, a2 | (a3 << 8) | ((u32)eb(pc + 4) << 16), a1); break;
        case 0xb6: {
            ev.pc = eaddr(pc + 1 + choice_sel * 3);
            choice_sel = 0;
            break;
        }
        case 0xb7:
            if (!((battle_switches[a1 >> 3] >> (a1 & 7)) & 1)) ev.pc = a2 | (a3 << 8) | ((u32)eb(pc + 4) << 16);
            else ev.pc += 5;
            break;
        case 0xb8: battle_switches[a1 >> 3] |= 1 << (a1 & 7); ev.pc += 2; break;
        case 0xb9: battle_switches[a1 >> 3] &= ~(1 << (a1 & 7)); ev.pc += 2; break;
        case 0xbd: if (field_rand() & 0x80) ev.pc = eaddr(pc + 1); else ev.pc += 4; break;
        case 0xbe: {
            u8 n = a1;
            u32 end = pc + 2 + n * 3;
            u32 to = 0;
            for (u16 i = 0; i < n && !to; i++) {
                u32 v = eaddr(pc + 2 + i * 3);
                if (switch_on(0x1a0 + (v >> 20))) to = v & 0x3ffff;
            }
            if (to) call(end, to, 1); else ev.pc = end;
            break;
        }
        case 0xde: case 0xdf: case 0xe0: case 0xe1: case 0xe2: case 0xe3: case 0xe4: {
            u16 m = 0;
            for (u16 i = 0; i < 16; i++) {
                u8 f = obj[i].flags;
                if (op == 0xde && (f & 7) == cur_party && (f & 7)) m |= 1 << i;
                if (op == 0xdf && (f & OBJ_ENABLED)) m |= 1 << i;
                if (op == 0xe3 && (f & 7)) m |= 1 << i;
            }
            if (op == 0xe2 && party_slot[0] < 16) m = 1 << party_slot[0];
            if (op == 0xe4) m = 1 << cur_party;
            if (op == 0xe0) m = event_bits[0x5c] | event_bits[0x5d] << 8;
            if (op == 0xe1) m = event_bits[0x5e] | event_bits[0x5f] << 8;
            set_case_bits(m);
            ev.pc++;
            break;
        }
        case 0xe7: ev.pc += 2; break;
        case 0xe8: event_vars[a1 & 15] = a2 | (a3 << 8); ev.pc += 4; break;
        case 0xe9: { u32 v = event_vars[a1 & 15] + (a2 | (a3 << 8)); event_vars[a1 & 15] = v > 0xffff ? 0xffff : v; ev.pc += 4; break; }
        case 0xea: { s32 v = event_vars[a1 & 15] - (a2 | (a3 << 8)); event_vars[a1 & 15] = v < 0 ? 0 : v; ev.pc += 4; break; }
        case 0xeb: {
            u16 v = event_vars[a1 & 15], c = a2 | (a3 << 8);
            set_case_bits(v < c ? 4 : v > c ? 2 : 1);
            ev.pc += 4;
            break;
        }
        case 0xf0: SONG_PT_KEEP(a1 & 0x7f); song_map = a1 & 0x7f; sound_play_song(a1 & 0x7f, a1 & 0x80); ev.pc += 2; break;
        case 0xef: SONG_PT_KEEP(a1 & 0x7f); song_map = a1 & 0x7f; sound_play_song_vol(a1 & 0x7f, a1 & 0x80, a2); ev.pc += 3; break;
        case 0xf1: { extern void mdplus_hold(void); if (a1 & 0x80) mdplus_hold();
            SONG_PT_KEEP(a1 & 0x7f); song_map = a1 & 0x7f; sound_fade_song(a1 & 0x7f, a2); ev.pc += 3; break; }
        case 0xf2: sound_fade_out(a1); ev.pc += 2; break;
        case 0xf3: {
            extern u8 song_prev;
            song_map = song_prev;
            { extern void sound_resume_song(u8 song, u8 dur); sound_resume_song(song_prev, a1); }
            ev.pc += 2;
            break;
        }
        case 0xf4: case 0xf5: {
            extern void sound_sfx_halt(void);
            if (a1 == 0xff) sound_sfx_halt(); else sound_sfx(a1);
            ev.pc += op == 0xf4 ? 2 : 4;
            break;
        }
        case 0xf6:
            extern void sfx_volume(u8 dur, u8 vol);
            if ((a1 & 0xfa) == 0x10) sound_play_song_vol(a2, a1 & 4, a3);
            else if (a1 == 0x80) { sound_fade_vol(a2, a3); sfx_volume(a2, a3); }
            else if (a1 == 0x81) sound_fade_vol(a2, a3);
            else if (a1 == 0x82) sfx_volume(a2, a3);
            else if (a1 == 0xf2) { extern void sound_sfx_halt(void); sound_sfx_halt(); }
            else if (a1 == 0x84) sound_tempo(a2, a3);
            else if (a1 == 0x85) sound_pitch(a2, a3);
            ev.pc += 4;
            break;
        case 0xfa: {
            static u16 fa_wait;
            { extern bool sound_song_playing(void); if (sound_song_playing() && ++fa_wait < 900) return; }
            fa_wait = 0;
            ev.pc++;
            break;
        }
        case 0xf7: sound_continue_song(); ev.pc++; break;
        case 0xf8: case 0xfb: ev.pc++; break;
        case 0xf9: if (!sound_song_at(a1)) return; ev.pc += 2; break;
        case 0xfd: ev.pc++; return;
        case 0xfe: do_return(); break;
        default:
            if (op >= 0xc0 && op <= 0xcf) {
                u16 n = (op & 7) + 1;
                bool all = op >= 0xc8, hit = all;
                for (u16 i = 0; i < n; i++) {
                    u16 w = eb(pc + 1 + i * 2) | (eb(pc + 2 + i * 2) << 8);
                    bool ok = switch_on(w & 0x7fff) == ((w & 0x8000) != 0);
                    hit = all ? (hit && ok) : (hit || ok);
                }
                ev.pc = hit ? eaddr(pc + 1 + n * 2) : pc + 4 + n * 2;
                break;
            }
            if (op >= 0xd0 && op <= 0xdd) {
                switch_set(((op - 0xd0) >> 1) * 256 + a1, !(op & 1));
                ev.pc += 2;
                break;
            }
            if (DBG && op != 0xff && !dbg_ev_bad[0]) {
                dbg_ev_bad[0] = op; dbg_ev_bad[1] = pc >> 16; dbg_ev_bad[2] = pc >> 8; dbg_ev_bad[3] = pc;
            }
            ev.pc = NO_EVENT;
            ev.sp = 0;
            return;
        }
    }
}

extern u8 default_party;

void add_item(u8 item)
{
    if (item == 0xff) return;
    for (u16 i = 0; i < 256; i++)
        if (items[i] == item && item_qty[i]) { if (item_qty[i] < 99) item_qty[i]++; return; }
    for (u16 i = 0; i < 256; i++)
        if (items[i] == 0xff || !item_qty[i]) { items[i] = item; item_qty[i] = 1; return; }
}

static void give_item(u8 item)
{
    found_item = item;
    add_item(item);
}

static u8 average_level(void)
{
    u16 avail = event_bits[0x5e] | (event_bits[0x5f] << 8);
    u16 sum = 0, n = 0;
    for (u16 i = 0; i < 14; i++)
        if (avail & (1 << i)) { sum += chars[i].level; n++; }
    u8 l = n ? sum / n : 3;
    return l > 99 ? 99 : l;
}

u16 char_max(const Char *c, bool mp)
{
    u8 f = 0;
    for (const u8 *e = &c->weapon; e <= &c->relic2; e++) if (*e != 0xff) f |= item_prop[*e * 30 + 9];
    const u16 m = mp ? c->max_mp : c->max_hp;
    u16 add = 0;
    if (f & (mp ? 0x40 : 0x08)) add = m >> 1;
    else if (f & (mp ? 0x20 : 0x04)) add = m >> 2;
    else if (f & (mp ? 0x80 : 0x10)) add = m >> 3;
    return min(m + add, mp ? 999 : 9999);
}
void char_clamp(Char *c)
{
    c->hp = min(c->hp, char_max(c, FALSE));
    c->mp = min(c->mp, char_max(c, TRUE));
}

void update_equip(const Char *c, EquipStats *s)
{
    static const s8 evade_tbl[16] = { 0, 10, 20, 30, 40, 50, -10, -20, -30, -40, -50 };
    const u8 *p = &char_prop_tbl[c->actor * 22];
    s16 st[4] = { c->vigor, c->speed, c->stamina, c->mag };
    s16 ev = p[13], mb = p[14];
    u16 def = p[11], mdef = p[12];
    u16 pwr[2] = { p[10], p[10] };
    u8 hit[2] = { 0, 0 }, hand_bits = 0;
    const u8 eq[6] = { c->weapon, c->shield, c->helmet, c->armor, c->relic1, c->relic2 };
    bool hyper = FALSE;
    for (u16 k = 0; k < 6; k++) {
        const u8 *ip = &item_prop[eq[k] * 30];
        u16 boost = ip[16] | ip[17] << 8;
        for (u16 j = 0; j < 4; j++, boost >>= 4) st[j] += (boost & 8) ? -(boost & 7) : (boost & 7);
        ev += evade_tbl[ip[26] & 15];
        mb += evade_tbl[ip[26] >> 4];
        u8 pow = ((ip[2] & 0x40) != 0) == ((c->status1 & 0x20) != 0) ? ip[20] : 1;
        if (ip[11] & 0x80) hyper = TRUE;
        if ((ip[0] & 7) == 1) {
            if (k >= 2) continue;
            pwr[k] = min(pwr[k] + pow, 255);
            hit[k] = ip[21];
            hand_bits |= (eq[k] == 0xff ? 8 : 2) << (k ? 0 : 1);
        } else {
            def = min(def + pow, 255);
            mdef = min(mdef + ip[21], 255);
        }
    }
    u8 h = (hand_bits & 16) && (hand_bits & 2) ? 1 : 0;
    s->bat_pwr = pwr[h];
    s->hit = hit[h];
    s->def = def;
    s->mdef = mdef;
    u8 out[6];
    s16 all[6] = { st[0], st[1], st[2], st[3], ev, mb };
    for (u16 j = 0; j < 6; j++) out[j] = all[j] < 0 ? 0 : all[j] > 255 ? 255 : all[j];
    if (hyper) out[0] = min(out[0] + (out[0] >> 1), 255);
    s->vigor = out[0]; s->speed = out[1]; s->stamina = out[2]; s->mag = out[3];
    s->evade = out[4]; s->mblock = out[5];
}

static void char_prop(u8 c, u8 actor)
{
    if (c >= NUM_CHARS) return;
    Char *ch = &chars[c];
    const u8 *p = &char_prop_tbl[actor * 22];
    for (u16 i = 0; i < 4; i++) ch->cmd[i] = p[2 + i];
    ch->vigor = p[6]; ch->speed = p[7]; ch->stamina = p[8]; ch->mag = p[9];
    ch->esper = 0xff;
    ch->weapon = p[15]; ch->shield = p[16]; ch->helmet = p[17]; ch->armor = p[18];
    ch->relic1 = p[19]; ch->relic2 = p[20];
    ch->actor = actor;
    if (!ch->name[0]) memcpy(ch->name, &char_name_tbl[actor * 6], 6);
    static const s8 level_mod[4] = { 0, 2, 5, -3 };
    s16 lv = average_level() + level_mod[(p[21] >> 2) & 3];
    ch->level = lv < 1 ? 1 : lv > 99 ? 99 : lv;
    u16 hp = p[0], mp = p[1];
    for (u16 l = 1; l < ch->level; l++) { hp += level_up_hp[l - 1]; mp += level_up_mp[l - 1]; }
    ch->hp = ch->max_hp = hp;
    ch->mp = ch->max_mp = mp;
    u32 exp = 0;
    for (u16 l = 1; l < ch->level; l++) exp += level_up_exp[l - 1];
    ch->exp = exp * 8;
    static const u8 actor_gfx[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 14 };
    ch->gfx = actor < 16 ? actor_gfx[actor] : 14;
    obj[c].gfx = obj[c].actor = ch->gfx;
    update_abilities(ch);
}

void char_arena(u8 c, u8 lv)
{
    Char *ch = &chars[c];
    if (!ch->max_hp || ch->actor != c) {
        char_prop(c, c);
        static const u8 char_pal_tbl[22] = { 2, 1, 4, 4, 0, 0, 0, 3, 3, 4, 5, 3, 3, 5, 1, 0, 0, 3, 6, 1, 0, 3 };
        Obj *o = &obj[c];
        u8 pal = ch->gfx < 22 ? char_pal_tbl[ch->gfx] : 0;
        o->attr_top = (o->attr_top & 0xf1) | pal << 1;
        o->attr_btm = (o->attr_btm & 0xf1) | pal << 1;
    }
    if (lv) {
        const u8 *p = &char_prop_tbl[ch->actor * 22];
        u16 hp = p[0], mp = p[1];
        for (u16 l = 1; l < lv; l++) { hp += level_up_hp[l - 1]; mp += level_up_mp[l - 1]; }
        ch->level = lv; ch->max_hp = min(hp, 9999); ch->max_mp = min(mp, 999);
    }
    ch->hp = ch->max_hp; ch->mp = ch->max_mp;
    update_abilities(ch);
}

void char_name(u8 c, u8 n)
{
    if (c < NUM_CHARS) memcpy(chars[c].name, &char_name_tbl[n * 6], 6);
}

void get_top_char(void)
{
    Obj *prev = player();
    s32 x = prev->x & ~0xffff, y = prev->y & ~0xffff;
    x = prev->x; y = prev->y;
    u8 best = 0x20, top = OBJ_NONE;
    for (u16 i = 0; i < 16; i++) {
        if ((char_flags[i] & 7) != cur_party || !(char_flags[i] & 7)) continue;
        Obj *o = &obj[i];
        if (objmap[o->mapcell] == i * 2) objmap[o->mapcell] = 0xff;
        o->x = x & ~0xff;
        o->y = y & ~0xff;
        if ((char_flags[i] & 0x18) < best) { best = char_flags[i] & 0x18; top = i; }
    }
    if (top == OBJ_NONE) return;
    party_slot[0] = top;
    Obj *t = &obj[top];
    t->flags |= OBJ_VISIBLE;
    if (t != prev && prev != &obj[OBJ_CAMERA]) {
        t->mapcell = prev->mapcell;
        t->attr_top = (t->attr_top & 0xcf) | (prev->attr_top & 0x30);
        t->attr_btm = (t->attr_btm & 0xcf) | (prev->attr_btm & 0x30);
        t->spr = prev->spr;
        t->mdir = prev->mdir;
        t->facing = prev->facing;
        t->next = prev->next;
        t->move = t->move_saved = prev->move;
        prev->move = prev->move_saved = 0;
        prev->flags &= 0x7f;
        u8 pi = obj_index(prev);
        if (pi < 16) char_flags[pi] = prev->flags;
        char_flags[top] = t->flags;
    }
    party_slot[1] = party_slot[2] = party_slot[3] = OBJ_NONE;
    sort_pending = TRUE;
}
