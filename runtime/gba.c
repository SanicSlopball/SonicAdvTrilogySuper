#include "gba.h"

void gba_init(GBA *g, uint8_t *rom, uint32_t size) {
    memset(g, 0, sizeof *g);
    g->rom = rom; g->rom_size = size;
    memset(g->flash, 0xFF, sizeof g->flash);
    /* BIOS stub: IRQ vector at 0x18 -> 0x128 trampoline that calls the user handler at [0x03FFFFFC] */
    uint32_t *b = (uint32_t *)g->bios;
    b[0x18 / 4] = 0xEA000042;               /* b 0x128 */
    uint32_t tramp[] = { 0xE92D500F, 0xE3A00301, 0xE28FE000, 0xE510F004, 0xE8BD500F, 0xE25EF004 };
    memcpy(g->bios + 0x128, tramp, sizeof tramp);
    /* post-BIOS state */
    g->mode = 0x13; g->bank13[3] = 0x03007FE0; g->r[13] = 0x03007FE0;
    cpu_set_mode(g, 0x12); g->r[13] = 0x03007FA0;
    cpu_set_mode(g, 0x1F); g->r[13] = 0x03007F00; g->bank13[0] = 0x03007F00;
    g->T = 0; g->I = 0; g->F = 1;
    g->r[15] = ROM_BASE;
    g->bios_open_bus = 0xE129F000;   /* build 51: BIOS open bus after startup */
    g->keyinput = 0x3FF;
    g->io[IO_DISPCNT] = 0x80;
    g->io[0x128] = 0x04; g->io[0x135] = 0x80; /* SIOCNT=0x0004, RCNT=0x8000 as left by BIOS */
    g->io[0x88] = 0x00; g->io[0x89] = 0x02; /* SOUNDBIAS = 0x200 */
    g->screen_w = 240; g->screen_h = 160;
    g->vcount = 0; g->line_start = 0; g->in_hblank = 0; g->sched_next = 960;
}

void gba_set_keys(GBA *g, uint32_t pressed) { g->keyinput = (~pressed) & 0x3FF; }

void gba_run_frame(GBA *g) {
    g->frame_done = 0;
    while (!g->frame_done) {
        if (g->halted) {
            uint16_t ie, iff; memcpy(&ie, g->io + IO_IE, 2); memcpy(&iff, g->io + IO_IF, 2);
            if (ie & iff) g->halted = 0;
            else { g->cycles = g->sched_next; sched_service(g); continue; }
        }
        if (g->cycles >= g->sched_next) { sched_service(g); continue; }
        g->next_event = g->sched_next;
        /* Run ROM-address hooks at the shared dispatch boundary, not only in
           cpu_step(). A generated-code build can enter rec_run() directly and
           otherwise skip interpreter-only song/tempo/render hooks. Keep the
           cpu_step() copies as a fallback for instructions reached from inside
           interpreted blocks. */
        if (__builtin_expect(SUPER_HOOKS_ARMED(g), 0)) {
            if (super_sonic_music_stop_step(g)) continue;
            uint32_t hook_pc = g->r[15] & ~1u;
            if (super_sonic_audio_intercept(g, hook_pc)) continue;
            if (super_sonic_render_intercept(g, hook_pc)) continue;
        }
        if (rec_is_code(g->r[15], g->T)) rec_run(g); else interp_run(g);
    }
}
