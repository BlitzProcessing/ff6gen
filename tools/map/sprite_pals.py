import itertools, os
from collections import Counter
import numpy as np
GROUPS = {2: (1, 3, 4), 3: (0, 2, 5)}
CAP = 7

NOW_ERR = {
    'celes': 0.024448230862617493,
    'cyan': 0.003664775053039193,
    'edgar': 0.016658226028084755,
    'gau': 0.007917501963675022,
    'gogo': 0.0005910625914111733,
    'locke': 0.008042550645768642,
    'mog': 0.005084223113954067,
    'relm': 0.007390353363007307,
    'sabin': 0.023523971438407898,
    'setzer': 0.008485564962029457,
    'shadow': 0.0007568172877654433,
    'strago': 0.012384722009301186,
    'terra': 0.010428824461996555,
    'umaro': 0.002391447313129902,
}
from colorconv import STEPS as _STEPS
FIELD_PALS = {
    2: [0xA66, 0x68C, 0x222, 0x00C, 0x442, 0x8AA, 0x248, 0x080, 0xCEE, 0x6AC, 0x444, 0x448, 0x06A, 0x0AC, 0x642],
    3: [0xCAA, 0x868, 0x222, 0x4AC, 0x008, 0x046, 0x46C, 0xACE, 0x242, 0x844, 0x4C8, 0x8A8, 0xEEE, 0x86E, 0xE6A],
}
FIELD_SHOWN = {
    2: [0xA66, 0x46A, 0x000, 0x00A, 0x442, 0x8AA, 0x246, 0x060, 0xCEE, 0x6AC, 0x222, 0x248, 0x04A, 0x0AC, 0x422],
    3: [0xCAA, 0x646, 0x000, 0x2AC, 0x00A, 0x046, 0x24C, 0x8CE, 0x242, 0x844, 0x4CA, 0x6A8, 0xEEE, 0x86E, 0xE48],
}
if _STEPS == 'even': FIELD_SHOWN = FIELD_PALS
def refit(words, seen, floor={}):
    import colorconv as cc
    if cc.STEPS == 'even': return list(words)
    lv = lambda w: ((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7)
    ALL = np.array([cc.show(g) for g in cc.GEN], float)
    LT = cc.cielab(ALL)[:, 0] * 100
    lt = lambda w: float(LT[w2g(w)])
    out, C = list(words), {}
    for j, L in seen.items():
        S, w = np.array([a for a, _ in L], float), np.array([b for _, b in L], float)
        C[j] = (w[:, None] * cc.cie94_sq(S[:, None], ALL[None])).sum(0)
    for _ in range(4):
        for j in sorted(C, key=lambda j: -C[j].min()):
            for k in np.argsort(C[j], kind='stable'):
                q = g2w(int(k))
                if max(abs(a - b) for a, b in zip(lv(q), lv(words[j]))) > 1 or LT[k] < floor.get(j, -1): continue
                rest = [o for o in range(len(words)) if o != j and (o in C or words[o])]
                if any(out[o] == q and words[o] != words[j] for o in rest): continue
                if any(abs(lt(words[o]) - lt(words[j])) > 8 and (lt(words[o]) - lt(words[j])) * (lt(out[o]) - lt(q)) < -1e-6 for o in rest): continue
                out[j] = q
                break
    return out
def refit_battle(bset, rgb16, use):
    import colorconv as cc
    T, m16, rep, own = bset
    seen = {}
    for i, n in use.items():
        if i and m16[i]: seen.setdefault(m16[i] - 1, []).append((rgb16[i], n))
    skin = {m16[6] - 1: float(cc.cielab(np.array(rgb16[6], float))[0]) * 100 - 2} if use.get(6) else {}
    skin = {j: v for j, v in skin.items() if j in seen}
    return refit(T, seen, skin), m16, rep, own
BATTLE_WHITE = {'terra': (7, {9: 0x24A})}
WHITE = 0xCEE
def eye_white(bset, pal16, rgb16, use, k, shown):

    import colorconv as cc
    T, m16, _, _ = refit_battle(bset, rgb16, use)
    T, j = list(T), m16[k] - 1
    T[j] = WHITE
    show = lambda w: cc.show(((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7))
    near = lambda i: min((q for q in range(CAP) if q not in (j, m16[6] - 1)),
                         key=lambda q: float(cc.cie94_sq(np.array(rgb16[i], float), np.array(show(T[q]), float))))
    at = {i: j if i == 2 else near(i) if m16[i] - 1 == j else m16[i] - 1 for i in range(1, 16)}
    for i, w in shown.items(): T[at[i]] = w
    return battle_set(pal16, use, None, fit=(T, at))

def w2g(w): return ((w >> 1) & 7) * 64 + ((w >> 5) & 7) * 8 + ((w >> 9) & 7)
def g2w(g): return ((g // 64) << 1) | (((g // 8) % 8) << 5) | ((g % 8) << 9)

HUE_W = 2.0
_D = {}
def dist_table(hue_w=1.0):
    if hue_w not in _D:
        import colorconv as cc
        rgb = np.array([[round(v * 255 / 7) for v in (r, g, b)] for r in range(8) for g in range(8) for b in range(8)], float)
        lab = cc.cielab(rgb)
        d2 = ((lab[:, None, :] - lab[None, :, :]) ** 2).sum(-1)
        c = np.hypot(lab[:, 1], lab[:, 2])
        dc2 = (c[:, None] - c[None, :]) ** 2
        dl2 = (lab[:, None, 0] - lab[None, :, 0]) ** 2
        dh2 = np.maximum(d2 - dl2 - dc2, 0)
        _D[hue_w] = (dl2 + dc2 + hue_w * hue_w * dh2).astype(np.float32)
    return _D[hue_w]
def sheet_usage(spr, gfx, head_w=3):
    use = Counter()
    for n, t in enumerate(spr.pixels(gfx, range(len(spr.offs)))):
        k = head_w if n % 6 in (0, 2) else 1
        for row in t:
            for v in row: use[v] += k
    del use[0]
    return use
def weights(pal, use):
    w = np.zeros(512)
    for i, k in use.items(): w[w2g(pal[i])] += k
    return w / (w.sum() or 1)
class _Char:
    def __init__(self, w, pal=None, use=None, protect=(), apart=True):
        D = dist_table()
        self.w = w
        self.xs = np.nonzero(w)[0]
        self.wx = w[self.xs].astype(np.float32)
        self.Dx = D[self.xs]
        self.prot = None
        self.apart = apart
        groups = [tuple(i for i in (g if isinstance(g, tuple) else (g,)) if i in (use or ())) for g in protect]
        groups = [g for g in groups if g]
        if groups:
            self.idx = sorted(use)
            tot = sum(use.values())
            self.rg = [w2g(pal[i]) for i in self.idx]
            self.rwx = np.array([use[i] / tot for i in self.idx], np.float32)
            self.rDx = D[self.rg]
            k = [[self.idx.index(i) for i in g] for g in groups]
            self.prot = sorted(k, key=lambda rs: (-sum(self.rwx[r] for r in rs), rs))
            self.oth = [r for r in range(len(self.idx)) if not any(r in rs for rs in k)]
_subs = {}
def _protected(c, S, sub):
    Ds = c.rDx[:, S][:, sub]
    ns, m = sub.shape
    avail = np.ones((ns, m), bool)
    err = np.zeros(ns, np.float32)
    took = []
    ar = np.arange(ns)
    for rs in c.prot:
        d = np.where(avail, sum(c.rwx[r] * Ds[r] for r in rs), np.inf)
        j = np.argmin(d, 1)
        err += d[ar, j]
        if c.apart: avail[ar, j] = False
        took.append(j)
    if c.oth:
        d = np.where(avail[None], Ds[c.oth], np.inf).min(2)
        err += c.rwx[c.oth] @ d
    return err, took
def best_m(c, S, m):

    S = list(S)
    if (len(S), m) not in _subs:
        _subs[len(S), m] = np.array(list(itertools.combinations(range(len(S)), min(m, len(S)))), dtype=np.int16)
    sub = _subs[len(S), m]
    if c.prot:
        err = _protected(c, S, sub)[0]
    else:
        Dc = c.Dx[:, S]
        if m >= len(S):
            return float(c.wx @ Dc.min(1)), sorted(S)
        err = c.wx @ Dc[:, sub].min(2)
    k = int(np.argmin(err))
    return float(err[k]), [S[i] for i in sub[k]]
def assignment(c, S, m):
    S = list(S)
    sub = _subs[len(S), m]
    err, took = _protected(c, S, sub)
    k = int(np.argmin(err))
    T = [S[i] for i in sub[k]]
    out, used = {}, set()
    for rs, j in zip(c.prot, took):
        for r in rs: out[c.idx[r]] = T[j[k]]
        used.add(T[j[k]])
    rest = [t for t in T if t not in used] if c.apart else T
    D = dist_table(HUE_W)
    for r in c.oth:
        out[c.idx[r]] = min(rest, key=lambda t: (D[c.rg[r], t], t))
    return out
def kmedoid(w, k):
    D = dist_table()
    pts = np.nonzero(w)[0]
    ww, Dm = w[pts], D[pts]
    cur, sel = np.full(len(pts), 1e9), []
    for _ in range(k):
        cost = (ww[:, None] * np.minimum(cur[:, None], Dm)).sum(0)
        cost[sel] = 1e18
        j = int(np.argmin(cost)); sel.append(j); cur = np.minimum(cur, Dm[:, j])
    for _ in range(10):
        moved = False
        for i in range(len(sel)):
            oth = sel[:i] + sel[i + 1:]
            m0 = Dm[:, oth].min(1)
            cost = (ww[:, None] * np.minimum(m0[:, None], Dm)).sum(0)
            cost[oth] = 1e18
            j = int(np.argmin(cost))
            if cost[j] < cost[sel[i]] - 1e-12: sel[i] = j; moved = True
        if not moved: break
    return sel
def medoid(w, k, starts=12):
    D = dist_table()
    best = None
    for t in range(starts):
        if t == 0:
            S = kmedoid(w, k)
        else:
            r = np.random.default_rng(t); S = [int(q) for q in r.choice(512, k, replace=False)]
            pts = np.nonzero(w)[0]; ww = w[pts]; Dm = D[pts]
            for _ in range(20):
                moved = False
                for i in range(k):
                    m0 = Dm[:, S[:i] + S[i + 1:]].min(1)
                    cost = (ww[:, None] * np.minimum(m0[:, None], Dm)).sum(0)
                    j = int(cost.argmin())
                    if cost[j] < cost[S[i]] - 1e-12: S[i] = j; moved = True
                if not moved: break
        e = float(w @ D[:, S].min(1))
        if best is None or e < best[0] - 1e-12: best = (e, S)
    return best
def field_layout(spr, party):
    Dh = dist_table(HUE_W)
    pals, maps, err = {}, {}, {}
    for gp, ff6 in GROUPS.items():
        names = sorted(n for n, pi in party.items() if pi in ff6)
        chars = {}
        for n in names:
            pal, use = spr.pal(party[n]), sheet_usage(spr, n)
            chars[n] = _Char(weights(pal, use), pal, use)
        a = {n: 1.0 for n in names}
        best = None
        refit = os.environ.get('FF6_REFIT_SPRITE_PALS')
        for _ in range(40 if refit else 1):
            S = medoid(sum(a[n] * chars[n].w for n in names), 15, 3)[1] if refit else [w2g(w) for w in FIELD_PALS[gp]]
            e = {n: float(c.wx @ c.Dx[:, S].min(1)) for n, c in chars.items()}
            sc = max(max(e[n] - NOW_ERR[n] for n in names), 0) * 3 + sum(e.values())
            if best is None or sc < best[0]: best = (sc, S, e)
            for n in names:
                if e[n] > NOW_ERR[n]: a[n] *= 1.25
        _, S, e = best
        pals[gp] = [g2w(g) for g in S]
        for n in names:
            pal = spr.pal(party[n])
            maps[n] = [0] + [1 + min(range(15), key=lambda k: (Dh[w2g(pal[i]), S[k]], k)) for i in range(1, 16)]
            err[n] = e[n]
    return dict(pals=pals, maps=maps, err=err)
BATTLE_HEAD = 2.5
BATTLE_KEEP = {'edgar': {2: 6}}
BIG, DRIFT = .08, 12
def battle_own(rgb16, use, body=None):
    D, L, GL = cie94_dist(rgb16)
    alone = [i for i in PROTECT if i in use]
    w = np.array([0 if i in alone or not i else use.get(i, 0) for i in range(16)], float) / sum(use.values())
    S = own_fit(D, w, CAP - len(alone))
    if body:
        n = sum(body.values())
        big = [i for i in range(1, 16) if i not in alone and body.get(i, 0) >= BIG * n]
        if any(D[i, S].min() > DRIFT ** 2 for i in big):
            for i in big: w[i] += body[i] / n
            S = own_fit(D, w, CAP - len(alone))
    skin = [int(np.where(GL[:, 0] < L[i, 0] - 2, 1e9, D[i]).argmin()) for i in alone]
    at = {i: n for n, i in enumerate(alone)}
    for i in range(1, 16):
        if i not in at: at[i] = len(alone) + int(D[i, S].argmin())
    return [g2w(q) for q in skin + S], at
def own_fit(D, w, k):

    best = None
    for t in range(10):
        S, r = [], np.random.default_rng(t)
        while len(S) < k:
            c = w @ np.minimum((D[:, S].min(1) if S else np.full(16, 1e9))[:, None], D)
            c[S] = 1e18
            S.append(int(c.argmin()) if t == 0 else int(r.integers(512)))
        moved = True
        while moved:
            moved = False
            for i in range(k):
                c = w @ np.minimum(D[:, S[:i] + S[i + 1:]].min(1)[:, None], D)
                q = int(c.argmin())
                if c[q] < c[S[i]] - 1e-9: S[i] = q; moved = True
        e = w @ D[:, S].min(1)
        if best is None or e < best[0] - 1e-9: best = (e, S)
    return best[1]
PROTECT = (6,)
def rgb_dist(rgbs, hue_w=HUE_W):
    import colorconv as cc
    G = cc.cielab(np.array([[round(v * 255 / 7) for v in (r, g, b)] for r in range(8) for g in range(8) for b in range(8)], float))
    L = cc.cielab(np.array(rgbs, float))
    d2 = ((L[:, None] - G[None]) ** 2).sum(-1)
    dl2 = (L[:, None, 0] - G[None, :, 0]) ** 2
    dc2 = (np.hypot(L[:, 1], L[:, 2])[:, None] - np.hypot(G[:, 1], G[:, 2])[None]) ** 2
    return dl2 + dc2 + hue_w * hue_w * np.maximum(d2 - dl2 - dc2, 0)
def cie94_dist(rgbs):
    import colorconv as cc
    G = np.array([[round(v * 255 / 7) for v in (r, g, b)] for r in range(8) for g in range(8) for b in range(8)], float)
    R = np.array(rgbs, float)
    return cc.cie94_sq(R[:, None], G[None]), cc.cielab(R) * 100, cc.cielab(G) * 100
def armor_look(rgb16, use, pals):
    D = rgb_dist(rgb16)
    S = {gp: [w2g(w) for w in ws] for gp, ws in pals.items()}
    gp = min(S, key=lambda g: (sum(n * D[i, S[g]].min() for i, n in use.items()), g))
    return gp, [0] + [1 + int(D[i, S[gp]].argmin()) for i in range(1, 16)]
ARMOR_MIX, ARMOR_ODD = 3, 10
CHOCO_MIX, CHOCO_ODD = 13, 2
def light_dither(rgb16, look, pals, mix, odd, near=(), dl=20):

    import colorconv as cc
    gp, m = look
    col = [np.array(cc.show(((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7)), float) for w in pals[gp]]
    L = [float(cc.cielab(c)[0]) * 100 for c in col]
    err = lambda i, c: float(cc.cie94_sq(np.array(rgb16[i], float), c))
    k = m[mix] - 1
    j = min((j for j in range(len(col)) if j == k or abs(L[j] - L[k]) <= dl), key=lambda j: err(mix, (col[j] + col[k]) / 2))
    m = list(m)
    m[mix], m[odd] = 1 + j, 1 + k
    for i in near: m[i] = 1 + min(range(len(col)), key=lambda j: err(i, col[j]))
    return gp, m
def armor_battle(rgb16, use):

    import colorconv as cc
    from functools import lru_cache
    idx = sorted(use)
    G = np.array([cc.show((r, g, b)) for r in range(8) for g in range(8) for b in range(8)], float)
    C = np.array([use[i] for i in idx], float)[:, None] * np.sqrt(cc.cie94_sq(np.array([rgb16[i] for i in idx], float)[:, None], G[None]))
    @lru_cache(None)
    def one(mask):
        c = C[[a for a in range(len(idx)) if mask >> a & 1]].sum(0)
        return float(c.min()), int(c.argmin())
    @lru_cache(None)
    def best(mask, k):
        if not mask: return 0., ()
        if not k: return 1e18, ()
        lo = mask & -mask
        rest = sub = mask ^ lo
        got = (1e18, ())
        while True:
            e, q = one(sub | lo)
            e2, more = best(rest ^ sub, k - 1)
            if e + e2 < got[0]: got = (e + e2, ((sub | lo, q),) + more)
            if not sub: return got
            sub = (sub - 1) & rest
    sets = best((1 << len(idx)) - 1, CAP)[1]
    at = {i: k for k, (mask, _) in enumerate(sets) for a, i in enumerate(idx) if mask >> a & 1}
    at = {i: at.get(ARMOR_MIX if i == ARMOR_ODD else i, 0) for i in range(1, 16)}
    return [g2w(q) for _, q in sets], at
def look_map(pal16, use, pals, allowed=None, gpal=None):
    D = dist_table()
    use = use or {i: 1 for i in range(1, 16)}
    def cost(gp, cols):
        return sum(n * min(D[w2g(pal16[i]), w2g(q)] for q in cols) for i, n in use.items())
    if gpal is None:
        gpal = min(pals, key=lambda gp: (cost(gp, pals[gp]), gp))
    cols = allowed or pals[gpal]
    m = [0] * 16
    Dh = dist_table(HUE_W)
    for i in range(1, 16):
        q = min(cols, key=lambda q: (Dh[w2g(pal16[i]), w2g(q)], pals[gpal].index(q)))
        m[i] = 1 + pals[gpal].index(q)
    return gpal, m
def battle_set(pal16, use, pals, gpal=None, fit=None):
    D = dist_table()
    use = {i: n for i, n in (use or {i: 1 for i in range(1, 16)}).items() if i}
    if fit is not None:
        T, at = list(fit[0]), fit[1]
    else:
        gp = gpal if gpal is not None else look_map(pal16, use, pals)[0]
        S = [w2g(w) for w in pals[gp]]
        c = _Char(weights(pal16, use), pal16, use, PROTECT)
        _, Tg = best_m(c, S, CAP)
        f2w = {i: g2w(g) for i, g in assignment(c, S, CAP).items()} if c.prot else {}
        T = [g2w(g) for g in Tg]
        for i in range(1, 16):
            if i not in f2w: f2w[i] = min(T, key=lambda q: (dist_table(HUE_W)[w2g(pal16[i]), w2g(q)], T.index(q)))
    if fit is None:
        assert all(f2w[i] in T for i in range(1, 16)), (T, f2w)
        T = sorted(set(T), key=T.index)
        at = {i: T.index(f2w[i]) for i in range(1, 16)}
    order = list(dict.fromkeys([at[1], at[6], at[7]] + list(range(len(T)))))
    T = [T[k] for k in order]
    m16 = [0] + [1 + order.index(at[i]) for i in range(1, 16)]
    rep = [0] * CAP
    for k in range(len(T)):
        on = [i for i in use if m16[i] == k + 1]
        if on: rep[k] = max(on, key=lambda i: (use[i], -i))
    own = lambda f: f in use and all(m16[i] != m16[f] for i in use if i != f)
    return T + [0] * (CAP - len(T)), m16, rep, int(own(6)) | int(own(7)) << 1
