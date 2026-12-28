import contextlib
import numpy as np

STEPS = 'console'
DAC = {'console': [0, 49, 87, 119, 146, 174, 206, 255], 'even': [v * 34 for v in range(8)]}[STEPS]
GEN = [(r, g, b) for r in range(8) for g in range(8) for b in range(8)]
def _lin(c):
    c = np.asarray(c, float) / 255
    return np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
def cielab(rgb):
    l = _lin(rgb)
    xyz = l @ np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]]).T
    xyz = xyz / [0.9505, 1.0, 1.089]
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1) / 100
GEN_LAB = cielab([[DAC[v] for v in g] for g in GEN])
@contextlib.contextmanager
def even_steps():
    global DAC, GEN_LAB
    kept = DAC, GEN_LAB
    DAC = [v * 34 for v in range(8)]; GEN_LAB = cielab([[DAC[v] for v in g] for g in GEN])
    try: yield
    finally: DAC, GEN_LAB = kept
def chroma_ref(c1, c2):
    return np.sqrt(c1 * c2)
def cie94_sq(a, b):
    a, b = cielab(a) * 100, cielab(b) * 100
    c1, c2 = np.hypot(a[..., 1], a[..., 2]), np.hypot(b[..., 1], b[..., 2])
    dh2 = np.maximum(((a[..., 1:] - b[..., 1:]) ** 2).sum(-1) - (c1 - c2) ** 2, 0)
    c = chroma_ref(c1, c2)
    return (a[..., 0] - b[..., 0]) ** 2 + ((c1 - c2) / (1 + 0.045 * c)) ** 2 + dh2 / (1 + 0.015 * c) ** 2
def md_word(g):
    return g[2] << 9 | g[1] << 5 | g[0] << 1
def snes_rgb(c15):

    return ((c15 & 31) * 255 // 31, (c15 >> 5 & 31) * 255 // 31, (c15 >> 10 & 31) * 255 // 31)
AB_K = 1.0
HUE_K = 0.0
CONTRAST_K = 0.0
FLIP = 0.02
MERGE_DE = 0.035
CANDS = 14
AB_SLACK = 0.02
FLIP_COST = 0.004
MERGE_COST = 0.001
LINE_K = 4.0
LINE_KEEP = 0.8
LINE_MIN = 0.03
def line_pairs(img, rgbs):
    n = len(rgbs)
    L = cielab(np.asarray(rgbs, float))[:, 0]
    out = np.zeros((n, n))
    for im in (img, img.T):
        v = L[im]
        a, p, b = im[:, :-2], im[:, 1:-1], im[:, 2:]
        k = np.minimum(v[:, :-2], v[:, 2:]) - v[:, 1:-1] >= LINE_MIN
        for s in (a, b): np.add.at(out, (p[k], s[k]), 1)
        a, p, q, b = im[:, :-3], im[:, 1:-2], im[:, 2:-1], im[:, 3:]
        k = (np.minimum(v[:, :-3], v[:, 3:]) - np.maximum(v[:, 1:-2], v[:, 2:-1]) >= LINE_MIN) & (np.abs(v[:, 1:-2] - v[:, 2:-1]) < LINE_MIN)
        for r in (p, q):
            for s in (a, b): np.add.at(out, (r[k], s[k]), .5)
    return out
def convert(rgbs, weights=None, adj=None, lines=None):
    n = len(rgbs)
    if not n: return []
    src = cielab(rgbs)
    w = np.ones(n) if weights is None else np.asarray(weights, float) + 1e-3
    share = w / w.sum()
    a = np.ones((n, n)) if adj is None else np.asarray(adj, float)
    a = a + a.T
    np.fill_diagonal(a, 0)
    if a.sum(): a = a / a.sum() * w.sum()
    d = GEN_LAB[None, :, :] - src[:, None, :]
    c_src = np.hypot(src[:, 1], src[:, 2])[:, None] * 100
    c_gen = np.hypot(GEN_LAB[:, 1], GEN_LAB[:, 2])[None, :] * 100
    dc = (c_gen - c_src) / 100
    dh2 = np.maximum(d[:, :, 1] ** 2 + d[:, :, 2] ** 2 - dc ** 2, 0)
    c_ref = chroma_ref(c_src, c_gen)
    err = d[:, :, 0] ** 2 + (dc / (1 + 0.045 * c_ref)) ** 2 + AB_K * dh2 / (1 + 0.015 * c_ref) ** 2
    cands = np.argsort(err, 1)[:, :CANDS]
    ab = np.sqrt(d[:, :, 1] ** 2 + d[:, :, 2] ** 2)
    ab_max = ab[np.arange(n), cands[:, 0]] + AB_SLACK
    cands = [[g for g in c if ab[i, g] <= ab_max[i]] for i, c in enumerate(cands)]
    pick = np.array([c[0] for c in cands])
    dl_src = src[:, 0][:, None] - src[:, 0][None, :]
    de_src = np.sqrt(((src[:, None, :] - src[None, :, :]) ** 2).sum(2))
    def pair_cost(i, gi, sel):
        lg = GEN_LAB[gi, 0] - GEN_LAB[sel, 0]
        c = CONTRAST_K * a[i] * (lg - dl_src[i]) ** 2
        flip = (np.abs(dl_src[i]) > FLIP) & (lg * dl_src[i] < 0)
        c = c + a[i] * flip * FLIP_COST
        merge = (sel == gi) & (de_src[i] > MERGE_DE)
        c = c + a[i] * merge * MERGE_COST
        if lines is not None:
            c = c + LINE_K * (lines[i] * np.maximum(0, -LINE_KEEP * dl_src[i] + lg) ** 2 * (dl_src[i] < 0) +
                              lines[:, i] * np.maximum(0, LINE_KEEP * dl_src[i] - lg) ** 2 * (dl_src[i] > 0))
        c[i] = 0
        return c.sum()
    for _ in range(12):
        changed = False
        for i in np.argsort(-w):
            best, bc = pick[i], None
            for g in cands[i]:
                cost = w[i] * err[i, g] + pair_cost(i, g, pick)
                if bc is None or cost < bc - 1e-12: best, bc = g, cost
            if best != pick[i]: pick[i] = best; changed = True
        if not changed: break
    return [GEN[k] for k in pick]
def nearest(rgb):
    return convert([rgb])[0]
def nearest_tinted(rgb, tol=34, cmin=3):
    g0 = nearest(rgb)
    if not g0[0] == g0[1] == g0[2]:
        return g0
    s = cielab([rgb])[0] * 100
    if np.hypot(s[1], s[2]) < cmin:
        return g0
    h = np.degrees(np.arctan2(s[2], s[1]))
    g = GEN_LAB * 100
    gh = np.degrees(np.arctan2(g[:, 2], g[:, 1]))
    ok = np.array([min(c) == g0[0] and max(c) > g0[0] for c in GEN]) & (np.abs((gh - h + 180) % 360 - 180) <= tol)
    if not ok.any():
        return g0
    d = ((g - s) ** 2 * [9, 1, 1]).sum(1)
    d[~ok] = 1e9
    return GEN[int(d.argmin())]
def show(g):
    return tuple(DAC[v] for v in g)
