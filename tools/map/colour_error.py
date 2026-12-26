import os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'gfx')]
from ff6map import FF6Data
from convert import convert, render_md, cie94
from render import compose
from area import signature
import colorconv as cc
import content
def seen(img):
    l = cc._lin(np.asarray(img, float))
    p = np.pad(l, ((1, 1), (1, 1), (0, 0)), mode='edge')
    k = [1, 2, 1]
    l = sum(k[i] * k[j] * p[i:i + l.shape[0], j:j + l.shape[1]] for i in range(3) for j in range(3)) / 16
    return np.where(l > 0.0031308, 1.055 * l ** (1 / 2.4) - 0.055, 12.92 * l) * 255
def reference(m):
    return cc.cielab(seen(compose(m, m.rgb, bg3_alpha=0))) * 100
def error(m, res, a=None):
    if a is None: a = reference(m)
    b = cc.cielab(seen(render_md(m, res, rgb_of=lambda w: cc.show(((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7))))) * 100
    de = cie94(a, b)
    return de.mean(), np.percentile(de, 95)

def cie94_(a, b):
    dl = a[..., 0] - b[..., 0]
    c1, c2 = np.hypot(a[..., 1], a[..., 2]), np.hypot(b[..., 1], b[..., 2])
    dc = c1 - c2
    dh2 = np.maximum(((a[..., 1:] - b[..., 1:]) ** 2).sum(-1) - dc ** 2, 0)
    return np.sqrt(dl ** 2 + (dc / (1 + 0.045 * c1)) ** 2 + dh2 / (1 + 0.015 * c1) ** 2)
def main():
    args = [a for i, a in enumerate(sys.argv[1:], 1) if not a.startswith('--') and sys.argv[i - 1] != '--maps']
    disasm = args[0] if args else os.path.join(HERE, '..', '..', 'disasm')
    d = FF6Data(disasm)
    only = None
    if '--maps' in sys.argv:
        only = {int(v, 0) for v in sys.argv[sys.argv.index('--maps') + 1].split(',')}
    seen, rows = set(), []
    for mid in content.maps(disasm):
        sig = signature(d.props[mid])
        if sig in seen or (only and mid not in only): continue
        seen.add(sig)
        m = d.load(mid)
        res = convert(m, 2, bg3=False, dither=False if '--plain' in sys.argv else None)
        mean, p95 = error(m, res)
        rows.append((mean, p95, mid, len(res['tiles']), res['merged']))
        print('map 0x%03x: mean %.2f, 95%% %.2f, %d tiles, %d approximated' % (mid, mean, p95, len(res['tiles']), res['merged']), flush=True)
    print('\nworst (mean):')
    for mean, p95, mid, n, ap in sorted(rows, reverse=True)[:12]:
        print('  map 0x%03x  mean %.2f  95%% %.2f  tiles %d  approximated %d' % (mid, mean, p95, n, ap))
if __name__ == '__main__':
    main()
