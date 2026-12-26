import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import json, os, re, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from textpack import Codec, expand_ff6, ARGS, SHORT, LONG
from textpack_sources import extra_corpus
EVENT, DLG, DTE = (0xCA0000, 0x30000), (0xCD0000, 0x20000), (0xC0DFA0, 0x100)
NPC_PTRS, NPC_PROP = 0xC41A10, 0xC41D52
DLG_PTRS, DLG_COUNT = 0xCCE602, 3084
HERE = os.path.dirname(os.path.abspath(__file__))
DISASM = os.path.join(HERE, '..', '..', 'disasm')
class Rom:
    def __init__(self, path):
        self.b = open(path, 'rb').read()
        self.hdr = len(self.b) % 0x8000
    def read(self, addr, n):
        o = addr - 0xC00000 + self.hdr
        return self.b[o:o + n]
    def word(self, addr):
        return int.from_bytes(self.read(addr, 2), 'little')

def npc_events(rom, mid):
    start, end = rom.word(NPC_PTRS + mid * 2), rom.word(NPC_PTRS + mid * 2 + 2)
    return [(lambda b: b[0] | b[1] << 8 | (b[2] & 3) << 16)(rom.read(NPC_PTRS + o, 9)) for o in range(start, end, 9)]

def sicon_names():
    src = open(os.path.join(HERE, '..', 'gfx', 'status_icons.py'), encoding='utf-8').read()
    return re.findall(r"^\s*\('(\w+)', \d, 0x", src, re.M)
def genesis_dialogue(rom, event, dlg):

    sys.path.insert(0, os.path.join(DISASM, 'tools', 'romtools'))
    import romtools
    codec = romtools.TextCodec()
    for t in ('dialog_en', 'dialog_escape', 'dte'):
        codec.load_char_table(os.path.join(DISASM, 'tools', 'char_table', t + '.json'))
    rules = {int(k): v for k, v in json.load(open(os.path.join(HERE, 'dlg_pad.json'), encoding='utf-8')).items()
             if not k.startswith('_')}
    p0, inc = DLG_PTRS - EVENT[0], rom.word(DLG_PTRS - 2)
    ptr = lambda n: event[p0 + 2 * n] | event[p0 + 2 * n + 1] << 8
    banks, longer = [bytearray(dlg[:0x10000]), bytearray(dlg[0x10000:])], {}
    for n in sorted(rules, reverse=True):
        bank, hi = (0, inc) if n < inc else (1, DLG_COUNT)
        start, end = ptr(n), ptr(n + 1)
        text = codec.decode(bytes(banks[bank][start:end]))
        for phrase, action in rules[n]:
            assert phrase in text, 'dialogue %d: no "%s"' % (n, phrase)
            if isinstance(action, str):
                action = re.sub(r'\{sicon:(\w+)\}', lambda m: '\x01%d\x01' % (0x20 + sicon_names().index(m.group(1))), action)
            text = text.replace(phrase, '' if action is None else action if isinstance(action, str)
                                else '\x01%d\x01' % action)
        enc = b''
        for i, part in enumerate(text.split('\x01')):
            enc += bytes([0x1F, int(part)]) if i & 1 else bytes(codec.encode(part)) if part else b''
        assert enc[-1] == 0, 'dialogue %d does not encode' % n
        assert n + 1 < hi, 'dialogue %d: last of its bank' % n
        if len(enc) > end - start: longer[n] = enc; continue
        banks[bank][start:end] = enc.ljust(end - start, b'\xff')
    return banks[0] + banks[1], len(rules), longer
def field_strings(rom):
    data = {name: bytearray(rom.read(addr, n)) for name, (addr, n) in (('event', EVENT), ('dlg', DLG), ('dte', DTE))}
    data['dlg'], n_new, longer = genesis_dialogue(rom, data['event'], data['dlg'])
    p0, inc = DLG_PTRS - EVENT[0], rom.word(DLG_PTRS - 2)
    strings = []
    for n in range(DLG_COUNT):
        ptr = int.from_bytes(data['event'][p0 + n * 2:p0 + n * 2 + 2], 'little') + (0x10000 if n >= inc else 0)
        start = ptr
        while True:
            b = data['dlg'][ptr]
            ptr += 1 + ARGS.get(b, 0)
            if b == 0:
                break
        strings.append(longer.get(n) or bytes(data['dlg'][start:ptr]))

    rewritten = {int(k) for k in json.load(open(os.path.join(HERE, 'dlg_pad.json'), encoding='utf-8'))
                 if not k.startswith('_')}
    snes = rom.read(DLG[0], DLG[1])
    for n in range(DLG_COUNT):
        if n in rewritten:
            continue
        p = start = rom.word(DLG_PTRS + 2 * n) + (0x10000 if n >= inc else 0)
        while True:
            b = snes[p]
            p += 1 + ARGS.get(b, 0)
            if b == 0:
                break
        assert strings[n] == bytes(snes[start:p]), 'dialogue %d differs from FF6' % n
    return data, strings, n_new
SCRIPT_EDITS = (
    ('Locke leads', '3f0101 3f0e00 3f0f00 3f0000 3f0201', '3f0e00 3f0f00 3f0000 3f0101 3f0201'),
    ('the moogle walks on', '45 3d10 1085d51007c2ff 4110 45 965c 1084c39fceff', '3d10 1085d51107c2ff 4110 45 965c 1085c39f83ceff'),
    ('the moogle walks on, no speed', '45 3d10 1084d51007ff 4110 45 965c 1084c39fceff', '3d10 1084d51107ff 4110 45 965c 1085c39f83ceff'),
)
def script_edits(event):
    for what, old, new in SCRIPT_EDITS:
        old, new = bytes.fromhex(old), bytes.fromhex(new)
        n = event.count(old)
        assert len(old) == len(new) and n, 'script edit "%s": not found' % what
        event[:] = event.replace(old, new)
        vprint('script edit, %s: %d place(s)' % (what, n))
def main(rom_path, out):
    rom = Rom(rom_path)
    data, strings, n_new = field_strings(rom)
    script_edits(data['event'])
    expanded = [expand_ff6(s, data['dte']) for s in strings]
    corpus = [(s, True) for s in expanded]
    corpus += [(s, False) for group in extra_corpus(DISASM).values() for s in group]
    codec = Codec.train(corpus)
    assert len(codec.pairs) == SHORT + LONG
    codec.save(out)
    packed, inc = bytearray(), DLG_COUNT
    p0 = DLG_PTRS - EVENT[0]
    for n, text in enumerate(expanded):
        enc = codec.encode(text, True)
        assert codec.decode(enc, True) == text, 'field round-trip %d' % n
        if inc == DLG_COUNT and len(packed) + len(enc) > 0x10000:
            packed.extend(b'\x00' * (0x10000 - len(packed)))
            inc = n
        ptr = len(packed) - (0x10000 if n >= inc else 0)
        if ptr + len(enc) > 65536:
            raise ValueError('packed dialogue exceeds two banks')
        data['event'][p0 + n * 2:p0 + n * 2 + 2] = ptr.to_bytes(2, 'little')
        packed.extend(enc)
    data['event'][p0 - 2:p0] = inc.to_bytes(2, 'little')
    data['dlg'] = packed
    for name in ('event', 'dlg'):
        open(os.path.join(out, 'ff6_%s.bin' % name), 'wb').write(data[name])
    open(os.path.join(out, 'ff6_event.s'), 'w').write(
        '\n'
        '    .section .rodata\n    .align 2\n'
        '    .globl ff6_event\nff6_event:\n    .incbin "src/ff6_event.bin"\n'
        '    .globl ff6_dlg\nff6_dlg:\n    .incbin "src/ff6_dlg.bin"\n'
        '    .align 2\n    .globl ff6_pairs\nff6_pairs:\n    .incbin "src/ff6_pairs.bin"\n')
    open(os.path.join(out, 'ff6_event.h'), 'w').write(
        '#pragma once\n#include <genesis.h>\n'
        '\n'
        'extern const u8 ff6_event[], ff6_dlg[];\n'
        '#define FF6_DLG_BANK_INC 0x%X\n'
        '#define FF6_DLG_PTRS 0x%X\n' % (
            DLG_PTRS - 2 - EVENT[0], DLG_PTRS - EVENT[0]))
    vprint('events: %d script bytes, %d packed dialogue bytes + %d shared table bytes; bank index %d; '
          '%d dialogues reworded for Genesis buttons' % (EVENT[1], len(packed), len(codec.pairs) * 4, inc, n_new))
if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
