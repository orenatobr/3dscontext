#include "probe.h"

#define KEY_BIT_R (1u << 8)
#define KEY_BIT_L (1u << 9)
#define KEY_BIT_Y (1u << 11)
#define MEMSTATE_STATIC_ 3
#define MEMSTATE_PRIVATE_ 5
#define MEMPERM_RW 3

bool probe_is_home(uint64_t tid)
{
    static const uint64_t HOME[] = {0x0004003000008202ULL, 0x0004003000008F02ULL, 0x0004003000009802ULL,
                                    0x000400300000A102ULL, 0x000400300000A902ULL, 0x000400300000B102ULL}; /* JPN USA EUR CHN KOR TWN */
    for (unsigned i = 0; i < sizeof HOME / sizeof *HOME; i++)
        if (HOME[i] == tid) return true;
    return false;
}

bool probe_region_wanted(uint32_t state, uint32_t perm)
{
    return (perm & 7) == MEMPERM_RW && (state == MEMSTATE_STATIC_ || state == MEMSTATE_PRIVATE_);
}

bool probe_chord(uint32_t prev_held, uint32_t held)
{
    const uint32_t chord = KEY_BIT_L | KEY_BIT_R | KEY_BIT_Y;
    return held == chord && prev_held != chord;
}
