import glob, hashlib, json, os, re, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
DEFAULT_GAME = r'C:\Program Files (x86)\Steam\steamapps\common\FINAL FANTASY VI PR'
AA = os.path.join('FINAL FANTASY VI_Data', 'StreamingAssets', 'aa', 'StandaloneWindows64')
def bundle(game, prefix):
    hits = glob.glob(os.path.join(game, AA, prefix + '_*.bundle'))
    if len(hits) != 1:
        sys.exit('%s: expected one %s_*.bundle, found %d' % (game, prefix, len(hits)))
    return hits[0]
def text_assets(path, names=None):
    import UnityPy
    env = UnityPy.load(path)
    for obj in env.objects:
        if obj.type.name != 'TextAsset': continue
        a = obj.read()
        if names and a.m_Name not in names: continue
        s = a.m_Script
        yield a.m_Name, (s.encode('utf-8', 'surrogateescape') if isinstance(s, str) else bytes(s))

def hca_info(b, at):
    hdr_size = struct.unpack_from('>H', b, at + 6)[0]
    h = b[at:at + hdr_size]
    p = 8
    ch = rate = blocks = delay = pad = 0
    loop = None
    while p < hdr_size - 4:
        tag = bytes(x & 0x7F for x in h[p:p + 4])
        if tag == b'fmt\x00':
            ch = h[p + 4]
            rate = int.from_bytes(h[p + 5:p + 8], 'big')
            blocks, delay, pad = struct.unpack_from('>IHH', h, p + 8)
            p += 16
        elif tag == b'comp': p += 16
        elif tag == b'dec\x00': p += 16
        elif tag == b'loop':
            ls, le, ldelay, lpad = struct.unpack_from('>IIHH', h, p + 4)
            loop = (ls * 1024 + ldelay - delay, le * 1024 + (1024 - lpad) - delay)
            p += 16
        elif tag == b'ath\x00': p += 6
        elif tag == b'vbr\x00': p += 8
        elif tag == b'ciph': p += 6
        elif tag == b'rva\x00': p += 8
        elif tag == b'comm': break
        elif tag == b'pad\x00': break
        else: break
    return dict(channels=ch, rate=rate, samples=blocks * 1024 - delay - pad, loop=loop)
def scan(game):
    out = {'bundle': os.path.basename(bundle(game, 'ff6_bgm_assets_all')), 'tracks': {}}
    for name, b in text_assets(bundle(game, 'ff6_bgm_assets_all')):
        key = name.replace('.win.mab', '')
        hcas = [m.start() for m in re.finditer(b'HCA\x00', b)]
        hcas = [a for a in hcas if b[a + 8:a + 12] in (b'fmt\x00', bytes([0xE6, 0xED, 0xF4, 0x00]))]
        info = [hca_info(b, a) for a in hcas]
        bank_loop = None
        m = b.find(b'\x44\xac\x00\x00', 0x170)
        if hcas and 0 < m < hcas[0]:
            ls, le = struct.unpack_from('<II', b, m + 4)
            bank_loop = (ls, le)
        out['tracks'][key] = dict(bytes=len(b), md5=hashlib.md5(b).hexdigest(), streams=info, bank_loop=bank_loop)
    master = dict(text_assets(bundle(game, 'master_assets_all'), {'bgm_asset', 'sound_player_list'}))
    out['bgm_asset'] = master['bgm_asset'].decode('utf-8', 'replace')
    out['sound_player_list'] = master['sound_player_list'].decode('utf-8', 'replace')
    msg = dict(text_assets(bundle(game, 'message_assets_all'), {'system_en'}))['system_en'].decode('utf-8', 'replace')
    out['names_en'] = dict(l.split('\t', 1) for l in msg.splitlines() if l.startswith('BGM_FF6_') and '\t' in l)
    return out
def main():
    game = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_GAME
    res = scan(game)
    od = os.path.join(ROOT, 'out', 'mdplus')
    os.makedirs(od, exist_ok=True)
    with open(os.path.join(od, 'scan.json'), 'w') as f:
        json.dump(res, f, indent=1)
    for k in sorted(res['tracks']):
        t = res['tracks'][k]
        for s in t['streams']:
            r = s['rate'] or 44100
            lp = s['loop']
            print('%-22s %dch %5d  %7.2fs  loop %s  bank %s' % (
                k, s['channels'], s['rate'], s['samples'] / r,
                '%.3f-%.3f' % (lp[0] / r, lp[1] / r) if lp else '-', t['bank_loop']))
    print('wrote', os.path.join(od, 'scan.json'))
if __name__ == '__main__':
    main()
