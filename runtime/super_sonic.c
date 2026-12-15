#include "gba.h"

/*
 * SA1-only Super Sonic state/timer layer. The player layout and item-effect
 * bits are based on the SA1 decompilation; all runtime behavior still requires
 * live gameplay verification.
 */
/* SA1 Player-layout scan. Besides the source-documented Player fields, validate
 * the two pointers that tie a candidate to a live player task and its body
 * sprite info. This is still a runtime heuristic, but much stronger than
 * matching arbitrary bytes in EWRAM. */
static int player_range_ok(uint32_t base, unsigned off, unsigned len) {
    if (base >= 0x02000000u && base < 0x02040000u)
        return (base - 0x02000000u) + off + len <= 0x40000u;
    if (base >= 0x03000000u && base < 0x03008000u)
        return (base - 0x03000000u) + off + len <= 0x8000u;
    return 0;
}
static uint8_t *player_bytes(GBA *g, uint32_t base, unsigned off, unsigned len) {
    if (!g || !player_range_ok(base, off, len)) return NULL;
    if (base >= 0x02000000u && base < 0x02040000u)
        return g->ewram + (base - 0x02000000u) + off;
    return g->iwram + (base - 0x03000000u) + off;
}
typedef struct {
    unsigned scanned, id_character, coords_move, effects_ok, task_ok, sprite_ok, final;
} PlayerScanStats;
static int ram_pointer_ok(uint32_t p) {
    return (p >= 0x02000000u && p < 0x02040000u) ||
           (p >= 0x03000000u && p < 0x03008000u);
}

/*
 * Per-game Super Sonic profiles. Each profile records the RAM layout and ROM entry points of one
 * supported ROM revision: the controlled Player, the ring counter, the music manager's pending
 * invincibility-song request byte, and the M4A song start/stop/tempo entries. Profile 1 (Sonic Advance)
 * is the original, live-tested set. Profiles 2-4 were derived from the sa2/sa3 decompilations and then
 * located and confirmed in the supplied ROMs (see docs/SUPER_PORT_SA2_SA3_SP.md). Anything whose ROM
 * signature does not match is rejected, so an unknown revision simply has no Super Sonic.
 */
typedef struct {
    int id; const char *name;
    uint32_t player_base, player_stride, index_addr, gate_addr;   /* IWRAM addresses; stride/index 0 = single Player; gate = word that is a RAM pointer only while a stage runs */
    uint16_t ring_off, len;                                       /* IWRAM offset of the u16 ring count; bytes of Player the mod touches */
    uint16_t o_x, o_y, o_ax, o_ay, o_gs, o_move;                  /* s32 position, s16 speeds, u32 moveState */
    uint16_t o_invuln, o_invinc, o_speed, o_item, o_char, o_cstate;/* 0 = field not used by this game's Super */
    uint16_t o_cb, o_id, o_task, o_body;                          /* layout validation fields, 0xFFFF = unused */
    uint8_t char_mask, cstate_wide, restore_item;
    int8_t char_map[8];                                           /* game character id -> internal palette id (0 Sonic 1 Tails 2 Knuckles 3 Amy 4 Cream) */
    uint32_t mv_air, mv_dead;
    uint16_t music_req, song;
    uint32_t a_start, a_stop, a_tempo;                            /* m4aSongNumStart, m4aSongNumStop, m4aMPlayTempoControl (a_tempo 0 = unused) */
    uint32_t a_soc, a_socont;                                     /* m4aSongNumStartOrChange / m4aSongNumStartOrContinue (also gated) */
    uint32_t a_mgr; uint8_t mgr_sig[12];                          /* Task_StageMusicManager entry + prologue */
} SuperProfile;
static const SuperProfile P_SA1 = { 1, "Sonic Advance", 0x03005A20u, 0, 0, 0, 0x4FEC, 0x6C,
    0, 4, 8, 0xA, 0xC, 0x10,  0x1C, 0x1E, 0x20, 0x26, 0x59, 0x40,  0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFF, 0, 0, { 0, 1, 2, 3, -1, -1, -1, -1 }, 0x02, 0x80, 0x5042, 28,
    0x08097ADCu, 0x08097BA8u, 0x08098A5Cu, 0x08097B08u, 0x08097B54u,
    0x0803C974u, { 0x70, 0xB5, 0x12, 0x48, 0x00, 0x68, 0x03, 0x68, 0x11, 0x48, 0x01, 0x78 } };
static const SuperProfile P_SA2 = { 2, "Sonic Advance 2", 0x030059E0u, 0, 0, 0, 0x53F0, 0x98,
    8, 0xC, 0x10, 0x12, 0x14, 0x20,  0, 0x2E, 0x30, 0x37, 0x85, 0x64,  0, 0x60, 0x8C, 0x90,
    0xFF, 1, 1, { 0, 4, 1, 2, 3, -1, -1, -1 }, 0x02, 0x80, 0x54AA, 29,
    0x0809532Cu, 0x080953F8u, 0x080962ACu, 0x08095358u, 0x080953A4u,
    0x0800BD10u, { 0x70, 0xB5, 0x10, 0x48, 0x00, 0x68, 0x03, 0x68, 0x0F, 0x48, 0x01, 0x78 } };
static const SuperProfile P_SA3 = { 3, "Sonic Advance 3", 0x030015C0u, 0x150, 0x030008A6u, 0x03000934u, 0x094C, 0x150,
    0x10, 0x14, 0x18, 0x1A, 0x1C, 0x04,  0, 0x4C, 0x5E, 0, 0x2A, 0,  0, 0xFFFF, 0xFFFF, 0xFFFF,
    0x0F, 0, 1, { 0, 4, 1, 2, 3, -1, -1, -1 }, 0x04, 0x100, 0x1CF2, 0x49,
    0x080BA57Cu, 0x080BA648u, 0x080BB4FCu, 0x080BA5A8u, 0x080BA5F4u,
    0x080297BCu, { 0xF0, 0xB5, 0x13, 0x48, 0x00, 0x68, 0x07, 0x68, 0x12, 0x48, 0x01, 0x78 } };
static const SuperProfile P_SP = { 4, "Sonic Advance 3 SP", 0x030015C0u, 0x150, 0x030008A6u, 0x03000934u, 0x094C, 0x150,
    0x10, 0x14, 0x18, 0x1A, 0x1C, 0x04,  0, 0x4C, 0x5E, 0, 0x2A, 0,  0, 0xFFFF, 0xFFFF, 0xFFFF,
    0x0F, 0, 1, { 0, 4, 1, 2, 3, -1, -1, -1 }, 0x04, 0x100, 0x1CF2, 0x49,
    0x080BA1F4u, 0x080BA2C0u, 0x080BB174u, 0x080BA220u, 0x080BA26Cu,
    0x080297ECu, { 0xF0, 0xB5, 0x13, 0x48, 0x00, 0x68, 0x07, 0x68, 0x12, 0x48, 0x01, 0x78 } };

static int rom_entry_matches(const GBA *g, uint32_t address, const uint8_t *signature, size_t size);
static const SuperProfile *profile_uncached(const GBA *g) {
    static const uint8_t m4a_entry[] = { 0x00, 0xB5, 0x00, 0x04, 0x09, 0x4A, 0x0A, 0x49 };
    static const uint8_t m4a_start[] = { 0x00, 0xB5, 0x00, 0x04, 0x07, 0x4A, 0x08, 0x49 };
    const SuperProfile *p;
    if (!g) return NULL;
    if (g->super_game < 0) return NULL;                         /* revision not supported */
    if (g->super_game <= 1) return &P_SA1;                      /* tests and Sonic Advance: unchanged behaviour */
    if (!g->rom || g->rom_size < 0xB4) return NULL;
    const char *code = (const char *)g->rom + 0xAC;
    if (g->super_game == 2 && !memcmp(code, "A2N", 3)) p = &P_SA2;
    else if (g->super_game == 3 && !memcmp(code, "B3S", 3)) p = code[3] == 'P' ? &P_SA3 : &P_SP;
    else return NULL;
    /* Fail closed unless this really is the revision the addresses were taken from. */
    if (!rom_entry_matches(g, p->a_start, m4a_start, sizeof m4a_start) || !rom_entry_matches(g, p->a_stop, m4a_entry, sizeof m4a_entry)) return NULL;
    if (!rom_entry_matches(g, p->a_soc, m4a_entry, sizeof m4a_entry) || !rom_entry_matches(g, p->a_socont, m4a_entry, sizeof m4a_entry)) return NULL;
    return p;
}
/* profile() verifies several ROM signatures, and the audio/render intercepts call it for every emulated instruction while Super is on
 * (that alone cost ~20% of the frame time, enough to starve the audio buffer). SA2/SA3/SP results are cached per game, ROM and frame. */
static const SuperProfile *profile(const GBA *g) {
    static const GBA *cg; static const uint8_t *crom; static int cgame = -99; static uint64_t cframe; static const SuperProfile *cres;
    if (!g) return NULL;
    if (g->super_game <= 1) return profile_uncached(g);
    if (g == cg && g->rom == crom && g->super_game == cgame && (uint64_t)g->frame_count == cframe) return cres;
    cres = profile_uncached(g); cg = g; crom = g->rom; cgame = g->super_game; cframe = (uint64_t)g->frame_count;
    return cres;
}
int super_sonic_supported(const GBA *g) { return profile(g) != NULL; }
static int player_character(const SuperProfile *P, const uint8_t *pp) {
    unsigned raw = pp[P->o_char] & P->char_mask;
    return raw < 8 ? P->char_map[raw] : -1;
}
/* SA2/SA3/SP: the controlled Player lives at a fixed IWRAM address (SA3: gPlayers[gStageData.playerIndex]). Validate its layout
 * and that a stage is actually running, so menus/cutscenes holding stale data never look like a player. */
static uint32_t fixed_player(GBA *g, const SuperProfile *P) {
    uint32_t idx = 0;
    if (P->gate_addr) {
        uint32_t w; memcpy(&w, g->iwram + (P->gate_addr & 0x7FFFu), 4);
        if (!ram_pointer_ok(w)) return 0;
    }
    /* SA3/SP partner system: Super belongs to the lead character (slot 0) only, never the partner, so the
       controlled-player index is validated but not used to pick the Player. */
    if (P->index_addr) { if (g->iwram[P->index_addr & 0x7FFFu] > 1) return 0; idx = 0; }
    uint32_t base = P->player_base + idx * P->player_stride;
    uint8_t *p = player_bytes(g, base, 0, P->len);
    if (!p) return 0;
    int32_t x, y; memcpy(&x, p + P->o_x, 4); memcpy(&y, p + P->o_y, 4);
    if (x < -0x100000 || x > 0x7000000 || y < -0x100000 || y > 0x7000000) return 0;
    if (P->o_cb != 0xFFFF) { uint32_t cb; memcpy(&cb, p + P->o_cb, 4); if (cb < 0x08000000u || cb >= 0x0A000000u) return 0; }
    if (P->o_id != 0xFFFF && (int8_t)p[P->o_id] != 0) return 0;
    if (P->o_task != 0xFFFF) { uint32_t t; memcpy(&t, p + P->o_task, 4); if (!ram_pointer_ok(t)) return 0; }
    if (P->o_body != 0xFFFF) { uint32_t t; memcpy(&t, p + P->o_body, 4); if (!ram_pointer_ok(t)) return 0; }
    if (player_character(P, p) < 0) return 0;
    return base;
}
static PlayerScanStats s_player_scan_stats;
static uint32_t s_player_candidate_offsets[16];
static unsigned s_player_candidate_count;

static void scan_player_region(GBA *g, uint32_t region_base, uint8_t *ram, unsigned size,
                               PlayerScanStats *st, unsigned *found, uint32_t *result) {
    for (uint32_t off = 0; off + 0x6C <= size; off += 4) {
        st->scanned++;
        int32_t x, y; uint32_t move, task, body, limbs;
        memcpy(&x, ram + off, 4); memcpy(&y, ram + off + 4, 4);
        memcpy(&move, ram + off + 0x10, 4); memcpy(&task, ram + off + 0x60, 4);
        memcpy(&body, ram + off + 0x64, 4); memcpy(&limbs, ram + off + 0x68, 4);
        int player_id = (int8_t)ram[off + 0x3C];
        int char_state = (int8_t)ram[off + 0x40];
        int character = (int8_t)ram[off + 0x59];
        uint8_t effects = ram[off + 0x26];
        if (player_id != 0 || character < 0 || character > 3 || char_state < 0 || char_state > 100) continue;
        st->id_character++;
        if (x < -0x100000 || x > 0x1000000 || y < -0x100000 || y > 0x1000000 || (move & 0x80000000u)) continue;   /* bits 24-30 are real SA1 states (grind rail 0x01000000, boost, goal, scripted): never reject on them */
        st->coords_move++;
        if (effects & 0x80u) continue;
        st->effects_ok++;
        if (!ram_pointer_ok(task)) continue;
        st->task_ok++;
        if (!ram_pointer_ok(body) || (limbs && !ram_pointer_ok(limbs))) continue;
        st->sprite_ok++;
        uint32_t base = region_base + off;
        if (!player_range_ok(base, 0x6C, 4)) continue;
        st->final++;
        if (s_player_candidate_count < 16) s_player_candidate_offsets[s_player_candidate_count++] = base;
        *result = base;
        (*found)++;
    }
}
/* The SA1 linker script places the global Player at 0x03005A20:
 * gCamera is fixed at 0x030059D0 and player.o(.data), whose first object is
 * gPlayer, begins at 0x03005A20. Prefer this authoritative address over a
 * whole-RAM heuristic scan. Validate it before using it, because the same
 * address can contain stale/zeroed data during boot and menus. */
#define SA1_GPLAYER_ADDRESS 0x03005A20u
static int player_layout_live(GBA *g, uint32_t base) {
    uint8_t *p = player_bytes(g, base, 0, 0x6C);
    if (!p) return 0;
    int player_id = (int8_t)p[0x3C];
    int character = (int8_t)p[0x59];
    int32_t x, y; uint32_t move, task, body, limbs;
    memcpy(&x, p, 4); memcpy(&y, p + 4, 4); memcpy(&move, p + 0x10, 4);
    memcpy(&task, p + 0x60, 4); memcpy(&body, p + 0x64, 4); memcpy(&limbs, p + 0x68, 4);
    if (player_id != 0 || character < 0 || character > 3) return 0;
    if (x < -0x100000 || x > 0x1000000 || y < -0x100000 || y > 0x1000000 || (move & 0x80000000u)) return 0;   /* grind rail sets MOVESTATE_1000000: the player must stay "live" on rails */
    if (!ram_pointer_ok(task) || !ram_pointer_ok(body) || (limbs && !ram_pointer_ok(limbs))) return 0;
    return 1;
}
uint32_t super_sonic_find_player(GBA *g) {
    if (!g) return 0;
    const SuperProfile *P = profile(g);
    if (!P) return 0;
    if (P->id != 1) return fixed_player(g, P);
    PlayerScanStats st = {0};
    s_player_candidate_count = 0;
    memset(s_player_candidate_offsets, 0, sizeof s_player_candidate_offsets);
    /* Prefer the source-derived global. This avoids rejecting the real player
       because unrelated task memory happens to resemble another Player. */
    if (player_layout_live(g, SA1_GPLAYER_ADDRESS)) {
        s_player_scan_stats = st;
        return SA1_GPLAYER_ADDRESS;
    }
    unsigned found = 0; uint32_t result = 0;
    scan_player_region(g, 0x02000000u, g->ewram, sizeof g->ewram, &st, &found, &result);
    scan_player_region(g, 0x03000000u, g->iwram, sizeof g->iwram, &st, &found, &result);
    s_player_scan_stats = st;
    return found == 1 ? result : 0;
}

static uint16_t pram16(GBA *g, unsigned off) {
    uint16_t v = 0; if (off + 1 < sizeof g->pram) memcpy(&v, g->pram + off, 2); return v;
}
static int is_blue(uint16_t c) {
    unsigned r = c & 31, gr = (c >> 5) & 31, b = (c >> 10) & 31;
    return b >= 8 && b > r + 3 && b > gr + 3;
}
static int is_orange_fur(uint16_t c) {
    unsigned r = c & 31, gr = (c >> 5) & 31, b = (c >> 10) & 31;
    /* Include the darker orange fur shades, but leave near-black outlines,
       neutral muzzle colors, and blue/cyan details alone. */
    return r >= 5 && gr >= 2 && r + 1 >= gr && gr > b && r >= b + 3;
}
/* Cream (SA2/SA3/SP): the exact ROM colours of her fur ramp (cream / tan / brown shade). Her orange dress, shoes and outlines are deliberately NOT in this list. */
static int is_cream_fur(uint16_t c) { return c == 0x5F9Fu || c == 0x431Du || c == 0x21F3u; }   /* (31,28,23) (29,24,16) (19,15,8) */
static int is_red_pink(uint16_t c) {
    unsigned r = c & 31, gr = (c >> 5) & 31, b = (c >> 10) & 31;
    /* Character body pinks range from red-pink to magenta. Require enough
       saturation to avoid turning skin, grey/white highlights, or outlines. */
    return r >= 6 && r >= gr + 2 && (r >= b || b >= r - 2) &&
           (r > gr + 2 || b > gr + 3);
}
static int is_eye_green(uint16_t c) { unsigned r = c & 31, gr = (c >> 5) & 31, b = (c >> 10) & 31; return r <= 3 && b <= 3 && gr >= 12 && gr <= 26; }
/* Build 56: the palette slot that holds Sonic's eye green, learned from his main bank (SA2/SA3/SP: slot 5). The main bank can already hold
 * the game's own gold copy on some frames (then its slot no longer reads green), while the game draws other frames from a second copy in
 * another bank (SA2 bank 1, SA3 bank 2) that still has the green eye: that slot is swapped there too. -1 until seen. */
static int eye_slot_learned(GBA *g) {
    static int slot = -1, game = -1;
    if (game != g->super_game) { game = g->super_game; slot = -1; }
    if (slot < 0 && g->super_sonic_palette_bank >= 0)
        for (int k = 1; k < 16; k++) if (is_eye_green(pram16(g, 0x200 + g->super_sonic_palette_bank * 32 + k * 2))) { slot = k; break; }
    return slot;
}
static int character_color_match(int character, uint16_t c) {
    switch (character) {
    case 1: return is_orange_fur(c);              /* Tails: orange fur -> gold */
    case 2: return is_red_pink(c) && ((c >> 5) & 31) <= 10;   /* Knuckles fur only: the yellow/orange shoes have high green and must stay */
    case 3: return is_red_pink(c) && ((c >> 10) & 31) * 3 >= (c & 31);   /* Amy pink only: the dress is pure red (blue ~0) and stays red */
    case 4: return is_cream_fur(c);               /* Cream's fur ramp -> gold (Cheese is left alone) */
    default: return is_blue(c);                   /* Sonic: blue -> gold */
    }
}
static uint16_t rgb555(unsigned r, unsigned g, unsigned b) {
    if (r > 31) r = 31; if (g > 31) g = 31; if (b > 31) b = 31;
    return (uint16_t)(r | (g << 5) | (b << 10));
}
uint16_t super_character_base_color(int character, int frame, uint16_t original) {
    unsigned r = original & 31, gr = (original >> 5) & 31, b = (original >> 10) & 31;
    if (character == 1 && is_orange_fur(original)) {
        /* Tails: bright solar gold, retaining a darker amber ramp for shadows.
           Green stays close to red so bright fur reads yellow rather than orange. */
        unsigned level = r > gr ? r : gr;
        unsigned gold_r = level + (level < 23 ? 6 : 4);
        unsigned gold_g = level > 4 ? level - 4 : 0;   /* orange-gold rather than yellow */
        if (gold_r > 31) gold_r = 31;
        if (gold_g > 27) gold_g = 27;
        return rgb555(gold_r, gold_g, b);   /* reference yellow (29,29,8) / amber (29,25,7) */
    }
    if (character == 2) {
        /* Knuckles: the red fur ramp turns hot pink (reference: crimson-magenta (27,0,9) mid, (31,9,18) highlight).
           Only low-green reds count (see character_color_match) so the yellow shoes, gloves and outlines are untouched. */
        if (!character_color_match(2, original)) return original;
        unsigned ng = gr + r / 5, nb = (r * 5) / 8 + gr; if (ng > 31) ng = 31; if (nb > 31) nb = 31;
        return rgb555(r, ng, nb > b ? nb : b);
    }
    if (character == 3) {
        /* Amy (build 50): her pink fur takes Super Sonic's own gold ramp. Her pinks (same in all three games: shadow (23,4,10),
           mid (29,8,19), highlight (31,19,23)) differ mostly in green, so green picks the gold step: shadow -> dark (25,12,0),
           mid -> (31,23,0), highlight -> bright (31,31,0), with the same shimmer as Sonic. Her red dress and skin are excluded by
           character_color_match; her green eyes turn red in super_sonic_palette_color. SA_AMY_OLD=1: the v48 whitish pink. */
        if (!character_color_match(3, original)) return original;
        if (SA_ENV_FLAG("SA_AMY_OLD")) return rgb555(r + (31 - r) * 2 / 5, gr + (31 - gr) * 2 / 5, b + (31 - b) * 2 / 5);
        unsigned level;
        if (gr <= 4)       level = 12 * (r < 23 ? r : 23) / 23;     /* shadow (and anything darker) */
        else if (gr <= 8)  level = 12 + 7 * (gr - 4) / 4;            /* shadow .. mid */
        else if (gr <= 19) level = 19 + 10 * (gr - 8) / 11;          /* mid .. highlight */
        else               level = 29 + (gr - 19 > 2 ? 2 : gr - 19); /* paler pinks: pale-yellow highlight */
        return super_character_base_color(0, frame, rgb555(0, 0, level));   /* Sonic's ramp, fed the matching blue level */
    }
    if (character == 4) {
        if (is_cream_fur(original)) {          /* fur ramp keeps its three shading steps, hue moved to gold */
            unsigned nr = r + 2 + (31 - r) / 5, ng = gr + 1;   /* brighter gold, three shading steps kept */
            return rgb555(nr, ng, (b * 2) / 5);
        }
        return original;
    }
    if (character == 0 && is_blue(original)) {
        /* Sonic: three-point ramp taken from the ROM's own Super Sonic run palette (SA1 anim 399): dark (25,12,0), mid (31,23,0),
           bright (31,31,0), then a pale-yellow highlight. Level = the strongest channel of the blue it replaces. */
        unsigned level = b; if (r > level) level = r; if (gr > level) level = gr;
        unsigned nr, ng, nb = 0;
        if (level <= 12)      { nr = 25 * level / 12; ng = level; }
        else if (level <= 19) { nr = 25 + 6 * (level - 12) / 7; ng = 12 + 11 * (level - 12) / 7; }
        else if (level <= 29) { nr = 31; ng = 23 + 8 * (level - 19) / 10; }
        else                  { nr = 31; ng = 31; nb = (level - 29) * 8; }
        if (((frame / 8) & 1) && ng < 31 && level > 12) ng++;
        return rgb555(nr, ng, nb > 16 ? 16 : nb);
    }
    return original;
}

/* Build 58: Tails, Knuckles, Amy and Cream's Super colours PULSE once a second, like Super Sonic and every other 2D Sonic game's
 * Super forms (they were one fixed colour). The clock is g->super_sonic_frames, 0..59, which already restarts each second (it is also the
 * one-ring-a-second drain), so the pulse is in step with the drain and stands still while the game is paused. The recoloured fur
 * (super_character_base_color: the same colours as before) is moved between a MID tone and a BRIGHT tone along a cosine:
 *   mid    = colour x 0.78
 *   bright = colour x 1.2, then mixed towards white by 40% x its own brightness (so outlines and deep shadows barely move)
 * and the pulse is 0 (mid) at frame 0, 1 (bright) at frame 30. Sonic's colours are untouched (his own ramp and shimmer).
 * Integer maths and a small direct-mapped cache: the PPU asks per palette lookup (v44 lesson). SA_PULSE_OLD=1: the static v57 colours. */
#define SUPER_PULSE_FRAMES 60
static unsigned pulse256(int frame) {          /* 0..256, cosine, 0 at frame 0 and 256 at frame 30: round((0.5 - 0.5 cos(2 pi f / 60)) x 256) */
    static const uint16_t tab[SUPER_PULSE_FRAMES] = { 0,1,3,6,11,17,24,33,42,53,64,76,88,101,115,128,141,155,168,180,192,203,214,223,232,239,245,250,253,255,256,255,253,250,245,239,232,223,214,203,192,180,168,155,141,128,115,101,88,76,64,53,42,33,24,17,11,6,3,1 };
    int f = frame % SUPER_PULSE_FRAMES; if (f < 0) f += SUPER_PULSE_FRAMES;
    return tab[f];
}
static uint16_t pulse_colour(uint16_t c, unsigned p) {
    unsigned ch[3] = { c & 31u, (c >> 5) & 31u, (c >> 10) & 31u }, out[3];
    unsigned v = ch[0] > ch[1] ? ch[0] : ch[1]; if (ch[2] > v) v = ch[2];
    unsigned white = 102u * v / 31u;                              /* 0.40 x brightness, in 1/256 */
    for (int k = 0; k < 3; k++) {
        unsigned mid = (ch[k] * 200u + 128u) >> 8;                /* x 0.78 */
        unsigned br = (ch[k] * 307u + 128u) >> 8; if (br > 31) br = 31;   /* x 1.2 */
        br = (br * (256u - white) + 31u * white + 128u) >> 8;
        out[k] = (mid * (256u - p) + br * p + 128u) >> 8;
        if (out[k] > 31) out[k] = 31;
    }
    return (uint16_t)(out[0] | (out[1] << 5) | (out[2] << 10));
}
uint16_t super_character_palette_color(int character, int frame, uint16_t original) {
    uint16_t base = super_character_base_color(character, frame, original);
    if (character < 1 || character > 4 || base == original || SA_ENV_FLAG("SA_PULSE_OLD")) return base;
    /* direct-mapped cache of (character, frame, original) -> pulsed colour */
    static uint32_t key[4096]; static uint16_t val[4096];
    int f = frame % SUPER_PULSE_FRAMES; if (f < 0) f += SUPER_PULSE_FRAMES;
    uint32_t k = 1u | ((uint32_t)character << 1) | ((uint32_t)f << 4) | ((uint32_t)original << 10);
    unsigned h = ((k * 2654435761u) >> 20) & 4095u;
    if (key[h] == k) return val[h];
    uint16_t out = pulse_colour(base, pulse256(f));
    key[h] = k; val[h] = out;
    return out;
}

/* The PPU asks this on each OBJ palette lookup. Only colors from the chosen
 * player's palette bank are eligible, and only the current character's body
 * color family is changed. */
static int sa1s_xf_active(void);
uint16_t super_sonic_palette_color(GBA *g, uint32_t index, uint16_t original) {
    if (!g || !g->super_sonic_active || !g->super_sonic_palette_saved || index < 256 || index >= 512)
        return original;
    unsigned obj_index = (unsigned)(index - 256);
    unsigned bank = obj_index >> 4;
    unsigned entry = obj_index & 15;
    /* Sonic's (and Amy's) green eyes turn red in the colour bank that holds the fur (the ROM's Super Sonic palette has red eyes). */
    /* Build 52: also in the character's other recoloured banks (SA2 bank 1, SA3 banks 0/2: a second copy of his palette the game draws
       him with on some frames; their fur turned gold but the eyes stayed green). There only the slot that holds the eye green in the
       main bank changes, so another sprite's greens in a recoloured bank (SP bank 5) stay. SA_EYEBANK_OLD=1: main bank only. */
    if ((g->super_sonic_character == 0 || (g->super_sonic_character == 3 && !SA_ENV_FLAG("SA_AMY_OLD"))) && entry != 0 &&
        (bank == (unsigned)g->super_sonic_palette_bank || (!SA_ENV_FLAG("SA_EYEBANK_OLD") && (g->super_sonic_bank_mask >> bank & 1) &&
            ((g->super_sonic_palette_bank >= 0 && is_eye_green(pram16(g, 0x200 + g->super_sonic_palette_bank * 32 + entry * 2))) ||
             (!SA_ENV_FLAG("SA_EYESLOT_OLD") && (int)entry == eye_slot_learned(g))))) &&
        !(sa1s_xf_active() && g->super_sonic_transform_frames < 23)) {
        if (is_eye_green(original)) return rgb555(31, 6, 4);
    }
    if (sa1s_xf_active() && g->super_sonic_transform_frames < 23) return original;   /* SA1: the cutscene's own blue-to-gold ramp plays uncoloured */
    if (!(g->super_sonic_bank_mask & (1u << bank)) || entry == 0 ||
        !character_color_match(g->super_sonic_character, original)) return original;
    return super_character_palette_color(g->super_sonic_character, g->super_sonic_frames, original);
}


/* ---- Sonic Advance 1: Super Sonic's own ROM sprites for Sonic (this character only) -------------------------------
 * The ROM already holds the Super Sonic art used by the pre-Moon-Zone cutscene: anim 398 (the transformation) and anim 399
 * (the four-frame float). While Super is active the in-memory ROM image is edited so Sonic's own animation slots resolve to it:
 *   - Sonic RUN (anim 5, the four top-speed frames): the game draws it as ONE 64x64 object that the player code rotates with the
 *     slope, so the four float frames are re-packed (pixel for pixel, from the ROM's own tiles) into four 64x64 tile blocks and
 *     the tile/palette words of Sonic's own run script are redirected to them. Dimensions, OAM, hit box and timing stay Sonic's.
 *   - every character-state animation entry -> the transformation, but only during the freeze frames.
 * Anim ids >= 99 belong to the other characters, so none of this reaches them. Everything lives in a verified unused zero run
 * of the ROM image and is undone as soon as Super ends. */
#define SA1S_A 0x08101F7Cu
#define SA1S_D 0x0810E8D8u
#define SA1S_O 0x0811D744u
#define SA1S_T4 0x00121F74u
#define SA1S_TBL 0x004AE010u
#define SA1S_FREE 0x0062D030u
#define SA1S_XF_SCR  (SA1S_FREE + 0x010u)
#define SA1S_XF_OAM  (SA1S_FREE + 0x1D0u)
#define SA1S_RUN_RAW (SA1S_FREE + 0x400u)
#define SA1S_RUN5 0x080DCA04u
static struct {
    int built, ok, run_on, xf_on;
    uint32_t sv_b398, sv_o398, run_tile[4], sv_run[5];
    uint8_t sv_tbl[0x178];
} sa1s;
static int sa1s_xf_active(void) { return sa1s.xf_on; }
static uint32_t sa1s_rd(const GBA *g, uint32_t addr) { uint32_t v; memcpy(&v, g->rom + (addr & 0x01FFFFFFu), 4); return v; }
static void sa1s_wr(GBA *g, uint32_t addr, uint32_t v) { memcpy(g->rom + (addr & 0x01FFFFFFu), &v, 4); }
static uint16_t sa1s_rd16(const GBA *g, uint32_t addr) { uint16_t v; memcpy(&v, g->rom + (addr & 0x01FFFFFFu), 2); return v; }
/* Copy anim `an`'s OAM block to `dst` (ROM offset) with every attr2 palette nibble cleared; returns the copy's address. */
static uint32_t sa1s_copy_oam(GBA *g, int an, int frames, uint32_t dst_off) {
    uint32_t dims = sa1s_rd(g, SA1S_D + 4u * (uint32_t)an), oam = sa1s_rd(g, SA1S_O + 4u * (uint32_t)an);
    unsigned top = 0;
    for (int f = 0; f < frames; f++) {
        unsigned idx = g->rom[(dims & 0x01FFFFFFu) + (unsigned)f * 12 + 1], n = sa1s_rd16(g, dims + (unsigned)f * 12 + 2);
        if (idx + n > top) top = idx + n;
    }
    if (top > 64) top = 64;
    memcpy(g->rom + dst_off, g->rom + (oam & 0x01FFFFFFu), top * 6);
    for (unsigned i = 0; i < top; i++) { uint16_t a2; memcpy(&a2, g->rom + dst_off + i * 6 + 4, 2); a2 &= 0x0FFFu; memcpy(g->rom + dst_off + i * 6 + 4, &a2, 2); }
    return 0x08000000u + dst_off;
}
/* Re-pack float frame `f` (anim 399) into a 64x64 4bpp block of 64 tiles in 1D order at ROM offset dst. */
static int sa1s_pack_frame(GBA *g, int f, uint32_t tilebase, uint32_t dst) {
    static const uint8_t SW[3][4] = { {8,16,32,64}, {16,32,32,64}, {8,8,16,32} }, SH[3][4] = { {8,16,32,64}, {8,8,16,32}, {16,32,32,64} };
    uint8_t cv[64 * 64]; memset(cv, 0, sizeof cv);
    uint32_t dims = sa1s_rd(g, SA1S_D + 4u * 399u) + (uint32_t)f * 12u, oam = sa1s_rd(g, SA1S_O + 4u * 399u);
    unsigned oi = g->rom[(dims & 0x01FFFFFFu) + 1], n = sa1s_rd16(g, dims + 2);
    for (unsigned i = 0; i < n; i++) {
        uint32_t o = oam + (oi + i) * 6;
        uint16_t a0 = sa1s_rd16(g, o), a1 = sa1s_rd16(g, o + 2), a2 = sa1s_rd16(g, o + 4);
        unsigned shape = a0 >> 14, size = a1 >> 14; if (shape > 2) return 0;
        int ow = SW[shape][size], oh = SH[shape][size], x = a1 & 511, y = a0 & 255, hf = (a1 >> 12) & 1, vf = (a1 >> 13) & 1;
        if (x >= 256) x -= 512; if (y >= 128) y -= 256;
        for (int yy = 0; yy < oh; yy++) for (int xx = 0; xx < ow; xx++) {
            unsigned tile = (a2 & 0x3FFu) + (unsigned)(yy / 8) * (unsigned)(ow / 8) + (unsigned)(xx / 8);
            uint32_t at = SA1S_T4 + (tilebase + tile) * 32u + (unsigned)(yy & 7) * 4u + (unsigned)((xx & 7) >> 1);
            if (at + 1 >= g->rom_size) return 0;
            uint8_t b = g->rom[at], v = (xx & 1) ? (uint8_t)(b >> 4) : (uint8_t)(b & 15);
            if (!v) continue;
            int px = 8 + x + (hf ? ow - 1 - xx : xx), py = 29 + y + (vf ? oh - 1 - yy : yy);   /* anchor the art on Sonic's run box, 6 px higher than the original anchor (35) so he does not scrape the ground */
            if (px >= 0 && px < 64 && py >= 0 && py < 64) cv[py * 64 + px] = v;
        }
    }
    for (int ty = 0; ty < 8; ty++) for (int tx = 0; tx < 8; tx++) for (int r = 0; r < 8; r++) for (int c = 0; c < 4; c++) {
        uint8_t lo = cv[(ty * 8 + r) * 64 + tx * 8 + c * 2], hi = cv[(ty * 8 + r) * 64 + tx * 8 + c * 2 + 1];
        g->rom[dst + (uint32_t)(ty * 8 + tx) * 32u + (uint32_t)r * 4u + (uint32_t)c] = (uint8_t)(lo | (hi << 4));
    }
    return 1;
}
static int sa1s_fail(int l) { fprintf(stderr, "sa1s fail line %d\n", l); return 0; }
static int sa1s_build(GBA *g) {
    if (sa1s.built) return sa1s.ok;
    sa1s.built = 1;
    if (!g->rom || g->rom_size < SA1S_FREE + 0x2800u) return 0;
    if (sa1s_rd(g, SA1S_A + 4 * 5) != 0x080DCA74u || sa1s_rd(g, SA1S_D + 4 * 5) != 0x08102FECu || sa1s_rd(g, SA1S_O + 4 * 5) != 0x0810F900u) return sa1s_fail(__LINE__);
    if (sa1s_rd(g, SA1S_A + 4 * 398) != 0x080EC6DCu || sa1s_rd(g, SA1S_A + 4 * 399) != 0x080EC848u) return sa1s_fail(__LINE__);
    if (sa1s_rd(g, SA1S_D + 4 * 399) != 0x08108F68u || sa1s_rd(g, SA1S_O + 4 * 399) != 0x081164DCu) return sa1s_fail(__LINE__);
    if (sa1s_rd(g, SA1S_RUN5) != 0xFFFFFFFEu || sa1s_rd(g, SA1S_RUN5 + 12) != 0xFFFFFFFFu || sa1s_rd(g, SA1S_RUN5 + 24) != 0xFFFFFFFAu) return sa1s_fail(__LINE__);
    for (uint32_t i = 0; i < 0x2600u; i += 4) if (sa1s_rd(g, 0x08000000u + SA1S_FREE + i)) return sa1s_fail(__LINE__);   /* only an untouched zero run */
    /* the four float tile bases, in frame order, from anim 399's own script */
    uint32_t src = sa1s_rd(g, sa1s_rd(g, SA1S_A + 4 * 399)), base[4] = { 0 }, cur = 0; int found = 0;
    for (uint32_t w = 0; w < 80;) {
        uint32_t a = sa1s_rd(g, src + 4 * w);
        if (a == 0xFFFFFFFEu || a == 0xFFFFFFFFu || a == 0xFFFFFFFAu) { if (a == 0xFFFFFFFFu) cur = sa1s_rd(g, src + 4 * w + 4); w += 3; }
        else if (a == 0xFFFFFFFDu) break;
        else if ((int32_t)a >= 0) { uint32_t fr = sa1s_rd(g, src + 4 * w + 4); if (fr < 4) { base[fr] = cur; found++; } w += 2; }
        else return sa1s_fail(__LINE__);
    }
    if (found != 4) return sa1s_fail(__LINE__);
    uint32_t raw = SA1S_RUN_RAW; raw += (32u - ((raw - SA1S_T4) & 31u)) & 31u;       /* tile blocks must be 32-byte aligned relative to the tile table */
    for (int f = 0; f < 4; f++) {
        if (raw + (uint32_t)(f + 1) * 2048u > g->rom_size) return sa1s_fail(__LINE__);
        if (!sa1s_pack_frame(g, f, base[f], raw + (uint32_t)f * 2048u)) return sa1s_fail(__LINE__);
        sa1s.run_tile[f] = (raw + (uint32_t)f * 2048u - SA1S_T4) / 32u;
    }
    /* transformation script: anim 398 v0 compressed to the 28 freeze frames, palette into the player's bank */
    uint32_t out[160], n = 0; static const uint8_t dur[10] = { 2, 4, 2, 2, 2, 2, 2, 2, 3, 3 };
    src = sa1s_rd(g, sa1s_rd(g, SA1S_A + 4 * 398)); int shows = 0;
    for (uint32_t w = 0; w < 140;) {
        uint32_t a = sa1s_rd(g, src + 4 * w);
        if (a == 0xFFFFFFFEu) { out[n++] = a; out[n++] = sa1s_rd(g, src + 4 * w + 4); out[n++] = sa1s_rd(g, src + 4 * w + 8) & 0xFFFFu; w += 3; }
        else if (a == 0xFFFFFFFFu) { for (int i = 0; i < 3; i++) out[n++] = sa1s_rd(g, src + 4 * (w + i)); w += 3; }
        else if (a == 0xFFFFFFFDu) { out[n++] = a; out[n++] = sa1s_rd(g, src + 4 * w + 4); w += 2; break; }
        else if ((int32_t)a >= 0) { out[n++] = shows < 10 ? dur[shows] : a; shows++; out[n++] = sa1s_rd(g, src + 4 * w + 4); w += 2; }
        else return sa1s_fail(__LINE__);
        if (n > 150) return sa1s_fail(__LINE__);
    }
    if (n < 8 || out[n - 2] != 0xFFFFFFFDu || n * 4 > 0x1C0) return sa1s_fail(__LINE__);
    memcpy(g->rom + SA1S_XF_SCR, out, n * 4);
    sa1s_copy_oam(g, 398, 13, SA1S_XF_OAM);
    sa1s.ok = 1;
    return 1;
}
static void sa1s_sync(GBA *g, int run, int xf) {
    static const uint8_t at[5] = { 1, 4, 12, 17, 22 };      /* word index of the pal id and the four tile indices in Sonic's run script */
    if (!g || !g->rom) return;
    if (!run && !xf && !sa1s.run_on && !sa1s.xf_on) return;
    if (!sa1s_build(g)) return;
    if (run && !sa1s.run_on) {
        for (int i = 0; i < 5; i++) sa1s.sv_run[i] = sa1s_rd(g, SA1S_RUN5 + at[i] * 4u);
        sa1s_wr(g, SA1S_RUN5 + at[0] * 4u, 11);
        for (int i = 0; i < 4; i++) sa1s_wr(g, SA1S_RUN5 + at[i + 1] * 4u, sa1s.run_tile[i]);
        sa1s.run_on = 1;
    } else if (!run && sa1s.run_on) {
        for (int i = 0; i < 5; i++) sa1s_wr(g, SA1S_RUN5 + at[i] * 4u, sa1s.sv_run[i]);
        sa1s.run_on = 0;
        /* the run script loads its palette only when the animation starts: put Sonic's own palette back in his bank now */
        memcpy(g->pram + 0x200, g->rom + 0x0011E574u, 32);
    }
    if (xf && !sa1s.xf_on) {
        uint32_t base = sa1s_rd(g, SA1S_A + 4 * 398);
        sa1s.sv_b398 = sa1s_rd(g, base); sa1s.sv_o398 = sa1s_rd(g, SA1S_O + 4 * 398);
        sa1s_wr(g, base, 0x08000000u + SA1S_XF_SCR);
        sa1s_wr(g, SA1S_O + 4 * 398, 0x08000000u + SA1S_XF_OAM);
        memcpy(sa1s.sv_tbl, g->rom + SA1S_TBL, sizeof sa1s.sv_tbl);
        for (unsigned i = 0; i < sizeof sa1s.sv_tbl; i += 4) { uint16_t e[2] = { 398, 0 }; memcpy(g->rom + SA1S_TBL + i, e, 4); }
        sa1s.xf_on = 1;
    } else if (!xf && sa1s.xf_on) {
        uint32_t base = sa1s_rd(g, SA1S_A + 4 * 398);
        sa1s_wr(g, base, sa1s.sv_b398); sa1s_wr(g, SA1S_O + 4 * 398, sa1s.sv_o398);
        memcpy(g->rom + SA1S_TBL, sa1s.sv_tbl, sizeof sa1s.sv_tbl);
        sa1s.xf_on = 0;
    }
}


/* ---- Sonic Advance 2 / 3 / SP: Super Sonic's own float frames for Sonic's top-speed run (this character only) -------------
 * Sonic's run (SA2 anim 9, SA3 anim 8, variants 4 and 5: the two top-speed walk variants, identical 8-frame cycles) is one 64x64
 * object the player code rotates with the slope. The game's own Super Sonic float art (SA2 anim 473, SA3 anim 1305) is two
 * pieces, so its pixels are re-packed into eight 64x64 tile blocks in a verified unused 0xFF
 * run of the ROM image, and the palette id / tile index words of the two run scripts are redirected to them in place. Everything
 * else (hit box, timing, dimensions, OAM) stays Sonic's. Undone as soon as Super ends. */
typedef struct { int anim, var, show; } SarPick;
typedef struct {
    uint32_t A, D, O, P, T4, free_off;
    int run_anim, run_var[2], sa3;
    SarPick pick[8];        /* the eight float frames, in run order (anim, variant, n-th show of that variant's script) */
} SarCfg;
/* SA2: the six float poses (two of the Super Sonic float anim's variants plus the two single frames), two of them held twice.
   SA3 / SP: float anim 1305, its seven float frames in data order, the sixth held once more (frame 0 of that anim is an upright pose). Palette is the float anim's own (first pal command of the first pick). */
static const SarCfg SAR_SA2 = { 0x08135EC4u, 0x0814D1C4u, 0x08169C14u, 0x0816ADC8u, 0x081709A8u, 0x00CD6670u, 9, { 4, 5 }, 0,
    { { 473, 1, 0 }, { 473, 1, 2 }, { 473, 1, 2 }, { 473, 0, 0 }, { 473, 0, 2 }, { 473, 2, 0 }, { 473, 2, 0 }, { 475, 3, 2 } } };
static const SarCfg SAR_SA3 = { 0x0833009Cu, 0x08E2C724u, 0x08352878u, 0x08354048u, 0x0876CE98u, 0x00E7F1F4u, 8, { 4, 5 }, 1,
    { { 1305, 1, 0 }, { 1305, 1, 2 }, { 1305, 2, 0 }, { 1305, 2, 1 }, { 1305, 2, 2 }, { 1305, 3, 0 }, { 1305, 3, 2 }, { 1305, 3, 0 } } };
static const SarCfg SAR_SP  = { 0x0832FD20u, 0x08E2C3A8u, 0x083524FCu, 0x08353CCCu, 0x0876CB1Cu, 0x00E7EE64u, 8, { 4, 5 }, 1,
    { { 1305, 1, 0 }, { 1305, 1, 2 }, { 1305, 2, 0 }, { 1305, 2, 1 }, { 1305, 2, 2 }, { 1305, 3, 0 }, { 1305, 3, 2 }, { 1305, 3, 0 } } };
static struct {
    int built, ok, on, nsave;
    const SarCfg *cfg;
    uint32_t addr[2][9], sv[2][9], tile[8], new_pal;
} sar;
static const SarCfg *sar_cfg(const SuperProfile *P) { return !P ? NULL : P->id == 2 ? &SAR_SA2 : P->id == 3 ? &SAR_SA3 : P->id == 4 ? &SAR_SP : NULL; }
static int sar_ptr_ok(const GBA *g, uint32_t a, uint32_t len) { return a >= 0x08000000u && a - 0x08000000u + len <= g->rom_size; }
/* Walk one animation script. Records the word addresses of its pal id / tile index words and the (frame, tile base, palette id) of each show. */
static int sar_walk(const GBA *g, uint32_t src, uint32_t *pal_at, uint32_t *tile_at, int *ntile, uint32_t *pal_id, int *frames, uint32_t *bases, int *nshow) {
    uint32_t cur = 0; *ntile = 0; *nshow = 0; *pal_at = 0;
    for (uint32_t w = 0; w < 200;) {
        if (!sar_ptr_ok(g, src + 4 * w, 12)) return 0;
        uint32_t a = sa1s_rd(g, src + 4 * w);
        if (a == 0xFFFFFFFEu) { if (!*pal_at) { *pal_at = src + 4 * w + 4; *pal_id = sa1s_rd(g, *pal_at); } w += 3; }
        else if (a == 0xFFFFFFFFu) { cur = sa1s_rd(g, src + 4 * w + 4); if (tile_at && *ntile < 9) tile_at[*ntile] = src + 4 * w + 4; (*ntile)++; w += 3; }
        else if (a == 0xFFFFFFFAu) w += 3;
        else if (a == 0xFFFFFFFDu || a == 0xFFFFFFFCu) return 1;
        else if ((int32_t)a >= 0) { if (*nshow < 40) { if (frames) frames[*nshow] = (int)sa1s_rd(g, src + 4 * w + 4); if (bases) bases[*nshow] = cur; } (*nshow)++; w += 2; }
        else return 0;
    }
    return 0;
}
static uint32_t sar_var_script(const GBA *g, const SarCfg *c, int anim, int var) {
    uint32_t base = sa1s_rd(g, c->A + 4u * (uint32_t)anim);
    if (!sar_ptr_ok(g, base, 4u * (uint32_t)(var + 1))) return 0;
    uint32_t sc = sa1s_rd(g, base + 4u * (uint32_t)var);
    return sar_ptr_ok(g, sc, 12) ? sc : 0;
}
/* Pack float frame (dims entry of anim fl, frame f, tile base tb) into a 64x64 block at ROM offset dst. */
static int sar_pack(GBA *g, const SarCfg *c, int anim, int f, uint32_t tb, uint32_t dst) {
    static const uint8_t SW[3][4] = { {8,16,32,64}, {16,32,32,64}, {8,8,16,32} }, SH[3][4] = { {8,16,32,64}, {8,8,16,32}, {16,32,32,64} };
    uint8_t cv[64 * 64], tv[64 * 64]; memset(cv, 0, sizeof cv); memset(tv, 0, sizeof tv);
    uint32_t dtab = sa1s_rd(g, c->D + 4u * (uint32_t)anim), otab = sa1s_rd(g, c->O + 4u * (uint32_t)anim);
    uint32_t dims = dtab + (uint32_t)f * 12u;
    if (!sar_ptr_ok(g, dims, 12) || !sar_ptr_ok(g, otab, 6)) return 0;
    unsigned oi = c->sa3 ? (sa1s_rd16(g, dims) & 0x3FFFu) : g->rom[(dims & 0x01FFFFFFu) + 1], n = sa1s_rd16(g, dims + 2), fw = sa1s_rd16(g, dims + 4);
    if (n == 0 || n > 4 || fw == 0 || fw > 64) return 0;
    for (unsigned i = 0; i < n; i++) {
        uint32_t o = otab + (oi + i) * 6;
        if (!sar_ptr_ok(g, o, 6)) return 0;
        uint16_t a0 = sa1s_rd16(g, o), a1 = sa1s_rd16(g, o + 2), a2 = sa1s_rd16(g, o + 4);
        unsigned shape = a0 >> 14, size = a1 >> 14; if (shape > 2) return 0;
        int ow = SW[shape][size], oh = SH[shape][size], x = a1 & 511, y = a0 & 255, hf = (a1 >> 12) & 1, vf = (a1 >> 13) & 1;
        if (x >= 256) x -= 512; if (y >= 128) y -= 256;
        for (int yy = 0; yy < oh; yy++) for (int xx = 0; xx < ow; xx++) {
            unsigned tile = (a2 & 0x3FFu) + (unsigned)(yy / 8) * (unsigned)(ow / 8) + (unsigned)(xx / 8);
            uint32_t at = (c->T4 & 0x01FFFFFFu) + (tb + tile) * 32u + (unsigned)(yy & 7) * 4u + (unsigned)((xx & 7) >> 1);
            if (at + 1 >= g->rom_size) return 0;
            uint8_t b = g->rom[at], v = (xx & 1) ? (uint8_t)(b >> 4) : (uint8_t)(b & 15);
            if (!v) continue;
            int fx = x + (hf ? ow - 1 - xx : xx), fy = y + (vf ? oh - 1 - yy : yy);
            int px = fx, py = fy;                                          /* kept in the data orientation: the run anim flips for direction itself */
            if (px >= 0 && px < 64 && py >= 0 && py < 64) tv[py * 64 + px] = v;
        }
    }
    /* anchor each pose on its own pixel box: centred on Sonic's run box, feet line just above its bottom edge */
    int x0 = 64, x1 = -1, y1 = -1;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) if (tv[y * 64 + x]) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y > y1) y1 = y; }
    if (x1 < 0) return 0;
    /* v48: feet line 3 px higher than v47 (61) so Super Sonic floats off the ground at top speed, as in SA1. SA_SUPER_LIFT=0..6 overrides. */
    static int lift = -1; if (lift < 0) { const char *e = getenv("SA_SUPER_LIFT"); lift = e ? atoi(e) : 3; if (lift < 0) lift = 0; if (lift > 6) lift = 6; }
    int y0 = 64; for (int y = 0; y < 64 && y0 == 64; y++) for (int x = 0; x < 64; x++) if (tv[y * 64 + x]) { y0 = y; break; }
    int sx = 33 - (x0 + x1) / 2, sy = 61 - lift - y1;
    if (y0 + sy < 0) { fprintf(stderr, "[super] float frame %d of anim %d would clip %d rows at lift %d\n", f, anim, -(y0 + sy), lift); sy = -y0; }
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) if (tv[y * 64 + x]) {
        int nx = x + sx, ny = y + sy;
        if (nx >= 0 && nx < 64 && ny >= 0 && ny < 64) cv[ny * 64 + nx] = tv[y * 64 + x];
    }
    for (int ty = 0; ty < 8; ty++) for (int tx = 0; tx < 8; tx++) for (int r = 0; r < 8; r++) for (int cc = 0; cc < 4; cc++) {
        uint8_t lo = cv[(ty * 8 + r) * 64 + tx * 8 + cc * 2], hi = cv[(ty * 8 + r) * 64 + tx * 8 + cc * 2 + 1];
        g->rom[dst + (uint32_t)(ty * 8 + tx) * 32u + (uint32_t)r * 4u + (uint32_t)cc] = (uint8_t)(lo | (hi << 4));
    }
    return 1;
}
static int sar_build(GBA *g, const SarCfg *c) {
    if (sar.built) return sar.ok && sar.cfg == c;
    sar.built = 1; sar.cfg = c;
    uint32_t raw = c->free_off; raw += (32u - ((raw - (c->T4 & 0x01FFFFFFu)) & 31u)) & 31u;
    if (!g->rom || raw + 8u * 2048u > g->rom_size) return sa1s_fail(__LINE__);
    for (uint32_t i = 0; i < 8u * 2048u; i++) if (g->rom[raw + i] != 0xFF) return sa1s_fail(__LINE__);   /* only an untouched 0xFF run */
    /* float frames, in run order */
    uint32_t palid = 0xFFFFFFFFu;
    for (int j = 0; j < 8; j++) {
        const SarPick *pk = &c->pick[j];
        uint32_t sc = sar_var_script(g, c, pk->anim, pk->var), pa, ta[9], pid = 0; int nt, ns, fr[40]; uint32_t bs[40];
        if (!sc || !sar_walk(g, sc, &pa, ta, &nt, &pid, fr, bs, &ns) || ns > 40 || pk->show >= ns || !pa) return sa1s_fail(__LINE__);
        if (j == 0) palid = pid;
        uint32_t dst = raw + (uint32_t)j * 2048u;
        if (!sar_pack(g, c, pk->anim, fr[pk->show], bs[pk->show], dst)) return sa1s_fail(__LINE__);
        sar.tile[j] = (dst - (c->T4 & 0x01FFFFFFu)) / 32u;
    }
    /* the two run scripts: one pal command, eight tile commands */
    for (int v = 0; v < 2; v++) {
        uint32_t sc = sar_var_script(g, c, c->run_anim, c->run_var[v]), pa = 0, ta[9], pid = 0; int nt = 0, ns = 0;
        if (!sc || !sar_walk(g, sc, &pa, ta, &nt, &pid, NULL, NULL, &ns) || nt != 8 || ns != 8 || !pa) return sa1s_fail(__LINE__);
        sar.addr[v][0] = pa; for (int j = 0; j < 8; j++) sar.addr[v][1 + j] = ta[j];
    }
    sar.new_pal = palid;
    sar.ok = 1;
    return 1;
}
static void sar_sync(GBA *g, const SuperProfile *P, int run) {
    if (!g || !g->rom) return;
    if (!run && !sar.on) return;
    const SarCfg *c = sar_cfg(P);
    if (!c) return;
    if (!sar_build(g, c)) return;
    if (run && !sar.on) {
        for (int v = 0; v < 2; v++) {
            for (int j = 0; j < 9; j++) sar.sv[v][j] = sa1s_rd(g, sar.addr[v][j]);
            sa1s_wr(g, sar.addr[v][0], sar.new_pal);
            for (int j = 0; j < 8; j++) sa1s_wr(g, sar.addr[v][1 + j], sar.tile[j]);
        }
        sar.on = 1;
    } else if (!run && sar.on) {
        for (int v = 0; v < 2; v++) for (int j = 0; j < 9; j++) sa1s_wr(g, sar.addr[v][j], sar.sv[v][j]);
        sar.on = 0;
        /* the run script loads its palette only when the animation starts: put Sonic's own palette back in his bank now */
        uint32_t pa = (c->P & 0x01FFFFFFu) + sar.sv[0][0] * 32u;
        if (pa + 32 <= g->rom_size) memcpy(g->pram + 0x200, g->rom + pa, 32);
    }
}

void super_sonic_restore_palette(GBA *g) {
    /* No live palette RAM was changed. Drop the render-time override state. */
    if (!g) return;
    sa1s_sync(g, 0, 0);
    sar_sync(g, profile(g), 0);
    g->super_sonic_saved_mask = 0;
    g->super_sonic_palette_saved = 0;
    g->super_sonic_palette_bank = -1;
    g->super_sonic_bank_mask = 0;
}

static void super_sonic_apply_palette(GBA *g) {
    if (!g) return;
    /* Keep the currently selected bank while it is still both referenced by
       visible OBJ entries and contains the active character's target colors.
       Re-selecting the numerically highest-scoring bank every frame made the
       choice susceptible to transient OAM changes (e.g. animation frames),
       which could look like palette flicker. Unlike the old v31 early return,
       this validates actual OAM use as well as palette contents, so stale banks
       left over from a prior scene are rejected. */
    int previous_bank = g->super_sonic_palette_bank;
    int obj_count[16] = {0}, target_count[16] = {0};
    if (g->super_sonic_player_base) {
        const SuperProfile *P = profile(g);
        uint8_t *p = P ? player_bytes(g, g->super_sonic_player_base, 0, P->len) : NULL;
        if (p) { int c = player_character(P, p); if (c >= 0) g->super_sonic_character = c; }
    }
    for (int n = 0; n < 128; n++) {
        uint16_t a0, a2;
        memcpy(&a0, g->oam + n * 8, 2);
        memcpy(&a2, g->oam + n * 8 + 4, 2);
        if ((a0 & 0x0300) == 0x0200) continue;
        /* OAM Y is an 8-bit wrapped coordinate; values 160..239 can still
           represent partially visible sprites after vertical wrapping. */
        obj_count[(a2 >> 12) & 15]++;
    }
    for (int b = 0; b < 16; b++) {
        for (int i = 1; i < 16; i++)
            if (character_color_match(g->super_sonic_character, pram16(g, 0x200 + b * 32 + i * 2))) target_count[b]++;
    }

    int best = -1;
    if (previous_bank >= 0 && previous_bank < 16 &&
        obj_count[previous_bank] > 0 && target_count[previous_bank] > 0) {
        best = previous_bank;
    } else {
        int best_score = -1;
        for (int b = 0; b < 16; b++) {
            if (!obj_count[b] || !target_count[b]) continue;
            /* Palette-family evidence is the primary signal; OAM usage is a
               small tie-breaker only. This prevents a busy unrelated palette
               from winning solely because it is used by many objects. */
            int score = target_count[b] * 16 + (obj_count[b] > 8 ? 8 : obj_count[b]);
            if (score > best_score) { best_score = score; best = b; }
        }
    }
    if (SA_ENV_FLAG("SA_PALDBG") && (g->super_sonic_frames % 30) == 0) { fprintf(stderr, "[pal] char=%d best=%d prev=%d targets:", g->super_sonic_character, best, previous_bank); for (int b = 0; b < 16; b++) fprintf(stderr, " %d/%d", target_count[b], obj_count[b]); fprintf(stderr, "\n"); if (best >= 0 && getenv("SA_PALDBG")[0] == '2') { fprintf(stderr, "[pal] bank%d:", best); for (int i = 0; i < 16; i++) { uint16_t c = pram16(g, 0x200 + best * 32 + i * 2); fprintf(stderr, " %d,%d,%d%s", c & 31, (c >> 5) & 31, (c >> 10) & 31, character_color_match(g->super_sonic_character, c) ? "*" : ""); } fprintf(stderr, "\n"); } }
    g->super_sonic_palette_saved = 0;
    g->super_sonic_saved_mask = 0;
    g->super_sonic_palette_bank = -1;
    g->super_sonic_bank_mask = 0;
    if (best < 0) return;
    /* The body's real bank is not always the one the heuristic picks (e.g. the
       HUD life icon or a second Sonic palette in SA3 Route 99 / SA2 boss
       stages). Recolor every visible bank that carries the character's colour
       family in strength, not just one. */
    for (int b = 0; b < 16; b++)
        if (obj_count[b] > 0 && target_count[b] >= 3) g->super_sonic_bank_mask |= (uint16_t)(1u << b);
    g->super_sonic_bank_mask |= (uint16_t)(1u << best);
    g->super_sonic_palette_bank = best;
    unsigned base = 0x200 + (unsigned)best * 32;
    for (int i = 1; i < 16; i++) {
        uint16_t c = pram16(g, base + (unsigned)i * 2);
        if (character_color_match(g->super_sonic_character, c))
            g->super_sonic_saved_mask |= (uint16_t)(1u << i);
    }
    g->super_sonic_palette_saved = g->super_sonic_saved_mask != 0;
}


/*
 * Targeted Sonic Advance (Europe) M4A hooks.
 * Verified in the supplied 8 MiB Europe ROM:
 *   0x08097BA8 = m4aSongNumStart(u16 songId)
 *   0x08098A5C = m4aMPlayTempoControl(MusicPlayerInfo *, u16 tempo)
 * The entry signatures are checked so another ROM revision is not patched by
 * accident. Super state comes only from this mod's g->super_sonic_active.
 */
static int rom_entry_matches(const GBA *g, uint32_t address,
                             const uint8_t *signature, size_t size) {
    if (!g || !g->rom || address < ROM_BASE) return 0;
    uint32_t off = address - ROM_BASE;
    return off <= g->rom_size && size <= g->rom_size - off
        && memcmp(g->rom + off, signature, size) == 0;
}

/*
 * In the supplied Europe ROM, the common single-player player-draw path at
 * 0x0804686C reads Player.timerInvulnerability and conditionally omits
 * DisplaySprite on alternating gStageTime frames. The preceding instructions
 * have already rejected MOVESTATE_DEAD / intentional MOVESTATE_100000 cases;
 * at this PC, r4 must be the live Player object and the only remaining reason
 * to skip drawing is the timer blink. Jump to the DisplaySprite call at
 * 0x0804687E without changing either protection timer or any effect bit.
 */
int super_sonic_render_intercept(GBA *g, uint32_t pc) {
    static const uint8_t draw_sig[] = {
        0x80, 0x20, 0x40, 0x03, 0x01, 0x40, 0x00, 0x29,
        0x0C, 0xD1, 0x1C, 0x23, 0xE0, 0x5E, 0x00, 0x28,
        0x05, 0xD0
    };
    if (!g || !g->super_sonic_active || !g->T || pc != 0x0804686Cu)
        return 0;
    { const SuperProfile *P = profile(g); if (!P || P->id != 1) return 0; } /* SA2/SA3 Super never sets the blink timer */
    if (!rom_entry_matches(g, 0x08046860u, draw_sig, sizeof draw_sig))
        return 0;
    if (!g->super_sonic_player_base || g->r[4] != g->super_sonic_player_base)
        return 0;
    /* Skip the timer comparison and stage-time blink test; execute DisplaySprite. */
    g->r[15] = 0x0804687Eu;
    g->cycles += 2;
    return 1;
}

/* Queue a real M4A stop when Super transitions on. This is separate from
 * blocking future song-start calls: song 28 may already be playing. */
void super_sonic_music_stop_request(GBA *g) {
    if (g) g->super_sonic_music_stop_pending = 1;
}

/* Execute m4aSongNumStop(28) inside the emulated CPU, preserving the interrupted
 * game context. The trampoline is ROM-signature guarded and only runs once per
 * Super activation. */
int super_sonic_music_stop_step(GBA *g) {
    enum { RETURN_SENTINEL = 0x0FFFFFF0u, MGR_SENTINEL = 0x0FFFFFE0u };
    static const uint8_t stop_entry_sig[] = { 0x00, 0xB5, 0x00, 0x04, 0x09, 0x4A, 0x0A, 0x49 };
    static const uint8_t stop_body_sig[] = { 0x10, 0x1C, 0x00, 0xF0, 0x93, 0xFB, 0x01, 0xBC, 0x00, 0x47, 0x00, 0x00 }; /* tail of the real m4aSongNumStop: MPlayStop(info) */
    if (!g) return 0;
    /* Music-manager window. Task_StageMusicManager keys the invincibility song off the player's invincibility state; with Super
       keeping that state alive it would start the song (blocked) EVERY frame, restart the BGM fade-in every frame (SA1/SA2
       call MusManager_UpdateBgmParams) and starve every later branch (1-up jingle, boss/level music). So the manager is
       run with the invincibility state hidden, and the real value is put back when it returns. Gameplay (collision,
       contact-destroy) never sees the change: it only exists while that one task runs. */
    if (g->super_mgr_inflight && (g->r[15] & ~1u) == MGR_SENTINEL) {
        const SuperProfile *P = profile(g);
        uint8_t *pl = (P && g->super_sonic_active && g->super_sonic_player_base) ? player_bytes(g, g->super_sonic_player_base, 0, P->len) : NULL;
        if (pl) {
            if (P->o_item) pl[P->o_item] |= (uint8_t)(g->super_mgr_saved_item & 0x06u); else memcpy(pl + P->o_invinc, &g->super_mgr_saved, 2);
            memcpy(pl + P->o_speed, &g->super_mgr_saved_speed, 2);
        }
        g->super_mgr_inflight = 0;
        g->T = g->super_mgr_lr & 1u;
        g->r[15] = g->super_mgr_lr & (g->T ? ~1u : ~3u);
        return 1;
    }
    if (g->super_sonic_active && !g->super_mgr_inflight && g->T && g->mode == 0x1Fu && g->super_sonic_player_base) {
        const SuperProfile *P = profile(g);
        if (P && P->a_mgr && (g->r[15] & ~1u) == P->a_mgr && rom_entry_matches(g, P->a_mgr, P->mgr_sig, sizeof P->mgr_sig)) {
            uint8_t *pl = player_bytes(g, g->super_sonic_player_base, 0, P->len);
            if (pl) {
                /* Hide BOTH the invincibility and the speed-shoes state: the manager would otherwise start the
                   invincibility song and speed the BGM tempo up for as long as Super keeps them alive. */
                if (P->o_item) { g->super_mgr_saved_item = pl[P->o_item]; pl[P->o_item] &= (uint8_t)~0x06u; }
                else { memcpy(&g->super_mgr_saved, pl + P->o_invinc, 2); int16_t z = 0; memcpy(pl + P->o_invinc, &z, 2); }
                memcpy(&g->super_mgr_saved_speed, pl + P->o_speed, 2); { int16_t z = 0; memcpy(pl + P->o_speed, &z, 2); }
                g->super_mgr_lr = g->r[14];
                g->r[14] = MGR_SENTINEL | 1u;
                g->super_mgr_inflight = 1;
            }
        }
    }
    if (g->super_sonic_music_stop_inflight && g->r[15] == RETURN_SENTINEL) {
        memcpy(g->r, g->super_sonic_music_saved_r, sizeof g->r);
        g->N = g->super_sonic_music_saved_N; g->Z = g->super_sonic_music_saved_Z;
        g->C = g->super_sonic_music_saved_C; g->V = g->super_sonic_music_saved_V;
        g->I = g->super_sonic_music_saved_I; g->F = g->super_sonic_music_saved_F;
        g->T = g->super_sonic_music_saved_T; g->mode = g->super_sonic_music_saved_mode;
        g->super_sonic_music_stop_inflight = 0;
        return 1;
    }
    if (!g->super_sonic_music_stop_pending) return 0;
    const SuperProfile *P = profile(g);
    if (!P || !g->super_sonic_active) { g->super_sonic_music_stop_pending = 0; return 0; }
    const uint32_t STOP_ENTRY = P->a_stop;
    if (g->super_sonic_music_stop_inflight) return 0;
    /* Never trampoline from an IRQ/exception context. Wait for ordinary game code. */
    if (g->mode != 0x1Fu || g->r[15] < ROM_BASE || g->r[15] >= 0x0E000000u)
        return 0;
    if (!rom_entry_matches(g, STOP_ENTRY, stop_entry_sig, sizeof stop_entry_sig)
        || !rom_entry_matches(g, STOP_ENTRY + 0x20u, stop_body_sig, sizeof stop_body_sig)) {
        /* Fail closed on an unknown ROM; do not redirect arbitrary code. */
        g->super_sonic_music_stop_pending = 0;
        return 0;
    }
    memcpy(g->super_sonic_music_saved_r, g->r, sizeof g->r);
    g->super_sonic_music_saved_N = g->N; g->super_sonic_music_saved_Z = g->Z;
    g->super_sonic_music_saved_C = g->C; g->super_sonic_music_saved_V = g->V;
    g->super_sonic_music_saved_I = g->I; g->super_sonic_music_saved_F = g->F;
    g->super_sonic_music_saved_T = g->T; g->super_sonic_music_saved_mode = g->mode;
    g->super_sonic_music_stop_pending = 0;
    g->super_sonic_music_stop_inflight = 1;
    g->r[0] = P->song; /* MUS_INVINCIBILITY (SA1 28, SA2 29, SA3 0x49) */
    g->r[14] = RETURN_SENTINEL | 1u; /* return to the context-restore sentinel in Thumb mode */
    g->T = 1;
    g->r[15] = STOP_ENTRY;
    return 1;
}

/* gMusicManagerState.unk2 is the pending invincibility-song request byte at
 * IWRAM 0x03005042 in the verified Europe build. Clear only that request while
 * Super is active; do not touch Player.itemEffect or protection timers. */
static void super_sonic_clear_music_request(GBA *g) {
    const SuperProfile *P = profile(g);
    if (g && P && g->super_sonic_active) g->iwram[P->music_req] = 0;
}

int super_sonic_audio_intercept(GBA *g, uint32_t pc) {
    /* Real M4A entry prologues (checked per ROM): m4aSongNumStart has its own prologue; StartOrChange/StartOrContinue/Stop share another. */
    static const uint8_t start_sig[] = { 0x00, 0xB5, 0x00, 0x04, 0x07, 0x4A, 0x08, 0x49 };
    static const uint8_t entry_sig[] = { 0x00, 0xB5, 0x00, 0x04, 0x09, 0x4A, 0x0A, 0x49 };
    static const uint8_t tempo_sig[] = { 0x10, 0xB5, 0x02, 0x1C, 0x09, 0x04, 0x09, 0x0C };
    if (!g || !g->super_sonic_active || !g->T) return 0;
    pc &= ~1u; /* normalize callers that retain the Thumb bit in PC */
    if (pc < 0x08000000u || pc >= 0x0A000000u) return 0;   /* the hooked entry points are all in ROM */
    const SuperProfile *P = profile(g);
    if (!P) return 0;
    if (pc != P->a_start && pc != P->a_soc && pc != P->a_socont && pc != P->a_tempo) return 0;   /* cheap exit for every other instruction */
    if (SA_ENV_FLAG("SA_MUSLOG") && (pc == P->a_start || pc == P->a_soc || pc == P->a_socont || pc == P->a_stop)) fprintf(stderr, "MUS f%u pc=%08X r0=%u\n", (unsigned)g->frame_count, pc, g->r[0]);

    /* m4aSongNumStart / StartOrChange / StartOrContinue (invincibility song): return to the caller without starting it.
       The player's invincibility effect is deliberately untouched. */
    if (g->r[0] == P->song &&
        ((pc == P->a_start && rom_entry_matches(g, pc, start_sig, sizeof start_sig)) ||
         ((pc == P->a_soc || pc == P->a_socont) && rom_entry_matches(g, pc, entry_sig, sizeof entry_sig)))) {
        uint32_t ret = g->r[14];
        g->T = ret & 1u;
        g->r[15] = ret & (g->T ? ~1u : ~3u);
        g->cycles += 3;
        return 1;
    }

    if (P->a_tempo && pc == P->a_tempo && g->r[1] == 0x200u
        && rom_entry_matches(g, P->a_tempo, tempo_sig, sizeof tempo_sig)) {
        /* Preserve speed-shoes gameplay state but prevent the BGM's 2x tempo.
           Run the real M4A routine with normal tempo so an already-fast track
           is returned to normal as well as preventing later reapplications. */
        g->r[1] = 0x100u;
    }
    return 0;
}

/* Optional, side-effect-free trace of instruction sites that read Player.itemEffect.
 * The logged PC is adjusted for the emulator's pipelined register value. */
void super_sonic_trace_effect_read(GBA *g, uint32_t addr, int size, uint32_t value) {
    if (!g || !g->super_sonic_audio_trace || !g->super_sonic_active) return;
    uint32_t pc = g->r[15] - (g->T ? 2u : 4u);
    for (unsigned i = 0; i < g->super_sonic_effect_read_pc_count; i++) {
        if (g->super_sonic_effect_read_pcs[i] == pc) {
            g->super_sonic_effect_read_hits[i]++;
            return;
        }
    }
    if (g->super_sonic_effect_read_pc_count >= 64) return;
    unsigned i = g->super_sonic_effect_read_pc_count++;
    g->super_sonic_effect_read_pcs[i] = pc;
    g->super_sonic_effect_read_hits[i] = 1;
    fprintf(stderr, "[Super Audio Trace] itemEffect read pc=0x%08X addr=0x%08X size=%d value=0x%08X mode=%s lr=0x%08X r0=0x%08X r1=0x%08X r2=0x%08X r3=0x%08X r12=0x%08X\n",
            pc, addr, size, value, g->T ? "Thumb" : "ARM", g->r[14],
            g->r[0], g->r[1], g->r[2], g->r[3], g->r[12]);
    /* Print raw ROM bytes around the read site once per unique PC. This lets
       the ROM's actual instruction stream be decoded without assuming the
       decompilation's ROM revision or borrowing its native Super state. */
    if (g->rom && pc >= 0x08000000u && pc < 0x0A000000u) {
        uint32_t off = pc & 0x01FFFFFFu;
        uint32_t start = off >= 8 ? off - 8 : 0;
        uint32_t end = off + 16;
        if (end > g->rom_size) end = g->rom_size;
        fprintf(stderr, "[Super Audio Trace] ROM context pc=0x%08X off=0x%06X bytes=", pc, off);
        for (uint32_t j = start; j < end; ++j) fprintf(stderr, "%02X", g->rom[j]);
        fprintf(stderr, " start_off=0x%06X\n", start);
    }
}

void super_sonic_trace_sound_write(GBA *g, uint32_t off, uint32_t value, int size) {
    if (!g || !g->super_sonic_audio_trace || !g->super_sonic_active) return;
    /* Capture sound-channel registers, DMA control, and timers. Exclude FIFO
       sample writes: those are high-volume streaming data, not music commands. */
    int relevant = (off >= 0x060 && off < 0x0A0) ||
                   (off >= 0x0B0 && off < 0x0E0) ||
                   (off >= 0x100 && off < 0x110);
    if (!relevant) return;
    uint32_t pc = g->r[15] - (g->T ? 2u : 4u);
    uint16_t reg = (uint16_t)(off & ~1u);
    for (unsigned i = 0; i < g->super_sonic_sound_write_count; i++) {
        if (g->super_sonic_sound_write_pcs[i] == pc && g->super_sonic_sound_write_regs[i] == reg) {
            g->super_sonic_sound_write_hits[i]++;
            g->super_sonic_sound_write_last_values[i] = value;
            return;
        }
    }
    if (g->super_sonic_sound_write_count >= 128) return;
    unsigned i = g->super_sonic_sound_write_count++;
    g->super_sonic_sound_write_pcs[i] = pc;
    g->super_sonic_sound_write_regs[i] = reg;
    g->super_sonic_sound_write_hits[i] = 1;
    g->super_sonic_sound_write_last_values[i] = value;
    fprintf(stderr, "[Super Audio Trace] sound write pc=0x%08X reg=0x04000%03X value=0x%08X size=%d mode=%s\n",
            pc, reg, value, size, g->T ? "Thumb" : "ARM");
}

void super_sonic_audio_trace_dump(GBA *g) {
    if (!g || !g->super_sonic_audio_trace) return;
    fprintf(stderr, "[Super Audio Trace] summary: %u unique itemEffect-read PCs\n", g->super_sonic_effect_read_pc_count);
    for (unsigned i = 0; i < g->super_sonic_effect_read_pc_count; i++)
        fprintf(stderr, "[Super Audio Trace] pc=0x%08X hits=%u\n",
                g->super_sonic_effect_read_pcs[i], g->super_sonic_effect_read_hits[i]);
    fprintf(stderr, "[Super Audio Trace] summary: %u unique sound-write PC/register pairs\n", g->super_sonic_sound_write_count);
    for (unsigned i = 0; i < g->super_sonic_sound_write_count; i++)
        fprintf(stderr, "[Super Audio Trace] sound pc=0x%08X reg=0x04000%03X hits=%u last=0x%08X\n",
                g->super_sonic_sound_write_pcs[i], g->super_sonic_sound_write_regs[i],
                g->super_sonic_sound_write_hits[i], g->super_sonic_sound_write_last_values[i]);
}

int super_sonic_apply_player_effects(GBA *g, uint32_t player_base) {
    enum { SPEED=0x04, INVINCIBLE=0x02, DURATION=1200, INVINCIBILITY_KEEPALIVE=0x7FFF };
    /* Keep the gameplay protection signals active. IMPORTANT: the protection timers are signed s16 and the games' damage
       checks test > 0. The previous 0xFFFF value is -1, so those checks treated Super as vulnerable. Use INT16_MAX (0x7FFF),
       which remains positive through normal decrements. SA1 also keeps timerInvulnerability alive (its draw blink is bypassed
       by the render hook); SA2/SA3 deliberately leave it at 0 because their damage checks only need the invincibility timer and
       the blink is driven by timerInvulnerability. Visual flicker is a separate rendering concern; never clear the timers
       to hide it, because spikes/projectiles/boss code consult them directly. */
    const SuperProfile *P = profile(g);
    if (!g || !P || !g->super_sonic_active || !player_range_ok(player_base, 0, P->len)) return 0;
    uint8_t *p = player_bytes(g, player_base, 0, P->len);
    if (!p) return 0;
    /* SA3: the controlled character can change (leader swap); never leave Super effects behind on the old one. */
    if (g->super_sonic_effects_applied && g->super_sonic_player_base && g->super_sonic_player_base != player_base)
        super_sonic_clear_player_effects(g, g->super_sonic_player_base);
    if (P->restore_item && !g->super_saved_valid) {   /* remember the real power-up state so exit can restore it exactly */
        g->super_saved_item = P->o_item ? p[P->o_item] : 0;
        memcpy(&g->super_saved_invinc, p + P->o_invinc, 2);
        memcpy(&g->super_saved_speed, p + P->o_speed, 2);
        g->super_saved_valid = 1;
    }
    if (P->o_item) p[P->o_item] |= (uint8_t)(INVINCIBLE | SPEED);
    { int c = player_character(P, p); if (c >= 0) g->super_sonic_character = c; }
    uint16_t timer = INVINCIBILITY_KEEPALIVE;
    if (P->o_invuln) memcpy(p + P->o_invuln, &timer, 2);
    memcpy(p + P->o_invinc, &timer, 2);
    timer = DURATION;
    memcpy(p + P->o_speed, &timer, 2);
    g->super_sonic_player_base = player_base;
    g->super_sonic_effects_applied = 1;
    return 1;
}
void super_sonic_clear_player_effects(GBA *g, uint32_t player_base) {
    const SuperProfile *P = profile(g);
    if (!g || !P || !player_range_ok(player_base, 0, P->len)) return;
    uint8_t *p = player_bytes(g, player_base, 0, P->len);
    if (!p) return;
    if (P->restore_item && g->super_saved_valid) {
        /* Put back exactly what the player had before Super: shields and a real invincibility/speed-shoes item survive. */
        if (P->o_item) p[P->o_item] = (uint8_t)((p[P->o_item] & ~0x06u) | (g->super_saved_item & 0x06u));
        memcpy(p + P->o_invinc, &g->super_saved_invinc, 2);
        memcpy(p + P->o_speed, &g->super_saved_speed, 2);
    } else {
        uint16_t zero = 0;
        if (P->o_item) p[P->o_item] &= (uint8_t)~0x04u;
        if (P->o_invuln) memcpy(p + P->o_invuln, &zero, 2);
        memcpy(p + P->o_invinc, &zero, 2); memcpy(p + P->o_speed, &zero, 2);
    }
    g->super_saved_valid = 0;
    g->super_sonic_effects_applied = 0; g->super_sonic_player_base = 0;
}
int super_sonic_try_airborne_activation(GBA *g, uint16_t pressed_keys) {
    /* Super activation uses GBA B (bit 1; keyboard Z in this runtime).
       One fresh B press while airborne and with 50+ rings requests Super. */
    if (!g) return 0;
    uint16_t rising = (uint16_t)(pressed_keys & (uint16_t)~g->super_sonic_prev_keys);
    g->super_sonic_prev_keys = pressed_keys;
    if (g->super_sonic_active) return 0;
    const SuperProfile *P = profile(g);
    if (!P) return 0;
    uint16_t rings = 0;
    memcpy(&rings, g->iwram + P->ring_off, 2);
    uint32_t player = super_sonic_find_player(g);
    /* Log every fresh B-button press to expose the failed precondition. */
    if (rising & 0x0002u) {
        if (!player) {
            if (P->id != 1) {
                fprintf(stderr, "[Super Sonic] fresh B-button press; rings=%u; %s: no live player (stage not running or layout mismatch)\n", rings, P->name);
            } else {
            fprintf(stderr, "[Super Sonic] fresh B-button press; rings=%u; locator=no unique candidate; scan=%u id/char=%u coords/move=%u effects=%u task=%u sprite=%u final=%u\n", rings, s_player_scan_stats.scanned, s_player_scan_stats.id_character, s_player_scan_stats.coords_move, s_player_scan_stats.effects_ok, s_player_scan_stats.task_ok, s_player_scan_stats.sprite_ok, s_player_scan_stats.final);
            for (unsigned ci = 0; ci < s_player_candidate_count; ci++) {
                uint32_t co = s_player_candidate_offsets[ci];
                uint8_t *cp = player_bytes(g, co, 0, 0x6C);
                if (!cp) continue;
                int32_t cx, cy; uint32_t cm, ct, body, limbs; uint16_t invt, speedt;
                memcpy(&cx, cp, 4); memcpy(&cy, cp + 4, 4);
                memcpy(&cm, cp + 0x10, 4); memcpy(&ct, cp + 0x60, 4);
                memcpy(&body, cp + 0x64, 4); memcpy(&limbs, cp + 0x68, 4);
                memcpy(&invt, cp + 0x1E, 2); memcpy(&speedt, cp + 0x20, 2);
                fprintf(stderr, "[Super Sonic] candidate #%u base=0x%08X qx=%d(%.2f) qy=%d(%.2f) move=0x%08X id=%d state=%d char=%d effect=0x%02X task=0x%08X body=0x%08X limbs=0x%08X timers(invinc=%u speed=%u)\n",
                    ci + 1, co, cx, (double)cx / 256.0, cy, (double)cy / 256.0, cm,
                    (int8_t)cp[0x3C], (int8_t)cp[0x40],
                    (int8_t)cp[0x59], cp[0x26], ct, body, limbs, invt, speedt);
            }
            }
        } else {
            uint32_t observed_move = 0;
            uint8_t *pp = player_bytes(g, player, 0, P->len);
            if (pp) memcpy(&observed_move, pp + P->o_move, 4);
            fprintf(stderr, "[Super Sonic] fresh B-button press; rings=%u; player=0x%08X; moveState=0x%08X; airborne=%s\n",
                    rings, player, observed_move, (observed_move & P->mv_air) ? "yes" : "no");
        }
    }
    if (P->index_addr && g->iwram[P->index_addr & 0x7FFFu] != 0) return 0; /* partner is being controlled: only the lead can go Super */
    if (rings < 50) return 0;
    if (!player) return 0; /* ambiguous/unknown player state: fail closed */
    uint8_t *pp = player_bytes(g, player, 0, P->len);
    if (!pp) return 0;
    uint32_t move_state = 0;
    memcpy(&move_state, pp + P->o_move, 4);
    if (!(move_state & P->mv_air)) return 0; /* MOVESTATE_IN_AIR (SA1/SA2 0x02, SA3 0x04) */
    if (!(rising & 0x0002u)) return 0; /* fresh B/Z edge, midair only */
    g->super_sonic_active = 1;
    super_sonic_music_stop_request(g);
    g->super_sonic_frames = 0;
    /* Freeze the player's world position for the 28-frame transform. The
       14 source-layout frames remain assets only in this runtime revision;
       no player OAM/tile injection is performed here yet. */
    g->super_sonic_transforming = 1;
    g->super_sonic_transform_frames = 0;
    g->super_sonic_end_countdown = 0;
    memcpy(&g->super_sonic_hold_x, pp + P->o_x, 4);
    memcpy(&g->super_sonic_hold_y, pp + P->o_y, 4);
    /* qSpeedAirX/Y and qSpeedGround: preserve them so the transform is a real motion hold, not just position pinning. */
    memcpy(&g->super_sonic_hold_air_x, pp + P->o_ax, 2);
    memcpy(&g->super_sonic_hold_air_y, pp + P->o_ay, 2);
    memcpy(&g->super_sonic_hold_ground, pp + P->o_gs, 2);
    super_sonic_apply_player_effects(g, player);
    return 1;
}

/* SA1 source-defined stage-goal flag and act-clear character state. The
 * goal flag is raised by the goal-post interaction; CHARSTATE_ACT_CLEAR_B
 * (29) is also entered by boss-clear flows. Keep a 15-frame grace period so
 * the end/boss presentation can begin before Super mode is removed. */
int super_sonic_end_event(uint32_t move_state, uint8_t char_state) {
    return (move_state & 0x08000000u) != 0 || char_state == 29;
}

int super_sonic_tick_end_countdown(int *countdown) {
    if (!countdown || *countdown <= 0) return 0;
    --*countdown;
    return *countdown == 0;
}


/* Run immediately before the game's simulation tick as well as after it.
 * The SA1 collision and interactable code (including spikes and projectiles)
 * consults PLAYER_ITEM_EFFECT__INVINCIBILITY (0x02). Applying it only after
 * gba_run_frame() is too late for collisions occurring during that tick. */
void super_sonic_pre_frame(GBA *g, int enabled) {
    if (!g) return;
    if (!enabled || !g->super_sonic_active) { sa1s_sync(g, 0, 0); sar_sync(g, profile(g), 0); return; }
    {
        const SuperProfile *Q = profile(g);
        int sonic = 0;
        if (Q && Q->id == 1 && g->super_sonic_player_base) {
            uint8_t *qp = player_bytes(g, g->super_sonic_player_base, 0, Q->len);
            sonic = qp && player_character(Q, qp) == 0;
            sa1s_sync(g, sonic && !g->super_sonic_transforming, sonic && g->super_sonic_transforming);
        } else if (Q && Q->id >= 2) {
            uint32_t qb = super_sonic_find_player(g);
            uint8_t *qp = qb ? player_bytes(g, qb, 0, Q->len) : NULL;
            sonic = qp && player_character(Q, qp) == 0;
            sar_sync(g, Q, sonic && !g->super_sonic_transforming);
        }
    }
    /* The stage music manager can re-queue invincibility music after the
       activation-time stop. Re-arm the targeted M4A song-stop every active
       frame so a late/repeated manager request cannot leave song 28 playing.
       The stop trampoline preserves CPU state and touches no player effect
       bits or protection timers. */
    if (!g->super_sonic_music_stop_inflight)
        g->super_sonic_music_stop_pending = 1;
    super_sonic_clear_music_request(g);
    uint32_t player = g->super_sonic_player_base;
    const SuperProfile *P = profile(g);
    if (!P) return;
    if (P->id != 1) player = super_sonic_find_player(g);          /* SA3: follows the controlled character */
    else if (!player || !player_range_ok(player, 0, 0x6C)) player = super_sonic_find_player(g);
    if (!player) return;
    super_sonic_apply_player_effects(g, player);
}

void super_sonic_frame(GBA *g, int enabled) {
    /* The host UI controls this only for Sonic Advance 1. */
    if (!enabled) {
        if (g->super_sonic_active) {
            if (g->super_sonic_player_base) super_sonic_clear_player_effects(g, g->super_sonic_player_base);
            super_sonic_restore_palette(g); g->super_sonic_active = 0; g->super_sonic_frames = 0; g->super_sonic_transforming = 0; g->super_sonic_transform_frames = 0; g->super_sonic_end_countdown = 0;
        }
        g->super_sonic_prev_keys = (uint16_t)((~g->keyinput) & 0x3FFu);
        return;
    }
    uint16_t pressed = (uint16_t)((~g->keyinput) & 0x3FFu);
    const SuperProfile *P = profile(g);
    if (!P) return;
    if (!g->super_sonic_active) {
        super_sonic_try_airborne_activation(g, pressed);
        if (!g->super_sonic_active) return;
    } else {
        g->super_sonic_prev_keys = pressed;
    }
    uint16_t rings = 0; memcpy(&rings, g->iwram + P->ring_off, 2);
    if (rings == 0) {
        if (g->super_sonic_player_base) super_sonic_clear_player_effects(g, g->super_sonic_player_base);
        super_sonic_restore_palette(g); g->super_sonic_active = 0; g->super_sonic_frames = 0; g->super_sonic_transforming = 0; g->super_sonic_transform_frames = 0; g->super_sonic_end_countdown = 0; return;
    }
    uint32_t player = super_sonic_find_player(g);
    /* The Special Stage uses a separate player/task layout. If the ordinary
       SA1 stage player disappears while Super is active, drop all Super state
       immediately rather than carrying it into the Special Stage or a scene. */
    if (!player && g->super_sonic_player_base) {
        super_sonic_clear_player_effects(g, g->super_sonic_player_base);
        super_sonic_restore_palette(g);
        g->super_sonic_active = 0; g->super_sonic_frames = 0;
        g->super_sonic_transforming = 0; g->super_sonic_transform_frames = 0;
        g->super_sonic_end_countdown = 0;
        return;
    }
    if (player) {
        uint8_t *pp = player_bytes(g, player, 0, P->len);
        if (!pp) return;
        uint32_t move_state = 0;
        memcpy(&move_state, pp + P->o_move, 4);
        /* MOVESTATE_DEAD is source-defined (SA1/SA2 0x80, SA3 0x100). Do not keep Super
           effects alive through a pit/death sequence. */
        if (move_state & P->mv_dead) {
            super_sonic_clear_player_effects(g, player);
            super_sonic_restore_palette(g);
            g->super_sonic_active = 0; g->super_sonic_frames = 0;
            g->super_sonic_transforming = 0; g->super_sonic_transform_frames = 0;
            return;
        }
        uint8_t char_state = 0;
        if (P->o_cstate) char_state = (uint8_t)(P->cstate_wide ? (int)(int16_t)(pp[P->o_cstate] | (pp[P->o_cstate + 1] << 8)) : (int)(int8_t)pp[P->o_cstate]);
        if (super_sonic_end_event(move_state, char_state) && g->super_sonic_end_countdown == 0)
            g->super_sonic_end_countdown = 15;
        super_sonic_apply_player_effects(g, player);
        if (g->super_sonic_transforming && g->super_sonic_transform_frames < 28) {
            /* Keep position and all three SA1 movement velocities fixed for
               transform frames 1-28. The game still ticks, so timers, camera,
               and surrounding objects continue normally. */
            memcpy(pp + P->o_x, &g->super_sonic_hold_x, 4);
            memcpy(pp + P->o_y, &g->super_sonic_hold_y, 4);
            memcpy(pp + P->o_ax, &g->super_sonic_hold_air_x, 2);
            memcpy(pp + P->o_ay, &g->super_sonic_hold_air_y, 2);
            memcpy(pp + P->o_gs, &g->super_sonic_hold_ground, 2);
        }
    }
    if (super_sonic_tick_end_countdown(&g->super_sonic_end_countdown)) {
        if (g->super_sonic_player_base) super_sonic_clear_player_effects(g, g->super_sonic_player_base);
        super_sonic_restore_palette(g);
        g->super_sonic_active = 0;
        g->super_sonic_frames = 0;
        g->super_sonic_transforming = 0;
        g->super_sonic_transform_frames = 0;
        g->super_sonic_end_countdown = 0;
        return;
    }
    if (g->super_sonic_transforming) {
        g->super_sonic_transform_frames++;
        if (g->super_sonic_transform_frames >= 29) {
            g->super_sonic_transform_frames = 29;
            g->super_sonic_transforming = 0; /* normal motion resumes on frame 29 */
        }
    }
    g->super_sonic_frames++;
    if (g->super_sonic_frames >= 60) {
        g->super_sonic_frames = 0;
        rings--; memcpy(g->iwram + P->ring_off, &rings, 2);
        if (!rings) {
            if (g->super_sonic_player_base) super_sonic_clear_player_effects(g, g->super_sonic_player_base);
            super_sonic_restore_palette(g); g->super_sonic_active = 0; g->super_sonic_transforming = 0; g->super_sonic_transform_frames = 0; g->super_sonic_end_countdown = 0; return;
        }
    }
    super_sonic_apply_palette(g);
}

/* Debug/test helper (headless): build the SA2/SA3/SP run blocks and write the eight packed 64x64 frames to a file. */
int super_sonic_debug_pack(GBA *g, const char *path) {
    if (g->super_game == 1) { if (!sa1s_build(g)) return 0; FILE *f1 = fopen(path, "wb"); if (!f1) return 0; for (int j = 0; j < 4; j++) fwrite(g->rom + SA1S_T4 + sa1s.run_tile[j] * 32u, 1, 2048, f1); fclose(f1); return 1; }
    const SuperProfile *P = profile(g); const SarCfg *c = sar_cfg(P);
    if (!c || !sar_build(g, c)) return 0;
    FILE *f = fopen(path, "wb"); if (!f) return 0;
    for (int j = 0; j < 8; j++) fwrite(g->rom + (c->T4 & 0x01FFFFFFu) + sar.tile[j] * 32u, 1, 2048, f);
    fclose(f); return 1;
}
