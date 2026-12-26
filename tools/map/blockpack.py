GROUP = 16
HFLIP = 0x800
DIR_PAD = 512 // GROUP
def mirror(r):
    return (r[1] ^ HFLIP, r[0] ^ HFLIP, r[3] ^ HFLIP, r[2] ^ HFLIP)
def comb(tabs):
    mem, at = {}, [0] * len(tabs)
    for i in sorted(range(len(tabs)), key=lambda i: (-len(tabs[i]), sorted(tabs[i].items()), i)):
        ks = sorted(tabs[i].items())
        while not all(mem.get(at[i] + k, v) == v for k, v in ks): at[i] += 1
        for k, v in ks: mem[at[i] + k] = v
    return [mem.get(k, 0) for k in range(max(mem, default=0) + 1)], at

def pack_words(blocks):
    cl = sorted({min(r, mirror(r)) for r in blocks})
    n = len(cl)
    var = [[c, mirror(c)] if mirror(c) != c else [c] for c in cl]
    way, nxt, prv, over, par = [None] * n, [None] * n, [None] * n, [0] * n, list(range(n))
    def find(a):
        while par[a] != a: par[a] = par[par[a]]; a = par[a]
        return a
    ways = lambda i: range(len(var[i])) if way[i] is None else (way[i],)
    for k in (3, 2, 1):
        starts = {}
        for i in range(n):
            if prv[i] is None:
                for v in ways(i): starts.setdefault(var[i][v][:k], []).append((i, v))
        for i in range(n):
            if nxt[i] is not None: continue
            for v in ways(i):
                hit = next(((j, w) for j, w in starts.get(var[i][v][4 - k:], [])
                            if prv[j] is None and find(j) != find(i) and w in ways(j)), None)
                if hit:
                    j, w = hit
                    nxt[i], over[i], prv[j], par[find(j)], way[i], way[j] = j, k, i, find(i), v, w
                    break
    words, entry = [], {}
    for i in range(n):
        if prv[i] is not None: continue
        j, k = i, 0
        while j is not None:
            r = var[j][way[j] or 0]
            at = 2 * (len(words) - k)
            words += r[k:]
            entry[mirror(r)] = at | 1
            entry[r] = at
            k, j = over[j], nxt[j]
    return words, entry
def pack(layers):
    layers = {nm: {t: tuple(q) for t, q in v.items()} for nm, v in layers.items()}
    words, entry = pack_words({q for v in layers.values() for q in v.values()})
    groups, uses = {}, {}
    for nm, v in layers.items():
        g = {}
        for t, q in v.items(): g.setdefault(t // GROUP, {})[t % GROUP] = entry[q]
        uses[nm] = {b: groups.setdefault(tuple(sorted(x.items())), len(groups)) for b, x in g.items()}
    ids, gat = comb([dict(x) for x in groups])
    ids += [0] * GROUP
    tabs = {}
    which = {nm: tabs.setdefault(tuple(sorted((b, 2 * gat[g]) for b, g in x.items())), len(tabs)) for nm, x in uses.items()}
    dirs, dat = comb([dict(x) for x in tabs])
    p = dict(words=words, ids=ids, dirs=dirs + [0] * DIR_PAD, at={nm: dat[k] for nm, k in which.items()})
    if 2 * len(words) > 0x10000 or 2 * len(ids) > 0x10000:
        raise SystemExit('blockpack: a page past 64 KB of blocks (%d) or entries (%d)' % (2 * len(words), 2 * len(ids)))
    for nm, v in layers.items():
        for t, q in v.items(): assert read(p, nm, t) == q, (nm, t)
    return p
def read(p, nm, t):
    e = p['ids'][(p['dirs'][p['at'][nm] + t // GROUP] >> 1) + t % GROUP]
    r = tuple(p['words'][e >> 1:(e >> 1) + 4])
    return mirror(r) if e & 1 else r
def size(p):
    return 2 * (len(p['words']) + len(p['ids']) + len(p['dirs']))
