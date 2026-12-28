import numpy as np
TABLE = 512
SHAPE = 0.5

def levels(x, k=16, it=60):
    x = np.asarray(x, float)
    q = np.quantile(x, np.linspace(0, 1, k + 2)[1:-1])
    for _ in range(it):
        e = (q[:-1] + q[1:]) / 2
        idx = np.searchsorted(e, x)
        for j in range(k):
            m = x[idx == j]
            if len(m):
                q[j] = m.mean()
        q = np.sort(q)
    return np.clip(np.round(q), -128, 127).astype(int)

def nearest(p, cb, block=512):
    out = np.empty(len(p), np.intp)
    for k in range(0, len(p), block):
        q = p[k:k + block]
        out[k:k + block] = ((q[:, :1] - cb[:, 0]) ** 2 + (q[:, 1:] - cb[:, 1]) ** 2).argmin(1)
    return out
def fit_pairs(p, q, it=40):
    j = np.arange(256)
    cb = np.stack([q[j >> 4], q[j & 15]], 1).astype(float)
    u, inv = np.unique(p, axis=0, return_inverse=True)
    inv = inv.reshape(-1)
    for _ in range(it):
        idx = nearest(u, cb)[inv]
        err = ((p - cb[idx]) ** 2).sum(1)
        worst = list(np.argsort(err)[::-1])
        for k in range(256):
            m = p[idx == k]
            if len(m):
                cb[k] = m.mean(0)
            else:
                cb[k] = p[worst.pop(0)]
    return np.clip(np.round(cb), -128, 127)
def enc_shaped(x, cb, swap, h=SHAPE):
    out = np.zeros(len(x) // 2, int)
    e = 0.0
    for i in range(len(out)):
        a, b = x[2 * i], x[2 * i + 1]
        c0, c1 = (cb[:, 1], cb[:, 0]) if swap[i] else (cb[:, 0], cb[:, 1])
        v0 = a - h * e
        e0 = c0 - v0
        v1 = b - h * e0
        e1 = c1 - v1
        j = int((e0 * e0 + e1 * e1).argmin())
        out[i] = j
        e = e1[j]
    return out

def encode(pcm, half):
    x = np.frombuffer(bytes(pcm), np.int8).astype(float)
    assert len(x) % 256 == 0
    swap = np.zeros(len(x) // 2, bool) if half else (np.arange(len(x) // 2) & 1).astype(bool)
    p = x.reshape(-1, 2).copy()
    p[swap] = p[swap][:, ::-1]
    cb = mark(fit_pairs(p, levels(x)), 0, 2, 0) if half else fit_pairs(p, levels(x))
    codes = enc_shaped(x, cb, swap)
    tbl = np.concatenate([cb[:, 0], cb[:, 1]]).astype(int) & 255
    return bytes(tbl.astype(np.uint8)) + bytes(codes.astype(np.uint8))
def decode(data, samples, half):
    p0, p1, c = data[:256], data[256:512], data[512:]
    assert len(c) * 2 >= samples
    out = bytearray()
    for k, v in enumerate(c[:samples // 2]):
        out += bytes((p0[v], p1[v])) if half or not k & 1 else bytes((p1[v], p0[v]))
    return bytes(out)
QUAD_TABLE = 1024
QUAD_START = 512

def mark(tbl, odd, planes, at):
    good = np.flatnonzero((tbl[:, at].astype(int) & 1) == odd)
    o = np.arange(len(tbl))
    if len(good): o[0], o[good[0]] = o[good[0]], o[0]
    tbl = tbl[o].copy()
    if (int(tbl[0, at]) & 1) != odd: tbl[0, at] += 1 if tbl[0, at] < 0 else -1
    return tbl

def upsample(x):
    n = len(x)
    X = np.fft.rfft(x)
    Y = np.zeros(n + 1, complex)
    Y[:len(X)] = X
    Y[len(X) - 1] /= 2
    return np.clip(np.fft.irfft(Y, 2 * n) * 2, -127, 127)

def near4(p, cb):
    out, n = np.empty(len(p), np.intp), (cb ** 2).sum(1)
    for k in range(0, len(p), 2048): out[k:k + 2048] = (n - 2 * p[k:k + 2048] @ cb.T).argmin(1)
    return out
def fit4(p, k=256, it=40):

    u = np.unique(p, axis=0)
    if len(u) <= k: return np.round(np.concatenate([u, np.repeat(u[:1], k - len(u), 0)]))
    rng = np.random.default_rng(1)
    s = p[rng.choice(len(p), min(len(p), 4000), replace=False)]
    cb = [s[0]]
    d = ((s - cb[0]) ** 2).sum(1)
    for _ in range(k - 1):
        c = s[rng.choice(len(s), p=d / d.sum())] if d.sum() > 0 else s[0]
        cb.append(c)
        d = np.minimum(d, ((s - c) ** 2).sum(1))
    cb = np.array(cb, float)
    for _ in range(it):
        j = near4(p, cb)
        n = np.bincount(j, minlength=k)
        for a in range(4): cb[:, a] = np.where(n, np.bincount(j, p[:, a], k) / np.maximum(n, 1), cb[:, a])
        e = ((p - cb[j]) ** 2).sum(1)
        cb[n == 0] = p[np.argsort(-e)[:(n == 0).sum()]]
    return np.clip(np.round(cb), -128, 127)
def encode_quad(pcm, before=b'', after=b''):
    x = np.frombuffer(bytes(pcm), np.int8).astype(float)
    assert len(x) % 256 == 0
    a, b = (np.frombuffer(bytes(v), np.int8).astype(float) for v in (before, after))
    p = upsample(np.concatenate([a, x, b]))[2 * len(a):2 * (len(a) + len(x))].reshape(-1, 4)
    cb = mark(fit4(p), 1, 4, 2)
    return bytes((cb.T.astype(int) & 255).astype(np.uint8).ravel()) + bytes(near4(p, cb).astype(np.uint8))
def decode_quad(data, samples):
    t = np.frombuffer(bytes(data[:QUAD_TABLE]), np.uint8).reshape(4, 256)
    assert t[2, 0] & 1
    c = np.frombuffer(bytes(data[QUAD_TABLE:]), np.uint8)[:samples // 2]
    return t[:, c].T.astype(np.uint8).tobytes()

def treble(x, rate, f0=3300):
    n = 4096
    x = np.asarray(x, float)
    x = np.concatenate([x, np.zeros(max(0, n - len(x)))])
    w = np.hanning(n)
    P = sum(np.abs(np.fft.rfft(x[i:i + n] * w)) ** 2 for i in range(0, len(x) - n + 1, n // 2))
    f = np.fft.rfftfreq(n, 1 / rate)
    f2 = f * f + 1e-9
    P = P * (12194 ** 2 * f2 ** 2 / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)) * (f2 + 12194 ** 2))) ** 2
    return 10 * np.log10(P[(f > f0) & (f < 15000)].sum() / max(P.sum(), 1e-12) + 1e-9)

def dac(outputs, rate=13300):
    return np.repeat(np.frombuffer(bytes(outputs), np.int8).astype(float), 4), 4 * rate
def snr(raw, dec):
    x = np.frombuffer(bytes(raw), np.int8).astype(float)
    y = np.frombuffer(bytes(dec), np.int8).astype(float)
    d = ((x - y) ** 2).sum()
    return float('inf') if d == 0 else 10 * np.log10(max((x ** 2).sum(), 1e-9) / d)
KEEP_RAW = {'endless script', 'intro/loop/tail'}
def source_features(i, scripts, lengths, held, seen=None):
    seen = set() if seen is None else seen
    if i in seen: return {'recursive script'}
    seen = seen | {i}; fs = set()
    for d in scripts(i):
        if d is None: continue
        p = 0
        while p < len(d):
            op = d[p]; p += 1
            if op < 0xc4: continue
            n = lengths[op - 0xc4]; args = d[p:p + n]; p += n
            if op in (0xeb, 0xec, 0xed, 0xee, 0xef, 0xfd, 0xfe, 0xff): break
            if op == 0xc8 and args[1]: fs.add('slide')
            if op == 0xc9: fs.add('vibrato')
            if op == 0xcb: fs.add('tremolo')
            if op == 0xd2: fs.add('pitch modulation')
            if op == 0xe2 and args[0] == 0: fs.add('endless script')
            if op in (0xe9, 0xea): fs |= source_features(args[0], scripts, lengths, held, seen); break
            if op in (0xf5, 0xf6, 0xfc): fs.add('unknown jump')
    if i in held: fs.add('intro/loop/tail')
    return fs
WINDOW = 0x8000
def pack(items, start):
    coded = sorted((k for k in items if items[k][1]), key=lambda k: -items[k][0])
    raw = sorted((k for k in items if not items[k][1]), key=lambda k: -items[k][0])
    for k in coded:
        if items[k][0] > WINDOW:
            raise SystemExit('adpcmfx: coded effect %r is %d bytes: more than a 32 KB window' % (k, items[k][0]))
    wins = []
    off = {}
    for k in coded:
        s = items[k][0]
        w = next((w for w in wins if w[2] - w[1] >= s), None)
        while w is None:
            base = 0 if not wins else wins[-1][2]
            w = [base, base, (WINDOW - start) if not wins else base + WINDOW]
            wins.append(w)
            if w[2] - w[1] < s:
                w = None
        off[k] = w[1]; w[1] += s
    rest = []
    for k in raw:
        s = items[k][0]
        fit = [w for w in wins[:-1] if w[2] - w[1] >= s]
        if fit:
            w = min(fit, key=lambda w: w[2] - w[1])
            off[k] = w[1]; w[1] += s
        else:
            rest.append(k)
    end = wins[-1][1] if wins else 0
    for k in rest:
        off[k] = end; end += items[k][0]
    waste = [w[2] - w[1] for w in wins[:-1]]
    return off, end, waste
