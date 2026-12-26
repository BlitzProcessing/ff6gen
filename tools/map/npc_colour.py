import re
import numpy as np
import colorconv as cc
import sprite_pals as sp
RGB = np.array([[round(v * 255 / 7) for v in (r, g, b)] for r in range(8) for g in range(8) for b in range(8)])
LAB = cc.cielab(RGB)
STRENGTH = 0.004
_D = None
_flips = None
def _dist():
    global _D
    if _D is None: _D = sp.dist_table()
    return _D
def frames(spr, disasm, g, fs):
    global _flips
    tiles = np.asarray(spr.pixels(g, fs), dtype=np.uint8).reshape(-1, 6, 8, 8)
    a = np.zeros((len(tiles), 24, 16), np.uint8)
    for i, (x, y) in enumerate(((0, 0), (0, 8), (8, 0), (8, 8), (0, 16), (8, 16))):
        a[:, y:y + 8, x:x + 8] = tiles[:, i]
    if _flips is None:
        src = open(disasm + '/src/field/sprite_data.asm', encoding='utf-8').read()
        _flips = {}
        for label in ('TopSpriteHFlip', 'BtmSpriteHFlip'):
            block = src.split(label + ':')[1].split('\n\n')[0]
            _flips[label] = [int(v, 16) for v in re.findall(r'\$([0-9a-f]{2})', block)]
    for label, ys in (('TopSpriteHFlip', slice(0, 16)), ('BtmSpriteHFlip', slice(16, 24))):
        for i, f in enumerate(fs):
            if _flips[label][f] & 0x40: a[i, ys, :] = a[i, ys, ::-1]
    return a
def counts(a, head_w=1):
    w = np.ones(a.shape, int)
    w[:, :8, :] = head_w
    c = np.bincount(a.ravel(), weights=w.ravel(), minlength=16)
    c[0] = 0
    return c
def adjacency(a):
    out = np.zeros((16, 16), int)
    for x, y in ((a[:, :, :-1], a[:, :, 1:]), (a[:, :-1, :], a[:, 1:, :])):
        ok = (x != 0) & (y != 0) & (x != y)
        np.add.at(out, (x[ok], y[ok]), 1)
    return out + out.T
def metric(grid, w, wh, adj, look, pals):
    D = _dist()
    gp, m = look
    q = np.array([0] + [sp.w2g(pals[gp][m[i] - 1]) for i in range(1, 16)])
    d = D[grid, q]
    distinct = grid[:, None] != grid[None, :]
    merged = (q[:, None] == q[None, :]) & distinct
    dl = LAB[grid, 0][:, None] - LAB[grid, 0][None, :]
    dq = LAB[q, 0][:, None] - LAB[q, 0][None, :]
    flip = (abs(dl) > cc.FLIP) & (dl * dq < 0)
    return (float(w @ d / (w.sum() or 1)), float(wh @ d / (wh.sum() or 1)),
            int((adj * merged).sum() // 2), int((adj * flip).sum() // 2))
def joint(spr, disasm, g, pal16, fs, today, pals, head_w):
    D = _dist()
    a = frames(spr, disasm, g, fs)
    grid = np.array([sp.w2g(v) for v in pal16])
    w, wh, adj = counts(a), counts(a, head_w), adjacency(a)
    if not wh.sum(): return today
    idx = np.flatnonzero(wh)
    ww = wh[idx] / wh[idx].sum()
    src = grid[idx]
    ad = adj[np.ix_(idx, idx)].astype(float)
    ad = ad / (ad.sum() / 2 or 1)
    dl = LAB[src, 0][:, None] - LAB[src, 0][None, :]
    clear = D[src[:, None], src[None, :]] > cc.MERGE_DE ** 2
    best = None
    for gp, pal in sorted(pals.items()):
        dst = np.array([sp.w2g(v) for v in pal])
        cost = D[src[:, None], dst[None, :]]
        def objective(sel):
            dq = LAB[dst[sel], 0][:, None] - LAB[dst[sel], 0][None, :]
            bad = (sel[:, None] == sel[None, :]) & clear
            flip = (abs(dl) > cc.FLIP) & (dq * dl <= 0)
            return float(ww @ cost[np.arange(len(idx)), sel] + STRENGTH * (ad * (bad + flip.astype(float))).sum() / 2)
        sel = cost.argmin(1)
        for _ in range(20):
            moved = False
            for i in sorted(range(len(idx)), key=lambda i: (-ww[i], int(idx[i]))):
                old = sel[i]; v0 = objective(sel); winner = old
                for j in range(15):
                    sel[i] = j
                    v = objective(sel)
                    if v < v0 - 1e-12: v0, winner = v, j
                sel[i] = winner
                moved |= winner != old
            if not moved: break
        score = objective(sel)
        m = sp.look_map(pal16, sp.sheet_usage(spr, g), pals, gpal=gp)[1]
        for i, j in zip(idx, sel): m[int(i)] = int(j) + 1
        if best is None or (score, gp) < best[:2]: best = (score, gp, m)
    result = (best[1], best[2])
    old, new = metric(grid, w, wh, adj, today, pals), metric(grid, w, wh, adj, result, pals)
    if new[2] > old[2] or new[3] > old[3] or new[0] > 1.1 * old[0] + 1e-12 or new[1] > 1.1 * old[1] + 1e-12:
        return today
    return result
SHOWN = np.array([[34 * v for v in (r, g, b)] for r in range(8) for g in range(8) for b in range(8)], float)
SLAB = cc.cielab(SHOWN)
TRIALS = (dict(hue=1.5, kc=1.0, con=1.0), dict(hue=1.5, kc=1.7, con=1.0), dict(hue=1.5, kc=1.0, con=2.0),
          dict(hue=1.5, kc=1.7, con=2.0), dict(hue=2.5, kc=1.5, con=1.5))
FIT_MERGE, FIT_FLIP, FIT_HEAD = 0.004, 0.01, 3
GAIN, SLACK = 2.0, 1.5
VIVID, KEEP, TURN, BIG = 0.35, 0.6, 30, 0.05
def _err(a, b, hue, kc):
    a, b = a[:, None], b[None]
    ca, cb = np.hypot(a[..., 1], a[..., 2]), np.hypot(b[..., 1], b[..., 2])
    dc2 = (ca - cb) ** 2
    dh2 = np.maximum((a[..., 1] - b[..., 1]) ** 2 + (a[..., 2] - b[..., 2]) ** 2 - dc2, 0)
    return (a[..., 0] - b[..., 0]) ** 2 + dc2 * np.where(cb < ca, kc * kc, 1) + hue * hue * dh2
class _Sheet:
    def __init__(self, a, rgb, pals):
        self.lab = cc.cielab(np.asarray(rgb, float))
        self.pl = {gp: SLAB[[sp.w2g(w) for w in p]] for gp, p in pals.items()}
        self.pals = pals
        a = np.unique(a.reshape(len(a), -1), axis=0).reshape(-1, 24, 16)
        self.use = [int(i) for i in np.flatnonzero(counts(a))]
        norm = lambda v: v / (v.sum() or 1)
        self.w, self.wt, self.h = norm(counts(a).astype(float)), norm(counts(a, FIT_HEAD).astype(float)), norm(counts(a[:, :9]).astype(float))
        self.ad, self.adh = adjacency(a).astype(float), adjacency(a[:, :9]).astype(float)
        d = self.lab[:, None] - self.lab[None]
        self.dl, self.clear = d[..., 0], np.sqrt((d ** 2).sum(-1)) > cc.MERGE_DE
    def fit(self, t):
        idx = np.array(self.use); n = len(idx)
        w = self.wt[idx]
        ad = (self.ad + (FIT_HEAD - 1) * self.adh)[np.ix_(idx, idx)]
        ad = ad / (ad.sum() / 2 or 1)
        x = self.dl[np.ix_(idx, idx)][:, :, None, None]
        best = None
        for gp in sorted(self.pl):
            U = w[:, None] * _err(self.lab[idx], self.pl[gp], t['hue'], t['kc'])
            y = (self.pl[gp][:, None, 0] - self.pl[gp][None, :, 0])[None, None]
            P = (t['con'] * (y - x) ** 2 + FIT_FLIP * ((abs(x) > cc.FLIP) & (x * y < 0)) +
                 FIT_MERGE * (np.eye(15, dtype=bool)[None, None] & self.clear[np.ix_(idx, idx)][:, :, None, None])) * ad[:, :, None, None]
            rng = np.random.default_rng(1)
            for start in range(12):
                sel = (U.argmin(1) if start == 0 else rng.integers(0, 15, n) if start > 5 else
                       np.array([rng.choice(np.argsort(U[i], kind='stable')[:4]) for i in range(n)]))
                for _ in range(40):
                    old = sel.copy()
                    for i in np.argsort(-w, kind='stable'):
                        sel[i] = int((U[i] + sum(P[i, j][:, sel[j]] for j in range(n) if j != i)).argmin())
                    if (old == sel).all(): break
                v = U[np.arange(n), sel].sum() + sum(P[i, j, sel[i], sel[j]] for i in range(n) for j in range(i))
                if best is None or v < best[0] - 1e-12: best = (v, gp, sel.copy())
        _, gp, sel = best
        m = [0] + [1 + int(q) for q in _err(self.lab[1:], self.pl[gp], t['hue'], t['kc']).argmin(1)]
        for i, j in zip(idx, sel): m[int(i)] = int(j) + 1
        return gp, m
    def score(self, look):
        gp, m = look
        q = np.vstack([self.lab[:1], self.pl[gp][[v - 1 for v in m[1:]]]])
        e = np.sqrt(np.diagonal(_err(self.lab, q, 2.0, 1.5))) * 100
        r = 0.0
        y = q[:, None, 0] - q[None, :, 0]
        merged = self.clear & (abs(q[:, None] - q[None]).sum(-1) < 1e-9)
        flip = (abs(self.dl) > cc.FLIP) & (self.dl * y < 0)
        for ad, k in ((self.ad, 1.0), (self.adh, 0.5)): r += k * float((ad * abs(self.dl - y)).sum() * 100 / (ad.sum() or 1))
        r += 0.3 * float((self.ad * (merged.astype(float) + flip)).sum() * 100 / (self.ad.sum() or 1))
        du = float(self.w @ e)
        return du + 0.5 * float(self.h @ e) + r, du
    def fades(self, look, today):
        c = lambda lab: np.hypot(lab[..., 1], lab[..., 2])
        s = c(self.lab)
        for i in self.use:
            if s[i] < VIVID or self.w[i] < 0.01: continue
            f = lambda l: c(self.pl[l[0]][l[1][i] - 1]) / s[i]
            if f(today) >= KEEP > f(look): return True
            h = lambda v: np.degrees(np.arctan2(v[2], v[1]))
            t = lambda l: abs((h(self.pl[l[0]][l[1][i] - 1]) - h(self.lab[i]) + 180) % 360 - 180)
            if self.w[i] >= BIG and t(today) <= TURN < t(look): return True
        return False
def field(spr, disasm, g, rgb, fs, today, pals):
    s = _Sheet(frames(spr, disasm, g, fs), rgb, pals)
    if not s.use: return today
    v0, u0 = s.score(today)
    best = (v0, today)
    for t in TRIALS:
        look = s.fit(t); v, u = s.score(look)
        if v < min(best[0] - 1e-9, v0 - GAIN) and u <= u0 + SLACK and not s.fades(look, today): best = (v, look)
    return best[1]
