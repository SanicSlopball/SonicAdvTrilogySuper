/* Build 59: custom controls (runtime/controls.c) */
#include "controls.h"
#include "launcher.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char held_kb[512], held_pad[44];
static int kd(void *ud, int sc) { (void)ud; return sc >= 0 && sc < 512 && held_kb[sc]; }
static int pd(void *ud, int c) { (void)ud; return c >= 0 && c < 44 && held_pad[c]; }
static uint32_t keys(const Controls *c) { return controls_keys(c, kd, pd, NULL); }

/* the fixed mapping of builds <= 58 (main_sdl.c), for every single input */
static uint32_t old_kb(int sc) {
    switch (sc) { case 27: case 44: return 1; case 29: return 2; case 229: case 42: return 4; case 40: return 8; case 79: return 16; case 80: return 32;
                  case 82: return 64; case 81: return 128; case 22: return 256; case 4: return 512; } return 0;
}
static uint32_t old_pad(int c) {
    switch (c) { case 0: return 1; case 1: case 2: return 2; case 4: return 4; case 6: return 8; case 14: return 16; case 13: return 32; case 11: return 64;
                 case 12: return 128; case 10: return 256; case 9: return 512;
                 case 32: return 16; case 33: return 32; case 34: return 128; case 35: return 64; } return 0;
}
static const char *kname(int sc) { static char b[16]; snprintf(b, sizeof b, "KEY%d", sc); return b; }

int main(int argc, char **argv) {
    Controls c; controls_defaults(&c);
    for (int sc = 0; sc < 512; sc++) { memset(held_kb, 0, sizeof held_kb); held_kb[sc] = 1; assert(keys(&c) == old_kb(sc)); }
    memset(held_kb, 0, sizeof held_kb);
    for (int p = 0; p < 44; p++) { memset(held_pad, 0, sizeof held_pad); held_pad[p] = 1; assert(keys(&c) == old_pad(p)); }
    memset(held_pad, 0, sizeof held_pad);

    /* rebinding moves an input: Z (B) bound to A slot 0 leaves B without Z */
    assert(controls_bind(&c, 0, 0, 0, 29)); held_kb[29] = 1; assert(keys(&c) == 1); held_kb[29] = 0;
    held_kb[27] = 1; assert(keys(&c) == 0); held_kb[27] = 0;                  /* X no longer bound */
    /* reserved keys and the Guide button are refused */
    assert(!controls_bind(&c, 0, 1, 0, 41) && !controls_bind(&c, 0, 1, 0, 58) && !controls_bind(&c, 0, 1, 0, 68));
    assert(!controls_bind(&c, 1, 1, 0, 5) && !controls_bind(&c, 1, 1, 0, 99));
    /* trigger and right stick */
    assert(controls_bind(&c, 1, 8, 1, PAD_AXIS(5, 0))); held_pad[PAD_AXIS(5, 0)] = 1; assert(keys(&c) == 256); held_pad[PAD_AXIS(5, 0)] = 0;
    assert(controls_bind(&c, 1, 4, 1, PAD_AXIS(2, 0))); held_pad[32] = 1; assert(keys(&c) == 0); held_pad[32] = 0;   /* right stick replaced the left stick in RIGHT slot 2 */
    held_pad[36] = 1; assert(keys(&c) == 16); held_pad[36] = 0;
    controls_clear(&c, 0, 2, 1); held_kb[42] = 1; assert(keys(&c) == 0); held_kb[42] = 0;

    /* save / load round trip, missing file = defaults, junk lines ignored, reserved keys in a file dropped */
    char d[] = "/tmp/ctlXXXXXX"; assert(mkdtemp(d)); char p[256]; snprintf(p, sizeof p, "%s/controls.cfg", d);
    assert(controls_save(&c, p)); Controls c2; assert(controls_load(&c2, p)); assert(!memcmp(&c, &c2, sizeof c));
    Controls c3, def; controls_defaults(&def); snprintf(p, sizeof p, "%s/none.cfg", d); assert(!controls_load(&c3, p) && !memcmp(&c3, &def, sizeof def));
    snprintf(p, sizeof p, "%s/bad.cfg", d); FILE *f = fopen(p, "w"); fprintf(f, "garbage\nkb_A=41,999\nkb_NOPE=4\npad_START=7,33\n"); fclose(f);
    assert(controls_load(&c3, p)); assert(c3.kb[0][0] == -1 && c3.kb[0][1] == -1 && c3.pad[3][0] == 7 && c3.pad[3][1] == 33 && c3.kb[1][0] == 29);
    assert(!strcmp(controls_key_label(4), "A") && !strcmp(controls_key_label(29), "Z") && !strcmp(controls_key_label(30), "1") && !strcmp(controls_key_label(39), "0"));
    assert(!strcmp(controls_key_label(40), "ENTER") && !strcmp(controls_key_label(229), "R SHIFT") && !strcmp(controls_key_label(79), "\x03") && !controls_key_label(300));
    assert(!strcmp(controls_pad_name(PAD_AXIS(1, 1)), "LSTICK UP") && !strcmp(controls_pad_name(10), "RB") && !strcmp(controls_pad_name(-1), "-"));

    /* drawing: deterministic, not blank, the waiting state and the selection change the picture */
    enum { W = 426, H = 240 }; static uint32_t a[W * H], b[W * H], e[W * H];
    ControlsUI ui; memset(&ui, 0, sizeof ui); controls_draw(a, W, H, &def, &ui, 5, kname); controls_draw(b, W, H, &def, &ui, 5, kname);
    assert(!memcmp(a, b, sizeof a)); ui.waiting = 1; ui.col = 2; controls_draw(e, W, H, &def, &ui, 5, kname); assert(memcmp(a, e, sizeof a));
    int distinct = 0; for (int i = 1; i < W * H; i++) if (a[i] != a[i - 1]) distinct++; assert(distinct > 2000);
    if (argc > 1) { ui.waiting = 0; ui.row = 1; ui.col = 2; controls_draw(a, W, H, &def, &ui, 5, kname);
        FILE *o = fopen(argv[1], "wb"); fprintf(o, "P6\n%d %d\n255\n", W, H); for (int i = 0; i < W * H; i++) { fputc(a[i] >> 16, o); fputc(a[i] >> 8, o); fputc(a[i], o); } fclose(o); }
    char cmd[300]; snprintf(cmd, sizeof cmd, "rm -rf %s", d); if (system(cmd)) {}
    puts("controls tests passed: defaults == build-58 mapping for every key and pad input; bind/clear/reserved; cfg round trip"); return 0;
}
