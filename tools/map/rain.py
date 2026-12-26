import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'gfx'))
from snesgfx import bgr555_to_rgb
import colorconv as cc
def has_rain(d, mid):
    p = d.props[mid]
    return bool(p.anim_bg3) and d.anim_bg3_names[p.anim_bg3 - 1][0] == 'RAIN'
def targets(d, mid):

    m = d.load(mid)
    col = m.colors
    tot, n = [0, 0, 0], 0
    lay = [m.layers[i] for i in (0, 1)]
    w, h, rows1 = lay[0]
    for ty in range(h):
        for tx in range(w):
            for q, word in enumerate(m.cell(0, rows1[ty][tx])):
                for r in m.tile_pixels(0, word):
                    for v in r:
                        if v:
                            c = bgr555_to_rgb(col[v])
                            tot = [a + b for a, b in zip(tot, c)]; n += 1
    mean = [a / max(n, 1) for a in tot]
    rain = [bgr555_to_rgb(col[4 + k]) for k in (1, 2, 3)]
    half = lambda c: tuple(round((a + b) / 2) for a, b in zip(c, mean))
    return [half(min(rain, key=sum)), half(max(rain, key=sum)), max(rain, key=sum)]
def look(tgts, lines, labdist):
    words = [cc.md_word(cc.nearest(t)) for t in tgts]
    best = None
    for ln, ents in lines.items():
        if not ents: continue
        pick = [min(ents, key=lambda e: labdist(w, e[1])) for w in words]
        cost = sum(labdist(w, e[1]) for w, e in zip(words, pick))
        if best is None or cost < best[0]:
            best = (cost, ln, [e[0] for e in pick])
    if best is None:
        return 0
    _, ln, (e1, e2, e3) = best
    return 0x8000 | ln << 12 | e3 << 8 | e2 << 4 | e1
