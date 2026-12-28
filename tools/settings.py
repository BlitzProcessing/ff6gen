"""settings.json: what you can change by hand, on top of the port's own values. Every converter asks here; without the
file, or with a line deleted, everything is as it was, byte for byte.

usage (from ff6gen\\; settings.ps1 runs these):
  python tools/settings.py check             the file is right (exit 1 and why, if not); prints what differs from the defaults
  python tools/settings.py names             every item, place and attack name to out/settings_names.txt
  python tools/settings.py steps OUT         the convert steps (tools/convert_steps.py) whose settings changed since they last ran
  python tools/settings.py header OUT        OUT/settings_gen.h, the engine's settings; exit 1 if OUT's data has other settings (build.ps1)
"""
import difflib, json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..')
FILE = os.path.join(ROOT, 'settings.json')
DEFAULTS = {'field_dither_strength': 16, 'field_dither_limit': 33, 'battle_dither_strength': 'auto', 'battle_dither_limit': 100,
            'autosave_steps': 100, 'showcase_first': [], 'item_names': {}, 'place_names': {}}
STEPS = {'field_dither_strength': ('game',), 'field_dither_limit': ('game',), 'battle_dither_strength': ('battle',), 'battle_dither_limit': ('battle',),
         'item_names': ('game', 'battle'), 'place_names': ('game', 'battle')}
ITEM_LEN, PLACE_LEN = 12, 23
WHOM = {'all': 0, 'one': 1, 'member': 2, 'party': 3}

class Wrong(Exception): pass

def _is_int(v): return isinstance(v, int) and not isinstance(v, bool)

def _once(pairs):
    out = {}
    for k, v in pairs:
        if k in out: raise Wrong('"%s" is there twice: keep one' % k)
        out[k] = v
    return out

def read(path=FILE):
    if not os.path.exists(path): return {}
    text = open(path, encoding='utf-8-sig').read()
    text = re.sub(r'"(?:\\.|[^"\\\n])*"|//[^\n]*', lambda m: m[0] if m[0][0] == '"' else '', text)
    text = re.sub(r'"(?:\\.|[^"\\\n])*"|,(?=\s*[}\]])', lambda m: m[0] if m[0][0] == '"' else '', text)
    try: v = json.loads(text, object_pairs_hook=_once)
    except json.JSONDecodeError as e:
        raise Wrong('line %d can\'t be read (%s). Look there and on the line above for a missing comma, quote or bracket' % (e.lineno, e.msg))
    if not isinstance(v, dict): raise Wrong('the settings must stand between { and }')
    for k in v:
        if k not in DEFAULTS:
            near = difflib.get_close_matches(k, DEFAULTS, 1)
            raise Wrong('there is no setting "%s"%s' % (k, '; did you mean "%s"?' % near[0] if near else ''))
    def number(k, lo, hi, also=()):
        if k in v and v[k] not in also and not (_is_int(v[k]) and lo <= v[k] <= hi):
            raise Wrong('"%s" is %s: it must be a whole number from %d to %d%s' % (
                k, json.dumps(v[k]), lo, hi, ''.join(', or %s' % json.dumps(a) for a in also)))
    number('field_dither_strength', 4, 20, (0,))
    number('field_dither_limit', 0, 100)
    number('battle_dither_strength', 4, 20, (0, 'auto'))
    number('battle_dither_limit', 0, 100)
    number('autosave_steps', 10, 9999)
    f = v.get('showcase_first', [])
    if not isinstance(f, list) or not all(isinstance(a, str) for a in f): raise Wrong('"showcase_first" must be a list of names in quotes: ["Fire", "Pearl"]')
    for k, n, ok, what in (('item_names', ITEM_LEN, r'[A-Za-z0-9 -]+', 'letters, digits, spaces and -'),
                           ('place_names', PLACE_LEN, r"[A-Z0-9 './]+", "capitals, digits, spaces and ' . /")):
        d = v.get(k, {})
        if not isinstance(d, dict): raise Wrong('"%s" must be pairs: {"name now": "new name"}' % k)
        for a, b in d.items():
            if not isinstance(b, str) or not b.strip() or b != b.strip(): raise Wrong('%s: "%s" needs a new name in quotes, with no spaces round it' % (k, a))
            if len(b) > n: raise Wrong('%s: "%s" has %d characters, %d at most' % (k, b, len(b), n))
            if not re.fullmatch(ok, b): raise Wrong('%s: "%s" may only have %s' % (k, b, what))
    return v

_got = None
def values():
    global _got
    if _got is None:
        try: _got = dict(DEFAULTS, **read())
        except Wrong as e: sys.exit('settings.json: %s' % e)
    return _got

def get(k): return values()[k]
def changed(k): return values()[k] != DEFAULTS[k]

def _texts(disasm, f):
    s = open(os.path.join(disasm, 'assets', 'text', f + '.en.txt'), encoding='utf-8').read()
    return [re.sub(r'\{\w+\}', '', t).strip() for t in re.findall(r'#text:\w+\n(.*?)\n', s)]

def item_names(disasm):
    import textpack_sources as T
    out = {}
    for n in _texts(disasm, 'item_name'):
        if n: out.setdefault(T.PORT_ITEM_RENAMES.get(n, n), n)
    return out

def place_names(disasm):
    import content
    return sorted({t for t in _texts(disasm, 'map_title') if t} | set(content.AREA_NAMES.values()))

def attack_names(disasm):
    from gba_magic import GBA_MAGIC
    magic, esper, attack = (_texts(disasm, f) for f in ('magic_name', 'genju_name', 'attack_name'))
    swd = _texts(disasm, 'bushido_name')
    out = {}
    def add(n, i):
        if n and i < 254 and i not in out.setdefault(n, []): out[n].append(i)
    for i in range(0x36): add(GBA_MAGIC[i], i)
    for i, n in enumerate(esper[:27]): add(n, 0x36 + i)
    for i, n in enumerate(attack[:256 - 0x51]): add(swd[i - 4] if 4 <= i < 12 else n, 0x51 + i)
    for i in range(0x36):
        if magic[i] not in out: add(magic[i], i)
    return out

def _find(name, names, what):
    fold = {n.lower(): n for n in names}
    if name.lower() in fold: return fold[name.lower()]
    near = [fold[n] for n in difflib.get_close_matches(name.lower(), fold, 3, .6)]
    raise Wrong('%s: there is no "%s"%s (.\\settings.ps1 -Names lists them all)' % (what, name, '; did you mean %s?' % ' or '.join('"%s"' % n for n in near) if near else ''))

def showcase(disasm):
    if not get('showcase_first'): return []
    names, out = attack_names(disasm), []
    for a in get('showcase_first'):
        m = re.fullmatch(r'(.*?)(?:\s+on\s+(\w+))?', a.strip())
        name, whom = m[1], m[2]
        if whom and whom.lower() not in WHOM: raise Wrong('showcase_first: "%s": a target is "on all", "on one", "on member" or "on party"' % a)
        h = re.fullmatch(r'#(\d+)', name)
        if h and int(h[1]) < 254: i = int(h[1])
        else:
            ids = names[_find(name, names, 'showcase_first')]
            if len(ids) > 1 and ids[0] >= 0x36: raise Wrong('showcase_first: more than one attack is called "%s": write its number, %s' % (name, ' or '.join('"#%d"' % i for i in ids)))
            i = ids[0]
        out.append((i, WHOM[whom.lower()] if whom else 255))
    return out

def item_renames(port):
    new = get('item_names')
    if not new: return port
    now = item_names('disasm')
    out, seen = dict(port), {}
    for a, b in new.items():
        k = _find(a, now, 'item_names')
        out[now[k]] = b
        seen[k] = b
    end = [seen.get(n, n) for n in now]
    for b in new.values():
        if end.count(b) > 1: raise Wrong('item_names: two items would be called "%s"' % b)
    return out

def place(name):
    if not name: return name
    d = {a.upper(): b for a, b in get('place_names').items()}
    n = name.replace('{0}', '').strip()
    return d[n] + '{0}' if n in d else name

def require():
    try: values(); check_names()
    except Wrong as e: sys.exit('settings.json: %s' % e)

def check_names(disasm='disasm'):
    if changed('item_names'): item_renames({})
    for a in get('place_names'): _find(a, place_names(disasm), 'place_names')
    showcase(disasm)

def of_step(step): return {k: get(k) for k, s in STEPS.items() if step in s}
def _used(out):
    p = os.path.join(out, 'settings_used.json')
    return json.load(open(p, encoding='utf-8')) if os.path.exists(p) else {}
def mark(out, step):
    if not any(step in s for s in STEPS.values()): return
    if not os.path.exists(os.path.join(out, 'settings_used.json')) and not any(changed(k) for k in of_step(step)): return
    u = _used(out)
    u[step] = of_step(step)
    json.dump(u, open(os.path.join(out, 'settings_used.json'), 'w', encoding='utf-8'), indent=1)
def stale(out):
    u, r = _used(out), []
    for step in ('game', 'battle'):
        was = dict({k: DEFAULTS[k] for k in of_step(step)}, **u.get(step, {}))
        d = [k for k, v in of_step(step).items() if was[k] != v]
        if d: r.append((step, d))
    return r

def header(out):
    L = ['']
    if changed('autosave_steps'): L.append('#define AUTOSAVE_STEPS %d' % get('autosave_steps'))
    first = showcase('disasm') if changed('showcase_first') else []
    if first:
        from csrc import read as c_source
        src = c_source('battle.c', out)
        usual = [(int(a), int(b)) for a, b in re.findall(r'\{ (\d+), (\d+) \}', re.search(r'show_list\[\]\[2\] DBG_CONST = \{ (\{.*?);', src)[1])]
        assert len(usual) > 20, 'show_list not found in battle.c'
        ids = [i for i, _ in first]
        first = [(i, dict(usual).get(i, 255) if t == 255 else t) for i, t in first]
        L.append('#define SHOW_LIST ' + ', '.join('{ %d, %d }' % p for p in first + [p for p in usual if p[0] not in ids]))
    text = '\n'.join(L) + '\n'
    p = os.path.join(out, 'settings_gen.h')
    if not os.path.exists(p) or open(p, encoding='utf-8').read() != text: open(p, 'w', encoding='utf-8', newline='\n').write(text)

def main():
    a = sys.argv[1:]
    if not a or a[0] not in ('check', 'names', 'steps', 'header') or (a[0] in ('steps', 'header') and len(a) != 2): sys.exit(__doc__)
    try:
        if a[0] == 'names':
            items, att = item_names('disasm'), attack_names('disasm')
            p = os.path.join('out', 'settings_names.txt')
            os.makedirs('out', exist_ok=True)
            with open(p, 'w', encoding='utf-8') as f:
                f.write('Names for settings.json\n\nITEMS (item_names)\n%s\n\nPLACES (place_names)\n%s\n\nATTACKS (showcase_first; #n where two share a name)\n%s\n' % (
                    '\n'.join('  ' + n for n in sorted(items)), '\n'.join('  ' + n for n in place_names('disasm')),
                    '\n'.join('  %s%s' % (n, '' if len(i) == 1 else '   ' + ' '.join('#%d' % k for k in i)) for n, i in sorted(att.items()))))
            print('names written: %s (%d items, %d places, %d attacks)' % (p, len(items), len(place_names('disasm')), len(att)))
            return
        values(); check_names()
        if a[0] == 'check':
            d = [k for k in DEFAULTS if changed(k)]
            print('settings.json is fine: ' + ('all defaults' if not d else ', '.join('%s %s' % (k, json.dumps(get(k), ensure_ascii=False)) for k in d)))
        elif a[0] == 'steps': print(','.join(s for s, _ in stale(a[1])))
        else:
            s = stale(a[1])
            if s: raise Wrong('%s changed since the game\'s data was converted: run .\\settings.ps1, it converts what is needed and builds' % ', '.join(sorted({k for _, d in s for k in d})))
            header(a[1])
            d = [k for k in DEFAULTS if changed(k)]
            if d: print('settings.json: this build has your %s' % ', '.join(d))
    except Wrong as e: sys.exit('settings.json: %s' % e)

if __name__ == '__main__':
    sys.path[:0] = [HERE]
    main()
