#include "genesis.h"

__attribute__((externally_visible))
const ROMHeader rom_header = {
#if 0
    "SEGA SSF        ",
#elif (MODULE_MEGAWIFI != 0)
    "SEGA MEGAWIFI   ",
#else
    "SEGA MEGA DRIVE ",
#endif
    "                ",
    "FINAL FANTASY VI                                ",
    "FINAL FANTASY VI                                ",
#ifdef DEMO
    "GM 00000000-00",
#else
    "GM T-12056 -00",
#endif
    0x000,
    "J6              ",
    0x00000000,
#if (ENABLE_BANK_SWITCH != 0)
    0x003FFFFF,
#else
    0x000FFFFF,
#endif
    0xE0FF0000,
    0xE0FFFFFF,
    "RA",
    0xF820,
    0x00200000,
    0x0020FFFF,
    "            ",
    "UNOFFICIAL FAN PORT                    ",
    "JUE             "
};
