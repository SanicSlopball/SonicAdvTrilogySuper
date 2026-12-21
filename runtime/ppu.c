/* Scanline PPU. Renders gba_x in [-ws_extra, 240+ws_extra) so the view can be widened. */

#include "gba.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define TRANSP 0xFFFFu
static inline uint16_t R16(GBA *g, uint32_t o) { uint16_t v; memcpy(&v, g->io + o, 2); return v; }
static inline uint16_t PAL(GBA *g, uint32_t i) {
    uint16_t v; memcpy(&v, g->pram + ((i & 0x1FF) << 1), 2);
    if (__builtin_expect(!g->super_sonic_active, 1)) return v & 0x7FFF;
    return super_sonic_palette_color(g, i & 0x1FF, v & 0x7FFF);
}
static inline uint8_t VR8(GBA *g, uint32_t o) { return o < 0x18000 ? g->vram[o] : 0; }
static inline uint16_t VR16(GBA *g, uint32_t o) { return o + 1 < 0x18000 ? (uint16_t)(g->vram[o] | (g->vram[o + 1] << 8)) : 0; }

typedef struct { uint16_t color; uint8_t prio, flags; } ObjPix; /* flags: 1 present, 2 semitrans */

static uint16_t bgline[4][MAX_W];
static ObjPix objbuf[MAX_W];
static uint8_t objwin[MAX_W], winmask[MAX_W];

void ppu_frame_start(GBA *g) {
    for (int b = 0; b < 2; b++) for (int a = 0; a < 2; a++) {
        uint32_t v; memcpy(&v, g->io + (b ? 0x38 : 0x28) + a * 4, 4);
        g->bg_ref[b][a] = (uint32_t)((int32_t)(v << 4) >> 4);
    }
}


/* Colour of a text-BG texel at map position (x, y) (no scroll); 0x8000 = transparent. */
static uint16_t bg_texel(GBA *g, int bg, int x, int y) {
    uint16_t cnt = R16(g, IO_BG0CNT + bg * 2);
    uint32_t cbase = ((cnt >> 2) & 3) * 0x4000, sbase = ((cnt >> 8) & 31) * 0x800;
    int color256 = (cnt >> 7) & 1, size = (cnt >> 14) & 3;
    x &= (size & 1) ? 511 : 255; y &= (size & 2) ? 511 : 255;
    int tx = x >> 3, ty = y >> 3; uint32_t sb = 0;
    if (size == 1) sb = tx >> 5; else if (size == 2) sb = ty >> 5; else if (size == 3) sb = (tx >> 5) + 2 * (ty >> 5);
    uint16_t ent = VR16(g, sbase + sb * 0x800 + (((ty & 31) << 5) + (tx & 31)) * 2);
    int px = x & 7, py = y & 7; if (ent & 0x400) px = 7 - px; if (ent & 0x800) py = 7 - py;
    uint32_t tile = ent & 0x3FF, c;
    if (color256) { c = VR8(g, cbase + tile * 64 + py * 8 + px); return c ? PAL(g, c) : 0x8000; }
    c = VR8(g, cbase + tile * 32 + py * 4 + (px >> 1)); c = (px & 1) ? c >> 4 : c & 15;
    return c ? PAL(g, ((ent >> 12) << 4) + c) : 0x8000;
}
static int col_dist(uint16_t a, uint16_t b) {
    if ((a | b) & 0x8000) return ((a ^ b) & 0x8000) ? 24 : 0;
    return abs((a & 31) - (b & 31)) + abs(((a >> 5) & 31) - ((b >> 5) & 31)) + abs(((a >> 10) & 31) - ((b >> 10) & 31));
}
/* Is a 256-wide static layer horizontally seamless (its wrap boundary looks like any other tile boundary)? The game only ever
 * shows 240px of such layers, so art past the edges is often not designed to tile. Row-wise test, cached. */
static int layer_seamless(GBA *g, int bg) {
    static uint32_t key[4], when[4]; static int val[4];
    uint16_t cnt = R16(g, IO_BG0CNT + bg * 2);
    uint32_t sb = ((cnt >> 8) & 31) * 0x800;
    uint32_t k = cnt; for (int c = 0; c < 32; c++) k = k * 31 + VR16(g, sb + (4 * 32 + c) * 2) + VR16(g, sb + (14 * 32 + c) * 2) * 7;
    if (when[bg] && key[bg] == k && g->frame_count - when[bg] < 300) return val[bg];
    int seamy = 0, rows = 0;
    for (int y = 0; y < 256; y += 2) {
        int wrap = col_dist(bg_texel(g, bg, 255, y), bg_texel(g, bg, 0, y)), ref = 0, n = 0;
        for (int b = 1; b < 8; b++) { int x = (b * 32 - 1) & ~7; ref += col_dist(bg_texel(g, bg, x + 7, y), bg_texel(g, bg, x + 8, y)); n++; }
        double r = (double)ref / n; rows++;
        if (wrap > 2.0 * r + 2.5) seamy++;
    }
    int thr = (g->super_game == 1 && ((int8_t)g->iwram[0x514C] >> 1) == 1) ? 3 : 16;   /* SA1 Secret Base: the searchlight rays are cut by the wrap, so mirror even for a small seam */
    val[bg] = seamy * 100 < rows * thr; key[bg] = k; when[bg] = g->frame_count ? g->frame_count : 1;
    if (SA_ENV_FLAG("SA_WSLOG")) fprintf(stderr, "[seam] bg%d seamy rows %d/%d -> %s\n", bg, seamy, rows, val[bg] ? "tile" : "mirror");
    return val[bg];
}
static void render_text_bg(GBA *g, int bg, int W, int x0, int mirror, int clampy) {
    uint16_t cnt = R16(g, IO_BG0CNT + bg * 2);
    uint32_t cbase = ((cnt >> 2) & 3) * 0x4000, sbase = ((cnt >> 8) & 31) * 0x800;
    int color256 = (cnt >> 7) & 1, size = (cnt >> 14) & 3;
    uint32_t hofs = R16(g, IO_BG0HOFS + bg * 4) & 0x1FF, vofs = R16(g, IO_BG0HOFS + bg * 4 + 2) & 0x1FF;
    int hmask = (size & 2) ? 511 : 255;
    int y = (int)((vofs + g->ly) & hmask);
    if (clampy && (g->ly < 0 || g->ly >= 160)) {          /* extension lines of a complete static layer: extend its edge rows */
        int yy = (int)(vofs & hmask) + g->ly;
        y = yy < 0 ? 0 : yy > hmask ? hmask : yy;
    }
    uint16_t *out = bgline[bg];
    int cached_tx = -1000; uint16_t ent = 0;
    for (int i = 0; i < W; i++) {
        int32_t raw = (int32_t)hofs + (i - x0); int flipx = 0;
        uint32_t sx;
        if (mirror > 0 && !(size & 1)) {                /* reflect about 0 and U (ping-pong, period 2U): continuous at every seam, any scroll */
            int32_t P = 2 * mirror, r = raw % P; if (r < 0) r += P;
            if (r >= mirror) { sx = (uint32_t)(P - 1 - r); flipx = 1; } else sx = (uint32_t)r;
        } else sx = (uint32_t)raw & ((size & 1) ? 511 : 255);
        int tx = sx >> 3, ty = y >> 3;
        if (tx != cached_tx) {
            cached_tx = tx;
            uint32_t sb = 0;
            if (size == 1) sb = tx >> 5; else if (size == 2) sb = ty >> 5; else if (size == 3) sb = (tx >> 5) + 2 * (ty >> 5);
            ent = VR16(g, sbase + sb * 0x800 + (((ty & 31) << 5) + (tx & 31)) * 2);
        }
        int px = sx & 7, py = y & 7;
        if (flipx) px = 7 - px;
        if (ent & 0x400) px = 7 - px;
        if (ent & 0x800) py = 7 - py;
        uint32_t tile = ent & 0x3FF, c;
        if (color256) {
            c = VR8(g, cbase + tile * 64 + py * 8 + px);
            out[i] = c ? PAL(g, c) : TRANSP;
        } else {
            c = VR8(g, cbase + tile * 32 + py * 4 + (px >> 1));
            c = (px & 1) ? c >> 4 : c & 15;
            out[i] = c ? PAL(g, ((ent >> 12) << 4) + c) : TRANSP;
        }
    }
}


/* Which levels use the zoomed back layers (the rest keep the mirror / tile fill). Per-game choice made after reviewing every zone:
 *   SA1: Casino Paradise (zone 3) and Angel Island (zone 5)      gCurrentLevel s8 @0x0300514C, level = zone*2 + act (0-based zone)
 *   SA2: Cyber Track (zone 6)                                     gCurrentLevel s8 @0x030055B4, level = zone*4 + act
 *   SA3 / SP: none (mirror fill everywhere)
 * SA_BGZOOM_ALL=1 forces the zoom everywhere, SA_NOBGZOOM=1 nowhere. */
static int bg_zoom_level(GBA *g) {
    static int force = -1; if (force < 0) force = getenv("SA_BGZOOM_ALL") ? 1 : getenv("SA_NOBGZOOM") ? 0 : 2;
    if (force < 2) return force;
    if (g->super_game == 1) { int lv = (int8_t)g->iwram[0x514C], z = lv >> 1; return z == 2 || z == 4; }
    if (g->super_game == 2) { int lv = (int8_t)g->iwram[0x55B4], z = lv >> 2; return z == 5; }
    return 0;
}

/* Zoomed back layer: the layer is sampled at 1/Z of the screen pixel density (Z = W/240, uniform), so its own native
 * 240x160 picture fills the 16:9 canvas and a 256/512-wide map no longer wraps inside the view. Scroll is compensated
 * (offset / Z) so the layer moves across the screen at its original speed, and the vertical anchor row (SA_BGZ_ANCHOR,
 * default 100) keeps the same screen line as the foreground. */
/* exact floor() for the small ranges used here, without the libm call per pixel */
static inline int ffloor_i(double x) { int i = (int)x; return i - (x < (double)i); }
static void render_text_bg_zoom(GBA *g, int bg, int W) {
    uint16_t cnt = R16(g, IO_BG0CNT + bg * 2);
    uint32_t cbase = ((cnt >> 2) & 3) * 0x4000, sbase = ((cnt >> 8) & 31) * 0x800;
    int color256 = (cnt >> 7) & 1, size = (cnt >> 14) & 3;
    uint32_t hofs = R16(g, IO_BG0HOFS + bg * 4) & 0x1FF, vofs = R16(g, IO_BG0HOFS + bg * 4 + 2) & 0x1FF;
    static int anchor = -1; if (anchor < 0) anchor = getenv("SA_BGZ_ANCHOR") ? atoi(getenv("SA_BGZ_ANCHOR")) : 100;
    double Z = (double)W / 240.0;
    int hmask = (size & 1) ? 511 : 255, vmask = (size & 2) ? 511 : 255;
    /* scroll compensation is relative to the layer's position when it came on screen: its absolute map position stays
     * where the game put it, only the change of scroll is divided by Z (so it still crosses the screen at the original speed) */
    static struct { int h, v; uint64_t frame; uint16_t cnt; } ref[4];
    if (g->frame_count > ref[bg].frame + 2 || ref[bg].cnt != (cnt & 0xFFFC)) { ref[bg].h = (int)hofs; ref[bg].v = (int)vofs; ref[bg].cnt = cnt & 0xFFFC; }
    ref[bg].frame = g->frame_count;
    double hs = ref[bg].h + (double)((((int)hofs - ref[bg].h + 256) & 511) - 256) / Z, vs = ref[bg].v + (double)((((int)vofs - ref[bg].v + 256) & 511) - 256) / Z;
    double v = ((double)g->ly - anchor) / Z + anchor + vs;
    int yy = ffloor_i(v);
    /* The zoomed view reaches ~18 rows below the native bottom edge. Where the native view would not yet wrap past the end of the map,
     * do not let those extra rows wrap to the top of the map (the SA2 port clamps its background scroll for the same reason, e.g.
     * Hot Crater / Music Plant / Ice Paradise): hold the last map row instead. Where the original itself wraps, keep wrapping. */
    if (!(size & 2) || size == 2) { int H = vmask + 1; if (yy >= H && vs + 160 <= H && !SA_ENV_FLAG("SA_NOBGCLAMP")) yy = H - 1; }
    int y = yy & vmask;
    uint16_t *out = bgline[bg];
    int cached_tx = -1000; uint16_t ent = 0;
    for (int i = 0; i < W; i++) {
        double u = ((double)i - W / 2.0) / Z + 120.0 + hs;
        uint32_t sx = (uint32_t)ffloor_i(u) & hmask;
        int tx = sx >> 3, ty = y >> 3;
        if (tx != cached_tx) {
            cached_tx = tx;
            uint32_t sb = 0;
            if (size == 1) sb = tx >> 5; else if (size == 2) sb = ty >> 5; else if (size == 3) sb = (tx >> 5) + 2 * (ty >> 5);
            ent = VR16(g, sbase + sb * 0x800 + (((ty & 31) << 5) + (tx & 31)) * 2);
        }
        int px = sx & 7, py = y & 7;
        if (ent & 0x400) px = 7 - px;
        if (ent & 0x800) py = 7 - py;
        uint32_t tile = ent & 0x3FF, c;
        if (color256) { c = VR8(g, cbase + tile * 64 + py * 8 + px); out[i] = c ? PAL(g, c) : TRANSP; }
        else { c = VR8(g, cbase + tile * 32 + py * 4 + (px >> 1)); c = (px & 1) ? c >> 4 : c & 15; out[i] = c ? PAL(g, ((ent >> 12) << 4) + c) : TRANSP; }
    }
}

/* Fit mode U for a line-program layer that holds one 240x160 picture and nothing beyond it (SA1 Angel Island): the picture the
 * GBA screen shows (map origin h,v from the program's native line 0) is scaled uniformly by W/240 so its full width fills the
 * view; vertically the centre rows are shown (canvas line H/2 = picture row 80). Nearest-neighbour, like every other layer. */
static int zoom_top;   /* extra lines above the GBA screen in this composition */
/* Fit mode N (build 51): the layer as the GBA drew it on its 160 lines (each line's own HOFS / VOFS from the snapshots), scaled
 * uniformly by H/160 (1.5x): canvas line y0 + 80 and column x0 + 120 are the GBA screen's centre. Used where the art ends just
 * past what the GBA shows (SA3 hubs, Chaos Angel outdoor). Nearest-neighbour, like every other layer. */
int ppu_snap_io16(int line, int off);
static int nzoom_top;
static int stage_timer_running;   /* build 57: the HUD's stage timer advanced this frame (see ppu_frame_begin) */
static void render_native_zoom(GBA *g, int bg, int W, int H) {
    double Z = H / 160.0;
    int C = g->ly + nzoom_top, n = 80 + ffloor_i(((double)C + 0.5 - (g->ws_y0 + 80)) / Z);
    if (n < 0) n = 0; if (n > 159) n = 159;
    int h0 = ppu_snap_io16(n, 0x10 + bg * 4) & 0x1FF, v0 = ppu_snap_io16(n, 0x12 + bg * 4) & 0x1FF;
    uint16_t cnt = R16(g, IO_BG0CNT + bg * 2);
    uint32_t cbase = ((cnt >> 2) & 3) * 0x4000, sbase = ((cnt >> 8) & 31) * 0x800;
    int color256 = (cnt >> 7) & 1, size = (cnt >> 14) & 3, hmask = (size & 1) ? 511 : 255, vmask = (size & 2) ? 511 : 255;
    int y = (v0 + n) & vmask, ty = y >> 3, py = y & 7;
    uint16_t *out = bgline[bg]; int cached_tx = -1000; uint16_t ent = 0;
    for (int i = 0; i < W; i++) {
        uint32_t sx = (uint32_t)(h0 + 120 + ffloor_i(((double)i + 0.5 - (g->ws_x0 + 120)) / Z)) & hmask;
        int tx = sx >> 3;
        if (tx != cached_tx) { cached_tx = tx; uint32_t sb = 0;
            if (size == 1) sb = tx >> 5; else if (size == 2) sb = ty >> 5; else if (size == 3) sb = (tx >> 5) + 2 * (ty >> 5);
            ent = VR16(g, sbase + sb * 0x800 + (((ty & 31) << 5) + (tx & 31)) * 2); }
        int px = sx & 7, qy = py; if (ent & 0x400) px = 7 - px; if (ent & 0x800) qy = 7 - qy;
        uint32_t tile = ent & 0x3FF, c;
        if (color256) { c = VR8(g, cbase + tile * 64 + qy * 8 + px); out[i] = c ? PAL(g, c) : TRANSP; }
        else { c = VR8(g, cbase + tile * 32 + qy * 4 + (px >> 1)); c = (px & 1) ? c >> 4 : c & 15; out[i] = c ? PAL(g, ((ent >> 12) << 4) + c) : TRANSP; }
    }
}
static void render_pic_zoom(GBA *g, int bg, int W, int H) {
    int h0, v0; if (!bgprog_zoom_origin(bg, &h0, &v0)) { h0 = R16(g, IO_BG0HOFS + bg * 4) & 0x1FF; v0 = 0; }
    uint16_t cnt = R16(g, IO_BG0CNT + bg * 2);
    uint32_t cbase = ((cnt >> 2) & 3) * 0x4000, sbase = ((cnt >> 8) & 31) * 0x800;
    int color256 = (cnt >> 7) & 1, size = (cnt >> 14) & 3, hmask = (size & 1) ? 511 : 255, vmask = (size & 2) ? 511 : 255;
    double Z = (double)W / 240.0;
    int C = g->ly + zoom_top, row = v0 + 80 + ffloor_i(((double)C + 0.5 - H / 2.0) / Z);
    int y = row & vmask, ty = y >> 3, py = y & 7;
    uint16_t *out = bgline[bg]; int cached_tx = -1000; uint16_t ent = 0;
    for (int i = 0; i < W; i++) {
        uint32_t sx = (uint32_t)(h0 + 120 + ffloor_i(((double)i + 0.5 - W / 2.0) / Z)) & hmask;
        int tx = sx >> 3;
        if (tx != cached_tx) { cached_tx = tx; uint32_t sb = 0;
            if (size == 1) sb = tx >> 5; else if (size == 2) sb = ty >> 5; else if (size == 3) sb = (tx >> 5) + 2 * (ty >> 5);
            ent = VR16(g, sbase + sb * 0x800 + (((ty & 31) << 5) + (tx & 31)) * 2); }
        int px = sx & 7, qy = py; if (ent & 0x400) px = 7 - px; if (ent & 0x800) qy = 7 - qy;
        uint32_t tile = ent & 0x3FF, c;
        if (color256) { c = VR8(g, cbase + tile * 64 + qy * 8 + px); out[i] = c ? PAL(g, c) : TRANSP; }
        else { c = VR8(g, cbase + tile * 32 + qy * 4 + (px >> 1)); c = (px & 1) ? c >> 4 : c & 15; out[i] = c ? PAL(g, ((ent >> 12) << 4) + c) : TRANSP; }
    }
}

/* Widened level layer. The game blits the visible block screen-relative (not as a ring): buffer column 0 / row 0 hold
 * world tile (t0, r0) = (camera tile - leftcols, camera tile - toprows); BGxHOFS/VOFS only carry the fine scroll (0..7). */
static void render_wide_text_bg(GBA *g, int bg, int W, int x0, int leftcols, int cols, uint32_t ext_off, int layout_w, int t0) {
    uint16_t cnt = R16(g, IO_BG0CNT + bg * 2);
    uint32_t cbase = ((cnt >> 2) & 3) * 0x4000;
    int color256 = (cnt >> 7) & 1;
    uint32_t hofs = R16(g, IO_BG0HOFS + bg * 4) & 7, vofs = R16(g, IO_BG0HOFS + bg * 4 + 2) & 7;
    uint16_t *out = bgline[bg];
    int r0 = 0, nrows = 32, toprows = 0, layout_h = 0;
    if (!ws_bg_rows(g, bg, &r0, &nrows, &toprows, &layout_h)) { r0 = 0; nrows = 32; toprows = 0; layout_h = 0; }
    int my = toprows * 8 + (int)vofs + g->ly, ty = my >> 3, py0 = my & 7;
    if (my < 0 || ty >= nrows || r0 + ty < 0 || (layout_h > 0 && r0 + ty >= layout_h)) { for (int i = 0; i < W; i++) out[i] = TRANSP; return; }
    const uint8_t *row = g->vram_ext + ext_off + ty * 256;
    for (int i = 0; i < W; i++) {
        int mx = leftcols * 8 + (int)hofs + (i - x0);
        int tx = mx >> 3;
        out[i] = TRANSP;
        if (mx < 0 || tx >= cols) continue;
        int world = t0 + tx;
        if (world < 0 || (layout_w > 0 && world >= layout_w)) continue;
        uint16_t ent; memcpy(&ent, row + tx * 2, 2);
        int px = mx & 7, py = py0;
        if (ent & 0x400) px = 7 - px;
        if (ent & 0x800) py = 7 - py;
        uint32_t tile = ent & 0x3FF, c;
        if (color256) { c = VR8(g, cbase + tile * 64 + py * 8 + px); out[i] = c ? PAL(g, c) : TRANSP; }
        else { c = VR8(g, cbase + tile * 32 + py * 4 + (px >> 1)); c = (px & 1) ? c >> 4 : c & 15; out[i] = c ? PAL(g, ((ent >> 12) << 4) + c) : TRANSP; }
    }
}

static void render_affine_bg(GBA *g, int bg, int W, int x0) {
    uint16_t cnt = R16(g, IO_BG0CNT + bg * 2);
    uint32_t cbase = ((cnt >> 2) & 3) * 0x4000, sbase = ((cnt >> 8) & 31) * 0x800;
    int size = 128 << ((cnt >> 14) & 3), wrap = (cnt >> 13) & 1, tiles = size >> 3;
    int b = bg - 2;
    int32_t pa = (int16_t)R16(g, IO_BG2PA + b * 0x10), pc = (int16_t)R16(g, IO_BG2PA + b * 0x10 + 4);
    int32_t rx = (int32_t)g->bg_ref[b][0], ry = (int32_t)g->bg_ref[b][1];
    uint16_t *out = bgline[bg];
    for (int i = 0; i < W; i++) {
        int32_t xx = i - x0;
        int32_t px = (rx + pa * xx) >> 8, py = (ry + pc * xx) >> 8;
        if (wrap) { px &= size - 1; py &= size - 1; }
        else if (px < 0 || py < 0 || px >= size || py >= size) { out[i] = TRANSP; continue; }
        uint32_t tile = VR8(g, sbase + (py >> 3) * tiles + (px >> 3));
        uint32_t c = VR8(g, cbase + tile * 64 + (py & 7) * 8 + (px & 7));
        out[i] = c ? PAL(g, c) : TRANSP;
    }
}

static void render_bitmap_bg(GBA *g, int mode, int W, int x0) {
    uint16_t *out = bgline[2];
    uint16_t dc = R16(g, IO_DISPCNT);
    int y = g->vcount;
    for (int i = 0; i < W; i++) {
        int x = i - x0; out[i] = TRANSP;
        if (mode == 3) { if (x >= 0 && x < 240) out[i] = VR16(g, (y * 240 + x) * 2) & 0x7FFF; }
        else if (mode == 4) { if (x >= 0 && x < 240) { uint32_t c = VR8(g, ((dc & 0x10) ? 0xA000 : 0) + y * 240 + x); out[i] = c ? PAL(g, c) : TRANSP; } }
        else if (mode == 5) { if (x >= 0 && x < 160 && y < 128) out[i] = VR16(g, ((dc & 0x10) ? 0xA000 : 0) + (y * 160 + x) * 2) & 0x7FFF; }
    }
}

static const uint8_t obj_w[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
static const uint8_t obj_h[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};

static unsigned *dbg_tot, *dbg_ex;
static void dbg_print(void) { fprintf(stderr, "[oam exact] %u / %u\n", *dbg_ex, *dbg_tot); }
static void atexit_hook(unsigned *t, unsigned *e) { dbg_tot = t; dbg_ex = e; atexit(dbg_print); }
/* Build 55: the SA3/SP zone-select room (level 1) draws its zone screens as priority-0 sprites in the top band (y ~0-32, x >= 48 on
 * the GBA screen), like the HUD. Treated as HUD they were pulled to the corners of the wide view, off their monitors. There they are
 * level objects; the room's real HUD (ring / key counters) sits at x < 48. SA_ROOMSPR_OLD=1: build 54. */
static int room_world_spr(GBA *g, int x, int w) {
    if (ws_game != 3 || (g->iwram[0x8AE] | (g->iwram[0x8AF] << 8)) != 1 || SA_ENV_FLAG("SA_ROOMSPR_OLD")) return 0;
    return x + w / 2 >= 48;
}
static void render_objs(GBA *g, int W, int x0, int mode) {
    memset(objbuf, 0, sizeof(ObjPix) * W);
    memset(objwin, 0, W);
    int ws_on = g->ws_act;
    uint16_t dc = R16(g, IO_DISPCNT);
    int oneD = (dc >> 6) & 1;
    uint32_t tbase = mode >= 3 ? 0x14000 : 0x10000;
    int line = g->ly;
    /* HUD groups: priority-0 sprites that touch (digits of one counter) move together, decided by the group's centre,
       so a centred timer is not torn apart into both corners. Wide groups fall back to the per-sprite rule. */
    static int hud_dx[128], hud_set_c = 0; static uint64_t hud_key = ~0ull;   /* cluster precompute is per frame, not per scanline */
    int hud_set = 0;
    uint64_t cur_key = ((uint64_t)g->frame_count << 24) ^ ((uint64_t)(unsigned)x0 << 12) ^ (uint64_t)W;
    /* Build 57: priority-0 sprites that form one block with a level object are level objects, whole. Every touching priority-0 sprite is
     * grouped (the band test above looks only at the bands); a group is HUD-like only if it lies fully on the GBA screen, inside a top or
     * bottom band, and is no taller than a HUD counter. Tunnel covers (SA3 Ocean Base, SA1 Egg Rocket) are blocks of priority-0 sprites that
     * reach into the middle of the screen or off its edge: before, their band rows were moved to the wide view's corners / edges (torn
     * covers) while the rest stayed. SA_HUDGROUP_OLD=1: build 56. */
    static uint8_t lvl_obj[128]; static uint64_t lvl_key = ~0ull;
    if (lvl_key != cur_key) { lvl_key = cur_key; memset(lvl_obj, 0, sizeof lvl_obj);
        if (g->ws_extra && ws_on && !SA_ENV_FLAG("SA_HUDGROUP_OLD")) {
            int X0[128], X1[128], Y0[128], Y1[128], P[128], OK[128], PB[128];
            int right = 240 + 2 * g->ws_extra - x0, slack = (512 - (240 + 2 * g->ws_extra)) / 2, thr = right + (slack > 0 ? slack : 0); if (thr > 511) thr = 511;
            for (int n = 0; n < 128; n++) { uint16_t a0, a1, a2; memcpy(&a0, g->oam + n * 8, 2); memcpy(&a1, g->oam + n * 8 + 2, 2); memcpy(&a2, g->oam + n * 8 + 4, 2);
                P[n] = n; OK[n] = 0; int affine = (a0 >> 8) & 1, shape = (a0 >> 14) & 3;
                if (affine || ((a0 >> 9) & 1) || ((a0 >> 10) & 3) || shape == 3 || ((a2 >> 10) & 3)) continue;
                int w = obj_w[shape][a1 >> 14], h = obj_h[shape][a1 >> 14], x = a1 & 511, y = a0 & 255; if (x >= thr) x -= 512; if (y >= 192) y -= 256;
                if (x + w <= -64 || x >= 304 || y + h <= -64 || y >= 176) continue;
                OK[n] = 1; X0[n] = x; X1[n] = x + w; Y0[n] = y; Y1[n] = y + h; PB[n] = a2 >> 12; }
            /* one block = touching sprites drawn with the same palette (an object's pieces share it; the HUD uses its own, so a HUD
               counter next to a cover is not swallowed by it) */
            for (int i = 0; i < 128; i++) if (OK[i]) for (int j = i + 1; j < 128; j++) if (OK[j] && PB[i] == PB[j] && X0[i] <= X1[j] + 2 && X0[j] <= X1[i] + 2 && Y0[i] <= Y1[j] + 2 && Y0[j] <= Y1[i] + 2) {
                int ri = i, rj = j; while (P[ri] != ri) ri = P[ri]; while (P[rj] != rj) rj = P[rj]; if (ri != rj) P[rj] = ri; }
            int gx0[128], gx1[128], gy0[128], gy1[128]; for (int n = 0; n < 128; n++) { gx0[n] = gy0[n] = 9999; gx1[n] = gy1[n] = -9999; }
            for (int n = 0; n < 128; n++) if (OK[n]) { int r = n; while (P[r] != r) r = P[r];
                if (X0[n] < gx0[r]) gx0[r] = X0[n]; if (X1[n] > gx1[r]) gx1[r] = X1[n]; if (Y0[n] < gy0[r]) gy0[r] = Y0[n]; if (Y1[n] > gy1[r]) gy1[r] = Y1[n]; }
            int topb = g->super_game >= 2 ? 68 : 44;
            for (int n = 0; n < 128; n++) if (OK[n]) { int r = n; while (P[r] != r) r = P[r];
                int onscreen = gx0[r] >= -8 && gx1[r] <= 248 && gy0[r] >= -8 && gy1[r] <= 168, tall = gy1[r] - gy0[r] > 48;
                int band = gy1[r] <= topb || gy0[r] >= 112;
                /* off the GBA screen only counts while the timer runs: at act start the HUD itself slides in from off-screen */
                if ((!onscreen && stage_timer_running) || tall || !band) lvl_obj[n] = 1;
                if (SA_ENV_FLAG("SA_LVLDBG") && r == n) fprintf(stderr, "[grp] f%u %d,%d-%d,%d %s\n", (unsigned)g->frame_count, gx0[r], gy0[r], gx1[r], gy1[r], lvl_obj[n] ? "LEVEL" : "hud"); }
        } }
    if (g->ws_extra && ws_on && hud_key == cur_key) hud_set = hud_set_c;
    else if (g->ws_extra && ws_on) {
        int gx0[128], gx1[128], gcy[128], par[128], ok[128];
        int right = 240 + 2 * g->ws_extra - x0, slack = (512 - (240 + 2 * g->ws_extra)) / 2, thr = right + (slack > 0 ? slack : 0); if (thr > 511) thr = 511;
        for (int n = 0; n < 128; n++) {
            uint16_t a0, a1, a2; memcpy(&a0, g->oam + n * 8, 2); memcpy(&a1, g->oam + n * 8 + 2, 2); memcpy(&a2, g->oam + n * 8 + 4, 2);
            par[n] = n; ok[n] = 0;
            int affine = (a0 >> 8) & 1, shape = (a0 >> 14) & 3;
            if (affine || ((a0 >> 9) & 1) || ((a0 >> 10) & 3) || shape == 3 || ((a2 >> 10) & 3)) continue;
            int w = obj_w[shape][a1 >> 14], h = obj_h[shape][a1 >> 14], x = a1 & 511, y = a0 & 255; if (x >= thr) x -= 512; if (y >= 192) y -= 256;
            { int cyy = y + h / 2, top = g->super_game >= 2 ? 52 : 28;   /* SA2/SA3: the key / token counters sit just below the ring HUD */
              if (cyy >= top && cyy <= 140) continue; }   /* HUD lives in the top/bottom bands only: mid-screen priority-0 sprites (tunnel doors, foreground objects) belong to the level */
            if (y + h / 2 < 52 && room_world_spr(g, x, w)) continue;
            if (lvl_obj[n]) continue;
            ok[n] = 1; gx0[n] = x; gx1[n] = x + w; gcy[n] = y + h / 2;
        }
        for (int i = 0; i < 128; i++) if (ok[i]) for (int j = i + 1; j < 128; j++) if (ok[j] && abs(gcy[i] - gcy[j]) <= 8 && gx0[i] <= gx1[j] + 4 && gx0[j] <= gx1[i] + 4) {
            int ri = i, rj = j; while (par[ri] != ri) ri = par[ri]; while (par[rj] != rj) rj = par[rj]; if (ri != rj) par[rj] = ri; }
        int mn[128], mx[128]; for (int n = 0; n < 128; n++) { mn[n] = 9999; mx[n] = -9999; }
        for (int n = 0; n < 128; n++) if (ok[n]) { int r = n; while (par[r] != r) r = par[r]; if (gx0[n] < mn[r]) mn[r] = gx0[n]; if (gx1[n] > mx[r]) mx[r] = gx1[n]; }
        for (int n = 0; n < 128; n++) { hud_dx[n] = 0; if (!ok[n]) continue; int r = n; while (par[r] != r) r = par[r];
            int c = (mn[r] + mx[r]) / 2, cx = c;   /* a group always moves as one unit (a split label tears apart in the wide view) */
            hud_dx[n] = cx < 100 ? -x0 : cx > 140 ? (W - 240) - x0 : 0; }
        hud_set = 1; hud_set_c = 1; hud_key = cur_key;
    }
    for (int n = 0; n < 128; n++) {
        uint16_t a0, a1, a2; memcpy(&a0, g->oam + n * 8, 2); memcpy(&a1, g->oam + n * 8 + 2, 2); memcpy(&a2, g->oam + n * 8 + 4, 2);
        int affine = (a0 >> 8) & 1, dbl = (a0 >> 9) & 1;
        if (!affine && dbl) continue;
        int omode = (a0 >> 10) & 3; if (omode == 3) continue;
        int shape = (a0 >> 14) & 3; if (shape == 3) continue;
        int w = obj_w[shape][a1 >> 14], h = obj_h[shape][a1 >> 14];
        int bw = w, bh = h; if (affine && dbl) { bw *= 2; bh *= 2; }
        int y = a0 & 255, x = a1 & 511;
        {   /* 9-bit OAM x: split the 512px wrap so the window is centred on the visible canvas [-x0, 240 + 2*extra - x0) */
            int thr = 256;
            if (ws_on) { int right = 240 + 2 * g->ws_extra - x0, slack = (512 - (240 + 2 * g->ws_extra)) / 2; thr = right + (slack > 0 ? slack : 0); if (thr > 511) thr = 511; }
            if (x >= thr) x -= 512; }
        int roomw = (!affine && omode == 0 && ((a0 & 255) < 52 || (a0 & 255) >= 224) && room_world_spr(g, x, w)) || lvl_obj[n];
        if (g->ws_extra && ws_on && !affine && omode == 0 && ((a2 >> 10) & 3) == 0 && !roomw) { if (hud_set) x += hud_dx[n]; else { int cx = x + w / 2; if (cx < 100) x -= x0; else if (cx > 140) x += (W - 240) - x0; } }
        { static unsigned tot, ex; static int reg; if (!reg && SA_ENV_FLAG("SA_WSLOG")) { reg = 1; atexit_hook(&tot, &ex); } if (n == 0) {} tot++; ex += (g->oam_ty_ok[n] != 0); }
        int exact = ws_on && g->ws_extra_y && g->oam_ty_ok[n], ysig = exact ? g->oam_ty[n] : 0;   /* exact signed Y when the builder was hooked */
        if (g->ws_extra_y && ws_on && !affine && omode == 0 && ((a2 >> 10) & 3) == 0 && !roomw) {      /* HUD sprites follow the new top/bottom edges */
            int ys = exact ? ysig : (y >= 192 ? y - 256 : y), cy = ys + h / 2, delta = 0;
            if (cy < (g->super_game == 2 ? 52 : 28)) delta = -g->ws_y0; else if (cy > 140) delta = 2 * g->ws_extra_y - g->ws_y0;
            if (delta) { if (exact) ysig += delta; else y = (y + delta) & 255; }
        }
        int dy = exact ? line - ysig : (line - y) & 255;
        if (dy < 0 || dy >= bh) continue;
        int c256 = (a0 >> 13) & 1, prio = (a2 >> 10) & 3, pb = a2 >> 12;
        uint32_t tile = a2 & 0x3FF;
        int tw = w >> 3;
        int32_t pa = 0, pbm = 0, pc = 0, pd = 0;
        if (affine) {
            int grp = (a1 >> 9) & 31;
            pa = (int16_t)(g->oam[grp * 32 + 6] | (g->oam[grp * 32 + 7] << 8));
            pbm = (int16_t)(g->oam[grp * 32 + 14] | (g->oam[grp * 32 + 15] << 8));
            pc = (int16_t)(g->oam[grp * 32 + 22] | (g->oam[grp * 32 + 23] << 8));
            pd = (int16_t)(g->oam[grp * 32 + 30] | (g->oam[grp * 32 + 31] << 8));
        }
        int hflip = !affine && ((a1 >> 12) & 1), vflip = !affine && ((a1 >> 13) & 1);
        for (int bx = 0; bx < bw; bx++) {
            int sx = x + bx + x0;
            if (sx < 0 || sx >= W) continue;
            int tx, ty;
            if (affine) {
                int ddx = bx - bw / 2, ddy = dy - bh / 2;
                tx = ((pa * ddx + pbm * ddy) >> 8) + w / 2;
                ty = ((pc * ddx + pd * ddy) >> 8) + h / 2;
                if (tx < 0 || ty < 0 || tx >= w || ty >= h) continue;
            } else {
                tx = hflip ? w - 1 - bx : bx; ty = vflip ? h - 1 - dy : dy;
            }
            uint32_t t = oneD ? tile + (ty >> 3) * tw * (c256 ? 2 : 1) + (tx >> 3) * (c256 ? 2 : 1)
                              : tile + (ty >> 3) * 32 + (tx >> 3) * (c256 ? 2 : 1);
            uint32_t col;
            if (c256) col = VR8(g, tbase + (t & 0x3FF) * 32 + (ty & 7) * 8 + (tx & 7));
            else {
                uint32_t v = VR8(g, tbase + (t & 0x3FF) * 32 + (ty & 7) * 4 + ((tx & 7) >> 1));
                col = (tx & 1) ? v >> 4 : v & 15;
            }
            if (!col) continue;
            if (omode == 2) { objwin[sx] = 1; continue; }
            ObjPix *p = &objbuf[sx];
            if (p->flags && p->prio <= prio) continue;
            p->color = c256 ? PAL(g, 256 + col) : PAL(g, 256 + pb * 16 + col);
            p->prio = (uint8_t)prio; p->flags = 1 | (omode == 1 ? 2 : 0);
        }
    }
}

static inline uint32_t to_rgb(uint16_t c) {
    uint32_t r = c & 31, gg = (c >> 5) & 31, b = (c >> 10) & 31;
    return 0xFF000000u | (((r << 3) | (r >> 2)) << 16) | (((gg << 3) | (gg >> 2)) << 8) | ((b << 3) | (b >> 2));
}
static inline uint16_t blend(uint16_t a, uint16_t b, int ea, int eb) {
    int r = ((a & 31) * ea + (b & 31) * eb) >> 4, gg = (((a >> 5) & 31) * ea + ((b >> 5) & 31) * eb) >> 4, bl = (((a >> 10) & 31) * ea + ((b >> 10) & 31) * eb) >> 4;
    if (r > 31) r = 31; if (gg > 31) gg = 31; if (bl > 31) bl = 31;
    return (uint16_t)(r | (gg << 5) | (bl << 10));
}

/* v48: layers whose scroll for the current canvas line comes from a background line program (bgprog.c). Such a layer is drawn
 * 1:1 from its own registers on every canvas line: no mirroring, no reflecting, no edge rows, no zoom. */
static unsigned bgp_line_mask, bgp_zoom_mask, bgp_nzoom_mask, bgp_nclip_mask; static int zoom_H = 240;
/* v48: window "beams". A window whose left / right edge moves along a straight line from native line to line (SA1 Secret Base and
 * SA2 Ice Paradise searchlights: triangles written to WINxH per line) is continued along the same rays into the extra lines and
 * past the native left / right border, instead of repeating the edge line as a rectangle. Fitted per frame from the lines the
 * GBA drew; native lines whose edge is inside the screen keep their exact register value. SA_WIN_OLD=1: v47. */
static struct { int ok, lf, rf, exact; double al, bl, ar, br; } wfit[2];
static int wfit_on;
static void render_line_now(GBA *g, int y);
void ppu_render_line(GBA *g, int y) { render_line_now(g, y); }
static void render_line_now(GBA *g, int y) {
    int W = g->screen_w, x0 = g->ws_x0;
    g->ly = y;
    uint32_t *fb = g->fb + (y + g->ws_y0) * W;
    uint16_t dc = R16(g, IO_DISPCNT);
    int mode = dc & 7;
    if (dc & 0x80) { for (int i = 0; i < W; i++) fb[i] = 0xFFFFFFFF; goto done; }
    int ws_on_bg = g->ws_act;
    int en[4] = {(dc >> 8) & 1, (dc >> 9) & 1, (dc >> 10) & 1, (dc >> 11) & 1};
    static int dbg_mask = -2;
    if (dbg_mask == -2) { const char *e = getenv("SA_LAYERS"); dbg_mask = e ? (int)strtol(e, 0, 16) : -1; }
    if (dbg_mask != -1) for (int b = 0; b < 4; b++) if (!(dbg_mask & (1 << b))) en[b] = 0;
    if (dbg_mask != -1 && !(dbg_mask & 16)) dc &= ~0x1000;
    switch (mode) {
    case 0: for (int b = 0; b < 4; b++) if (en[b]) {
                int lc, cc, ll, t0; uint32_t eo;
                { static int dbg = -1; if (dbg < 0) dbg = getenv("SA_BGDBG") ? 1 : 0; if (dbg && y == 80 && !(g->frame_count % 120)) { uint16_t c = R16(g, IO_BG0CNT + b * 2); fprintf(stderr, "BGDBG f%d b%d cnt=%04X hofs=%d vofs=%d info=%d full=%d seamless=%d act=%d\n", (int)g->frame_count, b, c, R16(g, IO_BG0HOFS + b * 4), R16(g, IO_BG0HOFS + b * 4 + 2), ws_bg_info(g, b, &lc, &cc, &eo, &ll, &t0), ws_layer_full(g, b), layer_seamless(g, b), ws_on_bg); { extern void ws_dbg(GBA *, int); ws_dbg(g, b); } } }
                if (bgp_nzoom_mask & (1u << b)) { render_native_zoom(g, b, W, zoom_H); continue; }
                if (bgp_zoom_mask & bgp_line_mask & (1u << b)) { render_pic_zoom(g, b, W, zoom_H); continue; }
                if (bgp_line_mask & (1u << b)) { render_text_bg(g, b, W, x0, 0, 0); continue; }
                /* v48: no mirroring, reflecting or zoom for background layers any more: a layer without a line program this frame
                   is drawn 1:1 from its own registers (the decomp's wide build does the same). SA_BG_LEGACY=1: the v47 fills. */
                if (ws_on_bg && !SA_ENV_FLAG("SA_BG_LEGACY") && !ws_bg_info(g, b, &lc, &cc, &eo, &ll, &t0)) { render_text_bg(g, b, W, x0, 0, 0); continue; }
                { int bz = bg_zoom_level(g);
                  if (bz && ws_on_bg && !ws_bg_info(g, b, &lc, &cc, &eo, &ll, &t0) && (R16(g, IO_BG0CNT + b * 2) & 3) >= 2) { render_text_bg_zoom(g, b, W); continue; } }
                if (ws_bg_info(g, b, &lc, &cc, &eo, &ll, &t0)) render_wide_text_bg(g, b, W, x0, lc, cc, eo, ll, t0);
                else if (ws_on_bg && ws_layer_full(g, b)) {   /* complete 32x32 layer: tile it (or reflect it if its art does not wrap) */
                    int U = 0;
                    if (!(R16(g, IO_BG0CNT + b * 2) & 0x4000) && !layer_seamless(g, b)) U = ((R16(g, IO_BG0HOFS + b * 4) & 0x1FF) < 16) ? 240 : 256;
                    { int sly = g->ly; if ((R16(g, IO_BG0CNT + b * 2) & 3) >= 2 && !SA_ENV_FLAG("SA_NOVREFLECT")) { if (sly < 0) g->ly = -1 - sly; else if (sly > 159) g->ly = 319 - sly; if (g->ly < 0) g->ly = 0; else if (g->ly > 159) g->ly = 159; }   /* back layers: the rows above/below the native 160 lines were never meant to be seen (they hold other scenery), so reflect about the edge */
                      render_text_bg(g, b, W, x0, U, 1); g->ly = sly; }
                }
                else {
                    int sky = ws_on_bg && (R16(g, IO_BG0CNT + b * 2) & 3) == 3 && !(R16(g, IO_BG0CNT + b * 2) & 0x4000);   /* priority-3 32-wide layer = sky */
                    int mir = (sky && !layer_seamless(g, b)) ? 256 : 0;     /* seamless art simply tiles; otherwise reflect it */
                    int tile = sky && !mir;
                    int sly = g->ly; if (sly < 0) g->ly = -1 - sly; else if (sly > 159) g->ly = 319 - sly;   /* layers not streamed beyond 160 lines: reflect about the edge (repeating the edge row made vertical stripes in water) */
                    if (g->ly < 0) g->ly = 0; else if (g->ly > 159) g->ly = 159;
                    render_text_bg(g, b, W, x0, mir, 0);
                    g->ly = sly;
                    if (ws_on_bg && !mir && !tile) {
                        if ((R16(g, IO_BG0CNT + b * 2) & 3) >= 2 && !SA_ENV_FLAG("SA_NOREFLECT")) {   /* back layer (sky, gradient, distant scenery) that does not cover the wide view: reflect it about the native window edges instead of showing the backdrop colour */
                            for (int i = 0; i < x0; i++) { int j = 2 * x0 - 1 - i; if (j > x0 + 239) j = x0 + 239; bgline[b][i] = bgline[b][j]; }
                            for (int i = x0 + 240; i < W; i++) { int j = 2 * (x0 + 240) - 1 - i; if (j < x0) j = x0; bgline[b][i] = bgline[b][j]; }
                        } else for (int i = 0; i < W; i++) if (i < x0 || i >= x0 + 240) bgline[b][i] = TRANSP;
                    }
                }
            } break;
    case 1: if (en[0]) render_text_bg(g, 0, W, x0, 0, 0); if (en[1]) render_text_bg(g, 1, W, x0, 0, 0); if (en[2]) render_affine_bg(g, 2, W, x0); en[3] = 0; break;
    case 2: if (en[2]) render_affine_bg(g, 2, W, x0); if (en[3]) render_affine_bg(g, 3, W, x0); en[0] = en[1] = 0; break;
    default: en[0] = en[1] = en[3] = 0; if (en[2]) render_bitmap_bg(g, mode, W, x0); break;
    }
    int obj_en = (dc >> 12) & 1;
    /* build 59, fit mode C: a layer that only holds what the GBA screen shows (SA3 Chao Playground sign) is drawn 1:1, inside the
       GBA screen's 240x160 rectangle only, so its 256-px map doesn't wrap into a second copy (bgprog_nclip, SA_CHAOPG_OLD=1) */
    if (bgp_nclip_mask) for (int b = 0; b < 4; b++) if (en[b] && (bgp_nclip_mask & (1u << b))) {
        if (g->ly < 0 || g->ly >= 160) for (int i = 0; i < W; i++) bgline[b][i] = TRANSP;
        else for (int i = 0; i < W; i++) if (i < x0 || i >= x0 + 240) bgline[b][i] = TRANSP; }
    if (obj_en) render_objs(g, W, x0, mode); else { memset(objbuf, 0, sizeof(ObjPix) * W); memset(objwin, 0, W); }

    /* windows */
    int win_on = dc & 0xE000;
    if (!win_on) memset(winmask, 0x3F, W);
    else {
        uint16_t winin = R16(g, IO_WININ), winout = R16(g, IO_WININ + 2);
        for (int i = 0; i < W; i++) winmask[i] = winout & 0x3F;
        if (dc & 0x8000) for (int i = 0; i < W; i++) if (objwin[i]) winmask[i] = (winout >> 8) & 0x3F;
        for (int w = 1; w >= 0; w--) {
            if (!(dc & (0x2000 << w))) continue;
            uint16_t h = R16(g, IO_WIN0H + w * 2), v = R16(g, IO_WIN0H + 4 + w * 2);
            int x1 = h >> 8, x2 = h & 255, y1 = v >> 8, y2 = v & 255;
            if (x2 > 240 || x1 > x2) x2 = 240;
            if (y2 > 160 || y1 > y2) y2 = 160;
            if (wfit_on && wfit[w].ok && wfit[w].exact) {
                /* a searchlight with the game's own rays: the area between the rays on every line; inside the GBA screen the
                   lines the GBA drew keep their exact WINxH span (nothing of it is stretched into the margins) */
                double l = wfit[w].al + wfit[w].bl * y, r = wfit[w].ar + wfit[w].br * y;
                int la = (int)(l + (l >= 0 ? 0.5 : -0.5)) + x0, rb = (int)(r + (r >= 0 ? 0.5 : -0.5)) + x0;
                if (la < 0) la = 0; if (rb > W) rb = W;
                uint8_t m = (winin >> (8 * w)) & 0x3F;
                if (y < 0 || y >= 160) { for (int i = la; i < rb; i++) winmask[i] = m; continue; }
                for (int i = la; i < rb && i < x0; i++) winmask[i] = m;
                for (int i = la > x0 + 240 ? la : x0 + 240; i < rb; i++) winmask[i] = m;
                if (y >= y1 && y < y2) for (int i = x1 + x0; i < x2 + x0 && i < W; i++) winmask[i] = m;
                continue;
            }
            {   /* v48: a window that reaches the native top / bottom edge also covers the extra lines above / below it (the games
                   program full-screen windows as WIN_RANGE(0, 160); the decomp's wide build uses DISPLAY_HEIGHT). SA_WIN_OLD=1: v47.
                   A beam with both edges fitted is a triangle between its rays: its WINxV only clips it to the GBA screen. */
                int in = y >= y1 && y < y2;
                if (!in && !SA_ENV_FLAG("SA_WIN_OLD")) in = (y < 0 && y1 == 0 && y2 > 0) || (y >= 160 && y2 >= 160 && y1 < 160);
                int margin_only = 0;
                if (!in && wfit_on && wfit[w].ok && wfit[w].lf && wfit[w].rf) { in = 1; margin_only = y >= 0 && y < 160; }
                if (!in) continue;
                if (margin_only) {   /* native line where the GBA clipped the beam off-screen: only the part beyond the border */
                    double l = wfit[w].al + wfit[w].bl * y, r = wfit[w].ar + wfit[w].br * y;
                    int la = (int)(l + (l >= 0 ? 0.5 : -0.5)) + x0, rb = (int)(r + (r >= 0 ? 0.5 : -0.5)) + x0;
                    if (la < 0) la = 0; if (rb > W) rb = W;
                    uint8_t m = (winin >> (8 * w)) & 0x3F;
                    for (int i = la; i < rb && i < x0; i++) winmask[i] = m;
                    for (int i = la > x0 + 240 ? la : x0 + 240; i < rb; i++) winmask[i] = m;
                    continue;
                } }
            int a = x1 == 0 ? 0 : x1 + x0, b = x2 >= 240 ? W : x2 + x0;
            if (wfit_on && wfit[w].ok) {
                int native = y >= 0 && y < 160;
                if (wfit[w].lf && (!native || x1 == 0)) { double v = wfit[w].al + wfit[w].bl * y; a = (int)(v + (v >= 0 ? 0.5 : -0.5)) + x0; }
                if (wfit[w].rf && (!native || x2 >= 240)) { double v = wfit[w].ar + wfit[w].br * y; b = (int)(v + (v >= 0 ? 0.5 : -0.5)) + x0; }
                if (a < 0) a = 0; if (b > W) b = W; if (a >= b) continue;
            }
            uint8_t m = (winin >> (8 * w)) & 0x3F;
            for (int i = a; i < b && i < W; i++) winmask[i] = m;
        }
    }

    uint16_t bldcnt = R16(g, IO_BLDCNT), bldalpha = R16(g, IO_BLDALPHA), bldy = R16(g, IO_BLDY);
    int bmode = (bldcnt >> 6) & 3, first = bldcnt & 0x3F, second = (bldcnt >> 8) & 0x3F;
    int eva = bldalpha & 31, evb = (bldalpha >> 8) & 31; if (eva > 16) eva = 16; if (evb > 16) evb = 16;
    int evy = bldy & 31; if (evy > 16) evy = 16;
    int prio[4]; for (int b = 0; b < 4; b++) prio[b] = R16(g, IO_BG0CNT + b * 2) & 3;
    uint16_t backdrop = PAL(g, 0);

    for (int i = 0; i < W; i++) {
        int m = winmask[i];
        uint16_t tc = backdrop, sc = backdrop; int tl = 5, sl = 5, have_top = 0, semitrans = 0;
        for (int p = 0; p < 4 && !(have_top && sl != 5); p++) {
            if (objbuf[i].flags && objbuf[i].prio == p && (m & 16)) {
                if (!have_top) { tc = objbuf[i].color; tl = 4; have_top = 1; semitrans = (objbuf[i].flags & 2) != 0; }
                else { sc = objbuf[i].color; sl = 4; break; }
            }
            for (int b = 0; b < 4; b++) {
                if (!en[b] || prio[b] != p || !(m & (1 << b)) || bgline[b][i] == TRANSP) continue;
                if (!have_top) { tc = bgline[b][i]; tl = b; have_top = 1; }
                else { sc = bgline[b][i]; sl = b; break; }
            }
            if (have_top && sl != 5) break;
        }
        uint16_t out = tc;
        if (tl == 4 && semitrans && (second & (1 << sl)) && (m & 32)) out = blend(tc, sc, eva, evb);
        else if (m & 32) {
            if (bmode == 1) { if ((first & (1 << tl)) && (second & (1 << sl))) out = blend(tc, sc, eva, evb); }
            else if (bmode == 2) { if (first & (1 << tl)) { int r = tc & 31, gg = (tc >> 5) & 31, b = (tc >> 10) & 31;
                r += ((31 - r) * evy) >> 4; gg += ((31 - gg) * evy) >> 4; b += ((31 - b) * evy) >> 4; out = r | (gg << 5) | (b << 10); } }
            else if (bmode == 3) { if (first & (1 << tl)) { int r = tc & 31, gg = (tc >> 5) & 31, b = (tc >> 10) & 31;
                r -= (r * evy) >> 4; gg -= (gg * evy) >> 4; b -= (b * evy) >> 4; out = r | (gg << 5) | (b << 10); } }
        }
        fb[i] = to_rgb(out);
    }
    if (g->ws_extra && !ws_gameplay_active(g)) { for (int i = 0; i < x0; i++) fb[i] = 0xFF000000u; for (int i = x0 + 240; i < W; i++) fb[i] = 0xFF000000u; }
done:
    /* advance affine reference points */
    for (int b = 0; b < 2; b++) {
        g->bg_ref[b][0] += (uint32_t)(int32_t)(int16_t)R16(g, IO_BG2PA + b * 0x10 + 2);
        g->bg_ref[b][1] += (uint32_t)(int32_t)(int16_t)R16(g, IO_BG2PA + b * 0x10 + 6);
    }
}

/* ---- zoomed-out (taller) level view ---------------------------------------------------------------
 * Canvas = (240 + 2*ws_extra) x (160 + 2*ws_extra_y). In a level the native 160 lines sit at row ws_y0 and the extra
 * lines above/below are rendered with logical scanline numbers < 0 and >= 160. Outside levels (menus, special stages)
 * only the native lines are rendered and the rest is black; the frontend crops to the native rectangle. */
static void fill_black_rows(GBA *g, int r0, int r1) { for (int r = r0; r < r1; r++) for (int i = 0; i < g->screen_w; i++) g->fb[r * g->screen_w + i] = 0xFF000000u; }
/* Title cards and result screens are laid out for exactly 240x160: their wide text banners, wipes and panels cannot be
 * stretched sensibly. They show up as a priority-0 sprite row (loosely grouped, 16px gaps) wider than any HUD element,
 * so such frames are drawn like menus/cutscenes (native 240x160, centred) instead of in the widened view. */
static int oam_card_present(GBA *g, int held) { (void)held;
    int alpha = 0;
    int x0[128], x1[128], cy[128], par[128], ok[128], tilecnt[1024];
    memset(tilecnt, 0, sizeof tilecnt);
    for (int n = 0; n < 128; n++) { uint16_t a0, a2; memcpy(&a0, g->oam + n * 8, 2); memcpy(&a2, g->oam + n * 8 + 4, 2); if ((a0 & 0x300) != 0x200) tilecnt[a2 & 0x3FF]++; }
    for (int n = 0; n < 128; n++) {
        uint16_t a0, a1, a2; memcpy(&a0, g->oam + n * 8, 2); memcpy(&a1, g->oam + n * 8 + 2, 2); memcpy(&a2, g->oam + n * 8 + 4, 2);
        par[n] = n; ok[n] = 0;
        int affine = (a0 >> 8) & 1, shape = (a0 >> 14) & 3;
        if (!affine && !((a0 >> 9) & 1) && ((a0 >> 10) & 3) == 1 && shape != 3 && !((a2 >> 10) & 3)) alpha++;   /* semi-transparent panel sprites (SA1 title card) */
        if (affine || ((a0 >> 9) & 1) || ((a0 >> 10) & 3) || shape == 3 || ((a2 >> 10) & 3)) continue;
        int w = obj_w[shape][a1 >> 14], h = obj_h[shape][a1 >> 14], x = a1 & 511, y = a0 & 255; if (x >= 256) x -= 512; if (y >= 192) y -= 256;
        if (x + w <= 0 || x >= 240 || y + h <= 0 || y >= 160) continue;
        if (tilecnt[a2 & 0x3FF] >= 8) continue;   /* a strip of one repeated tile is the water surface line (SA2 / SA3), not a banner */
        ok[n] = 1; x0[n] = x < 0 ? 0 : x; x1[n] = x + w > 240 ? 240 : x + w; cy[n] = y + h / 2;
    }
    for (int i = 0; i < 128; i++) if (ok[i]) for (int j = i + 1; j < 128; j++) if (ok[j] && abs(cy[i] - cy[j]) <= 8 && x0[i] <= x1[j] + 16 && x0[j] <= x1[i] + 16) {
        int ri = i, rj = j; while (par[ri] != ri) ri = par[ri]; while (par[rj] != rj) rj = par[rj]; if (ri != rj) par[rj] = ri; }
    int mn[128], mx[128]; for (int n = 0; n < 128; n++) { mn[n] = 9999; mx[n] = -9999; }
    for (int n = 0; n < 128; n++) if (ok[n]) { int r = n; while (par[r] != r) r = par[r]; if (x0[n] < mn[r]) mn[r] = x0[n]; if (x1[n] > mx[r]) mx[r] = x1[n]; }
    if (SA_ENV_FLAG("SA_CARDDBG3")) { fprintf(stderr, "[all]"); for (int n = 0; n < 128; n++) { uint16_t a0, a1, a2; memcpy(&a0, g->oam + n * 8, 2); memcpy(&a1, g->oam + n * 8 + 2, 2); memcpy(&a2, g->oam + n * 8 + 4, 2); if (((a0 >> 8) & 3) == 2) continue; int sh = (a0 >> 14) & 3; int x = a1 & 511; if (x >= 256) x -= 512; fprintf(stderr, " [%d x%d y%d %dx%d p%d m%d%s]", n, x, a0 & 255, obj_w[sh][a1 >> 14], obj_h[sh][a1 >> 14], (a2 >> 10) & 3, (a0 >> 10) & 3, (a0 >> 8) & 1 ? "A" : ""); } fprintf(stderr, "\n"); }
    if (SA_ENV_FLAG("SA_CARDDBG2")) { fprintf(stderr, "[spr]"); for (int n = 0; n < 128; n++) if (ok[n]) fprintf(stderr, " %d-%d@%d", x0[n], x1[n], cy[n]); fprintf(stderr, "\n"); }
    int best = 0; for (int n = 0; n < 128; n++) if (mx[n] - mn[n] > best) best = mx[n] - mn[n];
    if (SA_ENV_FLAG("SA_CARDDBG") && best > 60) fprintf(stderr, "[card] widest group %d\n", best);
    return alpha >= 14 || best > 150;
}
static int ppu_live(void) { return SA_ENV_FLAG("SA_LIVE_PPU"); }
void ppu_frame_begin(GBA *g) {
    int card = 0;
    /* Build 55: the SA3/SP zone-select room (level 1, "Sonic Factory") shows its zone screens as one row of sprites across the monitors,
     * which read as a title-card banner: the view dropped to native for 70 frames each time and jumped back. The room has no title card.
     * SA_ROOMCARD_OLD=1: build 54. */
    int nocard_room = ws_game == 3 && (g->iwram[0x8AE] | (g->iwram[0x8AF] << 8)) == 1 && !SA_ENV_FLAG("SA_ROOMCARD_OLD");
    /* Build 57: title cards and act banners only show while the stage timer stands still (before the act starts, at its end, paused). While
     * it runs, a wide row of sprites is a level object (SA3 Ocean Base / SA1 Egg Rocket tunnel covers, the zone-select monitors), never a
     * card: those dropped the view to native for 70 frames. Timer (the one the HUD shows, found by
     * matching the HUD time): SA1 0x03005034, SA2 0x03005490, SA3/SP 0x0300094E (u16). SA_CARDTIMER_OLD=1: build 56. */
    static uint32_t card_t_last; static int card_t_still;
    { uint32_t a = ws_game == 1 ? 0x5034 : ws_game == 2 ? 0x5490 : ws_game == 3 ? 0x094E : 0, t = 0;
      if (a) { memcpy(&t, g->iwram + a, 2); if (t != card_t_last) card_t_still = 0; else if (card_t_still < 1000) card_t_still++; card_t_last = t; } else card_t_still = 1000; }
    int timer_running = card_t_still < 2 && !SA_ENV_FLAG("SA_CARDTIMER_OLD"); stage_timer_running = card_t_still < 2;
    if (g->ws_extra && !nocard_room && !timer_running && !SA_ENV_FLAG("SA_NOCARD") && (ws_gameplay_active(g) || SA_ENV_FLAG("SA_CARDDBG3"))) { if (oam_card_present(g, g->ws_card_hold > 0)) g->ws_card_hold = (g->super_game == 1) ? 6 : 70; }   /* SA1: the card slides out in ~6 frames after its banner stops reading as one, so the wide view starts right after it is gone */
    if (g->ws_card_hold > 0) { g->ws_card_hold--; card = 1; }
    int act = ws_gameplay_active(g) && !card; g->ws_act = act;
    if (SA_ENV_FLAG("SA_CARDDBG4") && g->frame_count % (getenv("SA_CARDDBG4")[0] == '2' ? 2 : 20) == 0) fprintf(stderr, "[cs] f%u hold=%d gp=%d act=%d\n", (unsigned)g->frame_count, g->ws_card_hold, ws_gameplay_active(g), act);
    g->ws_x0 = (g->ws_extra && act) ? ws_left_ext(g) : g->ws_extra;
    g->ws_y0 = (g->ws_extra_y && act) ? ws_top_ext(g) : g->ws_extra_y;
    if (!g->ws_extra_y) return;
    if (act) { if (ppu_live()) for (int l = -g->ws_y0; l < 0; l++) render_line_now(g, l); }
    else { fill_black_rows(g, 0, g->ws_extra_y); fill_black_rows(g, g->ws_extra_y + 160, g->screen_h); }
}

/* ---- v48 deferred composition ------------------------------------------------------------------------------------
 * Each native line stores the registers it would be drawn with (DISPCNT .. BLDY, the affine reference points) and the palette
 * (copied only when it changed since the previous line). When line 159 is reached, every canvas line is drawn from those
 * snapshots: line L uses its own snapshot for 0..159 and the nearest edge snapshot above / below, and the background line
 * programs (bgprog.c) replace the scroll of the layers they own for every canvas line, so the extra lines get the zone's own
 * per-line scroll instead of a copy of line 0 / 159. Output for lines and layers without a program is the same as drawing live.
 * SA_LIVE_PPU=1: draw live as v47 did. */
#define SNAP_IO 0x60
static struct { uint8_t io[SNAP_IO]; uint32_t ref[2][2]; uint8_t pal; } snap[160];
static uint8_t palslot[161][0x400]; static int npal; static uint32_t pal_seen;
static void fit_windows(GBA *g) {
    wfit_on = g->ws_act && !SA_ENV_FLAG("SA_WIN_OLD");
    for (int w = 0; w < 2; w++) {
        wfit[w].ok = 0; wfit[w].exact = 0; if (!wfit_on) continue;
        double sl[3] = {0}, sr[3] = {0}, sly[2] = {0}, sry[2] = {0}; int nl = 0, nr = 0;   /* sums: n, y, y2 ; x, xy */
        for (int i = 0; i < 160; i++) {
            uint16_t dc, h, v; memcpy(&dc, snap[i].io, 2); memcpy(&h, snap[i].io + 0x40 + w * 2, 2); memcpy(&v, snap[i].io + 0x44 + w * 2, 2);
            if (!(dc & (0x2000 << w))) continue;
            int x1 = h >> 8, x2 = h & 255, y1 = v >> 8, y2 = v & 255; if (y2 > 160 || y1 > y2) y2 = 160;
            if (i < y1 || i >= y2 || x1 > x2 || x2 > 240) continue;
            if (x1 > 0) { nl++; sl[1] += i; sl[2] += (double)i * i; sly[0] += x1; sly[1] += (double)i * x1; }
            if (x2 < 240) { nr++; sr[1] += i; sr[2] += (double)i * i; sry[0] += x2; sry[1] += (double)i * x2; }
        }
        double al = 0, bl = 0, ar = 0, br = 0; int lf = 0, rf = 0;
        {   /* the game's own rays (bgprog_beam). A recent run of the beam task that explains the edges the GBA lines show is
               taken; with too little of the beam on the GBA screen to tell (it may only cross the wide margins), the run with the
               usual lag is taken; a contradicted one is not. While the game is paused (no task runs, same window table) the last
               rays stay. */
            static int lagk = 1; static struct { int valid; uint32_t hash; double al, bl, ar, br; } keep[2];
            uint32_t hash = 2166136261u;
            for (int i = 0; i < 160; i++) { hash = (hash ^ snap[i].io[0x40 + w * 2]) * 16777619u; hash = (hash ^ snap[i].io[0x41 + w * 2]) * 16777619u; hash = (hash ^ snap[i].io[0x44 + w * 2]) * 16777619u; hash = (hash ^ snap[i].io[0x45 + w * 2]) * 16777619u; }
            int bestk = -1, bestn = 0, fresh = 0, contra = 0;
            for (int k = 0; k < 3 && !SA_ENV_FLAG("SA_BEAM_FIT"); k++) {
                double a1, b1, a2, b2; if (!bgprog_beam(w, k, &a1, &b1, &a2, &b2)) continue;
                fresh = 1;
                int n = 0, bad = 0;
                for (int i = 0; i < 160; i++) {
                    uint16_t dc, h, v; memcpy(&dc, snap[i].io, 2); memcpy(&h, snap[i].io + 0x40 + w * 2, 2); memcpy(&v, snap[i].io + 0x44 + w * 2, 2);
                    if (!(dc & (0x2000 << w))) continue;
                    int x1 = h >> 8, x2 = h & 255, y1 = v >> 8, y2 = v & 255; if (y2 > 160 || y1 > y2) y2 = 160;
                    if (i < y1 || i >= y2 || x1 > x2 || x2 > 240) continue;
                    if (x1 > 0 && x1 < 240) { n++; if (fabs(a1 + b1 * i - x1) > 3.0) bad++; }
                    if (x2 < 240 && x2 > 0) { n++; if (fabs(a2 + b2 * i - x2) > 3.0) bad++; }
                }
                if (n >= 6) { if (bad * 10 <= n) { if (n > bestn) { bestn = n; bestk = k; } } else contra++; }
            }
            int got = 0;
            if (bestk >= 0) { lagk = bestk; got = bgprog_beam(w, bestk, &al, &bl, &ar, &br); }
            else if (fresh && !contra) { got = bgprog_beam(w, lagk, &al, &bl, &ar, &br) || bgprog_beam(w, 0, &al, &bl, &ar, &br) || bgprog_beam(w, 1, &al, &bl, &ar, &br); }
            else if (!fresh && keep[w].valid && keep[w].hash == hash && !SA_ENV_FLAG("SA_BEAM_FIT")) { al = keep[w].al; bl = keep[w].bl; ar = keep[w].ar; br = keep[w].br; got = 1; }
            keep[w].valid = 0;
            if (got) {
                wfit[w].ok = 1; wfit[w].lf = wfit[w].rf = 1; wfit[w].al = al; wfit[w].bl = bl; wfit[w].ar = ar; wfit[w].br = br; wfit[w].exact = 1;
                keep[w].valid = 1; keep[w].hash = hash; keep[w].al = al; keep[w].bl = bl; keep[w].ar = ar; keep[w].br = br;
                continue;
            }
            al = bl = ar = br = 0;
        }
        if (nl >= 6) { double d = nl * sl[2] - sl[1] * sl[1]; if (d > 0) { bl = (nl * sly[1] - sl[1] * sly[0]) / d; al = (sly[0] - bl * sl[1]) / nl; lf = bl != 0; } }
        if (nr >= 6) { double d = nr * sr[2] - sr[1] * sr[1]; if (d > 0) { br = (nr * sry[1] - sr[1] * sry[0]) / d; ar = (sry[0] - br * sr[1]) / nr; rf = br != 0; } }
        if (!lf && !rf) continue;
        int good = 1;   /* straight edges only: every sample within 2 px of its line */
        for (int i = 0; i < 160 && good; i++) {
            uint16_t dc, h, v; memcpy(&dc, snap[i].io, 2); memcpy(&h, snap[i].io + 0x40 + w * 2, 2); memcpy(&v, snap[i].io + 0x44 + w * 2, 2);
            if (!(dc & (0x2000 << w))) continue;
            int x1 = h >> 8, x2 = h & 255, y1 = v >> 8, y2 = v & 255; if (y2 > 160 || y1 > y2) y2 = 160;
            if (i < y1 || i >= y2 || x1 > x2 || x2 > 240) continue;
            if (lf && x1 > 0 && fabs(al + bl * i - x1) > 2.0) good = 0;
            if (rf && x2 < 240 && fabs(ar + br * i - x2) > 2.0) good = 0;
        }
        if (!good) continue;
        wfit[w].ok = 1; wfit[w].lf = lf; wfit[w].rf = rf; wfit[w].al = al; wfit[w].bl = bl; wfit[w].ar = ar; wfit[w].br = br;
    }
}
int ppu_snap_io16(int line, int off) { uint16_t v; memcpy(&v, snap[line < 0 ? 0 : line > 159 ? 159 : line].io + off, 2); return v; }
static void compose(GBA *g) {
    { static long wd = -2; if (wd == -2) wd = getenv("SA_WINDUMP") ? atol(getenv("SA_WINDUMP")) : -1;
      if (wd >= 0 && (long)g->frame_count == wd) for (int i = 0; i < 160; i++) { uint16_t d, a, b, c, e; memcpy(&d, snap[i].io, 2); memcpy(&a, snap[i].io + 0x40, 2); memcpy(&b, snap[i].io + 0x42, 2); memcpy(&c, snap[i].io + 0x44, 2); memcpy(&e, snap[i].io + 0x46, 2);
        fprintf(stderr, "WIN %3d dc=%04X w0h=%3d-%3d w1h=%3d-%3d w0v=%3d-%3d w1v=%3d-%3d\n", i, d, a >> 8, a & 255, b >> 8, b & 255, c >> 8, c & 255, e >> 8, e & 255); } }
    int act = g->ws_act && g->ws_extra_y, Ltop = act ? -g->ws_y0 : 0, Lbot = act ? 160 + 2 * g->ws_extra_y - g->ws_y0 : 160;
    static uint8_t io_save[SNAP_IO], pram_save[0x400]; uint32_t ref_save[2][2]; int vc = g->vcount;
    memcpy(io_save, g->io, SNAP_IO); memcpy(pram_save, g->pram, 0x400); memcpy(ref_save, g->bg_ref, sizeof ref_save);
    unsigned pmask = g->ws_act ? bgprog_frame(g, Ltop, Lbot) : 0; bgp_zoom_mask = pmask ? bgprog_zoom() : 0; zoom_top = -Ltop; zoom_H = Lbot - Ltop;
    bgp_nzoom_mask = (g->ws_act && act) ? bgprog_nzoom(g) : 0; nzoom_top = -Ltop; bgp_nclip_mask = (g->ws_act && act) ? bgprog_nclip(g) : 0;
    fit_windows(g);
    { static long wd2 = -2; if (wd2 == -2) wd2 = getenv("SA_WINDUMP") ? atol(getenv("SA_WINDUMP")) : -1; if (wd2 >= 0 && (long)g->frame_count == wd2) for (int w = 0; w < 2; w++) fprintf(stderr, "WFIT %d ok=%d lf=%d rf=%d exact=%d L: %.2f%+.4fy R: %.2f%+.4fy\n", w, wfit[w].ok, wfit[w].lf, wfit[w].rf, wfit[w].exact, wfit[w].al, wfit[w].bl, wfit[w].ar, wfit[w].br); }
    int wrel = 0; const uint8_t *wbg = NULL, *wobj = NULL; int wtop = act && !SA_ENV_FLAG("SA_WATERTOP_OLD") && bgprog_water_top(g, &wrel, &wbg, &wobj);
    int cur = -1;
    for (int L = Ltop; L < Lbot; L++) {
        int s = L < 0 ? 0 : L > 159 ? 159 : L;
        memcpy(g->io, snap[s].io, SNAP_IO);
        if (wtop && L < wrel) {   /* rows above a water surface that is above the GBA screen: the stage's normal palette */
            if (cur != -2) { cur = -2; memcpy(g->pram, wbg, 0x200); memcpy(g->pram + 0x200, wobj, 0x1E0); memcpy(g->pram + 0x3E0, palslot[snap[0].pal] + 0x3E0, 0x20); }
        } else
        if (snap[s].pal != cur) { cur = snap[s].pal; memcpy(g->pram, palslot[cur], 0x400); }
        memcpy(g->bg_ref, snap[s].ref, sizeof g->bg_ref);
        if (L != s) for (int b = 0; b < 2; b++) {   /* affine layers: continue the reference point line by line past the edge */
            int16_t pb, pd; memcpy(&pb, g->io + IO_BG2PA + b * 0x10 + 2, 2); memcpy(&pd, g->io + IO_BG2PA + b * 0x10 + 6, 2);
            g->bg_ref[b][0] += (uint32_t)((L - s) * (int32_t)pb); g->bg_ref[b][1] += (uint32_t)((L - s) * (int32_t)pd); }
        g->vcount = s;
        bgp_line_mask = pmask ? bgprog_line(g, L) : 0;
        render_line_now(g, L);
    }
    bgp_line_mask = 0; bgp_zoom_mask = 0; bgp_nzoom_mask = 0; bgp_nclip_mask = 0; wfit_on = 0;
    memcpy(g->io, io_save, SNAP_IO); memcpy(g->pram, pram_save, 0x400); memcpy(g->bg_ref, ref_save, sizeof ref_save); g->vcount = vc;
}
void ppu_frame_end(GBA *g) {
    if (!ppu_live()) { compose(g); return; }
    if (g->ws_extra_y && g->ws_act) for (int l = 160; l < 160 + 2 * g->ws_extra_y - g->ws_y0; l++) render_line_now(g, l);
}
void ppu_scanline(GBA *g, int v) {
    if (ppu_live()) { if (v == 0) ppu_frame_begin(g); render_line_now(g, v); if (v == 159) ppu_frame_end(g); return; }
    if (v == 0) { ppu_frame_begin(g); npal = 0; }
    if (npal == 0 || g->pal_ver != pal_seen) { memcpy(palslot[npal], g->pram, 0x400); npal++; pal_seen = g->pal_ver; }
    memcpy(snap[v].io, g->io, SNAP_IO); memcpy(snap[v].ref, g->bg_ref, sizeof g->bg_ref); snap[v].pal = (uint8_t)(npal - 1);
    for (int b = 0; b < 2; b++) {   /* the affine reference points advance per line exactly as when drawing live */
        g->bg_ref[b][0] += (uint32_t)(int32_t)(int16_t)R16(g, IO_BG2PA + b * 0x10 + 2);
        g->bg_ref[b][1] += (uint32_t)(int32_t)(int16_t)R16(g, IO_BG2PA + b * 0x10 + 6);
    }
    if (v == 159) ppu_frame_end(g);
}
void ppu_vblank_start(GBA *g) { bgprog_vblank(g); }

/* debug: dump a text BG's full 512x512 map (ignoring scroll) to a PPM */
void ppu_dump_bg(GBA *g, int bg, const char *path) {
    uint16_t cnt = R16(g, IO_BG0CNT + bg * 2);
    uint32_t cbase = ((cnt >> 2) & 3) * 0x4000, sbase = ((cnt >> 8) & 31) * 0x800;
    int color256 = (cnt >> 7) & 1, size = (cnt >> 14) & 3, w = (size & 1) ? 512 : 256, h = (size & 2) ? 512 : 256;
    FILE *f = fopen(path, "wb"); if (!f) return; fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int tx = x >> 3, ty = y >> 3; uint32_t sb = 0;
        if (size == 1) sb = tx >> 5; else if (size == 2) sb = ty >> 5; else if (size == 3) sb = (tx >> 5) + 2 * (ty >> 5);
        uint16_t ent = VR16(g, sbase + sb * 0x800 + (((ty & 31) << 5) + (tx & 31)) * 2);
        int px = x & 7, py = y & 7; if (ent & 0x400) px = 7 - px; if (ent & 0x800) py = 7 - py;
        uint32_t tile = ent & 0x3FF, c; uint16_t col;
        if (color256) { c = VR8(g, cbase + tile * 64 + py * 8 + px); col = PAL(g, c); }
        else { c = VR8(g, cbase + tile * 32 + py * 4 + (px >> 1)); c = (px & 1) ? c >> 4 : c & 15; col = PAL(g, ((ent >> 12) << 4) + c); }
        fputc((col & 31) << 3, f); fputc(((col >> 5) & 31) << 3, f); fputc(((col >> 10) & 31) << 3, f);
    }
    fclose(f);
}
