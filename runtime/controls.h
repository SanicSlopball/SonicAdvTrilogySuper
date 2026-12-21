/* Build 59: custom control bindings for all five games (keyboard + XInput / SDL game controller).
 * No SDL in here (unit-tested like the launcher): main_sdl.c reads the keyboard and the pad and passes plain numbers in.
 *   keyboard input = SDL scancode (SDL_Scancode values, stable across SDL2 versions)
 *   pad input      = SDL_GameControllerButton value (0..20), or PAD_AXIS(axis, neg) for a stick direction or trigger
 * Each of the 10 GBA buttons has two keyboard slots and two pad slots; -1 = empty. Saved in controls.cfg beside the exe. */
#ifndef CONTROLS_H
#define CONTROLS_H
#include <stdint.h>

#define CB_N 10                         /* GBA buttons in KEYINPUT bit order: A B Select Start Right Left Up Down R L */
#define CB_SLOTS 2
#define PAD_AXIS(axis, neg) (32 + (axis) * 2 + ((neg) ? 1 : 0))   /* axis: SDL_GameControllerAxis 0..5 */
#define PAD_IS_AXIS(c) ((c) >= 32 && (c) < 44)
#define PAD_AXIS_THRESHOLD 12000        /* same dead zone as builds <= 58 */

typedef struct { int kb[CB_N][CB_SLOTS]; int pad[CB_N][CB_SLOTS]; } Controls;

void controls_defaults(Controls *c);                    /* the fixed mapping of builds <= 58 */
int  controls_load(Controls *c, const char *path);      /* defaults first; 1 if the file was read */
int  controls_save(const Controls *c, const char *path);
/* GBA key bits (1 = pressed) from the current input. key_down(scancode) / pad_down(pad input) return non-zero when held. */
uint32_t controls_keys(const Controls *c, int (*key_down)(void *, int), int (*pad_down)(void *, int), void *ud);
/* bind input `code` to button b, slot s of the keyboard (pad=0) or pad (pad=1) column; the same input is removed from every
 * other button first, so one key never drives two GBA buttons. Returns 0 if the input is reserved (see controls_reserved_key). */
int  controls_bind(Controls *c, int pad, int b, int s, int code);
void controls_clear(Controls *c, int pad, int b, int s);
int  controls_reserved_key(int scancode);               /* Esc, F1, F2, F5, F11: launcher / in-game menu keys, never bindable */
const char *controls_button_name(int b);                /* "A", "B", "SELECT", ... */
const char *controls_pad_name(int code);
const char *controls_key_label(int scancode);           /* keyboard legend: "A", "1", "ENTER", "R SHIFT", arrows (\x01-\x04); NULL if unknown */                /* "A", "LB", "DPAD UP", "LSTICK LEFT", "RT", ... ("-" for none) */

/* ---- the Controls screen (drawn into the launcher's 426x240 framebuffer) ---- */
enum { CR_BUTTONS = 0, CR_DEFAULTS = CB_N, CR_BACK = CB_N + 1, CR_ROWS = CB_N + 2 };
typedef struct { int row, col, waiting; unsigned wait_frames; char note[64]; } ControlsUI;   /* col: 0,1 keyboard  2,3 pad */
/* key_name(scancode): label for keys controls_key_label() doesn't know (main_sdl.c: SDL_GetScancodeName). */
void controls_draw(uint32_t *fb, int W, int H, const Controls *c, const ControlsUI *ui, unsigned frame, const char *(*key_name)(int));
#endif
