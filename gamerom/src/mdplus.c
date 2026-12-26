#include "mdplus.h"

#if __has_include("mdplus_tab.inc")
#include "mdplus_tab.inc"
#else
const MdpSong mdplus_songs[] = { { 0, 0, 0, 0, 0, 0 } };
const u16 mdplus_marks[] = { 0xFFFF };
#endif

#define MDP_PORT    ((vu16 *)0x03F7FA)
#define MDP_RESULT  ((vu16 *)0x03F7FC)
#define MDP_CMD     ((vu16 *)0x03F7FE)
#define MDP_BUF     ((vu32 *)0x03F800)
#define MDP_BUF8    ((vu8 *)0x03F800)
#define MDP_ON      0xCD54

#define C_VERSION   0x1000
#define C_PLAY_ONCE 0x1100
#define C_PAUSE     0x1300
#define C_VOLUME    0x1500
#define C_STATUS    0x1600
#define C_PLAY_LOOP 0x1A00
#define C_PLAY_AT   0x1B00
#define LEADIN      150

bool mdplus_on;
bool mdplus_sd;
bool mdplus_enabled = TRUE;
static const MdpSong *cur;
static u32 t0;
static u32 pos0;
static u16 vol_now, vol_to, vol_step;
static bool fade_stop;
static const MdpSong *held;
static u32 held_pos;

__attribute__((noinline, section(".text.keepboot")))
static u16 mdp_cmd(u16 c, const u32 *args, u16 n, u8 *reply, u16 nr)
{
    u16 sr;
    __asm__ volatile ("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d"(sr) :: "cc");
    *MDP_PORT = MDP_ON;
    for (u16 i = 0; i < n; i++) MDP_BUF[i] = args[i];
    *MDP_CMD = c;
    for (u16 w = 0; w < 4000 && *MDP_CMD; w++) ;
    u16 r = *MDP_RESULT;
    for (u16 i = 0; i < nr; i++) reply[i] = MDP_BUF8[i];
    *MDP_PORT = 0;
    __asm__ volatile ("move.w %0,%%sr" :: "d"(sr) : "cc");
    return r;
}
static void cmd(u16 c) { mdp_cmd(c, NULL, 0, NULL, 0); }

__attribute__((noinline, section(".text.keepboot")))
static bool mdp_probe(void)
{
    u16 sr, r;
    __asm__ volatile ("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d"(sr) :: "cc");
    *MDP_PORT = MDP_ON;
    r = *MDP_PORT;
    *MDP_PORT = 0;
    __asm__ volatile ("move.w %0,%%sr" :: "d"(sr) : "cc");
    return r == MDP_ON;
}

static void wait_frames(u16 n)
{
    while (n--) {
        while (*(vu16 *)VDP_CTRL_PORT & VDP_VBLANK_FLAG) ;
        while (!(*(vu16 *)VDP_CTRL_PORT & VDP_VBLANK_FLAG)) ;
    }
}

void mdplus_init(void)
{
    mdplus_on = FALSE;
    if (!mdp_probe()) return;
    u8 v[6];
    mdp_cmd(C_VERSION, NULL, 0, v, 6);
    if (v[0] != 'M' || v[1] != 'E' || v[2] != 'G' || v[3] != 'A' || v[4] != 'S' || v[5] != 'D') return;
    mdplus_sd = TRUE;
    if (!mdplus_songs[0].track) return;
    cmd(C_VOLUME | 0);
    cmd(C_PLAY_ONCE | mdplus_songs[0].track);
    bool ok = FALSE;
    for (u16 i = 0; i < 30 && !ok; i++) {
        wait_frames(1);
        ok = mdp_cmd(C_STATUS, NULL, 0, NULL, 0) & 1;
    }
    cmd(C_PAUSE | 0);
    cmd(C_VOLUME | 255);
    vol_now = vol_to = 255 << 8;
    mdplus_on = ok;
}

static const MdpSong *find(u8 song)
{
    for (const MdpSong *s = mdplus_songs; s->track; s++)
        if (s->id == song) return s;
    return NULL;
}
bool mdplus_has(u8 song) { return mdplus_on && mdplus_enabled && find(song); }

static void set_vol(u16 v)
{
    vol_now = v;
    cmd(C_VOLUME | (v >> 8));
}
void mdplus_volume(u8 vol)
{
    vol_to = vol << 8; vol_step = 0; fade_stop = FALSE;
    if (cur) set_vol(vol_to); else vol_now = vol_to;
}

static inline u16 umod16(u32 a, u16 b)
{
    u32 hi = a >> 16;
    asm ("divu.w %1, %0" : "+d" (hi) : "d" (b) : "cc");
    u32 lo = (hi & 0xffff0000) | (a & 0xffff);
    asm ("divu.w %1, %0" : "+d" (lo) : "d" (b) : "cc");
    return lo >> 16;
}

static u32 position(void)
{
    u32 p = pos0 + (((vtimer - t0) * 5) >> 2);
    if ((cur->flags & MDP_LOOP) && p >= cur->sectors)
        p = cur->loop_sec + umod16(p - cur->loop_sec, cur->sectors - cur->loop_sec);
    return p;
}

static void start(const MdpSong *s, u32 at, u8 vol)
{
    cur = s; t0 = vtimer; pos0 = at;
    vol_now = vol_to = vol << 8; vol_step = 0; fade_stop = FALSE;
    cmd(C_VOLUME | vol);
    if (at) {
        u32 a[3] = { LEADIN + s->lba + at, LEADIN + s->lba + s->sectors, LEADIN + s->lba + s->loop_sec };
        mdp_cmd(C_PLAY_AT | (s->flags & MDP_LOOP ? 1 : 0), a, 3, NULL, 0);
    } else if (s->flags & MDP_LOOP) {
        u32 a = s->loop_sec;
        mdp_cmd(C_PLAY_LOOP | s->track, &a, 1, NULL, 0);
    } else cmd(C_PLAY_ONCE | s->track);
}
void mdplus_play(u8 song, u8 vol)
{
    const MdpSong *s = find(song);
    if (s) start(s, 0, vol);
}
void mdplus_stop(void)
{
    if (!cur) return;
    cmd(C_PAUSE | 0);
    cur = NULL; vol_step = 0; fade_stop = FALSE;
}

void mdplus_fade(u8 vol, u16 frames)
{
    vol_to = vol << 8; fade_stop = FALSE;
    if (!cur || !frames) { mdplus_volume(vol); return; }
    u16 d = vol_to > vol_now ? vol_to - vol_now : vol_now - vol_to;
    vol_step = d / frames; if (!vol_step) vol_step = 1;
}
void mdplus_fade_out(u16 frames)
{
    if (!cur) return;
    if (!frames) { mdplus_stop(); return; }
    mdplus_fade(0, frames);
    fade_stop = TRUE;
}
void mdplus_frame(void)
{
    if (!cur || !vol_step) return;
    u16 v = vol_now < vol_to ? (vol_to - vol_now <= vol_step ? vol_to : vol_now + vol_step)
                             : (vol_now - vol_to <= vol_step ? vol_to : vol_now - vol_step);
    if ((v >> 8) != (vol_now >> 8)) set_vol(v); else vol_now = v;
    if (v == vol_to) {
        vol_step = 0;
        if (fade_stop) mdplus_stop();
    }
}

bool mdplus_active(void)
{
    return cur && ((cur->flags & MDP_LOOP) || position() < cur->sectors);
}
bool mdplus_playing(void)
{
    return cur && (mdp_cmd(C_STATUS, NULL, 0, NULL, 0) & 1);
}

void mdplus_hold(void)
{
    held = cur;
    if (!cur) return;
    held_pos = position();
    if (held_pos >= cur->sectors) held = NULL;
}
bool mdplus_resume(u8 song, u8 vol)
{
    const MdpSong *s = held;
    held = NULL;
    if (!mdplus_on || !s || s->id != song) return FALSE;
    start(s, held_pos, vol);
    return TRUE;
}

s32 mdplus_mark(u8 song, u8 n)
{
    for (const u16 *p = mdplus_marks; *p != 0xFFFF; p += 2 + p[1])
        if (p[0] == song) return n >= 1 && n <= p[1] ? p[1 + n] : -1;
    return -1;
}
