import glob, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
TOP = 0xFFFF8000
WORK = os.path.join('out', 'short')
SYM = r'[A-Za-z_][A-Za-z0-9_.$]*'
OPERAND = re.compile(r'(?<=[ \t,])(#?)\(?(' + SYM + r')((?:[+-](?:0x[0-9A-Fa-f]+|\d+))*)\)?(\.l)?(?=\s*(?:,|$|;|/\*))')
WORD_IMM = {'move.l': 'move.w', 'movea.l': 'move.w', 'add.l': 'add.w', 'adda.l': 'add.w', 'sub.l': 'sub.w', 'suba.l': 'sub.w',
            'cmp.l': 'cmp.w', 'cmpa.l': 'cmp.w'}
NO_SHORT = re.compile(r'^(?:b[a-z]{2}(?:\.[a-z])?|j[a-z]{2}|jb[a-z]+|db[a-z]+)$')

def run(cmd, **kw):
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, **kw)
    if r.returncode: sys.exit(r.stdout[-4000:] + '\nshort_ram: failed: ' + ' '.join(cmd)[:300])
    return r.stdout
def nm(gdk, f):
    d, u = {}, set()
    for l in run([gdk + '/bin/nm.exe', f]).split('\n'):
        p = l.split()
        if len(p) == 2: u.add(p[1])
        elif len(p) == 3 and (p[2] not in d or p[1].isupper() or (d[p[2]][1] not in 'BDCV' and p[1] in 'bd')):
            d[p[2]] = (int(p[0], 16), p[1])
    return d, u
def number(s):
    return sum(int(x.replace('+', ''), 0) if x[0] != '-' else -int(x[1:], 0) for x in re.findall(r'[+-][0-9a-fA-Fx]+', s))

def shorten(text, high, used):
    out, n = [], 0
    lines, a = text.split('\n'), 0
    keep = set()
    for k, line in enumerate(lines):
        if line == '#APP': a = k
        elif line == '#NO_APP' and any(re.match(r'\s*rte\b', x) for x in lines[a:k]): keep.update(range(a, k))
    for k, line in enumerate(lines):
        if k in keep:
            out.append(line)
            continue
        m = re.match(r'^((?:[^\s:"]+:)?\s+)([a-z][a-z0-9.]*)(\s+)(.*)$', line)
        if not m or NO_SHORT.match(m[2]) or '"' in line:
            out.append(line)
            continue
        op, args = m[2], m[4]
        to_an = re.search(r',\s*%?a[0-7]\s*(?:/\*.*)?$', args) is not None
        def sub(o):
            nonlocal op, n
            imm, sym, off, _ = o.groups()
            if not high(sym, number(off)): return o[0]
            if imm:
                if not to_an or op not in WORD_IMM or o.start() != 1: return o[0]
                op = WORD_IMM[op]
                r = '#' + sym + off
            else: r = '(' + sym + off + ').w'
            used.add((sym, number(off)))
            n += 1
            return r
        args = OPERAND.sub(sub, ' ' + args)[1:]
        out.append(m[1] + op + m[3] + args)
    return '\n'.join(out), n
def main(gdk):
    gdk = gdk.replace('\\', '/').rstrip('/')
    gcc, as_ = gdk + '/bin/gcc.exe', gdk + '/bin/as.exe'
    os.makedirs(WORK, exist_ok=True)
    for f in glob.glob(os.path.join(WORK, '*')): os.remove(f)
    first, _ = nm(gdk, 'out/rom.out')
    objs = open('out/short_objs.txt').read().split()
    parts = [l.strip().replace('\\', '/') for l in open('out/rom.out.ltrans.out') if l.strip().endswith('.o')]
    parts = [p[:-2] + '.ltrans' for p in parts]
    hand = [o for o in objs if os.path.exists(o[len('out/'):-2] + '.s') and not os.path.exists(o[len('out/'):-2] + '.c')]
    kept = [o for o in objs if o in ('out/src/music_bank.o', 'out/src/sfx_spc.o') or o.startswith('out/res/')]
    checks = {}

    def one(job):
        kind, src = job
        obj = src + '.o' if kind == 'c' else src
        base = os.path.basename(src) if kind == 'c' else os.path.basename(src)[:-2] + '.hand'
        own, undef = nm(gdk, obj)
        def high(s, off):
            if s in own:
                if own[s][1] not in 'bBdDCV': return False
                a = first.get(s, (0, ''))[0]
            elif s in undef: a = first.get(s, (0, ''))[0]
            else: return False
            return a >= TOP and a + off >= TOP and a + off <= 0xFFFFFFFF
        if kind == 'c': text = open(src + '.s', encoding='latin-1').read()
        else:
            s = obj[len('out/'):-2] + '.s'
            text = run([gcc, '-E', '-P', '-x', 'assembler-with-cpp', '-DSGDK_GCC', '-m68000', '-Iout/sgdk_lib/inc', '-I.', '-Iinc', '-Isrc',
                        '-Ires', '-I' + gdk + '/inc', '-B' + gdk + '/bin', s] + os.environ.get('SHORT_FLAGS', '').split())
        if kind == 's' and re.search(r'^\s*rte\b', text, re.M): return kind, src, 0
        used = set()
        text, n = shorten(text, high, used)
        s2, o2 = os.path.join(WORK, base + '.s'), os.path.join(WORK, base + '.o').replace('\\', '/')
        open(s2, 'w', encoding='latin-1', newline='\n').write(text)
        run([as_, '-mcpu=68000'] + ([] if kind == 'c' else ['--register-prefix-optional', '--bitwise-or']) + ['-I.', '-Isrc', '-o', o2, s2])
        checks[o2] = used
        return kind, o2, n
    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        res = list(ex.map(one, [('c', p) for p in parts] + [('s', o) for o in hand]))
    n = sum(r[2] for r in res)
    out = 'out/short/rom.out'
    text = run([gdk + '/bin/ld.exe', '-n', '-T', os.environ.get('LDSCRIPT', 'md.ld'), 'out/sega.o'] + [r[1] for r in res] + kept +
               ['out/libmd_ff6.a', gdk + '/lib/libgcc.a', '-o', out, '--gc-sections', '--no-check-sections',
                '--enable-non-contiguous-regions', '-Map=out/short/rom.map'])
    if text.strip(): print(text.strip()[-2000:])
    final, _ = nm(gdk, out)
    names = {}
    for l in run([gdk + '/bin/nm.exe', out]).split('\n'):
        p = l.split()
        if len(p) == 3 and p[1] in 'bBdDCV': names.setdefault(p[2], []).append(int(p[0], 16))
    bad = sorted({'%s%+d at %s' % (s, off, ' '.join('%X' % a for a in names.get(s, []))) for u in checks.values() for s, off in u
                  if not names.get(s) or any(not TOP <= a + off <= 0xFFFFFFFF for a in names[s])})
    if bad: sys.exit('short_ram: short references outside $FFFF8000-$FFFFFFFF:\n  ' + '\n  '.join(bad[:20]))
    again = sorted(set(re.findall(r'^ \.text\.\S+\n? +0x[0-9a-f]+ +0x[1-9a-f][0-9a-f]* out/libmd_ff6\.a\((\w+)\.o\)', open('out/short/rom.map').read(), re.M)))
    lib_c = [m for m in again if os.path.exists('out/sgdk_lib/src/%s.c' % m)]
    if lib_c: sys.exit('short_ram: library C objects linked twice: ' + ' '.join(lib_c))
    end = [d['_code_end'][0] for d in (first, final)]
    os.replace(out, 'out/rom.out')
    open('out/symbol.txt', 'w', newline='\n').write(run([gdk + '/bin/nm.exe', '-n', 'out/rom.out']))
    run([gdk + '/bin/objcopy.exe', '-O', 'binary', 'out/rom.out', 'out/rom.bin'])
    print('short_ram: %d references to upper RAM made short; code ends at %06X, was %06X (%d bytes)' % (n, end[1], end[0], end[0] - end[1]))
if __name__ == '__main__': main(sys.argv[1])
