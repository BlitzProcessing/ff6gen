import os, re, sys
from collections import Counter
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
sys.path.insert(0, os.path.join(HERE, '..', 'gfx'))
from log import vprint
from snesgfx import decode_4bpp_tile, pack_md_tile
import colorconv as cc
def main(disasm, out, rom=None):
    g = os.path.join(disasm, 'assets', 'gfx')
    anim = open(os.path.join(g, 'world_anim_sprite.4bpp'), 'rb').read()
    air = open(os.path.join(g, 'airship1.4bpp'), 'rb').read()
    misc = open(os.path.join(g, 'world_misc_sprite.4bpp'), 'rb').read()
    vram = anim + bytes(0x800 - len(anim)) + air + bytes(0x800) + misc
    assert len(anim) <= 0x800 and len(air) == 0x1800
    spal = open(os.path.join(g, 'world_1_sprite.pal'), 'rb').read()
    spal = spal[:32] + spal[:32] + spal[64:]
    def rgb(p, i):
        w = spal[p * 32 + 2 * i] | spal[p * 32 + 2 * i + 1] << 8
        return tuple((w >> s & 31) * 255 // 31 for s in (0, 5, 10))
    src = open(os.path.join(disasm, 'src', 'world', 'world_anim.asm')).read()
    def frame(n):
        body = src[src.index('WorldAnimSprite_%02x:' % n):]
        body = body[body.index('.byte'):]
        cnt = int(re.match(r'\.byte\s+(\d+)', body).group(1))
        return [tuple(int(v, 16) for v in r) for r in
                re.findall(r'\.byte\s+\$(\w\w),\$(\w\w),\$(\w\w),\$(\w\w)', body)[:cnt]]
    def image(n, x0, y0, w, h, pal):
        img = [[0] * w for _ in range(h)]
        for x, y, t, a in frame(n):
            sx = (x - 256 if x > 127 else x) - x0
            sy = (y - 256 if y > 127 else y) - y0
            assert (a >> 1) & 7 == pal, (n, a)
            tile = t | (a & 1) << 8
            px = decode_4bpp_tile(vram[tile * 32:tile * 32 + 32])
            for yy in range(8):
                for xx in range(8):
                    v = px[7 - yy if a & 0x80 else yy][7 - xx if a & 0x40 else xx]
                    if v and 0 <= sx + xx < w and 0 <= sy + yy < h: img[sy + yy][sx + xx] = v
        return img
    def cut(img, cw, ch, cx0=0):
        return [[row[8 * cx:8 * cx + 8] for row in img[8 * cy:8 * cy + 8]] for cx in range(cx0, cx0 + cw) for cy in range(ch)]
    shadow = []
    for t0 in range(0x24, 0x30, 2):
        for q in (0, 16, 1, 17):
            shadow.append(decode_4bpp_tile(vram[(t0 + q) * 32:(t0 + q) * 32 + 32]))
    park = [image(n, -10, -19, 40, 24, 1) for n in (0x47, 0x4D)]
    PARK_FR = [(0x47, -10, -19, 5, 3), (0x4D, -10, -19, 5, 3), (0x45, -9, -12, 4, 2), (0x46, -8, -16, 5, 3),
               (0x48, -16, -24, 6, 4)]
    depth = [image(n, x0, y0, 8 * w, 8 * h, 1) for n, x0, y0, w, h in PARK_FR[2:]]
    use = Counter(v for im in park + depth for r in im for v in r if v)
    from march import lab
    from colorconv import DAC
    def glab(w): return lab([DAC[w >> 1 & 7], DAC[w >> 5 & 7], DAC[w >> 9 & 7]])
    fixed = [0x222, 0x444, 0x888, 0xCCC]
    src_lab = {i: lab(rgb(1, i)) for i in use}
    every = [b << 9 | gg << 5 | r << 1 for r in range(8) for gg in range(8) for b in range(8)]
    elab = {w: glab(w) for w in every}
    def d2(a, b): return float(sum((p - q) ** 2 for p, q in zip(a, b)))
    import math
    def d2(a, b):
        dc = math.hypot(a[1], a[2]) - math.hypot(b[1], b[2])
        dh2 = max(0.0, (a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2 - dc * dc)
        return (a[0] - b[0]) ** 2 + dc * dc + 4 * dh2
    dist = {(i, w): d2(src_lab[i], elab[w]) for i in use for w in every}
    base = {i: min(dist[i, w] for w in fixed) for i in use}
    def err(cols): return sum(n * min([base[i]] + [dist[i, w] for w in cols]) for i, n in use.items())
    a = min(every, key=lambda w: err([w]))
    b = min(every, key=lambda w: err([a, w]))
    a = min(every, key=lambda w: err([w, b]))
    pal3 = fixed + [a, b]
    remap = {i: 3 + min(range(6), key=lambda k: dist[i, pal3[k]]) for i in use}
    park_tiles, park_fr = [], []
    for im, (n, x0, y0, w, h) in zip(park + depth, PARK_FR):
        im = [[remap[v] if v else 0 for v in r] for r in im]
        park_fr.append((len(park_tiles), w, h, x0, y0))
        park_tiles += cut(im, min(w, 4), h) + (cut(im, w - 4, h, 4) if w > 4 else [])
    side_tiles = []
    for im in park:
        side_tiles += cut(im, 4, 3) + cut(im, 1, 3, 4)
    side_pal = [0] + [cc.md_word(cc.nearest(rgb(1, i))) for i in range(1, 16)]
    dirs = [image(n, -12, -16, 24, 32, 0) for n in range(0x07, 0x0D)]
    MID = {
    10: "3222333",
    11: "3233332",
    12: "2333322",
    13: "2222221",
    14: "dd22221",
    15: "2ddd21d",
    16: "122dd9e",
    17: "2111d1d",
    18: "2111111",
    19: "2112221",
    20: "2211111",
    21: "22d1111",
    22: "e291141",
    23: "f921151",
    24: "9115611",
    25: "1161119",
    26: "2171199",
    27: "2111d98",
    28: "6111d98",
    29: "..111d9",
    30: "...11d9",
    31: "....111",
    }
    def front(n):
        im = [[2 if v in (0xB, 0xC) else v for v in r] for r in image(n, -12, -16, 24, 32, 0)]
        for y, row in MID.items():
            for i, c in enumerate(row):
                im[y][5 + i] = im[y][18 - i] = int(c, 16) if c != '.' else 0
        return im
    dirs += [front(0x01), front(0x02)]
    dir_tiles = [t for f in dirs for t in cut(f, 3, 4)]
    def se(n):
        sd = [r[::-1] for r in image(n, -10, -19, 40, 24, 1)]
        out = [[0] * 32 for _ in range(32)]
        for y in range(32):
            for x in range(30):
                Y = y - x // 4
                if 0 <= Y < 24: out[y][x] = sd[Y][x * 4 // 3]
        for y in range(32):
            for x in range(1, 31):
                if not out[y][x] and out[y][x - 1] and out[y][x + 1]: out[y][x] = 1
        return out
    se_tiles = [t for n in (0x47, 0x4D) for t in cut(se(n), 4, 4)]
    smoke = [image(n, -8, -8, 16, 16, 2) for n in range(0x5B, 0x5F)]
    used_fly = {v for im in park for r in im for v in r} | {v for t in shadow for r in t for v in r}
    free = [i for i in range(1, 16) if i not in used_fly]
    s_use = sorted(Counter(v for im in smoke for r in im for v in r if v).items(), key=lambda kv: -kv[1])
    s_pal = list(side_pal)
    s_map = {}
    for i, n in s_use:
        w = cc.md_word(cc.nearest(rgb(6, i)))
        if free:
            k = free.pop(0); s_pal[k] = w; s_map[i] = k
        else:
            s_map[i] = min(range(1, 16), key=lambda k: sum((((s_pal[k] >> s) & 7) - ((w >> s) & 7)) ** 2 for s in (1, 5, 9)))
    smoke_tiles = [t for im in smoke for t in cut([[s_map[v] if v else 0 for v in r] for r in im], 2, 2)]
    vprint('airship smoke: colours %s -> PAL2 %s; free entries left %s' % ([i for i, _ in s_use], s_map, free))
    SMOKE_N, CRASH_N = 512, 320
    smoke_j, smoke_v, crash_r = [0] * SMOKE_N, [0] * SMOKE_N, [0] * CRASH_N
    if rom:
        r = open(rom, 'rb').read()
        if len(r) % 0x8000 == 0x200: r = r[0x200:]
        at = lambda bank, a: r[(bank - 0xC0) * 0x10000 + a]
        for k in range(SMOKE_N):
            x = 2 * k
            smoke_j[k] = (at(0xC5, x) & 3) | (at(0xC5, x + 1) & 3) << 2 | (at(0xC2, x) >= 0x20) << 4 | (at(0xEE, x) & 3) << 5
            smoke_v[k] = 0x100 - ((at(0xC1, x) | at(0xC1, x + 1) << 8) & 0x1FF)
        for k in range(CRASH_N): crash_r[k] = at(0xE0, 2 * k) & 3

    spr = open(os.path.join(disasm, 'src', 'world', 'sprite.asm')).read()
    body = spr[spr.index('_ee4952:'):]
    body = body[:body.index('; ----')]
    park_line = [int(v, 16) for v in re.findall(r'\$(\w\w)', body)]
    assert len(park_line) == 0xb2, len(park_line)
    P11 = '__attribute__((aligned(2), section(".page11")))'
    def arr(name, tiles):
        data = b''.join(pack_md_tile(t) for t in tiles)
        return 'const u32 %s[%d] = {\n%s\n};' % (name, len(data) // 4, ',\n'.join(
            '    ' + ', '.join('0x%08X' % int.from_bytes(data[i + 4 * k:i + 4 * k + 4], 'big') for k in range(8))
            for i in range(0, len(data), 32)))
    c = ['',
         '#include "airship_data.h"',
         arr('air_side_tiles', side_tiles), arr('air_dir_tiles', dir_tiles), arr('air_se_tiles', se_tiles), arr('air_shadow_tiles', shadow), arr('air_park_tiles', park_tiles),
         'const u16 air_side_pal[16] = { %s };' % ', '.join('0x%03X' % v for v in side_pal),
         'const u16 air_park_pal[2] = { 0x%03X, 0x%03X };' % (a, b),
         'const AirFrame air_park_fr[5] = { %s };' % ', '.join('{ %d, %d, %d, %d, %d }' % f for f in park_fr),
         'const u8 air_park_line[%d] = { %s };' % (len(park_line), ', '.join(map(str, park_line))),
         '',
         arr('air_smoke_tiles', smoke_tiles).replace(' = {', ' ' + P11 + ' = {', 1),
         'const u16 air_smoke_pal[16] %s = { %s };' % (P11, ', '.join('0x%03X' % v for v in s_pal)),
         'const u8 air_smoke_j[%d] %s = { %s };' % (SMOKE_N, P11, ', '.join(map(str, smoke_j))),
         'const s16 air_smoke_v[%d] %s = { %s };' % (SMOKE_N, P11, ', '.join(map(str, smoke_v))),
         'const u8 air_crash_r[%d] %s = { %s };' % (CRASH_N, P11, ', '.join(map(str, crash_r)))]
    h = ['#pragma once', '#include <genesis.h>',
         '',
         'extern const u32 air_side_tiles[2 * 15 * 8];',
         'extern const u32 air_se_tiles[2 * 16 * 8];',
         'extern const u32 air_dir_tiles[8 * 12 * 8];',
         'extern const u32 air_shadow_tiles[6 * 4 * 8];',
         '#define AIR_PARK_NTILES %d' % len(park_tiles),
         'extern const u32 air_park_tiles[AIR_PARK_NTILES * 8];',
         '',
         'typedef struct { u8 t, w, h; s8 x0, y0; } AirFrame;',
         'extern const AirFrame air_park_fr[5];',
         'extern const u8 air_park_line[0xb2];',
         'extern const u16 air_side_pal[16];',
         'extern const u16 air_park_pal[2];',
         'extern const u32 air_smoke_tiles[4 * 4 * 8];',
         'extern const u16 air_smoke_pal[16];',
         '#define AIR_SMOKE_N %d' % SMOKE_N,
         'extern const u8 air_smoke_j[AIR_SMOKE_N];',
         'extern const s16 air_smoke_v[AIR_SMOKE_N];',
         '#define AIR_CRASH_N %d' % CRASH_N,
         'extern const u8 air_crash_r[AIR_CRASH_N];']
    open(os.path.join(out, 'airship_data.c'), 'w').write('\n'.join(c) + '\n')
    open(os.path.join(out, 'airship_data.h'), 'w').write('\n'.join(h) + '\n')
    vprint('airship: %d flying tiles, %d shadow, %d parked; parked PAL3 7-8 %03X %03X (error %d); flying %s' % (
        len(side_tiles), len(shadow), len(park_tiles), a, b, err([a, b]), ' '.join('%03X' % v for v in side_pal)))
    return park, remap, pal3, side_pal
if __name__ == '__main__':
    main(*sys.argv[1:4])
