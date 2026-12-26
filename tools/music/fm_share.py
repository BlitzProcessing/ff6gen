import os

V = None
FM_SHARE_MIN = float(os.environ.get('FM_SHARE_MIN', '5.0'))
FM_SHARE_REST = float(os.environ.get('FM_SHARE_REST', '0.4'))

FM_SHARE_PARTIAL = os.environ.get('FM_SHARE_PARTIAL', '1') != '0'
PCM_MARGIN = 0.1
DAC_GAP = 0.1
def bind(vgm):
    global V
    V = vgm
def channel_busy(acts, nfm, end):
    guard = V.RELEASE_GUARD * V.RATE
    ev = {k: [] for k in range(nfm)}
    for a in sorted(acts, key=lambda a: (a[0], a[1])):
        if a[2] in ('on', 'off'):
            ev[a[5]].append(a)
    busy = {}
    for k, lst in ev.items():
        spans, cur = [], None
        for a in lst:
            if a[2] == 'on':
                if cur is None:
                    cur = a[0]
            elif cur is not None:
                spans.append((cur, a[0] + guard)); cur = None
        if cur is not None:
            spans.append((cur, end))
        busy[k] = merge(spans)
    return busy
def merge(spans):
    out = []
    for s, e in sorted(spans):
        if out and s <= out[-1][1]:
            out[-1] = (out[-1][0], max(out[-1][1], e))
        else:
            out.append((s, e))
    return out
def complement(spans, end):
    out, t = [], 0
    for s, e in spans:
        if s > t:
            out.append((t, s))
        t = max(t, e)
    if t < end:
        out.append((t, end))
    return out
def pcm_free(tl, samples, end):
    spans = []
    for t, _, c in tl.cmds:
        if c[0] == 'pcm':
            e = t + int(len(samples[c[2]]) / (V.PCM_RATE / 2 if c[1] & 4 else V.PCM_RATE) * V.RATE *
                        (256 / c[3] if len(c) > 3 and isinstance(c[3], (int, float)) and c[3] > 0 else 1))
            spans.append((t - int(PCM_MARGIN * V.RATE), e + int(PCM_MARGIN * V.RATE)))
    return complement(merge(spans), end)
def phrases_of(fm_notes, inst, at):
    by = {}
    for ci, n in fm_notes:
        by.setdefault(ci, []).append(n)
    out = []
    for ci, ns in sorted(by.items()):
        ns.sort(key=lambda n: n.tick)
        cur = []
        for n in ns:
            if cur and (at(n.tick) - at(cur[-1].tick + cur[-1].dur) >= FM_SHARE_REST * V.RATE or
                        V._base(inst[n.prog]) != V._base(inst[cur[-1].prog])):
                out.append((ci, cur)); cur = []
            cur.append(n)
        if cur:
            out.append((ci, cur))
    return out
def lost_notes(acts, over, fm_notes, at):
    lost = {id(n) for _, n, _, _ in over}
    played, off_at = set(), {}
    for a in acts:
        if a[2] == 'on':
            played.add(id(a[4]))
        elif a[2] == 'off':
            off_at[id(a[4])] = a[0]
    for _, n in fm_notes:
        if id(n) in played and id(n) in off_at and not n.slur and \
                at(n.tick + n.dur) - off_at[id(n)] > 3 * V.FRAME:
            lost.add(id(n))
    return lost

def apply(vgm, fm_notes, chans, inst, at, nfm, name, acts0, pcm, tl, samples, end, slur0, base):
    bind(vgm)
    acts, dropped, stolen, over = base
    rank = V.part_rank(chans, inst)
    minlen = FM_SHARE_MIN * V.RATE
    busy = channel_busy(acts, nfm, end)
    idle = {k: complement(busy[k], end) for k in busy}
    if nfm == 5 and pcm:
        idle[5] = [(a + int(DAC_GAP * V.RATE), b - int(DAC_GAP * V.RATE)) for a, b in pcm_free(tl, samples, end)
                   if b - a - 2 * int(DAC_GAP * V.RATE) >= minlen]
    lost = lost_notes(acts, over, fm_notes, at)
    if not lost:
        return None
    played = {}
    for a in acts:
        if a[2] == 'on':
            played[id(a[4])] = a[5]
    cands = []
    for ci, ns in phrases_of(fm_notes, inst, at):
        mine = sum(id(n) in lost for n in ns)
        if not mine:
            continue
        ps, pe = at(ns[0].tick), at(ns[-1].tick + ns[-1].dur)
        own = {}
        for n in ns:
            k = played.get(id(n))
            if k is not None:
                own.setdefault(k, []).append((at(n.tick), at(n.tick + n.dur) + int(V.RELEASE_GUARD * V.RATE)))
        for k in sorted(idle):
            if k == 5 and (pcm or name not in V.NO_SFX_SONGS) and rank.get(ci, 0) >= 2:
                continue
            spans = merge(idle[k] + (own.get(k, []) if k < 5 or nfm == 6 else []))
            for a, b in spans:
                if a <= ps + V.FRAME and pe <= b and b - a >= minlen:
                    cands.append((mine, ci, ns, k, ps, pe, b, False)); break
            else:
                if not FM_SHARE_PARTIAL:
                    continue
                guard = int(V.RELEASE_GUARD * V.RATE)
                for a, b in spans:
                    if not (a <= ps + V.FRAME < b):
                        continue
                    head = [n for n in ns if at(n.tick + n.dur) + guard <= b]
                    if not head:
                        continue
                    he = at(head[-1].tick + head[-1].dur)
                    hm = sum(id(n) in lost for n in head)
                    if hm and he - ps >= minlen:
                        cands.append((hm, ci, head, k, ps, he, b, True)); break
                else:
                    continue
            break
    def trial(cs):
        picked, used = [], {}
        for mine, ci, ns, k, ps, pe, b, _ in sorted(cs, key=lambda c: (rank.get(c[1], 0) if c[3] == 5 else 0, -c[0])):
            if all(pe <= s or ps >= e for s, e in used.get(k, [])):
                used.setdefault(k, []).append((ps, pe))
                picked.append((ci, ns, k, ps, pe, b))
        if not picked:
            return None
        pinned = {id(n) for _, ns, *_ in picked for n in ns}
        blocked = [(k, ps, pe + int(V.RELEASE_GUARD * V.RATE)) for _, _, k, ps, pe, _b in picked if k < nfm]
        for _, n in fm_notes:
            n.slur = slur0[id(n)]
        rest = [x for x in fm_notes if id(x[1]) not in pinned]
        import contextlib, io
        with contextlib.redirect_stdout(io.StringIO()):
            acts2, d2, s2, over2 = V.fm_voices(rest, chans, inst, at, nfm, name, list(acts0), pcm, blocked)
            d3 = 0
            for ci, ns, k, ps, pe, b in picked:
                a3, dd, ss, _ = V.fm_voices([(ci, n) for n in ns], chans, inst, at, 1, name, list(acts0), pcm)
                for a in a3:
                    if a[2] in ('on', 'off'):
                        a[5] = k
                acts2 += a3
                d3 += dd + ss
        return d2 + s2 + d3, (acts2, d2 + d3, s2, over2, picked)
    tries = [r for r in (trial(cands), trial([c for c in cands if not c[7]]) if any(c[7] for c in cands) else None) if r]
    if not tries:
        return None
    new_lost, best = min(tries, key=lambda r: r[0])
    if new_lost >= dropped + stolen:
        for _, n in fm_notes:
            n.slur = slur0[id(n)]
        return None
    acts2, d23, s2, over2, picked = best
    if len(tries) > 1:
        new_lost, (acts2, d23, s2, over2, picked) = trial([c for c in cands if not c[7]] if best is tries[1][1] else cands)
    log = 'FM_SHARE: %s; lost %d -> %d' % ('; '.join('part %d %s %.1f-%.1f s on FM %d (%d notes)' % (
        ci + 1, V._base(inst[ns[0].prog]), ps / V.RATE, pe / V.RATE, k + 1, len(ns)) for ci, ns, k, ps, pe, b in picked),
        dropped + stolen, new_lost)
    return acts2, d23, s2, over2, log, picked
LOCK_TOL = 0.017
LOCK_END = 0.05
LOCK_PARTS = 2
LOCK_SMOOTH = 2
def locked_ids(vgm, fm_notes, at):
    import bisect
    R = vgm.RATE
    allv = sorted(((at(n.tick), at(n.tick + n.dur), ci) for ci, n in fm_notes), key=lambda x: x[0])
    st = [a[0] for a in allv]
    tol, end = int(LOCK_TOL * R), int(LOCK_END * R)
    by = {}
    for ci, n in fm_notes:
        by.setdefault(ci, []).append(n)
    out = set()
    for ci, ns in by.items():
        ns.sort(key=lambda n: n.tick)
        flag = []
        for n in ns:
            s, e = at(n.tick), at(n.tick + n.dur)
            parts = {o[2] for o in allv[bisect.bisect_left(st, s - tol):bisect.bisect_right(st, s + tol)]
                     if o[2] != ci and abs(o[1] - e) <= end}
            flag.append(len(parts) >= LOCK_PARTS)
        for i, n in enumerate(ns):
            w = flag[max(0, i - LOCK_SMOOTH):i + LOCK_SMOOTH + 1]
            if sum(w) * 2 > len(w):
                out.add(id(n))
    return out
