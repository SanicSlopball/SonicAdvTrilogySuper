#include "launcher.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void fake(const char *path, const char *code, long size) {
    FILE *f = fopen(path, "wb"); unsigned char h[0xB0] = {0}; memcpy(h + 0xAC, code, 4); fwrite(h, 1, sizeof h, f);
    if (size > 0xB0) { fseek(f, size - 1, SEEK_SET); fputc(0, f); } fclose(f);
}
int main(int argc, char **argv) {
    char d[] = "/tmp/lnchXXXXXX"; assert(mkdtemp(d)); char p[1100];
    unsigned char h[0xB0] = {0};
    memcpy(h + 0xAC, "ASOP", 4); assert(launcher_identify(h, 8 << 20) == LG_SA1);
    memcpy(h + 0xAC, "A2NE", 4); assert(launcher_identify(h, 16 << 20) == LG_SA2);
    memcpy(h + 0xAC, "A2NE", 4); assert(launcher_identify(h, 17366340) == LG_SA2SP);      /* Sonic Advance 2 SP v1.02 */
    memcpy(h + 0xAC, "B3SP", 4); assert(launcher_identify(h, 16 << 20) == LG_SA3);
    memcpy(h + 0xAC, "B3SE", 4); assert(launcher_identify(h, 17284536) == LG_SP);
    memcpy(h + 0xAC, "AXVE", 4); assert(launcher_identify(h, 16 << 20) == 0);
    assert(launcher_identify(h, 10) == 0);
    snprintf(p, sizeof p, "%s/roms", d); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/roms/a.GBA", d); fake(p, "ASOP", 8 << 20);
    snprintf(p, sizeof p, "%s/roms/b.gba", d); fake(p, "A2NP", 16 << 20);
    snprintf(p, sizeof p, "%s/roms/junk.gba", d); fake(p, "ZZZZ", 1 << 20);
    snprintf(p, sizeof p, "%s/roms/notes.txt", d); fake(p, "B3SP", 16 << 20);          /* wrong extension: ignored */
    LGame g[LGAMES]; launcher_init(g);
    snprintf(p, sizeof p, "%s/roms", d); assert(launcher_scan(g, p) == 2);
    assert(g[0].found && g[1].found && !g[2].found && !g[3].found && !g[4].found);
    assert(launcher_next_ready(g, 0, 1) == 1 && launcher_next_ready(g, 1, 1) == 0 && launcher_next_ready(g, 0, -1) == 1);
    /* drag-and-drop add of SP, then persistence round trip */
    snprintf(p, sizeof p, "%s/sp.gba", d); fake(p, "B3SE", 17284536); assert(launcher_add_path(g, p) == LG_SP && g[4].found);
    snprintf(p, sizeof p, "%s/sp2.gba", d); fake(p, "A2NE", 17366340); assert(launcher_add_path(g, p) == LG_SA2SP && g[2].found);
    snprintf(p, sizeof p, "%s/cfg.txt", d); assert(launcher_cfg_save(g, 2, p));
    LGame g2[LGAMES]; launcher_init(g2); int last = 0; assert(launcher_cfg_load(g2, &last, p) && last == 2); launcher_verify(g2);
    for (int i = 0; i < LGAMES; i++) assert(!strcmp(g[i].path, g2[i].path) && g[i].found == g2[i].found);
    /* a build-58 launcher.cfg (4 slots, no cfg=2): rom3/rom4 were SA3 / SA3 SP and keep pointing there */
    { char c[1100]; snprintf(c, sizeof c, "%s/old.cfg", d); FILE *f = fopen(c, "w"); fprintf(f, "last=3\nrom1=%s/roms/a.GBA\nrom3=/x/sa3.gba\nrom4=/x/sp.gba\n", d); fclose(f);
      LGame g3[LGAMES]; launcher_init(g3); int l3 = 0; assert(launcher_cfg_load(g3, &l3, c) && l3 == 4);
      assert(g3[0].found && !g3[2].found && !strcmp(g3[3].path, "/x/sa3.gba") && !strcmp(g3[4].path, "/x/sp.gba")); }
    /* a remembered ROM that was deleted or replaced by a different game is dropped */
    snprintf(p, sizeof p, "%s/roms/b.gba", d); fake(p, "ASOP", 8 << 20); launcher_verify(g2); assert(!g2[1].found && g2[1].path[0] == 0);
    remove(p);
    /* a rescan does not replace a remembered path */
    char keep[LPATH]; snprintf(keep, sizeof keep, "%s", g2[0].path); snprintf(p, sizeof p, "%s/roms", d); launcher_scan(g2, p); assert(!strcmp(keep, g2[0].path));
    /* drawing: not blank, deterministic, selection highlight differs */
    enum { W = 426, H = 240 }; static uint32_t a[W * H], b[W * H], c[W * H];
    launcher_draw(a, W, H, g, 0, 5, ""); launcher_draw(b, W, H, g, 0, 5, ""); launcher_draw(c, W, H, g, 2, 5, "TEST");
    assert(!memcmp(a, b, sizeof a) && memcmp(a, c, sizeof a)); int distinct = 0; for (int i = 1; i < W * H; i++) if (a[i] != a[i - 1]) distinct++; assert(distinct > 2000);
    if (argc > 1) { FILE *f = fopen(argv[1], "wb"); fprintf(f, "P6\n%d %d\n255\n", W, H); for (int i = 0; i < W * H; i++) { fputc(a[i] >> 16, f); fputc(a[i] >> 8, f); fputc(a[i], f); } fclose(f); }
    char cmd[1200]; snprintf(cmd, sizeof cmd, "rm -rf %s", d); system(cmd);
    puts("launcher tests passed"); return 0;
}
