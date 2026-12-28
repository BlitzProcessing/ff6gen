import struct, sys

def fm_command_size(b):
    if b == 0x0F:
        return 2
    hi = b >> 4
    if hi == 0xE:
        return 1 + 2 * ((b & 7) + 1)
    if hi == 0xF:
        return {0xF8: 2, 0xF9: 2, 0xFF: 4}.get(b, 1)
    if b in (0x64, 0x6C, 0x67, 0x6F):
        return 4
    if b in (0x61, 0x69):
        return 3
    if b in (0x60, 0x68):
        return 2
    if b in (0x65, 0x6D):
        return 2
    if b in (0x66, 0x6E):
        return 7
    return {0x0: 1, 0x1: 2, 0x2: 31, 0x3: 3, 0x8: 3, 0x9: 2, 0xA: 2, 0xB: 2, 0xC: 2, 0xD: 2}.get(hi, 1)
def fm_frame_end(b):
    return b <= 0x0F or b in (0xFF, 0xF0) or b >> 4 in (0x8, 0xB, 0xD)
def psg_command_size(b):
    if b == 0x0E:
        return 2
    if b == 0x0F:
        return 4
    return 2 if b >> 4 in (1, 2, 3) else 1
def psg_frame_end(b):
    return (b <= 0x0F or (b >> 4 == 1 and b & 1) or b >> 4 == 3 or
            (b >> 4 in (4, 5, 6, 7, 0xC, 0xD, 0xE, 0xF) and b & 8))
def frame_ends(data, size, is_end):
    out, p = [], 0
    while p < len(data):
        b = data[p]
        p += size(b)
        if is_end(b):
            out.append(p)
    return out
BYTE_COST = 5
WAIT_CAP = 40
MATCH_WAITS = [0, 0] + [1 + m // 7 + (m % 7 >= 4) for m in range(2, 32)]
def pack(data, ends, base):
    data = bytes(data)
    if not data:
        return b''
    ends = sorted(set(ends))
    n = len(data)
    assert ends[-1] == n, 'part must end on a frame end'
    mlen, mdist = [0] * (n + 1), [0] * (n + 1)
    pairs = {}
    for i in range(n - 1):
        refs = pairs.setdefault(data[i:i + 2], [])
        limit = min(31, n - i)
        best = 0
        for r in reversed(refs):
            if r < i - 256:
                break
            if best and data[r + best] != data[i + best]:
                continue
            k = 2
            while k < limit and data[r + k] == data[i + k]:
                k += 1
            if k > best:
                best = k
                mlen[i], mdist[i] = k, i - r
                if k == limit:
                    break
        refs.append(i)
    INF = 1 << 60
    B = BYTE_COST
    is_end = bytearray(n + 1)
    for e in ends:
        is_end[e] = 1
    steps = [(m, MATCH_WAITS[m] + B, MATCH_WAITS[m]) for m in range(32)]
    total = {0: (0, base, None, None)}
    for a in [0] + ends[:-1]:
        if a not in total:
            continue
        cost0, pos0 = total[a][:2]
        top = min(255, n - a)
        cost = [INF] * (top + 1)
        waits, pos, back = [0] * (top + 1), [0] * (top + 1), [None] * (top + 1)
        cost[0], waits[0], pos[0] = 0, 4, pos0
        reached = False
        for j in range(top + 1):
            aj = a + j
            mc, mfrom, mp, mw = INF, 0, 0, 0
            for f in range(j - 1, max(j - 8, -1), -1):
                c = cost[f]
                if c >= INF:
                    continue
                L = j - f
                p, w = pos[f], waits[f] + 2
                c += 2 + B * (1 + L)
                if p & 255 == 255:
                    p += 1; w += 1; c += 1 + B
                room = 255 - (p & 255) - L
                if room >= 0:
                    if c < cost[j]:
                        cost[j], waits[j], pos[j], back[j] = c, w, p + 1 + L, (f, L, 0)
                    if room and c < mc:
                        mc, mfrom, mp, mw = c, f, p + 2 + L, w
            c = cost[j]
            if c >= INF:
                continue
            if j and is_end[aj]:
                w = waits[j]
                t = cost0 + c + 4 + B + (0 if w <= WAIT_CAP else (w - WAIT_CAP) ** 2)
                if aj not in total or t < total[aj][0]:
                    total[aj] = (t, pos[j] + 1, a, (back, pos))
                if w > WAIT_CAP + 12:
                    break
            m = mlen[aj]
            if m > top - j:
                m = top - j
            if m < 2:
                continue
            p, w = pos[j], waits[j] + 1
            c += 1 + B
            if p & 255 == 255:
                p += 1; w += 1; c += 1 + B
            f, L, p = j, 0, p + 2
            if mc < c:
                f, L, p, w, c = mfrom, j - mfrom, mp, mw, mc
            for m, dc, dw in steps[2:m + 1]:
                if c + dc < cost[j + m]:
                    t = j + m
                    cost[t], waits[t], pos[t], back[t] = c + dc, w + dw, p, (f, L, m)
    assert n in total, 'frame too large'
    chunks, e = [], n
    while e:
        chunks.append((total[e][2], e, total[e][3][0]))
        e = total[e][2]
    out = bytearray()
    for a, e, back in reversed(chunks):
        blocks, j = [], e - a
        while j:
            blocks.append(back[j])
            j = back[j][0]
        for f, L, m in reversed(blocks):
            if (base + len(out)) & 255 == 255:
                out.append(1)
            at = a + f
            out.append(L << 5 | m)
            out += data[at:at + L]
            if m:
                out.append(-mdist[at + L] & 255)
        out.append(0)
    out = bytes(out)
    assert base + len(out) == total[n][1] and unpack(out, base) == data, 'packed part does not unpack to its input'
    return out
def pack_stream(data, loop, loop_cmd, size, is_end):
    body = data[:-4]
    assert data[-4] == loop_cmd
    if loop is None:
        part = body + bytes([loop_cmd, 0xFF, 0xFF, 0xFF])
        return pack(part, frame_ends(part, size, is_end), 0)
    first = body[:loop]
    p1 = pack(first, frame_ends(first, size, is_end), 0) if first else b''
    second = body[loop:] + bytes([loop_cmd]) + struct.pack('<I', len(p1))[:3]
    return p1 + pack(second, frame_ends(second, size, is_end), len(p1))
def stream_end(data, size):
    p = 0
    while True:
        b = data[p]
        p += size(b)
        if (size is fm_command_size and b == 0xFF) or (size is psg_command_size and b == 0x0F):
            return p
def compile_xgm(xgm):
    assert xgm[:4] == b'XGM2' and xgm[5] == 0, 'expects an unpacked single track NTSC XGM2 file'
    slen, fmlen, psglen = struct.unpack_from('<HHH', xgm, 6)
    sdat = xgm[0x104:0x104 + slen * 256]
    fm = xgm[0x104 + slen * 256:0x104 + (slen + fmlen) * 256]
    psg = xgm[0x104 + (slen + fmlen) * 256:0x104 + (slen + fmlen + psglen) * 256]
    fm = fm[:stream_end(fm, fm_command_size)]
    psg = psg[:stream_end(psg, psg_command_size)]
    q = 0
    while q < len(fm):
        assert not (0x20 <= fm[q] <= 0x2F or 0x70 <= fm[q] <= 0x8F or 0xA0 <= fm[q] <= 0xDF), \
            'FM command $%02X: its jump table entry holds driver code (drv_xgm2_jt20 / jt70 / jtA0.i80)' % fm[q]
        q += fm_command_size(fm[q])
    loop = lambda s: (lambda a: None if a == 0xFFFFFF else a)(s[-3] | s[-2] << 8 | s[-1] << 16)
    pfm = pack_stream(fm, loop(fm), 0xFF, fm_command_size, fm_frame_end)
    ppsg = pack_stream(psg, loop(psg), 0x0F, psg_command_size, psg_frame_end)
    pfm += bytes(-len(pfm) % 256)
    ppsg += bytes(-len(ppsg) % 256)
    h = bytes([0x10, 0x08]) + struct.pack('<HHH', slen, len(pfm) // 256, len(ppsg) // 256)
    return h + xgm[0x0C:0x104] + sdat + pfm + ppsg
def unpack(data, base=0):
    ring, out, p, chunk = bytearray(256), bytearray(), 0, 0
    while p < len(data):
        b = data[p]
        lit, mat = b >> 5, b & 31
        size = 1 + lit + (mat >= 2)
        assert (base + p) >> 8 == (base + p + size - 1) >> 8, 'block across a page at %d' % p
        p += 1
        if b == 0:
            assert 0 < chunk < 256, 'chunk of %d bytes' % chunk
            chunk = 0
            continue
        for v in data[p:p + lit]:
            ring[len(out) & 0xFF] = v
            out.append(v)
        p += lit
        chunk += lit
        if mat == 1:
            assert (base + p) & 0xFF == 0, 'next page mark not at a page end'
        elif mat:
            off = data[p]
            p += 1
            assert ((-off) & 0xFF or 256) <= len(out), 'match before the part start'
            s = (len(out) + off) & 0xFF
            for k in range(mat):
                v = ring[(s + k) & 0xFF]
                ring[len(out) & 0xFF] = v
                out.append(v)
            chunk += mat
        assert chunk < 256, 'chunk of %d bytes' % chunk
    assert chunk == 0, 'no end mark'
    return bytes(out)
if __name__ == '__main__':
    open(sys.argv[2], 'wb').write(compile_xgm(open(sys.argv[1], 'rb').read()))
