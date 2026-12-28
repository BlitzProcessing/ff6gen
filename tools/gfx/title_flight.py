import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, sys, functools, struct
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..'))
import title_engine
from aplib import c_tile_blocks, pack, unpack
from cdedupe import to_page
SPLASH_FRAME = 300
FLIGHT0, FLIGHT1 = 470, 1630
CLEAN_FROM = 620
LOGO0, LOGO1 = 1630, 1790
ATTRACT_END = 4850
TITLE0 = 1800
LIT_FRAME = 1031
TOP_FRAME = 560
LIT_PALS = (2, 3, 6)
SCAN_END = 4369
TOWN_ROW0, TOWN_ROWS = 64, 30
NAVY = 0x1063
BLANK_FROM = 172
BANK_RAMP = {(32, 24, 41): ((1, 1, 1), (1, 1, 2)), (32, 32, 49): ((1, 1, 2), (1, 1, 2)), (41, 32, 57): ((1, 1, 2), (2, 1, 2)),
             (41, 41, 57): ((1, 1, 2), (2, 2, 2)), (49, 49, 57): ((2, 2, 2), (2, 2, 2))}
import colorconv as cc
_md = {}
def md(c):
    k = tuple(int(v) for v in c)
    if k not in _md: _md[k] = tuple(cc.nearest(k))
    return _md[k]
def _lab(c): return cc.cielab(np.asarray(c, float)) * 100
def _lab94(a, b):
    c1, c2 = np.hypot(a[..., 1], a[..., 2]), np.hypot(b[..., 1], b[..., 2])
    c = cc.chroma_ref(c1, c2)
    dh2 = np.maximum(((a[..., 1:] - b[..., 1:]) ** 2).sum(-1) - (c1 - c2) ** 2, 0)
    return (a[..., 0] - b[..., 0]) ** 2 + ((c1 - c2) / (1 + 0.045 * c)) ** 2 + dh2 / (1 + 0.015 * c) ** 2
_shade, _mix = {}, []
def lit_shade(c, bg):
    c = tuple(int(v) for v in c)
    if c in BANK_RAMP: return BANK_RAMP[c]
    if sum(c) <= 82: return bg, bg
    if c not in _shade:
        if not _mix:
            lum = [_lab([cc.DAC[v] for v in g]) for g in cc.GEN]
            for i, a in enumerate(cc.GEN):
                for j in range(i, len(cc.GEN)):
                    b = cc.GEN[j]
                    if a != b and (max(abs(p - q) for p, q in zip(a, b)) > 1 or abs(lum[i][0] - lum[j][0]) > 14): continue
                    l = (cc._lin(np.array([cc.DAC[v] for v in a], float)) + cc._lin(np.array([cc.DAC[v] for v in b], float))) / 2
                    _mix.append((a, b, np.where(l > 0.0031308, 1.055 * l ** (1 / 2.4) - 0.055, 12.92 * l) * 255))
            _mix[:] = [(m[0], m[1], _lab(m[2])) for m in _mix]
        t, sky = _lab(c), _lab((24, 24, 32))
        t = t + (_lab([cc.DAC[v] for v in bg]) - sky) * max(0, 1 - (t[0] - sky[0]) / 25)
        e = _lab94(t, np.array([m[2] for m in _mix])) + np.array([0 if m[0] == m[1] else 3 for m in _mix])
        a, b = _mix[int(e.argmin())][:2]
        _shade[c] = (a, b) if sum(a) <= sum(b) else (b, a)
    return _shade[c]
def md_word(c):
    r, g, b = c
    return b << 9 | g << 5 | r << 1
def snes_to_rgb(w):
    return tuple(((w >> s) & 31) * 255 // 31 for s in (0, 5, 10))
def tiles_of(ind, w, h, pal_base=0):
    tiles, tmap, seen = [], [], {}
    for ty in range(h // 8):
        for tx in range(w // 8):
            t = bytes(ind[(ty * 8 + y) * w + tx * 8 + x] for y in range(8) for x in range(8))
            if t not in seen:
                seen[t] = len(tiles); tiles.append(t)
            tmap.append(seen[t])
    return tiles, tmap
def tile_words(t):
    out = []
    for y in range(8):
        v = 0
        for x in range(8): v = v << 4 | t[y * 8 + x]
        out.append(v)
    return out
def palette_of(pixels, bg, n=16):
    cnt = {}
    for c in pixels: cnt[c] = cnt.get(c, 0) + 1
    cols = sorted((c for c in cnt if c != bg), key=lambda c: -cnt[c])
    if len(cols) > n - 1:
        vprint('  %d colours, keeping %d' % (len(cols), n - 1))
    pal = [bg] + cols[:n - 1]
    lut = {}
    def idx(c):
        if c not in lut:
            lut[c] = pal.index(c) if c in pal else min(range(len(pal)), key=lambda i: sum((a - b) ** 2 for a, b in zip(c, pal[i])))
        return lut[c]
    return pal, idx
def main():
    disasm, out = sys.argv[1], sys.argv[2]
    emu = title_engine.TitleEngine(disasm)
    def vram():
        return bytes(emu.vram)
    frames = {}
    splash = None
    bank = {}
    faded = {}
    sprites, obj_vram = {}, None
    logo = {}
    lit_pals = []
    bg1_vram = town_vram = top_vram = None
    for f in range(ATTRACT_END + 1):
        emu.run()
        if f == SPLASH_FRAME:
            splash = np.asarray(emu.image().convert('RGB')).copy()
        if f < FLIGHT0:
            continue
        r = emu.ram(swap=False)
        oam = r[0x300:0x520]
        on = []
        for i in range(128):
            hi = oam[0x200 + i // 4] >> (2 * (i % 4)) & 3
            x = oam[i * 4] | (hi & 1) << 8
            if x >= 256: x -= 512
            y = oam[i * 4 + 1]
            if y >= 0xe0 and y < 0xf0: continue
            if y >= 224: y -= 256
            big = hi >> 1 & 1
            on.append((x, y, oam[i * 4 + 2] | (oam[i * 4 + 3] & 1) << 8, oam[i * 4 + 3], big))
        on = [e for e in on if e[3] >> 1 & 7 == 2]
        if on:
            sprites[f] = (on, bytes(r[0x3100:0x3200]))
            obj_vram = vram() if obj_vram is None or f % 50 == 0 else obj_vram
        lit_pals.append(bytes(r[0x3000:0x3100]))
        if f == SCAN_END:
            town_vram = vram()
            town_cg = r[0x3000:0x3200]
        if f > LOGO1:
            continue
        if f <= FLIGHT1:
            if f == LIT_FRAME: bg1_vram = vram()
            if f == TOP_FRAME: top_vram = vram()
            img = np.asarray(emu.image().convert('RGB'))
            v = r[0x27] | r[0x28] << 8
            clean = not on and img.max() <= 60
            for y in range(224):
                row = v + y + 1
                if f < CLEAN_FROM:
                    faded[row] = img[y].copy()
                elif clean and row not in bank:
                    bank[row] = img[y].copy()
        else:
            if f >= LOGO0:
                logo[f] = np.asarray(emu.image(sprites=False).convert('RGB')).copy()
    rows = max(bank) + 1
    missing = [r for r in range(rows) if r not in bank]
    cmap = {}
    for r in faded:
        if r in bank:
            for a, b in zip(map(tuple, faded[r]), map(tuple, bank[r])):
                cmap.setdefault(a, {}).setdefault(b, 0)
                cmap[a][b] += 1
    for r in missing:
        if r in faded:
            bank[r] = np.array([max(cmap[tuple(q)], key=cmap[tuple(q)].get) if tuple(q) in cmap else q for q in faded[r]])
    rows = 512
    img = np.zeros((rows, 256, 3), dtype=np.uint8)
    last_row = max(bank)
    for r in range(rows):
        if r in bank: img[r] = bank[r]
        elif r > last_row: img[r] = bank[last_row][0]
    bg = md(img[rows - 1][0])
    shades = {tuple(int(v) for v in c) for c in np.unique(img.reshape(-1, 3), axis=0)}
    sky = tuple(int(v) for v in img[rows - 1][0])
    assert set(BANK_RAMP) == {c for c in shades if sum(c) > sum(sky)}, sorted(shades)
    px = [BANK_RAMP.get(tuple(int(v) for v in c), (bg, bg))[(i + i // 256) & 1] for i, c in enumerate(img.reshape(-1, 3))]
    pal, idx = palette_of(px, bg)
    btiles, bmap = tiles_of([idx(c) for c in px], 256, rows)
    bank_tiles, bank_map = btiles, bmap
    vprint('cloud bank: %d tiles, %d colours (%d rows from the fade-in)' % (len(btiles), len(pal), len(missing)))
    def planar(vr, base_word, n):
        b = (base_word + n * 16) * 2
        t = []
        for y in range(8):
            p0, p1, p2, p3 = vr[b + y * 2], vr[b + y * 2 + 1], vr[b + 16 + y * 2], vr[b + 17 + y * 2]
            for x in range(8):
                k = 7 - x
                t.append((p0 >> k & 1) | (p1 >> k & 1) << 1 | (p2 >> k & 1) << 2 | (p3 >> k & 1) << 3)
        return bytes(t)
    lit_tiles, seen, lit_map = [bytes(64)], {bytes(64): 0}, []
    def map_word(vr, ty, tx):
        a = ((ty // 32) * 2 * 0x400 + (ty % 32) * 32 + tx) * 2
        return vr[a] | vr[a + 1] << 8
    def lit_entry(vr, w):
        bp = w >> 10 & 7
        if bp not in LIT_PALS: return 0
        t = planar(vr, 0x3000, w & 0x3ff)
        if not any(t): return 0
        if t not in seen: seen[t] = len(lit_tiles); lit_tiles.append(t)
        return seen[t] | (w >> 14 & 1) << 11 | (w >> 15 & 1) << 12 | (1 + LIT_PALS.index(bp)) << 13
    for ty in range(rows // 8):
        for tx in range(32):
            lit_map.append(lit_entry(bg1_vram, map_word(top_vram if ty < 36 else bg1_vram, ty, tx)))
    for ty in range(36, 64):
        assert all(map_word(bg1_vram, ty, tx) == map_word(town_vram, ty, tx) for tx in range(32)), ty
    town_tiles, tseen, town_map, town_lit = [bytes(64)], {bytes(64): 0}, [], []
    for ty in range(36, TOWN_ROW0 + TOWN_ROWS):
        for tx in range(32):
            w = map_word(town_vram, ty % 64, tx)
            bp = w >> 10 & 7
            if ty >= TOWN_ROW0: town_lit.append(lit_entry(town_vram, w))
            t = planar(town_vram, 0x3000, w & 0x3ff)
            if bp == 7:
                assert ty >= TOWN_ROW0
                if t not in tseen: tseen[t] = len(town_tiles); town_tiles.append(t)
                town_map.append(tseen[t] | (w >> 14 & 1) << 11 | (w >> 15 & 1) << 12)
                continue
            if ty >= TOWN_ROW0: town_map.append(0)
            if bp not in LIT_PALS:
                cols = {town_cg[bp * 32 + v * 2] | town_cg[bp * 32 + v * 2 + 1] << 8 for v in t if v}
                assert cols <= {NAVY}, (ty, tx, bp, cols)
    def town_pal(name):
        a = emu.L[name]
        return [md_word(md(snes_to_rgb(emu.m[a + i * 2] | emu.m[a + i * 2 + 1] << 8))) for i in range(16)]
    steps = ((3, 3, 4), (3, 3, 4), (2, 2, 3), (2, 2, 2), (2, 2, 3), (2, 2, 2), (1, 2, 2), (1, 2, 2), (1, 1, 2), (1, 1, 2))
    town_pals = [md_word(steps[i % 16 - 5]) if 5 <= i % 16 <= 14 else w for i, w in enumerate(town_pal('TownPal1') + town_pal('TownPal2'))]
    vprint('town: %d tiles' % len(town_tiles))
    def snes_col(pb, p, i): return pb[p * 32 + i * 2] | pb[p * 32 + i * 2 + 1] << 8
    states = [[tuple(snes_col(pb, p, i) for i in range(16)) for p in LIT_PALS] for pb in lit_pals]
    usual = []
    for k in range(3):
        cnt = {}
        for st in states[150:]: cnt[st[k]] = cnt.get(st[k], 0) + 1
        usual.append(max(cnt, key=cnt.get))
    lit_keys, last = [], [None] * 3
    lit_sets, set_ix = [], {}
    for i, st in enumerate(states):
        for k in range(3):
            lum = lambda cs: sum(sum(snes_to_rgb(w)) for w in cs)
            lit = st[k] != usual[k] and lum(st[k]) > lum(usual[k])
            g = [md_word(c) for w in st[k] for c in lit_shade(snes_to_rgb(w), bg)] if lit else [0] * 32
            if (lit, g) != last[k]:
                if lit and tuple(g) not in set_ix: set_ix[tuple(g)] = len(lit_sets); lit_sets.append(g)
                lit_keys += [FLIGHT0 + i, k + 1 | lit << 2 | (set_ix[tuple(g)] if lit else 0) << 3]
                last[k] = (lit, g)
    takes, remap_sets = {k: set() for k in (1, 2, 3)}, {}
    for v in lit_keys[1::2]:
        if v >> 2 & 1: takes[v & 3].add(v >> 3)
    old_px = {k: set() for k in (1, 2, 3)}
    for w in lit_map + town_lit:
        if w: old_px[w >> 13] |= set(lit_tiles[w & 0x7ff]) - {0}
    same, new_sets, new_ix = {}, [], {}
    for k in (1, 2, 3):
        cls = {}
        same[k] = [0] * 32
        for v in sorted(old_px[k]):
            for q in (0, 1): same[k][v * 2 + q] = cls.setdefault(tuple(lit_sets[s][v * 2 + q] for s in sorted(takes[k])), len(cls) + 1)
        n0, cols = len(cls), list(cls)
        use = {}
        for w in lit_map + town_lit:
            if w >> 13 == k:
                for i, v in enumerate(lit_tiles[w & 0x7ff]):
                    if v: c = same[k][v * 2 + (i + i // 8 & 1)]; use[c] = use.get(c, 0) + 1
        ss = sorted(takes[k])
        often = np.array([sum(1 for v in lit_keys[1::2] if v & 7 == (k | 4) and v >> 3 == s) for s in ss], float)
        lab = np.array([[_lab([cc.DAC[g >> b & 7] for b in (1, 5, 9)]) for g in c] for c in cols])
        live = {i + 1: i + 1 for i in range(n0)}
        while len(set(live.values())) > 15:
            ls = sorted(set(live.values()))
            cost = lambda a, b: (_lab94(lab[a - 1], lab[b - 1]) * often).sum() * min(use.get(a, 1), use.get(b, 1))
            a, b = min(((a, b) for a in ls for b in ls if a < b), key=lambda p: cost(*p))
            if use.get(a, 1) < use.get(b, 1): a, b = b, a
            use[a] = use.get(a, 0) + use.get(b, 0)
            live = {i: a if j == b else j for i, j in live.items()}
        num = {c: i + 1 for i, c in enumerate(sorted(set(live.values())))}
        same[k] = [num[live[c]] if c else 0 for c in same[k]]
        cls = [cols[c - 1] for c in sorted(num)]
        vprint('lightning palette %d: %d colours of %d' % (k, len(cls), n0))
        for n, s in enumerate(sorted(takes[k])):
            g = tuple([md_word(bg)] + [c[n] for c in cls] + [md_word(bg)] * (15 - len(cls)))
            if g not in new_ix: new_ix[g] = len(new_sets); new_sets.append(list(g))
            for i in range(1, len(lit_keys), 2):
                if lit_keys[i] & 7 == (k | 4) and lit_keys[i] >> 3 == s: remap_sets[i] = new_ix[g]
    for i, s in remap_sets.items(): lit_keys[i] = lit_keys[i] & 7 | s << 3
    lit_sets = new_sets
    def flipped(t, fl):
        return bytes(t[(7 - y if fl & 0x1000 else y) * 8 + (7 - x if fl & 0x800 else x)] for y in range(8) for x in range(8))
    old, lit_tiles, ids = lit_tiles, [bytes(64)], {bytes(64): (0, 0)}
    def relit(w):
        if not w: return 0
        t = flipped(old[w & 0x7ff], w)
        t = bytes(same[w >> 13][v * 2 + (i + i // 8 & 1)] for i, v in enumerate(t))
        if t not in ids:
            for fl in (0, 0x800, 0x1000, 0x1800): ids.setdefault(flipped(t, fl), (len(lit_tiles), fl))
            lit_tiles.append(t)
        ti, fl = ids[t]
        return (w & 0xe000) | fl | ti
    lit_map, town_lit = [relit(w) for w in lit_map], [relit(w) for w in town_lit]
    vprint('lightning: %d tiles, %d palette changes, %d palettes' % (len(lit_tiles), len(lit_keys) // 2, len(lit_sets)))
    sp = splash.copy()
    sp[BLANK_FROM:] = sp[0][0]
    spx = [md(c) for c in sp.reshape(-1, 3)]
    spal, sidx = palette_of(spx, md(sp[0][0]))
    stiles, smap = tiles_of([sidx(c) for c in spx], 256, 224)
    vprint('splash: %d tiles' % len(stiles))
    obj_tiles, obj_index, obj_pal_ids = [], {}, set()
    def snes_tile(n):
        base = (0x6000 + n * 16) * 2
        t = []
        for y in range(8):
            p0, p1 = obj_vram[base + y * 2], obj_vram[base + y * 2 + 1]
            p2, p3 = obj_vram[base + 16 + y * 2], obj_vram[base + 17 + y * 2]
            for x in range(8):
                b = 7 - x
                t.append((p0 >> b & 1) | (p1 >> b & 1) << 1 | (p2 >> b & 1) << 2 | (p3 >> b & 1) << 3)
        return bytes(t)
    events = []
    last = None
    for f in range(FLIGHT0, ATTRACT_END + 1):
        if f not in sprites:
            if last and f + 1 not in sprites and f - 1 not in sprites:
                events.append((f, [], None)); last = None
            continue
        on, palbuf = sprites[f]
        ents = []
        for x, y, n, attr, big in on:
            size = 4 if big else 2
            key = (n, size)
            if key not in obj_index:
                obj_index[key] = len(obj_tiles)
                for cx in range(size):
                    for cy in range(size):
                        obj_tiles.append(snes_tile((n & 0x100) | ((n + cy * 16 + cx) & 0xff)))
            ents.append((x, y + 1, obj_index[key], size, attr))
            obj_pal_ids.add(attr >> 1 & 7)
        if ents != last: events.append((f, ents, palbuf))
        last = ents
    assert len(obj_pal_ids) == 1, obj_pal_ids
    sp_pal = obj_pal_ids.pop()
    pb = sprites[min(sprites)][1]
    assert sp_pal == 2, sp_pal
    bolt = [md(snes_to_rgb(pb[sp_pal * 32 + k * 2] | pb[sp_pal * 32 + k * 2 + 1] << 8)) for k in range(16)]
    used = sorted({v for t in obj_tiles for v in t} - {0})
    assert len(pal) + len(used) <= 16, (len(pal), len(used))
    remap = {0: 0}
    for v in used:
        if sum(bolt[v]) <= 2: remap[v] = 0; continue
        remap[v] = len(pal)
        pal.append(bolt[v])
    obj_tiles = [bytes(remap[v] for v in t) for t in obj_tiles]
    vprint('lit clouds: %d frames with sprites, %d tiles, palette %d' % (len(events), len(obj_tiles), sp_pal))
    full = logo[LOGO1]
    lum = full.astype(int).sum(2)
    ys = np.where(lum.max(1) > 120)[0]
    xs = np.where(lum.max(0) > 120)[0]
    lx0, lx1 = xs.min() // 8 * 8, (xs.max() + 8) // 8 * 8
    heights, steps = {}, []
    ly0, ly1 = ys.min(), ys.max() + 1
    for f in sorted(logo):
        a = logo[f]
        l = a.astype(int).sum(2)[:, lx0:lx1]
        l[:ly0] = 0
        l[ly1:] = 0
        rws = np.where(l.max(1) > 120)[0]
        if len(rws) == 0: continue
        y0, y1 = rws.min(), rws.max() + 1
        h = y1 - y0
        if h not in heights:
            heights[h] = (y0, a[y0:y1, lx0:lx1].copy())
        steps.append((f, h))
    H = max(heights)
    bottom = heights[H][0] + H
    assert all(heights[h][0] + h == bottom for h in heights), 'the logo should grow from a fixed bottom line'
    per_frame = dict(steps)
    lheights = [per_frame.get(f, 0) for f in range(LOGO0, LOGO1 + 1)]
    vprint('logo: %d px tall (bottom line %d), x %d-%d' % (H, bottom, lx0, lx1))
    def arr(name, typ, vals, per=16, fmt='%d'):
        return 'const %s %s[%d] = {\n%s\n};\n' % (typ, name, len(vals), ',\n'.join(
            ','.join(fmt % v for v in vals[i:i + per]) for i in range(0, len(vals), per)))
    c = ['\n#include "title_flight.h"\n']
    def lz_tiles(name, tiles):
        return c_tile_blocks(name, struct.pack('>%dI' % (len(tiles) * 8), *[w for t in tiles for w in tile_words(t)]))[0]
    c.append(arr('splash_pal', 'u16', [md_word(x) for x in spal] + [0] * (16 - len(spal)), fmt='0x%03x'))
    c.append(lz_tiles('splash_tiles', stiles))
    ram = []
    def to_ram(name, vals): ram.append((name, vals))
    to_ram('splash_map', smap)
    c.append(arr('bank_pal', 'u16', [md_word(x) for x in pal] + [0] * (16 - len(pal)), fmt='0x%03x'))
    c.append(lz_tiles('bank_tiles', bank_tiles))
    to_ram('bank_map', bank_map)
    c.append(lz_tiles('cloud_tiles', obj_tiles))
    ev = []
    for f, ents, palbuf in events:
        ev += [f, len(ents)]
        for x, y, img_i, size, attr in ents:
            ev += [x & 0xffff, y & 0xffff, img_i, size | (attr & 0xc0) << 2]
    to_ram('cloud_events', ev + [0xffff])
    vprint('lit cloud events: %d (%d from the title, frame %d on)' % (len(events), sum(f >= TITLE0 for f, _, _ in events), TITLE0))
    c.append(lz_tiles('lit_tiles', lit_tiles))
    to_ram('lit_map', lit_map)
    c.append(arr('lit_rows', 'u8', [functools.reduce(lambda a, v: a | (1 << (v >> 13) if v else 0), lit_map[r * 32:r * 32 + 32], 0) for r in range(len(lit_map) // 32)], 16))
    to_ram('pal_keys', [v - (lit_keys[i - 2] if i else 0) if i % 2 == 0 else v for i, v in enumerate(lit_keys)] + [0xffff])
    c.append(arr('lit_sets', 'u16', [v for g in lit_sets for v in g], fmt='0x%03x'))
    c.append(lz_tiles('town_tiles', town_tiles))
    c.append(arr('town_map', 'u16', town_map, 32))
    c.append(arr('town_lit', 'u16', town_lit, 32))
    c.append(arr('town_pal', 'u16', town_pals, fmt='0x%03x'))
    c.append(arr('logo_heights', 'u8', lheights, 32))
    raw = b''.join(struct.pack('>%dH' % len(v), *v) for _, v in ram)
    blob = pack(raw)
    assert unpack(blob) == raw and len(raw) <= 3 * 8192 + 2048
    c.append('const u8 intro_lz[%d] __attribute__((aligned(2))) = {\n%s\n};\n' % (len(blob), ',\n'.join(
        ','.join('0x%02X' % v for v in blob[i:i + 32]) for i in range(0, len(blob), 32))))
    vprint('intro maps and tables: %d -> %d bytes aPLib' % (len(raw), len(blob)))
    open(os.path.join(out, 'title_flight.c'), 'w').write(to_page(''.join(c), 11))
    h = ['#pragma once\n#include <genesis.h>\n#include "mem.h"\n\n',
         '#define SPLASH_NTILES %d\n' % len(stiles), '#define BANK_NTILES %d\n#define BANK_ROWS %d\n' % (len(bank_tiles), rows // 8),
         '#define CLOUD_NTILES %d\n#define LIT_NTILES %d\n' % (len(obj_tiles), len(lit_tiles)), '#define LOGO_H %d\n#define LOGO_BOTTOM %d\n#define LOGO_FRAME0 %d\n#define LOGO_FRAMES %d\n' % (H, bottom, LOGO0 - FLIGHT0, len(lheights)),
         'extern const u16 splash_pal[16], bank_pal[16];\nextern const u8 lit_rows[];\n',
         '#define TOWN_NTILES %d\n#define TOWN_ROW0 %d\n#define TOWN_ROWS %d\n' % (len(town_tiles), TOWN_ROW0, TOWN_ROWS),
         'extern const u16 lit_sets[];\n'
         'extern const u16 town_map[], town_lit[];\n'
         'extern const u16 town_pal[32];\nextern const u8 *const town_tiles[];\n',
         '\n'
         'extern const u8 intro_lz[];\n#define INTRO_RAM_SIZE %d\n' % len(raw),
         ''.join('#define %s ((const u16 *)((const u8 *)&mode_ram + %d))\n' % (n, sum(len(v) * 2 for _, v in ram[:i])) for i, (n, _) in enumerate(ram)),
         'extern const u8 *const splash_tiles[], *const bank_tiles[], *const cloud_tiles[], *const lit_tiles[];\n',
         'extern const u8 logo_heights[];\n']
    open(os.path.join(out, 'title_flight.h'), 'w').write(''.join(h))
if __name__ == '__main__':
    main()
