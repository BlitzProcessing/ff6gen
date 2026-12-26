import os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
from ff6map import FF6Data

def layer_indices(m, bg):
    w, h, rows = m.layers[bg]
    idx = np.zeros((h * 16, w * 16), np.uint8)
    pri = np.zeros((h * 16, w * 16), bool)
    cache = {}
    for ty in range(h):
        for tx in range(w):
            t = rows[ty][tx]
            if t not in cache:
                block = np.zeros((16, 16), np.uint8)
                pblk = np.zeros((16, 16), bool)
                for q, word in enumerate(m.cell(bg, t)):
                    oy, ox = (q >> 1) * 8, (q & 1) * 8
                    block[oy:oy + 8, ox:ox + 8] = m.tile_pixels(bg, word)
                    pblk[oy:oy + 8, ox:ox + 8] = bool(word & 0x2000)
                cache[t] = (block, pblk)
            idx[ty * 16:ty * 16 + 16, tx * 16:tx * 16 + 16], pri[ty * 16:ty * 16 + 16, tx * 16:tx * 16 + 16] = cache[t]
    return idx, pri

def compose(m, rgb_of, bg3_alpha=0.5):
    lay = {bg: layer_indices(m, bg) for bg in range(3) if m.layers[bg]}
    w, h = m.layers[0][0] * 16, m.layers[0][1] * 16
    pal = np.array([rgb_of(i) for i in range(len(m.colors))], np.float32)
    out = np.tile(pal[0], (h, w, 1))
    def put(bg, want_pri):
        if bg not in lay: return
        idx, pri = lay[bg]
        idx, pri = np.resize(idx, (h, w)), np.resize(pri, (h, w))
        mask = (idx != 0) & (pri == want_pri)
        out[mask] = pal[idx[mask]]
    for bg, p in ((1, False), (0, False), (1, True), (0, True)):
        put(bg, p)
    if 2 in lay:
        idx, _ = lay[2]
        idx = np.resize(idx, (h, w))
        mask = idx != 0
        out[mask] = np.minimum(255, out[mask] + pal[idx[mask]] * bg3_alpha)
    return Image.fromarray(out.astype(np.uint8))

if __name__ == '__main__':
    disasm, map_id, out = sys.argv[1], int(sys.argv[2], 0), sys.argv[3]
    d = FF6Data(disasm)
    m = d.load(map_id)
    compose(m, m.rgb).save(out)
    print('wrote', out)
