import json, os, re
CTRL_END, CTRL_LINE, CTRL_PAGE = 0, 1, 0x13
NAMES = {'terra': 'TERRA', 'locke': 'LOCKE', 'cyan': 'CYAN', 'shadow': 'SHADOW', 'edgar': 'EDGAR',
         'sabin': 'SABIN', 'celes': 'CELES', 'strago': 'STRAGO', 'relm': 'RELM', 'setzer': 'SETZER',
         'mog': 'MOG', 'gau': 'GAU', 'gogo': 'GOGO', 'umaro': 'UMARO'}
class Dialog:
    def __init__(self, disasm):
        self.disasm = disasm
        src = open(os.path.join(disasm, 'src/event/event_main.asm'), encoding='utf-8').read()
        self.lines, self.labels = [], {}
        for line in src.splitlines():
            line = line.split(';')[0].strip()
            if not line:
                continue
            m = re.match(r'(\w+):$', line)
            if m:
                self.labels[m.group(1)] = len(self.lines)
            else:
                self.lines.append(line)
        tbl = json.load(open(os.path.join(disasm, 'tools/char_table/dialog_en.json'), encoding='utf-8'))
        self.chars = {}
        for k, v in tbl.items():
            if int(k, 16) < 0x80:
                for s in (v if isinstance(v, list) else [v]):
                    self.chars.setdefault(s, int(k, 16))
        self.text = open(os.path.join(disasm, 'assets/text/dlg.en.txt'), encoding='utf-8').read()
    def resolve(self, label, switches=frozenset()):
        out, stack, pc, steps = [], [], self.labels.get(label), 0
        while pc is not None and steps < 200:
            steps += 1
            cmd, _, arg = self.lines[pc].partition(' ')
            arg = arg.strip()
            pc += 1
            if cmd == 'dlg':
                out.append(int(re.match(r'DLG_(\d+)', arg).group(1)))
            elif cmd == 'if_switch':
                m = re.match(r'\$([0-9A-Fa-f]+)=([01]), (\w+)$', arg)
                if not m:
                    return out, self.lines[pc - 1]
                if (int(m.group(1), 16) in switches) == (m.group(2) == '1'):
                    pc = self.labels[m.group(3)]
            elif cmd == 'jmp':
                pc = self.labels[arg]
            elif cmd == 'call':
                stack.append(pc)
                pc = self.labels[arg]
            elif cmd in ('return', 'end'):
                if not stack:
                    return out, None
                pc = stack.pop()
            else:
                return out, self.lines[pc - 1]
        return out, 'too long'
    def raw(self, n):
        m = re.search(r'#text:DLG_%d\n(.*?)\n\n' % n, self.text, re.S)
        return m.group(1).replace('\n', '')
    def treasure(self, flags, contents):
        if flags & 0x80:
            return self.encode_str(self.raw(2951).replace('{gp}', str(contents * 100)))
        if flags & 0x40:
            if not hasattr(self, 'items'):
                src = open(os.path.join(self.disasm, 'assets/text/item_name.en.txt'), encoding='utf-8').read()
                self.items = re.findall(r'#text:\w+\n(.*?)\n', src)
            name = re.sub(r'\{\w+\}', '', self.items[contents]).strip()
            import sys
            sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
            from textpack_sources import ITEM_RENAMES
            name = ITEM_RENAMES.get(name, name)
            return self.encode_str(self.raw(2949).replace('{item}', name))
        if flags & 0x20:
            return None
        return self.encode_str(self.raw(2952))
    def map_title(self, n):
        if not hasattr(self, 'titles'):
            src = open(os.path.join(self.disasm, 'assets/text/map_title.en.txt'), encoding='utf-8').read()
            self.titles = re.findall(r'#text:\w+\n(.*?)\n', src)
        t = self.titles[n]
        return None if t == '{0}' else self.encode_str(t)
    def encode(self, n):
        return self.encode_str(self.raw(n))

    def encode_str(self, s):
        out, i = [], 0
        while i < len(s):
            if s[i] == '{':
                j = s.index('}', i)
                tok, i = s[i + 1:j], j + 1
                if tok == 'n':
                    out.append(CTRL_LINE)
                elif tok == 'page':
                    out.append(CTRL_PAGE)
                elif tok == '0':
                    break
                elif tok in NAMES:
                    out += [self.chars[c] for c in NAMES[tok]]
                elif tok.startswith('tab:'):
                    out += [self.chars[' ']] * int(tok[4:])
                elif '{%s}' % tok in self.chars:
                    out.append(self.chars['{%s}' % tok])
                continue
            for L in (2, 1):
                if s[i:i + L] in self.chars:
                    out.append(self.chars[s[i:i + L]])
                    i += L
                    break
            else:
                raise KeyError('unmapped character %r in dialogue %d' % (s[i], n))
        return bytes(out + [CTRL_END])
if __name__ == '__main__':
    import sys
    sys.path.insert(0, os.path.dirname(__file__))
    from npcs import parse
    from area import demo_npcs
    from entrances import reachable
    disasm = sys.argv[1]
    d, alln = Dialog(disasm), parse(disasm)
    for m in sorted(reachable(disasm, 0x14, 99)):
        for n in demo_npcs(alln, m):
            ids, stop = d.resolve(n['event'])
            print('0x%x (%d,%d) %-12s %s %s' % (m, n['x'], n['y'], n['gfx'], ids, 'stops at: ' + stop if stop else ''))
