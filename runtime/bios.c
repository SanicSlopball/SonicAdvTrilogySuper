/* High-level emulation of the GBA BIOS software interrupts (no BIOS image required). */
#include "gba.h"
#include <math.h>

#define BIOS_IF 0x03007FF8u
static int swi_warned[256];

static int32_t sext16(uint32_t v) { return (int16_t)v; }

static int32_t arctan_(int32_t i) {
    int32_t a = -((i * i) >> 14);
    int32_t b = ((0xA9 * a) >> 14) + 0x390;
    b = ((b * a) >> 14) + 0x91C; b = ((b * a) >> 14) + 0xFB6; b = ((b * a) >> 14) + 0x16AA;
    b = ((b * a) >> 14) + 0x2081; b = ((b * a) >> 14) + 0x3651; b = ((b * a) >> 14) + 0xA2F9;
    return (i * b) >> 16;
}
static int32_t arctan2_(int32_t x, int32_t y) {
    if (y == 0) return (x >> 16) & 0x8000;
    if (x == 0) return ((y >> 16) & 0x8000) + 0x4000;
    int32_t ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    if (ax > ay || (ax == ay && !(x < 0 && y < 0))) {
        int32_t r = arctan_((int32_t)(((int64_t)y << 14) / x));
        return x < 0 ? 0x8000 + r : (((y >> 16) & 0x8000) << 1) + r;
    } else {
        int32_t r = 0x4000 - arctan_((int32_t)(((int64_t)x << 14) / y));
        return y < 0 ? 0x8000 + r : r;
    }
}

static void lz77(GBA *g, uint32_t src, uint32_t dst, int vram) {
    uint32_t hdr = rd32(g, src); src += 4;
    uint32_t size = hdr >> 8, out = 0;
    uint8_t *buf = malloc(size + 16);
    while (out < size) {
        uint8_t flags = rd8(g, src++);
        for (int i = 0; i < 8 && out < size; i++, flags <<= 1) {
            if (flags & 0x80) {
                uint8_t b1 = rd8(g, src++), b2 = rd8(g, src++);
                uint32_t len = (b1 >> 4) + 3, disp = (((b1 & 15) << 8) | b2) + 1;
                for (uint32_t k = 0; k < len && out < size; k++) { buf[out] = out >= disp ? buf[out - disp] : 0; out++; }
            } else buf[out++] = rd8(g, src++);
        }
    }
    if (vram) for (uint32_t i = 0; i < size; i += 2) wr16(g, dst + i, buf[i] | ((i + 1 < size ? buf[i + 1] : 0) << 8));
    else for (uint32_t i = 0; i < size; i++) wr8(g, dst + i, buf[i]);
    free(buf);
}
static void rl(GBA *g, uint32_t src, uint32_t dst, int vram) {
    uint32_t hdr = rd32(g, src); src += 4;
    uint32_t size = hdr >> 8, out = 0;
    uint8_t *buf = malloc(size + 16);
    while (out < size) {
        uint8_t f = rd8(g, src++);
        if (f & 0x80) { uint32_t len = (f & 0x7F) + 3; uint8_t v = rd8(g, src++); for (uint32_t k = 0; k < len && out < size; k++) buf[out++] = v; }
        else { uint32_t len = (f & 0x7F) + 1; for (uint32_t k = 0; k < len && out < size; k++) buf[out++] = rd8(g, src++); }
    }
    if (vram) for (uint32_t i = 0; i < size; i += 2) wr16(g, dst + i, buf[i] | ((i + 1 < size ? buf[i + 1] : 0) << 8));
    else for (uint32_t i = 0; i < size; i++) wr8(g, dst + i, buf[i]);
    free(buf);
}
static void huff(GBA *g, uint32_t src, uint32_t dst) {
    uint32_t hdr = rd32(g, src); src += 4;
    int bits = hdr & 15; uint32_t size = hdr >> 8;
    uint32_t tsize = rd8(g, src) ; uint32_t tree = src + 1; src += (tsize + 1) * 2;
    uint32_t out = 0, acc = 0; int accbits = 0;
    uint32_t node = tree, nodeoff = 0;
    uint8_t *buf = malloc(size + 8);
    uint32_t data = 0; int databits = 0;
    while (out < size) {
        uint32_t w = rd32(g, src); src += 4;
        for (int b = 31; b >= 0 && out < size; b--) {
            int bit = (w >> b) & 1;
            uint8_t nd = rd8(g, node);
            uint32_t next = (node & ~1u) + (nd & 0x3F) * 2 + 2 + bit;
            uint8_t child = rd8(g, next);
            int leaf = bit ? (nd & 0x40) : (nd & 0x80);
            if (leaf) {
                data |= (uint32_t)child << databits; databits += bits;
                if (databits >= 32) { for (int k = 0; k < 4 && out < size; k++) buf[out++] = data >> (8 * k); data = 0; databits = 0; }
                node = tree;
            } else node = next;
        }
    }
    (void)nodeoff; (void)acc; (void)accbits;
    for (uint32_t i = 0; i < size; i++) wr8(g, dst + i, buf[i]);
    free(buf);
}
static void bitunpack(GBA *g, uint32_t src, uint32_t dst, uint32_t info) {
    uint32_t len = rd16(g, info); int sw = rd8(g, info + 2), dw = rd8(g, info + 3);
    uint32_t off = rd32(g, info + 4); int zero = off >> 31; off &= 0x7FFFFFFF;
    uint32_t outw = 0; int ob = 0;
    for (uint32_t i = 0; i < len; i++) {
        uint8_t b = rd8(g, src + i);
        for (int k = 0; k < 8; k += sw) {
            uint32_t v = (b >> k) & ((1u << sw) - 1);
            if (v || zero) v += off;
            outw |= v << ob; ob += dw;
            if (ob >= 32) { wr32(g, dst, outw); dst += 4; outw = 0; ob = 0; }
        }
    }
}

int bios_swi(GBA *g, uint32_t num, uint32_t pc) {
    (void)pc;
    g->bios_open_bus = 0xE3A02004;   /* build 51: what a BIOS read returns after an SWI (GBATEK "BIOS open bus") */
    uint32_t *r = g->r;
    switch (num) {
    case 0x00: { /* SoftReset */
        memset(g->iwram + 0x7E00, 0, 0x200);
        cpu_set_mode(g, 0x13); g->bank13[0] = 0x03007F00; g->bank13[2] = 0x03007FA0; g->r[13] = 0x03007FE0;
        cpu_set_mode(g, 0x1F); g->r[13] = 0x03007F00; g->T = 0;
        for (int i = 0; i < 13; i++) g->r[i] = 0; g->r[14] = 0;
        g->r[15] = g->iwram[0x7FFA] ? 0x02000000 : 0x08000000; return 1; }
    case 0x01: { /* RegisterRamReset */
        uint32_t f = r[0];
        if (f & 1) memset(g->ewram, 0, sizeof g->ewram);
        if (f & 2) memset(g->iwram, 0, 0x7E00);
        if (f & 4) { memset(g->pram, 0, sizeof g->pram); g->pal_ver++; }
        if (f & 8) memset(g->vram, 0, sizeof g->vram);
        if (f & 0x10) memset(g->oam, 0, sizeof g->oam);
        if (f & 0x80) { memset(g->io, 0, 0x60); g->io[0] = 0x80; }
        return 1; }
    case 0x02: case 0x03: g->halted = 1; g->next_event = g->cycles; return 1;
    case 0x04: case 0x05: {
        uint32_t discard = num == 5 ? 1 : r[0], flags = num == 5 ? 1 : r[1];
        if (!g->intrwait_active) {
            g->io[IO_IME] = 1;
            if (discard) wr16(g, BIOS_IF, rd16(g, BIOS_IF) & ~flags);
            g->intrwait_active = 1;
        }
        uint32_t f = rd16(g, BIOS_IF);
        if (f & flags) { wr16(g, BIOS_IF, f & ~flags); g->intrwait_active = 0; return 1; }
        g->halted = 1; g->next_event = g->cycles; return 0; }
    case 0x06: case 0x07: {
        int32_t n = (int32_t)(num == 6 ? r[0] : r[1]), d = (int32_t)(num == 6 ? r[1] : r[0]);
        if (d == 0) { r[0] = n < 0 ? (uint32_t)-1 : 1; r[1] = (uint32_t)n; r[3] = 1; return 1; }
        int32_t q = (n == INT32_MIN && d == -1) ? INT32_MIN : n / d, m = (n == INT32_MIN && d == -1) ? 0 : n % d;
        r[0] = (uint32_t)q; r[1] = (uint32_t)m; r[3] = (uint32_t)(q < 0 ? -q : q); return 1; }
    case 0x08: { uint32_t v = r[0], x = 0; for (uint32_t b = 1u << 30; b; b >>= 2) { } x = (uint32_t)sqrt((double)v); while ((uint64_t)x * x > v) x--; while ((uint64_t)(x + 1) * (x + 1) <= v) x++; r[0] = x; return 1; }
    case 0x09: r[0] = (uint32_t)arctan_((int32_t)r[0]) & 0xFFFF; return 1;
    case 0x0A: r[0] = (uint32_t)arctan2_((int32_t)r[0], (int32_t)r[1]) & 0xFFFF; return 1;
    case 0x0B: { /* CpuSet */
        uint32_t s = r[0], d = r[1], c = r[2], n = c & 0x1FFFFF; int fill = (c >> 24) & 1, w = (c >> 26) & 1;
        if (!fill && (d >> 24) == 7) ws_oam_copy(g, d, s, n * (w ? 4 : 2));
        if (w) { s &= ~3u; d &= ~3u; uint32_t v = rd32(g, s); for (uint32_t i = 0; i < n; i++) { if (!fill) v = rd32(g, s + 4 * i); wr32(g, d + 4 * i, v); } }
        else { s &= ~1u; d &= ~1u; uint32_t v = rd16(g, s); for (uint32_t i = 0; i < n; i++) { if (!fill) v = rd16(g, s + 2 * i); wr16(g, d + 2 * i, v); } }
        return 1; }
    case 0x0C: { /* CpuFastSet */
        uint32_t s = r[0] & ~3u, d = r[1] & ~3u, c = r[2], n = (c & 0x1FFFFF); n = (n + 7) & ~7u; int fill = (c >> 24) & 1;
        uint32_t v = rd32(g, s);
        if (!fill && (d >> 24) == 7) ws_oam_copy(g, d, s, n * 4);
        for (uint32_t i = 0; i < n; i++) { if (!fill) v = rd32(g, s + 4 * i); wr32(g, d + 4 * i, v); }
        return 1; }
    case 0x0D: r[0] = 0xBAAE187F; return 1;
    case 0x0E: { /* BgAffineSet */
        uint32_t s = r[0], d = r[1], n = r[2];
        for (uint32_t i = 0; i < n; i++) {
            int32_t ox = (int32_t)rd32(g, s), oy = (int32_t)rd32(g, s + 4);
            int32_t cx = sext16(rd16(g, s + 8)), cy = sext16(rd16(g, s + 10));
            int32_t sx = sext16(rd16(g, s + 12)), sy = sext16(rd16(g, s + 14));
            uint32_t th = rd16(g, s + 16) >> 8; s += 20;
            double ang = th * 3.14159265358979323846 / 128.0, c = cos(ang), sn = sin(ang);
            int32_t a = (int32_t)(c * sx), b = (int32_t)(-sn * sx), cc = (int32_t)(sn * sy), dd = (int32_t)(c * sy);
            wr16(g, d, a); wr16(g, d + 2, b); wr16(g, d + 4, cc); wr16(g, d + 6, dd);
            wr32(g, d + 8, ox - (a * cx + b * cy)); wr32(g, d + 12, oy - (cc * cx + dd * cy)); d += 16;
        }
        return 1; }
    case 0x0F: { /* ObjAffineSet */
        uint32_t s = r[0], d = r[1], n = r[2], st = r[3];
        for (uint32_t i = 0; i < n; i++) {
            int32_t sx = sext16(rd16(g, s)), sy = sext16(rd16(g, s + 2)); uint32_t th = rd16(g, s + 4) >> 8; s += 6;
            double ang = th * 3.14159265358979323846 / 128.0, c = cos(ang), sn = sin(ang);
            wr16(g, d, (int32_t)(c * sx)); wr16(g, d + st, (int32_t)(-sn * sx));
            wr16(g, d + 2 * st, (int32_t)(sn * sy)); wr16(g, d + 3 * st, (int32_t)(c * sy)); d += 4 * st;
        }
        return 1; }
    case 0x10: bitunpack(g, r[0], r[1], r[2]); return 1;
    case 0x11: lz77(g, r[0], r[1], 0); return 1;
    case 0x12: lz77(g, r[0], r[1], 1); return 1;
    case 0x13: huff(g, r[0], r[1]); return 1;
    case 0x14: rl(g, r[0], r[1], 0); return 1;
    case 0x15: rl(g, r[0], r[1], 1); return 1;
    case 0x19: return 1; /* SoundBias */
    case 0x1F: { /* MidiKey2Freq */
        uint32_t base = rd32(g, r[0] + 4);
        double f = (double)base / pow(2.0, (180.0 - (int32_t)r[1] - (int32_t)r[2] / 256.0) / 12.0);
        r[0] = (uint32_t)f; return 1; }
    default:
        if (!swi_warned[num & 255]) { swi_warned[num & 255] = 1; fprintf(stderr, "[bios] unimplemented SWI 0x%02X at %08X\n", num, pc); }
        return 1;
    }
}
