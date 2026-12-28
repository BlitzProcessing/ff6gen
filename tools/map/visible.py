import collections, glob, os, re, sys
import fieldpath as walk
from entrances import entrances
HX, HY = 12, 9

SCRIPTED = {113, 168}
TRIG_PTRS, NPC_PTRS = 0xC40000, 0xC41A10
_arrive = None
def arrivals(disasm):

    global _arrive
    if _arrive is None:
        out = collections.defaultdict(set)
        for es in entrances(disasm).values():
            for e in es:
                if 3 <= e['map'] < 0x1fe: out[e['map']].add((e['dx'], e['dy']))
        pat = re.compile(r'load_map\s+(\$[0-9a-fA-F]+|\d+)\s*,\s*\{\s*(\d+)\s*,\s*(\d+)\s*\}')
        for f in glob.glob(os.path.join(disasm, 'src', '**', '*.asm'), recursive=True):
            for mm in pat.finditer(open(f, encoding='latin-1').read()):
                mid = int(mm[1][1:], 16) if mm[1][0] == '$' else int(mm[1])
                if 3 <= mid < 0x1fe: out[mid].add((int(mm[2]), int(mm[3])))
        _arrive = out
    return _arrive
def points(disasm, rom, mid):
    pts = set()
    s, e = rom.word(NPC_PTRS + mid * 2), rom.word(NPC_PTRS + mid * 2 + 2)
    for o in range(s, e, 9):
        r = rom.read(NPC_PTRS + o, 9)
        pts.add((r[4] & 0x7f, r[5] & 0x3f))
    s, e = rom.word(TRIG_PTRS + mid * 2), rom.word(TRIG_PTRS + mid * 2 + 2)
    for o in range(s, e, 5):
        r = rom.read(TRIG_PTRS + o, 5)
        pts.add((r[0], r[1]))
    from area import treasures
    pts |= {(t[0], t[1]) for t in treasures(disasm, mid)}
    return arrivals(disasm).get(mid, set()), pts
def centres(disasm, rom, mid):

    ways, pts = points(disasm, rom, mid)
    if mid in SCRIPTED or not ways or not any(e['map'] == mid for es in entrances(disasm).values() for e in es): return None
    mp = walk.load(disasm, mid); w, h = mp[0], mp[1]
    trig = {(x, y) for e in entrances(disasm).get(mid, []) for x in range(e['x'], e['x'] + e['w'])
            for y in range(e['y'], e['y'] + e['h'])}
    seen = {(x, y, z) for x, y in ways for z in (1, 2) if 0 <= x < w and 0 <= y < h}
    q = collections.deque(seen)
    while q:
        s = q.popleft()
        if s[:2] in trig and s[:2] not in ways: continue
        for _, nx, ny, nz in walk.moves(mp, *s):
            n = (nx, ny, nz)
            if 0 <= nx < w and 0 <= ny < h and n not in seen:
                seen.add(n); q.append(n)
    return {s[:2] for s in seen} | pts
def visible(disasm, rom, m, members):
    if any(m.data.props[k].width or m.data.props[k].height for k in members): return None
    cs = set()
    for k in members:
        c = centres(disasm, rom, k)
        if c is None: return None
        cs |= c
    out = {}
    for bg in (0, 1, 2):
        if not m.layers[bg] or (bg and not m.scrolls_with_bg1(bg)): continue
        w, h, _ = m.layers[bg]
        out[bg] = {((x + dx) % w, (y + dy) % h) for x, y in cs for dx in range(-HX, HX + 1) for dy in range(-HY, HY + 1)}
    return out
def mask(m, vis):
    cut = {}
    for bg, keep in (vis or {}).items():
        w, h, rows = m.layers[bg]
        if not keep or len(keep) >= w * h: continue
        fill = collections.Counter(rows[y][x] for x, y in keep).most_common(1)[0][0]
        new = [list(r) for r in rows]
        cut[bg] = [(x, y) for y in range(h) for x in range(w) if (x, y) not in keep]
        for x, y in cut[bg]: new[y][x] = fill
        m.layers[bg] = (w, h, new)
    m.unseen = {bg: set(v) for bg, v in cut.items()}
    return cut
