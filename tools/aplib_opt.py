import sys
from aplib import _Writer, _adj, _gbits, unpack, pack_greedy
K = 6
ALL_LENS = 24
DEPTH = 256

def _len_set(lo, hi, adj):
    s = set(range(lo, min(hi, ALL_LENS) + 1))
    v = 4
    while v - 1 + adj <= hi:
        for l in (v - 1 + adj, v + adj):
            if lo <= l <= hi:
                s.add(l)
        v <<= 1
    s.add(hi)
    return s
def _mlen(data, i, j, cap):
    if data[j:j + cap] == data[i:i + cap]:
        return cap
    lo, hi = 0, cap
    while lo + 1 < hi:
        mid = (lo + hi) >> 1
        if data[j:j + mid] == data[i:i + mid]:
            lo = mid
        else:
            hi = mid
    return lo
def pack(data):
    data = bytes(data)
    n = len(data)
    if not n:
        return bytes([0, 0xc0, 0])
    INF = 1 << 40
    arr = [None] * (n + 1)
    arr[1] = {(0, 2): (8, None, None)}
    chains3, chains2 = {}, {}
    for i in range(1, n + 1):
        k = i - 1
        if k + 2 < n:
            chains3.setdefault(data[k:k + 3], []).append(k)
        if k + 1 < n:
            chains2.setdefault(data[k:k + 2], []).append(k)
        a = arr[i]
        if a is None or i == n:
            continue
        if len(a) > K:
            keep = sorted(a.items(), key=lambda kv: kv[1][0])[:K]
            a = arr[i] = dict(keep)
        def put(j, key, bits, parent, tok):
            d = arr[j]
            if d is None:
                d = arr[j] = {}
            old = d.get(key)
            if old is None or bits < old[0]:
                d[key] = (bits, parent, tok)
        best = {1: (INF, None), 2: (INF, None)}
        for key, (bits, _, _) in a.items():
            if bits < best[key[1]][0]:
                best[key[1]] = (bits, key)
        b = data[i]
        tiny = 0 if b == 0 else next((o for o in range(1, min(15, i) + 1) if data[i - o] == b), -1)
        cap = n - i
        for key, (bits, _, _) in a.items():
            rep, lwm = key
            put(i + 1, (rep, 2), bits + 9, (i, key), ('L',))
            if tiny >= 0:
                put(i + 1, (rep, 2), bits + 7, (i, key), ('T', tiny))
            if lwm == 2 and rep and rep <= i:
                l = _mlen(data, i, i - rep, cap)
                for ln in _len_set(2, l, 0) if l >= 2 else ():
                    put(i + ln, (rep, 1), bits + 4 + _gbits(ln), (i, key), ('R', ln))
        if cap >= 2:
            got = set()
            for j in reversed(chains2.get(data[i:i + 2], [])):
                o = i - j
                if o > 127:
                    break
                l = 3 if cap >= 3 and data[j + 2] == data[i + 2] else 2
                for ln in ((2, 3) if l == 3 else (2,)):
                    if ln in got:
                        continue
                    got.add(ln)
                    for lw in (1, 2):
                        bb, bk = best[lw]
                        if bb < INF:
                            put(i + ln, (o, 1), bb + 11, (i, bk), ('S', o, ln))
                if 3 in got:
                    break
        if cap >= 2:
            longest = 0
            for j in reversed(chains3.get(data[i:i + 3], [])[-DEPTH:]) if cap >= 3 else ():
                o = i - j
                l = _mlen(data, i, j, min(cap, 0xffff))
                if l <= longest:
                    continue
                longest = l
                ad = _adj(o)
                if l - ad < 2:
                    continue
                for lw in (1, 2):
                    bb, bk = best[lw]
                    if bb >= INF:
                        continue
                    base = bb + 2 + _gbits((o >> 8) + lw + 1) + 8
                    for ln in _len_set(2 + ad, l, ad):
                        put(i + ln, (o, 1), base + _gbits(ln - ad), (i, bk), ('M', o, ln))
                if l == cap:
                    break
    fin = arr[n]
    key = min(fin, key=lambda kk: fin[kk][0])
    toks = []
    i = n
    while True:
        bits, parent, tok = arr[i][key]
        if parent is None:
            break
        toks.append(tok)
        i, key = parent
    toks.reverse()
    w = _Writer()
    w.byte(data[0])
    i, lwm, rep = 1, 2, 0
    for t in toks:
        if t[0] == 'L':
            w.bit(0); w.byte(data[i]); lwm = 2; i += 1
        elif t[0] == 'T':
            w.bits(0b111, 3); w.bits(t[1], 4); lwm = 2; i += 1
        elif t[0] == 'S':
            o, l = t[1], t[2]
            w.bits(0b110, 3); w.byte(o << 1 | (l - 2)); rep, lwm = o, 1; i += l
        elif t[0] == 'R':
            w.bits(0b10, 2); w.gamma(2); w.gamma(t[1]); lwm = 1; i += t[1]
        else:
            o, l = t[1], t[2]
            w.bits(0b10, 2); w.gamma((o >> 8) + lwm + 1); w.byte(o & 0xff); w.gamma(l - _adj(o))
            rep, lwm = o, 1; i += l
    w.bits(0b110, 3); w.byte(0)
    return bytes(w.out)
if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    g, o = pack_greedy(d), pack(d)
    assert unpack(o) == d, 'round trip failed'
    print('%s: %d raw, greedy %d, optimal %d (%+d)' % (sys.argv[1], len(d), len(g), len(o), len(o) - len(g)))
