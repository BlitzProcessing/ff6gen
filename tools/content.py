import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
_json = json.load(open(os.path.join(HERE, 'content.json'), encoding='utf-8'))
_areas = _json['areas']
DEMO = os.environ.get('FF6GEN_DEMO') == '1' or _json.get('profile') == 'demo'
DEMO_SKIP_STEPS = set(_json['demo'].get('skip_steps', [])) if DEMO else set()
if DEMO:
    _keep = tuple(_json['demo']['areas'])
    _areas = [a if a.get('name', '').startswith(_keep) else {k: v for k, v in a.items() if k in ('name', 'sfx', 'sfx_psg')}
              for a in _areas] + [{'name': 'demo', 'maps': _json['demo'].get('maps', [])}]
_hex = lambda key: sorted({int(v, 16) for a in _areas for v in a.get(key, [])})
GROUPS = _hex('groups')
SONGS = _hex('songs')
AREA_NAMES = {int(k, 16): v for k, v in json.load(open(os.path.join(HERE, 'content.json'), encoding='utf-8')).get('area_names', {}).items()}
BATTLE_MAPS = {int(k, 16): int(v, 16) for k, v in json.load(open(os.path.join(HERE, 'content.json'), encoding='utf-8')).get('battle_maps', {}).items()}
MAP_TITLES = {int(k, 16): v for k, v in json.load(open(os.path.join(HERE, 'content.json'), encoding='utf-8')).get('map_titles', {}).items()}
ITEM_PROTECT3 = {int(k, 16): int(v, 16) for k, v in json.load(open(os.path.join(HERE, 'content.json'), encoding='utf-8')).get('item_protect3', {}).items()}
PSG_SCRIPT = {int(v, 16) for v in json.load(open(os.path.join(HERE, 'content.json'), encoding='utf-8')).get('psg_script', [])}
SFX = [i for i in _hex('sfx') if i not in PSG_SCRIPT]
SFX_SCRIPT = [i for i in _hex('sfx') if i in PSG_SCRIPT]
SFX_PSG = _hex('sfx_psg')
MAGITEK = set(_hex('magitek'))
WORLD_SECTORS = sorted({tuple(v) for a in _areas for v in a.get('world_sectors', [])})
BATTLE_BGS = _hex('battle_bgs')
_end = _json['demo']['demo_end'] if DEMO else _json.get('demo_end')
DEMO_END = (int(_end['map'], 16), _end['when']) if _end else None
assert DEMO_END is None or DEMO_END[1] in ('world_exit', 'load', 'control'), DEMO_END
CHARS = sorted({(g, p) for a in _areas for g, p in a.get('chars', [])})
def maps(disasm):
    sys.path.insert(0, os.path.join(HERE, 'map'))
    from entrances import reachable
    out = set(_hex('maps'))
    for s in _hex('start'):
        out |= set(reachable(disasm, s, 99))
    return sorted(out)
