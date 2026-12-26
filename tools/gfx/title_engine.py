import os, re, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import title_ppu, snesppu
BOOT_FRAMES = 154
SONG_LAG = 3
STRETCH_RACE_LINE = 88
def asm_data(path, labels, mem, fixups):
    skip, pending, pc = [], None, None
    for line in open(path):
        s = line.split(';')[0].rstrip()
        t = s.strip()
        if t.startswith('.if'):
            skip.append(t == '.if !LANG_EN'); continue
        if t == '.else' and skip:
            skip[-1] = not skip[-1]; continue
        if t == '.endif' and skip:
            skip.pop(); continue
        if any(skip) or not t: continue
        m = re.match(r'^(\w+):(.*)$', s)
        if m:
            pending, t = m.group(1), m.group(2).strip()
            if not t: continue
        m = re.match(r'^@([0-9a-fA-F]{4}):\s*(.*)$', t)
        if m:
            pc, t = int(m.group(1), 16), m.group(2).strip()
            if pending: labels[pending] = pc; pending = None
            if not t: continue
        m = re.match(r'^\.(byte|word|addr)\s+(.*)$', t)
        if not m or pc is None:
            pc = None if not m else pc
            if not m: pending = None
            continue
        if pending:
            labels[pending] = pc; pending = None
        kind, vals = m.group(1), [v.strip() for v in m.group(2).split(',')]
        for v in vals:
            n = int(v[1:], 16) if v.startswith('$') else int(v) if v.isdigit() else None
            if kind == 'byte':
                mem[pc] = n; pc += 1
            else:
                if n is None: fixups.append((pc, v)); n = 0
                mem[pc], mem[pc + 1] = n & 0xff, n >> 8; pc += 2
def town_data(path, labels, mem):
    lines = open(path).read().splitlines()
    for i, line in enumerate(lines):
        if line.startswith('TownLightsThread:'):
            labels['TownLightsThread'] = int(re.match(r'@([0-9a-f]{4})', lines[i + 1]).group(1), 16)
        if line.startswith('TownPal2:'):
            m = re.match(r'@([0-9a-f]{4}):\s*\.word\s+(.*)', lines[i + 1])
            pc = labels['TownPal2'] = int(m.group(1), 16)
            for v in (m.group(2) + ',' + lines[i + 2].split('.word')[1]).split(','):
                v = int(v.strip()[1:], 16)
                mem[pc], mem[pc + 1] = v & 0xff, v >> 8; pc += 2

class TitleEngine:
    def __init__(self, disasm):
        self.m = m = bytearray(0x10000)
        labels, fixups = {}, []
        for f in ('cutscene/cutscene_main.asm', 'cutscene/title.asm'):
            asm_data(os.path.join(disasm, 'src', f), labels, m, fixups)
        town_data(os.path.join(disasm, 'src', 'cutscene/opening.asm'), labels, m)
        self.L = labels
        for pc, name in fixups:
            if name in labels:
                m[pc], m[pc + 1] = labels[name] & 0xff, labels[name] >> 8
        self.rng = open(os.path.join(disasm, 'assets/data/field/rng_tbl.bin'), 'rb').read()
        self.sine = title_ppu.sine_tbl8(disasm)
        self.bank7f = open(os.path.join(disasm, 'assets/gfx/title_opening.en.4bpp'), 'rb').read()
        self.vram = bytearray(title_ppu.title_vram(disasm, settled=False))
        self.tasks = {labels[k]: v for k, v in (
            ('FadePalTask', (self.fade_00, self.fade_01)),
            ('DefaultAnimTask', (self.anim_00, self.anim_01)),
            ('_7e55a0', (self.bright_00, self.bright_01)),
            ('_7e5539', (self.bank_00, self.bank_01)),
            ('_7e55c8', (self.lit_00, self.lit_01, self.lit_02)),
            ('_7e56f9', (self.bolt_00, self.bolt_01)),
            ('_7e53c5', (self.wave2_00, self.wave2_01)),
            ('_7e5431', (self.wave3_00, self.wave3_01)),
            ('_7e54af', (self.stretch_00, self.stretch_01)),
            ('TownLightsThread', (self.town_lights,)))}
        m[0x3000:0x3200] = bytes([0xff]) * 0x200
        self.disp = None
        self.lag = 0
        self.frame = 0
        self.gen = self.main()
    def r16(self, a): return self.m[a] | self.m[a + 1] << 8
    def w16(self, a, v): self.m[a], self.m[a + 1] = v & 0xff, v >> 8 & 0xff
    def tx(self): return self.r16(0x1d)
    def run(self):
        next(self.gen)
        self.frame += 1
    def ram(self, swap=False):
        return bytes(self.m)
    def main(self):
        for _ in range(BOOT_FRAMES):
            yield
        self.init_ram()
        self.reset_tasks()
        yield from self.splash_loop()
        yield from self.title_loop()
        while True:
            yield from self.wait_vblank()
    def wait_vblank(self):
        yield
        m = self.m
        if self.r16(0x10) != 0xffff:
            src = self.bank7f if m[0x14] == 0x7f else m
            dst, a, n = self.r16(0x10) * 2, self.r16(0x12), self.r16(0x0e)
            for i in range(n):
                self.vram[dst + i & 0xffff] = src[a + i] if a + i < len(src) else 0
        if self.r16(0x15): self.w16(0x15, self.r16(0x15) - 1)
        m[0x18] = m[0x18] + 1 & 0xff
        self.disp = (bytes(m), bytes(self.vram), m[0x32], m[0x31])
    def image(self, sprites=True):
        from PIL import Image
        if self.disp is None or self.disp[2] & 0x80:
            return Image.new('RGB', (256, 224))
        m, vram, inidisp, hdma = self.disp
        cg = [m[0x3000 + i * 2] | m[0x3001 + i * 2] << 8 for i in range(256)]
        p = snesppu.PPU(vram, cg)
        p.sc = [0x03, 0x11, 0x19, 0x19]
        p.nba = [0x3000, 0x2000, 0x2000, 0x2000]
        p.objsel, p.tm, p.ts, p.cgswsel, p.cgadsub = 0x63, 0x1f, 0x04, 0x02, 0x42
        r16 = lambda a: m[a] | m[a + 1] << 8
        t16 = lambda a: self.m[a] | self.m[a + 1] << 8
        for n, (reg, table, bit) in enumerate(((0x25, 0x3d00, 0x04), (0x29, 0x4080, 0x08), (0x2d, 0x4400, 0x10))):
            if hdma & bit:
                for y in range(224):
                    a = table + 4 * min(y, 222)
                    src = r16 if n == 0 and y < STRETCH_RACE_LINE else t16
                    p.hofs[n][y], p.vofs[n][y] = src(a) & 0x3ff, src(a + 2) & 0x3ff
            else:
                p.hofs[n][:] = r16(reg) & 0x3ff
                p.vofs[n][:] = r16(reg + 2) & 0x3ff
        p.oam = m[0x300:0x520]
        if not sprites:
            o = bytearray(p.oam)
            for i in range(128): o[i * 4 + 1] = 0xe0
            p.oam = bytes(o)
        a = p.render()
        b = inidisp & 0x0f
        if b != 15:
            a = (a.astype(np.int32) * (b + 1) // 16).astype(np.uint8)
        return Image.fromarray(a)
    def init_ram(self):
        m = self.m
        for a in (0x25, 0x27, 0x29, 0x2b, 0x2d, 0x2f, 0x15, 0x04, 0x06, 0x08, 0x12, 0x0e): self.w16(a, 0)
        for a in (0x33, 0x18, 0x19, 0x1a, 0x17, 0x31, 0x32, 0x36): m[a] = 0
        m[0x14] = 0x7e
        self.w16(0x10, 0xffff)
        m[0x3d00:0x3d00 + 0xa80] = bytes(0xa80)
        for x in range(0, 0x380, 4): self.w16(0x3d02 + x, 0x11f)
        for x in range(0, 0x104, 4): self.w16(0x3dfc + x, 0x100)
    def reset_tasks(self):
        m = self.m
        self.w16(0x1d, 0); self.w16(0x1f, 0)
        for x in range(0, 0x200, 4):
            self.w16(0x300 + x, 0xe001); self.w16(0x302 + x, 0x0001)
        m[0x500:0x520] = bytes(0x20)
        for base in (0x3200, 0x3a00, 0x3c00, 0x3300, 0x3400, 0x3700, 0x3800, 0x3900):
            m[base:base + 0x100] = bytes(0x100)
    def create_task(self, group, name):
        a = self.L[name]
        x = group * 0x20
        while self.r16(0x3200 + x):
            x += 2
            if x == 0x100: raise RuntimeError('no free task slot')
        self.w16(0x3200 + x, a)
        self.m[0x3c01 + x] = self.m[0x1d]
        self.m[0x1f] = self.m[0x1f] + 1 & 0xff
        return x
    def exec_tasks(self):
        m = self.m
        self.w16(0x0a, 0x300); self.w16(0x0c, 0x500)
        m[0x23], m[0x24] = 3, 0
        self.w16(0x21, 0x80)
        for x in range(0, 0x100, 2):
            a = self.r16(0x3200 + x)
            if not a: continue
            self.w16(0x1d, x)
            if not self.tasks[a][m[0x3a00 + x]](x):
                for base in (0x3200, 0x3a00, 0x3c00, 0x3900): self.w16(base + x, 0)
                m[0x1f] = m[0x1f] - 1 & 0xff
        y = self.r16(0x21)
        x = 0x1fc
        while y:
            self.w16(0x300 + x, 0xe001); x -= 4; y -= 1

    def load_pal(self, dst, src):
        self.m[dst:dst + 32] = self.m[src:src + 32]
    def create_fade(self, speed, buf, name):
        x = self.create_task(0, 'FadePalTask')
        self.m[0x3901 + x] = speed
        self.w16(0x3300 + x, buf)
        self.w16(0x3400 + x, self.L[name])
    def fade_00(self, x):
        self.m[0x3600 + x], self.m[0x3601 + x] = 0x1f, 0
        self.m[0x3a00 + x] += 1
        return True
    def fade_01(self, x):
        m = self.m
        if m[0x3900 + x]:
            m[0x3900 + x] -= 1; return True
        m[0x3900 + x] = m[0x3901 + x]
        buf, tgt, f1 = self.r16(0x3300 + x), self.r16(0x3400 + x), self.r16(0x3600 + x)
        for i in range(0, 32, 2):
            c, t = self.r16(buf + i), self.r16(tgt + i)
            out = 0
            for mask, shift in ((0x1f, 0), (0x3e0, 5), (0x7c00, 10)):
                v, d = c & mask, (t & mask) - (c & mask)
                if d < 0: v -= 1 << shift
                elif d and d >> shift >= f1: v += 1 << shift
                out |= v
            self.w16(buf + i, out)
        if m[0x3600 + x] == 0: return False
        m[0x3600 + x] -= 1
        if m[0x3600 + x] == 0: return False
        m[0x3900 + x] -= 1
        return True
    def init_anim(self, x):
        self.m[0x3b00 + x] = 0
        self.m[0x3b01 + x] = self.m[self.r16(0x3500 + x) + 2]
    def update_anim_data(self, x):
        m = self.m
        eb = self.r16(0x3500 + x)
        while True:
            d = m[0x3b01 + x]
            if d == 0xfe: return eb
            if d == 0xff: m[0x3b00 + x] = 0
            elif d == 0: m[0x3b00 + x] = m[0x3b00 + x] + 3 & 0xff
            else:
                m[0x3b01 + x] = d - 1; return eb
            m[0x3b01 + x] = m[eb + (m[0x3b00 + x] + 2 & 0xff)]

    def update_anim_sprites(self, x, eb):
        m = self.m
        e7 = self.r16(eb + m[0x3b00 + x])
        if not m[0x21]: return
        n = m[e7]
        y = 1
        while n:
            e0 = m[e7 + y]
            if e0 & 0x80:
                m[0x24] = m[0x24] + m[self.L['LargeSpriteTbl'] + m[0x23]] & 0xff
            m[self.r16(0x0c)] = m[0x24]
            e0 &= 0x7f
            if m[0x3a01 + x] & 1: e0 = e0 - self.m[0x25] & 0xff
            sx = e0 + m[0x3301 + x] & 0xff
            sy = m[e7 + y + 1] + m[0x3401 + x] & 0xff
            tile = m[e7 + y + 2]
            attr = (m[e7 + y + 3] | (0x40 if m[0x3a01 + x] & 2 else 0)) + m[0x3c00 + x] & 0xff
            y += 4
            m[0x23] = m[0x23] - 1 & 0xff
            if m[0x23] == 0xff:
                m[0x23], m[0x24] = 3, 0
                self.w16(0x0c, self.r16(0x0c) + 1)
            a = self.r16(0x0a)
            m[a:a + 4] = bytes((sx, sy, tile, attr))
            self.w16(0x0a, a + 4)
            m[0x21] = m[0x21] - 1 & 0xff
            if not m[0x21]: return
            n -= 1
    def anim_00(self, x):
        self.m[0x3a00 + x] += 1
        self.init_anim(x)
        return self.anim_01(x)
    def anim_01(self, x):
        if self.m[0x33] & 0x40: return False
        self.w16(0x3300 + x, self.r16(0x3300 + x) + self.r16(0x3700 + x))
        self.w16(0x3400 + x, self.r16(0x3400 + x) + self.r16(0x3800 + x))
        self.update_anim_sprites(x, self.update_anim_data(x))
        return True
    def rand(self):
        m = self.m
        m[0x34] = m[0x34] + 1 & 0xff
        s = m[0x18] + m[0x34]
        return self.rng[s & 0xff], s > 0xff
    def splash_loop(self):
        m = self.m
        while m[0x19] < 0x80:
            if m[0x19] == 0: self.splash_00()
            elif self.r16(0x15) == 0: m[0x19] = 0xff
            self.exec_tasks()
            yield from self.wait_vblank()
        self.w16(0x15, 15)
        self.create_task(0, '_7e55a0')
        while self.r16(0x15):
            self.exec_tasks()
            yield from self.wait_vblank()
        m[0x19] = 0
        self.w16(0x25, 0); self.w16(0x27, 0)
        self.reset_tasks()
        m[0x32] = 0x8f

    def text_sprites(self):
        for name, ox in (('TitleTextAnim1', 0x40), ('TitleTextAnim2', 0x90)):
            x = self.create_task(0, 'DefaultAnimTask')
            self.w16(0x3500 + x, self.L[name])
            self.m[0x3301 + x], self.m[0x3401 + x] = ox, 0xa0
    def splash_00(self):
        m = self.m
        self.text_sprites()
        for buf in (0x3000, 0x3020, 0x3120): self.load_pal(buf, self.L['BlackPal'])
        self.create_fade(1, 0x3120, '_7e7b43')
        self.create_fade(1, 0x3000, 'WhitePal')
        self.create_fade(1, 0x3020, 'SplashPal')
        self.w16(0x25, 0x100)
        self.w16(0x15, 300)
        m[0x19] += 1
        m[0x32] = 0x0f
    def title_loop(self):
        m = self.m
        states = (self.title_00, self.title_01, self.title_02, self.title_03, self.title_04, self.title_05,
                  self.title_06, self.title_07, self.title_08, self.title_09, self.title_0a, self.title_0b)
        while m[0x19] < len(states):
            states[m[0x19]]()
            for _ in range(self.lag): yield
            self.lag = 0
            self.exec_tasks()
            yield from self.wait_vblank()
        while True:
            self.exec_tasks()
            yield from self.wait_vblank()
    def title_00(self):
        m, L = self.m, self.L
        for buf, pal in ((0x3120, '_7e7b63'), (0x3140, '_7e7b43'), (0x3000, 'BlackPal'), (0x3020, '_7e7bc3'),
                         (0x30c0, 'BlackPal'), (0x3040, 'BlackPal'), (0x3060, 'BlackPal'), (0x30e0, 'BlackPal'),
                         (0x30a0, 'BlackPal')):
            self.load_pal(buf, L[pal])
        for buf, pal in ((0x30c0, '_7e7c03'), (0x3040, '_7e7c23'), (0x3060, '_7e7c23'), (0x30e0, 'TownPal1'),
                         (0x30a0, '_7e7be3')):
            self.create_fade(4, buf, pal)
        self.create_task(1, '_7e5539')
        self.w16(0x15, 60)
        m[0x19] += 1
        m[0x32] = 0x0f
        for buf in (0x3040, 0x3060, 0x30c0):
            x = self.create_task(1, '_7e55c8')
            self.w16(0x3701 + x, buf)

    def title_01(self):
        if self.r16(0x15): return
        self.m[0x19] += 1
        self.w16(0x15, 1091)
        self.lag = SONG_LAG
    def title_02(self):
        if self.r16(0x15): return
        self.m[0x31] |= 0x1c
        self.w16(0x15, 30)
        self.m[0x19] += 1
    def title_03(self):
        if self.r16(0x15): return
        self.create_task(0, '_7e53c5')
        self.create_task(0, '_7e5431')
        self.create_task(0, '_7e54af')
        self.create_fade(2, 0x3000, 'FlamesPal')
        self.create_fade(1, 0x3020, '_7e7ba3')
        self.w16(0x15, 330)
        self.m[0x19] += 1
    def title_04(self):
        if self.r16(0x15): return
        self.m[0x19] += 1
        self.w16(0x15, 240)
    def title_05(self):
        if self.r16(0x15): return
        self.m[0x19] += 1
        self.w16(0x15, 960)
        self.text_sprites()
        self.create_fade(4, 0x3120, '_7e7b43')
    def title_06(self):
        if self.r16(0x15): return
        self.m[0x19] += 1
        self.w16(0x15, 256)
        for buf, speed in ((0x3100, 2), (0x3120, 4), (0x3000, 8), (0x3020, 8)):
            self.create_fade(speed, buf, '_7e7b63')
    def title_07(self):
        if self.r16(0x15): return
        self.m[0x33] |= 0x40
        self.m[0x19] += 1
        self.w16(0x15, 1)
        self.create_task(0, 'TownLightsThread')
    def title_08(self):
        if self.r16(0x15): return
        self.m[0x19] += 1
        self.m[0x31] = 0
        self.m[0x33] = 0x80
        self.w16(0x15, 928)
    def title_09(self):
        if not self.r16(0x15):
            self.w16(0x15, 480)
            self.m[0x19] += 1
            return
        if not self.m[0x18] & 3: self.w16(0x27, self.r16(0x27) + 1)
    def title_0a(self):
        if self.r16(0x15): return
        self.m[0x19] += 1
    def title_0b(self):
        self.m[0x19] = 0xff
        self.m[0x200] = 0
    def town_lights(self, x):
        self.load_pal(0x30e0, self.L['TownPal2' if self.m[0x18] & 1 else 'TownPal1'])
        return True
    def bright_00(self, x):
        self.m[0x3a00 + x] += 1
        self.m[0x3301 + x] = 0x0f
        return self.bright_01(x)

    def bright_01(self, x):
        if self.r16(0x15):
            self.m[0x32] = self.m[0x3301 + x]
            self.m[0x3301 + x] = self.m[0x3301 + x] - 1 & 0xff
            return True
        self.m[0x32] = 0x80
        return False

    def bank_00(self, x):
        self.w16(0x10, 0xffff); self.w16(0x0e, 0x40)
        self.m[0x14] = 0x7f
        self.w16(0x27, 1)
        self.m[0x3a00 + x] += 1
        return self.bank_01(x)
    def bank_01(self, x):
        if self.m[0x18] & 3: return True
        v = self.r16(0x27)
        if v == 0x11f:
            self.w16(0x10, 0xffff); return False
        if v < 0x100 and not v & 7:
            r = v - 8 & 0xfff8
            self.w16(0x12, (r << 3) + 0x23c0 & 0xffff)
            self.w16(0x10, r << 2 & 0xffff)
        self.w16(0x27, v + 1)
        return True
    def lit_start(self, x):
        self.w16(0x3500 + x, self.L['_7e563e'])
        self.init_anim(x)
        return True

    def lit_00(self, x):
        self.m[0x3a00 + x] += 1
        self.m[0x3600 + x] = 0x80
        return self.lit_start(x)
    def lit_01(self, x):
        m = self.m
        v = m[0x3600 + x]
        if v:
            if v == 1:
                self.create_task(2, '_7e56f9')
                m[0x36] = m[0x36] + 1 & 0xff
            m[0x3600 + x] = v - 1
            return True
        if m[0x3b01 + x] == 0xfe: m[0x3a00 + x] += 1
        dst = self.r16(0x3701 + x)
        eb = self.update_anim_data(x)
        self.load_pal(dst, self.r16(eb + m[0x3b00 + x]))
        return True
    def lit_02(self, x):
        self.m[0x3600 + x] = self.rand()[0]
        self.m[0x3a00 + x] = 1
        return self.lit_start(x)
    def bolt_00(self, x):
        m = self.m
        m[0x3a00 + x] += 1
        a, _ = self.rand()
        if not a & 3: return False
        self.w16(0x3500 + x, self.r16(self.L['_7e5746'] + (a & 3) * 2))
        m[0x3301 + x] = self.rand()[0]
        a, c = self.rand()
        m[0x3401 + x] = (a & 0x7f) + 0x10 + c & 0xff
        self.init_anim(x)
        return self.bolt_01(x)

    def bolt_01(self, x):
        if self.m[0x3b01 + x] == 0xfe: return False
        self.update_anim_sprites(x, self.update_anim_data(x))
        return True

    def wave(self, x, table, mul, both, start):
        m = self.m
        if m[0x33] & 0x80: return False
        m[0x3801 + x] = start
        for y in range(0, 0xc0, 4):
            v = (mul * self.sine[m[0x3701 + x] + m[0x3801 + x] & 0xff]) >> 8 & 0xffff
            self.w16(table + y, v)
            if both: self.w16(table + y + 2, v)
            m[0x3801 + x] = m[0x3801 + x] + 4 & 0xff
        m[0x3701 + x] = m[0x3701 + x] + 1 & 0xff
        return True
    def wave2_00(self, x):
        self.m[0x3a00 + x] += 1
        self.m[0x3701 + x] = 0
        return self.wave2_01(x)
    def wave2_01(self, x): return self.wave(x, 0x4180, 8, False, 0)
    def wave3_00(self, x):
        self.m[0x3a00 + x] += 1
        self.m[0x3900 + x] = 0
        return self.wave3_01(x)
    def wave3_01(self, x): return self.wave(x, 0x4500, 10, True, 0x10)
    def stretch_00(self, x):
        self.m[0x3a00 + x] += 1
        self.m[0x3900 + x] = 1
        return self.stretch_01(x)
    def stretch_01(self, x):
        m = self.m
        if m[0x18] & 1:
            if m[0x3900 + x] == 0x40: return False
            self.stretch(x)
            m[0x3900 + x] += 1
        return True
    def stretch(self, x):

        m = self.m
        q = 0x4000 // m[0x3900 + x]
        acc, e2 = 0, 0
        for y in range(0xfc, 0, -4):
            ea = acc >> 8 & 0xff
            v = 0x100 if m[0x3900 + x] < e2 else -((ea - e2) & 0xff) & 0xffff
            self.w16(0x3dfa + y, v)
            acc = acc + q & 0xffff
            e2 = e2 + 1 & 0xff
if __name__ == '__main__':
    e = TitleEngine(os.path.join(HERE, '..', '..', 'disasm'))
    for _ in range(int(sys.argv[1])): e.run()
    e.image().save(sys.argv[2])
