import numpy as np
TILES = 32
def centres(m):
    w, h, rows = m.layers[2]
    return [(x * 16 - 8, y * 16 - 8) for y in range(h) for x in range(w) if rows[y][x] == 4]
def pictures(m):
    w, h, rows = m.layers[2]
    at = [(x, y) for y in range(1, h - 1) for x in range(1, w - 1) if rows[y][x] == 4]
    x, y = next(p for p in at if not any(q != p and abs(q[0] - p[0]) < 4 and abs(q[1] - p[1]) < 4 for q in at))
    out = []
    for f in ((0, m.anim3['size']) if m.anim3 else (0, 0)):
        im = np.zeros((48, 48), int)
        for dy in range(3):
            for dx in range(3):
                for q, w3 in enumerate(m.cell(2, rows[y + dy - 1][x + dx - 1])):
                    px = m.tile_pixels_frame(2, w3, f) if m.anim3 else m.tile_pixels(2, w3)
                    im[dy * 16 + (q >> 1) * 8:dy * 16 + (q >> 1) * 8 + 8, dx * 16 + (q & 1) * 8:dx * 16 + (q & 1) * 8 + 8] = px
        out.append(im[8:40, 8:40])
    return out
def sprite(m, pals):
    import colorconv as cc
    from render import compose
    from snesgfx import pack_md_tile
    pics, under = pictures(m), np.asarray(compose(m, m.rgb, bg3_alpha=0), float)
    H, W = under.shape[:2]
    seen = {}
    for x, y in centres(m):
        for im in pics:
            for py, px in zip(*np.nonzero(im)):
                if 0 <= y + py < H and 0 <= x + px < W: seen.setdefault(int(im[py, px]), []).append(under[y + py, x + px])
    best = None
    for line, words in sorted(pals.items()):
        cols = np.array([cc.show(((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7)) for w in words], float)
        err, pick = 0.0, {}
        for c, u in seen.items():
            u = np.array(u); want = (u + np.array(m.rgb(c), float)) // 2
            l = (cc._lin(u)[:, None] + cc._lin(cols)[None]) / 2
            mix = np.where(l > 0.0031308, 1.055 * np.maximum(l, 1e-9) ** (1 / 2.4) - 0.055, 12.92 * l) * 255
            e = np.sqrt(cc.cie94_sq(want[:, None], mix)).sum(0)
            pick[c] = int(e.argmin()) + 1; err += float(e.min())
        if best is None or err < best[0]: best = (err, line, pick)
    err, line, pick = best
    out = b''
    for im in pics:
        px = [[pick[int(c)] if c and (x + y) & 1 else 0 for x, c in enumerate(r)] for y, r in enumerate(im)]
        out += b''.join(pack_md_tile([r[tx * 8:tx * 8 + 8] for r in px[ty * 8:ty * 8 + 8]]) for tx in range(4) for ty in range(4))
    return out, line, pick, err / sum(len(v) for v in seen.values())
