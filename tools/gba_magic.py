GBA_MAGIC = [
    'Fire', 'Blizzard', 'Thunder', 'Poison', 'Drain', 'Fira', 'Blizzara', 'Thundara',
    'Bio', 'Firaga', 'Blizzaga', 'Thundaga', 'Break', 'Death', 'Holy', 'Flare',
    'Gravity', 'Graviga', 'Banish', 'Meteor', 'Ultima', 'Quake', 'Tornado', 'Meltdown',
    'Libra', 'Slow', 'Rasp', 'Silence', 'Protect', 'Sleep', 'Confuse', 'Haste',
    'Stop', 'Berserk', 'Float', 'Imp', 'Reflect', 'Shell', 'Vanish', 'Hastega',
    'Slowga', 'Osmose', 'Teleport', 'Quick', 'Dispel', 'Cure', 'Cura', 'Curaga',
    'Raise', 'Arise', 'Poisona', 'Esuna', 'Regen', 'Reraise',
]
assert len(GBA_MAGIC) == 0x36
MAGIC_NAME_LEN = 8
def snes_magic_names():
    import os, re
    p = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'disasm', 'assets', 'text', 'magic_name.en.txt')
    names = []
    for line in open(p, encoding='utf-8').read().splitlines():
        if line.startswith('#text:'):
            names.append('')
        elif not line.startswith('#') and names and line:
            names[-1] += line
    return [re.sub(r'^\{[^}]*\}', '', t).strip() for t in names[:0x36]]
