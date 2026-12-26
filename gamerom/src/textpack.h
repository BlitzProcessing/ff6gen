#pragma once
#include <genesis.h>

#define TEXT_PACK_DEPTH 8
typedef struct {
    const u8 *p;
    u16 stack[TEXT_PACK_DEPTH];
    u8 n, args, field;
} TextPack;
_Static_assert(__builtin_offsetof(TextPack, stack) == 4 && __builtin_offsetof(TextPack, n) == 20 &&
               __builtin_offsetof(TextPack, args) == 21 && __builtin_offsetof(TextPack, field) == 22, "textpack_fast.s");
static inline void text_pack_init(TextPack *r, const u8 *p, bool field)
{
    r->p = p; r->n = r->args = 0; r->field = field;
}
u8 text_pack_next(TextPack *r);
u16 txt_draw_packed(u16 x, u16 y, const u8 *s, u16 n);
