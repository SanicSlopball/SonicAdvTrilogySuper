/* GBA sound: DirectSound A/B (timer-driven FIFOs) + 4 PSG channels.
 *
 * Modelled on mGBA's audio.c / gb/audio.c (GBA style): PSG output is unipolar (volume * 0/1), registers take effect
 * live (frequency / duty / volume changes without retrigger, DAC-off and NR30 stop channels), the frame sequencer,
 * envelope, sweep and length counters follow the reference, and the final mix uses the same integer math and the
 * SOUNDBIAS clamp. Internally mixed at 65536 Hz (what M4A programs via SOUNDBIAS) and averaged down to the 32768 Hz
 * stereo stream the frontend consumes. */
#include "gba.h"

#define RING 16384
static int16_t ring[RING * 2];
/* Single producer (emulation thread: wr_pos) / single consumer (SDL audio thread: rd_pos). Each index is written by exactly one side,
 * so acquire/release ordering is all that is needed and the audio callback never has to wait for the emulator. */
static uint32_t rd_pos, wr_pos;
#define RING_LD(p)    __atomic_load_n(&(p), __ATOMIC_ACQUIRE)
#define RING_ST(p, v) __atomic_store_n(&(p), (v), __ATOMIC_RELEASE)

#define TICK_CYCLES 256.0              /* 65536 Hz */
static double tick_cycles = TICK_CYCLES;
static double sample_acc = 0;

typedef struct { int vol, init_vol, dir, step_time, next_step, dead; } Env;
typedef struct {
    int playing, idx, freq, duty, length, stop; double acc; Env env;
    int sw_time, sw_step, sw_shift, sw_dir, sw_enable, sw_occurred, sw_real;
} Sq;
static Sq sq[2];
static struct { int playing, enable, size, bank, vol, dim, length, stop, rate, window, sample; double acc; } wv;
static struct { int playing, length, stop, ratio, shift, power, lfsr, lsb; double acc; Env env; } nz;
static uint8_t wave_ram[32];
static int frame_step; static double frame_acc;
static float dc_l, dc_r;               /* DC blocker state */
static int dc_on = 1;

static uint16_t R16(GBA *g, uint32_t o) { uint16_t v; memcpy(&v, g->io + o, 2); return v; }
void apu_set_rate(double cps) { tick_cycles = cps / 2.0; if (getenv("SA_NODC")) dc_on = 0; }

static const int duty_t[4][8] = { {0,0,0,0,0,0,0,1}, {1,0,0,0,0,0,0,1}, {1,0,0,0,0,1,1,1}, {0,1,1,1,1,1,1,0} };

static void status(GBA *g) {
    uint8_t s = (uint8_t)(sq[0].playing | (sq[1].playing << 1) | (wv.playing << 2) | (nz.playing << 3));
    g->io[0x84] = (uint8_t)((g->io[0x84] & 0x80) | s);
}

static void env_dead(Env *e) {
    if (!e->step_time) e->dead = e->vol ? 1 : 2;
    else if (!e->dir && !e->vol) e->dead = 2;
    else if (e->dir && e->vol == 0xF) e->dead = 1;
    else if (e->dead) { e->next_step = e->step_time; e->dead = 0; }   /* AGB behaviour */
}
static int env_write(Env *e, uint8_t v) {
    e->step_time = v & 7; e->dir = (v >> 3) & 1; e->init_vol = v >> 4;
    if (!e->step_time) e->vol &= 0xF;
    env_dead(e);
    return e->init_vol || e->dir;
}
static int env_reset(Env *e) { e->vol = e->init_vol; e->next_step = e->step_time; env_dead(e); return e->init_vol || e->dir; }
static void env_step(Env *e) {
    e->vol += e->dir ? 1 : -1;
    if (e->vol >= 15) { e->vol = 15; e->dead = 1; } else if (e->vol <= 0) { e->vol = 0; e->dead = 2; } else e->next_step = e->step_time;
}

static int sweep_update(Sq *s, int initial) {
    if (initial || s->sw_time != 8) {
        int f = s->sw_real;
        if (s->sw_dir) {
            f -= f >> s->sw_shift;
            if (!initial && f >= 0) { s->freq = f; s->sw_real = f; }
        } else {
            f += f >> s->sw_shift;
            if (f < 2048) {
                if (!initial && s->sw_shift) { s->freq = f; s->sw_real = f; if (!sweep_update(s, 1)) return 0; }
            } else return 0;
        }
        s->sw_occurred = 1;
    }
    s->sw_step = s->sw_time;
    return 1;
}

/* ---- register writes (halfword granularity: g->io already holds the new bytes) ---- */
static void sq_ctrl(GBA *g, int i, uint16_t lo, uint16_t hi) {
    Sq *s = &sq[i];
    s->freq = (hi & 2047) | 0;
    int was_stop = s->stop; s->stop = (hi >> 14) & 1;
    if (!was_stop && s->stop && s->length && !(frame_step & 1)) { if (--s->length == 0) s->playing = 0; }
    if (hi & 0x8000) {
        s->playing = env_reset(&s->env);
        if (i == 0) { s->sw_real = s->freq; s->sw_step = s->sw_time; s->sw_enable = (s->sw_step != 8) || s->sw_shift; s->sw_occurred = 0;
            if (s->playing && s->sw_shift) s->playing = sweep_update(s, 1); }
        if (!s->length) { s->length = 64; if (s->stop && !(frame_step & 1)) s->length--; }
    }
    (void)lo; (void)g;
}

void apu_reg_write(GBA *g, uint32_t o, uint32_t v, int size) {
    (void)v; (void)size;
    uint16_t hw = R16(g, o & ~1u);
    uint32_t r = o & ~1u;
    int master = (g->io[0x84] >> 7) & 1;
    if (r == 0x84) {
        int was = master; master = (hw >> 7) & 1;
        g->io[0x84] = (uint8_t)((hw & 0x80));
        g->io[0x85] = 0;
        if (was && !master) {   /* power off: clear all PSG state and registers */
            memset(sq, 0, sizeof sq); memset(&wv, 0, sizeof wv); memset(&nz, 0, sizeof nz);
            memset(g->io + 0x60, 0, 0x20);
            g->io[0x82] &= 0x0F; g->io[0x83] &= 0xFF;
        }
        status(g);
        return;
    }
    if (r >= 0x90 && r < 0xA0) {
        int bank = ((R16(g, 0x70) >> 6) & 1) ^ 1;
        for (int k = 0; k < 2; k++) wave_ram[bank * 16 + ((r - 0x90) & 15) + k] = g->io[r + k];
        return;
    }
    if (!master && r >= 0x60 && r < 0x84) { memset(g->io + r, 0, 2); return; }   /* registers are read-only/zero while off */
    switch (r) {
    case 0x60: { Sq *s = &sq[0]; int sh = hw & 7, dir = (hw >> 3) & 1, on = 1;
        if (s->sw_occurred && s->sw_dir && !dir) on = 0;
        s->sw_shift = sh; s->sw_dir = dir; s->sw_occurred = 0; s->sw_time = (hw >> 4) & 7; if (!s->sw_time) s->sw_time = 8;
        if (!on) s->playing = 0; break; }
    case 0x62: { Sq *s = &sq[0]; int ld = hw & 63; uint8_t prev_len = (uint8_t)s->length; (void)prev_len;
        s->duty = (hw >> 6) & 3; s->length = 64 - ld; if (!env_write(&s->env, (uint8_t)(hw >> 8))) s->playing = 0; break; }
    case 0x64: sq_ctrl(g, 0, 0, hw); g->io[0x65] &= 0x7F; break;
    case 0x68: { Sq *s = &sq[1]; s->duty = (hw >> 6) & 3; s->length = 64 - (hw & 63); if (!env_write(&s->env, (uint8_t)(hw >> 8))) s->playing = 0; break; }
    case 0x6C: sq_ctrl(g, 1, 0, hw); g->io[0x6D] &= 0x7F; break;
    case 0x70: wv.enable = (hw >> 7) & 1; wv.size = (hw >> 5) & 1; wv.bank = (hw >> 6) & 1; if (!wv.enable) wv.playing = 0; break;
    case 0x72: wv.length = 256 - (hw & 255); wv.vol = (hw >> 13) & 7; break;   /* bit 15 = force 75% */
    case 0x74: {
        wv.rate = hw & 2047;
        int was_stop = wv.stop; wv.stop = (hw >> 14) & 1;
        if (!was_stop && wv.stop && wv.length && !(frame_step & 1)) { if (--wv.length == 0) wv.playing = 0; }
        if (hw & 0x8000) {
            wv.playing = wv.enable; wv.window = 0;
            if (!wv.length) { wv.length = 256; if (wv.stop && !(frame_step & 1)) wv.length--; }
        }
        g->io[0x75] &= 0x7F; break; }
    case 0x78: nz.length = 64 - (hw & 63); if (!env_write(&nz.env, (uint8_t)(hw >> 8))) nz.playing = 0; break;
    case 0x7C: {
        nz.ratio = hw & 7; nz.shift = (hw >> 4) & 15; nz.power = (hw >> 3) & 1;
        int was_stop = nz.stop; nz.stop = (hw >> 14) & 1;
        if (!was_stop && nz.stop && nz.length && !(frame_step & 1)) { if (--nz.length == 0) nz.playing = 0; }
        if (hw & 0x8000) {
            nz.playing = env_reset(&nz.env); nz.lfsr = 0; nz.acc = 0;
            if (!nz.length) { nz.length = 64; if (nz.stop && !(frame_step & 1)) nz.length--; }
        }
        g->io[0x7D] &= 0x7F; break; }
    case 0x82: {
        uint16_t sc = R16(g, 0x82);
        if (sc & 0x0800) { g->fifo_rd[0] = g->fifo_wr[0] = g->fifo_cnt[0] = 0; g->fifo_cur[0] = 0; }
        if (sc & 0x8000) { g->fifo_rd[1] = g->fifo_wr[1] = g->fifo_cnt[1] = 0; g->fifo_cur[1] = 0; }
        g->io[0x83] &= 0x77; break; }
    default: break;
    }
    status(g);
}

void apu_fifo_pop(GBA *g, int ch) {
    if (g->fifo_cnt[ch] > 0) {
        g->fifo_cur[ch] = g->fifo[ch][g->fifo_rd[ch]];
        g->fifo_rd[ch] = (g->fifo_rd[ch] + 1) & 31; g->fifo_cnt[ch]--;
    }
    if (g->fifo_cnt[ch] <= 16) dma_sound_request(g, ch);
}

static void frame_tick(GBA *g) {
    frame_step = (frame_step + 1) & 7;
    switch (frame_step) {
    case 2: case 6: {
        Sq *s = &sq[0];
        if (s->sw_enable && --s->sw_step == 0) { if (!sweep_update(s, 0)) s->playing = 0; }
    } /* fallthrough */
    case 0: case 4:
        for (int i = 0; i < 2; i++) if (sq[i].length && sq[i].stop && --sq[i].length == 0) sq[i].playing = 0;
        if (wv.length && wv.stop && --wv.length == 0) wv.playing = 0;
        if (nz.length && nz.stop && --nz.length == 0) nz.playing = 0;
        break;
    case 7:
        for (int i = 0; i < 2; i++) if (sq[i].playing && !sq[i].env.dead && --sq[i].env.next_step == 0) env_step(&sq[i].env);
        if (nz.playing && !nz.env.dead && --nz.env.next_step == 0) env_step(&nz.env);
        break;
    }
    status(g);
}

static void psg_advance(GBA *g, double cyc) {
    for (int i = 0; i < 2; i++) {
        Sq *s = &sq[i];
        if (!s->playing) continue;
        double period = 16.0 * (2048 - s->freq);
        s->acc += cyc;
        if (s->acc >= period) { int n = (int)(s->acc / period); s->acc -= n * period; s->idx = (s->idx + n) & 7; }
    }
    if (wv.playing) {
        double period = 8.0 * (2048 - wv.rate);
        wv.acc += cyc;
        if (wv.acc >= period) {
            int n = (int)(wv.acc / period); wv.acc -= n * period;
            wv.window = (wv.window + n) & (wv.size ? 63 : 31);
            int base = wv.size ? 0 : wv.bank * 16, w = wv.window;
            int b = wave_ram[base + (w >> 1)];
            wv.sample = (w & 1) ? (b & 15) : (b >> 4);
        }
    }
    if (nz.playing) {
        double period = (nz.ratio ? 2.0 * nz.ratio : 1.0) * (double)(1 << nz.shift) * 32.0;
        nz.acc += cyc;
        int coeff = nz.power ? 0x4040 : 0x4000;
        while (nz.acc >= period) {
            nz.acc -= period;
            int lsb = (nz.lfsr ^ (nz.lfsr >> 1) ^ 1) & 1;
            nz.lfsr >>= 1; if (lsb) nz.lfsr |= coeff; else nz.lfsr &= ~coeff;
            nz.lsb = lsb;
        }
    }
    frame_acc += cyc;
    while (frame_acc >= 32768.0) { frame_acc -= 32768.0; frame_tick(g); }
}

static void mix_one(GBA *g, int *outl, int *outr) {
    uint16_t cl = R16(g, IO_SOUNDCNT_L), ch = R16(g, IO_SOUNDCNT_H), cx = R16(g, IO_SOUNDCNT_X), bias_reg = R16(g, 0x88);
    int l = 0, r = 0;
    if (cx & 0x80) {
        int s1 = sq[0].playing ? duty_t[sq[0].duty][sq[0].idx] * sq[0].env.vol : 0;
        int s2 = sq[1].playing ? duty_t[sq[1].duty][sq[1].idx] * sq[1].env.vol : 0;
        int s3 = 0;
        if (wv.playing) {
            int v = wv.sample;
            if (wv.vol & 4) v = (v * 3) >> 2;
            else switch (wv.vol & 3) { case 0: v = 0; break; case 1: break; case 2: v >>= 1; break; default: v >>= 2; }
            s3 = v;
        }
        int s4 = nz.playing ? nz.lsb * nz.env.vol : 0;
        int pl = 0, pr = 0;
        if (cl & 0x0100) pr += s1; if (cl & 0x0200) pr += s2; if (cl & 0x0400) pr += s3;
        if (cl & 0x1000) pl += s1; if (cl & 0x2000) pl += s2; if (cl & 0x4000) pl += s3;
        pl <<= 3; pr <<= 3;
        if (cl & 0x0800) pr += s4 << 3; if (cl & 0x8000) pl += s4 << 3;
        pl *= 1 + ((cl >> 4) & 7); pr *= 1 + (cl & 7);
        int shift = 4 - (ch & 3);
        pl >>= shift; pr >>= shift;
        l = pl; r = pr;
        for (int c = 0; c < 2; c++) {
            int s = ((int)g->fifo_cur[c] << 2) >> (((ch >> (2 + c)) & 1) ? 0 : 1);
            if (ch & (0x0100 << (c * 4))) r += s;
            if (ch & (0x0200 << (c * 4))) l += s;
        }
    }
    int bias = bias_reg & 0x3FF;
    l += bias; if (l > 0x3FF) l = 0x3FF; if (l < 0) l = 0; l -= bias;
    r += bias; if (r > 0x3FF) r = 0x3FF; if (r < 0) r = 0; r -= bias;
    *outl = l * 48; *outr = r * 48;
}

void apu_step(GBA *g, uint64_t d) {
    (void)d;
    uint64_t now = g->cycles;
    static int pend_l, pend_r, pend_n;
    while (g->snd_cycle + (uint64_t)tick_cycles <= now) {
        g->snd_cycle += (uint64_t)tick_cycles;
        sample_acc += tick_cycles - (uint64_t)tick_cycles; if (sample_acc >= 1.0) { g->snd_cycle += 1; sample_acc -= 1.0; }
        timers_advance(g, g->snd_cycle);
        psg_advance(g, tick_cycles);
        int l, r; mix_one(g, &l, &r);
        pend_l += l; pend_r += r;
        if (++pend_n < 2) continue;
        int li = pend_l >> 1, ri = pend_r >> 1; pend_l = pend_r = pend_n = 0;
        if (dc_on) {   /* ~5 Hz DC blocker (the PSG is unipolar): y = x - lowpass(x) */
            dc_l += ((float)li - dc_l) * 0.00048f; dc_r += ((float)ri - dc_r) * 0.00048f;
            li = (int)((float)li - dc_l); ri = (int)((float)ri - dc_r);
        }
        if (li > 32767) li = 32767; if (li < -32768) li = -32768; if (ri > 32767) ri = 32767; if (ri < -32768) ri = -32768;
        uint32_t w = wr_pos;
        if (((w + 1) & (RING - 1)) != RING_LD(rd_pos)) { ring[(w & (RING - 1)) * 2] = (int16_t)li; ring[(w & (RING - 1)) * 2 + 1] = (int16_t)ri; RING_ST(wr_pos, (w + 1) & (RING - 1)); }
    }
}

int apu_read_samples(GBA *g, int16_t *out, int max_frames) {
    (void)g; int n = 0;
    uint32_t r = rd_pos, w = RING_LD(wr_pos);
    while (n < max_frames && r != w) { out[n * 2] = ring[r * 2]; out[n * 2 + 1] = ring[r * 2 + 1]; r = (r + 1) & (RING - 1); n++; }
    RING_ST(rd_pos, r);
    return n;
}

void apu_debug(GBA *g) {
    fprintf(stderr, "SNDCNT L=%04X H=%04X X=%04X BIAS=%04X\n", R16(g,0x80), R16(g,0x82), R16(g,0x84), R16(g,0x88));
    for (int i = 0; i < 2; i++) fprintf(stderr, "sq%d play=%d vol=%d freq=%d duty=%d len=%d/%d\n", i, sq[i].playing, sq[i].env.vol, sq[i].freq, sq[i].duty, sq[i].length, sq[i].stop);
    fprintf(stderr, "wave play=%d en=%d vol=%d\nnoise play=%d vol=%d\n fifo cur A=%d B=%d cnt=%d/%d\n", wv.playing, wv.enable, wv.vol, nz.playing, nz.env.vol, g->fifo_cur[0], g->fifo_cur[1], g->fifo_cnt[0], g->fifo_cnt[1]);
}

/* Frontend reader with dynamic rate control. The emulator produces audio in bursts paced by the video frame limiter, so the device is
 * fed through a linear resampler whose ratio follows the ring fill level.
 *
 * Pitch is the thing to protect: the ratio is the nominal production/consumption ratio (set by the frontend from the frame-rate lock)
 * plus a small proportional correction that is hard-limited to well under 1 %, so a hiccup in the emulator can never bend the music
 * by more than a few cents. A real shortfall (emulator slower than real time) is left to underrun into a short fade instead of being
 * "fixed" by playing slower, and a real surplus (a burst of catch-up frames) is trimmed back to the target latency instead of being
 * played faster. */
static double nominal_ratio = 1.0;
static uint32_t underrun_samples;   /* consumer-side counter, read by --perf */
void apu_ring_stats(unsigned *fill, unsigned *underruns) { if (fill) *fill = (RING_LD(wr_pos) - RING_LD(rd_pos)) & (RING - 1); if (underruns) *underruns = __atomic_load_n(&underrun_samples, __ATOMIC_RELAXED); }
void apu_set_source_rate(double samples_per_second) { nominal_ratio = samples_per_second / 32768.0; if (nominal_ratio < 0.5 || nominal_ratio > 2.0) nominal_ratio = 1.0; }

int apu_read_resampled(GBA *g, int16_t *out, int frames) {
    (void)g;
    static double pos; static int16_t last[2];
    const int target = 3072, high_water = 9000;
    uint32_t w = RING_LD(wr_pos), r = rd_pos;
    uint32_t avail = (w - r) & (RING - 1);
    if (avail > (uint32_t)high_water) { r = (r + (avail - (uint32_t)target)) & (RING - 1); avail = target; pos = 0; }   /* drop the backlog, keep the pitch */
    double err = (double)avail - target; if (err > 2000) err = 2000; if (err < -2000) err = -2000;
    double ratio = nominal_ratio * (1.0 + err / 400000.0);                                                              /* at most +-0.5 % */
    int n = 0;
    for (; n < frames; n++) {
        w = RING_LD(wr_pos);
        uint32_t av = (w - r) & (RING - 1);
        if (av < 2) { /* underrun: decay the last sample instead of a hard cut */
            __atomic_fetch_add(&underrun_samples, 1, __ATOMIC_RELAXED);
            last[0] = (int16_t)(last[0] * 15 / 16); last[1] = (int16_t)(last[1] * 15 / 16);
            out[n * 2] = last[0]; out[n * 2 + 1] = last[1]; continue; }
        uint32_t i0 = r, i1 = (r + 1) & (RING - 1);
        for (int c = 0; c < 2; c++) {
            double v = ring[i0 * 2 + c] * (1.0 - pos) + ring[i1 * 2 + c] * pos;
            last[c] = (int16_t)v; out[n * 2 + c] = last[c];
        }
        pos += ratio;
        while (pos >= 1.0 && ((w - r) & (RING - 1)) >= 2) { pos -= 1.0; r = (r + 1) & (RING - 1); }
    }
    RING_ST(rd_pos, r);
    return n;
}
