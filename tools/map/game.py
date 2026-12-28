import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, re, sys
sys.path.insert(0, os.path.dirname(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from cdedupe import dedupe
import blockpack
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'gfx'))
from collections import Counter
import ff6map
from ff6map import FF6Data

LEFT_FIX = {244: [(0, -1, 31, 0xA0), (0, -1, 32, 0xB0), (0, -1, 33, 0xAB),
                  (1, -1, 30, 0x7A), (1, -1, 31, 0x6A), (1, -1, 32, 0x7A), (1, -1, 33, 0x6A),
                  (1, 0, 31, 0x67), (1, 0, 32, 0x77), (1, 0, 33, 0x67)]}
def _decode_once(f):
    seen = {}
    def g(b):
        b = bytes(b)
        if b not in seen: seen[b] = f(b)
        return seen[b]
    return g
ff6map.decode_4bpp_tile, ff6map.decode_2bpp_tile = _decode_once(ff6map.decode_4bpp_tile), _decode_once(ff6map.decode_2bpp_tile)
from entrances import entrances, reachable
from convert import convert, cdist, ANIM_TAG
MAP_TILE_BUDGET = 805 - 16

MAP_FONT_REL, MAP_FONT_N = 1441 - 16, 84
VRAM_KEEP_OFF = {0x75}
CHOCO_KEEP_FREE, CHOCO_TILES = {0x37, 0x38}, 88
MEASURE = bool(os.environ.get('FF6_MEASURE'))
OVER_BUDGET = []
from npcspr import Sprites
from dialog import Dialog
from events import Rom
from area import treasures, signature, arr, TILE_BLOCK
from area_names import area_names
from overlay_bake import Baker
from snesgfx import decode_4bpp_tile, pack_md_tile, bgr555_to_rgb, rgb_to_md
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from lz4w import pack
import aplib
from textpack import Codec
PARENT, WORLD = 0xFFFF, 0xFFFE
NPC_PTRS = 0xC41A10
TRIG_PTRS, MAP_INIT = 0xC40000, 0xD1FA00
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
import content
CHARS = content.CHARS
PARTY_SHEETS = [('terra', 2), ('locke', 1), ('cyan', 4), ('shadow', 4), ('edgar', 0), ('sabin', 0),
                ('celes', 0), ('strago', 3), ('relm', 3), ('setzer', 4), ('mog', 5), ('gau', 3),
                ('gogo', 3), ('umaro', 5), ('soldier', 0), ('soldier', 1), ('esper_terra', 8),
                ('ghost', 0), ('banon', 3), ('kefka', 3), ('leo', 0), ('gestahl', 3)]
FIGHTERS = set(PARTY_SHEETS[14:]) | {('imp', 0)}

NOT_CHARS = {'nothing', 'big_sparkle', 'magicite', 'tritoch', 'slave_crown'}
PARTY_OWN = 5
CHOCO_PIECES = list(range(0, 0x10, 2)) + list(range(0x20, 0x30, 2)) + list(range(0x40, 0x4c, 2))
MAGITEK_MAPS = content.MAGITEK
RIDING_END = 0x16a0
RIDE_FIRST = 171
import esper_ice
import lamp
import numpy as _npy
import settings
import convert as _cv
if settings.changed('field_dither_strength') or settings.changed('field_dither_limit'):
    _s, _n = settings.get('field_dither_strength'), settings.get('field_dither_limit')
    LEFT_FIX['settings.json'] = (_s, _n)
    if _s and _n:
        _cv.SMOOTH_DL, _cv.DARK_DL, _cv.DITHER_TILES = float(_s), _s * _cv.DARK_DL / _cv.SMOOTH_DL, _n / 100
    else: _cv.DITHER_TINT, _cv.SMOOTH_ERR, _cv.DARK_ERR = 0, 1e9, 1e9
from convert import FIRE_ADD_MAPS, BG3_AS_SPRITE, LAMP_MAPS, LIGHT_OVER, MAP_WORDS, PAL_SLOTS, ANIM_TAG
from colorconv import cielab, nearest, show, md_word, cie94_sq

EVENT_SHEET_PAL = {('gate_1', 7): 14, ('gate_2', 7): 14, ('gate_3', 7): 14}
EVENT_LOADED_PAL = {'rock': 19, 'gate_1': 14, 'gate_2': 14, 'gate_3': 14}
BAKED = {}
def pal_of(spr, g, pi):
    return spr.pal(EVENT_SHEET_PAL.get((g, pi), pi))
def special_look(spr, g, pi, mid):
    if (g, mid) in BAKED:
        t, pal = BAKED[g, mid]
        return pal, Counter(v for b in t for v in (b >> 4, b & 15) if v)
    import sprite_pals
    return rgb_of(spr, g, pi), {i: n for i, n in sprite_pals.sheet_usage(spr, g).items() if i}
def pal_pools(res, fpals):
    out = {gp: [(PAL_SLOTS[gp][j], w) for j, w in enumerate(res['pals'][gp]) if not w & ANIM_TAG] for gp in (0, 1) if gp < len(res['pals'])}
    import sprite_pals
    out.update({gp: list(enumerate(sprite_pals.FIELD_SHOWN[gp], 1)) for gp in (2, 3)})
    return {gp: v for gp, v in out.items() if v}
def rgb_of(spr, g, pi):
    return spr.pal_rgb(EVENT_SHEET_PAL.get((g, pi), pi))
def sprite_gfx_names(disasm):
    src = open(os.path.join(disasm, 'src/gfx/map_sprite_gfx.asm')).read()
    return re.findall(r'inc_map_sprite_gfx \w+, "(\w+)"', src)
def md_tiles(raw):
    return b''.join(pack_md_tile(decode_4bpp_tile(raw[i:i + 32])) for i in range(0, len(raw) - 31, 32))
def special_tiles(rom, mid):
    start, end = rom.word(NPC_PTRS + mid * 2), rom.word(NPC_PTRS + mid * 2 + 2)
    cells = {}
    for o in range(start, end, 9):
        r = rom.read(NPC_PTRS + o, 9)
        if not (r[4] & 0x80) or (r[7] & 0xc0):
            continue
        n = (16 if r[8] & 0x04 else 4) * ((1, 1, 2, 4)[r[8] & 3] if r[8] & 0xe0 else 1)
        cells.setdefault(r[0] & 0x7f, n)
    return sum(cells.values())
def sheet_raw(disasm, gfx_names, gid, riding=False):

    root = os.path.join(disasm, 'assets/gfx/map_sprite_gfx')
    raw = open(os.path.join(root, gfx_names[gid] + '.4bpp'), 'rb').read()
    if riding and len(raw) < RIDING_END:
        raw = b''.join(open(os.path.join(root, n + '.4bpp'), 'rb').read()
                       for n in gfx_names[gid:gid + 16])[:RIDING_END]
    if len(raw) % 32:
        raise ValueError('partial sprite tile: %s' % gfx_names[gid])
    return raw
def share_sets(sheets):
    import itertools
    import numpy as np
    sets = list(itertools.combinations(range(1, 16), 7))
    bits = np.array([sum(1 << v for v in q) for q in sets])
    fit = {}
    for g, t in sheets.items():
        m = []
        for x in dict.fromkeys(t[j:j + 32] for j in range(0, len(t), 32)):
            m.append(sum(1 << v for v in {b >> 4 for b in x} | {b & 15 for b in x} if v))
        fit[g] = (np.array(m)[None, :] & ~bits[:, None] == 0).sum(1)
    left, out = set(fit), {}
    while left:
        good = {g: fit[g] >= fit[g].max() - (1 if fit[g].max() > 8 else 0) for g in left}
        n = sum(good[g].astype(int) for g in sorted(left)) * 10000 + sum(fit[g] for g in sorted(left))
        k = int(n.argmax())
        for g in sorted(left):
            if good[g][k]: out[g] = sets[k]; left.discard(g)
    return out
NPC_PACK_MIN = 128, 1024
def pack_sheet(t, colours):
    tiles = [t[j:j + 32] for j in range(0, len(t), 32)]
    local = {0: 0, **{v: k + 1 for k, v in enumerate(colours)}}
    uniq = list(dict.fromkeys(tiles))
    small = [x for x in uniq if all(b >> 4 in local and b & 15 in local for b in x)]
    big = [x for x in uniq if x not in set(small)]
    at = {x: k for k, x in enumerate(small + big)}
    assert len(at) <= 256
    out = bytearray(at[x] for x in tiles)
    if len(out) & 1: out.append(0)
    for x in small:
        for r in range(0, 32, 4):
            p = [local[b >> 4] << 3 | local[b & 15] for b in x[r:r + 4]]
            out += bytes((p[0] | (p[3] & 3) << 6, p[1] | (p[3] >> 2 & 3) << 6, p[2] | (p[3] >> 4) << 6))
    return bytes(out) + b''.join(big), len(small)

def sheet_usage(spr, gfx, frames):
    return spr.usage(gfx, frames)

_pd = {}
def pdist(a, b):
    k = (a, b)
    if k not in _pd:
        rgb = lambda w: tuple(round(((w >> (1 + 4 * c)) & 7) * 255 / 7) for c in range(3))
        _pd[k] = _cie94(rgb(a), rgb(b))
    return _pd[k]
HEAD_WEIGHT = 3
_ok = {}
def labdist(a, b):
    k = (a, b) if a < b else (b, a)
    if k not in _ok:
        import colorconv as cc
        rgb = lambda w: tuple(round(((w >> (1 + 4 * c)) & 7) * 255 / 7) for c in range(3))
        x, y = cc.cielab([rgb(a), rgb(b)])
        d = y - x
        _ok[k] = float((d * d).sum())
    return _ok[k]
GRID = [(r << 1) | (g << 5) | (b << 9) for r in range(8) for g in range(8) for b in range(8)]
def spare_entries(res, black, white):
    used = list(res['pal_used']) + [0] * (2 - len(res['pal_used']))
    best = 0
    free = 15 - used[best]
    if free < 4:
        return (0xFF, 0, 0, 0, 0)
    first = 1 + used[best]
    n = min(free, 5)
    def near(c):
        cols = [(labdist(c, res['cram'][best * 16 + j]), j) for j in range(1, first)
                if not res['pals'][best][j - 1] & ANIM_TAG] if best < len(res['pal_used']) else []
        return min(cols)[1] if cols else 0
    blk = first + n if free >= n + 1 else near(black)
    wht = first + n + 1 if free >= n + 2 else near(white)
    return (best, first, n, blk, wht)
def party_colours(spr, gfx, pi, usage=None, nown=PARTY_OWN, head_w=HEAD_WEIGHT):
    import itertools
    pal = spr.pal(pi)
    if usage is None:
        use = Counter()
        for n, t in enumerate(spr.pixels(gfx, range(len(spr.offs)))):
            k = head_w if n % 6 in (0, 2) else 1
            for row in t:
                for v in row: use[v] += k
        del use[0]
    else:
        use = usage
    fixed = [spr.pal(2)[1], spr.pal(2)[2]]
    skin_i = [i for i in (6, 7) if pi <= 4 and use.get(i, 0) and pal[i] not in fixed]
    own = []
    for i in skin_i:
        if pal[i] not in own: own.append(pal[i])
    keep = len(own)
    w = Counter()
    for i, k in use.items():
        if i not in skin_i: w[pal[i]] += k
    cands = sorted(c for c in w if c not in fixed and c not in own)
    def err(s):
        pool = fixed + list(s)
        return sum(n * min(labdist(c, q) for q in pool) for c, n in w.items())
    free = min(nown - keep, len(cands))
    cur = list(min(itertools.combinations(cands, free), key=err)) if free else []
    better = True
    while better:
        better = False
        for k in range(len(cur)):
            e0 = err(cur)
            q = min(GRID, key=lambda q: err(cur[:k] + [q] + cur[k + 1:]))
            if err(cur[:k] + [q] + cur[k + 1:]) < e0 - 1e-9:
                cur[k] = q
                better = True
    own += cur
    pool = fixed + own
    others = [j for j in range(len(pool)) if j < 2 or j >= 2 + keep]
    local = [0] + [3 + own.index(pal[i]) if i in skin_i else
                   1 + min(others, key=lambda j: (labdist(pal[i], pool[j]), j)) for i in range(1, 16)]
    total = sum(use.values()) or 1
    vprint('party colours %s/%d: %d -> %d colours, %.1f%% of pixels exact' % (
        gfx, pi, len(w) + len(skin_i), len(pool),
        100 * (sum(n for c, n in w.items() if c in fixed + own[keep:]) + sum(use[i] for i in skin_i)) / total))
    return own + [0] * (PARTY_OWN - len(own)), local
def _cie94(src_rgb, dst_rgb):
    import colorconv as cc
    a, b = cc.cielab([src_rgb, dst_rgb])
    d = b - a
    c1 = (a[1] ** 2 + a[2] ** 2) ** 0.5 * 100
    c2 = (b[1] ** 2 + b[2] ** 2) ** 0.5 * 100
    dc, c = (c2 - c1) / 100, float(cc.chroma_ref(c1, c2))
    dh2 = max(d[1] ** 2 + d[2] ** 2 - dc ** 2, 0)
    return d[0] ** 2 + (dc / (1 + 0.045 * c)) ** 2 + dh2 / (1 + 0.015 * c) ** 2
def nibbles(m):
    return ', '.join('0x%02X' % (m[i] | m[i + 1] << 4) for i in range(0, 16, 2))
COL_GROUP = 16
def col_order(b):
    b = bytes(b)
    assert len(b) % 32 == 0
    o = bytearray()
    for i in range(0, len(b), 32 * COL_GROUP):
        g = b[i:i + 32 * COL_GROUP]
        ws = [g[k:k + 2] for k in range(0, len(g), 2)]
        o += b''.join(ws[0::2]) + b''.join(ws[1::2])
    return bytes(o)
def _trial_disk(black, white):
    import hashlib, inspect, pickle
    import convert as cv, ff6map, snesgfx, colorconv, colorconv_eval
    if os.environ.get('FF6_NOCACHE'):
        return lambda key, members, put=None: None
    h = hashlib.sha1(b'convert_pools 2')
    for mod in (cv, ff6map, snesgfx, colorconv, colorconv_eval):
        h.update(open(mod.__file__, 'rb').read())
    import visible
    h.update(open(visible.__file__, 'rb').read())
    for fn in (convert_pools, spare_entries, _trial_disk):
        h.update(inspect.getsource(fn).encode())
    h.update(repr((MAP_TILE_BUDGET, black, white, LEFT_FIX)).encode())
    h.update(hashlib.sha1(open(sys.argv[2], 'rb').read()).digest())
    base, folder = h.digest(), os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'out', 'convert_cache')
    def disk(key, members, put=None):
        k = hashlib.sha1(base)
        k.update(repr((key, [(r['id'], sorted(r['maps']), {bg: sorted(v) for bg, v in sorted(r['extra'].items())},
                              r.get('tile_limit', MAP_TILE_BUDGET)) for r in members], list(cv.PAL_CAP))).encode())
        path = os.path.join(folder, k.hexdigest() + '.pkl')
        if put is None:
            if os.path.exists(path):
                with open(path, 'rb') as f: return pickle.load(f)
            return None
        os.makedirs(folder, exist_ok=True)
        with open(path + '.tmp', 'wb') as f: pickle.dump(put, f, pickle.HIGHEST_PROTOCOL)
        os.replace(path + '.tmp', path)
    return disk
def convert_pools(records, black, white, workers=None):
    import convert as cv
    from itertools import combinations
    groups = {}
    for r in records:
        p = r['m'].prop

        separate = bool(set(r['maps']) & {120, 121})
        part = next((k for k, ids in enumerate(({148, 157}, {343}, {253})) if set(r['maps']) & ids), None)
        groups.setdefault((p.pal, tuple(p.tilesets), r['id'] if separate else None if part is None else 'part%d' % part), []).append(r)
    disk = _trial_disk(black, white)
    def solve(item):
        key, group = item
        pools = []
        cache = {}
        ghosts = [(r['m'], r['extra']) for r in records if 253 in r['maps'] and key == (r['m'].prop.pal, tuple(r['m'].prop.tilesets), None)]
        dkey = key + ('ghost 253',) if ghosts else key
        def trial(ids):
            ids = tuple(sorted(ids))
            if ids not in cache:
                members = [group[i] for i in ids]
                got = disk(dkey, members)
                if got is not None:
                    cache[ids] = dict(got, key=key, members=members)
                    return cache[ids]
                limit = min(r.get('tile_limit', MAP_TILE_BUDGET) for r in members)
                inputs = [(r['m'], r['extra']) for r in members]
                if workers is None:
                    res = cv.convert_group(inputs, tile_budget=limit, ghosts=ghosts)
                else:
                    res = workers.submit(cv.convert_group, inputs, tile_budget=limit, ghosts=ghosts).result()
                assert all(r['cram'][1:] == res[0]['cram'][1:] and r['pal_used'] == res[0]['pal_used'] for r in res)
                cache[ids] = dict(key=key, members=members, results=res, limit=limit)
                disk(dkey, members, dict(results=res, limit=limit))
            return cache[ids]
        def fits(ids):
            p = trial(ids)
            return len(p['results'][0]['tiles']) <= p['limit']
        all_ids = tuple(range(len(group)))
        full = trial(all_ids)
        full_tiles = len(full['results'][0]['tiles'])
        if fits(all_ids):
            chosen = [all_ids]
        else:
            chosen = [(i,) for i in all_ids]
            over = [ids for ids in chosen if not fits(ids)]
            if over and MEASURE:
                for ids in over:
                    OVER_BUDGET.append((trial(ids)['members'][0]['maps'], len(trial(ids)['results'][0]['tiles']), trial(ids)['limit']))
                    for r in trial(ids)['members']: r['tile_limit'] = 4000
                cache.clear()
                over = []
            if over:
                raise ValueError('a single dataset exceeds its map tile budget: %s (%s)' % (key, '; '.join(
                    'maps %s: %d tiles of %d' % (trial(ids)['members'][0]['maps'], len(trial(ids)['results'][0]['tiles']),
                                                 trial(ids)['limit']) for ids in over)))
            while True:
                candidates = []
                for a, b in combinations(chosen, 2):
                    union = tuple(sorted(a + b))
                    if fits(union):
                        saved = sum(len(trial(x)['results'][0]['tiles']) for x in (a, b)) - len(trial(union)['results'][0]['tiles'])
                        candidates.append((-saved, union, a, b))
                if not candidates: break
                _, union, a, b = min(candidates)
                chosen = [x for x in chosen if x not in (a, b)] + [union]
            def partition(rest, n):
                if not rest: return [] if n == 0 else None
                if n == 0 or len(rest) < n: return None
                first, tail = rest[0], rest[1:]
                for size in range(len(tail) - n + 2, -1, -1):
                    for sub in combinations(tail, size):
                        ids = (first,) + sub
                        if not fits(ids): continue
                        remain = tuple(i for i in tail if i not in sub)
                        result = partition(remain, n - 1)
                        if result is not None: return [ids] + result
                return None
            for n in range(2, len(chosen)):
                better = partition(all_ids, n)
                if better is not None:
                    chosen = better; break
            vprint('palette %d tilesets %s: union %d tiles; split into %d pools' % (key[0], key[1], full_tiles, len(chosen)))
        for ids in sorted(chosen):
            p = trial(ids)
            p['union_tiles'], p['split_count'] = full_tiles, len(chosen)
            pools.append(p)
        return pools
    if workers is None:
        return [p for item in groups.items() for p in solve(item)]
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(16) as searches:
        return [p for result in searches.map(solve, groups.items()) for p in result]
HEADER = '''#pragma once
#include <genesis.h>
typedef struct { u16 first, ntiles, speed; u8 nsteps; u8 seq[8]; u8 slot; const u32 *const *frames; const u16 *vfr; } MapAnim;
typedef struct { u16 slot, frames, nsteps; const u16 *colors; } PalAnim;
typedef struct {
    u16 ntiles;
    u8 npals, piece;
    u16 nres;
    u16 nfont;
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
    u16 nfire, fire_tile;
    const u8 *fire;
    const u8 *ff6col;
    u16 nown;
} MapData;
#define AREA_PARENT 0xFFFF
#define AREA_WORLD 0xFFFE
#define ENT_SET_PARENT 0x01
#define ENT_LOWER 0x02
#define ENT_TITLE 0x04
#define ENT_FACING(f) (((f) >> 4) & 3)
typedef struct { u8 x, y, w, h; u16 dest; u8 dx, dy, flags; } MapEntrance;
typedef struct { u8 x, y; u16 bit, dlg, gil; u8 item; } MapTreasure;
extern const u8 *const ovl_page_pool[];
extern const u8 *const tile_dicts[];
extern const u16 *const ovl_page_rec[];
#define MAP_NO_TITLE 0xFFFF
typedef struct {
    const MapData *data;
    u16 id;
    u8 width, height;
    u8 bg2_mult_x, bg2_mult_y;
    s8 bg2_shift_x, bg2_shift_y;
    u16 nent;
    const MapEntrance *ent;
    u16 nnpc;
    const u8 *npc;
    u16 ntreasure;
    const MapTreasure *treasure;
    u16 title;
    u16 ntrig;
    const u8 *trig;
    u32 init_event;
    u8 song;
    u8 prop_flags;
    u8 battle_bg;
    const u8 *ovl_has;
    const u16 *ovl_ent;
    u16 novl;
    u8 page;
    u16 rain;
    u8 win_mask;
    s8 bg2_auto_x, bg2_auto_y;
} AreaMap;
typedef struct { u16 ntiles; const u8 *tiles; u8 local_ff6[8]; u8 bpp4; u8 n3; u8 skip; } SpriteSheet;
#define SHEET_RIDE_FIRST 171
static inline u16 sheet_tile(const SpriteSheet *sh, u16 t)
{
    if (t >= SHEET_RIDE_FIRST - sh->skip) { if (t < SHEET_RIDE_FIRST) return 0xffff; t -= sh->skip; }
    return t < sh->ntiles ? t : 0xffff;
}
static inline const u8 *sheet_at(const SpriteSheet *sh, u16 t, bool *small)
{
    u16 m = sh->tiles[t];
    const u8 *p = sh->tiles + ((sh->ntiles + 1) & ~1);
    *small = m < sh->n3;
    return *small ? p + m * 24 : p + m * 32 - sh->n3 * 8;
}

typedef struct { u8 gfx, pal, gpal; u8 map[8]; u16 area; } FieldLook;
'''
def vehicle_tiles(raw, odd={}):
    return b''.join(pack_md_tile([[odd.get(v, v) if (x + y) & 1 else v for x, v in enumerate(row)] for y, row in enumerate(decode_4bpp_tile(raw[j:j + 32]))])
                    for j in range(0, len(raw) - 31, 32))
def overlap_frames(frames):
    W = [tuple(int.from_bytes(f[j:j + 4], 'big') for j in range(0, len(f), 4)) for f in frames]
    def find(hay, nee):
        for i in range(len(hay) - len(nee) + 1):
            if hay[i:i + len(nee)] == nee: return i
        return -1
    order = sorted(range(len(W)), key=lambda i: -len(W[i]))
    inside, keep = {}, []
    for i in order:
        for h in keep:
            o = find(W[h], W[i])
            if o >= 0: inside[i] = (h, o); break
        else: keep.append(i)
    ov = []
    for a in keep:
        for b in keep:
            if a == b: continue
            for k in range(min(len(W[a]), len(W[b])) - 1, 0, -1):
                if W[a][-k:] == W[b][:k]: ov.append((k, a, b)); break
    ov.sort(key=lambda t: -t[0])
    nxt, prv, head = {}, {}, {i: i for i in keep}
    def root(i):
        while head[i] != i: i = head[i]
        return i
    for k, a, b in ov:
        if a in nxt or b in prv or root(a) == root(b): continue
        nxt[a], prv[b] = (b, k), a
        head[root(b)] = root(a)
    words, at = [], {}
    for s0 in keep:
        if s0 in prv: continue
        i, k = s0, 0
        while True:
            at[i] = len(words) - k
            words.extend(W[i][k:])
            if i not in nxt: break
            i, k = nxt[i]
    for i, (h, o) in inside.items():
        while h in inside: h, o = inside[h][0], inside[h][1] + o
        at[i] = at[h] + o
    for i, w in enumerate(W):
        assert tuple(words[at[i]:at[i] + len(w)]) == w
    return words, [at[i] for i in range(len(W))]
def overlay_has(baker, c, ov):
    st = baker.set_of(ov)
    if st is None: return 'NULL'
    n = 'game_ovlhas_%d' % ov
    if n not in baker.combos:
        bits = [0] * 32
        for t, v in enumerate(st[1]):
            if v != 0xff: bits[t >> 3] |= 1 << (t & 7)
        c.append('static const u8 %s[32] = { %s };\n' % (n, ', '.join('0x%02X' % v for v in bits)))
        baker.combos[n] = n
    return n
def sec(text, owner):
    a = '__attribute__((aligned(2)))'
    if a in text:
        return text.replace(a, '__attribute__((aligned(2), section(@SEC%d@)))' % owner, 1)
    return text.replace(' = {', ' __attribute__((section(@SEC%d@))) = {' % owner, 1)

ANIM_RAW_MAX, ANIM_PIECE = 8, 32
ANIM_BUF_TILES = (8192 - 1280) // 32
def anim_pieces(f):
    return [f[j:j + ANIM_PIECE * 32] for j in range(0, len(f), ANIM_PIECE * 32)] if len(f) > ANIM_RAW_MAX * 32 else []
PAGE_FIRST, PAGE_LAST = 8, 11
PAGE_LAST = int(os.environ.get('FF6_PAGE_LAST', PAGE_LAST))
TILES_ALONE = 0.75
PAGE_SIZE, PAGE_MARGIN = 0x80000, 0x2000
def main(disasm, rom_path, out):
    d = FF6Data(disasm)
    rom = Rom(rom_path)
    codec = Codec.load(out)
    ents = entrances(disasm)
    maps = content.maps(disasm)
    index = {m: i for i, m in enumerate(maps)}
    datasets, map_ds = {}, {}
    for mid in maps:
        sig = signature(d.props[mid])
        if sig not in datasets:
            datasets[sig] = (len(datasets), mid)
        map_ds[mid] = datasets[sig][0]
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'event'))
    from trace import Tracer
    tr = Tracer(Rom(rom_path), set(maps), True, per_map=True)
    tr.push(0x5e33)
    for mid in maps: tr.do_map(mid)
    tr.run()
    name = 'game'
    c = ['/* %s */'
         % ', '.join('0x%x' % m for m in maps), '#include "%s_area.h"' % name, '']
    ds_names, total, packed, maxcells = [], 0, [0, 0], 0
    anim_pool = {}
    _sp = Sprites(disasm)
    spr_black, spr_white = _sp.pal(2)[1], _sp.pal(2)[2]
    records = []
    import visible
    vis_cut = {}
    for sig, (i, mid) in sorted(datasets.items(), key=lambda kv: kv[1][0]):
        m = d.load(mid)
        extra = {bg: set().union(*(tr.mods[k][bg] for k, v in map_ds.items() if v == i)) for bg in (0, 1, 2)}
        members = [k for k, v in map_ds.items() if v == i]
        cut = visible.mask(m, visible.visible(disasm, rom, m, members))
        if cut:
            for bg, v in cut.items():
                w, h, _ = m.layers[bg]; grid = [['.'] * w for _ in range(h)]
                for x, y in v: grid[y][x] = '#'
                for k in members: vis_cut.setdefault(k, {})[bg] = [''.join(r) for r in grid]
            vprint('data set %d (maps %s): %s cells never on screen filled' % (
                i, members, ', '.join('BG%d %d of %d' % (bg + 1, len(v), m.layers[bg][0] * m.layers[bg][1]) for bg, v in cut.items())))
        for k in members:
            for bg, x, y, t in LEFT_FIX.get(k, ()):
                w, h, rows = m.layers[bg]
                rows = [list(r) for r in rows]; rows[y][x % w] = t; m.layers[bg] = (w, h, rows)
        special = max(special_tiles(rom, k) for k in members)
        ice = any(k in BG3_AS_SPRITE for k in members)
        records.append(dict(id=i, m=m, maps=members, extra=extra,
                            tile_limit=MAP_TILE_BUDGET - special - (esper_ice.ICE_TILES if ice else 0) - (lamp.TILES if LAMP_MAPS & set(members) else 0)))
    import json
    out_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'out')
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, 'visible_cut.json'), 'w') as f:
        json.dump({str(k): v for k, v in vis_cut.items()}, f)
    results, owners = {}, {}
    dump_pools, dump_map = {}, {}
    tile_blocks = []
    pool_blocks, ds_pool, psize = {}, {}, {}
    pool_fmt, pool_anim = {}, {}
    pool_cram = {}
    parr = {}
    fmt_arrs = {}
    pool_tabs = {}
    datasets_extra = {r['id']: r['extra'] for r in records}
    pool_family = {}
    pool_res = {}
    import rain as rainmod
    import tileshare
    fams = {}
    for r in records:
        if tileshare.family(r['m']): fams.setdefault(tileshare.family(r['m']), []).append(r)
    disk_ = _trial_disk(spr_black, spr_white)
    from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
    import convert as cv
    ordinary = [r for r in records if not tileshare.family(r['m'])]
    if MEASURE or os.environ.get('NEAR_SHOTS'):
        shared = [p for f in sorted(fams) for p in tileshare.pools(fams[f], disk_)]
        rest = convert_pools(ordinary, spr_black, spr_white)
    else:
        with ProcessPoolExecutor(min(10, os.cpu_count() or 1)) as workers, ThreadPoolExecutor(3) as families:
            jobs = [families.submit(tileshare.pools, fams[f], disk_, workers) for f in sorted(fams)]
            rest = convert_pools(ordinary, spr_black, spr_white, workers)
            shared = [p for job in jobs for p in job.result()]
    for g in tileshare.LINKS:
        grp = [p for p in rest if any(k in g for r in p['members'] for k in r['maps'])]
        if len(grp) > 1:
            rest = [p for p in rest if p not in grp]
            shared += tileshare.link(grp)
    import tileorder
    for pool in tileorder.order_pools(shared + rest, TILE_BLOCK):
        owner = min(r['id'] for r in pool['members'])
        pn = '%s_d%d' % (name, owner)
        res = pool['results'][0]
        tiles = b''.join(res['tiles'])
        if os.environ.get('MAP_SHOTS'):
            import convert as cv, colorconv as cc
            os.makedirs(os.environ['MAP_SHOTS'], exist_ok=True)
            for r, rr in zip(pool['members'], pool['results']):
                cv.render_md(r['m'], rr, rgb_of=lambda w: cc.show(((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7))).save(
                    os.path.join(os.environ['MAP_SHOTS'], 'map%03x.png' % min(r['maps'])))
        if os.environ.get('NEAR_SHOTS') and '_exact' in res:
            import convert as cv
            nd = os.environ['NEAR_SHOTS']; os.makedirs(nd, exist_ok=True)
            vprint('near duplicates, pool %s: %d -> %d tiles' % (pn, len(res['_exact']['tiles']), len(res['tiles'])))
            for r, rr in zip(pool['members'], pool['results']):
                a, b = cv.render_md(r['m'], rr['_exact']), cv.render_md(r['m'], rr)
                import numpy as np
                diff = (np.asarray(a) != np.asarray(b)).any(2)
                if diff.any():
                    a.save(os.path.join(nd, 'map%03x_before.png' % r['id'])); b.save(os.path.join(nd, 'map%03x_after.png' % r['id']))
                    np.save(os.path.join(nd, 'map%03x_diff.npy' % r['id']), diff)
                vprint('  map 0x%03x: %d pixels changed' % (r['id'], int(diff.sum())))
        keep, nres, nfont = {}, 0, 0
        nt = len(res['tiles'])
        if not any(rainmod.has_rain(d, k) or k in VRAM_KEEP_OFF for r in pool['members'] for k in r['maps']):
            limit = pool.get('limit') or min(r.get('tile_limit', MAP_TILE_BUDGET) for r in pool['members'])
            if any(k in CHOCO_KEEP_FREE for r in pool['members'] for k in r['maps']): limit = max(limit - CHOCO_TILES, nt)
            groups, alln = [], {}
            for rr in pool['results']:
                for a in rr['anim']:
                    assert a['first'] + a['n'] <= len(rr['tiles']), (owner, a['group'])
                    fs = list(dict.fromkeys(bytes(f) for f in a['frames']))
                    groups.append(fs); alln.update(dict.fromkeys(fs))
            if nt + sum(len(f) for f in alln) // 32 <= limit:
                for f in alln: keep[f] = None
                tail, font = list(alln), []
            else:
                tail, font = [], []
                cap = [(limit & ~15) - nt, MAP_FONT_N if ((nt + 15) & ~15) <= limit else 0]
                for fs in sorted(groups, key=lambda fs: -sum(len(f) for f in fs)):
                    new = [f for f in fs if f not in keep]
                    used, put = list(cap), []
                    for f in new:
                        k = next((k for k in (0, 1) if used[k] >= len(f) // 32), None)
                        if k is None: break
                        used[k] -= len(f) // 32; put.append((f, k))
                    else:
                        cap = used
                        for f, k in put:
                            keep[f] = None; (tail, font)[k].append(f)
            at = nt
            for f in tail: keep[f] = at; at += len(f) // 32
            if font:
                at = (at + 15) & ~15
                assert at <= limit, (owner, nt, at, limit)
                for i, f in enumerate(font): keep[f] = MAP_FONT_REL + nfont; nfont += len(f) // 32
            nres = at - nt + nfont
            fr = sorted(tail, key=keep.get) + [bytes((at - nt - sum(len(f) for f in tail) // 32) * 32)] + sorted(font, key=keep.get)
            if alln: vprint('anim keep pool %d (maps %s): %d tiles + %d of %d frame tiles (%d in the font\'s), limit %d' % (owner, ' '.join('%x' % k for r in pool['members'] for k in r['maps']), nt, nres - (at - nt - sum(len(f) for f in tail) // 32), sum(len(f) for f in alln) // 32, nfont, limit))
            tiles += b''.join(fr)
        pool_res[owner] = (keep, nres, nfont)
        ids = []
        step = pool.get('piece') or TILE_BLOCK
        if pool.get('piece'): pool_family[owner] = pool['family']
        for j in range(0, len(tiles), step * 32):
            ids.append(len(tile_blocks)); tile_blocks.append(col_order(tiles[j:j + step * 32]))
        pool_blocks[owner] = ids
        dump_pools[owner] = dict(tiles=list(res['tiles']), cram=list(res['cram']), members=[r['id'] for r in pool['members']])
        psize[owner] = 4 * len(ids)
        parr[owner] = {('u16', tuple(res['cram'])): 2 * len(res['cram'])}
        pool_fmt[owner], pool_anim[owner] = set(), set()
        c.append(sec('static const u8 *const %s_tiles[%d] = { %s };\n' % (
            pn, len(ids), ', '.join('map_tiles_lz_p@PP%d@ + @TB%d@' % (owner, k) for k in ids)), owner))
        c.append(sec(arr('u16', pn + '_pal', res['cram']), owner))
        pool_cram[owner] = res['cram']
        total += len(tiles)
        packed[0] += len(tiles)
        for r, res in zip(pool['members'], pool['results']):
            results[r['id']], owners[r['id']] = res, pn
            ds_pool[r['id']] = owner
    from concurrent.futures import ProcessPoolExecutor
    pack_pool, map_packs = ProcessPoolExecutor(os.cpu_count() or 4), []
    for r in records:
        i, m = r['id'], r['m']
        mid, res, pn = m.id, results[i], owners[i]
        n = '%s_d%d' % (name, i)
        ds_names.append(n)
        k_pool = ds_pool[i]
        def A(ctype, ident, vals, *a, _k=k_pool):
            parr[_k][(ctype, tuple(vals))] = len(vals) * {'u8': 1, 'u16': 2, 'u32': 4}[ctype]
            return sec(arr(ctype, ident, vals, *a), _k)
        if len(res['tiles']) > MAP_TILE_BUDGET:
            sys.exit('data %d: %d tiles, over the %d before the window tiles (T_UI)' % (i, len(res['tiles']), MAP_TILE_BUDGET))
        vprint('data %d (maps %s): %d tiles, %d colors, %d approximated' % (
            i, ', '.join('0x%x' % k for k, v in map_ds.items() if v == i), len(res['tiles']), res['ncolors'],
            res['merged']))
        for bg in (0, 1):
            rows = res['maps'][bg]
            recs = [tuple(q) for q in res['fmts'][bg]]
            pool_fmt[k_pool].update(recs)
            c.append('@FMTARR %s_fmt%d@\n' % (n, bg + 1))
            ids = [t for r in rows for t in r]
            placed = set(ids) | set(datasets_extra[i].get(bg, ()))
            fmt_arrs['%s_fmt%d' % (n, bg + 1)] = (k_pool, {t: q for t, q in enumerate(recs) if any(q) or t in placed})
            pool_tabs.setdefault(k_pool, []).append('%s_fmt%d' % (n, bg + 1))
            if max(ids) >= 512:
                raise SystemExit('map 0x%x layer %d uses metatile id %d' % (mid, bg + 1, max(ids)))
            maxcells = max(maxcells, len(ids))
            hi = bytearray(len(ids) // 8)
            for k, t in enumerate(ids):
                if t >> 8:
                    hi[k >> 3] |= 1 << (k & 7)
            lo, hib = bytes(t & 0xff for t in ids), bytes(hi)
            packed[0] += 2 * len(ids)
            map_packs.append((len(c), A, ('%s_map%d' % (n, bg + 1), '%s_hi%d' % (n, bg + 1)), (lo, hib),
                              (pack_pool.submit(aplib.pack, lo), pack_pool.submit(aplib.pack, hib))))
            c += [None, None]
        c.append(A('u8', n + '_tileprop', list(m.tile_prop), 32, '0x%02X'))
        c.append(A('u8', n + '_bg1_orig', res['orig1'] or [0], 32, '0x%02X'))
        fire2 = {pi == 2 for _, _, _, pi, k, _ in res['fire']}
        assert len(fire2) < 2 and all(pi < 3 and k < 64 for _, _, _, pi, k, _ in res['fire'])
        c.append(A('u8', n + '_fire', [v for x, y, t3, pi, k, hi in res['fire'] for v in (x, y, t3, hi << 7 | (pi & 1) << 6 | k)]
                   or [0], 32, '0x%02X'))
        tbl = []
        keep, streamed = pool_res[k_pool][0], 0
        for k, a in enumerate(res['anim']):
            if all(bytes(f) in keep for f in a['frames']):
                vf = [keep[bytes(f)] for f in a['frames']]
                psize[k_pool] += 2 * len(vf) + 24
                c.append(sec('static const u16 %s_anim%d_vf[%d] = { %s };' % (n, k, len(vf), ', '.join(map(str, vf))), k_pool))
                seq = a['seq'] + [0] * (8 - len(a['seq']))
                slot = a['group'][1] if a['group'][0] == 'bg12' else 0xff
                tbl.append('    { %d, %d, 0x%04X, %d, { %s }, %d, NULL, %s_anim%d_vf },' % (
                    a['first'], a['n'], a['speed'], len(a['seq']), ', '.join(map(str, seq)), slot, n, k))
                continue
            offs = []
            for f in a['frames']:
                f = bytes(f)
                if f not in anim_pool:
                    anim_pool[f] = len(anim_pool)
                offs.append(anim_pool[f])
                pool_anim[k_pool].add(anim_pool[f])
            assert all(len(f) == a['n'] * 32 for f in a['frames'])
            np = len(anim_pieces(bytes(a['frames'][0])))
            psize[k_pool] += 4 * len(offs) * max(np, 1) + 20
            c.append(sec('static const u32 *const %s_anim%d_fr[%d] = { %s };' % (n, k, len(offs) * max(np, 1), ', '.join(
                '(const u32 *)(map_tiles_lz_p@PP%d@ + @AZ%d_%d_%d@)' % (k_pool, k_pool, o, j) if np else
                'anim_pool_p@PP%d@ + @AP%d_%d@' % (k_pool, k_pool, o) for o in offs for j in range(max(np, 1)))), k_pool))
            streamed += a['n'] if np else 0
            seq = a['seq'] + [0] * (8 - len(a['seq']))
            slot = a['group'][1] if a['group'][0] == 'bg12' else 0xff
            tbl.append('    { %d, %d, 0x%04X, %d, { %s }, %d, %s_anim%d_fr, NULL },' % (
                a['first'], a['n'], a['speed'], len(a['seq']), ', '.join(map(str, seq)), slot, n, k))
        assert streamed <= ANIM_BUF_TILES, (n, streamed)
        c.append(sec('static const MapAnim %s_anim[%d] = {\n%s\n};\n' % (n, max(1, len(tbl)), '\n'.join(tbl) or '    { 0 }'), k_pool))
        pa = []
        for j, (slot, frames, cols) in enumerate(res['pal_anim']):
            c.append(A('u16', '%s_pa%d' % (n, j), cols))
            pa.append('    { %d, %d, %d, %s_pa%d },' % (slot, frames, len(cols), n, j))
        c.append(sec('static const PalAnim %s_palanim[%d] = {\n%s\n};\n' % (n, max(1, len(pa)), '\n'.join(pa) or '    { 0 }'), k_pool))
        (w1, h1), (w2, h2) = (len(res['maps'][0][0]), len(res['maps'][0])), (len(res['maps'][1][0]), len(res['maps'][1]))
        psize[k_pool] += 80 + 12 * len(pa)
        pal_name = pn + '_pal'
        if res['cram'] != pool_cram[k_pool]:
            pal_name = n + '_pal'
            c.append(A('u16', pal_name, res['cram']))
        ff6col = 'NULL'
        if res.get('ff6col'):
            ff6col = n + '_ff6col'
            exact = m.id in FIRE_ADD_MAPS
            extra555 = []
            if exact:
                lvl = (0, 5, 9, 14, 18, 22, 27, 31)
                for s, col in enumerate(res['ff6col']):
                    w = res['cram'][s]
                    lev = [lvl[w >> k & 7] for k in (1, 5, 9)]
                    if col != 0xff:
                        true = [m.colors[col] >> k & 31 for k in (0, 5, 10)]
                        lev = [true[0]] + lev[1:] if col in (13, 14, 15) else true
                        for cs, chans, steps in FIRE_ADD_MAPS[m.id]:
                            if col not in cs: continue
                            sub = [steps * (i in chans) for i in range(3)]
                            pick = nearest([max(0, v - d) * 255 / 31 for v, d in zip(true, sub)])
                            lev = [min((v for v in range(32) if (max(0, v - d) * 7 + 15) // 31 == p), key=lambda v: abs(v - t))
                                   for t, d, p in zip(true, sub, pick)]
                    extra555 += [(x := lev[0] | lev[1] << 5 | lev[2] << 10) >> 8, x & 255]
            c.append(A('u8', ff6col, list(res['ff6col']) + [int(exact)] + extra555, 32, '0x%02X'))
        own_end = max([w & 0x7ff for q2 in res['fmts'].values() for q in q2 for w in q] + [a['first'] + a['n'] - 1 for a in res['anim']] +
                      ([res['fire_tile'] + 4 * (max(v[4] for v in res['fire']) + 1) - 1] if res['fire'] else [])) + 1
        if pool_res[k_pool][1]: own_end = len(res['tiles']) + pool_res[k_pool][1] - pool_res[k_pool][2]
        if CHOCO_KEEP_FREE & {k for k, v in map_ds.items() if v == i}: assert own_end <= MAP_TILE_BUDGET - CHOCO_TILES, (n, own_end)
        c.append(sec('static const MapData %s = {\n    %d, %d, %d, %d, %d, %s_tiles, %s, %s_fmt1, %s_fmt2, %s_map1, %s_map2,\n'
                     '    %d, %d, %d, %d, %s_tileprop, %s_bg1_orig, %d, %s_anim, %d, %s_palanim, %s_hi1, %s_hi2,\n'
                     '    %d, %d, %s_fire, %s, %d\n};\n' % ((
                         n, len(res['tiles']), len(res['cram']) // 16, tileshare.GROUP if k_pool in pool_family else 0, pool_res[k_pool][1], pool_res[k_pool][2], pn, pal_name, n, n, n, n, w1, h1, w2, h2, n, n,
                         len(tbl), n, len(pa), n, n, n, len(res['fire']), res['fire_tile'] | (0x4000 if fire2 == {True} else 0), n, ff6col, own_end)), k_pool))
    for at, A_, names, raws, futs in map_packs:
        for k, (nm, raw, f) in enumerate(zip(names, raws, futs)):
            pk = f.result()
            assert aplib.unpack(pk) == raw
            packed[1] += len(pk)
            c[at + k] = A_('u8', nm, list(pk), 32, '0x%02X')
    pack_pool.shutdown()
    spr, dlg = Sprites(disasm), Dialog(disasm)
    gfx_names = sprite_gfx_names(disasm)
    used_gfx = {gfx_names.index(g) for g, _ in CHARS}
    riding_gfx, ext_gfx = set(), set()
    sheet_reach = {}
    assert min(o // 32 for f in (0x2e, 0x2f) for o in spr.offs[f]) == RIDE_FIRST
    assert max(o // 32 for f in (0x2e, 0x2f) for o in spr.offs[f]) + 1 == RIDING_END // 32
    pals, texts, rows = {}, {}, []
    baker = Baker(disasm)
    npc_sheets = set()
    spec_use = {}
    sheet_pals = {}
    import npcs as npc_list, npc_colour
    from npcspr import npc_frames
    npc_parsed = npc_list.parse(disasm)
    npc_poses = {}
    for g, pi in CHARS + PARTY_SHEETS:
        sheet_pals.setdefault(g, set()).add(pi)
    for mid in maps:
        p = d.props[mid]
        el = []
        for e in ents.get(mid, []):
            if e['map'] not in (0x1ff, 0, 1) and e['map'] not in index:
                vprint('map 0x%03x: door at %d,%d to unconverted map 0x%03x left out' % (mid, e['x'], e['y'], e['map']))
                continue
            dest = PARENT if e['map'] == 0x1ff else index.get(e['map'], WORLD)
            flags = (1 if e['parent'] else 0) | (2 if e['lower'] else 0) | (4 if e['name'] else 0) | (e['facing'] << 4)
            el.append('{ %d, %d, %d, %d, 0x%04X, %d, %d, 0x%02X }' % (e['x'], e['y'], e['w'], e['h'], dest,
                                                                  e['dx'], e['dy'], flags))
        en = '%s_ent_%03x' % (name, mid)
        c.append('static const MapEntrance %s[%d] = {\n    %s\n};\n' % (en, max(1, len(el)), ',\n    '.join(el) or '{ 0 }'))
        s, e2 = rom.word(NPC_PTRS + mid * 2), rom.word(NPC_PTRS + mid * 2 + 2)
        raw = [rom.read(NPC_PTRS + o, 9) for o in range(s, e2, 9)]
        nn = '%s_npc_%03x' % (name, mid)
        c.append(arr('u8', nn, [b for r in raw for b in r] or [0], 18, '0x%02X'))
        items = []
        dump_map[mid] = dict(ds=map_ds[mid], npc_gfx=sorted({r[6] for r in raw}), ov=p.overlay)
        parsed = npc_parsed.get(mid, [])
        for k, r in enumerate(raw):
            g, slot = r[6], (r[2] >> 2) & 7
            if g >= len(gfx_names):
                continue
            if len(parsed) == len(raw):
                fs = npc_frames(parsed[k]) or list(range(9))
                for q in {slot, parsed[k]['pal']}:
                    npc_poses.setdefault((gfx_names[g], q), set()).update(fs)
                reach = ((16 if r[8] & 0x04 else 4) * ((1, 1, 2, 4)[r[8] & 3] if r[8] & 0xe0 else 1) if parsed[k]['special']
                         else max(o // 32 + 1 for f in fs for o in spr.offs[f]))
                sheet_reach[g] = max(sheet_reach.get(g, 0), reach)
            used_gfx.add(g)
            if len(parsed) == len(raw) and parsed[k]['special']:
                spec_use.setdefault((mid, EVENT_LOADED_PAL.get(gfx_names[g], parsed[k]['pal'])), set()).add(gfx_names[g])
            if gfx_names[g] in EVENT_LOADED_PAL: sheet_pals.setdefault(gfx_names[g], set()).add(EVENT_LOADED_PAL[gfx_names[g]])
            sheet_pals.setdefault(gfx_names[g], set()).add(slot)
            if len(parsed) == len(raw): sheet_pals[gfx_names[g]].add(parsed[k]['pal'])
            if (parsed[k]['vehicle'] in ('CHOCOBO', 'MAGITEK')) if len(parsed) == len(raw) else (r[7] & 0xc0 and not r[4] & 0x80):
                riding_gfx.add(g)
            if r[7] & 0xc0: ext_gfx.add(g)
            items.append((gfx_names[g], pal_of(spr, gfx_names[g], slot), 1.0))
            if gfx_names[g] not in NOT_CHARS: npc_sheets.add((gfx_names[g], slot))
        if mid in MAGITEK_MAPS:
            items.append(('__vehicle__', spr.pal(7), 1.0))
        tl = []
        for t in treasures(disasm, mid):
            text = dlg.treasure(t[3], t[4])
            if text is None:
                tl.append('{ %d, %d, %d, 0xFFFF, 0, 0x%02X }' % (t[0], t[1], (t[2] | t[3] << 8) & 0x1ff, t[4]))
                continue
            tid = texts.setdefault(text, len(texts))
            gil = t[4] * 100 if t[3] & 0x80 else 0
            item = t[4] if t[3] & 0xc0 == 0x40 else 0xff
            tl.append('{ %d, %d, %d, %d, %d, 0x%02X }' % (t[0], t[1], (t[2] | t[3] << 8) & 0x1ff, tid, gil, item))
        tn = '%s_treasure_%03x' % (name, mid)
        c.append('static const MapTreasure %s[%d] = {\n    %s\n};\n' % (tn, max(1, len(tl)), ',\n    '.join(tl) or '{ 0 }'))
        ts, te = rom.word(TRIG_PTRS + mid * 2), rom.word(TRIG_PTRS + mid * 2 + 2)
        trig = [rom.read(TRIG_PTRS + o, 5) for o in range(ts, te, 5)]
        trn = '%s_trig_%03x' % (name, mid)
        c.append(arr('u8', trn, [b for r in trig for b in r] or [0], 20, '0x%02X'))
        init = int.from_bytes(rom.read(MAP_INIT + mid * 3, 3), 'little')
        vprint('map 0x%03x: %d NPCs, %d triggers' % (mid, len(raw), len(trig)))
        mode = d.parallax[p.parallax]
        shift = [v - 256 if v > 127 else v for v in p.shift[0]]
        title = dlg.map_title(p.name) or (dlg.encode_str(content.MAP_TITLES[mid] + '{0}') if mid in content.MAP_TITLES else None)
        title = texts.setdefault(title, len(texts)) if title else 0xFFFF
        ovh = overlay_has(baker, c, p.overlay)
        ove, ovc = baker.bake(c, map_ds[mid], p.overlay, results[map_ds[mid]], mode[4] == 16 and mode[5] == 16, shift)
        rows.append('    { &%s, 0x%03X, %d, %d, %d, %d, %d, %d, %d, %s, %d, %s, %d, %s, 0x%04X, %d, %s, 0x%05X, %d, 0x%02X, %d, %s, %s, %d, @PP%d@, @RN%d@, %d, %d, %d },' % (
            ds_names[map_ds[mid]], mid, p.width, p.height, mode[4], mode[5], shift[0], shift[1], len(el), en,
            len(raw), nn, len(tl), tn, title, len(trig), trn, init, p.song, p.flags, p.battle_bg, ovh, ove, ovc, ds_pool[map_ds[mid]], mid, p.raw[6] & 3 | (0x80 if mid in LIGHT_OVER else 0), mode[0], mode[1]))
    area = []
    for mid, t in area_names(maps, d.props, dlg, ents).items():
        area.append(0xFFFF if t is None else texts.setdefault(dlg.encode_str(t), len(texts)))
        if t: vprint('area of map 0x%03x: %s' % (mid, t.replace('{0}', '')))
    c.append(arr('u16', '%s_area_titles' % name, area, 16, '0x%04X', static=False))
    for text, tid in texts.items():
        enc = codec.encode(text, True)
        assert codec.decode(enc, True) == text
        c.append(arr('u8', '%s_text%d' % (name, tid), list(enc), 32, '0x%02X'))
    c.append('const u8 *const %s_texts[%d] = { %s };\n' % (
        name, max(1, len(texts)), ', '.join('%s_text%d' % (name, i) for i in range(len(texts))) or '0'))
    baker.emit(c)
    c.append('const AreaMap %s_maps[%d] = {\n%s\n};\n' % (name, len(maps), '\n'.join(rows)))
    for g in ('kefka', 'gestahl', 'arvis', 'narshe_guard', 'mog', 'leo', 'celes'):
        used_gfx.add(gfx_names.index(g))
    sheets = PARTY_SHEETS + sorted(npc_sheets - set(PARTY_SHEETS))
    colour_sets = {(g, pi): party_colours(spr, g, pi) for g, pi in sheets}
    silhouette = (gfx_names[5], 6)
    if silhouette in colour_sets:
        colour_sets[silhouette] = ([0] * PARTY_OWN, [0] + [3] * 15)
    esper = None
    if 'tritoch' in gfx_names and gfx_names.index('tritoch') in used_gfx:
        scenes = [mid for mid in esper_ice.SCENES if mid in map_ds]
        iced = {mid: esper_ice.pair(disasm, mid, pal_pools(results[map_ds[mid]], None)) for mid in scenes}
        for mid in scenes: BAKED['tritoch', mid] = iced[mid][:2]
        esper = b''.join(iced[mid][0] for mid in scenes)
    import sprite_pals as spal
    party14 = dict(PARTY_SHEETS[:14])
    fl = spal.field_layout(spr, party14)
    fpals = fl['pals']
    from convert import FIRE_WORDS2
    assert all(spal.FIELD_SHOWN[2][j - 1] == w for j, w in FIRE_WORDS2.items()), 'convert.py FIRE_WORDS2'
    group_of = {pi: gp for gp, ff6 in spal.GROUPS.items() for pi in ff6}
    bsets = {}
    for g, pi in PARTY_SHEETS + [('imp', 0)]:
        use = spal.sheet_usage(spr, g, spal.BATTLE_HEAD)
        for i, k in spal.BATTLE_KEEP.get(g, {}).items(): use[i] *= k
        bsets[g, pi] = spal.battle_set(spr.pal(pi), use, fpals, fit=spal.battle_own(spr.pal_rgb(pi), use, spal.sheet_usage(spr, g, 1)))
        if g in spal.BATTLE_WHITE: bsets[g, pi] = spal.eye_white(bsets[g, pi], spr.pal(pi), spr.pal_rgb(pi), spal.sheet_usage(spr, g), *spal.BATTLE_WHITE[g])
    field_look = {}
    def look_of(g, pi):
        if (g, pi) not in field_look:
            if (g, pi) == silhouette:
                gp = 2
                dark = min(fpals[gp], key=lambda q: labdist(q, 0))
                field_look[g, pi] = (gp, [0] + [1 + fpals[gp].index(dark)] * 15)
            elif party14.get(g) == pi:
                field_look[g, pi] = (group_of[pi], fl['maps'][g])
            else:
                today = spal.look_map(pal_of(spr, g, pi), spal.sheet_usage(spr, g), fpals)
                fpal23 = {2: fpals[2], 3: fpals[3]}
                fs = npc_poses.get((g, pi))
                if (g, pi) in FIGHTERS: field_look[g, pi] = today
                elif fs:
                    look = npc_colour.joint(spr, disasm, g, pal_of(spr, g, pi), sorted(fs), today, fpal23, HEAD_WEIGHT)
                    field_look[g, pi] = npc_colour.field(spr, disasm, g, rgb_of(spr, g, pi), sorted(fs), look, fpal23)
                else: field_look[g, pi] = today
        return field_look[g, pi]
    def field_shown(g, pi):
        gp, m = look_of(g, pi)
        return [0] + [fpals[gp][m[i] - 1] for i in range(1, 16)]
    sheet_rows = []
    sheet_bytes = 0
    sheet_stats = []
    sheet_size, npc_tiles = {}, {}
    fighters = {g for g, _ in PARTY_SHEETS} | {'imp'}
    for gid, g in enumerate(gfx_names):
        if gid not in used_gfx:
            sheet_rows.append('    { 0, 0, { 0 }, 0, 0, 0 },')
            continue
        full = sheet_raw(disasm, gfx_names, gid, True)
        keep = len(sheet_raw(disasm, gfx_names, gid)) // 32
        if gid in ext_gfx: keep = min(len(full) // 32, max(keep, sheet_reach.get(gid, 0)))
        raw, skip = full[:keep * 32], 0
        if gid in riding_gfx and keep < RIDE_FIRST:
            raw += full[RIDE_FIRST * 32:RIDING_END]; skip = RIDE_FIRST - keep
        elif gid in riding_gfx:
            raw = full[:RIDING_END]
        palettes = sorted(sheet_pals.get(g, range(8)))
        t = esper if g == 'tritoch' and esper else md_tiles(raw)
        if g in fighters:
            sheet_bytes += len(t); sheet_size[gid] = len(t)
            c.append(arr('u8', '%s_sheet_%s' % (name, g), list(t), 32, '0x%02X'))
            sheet_rows.append('    { %d, %s_sheet_%s, { 0 }, 1, 0, %d },' % (len(raw) // 32, name, g, skip))
        else: npc_tiles[gid] = (bytes(t), skip); sheet_rows.append(None)
        sheet_stats.append(dict(id=gid, name=g, before=len(raw), after=len(t), palettes=palettes, riding=gid in riding_gfx))
        vprint('sheet %s: %d bytes, 4bpp' % (g, len(raw)))
    npc_sets = share_sets({k: v[0] for k, v in npc_tiles.items() if len(v[0]) >= NPC_PACK_MIN[1]})
    n3s = 0
    for gid, (t, skip) in npc_tiles.items():
        g = gfx_names[gid]
        data, n3, loc, fmt = t, 0, [0], 1
        if gid in npc_sets:
            d3, k = pack_sheet(t, npc_sets[gid])
            if len(d3) <= len(t) - NPC_PACK_MIN[0]: data, n3, loc, fmt = d3, k, [0] + list(npc_sets[gid]), 3
        sheet_bytes += len(data); sheet_size[gid] = len(data); n3s += n3
        c.append(arr('u8', '%s_sheet_%s' % (name, g), list(data), 32, '0x%02X'))
        sheet_rows[gid] = '    { %d, %s_sheet_%s, { %s }, %d, %d, %d },' % (len(t) // 32, name, g, ', '.join(map(str, loc)), fmt, n3, skip)
    vprint('NPC sheets: %d, %d KB -> %d KB (%d tiles at 3 bits, %d sets of colours)' % (len(npc_tiles),
        sum(len(v[0]) for v in npc_tiles.values()) // 1024, sum(sheet_size[k] for k in npc_tiles) // 1024, n3s, len(set(npc_sets.values()))))
    c.append('const SpriteSheet sprite_sheets[%d] = {\n%s\n};\n' % (len(gfx_names), '\n'.join(sheet_rows)))
    offs = [[o // 32 for o in row] for row in spr.offs]
    c.append(arr('u8', 'sprite_frames', [v for row in offs for v in row], 18, '%d', static=False))
    src = open(os.path.join(disasm, 'src/field/sprite_data.asm')).read()
    def tbl(label):
        vals = []
        for line in src.split(label + ':')[1].splitlines()[1:]:
            if '.byte' not in line:
                if vals:
                    break
                continue
            vals += [int(v, 16) for v in re.findall(r'\$([0-9a-f]{2})', line)]
        return vals[:128]
    c.append(arr('u8', 'sprite_top_flip', tbl('TopSpriteHFlip'), 16, '0x%02X', static=False))
    c.append(arr('u8', 'sprite_btm_flip', tbl('BtmSpriteHFlip'), 16, '0x%02X', static=False))
    allpal = []
    for i in range(len(spr.pal_files)):
        allpal += spr.pal(i)
    c.append(arr('u16', 'ff6_sprite_pals', allpal, 16, '0x%04X', static=False))
    raw = open(os.path.join(disasm, 'assets/gfx/vehicle.4bpp'), 'rb').read()
    cnt = Counter()
    for t in range(32):
        for row in decode_4bpp_tile(raw[t * 32:t * 32 + 32]):
            cnt.update(row)
    del cnt[0]
    veh_looks = [(0xFD, 11, spal.look_map(spr.pal(0x0b), cnt, fpals))]
    cnt = Counter()
    for b in CHOCO_PIECES:
        for t in (b, b + 1, b + 16, b + 17):
            for row in decode_4bpp_tile(raw[(t + 0x20) * 32:(t + 0x20) * 32 + 32]):
                cnt.update(row)
    del cnt[0]
    choco_use = Counter(cnt)
    assert spal.CHOCO_ODD not in cnt
    veh_looks.append((0xFE, 7, spal.light_dither(spr.pal_rgb(7), spal.look_map(spr.pal(7), cnt, fpals), spal.FIELD_SHOWN,
                                                spal.CHOCO_MIX, spal.CHOCO_ODD, near=(7,))))
    cnt = Counter()
    for t in range(0x80, 0xd0):
        for row in decode_4bpp_tile(raw[t * 32:t * 32 + 32]):
            cnt.update(row)
    del cnt[0]
    magitek_use = Counter(cnt)
    assert spal.ARMOR_ODD not in magitek_use
    veh_looks.append((0xFF, 7, spal.light_dither(spr.pal_rgb(7), spal.armor_look(spr.pal_rgb(7), cnt, fpals), spal.FIELD_SHOWN,
                                                spal.ARMOR_MIX, spal.ARMOR_ODD)))
    for gid, g in enumerate(gfx_names):
        if gid in used_gfx:
            for pi in sorted(sheet_pals.get(g, ())): look_of(g, pi)
    lrows = ['    { 0x%02X, %d, %d, { %s } },' % (gfx_names.index(g), pi, gp, nibbles(m))
             for (g, pi), (gp, m) in sorted(field_look.items(), key=lambda kv: (gfx_names.index(kv[0][0]), kv[0][1]))]
    for (mid, pi), shs in sorted(spec_use.items(), reverse=True):
        res, words, looks = results[map_ds[mid]], MAP_WORDS.get(mid, {}), {}
        for gp, ent in sorted(pal_pools(res, fpals).items()):
            cols = _npy.array([show(((w >> 1) & 7, (w >> 5) & 7, (w >> 9) & 7)) for _, w in ent], float)
            err, px, maps_ = 0, 0, {}
            for g in sorted(shs):
                pal16, use = special_look(spr, g, pi, mid)
                px += sum(use.values())
                m = [0] * 16
                for i, rgb in enumerate(pal16):
                    if not i: continue
                    d2 = cie94_sq(_npy.asarray(rgb, float), cols)
                    w = words.get(tuple(v >> 3 for v in rgb)) if gp < 2 else None
                    j = [q for _, q in ent].index(w) if w in [q for _, q in ent] else int(d2.argmin())
                    m[i] = ent[j][0]
                    err += use.get(i, 0) * float(d2[j]) ** .5
                maps_[g] = m
            looks[gp] = (err / max(1, px), maps_)
        best = min(looks, key=lambda q: (looks[q][0], -q))
        baked = [g for g in shs if (g, mid) in BAKED]
        if baked: best = iced[mid][2]
        vprint('special sprites, map 0x%03x palette %d (%s): %s -> PAL%d' % (mid, pi, ', '.join(sorted(shs)),
               ' '.join('PAL%d %.1f' % (q, looks[q][0]) for q in sorted(looks)), best))
        if best < 2 or baked:
            for g in sorted(shs):
                lrows.insert(0, '    { 0x%02X, %d, %d, { %s }, 0x%03X },' % (gfx_names.index(g), pi, best, nibbles(looks[best][1][g]), mid))
    if esper:
        irows = []
        for mid in scenes:
            t, gp = iced[mid][3:]
            c.append(arr('u8', 'esper_ice_%02x' % mid, list(t), 32, '0x%02X'))
            irows.append('{ 0x%02X, %d, esper_ice_%02x }' % (mid, gp, mid))
        c.append('const EsperIce esper_ices[%d] = { %s };\n' % (len(irows), ', '.join(irows)))
    lamps, lamp_pics = [], {}
    for mid in sorted(LAMP_MAPS & set(map_ds)):
        m = d.load(mid)
        t, gp, pick, e = lamp.sprite(m, {3: spal.FIELD_SHOWN[3]})
        if t not in lamp_pics:
            lamp_pics[t] = 'lamp_pic%d' % len(lamp_pics)
            c.append(arr('u8', lamp_pics[t], list(t), 32, '0x%02X'))
        at = lamp.centres(m)
        c.append(arr('s16', 'lamp_at_%02x' % mid, [v for p in at for v in p], 16, '%d'))
        lamps.append('{ 0x%02X, %d, %d, %s, lamp_at_%02x }' % (mid, gp, len(at), lamp_pics[t], mid))
        vprint('lamps, map 0x%03x: %d, PAL%d, entries %s, mean error %.1f' % (mid, len(at), gp, pick, e))
    c.append('const LampMap lamp_maps[%d] = { %s };\n' % (len(lamps) + 1, ', '.join(lamps + ['{ 0xFFFF, 0, 0, 0, 0 }'])))
    lrows += ['    { 0x%02X, %d, %d, { %s } },' % (g, pi, gp, nibbles(m)) for g, pi, (gp, m) in veh_looks]
    c.append('const FieldLook field_looks[%d] = {\n%s\n};\n' % (len(lrows), '\n'.join(lrows)))
    prows = []
    for pi in range(len(spr.pal_files)):
        gp, m = spal.look_map(spr.pal(pi), None, fpals)
        prows.append('    { 0xFF, %d, %d, { %s } },' % (pi, gp, nibbles(m)))
    c.append('const FieldLook field_pal_looks[%d] = {\n%s\n};\n' % (len(prows), '\n'.join(prows)))
    c.append(arr('u16', 'field_spr_pal', [0] + spal.FIELD_SHOWN[2] + [0] + spal.FIELD_SHOWN[3], 16, '0x%03X', static=False))
    mp = open(os.path.join(disasm, 'src/btlgfx/sprite_data.asm')).read().split('MagitekPal:')[1].split(';')[0]
    magitek_pal = [bgr555_to_rgb(int(v, 16)) for v in re.findall(r'\$([0-9a-f]{4})', mp)]
    assert len(magitek_pal) == 12 and max(magitek_use) < 12
    magitek_pal += [(0, 0, 0)] * 4
    brows = []
    for g, pi in PARTY_SHEETS + [('imp', 0), (0xFE, 7), (0xFF, 7)]:
        if g == 0xFE: cols, m16, rep, own = spal.battle_set(spr.pal(7), choco_use, fpals); gid = g
        elif g == 0xFF: cols, m16, rep, own = spal.battle_set(None, magitek_use, fpals, fit=spal.armor_battle(magitek_pal, magitek_use)); gid = g
        else: (cols, m16, rep, own), gid = bsets[g, pi], gfx_names.index(g)
        src16, use16 = (magitek_pal, magitek_use) if g == 0xFF else (spr.pal_rgb(7), choco_use) if g == 0xFE else (spr.pal_rgb(pi), spal.sheet_usage(spr, g))
        if g == 0xFE:
            assert [m16[v] for v in (1, 6, 7, 11, 12, 13, 15)] == [1, 2, 3, 4, 5, 6, 7], m16
            m16[spal.CHOCO_ODD] = m16[spal.CHOCO_MIX]
            cols = [0x222, 0x4AC, 0x8CE, 0x246, 0x48E, 0xCEE, 0xC42]
        if g != 0xFF and g not in spal.BATTLE_WHITE: cols = spal.refit_battle((cols, m16, rep, own), src16, use16)[0]
        brows.append('    { 0x%02X, %d, %d, { %s }, { %s }, { %s } },' % (gid, pi, own, ', '.join('0x%03X' % v for v in cols),
                                                             nibbles(m16), ', '.join(map(str, rep))))
        vprint('battle set %s/%d: %s, outline on %d, skin on %d%s' % (g, pi, ' '.join('%03X' % v for v in cols), m16[1], m16[6],
                                                                     ['', ', skin own', ', second skin own', ', both skins own'][own]))
    c.append('const BattleSet battle_sets[%d] = {\n%s\n};\n' % (len(brows), '\n'.join(brows)))
    for n in sorted(fl['err'], key=fl['err'].get):
        vprint('field colours %s: %s in PAL%d, error %.5f' % (n, ' '.join('%03X' % fpals[group_of[party14[n]]][e - 1]
                                                             for e in sorted(set(fl['maps'][n][1:]))),
                                                             group_of[party14[n]], fl['err'][n]))
    vprint('field looks: %d sheet + palette maps, %d vehicles' % (len(field_look), len(veh_looks)))
    vehicle_rows = []
    def vehicle_sheet(name, tiles, odd={}):
        c.append(arr('u8', 'vehicle_' + name, list(vehicle_tiles(tiles, odd)), 32, '0x%02X'))
        return '    { %d, vehicle_%s, { 0 }, 1 },' % (len(tiles) // 32, name)
    for vi, (g, pieces) in enumerate((
            ('chocobo', CHOCO_PIECES), ('magitek', list(range(0x60, 0x70, 2)) +
             list(range(0x80, 0x90, 2)) + list(range(0xa0, 0xb0, 2))))):
        tiles = b''.join(raw[(b + 0x20 + q) * 32:(b + 0x20 + q + 1) * 32]
                         for b in pieces for q in (0, 16, 1, 17))
        odd = {spal.ARMOR_MIX: spal.ARMOR_ODD} if g == 'magitek' else {spal.CHOCO_MIX: spal.CHOCO_ODD}
        vehicle_rows.append(vehicle_sheet(g, tiles, odd))
    def piece(w):
        b, px = (w & 0x1ff) - 0x140, [[0] * 16 for _ in range(16)]
        for qy in (0, 1):
            for qx in (0, 1):
                t = b + qy * 16 + qx + 0x20
                for y, row in enumerate(decode_4bpp_tile(raw[t * 32:t * 32 + 32])):
                    px[qy * 8 + y][qx * 8:qx * 8 + 8] = row
        return [r[::-1] for r in px] if w & 0x4000 else px
    def frame(dirn, k):
        if dirn == 0:
            hx, hy = (0, 1, 0, -1)[k], (7, 8, 7, 8)[k]
            ps = [(8 + hx, hy, 0x2f40), (8, 0, (0x2f42, 0x2f46, 0x2f42, 0x6f46)[k]), (8, 16, (0x2f44, 0x2f48, 0x2f44, 0x6f48)[k])]
        elif dirn == 1:
            tx, ty = (0, 1, 0, -1)[k], (9, 10, 9, 10)[k]
            ps = [(8 + tx, ty, (0x2f4a, 0x6f4a, 0x2f4a, 0x6f4a)[k]), (8, 0, (0x2f4c, 0x2f60, 0x2f4c, 0x6f60)[k]),
                  (8, 16, (0x2f4e, 0x2f62, 0x2f4e, 0x6f62)[k])]
        else:
            ps = [(16, 0, (0x2f68, 0x2f80, 0x2f68, 0x2f88)[k]), (16, 16, (0x2f6a, 0x2f82, 0x2f6a, 0x2f8a)[k]),
                  (0, 16, (0x2f66, 0x2f6e, 0x2f66, 0x2f86)[k]), (0, 0, (0x2f64, 0x2f6c, 0x2f64, 0x2f84)[k])]
        cv = [[0] * 32 for _ in range(32)]
        for x0, y0, w in reversed(ps):
            for y, row in enumerate(piece(w)):
                for x, v in enumerate(row):
                    if v and 0 <= y0 + y < 32 and 0 <= x0 + x < 32: cv[y0 + y][x0 + x] = v
        return [[cv[y * 4 // 3][x * 4 // 3] for x in range(24)] for y in range(24)]
    def snes4(px):
        o = bytearray(32)
        for y in range(8):
            for x in range(8):
                v, bit = px[y][x], 0x80 >> x
                if v & 1: o[y * 2] |= bit
                if v & 2: o[y * 2 + 1] |= bit
                if v & 4: o[16 + y * 2] |= bit
                if v & 8: o[16 + y * 2 + 1] |= bit
        return bytes(o)
    wtiles = b''
    for dirn in range(3):
        for k in (0, 1, 3):
            f = frame(dirn, k)
            for cx in range(3):
                for cy in range(3):
                    wtiles += snes4([row[cx * 8:cx * 8 + 8] for row in f[cy * 8:cy * 8 + 8]])
    vehicle_rows.append(vehicle_sheet('world_choco', wtiles))
    rtiles = b''.join(raw[(b + q) * 32:(b + q + 1) * 32] for b in range(0, 16, 2) for q in (0, 16, 1, 17))
    vehicle_rows.append(vehicle_sheet('raft', rtiles))
    c.append('const SpriteSheet vehicle_sheets[4] = {\n%s\n};\n' % '\n'.join(vehicle_rows))
    c.append(arr('u8', 'init_npc_switches', list(rom.read(0xC0E0A0, 0x80)), 16, '0x%02X', static=False))
    h = [HEADER, '#define GAME_NMAPS %d' % len(maps),
         '#define TILE_BLOCK %d' % TILE_BLOCK,
         '#define MAP_FONT_REL %d' % MAP_FONT_REL,
         '#define MAX_MAP_CELLS %d' % maxcells,
         '#define ANIM_RAW_MAX %d' % ANIM_RAW_MAX,
         '#define ANIM_PIECE %d' % ANIM_PIECE,
         '#define NUM_SPRITE_GFX %d' % len(gfx_names),
         '#define NUM_SPRITE_PALS %d' % len(spr.pal_files),
         '#define VEHICLE_CHOCO 0', '#define VEHICLE_MAGITEK 1', '#define VEHICLE_WORLD_CHOCO 2', '#define VEHICLE_RAFT 3',
         '#define DEMO_END_MAP %d' % (content.DEMO_END[0] if content.DEMO_END else 0x1ff),
         '#define DEMO_END_ON_LOAD %d'
         % ({'load': 1, 'control': 2}.get(content.DEMO_END[1], 0) if content.DEMO_END else 0),
         ] + (['#define CONTENT_DEMO 1']
              if content.DEMO else []) + [
         'extern const AreaMap game_maps[];',
         'extern const u16 game_area_titles[];',
         '',
         '',
         'extern const u16 *const fmt_tabs[][2];',
    ] + ['extern const u16 fmt_pool_p%d[], fmt_ids_p%d[], fmt_dirs_p%d[]; extern const u8 map_tiles_lz_p%d[]; extern const u32 anim_pool_p%d[]; extern const u8 tile_dict_p%d[];' % (q, q, q, q, q, q)
         for q in range(PAGE_FIRST, PAGE_LAST + 1)] + [
         'extern const u8 *const game_texts[];',
         'extern const SpriteSheet sprite_sheets[];',
         'extern const u8 sprite_frames[];',
         'extern const u8 sprite_top_flip[128], sprite_btm_flip[128];',
         'extern const u16 ff6_sprite_pals[];',
         'extern const SpriteSheet vehicle_sheets[4];',
         '#define ESPER_ICE_TILES %d' % esper_ice.ICE_TILES,
         '#define ESPER_ICE_DX %d' % esper_ice.ICE_DX,
         '#define ESPER_ICE_DY %d' % esper_ice.ICE_DY,
         'typedef struct { u16 map, pal; const u8 *tiles; } EsperIce;',
         '',
         '#define ESPER_ICES %d' % len(scenes if esper else ()),
         'extern const EsperIce esper_ices[];',
         '#define LAMP_TILES %d' % lamp.TILES,
         'typedef struct { u16 map, pal, n; const u8 *tiles; const s16 *at; } LampMap;',
         'extern const LampMap lamp_maps[];',
         '#define ESPER_ICE_GFX 0x%02X' % gfx_names.index('tritoch'),
         '',
         '',
         '',
         '',
         'typedef struct { u8 gfx, pal, own; u16 col[7]; u8 map[8]; u8 rep[7]; } BattleSet;',
         '#define NUM_BATTLE_SETS %d' % (len(PARTY_SHEETS) + 3),
         'extern const BattleSet battle_sets[];',
         '#define NUM_FIELD_LOOKS %d' % (len(lrows)),
         '#define NUM_FIELD_PAL_LOOKS %d' % (len(prows)),
         'extern const FieldLook field_looks[];',
         'extern const FieldLook field_pal_looks[];',
         'extern const u16 field_spr_pal[32];',
         '',
         'static inline s16 game_map_index(u16 id) {',
         '    static const s16 tbl[%d] = { %s };' % (max(maps) + 1, ', '.join(str(index.get(i, -1)) for i in range(max(maps) + 1))),
         '    return id < %d ? tbl[id] : -1;' % (max(maps) + 1),
         '}']
    import tilelz
    anim_bytes = {v: k for k, v in anim_pool.items()}
    pnon = dict(psize)
    pool_dss = {o: [k for k in ds_pool if ds_pool[k] == o] for o in psize}
    pfix, ppk = {o: psize[o] + sum(parr[o].values()) + baker.page_bytes(pool_dss[o]) for o in psize}, {}
    from concurrent.futures import ThreadPoolExecutor

    family_blocks = {f: [b for o in sorted(pool_family) if pool_family[o] == f for b in pool_blocks[o]] for f in set(pool_family.values())}
    alone = {o: int(TILES_ALONE * sum(map(len, {tile_blocks[b] for b in (family_blocks[o] if o in family_blocks else pool_blocks[o])})))
             if o in family_blocks or o not in pool_family else 0 for o in pool_blocks}
    for o in pool_blocks:
        ppk[o] = alone[o] + 8 * len(pool_fmt[o]) + 2 * sum(len(fmt_arrs[nm][1]) for nm in pool_tabs[o]) + sum(len(anim_bytes[f]) // (2 if anim_pieces(anim_bytes[f]) else 1) for f in pool_anim[o])
        psize[o] = pfix[o] + ppk[o]
    def build_page(pools):
        blocks = [b for o in pools for b in pool_blocks[o]]
        frames = sorted(set().union(*(pool_anim[o] for o in pools)))
        raw = [f for f in frames if not anim_pieces(anim_bytes[f])]
        words, at = overlap_frames([anim_bytes[f] for f in raw])
        pieces = list(dict.fromkeys(b for f in frames for b in anim_pieces(anim_bytes[f])))
        dic, lz, offs = tilelz.pack_group([tile_blocks[b] for b in blocks] + pieces)
        offs, az_at = offs[:len(blocks)], offs[len(blocks):]
        tabs = [nm for o in pools for nm in pool_tabs[o]]
        blks = blockpack.pack({nm: fmt_arrs[nm][1] for nm in tabs})
        arrs = {}
        for o in pools: arrs.update(parr[o])
        size = (sum(pnon[o] for o in pools) + sum(arrs.values()) + len(dic) + len(lz) + 4 * len(words) + blockpack.size(blks)
                + baker.page_bytes([k for o in pools for k in pool_dss[o]]))
        return dict(blocks=blocks, dic=dic, lz=lz, offs=offs, frames=frames, words=words, at=dict(zip(raw, at)), az_at=dict(zip(pieces, az_at)), blks=blks, size=size)
    FIT = 0.80
    while True:
        est = {o: pfix[o] + int(FIT * ppk[o]) for o in psize}
        pages = {p: [] for p in range(PAGE_FIRST, PAGE_LAST + 1)}
        used = dict.fromkeys(pages, 0)
        page_of = {}
        units = {}
        for o in est: units.setdefault(pool_family.get(o, o), []).append(o)
        size_of = {u: sum(est[o] for o in v) for u, v in units.items()}
        for o in sorted(units, key=lambda o: (-size_of[o], o)):
            p = next((p for p in pages if used[p] + size_of[o] <= PAGE_SIZE - PAGE_MARGIN), None)
            if p is None:
                if FIT < 1:
                    break
                sys.exit('pool %d (%d KB) fits in no page: pages %s' % (o, size_of[o] // 1024,
                         ', '.join('%d %d KB' % (q, used[q] // 1024) for q in pages)))
            pages[p] += sorted(units[o]); used[p] += size_of[o]
            for q in units[o]: page_of[q] = p
        else:
            with ThreadPoolExecutor(4) as ex:
                todo = [p for p, pools in pages.items() if pools]
                built = dict(zip(todo, ex.map(lambda p: build_page(pages[p]), todo)))
            over = [p for p in built if built[p]['size'] > PAGE_SIZE - PAGE_MARGIN]
            if not over or FIT >= 1:
                break
            vprint('pages at FIT %.2f: page %s over (%s KB built); again' % (
                FIT, ', '.join(map(str, over)), ', '.join('%d' % (built[p]['size'] // 1024) for p in over)))
        FIT = min(1.0, FIT + 0.05)
    for p in pages:
        used[p] = built[p]['size'] if p in built else 0
    rows = [re.sub(r'@PP(\d+)@', lambda mo: str(page_of[int(mo.group(1))]), r) for r in rows]
    import rain as rainmod
    rain_word = {}
    for mid in maps:
        if not rainmod.has_rain(d, mid): continue
        res = results[map_ds[mid]]
        lines = {ln: [(j, res['cram'][ln * 16 + j]) for j in range(1, 16) if j - 1 < len(res['pals'][ln])
                      and not res['pals'][ln][j - 1] & ANIM_TAG] for ln in range(len(res['pal_used']))}
        lines[2] = list(enumerate(spal.FIELD_SHOWN[2], 1)); lines[3] = list(enumerate(spal.FIELD_SHOWN[3], 1))
        rain_word[mid] = rainmod.look(rainmod.targets(d, mid), lines, labdist)
        vprint('rain: map 0x%03x 0x%04X' % (mid, rain_word[mid]))
    tb_at, ap_at, az_at, fmt_at = {}, {}, {}, {}
    for p, pools in pages.items():
        if not pools:
            continue
        S = '__attribute__((aligned(2), section(".page%d")))' % p
        b = built[p]
        tb_at.update(zip(b['blocks'], b['offs']))
        packed[1] += len(b['dic']) + len(b['lz'])
        c.append(arr('u8', 'tile_dict_p%d' % p, list(b['dic']), 32, '0x%02X', static=False).replace('__attribute__((aligned(2)))', S))
        c.append(arr('u8', 'map_tiles_lz_p%d' % p, list(b['lz']), 32, '0x%02X', static=False).replace('__attribute__((aligned(2)))', S))
        for o in pools:
            for f in pool_anim[o]:
                if f in b['at']: ap_at[(o, f)] = b['at'][f]
                for j, q in enumerate(anim_pieces(anim_bytes[f])): az_at[(o, f, j)] = b['az_at'][q]
        c.append(arr('u32', 'anim_pool_p%d' % p, b['words'] or [0], 8, '0x%08X', static=False).replace('__attribute__((aligned(2)))', S))
        vprint('page %d: animation frames %d bytes raw; tiles and the other frames %d + dictionary %d' % (p, 4 * len(b['words']), len(b['lz']), len(b['dic'])))
        total += 4 * len(b['words'])
        k = b['blks']
        fmt_at.update((nm, (p, v)) for nm, v in k['at'].items())
        for nm, t in (('fmt_dirs', 'dirs'), ('fmt_ids', 'ids'), ('fmt_pool', 'words')):
            c.append(arr('u16', '%s_p%d' % (nm, p), k[t], static=False).replace('__attribute__((aligned(2)))', S))
        vprint('page %d: %d pools, %d KB built (FIT %.2f; %d KB estimated); tiles %d KB, metatiles %d bytes, %d animation frames' % (
            p, len(pools), b['size'] // 1024, FIT, used[p] // 1024, len(b['lz']) // 1024, blockpack.size(k), len(b['frames'])))
    ovl_texts = baker.emit_pages(c, {p: [k for o in pools for k in pool_dss[o]] for p, pools in pages.items() if pools})
    c.append('const u8 *const ovl_page_pool[%d] = { %s };\n' % (PAGE_LAST + 1, ', '.join(
        'ovl_pool_p%d' % q if pages.get(q) else '0' for q in range(PAGE_LAST + 1))))
    c.append('const u8 *const tile_dicts[%d] = { %s };\n' % (PAGE_LAST + 1, ', '.join(
        'tile_dict_p%d' % q if pages.get(q) else '0' for q in range(PAGE_LAST + 1))))
    c.append('const u16 *const fmt_tabs[%d][2] = { %s };\n' % (PAGE_LAST + 1, ', '.join(
        '{ fmt_pool_p%d, fmt_ids_p%d }' % (q, q) if pages.get(q) else '{ 0, 0 }' for q in range(PAGE_LAST + 1))))
    c.append('const u16 *const ovl_page_rec[%d] = { %s };\n' % (PAGE_LAST + 1, ', '.join(
        'ovl_rec_p%d' % q if pages.get(q) else '0' for q in range(PAGE_LAST + 1))))
    out_c = []
    for x in c:
        if x.startswith('@OVLENT '):
            x = ovl_texts[x[8:x.index('@', 8)]]
        if x.startswith('@FMTARR '):
            nm = x[8:x.index('@', 8)]
            x = '#define %s (fmt_dirs_p%d + %d)\n' % ((nm,) + fmt_at[nm])
        if '@' in x:
            x = re.sub(r'@SEC(\d+)@', lambda mo: '".page%d"' % page_of[int(mo.group(1))], x)
            x = re.sub(r'@PP(\d+)@', lambda mo: str(page_of[int(mo.group(1))]), x)
            x = re.sub(r'@RN(\d+)@', lambda mo: '0x%04X' % rain_word.get(int(mo.group(1)), 0), x)
            x = re.sub(r'@TB(\d+)@', lambda mo: str(tb_at[int(mo.group(1))]), x)
            x = re.sub(r'@AZ(\d+)_(\d+)_(\d+)@', lambda mo: str(az_at[tuple(map(int, mo.groups()))]), x)
            x = re.sub(r'@AP(\d+)_(\d+)@', lambda mo: str(ap_at[(int(mo.group(1)), int(mo.group(2)))]), x)
        out_c.append(x)
    c = out_c
    vprint('animation frames: %d distinct' % len(anim_pool))
    text, saved = dedupe('\n'.join(c), hoist_pages=True)
    vprint('%s_area.c: %d bytes of identical arrays shared' % (name, saved))
    open(os.path.join(out, name + '_area.c'), 'w').write(text)
    open(os.path.join(out, name + '_area.h'), 'w').write('\n'.join(h) + '\n')
    vprint('%d maps, %d data sets, %d KB of map tiles, %d KB of sprite sheets' % (
        len(maps), len(datasets), total // 1024, sheet_bytes // 1024))
    vprint('packed: tiles and layer maps %d KB -> %d KB' % (packed[0] // 1024, packed[1] // 1024))
    if os.environ.get('FF6_DUMP'):
        import pickle
        pickle.dump(dict(pools=dump_pools, maps=dump_map, fmts={i: results[i]['fmts'] for i in results},
                         ds_pool=ds_pool, page_of=page_of, psize=psize, gfx_names=gfx_names, sheet_size=sheet_size,
                         party=[gfx_names.index(g) for g, _ in PARTY_SHEETS], used_gfx=sorted(used_gfx),
                         gfx_map={k: sorted(v) for k, v in tr.gfx_map.items()}, loads=dict(tr.loads),
                         ovl_pool=bytes(baker.pool), ovl_rec=list(baker.rec), ovl_ents=baker.dump_ents),
                    open(os.environ['FF6_DUMP'], 'wb'))
        vprint('dump ->', os.environ['FF6_DUMP'])
    for maps_, n, lim in OVER_BUDGET:
        print('OVER the map tile budget: maps %s, %d tiles of %d' % (maps_, n, lim))
    return dict(sheets=sheet_stats, vehicles=[])
def map_palette(spr, items):
    import ui
    fixed = [spr.pal(2)[1], spr.pal(2)[2]] + list(ui.ui_colors(spr.disasm).values())
    weights = Counter()
    for gfx, pal, w in items:
        for i, k in spr.usage(gfx).items():
            weights[pal[i]] += k * w
    char_pals = [spr.pal(i) for i in range(5)]
    skin = Counter()
    for gfx, pal, w in items:
        if gfx not in NOT_CHARS and pal in char_pals and pal[6] in weights and pal[6] not in fixed:
            skin[pal[6]] += w
    extra = [c for c, _ in skin.most_common(1)]
    keep = len(extra)
    cands = sorted(c for c in weights if c not in fixed)
    def err(extra):
        pool = fixed + extra
        return sum(w * min(pdist(c, q) for q in pool) for c, w in weights.items())
    while len(extra) < PARTY_OWN:
        rest = [c for c in cands if c not in extra]
        if not rest:
            break
        best = min(rest, key=lambda c: err(extra + [c]))
        if err(extra + [best]) >= err(extra):
            break
        extra.append(best)
    improved = True
    while improved:
        improved = False
        e0 = err(extra)
        for i in range(keep, len(extra)):
            for c in cands:
                if c in extra:
                    continue
                trial = extra[:i] + [c] + extra[i + 1:]
                e = err(trial)
                if e < e0:
                    extra, e0, improved = trial, e, True
    total = sum(weights.values()) or 1
    return extra + [0] * (PARTY_OWN - len(extra)), err(extra) / total
def map_palette_items(spr, items, disasm):
    real = [(g, p, w) for g, p, w in items if g != '__vehicle__']
    veh = [(p, w) for g, p, w in items if g == '__vehicle__']
    if veh:
        raw = open(os.path.join(disasm, 'assets/gfx/vehicle.4bpp'), 'rb').read()
        cnt = Counter()
        for t in range(0x80, 0xd0):
            for row in decode_4bpp_tile(raw[t * 32:t * 32 + 32]):
                cnt.update(row)
        del cnt[0]
        spr._px[('__vehicle__', None)] = None
        spr_usage = spr.usage
        def usage(gfx, frames=None, _orig=spr_usage):
            return cnt if gfx == '__vehicle__' else _orig(gfx, frames)
        spr.usage = usage
        try:
            return map_palette(spr, real + [('__vehicle__', p, w) for p, w in veh])
        finally:
            spr.usage = spr_usage
    return map_palette(spr, real)
if __name__ == '__main__':
    main(*sys.argv[1:4])
