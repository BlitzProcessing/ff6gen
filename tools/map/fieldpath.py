import collections, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'map'))
DX = [0, 0, 1, 0, -1, 1, 1, -1, -1]
DY = [0, -1, 0, 1, 0, -1, 1, 1, -1]
DIR_BIT = [0x08, 0x01, 0x04, 0x02]
BTN = {1: 'U', 2: 'R', 3: 'D', 4: 'L', 5: 'R', 6: 'R', 7: 'L', 8: 'L'}
_cache = {}
def load(disasm, map_id):
    if (disasm, map_id) not in _cache:
        from ff6map import FF6Data
        global _data
        if '_data' not in globals(): _data = FF6Data(disasm)
        m = _data.load(map_id)
        w, h, rows = m.layers[0]
        tp = m.tile_prop
        rows = [list(r) for r in rows]
        opened = {0x15: (0, [0x04], [0x14]), 0x17: (0, [0x06], [0x16]), 0x1c: (-1, [0x08, 0x09, 0x0a], [0x18, 0x19, 0x1a])}
        for y in range(1, h):
            for x in range(w):
                t = m.layers[0][2][y][x]
                if t in opened and tp[t] != 0xf7 and tp[t] & 0x20:
                    dx, top, btm = opened[t]
                    for i in range(len(top)):
                        if 0 <= x + dx + i < w:
                            rows[y - 1][x + dx + i] = top[i]
                            rows[y][x + dx + i] = btm[i]
        _cache[disasm, map_id] = (w, h, rows, tp)
    return _cache[disasm, map_id]
AVOID = set()
def moves(mp, x, y, z):
    if AVOID: return [s for s in _moves(mp, x, y, z) if (s[1], s[2]) not in AVOID]
    return _moves(mp, x, y, z)
def _moves(mp, x, y, z):
    w, h, rows, tp = mp
    p1 = lambda tx, ty: tp[rows[ty % h][tx % w]]
    p2 = lambda tx, ty: tp[256 + rows[ty % h][tx % w]]
    b8, b9 = p1(x, y), p2(x, y)
    out = []
    if not ((b8 & 4) and z == 2) and (b8 & 0xc0):
        if not (b8 & 0x80):
            cand = [(5, 1, -1, 0x40), (7, -1, 1, 0x40)]
        else:
            cand = [(6, 1, 1, 0x80), (8, -1, -1, 0x80)]
        for d, dx, dy, bit in cand:
            t = p1(x + dx, y + dy)
            if t != 0xf7 and (t & bit):
                nz = b8 & 3 if not (b8 & 4) and (b8 & 3) != 3 else z
                out.append((d, x + dx, y + dy, nz))
    for d in (1, 2, 3, 4):
        if not (b9 & DIR_BIT[d - 1]): continue
        nx, ny = x + DX[d], y + DY[d]
        dst = p1(nx, ny)
        if (dst & 7) == 7: continue
        if b8 & 4:
            if z & 1:
                if dst & 2: continue
            elif dst & 1: continue
        elif (dst & 3) != 3:
            if (b8 & 3) == 3:
                if dst & 4: continue
            elif ((b8 & 3) ^ 3) & dst: continue
        nz = b8 & 3 if (b8 & 7) < 3 else z
        out.append((d, nx, ny, nz))
    return out
def find(disasm, map_id, x0, y0, x1, y1, z0=None):
    mp = load(disasm, map_id)
    starts = [(x0, y0, z0)] if z0 else [(x0, y0, 1), (x0, y0, 2)]
    prev = {s: None for s in starts}
    q = collections.deque(starts)
    while q:
        s = q.popleft()
        if s[:2] == (x1, y1):
            path = []
            while prev[s]:
                d, ps = prev[s]
                path.append((d, s[0], s[1]))
                s = ps
            return path[::-1]
        for d, nx, ny, nz in moves(mp, *s):
            n = (nx, ny, nz)
            if n not in prev and 0 <= nx < mp[0] and 0 <= ny < mp[1]:
                prev[n] = (d, s)
                q.append(n)
    return None
def find_world(disasm, x0, y0, x1, y1, riding=False):
    if 'world' not in _cache:
        import re
        tmap = open(os.path.join(disasm, 'assets/data/world/world_1_tilemap.bin'), 'rb').read()
        src = open(os.path.join(disasm, 'src/world/tile_prop.asm')).read()
        props = [int(v, 16) for v in re.findall(r'\$([0-9a-fA-F]{4})', src[src.index('WorldTileProp:'):])][:256]
        _cache['world'] = (tmap, props)
    tmap, props = _cache['world']
    block = 0x01 if riding else 0x10
    prev = {(x0, y0): None}
    q = collections.deque([(x0, y0)])
    while q:
        s = q.popleft()
        if s == (x1, y1):
            path = []
            while prev[s]:
                d, ps = prev[s]
                path.append((d, s[0], s[1]))
                s = ps
            return path[::-1]
        for d in (1, 2, 3, 4):
            n = ((s[0] + DX[d]) & 255, (s[1] + DY[d]) & 255)
            if n not in prev and not props[tmap[n[1] * 256 + n[0]]] & block and n not in AVOID:
                prev[n] = (d, s)
                q.append(n)
    return None
if __name__ == '__main__':
    a = sys.argv
    p = find(a[1], int(a[2]), *map(int, a[3:7]))
    print('no path' if p is None else ' '.join('%s%d,%d' % (BTN[d], x, y) for d, x, y in p))
