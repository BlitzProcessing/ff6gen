import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import glob, json, os, re, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from cdedupe import dedupe
import tilelz
from textpack import Codec
from textpack_sources import menu_payloads, menu_names
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'gfx'))
from snesgfx import bgr555_to_rgb, rgb_to_md, pack_md_tile
import numpy as np
import colorconv as cc
import colorconv_eval as ev
LAYERS = {'BG%d%s' % (b, s): (b - 1) * 4 + i for b in (1, 2, 3) for i, s in enumerate('ABCD')}
CURSOR_FLAGS = {'NO_Y_WRAP': 0x01, 'NO_X_WRAP': 0x80, 'NO_XY_WRAP': 0x81}
def char_table(disasm):
    rev = {}
    for name in ('null_terminated_en', 'text_en', 'small_symbols_en'):
        tbl = json.load(open(os.path.join(disasm, 'tools/char_table/%s.json' % name), encoding='utf-8'))
        for k, v in tbl.items():
            for s in (v if isinstance(v, list) else [v]):
                rev.setdefault(s, int(k, 16))
    rev['{0}'] = 0
    return rev
def encode(text, rev):
    out, i = [], 0
    keys = sorted(rev, key=len, reverse=True)
    while i < len(text):
        for k in keys:
            if text.startswith(k, i):
                out.append(rev[k]); i += len(k); break
        else:
            raise ValueError('no code for %r in %r' % (text[i:], text))
    return [0 if c == 0 else 0x7f if c >= 0xfe else c - 0x60 if c >= 0x80 else c for c in out]
def strings_of(arg):
    return ''.join(re.findall(r'"((?:[^"\\]|\\.)*)"', arg))

def split_args(s):
    out, depth, cur = [], 0, ''
    for ch in s:
        if ch == '{': depth += 1
        if ch == '}': depth -= 1
        if ch == ',' and depth == 0:
            out.append(cur.strip()); cur = ''
        else:
            cur += ch
    if cur.strip(): out.append(cur.strip())
    return out
class Eval:
    def __init__(self):
        self.sym = {'LANG_EN': 1, 'LANG_JP': 0}
    def __call__(self, e):
        e = e.strip().strip('{}').replace('::', '').replace('@', '_at_')
        e = re.sub(r'!(?!=)', ' not ', e)
        e = re.sub(r'\$([0-9a-fA-F]+)', r'0x\1', e).replace('%', '0b')
        return int(eval(e, {}, self.sym))
def preprocess(lines, ev, consts):
    stack = []
    active = lambda: all(a for a, _ in stack)
    i = 0
    while i < len(lines):
        raw = lines[i].split(';')[0].rstrip()
        s = raw.strip()
        i += 1
        m = re.match(r'\.(if|elseif)\s+(.*)', s)
        if m and not s.startswith('.ifdef') and not s.startswith('.ifndef'):
            if m.group(1) == 'if':
                c = active() and bool(ev(m.group(2)))
                stack.append((c, c))
            else:
                a, taken = stack.pop()
                c = not taken and bool(ev(m.group(2)))
                stack.append((c, taken or c))
            continue
        if s.startswith('.ifdef') or s.startswith('.ifndef'):
            stack.append((True, True)); continue
        if s == '.else':
            a, taken = stack.pop(); stack.append((not taken, True)); continue
        if s == '.endif':
            stack.pop(); continue
        if not active():
            continue
        m = re.match(r'\.repeat\s+([^,]+)(?:,\s*(\w+))?$', s)
        if m:
            body, depth = [], 1
            while depth:
                t = lines[i].split(';')[0].strip(); i += 1
                if t.startswith('.repeat'): depth += 1
                if t == '.endrep': depth -= 1
                if depth: body.append(lines[i - 1])
            n = ev(m.group(1))
            for k in range(n):
                if m.group(2): ev.sym[m.group(2)] = k
                yield from preprocess(body, ev, consts)
            continue
        m = re.match(r'(@?\w+)\s*:?=\s*(.+)$', s)
        if m and not s.startswith('.'):
            try: ev.sym[m.group(1).replace('@', '_at_')] = ev(m.group(2))
            except Exception: pass
            continue
        yield raw
def constants(disasm, ev):
    for f in glob.glob(os.path.join(disasm, 'src/menu/*.inc')) + glob.glob(os.path.join(disasm, 'src/include/*.inc')):
        for line in open(f, encoding='utf-8', errors='replace'):
            m = re.match(r'\s*(\w+)\s*=\s*(\$?[0-9a-fA-F]+|\d+)\s*(;.*)?$', line)
            if m:
                try: ev.sym.setdefault(m.group(1), ev(m.group(2)))
                except Exception: pass
def main(disasm, out):
    texts, strs, descs, skipped = menu_payloads(disasm)
    codec = Codec.load(out)
    def packed(v, pairs=True):
        enc = codec.encode(bytes(v), pairs=pairs)
        assert codec.decode(enc) == bytes(v)
        return list(enc)
    wins, cprop, cpos = {}, {}, {}
    order = []
    for f in sorted(glob.glob(os.path.join(disasm, 'src/menu/*.asm'))):
        ev = Eval(); constants(disasm, ev)
        label = None
        for raw in preprocess(open(f, encoding='utf-8', errors='replace').read().split('\n'), ev, None):
            s = re.sub(r'^@\w+:\s*', '', raw.strip())
            m = re.match(r'([A-Za-z_]\w*):\s*(.*)$', s)
            if m:
                label, s = m.group(1), m.group(2)
            m = re.match(r'(_?)(window_pos|cursor_prop|cursor_pos)\s+(.*)$', s)
            if not m or not label: continue
            kind, args = m.group(2), split_args(m.group(3))
            if m.group(1): args = ['{%s, %s}' % (args[0], args[1])] + args[2:] if kind == 'cursor_pos' else args
            if kind == 'window_pos':
                if m.group(1):
                    w, h = ev(args[2]), ev(args[3])
                else:
                    w, h = (ev(v) for v in split_args(args[2].strip()[1:-1]))
                x, y = (ev(v) for v in split_args(args[1].strip()[1:-1]))
                name, k = label, 2
                while name in wins: name, k = '%s_%d' % (label, k), k + 1
                wins[name] = [LAYERS[args[0]], x, y, w, h]
            elif kind == 'cursor_prop':
                x0, y0 = (ev(v) for v in split_args(args[0].strip()[1:-1]))
                nx, ny = (ev(v) for v in split_args(args[1].strip()[1:-1]))
                fl = 0
                for t in (args[2].split('|') if len(args) > 2 else []):
                    fl |= CURSOR_FLAGS[t.strip()]
                if label in cprop: print('duplicate cursor_prop', label, file=sys.stderr); continue
                cprop[label] = [fl, x0, y0, nx, ny]
            else:
                x, y = (ev(v) for v in split_args(args[0].strip()[1:-1]))
                cpos.setdefault(label, []).extend([x & 0xff, y & 0xff])
    rows = lambda v: ', '.join('0x%02X' % b for b in v)
    c = ['',
         '#include "menu_data.h"']
    h = ['#pragma once', '#include <genesis.h>',
         '',
         '',
         '',
         '',
         '#define ML_BG1A 0', '#define ML_BG2A 4', '#define ML_BG3A 8',
         '#define CURSOR_NO_Y_WRAP 0x01', '#define CURSOR_NO_X_WRAP 0x80']
    def ink(n):
        b = open(os.path.join(disasm, 'assets/gfx/menu_pal/pal_%04x.pal' % n), 'rb').read()
        return rgb_to_md(bgr555_to_rgb(b[6] | b[7] << 8))
    h.append('#define MENU_COL_GRAY 0x%03X' % ink(1))
    h.append('#define MENU_COL_TEAL 0x%03X' % ink(3))
    h.append('#define MENU_COL_YELLOW 0x%03X' % ink(2))
    for k, v in texts.items():
        v = v[:3] + packed(v[3:])
        c.append('const u8 MT_%s[%d] = { %s };' % (k, len(v), rows(v)))
        h.append('extern const u8 MT_%s[%d];' % (k, len(v)))
    for k, v in strs.items():
        if not v or v[-1] != 0: v = v + [0]
        v = packed(v, pairs=not k.startswith('NAME_CHANGE_LETTERS_'))
        c.append('const u8 MS_%s[%d] = { %s };' % (k, len(v), rows(v)))
        h.append('extern const u8 MS_%s[%d];' % (k, len(v)))
    for k, v in wins.items():
        c.append('const u8 MW_%s[5] = { %s };' % (k, rows(v)))
        h.append('extern const u8 MW_%s[5];' % k)
    for k, v in cprop.items():
        c.append('const u8 MC_%s[5] = { %s };' % (k, rows(v)))
        h.append('extern const u8 MC_%s[5];' % k)
    for k, v in cpos.items():
        c.append('const u8 MP_%s[%d] = { %s };' % (k, len(v), rows(v)))
        h.append('#define MP_%s_N %d' % (k, len(v) // 2))
        h.append('extern const u8 MP_%s[%d];' % (k, len(v)))
    for name, (size, names) in menu_names(disasm).items():
        codes, offs = [], []
        for v in names:
            offs.append(len(codes))
            codes += packed(v + b'\0')
        c.append('const u8 %s[%d] = { %s };' % (name, len(codes), rows(codes)))
        c.append('const u16 %s_ofs[%d] = { %s };' % (name, len(offs), ', '.join(map(str, offs))))
        h.append('#define %s_SIZE %d' % (name.upper(), size))
        h.append('#define %s_COUNT %d' % (name.upper(), len(names)))
        h.append('extern const u8 %s[%d];' % (name, len(codes)))
        h.append('extern const u16 %s_ofs[%d];' % (name, len(offs)))
    for name, names in descs.items():
        data, offs = [], []
        for t in names:
            offs.append(len(data))
            data += packed(t)
        sec = ' __attribute__((section(".page7")))' if name == 'rage_desc' else ''
        if name == 'rage_desc':
            longest = max(b - a for a, b in zip(offs, offs[1:] + [len(data)]))
            assert longest <= 32, longest
            h.append('#define RAGE_DESC_MAX 32                /* %d */' % longest)
        c.append('const u8 %s[%d]%s = { %s };' % (name, len(data), sec, rows(data)))
        c.append('const u16 %s_ofs[%d]%s = { %s };' % (name, len(offs), sec, ', '.join(str(o) for o in offs)))
        h.append('extern const u8 %s[%d];                 /* %s %d */' % (name, len(data), name, len(names)))
        h.append('extern const u16 %s_ofs[%d];' % (name, len(offs)))
    portraits(disasm, c, h)
    text, saved = dedupe('\n'.join(c) + '\n')
    vprint('menu_data.c: %d bytes of identical arrays shared' % saved)
    open(os.path.join(out, 'menu_data.c'), 'w').write(text)
    open(os.path.join(out, 'menu_data.h'), 'w').write('\n'.join(h) + '\n')
    vprint('menu_data: %d texts skipped (no English codes)' % skipped)
    vprint('menu_data: %d texts, %d strings, %d windows, %d cursor props, %d cursor tables' % (
        len(texts), len(strs), len(wins), len(cprop), len(cpos)))
PORTRAITS = ['terra', 'locke', 'cyan', 'shadow', 'edgar', 'sabin', 'celes', 'strago', 'relm', 'setzer', 'mog', 'gau',
             'gogo', 'umaro', 'soldier', 'imp', 'leo', 'banon', 'ghost']
def portrait_pos():
    pos = {}
    for k, (x, y) in zip((0x60, 0x62, 0x64, 0x66), ((0, 0), (16, 0), (0, 16), (16, 16))):
        pos[k], pos[k + 1], pos[k + 0x10], pos[k + 0x11] = (x, y), (x + 8, y), (x, y + 8), (x + 8, y + 8)
    for i, k in enumerate((0x68, 0x69, 0x6a, 0x6b, 0x6c)): pos[k] = (32, 8 * i)
    for i, k in enumerate((0x6d, 0x6e, 0x6f, 0x78)): pos[k] = (8 * i, 32)
    return [pos[0x60 + k if k < 16 else 0x70 + k - 16] for k in range(25)]

OWN_SLOTS = (3, 4, 5, 6, 7, 8, 12, 13, 14, 15)
WHITE_SLOT, WHITE = 2, 0xCEE
def fit_grid(D, w, k, given=()):
    S, given = [], list(given)
    while len(S) < k:
        best = D[:, S + given].min(1) if S + given else np.full(len(w), np.inf)
        cost = w @ np.minimum(best[:, None], D)
        cost[S] = np.inf
        S.append(int(np.argmin(cost)))
    for _ in range(30):
        old = list(S)
        for j in range(k):
            other = S[:j] + S[j + 1:] + given
            cost = w @ np.minimum(D[:, other].min(1)[:, None], D)
            cost[other] = np.inf
            S[j] = int(np.argmin(cost))
        if S == old: break
    return S
DITH_GAP, DITH_GAIN = 24, 2.5
def light_dither(L, T, D, near):
    GL = cc.GEN_LAB[T] * 100
    lin = np.array([cc._lin(np.array(cc.show(cc.GEN[q]), float)) for q in T])
    out = []
    for i in range(len(L)):
        best, m = np.sqrt(D[i, T[near[i]]]) - DITH_GAIN, (int(near[i]),) * 2
        for x in range(len(T)):
            for y in range(x):
                if ((GL[x] - GL[y]) ** 2).sum() > DITH_GAP ** 2: continue
                v = (lin[x] + lin[y]) / 2
                v = 255 * np.where(v <= .0031308, v * 12.92, 1.055 * np.maximum(v, 1e-9) ** (1 / 2.4) - .055)
                e = np.sqrt(((L[i] - cc.cielab(v[None])[0] * 100) ** 2).sum())
                if e < best: best, m = e, (x, y)
        out.append(m)
    return out
def portraits(disasm, c, h):
    pos = portrait_pos()
    order = [(cx, cy) for cx in range(4) for cy in range(4)] + [(4, cy) for cy in range(4)] + \
            [(cx, 4) for cx in range(4)] + [(4, 4)]
    tiles_out, cols_out, err, npx = [], [], 0.0, 0
    for n in PORTRAITS:
        g = open(os.path.join(disasm, 'assets/gfx/portrait/%s/%s.4bpp' % (n, n)), 'rb').read()
        p = open(os.path.join(disasm, 'assets/gfx/portrait/%s/%s.pal' % (n, n)), 'rb').read()
        img = [[0] * 40 for _ in range(40)]
        for t in range(25):
            b, (x0, y0) = g[t * 32:t * 32 + 32], pos[t]
            for y in range(8):
                for x in range(8):
                    img[y0 + y][x0 + x] = sum(((b[(y * 2, y * 2 + 1, 16 + y * 2, 17 + y * 2)[k]] >> (7 - x)) & 1) << k for k in range(4))
        cnt = np.bincount(np.array(img).ravel(), minlength=16).astype(float)
        cnt[0] = 0
        lab = cc.cielab([bgr555_to_rgb(p[i * 2] | p[i * 2 + 1] << 8) for i in range(16)]) * 100
        D = ((lab[:, None, :] - cc.GEN_LAB[None, :, :] * 100) ** 2).sum(-1)
        white = [i for i in range(len(cc.GEN)) if cc.md_word(cc.GEN[i]) == WHITE]
        S = fit_grid(D, cnt, len(OWN_SLOTS), white)
        S.sort(key=lambda i: -cc.GEN_LAB[i][0])
        slots, T = OWN_SLOTS + (WHITE_SLOT,), S + white
        near = np.argmin(D[:, T], axis=1)
        idx = [(0, 0)] + [(slots[p], slots[q]) for p, q in light_dither(lab, T, D, near)[1:]]
        err += float(cnt @ D[:, T].min(1)); npx += cnt.sum()
        for cx, cy in order:
            px = [[idx[img[cy * 8 + y][cx * 8 + x]][(x + y) & 1] for x in range(8)] for y in range(8)]
            tiles_out.append(pack_md_tile(px))
        cols_out.append([cc.md_word(cc.GEN[i]) for i in S])
    data = b''.join(tiles_out)
    dic, blob, at = tilelz.pack_group([data[j:j + 800] for j in range(0, len(data), 800)])
    packed = len(dic) + len(blob)
    for nm, b in (('portrait_dict', dic), ('portrait_lz', blob)):
        c.append('const u8 %s[%d] __attribute__((aligned(2))) = {\n%s\n};' % (nm, len(b), ',\n'.join(
            ','.join('0x%02X' % v for v in b[i:i + 32]) for i in range(0, len(b), 32))))
    c.append('const u16 portrait_at[%d] = { %s };' % (len(at), ', '.join(map(str, at))))
    c.append('const u16 portrait_cols[%d][%d] = { %s };' % (len(PORTRAITS), len(OWN_SLOTS), ', '.join(
        '{ %s }' % ', '.join('0x%03X' % v for v in cs) for cs in cols_out)))
    h.append('')
    h.append('')
    h.append('#define PORTRAIT_OWN %d' % len(OWN_SLOTS))
    h.append('#define PORTRAIT_SLOTS { %s }' % ', '.join(map(str, OWN_SLOTS)))
    h.append('#define NUM_PORTRAITS %d' % len(PORTRAITS))
    h.append('extern const u8 portrait_dict[], portrait_lz[];')
    h.append('extern const u16 portrait_at[%d];' % len(PORTRAITS))
    h.append('extern const u16 portrait_cols[%d][PORTRAIT_OWN];' % len(PORTRAITS))
    vprint('menu_data: %d portraits, RMS CIELAB error %.2f, %d bytes packed (%d raw)' % (len(PORTRAITS), (err / npx) ** 0.5,
                                                                                    packed, len(data)))
if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
