/* SA1 widescreen recomp runtime - core state and bus. Original code, written from GBA hardware docs. */
#ifndef GBA_H
#define GBA_H
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define ROM_BASE 0x08000000u

/* Debug switches (SA_WSLOG, SA_NOREFLECT, ...) come from the environment. getenv() is a linear, locked scan of the whole
 * environment block (much slower on Windows), so it must never run per sprite / per scanline / per hook hit. Each use site
 * of this macro looks its variable up once and then reads a cached flag. */
#define SA_ENV_FLAG(name) ({ static signed char sa_env_c = -1; if (__builtin_expect(sa_env_c < 0, 0)) sa_env_c = getenv(name) != NULL; sa_env_c; })
#define MAX_W 640            /* max internal render width */
#define SCR_H 160            /* native GBA height */
#define MAX_H 320            /* max internal render height */

/* IO register offsets */
#define IO_DISPCNT   0x000
#define IO_DISPSTAT  0x004
#define IO_VCOUNT    0x006
#define IO_BG0CNT    0x008
#define IO_BG0HOFS   0x010
#define IO_BG2PA     0x020
#define IO_BG2X      0x028
#define IO_BG3X      0x038
#define IO_WIN0H     0x040
#define IO_WININ     0x048
#define IO_MOSAIC    0x04C
#define IO_BLDCNT    0x050
#define IO_BLDALPHA  0x052
#define IO_BLDY      0x054
#define IO_SOUNDCNT_L 0x080
#define IO_SOUNDCNT_H 0x082
#define IO_SOUNDCNT_X 0x084
#define IO_FIFO_A    0x0A0
#define IO_FIFO_B    0x0A4
#define IO_DMA0      0x0B0
#define IO_TM0       0x100
#define IO_KEYINPUT  0x130
#define IO_KEYCNT    0x132
#define IO_IE        0x200
#define IO_IF        0x202
#define IO_WAITCNT   0x204
#define IO_IME       0x208
#define IO_HALTCNT   0x301

#define IRQ_VBLANK 1
#define IRQ_HBLANK 2
#define IRQ_VCOUNT 4
#define IRQ_TIMER0 8
#define IRQ_DMA0  0x100
#define IRQ_KEYPAD 0x1000

typedef struct GBA GBA;

typedef struct {
    uint32_t src, dst, cnt;     /* internal latched */
    int active;
} Dma;

typedef struct {
    uint16_t reload, counter;
    uint32_t ctrl;
    uint32_t prescale_acc;
    int enabled;
} Timer;

struct GBA {
    /* CPU */
    uint32_t r[16];
    uint32_t N, Z, C, V, I, F, T, mode;
    uint32_t spsr[16], bank13[16], bank14[16];
    int halted;
    uint64_t cycles, next_event, sched_next;
    /* scheduling */
    uint64_t line_start;
    int vcount, in_hblank;
    int frame_done;
    uint64_t frame_count;
    /* memory */
    uint8_t bios[0x4000];
    uint8_t ewram[0x40000];
    uint8_t iwram[0x8000];
    uint8_t io[0x400];
    uint8_t pram[0x400];
    uint8_t vram[0x18000];
    uint8_t oam[0x400];
    int16_t oam_ty[128]; uint8_t oam_ty_ok[128];   /* exact (unwrapped) sprite Y per OAM entry, when known (widescreen) */
    uint8_t vram_ext[0x10000];   /* widescreen: unmirrored map storage at 0x06020000 */
    uint8_t *rom;
    uint32_t rom_size;
    /* flash save */
    uint8_t flash[0x20000];
    int flash_state, flash_id_mode, flash_erase_armed, flash_prog, flash_bank;
    int save_dirty;
    /* Experimental Sonic Advance 1 Super Sonic runtime state. */
    int super_game;               /* 0/1 Sonic Advance, 2 Sonic Advance 2, 3 Sonic Advance 3 / SP (selects the Super Sonic profile) */
    uint8_t super_saved_item; int16_t super_saved_invinc, super_saved_speed; int super_saved_valid; /* pre-Super power-up state (SA2/SA3) */
    int super_mgr_inflight; uint32_t super_mgr_lr; int16_t super_mgr_saved; /* music-manager window: invincibility hidden from Task_StageMusicManager while Super is active */
    uint16_t super_mgr_saved_speed; uint8_t super_mgr_saved_item; /* speed-shoes state hidden from the music manager (no tempo-up while Super) */
    int super_sonic_active;
    int super_sonic_frames;
    int super_sonic_transform_frames; /* 0..25; 12 frames x 2 ticks, then release */
    int super_sonic_transforming;
    int32_t super_sonic_hold_x, super_sonic_hold_y;
    int16_t super_sonic_hold_air_x, super_sonic_hold_air_y, super_sonic_hold_ground;
    int super_sonic_palette_bank;
    uint16_t super_sonic_bank_mask; /* all OBJ banks recolored while Super */
    int super_sonic_character; /* SA1 character ID: Sonic=0, Tails=1, Knuckles=2, Amy=3 */
    uint16_t super_sonic_saved_palette[16];
    uint16_t super_sonic_saved_mask;
    int super_sonic_palette_saved;
    uint32_t super_sonic_player_base;
    int super_sonic_effects_applied;
    /* Opt-in diagnostic: records ROM PCs that read the player's itemEffect byte
       while Super is active, to identify audio/tempo call paths without changing
       gameplay flags. */
    int super_sonic_audio_trace;
    /* One-shot M4A trampoline to stop song 28 when Super activates, even if it was already playing. */
    int super_sonic_music_stop_pending;
    int super_sonic_music_stop_inflight;
    uint32_t super_sonic_music_saved_r[16];
    uint32_t super_sonic_music_saved_N, super_sonic_music_saved_Z, super_sonic_music_saved_C;
    uint32_t super_sonic_music_saved_V, super_sonic_music_saved_I, super_sonic_music_saved_F;
    uint32_t super_sonic_music_saved_T, super_sonic_music_saved_mode;
    uint32_t super_sonic_effect_read_pcs[64];
    uint32_t super_sonic_effect_read_hits[64];
    unsigned super_sonic_effect_read_pc_count;
    /* Optional sound-path trace: unique ROM-PC / sound-register pairs. */
    uint32_t super_sonic_sound_write_pcs[128];
    uint32_t super_sonic_sound_write_hits[128];
    uint16_t super_sonic_sound_write_regs[128];
    uint32_t super_sonic_sound_write_last_values[128];
    unsigned super_sonic_sound_write_count;
    int super_sonic_end_countdown; /* 15 gameplay frames after goal/boss-clear state */
    int super_sonic_prev_keys; /* rising-edge tracking for airborne activation */
    /* peripherals */
    Dma dma[4];
    Timer tm[4];
    uint32_t keyinput;           /* active low, bits 0-9 */
    uint32_t bg_ref[2][2];       /* internal affine ref points BG2/BG3 x,y */
    uint32_t pal_ver;            /* v48: bumped on every palette write (per-line palette snapshots) */
    /* bios hle state */
    int intrwait_active;
    uint32_t bios_open_bus;
    /* sound */
    int8_t fifo[2][32];
    int fifo_rd[2], fifo_wr[2], fifo_cnt[2];
    int8_t fifo_cur[2];
    uint64_t snd_cycle, tm_last;
    /* video output */
    int screen_w;                /* internal render width (240 or widescreen) */
    int screen_h;                /* internal render height (160, or 160 + 2*ws_extra_y) */
    int ws_extra_y;              /* extra lines above and below the native 160 (zoomed-out view) */
    int ws_y0, ws_act, ly, ws_card_hold;       /* current top extension, frame-constant "level view" flag, logical scanline */
    int ws_x0;                   /* current left extension (dynamic: camera clamp shifts view) */
    int ws_extra;                /* extra pixels each side beyond 240 (centre aligned) */
    uint32_t fb[MAX_W * MAX_H];
    /* debug */
    uint64_t insn_count;
    int trace;
    /* coverage (for recompiler seeding) */
    uint8_t *cov;
};

/* ---- bus ---- */
uint32_t rd_slow(GBA *g, uint32_t a, int size);
void wr_slow(GBA *g, uint32_t a, uint32_t v, int size);

void super_sonic_trace_effect_read(GBA *g, uint32_t addr, int size, uint32_t value);
void super_sonic_trace_sound_write(GBA *g, uint32_t off, uint32_t value, int size);
void super_sonic_audio_trace_dump(GBA *g);
/* ROM-verified M4A API interception: suppress invincibility song and neutralize 2x tempo while Super is active. */
int super_sonic_audio_intercept(GBA *g, uint32_t pc);
void super_sonic_music_stop_request(GBA *g);
int super_sonic_music_stop_step(GBA *g);
/* ROM-verified player-render hook: bypasses only the timer-driven blink check. */
int super_sonic_render_intercept(GBA *g, uint32_t pc);
/* The Super Sonic ROM-address hooks above do nothing unless one of these is set. The per-instruction call sites test this
 * inline first, so with Super off (the normal case) a step does not pay for three out-of-line calls. */
#define SUPER_HOOKS_ARMED(g) ((g)->super_sonic_active | (g)->super_mgr_inflight | (g)->super_sonic_music_stop_pending | (g)->super_sonic_music_stop_inflight)
static inline void trace_effect_read_if_needed(GBA *g, uint32_t addr, int size, uint32_t value) {
    if (g->super_sonic_audio_trace && g->super_sonic_active && g->super_sonic_player_base) {
        uint32_t field = g->super_sonic_player_base + 0x26u;
        if (addr <= field && addr + (uint32_t)size > field)
            super_sonic_trace_effect_read(g, addr, size, value);
    }
}

static inline uint32_t rd32(GBA *g, uint32_t a) {
    switch (a >> 24) {
    case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: {
        uint32_t o = a & 0x01FFFFFC;
        g->cycles += 3;
        if (o + 4 <= g->rom_size) { uint32_t v; memcpy(&v, g->rom + o, 4); return v; }
        break; }
    case 0x03: { uint32_t v; memcpy(&v, g->iwram + (a & 0x7FFC), 4); trace_effect_read_if_needed(g, a & ~3u, 4, v); return v; }
    case 0x02: { g->cycles += 5; uint32_t v; memcpy(&v, g->ewram + (a & 0x3FFFC), 4); trace_effect_read_if_needed(g, a & ~3u, 4, v); return v; }
    }
    uint32_t v = rd_slow(g, a, 4); trace_effect_read_if_needed(g, a & ~3u, 4, v); return v;
}
static inline uint32_t rd16(GBA *g, uint32_t a) {
    switch (a >> 24) {
    case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: {
        uint32_t o = a & 0x01FFFFFE;
        g->cycles += 2;
        if (o + 2 <= g->rom_size) { uint16_t v; memcpy(&v, g->rom + o, 2); return v; }
        break; }
    case 0x03: { uint16_t v; memcpy(&v, g->iwram + (a & 0x7FFE), 2); trace_effect_read_if_needed(g, a & ~1u, 2, v); return v; }
    case 0x02: { g->cycles += 2; uint16_t v; memcpy(&v, g->ewram + (a & 0x3FFFE), 2); trace_effect_read_if_needed(g, a & ~1u, 2, v); return v; }
    }
    uint32_t v = rd_slow(g, a, 2); trace_effect_read_if_needed(g, a & ~1u, 2, v); return v;
}
static inline uint32_t rd8(GBA *g, uint32_t a) {
    switch (a >> 24) {
    case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: {
        uint32_t o = a & 0x01FFFFFF;
        g->cycles += 2;
        if (o < g->rom_size) return g->rom[o];
        break; }
    case 0x03: { uint32_t v = g->iwram[a & 0x7FFF]; trace_effect_read_if_needed(g, a, 1, v); return v; }
    case 0x02: { g->cycles += 2; uint32_t v = g->ewram[a & 0x3FFFF]; trace_effect_read_if_needed(g, a, 1, v); return v; }
    }
    uint32_t v = rd_slow(g, a, 1); trace_effect_read_if_needed(g, a, 1, v); return v;
}
static inline void wr32(GBA *g, uint32_t a, uint32_t v) {
    switch (a >> 24) {
    case 0x03: memcpy(g->iwram + (a & 0x7FFC), &v, 4); return;
    case 0x02: g->cycles += 5; memcpy(g->ewram + (a & 0x3FFFC), &v, 4); return;
    }
    wr_slow(g, a, v, 4);
}
static inline void wr16(GBA *g, uint32_t a, uint32_t v) {
    switch (a >> 24) {
    case 0x03: { uint16_t x = (uint16_t)v; memcpy(g->iwram + (a & 0x7FFE), &x, 2); return; }
    case 0x02: { g->cycles += 2; uint16_t x = (uint16_t)v; memcpy(g->ewram + (a & 0x3FFFE), &x, 2); return; }
    }
    wr_slow(g, a, v, 2);
}
static inline void wr8(GBA *g, uint32_t a, uint32_t v) {
    switch (a >> 24) {
    case 0x03: g->iwram[a & 0x7FFF] = (uint8_t)v; return;
    case 0x02: g->cycles += 2; g->ewram[a & 0x3FFFF] = (uint8_t)v; return;
    }
    wr_slow(g, a, v, 1);
}

/* ---- API ---- */
void gba_init(GBA *g, uint8_t *rom, uint32_t size);
void gba_run_frame(GBA *g);
void gba_set_keys(GBA *g, uint32_t pressed_mask); /* bit set = pressed, GBA key order */
void sched_service(GBA *g);
void sched_recalc(GBA *g);
void cpu_irq_enter(GBA *g);
void cpsr_set(GBA *g, uint32_t v, int ctrl);
uint32_t cpsr_get(GBA *g);
void cpu_set_mode(GBA *g, uint32_t m);
int  bios_swi(GBA *g, uint32_t num, uint32_t pc);
void ppu_render_line(GBA *g, int y);
void ppu_scanline(GBA *g, int vcount);   /* v48: scheduler entry (deferred composition) */
void ppu_vblank_start(GBA *g);
int ppu_snap_io16(int line, int off);          /* register value a native line was drawn with (this frame) */
/* background line programs (bgprog.c) */
void bgprog_select_rom(GBA *g);
void bgprog_vblank(GBA *g);
unsigned bgprog_frame(GBA *g, int Ltop, int Lbot);
unsigned bgprog_line(GBA *g, int L);
unsigned bgprog_zoom(void);
unsigned bgprog_nclip(GBA *g);   /* build 59: layers drawn 1:1 inside the GBA screen rectangle only (fit mode C) */
unsigned bgprog_nzoom(GBA *g);   /* layers drawn in fit mode N (GBA picture scaled 1.5x) this frame */
int bgprog_zoom_origin(int b, int *h, int *v);   /* layers to draw scaled (fit mode U) this frame */
void bgprog_hook(GBA *g, uint32_t pc);
int bgprog_water_top(GBA *g, int *rel, const uint8_t **bgpal, const uint8_t **objpal);
int bgprog_beam(int w, int k, double *al, double *bl, double *ar, double *br);   /* searchlight rays of window w, k runs ago */


void ppu_frame_start(GBA *g);
void io_write(GBA *g, uint32_t off, uint32_t v, int size);
void dma_trigger(GBA *g, int timing);
void dma_sound_request(GBA *g, int ch);
void timers_update(GBA *g, uint64_t delta);
void timers_advance(GBA *g, uint64_t now);
int  ws_left_ext(GBA *g);
int  ws_top_ext(GBA *g);
int  ws_layer_full(GBA *g, int bg);
int  ws_bg_rows(GBA *g, int bg, int *r0, int *rows, int *toprows, int *layout_h);
void ppu_frame_begin(GBA *g);
void ppu_frame_end(GBA *g);
void apu_fifo_pop(GBA *g, int ch);
void apu_step(GBA *g, uint64_t delta);
void apu_set_rate(double cycles_per_sample);
void apu_reg_write(GBA *g, uint32_t off, uint32_t v, int size);
int  apu_read_samples(GBA *g, int16_t *out, int max_frames);
void ws_oam_copy(GBA *g, uint32_t dst, uint32_t src, uint32_t bytes);
int  apu_read_resampled(GBA *g, int16_t *out, int frames);
void apu_ring_stats(unsigned *fill, unsigned *underruns);   /* sample-ring fill (stereo frames) and total underrun frames so far */
void apu_set_source_rate(double samples_per_second);   /* nominal stereo frames/s the emulator produces (frame-rate lock x samples per frame) */
void super_sonic_restore_palette(GBA *g);
uint16_t super_sonic_palette_color(GBA *g, uint32_t index, uint16_t original);
uint16_t super_character_palette_color(int character, int frame, uint16_t original);   /* what the PPU shows (build 58: Tails/Knuckles/Amy/Cream pulse) */
uint16_t super_character_base_color(int character, int frame, uint16_t original);      /* the recolour alone, no pulse */
uint32_t super_sonic_find_player(GBA *g);
int super_sonic_apply_player_effects(GBA *g, uint32_t player_base);
void super_sonic_clear_player_effects(GBA *g, uint32_t player_base);
void super_sonic_frame(GBA *g, int enabled);
void cheats_apply(GBA *g, int rings, int lives, int emeralds);
int super_sonic_supported(const GBA *g);          /* 1 if a Super Sonic profile matches this ROM */
int super_sonic_emeralds_complete(GBA *g);        /* all 7 Chaos Emeralds in the loaded save (natural Super unlock) */
void super_sonic_pre_frame(GBA *g, int enabled);
int super_sonic_try_airborne_activation(GBA *g, uint16_t pressed_keys);
int super_sonic_end_event(uint32_t move_state, uint8_t char_state);
int super_sonic_tick_end_countdown(int *countdown);
void flash_save(GBA *g, const char *path);
void flash_load(GBA *g, const char *path);

/* widescreen layer (widescreen.c) */
void ws_hook_bg_predraw(GBA *g);
void ws_hook_bg_stride(GBA *g);
void ws_hook_cull_left(GBA *g);
void ws_hook_cull_right(GBA *g);
void ws_interp_hook(GBA *g, uint32_t pc);
int  ws_bg_info(GBA *g, int bg, int *leftcols, int *cols, uint32_t *ext_off, int *layout_w, int *t0);
int  ws_gameplay_active(GBA *g);
/* hook sites are looked up in a bitmap (1 bit per halfword of the first 16 MiB) filled by ws_select_rom() */
extern uint8_t ws_hookmap[0x100000];
extern const char *ws_game_name;
extern int ws_game;                                       /* 0 unknown, 1 Sonic Advance, 3 Sonic Advance 3 */
int ws_select_rom(const uint8_t *rom, uint32_t size);     /* identify the ROM by content; 1 if widescreen hooks were found */
#define WS_IS_HOOK(pc) ((((pc) >> 24) == 8) && (ws_hookmap[((pc) & 0xFFFFFFu) >> 4] & (1u << ((((pc) & 0xFFFFFFu) >> 1) & 7))))

/* generated-code / interpreter interface */
void interp_run(GBA *g);
int  rec_is_code(uint32_t pc, uint32_t thumb);
void rec_run(GBA *g);      /* provided by generated code (or stub) */
void cpu_step(GBA *g);
#endif
