/* Build 59: custom control bindings (see controls.h). */
#include "controls.h"
#include "launcher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* SDL_Scancode values used by the defaults (USB HID usage ids; fixed in SDL2) */
enum { SC_A = 4, SC_S = 22, SC_X = 27, SC_Z = 29, SC_RETURN = 40, SC_ESCAPE = 41, SC_BACKSPACE = 42, SC_SPACE = 44,
       SC_F1 = 58, SC_F2 = 59, SC_F5 = 62, SC_F11 = 68, SC_RIGHT = 79, SC_LEFT = 80, SC_DOWN = 81, SC_UP = 82, SC_RSHIFT = 229 };
/* SDL_GameControllerButton / Axis values */
enum { PB_A = 0, PB_B = 1, PB_X = 2, PB_Y = 3, PB_BACK = 4, PB_GUIDE = 5, PB_START = 6, PB_LSTICK = 7, PB_RSTICK = 8, PB_LB = 9, PB_RB = 10,
       PB_UP = 11, PB_DOWN = 12, PB_LEFT = 13, PB_RIGHT = 14 };
enum { AX_LX = 0, AX_LY = 1, AX_RX = 2, AX_RY = 3, AX_LT = 4, AX_RT = 5 };

static const char *BNAME[CB_N] = { "A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L" };
const char *controls_button_name(int b) { return b >= 0 && b < CB_N ? BNAME[b] : "?"; }

void controls_defaults(Controls *c) {
    static const int KB[CB_N][CB_SLOTS] = { { SC_X, SC_SPACE }, { SC_Z, -1 }, { SC_RSHIFT, SC_BACKSPACE }, { SC_RETURN, -1 }, { SC_RIGHT, -1 },
                                            { SC_LEFT, -1 }, { SC_UP, -1 }, { SC_DOWN, -1 }, { SC_S, -1 }, { SC_A, -1 } };
    static const int PD[CB_N][CB_SLOTS] = { { PB_A, -1 }, { PB_B, PB_X }, { PB_BACK, -1 }, { PB_START, -1 },
                                            { PB_RIGHT, PAD_AXIS(AX_LX, 0) }, { PB_LEFT, PAD_AXIS(AX_LX, 1) }, { PB_UP, PAD_AXIS(AX_LY, 1) },
                                            { PB_DOWN, PAD_AXIS(AX_LY, 0) }, { PB_RB, -1 }, { PB_LB, -1 } };
    memcpy(c->kb, KB, sizeof KB); memcpy(c->pad, PD, sizeof PD);
}

static int valid_kb(int v) { return v >= 0 && v < 512; }
static int valid_pad(int v) { return (v >= 0 && v <= 20) || PAD_IS_AXIS(v); }

int controls_load(Controls *c, const char *path) {
    controls_defaults(c);
    FILE *f = fopen(path, "r"); if (!f) return 0;
    char ln[256];
    while (fgets(ln, sizeof ln, f)) {
        ln[strcspn(ln, "\r\n")] = 0;
        int pad = !strncmp(ln, "pad_", 4), kb = !strncmp(ln, "kb_", 3); if (!pad && !kb) continue;
        char *name = ln + (pad ? 4 : 3), *eq = strchr(name, '='); if (!eq) continue; *eq = 0;
        int b = -1; for (int i = 0; i < CB_N; i++) if (!strcmp(name, BNAME[i])) b = i; if (b < 0) continue;
        int v[CB_SLOTS] = { -1, -1 }; char *p = eq + 1;
        for (int s = 0; s < CB_SLOTS && *p; s++) { v[s] = (int)strtol(p, &p, 10); if (*p == ',') p++; }
        for (int s = 0; s < CB_SLOTS; s++) {
            int ok = v[s] == -1 || (pad ? valid_pad(v[s]) : valid_kb(v[s]) && !controls_reserved_key(v[s]));
            if (pad) c->pad[b][s] = ok ? v[s] : -1; else c->kb[b][s] = ok ? v[s] : -1;
        }
    }
    fclose(f); return 1;
}

int controls_save(const Controls *c, const char *path) {
    FILE *f = fopen(path, "w"); if (!f) return 0;
    fprintf(f, "# Sonic Advance Trilogy Wide controls (all games). kb_ = SDL scancodes, pad_ = SDL game controller buttons (0-20) or\n"
               "# 32 + axis*2 (+1 for the negative direction). -1 = empty. Edit in the launcher's CONTROLS screen; delete this file for the defaults.\n");
    for (int b = 0; b < CB_N; b++) fprintf(f, "kb_%s=%d,%d\n", BNAME[b], c->kb[b][0], c->kb[b][1]);
    for (int b = 0; b < CB_N; b++) fprintf(f, "pad_%s=%d,%d\n", BNAME[b], c->pad[b][0], c->pad[b][1]);
    fclose(f); return 1;
}

uint32_t controls_keys(const Controls *c, int (*key_down)(void *, int), int (*pad_down)(void *, int), void *ud) {
    uint32_t keys = 0;
    for (int b = 0; b < CB_N; b++) for (int s = 0; s < CB_SLOTS; s++) {
        if (key_down && c->kb[b][s] >= 0 && key_down(ud, c->kb[b][s])) keys |= 1u << b;
        if (pad_down && c->pad[b][s] >= 0 && pad_down(ud, c->pad[b][s])) keys |= 1u << b;
    }
    return keys;
}

int controls_reserved_key(int sc) { return sc == SC_ESCAPE || sc == SC_F1 || sc == SC_F2 || sc == SC_F5 || sc == SC_F11; }

int controls_bind(Controls *c, int pad, int b, int s, int code) {
    if (b < 0 || b >= CB_N || s < 0 || s >= CB_SLOTS) return 0;
    if (pad ? !valid_pad(code) || code == PB_GUIDE : !valid_kb(code) || controls_reserved_key(code)) return 0;
    int (*t)[CB_SLOTS] = pad ? c->pad : c->kb;
    for (int i = 0; i < CB_N; i++) for (int j = 0; j < CB_SLOTS; j++) if (t[i][j] == code) t[i][j] = -1;
    t[b][s] = code; return 1;
}
void controls_clear(Controls *c, int pad, int b, int s) { if (b >= 0 && b < CB_N && s >= 0 && s < CB_SLOTS) (pad ? c->pad : c->kb)[b][s] = -1; }

const char *controls_pad_name(int code) {
    static const char *BT[21] = { "A", "B", "X", "Y", "BACK", "GUIDE", "START", "L3", "R3", "LB", "RB", "DPAD UP", "DPAD DOWN", "DPAD LEFT",
                                  "DPAD RIGHT", "MISC", "PADDLE 1", "PADDLE 2", "PADDLE 3", "PADDLE 4", "TOUCHPAD" };
    static const char *AX[12] = { "LSTICK RIGHT", "LSTICK LEFT", "LSTICK DOWN", "LSTICK UP", "RSTICK RIGHT", "RSTICK LEFT", "RSTICK DOWN", "RSTICK UP",
                                  "LT", "LT", "RT", "RT" };
    if (code >= 0 && code <= 20) return BT[code];
    if (PAD_IS_AXIS(code)) return AX[code - 32];
    return "-";
}


/* Build 59: key labels as printed on a standard keyboard (USB HID usage = SDL scancode). NULL = ask SDL (unusual keys). */
const char *controls_key_label(int sc) {
    static char one[2];
    if (sc >= 4 && sc <= 29) { one[0] = (char)('A' + sc - 4); one[1] = 0; return one; }
    if (sc >= 30 && sc <= 38) { one[0] = (char)('1' + sc - 30); one[1] = 0; return one; }
    if (sc >= 58 && sc <= 69) { static const char *F[12] = { "F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12" }; return F[sc - 58]; }
    if (sc >= 104 && sc <= 115) { static const char *F[12] = { "F13","F14","F15","F16","F17","F18","F19","F20","F21","F22","F23","F24" }; return F[sc - 104]; }
    if (sc >= 89 && sc <= 97) { static const char *N[9] = { "NUM 1","NUM 2","NUM 3","NUM 4","NUM 5","NUM 6","NUM 7","NUM 8","NUM 9" }; return N[sc - 89]; }
    switch (sc) {
    case 39: return "0"; case 40: return "ENTER"; case 41: return "ESC"; case 42: return "BACKSPACE"; case 43: return "TAB"; case 44: return "SPACE";
    case 45: return "-"; case 46: return "="; case 47: return "["; case 48: return "]"; case 49: case 50: return "\\"; case 51: return ";";
    case 52: return "'"; case 53: return "`"; case 54: return ","; case 55: return "."; case 56: return "/"; case 57: return "CAPS LOCK";
    case 70: return "PRINT SCREEN"; case 71: return "SCROLL LOCK"; case 72: return "PAUSE"; case 73: return "INSERT"; case 74: return "HOME";
    case 75: return "PAGE UP"; case 76: return "DELETE"; case 77: return "END"; case 78: return "PAGE DOWN";
    case 79: return "\x03"; case 80: return "\x01"; case 81: return "\x04"; case 82: return "\x02";          /* arrow keys: drawn as arrows */
    case 83: return "NUM LOCK"; case 84: return "NUM /"; case 85: return "NUM *"; case 86: return "NUM -"; case 87: return "NUM +";
    case 88: return "NUM ENTER"; case 98: return "NUM 0"; case 99: return "NUM ."; case 100: return "\\"; case 101: return "MENU";
    case 224: return "L CTRL"; case 225: return "L SHIFT"; case 226: return "L ALT"; case 227: return "L WIN";
    case 228: return "R CTRL"; case 229: return "R SHIFT"; case 230: return "R ALT"; case 231: return "R WIN";
    }
    return NULL;
}

/* ---------------------------------------------------------------------------------------------------------------- */
static void box(uint32_t *fb, int W, int H, int x, int y, int w, int h, uint32_t c) {
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) if (i >= 0 && i < W && j >= 0 && j < H) fb[j * W + i] = c;
}
static void label(uint32_t *fb, int W, int H, int x, int y, const char *t, int maxch, uint32_t col) {
    char b[24]; int n = 0;
    for (; *t && n < maxch && n < (int)sizeof b - 1; t++) b[n++] = (char)toupper((unsigned char)*t);
    b[n] = 0; ui_text(fb, W, H, x, y, b, col, 1);
}
void controls_draw(uint32_t *fb, int W, int H, const Controls *c, const ControlsUI *ui, unsigned frame, const char *(*key_name)(int)) {
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        int t = y * 255 / H; fb[y * W + x] = 0xFF000000u | (uint32_t)(11 + (26 - 11) * t / 255) << 16 | (uint32_t)(27 + (111 - 27) * t / 255) << 8 | (uint32_t)(77 + (208 - 77) * t / 255);
        if ((((x + y) >> 4) + (int)(frame >> 3)) & 1) { uint32_t p = fb[y * W + x]; fb[y * W + x] = p + 0x00070707u; } }
    const char *t1 = "CONTROLS"; ui_text(fb, W, H, (W - ui_text_w(t1, 2)) / 2 + 1, 9, t1, 0xFF05102Cu, 2); ui_text(fb, W, H, (W - ui_text_w(t1, 2)) / 2, 8, t1, 0xFFFFD040u, 2);
    const char *t2 = "ALL FIVE GAMES"; ui_text(fb, W, H, (W - ui_text_w(t2, 1)) / 2, 26, t2, 0xFFBFD8FFu, 1);
    const int X0 = 12, XC[4] = { 62, 142, 232, 322 }, CW = 78, Y0 = 50, RH = 12;
    ui_text(fb, W, H, XC[0], Y0 - 11, "KEYBOARD", 0xFF8FB4F0u, 1); ui_text(fb, W, H, XC[2], Y0 - 11, "CONTROLLER", 0xFF8FB4F0u, 1);
    for (int r = 0; r < CR_ROWS; r++) {
        int y = Y0 + r * RH + (r >= CR_DEFAULTS ? 6 : 0), on = r == ui->row;
        if (r < CB_N) {
            box(fb, W, H, X0 - 3, y - 2, W - 2 * X0 + 6, RH - 1, on ? 0xFF16306Eu : 0xFF0F2150u);
            ui_text(fb, W, H, X0, y, BNAME[r], on ? 0xFFFFFFFFu : 0xFFD8E4FFu, 1);
            for (int k = 0; k < 4; k++) {
                int v = k < 2 ? c->kb[r][k] : c->pad[r][k - 2], cell = on && ui->col == k;
                if (cell) box(fb, W, H, XC[k] - 3, y - 2, CW, RH - 1, ui->waiting ? ((frame >> 3) & 1 ? 0xFFB08020u : 0xFF805010u) : 0xFF2A5AB8u);
                const char *nm = cell && ui->waiting ? (k < 2 ? "PRESS A KEY" : "PRESS A BUTTON") : v < 0 ? "-" : k < 2 ? (controls_key_label(v) ? controls_key_label(v) : key_name ? key_name(v) : "?") : controls_pad_name(v);
                label(fb, W, H, XC[k], y, nm && *nm ? nm : "?", 12, v < 0 && !(cell && ui->waiting) ? 0xFF6F7FA8u : 0xFFFFFFFFu);
            }
        } else {
            const char *t = r == CR_DEFAULTS ? "RESET TO DEFAULTS" : "BACK TO GAMES";
            box(fb, W, H, X0 - 3, y - 2, 140, RH - 1, on ? 0xFF2A5AB8u : 0xFF0F2150u);
            ui_text(fb, W, H, X0, y, t, on ? 0xFFFFFFFFu : 0xFFD8E4FFu, 1);
            if (on) ui_text(fb, W, H, X0 + 128, y, ">", 0xFFFFD040u, 1);
        }
    }
    if (ui->note[0]) ui_text(fb, W, H, 160, Y0 + CB_N * RH + 6, ui->note, 0xFFFFE080u, 1);
    const char *h1 = ui->waiting ? "PRESS THE NEW KEY OR BUTTON   ESC CANCEL" : "ARROWS / DPAD MOVE   ENTER / A REBIND   DEL / X CLEAR";
    const char *h2 = ui->waiting ? "ESC F1 F2 F5 F11 STAY RESERVED" : "ESC / B BACK (SAVED)   APPLIES TO ALL FIVE GAMES";
    ui_text(fb, W, H, (W - ui_text_w(h1, 1)) / 2, H - 22, h1, 0xFFBFD8FFu, 1);
    ui_text(fb, W, H, (W - ui_text_w(h2, 1)) / 2, H - 12, h2, 0xFF8FB4F0u, 1);
}
