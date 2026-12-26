import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, re

ANY = 0xFFFF
MAX_TILES = 7
def _names(disasm):
    return re.findall(r'inc_overlay_prop \w+, "(\w+)"', open(os.path.join(disasm, 'src', 'field', 'overlay.asm')).read())
class Baker:
    def __init__(self, disasm):
        self.disasm = disasm
        self.names = _names(disasm)
        a = os.path.join(disasm, 'assets')
        self.gfx = open(os.path.join(a, 'gfx', 'map_overlay.1bpp'), 'rb').read()
        self.tm = open(os.path.join(a, 'data', 'field', 'overlay_tilemap.bin'), 'rb').read()
        self.sets = {}
        self.pool, self.pool_at = bytearray(), {}
        self.rec, self.rec_at = [], {}
        self.combos = {}
        self.dump_ents = {}
        self.lists = {}
        self.stats = [0, 0, 0]
    def set_of(self, ov):
        if ov not in self.sets:
            raw = open(os.path.join(self.disasm, 'assets', 'data', 'field', 'overlay_prop',
                                    self.names[ov] + '.bin'), 'rb').read()
            slots, tbl = raw[:16], raw[16:16 + 256]
            self.sets[ov] = None if ov == 0 or all(v == 0xff for v in tbl) else (slots, tbl)
        return self.sets[ov]
    def mask(self, slots, v):
        o = v & 0x3f
        assert not (o & 0x11), hex(v)
        s = slots[(o & 0x0e) >> 1 | (8 if o & 0x20 else 0)]
        mk = [[0] * 16 for _ in range(16)]
        for q in range(4):
            p = self.tm[s * 8 + q * 2] | self.tm[s * 8 + q * 2 + 1] << 8
            for y in range(8):
                b = self.gfx[p + y]
                for x in range(8):
                    if b & (0x80 >> x): mk[(q >> 1) * 8 + y][(q & 1) * 8 + x] = 1
        if v & 0x40: mk = [r[::-1] for r in mk]
        if v & 0x80: mk = mk[::-1]
        return mk
    @staticmethod
    def cell_pixels(res, bg, t):
        out = [[None] * 16 for _ in range(16)]
        for q, w in enumerate(res['fmts'][bg][t]):
            b = res['tiles'][w & 0x7ff]
            pal, hi, vf, hf = (w >> 13) & 3, (w >> 15) & 1, (w >> 12) & 1, (w >> 11) & 1
            for y in range(8):
                for x in range(8):
                    sy, sx = (7 - y if vf else y), (7 - x if hf else x)
                    c = (b[sy * 4 + sx // 2] >> (4 if sx % 2 == 0 else 0)) & 15
                    out[(q >> 1) * 8 + y][(q & 1) * 8 + x] = (c, pal, hi)
        return out
    @staticmethod
    def image(mk, pa, pb):
        img = [[None] * 16 for _ in range(16)]
        for y in range(16):
            for x in range(16):
                if not mk[y][x]: continue
                a, b = pa[y][x], pb[y][x] if pb else (0, 0, 0)
                if a[0] and not (b[0] and b[2] and not a[2]): img[y][x] = (a[0], a[1])
                elif b[0]: img[y][x] = (b[0], b[1])
        return img
    def tile(self, rows):

        enc = bytearray([0])
        for r, row in enumerate(rows):
            if any(row):
                enc[0] |= 0x80 >> r
                v = 0
                for c in row: v = v << 4 | c
                enc += v.to_bytes(4, 'big')
        if len(enc) & 1: enc += b'\x00'
        enc = bytes(enc)
        if enc not in self.pool_at:
            assert len(self.pool) % 2 == 0
            self.pool_at[enc] = len(self.pool) // 2
            self.pool += enc
        return self.pool_at[enc]
    def record(self, img, words_a=None, pa=None):
        pals = {p[1] for r in img for p in r if p}
        if not pals: return None
        def quad(qd, pal):
            rows = []
            for y in range(8):
                row = []
                for x in range(8):
                    p = img[(qd >> 1) * 8 + y][(qd & 1) * 8 + x]
                    row.append(p[0] if p and p[1] == pal else 0)
                rows.append(row)
            return rows
        spr = []
        refs = set()
        if words_a is not None:
            for qd in range(4):
                cells = [(y, x) for y in range((qd >> 1) * 8, (qd >> 1) * 8 + 8) for x in range((qd & 1) * 8, (qd & 1) * 8 + 8)]
                if not any(img[y][x] for y, x in cells): continue
                if all((img[y][x] == (pa[y][x][0], pa[y][x][1])) if pa[y][x][0] else img[y][x] is None for y, x in cells):
                    refs.add(qd)
            self.stats[2] += len(refs)
        for qd in sorted(refs):
            spr.append([0x20 | (qd & 1) | (qd >> 1) << 1, words_a[qd] & 0x7fff])
        if not refs and len(pals) == 1:
            pal = pals.pop()
            spr.append([4 | pal << 3] + [self.tile(quad(qd, pal)) for qd in (0, 2, 1, 3)])
        else:
            n = 0
            for qd in range(4):
                if qd in refs: continue
                for pal in sorted({img[(qd >> 1) * 8 + y][(qd & 1) * 8 + x][1] for y in range(8) for x in range(8)
                                   if img[(qd >> 1) * 8 + y][(qd & 1) * 8 + x]}):
                    if n == MAX_TILES: break
                    spr.append([(qd & 1) | (qd >> 1) << 1 | pal << 3, self.tile(quad(qd, pal))])
                    n += 1
        words = tuple([len(spr)] + [w for s in spr for w in s])
        if words not in self.rec_at:
            self.rec_at[words] = len(self.rec)
            self.rec.extend(words)
        return self.rec_at[words]
    def bake(self, c, ds, ov, res, aligned, shift):
        key = (ds, ov)
        if key in self.combos: return self.combos[key]
        st = self.set_of(ov)
        if st is None:
            self.combos[key] = ('NULL', 0); return self.combos[key]
        slots, tbl = st
        rows1, rows2 = res['maps'][0], res['maps'][1]
        h1, w1, h2, w2 = len(rows1), len(rows1[0]), len(rows2), len(rows2[0])
        orig = res['orig1'] or []
        ents, done, pix = [], set(), {}
        def px(bg, t):
            if (bg, t) not in pix: pix[(bg, t)] = self.cell_pixels(res, bg, t)
            return pix[(bg, t)]
        for y in range(h1):
            for x in range(w1):
                t1 = rows1[y][x]
                v = tbl[t1 if t1 < 256 else orig[t1 - 256]]
                if v == 0xff: continue
                mk = self.mask(slots, v)
                if (t1, ANY) not in done:
                    done.add((t1, ANY))
                    r = self.record(self.image(mk, px(0, t1), None), res['fmts'][0][t1], px(0, t1))
                    ents.append((t1, ANY, 0xffff if r is None else r)); self.stats[0] += 1
                if not aligned: continue
                t2 = rows2[(y + shift[1]) % h2][(x + shift[0]) % w2]
                if (t1, t2) in done: continue
                done.add((t1, t2))
                img = self.image(mk, px(0, t1), px(1, t2))
                if img == self.image(mk, px(0, t1), None): continue
                r = self.record(img, res['fmts'][0][t1], px(0, t1))
                ents.append((t1, t2, 0xffff if r is None else r)); self.stats[0] += 1; self.stats[1] += 1
        ents.sort()
        self.dump_ents[key] = list(ents)
        n = 'game_ovlent_d%d_%d' % (ds, ov)
        c.append('@OVLENT %s@\n' % n)
        self.lists[n] = (ds, ents)
        self.combos[key] = (n, len(ents))
        return self.combos[key]
    def tile_len(self, off):
        n = 1 + 4 * bin(self.pool[2 * off]).count('1')
        return n + (n & 1)
    def _page(self, dss, S=''):
        pool, pool_at, rec, rec_at, texts = bytearray(), {}, [], {}, {}
        def tile(off):
            b = bytes(self.pool[2 * off:2 * off + self.tile_len(off)])
            if b not in pool_at: pool_at[b] = len(pool) // 2; pool.extend(b)
            return pool_at[b]
        def record(r):
            if r == 0xffff: return r
            if r not in rec_at:
                n, q, w = self.rec[r], r + 1, [self.rec[r]]
                for _ in range(n):
                    h = self.rec[q]; w.append(h); q += 1
                    if h & 0x20: w.append(self.rec[q]); q += 1; continue
                    k = 4 if h & 4 else 1
                    w += [tile(t) for t in self.rec[q:q + k]]; q += k
                rec_at[r] = len(rec); rec.extend(w)
            return rec_at[r]
        nent = 0
        for nm, (ds, ents) in sorted(self.lists.items()):
            if ds not in dss: continue
            vals = [v for t1, t2, r in ents for v in (t1, t2, record(r))]
            nent += 2 * max(1, len(vals))
            texts[nm] = 'static const u16 %s[%d] %s = { %s };\n' % (nm, max(1, len(vals)), S,
                                                                   ', '.join('0x%04X' % v for v in vals) or '0')
        return pool, rec, texts, nent
    def page_bytes(self, dss):
        pool, rec, _, nent = self._page(set(dss))
        return len(pool) + 2 * len(rec) + nent
    def emit_pages(self, c, page_dss):
        texts = {}
        for p, dss in sorted(page_dss.items()):
            S = '__attribute__((aligned(2), section(".page%d")))' % p
            pool, rec, t, nent = self._page(set(dss), S)
            texts.update(t)
            def expand(rw, pl, r):
                n, q, out = rw[r], r + 1, []
                for _ in range(n):
                    h = rw[q]; q += 1; out.append(h)
                    if h & 0x20: out.append(rw[q]); q += 1; continue
                    for o in rw[q:q + (4 if h & 4 else 1)]:
                        m = pl[2 * o]; out.append(bytes(pl[2 * o:2 * o + 1 + 4 * bin(m).count('1')]))
                    q += 4 if h & 4 else 1
                return out
            for nm, (ds, ents) in self.lists.items():
                if ds not in dss: continue
                vals = [int(v, 16) for v in t[nm].split('{ ')[1].split(' }')[0].split(', ')] if ents else []
                for k, (t1, t2, r) in enumerate(ents):
                    assert vals[3 * k:3 * k + 2] == [t1, t2]
                    r2 = vals[3 * k + 2]
                    assert (r == 0xffff) == (r2 == 0xffff) and (r == 0xffff or expand(self.rec, self.pool, r) == expand(rec, pool, r2)), nm
            if not (len(pool) < 0x20000 and len(rec) < 0x10000):
                print('OVER the overlay u16 range, page %d: pool %d B, %d records' % (p, len(pool), len(rec)))
                assert os.environ.get('FF6_MEASURE')
            c.append('const u8 ovl_pool_p%d[%d] %s = { %s };\n' % (p, max(1, len(pool)), S, ', '.join(map(str, pool)) or '0'))
            c.append('const u16 ovl_rec_p%d[%d] %s = { %s };\n' % (p, max(1, len(rec)), S, ', '.join(map(str, rec)) or '0'))
            vprint('overlays, page %d: %d B of tiles, %d B of records, %d B of entry lists' % (p, len(pool), 2 * len(rec), nent))
        return texts
    def emit(self, c):
        vprint('overlays: %d images (%d with BG2), %d quadrants on the map tile, %d B of tiles (%d pad bytes), %d B of records' % (
            self.stats[0], self.stats[1], self.stats[2], len(self.pool), len(self.pool_at), 2 * len(self.rec)))
