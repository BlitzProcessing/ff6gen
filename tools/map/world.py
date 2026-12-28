import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, re, sys
from collections import Counter
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..'))
from cdedupe import dedupe, to_page
sys.path.insert(0, os.path.join(HERE, '..', 'gfx'))
from convert import reduce_colors, cdist
from snesgfx import bgr555_to_rgb, rgb_to_md, pack_md_tile
from entrances import _load
import content
MOD_WEIGHT = 15
DARK_L = .095
WATER = (0x44, 0x45, 0x54, 0x55)
FALL = (0x67, 0x6B, 0x77)
FALL_COL = (0x6D, 0x6E, 0x6F)
def words(vals, per, fmt):
    return ',\n'.join('    ' + ', '.join(fmt % v for v in vals[i:i + per]) for i in range(0, len(vals), per))
CHROMA = 3
LM_RARE = 20
def ui_cols():
    src = open(os.path.join(HERE, '..', '..', 'gamerom', 'src', 'ui_gfx.h')).read()
    v = {k: int(x, 16) for k, x in re.findall(r'#define UI_COL_(\w+) 0x([0-9A-Fa-f]+)', src)}
    return {1: v['BLACK'], 2: v['WHITE'], 8: v['EXTRA'], 9: v['GREY'], 10: v['BLUE']}

def landmarks(disasm, rom_path, tmap, meta, mods, mod_tiles, refs, use, pals, index, tiles, words_meta, src_px):
    muse = Counter(tmap)
    ents = _load(disasm, 'short_entrance', 6)[0]
    rom = open(rom_path, 'rb').read()
    rom = rom[len(rom) & 0x3ff:]
    a, b = (rom[0x40000 + k] | rom[0x40001 + k] << 8 for k in (0, 2))
    pts = [(e[0], e[1]) for e in ents] + [(rom[0x40000 + i], rom[0x40001 + i]) for i in range(a, b, 5)]
    cell = {}
    for sw, x, y, w, h, at in mods:
        for dy in range(h):
            for dx in range(w):
                cell[(x + dx) & 255, (y + dy) & 255] = mod_tiles[at + dy * w + dx]
                pts.append(((x + dx) & 255, (y + dy) & 255))
    def at_(x, y): return cell.get((x & 255, y & 255), tmap[(y & 255) * 256 + (x & 255)])
    rare = lambda m: muse[m] <= LM_RARE
    lmcells = set()
    for x, y in pts:
        for dy in range(-2, 2):
            for dx in range(-2, 3):
                cx, cy = (x + dx) & 255, (y + dy) & 255
                if rare(at_(cx, cy)): lmcells.add((cx, cy))
    par = {}
    def find(m):
        while par.setdefault(m, m) != m: m = par[m]
        return m
    for (x, y) in lmcells:
        for nx, ny in ((x + 1, y), (x, y + 1)):
            if ((nx & 255), (ny & 255)) in lmcells:
                ra, rb = find(at_(x, y)), find(at_(nx, ny))
                if ra != rb: par[ra] = rb
    groups = {}
    for (x, y) in lmcells:
        groups.setdefault(find(at_(x, y)), set()).add(at_(x, y))
    import numpy as np
    from march import lab
    from colorconv import DAC
    md_lab = {}
    def mlab(c):
        if c not in md_lab: md_lab[c] = lab([DAC[(c >> 1) & 7], DAC[(c >> 5) & 7], DAC[(c >> 9) & 7]])
        return md_lab[c]
    s_lab = {}
    def slab(w):
        if w not in s_lab:
            s_lab[w] = mlab(terr_col[w]) if w in terr_col else lab([(w >> sh & 31) * 255 // 31 for sh in (0, 5, 10)])
        return s_lab[w]
    lm_ts = {t for m in range(256) if rare(m) for t in meta[m]}
    terr_col = {}
    for t in refs:
        if t in lm_ts: continue
        for rs, rm in zip(src_px(t), refs[t]):
            for sw, mc in zip(rs, rm):
                if mc is not None and sw not in terr_col:
                    terr_col[sw] = min((q for p in pals for q in p), key=lambda q: cdist(mc, q))
    every = [b << 9 | g << 5 | r << 1 for r in range(8) for g in range(8) for b in range(8)]
    every_lab = np.array([mlab(c) for c in every])
    fixed = ui_cols()
    def d2(a, b):
        c = max(0.0, float(np.hypot(b[1], b[2]) - np.hypot(a[1], a[2])))
        return float(((a - b) ** 2).sum()) + CHROMA * c * c
    kind_of, lm_words, lm_cols, sites = [0] * 256, list(words_meta), [], []
    n_lm_tiles = 0
    before = after = 0.0
    lm_index = {}
    for root, ms in sorted(groups.items()):
        ts = sorted({t for m in ms for t in meta[m]})
        w = {t: max(1, use[t]) for t in ts}
        px = {}
        for t in ts:
            cnt = Counter()
            for rs, rm in zip(src_px(t), refs[t]):
                for sw, mc in zip(rs, rm):
                    if mc is not None: cnt[sw, mc] += 1
            px[t] = cnt
        def terr_err(t):
            best = None
            for p in pals:
                e = sum(n * d2(slab(sw), mlab(min(p, key=lambda q: cdist(mc, q)))) for (sw, mc), n in px[t].items())
                best = e if best is None else min(best, e)
            return best
        terr = {t: terr_err(t) for t in ts}
        srcs = Counter()
        for t in ts:
            for (sw, mc), n in px[t].items(): srcs[sw] += n * w[t]
        S = list(srcs)
        S_lab = np.array([slab(sw) for sw in S])
        dist_every = ((S_lab[:, None, :] - every_lab[None, :, :]) ** 2).sum(2)
        over = np.maximum(0, np.hypot(every_lab[None, :, 1], every_lab[None, :, 2]) - np.hypot(S_lab[:, None, 1], S_lab[:, None, 2]))
        dist_every = dist_every + CHROMA * over * over
        fixed_lab = np.array([mlab(c) for c in fixed.values()])
        over_f = np.maximum(0, np.hypot(fixed_lab[None, :, 1], fixed_lab[None, :, 2]) - np.hypot(S_lab[:, None, 1], S_lab[:, None, 2]))
        dist_fixed = (((S_lab[:, None, :] - fixed_lab[None, :, :]) ** 2).sum(2) + CHROMA * over_f * over_f).min(1)
        tile_rows = {t: [(S.index(sw), n) for (sw, mc), n in px[t].items()] for t in ts}
        def kind_err(cur):
            e = 0.0
            for t in ts:
                lm_e = sum(n * cur[i] for i, n in tile_rows[t])
                e += w[t] * min(terr[t], lm_e)
            return e
        cur = dist_fixed.copy()
        sel = []
        for _ in range(5):
            best = None
            for j in range(len(every)):
                if every[j] in sel: continue
                trial = np.minimum(cur, dist_every[:, j])
                e = kind_err(trial)
                if best is None or e < best[0]: best = (e, j, trial)
            sel.append(every[best[1]]); cur = best[2]
        lm_e = {t: sum(n * cur[i] for i, n in tile_rows[t]) for t in ts}
        gain = [t for t in ts if lm_e[t] < terr[t]]
        before += sum(w[t] * terr[t] for t in ts)
        after += sum(w[t] * min(terr[t], lm_e[t]) for t in ts)
        if not gain: continue
        k = len(lm_cols)
        lm_cols.append(sel)
        slots = dict(fixed)
        for i, c in enumerate(sel): slots[11 + i] = c
        tw = {}
        for t in gain:
            idx = [[0 if mc is None else min(slots, key=lambda j: d2(slab(sw), mlab(slots[j]))) for sw, mc in zip(rs, rm)]
                   for rs, rm in zip(src_px(t), refs[t])]
            key = tuple(map(tuple, idx))
            if key not in lm_index:
                lm_index[key] = len(tiles); tiles.append(idx); n_lm_tiles += 1
            tw[t] = lm_index[key] | 3 << 13
        for m in ms:
            kind_of[m] = k + 1
            for j, t in enumerate(meta[m]):
                if t in tw: lm_words[m * 4 + j] = tw[t]
        cells = {c for c in lmcells if at_(*c) in ms}
        while cells:
            stack = [cells.pop()]; patch = []
            while stack:
                x, y = stack.pop(); patch.append((x, y))
                for nb in (((x + 1) & 255, y), ((x - 1) & 255, y), (x, (y + 1) & 255), (x, (y - 1) & 255)):
                    if nb in cells: cells.remove(nb); stack.append(nb)
            sites.append((sum(p[0] for p in patch) // len(patch), sum(p[1] for p in patch) // len(patch), k + 1))
    before, after = int(before), int(after)
    return kind_of, lm_words, lm_cols, sites, n_lm_tiles, before, after
def main(disasm, rom_path, out):
    gfx = open(os.path.join(disasm, 'assets/gfx/world_1_bg.4bpp'), 'rb').read()
    palw = open(os.path.join(disasm, 'assets/gfx/world_1_bg.pal'), 'rb').read()
    tmap = open(os.path.join(disasm, 'assets/data/world/world_1_tilemap.bin'), 'rb').read()
    import numpy as np
    import colorconv as cc
    import colorconv_world as cw, colorconv_eval as ev
    img, rgbs = cw.world_index(disasm)
    wcnt, wadj = ev.stats(img, len(rgbs))
    pal = [0] * 128

    dark = cc.cielab(rgbs)[:, 0] < DARK_L
    for p0 in range(0, 128, 16):
        ix = list(range(p0, p0 + 16))
        a = [rgbs[i] for i in ix], wcnt[ix], wadj[np.ix_(ix, ix)]
        with cc.even_steps(): even = cc.convert(*a)
        for i, e, g in zip(ix, even, cc.convert(*a)): pal[i] = cc.md_word(g if dark[i] else e)
    glab = {}
    def gl(c):
        if c not in glab: glab[c] = cc.GEN_LAB[((c >> 1) & 7) * 64 + ((c >> 5) & 7) * 8 + ((c >> 9) & 7)]
        return glab[c]
    D = {}
    def ldist(a, b):
        k = (a, b)
        if k not in D: d = gl(a) - gl(b); D[k] = float(d @ d) * 10000
        return D[k]
    meta = [gfx[m * 4:m * 4 + 4] for m in range(256)]
    def tile_px(t):
        sel = gfx[0x2400 + t // 2] >> (4 if t & 1 else 0) & 15
        raw = gfx[0x400 + t * 32:0x400 + t * 32 + 32]
        return [[pal[sel << 4 | (raw[y * 4 + x // 2] >> (4 if x & 1 else 0) & 15)] for x in range(8)] for y in range(8)]
    src = open(os.path.join(disasm, 'src/world/world_mod.asm')).read()
    wob = src[src.index('array_label WORLD_MOD, 0'):src.index('array_label WORLD_MOD, 1')]
    mod_sw = [(int(sw, 16), int(k)) for sw, k in re.findall(r'world_mode_ptr \$([0-9a-fA-F]+), WORLD_MOD_TILES::_(\d+)', wob)]
    blocks = {}
    for k, body in re.findall(r'array_label WORLD_MOD_TILES, (\d+)\n(.*?)(?=\n\s*\n|\n; |array_label)', src, re.S):
        m = re.search(r'world_mod \{(\d+), (\d+)\}, \{(\d+), (\d+)\}', body)
        tiles = []
        for line in body.splitlines():
            t = line.split(';')[0].strip()
            if t.startswith('.byte'):
                tiles += [int(v, 16) for v in re.findall(r'\$([0-9a-fA-F]{2})', t)]
            elif t.startswith('.res'):
                n, v = t[4:].split(',')
                tiles += [int(v.strip().lstrip('$'), 16 if '$' in v else 10)] * eval(n)
        x, y, w, h = map(int, m.groups())
        assert len(tiles) == w * h, (k, len(tiles))
        blocks[int(k)] = (x, y, w, h, tiles)
    mods, mod_tiles = [], []
    for sw, k in mod_sw:
        x, y, w, h, t = blocks[k]
        mods.append((sw, x, y, w, h, len(mod_tiles)))
        mod_tiles += t
    use = Counter()
    for b in tmap:
        for t in meta[b]: use[t] += 1
    for b in mod_tiles:
        for t in meta[b]: use[t] += MOD_WEIGHT
    used = sorted(use)
    refs = {t: tile_px(t) for t in used}
    ink = Counter()
    for t in used:
        for r in refs[t]:
            for c in r: ink[c] += use[t]
    back = ink.most_common(1)[0][0]
    refs = {t: [[None if c == back else c for c in r] for r in px] for t, px in refs.items()}
    pals, _, err = reduce_colors(refs, 2, usage=use, dist=ldist)
    def src_ix(t):
        sel = gfx[0x2400 + t // 2] >> (4 if t & 1 else 0) & 15
        raw = gfx[0x400 + t * 32:0x400 + t * 32 + 32]
        return [[sel << 4 | (raw[y * 4 + x // 2] >> (4 if x & 1 else 0) & 15) for x in range(8)] for y in range(8)]
    fcnt = Counter(c for t in FALL for r in refs[t] for c in r if c is not None)
    fpi = min(range(2), key=lambda k: sum(n * min(ldist(c, q) for q in pals[k]) for c, n in fcnt.items()))
    fopt = [back] + list(pals[fpi])
    from itertools import permutations
    fmap = dict(zip(FALL_COL, min(permutations(range(len(fopt)), 3), key=lambda s: sum(
        ldist(pal[c], fopt[i]) for c, i in zip(FALL_COL, s)))))
    fall_ph = []
    for n in range(3):
        for t in FALL:
            si = src_ix(t)
            fall_ph.append([[fmap[FALL_COL[(FALL_COL.index(s) + n) % 3]] if s in FALL_COL else
                             (0 if c is None else 1 + min(range(len(fopt) - 1), key=lambda k: ldist(c, fopt[k + 1])))
                             for s, c in zip(rs, rc)] for rs, rc in zip(si, refs[t])])
    vprint('waterfall: $6D-$6F -> %s' % ', '.join('0x%03X' % fopt[fmap[c]] for c in FALL_COL))
    tiles, index, tword = [], {}, {}
    for t in [w for w in WATER if w in use] + [f for f in FALL if f in use] + [t for t in used if t not in WATER + FALL]:
        px = refs[t]
        cnt = Counter(c for r in px for c in r if c is not None)
        pi = min(range(2), key=lambda k: sum(n * min(ldist(c, q) for q in pals[k]) for c, n in cnt.items()))
        p = pals[pi]
        idx = [[0 if c is None else 1 + min(range(len(p)), key=lambda k: ldist(c, p[k])) for c in r] for r in px]
        found = None
        if t in FALL:
            tiles.append(fall_ph[FALL.index(t)]); tword[t] = len(tiles) - 1 | fpi << 13
            continue
        if t in WATER:
            tiles.append(idx); tword[t] = len(tiles) - 1 | pi << 13
            continue
        for fl, v in ((0, idx), (0x800, [r[::-1] for r in idx]), (0x1000, idx[::-1]), (0x1800, [r[::-1] for r in idx[::-1]])):
            key = tuple(map(tuple, v))
            if key in index: found = index[key] | fl; break
        if found is None:
            index[tuple(map(tuple, idx))] = len(tiles)
            found = len(tiles)
            tiles.append(idx)
        tword[t] = found | pi << 13
    assert [tword[w] & 0x7ff for w in WATER] == [0, 1, 2, 3] and len({tword[w] >> 13 for w in WATER}) == 1, 'sea tiles'
    assert [tword[f] & 0x7ff for f in FALL] == [4, 5, 6], 'waterfall tiles'
    cram = []
    for p in pals: cram += [back if not cram else 0] + list(p) + [0] * (15 - len(p))
    words_meta = [tword.get(t, 0) for m in meta for t in m]
    def src_px(t):
        sel = gfx[0x2400 + t // 2] >> (4 if t & 1 else 0) & 15
        raw = gfx[0x400 + t * 32:0x400 + t * 32 + 32]
        return [[palw[2 * (sel << 4 | (raw[y * 4 + x // 2] >> (4 if x & 1 else 0) & 15))] |
                 palw[2 * (sel << 4 | (raw[y * 4 + x // 2] >> (4 if x & 1 else 0) & 15)) + 1] << 8 for x in range(8)] for y in range(8)]
    lm = landmarks(disasm, rom_path, tmap, meta, mods, mod_tiles, refs, use, pals, index, tiles, words_meta, src_px)
    src = open(os.path.join(disasm, 'src/world/tile_prop.asm')).read()
    props = [int(v, 16) for v in re.findall(r'\$([0-9a-fA-F]{4})', src[src.index('WorldTileProp:'):])][:256]
    ents = [bytes(e[:3]) + bytes([e[3] | 8 if (e[2] | e[3] << 8) & 0x1ff in content.MAP_TITLES else e[3]]) + bytes(e[4:])
            for e in _load(disasm, 'short_entrance', 6)[0]]
    rom = open(rom_path, 'rb').read()
    rom = rom[len(rom) & 0x3ff:]
    a, b = (rom[0x40000 + k] | rom[0x40001 + k] << 8 for k in (0, 2))
    trigs = [rom[0x40000 + i:0x40005 + i] for i in range(a, b, 5)]
    c = ['', '#include "world_data.h"']
    data = b''.join(pack_md_tile(t) for t in tiles)
    data = b''.join(pack_md_tile(t) for t in tiles)
    import tilelz
    from area import arr, TILE_BLOCK
    from game import col_order
    cd = col_order(data)
    dic, lz, at = tilelz.pack_group([cd[j:j + TILE_BLOCK * 32] for j in range(0, len(cd), TILE_BLOCK * 32)])
    c.append(arr('u8', 'world_tile_dict', list(dic), 32, '0x%02X', static=False))
    c.append(arr('u8', 'world_tiles_pk', list(lz), 32, '0x%02X'))
    c.append('const u8 *const world_tiles_lz[%d] = { %s, 0 };' % (len(at) + 1, ', '.join('world_tiles_pk + %d' % o for o in at)))
    wd = data[0:4 * 32]
    c.append('const u32 world_water[32] = {\n%s\n};' % words([int.from_bytes(wd[i:i + 4], 'big') for i in range(0, len(wd), 4)], 8, '0x%08X'))
    c.append('const u16 world_pal[32] = {\n%s\n};' % words(cram, 16, '0x%03X'))
    fd = b''.join(pack_md_tile(t) for t in fall_ph)
    c.append('const u32 world_fall[3][24] = {\n%s\n};' % words([int.from_bytes(fd[i:i + 4], 'big') for i in range(0, len(fd), 4)], 8, '0x%08X'))
    c.append('const u16 world_meta[256 * 4] = {\n%s\n};' % words(words_meta, 16, '0x%04X'))
    chunks = [b''.join(tmap[(cy * 16 + y) * 256 + cx * 16:(cy * 16 + y) * 256 + cx * 16 + 16] for y in range(16))
              for cy in range(16) for cx in range(16)]
    cdic, blob, offs = tilelz.pack_group(chunks)
    c.append(arr('u8', 'world_chunk_dict', list(cdic), 32, '0x%02X', static=False))
    c.append(arr('u8', 'world_chunks_lz', list(blob), 32, '0x%02X'))
    c.append('const u8 *const world_chunks[256] = { %s };' % ', '.join('world_chunks_lz + %d' % o for o in offs))
    vprint('world map: 65536 -> %d bytes in 256 chunks' % (len(cdic) + len(blob)))
    c.append('const u16 world_tile_prop[256] = {\n%s\n};' % words(props, 16, '0x%04X'))
    c.append('const u8 world_trigs[%d][5] = {\n%s\n};' % (len(trigs), ',\n'.join('    { %s }' % ', '.join('%d' % v for v in t) for t in trigs)))
    c.append('const u16 world_mods[%d][6] = {\n%s\n};' % (len(mods), ',\n'.join('    { %d, %d, %d, %d, %d, %d }' % (
        sw >> 3, (sw & 7) | (w << 4), x, y, h, at) for sw, x, y, w, h, at in mods)))
    c.append('const u8 world_mod_tiles[%d] = {\n%s\n};' % (len(mod_tiles), words(mod_tiles, 16, '%d')))
    kind_of, lm_words, lm_cols, sites = lm[:4]
    lm_at = sorted({(i & 255, i >> 8, kind_of[m]) for i, m in enumerate(tmap) if kind_of[m]} |
                   {((x + i % w) & 255, (y + i // w) & 255, kind_of[mod_tiles[at + i]])
                    for sw, x, y, w, h, at in mods for i in range(w * h) if kind_of[mod_tiles[at + i]]})
    c.append('const u8 world_lm_cells[%d][3] = {\n%s\n};' % (len(lm_at), ',\n'.join(
        '    ' + ', '.join('{ %d, %d, %d }' % t for t in lm_at[i:i + 8]) for i in range(0, len(lm_at), 8))))
    c.append('const u8 world_lm_kind[256] = {\n%s\n};' % words(kind_of, 32, '%d'))
    c.append('const u16 world_lm_meta[256 * 4] = {\n%s\n};' % words(lm_words, 16, '0x%04X'))
    c.append('const u16 world_lm_col[%d][5] = {\n%s\n};' % (max(1, len(lm_cols)), ',\n'.join(
        '    { %s }' % ', '.join('0x%03X' % v for v in cs) for cs in lm_cols) or '    { 0 }'))
    c.append('const u8 world_lm_sites[%d][3] = {\n%s\n};' % (len(sites), ',\n'.join('    { %d, %d, %d }' % st for st in sites)))
    c.append('const u8 world_ents[%d][6] = {\n%s\n};' % (len(ents), ',\n'.join('    { %s }' % ', '.join('%d' % b for b in e) for e in ents)))
    castle(disasm, c)
    ship(disasm, c)
    esper(disasm, c, out)
    arrows(disasm, c)
    minimap(disasm, c)
    h = ['#pragma once', '#include <genesis.h>',
         '',
         '#define WORLD_NTILES %d' % len(tiles),
         '#define WORLD_WATER_TILE 0',
         '#define WORLD_FALL_TILE 4',
         'extern const u32 world_fall[3][24];',
         '#define WORLD_NENTS %d' % len(ents),
         '#define WORLD_NTRIGS %d' % len(trigs),
         '#define WORLD_NMODS %d' % len(mods),
         '#define WORLD_LM_KINDS %d' % len(lm[2]),
         '#define WORLD_LM_SITES %d' % len(lm[3]),
         '#define WORLD_LM_CELLS %d' % len(lm_at),
         'extern const u8 world_lm_cells[WORLD_LM_CELLS][3];',
         'extern const u8 *const world_tiles_lz[];',
         'extern const u8 world_tile_dict[];',
         'extern const u32 world_water[4 * 8];',
         'extern const u16 world_pal[32];',
         'extern const u16 world_meta[256 * 4];',
         'extern const u8 *const world_chunks[256];',
         'extern const u8 world_chunk_dict[];',
         'extern const u16 world_tile_prop[256];',
         'extern const u8 world_trigs[WORLD_NTRIGS][5];',
         'extern const u16 world_mods[WORLD_NMODS][6];'
         '',
         'extern const u8 world_mod_tiles[];',
         'extern const u8 world_lm_kind[256];',
         'extern const u16 world_lm_meta[256 * 4];',
         'extern const u16 world_lm_col[][5];',
         'extern const u8 world_lm_sites[][3];',
         'extern const u8 world_ents[WORLD_NENTS][6];',
         '#define WORLD_CASTLE_NTILES 33',
         'extern const u32 world_castle_tiles[WORLD_CASTLE_NTILES * 8];'
         '',
         'extern const u16 world_castle_pal[16];',
         'extern const u32 world_ship_tiles[8 * 4 * 8];'
         '',
         'extern const s8 world_ship_off[8][2];',
         'extern const u16 world_ship_pal[16];',
         'extern const u32 world_esper_tiles[10 * 6 * 8];'
         '',
         'extern const u8 world_esper_gpal;',
         'extern const u32 trench_arrow_tiles[4 * 8];'
         '',
         'extern const u16 trench_arrow_pal[16];',
         'extern const u8 world_sine3[256];',
         'extern const u16 world_minimap[64 * 8];']
    text, saved = dedupe('\n'.join(c) + '\n')
    vprint('world_data.c: %d bytes of identical arrays shared' % saved)
    text = to_page(text, 11, ('trench_arrow',))
    open(os.path.join(out, 'world_data.c'), 'w').write(text)
    open(os.path.join(out, 'world_data.h'), 'w').write('\n'.join(h) + '\n')
    vprint('world: %d tiles (%d source), palettes %s + backdrop %03X, colour error %d, %d entrances, %d mods, %d KB' % (
        len(tiles), len(used), [len(p) for p in pals], back, err, len(ents), len(mods), (len(data) + 65536 + 2048 + 512) // 1024))
    vprint('world landmarks: %d kinds, %d sites, %d tiles in PAL3, error %d -> %d' % (len(lm[2]), len(lm[3]), lm[4], lm[5], lm[6]))
def castle(disasm, c):
    from snesgfx import decode_4bpp_tile
    from march import lab
    from colorconv import DAC
    gfx = open(os.path.join(disasm, 'assets/gfx/world_misc_sprite.4bpp'), 'rb').read()
    palw = open(os.path.join(disasm, 'assets/gfx/world_1_sprite.pal'), 'rb').read()
    tile = lambda t: decode_4bpp_tile(gfx[(t - 0x140) * 32:(t - 0x140) * 32 + 32])
    src = open(os.path.join(disasm, 'src/world/world_anim.asm')).read()
    def frame(n):
        body = src[src.index('WorldAnimSprite_%02x:' % n):]
        body = body[body.index('.byte'):]
        cnt = int(re.match(r'\.byte\s+(\d+)', body).group(1))
        rows = re.findall(r'\.byte\s+\$(\w\w),\$(\w\w),\$(\w\w),\$(\w\w)', body)[:cnt]
        return [tuple(int(v, 16) for v in r) for r in rows]
    grid = {}
    for x, y, t, a in frame(0x2e):
        assert (a >> 1) & 7 == 2 and a & 1
        grid[x // 8, y // 8] = 0x100 | t
    for n in range(0x2f, 0x33):
        for x, y, t, a in frame(n): assert grid[x // 8, y // 8] == 0x100 | t
    blank = [[0] * 8 for _ in range(8)]
    tiles = [tile(grid[cx, cy]) if (cx, cy) in grid else blank for cx in range(5) for cy in range(5)]
    for n in (0x33, 0x35):
        f = {(x // 8, y // 8): 0x100 | t for x, y, t, a in frame(n)}
        tiles += [tile(f[cx, cy]) for cx in range(2) for cy in range(2)]
    pal5 = [palw[64 + 2 * i] | palw[65 + 2 * i] << 8 for i in range(16)]
    every = [(b << 9 | g << 5 | r << 1, lab([DAC[r], DAC[g], DAC[b]])) for r in range(8) for g in range(8) for b in range(8)]
    def by_eye(w):
        l = lab([(w >> sh & 31) * 255 // 31 for sh in (0, 5, 10)])
        return min(every, key=lambda e: sum((p - q) ** 2 for p, q in zip(e[1], l)))[0]
    pal = [0] + [by_eye(w) for w in pal5[1:]]
    data = b''.join(pack_md_tile(t) for t in tiles)
    c.append('const u32 world_castle_tiles[%d] = {\n%s\n};' % (len(data) // 4, ',\n'.join(
        '    ' + ', '.join('0x%08X' % int.from_bytes(data[i + 4 * k:i + 4 * k + 4], 'big') for k in range(8))
        for i in range(0, len(data), 32))))
    c.append('const u16 world_castle_pal[16] = { %s };' % ', '.join('0x%03X' % v for v in pal))
    sine = open(os.path.join(disasm, 'src/world/world_sine.dat'), 'rb').read()[:256]
    c.append('const u8 world_sine3[256] = {\n%s\n};' % ',\n'.join(
        '    ' + ', '.join('%d' % (v & 3) for v in sine[i:i + 32]) for i in range(0, 256, 32)))
    vprint('world castle: %d tiles, palette %s' % (len(tiles), ' '.join('%03X' % v for v in pal)))
def arrows(disasm, c):
    from snesgfx import decode_4bpp_tile
    import colorconv as cc
    gfx = open(os.path.join(disasm, 'assets/gfx/world_misc_sprite.4bpp'), 'rb').read()
    half = decode_4bpp_tile(gfx[0x3c * 32:0x3c * 32 + 32])
    tiles = []
    for add in (0, 3):
        top = [[v + add if v else 0 for v in r] for r in half]
        tiles += [top, top[::-1]]
    d = open(os.path.join(disasm, 'assets/gfx/world_3.pal'), 'rb').read()
    w = [d[i] | d[i + 1] << 8 for i in range(0, len(d), 2)]
    pal = [0] * 16
    for k, base in ((1, 0x90), (4, 0xa0)):
        for j in range(3):
            v = w[base + 1 + j]
            pal[k + j] = cc.md_word(cc.nearest([(v >> sh & 31) * 255 // 31 for sh in (0, 5, 10)]))
    data = b''.join(pack_md_tile(t) for t in tiles)
    c.append('const u32 trench_arrow_tiles[%d] = {\n%s\n};' % (len(data) // 4, ',\n'.join(
        '    ' + ', '.join('0x%08X' % int.from_bytes(data[i + 4 * k:i + 4 * k + 4], 'big') for k in range(8))
        for i in range(0, len(data), 32))))
    c.append('const u16 trench_arrow_pal[16] = { %s };' % ', '.join('0x%03X' % v for v in pal))
    vprint('trench arrows: palette %s' % ' '.join('%03X' % v for v in pal[:7]))
def ship(disasm, c):
    from snesgfx import decode_4bpp_tile
    from march import lab
    from colorconv import DAC
    gfx = open(os.path.join(disasm, 'assets/gfx/world_misc_sprite.4bpp'), 'rb').read()
    palw = open(os.path.join(disasm, 'assets/gfx/map_sprite_pal/cyan_shadow_setzer.pal'), 'rb').read()
    tile = lambda t: decode_4bpp_tile(gfx[(t - 0x140) * 32:(t - 0x140) * 32 + 32])
    src = open(os.path.join(disasm, 'src/world/world_anim.asm')).read()
    tiles, offs = [], []
    for n in range(0x37, 0x3f):
        body = src[src.index('WorldAnimSprite_%02x:' % n):]
        body = body[body.index('.byte'):]
        cnt = int(re.match(r'\.byte\s+(\d+)', body).group(1))
        rows = [tuple(int(v, 16) for v in r) for r in
                re.findall(r'\.byte\s+\$(\w\w),\$(\w\w),\$(\w\w),\$(\w\w)', body)[:cnt]]
        sx = lambda v: v - 256 if v > 127 else v
        x0, y0 = min(sx(r[0]) for r in rows), min(sx(r[1]) for r in rows)
        img = [[0] * 16 for _ in range(16)]
        for x, y, t, a in rows:
            assert a & 1 and (a >> 1) & 7 == 0, (n, a)
            px = tile(0x100 | t)
            for yy in range(8):
                for xx in range(8):
                    v = px[yy][7 - xx if a & 0x40 else xx]
                    img[sx(y) - y0 + (7 - yy if a & 0x80 else yy)][sx(x) - x0 + xx] = v
        for cx in range(2):
            for cy in range(2):
                tiles.append([row[8 * cx:8 * cx + 8] for row in img[8 * cy:8 * cy + 8]])
        offs.append((x0, y0))
    pal5 = [palw[2 * i] | palw[2 * i + 1] << 8 for i in range(16)]
    every = [(b << 9 | g << 5 | r << 1, lab([DAC[r], DAC[g], DAC[b]])) for r in range(8) for g in range(8) for b in range(8)]
    def by_eye(w):
        l = lab([(w >> sh & 31) * 255 // 31 for sh in (0, 5, 10)])
        return min(every, key=lambda e: sum((p - q) ** 2 for p, q in zip(e[1], l)))[0]
    pal = [0] + [by_eye(w) for w in pal5[1:]]
    data = b''.join(pack_md_tile(t) for t in tiles)
    c.append('const u32 world_ship_tiles[%d] = {\n%s\n};' % (len(data) // 4, ',\n'.join(
        '    ' + ', '.join('0x%08X' % int.from_bytes(data[i + 4 * k:i + 4 * k + 4], 'big') for k in range(8))
        for i in range(0, len(data), 32))))
    c.append('const s8 world_ship_off[8][2] = { %s };' % ', '.join('{ %d, %d }' % o for o in offs))
    c.append('const u16 world_ship_pal[16] = { %s };' % ', '.join('0x%03X' % v for v in pal))
    vprint('world ship: %d tiles, offsets %s, palette %s' % (len(tiles), offs, ' '.join('%03X' % v for v in pal)))
def esper(disasm, c, out):
    from snesgfx import decode_4bpp_tile
    from march import lab
    from colorconv import DAC
    gfx = open(os.path.join(disasm, 'assets/gfx/world_misc_sprite.4bpp'), 'rb').read()
    palw = open(os.path.join(disasm, 'assets/gfx/world_esper_terra.pal'), 'rb').read()
    tile = lambda t: decode_4bpp_tile(gfx[(t - 0x140) * 32:(t - 0x140) * 32 + 32])
    src = open(os.path.join(disasm, 'src/world/world_anim.asm')).read()
    frames = []
    for n in range(0x4e, 0x52):
        body = src[src.index('WorldAnimSprite_%02x:' % n):]
        body = body[body.index('.byte'):]
        cnt = int(re.match(r'\.byte\s+(\d+)', body).group(1))
        rows = [tuple(int(v, 16) for v in r) for r in
                re.findall(r'\.byte\s+\$(\w\w),\$(\w\w),\$(\w\w),\$(\w\w)', body)[:cnt]]
        sx = lambda v: v - 256 if v > 127 else v
        grid = {}
        for x, y, t, a in rows:
            assert a == 0x15, (n, a)
            grid[(sx(x) + 8) // 8, (sx(y) + 12) // 8] = tile(0x100 | t)
        assert len(grid) == 6
        frames.append([[grid[x // 8, y // 8][y % 8][x % 8] for x in range(16)] for y in range(24)])
    from sprites import frame_offsets
    offs = frame_offsets(disasm)
    fg = open(os.path.join(disasm, 'assets/gfx/map_sprite_gfx/esper_terra.4bpp'), 'rb').read() + bytes(0x2000)
    def field(f):
        ts = [decode_4bpp_tile(fg[offs[f][i]:offs[f][i] + 32]) for i in range(6)]
        return [[ts[(y // 8) * 2 + x // 8][y % 8][x % 8] for x in range(16)] for y in range(24)]
    def over(base, src, rows, cols, dx=0, dy=0):
        b = [r[:] for r in base]
        for y in rows:
            for x in cols:
                if src[y][x] and 0 <= y + dy < 24 and 0 <= x + dx < 16: b[y + dy][x + dx] = src[y][x]
        return b
    front, left = field(0), field(6)
    for k in (0, 1):
        frames.append(over(over(frames[k], front, range(5, 18), range(1, 15), dy=-1), frames[k], range(18, 24), range(16)))
    for k in (2, 3):
        frames.append(over(over(frames[k], left, range(4, 18), range(1, 12), dx=-1, dy=-1), frames[k], range(17, 24), range(16)))
    for k in (2, 3):
        frames.append(over(over(frames[k], front, range(5, 18), range(2, 13), dx=-1, dy=-1), frames[k], range(17, 24), range(16)))
    tiles = [[row[cx * 8:cx * 8 + 8] for row in f[cy * 8:cy * 8 + 8]] for f in frames for cx in range(2) for cy in range(3)]
    import colorconv as cc
    import sprite_pals as spal
    src_c = os.path.join(out, 'game_area.c')
    if not os.path.exists(src_c): src_c = os.path.join(HERE, '..', '..', 'gamerom', 'src', 'game_area.c')
    body = open(src_c).read()
    body = body[body.index('field_spr_pal[32]'):]
    fsp = [int(v, 16) for v in re.findall(r'0x([0-9A-Fa-f]{3})', body[:body.index('};')])]
    assert len(fsp) == 32
    assert fsp[1:16] == spal.FIELD_SHOWN[2]
    fpals = {2: spal.FIELD_PALS[2], 3: spal.FIELD_PALS[3][:10]}
    def md_pal(raw):
        return [0] + [cc.md_word(cc.nearest([(w >> sh & 31) * 255 // 31 for sh in (0, 5, 10)]))
                      for w in (raw[2 * i] | raw[2 * i + 1] << 8 for i in range(1, 16))]
    gws = (md_pal(palw),)
    sheets = (tiles,)
    uses = [Counter(v for t in ts for r in t for v in r if v) for ts in sheets]
    from itertools import combinations
    D = spal.dist_table()
    def cost(cols): return sum(n * min(D[spal.w2g(gw[i]), spal.w2g(q)] for q in cols)
                               for gw, use in zip(gws, uses) for i, n in use.items())
    gp, best7 = min(((g, list(cs)) for g in (2, 3) for cs in combinations(fpals[g], 7)),
                    key=lambda e: (cost(e[1]), e[0]))
    tiles, used = [], set()
    for gw, use, ts in zip(gws, uses, sheets):
        _, m = spal.look_map(gw, dict(use), fpals, allowed=best7, gpal=gp)
        used |= {m[v] for v in use}
        tiles += [[[m[v] if v else 0 for v in r] for r in t] for t in ts]
    assert len(used) <= 7
    pal = [0] + fpals[gp]
    data = b''.join(pack_md_tile(t) for t in tiles)
    c.append('const u32 world_esper_tiles[%d] = {\n%s\n};' % (len(data) // 4, ',\n'.join(
        '    ' + ', '.join('0x%08X' % int.from_bytes(data[i + 4 * k:i + 4 * k + 4], 'big') for k in range(8))
        for i in range(0, len(data), 32))))
    c.append('const u8 world_esper_gpal = %d;' % gp)
    vprint('world esper: %d tiles, PAL%d, its 7: %s' % (len(tiles), gp, ' '.join('%03X' % q for q in best7)))
def minimap(disasm, c):
    from snesgfx import decode_4bpp_tile
    g = open(os.path.join(disasm, 'assets/gfx/minimap_1.4bpp'), 'rb').read()
    tile = lambda t: decode_4bpp_tile(g[t * 32:t * 32 + 32])
    img = [[0] * 64 for _ in range(64)]
    for k in range(16):
        cx, cy = 2 * (k & 7), 2 * (k >> 3)
        for dy in range(2):
            for dx in range(2):
                px = tile((cy + dy) * 16 + cx + dx)
                for y in range(8):
                    for x in range(8):
                        img[16 * (k >> 2) + 8 * dy + y][16 * (k & 3) + 8 * dx + x] = px[y][x]
    lvl = {0: 0, 1: 0, 2: 1, 3: 1, 6: 1, 7: 1, 4: 2, 8: 2, 5: 3}
    rows = []
    for s in range(4):
        for tx in range(4):
            for ty in range(4):
                for y in range(8):
                    v = 0
                    for x in range(8):
                        v = v << 2 | lvl.get(img[32 * (s >> 1) + 8 * ty + y][32 * (s & 1) + 8 * tx + x], 2)
                    rows.append(v)
    c.append('const u16 world_minimap[%d] = {\n%s\n};' % (len(rows), ',\n'.join(
        '    ' +', '.join('0x%04X' % v for v in rows[i:i + 16]) for i in range(0, len(rows), 16))))
    vprint('world minimap: %d rows' % len(rows))
if __name__ == '__main__':
    main(*sys.argv[1:4])
