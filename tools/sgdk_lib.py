import hashlib, os, shutil, subprocess, sys, re
PATCH_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sgdk_patch', 'xgm2')
PATCH_BASE = {'drv_xgm2.s80': '48d033c17defb1b8fc7dbfcadd960dcc3b34ab236d201a0870e2601078de29dc'}

DMA_HELPERS = r'''
#define FF6_VB_LINES 38
static inline u16 ff6_vcount(void)
{
    u8 a = *(vu8 *) VDP_HVCOUNTER_PORT, b;
    while ((b = *(vu8 *) VDP_HVCOUNTER_PORT) != a) a = b;
    return a;
}
static u16 ff6_vbLine(u16 guess)
{
    while (*(vu16 *) VDP_CTRL_PORT & 2);
    if (!VDP_getEnable()) return 0xFFFF;
    u16 v = ff6_vcount();
    if (v < 0xE0) return FF6_VB_LINES + v;
    if (v < 0xE5) return v - 0xE0;
    if (v >= 0xEB) return v - 0xDA;
    return guess >= v - 0xDD ? v - 0xDA : v - 0xE0;
}
static u32 ff6_cmdAt(u32 cmd, u16 adr)
{
    return (cmd & 0xC00000F0) | ((u32) (adr & 0x3FFF) << 16) | (adr >> 14);
}

static void ff6_dmaPiece(u32 cmd, u16 adr, u32 from, u16 len, u16 step)
{
    if (!len) return;
    vu16 *pw = (vu16 *) VDP_CTRL_PORT;
    vu32 *pl = (vu32 *) VDP_CTRL_PORT;
    u32 c = ff6_cmdAt(cmd, adr) | 0x80;
    u16 sr;
    from >>= 1;
    __asm__ volatile ("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d" (sr) :: "cc", "memory");
    *pl = ((u32) (0x9300 | (len & 0xFF)) << 16) | 0x9400 | (len >> 8);
    *pl = ((u32) (0x9600 | ((from >> 8) & 0xFF)) << 16) | 0x8F00 | step;
    *pl = ((u32) (0x9700 | ((from >> 16) & 0x7F)) << 16) | 0x9500 | (from & 0xFF);
    *pw = c >> 16;
    *pw = c;
    __asm__ volatile ("move.w %0,%%sr" :: "d" (sr) : "cc", "memory");
}
static void ff6_cpuCopy(u32 cmd, u16 adr, const u16 *src, u16 len, u16 step)
{
    vu16 *pw = (vu16 *) VDP_CTRL_PORT;
    vu32 *pl = (vu32 *) VDP_CTRL_PORT;
    vu32 *pd = (vu32 *) VDP_DATA_PORT;
    while (len) {
        u16 n = len > 16 ? 16 : len;
        u16 sr;
        __asm__ volatile ("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d" (sr) :: "cc", "memory");
        *pw = 0x8F00 | step;
        *pl = ff6_cmdAt(cmd, adr) & ~0x80;
        const u32 *s2 = (const u32 *) src;
        for (u16 i = n >> 1; i; i--) *pd = *s2++;
        if (n & 1) *(vu16 *) VDP_DATA_PORT = *(const u16 *) s2;
        __asm__ volatile ("move.w %0,%%sr" :: "d" (sr) : "cc", "memory");
        src += n;
        adr += n * step;
        len -= n;
    }
    *pw = 0x8F00 | VDP_getAutoInc();
}
static void NO_INLINE ff6_doDmaFastRaw(u8 location, void* from, u16 to, u16 len, s16 step);
void NO_INLINE DMA_doDmaFast(u8 location, void* from, u16 to, u16 len, s16 step)
{
    if (len && VDP_getEnable() && ff6_vcount() < 0xE0) {
        if (step != -1) VDP_setAutoInc(step);
        ff6_cpuCopy(location == DMA_CRAM ? VDP_WRITE_CRAM_ADDR(0) : location == DMA_VSRAM ? VDP_WRITE_VSRAM_ADDR(0)
                    : VDP_WRITE_VRAM_ADDR(0), to, (const u16 *) from, len, VDP_getAutoInc());
        return;
    }
    ff6_doDmaFastRaw(location, from, to, len, step);
}
#define FF6_LEN(e) (((e)->regLenL & 0xFF) | (((e)->regLenH & 0xFF) << 8))
static void ff6_flushQueue(u16 num)
{
    DMAOpInfo *q = dmaQueues, *info = q, *end = q + num;
    bool taken = Z80_isBusTaken(), held = FALSE, first = TRUE;
    bool h40 = VDP_getScreenWidth() > 256;
    u16 wpl = h40 ? 102 : 80, fit = h40 ? 92 : 72;
    u16 head = 0, line = 99, sent = 0;
    while (info < end) {
        line = ff6_vbLine(line + sent / wpl);
        u16 cap = 0xFFFF, sum = 0;
        if (line != 0xFFFF) {
            if (line + 2 > FF6_VB_LINES) break;
            cap = (FF6_VB_LINES - 1 - line) * fit;
        }
        DMAOpInfo *e = info;
        if (!head) {
            if (cap == 0xFFFF || (first && (queueTransferSize >> 1) + 64 <= cap)) e = end;
            else while (e < end && FF6_LEN(e) <= cap - sum) { sum += FF6_LEN(e); e++; }
        }
        first = FALSE;
        if (!taken && !held) { Z80_requestBus(FALSE); held = TRUE; }
        if (e > info) {
            dmaQueues = info;
            flushQueue(e - info);
            dmaQueues = q;
            info = e;
            sent = sum;
            continue;
        }
        u16 n = FF6_LEN(info) - head;
        if (n > cap) n = cap;
        if (n < 16) break;
        u32 cmd = info->regCtrlWrite;
        u16 step = info->regAddrMStep & 0xFF;
        ff6_dmaPiece(cmd, (((cmd >> 16) & 0x3FFF) | ((cmd & 3) << 14)) + head * step,
                     (((info->regAddrMStep & 0xFF0000) >> 7) | ((info->regAddrHAddrL & 0x7F00FF) << 1)) + head * 2,
                     n, step);
        sent = n;
        head += n;
        if (head == FF6_LEN(info)) { info++; head = 0; }
    }
    if (held) {
        while (*(vu16 *) VDP_CTRL_PORT & 2);
        Z80_releaseBus();
    }
    for (; info < end; info++, head = 0) {
        u32 cmd = info->regCtrlWrite;
        u16 step = info->regAddrMStep & 0xFF;
        u32 from = ((info->regAddrMStep & 0xFF0000) >> 7) | ((info->regAddrHAddrL & 0x7F00FF) << 1);
        ff6_cpuCopy(cmd, (((cmd >> 16) & 0x3FFF) | ((cmd & 3) << 14)) + head * step, (const u16 *) from + head,
                    FF6_LEN(info) - head, step);
    }
}
'''
def patch_dma(p):
    s = open(p, encoding='utf-8').read()
    def rep(old, new):
        nonlocal s
        assert s.count(old) == 1, 'SGDK dma.c changed: check ' + old
        s = s.replace(old, new)
    rep('void NO_INLINE DMA_doDmaFast(u8 location, void* from, u16 to, u16 len, s16 step)\n{',
        'static void NO_INLINE ff6_doDmaFastRaw(u8 location, void* from, u16 to, u16 len, s16 step)\n{')
    rep('    bool busTaken = Z80_isBusTaken();\n    // disable Z80 before processing DMA\n    if (!busTaken) Z80_requestBus(FALSE);\n',
        '\n')
    rep('    flushQueue(i);\n', '    ff6_flushQueue(i);\n')
    n = 'to + bankLimitB'
    assert s.count(n) == 2, 'SGDK dma.c changed: ' + n
    s = s.replace(n, 'to + (u16) ((u16) bankLimitW * (u16) (((s16) step == -1) ? VDP_getAutoInc() : step))')
    rep('    // re-enable Z80 after all DMA\n    if (!busTaken) Z80_releaseBus();\n', '')
    rep('extern void flushQueue(u16 num);\n', 'extern void flushQueue(u16 num);\n' + DMA_HELPERS)
    open(p, 'w', encoding='utf-8').write(s)
def patch_dma_a(p):
    s = open(p, encoding='utf-8').read().replace('\r\n', '\n')
    head = 'func flushQueue\n'
    assert s.count(head) == 1, 'SGDK dma_a.s changed: flushQueue'
    a = s.index(head)
    f = s[a:s.index('\trts', a)]
    g = f
    for old, new in (('.fq_loop:\n', '\tmove.w %sr,%d1\n.fq_loop:\n\tori.w #0x0700,%sr\n'),
                     ('\tdbra %d0,.fq_loop\n', '\tmove.w %d1,%sr\n\tdbra %d0,.fq_loop\n')):
        assert g.count(old) == 1, 'SGDK dma_a.s changed: ' + old
        g = g.replace(old, new)
    open(p, 'w', encoding='utf-8', newline='\n').write(s.replace(f, g))
def ovl_images(gdk, work, xd):
    sj = os.path.join(gdk, 'bin', 'sjasm.exe')
    inc = ['-i' + os.path.join(work, d).replace('\\', '/') for d in ('src', 'inc', os.path.join('inc', 'snd'))]
    src = open(os.path.join(xd, 'drv_xgm2.s80'), encoding='utf-8').read()
    key = 'OVL_IMAGE           EQU     0\n'
    assert src.count(key) == 1, 'drv_xgm2.s80: OVL_IMAGE'
    od = os.path.join(work, 'ovl')
    os.makedirs(od, exist_ok=True)
    img, lab = [], []
    for k in (0, 1):
        f = os.path.join(xd, 'drv_xgm2_img%d.z80' % k)
        open(f, 'w', encoding='utf-8').write(src.replace(key, 'OVL_IMAGE           EQU     %d\n' % k))
        o, l = os.path.join(od, 'img%d.o80' % k), os.path.join(od, 'img%d.lst' % k)
        r = subprocess.run([sj] + inc + [f, o, l], cwd=xd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if r.returncode or not os.path.exists(o):
            sys.exit(r.stdout[-3000:] + '\nsgdk_lib: the overlay image %d failed to assemble' % k)
        img.append(open(o, 'rb').read())
        d = {}
        for line in open(l, encoding='latin-1'):
            m = re.match(r'^\d{4}\+?\s+([0-9A-F]{4}) ', line)
            g = re.match(r'([A-Za-z_][A-Za-z0-9_]*)', line[24:]) if m and len(line) > 24 else None
            if g and g.group(1) not in d: d[g.group(1)] = int(m.group(1), 16)
        lab.append(d)
    a0, a1 = lab[0]['ovlRegion'], lab[0]['ovlEnd']
    for n in ('ovlRegion', 'ovlEnd', 'OVL_REQ', 'OVL_IMG', 'pitchFM', 'pitchPSG', 'pitchTake', 'pitchVoice', 'ovlFull'):
        assert lab[0][n] == lab[1][n], 'overlay: %s moves with the image' % n
    assert img[0][0x1D00:0x1D05] == bytes((0x0A, 0x0C, 0x32, 0xFF, 0x01)), 'FMCom_noiseLevel: pcmvol.c NOISE_DST ($1D03)'
    assert len(img[0]) == len(img[1]) and img[0][:a0] == img[1][:a0] and img[0][a1:] == img[1][a1:], \
        'overlay: the images differ outside the region'
    n = a1 - a0
    rows = '\n'.join('    .byte ' + ', '.join('0x%02X' % b for b in im[k:k + 16])
                     for im in (img[0][a0:a1], img[1][a0:a1]) for k in range(0, n, 16))
    open(os.path.join(work, 'src', 'snd', 'xgm2_ovl.s'), 'w').write(
        '\n'
        '    .section .rodata.xgm2_ovl\n    .globl xgm2_ovl_img\n    .align 2\nxgm2_ovl_img:\n' + rows + '\n')
    open(os.path.join(work, 'inc', 'snd', 'xgm2_ovl.h'), 'w').write(
        '\n'
        '#pragma once\n#include "types.h"\n'
        '#define XGM2_OVL_ADDR 0x%04X\n#define XGM2_OVL_SIZE %d\n'
        '#define XGM2_OVL_REQ 0x%04X\n'
        '#define XGM2_OVL_IMG 0x%04X\n'
        'extern const u8 xgm2_ovl_img[2][XGM2_OVL_SIZE];\n'
        % (a0, n, lab[0]['OVL_REQ'], lab[0]['OVL_IMG']))
    open(os.path.join(od, 'labels.txt'), 'w').write(''.join(
        '%s %04X %04X\n' % (k, lab[0].get(k, -1), lab[1].get(k, -1)) for k in sorted(set(lab[0]) | set(lab[1]))))
    print('sgdk_lib: overlay region $%04X-$%04X (%d bytes): A uses %d, B %d' % (
        a0, a1 - 1, n, lab[0]['ovlUsed'] - a0, lab[1]['ovlUsed'] - a0))
def main(gdk, out):
    gdk = os.path.abspath(gdk)
    work = os.path.join(os.path.dirname(os.path.abspath(out)), 'sgdk_lib')
    if os.path.exists(work): shutil.rmtree(work)
    os.makedirs(os.path.join(work, 'lib'))
    for d in ('src', 'res', 'inc'):
        shutil.copytree(os.path.join(gdk, d), os.path.join(work, d))
    for f in ('common.mk', 'makelib.gen'):
        shutil.copy(os.path.join(gdk, f), work)
    res = os.path.join(work, 'res')
    subprocess.run([os.path.join(gdk, 'bin', 'ar.exe'), 'x', os.path.join(gdk, 'lib', 'libmd.a'), 'libres.o'],
                   cwd=res, check=True)
    t = os.path.getmtime(os.path.join(res, 'libres.res')) + 60
    os.utime(os.path.join(res, 'libres.o'), (t, t))
    p = os.path.join(work, 'inc', 'task_cst.h')
    s = open(p, encoding='utf-8').read()
    assert s.count('#define USER_STACK_LENGTH   512') == 1, 'SGDK task_cst.h changed: check USER_STACK_LENGTH'
    open(p, 'w', encoding='utf-8').write(s.replace('#define USER_STACK_LENGTH   512', '#define USER_STACK_LENGTH   0'))
    if os.environ.get('SGDK_HALT_Z80_ON_IO') == '0':
        p = os.path.join(work, 'inc', 'config.h')
        s = open(p, encoding='utf-8').read()
        assert s.count('#define HALT_Z80_ON_IO          1') == 1
        open(p, 'w', encoding='utf-8').write(s.replace('#define HALT_Z80_ON_IO          1', '#define HALT_Z80_ON_IO          0'))
    for f, reps in ((os.path.join('inc', 'memory_base.h'), (('#define RAM      0xE0FF0000', '#define RAM      0xFFFF0000'),
                                                            ('(0xE1000000 - STACK_SIZE)', '(0u - STACK_SIZE)'))),
                    (os.path.join('src', 'sys.c'), (('    // point to start initialized variable (always start at beginning of ram)\n    dst = (u16*) RAM;',
                                                     '    dst = (u16*) (RAM + 0x8000);'),
                                                    ('    dst = (u16*) RAM;\n    len = 0x8000;\n    while(len--) *dst++ = 0;',
                                                     '    for (u32 a = RAM; a; a += 2) *(vu16*) a = 0;')))):
        p = os.path.join(work, f)
        s = open(p, encoding='utf-8').read()
        for old, new in reps:
            assert s.count(old) == 1, 'SGDK %s changed: check %s' % (f, old)
            s = s.replace(old, new)
        open(p, 'w', encoding='utf-8').write(s)
    p = os.path.join(work, 'src', 'vdp_tile.c')
    s = open(p, encoding='utf-8').read()
    old = 'u16 VDP_loadFont(const TileSet *font, TransferMethod tm)\n{'
    assert s.count(old) == 1, 'SGDK vdp_tile.c changed: check VDP_loadFont'
    s = s.replace(old, '__attribute__((weak)) ' + old)
    open(p, 'w', encoding='utf-8').write(s)
    p = os.path.join(work, 'src', 'vdp_spr.c')
    s = open(p, encoding='utf-8').read()
    for old, new in (
            ('static VDPSprite *allocStack[SAT_MAX_SIZE];',
             'static VDPSprite *allocStack[1];'),
            ('    for(i = 0; i < SAT_MAX_SIZE; i++)\n        allocStack[i] = &vdpSpriteCache[(SAT_MAX_SIZE - 1) - i];\n'
             '    // init free position\n    free = &allocStack[SAT_MAX_SIZE];\n',
             '    (void) i;\n    free = allocStack;\n'),
            ('    VDPSprite **top = &allocStack[SAT_MAX_SIZE];', '    VDPSprite **top = allocStack;'),
            ('VDPSprite vdpSpriteCache[SAT_MAX_SIZE + 16];', 'VDPSprite vdpSpriteCache[64];')):
        assert s.count(old) == 1, 'SGDK vdp_spr.c changed: check ' + old
        s = s.replace(old, new)
    open(p, 'w', encoding='utf-8').write(s)
    p = os.path.join(work, 'inc', 'vdp_spr.h')
    s = open(p, encoding='utf-8').read()
    old = 'extern VDPSprite vdpSpriteCache[SAT_MAX_SIZE + 16];'
    assert s.count(old) == 1, 'SGDK vdp_spr.h changed: check ' + old
    open(p, 'w', encoding='utf-8').write(s.replace(old, 'extern VDPSprite vdpSpriteCache[64];'))
    def edit(name, reps):
        p = os.path.join(work, 'src', name)
        s = open(p, encoding='utf-8').read()
        for old, new, n in reps:
            assert s.count(old) == n, 'SGDK %s changed: check %s' % (name, old)
            s = s.replace(old, new)
        open(p, 'w', encoding='utf-8').write(s)
    gone = ''
    edit('z80_ctrl.c', [('            SND_%s_unloadDriver();' % d, '            ' + gone, 1) for d in ('PCM', 'DPCM2', 'PCM4')] +
                       [('            SND_%s_loadDriver(waitReady);' % d, '            ' + gone, 1) for d in ('PCM', 'DPCM2', 'PCM4')] +
                       [('            XGM_unloadDriver();', '            ' + gone, 1),
                        ('            XGM_loadDriver(waitReady);', '            ' + gone, 1)])
    size = '__attribute__((noinline, optimize("Os"))) '
    edit('joy.c', [('            readLightgun(PORT_%d);' % k, '            ' + gone, 1) for k in (1, 2)] +
                  [('            val = read%s(PORT_%d);' % (d, k), '            val = 0;    ' + gone, 1)
                   for d in ('Mouse', 'Trackball') for k in (1, 2)] +
                  [('    SYS_disableInts();\n\n    support = portSupport[PORT_1];',
                    '    vu8 *vc = (vu8 *) 0xC00008;\n    u8 mask = *vc >= 200 || *vc >= 200;\n    if (mask) SYS_disableInts();\n\n'
                    '    support = portSupport[PORT_1];', 1),
                   ('    /* restore ints */\n    SYS_enableInts();\n\n    // random seed', '    if (mask) SYS_enableInts();\n\n    // random seed', 1)] +
                  [('static void readTeamPlayer(u16 port)', size + 'static void readTeamPlayer(u16 port)', 1),
                   ('void NO_INLINE JOY_setSupport(u16 port, u16 support)', size + 'void NO_INLINE JOY_setSupport(u16 port, u16 support)', 1),
                   ('void NO_INLINE JOY_reset()', size + 'void NO_INLINE JOY_reset()', 1)])
    edit('vdp_tile.c', [('void VDP_setTileMapDataRect(VDPPlane plane,', '__attribute__((noinline, noclone, optimize("O2"))) '
                         'void VDP_setTileMapDataRect(VDPPlane plane,', 1)])
    xd = os.path.join(work, 'src', 'snd', 'xgm2')
    for f, sha in PATCH_BASE.items():
        assert hashlib.sha256(open(os.path.join(xd, f), 'rb').read()).hexdigest() == sha, \
            'SGDK %s changed: remake tools/sgdk_patch/xgm2/%s from it' % (f, f)
    for f in os.listdir(PATCH_DIR):
        shutil.copy(os.path.join(PATCH_DIR, f), xd)
    p = os.path.join(xd, 'drv_xgm2_ym_fct.i80')
    s = open(p, encoding='utf-8').read()
    def cut(s, a, b):
        assert s.count(a) == 1 and s.count(b) == 1 and s.index(a) < s.index(b), 'SGDK xgm2 changed: check the cut at ' + a.strip()
        return s[:s.index(a)] + s[s.index(b):]
    s = cut(s, '; FM_loadInst\n; -----------\n', '; FM_setAttenuation\n; -----------------\n')
    s = cut(s, 'FMCom_loadInst\n;-------------\n', 'FMCom_key                                   ;')
    s = cut(s, 'FMCom_setPan0                               ;', 'FMCom_setFreq                               ;')
    s = cut(s, 'FMCom_setFreq0_CH2_SL1\n', 'FMCom_setTL                                 ;')
    s = cut(s, 'FMCom_setTLDelta                            ;', 'FMCom_setRegs                               ;')
    s = cut(s, 'FMCom_playPCM2\n', 'FM_playPCM\n            readCmdBuf')
    old = "            OR      $17                     ; A = prio ($7/$F) | $10    ' 7     | 33 (62)\n"
    assert s.count(old) == 1, 'SGDK drv_xgm2_ym_fct.i80 changed: check FM_playPCM\'s PCM_ARG'
    s = s.replace(old, "            OR      $37                     ; A = prio | $10 | $20 (ff6gen: the music's PCM)\n")
    open(p, 'w', encoding='utf-8').write(s)
    p = os.path.join(work, 'src', 'snd', 'xgm2.c')
    s = open(p, encoding='utf-8').read()
    old = '        u8 prio = *pb & 0xF;\n'
    assert s.count(old) == 1
    s = s.replace(old, old + '        if ((ch == 1) && (prio == 13) && !(*pb & 0x20)) prio = 12;\n')
    old = ('    *pb |= XGM2_COM_SET_VOLUME_FM;\n\n    releaseAccess(busTaken);\n}\n')
    assert s.count(old) == 1, 'SGDK xgm2.c changed: check setFMVolume'
    s = s.replace(old, old[:-2] + '    xgm2_music_pcm_volume(value);\n}\n')
    s = s.replace('static void NO_INLINE setFMVolume(u16 value)\n{',
                  '__attribute__((weak)) void xgm2_music_pcm_volume(u16 value) { (void)value; }\n\n'
                  'static void NO_INLINE setFMVolume(u16 value)\n{', 1)
    assert 'void xgm2_music_pcm_volume' in s
    for v in ('FM', 'PSG'):
        old = 'fade%sVolStep = F16_div(%sVolEndF - %sVolStartF, frameF);' % (v, v.lower(), v.lower())
        assert s.count(old) == 1, 'SGDK xgm2.c changed: check doFade'
        s = s.replace(old, 'fade%sVolStep = (f16) (((s32) (%sVolEndF - %sVolStartF) * 2) / (s32) frame);'
                      % (v, v.lower(), v.lower()))
    s = s.replace('    f16 frameF = FIX16(frame) / 2;\n', '', 1)
    a = s.index('    // prepare sample id table\n')
    b = s.index('    Z80_upload(XGM2_SID_TABLE & 0xFFFF, ids, i * 2);\n')
    s = (s[:a] + '\n'
         '    if (maxSample > 64) maxSample = 64;\n'
         '    for(i = 0; i < maxSample; i++)\n    {\n'
         '        u16 rel = song[8 + (i * 2) + 0] | (song[8 + (i * 2) + 1] << 8);\n'
         '        if (rel == 0xFFFF) break;\n'
         '        u32 addr = ((u32) rel << 8) + sampleOff;\n'
         '        if (i < 63) { ids[(i * 2) + 0] = addr >> 8; ids[(i * 2) + 1] = addr >> 16; }\n'
         '        if (i) { ids[0x80 + (i * 2) - 2] = addr >> 8; ids[0x80 + (i * 2) - 1] = addr >> 16; }\n'
         '    }\n'
         '    if (i > 1) {\n'
         '        Z80_upload(XGM2_SID_TABLE & 0xFFFF, ids, (i - 1) * 2);\n'
         '        Z80_upload((XGM2_SID_TABLE + 0x80) & 0xFFFF, ids + 0x80, (i - 1) * 2);\n'
         '    }\n' + s[b + len('    Z80_upload(XGM2_SID_TABLE & 0xFFFF, ids, i * 2);\n'):])
    open(p, 'w', encoding='utf-8').write(s)
    p = os.path.join(xd, 'drv_xgm2_ym_fct.i80')
    s = open(p, encoding='utf-8').read()
    old = 'FM_playPCM\n            readCmdBuf                      ; A = PCM id                \' 11    | (114)\n'
    assert s.count(old) == 1, 'SGDK drv_xgm2_ym_fct.i80 changed: check FM_playPCM'
    s = s.replace(old, old +
        '            JP      pcmMuteChk\n'
        '.mute_ret\n')
    old = "            ADD     HL, HL                  ; HL = sample_len / 64      ' 11    |\n"
    assert s.count(old) == 1, 'SGDK drv_xgm2_ym_fct.i80 changed: check FM_playPCM\'s sample_len'
    s = s.replace(old, old +
        '            EX      AF, AF\'\n'
        '            BIT     2, A\n'
        '            JR      Z, .full_len\n'
        '            ADD     HL, HL\n'
        '.full_len   EX      AF, AF\'\n')
    old = ('FMCom_playPCM0_SP\n'
           "            EX      AF, AF'                         ; A' = cmd          ' 4     |\n")
    assert s.count(old) == 1, 'SGDK drv_xgm2_ym_fct.i80 changed: check FMCom_playPCM0'
    s = s.replace(old, old +
        '            XOR     A\n'
        '            LD      (PITCH_ARG), A\n'
        'FMCom_playPCM0_go\n')
    old = ("            INC     L                       ; next                      ' 4     |\n\n"
           "            LD      A, (HL)                 ; A = next_sample_addr.L    ' 7     |\n"
           "            INC     L                       ;                           ' 4     |\n"
           "            LD      H, (HL)                 ; H = next_sample_addr.H    ' 7     | 22 (44)\n"
           "            LD      L, A                    ; HL = next_sample addr     ' 4     |\n")
    assert s.count(old) == 1, 'SGDK drv_xgm2_ym_fct.i80 changed: check FM_playPCM\'s sample id table'
    s = s.replace(old,
           "            SET     7, L\n\n"
           "            LD      A, (HL)\n"
           "            DEC     L                       ;                           ' 4     |\n"
           "            LD      L, (HL)\n"
           "            LD      H, A                    ; HL = sample end           ' 4     |\n")
    open(p, 'w', encoding='utf-8').write(s)
    p = os.path.join(xd, 'drv_xgm2_pcm_mac.i80')
    s = open(p, encoding='utf-8').read()
    for macro in ('fillPCMBuffer', 'fillPCMBufferHS', 'mixUnsignPCMBuffer', 'mixUnsignPCMBufferHS'):
        pat = r'(            macro '+macro+r'[^\S\n]*(?:;[^\n]*)?\n)(.*?)(            endm[^\n]*\n)'
        match = re.search(pat, s, re.S)
        assert match, macro
        body = match[2]
        if macro in ('fillPCMBuffer', 'fillPCMBufferHS'):
            a = body.index('            LD      A, H')
            b = body.index('            SET     7, H', a)
            b = body.index('\n', b) + 1
            body = body[:a] + '            CALL    srcSetBankFunc\n' + body[b:]
        is_ldi = macro == 'fillPCMBuffer'
        begin = body.index('            LD      A, H                ; check if changing bank') if is_ldi else body.rfind('            LD      A, L')
        assert begin >= 0 and '.same_bank' in body[begin:] and '.reset_H' in body[begin:], macro
        target = 'srcBankEndFunc' if is_ldi else 'srcNextBlockFunc'
        body = body[:begin] + '            JP      '+target+'\n\n'
        s = s[:match.start()] + match[1] + body + match[3] + s[match.end():]
    old = "            LD      (PCM_LEN+(ch*8)), HL        ; set sample len        ' 16    | 32 (153)\n"
    assert s.count(old) == 1, 'SGDK drv_xgm2_pcm_mac.i80 changed: check handlePCMCommand'
    s = s.replace(old, old +
        "            LD      A, (PCM_SLOT_ARG+ch)\n"
        '            AND     $C0\n'
        '            JR      Z, .slot0\n'
        '            RLCA\n'
        '            RLCA\n'
        '            ADD     SLOT_PAGE_BASE\n'
        '.slot0      LD      (PCM_SLOT+ch), A\n'
        "            IF ch == 0\n"
        '            CALL    pitchStart\n'
        '            ENDIF\n')
    open(p, 'w', encoding='utf-8').write(s)
    p = os.path.join(xd, 'drv_xgm2_psg_fct.i80')
    lines = open(p, encoding='utf-8').read().split('\n')
    def swap(op, new):
        hit = [i for i, l in enumerate(lines) if l.split(';')[0].split() == op.split()]
        assert len(hit) == len(new), 'SGDK drv_xgm2_psg_fct.i80 changed: check its PSG writes (%s: %d)' % (op, len(hit))
        for i, (o, a) in zip(hit, new):
            lines[i] = '            %-7s %-19s' % (o, a)
    swap('LD HL, PSGPORT', [('JP', 'psgMuteAll'), ('JP', 'psgUpdAll'), ('CALL', 'psgPortHL'), ('CALL', 'psgPortHL')])
    swap('LD (PSGPORT), A', [('CALL', 'psgWrite')] * 3)
    s = '\n'.join(lines)
    assert s.index('JP      psgMuteAll') < s.index('PSG_unmute') < s.index('JP      psgUpdAll') < s.index('PSG_nextFrame'), \
        'SGDK drv_xgm2_psg_fct.i80 changed: check PSG_mute / PSG_updateAllEnv come first'
    for jp, nxt in (('JP      psgMuteAll', '; PSG_unmute\n'), ('JP      psgUpdAll', '; PSG_nextFrame\n')):
        a = s.index('\n', s.index(jp)) + 1
        s = s[:a] + '\n\n' + s[s.index(nxt, a):]
    for f, cuts in (
            (os.path.join(work, 'inc', 'snd', 'z80_fct.i80'),
             (('; initDAC\n', '; writeYM0 / writeYM1\n'), ('writeYM1                            ;', None))),
            (os.path.join(xd, 'drv_xgm2_fct.i80'), (('; setBankBC_func\n', '; wait27_func\n'),
                ('            handlePCMCommand 2', '\n            BIT     CMD_RESUME_SFT, B'))),
            (os.path.join(xd, 'drv_xgm2_pcm_fct.i80'),
             (('; sampleOutputDirectFastFunc\n', '; sampleOutputNoIntDirectFastFunc\n'),))):
        t = open(f, encoding='utf-8').read()
        for a, b in cuts:
            assert t.count(a) == 1 and (b is None or t.count(b) == 1), 'SGDK %s changed: check the cut at %s' % (f, a.strip())
            t = t[:t.index(a)] + (t[t.index(b):] if b else '\n')
        open(f, 'w', encoding='utf-8').write(t)
    old = ("            LD      (HL), D             ;                           ' 7     |\n\n"
           "            LD      A, D                ; A = (ch << 2) | freqH     ' 4     |\n")
    assert s.count(old) == 1, 'SGDK drv_xgm2_psg_fct.i80 changed: check PSGCom_setFreq\'s state store'
    s = s.replace(old, old[:old.index('\n') + 1] +
        '            LD      A, (PITCH_ON)\n'
        '            OR      A\n'
        '            CALL    NZ, pitchPSG\n'
        'pitchPsgW\n' +
        old[old.index('\n') + 2:])
    def cut_psg(s, a, b, keep):
        assert s.count(a) == 1 and s.count(b) == 1 and s.index(a) < s.index(b), 'SGDK xgm2 changed: check the cut at ' + a.strip()
        return s[:s.index(a)] + keep + s[s.index(b):]
    s = cut_psg(s, 'PSG_com_1x_7x\n', 'PSG_com_2x_3x\n', '')
    s = cut_psg(s, 'PSG_com_1x\n', '\nPSG_com_8x_Fx ', 'PSG_com_Cx_Fx\n'
                '            JP      PSG_nextFrame_loop\n\n\n')
    s = cut_psg(s, '\nPSG_com_Cx_Fx                               ;', 'PSG_nextFrame_done\n', '\n\n\n')
    f = os.path.join(xd, 'drv_xgm2_ym_fct.i80')
    t = open(f, encoding='utf-8').read()
    t = cut_psg(t, 'FMCom_setFreq                               ;', 'FMCom_setTL                                 ;', '')
    t = cut_psg(t, 'FMCom_null                                  ;', 'FM_nextFrame_done\n',
                '\n\n\n')
    open(f, 'w', encoding='utf-8').write(t)
    open(p, 'w', encoding='utf-8').write(s)
    p = os.path.join(work, 'src', 'snd', 'xgm2', 'drv_xgm2.s80')
    s = open(p, encoding='utf-8').read()
    old = 'PSG_CMD_REQUEST     EQU     VARS+$7C'
    assert s.count(old) == 1 and 'VARS+$7F' not in s, 'SGDK drv_xgm2.s80 changed: check VARS+$7F is free'
    patch_dma(os.path.join(work, 'src', 'dma.c'))
    patch_dma_a(os.path.join(work, 'src', 'dma_a.s'))
    os.remove(os.path.join(work, 'src', 'snd', 'xgm2', 'drv_xgm2.s'))
    ovl_images(gdk, work, xd)
    g = work.replace('\\', '/')
    b = os.path.join(gdk, 'bin').replace('\\', '/')
    env = dict(os.environ, PATH=os.path.join(gdk, 'bin') + os.pathsep + os.environ['PATH'])
    r = subprocess.run([os.path.join(gdk, 'bin', 'make.exe'), '-f', g + '/makelib.gen', 'GDK=' + g, 'BIN=' + b, 'release'],
                       cwd=work, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        sys.exit(r.stdout[-3000:] + '\nsgdk_lib: make failed')
    subprocess.run([os.path.join(gdk, 'bin', 'objcopy'), '--weaken-symbol=font_default',
                    os.path.join(work, 'lib', 'libmd.a'), out], check=True)
    print('sgdk_lib: %s (VDP_loadFont weak)' % out)
if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
