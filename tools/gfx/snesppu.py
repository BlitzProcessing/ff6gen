import functools
import numpy as np
def cgram_rgb(cgram):
    w = np.array(cgram, np.uint32)
    return np.stack([(w >> s & 31) * 255 // 31 for s in (0, 5, 10)], -1).astype(np.uint8)

@functools.lru_cache(4096)
def _tile(vram, word, bpp):
    t = np.zeros((8, 8), np.uint8)
    for p in range(0, bpp, 2):
        a = (word + p * 4) * 2 & 0xffff
        rows = np.frombuffer(bytes(vram[a:a + 16]).ljust(16, b'\0'), np.uint8)
        lo, hi = rows[0::2], rows[1::2]
        for x in range(8):
            bit = 7 - x
            t[:, x] |= ((lo >> bit & 1) << p | (hi >> bit & 1) << (p + 1)).astype(np.uint8)
    t.setflags(write=False)
    return t
@functools.lru_cache(16)
def _tileset(vram, nba, bpp):
    vr = np.frombuffer(vram, np.uint8)
    words = nba + np.arange(1024) * bpp * 4
    out = np.zeros((1024, 8, 8), np.uint8)
    bit = 7 - np.arange(8)
    for p in range(0, bpp, 2):
        a = (words + p * 4) * 2 & 0xffff
        lo_i = a[:, None] + 2 * np.arange(8)[None, :]
        lo = np.where(lo_i < 0x10000, vr[lo_i & 0xffff], 0)
        hi = np.where(lo_i + 1 < 0x10000, vr[lo_i + 1 & 0xffff], 0)
        out |= ((lo[:, :, None] >> bit & 1) << p | (hi[:, :, None] >> bit & 1) << (p + 1)).astype(np.uint8)
    out.setflags(write=False)
    return out
class PPU:
    def __init__(self, vram, cgram, oam=None, w=256, h=224):
        self.vram, self.cgram, self.oam = vram, list(cgram), oam
        self.w, self.h = w, h
        self.bgmode = 1
        self.sc = [0, 0, 0, 0]
        self.nba = [0, 0, 0, 0]
        self.hofs = [np.zeros(h, int) for _ in range(4)]
        self.vofs = [np.zeros(h, int) for _ in range(4)]
        self.objsel = 0
        self.tm, self.ts = 0x1f, 0
        self.cgswsel, self.cgadsub, self.fixed = 0, 0, (0, 0, 0)
    def tile(self, word, bpp):
        return _tile(bytes(self.vram), word, bpp)
    def tileset(self, nba, bpp):
        return _tileset(bytes(self.vram), nba, bpp)
    def bg(self, n, bpp):

        base, size = (self.sc[n] & 0xfc) << 8, self.sc[n] & 3
        mw, mh = (64 if size & 1 else 32), (64 if size & 2 else 32)
        vr = np.frombuffer(bytes(self.vram), np.uint8)
        yy = ((np.arange(self.h) + 1 + np.asarray(self.vofs[n])) % (mh * 8))[:, None]
        xx = (np.arange(self.w)[None, :] + np.asarray(self.hofs[n])[:, None]) % (mw * 8)
        tx, ty = xx >> 3, yy >> 3
        scr = (tx >> 5) + ((ty >> 5) * 2 if mw == 64 else ty >> 5)
        a = base + scr * 0x400 + (ty & 31) * 32 + (tx & 31)
        e = vr[a * 2 & 0xffff].astype(np.int32) | vr[a * 2 + 1 & 0xffff].astype(np.int32) << 8
        px = np.where(e & 0x4000, 7 - (xx & 7), xx & 7)
        py = np.where(e & 0x8000, 7 - (yy & 7), np.broadcast_to(yy & 7, e.shape))
        c = self.tileset(self.nba[n], bpp)[e & 0x3ff, py, px].astype(np.int32)
        col = np.where(c != 0, (e >> 10 & 7) * (1 << bpp) + c if bpp != 8 else c, 0)
        pri = np.where(c != 0, e >> 13 & 1, 0).astype(np.uint8)
        return col, pri
    def sprites(self):
        col = np.zeros((self.h, self.w), np.int32)
        pri = np.zeros((self.h, self.w), np.uint8)
        if self.oam is None: return col, pri
        sizes = [((8, 8), (16, 16)), ((8, 8), (32, 32)), ((8, 8), (64, 64)), ((16, 16), (32, 32)),
                 ((16, 16), (64, 64)), ((32, 32), (64, 64))][self.objsel >> 5]
        base = (self.objsel & 7) << 13
        gap = ((self.objsel >> 3 & 3) + 1) << 12
        for i in range(127, -1, -1):
            x, y, t, a = self.oam[i * 4:i * 4 + 4]
            hi = self.oam[512 + i // 4] >> (i % 4 * 2) & 3
            x |= (hi & 1) << 8
            if x >= 256: x -= 512
            sw, sh = sizes[hi >> 1 & 1]
            sy, sx = (y + np.arange(sh)) & 0xff, x + np.arange(sw)
            ky, kx = np.nonzero(sy < self.h)[0], np.nonzero((sx >= 0) & (sx < self.w))[0]
            if not len(ky) or not len(kx): continue
            tl = lambda cy, cx: self.tile(base + (((t + cx) & 0x0f) | ((t >> 4) + cy & 0x0f) << 4) * 16 + (a & 1) * gap & 0x7fff, 4)
            c = np.block([[tl(cy, cx) for cx in range(sw >> 3)] for cy in range(sh >> 3)]).astype(np.int32)
            if a & 0x80: c = c[::-1]
            if a & 0x40: c = c[:, ::-1]
            c = c[np.ix_(ky, kx)]
            r, k = np.nonzero(c)
            col[sy[ky][r], sx[kx][k]] = 128 + (a >> 1 & 7) * 16 + c[r, k]
            pri[sy[ky][r], sx[kx][k]] = a >> 4 & 3
        return col, pri
    def _screen(self, mask, layers):
        order = [(4, 3), (0, 1), (1, 1), (4, 2), (0, 0), (1, 0), (4, 1), (2, 1), (4, 0), (2, 0)]
        col = np.zeros((self.h, self.w), np.int32)
        src = np.full((self.h, self.w), 5, np.uint8)
        done = np.zeros((self.h, self.w), bool)
        for layer, p in order:
            if not mask >> layer & 1: continue
            c, pr = layers[layer]
            hit = (c != 0) & (pr == p) & ~done
            col[hit], src[hit] = c[hit], layer
            done |= hit
        return col, src
    def render(self):
        bpps = [4, 4, 2, 0]
        layers = {n: self.bg(n, bpps[n]) for n in range(3) if (self.tm | self.ts) >> n & 1}
        layers[4] = self.sprites()
        rgb = cgram_rgb(self.cgram).astype(np.int32)
        mcol, msrc = self._screen(self.tm, layers)
        self.src = msrc
        main = rgb[mcol] >> 3
        if not self.cgadsub & 0x3f:
            return (main * 255 // 31).astype(np.uint8)
        fixed = np.array(self.fixed, np.int32)
        if self.cgswsel & 2:
            scol, ssrc = self._screen(self.ts, layers)
            sub = rgb[scol] >> 3
            sub_clear = ssrc == 5
            sub[sub_clear] = fixed
        else:
            sub = np.broadcast_to(fixed, main.shape).copy()
            sub_clear = np.zeros(msrc.shape, bool)
        apply = np.zeros(msrc.shape, bool)
        for layer in range(6):
            if self.cgadsub >> layer & 1:
                apply |= msrc == (layer if layer < 4 else 4 if layer == 4 else 5)
        apply &= ~((msrc == 4) & (mcol < 192))
        out = main - sub if self.cgadsub & 0x80 else main + sub
        half = (self.cgadsub & 0x40 != 0) & ~sub_clear
        out = np.where(half[..., None], out >> 1, out)
        out = np.clip(out, 0, 31)
        res = np.where(apply[..., None], out, main)
        return (res * 255 // 31).astype(np.uint8)
