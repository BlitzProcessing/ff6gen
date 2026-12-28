import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, re, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
DISASM = os.path.join(HERE, '..', '..', 'disasm')
sys.path.insert(0, os.path.join(DISASM, 'tools'))
sys.path.insert(0, HERE)
from mfvitools.mml2mfvi import mml_to_akao
from snesbrr import decode as brr_decode, decode_looped
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from content import SFX as SFX_IDS, SFX_PSG as PSG_IDS, SFX_SCRIPT as SCRIPT_IDS
SYSTEM_IDS = [0x00, 0x01, 0x02, 0x03, 0x0c]
DSP_RATE = 32000
STEP = 156
OUT_RATE = 13300
NOTE_DUR = [0xc0, 0x60, 0x40, 0x48, 0x30, 0x20, 0x24, 0x18, 0x10, 0x0c, 0x08, 0x06, 0x04, 0x03]
FREQ_MULT = [0x0879, 0x08fa, 0x0983, 0x0a14, 0x0aad, 0x0b50, 0x0bfc, 0x0cb2, 0x0d74, 0x0e41, 0x0f1a, 0x1000, 0x10f3]
CMD_BYTES = [1, 2, 1, 2, 2, 3, 0, 3, 0, 2, 0, 1,
             0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1, 1, 1, 1, 1, 1,
             1, 0, 1, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0,
             1, 2, 1, 2, 1, 3, 2, 2, 2, 0, 0, 0, 2, 0, 0, 0]
TERMINATE = {0xeb, 0xec, 0xed, 0xee, 0xef, 0xfd, 0xfe, 0xff}
SYSTEM_SCRIPTS = {
    0x00: bytes([0xc4, 0x46, 0xdc, 0x05, 0xc8, 0x06, 0x0c, 0xd6, 0x06, 0x6c, 0xeb]),
    0x01: bytes([0xc4, 0x46, 0xdc, 0x05, 0xc8, 0x06, 0x0c, 0xd6, 0x06, 0x96, 0xeb]),
    0x02: bytes([0xc4, 0x6e, 0xd6, 0x04, 0xdc, 0x06, 0xe2, 0x04, 0x37, 0xe3, 0xeb]),
    0x03: bytes([0xc4, 0x46, 0xdc, 0x03, 0xdd, 0x0e, 0xd6, 0x07, 0xe4, 0x28, 0x37, 0x53, 0x6e, 0x7c, 0xe0, 0x16, 0x90, 0xeb]),
    0x0c: bytes([0xc4, 0x41, 0xdc, 0x05, 0xd6, 0x07, 0xe0, 0x18, 0x99, 0xcb, 0x00, 0x06, 0xbf, 0xe0, 0x12, 0xd4, 0x9d, 0xeb]),
}
def s8(v): return v - 256 if v & 0x80 else v
def s16(v): return v - 65536 if v & 0x8000 else v
def load_samples():
    brr = b''.join(open(os.path.join(DISASM, 'assets/sound/sfx_brr/sfx_%04x.brr' % i), 'rb').read() for i in range(8))
    src = open(os.path.join(DISASM, 'src/sound/sfx_data.asm')).read()
    import re
    def block(label):
        body = src[src.index(label + ':'):]
        body = body[:body.index('end_spc_block')]
        return body
    loops = [int(v, 16) for v in re.findall(r'\$([0-9a-f]{4})', block('SfxLoopStart'))]
    adsr = [tuple(int(v) for v in m) for m in re.findall(r'adsr (\d+),(\d+),(\d+),(\d+)', block('SfxADSR'))]
    mult = [int(v, 16) for v in re.findall(r'\$([0-9a-f]{2})', block('SfxFreqMult'))]
    insts = []
    for i in range(8):
        start, loop = loops[i * 2] - 0x4800, loops[i * 2 + 1] - 0x4800
        pcm, end_loops, k = [], False, start
        while k + 9 <= len(brr):
            h = brr[k]
            k += 9
            if h & 1:
                end_loops = bool(h & 2)
                break
        data = brr[start:k]
        pcm = brr_decode(data)
        a, d, s, r = adsr[i]
        ins = dict(pcm=np.array(pcm, dtype=np.int32), loop=(loop - start) // 9 * 16 if end_loops else None,
                   adsr1=0x80 | (d << 4) | a, adsr2=(s << 5) | r, wm=(mult[i * 2], mult[i * 2 + 1]))
        if end_loops:
            play, lp = decode_looped(data, loop - start)
            ins.update(play=np.array(play, dtype=np.int32), play_loop=lp)
        else:
            ins.update(play=ins['pcm'], play_loop=None)
        insts.append(ins)
    return insts
SFX_SONG = {0xc8: 0x27, 0xed: 0x1b}

class SongInsts(list):
    def __init__(self, base, extra):
        super().__init__(base)
        self.extra = extra
    def __getitem__(self, n):
        if isinstance(n, int) and n >= 0x20: return self.extra[n - 0x20]
        return super().__getitem__(n)
def song_insts(base, song):
    import akao
    src = open(os.path.join(DISASM, 'src/sound/sample_brr.asm')).read()
    names = akao.samples(akao.song_ids()[song])
    def table(label, nxt, pat):
        body = src.split(label + ':')[1].split(nxt)[0] if nxt else src.split(label + ':')[1]
        return re.findall(pat, body)
    order = re.findall(r'^\s+(\w+)\s*;=\s*\$[0-9a-f]+\s*;', open(os.path.join(DISASM, 'src/sound/sample_brr.inc')).read(), re.M)
    loops = {m[1]: int(m[0], 16) for m in table('SampleLoopStart', 'SampleFreqMult:', r'\.word\s+\$([0-9a-f]+)\s*;\s*(\w+)')}
    mults = {m[2]: (int(m[0], 16), int(m[1], 16)) for m in table('SampleFreqMult', 'SampleADSR:', r'\.byte\s+\$([0-9a-f]{2}),\$([0-9a-f]{2})\s*;\s*(\w+)')}
    adsrs = {n: tuple(int(v) for v in m) for n, m in
             zip(order, re.findall(r'adsr (\d+),(\d+),(\d+),(\d+)', src.split('SampleADSR:')[1]))}
    extra = []
    for nm in names:
        data = open(os.path.join(DISASM, 'assets/sound/sample_brr', nm.lower() + '.brr'), 'rb').read()[2:]
        k = 0
        while k + 9 <= len(data):
            h = data[k]; k += 9
            if h & 1: break
        data = data[:k]
        end_loops = bool(data[k - 9] & 2)
        pcm = brr_decode(data)
        a, d, su, r = adsrs[nm]
        ins = dict(pcm=np.array(pcm, dtype=np.int32), loop=loops[nm] // 9 * 16 if end_loops else None,
                   adsr1=0x80 | (d << 4) | a, adsr2=(su << 5) | r, wm=mults[nm])
        if end_loops:
            play, lp = decode_looped(data, loops[nm])
            ins.update(play=np.array(play, dtype=np.int32), play_loop=lp)
        else:
            ins.update(play=ins['pcm'], play_loop=None)
        extra.append(ins)
    return SongInsts(base, extra)
def sfx_script(i):
    mml = open(os.path.join(DISASM, 'assets/mml/sfx/sfx_script_%04x.mml' % i), encoding='utf8').readlines()
    data, ch = mml_to_akao(mml)['_default_'][:2]
    data = bytes(data)
    v1, v2, end = ch[1], ch[2], ch[3]
    return [data[v1:] if v2 > v1 else None, data[v2:] if end > v2 else None]
class Chan:
    def __init__(self, script, inst):
        self.d, self.pc = script, 0
        self.active = True
        self.dur = 2
        self.loop_sp, self.loop_cnt, self.loop_pc = 0, [0] * 4, [(script, 0)] * 4
        self.oct, self.vol, self.vol_n, self.vol_step = 3, 0x41 << 8, 0, 0
        self.pan, self.pan_n, self.pan_step = 0x80 << 8, 0, 0
        self.transpose = self.detune = 0
        self.note = 0
        self.freq = 0
        self.slide_n = self.slide_semis = 0
        self.slide_step = 0
        self.vib_delay = self.vib_cnt = self.vib_len = self.vib_left = self.vib_type = 0
        self.vib_max = self.vib_rate = self.vib_acc = self.vib_off = 0
        self.trem_delay = self.trem_cnt = self.trem_len = self.trem_left = self.trem_type = 0
        self.trem_max = self.trem_rate = self.trem_acc = 0
        self.gain = 0
        self.sweep = self.sweep_step = self.sweep_acc = self.sweep_len = self.sweep_left = 0
        self.slur = self.roll = self.slurring = self.hold = False
        self.noise = self.pmod = self.echo = False
        self.kon = self.kof = False
        self.change_sample(4, inst)
    def change_sample(self, n, insts):
        self.inst = n
        self.wm = insts[n]['wm']
        self.adsr1, self.adsr2 = insts[n]['adsr1'], insts[n]['adsr2']
    def byte(self):
        b = self.d[self.pc]
        self.pc += 1
        return b
def calc_freq(c, note):
    q, r = divmod(note & 0xff, 12)
    mult = FREQ_MULT[r]
    lo, hi = mult & 0xff, mult >> 8
    a = c.wm[0] + c.detune
    neg = bool(a & 0x80)
    a &= 0xff
    c0 = hi * a + ((lo * a) >> 8)
    if c.wm[1]:
        c0 += ((c0 >> 8) * c.wm[1]) >> 8
    if not neg:
        c0 += mult
    c0 &= 0xffff
    o = 4
    while o != q:
        if q < o: c0 >>= 1; o -= 1
        else: c0 = (c0 << 1) & 0xffff; o += 1
    return c0
def env_rate(diff, n, positive):
    a = diff & 0xff
    if not positive: a = (-a) & 0xff
    hi, rem = divmod(a, n)
    lo = (rem * 256) // n
    v = (hi << 8) | lo
    if not positive: v = (-v) & 0xffff
    return v
def vib_rate(amp, cycle):
    amp = (amp & 0x3f) + 1
    v = ((amp * 256) // cycle) & 0xffff if cycle else amp
    v >>= 2
    if not v: v = 1
    return (v << 2) & 0xffff
def vib_delay(delay, rate, typ, saved):
    if delay: rate >>= 2
    if 0x80 <= typ < 0xc0: rate = (-rate) & 0xffff
    return (saved | 7) if delay else saved, rate
def vib_tremolo(gain, mx, typ, cur):
    c2 = cur >> 8
    if typ >= 0xc0:
        if not gain: return (-cur) & 0xffff, 0
        g = gain - 1
        c0 = (-cur) & 0xffff if cur & 0x8000 else cur
        c0 = ((mx >> 2) + c0) & 0xffff
        return (c0 if c2 & 0x80 else (-c0) & 0xffff), g
    c0 = (-cur) & 0xffff
    if not gain: return c0, 0
    g = gain - 1
    if typ >= 0x80:
        if not c0 & 0x8000: return c0, g
        return ((-(mx >> 2)) + c0) & 0xffff, g
    if c0 & 0x8000: return c0, g
    return ((mx >> 2) + c0) & 0xffff, g
def init_vibrato(c):
    c.vib_off = c.vib_acc = 0
    c.vib_left = c.vib_len
    c.vib_cnt = c.vib_delay
    g, c.vib_rate = vib_delay(c.vib_delay, c.vib_max, c.vib_type, c.gain & 0x70)
    c.gain = g
def init_tremolo(c):
    c.trem_acc = 0
    c.trem_left = c.trem_len
    c.trem_cnt = c.trem_delay
    g, c.trem_rate = vib_delay(c.trem_delay, c.trem_max, c.trem_type, c.gain & 0x70)
    c.gain = g
class Driver:
    def __init__(self, insts):
        self.insts = insts
        self.noise_clock = 0
        self.ch = []

    def find_next(self, c):
        d, p, sp = c.d, c.pc, c.loop_sp
        while True:
            b = d[p]
            if b < 0xc4: return b
            p += 1
            if b == 0xeb: return b
            if b == 0xe3:
                n = c.loop_cnt[sp]
                if n == 1: sp = (sp - 1) & 3
                else: d, p = c.loop_pc[sp]
                continue
            if b in (0xe9, 0xea):
                d2 = sfx_script(d[p])[b - 0xe9]
                if d2 is None: return 0xeb
                d, p = d2, 0
                continue
            if b in (0xf6, 0xf5): raise ValueError('jump in a sound effect: %02x' % b)
            if b == 0xe5: c.slur = False; continue
            if b == 0xe7: c.roll = False; continue
            if b == 0xdc: c.slur = c.roll = False
            p += CMD_BYTES[b - 0xc4]
    def exec_cmd(self, c, op):
        n = CMD_BYTES[op - 0xc4]
        a = c.byte() if n else 0
        if op in TERMINATE:
            c.active = False
            return False
        if op == 0xc4: c.vol, c.vol_n = (a & 0x7f) << 8, 0
        elif op == 0xc5:
            t = c.byte() & 0x7f
            if not a: c.vol, c.vol_n = t << 8, 0
            else:
                c.vol_n = a
                d = t - (c.vol >> 8)
                if d == 0: c.vol_n = 0
                else: c.vol_step = env_rate(d, a, d > 0)
        elif op == 0xc6: c.pan, c.pan_n = ((a << 1) & 0xff) << 8, 0
        elif op == 0xc7:
            b = c.byte()
            if not a: c.pan, c.pan_n = ((b << 1) & 0xff) << 8, 0
            else:
                c.pan_n = a
                d = ((b << 1) & 0xff) - (c.pan >> 8)
                if d == 0: c.pan_n = 0
                else: c.pan_step = env_rate(d, a, d > 0)
        elif op == 0xc8: c.slide_n, c.slide_semis = (a + 1) & 0xff, c.byte()
        elif op == 0xc9:
            c.vib_delay, c.vib_len, c.vib_type = a, c.byte(), c.byte()
            c.vib_max = vib_rate(c.vib_type, c.vib_len)
            init_vibrato(c)
        elif op == 0xca: c.vib_type, c.vib_off = 0, 0
        elif op == 0xcb:
            c.trem_delay, c.trem_len, c.trem_type = a, c.byte(), c.byte()
            c.trem_max = vib_rate(c.trem_type, c.trem_len)
            init_tremolo(c)
        elif op == 0xcc: c.trem_type, c.trem_acc = 0, 0
        elif op == 0xcd:
            b = c.byte()
            v = (a + 1) & 0xff
            if v == 0: length, half = 0, 0x80
            else:
                length = (v & 0xfe) or 2
                half = length >> 1
            neg = bool(b & 0x80)
            m = (b & 0x7f) ^ (0x7f if neg else 0)
            if half & 0x80: step = m & 0xff
            else:
                step = ((m * 256) // half) & 0xffff
                if not step: step = 1
            if neg: step = (-step) & 0xffff
            c.sweep_len, c.sweep_left, c.sweep_step, c.sweep, c.sweep_acc = length, half, step, b, 0
        elif op == 0xce: c.sweep, c.sweep_acc = 0, 0
        elif op == 0xcf: self.noise_clock = a & 0x1f
        elif op == 0xd0: c.noise = True
        elif op == 0xd1: c.noise = False
        elif op == 0xd2: c.pmod = True
        elif op == 0xd3: c.pmod = False
        elif op in (0xd4, 0xd5): c.echo = op == 0xd4
        elif op == 0xd6: c.oct = a
        elif op == 0xd7: c.oct = (c.oct + 1) & 0xff
        elif op == 0xd8: c.oct = (c.oct - 1) & 0xff
        elif op == 0xd9: c.transpose = a
        elif op == 0xda: c.transpose = (c.transpose + a) & 0xff
        elif op == 0xdb: c.detune = a
        elif op == 0xdc: c.change_sample(a, self.insts)
        elif op == 0xdd: c.adsr1 = (c.adsr1 & 0x70) | (a & 0x0f) | 0x80
        elif op == 0xde: c.adsr1 = (c.adsr1 & 0x0f) | ((a & 7) << 4) | 0x80
        elif op == 0xdf: c.adsr2 = (c.adsr2 & 0x1f) | ((a & 7) << 5)
        elif op == 0xe0: c.adsr2 = (c.adsr2 & 0xe0) | (a & 0x1f)
        elif op == 0xe1: c.adsr1, c.adsr2 = self.insts[c.inst]['adsr1'], self.insts[c.inst]['adsr2']
        elif op == 0xe2:
            c.loop_sp = (c.loop_sp + 1) & 3
            c.loop_cnt[c.loop_sp] = (a + 1) if a else 0
            c.loop_pc[c.loop_sp] = (c.d, c.pc)
        elif op == 0xe3:
            n = c.loop_cnt[c.loop_sp]
            if n == 1: c.loop_sp = (c.loop_sp - 1) & 3
            else:
                if n: c.loop_cnt[c.loop_sp] = n - 1
                c.d, c.pc = c.loop_pc[c.loop_sp]
        elif op == 0xe4: c.slur, c.slurring, c.roll = True, False, False
        elif op == 0xe6: c.roll, c.slur = True, False
        elif op == 0xe8: c.dur = a
        elif op in (0xe9, 0xea):
            d = sfx_script(a)[op - 0xe9]
            if d is None:
                c.active = False
                return False
            c.d, c.pc = d, 0
        elif op in (0xf6, 0xf5, 0xfc): raise ValueError('jump in a sound effect: %02x' % op)
        else:
            for _ in range(n - 1): c.byte()
        return True
    def exec_script(self, c):
        while True:
            b = c.byte()
            if b < 0xc4: break
            if not self.exec_cmd(c, b):
                c.kof = True
                return
        if not c.dur: c.dur = NOTE_DUR[b % 14]
        if b >= 0xa8:
            if b >= 0xb6: return
        else:
            c.note = (c.oct * 12 + b // 14 + c.transpose - 10) & 0xff
            c.freq = calc_freq(c, c.note) << 8
            if c.vib_type: init_vibrato(c)
            if c.trem_type: init_tremolo(c)
            c.vib_off = c.vib_acc = c.trem_acc = 0
            c.slide_step = 0
            if c.roll: c.kon = True
            elif c.slur:
                if not c.slurring: c.slurring = True; c.kon = True
            else: c.kon = True
        nb = self.find_next(c)
        if nb >= 0xb6: c.slur = c.roll = False; c.hold = False
        elif nb >= 0xa8: c.hold = True
        else: c.hold = c.slur or c.roll
        if c.slide_semis:
            c.note = (c.note + c.slide_semis) & 0xff
            target = calc_freq(c, c.note)
            cur = (c.freq >> 8) & 0xffff
            d = (target - cur) & 0xffff
            neg = target < cur
            mag = (-d) & 0xffff if neg else d
            n = c.slide_n
            step = ((mag << 8) // n) if n else mag
            step &= 0xffffff
            c.slide_step = (-step) & 0xffffff if neg else step
            c.slide_semis = 0
            c.freq &= 0xffff00
    def chan_env(self, c):
        if c.vib_cnt: c.vib_cnt -= 1
        if c.trem_cnt: c.trem_cnt -= 1
        if c.vol_n:
            c.vol_n -= 1
            c.vol = (c.vol + c.vol_step) & 0xffff
        if c.pan_n:
            c.pan_n -= 1
            c.pan = (c.pan + c.pan_step) & 0xffff
        if c.slide_step:
            step = c.slide_step
            c.slide_n = (c.slide_n - 1) & 0xff
            if not c.slide_n: c.slide_step = 0
            c.freq = (c.freq + step) & 0xffffff
        if c.sweep:
            c.sweep_acc = (c.sweep_acc + c.sweep_step) & 0xffff
            c.sweep_left = (c.sweep_left - 1) & 0xff
            if not c.sweep_left:
                c.sweep_step = (-c.sweep_step) & 0xffff
                c.sweep_left = c.sweep_len
    def freq_vol(self, c):
        if c.vib_type and not c.vib_cnt:
            acc = (c.vib_acc + c.vib_rate) & 0xffff
            changed = (acc >> 8) != (c.vib_acc >> 8)
            c.vib_acc = acc
            if changed:
                c2 = (acc << 1) & 0xffff
                f = (c.freq >> 8) & 0xffff
                base = ((f >> 8) * 15 + (((f & 0xff) * 15) >> 8)) & 0xffff
                b98, b99 = base & 0xff, base >> 8
                hi, lo = c2 >> 8, c2 & 0xff
                v = (b99 * hi + ((b98 * hi) >> 8) + ((lo * b99) >> 8)) & 0xffff
                if hi & 0x80: v = (v - base) & 0xffff
                c.vib_off = v
            c.vib_left = (c.vib_left - 1) & 0xff
            if not c.vib_left:
                c.vib_rate, g = vib_tremolo(c.gain & 7, c.vib_max, c.vib_type, c.vib_rate)
                c.gain = (c.gain & 0x70) | g
                c.vib_left = c.vib_len
        if c.trem_type and not c.trem_cnt:
            c.trem_acc = (c.trem_acc + c.trem_rate) & 0xffff
            c.trem_left = (c.trem_left - 1) & 0xff
            if not c.trem_left:
                c.trem_rate, g = vib_tremolo((c.gain >> 4) & 7, c.trem_max, c.trem_type, c.trem_rate)
                c.gain = (g << 4) | (c.gain & 7)
                c.trem_left = c.trem_len
    def volumes(self, c):
        pan = c.pan >> 8
        p = add_pan(0x80 ^ 0x80, pan)
        p = add_pan(c.sweep_acc >> 8, p)
        inv = (~p) & 0xff
        vol = c.vol >> 8
        t = c.trem_acc >> 8
        if t and not (t & 0x80):
            vol = vol + ((vol * ((t << 1) & 0xff)) >> 8)
            if vol & 0x80: vol = 0x7f
        vol = (vol * 0xff) >> 8
        return (inv * vol) >> 8, (p * vol) >> 8

    def pitch(self, c):
        return ((c.freq >> 8) + c.vib_off) & 0x3fff
def add_pan(a, y):
    s = a + y
    if a & 0x80:
        return s & 0xff if s > 0xff else 0
    return 0xff if s > 0xff else s

def _gauss_table(sigma=0.63):
    t = []
    for k in range(256):
        f = k / 256
        g = [np.exp(-(d * d) / (2 * sigma * sigma)) for d in (f + 1, f, 1 - f, 2 - f)]
        tot = sum(g)
        t.append([float(x / tot) for x in g])
    return t
GAUSS = _gauss_table()
RATES = [0, 2048, 1536, 1280, 1024, 768, 640, 512, 384, 320, 256, 192, 160, 128, 96, 80,
         64, 48, 40, 32, 24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 1]
class Voice:
    def __init__(self):
        self.on = False
        self.env, self.mode = 0, 'release'
        self.pos, self.idx = 0, 0
        self.inst = None
        self.out = 0
    def key_on(self, inst):
        self.on, self.inst, self.pos, self.idx = True, inst, 0, 0
        self.env, self.mode = 0, 'attack'
def render(chans, drv, insts, echo, max_s=6.0):
    voices = [Voice() for _ in chans]
    evol, efb = echo
    ebuf, epos = [0] * (5 * 512), 0
    tail = 0
    noise, noise_cnt = 0x4000, 0
    out = []
    tick_acc = 0
    t = 0
    counter = 0
    plays = {}
    def play(ins):
        if id(ins) not in plays: plays[id(ins)] = ins['play'].tolist()
        return plays[id(ins)]
    while t < max_s * DSP_RATE:
        for c, v in zip(chans, voices):
            if c.kof and v.on: v.mode = 'release'
            if c.kon:
                v.key_on(insts[c.inst])
            c.kon = c.kof = False
        tick_acc += 0x78
        if tick_acc >= 0x100:
            tick_acc -= 0x100
            for c in chans:
                if not c.active: continue
                c.dur = (c.dur - 1) & 0xff
                if not c.dur: drv.exec_script(c)
                elif c.dur == 2 and not c.hold: c.kof = True
                if c.active: drv.chan_env(c)
        for c in chans:
            if c.active: drv.freq_vol(c)
        regs = [(drv.volumes(c), drv.pitch(c), c) for c in chans]
        buf = np.zeros(STEP)
        for k in range(STEP):
            counter += 1
            if drv.noise_clock and counter % RATES[drv.noise_clock] == 0:
                fb = (noise ^ (noise >> 1)) & 1
                noise = (noise >> 1) | (fb << 14)
            prev = 0
            mix = wet = 0
            for (vl, p, c), v in zip(regs, voices):
                if not v.on: prev = 0; continue
                step_ = p
                if c.pmod: step_ = (p + (((prev >> 5) * p) >> 10)) & 0x7fff
                pcm, lp = play(v.inst), v.inst['play_loop']
                if c.noise: s = s16((noise << 1) & 0xffff) >> 1
                else:
                    i, n_ = v.idx, len(pcm)
                    if 0 < i < n_ - 2: a, b, c_, d = pcm[i - 1:i + 3]
                    else:
                        def at(k):
                            if k < 0: return 0
                            if k < n_: return pcm[k]
                            return pcm[lp + (k - n_) % (n_ - lp)] if lp is not None else 0
                        a, b, c_, d = at(i - 1), at(i), at(i + 1), at(i + 2)
                    w = GAUSS[(v.pos >> 4) & 0xff]
                    s = int(w[0] * a + w[1] * b + w[2] * c_ + w[3] * d)
                adsr(v, c.adsr1, c.adsr2, counter)
                o = (s * v.env) >> 11
                v.out = prev = o
                m = (o * vl[0] + o * vl[1]) >> 8
                mix += m
                if c.echo: wet += m
                v.pos += step_
                v.idx += v.pos >> 12
                v.pos &= 0xfff
                if v.idx >= len(pcm):
                    if lp is None: v.on = False
                    else: v.idx = lp + (v.idx - len(pcm))
                if v.mode == 'release' and v.env == 0: v.on = False
            d = ebuf[epos]
            fir = (d * 127) >> 7
            ebuf[epos] = max(-32768, min(32767, wet + ((fir * efb) >> 7)))
            epos = (epos + 1) % len(ebuf)
            buf[k] = mix + ((fir * evol) >> 7)
        out.append(buf)
        t += STEP
        if all(not c.active for c in chans) and all(not v.on for v in voices):
            tail += STEP
            if tail > DSP_RATE * 1.5 or not any(ebuf): break
    return np.concatenate(out)
def adsr(v, a1, a2, counter):
    if v.mode == 'release':
        v.env = max(0, v.env - 8)
        return
    if v.mode == 'attack': rate = (a1 & 0x0f) * 2 + 1
    elif v.mode == 'decay': rate = ((a1 >> 4) & 7) * 2 + 16
    else: rate = a2 & 0x1f
    if not rate or counter % RATES[rate]: return
    if v.mode == 'attack':
        v.env += 1024 if rate == 31 else 32
        if v.env >= 0x7ff: v.env, v.mode = 0x7ff, 'decay'
    else:
        v.env -= ((v.env - 1) >> 8) + 1
        if v.env < 0: v.env = 0
        if v.mode == 'decay' and (v.env >> 8) == (a2 >> 5): v.mode = 'sustain'
ECHO_BATTLE, ECHO_FIELD = (25, 70), (25, 100)
FIELD_IDS = {0x1b, 0x2c, 0x8d, 0x96, 0x97, 0x99, 0xa6, 0xb5, 0xba, 0xbb, 0xd1, 0xdb, 0xc8, 0xe6, 0xe9, 0xea, 0xf0,
             0xe1, 0x27, 0xae}
BATTLE_DRIVE = 2.0
DRIVE = {0x67: 1.0, 0x85: 3.0}

SFX_LEVEL = {0x99: 0.9, 0xdf: 0.25, 0xe1: 0.19, 0x27: 1.35}
def render_sfx(scripts, insts, echo=ECHO_BATTLE):
    drv = Driver(insts)
    chans = [Chan(s, insts) for s in scripts if s]
    drv.ch = chans
    return render(chans, drv, insts, echo)
def high_share(x):
    X = np.abs(np.fft.rfft(x)) ** 2
    f = np.fft.rfftfreq(len(x), 1 / DSP_RATE)
    return X[f > 3000].sum() / max(X.sum(), 1e-9)
MAX_BLOCKS = 256

LOOP_SFX = {0xd6: (0.561, 4.012, 0.45, 0.70, 0),

            0x51: (0.15, 4.012, 0.45, 0.70, 24),
            0x7e: (0.06, 2.993, 0.90, 0.95, 192),
            0x92: (0.42, 4.075, 0.45, 0.70, 0),
            0xbd: (0.42, 4.012, 0.85, 1.00, 0),
            0xdf: (0.42, 5.6, 1.95, 2.05, 0),
            0xe1: (0.42, 5.6, 0.45, 0.70, 0),
            0x79: (0.40, 1.85, 0.225, 0.233, 0),
            0x75: (0.03, 2.80, 0.308, 0.317, 0),
            0x0f: (0.80, 4.00, 0.45, 0.70, 0),
            0x3e: (1.36, 2.80, 0.452, 0.465, 0),
            0x06: (0.60, 2.63, 0.45, 0.70, 0),
            0x81: (1.50, 3.60, 0.227, 0.232, 0),
            0xde: (0.30, 2.02, 0.45, 0.70, 0),
            }
LOOP_ENDLESS = {0xe1}
LOOP_XFADE = 0.08
LOOP_STRETCH = 0.005
def _lag_residual(y, s, w, lo, hi):
    a = y[s - w:s]
    seg = y[s - w + lo:s + hi]
    n = len(seg) + w
    N = 1 << int(np.ceil(np.log2(n)))
    c = np.fft.irfft(np.fft.rfft(seg, N) * np.fft.rfft(a[::-1], N), N)[w - 1:len(seg)]
    e2 = np.cumsum(np.r_[0, seg ** 2])
    en = (e2[w:] - e2[:-w])[:len(c)]
    na = a @ a
    return np.sqrt(np.maximum(0, na + en - 2 * c) / max(na, 1e-9))
def loop_build(m, gain, rate, spec):
    a_sec, ts_sec, b_lo, b_hi, cyc = spec
    cyc *= STEP
    taps = 63
    k = np.arange(taps) - taps // 2
    h = np.sinc(2 * rate * 0.45 / DSP_RATE * k) * np.hamming(taps)
    y = np.convolve(m, h / h.sum(), 'same')
    r = DSP_RATE / rate
    at = lambda t: np.interp(t, np.arange(len(y)), y)
    grid = at(np.arange(int(len(y) / r)) * r)
    nz = np.nonzero(np.abs(grid) * gain > 1)[0]
    lead = nz[0] * r
    nz = np.nonzero(np.abs(grid) * gain > 2.5)[0]
    end = nz[-1] * r
    F = int(LOOP_XFADE * DSP_RATE)
    g = 32 if rate < OUT_RATE else 64
    intro = int(np.ceil((a_sec * DSP_RATE + F - lead) / r / 256)) * 256
    s = lead + intro * r
    si = int(round(s))
    lo, hi = int(b_lo * DSP_RATE * (1 - LOOP_STRETCH)), int(b_hi * DSP_RATE * (1 + LOOP_STRETCH)) + 2
    res = _lag_residual(y, si, F, lo, hi)
    best = None
    for L in range(int(np.ceil(b_lo * rate / g)) * g, int(b_hi * rate) + 1, g):
        p0 = L * r
        a, b = int(np.ceil(p0 * (1 - LOOP_STRETCH))) - lo, int(p0 * (1 + LOOP_STRETCH)) - lo + 1
        if a >= b or b > len(res): continue
        if cyc:
            k = int(round(p0 / cyc))
            if k < 1 or abs(k * cyc / p0 - 1) > LOOP_STRETCH: continue
            j = k * cyc - lo
            e = abs(k * cyc / p0 - 1) * 1e-3
        else:
            j = a + int(np.argmin(res[a:b]))
            e = res[j]
        if best is None or e < best[0]: best = (e, L, j + lo)
    _, L, P = best
    ref = at(s - F + np.arange(F))
    def resid(p):
        d = at(s - F + p + np.arange(F)) - ref
        return np.linalg.norm(d) / max(np.linalg.norm(ref), 1e-9)
    if not cyc: P = min(np.arange(P - 1, P + 1, 1 / 16), key=resid)
    q = resid(P)
    def xfade(out_t, in_t, n):
        u, v = at(out_t + np.arange(n)), at(in_t + np.arange(n))
        rho = float(np.clip(u @ v / (np.linalg.norm(u) * np.linalg.norm(v) + 1e-9), -0.5, 1))
        th = np.linspace(0, np.pi / 2, n)
        return (u * np.cos(th) + v * np.sin(th)) / np.sqrt(1 + 2 * rho * np.sin(th) * np.cos(th)), rho
    body32 = at(s + np.arange(int(np.ceil(P)) + 2))
    xf, rho_b = xfade(s + P - F, s - F, F)
    t = s + np.arange(int(np.ceil(P)) + 2)
    body32 = np.where(t >= s + P - F, np.interp(t - (s + P - F), np.arange(F), xf), body32)
    body = np.interp(np.arange(L) * P / L, np.arange(len(body32)), body32)
    ts = ts_sec * DSP_RATE
    ref2 = at(s + np.arange(F))
    if cyc and cyc <= P / 8: v = s + int((ts - F - s) // cyc) * cyc
    else: v = min(range(int(ts - F - P / 8), int(ts - F), 4), key=lambda x: np.linalg.norm(at(x + np.arange(F)) - ref2))
    n = max(1, int(round((v - s) / P)))
    xt, rho_t = xfade(s, v, F)
    tl = int(np.ceil((end - v) / r))
    tail = at(v + np.arange(tl) * r)
    tail[:int(F / r)] = np.interp(np.arange(int(F / r)) * r, np.arange(F), xt)
    tail[-min(256, tl):] *= np.linspace(1, 0, min(256, tl))
    head = at(lead + np.arange(intro) * r)
    q8 = lambda x: np.clip(np.round(x * gain), -127, 127).astype(int)
    pad = (-L) % 256
    tail_pad = (-tl) % 256
    out = np.concatenate([q8(head), q8(body), np.zeros(pad, int), q8(tail), np.zeros(tail_pad, int)])
    rep = 'intro %d, body %d (lag %.3f of 32 kHz, stretch %+.2f%%, residual %.3f, rho %.2f), %d passes, tail %d (rho %.2f)' % (
        intro, L, P, (L * r / P - 1) * 100, q, rho_b, n, tl, rho_t)
    return (bytes((out & 0xff).astype(np.uint8)), intro // 256, L, (intro + L + pad) // 256, (tl + tail_pad) // 256, n, rep)
def to_pcm8(x, gain, rate, cap=True, trim=True):
    taps = 63
    n = np.arange(taps) - taps // 2
    h = np.sinc(2 * rate * 0.45 / DSP_RATE * n) * np.hamming(taps)
    y = np.convolve(x, h / h.sum(), 'same')
    m = int(len(y) * rate / DSP_RATE)
    y = np.interp(np.arange(m) * DSP_RATE / rate, np.arange(len(y)), y)
    nz = np.nonzero(np.abs(y) * gain > 1)[0]
    if len(nz) and trim: y = y[nz[0]:nz[-1] + 1]
    nz = np.nonzero(np.abs(y) * gain > 2.5)[0]
    if len(nz) and nz[-1] + 1 < len(y):
        y = y[:nz[-1] + 1].copy()
        k = min(256, len(y))
        y[-k:] *= np.linspace(1, 0, k)

    if cap and len(y) > MAX_BLOCKS * 256:
        y = y[:MAX_BLOCKS * 256].copy()
        k = rate // 10
        y[-k:] *= np.linspace(1, 0, k)
    q = np.clip(np.round(y * gain), -127, 127).astype(int)
    q = np.concatenate([q, np.zeros((-len(q)) % 256, dtype=int)])
    return bytes((q & 0xff).astype(np.uint8))
PSG_SYS_ATT = 1
def psg_frames(m):
    fr_len = DSP_RATE / 60
    n = int(len(m) // fr_len)
    rows = []
    freqs = np.fft.rfftfreq(16384, 1 / DSP_RATE)
    band = (freqs > 100) & (freqs < 5000)
    for f in range(n):
        w = m[int(f * fr_len):int((f + 1) * fr_len)].astype(float)
        rms = np.sqrt(np.mean(w ** 2))
        X = np.abs(np.fft.rfft(w * np.hanning(len(w)), 16384))
        rows.append((rms, freqs[band][np.argmax(X[band])]))
    mx = max(r for r, _ in rows) or 1
    out = []
    for rms, hz in rows:
        att = 15 if rms < mx * 1e-3 else min(15, PSG_SYS_ATT + round(-20 * np.log10(rms / mx) / 2))
        out.append((min(1023, max(1, round(3579545 / 32 / hz))), att))
    while out and out[-1][1] == 15: out.pop()
    while out and out[0][1] == 15: out.pop(0)
    return out
PSG_CLOCK = 3579545
PSG_FX_ATT = 1
def psg_script_frames(scripts, insts, max_s=6, mix_noise=False, raw=False, gain_db=0, wave_top=None):
    drv = Driver(insts)
    chans = [Chan(sc, insts) for sc in scripts if sc]
    drv.ch = chans
    voices = [Voice() for _ in chans]
    cycles = []
    for ins in insts:
        loop = np.asarray(ins['pcm'][ins['loop'] or 0:], float)
        sp = np.abs(np.fft.rfft(loop - loop.mean()))
        k = int(np.argmax(sp[1:])) + 1
        cycles.append((1 if sp[1] >= 0.25 * sp[k] else k) / len(loop))
    rows, tick_acc, counter, next_frame = [], 0, 0, 0
    for t in range(0, int(max_s * DSP_RATE), STEP):
        for c, v in zip(chans, voices):
            if c.kof and v.on: v.mode = 'release'
            if c.kon: v.key_on(insts[c.inst])
            c.kon = c.kof = False
        tick_acc += 0x78
        if tick_acc >= 0x100:
            tick_acc -= 0x100
            for c in chans:
                if not c.active: continue
                c.dur = (c.dur - 1) & 0xff
                if not c.dur: drv.exec_script(c)
                elif c.dur == 2 and not c.hold: c.kof = True
                if c.active: drv.chan_env(c)
        for c in chans:
            if c.active: drv.freq_vol(c)
        for k in range(STEP):
            counter += 1
            for c, v in zip(chans, voices):
                if v.on:
                    adsr(v, c.adsr1, c.adsr2, counter)
                    if v.mode == 'release' and v.env == 0: v.on = False
            if counter >= next_frame:
                tones, noises = [], []
                for c, v in zip(chans, voices):
                    amp = v.env / 2047 * sum(drv.volumes(c)) / 254 if v.on else 0
                    amp *= 10 ** (gain_db / 20)
                    att = 15 if amp < 1e-4 else min(15, PSG_FX_ATT + round(-20 * np.log10(amp) / 2))
                    if c.noise or c.inst in (4, 7):
                        hz = (DSP_RATE / RATES[drv.noise_clock] if c.noise and drv.noise_clock
                              else drv.pitch(c) * DSP_RATE / 4096)
                        if wave_top and not c.noise: hz = min(hz, wave_top)
                        noises.append((att, min(hz, PSG_CLOCK / 32 / 4)))
                    else:
                        hz = drv.pitch(c) * DSP_RATE / 4096 * cycles[c.inst]
                        tones.append((min(1023, max(1, round(PSG_CLOCK / 32 / max(hz, 1)))), att))
                assert len(tones) <= 2, 'more than two tone voices'
                tones += [(0, 15)] * (2 - len(tones))
                nz = 0xf000
                if noises:
                    att, hz = min(noises)
                    if mix_noise:
                        p = sum(10 ** (-a / 5) for a, _ in noises if a < 15)
                        att = 15 if p <= 0 else min(15, max(0, round(-5 * np.log10(p))))
                    fixed = [PSG_CLOCK / 512, PSG_CLOCK / 1024, PSG_CLOCK / 2048]
                    per = min(1023, max(1, round(PSG_CLOCK / 32 / max(hz, 1))))
                    opts = [(abs(np.log(max(hz, 1) / f)), m, 0) for m, f in enumerate(fixed)]
                    if tones[1][1] == 15: opts.append((abs(np.log(max(hz, 1) / (PSG_CLOCK / 32 / per))), 3, per))
                    _, mode, per = min(opts)
                    nz = att << 12 | mode << 10 | per
                rows.append((tones[0][0] | tones[0][1] << 12, tones[1][0] | tones[1][1] << 12, nz))
                next_frame = round(len(rows) * DSP_RATE / 60)
        if all(not c.active for c in chans) and all(not v.on for v in voices): break
    if raw: return rows
    silent = lambda r: all(w >> 12 == 15 for w in r)
    while rows and silent(rows[-1]): rows.pop()
    while rows and silent(rows[0]): rows.pop(0)
    peak = min((w >> 12 for r in rows for w in r if w >> 12 != 15), default=15)
    up = max(0, peak - PSG_FX_ATT)
    lift = lambda w: w if w >> 12 == 15 else w - (up << 12)
    return [tuple(lift(w) for w in r) for r in rows]
PSG_ECHO = {0xc5,
            0x00, 0x01,
            0x1e, 0x9e,
            0xb0,
            0x34, 0xaa,
            0x02, 0x36, 0x37, 0x4d, 0x56, 0x66, 0x6e, 0x7b, 0x85, 0x9b, 0xa1, 0xc0, 0xd1, 0xe5, 0xe9, 0xfc}
PSG_TRACK = {0x03, 0x40}
PSG_ENV = {0x4d}
def psg_env(rows, m, rate=DSP_RATE):
    assert all(r[0] >> 12 == 15 and r[1] >> 12 == 15 for r in rows)
    m = np.asarray(m, float)
    on = int(np.flatnonzero(np.abs(m) > np.abs(m).max() * 0.01)[0])
    hop = rate / 60
    lev = [np.sqrt(np.mean(m[on + int(max(0, k - 0.5) * hop):on + int((k + 1.5) * hop)] ** 2)) for k in range(len(rows))]
    top = max(lev)
    return [(r[0], r[1], min(15, round(-10 * np.log10(max(v / top, 1e-3) ))) << 12 | (r[2] & 0xfff)) for r, v in zip(rows, lev)]
def psg_track_frames(m, rate=DSP_RATE):
    w, hop = 2048, rate / 60
    win = np.hanning(w)
    f = np.fft.rfftfreq(w, 1 / rate)
    band = np.where((f >= 109) & (f < 4500))[0]
    frames = []
    for k in range(int(len(m) / hop)):
        a = int(k * hop) - w // 2
        seg = np.zeros(w); s0 = max(0, a); x = m[s0:a + w]; seg[s0 - a:s0 - a + len(x)] = x
        X = np.abs(np.fft.rfft(seg * win)) ** 2
        peaks = sorted((i for i in band if X[i] >= X[i - 1] and X[i] >= X[i + 1]), key=lambda i: -X[i])
        pick = []
        for i in peaks:
            if all(abs(12 * np.log2(f[i] / f[j])) >= 1 for j in pick): pick.append(i)
            if len(pick) == 2: break
        frames.append(([(f[i], X[max(0, i - 2):i + 3].sum()) for i in pick], X[f >= 4500].sum()))
    top = max([p for t, _ in frames for _, p in t] + [n for _, n in frames] + [1e-12])
    att = lambda p: 15 if p <= top * 1e-3 else min(15, max(0, round(-10 * np.log10(p / top) / 2)))
    rows = []
    for tones, n in frames:
        ws = [att(p) << 12 | min(1023, max(1, round(PSG_CLOCK / 32 / hz))) for hz, p in tones]
        rows.append(tuple(ws + [0xf000] * (2 - len(ws)) + [att(n) << 12]))
    silent = lambda r: all(x >> 12 == 15 for x in r)
    while rows and silent(rows[-1]): rows.pop()
    while rows and silent(rows[0]): rows.pop(0)
    peak = min((x >> 12 for r in rows for x in r if x >> 12 != 15), default=15)
    rows = [tuple(att_shift(x, PSG_FX_ATT - peak) for x in r) for r in rows]
    last = list(rows[-1]) if rows else []
    while any(x >> 12 != 15 for x in last):
        last = [x if x >> 12 == 15 else min(15, (x >> 12) + 1) << 12 | (x & 0xfff) for x in last]
        rows.append(tuple(last))
    return rows
PSG_MIX_DB = -12.5
def loud50_db(x, rate):
    n = max(1, int(rate * 0.05))
    x = np.asarray(x, float)
    c = np.concatenate([[0], np.cumsum(x ** 2)])
    p = (c[n:] - c[:-n]).max() / n if len(x) > n else (c[-1] / max(1, len(x)))
    return 10 * np.log10(max(p, 1e-18))
def pcm_level_db(m, battle):
    pk = max(np.abs(m).max(), 1)
    if battle: m = np.tanh(BATTLE_DRIVE * m / pk) / np.tanh(BATTLE_DRIVE) * pk
    return loud50_db(m / pk * 124 / 127, DSP_RATE)
def psg_level_db(words):
    p = [sum(10 ** (-(w >> 12) / 5) for w in fr if w >> 12 != 15) for fr in words]
    best = max((sum(p[k:k + 3]) / 3 for k in range(max(1, len(p) - 2))), default=0)
    return 10 * np.log10(max(best, 1e-18))
def psg_parity(words, m, battle):
    d = psg_level_db(words) + PSG_MIX_DB - pcm_level_db(m, battle)
    peak = min((w >> 12 for fr in words for w in fr if w >> 12 != 15), default=15)
    return max(-peak, int(round(d / 2)))
def att_shift(w, s):
    return w if w >> 12 == 15 else min(15, max(0, (w >> 12) + s)) << 12 | (w & 0xfff)
def psg_echo(rows, echo, delay=5, max_extra=150):
    evol, efb = echo[0] / 128, echo[1] / 128
    amp = lambda w: 0.0 if w >> 12 == 15 else 10 ** (-(w >> 12) / 10)
    dry = [list(r) for r in rows] + [[0xf000] * 3 for _ in range(max_extra)]
    out = []
    for t in range(len(dry)):
        row = []
        for c in range(3):
            best, bw = amp(dry[t][c]), dry[t][c]
            k, g = 1, evol
            while t - k * delay >= 0 and g > 0.01:
                src = dry[t - k * delay][c]
                a = amp(src) * g
                if a > best:
                    best, bw = a, (min(15, round(-10 * np.log10(a))) << 12) | (src & 0xfff)
                k, g = k + 1, g * efb
            row.append(bw if best > 0 else 0xf000)
        out.append(tuple(row))
    while out and all(w >> 12 == 15 for w in out[-1]): out.pop()
    return out

PSG_SOFT = {0x34: (2, False), 0xaa: (2, True)}
def psg_soft(rows, down, rounded):
    if not rounded: return [tuple(att_shift(w, down) for w in r) for r in rows]
    out = [list(r) for r in rows] + [[0xf000] * 3 for _ in range(12)]
    amp = lambda w: 0. if w >> 12 == 15 else 10 ** (-(w >> 12) / 5)
    for c in (0, 1):
        k, n = 0, len(out)
        src = [r[c] for r in out]; p = lambda q: src[q] & 0x3ff if src[q] >> 12 != 15 else 0
        while k < n:
            if not p(k): k += 1; continue
            e = k
            while e < n and p(e) == p(k): e += 1
            if e - k >= 6:
                lv = []
                for q in range(k, e):
                    x = [amp(src[t]) for t in range(max(k, q - 2), min(e, q + 3))]
                    lv.append(min(14, max(0, round(-5 * np.log10(sum(x) / len(x))))))
                lv[0] = max(lv[0], 6)
                for q in range(1, len(lv)): lv[q] = max(lv[q], lv[q - 1] - 2)
                for q in range(len(lv)): out[k + q][c] = min(15, lv[q] + down) << 12 | p(k)
                l, q = min(15, lv[-1] + down) + 1, e
                while l < 15 and q < n and not p(q): out[q][c] = l << 12 | p(k); l += 1; q += 1
            else:
                for q in range(k, e): out[q][c] = min(15, (src[q] >> 12) + down) << 12 | p(k)
            k = e
    while out and all(w >> 12 == 15 for w in out[-1]): out.pop()
    return [tuple(r) for r in out]
SFX_MAX_SEC = {0x3e: (4.8, 0.3),
               0x21: (48 * 256 / 13300, 0.08),
               0xf6: (5.0, 1.0),
               0x63: (2.2, 0.7),
               0x8f: (2.5, 0.7),
               0x67: (2.2, 0.5),
               0xba: (2.6, 0.4)}
HALF_SHARE = 0.10
FULL_RATE = {0xe9}

BUZZ_OVER, BUZZ_GAIN = 3.0, 3.0
def buzz(m, held, quad):
    import adpcmfx
    own, h, q = adpcmfx.treble(m, DSP_RATE), adpcmfx.treble(*adpcmfx.dac(held)), adpcmfx.treble(*adpcmfx.dac(quad))
    return h - own > BUZZ_OVER and h - q >= BUZZ_GAIN, 'treble own %.1f, held %.1f, smoothed %.1f dB' % (own, h, q)
def hold2(pcm): return np.repeat(np.frombuffer(bytes(pcm), np.int8), 2).tobytes()
TAIL_MIN, TAIL_THR, TAIL_FADE = 5 * 1024, 0.10, 0.1
def pcm_high_share(pcm, rate, f0=3300):
    y = np.frombuffer(pcm, dtype=np.int8).astype(float)
    P = np.abs(np.fft.rfft(y)) ** 2
    f = np.fft.rfftfreq(len(y), 1 / rate)
    return P[f > f0].sum() / max(P.sum(), 1e-9)
def tail_trim(pcm, rate):
    y = np.frombuffer(pcm, dtype=np.int8).astype(float)
    w, hp = int(0.04 * rate), int(0.02 * rate)
    st = list(range(0, max(1, len(y) - w + 1), hp))
    r = np.array([np.sqrt(np.mean(y[s:s + w] ** 2)) for s in st])
    cut = min(len(y), st[int(np.nonzero(r >= TAIL_THR * r.max())[0][-1])] + w)
    f = min(int(TAIL_FADE * rate), len(y) - cut)
    k = y[:cut + f].copy()
    if f: k[cut:] *= np.linspace(1, 0, f)
    k = np.concatenate([k, np.zeros((-len(k)) % 256)])
    return bytes((np.clip(np.round(k), -127, 127).astype(int) & 0xff).astype(np.uint8))

WAVES_TOP = float(os.environ.get('WAVES_TOP', 32000))

PITCH_SFX = {0x4e: [(list(range(9)), 1)],
             0xcd: [([0], 0), (list(range(1, 7)), 1)]}
PITCH_PAD = 64
def voice_trace(i, insts):
    drv = Driver(insts)
    chans = [Chan(s, insts) for s in sfx_script(i) if s]
    drv.ch = chans
    acc, rows = 0, []
    for period in range(int(6 * DSP_RATE / STEP)):
        c = chans[-1]
        kon, kof = c.kon, c.kof
        for x in chans: x.kon = x.kof = False
        acc += 0x78
        if acc >= 0x100:
            acc -= 0x100
            for x in chans:
                if not x.active: continue
                x.dur = (x.dur - 1) & 0xff
                if not x.dur: drv.exec_script(x)
                elif x.dur == 2 and not x.hold: x.kof = True
                if x.active: drv.chan_env(x)
        for x in chans:
            if x.active: drv.freq_vol(x)
        rows.append((drv.pitch(c), kon, kof))
        if not any(x.active for x in chans) and period > 10: break
    return rows
def pitch_build(i, insts):
    rows = voice_trace(i, insts)
    x = render_sfx(sfx_script(i), insts, (0, 0))
    pk = max(np.abs(x).max(), 1)
    if i not in FIELD_IDS:
        x = np.tanh(BATTLE_DRIVE * x / pk) / np.tanh(BATTLE_DRIVE) * pk
    x = x * 124 * SFX_LEVEL.get(i, 1.0) / pk
    p = np.repeat(np.array([r[0] for r in rows], float), STEP)
    p = np.concatenate([p, np.full(max(0, len(x) - len(p)), p[-1])])[:len(x)]
    kon = [k for k, r in enumerate(rows) if r[1]]
    kof = [next((j for j in range(a + 1, len(rows)) if rows[j][2]), len(rows)) for a in kon]
    p0 = max(r[0] for r in rows) * 1.004
    per = STEP / DSP_RATE
    rate = OUT_RATE // 2
    starts = [a * STEP for a in kon] + [len(x)]
    taps = 63
    h = np.sinc(2 * rate * 0.45 / DSP_RATE * (np.arange(taps) - taps // 2)) * np.hamming(taps)
    stored = []
    for notes_, m in PITCH_SFX[i]:
        a, b = starts[m], starts[m + 1]
        tau = np.concatenate([[0], np.cumsum(p[a:b] / p0)])[:-1]
        y = np.interp(np.arange(int(tau[-1])), tau, x[a:b])
        y = np.convolve(y, h / h.sum(), 'same')
        y = np.interp(np.arange(int(len(y) * rate / DSP_RATE)) * DSP_RATE / rate, np.arange(len(y)), y)
        stored.append(y)
    group = {k: g for g, (ns, _) in enumerate(PITCH_SFX[i]) for k in ns}
    f_on = [int(round(a * per * 60)) for a in kon]
    n_fr = int(np.ceil(len(rows) * per * 60))
    steps = [0] * n_fr
    notes, need = [], [0] * len(stored)
    for k, f0 in enumerate(f_on):
        f1 = min(f_on[k + 1] if k + 1 < len(f_on) else n_fr, int(round((kof[k] * per + 0.008) * 60)))
        pos = 0.0
        for f in range(f0, f1):
            r = min(len(rows) - 1, max(kon[k], int(f / 60 / per)))
            s = min(255, max(1, int(round(rows[r][0] / p0 * 256))))
            steps[f] = s
            pos += s / 256 * rate / 60
        units = -(-(f1 - f0) * OUT_RATE // (60 * 128)) + 1
        assert units < 128
        notes.append((f0, group[k], units))
        need[group[k]] = max(need[group[k]], int(pos) + rate // 60)
    out = []
    for g, y in enumerate(stored):
        q = np.clip(np.round(y), -127, 127).astype(int)
        q = np.concatenate([q, np.zeros(max(0, need[g] - len(q)) + PITCH_PAD, dtype=int)])
        q = np.concatenate([q, np.zeros((-len(q)) % 256, dtype=int)])
        out.append(bytes((q & 0xff).astype(np.uint8)))
    while steps and not steps[-1]: steps.pop()
    return out, steps, notes
HYBRID = {0xcf, 0x3a, 0x53, 0x68, 0x6f, 0x10, 0x31, 0x30, 0xc6, 0x73, 0xac}
HYB_FINE = {0xac: ('square', 'echo'), 0x73: ('echo',)}
HYB_LONG = {0x73: 8}
HYB_JOIN = 48
def hybrid_long(units, y, hz, wlen, amp, scale):
    m, on = units * HYB_LEN, [k for k, a in enumerate(amp) if a > 0]
    k0, flat = on[0], [k for k in on if amp[k] > .97 * max(amp)]
    ka, kb = flat[0] + 1, flat[-1]
    f = np.interp(np.arange(int(len(amp) / 60 * DSP_RATE)), (np.arange(len(hz)) + .5) * STEP, hz) / wlen
    top = max(f[int(k / 60 * DSP_RATE)] for k in on) * 256 / 255
    p0 = HYB_RATE * int(m * top / HYB_RATE + 1) / m
    X = np.fft.rfft(y); X[np.fft.rfftfreq(len(y), 1 / DSP_RATE) > .46 * HYB_RATE] = 0; y = np.fft.irfft(X, len(y))
    pos = np.cumsum(f / p0) * HYB_RATE / DSP_RATE
    at = lambda k: pos[int(k / 60 * DSP_RATE)]
    src = np.interp(np.arange(int(at(k0)), int(pos[min(len(y), len(pos)) - 1])), pos[:len(y)], y[:len(pos)])
    a0, a1 = int(at(ka) - at(k0)), int(at(kb) - at(k0)) - m
    err = lambda a: ((src[a - HYB_JOIN:a] - src[a + m - HYB_JOIN:a + m]) ** 2).sum() / (src[a - HYB_JOIN:a] ** 2).sum()
    steps = [min(255, max(1, round(f[int(k / 60 * DSP_RATE)] / p0 * 256))) if a > 0 else 0 for k, a in enumerate(amp)]
    run = np.cumsum([s / 256 * HYB_RATE / 60 for s in steps]); gone = run[kb - 1]
    late = lambda a: ((a + m - gone) % m) / (steps[kb] / 256 * HYB_RATE / 60)
    a = min((a for a in range(max(a0, HYB_JOIN), a1) if late(a) < 2), key=err)
    r = np.linspace(0, 1, HYB_JOIN); head = src[:a + m].copy()
    head[-HYB_JOIN:] = head[-HYB_JOIN:] * (1 - r) + src[a - HYB_JOIN:a] * r
    ring = np.interp(np.arange(int(run[on[-1]] - gone) + HYB_LEN), run[kb - 1:on[-1] + 1] - gone, np.array(amp[kb - 1:on[-1] + 1]) / max(amp))
    ring = np.concatenate([np.ones(HYB_LEN // 2), ring]); more = np.resize(head[a:], len(ring)) * ring
    pad = -(a + m) % HYB_LEN
    q = np.concatenate([np.zeros(pad), head, more, np.zeros(HYB_LEN * 2)]); q = np.concatenate([q, np.zeros(-len(q) % 256)])
    data = bytes((np.clip(np.round(q * scale / 32768 * 124), -127, 127).astype(int) & 255).astype(np.uint8))
    end, last = (pad + a + m) // HYB_LEN - 1, len(q) // HYB_LEN - 1; assert last < 256
    print('hybrid loop: %d samples from %d, join %.2f, %.1f frames late, %d bytes' % (m, pad + a, err(a), late(a), len(data)))
    return [(0xf000 | (k == k0) << 9 | (last if k >= kb else end), 0xf000 | s) if s else (0xf000, 0xf000) for k, s in enumerate(steps)], data
HYB_LEN, HYB_RATE = 64, OUT_RATE / 2
HYB_CYCLES = [1, 2, 3, 4, 6, 8, 12, 16, 20, 24, 28]
HYB_FLOOR = 15
HYB_TOP = HYB_CYCLES[-1] * HYB_RATE / HYB_LEN * 255 / 256
def hybrid_frames(i, insts):
    rows, made, periods, solo = [], [], [0], []
    class D(Driver):
        def volumes(self, c):
            v = super().volumes(c); c.now = sum(v) / 256
            k = self.ch.index(c); solo[k].append((c.now, [], self.pitch(c) * DSP_RATE / 4096, made[k].env / 2047 * c.now if made[k].on else 0)); return v
        def freq_vol(self, c):
            k = self.ch.index(c)
            if made[k].ons != getattr(c, 'ons', 0): c.ons = made[k].ons; c.fresh = True
            if k == next(j for j, x in enumerate(self.ch) if x.active):
                t = periods[0] * STEP / DSP_RATE; periods[0] += 1
                while len(rows) <= t * 60:
                    rows.append([(x.noise or x.inst in (4, 7), DSP_RATE / RATES[self.noise_clock] if x.noise and self.noise_clock else self.pitch(x) * DSP_RATE / 4096,
                                  v.env / 2047 * getattr(x, 'now', 0) if v.on else 0, x.inst, getattr(x, 'fresh', False)) for x, v in zip(self.ch, made)])
                    for x in self.ch: x.fresh = False
            super().freq_vol(c)
    global Voice
    keep = Voice
    class V(keep):
        def __init__(self): self.k = len(made); made.append(self); solo.append([]); super().__init__(); self.ons = 0
        def key_on(self, ins): super().key_on(ins); self.ons += 1
        def __setattr__(self, n, v):
            if n == 'out' and solo[self.k]: solo[self.k][-1][1].append(v)
            object.__setattr__(self, n, v)
    d = D(insts); d.ch = [Chan(s, insts) for s in sfx_script(i) if s]
    Voice = V
    try: m = render(d.ch, d, insts, (0, 0))
    finally: Voice = keep
    alone = []
    for p in solo:
        y = np.zeros((len(p), STEP))
        for k, (vol, o, _, _) in enumerate(p): y[k, :len(o[:STEP])] = np.array(o[:STEP], float) * vol
        alone.append((y.ravel(), np.array([q[2] for q in p])))
    for k, f in enumerate(rows):
        a = int(k / 60 * DSP_RATE / STEP); b = max(a + 1, int((k + 1) / 60 * DSP_RATE / STEP))
        for j, p in enumerate(solo): f[j] = f[j][:2] + (float(np.sqrt(np.mean([q[3] ** 2 for q in p[a:b]] or [0]))),) + f[j][3:]
    return rows, alone, max(np.abs(m).max(), 1)
def hybrid_loop(spans, wlen, n):
    pw, tot = np.zeros(HYB_LEN // 2), 0
    for y, hz, amp, f0 in spans:
        a, b = int(f0 / 60 * DSP_RATE), min(len(y), int((f0 + len(amp)) / 60 * DSP_RATE))
        if b - a < 256: continue
        t = np.arange(a, b)
        X = np.fft.rfft(y[a:b]); fr = np.fft.rfftfreq(b - a, 1 / DSP_RATE); X[fr > HYB_RATE / 2] = 0
        z = np.fft.irfft(X, b - a) / np.maximum(np.interp(t / DSP_RATE * 60 - f0, np.arange(len(amp)) + .5, amp), max(amp) / 16)
        ph = np.cumsum(np.interp(t, (np.arange(len(hz)) + .5) * STEP, hz)) / wlen / DSP_RATE / n
        G = 256
        q = np.interp(np.arange(int(ph[-1] * G)) / G, ph, z)
        N = next((G * r for r in (8, 4, 2, 1) if len(q) >= G * r), 0)
        if not N: q = np.pad(q, (0, G - len(q))); N = G
        w = np.hanning(N); r = N // G
        for k in range(0, len(q) - N + 1, N // 2):
            P = np.abs(np.fft.rfft(q[k:k + N] * w)) ** 2 * 2 / (w ** 2).sum() / N
            for h in range(1, HYB_LEN // 2): pw[h] += P[int(np.ceil((h - .5) * r)):int(np.ceil((h + .5) * r))].sum()
            tot += 1
    if not tot or not pw.max(): return np.zeros(HYB_LEN)
    pw /= tot; pw[pw < pw.max() / 100] = 0
    h = np.nonzero(pw)[0]; x = np.arange(HYB_LEN) / HYB_LEN
    return sum(np.sqrt(2 * pw[j]) * np.cos(2 * np.pi * (j * x - k * k / (2 * len(h)))) for k, j in enumerate(h))
HYB_BANDS = [60, 125, 250, 500, 1000, 2000, 3200, 6000]
def band_power(y):
    P = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2 / len(y) ** 2 * 16 / 3; f = np.fft.rfftfreq(len(y), 1 / DSP_RATE)
    return np.array([P[(f >= a) & (f < b)].sum() for a, b in zip(HYB_BANDS, HYB_BANDS[1:])])

def psg_noise_bands(n, _memo={}):
    if n not in _memo:
        c = PSG_CLOCK / 32 / n; f = np.arange(HYB_BANDS[0], HYB_BANDS[-1], 5.); P = 2 / c * np.sinc(f / c) ** 2 * 5 * 10 ** (PSG_MIX_DB / 10)
        _memo[n] = np.array([P[(f >= a) & (f < b)].sum() for a, b in zip(HYB_BANDS, HYB_BANDS[1:])])
    return _memo[n]
def hybrid_noise(rows, alone, top):
    out, short = [], 0
    n = DSP_RATE // 15
    for k, f in enumerate(rows):
        nz = [j for j, v in enumerate(f) if v[0] and v[2] * top > .01]
        if not nz: out.append(15 << 12 | 3 << 10 | 1023); continue
        a = max(0, int((k - 1.5) / 60 * DSP_RATE)); want = 0
        for j in nz:
            amp = [rows[q][j][2] if rows[q][j][0] else 0 for q in range(max(0, k - 1), min(len(rows), k + 3))]
            y = alone[j][0][a:a + n] * top / 32768
            if len(y) > 256: want = want + band_power(y) * min(4, f[j][2] ** 2 / max(np.mean(np.square(amp)), 1e-9))
        div = [min(1023, max(4, int(round(PSG_CLOCK / 32 / max(f[j][1], 1))))) for j in nz]
        if np.ndim(want) == 0: out.append(15 << 12 | 3 << 10 | div[0]); continue
        def fit(d):
            p = psg_noise_bands(d); g = want.sum() / p.sum()
            return np.abs(10 * np.log10((want + want.max() / 1e3) / (p * min(1, g) + want.max() / 1e3))).sum()
        d = div[0] if len(set(div)) == 1 else min({int(round(x)) for x in np.geomspace(min(div), max(div), 9)}, key=fit)
        g = 10 * np.log10(want.sum() / psg_noise_bands(d).sum() + 1e-9); short = max(short, g)
        out.append((15 if g < -29 else min(14, max(0, int(round(-g / 2))))) << 12 | 3 << 10 | d)
    return out, short
def hybrid_build(i, insts, cut=None):
    rows, alone, pk = hybrid_frames(i, insts)
    top = 32767 / pk
    noise, short = hybrid_noise(rows, alone, top)
    fine, dry = HYB_FINE.get(i, ()), len(rows)
    if 'square' in fine:
        for v in range(len(alone)):
            t = [k for k, f in enumerate(rows) if not f[v][0] and f[v][2] > 0]
            rm = {k: float(np.sqrt(np.mean(np.square(alone[v][0][int(k / 60 * DSP_RATE):int((k + 1) / 60 * DSP_RATE)])) if len(alone[v][0]) > int(k / 60 * DSP_RATE) else 0)) for k in t}
            for k in t: rows[k][v] = rows[k][v][:2] + (rm[k] / 32768,) + rows[k][v][3:]
    if 'echo' in fine:
        noise = [r[2] for r in psg_echo([(0xf000, 0xf000, z) for z in noise], ECHO_BATTLE)]
        evol, efb = ECHO_BATTLE[0] / 128, ECHO_BATTLE[1] / 128
        src = [list(f) for f in rows]
        for k in range(dry + 60):
            if k >= dry: rows.append([(v[0], v[1], 0., v[3], False) for v in src[-1]])
            for v in range(len(alone)):
                g, d = evol, k - 5
                while d >= 0 and g > .02:
                    if d < dry and not src[d][v][0] and src[d][v][2] * g > rows[k][v][2] and (k >= dry or not rows[k][v][0]):
                        rows[k][v] = src[d][v][:2] + (src[d][v][2] * g, src[d][v][3], False)
                    g, d = g * efb, d - 5
        noise += [0xf000] * (len(rows) - len(noise)); rows += [[(v[0], v[1], 0., v[3], False) for v in src[-1]] for _ in range(len(noise) - len(rows))]
    top /= 10 ** ((min(6, short / 2) if cut is None else cut) / 20)
    lev = lambda a: HYB_FLOOR if a * top <= 10 ** (-HYB_FLOOR / 10) else max(0, int(round(-10 * np.log10(min(1, a * top)))))
    wlen = lambda ins: len(insts[ins]['pcm']) - (insts[ins]['loop'] or 0)
    for f in rows:
        for j, k in ((0, 1), (1, 0)):
            if len(f) > 1 and not f[0][0] and not f[1][0] and f[0][3] == f[1][3] and f[j][2] >= f[k][2] > 0 and abs(f[0][1] - f[1][1]) < .06 * f[0][1]:
                f[j] = f[j][:2] + (float(np.hypot(f[j][2], f[k][2])),) + f[j][3:]; f[k] = f[k][:2] + (0,) + f[k][3:]; break
    loud = max([v[2] * top for f in rows for v in f if not v[0]] + [1e-9]); top /= loud
    pick, v0 = [], None
    for f in rows:
        t = [k for k, v in enumerate(f) if not v[0] and lev(v[2]) < HYB_FLOOR]
        k = max(t, key=lambda k: f[k][2], default=None)
        if v0 in t and f[k][2] < 1.5 * f[v0][2]: k = v0
        pick.append(k); v0 = k
    hz = [None if k is None else f[k][1] / wlen(f[k][3]) for f, k in zip(rows, pick)]
    cap = 0 if 'square' in fine else HYB_TOP
    hits, k = [], 0
    while k < len(rows):
        if hz[k] is None or hz[k] > cap: k += 1; continue
        v, ins, e, lo, hi, l = pick[k], rows[k][pick[k]][3], k, 9e9, 0, 99
        while e < len(rows) and pick[e] == v and rows[e][v][3] == ins and hz[e] <= HYB_TOP and max(hi, hz[e]) <= 16 * min(lo, hz[e]):
            q = lev(rows[e][v][2])
            if e > k and rows[e][v][4] and q < l - 1: break
            lo, hi, l = min(lo, hz[e]), max(hi, hz[e]), q; e += 1
        hits.append((range(k, e), ins, next(n for n in HYB_CYCLES if hi <= n * HYB_RATE / HYB_LEN * 255 / 256), v)); k = e
    lv = [HYB_FLOOR if k is None else lev(f[k][2]) for f, k in zip(rows, pick)]
    lad, spans = {}, {}
    for h, ins, n, v in hits:
        e = lad.setdefault((ins, n, lv[h[0]] % 4), [99, 0]); ls = [lv[k] for k in h]
        e[0], e[1] = min(e[0], *ls), max(e[1], *ls)
        if h[0] < dry: spans.setdefault((ins, n), []).append(alone[v] + ([rows[k][v][2] for k in h if k < dry], h[0]))
    data, at = b'', {}
    for (ins, n, r), (a, b) in sorted(lad.items()):
        y = hybrid_loop(spans[ins, n], wlen(ins), n) * loud; y *= min(1, 32767 / max(np.abs(y).max(), 1))
        a -= (a - r) % 4
        for l in range(a, b + 1):
            at[ins, n, r, l] = len(data) // HYB_LEN
            data += bytes((np.clip(np.round(y / 32768 * 124 * 10 ** (-max(l, 0) / 10)), -127, 127).astype(int) & 255).astype(np.uint8))
        data += data[-HYB_LEN:]
        data += bytes(-len(data) % 256)
    w = [[0xf000, 0xf000] for _ in rows]
    for h, ins, n, v in hits:
        for k in h:
            c = at[ins, n, lv[h[0]] % 4, lv[k]]; assert c < 256 and (k != h[0] or c % 4 == 0)
            w[k] = [0xf000 | (k == h[0]) << 9 | c, 0xf000 | max(1, min(255, int(round(hz[k] / (n * HYB_RATE / HYB_LEN) * 256))))]
    if i in HYB_LONG:
        v = hits[0][3]; assert all(h[3] == v for h in hits)
        w, data = hybrid_long(HYB_LONG[i], *alone[v], wlen(hits[0][1]), [rows[k][v][2] if hz[k] is not None and lv[k] < HYB_FLOOR and any(k in h[0] for h in hits) else 0 for k in range(len(rows))], top * loud)
        for k in range(4, len(noise)):
            l = [z >> 12 for z in noise[max(0, k - 3):k + 4]]; p = noise[k - 1] >> 12
            if noise[k] >> 12 < 12: noise[k] = (p if abs(sum(l) / len(l) - p) < .75 else noise[k] >> 12) << 12 | noise[k] & 0xfff
    psg = lambda want: 15 if want < .03 else min(14, max(0, int(round(-10 * np.log10(want)))))
    div = lambda hz: min(1023, max(4, int(round(PSG_CLOCK / 32 / max(hz, 1)))))
    for k, f in enumerate(hz):
        if f is not None and f > cap:
            v = rows[k][pick[k]]
            if 'square' in fine: w[k][0] = psg(v[2] * top * loud / 10 ** (PSG_MIX_DB / 20)) << 12 | div(f); continue
            x = np.asarray(insts[v[3]]['pcm'][insts[v[3]]['loop'] or 0:], float) / 32768
            w[k][0] = psg(v[2] * top * loud * np.sqrt(2) * np.abs(np.fft.rfft(x))[1] / len(x) / 10 ** (PSG_MIX_DB / 20)) << 12 | div(f)
    out = [(w0, w1, z) for (w0, w1), z in zip(w, noise)]
    silent = lambda r: r[0] >> 12 == 15 and r[1] == 0xf000 and r[2] >> 12 == 15
    while silent(out[-1]): out.pop()
    while silent(out[0]): out.pop(0)
    return out, data
PSG_LIVE = {0xa5}
SFX_SHARE = {0xad: 0x1f, 0x8f: 0x1f,
             0x78: 0x98,
             0xcb: 0x7d}
def share_blocks(n, rate, src, src_rate):
    end = n * src_rate / rate
    x = np.array([v - 256 if v > 127 else v for v in src], float)
    if len(x) <= end: return len(x) // 256
    lo = max(1, int(end - min(0.4 * src_rate, end / 5)) // 256 + 1)
    hi = min(len(x) // 256, int(end + 0.1 * src_rate) // 256)
    q = src_rate // 100
    return min(range(lo, hi + 1), key=lambda b: np.sum(x[b * 256 - q:b * 256] ** 2))
_base = None
def _insts(i=None):
    global _base
    if _base is None: _base = load_samples()
    return song_insts(_base, SFX_SONG[i]) if i in SFX_SONG else _base
def effect_mix(i):
    m = render_sfx(sfx_script(i), _insts(i), ECHO_FIELD if i in FIELD_IDS else ECHO_BATTLE)
    if i in SFX_MAX_SEC and is_pcm(i):
        sec, fade = SFX_MAX_SEC[i]
        n, f = int(sec * DSP_RATE), int(fade * DSP_RATE)
        if len(m) > n:
            m = m[:n].copy()
            m[n - f:] *= np.linspace(1, 0, f)
    return m
def is_pcm(i):
    return i in SFX_IDS and i not in PSG_LIVE and i not in PITCH_SFX
def pcm_job(i, full=False):
    import adpcmfx
    m, lines = effect_mix(i), []
    full = full or i in FULL_RATE
    half = high_share(m) < 0.005 and not full
    rate = OUT_RATE // 2 if half else OUT_RATE
    pk = max(np.abs(m).max(), 1)
    if i not in FIELD_IDS:
        d = DRIVE.get(i, BATTLE_DRIVE)
        m = np.tanh(d * m / pk) / np.tanh(d) * pk
    played = loop = None
    if i in LOOP_SFX:
        if not half and pcm_high_share(to_pcm8(m, 124 * SFX_LEVEL.get(i, 1.0) / pk, rate), rate) < HALF_SHARE:
            half, rate = True, OUT_RATE // 2
        was = len(to_pcm8(m, 124 * SFX_LEVEL.get(i, 1.0) / pk, rate, cap=False))
        pcm, ib, body, ta, tb, n, rep = loop_build(m, 124 * SFX_LEVEL.get(i, 1.0) / pk, rate, LOOP_SFX[i])
        fr = lambda b: int(round(b * 60 / rate))
        t0 = ib * 256 + n * body
        endless = i in LOOP_ENDLESS
        parts = [pcm[:ib * 256], pcm[ib * 256:ta * 256]] + ([] if endless else [pcm[ta * 256:]])
        enc = [adpcmfx.encode(p, half) for p in parts]
        dec = [adpcmfx.decode(e, len(p), half) for e, p in zip(enc, parts)]
        quad = 0
        if half:
            around = [(b'', parts[1]), (b'', b'')] + ([] if endless else [(parts[1], b'')])
            qe = [adpcmfx.encode_quad(p, a, b) for p, (a, b) in zip(parts, around)]
            qd = [adpcmfx.decode_quad(e, len(p)) for e, p in zip(qe, parts)]
            line = lambda d: d[0] + d[1] * 3 + (b'' if endless else d[2])
            yes, why = buzz(m, line([hold2(d) for d in dec]), line(qd))
            if yes:
                enc, quad = qe, adpcmfx.QUAD_START
                lines.append('buzz $%02X: %s: smoothed' % (i, why))
        enc = [e + bytes(-len(e) % 256) for e in enc]
        loop = ('    { 0x%02X, %d, %d, %d, %d, %d, %d, %d, %d },' % (
            (i, ib, len(enc[0]) // 256, len(enc[0]) // 256, body // 256, body, 65535, 65535, 65535) if endless else (
            i, ib, len(enc[0]) // 256, len(enc[0] + enc[1]) // 256, tb, body,
            fr(ib * 256 + (n - 0.5) * body), fr(t0 + tb * 128), fr(t0 + tb * 256) + 3)))
        lines.append('loop $%02X: %d -> %d bytes, coded %d%s: %s' % (i, was, len(pcm), sum(map(len, enc)), ' (half rate)' if half else '', rep))
        played = dec[0] + dec[1][:body] * n + (b'' if endless else dec[2])
        return b''.join(enc), b''.join(dec), rate, half, True, played, loop, lines, quad
    else:
        pcm = to_pcm8(m, 124 * SFX_LEVEL.get(i, 1.0) / pk, rate)
        was, to_half = len(pcm), not half and not full and pcm_high_share(pcm, rate) < HALF_SHARE
        if to_half:
            half, rate = True, OUT_RATE // 2
            pcm = to_pcm8(m, 124 * SFX_LEVEL.get(i, 1.0) / pk, rate)
        if was >= TAIL_MIN:
            pcm = tail_trim(pcm, rate)
        if len(pcm) != was:
            lines.append('rom $%02X: %d -> %d bytes%s' % (i, was, len(pcm), ' (to half rate)' if to_half else ''))
    blocks = len(pcm) // 256
    coded = (os.environ.get('FF6GEN_ADPCMFX', '1') != '0'
             and not adpcmfx.source_features(i, sfx_script, CMD_BYTES, ()) & adpcmfx.KEEP_RAW)
    raw_pcm = pcm
    if half and coded:
        enc = adpcmfx.encode_quad(pcm)
        yes, why = buzz(m, hold2(adpcmfx.decode(adpcmfx.encode(pcm, True), len(pcm), True)), adpcmfx.decode_quad(enc, len(pcm)))
        if yes:
            enc += bytes((-len(enc)) % 256)
            f = pcm_job(i, True)
            if len(f[0]) <= len(enc):
                return f[:7] + (lines + ['buzz $%02X: %s: full rate, %d bytes' % (i, why, len(f[0]))],) + f[8:]
            lines.append('buzz $%02X: %s: smoothed, %d -> %d bytes' % (i, why, len(pcm), len(enc)))
            return bytes(enc), bytes(raw_pcm), rate, half, True, played, loop, lines, adpcmfx.QUAD_START
    if coded:
        enc = adpcmfx.encode(pcm, half)
        assert len(adpcmfx.decode(enc, blocks * 256, half)) == blocks * 256
        enc += bytes((-len(enc)) % 256)
        if len(enc) >= len(pcm):
            coded = False
            lines.append('raw $%02X: %d bytes, coded would be %d' % (i, len(pcm), len(enc)))
    if coded:
        pcm = enc
        lines.append('coded $%02X: %d -> %d bytes, %.1f dB' % (i, len(raw_pcm), len(pcm),
               adpcmfx.snr(raw_pcm, adpcmfx.decode(pcm, blocks * 256, half))))
    return bytes(pcm), bytes(raw_pcm), rate, half, coded, played, loop, lines, 0
def psg_job(system, i):
    m = render_sfx([SYSTEM_SCRIPTS[i]] if system else sfx_script(i), _insts(), (0, 0))
    fr = psg_frames(m)
    s = psg_parity([[p | a << 12] for p, a in fr], m, not system and i not in FIELD_IDS)
    return ([(p, a if a == 15 else min(15, max(0, a + s))) for p, a in fr],
            ['PSG %s $%02X: %+d steps for its PCM level' % ('system' if system else 'game', i, s)])
def script_job(i):
    if i in HYBRID:
        fr, data = hybrid_build(i, _insts(i))
        if not data: return [tuple(q) for q in fr], ['PSG from the voices $%02X: %d frames' % (i, len(fr))], None
        return fr, ['hybrid $%02X: %d frames, loops %d bytes' % (i, len(fr), len(data))], data
    m = effect_mix(i)
    if i in PSG_TRACK:
        ml = np.asarray(m, float)
        if i not in FIELD_IDS:
            pk = max(np.abs(ml).max(), 1); ml = np.tanh(BATTLE_DRIVE * ml / pk) / np.tanh(BATTLE_DRIVE) * pk
        fr = psg_track_frames(ml)
    else:
        fr = psg_script_frames(sfx_script(i), _insts(i))
        if i in PSG_ECHO: fr = psg_echo(fr, ECHO_FIELD if i in FIELD_IDS else ECHO_BATTLE)
        if i in PSG_ENV: fr = psg_env(fr, m)
    s = psg_parity(fr, m, i not in FIELD_IDS)
    fr = [tuple(att_shift(w, s) for w in r) for r in fr]
    if i in PSG_SOFT: fr = psg_soft(fr, *PSG_SOFT[i])
    return fr, ['PSG script $%02X: %+d steps for its PCM level' % (i, s), 'PSG script $%02X: %d frames' % (i, len(fr))], None
def pitch_job(i): return pitch_build(i, _insts())
def choco_job():

    mml = open(os.path.join(DISASM, 'assets/mml/song/chocobos_running.mml'), encoding='utf8').read()
    mml = re.sub(r';(\d)\b', ']', re.sub(r'\$(\d)\b', '[8 ', mml))
    d, ch = mml_to_akao(mml.splitlines(True))['_default_'][:2]
    return render_sfx([bytes(d[ch[k]:ch[k + 1]]) + b'\xeb' for k in range(1, 6)], _insts(), (17, 80))
def main():
    import adpcmfx
    from concurrent.futures import ProcessPoolExecutor
    out = sys.argv[1]
    wav = sys.argv[2] if len(sys.argv) > 2 else None
    with ProcessPoolExecutor(os.cpu_count() or 4) as ex:
        choco = ex.submit(choco_job)
        pit = {i: ex.submit(pitch_job, i) for i in sorted(PITCH_SFX) if i in SFX_IDS}
        pcm_jobs = {i: ex.submit(pcm_job, i) for i in SFX_IDS if is_pcm(i)}
        psg = {(k, i): ex.submit(psg_job, k, i) for k, ids in ((True, sorted(SYSTEM_IDS)), (False, PSG_IDS)) for i in ids}
        scripts = {i: ex.submit(script_job, i) for i in SCRIPT_IDS}
    def say(lines):
        for l in lines: vprint(l)
    c = [''
         '', '#include "sfx_spc.h"']
    h = ['#pragma once', '#include <genesis.h>',
         '',
         '',
         'typedef struct { const u8 *pcm; u16 blocks; bool half; bool coded; const char *name; } SfxPcm;',
         'extern const SfxPcm sfx_pcm[256];',
         '',
         'typedef struct { u16 n; const u16 *f; const char *name; } SysPsg;',
         'extern const SysPsg sys_psg[%d];' % (max(SYSTEM_IDS) + 1),
         '',
         '#define NUM_GAME_PSG %d' % len(PSG_IDS),
         'extern const u8 game_psg_id[%d];' % max(1, len(PSG_IDS)),
         'extern const SysPsg game_psg[%d];' % max(1, len(PSG_IDS)),
         '',
         '',
         '#define NUM_GAME_SCR %d' % len(SCRIPT_IDS),
         'extern const u8 game_scr_id[%d];' % max(1, len(SCRIPT_IDS)),
         'extern const SysPsg game_scr[%d];' % max(1, len(SCRIPT_IDS))]
    inc = open(os.path.join(DISASM, 'src/sound/sfx.inc')).read()
    names = {('sfx', int(m.group(2), 16)): m.group(1).replace('_', ' ')
             for m in re.finditer(r'^\s*(\w+)\s*;\s*\$([0-9a-f]{2})', inc, re.M)}
    names.update({('sys', 0): 'MENU SELECT', ('sys', 1): 'MENU CURSOR', ('sys', 2): 'MENU ERROR', ('sys', 3): 'MENU SUCCESS', ('sys', 0x0c): 'REFLECT'})
    tbl = {'sfx': {}}
    blob_items = {}
    total = 0
    loops = []
    raws, starts = {}, {}
    for i, job in pcm_jobs.items():
        kind = 'sfx'
        pcm, raw_pcm, rate, half, coded, played, loop, lines, at = job.result()
        say(lines)
        if loop: loops.append(loop)
        name = '%s_%02x_pcm' % (kind, i)
        blocks = len(raw_pcm) // 256
        total += len(pcm)
        tbl[kind][i] = (name, blocks, half, coded, names.get((kind, i), '?'))
        blob_items[name] = bytes(pcm)
        starts[name] = at
        raws[i] = (bytes(v & 0xff for v in raw_pcm), rate)
        if wav:
            import wave
            w = wave.open(os.path.join(wav, name + '.wav'), 'wb')
            w.setnchannels(1); w.setsampwidth(1); w.setframerate(rate)
            w.writeframes(bytes((v + 128) & 0xff for v in raw_pcm)); w.close()
            if played:
                w = wave.open(os.path.join(wav, name + '_played.wav'), 'wb')
                w.setnchannels(1); w.setsampwidth(1); w.setframerate(rate)
                w.writeframes(bytes((v + 128) & 0xff for v in played)); w.close()
    for i, src in SFX_SHARE.items():
        if i not in SFX_IDS or src not in SFX_IDS: continue
        assert src not in LOOP_SFX and i not in LOOP_SFX and src not in SFX_SHARE
        n = share_blocks(len(raws[i][0]), raws[i][1], *raws[src])
        gone = len(blob_items.pop(tbl['sfx'][i][0]))
        total -= gone
        vprint('shared $%02X: %d blocks of $%02X, %d bytes less' % (i, n, src, gone))
        tbl['sfx'][i] = (tbl['sfx'][src][0], n) + tbl['sfx'][src][2:4] + tbl['sfx'][i][4:]
    pitched = []
    for i in sorted(PITCH_SFX):
        if i not in SFX_IDS: continue
        bases, steps, notes = pit[i].result()
        for g, b in enumerate(bases):
            blob_items['sfx_%02x_pt%d' % (i, g)] = b
            total += len(b)
            if wav:
                import wave
                w = wave.open(os.path.join(wav, 'sfx_%02x_pt%d.wav' % (i, g)), 'wb')
                w.setnchannels(1); w.setsampwidth(1); w.setframerate(OUT_RATE // 2)
                w.writeframes(bytes((v + 128) & 0xff for v in b)); w.close()
        c.append('static const u8 sfx_%02x_steps[%d] = { %s };' % (i, len(steps), ', '.join('%d' % v for v in steps)))
        c.append('static const u8 sfx_%02x_notes[%d] = { %s };' % (i, 3 * len(notes), ', '.join('%d, %d, %d' % n for n in notes)))
        pitched.append((i, len(bases), len(steps), len(notes), names.get(('sfx', i), '?')))
        total += len(steps) + 3 * len(notes)
        vprint('pitched $%02X: %d stored notes, %d bytes; %d frames, %d notes' % (i, len(bases), sum(map(len, bases)), len(steps), len(notes)))
    hyb = []
    for i in SCRIPT_IDS:
        if i in HYBRID and scripts[i].result()[2]: blob_items['sfx_%02x_pt' % i] = scripts[i].result()[2]; hyb.append(i); total += len(blob_items['sfx_%02x_pt' % i])
    mb = open(os.path.join(out, 'music_bank.c')).read(4096)
    start = int(re.search(r'music_bank\[(\d+)\]', mb).group(1)) % adpcmfx.WINDOW
    if loops: blob_items['sfx_quiet_pcm'] = bytes(768)
    items = {k: (len(v), '_pt' in k or k == 'sfx_quiet_pcm' or tbl['sfx'][int(k[4:6], 16)][3]) for k, v in blob_items.items()}
    off, size, waste = adpcmfx.pack(items, start)
    blob = bytearray(size)
    for k, v in blob_items.items():
        blob[off[k]:off[k] + len(v)] = v
        if items[k][1]:
            a, b = (start + off[k]) // adpcmfx.WINDOW, (start + off[k] + len(v) - 1) // adpcmfx.WINDOW
            assert a == b, 'adpcmfx: %s crosses a window' % k
    vprint('sfx blob: %d bytes from window offset $%04X, %d windows with coded effects, waste %s' % (size, start, len(waste) + 1, waste))
    open(os.path.join(HERE, '..', '..', 'out', 'sfx_blob_layout.json'), 'w').write(__import__('json').dumps(
        {'start': start, 'size': size, 'waste': waste, 'items': {k: [off[k], items[k][0], items[k][1]] for k in off}}, indent=1))
    rows = ',\n'.join('    ' + ', '.join('0x%02X' % v for v in blob[k:k + 16]) for k in range(0, len(blob), 16))
    c.append('__asm__(".global sfx_blob_wofs\\n.set sfx_blob_wofs, %d");' % start)
    c.append('const u8 sfx_blob[%d] __attribute__((aligned(256), section(".sfxblob"))) = {\n%s\n};' % (size, rows))
    for k in off:
        c.append('#define %s (sfx_blob + 0x%X)' % (k, off[k] + starts.get(k, 0)))
    for kind, n in (('sfx', 256),):
        ent = ['    [0x%02X] = { %s, %d, %s, %s, "%s" },' % (i, nm, bl, 'TRUE' if hf else 'FALSE', 'TRUE' if cd else 'FALSE', t) for i, (nm, bl, hf, cd, t) in sorted(tbl[kind].items())]
        c.append('const SfxPcm %s_pcm[%d] = {\n%s\n};' % (kind, n, '\n'.join(ent)))
    c.append('const SfxPitch sfx_pitch[%d] = {\n%s\n};' % (max(1, len(pitched)), '\n'.join(
        '    { 0x%02X, %d, %d, { sfx_%02x_pt0, %s }, sfx_%02x_steps, sfx_%02x_notes, "%s" },' % (
            i, nf, nn, i, 'sfx_%02x_pt1' % i if nb > 1 else 'NULL', i, i, t) for i, nb, nf, nn, t in pitched) or '    { 0 }'))
    c.append('const SfxLoop sfx_loop[%d] = {\n%s\n};' % (max(1, len(loops)), '\n'.join(loops) or '    { 0 }'))
    if loops: total += len(blob_items['sfx_quiet_pcm'])
    h += ['',
          '',
          '',
          '',
          'typedef struct { u8 id, intro, body_at, tail_at, tail; u16 body, hold, quiet, end; } SfxLoop;',
          '#define NUM_SFX_LOOP %d' % len(loops),
          'extern const u8 sfx_blob[];',
          '#define sfx_quiet (sfx_blob + 0x%X)' % off.get('sfx_quiet_pcm', 0),
          'extern const SfxLoop sfx_loop[%d];' % max(1, len(loops)),
          '',
          '',
          '',
          'typedef struct { u8 id, frames, notes; const u8 *base[2]; const u8 *steps, *note; const char *name; } SfxPitch;',
          '#define NUM_SFX_PITCH %d' % len(pitched),
          'extern const SfxPitch sfx_pitch[%d];' % max(1, len(pitched)),
          '',
          'typedef struct { const u8 *base; u8 id, loop; } SfxHyb;',
          '#define NUM_SFX_HYB %d' % len(hyb),
          'extern const SfxHyb sfx_hyb[%d];' % max(1, len(hyb))]
    ent = []
    for i in sorted(SYSTEM_IDS):
        fr, lines = psg[True, i].result(); say(lines)
        c.append('static const u16 sys_psg_%02x[%d] = { %s };' % (i, len(fr), ', '.join('0x%04X' % (p | a << 12) for p, a in fr)))
        ent.append('    [0x%02X] = { %d, sys_psg_%02x, "%s" },' % (i, len(fr), i, names[('sys', i)]))
    c.append('const SysPsg sys_psg[%d] = {\n%s\n};' % (max(SYSTEM_IDS) + 1, '\n'.join(ent)))
    ent = []
    for i in PSG_IDS:
        fr, lines = psg[False, i].result(); say(lines)
        c.append('static const u16 sfx_psg_%02x[%d] = { %s };' % (i, len(fr), ', '.join('0x%04X' % (p | a << 12) for p, a in fr)))
        ent.append('    { %d, sfx_psg_%02x, "%s" },' % (len(fr), i, names.get(('sfx', i), '?')))
    scr = []
    for i in SCRIPT_IDS:
        fr, lines, _ = scripts[i].result(); say(lines)
        c.append('static const u16 sfx_scr_%02x[%d] = { %s };' % (i, 3 * len(fr), ', '.join('0x%04X' % w for r in fr for w in r)))
        scr.append('    { %d, sfx_scr_%02x, "%s" },' % (len(fr), i, names.get(('sfx', i), '?')))
    c.append('const u8 game_scr_id[%d] = { %s };' % (max(1, len(SCRIPT_IDS)), ', '.join('0x%02X' % i for i in SCRIPT_IDS) or '0'))
    c.append('const SysPsg game_scr[%d] = {\n%s\n};' % (max(1, len(SCRIPT_IDS)), '\n'.join(scr) or '    { 0, NULL, "" }'))
    c.append('const SfxHyb sfx_hyb[%d] = { %s };' % (max(1, len(hyb)), ', '.join('{ sfx_%02x_pt, 0x%02X, %d }' % (i, i, HYB_LONG.get(i, 1)) for i in hyb) or '{ 0 }'))
    c.append('const u8 game_psg_id[%d] = { %s };' % (max(1, len(PSG_IDS)), ', '.join('0x%02X' % i for i in PSG_IDS) or '0'))
    c.append('const SysPsg game_psg[%d] = {\n%s\n};' % (max(1, len(PSG_IDS)), '\n'.join(ent) or '    { 0, NULL, "" }'))
    m = choco.result()
    m = m[DSP_RATE:DSP_RATE + DSP_RATE // 2]
    n = -(-int(len(m) * OUT_RATE / DSP_RATE) // 256) * 256
    y = np.interp(np.arange(n) * len(m) / n, np.arange(len(m)), m, period=len(m))
    q = np.clip(np.round(y * 124 * 0x38 / 0xff / max(np.abs(y).max(), 1)), -127, 127).astype(int)
    c.append('const u8 choco_run_pcm[%d] __attribute__((aligned(256), section(".text.z80"))) = {\n%s\n};' % (n, ',\n'.join(
        '    ' + ', '.join('0x%02X' % (v & 0xff) for v in q[k:k + 16]) for k in range(0, n, 16))))
    h.append('extern const u8 choco_run_pcm[%d];' % n)
    h.append('#define CHOCO_RUN_PCM_LEN %d' % n)
    total += n
    open(os.path.join(out, 'sfx_spc.c'), 'w').write('\n'.join(c) + '\n')
    open(os.path.join(out, 'sfx_spc.h'), 'w').write('\n'.join(h) + '\n')
    vprint('sfx_spc: %d effects (%d at half rate), %d bytes' % (len(pcm_jobs), sum(v[2] for t in tbl.values() for v in t.values()), total))
if __name__ == '__main__':
    main()
