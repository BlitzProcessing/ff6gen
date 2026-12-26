import os, re, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'gfx'))
from snesgfx import decode_2bpp_tile, decode_4bpp_tile, bgr555_to_rgb
def _asm_list(path, macro):
    pat = re.compile(r'^\s*' + macro + r'\s+(\w+)\s*,\s*"([^"]+)"', re.M)
    return [(m.group(1), m.group(2)) for m in pat.finditer(open(path).read())]

def _incbins(path):
    return re.findall(r'^\s*\.incbin\s+"([^"]+)"', open(path).read(), re.M)
def _anim_sets(path):

    blob, offs = bytearray(), {}
    for line in open(path):
        if 'array_label' in line:
            offs[int(re.search(r'array_label\s+\w+\s*,\s*(\d+)', line).group(1))] = len(blob)
        elif '.byte' in line:
            blob += bytes(int(v, 16) for v in re.findall(r'\$([0-9a-f]{2})', line))
    return bytes(blob) + bytes(256), [offs[k] for k in range(len(offs))]
def _asset(path):
    root, ext = os.path.splitext(path)
    en = root + '.en' + ext
    return en if os.path.exists(en) else path
class MapProp:
    def __init__(self, b):
        self.raw = b
        self.name = b[0]
        self.flags = b[1]
        self.bg3_fg = bool(b[2] & 0x80)
        self.battle_bg = b[2] & 0x7f
        self.tile_prop = b[4]
        x = int.from_bytes(b[7:13], 'little')
        self.tilesets = [x & 127, (x >> 7) & 127, (x >> 14) & 127, (x >> 21) & 127]
        self.bg3_gfx = (x >> 28) & 63
        self.formation = [(x >> 34) & 127, (x >> 41) & 127]
        y = int.from_bytes(b[13:17], 'little')
        self.tilemap = [y & 0x3ff, (y >> 10) & 0x3ff, (y >> 20) & 0x3ff]
        self.overlay = b[17]
        self.shift = [(b[18], b[19]), (b[20], b[21])]
        self.parallax = b[22]
        s = b[23] | (b[24] << 8)
        self.size = [(16 << ((s >> 6) & 3), 16 << ((s >> 4) & 3)),
                     (16 << ((s >> 2) & 3), 16 << (s & 3)),
                     (16 << ((s >> 14) & 3), 16 << ((s >> 12) & 3))]
        self.pal = b[25]
        self.pal_anim = b[26]
        self.anim_bg3 = b[27] >> 5
        self.anim_bg12 = b[27] & 31
        self.song = b[28]
        self.width, self.height = b[30], b[31]
        self.color_math = b[32]
class FF6Data:
    def __init__(self, disasm):
        self.d = disasm
        a = lambda *p: os.path.join(disasm, *p)
        mp = open(a('assets/data/field/map_prop.bin'), 'rb').read()
        self.props = [MapProp(mp[i:i + 33]) for i in range(0, len(mp) - 32, 33)]
        self.tilesets = _asm_list(a('src/field/map_tileset.asm'), 'inc_map_tileset')
        self.subtilemaps = _asm_list(a('src/field/sub_tilemap.asm'), 'inc_sub_tilemap')
        self.gfx_bg3 = _asm_list(a('src/gfx/map_gfx_bg3.asm'), 'inc_map_gfx_bg3')
        self.tile_props = _asm_list(a('src/field/map_tile_prop.asm'), 'inc_map_tile_prop')
        self.anim_bg3_names = _asm_list(a('src/gfx/map_gfx_bg3.asm'), 'inc_map_anim_gfx_bg3')
        self.anim_gfx = open(a('assets/gfx/map_anim.4bpp'), 'rb').read()
        self.bg12_anim, self.bg12_anim_offs = _anim_sets(a('src/field/map_bg_anim_prop.asm'))
        self.bg3_anim, self.bg3_anim_offs = _anim_sets(a('src/field/map_bg3_anim_prop.asm'))
        src = open(a('src/field/scroll.asm')).read().split('MapColorMath:')[1].split('end_fixed_block')[0]
        cm = [int(v, 16) for line in src.splitlines() if '.byte' in line
              for v in re.findall(r'\$([0-9a-f]{2})', line)]
        self.color_math = [tuple(cm[i:i + 3]) for i in range(0, len(cm) - 2, 3)]
        px = open(a('assets/data/field/map_parallax.bin'), 'rb').read()
        self.parallax = [tuple(b - 256 if i < 4 and b > 127 else b for i, b in enumerate(px[j:j + 8]))
                         for j in range(0, len(px), 8)]
        self.pals = _incbins(a('src/gfx/map_pal.asm'))
        self.gfx_names, self.gfx_off, blob = [], [], bytearray()
        for gid, name in _asm_list(a('src/gfx/map_gfx.asm'), 'inc_map_gfx'):
            self.gfx_names.append(name)
            self.gfx_off.append(len(blob))
            blob += open(_asset(a('assets/gfx/map_gfx', name + '.4bpp')), 'rb').read()
        self.gfx_blob = bytes(blob) + bytes(0x2000)
    def find_maps(self, subtilemap_name):
        idx = [i for i, (_, n) in enumerate(self.subtilemaps) if n == subtilemap_name][0]
        return [m for m, p in enumerate(self.props) if idx in p.tilemap]
    def load(self, map_id):
        return FieldMap(self, map_id)

BG3_FOR_BG2 = {0x15f}
class FieldMap:
    def __init__(self, data, map_id):
        a = lambda *p: os.path.join(data.d, *p)
        self.id = map_id
        self.data = data
        p = self.prop = data.props[map_id]

        vram = bytearray(0x8000)
        def tfr(gfx, word_addr, size):
            off = data.gfx_off[gfx]
            vram[word_addr * 2: word_addr * 2 + size] = data.gfx_blob[off: off + size]
        ts = p.tilesets
        tfr(ts[0], 0x0000, 0x2000)
        tfr(ts[1], 0x1000, 0x2000)
        tfr(ts[2], 0x1800, 0x2000)
        if ts[3] != ts[2]:
            tfr(ts[3], 0x2000, 0x2000)
        self.anim12 = []
        base = data.bg12_anim_offs[p.anim_bg12]
        for i in range(16):
            e = data.bg12_anim[base + i * 10: base + i * 10 + 10]
            frames = [int.from_bytes(e[2 + j * 2:4 + j * 2], 'little') for j in range(4)]
            self.anim12.append((int.from_bytes(e[0:2], 'little'), frames))
            vram[0x5000 + i * 0x80: 0x5080 + i * 0x80] = data.anim_gfx[frames[0]:frames[0] + 0x80]
        self.anim_gfx = data.anim_gfx
        self.cmath = data.color_math[p.color_math]
        self.scroll_mode = data.parallax[p.parallax]
        self.gfx_names = [data.gfx_names[t] for t in ts]
        self.tiles4 = [decode_4bpp_tile(vram[i * 32:i * 32 + 32]) for i in range(0x3000 // 16)]
        bg3 = open(a('assets/gfx/map_gfx_bg3', data.gfx_bg3[p.bg3_gfx][1] + '.2bpp'), 'rb').read()
        self.bg3_formation = bg3[:0x40]
        bg3 = bytearray(bg3)
        self.anim3 = None
        if p.anim_bg3:
            base = data.bg3_anim_offs[p.anim_bg3 - 1]
            e = data.bg3_anim[base: base + 20]
            w = [int.from_bytes(e[i:i + 2], 'little') for i in range(0, 20, 2)]
            gfx = open(a('assets/gfx/map_anim_gfx_bg3', data.anim_bg3_names[p.anim_bg3 - 1][1] + '.2bpp'), 'rb').read()
            self.anim3 = dict(speed=w[0], size=w[1], frames=w[2:], gfx=gfx)
            bg3[0x40:0x40 + w[1]] = gfx[w[2]:w[2] + w[1]]
        self.tiles2 = [decode_2bpp_tile(bg3[0x40 + i * 16: 0x50 + i * 16]) for i in range(256)]
        pal = open(a(data.pals[p.pal]), 'rb').read()
        self.colors = [int.from_bytes(pal[i:i + 2], 'little') for i in range(0, 256, 2)]
        self.colors[0] = 0
        self.formation = []
        for f in p.formation:
            name = data.tilesets[f][1]
            raw = open(_asset(a('assets/data/field/map_tileset', name + '.bin')), 'rb').read()
            self.formation.append([[raw[q * 256 + t] | (raw[0x400 + q * 256 + t] << 8) for q in range(4)]
                                   for t in range(256)])
        self.tile_prop = open(a('assets/data/field/map_tile_prop', data.tile_props[p.tile_prop][1] + '.bin'), 'rb').read()
        self.layers = []
        self.layer_names = []
        for bg in range(3):
            tm = p.tilemap[bg]
            name = data.subtilemaps[tm][1] if tm < len(data.subtilemaps) else None
            self.layer_names.append(name)
            if not tm and bg < 2:
                w, h = p.size[bg]
                self.layers.append((w, h, [[0] * w for _ in range(h)])); continue
            if not tm or name is None or name == 'none':
                self.layers.append(None); continue
            raw = open(a('assets/data/field/sub_tilemap', name + '.bin'), 'rb').read()
            w, h = p.size[bg]
            if len(raw) < w * h:
                h = len(raw) // w
            self.layers.append((w, h, [list(raw[r * w:(r + 1) * w]) for r in range(h)]))
        self.bg3_for_bg2 = map_id in BG3_FOR_BG2
        if self.bg3_for_bg2:
            assert self.cmath == (0x86, 0x15, 0x02) and not self.anim3 and self.layers[0][:2] == self.layers[2][:2]
            self.layers[1], self.layers[2] = self.layers[2], None
    def cell(self, bg, t):
        if bg == 1 and self.bg3_for_bg2: bg = 2
        if bg < 2:
            return self.formation[bg][t]
        idx, flip = t & 0x3f, t & 0xc0
        hi = (flip | (0x20 if self.prop.bg3_fg else 0) | (self.bg3_formation[idx] & 0x1c)) << 8
        q = [hi | (idx * 4 + i) for i in range(4)]
        if flip & 0x40: q = [q[1], q[0], q[3], q[2]]
        if flip & 0x80: q = [q[2], q[3], q[0], q[1]]
        return q
    def tile_pixels(self, bg, word):
        if bg == 1 and self.bg3_for_bg2: bg = 2
        n, pal, hf, vf = word & 0x3ff, (word >> 10) & 7, word & 0x4000, word & 0x8000
        if bg < 2:
            px, base = self.tiles4[n % len(self.tiles4)], pal * 16
        else:
            px, base = self.tiles2[n & 0xff], pal * 4
        rows = [r[::-1] if hf else r for r in px]
        if vf: rows = rows[::-1]
        return [[base + c if c else 0 for c in r] for r in rows]
    def anim_group(self, bg, word):
        if bg == 1 and self.bg3_for_bg2: bg = 2
        n = word & 0x3ff
        if bg < 2:
            slot = (n - 640) // 4
            return ('bg12', slot) if 640 <= n and slot < 8 and slot < len(self.anim12) else None
        return ('bg3',) if self.anim3 and (n & 0xff) < self.anim3['size'] // 16 else None
    def anim_frames(self, group):
        return self.anim12[group[1]][1] if group[0] == 'bg12' else self.anim3['frames']
    def tile_pixels_frame(self, bg, word, frame):
        g = self.anim_group(bg, word)
        if g is None:
            return self.tile_pixels(bg, word)
        n = word & 0x3ff
        if g[0] == 'bg12':
            px = decode_4bpp_tile(self.anim_gfx[frame + (n - 640) % 4 * 32:][:32])
            base = ((word >> 10) & 7) * 16
        else:
            px = decode_2bpp_tile(self.anim3['gfx'][frame + (n & 0xff) * 16:][:16])
            base = ((word >> 10) & 7) * 4
        rows = [r[::-1] if word & 0x4000 else r for r in px]
        if word & 0x8000: rows = rows[::-1]
        return [[base + c if c else 0 for c in r] for r in rows]
    def bg3_math(self):
        designation, main, sub = self.cmath
        if not (main | 1) & 4:
            return None
        if not designation & 4:
            return 'opaque'
        return (bool(designation & 0x80), bool(designation & 0x40))
    def scrolls_with_bg1(self, bg):
        i = bg - 1
        auto = self.scroll_mode[i * 2:i * 2 + 2]
        mult = self.scroll_mode[4 + i * 2:6 + i * 2]
        return auto == (0, 0) and mult == (16, 16) and self.prop.shift[i] == (0, 0)
    def pal_anims(self):
        n = self.prop.pal_anim
        if not n:
            return []
        d = self.data.d
        prop = open(os.path.join(d, 'assets/data/field/map_pal_anim_prop.bin'), 'rb').read()
        rom = b''.join(open(os.path.join(d, 'assets/gfx/map_pal_anim', 'pal_%04x.pal' % i), 'rb').read()
                       for i in range(18))
        pulse = [0x70, 0x80, 0x90, 0xa0, 0xb0, 0xc0, 0xd0, 0xe0, 0xf0,
                 0xe0, 0xd0, 0xc0, 0xb0, 0xa0, 0x90, 0x80, 0x70, 0x60]
        out = []
        for e in range(2):
            b = prop[(n - 1) * 12 + e * 6:(n - 1) * 12 + e * 6 + 6]
            kind, count = b[0] >> 4, b[0] & 15
            if b[0] & 0x80 or kind == 0 or not count:
                continue
            first, ncol = b[2] // 2, (b[3] + 2) // 2
            colors = list(range(first, first + ncol))
            orig = [self.colors[c] for c in colors]
            if kind == 1:
                steps = [[orig[(j + k) % ncol] for j in range(ncol)] for k in range(ncol)]
                out.append((colors, b[1] * count, steps))
            elif kind == 2:
                off = b[4] | b[5] << 8
                steps = [[int.from_bytes(rom[off + k * 32 + j * 2:off + k * 32 + j * 2 + 2], 'little')
                          for j in range(ncol)] for k in range(count)]
                out.append((colors, b[1], steps))
            else:
                sc = lambda c, m: (((c & 31) * m >> 8) | (((c >> 5 & 31) * m >> 8) << 5) | (((c >> 10 & 31) * m >> 8) << 10))
                steps = [[sc(c, pulse[k]) for c in orig] for k in range(count)]
                out.append((colors, b[1], steps))
        kept = []
        for colors, frames, steps in out:
            live = [j for j, c in enumerate(colors) if any(st[j] != self.colors[c] for st in steps)]
            if live:
                kept.append(([colors[j] for j in live], frames, [[st[j] for j in live] for st in steps]))
        return kept
    def rgb(self, i):
        return bgr555_to_rgb(self.colors[i])
if __name__ == '__main__':
    import argparse
    ap = argparse.ArgumentParser(description='Inspect FF6 field maps')
    ap.add_argument('disasm')
    ap.add_argument('--find', help='list maps that use this sub-tilemap name')
    ap.add_argument('--map', type=lambda s: int(s, 0))
    args = ap.parse_args()
    d = FF6Data(args.disasm)
    if args.find:
        print(d.find_maps(args.find))
    if args.map is not None:
        m = d.load(args.map)
        p = m.prop
        print('map', hex(m.id), 'size', p.width, p.height, 'pal', d.pals[p.pal], 'song', p.song)
        print(' gfx', m.gfx_names, 'bg3', d.gfx_bg3[p.bg3_gfx][1])
        print(' formation', [d.tilesets[f][1] for f in p.formation])
        print(' layers', m.layer_names, p.size, 'parallax', p.parallax, 'cmath', hex(p.color_math))
