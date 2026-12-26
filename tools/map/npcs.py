import os, re
DIRS = {'UP': 0, 'RIGHT': 1, 'DOWN': 2, 'LEFT': 3}
def _enum(path, name):
    src = open(path).read().split('.enum ' + name)[1].split('.endenum')[0]
    vals, n = {}, 0
    for line in src.splitlines():
        line = line.split(';')[0].strip()
        if not line:
            continue
        m = re.match(r'(\w+)\s*(?:=\s*(\S+))?$', line)
        k, v = m.groups()
        if v is not None:
            n = vals[v] if v in vals else int(v.replace('$', '0x'), 0)
        vals[k] = n
        n += 1
    return vals
def init_pals(disasm, pal_enum):
    ptrs = {int(m, 16): l for l, m in re.findall(r'map_init_ptr (\w+)\s*; \$([0-9a-f]{4})',
                                                  open(os.path.join(disasm, 'src/event/map_init_event.asm')).read())}
    ev = open(os.path.join(disasm, 'src/event/event_main.asm')).read().splitlines()
    starts = {l[:-1]: i for i, l in enumerate(ev) if re.match(r'^\w+:$', l)}
    out = {}
    for mid, label in ptrs.items():
        if label not in starts:
            continue
        for line in ev[starts[label] + 1:]:
            line = line.split(';')[0].strip()
            m = re.match(r'load_pal (\d+), (\w+)$', line)
            if m and int(m.group(1)) >= 8:
                out.setdefault(mid, {})[int(m.group(1)) - 8] = pal_enum[m.group(2)]
            elif m or not line or re.match(r'^\w+:$', line):
                continue
            else:
                break
    return out
def parse(disasm):
    src = open(os.path.join(disasm, 'src/event/npc_prop.asm')).read()
    body = src.split('NPCProp:')[1]
    pal_enum = _enum(os.path.join(disasm, 'src/gfx/map_sprite_pal.inc'), 'MAP_SPRITE_PAL')
    gfx_enum = _enum(os.path.join(disasm, 'src/gfx/map_sprite_gfx.inc'), 'MAP_SPRITE_GFX')
    out, cur, npc = {}, None, None
    for line in body.splitlines():
        line = line.split(';')[0].strip()
        m = re.match(r'array_label NPC_PROP, (\d+)', line)
        if m:
            cur = int(m.group(1))
            out[cur] = []
            continue
        m = re.match(r'(special_)?npc_prop \{(\d+), (\d+)\}(?:, \$([0-9a-f]+))?', line)
        if m:
            npc = dict(index=len(out[cur]), x=int(m.group(2)), y=int(m.group(3)),
                       switch=int(m.group(4), 16) - 0x300 if m.group(4) else 0,
                       special=bool(m.group(1)), event=None, dir=DIRS['DOWN'], speed='NORMAL', gfx=None, pal=None,
                       movement='NONE', sprite_priority='NORMAL', layer_priority='DEFAULT', react=True,
                       anim_type='ONE_FRAME', anim_frame='DEFAULT', bg2=False, big=False, hflip=False, slave=False,
                       vehicle='NONE')
            continue
        if npc is None:
            continue
        cmd, _, arg = line.partition(' ')
        arg = arg.strip()
        if cmd == 'end_npc':
            out[cur].append(npc)
            npc = None
        elif cmd == 'npc_event':
            npc['event'] = arg
        elif cmd == 'npc_dir':
            npc['dir'] = DIRS[arg]
        elif cmd == 'npc_speed':
            npc['speed'] = arg
        elif cmd == 'npc_gfx':
            g, _, p = arg.partition(',')
            g, p = g.strip(), p.strip() or g.strip()
            npc['gfx'], npc['gfx_id'], npc['pal'] = g.lower(), gfx_enum[g], pal_enum[p]
        elif cmd == 'npc_vehicle':
            npc['vehicle'] = arg.split(',')[0].strip()
        elif cmd == 'npc_movement':
            npc['movement'] = arg
        elif cmd == 'npc_layer_priority':
            npc['layer_priority'] = arg
        elif cmd == 'npc_sprite_priority':
            npc['sprite_priority'] = arg
        elif cmd == 'npc_bg2_scroll':
            npc['bg2'] = True
        elif cmd == 'npc_no_react':
            npc['react'] = False
        elif cmd == 'npc_anim':
            a = [s.strip() for s in arg.split(',')]
            npc['anim_type'], npc['anim_frame'] = a[0], a[1]
        elif cmd == 'npc_32x32':
            npc['big'] = True
        elif cmd == 'npc_h_flip':
            npc['hflip'] = True
        elif cmd == 'npc_master':
            npc['slave'] = True
    for mid, pals in init_pals(disasm, pal_enum).items():
        for n in out.get(mid, []):
            n['pal'] = pals.get(n['pal'], n['pal'])
    return out
def init_switches(disasm):
    src = open(os.path.join(disasm, 'src/field/init_npc_switch.asm')).read()
    return {int(v) for v in re.findall(r'bitlist_set (\d+)', src)}
def visible(npc, switches):
    return npc['switch'] in switches
if __name__ == '__main__':
    import sys
    disasm = sys.argv[1]
    sw = init_switches(disasm)
    allnpcs = parse(disasm)
    for m in [int(a, 0) for a in sys.argv[2:]]:
        for n in allnpcs.get(m, []):
            print('0x%03x %s (%2d,%2d) sw %3d %-16s pal %d dir %d %-6s %s%s%s' % (
                m, 'vis' if visible(n, sw) else '   ', n['x'], n['y'], n['switch'], n['gfx'], n['pal'], n['dir'],
                n['movement'], n['layer_priority'], ' anim ' + n['anim_frame'] if n['anim_frame'] != 'DEFAULT' else '',
                ' special' if n['special'] else ''))
