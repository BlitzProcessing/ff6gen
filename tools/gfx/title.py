import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import io, os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..'))
from aplib import c_tile_blocks
from cdedupe import to_page
import numpy as np
import title_ppu
from PIL import Image
COPY_Y0 = 150
BLANK_FROM = 172
FIRE_ROWS = (7, 16)
import colorconv as cc
_md = {}
def md(c):
    k = tuple(int(v) for v in c)
    if k not in _md: _md[k] = tuple(cc.nearest(k))
    return _md[k]
def reduce(px, n):
    cols = sorted(set(px), key=lambda c: -px.count(c))
    if len(cols) > n:
        q = Image.new('RGB', (len(px), 1)); q.putdata([tuple(v * 36 for v in c) for c in px])
        q = q.quantize(n, dither=Image.Dither.NONE)
        pal = q.getpalette()[:n * 3]
        px = [md(pal[i * 3:i * 3 + 3]) for i in q.get_flattened_data()] if hasattr(q, 'get_flattened_data') \
            else [md(pal[i * 3:i * 3 + 3]) for i in q.getdata()]
        cols = sorted(set(px), key=lambda c: -px.count(c))[:n]
    near = {}
    for c in set(px):
        near[c] = c if c in cols else min(cols, key=lambda k: sum((a - b) ** 2 for a, b in zip(c, k)))
    return cols, [near[c] for c in px]

def flips(t):
    h = bytes(t[y * 8 + 7 - x] for y in range(8) for x in range(8))
    v = bytes(t[(7 - y) * 8 + x] for y in range(8) for x in range(8))
    hv = bytes(t[(7 - y) * 8 + 7 - x] for y in range(8) for x in range(8))
    return ((t, 0), (h, 0x800), (v, 0x1000), (hv, 0x1800))
def tiles_of(ind, w, rows, cols, tiles, seen):
    tmap = []
    for ty in rows:
        for tx in cols:
            t = bytes(ind[(ty * 8 + y) * w + tx * 8 + x] for y in range(8) for x in range(8))
            for f, bits in flips(t):
                if f in seen:
                    tmap.append(seen[f] | bits)
                    break
            else:
                seen[t] = len(tiles); tiles.append(t)
                tmap.append(seen[t])
    return tmap

def tiles_masked(ind, care, w, rows, cols):
    tiles, masks, tmap = [], [], []
    def flip(t, bits):
        return [t[(7 - y if bits & 0x1000 else y) * 8 + (7 - x if bits & 0x800 else x)] for y in range(8) for x in range(8)]
    for ty in rows:
        for tx in cols:
            at = [(ty * 8 + y) * w + tx * 8 + x for y in range(8) for x in range(8)]
            t, m = [ind[i] for i in at], [care[i] for i in at]
            if not any(m): t, m = [0] * 64, [True] * 64
            for k in range(len(tiles)):
                for bits in (0, 0x800, 0x1000, 0x1800):
                    e, em = flip(tiles[k], bits), flip(masks[k], bits)
                    if all(not (m[i] and em[i]) or t[i] == e[i] for i in range(64)):
                        for i in range(64):
                            if m[i] and not em[i]: e[i], em[i] = t[i], True
                        tiles[k], masks[k] = flip(e, bits), flip(em, bits)
                        tmap.append(k | bits)
                        break
                else:
                    continue
                break
            else:
                tiles.append(t); masks.append(m); tmap.append(len(tiles) - 1)
    return [bytes(t) for t in tiles], tmap
def words_of(tiles):
    words = []
    for t in tiles:
        for y in range(8):
            v = 0
            for x in range(8): v = v << 4 | t[y * 8 + x]
            words.append(v)
    return words
def gen_pal(cols):
    return ','.join('0x%03x' % (b << 9 | g << 5 | r << 1) for r, g, b in cols)
def main():
    disasm, out = sys.argv[1], sys.argv[2]

    p = title_ppu.title_ppu(disasm, phase=None)
    frame = p.render()
    src = p.src
    bg = md(frame[0, 0])
    frame[BLANK_FROM:] = frame[0, 0]
    src[BLANK_FROM:] = 5
    fire_px = (src == 1) | (src == 2)
    px = [md(c) for c in frame.reshape(-1, 3)]
    opaque = [c for c, f, s in zip(px, fire_px.ravel(), src.ravel()) if not f and s != 5]
    cols, near = reduce(opaque, 14)
    pal_a = [bg] + [bg] + [c for c in cols if c != bg][:14]
    it = iter(near)
    ind = []
    for c, f, s in zip(px, fire_px.ravel(), src.ravel()):
        if f or s == 5: ind.append(0); continue
        c = next(it)
        ind.append(1 if c == bg else pal_a.index(c) if c in pal_a else
                   min(range(1, 16), key=lambda i: sum((a - b) ** 2 for a, b in zip(c, pal_a[i]))))
    qf = title_ppu.title_ppu(disasm, phase=None)
    qf.w = 272
    qf.hofs = [np.full(224, -8 if n in (1, 2) else 0, int) for n in range(4)]
    qf.vofs = [np.zeros(224, int) for _ in range(4)]
    qf.tm, qf.oam = 0x06, None
    qf.render()
    has_fire = qf.src != 5
    for y in range(224):
        band = FIRE_ROWS[0] * 8 <= y < FIRE_ROWS[1] * 8
        for x in range(256):
            if ind[y * 256 + x] == 1 and not (band and has_fire[y, x + 4:x + 13].any()):
                ind[y * 256 + x] = 0
    copy0, copy = len(pal_a), {}
    for y in range(COPY_Y0, BLANK_FROM):
        for x in range(256):
            v = ind[y * 256 + x]
            if v > 1:
                if v not in copy: copy[v] = len(pal_a); pal_a.append(pal_a[v])
                ind[y * 256 + x] = copy[v]
    assert len(pal_a) <= 16
    tiles, seen = [bytes(64)], {bytes(64): 0}
    tmap = tiles_of(ind, 256, range(28), range(32), tiles, seen)
    q = title_ppu.title_ppu(disasm, phase=None)
    q.w = 272
    q.hofs = [np.full(224, -8 if n in (1, 2) else 0, int) for n in range(4)]
    q.vofs = [np.zeros(224, int) for _ in range(4)]
    q.tm, q.oam = 0x06, None
    fire = q.render()
    rows = range(*FIRE_ROWS)
    fpx = [md(c) if q.src[y, x] != 5 else None for y in range(224) for x, c in enumerate(fire[y])]
    used = [c for y in rows for c in fpx[(y * 8) * 272:(y * 8 + 8) * 272] if c]
    cols_b, _ = reduce(used, 15)
    pal_b = [bg] + cols_b
    def near_b(c):
        if c is None: return 0
        return min(range(1, len(pal_b)), key=lambda i: sum((a - b) ** 2 for a, b in zip(c, pal_b[i])))
    cache = {}
    find = [0 if c is None else cache.setdefault(c, near_b(c)) for c in fpx]
    LOGO_TOP, LOGO_END = 63, 126
    seen_open = np.zeros(256, bool)
    care = [False] * (224 * 272)
    for y in range(FIRE_ROWS[0] * 8, FIRE_ROWS[1] * 8):
        offs = range(-3, 5) if 64 <= y < 112 else (0,)
        line_open = np.array([ind[y * 256 + x] == 0 for x in range(256)])
        if LOGO_TOP <= y < LOGO_END: seen_open |= line_open
        open_ = seen_open | line_open if LOGO_TOP <= y < LOGO_END else line_open
        for fx in range(272):
            for o in offs:
                sx = fx - 8 + o
                if 0 <= sx < 256 and open_[sx]:
                    care[y * 272 + fx] = True
                    break
    ftiles, fmap = tiles_masked(find, care, 272, rows, range(34))
    flames = title_ppu.asm_tables(os.path.join(disasm, 'src/cutscene/cutscene_main.asm'))['FlamesPal'][:16]
    qk = title_ppu.title_ppu(disasm, phase=None)
    qk.w, qk.hofs, qk.vofs, qk.tm, qk.oam = q.w, q.hofs, q.vofs, q.tm, None
    cur = [0] * 16
    fade = []
    for k in range(31):
        for i in range(1, 16): qk.cgram[i] = cur[i]
        img = qk.render()
        acc = np.zeros((len(pal_b), 3)); cnt = np.zeros(len(pal_b))
        for y in range(FIRE_ROWS[0] * 8, FIRE_ROWS[1] * 8):
            for x in range(272):
                i = find[y * 272 + x]
                if i and care[y * 272 + x]: acc[i] += img[y, x]; cnt[i] += 1
        fade.append([bg] + [md(acc[i] / cnt[i]) if cnt[i] else bg for i in range(1, len(pal_b))])
        left = 31 - k
        for i in range(16):
            o = 0
            for s in (0, 5, 10):
                v, t = cur[i] >> s & 31, flames[i] >> s & 31
                if t < v: v -= 1
                elif t > v and t - v >= left: v += 1
                o |= v << s
            cur[i] = o
    fade.append(pal_b)
    wave = title_ppu.sine_tbl8(disasm)
    f = io.StringIO()
    f.write('\n#include "title_gfx.h"\n')
    f.write('const u16 title_pal[16] = {%s};\n' % gen_pal(pal_a + [bg] * (16 - len(pal_a))))
    f.write('const u16 fire_pal[16] = {%s};\n' % gen_pal(pal_b + [bg] * (16 - len(pal_b))))
    f.write('const u16 fire_fade[32][16] = {\n%s};\n' % ''.join('{%s},\n' % gen_pal(p + [bg] * (16 - len(p))) for p in fade))
    for name, t, m, w in (('title', tiles, tmap, 32), ('fire', ftiles, fmap, 34)):
        words = words_of(t)
        f.write(c_tile_blocks('%s_tiles' % name, struct.pack('>%dI' % len(words), *words))[0])
        f.write('const u16 %s_map[%d] = {\n' % (name, len(m)))
        for i in range(0, len(m), w): f.write(','.join(str(v) for v in m[i:i + w]) + ',\n')
        f.write('};\n')
    f.write('const s8 title_wave[256] = {%s};\n' % ','.join(str(v) for v in wave))
    open(os.path.join(out, 'title_gfx.c'), 'w').write(to_page(f.getvalue(), 11, ('title_wave',)))
    with open(os.path.join(out, 'title_gfx.h'), 'w') as f:
        f.write('#pragma once\n#include <genesis.h>\n#define TITLE_NTILES %d\n#define FIRE_NTILES %d\n'
                '#define FIRE_ROW0 %d\n#define FIRE_ROWS %d\n#define FIRE_COLS 34\n'
                '#define TITLE_COPY0 %d\n#define TITLE_COPYN %d\n'
                'extern const u16 title_pal[16], fire_pal[16];\n'
                'extern const u16 fire_fade[32][16];\n'
                'extern const u8 *const title_tiles[], *const fire_tiles[];\n'
                'extern const u16 title_map[32 * 28], fire_map[];\n'
                'extern const s8 title_wave[256];\n'
                % (len(tiles), len(ftiles), FIRE_ROWS[0], FIRE_ROWS[1] - FIRE_ROWS[0], copy0, len(copy)))
    vprint('plane A %d tiles, %d colours; fire %d tiles, %d colours' % (len(tiles), len(pal_a), len(ftiles), len(pal_b)))
    prev = np.zeros((224, 256, 3), np.uint8)
    for i, v in enumerate(ind):
        y, x = divmod(i, 256)
        if v: prev[y, x] = [k * 36 for k in pal_a[v]]
        elif FIRE_ROWS[0] * 8 <= y < FIRE_ROWS[1] * 8 and find[y * 272 + x + 8]:
            prev[y, x] = [k * 36 for k in pal_b[find[y * 272 + x + 8]]]
        else: prev[y, x] = [k * 36 for k in bg]
    os.makedirs(os.path.join(HERE, '..', '..', 'out'), exist_ok=True)
    Image.fromarray(prev).save(os.path.join(HERE, '..', '..', 'out', 'title_preview.png'))
if __name__ == '__main__':
    main()
