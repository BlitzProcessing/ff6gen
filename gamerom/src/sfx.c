#include "game.h"
#include "luts.h"
#include "sfx_spc.h"

#define SFX_PRIO 12

static SoundPCMChannel fx_ch = SOUND_PCM_CH2;
static bool fx_live;
static const SysPsg *volatile fx_seq;
static volatile u16 fx_pos;
static const SfxHyb *volatile fx_hyb;
#define FX_END 0xffff
static const SfxLoop *volatile loop_fx;
static const SfxPcm *loop_pcm;
static SoundPCMChannel loop_ch;
static u32 loop_t0;
static volatile u8 loop_step;

static void play(const SfxPcm *s, SoundPCMChannel ch, u8 id)
{
    fx_ch = ch;
    if (loop_fx && loop_ch == ch) loop_fx = NULL;
    if (!s->pcm) return;
    fx_live = TRUE;
    for (u16 k = 0; k < NUM_SFX_LOOP; k++)
        if (sfx_loop[k].id == id) {
            const SfxLoop *l = &sfx_loop[k];
            loop_pcm = s; loop_ch = ch; loop_t0 = vtimer; loop_step = 0;
            XGM2_playPCMEx(s->pcm, (u32)l->intro << 8, ch, SFX_PRIO + 1, s->half, TRUE);
            loop_fx = l;
            return;
        }
    XGM2_playPCMEx(s->pcm, (u32)s->blocks << 8, ch, SFX_PRIO + s->coded, s->half, FALSE);
}

#define XGM2_ACCESS_ADDR    (Z80_RAM + 0x110 + 0x50)
#define XGM2_PCM_ARG_SLOT   (Z80_RAM + 0x1C00 + 0x1F4)
#define XGM2_PCM_INT_ADDR   (Z80_RAM + 0x110 + 0xD0)
static bool loop_arg(SoundPCMChannel ch, const u8 *p, u16 len, bool half)
{
    if ((*(vu8 *)Z80_DRV_COMMAND & (1 << ch)) || (*(vu8 *)XGM2_ACCESS_ADDR & 2)) return FALSE;
    vu8 *pb = (vu8 *)(XGM2_PCM_ARG_SLOT + ch * 4);
    pb[0] = (u32)p >> 8;
    pb[1] = (u32)p >> 16;
    pb[2] = half ? len >> 5 : len >> 6;
    pb[3] = half ? len >> 13 : len >> 14;
    return TRUE;
}

static bool loop_due(void)
{
    const SfxLoop *l = loop_fx;
    if (!l || loop_step > 2) return FALSE;
    return !loop_step || vtimer - loop_t0 >= (loop_step == 1 ? l->hold : l->quiet);
}

static void loop_vint(void)
{
    const SfxLoop *l = loop_fx;
    const SfxPcm *s = loop_pcm;
    if (!loop_due()) return;
    const u8 *p = sfx_quiet;
    u16 n = 256;
    if (loop_step == 0) p = s->pcm + ((u16)l->body_at << 8), n = l->body;
    else if (loop_step == 1) p = s->pcm + ((u16)l->tail_at << 8), n = (u16)l->tail << 8;
    if (loop_arg(loop_ch, p, n, s->half)) loop_step++;
}

static void loop_update(void)
{
    if (loop_step < 3 || vtimer - loop_t0 < loop_fx->end) return;
    SYS_disableInts();
    bool taken = Z80_getAndRequestBus(TRUE);
    vu8 *pb = (vu8 *)(XGM2_PCM_INT_ADDR + loop_ch * 8);
    u16 at = (u16)(((pb[2] << 8) | pb[1]) - (u16)((u32)sfx_quiet >> 8));
    if (!taken) Z80_releaseBus();
    SYS_enableInts();
    if (at <= 2) XGM2_stopPCM(loop_ch);
    loop_fx = NULL;
}

#define ZP_ARG          ((vu8 *)(Z80_RAM + 0x1D8))
#define ZP_STEP         (*(vu8 *)(Z80_RAM + 0x1DA))
#define ZP_LOOP_LEN     ((vu8 *)(Z80_RAM + 0x1DD))
#define ZP_LOOP_END     ((vu8 *)(Z80_RAM + 0x1EE))
#define ZP_SMOOTH       (*(vu8 *)(Z80_RAM + 0x1E7))
#define ZP_PRIO0        (*(vu8 *)(Z80_RAM + 0x1E5))
#define Z80_DRV_ARG0    (*(vu8 *)0xA00109)
static const SfxPitch *volatile pt_fx;
static u8 pt_f, pt_n;
static bool pt_on;

#define PT_LOOP 255
#define HYB_LEN 64
static bool pt_cmd_loop(const u8 *p, u8 step, u8 units, u16 l, u16 e)
{
    if ((*(vu8 *)XGM2_ACCESS_ADDR & 3) || (*(vu8 *)Z80_DRV_COMMAND & 1)) return FALSE;
    ZP_ARG[0] = p ? step : 0;
    ZP_ARG[1] = units;
    ZP_LOOP_LEN[0] = l;
    ZP_LOOP_LEN[1] = l >> 8;
    ZP_LOOP_END[0] = e;
    ZP_LOOP_END[1] = e >> 8;
    ZP_SMOOTH = 0;
    vu8 *pb = (vu8 *)(XGM2_PCM_ARG_SLOT);
    pb[0] = (u32)p >> 8;
    pb[1] = (u32)p >> 16;
    pb[2] = p ? units << 1 : 0;
    pb[3] = 0;
    Z80_DRV_ARG0 = (p ? SFX_PRIO | 0x40 : 15) | 0x10;
    *(vu8 *)Z80_DRV_COMMAND |= 1;
    return TRUE;
}
static bool pt_cmd(const u8 *p, u8 step, u8 units) { return pt_cmd_loop(p, step, units, 0, 0); }

void pcmvol_hold_full(bool on);
static void pt_start(const SfxPitch *s)
{
    pcmvol_hold_full(TRUE);
    pt_fx = NULL;
    pt_f = pt_n = 0;
    pt_on = FALSE;
    fx_ch = SOUND_PCM_CH1;
    fx_live = TRUE;
    pt_fx = s;
}

static void pt_vint(void)
{
    const SfxPitch *s = pt_fx;
    if (!s) return;
    u8 f = pt_f;
    if (f >= s->frames) {
        if (!pt_on || pt_cmd(NULL, 0, 0)) { pt_on = FALSE; pt_fx = NULL; }
        return;
    }
    u8 step = s->steps[f];
    const u8 *n = s->note + pt_n * 3;
    if (pt_n < s->notes && n[0] == f) {
        if (!pt_cmd(s->base[n[1]], step, n[2])) return;
        pt_on = TRUE;
        pt_n++;
    } else if (!step) {
        if (pt_on && !pt_cmd(NULL, 0, 0)) return;
        pt_on = FALSE;
    } else if (pt_on && (*(vu8 *)Z80_DRV_STATUS & 1) && (ZP_PRIO0 & 0x2F) == SFX_PRIO)
        ZP_STEP = step;
    pt_f = f + 1;
}

static void hyb_frame(const SfxHyb *h, const u16 *f)
{
    u8 step = f[1], c = f[0];
    if (!step) {
        if (pt_on && pt_cmd(NULL, 0, 0)) pt_on = FALSE;
    } else if ((f[0] & 0x200) || !pt_on) {
        const u8 *p = h->base;
        u16 l = HYB_LEN, e = HYB_LEN;
        if (h->loop > 1) {
            l = (u16)h->loop << 6;
            e = ((u16)c << 6) + HYB_LEN;
        } else p += (u16)(c >> 2) << 8;
        pt_on = pt_cmd_loop(p, step, PT_LOOP, l, e);
    } else if (!(*(vu8 *)XGM2_ACCESS_ADDR & 3) && !(*(vu8 *)Z80_DRV_COMMAND & 1) && (ZP_PRIO0 & 0x2F) == SFX_PRIO) {
        u16 e = (u16)(u32)h->base + ((u16)c << 6) + HYB_LEN;
        ZP_STEP = step;
        ZP_LOOP_END[0] = e;
        ZP_LOOP_END[1] = e >> 8;
    }
}

static bool choco_on;
static SoundPCMChannel sfx_channel(void)
{
    return SOUND_PCM_CH2;
}

static void psg_play(const SysPsg *s);
static void fx_play(const SysPsg *s, u8 id);
static void fx_vint(void);
static void rumble_start(void);
static volatile u16 rumble_t;
static bool rumble_was;
extern volatile u8 dbg_mute;
extern volatile u8 dbg_sfx_miss[32];
void sound_sfx(u8 id)
{
    if (id == 0xff || (DBGV(dbg_mute) & 2)) return;
    if (DBG) dbg_log_put(2, id, 0, 0);
    rumble_t = 0;
    if (fx_seq) fx_pos = FX_END;
    if (fx_live) {
        bool pcm = TRUE;
        for (u16 k = 0; k < NUM_GAME_PSG; k++) if (game_psg_id[k] == id) pcm = FALSE;
        for (u16 k = 0; k < NUM_GAME_SCR; k++) if (game_scr_id[k] == id) pcm = FALSE;
        for (u16 k = 0; k < NUM_SFX_PITCH; k++) if (sfx_pitch[k].id == id) pcm = FALSE;
        if (id == 0xa5 || !pcm || !sfx_pcm[id].pcm || fx_ch != sfx_channel()) sound_sfx_stop();
    }
    if (id == 0xa5) { rumble_start(); return; }
    for (u16 k = 0; k < NUM_GAME_PSG; k++) if (game_psg_id[k] == id) { psg_play(&game_psg[k]); return; }
    for (u16 k = 0; k < NUM_GAME_SCR; k++) if (game_scr_id[k] == id) { fx_play(&game_scr[k], id); return; }
    for (u16 k = 0; k < NUM_SFX_PITCH; k++) if (sfx_pitch[k].id == id) { pt_start(&sfx_pitch[k]); return; }
    if (DBG && !sfx_pcm[id].pcm) dbg_sfx_miss[id >> 3] |= 1 << (id & 7);
    play(&sfx_pcm[id], sfx_channel(), id);
}

void sound_sfx_stop(void)
{
    if (loop_fx && loop_ch == fx_ch) loop_fx = NULL;
    if (fx_hyb) { fx_pos = FX_END; fx_hyb = NULL; pt_on = FALSE; }
    pt_fx = NULL;
    XGM2_stopPCM(fx_ch);
    fx_live = FALSE;
}

void sound_sfx_halt(void)
{
    rumble_t = 0;
    if (fx_seq) fx_pos = FX_END;
    if (fx_live) sound_sfx_stop();
}

static const SysPsg *volatile sys_seq;
static volatile u8 sys_pos;
#define SYS_PSG_CH 0

  __attribute__((noinline)) void sfx_menu(u8 id)
{
    static const u8 sys[] = { [SFX_CURSOR] = 1, [SFX_CONFIRM] = 0, [SFX_CANCEL] = 1, [SFX_ERROR] = 2, [SFX_SUCCESS] = 3 };
    static u16 last_frame = 0xffff;
    if ((id == SFX_CURSOR && last_frame == game_frame) || (DBGV(dbg_mute) & 2)) return;
    last_frame = game_frame;
    sfx_test_sys(sys[id]);
}

void sfx_test_sys(u8 k) { psg_play(&sys_psg[k]); }
static void psg_play(const SysPsg *s)
{
    sys_seq = NULL;
    sys_pos = 0;
    sys_seq = s;
}

#define Z80_PSG_MUTE_T ((vu8 *)0xA01DEE)
#define Z80_PSG_LAST   (*(vu8 *)0xA01DF2)
#define Z80_PSG_FREQ   ((vu8 *)0xA00180)
#define Z80_PSG_ENV    ((vu8 *)0xA00188)
#define Z80_PSG_ATT    (*(vu8 *)0xA0016B)
#define Z80_STATUS     (*(vu8 *)0xA00102)
#define PSG_W       (*(vu8 *)0xC00011)
static u8 psg_held;

static void psg_hold(u8 want)
{
    u8 diff = psg_held ^ want;
    for (u16 c = 0; c < 4; c++) {
        if (!(diff >> c & 1)) continue;
        Z80_PSG_MUTE_T[c] = want >> c & 1;
        if (want >> c & 1) continue;
        u8 f = Z80_PSG_FREQ[c * 2], e = Z80_PSG_ENV[c] + Z80_PSG_ATT;
        if (!(Z80_STATUS & 0x10) || e > 15) e = 15;
        PSG_W = 0x80 | c << 5 | (f & 15);
        if (c < 3) PSG_W = (f >> 4 | Z80_PSG_FREQ[c * 2 + 1] << 4) & 0x3f;
        PSG_W = 0x90 | c << 5 | e;
    }
    psg_held = want;
}

static void rumble_vint(void);
void sfx_vint(void)
{
    if (!psg_held && !sys_seq && !fx_seq && !rumble_t && !rumble_was && !pt_fx && !loop_due()) return;
    bool taken = Z80_getAndRequestBus(TRUE);
    loop_vint();
    pt_vint();
    rumble_vint();
    fx_vint();
    const SysPsg *s = sys_seq;
    if (s) {
        if (sys_pos < s->n) {
            u16 v = s->f[sys_pos++];
            PSG_setTone(SYS_PSG_CH, v & 0x3ff);
            PSG_setEnvelope(SYS_PSG_CH, v >> 12);
        } else {
            PSG_setEnvelope(SYS_PSG_CH, 15);
            sys_seq = NULL;
        }
    }
    bool fx = fx_seq != NULL;
    psg_hold((sys_seq != NULL) | fx << 1 | (fx || rumble_t) << 2 | (fx || rumble_t || rumble_was) << 3);
    u8 l = Z80_PSG_LAST;
    if ((l & 0x80) && (l & 0xf0) != 0xe0 && !(psg_held >> (l >> 5 & 3) & 1)) PSG_W = l;
    Z80_PSG_LAST = 0;
    if (!taken) Z80_releaseBus();
}

void sfx_update(void)
{
    sound_part_frame();
    if (loop_fx) loop_update();
    if (!pt_fx && !fx_hyb) pcmvol_hold_full(FALSE);
}

#include "sfx_battle_fm_music.h"

static u8 fx_noise;

static void fx_play(const SysPsg *s, u8 id)
{
    fx_seq = NULL;
    fx_pos = 0;
    fx_noise = 0xff;
    fx_hyb = NULL;
    for (u16 k = 0; k < NUM_SFX_HYB; k++)
        if (sfx_hyb[k].id == id) {
            pcmvol_hold_full(TRUE);
            pt_on = FALSE;
            fx_ch = SOUND_PCM_CH1;
            fx_live = TRUE;
            fx_hyb = &sfx_hyb[k];
        }
    fx_seq = s;
}

static void psg_frame(const u16 *f);
static void fx_vint(void)
{
    const SysPsg *s = fx_seq;
    if (!s) return;
    const SfxHyb *h = fx_hyb;
    if (fx_pos >= s->n) {
        if (h && pt_on && !pt_cmd(NULL, 0, 0)) return;
        fx_hyb = NULL;
        PSG_setEnvelope(1, 15); PSG_setEnvelope(2, 15); PSG_setEnvelope(3, 15);
        fx_seq = NULL;
        fx_noise = 0xff;
        return;
    }
    const u16 *f = s->f + fx_pos++ * 3;
    if (h) hyb_frame(h, f);
    psg_frame(f);
}

static void psg_frame(const u16 *f)
{
    u16 n = f[2], clk = n >> 10 & 3;
    PSG_setTone(1, f[0] & 0x3ff);
    PSG_setEnvelope(1, f[0] >> 12);
    if (n >> 12 != 15 && clk == 3) { PSG_setTone(2, n & 0x3ff); PSG_setEnvelope(2, 15); }
    else { PSG_setTone(2, f[1] & 0x3ff); PSG_setEnvelope(2, f[1] >> 12); }
    if (n >> 12 != 15 && clk != fx_noise) { PSG_setNoise(PSG_NOISE_TYPE_WHITE, clk); fx_noise = clk; }
    PSG_setEnvelope(3, n >> 12);
}

u8 song_before_battle;
void sfx_battle(void)
{
    extern bool battle_keeps_song(u8 group);
    if (song_cur && battle_keeps_song(battle_group)) { song_before_battle = 0; sound_sfx(0xc1); return; }
    song_before_battle = song_cur;
    sfx_choco(FALSE);
    sound_overlay(0);
    XGM2_play(sfx_battle_fm_music);
    rumble_t = 0;
    rumble_was = FALSE;
    fx_seq = NULL;
    song_cur = 0;
}

static u16 rumble_seed;

static u16 sfxv = 255 << 8;
static s16 sfxv_step;
static u16 sfxv_n;
void sfx_volume(u8 dur, u8 vol)
{
    u16 n = divu(mulu_hw(dur, 41), 20);
    if (!n) { sfxv = vol << 8; sfxv_n = 0; return; }
    sfxv_step = divs((s32)((vol << 8) - sfxv), n);
    sfxv_n = n;
}

static void rumble_start(void)
{
    rumble_t = 1;
}

static void rumble_vint(void)
{
    u16 t = rumble_t;
    if (!t) {
        if (rumble_was) { PSG_setEnvelope(3, 15); rumble_was = FALSE; }
        return;
    }
    if (sfxv_n) {
        sfxv = sfxv_step < 0 && sfxv < (u16)-sfxv_step ? 0 : sfxv + sfxv_step;
        sfxv_n--;
    }
    if (sfxv < 0x100) { rumble_t = 0; PSG_setEnvelope(3, 15); rumble_was = FALSE; return; }
    rumble_was = TRUE;
    u16 age = t - 1;
    if (!age) {
        PSG_setEnvelope(2, 15);
        PSG_setNoise(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_TONE3);
    }
    if (t < 0xffff) rumble_t = t + 1;
    static const u8 vol_att[16] = { 15, 10, 8, 7, 6, 5, 4, 3, 3, 2, 2, 1, 1, 1, 0, 0 };
    static const u8 swell[15] = { 8, 7, 7, 6, 6, 5, 5, 4, 4, 3, 3, 2, 2, 1, 1 };
    u8 att = (age < 15 ? swell[age] : 0) + vol_att[sfxv >> 12];
    PSG_setEnvelope(3, att > 15 ? 15 : att);
    if (!(age & 3)) {
        rumble_seed = rumble_seed * 25173 + 13849;
        PSG_setTone(2, lut_rumble[(IS_PAL_SYSTEM ? 128 : 0) + (rumble_seed >> 9)]);
    }
}

void sfx_choco(bool on)
{
    if (on == choco_on) return;
    if (on) XGM2_playPCMEx(choco_run_pcm, CHOCO_RUN_PCM_LEN, SOUND_PCM_CH1, 6, FALSE, TRUE);
    else XGM2_stopPCM(SOUND_PCM_CH1);
    choco_on = on;
}
