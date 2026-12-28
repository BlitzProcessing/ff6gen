import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, re, struct, sys
import numpy as np
from collections import Counter
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'map'))
sys.path.insert(0, os.path.join(HERE, '..', 'gfx'))
sys.path.insert(0, os.path.join(HERE, '..'))
from cdedupe import dedupe
from gba_magic import GBA_MAGIC
from convert import reduce_colors, cdist, dither_pairs
sys.path.insert(0, os.path.join(HERE, '..'))
import content, settings
from textpack import Codec
from textpack_sources import battle_encoder, battle_entries, attack_encoder
EVENT_GROUPS = content.GROUPS
EVENT_BATTLE_GROUP = 0xCF5000
RAND_BATTLE_GROUP, SUB_BATTLE_GROUP, SUB_BATTLE_RATE = 0xCF4800, 0xCF5600, 0xCF5880
ANIM_RESERVE = 2560

RNG_TBL = 0xC0FD00
MAGIC_PROP = 0xC46AC0
AI_SCRIPT_PTRS, AI_SCRIPT = 0xCF8400, 0xCF8700
CHAR_AI = 0xD0FD00
AI_CMD_SIZE = [4, 2, 4, 3, 4, 4, 4, 2, 3, 4, 4, 3, 4, 1, 1, 1]
def ai_script(rom, mid):
    start = AI_SCRIPT + int.from_bytes(rom.at(AI_SCRIPT_PTRS + mid * 2, 2), 'little')
    out, ends, a = bytearray(), [], start
    while len(ends) < 2:
        op = rom.at(a, 1)[0]
        n = AI_CMD_SIZE[op - 0xF0] if op >= 0xF0 else 1
        out += rom.at(a, n)
        a += n
        if op == 0xFF: ends.append(len(out))
    return bytes(out), ends[0]
BATTLE_PROP, BATTLE_MONSTERS = 0xCF5900, 0xCF6200
MONSTER_PROP, MONSTER_NAME, MONSTER_SPECIAL_NAME = 0xCF0000, 0xCFC050, 0xCFD0D0
MONSTER_SPECIAL_ANIM = 0xCF37C0
MONSTER_ITEMS = 0xCF3000
MONSTER_CONTROL = 0xCF3D00
BATTLE_BG_PROP, BATTLE_BG_PAL = 0xE70000, 0xE70150
BATTLE_BG_GFX_PTRS, BATTLE_BG_TILES_PTRS, BATTLE_BG_TILES = 0xE71650, 0xE71848, 0xE71928
CHAR_PROP, ITEM_PROP = 0xED7CA0, 0xD85000
LEVEL_UP_HP, LEVEL_UP_MP = 0xE6F4A0, 0xE6F502
ITEM_NAME = 0xD2B300
WORLD_BATTLE_GROUP, WORLD_BATTLE_RATE = 0xCF5400, 0xCF5800
SHOP_PROP = 0xC47AC0
LEVEL_UP_EXP = 0xED8220
class Rom:
    def __init__(self, path):
        self.b = open(path, 'rb').read()
    def at(self, addr, n):
        o = addr - 0xC00000
        return self.b[o:o + n]
    def word(self, addr):
        return struct.unpack('<H', self.at(addr, 2))[0]
def lz_decompress(rom, addr):
    size = rom.word(addr)
    src = rom.at(addr, size)
    out, ring, rp, i, flags, left = bytearray(), bytearray(2048), 0x7de, 2, 0, 0
    while i < size:
        if not left:
            flags, left = src[i], 8
            i += 1
            if i >= size: break
        left -= 1
        bit, flags = flags & 1, flags >> 1
        if bit:
            c = src[i]; i += 1
            out.append(c); ring[rp] = c; rp = (rp + 1) & 0x7ff
        else:
            b1, b2 = src[i], src[i + 1]; i += 2
            off, n = b1 | (b2 & 7) << 8, (b2 >> 3) + 3
            for k in range(n):
                c = ring[(off + k) & 0x7ff]
                out.append(c); ring[rp] = c; rp = (rp + 1) & 0x7ff
    return bytes(out)
def snes_color(c):
    return ((c & 31) * 255 // 31, (c >> 5 & 31) * 255 // 31, (c >> 10 & 31) * 255 // 31)
MON_SLOTS = [1, 2, 3, 4, 5, 6, 7, 11, 12, 13, 14, 15]

MON_PINS = {0x000: 1, 0xEEE: 2}
def formation_palette(gis, gfx_use, gfx_md, slots=MON_SLOTS, pins=None):
    pins = MON_PINS if pins is None and slots is MON_SLOTS else (pins or {})
    w = Counter()
    for g in set(gis):
        w.update(gfx_use[g])
    for p in pins: w[p] += 0
    rep = {c: c for c in w}
    live = Counter(w)
    while len(live) > len(slots):
        cols = list(live)
        def cost(xy):
            x, y = xy
            if x in pins: return cdist(x, y) * live[y]
            if y in pins: return cdist(x, y) * live[x]
            return cdist(x, y) * min(live[x], live[y])
        a, b = min(((x, y) for i, x in enumerate(cols) for y in cols[i + 1:] if not (x in pins and y in pins)), key=cost)
        if a in pins: keep, drop = a, b
        elif b in pins: keep, drop = b, a
        else: keep, drop = (a, b) if live[a] >= live[b] else (b, a)
        live[keep] += live.pop(drop)
        for c in rep:
            if rep[c] == drop:
                rep[c] = keep
    free = [s for s in slots if s not in pins.values()]
    order = sorted((c for c in live if c not in pins), key=lambda c: -live[c])
    at = {col: free[k] for k, col in enumerate(order)}
    at.update(pins)
    pal = [0] * 16
    for col, j in at.items(): pal[j] = col
    live_slots = sorted(set(at.values())) or [slots[0]]
    maps = []
    for g in gis:
        md = gfx_md[g]
        maps.append([0] + [at[rep[md[v]]] if md[v] in rep else
                           min(live_slots, key=lambda j: cdist(md[v], pal[j]))
                           for v in range(1, 16)])
    return pal, maps
def md_color(c):
    r, g, b = c & 31, c >> 5 & 31, c >> 10 & 31
    q = lambda v: (v * 7 + 15) // 31
    return q(r) << 1 | q(g) << 5 | q(b) << 9
def md_pal(cols, weights=None, adj=None, lines=None):
    import colorconv as cc
    return [cc.md_word(g) for g in cc.convert([snes_color(c) for c in cols], weights, adj, lines)]

def md_pal16(pal, use=None):
    w = [use.get(v, 0) for v in range(1, 16)] if use else None
    return [md_color(pal[0])] + md_pal(pal[1:16], w)
def decode_tiles(data, bpp):
    size = 32 if bpp == 4 else 24
    tiles = []
    for t in range(len(data) // size):
        b = data[t * size:(t + 1) * size]
        px = []
        for y in range(8):
            p0, p1 = b[y * 2], b[y * 2 + 1]
            p2 = b[16 + y * 2] if bpp == 4 else b[16 + y]
            p3 = b[17 + y * 2] if bpp == 4 else 0
            px.append([(p0 >> (7 - x) & 1) | (p1 >> (7 - x) & 1) << 1 | (p2 >> (7 - x) & 1) << 2 | (p3 >> (7 - x) & 1) << 3
                       for x in range(8)])
        tiles.append(px)
    return tiles
def md_tile(px):
    return bytes((px[y][x] << 4) | px[y][x + 1] for y in range(8) for x in range(0, 8, 2))
def menu_to_dlg(c):
    if 0x80 <= c <= 0x99: return c - 0x80 + 0x20
    if 0x9a <= c <= 0xb3: return c - 0x9a + 0x3a
    if 0xb4 <= c <= 0xbd: return c - 0xb4 + 0x54
    if 0xbe <= c <= 0xd2: return c - 0x60
    if c == 0xfe: return 0x7f
    return 0
def words(vals, per=16, fmt='0x%04X'):
    return ',\n'.join('    ' + ', '.join(fmt % v for v in vals[i:i + per]) for i in range(0, len(vals), per))

STATUS_GFX, STATUS_PAL = 0xD2E000, 0xC2C689
STATUS_ICONS = [(0x20, 5), (0x22, 5), (0x24, 4), (0x26, 6), (0x28, 4), (0x2a, 4)]
def reflect_palette(rom):
    return bytes(8) + rom.at(STATUS_PAL + 24, 8)
def status_icons(rom):
    import colorconv as cc
    sys.path.insert(0, os.path.join(HERE, '..', 'map'))
    from game import _cie94
    from snesgfx import decode_4bpp_tile
    g = lz_decompress(rom, STATUS_GFX)
    ptrs = [0xa400, 0xa600, 0xa480, 0xa680, 0xa500, 0xa700, 0xa580, 0xa780]
    vram = [0x2200, 0x2300, 0x2240, 0x2340, 0x2280, 0x2380, 0x22c0, 0x23c0]
    pal = [rom.word(STATUS_PAL + i * 2) for i in range(16)]

    md = {1: 0x222, 2: 0xCEE, 8: 0x8EA, 9: 0x888, 10: 0x822}
    shown = {k: cc.show(((v >> 1) & 7, (v >> 5) & 7, (v >> 9) & 7)) for k, v in md.items()}
    out = []
    for t0, sp in STATUS_ICONS:
        cmap = [0] * 16
        for v in range(12, 16):
            rgb = snes_color(pal[(sp - 4) * 4 + v - 12])
            cmap[v] = min(shown, key=lambda k: (_cie94(rgb, shown[k]), k))
        for f in range(4):
            frame = bytearray(32 * 32)
            for j in range(8):
                src = ptrs[j] + f * 0x400 - 0xa400
                if f == 3 and j == 7: src = 0xa780 - 0xa400
                dst = (vram[j] - 0x2200) * 2 // 32
                frame[dst * 32:dst * 32 + 128] = g[src:src + 128]
            for q in (0, 16, 1, 17):
                px = decode_4bpp_tile(frame[(t0 - 0x20 + q) * 32:(t0 - 0x20 + q) * 32 + 32])
                for row in px:
                    w = 0
                    for x in row: w = w << 4 | cmap[x]
                    out.append(w)
    return out
def char_shadow(rom):
    from snesgfx import decode_4bpp_tile
    g = lz_decompress(rom, STATUS_GFX)
    frame = bytearray(32 * 32)
    for src, v in zip([0xa400, 0xa600, 0xa480, 0xa680, 0xa500, 0xa700, 0xa580, 0xa780],
                      [0x2200, 0x2300, 0x2240, 0x2340, 0x2280, 0x2380, 0x22c0, 0x23c0]):
        dst = (v - 0x2200) * 2 // 32
        frame[dst * 32:dst * 32 + 128] = g[src - 0xa400:src - 0xa400 + 128]
    out = []
    for t in (0x2c, 0x2d):
        for row in decode_4bpp_tile(frame[(t - 0x20) * 32:(t - 0x20) * 32 + 32]):
            w = 0
            for x in row:
                assert x in (0, 12)
                w = w << 4 | (1 if x else 0)
            out.append(w)
    return out
def monster_gfx_props(disasm):
    txt = open(os.path.join(disasm, 'src/gfx/monster_gfx.asm')).read()
    props = [(g, int(b), int(s), p or g) for g, b, s, p in re.findall(r'monster_gfx_prop (\w+), (\d), (\d+)(?:, (\w+))?', txt)]
    gfx_file = dict(re.findall(r'inc_monster_gfx (\w+), "([^"]+)"', txt))
    pal_file = dict(re.findall(r'inc_monster_pal (\w+), "([^"]+)"', txt))
    return props, gfx_file, pal_file
def mon_cells(grid):
    cells = {(tx, ty) for ty, row in enumerate(grid) for tx, t in enumerate(row) if t and any(v for r in t for v in r)}
    return cells, max((tx + 1 for tx, _ in cells), default=0)

def piece_layout(cells, ox, oy):
    cc = {}
    for tx, ty in cells:
        cc.setdefault(((ty - oy) // 4, (tx - ox) // 4), []).append((tx, ty))
    out = []
    for key in sorted(cc):
        xs, ys = [x for x, _ in cc[key]], [y for _, y in cc[key]]
        out.append((min(xs), min(ys), max(xs) - min(xs) + 1, max(ys) - min(ys) + 1))
    return out
def piece_line_px(pcs):
    rows = Counter()
    for _, y, w, h in pcs:
        for r in range(y, y + h): rows[r] += w * 8
    return max(rows.values(), default=0)
def mon_pieces(cells, search=True):
    best = None
    for oy in range(4 if search else 1):
        for ox in range(4 if search else 1):
            lay = piece_layout(cells, ox, oy)
            sc = (len(lay), piece_line_px(lay), sum(w * h for _, _, w, h in lay), oy, ox)
            if best is None or sc < best[0]: best = (sc, lay)
    out, t = [], 0
    for x, y, w, h in best[1]:
        assert x >= 0 and y >= 0 and w <= 4 and h <= 4
        out.append((x * 8, y * 8, (w - 1) << 2 | (h - 1), t))
        t += w * h
    return out
WORLD_BG_GROUP = (0, 1, 2, 1, 0, 3, 0, 0)
WORLD_BG_RATE = (3, 2, 1, 2, 3, 0, 3, 3)
WORLD_NAMES = ('NORTHERN CONTINENT', 'SOUTHERN CONTINENT', 'TRIANGLE ISLAND', 'CRESCENT ISLAND')
def world_area(x, y):
    if x >= 224: return 2 if y < 96 else 3
    return 1 if y >= 160 or (y >= 134 and 60 <= x < 178) else 0
def bestiary_places(rom, disasm, fd, maps, mon_ids, forms, groups, box_groups, rand_maps, wsec):
    from area import treasures
    from area_names import area_names
    from dialog import Dialog
    from entrances import entrances
    names = area_names(maps, fd.props, Dialog(disasm), entrances(disasm))
    at = {m: {} for m in mon_ids}
    def add(f, name, place, score):
        for m in {mid for mid, _ in forms[f][2]}:
            e = at[m].setdefault(name, [0, {}])
            e[0] += score; e[1][place] = e[1].get(place, 0) + score
    odds = (5, 5, 5, 1)
    for mp, rate, bg, rf in rand_maps:
        if rom.at(SUB_BATTLE_GROUP + mp, 1)[0]:
            for f, o in zip(rf, odds): add(f, names[mp], mp, o * 1000)
    wmap = open(os.path.join(disasm, 'assets/data/world/world_1_tilemap.bin'), 'rb').read()
    src = open(os.path.join(disasm, 'src/world/tile_prop.asm')).read()
    wprop = [int(v, 16) for v in re.findall(r'\$([0-9a-fA-F]{4})', src[src.index('WorldTileProp:'):])][:256]
    for (sec, g), rf in wsec.items():
        if rf == 'veldt': continue
        sx, sy = sec & 7, sec >> 3
        rate = rom.at(WORLD_BATTLE_RATE + sec, 1)[0]
        pr = [wprop[wmap[y * 256 + x]] for y in range(sy * 32, sy * 32 + 32) for x in range(sx * 32, sx * 32 + 32)]
        n = Counter(world_area(sx * 32 + k % 32, sy * 32 + k // 32) for k, v in enumerate(pr) if v & 0x50 == 0x40 and
                    WORLD_BG_GROUP[v >> 8 & 7] == g and rate >> WORLD_BG_RATE[v >> 8 & 7] * 2 & 3 != 3)
        for a, k in n.items():
            for f, o in zip(rf, odds): add(f, WORLD_NAMES[a], 0x8000 | a, o * k * 1000 // 1024)
    for g, fs in groups.items():
        ms = [content.BATTLE_MAPS[g]] if g in content.BATTLE_MAPS else []
        if g in box_groups: ms += [mp for mp in maps for t in treasures(disasm, mp) if t[3] & 0xe0 == 0x20 and t[4] == g]
        for mp in ms:
            for f, o in zip(fs, (3, 1)): add(f, names[mp], mp, o)
    out = []
    for m in mon_ids:
        best = sorted(((s, n or '', p) for n, (s, p) in at[m].items()), key=lambda v: (-v[0], v[1]))
        if not best: out.append((0xffff, 0xffff)); vprint('bestiary: monster %d has no place' % m); continue
        two = [min(b[2], key=lambda p: (-b[2][p], p)) for b in best[:2]] + [0xffff] * (2 - len(best[:2]))
        out.append((two[0], two[1] | (0x4000 if len(best) > 2 else 0)))
        vprint('bestiary: monster %d: %s' % (m + 1, ', '.join('%s %d' % (n.replace('{0}', ''), s) for s, n, _ in best)))
    return out
def form_slots(m):
    ids = [m[2 + i] | ((m[14] >> i) & 1) << 8 for i in range(6)]
    return [(ids[i], m[8 + i]) for i in range(6) if ids[i] != 0x1ff]
def form_used(m):
    return sum(1 << i for i in range(6) if (m[2 + i] | ((m[14] >> i) & 1) << 8) != 0x1ff)
def form_shown(m):
    ids = [m[2 + i] | ((m[14] >> i) & 1) << 8 for i in range(6)]
    used = [i for i in range(6) if ids[i] != 0x1ff]
    return sum(1 << j for j, i in enumerate(used) if m[1] >> i & 1)
def form_overlaps(mons, occ):
    out = []
    for a in range(len(mons)):
        for b in range(a + 1, len(mons)):
            sh = bs = False
            for fa in (0, 1):
                for fb in (0, 1):
                    ca = {(mons[a][0] + (occ[mons[a][2]][1] - 1 - x if fa else x), mons[a][1] + y) for x, y in occ[mons[a][2]][0]}
                    cb = {(mons[b][0] + (occ[mons[b][2]][1] - 1 - x if fb else x), mons[b][1] + y) for x, y in occ[mons[b][2]][0]}
                    if ca & cb: sh = True
                    if any((x + d, y) in cb for x, y in ca for d in (-1, 1)): bs = True
            if sh or bs: out.append((a, b, sh, bs))
    return out
SPACE_KEEP = {'whelk_shell', 'whelk_head_1', 'whelk_head_2'}
SPACE_ROWS = 19
FORM_PLACE = {
    434: [(8, 3), (3, 11)],

}
def form_respace(mons, occ, keep):
    pos = [(x, y) for x, y, _ in mons]
    def cost(ps):
        ov = form_overlaps([(x, y, g) for (x, y), (_, _, g) in zip(ps, mons)], occ)
        sh = sum(1 for a, b, h, _ in ov if h and not (a in keep and b in keep))
        bs = sum(1 for a, b, h, d in ov if d and not h and not (a in keep and b in keep))
        mv = sum(abs(x - x0) + abs(y - y0) for (x, y), (x0, y0, _) in zip(ps, mons))
        return sh * 1000 + bs * 3 + mv
    def ok(k, x, y):
        cells, w = occ[mons[k][2]]
        h = max((ty + 1 for _, ty in cells), default=0)
        return 0 <= x <= 15 and 0 <= y <= 15 and y + h <= SPACE_ROWS
    best = cost(pos)
    for _ in range(4):
        moved = False
        for k in range(len(mons)):
            if k in keep: continue
            x0, y0 = mons[k][0], mons[k][1]
            for dx in range(-5, 6):
                for dy in range(-4, 5):
                    x, y = x0 + dx, y0 + dy
                    if (x, y) == pos[k] or not ok(k, x, y): continue
                    ps = pos[:k] + [(x, y)] + pos[k + 1:]
                    c = cost(ps)
                    if c < best: best, pos, moved = c, ps, True
        if not moved: break
    return pos
TRAIN_ROM = None
def train_grid(rom):
    prop = rom.at(BATTLE_BG_PROP + 50 * 6, 6)
    def gfx(g):
        p = rom.at(BATTLE_BG_GFX_PTRS + (g & 0x7f) * 3, 3)
        a = p[0] | p[1] << 8 | p[2] << 16
        return rom.at(a, 0x2000) if p[2] < 0xE7 else lz_decompress(rom, a)
    g1, g3 = gfx(prop[0]), gfx(prop[2])
    tm = lz_decompress(rom, (BATTLE_BG_TILES & 0xff0000) | rom.word(BATTLE_BG_TILES_PTRS + prop[3] * 2))
    grid = [[None] * 16 for _ in range(16)]
    for i in range(256):
        w = (tm[i * 2] | tm[i * 2 + 1] << 8) & 0x1ff
        d = g1[w * 32:w * 32 + 32] if w < 0x100 else g3[((w & 0xff) - 0x80) * 32:((w & 0xff) - 0x80) * 32 + 32]
        t = decode_tiles(bytes(d), 4)[0]
        grid[i // 16][i % 16] = t if any(v for r in t for v in r) else None
    return grid
def monster_image(disasm, props, gfx_file, pal_file, mid):
    g, bpp, size, p = props[mid]
    d = os.path.join(disasm, 'assets/gfx/monster_gfx')
    f = os.path.join(d, gfx_file[g])
    if not os.path.exists(f):
        f = f[:-len('.4bpp')] + '.en.4bpp'
    tiles = decode_tiles(open(f, 'rb').read(), bpp)
    raw = open(os.path.join(d, pal_file[p] + '.pal'), 'rb').read()
    pal = [raw[i] | raw[i + 1] << 8 for i in range(0, len(raw), 2)]
    pal += [0] * (16 - len(pal))
    n = size
    grid = [[None] * n for _ in range(n)]
    for i, t in enumerate(tiles[:n * n]):
        grid[i // n][i % n] = t
    if mid == 0x106 and TRAIN_ROM:
        return 16, train_grid(TRAIN_ROM), pal
    return n, grid, pal

FLOW_BGS = {13}
FLOW_SLOT = 12
CYCLE_BGS = {31}
CYCLE_N = 8
BBG_SLOTS = [3, 4, 5, 6, 7, 11, 12, 13, 14, 15]
BBG_MAX_TILES = 320

BBG_CAP = len(BBG_SLOTS)
BBG_FIXED = {1: 0x222, 2: 0xCEE, 8: 0x8EA, 9: 0x888}
BBG_USE_FIXED = True
FIX_IN = lambda flow: list(range(7, 11)) if flow else list(range(11, 15))
def bbg_slots(tiles, pal, flow=False):
    lut = list(range(16))
    for i in range(1, (FLOW_SLOT if flow else 16)):
        if i <= BBG_CAP - (4 if flow else 0): lut[i] = BBG_SLOTS[i - 1]
    for i, slot in zip(FIX_IN(flow), BBG_FIXED): lut[i] = slot
    assert flow or all(not pal[i] or i in FIX_IN(flow) for i in range(BBG_CAP + 1, 16)), pal
    out = [pal[0]] + [0] * 15
    for i in range(1, 16):
        if pal[i] or (flow and i >= FLOW_SLOT): out[lut[i]] = pal[i]
    for i, slot in zip(FIX_IN(flow), BBG_FIXED):
        if pal[i]: assert pal[i] == BBG_FIXED[slot], (i, pal[i])
    return [bytes(lut[b >> 4] << 4 | lut[b & 15] for b in t) for t in tiles], out
def battle_bg(rom, bg):
    prop = rom.at(BATTLE_BG_PROP + bg * 6, 6)
    vram = bytearray(0x10000)
    for k, dest in enumerate((0x1000, 0x1800, 0x4800)):
        g = prop[k]
        if g == 0xff: continue
        gi = g & 0x7f
        p = rom.at(BATTLE_BG_GFX_PTRS + gi * 3, 3)
        addr = p[0] | p[1] << 8 | p[2] << 16
        n = 0x2000 if g & 0x80 else 0x1000
        if p[2] < 0xE7:
            data = rom.at(addr, n)
        else:
            data = lz_decompress(rom, addr)[:n]
        vram[dest * 2:dest * 2 + len(data)] = data
    ti = prop[3]
    toff = rom.word(BATTLE_BG_TILES_PTRS + ti * 2)
    tmap = lz_decompress(rom, (BATTLE_BG_TILES & 0xff0000) | toff)
    pi = prop[5] & 0x7f
    praw = rom.at(BATTLE_BG_PAL + pi * 96, 96)
    pal = [praw[i] | praw[i + 1] << 8 for i in range(0, 96, 2)]
    base = 0x1000 * 2
    cells = {}
    flow = {}
    cyc = {}
    for ty in range(32):
        for tx in range(32):
            w = tmap[(ty * 32 + tx) * 2] | tmap[(ty * 32 + tx) * 2 + 1] << 8
            t, pp, hf, vf = w & 0x3ff, (w >> 10) & 7, w >> 14 & 1, w >> 15 & 1
            px = decode_tiles(bytes(vram[base + t * 32:base + t * 32 + 32]), 4)[0]
            if hf: px = [r[::-1] for r in px]
            if vf: px = px[::-1]
            cols = [[pal[(pp - 5) * 16 + v] if v and 5 <= pp <= 7 else None for v in r] for r in px]
            cells[tx, ty] = cols
            if bg in FLOW_BGS: flow[tx, ty] = [[v if pp == 5 and 1 <= v <= 4 else 0 for v in r] for r in px]
            if bg in CYCLE_BGS: cyc[tx, ty] = [[v if pp == 5 and 1 <= v <= CYCLE_N else 0 for v in r] for r in px]
    return (cells, pal, flow) if bg in FLOW_BGS else (cells, pal, cyc) if bg in CYCLE_BGS else (cells, pal)
def cycle_bg(cells, cyc, pal, rows):
    for key, t in cells.items():
        if key[1] < rows: assert all((v is None) == (cyc[key][y][x] == 0) for y, r in enumerate(t) for x, v in enumerate(r)), key
    src = sorted({c for v in cells.values() for r in v for c in r if c is not None})
    cnt = Counter(c for v in cells.values() for r in v for c in r if c is not None)
    tbl = dict(zip(src, md_pal(src, [cnt[c] for c in src])))
    seq = [tbl[pal[1 + k]] for k in range(CYCLE_N)]
    slots = BBG_SLOTS[:CYCLE_N]
    tiles, index, mp = [], {}, []
    for ty in range(rows):
        for tx in range(32):
            px = [[slots[v - 1] if v else 0 for v in r] for r in cyc[tx, ty]]
            hit = None
            for hf in (0, 1):
                for vf in (0, 1):
                    q = px
                    if hf: q = [r[::-1] for r in q]
                    if vf: q = q[::-1]
                    k = md_tile(q)
                    if k in index and hit is None: hit = (index[k], hf, vf)
            if hit is None:
                index[md_tile(px)] = len(tiles); tiles.append(md_tile(px)); hit = (index[md_tile(px)], 0, 0)
            t, hf, vf = hit
            mp.append(t | hf << 11 | vf << 12)
    out = [0] * 16
    for k in range(CYCLE_N): out[slots[k]] = seq[k]
    return tiles, mp, out, seq
BBG_BACKDROP = {0: 0x0422}

EDGE_LAM, EDGE_KAP = 1.0, 1.0
EDGE_BGS = {35}
def edge_recall(cells, res, rows):
    a, b = snes_img(cells, rows), md_img(res[0], res[1], res[2], rows)
    d0 = np.abs(a[:, 1:] - a[:, :-1]).sum(2) > 0
    d1 = np.abs(b[:, 1:] - b[:, :-1]).sum(2) > 1e-6
    return (d0 & d1).sum() / max(1, d0.sum())
def edge_pal(cnt, adj, tbls, cap):
    import colorconv as cc
    from itertools import product
    from convert import cie94
    lab = lambda rgb: cc.cielab(np.asarray(rgb, float)) * 100
    lv = lambda w: ((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7)
    src = sorted(cnt)
    L = {c: lab(snes_color(c)) for c in src}
    G = {}
    def gl(w):
        if w not in G: G[w] = lab(cc.show(lv(w)))
        return G[w]
    pairs = Counter()
    for (p, q), n in adj.items():
        if p != q: pairs[min(p, q), max(p, q)] += n
    dsrc = {k: float(np.linalg.norm(L[k[0]] - L[k[1]])) for k in pairs}
    opts = {}
    for c in src:
        g = lv(md_color(c))
        opts[c] = sorted({cc.md_word(tuple(min(7, max(0, a + d)) for a, d in zip(g, dd)))
                          for dd in product((-1, 0, 1), repeat=3)})
    def cost(asg):
        over = len(set(asg.values())) - cap
        if over > 0: return 1e12 * over
        e = sum(cnt[c] * (cie94(L[c], gl(asg[c])) + EDGE_KAP * float(np.linalg.norm((gl(asg[c]) - L[c])[1:])))
                for c in src)
        g = sum(n * max(0.0, dsrc[k] - float(np.linalg.norm(gl(asg[k[0]]) - gl(asg[k[1]])))) for k, n in pairs.items())
        return e + EDGE_LAM * g
    def search(tbl):
        asg = dict(tbl)
        best = cost(asg)
        for _ in range(6):
            better = False
            for c in src:
                for w in opts[c] + sorted(set(asg.values())):
                    old = asg[c]
                    if w == old: continue
                    asg[c] = w
                    k = cost(asg)
                    if k < best - 1e-6: best, better = k, True
                    else: asg[c] = old
            for w in sorted(set(asg.values())):
                g = lv(w)
                for ch in range(3):
                    for d in (-1, 1):
                        v = list(g); v[ch] += d
                        if not 0 <= v[ch] <= 7: continue
                        w2 = cc.md_word(tuple(v))
                        if w2 in asg.values(): continue
                        moved = [c for c in src if asg[c] == w]
                        for c in moved: asg[c] = w2
                        k = cost(asg)
                        if k < best - 1e-6: best, better = k, True; break
                        for c in moved: asg[c] = w
                    else: continue
                    break
            if not better: break
        return best, asg
    return min((search(t) for t in tbls), key=lambda r: r[0])[1]
RAMP_BGS = set(range(64))
RAMP_GAIN = 0.005
def ramp_pal(cnt, adj, tbl, cap):
    import colorconv as cc
    from convert import cie94
    src = sorted(cnt); n = len(src)
    rgb = np.array([snes_color(c) for c in src], float)
    lab = cc.cielab(rgb) * 100
    gen = cc.GEN_LAB * 100
    words = np.array([cc.md_word(g) for g in cc.GEN])
    index = {int(w): i for i, w in enumerate(words)}
    pick = np.array([index[tbl[c]] for c in src])
    if len(set(pick)) > cap: return tbl
    pair = np.array([[adj[p, q] + adj[q, p] for q in src] for p in src], float)
    weights = np.array([cnt[c] for c in src], float)
    dl = lab[:, 0, None] - lab[None, :, 0]
    err = cie94(lab[:, None, :], gen[None, :, :])
    ab = np.linalg.norm(lab[:, None, 1:] - gen[None, :, 1:], axis=2)
    opts = []
    for i in range(n):
        peak = max(rgb[i].max(), 1)
        radial = {cc.md_word(tuple(np.clip(np.rint(rgb[i] / peak * k), 0, 7).astype(int))) for k in range(8)}
        v = np.array(cc.GEN[pick[i]])
        near = [index[int(w)] for w in radial if np.max(np.abs(np.array(cc.GEN[index[int(w)]]) - v)) <= 1]
        near = [j for j in near if ab[i, j] <= ab[i, pick[i]] + 2]
        opts.append(sorted(set(near + [pick[i]])))
    for _ in range(6):
        changed = False
        for i in np.argsort(-weights, kind='stable'):
            old = pick[i]; best = old
            def cost(g):
                return weights[i] * (err[i, g] + ab[i, g]) + np.sum(pair[i] * np.abs((gen[g, 0] - gen[pick, 0]) - dl[i]))
            bc = cost(old)
            for g in opts[i]:
                if len(set(pick[np.arange(n) != i]) | {g}) > cap: continue
                if np.any((pair[i] > 0) & (dl[i] * (gen[g, 0] - gen[pick, 0]) < -1e-7)): continue
                v = cost(g)
                if v < bc - 1e-6: best, bc = g, v
            pick[i] = best
            changed |= best != old
        if not changed: break
    return {c: int(words[pick[i]]) for i, c in enumerate(src)}

def bg_detail(cells, res, rows):
    import colorconv as cc
    from colour_error import seen
    def box(a, r=3):
        p = np.pad(a, ((r, r), (r, r)), mode='edge')
        q = np.pad(p, ((1, 0), (1, 0))).cumsum(0).cumsum(1)
        k = 2 * r + 1
        return (q[k:, k:] - q[:-k, k:] - q[k:, :-k] + q[:-k, :-k]) / k ** 2
    x, y = [cc.cielab(seen(im))[..., 0] * 100 for im in (snes_img(cells, rows), md_img(res[0], res[1], res[2], rows))]
    mx, my = box(x), box(y)
    vx, vy = np.maximum(0, box(x * x) - mx * mx), np.maximum(0, box(y * y) - my * my)
    return float(((2 * (box(x * y) - mx * my) + 9) / (vx + vy + 9)).mean())
def convert_bg(cells, rows, dither=True, flow=None, backdrop=None, edge=False, ramp=False):
    today = convert_bg_e(cells, rows, dither, flow, backdrop, edge)
    if not ramp or flow: return today
    r = convert_bg_(cells, rows, False, flow, backdrop, ramp=True)
    n0, n1 = len(today[0]), len(r[0])
    e0, e1 = bg_error(cells, today, rows), bg_error(cells, r, rows)
    d0, d1 = bg_detail(cells, today, rows), bg_detail(cells, r, rows)
    ok = e1 <= e0 and d1 >= d0 + RAMP_GAIN and n1 <= BBG_MAX_TILES and not (n0 <= 192 < n1)
    vprint('  radial palette: CIE94 %.3f -> %.3f, structure %.4f -> %.4f, tiles %d -> %d: %s' % (
        e0, e1, d0, d1, n0, n1, 'radial' if ok else 'kept'))
    return r if ok else today
def _bg_job(a, kw):
    import io, contextlib
    said = io.StringIO()
    with contextlib.redirect_stdout(said): r = convert_bg(*a, **kw)
    return r, said.getvalue()
class BgPool:
    def __init__(self):
        from concurrent.futures import ProcessPoolExecutor
        self.ex, self.jobs = ProcessPoolExecutor(os.cpu_count() or 4), {}
    def start(self, bg, cells, rows, flow=None, backdrop=None):
        k = (bg, flow is not None, backdrop)
        if k not in self.jobs:
            self.jobs[k] = self.ex.submit(_bg_job, (cells, rows), dict(dither=BBG_RULE.get(bg, True), flow=flow, backdrop=backdrop, edge=bg in EDGE_BGS, ramp=bg in RAMP_BGS))
        return self.jobs[k]
    def get(self, *a, **kw):
        import copy
        r, said = self.start(*a, **kw).result()
        print(said, end='')
        return copy.deepcopy(r)
def convert_bg_e(cells, rows, dither=True, flow=None, backdrop=None, edge=False):
    usual = convert_bg_usual(cells, rows, dither, flow, backdrop)
    if not edge: return usual
    e = convert_bg_(cells, rows, False, flow, backdrop, True)
    if e is None: return usual
    r0, r1 = edge_recall(cells, usual, rows), edge_recall(cells, e, rows)
    vprint('  edges kept %.3f usual, %.3f edge-keeping: %s' % (r0, r1, 'edge-keeping' if r1 > r0 else 'usual'))
    return e if r1 > r0 else usual
def convert_bg_usual(cells, rows, dither=True, flow=None, backdrop=None):
    plain = convert_bg_(cells, rows, False, flow, backdrop, contrast=not flow)
    if not dither: return plain
    n0 = len(plain[0])
    fits = lambda d: d[4] and len(d[0]) <= max(n0 * (1 + BBG_GROW), n0 + 8) and not (n0 <= 192 < len(d[0])) and         len(d[0]) <= BBG_MAX_TILES
    cands = [(bg_error(cells, plain, rows) - BBG_FLAT_HEAD, 0, plain, (False, None))]

    cap, most = settings.get('battle_dither_strength'), settings.get('battle_dither_limit') / 100
    cap = None if cap == 'auto' else float(cap)
    held = lambda d: fits(d) and (most >= 1 or bg_checker(d, rows) <= most)
    for k, rule in enumerate((BBG_DITHER if dither is True else dither, FIELD_DITHER)):
        if cap == 0 or not most: break
        d = convert_bg_(cells, rows, rule, flow, backdrop, contrast=not flow, dl=cap)
        if not held(d): continue
        e = bg_error(cells, d, rows)
        cands.append((e, k + 1, d, (rule, cap)))
        s = convert_bg_(cells, rows, rule, flow, backdrop, contrast=not flow, dl=min(BBG_PAIR_DL, cap or BBG_PAIR_DL))
        if not held(s): continue
        es = bg_error(cells, s, rows)
        if es <= e + BBG_SOFT_HEAD and bg_detail(cells, s, rows) >= bg_detail(cells, d, rows) - BBG_SOFT_DETAIL:
            cands[-1] = (min(e, es), k + 1, s, (rule, min(BBG_PAIR_DL, cap or BBG_PAIR_DL)))
    best, (rule, dl) = min(cands, key=lambda c: c[:2])[2:]
    if flow: return best
    t = convert_bg_(cells, rows, rule, flow, backdrop, contrast=True, dl=dl, tint=True)
    e0, e1, d0, d1 = bg_error(cells, best, rows), bg_error(cells, t, rows), bg_detail(cells, best, rows), bg_detail(cells, t, rows)
    ok = held(t) and e1 < e0 and d1 >= d0
    if t[:3] != best[:3]: vprint('  tint rule: CIE94 %.2f -> %.2f, structure %.3f -> %.3f: %s' % (e0, e1, d0, d1, 'tint' if ok else 'kept'))
    return t if ok else best
def snes_img(cells, rows):
    img = np.zeros((rows * 8, 256, 3))
    for (tx, ty), cols in cells.items():
        if ty < rows:
            for y, r in enumerate(cols):
                for x, v in enumerate(r):
                    if v is not None: img[ty * 8 + y, tx * 8 + x] = snes_color(v)
    return img
def md_img(tiles, mp, pal, rows):
    import colorconv as cc
    show = lambda w: cc.show(((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7))
    img = np.zeros((rows * 8, 256, 3))
    for k, w in enumerate(mp):
        tx, ty = k % 32, k // 32
        b = tiles[w & 0x7ff]
        px = [[(b[y * 4 + x // 2] >> (4 if x % 2 == 0 else 0)) & 15 for x in range(8)] for y in range(8)]
        if w & 0x800: px = [r[::-1] for r in px]
        if w & 0x1000: px = px[::-1]
        for y in range(8):
            for x in range(8):
                if px[y][x] or pal[0]: img[ty * 8 + y, tx * 8 + x] = show(pal[px[y][x]])
    return img
def bg_error(cells, res, rows):
    import colorconv as cc
    from convert import cie94
    from colour_error import seen
    a = cc.cielab(seen(snes_img(cells, rows))) * 100
    return cie94(a, cc.cielab(seen(md_img(res[0], res[1], res[2], rows))) * 100).mean()
def tile_px(tiles, w):
    b = tiles[w & 0x7ff]
    px = [[(b[y * 4 + x // 2] >> (4 if x % 2 == 0 else 0)) & 15 for x in range(8)] for y in range(8)]
    if w & 0x800: px = [r[::-1] for r in px]
    if w & 0x1000: px = px[::-1]
    return px
def joint_bg(owns, rows):
    pix, cnt = [], Counter()
    for k in range(rows * 32):
        per = [tile_px(o[0], o[1][k]) for o in owns]
        cell = [[(('F', per[0][y][x]) if all(q[y][x] == per[0][y][x] for q in per) and per[0][y][x] in BBG_FIXED
                   else tuple(o[2][per[m][y][x]] for m, o in enumerate(owns))) if all(q[y][x] for q in per) else None
                 for x in range(8)] for y in range(8)]
        pix.append(cell)
        cnt.update(t for r in cell for t in r if t and t[0] != 'F')
    into, live = {}, dict(cnt)
    while len(live) > BBG_CAP:
        t = min(live, key=lambda v: (live[v], v))
        u = min((v for v in live if v != t), key=lambda v: (sum(cdist(a, b) for a, b in zip(t, v)), v))
        live[u] += live.pop(t)
        into[t] = u
    def find(t):
        while t in into: t = into[t]
        return t
    order = sorted(live, key=lambda v: (-live[v], v))
    idx = {t: k + 1 for k, t in enumerate(order)}
    for i, slot in zip(FIX_IN(False), BBG_FIXED): idx['F', slot] = i
    tiles, index, mp = [], {}, []
    for cell in pix:
        px = [[(idx[t] if t[0] == 'F' else idx[find(t)]) if t else 0 for t in r] for r in cell]
        hit = None
        for hf in (0, 1):
            for vf in (0, 1):
                q = px
                if hf: q = [r[::-1] for r in q]
                if vf: q = q[::-1]
                kq = md_tile(q)
                if kq in index and hit is None: hit = (index[kq], hf, vf)
        if hit is None:
            index[md_tile(px)] = len(tiles); tiles.append(md_tile(px)); hit = (len(tiles) - 1, 0, 0)
        t, hf, vf = hit
        mp.append(t | hf << 11 | vf << 12)
    pals = [[0] + [t[m] for t in order] + [0] * (15 - len(order)) for m in range(len(owns))]
    for p in pals:
        for i, slot in zip(FIX_IN(False), BBG_FIXED): p[i] = BBG_FIXED[slot]
    out = [bbg_slots(tiles, p) for p in pals]
    return out[0][0], mp, [q for _, q in out]
def tile_flip(t, f):
    rows = [t[y * 4:y * 4 + 4] for y in range(8)]
    if f & 1: rows = [bytes((b & 15) << 4 | b >> 4 for b in r[::-1]) for r in rows]
    return b''.join(rows[::-1] if f & 2 else rows)
NEAR_SKIP = {31, 46}
def near_merge(tiles, mp, pals, flow=None):
    sys.path.insert(0, os.path.join(HERE, '..', 'map'))
    import convert as cv
    res = dict(tiles=tiles, fmts={k: [[w | k << 13] for w in mp] for k in range(len(pals))},
               cram=[v for pal in pals for v in pal], anim=[], fire=False, fire_tile=len(tiles),
               pal_anim=[(k, 0, 0) for k in range(FLOW_SLOT, FLOW_SLOT + 4)] if flow else [])
    got = cv.share_tiles([res])[0]
    words = [q[0] for q in got['fmts'][0]]
    order = {t: i for i, t in enumerate(tiles)}
    live = sorted({w & 0x7ff for w in words}, key=lambda i: order[got['tiles'][i]])
    remap = {old: new for new, old in enumerate(live)}
    out = []
    for w0, w in zip(mp, words):
        fl = w0 & 0x1800 if tiles[w0 & 0x7ff] == got['tiles'][w & 0x7ff] else w & 0x1800
        out.append(fl | remap[w & 0x7ff])
    return [got['tiles'][i] for i in live], out
BBG_DITHER = (3.0, 0.7, 0.005)
BBG_PAIR_DL = 8.0
BBG_RULE = {11: (0.0, 0.75, 0.005)}
BBG_SOFT_HEAD, BBG_SOFT_DETAIL = 0.15, 0.005
BBG_FLAT_HEAD = 0.3

BBG_CONTRAST = 5.0
BBG_CONTRAST_TOUCH = 0.10
FIELD_DITHER = (6.0, 0.5, 0.01)
BBG_GROW = 0.25

def contrast_steps(cnt, adj, tbl, skip):
    import colorconv as cc
    L = lambda c: cc.cielab(np.asarray(snes_color(c), float))[0] * 100
    lv = lambda w: ((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7)
    touch = Counter()
    for (a, b), v in adj.items(): touch[a, b] += v; touch[b, a] += v
    nbr = {}
    for (a, b), v in touch.items(): nbr.setdefault(a, []).append((b, v))
    out = {}
    for c in sorted(cnt, key=lambda c: -cnt[c]):
        if c in skip or c not in nbr: continue
        edges = sum(v for _, v in nbr[c])
        big = [b for b, v in nbr[c] if tbl[b] == tbl[c] and cnt[b] > cnt[c] and v >= BBG_CONTRAST_TOUCH * edges]
        if not big: continue
        d = L(c) - L(max(big, key=lambda b: (cnt[b], b)))
        if abs(d) < BBG_CONTRAST: continue
        sg = 1 if d > 0 else -1
        g = tuple(min(7, max(0, v + sg)) for v in lv(tbl[c]))
        if g != lv(tbl[c]): out[c] = (cc.md_word(g),) * 2
    return out

BBG_TINT, BBG_TINT_SHARE, BBG_TINT_DL, BBG_TINT_HUE, BBG_TINT_ERR = 4.0, .02, 8.0, 45, 1.35
def tint_steps(cnt, adj, tbl):
    import colorconv as cc
    from convert import cie94
    gen, total, out = cc.GEN_LAB * 100, sum(cnt.values()), dict(tbl)
    hue = np.degrees(np.arctan2(gen[:, 2], gen[:, 1]))
    chroma = np.hypot(gen[:, 1], gen[:, 2])
    for c in sorted(cnt, key=lambda c: -cnt[c]):
        g = ((tbl[c] >> 1) & 7, (tbl[c] >> 5) & 7, (tbl[c] >> 9) & 7)
        s = cc.cielab(np.asarray(snes_color(c), float)) * 100
        if not g[0] == g[1] == g[2] or not g[0] or np.hypot(s[1], s[2]) < BBG_TINT or cnt[c] < BBG_TINT_SHARE * total: continue
        if not any(b != c and out[b] == tbl[c] and adj[b, c] + adj[c, b] for b in cnt): continue
        e = cie94(s[None], gen)
        ok = (chroma >= BBG_TINT) & (np.abs(gen[:, 0] - s[0]) <= BBG_TINT_DL) & \
             (np.abs((hue - np.degrees(np.arctan2(s[2], s[1])) + 180) % 360 - 180) <= BBG_TINT_HUE)
        k = int(np.where(ok, e, 1e9).argmin())
        if ok[k] and e[k] <= BBG_TINT_ERR * e[g[0] * 73]: out[c] = cc.md_word(cc.GEN[k])
    return out
def bg_checker(res, rows):
    from collections import Counter as C_
    on = {}
    for i, t in enumerate(res[0]):
        px = np.array([[b >> 4, b & 15] for b in t]).reshape(8, 8)
        q = np.pad(px, ((0, 1), (0, 1)), mode='wrap')
        on[i] = ((q[1:, 1:] == px) & (q[:-1, 1:] != px) & (q[1:, :-1] != px)).sum() >= 16
    return sum(on[w & 0x7ff] for w in res[1][:rows * 32]) / (rows * 32)
def bg_lines(cells, rows, src):
    import colorconv as cc
    ix = {c: i for i, c in enumerate(src)}
    img = np.full((rows * 8, 256), len(src))
    for (tx, ty), cols in cells.items():
        if ty < rows: img[ty * 8:ty * 8 + 8, tx * 8:tx * 8 + 8] = [[len(src) if c is None else ix[c] for c in r] for r in cols]
    return cc.line_pairs(img, [snes_color(c) for c in src] + [(0, 0, 0)])[:-1, :-1]
def convert_bg_(cells, rows, dither, flow=None, backdrop=None, edge=False, ramp=False, contrast=False, dl=None, tint=False):
    if dither is True: dither = BBG_DITHER
    cnt, adj = Counter(), Counter()
    for (tx, ty), cols in cells.items():
        if ty < rows:
            for y, r in enumerate(cols):
                for x, c in enumerate(r):
                    if c is None: continue
                    cnt[c] += 1
                    for n in (r[x + 1] if x < 7 else None, cols[y + 1][x] if y < 7 else None):
                        if n is not None and n != c: adj[c, n] += 1
    src = sorted(cnt)
    a = [[adj[p, q] for q in src] for p in src]
    tbl = dict(zip(src, md_pal(src, [cnt[c] for c in src], a, bg_lines(cells, rows, src)))) if src else {}
    if edge and src:
        cap = BBG_CAP - (4 if flow else 0)
        tbl0 = dict(zip(src, md_pal(src, [cnt[c] for c in src], [[0] * len(src)] * len(src))))
        if len(set(tbl0.values())) > cap: return None
        tbl = edge_pal(cnt, adj, (tbl, tbl0), cap)
    if ramp and src and not flow: tbl = ramp_pal(cnt, adj, tbl, BBG_CAP)
    if tint: tbl = tint_steps(cnt, adj, tbl)
    pairs = dither_pairs([(c, snes_color(c), cnt[c], tbl[c]) for c in sorted(src, key=lambda c: -cnt[c])],
                         *(() if flow else dither), dl=dl) if dither else {}
    if contrast: pairs.update(contrast_steps(cnt, adj, tbl, pairs))
    refs = {}
    for (tx, ty), cols in cells.items():
        if ty < rows:
            refs[tx, ty] = [[(pairs[c][(x + y) & 1] if c in pairs else tbl[c]) if c is not None else None
                             for x, c in enumerate(r)] for y, r in enumerate(cols)]
    if backdrop is not None:
        refs = {key: [[None if (c == backdrop or (c is None and backdrop == 0)) and not (flow and flow[key][y][x])
                       else (0 if c is None else c) for x, c in enumerate(row)] for y, row in enumerate(tile)]
                for key, tile in refs.items()}
    import convert as cv_
    cap0, cv_.PAL_CAP[0] = cv_.PAL_CAP[0], BBG_CAP - (4 if flow else 0)
    fixed = set(BBG_FIXED.values()) if BBG_USE_FIXED else set()
    try: pals, _, err = reduce_colors(refs, 1, fixed=fixed)
    finally: cv_.PAL_CAP[0] = cap0
    pal = [backdrop or 0] + list(pals[0]) + [0] * (15 - len(pals[0]))
    if fixed:
        for i, slot in zip(FIX_IN(flow), BBG_FIXED): pal[i] = BBG_FIXED[slot]
    if flow:
        assert len(pals[0]) < FLOW_SLOT, len(pals[0])
        np_ = len(pals[0])
    tiles, index, mp = [], {}, []
    near = {}
    def nearest(c):
        if c not in near:
            near[c] = min(range(1, 16), key=lambda i: cdist(c, pal[i]) if pal[i] or i <= len(pals[0]) else 999)
        return near[c]
    for ty in range(rows):
        for tx in range(32):
            px = [[0 if c is None else nearest(c) for c in r] for r in refs[tx, ty]]
            if flow:
                fl = flow[tx, ty]
                px = [[FLOW_SLOT + fl[y][x] - 1 if fl[y][x] else v for x, v in enumerate(r)] for y, r in enumerate(px)]
            key = md_tile(px)
            hit = None
            for hf in (0, 1):
                for vf in (0, 1):
                    q = px
                    if hf: q = [r[::-1] for r in q]
                    if vf: q = q[::-1]
                    k = md_tile(q)
                    if k in index and hit is None: hit = (index[k], hf, vf)
            if hit is None:
                index[key] = len(tiles); tiles.append(key); hit = (index[key], 0, 0)
            t, hf, vf = hit
            mp.append(t | hf << 11 | vf << 12)
    tiles, pal = bbg_slots(tiles, pal, bool(flow))
    return tiles, mp, pal, err, len(pairs)
ESPERS = {0: 'RAMUH', 1: 'IFRIT', 2: 'SHIVA', 3: 'SIREN', 4: 'TERRATO', 5: 'SHOAT', 6: 'MADUIN', 7: 'BISMARK', 8: 'STRAY',
          9: 'PALIDOR', 10: 'TRITOCH', 11: 'ODIN', 12: 'RAIDEN', 13: 'BAHAMUT', 14: 'ALEXANDR',
          15: 'CRUSADER_1', 16: 'GUARD', 17: 'KIRIN', 18: 'ZONESEEK', 19: 'CARBUNKL', 20: 'PHANTOM', 21: 'SRAPHIM',
          22: 'GOLEM', 23: 'UNICORN', 24: 'FENRIR', 25: 'STARLET', 26: 'PHOENIX', 27: 'TIGERBREAK', 28: 'CRUSADER_2', 30: 'IMP'}
ESPER_FIRST = 384
ESPER_N = 31
ESPER_SLOTS = list(range(1, 16))
ESPER_MAX_TILES = 160
def esper_fit(md, use, slots):
    live = Counter({v: use[v] for v in use})
    rep = {v: v for v in live}
    while len(live) > len(slots):
        from sprite_pals import dist_table, w2g
        D = dist_table()
        vs = list(live)
        a, b = min(((x, y) for i, x in enumerate(vs) for y in vs[i + 1:]),
                   key=lambda xy: D[w2g(md[xy[0]]), w2g(md[xy[1]])] * min(live[xy[0]], live[xy[1]]))
        keep, drop = (a, b) if live[a] >= live[b] else (b, a)
        live[keep] += live.pop(drop)
        for v in rep:
            if rep[v] == drop: rep[v] = keep
    if all(v in slots for v in live): at = {v: v for v in live}
    else: at = {v: slots[k] for k, v in enumerate(sorted(live, key=lambda v: (-live[v], v)))}
    pal = [0] * 16
    for v, j in at.items(): pal[j] = md[v]
    return pal, [0] + [at[rep[v]] if v in rep else 0 for v in range(1, 16)]
def esper_images(c, h, disasm, props, gfx_file, pal_file, lz):
    h.append('typedef struct { u8 x, y, size, tile; } EsperPiece;\n'
             'typedef struct { u8 w, h, ntiles, npieces; const EsperPiece *pc; const u8 *lz; const u16 *pal; u16 slots; const u8 *wt; } EsperGfx;\n'
             ''
             '\n'
             '#define ESPER_MAX_TILES %d\n'
             'extern const u8 esper_gfx_ix[%d];\n'
             'extern const EsperGfx esper_gfx[%d];' % (ESPER_MAX_TILES, ESPER_N, len(ESPERS)))
    ix, rows, tot = [0xff] * ESPER_N, [], 0
    for k, (n, name) in enumerate(sorted(ESPERS.items())):
        mid = ESPER_FIRST + n
        assert props[mid][0] == name, (mid, props[mid][0], name)
        sz, grid, pal = monster_image(disasm, props, gfx_file, pal_file, mid)
        cells, w = mon_cells(grid)
        hgt = max(ty for _, ty in cells) + 1
        use = Counter(v for row in grid for t in row if t for r in t for v in r if v)
        md = md_pal16(pal, use)
        cram, remap = esper_fit(md, use, ESPER_SLOTS)
        pcs, tiles = [], []
        for py in range(0, hgt, 4):
            for px in range(0, w, 4):
                cc = [(tx, ty) for (tx, ty) in cells if px <= tx < px + 4 and py <= ty < py + 4]
                if not cc: continue
                x0, x1 = min(x for x, _ in cc), max(x for x, _ in cc)
                y0, y1 = min(y for _, y in cc), max(y for _, y in cc)
                pw, ph = x1 - x0 + 1, y1 - y0 + 1
                pcs.append((x0 * 8, y0 * 8, (pw - 1) << 2 | (ph - 1), len(tiles)))
                for tx in range(x0, x1 + 1):
                    for ty in range(y0, y1 + 1):
                        t = grid[ty][tx]
                        tiles.append(md_tile([[remap[v] for v in r] for r in t]) if t else bytes(32))
        assert len(tiles) <= ESPER_MAX_TILES, '%s: %d tiles' % (name, len(tiles))
        data = b''.join(tiles)
        tot += len(data)
        nm = name.lower()
        lz.append(data)
        c.append('static const EsperPiece esper_pc_%s[%d] = { %s };' % (nm, len(pcs), ', '.join('{ %d, %d, %d, %d }' % p for p in pcs)))
        c.append('static const u16 esper_pal_%s[16] = { %s };' % (nm, ', '.join('0x%04X' % v for v in cram)))
        slots = sum(1 << j for j in set(remap[1:]) if j)
        cnt = [0] * 16
        for v, npx in use.items(): cnt[remap[v]] += npx
        wt = [0] + [(cnt[j] * 255 + max(cnt) - 1) // max(cnt) for j in range(1, 16)]
        c.append('static const u8 esper_wt_%s[16] = { %s };' % (nm, ', '.join('%d' % v for v in wt)))
        rows.append('    { %d, %d, %d, %d, esper_pc_%s, @LZ%d@, esper_pal_%s, 0x%04X, esper_wt_%s }  /* %s %d */' % (
            w * 8, hgt * 8, len(tiles), len(pcs), nm, len(lz) - 1, nm, slots, nm, name, n))
        ix[n] = k
        vprint('%s: %dx%d px, %d colours, %d pieces, %d tiles, %d bytes' % (
            'monster Imp image' if name == 'IMP' else 'esper ' + name, w * 8, hgt * 8, len(use), len(pcs), len(tiles), len(data)))
    c.append('const u8 esper_gfx_ix[%d] __attribute__((section(".page7"))) = { %s };' % (ESPER_N, ', '.join('0x%02X' % v for v in ix)))
    c.append('const EsperGfx esper_gfx[%d] __attribute__((section(".page7"))) = {\n%s\n};' % (len(rows), ',\n'.join(rows)))
    vprint('esper images: %d bytes' % tot)

BOLT = dict(BASE=0x0B00, FIRST=0x835, N=9)
BOLT_M = (0, 3, 4, 5)
def attack_gfx(c, h, name, g, bpp):
    tsz = 24 if bpp == 3 else 16
    n = len(g) // tsz
    out = bytearray()
    for t in range(n):
        s = g[t * tsz:(t + 1) * tsz]
        for r in range(8):
            p0, p1, p2 = s[r * 2], s[r * 2 + 1], (s[16 + r] if bpp == 3 else 0)
            px = [((p0 >> (7 - x)) & 1) | ((p1 >> (7 - x)) & 1) << 1 | ((p2 >> (7 - x)) & 1) << 2 for x in range(8)]
            if bpp == 3:
                q = [px[x] * 8 + px[x + 1] for x in range(0, 8, 2)]
                out += bytes([q[0] | (q[3] >> 4) << 6, q[1] | (q[3] >> 2 & 3) << 6, q[2] | (q[3] & 3) << 6])
            else:
                q = [px[x] * 4 + px[x + 1] for x in range(0, 8, 2)]
                out += bytes([q[0] << 4 | q[1], q[2] << 4 | q[3]])
    c.append('const u8 %s_px[%d] __attribute__((aligned(2))) = {\n%s\n};' % (name, len(out), words(list(out), 32, '0x%02X')))
    h.append('#define %s_N %d                       /* %d */' % (name.upper(), n, bpp))
    h.append('extern const u8 %s_px[%d];      /* %d %d */'
             % (name, len(out), bpp, tsz))
    vprint('%s: %d tiles, planar %d -> packed pixel pairs %d bytes' % (name, n, len(g), len(out)))
FX_DL, FX_GAIN, FX_MIN, FX_NEW, FX_KEEP = 30, 0.7, 5.0, 0.85, 0.95
FX_OLD = {56, 83, 198, 81, 62, 106, 152, 153, 154}
FX_ONE = {55: 0x8EE, 202: 0x60E}
def effect_light(p, snes, nv, wt, cols, maps, pins, diths):
    import itertools, colorconv as cc
    if p in FX_OLD: return
    show = lambda w: np.array(cc.show(((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7)), float)
    err = lambda a, b: float(cc.cie94_sq(a, b)) ** .5
    light = lambda w: float(cc.cielab(show(w))[0]) * 100
    rgb, gen = [np.array(cc.snes_rgb(x), float) for x in snes], md_pal(snes[1:])
    BW = {4: 0x000, 5: 0xEEE}
    for var, top in ((0, nv), (1, nv), (2, 4)):
        shown = [v for v in range(1, top) if var != 1 or any(((snes[v] >> (5 * ch)) & 31) >= 20 for ch in range(3))]
        if not shown: continue
        w = {v: max(wt[v], 1e-3) for v in shown}
        tot = sum(w.values())
        words = set(gen) | set(cols[var * 6:var * 6 + 6]) | (set(BW.values()) if var == 0 else set())
        one = {(v, q): err(rgb[v], show(q)) for v in shown for q in words}
        mix = {(v, frozenset(ab)): err(rgb[v], (show(ab[0]) + show(ab[1])) / 2) for ab in itertools.combinations(sorted(words), 2)
               if abs(light(ab[0]) - light(ab[1])) <= FX_DL and err(show(ab[0]), show(ab[1])) <= FX_DL * 1.5 for v in shown}
        for k in (1, 2, 3):
            at, mi = var * 6 + k * (k - 1) // 2, var * 3 + k - 1
            def fit(cl):
                T = list(enumerate(cl)) + (list(BW.items()) if var == 0 else [])
                e, got = 0, {}
                for v in shown:
                    b1, t1 = min((one[v, q], t) for t, q in T)
                    best = (b1, t1, None)
                    if b1 > FX_MIN:
                        for (ta, a), (tb, b) in itertools.combinations(T, 2):
                            m = mix.get((v, frozenset((a, b))), 1e9) if a != b else 1e9
                            if m < FX_GAIN * b1 and m < best[0]: best = (m, ta, tb)
                    e += w[v] * best[0]; got[v] = best[1:]
                return e / tot, got
            old = cols[at:at + k]
            e0 = 0
            for v in shown:
                q = (pins[k - 1] >> (2 * v)) & 3 if var == 0 else 0
                a, d = show((0x000, 0xEEE)[q - 1] if q else old[min((maps[mi] >> (2 * v)) & 3, k - 1)]), (diths[mi] >> (3 * v)) & 7
                if d and d <= 5 and var != 1: a = (a + show(BW[d] if d > 3 else old[d - 1])) / 2
                e0 += w[v] * err(rgb[v], a) / tot
            (e1, got), cl = fit(old), old
            lim = e1 * FX_NEW
            for sub in itertools.combinations(shown, min(k, len(shown))):
                c2 = [gen[m - 1] for m in sub]
                c2 += [c2[-1]] * (k - len(c2))
                e2, g2_ = fit(c2)
                if e2 < lim and e2 < e1: e1, got, cl = e2, g2_, c2
            if e1 >= e0 * FX_KEEP: continue
            mp, pm, dm = 0, 0, diths[mi] if var == 1 else 0
            for v in range(8):
                if v not in got: mp |= 3 << (2 * v); continue
                a, b = got[v]
                if b is not None and a >= 4: a, b = b, a
                mp |= (a if a < 4 else min(range(k), key=lambda j: err(rgb[v], show(cl[j])))) << (2 * v)
                if a >= 4: pm |= (a - 3) << (2 * v)
                if b is not None: dm = dm & ~(7 << (3 * v)) | (b if b >= 4 else b + 1) << (3 * v)
            cols[at:at + k], maps[mi], diths[mi] = cl, mp, dm
            if var == 0: pins[k - 1] = pm
def effect_pal_tables(c, h, rom, t2, g2, t3, g3):
    import itertools, colorconv as cc
    fptr = struct.unpack('<%dH' % ((0xD50000 - 0xD4DF3C) // 2), rom.at(0xD4DF3C, 0xD50000 - 0xD4DF3C))
    d1 = rom.at(0xD10000, 0x10000)
    gprop = rom.at(0xD4D000, 0xD4DF3C - 0xD4D000)
    hist_t = {}
    def tile_hist(bpp, tn):
        key = (bpp, tn)
        if key not in hist_t:
            g, tsz = (g2, 16) if bpp == 2 else (g3, 24)
            s, hh = g[tn * tsz:(tn + 1) * tsz], [0] * 8
            if len(s) == tsz:
                for r in range(8):
                    p0, p1, p2 = s[r * 2], s[r * 2 + 1], (s[16 + r] if bpp == 3 else 0)
                    for x in range(8):
                        hh[((p0 >> (7 - x)) & 1) | ((p1 >> (7 - x)) & 1) << 1 | ((p2 >> (7 - x)) & 1) << 2] += 1
            hist_t[key] = hh
        return hist_t[key]
    hist_s = {}
    def script_hist(s):
        s &= 0x7fff
        if s in hist_s: return hist_s[s]
        hh = [0] * 8
        if s * 6 + 6 <= len(gprop):
            gp = gprop[s * 6:s * 6 + 6]
            bpp = 2 if gp[0] >> 7 else 3
            tiles, nt = (t2, 8192) if bpp == 2 else (t3, 12288)
            base = ((((gp[0] >> 6) & 1) << 8) | gp[1]) * 32
            first = gp[2] | gp[3] << 8
            for f in range(gp[0] & 0x3f):
                if first + f + 1 >= len(fptr): break
                a, e = fptr[first + f], fptr[first + f + 1]
                while a + 1 < e:
                    b0, b1 = d1[a], d1[a + 1]
                    if b0 == 0xff and b1 == 0xff: break
                    blk = (b1 & 7) | ((b1 >> 3) & 7) * 8
                    for k in range(4):
                        w = tiles[(base + (blk >> 3) * 32 + (blk & 7) * 2 + (k & 1) * 16 + (k >> 1)) % nt]
                        for v, n in enumerate(tile_hist(bpp, w & 0x3fff)): hh[v] += n
                    a += 2
        hist_s[s] = hh
        return hh
    use = [[0] * 8 for _ in range(245)]
    pairs = set()
    seen, any3 = [False] * 245, [False] * 245
    def pair(s, p):
        if s == 0xffff or p >= 240: return
        hh = script_hist(s)
        for v in range(8): use[p][v] += hh[v]
        gp = gprop[(s & 0x7fff) * 6:(s & 0x7fff) * 6 + 6]
        if len(gp) == 6 and not gp[0] >> 7: any3[p] = True
        seen[p] = True
        pairs.add((s & 0x7fff, p))
    aap = rom.at(0xD07FB2, 406 * 14)
    for k in range(406):
        e = aap[k * 14:k * 14 + 14]
        for li in range(3): pair(e[li * 2] | e[li * 2 + 1] << 8, e[6 + li])
    wap = rom.at(0xECE400, 128 * 8)
    for k in range(128):
        w = wap[k * 8:k * 8 + 8]
        pair(w[0], w[2]); pair(w[1], w[2]); pair(w[3], w[4])
    pals = rom.at(0xD26000, 240 * 16) + rom.at(0xC2B07D, 4 * 16) + reflect_palette(rom)
    p_snes = lambda p: struct.unpack('<8H', pals[p * 16:p * 16 + 16])
    mx = lambda w: max((w >> (5 * ch)) & 31 for ch in range(3))
    dims = []
    for s, p in sorted(q for q in pairs if q[1]):
        hh, sn = script_hist(s), p_snes(p)
        d_ = [v for v in range(1, 8) if hh[v]]
        if d_ and all(mx(sn[v]) < 20 for v in d_) and max(mx(sn[v]) for v in d_) >= 8 and any(mx(sn[v]) >= 20 for v in range(1, 4 if gprop[s * 6] >> 7 else 8)):
            dims.append((s, p, hh))
        elif s in (0x1c6, 0x27f):
            dims.append((s, p, hh))
    gen_all, map_all, pin_all, dith_all = [], [], [], []
    plab = [cc.cielab(cc.snes_rgb(x)) for x in (0x0000, 0x7fff)]
    lin = lambda u: (u / 255) ** 2.2
    def g_rgb(w): return tuple(cc.DAC[w >> s & 7] for s in (1, 5, 9))
    def g_lab(w): return cc.cielab(g_rgb(w))
    def mix_lab(w1, w2):
        return cc.cielab(tuple(int(255 * ((lin(x) + lin(y)) / 2) ** (1 / 2.2) + .5) for x, y in zip(g_rgb(w1), g_rgb(w2))))
    dl = lambda u, w: sum((x - y) ** 2 for x, y in zip(u, w)) ** 0.5
    nd = [0, 0, 0]
    for p in range(245):
        snes = list(struct.unpack('<8H', pals[p * 16:p * 16 + 16]))
        gen = md_pal(snes[1:])
        lab = [cc.cielab(cc.snes_rgb(x)) for x in snes]
        nv = 4 if seen[p] and not any3[p] else 8
        wt = [use[p][v] if sum(use[p][1:nv]) else 1 for v in range(8)]
        cols, maps, pins, diths = [], [], [], []
        for var in range(3):
            top = 4 if var == 2 else nv
            shown = [v for v in range(1, top) if var != 1 or any(((snes[v] >> (5 * ch)) & 31) >= 20 for ch in range(3))]
            for k in (1, 2, 3):
                d = lambda a, b: sum((x - y) ** 2 for x, y in zip(lab[a], lab[b])) ** 0.5
                dp = lambda a, q: sum((x - y) ** 2 for x, y in zip(lab[a], plab[q])) ** 0.5
                npin = 2 if var == 0 else 0
                near = lambda v, sub: min([d(v, m) for m in sub] + [dp(v, q) for q in range(npin)])
                best = None
                for sub in itertools.combinations(shown, min(k, len(shown))) if shown else [()]:
                    cost = sum(max(wt[v], 1e-3) * near(v, sub) for v in shown) if sub else 0
                    if best is None or cost < best[0] - 1e-9: best = (cost, sub)
                sub = list(best[1])
                pm = 0
                for v in shown:
                    if npin and sub and min(dp(v, q) for q in range(npin)) < min(d(v, m) for m in sub):
                        pm |= (1 + min(range(npin), key=lambda q: dp(v, q))) << (2 * v)
                if var == 0: pins.append(pm)
                cl = [gen[m - 1] for m in sub] + [0] * (k - len(sub))
                cl = cl + [cl[-1]] * (k - len(cl)) if cl else [0] * k
                mp = 0
                for v in range(8):
                    j = 3 if v not in shown else min(range(len(sub)), key=lambda j: d(v, sub[j]))
                    mp |= j << (2 * v)
                dm = 0
                tg = [(j + 1, cl[j]) for j in range(len(sub))] + ([(4, 0x000), (5, 0xEEE)] if npin else [])
                for v in range(1, 8):
                    if var == 1:
                        if v in shown or v >= nv or not sub or max((snes[v] >> (5 * ch)) & 31 for ch in range(3)) < 8: continue
                        c2 = cc.cielab(tuple(min(255, 2 * x) for x in cc.snes_rgb(snes[v])))
                        j = min(range(len(sub)), key=lambda j: dl(c2, g_lab(cl[j])))
                        if dl(c2, g_lab(cl[j])) < .30: dm |= (j + 1) << (3 * v); nd[1] += 1
                        continue
                    if v not in shown or not sub: continue
                    q = (pm >> (2 * v)) & 3
                    aw = (0x000, 0xEEE)[q - 1] if q else cl[(mp >> (2 * v)) & 3]
                    e1 = dl(lab[v], g_lab(aw))
                    if e1 < .06: continue
                    bb = None
                    for code, bw in tg:
                        if bw == aw or dl(g_lab(aw), g_lab(bw)) > .40: continue
                        em = dl(lab[v], mix_lab(aw, bw))
                        if em < 0.6 * e1 and (bb is None or em < bb[0]): bb = (em, code)
                    if bb: dm |= bb[1] << (3 * v); nd[var] += 1
                diths.append(dm)
                cols += cl; maps.append(mp)
        effect_light(p, snes, nv, wt, cols, maps, pins, diths)
        if p in FX_ONE: cols[0] = cols[6] = cols[12] = FX_ONE[p]
        if snes[2:] == list(struct.unpack('<6H', pals[56 * 16 + 4:56 * 16 + 16])):
            Y, O, R, X = 0, 1, 2, 3
            cols[3:6] = [0xAEE, 0x08E, 0x02A]
            maps[2] = sum(j << (2 * v) for v, j in enumerate((X, Y, Y, O, O, R, R, X)))
            diths[2] = 2 << 6 | 3 << 12 | 6 << 18
            pins[2] &= 0x000c
        if p == 81:
            Y, O, R, X = 0, 1, 2, 3
            cols[3:6] = [0xAEE, 0x0CE, 0x06C]
            maps[2] = sum(j << (2 * v) for v, j in enumerate((X, Y, Y, O, O, R, R, X)))
            diths[2] = 3 << 12 | 6 << 18
            pins[2] = 0
            cols[9:12] = cols[3:6]
            maps[5] = sum(j << (2 * v) for v, j in enumerate((X, Y, Y, O, O, R, X, X)))
            diths[5] = 3 << 12 | 3 << 18 | 3 << 21
        gen_all.append(cols); map_all.append(maps); pin_all.append(pins); dith_all.append(diths)
    for s, p, hh in dims:
        sn, cols, maps, diths = p_snes(p), list(gen_all[p]), list(map_all[p]), list(dith_all[p])
        dv = [v for v in range(1, 8) if hh[v] and mx(sn[v]) >= 8]
        br = [v for v in dv if mx(sn[v]) >= 20]
        dbl = {v: sn[v] if v in br else sum(min(31, 2 * ((sn[v] >> (5 * ch)) & 31)) << (5 * ch) for ch in range(3)) for v in dv}
        cols[6:12], maps[3:6] = [], []
        for k in (1, 2, 3):
            sub = sorted(sorted(dv, key=lambda v: (v not in br, -hh[v]))[:k])
            cl = md_pal([dbl[v] for v in sub])
            cols[6 + len(cl) * 0 + k * (k - 1) // 2:6 + k * (k - 1) // 2] = cl + [cl[-1]] * (k - len(cl))
            near = {v: min(range(len(sub)), key=lambda j: dl(cc.cielab(cc.snes_rgb(dbl[v])), cc.cielab(cc.snes_rgb(dbl[sub[j]])))) for v in dv}
            maps.insert(2 + k, sum((near[v] if v in br else 3) << (2 * v) for v in range(8)))
            diths[2 + k] = sum((near[v] + 1) << (3 * v) for v in dv if v not in br)
        assert len(cols) == 18 and len(maps) == 9
        gen_all.append(cols); map_all.append(maps); pin_all.append(pin_all[p]); dith_all.append(diths)
        vprint('effect script $%03X, palette %d: only dim colours drawn, its own added colours' % (s, p))
    NP = len(gen_all)
    c.append('const u16 btl_effdim[%d][2] = { %s };' % (len(dims) or 1, ', '.join('{ 0x%03X, %d }' % (s, p) for s, p, _ in dims) or '{ 0xFFFF, 0 }'))
    h.append('#define EFFDIM_N %d\nextern const u16 btl_effdim[%d][2];'
             % (len(dims) or 1, len(dims) or 1))
    c.append('const u16 btl_effpal[%d][3][6] = { %s };' % (NP, ', '.join(
        '{ %s }' % ', '.join('{ %s }' % ', '.join('0x%03X' % x for x in cl[i:i + 6]) for i in (0, 6, 12)) for cl in gen_all)))
    c.append('const u16 btl_effmap[%d][3][3] = { %s };' % (NP, ', '.join(
        '{ %s }' % ', '.join('{ %s }' % ', '.join('0x%04X' % x for x in mp[i:i + 3]) for i in (0, 3, 6)) for mp in map_all)))
    c.append('const u16 btl_effpin[%d][3] = { %s };' % (NP, ', '.join(
        '{ %s }' % ', '.join('0x%04X' % x for x in pm) for pm in pin_all)))
    c.append('const u32 btl_effdith[%d][3][3] = { %s };' % (NP, ', '.join(
        '{ %s }' % ', '.join('{ %s }' % ', '.join('0x%06X' % x for x in dm[i:i + 3]) for i in (0, 3, 6)) for dm in dith_all)))
    h.append('extern const u16 btl_effpin[][3];'
             '')
    h.append('extern const u16 btl_effpal[][3][6];'
             '')
    h.append('extern const u16 btl_effmap[][3][3];'
             '')
    h.append('extern const u32 btl_effdith[][3][3];'
             '')
    vprint('effect palettes: 245 x 3 x 3 slot tables (%d palettes with pixel weights); dithered colours: %d 3bpp, %d '
          'half see-through, %d 2bpp' % (sum(1 for p in range(240) if sum(use[p][1:])), nd[0], nd[1], nd[2]))
def bolt_bake(c, h, rom, t2, g2):
    nfp = (0xD50000 - 0xD4DF3C) // 2
    fptr = struct.unpack('<%dH' % nfp, rom.at(0xD4DF3C, nfp * 2))
    d1 = rom.at(0xD10000, 0x10000)
    keys = set()
    for f in range(BOLT['N']):
        a, e = fptr[BOLT['FIRST'] + f], fptr[BOLT['FIRST'] + f + 1]
        while a + 1 < e:
            b0, b1 = d1[a], d1[a + 1]
            if b0 == 0xff and b1 == 0xff: break
            keys.add(0x100 | ((b1 >> 6) & 1) << 7 | ((b1 >> 7) & 1) << 6 | (b1 & 7) | ((b1 >> 3) & 7) * 8)
            a += 2
    ngfx = len(g2) // 16
    def tile(blk, hf, vf, k):
        sx, sy = (k >> 1) ^ hf, (k & 1) ^ vf
        w = t2[(BOLT['BASE'] + (blk >> 3) * 32 + (blk & 7) * 2 + sy * 16 + sx) % 8192]
        tn, th, tv = w & 0x3fff, ((w >> 14) & 1) ^ hf, ((w >> 15) & 1) ^ vf
        if tn >= ngfx: return [0] * 8
        g, rows = g2[tn * 16:tn * 16 + 16], []
        for r in range(8):
            px = [BOLT_M[((g[r * 2] >> (7 - x)) & 1) | ((g[r * 2 + 1] >> (7 - x)) & 1) << 1] for x in range(8)]
            if th: px = px[::-1]
            rows.append(sum(v << (28 - 4 * i) for i, v in enumerate(px)))
        return rows[::-1] if tv else rows
    keys = sorted(keys)
    idx = [0] * 512
    blocks = []
    for j, k in enumerate(keys):
        idx[k & 0x1ff] = j + 1
        blocks.append([w for t in range(4) for w in tile(k & 0x3f, (k >> 7) & 1, (k >> 6) & 1, t)])
    c.append('const u8 bolt_idx[512] = { %s };' % ', '.join(map(str, idx)))
    c.append('const u32 bolt_blk[%d][32] = {' % len(blocks) + chr(10) + (',' + chr(10)).join('    { %s }' % ', '.join('0x%08X' % w for w in b) for b in blocks) + chr(10) + '};')
    h.append('extern const u8 bolt_idx[512];')
    h.append('extern const u32 bolt_blk[%d][32];' % len(blocks))
    recs, at, span = [], [], []
    for f in range(BOLT['N']):
        a, e = fptr[BOLT['FIRST'] + f], fptr[BOLT['FIRST'] + f + 1]
        g = [[0] * 16 for _ in range(16)]
        while a + 1 < e:
            b0, b1 = d1[a], d1[a + 1]
            if b0 == 0xff and b1 == 0xff: break
            g[b0 & 15][b0 >> 4] = 0x100 | ((b1 >> 6) & 1) << 7 | ((b1 >> 7) & 1) << 6 | (b1 & 7) | ((b1 >> 3) & 7) * 8
            a += 2
        at.append(len(recs))
        used = [r for r in range(16) if any(g[r])]
        span.append((min(used) * 16, max(used) * 16 + 16) if used else (0, 0))
        def row_out(o, y):
            for i in range(0, 16, 2):
                l, r = o[i], o[i + 1]
                if l and r: recs.append((i * 16, y, l, r, 0, 0))
                elif l: recs.append((i * 16, y, l, 0, 0, 0))
                elif r: recs.append(((i + 1) * 16, y, r, 0, 0, 0))
        row = 0
        while row < 16:
            if not any(g[row]): row += 1; continue
            y, ra = row * 16, list(g[row])
            if row % 2 == 0 and row < 15 and any(g[row + 1]):
                rb = list(g[row + 1])
                for i in range(0, 16, 2):
                    if ra[i] and ra[i + 1] and rb[i] and rb[i + 1]:
                        recs.append((i * 16, y, ra[i], ra[i + 1], rb[i], rb[i + 1]))
                        ra[i] = ra[i + 1] = rb[i] = rb[i + 1] = 0
                row_out(rb, y + 16)
                row += 1
            row_out(ra, y)
            row += 1
    at.append(len(recs))
    c.append('const BoltPiece bolt_pieces[%d] = {' % len(recs) + chr(10) + (',' + chr(10)).join(
        '    { %d, %d, { 0x%03X, 0x%03X, 0x%03X, 0x%03X } }' % r for r in recs) + chr(10) + '};')
    c.append('const u8 bolt_pose_at[%d] = { %s };' % (len(at), ', '.join(map(str, at))))
    c.append('const u8 bolt_pose_y[%d][2] = { %s };' % (len(span), ', '.join('{ %d, %d }' % v for v in span)))
    h.append('typedef struct { u8 x, y; u16 k[4]; } BoltPiece;')
    h.append('extern const BoltPiece bolt_pieces[%d];' % len(recs))
    h.append('extern const u8 bolt_pose_at[%d];' % len(at))
    h.append('extern const u8 bolt_pose_y[%d][2];' % len(span))
    vprint('bolt pieces: %d records (%d bytes)' % (len(recs), len(recs) * 10 + len(at) + 2 * len(span)))
    for k, v in BOLT.items(): h.append('#define BOLT_%s %d' % (k, v))
    h.append('#define BOLT_M 0x%08X' % (BOLT_M[0] << 24 | BOLT_M[1] << 16 | BOLT_M[2] << 8 | BOLT_M[3]))
    vprint('bolt baked: %d blocks (%d bytes)' % (len(blocks), len(blocks) * 128 + 512))
def pearl_tables(tab):
    rows, v, x, step, left = [], 0, 0, 1, tab[0]
    for l in range(152):
        if l == 75:
            v, step, left = v - 1, -1, tab[x]
        elif not left:
            v, x = v - 1, x + step
            left = tab[max(x, 0)]
        rows.append(((l + v) & 7) * 4)
        v, left = v - 1, left - 1
    half, d, w, y = [], 0x4c, 0x4c, 0
    while w >= y:
        half.append(w)
        d -= 2 * y - 1
        y += 1
        if d < 0:
            w -= 1
            d += 2 * w
    half += [k - 1 for k in range(len(half) - 1, 0, -1) if half[k] != half[k - 1]]
    edge = [0x80 - half[min(75 - l if l < 76 else l - 76, 75)] for l in range(152)]
    return rows, [-e & 7 for e in edge]
PAGE7 = re.compile(r'^(static )?const (u8|u16) (\*const )?(mon_ix|mon_pal|mon_tiles)_\d+\[|^const u16 btl_tiles[23]\[|^const (u16|u32) btl_(effpal|effdith|frame_ptrs)\[|'
                   r'^const u8 btl_gfx[23]_px\[|^const u8 btl_bank_d[01]\[|^(static )?const u8 btl_lz(_dict)?\[|^static const (u8|u16|EsperPiece) esper_(pc|pal|wt)_\w+\[')
PAGE11 = re.compile(r'^(static )?const (u8|u16) (\*const )?(bbg_tb\d+|bbg_tiles|bbg_map|bbg_pal)_\d+\[')
def page7(s):
    page = 7 if PAGE7.match(s) else 11 if PAGE11.match(s) else 0
    if not page:
        return s
    a = '__attribute__((aligned(2)))'
    if a in s:
        return s.replace(a, '__attribute__((aligned(2), section(".page%d")))' % page, 1)
    return s.replace(' = {', ' __attribute__((section(".page%d"))) = {' % page, 1)
def main():
    disasm, rom_path, out = sys.argv[1], sys.argv[2], sys.argv[3]
    preview = sys.argv[sys.argv.index('--preview') + 1] if '--preview' in sys.argv else None
    rom = Rom(rom_path)
    global TRAIN_ROM
    TRAIN_ROM = rom
    text_codec = Codec.load(out)
    sys.path.insert(0, os.path.join(HERE, '..', 'map'))
    from ff6map import FF6Data
    fd = FF6Data(disasm)
    global MAPS
    MAPS = content.maps(disasm)
    groups, forms = {}, {}
    from area import treasures
    box_groups = {t[4] for mp in MAPS for t in treasures(disasm, mp) if t[3] & 0xe0 == 0x20}
    for g in sorted(box_groups - set(EVENT_GROUPS)):
        vprint('battle.py: monster-in-a-box group $%02X' % g)
    for g in sorted(set(EVENT_GROUPS) | box_groups):
        a = rom.at(EVENT_BATTLE_GROUP + g * 4, 4)
        groups[g] = (a[0] | a[1] << 8, a[2] | a[3] << 8)
        for f in groups[g]:
            m = rom.at(BATTLE_MONSTERS + f * 15, 15)
            p = rom.at(BATTLE_PROP + f * 4, 4)
            mons = form_slots(m)
            forms[f] = (m, p, mons)
    rand_maps = []
    for mp in MAPS:
        prop = fd.props[mp].raw
        if not prop[5] & 0x80: continue
        g = rom.at(SUB_BATTLE_GROUP + mp, 1)[0]
        rf = [int.from_bytes(rom.at(RAND_BATTLE_GROUP + g * 8 + i * 2, 2), 'little') & 0x1ff for i in range(4)]
        rate = rom.at(SUB_BATTLE_RATE + mp // 4, 1)[0] >> (mp % 4 * 2) & 3
        rand_maps.append((mp, rate, prop[2] & 0x7f, rf))
        for f in rf:
            m = rom.at(BATTLE_MONSTERS + f * 15, 15)
            p = rom.at(BATTLE_PROP + f * 4, 4)
            forms[f] = (m, p, form_slots(m))
    world_forms, wsec = set(), {}
    for sx, sy in content.WORLD_SECTORS:
        sec = sy * 8 + sx
        for g in range(4):
            grp = rom.at(WORLD_BATTLE_GROUP + sec * 4 + g, 1)[0]
            if grp == 0xff:
                wsec[sec, g] = 'veldt'; continue
            rf = [int.from_bytes(rom.at(RAND_BATTLE_GROUP + grp * 8 + i * 2, 2), 'little') & 0x1ff for i in range(4)]
            wsec[sec, g] = rf
            for f in rf:
                if f in forms: continue
                world_forms.add(f)
                m = rom.at(BATTLE_MONSTERS + f * 15, 15)
                p = rom.at(BATTLE_PROP + f * 4, 4)
                forms[f] = (m, p, form_slots(m))
    form_order = sorted(forms, key=lambda f: (f in world_forms, f))
    mon_ids = sorted({mid for _, _, mons in forms.values() for mid, _ in mons})
    char_ais = {}
    props, gfx_file, pal_file = monster_gfx_props(disasm)
    h, c = [], []
    h.append('')
    h.append('#ifndef BATTLE_DATA_H\n#define BATTLE_DATA_H\n#include <genesis.h>\n')
    h.append('typedef struct { u8 speed, atk, hit, evade, mblock, def, mdef, mag; u16 hp, mp, exp, gil; u8 level, flags, status;\n'
             '                 u8 absorb, nul, weak, attack_anim, special; u8 name[10]; u8 gfx; u16 id; u8 special_name[10];\n'
             '              const u8 *ai; u16 ai_retal; u8 immune1; u8 items[4]; u8 prop[32]; u8 control[4]; u8 special_anim; } MonsterDef;\n'
             ''
             '')
    h.append('typedef struct { u8 x, y, size, tile; } MonPiece;'
             ''
             ''
             '\n'
             'typedef struct { u8 size, nt; const u32 *tiles; const u16 *pal; const u8 *packed; const u8 *ix; u8 npc, vtiles; const MonPiece *pc; } MonsterGfx;'
             ''
             ''
             ''
             '')
    h.append('@MON_CACHE@')
    h.append('typedef struct { u16 id; u8 n; u8 flags; u16 mon[6]; u8 pos[6]; u8 shown; u8 prop[4]; u8 slots; u16 pal[16]; u16 mapi[6]; u8 pos0[6]; } Formation;\n'
             ''
             '\n'
             'extern const u8 form_maps[][16];\n'
             '#define FORM_MAP(f, i) (form_maps[(f)->mapi[i]])')
    h.append('typedef struct { u16 ntiles; const u8 *const *tiles; const u8 *map; const u16 *pal; } BattleBG;')
    c.append('\n#include "battle_data.h"\n')
    gfx_keys, gfx_index = [], {}
    defs = []
    for mid in mon_ids:
        b = rom.at(MONSTER_PROP + mid * 32, 32)
        name = rom.at(MONSTER_NAME + mid * 10, 10)
        gk = (props[mid][0], props[mid][3], mid == 0x106)
        if gk not in gfx_index:
            gfx_index[gk] = len(gfx_keys); gfx_keys.append(mid)
        defs.append((mid, b, name, gfx_index[gk]))
    IMP_MID = ESPER_FIRST + 30
    assert props[IMP_MID][0] == 'IMP', props[IMP_MID]
    imp_gi = len(gfx_keys)
    gfx_keys.append(IMP_MID)
    gfx_use, gfx_md = {}, {}
    mon_data, mon_occ = {}, {}
    gsz, mon_pc, mon_box = {}, {}, {}
    for gi, mid in enumerate(gfx_keys):
        n, grid, pal = monster_image(disasm, props, gfx_file, pal_file, mid)
        box0 = n
        cells, w = mon_cells(grid)
        n = max(w, max((ty + 1 for _, ty in cells), default=0), 1)
        grid = [row[:n] for row in grid[:n]]
        gsz[gi] = n
        use = Counter(v for row in grid for t in row if t for r in t for v in r if v)
        mp = md_pal16(pal, use)
        gfx_use[gi] = {mp[v]: 0 for v in use}
        for v, k in use.items():
            gfx_use[gi][mp[v]] += k
        gfx_md[gi] = mp
        data = b''.join(md_tile(grid[ty][tx]) if grid[ty][tx] else bytes(32) for ty in range(n) for tx in range(n))
        mon_data[gi] = data
        mon_occ[gi] = mon_cells(grid)
        mon_pc[gi] = mon_pieces(mon_occ[gi][0])
        assert len(mon_pc[gi]) <= 17, 'monster graphics %d: %d pieces (FF6 draws at most 17: sprite.asm:3373)' % (gi, len(mon_pc[gi]))
        mon_box[gi] = box0
        c.append('static const u16 mon_pal_%d[16] = { %s };' % (gi, ', '.join('0x%04X' % v for v in mp)))
        if preview:
            from PIL import Image
            img = Image.new('RGB', (n * 8, n * 8))
            for ty in range(n):
                for tx in range(n):
                    t = grid[ty][tx]
                    for y in range(8):
                        for x in range(8):
                            img.putpixel((tx * 8 + x, ty * 8 + y), snes_color(pal[t[y][x]]) if t and t[y][x] else (40, 0, 40))
            img.save(os.path.join(preview, 'mon_%d_%s.png' % (gi, props[mid][0].lower())))
    import tilelz
    from area import arr
    mon_used, mon_ix = {}, {}
    for gi, data in mon_data.items():
        tl = [data[k * 32:k * 32 + 32] for k in range(len(data) // 32)]
        used = [t for t in tl if any(t)]
        assert len(used) <= 255, 'monster graphics %d: over 255 tiles with pixels' % gi
        ix, j = [], 0
        for t in tl:
            if any(t): j += 1; ix.append(j)
            else: ix.append(0)
        mon_used[gi], mon_ix[gi] = b''.join(used), ix
    gsize = lambda gi: len(mon_used[gi])
    local_gi = {mid: gi for mid, _, _, gi in defs}
    raw = {imp_gi}
    for f in form_order:
        gis = sorted({local_gi[mid] for mid, _ in forms[f][2]}, key=gsize, reverse=True)
        while sum(gsize(g) for g in gis if g not in raw) > 8192 - ANIM_RESERVE:
            raw.add(next(g for g in gis if g not in raw))
    worst, worst_f = 0, None
    for f in form_order:
        need = sum(gsize(g) for g in {local_gi[mid] for mid, _ in forms[f][2]} if g not in raw)
        if need > worst: worst, worst_f = need, f
    SLOT_POOL = 160
    for f in form_order:
        sl = sum(sum(((p[2] >> 2) + 1) * ((p[2] & 3) + 1) for p in mon_pc[g]) for g in {local_gi[mid] for mid, _ in forms[f][2]})
        assert sl <= SLOT_POOL, 'formation %s needs %d monster slots, battle.c SLOT_POOL is %d' % (f, sl, SLOT_POOL)
        sp = sum(len(mon_pc[local_gi[mid]]) for mid, _ in forms[f][2])
        assert sp <= 20, 'formation %s draws %d monster sprites, battle.c MC_MAX is 20' % (f, sp)
    mon_cache_sz = (worst + 31) & ~31
    assert worst <= mon_cache_sz <= 8192 - ANIM_RESERVE, 'a formation needs %d bytes of monster graphics' % worst
    vprint('MON_CACHE %d bytes (formation %s needs %d)' % (mon_cache_sz, worst_f, worst))
    h[h.index('@MON_CACHE@')] = '#define MON_CACHE %d' % mon_cache_sz
    rows, mon_bytes = [], [0, 0]
    lz, c_lz = [], len(c)
    for gi, mid in enumerate(gfx_keys):
        data = mon_used[gi]
        mon_bytes[0] += len(mon_data[gi])
        c.append(arr('u8', 'mon_ix_%d' % gi, mon_ix[gi], 32, '%d'))
        c.append('static const MonPiece mon_pc_%d[%d] = { %s };' % (gi, len(mon_pc[gi]), ', '.join('{ %d, %d, %d, %d }' % p for p in mon_pc[gi])))
        vt = sum(((p[2] >> 2) + 1) * ((p[2] & 3) + 1) for p in mon_pc[gi])
        if gi in raw:
            c.append('static const u32 mon_tiles_%d[%d] = {\n%s\n};' % (gi, len(data) // 4, words(list(struct.unpack('>%dI' % (len(data) // 4), data)), 8, '0x%08X')))
            rows.append('    { %d, %d, mon_tiles_%d, mon_pal_%d, 0, mon_ix_%d, %d, %d, mon_pc_%d }' % (gsz[gi], len(data) // 32, gi, gi, gi, len(mon_pc[gi]), vt, gi))
            mon_bytes[1] += len(data)
        else:
            lz.append(data)
            rows.append('    { %d, %d, 0, mon_pal_%d, @LZ%d@, mon_ix_%d, %d, %d, mon_pc_%d }' % (gsz[gi], len(data) // 32, gi, len(lz) - 1, gi, len(mon_pc[gi]), vt, gi))
    c.append('const MonsterGfx monster_gfx[%d] = {\n%s\n};' % (len(gfx_keys), ',\n'.join(rows)))
    h.append('#define MON_GFX_IMP %d' % imp_gi)
    h.append('#define MON_PC_MAX %d' % max(len(v) for v in mon_pc.values()))
    vprint('monster graphics: %d -> %d bytes (empty tiles dropped; %d kept unpacked: the second number)' % (mon_bytes[0], mon_bytes[1], len(raw)))
    esper_images(c, h, disasm, props, gfx_file, pal_file, lz)
    dic, blob, at = tilelz.pack_group(lz)
    for k in range(c_lz, len(c)): c[k] = re.sub(r'@LZ(\d+)@', lambda m: 'btl_lz + %d' % at[int(m.group(1))], c[k])
    c[c_lz:c_lz] = [arr('u8', 'btl_lz_dict', list(dic), 32, '0x%02X', static=False), arr('u8', 'btl_lz', list(blob), 32, '0x%02X')]
    h.append('extern const u8 btl_lz_dict[];')
    vprint('packed monsters and espers: %d -> %d bytes' % (sum(map(len, lz)), len(dic) + len(blob)))
    for mid, _, _, _ in defs:
        sc, _ = ai_script(rom, mid)
        c.append('static const u8 ai_%d[%d] = { %s };' % (mid, len(sc), ', '.join('0x%02X' % v for v in sc)))
    c.append('const MonsterDef monster_defs[%d] = {' % len(defs))
    for mid, b, name, gi in defs:
        hp, mp, exp, gil = struct.unpack('<4H', b[8:16])
        c.append('    { %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, 0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X, %d, 0x%02X, { %s }, %d, %d },  /* %s */' % (
            b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], hp, mp, exp, gil, b[16], b[18], b[19], b[23], b[24], b[25], b[26], b[31],
            ', '.join('0x%02X' % menu_to_dlg(x) for x in name), gi, mid,
            ''.join(chr(x - 0x80 + 65) if x < 0x9a else chr(x - 0x9a + 97) if x < 0xb4 else '-' for x in name if x != 0xff)))
        sn = rom.at(MONSTER_SPECIAL_NAME + mid * 10, 10)
        c[-1] = c[-1].replace(' },  /* ', ', { %s } },  /* ' % ', '.join('0x%02X' % menu_to_dlg(x) for x in sn), 1)
        c[-1] = c[-1].replace(' },  /* ', ', ai_%d, %d },  /* ' % (mid, ai_script(rom, mid)[1]), 1)
        c[-1] = c[-1].replace(' },  /* ', ', 0x%02X },  /* ' % b[20], 1)
        c[-1] = c[-1].replace(' },  /* ', ', { %s } },  /* ' % ', '.join('0x%02X' % v for v in rom.at(MONSTER_ITEMS + mid * 4, 4)), 1)
        c[-1] = c[-1].replace(' },  /* ', ', { %s } },  /* ' % ', '.join('0x%02X' % v for v in b), 1)
        c[-1] = c[-1].replace(' },  /* ', ', { %s } },  /* ' % ', '.join('0x%02X' % v for v in rom.at(MONSTER_CONTROL + mid * 4, 4)), 1)
        c[-1] = c[-1].replace(' },  /* ', ', %d },  /* ' % rom.at(MONSTER_SPECIAL_ANIM + mid, 1)[0], 1)
    c.append('};')
    local = {mid: i for i, (mid, _, _, _) in enumerate(defs)}
    lgi = {mid: gi for mid, _, _, gi in defs}
    nmoved = 0
    orig_pos = {f: [q for _, q in forms[f][2]] for f in form_order}
    for f in form_order:
        m, p, mons = forms[f]
        keep = {k for k, (mid, _) in enumerate(mons) if props[mid][0].lower() in SPACE_KEEP}
        sh = [k for k in range(len(mons)) if form_shown(m) >> k & 1]
        new = [(q >> 4, q & 15) for _, q in mons]
        sub = FORM_PLACE.get(f) or form_respace([(mons[k][1] >> 4, mons[k][1] & 15, lgi[mons[k][0]]) for k in sh], mon_occ,
                                               {j for j, k in enumerate(sh) if k in keep})
        assert len(sub) == len(sh), (f, sub, sh)
        for j, k in enumerate(sh): new[k] = sub[j]
        for k, ((mid, q), (x, y)) in enumerate(zip(mons, new)):
            if (x, y) != (q >> 4, q & 15):
                vprint('formation %d: monster %d %s moved (%d,%d) -> (%d,%d)' % (f, k, props[mid][0].lower(), q >> 4, q & 15, x, y))
                nmoved += 1
        forms[f] = (m, p, [(mid, x << 4 | y) for (mid, _), (x, y) in zip(mons, new)])
    vprint('formations: %d monsters moved apart' % nmoved)
    if '--pieces' in sys.argv:
        import piece_report
        piece_report.report(sys.argv[sys.argv.index('--pieces') + 1], mon_pieces, mon_occ, mon_pc, mon_box, gsz, gfx_keys,
                            lambda mid: props[mid][0], lgi, form_order, forms, orig_pos, form_shown)
    for f in form_order:
        m, mons = forms[f][0], forms[f][2]
        ov = [o for o in form_overlaps([(q >> 4, q & 15, lgi[mid]) for mid, q in mons], mon_occ)
              if form_shown(m) >> o[0] & 1 and form_shown(m) >> o[1] & 1]
        for a, b, sh, bs in ov:
            na = props[mons[a][0]][0].lower(); nb = props[mons[b][0]][0].lower()
            vprint('formation %d: monsters %d %s (%d,%d) and %d %s (%d,%d): %s' % (
                f, a, na, mons[a][1] >> 4, mons[a][1] & 15, b, nb, mons[b][1] >> 4, mons[b][1] & 15,
                'share a tile' if sh else 'side by side (no column between)'))
    c.append('const Formation formations[%d] = {' % len(forms))
    form_index, map_pool = {}, {(0,) * 16: 0}
    for i, (f, (m, p, mons)) in enumerate((f, forms[f]) for f in form_order):
        form_index[f] = i
        ids = [local[mid] for mid, _ in mons] + [0] * (6 - len(mons))
        pos = [q for _, q in mons] + [0] * (6 - len(mons))
        epal, emap = formation_palette([defs[k][3] for k in ids[:len(mons)]], gfx_use, gfx_md)
        pos0 = list(orig_pos[f]) + [0] * (6 - len(mons))
        c.append('    { %d, %d, 0x%02X, { %s }, { %s }, 0x%02X, { %s }, 0x%02X, { %s }, { %s }, { %s } },' % (f, len(mons), m[0], ', '.join(map(str, ids)),
                 ', '.join('0x%02X' % q for q in pos), form_shown(m), ', '.join('0x%02X' % q for q in p), form_used(m),
                 ', '.join('0x%03X' % v for v in epal), ', '.join(str(map_pool.setdefault(tuple(mp), len(map_pool))) for mp in emap + [[0] * 16] * (6 - len(emap))),
                 ', '.join('0x%02X' % q for q in pos0)))
    c.append('};')
    assert len(map_pool) < 0x10000 and len(defs) < 0x10000 and len(forms) < 0xffff
    c.append('const u8 form_maps[%d][16] = {' % len(map_pool) + chr(10) + (',' + chr(10)).join(
        '    { %s }' % ', '.join(map(str, mp)) for mp in sorted(map_pool, key=map_pool.get)) + chr(10) + '};')
    vprint('formation colour maps: %d distinct (%d bytes)' % (len(map_pool), 16 * len(map_pool)))
    c.append('const u16 event_battle_forms[256][2] = {\n    [0 ... 255] = { 0xffff, 0xffff },\n%s\n};' % ',\n'.join(
        '    [%d] = { %d, %d }' % (g, form_index[a], form_index[b]) for g, (a, b) in sorted(groups.items())))
    c.append('const RandBattleMap rand_battle_maps[%d] = {\n%s\n};' % (len(rand_maps) + 1, ',\n'.join(
        ['    { %d, %d, %d, { %s } }' % (mp, rate, bg, ', '.join(str(form_index[f]) for f in rf))
         for mp, rate, bg, rf in rand_maps] + ['    { 0xffff, 0, 0, { 0 } }'])))
    wf = [[0xfffe] * 4 if wsec.get((sec, g)) == 'veldt' else [form_index[f] for f in wsec[sec, g]] if (sec, g) in wsec
          else [0xffff] * 4 for sec in range(64) for g in range(4)]
    c.append('const u16 world_battle_forms[64 * 4][4] = {\n%s\n};' % ',\n'.join('    { %s }' % ', '.join(str(v) for v in q) for q in wf))
    c.append('const u8 world_battle_rate[64] = { %s };' % ', '.join('0x%02X' % v for v in rom.at(WORLD_BATTLE_RATE, 64)))
    h.append('extern const u16 world_battle_forms[64 * 4][4];')
    h.append('extern const u8 world_battle_rate[64];')
    h.append('typedef struct { u16 map; u8 rate, bg; u16 form[4]; } RandBattleMap;')
    for i, (f, (m, p, mons)) in enumerate((f, forms[f]) for f in form_order):
        if p[1] & 0x80: char_ais[p[2]] = rom.at(CHAR_AI + p[2] * 24, 24)
    if 'veldt' in wsec.values(): char_ais[0x0a] = rom.at(CHAR_AI + 0x0a * 24, 24)
    h.append('typedef struct { u8 flags, bg, targets, song; u8 slot[4][5]; const u8 *ai[4]; u16 ai_retal[4]; } CharAIDef;\n'
             ''
             '')
    h.append('extern const CharAIDef *const char_ai_defs[24];')
    for k, e in sorted(char_ais.items()):
        ptrs, rets = [], []
        for sl in range(4):
            prop, gfx, scr = e[4 + sl * 5:7 + sl * 5]
            if prop == 0xFF or scr == 0xFF or (prop & 0xc0) == 0x80:
                ptrs.append('NULL'); rets.append('0'); continue
            sc, rt = ai_script(rom, 0x100 + scr)
            c.append('static const u8 cai_%d_%d[%d] = { %s };' % (k, sl, len(sc), ', '.join('0x%02X' % v for v in sc)))
            ptrs.append('cai_%d_%d' % (k, sl)); rets.append(str(rt))
        c.append('static const CharAIDef char_ai_%d = { 0x%02X, 0x%02X, 0x%02X, 0x%02X, { %s }, { %s }, { %s } };' % (
            k, e[0], e[1], e[2], e[3], ', '.join('{ %s }' % ', '.join('0x%02X' % v for v in e[4 + sl * 5:9 + sl * 5]) for sl in range(4)), ', '.join(ptrs), ', '.join(rets)))
    c.append('const CharAIDef *const char_ai_defs[24] = { %s };' % ', '.join('[%d] = &char_ai_%d' % (k, k) for k in sorted(char_ais)))
    h.append('extern const RandBattleMap rand_battle_maps[];')
    rng = rom.at(RNG_TBL, 256)
    c.append('const u8 rng_tbl[256] = {\n%s\n};' % ',\n'.join(
        '    ' + ', '.join('0x%02x' % b for b in rng[i:i + 16]) for i in range(0, 256, 16)))
    h.append('extern const u8 rng_tbl[256];')
    mp = rom.at(MAGIC_PROP, 256 * 14)
    c.append('const u8 magic_prop[256][14] = {\n%s\n};' % ',\n'.join(
        '    { ' + ', '.join('0x%02x' % b for b in mp[i * 14:i * 14 + 14]) + ' }' for i in range(256)))
    h.append('extern const u8 magic_prop[256][14];')
    h.append('')
    h.append('#define NUM_MONSTER_DEFS %d\n#define NUM_FORMATIONS %d' % (len(defs), len(forms)))
    places = bestiary_places(rom, disasm, fd, MAPS, mon_ids, forms, groups, box_groups, rand_maps, wsec)
    assert len(places) == len(defs)
    c.append('const u16 bestiary_place[%d][2] = {\n    %s\n};' % (len(places), ',\n    '.join(
        ', '.join('{0x%04x,0x%04x}' % v for v in places[i:i + 6]) for i in range(0, len(places), 6))))
    h.append('extern const u16 bestiary_place[NUM_MONSTER_DEFS][2];'
             '')
    h.append('extern const MonsterDef monster_defs[];\nextern const MonsterGfx monster_gfx[];\nextern const Formation formations[];')
    h.append('extern const u16 event_battle_forms[256][2];')
    from dialog import Dialog
    chars = Dialog(disasm).chars
    encode = battle_encoder(disasm)
    def pack_codes(codes):
        raw = bytes(codes + [0])
        packed = text_codec.encode(raw)
        assert text_codec.decode(packed) == raw
        return list(packed)
    txt = open(os.path.join(disasm, 'assets/text/battle_dlg.en.txt'), encoding='utf-8').read()
    for name in ['TRITOCH_INTRO_%d' % k for k in range(1, 7)] + ['WHELK_%d' % k for k in range(1, 7)] + ['KEFKA_INTRO']:
        codes = pack_codes(encode(txt.split('#text:%s\n' % name)[1].split('{0}')[0]))
        c.append('const u8 bdlg_%s[] = { %s };' % (name.lower(), ', '.join('0x%02X' % b for b in codes)))
        h.append('extern const u8 bdlg_%s[];' % name.lower())
    ents = [e.split('\n', 1)[1].split('{0}')[0] for e in txt.split('#text:')[1:]]
    names = []
    pad = {84: [('the A Button', 0, '@')], 86: [('press A!', 0, 'press @!')],
           212: [('press the{n}\nA Button', 0, 'press{n}\n@')], 215: [('the A Button', 0, '@')]}
    def encode_pad(k, body):
        for phrase, n, rep in pad.get(k, []):
            assert phrase in body, 'battle dialogue %d: no "%s"' % (k, phrase)
            body = body.replace(phrase, rep.replace('@', '\x02%d\x02' % n))
        out = []
        for i, part in enumerate(body.split('\x02')):
            out += [0x1F, int(part)] if i & 1 else (encode(part) if part else [])
        return out
    for k, body in enumerate(ents):
        try: codes = encode_pad(k, body)
        except (KeyError, ValueError): codes = []
        c.append('static const u8 bdlg_n%d[] = { %s };' % (k, ', '.join('0x%02X' % b for b in pack_codes(codes))))
        names.append('bdlg_n%d' % k)
    c.append('const u8 *const bdlg_tbl[%d] = { %s };' % (len(names), ', '.join(names)))
    h.append('extern const u8 *const bdlg_tbl[%d];' % len(names))
    an = []
    for a in range(256):
        if a < 0x36: raw = rom.at(0xE6F567 + a * 7 + 1, 6)
        elif a < 0x51: raw = rom.at(0xE6F6E1 + (a - 0x36) * 8, 8)
        else: raw = rom.at(0xE6F7B9 + (a - 0x51) * 10, 10)
        nm = [menu_to_dlg(b) for b in raw]
        if a < 0x36:
            nm = [0x20 + ord(ch) - 65 if ch.isupper() else 0x3a + ord(ch) - 97 for ch in GBA_MAGIC[a]]
        while nm and nm[-1] in (0, 0x7f): nm.pop()
        an += (nm + [0] * 10)[:10]
    c.append('const u8 attack_name_tbl[256 * 10] = { %s };' % ', '.join('0x%02X' % b for b in an))
    bn = []
    for k in range(8):
        bn += [menu_to_dlg(b) if b != 0xff else 0 for b in rom.at(0xCF3C40 + k * 12, 12)]
    c.append('const u8 swd_name_tbl[8 * 12] = { %s };' % ', '.join('0x%02X' % b for b in bn))
    h.append('extern const u8 swd_name_tbl[8 * 12];')
    h.append('extern const u8 attack_name_tbl[256 * 10];')
    amsg = open(os.path.join(disasm, 'assets/text/attack_msg.en.txt'), encoding='utf-8').read()
    encode_attack = attack_encoder(disasm)
    msgs = []
    for k, e in enumerate(amsg.split('#text')[1:]):
        body = e.split(chr(10), 1)[1].split('{0}')[0]
        try:
            codes = encode_attack(body)
        except (KeyError, ValueError): codes = []
        c.append('static const u8 amsg_%d[] = { %s };' % (k, ', '.join('0x%02X' % b for b in pack_codes(codes))))
        msgs.append('amsg_%d' % k)
    c.append('const u8 *const attack_msg_tbl[%d] = { %s };' % (len(msgs), ', '.join(msgs)))
    h.append('extern const u8 *const attack_msg_tbl[%d];' % len(msgs))
    pr, ph = pearl_tables(rom.at(0xC2D39F, 54))
    c.append('const u8 btl_pearl_row[152] = {\n%s\n};' % words(pr, 32, '%d'))
    c.append('const s16 btl_pearl_hs[152] = {\n%s\n};' % words(ph, 32, '%d'))
    h.append('extern const u8 btl_pearl_row[152];')
    h.append('extern const s16 btl_pearl_hs[152];')
    d0 = rom.at(0xD00000, 0xD000)
    assert max(struct.unpack('<32H', d0[0x9800:0x9840])) < len(d0)
    c.append('const u8 btl_bank_d0[0x%X] = {\n%s\n};' % (len(d0), words(list(d0), 32, '%d')))
    h.append('extern const u8 btl_bank_d0[0x%X];' % len(d0))
    wap = rom.at(0xECE400, 0xE6E8 - 0xE400)
    c.append('const u8 weapon_anim_prop[%d][8] = { %s };' % (len(wap) // 8, ', '.join(
        '{ %s }' % ', '.join(str(b) for b in wap[i:i + 8]) for i in range(0, len(wap), 8))))
    h.append('extern const u8 weapon_anim_prop[%d][8];' % (len(wap) // 8))
    ijt = rom.at(0xD10040, 257)
    c.append('const u8 item_jump_throw_anim[257] = { %s };' % ', '.join(str(b) for b in ijt))
    h.append('extern const u8 item_jump_throw_anim[257];')
    mn = 35
    map_ = rom.at(0xECE6E8, mn * 8)
    c.append('const u8 monster_attack_anim_prop[%d][8] = { %s };' % (mn, ', '.join(
        '{ %s }' % ', '.join(str(b) for b in map_[i:i + 8]) for i in range(0, len(map_), 8))))
    h.append('extern const u8 monster_attack_anim_prop[%d][8];' % mn)
    sh = char_shadow(rom)
    c.append('const u32 char_shadow_tiles[16] = { %s };' % ', '.join('0x%08X' % v for v in sh))
    h.append('extern const u32 char_shadow_tiles[16];')
    si = status_icons(rom)
    c.append('const u32 status_icon_tiles[%d] = {\n%s\n};' % (len(si), words(si, 8, '0x%08X')))
    h.append('extern const u32 status_icon_tiles[%d];' % len(si))

    bgd = rom.at(0xED8E5B, 64)
    c.append('const u8 battle_bg_dance[64] = { %s };' % ', '.join(str(b) for b in bgd))
    h.append('extern const u8 battle_bg_dance[64];')
    bgp = rom.at(0xE70000, 64 * 6)
    wavy = sum(1 << i for i in range(64) if bgp[i * 6 + 5] & 0x80)
    c.append('const u32 battle_bg_wavy[2] = { 0x%08X, 0x%08X };' % (wavy & 0xffffffff, wavy >> 32))
    h.append('extern const u32 battle_bg_wavy[2];')
    dp = rom.at(0xCFFE80, 32)
    c.append('const u8 dance_prop[8][4] = { %s };' % ', '.join('{ %s }' % ', '.join(str(b) for b in dp[k * 4:k * 4 + 4]) for k in range(8)))
    h.append('extern const u8 dance_prop[8][4];')
    dn = rom.at(0xE6FF9D, 8 * 12)
    c.append('const u8 dance_name_tbl[8 * 12] = { %s };' % ', '.join('0x%02X' % (menu_to_dlg(b) if b != 0xff else 0) for b in dn))
    h.append('extern const u8 dance_name_tbl[8 * 12];')
    sk = rom.at(0xCF4300, 384 * 2)
    c.append('const u8 monster_sketch[384][2] = { %s };' % ', '.join(
        '{ %d, %d }' % (sk[k], sk[k + 1]) for k in range(0, len(sk), 2)))
    h.append('extern const u8 monster_sketch[384][2];')
    h.append('#define MONSTER_CANT_SKETCH 0x20')
    c.append('const RageDef rage_tbl[255] = {')
    for mid in range(255):
        mp = rom.at(MONSTER_PROP + mid * 32, 32)
        nm = rom.at(MONSTER_NAME + mid * 10, 10)
        row = [menu_to_dlg(b) if b != 0xff else 0 for b in nm] + list(rom.at(0xCF4600 + mid * 2, 2)) +               [rom.at(MONSTER_SPECIAL_ANIM + mid, 1)[0], mp[26]] + [mp[k] for k in (20, 21, 22, 23, 25, 27, 28, 29, 30, 31)] + [menu_to_dlg(b) if b != 0xff else 0 for b in rom.at(MONSTER_SPECIAL_NAME + mid * 10, 10)]
        c.append('    { { %s }, { %s }, %d, %d, { %s }, { %s } },' % (', '.join(str(v) for v in row[:10]), ', '.join(str(v) for v in row[10:12]), row[12], row[13], ', '.join(str(v) for v in row[14:24]), ', '.join(str(v) for v in row[24:34])))
    c.append('};')
    h.append('typedef struct { u8 name[10], atk[2], anim, item, p[10], sname[10]; } RageDef;')
    h.append('extern const RageDef rage_tbl[255];')
    ft = [struct.unpack('<8H', rom.at(0xC2C745 + f * 16, 16)) for f in range(32)]
    c.append('const u8 btl_frame_tiles[32][6] = { %s };' % ', '.join(
        '{ %s }' % ', '.join(str((w // 32) & 0xff) for w in (t[2:] if t[0] == 0xffff else (t[0], t[1], t[2], t[3], t[4], t[6]))) for t in ft))
    h.append('extern const u8 btl_frame_tiles[32][6];')
    c.append('const u8 btl_action_frames[39 * 4] = { %s };' % ', '.join(str(b) for b in rom.at(0xC2C6A9, 39 * 4)))
    h.append('extern const u8 btl_action_frames[39 * 4];')
    c.append('const u8 btl_arctan[1024] = { %s };' % ', '.join(str(b) for b in rom.at(0xC2C945, 1024)))
    h.append('extern const u8 btl_arctan[1024];')
    c.append('const s16 btl_sine16[256] = { %s };' % ', '.join(str(v) for v in struct.unpack('<256h', rom.at(0xC2FC6D, 512))))
    h.append('extern const s16 btl_sine16[256];')
    hd = lz_decompress(rom, 0xC2CD45)
    hyp = []
    for y in range(32):
        acc = 0
        for x in range(32):
            acc += hd[y * 32 + x]; hyp.append(acc)
    c.append('const u16 btl_hypot[1024] = { %s };' % ', '.join(str(v) for v in hyp))
    h.append('extern const u16 btl_hypot[1024];')
    n_scripts = (0xD4DF3C - 0xD4D000) // 6
    c.append('const u16 btl_attack_script_ptrs[%d] = { %s };' % (n_scripts, ', '.join(
        str(v) for v in struct.unpack('<%dH' % n_scripts, rom.at(0xD1EAD8, n_scripts * 2)))))
    h.append('extern const u16 btl_attack_script_ptrs[%d];' % n_scripts)
    c.append('const u8 btl_attack_gfx_prop[%d][6] = { %s };' % (n_scripts, ', '.join(
        '{ %s }' % ', '.join(str(b) for b in rom.at(0xD4D000 + i * 6, 6)) for i in range(n_scripts))))
    h.append('extern const u8 btl_attack_gfx_prop[%d][6];' % n_scripts)
    F0, F1 = 0x0141, 0xEAD8
    fp = struct.unpack('<%dH' % ((0xD50000 - 0xD4DF3C) // 2), rom.at(0xD4DF3C, 0xD50000 - 0xD4DF3C))
    nfp = fp.index(0xFFFF) + 1
    frames = rom.at(0xD10000 + F0, F1 - F0)
    assert set(fp[nfp:]) == {0xFFFF} and all(F0 <= v < F1 for v in fp[:nfp - 1])
    for k in range(nfp - 1):
        if not fp[k] <= fp[k + 1] < F1: assert 0xFF in frames[fp[k] - F0:fp[k] - F0 + 512:2], k
    for k in range(n_scripts):
        g = rom.at(0xD4D000 + k * 6, 6)
        assert (g[2] | g[3] << 8) + (g[0] & 0x3f) <= nfp - 1 or g[2:4] == b'\xff\xff', (k, g.hex())
    c.append('const u8 btl_bank_d1[0x%X] = {\n%s\n};' % (len(frames), words(list(frames), 32, '%d')))
    h.append('extern const u8 btl_bank_d1[0x%X];' % len(frames))
    c.append('const u16 btl_frame_ptrs[%d] = { %s };' % (nfp, ', '.join(str(v - F0) for v in fp[:nfp - 1]) + ', 65535'))
    h.append('extern const u16 btl_frame_ptrs[%d];' % nfp)
    t3 = struct.unpack('<12288H', rom.at(0xD20000, 0x6000))
    c.append('const u16 btl_tiles3[12288] = {\n%s\n};' % words(list(t3), 32, '%d'))
    h.append('extern const u16 btl_tiles3[12288];')
    pals = rom.at(0xD26000, 240 * 16)
    c.append('const u16 btl_attack_pal[240][8] = { %s };' % ', '.join(
        '{ %s }' % ', '.join('0x%04X' % w for w in [md_color(struct.unpack('<H', pals[i * 16:i * 16 + 2])[0])] + md_pal(
            struct.unpack('<7H', pals[i * 16 + 2:i * 16 + 16]))) for i in range(240)))
    h.append('extern const u16 btl_attack_pal[240][8];')
    c.append('const u16 btl_attack_pal_snes[240][8] = { %s };' % ', '.join(
        '{ %s }' % ', '.join('0x%04X' % struct.unpack('<H', pals[i * 16 + k * 2:i * 16 + k * 2 + 2])[0] for k in range(8)) for i in range(240)))
    h.append('extern const u16 btl_attack_pal_snes[240][8];')
    sys.path.insert(0, os.path.join(HERE, '..', 'map'))
    from snesgfx import decode_4bpp_tile
    sg = lz_decompress(rom, STATUS_GFX)
    blk = []
    for piece in range(10):
        tiles = [0x1000 + (2 * piece + d) * 32 for d in (0, 1, 16, 17)] if piece < 7 else \
                [0x1400 + k * 32 for k in ((10, 11, 26, 27), (6, 7, 22, 23), (8, 9, 24, 25))[piece - 7]]
        for off in tiles:
            px = decode_4bpp_tile(sg[off:off + 32])
            for row in px:
                v = [x & 7 if x else 0 for x in row]
                blk.extend(v[x] * 8 + v[x + 1] for x in range(0, 8, 2))
    c.append('const u8 btl_block_tiles[%d] __attribute__((aligned(2))) = { %s };' % (len(blk), ', '.join(str(b) for b in blk)))
    h.append('extern const u8 btl_block_tiles[%d];' % len(blk))
    bp = rom.at(0xC2B07D, 4 * 16) + reflect_palette(rom)
    c.append('const u16 btl_block_pal[5][8] = { %s };' % ', '.join(
        '{ %s }' % ', '.join('0x%04X' % w for w in [md_color(struct.unpack('<H', bp[i * 16:i * 16 + 2])[0])] + md_pal(
            struct.unpack('<7H', bp[i * 16 + 2:i * 16 + 16]))) for i in range(5)))
    c.append('const u16 btl_block_pal_snes[5][8] = { %s };' % ', '.join(
        '{ %s }' % ', '.join('0x%04X' % struct.unpack('<H', bp[i * 16 + k * 2:i * 16 + k * 2 + 2])[0] for k in range(8)) for i in range(5)))
    h.append('extern const u16 btl_block_pal[5][8];')
    h.append('extern const u16 btl_block_pal_snes[5][8];')
    ep = rom.at(0xC2D499, 5 * 32)
    c.append('const u16 btl_event_pal[5][16] = { %s };' % ', '.join(
        '{ %s }' % ', '.join('0x%04X' % w for w in md_pal16(struct.unpack('<16H', ep[i * 32:i * 32 + 32]))) for i in range(5)))
    h.append('extern const u16 btl_event_pal[5][16];')
    g3 = rom.at(0xD30000, 0x1CA00)

    attack_gfx(c, h, 'btl_gfx3', g3, 3)
    t2 = struct.unpack('<8192H', rom.at(0xD2C000, 0x4000))
    c.append('const u16 btl_tiles2[8192] = {\n%s\n};' % words(list(t2), 32, '%d'))
    h.append('extern const u16 btl_tiles2[8192];')
    g2 = rom.at(0xD87000, 0x6000)
    attack_gfx(c, h, 'btl_gfx2', g2, 2)
    bolt_bake(c, h, rom, t2, g2)
    effect_pal_tables(c, h, rom, t2, g2, t3, g3)
    entries = battle_entries(disasm, 'monster_dlg')
    used = range(len(entries))
    for k in sorted(used):
        c.append('static const u8 mdlg_%d[] = { %s };' % (k, ', '.join('0x%02X' % b for b in pack_codes(encode(entries[k])))))
    c.append('const MonsterDlg monster_dlgs[%d] = { %s };' % (len(used) + 1, ''.join('{ %d, mdlg_%d }, ' % (k, k) for k in sorted(used)) + '{ 0xffff, 0 }'))
    h.append('typedef struct { u16 id; const u8 *text; } MonsterDlg;')
    h.append('extern const MonsterDlg monster_dlgs[];')
    raw = open(os.path.join(disasm, 'assets/gfx/menu_sprite.4bpp'), 'rb').read()
    def px(t, x, y):
        b = raw[t * 32:t * 32 + 32]
        return sum(((b[y * 2 + o] >> (7 - x)) & 1) << p for p, o in enumerate((0, 1, 16, 17)))
    hand = [px((0 if y < 8 else 16) + x // 8, x % 8, y % 8) for y in range(12) for x in range(16)]
    c.append('const u8 menu_hand[12 * 16] = { %s };' % ', '.join(str(v) for v in hand))
    h.append('extern const u8 menu_hand[12 * 16];')
    arrow = [px(t, x, y) for t in (0x12, 0x02) for y in range(8) for x in range(8)]
    c.append('const u8 menu_arrow[2 * 8 * 8] = { %s };' % ', '.join(str(v) for v in arrow))
    h.append('extern const u8 menu_arrow[2 * 8 * 8];')
    icons = [px(t, x, y) for t in (0x07, 0x0f, 0x0c, 0x0d, 0x0e, 0x03, 0x04, 0x13, 0x14) for y in range(8) for x in range(8)]
    c.append('const u8 menu_shop_icons[9 * 8 * 8] = { %s };' % ', '.join(str(v) for v in icons))
    h.append('extern const u8 menu_shop_icons[9 * 8 * 8];')
    sti = [px(0x20 + 2 * k + (x >> 3) + 16 * (y >> 3), x & 7, y & 7) for k in range(7) for y in range(16) for x in range(16)]
    c.append('const u8 menu_status_icons[7 * 16 * 16] = { %s };' % ', '.join(str(v) for v in sti))
    h.append('extern const u8 menu_status_icons[7 * 16 * 16];')
    nm = rom.at(0xECE3C0, 64)
    c.append('const u8 natural_magic_tbl[2][16][2] = { %s };' % ', '.join(
        '{ %s }' % ', '.join('{ 0x%02X, %d }' % (nm[t * 32 + k * 2], nm[t * 32 + k * 2 + 1]) for k in range(16)) for t in range(2)))
    h.append('extern const u8 natural_magic_tbl[2][16][2];')
    gp = rom.at(0xD86E00, 27 * 11)
    c.append('const u8 esper_prop[27][11] = { %s };' % ', '.join(
        '{ %s }' % ', '.join('0x%02X' % b for b in gp[e * 11:e * 11 + 11]) for e in range(27)))
    h.append('extern const u8 esper_prop[27][11];')
    ap = rom.at(0xDFB400, 512)
    c.append('const u8 battle_magic_points[512] = { %s };' % ', '.join(str(b) for b in ap))
    h.append('extern const u8 battle_magic_points[512];')
    go = rom.at(0xD1F9B5, 27)
    c.append('const u8 esper_order[27] = { %s };' % ', '.join(str(b) for b in go))
    h.append('extern const u8 esper_order[27];')
    raw = open(os.path.join(disasm, 'assets/gfx/status.en.4bpp'), 'rb').read()
    num = [px(0xc0 + x // 8, x % 8, y) for y in range(8) for x in range(96)]
    c.append('const u8 dmg_numerals[8 * 96] = { %s };' % ', '.join(str(v) for v in num))
    h.append('extern const u8 dmg_numerals[8 * 96];')
    ROWS = 20
    wbg = set()
    if content.WORLD_SECTORS:
        wmap = open(os.path.join(disasm, 'assets/data/world/world_1_tilemap.bin'), 'rb').read()
        src = open(os.path.join(disasm, 'src/world/tile_prop.asm')).read()
        wprop = [int(v, 16) for v in re.findall(r'\$([0-9a-fA-F]{4})', src[src.index('WorldTileProp:'):])][:256]
        for sx, sy in content.WORLD_SECTORS:
            for y in range(sy * 32, sy * 32 + 32):
                for x in range(sx * 32, sx * 32 + 32):
                    pr = wprop[wmap[y * 256 + x]]
                    if pr & 0x40: wbg.add(pr >> 8 & 7)
    bgs = sorted({fd.props[m].battle_bg for m in MAPS} | {e[1] for e in char_ais.values() if e[1] != 0xFF} | wbg |
                 set(content.BATTLE_BGS))
    entries = []
    bbg_bytes = [0, 0]
    bbg_map_bytes = [0, 0]
    bbg_ntiles = {}
    SWAP_SLACK = 0.5
    SWAP_ALWAYS = {(4, 43)}
    SAME_ART = [(37, 48)]
    bgp_all = rom.at(BATTLE_BG_PROP, 64 * 6)
    swap_key = lambda bg: (bytes(bgp_all[bg * 6:bg * 6 + 3]), bgp_all[bg * 6 + 3])
    shared, joint = {}, {}
    groups = {}
    for bg in bgs: groups.setdefault(swap_key(bg), []).append(bg)
    pool = BgPool()
    got_of = {bg: battle_bg(rom, bg) for bg in bgs}
    swaps = [m for m in groups.values() if len(m) > 1 and all(len(got_of[b]) <= 2 for b in m)]
    flow_of = lambda bg: got_of[bg][2] if len(got_of[bg]) > 2 and bg not in CYCLE_BGS else None
    for bg in bgs:
        if any(bg in m for m in swaps): pool.start(bg, got_of[bg][0], ROWS)
        elif bg not in CYCLE_BGS: pool.start(bg, got_of[bg][0], ROWS, flow=flow_of(bg), backdrop=BBG_BACKDROP.get(bg))
    for members in swaps:
        cells_of = {b: got_of[b][0] for b in members}
        own = [pool.get(b, cells_of[b], ROWS) for b in members]
        tiles, mp, pals = joint_bg(own, ROWS)
        errs = [(bg_error(cells_of[b], (tiles, mp, pals[k]), ROWS), bg_error(cells_of[b], own[k], ROWS))
                for k, b in enumerate(members)]
        ok = tuple(members) in SWAP_ALWAYS or all(e <= o + SWAP_SLACK for e, o in errs)
        for (e, o), b in zip(errs, members):
            vprint('battle bg %d: palette swap group %s, colour error %.2f shared, %.2f own%s' % (
                b, members, e, o, '' if ok else ' (kept apart)'))
        if ok:
            n0 = len(tiles)
            if not NEAR_SKIP & set(members): tiles, mp = near_merge(tiles, mp, pals)
            vprint('battle bg %s: near duplicates %d -> %d tiles' % (members, n0, len(tiles)))
            joint[members[0]] = (tiles, mp)
            for k, b in enumerate(members): shared[b] = (members[0], pals[k])
    alike = {}
    for a, b in SAME_ART:
        if not {a, b} <= set(bgs): continue
        got2 = []
        for bg in (a, b):
            tiles, mp, pal, err, _ = pool.get(bg, got_of[bg][0], ROWS, flow=None, backdrop=BBG_BACKDROP.get(bg))
            got2.append(near_merge(tiles, mp, [pal], None) + (pal, err))
        (ta, ma, pa, ea), (tb, mb, pb, eb) = got2
        if list(pa) != list(pb): continue
        have = {}
        for k, t in enumerate(ta):
            for f in range(4): have.setdefault(tile_flip(t, f), (k, f))
        tiles, to = list(ta), []
        for t in tb:
            if t not in have:
                for f in range(4): have.setdefault(tile_flip(t, f), (len(tiles), f))
                tiles.append(t)
            to.append(have[t])
        vprint('battle bgs %d and %d: %d + %d tiles -> %d shared' % (a, b, len(ta), len(tb), len(tiles)))
        alike[a] = tiles, ma, pa, ea
        alike[b] = tiles, [w & ~0x1fff | to[w & 0x7ff][0] | ((w >> 11 & 3) ^ to[w & 0x7ff][1]) << 11 for w in mb], pb, eb
    for bg in sorted(bgs, key=lambda b: b in shared and shared[b][0] != b):
        if bg in shared and shared[bg][0] != bg:
            p, pal = shared[bg]
            c.append('static const u16 bbg_pal_%d[16] = { %s };' % (bg, ', '.join('0x%04X' % v for v in pal)))
            entries.append('    [%d] = { %d, bbg_tiles_%d, bbg_map_%d, bbg_pal_%d }' % (bg, bbg_ntiles[p], p, p, bg))
            vprint('battle bg %d: the tiles and map of %d, its own palette' % (bg, p))
            continue
        got = got_of[bg]
        cells, snes_pal = got[:2]
        flow = flow_of(bg)
        if bg in CYCLE_BGS:
            tiles, mp, pal, cyc_seq = cycle_bg(cells, got[2], snes_pal, ROWS)
            err = 0
            c.append('const u16 bbg_cycle_seq[%d] = { %s };' % (CYCLE_N, ', '.join('0x%04X' % v for v in cyc_seq)))
            c.append('const u8 bbg_cycle_slot[%d] = { %s };' % (CYCLE_N, ', '.join(str(v) for v in BBG_SLOTS[:CYCLE_N])))
            h.append('#define BBG_CYCLE %d\n'
                     'extern const u16 bbg_cycle_seq[%d];\nextern const u8 bbg_cycle_slot[%d];' % (bg, CYCLE_N, CYCLE_N))
        elif bg in alike: tiles, mp, pal, err = alike[bg]
        elif bg in joint: (tiles, mp), pal, err = joint[bg], shared[bg][1], 0
        else:
            tiles, mp, pal, err, _ = pool.get(bg, cells, ROWS, flow=flow, backdrop=BBG_BACKDROP.get(bg))
            if bg not in NEAR_SKIP:
                n0 = len(tiles)
                tiles, mp = near_merge(tiles, mp, [pal], flow)
                vprint('battle bg %d: near duplicates %d -> %d tiles' % (bg, n0, len(tiles)))
        bbg_ntiles[bg] = len(tiles)
        assert len(tiles) <= BBG_MAX_TILES, (bg, len(tiles))
        if flow:
            src = sorted({c for v in cells.values() for r in v for c in r if c is not None})
            cnt = Counter(c for v in cells.values() for r in v for c in r if c is not None)
            tbl = dict(zip(src, md_pal(src, [cnt[c] for c in src])))
            seq = [tbl[snes_pal[1 + k]] for k in range(4)]
            for k in range(4): pal[FLOW_SLOT + k] = seq[(3 + k) & 3]
            c.append('const u16 bbg_flow_seq[4] = { %s };' % ', '.join('0x%04X' % v for v in seq))
            h.append('#define BBG_FLOW %d               /* %d %d */\n'
                     '#define BBG_FLOW_SLOT %d\nextern const u16 bbg_flow_seq[4];' % (bg, FLOW_SLOT, FLOW_SLOT + 3, FLOW_SLOT))
        data = b''.join(tiles)
        from lz4w import pack
        import aplib
        from area import arr, TILE_BLOCK
        blocks = [aplib.pack(data[j:j + TILE_BLOCK * 32]) for j in range(0, len(data), TILE_BLOCK * 32)]
        assert all(aplib.unpack(b) == data[j * TILE_BLOCK * 32:(j + 1) * TILE_BLOCK * 32] for j, b in enumerate(blocks))
        for k, b in enumerate(blocks): c.append(arr('u8', 'bbg_tb%d_%d' % (bg, k), list(b), 32, '0x%02X'))
        c.append('static const u8 *const bbg_tiles_%d[%d] = { %s };' % (bg, len(blocks), ', '.join('bbg_tb%d_%d' % (bg, k) for k in range(len(blocks)))))
        import aplib
        raw_map = b''.join(struct.pack('>H', w) for w in mp)
        pm = aplib.pack(raw_map)
        assert aplib.unpack(pm) == raw_map
        bbg_map_bytes[0] += len(pack(raw_map)); bbg_map_bytes[1] += len(pm)
        c.append(arr('u8', 'bbg_map_%d' % bg, list(pm), 32, '0x%02X'))
        bbg_bytes[0] += len(data) + 2 * len(mp); bbg_bytes[1] += sum(map(len, blocks)) + len(pm)
        c.append('static const u16 bbg_pal_%d[16] = { %s };' % (bg, ', '.join('0x%04X' % v for v in pal)))
        entries.append('    [%d] = { %d, bbg_tiles_%d, bbg_map_%d, bbg_pal_%d }' % (bg, len(tiles), bg, bg, bg))
        vprint('battle bg %d: %d tiles, colour error %d' % (bg, len(tiles), err))
        if preview:
            from PIL import Image
            img = Image.new('RGB', (256, 256))
            for (tx, ty), cols in cells.items():
                for y in range(8):
                    for x in range(8):
                        v = cols[y][x]
                        img.putpixel((tx * 8 + x, ty * 8 + y), snes_color(v) if v is not None else (0, 0, 0))
            img.save(os.path.join(preview, 'bbg_%d.png' % bg))
    c.append('const BattleBG battle_bgs[64] = {\n%s\n};' % ',\n'.join(entries))
    vprint('battle bgs: %d -> %d bytes (tiles and maps aPLib; the maps %d bytes, %d as LZ4W)' % (tuple(bbg_bytes) + tuple(bbg_map_bytes[::-1])))
    h.append('#define BATTLE_BG_ROWS %d\nextern const BattleBG battle_bgs[64];' % ROWS)
    for name, addr, n in (('char_prop_tbl', CHAR_PROP, 64 * 22), ('item_prop', ITEM_PROP, 256 * 30),
                          ('level_up_hp', LEVEL_UP_HP, 98), ('level_up_mp', LEVEL_UP_MP, 98)):
        data = rom.at(addr, n)
        c.append('const u8 %s[%d] = {\n%s\n};' % (name, n, words(list(data), 22 if name == 'char_prop_tbl' else 30 if name == 'item_prop' else 16, '%d')))
        h.append('extern const u8 %s[%d];' % (name, n))
    p3 = sorted(content.ITEM_PROTECT3.items()) or [(0xff, 0)]
    c.append('const u8 item_protect3[%d][2] = { %s };' % (len(p3), ', '.join('{ 0x%02X, 0x%02X }' % kv for kv in p3)))
    h.append('#define ITEM_PROTECT3_N %d\nextern const u8 item_protect3[%d][2];'
             '' % (len(p3), len(p3)))
    shops = rom.at(SHOP_PROP, 128 * 9)
    c.append('const u8 shop_prop[128 * 9] = {\n%s\n};' % words(list(shops), 9, '0x%02X'))
    h.append('extern const u8 shop_prop[128 * 9];')
    exp = struct.unpack('<98H', rom.at(LEVEL_UP_EXP, 196))
    c.append('const u16 level_up_exp[98] = {\n%s\n};' % words(list(exp), 10, '%d'))
    h.append('extern const u16 level_up_exp[98];')
    names = bytearray(rom.at(0xC478C0, 64 * 6))
    for i in range(1, len(names)):
        if i % 6 and 0x80 <= names[i] <= 0x99 and 0x80 <= names[i - 1] <= 0xb3:
            names[i] += 0x1a
    c.append('const u8 char_name_tbl[%d] = {\n%s\n};' % (64 * 6, words([menu_to_dlg(x) for x in names], 12, '0x%02X')))
    h.append('extern const u8 char_name_tbl[64 * 6];')
    names = rom.at(ITEM_NAME, 256 * 13)
    names = bytearray(names)
    from textpack_sources import ITEM_RENAMES
    menu_code = lambda ch: 0x80 + ord(ch) - 65 if 'A' <= ch <= 'Z' else 0x9a + ord(ch) - 97 if 'a' <= ch <= 'z' else 0xc4 if ch == '-' else 0xfe
    was = bytes(names)
    for old, new in ITEM_RENAMES.items():
        o, n = [bytes(map(menu_code, w)).ljust(12, b'\xff') for w in (old, new)]
        hits = [i for i in range(256) if was[i * 13 + 1:i * 13 + 13] == o]
        assert len(hits) == 1 and len(new) <= 12, (old, hits)
        names[hits[0] * 13 + 1:hits[0] * 13 + 13] = n
    c.append('const u8 item_name_tbl[%d] = {\n%s\n};' % (256 * 12, words([menu_to_dlg(names[i * 13 + 1 + k]) for i in range(256) for k in range(12)], 12, '0x%02X')))
    h.append('extern const u8 item_name_tbl[256 * 12];')
    icons = [names[i * 13] - 0x60 if 0xd8 <= names[i * 13] <= 0xe7 else 0 for i in range(256)]
    icons = [0xcb if v == 0x7f else v for v in icons]
    c.append('const u8 item_icon_tbl[256] = {' + chr(10) + words(icons, 16, '0x%02X') + chr(10) + '};')
    h.append('extern const u8 item_icon_tbl[256];')
    h.append('#define ITEM_ICON_SPECIAL 0xCB')
    h.append('\n#endif')
    open(os.path.join(out, 'battle_data.h'), 'w').write('\n'.join(h) + '\n')
    c = [page7(s) for s in c]
    text, saved = dedupe('\n'.join(c) + '\n')
    vprint('battle_data.c: %d bytes of identical arrays shared' % saved)
    open(os.path.join(out, 'battle_data.c'), 'w').write(text)
    vprint('%d formations, %d monsters, %d monster graphics, %d battle bgs' % (len(forms), len(defs), len(gfx_keys), len(bgs)))
if __name__ == '__main__':
    main()
