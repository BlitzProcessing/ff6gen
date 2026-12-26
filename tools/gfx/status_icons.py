import os

ICONS = [
    ('petrify', 0, 0x40,
     ["...oo...", "..oWgo..", ".oWWggo.", "oWWWgggo", "oWWWgggo", ".oWWggo.", "..oWgo..", "...oo..."]),
    ('zombie', 0, 0x02, [".oooooo.", "oWWWWWWo", "oWoWWoWo", "oWWWWWWo", ".oWooWo.", ".oWWWWo.", "..oooo..", "........"]),
    ('stop', 2, 0x10, ["........", ".oooooo.", ".oWWWWo.", ".oWWWWo.", ".oWWWWo.", ".oWWWWo.", ".oooooo.", "........"]),
    ('sleep', 1, 0x80, ["ooooooo.", "oWWWWWo.", "ooooWoo.", "..oWo...", ".oWoooo.", "oWWWWWo.", "ooooooo.", "........"]),
    ('confuse', 1, 0x20, ["..oooo..", ".oWWWWo.", "oWWooWWo", ".oo.oWWo", "...oWWo.", "...oWWo.", "...oooo.", "...oWWo."]),
    ('berserk', 1, 0x10, [".oooo...", ".oWWo...", ".oWWo...", ".oWWo...", ".oooo...", ".oWWo...", ".oooo...", "........"]),
    ('mute', 1, 0x08, ["..oooo..", ".oWWWWo.", "oWWWWoWo", "oWWWoWWo", "oWWoWWWo", ".oWWWWo.", "..oWoo..", "..oo...."]),
    ('blind', 0, 0x01, ["..oooo..", "..oWWWo.", "...ooWWo", ".....oWo", ".....oWo", "...ooWWo", "..oWWWo.", "..oooo.."]),
    ('poison', 0, 0x04, [".oWWWWo.", "..oWWo..", "..oWWo..", ".oWggWo.", "oWgWggWo", "oWggggWo", ".oWWWWo.", "..oooo.."]),
    ('sap', 1, 0x40, ["........", "........", "oooooooo", "oWWWWWWo", "oWWWWWWo", "oooooooo", "........", "........"]),
    ('slow', 2, 0x04, ["..oooo..", ".oWWWWo.", "oWWoWWWo", "oWWoWWWo", "oWWoooWo", "oWWWWWWo", ".oWWWWo.", "..oooo.."]),
    ('imp', 0, 0x20,
     [".oo..oo.", "oWWooWWo", "oWoWWoWo", "oWWWWWWo", "oWooooWo", "oWWWWWWo", ".oooooo.", "........"]),
    ('vanish', 0, 0x10, ["........", ".oooooo.", ".oggggo.", ".oggggo.", ".oggggo.", "oooooooo", "oWWWWWWo", "oooooooo"]),
    ('float', 3, 0x80,
     ["...oo...", "..oWWo..", ".oWWWWo.", "oooWWooo", "..oWWo..", "..oooo..", "........", "oooooooo"]),
    ('haste', 2, 0x08, ["o...o...", "Wo..Wo..", "WWo.WWo.", "WWWoWWWo", "WWo.WWo.", "Wo..Wo..", "o...o...", "........"]),
    ('reraise', 3, 0x04, [".oggggo.", "..oooo..", "o.oWWo.o", "Wo.oo.oW", "WWoWWoWW", "oWWWWWWo", ".oWWWWo.", "oWWWWWWo"]),
    ('regen', 2, 0x02, ["..oooo..", "..oWWo..", "oooWWooo", "oWWWWWWo", "oWWWWWWo", "oooWWooo", "..oWWo..", "..oooo.."]),
    ('reflect', 2, 0x80,
     ["..o.....", ".oWooooo", "oWWWWWWo", ".oWooooo", "oooooWo.", "oWWWWWWo", "oooooWo.", ".....o.."]),
    ('shell', 2, 0x20, ["..oooo..", ".oWWWWo.", "oWooooWo", "oWo..oWo", "oWo..oWo", "oWooooWo", ".oWWWWo.", "..oooo.."]),
    ('safe', 2, 0x40, ["oooooooo", "oWWWWWWo", "oWWggWWo", "oWWggWWo", ".oWggWo.", ".oWWWWo.", "..oWWo..", "...oo..."]),
]
CODE = {'.': 0, 'o': 1, 'W': 2, 'g': 3}
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
PIX = {'.': 0, 'o': 1, 'W': 2, 'g': 9}
out = ['',
       '',
       '#define STATUS_ICONS %d' % len(ICONS), 'static const u32 status_icon_tile[STATUS_ICONS][8] __attribute__((aligned(2))) = {']
bits = []
for name, byte, bit, rows in ICONS:
    assert len(rows) == 8 and all(len(r) == 8 for r in rows), name
    words = []
    for r in rows:
        v = 0
        for ch in r: v = v << 4 | PIX[ch]
        words.append('0x%08x' % v)
    out.append('    { %s },   /* %s */' % (', '.join(words), name))
    bits.append('0x%02x' % (byte << 6 | (bit.bit_length() - 1)))
out += ['};', 'static const u8 status_icon_bit[STATUS_ICONS] = { %s };' % ', '.join(bits), '']
open(os.path.join(ROOT, 'gamerom', 'src', 'status_icons.h'), 'w', newline='\n').write('\n'.join(out))
fo = ['',
      '',
      '#define STATUS_ICONS_FONT %d' % len(ICONS), 'static const u8 status_icon_font[STATUS_ICONS_FONT][22] = {']
for name, byte, bit, rows in ICONS:
    b = [0, 0]
    for y, r in enumerate(rows):
        v = 0
        for x, ch in enumerate(r):
            if ch in 'Wg': v |= 0x8000 >> (4 + x)
        b += [v & 0xff, v >> 8]
    b += [0, 0, 0, 0]
    fo.append('    { %s },   /* %s */' % (', '.join('0x%02x' % x for x in b), name))
fo += ['};', '']
open(os.path.join(ROOT, 'gamerom', 'src', 'status_icons_font.h'), 'w', newline='\n').write('\n'.join(fo))
print('%d icons -> gamerom/src/status_icons.h, status_icons_font.h' % len(ICONS))
