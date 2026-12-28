import os as _os, sys as _sys
_T = _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..')
if not any(_os.path.abspath(p) == _os.path.abspath(_T) for p in _sys.path): _sys.path.append(_T)
from log import vprint
import bisect, contextlib, io, json, math, os, re, struct, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from akao import events, TICK_US, DISASM, mml_path
from snesbrr import decode as decode_brr, decode_looped
import snesdsp
from xgc import compile_xgm
FM_CLOCK, PSG_CLOCK, RATE, PCM_RATE = 7670453, 3579545, 44100, 13300
FRAME = RATE / 60

PATCHES = {
    'STRINGS': (5, 5, [(0, 1, 30, 0, 14, 3, 0, 6, 2), (1, 1, 14, 0, 13, 2, 0, 6, 1),
                       (5, 1, 14, 0, 13, 2, 0, 6, 1), (3, 2, 26, 0, 12, 2, 0, 6, 1)]),
    'PIZZ_BASS': (4, 5, [(0, 1, 24, 1, 31, 14, 6, 9, 5), (0, 1, 2, 1, 31, 9, 5, 8, 4),
                         (0, 2, 36, 1, 31, 16, 8, 9, 6), (0, 1, 6, 1, 31, 10, 5, 8, 4)]),
    'HARP': (4, 2, [(0, 2, 26, 2, 31, 20, 0, 15, 15), (0, 1, 0, 2, 31, 6, 3, 5, 4),
                    (3, 3, 38, 2, 31, 22, 0, 15, 15), (5, 2, 16, 2, 31, 9, 5, 5, 6)]),
    'PIANO': (2, 5, [(0, 1, 30, 1, 31, 10, 3, 7, 4), (0, 7, 44, 1, 31, 14, 5, 7, 6),
                     (0, 1, 26, 1, 31, 8, 3, 7, 4), (0, 1, 10, 1, 31, 7, 3, 7, 3)]),
    'OBOE': (3, 6, [(0, 2, 28, 0, 22, 6, 0, 6, 2), (0, 3, 38, 0, 20, 8, 0, 6, 3),
                    (0, 1, 30, 0, 20, 5, 0, 6, 2), (0, 2, 8, 0, 18, 3, 0, 6, 1)]),

    'BRASS': (4, 6, [(0, 1, 24, 0, 20, 8, 2, 6, 3), (0, 1, 8, 0, 18, 4, 1, 6, 2),
                     (1, 1, 30, 0, 20, 8, 2, 6, 3), (7, 1, 10, 0, 18, 4, 1, 6, 2)]),
    'FLUTE': (4, 3, [(0, 2, 40, 0, 16, 6, 0, 6, 3), (0, 1, 10, 0, 16, 2, 0, 6, 1),
                     (0, 1, 46, 0, 16, 6, 0, 6, 3), (0, 1, 14, 0, 16, 2, 0, 6, 1)]),
    'BASS': (4, 5, [(0, 1, 24, 1, 31, 12, 4, 8, 4), (0, 1, 2, 1, 31, 6, 2, 7, 2),
                    (0, 2, 34, 1, 31, 14, 6, 8, 5), (0, 1, 6, 1, 31, 6, 2, 7, 2)]),
    'BELL': (4, 0, [(0, 7, 30, 1, 31, 12, 4, 5, 4), (0, 2, 8, 1, 31, 6, 3, 4, 3),
                    (3, 5, 36, 1, 31, 14, 5, 5, 5), (0, 4, 18, 1, 31, 8, 4, 4, 4)]),
    'ORGAN': (7, 0, [(0, 0, 22, 0, 31, 0, 0, 8, 0), (0, 1, 20, 0, 31, 0, 0, 8, 0),
                     (0, 2, 26, 0, 31, 0, 0, 8, 0), (0, 4, 34, 0, 31, 0, 0, 8, 0)]),
    'GUITAR_DIST': (0, 7, [(0, 1, 20, 0, 31, 4, 2, 7, 2), (0, 3, 24, 0, 31, 6, 2, 7, 2),
                           (0, 1, 22, 0, 31, 4, 2, 7, 2), (0, 1, 8, 0, 31, 3, 2, 7, 2)]),
}
PATCHES['SINE'] = (7, 0, [(0, 1, 6, 0, 31, 0, 0, 6, 0), (0, 1, 127, 0, 31, 0, 0, 15, 15),
                          (0, 1, 127, 0, 31, 0, 0, 15, 15), (0, 1, 127, 0, 31, 0, 0, 15, 15)])
PATCHES['XYLOPHONE'] = (4, 0, [(0, 1, 127, 0, 31, 0, 0, 15, 15), (0, 1, 8, 0, 31, 13, 8, 10, 3),
                               (0, 1, 127, 0, 31, 0, 0, 15, 15), (0, 4, 14, 0, 31, 14, 0, 15, 15)])
ALIAS = {'WAVE_5': 'SINE', 'WAVE_6': 'SINE', 'TRUMPET': 'BRASS', 'FRENCH_HORN': 'BRASS', 'TUBA': 'BRASS', 'BASS_PICK': 'BASS', 'BASS_FINGER': 'BASS',
         'CONTRABASS': 'BASS', 'MUSIC_BOX': 'BELL', 'PIPE_ORGAN': 'ORGAN', 'ROCK_ORGAN': 'ORGAN',
         'GUITAR_NYLON': 'HARP', 'BANJO': 'HARP', 'VOICE_SYNTH': 'STRINGS', 'VOICE_ALTO': 'STRINGS',
         'VOICE_TENOR': 'STRINGS'}
CARRIERS = {0: [3], 1: [3], 2: [3], 3: [3], 4: [1, 3], 5: [1, 2, 3], 6: [1, 2, 3], 7: [0, 1, 2, 3]}
SOUNDING = 0
OCTAVE = {'PIZZ_BASS': -24, 'BASS': -24, 'BELL': -12,
          'BAGPIPES': 0,
          'BASS_FINGER': -36,
          'WAVE_0': -12, 'WAVE_1': -12, 'WAVE_2': -12, 'WAVE_3': -12, 'SINE': 0}
PCM_REF_KEY = 81
LFO = 0x0B
VIB_CAP = 4
LFO_PMS = {'STRINGS': 2, 'OBOE': 2, 'FLUTE': 2, 'BRASS': 1}
SNES_ATTACK_MS = [4100, 2600, 1500, 1000, 640, 380, 260, 160, 96, 64, 40, 24, 16, 10, 6, 0]
ATTACK_SCALE = 1 / 3.5
SONG_ATTACK_SCALE = {}
_attack_scale = ATTACK_SCALE
ATTACK_BANDS = ((150, 1 / 4, 1 / 4), (500, 1 / 3, 1 / 3), (float('inf'), 1 / 2, None))
def snes_attack_ar(rate, note_ms=None):
    ms = SNES_ATTACK_MS[rate & 15]
    if note_ms is None or _attack_scale != ATTACK_SCALE:
        ms *= _attack_scale
    else:
        lim, scale, cap = next(b for b in ATTACK_BANDS if note_ms < b[0])
        ms *= scale
        if cap:
            ms = min(ms, note_ms * cap)
    return 31 if ms == 0 else max(1, min(31, int(round(1 + 2 * math.log2(3500 / ms)))))

def attack_floor(note_ms):
    if note_ms is None or _attack_scale != ATTACK_SCALE:
        return None
    cap = next(b for b in ATTACK_BANDS if note_ms < b[0])[2]
    if not cap:
        return None
    return max(1, min(31, int(math.ceil(1 + 2 * math.log2(3500 / max(1.0, note_ms * cap))))))
def snes_sr_d2r(sr):
    if not sr & 31:
        return 0
    t = 590 * ADSR_PERIOD[sr & 31] / 32000
    return max(1, min(31, int(round(1 + 2 * math.log2(33 / t)))))
SAMPLE_SR = {n: int(r) for r, n in re.findall(r'adsr\s+\d+,\d+,\d+,(\d+)\s*;\s*(\w+)',
             open(os.path.join(DISASM, 'src/sound/sample_brr.asm')).read().split('SampleADSR:')[1])}
SAMPLE_SR.update({'WAVE_%d' % w: 0 for w in range(8)})
def vib_pms(nm, vib):
    if not vib or nm not in LFO_PMS:
        return 0
    depth = vib[2] & 0x3f
    return min(LFO_PMS[nm], VIB_CAP, 1 if depth < 8 else 2 if depth < 20 else 3 if depth < 36 else 4)
GM_PROGRAM = {'CELLO': 42, 'GUITAR_STEEL': 25, 'SHAKUHACHI': 77,
              'BAGPIPES': 109,
              'XYLOPHONE': 13,
              'PIANO': 0, 'MUSIC_BOX': 10, 'BELL': 14, 'ROCK_ORGAN': 18, 'PIPE_ORGAN': 19, 'GUITAR_NYLON': 24,
              'GUITAR_DIST': 29, 'BASS_FINGER': 33, 'BASS_PICK': 34, 'CONTRABASS': 43, 'PIZZ_BASS': 32,
              'HARP': 46, 'STRINGS': 128 + 49, 'VOICE_ALTO': 52, 'VOICE_TENOR': 53, 'VOICE_SYNTH': 54,
              'TRUMPET': 56, 'TUBA': 58, 'FRENCH_HORN': 60, 'OBOE': 68, 'FLUTE': 73, 'BANJO': 105,
              'MANDOLIN': 3 * 128 + 25, 'PIZZ_STRINGS': 45, 'PAN_FLUTE': 75,

              'TOWN_1': 73, 'TOWN_2': 71, 'WHISTLE': 78, 'JEWS_HARP': 106,

              'WAVE_0': 81, 'WAVE_1': 81, 'WAVE_2': 87, 'WAVE_3': 79}
GM_GAIN = {
           'BAGPIPES': 9, 'XYLOPHONE': 1,
           'CELLO': 4, 'GUITAR_STEEL': -14,
           'BANJO': -8, 'BASS_FINGER': -7, 'BASS_FINGER@34': -6, 'BASS_PICK': 4, 'BASS_PICK@38': 0, 'BELL': -9,
           'CONTRABASS': -11, 'FLUTE': 1, 'FRENCH_HORN': -1, 'FRENCH_HORN@57': -3, 'GUITAR_DIST': -4,
           'GUITAR_DIST@30': -3, 'GUITAR_NYLON': -4, 'HARP': 3, 'JEWS_HARP': -5, 'MANDOLIN': -2, 'MANDOLIN@105': -9,
           'MUSIC_BOX': -13, 'OBOE': 7, 'PAN_FLUTE': -2, 'PIANO': -4, 'PIANO@2': -2, 'PIPE_ORGAN': 6,
           'PIZZ_BASS': -11, 'PIZZ_STRINGS': -8, 'ROCK_ORGAN': 1, 'ROCK_ORGAN@17': 7, 'STRINGS': 2,
           'STRINGS@49': 0, 'TOWN_1': 1, 'TOWN_1@72': 3, 'TOWN_2': 4, 'TRUMPET': -4, 'TUBA': 5, 'VOICE_ALTO': 1,
           'VOICE_SYNTH': -7, 'VOICE_SYNTH@52': 12, 'VOICE_TENOR': -6, 'WHISTLE': -3,
}
FM_DRUM = {'SNARE_ACOUSTIC': 38, 'SNARE_ELECTRIC': 40}
FM_DRUM_SONGS = set()
def sample_octave(name):
    raw = open(os.path.join(DISASM, 'assets/sound/sample_brr', name.lower() + '.brr'), 'rb').read()[2:]
    src = open(os.path.join(DISASM, 'src/sound/sample_brr.asm')).read()
    m = re.search(r'\.byte\s+\$([0-9a-f]{2}),\$([0-9a-f]{2})\s*;\s*%s\b' % name, src.split('SampleFreqMult:')[1])
    v = int(m.group(1) + m.group(2), 16)
    rate = 32000 * (1 + (v - 65536 if v >= 32768 else v) / 65536)
    x = np.array(decode_brr(raw), float)
    x = x[len(x) // 4:]
    x = (x - x.mean()) * np.hanning(len(x))
    sp = np.abs(np.fft.rfft(x, 1 << 18))
    f = np.fft.rfftfreq(1 << 18, 1 / rate)
    sp[f < 50] = 0
    pk = next(i for i in range(1, len(sp) - 1) if sp[i] >= 0.2 * sp.max() and sp[i] >= sp[i - 1] and sp[i] >= sp[i + 1])
    return 12 * round(math.log2(f[pk] / 440))
FIXED_KEY = {}
SONG_GM = {
    ('mt_kolts', 'ROCK_ORGAN'): 68,
    ('returners', 'BASS_PICK'): 32,
    ('prelude', 'VOICE_SYNTH'): 52, ('opening_2', 'FRENCH_HORN'): 57, ('opening_3', 'BASS_FINGER'): 34,
    ('opening_3', 'FRENCH_HORN'): 57, ('awakening', 'PIANO'): 2, ('awakening', 'STRINGS'): 49,
    ('terra', 'MANDOLIN'): 105, ('decisive_battle', 'ROCK_ORGAN'): 17, ('kefka', 'FRENCH_HORN'): 57,
    ('phantom_forest', 'VOICE_SYNTH'): 52, ('gestahl', 'FRENCH_HORN'): 57, ('troops_march_on', 'BASS_FINGER'): 34,
    ('esper_world', 'BASS_PICK'): 38, ('battle_theme', 'BASS_FINGER'): 34, ('battle_theme', 'GUITAR_DIST'): 30,
    ('kids_run_through_the_city', 'TOWN_1'): 72, ('victory_fanfare', 'GUITAR_DIST'): 30, ('mog', 'BASS_FINGER'): 34,
    ('dancing_mad_5', 'GUITAR_DIST'): 30,
    ('mog', 'FRENCH_HORN'): 57,
    ('slam_shuffle', 'WAVE_1'): 51, ('slam_shuffle', 'WAVE_2'): 44, ('slam_shuffle', 'WAVE_3'): 4,
    ('slam_shuffle', 'WAVE_5'): 111, ('slam_shuffle', 'WAVE_6'): 41,
    ('coin_song', 'WAVE_3'): 4,
}
SONG_PATCH_TWEAK = {'WAVE_1@51': (0, 2), 'WAVE_2@44': (4, 0), 'WAVE_6@41': (4, 0)}
KEEP_ENVELOPE = {'WAVE_3@4', 'XYLOPHONE'}
_base = lambda nm: nm.split('@')[0]
FM_BANK = os.environ.get('FM_BANK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../ext/dmxopn2/YM2612.wopn'))
BANK_NOTE = {}
if FM_BANK != 'none' and os.path.exists(FM_BANK):
    from wopn import load as load_wopn
    _bank = load_wopn(FM_BANK)
    _by_ear = dict(OCTAVE)
    for _nm, _prog in GM_PROGRAM.items():
        _octave = _by_ear.get(_nm, _by_ear.get(ALIAS.get(_nm, _nm)))
        if _octave is None:
            _octave = sample_octave(_nm)
        ALIAS.pop(_nm, None)
        _alg, _fb, _ops = _bank[_prog][1]
        _g = GM_GAIN.get(_nm, 0)
        PATCHES[_nm] = (_alg, _fb, [op if k not in CARRIERS[_alg] else op[:2] + (min(127, max(0, op[2] - _g)),) + op[3:]
                                    for k, op in enumerate(_ops)])
        OCTAVE[_nm] = _octave + _bank[_prog][2]
        BANK_NOTE[_nm] = _bank[_prog][2]
        if _nm == 'STRINGS':
            _a, _f, _o = PATCHES[_nm]
            PATCHES[_nm] = (_a, _f, [op if k not in CARRIERS[_a] else op[:5] + (max(op[5], 5), max(op[6], 1)) + op[7:]
                                     for k, op in enumerate(_o)])
        if _nm == 'STRINGS':
            _a, _f, _o = PATCHES[_nm]
            PATCHES[_nm] = (_a, _f, [(0,) + op[1:] if k in CARRIERS[_a] else op for k, op in enumerate(_o)])
        if _nm == 'FRENCH_HORN':
            _a, _f, _o = PATCHES[_nm]
            PATCHES[_nm] = (_a, _f, [(op[0], 2) + op[2:] if k == 2 else op for k, op in enumerate(_o)])
        if _nm == 'PAN_FLUTE':
            _a, _f, _o = PATCHES[_nm]
            PATCHES[_nm] = (_a, min(_f, 5), [op[:2] + (min(127, op[2] + (8 if k == 0 else 10)),) + op[3:] if k < 2 else op
                                              for k, op in enumerate(_o)])
        if _nm in ('STRINGS', 'OBOE', 'FLUTE', 'PAN_FLUTE', 'TRUMPET', 'FRENCH_HORN', 'TUBA', 'VOICE_ALTO', 'VOICE_TENOR', 'VOICE_SYNTH'):
            LFO_PMS[_nm] = {'TRUMPET': 2, 'FRENCH_HORN': 3, 'OBOE': 3}.get(_nm, 2)
    for (_song, _nm), _prog in SONG_GM.items():
        _syn = '%s@%d' % (_nm, _prog)
        _octave = OCTAVE[_nm] - _bank[GM_PROGRAM[_nm]][2] if _nm in GM_PROGRAM else             OCTAVE.get(_nm, OCTAVE.get(ALIAS.get(_nm, _nm), 0))
        _alg, _fb, _ops = _bank[_prog][1]
        if _syn in SONG_PATCH_TWEAK:
            _dm, _df = SONG_PATCH_TWEAK[_syn]
            _fb = min(7, _fb + _df)
            _ops = [op if k in CARRIERS[_alg] else op[:2] + (max(0, op[2] - _dm),) + op[3:] for k, op in enumerate(_ops)]
        if _syn == 'FRENCH_HORN@57':
            _ops = [(op[0], 2) + op[2:] if k == 2 else op for k, op in enumerate(_ops)]
        _g = GM_GAIN.get(_syn, GM_GAIN.get(_nm, 0))
        PATCHES[_syn] = (_alg, _fb, [op if k not in CARRIERS[_alg] else op[:2] + (min(127, max(0, op[2] - _g)),) + op[3:]
                                     for k, op in enumerate(_ops)])
        OCTAVE[_syn] = _octave + _bank[_prog][2]
        BANK_NOTE[_syn] = _bank[_prog][2]
        if _nm in LFO_PMS: LFO_PMS[_syn] = LFO_PMS[_nm]
    _loops = dict((n, int(o, 16)) for o, n in re.findall(r'\.word\s+\$([0-9a-f]+)\s*;\s*(\w+)',
                  open(os.path.join(DISASM, 'src/sound/sample_brr.asm')).read().split('SampleLoopStart:')[1].split('SampleFreqMult:')[0]))
    def _source_sl(nm):
        if nm.startswith('WAVE_'): return 0
        if nm not in _loops: return None
        raw = open(os.path.join(DISASM, 'assets/sound/sample_brr', nm.lower() + '.brr'), 'rb').read()[2:]
        if not raw[-9] & 2: return None
        x = np.abs(np.asarray(decode_brr(raw), dtype=float))
        start = _loops[nm] // 9 * 16
        drop = 20 * math.log10(max(1.0, x[:start].max() if start else x.max()) / max(1.0, x[start:].max()))
        return min(14, int(round(max(0.0, drop) / 3)))
    _sl = {}
    for _nm in list(PATCHES):
        if _nm.startswith('FM_') or _nm in KEEP_ENVELOPE: continue
        _b = _base(_nm)
        if _b not in _sl: _sl[_b] = _source_sl(_b)
        if _sl[_b] is not None:
            _a, _f, _o = PATCHES[_nm]
            PATCHES[_nm] = (_a, _f, [op[:8] + (_sl[_b],) if k in CARRIERS[_a] else op for k, op in enumerate(_o)])
    _perc = load_wopn(FM_BANK, percussion=True)
    for _nm, _note in FM_DRUM.items():
        PATCHES['FM_' + _nm] = _perc[_note][1]
        FIXED_KEY['FM_' + _nm] = _perc[_note][2]
elif FM_BANK != 'none':
    print('FM bank %s not found: hand-made patches' % FM_BANK)
FM_SHARE_OFF = {'relm'}
PATCH_NOTE = {'WAVE_0': 12, 'WAVE_1': 12, 'WAVE_3': 12, 'SINE': 12}
for _nm, _d in PATCH_NOTE.items():
    if _nm in PATCHES:
        OCTAVE[_nm] = OCTAVE.get(_nm, 0) + _d
        BANK_NOTE[_nm] = BANK_NOTE.get(_nm, 0) + _d
SONG_VOL = {}
SONG_PCM_LEVEL = {}
SONG_PCM_CHANNEL = {('locke', 'TIMPANI'): 1, ('troops_march_on', 'TIMPANI'): 1, ('the_unforgiven', 'TIMPANI'): 1}
SONG_PCM_PRIORITY = {('locke', 'CRASH_CYMBAL'): 6, ('the_unforgiven', 'CRASH_CYMBAL'): 6,
                     ('terra', 'CRASH_CYMBAL'): 6}
SONG_PCM_MIX = set()
SONG_PCM_MIX |= {('shadow', frozenset(('JEWS_HARP', d))) for d in ('KICK_DRUM', 'SNARE_ACOUSTIC', 'SNARE_ELECTRIC', 'TIMPANI',
                                                                 'TOM_TOM', 'BONGO', 'WOOD_BLOCK', 'COWBELL', 'RIMSHOT', 'FINGER_SNAP')}

PCM_RAMP = {'opening_3': 2 / 3, 'the_unforgiven': 2 / 3, 'mt_kolts': 2 / 3, 'locke': 1 / 2}
PCM_RAMP_OWN = {'phantom_train_2',
                'setzer', 'save_them', 'wedding_waltz_2', 'wedding_waltz_4', 'overture_1',
                'johnny_c_bad'}
SONG_ATTACK = {('gestahl', 'STRINGS'): 7}
SONG_OCTAVE = {('coin_song', 'WAVE_3'): 12,
               ('slam_shuffle', 'WAVE_1'): 12, ('slam_shuffle', 'WAVE_2'): 12, ('slam_shuffle', 'WAVE_3'): 12,
               ('slam_shuffle', 'WAVE_6'): 12, ('slam_shuffle', 'WAVE_5'): 24,
               ('kefka', 'PIZZ_STRINGS'): -12,
               ('returners', 'BASS_PICK'): -12}
SONG_CH_VOL = {}
def _part_balance():
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'part_balance.json')) as f:
        songs = json.load(f)['songs']
    return {(song, int(k.split()[0]), k.split()[1]): g for song, parts in songs.items() for k, g in parts.items()}
SONG_PART_VOL = _part_balance()
SONG_DROP = {('opening_3', 3),
             ('dark_world', 1), ('dark_world', 2),
             ('cranes_rising', 1), ('cranes_rising', 2), ('cranes_rising', 3), ('cranes_rising', 4),
             ('slam_shuffle', 6), ('slam_shuffle', 7)}
SONG_KEEP_ONLY = {('techno_de_chocobo', 7): {'SHAKER'}}
SONG_NO_ALIAS = {'slam_shuffle': {'WAVE_5', 'WAVE_6'}}
SONG_WAVE_PCM = {('slam_shuffle', 'WAVE_4'): [(72, 'HIHAT_CLOSED'), (0, 'SNARE_ACOUSTIC')]}
import akao as _akao
_akao.PROG_SPLIT.update(SONG_WAVE_PCM)
INTRO_ONLY = {('techno_de_chocobo', 'CHOCOBO_1'), ('techno_de_chocobo', 'CHOCOBO_2'), ('techno_de_chocobo', 'CHOCOBO_3')}
PCM_PRIORITY = {'KICK_DRUM': 6, 'SNARE_ACOUSTIC': 5, 'SNARE_ELECTRIC': 5, 'TIMPANI': 5, 'CRASH_CYMBAL': 4,
                'TOM_TOM': 4, 'BONGO': 3, 'HIHAT_OPEN': 3, 'HIHAT_CLOSED': 2, 'SHAKER': 1}
ONE_PCM_SONGS = set()
PCM_PITCHED = {'TIMPANI', 'TOM_TOM'}
SONG_PCM_LAYOUT = {}
def _pcm_layout():
    p = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'pcm_layout.json')
    return json.load(open(p, encoding='utf8')) if os.path.exists(p) else {}
for _s, _r in _pcm_layout().items():
    SONG_PCM_LAYOUT[_s] = dict(_r['layout'])
    SONG_PCM_CHANNEL.update({(_s, _nm): _ch for _nm, _ch in _r['layout'].items()})
    SONG_PCM_MIX |= {(_s, frozenset(_pr)) for _pr in _r['mix']}
PITCH_SPAN = 5
PITCH_SPAN_MAX = 6
PITCH_DP_LOG = bool(os.environ.get('PITCH_DP_LOG'))

PITCH_HIT_COST = 1000
def pitch_bases(hits, n, span, gap=1):
    ks = sorted(hits)
    m = len(ks)
    n = min(n, m)
    INF = float('inf')
    def run(a, b):
        return INF if ks[b] - ks[a] > span else sum(hits[ks[i]] * (PITCH_HIT_COST + ks[b] - ks[i]) for i in range(a, b))
    best = [[INF] * (n + 1) for _ in range(m + 1)]
    back = [[None] * (n + 1) for _ in range(m + 1)]
    best[0][0] = 0
    for j in range(1, m + 1):
        for c in range(1, n + 1):
            for a in range(j):
                if a and ks[j - 1] - ks[a - 1] < gap:
                    continue
                v = best[a][c - 1] + run(a, j - 1)
                if v < best[j][c]:
                    best[j][c], back[j][c] = v, a
    c = min(range(1, n + 1), key=lambda c: (best[m][c], -c))
    assert best[m][c] < INF, (hits, n, span)
    out, j = [], m
    while c:
        out.append(ks[j - 1])
        j, c = back[j][c], c - 1
    return sorted(out, reverse=True)
PITCH_PAD = 64
HALF_RATE_SHARE = 0.10
HALF_RATE_TOP = 3300
TAIL_MIN, TAIL_THR, TAIL_FADE = 5 * 1024, 0.10, 0.1
def tail_cut(x):
    x = np.asarray(x, float)
    if len(x) < TAIL_MIN: return x
    w, h = int(0.04 * PCM_RATE), int(0.02 * PCM_RATE)
    st = list(range(0, max(1, len(x) - w + 1), h))
    r = np.array([np.sqrt(np.mean(x[s:s + w] ** 2)) for s in st])
    if not r.max(): return x
    cut = min(len(x), st[int(np.nonzero(r >= TAIL_THR * r.max())[0][-1])] + w)
    f = min(int(TAIL_FADE * PCM_RATE), len(x) - cut)
    y = x[:cut + f].copy()
    if f: y[cut:] *= np.linspace(1, 0, f)
    return y
def high_share(x):
    X = np.abs(np.fft.rfft(x)) ** 2
    f = np.fft.rfftfreq(len(x), 1 / PCM_RATE)
    return X[f > HALF_RATE_TOP].sum() / max(X.sum(), 1e-9)
BUZZ_OVER, BUZZ_GAIN, BUZZ_MAX = 3.0, 3.0, 1536
def halved(x):
    return np.convolve(x, [0.25, 0.5, 0.25], 'same')[::2]

def buzzes(x):
    import adpcmfx
    x = np.asarray(x, float)
    h = halved(x)
    pk = np.abs(x).max() if len(x) else 0
    if not pk or len(h) > BUZZ_MAX: return False
    dac = lambda y: adpcmfx.treble(np.repeat(np.round(y / pk * 100), 4), 4 * PCM_RATE)
    held, full = dac(np.repeat(h, 2)), dac(x)
    return held - adpcmfx.treble(x, PCM_RATE) > BUZZ_OVER and held - full >= BUZZ_GAIN
def mix_rate(m):
    m = np.asarray(m, float)
    if len(m) and high_share(m) < HALF_RATE_SHARE and not buzzes(m):
        return halved(m), True
    return m, False
PCM_VEL_LEVELS = (25, 90, 127)
PCM_SHIFT = {}
SONG_PCM_SOFT = 0.75

PCM_DRUMS = {'KICK_DRUM', 'SNARE_ACOUSTIC', 'SNARE_ELECTRIC', 'HIHAT_CLOSED', 'HIHAT_OPEN', 'CRASH_CYMBAL', 'BONGO',
             'WOOD_BLOCK', 'COWBELL', 'RIMSHOT', 'FINGER_SNAP', 'SHAKER', 'SLEIGH_BELLS', 'RATCHET'}
SONG_PCM_BORROW = {}
PCM_HEADROOM = 0.75

def one_pcm_channel(tl, samples):
    hits = {}
    for k, (t, seq, c) in enumerate(tl.cmds):
        if c[0] == 'pcm':
            hits.setdefault(t, []).append(k)

    times = sorted(hits)
    longest = {}
    for j, t in enumerate(times):
        key = tuple(sorted(tl.cmds[k][2][2] for k in hits[t]))
        gap = int((times[j + 1] - t) * PCM_RATE / RATE) + int(PCM_RATE * 0.01) if j + 1 < len(times) else 1 << 30
        longest[key] = max(longest.get(key, 0), gap)
    out, index, drop = [], {}, set()
    for t, ks in hits.items():
        key = tuple(sorted(tl.cmds[k][2][2] for k in ks))
        if key not in index:
            n = max(len(samples[i]) for i in key)
            mix = np.zeros(n)
            for i in key:
                mix[:len(samples[i])] += samples[i]
            if longest[key] < n:
                mix = mix[:longest[key]].copy()
                f = int(PCM_RATE * 0.01)
                mix[-f:] *= np.linspace(1, 0, f)
            index[key] = len(out)
            out.append(np.tanh(mix))
        t0, seq0, _ = tl.cmds[ks[0]]
        tl.cmds[ks[0]] = (t0, seq0, ('pcm', 0, index[key]))
        drop.update(ks[1:])
    tl.cmds = [c for k, c in enumerate(tl.cmds) if k not in drop]
    vprint('PCM on one channel: %d samples (%d mixed)' % (len(out), sum(len(k) > 1 for k in index)))
    return out, [0] * len(out)
PREMIX_SONGS = {'battle_theme', 'decisive_battle'}
PREMIX_BYTES = 16 * 1024
PCM_LEVEL_MERGE = False
PCM_CUT_MIN = float(os.environ.get('PCM_CUT_MIN', '0.1'))
PCM_CUT_MIX_KB = float(os.environ.get('PCM_CUT_MIX_KB', '2'))
PCM_CUT_SONG_KB = float(os.environ.get('PCM_CUT_SONG_KB', '9'))
HIT_INFO = {}
SAMPLE_META = {}
RECORD_META = True
def _meta(ix, **kw):
    if RECORD_META: SAMPLE_META[ix] = kw
def _comps(*ixs):
    out = []
    for i in ixs:
        m = SAMPLE_META.get(i)
        if m is None: out.append({'inst': None})
        elif m.get('kind') == 'premix': out += m['comps']
        else: out.append({k: m.get(k) for k in ('inst', 'key', 'level', 'frames', 'half', 'kind')})
    return out
def pcm_cut_stubs(name, tl, samples, sample_ch, sample_half, sample_inst, fixed_ix):
    hits = sorted((t, k) for k, (t, _, c) in enumerate(tl.cmds) if c[0] == 'pcm')
    by = {}
    for t, k in hits:
        by.setdefault(tl.cmds[k][2][1] & 3, []).append(k)
    made, gone, nmix, ndrop, budget, pairs = {}, set(), 0, 0, PCM_CUT_SONG_KB * 1024, {}
    for ch, ks in by.items():
        i = 0
        while i + 1 < len(ks):
            a, b = ks[i], ks[i + 1]
            (ta, qa, ca), (tb, _, cb) = tl.cmds[a], tl.cmds[b]
            dt = (tb - ta) / RATE
            ra = (PCM_RATE / 2 if sample_half[ca[2]] else PCM_RATE) * (ca[3] / 256 if len(ca) > 3 else 1)
            la = len(samples[ca[2]]) / ra
            drum = ca[2] in fixed_ix or sample_inst[ca[2]] in PCM_PITCHED
            parts = lambda ix: set(re.split(r'[+>]', sample_inst[ix]))
            if not (drum and 0 < dt < PCM_CUT_MIN and dt < la and not parts(ca[2]) & parts(cb[2])):
                i += 1
                continue
            mixed = None
            if len(ca) == 3 == len(cb):
                hr = bool(sample_half[ca[2]] and sample_half[cb[2]])
                rate = PCM_RATE / 2 if hr else PCM_RATE
                off = int(round(int(round(dt * 60)) / 60 * rate))
                key = (ca[2], cb[2], off, hr)
                full = lambda ix: samples[ix] if hr or not sample_half[ix] else np.repeat(samples[ix], 2)
                xa, xb = full(ca[2]), full(cb[2])
                size = max(len(xa), off + len(xb))
                if key in made:
                    mixed = made[key]
                elif size <= PCM_CUT_MIX_KB * 1024 and size <= budget:
                    m = np.zeros(size)
                    m[:len(xa)] += xa
                    m[off:off + len(xb)] += xb
                    top = float(np.abs(m).max())
                    if top > 1.0:
                        m /= top
                    hm = hr
                    if not hr: m, hm = mix_rate(m)
                    samples.append(m); sample_ch.append(ch); sample_half.append(hm)
                    sample_inst.append(sample_inst[ca[2]] + '>' + sample_inst[cb[2]])
                    _meta(len(samples) - 1, kind='premix', sub='cutstub', inst=sample_inst[-1], half=bool(hm), comps=_comps(ca[2], cb[2]))
                    if ca[2] in fixed_ix or cb[2] in fixed_ix:
                        fixed_ix.add(len(samples) - 1)
                    budget -= size
                    mixed = made[key] = len(samples) - 1
            if mixed is not None:
                tl.cmds[a] = (ta, qa, ('pcm', (ca[1] & ~4) | (4 if sample_half[mixed] else 0), mixed))
                gone.add(b)
                ks[i + 1] = a
                nmix += 1
            else:
                gone.add(a)
                ndrop += 1
                pairs[sample_inst[ca[2]] + '>' + sample_inst[cb[2]]] = pairs.get(sample_inst[ca[2]] + '>' + sample_inst[cb[2]], 0) + 1
            i += 1
    if gone:
        tl.cmds = [c for k, c in enumerate(tl.cmds) if k not in gone]
    if nmix or ndrop:
        vprint('PCM stubs (%s, under %d ms, cut by another sample): %d mixed into %d samples (%d KB: %s), %d left out%s'
              % (name, PCM_CUT_MIN * 1000, nmix, len(made), (PCM_CUT_SONG_KB * 1024 - budget) // 1024,
                 ', '.join(sample_inst[ix] for ix in made.values()) or '-', ndrop,
                 ' (%s)' % ', '.join('%s x%d' % kv for kv in sorted(pairs.items())) if pairs else ''))
def premix(name, tl, samples, sample_ch, sample_half, sample_inst, fixed_ix):
    rate = lambda ix: PCM_RATE / 2 if sample_half[ix] else PCM_RATE
    chn = lambda k: tl.cmds[k][2][1] & 3
    plain = lambda k: len(tl.cmds[k][2]) == 3
    hits = sorted((t, k) for k, (t, _, c) in enumerate(tl.cmds) if c[0] == 'pcm')
    end, nxt, prev = {}, {}, {}
    last = {}
    for j, (t, k) in enumerate(hits):
        c = tl.cmds[k][2]
        st = c[3] / 256 if len(c) > 3 else 1
        end[k] = t + len(samples[c[2]]) / (rate(c[2]) * st) * RATE
        nxt[k] = next((t2 for t2, k2 in hits[j + 1:] if chn(k2) == chn(k)), None)
        prev[k] = last.get(chn(k))
        last[chn(k)] = k
    frames = {}
    for t, k in hits:
        frames.setdefault(int(t // FRAME), []).append(k)
    cand = {}
    for ks in frames.values():
        a = [k for k in ks if chn(k) == 0]
        b = [k for k in ks if chn(k) == 1]
        if len(a) != 1 or len(b) != 1 or not plain(a[0]) or not plain(b[0]):
            continue
        ka, kb = a[0], b[0]
        ia, ib = tl.cmds[ka][2][2], tl.cmds[kb][2][2]
        if ia not in fixed_ix or ib not in fixed_ix:
            continue
        ta = tl.cmds[ka][0]
        eb = min(end[kb], nxt[kb]) if nxt[kb] is not None else end[kb]
        if nxt[ka] is not None and eb > nxt[ka]:
            continue
        if prev[kb] is not None and end[prev[kb]] > ta:
            continue
        half = sample_half[ia] and sample_half[ib]
        sound = (min(end[ka], nxt[ka]) if nxt[ka] is not None else max(end[ka], eb)) - ta
        cand.setdefault((ia, ib, half), []).append((ka, kb, eb - ta, sound))
    def mix_of(key):
        ia, ib, half = key
        f = lambda ix: samples[ix] if half or not sample_half[ix] else np.repeat(samples[ix], 2)
        xa, xb = np.asarray(f(ia), float), np.asarray(f(ib), float)
        m = np.zeros(max(len(xa), len(xb)))
        m[:len(xa)] += xa
        m[:len(xb)] += xb
        r = PCM_RATE / 2 if half else PCM_RATE
        n = min(len(m), int(max(u[3] for u in cand[key]) / RATE * r) + int(r * 0.01))
        if n < len(m):
            m = m[:n].copy()
            fd = int(r * 0.01)
            m[-fd:] *= np.linspace(1, 0, fd)
        return m
    order = sorted(cand, key=lambda key: -sum(u[2] for u in cand[key]) / max(1, len(mix_of(key))))
    budget, gone, made, saved = PREMIX_BYTES, set(), 0, 0.0
    for key in order:
        m = mix_of(key)
        hm = key[2]
        if not hm: m, hm = mix_rate(m)
        if len(m) > budget:
            continue
        budget -= len(m)
        samples.append(m); sample_ch.append(0); sample_half.append(hm)
        sample_inst.append(sample_inst[key[0]] + '+' + sample_inst[key[1]])
        _meta(len(samples) - 1, kind='premix', sub='premix', inst=sample_inst[-1], half=bool(hm), comps=_comps(key[0], key[1]))
        fixed_ix.add(len(samples) - 1)
        for ka, kb, dur, _ in cand[key]:
            t, q, c = tl.cmds[ka]
            tl.cmds[ka] = (t, q, ('pcm', (c[1] & ~7) | (4 if hm else 0), len(samples) - 1))
            gone.add(kb)
            saved += dur / RATE
        made += 1
    tl.cmds = [c for k, c in enumerate(tl.cmds) if k not in gone]
    vprint('PCM: %d drum pairs pre-mixed on channel 0 (%d hits, %.1f s of channel 1 freed, %d KB; PREMIX_SONGS)'
          % (made, len(gone), saved, (PREMIX_BYTES - budget) // 1024))
PCM_SAMPLES = dict.fromkeys(('FOOTSTEP', 'BREATH', 'KICK_DRUM', 'SNARE_ACOUSTIC', 'SNARE_ELECTRIC', 'TIMPANI',
                             'HIHAT_CLOSED', 'HIHAT_OPEN', 'CRASH_CYMBAL'), 1.0)
def _pcm_balance():
    p = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'pcm_balance.json')
    d = json.load(open(p, encoding='utf8')) if os.path.exists(p) else {}
    return {'base': d.get('base', {}), 'songs': d.get('songs', {})}
PCM_BALANCE = _pcm_balance()
def pcm_level(nm):
    return PCM_BALANCE['base'].get(nm, 1.0)
def pcm_scaled(name, nm, v):
    return min(127, max(1, v) * PCM_BALANCE['songs'].get(name, {}).get(nm, 1.0))
def pcm_vel(name, nm, v):
    v = pcm_scaled(name, nm, v)
    return min(PCM_VEL_LEVELS, key=lambda q: abs(math.log(q / v)))
PCM_CHANNEL = {'FOOTSTEP': 0, 'BREATH': 1, 'KICK_DRUM': 0, 'SNARE_ACOUSTIC': 0, 'SNARE_ELECTRIC': 0,
               'TIMPANI': 0, 'HIHAT_CLOSED': 1, 'HIHAT_OPEN': 1, 'CRASH_CYMBAL': 1}
PCM_MAX_FRAMES = {'CRASH_CYMBAL': 40, 'HIHAT_OPEN': 20}
SONG_PCM_MAX_FRAMES = {('battle_theme', 'CRASH_CYMBAL'): 600, ('decisive_battle', 'CRASH_CYMBAL'): 600}
PCM_SAMPLES.update(dict.fromkeys(('TOM_TOM', 'BONGO', 'WOOD_BLOCK', 'COWBELL', 'RIMSHOT', 'FINGER_SNAP', 'SHAKER',
                                   'SLEIGH_BELLS', 'RATCHET', 'CHOCOBO_1', 'CHOCOBO_2', 'CHOCOBO_3', 'LAUGH',
                                   'DEVIL_SFX_1', 'DEVIL_SFX_2'), 1.0))
PCM_CHANNEL.update({'TOM_TOM': 0, 'BONGO': 0, 'WOOD_BLOCK': 0, 'COWBELL': 0, 'RIMSHOT': 0, 'FINGER_SNAP': 0,
                    'SHAKER': 1, 'SLEIGH_BELLS': 1, 'RATCHET': 1, 'CHOCOBO_1': 1, 'CHOCOBO_2': 1, 'CHOCOBO_3': 1,
                    'LAUGH': 1, 'DEVIL_SFX_1': 1, 'DEVIL_SFX_2': 1})
PCM_MAX_FRAMES.update({'BONGO': 15, 'COWBELL': 5, 'RIMSHOT': 5, 'FINGER_SNAP': 5,
                       'SLEIGH_BELLS': 20})
PCM_KEYOFF = {'TOM_TOM', 'WOOD_BLOCK', 'SHAKER'}
PCM_LOOP = {'CRASH_CYMBAL': (0x0a8c, 14), 'BONGO': (0x08dc, 19)}
PCM_SAMPLES['JEWS_HARP'] = 1.0
PCM_CHANNEL['JEWS_HARP'] = 0
PCM_VOICE = {'VOICE_BARITONE', 'VOICE_ALTO', 'VOICE_TENOR', 'CROWD_NOISE'}
VOICE_LOOP_MAX = {'CROWD_NOISE': 0.6}
VOICE_COPY_GAP = 4
VOICE_TAIL = 0.48
VOICE_TAIL_FADE = 0.03
VOICE_RELEASE = os.environ.get('VOICE_RELEASE', '1') == '1'
VOICE_TAIL_CURVE = [(0.0, 0.0), (0.04, -7.4), (0.12, -10.7), (0.2, -13.8), (0.32, -19.2), (0.48, -31.0)]
VOICE_LPF_TAPS, VOICE_LPF_CUT = 63, 0.9
VIB_PEAK_CENTS = 18.5
VOICE_HEAD = 128
VOICE_D = 12 * math.log2(256 / 255)
PCM_SAMPLES['VOICE_BARITONE'] = 1.0
PCM_CHANNEL['VOICE_BARITONE'] = 0
PCM_LOOP['VOICE_BARITONE'] = (0x0477, 0)
PCM_MAX_FRAMES['VOICE_BARITONE'] = 60
for _nm, _ls in (('VOICE_ALTO', 0x0213), ('VOICE_TENOR', 0x001B), ('CROWD_NOISE', 0x0012)):
    PCM_SAMPLES[_nm] = 1.0
    PCM_CHANNEL[_nm] = 0
    PCM_LOOP[_nm] = (_ls, 0)
    PCM_MAX_FRAMES[_nm] = 120
PCM_PITCHED |= PCM_VOICE
ADSR_PERIOD = [0, 2048, 1536, 1280, 1024, 768, 640, 512, 384, 320, 256, 192, 160, 128, 96, 80, 64, 48, 40, 32,
               24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 1]
USE_PSG = False
PSG_VOICES = (0, 1)
_pc = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'psg_calib.json')
PSG_CALIB = json.load(open(_pc)) if os.path.exists(_pc) else {}
SAMPLE_ADSR = {n: tuple(map(int, a)) for *a, n in re.findall(r'adsr\s+(\d+),(\d+),(\d+),(\d+)\s*;\s*(\w+)',
               open(os.path.join(DISASM, 'src/sound/sample_brr.asm')).read().split('SampleADSR:')[1])}
SAMPLE_ADSR.update({'WAVE_%d' % w: (15, 7, 7, 0) for w in range(8)})
PSG_ENV = {'PIANO': (0, 5, 6, 8), 'STRINGS': (10, 0, 0, 12), 'OBOE': (4, 0, 0, 6),
           'HARP': (0, 6, 9, 10), 'PIZZ_BASS': (0, 4, 8, 4)}
def note_freq(key):
    return 440.0 * 2 ** ((key - 69) / 12)
FM_KEY_OCT = 12
def psg_freq(key):

    return note_freq(key - FM_KEY_OCT)
FNUM_TOP = 0x7C0
def fm_block_fnum(freq):
    fnum = freq * 144 * 2 ** 20 / FM_CLOCK
    block = 0
    while fnum >= FNUM_TOP and block < 7:
        fnum /= 2
        block += 1
    while block > 0 and fnum < FNUM_TOP / 2:
        fnum *= 2
        block -= 1
    return block, min(0x7ff, int(round(fnum)))
def note_vol(pts, t):
    k = bisect.bisect_right(pts, (t, 1 << 30)) - 1
    if k < 0:
        return pts[0][1]
    t0, v0 = pts[k]
    if k + 1 < len(pts) and pts[k + 1][0] > t0:
        t1, v1 = pts[k + 1]
        return int(round(v0 + (v1 - v0) * (t - t0) / (t1 - t0)))
    return v0
def ff6_level(v, master, pan):
    y = ((v & 0x7f) * 0xFF >> 8) * master >> 8
    p = min(255, (pan & 0x7f) * 2)
    return math.hypot(y * (255 - p) >> 8, y * p >> 8)

PAN_SPLIT = 24

SONG_PAN_SPLIT = {'shadow': 16, 'mog': 16, 'prelude': 45, 'returners': 16, 'kefka': 17, 'coin_song': 16,
                  'victory_fanfare': 16, 'dark_world': 16, 'mt_kolts': 20, 'the_unforgiven': 16}
_ps = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'pan_split.json')
if os.path.exists(_ps):
    SONG_PAN_SPLIT.update(json.load(open(_ps))['songs'])
def pan_lr(pan, split=PAN_SPLIT):
    p = pan & 0x7f
    return 0x80 if p <= 64 - split else 0x40 if p >= 64 + split else 0xC0

def vol_att(vol):
    if vol <= 0:
        return 127
    return int(round(-20 * math.log10(vol / 127) / 0.75))
class Timeline:
    def __init__(self):
        self.cmds = []
        self.t = 0
    def put(self, *cmd):
        self.cmds.append((self.t, len(self.cmds), cmd))
    def ym(self, port, reg, val):
        self.put('ym', port, reg, val & 0xff)
    def psg(self, val):
        self.put('psg', val & 0xff)
    def sorted(self):
        return [(t, c) for t, _, c in sorted(self.cmds)]
def vgm_file(tl, samples, loop_t, end_t):
    out, now, loop_off = bytearray(), 0, None
    halves = {c[2] for _, c in tl.sorted() if c[0] == 'pcm' and c[1] & 4}
    samples = [bytes(b for b in s for _ in (0, 1)) if k in halves else s for k, s in enumerate(samples)]
    addr = [sum(len(s) for s in samples[:k]) for k in range(len(samples))]
    if samples:
        block = b''.join(samples)
        out += b'\x67\x66\x00' + struct.pack('<I', len(block)) + block
        out += bytes([0x90, 0x00, 0x02, 0x00, 0x2A, 0x91, 0x00, 0x00, 0x01, 0x00])
        out += b'\x92\x00' + struct.pack('<I', PCM_RATE)
    def wait(to):
        nonlocal now
        n = to - now
        while n > 0:
            k = min(n, 65535)
            out.extend(b'\x61' + struct.pack('<H', k))
            n -= k
        now = max(now, to)
    for t, c in tl.sorted():
        if loop_off is None and loop_t is not None and t >= loop_t:
            wait(loop_t)
            loop_off = len(out)
        wait(t)
        if c[0] == 'ym':
            out.extend(bytes([0x52 + c[1], c[2], c[3]]))
        elif c[0] == 'psg':
            out.extend(bytes([0x50, c[1]]))
        elif c[0] == 'pcm':
            k = c[2]
            out.extend(b'\x93\x00' + struct.pack('<I', addr[k]) + b'\x01' + struct.pack('<I', len(samples[k])))
    wait(end_t)
    if loop_off is None:
        loop_off = len(out)
    data = bytes(out) + b'\x66'
    h = bytearray(0x100)
    h[0:4] = b'Vgm '
    struct.pack_into('<I', h, 0x04, 0x100 + len(data) - 4)
    struct.pack_into('<I', h, 0x08, 0x160)
    struct.pack_into('<I', h, 0x0C, PSG_CLOCK)
    struct.pack_into('<I', h, 0x18, end_t)
    if loop_t is not None:
        struct.pack_into('<I', h, 0x1C, 0x100 + loop_off - 0x1C)
        struct.pack_into('<I', h, 0x20, end_t - loop_t)
    struct.pack_into('<I', h, 0x24, 60)
    struct.pack_into('<H', h, 0x28, 0x0009)
    h[0x2A] = 16
    struct.pack_into('<I', h, 0x2C, FM_CLOCK)
    struct.pack_into('<I', h, 0x34, 0x100 - 0x34)
    return bytes(h) + data
def fold_freq(cmds):
    items = []
    for c in cmds:
        if c[0] >> 4 == 0xE:
            port = (c[0] >> 3) & 1
            items += [('w', port, c[1 + 2 * j], c[2 + 2 * j]) for j in range((c[0] & 7) + 1)]
        else:
            items.append(('c', c))
    out, k = [], 0
    while k < len(items):
        it = items[k]
        if (it[0] == 'w' and 0xA4 <= it[2] <= 0xA6 and k + 1 < len(items) and items[k + 1][0] == 'w'
                and items[k + 1][1] == it[1] and items[k + 1][2] == it[2] - 4):
            port, ch = it[1], it[2] - 0xA4
            f14, kc = (it[3] & 0x3f) << 8 | items[k + 1][3], 0x40 | port << 2 | ch
            if out and out[-1] == ('c', bytes([kc])):
                out.pop(); f14 |= 0x4000
            if k + 2 < len(items) and items[k + 2] == ('c', bytes([kc | 8])):
                f14 |= 0x8000; k += 1
            out.append(('c', bytes([0x30 | port << 2 | ch]) + struct.pack('>H', f14)))
            k += 2
        else:
            out.append(it); k += 1
    res, regs = [], []
    def flush():
        while regs:
            port, run = regs[0][0], []
            while regs and regs[0][0] == port and len(run) < 8:
                run.append(regs.pop(0))
            res.append(bytes([0xE0 | port << 3 | (len(run) - 1)]) + bytes(b for _, r, v in run for b in (r, v)))
    for it in out:
        if it[0] == 'w': regs.append(it[1:])
        else: flush(); res.append(it[1])
    flush()
    return res
def xgm_file(tl, samples, loop_t, end_t):
    frame = lambda t: int(t / FRAME + 0.5)
    loop_f, end_f = (frame(loop_t) if loop_t is not None else -1), frame(end_t)
    sdat, sid = bytearray(), []
    for s in samples:
        sid.append(len(sdat) // 256)
        d = bytes((b - 128) & 0xff for b in s)
        sdat += d + bytes(-len(d) % 256)
    sid.append(len(sdat) // 256)
    assert len(sid) <= 124
    by_frame = {}
    last0 = None
    for t, c in tl.sorted():
        if c[0] == 'pcm' and c[1] & 3 == 0:
            last0 = (t, c)
        elif c[0] == 'prel':
            if last0 is None or len(last0[1]) < 7 or last0[1][4] != 'loop' or tuple(last0[1][5:7]) != c[2]:
                continue
            last0 = None
        by_frame.setdefault(min(frame(t), end_f - 1), []).append(c)
    def fm_wait(out, n):
        while n > 0:
            if n <= 15:
                out.append(n - 1)
                n = 0
            else:
                k = min(n, 271)
                out += bytes([0x0F, k - 16])
                n -= k
    def psg_wait(out, n):
        while n > 0:
            if n <= 14:
                out.append(n - 1)
                n = 0
            else:
                k = min(n, 270)
                out += bytes([0x0E, k - 15])
                n -= k
    fm, psg = bytearray(), bytearray()
    fm_loop = psg_loop = None
    fm_idle = psg_idle = 0
    latch = None
    held = lambda reg: (0x30 <= reg <= 0x9F or 0xB0 <= reg <= 0xB6) and reg & 3 != 3
    at_end = {(c[1], c[2]): c[3] for f in sorted(by_frame) for c in by_frame[f] if c[0] == 'ym' and held(c[2])}
    last = {(port, r): 0 for port in (0, 1) for r in range(0x90, 0x9F) if r & 3 != 3}
    for f in range(end_f):
        if f == loop_f:
            fm_wait(fm, fm_idle); psg_wait(psg, psg_idle)
            fm_idle = psg_idle = 0
            fm_loop, psg_loop = len(fm), len(psg)
            last = {k: v for k, v in last.items() if at_end.get(k, v) == v}
        cmds, later = [], {}
        for c in reversed(by_frame.get(f, [])):
            if c[0] == 'ym' and c[2] == 0x28:
                later[c[3] & 7] = set()
            elif c[0] == 'ym' and held(c[2]):
                seen = later.setdefault(c[1] << 2 | c[2] & 3, set())
                if c[2] in seen:
                    continue
                seen.add(c[2])
            cmds.append(c)
        cmds.reverse()
        fmc, psgc = [], bytearray()
        regs = []
        def flush():
            while regs:
                port = regs[0][0]
                run = []
                while regs and regs[0][0] == port and len(run) < 8:
                    run.append(regs.pop(0))
                fmc.append(bytes([0xE0 | port << 3 | (len(run) - 1)]) + bytes(b for _, r, v in run for b in (r, v)))
        for c in cmds:
            if c[0] == 'ym':
                _, port, reg, val = c
                if held(reg):
                    if last.get((port, reg)) == val:
                        continue
                    last[(port, reg)] = val
                if port == 0 and reg == 0x28:
                    flush()
                    ch = val & 7
                    fmc.append(bytes([0x40 | (8 if val & 0xF0 else 0) | (4 if ch & 4 else 0) | (ch & 3)]))
                elif port == 0 and reg == 0x2B:
                    flush()
                    fmc.append(bytes([0xFC if val & 0x80 else 0xFD]))
                elif port == 0 and reg == 0x22:
                    flush()
                    fmc.append(bytes([0xF9, val]))
                elif port == 0 and reg == 0x27:
                    flush()
                    fmc.append(bytes([0xFA if val & 0x40 else 0xFB]))
                elif 0x40 <= reg < 0x50 and reg & 3 != 3:
                    flush()
                    fmc.append(bytes([0x90 | reg & 0xF, val << 1 & 0xFE | port]))
                else:
                    regs.append((port, reg, val))
            elif c[0] == 'ntab':
                flush()
                assert c[1] == 0 or 0x80 <= c[1] < 256, c
                fmc.append(bytes([0x60, c[1]]))
            elif c[0] == 'prel':
                flush()
                assert 0 < c[1] < 32768, c
                fmc.append(bytes([0x61, c[1] & 255, c[1] >> 8]))
            elif c[0] == 'pstep':
                flush()
                assert 0 < c[1] < 256, c
                fmc.append(bytes([0x65, c[1]]))
            elif c[0] == 'pcm' and len(c) > 4 and c[4] == 'loop':
                flush()
                assert c[1] in (0, 4) and 0 < c[3] < 256 and 0 < c[6] < 65536 and c[5] < 65536, c
                fmc.append(bytes([0x66, c[3], c[5] & 255, c[5] >> 8, c[6] & 255, c[6] >> 8, c[2] + 1]))
            elif c[0] == 'pcm' and len(c) > 3:
                flush()
                sm = c[5:] == ('smooth',)
                assert c[1] == (0 if sm else 4) and 0 < c[3] < 256 and 0 < c[4] < 256, c
                fmc.append(bytes([0x67 if sm else 0x64, c[3], c[4], c[2] + 1]))
            elif c[0] == 'pcm':
                flush()
                fmc.append(bytes([0x10 | c[1], c[2] + 1]))
            else:
                b = c[1]
                if b & 0x80 and b & 0x10:
                    psgc.append(0x80 + ((b >> 5) & 3) * 0x10 | (b & 15))
                elif b & 0xE0 == 0xE0:
                    psgc += bytes([0x2C, (b & 15) * 0x11])
                elif b & 0x80:
                    latch = b
                else:
                    ch = (latch >> 5) & 3
                    tone = (b & 0x3f) << 4 | (latch & 15)
                    psgc += bytes([0x20 | ch << 2 | tone >> 8, tone & 0xff])
        flush()
        fmc = fold_freq(fmc)
        if fmc:
            fm_wait(fm, fm_idle)
            size = 0
            for com in fmc:
                if size + len(com) > 220:
                    fm.append(0xF0)
                    size = 0
                fm += com
                size += len(com)
            fm_idle = 0
        if psgc:
            psg_wait(psg, psg_idle); psg += psgc; psg_idle = 0
        fm_idle += 1
        psg_idle += 1
    fm_wait(fm, fm_idle)
    psg_wait(psg, psg_idle)
    fm += b'\xFF' + struct.pack('<I', fm_loop if fm_loop is not None else 0xFFFFFF)[:3]
    psg += b'\x0F' + struct.pack('<I', psg_loop if psg_loop is not None else 0xFFFFFF)[:3]
    fm += bytes(-len(fm) % 256)
    psg += bytes(-len(psg) % 256)
    h = bytearray(b'XGM2\x10\x00')
    h += struct.pack('<HHH', len(sdat) // 256, len(fm) // 256, len(psg) // 256)
    table = b''.join(struct.pack('<H', a) for a in sid)
    h += table + b'\xff' * (248 - len(table))
    return bytes(h) + bytes(sdat) + bytes(fm) + bytes(psg)
LOOP_KEYON = os.environ.get('LOOP_KEYON', '1') != '0'
KEEP_GAP = 4
TAIL_RR = 11
FAST_RR = 13
class FM:
    def __init__(self, tl, ch):
        self.tl, self.ch = tl, ch
        self.port, self.c = ch // 3, ch % 3
        self.patch = self.vol = None
        self.on = self.slur = False
        self.pms = 0
        self.owner = None
        self.ops = None
        self.fast_rr = False
        self.lr = None
    def reg(self, base, slot, val):
        self.tl.ym(self.port, base + (0, 8, 4, 12)[slot] + self.c, val)
    def set_patch(self, name, vol, attack=None, release=None, note_ms=None):
        alg, fb, ops = PATCHES[name]
        key = name
        if attack not in (None, False):
            ar = snes_attack_ar(attack, note_ms)
            ops = [op[:4] + (min(op[4], ar),) + op[5:] if k in CARRIERS[alg] else op for k, op in enumerate(ops)]
            key = (key, 'a', ar)
        if release is not None:
            d2r = snes_sr_d2r(release)
            ops = [op[:6] + (d2r, max(op[7], 12)) + op[8:] if k in CARRIERS[alg] else op for k, op in enumerate(ops)]
            key = (key, 'r', d2r)
        elif attack is not False and _base(name) in SAMPLE_SR and name not in KEEP_ENVELOPE:
            d2r = snes_sr_d2r(SAMPLE_SR[_base(name)])
            ops = [op[:6] + (d2r,) + op[7:] if k in CARRIERS[alg] else op for k, op in enumerate(ops)]
            key = (key, 'h', d2r)
        floor = attack_floor(note_ms) if attack is not False else None
        if floor and any(op[4] < floor for k, op in enumerate(ops) if k in CARRIERS[alg]):
            ops = [op[:4] + (max(op[4], floor),) + op[5:] if k in CARRIERS[alg] else op for k, op in enumerate(ops)]
            key = (key, 'f', floor)
        name = key
        self.ops = (alg, ops)
        if self.patch != name:
            for s, (dt, mul, tl, ks, ar, dr, sr, rr, sl) in enumerate(ops):
                self.reg(0x30, s, dt << 4 | mul)
                self.reg(0x50, s, ks << 6 | ar)
                self.reg(0x60, s, dr)
                self.reg(0x70, s, sr)
                self.reg(0x80, s, sl << 4 | rr)
                self.reg(0x90, s, 0)
            self.tl.ym(self.port, 0xB0 + self.c, fb << 3 | alg)
            self.tl.ym(self.port, 0xB4 + self.c, 0xC0 if self.lr is None else self.lr)
            self.patch, self.vol, self.pms = name, None, 0
            self.fast_rr = False
        if vol != self.vol:
            att = vol_att(vol)
            for s, op in enumerate(ops):
                self.reg(0x40, s, min(127, op[2] + (att if s in CARRIERS[alg] else 0)))
            self.vol = vol
    def set_vol(self, vol):

        if vol != self.vol and self.ops:
            alg, ops = self.ops
            att = vol_att(vol)
            for s, op in enumerate(ops):
                if s in CARRIERS[alg]:
                    self.reg(0x40, s, min(127, op[2] + att))
            self.vol = vol
    def release_fast(self):
        self._rr(True)
    def release_own(self):
        self._rr(False)
    def release_long(self):
        alg, ops = self.ops
        slow = [s for s in CARRIERS[alg] if ops[s][7] < END_RR]
        for s in slow:
            self.reg(0x80, s, ops[s][8] << 4 | END_RR)
        if slow: self.patch = None
    def _rr(self, fast):
        if self.ops is None or self.fast_rr == fast:
            return
        alg, ops = self.ops
        for s, op in enumerate(ops):
            if s in CARRIERS[alg] and op[7] < TAIL_RR:
                self.reg(0x80, s, op[8] << 4 | (FAST_RR if fast else op[7]))
        self.fast_rr = fast
    def end_release(self):
        alg, ops = self.ops
        for s, op in enumerate(ops):
            if s in CARRIERS[alg]:
                self.reg(0x80, s, op[8] << 4 | END_RR)
        self.patch = None
    def lfo(self, pms):
        if pms != self.pms:
            self.tl.ym(self.port, 0xB4 + self.c, (0xC0 if self.lr is None else self.lr) | pms)
            self.pms = pms
    def pan(self, lr):
        if lr != self.lr:
            self.lr = lr
            self.tl.ym(self.port, 0xB4 + self.c, lr | (self.pms or 0))
    def freq(self, f):
        block, fnum = fm_block_fnum(f)
        self.tl.ym(self.port, 0xA4 + self.c, block << 3 | fnum >> 8)
        self.tl.ym(self.port, 0xA0 + self.c, fnum & 0xff)
    def key(self, on):
        self.tl.ym(0, 0x28, (0xF0 if on else 0) | self.port << 2 | self.c)
        self.on = on
def fm_map(chans, inst, nfm):

    spans = {}
    for i, notes in enumerate(chans):
        fm = [n for n in notes if inst[n.prog] in PATCHES]
        if fm:
            spans[i] = [(n.tick, n.tick + n.dur) for n in fm]
    def overlap(a, b):
        return any(s1 < e2 and s2 < e1 for s1, e1 in a for s2, e2 in b)
    pad = lambda i: all(inst[n.prog] == 'STRINGS' for n in chans[i] if inst[n.prog] in PATCHES)
    out, used = {}, []
    for i in sorted(spans, key=lambda i: (pad(i), -len(spans[i]))):
        for k, owners in enumerate(used):
            if not any(overlap(spans[i], spans[j]) for j in owners):
                owners.append(i)
                out[i] = k
                break
        else:
            if len(used) < nfm:
                used.append([i])
                out[i] = len(used) - 1
            else:
                out[i] = None

    if nfm == 6 and len(used) == 6:
        busy = [sum(e - s for j in owners for s, e in spans[j]) for owners in used]
        k = busy.index(min(busy))
        swap = {k: 5, 5: k}
        out = {i: (swap.get(v, v) if v is not None else None) for i, v in out.items()}
    return out
_brr_cache = {}
_dsp_cache = {}
def voice_phrase(tl, phrase, inst, at, name, pitch_top, index, samples, sample_ch, sample_half, sample_inst,
                 pitch_len, voice_loop, nxt):
    nm = inst[phrase[0].prog]
    base = min(b for b in pitch_top[nm] if b >= max(n.key for n in phrase))
    pv = getattr(phrase[0], 'pcm_vol', phrase[0].vol)
    vol = pcm_vel(name, nm, pv)
    attack = phrase[0].attack
    ik = (nm, base, vol, 'loop', attack)
    if ik not in index:
        pcm, (end, ln) = voice_copy(nm, base, pcm_level(nm) * vol / 127, attack)
        voice_loop[len(samples)] = (end, ln)

        if VOICE_RELEASE:
            env = np.concatenate([np.ones(VOICE_HEAD), voice_tail(name)])
            tail = np.tile(pcm[end - ln:end], -(-len(env) // ln))[:len(env)] * env
            x = np.concatenate([pcm[:end], tail, np.zeros(2 * PITCH_PAD)])
            pitch_len[len(samples)] = end + len(tail)
        else:
            x = np.concatenate([pcm, np.zeros(2 * PITCH_PAD)])
            pitch_len[len(samples)] = len(pcm)
        index[ik] = len(samples)
        samples.append(x)
        sample_ch.append(0); sample_half.append(False); sample_inst.append(nm)
        _meta(len(samples) - 1, kind='voice', sub='loop', inst=nm, key=base, level=vol, frames=len(x), half=False, pitched=True)
    k = index[ik]
    stepof = lambda key: max(1, min(255, round(256 * 2 ** ((key - base - VOICE_D) / 12))))
    last = None
    sched = []
    for i, n in enumerate(phrase):
        st = stepof(n.key)
        tl.t = at(n.tick)
        if i == 0:
            tl.put('pcm', 0, k, st, 'loop', *voice_loop[k])
            sched.append((tl.t, st))
        elif st != last:
            tl.put('pstep', st)
            sched.append((tl.t, st))
        last = st
        if n.vib:
            d, rate, depth = n.vib
            amp = (depth & 0x3f) + 1
            peak = VIB_PEAK_CENTS * amp / 48
            sign = {0: 1, 1: 1, 2: -1}.get(depth >> 6)
            period = rate * 2 * 0.004875
            t0, t1 = at(n.tick + d), at(n.tick + n.dur)
            f = 1
            while t0 + f * FRAME < t1 and period > 0:
                ph = (f * FRAME / RATE / period) % 1.0
                tri = 4 * ph if ph < 0.25 else 2 - 4 * ph if ph < 0.75 else 4 * ph - 4
                c = peak * (tri if sign is None else sign * (tri + 1) / 2)
                st = stepof(n.key + c / 100)
                if st != last:
                    tl.t = int(t0 + f * FRAME)
                    tl.put('pstep', st)
                    sched.append((tl.t, st))
                    last = st
                f += 1
    n = phrase[-1]
    if nxt is None or nxt.tick > n.tick + n.dur + 2:
        if VOICE_RELEASE:
            sched.sort()
            tl.t = voice_release(sched, at(n.tick + n.dur), *voice_loop[k])
            tl.put('prel', pitch_len[k] - voice_loop[k][0] + 64, tuple(voice_loop[k]))
            return
        rk = (nm + '#stop', base, vol)
        if rk not in index:
            end, ln = voice_loop[k]
            lp = samples[k][end - ln:end]
            env = voice_tail(name)
            r = np.tile(lp, -(-len(env) // ln))[:len(env)] * env
            pitch_len[len(samples)] = len(r)
            index[rk] = len(samples)
            samples.append(np.concatenate([r, np.zeros(2 * PITCH_PAD)]))
            sample_ch.append(0); sample_half.append(False); sample_inst.append(nm)
            _meta(len(samples) - 1, kind='voice', sub='stop', inst=nm, key=base, level=vol, frames=len(r), half=False, pitched=True)
        tl.t = at(n.tick + n.dur)
        tl.put('pcm', 0, index[rk], last, pitch_len_arg(-(-pitch_len[index[rk]] * 256 // (64 * last)), False), 'smooth')
def voice_release(sched, t_end, end, ln):
    r = PCM_RATE / RATE
    sched = sched + [(float('inf'), sched[-1][1])]
    def pos(t):
        p = 0.0
        for (a, st), (b, _) in zip(sched, sched[1:]):
            if t <= a: break
            p += (min(t, b) - a) * r * st / 256
        return p
    def when(p):
        q = 0.0
        for (a, st), (b, _) in zip(sched, sched[1:]):
            d = (b - a) * r * st / 256
            if q + d >= p: return a + (p - q) / (r * st / 256)
            q += d
    m = max(0, round((pos(t_end) - end) / ln))
    c = when(end + m * ln)
    if m > 0 and abs(when(end + (m - 1) * ln) - t_end) < abs(c - t_end):
        m -= 1; c = when(end + m * ln)
    half = (c - when(end + m * ln - ln / 2)) if m > 0 or end > ln / 2 else c - sched[0][0]
    return int(max(sched[0][0] + FRAME, c - half))
def song_echo(name):
    src = open(mml_path(name), encoding='utf8').read()
    v, b = re.search(r'%v(\d+)', src), re.search(r'%b\d+,(\d+)', src)
    return (int(v.group(1)) >> 1 if v else 0, int(b.group(1)) if b else 0)
def voice_tail(name):
    r = PCM_RATE
    t = np.arange(int(r * VOICE_TAIL)) / r
    ct, cd = zip(*VOICE_TAIL_CURVE)
    env = 10 ** (np.interp(t, ct, cd) / 20)
    fade = int(r * VOICE_TAIL_FADE)
    env[-fade:] *= np.linspace(1, 0, fade)
    return env
def half_rate_lpf(taps=VOICE_LPF_TAPS, cut=VOICE_LPF_CUT):
    n = np.arange(taps) - (taps - 1) / 2
    h = np.sinc(n * cut / 2) * np.blackman(taps)
    return h / h.sum()
def voice_copy(nm, key, gain, attack=None):
    kc = key + VOICE_D
    x = sample_pcm(nm, kc) * gain
    mult = _brr_cache[nm][0]
    pitch = int(round(mult * 2 ** ((kc - PCM_REF_KEY) / 12) * 4096))
    raw = os.path.getsize(os.path.join(DISASM, 'assets/sound/sample_brr', nm.lower() + '.brr')) - 2
    lp = PCM_LOOP[nm][0]
    per = lambda nbytes: nbytes // 9 * 16 * 4096 / pitch / 32000 * PCM_RATE
    P = per(raw - lp)
    cap = VOICE_LOOP_MAX.get(nm)
    if cap and P > cap * PCM_RATE:
        a0 = int(math.ceil(per(lp))) + 256
        N = int(cap * PCM_RATE)
        assert a0 + N < len(x), (nm, key, a0, N, len(x))
        loop = x[a0:a0 + N].copy()
        F = min(N // 4, a0 - 1, int(0.05 * PCM_RATE))
        w = np.linspace(0, 1, F)
        loop[-F:] = loop[-F:] * (1 - w) + x[a0 - F:a0] * w
        P = N
    else:
        a0 = int(math.ceil(per(lp) + P))
        N = int(round(P))
        assert a0 + 2 * P + 2 < len(x), (nm, key, a0, P, len(x))
        loop = np.interp(a0 + np.arange(N) * P / N, np.arange(len(x)), x)
    if attack is not None and SNES_ATTACK_MS[attack & 15]:
        m = min(a0, int(SNES_ATTACK_MS[attack & 15] / 1000 * PCM_RATE))
        x = x.copy(); x[:m] *= np.linspace(0, 1, m)
    return np.concatenate([x[:a0], loop, loop[:VOICE_HEAD]]), (a0 + N, N)
def pitch_len_arg(blocks, long_ok):
    if -(-blocks // 2) <= 255 or not long_ok:
        return min(255, -(-blocks // 2))
    return 0x80 | min(127, -(-blocks // 16))
def sample_pcm(name, key):
    if name not in _brr_cache:
        raw = open(os.path.join(DISASM, 'assets/sound/sample_brr', name.lower() + '.brr'), 'rb').read()[2:]
        src = open(os.path.join(DISASM, 'src/sound/sample_brr.asm')).read()
        m = re.search(r'\.byte\s+\$([0-9a-f]{2}),\$([0-9a-f]{2})\s*;\s*%s\b' % name,
                      src.split('SampleFreqMult:')[1])
        v = int(m.group(1) + m.group(2), 16)
        mult = 1 + (v - 65536 if v >= 32768 else v) / 65536
        dec = np.array(decode_brr(raw), np.int64)
        lp = None
        if name in PCM_LOOP:
            dec, lp = decode_looped(raw, PCM_LOOP[name][0])
            dec = np.array(dec, np.int64)
        _brr_cache[name] = (mult, dec, lp)
    mult, dec, lp = _brr_cache[name]
    if (name, key) not in _dsp_cache:
        pitch = int(round(mult * 2 ** ((key - PCM_REF_KEY) / 12) * 4096))
        peak = max(1, np.abs(dec).max())
        src = dec
        if lp is not None:
            sec = PCM_MAX_FRAMES.get(name, 180) / 60 + 0.05
            need = int(sec * 32000 * min(0x3fff, pitch) / 4096) + 8
            reps = max(0, -(-(need - len(dec)) // (len(dec) - lp)))
            src = np.concatenate([dec] + [dec[lp:]] * reps)[:max(need, len(dec))]
        dry = snesdsp.gaussian_voice(src, pitch)
        if lp is not None:
            sr = PCM_LOOP[name][1]
            env, e = np.empty(len(dry)), 0x7ff
            if not sr: env[:] = e
            for k in range(0, len(dry) if sr else 0, ADSR_PERIOD[sr] if sr else 1):
                env[k:k + ADSR_PERIOD[sr]] = e
                e = max(0, e - ((e - 1) >> 8) - 1)
            dry = dry * env / 0x7ff
        _dsp_cache[name, key] = snesdsp.resample(dry * 16384 / peak, 32000, PCM_RATE)
    return _dsp_cache[name, key].copy()
def psg_period(key):
    n = PSG_CLOCK / (32 * psg_freq(key))
    while n > 1023:
        n /= 2
    return max(1, int(round(n)))
_env = {}
def psg_env(nm, n, frames):
    import sfx_render as R
    a, d, sl, sr = SAMPLE_ADSR.get(_base(nm), (15, 7, 7, 0))
    if n.attack is not None: a = n.attack & 15
    if n.release is not None: sr = n.release & 31
    a1, a2 = 0x80 | (d & 7) << 4 | (a & 15), (sl & 7) << 5 | (sr & 31)
    if (a1, a2, frames) in _env: return list(_env[a1, a2, frames])
    v = R.Voice(); v.key_on(None)
    out, counter, per = [], 0, R.DSP_RATE / 60
    for f in range(frames + 8):
        if f == frames: v.mode = 'release'
        for _ in range(int(round(per * (f + 1))) - int(round(per * f))):
            counter += 1
            R.adsr(v, a1, a2, counter)
        out.append(20 * math.log10(v.env / 0x7ff) if v.env > 0 else -99.0)
        if f >= frames and v.env == 0: break
    _env[a1, a2, frames] = out
    return list(out)

ONSET = (0.02, 0.17)
_curve = {}
def psg_curve(nm, key, frames):
    b = _base(nm)
    if b.startswith('WAVE_') or b == 'SINE':
        return [0.0] * frames
    secs = frames / 60 + 0.05
    c = _curve.get((b, key))
    if c is None or len(c) < frames:
        path = os.path.join(DISASM, 'assets/sound/sample_brr', b.lower() + '.brr')
        if not os.path.exists(path):
            return [0.0] * frames
        raw = open(path, 'rb').read()[2:]
        src = open(os.path.join(DISASM, 'src/sound/sample_brr.asm')).read()
        m = re.search(r'\.byte\s+\$([0-9a-f]{2}),\$([0-9a-f]{2})\s*;\s*%s\b' % b, src.split('SampleFreqMult:')[1])
        v = int(m.group(1) + m.group(2), 16)
        mult = 1 + (v - 65536 if v >= 32768 else v) / 65536
        dec = list(decode_brr(raw))
        if raw[(len(dec) // 16 - 1) * 9] & 2:
            lpw = re.search(r'\.word\s+\$([0-9a-f]{4})\s*;\s*%s\b' % b, src.split('SampleLoopStart:')[1])
            dec, lp = decode_looped(raw, int(lpw.group(1), 16))
        else:
            lp = None
        pitch = min(0x3fff, int(round(mult * 2 ** ((key - PCM_REF_KEY) / 12) * 4096)))
        need = int(max(secs, 0.5) * 32000 * pitch / 4096) + 8
        dec = np.array(dec, np.int64)
        if lp is not None and need > len(dec):
            dec = np.concatenate([dec] + [dec[lp:]] * (-(-(need - len(dec)) // (len(dec) - lp))))
        y = snesdsp.gaussian_voice(dec, pitch)
        hop = 32000 / 60
        pw = lambda a, b2: float(np.mean(y[int(a):int(b2)] ** 2)) if int(b2) > int(a) else 0.0
        ref = max(pw(ONSET[0] * 32000, ONSET[1] * 32000), 1e-12)
        c = [10 * math.log10(max(pw(f * hop, (f + 1) * hop), 1e-12) / ref) for f in range(int(len(y) / hop))]
        _curve[b, key] = c
    return (c + [-99.0] * frames)[:frames]
def psg_onset_db(nm, n):
    k0, k1 = int(ONSET[0] * 60), int(ONSET[1] * 60)
    env, cur = psg_env(nm, n, k1 + 4), psg_curve(nm, n.key, k1 + 4)
    p = [10 ** ((env[k] + cur[k]) / 10) for k in range(k0, k1)]
    return -10 * math.log10(max(sum(p) / len(p), 1e-12))

def psg_note_writes(tl, voice, t, key, fm_vol, nm, n, frames, cut=None):
    per = psg_period(key)
    base = PSG_CALIB.get(_base(nm), PSG_CALIB.get(nm))
    if base is None:
        return False

    db0 = -vol_att(max(1, int(fm_vol))) * 0.75 - base + psg_onset_db(nm, n)
    tl.t = t
    tl.psg(0x80 | voice << 5 | (per & 15))
    tl.psg(per >> 4)
    prev = None
    cur = psg_curve(nm, n.key, frames + 8)
    for k, e in enumerate(psg_env(nm, n, frames)):
        if cut is not None and t + k * FRAME >= cut:
            return True
        e += cur[k]
        att = 15 if e < -60 else min(15, max(0, int(round(-(db0 + e) / 2))))
        if att != prev:
            tl.t = int(t + k * FRAME)
            tl.psg(0x90 | voice << 5 | att)
            prev = att
    if prev != 15 and (cut is None or t + (k + 1) * FRAME < cut):
        tl.t = int(t + (k + 1) * FRAME)
        tl.psg(0x90 | voice << 5 | 15)
    return True

DECAYING = {'XYLOPHONE', 'PIANO', 'HARP', 'GUITAR_NYLON', 'MANDOLIN', 'BANJO', 'MUSIC_BOX', 'BELL', 'PIZZ_STRINGS', 'PIZZ_BASS',
            'BASS_PICK', 'BASS_FINGER', 'GUITAR_DIST'}
END_RR, END_TAIL = 7, 1.0
LONG_REST = 1.0
RELEASE_GUARD = 0.25
DECAY_S = 0.6
BASS_INSTS = {'BASS_FINGER', 'BASS_PICK', 'CONTRABASS', 'PIZZ_BASS', 'TUBA', 'BASS'}
def part_rank(chans, inst):
    info = {}
    for ci, notes in enumerate(chans):
        fm = [n for n in notes if inst[n.prog] in PATCHES]
        if fm:
            names = {inst[n.prog] for n in fm}
            info[ci] = (len(fm), sum(n.key + OCTAVE.get(inst[n.prog], 0) for n in fm) / len(fm),
                        sum(n.vol for n in fm) / len(fm), names <= BASS_INSTS, names <= {'STRINGS'})
    if not info:
        return {}
    most = max(v[0] for v in info.values())
    main = [ci for ci, v in info.items() if v[0] >= most * 0.1] or list(info)
    tune = [ci for ci in main if not info[ci][3]] or main
    top = max(info[ci][1] for ci in tune)
    melody = max((ci for ci in tune if info[ci][1] >= top - 12), key=lambda ci: info[ci][2])
    basses = [ci for ci in main if info[ci][3] and ci != melody]
    bass = max(basses, key=lambda ci: info[ci][0]) if basses else min((ci for ci in main if ci != melody),
                                                                       key=lambda ci: info[ci][1], default=None)
    rank = {}
    for ci, (cnt, key, vol, low, pad) in info.items():
        r = 3.0 if ci == melody else 2.0 if ci == bass else 1.0 + cnt / most * vol / 127 * 0.9
        if pad and ci != melody:
            r -= 0.5
        rank[ci] = r
    return rank

SRC_DT = 0.01
SUSTAIN_FLOOR = float(os.environ.get('S29_FLOOR', 0.5))
CUT_COST = float(os.environ.get('S29_CUT', 1.0))
FRAG_SHARE = float(os.environ.get('FRAG_SHARE', 0.6))
FRAG_COST = float(os.environ.get('FRAG_COST', 4.0))
FRAG_MAX = float(os.environ.get('FRAG_MAX', 1.25))
FRAG_SPARE = int(os.environ.get('FRAG_SPARE', 1))
_src_cache = {}
def source_level(nm):
    if nm not in _src_cache:
        path = os.path.join(DISASM, 'assets/sound/sample_brr', nm.lower() + '.brr')
        if not os.path.exists(path):
            _src_cache[nm] = None
            return None
        raw = open(path, 'rb').read()[2:]
        asm = open(os.path.join(DISASM, 'src/sound/sample_brr.asm')).read()
        m = re.search(r'\.byte\s+\$([0-9a-f]{2}),\$([0-9a-f]{2})\s*;\s*%s\b' % nm, asm.split('SampleFreqMult:')[1])
        v = int(m.group(1) + m.group(2), 16) if m else 0
        x = np.asarray(decode_brr(raw), float)
        b = int(32000 * SRC_DT)
        bins = np.sqrt(np.array([np.mean(x[k:k + b] ** 2) for k in range(0, len(x), b)] or [0.]))
        lp = re.search(r'\.word\s+\$([0-9a-f]+)\s*;\s*%s\b' % nm, asm.split('SampleLoopStart:')[1].split('SampleFreqMult:')[0])
        start = int(lp.group(1), 16) // 9 * 16 if lp else 0
        loop = float(np.sqrt(np.mean(x[start:] ** 2))) if raw[-9] & 2 and start < len(x) else 0.
        _src_cache[nm] = (bins, loop, 1 + (v - 65536 if v >= 32768 else v) / 65536)
    return _src_cache[nm]
def note_worth(n, nm, s, e):
    nb = max(1, int(math.ceil((e - s) / RATE / SRC_DT)))
    src = source_level(_base(nm))
    tau = np.arange(nb) * SRC_DT
    if src is None:
        level = np.ones(nb)
    else:
        bins, loop, mult = src
        idx = (tau * mult * 2 ** ((n.key - PCM_REF_KEY) / 12) / SRC_DT).astype(int)
        level = np.where(idx < len(bins), bins[np.minimum(idx, len(bins) - 1)], loop) ** 2
        level = np.maximum(level, SUSTAIN_FLOOR ** 2 * level[:max(1, int(0.1 / SRC_DT))].max())
    sr = n.release if n.release is not None else SAMPLE_SR.get(_base(nm), 0)
    if sr & 31:
        level = level * 10 ** (-2 * tau / (590 * ADSR_PERIOD[sr & 31] / 32000))
    return np.concatenate([[0.], np.cumsum(level * (n.vol / 127) ** 2 * SRC_DT)])
def continuation_plan(rows, nfm):
    from itertools import combinations
    if not rows:
        return {}
    by = {r[0]: r for r in rows}
    def got(j, t):
        _, s, e, _, cum, _ = by[j]
        return cum[min(len(cum) - 1, max(0, int(round((min(t, e) - s) / RATE / SRC_DT))))]
    groups = {}
    for r in rows:
        groups.setdefault(r[1], []).append(r[0])
    states, last = {(): (0., None)}, None
    for t in sorted(groups):
        expired = {}
        for ids, (score, node) in states.items():
            score += sum(got(j, t) - got(j, last) for j in ids) if last is not None else 0.
            live = tuple(j for j in ids if by[j][2] > t)
            if live not in expired or score > expired[live][0]:
                expired[live] = (score, node)
        states = {}
        for ids, (score, node) in expired.items():
            union = sorted(set(ids).union(groups[t]))
            forced = tuple(j for j in union if by[j][3])
            optional = [j for j in union if not by[j][3]]
            room = max(0, min(len(optional), nfm - len(forced)))

            new_held = [j for j in groups[t] if by[j][5]]
            for part in (p for size in range(room, max(-1, room - 1 - FRAG_SPARE), -1)
                         for p in combinations(optional, size)
                         if size == room or any(j not in p for j in new_held if j in optional)):
                chosen = tuple(sorted(forced + part))
                sc = score - CUT_COST * sum(got(j, by[j][2]) - got(j, t) for j in ids if j not in chosen)
                sc -= FRAG_COST * sum(got(j, t) for j in ids if j not in chosen and by[j][5] and
                                      t - by[j][1] < min(FRAG_SHARE * (by[j][2] - by[j][1]), FRAG_MAX * RATE))
                if chosen not in states or sc > states[chosen][0]:
                    states[chosen] = (sc, (node, t, chosen))
        last = t
    _, node = max(((score + sum(got(j, by[j][2]) - got(j, last) for j in ids), node)
                   for ids, (score, node) in states.items()), key=lambda x: x[0])
    steps = []
    while node is not None:
        node, t, ids = node
        steps.append((t, ids))
    plan, previous = {}, set()
    for t, ids in reversed(steps):
        current = set(ids)
        for j in previous - current:
            plan[j] = min(t, by[j][2])
        for j in current - previous:
            plan[j] = by[j][2]
        previous = current
    return plan
NO_SFX_SONGS = {'prelude'}
NOISE_DAC_SONGS = {'dark_world'}
NO_WAVE_SONGS = {'chocobos_running', 'waterfall'}
SONG_PSG_NOISE = {'waterfall': (1, 2)}
SONG_PSG_RAIN = {'slam_shuffle': (4, 6)}
PSG_SONGS = {'dark_world'} | set(SONG_PSG_NOISE)
RARE_PCM = 0.05

PSG_PART = not os.environ.get('PSG_PART_OFF')
PSG_PART_SHARE = 0.10
PSG_PART_WHOLE = bool(os.environ.get('PSG_PART_WHOLE'))
PSG_PART_DB = -6.0
PSG_PART_VOICE = 0
_oct = os.environ.get('PSG_PART_OCT_DB', '-10')
PSG_PART_OCT_DB = None if _oct == 'off' else float(_oct)
PSG_PART_OCT_VOICE = 1
PSG_PART_OCT_DELAY = int(os.environ.get('PSG_PART_OCT_DELAY', '2'))
PSG_PART_OCT_TOP = float(os.environ.get('PSG_PART_OCT_TOP', '2093'))
PSG_PART_OCT_LOG = [0, 0, 0.0]
def heard_key(name, inst, n):
    nm = inst[n.prog]
    return n.key + SOUNDING + OCTAVE.get(nm, 0) - BANK_NOTE.get(nm, 0) + SONG_OCTAVE.get((name, _base(nm)), 0)
def psg_heard(key):
    n, k = PSG_CLOCK / (32 * psg_freq(key)), 0
    while n > 1023:
        n /= 2
        k += 12
    return key + k
def edge_voice(s, e, p, spans, skip=None):
    cut = sorted({s, e} | {x for a, b, _, o in spans if o != skip and a < e and b > s for x in (a, b) if s < x < e})
    for b0, b1 in zip(cut, cut[1:]):
        if b1 - b0 < FRAME:
            continue
        act = [q for a, b, q, o in spans if o != skip and a <= b0 and b >= b1]
        if not act or max(act) <= p or min(act) >= p:
            return True
    return False
def psg_part_pick(fm_notes, chans, inst, at, name):
    rank = part_rank(chans, inst)
    by = {}
    for ci, n in fm_notes:
        by.setdefault(ci, []).append(n)
    def ok(ci):
        if rank.get(ci, 9) >= 2:
            return False

        if any(psg_heard(heard_key(name, inst, n)) != heard_key(name, inst, n) for n in by[ci]):
            return False
        return all(_base(inst[n.prog]) not in DECAYING and _base(inst[n.prog]) not in BASS_INSTS and
                   PSG_CALIB.get(_base(inst[n.prog]), PSG_CALIB.get(inst[n.prog])) is not None for n in by[ci])
    def bal(ci):
        f = [SONG_PART_VOL.get((name, ci + 1, _base(inst[n.prog])), 1.0) for n in by[ci]]
        return sum(f) / len(f)
    order = sorted((ci for ci in by if ok(ci)), key=lambda ci: (rank[ci], bal(ci)))
    spans = [(at(n.tick), at(n.tick + n.dur), heard_key(name, inst, n), id(n)) for _, n in fm_notes]
    spans += [(at(n.tick), at(n.tick + n.dur), n.key, 'pcm') for ns in chans for n in ns
              if inst[n.prog] in PCM_VOICE or inst[n.prog] in PCM_PITCHED]
    rows = []
    for ci in order:
        share = sum(edge_voice(at(n.tick), at(n.tick + n.dur), psg_heard(heard_key(name, inst, n)), spans, id(n))
                    for n in by[ci]) / len(by[ci])
        rows.append((ci, rank[ci], share))
        if share <= PSG_PART_SHARE:
            return ci, rows
    return None, rows
def psg_part_writes(tl, voice, t, key, fm_vol, nm, n, frames, at, master, cut=None, voicing=None, solo=False):
    base = PSG_CALIB.get(_base(nm), PSG_CALIB.get(nm))
    if base is None:
        return False
    odb = PSG_PART_OCT_DB if voicing is None else voicing[1] if voicing else None
    odelay = PSG_PART_OCT_DELAY if voicing is None else 0
    if voicing is None:
        base -= PSG_PART_DB
    else:
        base -= PSG_VOICE_DB
        if voicing:
            base += 10 * math.log10(1 + 10 ** (max(voicing) / 10))
    def fold(c=0.0):
        p, k = PSG_CLOCK / (32 * psg_freq(key)), 0
        while p > 1023:
            p /= 2
            k += 1
        return max(1, min(1023, int(round(PSG_CLOCK / (32 * psg_freq(key + c / 100)) / 2 ** k))))
    def wave(ph):
        return 4 * ph if ph < 0.25 else 2 - 4 * ph if ph < 0.75 else 4 * ph - 4
    cur = psg_curve(nm, n.key, frames + 8)
    env = psg_env(nm, n, frames)
    base -= psg_onset_db(nm, n)
    pts, vib, trem = getattr(n, 'vline', None), getattr(n, 'vib', None), getattr(n, 'trem', None)
    ats = [at(n.tick + j) for j in range(n.dur + 1)] if pts else []
    v0 = ff6_level(note_vol(pts, n.tick) if pts else n.vol, master, n.pan)
    if vib:
        d, rate, depth = vib
        peak = VIB_PEAK_CENTS * ((depth & 0x3f) + 1) / 48
        vsign = {0: 1, 1: 1, 2: -1}.get(depth >> 6)
        vper, vt0 = rate * 2 * 0.004875, at(n.tick + d)
        if 1200 * math.log2((fold() + 1) / fold()) > 1.5 * peak:
            vib = None
    if trem:
        td, tcyc, tdep = trem
        tamp, tper, tt0 = (tdep & 0x3f) + 1, tcyc * 2 * 0.004875, at(n.tick + td)
    per = prev = oprev = None
    k = -1
    p0 = fold()
    down = PSG_CLOCK / (32 * p0) * 2 > PSG_PART_OCT_TOP and p0 * 2 <= 1023 and voicing is None
    if voicing and PSG_CLOCK / (32 * p0) * 2 > PSG_VOICE_TOP:
        odb = None
    if voicing is not None and odb is None and not solo:
        tl.t = int(t)
        tl.psg(0x90 | PSG_PART_OCT_VOICE << 5 | 15)
    lg = PSG_PART_OCT_LOG
    lg[0] += 1; lg[1] += down; lg[2] = max(lg[2], PSG_CLOCK / (32 * p0))
    def oct_t(tk):
        tl.t = int(tk + odelay * FRAME)
    def oct_db(k):
        return voicing[0] if voicing and k < PSG_VOICE_ATTACK else odb
    for k, e in enumerate(env):
        tk = int(t + k * FRAME)
        if cut is not None and tk >= cut:
            return True
        c = 0.0
        if vib and vper > 0 and tk >= vt0 + FRAME:
            tri = wave(((tk - vt0) / RATE / vper) % 1.0)
            c = peak * (tri if vsign is None else vsign * (tri + 1) / 2)
        p = fold(c)
        if p != per:
            tl.t = tk
            tl.psg(0x80 | voice << 5 | (p & 15))
            tl.psg(p >> 4)
            if odb is not None:
                q = min(1023, p * 2) if down else max(1, int(round(p / 2)))
                oct_t(tk)
                tl.psg(0x80 | PSG_PART_OCT_VOICE << 5 | (q & 15))
                tl.psg(q >> 4)
            per = p
        fv, vnow = fm_vol, n.vol
        if pts:
            vnow = note_vol(pts, int(n.tick + max(0, min(n.dur, bisect.bisect_right(ats, tk) - 1))))
        if trem and tper > 0 and tk >= tt0 + FRAME and tdep >> 6 != 2:
            tri = wave(((tk - tt0) / RATE / tper) % 1.0)
            w = tamp * (tri if tdep >> 6 == 3 else (tri + 1) / 2)
            vnow = min(127, vnow * (1 + max(0, w) / 128))
        if (pts or trem) and v0 > 0:
            fv = fm_vol * ff6_level(int(round(vnow)), master, n.pan) / v0
        ee = e + cur[k]
        att = 15 if ee < -60 else min(15, max(0, int(round(-(-vol_att(max(1, int(fv))) * 0.75 - base + ee) / 2))))
        oatt = None if odb is None else min(15, att + int(round(-oct_db(k) / 2)))
        if att != prev or oatt != oprev:
            tl.t = tk
            tl.psg(0x90 | voice << 5 | att)
            if oatt is not None:
                oct_t(tk)
                tl.psg(0x90 | PSG_PART_OCT_VOICE << 5 | oatt)
            prev, oprev = att, oatt
    if prev != 15 and (cut is None or t + (k + 1) * FRAME < cut):
        tl.t = int(t + (k + 1) * FRAME)
        tl.psg(0x90 | voice << 5 | 15)
        if odb is not None:
            oct_t(t + (k + 1) * FRAME)
            tl.psg(0x90 | PSG_PART_OCT_VOICE << 5 | 15)
    return True
PSG_VOICE_ON = not os.environ.get('PSG_VOICE_OFF')
try:
    _pv = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'psg_voice.json')))
except OSError:
    _pv = {}
PSG_VOICE = {nm: (r['h'][0][2], r['h'][-1][2]) for nm, r in _pv.items()}
PSG_VOICE['WAVE_2'] = None
class _Songs(set):
    def __contains__(self, s):
        return s not in PSG_STRINGS_SKIP and (set.__contains__(self, '*') or set.__contains__(self, s))
PSG_STRINGS_SKIP = set()
PSG_STRINGS = _Songs(s for s in os.environ.get('PSG_STRINGS', '').split(',') if s)
if PSG_STRINGS:
    PSG_VOICE['STRINGS'] = (1.3, 0.5)
PSG_PAIR_SHARE = 0.9
PSG_DEMAND_GAP = 0.5
PSG_SPLIT_MIN = 2.0
def psg_pair(fm_notes, inst, at, ids):
    import fm_share
    tol, ee = fm_share.LOCK_TOL * RATE, fm_share.LOCK_END * RATE
    by = {}
    for ci, n in fm_notes:
        by.setdefault(ci, []).append(n)
    picked = sorted({ci for ci, n in fm_notes if id(n) in ids})
    out = set(ids)
    if len(picked) != 1 or any(_base(inst[n.prog]) != 'STRINGS' for ci, n in fm_notes if id(n) in ids):
        return out, False
    ci = picked[0]
    mine = [n for n in by[ci] if id(n) in ids]
    s0, s1 = at(mine[0].tick), at(mine[-1].tick + mine[-1].dur)
    for cj, ns in sorted(by.items()):
        if cj == ci or len({c for c, n in fm_notes if id(n) in out}) >= 3:
            continue
        ns = [n for n in ns if _base(inst[n.prog]) == 'STRINGS']
        if not ns:
            continue
        hit = sum(any(abs(at(m.tick) - at(n.tick)) <= tol and abs(at(m.tick + m.dur) - at(n.tick + n.dur)) <= ee
                      for m in ns) for n in mine)
        if hit >= PSG_PAIR_SHARE * len(mine):
            add = {id(n) for n in ns if s0 - tol <= at(n.tick) and at(n.tick + n.dur) <= s1 + ee}
            vprint('PSG chord: part %d with part %d, %d notes' % (cj + 1, ci + 1, len(add)))
            out |= add
    return out, len(out) > len(ids)
PSG_VOICE_ATTACK = 2
PSG_VOICE_TOP = 4186.0
PSG_VOICE_TOP_HZ = float(os.environ.get('PSG_VOICE_TOP_HZ', '2093.0'))
PSG_VOICE_BUSY = float(os.environ.get('PSG_VOICE_BUSY', '0.9'))
PSG_VOICE_MIN = float(os.environ.get('PSG_VOICE_MIN', '2.0'))
PSG_VOICE_DB = float(os.environ.get('PSG_VOICE_DB', '-2.0'))

PSG_NOISE_ON = not os.environ.get('PSG_NOISE_DRUMS_OFF')
PSG_NOISE_DRUMS = {'techno_de_chocobo': {'SHAKER'}, 'veldt': {'SHAKER'}, 'huh': {'SHAKER'}}
PSG_NOISE_WAVE = {'techno_de_chocobo': {'WAVE_4'}, 'phantom_train': {'WAVE_4'}, 'phantom_train_2': {'WAVE_4'},
                  'devils_lab': {'WAVE_7'}}
PSG_NOISE_FIXED_HZ = {'phantom_train': 4000, 'phantom_train_2': 4000,
                      'devils_lab': 6000}
PSG_NOISE_WAVE_FAC = 16
PSG_NOISE_WAVE_DB = 0.0
PSG_NOISE_WAVE_TRIM = {'phantom_train': 12.4, 'phantom_train_2': 12.4,
                       'devils_lab': -1.9}
PSG_NOISE_LOST = [0]
PSG_NOISE_UNDER = [0]
PSG_DAC_DB = 12.5
PSG_NOISE_TRIM = {'techno_de_chocobo': 2.1, 'veldt': 5.9, 'huh': 1.6}
PSG_NOISE_POW = [10 ** (-(PSG_DAC_DB + 2 * a) / 10) for a in range(15)] + [0.0]
def psg_noise_writes(tl, hits, trim=0.0, waves=()):
    import psg_fit as ab
    gain = 10 ** (trim / 10)
    ev = sorted([(h[0], 0, h) for h in hits] + [(w[0], 1, w) for w in waves], key=lambda e: (e[0], e[1]))
    last, per2 = None, None
    for i, (t, kind, h) in enumerate(ev):
        cut = ev[i + 1][0] if i + 1 < len(ev) else None
        if cut is not None and cut - t < FRAME / 2:
            PSG_NOISE_LOST[0] += 1
            continue
        if kind == 1:
            _, p, atts = h
            tl.t = int(t)
            if p != per2:
                tl.psg(0xC0 | (p & 15)); tl.psg(p >> 4); tl.psg(0xDF)
                per2 = p
            if last != 'w':
                tl.psg(0xE7); last = 'w'
            prev = None
            for k, att in enumerate(atts):
                tk = int(t + k * FRAME)
                if cut is not None and tk >= cut:
                    break
                if att != prev:
                    tl.t = tk; tl.psg(0xF0 | att); prev = att
            else:
                end = int(t + len(atts) * FRAME)
                if prev != 15 and (cut is None or end < cut):
                    tl.t = end; tl.psg(0xFF)
            continue
        t, pcm, half = h
        rate = PCM_RATE / (2 if half else 1)
        x = np.asarray(pcm, float) * PCM_HEADROOM
        c = max(ab.centroid(x, rate), 1.0)
        nr = int(np.argmin([abs(math.log(c / k)) for k in ab.NOISE_CENT]))
        nf = rate / 60
        tl.t = int(t)
        if nr != last:
            tl.psg(0xE4 | nr)
            last = nr
        prev, k, carry = None, 0, 0.0
        while k * nf < len(x):
            tk = int(t + k * FRAME)
            if cut is not None and tk >= cut:
                break
            f = x[int(k * nf):int((k + 1) * nf)]
            carry += float(np.mean(f * f)) * gain if len(f) else 0.0
            att = min(range(16), key=lambda a: abs(carry - PSG_NOISE_POW[a]))
            carry -= PSG_NOISE_POW[att]
            if att != prev:
                tl.t = tk
                tl.psg(0xF0 | att)
                prev = att
            k += 1
        end = int(t + k * FRAME)
        if prev != 15 and (cut is None or end < cut):
            tl.t = end
            tl.psg(0xFF)
def fm_busy_share(acts, starts, need):
    spans, on = [], {}
    for t, _, kind, ci, n, ch, *_ in sorted(acts, key=lambda a: (a[0], a[1])):
        if ch in on and kind in ('on', 'off'):
            spans.append((on.pop(ch), t))
        if kind == 'on':
            on[ch] = t
    spans += [(t, float('inf')) for t in on.values()]
    busy = [sum(a <= s < b for a, b in spans) >= need for s in starts]
    return sum(busy) / len(busy) if busy else 0.0
def psg_voice_pick(fm_notes, chans, inst, at, name, alloc, nfm):
    rank = part_rank(chans, inst)
    if PSG_SUNG and any(inst[n.prog] in PCM_VOICE for ns in chans for n in ns):
        rank = {k: (1.9 if v == 3.0 else v) for k, v in rank.items()}
    ok = lambda ci, n: (rank.get(ci, 9) < 2 and _base(inst[n.prog]) in PSG_VOICE and
                        (_base(inst[n.prog]) != 'STRINGS' or name in PSG_STRINGS) and
                        psg_heard(heard_key(name, inst, n)) == heard_key(name, inst, n) and
                        PSG_CALIB.get(_base(inst[n.prog]), PSG_CALIB.get(inst[n.prog])) is not None)
    cand = [(ci, n) for ci, n in fm_notes if ok(ci, n)]
    if os.environ.get('PSG_LOCK', '1') != '0' and cand:
        import fm_share
        _lk = fm_share.locked_ids(sys.modules[__name__], fm_notes, at)
        cand = [(ci, n) for ci, n in cand if id(n) not in _lk]
    if not cand:
        return set(), 'none'
    ids = {id(n) for _, n in cand}
    acts = alloc([x for x in fm_notes if id(x[1]) not in ids])
    end = lambda n: at(n.tick + n.dur)
    runs = []
    for ci in sorted({ci for ci, _ in cand}):
        mine = sorted((n for c, n in fm_notes if c == ci), key=lambda n: n.tick)
        phrases = []
        for n in mine:
            e = id(n) in ids
            if phrases and phrases[-1][1] == e and n.tick <= phrases[-1][0][-1].tick + phrases[-1][0][-1].dur and \
                    _base(inst[n.prog]) == _base(inst[phrases[-1][0][-1].prog]):
                phrases[-1][0].append(n)
            else:
                phrases.append(([n], e))
        phrases = [(ph, e and max(psg_freq(heard_key(name, inst, n)) for n in ph) <= PSG_VOICE_TOP_HZ)
                   for ph, e in phrases]
        if name in PSG_STRINGS:
            spans = {}
            for c, n in fm_notes:
                spans.setdefault(c, []).append((at(n.tick), at(n.tick + n.dur)))
            for c in spans:
                spans[c].sort()
                j = []
                for a0, a1 in spans[c]:
                    if j and a0 - j[-1][1] < PSG_DEMAND_GAP * RATE:
                        j[-1][1] = max(j[-1][1], a1)
                    else:
                        j.append([a0, a1])
                spans[c] = j
            demand = lambda t: sum(any(a0 <= t < a1 for a0, a1 in sp) for sp in spans.values())
            split, full = [], set()
            for ph, e in phrases:
                if not e or _base(inst[ph[0].prog]) != 'STRINGS':
                    split.append((ph, e))
                    continue
                busy = [demand(at(n.tick)) > nfm for n in ph]
                runs_ = [[busy[0], 0, 1]]
                for k in range(1, len(ph)):
                    if busy[k] == runs_[-1][0]:
                        runs_[-1][2] = k + 1
                    else:
                        runs_.append([busy[k], k, k + 1])
                k = 0
                while len(runs_) > 1 and k < len(runs_):
                    b0, a0, a1 = runs_[k]
                    if at(ph[a1 - 1].tick + ph[a1 - 1].dur) - at(ph[a0].tick) < PSG_SPLIT_MIN * RATE:
                        if k > 0:
                            runs_[k - 1][2] = a1
                        else:
                            runs_[k + 1][1] = a0
                        del runs_[k]
                        k = 0
                        for j in range(len(runs_) - 1, 0, -1):
                            if runs_[j][0] == runs_[j - 1][0]:
                                runs_[j - 1][2] = runs_[j][2]
                                del runs_[j]
                        continue
                    k += 1
                split.append((ph, e))
                if any(b for b, _, _ in runs_):
                    full.add(id(ph[0]))
            phrases = split
        else:
            full = set()
        psg = [e and (id(ph[0]) in full or fm_busy_share(acts, [at(n.tick) for n in ph], nfm - 1) >= PSG_VOICE_BUSY)
               for ph, e in phrases]
        for i in range(len(phrases)):
            if psg[i]:
                continue
            j = i
            while j < len(phrases) and not psg[j]:
                j += 1
            if 0 < i and j < len(phrases) and all(e for _, e in phrases[i:j]) and \
                    at(phrases[j][0][0].tick) - end(phrases[i - 1][0][-1]) < PSG_VOICE_MIN * RATE:
                for k in range(i, j):
                    psg[k] = True
        i = 0
        while i < len(phrases):
            if not psg[i]:
                i += 1
                continue
            j = i
            while j < len(phrases) and psg[j]:
                j += 1
            ns = [n for ph, _ in phrases[i:j] for n in ph]
            if end(ns[-1]) - at(ns[0].tick) >= PSG_VOICE_MIN * RATE:
                runs.append((at(ns[0].tick), end(ns[-1]), ns, ci))
            i = j
    taken, got = [], set()
    for s, e, ns, ci in sorted(runs, key=lambda r: r[0]):
        if all(e <= a or s >= b for a, b in taken):
            taken.append((s, e))
            got |= {id(n) for n in ns}
    by = {}
    for ci, n in cand:
        if id(n) in got:
            by.setdefault((ci + 1, _base(inst[n.prog])), []).append(n)
    return got, ', '.join('ch%d %s %d notes' % (c, nm, len(v)) for (c, nm), v in sorted(by.items())) or \
        'none (%d candidate notes, FM not full)' % len(cand)
PSG_WHOLE = {'gau': {'HARP'}} if os.environ.get('PSG_WHOLE', '1') != '0' else {}
ORPHAN = os.environ.get('ORPHAN', '1') != '0'
ORPHAN_SONGS = {'aria_di_mezzo_caraterre', 'blackjack', 'wedding_waltz_1', 'setzer', 'save_them', 'grand_finale_2',
                'overture_1', 'overture_2', 'overture_3', 'wedding_waltz_2', 'wedding_waltz_3', 'wedding_waltz_4',
                'slam_shuffle', 'grand_finale_1'}
ORPHAN_RUN, ORPHAN_GAP = 2, 0.4
ORPHAN_LOG = []
PSG_SUNG = os.environ.get('PSG_SUNG', '1') != '0'
def fm_voices(fm_notes, chans, inst, at, nfm, name, acts, pcm=False, blocked=()):
    rank = part_rank(chans, inst)
    melody = max(rank, key=rank.get) if rank else None
    chan = [None] * nfm
    last = {}
    prev_note = {}
    dropped = stolen = 0
    gone = set()
    over = []
    lost = {}
    order = sorted(fm_notes, key=lambda x: (at(x[1].tick), -rank.get(x[0], 0)))
    pos = {id(n): k for k, (_, n) in enumerate(fm_notes)}
    plan = None if os.environ.get('S29') == '0' else continuation_plan(
        [(k, at(n.tick), at(n.tick + n.dur), rank.get(ci, 0) >= 2,
                               note_worth(n, inst[n.prog], at(n.tick), at(n.tick + n.dur)), _base(inst[n.prog]) not in DECAYING)
         for k, (ci, n) in enumerate(fm_notes)], nfm)
    for ci, n in order:
        nm = inst[n.prog]
        s0, e0 = at(n.tick), at(n.tick + n.dur)
        if plan is None:
            pass
        elif pos[id(n)] not in plan:
            pk, pv = last.get(ci), prev_note.get(ci)
            dropped += 1
            over.append((ci, n, s0, e0))
            lost[ci] = lost.get(ci, 0) + 1
            if pv is not None and pv[2].slur and pv[4] is None and chan[pk] is pv:
                acts.append([s0 - 1, 0, 'off', pv[1], pv[2], pk])
                pv[2].slur = False
            continue
        if plan is not None and plan[pos[id(n)]] < e0:
            e0 = plan[pos[id(n)]]
            n.slur = False
            stolen += 1
        allowed = [k for k in range(nfm) if not (k == 5 and (pcm or name not in NO_SFX_SONGS) and
                                                 (ci == melody or rank.get(ci, 0) >= 2))
                   and not any(bk == k and s0 < be and e0 > bs for bk, bs, be in blocked)]
        pk = last.get(ci)
        pv = prev_note.get(ci)
        legato = pv is not None and pv[2].slur and pk is not None and chan[pk] is pv
        if legato:
            k = pk
        else:
            free = [k for k in allowed if chan[k] is None or chan[k][0] <= s0]
            k = None
            if free:
                def pref(k):
                    c = chan[k]
                    tail = c is not None and c[1] != ci and c[0] + RELEASE_GUARD * RATE > s0
                    return (k == 5, tail, k != pk, (c[5] if c else None) != nm, c[0] if c else -1)
                k = min(free, key=pref)
            else:
                def left(kk):
                    c = chan[kk]
                    r = rank.get(c[1], 0)
                    if c[5] in DECAYING:
                        r *= math.exp(-(s0 - c[3][0]) / RATE / DECAY_S)
                    return r
                victims = [kk for kk in allowed if left(kk) < rank.get(ci, 0)]
                if victims:
                    k = min(victims, key=lambda kk: (left(kk), chan[kk][3][0]))
                    v = chan[k]
                    vs, ve = v[3][0], at(v[2].tick + v[2].dur)
                    frag = (_base(v[5]) not in DECAYING and not v[6] and
                            s0 - vs < min(FRAG_SHARE * (ve - vs), FRAG_MAX * RATE))
                    if v[3][0] > s0 - FRAME or frag:
                        gone.update((id(v[3]), id(v[4])))
                        dropped += 1
                        over.append((v[1], v[2], v[3][0], at(v[2].tick + v[2].dur)))
                    elif v[4] is not None:
                        v[4][0] = s0 - 1
                        stolen += 1
                    else:
                        acts.append([s0 - 1, 0, 'off', v[1], v[2], k])
                        stolen += 1
                    v[2].slur = False
            if k is None:
                dropped += 1
                over.append((ci, n, s0, e0))
                lost[ci] = lost.get(ci, 0) + 1
                if pv is not None and pv[2].slur and pv[4] is None:
                    acts.append([s0 - 1, 0, 'off', pv[1], pv[2], pk])
                    pv[2].slur = False
                continue
            if pv is not None and pv[2].slur and pv[4] is None and chan[pk] is pv:
                acts.append([s0 - 1, 0, 'off', pv[1], pv[2], pk])
                pv[2].slur = False
        on = [s0, 1, 'on', ci, n, k]
        acts.append(on)
        off = None
        if not n.slur:
            off = [e0 - 1, 0, 'off', ci, n, k]
            acts.append(off)
        rec = [e0, ci, n, on, off, nm, legato]
        chan[k] = rec
        last[ci] = k
        prev_note[ci] = rec
    if ORPHAN and (name in ORPHAN_SONGS or os.environ.get('ORPHAN') == 'all'):
        played = {id(a[4]) for a in acts if len(a) > 4 and a[2] == 'on' and id(a) not in gone}
        by = {}
        for ci_, n_ in fm_notes:
            by.setdefault(ci_, []).append(n_)
        orphan = set()
        for ci_, ns in by.items():
            ns = sorted(ns, key=lambda m: m.tick)
            near = lambda a_, b_: at(b_.tick) - at(a_.tick + a_.dur) <= ORPHAN_GAP * RATE
            k_ = 0
            while k_ < len(ns):
                if id(ns[k_]) not in played:
                    k_ += 1
                    continue
                j_ = k_
                while j_ + 1 < len(ns) and id(ns[j_ + 1]) in played and near(ns[j_], ns[j_ + 1]):
                    j_ += 1
                p_ = ns[k_ - 1] if k_ and near(ns[k_ - 1], ns[k_]) else None
                q_ = ns[j_ + 1] if j_ + 1 < len(ns) and near(ns[j_], ns[j_ + 1]) else None
                if j_ - k_ + 1 <= ORPHAN_RUN and (p_ or q_) and all(m is None or id(m) not in played for m in (p_, q_)):
                    for m in ns[k_:j_ + 1]:
                        orphan.add(id(m))
                        dropped += 1
                        over.append((ci_, m, at(m.tick), at(m.tick + m.dur)))
                        lost[ci_] = lost.get(ci_, 0) + 1
                k_ = j_ + 1
        if orphan:
            ORPHAN_LOG.append(len(orphan))
            gone.update(id(a) for a in acts if len(a) > 4 and a[4] is not None and id(a[4]) in orphan)
    acts = [a for a in acts if id(a) not in gone]
    if lost:
        vprint('notes left out by part: %s (melody: channel %d)' % (', '.join('%d %s rank %.1f: %d' % (
            ci + 1, '/'.join(sorted({inst[n.prog] for n in chans[ci] if inst[n.prog] in PATCHES})), rank[ci], c)
            for ci, c in sorted(lost.items())), melody + 1))
    return acts, dropped, stolen, over
SONG_PCM_KEY = {('techno_de_chocobo', 'HIHAT_CLOSED'): 81, ('techno_de_chocobo', 'HIHAT_OPEN'): 81,
                ('slam_shuffle', 'HIHAT_CLOSED'): 81, ('slam_shuffle', 'SNARE_ACOUSTIC'): 81}
SONG_PCM_STEPS = {('huh', 'TOM_TOM'): [(65, 100), (63, 76), (60, 48), (57, 20)]}
VOICE_SONGS = {'VOICE_ALTO', 'VOICE_TENOR', 'CROWD_NOISE'}
OPERA_SONGS = {'aria_di_mezzo_caraterre', 'wedding_waltz_3', 'grand_finale_1'}
PSG_ARP = os.environ.get('PSG_ARP', '1') != '0'
PSG_RUN_NOTE, PSG_RUN_GAP, PSG_RUN_OVERLAP = 0.25, 0.30, 0.02
PSG_ARP_VOICE = dict(PSG_VOICE, STRINGS=(1.3, 0.5))
def psg_arp_pick(fm_notes, inst, at, name, acts, over, psg_ids, nfm, slur0):
    lost = {id(n) for _, n, _, _ in over}
    reserved = [(at(n.tick), at(n.tick + n.dur) + 8 * FRAME)
                for _, n in fm_notes if id(n) in psg_ids]
    if name in PSG_SONGS:
        return []
    by = {}
    for ci, n in fm_notes:
        by.setdefault(ci, []).append(n)
    phrases = []
    for ci, ns in sorted(by.items()):
        cur = []
        for n in sorted(ns, key=lambda n: n.tick):
            if cur and (n.tick > cur[-1].tick + cur[-1].dur or
                        _base(inst[n.prog]) != _base(inst[cur[-1].prog])):
                phrases.append((ci, cur)); cur = []
            cur.append(n)
        if cur:
            phrases.append((ci, cur))
    got = []
    for ci, ns in phrases:
        if len(ns) < 3 or any(id(n) not in lost for n in ns):
            continue
        ss = [at(n.tick) for n in ns]
        ee = [at(n.tick + n.dur) for n in ns]
        keys = [heard_key(name, inst, n) for n in ns]
        if any(e - s > PSG_RUN_NOTE * RATE for s, e in zip(ss, ee)):
            continue
        if any(b - a > PSG_RUN_GAP * RATE for a, b in zip(ss, ss[1:])):
            continue
        if any(a - b > PSG_RUN_OVERLAP * RATE for a, b in zip(ee, ss[1:])):
            continue
        if any(slur0[id(n)] or getattr(n, 'glides', None) for n in ns):
            continue
        if any(psg_freq(k) > PSG_VOICE_TOP_HZ or psg_heard(k) != k for k in keys):
            continue
        if any(PSG_CALIB.get(_base(inst[n.prog]), PSG_CALIB.get(inst[n.prog])) is None for n in ns):
            continue
        if _base(inst[ns[0].prog]) not in PSG_ARP_VOICE:
            continue
        aa = [a for a in acts if a[5] < nfm]
        if fm_busy_share(aa, ss, nfm) != 1.0:
            continue
        if any(ss[0] < e and ee[-1] + 8 * FRAME > s for s, e in reserved):
            continue
        got.append((ci, ns))
        reserved.append((ss[0], ee[-1] + 8 * FRAME))
    return got
LAST_LOST = [None]
def render(name):
    if name not in PSG_STRINGS or os.environ.get('PSG_STRINGS_GUARD', '1') == '0':
        return _render1(name)
    with contextlib.redirect_stdout(io.StringIO()):
        _render1(name)
    with_ = LAST_LOST[0]
    PSG_STRINGS_SKIP.add(name)
    try:
        with contextlib.redirect_stdout(io.StringIO()):
            _render1(name)
        without = LAST_LOST[0]
    finally:
        PSG_STRINGS_SKIP.discard(name)
    keep = with_ is not None and without is not None and with_ < without
    vprint('PSG strings: %s (lost %s with the strings on the PSG, %s without)' % (
        'kept' if keep else 'not used', with_, without))
    if keep:
        return _render1(name)
    PSG_STRINGS_SKIP.add(name)
    try:
        return _render1(name)
    finally:
        PSG_STRINGS_SKIP.discard(name)
RENDER_HOOKS = []

def _render1(name):
    for h in RENDER_HOOKS:
        h()
    if name in OPERA_SONGS: return _render(name)
    saved = [(d, k, d[k]) for d in (PCM_SAMPLES, PCM_CHANNEL, PCM_LOOP, PCM_MAX_FRAMES) for k in VOICE_SONGS if k in d]
    for d, k, _ in saved: del d[k]
    PCM_VOICE.difference_update(VOICE_SONGS); PCM_PITCHED.difference_update(VOICE_SONGS)
    try:
        return _render(name)
    finally:
        for d, k, v in saved: d[k] = v
        PCM_VOICE.update(VOICE_SONGS); PCM_PITCHED.update(VOICE_SONGS)
def _render(name):
    global _attack_scale
    _attack_scale = SONG_ATTACK_SCALE.get(name, ATTACK_SCALE)
    chans, loop, end, tempos, inst = events(name)
    for ci in range(len(chans)):
        for n in chans[ci]:
            k = SONG_PCM_KEY.get((name, inst[n.prog]))
            if k is not None: n.key = k
            st = SONG_PCM_STEPS.get((name, inst[n.prog]))
            if st: n.key, n.pcm_vol = min(st, key=lambda x: abs(x[1] - n.vol))
    for ci in range(len(chans)):
        if (name, ci + 1) in SONG_DROP:
            chans[ci] = []
        keep = SONG_KEEP_ONLY.get((name, ci + 1))
        if keep:
            chans[ci] = [n for n in chans[ci] if n.prog < len(inst) and inst[n.prog] in keep]
    inst = [n if n in SONG_NO_ALIAS.get(name, ()) else ALIAS.get(n, n) for n in inst]
    if name in NO_WAVE_SONGS:
        inst = ['?' if n.startswith('WAVE_') or n == 'SINE' else n for n in inst]
    inst = ['%s@%d' % (n, SONG_GM[name, n]) if (name, n) in SONG_GM and FM_BANK != 'none' else n for n in inst]
    if name in FM_DRUM_SONGS:
        inst = ['FM_' + n if 'FM_' + n in PATCHES else n for n in inst]
    for nm in sorted({inst[n.prog] for c in chans for n in c if n.prog < len(inst)}):
        if nm not in PATCHES and nm not in PCM_SAMPLES:
            vprint('%s: no patch or PCM for %s; left out' % (name, nm))
    wave_notes = [(ci, n) for ci, c in enumerate(chans) for n in c if PSG_NOISE_ON and n.prog < len(inst)
                  and inst[n.prog] in PSG_NOISE_WAVE.get(name, ())]
    for c in chans:
        c[:] = [n for n in c if n.prog < len(inst) and (inst[n.prog] in PATCHES or inst[n.prog] in PCM_SAMPLES)]
    seg, t0 = [], 0.0
    tempos = sorted(dict(tempos).items())
    for k, (tick, tempo) in enumerate(tempos):
        seg.append((tick, t0, TICK_US * 256 / (tempo * 1e6)))
        if k + 1 < len(tempos):
            t0 += (tempos[k + 1][0] - tick) * seg[-1][2]
    def at(t):
        tick, base, sec = next(x for x in reversed(seg) if x[0] <= t) if t >= seg[0][0] else seg[0]
        return int(round((base + (t - tick) * sec) * RATE))
    use_pcm = any(inst[n.prog] in PCM_SAMPLES for c in chans for n in c)
    nfm = 5 if name in NOISE_DAC_SONGS else 6
    _m = re.search(r'%x(\d+)', open(mml_path(name), encoding='utf8').read())
    master = int(_m.group(1)) if _m else 0xFF
    top = ff6_level(127, master if use_pcm else 0xFF, 64)

    tl = Timeline()
    tl.ym(0, 0x22, LFO)
    tl.ym(0, 0x27, 0)
    tl.ym(0, 0x2B, 0)
    tl.ym(1, 0xB6, 0xC0)
    if nfm == 5: tl.ym(0, 0x2B, 0x80)
    for c in range(6):
        tl.ym(0, 0x28, (c // 3) << 2 | c % 3)
    for c in range(4):
        tl.psg(0x9F | c << 5)
    if name in SONG_PSG_NOISE:
        rate, att = SONG_PSG_NOISE[name]
        tl.psg(0xE0 | 4 | rate)
        tl.psg(0xF0 | att)
    if name in SONG_PSG_RAIN:
        per, att = SONG_PSG_RAIN[name]
        tl.psg(0xC0 | (per & 15)); tl.psg(per >> 4); tl.psg(0xDF)
        tl.psg(0xE7)
        tl.psg(0xF0 | att)
    fms = [FM(tl, c) for c in range(6)]
    acts, samples, index = [], [], {}
    borrowed = {}
    sample_ch = []
    fm_notes = []
    sample_half = []
    sample_inst = []
    SAMPLE_META.clear()
    HIT_INFO.clear()
    fixed_ix = set()
    noise_hits = []
    PSG_NOISE_UNDER[0] = 0
    wave_spans = [(at(n.tick), at(n.tick + n.dur) + FRAME) for ci, n in wave_notes]
    choke = {}
    if PSG_NOISE_ON and name in PSG_NOISE_DRUMS:
        for notes in chans:
            for a, b2 in zip(notes, notes[1:]):
                if inst[a.prog] in PCM_SAMPLES and _base(inst[b2.prog]) in PSG_NOISE_DRUMS[name] and \
                        _base(inst[a.prog]) not in PSG_NOISE_DRUMS[name] and \
                        not any(s <= at(b2.tick) < e for s, e in wave_spans):
                    choke[id(a)] = b2
    shift_base = {}
    voice_loop = {}
    pitch_top, pitch_len = {}, {}
    if name not in ONE_PCM_SONGS:
        hits = {}
        for notes in chans:
            for n in notes:
                if inst[n.prog] in PCM_PITCHED:
                    pitch_top.setdefault(inst[n.prog], set()).add(n.key)
                    hits.setdefault(inst[n.prog], {}).setdefault(n.key, 0)
                    hits[inst[n.prog]][n.key] += max(1, n.dur) if inst[n.prog] in PCM_VOICE else 1
        for nm, keys in pitch_top.items():
            bases = []
            for k in sorted(keys, reverse=True):
                if not bases or k < bases[-1] - PITCH_SPAN:
                    bases.append(k)
            if True:
                new = pitch_bases(hits[nm], len(bases), PITCH_SPAN if nm in PCM_VOICE else PITCH_SPAN_MAX,
                                  VOICE_COPY_GAP if nm in PCM_VOICE else 1)
                if PITCH_DP_LOG:
                    sh = lambda bs: sum(c * (min(b for b in bs if b >= k) - k) for k, c in hits[nm].items())
                    nsh = lambda bs: sum(c for k, c in hits[nm].items() if k not in bs)
                    tot = sum(hits[nm].values())
                    vprint('pitched %s %s: copies %s -> %s, shifted hits %d%% -> %d%%, shift %.2f -> %.2f semitones a hit'
                          % (name, nm, sorted(bases), sorted(new), 100 * nsh(bases) / tot, 100 * nsh(new) / tot,
                             sh(bases) / tot, sh(new) / tot))
                bases = new
            pitch_top[nm] = bases
    for ci, notes in enumerate(chans):
        for n in notes:
            nm = inst[n.prog]
            if (name, _base(nm)) in INTRO_ONLY and loop is not None and n.tick >= loop:
                continue
            if nm in PCM_VOICE:
                continue
            if nm in PCM_SAMPLES:
                pv = getattr(n, 'pcm_vol', n.vol)
                if name in PCM_RAMP_OWN and nm in PCM_CHANNEL:
                    pv = n.vol
                if name in PCM_RAMP and n.vol < pv * PCM_RAMP[name]:
                    continue
                vol = pv
                bor = None
                scl = None
                if nm in PCM_CHANNEL and nm not in ('FOOTSTEP', 'BREATH') and vol:
                    raw, vol = vol, pcm_vel(name, nm, vol)
                    scl = pcm_scaled(name, nm, raw)
                    bor = SONG_PCM_BORROW.get((name, nm))
                    if bor and abs(math.log(bor[2] / raw)) < abs(math.log(vol / raw)):
                        vol = bor[1]
                    else:
                        bor = None
                frames = SONG_PCM_MAX_FRAMES.get((name, nm), PCM_MAX_FRAMES.get(nm, 600))
                if nm in PCM_LOOP or nm in PCM_KEYOFF:
                    frames = min(frames, max(2, int((at(n.tick + n.dur) - at(n.tick)) / FRAME + 0.5)))
                nx = choke.get(id(n))
                if nx is not None:
                    gap = max(2, int((at(nx.tick) - at(n.tick)) / FRAME + 0.5))
                    nat = len(tail_cut(sample_pcm(nm, n.key))) * 60 / PCM_RATE
                    if gap < min(frames, nat) - 3:
                        frames = gap
                pitched = nm in pitch_top
                ik = (nm, min(b for b in pitch_top[nm] if b >= n.key) if pitched else n.key, vol, frames) + (bor[:1] if bor else ())
                if ik not in index:
                    drum = nm in PCM_DRUMS and name not in ONE_PCM_SONGS and not pitched
                    def make(vol):
                        pcm = sample_pcm(nm, ik[1] + (VOICE_D if pitched and nm not in PCM_VOICE else 0))[:int(PCM_RATE * frames / 60)]
                        lvl = pcm_level(nm)
                        if drum:
                            L = SONG_PCM_SOFT
                            pcm = L * np.tanh(pcm * lvl * PCM_HEADROOM / L) / PCM_HEADROOM * vol / 127
                        else:
                            pcm = pcm * lvl * vol / 127
                        if (nm in PCM_LOOP or nm in PCM_KEYOFF) and nm not in PCM_VOICE:
                            fade = min(len(pcm), int(PCM_RATE * 0.01))
                            pcm[len(pcm) - fade:] *= np.linspace(1, 0, fade)
                        if nm not in PCM_VOICE:
                            pcm = tail_cut(pcm)
                        half = name not in ONE_PCM_SONGS and (nm not in PCM_VOICE or pitched) and (pitched or high_share(pcm) < HALF_RATE_SHARE and not buzzes(pcm))
                        if half:
                            pcm = halved(pcm)
                        return pcm, half
                    pcm, half = make(vol)
                    if not pitched and nm in PCM_CHANNEL and half and vol in PCM_SHIFT:
                        base, bhalf = make(127)
                        if bhalf:
                            shift_base[len(samples)] = (base, PCM_SHIFT[vol])
                    if pitched:
                        pitch_len[len(samples)] = len(pcm)
                        pcm = np.concatenate([pcm, np.zeros(VOICE_PAD if nm in PCM_VOICE else PITCH_PAD)])
                    index[ik] = len(samples)
                    if bor:
                        borrowed[len(samples)] = bor[0]
                    if drum: fixed_ix.add(len(samples))
                    samples.append(pcm)
                    sample_ch.append(0 if pitched else SONG_PCM_CHANNEL.get((name, nm), PCM_CHANNEL[nm]))
                    assert sample_ch[-1] in (0, 1), 'PCM channel 2 is the effects\' (two-channel driver)'
                    sample_half.append(half)
                    sample_inst.append(nm)
                    _meta(len(samples) - 1, kind='pitched' if pitched else 'drum' if drum else 'other', inst=nm, key=ik[1], level=vol, frames=frames, half=bool(half), pitched=bool(pitched), borrow=(bor[0] if bor else None))
                n_cmds = len(tl.cmds)
                tl.t = at(n.tick)
                step = round(256 * 2 ** ((n.key - ik[1] - VOICE_D) / 12)) if pitched else 256
                if step < 255:
                    blocks = -(-pitch_len[index[ik]] * 256 // (32 * step))
                    tl.put('pcm', 4, index[ik], step, pitch_len_arg(blocks, False))
                elif PSG_NOISE_ON and _base(nm) in PSG_NOISE_DRUMS.get(name, ()):
                    if not any(s <= tl.t < e for s, e in wave_spans):
                        noise_hits.append((tl.t, samples[index[ik]], sample_half[index[ik]]))
                    else:
                        PSG_NOISE_UNDER[0] += 1
                else:
                    tl.put('pcm', sample_ch[index[ik]] | (4 if sample_half[index[ik]] else 0), index[ik])
                if scl is not None and len(tl.cmds) > n_cmds:
                    HIT_INFO[tl.cmds[-1][0], tl.cmds[-1][1]] = (nm, scl, vol)
            elif nm in PATCHES:
                fm_notes.append((ci, n))
    for ci, notes in enumerate(chans):
        phrase = []
        for n in notes + [None]:
            if n is not None and inst[n.prog] not in PCM_VOICE:
                continue
            if phrase and (n is None or not phrase[-1].slur or n.tick != phrase[-1].tick + phrase[-1].dur):
                voice_phrase(tl, phrase, inst, at, name, pitch_top, index, samples, sample_ch, sample_half,
                             sample_inst, pitch_len, voice_loop, nxt=n)
                phrase = []
            if n is not None:
                phrase.append(n)
    if pitch_top:
        pri = lambda nm: SONG_PCM_PRIORITY.get((name, nm), PCM_PRIORITY.get(nm, 2))
        hits = sorted((t, q, c[2], c[3] / 256 if len(c) > 3 else 1.0) for t, q, c in tl.cmds if c[0] == 'pcm')
        cum = []
        for k, x in enumerate(samples):
            e = np.asarray(x[:pitch_len.get(k, len(x))], float) ** 2
            cum.append(np.concatenate([np.cumsum(e[::-1])[::-1], [0.0]]))
        rate = [(PCM_RATE / 2 if sample_half[k] else PCM_RATE) / RATE for k in range(len(samples))]
        insts = sorted({sample_inst[ix] for _, _, ix, _ in hits})
        free = [nm for nm in insts if nm not in pitch_top]
        def lost(chan):
            last, out = {}, {nm: [0.0, 0] for nm in insts}
            for t, _, ix, st in hits:
                nm = sample_inst[ix]
                ch = chan[nm]
                p = last.get(ch)
                if p is not None:
                    t0, ix0, st0 = p
                    if t == t0 and pri(nm) <= pri(sample_inst[ix0]):
                        out[nm][0] += cum[ix][0]; out[nm][1] += 1
                        continue
                    n = int((t - t0) * rate[ix0] * st0)
                    out[sample_inst[ix0]][0] += cum[ix0][min(n, len(cum[ix0]) - 1)]
                    if t == t0: out[sample_inst[ix0]][1] += 1
                last[ch] = (t, ix, st)
            return out
        own = {nm: SONG_PCM_CHANNEL.get((name, nm), PCM_CHANNEL[nm]) for nm in insts}
        if any(own[nm] for nm in pitch_top):
            own = {nm: 1 - own[nm] if own[nm] < 2 else own[nm] for nm in insts}
        own.update(SONG_PCM_LAYOUT.get(name, {}))
        ref = lost(own)
        best = (sum(v[0] for v in ref.values()), own)
        if name not in SONG_PCM_LAYOUT:
            for m in range(1 << len(free)) if len(free) <= 10 else []:
                chan = {nm: 0 for nm in pitch_top}
                chan.update({nm: m >> j & 1 for j, nm in enumerate(free)})
                r = lost(chan)
                if all(r[nm][0] <= ref[nm][0] * 1.02 + 1e-6 and r[nm][1] <= ref[nm][1] for nm in free)                         and sum(v[0] for v in r.values()) < best[0] - 1e-6:
                    best = (sum(v[0] for v in r.values()), chan)
        chan = best[1]
        vprint('PCM layout: channel 0 %s, channel 1 %s (sound lost %.0f; in its own layout %.0f)'
              % ('+'.join(nm for nm in insts if not chan[nm]) or '-', '+'.join(nm for nm in insts if chan[nm]) or '-',
                 best[0], sum(v[0] for v in ref.values())))
        for k in range(len(sample_ch)):
            sample_ch[k] = chan.get(sample_inst[k], sample_ch[k])
        tl.cmds = [(t, q, ('pcm', sample_ch[c[2]] | c[1] & ~3) + c[2:] if c[0] == 'pcm' else c) for t, q, c in tl.cmds]
    if use_pcm:
        busy, cur = 0, None
        for t, _, c in sorted(tl.cmds, key=lambda x: (x[0], x[1])):
            if c[0] != 'pcm':
                continue
            e = t + int(len(samples[c[2]]) / (PCM_RATE / 2 if c[1] & 4 else PCM_RATE) * RATE * (256 / c[3] if len(c) > 3 else 1))
            if cur is None or t > cur[1]:
                busy += cur[1] - cur[0] if cur else 0
                cur = [t, e]
            else:
                cur[1] = max(cur[1], e)
        busy += cur[1] - cur[0] if cur else 0
        if busy >= RARE_PCM * at(end):
            nfm = 5
            tl.t = 0
            tl.ym(0, 0x2B, 0x80)
    acts0, slur0 = list(acts), {id(n): n.slur for _, n in fm_notes}
    psg_part, psg_line, psg_ids = None, False, set()
    psg_chord = False
    if PSG_PART and name not in PSG_SONGS:
        with contextlib.redirect_stdout(io.StringIO()):
            over = fm_voices(fm_notes, chans, inst, at, nfm, name, list(acts0), use_pcm)[3]
        if over and PSG_VOICE_ON:
            def alloc(notes):
                with contextlib.redirect_stdout(io.StringIO()):
                    r = fm_voices(notes, chans, inst, at, nfm, name, list(acts0), use_pcm)[0]
                for _, n in fm_notes:
                    n.slur = slur0[id(n)]
                return r
            psg_ids, why = psg_voice_pick(fm_notes, chans, inst, at, name, alloc, nfm)
            def _lost(ids):
                with contextlib.redirect_stdout(io.StringIO()):
                    r = fm_voices([x for x in fm_notes if id(x[1]) not in ids], chans, inst, at, nfm, name,
                                  list(acts0), use_pcm)
                for _, n in fm_notes:
                    n.slur = slur0[id(n)]
                return r[1] + r[2]
            if os.environ.get('PSG_EXPAND', '1') not in ('0', ''):
                _b0 = globals()['PSG_VOICE_BUSY']
                globals()['PSG_VOICE_BUSY'] = float(os.environ.get('PSG_EXPAND_BUSY', '0.75'))
                try:
                    ids2, why2 = psg_voice_pick(fm_notes, chans, inst, at, name, alloc, nfm)
                finally:
                    globals()['PSG_VOICE_BUSY'] = _b0
                if ids2 != psg_ids and _lost(ids2) < _lost(psg_ids):
                    vprint('PSG expand: %d -> %d FM notes lost' % (_lost(psg_ids), _lost(ids2)))
                    psg_ids, why = ids2, why2
            if psg_ids and os.environ.get('PSG_BENEFIT', '1') != '0':
                _by = {}
                for _ci, _n in fm_notes:
                    if id(_n) in psg_ids:
                        _by.setdefault(_ci, []).append(_n)
                _runs = []
                for _ci, _ns in sorted(_by.items()):
                    _ns.sort(key=lambda n: n.tick)
                    _cur = [_ns[0]]
                    for _n in _ns[1:]:
                        if at(_n.tick) - at(_cur[-1].tick + _cur[-1].dur) > RATE:
                            _runs.append(_cur); _cur = []
                        _cur.append(_n)
                    _runs.append(_cur)
                _have = _lost(psg_ids)
                for _r in _runs:
                    _rest = psg_ids - {id(_n) for _n in _r}
                    _l = _lost(_rest)
                    if _l <= _have:
                        vprint('PSG benefit: %.1f-%.1f s (%d notes) saves no FM notes: back on FM' % (
                            at(_r[0].tick) / RATE, at(_r[-1].tick + _r[-1].dur) / RATE, len(_r)))
                        psg_ids, _have = _rest, _l
            if name in PSG_WHOLE:
                _w = {id(n) for _, n in fm_notes if _base(inst[n.prog]) in PSG_WHOLE[name]}
                if _lost(_w) < _lost(psg_ids):
                    psg_ids, why = _w, '%s throughout, %d notes' % ('/'.join(sorted(PSG_WHOLE[name])), len(_w))
            psg_line = bool(psg_ids)
            if psg_ids and name in PSG_STRINGS:
                psg_ids, psg_chord = psg_pair(fm_notes, inst, at, psg_ids)
            vprint('PSG instruments: %s' % why)
        if over and not psg_line and PSG_PART_WHOLE:
            psg_part, rows = psg_part_pick(fm_notes, chans, inst, at, name)
            vprint('PSG part: %s (candidates: %s)' % ('channel %d' % (psg_part + 1) if psg_part is not None else 'none',
                  ', '.join('ch%d rank %.2f edge %d%%' % (ci + 1, r, round(100 * sh)) for ci, r, sh in rows) or 'none'))
        for _, n in fm_notes:
            n.slur = slur0[id(n)]
    share_notes = [x for x in fm_notes if (id(x[1]) not in psg_ids if psg_line else x[0] != psg_part)]
    acts, dropped, stolen, over = fm_voices(share_notes, chans, inst, at, nfm, name, list(acts0), use_pcm)
    if os.environ.get('FM_SHARE', '1') != '0' and name not in FM_SHARE_OFF and name not in PSG_SONGS and name not in NOISE_DAC_SONGS:
        import fm_share
        _r = fm_share.apply(sys.modules[__name__], share_notes, chans, inst, at, nfm, name, acts0, use_pcm, tl, samples,
                            at(end), slur0, (acts, dropped, stolen, over))
        if _r:
            acts, dropped, stolen, over, _log, _picked = _r
            vprint(_log)
            for _, _, _k, _ps, _pe, _b in _picked:
                if _k == 5 and nfm == 5:
                    tl.t = max(0, _ps - int(fm_share.DAC_GAP * RATE)); tl.ym(0, 0x2B, 0)
                    tl.t = min(_b + int(fm_share.DAC_GAP * RATE), _pe + int(RELEASE_GUARD * RATE)); tl.ym(0, 0x2B, 0x80)
    arp_runs = psg_arp_pick(fm_notes, inst, at, name, acts, over, psg_ids, nfm, slur0) if PSG_ARP else []
    arp_ids = {id(n) for _, ns in arp_runs for n in ns}
    over = [row for row in over if id(row[1]) not in arp_ids]
    dropped -= len(arp_ids)
    if arp_runs:
        vprint('PSG runs: %d left-out notes in %d runs to the PSG (%s)' % (len(arp_ids), len(arp_runs), ', '.join(
            '%s %.1f s' % (inst[ns[0].prog], at(ns[0].tick) / RATE) for _, ns in arp_runs)))
    pair = {}
    for i, a in enumerate(acts):
        if a[2] == 'on':
            pair[id(a)] = acts[i + 1] if i + 1 < len(acts) and acts[i + 1][2] == 'off' and acts[i + 1][4] is a[4] else None
    early, gone, cur = 0, set(), {}
    for a in sorted((a for a in acts if a[2] == 'on'), key=lambda a: (a[0], a[1])):
        prev = cur.get(a[5])
        cur[a[5]] = a
        off = pair[id(prev)] if prev else None
        if off is not None and len(off) == 6 and 2 * FRAME <= a[0] - off[0] < KEEP_GAP * FRAME:
            off.append('keep')
        if off is None or off[0] < a[0] - 2 * FRAME:
            continue
        t = a[0] - int(FRAME) - 1
        if t > prev[0] + FRAME:
            off[0] = t
            if len(off) == 6:
                off.append('fast')
            early += 1
        elif off[0] - prev[0] < FRAME or t <= prev[0]:
            gone.update((id(prev), id(off)))
    for a in cur.values() if loop is not None else ():
        off = pair[id(a)]
        if off is not None and len(off) == 6 and at(end) - off[0] >= LONG_REST * RATE:
            off.append('long')
    acts = [a for a in acts if id(a) not in gone]
    def level(v, ci, nm, pan, psg=False):
        g = SONG_PART_VOL.get((name, ci + 1, _base(nm)), 1.0)
        if psg:
            g = SONG_PART_VOL.get((name, ci + 1, _base(nm) + '@PSG'), g)
        return min(127., 127 * ff6_level(v, master, pan) / top * SONG_VOL.get((name, _base(nm)), 1.0)
                   * SONG_CH_VOL.get((name, ci + 1), 1.0) * g)
    held = []
    for a in acts:
        n = a[4]
        if a[2] != 'on' or a[4] is None or inst[n.prog] in FIXED_KEY or not getattr(n, 'vline', None):
            continue
        off = pair.get(id(a))
        end_s = off[0] if off is not None else at(n.tick + n.dur)
        pts = n.vline
        if not any(n.tick < t < n.tick + n.dur for t, _ in pts) and            not any(t0 <= n.tick < t1 and v0 != v1 for (t0, v0), (t1, v1) in zip(pts, pts[1:])):
            continue
        att = vol_att(level(note_vol(pts, n.tick), a[3], inst[n.prog], n.pan))
        for t in range(n.tick + 1, n.tick + n.dur):
            ts = at(t)
            if ts >= end_s:
                break
            v = level(note_vol(pts, t), a[3], inst[n.prog], n.pan)
            if vol_att(v) != att:
                att = vol_att(v)
                held.append([ts, 2, 'vol', a[3], n, a[5], v])
    for a in acts:
        n = a[4]
        if a[2] != 'on' or n is None or not getattr(n, 'glides', None) or inst[n.prog] in FIXED_KEY:
            continue
        k0 = n.key + SOUNDING + OCTAVE.get(inst[n.prog], 0) + SONG_OCTAVE.get((name, _base(inst[n.prog])), 0)
        off = pair.get(id(a))
        end_s = off[0] if off is not None else at(n.tick + n.dur)
        for g0, ticks, semis in n.glides:
            f0, f1 = note_freq(k0), note_freq(k0 + semis)
            k0 += semis
            last = None
            for t in range(1, min(ticks, n.dur - g0) + 1):
                ts = at(n.tick + g0 + t)
                if ts >= end_s:
                    break
                if last is not None and ts - last < FRAME:
                    continue
                last = ts
                held.append([ts, 2, 'freq', a[3], n, a[5], f0 + (f1 - f0) * t / ticks])
    if any(h[2] == 'freq' for h in held):
        vprint('%d glissando steps' % sum(1 for h in held if h[2] == 'freq'))
    acts += held
    acts.sort(key=lambda a: (a[0], a[1]))
    if held:
        vprint('%d FM volume changes in held notes' % len(held))
    if early:
        vprint('%d key-offs a frame before the next note, released fast' % early)
    loop_s, looped = (at(loop), False) if loop is not None else (None, True)
    LAST_LOST[0] = (dropped + stolen, dropped)
    if dropped or stolen:
        vprint('%d notes cut short for others, %d left out (no FM channel free)' % (stolen, dropped))
    if USE_PSG and over and name not in PSG_SONGS:
        rank = part_rank(chans, inst)
        busy = {v: None for v in PSG_VOICES}
        placed = lost_psg = 0
        psg_plan = []
        for ci, n, s0, e0 in sorted(over, key=lambda x: (x[2], -rank.get(x[0], 0))):
            nm = inst[n.prog]
            free = [v for v in PSG_VOICES if busy[v] is None or busy[v][0] <= s0]
            if not free:
                def left(v):
                    r = busy[v][1]
                    return r * math.exp(-(s0 - busy[v][2]) / RATE / DECAY_S) if _base(nm) in DECAYING else r
                low = min(PSG_VOICES, key=left)
                if left(low) >= rank.get(ci, 0):
                    lost_psg += 1
                    continue
                free = [low]
            v = free[0]
            if PSG_CALIB.get(_base(nm), PSG_CALIB.get(nm)) is None:
                lost_psg += 1
                continue
            key = n.key + SOUNDING + OCTAVE.get(nm, 0) - BANK_NOTE.get(nm, 0) + SONG_OCTAVE.get((name, _base(nm)), 0)
            frames = max(1, int(round((e0 - s0) / FRAME)))
            psg_plan.append((v, s0, key, level(n.vol, ci, nm, n.pan), nm, n, frames))
            busy[v] = (e0, rank.get(ci, 0), s0)
            placed += 1
        for v in PSG_VOICES:
            mine = sorted((p for p in psg_plan if p[0] == v), key=lambda p: p[1])
            for i, p in enumerate(mine):
                psg_note_writes(tl, *p, cut=mine[i + 1][1] if i + 1 < len(mine) else None)
        vprint('PSG overflow: %d of the %d left-out notes on PSG tones %s (%d still out)' % (
            placed, len(over), '/'.join(map(str, PSG_VOICES)), lost_psg))
    waves, together = [], {}
    for ci, n in sorted(wave_notes, key=lambda x: x[1].tick):
        nm = inst[n.prog]
        frames = max(1, int(round((at(n.tick + n.dur) - at(n.tick)) / FRAME)))
        hz = PSG_NOISE_FIXED_HZ.get(name) or note_freq(n.key) * PSG_NOISE_WAVE_FAC
        p = max(1, min(1023, int(round(PSG_CLOCK / (32 * hz)))))
        lv = -vol_att(max(1, int(level(n.vol, ci, nm, n.pan)))) * 0.75 - PSG_NOISE_WAVE_DB \
            - PSG_NOISE_WAVE_TRIM.get(name, 0.0)
        pw = [10 ** ((lv + e) / 10) if e > -60 else 0.0 for e in psg_env(nm, n, frames)]
        t0 = at(n.tick)
        if t0 in together:
            q = together[t0][0]
            q[:] = [a + b2 for a, b2 in zip(q + [0.0] * (len(pw) - len(q)), pw + [0.0] * (len(q) - len(pw)))]
        else:
            together[t0] = [pw, p]
    for t0, (pw, p) in sorted(together.items()):
        waves.append((t0, p, [15 if q <= 1e-6 else min(15, max(0, int(round(-10 * math.log10(q) / 2)))) for q in pw]))
    if noise_hits or waves:
        PSG_NOISE_LOST[0] = 0
        psg_noise_writes(tl, noise_hits, PSG_NOISE_TRIM.get(name, 0.0), waves)
        vprint('PSG noise drums: %d hits (%s), %d noise waveform notes; %d hits under one starting with them' % (
            len(noise_hits), '/'.join(sorted(PSG_NOISE_DRUMS.get(name, ()))), len(waves), PSG_NOISE_LOST[0])
            + (', %d under a noise waveform note left out' % PSG_NOISE_UNDER[0] if PSG_NOISE_UNDER[0] else ''))
    if psg_line:
        mine = sorted(((ci, n) for ci, n in fm_notes if id(n) in psg_ids), key=lambda x: x[1].tick)
        tones = sorted({ci for ci, _ in mine})
        chord = psg_chord
        stop = at(end) - 1 if loop is not None and name in PSG_STRINGS else None
        for tc in (tones if chord else [None]):
            part = [(c, n) for c, n in mine if tc is None or c == tc]
            for i, (ci, n) in enumerate(part):
                c = ci
                nm = inst[n.prog]
                s0, e0 = at(n.tick), at(n.tick + n.dur)
                psg_part_writes(tl, tones.index(tc) if chord else PSG_PART_VOICE, s0, heard_key(name, inst, n),
                                level(n.vol, c, nm, n.pan, True), nm, n, max(1, int(round((e0 - s0) / FRAME))), at,
                                master, cut=at(part[i + 1][1].tick) if i + 1 < len(part) else stop,
                                voicing=() if chord else PSG_VOICE[_base(nm)] or (), solo=chord)
        if stop is not None:
            tl.t = stop
            for v in ((range(len(tones))) if chord else (PSG_PART_VOICE, PSG_PART_OCT_VOICE)):
                tl.psg(0x90 | v << 5 | 15)
        vprint('PSG instruments: %d notes on PSG tones %s, %d still left out' % (
            len(mine), '/'.join(str(v) for v in range(len(tones))) if chord else '0-1', len(over)))
    elif psg_part is not None:
        mine = sorted((n for ci, n in fm_notes if ci == psg_part), key=lambda n: n.tick)
        PSG_PART_OCT_LOG[:] = [0, 0, 0.0]
        for i, n in enumerate(mine):
            nm = inst[n.prog]
            s0, e0 = at(n.tick), at(n.tick + n.dur)
            psg_part_writes(tl, PSG_PART_VOICE, s0, heard_key(name, inst, n), level(n.vol, psg_part, nm, n.pan), nm, n,
                            max(1, int(round((e0 - s0) / FRAME))), at, master,
                            cut=at(mine[i + 1].tick) if i + 1 < len(mine) else None)
        vprint('PSG part: %d notes on PSG tone %d, %d still left out' % (len(mine), PSG_PART_VOICE, len(over)))
        vprint('PSG octave tone (%s): %d notes, %d an octave down, top note %.0f Hz; %d frames late' % (name,
            *PSG_PART_OCT_LOG, PSG_PART_OCT_DELAY))
    for ci, ns in arp_runs:
        for j, n in enumerate(ns):
            nm = inst[n.prog]
            s, e = at(n.tick), at(n.tick + n.dur)
            cut = min(e, at(ns[j + 1].tick)) if j + 1 < len(ns) else e
            psg_part_writes(tl, PSG_PART_VOICE, s, heard_key(name, inst, n),
                            level(n.vol, ci, nm, n.pan, True), nm, n,
                            max(1, int(round((e - s) / FRAME))), at, master,
                            cut=cut, voicing=PSG_ARP_VOICE[_base(nm)])
            tl.t = cut
            for voice in (PSG_PART_VOICE, PSG_PART_OCT_VOICE):
                tl.psg(0x90 | voice << 5 | 15)
    for s, _, kind, ci, n, k, *fast in acts:
        if not looped and s >= loop_s:
            for fm in fms:
                fm.patch = fm.vol = fm.pms = fm.lr = None
                if LOOP_KEYON:
                    fm.slur = False
            looped = True
        tl.t = s
        fm = fms[k]
        nm = inst[n.prog]
        if kind == 'on':
            legato = fm.on and fm.slur
            attack = n.attack if n.attack is not None else SONG_ATTACK.get((name, _base(nm)))
            drum = nm in FIXED_KEY
            fm.set_patch(nm, level(n.vol, ci, nm, n.pan),
                         False if drum else attack,
                         None if drum else n.release, (at(n.tick + n.dur) - at(n.tick)) * 1000 / RATE)
            fm.pan(0xC0 if k == 5 and (use_pcm or name not in NO_SFX_SONGS) else
                   pan_lr(n.pan, SONG_PAN_SPLIT.get(name, PAN_SPLIT)))
            pms = vib_pms(nm, n.vib)
            if not legato:
                fm.lfo(0)
            fm.freq(note_freq(FIXED_KEY[nm] if nm in FIXED_KEY else
                              n.key + SOUNDING + OCTAVE.get(nm, 0) + SONG_OCTAVE.get((name, _base(nm)), 0)))
            if pms:
                t_on = at(n.tick + n.vib[0])
                if t_on < at(n.tick + n.dur):
                    tl.t = t_on
                    fm.lfo(pms)
                    fm.pms = None
                    tl.t = s
            if not legato:
                if fm.on:
                    fm.key(False)
                fm.key(True)
            if not drum:
                for t_r, r in getattr(n, 'release_at', ()):
                    if n.tick < t_r < n.tick + n.dur:
                        tl.t = at(t_r)
                        for k in CARRIERS[fm.ops[0]]:
                            fm.reg(0x70, k, snes_sr_d2r(r))
                        fm.patch = None
                tl.t = s
            fm.slur = n.slur
            fm.owner = n
        elif kind == 'vol':
            if fm.on and fm.owner is n:
                fm.set_vol(fast[0])
        elif kind == 'freq':
            if fm.on and fm.owner is n:
                fm.freq(fast[0])
        elif fm.on and fm.owner is n:
            if loop is None and n.tick + n.dur >= end:
                fm.end_release()
            elif fast == ['long']:
                fm.release_long()
            elif fast == ['fast']:
                fm.release_fast()
            elif not fast:
                fm.release_own()
            fm.key(False)
    if name not in ONE_PCM_SONGS and samples:
        first, gone, mixed, nmix = {}, set(), {}, 0
        for k, (t, q, c) in enumerate(tl.cmds):
            if c[0] != 'pcm':
                continue
            key = (t, c[1] & 3)
            if key in first:
                j = first[key]
                pri = lambda nm: SONG_PCM_PRIORITY.get((name, nm), PCM_PRIORITY.get(nm, 2))
                a_, b_ = tl.cmds[j][2][2], c[2]
                if (name, frozenset((sample_inst[a_], sample_inst[b_]))) in SONG_PCM_MIX and len(c) == 3 == len(tl.cmds[j][2]):
                    mk = (min(a_, b_), max(a_, b_))
                    if mk not in mixed:
                        fa = lambda ix: np.repeat(samples[ix], 2) if sample_half[ix] else samples[ix]
                        xa, xb = fa(a_), fa(b_)
                        m_ = np.zeros(max(len(xa), len(xb)))
                        m_[:len(xa)] += xa
                        m_[:len(xb)] += xb
                        top = float(np.abs(m_).max())
                        if top > 1.0: m_ /= top
                        m_, hm_ = mix_rate(m_)
                        samples.append(m_); sample_ch.append(c[1] & 3); sample_half.append(hm_)
                        sample_inst.append(sample_inst[a_] + '+' + sample_inst[b_])
                        _meta(len(samples) - 1, kind='premix', sub='song_mix', inst=sample_inst[-1], half=hm_, comps=_comps(a_, b_))
                        mixed[mk] = len(samples) - 1
                    tj, qj, cj = tl.cmds[j]
                    tl.cmds[j] = (tj, qj, ('pcm', (cj[1] & ~4) | (4 if sample_half[mixed[mk]] else 0), mixed[mk]))
                    gone.add(k)
                    nmix += 1
                elif pri(sample_inst[c[2]]) > pri(sample_inst[tl.cmds[j][2][2]]):
                    gone.add(j)
                    first[key] = k
                else:
                    gone.add(k)
            else:
                first[key] = k
        if nmix:
            vprint('PCM: %d hit pairs mixed into %d samples (SONG_PCM_MIX)' % (nmix, len(mixed)))
        if gone:
            tl.cmds = [c for k, c in enumerate(tl.cmds) if k not in gone]
            vprint('%d PCM hits under another on their channel left out' % (len(gone) - nmix))
    if name not in ONE_PCM_SONGS and samples and PCM_CUT_MIN:
        pcm_cut_stubs(name, tl, samples, sample_ch, sample_half, sample_inst, fixed_ix)
    if name in ONE_PCM_SONGS and samples:
        samples, sample_ch = one_pcm_channel(tl, samples)
    if samples:
        peak = {}
        for pcm, ch in zip(samples, sample_ch):
            peak[ch] = max(peak.get(ch, 0), float(np.abs(pcm).max()) if len(pcm) else 0)
        def _span(over=None):
            hits = sorted((t, c[1] & 3, c[2], c[3] / 256 if len(c) > 3 else 1) for t, _, c in tl.cmds if c[0] == 'pcm')
            sp = {}
            for k, (t, ch, ix, st) in enumerate(hits):
                rate = (PCM_RATE / 2 if sample_half[ix] else PCM_RATE) * st
                e = t + len(samples[ix]) / rate * RATE
                nxt = next((h[0] for h in hits[k + 1:] if h[1] == ch), None)
                if nxt is not None: e = min(e, nxt)
                x = np.abs(samples[ix])
                for fr in range(int(t // FRAME), int(e // FRAME) + 1):
                    a0, a1 = (max(fr * FRAME, t) - t) / RATE * rate, (min((fr + 1) * FRAME, e) - t) / RATE * rate
                    seg = x[int(a0):max(int(a0) + 1, int(np.ceil(a1)))]
                    if len(seg): sp[fr, ch] = max(sp.get((fr, ch), 0), float(seg.max()))
            tot = {fr: sum(sp.get((fr, ch), 0) for ch in peak) for fr in {f for f, _ in sp}}
            if over is not None: over.update(fr for fr, v in tot.items() if v * PCM_HEADROOM > 1.02)
            return max(tot.values(), default=0)
        if name in PREMIX_SONGS:
            premix(name, tl, samples, sample_ch, sample_half, sample_inst, fixed_ix)
        for _ in range(4 if PCM_LEVEL_MERGE else 0):
            over = set()
            if name in ONE_PCM_SONGS or _span(over) * PCM_HEADROOM <= 1.02:
                break
            pcm_k = sorted((t, k) for k, (t, _, c) in enumerate(tl.cmds) if c[0] == 'pcm')
            pair = next(((k1, k2) for (t1, k1), (t2, k2) in zip(pcm_k, pcm_k[1:]) if int(t1 // FRAME) == int(t2 // FRAME)
                         and int(t1 // FRAME) in over and tl.cmds[k1][2][1] & 3 != tl.cmds[k2][2][1] & 3
                         and len(tl.cmds[k1][2]) == 3 == len(tl.cmds[k2][2])), None)
            if pair is None:
                break
            (t1, q1, c1), (t2, _, c2) = tl.cmds[pair[0]], tl.cmds[pair[1]]
            hr = bool(sample_half[c1[2]] and sample_half[c2[2]])
            full = lambda ix: samples[ix] if hr or not sample_half[ix] else np.repeat(samples[ix], 2)
            x1, x2 = full(c1[2]), full(c2[2])
            d = int(round((t2 - t1) / RATE * PCM_RATE / (2 if hr else 1)))
            mix = np.zeros(max(len(x1), d + len(x2)))
            mix[:len(x1)] += x1
            mix[d:d + len(x2)] += x2
            top = float(np.abs(mix).max()) * PCM_HEADROOM
            if top > 1.0:
                mix /= top
            if c1[2] in fixed_ix and c2[2] in fixed_ix: fixed_ix.add(len(samples))
            keep, gone = (pair[0], pair[1]) if len(x1) >= len(x2) else (pair[1], pair[0])
            tk, qk, ck = tl.cmds[keep]
            samples.append(mix); sample_ch.append(ck[1] & 3); sample_half.append(hr)
            sample_inst.append(sample_inst[c1[2]] + '+' + sample_inst[c2[2]])
            _meta(len(samples) - 1, kind='premix', sub='merge', inst=sample_inst[-1], half=bool(hr), comps=_comps(c1[2], c2[2]))
            tl.cmds[keep] = (t1, qk, ('pcm', ck[1] & 3 | (4 if hr else 0), len(samples) - 1))
            del tl.cmds[gone]
            vprint('PCM: %s mixed into one sample (they start together)' % sample_inst[-1])
        total = sum(peak.values()) if name in ONE_PCM_SONGS else _span()
        g = 1.0 if name in ONE_PCM_SONGS else PCM_HEADROOM
        if total * g > 1.02:
            g = 1.0 / total
        if g < 1:
            vprint('PCM channels peak at %.2f together: scaled by %.2f' % (total, g))
        bad = [(t, c) for t, _, c in tl.cmds if c[0] == 'pcm' and bool(c[1] & 4) != bool(name not in ONE_PCM_SONGS and sample_half[c[2]])]
        assert not bad, '%s: PCM hits whose half-rate bit is not their sample bit: %s' % (name, bad[:4])
        if borrowed:
            L = globals().get('_SOFT_L', SONG_PCM_SOFT)
            assert not borrowed or g == PCM_HEADROOM, name + ': SONG_PCM_BORROW needs the shared level'
            Gs = [None if i in fixed_ix else borrowed.get(i) and 1.0 for i in range(len(samples))]
            samples = [L * np.tanh(np.asarray(pcm) * g * G / L) / g if G else pcm for G, pcm in zip(Gs, samples)]
            shift_base = {i: (L * np.tanh(np.asarray(b) * g * Gs[i] / L) / g if Gs[i] else b, n) for i, (b, n) in shift_base.items()}
            vprint('PCM: x%s with a soft limit at %.2f (SONG_PCM_BORROW%s)' % ('/'.join('%.2f' % G for G in sorted(set(filter(None, Gs)))),
                  L, ', %d borrowed' % len(borrowed)))
        if fixed_ix and g != PCM_HEADROOM:
            vprint('PCM: the drums kept at the one drum level (0iy), the other PCM at %.2f' % g)
        samples = [bytes((np.clip(np.round(pcm * (PCM_HEADROOM if i in fixed_ix else g) * 127), -127, 127) + 128).astype(np.uint8))
                   for i, pcm in enumerate(samples)]
        sample_level, sample_base = [0] * len(samples), [None] * len(samples)
        for i, (base, n) in shift_base.items():
            b = bytes((np.clip(np.round(base * (PCM_HEADROOM if i in fixed_ix else g) * 127), -127, 127) + 128).astype(np.uint8))
            x = np.frombuffer(samples[i], np.uint8).astype(int) - 128
            y = (np.frombuffer(b, np.uint8).astype(int) - 128) >> n
            m = max(len(x), len(y))
            d = np.pad(x, (0, m - len(x))) - np.pad(y, (0, m - len(y)))
            if np.sqrt(np.mean(d * d)) <= 1 and np.abs(d).max() <= 2:
                sample_level[i], sample_base[i] = n, b
            else:
                vprint('PCM_SHIFT: %s x1/%d keeps its own bytes (rms %.2f, max %d LSB)' % (sample_inst[i], 1 << n,
                      np.sqrt(np.mean(d * d)), np.abs(d).max()))
        if any(sample_level):
            vprint('PCM: %d copies play a louder copy shifted (PCM_SHIFT), %d KB' % (
                sum(map(bool, sample_level)), sum(len(samples[i]) for i in range(len(samples)) if sample_level[i]) // 1024))
        used = sorted({c[2] for _, _, c in tl.cmds if c[0] == 'pcm'})
        if len(used) < len(samples):
            remap = {old: new for new, old in enumerate(used)}
            tl.cmds = [(t, q, ('pcm', c[1], remap[c[2]]) + c[3:] if c[0] == 'pcm' else c) for t, q, c in tl.cmds]
            samples = [samples[i] for i in used]
            sample_inst = [sample_inst[i] for i in used]
            if RECORD_META:
                _old = dict(SAMPLE_META); SAMPLE_META.clear()
                SAMPLE_META.update({new: _old[old] for new, old in enumerate(used) if old in _old})
            sample_level = [sample_level[i] for i in used]
            sample_base = [sample_base[i] for i in used]
        vprint('PCM: %d distinct samples, %d KB' % (len(samples), sum(map(len, samples)) // 1024))
    global LAST_INDEX, LAST_INST, LAST_LEVEL, LAST_BASE
    LAST_INDEX = index
    LAST_LEVEL = locals().get('sample_level') or [0] * len(samples)
    LAST_BASE = locals().get('sample_base') or [None] * len(samples)
    LAST_INST = sample_inst
    return tl, samples, at(loop) if loop is not None else None, at(end) + (int(END_TAIL * RATE) if loop is None else 0)
SLOT_GRID = range(1, 21)
PCM_FITTED = ('drum', 'pitched', 'other')
def pcm_group(m):
    return (m.get('inst'), m.get('key'), m.get('frames'), bool(m.get('half')), bool(m.get('pitched')), m.get('borrow'))
def pcm_hits(tl, samples):
    uses = {}
    for k, (t, q, c) in enumerate(tl.cmds):
        if c[0] == 'pcm':
            uses.setdefault(c[2], []).append(k)
    out = []
    for ix, ks in sorted(uses.items()):
        m = SAMPLE_META.get(ix)
        if not m or m.get('kind') not in PCM_FITTED or ix >= len(samples):
            continue
        info = [HIT_INFO.get((tl.cmds[k][0], tl.cmds[k][1])) for k in ks]
        if any(i is None or i[0] != m.get('inst') for i in info):
            continue
        pk = int(np.abs(np.frombuffer(bytes(samples[ix]), np.uint8).astype(int) - 128).max())
        if not pk:
            continue
        out += [dict(k=k, ix=ix, g=pcm_group(m), amp=pk * i[1] / i[2], peak=pk) for k, i in zip(ks, info)]
    return out
def pitch_plain(tl, samples, own):
    n = 0
    for k, (t, q, c) in enumerate(tl.cmds):
        if c[0] == 'pcm' and len(c) == 3 and c[1] & 7 == 4 and c[2] in own:
            blocks = -(-(len(samples[c[2]]) - PITCH_PAD) * 256 // (32 * 255))
            tl.cmds[k] = (t, q, c + (255, pitch_len_arg(blocks, False)))
            n += 1
    return n
def pcm_references(songs):
    best = {}
    for samples, hits in songs:
        for h in hits:
            key = (h['amp'], len(samples[h['ix']]))
            if h['g'] not in best or key > best[h['g']][0]:
                best[h['g']] = (key, bytes(samples[h['ix']]), h['peak'], h['amp'])
    ref = {}
    for g, (_, b, pk, amp) in best.items():
        r = amp / pk
        if abs(r - 1) > 0.01:
            x = np.frombuffer(b, np.uint8).astype(float) - 128
            b = bytes((np.clip(np.round(x * r), -127, 127) + 128).astype(np.uint8))
        ref[g] = (b, amp)
    return ref
def pcm_slot_levels(db):
    import itertools
    x = np.asarray(db, float)
    if not len(x):
        return 0, 0, []
    best = None
    for a, b in itertools.combinations(SLOT_GRID, 2):
        e = float(np.abs(x[:, None] - np.array([0.0, -2.0 * a, -2.0 * b])[None, :]).min(1).mean())
        if best is None or e < best[0]:
            best = (e, a, b)
    _, a, b = best
    use = np.abs(x[:, None] - np.array([0.0, -2.0 * a, -2.0 * b])[None, :]).argmin(1)
    return (a if (use == 1).any() else 0), (b if (use == 2).any() else 0), [int(u) for u in use]
SONG_PCM_BOOST = {('slam_shuffle', 'HIHAT_CLOSED'): 2}
def pcm_apply(tl, samples, hits, ref, name=None):
    if not hits:
        return 0, 0
    db = [20 * math.log10(h['amp'] / ref[h['g']][1]) for h in hits]
    boost = {g: SONG_PCM_BOOST[name, g[0]] for g in {h['g'] for h in hits} if (name, g[0]) in SONG_PCM_BOOST}
    if boost:
        assert len(set(boost.values())) == 1 and 1 <= min(boost.values()) <= 3, boost
        rest = [i for i, h in enumerate(hits) if h['g'] not in boost]
        x = np.array([db[i] for i in rest], float)
        a = 0
        if len(x):
            a = min(SLOT_GRID, key=lambda k: float(np.abs(x[:, None] - np.array([0.0, -2.0 * k])[None, :]).min(1).mean()))
        use = [2] * len(hits)
        for i in rest:
            use[i] = int(abs(db[i] + 2.0 * a) < abs(db[i]))
        a = a if 1 in use else 0
        b = -next(iter(boost.values()))
    else:
        a, b, use = pcm_slot_levels(db)
    _err = {}
    for h, d, u in zip(hits, db, use):
        _err.setdefault(h['g'], []).append((0.0, -2.0 * a, -2.0 * b)[u] - d)
    vprint('  slot error by group (mean / max abs dB): %s' % ', '.join('%s %+.1f / %.1f' % (g, np.mean(e), np.abs(e).max())
                                                                     for g, e in sorted(_err.items(), key=lambda x: str(x[0]))))
    for h, u in zip(hits, use):
        t, q, c = tl.cmds[h['k']]
        assert c[1] & ~7 == 0, c
        if len(c) > 3:
            u = 0
        c = ('pcm', c[1] | u << 3) + c[2:]
        if len(c) > 3:
            assert len(c) == 5 and c[1] & 7 == 4, c
            blocks = lambda n: -(-n * 256 // (32 * c[3]))
            assert c[4] == pitch_len_arg(blocks(len(samples[h['ix']]) - PITCH_PAD), False), (c, len(samples[h['ix']]))
            c = c[:4] + (pitch_len_arg(blocks(len(ref[h['g']][0]) - PITCH_PAD), False),)
        tl.cmds[h['k']] = (t, q, c)
    for h in hits:
        samples[h['ix']] = ref[h['g']][0]
    return a, b
def to_c(name, xgm_path, out_dir):
    data = compile_xgm(open(xgm_path, 'rb').read())
    open(xgm_path[:-4] + '.xgc', 'wb').write(data)
    ident = name + '_music'
    rows = ',\n    '.join(', '.join('0x%02X' % b for b in data[i:i + 32]) for i in range(0, len(data), 32))
    open(os.path.join(out_dir, ident + '.c'), 'w').write(
        '/* %s */\n'
        '#include <genesis.h>\n\nconst u8 %s[%d] __attribute__((aligned(256), section(".text.z80"))) = {\n    %s\n};\n'
        % (name, ident, len(data), rows))
    open(os.path.join(out_dir, ident + '.h'), 'w').write(
        '\n#pragma once\n#include <genesis.h>\n\n'
        'extern const u8 %s[%d];\n' % (ident, len(data)))
    return len(data)
if __name__ == '__main__':
    tl, samples, loop_t, end_t = render(sys.argv[1])
    vgm = vgm_file(tl, samples, loop_t, end_t)
    open(sys.argv[2], 'wb').write(vgm)
    print('%s: %d bytes, loop %s' % (sys.argv[2], len(vgm), '%.1f s' % ((end_t - loop_t) / RATE) if loop_t is not None else 'none'))
    if len(sys.argv) > 3:
        xgm_path = sys.argv[2][:-4] + '.xgm'
        xgm = xgm_file(tl, samples, loop_t, end_t)
        open(xgm_path, 'wb').write(xgm)
        print('%s: %d bytes; XGM2 packed: %d bytes' % (xgm_path, len(xgm), to_c(sys.argv[1], xgm_path, sys.argv[3])))
