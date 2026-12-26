#pragma once
#include <genesis.h>
#include "game_area.h"

#define MODE_STATE_SIZE (2 * MAX_MAP_CELLS + MAX_MAP_CELLS / 4)

typedef union {
    struct {
        u8 lo1[MAX_MAP_CELLS], lo2[MAX_MAP_CELLS];
        u8 hi1[MAX_MAP_CELLS / 8], hi2[MAX_MAP_CELLS / 8];
        u8 objmap[MAX_MAP_CELLS];
    } f;
    struct {
        u8 state[MODE_STATE_SIZE];
        u8 gfx[MAX_MAP_CELLS];
    } b;
    struct {
        u8 state[MODE_STATE_SIZE];
        u8 scratch[MAX_MAP_CELLS];
    } m;
} ModeRAM;

extern ModeRAM mode_ram;

#define map_lo1 (mode_ram.f.lo1)
#define map_lo2 (mode_ram.f.lo2)
#define map_hi1 (mode_ram.f.hi1)
#define map_hi2 (mode_ram.f.hi2)
#define objmap  (mode_ram.f.objmap)

#define BATTLE_STATE(type) ({ _Static_assert(sizeof(type) <= MODE_STATE_SIZE, #type " too big"); \
                              (type *)mode_ram.b.state; })

#define SPR_LISTS 1280
#define ARENA_SIZE 8192
extern u8 *arena;
void load_tiles_lz(const u8 *const *blocks, u16 index);
void tiles_col_dma(u16 tile, u16 n);
void tilelz_unpack(const u8 *src, u8 *dst, const u8 *dict);
u32 aplib_fast(const u8 *src, u8 *dst);
