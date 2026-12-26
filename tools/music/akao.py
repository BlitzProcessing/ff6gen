import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import math, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
DISASM = os.path.join(HERE, '..', '..', 'disasm')
sys.path.insert(0, os.path.join(DISASM, 'tools'))
from mfvitools.mml2mfvi import mml_to_akao
from mfvitools.mmltbl import byte_tbl
LENGTHS = [0xC0, 0x60, 0x40, 0x48, 0x30, 0x20, 0x24, 0x18, 0x10, 0x0C, 0x08, 0x06, 0x04, 0x03]
TICK_US = 4875
PARTS = {'phantom_train_2': ('phantom_train', 1)}

PROG_SPLIT = {}

def split_progs(name, chans, inst):
    inst = list(inst)
    for (song, src), table in PROG_SPLIT.items():
        if song != name or src not in inst:
            continue
        for c in chans:
            for n in c:
                if n.prog < len(inst) and inst[n.prog] == src:
                    nm = next(d for k, d in table if n.key >= k)
                    if nm not in inst:
                        inst.append(nm)
                    n.prog = inst.index(nm)
    return inst
def mml_name(name):
    return PARTS[name][0] if name in PARTS else name
def mml_path(name):
    return os.path.join(DISASM, 'assets/mml/song/%s.mml' % mml_name(name))
def compile_song(name):
    mml = open(mml_path(name), encoding='utf8').readlines()
    return mml_to_akao(mml)['_default_'][0]
def song_ids():
    inc = open(os.path.join(DISASM, 'src/sound/song_script.inc')).read()
    ids = {m.group(1): int(m.group(2), 16) for m in re.finditer(r'^\s*(\w+)\s*;=\s*\$([0-9a-fA-F]+)', inc, re.M)}
    asm = open(os.path.join(DISASM, 'src/sound/song_script.asm')).read()
    return {ids[m.group(1)]: m.group(2) for m in re.finditer(r'inc_song_script\s+(\w+),\s*"(\w+)"', asm)
            if m.group(1) in ids}
def samples(name):
    sid = next(k for k, v in song_ids().items() if v == mml_name(name))
    src = open(os.path.join(DISASM, 'src/sound/sample_brr.asm')).read().splitlines()
    i = next(k for k, l in enumerate(src) if re.match(r';\s*%02X ' % sid, l))
    out = []
    for l in src[i + 2:]:
        l = l.strip()
        if l.startswith('end_song_samples'):
            return out
        out.append(l.split()[1])
class Note:
    def __init__(self, tick, dur, key, **st):
        self.tick, self.dur, self.key = tick, dur, key
        self.__dict__.update(st)
    def __repr__(self):
        return 'Note(%d+%d k%d p%d v%d)' % (self.tick, self.dur, self.key, self.prog, self.vol)
def channel_notes(d, start, until=None, jumps=0):
    pc, tick = start, 0
    st = dict(prog=0, vol=100, pan=64, oct=4, transpose=0, legato=False, lgen=0, vib=None, trem=None, echo=False,
              attack=None, release=None)
    stack = []
    ramp = None
    vline = [(0, 100)]
    def vol_at(t):
        for k in range(len(vline) - 1, -1, -1):
            t0, v0 = vline[k]
            if t0 <= t:
                if k + 1 < len(vline) and vline[k + 1][0] > t0:
                    t1, v1 = vline[k + 1]
                    return v0 + (v1 - v0) * (min(t, t1) - t0) / (t1 - t0)
                return v0
        return vline[0][1]
    def vol_event(t, to, ticks):
        v = vol_at(t)
        while vline and vline[-1][0] > t:
            vline.pop()
        vline.append((t, v))
        vline.append((t + ticks, to))
    notes, tempos, markers = [], [], {}
    tempo = 120 << 8
    held = 0
    glide = None
    last = None
    word = lambda a: d[a] | d[a + 1] << 8
    while True:
        if pc >= len(d):
            return notes, None, tempos, tick
        markers.setdefault(pc, tick)
        b = d[pc]
        if b < 0xC4:
            pitch, n = divmod(b, 14)
            dur = LENGTHS[n]
            if held:
                dur, held = held, 0
            if pitch == 12:
                if last is not None:
                    if glide:
                        last.glides.append((last.dur, *glide))
                    last.dur += dur
                glide = None
            elif pitch == 13:
                if last is not None:
                    st['legato'] = False
                    st['lgen'] += 1
                last = None
            else:
                key = 12 * (st['oct'] + 1) + pitch + st['transpose']
                if last is not None and st['legato'] and last.legato == st['lgen'] and last.tick + last.dur == tick:
                    last.slur = True
                last = Note(tick, dur, key, slur=False, vline=vline, legato=st['lgen'] if st['legato'] else None, **{k: st[k] for k in
                            ('prog', 'vol', 'pan', 'vib', 'trem', 'attack', 'release')})
                last.glides, glide = ([(0, *glide)] if glide else []), None
                if ramp and tick < ramp[0] + ramp[2]:
                    last.pcm_vol = last.vol
                    last.vol = int(round(ramp[1] + (ramp[3] - ramp[1]) * (tick - ramp[0]) / ramp[2]))
                notes.append(last)
            tick += dur
            pc += 1
            if until is not None and tick >= until:
                return notes, None, tempos, tick
            continue
        n = byte_tbl[b][0]
        p = d[pc + 1:pc + 1 + n]
        nxt = pc + 1 + n
        if b == 0xE8: held = p[0]
        if b == 0xC4: vol_event(tick, p[0] & 0x7f, 0)
        elif b == 0xC5: vol_event(tick, p[1] & 0x7f, p[0])
        if b == 0xC8:
            glide = (p[0] + 1, p[1] - 256 if p[1] > 127 else p[1])
        if b == 0xC4: st['vol'] = p[0]; ramp = None
        elif b == 0xC5:
            if p[0]:
                ramp = (tick, st['vol'], p[0], p[1] & 0x7f)
            st['vol'] = p[1] & 0x7f
        elif b == 0xC6: st['pan'] = p[0]
        elif b == 0xC7: st['pan'] = p[1]
        elif b == 0xC9: st['vib'] = tuple(p)
        elif b == 0xCA: st['vib'] = None
        elif b == 0xCB: st['trem'] = tuple(p)
        elif b == 0xCC: st['trem'] = None
        elif b == 0xD6: st['oct'] = p[0]
        elif b == 0xD7: st['oct'] += 1
        elif b == 0xD8: st['oct'] -= 1
        elif b == 0xD9: st['transpose'] = p[0] - 256 if p[0] > 127 else p[0]
        elif b == 0xDA: st['transpose'] += p[0] - 256 if p[0] > 127 else p[0]
        elif b == 0xDC:
            st['prog'] = p[0] - 0x20 if p[0] >= 0x20 else 32 + (p[0] & 7)
            st['attack'] = st['release'] = None
        elif b == 0xDD: st['attack'] = p[0]
        elif b == 0xE0:
            st['release'] = p[0]
            if last is not None and last.tick + last.dur == tick:
                last.__dict__.setdefault('release_at', []).append((tick, p[0]))
        elif b == 0xE1: st['attack'] = st['release'] = None
        elif b in (0xE4, 0xE5):
            st['legato'] = b == 0xE4
            st['lgen'] += 1
        elif b == 0xD4: st['echo'] = True
        elif b == 0xD5: st['echo'] = False
        elif b == 0xF0: tempos.append((tick, p[0])); tempo = p[0] << 8
        elif b == 0xF1:
            whole = tempo >> 8
            if p[0] and p[1] != whole:
                diff = p[1] - whole
                rate = (abs(diff) * 256) // p[0] if abs(diff) < 256 else 0
                if diff < 0:
                    rate = -rate
                for k in range(1, p[0] + 1):
                    tempo = (tempo + rate) & 0xffff
                    if (tempo >> 8) != (tempos[-1][1] if tempos else None) or k == p[0]:
                        tempos.append((tick + k, tempo >> 8))
            elif not p[0]:
                tempo = p[1] << 8
                tempos.append((tick, p[1]))
        elif b == 0xE2:
            stack.append([nxt, p[0] + 1 if p[0] else 0, 1])
        elif b == 0xE3:
            top = stack[-1]
            top[2] += 1
            if top[1] == 0:
                nxt = top[0]
            elif top[1] == 1:
                stack.pop()
            else:
                top[1] -= 1
                nxt = top[0]
        elif b == 0xF5:
            top = stack[-1]
            if top[2] == p[0]:
                if top[1] == 1:
                    stack.pop()
                nxt = word(pc + 2)
        elif b == 0xF6:
            target = word(pc + 1)
            loop = markers.get(target)
            if until is None:
                return notes, loop, tempos, tick
            nxt = target
        elif b == 0xFC and jumps:
            jumps -= 1
            nxt = word(pc + 1)
            notes, markers, last, held, glide, ramp, tick = [], {}, None, 0, None, None, 0
            vline = [(0, st['vol'])]
            tempos = [(0, tempo >> 8)] if tempos else []
        elif b == 0xEB:
            return notes, None, tempos, tick
        pc = nxt
def instruments(name):
    inst = samples(name)
    return inst + ['?'] * (32 - len(inst)) + ['WAVE_%d' % w for w in range(8)]
LOOP_SKEW = 24
def events(name):
    d = compile_song(name)
    word = lambda a: d[a] | d[a + 1] << 8
    starts = [word(4 + k * 2) for k in range(1, 9)]
    jumps = PARTS[name][1] if name in PARTS else 0
    first = [channel_notes(d, s, jumps=jumps) for s in starts]
    passes = [(r[1], r[3]) for r in first if r[1] is not None]
    if not passes:
        end = max(r[3] for r in first)
        chans = [r[0] for r in first]
        tempos = sorted({t for r in first for t in r[2]})
        return chans, None, end, tempos, split_progs(name, chans, instruments(name))
    late = max(m for m, _ in passes)
    loop = min(m for m, _ in passes)
    if late - loop > LOOP_SKEW:
        loop = late
    span = 1
    for m, e in passes:
        span = span * (e - m) // math.gcd(span, e - m)
    longest = max(e - m for m, e in passes)
    if span > 4 * longest:
        vprint('%s: channel loops %s do not line up; looping every %d ticks' % (name, sorted({e - m for m, e in passes}), longest))
        span = longest
    end = loop + span
    chans = []
    for s, r in zip(starts, first):
        ns = channel_notes(d, s, until=late + span, jumps=jumps)[0]
        m = r[1]
        if m is not None and m > loop:
            import copy
            ahead = [copy.copy(n) for n in ns if loop + span <= n.tick < m + span]
            for n in ahead: n.tick -= span
            ns = [n for n in ns if not (loop <= n.tick < m)] + ahead
            ns.sort(key=lambda n: n.tick)
        chans.append([n for n in ns if n.tick < end])
    for c in chans:
        for n in c:
            n.dur = min(n.dur, end - n.tick)
    tempos = sorted({t for r in first for t in r[2]})
    return chans, loop, end, tempos, split_progs(name, chans, instruments(name))
if __name__ == '__main__':
    chans, loop, end, tempos, inst = events(sys.argv[1] if len(sys.argv) > 1 else 'narshe')
    print('instruments', inst, 'tempo', tempos, 'loop at', loop, 'end', end)
    for i, c in enumerate(chans):
        progs = sorted({n.prog for n in c})
        print('ch%d: %d notes, programs %s, ticks %s..%s' % (i + 1, len(c), [inst[p] for p in progs if p < len(inst)],
              c[0].tick if c else '-', c[-1].tick + c[-1].dur if c else '-'))
