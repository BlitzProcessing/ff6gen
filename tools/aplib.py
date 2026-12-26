import sys
def _gbits(v):
    return 2 * (v.bit_length() - 1)
def _adj(offs):
    return 2 if offs < 128 else 0 if offs < 1280 else 1 if offs < 32000 else 2
class _Writer:
    def __init__(self):
        self.out = bytearray()
        self.tag = -1
        self.nbits = 8
    def bit(self, b):
        if self.nbits == 8:
            self.tag = len(self.out)
            self.out.append(0)
            self.nbits = 0
        if b:
            self.out[self.tag] |= 0x80 >> self.nbits
        self.nbits += 1
    def bits(self, v, n):
        for i in range(n - 1, -1, -1):
            self.bit((v >> i) & 1)
    def gamma(self, v):
        n = v.bit_length()
        for i in range(n - 2, -1, -1):
            self.bit((v >> i) & 1)
            self.bit(1 if i else 0)
    def byte(self, b):
        self.out.append(b)
def pack_greedy(data, depth=48, max_len=0xffff):
    data = bytes(data)
    n = len(data)
    if not n:
        return bytes([0, 0xc0, 0])
    w = _Writer()
    w.byte(data[0])
    chains = {}
    def insert(i):
        if i + 2 < n:
            chains.setdefault(data[i:i + 3], []).append(i)
    def best(i, lwm, rep):

        cands = [(0, 'lit', 0, 1)]
        b = data[i]
        if b == 0:
            cands.append((9 - 7, 'tiny', 0, 1))
        else:
            for o in range(1, min(15, i) + 1):
                if data[i - o] == b:
                    cands.append((9 - 7, 'tiny', o, 1))
                    break
        if lwm == 2 and rep and i >= rep:
            l = 0
            while i + l < n and l < max_len and data[i + l] == data[i - rep + l]:
                l += 1
            if l >= 2:
                cands.append((9 * l - (4 + _gbits(l)), 'rep', rep, l))
        for o in range(1, min(127, i) + 1):
            if data[i - o:i - o + 2] == data[i:i + 2] and i + 1 < n:
                l = 3 if i + 2 < n and data[i - o + 2] == data[i + 2] else 2
                cands.append((9 * l - 11, 'short', o, l))
                if l == 3:
                    break
        for j in reversed(chains.get(data[i:i + 3], [])[-depth:]):
            o = i - j
            l = 3
            while i + l < n and l < max_len and data[j + l] == data[i + l]:
                l += 1
            a = _adj(o)
            if l - a < 2:
                continue
            cost = 2 + _gbits((o >> 8) + lwm + 1) + 8 + _gbits(l - a)
            cands.append((9 * l - cost, 'match', o, l))
        return max(cands, key=lambda c: (c[0], -c[3]))
    i, lwm, rep = 1, 2, 0
    while i < n:
        g, kind, o, l = best(i, lwm, rep)
        if kind not in ('lit', 'tiny') and i + 1 < n:
            g2 = best(i + 1, 2, rep)
            if g2[0] > g + 9:
                g, kind, o, l = 0, 'lit', 0, 1
        if kind == 'lit':
            w.bit(0); w.byte(data[i]); lwm = 2
        elif kind == 'tiny':
            w.bits(0b111, 3); w.bits(o, 4); lwm = 2
        elif kind == 'short':
            w.bits(0b110, 3); w.byte(o << 1 | (l - 2)); rep, lwm = o, 1
        elif kind == 'rep':
            w.bits(0b10, 2); w.gamma(2); w.gamma(l); lwm = 1
        else:
            w.bits(0b10, 2); w.gamma((o >> 8) + lwm + 1); w.byte(o & 0xff); w.gamma(l - _adj(o))
            rep, lwm = o, 1
        for k in range(i, i + l):
            insert(k)
        i += l
    w.bits(0b110, 3); w.byte(0)
    return bytes(w.out)
def c_tile_blocks(name, data, block_tiles=192):
    data = bytes(data)
    out, names, size = [], [], 0
    for k, j in enumerate(range(0, len(data), block_tiles * 32)):
        b = pack(data[j:j + block_tiles * 32])
        assert unpack(b) == data[j:j + block_tiles * 32]
        names.append('%s_b%d' % (name, k))
        size += len(b)
        out.append('static const u8 %s[%d] = {\n%s\n};\n' % (names[-1], len(b), ',\n'.join(
            ','.join('0x%02X' % v for v in b[i:i + 32]) for i in range(0, len(b), 32))))
    out.append('const u8 *const %s[%d] = { %s, 0 };\n' % (name, len(names) + 1, ', '.join(names)))
    return ''.join(out), size
def pack(data):
    import hashlib, os
    import aplib_opt
    data = bytes(data)
    d = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'out', 'pack_cache')
    path = os.path.join(d, 'a_' + hashlib.sha1(b'aplib_opt 1' + data).hexdigest() + '.bin')
    if os.path.exists(path):
        return open(path, 'rb').read()
    out = aplib_opt.pack(data)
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
    src = memoryview(bytes(src))
    p, out = 1, bytearray([src[0]])
    tag, nbits = 0, 0
    def bit():
        nonlocal p, tag, nbits
        if nbits == 0:
            tag, p, nbits = src[p], p + 1, 8
        nbits -= 1
        return (tag >> nbits) & 1
    def gamma():
        v = 1
        while True:
            v = v * 2 + bit()
            if not bit():
                return v
    lwm, rep = 2, 0
    while True:
        if not bit():
            out.append(src[p]); p += 1; lwm = 2
        elif not bit():
            g = gamma()
            if g == lwm and lwm == 2:
                l, o = gamma(), rep
            else:
                o = ((g - lwm - 1) << 8) | src[p]; p += 1
                l = gamma() + _adj(o)
                rep = o
            for _ in range(l):
                out.append(out[-o])
            lwm = 1
        elif not bit():
            b = src[p]; p += 1
            o, l = b >> 1, 2 + (b & 1)
            if not o:
                return bytes(out)
            for _ in range(l):
                out.append(out[-o])
            rep, lwm = o, 1
        else:
            o = 0
            for _ in range(4):
                o = o * 2 + bit()
            out.append(out[-o] if o else 0); lwm = 2
if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    c = pack(d)
    assert unpack(c) == d, 'round trip failed'
    print('%s: %d -> %d bytes (%d%%)' % (sys.argv[1], len(d), len(c), 100 * len(c) // max(1, len(d))))
