#ifndef SOL_SHEET_PACK_REF_H
#define SOL_SHEET_PACK_REF_H

void sheet3_compose(unsigned char lut[64], const unsigned char ff6_lut[256],
                    const unsigned char local_ff6[8]);
void sheet3_compose_map(unsigned char lut[64], const unsigned char ff6_map[16],
                        const unsigned char local_ff6[8]);
void sheet3_unpack(const unsigned char lut[64], const unsigned char *src,
                   unsigned char *dst, unsigned short tiles);
#endif
