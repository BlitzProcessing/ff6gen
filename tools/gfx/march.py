import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
import march_ground as M
import colorconv as cc
from aplib import c_tile_blocks, pack, unpack
from cdedupe import to_page
from snesgfx import decode_4bpp_tile, pack_md_tile
from title_ppu import asm_tables
OPEN = os.path.join(HERE, '..', '..', 'disasm', 'src', 'cutscene', 'opening.asm')
CUT = os.path.join(HERE, '..', '..', 'disasm', 'src', 'cutscene', 'cutscene_main.asm')
GROUND = M.GROUND + 8
BANDS = 24
C3TO5 = [0, 4, 8, 13, 17, 22, 26, 31]
DARKER = 4
CLOSE = 6
GEN = [(r, g, b) for r in range(8) for g in range(8) for b in range(8)]

DAC = [v * 34 for v in range(8)]
def lab(rgb):
    c = np.array(rgb, float) / 255
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    xyz = c @ np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]]).T
    xyz = xyz / [0.9505, 1.0, 1.089]
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.array([116 * f[1] - 16, 500 * (f[0] - f[1]), 200 * (f[1] - f[2])])
GEN_RGB = np.array([cc.show(g) for g in GEN], float)
GEN_LAB = cc.cielab(GEN_RGB) * 100
GREYER = 1.5
def genesis(c5, below=None, greyer=0):

    c = np.array([v * 255 // 31 for v in c5], float)
    d = cc.cie94_sq(c, GEN_RGB)
    if below is not None:
        d = np.where([sum(y - x for x, y in zip(g, below)) == 1 and all(x <= y for x, y in zip(g, below))
                      for g in GEN], d, np.inf)
    d = np.sqrt(d)
    d = np.where(d <= d.min() + greyer, np.hypot(GEN_LAB[:, 1], GEN_LAB[:, 2]), np.inf)
    return GEN[int(d.argmin())]
def to5(g):
    return C3TO5[g[0]] | C3TO5[g[1]] << 5 | C3TO5[g[2]] << 10

def asm_items(path):
    import re
    out, cur, skip = {}, None, []
    for line in open(path):
        t = line.split(';')[0].strip()
        if t.startswith('.if'):
            skip.append(t == '.if !LANG_EN'); continue
        if t == '.else' and skip:
            skip[-1] = not skip[-1]; continue
        if t == '.endif' and skip:
            skip.pop(); continue
        if any(skip) or not t: continue
        m = re.match(r'^(\w+):', line)
        if m:
            cur = out.setdefault(m.group(1), []); continue
        if t.startswith('@') and ':' in t: t = t.split(':', 1)[1].strip()
        if cur is None: continue
        if t.startswith('.addr'):
            cur += [('addr', v.strip()) for v in t[5:].split(',')]
        elif t.startswith('.byte'):
            cur += [('byte', int(v[1:], 16) if v.strip()[0] == '$' else int(v)) for v in (x.strip() for x in t[5:].split(','))]
        else:
            cur = None
    return out
ARMOR_PARTS = ['ArmorPelvisAnim', 'ArmorBodyAnim', 'ArmorRightLegAnim', 'ArmorLeftLegAnim', 'ArmorRightArmAnim',
               'ArmorLeftArmAnim']
def sprites(blob, items, pal_of):
    def tile(n):
        k = n - 0x40
        return np.array(decode_4bpp_tile(blob[k * 32:k * 32 + 32])) if 0 <= k < 0x940 // 32 else np.zeros((8, 8), int)
    poses, pose_of, anims = [], {}, []
    for part in ARMOR_PARTS:
        it, anim = items[part], []
        k = 0
        while k < len(it):
            lab, dur = it[k][1], it[k + 1][1]
            k += 2
            if lab not in pose_of:
                d = [v for _, v in items[lab]]
                objs = [d[1 + 4 * j:5 + 4 * j] for j in range(d[0])]
                canvas = {}
                for x, y, t, a in objs:
                    big = x & 0x80
                    x, y, n = x & 0x7f, y - 256 if y > 127 else y, 2 if big else 1
                    for r in range(n):
                        for c in range(n):
                            px = tile(t + r * 16 + c)
                            if a & 0x40: px = px[:, ::-1]
                            if a & 0x80: px = px[::-1]
                            cc, rr = (n - 1 - c if a & 0x40 else c), (n - 1 - r if a & 0x80 else r)
                            for yy in range(8):
                                for xx in range(8):
                                    if px[yy, xx]:
                                        canvas[(x + cc * 8 + xx, y + rr * 8 + yy)] = pal_of(((a >> 1) & 7, int(px[yy, xx])))
                if not canvas:
                    pose_of[lab] = None
                else:
                    x0 = min(p[0] for p in canvas); y0 = min(p[1] for p in canvas)
                    w = (max(p[0] for p in canvas) - x0) // 8 + 1; h = (max(p[1] for p in canvas) - y0) // 8 + 1
                    assert w <= 4 and h <= 4, (lab, w, h)
                    tiles = b''.join(pack_md_tile([[canvas.get((x0 + c * 8 + xx, y0 + r * 8 + yy), 0) for xx in range(8)]
                                                   for yy in range(8)]) for c in range(w) for r in range(h))
                    pose_of[lab] = len(poses)
                    poses.append((x0, y0, w, h, tiles))
            anim.append((pose_of[lab], dur))
        anims.append(anim)
    return poses, anims
HAZE_SNOW = {(3, 4, 5): [((3, 4, 4), (3, 4, 5)), ((2, 4, 4), (3, 3, 4)), ((2, 3, 3), (2, 3, 4)), ((1, 3, 3), (2, 2, 3))],
             (2, 4, 5): [((2, 4, 4), (3, 3, 4)), ((2, 3, 3), (2, 3, 4)), ((1, 3, 3), (2, 2, 3)), ((1, 2, 2), (1, 2, 3))],
             (2, 4, 4): [((2, 3, 3), (2, 3, 3)), ((1, 3, 3), (2, 2, 3)), ((1, 2, 2), (1, 2, 2)), ((1, 2, 2), (1, 2, 2))],
             (2, 3, 3): [((1, 3, 3), (2, 2, 3)), ((1, 2, 2), (1, 2, 2)), ((1, 2, 2), (1, 2, 2)), ((0, 1, 1), (1, 1, 1))]}
def words(vals, per, fmt):
    return ',\n'.join('    ' + ', '.join(fmt % v for v in vals[i:i + per]) for i in range(0, len(vals), per))
def main(out):
    texture, rgb5, grid, raw = M.assets()
    tex = texture[:512, :512]
    assert np.array_equal(texture[512:, :512], tex) and np.array_equal(texture[:512, 512:], tex)

    c53 = lambda v: (int(v) * 7 + 15) // 31
    used, n_px = np.unique(tex, return_counts=True)
    c5 = {int(i): tuple(int(v) for v in rgb5[i]) for i in used if i}
    md = {i: genesis(c) for i, c in c5.items()}
    md[33] = (2, 4, 4)
    assert c5[33] == (11, 16, 17) and md[34] == (2, 3, 3), (c5[33], md[34])
    for g in set(md.values()):
        grp = [i for i in md if md[i] == g]
        top = max(grp, key=lambda i: n_px[list(used).index(i)])
        for i in grp:
            if sum(c5[top]) - sum(c5[i]) >= DARKER:
                md[i] = genesis(c5[i], below=g)
    dom = max(c5, key=lambda i: n_px[list(used).index(i)])
    for i in md:
        if md[i] != md[dom] and 0 < sum(c5[dom]) - sum(c5[i]) <= CLOSE:
            md[i] = genesis(c5[i], below=md[dom])
    cols = sorted(set(md.values()))
    assert len(cols) <= 15, len(cols)
    assert set(HAZE_SNOW) <= set(cols), cols
    snes = [0] + [to5(g) for g in cols] + [0] * (15 - len(cols))
    lut = np.zeros(256, dtype=np.uint8)
    for i in md:
        lut[i] = cols.index(md[i]) + 1
    px = lut[tex]
    cells = px.reshape(64, 8, 64, 8).transpose(0, 2, 1, 3).reshape(64 * 64, 64)
    uniq, tmap = {}, []
    for c in cells:
        tmap.append(uniq.setdefault(c.tobytes(), len(uniq)))
    assert len(uniq) < 256
    a = M.matrix()
    ys = np.arange(GROUND, 224)
    A = a[GROUND:]
    off = (A * (ys - 128)) >> 8
    edges = np.geomspace(A[0], A[-1], BANDS + 1)
    band = np.minimum(np.searchsorted(-edges[1:], -A, side='right'), BANDS - 1)
    t = asm_tables(OPEN, '.byte')['OpeningFixedColorHDMATbl']
    haze = []
    for k in range(0, len(t) - 1, 2):
        haze += [t[k + 1] & 31] * t[k]
    haze = np.array((haze + [0] * 224)[:224])[GROUND:]
    grey = [haze[band == b].mean() for b in range(BANDS)]
    levels = [int(round(4 * v / grey[0])) for v in grey]
    assert levels == sorted(levels, reverse=True)
    nh = sum(1 for v in levels if v >= 1)
    band_a, band_n, band_base, base = [], [], [], 0
    for b in range(BANDS):
        sel = band == b
        assert sel.any() and np.all(np.diff(np.nonzero(sel)[0]) == 1)
        band_a.append(int(np.median(A[sel])))
        n = int(off[sel].max() - off[sel].min() + 2)
        if b == nh:
            base = -(-base // 8) * 8
        band_n.append(n); band_base.append(base); base += n
    haze_rows = band_base[nh] // 8 if nh < BANDS else -(-base // 8)
    blob = open(os.path.join(HERE, '..', '..', 'disasm', 'assets', 'gfx', 'title_opening.en.4bpp'), 'rb').read()
    chars = blob[0x53c0:0x53c0 + 0x2200]
    tm = np.frombuffer(blob[0x23c0:0x23c0 + 0x800], dtype='<u2').reshape(32, 32)
    trows = [r for r in range(32) if (tm[r] >> 10 & 7 == 7).any()]
    assert trows == list(range(trows[0], trows[-1] + 1)) and all((tm[r] >> 10 & 7 == 7).all() for r in trows)
    assert not (tm[trows[0]:trows[-1] + 1] & 0xc000).any()
    town_tiles, town_map = {}, []
    for r in trows:
        for c in range(32):
            n = (int(tm[r, c]) & 0x3ff) - 512
            px = decode_4bpp_tile(chars[n * 32:n * 32 + 32])
            town_map.append(town_tiles.setdefault(pack_md_tile(px), len(town_tiles) + 1) if any(map(any, px)) else 0)
    assert len(town_tiles) < 256
    tp = [(c & 31, c >> 5 & 31, c >> 10 & 31) for c in asm_tables(CUT)['TownPal1'] + asm_tables(OPEN)['TownPal2']]
    tp_k = list(enumerate(tp))
    town_pal = [to5(genesis(c, greyer=GREYER)) if any(c) else 0 for k, c in tp_k]
    tabs = asm_tables(OPEN)
    ff6_pal = {0: tabs['OpeningArmorPal']}
    for k in (1, 3, 4, 5):
        ff6_pal[k] = tabs['OpeningSnowSpritePal'] + [0] * 12
    spr_cols = []
    def pal_of(pv):
        c = ff6_pal[pv[0]][pv[1]]
        g = genesis((c & 31, c >> 5 & 31, c >> 10 & 31))
        if g not in spr_cols: spr_cols.append(g)
        return spr_cols.index(g) + 1
    items = asm_items(OPEN)
    poses, anims = sprites(blob, items, pal_of)
    snow_tiles = b''.join(pack_md_tile([[pal_of((1, int(v))) if v else 0 for v in r]
                                        for r in decode_4bpp_tile(blob[(n - 0x40) * 32:(n - 0x40) * 32 + 32])])
                          for n in range(0x86, 0x8a))
    snow_lists = []
    for sa in items['OpeningSnowAnimTbl']:
        d = [v for _, v in items[items[sa[1]][0][1]]]
        objs = [d[1 + 4 * j:5 + 4 * j] for j in range(d[0])]
        assert all(x < 0x80 and 0x86 <= t <= 0x89 for x, y, t, f in objs)
        snow_lists.append([len(objs)] + sum(([x, y, t - 0x86, f >> 6 & 3] for x, y, t, f in objs), []))
    assert len(spr_cols) <= 15, len(spr_cols)
    spr_pal = [0] + [to5(g) for g in spr_cols] + [0] * (15 - len(spr_cols))
    spr_tiles = b''.join(p[4] for p in poses) + snow_tiles
    font = blob[0x75c0:0x75c0 + 0x370]
    font_tiles = b''.join(pack_md_tile([[(font[t * 16 + 2 * r] >> (7 - x) & 1) | (font[t * 16 + 2 * r + 1] >> (7 - x) & 1) << 1
                                         for x in range(8)] for r in range(8)]) for t in range(0x370 // 16))
    fp = tabs['OpeningFontPal']
    font_pal = [0] * 16
    for k in range(6):
        c = fp[1 + k + k // 3]
        font_pal[len(cols) + 1 + k] = to5(genesis((c & 31, c >> 5 & 31, c >> 10 & 31)))
    assert len(cols) + 7 <= 16
    import re
    strings, label = {}, None
    in_en = []
    for line in open(OPEN):
        t = line.split(';')[0].strip()
        if t.startswith('.if'): in_en.append(t == '.if !LANG_EN'); continue
        if t == '.else' and in_en: in_en[-1] = not in_en[-1]; continue
        if t == '.endif' and in_en: in_en.pop(); continue
        if any(in_en): continue
        m = re.match(r'^(Credits\w+):', line)
        if m: label = m.group(1); strings[label] = []; continue
        if label is None or not t: continue
        if t.startswith('@') and ':' in t: t = t.split(':', 1)[1].strip()
        if t.startswith('.word'):
            v = int(t[5:].strip()[1:], 16); strings[label] += [v & 0xff, v >> 8]
        elif t.startswith('.byte'):
            for part in re.findall(r'"[^"]*"|\$[0-9a-fA-F]+|\d+', t[5:]):
                if part[0] == '"':
                    strings[label] += [1 if ch == ' ' else 2 + ord(ch) - 65 if ch.isupper() else 0x1d + ord(ch) - 97
                                       for ch in part[1:-1]]
                else:
                    strings[label].append(int(part[1:], 16) if part[0] == '$' else int(part))
        elif t.startswith('.addr') or t.startswith('.'):
            label = None
    tbl = items['CreditsTextTbl']
    credit_bytes, credit_at, credit_seq = [], {}, []
    for k in range(0, len(tbl) - 1, 2):
        name, dur = tbl[k][1], tbl[k + 1][1]
        if name not in credit_at:
            credit_at[name] = len(credit_bytes); credit_bytes += strings[name]
        credit_seq.append((credit_at[name], dur))
    assert tbl[-1] == ('byte', 0xfe)
    pose_rows, at = [], 0
    for x0, y0, w, h, t in poses:
        pose_rows.append('{ %d, %d, %d, %d }' % (x0, y0, (w - 1) << 2 | (h - 1), at)); at += w * h
    anim_rows = ['{ %s }' % ', '.join('{ %d, %d }' % (255 if p is None else p, d) for p, d in a) for a in anims]
    alen = max(len(a) for a in anims)
    from colorconv import cie94_sq, show
    all3 = np.array([show(g) for g in GEN], float)
    hz_cols = []
    def hz(g):
        if g not in hz_cols: hz_cols.append(g)
        return hz_cols.index(g) + 1
    hz_luts = []
    for lv in range(1, 5):
        pr = [(0, 0)]
        for g in cols:
            if g in HAZE_SNOW: pr.append(tuple(hz(q) for q in HAZE_SNOW[g][lv - 1])); continue
            src = [i for i in md if md[i] == g]
            c = np.average([c5[i] for i in src], axis=0, weights=[n_px[list(used).index(i)] for i in src])
            c = np.maximum(c - lv * grey[0] / 4, 0) * 255 / 31
            pr.append((hz(GEN[int(cie94_sq(c, all3).argmin())]),) * 2)
        pr += [(0, 0)] * (16 - len(pr))
        for odd in (0, 1): hz_luts += [pr[v >> 4][odd] << 4 | pr[v & 15][1 - odd] for v in range(256)]
    assert len(hz_cols) <= 15, hz_cols
    hz_pal = [0] + [to5(g) for g in hz_cols] + [0] * (15 - len(hz_cols))
    band_c0, band_nc = [], []
    for ab in band_a:
        X = ((ab * (np.arange(256) - 128)) >> 8) + 256
        c0 = int(X.min()) >> 3
        assert X.max() - c0 * 8 < 256
        band_c0.append(c0); band_nc.append((int(X.max()) >> 3) - c0 + 1)
    map_ap = pack(bytes(int(v) for v in tmap)); load_b = bytes(town_map) + bytes(font_tiles); load_ap = pack(load_b)
    assert unpack(map_ap) == bytes(int(v) for v in tmap) and unpack(load_ap) == load_b and len(town_map) == len(trows) * 32
    c = ['',
         '#include "march_data.h"',
         'const u8 march_tile_px[%d] = {\n%s\n};' % (len(uniq) * 64, words([v for t in uniq for v in t], 32, '%d')),
         'const u8 march_band_c0[MARCH_BANDS] = { %s };' % ', '.join(map(str, band_c0)),
         'const u8 march_band_nc[MARCH_BANDS] = { %s };' % ', '.join(map(str, band_nc)),
         'const u8 march_map_ap[%d] = {\n%s\n};' % (len(map_ap), words(map_ap, 32, '%d')),
         'const u8 march_load_ap[%d] = {\n%s\n};' % (len(load_ap), words(load_ap, 32, '%d')),
         'const u8 march_haze_lut[2048] = {' + chr(10) + words(hz_luts, 16, '0x%02X') + chr(10) + '};',
         'const u8 march_haze_lv[MARCH_HAZE] = { %s };' % ', '.join(str(v - 1) for v in levels[:nh]),
         'const u16 march_haze_pal[16] = {\n%s\n};' % words(hz_pal, 16, '0x%04X'),
         'const u16 march_pal[16] = {\n%s\n};' % words(snes, 16, '0x%04X'),
         c_tile_blocks('march_town_tiles', b''.join(town_tiles))[0],
         'const u16 march_town_pal[32] = {\n%s\n};' % words(town_pal, 16, '0x%04X'),
         c_tile_blocks('march_spr_tiles', bytes(spr_tiles))[0],
         'const MarchPose march_poses[%d] = {\n    %s\n};' % (len(poses), ',\n    '.join(pose_rows)),
         'const u8 march_anims[6][%d][2] = {\n    %s\n};' % (alen, ',\n    '.join(anim_rows)),
         'const u16 march_spr_pal[16] = {\n%s\n};' % words(spr_pal, 16, '0x%04X'),
         'const u8 march_snow[%d] = {\n%s\n};' % (sum(map(len, snow_lists)), words(sum(snow_lists, []), 32, '%d')),
         'const u8 march_snow_at[8] = { %s };' % ', '.join(str(sum(map(len, snow_lists[:k]))) for k in range(8)),
         'const u16 march_font_pal[16] = {\n%s\n};' % words(font_pal, 16, '0x%04X'),
         'const u8 march_credit_text[%d] = {\n%s\n};' % (len(credit_bytes), words(credit_bytes, 32, '%d')),
         'const u16 march_credits[%d][2] = {\n%s\n};' % (len(credit_seq), words(['{ %d, %d }' % c for c in credit_seq], 8, '%s')),
         'const u8 march_line_band[%d] = {\n%s\n};' % (224 - GROUND, words(band.tolist(), 32, '%d')),
         'const s8 march_line_off[%d] = {\n%s\n};' % (224 - GROUND, words(off.tolist(), 32, '%d')),
         'const u8 march_band_a[MARCH_BANDS] = { %s };' % ', '.join(map(str, band_a)),
         'const u8 march_band_n[MARCH_BANDS] = { %s };' % ', '.join(map(str, band_n)),
         'const u8 march_band_base[MARCH_BANDS] = { %s };' % ', '.join(map(str, band_base))]
    h = ['#pragma once', '#include <genesis.h>',
         '',
         '#define MARCH_GROUND %d' % GROUND,
         '#define MARCH_BANDS %d' % BANDS,
         '#define MARCH_RING %d' % base,
         'extern const u8 march_tile_px[];',
         'extern const u8 march_band_c0[MARCH_BANDS];',
         'extern const u8 march_band_nc[MARCH_BANDS];',
         'extern const u8 march_map_ap[];',
         '',
         'extern const u8 march_load_ap[];',
         '#define MARCH_LOAD_FONT (MARCH_TOWN_ROWS * 32)',
         'extern const u16 march_pal[16];',
         '#define MARCH_HAZE %d' % nh,
         'extern const u8 march_haze_lut[];',
         'extern const u8 march_haze_lv[MARCH_HAZE];',
         'extern const u16 march_haze_pal[16];',
         '#define MARCH_HAZE_ROWS %d' % haze_rows,
         '#define MARCH_TOWN_ROW %d' % trows[0],
         '#define MARCH_TOWN_ROWS %d' % len(trows),
         '#define MARCH_TOWN_TILES %d' % len(town_tiles),
         'extern const u8 *const march_town_tiles[];',
         'extern const u16 march_town_pal[32];',
         'typedef struct { s8 dx, dy; u8 size; u16 tile; } MarchPose;',
         '#define MARCH_SPR_TILES %d' % (len(spr_tiles) // 32),
         '#define MARCH_ANIM_LEN %d' % alen,
         'extern const u8 *const march_spr_tiles[];',
         'extern const MarchPose march_poses[];',
         'extern const u8 march_anims[6][MARCH_ANIM_LEN][2];'
         '',
         'extern const u16 march_spr_pal[16];',
         '#define MARCH_SNOW_TILE (MARCH_SPR_TILES - 4)',
         'extern const u8 march_snow[];',
         'extern const u8 march_snow_at[8];',
         '#define MARCH_COLS %d' % (len(cols) + 1),
         '#define MARCH_FONT_TILES %d' % (len(font_tiles) // 32),
         'extern const u16 march_font_pal[16];',
         'extern const u8 march_credit_text[];',
         '#define MARCH_CREDITS %d' % len(credit_seq),
         'extern const u16 march_credits[MARCH_CREDITS][2];',
         'extern const u8 march_line_band[224 - MARCH_GROUND];',
         'extern const s8 march_line_off[224 - MARCH_GROUND];',
         'extern const u8 march_band_a[MARCH_BANDS];',
         'extern const u8 march_band_n[MARCH_BANDS];',
         'extern const u8 march_band_base[MARCH_BANDS];']
    open(os.path.join(out, 'march_data.c'), 'w').write(to_page('\n'.join(c) + '\n', 11))
    open(os.path.join(out, 'march_data.h'), 'w').write('\n'.join(h) + '\n')
    vprint('march: %d tiles, %d colours, ring %d lines, A %s, %d bytes of data; the haze up to step %d, on %d bands; '
          'town %d tiles' % (len(uniq), len(cols), base, band_a, len(uniq) * 128 + 4096 + 32 + 280 + 48 + BANDS * 5,
                              max(levels), nh, len(town_tiles)))
if __name__ == '__main__':
    import colorconv
    with colorconv.even_steps():
        main(sys.argv[1])
