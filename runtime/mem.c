/* Bus slow paths, IO registers, DMA, timers, flash save, scheduler. */
#include "gba.h"

static inline uint16_t io16(GBA *g, uint32_t o) { uint16_t v; memcpy(&v, g->io + o, 2); return v; }
static inline uint32_t io32(GBA *g, uint32_t o) { uint32_t v; memcpy(&v, g->io + o, 4); return v; }
static inline void set16(GBA *g, uint32_t o, uint16_t v) { memcpy(g->io + o, &v, 2); }

static void raise_irq(GBA *g, uint16_t bits) { set16(g, IO_IF, io16(g, IO_IF) | bits); }
static void timers_sync(GBA *g);

/* ---------------- flash ---------------- */
int dbg_flash_log = 0;
static uint32_t flash_read(GBA *g, uint32_t off) {
    off &= 0xFFFF;
    if (dbg_flash_log) fprintf(stderr, "  FLASH R %04X pc=%08X\n", off, g->r[15]);
    if (g->flash_id_mode) { if (off == 0) return 0x32; if (off == 1) return 0x1B; }
    return g->flash[g->flash_bank * 0x10000 + off];
}
static void flash_write(GBA *g, uint32_t off, uint32_t v) {
    off &= 0xFFFF; v &= 0xFF;
    if (dbg_flash_log) fprintf(stderr, "  FLASH W %04X=%02X pc=%08X\n", off, v, g->r[15]);
    if (g->flash_prog) {
        g->flash[g->flash_bank * 0x10000 + off] &= v; g->flash_prog = 0; g->save_dirty = 1; g->flash_state = 0; return;
    }
    switch (g->flash_state) {
    case 0: if (off == 0x5555 && v == 0xAA) g->flash_state = 1; else if (v == 0xF0) g->flash_id_mode = 0; return;
    case 1: g->flash_state = (off == 0x2AAA && v == 0x55) ? 2 : 0; return;
    default:
        g->flash_state = 0;
        if (g->flash_erase_armed) {
            if (off == 0x5555 && v == 0x10) { memset(g->flash + g->flash_bank * 0x10000, 0xFF, 0x10000); g->save_dirty = 1; }
            else if (v == 0x30) { memset(g->flash + g->flash_bank * 0x10000 + (off & 0xF000), 0xFF, 0x1000); g->save_dirty = 1; }
            g->flash_erase_armed = 0; return;
        }
        if (off == 0x5555) {
            switch (v) {
            case 0x90: g->flash_id_mode = 1; break;
            case 0xF0: g->flash_id_mode = 0; break;
            case 0x80: g->flash_erase_armed = 1; break;
            case 0xA0: g->flash_prog = 1; break;
            case 0xB0: break;
            }
        }
    }
}
void flash_load(GBA *g, const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return;
    size_t n = fread(g->flash, 1, sizeof g->flash, f); (void)n; fclose(f);
}
void flash_save(GBA *g, const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) return;
    fwrite(g->flash, 1, 0x10000, f); fclose(f); g->save_dirty = 0;
}

/* ---------------- IO read ---------------- */
static uint32_t io_read16(GBA *g, uint32_t o) {
    switch (o) {
    case IO_DISPSTAT: {
        uint32_t v = io16(g, o) & 0xFFF8;
        if (g->vcount >= 160 && g->vcount <= 226) v |= 1;
        if (g->in_hblank) v |= 2;
        if (g->vcount == (v >> 8)) v |= 4;
        return v; }
    case IO_VCOUNT: return g->vcount;
    case IO_KEYINPUT: return g->keyinput & 0x3FF;
    case 0x128: return (io16(g, o) & ~0x0008u) | 0x0004u; /* SIOCNT: no cable -> SI terminal high, SD low */
    case 0x100: case 0x104: case 0x108: case 0x10C:
        timers_sync(g); return g->tm[(o - 0x100) >> 2].counter;
    case 0x102: case 0x106: case 0x10A: case 0x10E:
        return g->tm[(o - 0x102) >> 2].ctrl;
    default:
        if (o >= 0xB0 && o < 0xE0) { int r = (o - 0xB0) % 12; return r == 10 ? io16(g, o) : 0; }
        if (o >= 0x400) return 0;
        return io16(g, o);
    }
}

/* ---------------- DMA ---------------- */
static void dma_run(GBA *g, int ch, int sound) {
    Dma *d = &g->dma[ch];
    uint32_t base = IO_DMA0 + 12 * ch;
    uint32_t ctrl = io16(g, base + 10);
    int w32 = (ctrl >> 10) & 1, srcctl = (ctrl >> 7) & 3, dstctl = (ctrl >> 5) & 3;
    uint32_t n = d->cnt;
    if (sound) { w32 = 1; n = 4; dstctl = 2; }
    int step = w32 ? 4 : 2;
    uint32_t src = d->src, dst = d->dst;
    if (((dst >> 24) == 7 || ((dst >> 24) == 3 && n * (w32 ? 4 : 2) <= 8)) && !sound && srcctl == 0 && (dstctl == 0 || dstctl == 3)) ws_oam_copy(g, dst, src, n * (w32 ? 4 : 2));
    g->cycles += 2 + n;
    for (uint32_t i = 0; i < n; i++) {
        if (w32) wr32(g, dst & ~3u, rd32(g, src & ~3u));
        else wr16(g, dst & ~1u, rd16(g, src & ~1u));
        if (srcctl == 0) src += step; else if (srcctl == 1) src -= step;
        if (dstctl == 0 || dstctl == 3) dst += step; else if (dstctl == 1) dst -= step;
    }
    d->src = src; d->dst = dst;
    int timing = (ctrl >> 12) & 3;
    if (((ctrl >> 9) & 1) && timing != 0) {
        uint32_t c = io16(g, base + 8);
        if (!sound) { d->cnt = c ? c : (ch == 3 ? 0x10000 : 0x4000); }
        if (dstctl == 3) d->dst = io32(g, base + 4) & (ch == 3 ? 0x0FFFFFFF : 0x07FFFFFF);
    } else {
        d->active = 0; set16(g, base + 10, ctrl & 0x7FFF);
    }
    if ((ctrl >> 14) & 1) raise_irq(g, IRQ_DMA0 << ch);
}
void dma_trigger(GBA *g, int timing) {
    for (int ch = 0; ch < 4; ch++) {
        Dma *d = &g->dma[ch];
        if (!d->active) continue;
        if (((io16(g, IO_DMA0 + 12 * ch + 10) >> 12) & 3) == timing) dma_run(g, ch, 0);
    }
}
void dma_sound_request(GBA *g, int fifo) {
    int ch = 1 + fifo;
    Dma *d = &g->dma[ch];
    if (!d->active) return;
    uint32_t ctrl = io16(g, IO_DMA0 + 12 * ch + 10);
    if (((ctrl >> 12) & 3) != 3) return;
    dma_run(g, ch, 1);
}

/* ---------------- timers ---------------- */
static void timer_overflow(GBA *g, int i, uint32_t count);
static void timer_add(GBA *g, int i, uint64_t ticks) {
    Timer *t = &g->tm[i];
    uint64_t c = t->counter + ticks;
    if (c <= 0xFFFF) { t->counter = (uint16_t)c; return; }
    uint64_t rem = c - 0x10000, period = 0x10000 - t->reload;
    uint64_t over = 1 + rem / period;
    t->counter = (uint16_t)(t->reload + rem % period);
    timer_overflow(g, i, (uint32_t)over);
}
static void timer_overflow(GBA *g, int i, uint32_t count) {
    Timer *t = &g->tm[i];
    if (t->ctrl & 0x40) raise_irq(g, IRQ_TIMER0 << i);
    if (i < 2) {
        uint16_t sc = io16(g, IO_SOUNDCNT_H);
        for (int ch = 0; ch < 2; ch++)
            if (((sc >> (10 + 4 * ch)) & 1) == (uint16_t)i)
                for (uint32_t k = 0; k < count && k < 64; k++) apu_fifo_pop(g, ch);
    }
    if (i < 3 && g->tm[i + 1].enabled && (g->tm[i + 1].ctrl & 4)) timer_add(g, i + 1, count);
}
static void timers_sync_to(GBA *g, uint64_t now) {
    if (now <= g->tm_last) return;
    uint64_t delta = now - g->tm_last;
    g->tm_last = now;
    for (int i = 0; i < 4; i++) {
        Timer *t = &g->tm[i];
        if (!t->enabled || ((t->ctrl & 4) && i > 0)) continue;
        static const uint32_t pre[4] = {1, 64, 256, 1024};
        uint32_t p = pre[t->ctrl & 3];
        t->prescale_acc += (uint32_t)delta;   /* delta is small (<= one scanline) */
        uint64_t ticks = t->prescale_acc / p;
        t->prescale_acc %= p;
        if (ticks) timer_add(g, i, ticks);
    }
}
static void timers_sync(GBA *g) { timers_sync_to(g, g->cycles); }
void timers_update(GBA *g, uint64_t d) { (void)d; timers_sync(g); }
void timers_advance(GBA *g, uint64_t now) { timers_sync_to(g, now); }

/* ---------------- IO write ---------------- */
static void dma_ctrl_written(GBA *g, int ch) {
    Dma *d = &g->dma[ch];
    uint32_t base = IO_DMA0 + 12 * ch;
    uint32_t ctrl = io16(g, base + 10);
    if (ctrl & 0x8000) {
        if (!d->active) {
            d->active = 1;
            d->src = io32(g, base) & (ch == 0 ? 0x07FFFFFF : 0x0FFFFFFF);
            d->dst = io32(g, base + 4) & (ch == 3 ? 0x0FFFFFFF : 0x07FFFFFF);
            uint32_t c = io16(g, base + 8);
            d->cnt = c ? c : (ch == 3 ? 0x10000 : 0x4000);
            if (((ctrl >> 12) & 3) == 0) dma_run(g, ch, 0);
        }
    } else d->active = 0;
}
static void io_effect(GBA *g, uint32_t hw) {
    if ((hw >= 0x28 && hw < 0x30) || (hw >= 0x38 && hw < 0x40)) {
        for (int b = 0; b < 2; b++) for (int a = 0; a < 2; a++) {
            uint32_t v = io32(g, (b ? 0x38 : 0x28) + a * 4);
            g->bg_ref[b][a] = (uint32_t)((int32_t)(v << 4) >> 4);
        }
        return;
    }
    if (hw >= 0x60 && hw < 0xA0) { apu_reg_write(g, hw, io16(g, hw), 2); return; }
    if (hw >= 0xB0 && hw < 0xE0 && (hw - 0xB0) % 12 == 10) { dma_ctrl_written(g, (hw - 0xB0) / 12); return; }
    if (hw >= 0x100 && hw < 0x110) {
        timers_sync(g);
        int i = (hw - 0x100) >> 2;
        Timer *t = &g->tm[i];
        if (!(hw & 2)) { t->reload = io16(g, hw); return; }
        uint32_t nc = io16(g, hw), was = t->enabled;
        t->ctrl = nc; t->enabled = (nc >> 7) & 1;
        if (t->enabled && !was) { t->counter = t->reload; t->prescale_acc = 0; }
        return;
    }
}
void io_write(GBA *g, uint32_t off, uint32_t v, int size) {
    if (off >= 0x400) return;
    /* When requested, capture the code sites that issue actual sound/timer/DMA
       register writes while Super is active. This is diagnostic only. */
    super_sonic_trace_sound_write(g, off, v, size);
    if (off >= IO_FIFO_A && off < IO_FIFO_A + 8) {
        int ch = off >= IO_FIFO_B;
        for (int k = 0; k < size; k++) {
            if (g->fifo_cnt[ch] < 32) { g->fifo[ch][g->fifo_wr[ch]] = (int8_t)(v >> (8 * k)); g->fifo_wr[ch] = (g->fifo_wr[ch] + 1) & 31; g->fifo_cnt[ch]++; }
        }
        return;
    }
    for (int k = 0; k < size; k++) {
        uint32_t o = off + k; uint8_t b = (uint8_t)(v >> (8 * k));
        if (o == IO_IF || o == IO_IF + 1) { g->io[o] &= ~b; continue; }
        if (o == IO_VCOUNT || o == IO_VCOUNT + 1 || o == IO_KEYINPUT || o == IO_KEYINPUT + 1) continue;
        if (o == IO_DISPSTAT) { g->io[o] = (g->io[o] & 7) | (b & 0xF8); continue; }
        g->io[o] = b;
        if (o == IO_HALTCNT) { g->halted = 1; g->next_event = g->cycles; }
    }
    for (uint32_t hw = off & ~1u; hw <= ((off + size - 1) & ~1u); hw += 2) io_effect(g, hw);
}

/* ---------------- bus slow ---------------- */
uint32_t rd_slow(GBA *g, uint32_t a, int size) {
    uint32_t v = 0;
    switch (a >> 24) {
    case 0x00:
        /* build 51: BIOS open bus. Outside the BIOS a BIOS read returns the last opcode the BIOS prefetched (a NULL Sprite in SA2's
         * final ending reads its fields from address 0; with zeros its animation loop never ends). SA_BIOSBUS_OLD=1: the stub's bytes. */
        if ((g->r[15] >> 24) != 0 && !SA_ENV_FLAG("SA_BIOSBUS_OLD")) { v = g->bios_open_bus >> (8 * (a & 3 & ~(size - 1))); return size == 4 ? v : size == 2 ? (v & 0xFFFF) : (v & 0xFF); }
        if (a < 0x4000) { memcpy(&v, g->bios + (a & 0x3FFF & ~(size - 1)), size); } return v;
    case 0x02: case 0x03: return 0;
    case 0x04: {
        uint32_t o = a & 0x3FF;
        if (g->trace) fprintf(stderr, "  IOR%d %03X pc=%08X\n", size, o, g->r[15]);
        if (o >= 0x400) return 0;
        if (size == 4) return io_read16(g, o & ~3u) | (io_read16(g, (o & ~3u) + 2) << 16);
        if (size == 2) return io_read16(g, o & ~1u);
        return (io_read16(g, o & ~1u) >> (8 * (o & 1))) & 0xFF; }
    case 0x05: memcpy(&v, g->pram + (a & 0x3FF & ~(size - 1)), size); return v;
    case 0x06: { uint32_t o = a & 0xFFFFFF;
        if (o >= 0x20000 && o < 0x30000) { memcpy(&v, g->vram_ext + ((o - 0x20000) & ~(size - 1)), size); return v; }
        o &= 0x1FFFF; if (o >= 0x18000) o -= 0x8000; memcpy(&v, g->vram + (o & ~(size - 1)), size); return v; }
    case 0x07: memcpy(&v, g->oam + (a & 0x3FF & ~(size - 1)), size); return v;
    case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: {
        uint32_t o = a & 0x01FFFFFF;
        if (size == 4) return ((o >> 1) & 0xFFFF) | ((((o + 2) >> 1) & 0xFFFF) << 16);
        return (o >> 1) & 0xFFFF; }
    case 0x0E: case 0x0F: {
        uint32_t b = flash_read(g, a);
        if (size == 2) return b * 0x0101; if (size == 4) return b * 0x01010101u; return b; }
    }
    return 0;
}
void wr_slow(GBA *g, uint32_t a, uint32_t v, int size) {
    switch (a >> 24) {
    case 0x04: io_write(g, a & 0x3FF, v, size); return;
    case 0x05: {
        uint32_t o = a & 0x3FF;
        g->pal_ver++;
        if (size == 1) { uint16_t x = (uint16_t)(v & 0xFF) * 0x101; memcpy(g->pram + (o & ~1u), &x, 2); }
        else memcpy(g->pram + (o & ~(size - 1)), &v, size);
        return; }
    case 0x06: {
        uint32_t o0 = a & 0xFFFFFF;
        if (o0 >= 0x20000 && o0 < 0x30000) { memcpy(g->vram_ext + ((o0 - 0x20000) & ~(size - 1)), &v, size); return; }
        uint32_t o = a & 0x1FFFF; if (o >= 0x18000) o -= 0x8000;
        if (g->trace == 2 && o >= 0xE000 && o < 0x10000) fprintf(stderr, "VW%d %05X=%X pc=%08X lr=%08X\n", size, o, v, g->r[15], g->r[14]);
        if (size == 1) {
            uint32_t mode = io16(g, IO_DISPCNT) & 7, lim = mode >= 3 ? 0x14000 : 0x10000;
            if (o < lim) { uint16_t x = (uint16_t)(v & 0xFF) * 0x101; memcpy(g->vram + (o & ~1u), &x, 2); }
            return;
        }
        memcpy(g->vram + (o & ~(size - 1)), &v, size); return; }
    case 0x07: if (size == 1) return; memcpy(g->oam + (a & 0x3FF & ~(size - 1)), &v, size); return;
    case 0x0E: case 0x0F: flash_write(g, a, v >> (size == 4 ? 0 : 0)); return;
    default: return;
    }
}

/* ---------------- scheduler ---------------- */
void sched_recalc(GBA *g) { g->sched_next = g->line_start + (g->in_hblank ? 1232 : 960); }

void sched_service(GBA *g) {
    while (g->cycles >= g->sched_next) {
        apu_step(g, 0);
        timers_sync(g);
        if (!g->in_hblank) {
            if (g->vcount < 160) {
                ppu_scanline(g, g->vcount);
            }
            g->in_hblank = 1;
            if (g->vcount < 160) dma_trigger(g, 2);
            if (io16(g, IO_DISPSTAT) & 0x10) raise_irq(g, IRQ_HBLANK);
            g->sched_next = g->line_start + 1232;
        } else {
            g->line_start += 1232; g->in_hblank = 0; g->vcount++;
            if (g->vcount == 228) { g->vcount = 0; g->frame_done = 1; g->frame_count++; ppu_frame_start(g); }
            uint16_t ds = io16(g, IO_DISPSTAT);
            if (g->vcount == 160) { ppu_vblank_start(g); if (ds & 0x08) raise_irq(g, IRQ_VBLANK); dma_trigger(g, 1); }
            if (g->vcount == (ds >> 8) && (ds & 0x20)) raise_irq(g, IRQ_VCOUNT);
            g->sched_next = g->line_start + 960;
        }
    }
    /* interrupts */
    uint16_t ie = io16(g, IO_IE), iff = io16(g, IO_IF);
    if (ie & iff) {
        g->halted = 0;
        if ((io16(g, IO_IME) & 1) && !g->I) cpu_irq_enter(g);
    }
}
