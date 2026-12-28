#include <genesis.h>
#include "songs.h"

#define MVOL_PAGE   ((vu8 *)(Z80_RAM + 0x018D))
#define MVOL_TABLE  ((vu8 *)(Z80_RAM + 0x1800))
#define PITCH_TPAGE ((vu8 *)(Z80_RAM + 0x01FF))
#define SLOT_PAGE(i) ((vu8 *)(Z80_RAM + 0x1600 + ((i) << 8)))
#define MVOL_TABLES 21
#define MVOL_LEVELS (MVOL_TABLES + 1)

extern const u8 fmVolTable[100];
extern const u32 pcmvol_gain[MVOL_TABLES];
#define MVOL_BOOSTS 3
extern const u32 pcmvol_boost[MVOL_BOOSTS];

static void pcmvol_build(vu8 *d, u32 g)
{
    u32 acc = 1UL << 23;
    d[0] = 0;
    for (u16 i = 1; i < 128; i++) {
        acc += g;
        u16 w = acc >> 24;
        u8 v = w > 127 ? 127 : w;
        d[i] = v;
        d[256 - i] = -v;
    }
    acc += g;
    u16 w = acc >> 24;
    d[128] = -(u8)(w > 127 ? 127 : w);
}

static void pcmvol_make(vu8 *d, u16 lvl) { pcmvol_build(d, pcmvol_gain[lvl - 1]); }

static u8 mvol_level = 0xff;
static s8 slot_k[2];
static u8 slot_at[2] = { 0xff, 0xff };

static void slot_write(u16 fade, bool force)
{
    for (u16 i = 0; i < 2; i++) {
        if (!slot_k[i]) continue;
        s16 sum = slot_k[i] + (s16)fade;
        if (sum > MVOL_LEVELS) sum = MVOL_LEVELS;
        if (sum < -MVOL_BOOSTS) sum = -MVOL_BOOSTS;
        if (!force && (u8)sum == slot_at[i]) continue;
        vu8 *d = SLOT_PAGE(i);
        if (sum == MVOL_LEVELS) for (u16 j = 0; j < 256; j++) *d++ = 0;
        else if (sum > 0) pcmvol_make(d, sum);
        else if (sum == 0) for (u16 j = 0; j < 256; j++) *d++ = j;
        else pcmvol_build(d, pcmvol_boost[-sum - 1]);
        slot_at[i] = (u8)sum;
    }
}

static bool mvol_identity(void)
{
    vu8 *t = MVOL_TABLE;
    return t[0x01] == 0x01 && t[0x40] == 0x40 && t[0x7f] == 0x7f && t[0x80] == 0x80 && t[0xc1] == 0xc1 && t[0xff] == 0xff;
}

static void mvol_set(u16 lvl)
{
    if (!*MVOL_PAGE) mvol_level = mvol_identity() ? 0 : 0xff;
    if (lvl != mvol_level) {
        vu8 *d = MVOL_TABLE;
        if (!lvl) for (u16 i = 0; i < 256; i++) *d++ = i;
        else if (lvl == MVOL_LEVELS) for (u16 i = 0; i < 256; i++) *d++ = 0;
        else pcmvol_make(d, lvl);
        mvol_level = lvl;
    }
    *MVOL_PAGE = lvl ? 0x18 : 0;
}

static u8 mvol_want;
static bool mvol_held;
void pcmvol_hold_full(bool on)
{
    if (on == mvol_held) return;
    SYS_disableInts();
    bool taken = Z80_getAndRequestBus(TRUE);
    mvol_held = on;
    mvol_set(on ? 0 : mvol_want);
    if (!taken) Z80_releaseBus();
    SYS_enableInts();
}

static bool mvol_noise;
void pcmvol_noise(bool on) { mvol_noise = on; }

#define NOISE_RAW   ((vu8 *)(Z80_RAM + 0x01DF))
#define NOISE_DST   ((vu8 *)(Z80_RAM + 0x1D03))
static bool noise_out;
static bool noise_cut;
static bool noise_low;
static u8 noise_att;
void pcmvol_noise_fade(bool on) { noise_out = on; }

#ifdef NOISE_PAGE
static __attribute__((noinline)) void noise_fade(u16 att)
{
    static const u8 db4[NOISE_TABLES] = NOISE_DB4;
    if (*NOISE_DST == 0xff) { *NOISE_RAW = *PITCH_TPAGE; *NOISE_DST = 0xdf; }
    u16 raw = *NOISE_RAW, a = att * 3;
    if (!raw) return;
    u16 k = raw - NOISE_PAGE, want = (db4[k] + a) * 2;
    const u16 last = noise_out ? NOISE_TABLES - 1 : NOISE_TABLES - 2;
    while (k < last && want > db4[k] + db4[k + 1]) k++;
    *PITCH_TPAGE = NOISE_PAGE + k;
    if (noise_out && a * 2 > db4[NOISE_TABLES - 2] + db4[NOISE_TABLES - 1]) noise_cut = TRUE;
}
#endif

void pcmvol_noise_frame(void)
{
#ifdef NOISE_PAGE
    if (!noise_low) return;
    SYS_disableInts();
    bool t = Z80_getAndRequestBus(TRUE);
    noise_fade(noise_att);
    if (!noise_att) { if (*NOISE_RAW) *PITCH_TPAGE = *NOISE_RAW; *NOISE_DST = 0xff; noise_low = FALSE; }
    if (!t) Z80_releaseBus();
    SYS_enableInts();
#endif
}

void xgm2_music_pcm_volume(u16 value)
{
    noise_att = value >= 100 ? 0 : fmVolTable[value];
    if (mvol_noise && !noise_out && noise_att) noise_low = TRUE;
#ifdef NOISE_PAGE
    if (noise_out && !noise_cut) {
        bool t = Z80_getAndRequestBus(TRUE);
        noise_fade(value >= 100 ? 0 : fmVolTable[value]);
        if (noise_cut) *(vu8 *)(Z80_RAM + 0x018f) |= 1;
        if (!t) Z80_releaseBus();
        if (noise_cut) XGM2_stopPCM(SOUND_PCM_CH1);
    }
#endif
    if (mvol_noise) value = 100;
    u16 att = value >= 100 ? 0 : fmVolTable[value];
    u16 lvl = (att * 3 + 4) >> 3;
    if (lvl > MVOL_LEVELS) lvl = MVOL_LEVELS;
    bool taken = Z80_getAndRequestBus(TRUE);
    mvol_want = lvl;
    mvol_set(mvol_held ? 0 : lvl);
    slot_write(lvl, FALSE);
    if (!taken) Z80_releaseBus();
}

void pcmvol_song_start(s8 slot1, s8 slot2)
{
    bool taken = Z80_getAndRequestBus(TRUE);
    if (!*MVOL_PAGE) mvol_set(0);
    slot_k[0] = slot1; slot_k[1] = slot2;
    slot_at[0] = slot_at[1] = 0xff;
    slot_write(*MVOL_PAGE && mvol_level != 0xff ? mvol_level : 0, TRUE);
    noise_out = noise_cut = FALSE;
    *NOISE_DST = 0xff;
    *PITCH_TPAGE = 0;
    noise_low = mvol_noise && noise_att;
#ifdef NOISE_PAGE
    if (noise_low) { *NOISE_RAW = 0; *NOISE_DST = 0xdf; }
#endif
    if (!taken) Z80_releaseBus();
}
