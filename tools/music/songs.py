import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from akao import song_ids, DISASM, PARTS, mml_path
import vgm
import noise_songs
sys.path.insert(0, os.path.join(HERE, '..'))
from content import SONGS as DEMO
PART_IDS = {0x60: ('phantom_train_2', 0x20, 'Phantom Train', '(Phantom Train: the train)')}
DEMO = list(DEMO) + [k for k, v in PART_IDS.items() if v[1] in DEMO]
NEAR_SAME = 0.98
def near_merge(pool, halves):

    import numpy as np
    a = [np.frombuffer(x, np.uint8).astype(float) - 128 for x in pool]
    def alike(i, j):
        L, Lm = min(len(a[i]), len(a[j])), max(len(a[i]), len(a[j]))
        if halves[i] != halves[j] or L < 64 or L < 0.5 * Lm: return False
        x = np.zeros(Lm); x[:len(a[i])] = a[i]; y = np.zeros(Lm); y[:len(a[j])] = a[j]
        e = ((a[i] ** 2).sum() + (a[j] ** 2).sum()) / 2
        return bool(e) and 1 - ((x - y) ** 2).sum() / e >= NEAR_SAME
    keep, reps = list(range(len(a))), []
    for i in sorted(range(len(a)), key=lambda i: (-len(a[i]), i)):
        k = next((r for r in reps if alike(i, r)), None)
        if k is None: reps.append(i)
        else: keep[i] = k
    return keep
CUT_SAME, CUT_DB = 0.98, 1.0
def cut_copies(pool, halves, order, skip):
    import numpy as np
    a = {i: np.frombuffer(bytes(pool[i]), np.uint8).astype(float) - 128 for i in order}
    whole, cut = [], {}
    for i in sorted(order, key=lambda i: (-len(a[i]), i)):
        best, x = None, a[i]
        for k in (whole if i not in skip and len(x) >= 64 else ()):
            y = a[k][:len(x)]
            if halves[k] != halves[i] or not y.any() or not x.any(): continue
            db = 10 * np.log10((y ** 2).sum() / (x ** 2).sum())
            same = 1 - ((x - y) ** 2).sum() / (x ** 2).sum()
            if abs(db) <= CUT_DB and same >= CUT_SAME and (best is None or same > best[0]): best = (same, k)
        if best: cut[i] = best[1]
        else: whole.append(i)
    return cut
BANK_SORT_ITERS = 8000
BANK_SORT_RUNS = 5
def bank_weights(pool, plays):
    W = {}
    for end_t, hits in plays:
        by_ch, ivs = {}, []
        for h in sorted(hits):
            by_ch.setdefault(h[1], []).append(h)
        for hs in by_ch.values():
            for j, (t, ch, k, half, st) in enumerate(hs):
                e = t + (len(pool[k]) * (2 if half else 1) / (vgm.PCM_RATE * st) * vgm.RATE if st else 1e18)
                if j + 1 < len(hs):
                    e = min(e, hs[j + 1][0])
                ivs.append((t, min(e, end_t), ch, k))
        ivs.sort()
        for a, (t0, e0, c0, k0) in enumerate(ivs):
            for t1, e1, c1, k1 in ivs[a + 1:]:
                if t1 >= e0:
                    break
                if c1 != c0 and k1 != k0:
                    key = (min(k0, k1), max(k0, k1))
                    W[key] = W.get(key, 0) + (min(e0, e1) - t1) / max(end_t, 1)
    return W
def bank_sort(pool, pitched, W, seed=1):
    import random
    n = len(pool)
    sizes = [len(x) + (-len(x) % 256) for x in pool]
    def cost(order):
        perm, pads = bank_order([pool[i] for i in order], {p for p, i in enumerate(order) if i in pitched}, quiet=True)
        frac, pos = {}, 0x400
        for new, old in enumerate(sorted(perm, key=perm.get)):
            pos += pads.get(new, 0)
            k, s = order[old], sizes[order[old]]
            frac[k] = {b: (min(pos + s, (b + 1) * 0x8000) - max(pos, b * 0x8000)) / s
                       for b in range(pos // 0x8000, (pos + s - 1) // 0x8000 + 1)}
            pos += s
        c = sum(w * (1 - sum(f * frac[j].get(b, 0) for b, f in frac[i].items())) for (i, j), w in W.items())
        return c + sum(pads.values()) / 1024
    start = cost(list(range(n)))
    runs = []
    for s in range(BANK_SORT_RUNS):
        rng = random.Random(seed + s)
        order = list(range(n))
        best = start
        for _ in range(BANK_SORT_ITERS if n > 2 else 0):
            new = order[:]
            i, j = rng.randrange(n), rng.randrange(n)
            if rng.random() < 0.5:
                new.insert(j, new.pop(i))
            else:
                new[i], new[j] = new[j], new[i]
            c = cost(new)
            if c <= best:
                order, best = new, c
        runs.append((best, s, order))
    best, s, order = min(runs)
    vprint('sample order for the banks: cost %.3f -> %.3f (pairs %d; runs %s)' % (
        start, best, len(W), ' '.join('%.3f' % r[0] for r in runs)))
    return order
def bank_order(pool, pitched, quiet=False):
    sizes = [len(x) + (-len(x) % 256) for x in pool]
    assert all(sizes[i] <= 0x8000 for i in pitched), 'a pitched sample over 32 KB'
    fits = lambda p, i: i not in pitched or p // 0x8000 == (p + sizes[i] - 1) // 0x8000
    seq, pos, wait, pads = [], 0x400, [], {}
    for i in range(len(pool)):
        if not fits(pos, i):
            wait.append(i); continue
        seq.append(i); pos += sizes[i]
        for w in list(wait):
            if fits(pos, w):
                seq.append(w); pos += sizes[w]; wait.remove(w)
    for w in wait:
        if not fits(pos, w):
            pads[len(seq)] = -pos % 0x8000; pos += pads[len(seq)]
        seq.append(w); pos += sizes[w]
    if pitched and not quiet:
        vprint('pitched samples: %d (%d KB), bank padding %d bytes' % (len(pitched), sum(sizes[i] for i in pitched) // 1024,
                                                                     sum(pads.values())))
    return {old: new for new, old in enumerate(seq)}, pads
def main():
    out = sys.argv[1]
    work = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, '..', '..', 'out', 'music')
    os.makedirs(work, exist_ok=True)
    names = song_ids()
    names.update({k: v[0] for k, v in PART_IDS.items()})
    pool, pool_ix, tracks, before, rendered, pitched = [], {}, [], 0, [], set()
    track_sids = []
    opera = []
    plays = []
    noise_psg = {}
    times = {}
    drums = {}
    pending = []
    for sid in DEMO:
        name = names[sid]
        if name in noise_songs.SONGS and ('like' in noise_songs.SONGS[name] or noise_songs.SONGS[name].get('overlay')):

            tl, samples, loop_t, end_t = vgm.render(name)
            hits = vgm.pcm_hits(tl, samples)
            ntl, nsamp, _, _, tlp, ploop, pend, info = noise_songs.render(
                name, span=(round(loop_t / noise_songs.FRAME), round(end_t / noise_songs.FRAME)))
            k0 = len(samples)
            samples = samples + nsamp
            tl.cmds += [(t, q + 10 ** 6, ('pcm', c[1], c[2] + k0) + c[3:] if c[0] == 'pcm' else
                         ('ntab', c[1] + k0) + c[2:] if c[0] == 'ntab' else c) for t, q, c in ntl.cmds]
            if noise_songs.SONGS[name]['psg']:
                noise_psg[sid] = (tlp, ploop, pend)
            vprint('%02X %s: its wind voices through the noise pass, DAC peak %.1f dB' % (sid, name, info['dac_db']))
            open(os.path.join(work, name + '.vgm'), 'wb').write(vgm.vgm_file(tl, samples, loop_t, end_t))
        elif name in noise_songs.SONGS:
            tl, samples, loop_t, end_t, tlp, ploop, pend, info = noise_songs.render(name)
            hits = []
            noise_psg[sid] = (tlp, ploop, pend)
            vprint('%02X %s: the noise pass (%s), DAC peak %.1f dB' % (sid, name, 'DSP noise' if info['noise'] else
                                                                     'noise wave %d' % info['inst'], info['dac_db']))
            pv = vgm.Timeline(); pv.cmds = tl.cmds + [(t, q + 10 ** 6, c) for t, q, c in tlp.cmds]
            open(os.path.join(work, name + '.vgm'), 'wb').write(vgm.vgm_file(pv, samples, loop_t, end_t))
        else:
            tl, samples, loop_t, end_t = vgm.render(name)
            hits = vgm.pcm_hits(tl, samples)
            drums[sid] = {k for k, m in vgm.SAMPLE_META.items() if m.get('kind') == 'pitched' and m['inst'] not in vgm.PCM_VOICE}
            open(os.path.join(work, name + '.vgm'), 'wb').write(vgm.vgm_file(tl, samples, loop_t, end_t))
        times[sid] = (loop_t, end_t)
        pending.append((sid, name, tl, samples, loop_t, end_t, hits))
    noisy = [x for x in pending if any(c[0] == 'ntab' for _, _, c in x[2].cmds)]
    nspan = {}
    if noisy:
        at = {x[0]: next(c[1] for _, _, c in x[2].cmds if c[0] == 'ntab') for x in noisy}
        block, spans, noise_tab = noise_songs.bundle([x[3][at[x[0]]] for x in noisy])
        vprint('the noise songs: %d loops and %d level tables, %d bytes' % (len(set(spans)), noise_songs.LEVELS, len(block)))
        for x, sp in zip(noisy, spans):
            x[3][at[x[0]]] = block
            nspan[x[0]] = sp
    ref = vgm.pcm_references([(x[3], x[6]) for x in pending])
    import pickle
    _root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'); os.makedirs(os.path.join(_root, 'out', 'music'), exist_ok=True)
    open(os.path.join(_root, 'out', 'music', 'pcm_ref.pkl'), 'wb').write(pickle.dumps(ref))
    slots = []
    for sid, name, tl, samples, loop_t, end_t, hits in pending:
        slots.append(vgm.pcm_apply(tl, samples, hits, ref, name))
        smooth = vgm.pitch_plain(tl, samples, drums.get(sid, ()))
        if smooth: vprint('%02X %s: %d plain hits of the pitched drums to the pitched pass' % (sid, name, smooth))
        vprint('%02X %s: %d slotted hits, slot levels %+d / %+d dB' % (sid, name, len(hits), -2 * slots[-1][0], -2 * slots[-1][1]))
        before += sum(len(x) + (-len(x) % 256) for x in samples)
        glob = []
        halves = {c[2] for _, _, c in tl.cmds if c[0] == 'pcm' and c[1] & 4}
        pitch_ix = {c[2] for _, _, c in tl.cmds if c[0] == 'pcm' and len(c) > 3}
        for k, x in enumerate(samples):
            key = (bytes(x), k in halves)
            if key not in pool_ix:
                pool_ix[key] = len(pool)
                pool.append(x)
            glob.append(pool_ix[key])
            if k in pitch_ix: pitched.add(pool_ix[key])
        tl.cmds = [(t, q, ('pcm', c[1], glob[c[2]]) + c[3:] if c[0] == 'pcm' else
                    ('ntab', glob[c[1]]) + c[2:] if c[0] == 'ntab' else c) for t, q, c in tl.cmds]
        plays.append((end_t, [(t, c[1] & 3, c[2], bool(c[1] & 4),
                               0 if len(c) > 4 and c[4] == 'loop' else
                               c[3] / 256 if len(c) > 3 and isinstance(c[3], (int, float)) and c[3] > 0 else 1)
                              for t, _, c in tl.cmds if c[0] == 'pcm']))
        rendered.append((sid, name, tl, loop_t, end_t, len(samples)))
    keep = near_merge(pool, [h for _, h in sorted(pool_ix, key=pool_ix.get)])
    order = sorted(set(keep))
    halves = [h for _, h in sorted(pool_ix, key=pool_ix.get)]
    cuts = cut_copies(pool, halves, order, {keep[i] for i in pitched})
    lens = [len(pool[keep[i]]) for i in range(len(pool))]
    vprint('cut-short copies played from the longer sample: %d (%d KB less)' % (
        len(cuts), sum(len(pool[i]) + (-len(pool[i]) % 256) for i in cuts) // 1024))
    cut_end = {old: -(-lens[old] // 256) for old in range(len(pool)) if keep[old] in cuts}
    keep = [cuts.get(k, k) for k in keep]
    order = [i for i in order if i not in cuts]
    new_ix = {old: order.index(keep[old]) for old in range(len(pool))}
    if len(order) < len(pool):
        vprint('near-identical samples merged: %d -> %d (%d KB less)' % (len(pool), len(order),
              (sum(map(len, pool)) - sum(len(pool[i]) for i in order)) // 1024))
    full_pool = [range(n) for n in lens]
    pitched = {new_ix[i] for i in pitched}
    pool = [pool[i] for i in order]
    W = {}
    for (i, j), w in bank_weights(full_pool, plays).items():
        i, j = sorted((new_ix[i], new_ix[j]))
        if i != j: W[i, j] = W.get((i, j), 0) + w
    srt = bank_sort(pool, pitched, W)
    at = {old: new for new, old in enumerate(srt)}
    pool = [pool[i] for i in srt]
    pitched = {at[i] for i in pitched}
    new_ix = {k: at[v] for k, v in new_ix.items()}
    perm, pad_before = bank_order(pool, pitched)
    pool = [pool[i] for i in sorted(perm, key=perm.get)]
    pitched = {perm[i] for i in pitched}
    new_ix = {k: perm[v] for k, v in new_ix.items()}
    sdat, sidt = bytearray(), []
    for x in pool:
        sidt.append(len(sdat) // 256)
        d = bytes((int(b) - 128) & 0xff for b in x)
        sdat += d + bytes(-len(d) % 256)
        if len(sidt) - 1 in pitched:
            assert (0x400 + sidt[-1] * 256) // 0x8000 == (0x400 + len(d) - 1 + sidt[-1] * 256) // 0x8000
        if len(sidt) in pad_before:
            sdat += bytes(pad_before[len(sidt)])
    sidt.append(len(sdat) // 256)
    sid_span = lambda old: (sidt[new_ix[old]], sidt[new_ix[old]] + cut_end[old] if old in cut_end else sidt[new_ix[old] + 1])
    def page(k, level):
        addr = 0x400 + (sidt[k] + noise_tab + level) * 256
        assert addr // 0x8000 == (0x400 + sidt[k] * 256) // 0x8000 and k in pitched
        return 0x80 | (addr & 0x7fff) >> 8
    noise_pages = {}
    for sid, name, tl, loop_t, end_t, nsamp in rendered:
        nk = {c[1] for _, _, c in tl.cmds if c[0] == 'ntab'}
        span_of = lambda old: tuple(sidt[new_ix[old]] + v for v in nspan[sid]) if old in nk else sid_span(old)
        noise_pages[sid] = [(('ntab', page(new_ix[c[1]], c[2])), c[2]) for _, _, c in tl.cmds if c[0] == 'ntab']
        tl.cmds = [(t, q, ('pcm', c[1], span_of(c[2])) + c[3:] if c[0] == 'pcm' else
                    ('ntab', page(new_ix[c[1]], c[2])) if c[0] == 'ntab' else c) for t, q, c in tl.cmds]
        used = sorted({c[2] for _, _, c in tl.cmds if c[0] == 'pcm'})
        assert len(used) <= 63, '%s: %d samples, the id table holds 63' % (name, len(used))
        loc = {g: k for k, g in enumerate(used)}
        assert len(used) <= 63 and all(c[1] >> 3 < 3 for _, _, c in tl.cmds if c[0] == 'pcm'), name
        tl.cmds = [(t, q, ('pcm', c[1] & 7, loc[c[2]] | (c[1] >> 3) << 6) + c[3:] if c[0] == 'pcm' else c) for t, q, c in tl.cmds]
        track_sids.append(used)
        opera.append(name not in noise_songs.SONGS and
                     any(c[0] == 'pcm' and len(c) > 4 and c[4] == 'loop' for _, _, c in tl.cmds))
        xgm = vgm.xgm_file(tl, [], loop_t, end_t)
        open(os.path.join(work, name + '.xgm'), 'wb').write(xgm)
        c = vgm.compile_xgm(xgm)
        slen, fml, psl = struct.unpack_from('<HHH', c, 2)
        assert slen == 0
        fm = c[0x100:0x100 + fml * 256]
        psg = c[0x100 + fml * 256:0x100 + (fml + psl) * 256]
        if sid in noise_psg:
            tlp, ploop, pend = noise_psg[sid]
            cp = vgm.compile_xgm(vgm.xgm_file(tlp, [], ploop, pend))
            _, fml2, psl2 = struct.unpack_from('<HHH', cp, 2)
            psg = cp[0x100 + fml2 * 256:0x100 + (fml2 + psl2) * 256]
        tracks.append((sid, fm, psg))
        vprint('%02X %s: %d + %d bytes of streams, %d samples' % (sid, name, len(fm), len(psg), len(used)))
        for f in (name + '_music.c', name + '_music.h'):
            if os.path.exists(os.path.join(out, f)):
                os.remove(os.path.join(out, f))
    assert len(tracks) <= 128, 'XGM2 multi-track: 128 tracks at most'
    assert sidt[-1] < 0xFFFF, 'the bank past 16 MB'
    fmd, psgd, fmid, psgid = bytearray(), bytearray(), [], []
    for _, fm, psg in tracks:
        fmid.append(len(fmd) // 256)
        fmd += fm
        psgid.append(len(psgd) // 256)
        psgd += psg
    tbl = lambda v, n: b''.join(struct.pack('<H', a) for a in v) + b'\xff' * (n - 2 * len(v))
    data = (bytes([0x10, 0x0A]) + struct.pack('<HHH', len(sdat) // 256, len(fmd) // 256, len(psgd) // 256)
            + tbl([], 504) + tbl(fmid, 256) + tbl(psgid, 256) + bytes(sdat) + bytes(fmd) + bytes(psgd))
    assert len(data) == 0x400 + len(sdat) + len(fmd) + len(psgd)
    open(os.path.join(work, 'music_bank.xgc'), 'wb').write(data)
    rows = ',\n    '.join(', '.join('0x%02X' % b for b in data[k:k + 32]) for k in range(0, len(data), 32))
    open(os.path.join(out, 'music_bank.c'), 'w').write(
        ''
        '\n#include <genesis.h>\n\nconst u8 music_bank[%d] __attribute__((aligned(32768), section(".text.z80")))'
        ' = {\n    %s\n};\n' % (len(data), rows))
    n_ids = max(names) + 1
    with open(os.path.join(out, 'songs.h'), 'w') as f:
        f.write('\n#pragma once\n#include <genesis.h>\n\n'
                '#define NUM_SONGS %d\nextern const u8 music_bank[%d];\n'
                'extern const u8 song_track[NUM_SONGS];\n'
                'extern const s8 song_pcm_slot[%d][2];\n'
                'extern const u8 song_opera[%d];\n'
                'extern const char *const song_title[NUM_SONGS];\n'
                'extern const u16 song_samples_at[%d];\n'
                'extern const u16 song_samples[%d][2];\n'
                % (n_ids, len(data), len(tracks), len(tracks), len(tracks) + 1, max(sum(map(len, track_sids)), 1)))
        if noisy:
            pg = {c[1] - lv for x in noisy for c, lv in noise_pages[x[0]]}
            assert len(pg) == 1, 'the noise songs share one set of tables'
            f.write('#define NOISE_TABLES %d\n#define NOISE_PAGE 0x%02X\n'
                    '#define NOISE_DB4 { %s }\n'
                    % (noise_songs.LEVELS, pg.pop(), ', '.join(str(round(4 * v)) for v in noise_songs.LADDER + (noise_songs.LADDER[-1] + 6,))))
        for k, v in PART_IDS.items():
            if v[1] not in times: continue
            loop_t, end_t = times[v[1]]
            f.write('#define SONG_PART_FC_FIRST %d    /* %02X */\n'
                    '#define SONG_PART_FC_LOOP %d\n'
                    % (round(end_t / vgm.RATE * 60), v[1], round((end_t - loop_t) / vgm.RATE * 60 * 256)))
    with open(os.path.join(out, 'songs.c'), 'w') as f:
        f.write('\n#include "songs.h"\n')
        f.write('\nconst u8 song_track[NUM_SONGS] = {\n    [0 ... NUM_SONGS - 1] = 0xFF,\n')
        for k, (sid, _, _) in enumerate(tracks):
            f.write('    [0x%02X] = %d,\n' % (sid, k))
        f.write('};\n')
        f.write('\nconst s8 song_pcm_slot[%d][2] = {\n%s\n};\n' % (len(tracks), ',\n'.join(
            '    { %d, %d }   /* %d %02X */' % (a, b, k, tracks[k][0]) for k, (a, b) in enumerate(slots))))
        f.write('\nconst u8 song_opera[%d] = { %s };   /* %s */\n' % (len(tracks), ', '.join(
            str(int(o)) for o in opera), ' '.join('$%02X' % tracks[k][0] for k, o in enumerate(opera) if o)))
        f.write('\nconst char *const song_title[NUM_SONGS] = {\n')
        for sid in DEMO:
            title = names[sid]
            for line in open(mml_path(names[sid]), encoding='utf8'):
                if line.startswith('#TITLE'):
                    title = line[6:].strip()
                    break
            title = {v[1]: v[3] for v in PART_IDS.values()}.get(sid, {k: v[2] for k, v in PART_IDS.items()}.get(sid, title))
            title = ''.join(c for c in title if 32 <= ord(c) < 127).replace('"', "'")
            title = ' '.join(title.replace('&', 'and').split())
            f.write('    [0x%02X] = "%s",\n' % (sid, title))
        f.write('};\n')
        at = [0]
        for v in track_sids: at.append(at[-1] + len(v))
        f.write('\nconst u16 song_samples_at[%d] = { %s };\n' % (len(at), ', '.join(map(str, at))))
        f.write('\nconst u16 song_samples[%d][2] = {\n%s\n};\n' % (max(at[-1], 1), ',\n'.join(
            '    ' + ', '.join('{ %d, %d }' % p for p in v) for v in track_sids if v) or '    { 0, 0 }'))
    vprint('%d songs, %d samples (%d KB; %d KB as separate songs), streams %d KB: bank %d KB'
          % (len(DEMO), len(pool), len(sdat) // 1024, before // 1024, (len(fmd) + len(psgd)) // 1024, len(data) // 1024))
if __name__ == '__main__':
    main()
