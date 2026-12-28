import content, settings

ROOMS = {'INN', 'WEAPON SHOP', 'ARMOR SHOP', 'ARSENAL', 'RELICS', 'ITEM SHOP', 'CAFE', 'GENERAL STORE',
         'ENGINE ROOM', 'AUCTION HOUSE', 'CHOCOBO STABLE', 'BASEMENT 1', 'BASEMENT 2', 'CLASSROOM',
         'BATTLE TACTICS', 'ADV. BATTLE TACTICS', 'ENVIRONMENTAL SCIENCE', "ELDER'S HOUSE", "DUNCAN'S HOUSE",
         "OWZER'S HOUSE", 'BASEMENT 3', 'BASEMENT 4'}

def area_names(maps, props, dlg, ents):
    own = {}
    for mid in maps:
        n = props[mid].name
        own[mid] = dlg.titles[n].replace('{0}', '').strip() if dlg.map_title(n) else None
    nbr = {mid: set() for mid in maps}
    for mid in maps:
        for e in ents.get(mid, []):
            if e['map'] in nbr and e['map'] > 2 and mid > 2:
                nbr[mid].add(e['map']); nbr[e['map']].add(mid)
    out = {}
    for mid in maps:
        if mid in content.AREA_NAMES and not (own[mid] and own[mid] not in ROOMS):
            out[mid] = content.AREA_NAMES[mid] + '{0}'
            continue
        found, seen, frontier = None, {mid}, [mid]
        if own[mid] and own[mid] not in ROOMS:
            found = mid
        while frontier and found is None:
            nxt = []
            for m in sorted(frontier):
                for q in sorted(nbr[m]):
                    if q in seen: continue
                    seen.add(q); nxt.append(q)
                    if found is None and own[q] and own[q] not in ROOMS: found = q
            frontier = nxt
        if found is None and own[mid]: found = mid
        out[mid] = None if found is None else dlg.titles[props[found].name]
    return {mid: settings.place(t) for mid, t in out.items()}
