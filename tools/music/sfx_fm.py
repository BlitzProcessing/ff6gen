import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vgm
from wopn import load as load_wopn
TICK = 0.004875 * 256 / 0x78
def main():
    out = sys.argv[1]
    prog = int(sys.argv[2]) if len(sys.argv) > 2 else 81
    bank = load_wopn(os.path.join(HERE, '..', '..', 'ext', 'dmxopn2', 'YM2612.wopn'))
    name, patch, off, pms = bank[prog]

    alg, fb, ops = patch
    ar = vgm.snes_attack_ar(12)
    ops = [(dt, mul, min(127, tl + 11), ks, ar, 0, 0, 12, 0) if k in vgm.CARRIERS[alg] else
           (dt, mul, max(0, tl - 5), ks, a, dr, sr, rr, sl)
           for k, (dt, mul, tl, ks, a, dr, sr, rr, sl) in enumerate(ops)]
    vgm.PATCHES['SFX'] = (alg, fb, ops)
    tl = vgm.Timeline()
    tl.ym(0, 0x22, 0)
    tl.ym(0, 0x27, 0)
    tl.ym(0, 0x2B, 0)
    fm = vgm.FM(tl, 0)
    fm.set_patch('SFX', 120)
    R = vgm.RATE
    def note(start, length, f0, slide_t, slide_n):
        t0, t1 = start * TICK, (start + length) * TICK
        frames = int((t1 - t0) * 60)
        for k in range(frames + 1):
            tl.t = int((t0 + k / 60) * R)
            u = min(k / 60 / TICK / (slide_t + 1), 1)
            fm.freq(f0 * (1 + (2 ** (slide_n / 12) - 1) * u) * 2 ** (off / 12))
            if k == 0:
                fm.key(True)
        tl.t = int(t1 * R) - 1
        fm.key(False)
    base = 32000 / 64
    hz = lambda n: base * 2 ** ((n - 59) / 12)
    up = 7
    note(0, 24, hz(4 * 12 + 0 - 10 + up), 36, 36)
    note(24, 72, hz(4 * 12 + 3 - 10 + up), 72, 36)
    tl.t = 0
    tl.psg(0xC0 | (vgm.PSG_CLOCK // (32 * 2000)) & 15)
    tl.psg(vgm.PSG_CLOCK // (32 * 2000) >> 4)
    tl.psg(0xDF)
    tl.psg(0xE7)
    for s0, n in ((0, 24), (24, 72)):
        f0, f1 = round(s0 * TICK * 60), round((s0 + n) * TICK * 60)
        for f in range(f0, f1):
            tl.t = int(f / 60 * R)
            tl.psg(0xF0 | (5 if f == f0 else 9 if f == f1 - 1 else 2))
    tl.t = int(round(96 * TICK * 60) / 60 * R)
    tl.psg(0xFF)
    end = int((96 * TICK + 0.3) * R)
    tl.t = end - 1
    tl.ym(0, 0x28, 0)
    work = os.path.join(HERE, '..', '..', 'out', 'music')
    os.makedirs(work, exist_ok=True)
    xgm = os.path.join(work, 'sfx_battle_fm.xgm')
    open(xgm, 'wb').write(vgm.xgm_file(tl, [], None, end))
    vprint('%s (GM %d): %d bytes' % (name, prog, vgm.to_c('sfx_battle_fm', xgm, out)))
if __name__ == '__main__':
    main()
