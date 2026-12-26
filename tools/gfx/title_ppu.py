import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
sys.path.insert(0, os.path.join(HERE, '..', 'map'))
MAP_GFX_SEALED_GATE_1 = 0x4b
TRANSFERS = [
    (0x7930, 0x0200, 0x1400, 0x1900),
    (0x7b30, 0x06b0, 0x0000, 0x2000),
    (0x81e0, 0x0200, 0x0080, 0x1100),
    (0x1bc0, 0x1800, 0x0000, 0x0000),
    (0x33c0, 0x4200, 0x0000, 0x4000),
    ('gate', 0x2000, 0x0000, 0x3000),
    (0x83e0, 0x0800, 0x0000, 0x2800),
    'fill',
    (0x8be0, 0x0200, 0x0777, 0x0500),
    (0x8de0, 0x1110, 0x0000, 0x6770),
    (0x9ef0, 0x0fb8, 0x0000, 0x7000),
]
def title_vram(disasm, settled=True):
    buf = open(os.path.join(disasm, 'assets/gfx/title_opening.en.4bpp'), 'rb').read()
    vram = bytearray(0x10000)
    def tfr(src, size, add, dst):
        for i in range(0, size, 2):
            w = (src[i] | src[i + 1] << 8) + add & 0xffff
            a = (dst * 2 + i) & 0xffff
            vram[a], vram[a + 1] = w & 0xff, w >> 8
    for t in TRANSFERS:
        if t == 'fill':
            for base in (0x0400, 0x0c00):
                tfr(bytes([0x77, 0x07]) * 0x400, 0x800, 0, base)
            continue
        off, size, add, dst = t
        if off == 'gate':
            import ff6map
            fd = ff6map.FF6Data(disasm)
            o = fd.gfx_off[MAP_GFX_SEALED_GATE_1]
            src = fd.gfx_blob[o:o + size]
        else:
            src = buf[off:off + size]
        tfr(src, size, add, dst)
    if settled:
        for row in range(31):
            tfr(buf[0x23c0 + row * 0x40:], 0x40, 0, row * 32)
    return bytes(vram)
def asm_tables(path, kind='.word'):
    tables, cur, skip = {}, None, []
    for line in open(path):
        s = line.split(';')[0].strip()
        if s.startswith('.if'):
            skip.append(s == '.if !LANG_EN'); continue
        if s == '.else' and skip:
            skip[-1] = not skip[-1]; continue
        if s == '.endif' and skip:
            skip.pop(); continue
        if any(skip): continue
        m = re.match(r'^(\w+):', line)
        if m:
            cur = tables.setdefault(m.group(1), [])
            continue
        if s.startswith('@') and ':' in s: s = s.split(':', 1)[1].strip()
        if cur is not None and s.startswith(kind):
            cur += [int(v[1:], 16) if v[0] == '$' else int(v) for v in re.findall(r'\$[0-9a-fA-F]+|\d+', s[len(kind):])]
        elif s and cur:
            cur = None
    return tables
def sine_tbl8(disasm):
    v = asm_tables(os.path.join(disasm, 'src/btlgfx/sine_tbl.asm'), '.byte')['SineTbl8'][:256]
    return [b - 256 if b > 127 else b for b in v]
WAVE_PHASE = 233

def title_ppu(disasm, phase=WAVE_PHASE):
    sys.path.insert(0, HERE)
    import snesppu
    cm = asm_tables(os.path.join(disasm, 'src/cutscene/cutscene_main.asm'))
    ti = asm_tables(os.path.join(disasm, 'src/cutscene/title.asm'))
    cmb = asm_tables(os.path.join(disasm, 'src/cutscene/cutscene_main.asm'), '.byte')

    cg = [0x7fff] * 256
    for pal, src in ((0, cm['FlamesPal']), (1, cm['_7e7ba3']), (2, ti['_7e56d9']), (3, ti['_7e56d9']),
                     (5, cm['_7e7be3']), (6, ti['_7e56d9']), (7, cm['TownPal1']),
                     (9, cm['_7e7b43']), (10, cm['_7e7b43'])):
        cg[pal * 16:pal * 16 + 16] = src[:16]
    p = snesppu.PPU(title_vram(disasm), cg)
    p.sc = [0x03, 0x11, 0x19, 0x19]
    p.nba = [0x3000, 0x2000, 0x2000, 0x2000]
    p.objsel, p.tm, p.ts, p.cgswsel, p.cgadsub = 0x63, 0x1f, 0x04, 0x02, 0x42
    for y in range(224):
        p.vofs[0][y] = 0x11f
    for y in range(63, 128):
        p.hofs[0][y] = 0x100
    q = 0x4000 // 0x3f
    for e2 in range(63):
        p.vofs[0][125 - e2] = (e2 - ((e2 * q) >> 8)) & 0xffff
    s = sine_tbl8(disasm)
    for k in range(48 if phase is not None else 0):
        p.hofs[1][64 + k] = (8 * s[(phase + 4 * k) & 255]) >> 8
        p.hofs[2][64 + k] = p.vofs[2][64 + k] = (10 * s[(phase + 0x10 + 4 * k) & 255]) >> 8
    oam = bytearray(544)
    for i in range(128): oam[i * 4 + 1] = 0xe0
    n = 0
    for name, ox, oy in (('TitleTextSprite1', 0x40, 0xa0), ('TitleTextSprite2', 0x90, 0xa0)):
        t = cmb[name]
        for k in range(t[0]):
            x, y, tile, attr = t[1 + k * 4:5 + k * 4]
            oam[n * 4:n * 4 + 4] = bytes(((x & 0x7f) + ox & 0xff, y + oy & 0xff, tile, attr))
            if x & 0x80: oam[512 + n // 4] |= 2 << (n % 4 * 2)
            n += 1
    p.oam = oam
    return p
def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    disasm = os.path.join(ROOT, 'disasm')
    vram = title_vram(disasm)
    open(os.path.join(out, 'title_vram.bin'), 'wb').write(vram)
    from PIL import Image
    im = Image.fromarray(title_ppu(disasm).render())
    im.save(os.path.join(out, 'title.png'))
    for ref in sys.argv[2:]:
        if ref.endswith('.png'):
            import numpy as np
            a = np.asarray(im, np.int32) >> 3
            b = np.asarray(Image.open(ref).convert('RGB'), np.int32) >> 3
            d = np.abs(a - b).max(-1)
            print('%s: %d of %d pixels differ (5-bit channels)' % (ref, (d > 0).sum(), d.size))
            continue
        ref = open(ref, 'rb').read()
        bad = [a for a in range(0, 0x10000, 2) if vram[a:a + 2] != ref[a:a + 2]]
        print('VRAM: %d of 32768 words differ' % len(bad))
        runs, start = [], None
        for i, a in enumerate(bad):
            if start is None: start = a
            if i + 1 == len(bad) or bad[i + 1] != a + 2:
                runs.append((start // 2, a // 2)); start = None
        for s, e in runs[:40]: print('  words $%04X-$%04X' % (s, e))
if __name__ == '__main__':
    main()
