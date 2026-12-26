#include "sheet_pack_ref.h"

extern void sheet3_compose_fast(unsigned char lut[64], const unsigned char ff6_lut[256], const unsigned char local_ff6[8]);
void sheet3_compose(unsigned char lut[64], const unsigned char ff6_lut[256],
                    const unsigned char local_ff6[8])
{
    sheet3_compose_fast(lut, ff6_lut, local_ff6);
}

void sheet3_compose_map(unsigned char lut[64], const unsigned char ff6_map[16],
                        const unsigned char local_ff6[8])
{
    unsigned char local[8];
    for (unsigned short i = 0; i < 8; ++i) local[i] = ff6_map[local_ff6[i]];
    for (unsigned short a = 0; a < 8; ++a) {
        unsigned char hi = local[a] << 4;
        for (unsigned short b = 0; b < 8; ++b) *lut++ = hi | local[b];
    }
}

extern void sheet3_unpack_fast(const unsigned char lut[64], const unsigned char *src, unsigned char *dst,
                               unsigned long tiles);
void sheet3_unpack(const unsigned char lut[64], const unsigned char *src, unsigned char *dst, unsigned short tiles)
{
    sheet3_unpack_fast(lut, src, dst, tiles);
}
