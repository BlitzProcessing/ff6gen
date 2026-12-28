import struct, sys

INST_SIZE = 69

def load(path, percussion=False):
    d = open(path, 'rb').read()
    assert d[:11] == b'WOPN2-B2NK\0', 'not a WOPN2 bank'
    ver = struct.unpack('<H', d[11:13])[0]
    nmel, nperc = struct.unpack('>HH', d[13:17])
    pos = 18 + (34 * (nmel + nperc) if ver >= 2 else 0) + (nmel * 128 * INST_SIZE if percussion else 0)
    out = {}
    for prog in range(128 if percussion else 128 * nmel):
        b = d[pos + prog * INST_SIZE:pos + (prog + 1) * INST_SIZE]
        name = b[:32].split(b'\0')[0].decode('latin-1').strip()
        note_off = struct.unpack('>h', b[32:34])[0]
        fbalg, lfo = b[35], b[36]
        reg_ops = [b[37 + k * 7:44 + k * 7] for k in range(4)]
        ops = []
        for r in (reg_ops[0], reg_ops[2], reg_ops[1], reg_ops[3]):
            dtmul, tl, ksar, amd1r, d2r, d1lrr, ssg = r
            ops.append((dtmul >> 4 & 7, dtmul & 15, tl & 127, ksar >> 6, ksar & 31, amd1r & 31, d2r & 31,
                        d1lrr & 15, d1lrr >> 4))
        out[prog] = (name, (fbalg & 7, fbalg >> 3 & 7, ops), b[34] + note_off if percussion else note_off, lfo & 7)
    return out
if __name__ == '__main__':
    bank = load(sys.argv[1])
    for p in (map(int, sys.argv[2:]) if len(sys.argv) > 2 else range(128)):
        name, (alg, fb, ops), off, pms = bank[p]
        print('%3d %-28s alg %d fb %d off %+d pms %d' % (p, name, alg, fb, off, pms))
