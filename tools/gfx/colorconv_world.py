import os, sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import colorconv as cc
import colorconv_eval as ev
def world_index(disasm):
    gfx = open(os.path.join(disasm, 'assets/gfx/world_1_bg.4bpp'), 'rb').read()
    palw = open(os.path.join(disasm, 'assets/gfx/world_1_bg.pal'), 'rb').read()
    tmap = open(os.path.join(disasm, 'assets/data/world/world_1_tilemap.bin'), 'rb').read()
    tiles = np.zeros((256, 8, 8), np.int32)
    for t in range(256):
        sel = gfx[0x2400 + t // 2] >> (4 if t & 1 else 0) & 15
        raw = gfx[0x400 + t * 32:0x400 + t * 32 + 32]
        for y in range(8):
            for x in range(8):
                tiles[t, y, x] = sel << 4 | (raw[y * 4 + x // 2] >> (4 if x & 1 else 0) & 15)
    meta = np.array([[tiles[gfx[m * 4 + k]] for k in range(4)] for m in range(256)])
    mt = np.concatenate([np.concatenate([meta[:, 0], meta[:, 1]], 2), np.concatenate([meta[:, 2], meta[:, 3]], 2)], 1)
    grid = np.frombuffer(tmap[:65536], np.uint8).reshape(256, 256)
    img = mt[grid].transpose(0, 2, 1, 3).reshape(256 * 16, 256 * 16)
    rgbs = [cc.snes_rgb(palw[i] | palw[i + 1] << 8) for i in range(0, 256, 2)]
    return img, rgbs
def main():
    disasm, out = sys.argv[1], sys.argv[2]
    img, rgbs = world_index(disasm)
    cnt, adj = ev.stats(img, len(rgbs))
    res = {'round': [ev.round_md(c) for c in rgbs], 'nearest': [ev.march_nearest(c) for c in rgbs], 'joint': [None] * len(rgbs)}
    for p0 in range(0, len(rgbs), 16):
        ix = list(range(p0, p0 + 16))
        for i, g in zip(ix, cc.convert([rgbs[i] for i in ix], cnt[ix], adj[np.ix_(ix, ix)])): res['joint'][i] = g
    crops = [(64 * 16 - 64, 75 * 16 - 64, 384, 256), (80 * 16, 100 * 16, 384, 256)]
    rows = []
    for x0, y0, w, h in crops:
        sub = img[y0:y0 + h, x0:x0 + w]
        tiles = [np.array(rgbs, np.uint8)[sub]] + [np.array([cc.show(g) for g in res[k]], np.uint8)[sub] for k in res]
        rows.append(np.concatenate([np.pad(t, ((0, 4), (0, 4), (0, 0))) for t in tiles], 1))
    Image.fromarray(np.concatenate(rows, 0)).save(out)
    for k in res:
        mean, hmean, flips, merges = ev.score(img, rgbs, res[k], adj)
        print('%s dE %.4f hue %.4f flip %.1f%% merge %.1f%%' % (k, mean, hmean, flips * 100, merges * 100))
    for i in np.argsort(-cnt)[:10]:
        print(i, cnt[i], rgbs[i], ' '.join('%s %s' % (k, cc.show(res[k][i])) for k in res))
if __name__ == '__main__':
    main()
