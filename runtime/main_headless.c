#include "gba.h"
#include <unistd.h>
int mgba_state_load(GBA *g, const char *path);
void ws_dump_sites(void);
int mgba_state_load(GBA *g, const char *path);
static void dump_ppm(GBA *g, const char *path) {
    FILE *f = fopen(path, "wb"); fprintf(f, "P6\n%d %d\n255\n", g->screen_w, g->screen_h);
    for (int i = 0; i < g->screen_w * g->screen_h; i++) { uint32_t c = g->fb[i]; fputc(c >> 16, f); fputc(c >> 8, f); fputc(c, f); }
    fclose(f);
}
/* usage: hl rom frames [dumpdir every] [cov out] [script] ; script: "frame:keymask" pairs comma separated */
int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s rom frames [dumpdir every] [covfile] [script]\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *rom = malloc(sz); if (fread(rom, 1, sz, f) != (size_t)sz) return 1; fclose(f);
    if (getenv("SA_STUB")) { unsigned a; const char *h = getenv("SA_STUB"); if (sscanf(h, "%x:", &a) == 1 && (h = strchr(h, ':'))) { a &= 0x1FFFFFF; for (h++; h[0] && h[1] && a < (unsigned)sz; h += 2, a++) { unsigned b; sscanf(h, "%2x", &b); rom[a] = (uint8_t)b; } } }   /* test aid: code stub written into the ROM copy (SA_ENDING) */
    static GBA g; gba_init(&g, rom, sz); { int ok = ws_select_rom(rom, sz); printf("Detected: %s (hooks %s)\n", ws_game_name, ok ? "found" : "NOT found"); } g.super_game = ws_game == 1 ? 1 : ws_game == 2 ? 2 : ws_game == 3 ? 3 : -1; if (g.super_game > 1 && !super_sonic_supported(&g)) g.super_game = -1; if (getenv("SA_NOSUPERPROF")) g.super_game = -1; printf("super profile: %d\n", g.super_game); bgprog_select_rom(&g);
    int sa_cheats = getenv("SA_CHEATS") ? atoi(getenv("SA_CHEATS")) : 0; /* bit0 rings, bit1 lives, bit2 emeralds, bit3 Super Sonic cheat */ if (getenv("SA_SAV")) flash_load(&g, getenv("SA_SAV")); 
    int frames = atoi(argv[2]);
    if (getenv("SA_WS")) { g.ws_extra = atoi(getenv("SA_WS")); g.screen_w = 240 + 2 * g.ws_extra; }
    if (getenv("SA_WSY")) { g.ws_extra_y = atoi(getenv("SA_WSY")); g.screen_h = 160 + 2 * g.ws_extra_y; }
    if (getenv("SA_SITES")) ws_dump_sites();
    if (getenv("SA_STATE")) printf("state load: %s\n", mgba_state_load(&g, getenv("SA_STATE")) ? "ok" : "FAILED");
    const char *dir = argc > 3 ? argv[3] : NULL; int every = argc > 4 ? atoi(argv[4]) : 60;
    const char *covf = argc > 5 ? argv[5] : NULL;
    const char *script = argc > 6 ? argv[6] : NULL;
    uint8_t *cov = NULL; if (covf && strcmp(covf, "-")) { cov = calloc(0x400000, 1); FILE *cf = fopen(covf, "rb"); if (cf) { if (fread(cov, 1, 0x400000, cf)) {} fclose(cf); } g.cov = cov; }
    static int sf[65536], sk[65536], ns = 0;
    if (script) { const char *p = script; while (*p) { int fr, k; int n; if (sscanf(p, "%d:%x%n", &fr, &k, &n) < 2) break; sf[ns] = fr; sk[ns++] = k; p += n; if (*p == ',') p++; } }
    FILE *wav = NULL; long wavn = 0; if (getenv("SA_WAV")) { wav = fopen(getenv("SA_WAV"), "wb"); uint8_t hdr[44] = {0}; fwrite(hdr, 1, 44, wav); }
    apu_set_rate(getenv("SA_EXACT") ? 512.0 : 512.0 * 60.0 / 59.7275);
    uint32_t keys = 0; int si = 0;
    FILE *iwf = getenv("SA_IWDUMP") ? fopen(getenv("SA_IWDUMP"), "wb") : NULL; int iw0 = getenv("SA_IWFROM") ? atoi(getenv("SA_IWFROM")) : 0, iw1 = getenv("SA_IWTO") ? atoi(getenv("SA_IWTO")) : 0;
    for (int i = 0; i < frames; i++) {
        while (si < ns && sf[si] <= i) keys = sk[si++];
        gba_set_keys(&g, keys);
        if (getenv("SA_POKE")) { /* "addr:val:width,addr:val:width"; applied for SA_POKEN frames starting at SA_POKEF (default: once, frame 1701) */
            int pf = getenv("SA_POKEF") ? atoi(getenv("SA_POKEF")) : 1701, pn = getenv("SA_POKEN") ? atoi(getenv("SA_POKEN")) : 1;
            if (i >= pf && i < pf + pn) { char b[512]; snprintf(b, sizeof b, "%s", getenv("SA_POKE")); for (char *t = strtok(b, ","); t; t = strtok(NULL, ",")) { unsigned a, v; int w; if (sscanf(t, "%x:%x:%d", &a, &v, &w) == 3) { uint8_t *m = (a >> 24) == 3 ? g.iwram + (a & 0x7FFF) : g.ewram + (a & 0x3FFFF); for (int k = 0; k < w; k++) m[k] = (uint8_t)(v >> (8 * k)); } } } }
        if (getenv("SA_POKE2")) { /* "addr:val:width,addr:val:width"; applied for SA_POKE2N frames starting at SA_POKE2F (default: once, frame 1701) */
            int pf = getenv("SA_POKE2F") ? atoi(getenv("SA_POKE2F")) : 1701, pn = getenv("SA_POKE2N") ? atoi(getenv("SA_POKE2N")) : 1;
            if (i >= pf && i < pf + pn) { char b[512]; snprintf(b, sizeof b, "%s", getenv("SA_POKE2")); for (char *t = strtok(b, ","); t; t = strtok(NULL, ",")) { unsigned a, v; int w; if (sscanf(t, "%x:%x:%d", &a, &v, &w) == 3) { uint8_t *m = (a >> 24) == 3 ? g.iwram + (a & 0x7FFF) : g.ewram + (a & 0x3FFFF); for (int k = 0; k < w; k++) m[k] = (uint8_t)(v >> (8 * k)); } } } }
        { static int fl = -2, ff; if (fl == -2) { fl = getenv("SA_FORCELEVEL") ? atoi(getenv("SA_FORCELEVEL")) : -1; ff = getenv("SA_FORCEFROM") ? atoi(getenv("SA_FORCEFROM")) : 0; } if (fl >= 0 && g.super_game == 1 && (int)g.frame_count >= ff) g.iwram[0x514c] = (uint8_t)fl; }
        if (getenv("SA_SA2BOSS") && ws_game == 2 && g.frame_count >= 1800 && g.frame_count < 2520) g.iwram[0x54cc] = 2;   /* test aid: SA2 Boss Time Attack (gGameMode) before the course select; course k = zone k+1 boss */   /* test aid: SA1 gCurrentLevel */ if (getenv("SA_LVLOG") && g.frame_count % 100 == 0) fprintf(stderr, "[lvl] f%d level %d\n", (int)g.frame_count, ws_game == 3 ? (int)(g.iwram[0x8AE] | g.iwram[0x8AF] << 8) : (int8_t)g.iwram[ws_game == 2 ? 0x55b4 : 0x514c]);   /* build 59: SA3/SP gStageData.currentLevel */
        if (getenv("SA_UNLOCKALL") && g.super_game == 1) { uint32_t pp; memcpy(&pp, g.iwram + 0x5160, 4); if (pp >= 0x02000000u && pp < 0x0203FB00u) { uint8_t *sv = g.ewram + (pp - 0x02000000u); for (int c = 0; c < 4; c++) { sv[8 + c * 2] = 13; sv[9 + c * 2] = 0; } } }   /* test aid: all SA1 Time Attack courses */
        if (getenv("SA_UNLOCKALL") && g.super_game == 2) for (unsigned sl = 0; sl < 2; sl++) { uint32_t pp; memcpy(&pp, g.iwram + 0x5B60 + sl * 4, 4); if (pp >= 0x02000000u && pp < 0x0203FC80u) { uint8_t *sv = g.ewram + (pp - 0x02000000u); sv[0x13] = 0x1F; } }
        if (getenv("SA_BOSSUNLOCK") && g.super_game == 2) for (unsigned sl = 0; sl < 2; sl++) { uint32_t pp; memcpy(&pp, g.iwram + 0x5B60 + sl * 4, 4); if (pp >= 0x02000000u && pp < 0x0203FC80u) { uint8_t *sv = g.ewram + (pp - 0x02000000u); sv[0x12] = 1; } }
        if (getenv("SA_MSCAN") && i % 60 == 0) { for (uint32_t a = 0; a < 0x8000 - 0x40; a += 4) { uint32_t hp = *(uint32_t *)(g.iwram + a), tc = g.iwram[a + 8]; if (hp >= 0x08000000u && hp < 0x0A000000u && tc >= 1 && tc <= 16 && (a & 3) == 0) { uint32_t st = *(uint32_t *)(g.iwram + a + 4); if ((st >> 16) == 0x6865 || (st & 0xFFFF0000u) == 0x68970000u || st == 0x68736D53u || (st >> 24) == 0x68 || st == 0 || st == 0x80000000u || (st & 0x8000FFFFu) == 0x80000000u) { fprintf(stderr, "f%d mp@%04X hdr=%08X st=%08X tc=%u u16@1C..22: %04X %04X %04X %04X super=%d\n", i, a, hp, st, tc, *(uint16_t *)(g.iwram + a + 0x1C), *(uint16_t *)(g.iwram + a + 0x1E), *(uint16_t *)(g.iwram + a + 0x20), *(uint16_t *)(g.iwram + a + 0x22), g.super_sonic_active); } } } }
        if (getenv("SA_PALDUMP") && i == atoi(getenv("SA_PALDUMP"))) { for (int b = 0; b < 16; b++) { fprintf(stderr, "PB%d:", b); for (int e = 0; e < 16; e++) { uint16_t c; memcpy(&c, g.pram + 0x200 + b * 32 + e * 2, 2); fprintf(stderr, " %d,%d,%d", c & 31, (c >> 5) & 31, (c >> 10) & 31); } fprintf(stderr, "\n"); } }
        if (getenv("SA_SARDUMP") && i == 5) { extern int super_sonic_debug_pack(GBA *, const char *); fprintf(stderr, "sar pack: %d\n", super_sonic_debug_pack(&g, getenv("SA_SARDUMP"))); }
        { static int ef = -2; static unsigned efn, elv; if (ef == -2) { ef = -1; if (getenv("SA_ENDING")) { elv = 0xFFFF; sscanf(getenv("SA_ENDING"), "%d:%x:%x", &ef, &efn, &elv); } }   /* test aid: "frame:fn[:level]" */
          if (ef >= 0 && i == ef) { extern uint32_t bgprog_test_hijack; bgprog_test_hijack = efn;
            if (elv != 0xFFFF) { if (ws_game == 3) { g.iwram[0x8AE] = elv & 0xFF; g.iwram[0x8AF] = elv >> 8; } else if (ws_game == 2) g.iwram[0x55B4] = elv; else g.iwram[0x514C] = elv; }
            fprintf(stderr, "[ending] f%d hijack -> %08X level %X\n", i, efn, elv); } }
        int super_on = g.super_game > 0 && ((sa_cheats & 8) || super_sonic_emeralds_complete(&g));
        if (g.super_game > 0) super_sonic_pre_frame(&g, super_on);
        gba_run_frame(&g);
        if (getenv("SA_FAKECREAM") && i >= 30 && g.super_game == 2) {
            for (int k = 0; k < 16; k++) { memcpy(g.pram + 0x200 + 6 * 32 + k * 2, g.rom + (0x0816ADC8u - 0x08000000u) + 7 * 32 + k * 2, 2); memcpy(g.pram + 0x200 + 7 * 32 + k * 2, g.rom + (0x0816ADC8u - 0x08000000u) + 14 * 32 + k * 2, 2); }
            uint16_t a0 = 0x4000 | 60, a1 = 100, a2 = 7 << 12; memcpy(g.oam + 100 * 8, &a0, 2); memcpy(g.oam + 100 * 8 + 2, &a1, 2); memcpy(g.oam + 100 * 8 + 4, &a2, 2);
            a1 = 130; a2 = 6 << 12; memcpy(g.oam + 101 * 8, &a0, 2); memcpy(g.oam + 101 * 8 + 2, &a1, 2); memcpy(g.oam + 101 * 8 + 4, &a2, 2);
            g.iwram[0x59E0 + 0x85] = 1;
        }
        if (g.super_game > 0) { cheats_apply(&g, sa_cheats & 1, (sa_cheats >> 1) & 1, (sa_cheats >> 2) & 1); super_sonic_frame(&g, super_on); }
        if (getenv("SA_EYECHECK") && g.super_sonic_active) {   /* test aid: every frame, every recoloured bank in use: any green-dominant colour still shown? */
            extern uint16_t super_sonic_palette_color(GBA *, uint32_t, uint16_t); static long fr, hits, xhits; int used[16] = {0};
            for (int n = 0; n < 128; n++) { uint16_t a0, a2; memcpy(&a0, g.oam + n * 8, 2); memcpy(&a2, g.oam + n * 8 + 4, 2); if ((a0 & 0x300) != 0x200) used[a2 >> 12] = 1; }
            fr++;
            for (int b = 0; b < 16; b++) if (used[b] && (g.super_sonic_bank_mask >> b & 1)) for (int k = 1; k < 16; k++) {
                uint16_t c; memcpy(&c, g.pram + 0x200 + b * 32 + k * 2, 2); uint16_t o = super_sonic_palette_color(&g, 256 + b * 16 + k, c);
                int r = o & 31, gg = (o >> 5) & 31, bl = (o >> 10) & 31;
                uint16_t m = 0; if (g.super_sonic_palette_bank >= 0) memcpy(&m, g.pram + 0x200 + g.super_sonic_palette_bank * 32 + k * 2, 2);
                int eyeslot = b == g.super_sonic_palette_bank || ((m & 31) <= 3 && ((m >> 10) & 31) <= 3 && ((m >> 5) & 31) >= 12);   /* the slot Sonic's eye uses */
                if (getenv("SA_EYEANY")) eyeslot = 1;   /* any green in a recoloured bank in use */
                if (getenv("SA_EYESKIP") && b == atoi(getenv("SA_EYESKIP"))) eyeslot = 0;
                if (eyeslot && gg >= 8 && gg > r + 5 && gg > bl + 3) { if (g.super_sonic_transforming) xhits++; else hits++;
                    if (hits + xhits < 30) fprintf(stderr, "GREEN f%d bank %d%s entry %d: %d,%d,%d shown%s\n", i, b, b == g.super_sonic_palette_bank ? " (main)" : "", k, r, gg, bl, g.super_sonic_transforming ? " (transforming)" : ""); } }
            if (i % 600 == 0) fprintf(stderr, "EYECHECK f%d super frames %ld green eye frames: %ld normal, %ld transforming\n", i, fr, hits, xhits); }
        if (getenv("SA_EYEDUMP") && i % 60 == 0 && g.super_sonic_active) {   /* test aid: Super Sonic's colour bank, original -> shown */
            extern uint16_t super_sonic_palette_color(GBA *, uint32_t, uint16_t); int b = g.super_sonic_palette_bank;
            fprintf(stderr, "EYE f%d char=%d bank=%d mask=%04X:", i, g.super_sonic_character, b, g.super_sonic_bank_mask);
            for (int k = 1; k < 16; k++) { uint16_t c; memcpy(&c, g.pram + 0x200 + b * 32 + k * 2, 2); uint16_t o = super_sonic_palette_color(&g, 256 + b * 16 + k, c);
                fprintf(stderr, " %d,%d,%d>%d,%d,%d", c & 31, (c >> 5) & 31, (c >> 10) & 31, o & 31, (o >> 5) & 31, (o >> 10) & 31); }
            fprintf(stderr, "\n"); }
        if (getenv("SA_FAKECREAM") && i == 139) { extern uint16_t super_sonic_palette_color(GBA *, uint32_t, uint16_t); fprintf(stderr, "FC active=%d char=%d bank=%d mask=%04X\n", g.super_sonic_active, g.super_sonic_character, g.super_sonic_palette_bank, g.super_sonic_bank_mask);
            for (int b = 6; b < 8; b++) { for (int k = 1; k < 16; k++) { uint16_t c; memcpy(&c, g.pram + 0x200 + b * 32 + k * 2, 2); uint16_t o = super_sonic_palette_color(&g, 256 + b * 16 + k, c); fprintf(stderr, " %c%04X>%04X", c == o ? '=' : '*', c, o); } fprintf(stderr, "\n"); } }
        if (getenv("SA_LEVELLOG") && i == 5) fprintf(stderr, "LEVEL sa1=%d sa2=%d sa3 zone=%d act=%d cur=%d\n", (int)(int8_t)g.iwram[0x514C], (int)(int8_t)g.iwram[0x55B4], g.iwram[0x8A9], g.iwram[0x8AA], g.iwram[0x8AE] | (g.iwram[0x8AF] << 8));
        if (getenv("SA_OAMDUMP") && i == atoi(getenv("SA_OAMDUMP"))) { for (int e = 0; e < 128; e++) { uint16_t a0, a1, a2; memcpy(&a0, g.oam + e * 8, 2); memcpy(&a1, g.oam + e * 8 + 2, 2); memcpy(&a2, g.oam + e * 8 + 4, 2); if ((a0 & 0x300) != 0x200) fprintf(stderr, "OAM%d %04X %04X %04X\n", e, a0, a1, a2); } }
        if (getenv("SA_OAMDUMP") && i == atoi(getenv("SA_OAMDUMP"))) { FILE *vf = fopen("/tmp/w/vram.bin", "wb"); if (vf) { fwrite(g.vram, 1, 0x18000, vf); fclose(vf); } }
        if (getenv("SA_GSLOG") && i % 20 == 0) { uint32_t pb = g.super_game == 2 ? 0x59E0 : g.super_game == 3 ? 0x15C0 : 0x5A20; unsigned og = g.super_game == 2 ? 0x14 : g.super_game == 3 ? 0x1C : 0xC; fprintf(stderr, "f%d gs=%d x=%d super=%d tr=%d\n", i, (int)*(int16_t *)(g.iwram + pb + og), (int)*(int32_t *)(g.iwram + pb + (g.super_game == 2 ? 8 : g.super_game == 3 ? 0x10 : 0)) >> 8, g.super_sonic_active, g.super_sonic_transforming); }
        if (getenv("SA_WATCH")) { static unsigned wa = 0; static int ww = 2; static int64_t last = -1; if (!wa) { char *e; wa = strtoul(getenv("SA_WATCH"), &e, 16); if (*e == ':') ww = atoi(e + 1); } uint32_t v = 0; uint8_t *m = (wa >> 24) == 3 ? g.iwram + (wa & 0x7FFF) : g.ewram + (wa & 0x3FFFF); memcpy(&v, m, ww); if ((int64_t)v != last) { fprintf(stderr, "f%d watch %08X = %X (lvl sa2=%d sa3=%d ws_act=%d)\n", i, wa, v, (int)(int8_t)g.iwram[0x55B4], g.iwram[0x8AE] | (g.iwram[0x8AF] << 8), g.ws_act); last = v; } }
        if (getenv("SA_IODUMP") && i == atoi(getenv("SA_IODUMP"))) { uint16_t *io = (uint16_t *)g.io; fprintf(stderr, "IO f%d DISPCNT=%04X WIN0H=%04X WIN1H=%04X WIN0V=%04X WIN1V=%04X WININ=%04X WINOUT=%04X BLDCNT=%04X BLDA=%04X BLDY=%04X\n", i, io[0], io[0x40/2], io[0x42/2], io[0x44/2], io[0x46/2], io[0x48/2], io[0x4A/2], io[0x50/2], io[0x52/2], io[0x54/2]); }
        if (getenv("SA_KILLBOSS")) { unsigned pa, off, kf; if (sscanf(getenv("SA_KILLBOSS"), "%x:%x:%u", &pa, &off, &kf) == 3 && (unsigned)i == kf) { uint32_t tp; memcpy(&tp, g.iwram + (pa & 0x7FFF), 4); if (tp >= 0x3000000 && tp < 0x3007F00) { uint16_t dt; memcpy(&dt, g.iwram + (tp & 0x7FFF) + 6, 2); g.iwram[(dt + off) & 0x7FFF] = 0; fprintf(stderr, "killboss f%d task=%08X data=%04X\n", i, tp, dt); } else fprintf(stderr, "killboss f%d: no task (%08X)\n", i, tp); } }
        if (getenv("SA_WSACT")) { static int pa = -1; if (g.ws_act != pa) { fprintf(stderr, "f%d ws_act %d->%d dispcnt=%04X x0=%d y0=%d\n", i, pa, g.ws_act, *(uint16_t *)g.io, g.ws_x0, g.ws_y0); pa = g.ws_act; } }
        if (getenv("SA_MUSDBG") && i % 30 == 0) { uint32_t mp = strtoul(getenv("SA_MPLAY"), 0, 16), st = strtoul(getenv("SA_STABLE"), 0, 16); uint32_t info = rd32(&g, mp), hdr = rd32(&g, info + (getenv("SA_HOFF") ? atoi(getenv("SA_HOFF")) : 0)); int id = -1; for (int k = 0; k < 700; k++) if (rd32(&g, st + k * 8) == hdr) { id = k; break; } fprintf(stderr, "f%d song=%d super=%d\n", i, hdr ? id : -2, g.super_sonic_active); }
        if (getenv("SA_SUPERLOG") && g.super_game > 0 && i % 30 == 0) fprintf(stderr, "f%d super=%d transforming=%d rings=%u\n", i, g.super_sonic_active, g.super_sonic_transforming, *(uint16_t *)(g.iwram + (g.super_game == 2 ? 0x53F0 : g.super_game == 3 ? 0x094C : 0x4FEC)));
        if (iwf && i >= iw0 && i < iw1) fwrite(g.iwram, 1, 0x8000, iwf);
        if (getenv("SA_EWDUMP") && i == atoi(getenv("SA_EWAT"))) { FILE *ef = fopen(getenv("SA_EWDUMP"), "wb"); fwrite(g.ewram, 1, 0x40000, ef); fclose(ef); }
        if (getenv("SA_MAPROW") && i >= 2400 && i < 2430 && i % 3 == 0) { uint16_t cnt; memcpy(&cnt, g.io + 8 + 3 * 2, 2); uint32_t sb = ((cnt >> 8) & 31) * 0x800; uint16_t hx; memcpy(&hx, g.io + 0x10 + 3 * 4, 2); fprintf(stderr, "f%d hofs=%d row12:", i, hx); for (int c = 0; c < 32; c++) { uint16_t e = g.vram[sb + (12 * 32 + c) * 2] | (g.vram[sb + (12 * 32 + c) * 2 + 1] << 8); fprintf(stderr, " %03X", e & 0x3FF); } fprintf(stderr, "\n"); }
        if (wav && getenv("SA_RESAMP")) { static double carry; carry += 32768.0 / 60.0; int want = (int)carry; carry -= want; static int16_t rb[2048]; apu_read_resampled(&g, rb, want); fwrite(rb, 4, want, wav); wavn += want; }
        else if (wav) { int16_t b[2048]; int n; while ((n = apu_read_samples(&g, b, 1024)) > 0) { fwrite(b, 4, n, wav); wavn += n; } }
        if (dir && every && (i % every == 0 || i == frames - 1) && (!getenv("SA_DUMPFROM") || i >= atoi(getenv("SA_DUMPFROM")))) { char p[512]; snprintf(p, sizeof p, "%s/f%05d.ppm", dir, i); dump_ppm(&g, p); }
        if (getenv("SA_REGDUMP") && i >= atoi(getenv("SA_REGDUMP")) && i < atoi(getenv("SA_REGDUMP")) + 4) { fprintf(stderr, "REGS f%d:", i); for (int k = 0; k < 16; k++) fprintf(stderr, " r%d=%08X", k, g.r[k]); fprintf(stderr, "\n  stack:"); for (int k = 0; k < 24; k++) fprintf(stderr, " %08X", rd32(&g, g.r[13] + k * 4)); fprintf(stderr, "\n"); }
        if (i % 120 == 0 || i == frames - 1)
            printf("frame %d pc=%08X T=%u dispcnt=%04X ie=%04X ime=%u insns=%llu\n", i, g.r[15], g.T, *(uint16_t *)(g.io), *(uint16_t *)(g.io + 0x200), g.io[0x208], (unsigned long long)g.insn_count);
    }
    if (getenv("SA_PLAYERDUMP")) { unsigned base = strtoul(getenv("SA_PLAYERDUMP"), 0, 16); unsigned len = getenv("SA_PLAYERLEN") ? strtoul(getenv("SA_PLAYERLEN"), 0, 16) : 0x150;
        for (unsigned o = 0; o + 4 <= len; o += 4) { uint32_t v = rd32(&g, base + o); if ((v >> 24) == 2 || (v >> 24) == 3) { uint8_t *m = (v >> 24) == 3 ? g.iwram + (v & 0x7FFF) : g.ewram + (v & 0x3FFFF);
            printf("+%02X -> %08X :", o, v); for (int k = 0; k < 0x50; k++) printf(" %02X", m[k]); printf("\n"); } } }
    if (cov) { FILE *cf = fopen(covf, "wb"); fwrite(cov, 1, 0x400000, cf); fclose(cf); }
    if (wav) { uint8_t h[44]; uint32_t dl = wavn * 4, rate = 32768; memcpy(h, "RIFF", 4); uint32_t v = 36 + dl; memcpy(h + 4, &v, 4); memcpy(h + 8, "WAVEfmt ", 8); v = 16; memcpy(h + 16, &v, 4);
        uint16_t t = 1, ch = 2, ba = 4, bps = 16; memcpy(h + 20, &t, 2); memcpy(h + 22, &ch, 2); memcpy(h + 24, &rate, 4); v = rate * 4; memcpy(h + 28, &v, 4); memcpy(h + 32, &ba, 2); memcpy(h + 34, &bps, 2); memcpy(h + 36, "data", 4); memcpy(h + 40, &dl, 4);
        fseek(wav, 0, SEEK_SET); fwrite(h, 1, 44, wav); fclose(wav); printf("wav samples: %ld\n", wavn); }
    if (getenv("SA_BGDUMP")) { extern void ppu_dump_bg(GBA *, int, const char *); for (int b = 0; b < 4; b++) { char pth[256]; snprintf(pth, sizeof pth, "%s_bg%d.ppm", getenv("SA_BGDUMP"), b); ppu_dump_bg(&g, b, pth); } }
    if (getenv("SA_BGDBG")) for (int b = 0; b < 4; b++) { uint16_t c, hx, vy; memcpy(&c, g.io + 8 + b * 2, 2); memcpy(&hx, g.io + 0x10 + b * 4, 2); memcpy(&vy, g.io + 0x12 + b * 4, 2); fprintf(stderr, "BG%d cnt=%04X size=%d hofs=%d vofs=%d\n", b, c, c >> 14, hx, vy); }
    if (getenv("SA_APUDBG")) { extern void apu_debug(GBA *); apu_debug(&g); }
    flash_save(&g, getenv("SA_SAVEOUT") ? getenv("SA_SAVEOUT") : "/tmp/test.sav");
    if (getenv("SA_VRAMDUMP")) { FILE *vf = fopen(getenv("SA_VRAMDUMP"), "wb"); fwrite(g.vram, 1, 0x18000, vf); fwrite(g.vram_ext, 1, 0x10000, vf); fclose(vf); }
    return 0;
}
