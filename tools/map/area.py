import os, re, sys
sys.path.insert(0, os.path.dirname(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'gfx'))
from ff6map import FF6Data
from entrances import entrances, reachable
from convert import convert
from npcs import parse as parse_npcs
from npcspr import Sprites, map_palette, sheet_tiles, npc_frames, ANIM_TYPE
from sprites import WALK_FRAMES
from dialog import Dialog
from events import Rom, npc_events
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from lz4w import pack
TILE_BLOCK = 192
PARENT, WORLD = 0xFFFF, 0xFFFE

DEMO_SWITCHES = {0x300, 0x332, 0x333, 0x390}
SPRITE_ORDER = {'NORMAL': 0, 'HIGH': 1, 'LOW': 2}
LAYER_PRIORITY = {'DEFAULT': 0, 'TOP_SPRITE_ONLY': 1, 'FOREGROUND': 2, 'BACKGROUND': 3}

def treasures(disasm, mid):
    d = os.path.join(disasm, 'assets/data/field')
    b = open(os.path.join(d, 'treasure_prop.bin'), 'rb').read()
    ptr = [int(v) for v in re.findall(r'^_\d+ = (\d+)', open(os.path.join(d, 'treasure_prop.ptr')).read(), re.M)]
    ptr.append(len(b))
    return [tuple(b[o:o + 5]) for o in range(ptr[mid], ptr[mid + 1], 5)]

def demo_npcs(allnpcs, mid):
    return [n for n in allnpcs.get(mid, []) if n['switch'] in DEMO_SWITCHES and not n['special']
            and n['gfx'] != 'nothing']
def signature(p):
    return (tuple(p.tilesets), p.bg3_gfx, tuple(p.formation), tuple(p.tilemap), p.pal, p.anim_bg12,
            p.anim_bg3, p.tile_prop, p.bg3_fg, p.color_math, p.parallax, tuple(p.shift), p.pal_anim)
def arr(ctype, ident, vals, per=16, fmt='0x%04X', static=True):
    lines = [', '.join(fmt % v for v in vals[i:i + per]) for i in range(0, len(vals), per)]

    return '%sconst %s %s[%d] __attribute__((aligned(2))) = {\n    %s\n};\n' % (
        'static ' if static else '', ctype, ident, len(vals), ',\n    '.join(lines))
HEADER = '''#pragma once
#include <genesis.h>
typedef struct { u16 first, ntiles, speed; u8 nsteps; u8 seq[8]; const u32 *frames; } MapAnim;
typedef struct { u16 slot, frames, nsteps; const u16 *colors; } PalAnim;
typedef struct {
    u16 ntiles, npals;
    const u8 *const *tiles;
    const u16 *pal;
    const u16 *fmt1, *fmt2;
    const u8 *map1, *map2;
    u16 w1, h1, w2, h2;
    const u8 *tileprop;
    const u8 *bg1_orig;
    u16 nanim;
    const MapAnim *anim;
    u16 npalanim;
    const PalAnim *palanim;
    const u8 *hi1, *hi2;
} MapData;
#define AREA_PARENT 0xFFFF
#define AREA_WORLD 0xFFFE
#define ENT_SET_PARENT 0x01
#define ENT_LOWER 0x02
#define ENT_TITLE 0x04
#define ENT_FACING(f) (((f) >> 4) & 3)
typedef struct { u8 x, y, w, h; u16 dest; u8 dx, dy, flags; } MapEntrance;
#define NPC_LAYER(f) ((f) & 3)
#define NPC_NO_REACT 0x04
#define NPC_RANDOM 0x08
#define NPC_ANIM 0x10
#define NPC_ANIM_TYPE(f) (((f) >> 5) & 3)
#define NPC_NO_DLG 0xFFFF
typedef struct { u8 x, y, dir, flags, order; u16 sheet; u32 event; } MapNPC;
typedef struct { u8 x, y; u16 bit, dlg, gil; u8 item; } MapTreasure;
typedef struct {
    const MapData *data;
    u16 id;
    u8 width, height;
    u8 bg2_mult_x, bg2_mult_y;
    s8 bg2_shift_x, bg2_shift_y;
    u16 nent;
    const MapEntrance *ent;
    const u16 *spr_pal;
    u16 nnpc;
    const MapNPC *npc;
    u16 ntreasure;
    const MapTreasure *treasure;
    u16 title;
} AreaMap;
'''
def main(disasm, start, out, name):
    d = FF6Data(disasm)
    maps = sorted(reachable(disasm, start, 99))
    index = {m: i for i, m in enumerate(maps)}
    ents = entrances(disasm)
    datasets, map_ds = {}, {}
    for mid in maps:
        sig = signature(d.props[mid])
        if sig not in datasets:
            datasets[sig] = (len(datasets), mid)
        map_ds[mid] = datasets[sig][0]
    c = ['/* %s */'
         % ', '.join('0x%x' % m for m in maps), '#include "%s_area.h"' % name, '']
    ds_names = []
    total = 0
    packed, maxcells = [0, 0], 0
    for sig, (i, mid) in sorted(datasets.items(), key=lambda kv: kv[1][0]):
        m = d.load(mid)
        res = convert(m, 3)
        n = '%s_d%d' % (name, i)
        ds_names.append(n)
        tiles = b''.join(res['tiles'])
        total += len(tiles)
        print('data %d (maps %s): %d tiles, %d colors, %d tiles approximated, %d animations, %d animated colors' % (
            i, ', '.join('0x%x' % k for k, v in map_ds.items() if v == i), len(res['tiles']), res['ncolors'],
            res['merged'], len(res['anim']), len(res['pal_anim'])))
        blocks = [pack(tiles[j:j + TILE_BLOCK * 32]) for j in range(0, len(tiles), TILE_BLOCK * 32)]
        for k, b in enumerate(blocks):
            c.append(arr('u8', '%s_tb%d' % (n, k), list(b), 32, '0x%02X'))
        c.append('static const u8 *const %s_tiles[%d] = { %s };\n' % (
            n, len(blocks), ', '.join('%s_tb%d' % (n, k) for k in range(len(blocks)))))
        packed[0] += len(tiles); packed[1] += sum(map(len, blocks))
        c.append(arr('u16', n + '_pal', res['cram']))
        for bg in (0, 1):
            rows = res['maps'][bg]
            c.append(arr('u16', '%s_fmt%d' % (n, bg + 1), [w for q in res['fmts'][bg] for w in q]))
            ids = [t for r in rows for t in r]
            if max(ids) >= 512:
                raise SystemExit('map 0x%x layer %d uses metatile id %d; layer maps hold ids < 512'
                                 % (mid, bg + 1, max(ids)))
            maxcells = max(maxcells, len(ids))
            hi = bytearray(len(ids) // 8)
            for k, t in enumerate(ids):
                if t >> 8:
                    hi[k >> 3] |= 1 << (k & 7)
            lo_pk, hi_pk = pack(bytes(t & 0xff for t in ids)), pack(bytes(hi))
            packed[0] += 2 * len(ids); packed[1] += len(lo_pk) + len(hi_pk)
            c.append(arr('u8', '%s_map%d' % (n, bg + 1), list(lo_pk), 32, '0x%02X'))
            c.append(arr('u8', '%s_hi%d' % (n, bg + 1), list(hi_pk), 32, '0x%02X'))
        c.append(arr('u8', n + '_tileprop', list(m.tile_prop), 32, '0x%02X'))
        c.append(arr('u8', n + '_bg1_orig', res['orig1'] or [0], 32, '0x%02X'))
        data, tbl = [], []
        for a in res['anim']:
            off = len(data)
            for f in a['frames']:
                data += [int.from_bytes(f[j:j + 4], 'big') for j in range(0, len(f), 4)]
            seq = a['seq'] + [0] * (8 - len(a['seq']))
            tbl.append('    { %d, %d, 0x%04X, %d, { %s }, %s_anim_data + %d },' % (
                a['first'], a['n'], a['speed'], len(a['seq']), ', '.join(map(str, seq)), n, off))
        total += 4 * len(data)
        if data:
            c.append(arr('u32', n + '_anim_data', data, 8, '0x%08X'))
        c.append('static const MapAnim %s_anim[%d] = {\n%s\n};\n' % (n, max(1, len(tbl)), '\n'.join(tbl) or '    { 0 }'))
        pa = []
        for j, (slot, frames, cols) in enumerate(res['pal_anim']):
            c.append(arr('u16', '%s_pa%d' % (n, j), cols))
            pa.append('    { %d, %d, %d, %s_pa%d },' % (slot, frames, len(cols), n, j))
        c.append('static const PalAnim %s_palanim[%d] = {\n%s\n};\n' % (n, max(1, len(pa)), '\n'.join(pa) or '    { 0 }'))
        (w1, h1), (w2, h2) = (len(res['maps'][0][0]), len(res['maps'][0])), (len(res['maps'][1][0]), len(res['maps'][1]))
        c.append('static const MapData %s = {\n    %d, %d, %s_tiles, %s_pal, %s_fmt1, %s_fmt2, %s_map1, %s_map2,\n'
                 '    %d, %d, %d, %d, %s_tileprop, %s_bg1_orig, %d, %s_anim, %d, %s_palanim, %s_hi1, %s_hi2\n};\n' % (
                     n, len(res['tiles']), len(res['cram']) // 16, n, n, n, n, n, n, w1, h1, w2, h2, n, n,
                     len(tbl), n, len(pa), n, n, n))
    spr, allnpcs, dlg = Sprites(disasm), parse_npcs(disasm), Dialog(disasm)
    rom = Rom(os.path.join(disasm, '..', '..', 'Final Fantasy III (USA).sfc'))
    sheets, pals, texts = {}, {}, {}
    rows = []
    for mid in maps:
        p = d.props[mid]
        el = []
        for e in ents.get(mid, []):
            dest = PARENT if e['map'] == 0x1ff else index.get(e['map'], WORLD)
            flags = (1 if e['parent'] else 0) | (2 if e['lower'] else 0) | (4 if e['name'] else 0) | (e['facing'] << 4)
            el.append('{ %d, %d, %d, %d, 0x%04X, %d, %d, 0x%02X }' % (e['x'], e['y'], e['w'], e['h'], dest,
                                                                  e['dx'], e['dy'], flags))
        en = '%s_ent_%03x' % (name, mid)
        c.append('static const MapEntrance %s[%d] = {\n    %s\n};\n' % (en, max(1, len(el)), ',\n    '.join(el) or '{ 0 }'))
        npcs = demo_npcs(allnpcs, mid)
        cram, perr = map_palette(spr, npcs)
        pn = pals.setdefault(tuple(cram), '%s_sprpal%d' % (name, len(pals)))
        nl = []
        for n in npcs:
            tiles = sheet_tiles(spr, n['gfx'], n['pal'], cram, npc_frames(n))
            sid = sheets.setdefault(tiles, len(sheets))
            flags = LAYER_PRIORITY[n['layer_priority']] | (0 if n['react'] else 4) | (8 if n['movement'] == 'RANDOM' else 0)
            if n['anim_frame'] != 'DEFAULT':
                flags |= 0x10 | ANIM_TYPE[n['anim_type']] << 5
            ev = npc_events(rom, mid)[n['index']]
            nl.append('{ %d, %d, %d, 0x%02X, %d, %d, 0x%05X }' % (n['x'], n['y'], n['dir'], flags,
                                                               SPRITE_ORDER[n['sprite_priority']], sid, ev))
        tl = []
        for t in treasures(disasm, mid):
            text = dlg.treasure(t[3], t[4])
            if text is None:
                continue
            tid = texts.setdefault(text, len(texts))
            gil = t[4] * 100 if t[3] & 0x80 else 0
            item = t[4] if t[3] & 0xc0 == 0x40 else 0xff
            tl.append('{ %d, %d, %d, %d, %d, 0x%02X }' % (t[0], t[1], (t[2] | t[3] << 8) & 0x1ff, tid, gil, item))
        tn = '%s_treasure_%03x' % (name, mid)
        c.append('static const MapTreasure %s[%d] = {\n    %s\n};\n' % (tn, max(1, len(tl)), ',\n    '.join(tl) or '{ 0 }'))
        nn = '%s_npc_%03x' % (name, mid)
        c.append('static const MapNPC %s[%d] = {\n    %s\n};\n' % (nn, max(1, len(nl)), ',\n    '.join(nl) or '{ 0 }'))
        if npcs:
            print('map 0x%x: %d NPCs, sprite palette error %.2f' % (mid, len(npcs), perr))
        mode = d.parallax[p.parallax]
        shift = [v - 256 if v > 127 else v for v in p.shift[0]]
        title = dlg.map_title(p.name)
        title = texts.setdefault(title, len(texts)) if title else 0xFFFF
        rows.append('    { &%s, 0x%03X, %d, %d, %d, %d, %d, %d, %d, %s, %s, %d, %s, %d, %s, 0x%04X },' % (
            ds_names[map_ds[mid]], mid, p.width, p.height, mode[4], mode[5], shift[0], shift[1], len(el), en,
            pn, len(nl), nn, len(tl), tn, title))
    for cram, pn in pals.items():
        c.append(arr('u16', pn, list(cram)))
    for tiles, sid in sorted(sheets.items(), key=lambda kv: kv[1]):
        c.append(arr('u32', '%s_sheet%d' % (name, sid), [int.from_bytes(tiles[j:j + 4], 'big') for j in range(0, len(tiles), 4)], 8, '0x%08X'))
    for text, tid in texts.items():
        c.append(arr('u8', '%s_text%d' % (name, tid), list(text), 32, '0x%02X'))
    c.append('const u8 *const %s_texts[%d] = { %s };\n' % (
        name, max(1, len(texts)), ', '.join('%s_text%d' % (name, i) for i in range(len(texts))) or '0'))
    c.append('const u32 *const %s_npc_sheets[%d] = { %s };\n' % (
        name, max(1, len(sheets)), ', '.join('%s_sheet%d' % (name, i) for i in range(len(sheets))) or '0'))
    c.append('const AreaMap %s_maps[%d] = {\n%s\n};\n' % (name, len(maps), '\n'.join(rows)))
    h = [HEADER, '#define %s_NMAPS %d' % (name.upper(), len(maps)),
         '#define %s_START %d    /* %x */' % (name.upper(), index[start], start),
         '#define NPC_SHEET_TILES %d' % (WALK_FRAMES * 6),
         '#define TILE_BLOCK %d' % TILE_BLOCK,
         '#define MAX_MAP_CELLS %d' % maxcells,
         'extern const AreaMap %s_maps[];' % name, 'extern const u32 *const %s_npc_sheets[];' % name,
         '',
         'extern const u8 *const %s_texts[];' % name]
    open(os.path.join(out, name + '_area.c'), 'w').write('\n'.join(c))
    open(os.path.join(out, name + '_area.h'), 'w').write('\n'.join(h) + '\n')
    print('%d maps, %d data sets, %d KB of tiles' % (len(maps), len(datasets), total // 1024))
    print('LZ4W: tiles and layer maps (as 16-bit) %d KB -> %d KB' % (packed[0] // 1024, packed[1] // 1024))
if __name__ == '__main__':
    a = sys.argv[1:]
    main(a[0], int(a[1], 0), a[2], a[3] if len(a) > 3 else 'area')
