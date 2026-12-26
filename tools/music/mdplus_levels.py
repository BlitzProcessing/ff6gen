import json, os, subprocess, sys, wave
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import mdplus_build as B
import mdplus_map as M
SECONDS = 40
START = 500
def main():
    rom = B.arg('--rom', os.path.join('out', 'mdplus', 'lv', 'rom.bin'))
    only = B.arg('--only', '')
    doc = json.load(open(M.MAP))
    path = B.LEVELS
    res = json.load(open(path)) if os.path.exists(path) else {}
    for e in doc['songs']:
        if not e['asset'] or (only and e['id'] not in only.split(',')): continue
        secs = min(SECONDS, e['samples'] / B.RATE)
        a0, a1 = START + 30, START + 30 + int(secs * 60)
        wav = os.path.join(B.OUT, 'lv', 'x%s.wav' % e['id'][1:])
        cmd = [sys.executable, os.path.join('tools', 'probe', 'walk.py'), str(a1 + 20), '50:wait', '--rom', rom,
               '--sram-in', os.path.join('out', 'cp', 'cave.srm'), '--event', 'F0%s@%d' % (e['id'][1:], START),
               '--mute', 'sfx', '--audio', '%d,%d,%s' % (a0, a1, wav)]
        r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        if r.returncode or not os.path.exists(wav):
            print(e['id'], 'FAILED', r.stdout[-300:], r.stderr[-300:]); continue
        with wave.open(wav) as w:
            a = np.frombuffer(w.readframes(w.getnframes()), '<i2').reshape(-1, 2) / 32768.0
        lk = B.loudness(a)
        res[e['id']] = [round(lk, 2), round(secs, 2)]
        print('%s %-22s %6.2f LUFS over %.1f s' % (e['id'], e['asset'], lk, secs))
        json.dump(res, open(path, 'w'), indent=1)
    print('wrote', path)
if __name__ == '__main__':
    main()
