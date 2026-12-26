"""usage: python tools/music/mdplus_build.py decode|disc|table [--rom ff6genV0230] [--game <Steam dir>]
"""
import json, os, subprocess, sys, wave
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import mdplus_map as M
import mdplus_scan as S
OUT = os.path.join(ROOT, 'out', 'mdplus')
WORK = os.path.join(OUT, 'work')
DISC = os.path.join(OUT, 'disc')
VGMSTREAM = os.path.join(ROOT, 'refdocs', '_dl', 'vgmstream', 'r2168', 'vgmstream-cli.exe')
LEVELS = os.path.join(OUT, 'xgm2_loudness.json')
LEVELS_SHIPPED = os.path.join(HERE, 'mdplus_loudness.json')
SRC = os.path.join(ROOT, 'gamerom', 'src')
RATE = 44100
SECTOR = M.SECTOR
FPS = 60

def arg(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
def converted(doc):
    ids = {'$%02X' % i for i in M.port_ids()}
    return [e for e in doc['songs'] if e['id'] in ids]
def cd_songs(doc):

    return [(i + 1, e) for i, e in enumerate(e for e in converted(doc) if e['asset'])]

def decode(game):
    doc = json.load(open(M.MAP))
    want = {e['asset'] + '.win.mab' for e in converted(doc) if e['asset']}
    want |= {e['asset'].rsplit('_', 1)[0] + '.win.mab' for e in converted(doc)
             if e['asset'] and e['asset'].endswith('_ENG')}
    os.makedirs(WORK, exist_ok=True)
    got = 0
    for name, b in S.text_assets(S.bundle(game, 'ff6_bgm_assets_all'), want):
        key = name.replace('.win.mab', '')
        wav = os.path.join(WORK, key + '.wav')
        if os.path.exists(wav): got += 1; continue
        mab = os.path.join(WORK, key + '.mab')
        open(mab, 'wb').write(b)
        r = subprocess.run([VGMSTREAM, '-i', '-o', wav, mab], capture_output=True, text=True)
        os.remove(mab)
        if r.returncode or not os.path.exists(wav):
            sys.exit('vgmstream failed on %s: %s' % (key, r.stdout + r.stderr))
        got += 1
        print('decoded', key)
    print('%d of %d tracks in %s' % (got, len(want), WORK))
def read_wav(path):
    with wave.open(path) as w:
        assert w.getframerate() == RATE and w.getnchannels() == 2 and w.getsampwidth() == 2, path
        a = np.frombuffer(w.readframes(w.getnframes()), '<i2').reshape(-1, 2)
    return a.astype(np.float64) / 32768
def write_wav(path, a):
    a = np.clip(np.round(a * 32768), -32768, 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(RATE)
        w.writeframes(a.tobytes())

def _biquad_gain(b, a, f):
    z = np.exp(-2j * np.pi * f / RATE)
    return np.abs((b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)) ** 2

def _k_weight_gain(f):
    K = np.tan(np.pi * 1681.974450955533 / RATE)
    Q, Vh = 0.7071752369554196, 10 ** (3.999843853973347 / 20)
    Vb = Vh ** 0.4996667741545416
    a0 = 1 + K / Q + K * K
    b1 = [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0]
    a1 = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    K = np.tan(np.pi * 38.13547087602444 / RATE)
    Q = 0.5003270373238773
    a0 = 1 + K / Q + K * K
    b2 = [1, -2, 1]
    a2 = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    return _biquad_gain(b1, a1, f) * _biquad_gain(b2, a2, f)
def loudness(a):
    n, hop = int(0.4 * RATE), int(0.1 * RATE)
    if len(a) < n: a = np.pad(a, ((0, n - len(a)), (0, 0)))
    f = np.fft.rfftfreq(n, 1 / RATE)
    g = _k_weight_gain(np.maximum(f, 1e-3))
    win = np.ones(n)
    z = []
    for i in range(0, len(a) - n + 1, hop):
        spec = np.fft.rfft(a[i:i + n] * win[:, None], axis=0)
        p = (np.abs(spec) ** 2 * g[:, None]).sum(axis=0)
        p[...] = p * 2 / (n * n)
        z.append(p.sum())
    z = np.array(z)
    lk = -0.691 + 10 * np.log10(np.maximum(z, 1e-12))
    z = z[lk > -70]
    if not len(z): return -70.0
    rel = -0.691 + 10 * np.log10(z.mean()) - 10
    z = z[-0.691 + 10 * np.log10(z) > rel]
    return float(-0.691 + 10 * np.log10(z.mean()))
def fft_resample(x, n):
    X = np.fft.rfft(x, axis=0)
    m = n // 2 + 1
    Y = np.zeros((m, x.shape[1]), complex)
    k = min(m, X.shape[0])
    Y[:k] = X[:k]
    return np.fft.irfft(Y, n, axis=0) * (n / len(x))
def build_track(e):
    a = read_wav(os.path.join(WORK, e['asset'] + '.wav'))
    if len(a) != e['samples']:
        print('  note: %s decodes to %d samples, the header says %d' % (e['asset'], len(a), e['samples']))
    if e['mode'] != 'loop':
        pad = (-len(a)) % SECTOR
        return np.concatenate([a, np.zeros((pad, 2))]), 0
    pad, bi, bo, _ = M.plan(e)
    ls, le = e['loop']
    le = min(le, len(a))
    body = a[ls:le]
    if len(body) != bo: body = fft_resample(body, bo)
    out = np.concatenate([np.zeros((pad, 2)), a[:ls], body])
    return out, (pad + ls) // SECTOR
def disc(rom):
    doc = json.load(open(M.MAP))
    lv = LEVELS if os.path.exists(LEVELS) else LEVELS_SHIPPED
    levels = json.load(open(lv)) if os.path.exists(lv) else {}
    target_default = float(np.median([v[0] for v in levels.values()])) if levels else -20.0
    os.makedirs(DISC, exist_ok=True)
    rows, cue = [], ['REM ff6gen MD+ disc: tools/music/mdplus_build.py (from the player\'s own Pixel Remaster)']
    lba = 0
    for n, e in cd_songs(doc):
        a, loop_sec = build_track(e)
        tgt, secs = levels.get(e['id'], (target_default, 40))
        lk = loudness(a[:int(secs * RATE)])
        if e['id'] not in levels: print('  no XGM2 measurement for %s: the median level' % e['id'])
        gain = 10 ** ((tgt - lk) / 20)
        peak = np.abs(a).max() * gain
        if peak > 0.999:
            gain *= 0.999 / peak
        a = a * gain
        fn = '%s %02d.wav' % (rom, n)
        write_wav(os.path.join(DISC, fn), a)
        sec = len(a) // SECTOR
        cue += ['FILE "%s" WAVE' % fn, '  TRACK %02d AUDIO' % n, '    INDEX 01 00:00:00']
        marks = [int(round(t * FPS)) for t in e['marks_remaster_s']] if e.get('marks_remaster_s') else None
        rows.append(dict(id=int(e['id'][1:], 16), track=n, loop=e['mode'] == 'loop', loop_sec=loop_sec,
                         sectors=sec, lba=lba, marks=marks, gain_db=round(20 * np.log10(gain), 2), lufs=round(lk, 2)))
        print('%02d %s %-22s %7.2fs  loop at %5d  %+5.1f dB -> %.1f LUFS' % (
            n, e['id'], e['asset'], sec / 75, loop_sec, 20 * np.log10(gain), tgt))
        lba += sec
    open(os.path.join(DISC, rom + '.cue'), 'w', newline='\r\n').write('\n'.join(cue) + '\n')
    import shutil
    src = os.path.join(ROOT, rom + '.bin')
    if os.path.exists(src): shutil.copyfile(src, os.path.join(DISC, rom + '.bin'))
    json.dump(rows, open(os.path.join(OUT, 'disc.json'), 'w'), indent=1)
    print('disc: %s (%d tracks, %.1f min)' % (os.path.join(DISC, rom + '.cue'), len(rows), lba / 75 / 60))
    table(rows)
def table(rows=None):
    if rows is None:
        p = os.path.join(OUT, 'disc.json')
        rows = json.load(open(p)) if os.path.exists(p) else []
    with open(os.path.join(SRC, 'mdplus_tab.inc'), 'w') as f:
        f.write('\n#include "mdplus.h"\n\nconst MdpSong mdplus_songs[] = {\n')
        for r in sorted(rows, key=lambda r: r['id']):
            f.write('    { 0x%02X, %d, %d, %d, %d, %d },\n' % (r['id'], r['track'], r['loop_sec'], r['sectors'],
                                                            1 if r['loop'] else 0, r['lba']))
        f.write('    { 0, 0, 0, 0, 0, 0 }\n};\n\nconst u16 mdplus_marks[] = {\n')
        for r in rows:
            if r['marks']:
                f.write('    0x%02X, %d, %s,\n' % (r['id'], len(r['marks']), ', '.join(map(str, r['marks']))))
        f.write('    0xFFFF\n};\n')
    print('table: %d CD songs -> gamerom/src/mdplus_tab.inc' % len(rows))
def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'decode': decode(arg('--game', S.DEFAULT_GAME))
    elif cmd == 'disc': disc(arg('--rom', 'ff6genV0230'))
    elif cmd == 'table': table()
    else: sys.exit(__doc__)
if __name__ == '__main__':
    main()
