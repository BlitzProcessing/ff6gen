#include "game.h"
#include "dbg.h"
#include "luts.h"
#include "songs.h"
#include "song_marks.h"
#include "mdplus.h"
#include "title_gfx.h"
#include "sfx_spc.h"
#include "snd/xgm2_ovl.h"
#include "battle_data.h"

u16 pad, pad_pressed;
volatile u16 debug_log[8] DBG_RAM;

#ifdef RELEASE
__attribute__((used, optimize("no-tree-loop-distribute-patterns"))) void *memmove(void *d, const void *s, u32 n)
{
    u8 *dp = d;
    const u8 *sp = s;
    if (dp < sp) while (n--) *dp++ = *sp++;
    else { dp += n; sp += n; while (n--) *--dp = *--sp; }
    return d;
}
#endif
#ifdef PROF
volatile u16 prof_acc[24] __attribute__((used));
u16 bp_fv;
u32 bp_ft;
#endif

u8 fade_state, brightness;
u16 pal_cur[64];
static u16 pal555[64];
static bool pal_dirty = TRUE, mod_active;
static u8 flash_rgb, flash_level, flash_speed;
static u8 flash_tgt;
static bool flash_sub;
static bool flash_bg;
u8 shake_mode;
bool flash_pending;

static u8 pal_filt[64];
static bool filt_any;
static u32 pal_modded[2];
#define MODDED(i) (pal_modded[(i) >> 5] & lut_bit[(i) & 31])
#define SET_MODDED(i) (pal_modded[(i) >> 5] |= lut_bit[(i) & 31])
static u16 md_to_555(u16 c);
static const u8 pal_mid[8] = { 0, 5, 9, 14, 18, 22, 27, 31 };
static u16 base555(u16 i)
{
    static const u16 filt[8] = { 0x0000, 0x001f, 0x03e0, 0x03ff, 0x7c00, 0x7c1f, 0x7fe0, 0x7fff };
    const u8 *mid = pal_mid;
    u16 m = pal_cur[i];
    u16 c = mid[(m >> 1) & 7] | (mid[(m >> 5) & 7] << 5) | (mid[(m >> 9) & 7] << 10);
    if (!pal_filt[i]) return c;
    u16 v = lut_third[(c & 31) + ((c >> 5) & 31) + ((c >> 10) & 31)];
    return (v | (v << 5) | (v << 10)) & filt[pal_filt[i] & 7];
}
void pal_changed(void)
{
    pal_dirty = TRUE;
    if (mod_active) { for (u16 i = 0; i < 64; i++) if (!MODDED(i)) pal555[i] = base555(i); }
    else if (filt_any) for (u16 i = 0; i < 64; i++) if (pal_filt[i]) pal555[i] = base555(i);
}
void pal_reload(void)
{
    mod_active = filt_any = FALSE;
    memset(pal_filt, 0, sizeof(pal_filt));
    pal_modded[0] = pal_modded[1] = 0;
    pal_dirty = TRUE;
}

static const u8 c3to5[8] = { 0, 4, 8, 13, 17, 22, 26, 31 };
#define C53(v) (((v) * 7 + 15) / 31)
static const u8 c5to3[32] = { C53(0), C53(1), C53(2), C53(3), C53(4), C53(5), C53(6), C53(7), C53(8), C53(9),
    C53(10), C53(11), C53(12), C53(13), C53(14), C53(15), C53(16), C53(17), C53(18), C53(19), C53(20), C53(21),
    C53(22), C53(23), C53(24), C53(25), C53(26), C53(27), C53(28), C53(29), C53(30), C53(31) };
#undef C53

static u16 md_to_555(u16 c)
{
    return c3to5[(c >> 1) & 7] | (c3to5[(c >> 5) & 7] << 5) | (c3to5[(c >> 9) & 7] << 10);
}
u16 pal_from_555(u16 c)
{
    return (c5to3[c & 31] << 1) | (c5to3[(c >> 5) & 31] << 5) | (c5to3[(c >> 10) & 31] << 9);
}

void pal_faded(const u16 *src, u16 *dst, u16 n, u8 level)
{
    extern void fade_run(const u16 *src, u16 *dst, u32 n, u32 level);
    if (level && level < 15) { fade_run(src, dst, n, level); return; }
    for (; n--; src++) *dst++ = level ? *src : 0;
}

void screen_off(void)
{
    PAL_setColor(0, 0);
    VDP_setEnable(FALSE);
}
void fade_in(u8 rate) { fade_state = rate & 0x1f; brightness = 0x10; }
void fade_out(u8 rate) { fade_state = (rate & 0x1f) | 0x80; brightness = 0xf0; }
void fade_menu(bool in) { if (in) fade_in(0x10); else fade_out(0x10); fade_state = (fade_state & 0x80) | 0x20; }

void pal_load(u16 first, u16 n)
{
    if (mod_active) for (u16 i = first; i < first + n; i++) pal555[i] = base555(i);
    pal_dirty = TRUE;
}
void pal_unmod(u16 first, u16 n)
{
    for (u16 i = first; i < first + n; i++) { pal_modded[i >> 5] &= ~(1ul << (i & 31)); if (mod_active) pal555[i] = base555(i); }
    pal_dirty = TRUE;
}
void pal_upload(TransferMethod tm);
void screen_update(void)
{
    u8 old = brightness >> 4;
    if (fade_state & 0x80) {
        if (!brightness) fade_state = 0;
        else brightness = brightness > (fade_state & 0x3f) ? brightness - (fade_state & 0x3f) : 0;
    } else if (fade_state) {
        if ((brightness & 0xf0) == 0xf0) fade_state = 0;
        else brightness = min(brightness + (fade_state & 0x3f), 0xff);
    }
    if (flash_speed & 0x80) {
        u16 n = flash_level + (flash_speed & 0x7f);
        flash_level = n > flash_tgt ? flash_tgt : n;
        pal_dirty = TRUE;
    } else if (flash_level) {
        flash_level = flash_level > flash_speed ? flash_level - flash_speed : 0;
        if (!flash_level) flash_speed = 0;
        pal_dirty = TRUE;
    }
    if ((brightness >> 4) != old) pal_dirty = TRUE;
    if (!pal_dirty) return;
    pal_upload(DMA_QUEUE);
}

u16 pal0_now(u16 i) { return mod_active ? pal_from_555(pal555[i]) : pal_cur[i]; }
u16 pal_out[64];
static u16 in_prev[64];
void pal0_resend(void)
{
    for (u16 i = 0; i < 16; i++) in_prev[i] = 0xffff;
    pal_dirty = TRUE;
}
void pal_upload(TransferMethod tm)
{
    pal_dirty = FALSE;
    u16 *const out = pal_out;
    static u32 in_key = 0xffffffffUL;
    static u16 tbl[3][32];
    static u32 tbl_key = 0xffffffffUL;
    const u8 lv = brightness >> 4;
    if (flash_level && !mod_active) {
        u16 (*const t8)[8] = (u16 (*)[8])tbl;
        tbl_key = 0xffffffffUL;
        s16 f = flash_level >> 3;
        u32 key = (u32)(brightness >> 4) << 24 | (u32)(flash_rgb & 0xe0) << 16 | (flash_bg != 0) | 0x80000000UL;
        bool all = (key ^ in_key) != 0;
        in_key = key;
        for (u16 ch = 0; ch < 3; ch++) {
            bool on = (flash_rgb & (0x20 << ch)) != 0;
            for (u16 l = 0; l < 8; l++) {
                s16 w = c3to5[l];
                if (on) w = flash_sub ? w - f : w + f;
                u16 e = (u16)c5to3[clamp(w, 0, 31)] << (1 + ch * 4);
                if (t8[ch][l] != e) { t8[ch][l] = e; all = TRUE; }
            }
        }
        u16 n_fx = flash_bg ? 32 : 64;
        extern void pal_flash_run(const u16 *src, u16 *prev, u16 *out, const u16 *tbl, u32 n);
        for (u16 i = 0; i < 64 && !all; i++) if (in_prev[i] != pal_cur[i]) all = TRUE;
        if (all || lv != 15) {
            pal_flash_run(pal_cur, in_prev, out, t8[0], n_fx);
            for (u16 i = n_fx; i < 64; i++) out[i] = in_prev[i] = pal_cur[i];
            if (lv != 15) pal_faded(out, out, 64, lv);
        }
        if (hud_fx_wanted()) {
            static const u8 fx_i[4] = { 1, 2, 8, 9 };
            for (u16 k = 0; k < 4; k++) hud_fx_top_n[k] = hud_fx_win_n[k] = out[fx_i[k]];
            hud_fx_on_n = FALSE;
            hud_fx_new = TRUE;
        }
    } else if (mod_active) {
        s16 f = flash_level >> 3;
        u32 key = (u32)(brightness >> 4) << 24 | (u32)(flash_level ? (flash_rgb & 0xe0) | flash_sub : 0) << 16 | (u16)f;
        for (u16 ch = 0; key != tbl_key && ch < 3; ch++) {
            bool on = flash_level && (flash_rgb & (0x20 << ch));
            for (s16 v = 0; v < 32; v++) {
                s16 w = on ? (flash_sub ? v - f : v + f) : v;
                tbl[ch][v] = (u16)c5to3[clamp(w, 0, 31)] << (1 + ch * 4);
            }
        }
        tbl_key = key;
        const u16 *tr = tbl[0], *tg = tbl[1], *tb = tbl[2];
        key |= 0x40000000UL;
        if (flash_bg && flash_level) key |= 0x00200000UL;
        u16 n_fx = flash_bg && flash_level ? 32 : 64;
        bool all = key != in_key || lv != 15;
        in_key = key;
        extern void pal_upload_run(const u16 *src, u16 *prev, u16 *out, const u16 *tbl, u32 n, u32 all);
        pal_upload_run(pal555, in_prev, out, tbl[0], n_fx, all);
        for (u16 i = n_fx; i < 64; i++) {
            u16 c = pal555[i];
            if (!all && c == in_prev[i]) continue;
            in_prev[i] = c;
            out[i] = pal_from_555(c);
        }
        if (lv != 15) pal_faded(out, out, 64, lv);
        if (hud_fx_wanted()) {
            static const u8 fx_i[4] = { 1, 2, 8, 9 };
            bool on = FALSE;
            for (u16 k = 0; k < 4; k++) {
                u16 c = md_to_555(pal_cur[fx_i[k]]);
                u16 w = tr[c & 31] | tg[(c >> 5) & 31] | tb[(c >> 10) & 31];
                if (lv != 15) pal_faded(&w, &w, 1, lv);
                hud_fx_top_n[k] = out[fx_i[k]];
                hud_fx_win_n[k] = w;
                if (w != out[fx_i[k]]) on = TRUE;
            }
            hud_fx_on_n = on;
            hud_fx_new = TRUE;
        }
    } else {
        if (hud_fx_on_n) { hud_fx_on_n = FALSE; hud_fx_new = TRUE; }
        u32 key = brightness >> 4;
        bool all = key != in_key;
        in_key = key;
        for (u16 i = 0; i < 64; i++) {
            if (!all && pal_cur[i] == in_prev[i]) continue;
            all = TRUE;
            break;
        }
        if (all) {
            memcpy(in_prev, pal_cur, sizeof in_prev);
            pal_faded(pal_cur, out, 64, lv);
        }
    }
    pal_faded(hud_shade[WIN_STYLE], hud_col, 6, lv);
    hud_col[4] = out[ui_pal * 16 + UI_FILL];
    u16 FILL_I = ui_pal * 16 + UI_FILL;
    if (tm == CPU && hud_on) {
        if (!DMA_transfer(CPU, DMA_CRAM, out, 0, FILL_I, 2) ||
            !DMA_transfer(CPU, DMA_CRAM, out + FILL_I + 1, (FILL_I + 1) * 2, 63 - FILL_I, 2)) pal_dirty = TRUE;
    } else if (!DMA_transfer(tm, DMA_CRAM, out, 0, 64, 2)) pal_dirty = TRUE;
}

void color_mod(bool sprites, u8 f, u8 first, u8 last)
{
    extern u32 obj_ff6_colours(u8 first, u8 last);
    u32 sm = sprites ? obj_ff6_colours(first, last) : 0;
    static const u8 lvl[4] = { 4, 8, 16, 31 };
    u8 fn = f >> 5, tr = (f & 0x10) ? lvl[f & 3] : 0, tg = (f & 0x08) ? lvl[f & 3] : 0, tb = (f & 0x04) ? lvl[f & 3] : 0;
    if (!mod_active) { for (u16 i = 0; i < 64; i++) pal555[i] = base555(i); mod_active = TRUE; }
    u16 a = sprites ? 32 : first * 32 / 128, z = sprites ? 63 : min(last * 32 / 128, 31);
    const u8 *fc = sprites || !md ? NULL : md->ff6col;
    if (fc) { a = 0; z = 31; }
    for (u16 i = a; i <= z; i++) {
        if (fc && (fc[i] == 0xff || fc[i] < first || fc[i] > last)) continue;
        if (sprites && !(sm >> (i - 32) & 1)) continue;
        if (sprites && dlg_state != DLG_CLOSED && (i == ui_pal * 16 + UI_SHADOW || i == ui_pal * 16 + UI_TEXT)) continue;
        if (!sprites && UI_FIELD_ENTRY(i)) continue;
        u16 c = pal555[i], base = base555(i);
        if (fc && fc[32]) {
            const u8 *e = fc + 33 + 2 * i;
            base = e[0] << 8 | e[1];
            if (!MODDED(i)) c = base;
        }
        s16 r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
        s16 r0 = base & 31, g0 = (base >> 5) & 31, b0 = (base >> 10) & 31;
        switch (fn) {
        case 1: if ((f & 0x10) && r < tr) r++; if ((f & 0x08) && g < tg) g++; if ((f & 0x04) && b < tb) b++; break;
        case 3: if (r > r0) r--; if (g > g0) g--; if (b > b0) b--; break;
        case 4: if ((f & 0x10) && r > 31 - tr) r--; if ((f & 0x08) && g > 31 - tg) g--; if ((f & 0x04) && b > 31 - tb) b--; break;
        case 6: if (r < r0) r++; if (g < g0) g++; if (b < b0) b++; break;
        case 5: {
            s16 ar = (((f & 0x10 ? lvl[f & 3] : 0) ^ 0xff) & 31) + 4, ag = (((f & 0x08 ? lvl[f & 3] : 0) ^ 0xff) & 31) + 4;
            s16 ab = (((f & 0x04 ? lvl[f & 3] : 0) ^ 0xff) & 31) + 4;
            r = max(0, r - ar); g = max(0, g - ag); b = max(0, b - ab);
            break;
        }
        case 2: break;
        default: r = r0; g = g0; b = b0; break;
        }
        pal555[i] = r | (g << 5) | (b << 10);
        SET_MODDED(i);
    }
    if (fn == 0 || fn == 7) {
        mod_active = filt_any; pal_modded[0] = pal_modded[1] = 0;
        if (sprites) { extern void obj_mod_outline_off(void); obj_mod_outline_off(); }
    }
    pal_dirty = TRUE;
}

WARM_O2 __attribute__((noinline)) void pal_offset(u8 first, u8 n, u8 r, u8 g, u8 b, bool sub, u32 skip)
{
    if (!mod_active) { for (u16 i = 0; i < 64; i++) pal555[i] = base555(i); mod_active = TRUE; }
    s16 dr = sub ? -r : r, dg = sub ? -g : g, db = sub ? -b : b;
    if (!filt_any) {
        extern void pal_offset_run(u16 *dst, const u16 *src, const u16 *tbl, u32 take, u32 n);
        u16 tbl[24];
        for (u16 l = 0; l < 8; l++) {
            s16 m = pal_mid[l];
            tbl[l] = clamp(m + dr, 0, 31);
            tbl[8 + l] = clamp(m + dg, 0, 31) << 5;
            tbl[16 + l] = clamp(m + db, 0, 31) << 10;
        }
        u32 take = ~skip;
        if (n < 32) take &= (1ul << n) - 1;
        pal_offset_run(&pal555[first], &pal_cur[first], tbl, take, n);
        u16 o = first & 31;
        pal_modded[first >> 5] |= take << o;
        if (o && first < 32) pal_modded[1] |= take >> (32 - o);
        pal_dirty = TRUE;
        return;
    }
    for (u16 k = 0; k < n; k++) {
        if (skip & (1ul << k)) continue;
        u16 c = base555(first + k);
        s16 cr = clamp((s16)(c & 31) + dr, 0, 31), cg = clamp((s16)((c >> 5) & 31) + dg, 0, 31);
        s16 cb = clamp((s16)((c >> 10) & 31) + db, 0, 31);
        pal555[first + k] = cr | (cg << 5) | (cb << 10);
        SET_MODDED(first + k);
    }
    pal_dirty = TRUE;
}

WARM_O2 void filter_pal(u8 f, u8 first, u8 last)
{
    if (!mod_active) { for (u16 i = 0; i < 64; i++) pal555[i] = base555(i); mod_active = TRUE; }
    for (u16 i = first; i <= last; i++)
        for (u16 k = i < 128 ? i * 32 / 128 : 32 + (i & 15); k < 64; k += 16) {
            if (UI_FIELD_ENTRY(k)) break;
            pal_filt[k] = 0x80 | (f & 7);
            pal555[k] = base555(k);
            if (i < 128) break;
        }
    if (first <= 119 && last >= 119 && last < 128)
        for (u16 k = 30; k < 32; k++) {
            if (UI_FIELD_ENTRY(k)) continue;
            pal_filt[k] = 0x80 | (f & 7);
            pal555[k] = base555(k);
        }
    filt_any = TRUE;
    pal_dirty = TRUE;
}

void screen_flash(u8 c) { flash_rgb = c & 0xe0; flash_level = 0xf8; flash_speed = 8; flash_sub = FALSE; flash_bg = FALSE; pal_dirty = TRUE; }
void field_flash(u8 c) { screen_flash(c); flash_bg = TRUE; }
void fixed_color(bool sub, u8 v)
{
    static const u8 rate_tbl[4] = { 0x81, 0x82, 0x84, 0x84 };
    if (flash_level) { flash_speed &= 0x7f; return; }
    flash_rgb = v & 0xe0;
    flash_tgt = ((v & 7) * 4 + 3) << 3;
    flash_speed = rate_tbl[(v >> 3) & 3];
    flash_level = 0;
    flash_sub = sub;
    flash_bg = TRUE;
    pal_dirty = TRUE;
}
void fixed_color_off(void) { flash_level = flash_speed = 0; pal_dirty = TRUE; }

static u8 shake_amp;
static void update_shake(void)
{
    static const u8 and_tbl[4] = { 0, 3, 6, 12 };
    if (game_frame & 1) {
        shake_amp = shake_amp * 0xc0 >> 8;
        shake_y = 0;
        return;
    }
    u8 a = shake_mode & 3;
    if (a) {
        u8 f = (shake_mode >> 2) & 3;
        if (!f) {
            shake_mode &= 0xfc;
            shake_amp = and_tbl[a];
        } else if (!(field_rand() & and_tbl[f])) shake_amp = field_rand() & and_tbl[a];
    }
    shake_y = (shake_mode & 0xf0) ? shake_amp : 0;
}

u8 song_cur;
u8 song_prev;
static u8 song_vol = 0xff;
static bool xgm_full;
static bool song_resuming;
static bool song_out;
void pcmvol_song_start(s8 slot1, s8 slot2);
void pcmvol_noise(bool on);
void pcmvol_noise_fade(bool on);
static void music_pcm_mute(bool on)
{
    bool taken = Z80_getAndRequestBus(TRUE);
    *(vu8 *)(Z80_RAM + 0x018f) = (*(vu8 *)(Z80_RAM + 0x018f) & 2) | on;
    if (!taken) Z80_releaseBus();
    if (on) XGM2_stopPCM(SOUND_PCM_CH1);
}
static void music_samples(u8 t)
{
    u16 base = ((u32)music_bank + 0x400) >> 8;
    u16 k = song_samples_at[t], n = song_samples_at[t + 1] - k;
    bool taken = Z80_getAndRequestBus(TRUE);
    vu8 *d = (vu8 *)(Z80_RAM + 0x1C00);
    for (u16 i = 0; i < n; i++, k++) {
        u16 a = song_samples[k][0] + base, e = song_samples[k][1] + base;
        d[2 * i] = a; d[2 * i + 1] = a >> 8;
        d[0x80 + 2 * i] = e; d[0x81 + 2 * i] = e >> 8;
    }
    if (!taken) Z80_releaseBus();
}
void sound_play_song(u8 song, u8 flags) { sound_play_song_vol(song, flags, 0xff); }
#define SONG_PT_TRAIN 0x20
#define SONG_PT_MUSIC 0x60
u8 song_pt_cont;
static u32 song_t0;
static u32 song_pt_at;
void sound_continue_song(void)
{
#ifdef SONG_PART_FC_FIRST
    if (song_cur != SONG_PT_TRAIN || song_out || song_pt_cont) return;
    song_pt_cont = TRUE;
    u32 e = (vtimer - song_t0) << 8, at = (u32)SONG_PART_FC_FIRST << 8;
    while (at < e) at += SONG_PART_FC_LOOP;
    song_pt_at = song_t0 + ((at + 128) >> 8);
    if (!song_pt_at) song_pt_at = 1;
#endif
}
bool sound_song_at(u8 n)
{
    if (mdplus_active()) {
        s32 m = mdplus_mark(song_cur, n);
        if (m >= 0) return vtimer - song_t0 >= (u32)m;
    }
    const u16 *p = song_marks;
    while (*p != 0xFFFF) {
        if (p[0] == song_cur) return n == 0 || n > p[1] || vtimer - song_t0 >= p[1 + n];
        p += 2 + p[1];
    }
    return TRUE;
}
#define FADE_FRAMES(d) divu(mulu_hw(d, 41), 20)
static s16 tempo_r8;
static s16 tempo_step;
static u16 tempo_n;
static u8 tempo_to;
static u8 tempo_last;
#define TEMPO_BASE 60
static void tempo_apply(void)
{
    u32 base = TEMPO_BASE;
    u32 t = tempo_r8 >= 0 ? (base * (32768UL + tempo_r8) + 16384) >> 15
                          : (base * (65536UL + tempo_r8) + 32768) >> 16;
    if (t < base / 2) t = base / 2;
    if (t > base * 2) t = base * 2;
    if (t != tempo_last) { tempo_last = t; XGM2_setMusicTempo(t); }
}
static void tempo_reset(void)
{
    tempo_n = 0;
    tempo_r8 = 0;
    if (tempo_last && tempo_last != TEMPO_BASE) { tempo_last = TEMPO_BASE; XGM2_setMusicTempo(TEMPO_BASE); }
}
void sound_tempo(u8 dur, u8 ratio)
{
    if (mdplus_active()) return;
    u16 n = FADE_FRAMES(dur);
    s16 to = (s8)ratio;
    if (n < 2) { tempo_n = 0; tempo_r8 = to << 8; tempo_apply(); return; }
    tempo_to = ratio;
    tempo_n = n;
    tempo_step = divs_hw((s32)to * 256 - tempo_r8, n);
}
static s16 pitch_r8;
static s16 pitch_step;
static u16 pitch_n;
static u8 pitch_to;
static u16 pitch_k = 256;
static u16 pitch_want = 256;
#define Z80_PITCH ((vu8 *)(Z80_RAM + 0x0118))
static bool pitch_voice_off;
static void pitch_voice(bool off)
{
    if (off == pitch_voice_off) return;
    pitch_voice_off = off;
    bool taken = Z80_getAndRequestBus(TRUE);
    *(vu8 *)(Z80_RAM + 0x018f) = (*(vu8 *)(Z80_RAM + 0x018f) & 1) | (off << 1);
    if (!taken) Z80_releaseBus();
    if (off) XGM2_stopPCM(SOUND_PCM_CH1);
}
static void pitch_send(void)
{
    if (pitch_want == pitch_k) return;
    bool taken = Z80_getAndRequestBus(TRUE);
    vu8 *z = Z80_PITCH;
    if (!z[0]) {
        u16 k = pitch_want, kp = divu_hw(65536UL + (k >> 1), k);
        if (kp > 511) kp = 511;
        z[1] = k != 256; z[2] = k; z[3] = k >> 8; z[4] = kp; z[5] = kp >> 8;
        z[0] = 1;
        pitch_k = k;
    }
    if (!taken) Z80_releaseBus();
}
static void pitch_apply(void)
{
    s16 r = pitch_r8 >> 8;
    pitch_want = 256 + (r >= 0 ? 2 * r : r);
    pitch_send();
    if (!pitch_n && pitch_want == 256) pitch_voice(FALSE);
}
static void pitch_reset(void)
{
    pitch_n = 0;
    pitch_r8 = 0;
    pitch_want = 256;
    pitch_send();
    pitch_voice(FALSE);
}
volatile u16 ovl_stall, ovl_polls;
void sound_overlay(u8 img)
{
    vu8 *req = (vu8 *)(Z80_RAM + XGM2_OVL_REQ), *have = (vu8 *)(Z80_RAM + XGM2_OVL_IMG);
    SYS_disableInts();
    bool taken = Z80_getAndRequestBus(TRUE);
    if (taken || *have == img) {
        if (!taken) Z80_releaseBus();
        SYS_enableInts();
        return;
    }
    *req = 1;
    u32 t0 = vtimer;
    u16 n = 0;
    for (;;) {
        Z80_releaseBus();
        SYS_enableInts();
        waitSubTick(10);
        SYS_disableInts();
        Z80_requestBus(TRUE);
        n++;
        if (*req == 2) break;
        if (vtimer - t0 > 3) {
            *req = 0;
            Z80_releaseBus();
            SYS_enableInts();
            return;
        }
    }
    u8 v0 = *(vu8 *)VDP_HVCOUNTER_PORT;
    if (!img) {
        Z80_PITCH[0] = 0;
        Z80_PITCH[1] = 0;
        *(vu8 *)(Z80_RAM + 0x0198) = 0;
        pitch_k = 256;
    }
    const u8 *s = xgm2_ovl_img[img];
    vu8 *d = (vu8 *)(Z80_RAM + XGM2_OVL_ADDR);
    u16 c = XGM2_OVL_SIZE - 1;
    __asm__ volatile ("1: move.b (%0)+,(%1)+\n\tdbra %2,1b" : "+a" (s), "+a" (d), "+d" (c) :: "memory");
    *have = img;
    *req = 0;
    Z80_releaseBus();
    u8 v1 = *(vu8 *)VDP_HVCOUNTER_PORT;
    SYS_enableInts();
    ovl_stall = (u8)(v1 - v0);
    ovl_polls = n;
}
void sound_pitch(u8 dur, u8 ratio)
{
    if (mdplus_active()) return;
    if (ratio) sound_overlay(1);
    u16 n = FADE_FRAMES(dur);
    s16 to = (s8)ratio;
    if (to) pitch_voice(TRUE);
    if (n < 2) { pitch_n = 0; pitch_r8 = to << 8; pitch_apply(); return; }
    pitch_to = ratio;
    pitch_n = n;
    pitch_step = divs_hw((s32)to * 256 - pitch_r8, n);
}
void sound_part_frame(void)
{
    mdplus_frame();
    if (tempo_n) {
        if (--tempo_n) tempo_r8 += tempo_step; else tempo_r8 = (s16)((s8)tempo_to) << 8;
        tempo_apply();
    }
    if (pitch_n) {
        if (--pitch_n) pitch_r8 += pitch_step; else pitch_r8 = (s16)((s8)pitch_to) << 8;
        pitch_apply();
    } else pitch_send();
    if (!song_pt_at || (s32)(vtimer - song_pt_at) < 0) return;
    song_pt_at = 0;
    if (song_cur == SONG_PT_TRAIN && !song_out) sound_play_song(SONG_PT_MUSIC, 0);
}
  __attribute__((noclone)) void sound_play_song_vol(u8 song, u8 flags, u8 vol)
{
    if (song == 0x1e) vol = 0xff;
    if (song == SONG_PT_TRAIN && song_pt_cont) song = SONG_PT_MUSIC;
    bool cd = mdplus_has(song);
    if (vol != song_vol || cd != xgm_full) {
        song_vol = vol;
        xgm_full = cd;
        u16 v = cd ? 100 : divu(mulu_hw(vol, 100) + 127, 255);
        XGM2_setFMVolume(v);
        XGM2_setPSGVolume(v);
    }
    if (song == song_cur && !song_out && (cd ? mdplus_active() : XGM2_isPlaying() || song == 0x3f)) return;
    if (flags & 0x84) mdplus_hold();
    if (song != song_cur) song_prev = song_cur;
    song_cur = song;
    song_out = FALSE;
    song_t0 = vtimer;
    tempo_reset();
    pitch_reset();
    if (song != SONG_PT_TRAIN) song_pt_at = 0;
    if (cd) {
        sfx_choco(FALSE);
        XGM2_stop();
        music_pcm_mute(FALSE);
        XGM2_stopPCM(SOUND_PCM_CH1);
        pcmvol_noise(FALSE);
        pcmvol_song_start(0, 0);
        if (!(song_resuming && mdplus_resume(song, vol))) mdplus_play(song, vol);
        return;
    }
    mdplus_stop();
    if (song == 0x3f) {
        XGM2_stop();
        sfx_choco(TRUE);
        return;
    }
    sfx_choco(FALSE);
    if (XGM2_isProcessingFade()) XGM2_fadeTo(100, 100, 2);
    u8 t = song < NUM_SONGS ? song_track[song] : 0xff;
    music_pcm_mute(FALSE);
    XGM2_stopPCM(SOUND_PCM_CH1);
    XGM2_stopPCM(SOUND_PCM_CH2);
    if (t != 0xff) {
        sound_overlay(song_opera[t]);
        XGM2_load(music_bank);
        music_samples(t);
        pcmvol_noise(song == 0x39 || song == 0x1e || song == 0x3a || song == 0x4f || song == 0x3c || song == 0x48);
        pcmvol_song_start(song_pcm_slot[t][0], song_pcm_slot[t][1]);
        XGM2_playTrack(t);
    } else XGM2_stop();
}
void sound_fade_song(u8 song, u8 dur)
{
    u8 was = song_out ? 0 : song_cur;
    sound_play_song(song, 0);
    if (mdplus_active()) {
        if (dur && song != was) { mdplus_volume(0); mdplus_fade(song_vol, FADE_FRAMES(dur)); }
        return;
    }
    if (dur && song != was && song != 0x39 && song != 0x1e && song != 0x3c && song != 0x48 && XGM2_isPlaying()) XGM2_fadeIn(FADE_FRAMES(dur));
}
bool sound_song_changes(u8 song)
{
    if (song == SONG_PT_TRAIN && song_pt_cont) song = SONG_PT_MUSIC;
    return song != song_cur || song_out || !(mdplus_has(song) ? mdplus_active() : XGM2_isPlaying() || song == 0x3f);
}
void sound_resume_song(u8 song, u8 dur)
{
    song_resuming = TRUE;
    sound_fade_song(song, dur);
    song_resuming = FALSE;
}
void sound_set_cd(bool on)
{
    extern u8 cfg_menu;
    cfg_menu = on ? cfg_menu & ~CFG_CD_OFF : cfg_menu | CFG_CD_OFF;
    if (!mdplus_on || on == mdplus_enabled) return;
    mdplus_enabled = on;
    if (song_out || !song_cur) return;
    song_out = TRUE;
    sound_play_song_vol(song_cur, 0, song_vol);
}
bool sound_song_playing(void)
{
    return mdplus_active() ? mdplus_playing() : XGM2_isPlaying();
}
void sound_stop_song(void)
{
    mdplus_stop();
    XGM2_stop();
    sfx_choco(FALSE);
    song_out = TRUE;
}

void sound_duck(bool on)
{
    extern const u8 fmVolTable[100];
    if (mdplus_active()) { mdplus_volume(on ? song_vol >> 1 : song_vol); return; }
    u16 v = divu(mulu_hw(song_vol, 100) + 127, 255);
    if (on) {
        u16 att = (v >= 100 ? 0 : fmVolTable[v]) + 8;
        while (v && (v >= 100 || fmVolTable[v] < att)) v--;
        while (v && fmVolTable[v - 1] == fmVolTable[v]) v--;
    }
    if (XGM2_isProcessingFade()) return;
    XGM2_setFMVolume(v);
    XGM2_setPSGVolume(v);
}

void sound_fade_vol(u8 dur, u8 vol)
{
    u16 v = divu(mulu_hw(vol, 100) + 127, 255);
    song_vol = vol;
    if (mdplus_active()) { mdplus_fade(vol, max(FADE_FRAMES(dur), 1)); return; }
    if (XGM2_isPlaying()) XGM2_fadeTo(v, v, max(FADE_FRAMES(dur), 1));
}
void sound_fade_out(u8 dur)
{
    if (mdplus_active()) mdplus_fade_out(FADE_FRAMES(dur));
    else if (dur && XGM2_isPlaying()) { pcmvol_noise_fade(TRUE); XGM2_fadeOutAndStop(FADE_FRAMES(dur)); }
    else { XGM2_stop(); XGM2_stopPCM(SOUND_PCM_CH1); }
    sfx_choco(FALSE);
    song_out = TRUE;
}

COLD_OS void run_battle(void)
{
    battle_pending = FALSE;
    { extern u8 battle_11e4; battle_11e4 = (event_bits[0x57] & 0x10) >> 1; }
    if (!(battle_bg & 0x40)) { if (!battle_keeps_song(battle_group)) mdplus_stop(); sfx_battle(); }
    hud_wave(FALSE, 0);
    if (!(battle_bg & 0x80)) field_battle_mosaic();
    bool rand = !event_running();
    extern void push_char_flags(void);
    push_char_flags();
    bool in_arena = dbg_arena_begin();
    battle_run(battle_group);
    if (in_arena) {
        dbg_arena_end();
        rand = FALSE;
    }
    extern void pop_char_flags(void);
    pop_char_flags();
    { extern u8 field_party_z(void); if (!on_world) next_z = field_party_z(); }
    reload_same_map = TRUE;
    map_load_pending = TRUE;
    extern bool event_next_game_over(void);
    if (!rand && !in_arena && (battle_switches[8] & 1) && event_next_game_over()) map_song_off = TRUE;
    extern bool event_next_song(void);
    if (!rand && !in_arena && event_next_song()) map_song_off = TRUE;
    if (rand && (battle_switches[8] & 1)) {
        event_start(EV_GAME_OVER);
        map_flags |= 0x40;
        map_song_off = TRUE;
    }
}

bool restore_pending;
static void restart_game(void)
{
    struct { u8 actor, level; u32 exp; } keep[NUM_CHARS];
    restore_pending = FALSE;
    event_init();
    for (u16 i = 0; i < NUM_CHARS; i++) keep[i].actor = chars[i].actor, keep[i].level = chars[i].level, keep[i].exp = chars[i].exp;
    s8 k = menu_load();
    if (k < 0 || !load_game(k)) SYS_hardReset();
    for (u16 i = 0; i < NUM_CHARS; i++) {
        Char *c = &chars[i];
        if (c->actor != keep[i].actor || !c->level) continue;
        for (; c->level < keep[i].level; c->level++) {
            c->max_hp = min(c->max_hp + level_up_hp[c->level - 1], 9999);
            c->max_mp = min(c->max_mp + level_up_mp[c->level - 1], 999);
        }
        c->exp = keep[i].exp;
    }
}

extern void fire_wave_at(u16 f);

#define F_COPY_IN 2224
#define F_FADE    3184
#define F_ATTRACT_END 4849
#define F_HELD    2400
extern void title_attract_start(u16 f, bool load);
extern u16 title_attract(u16 i0), title_f(void);
extern bool title_scanning(void);
static u16 att_from = 1800;

typedef struct { u16 *dst; u8 n, speed, wait, left; u16 c[16], t[16]; } PalFade;
#define PFADE_N 4
#define PFADE_AT 0x1800
#define pfade ((PalFade *)(arena + PFADE_AT))
_Static_assert(PFADE_AT + PFADE_N * sizeof(PalFade) <= 0x1c00, "the title's fades in the arena");
static const u8 g3to5[8] = { 0, 4, 9, 13, 18, 22, 27, 31 };
static u16 g2s(u16 g)
{
    return g3to5[(g >> 1) & 7] | (g3to5[(g >> 5) & 7] << 5) | (g3to5[(g >> 9) & 7] << 10);
}
static u16 s2g(u16 s) { return pal_from_555(s); }
void pal_fade(u16 *dst, const u16 *to, u16 n, u8 speed)
{
    PalFade *p = pfade;
    while (p->left) p++;
    p->dst = dst; p->n = n; p->speed = speed; p->wait = 1; p->left = 31;
    for (u16 i = 0; i < n; i++) { p->c[i] = g2s(dst[i]); p->t[i] = to ? g2s(to[i]) : 0x1063; }
}
void pal_fades_clear(void) { memset(pfade, 0, PFADE_N * sizeof(PalFade)); }
void pal_fades(void)
{
    bool ch = FALSE;
    for (PalFade *p = pfade; p < pfade + PFADE_N; p++) {
        if (!p->left || --p->wait) continue;
        p->wait = p->speed;
        for (u16 i = 0; i < p->n; i++) {
            u16 c = p->c[i], t = p->t[i], o = 0;
            for (u16 k = 0; k < 15; k += 5) {
                s16 v = (c >> k) & 31, d = ((t >> k) & 31) - v;
                if (d < 0) v--;
                else if (d && d >= p->left) v++;
                o |= v << k;
            }
            p->c[i] = o;
            p->dst[i] = s2g(o);
        }
        p->left--;
        ch = TRUE;
    }
    if (ch) pal_changed();
}

#define HAND_SHADOW 12
#define HAND_TEXT 13
#define HAND_GREY 14
COLD_OS static void hand_load(void)
{
    u32 t[32];
    memset(t, 0, sizeof(t));
    static const u8 col[16] = { [0xc] = HAND_SHADOW, [0xd] = HAND_TEXT, [0xe] = HAND_TEXT, [0xf] = HAND_GREY };
    for (u16 y = 0; y < 12; y++)
        for (u16 x = 0; x < 16; x++) {
            u32 c = col[menu_hand[y * 16 + x] & 15];
            if (c) t[((x >> 3) * 2 + ((y + 2) >> 3)) * 8 + ((y + 2) & 7)] |= c << (28 - (x & 7) * 4);
        }
    VDP_loadTileData(t, T_OBJ, 4, CPU);
    pal_cur[16 + HAND_SHADOW] = UI_COL_BLACK;
    pal_cur[16 + HAND_TEXT] = UI_COL_WHITE;
    pal_cur[16 + HAND_GREY] = UI_COL_GREY;
}
static u16 bolt_n;
static void hand_at(u16 col, u16 row)
{
    VDP_setSpriteFull(0, col * 8 - 16, row ? row * 8 - 4 : -32, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL1, 1, 0, 0, T_OBJ), bolt_n ? 1 : 0);
    VDP_updateSprites(1 + bolt_n, DMA);
}

static void fire_wave_off(void)
{
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    VDP_setHorizontalScroll(BG_A, 0);
    VDP_setHorizontalScroll(BG_B, 0);
}

extern const u16 t_fire;
#define COPY_ROW 20
COLD_OS void title_layout(void)
{
    static const s16 zero[224];
    VDP_setScrollingMode(HSCROLL_LINE, VSCROLL_PLANE);
    VDP_setHorizontalScrollLine(BG_A, 0, (s16 *)zero, 224, CPU);
    VDP_setHorizontalScrollLine(BG_B, 0, (s16 *)zero, 224, CPU);
    u16 c63[FIRE_ROWS], a = TILE_ATTR_FULL(PAL2, 0, 0, 0, t_fire);
    for (u16 y = 0; y < FIRE_ROWS; y++) {
        const u16 *r = &fire_map[y * FIRE_COLS];
        c63[y] = a + r[0];
        VDP_setTileMapDataRowEx(BG_B, r + 1, a, FIRE_ROW0 + y, 0, FIRE_COLS - 1, CPU);
    }
    map_run(BG_B, 63, FIRE_ROW0, c63, FIRE_ROWS, TRUE);
    VDP_setTileMapDataRectEx(BG_A, title_map, TILE_ATTR_FULL(PAL0, 0, 0, 0, TILE_USER_INDEX), 0, 0, 32, COPY_ROW, 32, CPU);
}
COLD_OS static void title_copy(bool menu)
{
    for (u16 r = COPY_ROW; r < COPY_ROW + 2; r++)
        for (u16 x = 0; x < 32; x++) {
            u16 t = title_map[r * 32 + x];
            if (t && !(menu && r > COPY_ROW && x >= 11 && x < 11 + 8))
                VDP_setTileMapXY(BG_A, TILE_ATTR_FULL(PAL0, 0, 0, 0, TILE_USER_INDEX) + t, x, r);
        }
}

COLD_OS static void title_draw(bool keep)
{
    if (!keep) VDP_setEnable(FALSE);
    SYS_disableInts();
    if (!keep) {
        VDP_clearPlane(BG_A, TRUE);
        VDP_clearPlane(BG_B, TRUE);
        VDP_setVerticalScroll(BG_A, 0); VDP_setVerticalScroll(BG_B, 0);
    }
    VDP_resetSprites();
    VDP_updateSprites(1, DMA);
    SYS_enableInts();
    if (!keep) {
        load_tiles_lz(title_tiles, TILE_USER_INDEX);
        load_tiles_lz(fire_tiles, t_fire);
        VDP_loadFont(&font_default, DMA);
    }
    memcpy(pal_cur, title_pal, 32);
    ui_pal_set(PAL3);
    for (u16 i = 0; i < 16; i++) pal_cur[16 + i] = pal_cur[48 + i] = title_pal[0];
    pal_cur[16 + 15] = 0xccc;
    title_attract_start(att_from, !keep);
    if (att_from < F_COPY_IN)
        for (u16 i = 0; i < TITLE_COPYN; i++) pal_cur[TITLE_COPY0 + i] = title_pal[0];
    if (!keep) {
        SYS_disableInts();
        title_layout();
        SYS_enableInts();
    }
    VDP_setTextPlane(BG_A);
    VDP_setTextPalette(PAL1);
    memcpy(pal_cur + 32, fire_pal, 32);
    hand_load();
    pal_changed();
    screen_update();
    SYS_doVBlankProcess();
    VDP_setEnable(TRUE);
}

static void text_screen(void)
{
    SYS_disableInts();
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    SYS_enableInts();
    for (u16 i = 0; i < 16; i++) pal_cur[i] = 0;
    pal_cur[16 + 15] = 0xeee;
    hand_load();
    pal_changed();
}

static u16 menu_prev;
static u16 menu_pressed(void)
{
    u16 p = JOY_readJoypad(JOY_1), pressed = p & ~menu_prev;
    menu_prev = p;
    return pressed;
}

static void menu_frame(void)
{
    game_frame++;
    sfx_update();
    screen_update();
    SYS_doVBlankProcess();
}

#define PLAYER_MAX 96
COLD_OS void music_player(void)
{
    u8 ids[PLAYER_MAX];
    u16 n = 0;
    for (u16 id = 1; id < NUM_SONGS && n < PLAYER_MAX; id++) if (song_title[id]) ids[n++] = id;
    u16 width = VDP_getScreenWidth();
    text_screen();
    VDP_setScreenWidth320();
    VDP_drawText("MUSIC PLAYER", 14, 1);
    VDP_drawText("C play  B stop  START back", 7, 26);
    if (mdplus_on) VDP_drawText("LEFT/RIGHT  CD music (MD+)", 7, 27);
    u16 sel = 0, top = 0, playing = 0xffff;
    bool redraw = TRUE;
    while (TRUE) {
        u16 pr = menu_pressed();
        if (pr & BUTTON_UP) { sel = sel ? sel - 1 : n - 1; redraw = TRUE; }
        if (pr & BUTTON_DOWN) { sel = sel + 1 < n ? sel + 1 : 0; redraw = TRUE; }
        if (pr & (BUTTON_C | BUTTON_A)) {
            sound_play_song(ids[sel], 0); playing = sel;
            redraw = TRUE;
        }
        if (pr & BUTTON_B) { sound_fade_out(0); playing = 0xffff; redraw = TRUE; }
        if (mdplus_on && (pr & (BUTTON_LEFT | BUTTON_RIGHT))) { sound_set_cd(!mdplus_enabled); redraw = TRUE; }
        if (pr & BUTTON_START) break;
        if (redraw) {
            if (sel < top) top = sel;
            if (sel >= top + 20) top = sel - 19;
            for (u16 r = 0; r < 20; r++) {
                char line[41];
                u16 k = top + r;
                memset(line, ' ', 40);
                line[40] = 0;
                if (k < n) {
                    u16 id = ids[k];
                    line[5] = "0123456789ABCDEF"[(id >> 4) & 15];
                    line[6] = "0123456789ABCDEF"[id & 15];
                    const char *t = song_title[id];
                    for (u16 c = 0; t[c] && c < 29; c++) line[8 + c] = t[c];
                    if (k == playing) line[38] = '*';
                }
                VDP_drawText(line, 0, 4 + r);
            }
            hand_at(3, 4 + sel - top);
            if (mdplus_on) VDP_drawText(mdplus_enabled ? "CD music  ON " : "CD music  OFF", 14, 2);
            redraw = FALSE;
        }
        menu_frame();
    }
    if (width != 320) VDP_setScreenWidth256();
}

bool pad_six(void)
{
    static bool six;
    static u8 cand;
    static u32 since;
    u8 set = (cfg_ctrl >> 5) & 3;
    if (set) return set == 2;
    if (JOY_readJoypad(JOY_1) & (BUTTON_X | BUTTON_Y | BUTTON_Z | BUTTON_MODE)) { cand = JOY_TYPE_PAD6; six = TRUE; return TRUE; }
    u8 t = JOY_getJoypadType(JOY_1);
    if (t != JOY_TYPE_PAD6 && t != JOY_TYPE_PAD3) return six;
    if ((t == JOY_TYPE_PAD6) == six) cand = t;
    else if (t != cand) { cand = t; since = vtimer; }
    else if (vtimer - since >= 30) six = t == JOY_TYPE_PAD6;
    return six;
}

static void controls_screen(void)
{
    text_screen();
    VDP_drawText("CONTROLS", 12, 1);
    u8 type = 0xff;
    while (TRUE) {
        u8 t = pad_six();
        if (t != type) {
            type = t;
            for (u16 r = 3; r < 26; r++) VDP_clearText(0, r, 32);
            bool six = type;
            VDP_drawText(six ? "6-button pad" : "3-button pad", 10, 3);
            static const char *const common[] = {
                "D-pad    walk",
                "C        talk, confirm",
                "B        cancel; hold to dash",
                "A        menu",
                "START    title: choose",
            };
            for (u16 i = 0; i < 5; i++) VDP_drawText(common[i], 2, 6 + i);
            VDP_drawText(six ? "X, START switch party" : "START    switch party", 2, 11);
            VDP_drawText("In battle", 2, 13);
            VDP_drawText("C        choose a command", 2, 15);
            VDP_drawText("B        back", 2, 16);
            if (six) VDP_drawText("Y + Z    hold: run away", 2, 17);
            else VDP_drawText("A + B    hold: run away", 2, 17);
            if (six) VDP_drawText("(A + B also runs)", 2, 18);
            VDP_drawText("B or START back", 8, 26);
        }
        u16 pr = menu_pressed();
        if (pr & (BUTTON_B | BUTTON_START)) break;
        menu_frame();
    }
}

volatile u8 dbg_scene DBG_RAM;
static u8 title_choice;
COLD_OS static u8 title_screen(void)
{
    static const char *const all[4] = { "New Game", "Continue", "Music Player", "Controls" };
    const char *items[4];
    u8 ids[4], n = 0;
    bool menu = save_exists();
    if (menu) for (u16 k = 0; k < 4; k++) { ids[n] = k; items[n++] = all[k]; }
    u8 sel = save_exists() ? 1 : 0;
    bool first = TRUE;
    extern bool title_intro(void);
    if (DBG) dbg_scene = 1;
    bool keep = !title_intro();
    bool start = !keep;
    title_choice = sel;
    if (DBG) dbg_scene = 2;
    menu_prev = 0xffff;
    att_from = 1800;
    if (start) fire_wave_off();
    while (!start) {
        title_draw(keep);
        keep = FALSE;
        for (u16 i = 0; i < n; i++) VDP_drawText(items[i], 11, 21 + i);
        if (att_from >= F_COPY_IN) title_copy(menu);
        if (first) { sound_play_song(0x02, 0); if (!brightness) fade_in(0x08); first = FALSE; }
        else if (song_cur != 0x02) sound_play_song(0x02, 0);
        u8 choice = 0xff;
        bool leaving = FALSE;
        pal_fades_clear();
        u16 pf = title_f();
        bool redraw = FALSE;
        while (TRUE) {
            u16 pr = menu_pressed(), f = title_f();
            if (pr && !leaving) {
                if (!menu) {
                    if (pr & ~(BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT)) { sfx_menu(SFX_CONFIRM); choice = 0; leaving = TRUE; fade_out(0x08); sound_fade_out(0x08); }
                }
                else if (pf >= F_FADE) { redraw = TRUE; break; }
                else if (f >= F_HELD + 256) {
                    f = pf = f - ((f - F_HELD) & ~0xffu);
                    title_attract_start(f, FALSE);
                }
            }
            if (pf < F_COPY_IN && f >= F_COPY_IN) { title_copy(menu); pal_fade(pal_cur + TITLE_COPY0, title_pal + TITLE_COPY0, TITLE_COPYN, 4); }
            if (pf < F_FADE && f >= F_FADE) {
                pal_fade(pal_cur + 1, NULL, TITLE_COPY0 - 1, 8);
                pal_fade(pal_cur + TITLE_COPY0, NULL, TITLE_COPYN, 4);
                pal_fade(pal_cur + 33, NULL, 15, 8);
                pal_fade(pal_cur + 16 + HAND_SHADOW, NULL, 4, 8);
            }
            if (f >= F_ATTRACT_END && !leaving && !fade_state) { choice = 0xfe; leaving = TRUE; fade_out(0x08); sound_fade_out(0x08); }
            pf = f;
            if (!leaving && !fade_state && f < F_FADE) {
                if (menu && (pr & BUTTON_UP)) { sel = sel ? sel - 1 : n - 1; sfx_menu(SFX_CURSOR); }
                if (menu && (pr & BUTTON_DOWN)) { sel = sel + 1 < n ? sel + 1 : 0; sfx_menu(SFX_CURSOR); }
                if (menu && (pr & (BUTTON_C | BUTTON_START))) {
                    sfx_menu(SFX_CONFIRM);
                    choice = ids[sel];
                    if (choice <= 1) { leaving = TRUE; fade_out(0x08); sound_fade_out(0x08); }
                }
            }
            if (!title_scanning()) pal_fades();
            bolt_n = title_attract(1);
            hand_at(10, title_scanning() || !menu ? 0 : 21 + sel);
            if (leaving && !brightness) break;
            if (choice >= 2 && choice != 0xff) break;
            if (!title_scanning()) fire_wave_at(f);
            menu_frame();
        }
        att_from = F_HELD;
        if (redraw) { fire_wave_off(); bolt_n = 0; continue; }
        fire_wave_off();
        bolt_n = 0;
        if (choice == 2) music_player();
        else if (choice == 3) controls_screen();
        else if (choice == 0xfe) { title_choice = choice; break; }
        else { title_choice = choice; break; }
    }
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    VDP_setTextPlane(BG_B);
    VDP_setTextPalette(PAL0);
    dlg_init();
    memset(pal_cur, 0, sizeof(pal_cur));
    pal_reload();
    if (DBG) dbg_scene = 0;
    return title_choice;
}

COLD_OS static void game_begin(bool load)
{
    {
        extern u8 rng_ptr1, rng_ptr2, rng_add1, rng_add2, rng_f;
        sram_on(FALSE);
        u8 seed = SRAM_readByte(0) + 13;
        SRAM_writeByte(0, seed);
        sram_off();
        rng_f = rng_ptr1 = rng_ptr2 = rng_add1 = rng_add2 = seed;
    }
    memset(game_time, 0, sizeof(game_time));
    if (load) {
        s8 k = menu_load();
        if (k >= 0) {
            event_init();
            if (load_game(k)) return;
        }
        dlg_init();
        memset(pal_cur, 0, sizeof(pal_cur));
        pal_reload();
    }
    switch_set(0x2fe, TRUE);
}

COLD_OS void cutscene(u8 which)
{
    if (which == 0xaa) {
        extern bool march_run(void);
        if (DBG) dbg_scene = 3;
        bool pressed = march_run();
        if (DBG) dbg_scene = 0;
        if (pressed && !switch_on(0x2fe)) game_begin(save_exists());
        return;
    }
    if (which != 0xa9) return;
    for (u16 i = 0; i < 16; i++) obj[i].flags = char_flags[i] = 0;
    if (title_screen() == 0xfe) {
        switch_set(0x2fe, FALSE);
        return;
    }
    game_begin(title_choice == 1);
}

static void wait_fade(void) { while (fade_state) { sfx_update(); screen_update(); SYS_doVBlankProcess(); } }
COLD_OS void demo_end_card(void)
{
    sound_fade_out(60);
    fade_out(4);
    wait_fade();
    cur = NULL;
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    VDP_resetSprites();
    VDP_updateSprites(1, DMA);
    VDP_setHorizontalScroll(BG_A, 0); VDP_setVerticalScroll(BG_A, 0);
    VDP_setHorizontalScroll(BG_B, 0); VDP_setVerticalScroll(BG_B, 0);
    pal_cur[0] = 0;
    pal_reload();
    dlg_open_ascii("End of the demo.\nThanks for playing.", 0x8000);
    fade_in(0x10);
    for (u16 f = 0; f < 300 || fade_state; f++) {
        if (dlg_state != DLG_WAIT_CLOSE) dlg_update(0);
        game_frame++;
        sfx_update();
        screen_update();
        SYS_doVBlankProcess();
    }
    fade_out(4);
    wait_fade();
    SYS_hardReset();
}

COLD_OS static void new_game(void)
{
    obj_init_all();
    event_init();
    memset(event_bits, 0, 0x700 / 8);
    extern const u8 init_npc_switches[0x80];
    memcpy(event_bits + 0x60, init_npc_switches, 0x80);
    gil = 0;
    memset(game_time, 0, sizeof(game_time));
    steps_taken = 0;
    { extern void save_new_game(void); save_new_game(); }
    for (u16 c = 0; c < NUM_CHARS; c++) chars[c].esper = 0xff;
    { extern u8 party_zs[8]; memset(party_zs, 1, 8); }
    { extern u8 rng_ptr1, rng_ptr2, rng_add1, rng_add2, rng_f; rng_f = rng_ptr1 = rng_ptr2 = rng_add1 = rng_add2 = 13; }
    event_start(0x5e33);
    obj[0].move_saved = MOVE_USER;
    next_map = 0x14; next_x = 38; next_y = 61;
}

static void dbg_mute_frame(void)
{
    extern volatile u8 dbg_mute;
    static u8 was, song;
    if (DBGV(dbg_mute) & 1) {
        if (was && song == song_cur) return;
        XGM2_setFMVolume(0);
        XGM2_setPSGVolume(0);
        music_pcm_mute(TRUE);
        sfx_choco(FALSE);
        was = TRUE; song = song_cur;
    } else if (was) {
        u16 v = divu(mulu_hw(song_vol, 100) + 127, 255);
        XGM2_setFMVolume(v);
        XGM2_setPSGVolume(v);
        music_pcm_mute(FALSE);
        was = FALSE;
    }
}

void (*vint_hook)(void);
void game_time_vint(void)
{
    if (vint_hook) vint_hook();
    hud_vint();
    u8 *t = game_time;
    if (t[3] == 60) {
        t[3] = 0;
        if (t[2] != 59) t[2]++;
        else {
            t[2] = 0;
            if (t[1] != 59) t[1]++;
            else {
                t[1] = 0;
                if (t[0] != 99) t[0]++;
            }
        }
    }
    if (t[0] == 99 && t[1] == 59) t[2] = 0;
    t[3]++;
    dbg_mute_frame();
    sfx_vint();
}

volatile u16 mem_free __attribute__((used));
u8 *arena;

void load_tiles_lz(const u8 *const *blocks, u16 index)
{
    for (; *blocks; blocks++) {
        u16 n = aplib_fast(*blocks, arena) / 32;
        VDP_loadTileData((const u32 *)arena, index, n, DMA);
        index += n;
    }
}

int main(bool hard)
{
    if (!hard) SYS_hardReset();
    DMA_setBufferSize(DMA_BUFFER_SIZE_MIN);
    gstate_check();
    { extern void sram_validate(void); sram_validate(); }
#if DBG
    { extern void dbg_compat_test(void); dbg_compat_test(); }
    { extern const volatile u8 dbg_compat_show[8]; extern void dbg_compat_screen(void);
      if (dbg_compat_show[0] == 1) dbg_compat_screen(); }
#endif
    field_init();
    mdplus_init();
    arena = MEM_alloc(ARENA_SIZE);
    if (!arena) SYS_die("arena: heap too small");
    memset(arena, 0, ARENA_SIZE);
    journal_recover();
    mem_free = MEM_getFree();
    PAL_setColors(0, palette_black, 64, CPU);
    dlg_init();
    new_game();
    SYS_setVIntCallback(game_time_vint);
    while (TRUE) {
        for (u16 k = 0; k < 2 && map_load_pending && !(fade_state & 0x80); k++) field_load_map();
        u16 p = JOY_readJoypad(JOY_1);
        pad_pressed = p & ~pad;
        pad = p;
        { extern u16 pad_latched; pad_latched |= pad_pressed; }
        update_shake();
        check_timer();
        check_event_triggers();
        dec_timers();
        event_exec();
        if (restore_pending) restart_game();
        if (cur && !(map_load_pending && !fade_state)) {
            check_entrances();
            { extern void check_random_battle(void); check_random_battle(); }
            if (pad_pressed & (BUTTON_X | BUTTON_START)) { extern void field_switch_party(void); field_switch_party(); }
            if (menu_check()) menu_run();
            if (battle_pending) run_battle();
            dlg_update(pad_pressed);
            update_title();
            if (sort_pending) obj_sort();
            obj_update_actions();
            obj_move_all();
            field_update_scroll();
            obj_draw_all();
            update_collision_scroll();
            field_update_anims();
            field_update_mosaic();
        }
        game_frame++;
        { extern volatile u8 xgm_probe, xgm_drift; if (xgm_probe && !(game_frame & 15)) xgm_drift = xgm_probe == 2 ? (u8)(XGM2_getDebugPCMRate() / 60) : (u8)(vtimer - XGM2_getElapsed()); }
        sfx_update();
        screen_update();
        if (cur) field_present();
        dbg_frame();
        SYS_doVBlankProcess();
        if (cur) { extern void field_anim_copy(void); field_anim_copy(); }
    }
    return 0;
}

volatile u8 xgm_probe __attribute__((used)), xgm_drift __attribute__((used));
