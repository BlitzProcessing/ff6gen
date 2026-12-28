FAMILIES = {(12, 10): 'Narshe', (24, 54): 'the Magitek factory', (3, 10): 'South Figaro and Albrook'}

APART = {0x108}
from log import vprint
GROUP = 16
def family(m):
    k = (m.prop.pal, m.prop.tilesets[0])
    return k if k in FAMILIES and m.id not in APART else None
def pools(records, disk, workers=None):

    import convert as cv
    rs = sorted(records, key=lambda r: r['id'])
    key = ('tileshare 1',) + family(rs[0]['m'])
    got = disk(key, rs)
    if got is None:
        inputs = [(r['m'], r['extra']) for r in rs]
        run = lambda **kw: dict(results=cv.convert_group(inputs, **kw) if workers is None else workers.submit(cv.convert_group, inputs, **kw).result())
        got = run()
        try: split(got['results'], [r['tile_limit'] for r in rs])
        except ValueError as e:
            vprint('%s: %s; converted without dithering' % (FAMILIES[key[1:]], e))
            got = run(dither=False)
        disk(key, rs, got)
    res = split(got['results'], [r['tile_limit'] for r in rs])
    out = [dict(key=key, members=[r], results=[q], limit=r['tile_limit'], piece=GROUP, family=rs[0]['id']) for r, q in zip(rs, res)]
    for r, q in zip(rs, res): assert q['cram'][1:] == res[0]['cram'][1:]
    return out
def _uses(res):
    mut = [i for a in res['anim'] for i in range(a['first'], a['first'] + a['n'])]
    words = {w & 0x7ff for q2 in res['fmts'].values() for q in q2 for w in q}
    if res['fire']:
        mut += list(range(res['fire_tile'], res['fire_end']))
    mut = sorted(set(mut))
    return words - set(mut), mut
def split(results, limits):
    n = len(results)
    tails = sorted({r['fire_tile'] for r in results if r['fire']} | {a['first'] for r in results for a in r['anim']} | {len(results[0]['tiles'])})
    uses = []
    for r in results:
        if r['fire']: r = dict(r, fire_end=next(t for t in tails if t > r['fire_tile']))
        uses.append(_uses(r))
    tiles = results[0]['tiles']
    static = [s | {0} for s, _ in uses]
    union = set().union(*static)
    if all(len(union) + len(m) <= lim for (_, m), lim in zip(uses, limits)):
        static = [union] * n
    who = {t: tuple(i for i in range(n) if t in static[i]) for t in union}
    classes = {}
    for t in sorted(union): classes.setdefault(who[t], []).append(t)
    order = sorted(classes, key=lambda k: (0 not in classes[k], -len(k), k))
    chunks, loose = [], []
    rest = {}
    for k in order:
        v = classes[k]; cut = len(v) if len(k) == n and len(v) >= GROUP and all(s == union for s in static) else len(v) // GROUP * GROUP
        if 0 in v and not cut: cut = 0
        for j in range(0, cut, GROUP): chunks.append((set(k), v[j:j + GROUP]))
        if v[cut:]: rest[k] = v[cut:]
    count = [len(static[i]) + len(uses[i][1]) for i in range(n)]
    for k in sorted(rest, key=lambda k: (-len(k), k)):
        if k not in rest or len(k) < 2 or 0 in rest[k]: continue
        grp, took = list(rest[k]), {}
        for k2 in sorted((q for q in rest if q != k and set(q) < set(k) and 0 not in rest[q]), key=lambda q: (-len(q), q)):
            for t in rest[k2]:
                if len(grp) == GROUP: break
                grp.append(t); took.setdefault(k2, []).append(t)
        if len(grp) < GROUP: continue
        extra = [sum(1 for t in grp if t not in static[i]) for i in range(n)]
        if any(i in k and count[i] + extra[i] > limits[i] for i in range(n)): continue
        for i in k: count[i] += extra[i]
        chunks.append((set(k), grp)); del rest[k]
        for k2, ts in took.items():
            rest[k2] = [t for t in rest[k2] if t not in ts]
            if not rest[k2]: del rest[k2]
    for k in order: loose += rest.get(k, [])
    out = []
    for i, r in enumerate(results):
        ids = list(dict.fromkeys(t for k, v in chunks if i in k for t in v))
        ids += [t for t in loose if t in static[i]]
        ids.sort(key=lambda t: t != 0) if ids[0] != 0 else None
        ids += uses[i][1]
        at = {t: j for j, t in enumerate(ids)}
        if len(ids) > limits[i]: raise ValueError('tileshare: %d tiles of %d' % (len(ids), limits[i]))
        word = lambda w: (w & ~0x7ff) | at[w & 0x7ff]
        q = dict(r, tiles=[tiles[t] for t in ids],
                 fmts={bg: [[word(w) for w in x] for x in fmt] for bg, fmt in r['fmts'].items()},
                 anim=[dict(a, first=at[a['first']]) for a in r['anim']],
                 fire_tile=at[r['fire_tile']] if r['fire'] else len(ids))
        for a, b in zip(r['anim'], q['anim']):
            assert all(at[a['first'] + j] == b['first'] + j for j in range(a['n']))
        if r['fire']:
            e = next(t for t in tails if t > r['fire_tile'])
            assert all(at[r['fire_tile'] + j] == q['fire_tile'] + j for j in range(e - r['fire_tile']))
        out.append(q)
    return out
LINKS = [{0xE7, 0xEA}, {0x47, 0x62, 0x9C}, {0x36, 0x43}, {0x0E, 0x94}, {0xDB, 0x6D}]
def link(group):

    recs = [(r, q) for p in group for r, q in zip(p['members'], p['results'])]
    recs.sort(key=lambda x: x[0]['id'])
    U, at = [], {}
    joint = []
    for r, q in recs:
        if q['fire']:
            tl = sorted({a['first'] for a in q['anim']} | {len(q['tiles'])})
            q = dict(q, fire_end=next(t for t in tl if t > q['fire_tile']))
        st, mut = _uses(q)
        m0 = min(mut) if mut else len(q['tiles'])
        new = {}
        for t in sorted(st | {0}):
            b = bytes(q['tiles'][t])
            if b not in at:
                at[b] = len(U); U.append(q['tiles'][t])
            new[t] = at[b]
        if mut:
            base = len(U)
            for t in range(m0, len(q['tiles'])):
                if t not in new: new[t] = base + t - m0
            U += q['tiles'][m0:]
        assert 0 in new and new[0] == 0
        word = lambda w, new=new: (w & ~0x7ff) | new[w & 0x7ff]
        joint.append(dict(q, tiles=U, fmts={bg: [[word(w) for w in x] for x in fmt] for bg, fmt in q['fmts'].items()},
                          anim=[dict(a, first=new[a['first']]) for a in q['anim']],
                          fire_tile=new[q['fire_tile']] if q['fire'] else q['fire_tile']))
    for j in joint: j['tiles'] = U
    limits = [r.get('tile_limit', 789) for r, _ in recs]
    res = split(joint, limits)
    fam = recs[0][0]['id']
    return [dict(key=('tilelink', fam), members=[r], results=[q], limit=lim, piece=GROUP, family=fam)
            for (r, _), q, lim in zip(recs, res, limits)]
