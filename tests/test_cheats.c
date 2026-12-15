#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "gba.h"
void cheats_apply(GBA *g, int rings, int lives, int emeralds);
int main(void) {
    GBA g; memset(&g, 0, sizeof(g));
    uint16_t rings = 999; memcpy(g.iwram + 0x4FEC, &rings, 2);
    cheats_apply(&g, 1, 0, 0);
    memcpy(&rings, g.iwram + 0x4FEC, 2); assert(rings == 88);
    rings = 1; memcpy(g.iwram + 0x4FEC, &rings, 2);
    cheats_apply(&g, 1, 0, 0);
    memcpy(&rings, g.iwram + 0x4FEC, 2); assert(rings == 88);
    g.iwram[0x517C] = 0x12; g.iwram[0x517D] = 0;
    cheats_apply(&g, 0, 0, 1);
    assert(g.iwram[0x517C] == 0x12); assert(g.iwram[0x517D] == 0x7F);
    cheats_apply(&g, 0, 0, 0);
    assert(g.iwram[0x517D] == 0x7F);
    puts("cheat tests passed: fixed 88 rings and seven emerald bits at SaveGame+0x1D");
    return 0;
}
