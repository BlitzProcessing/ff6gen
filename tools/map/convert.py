import os, re, sys, argparse
import numpy as np
from collections import Counter
sys.path.insert(0, os.path.dirname(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'gfx'))
from ff6map import FF6Data
from snesgfx import rgb_to_md, md_to_rgb, pack_md_tile, bgr555_to_rgb
import colorconv as cc
def nearest_md(rgb):
    return cc.md_word(cc.nearest(rgb))
MAP_WORDS = {0x187: {(3, 5, 4): 0x222, (3, 4, 4): 0x222, (3, 3, 4): 0x222, (2, 3, 3): 0x220, (2, 2, 3): 0x200,
                     (1, 2, 3): 0x200, (1, 1, 2): 0x000}}
MAP_PAL0 = {0x187: (0x000, 0x200, 0x220, 0x222, 0x022, 0x244, 0x466)}
def map_word(m, i, word):
    return MAP_WORDS.get(m.id, {}).get(tuple(v >> 3 for v in m.rgb(i)), word) if i % 16 else word

def add_pal0(ms, pals):
    for w in sorted({w for m in ms for w in MAP_PAL0.get(m.id, ())}):
        if w not in pals[0]:
            assert len(pals[0]) < PAL_CAP[0], 'MAP_PAL0: no room in PAL0'
            pals[0].append(w)
def colour_table(m):
    from colorconv_eval import index_image, stats
    n = len(m.colors)
    img = index_image(m)
    cnt, adj = stats(img, n)
    rgbs = [m.rgb(i) for i in range(n)]
    line = cc.line_pairs(img, rgbs)
    out = {}
    for p0 in range(0, n, 16):
        ix = list(range(p0 + 1, min(n, p0 + 16)))
        if ix:
            for i, g in zip(ix, cc.convert([rgbs[i] for i in ix], cnt[ix], adj[np.ix_(ix, ix)], line[np.ix_(ix, ix)])):
                out[i] = map_word(m, i, cc.md_word(g))
        out[p0] = nearest_md(rgbs[p0])
    return out
DITHER_MIN = 6.0
DITHER_GAIN = 0.5
DITHER_SHARE = 0.01
DITHER_TINT = float(os.environ.get("DITHER_TINT", 3.0))
DITHER_TINT_GAIN = 1.0
DITHER_MERGE = 3.0
DITHER_APPROX = 8
def cie94(a, b):
    dl = a[..., 0] - b[..., 0]
    c1, c2 = np.hypot(a[..., 1], a[..., 2]), np.hypot(b[..., 1], b[..., 2])
    dh2 = np.maximum(((a[..., 1:] - b[..., 1:]) ** 2).sum(-1) - (c1 - c2) ** 2, 0)
    c = cc.chroma_ref(c1, c2)
    return np.sqrt(dl ** 2 + ((c1 - c2) / (1 + 0.045 * c)) ** 2 + dh2 / (1 + 0.015 * c) ** 2)
FIELD_RULE = 'cie94'

VIVID_K, VIVID_MIN = 1.0, 20
_fd = {}
def field_dist(a, b):
    if a == b: return 0
    if (a | b) & ANIM_TAG:
        if not soft_pair(a, b): return 1000000
        a, b = a & ANIM_MASK, b & ANIM_MASK
        if a == b: return 0
    k = (a, b)
    if k not in _fd:
        lab = lambda w: cc.cielab(tuple(cc.DAC[(w >> s) & 7] for s in (1, 5, 9))) * 100
        x, y = lab(a), lab(b)
        c = float(np.hypot(x[1], x[2]))
        lost = max(0.0, c - float(x[1] * y[1] + x[2] * y[2]) / c) if c >= VIVID_MIN else 0.0
        _fd[k] = float(cie94(x, y) ** 2) + (VIVID_K * lost) ** 2
    return _fd[k]
def rule_parts(rule=None):
    rule = rule or FIELD_RULE
    return (field_dist, 'tint' if DITHER_TINT else False) if rule == 'cie94' else (pool_distance, True)
SMOOTH_MIN, SMOOTH_NEAR, SMOOTH_ERR, SMOOTH_GAIN, SMOOTH_SHARE, SMOOTH_DL = .6, 9.0, 4.0, .75, .002, 16.0
SMOOTH_APPROX = .45
SMOOTH_BLACK = .02
_smooth_mix = []

DARK_L, DARK_ERR, DARK_GAIN, DARK_SHARE, DARK_DL = (5, 15), 4.0, .75, .002, 10.0
_dark_mix = []
def dark_pair(s, e1):
    import numpy as np
    from itertools import product
    if not _dark_mix:
        G = list(product((0, 1), repeat=3))
        L = {g: cc.cielab(np.array(cc.show(g), float))[0] * 100 for g in G}
        P = [(a, b) for i, a in enumerate(G) for b in G[i + 1:] if abs(L[a] - L[b]) <= DARK_DL]
        A, B = (np.array([cc.show(p[k]) for p in P], float) for k in (0, 1))
        l = (cc._lin(A) + cc._lin(B)) / 2
        _dark_mix.extend([P, cc.cielab(np.where(l > 0.0031308, 1.055 * np.maximum(l, 1e-9) ** (1 / 2.4) - 0.055, 12.92 * l) * 255) * 100])
    e = cie94(s[None], _dark_mix[1])
    j = int(e.argmin())
    return _dark_mix[0][j] if e[j] <= DARK_GAIN * e1 else None
def smooth_share(images, rgb):

    import numpy as np
    n = len(rgb)
    lab = cc.cielab(np.array(rgb, float)) * 100
    near = np.array([[cie94(lab[i], lab[j]) < SMOOTH_NEAR for j in range(n)] for i in range(n)]) | np.eye(n, dtype=bool)
    cnt, ok = np.zeros(n), np.zeros(n)
    for ix in images:
        q, good = np.pad(ix, 1, mode='edge'), np.ones(ix.shape, bool)
        for a, b in ((0, 1), (2, 1), (1, 0), (1, 2)): good &= near[ix, q[a:a + ix.shape[0], b:b + ix.shape[1]]]
        cnt += np.bincount(ix.ravel(), minlength=n); ok += np.bincount(ix.ravel(), weights=good.ravel(), minlength=n)
    return {i: float(ok[i] / cnt[i]) for i in range(n) if cnt[i]}
def smooth_pair(s, e1):
    import numpy as np
    if not _smooth_mix:
        G = [tuple(int(v) for v in g) for g in cc.GEN]
        P = [(a, b) for i, a in enumerate(G) for b in G[i + 1:]
             if max(abs(x - y) for x, y in zip(a, b)) == 1 and sum(abs(x - y) for x, y in zip(a, b)) <= 2]
        A, B = (np.array([cc.show(p[k]) for p in P], float) for k in (0, 1))
        la, lb = cc.cielab(A)[:, 0] * 100, cc.cielab(B)[:, 0] * 100
        l = (cc._lin(A) + cc._lin(B)) / 2
        M = cc.cielab(np.where(l > 0.0031308, 1.055 * np.maximum(l, 1e-9) ** (1 / 2.4) - 0.055, 12.92 * l) * 255) * 100
        keep = np.abs(la - lb) <= SMOOTH_DL
        _smooth_mix.extend([[p for p, k in zip(P, keep) if k], M[keep]])
    e = cie94(s[None], _smooth_mix[1])
    j = int(e.argmin())
    return _smooth_mix[0][j] if e[j] <= SMOOTH_GAIN * e1 else None

def dither_pairs(items, dmin=None, gain=None, share=None, tint_only=False, smooth=None, dl=None):
    DITHER_MIN = globals()['DITHER_MIN'] if dmin is None else dmin
    DITHER_GAIN = globals()['DITHER_GAIN'] if gain is None else gain
    DITHER_SHARE = globals()['DITHER_SHARE'] if share is None else share
    from itertools import product
    total = sum(n for _, _, n, _ in items)
    lab = lambda rgb: cc.cielab(np.asarray(rgb, float)) * 100
    lv = lambda w: ((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7)
    out, seeds = {}, []
    for key, rgb, n, word in items:
        if not n: continue
        s = lab(rgb)
        if smooth and smooth.get(key, 0) >= SMOOTH_MIN and n >= SMOOTH_SHARE * total:
            e1 = float(cie94(s, lab(cc.show(lv(word)))))
            pr = smooth_pair(s, e1) if e1 >= SMOOTH_ERR else None
            if pr and n > SMOOTH_BLACK * total and any(max(g) <= 1 and not g[1] for g in pr): pr = None
            if pr:
                out[key] = (cc.md_word(pr[0]), cc.md_word(pr[1]))
                continue
        elif smooth and DARK_L[0] < s[0] < DARK_L[1] and n >= DARK_SHARE * total:
            e1 = float(cie94(s, lab(cc.show(lv(word)))))
            pr = dark_pair(s, e1) if e1 >= DARK_ERR else None
            if pr:
                out[key] = (cc.md_word(pr[0]), cc.md_word(pr[1]))
                continue
        near = [p for s2, p in seeds if cie94(s2, s) < DITHER_MERGE]
        if near:
            out[key] = near[0]; continue
        if n < DITHER_SHARE * total: continue
        g1 = lv(word)
        e1 = cie94(s, lab(cc.show(g1)))
        tint = DITHER_TINT and any(g1) and g1[0] == g1[1] == g1[2] and np.hypot(s[1], s[2]) >= DITHER_TINT
        if (e1 < DITHER_MIN or tint_only) and not tint: continue
        around = list(product(*[range(max(v - 1, 0), min(v + 1, 7) + 1) for v in g1]))
        best = None
        for a in around:
            for b in around:
                if a >= b: continue
                steps = sum(abs(x - y) for x, y in zip(a, b))
                if steps > 1 and not (tint and g1 in (a, b) and steps == 2): continue
                if dl and abs(lab(cc.show(a))[0] - lab(cc.show(b))[0]) > dl: continue
                mix = [(x + y) / 2 for x, y in zip(cc.show(a), cc.show(b))]
                e = cie94(s, lab(mix))
                if best is None or e < best[0]: best = (e, a, b)
        if best and best[0] <= e1 * (DITHER_TINT_GAIN if tint and e1 < DITHER_MIN else DITHER_GAIN):
            out[key] = (cc.md_word(best[1]), cc.md_word(best[2]))
            seeds.append((s, out[key]))
    return out
DITHER_ONE = 1.25
DITHER_PATCH, DITHER_FULL = 64, 48
DITHER_TILES, DITHER_PX, DITHER_SEEN = .33, 16, 5.0
def largest_patch(images, keys):
    most = 0
    for ix in images:
        g = np.isin(ix, list(keys)); h, w = g.shape[0] // 8, g.shape[1] // 8
        left = set(map(tuple, np.argwhere(g[:h * 8, :w * 8].reshape(h, 8, w, 8).sum((1, 3)) >= DITHER_FULL).tolist()))
        while left:
            todo, n = [left.pop()], 0
            while todo:
                y, x = todo.pop(); n += 1
                for q in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1)):
                    if q in left: left.remove(q); todo.append(q)
            most = max(most, n)
    return most
def dither_cap(dith, base, images, rgbs, words):
    lab = lambda c: cc.cielab(np.asarray(c, float)) * 100
    show = lambda w: np.array(cc.show(((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7)), float)
    n = len(rgbs)
    cnt = sum(np.bincount(ix.ravel(), minlength=n) for ix in images)
    def tiles(ix, keys):
        g = np.isin(ix, list(keys)); h, w = g.shape[0] // 8, g.shape[1] // 8
        return float((g[:h * 8, :w * 8].reshape(h, 8, w, 8).sum((1, 3)) >= DITHER_PX).mean())
    seen = lambda pr: abs(lab(show(pr[0]))[0] - lab(show(pr[1]))[0]) >= DITHER_SEEN
    def saved(k, pr):
        l = (cc._lin(show(pr[0])) + cc._lin(show(pr[1]))) / 2
        mix = np.where(l > 0.0031308, 1.055 * np.maximum(l, 1e-9) ** (1 / 2.4) - 0.055, 12.92 * l) * 255
        s = lab(rgbs[k])
        return float(cie94(s, lab(show(words[k]))) - cie94(s, lab(mix)))
    alike = {}
    for k, pr in dith.items(): alike.setdefault(pr, []).append(k)
    wide = {pr for pr, ks in alike.items() if seen(pr) and largest_patch(images, ks) > DITHER_PATCH}
    out, groups = {}, {}
    one = {}
    for pr in wide:
        for k in alike[pr]:
            err = lambda w: float(cie94(lab(rgbs[k]), lab(show(w))))
            w = min(pr, key=err)
            if err(w) <= DITHER_ONE * err(words[k]): one[k] = (w, w)
    for k, pr in dith.items():
        if pr in wide: continue
        if base.get(k) == pr or not seen(pr): out[k] = pr
        else: groups.setdefault(pr, []).append(k)
    on = {k for k, pr in out.items() if seen(pr)}
    gain = {pr: sum(cnt[k] * saved(k, pr) for k in ks) / sum(cnt[k] for k in ks) for pr, ks in groups.items()}
    for pr in sorted(groups, key=lambda q: (-gain[q], q)):
        if max(tiles(ix, on | set(groups[pr])) for ix in images) <= DITHER_TILES: on |= set(groups[pr])
    flat = {words[k] for pr, ks in alike.items() if pr in wide or pr in groups for k in ks if k not in on and k not in one}
    return one | {k: pr for k, pr in dith.items() if k in on or k in out and (base.get(k) == pr or not flat & set(pr))}
def dither_table(m, skip=(), tint_only=False):
    from colorconv_eval import index_image, stats
    im = index_image(m)
    cnt, _ = stats(im, len(m.colors))
    smooth = smooth_share([im], [m.rgb(i) for i in range(len(m.colors))]) if tint_only else None
    items = [(int(i), m.rgb(i), int(cnt[i]), m.md_tbl[i]) for i in np.argsort(-cnt, kind='stable') if i % 16 and i not in skip]
    dith = dither_pairs(items, tint_only=tint_only, smooth=smooth)
    return dither_cap(dith, dither_pairs(items, tint_only=tint_only), [im], [m.rgb(i) for i in range(len(m.colors))], m.md_tbl) if smooth else dith
def cdist(a, b):
    ra, ga, ba = ((a >> 1) & 7, (a >> 5) & 7, (a >> 9) & 7)
    rb, gb, bb = ((b >> 1) & 7, (b >> 5) & 7, (b >> 9) & 7)
    return 3 * (ra - rb) ** 2 + 4 * (ga - gb) ** 2 + 2 * (ba - bb) ** 2
PAL_CAP = [15, 11, 15, 15]

PAL_SLOTS = [list(range(1, 16)), [3, 4, 5, 6, 7, 8, 11, 12, 13, 14, 15], list(range(1, 16)), list(range(1, 16))]
UI_SLOTS = (1, 2, 9, 10)
def pack(sets, k, cap=None):
    pals = [set() for _ in range(k)]
    caps = PAL_CAP if cap is None else [cap] * k
    for s in sorted(sets, key=len, reverse=True):
        best = None
        for i, p in enumerate(pals):
            u = len(p | s)
            if u <= caps[i] and (best is None or u - len(p) < best[0]):
                best = (u - len(p), p)
        if best is None:
            return None
        best[1].update(s)
    return pals
def tile_error(cnt, pal, dist=cdist):
    far = 99 if dist is cdist else 1e9
    return sum(n * min((dist(c, q) for q in pal), default=far) for c, n in cnt.items() if c not in pal)

STAND_OUT = 2.0
STAND_AB = (10, 30)
def stand_out(maps, table, dith=()):
    if not STAND_OUT: return {}
    from colorconv_eval import index_image, stats
    n = len(maps[0].colors)
    cnt, adj = np.zeros(n), np.zeros((n, n))
    for m in maps:
        c, a = stats(index_image(m), n)
        cnt += c; adj += a + a.T
    ab = cc.cielab(np.array([maps[0].rgb(i) for i in range(n)], float))[:, 1:] * 100
    step = (adj * np.hypot(*(ab[:, None] - ab[None]).transpose(2, 0, 1))).sum(1) / np.maximum(adj.sum(1), 1)
    f = 1 + STAND_OUT * np.clip((step - STAND_AB[0]) / (STAND_AB[1] - STAND_AB[0]), 0, 1)
    out = {}
    for i in range(n):
        if i % 16 and cnt[i] and f[i] > 1:
            for w in dith[i] if i in dith else (table[i],): out[w] = max(out.get(w, 1), float(f[i]))
    return out
def reduce_colors(refs, k, tries=40, seed=1, usage=None, dist=cdist, fixed=frozenset(), refine=False, stand={}):
    if fixed:
        return _reduce_fixed(refs, k, tries, seed, usage, dist, frozenset(fixed))
    if refine:
        return _refine(refs, k, usage, dist, _reduce(refs, k, tries, seed, usage, dist, keep=4, stand=stand), stand)
    return _reduce(refs, k, tries, seed, usage, dist)
def _refine(refs, k, usage, dist, starts, stand={}):
    groups = {}
    for key, px in refs.items():
        cnt = Counter(c for r in px for c in r if c is not None)
        n = usage.get(key, 1) if usage else 1
        if n != 1: cnt = Counter({c: v * n for c, v in cnt.items()})
        if stand: cnt = Counter({c: v * stand.get(c, 1) for c, v in cnt.items()})
        if cnt: groups.setdefault(frozenset(cnt), Counter()).update(cnt)
    cols = sorted({c for st in groups for c in st})
    if not cols: return starts[0][1], {}, 0
    ix = {c: i for i, c in enumerate(cols)}
    n, caps = len(cols), PAL_CAP[:k]
    W = np.zeros((len(groups), n))
    for g, cnt in enumerate(groups.values()):
        for c, v in cnt.items(): W[g, ix[c]] = v
    D = np.array([[0.0 if a == b else float(dist(a, b)) for b in cols] for a in cols])
    FAR = 1e15
    def mind(P): return D[:, sorted(P)].min(1) if P else np.full(n, FAR)
    best = None
    for _, start in starts:
        pals = [{ix[c] for c in p} for p in start]
        E = np.stack([W @ mind(P) for P in pals], 1)
        total = E.min(1).sum()
        for _ in range(400):
            move = None
            for i, P in enumerate(pals):
                others = np.delete(E, i, 1).min(1) if k > 1 else np.full(len(W), np.inf)
                out = [q for q in range(n) if q not in P]
                if not out: continue
                Dq = D[:, out].T
                if len(P) < caps[i]:
                    col = np.minimum(mind(P)[None, :], Dq) @ W.T
                    t = np.minimum(others[None, :], col).sum(1)
                    j = int(t.argmin())
                    if t[j] < total - 1e-9 and (move is None or t[j] < move[0]): move = (t[j], i, None, out[j])
                Ps = sorted(P)
                if not Ps: continue
                wo = np.stack([mind(P - {c}) for c in Ps])
                col = np.minimum(wo[:, None, :], Dq[None, :, :]) @ W.T
                t = np.minimum(others[None, None, :], col).sum(2)
                a, j = np.unravel_index(int(t.argmin()), t.shape)
                if t[a, j] < total - 1e-9 and (move is None or t[a, j] < move[0]): move = (t[a, j], i, Ps[a], out[j])
            if move is None: break
            total, i, c, q = move
            if c is not None: pals[i].discard(c)
            pals[i].add(q)
            E[:, i] = W @ mind(pals[i])
        if best is None or total < best[0]: best = (total, [sorted(cols[q] for q in P) for P in pals])
    return best[1], {c: c for c in cols}, best[0]
def _reduce_fixed(refs, k, tries, seed, usage, dist, fixed):
    import random
    groups = {}
    for key, px in refs.items():
        cnt = Counter(c for r in px for c in r if c is not None)
        n = usage.get(key, 1) if usage else 1
        if n != 1: cnt = Counter({c: v * n for c, v in cnt.items()})
        if cnt: groups.setdefault(frozenset(cnt), Counter()).update(cnt)
    items = list(groups.items())
    free = lambda st: frozenset(c for c in st if c not in fixed)
    rnd = random.Random(seed)
    weight = Counter()
    for _, cnt in items: weight.update(cnt)
    remap = {c: c for c in weight}
    while True:
        pals = pack({free(frozenset(remap[c] for c in st)) for st, _ in items}, k)
        if pals is not None: break
        live = Counter()
        for c, n in weight.items(): live[remap[c]] += n
        cols = list(live)
        a, b = min(((x, y) for i, x in enumerate(cols) for y in cols[i + 1:] if not (x in fixed and y in fixed)),
                   key=lambda xy: dist(*xy) * min(live[xy[0]] if xy[0] not in fixed else 1 << 30,
                                                  live[xy[1]] if xy[1] not in fixed else 1 << 30))
        keep, drop = (a, b) if (a in fixed or (b not in fixed and live[a] >= live[b])) else (b, a)
        for c in remap:
            if remap[c] == drop: remap[c] = keep
    err = sum(min(tile_error(cnt, p | fixed, dist) for p in pals) for s, cnt in items)
    best = (err, [sorted(p) for p in pals])
    for _ in range(tries):
        pals = [set() for _ in range(k)]
        for s, cnt in sorted(items, key=lambda it: (-len(free(it[0])), rnd.random())):
            fs = free(s)
            exact = [p for i, p in enumerate(pals) if len(p | fs) <= PAL_CAP[i]]
            if exact:
                min(exact, key=lambda p: (len(p | fs) - len(p), rnd.random())).update(fs)
                continue
            def plan(i):
                p = pals[i]
                miss = sorted((c for c in fs if c not in p),
                              key=lambda c: -cnt[c] * min((dist(c, q) for q in p | fixed), default=99))
                add = set(miss[:max(0, PAL_CAP[i] - len(p))])
                return tile_error(cnt, p | add | fixed, dist), add
            i = min(range(k), key=lambda i: plan(i)[0])
            pals[i].update(plan(i)[1])
        err = sum(min(tile_error(cnt, p | fixed, dist) for p in pals) for s, cnt in items)
        if err < best[0]: best = (err, [sorted(p) for p in pals])
        if best[0] == 0: break
    return best[1], {c: c for s, _ in items for c in s}, best[0]
def _reduce(refs, k, tries=40, seed=1, usage=None, dist=cdist, keep=0, stand={}):
    import random
    groups = {}
    for key, px in refs.items():
        cnt = Counter(c for r in px for c in r if c is not None)
        n = usage.get(key, 1) if usage else 1
        if n != 1:
            cnt = Counter({c: v * n for c, v in cnt.items()})
        if stand: cnt = Counter({c: v * stand.get(c, 1) for c, v in cnt.items()})
        if cnt:
            groups.setdefault(frozenset(cnt), Counter()).update(cnt)
    items = list(groups.items())
    rnd = random.Random(seed)
    best = None
    weight = Counter()
    for _, cnt in items:
        weight.update(cnt)
    remap = {c: c for c in weight}
    merged = False
    while True:
        pals = pack({frozenset(remap[c] for c in st) for st, _ in items}, k)
        if pals is not None:
            break
        live = Counter()
        for c, n in weight.items():
            live[remap[c]] += n
        cols = list(live)
        a, b = min(((x, y) for i, x in enumerate(cols) for y in cols[i + 1:]),
                   key=lambda xy: dist(*xy) * min(live[xy[0]], live[xy[1]]))
        kept, drop = (a, b) if live[a] >= live[b] else (b, a)
        merged = True
        for c in remap:
            if remap[c] == drop:
                remap[c] = kept
    err = sum(min(tile_error(cnt, p, dist) for p in pals) for s, cnt in items)
    best = (err, [sorted(p) for p in pals])
    cands = [best]
    def score(cnt, pal):
        if not pal: return tile_error(cnt, pal, dist)
        key = frozenset(pal)
        if key not in by_pal: by_pal[key] = {}
        near = by_pal[key]
        cost = 0
        for c, n in cnt.items():
            if c not in pal:
                if c not in near: near[c] = min(dist(c, q) for q in pal)
                cost += n * near[c]
        return cost
    for _ in range(tries):
        by_pal = {}
        pals = [set() for _ in range(k)]
        for s, cnt in sorted(items, key=lambda it: (-len(it[0]), rnd.random())):
            exact = [p for i, p in enumerate(pals) if len(p | s) <= PAL_CAP[i]]
            if exact:
                min(exact, key=lambda p: (len(p | s) - len(p), rnd.random())).update(s)
                continue
            def plan(i):
                p = pals[i]
                if len(p) == PAL_CAP[i]: return score(cnt, p), set()
                miss = sorted((c for c in s if c not in p),
                              key=lambda c: -cnt[c] * min((dist(c, q) for q in p), default=99))
                add = set(miss[:max(0, PAL_CAP[i] - len(p))])
                return tile_error(cnt, p | add, dist), add
            plans = [plan(i) for i in range(k)]
            i = min(range(k), key=lambda i: plans[i][0])
            pals[i].update(plans[i][1])
        err = sum(min(score(cnt, p) for p in pals) for s, cnt in items)
        cands.append((err, [sorted(p) for p in pals]))
        if err < best[0]:
            best = (err, [sorted(p) for p in pals])
        if best[0] == 0:
            break
    if keep: return sorted(cands, key=lambda e: e[0])[:None if merged else keep]
    return best[1], {c: c for s, _ in items for c in s}, best[0]
def flips(px):
    h = [r[::-1] for r in px]
    return {0: px, 0x800: h, 0x1000: px[::-1], 0x1800: h[::-1]}
def quad_entries(m, bg, t):
    ents = []
    for word in m.cell(bg, t):
        key = word & 0x1fff if bg == 0 else ('B', word & 0x1fff)
        if m.anim_group(bg, word):
            key = ('anim', bg, word & 0x1fff)
        ents.append((key, ((word >> 3) & 0x800) | ((word >> 3) & 0x1000), bool(word & 0x2000)))
    return ents
def anim_groups(m):
    groups = {}
    for slot, (speed, frames) in enumerate(m.anim12[:8]):
        groups[('bg12', slot)] = (speed, frames)
    if m.anim3:
        groups[('bg3',)] = (m.anim3['speed'], m.anim3['frames'])
    out = {}
    for g, (speed, frames) in groups.items():
        uniq = list(dict.fromkeys(frames))
        out[g] = dict(speed=speed, uniq=uniq, seq=[uniq.index(f) for f in frames])
    return out
LAMP_MAPS = {0x29, 0x2B, 0x30, 0x32, 0x6D, 0x6E, 0x70, 0x9A, 0xDB}
BG3_AS_SPRITE = {0x2A, 0x17}
LIGHT_BEHIND = {0x64: ((34, 5, 35, 8),)}
LIGHT_OVER = {0x10B, 0x10D, 0x10F, 0x112}

BG3_SHIFTED = {0xD8}
def bg3_rows(m, size):
    w3, h3, rows3 = m.layers[2]
    if m.id not in BG3_SHIFTED:
        return w3, h3, rows3
    sx, sy = m.prop.shift[1]
    w, h = size
    return w, h, [[rows3[(y + sy) % h3][(x + sx) % w3] for x in range(w)] for y in range(h)]
def bg3_locked(m):
    sm = m.scroll_mode
    return m.scrolls_with_bg1(2) or (m.id in BG3_SHIFTED and sm[2:4] == (0, 0) and sm[6:8] == (16, 16))
WATER_MAPS = {0x4B, 0x5B, 0xBB, 0xBC, 0xBD, 0x9F, 0x9D, 0xA9, 0x143, 0x144, 0x14C, 0x11C}
WATER_WAVE = (0, 1, 1, 1, 0, -1, -1, -1)
WATER_PHASES = (0, 2, 4, 6)
WATER_SPEED = 0x0040
WATER_FREEZE, WATER_MERGE = 0, 8
WATER_CANON = WATER_MAPS - {0x9D, 0x9F}

WATER_SEA = {0xBB: dict(tiles={0xF4: 0x07}, event='_ca8d22')}

WATER_ANIM3 = {0x71, 0xA8}
WATER_ANIM3_SPEED = 0x80
WATER_STILL = {0x9C}
def event_bg_mods(disasm, label, bg):
    src = open(os.path.join(disasm, 'src/event/event_main.asm')).read()
    body = src[src.index('\n' + label + ':'):]
    body = body[:body.index('\n        return')]
    out = []
    for g in re.finditer(r'mod_bg_tiles BG(\d), \{(\d+), (\d+)\}, \{(\d+), (\d+)\}((?:\s*\.byte[^\n]*)+)', body):
        if int(g.group(1)) != bg:
            continue
        x, y, w, h = (int(g.group(k)) for k in range(2, 6))
        vals = [int(v, 16) for v in re.findall(r'\$(\w\w)', g.group(6))]
        assert len(vals) == w * h, (label, x, y)
        out.append((x, y, w, h, vals))
    return out
def bake_water(m, maps, cells, refs, groups, md, keep_ids, orig1=None):
    L = 0 if (m.cmath[0] & 3) == 1 else 1
    assert (m.cmath[0] & 3) in (1, 2), m.cmath
    w3, h3, rows3 = m.layers[2]
    H3, W3 = h3 * 16, w3 * 16
    def plane(rows3, f=None):
        c = [[0] * W3 for _ in range(H3)]
        for y, r in enumerate(rows3):
            for x, t in enumerate(r):
                for q, word in enumerate(m.cell(2, t)):
                    px3 = m.tile_pixels(2, word) if f is None else m.tile_pixels_frame(2, word, f)
                    for yy, row in enumerate(px3):
                        c[y * 16 + (q >> 1) * 8 + yy][x * 16 + (q & 1) * 8:x * 16 + (q & 1) * 8 + 8] = row
        return c
    c3 = plane(rows3)
    if m.id in WATER_ANIM3:
        frames3 = list(dict.fromkeys(m.anim3['frames']))
        phases = [(plane(rows3, f), None) for f in frames3]
        c3 = phases[0][0]
    elif m.id in WATER_STILL:
        phases = [(None, None)]
    else:
        phases = [(None, ph) for ph in WATER_PHASES]
    canon = {}
    planes = [(c3 if cp is None else cp, ph) for cp, ph in phases]
    if m.id in WATER_ANIM3 or m.id in WATER_CANON:
        w2_, h2_, rows2_ = m.layers[L]
        seen = {}
        for y in range(h2_):
            for x in range(w2_):
                for q, word in enumerate(m.cell(L, rows2_[y][x])):
                    if m.anim_group(L, word):
                        continue
                    x0_, y0_ = x * 16 + (q & 1) * 8, y * 16 + (q >> 1) * 8
                    p2 = tuple(map(tuple, m.tile_pixels(L, word)))
                    sig = tuple(tuple(tuple(cp[y0_ + i][x0_:x0_ + 8]) for i in range(8)) for cp, _ in planes)
                    if not any(v for r in p2 for v in r):
                        continue
                    if not any(v for r in sig[0] for v in r):
                        continue
                    if len(set(sig)) == 1 and any(m.colors[v] == 0 for r in sig[0] for v in r if v):
                        continue
                    seen.setdefault(p2, {}).setdefault(sig, [0, (x0_, y0_)])[0] += 1
        if seen:
            open_water = max(seen, key=lambda k: sum(n for n, _ in seen[k].values()))
            for p2, sigs in seen.items():
                if p2 == open_water:
                    continue
                canon[p2] = max(sigs.values(), key=lambda v: v[0])[1]
    sea_cfg = WATER_SEA.get(m.id, {})
    c3sea, at_sea = None, set()
    if sea_cfg.get('event'):
        rows3s = [list(r) for r in rows3]
        for x0_, y0_, w_, h_, vals in event_bg_mods(m.data.d, sea_cfg['event'], 3):
            for k, v in enumerate(vals):
                rows3s[y0_ + k // w_][x0_ + k % w_] = v
                at_sea.add((x0_ + k % w_, y0_ + k // w_))
        c3sea = plane(rows3s)
        rows1, rows2 = m.layers[0][2], m.layers[1][2]
        def whole(t1, t2):
            return all(all(v for r in m.tile_pixels(0, w1) for v in r) and (w1 & 0x2000 or not w2 & 0x2000)
                       for w1, w2 in zip(m.cell(0, t1), m.cell(1, t2)))
        at_sea = {(x, y) for x, y in at_sea if whole(rows1[y][x], rows2[y][x])}
    col = m.colors
    dark_dither = m.id in WATER_ANIM3
    half = lambda a, b: sum(((((a >> s) & 31) + ((b >> s) & 31)) >> 1) << s for s in (0, 5, 10))
    blend = {}
    def mix(cb, cw):
        if (cb, cw) not in blend:
            near = cc.nearest if m.id in WATER_ANIM3 else cc.nearest_tinted
            blend[cb, cw] = cc.md_word(near(bgr555_to_rgb(half(col[cb], col[cw]))))
        return blend[cb, cw]
    def frame(px2, x0, y0, ph, c=c3):
        out, wet = [], False
        Hc, Wc = len(c), len(c[0])
        for yy, row in enumerate(px2):
            y = y0 + yy
            sy = (y + (WATER_WAVE[(y + ph) & 7] if ph is not None else 0)) % Hc
            r = []
            for xx, cb in enumerate(row):
                cw = c[sy][(x0 + xx) % Wc]
                if cb and cw and dark_dither and col[cw] == 0:
                    r.append(md(cb) if (x0 + xx + y) & 1 else md(cw)); wet = True
                elif cb and cw:
                    r.append(mix(cb, cw)); wet = True
                else:
                    r.append(md(cb))
            out.append(r)
        return out, wet
    w, h, rows = m.layers[L]
    new_cells, placed = {}, {}
    water_reps = []
    def quad(word, x0, y0, c=c3):
        g = m.anim_group(L, word)
        if g:
            fr = [frame(m.tile_pixels_frame(L, word & 0x1fff, f), x0, y0, phases[0][1] and 0, c) for f in groups[g]['uniq']]
            if not any(wt for _, wt in fr):
                return None
            px = [f for f, _ in fr]
            key = ('anim', L, word & 0x1fff, tuple(tuple(map(tuple, f)) for f in px))
        else:
            if canon:
                at = (x0, y0)
                here = [tuple(tuple(cp[y0 + i][x0:x0 + 8]) for i in range(8)) for cp, _ in planes]
                if m.id in WATER_ANIM3 and not any(v for r in here[0] for v in r):
                    return None
                if any(v for r in here[0] for v in r) and (len(set(here)) > 1 or not any(col[v] == 0 for r in here[0] for v in r if v)):
                    x0, y0 = canon.get(tuple(map(tuple, m.tile_pixels(L, word))), (x0, y0))
                fr = [frame(m.tile_pixels(L, word), x0, y0, ph, c if cp is None else cp) for cp, ph in phases]
                if (x0, y0) != at and m.id in WATER_CANON:
                    own = [frame(m.tile_pixels(L, word), *at, ph, c if cp is None else cp) for cp, ph in phases]
                    moving = lambda fs: [(yy, xx) for yy in range(8) for xx in range(8) if any(f[yy][xx] != fs[0][0][yy][xx] for f, _ in fs)]
                    w_, h_, rows_ = m.layers[1 - L]
                    other = m.cell(1 - L, rows_[(at[1] // 16) % h_][(at[0] // 16) % w_])[(at[1] % 16 // 8) * 2 + at[0] % 16 // 8]
                    opaque = m.tile_pixels(1 - L, other)
                    front = (word & 0x2000 or not other & 0x2000) if L == 0 else (word & 0x2000 and not other & 0x2000)
                    seen = lambda pos: not opaque[pos[0]][pos[1]] or front
                    mo, mc = moving(own), moving(fr)
                    if not mo or not mc or (any(seen(v) for v in mo) and not any(seen(v) for v in mc)):
                        fr = own
            else:
                fr = [frame(m.tile_pixels(L, word), x0, y0, ph, c if cp is None else cp) for cp, ph in phases]
            if not any(wt for _, wt in fr):
                return None
            px = [f for f, _ in fr]
            sig = tuple(tuple(map(tuple, f)) for f in px)
            flat = [sum(f, ()) for f in sig]
            dif = lambda u, v: sum(p != q for p, q in zip(u, v))
            if all(dif(flat[0], f) <= WATER_FREEZE for f in flat[1:]):
                key = ('B' if L else 'A', 'water', sig[0])
            else:
                key = ('water', sig) if L else ('water', sig, 'A')
                if key not in refs and WATER_MERGE:
                    for rk, rf in water_reps:
                        if sum(dif(u, v) for u, v in zip(flat, rf)) <= WATER_MERGE:
                            key = rk
                            break
                    else:
                        water_reps.append((key, flat))
            px = px[0] if key[0] in ('A', 'B') else px
        refs.setdefault(key, px)
        return key
    for y in range(h):
        for x in range(w):
            t = maps[L][y][x]
            ents = list(cells[L][t])
            wet_any = False
            for q, word in enumerate(m.cell(L, t)):
                key = quad(word, x * 16 + (q & 1) * 8, y * 16 + (q >> 1) * 8, c3sea if (x, y) in at_sea else c3)
                if key is None:
                    continue
                ents[q] = (key, 0, bool(word & 0x2000))
                wet_any = True
            if wet_any:
                placed[x, y] = tuple(ents)
    for t2, t3 in sea_cfg.get('tiles', {}).items():
        sea = [[0] * 16 for _ in range(16)]
        for q, word in enumerate(m.cell(2, t3)):
            for yy, row in enumerate(m.tile_pixels(2, word)):
                sea[(q >> 1) * 8 + yy][(q & 1) * 8:(q & 1) * 8 + 8] = row
        ents = list(cells[1][t2])
        for q, word in enumerate(m.cell(1, t2)):
            key = quad(word, (q & 1) * 8, (q >> 1) * 8, sea)
            if key is not None:
                ents[q] = (key, 0, bool(word & 0x2000))
        cells[1][t2] = ents
    if not placed:
        return 0
    if L == 0:
        ids = {}
        for (x, y), ents in placed.items():
            k = (maps[0][y][x], ents)
            if k not in ids:
                ids[k] = 256 + len(orig1)
                orig1.append(k[0])
                cells[0][ids[k]] = list(ents)
            maps[0][y][x] = ids[k]
    else:
        ids = bake_ids(maps, cells, placed, keep_ids, w, h)
    seq = list(range(len(phases)))
    if m.id in WATER_ANIM3:
        seq = [frames3.index(f) for f in m.anim3['frames']]
    if len(phases) > 1:
        groups[('water',)] = dict(speed=WATER_ANIM3_SPEED if m.id in WATER_ANIM3 else WATER_SPEED, uniq=list(range(len(phases))), seq=seq)
    return len(ids)
def bake_ids(maps, cells, placed, keep_ids, w, h):
    still = {maps[1][y][x] for y in range(h) for x in range(w) if (x, y) not in placed} | set(keep_ids)
    free = (i for i in range(1, 512) if i not in still)
    ids = {}
    for (x, y), ents in placed.items():
        if ents not in ids:
            ids[ents] = next(free)
            cells[1][ids[ents]] = list(ents)
        maps[1][y][x] = ids[ents]
    for t in [t for t in cells[1] if t not in still and t not in ids.values()]:
        del cells[1][t]
    return ids
def merge_bg3(m, maps, cells, refs, groups, pending, events=()):
    uniq3 = groups[('bg3',)]['uniq'] if ('bg3',) in groups else [None]
    md = lambda c: m.md_tbl[c] if c else None
    px3 = lambda w3, f: m.tile_pixels(2, w3) if f is None else m.tile_pixels_frame(2, w3, f)
    blank = lambda t3: not any(c for w3 in m.cell(2, t3) for f in uniq3 for r in px3(w3, f) for c in r)
    if m.layers[2]:
        w, h, rows3 = bg3_rows(m, (len(maps[0][0]), len(maps[0])))
        empty = max(set(t for r in rows3 for t in r), key=lambda t: (m.id not in BG3_SHIFTED or blank(t),
                                                                     sum(r.count(t) for r in rows3)))
        placed = [(x, y, rows3[y][x]) for y in range(min(h, len(maps[0]))) for x in range(min(w, len(maps[0][0])))
                  if rows3[y][x] != empty]
    else:
        placed = []
    if m.id in BG3_AS_SPRITE | LAMP_MAPS:
        placed = []
    events = sorted((x, y, t3) for x, y, t3 in events
                    if y < len(maps[0]) and x < len(maps[0][0]) and not blank(t3))
    orig = lambda bg, x, y: m.layers[bg][2][y][x]
    math = m.bg3_math()
    def blend(under, top):
        if math == 'opaque':
            return top
        sub, half = math
        v = [u - t if sub else u + t for u, t in zip(under, top)]
        return tuple(max(0, min(255, x // 2 if half else x)) for x in v)
    dither = math != 'opaque' and not flame_solid(m)
    merge_b = m.scrolls_with_bg1(1)
    acc = {}
    for x, y, t3 in placed + events:
        for w1, w2, w3 in zip(m.cell(0, orig(0, x, y)), m.cell(1, orig(1, x, y)), m.cell(2, t3)):
            p1, p2 = m.tile_pixels(0, w1), m.tile_pixels(1, w2)
            for f in uniq3:
                for yy, r in enumerate(px3(w3, f)):
                    for xx, c in enumerate(r):
                        if c:
                            b = blend(m.rgb(p1[yy][xx] or p2[yy][xx] or 0), m.rgb(c))
                            a = acc.setdefault(c, [0, 0, 0, 0])
                            for i in range(3):
                                a[i] += b[i]
                            a[3] += 1
    added = {c: nearest_md(tuple(a[i] // a[3] for i in range(3))) for c, a in acc.items()}
    def steam_frames(w3):
        return [[[added[c] if c and ((x + y) & 1 or not dither) else None for x, c in enumerate(r)]
                 for y, r in enumerate(px3(w3, f))] for f in uniq3]

    solid = None
    if m.id in FIRE_ADD_MAPS:
        assert math == (False, False)
        def tinted(c):
            v = list(m.rgb(c))
            for cs, chans, steps in FIRE_ADD_MAPS[m.id]:
                if c in cs:
                    for i in chans: v[i] = max(0, v[i] - steps * 8)
            return v
        sums = {}
        for x, y, t3 in events:
            for w1, w2, w3 in zip(m.cell(0, orig(0, x, y)), m.cell(1, orig(1, x, y)), m.cell(2, t3)):
                p1, p2 = m.tile_pixels(0, w1), m.tile_pixels(1, w2)
                for f in uniq3:
                    for r, r1, r2 in zip(px3(w3, f), p1, p2):
                        for c, a, b in zip(r, r1, r2):
                            if c:
                                e = sums.setdefault(c, [0, 0, 0, 0])
                                for i, v in enumerate(tinted(a or b)): e[i] += v
                                e[3] += 1
        solid = {}
        for c, e in sums.items():
            r, g, b = m.rgb(c)
            solid[c] = nearest_md((r, min(255, g + e[1] // e[3]), min(255, b + e[2] // e[3]))) | (m.md_tbl[c] & ~ANIM_MASK)
            m.md_tbl[c] = solid[c]
    def fire_frames(w3):
        if solid: return [[[solid[c] if c else None for c in r] for r in px3(w3, f)] for f in uniq3]
        return [[[m.md_tbl[c] if c and (x + y) & 1 else None for x, c in enumerate(r)]
                 for y, r in enumerate(px3(w3, f))] for f in uniq3]
    fire = sorted({t3 for _, _, t3 in events})
    pal2 = fire_pal2(m, {c for t3 in fire for w3 in m.cell(2, t3) for f in uniq3 for r in px3(w3, f) for c in r if c}) if not solid else None
    if pal2:
        fire_frames = lambda w3: [[[pal2[c] if c else 0 for c in r] for r in px3(w3, f)] for f in uniq3]
        m.fire_on2 = True
    for t3 in fire:
        q = [fire_frames(w3) for w3 in m.cell(2, t3)]
        refs[('fire', t3)] = (None, [q[0][f] + q[2][f] + q[1][f] + q[3][f] for f in range(len(uniq3))])
    combos, lit_cache = {}, {}
    behind = lambda x, y: any(x0 <= x < x1 and y0 <= y < y1 for x0, y0, x1, y1 in LIGHT_BEHIND.get(m.id, ()))
    for n, (x, y, t3) in enumerate(placed):
        key = (orig(0, x, y), orig(1, x, y), t3, behind(x, y))
        if key not in combos:
            new = 256 + len(combos)
            combos[key] = new
            ents_a, ents_b = list(cells[0][key[0]]), list(cells[1][key[1]])
            for q, (w1, w2, w3) in enumerate(zip(m.cell(0, key[0]), m.cell(1, key[1]), m.cell(2, t3))):
                st = steam_frames(w3)
                if not any(c for f in st for r in f for c in r):
                    continue

                g1, g2 = (g if g and len(groups[g]['uniq']) > 1 else None for g in (m.anim_group(0, w1), m.anim_group(1, w2)))
                p1h, p2h = bool(w1 & 0x2000), bool(w2 & 0x2000)
                if (g1 and not g2 and p1h >= p2h) or (g2 and not g1 and p2h and not p1h):
                    tb, tw, ow = (0, w1, w2) if g1 else (1, w2, w1)
                    below = m.tile_pixels(1 - tb, ow)
                    tag = (tw & 0xc000, ow, w3)
                    gkey, bkey = ('anim', tb, tw & 0x1fff, ('glow',) + tag), ('anim', tb, tw & 0x1fff, ('glowB',) + tag)
                    g3 = px3(w3, uniq3[0])
                    plate = sum(1 for r in m.tile_pixels(tb, tw) for c in r if c) >= 48
                    grey = lambda c: plate and c and max(m.rgb(c)) - min(m.rgb(c)) < 40
                    def lit(c, b, g, s):
                        if s is not None: return s
                        return md(b if g and b and grey(c) else c or b)
                    refs[gkey] = [[[lit(c, b, g, s) for c, b, g, s in zip(r, rb, rg, rs)]
                                   for r, rb, rg, rs in zip(m.tile_pixels_frame(tb, tw, f), below, g3, st[0])]
                                  for f in groups[g1 or g2]['uniq']]
                    refs[bkey] = refs[gkey]
                    refs[('glow', gkey)] = ([[None] * 8 for _ in range(8)], bkey)
                    ents_a[q], ents_b[q] = (gkey, 0, p1h if g1 else p2h), (bkey, 0, p1h if g1 else p2h)
                    continue
                if g1 or g2:
                    continue
                p1 = [[md(c) for c in r] for r in m.tile_pixels(0, w1)]
                p2 = [[md(c) for c in r] for r in m.tile_pixels(1, w2)]
                hi1, hi2 = bool(w1 & 0x2000), bool(w2 & 0x2000)
                if hi1:
                    refs[('s1', w1, w3)] = (p1, st)
                    ents_a[q] = (('s1', w1, w3), 0, not key[3])
                    continue
                if any(c for r in p1 for c in r) and not merge_b:
                    refs[('s1', w1, w3)] = (p1, st)
                    ents_a[q] = (('s1', w1, w3), 0, False)
                    continue
                hi2 = hi2 and any(c for r in p2 for c in r)
                if hi2 and math == (False, True) and m.prop.bg3_fg and any(c for r in p1 for c in r):
                    k2 = ('s1', 'bg2', w2, w3)
                    refs[k2] = (p2, st)
                    ents_a[q], ents_b[q] = (k2, 0, not key[3]), cells[0][key[0]][q]
                    continue
                if any(c for r in p1 for c in r):
                    top, below = (p2, p1) if hi2 else (p1, p2)
                    comb = [[a if a is not None else b for a, b in zip(r1, r2)] for r1, r2 in zip(top, below)]
                    if hi2 and m.prop.bg3_fg:
                        fkey = ('s1', w1, w3, w2)
                        fsrc = ([[a if b is None else None for a, b in zip(r1, r2)] for r1, r2 in zip(p1, p2)], st)
                        fallback = (fkey, 0, not key[3])
                    else:
                        fkey, fsrc = ('s1', w1, w3), (p1, st)
                        fallback = (fkey, 0, False)
                    if len({c for r in comb for c in r if c is not None}) > 15:
                        refs[fkey] = fsrc
                        ents_a[q] = fallback
                        continue
                    refs[('12', w1, w2)] = comb
                    pending.append((new, q, ents_b[q], fallback, fsrc))
                    ents_b[q] = (('12', w1, w2), 0, hi2)
                refs[('steam', w3)] = (None, st)
                ents_a[q] = (('steam', w3), 0, m.prop.bg3_fg and not key[3])
            cells[0][new], cells[1][new] = ents_a, ents_b
        maps[0][y][x] = maps[1][y][x] = combos[key]
    return [k[0] for k in sorted(combos, key=combos.get)], events, fire
def steam_dist(a, b, dist):
    if dist is not field_dist or (a | b) & ANIM_TAG: return dist(a, b)
    lab = lambda w: cc.cielab(tuple(cc.DAC[(w >> s) & 7] for s in (1, 5, 9))) * 100
    return float(((lab(a) - lab(b)) ** 2).sum())
def fit_steam(steam, refs, pals, remap, dist=cdist, solid=False):
    for key, (base, frames) in steam.items():
        cols = {remap[c] for r in base for c in r if c is not None} if base else set()
        want = {remap.get(c, c) for f in frames for r in f for c in r if c is not None}
        cands = [p for p in pals if cols <= set(p)] or             [min(pals, key=lambda p: tile_error(Counter(c for r in base for c in r if c is not None), p, dist))]
        p = min(cands, key=lambda p: (len(want - set(p)) > PAL_CAP[pals.index(p)] - len(p), len(want - set(p)), len(p)))
        if solid:
            cnt = Counter(remap.get(c, c) for c in (s if s is not None else base[y][x] if base else None
                          for f in frames for y, sr in enumerate(f) for x, s in enumerate(sr)) if c is not None)
            p = min(pals, key=lambda p: (len(want - set(p)), tile_error(cnt, p, dist)))
        cap = PAL_CAP[pals.index(p)]
        out = []
        for f in frames:
            fr = []
            for y, sr in enumerate(f):
                row = []
                for x, c in enumerate(sr):
                    if c is None:
                        b = base[y][x] if base else None
                        if solid and b is not None and b not in p: b = min(p, key=lambda x: dist(remap.get(b, b), x))
                        row.append(b)
                        continue
                    c = remap.get(c, c)
                    if c not in p and len(p) < cap:
                        p.append(c); p.sort()
                    if c not in p:
                        c = min(p, key=lambda x: (dist if solid else lambda a, b: steam_dist(a, b, dist))(c, x))
                    remap.setdefault(c, c)
                    row.append(c)
                fr.append(row)
            out.append(fr)
        refs[key] = out
def fit_glow(glow, refs, pals, remap, dist=cdist):
    every = sorted({x for q in pals for x in q})
    near_any = {}
    def glow_col(s):
        s = remap.get(s, s)
        if s not in near_any:
            near_any[s] = min(every, key=lambda x: (dist(s, x), x))
        return near_any[s]
    for key, (top, bkey) in glow.items():
        if key not in refs:
            continue
        frames = [[[glow_col(s) if s is not None else (remap.get(c, c) if c is not None else None)
                    for s, c in zip(sr, r)] for sr, r in zip(top, f)] for f in refs[key]]
        cnt = Counter(c for f in frames for r in f for c in r if c is not None)
        nearest = lambda p, c: c if c in p else min(p, key=lambda x: dist(c, x))
        if len(pals) < 2:
            refs[key], refs[bkey] = frames, [[[None] * 8 for _ in range(8)] for _ in frames]
            continue
        best = min(((i, j) for i in range(len(pals)) for j in range(i + 1, len(pals))),
                   key=lambda ij: sum(n * min(dist(c, nearest(pals[k], c)) for k in ij) for c, n in cnt.items()))
        pa, pb = (pals[k] for k in best)
        on_a = {c: dist(c, nearest(pa, c)) < dist(c, nearest(pb, c)) for c in cnt}
        if sum(n for c, n in cnt.items() if on_a[c]) * 2 > sum(cnt.values()):
            pa, pb = pb, pa
            on_a = {c: dist(c, nearest(pa, c)) < dist(c, nearest(pb, c)) for c in cnt}
        if os.environ.get('GLOW_DEBUG'):
            print('SPLIT', key, file=sys.stderr)
            for c, n in cnt.most_common():
                print('   %-16s x%-3d A %-16s B %-16s %s' % (md_to_rgb(c & ANIM_MASK), n, md_to_rgb(nearest(pa, c) & ANIM_MASK),
                      md_to_rgb(nearest(pb, c) & ANIM_MASK), 'A' if on_a[c] else 'B'), file=sys.stderr)
        refs[key] = [[[nearest(pa, c) if c is not None and on_a[c] else None for c in r] for r in f] for f in frames]
        refs[bkey] = [[[nearest(pb, c) if c is not None else None for c in r] for r in f] for f in frames]
DOORS = {0x15: [0x04, 0x14], 0x17: [0x06, 0x16], 0x1c: [0x08, 0x09, 0x0a, 0x18, 0x19, 0x1a]}
def door_tiles(m):
    w, h, rows = m.layers[0]
    used = {t for r in rows for t in r}
    return {t for door, opened in DOORS.items() if door in used and m.tile_prop[door] != 0xf7
            and m.tile_prop[door] & 0x20 for t in opened} | ({0x12} if 0x13 in used else set())
def is_plane_b(key):
    return isinstance(key, tuple) and ((key[0] in ('B', '12') or key[0] == 'water' and key[-1] != 'A')
                                       or (key[0] == 'anim' and key[1] == 1))
BACKDROP = {0x15: 0x664, 0x27: 0x664,
            0x18: 0x442, 0x19: 0x442, 0x1A: 0x442, 0x1B: 0x442, 0x1C: 0x442, 0x1E: 0x442,
            0x68: 0x442, 0x69: 0x442, 0x6A: 0x442, 0x6B: 0x442,
            0x29: 0x246, 0x2A: 0x246, 0x2B: 0x246, 0x30: 0x246, 0x31: 0x246, 0x32: 0x246,
            0x33: 0x268, 0x34: 0x268, 0x48: 0x268, 0x49: 0x268, 0x72: 0x268,
            0x39: 0x204, 0x3A: 0x204, 0x3B: 0x204, 0x3C: 0x204, 0x3D: 0x204, 0x59: 0x204,
            0x4B: 0x422,
            0x4C: 0x442, 0x4D: 0x442, 0x4E: 0x442, 0x50: 0x442, 0x51: 0x442, 0x53: 0x442, 0x54: 0x442,
            0x55: 0x442, 0x56: 0x442, 0x58: 0x442,
            0xFA: 0x244}
def strip_backdrop(m, cells, refs, under):
    c = BACKDROP.get(m.id)
    if c is not None and c != m.md_tbl[0]:
        black = m.md_tbl[0]
        in_front = {e[0] for ents in cells[1].values() for e in ents if e[2]}
        for store in (refs, under):
            for key in list(store):
                if is_plane_b(key) and key not in in_front:
                    v = store[key]
                    fr = v if key[0] in ('anim', 'water') else [v]
                    fr = [[[None if p == c else black if p is None else p for p in r] for r in f] for f in fr]
                    store[key] = fr if key[0] in ('anim', 'water') else fr[0]
        return c
    return strip_black(m, cells, refs, under)
def strip_black(m, cells, refs, under):
    black = m.md_tbl[0]
    in_front = {e[0] for ents in cells[1].values() for e in ents if e[2]}
    for store in (refs, under):
        for key in list(store):
            if is_plane_b(key) and key not in in_front:
                v = store[key]
                fr = v if key[0] in ('anim', 'water') else [v]
                fr = [[[None if p == black else p for p in r] for r in f] for f in fr]
                store[key] = fr if key[0] in ('anim', 'water') else fr[0]
    return black
ANIM_TAG, ANIM_MASK = 0x1000, 0x0eee
EVENT_SOFT = 0x0001
def soft_pair(a, b):

    return bool(a & b & EVENT_SOFT) and (a & ~ANIM_MASK) == (b & ~ANIM_MASK)
EVENT_COLOURS = {
    0x75: [(49,), (55, 56, 57), (58,)],

    0x79: [(94, 115)],
}
_STAGE = [tuple(range(80, 111)), (111,)]
SOFT_EVENT_MAPS = {0xe7, 0xe9, 0xea, 0xeb, 0xef}
SPLIT_EVENT_MAPS = set(SOFT_EVENT_MAPS)
EVENT_COLOURS.update({mid: _STAGE for mid in SOFT_EVENT_MAPS})
for _m in (0x06, 0x0a):
    EVENT_COLOURS[_m] = [tuple(range(97, 112))]
    SOFT_EVENT_MAPS.add(_m)
EVENT_COLOURS[0x157] = [tuple(range(21, 25)) + tuple(range(32, 49)) + tuple(range(53, 120)),
                        tuple(range(17, 21)) + tuple(range(25, 32)) + tuple(range(49, 53)), (13, 14, 15)]
SOFT_EVENT_MAPS.add(0x157)

FLAME_SOLID = {0xFD}
FIRE_RAMP2 = {13: ((255, 246, 164), 10), 14: ((238, 139, 16), 13), 15: ((172, 90, 16), 12)}
FIRE_WORDS2 = {10: 0x6AC, 13: 0x04A, 12: 0x248}
def fire_pal2(m, used):
    if not used or any(c not in FIRE_RAMP2 or tuple(m.rgb(c)) != FIRE_RAMP2[c][0] for c in used): return None
    return {c: FIRE_RAMP2[c][1] for c in used}
def flame_solid(m): return m.id in FLAME_SOLID and not getattr(m, 'colours_only', False)
FIRE_ADD_MAPS = {0x157: ((set(EVENT_COLOURS[0x157][0]), (1, 2), 11), (set(EVENT_COLOURS[0x157][1]), (0, 1), 11))}
def flame_slots(ms, reduce):
    n = max([3 for m in ms if m.id in FIRE_ADD_MAPS or flame_solid(m)] or [0])
    PAL_CAP[0] -= n
    try: return reduce()
    finally: PAL_CAP[0] += n
FF6COL_MAPS = set()
def event_tags(mid, first):
    soft = EVENT_SOFT if mid in SOFT_EVENT_MAPS else 0
    return {c: ANIM_TAG | soft | ((first + g) << 13) for g, cs in enumerate(EVENT_COLOURS.get(mid, ())) for c in cs}
def ff6col_table(m, cram, tag, dith):
    if m.id not in EVENT_COLOURS and m.id not in FF6COL_MAPS: return None
    from colorconv_eval import index_image, stats
    cnt, _ = stats(index_image(m), len(m.colors))
    out, best = [0xff] * 32, [-1] * 32
    for c in range(1, len(m.colors)):
        if not c % 16 or c not in m.md_tbl: continue
        words = {m.md_tbl[c] | tag.get(c, 0)} | set(dith.get(c, ()))
        for s in range(min(32, len(cram))):
            if cram[s] in words and int(cnt[c]) > best[s]:
                best[s], out[s] = int(cnt[c]), c
    return out
def convert(m, k, layers=(0, 1), bg3=True, extra=None, dither=None, rule=None):
    dist, rule_dither = rule_parts(rule)
    if m.id in MAP_WORDS: dither = False
    plain = convert_(m, k, layers, bg3, extra, False, dist)
    if not (rule_dither if dither is None else dither): return plain
    try:
        d = convert_(m, k, layers, bg3, extra, rule_dither if dither is None else dither, dist)
    except KeyError:
        return plain
    if d['dithered'] and d['merged'] <= plain['merged'] + max(DITHER_APPROX, SMOOTH_APPROX * len(plain['tiles'])) and len(d['tiles']) <= max(len(plain['tiles']) * 1.1, len(plain['tiles']) + 8)             and (d['dithered'] and (rule_dither if dither is None else dither) != 'tint' or tint_helps([m], [plain], [d])):
        return d
    return plain
def tint_helps(maps, plain, trial):
    from colour_error import error, reference
    refs = [reference(m) for m in maps]
    e = lambda rs: sum(error(m, r, a)[0] for m, r, a in zip(maps, rs, refs))
    return e(trial) < e(plain)
def convert_(m, k, layers, bg3, extra, dither, dist=cdist):
    state = prepare(m, layers, bg3, extra, dither)
    stand = stand_out([m], m.md_tbl, state['dith'])
    if m.id in SPLIT_EVENT_MAPS and k == 2:
        pals, remap, _ = reduce_split(state['flat'], state['usage'], dist, stand)
    else:
        pals, remap, _ = flame_slots([m], lambda: reduce_colors(state['flat'], k, usage=state['usage'], dist=dist, refine=True, stand=stand))
    state['distance'] = dist
    add_pal0([m], pals)
    fit_layers(state, pals, remap)
    fit_glow(state['glow'], state['refs'], pals, remap, dist)
    return emit(state, pals)
def prepare(m, layers, bg3, extra, dither, table=None, dithers=None, tags=None):
    groups = anim_groups(m)
    if tags is None:
        tags = {c: ANIM_TAG | (i << 13) for i, c in enumerate(c for cs, _, _ in m.pal_anims() for c in cs)}
        tags.update(event_tags(m.id, len(tags)))
    tag = tags
    m.md_tbl = {c: v | tag.get(c, 0) for c, v in table.items()} if table is not None else colour_table(m)
    md = lambda c: (m.md_tbl[c] | tag.get(c, 0)) if c else None
    dith = (dithers if dithers is not None else dither_table(m, tag, dither == 'tint')) if dither else {}
    md_px = lambda rows: [[dith[c][(x + y) & 1] if c in dith else md(c) for x, c in enumerate(r)] for y, r in enumerate(rows)]
    refs = {}
    cells = {bg: {} for bg in layers}
    maps = {}
    for bg in layers:
        w, h, rows = m.layers[bg]
        maps[bg] = [list(r) for r in rows]
        for t in {t for r in rows for t in r} | (door_tiles(m) if bg == 0 else set()) | set((extra or {}).get(bg, ())):
            cells[bg][t] = quad_entries(m, bg, t)
            for (key, _, _), word in zip(cells[bg][t], m.cell(bg, t)):
                if key in refs:
                    continue
                g = m.anim_group(bg, word)
                if g:
                    refs[key] = [[[md(c) for c in r] for r in m.tile_pixels_frame(bg, word & 0x1fff, f)]
                                 for f in groups[g]['uniq']]
                else:
                    refs[key] = md_px(m.tile_pixels(bg, word & 0x1fff))
    orig1, pending, fire_cells, fire = [], [], [], []
    if bg3 and m.id in WATER_MAPS | WATER_ANIM3 | WATER_STILL and tuple(layers) == (0, 1) and m.layers[2]:
        assert m.cmath in ((0x42, 0x13, 0x17), (0x41, 0x13, 0x17)), m.cmath
        bake_water(m, maps, cells, refs, groups, md, (extra or {}).get(1, ()), orig1)
    events3 = (extra or {}).get(2, ())

    if bg3 and (m.layers[2] or events3) and tuple(layers) == (0, 1) and m.bg3_math() and bg3_locked(m):
        assert not orig1, 'a BG1 water bake and merge_bg3 on one map'
        orig1, fire_cells, fire = merge_bg3(m, maps, cells, refs, groups, pending, events3)
    steam = {key: v for key, v in refs.items() if isinstance(key, tuple) and key[0] in ('steam', 's1', 'fire')}
    under = {key: v for key, v in refs.items() if isinstance(key, tuple) and key[0] == '12'}
    glow = {key[1]: v for key, v in refs.items() if isinstance(key, tuple) and key[0] == 'glow'}
    for key in list(steam) + list(under) + [('glow', g) for g in glow]:
        del refs[key]
    backdrop = strip_backdrop(m, cells, refs, under)
    flat = {key: (sum(v, []) if isinstance(key, tuple) and key[0] in ('anim', 'water') else v) for key, v in refs.items()}
    unseen = getattr(m, 'unseen', {})
    usage = Counter(e[0] for bg in layers for y, row in enumerate(maps[bg]) for x, t in enumerate(row)
                    if (x, y) not in unseen.get(bg, ()) for e in cells[bg][t])
    return dict(m=m, layers=layers, groups=groups, tag=tag, dith=dith, refs=refs, cells=cells, maps=maps,
                orig1=orig1, pending=pending, steam=steam, under=under, glow=glow, backdrop=backdrop,
                fire=fire, fire_cells=fire_cells, flat=flat, usage=usage)
def fit_layers(state, pals, remap):
    refs, cells, pending, under, steam = (state[k] for k in ('refs', 'cells', 'pending', 'under', 'steam'))
    groups = state['groups']
    fits = lambda px: any({remap.get(c, c) for r in px for c in r if c is not None} <= set(p) for p in pals)
    for new, q, ent_b, ent_a, steam_src in pending:
        key = cells[1][new][q][0]
        if fits(under[key]):
            refs[key] = under[key]
        else:
            cells[1][new][q] = ent_b
            cells[0][new][q] = ent_a
            steam[ent_a[0]] = steam_src
    used = {e[0] for bg in cells for ents in cells[bg].values() for e in ents}
    steam = {key: v for key, v in steam.items() if key in used or key[0] == 'fire'}
    pal2 = getattr(state['m'], 'fire_on2', False) and bool(state['fire'])
    own2 = {key: steam.pop(key) for key in list(steam) if key[0] == 'fire'} if pal2 else {}
    fit_steam(steam, refs, pals, remap, state.get('distance', cdist), flame_solid(state['m']))
    refs.update({key: v[1] for key, v in own2.items()})
    fire_px = {key[1]: refs.pop(key) for key in list(refs) if isinstance(key, tuple) and key[0] == 'fire'}
    if ('bg3',) not in groups:
        for key in steam:
            if key[0] != 'fire':
                refs[key] = refs[key][0]
    state['steam'], state['fire_px'] = steam, fire_px
def emit(state, pals, defer_cram=False):
    m, layers, groups, tag, dith, refs, cells, maps, orig1, steam, backdrop, fire, fire_cells, fire_px = (
        state[k] for k in ('m', 'layers', 'groups', 'tag', 'dith', 'refs', 'cells', 'maps', 'orig1',
                          'steam', 'backdrop', 'fire', 'fire_cells', 'fire_px'))
    pal_sets = [set(p) for p in pals]
    distance = state.get('distance', cdist)
    is_anim = lambda key: isinstance(key, tuple) and (key[0] in ('anim', 'water') or (key[0] in ('steam', 's1') and ('bg3',) in groups))
    approximated = set()
    def palette_of(rows):
        cnt = Counter(c for r in rows for c in r if c is not None)
        pi = min(range(len(pals)), key=lambda i: (tile_error(cnt, pal_sets[i], distance), i))
        if tile_error(cnt, pal_sets[pi], distance):
            approximated.add(tuple(map(tuple, rows)))
        return pi
    chest = {}
    if 0 in cells and 0x13 in cells[0]:
        src = {}
        for t in (0x13, 0x12):
            for (key, _, _), w in zip(cells[0].get(t, ()), m.cell(0, t) if t in cells[0] else ()):
                if key in refs and not is_anim(key): src[key] = m.tile_pixels(0, w & 0x1fff)
        if src and not any(v is not None and v & ANIM_TAG for k in src for r in refs[k] for v in r):
            fits = []
            for i, p in enumerate(pals):
                own = [v for v in p if not v & ANIM_TAG]
                if not own: continue
                L = cc.cielab(np.array([cc.show(((v >> 1) & 7, (v >> 5) & 7, (v >> 9) & 7)) for v in own], float)) * 100
                near = {}
                for c in {c for px in src.values() for r in px for c in r if c}:
                    e = cie94((cc.cielab(np.asarray(m.rgb(c), float)) * 100)[None], L)
                    near[c] = (float(e.min()), own[int(e.argmin())])
                fits.append((sum(near[c][0] for px in src.values() for r in px for c in r if c), i,
                             {k: (i, [[near[c][1] if c else None for c in r] for r in px]) for k, px in src.items()}))
            if fits: chest = min(fits, key=lambda f: f[:2])[2]
    def index_px(px, pi):
        near = lambda c: c if c in pal_sets[pi] else min(pals[pi], key=lambda q: distance(c, q))
        return [[PAL_SLOTS[pi][pals[pi].index(near(c))] if c is not None else 0 for c in r] for r in px]
    tiles, tile_ids = [bytes(32)], {bytes(32): (0, 0)}
    ref_entry, animated = {}, {}
    for key, v in refs.items():
        if is_anim(key):
            animated[key] = v
            continue
        pi, v = chest[key] if key in chest else (palette_of(v), v)
        idx = index_px(v, pi)
        hit = None
        for fl, fv in flips(idx).items():
            b = pack_md_tile(fv)
            if b in tile_ids:
                hit = (tile_ids[b][0], fl); break
        if hit is None:
            b = pack_md_tile(idx)
            tile_ids[b] = (len(tiles), 0)
            tiles.append(b)
            hit = (len(tiles) - 1, 0)
        ref_entry[key] = (pi, hit[0], hit[1])
    def group_of(key):
        if key[0] == 'anim':
            return ('bg12', ((key[2] & 0x3ff) - 640) // 4)
        if key[0] == 'water':
            return ('water',)
        return ('bg3',)
    anim = []
    for g in sorted(groups):
        keys = [key for key in animated if group_of(key) == g]
        if not keys:
            continue
        first = len(tiles)
        frames = [bytearray() for _ in groups[g]['uniq']]
        for key in keys:
            fr = animated[key]
            pi = palette_of(sum(fr, []))
            for i, f in enumerate(fr):
                frames[i] += pack_md_tile(index_px(f, pi))
            ref_entry[key] = (pi, len(tiles), 0)
            tiles.append(None)
        f0 = frames[groups[g]['seq'][0]]
        for i in range(len(keys)):
            tiles[first + i] = bytes(f0[i * 32:i * 32 + 32])
        anim.append(dict(group=g, first=first, n=len(keys), speed=groups[g]['speed'],
                         seq=groups[g]['seq'], frames=[bytes(f) for f in frames]))

    fire_tile, fire_info = len(tiles), {}
    if fire:
        frames = [bytearray() for _ in fire_px[fire[0]]]
        for k, t3 in enumerate(fire):
            fr = fire_px[t3]
            on2 = getattr(m, 'fire_on2', False)
            pi = 2 if on2 else palette_of(sum(fr, []))
            fire_info[t3] = (pi, k, bool(m.cell(2, t3)[0] & 0x2000))
            for i, f in enumerate(fr):
                frames[i] += b''.join(pack_md_tile(f[j:j + 8] if on2 else index_px(f[j:j + 8], pi)) for j in range(0, 32, 8))
        seq = groups[('bg3',)]['seq'] if ('bg3',) in groups else [0]
        f0 = frames[seq[0]]
        tiles += [bytes(f0[j:j + 32]) for j in range(0, len(f0), 32)]
        if len(frames) > 1:
            anim.append(dict(group=('fire',), first=fire_tile, n=4 * len(fire), speed=groups[('bg3',)]['speed'],
                             seq=seq, frames=[bytes(f) for f in frames]))
    def md_word(ent):
        key, fl, pri = ent
        pi, ti, f = ref_entry[key]
        return ((0x8000 if pri else 0) | (pi << 13) | (f ^ fl) | ti) & 0xffff
    fmts = {}
    for bg in layers:
        n = max(256, max(cells[bg]) + 1)
        fmts[bg] = [[md_word(e) for e in cells[bg][t]] if t in cells[bg] else [0, 0, 0, 0] for t in range(n)]
    cram = []
    for i, p in enumerate(pals):
        row = [backdrop if i == 0 else 0] + [0] * 15
        for j, c in enumerate(p): row[PAL_SLOTS[i][j]] = c
        cram += row
    pal_anim = []
    for colors, frames, steps in ([] if defer_cram else m.pal_anims()):
        for j, c in enumerate(colors):
            if c in tag and tag[c] | m.md_tbl[c] in cram:
                for slot, word in enumerate(cram):
                    if word == tag[c] | m.md_tbl[c]:
                        pal_anim.append((slot, frames, [nearest_md(bgr555_to_rgb(st[j])) for st in steps]))
    ff6col = None if defer_cram else ff6col_table(m, cram, tag, dith)
    if not defer_cram: cram = [w & ANIM_MASK for w in cram]
    if not defer_cram: water_motion(state, pals, anim, fmts, tiles)
    return dict(tiles=tiles, cram=cram, ff6col=ff6col, pal_used=[len(p) for p in pals], pal_anim=pal_anim, fmts=fmts, maps=maps, orig1=orig1,
                fire=[(x, y, t3) + fire_info[t3] for x, y, t3 in fire_cells], fire_tile=fire_tile,
                refs=len(refs), merged=len(approximated), dithered=len(dith),
                ncolors=len({c for p in pals for c in p}) + (backdrop not in {c for p in pals for c in p}),
                pals=pals, anim=anim, backdrop=backdrop)
def water_motion(state, pals, anim, fmts, tiles):
    water = next((a for a in anim if a['group'] == ('water',)), None)
    if water is None:
        return
    keys = [k for k in state['refs'] if isinstance(k, tuple) and k[0] == 'water']
    assert len(keys) == water['n'], (len(keys), water['n'])
    lines = {w & 0x7ff: (w >> 13) & 3 for fmt in fmts.values() for q in fmt for w in q}
    frames = [bytearray(f) for f in water['frames']]
    distance = state.get('distance', cdist)
    for j, key in enumerate(keys):
        if len({bytes(f[32 * j:32 * j + 32]) for f in frames}) > 1:
            continue
        ln = lines.get(water['first'] + j)
        if ln is None:
            continue
        src, palette = state['refs'][key], dict(zip(PAL_SLOTS[ln], pals[ln]))
        best = None
        for y in range(8):
            for x in range(8):
                timeline = [f[y][x] for f in src]
                if None in timeline or len(set(timeline)) < 2:
                    continue
                byte, shift = 32 * j + y * 4 + x // 2, 0 if x & 1 else 4
                old = (frames[0][byte] >> shift) & 15
                if old not in palette:
                    continue
                for ph, c in enumerate(timeline):
                    for idx, v in palette.items():
                        if idx == old or ((c | v) & ANIM_TAG and (c & ~ANIM_MASK) != (v & ~ANIM_MASK)):
                            continue
                        cand = (distance(c, v) - distance(c, palette[old]), ph, byte, shift, idx)
                        best = cand if best is None or cand < best else best
        if best:
            _, ph, byte, shift, idx = best
            frames[ph][byte] = (frames[ph][byte] & ~(15 << shift)) | (idx << shift)
    water['frames'] = [bytes(f) for f in frames]
    f = water['frames'][water['seq'][0]]
    for j in range(water['n']):
        tiles[water['first'] + j] = f[32 * j:32 * j + 32]
def pool_tables(members, tint_only=False):
    from colorconv_eval import index_image, stats
    m = members[0][0]
    n = len(m.colors)
    cnt, adj, line = np.zeros(n), np.zeros((n, n)), np.zeros((n, n))
    for other, _ in members:
        assert other.colors == m.colors
        im = index_image(other)
        c, a = stats(im, n)
        cnt += c; adj += a; line += cc.line_pairs(im, [m.rgb(i) for i in range(n)])
    table = {}
    for p0 in range(0, n, 16):
        ix = list(range(p0 + 1, min(n, p0 + 16)))
        for i, g in zip(ix, cc.convert([m.rgb(i) for i in ix], cnt[ix], adj[np.ix_(ix, ix)], line[np.ix_(ix, ix)])):
            table[i] = map_word(m, i, cc.md_word(g))
        table[p0] = nearest_md(m.rgb(p0))
    timelines, tags = {}, []
    for other, _ in members:
        tag = {}
        for colors, frames, steps in other.pal_anims():
            for j, c in enumerate(colors):
                key = (c, frames, tuple(st[j] for st in steps))
                if key not in timelines: timelines[key] = len(timelines)
                tag[c] = ANIM_TAG | (timelines[key] << 13)
        tag.update(event_tags(other.id, len(timelines)))
        tags.append(tag)
    skip = set().union(*tags)
    items = [(int(i), m.rgb(i), int(cnt[i]), table[i]) for i in np.argsort(-cnt, kind='stable') if i % 16 and i not in skip]
    if not tint_only: return table, dither_pairs(items), tags
    imgs, rgbs = [index_image(o) for o, _ in members], [m.rgb(i) for i in range(n)]
    dith = dither_cap(dither_pairs(items, tint_only=True, smooth=smooth_share(imgs, rgbs)), dither_pairs(items, tint_only=True), imgs, rgbs, table)
    return table, dith, tags
NEAR_PX = 2
NEAR_CDIST = 12
NEAR_LOG = []
def _tile_pals(res):
    pals = {}
    for fmt in res['fmts'].values():
        for q in fmt:
            for w in q:
                pals.setdefault(w & 0x7ff, set()).add((w >> 13) & 3)
    return pals
def share_tiles(results, near_px=None):
    import numpy as np
    near_px = NEAR_PX if near_px is None else near_px
    tiles, ids = [bytes(32)], {bytes(32): (0, 0)}
    var_px, var_ref = bytearray(), []
    remaps = []
    for ri, res in enumerate(results):
        mutable = {i for a in res['anim'] for i in range(a['first'], a['first'] + a['n'])}
        mutable.update(range(res['fire_tile'], len(res['tiles'])))
        tpals = _tile_pals(res) if near_px else {}
        animslots = {s for s, _, _ in res.get('pal_anim', [])}
        cram = res['cram']
        mapping = {}
        for i, b in enumerate(res['tiles']):
            if i in mutable: continue
            if b not in ids:
                px = [[(b[y * 4 + x // 2] >> (4 if x % 2 == 0 else 0)) & 15 for x in range(8)] for y in range(8)]
                hit = None
                if near_px and var_px and i in tpals:
                    me = np.array(px, np.uint8).reshape(64)
                    allv = np.frombuffer(var_px, np.uint8).reshape(-1, 64)
                    cnt = (allv != me).sum(1)
                    best = None
                    for k in np.nonzero((cnt > 0) & (cnt <= near_px))[0]:
                        dpos = np.nonzero(allv[k] != me)[0]
                        err, ok = 0, True
                        for q in dpos:
                            a, c = int(me[q]), int(allv[k][q])
                            if a == 0 or c == 0: ok = False; break
                            for p in tpals[i]:
                                if p * 16 + a in animslots or p * 16 + c in animslots: ok = False; break
                                e = cdist(cram[p * 16 + a], cram[p * 16 + c])
                                if e > NEAR_CDIST: ok = False; break
                                err += e
                            if not ok: break
                        if ok and (best is None or err < best[0]): best = (err, k)
                    del allv
                    if best is not None:
                        hit = var_ref[best[1]]
                        NEAR_LOG.append((ri, i, hit[0], hit[1], sorted(tpals[i]), best[0]))
                if hit is not None:
                    ids[b] = hit
                else:
                    ti = len(tiles); tiles.append(b)
                    for fl, v in flips(px).items():
                        ids.setdefault(pack_md_tile(v), (ti, fl))
                        if near_px:
                            var_px.extend(c for row in v for c in row); var_ref.append((ti, fl))
            mapping[i] = ids[b]
        remaps.append(mapping)
    for res, mapping in zip(results, remaps):
        for i, b in enumerate(res['tiles']):
            if i not in mapping:
                mapping[i] = (len(tiles), 0); tiles.append(b)
    out = []
    for res, mapping in zip(results, remaps):
        def word(w):
            ti, fl = mapping[w & 0x7ff]
            if ti >= 0x800:
                if not os.environ.get('FF6_MEASURE'): raise ValueError('shared tile index exceeds nametable range')
                ti &= 0x7ff
            return (w & ~0x7ff) ^ fl | ti
        r = dict(res, tiles=tiles, fmts={bg: [[word(w) for w in q] for q in fmt] for bg, fmt in res['fmts'].items()},
                 anim=[dict(a, first=mapping[a['first']][0]) for a in res['anim']],
                 fire_tile=mapping[res['fire_tile']][0] if res['fire'] else len(tiles))
        out.append(r)
    return out
def reduce_split(refs, usage, dist, stand={}):
    def soft(px):
        cs = [c for r in px for c in r if c is not None]
        return 2 * sum(1 for c in cs if c & EVENT_SOFT) > len(cs)
    parts = [{k: v for k, v in refs.items() if soft(v)}, {k: v for k, v in refs.items() if not soft(v)}]
    caps, pals = list(PAL_CAP), []
    try:
        for i, part in enumerate(parts):
            PAL_CAP[0] = caps[i]
            pals.append(reduce_colors(part, 1, usage=usage, dist=dist, refine=True, stand=stand)[0][0] if part else [])
    finally:
        PAL_CAP[:] = caps
    return pals, {c: c for px in refs.values() for r in px for c in r if c is not None}, 0
def pool_distance(a, b):
    if a != b and (a | b) & ANIM_TAG and not soft_pair(a, b): return 1000000
    return cdist(a & ANIM_MASK, b & ANIM_MASK) if soft_pair(a, b) else cdist(a, b)
def convert_group(members, k=2, dither=None, tile_budget=None, rule=None, ghosts=()):
    distance, rule_dither = rule_parts(rule)
    if dither is None: dither = rule_dither
    real = len(members)
    if ghosts:
        import copy
        members = list(members)
        for m, extra in ghosts:
            m = copy.copy(m); m.colours_only = True
            members.append((m, extra))
    table, dith, tags = pool_tables(members, dither == 'tint')
    if distance is pool_distance and not any(tags): distance = cdist
    def run(use_dither, dith=dith):
        states = [prepare(m, (0, 1), True, extra, use_dither, table, dith, tag)
                  for (m, extra), tag in zip(members, tags)]
        flat = {(j, key): px for j, s in enumerate(states) for key, px in s['flat'].items()}
        usage = {(j, key): n for j, s in enumerate(states) for key, n in s['usage'].items()}
        stand = stand_out([m for m, _ in members], table, dith if use_dither else ())
        if any(m.id in SPLIT_EVENT_MAPS for m, _ in members):
            pals, remap, _ = reduce_split(flat, usage, distance, stand)
        else:
            pals, remap, _ = flame_slots([m for m, _ in members], lambda: reduce_colors(flat, k, usage=usage, dist=distance, refine=True, stand=stand))
        required = {c for px in flat.values() for row in px for c in row
                    if c is not None and c & ANIM_TAG and not c & EVENT_SOFT}
        if not required <= set().union(*map(set, pals)):
            raise ValueError('palette-animation colours do not fit this pool')
        for s in states: s['distance'] = distance
        add_pal0([s['m'] for s in states], pals)
        for s in states: fit_layers(s, pals, remap)
        for s in states: fit_glow(s['glow'], s['refs'], pals, remap, distance)
        emitted = [emit(s, pals) for s in states[:real]]
        out = share_tiles(emitted)
        if os.environ.get('NEAR_SHOTS'):
            for r, e in zip(out, share_tiles(emitted, 0)): r['_exact'] = e
        return out
    plain = run(False)
    if not dither or not dith or any(m.id in MAP_WORDS for m, _ in members): return plain
    have = {table[i] for i in table if i % 16 and i not in dith}
    dark = {i: pr for i, pr in dith.items() if pr[0] == 0 and (pr[1] == table[i] or pr[1] in have)}
    for pairs in [dith] + ([dark] if dither == 'tint' and dark and dark != dith else []):
        try:
            trial = run(True, pairs)
        except KeyError:
            continue
        nt, np_ = len(trial[0]['tiles']), len(plain[0]['tiles'])
        if tile_budget is not None and np_ <= tile_budget < nt: continue
        if sum(r['merged'] for r in trial) <= sum(r['merged'] for r in plain) + max(DITHER_APPROX, SMOOTH_APPROX * np_) and nt <= max(np_ * 1.1, np_ + 8) \
                and (dither != 'tint' or tint_helps([m for m, _ in members[:real]], plain, trial)):
            return trial
    return plain
def render_md(m, res, layers=(0, 1), rgb_of=None):
    import numpy as np
    from PIL import Image
    from snesgfx import md_to_rgb
    md_to_rgb = rgb_of or md_to_rgb
    tiles = res['tiles']
    dec = []
    for b in tiles:
        dec.append([[(b[y * 4 + x // 2] >> (4 if x % 2 == 0 else 0)) & 15 for x in range(8)] for y in range(8)])
    cram = res['cram']
    w, h = m.layers[0][0] * 16, m.layers[0][1] * 16
    out = np.tile(np.array(md_to_rgb(cram[0]), np.uint8), (h, w, 1))
    planes = {}
    for bg in layers:
        rows = res['maps'][bg]; lw, lh = len(rows[0]), len(rows)
        img = np.zeros((lh * 16, lw * 16, 3), np.uint8); opq = np.zeros((lh * 16, lw * 16), bool); pr = opq.copy()
        cache = {}
        for ty in range(lh):
            for tx in range(lw):
                t = rows[ty][tx]
                if t not in cache:
                    bi = np.zeros((16, 16, 3), np.uint8); bo = np.zeros((16, 16), bool); bp = bo.copy()
                    for q, wd in enumerate(res['fmts'][bg][t]):
                        px = dec[wd & 0x7ff]
                        if wd & 0x800: px = [r[::-1] for r in px]
                        if wd & 0x1000: px = px[::-1]
                        pi = (wd >> 13) & 3
                        oy, ox = (q >> 1) * 8, (q & 1) * 8
                        for y in range(8):
                            for x in range(8):
                                c = px[y][x]
                                if c:
                                    bi[oy + y, ox + x] = md_to_rgb(cram[pi * 16 + c]); bo[oy + y, ox + x] = True
                        bp[oy:oy + 8, ox:ox + 8] = bool(wd & 0x8000)
                    cache[t] = (bi, bo, bp)
                bi, bo, bp = cache[t]
                img[ty*16:ty*16+16, tx*16:tx*16+16] = bi; opq[ty*16:ty*16+16, tx*16:tx*16+16] = bo; pr[ty*16:ty*16+16, tx*16:tx*16+16] = bp
        planes[bg] = (img, opq, pr)
    for bg, p in ((1, False), (0, False), (1, True), (0, True)):
        if bg in planes:
            img, opq, pr = planes[bg]
            if opq.shape != (h, w):
                ry, rx = -(-h // opq.shape[0]), -(-w // opq.shape[1])
                img, opq, pr = (np.tile(v, (ry, rx, 1) if v.ndim == 3 else (ry, rx))[:h, :w] for v in (img, opq, pr))
            mask = opq & (pr == p)
            out[mask] = img[mask]
    return Image.fromarray(out)
def write_c(path, name, m, res):
    def arr(ctype, ident, vals, per=16, fmt='0x%04X'):
        lines = [', '.join(fmt % v for v in vals[i:i + per]) for i in range(0, len(vals), per)]
        return 'const %s %s[%d] = {\n    %s\n};\n' % (ctype, ident, len(vals), ',\n    '.join(lines))
    tiles = b''.join(res['tiles'])
    c = ['/* %x */' % m.id,
         '#include "%s.h"' % name,
         arr('u32', name + '_tiles', [int.from_bytes(tiles[i:i + 4], 'big') for i in range(0, len(tiles), 4)], 8, '0x%08X'),
         arr('u16', name + '_pal', res['cram'])]
    h = ['#pragma once', '#include <genesis.h>',
         '#define %s_NTILES %d' % (name.upper(), len(res['tiles'])),
         '#define %s_NPALS %d' % (name.upper(), len(res['cram']) // 16),
         '#define %s_W %d' % (name.upper(), m.prop.width), '#define %s_H %d' % (name.upper(), m.prop.height),
         'extern const u32 %s_tiles[];' % name, 'extern const u16 %s_pal[];' % name,
         'extern const u8 %s_tileprop[512];' % name]
    c.append(arr('u8', name + '_tileprop', list(m.tile_prop), 32, '0x%02X'))
    data, tbl = [], []
    for a in res['anim']:
        off = len(data)
        for f in a['frames']:
            data += [int.from_bytes(f[i:i + 4], 'big') for i in range(0, len(f), 4)]
        seq = a['seq'] + [0] * (8 - len(a['seq']))
        tbl.append('    { %d, %d, 0x%04X, %d, { %s }, %s_anim_data + %d },  /* %s */' % (
            a['first'], a['n'], a['speed'], len(a['seq']), ', '.join(map(str, seq)), name, off, '/'.join(map(str, a['group']))))
    c.append(arr('u32', name + '_anim_data', data or [0], 8, '0x%08X'))
    c.append('const MapAnim %s_anim[%d] = {\n%s\n};\n' % (name, max(1, len(tbl)), '\n'.join(tbl) or '    { 0 }'))
    h += ['#ifndef MAPANIM_DEFINED', '#define MAPANIM_DEFINED',
          '',
          '',
          '',
          'typedef struct { u16 first, ntiles, speed; u8 nsteps; u8 seq[8]; const u32 *frames; } MapAnim;',
          '#endif',
          '#define %s_NANIM %d' % (name.upper(), len(tbl)),
          'extern const MapAnim %s_anim[];' % name]
    c.append(arr('u8', name + '_bg1_orig', res['orig1'] or [0], 32, '0x%02X'))
    h.append('extern const u8 %s_bg1_orig[];' % name)
    for bg in res['fmts']:
        rows = res['maps'][bg]; lw, lh = len(rows[0]), len(rows)
        c.append(arr('u16', '%s_fmt%d' % (name, bg + 1), [w for q in res['fmts'][bg] for w in q]))
        c.append(arr('u16', '%s_map%d' % (name, bg + 1), [t for r in rows for t in r], 16, '0x%03X'))
        h += ['#define %s_MAP%d_W %d' % (name.upper(), bg + 1, lw), '#define %s_MAP%d_H %d' % (name.upper(), bg + 1, lh),
              'extern const u16 %s_fmt%d[];' % (name, bg + 1), 'extern const u16 %s_map%d[];' % (name, bg + 1)]
    open(os.path.join(path, name + '.c'), 'w').write('\n'.join(c))
    open(os.path.join(path, name + '.h'), 'w').write('\n'.join(h) + '\n')
if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--c', metavar='DIR', help='also write <name>.c/.h for SGDK into DIR')
    ap.add_argument('disasm'); ap.add_argument('map', type=lambda s: int(s, 0)); ap.add_argument('outdir')
    ap.add_argument('--name', default=None); ap.add_argument('--pals', type=int, default=3)
    ap.add_argument('--preview', action='store_true', help='also write SNES/Genesis comparison PNGs')
    a = ap.parse_args()
    d = FF6Data(a.disasm)
    m = d.load(a.map)
    name = a.name or 'map%03x' % a.map
    res = convert(m, a.pals)
    os.makedirs(a.outdir, exist_ok=True)
    o = lambda s: os.path.join(a.outdir, name + s)
    be = lambda ws: b''.join(w.to_bytes(2, 'big') for w in ws)
    open(o('_tiles.bin'), 'wb').write(b''.join(res['tiles']))
    open(o('_pal.bin'), 'wb').write(be(res['cram']))
    for bg in res['fmts']:
        open(o('_fmt%d.bin' % (bg + 1)), 'wb').write(be(w for q in res['fmts'][bg] for w in q))
        open(o('_map%d.bin' % (bg + 1)), 'wb').write(be(t for r in res['maps'][bg] for t in r))
    info = ('map 0x%x %s: %d tiles (%d bytes), %d tile refs, %d palettes, %d colors, %d tiles approximated\n'
            'layer sizes: %s  map size %dx%d\n' % (
        a.map, name, len(res['tiles']), 32 * len(res['tiles']), res['refs'], a.pals,
        res['ncolors'], res['merged'], [m.layers[b][:2] for b in res['fmts']], m.prop.width, m.prop.height))
    open(o('_info.txt'), 'w').write(info)
    print(info, end='')
    if a.c:
        write_c(a.c, name, m, res)
    if a.preview:
        from render import compose
        snes = compose(m, m.rgb, bg3_alpha=0)
        md = render_md(m, res)
        snes.save(o('_snes.png')); md.save(o('_md.png'))
        from PIL import Image
        both = Image.new('RGB', (snes.width * 2 + 8, snes.height), (255, 0, 255))
        both.paste(snes, (0, 0)); both.paste(md, (snes.width + 8, 0))
        both.save(o('_compare.png'))
