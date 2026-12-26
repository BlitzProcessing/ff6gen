import hashlib, os
import numpy as np

VERSION = b'tileorder 1'
GROUP = 16
HFLIP, VFLIP = 0x0800, 0x1000
ITEM, MATCH = 2, 5

def flipped(b, f):
    a = np.frombuffer(b, np.uint8).reshape(8, 4)
    if f & 2: a = a[::-1]
    if f & 1: a = a[:, ::-1]; a = a >> 4 | a << 4
    return a.astype(np.uint8).tobytes()

def _words(tiles):
    return np.frombuffer(b''.join(tiles), '>u2').reshape(len(tiles), 8, 2).transpose(0, 2, 1).astype(np.int32)
def _runs(a, w):
    eq = w[:, :, :, None] == a[None, :, None, :]
    r = eq.astype(np.int8)
    for i in range(6, -1, -1): r[:, :, i, :7] = np.where(eq[:, :, i, :7], r[:, :, i + 1, 1:] + 1, 0)
    return r.max(3)

def _own_runs(w):
    out = np.zeros(w.shape, np.int8)
    for o in range(1, 8):
        r = np.zeros(w.shape, np.int8); r[:, :, o:] = w[:, :, o:] == w[:, :, :-o]
        for i in range(6, -1, -1): r[:, :, i] = np.where(r[:, :, i] > 0, r[:, :, i + 1] + 1, 0)
        out = np.maximum(out, r)
    return out

def _cost(near, far, cheap):
    f = [None] * 8 + [np.zeros(near.shape[:2], np.int32)]
    for i in range(7, -1, -1):
        c = f[i + 1] + np.where(cheap[:, :, i] | (near[:, :, i] > 0), 8 + ITEM, 16 + ITEM)
        for l in range(2, 9 - i):
            c = np.where(near[:, :, i] >= l, np.minimum(c, f[i + l] + 8 + MATCH), c)
            if l > 2: c = np.where(far[:, :, i] >= l, np.minimum(c, f[i + l] + 16 + MATCH), c)
        f[i] = c
    return f[0].sum(1)
def order(tiles, fixed, block, common):
    cand = [(i, f) for i in range(len(tiles)) for f in range(4) if not f or i not in fixed]
    w = _words([flipped(tiles[i], f) if f else tiles[i] for i, f in cand])
    old, at = np.array([i for i, _ in cand]), {c: k for k, c in enumerate(cand)}
    step = w[:, :, 1:] ^ w[:, :, :-1]
    cheap = np.isin(w, common)
    cheap[:, :, 1:] |= (step & 0xff) == 0
    cheap[:, :, 1:] |= (step & 0xff00) == 0
    own, none = _own_runs(w), np.zeros(w.shape, np.int8)
    alone = _cost(own, none, cheap)
    left = np.array([i not in fixed for i, _ in cand])
    out = []
    for k in range(len(tiles)):
        if k % GROUP == 0: near = own
        if k % block == 0: far = none
        if k in fixed: j = at[k, 0]
        else:
            j = int(np.where(left, alone - _cost(near, far, cheap), -1 << 30).argmax())
            left &= old != old[j]
        out.append(cand[j])
        r = _runs(w[j], w)
        near, far = np.maximum(near, r), np.maximum(far, r)
    return out
_CACHE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'out', 'pack_cache')
def _job(a):
    import pickle
    tiles, fixed, block, common = a
    h = hashlib.sha1(VERSION + repr((sorted(fixed), block, common)).encode() + b''.join(tiles)).hexdigest()
    path = os.path.join(_CACHE, 'o_%s.bin' % h)
    if os.path.exists(path): return pickle.load(open(path, 'rb'))
    got = order(tiles, fixed, block, common)
    os.makedirs(_CACHE, exist_ok=True)
    tmp = '%s.%d' % (path, os.getpid())
    with open(tmp, 'wb') as f: pickle.dump(got, f)
    try: os.replace(tmp, path)
    except PermissionError: os.remove(tmp)
    return got
def _fixed(pool):
    n, s = len(pool['results'][0]['tiles']), {0}
    for r in pool['results']:
        assert len(r['tiles']) == n
        for a in r['anim']: s.update(range(a['first'], a['first'] + a['n']))
        if r['fire']: s.update(range(r['fire_tile'], n))
    return s

def order_pools(pools, block):
    from collections import Counter
    from concurrent.futures import ProcessPoolExecutor
    tiles = [[bytes(t) for t in p['results'][0]['tiles']] for p in pools]
    fixed = [_fixed(p) for p in pools]
    cnt = Counter()
    for t in tiles: cnt.update(np.frombuffer(b''.join(t), '>u2').tolist())
    common = sorted(w for w, _ in sorted(cnt.items(), key=lambda v: (-v[1], v[0]))[:256])

    units, groups = [], {}
    for k, p in enumerate(pools):
        if not p.get('piece'): units.append((tiles[k], fixed[k], block, [[(k, 0)]])); continue
        for j in range(0, len(tiles[k]), GROUP):
            e = groups.setdefault((p['family'], tuple(tiles[k][j:j + GROUP])), ([], set()))
            e[0].append((k, j)); e[1].update(i - j for i in fixed[k] if j <= i < j + GROUP)
    classes = {}
    for (fam, g), (places, fx) in groups.items():
        classes.setdefault((fam, tuple(k for k, _ in places), g if len(g) < GROUP else None), []).append((g, places, fx))
    for v in classes.values():
        units.append(([t for g, _, _ in v for t in g], {q * GROUP + i for q, (_, _, fx) in enumerate(v) for i in fx}, GROUP, [pl for _, pl, _ in v]))
    with ProcessPoolExecutor(os.cpu_count() or 4) as ex:
        orders = list(ex.map(_job, [(t, fx, b, common) for t, fx, b, _ in units]))
    new = [[None] * len(t) for t in tiles]
    to = [{} for _ in tiles]
    for (t, _, _, places), od in zip(units, orders):
        assert sorted(i for i, _ in od) == list(range(len(t)))
        for q, (i, f) in enumerate(od):
            b = flipped(t[i], f) if f else t[i]
            if len(places[0]) == 1 and len(places) == 1 and places[0][0][1] == 0 and len(t) == len(new[places[0][0][0]]):
                k = places[0][0][0]
                new[k][q] = b; to[k][i] = (q, f); continue
            for (k, src), (k2, dst) in zip(places[i // GROUP], places[q // GROUP]):
                assert k == k2
                new[k][dst + q % GROUP] = b; to[k][src + i % GROUP] = (dst + q % GROUP, f)
    out = []
    for p, t, nw, m in zip(pools, tiles, new, to):
        assert None not in nw and len(m) == len(t)
        for i, (q, f) in m.items(): assert (flipped(nw[q], f) if f else nw[q]) == t[i]
        flip = {0: 0, 1: HFLIP, 2: VFLIP, 3: HFLIP | VFLIP}
        def word(w):
            q, f = m[w & 0x7ff]
            return (w & ~0x7ff) ^ flip[f] | q
        rs = []
        for r in p['results']:
            for a in r['anim']: assert all(m[i] == (i, 0) for i in range(a['first'], a['first'] + a['n']))
            rs.append(dict(r, tiles=nw, fmts={bg: [[word(w) for w in q] for q in fmt] for bg, fmt in r['fmts'].items()}))
        out.append(dict(p, results=rs))
    return out
