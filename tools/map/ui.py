import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, re, sys
from collections import Counter
sys.path.insert(0, os.path.dirname(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'gfx'))
from snesgfx import decode_4bpp_tile, pack_md_tile, bgr555_to_rgb, rgb_to_md
from convert import cdist
UI_TEXT, UI_SHADOW, UI_EXTRA, UI_GREY, UI_BLUE = 2, 1, 8, 9, 10
def window_colors(disasm):
    p = open(os.path.join(disasm, 'assets/gfx/window/window_0000.pal'), 'rb').read()
    import colorconv as cc
    return [cc.md_word(cc.nearest(bgr555_to_rgb(p[i] | p[i + 1] << 8))) for i in range(0, 16, 2)]
def frame_counts(disasm):
    g = open(os.path.join(disasm, 'assets/gfx/window/window_0000.4bpp'), 'rb').read()
    c = Counter()
    for i in range(16 * 32, len(g), 32):
        for r in decode_4bpp_tile(g[i:i + 32]):
            c.update(r)
    return c
def ui_colors(disasm):
    w = window_colors(disasm)
    from npcspr import Sprites
    terra = Sprites(disasm).pal(2)
    base = [terra[UI_SHADOW], terra[UI_TEXT], w[3], w[7]]
    cnt = frame_counts(disasm)
    err = lambda pool: sum(n * min(cdist(w[v], q) for q in pool) for v, n in cnt.items() if v)
    extra = min((w[v] for v in range(1, 8) if w[v] not in base), key=lambda c: err(base + [c]))
    return {UI_EXTRA: extra, UI_GREY: w[3], UI_BLUE: w[7]}
def main(disasm, out):
    sys.path.insert(0, os.path.dirname(__file__))
    from npcspr import Sprites
    terra = Sprites(disasm).pal(2)
    pal3 = {UI_SHADOW: terra[UI_SHADOW], UI_TEXT: terra[UI_TEXT], **ui_colors(disasm)}
    w = window_colors(disasm)
    remap = [0] + [min(pal3, key=lambda j: cdist(w[i], pal3[j])) for i in range(1, 8)]
    remap = [UI_TEXT if v == UI_EXTRA else v for v in remap]
    g = open(os.path.join(disasm, 'assets/gfx/window/window_0000.4bpp'), 'rb').read()
    tiles = b''.join(pack_md_tile([[remap[v] for v in r] for r in decode_4bpp_tile(g[i:i + 32])])
                     for i in range(0, len(g), 32))
    font = open(os.path.join(disasm, 'assets/gfx/large_font.en.1bpp'), 'rb').read()
    font = bytearray(font)
    g0 = 0x48 * 22
    font[g0:g0 + 22] = bytes(6) + font[g0:g0 + 16]
    for k, row in ((0x3E, 4), (0x3F, 5)):
        g0 = k * 22
        assert any(font[g0 + 16:g0 + 18]) and not any(font[g0 + 18:g0 + 22])
        font[g0:g0 + 22] = font[g0:g0 + 2 * row] + font[g0 + 2 * row + 2:g0 + 22] + bytes(2)
    font = bytes(font)
    src = open(os.path.join(disasm, 'src/gfx/font_gfx.asm')).read()
    blk = src.split('FontWidth:')[1].split('.if LANG_EN')[1].split('.else')[0]
    widths = [int(x) for line in re.findall(r'\.byte\s+(.*)', blk) for x in line.split(',')]
    rows = lambda vals, per, fmt: ',\n    '.join(', '.join(fmt % v for v in vals[i:i + per]) for i in range(0, len(vals), per))
    words = [int.from_bytes(tiles[i:i + 4], 'big') for i in range(0, len(tiles), 4)]
    small = small_font(disasm)
    fill = remap[7]
    white_idx, white = [], []
    for k in range(len(small) // 16):
        g = small[k * 16:k * 16 + 16]
        if not any(g): white_idx.append(0xFF); continue
        white_idx.append(len(white) // 8)
        for r in range(8):
            lo, hi, w = g[r * 2], g[r * 2 + 1], 0
            for x in range(8):
                l, h = lo >> (7 - x) & 1, hi >> (7 - x) & 1
                w = w << 4 | (UI_TEXT if l and h else UI_SHADOW if l else UI_GREY if h else fill)
            white.append(w)
    assert len(white) // 8 < 0xFF
    timer = []
    for k in list(range(0x34, 0x3e)) + [0x41]:
        g = small[k * 16:k * 16 + 16]
        for r in range(8):
            lo, hi, w = g[r * 2], g[r * 2 + 1], 0
            for x in range(8):
                l, h = lo >> (7 - x) & 1, hi >> (7 - x) & 1
                w = w << 4 | (UI_TEXT if l and h else UI_SHADOW if l else UI_GREY if h else 0)
            timer.append(w)
    open(os.path.join(out, 'ui_gfx.c'), 'w').write(
        '\n#include "ui_gfx.h"\n'
        'const u32 ui_win_tiles[%d] = {\n    %s\n};\n' % (len(words), rows(words, 8, '0x%08X')) +
        'const u8 ui_font[%d] = {\n    %s\n};\n' % (len(font), rows(font, 22, '0x%02X')) +
        'const u8 ui_font_width[256] = {\n    %s\n};\n' % rows(widths, 16, '%d') +
        'const u8 ui_small_font[%d] = {\n    %s\n};\n' % (len(small), rows(small, 16, '0x%02X')) +
        'const u8 ui_small_white_idx[%d] = {\n    %s\n};\n' % (len(white_idx), rows(white_idx, 16, '0x%02X')) +
        'const u32 ui_small_white[%d] = {\n    %s\n};\n' % (len(white), rows(white, 8, '0x%08X')) +
        'const u32 ui_timer_tiles[%d] = {\n    %s\n};\n' % (len(timer), rows(timer, 8, '0x%08X')) +
        'const u8 sys_font_map[96] = {\n    %s\n};\n'
        'const TileSet font_default = { COMPRESSION_NONE, 0, 0 };\n' % rows(sys_font_map(disasm), 16, '0x%02X'))
    open(os.path.join(out, 'ui_gfx.h'), 'w').write(
        '#pragma once\n#include <genesis.h>\n'
        ''
        ''
        '\n'
        '#define UI_WIN_NTILES %d\n#define UI_TEXT %d\n#define UI_SHADOW %d\n#define UI_FILL %d\n'
        '#define UI_EXTRA %d\n#define UI_GREY %d\n#define UI_BLUE %d\n'
        '#define UI_COL_BLACK 0x%03X\n#define UI_COL_WHITE 0x%03X\n#define UI_COL_EXTRA 0x%03X\n'
        '#define UI_COL_GREY 0x%03X\n#define UI_COL_BLUE 0x%03X\n'
        'extern const u32 ui_win_tiles[];\nextern const u8 ui_font[];\nextern const u8 ui_font_width[256];\n'
        ''
        '\nextern const u8 ui_small_font[];\n'
        ''
        '\n'
        '#define UI_SMALL_GLYPHS %d\nextern const u8 ui_small_white_idx[];\nextern const u32 ui_small_white[];\n'
        '\n'
        'extern const u32 ui_timer_tiles[];\n' % (
            len(tiles) // 32, UI_TEXT, UI_SHADOW, remap[7], UI_EXTRA, UI_GREY, UI_BLUE,
            terra[UI_SHADOW], terra[UI_TEXT], pal3[UI_EXTRA], pal3[UI_GREY], pal3[UI_BLUE], len(white_idx)))
    vprint('ui: %d window tiles (colour map %s), %d glyphs' % (len(tiles) // 32, remap, len(font) // 22))
def _disc(letter):
    rows = [' ##### ', '#######', '#######', '#######', '#######', '#######', ' ##### ']
    for j, ln in enumerate(letter):
        r = list(rows[j + 1])
        for i, c in enumerate(ln):
            if c == '#': r[2 + i] = '.'
        rows[j + 1] = ''.join(r)
    return rows
SPECIAL_ICON = 0xcb
EXTRA_SMALL = [
    (0xc0, _disc(['.#.', '#.#', '###', '#.#', '#.#'])),
    (0xc1, _disc(['##.', '#.#', '##.', '#.#', '##.'])),
    (0xc2, _disc(['.##', '#..', '#..', '#..', '.##'])),
    (0xc3, _disc(['#.#', '#.#', '.#.', '#.#', '#.#'])),
    (0xc4, _disc(['#.#', '#.#', '.#.', '.#.', '.#.'])),
    (0xc5, _disc(['###', '..#', '.#.', '#..', '###'])),
    (0xc6, ['  ###  ', '  #.#  ', '###.###', '#.....#', '###.###', '  #.#  ', '  ###  ']),
    (0xc7, ['    #', '   ##', '  ###', ' ####', '  ###', '   ##', '    #']),
    (0xc8, [' #', ' ##', ' ###', ' ####', ' ###', ' ##', ' #']),
    (0xc9, ['', '', '   #', '  ###', ' #####', '#######']),
    (0xca, ['', '', '#######', ' #####', '  ###', '   #']),
    (0xbd, ['  #', ' ####', '# #', ' ###', '  # #', '####', '  #']),
    (0xbe, ['', '#', '##', '###', '##', '#']),
    (0xbf, ['', '   #', '  ##', ' ###', '  ##', '   #']),
]
SYS_EXTRA = {'{': 0xc0, '|': 0xc1, '}': 0xc2, '[': 0xc7, ']': 0xc8, '^': 0xc9, '`': 0xca, '>': 0xbe, '<': 0xbf, '$': 0xbd}
def _glyph2bpp(rows):
    out = b''
    for r in (rows + [''] * 8)[:8]:
        lo = hi = 0
        for x, c in enumerate(r[:8]):
            if c == '#': lo |= 0x80 >> x; hi |= 0x80 >> x
            elif c == '.': lo |= 0x80 >> x
        out += bytes((lo, hi))
    return out

def small_font(disasm):
    small = bytearray(open(os.path.join(disasm, 'assets/gfx/small_font.en.2bpp'), 'rb').read()[0x80 * 16:0x100 * 16])
    top = max(max(c for c, _ in EXTRA_SMALL), SPECIAL_ICON) - 0x20 + 1
    small += bytes(16 * (top - len(small) // 16))
    for c, rows in EXTRA_SMALL: small[(c - 0x20) * 16:(c - 0x1f) * 16] = _glyph2bpp(rows)
    small[(SPECIAL_ICON - 0x20) * 16:(SPECIAL_ICON - 0x1f) * 16] = small[(0x7f - 0x20) * 16:(0x80 - 0x20) * 16]
    return bytes(small)

def sys_font_map(disasm):
    from dialog import Dialog
    ch = Dialog(disasm).chars
    return [SYS_EXTRA[c] - 0x20 if c in SYS_EXTRA else ch[c] - 0x20 if c in ch and c != ' ' else 0xFF
            for c in map(chr, range(32, 128))]
if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
