#pragma once
#include <genesis.h>
#include "game.h"

#define DV_SIZE     0x07
#define DV_DEC      0x08
#define DV_TILE     0x10
#define DV_SIGN     0x40
#define DV_PLAYER   0x20
#define DV_PTR      0x80

typedef struct {
    const void *addr;
    u16 off;
    u8 fmt;
    char name[8];
} DbgVar;

typedef struct {
    const char *title;
    const DbgVar *v;
} DbgPage;

#define DV(nm, var, f)          { (const void *)&(var), 0, sizeof(var) | (f), nm }
#define DVP(nm, ptr, off, sz, f) { (const void *)&(ptr), (off), (sz) | DV_PTR | (f), nm }
#define DV_END                  { NULL, 0, 0, "" }

extern const DbgVar dbg_btl_party[], dbg_btl_mon[], dbg_btl_flow[];
extern volatile u8 dbg_no_battles;
extern volatile u8 dbg_ctl;
#define DBG_LOG_N 32
void dbg_frame(void);

bool dbg_arena_begin(void);
void dbg_arena_end(void);
void sram_dbg_put(u16 off, const void *p, u16 n);
void sram_dbg_get(u16 off, void *p, u16 n);
