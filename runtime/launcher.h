/* Game launcher model: ROM identification, folder scan, remembered paths, and the picker screen drawn into a
 * framebuffer. No SDL in here, so it can be unit-tested; main_sdl.c supplies the window and input. */
#ifndef LAUNCHER_H
#define LAUNCHER_H
#include <stdint.h>

#define LGAMES 5
#define LPATH 1024
/* build 59: ids follow the menu order; Sonic Advance 2 SP sits between 2 and 3. launcher.cfg files from build 58 and older (4 games,
 * no "cfg=2" line) are read with their old rom3/rom4 slots mapped to SA3/SA3 SP. */
enum { LG_NONE = 0, LG_SA1 = 1, LG_SA2 = 2, LG_SA2SP = 3, LG_SA3 = 4, LG_SP = 5 };
typedef struct { const char *name, *sub; char path[LPATH]; int found; } LGame;   /* index = id - 1 */

void launcher_init(LGame g[LGAMES]);
int  launcher_identify(const unsigned char *hdr, long size);      /* header game code + size -> LG_* (0 = not ours) */
int  launcher_probe_file(const char *path);                       /* reads the header; LG_* or 0 */
int  launcher_add_path(LGame g[LGAMES], const char *path);        /* identify + remember; returns LG_* or 0 */
int  launcher_scan(LGame g[LGAMES], const char *dir);             /* adds every recognised .gba in dir; returns count */
void launcher_verify(LGame g[LGAMES]);                            /* drop remembered paths that no longer identify */
int  launcher_cfg_load(LGame g[LGAMES], int *last, const char *cfg);
int  launcher_cfg_save(const LGame g[LGAMES], int last, const char *cfg);
int  launcher_next_ready(const LGame g[LGAMES], int from, int dir);   /* next index with a ROM, or -1 */
void ui_text(uint32_t *fb, int W, int H, int x, int y, const char *t, uint32_t col, int scale);
int  ui_text_w(const char *t, int scale);
int  launcher_load_posters(const char *dir);                     /* dir/poster1..5.bmp (24-bit); returns how many loaded */
void launcher_draw(uint32_t *fb, int W, int H, const LGame g[LGAMES], int sel, unsigned frame, const char *msg);
#endif
