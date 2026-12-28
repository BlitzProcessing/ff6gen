import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, sys, re, math
from functools import lru_cache
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
from aplib import pack, unpack
from snesgfx import rgb_to_md
N_ROWS = 16
N_BANDS = 16
LOOP_START = 100
STRIP_LO, STRIP_HI = 2618, 2953
Y0, LINES = 78, 146
BEND_MAX = 130
SHADOW = False
SHADOW_FAR_BANDS = 8
MASK_Y0 = 72
BLANK = 8
NEAR_PX = 4
SIN = np.array([math.floor(abs(math.sin(math.radians(i))) * 255 + 1e-9) for i in range(360)])
def load(dis):
    g = open(os.path.join(dis, 'assets/gfx/world_3_bg.4bpp'), 'rb').read()
    forms = np.frombuffer(g[:1024], np.uint8).reshape(256, 2, 2)
    p = np.frombuffer(g[1024:9216], np.uint8)
    px = np.stack((p & 15, p >> 4), 1).reshape(256, 8, 8)
    p = np.frombuffer(g[9216:], np.uint8)
    pal = np.stack((p & 15, p >> 4), 1).reshape(256)
    tiles = px + pal[:, None, None] * 16
    meta = np.frombuffer(open(os.path.join(dis, 'assets/data/world/world_3_tilemap.bin'), 'rb').read(), np.uint8).reshape(128, 128)
    cells = forms[meta].transpose(0, 2, 1, 3).reshape(256, 256)
    assert len(np.unique(cells)) == 126, 'trench tile-use census differs from S20'
    tex = tiles[cells].transpose(0, 2, 1, 3).reshape(2048, 2048)
    words = np.frombuffer(open(os.path.join(dis, 'assets/gfx/world_3.pal'), 'rb').read(), '<u2')
    rgb5 = np.stack((words & 31, (words >> 5) & 31, (words >> 10) & 31), -1).astype(int)
    return tex, rgb5
def planar(data):
    a = np.frombuffer(data, np.uint8).reshape(-1, 32); out = np.zeros((len(a), 8, 8), np.uint8)
    for y in range(8):
        for bit in range(4):
            out[:, y, :] |= (((a[:, (bit // 2) * 16 + y * 2 + bit % 2, None] >> np.arange(7, -1, -1)) & 1) << bit).astype(np.uint8)
    return out
def md_round(a):
    lut = np.array([((rgb_to_md((v, 0, 0)) >> 1) & 7) * 255 // 7 for v in range(256)], np.uint8)
    return lut[a]
def bank_horizon(st):
    def tilt(v): return (((((v if v >= 0 else ~v) & 65535) >> 3) * (int(st['speed']) >> 4) >> 8) * 240) >> 8
    r = int(st['rate']); ar = int(st['altr'])
    bank = -tilt(r) if r >= 0 else tilt(r)
    horizon = 146 + (tilt(ar) if ar < 0 else -tilt(ar))
    return bank, horizon + (bank if bank >= 0 else ~bank) // 2
def projection(st, heading=None):
    h = int(st['h'] if heading is None else heading) % 360
    alt = int(st['alt']); zoom = alt + 0x3000; near = 0x1800 + (alt >> 8) * 0x4f
    bank, lines = bank_horizon(st)
    lines = min(224, max(1, lines)); start = 224 - lines
    delta = (0xff00 - near) // lines
    y = np.arange(224)[:, None]; x = np.arange(256)[None, :]
    i = np.maximum(0, y - start)
    denom = ((near + i * delta) & 65535) >> 8
    q = zoom // np.maximum(1, denom)
    a = (q * int(SIN[(h + 90) % 360])) >> 8
    b = (q * int(SIN[h])) >> 8
    if 90 <= h < 270: a = -a
    if h >= 180: b = -b
    c = -b; d = a
    sx = ((a * (-128) & ~63) + (b * (-208) & ~63) + (b * (y + 1) & ~63) + a * x) // 256 + int(st['x'])
    sy = ((c * (-128) & ~63) + (d * (-208) & ~63) + (d * (y + 1) & ~63) + c * x) // 256 + int(st['y'])
    return sx, sy, start
NEUTRAL = dict(h=0, alt=5808, rate=0, altr=0, speed=384, x=0, y=0)
@lru_cache(maxsize=None)
def gradient_key(grad, bank, lines):

    GRAD, PAL = grad
    lookup = []
    for slope in range(1, 32):
        acc = -32; v = 0
        for _ in range(32):
            acc += slope * 2
            if acc >= 32: v += 1; acc -= 64
            lookup.append(v)
    ix = (abs(bank) >> 8) >> 3
    pos = 192 - lines + (bank if bank > 0 else 0)
    prev = lookup[ix]; ix += 1
    sub = np.zeros((224, 256, 3), int)
    for col in range(15):
        tile_offset = 0
        if bank and lookup[ix] != prev:
            prev = lookup[ix]; pos += -1 if bank > 0 else 1
            tile_offset = 1 if bank > 0 else 2
        for row, base in enumerate([0, 4, 8, 12, 32]):
            tile = base + tile_offset; pi = 176 if row < 2 else 192
            pixels = np.block([[GRAD[tile], GRAD[tile + 1]], [GRAD[tile + 16], GRAD[tile + 17]]])
            colors = PAL[pi + pixels].copy(); colors[pixels == 0] = 0
            y = pos + row * 16; lo = max(0, y); hi = min(224, y + 16)
            if hi > lo: sub[lo:hi, col * 16 + 8:col * 16 + 24] = colors[lo - y:hi - y]
        ix += 1
        if bank and lookup[ix] != prev: prev = lookup[ix]; pos += -1 if bank > 0 else 1
        ix += 1
    return sub
class Tables:
    def __init__(self, dis, pal):
        grad = (planar(open(os.path.join(dis, 'assets/gfx/world_anim_sprite.4bpp'), 'rb').read()), pal)
        bank, lines = bank_horizon(NEUTRAL)
        self.SUB = gradient_key(_Hashable(grad), bank, lines)
        _, sy, start = projection(NEUTRAL, 0)
        assert start == Y0
        self.DEPTH = -sy[:, 0]
        alt = NEUTRAL['alt']
        near = 0x1800 + (alt >> 8) * 0x4f
        den = ((near + (np.arange(224) - 78).clip(0) * ((0xff00 - near) // 146)) & 65535) >> 8
        q = (alt + 0x3000) // den
        self.QQ = (q * 255) >> 8
        self.TRUE = self.QQ / 256.
class _Hashable:
    def __init__(self, o): self.o = o
    def __iter__(self): return iter(self.o)
    def __hash__(self): return 1
    def __eq__(self, other): return isinstance(other, _Hashable)
def rom_sine(dis):
    t = open(os.path.join(dis, 'src/world/world_data.asm'), encoding='utf-8').read().split('WorldSineTbl:')[1]
    vals = []
    for line in t.splitlines():
        s = line.split(';')[0].strip()
        if not s:
            if vals: break
            continue
        vals += [int(v.strip()[1:], 16) for v in s[5:].split(',')] if s.startswith('.byte') else []
    assert len(vals) == 271 and vals == [int(SIN[i % 360]) for i in range(271)], 'ROM WorldSineTbl differs from the generated sine'
    return vals
def parse(dis):
    lines = open(os.path.join(dis, 'src/event/event_main.asm'), encoding='utf-8').read().splitlines()
    labels = {}; cmds = []
    for no in range(21246, 21480):
        s = lines[no].strip().split(';')[0].strip()
        if not s: continue
        if s.endswith(':'): labels[s[:-1]] = len(cmds)
        else: cmds.append((no + 1, s))
    return labels, cmds
def commands(dis, start, choices):
    labels, cmds = parse(dis); pc = labels[start]; out = []; fork = 0
    for _ in range(1000):
        no, s = cmds[pc]; pc += 1
        m = re.match(r'if_switch \$(\w+)=0, (\w+)', s)
        if m:
            sw, target = m.groups()
            take = (choices[fork] == 'R') if sw == '01B7' else True
            if sw == '01B7': fork += 1
            if take: pc = labels[target]
            continue
        if s.startswith('load_map') and not s.startswith('load_map 2,'): return out
        if s == 'end': return out
        out.append((no, s))
    raise RuntimeError('path did not terminate')
def timeline(dis, start='_ca8ae3', choices='R'):
    cmds = commands(dis, start, choices)
    initial = {'_ca8ae3': (117 * 16, 120 * 16, 180)}[start]
    st = dict(h=initial[2] * 256, rate=0, speed=0, alt=0, altr=0, x=initial[0] * 256, y=initial[1] * 256)
    states = []
    for no, cmd in cmds:
        m = re.match(r'move_vehicle (\{[^}]*\}|\w+), (\d+)', cmd)
        if m: fl = set(m[1].strip('{}').replace(' ', '').split(',')); dur = int(m[2]) + 1
        elif cmd.startswith('wait '): fl = set(); dur = 4 * int(cmd.split()[1]) + 11
        elif cmd.startswith('battle '): fl = set(); dur = 1
        else: continue
        for _ in range(dur):
            before = dict(x=st['x'] / 256, y=st['y'] / 256)
            st['rate'] = max(-512, st['rate'] - 32) if 'RIGHT' in fl else min(512, st['rate'] + 32) if 'LEFT' in fl else st['rate'] - int(np.sign(st['rate'])) * 16
            if 'FORWARD' in fl: st['speed'] = min(2048, st['speed'] + 64)
            if 'BACK' in fl: st['speed'] = max(0, st['speed'] - 128)
            st['altr'] = min(512, st['altr'] + 32) if 'UP' in fl else max(-512, st['altr'] - 32) if 'DOWN' in fl else st['altr'] - int(np.sign(st['altr'])) * 16
            ex = (512 if 'LEFT' in fl else -512 if 'RIGHT' in fl else 0) if 'SHARP_TURNS' in fl else 0
            st['h'] = (st['h'] + st['rate'] + ex) % (360 * 256)
            h = st['h'] // 256
            st['x'] += int(SIN[h]) * st['speed'] // 256 * (-1 if h < 180 else 1)
            st['y'] += int(SIN[(h + 90) % 360]) * st['speed'] // 256 * (-1 if h < 90 or h >= 270 else 1)
            na = st['alt'] + st['altr']
            if 0 <= na <= 0x7e00: st['alt'] = na
            states.append(dict(x=before['x'], y=before['y'], display_h=st['h'] / 256))
    return states
def setup(states):
    xy = np.array([[s['x'], s['y']] for s in states]); h = np.unwrap(np.deg2rad([s['display_h'] for s in states]))
    step = np.linalg.norm(np.diff(xy, axis=0), axis=1); s = np.r_[0, np.cumsum(step)]
    keep = np.r_[np.diff(s) > 1e-8, True]
    return dict(s=s, axis=s[keep], xy=xy[keep], h=h[keep])
def frame(g, rows):
    axis = g['axis']; x = np.interp(rows, axis, g['xy'][:, 0]); y = np.interp(rows, axis, g['xy'][:, 1]); h = np.interp(rows, axis, g['h'])
    for mask, end in [(rows < axis[0], 0), (rows > axis[-1], -1)]:
        delta = rows[mask] - axis[end]; hh = g['h'][end]
        x[mask] = g['xy'][end, 0] - np.sin(hh) * delta; y[mask] = g['xy'][end, 1] - np.cos(hh) * delta
    return x, y, h
def strip(g, lo, hi, w, tex, lut):
    rows = np.arange(lo, hi); x, y, h = frame(g, rows); u = np.arange(w) - w // 2
    xx = x[:, None] + np.cos(h)[:, None] * u; yy = y[:, None] - np.sin(h)[:, None] * u
    return lut[tex[np.floor(yy + 1e-7).astype(int) % 2048, np.floor(xx + 1e-7).astype(int) % 2048]]
def geometry(edges, scales, TRUE):
    band = np.zeros(224, int); scale = TRUE.copy()
    for b, (a, z) in enumerate(zip(edges, edges[1:])):
        band[a:z] = b; scale[a:z] = scales[b]
    return dict(edges=edges, band=band, scale=scale)
def equal_error(n, TRUE):
    cost = np.full((147, 147), np.inf); ks = np.zeros_like(cost)
    for a in range(146):
        for z in range(a + 1, 147):
            k = 2 / (1 / TRUE[a + 78] + 1 / TRUE[z + 77]); ks[a, z] = k
            cost[a, z] = max(abs(k / TRUE[a + 78] - 1), abs(k / TRUE[z + 77] - 1)) * 128
    dp = np.full((n + 1, 147), np.inf); prev = np.zeros((n + 1, 147), int); dp[0, 0] = 0
    for b in range(1, n + 1):
        for z in range(b, 147):
            v = np.maximum(dp[b - 1, :z], cost[:z, z]); a = int(v.argmin()); dp[b, z] = v[a]; prev[b, z] = a
    edges = [146]; z = 146
    for b in range(n, 0, -1): z = int(prev[b, z]); edges.append(z)
    edges = edges[::-1]
    return geometry([x + 78 for x in edges], [ks[a, z] for a, z in zip(edges, edges[1:])], TRUE)
W3 = np.array([3, 4, 2])
def fit(rgb, weights):

    vals, inv = np.unique(np.vstack([np.zeros((1, 3), np.uint8), rgb.reshape(-1, 3)]), axis=0, return_inverse=True)
    inv = np.asarray(inv).reshape(-1)
    counts = np.bincount(inv[1:], weights=weights.reshape(-1), minlength=len(vals))
    lev = np.rint(vals.astype(float) * 7 / 255).astype(int)
    dist = (((lev[:, None] - lev[None, :]) ** 2) * W3).sum(2)
    chosen = [0]
    while len(chosen) < min(16, len(vals)):
        costs = dist[:, chosen].min(1) * counts; costs[chosen] = -1
        chosen.append(int(costs.argmax()))
    pal = np.zeros((16, 3), np.uint8); pal[:len(chosen)] = vals[chosen]
    delta = (((np.rint(rgb.astype(float) * 7 / 255).astype(int)[:, :, None, :] - np.rint(pal.astype(float) * 7 / 255).astype(int)) ** 2) * W3).sum(3)
    return pal, delta.argmin(2).astype(np.uint8)

def build(pattern, geo, C5, T, kfar=0, cols=None, quant=None, sub=None):
    N = len(pattern); nb = len(geo['edges']) - 1
    SUBB = np.array([T.SUB[(x + z) // 2, 128] for x, z in zip(geo['edges'], geo['edges'][1:])]) if sub is None else np.asarray(sub)
    tgt = np.array([quant(np.maximum(0, C5 - s)) if quant else md_round((np.maximum(0, C5 - s) * 255 // 31).astype(np.uint8))
                    for s in SUBB])
    sc = [geo['scale'][e] for e in geo['edges'][:-1]]
    IDX = np.array([np.rint(128 + np.arange(-120, 120) * s).astype(int) % 256 for s in sc])
    wl = np.array([z - x for x, z in zip(geo['edges'], geo['edges'][1:])], float) / 146
    use = np.array([np.bincount(pattern[:, IDX[b]].reshape(-1), minlength=len(C5)) for b in range(nb)], float) * (wl[:, None] * 146)
    pal, ids = fit(tgt, use)
    xs = [np.rint((((np.arange(512) + 128) % 256) - 128) * geo['scale'][geo['edges'][b]] + 128).astype(int) % 256 for b in range(nb)]
    groups = [[], []]; keyidx = [{}, {}]; loc = np.zeros((nb, N), int)
    for b in range(nb):
        g_ = 0 if b < kfar else 1
        rows = ids[b][pattern[:, xs[b]]]
        for r, row in enumerate(rows):
            k = row.tobytes()
            if k not in keyidx[g_]: keyidx[g_][k] = len(groups[g_]); groups[g_].append(row)
            loc[b, r] = keyidx[g_][k]
    Z = np.zeros(512, np.uint8); lines = [Z] * BLANK; start = []
    for g_ in (0, 1):
        start.append(len(lines)); lines += groups[g_] + [Z] * ((-len(groups[g_])) % 8)
    far_rows = set(range(start[0] // 8, start[1] // 8)) if kfar else set()
    look = np.array([[start[0 if b < kfar else 1] + loc[b, r] for r in range(N)] for b in range(nb)], np.uint16)
    atlas = np.array(lines)
    if cols: atlas[:, :cols[0]] = 0; atlas[:, cols[1]:] = 0
    cells = atlas.reshape(len(atlas) // 8, 8, 64, 8).transpose(0, 2, 1, 3).reshape(-1, 8, 8)
    canon = []; fl = []
    for t in cells:
        key, f = min((v.tobytes(), f) for v, f in ((t, 0), (t[:, ::-1], 0x800), (t[::-1], 0x1000), (t[::-1, ::-1], 0x1800)))
        canon.append(key); fl.append(f)
    units = {}
    for key in canon: units[key] = units.get(key, 0) + 1
    lv = np.rint(pal.astype(float) * 7 / 255).astype(int); D = ((lv[:, None] - lv[None]) ** 2 * W3).sum(2); D[0, 1:] = 999; D[1:, 0] = 999
    kept = []; buckets = {}; remap = {}
    for key, n in sorted(units.items(), key=lambda kv: -kv[1]):
        t = np.frombuffer(key, np.uint8).reshape(8, 8); cand = set()
        for j, part in enumerate(np.array_split(t, 3)): cand.update(buckets.get((j, part.tobytes()), []))
        best = None
        for q in sorted(cand):
            old = np.frombuffer(kept[q], np.uint8).reshape(8, 8); diff = old != t
            if diff.sum() <= NEAR_PX and np.all(D[t[diff], old[diff]] <= 12):
                sc_ = int(D[t, old].sum())
                if best is None or sc_ < best[0]: best = (sc_, q)
        if best is None:
            q = len(kept); kept.append(key)
            for j, part in enumerate(np.array_split(t, 3)): buckets.setdefault((j, part.tobytes()), []).append(q)
        else: q = best[1]
        remap[key] = kept[q]
    uniq = {}; idl = []; rebuilt = []
    for key, f in zip(canon, fl):
        m = remap[key]; idl.append(uniq.setdefault(m, len(uniq)))
        t = np.frombuffer(m, np.uint8).reshape(8, 8)
        if f & 0x800: t = t[:, ::-1]
        if f & 0x1000: t = t[::-1]
        rebuilt.append(t)
    atlas = np.array(rebuilt).reshape(len(atlas) // 8, 64, 8, 8).transpose(0, 2, 1, 3).reshape(len(atlas), 512)
    prio = np.repeat([0x8000 if SHADOW and r not in far_rows else 0 for r in range(len(atlas) // 8)], 64).astype(np.uint16)
    mp = np.array(idl, np.uint16) | np.array(fl, np.uint16) | prio
    assert idl[0] == 0 and not np.frombuffer(next(iter(uniq)), np.uint8).any(), 'tile 0 must be the blank tile'
    px = np.frombuffer(b''.join(uniq), np.uint8)
    return dict(atlas=atlas, look=look, pal=pal, ids=ids, sub=SUBB, use=use, tiles=len(uniq), tile_bytes=bytes((px[::2] << 4) | px[1::2]),
                map=mp.reshape(len(atlas) // 8, 64))
def bank_range(dis):
    top = 0
    for choices in ('LL', 'LR', 'RL', 'RR'):
        rate = speed = 0
        for no, cmd in commands(dis, '_ca8ae3', choices):
            m = re.match(r'move_vehicle (\{[^}]*\}|\w+), (\d+)', cmd)
            if m: fl = set(m[1].strip('{}').replace(' ', '').split(',')); dur = int(m[2]) + 1
            elif cmd.startswith('wait '): fl = set(); dur = 4 * int(cmd.split()[1]) + 11
            else: continue
            for _ in range(dur):
                rate = max(-512, rate - 32) if 'RIGHT' in fl else min(512, rate + 32) if 'LEFT' in fl else rate - int(np.sign(rate)) * 16
                if 'FORWARD' in fl: speed = min(2048, speed + 64)
                if 'BACK' in fl: speed = max(0, speed - 128)
                top = max(top, abs(bank_horizon(dict(rate=rate, speed=speed, altr=0))[0]))
    return top
def bank_mask(dis):
    B = bank_range(dis)
    x = np.arange(256)
    edges = {b: 78 + np.rint(abs(b) / 2 - b * (x - 128) / 240).astype(int) for b in range(-B, B + 1)}
    tiles = {bytes(64): 0}; cols = []
    solid = np.ones((8, 8), np.uint8)
    tiles[solid.tobytes()] = 1
    last = 0
    for b in range(-B, B + 1):
        e = edges[b]
        for c in range(32):
            ec = e[c * 8:c * 8 + 8] - MASK_Y0
            assert ec.min() >= 0 and ec.max() - ec.min() <= 1
            r = ec.min() // 8
            t = (np.arange(8)[:, None] + r * 8 < ec[None, :]).astype(np.uint8)
            assert np.all(np.arange(8)[:, None] + (r + 1) * 8 >= ec[None, :]), 'edge spans two cell rows'
            k, fl = min((t.tobytes(), 0), (t[:, ::-1].tobytes(), 0x80))
            if k not in tiles: tiles[k] = len(tiles)
            cols += [r, tiles[k] | (fl if tiles[k] > 1 else 0)]
            last = max(last, r)
    rows = last + 1
    px = np.array([np.frombuffer(k, np.uint8).reshape(8, 8) for k, i in sorted(tiles.items(), key=lambda kv: kv[1]) if i >= 1])
    px = px.reshape(-1)
    return dict(B=B, rows=rows, cols=cols, ntiles=len(px) // 64, tile_bytes=bytes((px[::2] << 4) | px[1::2]))
NEW = 0x8000
def scale_words(geo):
    out = []; u = ((np.arange(256) + 128) % 256) - 128
    for e in geo['edges'][:-1]:
        q = geo['scale'][e]; want = np.rint(u * q + 128).astype(int) % 256
        c = [S for S in range(int(q * 65536) - 40, int(q * 65536) + 41) if np.array_equal(((u * S + 32768 >> 16) + 128) % 256, want)]
        assert c, 'no 16.16 scale for %f' % q
        out.append(c[len(c) // 2])
    return out
def compact(sec, pattern, geo):
    used = np.unique(pattern); dense = np.zeros(256, np.uint8); dense[used] = np.arange(len(used))
    pat = dense[pattern].astype(np.uint8); ids = sec['ids'][:, used].astype(np.uint8); S = scale_words(geo)
    look = sec['look']; nl = len(sec['atlas']); mp = sec['map']
    assert np.array_equal(mp[:, :32], mp[:, 32:]) and not (mp & 0x8000).any()
    src = {}
    for b in range(len(look)):
        for r in range(pattern.shape[0]): src[int(look[b][r])] = (b, r)
    u = ((np.arange(256) + 128) % 256) - 128
    raw = np.zeros((nl, 256), np.uint8)
    for L, (b, r) in src.items(): raw[L] = ids[b][pat[r][((u * S[b] + 32768 >> 16) + 128) % 256]]
    cell = lambda a, i: a[i // 32 * 8:i // 32 * 8 + 8, i % 32 * 8:i % 32 * 8 + 8]
    m = mp[:, :32].reshape(-1); new = {0: (0, 0)}; draw = []
    for i, w in enumerate(m):
        t = int(w) & 0x7ff
        if t not in new and np.array_equal(cell(raw, i), cell(sec['atlas'], i)): new[t] = (len(new), int(w) & 0x1800); draw.append(i)
    assert len(new) == sec['tiles']
    m2 = np.array([new[int(w) & 0x7ff][0] | (int(w) & 0x1800) ^ new[int(w) & 0x7ff][1] for w in m], np.uint16)
    code = m2.copy(); code[draw] = NEW
    tiles = [np.zeros((8, 8), np.uint8)]; m2 = code.copy()
    for i, w in enumerate(code):
        if w == NEW: m2[i] = len(tiles); tiles.append(cell(raw, i))
    assert len(tiles) == sec['tiles']
    for i, w in enumerate(m2):
        t = tiles[int(w) & 0x7ff]
        if w & 0x800: t = t[:, ::-1]
        if w & 0x1000: t = t[::-1]
        assert np.array_equal(t, cell(sec['atlas'], i)), 'cell %d differs' % i
    return pat, ids, S, code.reshape(-1, 32)
def ground_parts(pat, look, band, ids):

    return [('PAT', pat.tobytes()), ('LOOK', bytes((np.diff(np.r_[0, look.reshape(-1).astype(int)]) & 255).tolist())),
            ('BAND', bytes(band.tolist())), ('IDS', ids.tobytes())]

def pack_parts(parts):
    at = {}; blob = b''
    for k, v in parts:
        blob += bytes(len(blob) & 1); at[k] = len(blob); blob += v
    p = pack(blob); assert unpack(p) == blob
    assert [at[k] for k in ('PAT', 'LOOK')] == [0, 4096] and at['BAND'] == 4096 + len(parts[1][1]) and at['IDS'] == at['BAND'] + LINES
    return p, at, len(blob)
def words(vals, per, fmt):
    vals = list(vals)
    return ',\n'.join(','.join(fmt % v for v in vals[i:i + per]) for i in range(0, len(vals), per))
def main(dis, out):
    tex, pal5 = load(dis)
    C5, inv = np.unique(pal5[np.unique(tex)], axis=0, return_inverse=True)
    lut = np.zeros(256, np.uint8); lut[np.unique(tex)] = np.asarray(inv).reshape(-1)
    T = Tables(dis, pal5)
    sine = rom_sine(dis)[:91]
    g = setup(timeline(dis))
    st = strip(g, STRIP_LO, STRIP_HI, 256, tex, lut)
    pattern = st[LOOP_START:LOOP_START + N_ROWS].copy()
    geo = equal_error(N_BANDS, T.TRUE)
    sec = build(pattern, geo, C5, T, SHADOW_FAR_BANDS if SHADOW else 0)
    mk = bank_mask(dis)
    nrows, ncols = sec['map'].shape
    assert ncols == 64 and nrows * 8 <= 256, 'atlas must fit the 64x32 plane (256 lines): %d' % (nrows * 8)
    P = sec['pal']
    cram = [int(np.rint(int(r) * 7 / 255)) << 1 | int(np.rint(int(gg) * 7 / 255)) << 5 | int(np.rint(int(b) * 7 / 255)) << 9 for r, gg, b in P]
    assert cram[0] == 0
    pat, ids, scales, map32 = compact(sec, pattern, geo)
    ys = np.arange(Y0, 224)
    band = geo['band'][ys]; depth = T.DEPTH[ys] & 0xFFFF
    inv = np.rint(65536.0 / T.QQ[ys]).astype(int); assert inv.max() < 65536
    mc = np.array(mk['cols'], np.uint8).reshape(-1, 2)
    blobp, at, blobn = pack_parts(ground_parts(pat, sec['look'], band, ids) + [
        ('MASK_R', mc[:, 0].tobytes()), ('MASK_T', mc[:, 1].tobytes()), ('MASK', bytes(mk['tile_bytes'])),
        ('MAP', map32.astype('>u2').tobytes())])
    c = ['',
         '#include "trench_data.h"',
         'const u8 trench_ap[%d] __attribute__((section(".page11"))) = {\n%s\n};' % (len(blobp), words(blobp, 32, '0x%02X')),
         'const u32 trench_scale[TRENCH_BANDS] = { %s };' % ', '.join(map(str, scales)),
         'const u16 trench_pal[16] = {\n%s\n};' % words(cram, 16, '0x%04X'),
         'const u8 trench_sin[91] = { %s };' % ', '.join(map(str, sine)),
         'const u16 trench_depth[TRENCH_LINES] = {\n%s\n};' % words(depth.tolist(), 16, '%d'),
         'const u16 trench_invscale[TRENCH_LINES] = {\n%s\n};' % words(inv.tolist(), 16, '%d')]
    h = ['#pragma once', '#include <genesis.h>',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '',
         '#define TRENCH_SHADOW %d' % int(SHADOW),
         '#define TRENCH_SHADOW_Y1 %d' % geo['edges'][SHADOW_FAR_BANDS],
         '#define TRENCH_N %d' % N_ROWS,
         '#define TRENCH_BANDS %d' % N_BANDS,
         '#define TRENCH_Y0 %d' % Y0,
         '#define TRENCH_LINES %d' % LINES,
         '#define TRENCH_BEND_MAX %d' % BEND_MAX,
         '#define TRENCH_TILES %d' % sec['tiles'],
         '#define TRENCH_ATLAS_LINES %d' % (nrows * 8),
         '#define TRENCH_MAP_ROWS %d' % nrows,
         '',
         '',
         '',
         '',
         '',
         'extern const u8 trench_ap[%d];' % len(blobp),
         '#define TRENCH_NC %d' % ids.shape[1],
         ] + ['#define TRENCH_AT_%s %d' % (k, v) for k, v in at.items()] + ['#define TRENCH_AP_BYTES %d' % blobn,
         'extern const u32 trench_scale[TRENCH_BANDS];',
         'extern const u16 trench_pal[16];',
         'extern const u8 trench_sin[91];',
         '#define TRENCH_SIN trench_sin',
         'extern const u16 trench_depth[TRENCH_LINES];',
         'extern const u16 trench_invscale[TRENCH_LINES];',
         '',
         '',
         '',
         '#define TRENCH_BANK_MAX %d' % mk['B'],
         '#define TRENCH_MASK_Y0 %d' % MASK_Y0,
         '#define TRENCH_MASK_ROWS %d' % mk['rows'],
         '#define TRENCH_MASK_TILES %d' % mk['ntiles']]
    open(os.path.join(out, 'trench_data.c'), 'w', newline='\n').write('\n'.join(c) + '\n')
    open(os.path.join(out, 'trench_data.h'), 'w', newline='\n').write('\n'.join(h) + '\n')
    vprint('trench: %d tiles from the pattern, %d map rows, bank +-%d (%d mask tiles); %d B packed (%d raw), tables %d B; edges %s' % (
        sec['tiles'], nrows, mk['B'], mk['ntiles'], len(blobp), blobn, 64 + LINES * 4, geo['edges']))
if __name__ == '__main__':
    dis = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', '..', 'disasm')
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, '..', '..', 'gamerom', 'src')
    main(dis, out)
