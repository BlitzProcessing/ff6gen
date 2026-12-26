import sys
MAX_SHORT_OFF, MAX_LONG_OFF = 256, 0x4000
def pack_greedy(data, depth=32):
    data = bytes(data)
    odd = len(data) & 1
    tail = data[-1] if odd else None
    w = [int.from_bytes(data[i:i + 2], 'big') for i in range(0, len(data) - odd, 2)]
    n = len(w)
    out = bytearray()
    chains = {}
    lits = []

    def emit(m_nib, o, extra=None):
        nonlocal lits
        out.append(len(lits) << 4 | m_nib)
        out.append(o)
        for v in lits:
            out.extend(v.to_bytes(2, "big"))
        if extra is not None:
            out.extend(extra.to_bytes(2, "big"))
        lits = []
    i = 0
    while i < n:
        best_l, best_o = 0, 0
        if i + 1 < n:
            for j in reversed(chains.get((w[i], w[i + 1]), [])[-depth:]):
                o = i - j
                if o > MAX_LONG_OFF:
                    break
                l = 2
                while i + l < n and l < 257 and w[j + l] == w[i + l]:
                    l += 1
                if l > best_l or (l == best_l and o < best_o):
                    best_l, best_o = l, o
        use = best_l >= 2 and (best_o <= MAX_SHORT_OFF or best_l >= 3)
        if use:
            l, o = best_l, best_o
            if o <= MAX_SHORT_OFF and l <= 16:
                emit(l - 1, o - 1)
            else:
                if o <= MAX_SHORT_OFF and l < 3:
                    l = 2
                    emit(1, o - 1)
                else:
                    emit(0, l - 2, (-(o - 1)) & 0x7fff)
            for k in range(i, i + l):
                if k + 1 < n:
                    chains.setdefault((w[k], w[k + 1]), []).append(k)
            i += l
        else:
            lits.append(w[i])
            if i + 1 < n:
                chains.setdefault((w[i], w[i + 1]), []).append(i)
            i += 1
            if len(lits) == 15:
                emit(0, 0)
    if lits:
        emit(0, 0)
    out += b'\x00\x00'
    out += ((0x8000 | tail) if odd else 0).to_bytes(2, 'big')
    return bytes(out)
def pack(data):
    import hashlib, os
    import lz4w_opt
    data = bytes(data)
    d = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'out', 'pack_cache')
    path = os.path.join(d, 'l_' + hashlib.sha1(b'lz4w_opt 1' + data).hexdigest() + '.bin')
    if os.path.exists(path):
        return open(path, 'rb').read()
    out = lz4w_opt.pack(data)
    assert unpack(out) == data
    os.makedirs(d, exist_ok=True)
    tmp = '%s.%d' % (path, os.getpid())
    open(tmp, 'wb').write(out)
    try:
        os.replace(tmp, path)
    except PermissionError:
        os.remove(tmp)
    return out
def unpack(src):
    p, out = 0, bytearray()
    word = lambda q: int.from_bytes(src[q:q + 2], 'big')
    while True:
        t, o = src[p], src[p + 1]
        p += 2
        nl, m = t >> 4, t & 15
        out += src[p:p + 2 * nl]
        p += 2 * nl
        if m:
            start = len(out) - 2 * (o + 1)
            for k in range(m + 1):
                out += out[start + 2 * k:start + 2 * k + 2]
        elif o:
            wv = word(p); p += 2
            k = (-wv) & 0x7fff
            start = len(out) - 2 * (k + 1)
            for q in range(o + 2):
                out += out[start + 2 * q:start + 2 * q + 2]
        elif not nl:
            last = word(p)
            if last & 0x8000:
                out.append(last & 0xff)
            return bytes(out)
if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    c = pack(d)
    assert unpack(c) == d, 'round trip failed'
    print('%s: %d -> %d bytes (%d%%)' % (sys.argv[1], len(d), len(c), 100 * len(c) // max(1, len(d))))
def c_tile_blocks(name, data, block_tiles=192):
    data = bytes(data)
    out, names, size = [], [], 0
    for k, j in enumerate(range(0, len(data), block_tiles * 32)):
        b = pack(data[j:j + block_tiles * 32])
        assert unpack(b) == data[j:j + block_tiles * 32]
        names.append('%s_b%d' % (name, k))
        size += len(b)
        out.append('static const u8 %s[%d] __attribute__((aligned(2))) = {\n%s\n};\n' % (names[-1], len(b), ',\n'.join(
            ','.join('0x%02X' % v for v in b[i:i + 32]) for i in range(0, len(b), 32))))
    out.append('const u8 *const %s[%d] = { %s, 0 };\n' % (name, len(names) + 1, ', '.join(names)))
    return ''.join(out), size
