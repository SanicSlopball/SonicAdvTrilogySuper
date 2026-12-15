#include "gba.h"
#include <assert.h>
int main(void) {
    /* Goal-post flag or act-clear state starts a 15-frame delayed deactivation. */
    assert(super_sonic_end_event(0x08000000u, 0));
    assert(super_sonic_end_event(0, 29));
    assert(!super_sonic_end_event(0, 1));
    {
        int countdown = 15;
        for (int i = 0; i < 14; i++) assert(!super_sonic_tick_end_countdown(&countdown));
        assert(countdown == 1);
        assert(super_sonic_tick_end_countdown(&countdown));
        assert(countdown == 0);
        assert(!super_sonic_tick_end_countdown(&countdown));
    }
    /* Character palette transforms are pure RGB555 operations and preserve unrelated colors. */
    {
        uint16_t blue = (26u << 10) | (3u << 5) | 2u;
        uint16_t orange = 24u | (13u << 5) | (2u << 10);
        uint16_t redpink = 26u | (5u << 5) | (12u << 10);
        uint16_t black = 0;
        uint16_t sonic_gold = super_character_palette_color(0, 0, blue);
        uint16_t tails_gold = super_character_base_color(1, 0, orange);          /* the recolour alone (build 58 pulses it on top) */
        uint16_t knuckles_pink = super_character_base_color(2, 0, redpink);
        uint16_t knuckles_white = super_character_base_color(2, 8, redpink);
        uint16_t amy_pink = super_character_base_color(3, 0, redpink);
        uint16_t amy_white = super_character_base_color(3, 8, redpink);
        assert(sonic_gold != blue); /* Sonic -> gold */
        assert(tails_gold != orange); /* Tails -> solar gold */
        assert(((tails_gold >> 5) & 31) >= 18); /* yellow rather than orange */
        assert(knuckles_pink != redpink); /* Knuckles pink phase */
        assert(knuckles_white == knuckles_pink); /* static reference crimson-magenta */
        (void)amy_white;
        assert(amy_pink != redpink); /* Amy's pink fur changes */
        assert(amy_pink != knuckles_pink); /* distinct from Knuckles */
        {   /* build 50: Amy's real pink ramp (identical in SA1/SA2/SA3) takes Super Sonic's gold ramp, ordered dark -> bright;
               her red dress and skin stay. */
            uint16_t sh = super_character_base_color(3, 0, 23u | (4u << 5) | (10u << 10));
            uint16_t md = super_character_base_color(3, 0, 29u | (8u << 5) | (19u << 10));
            uint16_t hi = super_character_base_color(3, 0, 31u | (19u << 5) | (23u << 10));
            assert(sh == super_character_palette_color(0, 0, 12u << 10));   /* = Sonic's dark gold (25,12,0) */
            assert(md == super_character_palette_color(0, 0, 19u << 10));   /* = Sonic's mid gold (31,23,0) */
            assert(hi == super_character_palette_color(0, 0, 29u << 10));   /* = Sonic's bright gold (31,31,0) */
            assert(((sh >> 10) & 31) == 0 && ((md >> 10) & 31) == 0);      /* no pink (blue) left */
            assert(((sh >> 5) & 31) < ((md >> 5) & 31) && ((md >> 5) & 31) < ((hi >> 5) & 31));
            assert(super_character_palette_color(3, 0, 31u) == 31u);                         /* red dress (31,0,0) stays */
            assert(super_character_palette_color(3, 0, 21u) == 21u);                         /* dark red (21,0,0) stays */
            assert(super_character_palette_color(3, 0, 31u | (21u << 5) | (10u << 10)) == (31u | (21u << 5) | (10u << 10)));   /* skin stays */
        }
        assert(super_character_palette_color(1, 0, black) == black); /* preserve outlines */
        assert(super_character_palette_color(0, 0, black) == black); /* preserve outlines */
        assert(super_character_palette_color(1, 0, blue) == blue); /* preserve non-fur blue details */
        assert(super_character_palette_color(4, 0, orange) == orange); /* Cream's orange dress/shoes stay */
        assert(super_character_palette_color(4, 0, 0x5F9Fu) != 0x5F9Fu); /* Cream fur ramp -> gold */
        assert(super_character_palette_color(4, 0, 0x7FB7u) == 0x7FB7u); /* Cheese stays blue */
        {   /* build 58: Tails, Knuckles, Amy and Cream pulse once a second between a mid and a bright tone */
            struct { int ch; uint16_t c; } fur[4] = { {1, orange}, {2, redpink}, {3, 29u | (8u << 5) | (19u << 10)}, {4, 0x5F9Fu} };
            for (int i = 0; i < 4; i++) {
                int ch = fur[i].ch; uint16_t c = fur[i].c;
                uint16_t base = super_character_base_color(ch, 0, c);
                uint16_t mid = super_character_palette_color(ch, 0, c), bright = super_character_palette_color(ch, 30, c);
                #define SUM(x) (((x) & 31) + (((x) >> 5) & 31) + (((x) >> 10) & 31))
                assert(SUM(bright) > SUM(base));            /* the bright tone is brighter than the recolour */
                assert(SUM(mid) < SUM(base));               /* and the mid tone darker */
                assert(SUM(bright) > SUM(mid) + 6);         /* a pulse you can see */
                /* the pulse rises to frame 30 and falls back (once a second), and is the same each second */
                unsigned prev = SUM(mid), top = prev;
                for (int f = 1; f <= 30; f++) { unsigned cur = SUM(super_character_palette_color(ch, f, c)); assert(cur + 1 >= prev); prev = cur; top = cur; }
                assert(top == SUM(bright));
                for (int f = 31; f < 60; f++) { unsigned cur = SUM(super_character_palette_color(ch, f, c)); assert(cur <= prev + 1); prev = cur; }
                assert(super_character_palette_color(ch, 59, c) != bright);
                assert(super_character_palette_color(ch, 60, c) == mid);   /* frame 60 = frame 0 */
                assert(super_character_palette_color(ch, 0, c) == mid);    /* cached lookups agree */
                #undef SUM
            }
            /* what is not fur does not pulse, and Sonic is untouched */
            assert(super_character_palette_color(1, 12, black) == black);
            assert(super_character_palette_color(1, 30, blue) == blue);
            assert(super_character_palette_color(4, 30, 0x7FB7u) == 0x7FB7u);
            assert(super_character_palette_color(3, 30, 31u) == 31u);
            assert(super_character_palette_color(0, 12, blue) == super_character_base_color(0, 12, blue));
        }
    }
    /* Audio hooks match the supplied Europe ROM API signatures and are scoped to mod Super state. */
    {
        GBA audio; memset(&audio, 0, sizeof audio);
        audio.rom_size = 0xA0000u;
        audio.rom = (uint8_t *)calloc(audio.rom_size, 1);
        assert(audio.rom != NULL);
        {
            static const uint8_t song_sig[] = { 0x00, 0xB5, 0x00, 0x04, 0x07, 0x4A, 0x08, 0x49 };
            static const uint8_t tempo_sig[] = { 0x10, 0xB5, 0x02, 0x1C, 0x09, 0x04, 0x09, 0x0C };
            static const uint8_t stop_sig[] = { 0x00, 0xB5, 0x00, 0x04, 0x09, 0x4A, 0x0A, 0x49 };
            static const uint8_t stop_body_sig[] = { 0x10, 0x1C, 0x00, 0xF0, 0x93, 0xFB, 0x01, 0xBC, 0x00, 0x47, 0x00, 0x00 };
            static const uint8_t draw_sig[] = {
                0x80, 0x20, 0x40, 0x03, 0x01, 0x40, 0x00, 0x29,
                0x0C, 0xD1, 0x1C, 0x23, 0xE0, 0x5E, 0x00, 0x28,
                0x05, 0xD0
            };
            memcpy(audio.rom + (0x08097ADCu - ROM_BASE), song_sig, sizeof song_sig);
            memcpy(audio.rom + (0x08098A5Cu - ROM_BASE), tempo_sig, sizeof tempo_sig);
            memcpy(audio.rom + (0x08097BA8u - ROM_BASE), stop_sig, sizeof stop_sig);
            memcpy(audio.rom + (0x08097BC8u - ROM_BASE), stop_body_sig, sizeof stop_body_sig);
            memcpy(audio.rom + (0x08046860u - ROM_BASE), draw_sig, sizeof draw_sig);
        }
        audio.super_sonic_active = 1; audio.T = 1;
        audio.r[15] = 0x08097ADCu; audio.r[0] = 28; audio.r[14] = 0x080456D7u;
        assert(super_sonic_audio_intercept(&audio, audio.r[15]) == 1);
        assert(audio.r[15] == 0x080456D6u && audio.T == 1 && audio.cycles == 3);
        /* The shared dispatch boundary normalizes Thumb-tagged PCs too. */
        audio.r[15] = 0x08097ADDu; audio.r[0] = 28u; audio.r[14] = 0x080456D7u;
        assert(super_sonic_audio_intercept(&audio, audio.r[15]) == 1);
        assert(audio.r[15] == 0x080456D6u && audio.cycles == 6);
        audio.r[15] = 0x08098A5Cu; audio.r[1] = 0x200u;
        assert(super_sonic_audio_intercept(&audio, audio.r[15]) == 0);
        assert(audio.r[1] == 0x100u); /* speed-up flag/gameplay is untouched */
        audio.super_sonic_active = 0; audio.r[1] = 0x200u;
        assert(super_sonic_audio_intercept(&audio, audio.r[15]) == 0);
        assert(audio.r[1] == 0x200u); /* normal game behavior outside Super */

        /* Existing song 28 is stopped once via the actual ROM M4A stop routine,
           then the interrupted CPU context is restored exactly. */
        audio.super_sonic_active = 1; audio.r[15] = 0x08012344u; audio.r[14] = 0x08023457u;
        audio.r[0] = 0x1234u; audio.r[1] = 0x5678u; audio.T = 0;
        audio.N = 1; audio.Z = 0; audio.C = 1; audio.V = 1; audio.mode = 0x1F;
        super_sonic_music_stop_request(&audio);
        assert(super_sonic_music_stop_step(&audio) == 1);
        assert(audio.r[15] == 0x08097BA8u && audio.r[0] == 28u && audio.T == 1);
        assert(audio.super_sonic_music_stop_inflight && !audio.super_sonic_music_stop_pending);
        audio.r[15] = 0x0FFFFFF0u; audio.r[0] = 999u; audio.N = 0; audio.mode = 0;
        assert(super_sonic_music_stop_step(&audio) == 1);
        assert(audio.r[15] == 0x08012344u && audio.r[14] == 0x08023457u);
        assert(audio.r[0] == 0x1234u && audio.r[1] == 0x5678u && audio.T == 0);
        assert(audio.N == 1 && audio.Z == 0 && audio.C == 1 && audio.V == 1 && audio.mode == 0x1F);
        assert(!audio.super_sonic_music_stop_inflight);

        /* The pending monitor/music-manager request is cleared, not the player effect. */
        audio.iwram[0x5042] = 0x10;
        audio.super_sonic_player_base = 0x03001000u;
        audio.iwram[0x1000 + 0x26] = 0x02; /* invincibility/contact-destroy already active */
        audio.super_sonic_music_stop_pending = 0;
        audio.super_sonic_music_stop_inflight = 0;
        super_sonic_pre_frame(&audio, 1);
        assert(audio.super_sonic_music_stop_pending == 1); /* re-arm targeted stop each active frame */
        assert(audio.iwram[0x5042] == 0);
        assert((audio.iwram[0x1000 + 0x26] & 0x02) != 0); /* music flag clear did not disable protection */
        assert((audio.iwram[0x1000 + 0x26] & 0x04) != 0); /* speed-up gameplay remains */

        /* Render hook bypasses only the timer-based blink check for the live player. */
        audio.super_sonic_active = 1; audio.super_sonic_player_base = 0x03001000u;
        audio.T = 1; audio.r[4] = audio.super_sonic_player_base;
        audio.r[15] = 0x0804686Cu; audio.cycles = 0;
        uint16_t invuln_timer = 0x7FFF, invinc_timer = 0x7FFE;
        memcpy(audio.iwram + 0x1000 + 0x1C, &invuln_timer, 2);
        memcpy(audio.iwram + 0x1000 + 0x1E, &invinc_timer, 2);
        assert(super_sonic_render_intercept(&audio, audio.r[15]) == 1);
        assert(audio.r[15] == 0x0804687Eu && audio.cycles == 2);
        uint16_t timer_check;
        memcpy(&timer_check, audio.iwram + 0x1000 + 0x1C, 2); assert(timer_check == invuln_timer);
        memcpy(&timer_check, audio.iwram + 0x1000 + 0x1E, 2); assert(timer_check == invinc_timer);
        audio.r[4] = 0x03002000u; audio.r[15] = 0x0804686Cu;
        assert(super_sonic_render_intercept(&audio, audio.r[15]) == 0); /* not the player */
        audio.super_sonic_active = 0; audio.r[4] = audio.super_sonic_player_base;
        assert(super_sonic_render_intercept(&audio, 0x0804686Cu) == 0); /* normal blink remains */
        free(audio.rom);
    }

    GBA g; memset(&g, 0, sizeof g);
    /* Optional audio-path trace is strictly scoped to reads overlapping itemEffect. */
    g.super_sonic_audio_trace = 1; g.super_sonic_active = 1;
    g.super_sonic_player_base = 0x03001000u; g.r[15] = 0x08000104u;
    (void)rd8(&g, 0x03001026u);
    assert(g.super_sonic_effect_read_pc_count == 1);
    (void)rd8(&g, 0x03001025u);
    assert(g.super_sonic_effect_read_pc_count == 1);
    /* Sound-write tracing deduplicates by ROM PC + register and is opt-in. */
    g.r[15] = 0x08000204u;
    super_sonic_trace_sound_write(&g, 0x080u, 0x1234u, 2);
    super_sonic_trace_sound_write(&g, 0x080u, 0x5678u, 2);
    assert(g.super_sonic_sound_write_count == 1);
    assert(g.super_sonic_sound_write_hits[0] == 2);
    assert(g.super_sonic_sound_write_last_values[0] == 0x5678u);
    super_sonic_trace_sound_write(&g, 0x0A0u, 0xFFFFFFFFu, 4); /* FIFO excluded */
    assert(g.super_sonic_sound_write_count == 1);
    g.super_sonic_audio_trace = 0; g.super_sonic_active = 0; g.super_sonic_player_base = 0;
    /* Super state must never consume or rewrite the emulator's live input register. */
    g.keyinput = (uint16_t)(~0x0003u) & 0x03FFu; /* A and B both held */
    uint16_t input_before = g.keyinput;
    uint16_t rings = 50, blue = (26u << 10) | (3u << 5) | 2u;
    memcpy(g.iwram + 0x4FEC, &rings, 2);
    memcpy(g.pram + 0x200 + 2 * 32 + 2, &blue, 2);
    uint16_t a0 = 0, a2 = (2u << 12);
    memcpy(g.oam, &a0, 2); memcpy(g.oam + 4, &a2, 2);
    g.super_sonic_active = 1;
    for (int i = 0; i < 59; i++) super_sonic_frame(&g, 1);
    assert(g.keyinput == input_before);
    memcpy(&rings, g.iwram + 0x4FEC, 2); assert(rings == 50);
    /* A still-used current bank stays stable even if another matching bank
       suddenly has more OAM users; once the current bank is unused, it must
       be abandoned for the still-used matching bank. */
    memcpy(g.pram + 0x200 + 3 * 32 + 2, &blue, 2);
    for (int n = 1; n <= 8; n++) {
        uint16_t other_a2 = (uint16_t)(3u << 12);
        memcpy(g.oam + n * 8, &a0, 2);
        memcpy(g.oam + n * 8 + 4, &other_a2, 2);
    }
    super_sonic_frame(&g, 1);
    assert(g.super_sonic_palette_bank == 2);
    uint16_t hidden = 0x0200;
    memcpy(g.oam, &hidden, 2);
    super_sonic_frame(&g, 1);
    assert(g.super_sonic_palette_bank == 3);
    /* Restore the original test sprite/bank for the color-lookup assertions. */
    memcpy(g.oam, &a0, 2);
    memcpy(g.oam + 4, &a2, 2);
    for (int n = 1; n <= 8; n++) memcpy(g.oam + n * 8, &hidden, 2);
    super_sonic_frame(&g, 1);
    assert(g.super_sonic_palette_bank == 2);
    /* Palette RAM stays untouched; the PPU color lookup substitutes gold. */
    uint16_t still_blue; memcpy(&still_blue, g.pram + 0x200 + 2 * 32 + 2, 2); assert(still_blue == blue);
    g.super_sonic_frames = 8;
    uint16_t gold = super_sonic_palette_color(&g, 256 + 2 * 16 + 1, blue);
    assert(gold != blue);
    uint16_t first_gold = gold;
    g.super_sonic_frames = 0;
    gold = super_sonic_palette_color(&g, 256 + 2 * 16 + 1, blue);
    assert(gold != first_gold && gold != blue);
    /* Dark blue shadow pixels are recolored, but true black outlines stay black. */
    uint16_t dark_blue = (10u << 10) | (2u << 5) | 1u;
    uint16_t dark_gold = super_sonic_palette_color(&g, 256 + 2 * 16 + 1, dark_blue);
    assert(dark_gold != dark_blue);
    uint16_t black = 0;
    assert(super_sonic_palette_color(&g, 256 + 2 * 16 + 1, black) == black);
    super_sonic_restore_palette(&g);
    assert(super_sonic_palette_color(&g, 256 + 2 * 16 + 1, blue) == blue);
    rings = 50; memcpy(g.iwram + 0x4FEC, &rings, 2);
    g.super_sonic_frames = 59;
    super_sonic_frame(&g, 1);
    memcpy(&rings, g.iwram + 0x4FEC, 2); assert(rings == 49);
    /* Zero rings automatically clears the experimental state. */
    rings = 0; memcpy(g.iwram + 0x4FEC, &rings, 2); super_sonic_frame(&g, 1);
    assert(!g.super_sonic_active);
    /* Locator: a single source-layout-shaped candidate is accepted; ambiguity fails closed. */
    memset(g.ewram, 0, sizeof g.ewram);
    uint32_t off = 0x2000, wx = 0x10000, wy = 0x20000, move = 0, task = 0x02001000, body = 0x02003000, limbs = 0;
    memcpy(g.ewram + off, &wx, 4); memcpy(g.ewram + off + 4, &wy, 4); memcpy(g.ewram + off + 0x10, &move, 4);
    g.ewram[off + 0x3C] = 0; g.ewram[off + 0x40] = 1; g.ewram[off + 0x59] = 0; memcpy(g.ewram + off + 0x60, &task, 4); memcpy(g.ewram + off + 0x64, &body, 4); memcpy(g.ewram + off + 0x68, &limbs, 4);
    assert(super_sonic_find_player(&g) == 0x02002000u);
    /* The real SA1 global player can live in IWRAM; the locator must scan it too. */
    memset(g.ewram, 0, sizeof g.ewram);
    uint32_t ioff = 0x1000;
    memcpy(g.iwram + ioff, &wx, 4); memcpy(g.iwram + ioff + 4, &wy, 4); memcpy(g.iwram + ioff + 0x10, &move, 4);
    g.iwram[ioff + 0x3C] = 0; g.iwram[ioff + 0x40] = 1; g.iwram[ioff + 0x59] = 0;
    memcpy(g.iwram + ioff + 0x60, &task, 4); memcpy(g.iwram + ioff + 0x64, &body, 4); memcpy(g.iwram + ioff + 0x68, &limbs, 4);
    assert(super_sonic_find_player(&g) == 0x03001000u);
    /* The source-derived SA1 global player address wins over decoy candidates. */
    memset(g.iwram + ioff, 0, 0x6C);
    {
        uint32_t goff = 0x5A20, gx = 0x30000, gy = 0x40000, gm = 2;
        uint32_t gt = 0x03001000, gb = 0x02003000, gl = 0x02003100;
        memcpy(g.iwram + goff, &gx, 4); memcpy(g.iwram + goff + 4, &gy, 4);
        memcpy(g.iwram + goff + 0x10, &gm, 4);
        g.iwram[goff + 0x3C] = 0; g.iwram[goff + 0x40] = 1; g.iwram[goff + 0x59] = 0;
        memcpy(g.iwram + goff + 0x60, &gt, 4); memcpy(g.iwram + goff + 0x64, &gb, 4); memcpy(g.iwram + goff + 0x68, &gl, 4);
        assert(super_sonic_find_player(&g) == 0x03005A20u);
        /* every real SA1 moveState bit 24-30 (grind rail 0x01000000, boost, goal, scripted...) keeps the player "live" */
        static const uint32_t rail_states[] = { 0x01000000u, 0x01000002u, 0x02000000u, 0x08000000u, 0x40000000u, 0x7F000000u };
        for (unsigned k = 0; k < sizeof rail_states / sizeof *rail_states; k++) {
            memcpy(g.iwram + goff + 0x10, &rail_states[k], 4);
            assert(super_sonic_find_player(&g) == 0x03005A20u);
        }
    }
    memset(g.iwram + ioff, 0, 0x6C);
    memset(g.iwram + 0x5A20, 0, 0x6C);
    /* Restore the EWRAM candidate before the ambiguity test. */
    memcpy(g.ewram + off, &wx, 4); memcpy(g.ewram + off + 4, &wy, 4); memcpy(g.ewram + off + 0x10, &move, 4);
    g.ewram[off + 0x3C] = 0; g.ewram[off + 0x40] = 1; g.ewram[off + 0x59] = 0;
    memcpy(g.ewram + off + 0x60, &task, 4); memcpy(g.ewram + off + 0x64, &body, 4); memcpy(g.ewram + off + 0x68, &limbs, 4);
    uint32_t off2 = 0x3000;
    memcpy(g.ewram + off2, &wx, 4); memcpy(g.ewram + off2 + 4, &wy, 4); memcpy(g.ewram + off2 + 0x10, &move, 4);
    g.ewram[off2 + 0x3C] = 0; g.ewram[off2 + 0x40] = 1; g.ewram[off2 + 0x59] = 0; memcpy(g.ewram + off2 + 0x60, &task, 4); memcpy(g.ewram + off2 + 0x64, &body, 4); memcpy(g.ewram + off2 + 0x68, &limbs, 4);
    assert(super_sonic_find_player(&g) == 0);
    /* Activation requires 50 rings, a unique player, airborne state, and a fresh jump-button edge. */
    memset(&g, 0, sizeof g);
    rings = 49; memcpy(g.iwram + 0x4FEC, &rings, 2);
    off = 0x2000; wx = 0x10000; wy = 0x20000; move = 0x00000002u; task = 0x02001000; body = 0x02003000; limbs = 0;
    memcpy(g.ewram + off, &wx, 4); memcpy(g.ewram + off + 4, &wy, 4); memcpy(g.ewram + off + 0x10, &move, 4);
    g.ewram[off + 0x3C] = 0; g.ewram[off + 0x40] = 1; g.ewram[off + 0x59] = 0; memcpy(g.ewram + off + 0x60, &task, 4); memcpy(g.ewram + off + 0x64, &body, 4); memcpy(g.ewram + off + 0x68, &limbs, 4);
    assert(!super_sonic_try_airborne_activation(&g, 0x0002)); /* B while airborne but insufficient rings */
    rings = 50; memcpy(g.iwram + 0x4FEC, &rings, 2);
    assert(!super_sonic_try_airborne_activation(&g, 0x0000)); /* release B */
    assert(super_sonic_try_airborne_activation(&g, 0x0002)); /* one fresh B press while airborne */
    assert(g.super_sonic_active);
    g.super_sonic_active = 0; g.super_sonic_prev_keys = 0;
    move = 0; memcpy(g.ewram + off + 0x10, &move, 4);
    assert(!super_sonic_try_airborne_activation(&g, 0x0002)); /* B while grounded */
    move = 0x00000002u; memcpy(g.ewram + off + 0x10, &move, 4);
    assert(!super_sonic_try_airborne_activation(&g, 0x0002)); /* held B has no fresh edge */
    assert(!g.super_sonic_active);
    assert(!super_sonic_try_airborne_activation(&g, 0x0000)); /* release alone is not activation */
    assert(super_sonic_try_airborne_activation(&g, 0x0002)); /* fresh B/Z press activates */
    assert(g.super_sonic_active);
    /* Transform hold preserves SA1 air/ground velocities as well as position. */
    {
        unsigned poff = 0x2000;
        int32_t px = 0x123400, py = 0x234500;
        int16_t vx = 0x120, vy = -0x80, vg = 0x40;
        memcpy(g.ewram + poff, &px, 4); memcpy(g.ewram + poff + 4, &py, 4);
        memcpy(g.ewram + poff + 8, &vx, 2); memcpy(g.ewram + poff + 10, &vy, 2); memcpy(g.ewram + poff + 12, &vg, 2);
        g.super_sonic_hold_x = px; g.super_sonic_hold_y = py;
        g.super_sonic_hold_air_x = vx; g.super_sonic_hold_air_y = vy; g.super_sonic_hold_ground = vg;
        g.super_sonic_transforming = 1; g.super_sonic_transform_frames = 0;
        int32_t movedx = px + 0x200, movedy = py + 0x100;
        int16_t movedv = 0x222;
        memcpy(g.ewram + poff, &movedx, 4); memcpy(g.ewram + poff + 4, &movedy, 4);
        memcpy(g.ewram + poff + 8, &movedv, 2); memcpy(g.ewram + poff + 10, &movedv, 2); memcpy(g.ewram + poff + 12, &movedv, 2);
        super_sonic_frame(&g, 1);
        int32_t gotx, goty; int16_t gotvx, gotvy, gotvg;
        memcpy(&gotx, g.ewram + poff, 4); memcpy(&goty, g.ewram + poff + 4, 4);
        memcpy(&gotvx, g.ewram + poff + 8, 2); memcpy(&gotvy, g.ewram + poff + 10, 2); memcpy(&gotvg, g.ewram + poff + 12, 2);
        assert(gotx == px && goty == py && gotvx == vx && gotvy == vy && gotvg == vg);
    }
    /* Transformation hold is 28 game frames; normal motion resumes on frame 29. */
    g.super_sonic_transforming = 1;
    g.super_sonic_transform_frames = 0;
    for (int i = 0; i < 28; i++) {
        super_sonic_frame(&g, 1);
        assert(g.super_sonic_transforming);
        assert(g.super_sonic_transform_frames == i + 1);
    }
    super_sonic_frame(&g, 1);
    assert(!g.super_sonic_transforming);
    assert(g.super_sonic_transform_frames == 29);
    /* Super keeps contact-destroy and speed effect bits AND both signed damage-guard
       timers positive. 0xFFFF would be -1 in the game’s s16 timer fields and fail
       Coll_DamagePlayer’s > 0 checks; 0x7FFF is a valid positive keepalive. */
    memset(&g, 0, sizeof g);
    g.super_sonic_active = 1;
    {
        uint32_t base = 0x02002000u;
        uint16_t timer;
        assert(super_sonic_apply_player_effects(&g, base));
        memcpy(&timer, g.ewram + (base - 0x02000000u) + 0x1C, 2);
        assert(timer == 0x7FFFu && (int16_t)timer > 0);
        memcpy(&timer, g.ewram + (base - 0x02000000u) + 0x1E, 2);
        assert(timer == 0x7FFFu && (int16_t)timer > 0);
        memcpy(&timer, g.ewram + (base - 0x02000000u) + 0x20, 2);
        assert(timer == 1200);
        assert((g.ewram[(base - 0x02000000u) + 0x26] & 0x02u) != 0);
        assert((g.ewram[(base - 0x02000000u) + 0x26] & 0x04u) != 0);
        /* The pre-frame hook must restore invincibility before game collision
           code executes, not only after gba_run_frame has already run. */
        g.ewram[(base - 0x02000000u) + 0x26] &= (uint8_t)~0x02u;
        g.super_sonic_player_base = base;
        super_sonic_pre_frame(&g, 1);
        assert((g.ewram[(base - 0x02000000u) + 0x26] & 0x02u) != 0);
        super_sonic_clear_player_effects(&g, base);
        memcpy(&timer, g.ewram + (base - 0x02000000u) + 0x1C, 2);
        assert(timer == 0);
        memcpy(&timer, g.ewram + (base - 0x02000000u) + 0x1E, 2);
        assert(timer == 0);
    }
    return 0;
}
