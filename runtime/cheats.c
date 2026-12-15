/* Optional cheats: poke known RAM locations after every frame.
 * g->super_game selects the layout: 0/1 Sonic Advance (same addresses as the USA ROM codes), 2 Sonic Advance 2,
 * 3 Sonic Advance 3 and the SP hack, <0 unsupported ROM revision (cheats do nothing, never guessing addresses).
 * Addresses for SA2/SA3/SP were located from the decompilation globals and confirmed in the supplied ROMs
 * (see docs/SUPER_PORT_SA2_SA3_SP.md). */
#include "gba.h"

/* SA2: gLoadedSaveGame is a pointer (two live save copies are kept in EWRAM); SaveGame.chaosEmeralds[5] is at +0x0C, one byte per character. */
static uint8_t *sa2_save(GBA *g, unsigned slot) {
    uint32_t p; memcpy(&p, g->iwram + 0x5B60 + slot * 4, 4);
    if (p < 0x02000000u || p >= 0x02040000u - 0x380u) return NULL;
    uint8_t *s = g->ewram + (p - 0x02000000u);
    if (s[0x13] == 0 || s[0x13] > 0x1F) return NULL;      /* unlockedCharacters must look sane */
    return s;
}

void cheats_apply(GBA *g, int rings, int lives, int emeralds) {
    if (g->super_game < 0) return;
    if (g->super_game == 2) {
        if (rings) { uint16_t v = 88; memcpy(g->iwram + 0x53F0, &v, 2); }
        if (lives && g->iwram[0x5448] < 10) g->iwram[0x5448] = 10;           /* gNumLives (HUD shows lives-1) */
        if (emeralds) for (unsigned k = 0; k < 2; k++) { uint8_t *s = sa2_save(g, k); if (s) for (int c = 0; c < 5; c++) s[0x0C + c] |= 0x7F; }
        return;
    }
    if (g->super_game == 3) {
        if (rings) { uint16_t v = 88; memcpy(g->iwram + 0x094C, &v, 2); }     /* gStageData.rings */
        if (lives && g->iwram[0x0954] < 10) g->iwram[0x0954] = 10;            /* gStageData.lives */
        if (emeralds) g->iwram[0x0562] |= 0x7F;                               /* gLoadedSaveGame (0x03000530) + 0x32 collectedEmeralds */
        return;
    }
    if (rings) { uint16_t v = 88; memcpy(g->iwram + 0x4FEC, &v, 2); }
    if (lives && g->iwram[0x5024] < 10) g->iwram[0x5024] = 10;
    /* gLoadedSaveGame is linked at IWRAM 0x03005160; chaosEmeralds is +0x1D. */
    if (emeralds) g->iwram[0x517D] = 0x7F;
}

/* Natural Super Sonic unlock: all seven Chaos Emeralds are in the loaded save (SA2: for the character being played). */
int super_sonic_emeralds_complete(GBA *g) {
    if (!g || g->super_game < 0) return 0;
    if (g->super_game == 2) {
        uint8_t *s = sa2_save(g, 0);                                           /* any character with all 7 unlocks Super for all */
        if (!s) return 0;
        for (unsigned c = 0; c < 5; c++) if ((s[0x0C + c] & 0x7F) == 0x7F) return 1;
        return 0;
    }
    if (g->super_game == 3) return (g->iwram[0x0562] & 0x7F) == 0x7F;
    return (g->iwram[0x517D] & 0x7F) == 0x7F;
}
