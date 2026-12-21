#include "launcher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>

/* build 59: , ; ' = ` \\ * < and four arrows (\x01 left \x02 up \x03 right \x04 down) for the CONTROLS screen's key labels */
static const char *FONT_CH = " -:>/[]0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.()+!?_,;'=`\\*<\x01\x02\x03\x04";
static const uint8_t FONT[][5] = {
 {0,0,0,0,0},{8,8,8,8,8},{0,0x36,0x36,0,0},{0x41,0x22,0x14,8,0},{0x20,0x10,8,4,2},{0,0x7F,0x41,0x41,0},{0,0x41,0x41,0x7F,0},
 {0x3E,0x51,0x49,0x45,0x3E},{0,0x42,0x7F,0x40,0},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},
 {0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{1,0x71,9,5,3},{0x36,0x49,0x49,0x49,0x36},{6,0x49,0x49,0x29,0x1E},
 {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},
 {0x7F,9,9,9,1},{0x3E,0x41,0x49,0x49,0x7A},{0x7F,8,8,8,0x7F},{0,0x41,0x7F,0x41,0},{0x20,0x40,0x41,0x3F,1},{0x7F,8,0x14,0x22,0x41},
 {0x7F,0x40,0x40,0x40,0x40},{0x7F,2,0x0C,2,0x7F},{0x7F,4,8,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},{0x7F,9,9,9,6},{0x3E,0x41,0x51,0x21,0x5E},
 {0x7F,9,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{1,1,0x7F,1,1},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},
 {0x63,0x14,8,0x14,0x63},{7,8,0x70,8,7},{0x61,0x51,0x49,0x45,0x43},
 {0,0x60,0x60,0,0},{0,0x1C,0x22,0x41,0},{0,0x41,0x22,0x1C,0},{8,8,0x3E,8,8},{0,0,0x5F,0,0},{2,1,0x51,9,6},{0x40,0x40,0x40,0x40,0x40},
 {0,0x50,0x30,0,0},{0,0x56,0x36,0,0},{0,0,3,0,0},{0x14,0x14,0x14,0x14,0x14},{0,1,2,0,0},{2,4,8,0x10,0x20},{0x14,8,0x3E,8,0x14},{0,8,0x14,0x22,0x41},
 {8,0x1C,0x2A,8,8},{4,2,0x7F,2,4},{8,8,0x2A,0x1C,8},{0x10,0x20,0x7F,0x20,0x10}};

int ui_text_w(const char *t, int scale) { return (int)strlen(t) * 6 * scale - scale; }
void ui_text(uint32_t *fb, int W, int H, int x, int y, const char *t, uint32_t col, int scale) {
    for (; *t; t++, x += 6 * scale) {
        const char *p = strchr(FONT_CH, toupper((unsigned char)*t)); if (!p || !*t) continue;
        const uint8_t *gl = FONT[p - FONT_CH];
        for (int cx = 0; cx < 5; cx++) for (int cy = 0; cy < 7; cy++) if ((gl[cx] >> cy) & 1)
            for (int sx = 0; sx < scale; sx++) for (int sy = 0; sy < scale; sy++) {
                int px = x + cx * scale + sx, py = y + cy * scale + sy;
                if (px >= 0 && px < W && py >= 0 && py < H) fb[py * W + px] = col; }
    }
}

void launcher_init(LGame g[LGAMES]) {
    static const char *N[LGAMES] = {"SONIC ADVANCE", "SONIC ADVANCE 2", "SONIC ADVANCE 2 SP", "SONIC ADVANCE 3", "SONIC ADVANCE 3 SP"};
    static const char *S[LGAMES] = {"SUPER FORM + CHEATS", "SUPER FORM + CHEATS", "SA2 HACK  SUPER FORM + CHEATS", "SUPER FORM + CHEATS", "SA3 HACK  SUPER FORM + CHEATS"};
    for (int i = 0; i < LGAMES; i++) { g[i].name = N[i]; g[i].sub = S[i]; g[i].path[0] = 0; g[i].found = 0; }
}

int launcher_identify(const unsigned char *h, long size) {
    if (size < 0xB0 || size > 0x02000000) return 0;
    if (!memcmp(h + 0xAC, "ASO", 3)) return LG_SA1;
    if (!memcmp(h + 0xAC, "A2N", 3)) return size > 0x01000000 ? LG_SA2SP : LG_SA2;  /* same rule as ws_select_rom */
    if (!memcmp(h + 0xAC, "B3S", 3)) return size > 0x01000000 ? LG_SP : LG_SA3;     /* same rule as ws_select_rom */
    return 0;
}
int launcher_probe_file(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    unsigned char h[0xB0]; fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    int ok = fread(h, 1, sizeof h, f) == sizeof h; fclose(f);
    return ok ? launcher_identify(h, sz) : 0;
}
int launcher_add_path(LGame g[LGAMES], const char *path) {
    int id = launcher_probe_file(path); if (!id || strlen(path) >= LPATH) return 0;
    snprintf(g[id - 1].path, LPATH, "%s", path); g[id - 1].found = 1; return id;
}
static int ext_gba(const char *e) { return e[0] == '.' && tolower((unsigned char)e[1]) == 'g' && tolower((unsigned char)e[2]) == 'b' && tolower((unsigned char)e[3]) == 'a'; }
int launcher_scan(LGame g[LGAMES], const char *dir) {
    DIR *d = opendir(dir); if (!d) return 0; int n = 0; struct dirent *e;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name); if (l < 5 || !ext_gba(e->d_name + l - 4)) continue;
        char p[LPATH]; if (snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p) continue;
        int id = launcher_probe_file(p); if (!id) continue;
        if (!g[id - 1].found) { launcher_add_path(g, p); n++; }          /* first hit wins; a remembered path is kept */
    }
    closedir(d); return n;
}
void launcher_verify(LGame g[LGAMES]) {
    for (int i = 0; i < LGAMES; i++) if (g[i].path[0] && launcher_probe_file(g[i].path) != i + 1) { g[i].path[0] = 0; g[i].found = 0; }
}
int launcher_cfg_load(LGame g[LGAMES], int *last, const char *cfg) {
    FILE *f = fopen(cfg, "r"); if (!f) return 0; char ln[LPATH + 16];
    char rp[LGAMES][LPATH]; int has[LGAMES] = {0}, v2 = 0, lv = -1;
    while (fgets(ln, sizeof ln, f)) {
        ln[strcspn(ln, "\r\n")] = 0;
        if (!strcmp(ln, "cfg=2")) v2 = 1;
        else if (!strncmp(ln, "last=", 5)) lv = atoi(ln + 5);
        else if (!strncmp(ln, "rom", 3) && ln[3] >= '1' && ln[3] <= '0' + LGAMES && ln[4] == '=') { int i = ln[3] - '1'; snprintf(rp[i], LPATH, "%.*s", LPATH - 1, ln + 5); has[i] = 1; }
    }
    fclose(f);
    /* build 58 and older: rom1..4 = SA1, SA2, SA3, SA3 SP (no SA2 SP slot) */
    static const int OLD[LGAMES] = { 0, 1, 3, 4, -1 };
    for (int i = 0; i < LGAMES; i++) if (has[i]) { int j = v2 ? i : OLD[i]; if (j < 0) continue; snprintf(g[j].path, LPATH, "%s", rp[i]); g[j].found = g[j].path[0] != 0; }
    if (lv >= 0 && lv < LGAMES && last) { int j = v2 ? lv : OLD[lv]; if (j >= 0) *last = j; }
    return 1;
}
int launcher_cfg_save(const LGame g[LGAMES], int last, const char *cfg) {
    FILE *f = fopen(cfg, "w"); if (!f) return 0;
    fprintf(f, "cfg=2\nlast=%d\n", last); for (int i = 0; i < LGAMES; i++) if (g[i].path[0]) fprintf(f, "rom%d=%s\n", i + 1, g[i].path);
    fclose(f); return 1;
}
int launcher_next_ready(const LGame g[LGAMES], int from, int dir) {
    for (int k = 1; k <= LGAMES; k++) { int i = ((from + dir * k) % LGAMES + LGAMES) % LGAMES; if (g[i].found) return i; }
    return -1;
}

static uint32_t mix(uint32_t a, uint32_t b, int t, int d) {            /* t/d blend of a toward b */
    uint32_t r = 0; for (int s = 0; s <= 16; s += 8) { int ca = (a >> s) & 255, cb = (b >> s) & 255; r |= (uint32_t)(ca + (cb - ca) * t / d) << s; } return 0xFF000000u | r;
}
static void rect(uint32_t *fb, int W, int H, int x, int y, int w, int h, uint32_t c) {
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) if (i >= 0 && i < W && j >= 0 && j < H) fb[j * W + i] = c;
}
/* ---- posters: assets/poster1..5.bmp (24-bit, any size), box-filtered to PW x PH once at load ---- */
enum { PW = 50, PH = 89 };                                             /* 9:16; build 59: 5 posters (was 58x103 for 4) */
static uint32_t s_poster[LGAMES][PW * PH]; static int s_poster_ok[LGAMES];
static int load_bmp_to(const char *path, uint32_t *out) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    unsigned char h[54]; if (fread(h, 1, 54, f) != 54 || h[0] != 'B' || h[1] != 'M') { fclose(f); return 0; }
    uint32_t off = h[10] | h[11] << 8 | h[12] << 16 | (uint32_t)h[13] << 24; int w = (int)(h[18] | h[19] << 8 | h[20] << 16 | (uint32_t)h[21] << 24);
    int hh = (int)(h[22] | h[23] << 8 | h[24] << 16 | (uint32_t)h[25] << 24), bpp = h[28] | h[29] << 8, comp = h[30] | h[31] << 8 | h[32] << 16 | h[33] << 24;
    int top = hh < 0; if (top) hh = -hh;
    if (bpp != 24 || comp != 0 || w <= 0 || hh <= 0 || w > 4096 || hh > 4096) { fclose(f); return 0; }
    int stride = (w * 3 + 3) & ~3; unsigned char *px = malloc((size_t)stride * hh);
    if (!px) { fclose(f); return 0; }
    fseek(f, (long)off, SEEK_SET); size_t got = fread(px, 1, (size_t)stride * hh, f); fclose(f);
    if (got != (size_t)stride * hh) { free(px); return 0; }
    for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) {
        int x0 = x * w / PW, x1 = (x + 1) * w / PW, y0 = y * hh / PH, y1 = (y + 1) * hh / PH; if (x1 <= x0) x1 = x0 + 1; if (y1 <= y0) y1 = y0 + 1;
        unsigned r = 0, gg = 0, b = 0, n = 0;
        for (int yy = y0; yy < y1; yy++) { int row = top ? yy : hh - 1 - yy; const unsigned char *p = px + (size_t)row * stride;
            for (int xx = x0; xx < x1; xx++) { b += p[xx * 3]; gg += p[xx * 3 + 1]; r += p[xx * 3 + 2]; n++; } }
        out[y * PW + x] = 0xFF000000u | (r / n) << 16 | (gg / n) << 8 | (b / n);
    }
    free(px); return 1;
}
int launcher_load_posters(const char *dir) {
    int n = 0; char p[LPATH];
    for (int i = 0; i < LGAMES; i++) { snprintf(p, sizeof p, "%sposter%d.bmp", dir, i + 1); if (!s_poster_ok[i] && (s_poster_ok[i] = load_bmp_to(p, s_poster[i]))) n++; }
    return n;
}

void launcher_draw(uint32_t *fb, int W, int H, const LGame g[LGAMES], int sel, unsigned frame, const char *msg) {
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {          /* gradient + slow diagonal stripes */
        uint32_t c = mix(0xFF0B1B4D, 0xFF1A6FD0, y, H);
        if ((((x + y) >> 4) + (int)(frame >> 3)) & 1) c = mix(c, 0xFFFFFFFF, 1, 18);
        fb[y * W + x] = c; }
    const char *t1 = "SONIC ADVANCE TRILOGY"; int sc = 2;
    ui_text(fb, W, H, (W - ui_text_w(t1, sc)) / 2 + 1, 11, t1, 0xFF05102Cu, sc);
    ui_text(fb, W, H, (W - ui_text_w(t1, sc)) / 2, 10, t1, 0xFFFFD040u, sc);
    const char *t2 = "WIDESCREEN EDITION"; ui_text(fb, W, H, (W - ui_text_w(t2, 1)) / 2, 30, t2, 0xFFBFD8FFu, 1);
    /* left: compact tab column; right: five 9:16 posters (build 59: rows 26 px, was 30 for four games) */
    int rx = 10, rw = 132, rh = 25, ry = 49, gap = 5;
    int pgap = 5, pxs = rx + rw + 14, py = ry;
    int pw_total = LGAMES * PW + (LGAMES - 1) * pgap; if (pxs + pw_total > W - 6) pxs = W - 6 - pw_total;
    for (int i = 0; i < LGAMES; i++) {
        int y = ry + i * (rh + gap), on = (i == sel), ok = g[i].found;   /* sel == LGAMES: the CONTROLS item (build 59) */
        rect(fb, W, H, rx - 2, y - 2, rw + 4, rh + 4, on ? mix(0xFFFFD040, 0xFFFFFFFF, (frame >> 2) % 16 < 8 ? (frame >> 2) % 8 : 15 - (frame >> 2) % 16, 16) : 0xFF0A1535);
        rect(fb, W, H, rx, y, rw, rh, on ? 0xFF16306Eu : 0xFF0F2150u);
        uint32_t nc = ok ? (on ? 0xFFFFFFFFu : 0xFFD8E4FFu) : 0xFF7F8AA8u;
        ui_text(fb, W, H, rx + 7, y + 4, g[i].name, nc, 1); ui_text(fb, W, H, rx + 8, y + 4, g[i].name, nc, 1);   /* 1px-bold */
        ui_text(fb, W, H, rx + 7, y + 14, ok ? "READY" : "NO ROM FOUND", ok ? 0xFF60FF60u : 0xFFFF6060u, 1);
        if (on) ui_text(fb, W, H, rx + rw - 8, y + 14, ">", 0xFFFFD040u, 1);
    }
    for (int i = 0; i < LGAMES; i++) {
        int x = pxs + i * (PW + pgap), on = (i == sel), ok = g[i].found;
        uint32_t fr = on ? mix(0xFFFFD040, 0xFFFFFFFF, (frame >> 2) % 16 < 8 ? (frame >> 2) % 8 : 15 - (frame >> 2) % 16, 16) : 0xFF0A1535;
        rect(fb, W, H, x - 2, py - 2, PW + 4, PH + 4, fr);
        if (s_poster_ok[i]) {
            for (int yy = 0; yy < PH; yy++) for (int xx = 0; xx < PW; xx++) {
                uint32_t c = s_poster[i][yy * PW + xx];
                if (!on) c = mix(c, 0xFF0B1B4D, ok ? 2 : 3, 4);                 /* dim the unselected / missing */
                if (x + xx >= 0 && x + xx < W && py + yy < H) fb[(py + yy) * W + x + xx] = c; }
        } else { rect(fb, W, H, x, py, PW, PH, 0xFF16306Eu); ui_text(fb, W, H, x + 4, py + PH / 2 - 3, "NO ART", 0xFF8FB4F0u, 1); }
        if (!ok) { const char *m = "MISSING"; ui_text(fb, W, H, x + (PW - ui_text_w(m, 1)) / 2, py + PH - 12, m, 0xFFFF6060u, 1); }
    }
    if (sel >= 0 && sel < LGAMES) { const char *sub = "SUPER FORM + CHEATS"; ui_text(fb, W, H, pxs, py + PH + 8, g[sel].name, 0xFFFFFFFFu, 1); ui_text(fb, W, H, pxs, py + PH + 18, sub, 0xFF8FB4F0u, 1); }
    else { ui_text(fb, W, H, pxs, py + PH + 8, "CONTROLS", 0xFFFFFFFFu, 1); ui_text(fb, W, H, pxs, py + PH + 18, "KEYBOARD + CONTROLLER, ALL FIVE GAMES", 0xFF8FB4F0u, 1); }
    {   /* build 59: CONTROLS item under the game tabs */
        int y = ry + LGAMES * (rh + gap), on = sel == LGAMES, ch = 11;
        rect(fb, W, H, rx - 2, y - 2, rw + 4, ch + 4, on ? mix(0xFFFFD040, 0xFFFFFFFF, (frame >> 2) % 16 < 8 ? (frame >> 2) % 8 : 15 - (frame >> 2) % 16, 16) : 0xFF0A1535);
        rect(fb, W, H, rx, y, rw, ch, on ? 0xFF16306Eu : 0xFF0F2150u);
        ui_text(fb, W, H, rx + 7, y + 2, "CONTROLS  (C)", on ? 0xFFFFFFFFu : 0xFFD8E4FFu, 1);
        if (on) ui_text(fb, W, H, rx + rw - 8, y + 2, ">", 0xFFFFD040u, 1);
    }
    if (msg && *msg) ui_text(fb, W, H, pxs, py + PH + 32, msg, 0xFFFFE080u, 1);
    const char *h1 = "UP/DOWN SELECT  ENTER PLAY  C CONTROLS  F5 RESCAN  F11 FULL  ESC QUIT";
    const char *h2 = "DROP A .GBA ON THIS WINDOW TO ADD IT   F2 IN GAME: BACK HERE";
    ui_text(fb, W, H, (W - ui_text_w(h1, 1)) / 2, H - 22, h1, 0xFFBFD8FFu, 1);
    ui_text(fb, W, H, (W - ui_text_w(h2, 1)) / 2, H - 12, h2, 0xFF8FB4F0u, 1);
}
