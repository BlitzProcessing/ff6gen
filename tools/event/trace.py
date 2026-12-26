import argparse, collections, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from log import vprint
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'map'))
from events import Rom, npc_events
from entrances import entrances

EV = 0xCA0000
TRIG_PTRS, MAP_INIT = 0xC40000, 0xD1FA00
DLG_PTRS = 0xCCE602
LEN = {}
def _set(ops, n):
    for o in ops: LEN[o] = n
_set([0x35, 0x36, 0x3d, 0x3e, 0x41, 0x42, 0x46, 0x77, 0x78, 0x7c, 0x7d, 0x80, 0x81, 0x86, 0x87, 0x8d,
      0x98, 0x9b, 0x9c, 0xa1, 0xa7, 0xb0, 0xb4, 0xb5, 0xb8, 0xb9, 0xba, 0x50, 0x52, 0x55, 0x56, 0x57,
      0x58, 0x59, 0x5a, 0x62, 0x63, 0xe7, 0xf0, 0xf2, 0xf3, 0xf4, 0xf9], 2)
_set([0x37, 0x3f, 0x40, 0x43, 0x44, 0x48, 0x4b, 0x4c, 0x4d, 0x60, 0x64, 0x65, 0x70, 0x71, 0x72, 0x5d,
      0x5e, 0x5f, 0x7e, 0x7f, 0x84, 0x85, 0x8b, 0x8c, 0xbc, 0xef, 0xf1], 3)
_set([0x51, 0x53, 0x61, 0x79, 0x88, 0x89, 0x8a, 0x99, 0xb2, 0xe8, 0xe9, 0xea, 0xeb, 0xf5, 0xf6, 0xbd], 4)
_set([0x3c, 0x7a, 0xb3, 0xb7], 5)
_set([0x6a, 0x6b, 0x6c, 0xa0], 6)
_set([0x38, 0x39, 0x3a, 0x3b, 0x45, 0x47, 0x49, 0x4a, 0x4e, 0x4f, 0x54, 0x5b, 0x5c, 0x75, 0x7b, 0x82,
      0x8e, 0x8f, 0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x9a, 0x9d, 0xa2, 0xa6, 0xa8, 0xa9,
      0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xb1, 0xbb, 0xbf, 0xde, 0xdf, 0xe0, 0xe1, 0xe2, 0xe3, 0xe4,
      0xf7, 0xf8, 0xfa, 0xfb, 0xfd, 0xfe, 0xff], 1)
for o in range(0xd0, 0xde): LEN[o] = 2
LOCKUP = {0x66, 0x69, 0x6e, 0x9e, 0x9f, 0xa3}
NAMES = {0x35: 'wait_obj', 0x36: 'pass_off', 0x37: 'obj_gfx', 0x38: 'lock_camera', 0x39: 'unlock_camera',
    0x3a: 'player_ctrl_on', 0x3b: 'player_ctrl_off', 0x3c: 'party_chars', 0x3d: 'create_obj',
    0x3e: 'delete_obj', 0x3f: 'char_party', 0x40: 'char_prop', 0x41: 'show_obj', 0x42: 'hide_obj',
    0x43: 'obj_pal', 0x44: 'vehicle', 0x45: 'sort_obj', 0x46: 'activate_party', 0x47: 'update_party',
    0x48: 'dlg_async', 0x49: 'wait_dlg', 0x4a: 'wait_key', 0x4b: 'dlg', 0x4c: 'battle_collision',
    0x4d: 'battle', 0x4e: 'rand_battle', 0x4f: 'restore_save', 0x50: 'mod_bg_pal', 0x51: 'mod_bg_pal_r',
    0x52: 'mod_sprite_pal', 0x53: 'mod_sprite_pal_r', 0x54: 'fixed_clr_off', 0x55: 'flash',
    0x56: 'fixed_clr_add', 0x57: 'fixed_clr_sub', 0x58: 'shake', 0x59: 'fade_in_rate',
    0x5a: 'fade_out_rate', 0x5b: 'pause_fade', 0x5c: 'wait_fade', 0x5d: 'scroll_bg1_alt',
    0x5e: 'scroll_bg2_alt', 0x5f: 'scroll_bg3_alt', 0x60: 'load_pal', 0x61: 'filter_pal', 0x62: 'mosaic',
    0x63: 'flashlight', 0x64: 'bg_anim_frame', 0x65: 'bg_anim_rate', 0x6a: 'load_map', 0x6b: 'load_map_async',
    0x6c: 'set_parent_map', 0x70: 'scroll_bg1', 0x71: 'scroll_bg2', 0x72: 'scroll_bg3',
    0x73: 'mod_bg_tiles', 0x74: 'mod_bg_tiles_async', 0x75: 'wait_bg', 0x77: 'norm_lvl', 0x78: 'pass_on',
    0x79: 'set_party_map', 0x7a: 'obj_event', 0x7b: 'restore_default_party', 0x7c: 'collision_on',
    0x7d: 'collision_off', 0x7e: 'party_pos', 0x7f: 'char_name', 0x80: 'give_item', 0x81: 'take_item',
    0x82: 'reset_default_party', 0x84: 'give_gil', 0x85: 'take_gil', 0x86: 'give_genju', 0x87: 'take_genju',
    0x88: 'and_status', 0x89: 'set_status', 0x8a: 'toggle_status', 0x8b: 'mod_hp', 0x8c: 'mod_mp',
    0x8d: 'remove_equip', 0x8e: 'treasure_battle', 0x91: 'wait_15f', 0x92: 'wait_30f', 0x93: 'wait_45f',
    0x94: 'wait_60f', 0x95: 'wait_120f', 0x96: 'fade_in', 0x97: 'fade_out', 0x98: 'name_menu',
    0x99: 'party_menu', 0x9b: 'shop_menu', 0x9c: 'opt_equip', 0x9d: 'order_menu', 0xa0: 'start_timer',
    0xa1: 'stop_timer', 0xa2: 'clr_overlay', 0xa6: 'pyramid_off', 0xa7: 'pyramid_on', 0xa8: 'cut_floating',
    0xa9: 'cut_title', 0xaa: 'cut_intro', 0xab: 'load_menu', 0xac: 'restore_game', 0xad: 'cut_ruin',
    0xae: 'cut_train', 0xb0: 'loop', 0xb1: 'end_loop', 0xb2: 'call', 0xb3: 'call_n', 0xb4: 'wait',
    0xb5: 'wait_15f_n', 0xb6: 'choice', 0xb7: 'if_b_switch', 0xb8: 'set_b_switch', 0xb9: 'clr_b_switch',
    0xba: 'ending', 0xbb: 'cut_the_end', 0xbc: 'loop_until', 0xbd: 'if_rand', 0xbe: 'if_case',
    0xbf: 'cut_falcon', 0xe7: 'portrait', 0xe8: 'set_var', 0xe9: 'add_var', 0xea: 'sub_var', 0xeb: 'cmp_var',
    0xf0: 'play_song', 0xf1: 'fade_in_song', 0xf2: 'fade_out_song', 0xf3: 'resume_song', 0xf4: 'sfx',
    0xf5: 'sfx_pan', 0xf6: 'spc_cmd', 0xf7: 'continue_song', 0xf8: 'wait_spc', 0xf9: 'wait_song_pos',
    0xfa: 'wait_song', 0xfb: 'wait_sfx', 0xfd: 'cmd_fd', 0xfe: 'return', 0xff: 'end'}
for o in range(0xc0, 0xc8): NAMES[o] = 'if_any'
for o in range(0xc8, 0xd0): NAMES[o] = 'if_all'
for o in range(0xd0, 0xde): NAMES[o] = 'set_switch' if o % 2 == 0 else 'clr_switch'
for o in range(0xde, 0xe5): NAMES[o] = 'set_case'
def obj_len(b):
    if b < 0xc8 or b in (0xcc, 0xcd, 0xce, 0xcf, 0xd0, 0xd1, 0xd7, 0xdc, 0xdd, 0xff): return 1
    if b in (0xc8, 0xc9, 0xe0, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xfa, 0xfb, 0xfc, 0xfd): return 2
    if b == 0xd5: return 3
    if b == 0xf9: return 4
    return 1
class Tracer:
    def __init__(self, rom, maps, npcs, per_map=False):
        self.rom, self.maps, self.npcs, self.per_map = rom, maps, npcs, per_map
        self.ev = rom.read(EV, 0x30000)
        self.seen = set()
        self.ops = collections.Counter()
        self.objops = collections.Counter()
        self.where = collections.defaultdict(list)
        self.loads = collections.Counter()
        self.battles = collections.Counter()
        self.songs = collections.Counter()
        self.dlgs = set()
        self.cutscenes = collections.Counter()
        self.gfx = collections.Counter()
        self.gfx_map = collections.defaultdict(set)
        self.maps_done = set()
        self.unknown = collections.Counter()
        self.todo = []
        self.ctx = None
        self.mods = collections.defaultdict(lambda: {0: set(), 1: set(), 2: set()})
        self.ents = entrances(os.path.join(os.path.dirname(__file__), '..', '..', 'disasm'))
    def addr(self, o): return self.ev[o] | self.ev[o + 1] << 8 | self.ev[o + 2] << 16
    def dlg_choices(self, n):
        bank_inc = self.rom.word(0xCCE600)
        p = self.rom.word(DLG_PTRS + n * 2) + 0xCD0000 + (0x10000 if n >= bank_inc else 0)
        t = self.rom.read(p, 1024)
        cnt = 0
        i = 0
        while t[i] != 0:
            if t[i] == 0x15: cnt += 1
            if t[i] in (0x11, 0x14, 0x16): i += 1
            i += 1
        return cnt
    def push(self, a, why='', ctx=None):
        ctx = self.ctx if ctx is None else ctx
        if self.key(a, ctx) not in self.seen and a < 0x30000:
            self.todo.append((a, ctx))
    def key(self, pc, ctx):
        return (pc, ctx) if self.per_map else pc
    def do_map(self, m):
        if m in self.maps_done or (self.maps is not None and m not in self.maps): return
        self.maps_done.add(m)
        init = int.from_bytes(self.rom.read(MAP_INIT + m * 3, 3), 'little')
        self.push(init, ctx=m)
        s, e = self.rom.word(TRIG_PTRS + m * 2), self.rom.word(TRIG_PTRS + m * 2 + 2)
        for o in range(s, e, 5):
            b = self.rom.read(TRIG_PTRS + o, 5)
            self.push(b[2] | b[3] << 8 | b[4] << 16, ctx=m)
        if self.npcs:
            for a in npc_events(self.rom, m): self.push(a, ctx=m)
        for e in self.ents.get(m, []):
            if e['map'] >= 3 and e['map'] != 0x1ff: self.do_map(e['map'])
    def run(self):
        while self.todo:
            pc, self.ctx = self.todo.pop()
            last_dlg = None
            while self.key(pc, self.ctx) not in self.seen:
                self.seen.add(self.key(pc, self.ctx))
                op = self.ev[pc]
                if op < 0x35:
                    n = self.ev[pc + 1] & 0x7f
                    self.ops['obj_script'] += 1
                    q = pc + 2
                    while q < pc + 2 + n:
                        b = self.ev[q]
                        self.objops[b] += 1
                        if b == 0xf9: self.push(self.addr(q + 1))
                        q += obj_len(b)
                    pc += 2 + n
                    continue
                name = NAMES.get(op, 'op_%02x' % op)
                self.ops[name] += 1
                if len(self.where[name]) < 6: self.where[name].append(pc)
                if op in (0xc0, 0xc8) or 0xc0 <= op <= 0xcf:
                    n = (op & 7) + 1
                    self.push(self.addr(pc + 1 + n * 2))
                    pc += 4 + n * 2
                    continue
                if op == 0xb6:
                    n = self.dlg_choices(last_dlg) if last_dlg is not None else 2
                    for i in range(max(n, 1)): self.push(self.addr(pc + 1 + i * 3))
                    break
                if op == 0xbe:
                    n = self.ev[pc + 1]
                    for i in range(n): self.push(self.addr(pc + 2 + i * 3) & 0x3ffff)
                    pc += 2 + n * 3
                    continue
                if op in (0x73, 0x74):
                    w, h = self.ev[pc + 3], self.ev[pc + 4]
                    bg = self.ev[pc + 2] >> 6
                    if self.ctx is not None and bg < 2:
                        self.mods[self.ctx][bg].update(self.ev[pc + 5:pc + 5 + w * h])
                    elif self.ctx is not None and bg == 2:
                        x0, y0 = self.ev[pc + 1], self.ev[pc + 2] & 0x3f
                        self.mods[self.ctx][2].update((x0 + i, y0 + j, self.ev[pc + 5 + j * w + i])
                                                      for j in range(h) for i in range(w))
                    pc += 5 + w * h
                    continue
                if op not in LEN:
                    self.unknown[op] += 1
                    if op not in LOCKUP: vprint('unknown op %02x at %05x' % (op, pc), file=sys.stderr)
                    break
                if op in (0x4b, 0x48):
                    last_dlg = (self.ev[pc + 1] | self.ev[pc + 2] << 8) & 0x1fff
                    self.dlgs.add(last_dlg)
                if op in (0x4c, 0x4d): self.battles[self.ev[pc + 1]] += 1
                if op in (0xf0, 0xf1): self.songs[self.ev[pc + 1] & 0x7f] += 1
                if op in (0xa8, 0xa9, 0xaa, 0xad, 0xae, 0xbb, 0xbf): self.cutscenes[name] += 1
                if op == 0x37: self.gfx[self.ev[pc + 2]] += 1; self.gfx_map[self.ctx].add(self.ev[pc + 2])
                if op in (0x6a, 0x6b):
                    w = self.ev[pc + 1] | self.ev[pc + 2] << 8
                    m = w & 0x1ff
                    self.loads[m] += 1
                    self.do_map(m)
                    if m != 0x1ff: self.ctx = m
                if op in (0xb2, 0xb3):
                    self.push(self.addr(pc + LEN[op] - 3))
                if op == 0xb7 or op == 0xbd:
                    self.push(self.addr(pc + LEN[op] - 3))
                if op == 0x7a: self.push(self.addr(pc + 2))
                if op in (0xfe, 0xff): break
                pc += LEN[op]
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('rom')
    ap.add_argument('--maps', default=None)
    ap.add_argument('--npcs', action='store_true')
    ap.add_argument('--start', default='0x5e33')
    ap.add_argument('--where', action='store_true')
    a = ap.parse_args()
    rom = Rom(a.rom)
    maps = None if a.maps is None else {int(x, 0) for x in a.maps.split(',')}
    t = Tracer(rom, maps, a.npcs)
    for s in a.start.split(','): t.push(int(s, 0))
    t.run()
    print('commands:', ', '.join('%s %d' % kv for kv in sorted(t.ops.items())))
    print('object commands:', ' '.join('%02x:%d' % kv for kv in sorted(t.objops.items())))
    print('map loads:', ' '.join('%d(%d)' % kv for kv in sorted(t.loads.items())))
    print('maps expanded:', sorted(t.maps_done))
    print('battles:', ' '.join('%d(%d)' % kv for kv in sorted(t.battles.items())))
    print('songs:', ' '.join('%d(%d)' % kv for kv in sorted(t.songs.items())))
    print('cutscenes:', dict(t.cutscenes))
    print('obj gfx:', dict(t.gfx))
    print('dialogues: %d' % len(t.dlgs))
    if a.where:
        for k, v in sorted(t.where.items()): print('  %-20s %s' % (k, ' '.join('%05x' % x for x in v)))
if __name__ == '__main__':
    main()
