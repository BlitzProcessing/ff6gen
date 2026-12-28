import os, sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'map'))
from ff6map import FF6Data
from render import layer_indices
import colorconv as cc
def index_image(m):
    lay = {bg: layer_indices(m, bg) for bg in range(2) if m.layers[bg]}
    w, h = m.layers[0][0] * 16, m.layers[0][1] * 16
    out = np.zeros((h, w), np.int32)
    for bg, p in ((1, False), (0, False), (1, True), (0, True)):
        if bg not in lay: continue
        ri, rp = lay[bg]
        yy, xx = np.arange(h)[:, None] % ri.shape[0], np.arange(w)[None, :] % ri.shape[1]
        idx, pri = ri[yy, xx], rp[yy, xx]
        mask = (idx != 0) & (pri == p)
        out[mask] = idx[mask]
    for x, y in getattr(m, 'unseen', {}).get(0, ()):
        out[y * 16:y * 16 + 16, x * 16:x * 16 + 16] = 0
    return out
def stats(img, ncol):
    cnt = np.bincount(img.ravel(), minlength=ncol)
    adj = np.zeros((ncol, ncol))
    for a, b in ((img[:, :-1], img[:, 1:]), (img[:-1, :], img[1:, :])):
        k = a != b
        np.add.at(adj, (a[k], b[k]), 1)
    return cnt, adj
def round_md(rgb):
    return tuple(min(7, (v * 7 + 127) // 255) for v in rgb)
def march_nearest(rgb):
    sys.path.insert(0, HERE)
    from march import GEN as MG, GEN_LAB, lab
    d = ((GEN_LAB - lab(rgb)) ** 2).sum(1)
    return MG[int(d.argmin())]
def methods(m, cnt, adj):
    n = len(m.colors)
    rgbs = [m.rgb(i) for i in range(n)]
    out = {'round': [round_md(c) for c in rgbs], 'nearest': [march_nearest(c) for c in rgbs], 'joint': [None] * n}
    for p0 in range(0, n, 16):
        ix = list(range(p0 + 1, min(n, p0 + 16)))
        if not ix: continue
        sub = adj[np.ix_(ix, ix)]
        res = cc.convert([rgbs[i] for i in ix], cnt[ix], sub)
        for i, g in zip(ix, res): out['joint'][i] = g
    out['joint'][0] = out['nearest'][0]
    for p0 in range(16, n, 16): out['joint'][p0] = out['nearest'][p0]
    return rgbs, out
def score(img, rgbs, gens, adj):
    src = cc.cielab(rgbs)
    dst = cc.cielab([cc.show(g) for g in gens])
    per = np.sqrt(((src - dst) ** 2).sum(1))
    cnt = np.bincount(img.ravel(), minlength=len(rgbs))
    mean = (per * cnt).sum() / cnt.sum()
    hue = np.sqrt(((src[:, 1:] - dst[:, 1:]) ** 2).sum(1))
    hmean = (hue * cnt).sum() / cnt.sum()
    dl_s = src[:, 0][:, None] - src[:, 0][None, :]
    dl_d = dst[:, 0][:, None] - dst[:, 0][None, :]
    big = np.abs(dl_s) > cc.FLIP
    flip = big & (dl_d * dl_s < 0)
    de_s = np.sqrt(((src[:, None, :] - src[None, :, :]) ** 2).sum(2))
    merged = (de_s > cc.MERGE_DE) & (np.abs(dst[:, None, :] - dst[None, :, :]).sum(2) == 0)
    tot = adj.sum()
    return mean, hmean, (adj * flip).sum() / max(tot, 1), (adj * merged).sum() / max(tot, 1)
def main():
    disasm, out, maps = sys.argv[1], sys.argv[2], [int(x, 0) for x in sys.argv[3:]]
    d = FF6Data(disasm)
    rows = []
    for mid in maps:
        m = d.load(mid)
        img = index_image(m)
        cnt, adj = stats(img, len(m.colors))
        rgbs, res = methods(m, cnt, adj)
        line = ['map $%02X' % mid]
        tiles = [np.array(rgbs, np.uint8)[img]]
        for k in ('round', 'nearest', 'joint'):
            mean, hmean, flips, merges = score(img, rgbs, res[k], adj)
            line.append('%s dE %.4f hue %.4f flip %.1f%% merge %.1f%%' % (k, mean, hmean, flips * 100, merges * 100))
            tiles.append(np.array([cc.show(g) for g in res[k]], np.uint8)[img])
        print('  '.join(line))
        h, w = img.shape
        crop = [t[:min(h, 256), :min(w, 384)] for t in tiles]
        rows.append(np.concatenate([np.pad(c, ((0, 4), (0, 4), (0, 0))) for c in crop], 1))
    wmax = max(r.shape[1] for r in rows)
    Image.fromarray(np.concatenate([np.pad(r, ((0, 0), (0, wmax - r.shape[1]), (0, 0))) for r in rows], 0)).save(out)
if __name__ == '__main__':
    main()
