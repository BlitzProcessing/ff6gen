import hashlib, os
from collections import Counter
HERE = os.path.dirname(os.path.abspath(__file__))
VERSION = b'tilelz 1'
NC = 256
NEAR = 128
END = 255
REPS = 62
LAM = 0.05
KEEP = 18
ROUNDS = 8
BITS = dict(R=16, W=8, L=8, H=8, C=8)
CYC = dict(R=12, W=26, L=28, H=28, C=34)
KINDS = '=nfd'
def _tokens():
    out = []
    for l in open(os.path.join(HERE, 'tilelz_tokens.txt')):
        if l[0] != '#': out += l.split()
    assert len(out) <= END and len(set(out)) == len(out)
    return out

TOKENS = _tokens()
TOKEN_OF = {t: k for k, t in enumerate(TOKENS)}
_SPLIT = []
for _t in TOKENS:
    _k = next((i for i, c in enumerate(_t) if c in KINDS), len(_t))
    _SPLIT.append((_t[:_k], _t[_k:_k + 1], _t[_k + 1:]))
_ITEMS = {i: TOKEN_OF[i] for i, k, _ in _SPLIT if not k}
_MATCH = {}
for (_i, _k, _l), _t in zip(_SPLIT, range(len(TOKENS))):
    if _k:
        e = _MATCH.setdefault((_i, _k), [[], None])
        if _l == 'L': e[1] = _t
        else: e[0].append((int(_l), _t))
for _e in _MATCH.values(): _e[0].sort()
_KMAX = max(len(i) for i, k, _ in _SPLIT)
def _plan(items):
    a, b = [], []
    bits, cyc = 8, 44
    for k in range(len(items) + 1):
        if k:
            bits += BITS[items[k - 1]]; cyc += CYC[items[k - 1]]
            t = _ITEMS.get(items[:k])
            if t is not None: a.append((k, t, bits + LAM * cyc))
        for q, kd in enumerate(KINDS):
            m = _MATCH.get((items[:k], kd))
            if m:
                bb, cc = bits + (0, 8, 16, 16)[q], cyc + (22 if q == 0 else 30)
                per = LAM * (6 if q == 0 else 10)
                b.append((k, q, [(l, t, bb + LAM * cc + per * l) for l, t in m[0]], m[1], bb + 8 + LAM * (cc + 16), per))
    return a, b
_PLANS = {}
class Dict:
    LEVELS = (16, 8, 4, 3, 2)

    def __init__(self, data, use=None):
        self.data, self.use = bytes(data), use
        self.c = {self.data[2 * i:2 * i + 2]: i for i in range(min(NC, len(self.data) // 2) - 1, -1, -1)}
        n = len(self.data) // 2
        self.idx = []
        for lv in self.LEVELS:
            d = {}
            for i in range(NC, n - lv + 1): d.setdefault(self.data[2 * i:2 * i + 2 * lv], []).append(i)
            self.idx.append(d)
    def best(self, b, i, n):
        data = self.data
        for lv, d in zip(self.LEVELS, self.idx):
            l = d.get(b[2 * i:2 * i + 2 * lv]) if i + lv <= n else None
            if not l: continue
            bm, bp, bu = 0, 0, -1
            for p in l[:64]:
                m, cap = lv, min(256, n - i, len(data) // 2 - p)
                while m < cap and data[2 * p + 2 * m:2 * p + 2 * m + 2] == b[2 * i + 2 * m:2 * i + 2 * m + 2]: m += 1
                u = self.use[p] if self.use else 0
                if m > bm or (m == bm and u > bu): bm, bp, bu = m, p, u
            return bm, bp
        return 0, 0
def _near(b, n):
    import numpy as np
    w = np.frombuffer(b, dtype='>u2')
    rep, nl, no, fl, fo, wo = (np.zeros(n, np.int32) for _ in range(6))
    at = np.arange(n, dtype=np.int32)
    for o in range(1, min(n, 16384)):
        ne = np.flatnonzero(w[o:] != w[:n - o])
        if len(ne) == n - o: continue
        ends = np.append(ne, n - o)
        run = ends[np.searchsorted(ends, at[:n - o])] - at[:n - o]
        if o == 1: rep[1:] = np.minimum(run, REPS)
        else:
            if o <= NEAR:
                g = np.flatnonzero(run > nl[o:]); nl[o + g] = run[g]; no[o + g] = o
            g = np.flatnonzero(run > fl[o:]); fl[o + g] = run[g]; fo[o + g] = o
        if o <= NEAR:
            g = np.flatnonzero((run > 0) & (wo[o:] == 0)); wo[o + g] = o
    return [np.minimum(v, 256).tolist() if k in (1, 3) else v.tolist() for k, v in enumerate((rep, nl, no, fl, fo, wo))]
_NEAR = {}
def parse(raw, dic):
    b = bytes(raw); n = len(b) // 2
    key = hashlib.sha1(b).digest()
    if key not in _NEAR:
        if len(_NEAR) > 1500: _NEAR.clear()
        _NEAR[key] = _near(b, n)
    rep, nl, no, fl, fo, wo = _NEAR[key]
    typ = []
    for i in range(n):
        w = b[2 * i:2 * i + 2]
        typ.append('W' if wo[i] else 'C' if w in dic.c else 'H' if i and w[1] == b[2 * i - 1] and w[0] != b[2 * i - 2] else 'L' if i and w[0] == b[2 * i - 2] else 'R')
    typ = ''.join(typ)
    db = [dic.best(b, i, n) for i in range(n)]
    dl = [v[0] for v in db]
    runs = (rep, nl, fl, dl)
    INF = 1e18
    cost = [INF] * (n + 1); cost[0] = 0
    frm = [None] * (n + 1)
    for i in range(n):
        c0 = cost[i]
        s = typ[i:i + _KMAX]
        pl = _PLANS.get(s)
        if pl is None: pl = _PLANS[s] = _plan(s)
        for k, t, c in pl[0]:
            c += c0
            if c < cost[i + k]: cost[i + k] = c; frm[i + k] = (i, t, 0)
        for k, q, lens, lt, cl, per in pl[1]:
            j = i + k
            if j >= n: continue
            m = runs[q][j]
            if m < 2: continue
            for l, t, c in lens:
                if l > m: break
                c += c0
                if c < cost[j + l]: cost[j + l] = c; frm[j + l] = (i, t, l)
            if lt is not None:
                l = m & ~1
                for l in (l, l - 2, l - 4):
                    if l < 2: break
                    c = c0 + cl + per * l
                    if c < cost[j + l]: cost[j + l] = c; frm[j + l] = (i, lt, l)
    out, i = [], n
    while i:
        f, t, l = frm[i]
        it, kd, _ = _SPLIT[t]
        j = f + len(it)
        out.append((f, t, it, kd, l, no[j] if kd == 'n' else fo[j] if kd == 'f' else db[j][1] if kd == 'd' else 0))
        i = f
    out.reverse()
    return out, typ, wo
def pack(raw, dic):
    b = bytes(raw)
    assert len(b) % 2 == 0 and len(b) <= 32768
    ws, bs = bytearray(), bytearray()
    toks, _, wo = parse(b, dic)
    for f, t, it, kd, l, at in toks:
        bs.append(t)
        for k, c in enumerate(it):
            w = b[2 * (f + k):2 * (f + k) + 2]
            if c == 'R': ws += w
            elif c == 'W': bs.append(-2 * wo[f + k] & 255)
            elif c == 'L': bs.append(w[1])
            elif c == 'H': bs.append(w[0])
            else: bs.append(dic.c[w])
        if kd == 'n': bs.append(-2 * at & 255)
        elif kd == 'f': ws += (-2 * at & 0xffff).to_bytes(2, 'big')
        elif kd == 'd': ws += (2 * at - 0x8000 & 0xffff).to_bytes(2, 'big')
        if TOKENS[t][-1] == 'L' and kd: bs.append(256 - l)
    bs.append(END)
    return len(ws).to_bytes(2, 'big') + bytes(ws) + bytes(bs)
def unpack(src, dic, off=0):
    a4 = off + 2
    a0 = a4 + int.from_bytes(src[off:off + 2], 'big')
    out = bytearray()
    while True:
        t = src[a0]; a0 += 1
        if t == END: return bytes(out)
        it, kd, l = _SPLIT[t]
        for c in it:
            if c == 'R': out += src[a4:a4 + 2]; a4 += 2; continue
            v = src[a0]; a0 += 1
            if c == 'W': p = len(out) + v - 256; out += out[p:p + 2]
            elif c == 'L': out += bytes((out[-2], v))
            elif c == 'H': out += bytes((v, out[-1]))
            else: out += dic[2 * v:2 * v + 2]
        if not kd: continue
        if kd == '=': out += out[-2:] * int(l); continue
        if kd == 'n': p = len(out) + src[a0] - 256; a0 += 1
        else: p = int.from_bytes(src[a4:a4 + 2], 'big'); a4 += 2
        if l == 'L': l = 256 - src[a0]; a0 += 1
        l = int(l)
        if kd == 'd':
            p = (p ^ 0x8000); out += dic[p:p + 2 * l]; continue
        if kd == 'f': p = len(out) + p - 65536
        for q in range(l): out += out[p + 2 * q:p + 2 * q + 2]
_D = {}
def _dict_for(data, use):
    k = hashlib.sha1(data + repr(use and hash(tuple(use))).encode()).digest()
    if k not in _D: _D.clear(); _D[k] = Dict(data, use)
    return _D[k]

def _use_job(a):
    data, use, raws = a
    dic = _dict_for(data, use)
    sv, cw = Counter(), Counter()
    for raw in raws:
        toks, typ, _ = parse(raw, dic)
        for f, t, it, kd, l, at in toks:
            for k, c in enumerate(it):
                if c == 'C': cw[raw[2 * (f + k):2 * (f + k) + 2]] += 1
            if kd == 'd':
                j = f + len(it)
                s = sum(18 if c == 'R' else 10 for c in typ[j:j + l])
                v = max(0, s - 24) / l
                for q in range(at, at + l): sv[q] += v
    return sv, cw
def _pack_job(a):
    data, use, raws = a
    dic = _dict_for(data, use)
    return [pack(r, dic) for r in raws]

def _chunks(raws, k):
    parts, sz = [[] for _ in range(k)], [0] * k
    for i in sorted(range(len(raws)), key=lambda i: (-len(raws[i]), i)):
        j = sz.index(min(sz)); parts[j].append(i); sz[j] += len(raws[i])
    return [p for p in parts if p]

def build_dict(raws, mp, parts):
    cnt = Counter()
    for r in raws: cnt.update(r[i:i + 2] for i in range(0, len(r), 2))
    top = lambda c: b''.join(w for w, _ in sorted(c.items(), key=lambda v: (-v[1], v[0]))[:NC]).ljust(2 * NC, b'\0')
    cw = top(cnt)
    grams = Counter()
    for r in raws: grams.update(r[i:i + 8] for i in range(0, len(r) - 7, 2))
    seen, segs = set(), []
    for r in raws:
        keep = [False] * (len(r) // 2)
        for i in range(0, len(r) - 7, 2):
            g = r[i:i + 8]
            if grams[g] > 1 and g not in seen:
                seen.add(g); keep[i // 2:i // 2 + 4] = [True] * 4
        i = 0
        while i < len(keep):
            if not keep[i]: i += 1; continue
            j = i
            while j < len(keep) and keep[j]: j += 1
            segs.append(r[2 * i:2 * j]); i = j
    body, use = b''.join(segs), None
    for rd in range(ROUNDS):
        sv, cu = Counter(), Counter()
        for s, c in mp(_use_job, [(cw + body, use, [raws[i] for i in p]) for p in parts]): sv.update(s); cu.update(c)
        cw2 = top(cu + Counter({w: 0 for w in cnt}))
        need = KEEP * min(1, (rd + 3) / ROUNDS)
        n = len(body) // 2
        val = [sv.get(NC + i, 0) for i in range(n)]
        nb, nu, i = bytearray(), [0] * NC, 0
        while i < n:
            if val[i] < need: i += 1; continue
            j = i
            while j < n and val[j] >= need: j += 1
            if j - i >= 3: nb += body[2 * i:2 * j]; nu += [round(v, 3) for v in val[i:j]]
            i = j
        body, use = bytes(nb), nu
        if rd < 3: cw = cw2
    data = cw + body
    assert len(data) <= 65536, 'tilelz: dictionary too large'
    return data, use
_CACHE = os.path.join(HERE, '..', 'out', 'pack_cache')
def pack_group(raws, workers=None):
    raws = [bytes(r) for r in raws]
    h = hashlib.sha1(VERSION + repr((LAM, KEEP, ROUNDS, TOKENS)).encode())
    for r in raws: h.update(len(r).to_bytes(4, 'big')); h.update(r)
    path = os.path.join(_CACHE, 't_' + h.hexdigest() + '.bin')
    if os.path.exists(path):
        import pickle
        return pickle.load(open(path, 'rb'))
    from concurrent.futures import ProcessPoolExecutor
    uniq = list(dict.fromkeys(raws))
    workers = min(workers or os.cpu_count() or 4, len(uniq))
    parts = _chunks(uniq, workers * 2 if workers > 1 else 1)
    def go(mp):
        data, use = build_dict(uniq, mp, parts)
        packed = {}
        for p, r in zip(parts, mp(_pack_job, [(data, use, [uniq[i] for i in p]) for p in parts])):
            for i, s in zip(p, r): packed[uniq[i]] = s
        return data, packed
    if workers > 1:
        with ProcessPoolExecutor(workers) as ex: data, packed = go(ex.map)
    else: data, packed = go(map)
    arr, at = bytearray(), {}
    for r in uniq:
        assert unpack(packed[r], data) == r, 'tilelz: round trip'
        arr += bytes(len(arr) & 1); at[r] = len(arr); arr += packed[r]
    arr += bytes(len(arr) & 1)
    res = (data, bytes(arr), [at[r] for r in raws])
    import pickle, threading
    os.makedirs(_CACHE, exist_ok=True)
    tmp = '%s.%d.%d' % (path, os.getpid(), threading.get_ident())
    pickle.dump(res, open(tmp, 'wb'))
    try: os.replace(tmp, path)
    except PermissionError: os.remove(tmp)
    return res
