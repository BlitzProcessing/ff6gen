import json, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
MAP = os.path.join(HERE, 'mdplus_map.json')
SCAN = os.path.join(ROOT, 'out', 'mdplus', 'scan.json')
SECTOR = 588
def port_ids():
    s = open(os.path.join(ROOT, 'gamerom', 'src', 'songs.c')).read()
    return sorted(int(x, 16) for x in re.findall(r'\[0x([0-9A-F]{2})\] = \d+', s.split('song_pcm_slot')[0]))
def plan(e):

    n = e['samples']
    if e['mode'] == 'loop':
        ls, le = e['loop']
        pad = (-ls) % SECTOR
        body = le - ls
        out = -(-body // SECTOR) * SECTOR
        return pad, body, out, (pad + ls + out) // SECTOR
    return 0, 0, 0, -(-n // SECTOR)
def main():
    doc = json.load(open(MAP))
    if '--fill' in sys.argv:
        scan = json.load(open(SCAN))['tracks']
        for e in doc['songs']:
            if not e['asset']: continue
            s = scan[e['asset']]['streams'][0]
            e['samples'] = s['samples']
            e['loop'] = s['loop'] if e['mode'] == 'loop' else None
        open(MAP, 'w').write(json.dumps(doc, indent=1) + '\n')
    ids = ['$%02X' % i for i in port_ids()]
    have = [e['id'] for e in doc['songs']]
    bad = sorted(set(ids) ^ set(have)) + sorted(x for x in have if have.count(x) > 1)
    if bad: print('MISMATCH with songs.c song_track:', bad)
    orig = [e['id'] for e in doc['songs'] if e['asset'] and 'original' in e['asset'].lower()]
    if orig: sys.exit('the "_original" (SNES) takes are not used (user 11-23): %s' % orig)
    total = track = 0
    print('CD  id   asset                  mode  conf    length   loop from   pad  stretch')
    for e in doc['songs']:
        if not e['asset']:
            print('--  %s  %-22s %s' % (e['id'], '(XGM2)', e['mode']))
            continue
        if e['mode'] == 'loop' and e['loop'][1] not in (e['samples'], e['samples'] - 1):
            print('  !! %s: loop end %d is not the file end %d' % (e['id'], e['loop'][1], e['samples']))
        track += 1
        pad, bi, bo, sec = plan(e)
        total += sec
        print('%02d  %s  %-22s %-5s %-7s %6.1fs  %9s  %4d  %s' % (
            track, e['id'], e['asset'][13:], e['mode'], e['confidence'], e['samples'] / 44100,
            '%.3fs' % (e['loop'][0] / 44100) if e['loop'] else '-', pad,
            '%+.4f%%' % ((bo / bi - 1) * 100) if bi else '-'))
    print('%d CD tracks, %.1f min, %.0f MB as 16-bit stereo WAV' % (track, total / 75 / 60, total * 2352 / 1e6))
    sure = sum(1 for e in doc['songs'] if e['confidence'] == 'sure')
    print('confidence: %d sure, %d likely, %d to check' % (
        sure, sum(1 for e in doc['songs'] if e['confidence'] == 'likely'),
        sum(1 for e in doc['songs'] if e['confidence'] == 'check')))
if __name__ == '__main__':
    main()
