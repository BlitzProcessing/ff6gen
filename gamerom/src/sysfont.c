#include <genesis.h>
#include "ui_gfx.h"

extern const u8 sys_font_map[96];

void sys_font_load(u8 paper)
{
    u32 t[8];
    for (u16 c = 0; c < 96; c++) {
        const u8 *g = sys_font_map[c] != 0xff ? &ui_small_font[sys_font_map[c] * 16] : NULL;
        for (u16 r = 0; r < 8; r++) {
            u8 ink = g ? g[r * 2] & g[r * 2 + 1] : 0;
            u32 v = 0;
            for (u16 x = 0; x < 8; x++) v = (v << 4) | ((ink >> (7 - x)) & 1 ? 15 : paper);
            t[r] = v;
        }
        VDP_loadTileData(t, TILE_FONT_INDEX + c, 1, CPU);
    }
}

u16 VDP_loadFont(const TileSet *font, TransferMethod tm)
{
    (void)font; (void)tm;
    sys_font_load(0);
    return TRUE;
}
