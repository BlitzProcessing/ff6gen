import sys
from lz4w import MAX_SHORT_OFF, MAX_LONG_OFF, unpack, pack_greedy
INF = 1 << 30
LONG_LENS = 64
def _matches(data, w, depth):
    n = len(w)
    chains = {}
    res = [None] * n
    for i in range(n):
        bs = bo_s = bl = bo_l = 0
        cap = min(257, n - i)
        if i + 1 < n:
            key = (w[i], w[i + 1])
            lst = chains.get(key)
            if lst:
                base = 2 * i
                for j in reversed(lst[-depth:]):
                    o = i - j
                    if o > MAX_LONG_OFF:
                        break
                    lo, hi = 2, cap
                    if data[2 * j:2 * j + 2 * hi] == data[base:base + 2 * hi]:
                        lo = hi
                    else:
                        while lo + 1 < hi:
                            mid = (lo + hi) >> 1
                            if data[2 * j:2 * j + 2 * mid] == data[base:base + 2 * mid]:
                                lo = mid
                            else:
                                hi = mid
                    if o <= MAX_SHORT_OFF and lo > bs:
                        bs, bo_s = lo, o
                    if lo > bl:
                        bl, bo_l = lo, o
                    if bl == cap and (bs == cap or o > MAX_SHORT_OFF):
                        break
            chains.setdefault(key, []).append(i)
        res[i] = (min(bs, 16), bo_s, bl, bo_l)
    return res
_MEMO, _MEMO_MAX = {}, 512
def _matches_cached(body, w, depth):
    from array import array
    key = (body, depth)
    a = _MEMO.get(key)
    if a is None:
        m = _matches(body, w, depth)
        a = array('i', [v for t in m for v in t])
        if len(_MEMO) >= _MEMO_MAX:
            _MEMO.pop(next(iter(_MEMO)))
        _MEMO[key] = a
    return list(zip(a[0::4], a[1::4], a[2::4], a[3::4]))
def pack(data, depth=1024, rom=None, rom_base=0):
    data = bytes(data)
    odd = len(data) & 1
    tail = data[-1] if odd else None
    body = data[:len(data) - odd]
    w = [int.from_bytes(body[i:i + 2], 'big') for i in range(0, len(body), 2)]
    n = len(w)
    m = _matches_cached(body, w, depth)

    dp = [[INF] * 16 for _ in range(n + 1)]
    par = [[None] * 16 for _ in range(n + 1)]
    dp[0][0] = 0
    for i in range(n):
        row = dp[i]
        best = min(row)
        if best >= INF:
            continue
        nxt, pn = dp[i + 1], par[i + 1]
        for k in range(16):
            c = row[k]
            if c >= INF:
                continue
            if k < 15:
                if c + 2 < nxt[k + 1]:
                    nxt[k + 1] = c + 2; pn[k + 1] = (k, 'L')
            elif c + 4 < nxt[1]:
                nxt[1] = c + 4; pn[1] = (15, 'L')
        kb = row.index(best)
        s, so, l, lo_ = m[i]
        for ln in range(2, s + 1):
            c = best + 2
            if c < dp[i + ln][0]:
                dp[i + ln][0] = c; par[i + ln][0] = (kb, 'S', ln, so)
        rl, ra = rom[i] if rom else (0, 0)
        top = max(l, rl)
        if top >= 3:
            lens = list(range(3, min(top, LONG_LENS) + 1))
            for t in (l, rl):
                if t > LONG_LENS:
                    lens.append(t)
            for ln in lens:
                if ln <= s:
                    continue
                c = best + 4
                if c < dp[i + ln][0]:
                    dp[i + ln][0] = c
                    par[i + ln][0] = (kb, 'X', ln, lo_) if ln <= l else (kb, 'ROM', ln, ra)
    endc = [dp[n][k] + (2 if k else 0) for k in range(16)]
    k = endc.index(min(endc))
    acts = []
    i = n
    while i > 0:
        p = par[i][k]
        if p[1] == 'L':
            acts.append(('L', w[i - 1], k == 1 and p[0] == 15))
            i -= 1
            k = p[0]
        else:
            acts.append((p[1], p[2], p[3]))
            i -= p[2]
            k = p[0]
    acts.reverse()
    out = bytearray()
    lits = []
    def emit(m_nib, o, extra=None):
        out.append(len(lits) << 4 | m_nib)
        out.append(o)
        for v in lits:
            out.extend(v.to_bytes(2, 'big'))
        if extra is not None:
            out.extend(extra.to_bytes(2, 'big'))
        lits.clear()
    for a in acts:
        if a[0] == 'L':
            if len(lits) == 15:
                emit(0, 0)
            lits.append(a[1])
        elif a[0] == 'S':
            emit(a[1] - 1, a[2] - 1)
        elif a[0] == 'ROM':
            wa = rom_base + len(out) + 2 + 2 * len(lits)
            d = a[2] - wa
            assert -32768 <= d <= 32766 and not d & 1, 'ROM match out of reach'
            emit(0, a[1] - 2, 0x8000 | ((d & 0xffff) >> 1))
        else:
            emit(0, a[1] - 2, (-(a[2] - 1)) & 0x7fff)
    if lits:
        emit(0, 0)
    out += b'\x00\x00'
    out += ((0x8000 | tail) if odd else 0).to_bytes(2, 'big')
    return bytes(out)
if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    g, o = pack_greedy(d), pack(d)
    assert unpack(o) == d, 'round trip failed'
    print('%s: %d raw, greedy %d, optimal %d (%+d)' % (sys.argv[1], len(d), len(g), len(o), len(o) - len(g)))
