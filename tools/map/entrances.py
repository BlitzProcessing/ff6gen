import os, re
def _load(disasm, name, size):
    d = os.path.join(disasm, 'assets/data/field')
    b = open(os.path.join(d, name + '.bin'), 'rb').read()
    ptr = [int(v) for v in re.findall(r'^_\d+ = (\d+)', open(os.path.join(d, name + '.ptr')).read(), re.M)]
    ptr.append(len(b))
    return [[b[o:o + size] for o in range(ptr[m], ptr[m + 1], size)] for m in range(len(ptr) - 1)]
def entrances(disasm):
    out = {}
    for m, ents in enumerate(_load(disasm, 'short_entrance', 6)):
        for e in ents:
            w = e[2] | e[3] << 8
            out.setdefault(m, []).append(dict(x=e[0], y=e[1], w=1, h=1, map=w & 0x1ff, parent=bool(w & 0x200),
                                              lower=bool(w & 0x400), name=bool(w & 0x800), facing=(w >> 12) & 3,
                                              dx=e[4], dy=e[5]))
    for m, ents in enumerate(_load(disasm, 'long_entrance', 7)):
        for e in ents:
            w = e[3] | e[4] << 8
            n = (e[2] & 0x7f) + 1
            out.setdefault(m, []).append(dict(x=e[0], y=e[1], w=1 if e[2] & 0x80 else n, h=n if e[2] & 0x80 else 1,
                                              map=w & 0x1ff, parent=bool(w & 0x200), lower=bool(w & 0x400),
                                              name=bool(w & 0x800), facing=(w >> 12) & 3, dx=e[5], dy=e[6]))
    return out
def reachable(disasm, start, depth=3):
    ents = entrances(disasm)
    seen, frontier = {start: 0}, [start]
    while frontier:
        m = frontier.pop(0)
        if seen[m] >= depth:
            continue
        for e in ents.get(m, []):
            t = e['map']
            if t >= 3 and t != 0x1ff and t not in seen:
                seen[t] = seen[m] + 1
                frontier.append(t)
    return seen
if __name__ == '__main__':
    import sys
    disasm, start = sys.argv[1], int(sys.argv[2], 0)
    ents = entrances(disasm)
    r = reachable(disasm, start, int(sys.argv[3]) if len(sys.argv) > 3 else 3)
    for m, d in sorted(r.items(), key=lambda kv: kv[1]):
        print('map 0x%03x depth %d: %d entrances -> %s' % (m, d, len(ents.get(m, [])),
              sorted({hex(e['map']) for e in ents.get(m, [])})))
