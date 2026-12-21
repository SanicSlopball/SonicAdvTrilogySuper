/* SDL2 frontend: window, input, audio, 60 FPS pacing, save files. */
#include "gba.h"
#include <SDL.h>
#include "launcher.h"
#include "controls.h"
#ifdef _WIN32
#include <process.h>
#define SA_EXECV(p, a) _execvp(p, (const char *const *)(a))
#else
#include <unistd.h>
#define SA_EXECV(p, a) execvp(p, a)
#endif
void cheats_apply(GBA *g, int rings, int lives, int emeralds);

/* ---- F1 menu (drawn into the frame buffer; the 5x7 font lives in launcher.c) ---- */
static void draw_text(uint32_t *fb, int W, int x, int y, const char *t, uint32_t col) { ui_text(fb, W, 160, x, y, t, col, 1); }
static void draw_menu(uint32_t *fb, int W, int sel, int vsync, int rings, int lives, int emer, int super) {
    int bw = 174, bh = 74, x0 = (W - bw) / 2, y0 = (160 - bh) / 2;
    for (int y = y0; y < y0 + bh; y++) for (int x = x0; x < x0 + bw; x++) {
        uint32_t c = fb[y * W + x]; uint32_t r = ((c >> 16) & 255) / 4, g = ((c >> 8) & 255) / 4, b = (c & 255) / 4 + 24;
        fb[y * W + x] = 0xFF000000u | (r << 16) | (g << 8) | b; }
    draw_text(fb, W, x0 + 6, y0 + 4, "F1 MENU", 0xFFFFD040u);
    const char *names[5] = {"VSYNC", "UNLIMITED RINGS", "UNLIMITED LIVES", "ALL CHAOS EMERALDS", "SUPER FORMS"};
    int on[5] = {vsync, rings, lives, emer, super};
    for (int i = 0; i < 5; i++) {
        char line[64]; snprintf(line, sizeof line, "%s %s", i == sel ? ">" : " ", names[i]);
        draw_text(fb, W, x0 + 6, y0 + 15 + i * 10, line, i == sel ? 0xFFFFFFFFu : 0xFFB0B0B0u);
        if (i >= 1 && on[i] < 0) {
            draw_text(fb, W, x0 + bw - 30, y0 + 15 + i * 10, "N/A", 0xFF909090u);
        } else {
            draw_text(fb, W, x0 + bw - 24, y0 + 15 + i * 10, on[i] ? "ON" : "OFF", on[i] ? 0xFF60FF60u : 0xFFFF6060u);
        }
    }
    draw_text(fb, W, x0 + 6, y0 + bh - 9, "B IN AIR: SUPER (50 RINGS)", 0xFF909090u);
}

static void usage(const char *p) {
    fprintf(stderr,
        "usage: %s [options] [game.gba]   (no ROM, or --launcher: pick a game from the launcher)\n"
        "  --launcher         always show the game launcher first\n"
        "  --view zoom|wide|native            zoom (default): 426x240 taller+wider view in levels; wide: 16:9 at native height; native: 240x160\n"
        "  --aspect 16:9|16:10|21:9|4:3|3:2   widen only (implies --view wide)\n"
        "  --scale N          initial window scale (default 4)\n"
        "  --fullscreen       start fullscreen\n"
        "  --fps N            frame rate lock (default 60)\n"
        "  --no-vsync         disable renderer vsync\n"
        "  --linear           bilinear scaling (default nearest)\n"
        "  --save FILE        save file (default <rom>.sav)\n"
        "  --trace-super-audio  log instruction sites reading Super player itemEffect\n"
        "  --perf             print frame-time / audio-buffer statistics every 2 seconds (to the console)\n"
        "default keys: arrows, X=A, Z=B, A=L, S=R, Enter=Start, RShift/Backspace=Select (rebind: launcher CONTROLS, saved in controls.cfg);\n"
        "F1=menu, F11=fullscreen, F2=back to launcher, Esc=quit\n", p);
}

static SDL_AudioDeviceID adev;
static GBA *G;
static void audio_cb(void *ud, Uint8 *stream, int len) {
    (void)ud;
    int frames = len / 4;
    apu_read_resampled(G, (int16_t *)stream, frames);
}

static uint8_t *load_file(const char *path, long *sz) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); *sz = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*sz); if (fread(b, 1, *sz, f) != (size_t)*sz) { fclose(f); free(b); return NULL; } fclose(f); return b;
}

/* ---- launcher: pick one of the four games; remembers ROM paths in launcher.cfg beside the program ---- */
static void launcher_cfg_file(char *out) { char *b = SDL_GetBasePath(); snprintf(out, LPATH, "%slauncher.cfg", b ? b : "./"); if (b) SDL_free(b); }
static void launcher_scan_all(LGame g[LGAMES]) {
    char *b = SDL_GetBasePath(), d[LPATH]; const char *dirs[2] = { b ? b : "./", "./" };
    for (int k = 0; k < 2; k++) { launcher_scan(g, dirs[k]); snprintf(d, sizeof d, "%sroms", dirs[k]); launcher_scan(g, d); }
    if (b) SDL_free(b);
}

/* ---- build 59: custom controls (runtime/controls.c), saved in controls.cfg beside the program, used by all five games ---- */
static Controls g_ctl;
static void controls_cfg_file(char *out) { char *b = SDL_GetBasePath(); snprintf(out, LPATH, "%scontrols.cfg", b ? b : "./"); if (b) SDL_free(b); }
static int sdl_key_down(void *ud, int sc) { (void)ud; int n = 0; const Uint8 *k = SDL_GetKeyboardState(&n); return sc >= 0 && sc < n && k[sc]; }
static int sdl_pad_down(void *ud, int code) {
    SDL_GameController *pad = (SDL_GameController *)ud; if (!pad) return 0;
    if (!PAD_IS_AXIS(code)) return SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)code) != 0;
    int ax = (code - 32) >> 1, neg = (code - 32) & 1, v = SDL_GameControllerGetAxis(pad, (SDL_GameControllerAxis)ax);
    return neg ? v < -PAD_AXIS_THRESHOLD : v > PAD_AXIS_THRESHOLD;
}
static const char *sdl_key_name(int sc) { const char *n = SDL_GetScancodeName((SDL_Scancode)sc); return n && *n ? n : "?"; }
/* the CONTROLS screen; returns when the player backs out (bindings saved) */
static void controls_screen(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex, uint32_t *fb, int LW, int LH, SDL_GameController **pad, int *fullscreen, int *quit) {
    char path[LPATH]; controls_cfg_file(path);
    ControlsUI ui; memset(&ui, 0, sizeof ui); Uint32 wait_t = 0; unsigned frame = 0; int done = 0, changed = 0;
    while (!done && !*quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) { *quit = 1; break; }
            if (e.type == SDL_CONTROLLERDEVICEADDED && !*pad) { *pad = SDL_GameControllerOpen(e.cdevice.which); continue; }
            if (ui.waiting) {
                int b = ui.row, slot = ui.col & 1, padcol = ui.col >= 2;
                if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                    int sc = e.key.keysym.scancode;
                    if (sc == SDL_SCANCODE_ESCAPE) { ui.waiting = 0; snprintf(ui.note, sizeof ui.note, "CANCELLED"); }
                    else if (!padcol) { if (controls_bind(&g_ctl, 0, b, slot, sc)) { ui.waiting = 0; changed = 1; ui.note[0] = 0; } else snprintf(ui.note, sizeof ui.note, "THAT KEY IS RESERVED"); }
                } else if (padcol && e.type == SDL_CONTROLLERBUTTONDOWN) {
                    if (controls_bind(&g_ctl, 1, b, slot, e.cbutton.button)) { ui.waiting = 0; changed = 1; ui.note[0] = 0; } else snprintf(ui.note, sizeof ui.note, "THAT BUTTON IS RESERVED");
                } else if (padcol && e.type == SDL_CONTROLLERAXISMOTION && (e.caxis.value > 20000 || (e.caxis.value < -20000 && e.caxis.axis < SDL_CONTROLLER_AXIS_TRIGGERLEFT))) {
                    if (controls_bind(&g_ctl, 1, b, slot, PAD_AXIS(e.caxis.axis, e.caxis.value < 0))) { ui.waiting = 0; changed = 1; ui.note[0] = 0; }
                }
                continue;
            }
            int mv = 0, mh = 0, act = 0, clr = 0, back = 0;
            if (e.type == SDL_KEYDOWN) {
                SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_UP) mv = -1; else if (k == SDLK_DOWN) mv = 1; else if (k == SDLK_LEFT) mh = -1; else if (k == SDLK_RIGHT) mh = 1;
                else if (!e.key.repeat && (k == SDLK_RETURN || k == SDLK_KP_ENTER)) act = 1;
                else if (!e.key.repeat && k == SDLK_DELETE) clr = 1;
                else if (!e.key.repeat && k == SDLK_ESCAPE) back = 1;
                else if (!e.key.repeat && k == SDLK_F11) { *fullscreen = !*fullscreen; SDL_SetWindowFullscreen(win, *fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); }
            } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
                int bt = e.cbutton.button;
                if (bt == SDL_CONTROLLER_BUTTON_DPAD_UP) mv = -1; else if (bt == SDL_CONTROLLER_BUTTON_DPAD_DOWN) mv = 1;
                else if (bt == SDL_CONTROLLER_BUTTON_DPAD_LEFT) mh = -1; else if (bt == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) mh = 1;
                else if (bt == SDL_CONTROLLER_BUTTON_A) act = 1; else if (bt == SDL_CONTROLLER_BUTTON_X) clr = 1; else if (bt == SDL_CONTROLLER_BUTTON_B) back = 1;
            }
            if (mv) { ui.row = (ui.row + mv + CR_ROWS) % CR_ROWS; ui.note[0] = 0; }
            if (mh) { ui.col = (ui.col + mh + 4) % 4; ui.note[0] = 0; }
            if (clr && ui.row < CB_N) { controls_clear(&g_ctl, ui.col >= 2, ui.row, ui.col & 1); changed = 1; }
            if (act) {
                if (ui.row < CB_N) { ui.waiting = 1; wait_t = SDL_GetTicks(); ui.note[0] = 0; }
                else if (ui.row == CR_DEFAULTS) { controls_defaults(&g_ctl); changed = 1; snprintf(ui.note, sizeof ui.note, "DEFAULTS RESTORED"); }
                else back = 1;
            }
            if (back) done = 1;
        }
        if (ui.waiting && SDL_GetTicks() - wait_t > 8000) { ui.waiting = 0; snprintf(ui.note, sizeof ui.note, "NO INPUT - CANCELLED"); }
        controls_draw(fb, LW, LH, &g_ctl, &ui, frame++, sdl_key_name);
        SDL_UpdateTexture(tex, NULL, fb, LW * 4); SDL_RenderClear(ren); SDL_RenderCopy(ren, tex, NULL, NULL); SDL_RenderPresent(ren);
        SDL_Delay(8);
    }
    if (changed) controls_save(&g_ctl, path);
}
/* returns the chosen ROM path (inside g) or NULL when the user quits */
static const char *launcher_screen(LGame g[LGAMES], int *fullscreen, int scale) {
    char cfg[LPATH]; launcher_cfg_file(cfg); int last = 0;
    launcher_init(g);
    { char *bp = SDL_GetBasePath(); const char *pd[3] = { bp ? bp : "./", "./", "../" }; char d[LPATH];
      for (int k = 0; k < 3; k++) { snprintf(d, sizeof d, "%sassets/", pd[k]); launcher_load_posters(d); } if (bp) SDL_free(bp); }
    launcher_cfg_load(g, &last, cfg); launcher_verify(g); launcher_scan_all(g);
    int sel = g[last].found ? last : launcher_next_ready(g, LGAMES - 1, 1); if (sel < 0) sel = 0;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return NULL; }
    enum { LW = 426, LH = 240 }; if (scale > 3) scale = 3;
    SDL_Window *win = SDL_CreateWindow("Sonic Advance Trilogy - Widescreen", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, LW * scale, LH * scale,
                                       SDL_WINDOW_RESIZABLE | (*fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC); if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    SDL_RenderSetLogicalSize(ren, LW, LH);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, LW, LH);
    SDL_GameController *pad = NULL; for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) { pad = SDL_GameControllerOpen(i); break; }
    static uint32_t fb[LW * LH]; char msg[96] = ""; unsigned frame = 0; int pick = -1, quit = 0; Uint32 pad_t = 0;
    while (pick < 0 && !quit) {
        SDL_Event e; int act = 0, mv = 0;                       /* act: play, mv: -1 up / +1 down */
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) quit = 1;
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_ESCAPE) quit = 1;
                else if (k == SDLK_UP) mv = -1; else if (k == SDLK_DOWN) mv = 1;
                else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_x || k == SDLK_SPACE) act = 1;
                else if (k == SDLK_c) { sel = LGAMES; act = 1; }                          /* build 59: CONTROLS */
                else if (k == SDLK_F5) { launcher_verify(g); launcher_scan_all(g); snprintf(msg, sizeof msg, "RESCANNED"); }
                else if (k == SDLK_F11) { *fullscreen = !*fullscreen; SDL_SetWindowFullscreen(win, *fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); }
            } else if (e.type == SDL_DROPFILE) {
                int id = launcher_add_path(g, e.drop.file);
                if (id) { sel = id - 1; snprintf(msg, sizeof msg, "ADDED %s", g[sel].name); launcher_cfg_save(g, sel, cfg); } else snprintf(msg, sizeof msg, "NOT A SUPPORTED SONIC ADVANCE ROM");
                SDL_free(e.drop.file);
            } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
                if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) mv = -1; else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) mv = 1;
                else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_A || e.cbutton.button == SDL_CONTROLLER_BUTTON_START) act = 1;
                else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_Y) { sel = LGAMES; act = 1; }
            } else if (e.type == SDL_CONTROLLERDEVICEADDED && !pad) pad = SDL_GameControllerOpen(e.cdevice.which);
        }
        if (mv) { sel = (sel + mv + LGAMES + 1) % (LGAMES + 1); msg[0] = 0; }      /* LGAMES = the CONTROLS item */
        if (act && sel == LGAMES) { controls_screen(win, ren, tex, fb, LW, LH, &pad, fullscreen, &quit); snprintf(msg, sizeof msg, "CONTROLS SAVED FOR ALL GAMES"); act = 0; }
        if (act) { if (g[sel].found) pick = sel; else snprintf(msg, sizeof msg, "NO ROM FOR %s - DROP ONE ON THIS WINDOW", g[sel].name); }
        launcher_draw(fb, LW, LH, g, sel, frame++, msg);
        SDL_UpdateTexture(tex, NULL, fb, LW * 4); SDL_RenderClear(ren); SDL_RenderCopy(ren, tex, NULL, NULL); SDL_RenderPresent(ren);
        SDL_Delay(8); (void)pad_t;
    }
    if (pick >= 0) launcher_cfg_save(g, pick, cfg);
    if (pad) SDL_GameControllerClose(pad);
    SDL_DestroyTexture(tex); SDL_DestroyRenderer(ren); SDL_DestroyWindow(win);
    return pick >= 0 ? g[pick].path : NULL;
}

int main(int argc, char **argv) {
    { char cp[LPATH]; controls_cfg_file(cp); controls_load(&g_ctl, cp); }   /* build 59: custom controls (defaults if no file) */
#ifdef SDL_MAIN_HANDLED
    SDL_SetMainReady();   /* cross-built Windows exe: plain main() without SDL2main */
#endif
    const char *rom_path = NULL, *sav_path = NULL, *aspect = "16:9"; int zoom_view = 1;   /* default: 426x240 zoomed-out view in levels */
    int scale = 4, fullscreen = 0, vsync = 1, linear = 0, trace_super_audio = 0, perf = 0, force_launcher = 0, back_to_launcher = 0, rom_arg = -1; double fps = 60.0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--aspect") && i + 1 < argc) { aspect = argv[++i]; zoom_view = 0; }
        else if (!strcmp(argv[i], "--view") && i + 1 < argc) { const char *v = argv[++i]; zoom_view = !strcmp(v, "zoom"); if (!strcmp(v, "native")) aspect = "3:2"; }
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--fullscreen")) fullscreen = 1;
        else if (!strcmp(argv[i], "--fps") && i + 1 < argc) fps = atof(argv[++i]);
        else if (!strcmp(argv[i], "--no-vsync")) vsync = 0;
        else if (!strcmp(argv[i], "--linear")) linear = 1;
        else if (!strcmp(argv[i], "--save") && i + 1 < argc) sav_path = argv[++i];
        else if (!strcmp(argv[i], "--trace-super-audio")) trace_super_audio = 1;
        else if (!strcmp(argv[i], "--perf")) perf = 1;
        else if (!strcmp(argv[i], "--launcher")) force_launcher = 1;
        else if (argv[i][0] == '-') { usage(argv[0]); return 1; }
        else { rom_path = argv[i]; rom_arg = i; }
    }
    static LGame lg[LGAMES];
    if (!rom_path || force_launcher) {
        rom_path = launcher_screen(lg, &fullscreen, scale); sav_path = NULL; rom_arg = -1;   /* a --save path would belong to another game */
        if (!rom_path) { SDL_Quit(); return 0; }
    }
    long sz; uint8_t *rom = load_file(rom_path, &sz);
    if (!rom) { fprintf(stderr, "cannot read %s\n", rom_path); return 1; }

    static GBA g; G = &g;
    gba_init(&g, rom, (uint32_t)sz);
    g.super_sonic_audio_trace = trace_super_audio;
    if (trace_super_audio) fprintf(stderr, "[Super Audio Trace] enabled; itemEffect reads are logged once per ROM PC\n");
    { int ok = ws_select_rom(rom, (uint32_t)sz); printf("Detected: %s%s\n", ws_game_name, ok ? "" : "  -> widescreen unavailable, native 240px"); }
    /* Super Sonic + cheats need a per-game RAM/ROM profile; only revisions whose addresses were confirmed are enabled. */
    g.super_game = ws_game == 1 ? 1 : ws_game == 2 ? 2 : ws_game == 3 ? 3 : -1;
    if (g.super_game > 1 && !super_sonic_supported(&g)) g.super_game = -1; bgprog_select_rom(&g);
    if (g.super_game < 0) printf("Super Sonic and cheats: unavailable for this ROM revision\n");
    char sbuf[1024]; if (!sav_path) { snprintf(sbuf, sizeof sbuf, "%s.sav", rom_path); sav_path = sbuf; }
    flash_load(&g, sav_path);

    int an = 16, ad = 9; sscanf(aspect, "%d:%d", &an, &ad);
    int W = (int)(160.0 * an / ad + 0.5); if (W < 240) W = 240; if (W > MAX_W) W = MAX_W;
    if (zoom_view && ws_game) { g.ws_extra = 93; g.ws_extra_y = 40; }          /* 426 x 240 */
    else { g.ws_extra = (W - 240) / 2; g.ws_extra_y = 0; }
    g.screen_w = 240 + 2 * g.ws_extra; g.screen_h = 160 + 2 * g.ws_extra_y;
    W = g.screen_w; int H = g.screen_h;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, linear ? "1" : "0");
    char title[160]; snprintf(title, sizeof title, "%s - 16:9 widescreen", ws_game_name);
    SDL_Window *win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       W * scale, H * scale, SDL_WINDOW_RESIZABLE | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    SDL_RenderSetLogicalSize(ren, W, H);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);

    SDL_AudioSpec want, have; SDL_zero(want);
    want.freq = 32768; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = audio_cb;
    adev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    /* emulated sample clock is slightly sped up so that audio matches a locked frame rate */
    apu_set_rate(512.0);   /* real time base; audio_cb resamples to follow the frame limiter */
    apu_set_source_rate(fps * 280896.0 / 512.0);   /* 280896 cycles per frame, one 32768 Hz stereo frame per 512 cycles */
    if (adev) SDL_PauseAudioDevice(adev, 0);

    SDL_GameController *pad = NULL;
    for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) { pad = SDL_GameControllerOpen(i); break; }

    uint64_t freq = SDL_GetPerformanceFrequency(), next = SDL_GetPerformanceCounter(), last_save = next;
    int running = 1, menu = 0, sel = 0, c_rings = 0, c_lives = 0, c_emer = 0, c_super = 0; /* Super Sonic cheat; without it Super unlocks naturally once all 7 Chaos Emeralds are in the save */
    static uint32_t ovl[MAX_W * MAX_H]; int cur_native = 0;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                if (e.key.keysym.sym == SDLK_F2) { back_to_launcher = 1; running = 0; }
                else if (e.key.keysym.sym == SDLK_F1) menu = !menu;
                else if (menu && e.key.keysym.sym == SDLK_ESCAPE) menu = 0;
                else if (menu && e.key.keysym.sym == SDLK_UP) sel = (sel + 4) % 5;
                else if (menu && e.key.keysym.sym == SDLK_DOWN) sel = (sel + 1) % 5;
                else if (menu && (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_x || e.key.keysym.sym == SDLK_z || e.key.keysym.sym == SDLK_LEFT || e.key.keysym.sym == SDLK_RIGHT)) {
                    if (sel == 0) { vsync = !vsync; SDL_RenderSetVSync(ren, vsync); }
                    else if (sel == 1) c_rings = !c_rings; else if (sel == 2) c_lives = !c_lives; else if (sel == 3) c_emer = !c_emer; else if (g.super_game > 0) { c_super = !c_super; if (!c_super) { if (g.super_sonic_player_base) super_sonic_clear_player_effects(&g, g.super_sonic_player_base); super_sonic_restore_palette(&g); g.super_sonic_active = 0; g.super_sonic_frames = 0; } }
                }
                else if (e.key.keysym.sym == SDLK_ESCAPE) running = 0;
                else if (e.key.keysym.sym == SDLK_F11) { fullscreen = !fullscreen; SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); }
            } else if (e.type == SDL_CONTROLLERDEVICEADDED && !pad) pad = SDL_GameControllerOpen(e.cdevice.which);
        }
        const Uint8 *k = SDL_GetKeyboardState(NULL);
        uint32_t keys = controls_keys(&g_ctl, sdl_key_down, sdl_pad_down, pad);   /* build 59: custom bindings (controls.cfg) */
        if (SA_ENV_FLAG("SA_CONTROLS_OLD")) {                                     /* the fixed mapping of builds <= 58 */
            keys = 0;
            if (k[SDL_SCANCODE_X] || k[SDL_SCANCODE_SPACE]) keys |= 1; if (k[SDL_SCANCODE_Z]) keys |= 2;
            if (k[SDL_SCANCODE_RSHIFT] || k[SDL_SCANCODE_BACKSPACE]) keys |= 4; if (k[SDL_SCANCODE_RETURN]) keys |= 8;
            if (k[SDL_SCANCODE_RIGHT]) keys |= 16; if (k[SDL_SCANCODE_LEFT]) keys |= 32; if (k[SDL_SCANCODE_UP]) keys |= 64; if (k[SDL_SCANCODE_DOWN]) keys |= 128;
            if (k[SDL_SCANCODE_S]) keys |= 256; if (k[SDL_SCANCODE_A]) keys |= 512;
            if (pad) {
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A)) keys |= 1;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B) || SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_X)) keys |= 2;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK)) keys |= 4;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START)) keys |= 8;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) keys |= 16;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) keys |= 32;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP)) keys |= 64;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) keys |= 128;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) keys |= 256;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) keys |= 512;
                int ax = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX), ay = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
                if (ax > 12000) keys |= 16; if (ax < -12000) keys |= 32; if (ay > 12000) keys |= 128; if (ay < -12000) keys |= 64;
            }
        }
        gba_set_keys(&g, menu ? 0 : keys);

        uint64_t t_emu0 = SDL_GetPerformanceCounter();
        if (!menu) {
            /* No audio-device lock around the frame: the sample ring is lock-free, and holding the device lock for a whole frame made the
               audio callback wait for the emulator, so any slow frame starved the buffer (crackle / distorted sound). */
            int super_on = g.super_game > 0 && (c_super || super_sonic_emeralds_complete(&g));   /* cheat, or all 7 emeralds collected */
            if (g.super_game > 0) super_sonic_pre_frame(&g, super_on);
            gba_run_frame(&g);
            if (g.super_game > 0) { cheats_apply(&g, c_rings, c_lives, c_emer); super_sonic_frame(&g, super_on); } /* all supported games */
        }
        double emu_ms = (double)(SDL_GetPerformanceCounter() - t_emu0) * 1000.0 / (double)freq;
        if (perf) {
            static double sum, mx; static int nf, slow; static unsigned last_under;
            sum += emu_ms; if (emu_ms > mx) mx = emu_ms; nf++; if (emu_ms > 1000.0 / fps) slow++;
            if (nf >= (int)(fps * 2)) {
                unsigned fill, under; apu_ring_stats(&fill, &under);
                printf("[perf] emulation %.2f ms/frame avg, %.2f max (budget %.2f), %d slow frames; audio ring %u frames, %u underrun frames\n", sum / nf, mx, 1000.0 / fps, slow, fill, under - last_under);
                last_under = under; sum = mx = 0; nf = slow = 0; fflush(stdout);
            }
        }
        const uint32_t *present = g.fb;
        if (menu) { memcpy(ovl, g.fb, (size_t)W * H * 4); draw_menu(ovl + (size_t)((H - 160) / 2) * W, W, sel, vsync, g.super_game > 0 ? c_rings : -1, g.super_game > 0 ? c_lives : -1, g.super_game > 0 ? c_emer : -1, g.super_game > 0 ? c_super : -1); present = ovl; }
        SDL_UpdateTexture(tex, NULL, present, W * 4);
        SDL_RenderClear(ren);
        /* outside levels (menus, special stages) show only the native 240x160 rectangle, scaled to fit the window */
        int native = (g.ws_extra_y || g.ws_extra) && !g.ws_act;
        if (native != cur_native) { SDL_RenderSetLogicalSize(ren, native ? 240 : W, native ? 160 : H); cur_native = native; }
        if (native) { SDL_Rect src = { g.ws_x0, g.ws_y0, 240, 160 }; SDL_RenderCopy(ren, tex, &src, NULL); }
        else SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);

        /* frame limiter (vsync alone is not enough on non-60Hz displays) */
        next += (uint64_t)(freq / fps);
        uint64_t now = SDL_GetPerformanceCounter();
        if (now < next) {
            uint64_t ms = (next - now) * 1000 / freq;
            if (ms > 2) SDL_Delay((Uint32)(ms - 1));
            while (SDL_GetPerformanceCounter() < next) { }
        } else if (now - next > freq / 4) next = now;   /* fell behind: resync (a short catch-up burst keeps the audio ring and the game speed topped up) */

        if (g.save_dirty && now - last_save > freq * 2) { flash_save(&g, sav_path); last_save = now; }
    }
    if (g.save_dirty) flash_save(&g, sav_path);
    super_sonic_audio_trace_dump(&g);
    if (adev) SDL_CloseAudioDevice(adev);
    SDL_Quit();
    if (back_to_launcher) {   /* clean start for the next game: relaunch ourselves into the launcher (options kept, ROM and --save dropped) */
        char **na = malloc(sizeof(char *) * (argc + 3)); int n = 0, have_fs = 0;
        for (int i = 0; i < argc; i++) {
            if (i == rom_arg || !strcmp(argv[i], "--launcher")) continue;
            if (!strcmp(argv[i], "--save") && i + 1 < argc) { i++; continue; }
            if (!strcmp(argv[i], "--fullscreen")) have_fs = 1;
            na[n++] = argv[i];
        }
        if (fullscreen && !have_fs) na[n++] = "--fullscreen";
        na[n++] = "--launcher"; na[n] = NULL;
        SA_EXECV(argv[0], na);
        perror("could not return to the launcher; restart the program");
    }
    return 0;
}
