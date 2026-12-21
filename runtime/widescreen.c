#include <stdio.h>
#include <stdlib.h>
/* Widescreen layer.
 *
 * The game draws each scrolling stage layer from a descriptor struct ("Background") by
 * re-blitting the visible rectangle of tiles whenever the scroll crosses a tile boundary.
 * Two host hooks (called from the recompiled/interpreted code at fixed addresses) change
 * three things for those layers only:
 *   1. the blit destination is moved to an unmirrored 64-column map buffer (vram_ext),
 *   2. the blit is made wider and starts a few columns to the left of the camera,
 *   3. the row stride is made 64 entries so the wide rows do not overlap.
 * The PPU then reads that wide map for those layers instead of the 32-column hardware map.
 */
#include "gba.h"

#define EXT_BASE 0x06020000u
/* each widened layer gets its own 16 KiB slot in vram_ext: 128 columns x 64 rows of 16-bit entries */
#define EXT_SLOT 0x4000u
#define EXT_STRIDE 256u
#define EXT_COLS 128
#define EXT_ROWS 64
#define IN_EXT(d) ((d) >= EXT_BASE && (d) < EXT_BASE + 4 * EXT_SLOT)

typedef struct { uint32_t sptr; uint64_t frame; int leftcols, cols, t0, toprows, rows, r0; uint16_t cnt; } WsBg;
static WsBg ws[4];
/* static full-size (32x32) layers such as the sky: complete in VRAM, so they can simply tile across the wide canvas */
static struct { uint32_t s, dest; uint16_t flags; } full_layer[4];

static uint32_t peek32(GBA *g, uint32_t a) { uint64_t c = g->cycles; uint32_t v = rd32(g, a); g->cycles = c; return v; }
static uint32_t peek16(GBA *g, uint32_t a) { uint64_t c = g->cycles; uint32_t v = rd16(g, a); g->cycles = c; return v; }
static void poke32(GBA *g, uint32_t a, uint32_t v) { uint64_t c = g->cycles; wr32(g, a, v); g->cycles = c; }
static void poke16(GBA *g, uint32_t a, uint32_t v) { uint64_t c = g->cycles; wr16(g, a, v); g->cycles = c; }
static uint32_t R16io(GBA *g, int o) { uint16_t v; memcpy(&v, g->io + o, 2); return v; }
static uint32_t cnt_reg(GBA *g, int b) { uint16_t v; memcpy(&v, g->io + IO_BG0CNT + b * 2, 2); return v; }

static int is_ram(uint32_t s) { uint32_t r = s >> 24; return r == 3 || r == 2; }

static int ws_final_stage(GBA *g);
void ws_hook_bg_predraw(GBA *g) {
    if (!g->ws_extra) return;
    uint32_t s = g->r[6];
    if (!is_ram(s)) return;
    uint32_t flags = peek16(g, s + 46);
    { static int lg = -1; static uint32_t seen[32]; static int ns; if (lg < 0) lg = SA_ENV_FLAG("SA_WSLOG") != NULL;
      if (lg) { int k; for (k = 0; k < ns; k++) if (seen[k] == s) break; if (k == ns && ns < 32) { seen[ns++] = s;
        fprintf(stderr, "[bg] s=%08X flags=%04X vram=%08X layout=%08X xT=%u yT=%u tgtX=%u tgtY=%u src=(%u,%u) dst=(%u,%u) scr=(%u,%u) prev=(%u,%u) mapW=%u mapH=%u frame=%llu\n", s, flags, peek32(g, s + 12), peek32(g, s + 16),
          peek16(g, s + 20), peek16(g, s + 22), peek16(g, s + 38), peek16(g, s + 40), peek16(g, s + 30), peek16(g, s + 32), peek16(g, s + 34), peek16(g, s + 36), peek16(g, s + 48), peek16(g, s + 50), peek16(g, s + 52), peek16(g, s + 54), peek16(g, s + 60), peek16(g, s + 62), (unsigned long long)g->frame_count); } } }
    if ((flags & 0x60) == 0 && peek16(g, s + 38) >= 32 && peek16(g, s + 40) >= 32 && peek16(g, s + 20) >= 32) {
        uint32_t d = peek32(g, s + 12);
        if ((d >> 24) == 6 && (d & 0xFFFFFF) < 0x20000) {
            uint32_t blk = (d & 0xFFFF) >> 11;
            for (int b = 0; b < 4; b++) { uint32_t c = cnt_reg(g, b); if (((c >> 8) & 31) == blk) { full_layer[b].s = s; full_layer[b].dest = d; full_layer[b].flags = (uint16_t)flags; break; } }
        }
        return;
    }
    if ((flags & 0x60) != 0x60) return;
    uint32_t dest = peek32(g, s + 12);
    int bg = -1;
    /* Native-size stages (final/boss arenas): leave the layer drawing straight into hardware VRAM. Redirecting it into the wide
     * buffer hid the arena floor in SA3's zone bosses (they run in video mode 1, which never reads the wide buffer). A layer that
     * is already redirected (SA2 boss after its defeat switches to native mid-act) keeps its wide buffer. Mode >= 1 screens are not wide levels. */
    if ((dest >> 24) == 6 && (ws_final_stage(g) || (R16io(g, 0) & 7) >= 1)) return;
    if ((dest >> 24) == 6 && (dest & 0xFFFFFF) < 0x20000) {
        uint32_t blk = (dest & 0xFFFF) >> 11;
        for (int pass = 0; pass < 2 && bg < 0; pass++)      /* two layers may share a screenblock (SA1 Casino Paradise: BG0 and BG1 both 30): prefer the one that is enabled */
            for (int b = 0; b < 4; b++) { uint32_t c = cnt_reg(g, b); if (((c >> 8) & 31) == blk && !(c & 0x2000 && (g->io[0] & 7) >= 1 && b >= 2) && (pass || (g->io[1] >> b) & 1)) { bg = b; break; } }
        if (bg < 0) { if (SA_ENV_FLAG("SA_WSLOG")) fprintf(stderr, "[bg-nomatch] s=%08X blk=%u cnt0..3=%04X %04X %04X %04X frame=%d\n", s, blk, cnt_reg(g,0), cnt_reg(g,1), cnt_reg(g,2), cnt_reg(g,3), (int)g->frame_count); return; }
        if (SA_ENV_FLAG("SA_WSLOG")) fprintf(stderr, "[bg-match] s=%08X blk=%u -> bg%d cnt0..3=%04X %04X %04X %04X frame=%d\n", s, blk, bg, cnt_reg(g,0), cnt_reg(g,1), cnt_reg(g,2), cnt_reg(g,3), (int)g->frame_count);
        poke32(g, s + 12, EXT_BASE + bg * EXT_SLOT);
        ws[bg].sptr = s;
    } else if (IN_EXT(dest)) {
        bg = (int)((dest - EXT_BASE) / EXT_SLOT);
        ws[bg].sptr = s;
    } else return;
    uint32_t curx = peek16(g, s + 48), cury = peek16(g, s + 50), prevx = peek16(g, s + 52), prevy = peek16(g, s + 54);
    ws[bg].frame = g->frame_count; ws[bg].cnt = (uint16_t)(cnt_reg(g, bg) & 0xFFFCu);   /* control word without priority: remembered so a later screen that reprograms the layer ends the wide view */
    if ((prevx >> 3) == (curx >> 3) && (prevy >> 3) == (cury >> 3)) return;   /* no redraw this call */
    /* The level blitter does NOT use a ring buffer: on every tile-boundary crossing it redraws the whole block
     * starting at world tile (scroll/8 + unk1E, scroll/8 + unk20) into map row 0 / column 0. We start the block
     * far enough left/up that the view can be extended by the full 2*extra on either side (the extension shifts
     * at the level edges), and make it wide/tall enough for the whole canvas. */
    int cx8 = (int)(curx >> 3), cy8 = (int)(cury >> 3);
    int ex = (2 * g->ws_extra + 7) / 8 + 1, ey = (2 * g->ws_extra_y + 7) / 8 + 1;
    int left = cx8 < ex ? cx8 : ex;
    int cols = left + 31 + ex; if (cols > EXT_COLS) cols = EXT_COLS;
    poke16(g, s + 30, (uint32_t)(-left) & 0xFFFF);
    poke16(g, s + 38, (uint32_t)cols);
    int top = 0, rows = peek16(g, s + 40);
    if (g->ws_extra_y) {                                   /* taller view: stream rows above and below the camera too */
        top = cy8 < ey ? cy8 : ey;
        rows = top + 21 + ey; if (rows > EXT_ROWS) rows = EXT_ROWS;
        poke16(g, s + 32, (uint32_t)(-top) & 0xFFFF);
        poke16(g, s + 40, (uint32_t)rows);
    }
    ws[bg].toprows = top; ws[bg].rows = rows; ws[bg].r0 = cy8 - top;
    ws[bg].leftcols = left; ws[bg].cols = cols; ws[bg].t0 = cx8 - left;
}

void ws_hook_bg_stride(GBA *g) {
    if (!g->ws_extra) return;
    uint32_t s = g->r[6];
    if (!is_ram(s)) return;
    uint32_t flags = peek16(g, s + 46), dest = peek32(g, s + 12);
    if ((flags & 0x60) != 0x60 || !IN_EXT(dest)) return;
    poke32(g, g->r[13] + 12, EXT_STRIDE);
}

/* ---- per-ROM hook sites ---------------------------------------------------------------------------
 * Sonic Advance (A2N*): fixed addresses (tools/hooks.txt).
 * Sonic Advance 3 (B3S*, original or SP hack, any region/shift): found by Thumb machine code:
 *   predraw : "ldrh r2,[r6,#0x2e]" right after the layer is popped from the copy queue (BEFORE the unchanged-scroll
 *             early-out, so a standing camera still counts as gameplay); r6 = Background*
 *   stride  : instruction after "str r0,[sp,#0xc]" that follows  sp0C *= bytesPerTileIndex
 *   cull    : "cmp rA,#0 / bge / b" then "cmp rB,#0xF0 / ble / b"  (sprite x range test 0..240)
 */
uint8_t ws_hookmap[0x100000];
const char *ws_game_name = "unrecognised ROM";
int ws_game = 0;
enum { H_PRE, H_STRIDE, H_CULL_L, H_CULL_R, H_CULL_T, H_CULL_B,
       H_RING_RSTART, H_RING_XBOUND, H_RING_YBOUND, H_RING_XACC, H_RING_YACC0, H_RING_YACC1, H_OAMY, H_BGP };
/* reg = register the hook adjusts; aux = for H_RING_RSTART: camera base reg | (byte offset << 4) | (16-bit load << 8) */
typedef struct { uint32_t pc; int kind, reg, aux; } WsSite;
#define MAX_SITES 256
static WsSite sites[MAX_SITES]; static int nsites;
static void add_site_aux(uint32_t pc, int kind, int reg, int aux) {
    for (int i = 0; i < nsites; i++) if (sites[i].pc == pc) return;
    if (nsites >= MAX_SITES) return; sites[nsites++] = (WsSite){ pc, kind, reg, aux };
    uint32_t o = pc & 0xFFFFFFu; ws_hookmap[o >> 4] |= (uint8_t)(1u << ((o >> 1) & 7));
}
static void add_site(uint32_t pc, int kind, int reg) {
    if (nsites >= MAX_SITES) return; sites[nsites++] = (WsSite){ pc, kind, reg, 0 };
    uint32_t o = pc & 0xFFFFFFu; ws_hookmap[o >> 4] |= (uint8_t)(1u << ((o >> 1) & 7));
}
static int find_all(const uint8_t *rom, uint32_t size, const uint16_t *pat, int n, uint32_t *out, int max) {
    int c = 0;
    for (uint32_t i = 0; i + 2u * n <= size && i < 0x01000000u; i += 2) {
        int k = 0; while (k < n && rom[i + 2 * k] == (pat[k] & 0xFF) && rom[i + 2 * k + 1] == (pat[k] >> 8)) k++;
        if (k == n) { if (c < max) out[c] = i; c++; }
    }
    return c;
}
static uint16_t h16(const uint8_t *r, uint32_t o) { return (uint16_t)(r[o] | (r[o + 1] << 8)); }

int ws_select_rom(const uint8_t *rom, uint32_t size);
/* v48: background line program entry / return sites (bgprog.c) */
void ws_add_hook_site(uint32_t pc) { add_site_aux(pc, H_BGP, 0, 0); }
void ws_dump_sites(void) { for (int i = 0; i < nsites; i++) printf("  site %08X kind %d reg %d aux %X\n", sites[i].pc, sites[i].kind, sites[i].reg, sites[i].aux); }
int ws_select_rom(const uint8_t *rom, uint32_t size) {
    static const uint16_t P_PRE[] = { 0x7019, 0x8DF2, 0x2020, 0x4010, 0x2800 };
    char code[5] = {0}; if (size > 0xB0) memcpy(code, rom + 0xAC, 4);
    memset(ws_hookmap, 0, sizeof ws_hookmap); nsites = 0; ws_game = 0;
    if (!strncmp(code, "ASO", 3)) { ws_game = 1; ws_game_name = "Sonic Advance"; }
    else if (!strncmp(code, "A2N", 3)) { ws_game = 2; ws_game_name = size > 0x01000000u ? "Sonic Advance 2 (extended ROM / SP hack)" : "Sonic Advance 2"; }   /* SP hack: same Europe code at the same addresses (build 59) */
    else if (!strncmp(code, "B3S", 3)) { ws_game = 3; ws_game_name = size > 0x01000000u ? "Sonic Advance 3 (extended ROM / SP hack)" : "Sonic Advance 3"; }
    else { ws_game_name = "unrecognised ROM"; return 0; }
    /* all three games share the layer copy-queue code; sites are found by Thumb machine code, so region/revision shifts don't matter */
    uint32_t a[4]; int ca = find_all(rom, size, P_PRE, 5, a, 4);
    uint32_t sidx = 0; int cb = 0;
    for (uint32_t o = 0; o + 16 <= size && o < 0x01000000u; o += 2)       /* lsls/lsrs #16, str r0,[sp,#0xc], ldrh rX,[r6,#0x2e] */
        if (h16(rom, o) == 0x0400 && h16(rom, o + 2) == 0x0C00 && h16(rom, o + 4) == 0x9003 && (h16(rom, o + 6) & 0xFFF8) == 0x8DF0) { if (!cb) sidx = o + 6; cb++; }
    if (ca != 1 || cb != 1) { ws_game_name = "unknown build (no widescreen hooks)"; return 0; }
    add_site(0x08000000u + a[0] + 2, H_PRE, 0);
    add_site(0x08000000u + sidx, H_STRIDE, 0);
    for (uint32_t o = 0; o + 24 <= size && o < 0x01000000u - 24; o += 2) {       /* sprite range culls */
        uint16_t c0 = h16(rom, o);
        if ((c0 & 0xF8FF) != 0x2800 || h16(rom, o + 2) != 0xDA00 || (h16(rom, o + 4) & 0xF800) != 0xE000) continue;
        for (int gap = 0; gap <= 2; gap += 2) {
            uint16_t c1 = h16(rom, o + 6 + gap);
            if ((c1 & 0xF8FF) == 0x28F0 && h16(rom, o + 8 + gap) == 0xDD00 && (h16(rom, o + 10 + gap) & 0xF800) == 0xE000) {
                add_site(0x08000000u + o, H_CULL_L, (c0 >> 8) & 7);
                add_site(0x08000000u + o + 6 + gap, H_CULL_R, (c1 >> 8) & 7);
                for (uint32_t q = o + 12 + gap; q < o + 36 + gap && q + 12 < size; q += 2) {      /* then the y-range test: cmp #0 .. cmp #0xA0 */
                    uint16_t t0 = h16(rom, q);
                    if ((t0 & 0xF8FF) != 0x2800 || h16(rom, q + 2) != 0xDA00 || (h16(rom, q + 4) & 0xF800) != 0xE000) continue;
                    for (uint32_t r = q + 6; r <= q + 12; r += 2) {
                        uint16_t b0 = h16(rom, r);
                        if ((b0 & 0xF8FF) == 0x28A0 && h16(rom, r + 2) == 0xDD00 && (h16(rom, r + 4) & 0xF800) == 0xE000) {
                            add_site(0x08000000u + q, H_CULL_T, (t0 >> 8) & 7);
                            add_site(0x08000000u + r, H_CULL_B, (b0 >> 8) & 7);
                            break;
                        }
                    }
                    break;
                }
                break;
            }
        }
    }
    /* ---- ring manager (draw loops): culled against hard-coded 240x160 ------------------------------------------
     * Anchored on the magnet-shield radius test (subs #0x48 / adds #0x38 / subs #0x40 nearby), then within +-0x600:
     *   region start : ldr rS,[rC,#0|4]; lsls rD,rS,#8; lsrs rD,rD,#16     (SA2/SA3)  or
     *                  ldrh rS,[rC,#0|2]; lsls rD,rS,#16; asrs rD,rD,#24   (SA1)       -> start (ext) pixels earlier
     *   loop bounds  : adds rX,#240|#160 ; cmp rA,rX                                     -> rX += right/bottom ext
     *   accept x     : movs r1,#0x80; lsls r1,#1; cmp r0,r1   ((rx-camx+8) <= 256)       -> shift + widen
     *   accept y     : cmp r0,#0; blt ...; subs r0,#16; cmp r0,#0xA0                     -> shift + widen */
    for (uint32_t o = 0x40; o + 0x40 <= size && o < 0x01000000u - 0x40; o += 2) {
        if ((h16(rom, o) & 0xF8FF) != 0x3848) continue;
        int okA = 0, okB = 0;
        for (uint32_t q = o - 40; q < o + 40; q += 2) if ((h16(rom, q) & 0xF8FF) == 0x3038) { okA = 1; break; }
        for (uint32_t q = o - 60; q < o + 60; q += 2) if ((h16(rom, q) & 0xF8FF) == 0x3840) { okB = 1; break; }
        if (!okA || !okB) continue;
        int found_acc = 0;
        uint32_t lo = o > 0x600 ? o - 0x600 : 2, hi = o + 0x600 < size ? o + 0x600 : size - 8;
        for (uint32_t q = lo; q < hi; q += 2) if (h16(rom, q) == 0x2180 && h16(rom, q + 2) == 0x0049 && h16(rom, q + 4) == 0x4288) found_acc = 1;
        if (!found_acc) continue;
        for (uint32_t q = lo; q < hi; q += 2) {
            uint16_t v = h16(rom, q), n = h16(rom, q + 2), pv = h16(rom, q - 2);
            uint32_t pc = 0x08000000u + q;
            if (((v & 0xF8FF) == 0x30A0 || (v & 0xF8FF) == 0x30F0) && (n & 0xFFC0) == 0x4280 && ((n >> 3) & 7) == ((v >> 8) & 7))
                add_site_aux(pc + 2, (v & 0xFF) == 0xF0 ? H_RING_XBOUND : H_RING_YBOUND, (v >> 8) & 7, 0);
            if ((v & 0xFFC0) == 0x0200 && (n & 0xFFC0) == 0x0C00 && (n & 7) == (v & 7) && ((n >> 3) & 7) == (v & 7)
                && (pv & 0xF800) == 0x6800 && (pv & 7) == ((v >> 3) & 7) && ((pv >> 6) & 31) <= 1 && ((pv >> 3) & 7) != (pv & 7))
                add_site_aux(pc + 4, H_RING_RSTART, v & 7, ((pv >> 3) & 7) | ((((pv >> 6) & 31) * 4) << 4));
            if ((v & 0xFFC0) == 0x0400 && (n & 0xFFC0) == 0x1600 && (n & 7) == (v & 7) && ((n >> 3) & 7) == (v & 7)
                && (pv & 0xF800) == 0x8800 && (pv & 7) == ((v >> 3) & 7) && ((pv >> 6) & 31) <= 1 && ((pv >> 3) & 7) != (pv & 7))
                add_site_aux(pc + 4, H_RING_RSTART, v & 7, ((pv >> 3) & 7) | ((((pv >> 6) & 31) * 2) << 4) | (1 << 8));
            if (v == 0x2180 && n == 0x0049 && h16(rom, q + 4) == 0x4288) add_site_aux(pc + 4, H_RING_XACC, 0, 0);
            if (v == 0x2800 && (n & 0xFF00) == 0xDB00)
                for (uint32_t z = q + 4; z < q + 12; z += 2)
                    if (h16(rom, z) == 0x3810 && h16(rom, z + 2) == 0x28A0) { add_site_aux(pc, H_RING_YACC0, 0, 0); add_site_aux(0x08000000u + z + 2, H_RING_YACC1, 0, 0); break; }
        }
    }
    /* ---- exact sprite Y: every OAM builder ends with  movs rB,#255 ; ands rA,rB ; adds rX,rX,rA ; strh rX,[rO]
     * (attr0 += y & 0xFF). The unmasked y is still in rA at the `ands`: record it per OAM slot so the renderer can tell a
     * sprite 56px below the screen from one 200px above it (the 8-bit OAM y aliases them across the 240px-tall canvas). */
    for (uint32_t o = 0; o + 56 <= size && nsites < MAX_SITES; o += 2) {
        uint16_t a = h16(rom, o);
        if ((a & 0xF8FF) != 0x20FF) continue;
        int rB = (a >> 8) & 7; uint16_t b = h16(rom, o + 2);
        if ((b & 0xFFC0) != 0x4000 || ((b >> 3) & 7) != rB || (b & 7) == rB) continue;
        int rA = b & 7, rO = -1, seen_ldrh = 0;
        for (uint32_t z = o + 4; z < o + 4 + 44; z += 2) {      /* attr0 += y: ldrh/adds then strh rX,[rO,#0] */
            uint16_t c = h16(rom, z);
            if ((c & 0xF800) == 0x8800 && ((c >> 6) & 31) == 0) seen_ldrh = 1;
            if ((c & 0xF800) == 0x8000 && ((c >> 6) & 31) == 0) { rO = (c >> 3) & 7; break; }
        }
        if (rO < 0) continue;
        (void)seen_ldrh;
        add_site_aux(0x08000000u + o + 2, H_OAMY, rA, rO);
    }
    return 1;
}

/* Ring manager hooks. Visible area relative to the game camera: x in [-L, 240+R), y in [-T, 160+B). */
static unsigned ring_hits[16];
static void ring_hits_dump(void) { static const char *n[] = {"","","","","","","RSTART","XBOUND","YBOUND","XACC","YACC0","YACC1","OAMY"};
    fprintf(stderr, "[ring hooks]"); for (int i = 0; i < 13; i++) fprintf(stderr, " %s=%u", i < 6 ? (const char *[]){"PRE","STRIDE","CULL_L","CULL_R","CULL_T","CULL_B"}[i] : n[i], ring_hits[i]); fprintf(stderr, "\n"); }
static void ring_hook(GBA *g, const WsSite *st) {
    { static int reg; if (!reg && SA_ENV_FLAG("SA_WSLOG")) { reg = 1; atexit(ring_hits_dump); } ring_hits[st->kind & 15]++; }
    if (SA_ENV_FLAG("SA_NORING")) return;
    int L = g->ws_x0, R = 2 * g->ws_extra - g->ws_x0, T = g->ws_extra_y ? g->ws_y0 : 0, B = g->ws_extra_y ? 2 * g->ws_extra_y - g->ws_y0 : 0;
    switch (st->kind) {
    case H_RING_RSTART: {           /* first 256px region scanned: the one containing the new left/top edge */
        int base = st->aux & 7, off = (st->aux >> 4) & 15, is16 = (st->aux >> 8) & 1;
        int32_t cam = is16 ? (int16_t)peek16(g, g->r[base] + off) : (int32_t)peek32(g, g->r[base] + off);
        if (SA_ENV_FLAG("SA_CAMADDR")) { static int shown[2]; if (!shown[off != 0]++) fprintf(stderr, "[cam] base reg r%d = %08X off %d is16=%d\n", base, g->r[base], off, is16); }
        int ext = (off == 0) ? L : T;
        int32_t v = cam - ext - 8; if (v < 0) v = 0;
        g->r[st->reg] = (uint32_t)(v >> 8);
        break; }
    case H_RING_XBOUND: g->r[st->reg] += (uint32_t)(R + 8); break;
    case H_RING_YBOUND: g->r[st->reg] += (uint32_t)(B + 16); break;
    case H_RING_XACC: g->r[0] += (uint32_t)L; g->r[1] += (uint32_t)(L + R); break;   /* (rx-camx+8+L) <= 256+L+R */
    case H_RING_YACC0: g->r[0] += (uint32_t)T; break;                                 /* ry-camy+T >= 0 */
    case H_RING_YACC1: g->r[0] -= (uint32_t)(T + B); break;                           /* ry-camy-16 <= 160+B */
    }
}

static int16_t ytab[4096]; static uint32_t ystamp[4096];
/* A copy into OAM happened (DMA / CpuSet): snapshot the exact sprite Y of every entry that was just built by a known OAM builder. */
void ws_oam_copy(GBA *g, uint32_t dst, uint32_t src, uint32_t bytes) {
    if (!g->ws_extra_y) return;
    if ((dst >> 24) == 3) {   /* ProcessOamBuffers: DmaCopy16 of one 6-byte entry gOamMallocBuffer[i] -> gOamBuffer[j]: carry the exact Y along */
        if ((src >> 24) == 3 && !(dst & 7) && !(src & 7) && bytes <= 8) { uint32_t kd = (dst & 0x7FFF) >> 3, ks = (src & 0x7FFF) >> 3; ytab[kd] = ytab[ks]; ystamp[kd] = ystamp[ks]; }
        return;
    }
    if ((dst >> 24) != 7) return;
    for (uint32_t b = 0; b < bytes; b += 8) {
        uint32_t d = dst + b; if (d >= 0x07000400u) break;
        int n = (int)((d & 0x3FF) >> 3); uint32_t sp = src + b;
        g->oam_ty_ok[n] = 0;
        if ((sp >> 24) != 3) continue;
        uint32_t k = (sp & 0x7FFF) >> 3;
        uint16_t a0; memcpy(&a0, g->iwram + (sp & 0x7FFF), 2);
        /* must be the sprite this slot was built for: low byte of attr0 equals the recorded y & 0xFF */
        if (ystamp[k] && ystamp[k] + 1 >= g->frame_count + 1 && (a0 & 0xFF) == ((uint16_t)ytab[k] & 0xFF)) { g->oam_ty[n] = ytab[k]; g->oam_ty_ok[n] = 1; }
    }
}
void ws_interp_hook(GBA *g, uint32_t pc) {
    for (int i = 0; i < nsites; i++) {
        if (sites[i].pc != pc) continue;
        { static int reg; if (!reg && SA_ENV_FLAG("SA_WSLOG")) { reg = 1; atexit(ring_hits_dump); } ring_hits[sites[i].kind & 15]++; if (sites[i].kind >= 6 && sites[i].kind != 12) ring_hits[sites[i].kind & 15]--; }
        switch (sites[i].kind) {
        case H_BGP: bgprog_hook(g, pc); break;
        case H_PRE: ws_hook_bg_predraw(g); break;
        case H_STRIDE: ws_hook_bg_stride(g); break;
        case H_CULL_L: if (g->ws_extra && ws_gameplay_active(g)) g->r[sites[i].reg] += (uint32_t)g->ws_x0; break;
        case H_CULL_R: if (g->ws_extra && ws_gameplay_active(g)) g->r[sites[i].reg] -= (uint32_t)(2 * g->ws_extra - g->ws_x0); break;
        case H_CULL_T: if (g->ws_extra_y && ws_gameplay_active(g)) g->r[sites[i].reg] += (uint32_t)g->ws_y0; break;
        case H_CULL_B: if (g->ws_extra_y && ws_gameplay_active(g)) g->r[sites[i].reg] -= (uint32_t)(2 * g->ws_extra_y - g->ws_y0); break;
        case H_OAMY: if (g->ws_extra_y) {
            uint32_t p = g->r[sites[i].aux]; int32_t y = (int32_t)g->r[sites[i].reg];
            if ((p >> 24) == 3) { uint32_t k = (p & 0x7FFF) >> 3; ytab[k] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y); ystamp[k] = g->frame_count + 1; } }
            break;
        default: if (g->ws_extra && ws_gameplay_active(g)) ring_hook(g, &sites[i]); break;
        }
        return;
    }
}

int ws_bg_info(GBA *g, int bg, int *leftcols, int *cols, uint32_t *ext_off, int *layout_w, int *t0) {
    /* The 10 s expiry guards against a stale layer after a screen change. A native boss ending (SA2 zone boss after defeat) stops
     * redrawing its layers while the explosion/results play for much longer than that, yet the floor still lives in the wide buffer. */
    if (!g->ws_extra || !ws[bg].sptr || (g->frame_count > ws[bg].frame + 600 && !ws_final_stage(g))) return 0;
    /* Build 51: in the native view, a layer whose control word changed since it was redirected belongs to another screen (an ending
     * or cutscene set up straight after a wide stage): draw it from VRAM, not from the stage's stale wide buffer. SA_WSINFO_OLD=1. */
    if (!g->ws_act && (uint16_t)(cnt_reg(g, bg) & 0xFFFCu) != ws[bg].cnt && !SA_ENV_FLAG("SA_WSINFO_OLD")) return 0;
    uint32_t s = ws[bg].sptr;
    if (!is_ram(s)) return 0;
    uint32_t dest = peek32(g, s + 12);
    if (!IN_EXT(dest)) return 0;
    *leftcols = ws[bg].leftcols; *cols = ws[bg].cols; *t0 = ws[bg].t0;
    *ext_off = (dest - EXT_BASE);
    *layout_w = (int)(peek16(g, s + 20) * peek16(g, s + 60));
    return *cols > 0;
}

void ws_dbg(GBA *g, int b) { fprintf(stderr, "  ws[%d] sptr=%08X frame=%d dest=%08X full=%08X\n", b, ws[b].sptr, (int)ws[b].frame, ws[b].sptr && is_ram(ws[b].sptr) ? peek32(g, ws[b].sptr + 12) : 0, full_layer[b].s); }
int ws_layer_full(GBA *g, int bg) {
    uint32_t s = full_layer[bg].s;
    if (!s || !is_ram(s)) return 0;
    return peek32(g, s + 12) == full_layer[bg].dest && peek16(g, s + 46) == full_layer[bg].flags;
}

/* vertical geometry of a widened layer: first world tile row in the buffer, rows in the buffer, rows above the camera,
 * and the map height in tiles (0 if unknown) */
int ws_bg_rows(GBA *g, int bg, int *r0, int *rows, int *toprows, int *layout_h) {
    if (!ws[bg].rows) return 0;
    *r0 = ws[bg].r0; *rows = ws[bg].rows; *toprows = ws[bg].toprows;
    *layout_h = is_ram(ws[bg].sptr) ? (int)(peek16(g, ws[bg].sptr + 22) * peek16(g, ws[bg].sptr + 62)) : 0;
    return 1;
}

/* How many of the extra lines go above the screen: near the top/bottom of the map the extension shifts to the other side. */
int ws_top_ext(GBA *g) {
    int E = 2 * g->ws_extra_y, T = g->ws_extra_y;
    for (int b = 0; b < 4; b++) {
        int r0, rows, tr, lh; int lc, cc, ll, t0; uint32_t eo;
        if (!ws_bg_info(g, b, &lc, &cc, &eo, &ll, &t0) || !ws_bg_rows(g, b, &r0, &rows, &tr, &lh)) continue;
        uint16_t vv; memcpy(&vv, g->io + IO_BG0HOFS + b * 4 + 2, 2);
        int vf = vv & 7, wt = (r0 + tr) * 8 + vf;              /* world y of the native top line */
        int availTop = tr * 8 + vf, availBot = (rows - tr) * 8 - vf - 160;
        if (wt < availTop) availTop = wt;
        if (lh > 0 && lh * 8 - wt - 160 < availBot) availBot = lh * 8 - wt - 160;
        if (T > availTop) T = availTop;
        int B = E - T; if (B > availBot) { B = availBot < 0 ? 0 : availBot; T = E - B; if (T > availTop) T = availTop; }
        if (T < 0) T = 0; if (T > E) T = E;
        return T;
    }
    return g->ws_extra_y;
}

/* Final-boss / Super-boss stages, SA3 zone bosses (and SA2 / SA1 zone bosses once defeated / spawned) run in the native 240x160 view (their backgrounds and arenas are built for it):
 *   SA1  X-Zone (level 12) and The Moon (13)         gCurrentLevel  s8  at IWRAM 0x0300514C  (levels are zone*2 + act)
 *   SA2  XX Zone (28) and True Area 53 (29)           gCurrentLevel  s8  at IWRAM 0x030055B4  (levels are zone*4 + act)
 *   SA3 / SP  Altar Emerald (71) and Nonaggression (72)  gStageData.currentLevel u16 at IWRAM 0x030008AE
 * The three addresses are the decompilation globals; each is referenced from 149-219 literal pools in the matching ROM. */
static int ws_final_stage(GBA *g) {
    /* SA1 Zone 3 boss (Egg Ball, level 5) sits at the END of act 2 (ACT_BOSS = act 2): the act stays wide until the boss entity spawns.
     * CreateEntity_EggBall calls Bosses_SetCamBounds, which pans/locks gCamera.minX/maxX (s16 at +0x18/+0x1A of gCamera, IWRAM 0x030059D0)
     * to a ~350px arena; before that they span the whole map (0..7680). The pipes appear a moment later. */
    if (ws_game == 1) {
        int lv = (int8_t)g->iwram[0x514C];
        if (lv == 12 || lv == 13) return 1;
        if (lv == 5) { int16_t mn, mx; memcpy(&mn, g->iwram + 0x59E8, 2); memcpy(&mx, g->iwram + 0x59EA, 2); return mx > 0 && mx - mn < 1000; }
        return 0;
    }
    if (ws_game == 2) {
        int lv = (int8_t)g->iwram[0x55B4];
        if (lv == 28 || lv == 29) return 1;
        /* Zone bosses 1-6 (levels 2,6,..,22; ACT_BOSS = 2 of 4 slots): wide view until the boss is defeated. The defeat
         * (Player_DisableInputAndBossTimer) sets gStageFlags |= DISABLE_PAUSE_MENU|STAGE_FLAG__2|ACT_START at the instant
         * the destruction scene starts; STAGE_FLAG__2 (0x0002) is never set in a boss act before that. gStageFlags = IWRAM 0x03005424. */
        if (lv >= 0 && lv <= 22 && (lv & 3) == 2) { uint16_t sf; memcpy(&sf, g->iwram + 0x5424, 2); return (sf & 0x0002) != 0; }
        return 0;
    }
    if (ws_game == 3) {
        int lv = g->iwram[0x8AE] | (g->iwram[0x8AF] << 8);
        if (lv == 71 || lv == 72) return 1;
        /* Build 51: the staff credits replay stage scenes with gStageData.gameMode = GAME_MODE_CREDITS_DEMO (2, IWRAM 0x030008A3); the whole
         * ending / credits sequence stays at the native 240x160 (the wide view stretched the scenes and showed tiles around the slides).
         * SA_CREDITS_OLD=1: build 50. */
        if (g->iwram[0x8A3] == 2 && !SA_ENV_FLAG("SA_CREDITS_OLD")) return 1;
        /* Build 51: the bonus stages (ACT_BONUS_CAPSULE 8, ACT_BONUS_ENEMIES 9) are single-screen arenas like the zone bosses: their
         * backgrounds and walls end at the GBA screen's edges. SA_BONUSWIDE_OLD=1: build 50 (wide). */
        if (lv < 70 && (lv % 10 == 8 || lv % 10 == 9) && !SA_ENV_FLAG("SA_BONUSWIDE_OLD")) return 1;
        return lv < 70 && lv % 10 == 7;      /* SA3 ACT_BOSS = 7 of 10 slots per zone: Zone Bosses 1-6 (7, 17, ... 57) run at native size (tiles were invisible in the wide view) */
    }
    return 0;
}
int ws_gameplay_active(GBA *g) {
    if (!g->ws_extra) return 0;
    if (ws_final_stage(g)) return 0;
    { uint16_t dc; memcpy(&dc, g->io + IO_DISPCNT, 2); if ((dc & 7) >= 2) return 0;   /* special stages / bitmap & affine-only screens: always the native 240x160 (SA3 special stage is mode 2) */
      /* Special stages that do not use mode 2 (found in the decompilations; their level screens never look like this):
         SA1  special stage / intro: DISPCNT 0x1C40 / 0x1140, BG1 off  (every SA1 level turns BG1 on in camera init)
         SA2  special stage: DISPCNT 0x1641 / 0x9641, mode 1 with only BG1+BG2 and no WIN0 (the SA2 extra-stage level screen uses WIN0) */
      if (ws_game == 1 && !(dc & 0x0200)) return 0;
      if (ws_game == 2 && (dc & 7) == 1 && (dc & 0x0F00) == 0x0600 && !(dc & 0x2000)) return 0; }
    for (int b = 0; b < 4; b++) {
        if (!ws[b].sptr) continue;
        if (g->frame_count <= ws[b].frame + 2) return 1;
        /* Layers are not redrawn while paused / standing still: stay wide while the layer struct still points at the
         * wide buffer (it is overwritten as soon as another screen takes the layer), capped at 10 s of silence. */
        if (g->frame_count <= ws[b].frame + 600 && is_ram(ws[b].sptr)) {
            uint32_t d = peek32(g, ws[b].sptr + 12);
            if (IN_EXT(d) && (peek16(g, ws[b].sptr + 46) & 0x60) == 0x60 && (uint16_t)(cnt_reg(g, b) & 0xFFFCu) == ws[b].cnt) return 1;   /* a cutscene/menu that re-programs the layer's control word is not the level */
        }
    }
    return 0;
}

/* How many of the extra pixels go on the left: the camera clamps at the level edges, so the
 * extension shifts to the other side instead of showing empty space. */
int ws_left_ext(GBA *g) {
    int E = 2 * g->ws_extra, L = g->ws_extra;
    for (int b = 0; b < 4; b++) {
        int lc, cc, ll, t0; uint32_t eo;
        if (!ws_bg_info(g, b, &lc, &cc, &eo, &ll, &t0)) continue;
        uint16_t hv; memcpy(&hv, g->io + IO_BG0HOFS + b * 4, 2);
        int hofs3 = hv & 7, wl = (t0 + lc) * 8 + hofs3, lp = ll * 8;
        if (wl < L) L = wl;
        int R = E - L;
        if (lp > 0 && wl + 240 + R > lp) { R = lp - wl - 240; if (R < 0) R = 0; L = E - R; }
        int avail = lc * 8 + hofs3; if (L > avail) L = avail;
        if (L < 0) L = 0; if (L > E) L = E;
        return L;
    }
    return g->ws_extra;
}

