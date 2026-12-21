/* Background line programs (v48).
 *
 * Every stage of Sonic Advance 1/2/3 updates its background layers once per frame with a "StageBgUpdate" routine: whole-layer
 * scroll (gBgScrollRegs) and usually a per-line table (gBgOffsetsHBlankPrimary, copied to BGxHOFS/VOFS line by line by HBlank
 * DMA or an HBlank callback). On the GBA those routines only produce the 160 lines of the GBA screen, so the extra lines of the
 * 16:9 view had nothing to show (v47 filled them by mirroring / reflecting).
 *
 * The SAT-R decompilations (sa2 repo: SA1 + SA2, sa3 repo: SA3) build byte-identical to the user's ROMs, so every routine is
 * known exactly. Each routine is ported here as a pure function that is evaluated twice per frame:
 *   - native: DISPLAY 240x160 with the game's own camera. Must reproduce exactly what the ROM put on lines 0..159 (self-check,
 *     compared with the registers each native line was really drawn with, every frame). A layer whose check fails is not
 *     owned this frame (drawn 1:1 from the ROM's own registers, extended without mirroring).
 *   - wide: DISPLAY 426x240 exactly as the decomp's widescreen build (WIDESCREEN_HACK, DISPLAY_WIDTH 426, DISPLAY_HEIGHT 240):
 *     camera = top-left of the 426x240 view (native camera - (x0, y0), clamped to the level like the decomp's camera), loops
 *     run to DISPLAY_HEIGHT, the decomp's WIDESCREEN_HACK clamps / remaps are applied. Where the decomp's own loop stops at a
 *     hard-coded 160 lines, the last band is continued so every line has a value (noted per routine).
 *
 * Timing: the routine's entry hook records its arguments, its return hook runs the program on the state the routine left (so
 * accumulators / static variables the ROM just updated are read, not re-derived); the result is latched at VBlank, which is when
 * the ROM's own values go live, and drawn by the deferred compositor (ppu.c) on the following frame.
 *
 * SA_BGP_OFF=1: no programs (v47 extension rules minus the mirror). SA_BGLOG=1: per-second self-check report. */
#include "gba.h"

#define MAXL 256
typedef struct {
    int H, W, wide;
    int ax, ay;            /* routine arguments (SA1/SA2), already shifted in wide mode */
    int cx, cy;            /* gCamera.x / y (shifted in wide mode) */
    int nax, nay, ncx, ncy;/* native values (branch decisions keep the ROM's choice) */
    unsigned own;          /* layers this program owns */
    uint16_t h[4][MAXL], v[4][MAXL];
    uint8_t set[MAXL];     /* per line: layers written (native self-check scope) */
    unsigned zoom;         /* wide only: layers that hold one single-screen picture with no art beyond it (drawn scaled to the view, fit mode U) */
    unsigned nzoom;        /* wide only (build 51): layers whose art ends just past the rows the GBA screen shows (SA3 hubs, Chaos Angel
                              outdoor): the GBA's own 160 lines of the layer are drawn scaled 1.5x to the 240-line view (fit mode N) */
    unsigned nclip;        /* wide only (build 59): layers drawn 1:1 but only inside the GBA screen's 240x160 rectangle (fit mode C) */
    int f3h;               /* BG3's whole-layer HOFS (gBgScrollRegs[3][0] as this evaluation would set it): SA3 water rows above the surface */
} Out;

static GBA *G;
static int game;           /* 1 SA1, 2 SA2, 3 SA3 / SP */
typedef void (*ProgFn)(Out *o);
typedef struct { uint32_t entry; ProgFn fn; const char *name; } Prog;
#define MAXPROG 48
static Prog progs[MAXPROG]; static int nprog; static ProgFn late_fn[MAXPROG];   /* optional: redo HBlank-time lines at frame composition */

/* ---- memory ------------------------------------------------------------------------------------------------------- */
static uint32_t rd(uint32_t a, int n) {
    uint8_t *p = NULL; uint32_t lim = 0, o = 0;
    switch (a >> 24) {
    case 2: p = G->ewram; o = a & 0x3FFFF; lim = 0x40000; break;
    case 3: p = G->iwram; o = a & 0x7FFF; lim = 0x8000; break;
    case 8: case 9: p = G->rom; o = a & 0x1FFFFFF; lim = G->rom_size; break;
    default: return 0;
    }
    if (o + n > lim) return 0;
    uint32_t v = 0; for (int i = n - 1; i >= 0; i--) v = (v << 8) | p[o + i];
    return v;
}
#define U8(a)  ((uint8_t)rd((a), 1))
#define S8(a)  ((int8_t)rd((a), 1))
#define U16(a) ((uint16_t)rd((a), 2))
#define S16(a) ((int16_t)rd((a), 2))
#define U32(a) ((uint32_t)rd((a), 4))
#define S32(a) ((int32_t)rd((a), 4))

/* addresses (decomp maps; SA3 tables translated for SP at load) */
static uint32_t A_cam, A_time, A_scroll, A_player, A_rings, A_mode, A_coll, A_level, A_boss, A_water, A_sine;
static uint32_t A_s408, A_s40a, T_b20, T_c62, T_ca2, T_092c, T_094c, T_096c, T_098c;
static int O_ms, O_spd, O_u99, O_c20, O_c24, O_c50, O_pxw, O_pxh, camw;   /* struct layout per game */
/* searchlight beam / SA3 water task hooks (see below) */
static uint32_t A_curtask, E_beam, E_water, A_bgpal, A_objpal;
typedef struct { int valid; uint64_t frame; double al, bl, ar, br; } Beam;
#define NBEAM 3
static Beam beams[2][NBEAM];
static int beam_armed, water_armed; static uint32_t beam_exit, water_exit, beam_task, water_task;
#define GOAL 0x08000000u
#define MS4  0x04000000u
#define DEAD 0x80u

static int sinv(int i) { return S16(A_sine + 2 * (i & 0x7FF)); }
#define SIN(i) sinv(i)
#define COS(i) sinv((i) + 256)
#define SIN248(i) (SIN(i) >> 6)
#define COS248(i) (COS(i) >> 6)
static int32_t Div(int32_t a, int32_t b) { return b ? a / b : 0; }
static uint32_t T32(void) { return U32(A_time); }
static int scroll(int b, int xy) { return S16(A_scroll + b * 4 + xy * 2); }
static int pxw(void) { uint32_t c = U32(A_coll); return game == 1 ? U16(c + O_pxw) : (int)U32(c + O_pxw); }
static int pxh(void) { uint32_t c = U32(A_coll); return game == 1 ? U16(c + O_pxh) : (int)U32(c + O_pxh); }
static int camfield(int off) { return game == 1 ? S16(A_cam + off) : S32(A_cam + off); }
static int single_sa2(void) { int m = U8(A_mode); return game == 1 ? (m == 0 || m == 1) : (m == 0 || m == 1 || m == 2); }
static int single_sa3(void) { int m = U8(A_mode + 3); return m <= 4; }

/* ---- output helpers ------------------------------------------------------------------------------------------------- */
static void put(Out *o, int b, int line, int h, int v) {
    if (line < 0 || line >= o->H || line >= MAXL) return;
    o->h[b][line] = (uint16_t)h; o->v[b][line] = (uint16_t)v; o->set[line] |= (uint8_t)(1u << b); o->own |= 1u << b;
}
static void fill(Out *o, int b, int h, int v) { for (int i = 0; i < o->H; i++) put(o, b, i, h, v); if (b == 3) o->f3h = h; }
/* lines [from, H) that the ROM leaves unwritten: in wide mode continue the last written line (the decomp's loop stops at a
 * hard-coded 160); in native mode leave them out of the self-check */
static void cont(Out *o, int b, int from) {
    if (!o->wide || from <= 0) return;
    for (int i = from; i < o->H; i++) put(o, b, i, o->h[b][from - 1], o->v[b][from - 1]);
}
/* static whole-layer v over a per-line h table (copy size 2) */
static void vfill(Out *o, int b, int v) { for (int i = 0; i < o->H; i++) if (o->set[i] & (1u << b)) o->v[b][i] = (uint16_t)v; }

/* ======================================== Sonic Advance =================================================================== */
static int sa1_x(Out *o) { return o->ax - S16(A_cam + O_c20); }
static int sa1_y(Out *o) { return o->ay - S16(A_cam + O_c24); }

static void sa1_z1(Out *o) {                     /* Neo Green Hill: clouds, islands, water (StageBgUpdate_Zone1Acts12) */
    int x = sa1_x(o); uint32_t t = T32(); int i;
    for (i = 0; i < 8; i++) put(o, 3, i, (t >> 4) & 0xFF, 0);
    for (; i < 24; i++) put(o, 3, i, (t >> 5) & 0xFF, 0);
    for (; i < 40; i++) put(o, 3, i, (t >> 6) & 0xFF, 0);
    for (; i < 88; i++) put(o, 3, i, 0, 0);
    for (; i < (o->wide ? o->H : 160); i++) put(o, 3, i, ((i - 86) * x) >> 8, 0);   /* water rows: same formula past 160 */
}
static void sa1_z2_interior(Out *o, int x, int y) {
    int xs = (int)((uint32_t)(x >> 2) % 256u), ys = (int)((uint32_t)(y >> 2) % 256u);
    int wallY = (int)((uint32_t)ys % 64u);
    for (int k = 0; k * 64 - wallY < o->H; k++) {         /* 64-line wall bands (the ROM writes 4; the wide view needs 5) */
        if (!o->wide && k > 3) break;
        for (int line = -wallY + 64 * k; line < -wallY + 64 * k + 64; line++) if (line >= 0) put(o, 3, line, xs, wallY - 64 * k);
    }
    int i;
    for (i = 0; i < 3; i++) {                             /* three small light bars */
        int bx = ((x >> 1) + (i << 5)) & 0xFF, by = ((y >> 1) + (i << 6)) & 0xFF; by = (-by) & 0xFF;
        for (int line = by - 16; line < by; line++) if (line >= 0) put(o, 3, line, bx, 80 - by);
    }
    int bx = (((x << 1) / 3) + (i << 5)) & 0xFF, by = (((y << 1) / 3) + (i << 6) + (i << 5)) & 0xFF;   /* bigger bar */
    int v = (-by) & 0xFF;
    for (int line = v - 24; line < v; line++) if (line >= 0) put(o, 3, line, bx, 104 - v);
}
static void sa1_z2a1(Out *o) {                   /* Secret Base act 1: exterior (decomp: VOFS 512 - DISPLAY_HEIGHT) or interior */
    int x = sa1_x(o), y = sa1_y(o), nx = o->nax - S16(A_cam + O_c20);
    if (nx < 1488) fill(o, 3, Div(x * 16, 78 * 16), 512 - o->H);
    else sa1_z2_interior(o, x, y);
}
static void sa1_z2a2(Out *o) { sa1_z2_interior(o, sa1_x(o), sa1_y(o)); }
static void sa1_z3(Out *o) {                     /* Casino Paradise: proportional BG3 + six greenery / railing bands */
    int x = sa1_x(o), y = sa1_y(o);
    int xs = Div(x * 16, pxw() - o->W), ys = Div((y << 6) + (y << 5), pxh() - o->H);
    fill(o, 3, xs, ys);
    static const int band[6][3] = {{134, 140, 6}, {134, 140, 5}, {140, 152, 4}, {152, 168, 3}, {168, 192, 2}, {192, 256, 1}};
    for (int k = 0; k < 6; k++) {
        int hv = (xs + (x >> band[k][2])) & 0xFF, sl = band[k][0] - ys;
        for (int i = 0; i < band[k][1] - band[k][0]; i++) { if (sl + i < 0) continue; if (sl + i >= o->H) break; put(o, 3, sl + i, hv, ys); }
    }
}
static void sa1_z4(Out *o) {                     /* Ice Mountain: snow BG0 + proportional BG3 */
    int x = sa1_x(o), y = sa1_y(o); uint32_t t = T32();
    fill(o, 0, ((x + (x >> 2)) + (int)(t >> 2)) & 0xFF, ((y + 256) - (int)t) & 0xFF);
    fill(o, 3, Div(x << 4, pxw() - o->W), Div((y << 8) + (y << 6) + (y << 5), pxh() - o->H));
}
static void sa1_z5(Out *o) {                     /* Angel Island: drifting cloud overlay BG0; BG3 static at 0,0 (CreateStageBg) */
    fill(o, 0, (0x100 - (int)(T32() / 4)) & 0xFF, 0);
    fill(o, 3, 0, 0);
    /* BG3 is one 240x160 picture and the map holds nothing below row 160 (VRAM garbage), BG0's clouds likewise: both are drawn
       scaled 1.775x so the picture fills the 426x240 view (1:1 width, rows ~21..156). Neither has per-line scroll. */
    if (o->wide && !SA_ENV_FLAG("SA_AIZOOM_OLD")) o->zoom = 9;
}
static void sa1_z6a1(Out *o) {                   /* Egg Rocket act 1: state machine; scroll from the ROM's result, x re-derived */
    int x = o->ax - S16(A_cam + O_c20);
    int boss = U8(A_boss), u50 = U16(A_cam + O_c50);
    if (u50 & 0x2000) return;
    int h = scroll(3, 0), v = scroll(3, 1);
    if (boss == 0 || (boss < 3 && !(u50 & 0x8000))) h = Div(x * 16, 816);
    fill(o, 3, h, v);
}
static void sa1_z6a2(Out *o) {                   /* Egg Rocket act 2: proportional BG3 + two conveyor belts */
    int x = sa1_x(o), y = sa1_y(o); uint32_t t = T32();
    int xs = Div((x << 8) + (x << 4), pxw() - o->W), ys = Div((y << 6) + (y << 3), pxh() - o->H);
    if (o->wide && !SA_ENV_FLAG("SA_ERREMAP_OLD")) {
        /* The art is 232 rows (rows 232..255 of the map are VRAM garbage), shorter than the 240-line view, and does not repeat:
           mode V (the decomp's Sky Canyon remap): canvas line L shows art row L * 232 / 240 with that row's own band scroll. */
        int b1 = (xs - (int)(t >> 1)) & 0x1FF, b2 = ((int)(t >> 1) + xs) & 0x1FF;
        for (int L = 0; L < o->H; L++) {
            int r = (L * 232 + 116) / o->H; if (r > 231) r = 231;
            int hv = (r >= 120 && r < 136) ? b1 : (r >= 176 && r < 192) ? b2 : xs;
            put(o, 3, L, hv, r - L);
        }
        return;
    }
    fill(o, 3, xs, ys);
    int sl = 120 - ys, hv = (xs - (int)(t >> 1)) & 0x1FF;
    for (int i = 0; i < 16; i++) { if (sl + i < 0) continue; if (sl + i >= o->H) break; put(o, 3, sl + i, hv, ys); }
    sl = 176 - ys; hv = ((int)(t >> 1) + xs) & 0x1FF;
    for (int i = 0; i < 16; i++) { if (sl + i < 0) continue; if (sl + i >= o->H) break; put(o, 3, sl + i, hv, ys); }
}
static void sa1_z7a1(Out *o) {                   /* Cosmic Angel act 1: proportional BG3 */
    int x = sa1_x(o), y = sa1_y(o);
    fill(o, 3, Div(x * 64 - x * 8, pxw() - o->W), Div((y << 4) + y * 8, pxh() - o->H));
}
static void sa1_z7a2(Out *o) {                   /* Cosmic Angel act 2: Earth + star bands on BG1 via HBlank callback (line n = entry n-1) */
    uint32_t t = T32(); uint32_t e[MAXL]; memset(e, 0, sizeof e);
    int i = 90;
    for (int k = 0; k < 10; k++) e[i++] = (t >> 6) & 0xFF;
    for (int k = 0; k < 5; k++) e[i++] = (t >> 5) & 0xFF;
    for (int k = 0; k < 8; k++) e[i++] = (t >> 4) & 0xFF;
    for (int k = 0; k < 16; k++) e[i++] = (t >> 3) & 0xFF;
    for (int k = 1; i < (o->wide ? o->H : 160); k++) e[i++] = ((t >> 3) + ((t * (uint32_t)k) >> 5)) & 0xFF;   /* continues past 160 */
    for (int n = 0; n < o->H; n++) {
        int L = n - 1, val = (L - 90 >= 0 && L != o->H - 1) ? (int)e[L] : 0;
        put(o, 1, n, val & 0xFFFF, 0);
    }
}

/* ======================================== Sonic Advance 2 ================================================================= */
static uint32_t ms2(void) { return U32(A_player + O_ms); }
/* gSpecialRingCount >= SPECIAL_STAGE_REQUIRED_SP_RING_COUNT. Build 59: the count is read from the game's own `cmp r0,#N-1` at
 * 0x0801c838 (Leaf Forest's goal check): 7 in the retail ROMs, 5 in the Sonic Advance 2 SP hack. SA_RINGREQ_OLD=1 restores the fixed 7. */
static int sa2_ring_req = 7;
static int goal_sa2(void) { return (ms2() & GOAL) && U8(A_rings) >= sa2_ring_req; }

/* Leaf Forest (build 52): both background maps hold art in rows 0..239 only (rows 240..255: a blue / lime strip of other tiles). The GBA
 * never reaches them; the 240-line view did with the camera low (the blue blocks at the bottom of the screen). BG0 (the checkered hills, no
 * repeat): its VOFS is clamped so the last line shows row 239, as the decomp clamps Secret Base (512 - DISPLAY_HEIGHT); the layer only
 * drifts 1 px per 512 px of camera anyway. BG3's lower part repeats exactly every 16 rows: a line whose row is past 239 shows the same row
 * 16 (32, ...) rows up, so the sky layer keeps its own scroll. SA_LFCLAMP_OLD=1: build 51. */
static int lf_v0(Out *o, int v) { if (o->wide && !SA_ENV_FLAG("SA_LFCLAMP_OLD") && v > 240 - o->H) v = 240 - o->H; return v; }
static void lf_bg3_rows(Out *o, int from) {
    if (!o->wide || SA_ENV_FLAG("SA_LFCLAMP_OLD")) return;
    for (int i = from; i < o->H; i++) { int v = (int16_t)o->v[3][i], r = v + i; if (r > 239) { int k = (r - 240) / 16 + 1; o->v[3][i] = (uint16_t)(v - 16 * k); } }
}
static void sa2_z1(Out *o) {                     /* Leaf Forest */
    if (U8(A_mode) == 5) return;
    int h0, b3;
    if (goal_sa2()) { h0 = scroll(0, 0); b3 = scroll(3, 0); }
    else { h0 = (o->cx >> 6) & 0xFF; b3 = (uint16_t)(o->cx >> 7); }
    fill(o, 0, h0, lf_v0(o, o->cy >> 9));
    int16_t camY = (int16_t)(o->cy >> 8); int i;
    for (i = 0; i < 72; i++) put(o, 3, i, 0, 0);
    for (; i < 159; i++) put(o, 3, i, b3, camY);
    cont(o, 3, 159);
    lf_bg3_rows(o, 72);
}
static void sa2_z2(Out *o) {                     /* Hot Crater (decomp WIDESCREEN_HACK: camFracY <= 153) */
    int cameraX = o->ax, cameraY = o->ay;
    if (goal_sa2()) cameraX = scroll(3, 0);
    if (!single_sa2()) { int16_t f = (int16_t)Div(cameraY, 16); if (f > 0x100) f = 0x100; fill(o, 3, cameraX >> 4, f); return; }
    int16_t cfy = (int16_t)Div(cameraY, 0x10);
    if (o->wide) { if (cfy > 153) cfy = 153; } else if (cfy > 0x100) cfy = 0x100;
    int16_t cfx = (int16_t)Div(cameraX, 0x69); if (cfx > 0x100) cfx = 0x100;
    uint32_t t = T32(); int32_t dt = (int32_t)(t * 0x18);
    int i;
    for (i = 0; i < o->H - 1; i++) {
        if ((uint32_t)((cfy + i) - 111) < 10) cfx = (int16_t)(((((cfy + i) - 110) * cameraX) >> 5) & 0xFF);
        else cfx = (cfy + i) > 120 ? (int16_t)(((cameraX * 10) >> 5) & 0xFF) : cfx;
        put(o, 3, i, cfx, cfy);
        if ((cfy + i) + (SIN(((i * 8) + (int16_t)(t << 3)) & 1023) >> 12) >= 178) break;   /* ROM: wave by gStageTime (the decomp C says camFracY) */
    }
    int x0 = 0; unsigned j = 0; int16_t base = (int16_t)(cameraX >> 3);   /* ROM: lava scroll from cameraX >> 3 */
    for (; i < o->H - 1; i++, j++) {
        x0 += 8; x0 = (int16_t)(x0 & 1023);
        uint16_t cxv = (uint16_t)(base + (SIN(x0) >> 13) + (COS(((int)(t * 2) + x0) & 0x3FF) >> 11) + (SIN((int16_t)((dt + i * 0x40) & 1023)) >> 13));
        uint16_t cyv = (uint16_t)((int)((j & 0xFF) / 2) + cfy + (SIN(x0) >> 12) + (COS((int16_t)(((int)t + i * 8) & 1023)) >> 10));
        put(o, 3, i, cxv, cyv);
    }
    cont(o, 3, o->H - 1);
}
static void sa2_z3(Out *o) {                     /* Music Plant: 16 bands keyed by map row, BG0/BG3 via HBlankCB_801E454 */
    int cameraX = o->ax, cameraY = o->ay;
    int16_t cfy = (int16_t)Div(cameraY, 60);
    if (o->wide && cfy > 256 - o->H) cfy = (int16_t)(256 - o->H);
    if (!single_sa2()) return;
    if (goal_sa2()) cameraX = S16(A_s408);
    uint8_t tab[16][3]; for (int k = 0; k < 16; k++) for (int c = 0; c < 3; c++) tab[k][c] = U8(T_b20 + k * 3 + c);
    int sl = 0; { int i = 0; while (cfy >= tab[i][0]) { if (++i >= 16) break; sl = i; } }
    uint16_t sx[16], sy[16];
    for (int k = 0; k < 16; k++) { sx[k] = ((tab[k][1] * cameraX) >> 5) & 0xFF; sy[k] = ((tab[k][2] * cameraX) >> 5) & 0xFF; }
    uint16_t e0[MAXL], e1[MAXL]; uint8_t sp40 = (uint8_t)cfy; int cur = sl;
    for (int i = 0; i < o->H - 1; i++, sp40++) { e0[i] = sy[cur & 15]; e1[i] = sx[cur & 15]; if (sp40 >= tab[cur & 15][0]) cur++; }
    /* HBlankCB_801E454 at line v (v >= 1) writes entry v only when it differs from entry v-1; it shows from line v+1. Until the
     * first change a layer keeps the value VBlank gave it (gBgScrollRegs[x][0]). */
    int r0 = scroll(0, 0), r3 = scroll(3, 0);
    for (int n = 0; n < o->H; n++) {
        put(o, 0, n, r0, cfy); put(o, 3, n, r3, cfy);
        int v = n; if (v >= 1 && v < o->H - 1) { if (e0[v] != e0[v - 1]) r0 = e0[v]; if (e1[v] != e1[v - 1]) r3 = e1[v]; }
    }
}
static void sa2_z4(Out *o) {                     /* Ice Paradise (decomp WIDESCREEN_HACK: camFracY <= 256 - DISPLAY_HEIGHT) */
    int cameraX = o->ax, cameraY = o->ay;
    if (goal_sa2()) cameraX = S16(A_s40a);
    fill(o, 0, scroll(0, 0), scroll(0, 1));
    int f = cameraY >> 6; if (o->wide && f > 256 - o->H) f = 256 - o->H;
    fill(o, 3, cameraX >> 4, f);
}
static void sa2_z5(Out *o) {                     /* Sky Canyon (decomp WIDESCREEN_HACK: originalLine remap + HBlankCB_FixCloudRendering) */
    fill(o, 0, scroll(0, 0), scroll(0, 1));
    if (!single_sa2()) { fill(o, 3, 0, scroll(3, 1)); return; }
    int num = (int)(T32() * 2);
    if (!o->wide) {
        static const int lim[8] = {96, 100, 104, 112, 120, 128, 144, 159}; static const int dv[8] = {0, 8, 7, 6, 5, 4, 3, 2};
        int i = 0;
        for (int k = 0; k < 8; k++) for (; i < lim[k]; i++) put(o, 3, i, dv[k] ? (uint16_t)Div(num, dv[k]) : 0, 0);
        vfill(o, 3, scroll(3, 1));
        return;
    }
    for (int i = 0; i < o->H - 1; i++) {
        int ol = (int)(((float)i / (float)o->H) * 160.0f); if (ol > 159) ol = 159;
        int h = ol < 96 ? 0 : ol < 100 ? num >> 3 : ol < 104 ? Div(num, 7) : ol < 112 ? Div(num, 6) : ol < 120 ? Div(num, 5)
              : ol < 128 ? num >> 2 : ol < 144 ? Div(num, 3) : ol < 159 ? num >> 1 : 0;
        put(o, 3, i, (uint16_t)h, ol - i);
    }
    cont(o, 3, o->H - 1);
    for (int n = 0; n < o->H; n++) put(o, 0, n, scroll(0, 0), (n == 0 || n - 1 < 80 || n - 1 == o->H - 1) ? 0 : 160 - o->H);
}
static void sa2_tb_lines(Out *o, int p1, int p2) {   /* sub_801D24C: Techno Base BG0 warp overlay (HOFS+VOFS per line) */
    uint32_t t = T32(); int st = t & 0x3FF, st2 = (t >> 1) & 0x3FF;
    int r6 = (o->H - 1) - ((p1 * 2) + (p1 >> 1)); if (r6 > o->H - 1) r6 = o->H - 1;
    int r4 = 0;
    if (p2) {
        for (; r4 < r6; r4++) put(o, 0, r4, 0, (-15 - r4) & 0xFF);
        for (; r4 < o->H - 1; r4++) {
            int s = (SIN248((r4 * 16 + st2 + st) & 1023) >> 1) + 1 - r4 * 2, v;
            if ((r4 - 15) < r6) v = ((1 - r4) - (((r4 - r6) - 15) * 8)) & 0xFE;
            else v = (st + (SIN((st2 + r4 * 4) & 1023) >> 7) + 1 - r4 * 2) & 0xFF;   /* ROM (the decomp C swaps st/st2, uses r4) */
            put(o, 0, r4, s & 0xFF, v);
        }
    } else {
        for (; r4 < r6; r4++) {
            int s = (SIN248((r4 * 16 + st2 + st) & 1023) >> 1) + 1 - r4 * 2;
            int s2 = (SIN248((st2 + r4 * 4) & 1023) >> 1) + 1 - r4 * 2;
            put(o, 0, r4, s & 0xFF, (st + s2) & 0xFF);   /* ROM adds gStageTime & 0x3FF (the decomp C says the halved one) */
        }
        for (; r4 < o->H - 1; r4++) put(o, 0, r4, 0, (r4 - 15) < r6 ? ((((r4 - r6) - 15) << 3) - (r4 - 1)) & 0xFF : (-r4 + 1) & 0xFF);
    }
    cont(o, 0, o->H - 1);
}
static void sa2_z6(Out *o) {                     /* Techno Base: BG3 x>>4, BG0 overlay phases (palette effects stay in the ROM) */
    fill(o, 3, o->ax >> 4, scroll(3, 1));
    int r6 = (int)(T32() % 0x680u), r5 = 0;
    for (int k = 7; k >= 0; k--) if (r6 > S16(0x080D5BF0u + 2 * k)) { r5 = k; break; }   /* gUnknown_080D5BF0 phase table */
    if (!single_sa2()) r5 = 5;
    switch (r5) {
    case 0: if (r6 > 1) { int r2 = r6 > 63 ? 63 : r6; sa2_tb_lines(o, 63 - r2, 0); } break;
    case 1: sa2_tb_lines(o, 0, 0); break;
    case 2: { int r2 = (r6 - 577) & 0xFF; if ((uint16_t)(15 - r6 / 4) != 0) sa2_tb_lines(o, 63 - r2, 1); } break;
    case 4: case 5: case 6: fill(o, 0, scroll(0, 0), scroll(0, 1)); break;
    default: break;
    }
}
static void sa2_z7_inside(Out *o, int x, int y) {
    uint32_t t = T32(); int line = 0;
    if (goal_sa2()) x = scroll(3, 0);
    for (int k = 0; k < 40; k++) put(o, 3, line++, 8, 16);
    int ip = Div(25 * x, 400) & 0xFF;
    for (int k = 0; k < 119; k++) put(o, 3, line++, ip, 17);
    cont(o, 3, 159);
    for (unsigned j = 0; j < 2; j++) {
        int ip2 = (int)(((uint32_t)((int)t + x)) / 8u) & 0xFF;
        uint8_t r5 = (uint8_t)((100 * j + 64) - (y >> 4));
        if (r5 < 240) {
            if (r5 > 80) { int r1 = (r5 - 80) >> 4; for (int r2 = 0, ly = r5; ly < r1 + 160 && r2 < r1; ly++, r2++) put(o, 3, r5 - r1 + r2, 0, 208 - r5); }
            int ly = r5, r2;
            for (r2 = 0; ly < o->H && r2 < 16; ly++, r2++) put(o, 3, ly, ip2, 240 - r5);
            if (ly < 80) { int r1 = (80 - ly) >> 4; for (r2 = 0; ly < o->H && r2 < r1; ly++, r2++) put(o, 3, ly, 0, 184 - r5); }
        } else {
            int l = 0;
            for (int ly = 255 - r5; ly < 16; ly++) put(o, 3, l++, ip2, 495 - r5);
            for (int r2 = 0; r2 < 4; r2++) put(o, 3, l++, 0, 439 - r5);
        }
    }
    int ip3 = (int)(((uint32_t)((int)t + x)) / 2u) & 0xFF;
    uint8_t r5 = (uint8_t)(-(y >> 1));
    if (r5 < 224) {
        if (r5 > 80) { int val = (r5 - 80) >> 4; for (int r2 = 0, ly = r5; ly < 160 + val && r2 < val; ly++, r2++) put(o, 3, r5 - val + r2, 0, 208 - r5); }
        int ly = r5, r2;
        for (r2 = 0; ly < o->H && r2 < 32; ly++, r2++) put(o, 3, ly, ip3, 208 - r5);
        if (ly < 80) { int r1 = (80 - ly) >> 4; for (r2 = 0; ly < 160 && r2 < r1; ly++, r2++) put(o, 3, ly, 0, 168 - r5); }
    } else {
        int l = 0;
        for (int ly = 255 - r5; ly < 32; ly++) put(o, 3, l++, ip3, 463 - r5);
        for (int r2 = 0; r2 < 4; r2++) put(o, 3, l++, 0, 423 - r5);
    }
}
static void sa2_z7_outside(Out *o) {
    uint32_t t = T32(); uint16_t sp[32];
    for (int i = 0; i < 32; i++) {
        int16_t a = S16(T_c62 + (i & 7) * 4), b = S16(T_c62 + (i & 7) * 4 + 2);
        sp[i] = 0xFF & ((int)(((uint32_t)(int32_t)a * t) >> 8) + b);   /* I(gUnknown_080D5C62[i][0] * gStageTime): unsigned product */
    }
    const uint32_t ss = 80 * 256 + 128 - 1;
    for (int i = 0; i < (o->wide ? o->H : 159); i++) {
        int ol = o->wide ? (int)(((float)i / (float)o->H) * 160.0f) : i;
        uint16_t sinv_ = (uint16_t)(SIN248(((int)(t * 4) + ol * 2) & 1023) >> 3), val;
        if (ol < 80) val = (uint16_t)((COS248(((ol * ss) >> 5) & 1023) >> 4) + sinv_);
        else if (ol < 160) val = (uint16_t)((uint32_t)(COS248((((160 - ol) * ss) >> 5) & 1023) >> 4) + sinv_);
        else continue;
        val = (val + sp[ol & 31]) & 0xFF;
        put(o, 0, i, val, o->wide ? ol - i : scroll(0, 1));
    }
}
/* ---- SA2 boss acts (sa2/stage/backgrounds/zone_N_boss.inc.c). Static or timer-driven layers: in the wide view the layer's
 * map position is anchored at the top-left of the 426x240 view, as the decomp's widescreen build draws it; HBlank splits stay on
 * the same rows (line N of the view = row v + N). */
static void sa2_boss1(Out *o) {                  /* Leaf Forest boss: BG0 drifts; BG3 HOFS = gStageTime >> 4 below line 73 (HBlankCB_801E434) */
    uint32_t t = T32(); int h3 = scroll(3, 0), v3 = scroll(3, 1);
    fill(o, 0, ((t + 4) >> 3) & 0xFF, lf_v0(o, o->cy >> 9));
    for (int i = 0; i < o->H; i++) put(o, 3, i, i > 73 ? (uint16_t)(t >> 4) : h3, v3);   /* lines > 73 are redone at composition (sa2_boss1_late) */
    lf_bg3_rows(o, 0);
}
static void sa2_boss1_late(Out *o) {   /* HBlankCB_801E434 reads gStageTime while the frame is drawn: taken at composition */
    uint32_t t = T32();
    for (int i = 74; i < o->H; i++) o->h[3][i] = (uint16_t)(t >> 4);
}
static void sa2_boss3(Out *o) { fill(o, 0, 0, 0); fill(o, 3, 0, 0); }   /* Music Plant boss: static */
static void sa2_boss5(Out *o) {                  /* Sky Canyon boss: BG0 drift; BG3 HOFS = gCourseTime >> (tbl[vcount] - 1) below line 105 (the callback sees gCourseTime one tick later) */
    uint32_t ct = U32(0x03005490u); int h3 = scroll(3, 0), v3 = scroll(3, 1);
    fill(o, 0, scroll(0, 0), scroll(0, 1));
    for (int i = 0; i < o->H; i++) {
        int vc = i - 1, h = h3;   /* the callback at vcount writes the register for the next line */
        if (vc > 105) { int k = vc < 160 ? vc : 159, sh = (int)U8(0x080D5B50u + k) - 1;   /* gUnknown_080D5B50 has 160 entries: last continued */
            h = (sh >= 0 && sh < 32) ? (uint16_t)(ct >> sh) : 0; }
        put(o, 3, i, h, v3);
    }
}
static void sa2_boss5_late(Out *o) {   /* the callback reads gCourseTime while the frame is drawn: taken at composition */
    uint32_t ct = U32(0x03005490u);
    for (int i = 107; i < o->H; i++) { int vc = i - 1, k = vc < 160 ? vc : 159, sh = (int)U8(0x080D5B50u + k) - 1;
        o->h[3][i] = (sh >= 0 && sh < 32) ? (uint16_t)(ct >> sh) : 0; }
}
static void sa2_static(Out *o) { fill(o, 0, scroll(0, 0), scroll(0, 1)); fill(o, 3, scroll(3, 0), scroll(3, 1)); }   /* Techno Base boss, Dummy (Ice Paradise boss) */
static void sa2_boss7(Out *o) { sa2_z7_inside(o, (int)T32(), 945); }   /* Egg Utopia boss: Zone7BgUpdate_Inside(gStageTime, 945) */
static void sa2_z7(Out *o) {                     /* Egg Utopia: inside (BG3 bands, pillars) / outside (BG0 waves; decomp remap in wide) */
    int bgId = U8(A_player + O_u99 + 15);
    if (bgId == 0) sa2_z7_inside(o, o->ax, o->ay); else sa2_z7_outside(o);
}

/* ======================================== Sonic Advance 3 ================================================================= */
static int wclamp(Out *o, int v, int nat) { return o->wide ? (v > nat - (o->H - 160) ? nat - (o->H - 160) : v) : v; }   /* keep the decomp's "no wrap at the bottom" */
static void sa3_z1(Out *o) {                     /* Route 99: BG0 city, BG3 sky bands (sub_80506E8 / sub_8050748) */
    int cx = o->cx, cy = o->cy;
    int v0 = cy >> 3; if (v0 < 0) v0 = 0; if (v0 > 0x160) v0 = 0x160; v0 = wclamp(o, v0, 0x160);
    fill(o, 0, (int)(((uint32_t)cx << 21) >> 23), v0);
    int sy = (int16_t)(cy >> 9); uint32_t r4 = (T32() & 0x7F) >> 3;
    for (int line = 0; line < o->H; line++) {
        int t3 = (int16_t)(line + sy); int idx = (t3 >> 3) & 31;
        int h = (cx >> (7 - S8(T_092c + idx))) & 0xFF;
        if (t3 > 0x90) { if (!(r4 & 1)) h += 1; r4 = (r4 + 1) & 0xF; }
        else if (t3 > 0x80) { if (!(r4 & 2)) h += 1; r4 = (r4 + 1) & 0xF; }
        put(o, 3, line, h, sy);
    }
}
/* Sunset Hill (build 53): BG3 is one 240x160 picture at map 0,0 that never scrolls; columns 240..255 hold a green strip and rows 160..255 a green
 * dither (not art). 1:1 the 426x240 view showed the strip as a seam each time the picture repeated, and the dither below the hills. Fit mode U
 * (as SA1 Angel Island): BG3 and the palm layer BG0 in front of it are drawn scaled 1.775x from the GBA picture, so the picture fills the view's
 * width exactly and both stay aligned. SA_SHZOOM_OLD=1: build 52. */
static void sa3_z2(Out *o) { fill(o, 3, 0, 0); fill(o, 0, (o->cx >> 3) & 0xFF, 0); if (o->wide && !SA_ENV_FLAG("SA_SHZOOM_OLD")) o->zoom |= 9; }
static void sa3_z3(Out *o) {                     /* Ocean Base: BG3 sine sway */
    int cx = o->cx, cy = o->cy, v3 = (cy >> 3) & 0x1FF;
    fill(o, 0, (cx >> 2) & 0xFF, (cy >> 2) & 0x1FF);
    if (!single_sa3()) { fill(o, 3, (cx >> 3) & 0xFF, v3); return; }
    uint32_t r3 = (((T32() & 0xFF) >> 3) + (uint16_t)v3) & 0xF; o->f3h = (cx >> 3) & 0xFF;
    for (int line = 0; line < o->H; line++) { put(o, 3, line, ((cx >> 3) & 0xFF) + (SIN(r3 << 6) >> 13), v3); r3 = (r3 + 1) & 0xF; }
}
static void sa3_z4(Out *o) {                     /* Toy Kingdom: BG0 wave (scroll y advanced by the ROM) */
    fill(o, 3, 0, 0);
    int sy = scroll(0, 1), t4 = (int)(T32() & 0x3FC), h0 = scroll(0, 0);
    (void)h0;
    for (int i = 0; i < o->H; i++) { int16_t r0 = (int16_t)(sy + i); put(o, 0, i, (SIN(t4) * S8(T_094c + ((r0 >> 3) & 0x1F))) >> 9, sy); }
}
static void sa3_z5(Out *o) {                     /* Twinkle Snow */
    int cy = o->cy, v = cy - 800; v = v >= 0 ? v >> 3 : 0; if (v > 288) v = 288; v = o->wide ? (v > 512 - o->H ? 512 - o->H : v) : v;
    fill(o, 3, 8, v);
    if (!single_sa3()) { fill(o, 0, 8, v); return; }
    int timer = (int)((T32() & 0x1FF) >> 1);
    for (int line = 0; line < o->H; line++) { int16_t t = (int16_t)(v + line); put(o, 0, line, t > 112 ? 8 : (int16_t)(SIN(((timer + t * 2) * 4) & 0x3FF) >> 11) + 8, v); }
}
static void sa3_z6(Out *o) {                     /* Cyber Track: BG3 streaks */
    int cx = o->cx, cy = o->cy, v0 = cy >> 4; if (v0 > 0x60) v0 = 0x60;
    fill(o, 0, (cx >> 3) & 0xFF, v0);
    int v3 = (cy >> 6) & 0xFF;
    if (!single_sa3()) { fill(o, 3, (cx >> 6) & 0xFF, v3); return; }
    uint32_t timer = (T32() << 21) >> 22;
    for (int line = 0; line < o->H; line++) { int idx = (int16_t)(v3 + line) >> 3; if (o->wide && idx > 31) idx = ((v3 + line) & 0xFF) >> 3; put(o, 3, line, (int)(timer * (uint32_t)(int32_t)S8(T_096c + idx)) & 0xFF, v3); }
}
static void sa3_z7_ee4(Out *o) {                 /* sub_8050EE4: Chaos Angel BG3 bands */
    int cx = o->cx, cy = o->cy; uint32_t t6 = T32() & 0x7FF;
    int old = ((cy >> 10) < 0x60) ? (int)((uint32_t)cy >> 9) : 0x60;
    int v0 = cy >> 9; if (v0 > 0x60) v0 = 0x60;
    fill(o, 0, (cx >> 3) & 0xFF, v0 + 0x100);
    for (int line = 0; line < o->H; line++) {
        int idx = (int16_t)(old + line) >> 3; int s = S8(T_098c + (idx & 31)), h;
        h = s == 0 ? 0 : s == -1 ? (uint16_t)(cx >> 6) : (int)((t6 >> (4 - s)) & 0xFF);
        put(o, 3, line, h, old + 256);
    }
    /* Outdoor (build 51): both layers sit in the lower half of a 256x512 map (the upper half is the interior). BG0's pillars end at
       map row ~440 with nothing below them, BG3's sky starts at row 256 with the interior above it, so the wide view can neither
       extend down (pillars float, cut off) nor up. Fit mode N: the GBA's own picture of both layers, scaled 1.5x. SA_Z7ZOOM_OLD=1. */
    if (o->wide && !SA_ENV_FLAG("SA_Z7ZOOM_OLD")) o->nzoom |= 9;
}
static void sa3_z7_ff0(Out *o) {                 /* sub_8050FF0: BG0 split at map row 256 */
    int cx = o->cx, cy = o->cy;
    fill(o, 3, (cx >> 6) & 0xFF, ((cy >> 10) < 0x60) ? (int)((uint32_t)cy >> 9) : 0x60);
    int v0 = (cy >> 3) & 0xFF, h0 = (cx >> 3) & 0xFF;
    for (int line = 0; line < o->H; line++) put(o, 0, line, h0, (v0 + line >= 0x100) ? (v0 - 0x100) : (uint16_t)v0);
}
static int z7sel(int cx, const int *lim, int n) { int i = 0; while (i < n && cx > lim[i]) i++; return i; }
static void sa3_z7a1(Out *o) { static const int lim[4] = {0x527, 0x28FB, 0x301B, 0x3647}; int k = z7sel(o->ncx, lim, 4); if (k == 0 || k == 2 || k == 4) sa3_z7_ee4(o); else sa3_z7_ff0(o); }
static void sa3_z7a2(Out *o) { static const int lim[6] = {0x88F, 0x2237, 0x3493, 0x3EBF, 0x439F, 0x505F}; int k = z7sel(o->ncx, lim, 6); if (k == 0 || k == 2 || k == 4 || k == 6) sa3_z7_ee4(o); else sa3_z7_ff0(o); }
static void sa3_z7a3(Out *o) { sa3_z7_ee4(o); }
/* Hubs (build 51): the sky map holds clean art only in rows 0..199 (map rows 200+ use tiles that other layers overwrite: red / cyan
 * blocks), the GBA shows rows v..v+159 with v <= 0x30. 1:1 the 240-line view reached rows 200..255 at the bottom (or, with the v50
 * clamp, wrapped to them at the top). Fit mode N: the GBA's own picture of the layer, scaled 1.5x. SA_HUBZOOM_OLD=1: build 50. */
static void hubzoom(Out *o) { if (o->wide && !SA_ENV_FLAG("SA_HUBZOOM_OLD")) o->nzoom |= 8; }
static void sa3_hub_4_20(Out *o) { int v = o->cy >> 5; if (v < 0) v = 0; if (v > 0x1F) v = 0x20; fill(o, 3, (o->cx >> 4) & 0xFF, wclamp(o, v, 0x20)); hubzoom(o); }
static void sa3_hub_2_30(Out *o) { int v = o->cy >> 5; if (v < 0) v = 0; if (v > 0x2F) v = 0x30; fill(o, 3, (o->cx >> 2) & 0xFF, wclamp(o, v, 0x30)); hubzoom(o); }
static void sa3_hub_6(Out *o) { fill(o, 3, (o->cx >> 6) & 0xFF, 0); hubzoom(o); }
static void sa3_hub_5(Out *o) { fill(o, 3, 0, 0); hubzoom(o); }
static void sa3_zero3(Out *o) { fill(o, 3, 0, 0); }
/* Build 59: Chao Playground (level 11, sub_80512F4): BG0 (the "ZONE n / CHAO COUNT" sign) fixed at (0,-16), BG3 sky at (0,0). Both maps
 * hold art only for what the GBA screen shows. 1:1 in the wide view, BG3 showed junk rows above the sky and BG0's 256-px map wrapped (a cut-off
 * second sign at the left). BG3: fit mode N like the hubs. BG0: 1:1 on the ROM's own registers, clipped to the GBA screen rectangle (fit mode C),
 * because the sign's digits and gem are sprites placed against it. SA_CHAOPG_OLD=1: build 58 (no program, ROM lines 1:1). */
static void sa3_chaopg(Out *o) { fill(o, 3, 0, 0); if (o->wide) { o->nzoom |= 8; o->nclip |= 1; } }   /* BG0 stays on the ROM's registers (sprites line up) */
static void sa3_bonusE(Out *o) { int z = U8(A_mode + 9);   /* gStageData.zone */ fill(o, 3, 0, z == 4 ? (o->cy >> 3) + (o->cy >> 4) : 0); }

/* ======================================== registration =================================================================== */
static void reg(uint32_t entry, ProgFn fn, const char *name) { if (nprog < MAXPROG && entry) { late_fn[nprog] = NULL; progs[nprog++] = (Prog){ entry | 1u, fn, name }; } }
static void reg_late(ProgFn fn) { if (nprog) late_fn[nprog - 1] = fn; }
void ws_add_hook_site(uint32_t pc);   /* widescreen.c */
static int env_off = -1;

/* SA3-family ROMs: the decomp's build is SA3 (Europe); the SP hack has the same RAM layout but its code sits a few bytes away and
 * its ROM tables elsewhere. Each routine is found near its Europe address by its first 64 code bytes (embedded below), each
 * table through the same word of its routine's literal pool. */
#include "bgprog_sa3sig.h"
static int32_t sig_delta(uint32_t addr, const uint8_t *sig) {
    uint32_t a = addr & 0x1FFFFFF; int best = -1; int32_t bd = 0;
    for (int32_t d = 0; d <= 0x1000; d = d > 0 ? -d : -d + 2) {
        if ((int64_t)a + d < 0 || a + d + 64 > G->rom_size) continue;
        int sc = 0; for (int i = 0; i < 64; i += 2) sc += G->rom[a + d + i] == sig[i] && G->rom[a + d + i + 1] == sig[i + 1];
        if (sc > best) { best = sc; bd = d; if (sc == 32) break; }
    }
    return best >= 26 ? bd : 0x7FFFFFFF;
}
static int32_t sa3_delta(uint32_t addr) {
    for (unsigned k = 0; k < sizeof sa3_sig / sizeof sa3_sig[0]; k++) if (sa3_sig[k].addr == addr) return sig_delta(addr, sa3_sig[k].sig);
    return 0x7FFFFFFF;
}
static uint32_t sa3_table(unsigned k) {
    int32_t d = sig_delta(sa3_tab[k].fn, sa3_tab[k].sig); if (d == 0x7FFFFFFF) return 0;
    uint32_t o = ((sa3_tab[k].fn & 0x1FFFFFF) & ~3u) + sa3_tab[k].pool + d;
    o &= ~3u; if (o + 4 > G->rom_size) return 0;
    uint32_t v; memcpy(&v, G->rom + o, 4); return (v >> 24) == 8 ? v : 0;
}

void bgprog_select_rom(GBA *g) {
    G = g; nprog = 0; game = (ws_game >= 1 && ws_game <= 3) ? ws_game : 0; E_beam = E_water = 0; A_bgpal = A_objpal = 0; beam_armed = water_armed = 0; memset(beams, 0, sizeof beams);
    if (env_off < 0) env_off = SA_ENV_FLAG("SA_BGP_OFF");
    if (env_off || !game) return;
    if (game == 1) {
        if (g->rom_size < 0x0809B6E8u - 0x08000000u + 0x800) return;
        A_cam = 0x030059d0; A_time = 0x03005120; A_scroll = 0x030020d0; A_player = 0x03005a20; A_mode = 0x0300505c; A_coll = 0x03005a0c;
        A_level = 0x0300514c; A_boss = 0x03005148; A_water = 0x03006080; A_sine = 0x0809b6e8;
        O_ms = 16; O_spd = 12; O_u99 = 109; O_c20 = 16; O_c24 = 18; O_c50 = 38; O_pxw = 28; O_pxh = 30; camw = 2;
        reg(0x0803e78c, sa1_z1, "SA1 Neo Green Hill"); reg(0x0803f854, sa1_z2a1, "SA1 Secret Base 1"); reg(0x0803f8a0, sa1_z2a2, "SA1 Secret Base 2");
        reg(0x0803eac0, sa1_z3, "SA1 Casino Paradise"); reg(0x0803ed84, sa1_z4, "SA1 Ice Mountain"); reg(0x0803f8c0, sa1_z5, "SA1 Angel Island");
        reg(0x0803ee84, sa1_z6a1, "SA1 Egg Rocket 1"); reg(0x0803f400, sa1_z6a2, "SA1 Egg Rocket 2");
        A_curtask = 0x03001f90; E_beam = 0x08011e54; A_bgpal = 0x03002120; A_objpal = 0x03001920;
        reg(0x0803f7a8, sa1_z7a1, "SA1 Cosmic Angel 1"); reg(0x0803f52c, sa1_z7a2, "SA1 Cosmic Angel 2");
    } else if (game == 2) {
        A_cam = 0x03005960; A_time = 0x03005590; A_scroll = 0x03002830; A_player = 0x030059e0; A_rings = 0x030054f4; A_mode = 0x030054cc;
        A_coll = 0x030059c8; A_level = 0x030055b4; A_boss = 0x030055b0; A_water = 0x03005660; A_sine = 0x08097aa4;
        A_s408 = 0x03000408; A_s40a = 0x0300040a; T_b20 = 0x080d5b20; T_c62 = 0x080d5c62; T_ca2 = 0x080d5ca2;
        sa2_ring_req = 7;
        if (!SA_ENV_FLAG("SA_RINGREQ_OLD") && g->rom_size > 0x1c83a) { uint16_t c = (uint16_t)(g->rom[0x1c838] | g->rom[0x1c839] << 8);
            if ((c & 0xFF00) == 0x2800 && (c & 0xFF) >= 1 && (c & 0xFF) <= 9) sa2_ring_req = (c & 0xFF) + 1; }      /* cmp r0,#imm */
        O_ms = 32; O_spd = 20; O_u99 = 153; O_c20 = 32; O_c24 = 36; O_c50 = 80; O_pxw = 28; O_pxh = 32; camw = 4;
        reg(0x0801c818, sa2_z1, "SA2 Leaf Forest"); reg(0x0801c94c, sa2_z2, "SA2 Hot Crater"); reg(0x0801cbe8, sa2_z3, "SA2 Music Plant");
        reg(0x0801cdf0, sa2_z4, "SA2 Ice Paradise"); reg(0x0801cf60, sa2_z5, "SA2 Sky Canyon"); reg(0x0801d534, sa2_z6, "SA2 Techno Base");
        reg(0x0801e26c, sa2_z7, "SA2 Egg Utopia");
        reg(0x0801e134, sa2_boss1, "SA2 Leaf Forest boss"); reg_late(sa2_boss1_late); reg(0x0801e1d0, sa2_boss3, "SA2 Music Plant boss");
        reg(0x0801e1e4, sa2_boss5, "SA2 Sky Canyon boss"); reg_late(sa2_boss5_late); reg(0x0801e234, sa2_static, "SA2 Techno Base boss");
        reg(0x0801e2e0, sa2_boss7, "SA2 Egg Utopia boss"); reg(0x0801e130, sa2_static, "SA2 static bg (Dummy)");
        A_curtask = 0x030026f0; E_beam = 0x08009964; A_bgpal = 0x03002880; A_objpal = 0x03002060;
    } else if (game == 3) {
        A_cam = 0x03001d10; A_time = 0x030008bc; A_scroll = 0x03003c10; A_mode = 0x030008a0; A_sine = 0x082b48b4; camw = 4;
        T_092c = 0x080d092c; T_094c = 0x080d094c; T_096c = 0x080d096c; T_098c = 0x080d098c;
        T_092c = sa3_table(0); T_094c = sa3_table(1); T_096c = sa3_table(2); T_098c = sa3_table(3); A_sine = sa3_table(4);
        if (!T_092c || !T_094c || !T_096c || !T_098c || !A_sine) { fprintf(stderr, "[bgprog] SA3-family ROM: tables not found, programs off\n"); return; }
        static const struct { uint32_t a; ProgFn f; const char *n; } t3[] = {
            {0x080506E8, sa3_z1, "SA3 Route 99"}, {0x080514C0, sa3_z2, "SA3 Sunset Hill"}, {0x080508D4, sa3_z3, "SA3 Ocean Base"},
            {0x08050A0C, sa3_z4, "SA3 Toy Kingdom"}, {0x08050B84, sa3_z5, "SA3 Twinkle Snow"}, {0x08050D40, sa3_z6, "SA3 Cyber Track"},
            {0x08051558, sa3_z7a1, "SA3 Chaos Angel 1"}, {0x080515A0, sa3_z7a2, "SA3 Chaos Angel 2"}, {0x08050E78, sa3_z7a3, "SA3 Chaos Angel 3"},
            {0x0805130C, sa3_hub_4_20, "SA3 hub 1"}, {0x08051344, sa3_hub_4_20, "SA3 hub 2"}, {0x0805137C, sa3_hub_2_30, "SA3 hub 3"},
            {0x080513B4, sa3_hub_2_30, "SA3 hub 4"}, {0x080513EC, sa3_hub_5, "SA3 hub 5"}, {0x080513FC, sa3_hub_6, "SA3 hub 6"},
            {0x08051418, sa3_hub_6, "SA3 hub 7"}, {0x080512F4, sa3_chaopg, "SA3 Chao Playground"}, {0x0805129C, sa3_zero3, "SA3 bonus capsule"}, {0x080512AC, sa3_bonusE, "SA3 bonus enemies"},
        };
        for (unsigned k = 0; k < sizeof t3 / sizeof t3[0]; k++) {
            if (t3[k].f == sa3_chaopg && SA_ENV_FLAG("SA_CHAOPG_OLD")) continue;
            int32_t d = sa3_delta(t3[k].a); if (d == 0x7FFFFFFF) { fprintf(stderr, "[bgprog] %s: not found in this ROM\n", t3[k].n); continue; }
            reg(t3[k].a + d, t3[k].f, t3[k].n);
        }
    }
    if (game == 3) { int32_t d = sa3_delta(0x08052798); A_curtask = 0x03003b60; A_bgpal = 0x03003d30; A_objpal = 0x03003370; E_water = d == 0x7FFFFFFF ? 0 : 0x08052798u + d; }
    if (E_beam) ws_add_hook_site(E_beam); if (E_water) ws_add_hook_site(E_water);
    for (int i = 0; i < nprog; i++) ws_add_hook_site(progs[i].entry & ~1u);
    fprintf(stderr, "[bgprog] %d background programs for game %d\n", nprog, game);
}

/* ---- per-frame state ------------------------------------------------------------------------------------------------------ */
typedef struct { int valid, prog; Out nat, wide; uint64_t frame; int x0, y0; } Res;
/* results of the last few routine runs, newest first: the GBA may show the values one frame later than the routine computed
 * them (the VBlank copy and the routine's place in the task list vary by stage), so the self-check picks the run whose native
 * lines match what was drawn, and that run's wide lines are shown with it */
#define NHIST 3
static Res hist[NHIST], pend, act;
uint32_t bgprog_test_hijack;   /* headless test aid only */
static int armed = -1; static uint32_t exit_pc; static int arg0, arg1;
static int logon = -1, nlogged; static unsigned st_ok[MAXPROG], st_bad[MAXPROG], st_frames; static unsigned st_badlayer[MAXPROG][4];

static int ov_on, ov_cx, ov_cy;   /* SA_ROWSWEEP test aid: camera override */
static void run(int p, Out *o, int wide) {
    memset(o, 0, sizeof *o);
    o->wide = wide; o->H = wide ? 240 : 160; o->W = wide ? 426 : 240;
    int ncx = ov_on ? ov_cx : camfield(0), ncy = ov_on ? ov_cy : camfield(camw);
    o->nax = arg0; o->nay = arg1; o->ncx = ncx; o->ncy = ncy;
    int dx = wide ? G->ws_x0 : 0, dy = wide ? G->ws_y0 : 0;
    o->ax = arg0 - dx; o->ay = arg1 - dy; o->cx = ncx - dx; o->cy = ncy - dy;
    if (wide && !SA_ENV_FLAG("SA_BGP_NOCLAMP")) {   /* the decomp's camera never leaves the level: clamp the view's top-left */
        if (o->ax < 0) o->ax = 0; if (o->ay < 0) o->ay = 0; if (o->cx < 0) o->cx = 0; if (o->cy < 0) o->cy = 0;
        if (A_coll && game != 3) { int mw = pxw() - o->W, mh = pxh() - o->H;
            if (mw > 0) { if (o->ax > mw) o->ax = mw; if (o->cx > mw) o->cx = mw; }
            if (mh > 0) { if (o->ay > mh) o->ay = mh; if (o->cy > mh) o->cy = mh; } }
    }
    /* SA2 boss acts call the act routines with the stage timer / a constant instead of the camera
       (StageBgUpdate_Zone2ActBoss -> Zone2Acts12(gStageTime, 4000), Zone7ActBoss -> Zone7BgUpdate_Inside(gStageTime, 945)):
       those arguments are not camera positions, so the wide view must not shift them. */
    if (game == 2) { int lv = S8(A_level); if (lv >= 0 && lv < 28 && (lv & 3) == 2) { o->ax = arg0; o->ay = arg1; } }
    progs[p].fn(o);
}

/* ---- searchlight beams (SA1 Secret Base, SA2 Ice Paradise: Task_SpotlightBeam, shared/stage/spot_light_beam_task.c) --------------
 * A beam is the area between two rays from a point below the GBA screen (A: 60,200 on WIN0; B: 200,240 on WIN1) at angles
 * unk0 +- unkB; the task rasterises it into per-line WINxH for the 160 GBA lines. The wide view draws the same two rays over
 * its whole area: x(y) = unk6 - tan(angle) * (unk8 - y) / 256, in GBA screen coordinates (y may be < 0 or >= 160). The rays
 * are taken from the task's own state when it returns; ppu.c uses them only when they agree with the WINxH values of the
 * native lines (otherwise it falls back to fitting the edges it can see). */
static uint32_t taskdata(void) { return 0x03000000u + U16(U32(A_curtask) + 6); }
static int tan8(int a) { int c = COS(a & 0x3FF) >> 6; return c ? Div((SIN(a & 0x3FF) >> 6) << 8, c) : 0x7FFFFFFF; }
static void beam_eval(void) {
    uint32_t d = beam_task; int a0 = S16(d), ox = S16(d + 6), oy = S16(d + 8), w = U8(d + 10) & 1, hb = U8(d + 11);
    memmove(&beams[w][1], &beams[w][0], sizeof(Beam) * (NBEAM - 1));
    Beam *b = &beams[w][0]; memset(b, 0, sizeof *b); b->frame = G->frame_count;
    if (!hb) return;
    int t1 = tan8(a0 + hb), t2 = tan8(a0 - hb); if (t1 == 0x7FFFFFFF || t2 == 0x7FFFFFFF) return;
    if (t1 < t2) { int t = t1; t1 = t2; t2 = t; }   /* larger tangent = left ray */
    b->bl = t1 / 256.0; b->al = ox - b->bl * oy; b->br = t2 / 256.0; b->ar = ox - b->br * oy; b->valid = 1;
}
int bgprog_beam(int w, int k, double *al, double *bl, double *ar, double *br) {
    if (w < 0 || w > 1 || k < 0 || k >= NBEAM || !beams[w][k].valid || G->frame_count - beams[w][k].frame > (uint64_t)(k + 3)) return 0;
    *al = beams[w][k].al; *bl = beams[w][k].bl; *ar = beams[w][k].ar; *br = beams[w][k].br; return 1;
}
/* ---- SA3 water (shared/stage/water_effects.c, Task_StageWaterTask) ---------------------------------------------------------
 * While the water surface is on the GBA screen the water task (which runs after the stage's background routine) rewrites
 * the BG3HOFS table: rows below the surface sway, rows above it take gBgScrollRegs[3][0]. Applied to the run of this frame,
 * native and wide, when the task returns. */
static void water_eval(void);

/* SA_ROWSWEEP=<frame> (test aid): sweep the camera over the act's whole range (gCamera minX..maxX, minY..maxY) and report, per layer the program
 * owns, the background map rows the wide view can show that the GBA's own 160 lines never show (candidates for junk past the art). */
static void rowsweep(int p) {
    static Out tmp; int a0 = arg0, a1 = arg1, ncx0 = camfield(0), ncy0 = camfield(camw);
    int off = game == 1 ? 20 : game == 2 ? 0x28 : 0x10, minY = camfield(off), maxY = camfield(off + (game == 1 ? 2 : 4)), minX = camfield(off + (game == 1 ? 4 : 8)), maxX = camfield(off + (game == 1 ? 6 : 12));
    static uint8_t nrow[4][512], wrow[4][512], ncol[4][512], wcol[4][512]; memset(nrow, 0, sizeof nrow); memset(wrow, 0, sizeof wrow);
    memset(ncol, 0, sizeof ncol); memset(wcol, 0, sizeof wcol); unsigned own = 0, zm = 0;
    for (int pass = 0; pass < 2; pass++) for (int cx = minX; cx <= maxX; cx += (maxX - minX) / 24 + 1) for (int cy = minY; cy <= maxY; cy += 4) {
        int wide = pass, H = wide ? 240 : 160; int y0 = wide ? 40 : 0, x0 = wide ? 93 : 0;
        int vcy = cy, vcx = cx;   /* top-left of the view being evaluated */
        if (vcy + H > maxY) continue; if (vcx + (wide ? 426 : 240) > maxX && maxX - minX > 426) continue;
        ov_on = 1; ov_cx = vcx + x0; ov_cy = vcy + y0; arg0 = a0 + (ov_cx - ncx0); arg1 = a1 + (ov_cy - ncy0);
        { int sx0 = G->ws_x0, sy0 = G->ws_y0; G->ws_x0 = x0; G->ws_y0 = y0; run(p, &tmp, wide); G->ws_x0 = sx0; G->ws_y0 = sy0; }
        own |= tmp.own; if (wide) zm |= tmp.zoom | tmp.nzoom;
        for (int b = 0; b < 4; b++) if (tmp.own >> b & 1) { int vm = ((G->io[8 + 2 * b + 1] >> 7) & 1) ? 511 : 255;
            int hm = ((G->io[8 + 2 * b + 1] >> 6) & 1) ? 511 : 255, W = wide ? 426 : 240;
            for (int i = 0; i < H; i++) if (tmp.set[i] >> b & 1) { (wide ? wrow : nrow)[b][(tmp.v[b][i] + i) & vm] = 1;
                for (int x = 0; x < W; x++) (wide ? wcol : ncol)[b][(tmp.h[b][i] + x) & hm] = 1; } }
    }
    ov_on = 0; arg0 = a0; arg1 = a1;
    fprintf(stderr, "[rowsweep] %s cam x %d..%d y %d..%d\n", progs[p].name, minX, maxX, minY, maxY);
    for (int b = 0; b < 4; b++) if (own >> b & 1) {
        fprintf(stderr, "[rowsweep] %s bg%d%s native rows:", progs[p].name, b, zm >> b & 1 ? " (fit mode U/N: drawn from the GBA picture)" : "");
        for (int r = 0; r < 512; r++) if (nrow[b][r] && (r == 0 || !nrow[b][r - 1])) { int e = r; while (e + 1 < 512 && nrow[b][e + 1]) e++; fprintf(stderr, " %d-%d", r, e); }
        fprintf(stderr, " | wide-only:");
        for (int r = 0; r < 512; r++) if (wrow[b][r] && !nrow[b][r] && (r == 0 || !(wrow[b][r - 1] && !nrow[b][r - 1]))) { int e = r; while (e + 1 < 512 && wrow[b][e + 1] && !nrow[b][e + 1]) e++; fprintf(stderr, " %d-%d", r, e); }
        int hm = ((G->io[8 + 2 * b + 1] >> 6) & 1) ? 511 : 255; fprintf(stderr, " | columns wide-only:");
        for (int c = 0; c <= hm; c++) if (wcol[b][c] && !ncol[b][c] && (c == 0 || !(wcol[b][c - 1] && !ncol[b][c - 1]))) { int e = c; while (e + 1 <= hm && wcol[b][e + 1] && !ncol[b][e + 1]) e++; fprintf(stderr, " %d-%d", c, e); }
        fprintf(stderr, "\n"); }
}
void bgprog_hook(GBA *g, uint32_t pc) {
    G = g;
    if (beam_armed && pc == beam_exit) { beam_armed = 0; beam_eval(); }
    if (water_armed && pc == water_exit) { water_armed = 0; water_eval(); }
    if (E_beam && pc == E_beam) { beam_armed = 1; beam_task = taskdata(); beam_exit = g->r[14] & ~1u; ws_add_hook_site(beam_exit); return; }
    if (E_water && pc == E_water) { water_armed = 1; water_task = taskdata(); water_exit = g->r[14] & ~1u; ws_add_hook_site(water_exit); return; }
    if (armed >= 0 && pc == exit_pc) {   /* the routine returned: evaluate on the state it left */
        int p = armed; armed = -1;
        if (!g->ws_act) { pend.valid = 0; return; }
        memmove(&hist[1], &hist[0], sizeof(Res) * (NHIST - 1));
        Res *r = &hist[0]; run(p, &r->nat, 0); run(p, &r->wide, 1);
        r->valid = 1; r->prog = p; r->frame = g->frame_count; r->x0 = g->ws_x0; r->y0 = g->ws_y0;
        { static long sw = -2; if (sw == -2) sw = getenv("SA_ROWSWEEP") ? atol(getenv("SA_ROWSWEEP")) : -1; if (sw >= 0 && (long)g->frame_count == sw) rowsweep(p); }
        return;
    }
    for (int i = 0; i < nprog; i++) if ((progs[i].entry & ~1u) == pc) {
        if (bgprog_test_hijack && A_curtask) {   /* headless test aid (SA_ENDING): the task running this stage routine continues at a ROM routine */
            uint32_t t = U32(A_curtask);
            if ((t >> 24) == 3) { uint32_t v = bgprog_test_hijack | 1u;
                if (getenv("SA_STUB") && (bgprog_test_hijack & 0x1FFFFFF) >= 4) memcpy(g->rom + ((bgprog_test_hijack & 0x1FFFFFF) - 4), g->iwram + ((t + 8) & 0x7FFF), 4);   /* the stub restores this main */
                memcpy(g->iwram + ((t + 8) & 0x7FFF), &v, 4);
                fprintf(stderr, "[ending] f%llu task %08X main -> %08X\n", (unsigned long long)g->frame_count, t, v); bgprog_test_hijack = 0; }
        }
        armed = i; arg0 = (int32_t)g->r[0]; arg1 = (int32_t)g->r[1];
        if (game == 1) { arg0 = (int16_t)arg0; arg1 = (int16_t)arg1; }
        exit_pc = g->r[14] & ~1u; ws_add_hook_site(exit_pc);
        return;
    }
}
void bgprog_vblank(GBA *g) {
    G = g;
}
/* Water surface above the GBA screen (shared/stage/water_effects.c: unk2 == 0, the whole GBA screen is under water and Palette RAM
 * holds the underwater palette from line 0 on). The wide view still sees the rows above the surface: they take the stage's
 * normal palette (gBgPalette / gObjPalette, the buffers the underwater palette is made from). Returns 1 and the surface line
 * (GBA screen coordinates, <= 0) when that is the case. */
int bgprog_water_top(GBA *g, int *rel, const uint8_t **bgpal, const uint8_t **objpal) {
    G = g; if (!game || !A_bgpal || !g->ws_act) return 0;
    int lvl, on;
    if (game == 1) { on = U8(A_water + 1) == 0; lvl = S16(A_water + 2); }
    else if (game == 2) { on = U8(A_water) && U8(A_water + 2) == 0; lvl = S16(A_water + 4); }
    else { uint32_t t = U32(A_cam + 0x54); if ((t >> 24) != 3) return 0; uint32_t d = 0x03000000u + U16(t + 6); on = U8(d) && U8(d + 2) == 0; lvl = S16(d + 4); }
    if (!on || lvl <= 0) return 0;
    int r = lvl - camfield(camw); if (r > 0 || r < -64) return 0;
    if (SA_ENV_FLAG("SA_WATERLOG")) fprintf(stderr, "[watertop] f%llu rel=%d\n", (unsigned long long)g->frame_count, r);
    *rel = r; *bgpal = g->iwram + (A_bgpal & 0x7FFF); *objpal = g->iwram + (A_objpal & 0x7FFF); return 1;
}
static void water_eval(void) {
    uint32_t d = water_task;
    if (!hist[0].valid || hist[0].frame != G->frame_count || !(hist[0].nat.own & 8)) return;
    if (SA_ENV_FLAG("SA_WATERLOG")) fprintf(stderr, "[water] f%llu active=%d level=%d camy=%d rel=%d\n", (unsigned long long)G->frame_count, U8(d), S16(d + 4), camfield(camw), S16(d + 4) - camfield(camw));
    if (!U8(d) || !single_sa3()) return;
    int lvl = S16(d + 4); uint32_t timer = (T32() & 0x1FF) >> 1;
    for (int k = 0; k < 2; k++) {
        Out *o = k ? &hist[0].wide : &hist[0].nat; int sy = (int16_t)(lvl - o->cy), flat = k ? o->f3h : scroll(3, 0);
        for (int line = 0; line < o->H; line++)
            o->h[3][line] = (uint16_t)(sy < line ? (SIN(((timer + line * 2) * 0x10) & 0x3FF) >> 12) + 8 : flat);
    }
}

/* self-check of the native evaluation against the registers lines 0..159 were drawn with; returns the layers that pass */
static int tmp_dh[4], tmp_dv[4], cur_dh[4], cur_dv[4], lay_dh[4], lay_dv[4], tmp_sh[4], lay_sh[4];
/* entry the GBA showed on native line i for alignment sh (sh 1: line i shows entry i-1, as the HBlank DMA delivers it here) */
static int ent(int i, int sh) { return i - sh < 0 ? 0 : i - sh; }
static int layer_bad(const Res *rs, int b, int sh, int *n_out) {
    int n = 0, bad = 0;
    for (int i = 0; i < 160; i++) {
        int e = ent(i, sh); if (!(rs->nat.set[e] & (1u << b))) continue;
        n++;
        int h = ppu_snap_io16(i, 0x10 + b * 4) & 0x1FF, v = ppu_snap_io16(i, 0x12 + b * 4) & 0x1FF;
        if (h != (rs->nat.h[b][e] & 0x1FF) || v != (rs->nat.v[b][e] & 0x1FF)) bad++;
    }
    *n_out = n; return bad;
}
static unsigned check_res(const Res *rs, int quiet) {
    unsigned ok = 0;
    for (int b = 0; b < 4; b++) {
        if (!(rs->nat.own & (1u << b))) continue;
        int n0, n1, b0 = layer_bad(rs, b, 0, &n0), b1 = layer_bad(rs, b, 1, &n1), sh = b1 < b0 ? 1 : 0, n = sh ? n1 : n0, bad = sh ? b1 : b0;
        int dh0 = 0, dv0 = 0;
        if (n && bad > 2) {   /* the whole layer off by the same small amount (a scroll the ROM steps outside the routine): take the ROM's */
            int same = 1, first = 1;
            for (int i = 0; i < 160 && same; i++) { int e = ent(i, sh); if (rs->nat.set[e] & (1u << b)) {
                int dh = ((ppu_snap_io16(i, 0x10 + b * 4) - rs->nat.h[b][e]) & 0x1FF), dv = ((ppu_snap_io16(i, 0x12 + b * 4) - rs->nat.v[b][e]) & 0x1FF);
                if (dh > 255) dh -= 512; if (dv > 255) dv -= 512;
                if (first) { dh0 = dh; dv0 = dv; first = 0; } else if (dh != dh0 || dv != dv0) same = 0; } }
            if (same && abs(dh0) <= 4 && abs(dv0) <= 4) bad = 0; else dh0 = dv0 = 0;
        }
        tmp_dh[b] = dh0; tmp_dv[b] = dv0; tmp_sh[b] = sh;
        if (n && bad <= 2) ok |= 1u << b;
        else if (!quiet && logon && nlogged < 400) {
            nlogged++;
            for (int i = 0; i < 160; i++) { int e = ent(i, sh); if (rs->nat.set[e] & (1u << b)) {
                int h = ppu_snap_io16(i, 0x10 + b * 4) & 0x1FF, v = ppu_snap_io16(i, 0x12 + b * 4) & 0x1FF;
                if (h != (rs->nat.h[b][e] & 0x1FF) || v != (rs->nat.v[b][e] & 0x1FF)) {
                    fprintf(stderr, "[bgprog] f%llu %s bg%d line %d: rom %d,%d prog %d,%d (%d/%d bad, shift %d)\n", (unsigned long long)G->frame_count, progs[rs->prog].name, b, i, h, v, rs->nat.h[b][e] & 0x1FF, rs->nat.v[b][e] & 0x1FF, bad, n, sh); break; } } }
        }
        if (!quiet && rs->prog < MAXPROG && !(ok & (1u << b))) st_badlayer[rs->prog][b]++;
    }
    return ok;
}

static unsigned frame_mask; static int8_t layer_src[4];
static void dump(GBA *g) {   /* SA_BGDUMP=frame[,frame2...]: native program vs the registers the lines were drawn with */
    static long fr[16]; static int nf = -1;
    if (nf < 0) { nf = 0; const char *e = getenv("SA_BGDUMP"); while (e && *e && nf < 16) { fr[nf++] = strtol(e, (char **)&e, 10); if (*e == ',') e++; } }
    int hit = 0; for (int k = 0; k < nf; k++) hit |= fr[k] == (long)g->frame_count; if (!hit) return;
    fprintf(stderr, "[bgdump] f%llu %s T=%u args=%d,%d cam=%d,%d own=%x\n", (unsigned long long)g->frame_count, progs[act.prog].name, T32(), act.nat.nax, act.nat.nay, act.nat.ncx, act.nat.ncy, act.nat.own);
    for (int k = 0; k < NHIST; k++) { fprintf(stderr, "  hist%d valid=%d f%llu args=%d,%d cam=%d,%d", k, hist[k].valid, (unsigned long long)hist[k].frame, hist[k].nat.nax, hist[k].nat.nay, hist[k].nat.ncx, hist[k].nat.ncy);
        for (int b = 0; b < 4; b++) if (hist[k].nat.own & (1u << b)) { int bad = 0, fl = -1; for (int i = 0; i < 160; i++) if ((hist[k].nat.set[i] >> b) & 1) { if (((ppu_snap_io16(i, 0x10 + b * 4) ^ hist[k].nat.h[b][i]) & 0x1FF) || ((ppu_snap_io16(i, 0x12 + b * 4) ^ hist[k].nat.v[b][i]) & 0x1FF)) { bad++; if (fl < 0) fl = i; } }
            fprintf(stderr, " bg%d bad %d first %d (prog %d,%d rom %d,%d)", b, bad, fl, fl >= 0 ? hist[k].nat.h[b][fl] & 0x1FF : 0, fl >= 0 ? hist[k].nat.v[b][fl] & 0x1FF : 0, fl >= 0 ? ppu_snap_io16(fl, 0x10 + b * 4) & 0x1FF : 0, fl >= 0 ? ppu_snap_io16(fl, 0x12 + b * 4) & 0x1FF : 0); }
        fprintf(stderr, "\n"); }
    { const char *e = getenv("SA_BGDUMP_K"); if (e) act = hist[atoi(e)]; }
    for (int b = 0; b < 4; b++) if (act.nat.own & (1u << b))
        for (int i = 0; i < 160; i++) fprintf(stderr, "  bg%d %3d rom %3d,%3d prog %3d,%3d%s%s\n", b, i, ppu_snap_io16(i, 0x10 + b * 4) & 0x1FF, ppu_snap_io16(i, 0x12 + b * 4) & 0x1FF,
            act.nat.h[b][i] & 0x1FF, act.nat.v[b][i] & 0x1FF, (act.nat.set[i] >> b) & 1 ? "" : " (unset)",
            ((ppu_snap_io16(i, 0x10 + b * 4) ^ act.nat.h[b][i]) & 0x1FF) || ((ppu_snap_io16(i, 0x12 + b * 4) ^ act.nat.v[b][i]) & 0x1FF) ? "  <<" : "");
}
int bgprog_zoom_origin(int b, int *h, int *v) {   /* the picture's map position on the GBA screen (its native line-0 scroll) */
    if (!act.valid || b < 0 || b > 3) return 0; *h = act.nat.h[b][0] & 0x1FF; *v = act.nat.v[b][0] & 0x1FF; return 1;
}
unsigned bgprog_zoom(void) { return act.valid ? (act.wide.zoom & frame_mask) : 0; }
/* fit mode N layers this frame: they are drawn from the registers the GBA drew its own 160 lines with, so they don't need the
   self-check to pass (only that the stage's routine ran this frame) */
/* Build 55: only layers whose native output matched the ROM this frame (the self-check). The SA3 zone-select room (level 1) runs hub 7's
   routine but scrolls its own BG3 (the monitor screens, the checker floor): there the program doesn't match, and scaling the GBA's picture
   1.5x moved the screens against their monitors. Those layers fall back to the ROM's registers 1:1, locked to the room. SA_NZOOMCHK_OLD=1. */
unsigned bgprog_nzoom(GBA *g) { G = g; if (!(hist[0].valid && g->ws_act && (g->frame_count - hist[0].frame <= 2 || !SA_ENV_FLAG("SA_PAUSEBG_OLD")))) return 0;
    return SA_ENV_FLAG("SA_NZOOMCHK_OLD") ? hist[0].wide.nzoom : (hist[0].wide.nzoom & frame_mask); }
unsigned bgprog_nclip(GBA *g) { G = g; if (!(hist[0].valid && g->ws_act && (g->frame_count - hist[0].frame <= 2 || !SA_ENV_FLAG("SA_PAUSEBG_OLD")))) return 0;
    return hist[0].wide.nclip; }      /* the routine ran this frame: no self-check needed (the layer is not program-driven) */
unsigned bgprog_frame(GBA *g, int Ltop, int Lbot) {
    (void)Ltop; (void)Lbot; G = g;
    if (logon < 0) logon = SA_ENV_FLAG("SA_BGLOG");
    frame_mask = 0;
    /* lines an HBlank callback writes from RAM while the frame is drawn (boss timers): take the value of this frame */
    for (int k = 0; k < NHIST; k++) if (hist[k].valid && hist[k].prog < MAXPROG && late_fn[hist[k].prog]) { late_fn[hist[k].prog](&hist[k].nat); late_fn[hist[k].prog](&hist[k].wide); }
    /* Build 56: no age limit on the last run. While a game is paused the stage routine doesn't run, but the GBA keeps showing the
       table it wrote last; the per-layer check below still compares that run against the registers the GBA draws with, so a paused
       frame keeps the wide output, and anything else (another screen) fails the check. The old 30-frame limit dropped the paused
       picture to the ROM's 160-line registers stretched 1:1 (bands, junk rows, Sunset Hill's green strip). SA_PAUSEBG_OLD=1. */
    if (!hist[0].valid || !g->ws_act || (g->frame_count - hist[0].frame > 30 && SA_ENV_FLAG("SA_PAUSEBG_OLD"))) { act.valid = 0; return 0; }
    {   /* Per layer: a native line counts as right when it equals the line some recent run produced (at either alignment): the
           GBA shows a run one frame late, splits a lag frame between two runs, and lets the beam overtake a table the routine
           is still writing. A wrong formula matches none of them. The run that explains the most lines supplies the wide view. */
        unsigned got = 0;
        for (int b = 0; b < 4; b++) {
            layer_src[b] = -1; lay_dh[b] = lay_dv[b] = lay_sh[b] = 0;
            if (!(hist[0].nat.own & (1u << b))) continue;
            int bestk = -1, bestsh = 0, bestn = -1, n = 0, bad = 0;
            int cnt[NHIST][2]; memset(cnt, 0, sizeof cnt);
            for (int i = 0; i < 160; i++) {
                int h = ppu_snap_io16(i, 0x10 + b * 4) & 0x1FF, v = ppu_snap_io16(i, 0x12 + b * 4) & 0x1FF, any = 0, cons = 0;
                for (int k = 0; k < NHIST; k++) { if (!hist[k].valid || hist[k].prog != hist[0].prog) continue;
                    for (int sh = 0; sh < 2; sh++) { int e = ent(i, sh); if (!(hist[k].nat.set[e] & (1u << b))) continue; cons = 1;
                        if (h == (hist[k].nat.h[b][e] & 0x1FF) && v == (hist[k].nat.v[b][e] & 0x1FF)) { any = 1; cnt[k][sh]++; } } }
                if (cons) { n++; if (!any) bad++; }
            }
            for (int k = 0; k < NHIST; k++) for (int sh = 0; sh < 2; sh++) if (cnt[k][sh] > bestn) { bestn = cnt[k][sh]; bestk = k; bestsh = sh; }
            if (n && bad <= 2) { got |= 1u << b; layer_src[b] = (int8_t)bestk; lay_sh[b] = bestsh; }
            else {   /* whole layer off by a constant small amount (scroll stepped outside the routine): take the ROM's offset */
                if (check_res(&hist[0], 1) & (1u << b)) { got |= 1u << b; layer_src[b] = 0; lay_dh[b] = tmp_dh[b]; lay_dv[b] = tmp_dv[b]; lay_sh[b] = tmp_sh[b]; }
            }
        }
        act = hist[0];
        {   /* SA_SNAPLOG=1: snap check (Rush Addendum 182), in map-row space: parallax bands belong to rows of the background
               map, so the HOFS a map row is drawn with must change smoothly from frame to frame wherever it is on the screen. A row
               whose per-frame step jumps by more than 8 px against its own previous step counts as a snap. */
            static int sl = -1; if (sl < 0) sl = SA_ENV_FLAG("SA_SNAPLOG");
            static int16_t RH[2][4][512], PDH[2][4][512]; static uint8_t RSEEN[2][4][512]; static uint64_t PF[2]; static int PPROG[2] = {-1, -1};
            static unsigned long SNAPS[2], CHECKED[2];
            if (sl) for (int nv = 0; nv < 2; nv++) {
                int16_t (*rh)[512] = RH[nv], (*pdh)[512] = PDH[nv]; uint8_t (*rseen)[512] = RSEEN[nv]; uint64_t pf = PF[nv]; int pprog = PPROG[nv]; unsigned long snaps = SNAPS[nv], checked = CHECKED[nv];
                Out *w = nv ? &act.nat : &act.wide; int yo = nv ? 0 : act.y0; int cont_ok = act.frame == pf + 1 && act.prog == pprog;
                int16_t nh[512]; uint8_t ns[512];
                for (int b = 0; b < 4; b++) {
                    memset(ns, 0, sizeof ns);
                    if (got & w->own & (1u << b)) for (int i = 0; i < w->H; i++) { int r = ((int)w->v[b][i] + i - yo) & 511; nh[r] = (int16_t)(w->h[b][i] & 0x1FF); ns[r] = 1; }
                    for (int r = 0; r < 512; r++) {
                        if (!ns[r]) { rseen[b][r] = 0; continue; }
                        if (cont_ok && rseen[b][r]) {
                            int mw = ((G->io[8 + 2 * b + 1] >> 6) & 1) ? 512 : 256;
                            int dh = ((nh[r] - rh[b][r] + mw / 2) & (mw - 1)) - mw / 2;
                            if (rseen[b][r] == 2) { checked++; int j = ((dh - pdh[b][r] + mw / 2) & (mw - 1)) - mw / 2;
                                if (j > 8 || j < -8) { snaps++; if (snaps < 40 && !nv) fprintf(stderr, "[snap] f%llu %s bg%d row %d step %d after %d\n", (unsigned long long)act.frame, progs[act.prog].name, b, r, dh, pdh[b][r]); } }
                            pdh[b][r] = (int16_t)dh; rseen[b][r] = 2;
                        } else rseen[b][r] = 1;
                        rh[b][r] = nh[r];
                    }
                }
                PF[nv] = act.frame; PPROG[nv] = act.prog; SNAPS[nv] = snaps; CHECKED[nv] = checked;
            }
            if (sl) {
                if (act.frame % 600 == 0) fprintf(stderr, "[snapsum] f%llu wide %lu snaps in %lu row-steps, native (ROM) %lu in %lu\n", (unsigned long long)act.frame, SNAPS[0], CHECKED[0], SNAPS[1], CHECKED[1]);
            }
        }
        if (got != hist[0].nat.own) (void)check_res(&hist[0], 0);   /* log the failing layers of the newest run */
        frame_mask = got & hist[0].wide.own;
    }
    dump(g);
    if (hist[0].prog < MAXPROG) { if (frame_mask == hist[0].nat.own) st_ok[hist[0].prog]++; else st_bad[hist[0].prog]++; }
    if (logon && ++st_frames % 60 == 0) {
        for (int p = 0; p < nprog; p++) if (st_ok[p] + st_bad[p]) {
            fprintf(stderr, "[bgprog] f%llu %s: %u ok %u fail (layers %u/%u/%u/%u)\n", (unsigned long long)g->frame_count, progs[p].name, st_ok[p], st_bad[p],
                    st_badlayer[p][0], st_badlayer[p][1], st_badlayer[p][2], st_badlayer[p][3]);
            st_ok[p] = st_bad[p] = 0; memset(st_badlayer[p], 0, sizeof st_badlayer[p]); }
    }
    return frame_mask;
}
/* registers for canvas line L of the owned layers: the decomp-wide line L + y0, shifted into the canvas (x0, y0) */
unsigned bgprog_line(GBA *g, int L) {
    if (!frame_mask) return 0;
    int i = L + g->ws_y0; if (i < 0) i = 0; if (i >= act.wide.H) i = act.wide.H - 1;
    for (int b = 0; b < 4; b++) if (frame_mask & (1u << b)) {
        const Out *w = &hist[layer_src[b] < 0 ? 0 : layer_src[b]].wide;
        int e = ent(i, lay_sh[b]);
        uint16_t h = (uint16_t)(w->h[b][e] + g->ws_x0 + lay_dh[b]), v = (uint16_t)(w->v[b][e] + g->ws_y0 + lay_dv[b]);
        memcpy(g->io + 0x10 + b * 4, &h, 2); memcpy(g->io + 0x12 + b * 4, &v, 2);
    }
    return frame_mask;
}
