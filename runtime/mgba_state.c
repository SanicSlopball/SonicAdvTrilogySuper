/* Test helper (headless runner only): load an uncompressed mGBA savestate (GBASerializedState, 0x61000 bytes,
 * the zlib-inflated gbAs chunk of a .ss0 file) into the runtime. */
#include "gba.h"
int mgba_state_load(GBA *g, const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    static uint8_t st[0x61000]; size_t n = fread(st, 1, sizeof st, f); fclose(f);
    if (n < 0x61000) return 0;
    memcpy(g->pram, st + 0x800, 0x400); g->pal_ver++; memcpy(g->oam, st + 0xC00, 0x400);
    memcpy(g->vram, st + 0x1000, 0x18000); memcpy(g->iwram, st + 0x19000, 0x8000); memcpy(g->ewram, st + 0x21000, 0x40000);
    const uint8_t *io = st + 0x400;
    memcpy(g->io, io, 0x400);
    for (int b = 0; b < 4; b++) g->dma[b].active = 0;
    for (int i = 0; i < 4; i++) { uint16_t c, ctl; memcpy(&c, io + 0x100 + 4 * i, 2); memcpy(&ctl, io + 0x102 + 4 * i, 2);
        g->tm[i].reload = c; g->tm[i].counter = c; g->tm[i].ctrl = ctl; g->tm[i].enabled = (ctl >> 7) & 1; g->tm[i].prescale_acc = 0; }
    for (uint32_t hw = 0x28; hw < 0x40; hw += 2) { uint16_t v; memcpy(&v, io + hw, 2); io_write(g, hw, v, 2); }
    for (uint32_t hw = 0x60; hw < 0xA0; hw += 2) { uint16_t v; memcpy(&v, io + hw, 2); io_write(g, hw, v, 2); }
    for (int ch = 0; ch < 4; ch++) { uint16_t c; memcpy(&c, io + 0xB0 + 12 * ch + 10, 2);
        if ((c & 0x8000) && ((c >> 12) & 3)) { g->io[0xB0 + 12 * ch + 11] &= 0x7F; io_write(g, 0xB0 + 12 * ch + 10, c, 2); } }
    uint32_t r[16], cpsr, bank[6][7], spsr[6];
    memcpy(r, st + 0x20, 64); memcpy(&cpsr, st + 0x60, 4); memcpy(bank, st + 0x70, sizeof bank); memcpy(spsr, st + 0x118, sizeof spsr);
    static const uint32_t modes[6] = { 0x1F, 0x11, 0x12, 0x13, 0x17, 0x1B };
    for (int i = 1; i < 6; i++) { int bi = modes[i] & 15; g->bank13[bi] = bank[i][0]; g->bank14[bi] = bank[i][1]; g->spsr[bi] = spsr[i]; }
    for (int i = 0; i < 15; i++) g->r[i] = r[i];
    uint32_t m = cpsr & 0x1F; if (m == 0x10) m = 0x1F;
    if (m != 0x1F) { g->bank13[0] = bank[0][0]; g->bank14[0] = bank[0][1]; }
    g->mode = m;
    g->N = cpsr >> 31; g->Z = (cpsr >> 30) & 1; g->C = (cpsr >> 29) & 1; g->V = (cpsr >> 28) & 1;
    g->I = (cpsr >> 7) & 1; g->F = (cpsr >> 6) & 1; g->T = (cpsr >> 5) & 1;
    g->r[15] = r[15] - (g->T ? 2 : 4);   /* mGBA keeps PC = next instruction + one fetch */
    g->halted = 0; g->vcount = io[IO_VCOUNT]; g->in_hblank = 0; g->line_start = g->cycles; sched_recalc(g);
    return 1;
}
