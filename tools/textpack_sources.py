import json
import re
from pathlib import Path

RENAMES = {'SwdTech': 'Bushido', 'Fight': 'Attack', 'Learn.Rate': 'Learn Rate'}

BATTLE_PHRASES = {'TunnelArmr!!': 'Tunnel Armor!!'}

ITEM_RENAMES = {'Blizzard': 'Icebrand', 'Flame Sabre': 'Flametongue', 'Cherub Down': 'Angel Wings', 'RunningShoes': 'HermesSandls',
                'Tonic': 'Potion', 'Potion': 'Hi-Potion', 'Tincture': 'Ether', 'Ether': 'Hi-Ether', 'Fenix Down': 'Phoenix Down'}
import settings
PORT_ITEM_RENAMES = ITEM_RENAMES
ITEM_RENAMES = settings.item_renames(PORT_ITEM_RENAMES)

BONUS_NAMES = {'Strengh+': 'Strength + ', 'Stamina+': 'Stamina + ', 'MagPwr+': 'MagicPwr + '}
BONUS_NAME_SIZE = 12

def gba_quoted(s):
    from gba_magic import GBA_MAGIC, snes_magic_names
    m = {a: b for a, b in zip(snes_magic_names(), GBA_MAGIC) if a != b}
    s = s.replace('Pearl-elemental', 'Holy-elemental')
    return re.sub(r"``([^']*)''", lambda q: "``%s''" % m.get(q.group(1), q.group(1)), s)

def renamed(s):
    for a, b in RENAMES.items():
        s = s.replace(a, b)
    return s

def battle_chars(disasm):
    table = json.loads(Path(disasm, 'tools/char_table/dialog_en.json').read_text(encoding='utf-8'))
    chars = {}
    for k, v in table.items():
        if int(k, 16) < 128:
            for s in v if isinstance(v, list) else [v]:
                chars.setdefault(s, int(k, 16))
    return chars

def battle_encoder(disasm):
    esc = json.loads(Path(disasm, 'tools/char_table/battle_escape.json').read_text(encoding='utf-8'))
    names = {v[1:-1]: 2 + (int(k, 16) & 0xff) for k, v in esc.items() if 0x0200 <= int(k, 16) < 0x020e and len(k) == 6}
    chars = battle_chars(disasm)

    def encode(body):
        for a, b in BATTLE_PHRASES.items():
            body = body.replace(a, b)
        codes, i = [], 0
        while i < len(body):
            if body[i] == '{':
                j = body.index('}', i)
                k = body[i + 1:j]
                if k in names:
                    codes.append(names[k])
                else:
                    codes.append({'n': 1, 'key': 0x12, 'wait': 0x12}[k])
                i = j + 1
            elif body[i] == '\n':
                i += 1
            else:
                n = 2 if body[i:i + 2] in chars else 1
                codes.append(chars[body[i:i + n]]); i += n
        return codes
    return encode

def attack_encoder(disasm):
    chars = battle_chars(disasm)
    esc = {'n': 1, 'key': 7, 'var0': 0x10, 'var1': 0x11, 'var_item': 0x0e,
           'var_attack': 0x0f, 'var_char': 0x02, 'times': chars.get('{times}', 0x77)}
    def encode(body):
        codes, i = [], 0
        while i < len(body):
            if body[i] == '{':
                j = body.index('}', i)
                codes.append(esc[body[i + 1:j]]); i = j + 1
            elif body[i] == '\n':
                i += 1
            else:
                n = 2 if body[i:i + 2] in chars else 1
                codes.append(chars[body[i:i + n]]); i += n
        return codes
    return encode

def battle_entries(disasm, name):
    text = Path(disasm, 'assets/text/%s.en.txt' % name).read_text(encoding='utf-8')
    return [e.split('\n', 1)[1].split('{0}')[0] for e in text.split('#text')[1:]]

def menu_payloads(disasm):
    from menu.menu_data import char_table, split_args, strings_of, encode, LAYERS
    rev = char_table(str(disasm))
    texts, strs, skipped = {}, {}, 0
    for line in renamed(Path(disasm, 'src/menu/menu_text.en.inc').read_text(encoding='utf-8')).splitlines():
        m = re.match(r'\.define\s+(\w+)\s+(.*)$', line.strip())
        if not m:
            continue
        name, val = m.groups()
        args = split_args(val)
        try:
            if len(args) == 3 and args[0] in LAYERS:
                x, y = (int(v) for v in args[1].strip('{}').split(','))
                texts[name] = [LAYERS[args[0]], x, y] + encode(strings_of(args[2]), rev)
            elif '"' in val:
                strs[name] = encode(strings_of(val), rev)
        except ValueError:
            skipped += 1
    for table in (texts, strs):
        for k, v in table.items():
            if not v or v[-1] != 0:
                v.append(0)
    rev_n = dict(rev); rev_n['{n}'] = 1
    table = json.loads(Path(disasm, 'tools/char_table/big_symbols_en.json').read_text(encoding='utf-8'))
    for k, v in table.items():
        for t in v if isinstance(v, list) else [v]:
            rev_n.setdefault(t, int(k, 16))
    descs = {}
    for name in ('item_desc', 'rare_item_desc', 'magic_desc', 'blitz_desc',
                 'genju_attack_desc', 'genju_bonus_desc', 'lore_desc'):
        names = []
        for line in Path(disasm, 'assets/text/%s.en.txt' % name).read_text(encoding='utf-8').splitlines():
            if line.startswith('#text:'):
                names.append('')
            elif not line.startswith('#') and names:
                names[-1] += line
        descs[name] = []
        names = [t.replace('memebers', 'members').replace('bouns', 'bonus') for t in names]
        if name == 'item_desc':
            names = [gba_quoted(t) for t in names]
        if name == 'item_desc':
            own = json.loads(Path(__file__).with_name('content.json').read_text(encoding='utf-8')).get('item_desc', {})
            for k, v in own.items():
                names[int(k, 16)] = v + '{0}'
        for t in names:
            v = encode(t, rev_n) if t else [0]
            descs[name].append(bytes(v if v and v[-1] == 0 else v + [0]))
        if name == 'blitz_desc':
            descs[name] = descs[name][:8]
        if name == 'genju_attack_desc':
            descs[name] = descs[name][:27]
        if name == 'genju_bonus_desc':
            descs[name] = descs[name][:17]
    own = json.loads(Path(__file__).with_name('content.json').read_text(encoding='utf-8')).get('rage_desc', {})
    rd = {int(k, 16): v for k, v in own.items()}
    descs['rage_desc'] = [bytes(encode(rd[m], rev_n) + [0]) if m in rd else b'\0' for m in range(max(rd) + 1 if rd else 0)]
    return texts, strs, descs, skipped

def menu_names(disasm):
    from menu.menu_data import char_table, encode
    rev = char_table(str(disasm))
    result = {}
    for name in ('battle_cmd_name', 'genju_name', 'genju_bonus_name', 'item_symbol_name', 'rare_item_name', 'magic_name'):
        size, names = 0, []
        for line in renamed(Path(disasm, 'assets/text/%s.en.txt' % name).read_text(encoding='utf-8')).splitlines():
            if line.startswith('#item_size:'):
                size = int(line[11:])
            elif line.startswith('#text:'):
                names.append('')
            elif not line.startswith('#') and names and line:
                names[-1] += line
        if name == 'magic_name':
            import re as _re
            from gba_magic import GBA_MAGIC, MAGIC_NAME_LEN
            names = [_re.match(r'(\{[^}]*\})?', t).group(0) + g for t, g in zip(names, GBA_MAGIC)]
            size = 1 + MAGIC_NAME_LEN
        if name == 'genju_bonus_name':
            size = BONUS_NAME_SIZE
            for a, b in BONUS_NAMES.items():
                names = [t.replace(a, b).rstrip() for t in names]
        rows = []
        for t in names:
            v = encode(t, rev)[:size] if t else []
            rows.append(bytes(v + [0x7f] * (size - len(v))))
        result[name] = (size, rows)
    return result

def extra_corpus(disasm):
    encode = battle_encoder(disasm)
    groups = {}
    for name in ('battle_dlg', 'monster_dlg', 'attack_msg'):
        enc = attack_encoder(disasm) if name == 'attack_msg' else encode
        groups[name] = []
        for body in battle_entries(disasm, name):
            try:
                codes = enc(body)
            except (KeyError, ValueError):
                if name == 'monster_dlg':
                    raise
                codes = []
            groups[name].append(bytes(codes + [0]))
    texts, strs, descs, _ = menu_payloads(disasm)
    groups['menu_text'] = [bytes(v[3:]) for v in texts.values()] + [bytes(v) for v in strs.values()]
    groups.update(descs)
    groups['menu_names'] = [v + b'\0' for _, rows in menu_names(disasm).values() for v in rows]
    return groups
