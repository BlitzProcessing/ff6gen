import os, re, sys
sys.path.insert(0, os.path.dirname(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'gfx'))
from collections import Counter
from snesgfx import decode_4bpp_tile, pack_md_tile, bgr555_to_rgb, rgb_to_md
import colorconv as cc
def sprite_pal(rgbs):
    with cc.even_steps():
        out = [cc.md_word(g) for g in cc.convert(rgbs[3:])]
        return [cc.md_word(cc.nearest(c)) for c in rgbs[:3]] + out
from sprites import frame_offsets, WALK_FRAMES
from convert import cdist
from ui import ui_colors

class Sprites:
    def __init__(self, disasm):
        self.disasm = disasm
        self.offs = frame_offsets(disasm)
        self._px = {}
        src = open(os.path.join(disasm, 'src/gfx/map_sprite_pal.asm')).read()
        self.pal_files = re.findall(r'map_sprite_pal/(\w+)\.pal', src)
    def pal(self, i):
        p = open(os.path.join(self.disasm, 'assets/gfx/map_sprite_pal', self.pal_files[i] + '.pal'), 'rb').read()
        return sprite_pal([bgr555_to_rgb(int.from_bytes(p[j:j + 2], 'little')) for j in range(0, 32, 2)])
    def pal_rgb(self, i):
        p = open(os.path.join(self.disasm, 'assets/gfx/map_sprite_pal', self.pal_files[i] + '.pal'), 'rb').read()
        return [bgr555_to_rgb(int.from_bytes(p[j:j + 2], 'little')) for j in range(0, 32, 2)]
    def pixels(self, gfx, frames=None):

        frames = tuple(frames or range(WALK_FRAMES))
        if (gfx, frames) not in self._px:
            g = open(os.path.join(self.disasm, 'assets/gfx/map_sprite_gfx', gfx + '.4bpp'), 'rb').read()
            g += bytes(0x2000)
            self._px[gfx, frames] = [decode_4bpp_tile(g[self.offs[f][i]:self.offs[f][i] + 32])
                                     for f in frames for i in (0, 2, 1, 3, 4, 5)]
        return self._px[gfx, frames]
    def usage(self, gfx, frames=None):
        c = Counter()
        for t in self.pixels(gfx, frames):
            for row in t:
                c.update(row)
        del c[0]
        return c
def map_palette(spr, npcs, terra=2):
    tp = spr.pal(terra)
    ui = ui_colors(spr.disasm)
    used = set(spr.usage('terra'))
    free = [i for i in range(1, 16) if i not in used and i not in ui]
    fixed = [tp[i] for i in sorted(used)] + list(ui.values())
    weights = Counter()
    for n in npcs:
        p = spr.pal(n['pal'])
        for i, k in spr.usage(n['gfx'], npc_frames(n)).items():
            weights[p[i]] += k
    cands = sorted(weights)
    def err(extra):
        pool = fixed + extra
        return sum(w * min(cdist(c, q) for q in pool) for c, w in weights.items())
    extra = []
    for _ in free:
        if not cands:
            break
        best = min((c for c in cands if c not in extra), key=lambda c: err(extra + [c]), default=None)
        if best is None or err(extra + [best]) == err(extra):
            break
        extra.append(best)
    improved = True
    while improved:
        improved = False
        e0 = err(extra)
        for i in range(len(extra)):
            for c in cands:
                if c in extra:
                    continue
                trial = extra[:i] + [c] + extra[i + 1:]
                if err(trial) < e0:
                    extra, e0, improved = trial, err(trial), True
    out = list(tp)
    for i, c in ui.items():
        out[i] = c
    for i, c in zip(free, extra):
        out[i] = c
    for i in free[len(extra):]:
        out[i] = 0
    out[0] = 0
    total = sum(weights.values()) or 1
    return out, err(extra) / total
def sheet_tiles(spr, gfx, pal, cram, frames=None):
    p = spr.pal(pal)
    remap = [0] + [min(range(1, 16), key=lambda j: (cdist(p[i], cram[j]), j)) for i in range(1, 16)]
    return b''.join(pack_md_tile([[remap[v] for v in row] for row in t]) for t in spr.pixels(gfx, frames))
ANIM_BASE = {'NONE': 0, 'SPECIAL': 0x32, 'KNOCKED_OUT': 0x28}
ANIM_STEPS = {'ONE_FRAME': 1, 'H_FLIP': 1, 'TWO_FRAMES': 2, 'FOUR_FRAMES': 4}
ANIM_TYPE = {'ONE_FRAME': 0, 'H_FLIP': 1, 'TWO_FRAMES': 2, 'FOUR_FRAMES': 3}
def npc_frames(n):
    if n['anim_frame'] == 'DEFAULT':
        return None
    f = [ANIM_BASE[n['anim_frame']] + k for k in range(ANIM_STEPS[n['anim_type']])]
    return f + [f[-1]] * (WALK_FRAMES - len(f))
