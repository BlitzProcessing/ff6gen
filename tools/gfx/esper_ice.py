import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'map'))
from ff6map import FF6Data
from render import layer_indices
from snesgfx import decode_4bpp_tile
SCENES = {0x2A: (86, 7), 0x17: (8, 11)}
ICE_DX, ICE_DY = -4, -24
W, H = 40, 64
EX, EY = -ICE_DX, -ICE_DY
def bgr5(c):
    return np.array([c & 31, (c >> 5) & 31, (c >> 10) & 31], np.int32)
def snes_region(disasm, mid=0x2A):

    d = FF6Data(disasm)
    m = d.load(mid)
    X0, Y0 = SCENES[mid][0] * 16 + 8 + ICE_DX, SCENES[mid][1] * 16 - 8 + ICE_DY
    lay = {bg: layer_indices(m, bg) for bg in range(3) if m.layers[bg]}
    pal = np.array([bgr5(c) for c in m.colors], np.int32)
    sub = np.tile(pal[0], (H, W, 1))
    sl = (slice(Y0, Y0 + H), slice(X0, X0 + W))
    for bg, p in ((1, False), (0, False), (1, True), (0, True)):
        if bg not in lay: continue
        idx, pri = lay[bg][0][sl], lay[bg][1][sl]
        mk = (idx != 0) & (pri == p)
        sub[mk] = pal[idx[mk]]
    gfx = open(os.path.join(disasm, 'assets/gfx/map_sprite_gfx/tritoch.4bpp'), 'rb').read()
    sp = open(os.path.join(disasm, 'assets/gfx/map_sprite_pal/terra.pal'), 'rb').read()
    spal = np.array([bgr5(int.from_bytes(sp[i:i + 2], 'little')) for i in range(0, 32, 2)], np.int32)
    spr = np.zeros((32, 32), np.uint8)
    for k in range(16):
        spr[(k >> 2) * 8:(k >> 2) * 8 + 8, (k & 3) * 8:(k & 3) * 8 + 8] = np.array(decode_4bpp_tile(gfx[k * 32:k * 32 + 32])).reshape(8, 8)
    ex, ey = EX, EY
    esper = np.zeros((H, W), bool)
    for y in range(32):
        for x in range(32):
            if spr[y, x] and 0 <= ey + y < H and 0 <= ex + x < W:
                sub[ey + y, ex + x] = spal[spr[y, x]]
                esper[ey + y, ex + x] = True
    out = sub.copy()
    ice = np.zeros((H, W), bool)
    if 2 in lay:
        idx = lay[2][0][sl]
        ice = idx != 0
        out[ice] = (pal[idx[ice]] + sub[ice]) >> 1
    return out, ice, esper, sub
def to8(a):
    return (a * 255 // 31).astype(np.uint8)
def bake(disasm, mid):

    from snesgfx import pack_md_tile
    import colorconv as cc
    rgb, ice, esper, _ = snes_region(disasm, mid)
    ex, ey = EX, EY
    groups = {}
    for y in range(32):
        for x in range(32):
            if esper[ey + y, ex + x]: groups.setdefault(tuple(int(v) for v in to8(rgb[ey + y, ex + x])), []).append((y, x))
    g = [(np.array(k, float), v) for k, v in sorted(groups.items())]
    def cost(a, b):
        m = (a[0] * len(a[1]) + b[0] * len(b[1])) / (len(a[1]) + len(b[1]))
        return len(a[1]) * cc.cie94_sq(a[0], m) + len(b[1]) * cc.cie94_sq(b[0], m)
    n0 = len(g)
    while len(g) > 15:
        k, l = min(((k, l) for k in range(len(g)) for l in range(k)), key=lambda q: (cost(g[q[0]], g[q[1]]), q))
        a, b = g[k], g[l]
        n = len(a[1]) + len(b[1])
        g[k] = ((a[0] * len(a[1]) + b[0] * len(b[1])) / n, a[1] + b[1])
        del g[l]
    px = np.zeros((32, 32), int)
    for v, (_, pts) in enumerate(g):
        for y, x in pts: px[y, x] = v + 1
    tiles = b''.join(pack_md_tile(px[(k >> 2) * 8:(k >> 2) * 8 + 8, (k & 3) * 8:(k & 3) * 8 + 8].tolist())
                     for k in range(16))
    vprint('esper_ice: map 0x%02x, %d px, %d colours -> %d' % (mid, sum(len(v) for _, v in g), n0, len(g)))
    return tiles, [(0, 0, 0)] + [tuple(int(round(v)) for v in q) for q, _ in g] + [(0, 0, 0)] * (15 - len(g))
ICE_TILES = 40
def ice_sprite(disasm, mid, pools):
    import colorconv as cc
    from snesgfx import pack_md_tile
    rgb, ice, esper, _ = snes_region(disasm, mid)
    show = ice & ~esper
    pts = [(y, x) for y, x in zip(*np.nonzero(show))]
    prgb = np.array([to8(rgb[y, x]) for y, x in pts], float)
    best = None
    for line, ents in sorted(pools.items()):
        cols = np.array([cc.show(((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7)) for _, w in ents], float)
        d = cc.cie94_sq(prgb[:, None], cols[None])
        e = float(np.sqrt(d.min(1)).sum())
        if best is None or e < best[0]: best = (e, line, np.array([j for j, _ in ents])[d.argmin(1)])
    e, line, idx = best
    px = np.zeros((H, W), np.uint8)
    for (y, x), v in zip(pts, idx): px[y, x] = v
    def tile(tx, ty): return pack_md_tile(px[ty * 8:ty * 8 + 8, tx * 8:tx * 8 + 8].tolist())
    out = b''
    for half in (0, 4):
        out += b''.join(tile(tx, half + ty) for tx in range(4) for ty in range(4))
        out += b''.join(tile(4, half + ty) for ty in range(4))
    vprint('esper_ice: map 0x%02x, the ice over the floor, %d px in PAL%d, mean CIE94 error %.1f' % (mid, len(pts), line, e / len(pts)))
    return out, line
if __name__ == '__main__':
    disasm, out_dir = sys.argv[1], sys.argv[2]
    rgb, ice, esper, sub = snes_region(disasm)
    Image.fromarray(to8(rgb)).resize((W * 4, H * 4), Image.NEAREST).save(os.path.join(out_dir, 'esper_ice_full.png'))
    Image.fromarray(to8(sub)).resize((W * 4, H * 4), Image.NEAREST).save(os.path.join(out_dir, 'esper_ice_noice.png'))
    vis = ice | esper
    cols = {tuple(c) for c in rgb[vis].tolist()}
    vprint('ice px %d, esper px %d, baked px %d, colours %d' % (ice.sum(), esper.sum(), vis.sum(), len(cols)))
