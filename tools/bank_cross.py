import re, subprocess, sys
SENT = re.compile(r'^(bg_wave_lines|bg_flat_lines|bg_shift_lines|btl_pearl_hs|world_(fall|water|castle_tiles|ship_tiles|esper_tiles)|'
                  r'air_(park|side|dir|se|shadow|smoke)_tiles|trench_arrow_tiles|pb_zero|cell_zero|arrow_tiles|status_icon_tiles?|'
                  r'char_shadow_tiles|ui_(timer|win)_tiles|fill_row|zero|half)(\.|$)')

def main():
    out = subprocess.run([sys.argv[1], '-S', sys.argv[2]], capture_output=True, text=True, check=True).stdout
    bad, rows = [], []
    for l in out.splitlines():
        p = l.split()
        if len(p) != 4 or p[2] not in 'tTrRdD': continue
        a, n, name = int(p[0], 16), int(p[1], 16), p[3]
        if a >= 0x400000 or not n or a >> 17 == (a + n - 1) >> 17: continue
        rows.append((a, n, name))
        if SENT.match(name): bad.append((a, n, name))
    if '-v' in sys.argv:
        for r in sorted(rows): print('  %06X %6d %s' % r)
    for a, s, n in bad:
        print('WARNING: %s (%06X, %d bytes), sent straight from ROM, crosses a 128 KB boundary: align it (tools/bank_cross.py)' % (n, a, s))
    if not bad: print('128 KB boundaries: no table sent from ROM crosses one')
main()
