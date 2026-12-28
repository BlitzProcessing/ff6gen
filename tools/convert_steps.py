"""usage: python tools/convert_steps.py ROM OUT [--only NAME,NAME...] [--serial]     (from ff6gen\\; OUT: gamerom\\src)
  --only: these steps alone, in place (names below; what they need must be there already)
"""
import os, subprocess, sys, tempfile, time
STEPS_AT_ONCE = 4
SKIP_FILES = {'vecapp': ['vecapp_data.c', 'vecapp_data.h'], 'train': ['train_data.c', 'train_data.h', 'train_gen.s']}
def steps(rom, out):
    d = 'disasm'
    return [
        ('ui', 'window and font graphics', ['tools/map/ui.py', d, out], ()),
        ('events', 'event scripts and dialogue', ['tools/map/events.py', rom, out], ()),
        ('game', 'maps, NPCs and sprites', ['tools/map/game.py', d, rom, out], ('events',)),
        ('songs', 'songs', ['tools/music/songs.py', out], ()),
        ('battle', 'battles', ['tools/battle/battle.py', d, rom, out], ('events',)),
        ('sfx', 'sound effects (SPC scripts)', ['tools/music/sfx_render.py', out], ('songs',)),
        ('world', 'world map', ['tools/map/world.py', d, rom, out], ('game',)),
        ('airship', 'airship sprites', ['tools/map/airship.py', d, out, rom], ()),
        ('menu', 'menu layout', ['tools/menu/menu_data.py', d, out], ('events',)),
        ('marks', 'song sync markers', ['tools/music/song_marks.py', out], ()),
        ('sfxfm', 'sound effects (FM)', ['tools/music/sfx_fm.py', out], ()),
        ('title', 'title screen', ['tools/gfx/title.py', d, out], ()),
        ('march', 'opening march', ['tools/gfx/march.py', out], ()),
        ('flight', 'power-on sequence', ['tools/gfx/title_flight.py', d, out], ()),
        ('trench', 'Serpent Trench ground', ['tools/gfx/trench.py', d, out], ()),
        ('vecapp', 'Vector approach (vehicle FE)', ['tools/gfx/vecapp.py', d, out], ()),
        ('train', 'Magitek Factory mine cart (event AE)', ['tools/gfx/train.py', d, out], ()),
    ]
def main():
    av = sys.argv[1:]
    serial = '--serial' in av
    if serial: av.remove('--serial')
    only = None
    if '--only' in av:
        k = av.index('--only'); only = set(av[k + 1].split(',')); del av[k:k + 2]
    if len(av) != 2: sys.exit(__doc__)
    todo = steps(*av)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import content, settings
    settings.require()
    for name in content.DEMO_SKIP_STEPS:
        for f in SKIP_FILES[name]:
            p = os.path.join(av[1], f)
            if os.path.exists(p): os.remove(p)
    todo = [s for s in todo if s[0] not in content.DEMO_SKIP_STEPS]
    if only:
        bad = only - {s[0] for s in todo}
        if bad: sys.exit('no step named %s (%s)' % (', '.join(sorted(bad)), ' '.join(s[0] for s in todo)))
        todo = [s for s in todo if s[0] in only]
    names = {s[0] for s in todo}
    t00, running, done, times, failed = time.time(), {}, set(), [], None
    try:
        while (todo and not failed) or running:
            while todo and not failed and len(running) < (1 if serial else STEPS_AT_ONCE):
                s = next((s for s in todo if all(n in done or n not in names for n in s[3])), None)
                if not s: break
                todo.remove(s)
                log = tempfile.TemporaryFile()
                running[s[0]] = (s, subprocess.Popen([sys.executable] + s[2], stdout=log, stderr=subprocess.STDOUT), log, time.time())
            time.sleep(0.05)
            for n, (s, p, log, t0) in list(running.items()):
                if p.poll() is None: continue
                del running[n]
                log.seek(0)
                print('== ' + s[1], flush=True)
                sys.stdout.buffer.write(log.read()); sys.stdout.buffer.flush(); log.close()
                times.append((time.time() - t0, s[1]))
                if p.returncode: failed = s[2][0]; print('%s failed (exit %d)' % (failed, p.returncode), flush=True)
                else: done.add(n); settings.mark(av[1], n)
    finally:
        for _, p, _, _ in running.values(): p.kill()
    print('== step times (%.1f s in all)' % (time.time() - t00))
    for t, what in sorted(times, reverse=True): print('%6.1f s  %s' % (t, what))
    sys.exit(1 if failed else 0)
if __name__ == '__main__':
    main()
