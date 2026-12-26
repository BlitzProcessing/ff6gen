import os, re, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'gfx'))
from snesgfx import decode_4bpp_tile, pack_md_tile, bgr555_to_rgb, rgb_to_md
WALK_FRAMES = 9
def frame_offsets(disasm):
    src = open(os.path.join(disasm, 'src/field/sprite_data.asm')).read()
    blk = src.split('MapSpriteTileOffsets:')[1].split('MapSpriteGfxPtrsLo')[0]
    return [[int(v, 16) for v in re.findall(r'\$([0-9a-f]{4})', line)]
            for line in blk.splitlines() if '.word' in line]

def convert(disasm, sheet, pal):
    gfx = open(os.path.join(disasm, 'assets/gfx/map_sprite_gfx', sheet + '.4bpp'), 'rb').read()
    gfx += bytes(0x2000)
    tiles = b''
    for offs in frame_offsets(disasm)[:WALK_FRAMES]:
        for i in (0, 2, 1, 3, 4, 5):
            tiles += pack_md_tile(decode_4bpp_tile(gfx[offs[i]:offs[i] + 32]))
    p = open(os.path.join(disasm, 'assets/gfx/map_sprite_pal', pal + '.pal'), 'rb').read()
    from npcspr import sprite_pal
    cram = [0] + sprite_pal([bgr555_to_rgb(int.from_bytes(p[i:i + 2], 'little')) for i in range(0, 32, 2)])[1:]
    return tiles, cram
if __name__ == '__main__':
    disasm, out, name, sheet, pal = sys.argv[1:6]
    tiles, cram = convert(disasm, sheet, pal)
    words = [int.from_bytes(tiles[i:i + 4], 'big') for i in range(0, len(tiles), 4)]
    rows = lambda vals, per, fmt: ',\n    '.join(', '.join(fmt % v for v in vals[i:i + per]) for i in range(0, len(vals), per))
    open(os.path.join(out, name + '_spr.c'), 'w').write(
        '\n'
        '#include "%s_spr.h"\n'
        'const u32 %s_spr_tiles[%d] = {\n    %s\n};\n'
        'const u16 %s_spr_pal[16] = {\n    %s\n};\n' % (
            name, name, len(words), rows(words, 8, '0x%08X'), name, rows(cram, 16, '0x%04X')))
    open(os.path.join(out, name + '_spr.h'), 'w').write(
        '#pragma once\n#include <genesis.h>\n'
        '\n'
        '#define %s_SPR_NFRAMES %d\n'
        'extern const u32 %s_spr_tiles[];\nextern const u16 %s_spr_pal[16];\n' % (
            name.upper(), WALK_FRAMES, name, name))
    print('%s: %d frames, %d tiles' % (name, WALK_FRAMES, len(tiles) // 32))
