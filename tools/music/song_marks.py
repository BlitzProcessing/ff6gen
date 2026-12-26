import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import akao
FPS = 60
def marker_ticks(name):
    d = akao.compile_song(name)
    best = []
    src = open(os.path.join(HERE, 'akao.py')).read()
    src = src.replace("        if b == 0xE8: held = p[0]",
                      "        if b == 0xF9: MARKS.append(tick)\n        if b == 0xFA: MARKS.clear()\n"
                      "        if b == 0xE8: held = p[0]")
    g = dict(akao.__dict__)
    g['MARKS'] = []
    exec(compile(src, akao.__file__, 'exec'), g)
    per = []
    orig = g['channel_notes']
    def wrapped(*a, **k):
        g['MARKS'] = []
        r = orig(*a, **k)
        per.append(list(g['MARKS']))
        return r
    g['channel_notes'] = wrapped
    ev = g['events'](name)
    for m in per:
        if len(m) > len(best): best = m
    return best, ev[3]
def secs(t, tempos):
    s, last_t, tempo = 0.0, 0, 120
    for tk, tp in sorted(tempos):
        if tk >= t: break
        s += (tk - last_t) * akao.TICK_US * 256 / (tempo * 1e6)
        last_t, tempo = tk, tp
    return s + (t - last_t) * akao.TICK_US * 256 / (tempo * 1e6)
def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', '..', 'gamerom', 'src')
    sys.path.insert(0, os.path.join(HERE, '..'))
    from content import SONGS
    ids = akao.song_ids()
    rows = []
    for sid in sorted(SONGS):
        if sid not in ids: continue
        ticks, tempos = marker_ticks(ids[sid])
        if not ticks: continue
        frames = [int(round(secs(t, tempos) * FPS)) for t in ticks]
        rows.append((sid, ids[sid], frames))
    with open(os.path.join(out, 'song_marks.h'), 'w') as f:
        f.write('\n#pragma once\n#include <genesis.h>\n\n'
                'extern const u16 song_marks[];\n')
    with open(os.path.join(out, 'song_marks.c'), 'w') as f:
        f.write('\n#include "song_marks.h"\n\nconst u16 song_marks[] = {\n')
        for sid, nm, fr in rows:
            f.write('    0x%02X, %d, %s,   /* %s */\n' % (sid, len(fr), ', '.join(map(str, fr)), nm))
        f.write('    0xFFFF\n};\n')
    for sid, nm, fr in rows:
        vprint('$%02X %s: %s' % (sid, nm, ' '.join('%.1fs' % (x / FPS) for x in fr)))
if __name__ == '__main__':
    main()
