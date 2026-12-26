#pragma once
#include <genesis.h>

typedef struct { u8 id, track; u16 loop_sec; u16 sectors; u16 flags; u32 lba; } MdpSong;
#define MDP_LOOP 1
extern const MdpSong mdplus_songs[];
extern const u16 mdplus_marks[];

extern bool mdplus_on;
extern bool mdplus_sd;
#define CFG_CD_OFF 0x20
extern bool mdplus_enabled;

void mdplus_init(void);
bool mdplus_has(u8 song);
void mdplus_play(u8 song, u8 vol);
void mdplus_stop(void);
void mdplus_volume(u8 vol);
void mdplus_fade(u8 vol, u16 frames);
void mdplus_fade_out(u16 frames);
bool mdplus_playing(void);
bool mdplus_active(void);
void mdplus_frame(void);
void mdplus_hold(void);
bool mdplus_resume(u8 song, u8 vol);
s32 mdplus_mark(u8 song, u8 n);
void sound_set_cd(bool on);
