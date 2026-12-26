#ifndef VEHICLE_H
#define VEHICLE_H
#include <genesis.h>

enum { V_NONE, V_BATTLE, V_MAP, V_END };

typedef struct {
    s32 x, y;
    s32 h;
    s16 rate, altr;
    u16 speed, alt;
    u32 dist;
    u8 flags;
    u16 md;
} VState;

typedef struct {
    u32 pc;
    u8 busy, op;
    u8 n, t;
} VScript;

u8 veh_update(VScript *c, VState *s, bool live);
void veh_move(VState *s, s16 ex);
s16 veh_bank(const VState *s);
extern u8 veh_esper;
extern u8 veh_fade;
extern u8 veh_hide;
extern u8 veh_smoke;
void air_crash(void);
extern u8 world_mm_hide;
extern u8 airship_xy[2];

#define GROUND_Y0 78
typedef struct {
    const u8 *ap;
    const u32 *scale;
    const u16 *depth;
    u16 bands, rows, nc, map_at;
    u16 attr;
} GroundDef;
#define GROUND_AT(a)    ((u8 *)&mode_ram + (a))
#define GROUND_XS       0x3000
#define GROUND_LINES    (GROUND_XS + 16 * 256)
#define GROUND_VS       (GROUND_LINES + 256 * 12)
#define ground_vs(s)    ((u16 *)GROUND_AT(GROUND_VS + ((s) & 15) * (147 * 2)))
void ground_make(const GroundDef *g);
void ground_hint_on(const u16 *v);
void ground_hint_off(void);
void vector_approach(void);
#endif
