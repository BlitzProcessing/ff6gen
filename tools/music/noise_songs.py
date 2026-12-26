import os, re, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sfx_render as R
import vgm
FRAME = 44100 // 60
TICK_F = 0x100 / 0x78 * R.STEP / R.DSP_RATE * 60
OUT_PAIR = 13317 / 2
LADDER = (0, 1, 2, 3.5, 6, 10, 17)
LEVELS = len(LADDER) + 1
HIT_FRAMES = 540
NOISE_LEN = 2048
PSG_MIX_DB = R.PSG_MIX_DB
PSG_NOISE_DB = -4.8
PMOD_CLOCK = 4
PSG_LIFT = 30
SETTLE = 96
BAL_WIND = 7.5
SONGS = {
    'windy_shores': dict(echo=(10, 100), dac=[0], psg=[1, 2], period=(1096, 656), start=(0, 0), bal=3.0, gain=-13.0),
    'wind':         dict(echo=(30, 60), dac=[0, 2], psg=[1, 3], period=(696, 696), start=(68, 35), bal=BAL_WIND,
                         pmod_noise=True, swell={1: 0, 3: 0}, whistle=NOISE_LEN, psg_db=-9),
    'waterfall':    dict(echo=(10, 100), dac=[0], psg=[1, 3], period=(1344, 1128), start=(192, 192), bal=2.9,
                         gain=-8.1, clock_voice=3),
    'dark_world':   dict(echo=(40, 100), dac=[0], psg=[1], period=(640, 696), start=(36, 3), bal=BAL_WIND,
                         pmod_noise=True, tempo=67, like='wind', swell={1: 0}, whistle=NOISE_LEN, psg_db=-9),
    'train_braking': dict(echo=(10, 80), dac=[1], psg=[1, 0, 2, 3], once=1452 + SETTLE, bal=-10.0, gain=9.0,
                          pmod_noise=True),
    'fire_explosion': dict(echo=(30, 60), dac=[1], psg=[0], chans=(1, 2), period=(768, 768), start=(192, 192), bal=3.0,
                           cut=(682, 3)),
    'cranes_rising': dict(echo=(100, 0), dac=[2, 0], psg=[1, 3], period=(384, 384), start=(0, 0), bal=3.0,
                          pmod_noise=True, overlay=True),
    'burning_house': dict(echo=(100, 0), dac=[0, 1], psg=[2, 3], period=(576, 2235), start=(192, 192), pmod_noise=True, bal=-5.0, gain=-9.0),
}
def voices(name, chans=(1, 2, 3, 4)):
    mml = open(os.path.join(R.DISASM, 'assets/mml/song/%s.mml' % name), encoding='utf8').read()
    mml = re.sub(r';(\d)\b', ']', re.sub(r'\$(\d)\b', '[12 ', mml))
    d, ch = R.mml_to_akao(mml.splitlines(True))['_default_'][:2]
    ends = lambda k: min([o for o in ch.values() if o > ch[k]] + [len(d)])
    return [bytes(d[ch[k]:ends(k)]) + b'\xeb' for k in chans]
def trace(scripts, insts, frames, tempo=0x78):
    drv = R.Driver(insts)
    chans = [R.Chan(sc, insts) for sc in scripts]
    drv.ch = chans
    vs = [R.Voice() for _ in chans]
    rows, tick_acc, counter, next_frame = [], 0, 0, 0
    for t in range(0, int((frames + 2) / 60 * R.DSP_RATE), R.STEP):
        for c, v in zip(chans, vs):
            if c.kof and v.on: v.mode = 'release'
            if c.kon: v.key_on(insts[c.inst])
            c.kon = c.kof = False
        tick_acc += tempo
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
        for k in range(R.STEP):
            counter += 1
            for c, v in zip(chans, vs):
                if v.on:
                    R.adsr(v, c.adsr1, c.adsr2, counter)
                    if v.mode == 'release' and v.env == 0: v.on = False
            if counter >= next_frame:
                row = []
                for c, v in zip(chans, vs):
                    amp = v.env / 2047 * sum(drv.volumes(c)) / 254 if v.on else 0.0
                    hz = (R.DSP_RATE / R.RATES[drv.noise_clock] if c.noise and drv.noise_clock
                          else drv.pitch(c) * R.DSP_RATE / 4096)
                    lr = drv.volumes(c) if v.on else (0, 0)
                    row.append((amp, hz, bool(c.noise), bool(c.echo), c.inst, lr[0], lr[1]))
                rows.append(row)
                next_frame = round(len(rows) * R.DSP_RATE / 60)
                if len(rows) >= frames: return rows
    return rows
def echo_power(p, on, echo):
    if not on: return p
    evol, efb = echo[0] / 128, echo[1] / 128
    out = p.copy()
    k, g = 1, evol
    while g > 0.003 and 5 * k < len(p):
        out[5 * k:] += (g * g) * p[:-5 * k]
        k, g = k + 1, g * efb
    return out
def lfsr_noise(n):
    x, out = 0x4000, []
    for k in range(n + 4096):
        if k >= 4096: out.append(127 if x & 1 else -127)
        x = (x >> 1) | (((x << 14) ^ (x << 13)) & 0x4000)
    return np.array(out, float)
def trim(x, n):
    m = min(n // 8, len(x) - n)
    t = np.linspace(0, 1, m)
    y = x[:n].copy()
    y[:m] = x[:m] * np.sqrt(t) + x[n:n + m] * np.sqrt(1 - t)
    return y
def dac_source(insts, inst, noise, top, cut=None):
    if noise:
        rep = max(1, int(OUT_PAIR * 255 / 256 / top))
        x = np.repeat(lfsr_noise(NOISE_LEN // rep + 1), rep)[:NOISE_LEN]
        return x, OUT_PAIR / rep
    ins = insts[inst]
    loop = np.asarray(ins['play'][ins['play_loop']:], float)
    if cut:
        x, up = trim(loop, cut[0]), cut[1]
        assert top * up < OUT_PAIR, 'cut: the step would pass 255'
        y = np.fft.irfft(np.fft.rfft(x - x.mean()), len(x) * up)
        return y / np.abs(y).max() * 127, OUT_PAIR / up
    k = min(1.0, OUT_PAIR * 255 / 256 / top)
    if len(loop) * k > NOISE_LEN: loop = trim(loop, int(NOISE_LEN / k))
    n = int(round(len(loop) * k))
    sp = np.fft.rfft(loop)
    keep = len(sp) if k >= 1 else int(len(sp) * k)
    sp[keep:] = 0
    y = np.fft.irfft(sp, len(loop))
    y = np.interp(np.arange(n) / k, np.arange(len(loop) + 1), np.concatenate([y, y[:1]]))
    y *= 127 / max(np.abs(y).max(), 1e-9)
    return y, OUT_PAIR / k
def whistle_source(insts, hiss, tone, hiss_hz, tone_hz, top, n):
    rate = OUT_PAIR * 255 / 256 * tone_hz / top
    xf = int(0.08 * R.DSP_RATE)
    m = int(round(n / rate * R.DSP_RATE))
    h = np.asarray(insts[hiss]['play'][insts[hiss]['play_loop']:], float) / 32768
    w = np.asarray(insts[tone]['pcm'][insts[tone]['loop'] or 0:], float) / 32768
    at = lambda x, ph: np.interp(ph % len(x), np.arange(len(x) + 1), np.concatenate([x, x[:1]]))
    a = at(h, np.arange(m + xf) * hiss_hz / R.DSP_RATE)
    y = a + at(w, np.cumsum(tone_hz / R.DSP_RATE * (1 + a)))
    t = np.linspace(0, 1, xf)
    z = y[:m].copy()
    z[:xf] = y[:xf] * np.sqrt(t) + y[m:] * np.sqrt(1 - t)
    sp = np.fft.rfft(z); sp[0] = 0
    keep = min(n // 2, len(sp) - 1)
    q = np.fft.irfft(np.concatenate([sp[:keep], np.zeros(n // 2 + 1 - keep)]), n)
    q *= 127 / np.abs(q).max()
    return q, OUT_PAIR * tone_hz / rate, 1 / np.mean((q / 127) ** 2), np.mean(h ** 2), np.mean(w ** 2)
def level_tables():

    out = []
    for k in range(LEVELS):
        g = 0 if k == LEVELS - 1 else 10 ** (-LADDER[k] / 20)
        for s in range(256):
            v = s - 256 if s >= 128 else s
            t = max(-63, min(63, int(round(v * g / 2)))) & 0xff
            out.append((t + 128) & 0xff)
    return np.array(out, np.uint8)
def pmod_rows(rows, cfg, insts, lift):
    cyc = []
    for ins in insts:
        loop = np.asarray(ins['pcm'][ins['loop'] or 0:], float)
        sp = np.abs(np.fft.rfft(loop - loop.mean()))
        cyc.append((int(np.argmax(sp[1:])) + 1) / len(loop))
    pw = np.zeros(len(rows)); best = np.zeros(len(rows)); fhz = np.zeros(len(rows))
    for v in cfg['psg']:
        a = np.array([r[v][0] for r in rows])
        if v in cfg.get('swell', {}):
            side = np.array([r[v][5 + cfg['swell'][v]] for r in rows], float)
            both = np.array([r[v][5] + r[v][6] for r in rows], float)
            a = a * np.where(both > 0, 2 * side / np.maximum(both, 1), 0)
        p = echo_power(a * a, any(r[v][3] for r in rows), cfg['echo'])
        f = np.array([r[v][1] * cyc[r[v][4]] for r in rows])
        louder = p > best
        fhz[louder] = f[louder]; best = np.maximum(best, p)
        pw += p
    out = []
    for p, f in zip(pw, fhz):
        if p < 1e-9: out.append((0xf000,) * 3); continue
        att = min(15, max(0, R.PSG_FX_ATT + int(round(-(10 * np.log10(p) + lift) / 2))))
        per = min(1023, max(1, int(round(R.PSG_CLOCK / 32 / max(PMOD_CLOCK * f, 1)))))
        out.append((0xf000, 0xf000, att << 12 | 3 << 10 | per))
    return out
_like = {}
def bundle(samples):
    out, at, spans = [], {}, []
    n = 0
    for x in samples:
        key = bytes(x)
        if key not in at:
            pad = -len(x) % 256
            out += [x, np.full(pad, 128, np.uint8)]
            at[key] = (n, n + (len(x) + pad) // 256)
            n = at[key][1]
        spans.append(at[key])
    return np.concatenate(out + [level_tables()]), spans, n
def render(name, span=None):
    cfg = SONGS[name]
    insts = R.load_samples()
    vs = voices(name, cfg.get('chans', (1, 2, 3, 4)))
    vs = [v if k in cfg['dac'] + cfg['psg'] else b'\xeb' for k, v in enumerate(vs)]
    tick_f = 0x100 / cfg.get('tempo', 0x78) * R.STEP / R.DSP_RATE * 60
    if 'once' in cfg:
        loop_f, end_f = [None, None], [int(round(cfg['once'] * tick_f))] * 2
    else:
        (pf, pp), (sf, sp) = cfg['period'], cfg['start']
        loop_f = [int(round((s + SETTLE) * tick_f)) for s in (sf, sp)]
        end_f = [lf + int(round(p * tick_f)) for lf, p in zip(loop_f, (pf, pp))]
    if span: loop_f[0], end_f[0] = span
    frames = max(end_f) + 8
    rows = trace(vs, insts, frames, cfg.get('tempo', 0x78))
    d0 = cfg['dac'][0]
    amp = np.array([r[d0][0] for r in rows]); hz = np.array([r[d0][1] for r in rows])
    noise = any(r[d0][2] for r in rows)
    power = np.zeros(len(rows))
    for v in cfg['dac']:
        a = np.array([r[v][0] for r in rows])
        power += echo_power(a * a, rows[len(rows) // 2][v][3] or any(r[v][3] for r in rows), cfg['echo'])
    top = hz[amp > 0].max()
    dinst = next(r[d0][4] for r in rows if r[d0][0] > 0)
    if 'whistle' in cfg:
        t0 = cfg['psg'][0]
        tamp = np.array([r[t0][0] for r in rows]); thz = np.array([r[t0][1] for r in rows])
        tinst = next(r[t0][4] for r in rows if r[t0][0] > 0)
        if 'like' in cfg: src, rate, norm, hp, wp = _like[cfg['like']]['src']
        else:
            src, rate, norm, hp, wp = whistle_source(insts, dinst, tinst, float(np.median(hz[amp > 0])),
                                                     float(np.median(thz[tamp > 0])), thz[tamp > 0].max(), cfg['whistle'])
        wpow = np.zeros(len(rows))
        for v in cfg['psg']:
            a = np.array([r[v][0] for r in rows])
            if v in cfg.get('swell', {}):
                side = np.array([r[v][5 + cfg['swell'][v]] for r in rows], float)
                both = np.array([r[v][5] + r[v][6] for r in rows], float)
                a = a * np.where(both > 0, 2 * side / np.maximum(both, 1), 0)
            wpow += echo_power(a * a, any(r[v][3] for r in rows), cfg['echo'])
        power = (power * hp + wpow * wp) * norm
        amp, hz, top = tamp, thz, thz[tamp > 0].max()
        whistle = (src, rate, norm, hp, wp)
    else:
        src, rate = dac_source(insts, dinst, noise, top, cfg.get('cut'))
        whistle = None
    if not noise and not whistle:
        pk = np.abs(np.asarray(insts[dinst]['play'][insts[dinst]['play_loop']:], float)).max() / 32768
        power *= pk * pk
    one = [v if k in cfg['psg'] else b'\xeb' for k, v in enumerate(vs)]
    pk = max(sum(r[v][0] ** 2 for v in cfg['psg']) for r in rows) if cfg['psg'] else 1.0
    lift = float(np.clip(-10 * np.log10(max(pk, 1e-9)) - 6, 0, PSG_LIFT))
    if cfg.get('pmod_noise'):
        prow = pmod_rows(rows, cfg, insts, lift)
    elif 'clock_voice' in cfg:
        per_v = {}
        for v in cfg['psg']:
            solo = [x if k == v else b'\xeb' for k, x in enumerate(vs)]
            pr = R.psg_script_frames(solo, insts, max_s=frames / 60 + 0.1, raw=True, gain_db=lift, wave_top=R.WAVES_TOP)
            per_v[v] = (R.psg_echo(pr, cfg['echo']) + [(0xf000,) * 3] * frames)[:frames]
        prow = []
        for f in range(frames):
            ws = {v: per_v[v][f][2] for v in per_v}
            p = sum(10 ** (-(w >> 12) / 5) for w in ws.values() if w >> 12 != 15)
            if p <= 0: prow.append((0xf000,) * 3); continue
            att = min(15, max(0, round(-5 * np.log10(p))))
            cw = ws[cfg["clock_voice"]] if ws[cfg['clock_voice']] >> 12 != 15 else max(ws.values(), key=lambda w: -(w >> 12))
            prow.append((0xf000, 0xf000, att << 12 | (cw & 0xfff)))
    else:
        prow = R.psg_script_frames(one, insts, max_s=frames / 60 + 0.1, mix_noise=True, raw=True, gain_db=lift,
                                   wave_top=R.WAVES_TOP)
        prow = R.psg_echo(prow, cfg['echo'])
    prow = (prow + [(0xf000,) * 3] * frames)[:frames]
    ldac = 10 * np.log10(np.maximum(power, 1e-12))
    wave_db = max(20 * np.log10(max(np.abs(np.asarray(insts[r[v][4]]['play'], float)).max() / 32768, 1e-3))
                  if not r[v][2] else 0.0 for v in cfg['psg'] for r in (rows if name == 'burning_house' else rows[::30])
                  if r[v][0] > 0) if cfg['psg'] else 0.0
    psg_db = [-2 * ((w >> 12) - R.PSG_FX_ATT) - lift + wave_db for r in prow for w in r if w >> 12 != 15]
    mix = PSG_MIX_DB + (PSG_NOISE_DB if all(w >> 12 == 15 for r in prow for w in r[:2]) else 0)
    off = min(-ldac.max(), mix - max(psg_db, default=-99))
    if 'like' in cfg: off = _like[cfg['like']]['off']
    gain = cfg.get('gain', 0)
    d = ldac + off + cfg['bal'] + gain
    heard = power >= 1e-9
    top = min(0.0, d[heard].max())
    if 'like' in cfg: top = _like[cfg['like']]['top']
    _like[name] = dict(off=off, top=top, src=whistle)
    under = np.maximum(top - d, 0)
    kdac = np.argmin(np.abs(under[:, None] - np.array(LADDER)), 1)
    kdac[(under > LADDER[-1] + 3) | ~heard] = LEVELS - 1
    shift = int(round((mix - off + lift - wave_db - gain - cfg.get('psg_db', 0)) / 2))
    body = np.round(np.asarray(src, float) * 10 ** (top / 20)).astype(int)
    lp = len(body)
    samp = ((np.concatenate([body, body[:64]]) + 128) & 0xff).astype(np.uint8)
    if os.environ.get('NOISE_PART') == 'psg': kdac[:] = LEVELS - 1
    if os.environ.get('NOISE_PART') == 'dac': prow = [(0xf000,) * 3] * len(prow)
    tf = vgm.Timeline()
    last_st = last_k = None
    since = HIT_FRAMES
    for f in range(end_f[0]):
        tf.t = f * FRAME
        st = int(round(256 * hz[f] / rate)) if amp[f] > 0 else (last_st or 128)
        st = max(1, min(255, st))
        if since >= HIT_FRAMES or f == loop_f[0]:
            tf.put('pcm', 4, 0, st, 'loop', lp, lp)
            since, last_st, last_k = 0, st, None
        since += 1
        if st != last_st: tf.put('pstep', st); last_st = st
        if kdac[f] != last_k: tf.put('ntab', 0, int(kdac[f])); last_k = kdac[f]
    tp = vgm.Timeline()
    sent = [dict() for _ in range(3)]
    for f in range(end_f[1]):
        tp.t = f * FRAME
        r = prow[f]
        for ch in range(3):
            w = r[ch]
            att = 15 if w >> 12 == 15 else min(15, max(0, (w >> 12) - R.PSG_FX_ATT + shift))
            d = sent[ch]
            if ch < 2:
                per = w & 0x3ff
                if att != 15 and d.get('per') != per:
                    tp.psg(0x80 | ch << 5 | per & 15); tp.psg(per >> 4 & 0x3f); d['per'] = per
                if d.get('att') != att: tp.psg(0x90 | ch << 5 | att); d['att'] = att
            else:
                mode, per = (w >> 10) & 3, w & 0x3ff
                if att != 15:
                    if mode == 3 and d.get('t2') != per:
                        tp.psg(0xC0 | per & 15); tp.psg(per >> 4 & 0x3f); tp.psg(0xDF); d['t2'] = per
                    if d.get('mode') != mode: tp.psg(0xE4 | mode); d['mode'] = mode
                if d.get('att') != att: tp.psg(0xF0 | att); d['att'] = att
    lf = lambda f: None if f is None else f * FRAME
    return (tf, [samp], lf(loop_f[0]), end_f[0] * FRAME, tp, lf(loop_f[1]), end_f[1] * FRAME,
            dict(noise=noise, inst=dinst, top=top, src=lp, steps=(int(round(256 * hz[amp > 0].min() / rate)),
                 int(round(256 * top / rate))), dac_db=float(top), shift=shift, under=under[heard], level=kdac[heard]))
if __name__ == '__main__':
    for nm in sys.argv[1:] or SONGS:
        r = render(nm)
        tf, tp = r[0], r[4]
        if r[2] is None:
            print(nm, 'sample %d B, FM cmds %d, PSG writes %d, once: %d frames' % (len(r[1][0]), len(tf.cmds),
                  len(tp.cmds), r[3] // FRAME), r[7])
            continue
        print(nm, 'sample %d B (loop %d), FM cmds %d, PSG writes %d, loops (frames) FM %d-%d PSG %d-%d' % (
            len(r[1][0]), r[7]['src'], len(tf.cmds), len(tp.cmds), r[2] // FRAME, r[3] // FRAME, r[5] // FRAME,
            r[6] // FRAME), r[7])
