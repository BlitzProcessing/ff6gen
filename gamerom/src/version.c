#include "game.h"

#define VERSION "v0.23.0"
#define DEMO_VERSION "v0.24.0"

#ifdef DEMO
const char *version_text(void) { return "FF6GEN demo V0.24"; }
#else
const char *version_text(void)
{
    static char s[] = VERSION " MMDDYY";
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char *d = __DATE__;
    u16 m = 0;
    while (m < 12 && !(months[m * 3] == d[0] && months[m * 3 + 1] == d[1] && months[m * 3 + 2] == d[2])) m++;
    m++;
    char *p = s + sizeof(VERSION);
    p[0] = '0' + m / 10; p[1] = '0' + m % 10;
    p[2] = d[4] == ' ' ? '0' : d[4]; p[3] = d[5];
    p[4] = d[9]; p[5] = d[10];
    return s;
}
#endif

#ifdef DEMO
#define THIS_VERSION DEMO_VERSION
#else
#define THIS_VERSION VERSION
#endif

void version_bytes(u8 *out)
{
    const char *v = THIS_VERSION + 1;
    for (u16 k = 0; k < 3; k++) {
        u8 n = 0;
        while (*v >= '0' && *v <= '9') n = n * 10 + (*v++ - '0');
        out[k] = n;
        if (*v == '.') v++;
    }
}
