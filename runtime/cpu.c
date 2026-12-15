#include "cpu_exec.h"

static inline int bank_idx(uint32_t m) { return m == 0x1F ? 0 : (int)(m & 15); }

uint32_t cpsr_get(GBA *g) {
    return (g->N << 31) | (g->Z << 30) | (g->C << 29) | (g->V << 28) | (g->I << 7) | (g->F << 6) | (g->T << 5) | g->mode;
}
void cpu_set_mode(GBA *g, uint32_t m) {
    int o = bank_idx(g->mode), n = bank_idx(m);
    if (o != n) {
        g->bank13[o] = g->r[13]; g->bank14[o] = g->r[14];
        g->r[13] = g->bank13[n]; g->r[14] = g->bank14[n];
    }
    g->mode = m;
}
void cpsr_set(GBA *g, uint32_t v, int ctrl) {
    g->N = v >> 31; g->Z = (v >> 30) & 1; g->C = (v >> 29) & 1; g->V = (v >> 28) & 1;
    if (ctrl) {
        g->I = (v >> 7) & 1; g->F = (v >> 6) & 1; g->T = (v >> 5) & 1;
        cpu_set_mode(g, v & 0x1F);
    }
}
void cpu_irq_enter(GBA *g) {
    uint32_t old = cpsr_get(g), ret = g->r[15];
    cpu_set_mode(g, 0x12);
    g->spsr[2] = old; g->r[14] = ret + 4; g->I = 1; g->T = 0; g->r[15] = 0x18;
    g->cycles += 3;
}
void cpu_do_swi(GBA *g, uint32_t num, uint32_t pc, int thumb) {
    (void)thumb;
    if (!bios_swi(g, num, pc)) g->r[15] = pc; /* retry (halt wait) */
}

static uint32_t user_reg_get(GBA *g, int i) {
    int bi = bank_idx(g->mode);
    if (bi != 0 && (i == 13 || i == 14)) return i == 13 ? g->bank13[0] : g->bank14[0];
    return g->r[i];
}
static void user_reg_set(GBA *g, int i, uint32_t v) {
    int bi = bank_idx(g->mode);
    if (bi != 0 && (i == 13 || i == 14)) { if (i == 13) g->bank13[0] = v; else g->bank14[0] = v; return; }
    g->r[i] = v;
}

void arm_ldm_stm(GBA *g, uint32_t op, uint32_t pc) {
    int P = (op >> 24) & 1, U = (op >> 23) & 1, S = (op >> 22) & 1, W = (op >> 21) & 1, L = (op >> 20) & 1;
    int rn = (op >> 16) & 15;
    uint32_t rl = op & 0xFFFF, base = g->r[rn];
    int n = __builtin_popcount(rl), empty = 0;
    if (!rl) { rl = 0x8000; n = 16; empty = 1; }
    uint32_t start, wb;
    if (U) { start = P ? base + 4 : base; wb = base + 4 * n; }
    else { start = P ? base - 4 * n : base - 4 * n + 4; wb = base - 4 * n; }
    uint32_t addr = start & ~3u;
    int user = S && !(L && (rl & 0x8000));
    int first = __builtin_ctz(rl);
    for (int i = 0; i < 16; i++) {
        if (!(rl & (1u << i))) continue;
        if (L) {
            uint32_t v = rd32(g, addr);
            if (i == 15) {
                if (S) { cpsr_set(g, g->spsr[g->mode & 15], 1); g->r[15] = v & (g->T ? ~1u : ~3u); }
                else g->r[15] = v & ~3u;
            } else if (user) user_reg_set(g, i, v); else g->r[i] = v;
        } else {
            uint32_t v;
            if (i == 15) v = pc + 12;
            else if (i == rn && i != first && W) v = wb;
            else v = user ? user_reg_get(g, i) : g->r[i];
            wr32(g, addr, v);
        }
        addr += 4;
    }
    if (W && !(L && (rl & (1u << rn)))) g->r[rn] = empty ? (U ? base + 0x40 : base - 0x40) : wb;
    g->cycles += n + (L ? 1 : 0);
    if (L && (rl & 0x8000)) g->cycles += 2;
}

void arm_misc(GBA *g, uint32_t op, uint32_t pc) {
    if ((op & 0x0FFFFFF0) == 0x012FFF10) { /* BX */
        uint32_t a = (op & 15) == 15 ? pc + 8 : g->r[op & 15];
        g->T = a & 1; g->r[15] = a & (g->T ? ~1u : ~3u); g->cycles += 2; return;
    }
    if ((op & 0x0FBF0FFF) == 0x010F0000) { /* MRS */
        int rd = (op >> 12) & 15;
        g->r[rd] = (op & 0x400000) ? g->spsr[g->mode & 15] : cpsr_get(g); return;
    }
    if ((op & 0x0FB0FFF0) == 0x0120F000 || (op & 0x0FB0F000) == 0x0320F000) { /* MSR */
        uint32_t v;
        if (op & 0x02000000) { uint32_t i = op & 0xFF; int rot = ((op >> 8) & 15) * 2; v = rot ? ROR32(i, rot) : i; }
        else v = g->r[op & 15];
        uint32_t mask = 0;
        if (op & 0x80000) mask |= 0xFF000000u;
        if ((op & 0x10000) && g->mode != 0x10) mask |= 0xFF;
        if (op & 0x400000) {
            uint32_t *sp = &g->spsr[g->mode & 15]; *sp = (*sp & ~mask) | (v & mask);
        } else {
            uint32_t cur = cpsr_get(g); uint32_t nv = (cur & ~mask) | (v & mask);
            cpsr_set(g, nv, (mask & 0xFF) != 0);
        }
        return;
    }
    if ((op & 0x0FB00FF0) == 0x01000090) { /* SWP */
        int rn = (op >> 16) & 15, rd = (op >> 12) & 15, rm = op & 15;
        uint32_t addr = g->r[rn];
        if (op & 0x400000) { uint32_t t = rd8(g, addr); wr8(g, addr, g->r[rm]); g->r[rd] = t; }
        else { uint32_t t = rd32(g, addr); int rot = (addr & 3) * 8; if (rot) t = ROR32(t, rot); wr32(g, addr & ~3u, g->r[rm]); g->r[rd] = t; }
        g->cycles += 3; return;
    }
    if ((op & 0x0F8000F0) == 0x00800090) { /* long multiply */
        int rdhi = (op >> 16) & 15, rdlo = (op >> 12) & 15, rs = (op >> 8) & 15, rm = op & 15;
        int sg = (op >> 22) & 1, acc = (op >> 21) & 1, s = (op >> 20) & 1;
        uint64_t res;
        if (sg) res = (uint64_t)((int64_t)(int32_t)g->r[rm] * (int64_t)(int32_t)g->r[rs]);
        else res = (uint64_t)g->r[rm] * (uint64_t)g->r[rs];
        if (acc) res += ((uint64_t)g->r[rdhi] << 32) | g->r[rdlo];
        g->r[rdlo] = (uint32_t)res; g->r[rdhi] = (uint32_t)(res >> 32);
        if (s) { g->N = (uint32_t)(res >> 63); g->Z = (res == 0); }
        g->cycles += 4; return;
    }
    if ((op & 0x0E000090) == 0x00000090) { /* halfword / signed transfer */
        int P = (op >> 24) & 1, U = (op >> 23) & 1, I = (op >> 22) & 1, W = (op >> 21) & 1, L = (op >> 20) & 1;
        int rn = (op >> 16) & 15, rd = (op >> 12) & 15, sh = (op >> 5) & 3;
        uint32_t off = I ? (((op >> 4) & 0xF0) | (op & 15)) : g->r[op & 15];
        uint32_t base = (rn == 15) ? pc + 8 : g->r[rn];
        uint32_t addr = P ? (U ? base + off : base - off) : base;
        uint32_t wb = U ? base + off : base - off;
        if (L) {
            uint32_t v;
            if (sh == 1) { v = rd16(g, addr); if (addr & 1) v = ROR32(v, 8); }
            else if (sh == 2) v = (uint32_t)(int32_t)(int8_t)rd8(g, addr);
            else if (addr & 1) v = (uint32_t)(int32_t)(int8_t)rd8(g, addr);
            else v = (uint32_t)(int32_t)(int16_t)rd16(g, addr);
            if ((!P || W) && rn != rd) g->r[rn] = wb;
            if (rd == 15) g->r[15] = v & ~3u; else g->r[rd] = v;
            g->cycles += 1;
        } else {
            uint32_t v = (rd == 15) ? pc + 12 : g->r[rd];
            if (sh == 1) wr16(g, addr & ~1u, v);
            if (!P || W) g->r[rn] = wb;
        }
        return;
    }
    if (((op >> 24) & 15) == 15) { cpu_do_swi(g, (op >> 16) & 0xFF, pc, 0); return; }
    /* coprocessor / undefined: ignore */
}

void thumb_push_pop(GBA *g, uint32_t op, uint32_t pc) {
    (void)pc;
    uint32_t rl = op & 0xFF; int R = (op >> 8) & 1, n = __builtin_popcount(rl) + R;
    if (!(op & 0x800)) { /* push */
        uint32_t sp = g->r[13] - 4 * n, a = sp;
        for (int i = 0; i < 8; i++) if (rl & (1u << i)) { wr32(g, a, g->r[i]); a += 4; }
        if (R) wr32(g, a, g->r[14]);
        g->r[13] = sp;
    } else {
        uint32_t a = g->r[13];
        for (int i = 0; i < 8; i++) if (rl & (1u << i)) { g->r[i] = rd32(g, a); a += 4; }
        if (R) { g->r[15] = rd32(g, a) & ~1u; a += 4; g->cycles += 2; }
        g->r[13] = a; g->cycles += 1;
    }
    g->cycles += n;
}
void thumb_ldm_stm(GBA *g, uint32_t op, uint32_t pc) {
    (void)pc;
    int rb = (op >> 8) & 7; uint32_t rl = op & 0xFF, base = g->r[rb];
    int n = __builtin_popcount(rl);
    uint32_t a = base & ~3u;
    if (!rl) { g->r[rb] = base + 0x40; return; }
    if (op & 0x800) {
        for (int i = 0; i < 8; i++) if (rl & (1u << i)) { g->r[i] = rd32(g, a); a += 4; }
        if (!(rl & (1u << rb))) g->r[rb] = base + 4 * n;
        g->cycles += 1;
    } else {
        int first = __builtin_ctz(rl);
        for (int i = 0; i < 8; i++) if (rl & (1u << i)) {
            uint32_t v = g->r[i];
            if (i == rb && i != first) v = base + 4 * n;
            wr32(g, a, v); a += 4;
        }
        g->r[rb] = base + 4 * n;
    }
    g->cycles += n;
}
void thumb_misc(GBA *g, uint32_t op, uint32_t pc) {
    if ((op & 0xFC00) == 0x4400) { /* hi register ops */
        int rd = ((op >> 4) & 8) | (op & 7), rs = ((op >> 3) & 15);
        uint32_t b = (rs == 15) ? pc + 4 : g->r[rs];
        uint32_t a = (rd == 15) ? pc + 4 : g->r[rd];
        switch ((op >> 8) & 3) {
        case 0: a += b; if (rd == 15) { g->r[15] = a & ~1u; g->cycles += 2; } else g->r[rd] = a; break;
        case 1: sub_f(g, a, b, 1, 1); break;
        case 2: if (rd == 15) { g->r[15] = b & ~1u; g->cycles += 2; } else g->r[rd] = b; break;
        default: g->T = b & 1; g->r[15] = b & (g->T ? ~1u : ~3u); g->cycles += 2; break;
        }
        return;
    }
    switch (op >> 11) {
    case 26: case 27: /* swi (cond 15) */
        cpu_do_swi(g, op & 0xFF, pc, 1); return;
    case 30: g->r[14] = pc + 4 + (uint32_t)(((int32_t)(op << 21)) >> 9); return;
    case 31: { uint32_t t = g->r[14] + ((op & 0x7FF) << 1); g->r[14] = (pc + 2) | 1; g->r[15] = t & ~1u; g->cycles += 2; return; }
    default: return;
    }
}

/* raw instruction fetch: no cycle accounting */
static inline uint32_t fetch(GBA *g, uint32_t a, int size) {
    uint32_t r = a >> 24;
    if (r >= 8 && r <= 0xD) {
        uint32_t o = a & 0x01FFFFFF;
        if (o + size <= g->rom_size) { uint32_t v = 0; memcpy(&v, g->rom + o, size); return v; }
        return 0;
    }
    if (r == 3) { uint32_t v = 0; memcpy(&v, g->iwram + (a & 0x7FFF & ~(size - 1)), size); return v; }
    if (r == 2) { uint32_t v = 0; memcpy(&v, g->ewram + (a & 0x3FFFF & ~(size - 1)), size); return v; }
    if (r == 0) { uint32_t v = 0; memcpy(&v, g->bios + (a & 0x3FFF & ~(size - 1)), size);
        /* build 51: the BIOS opcode this fetch prefetches (two ARM instructions ahead) is what a later BIOS read from outside the BIOS
         * returns. The IRQ trampoline's last instruction (0x13C) prefetches 0x144, which on the real BIOS holds 0xE55EC002. */
        uint32_t o = a & 0x3FFC; if (o == 0x13C) g->bios_open_bus = 0xE55EC002u; else if (o + 8 < 0x4000) memcpy(&g->bios_open_bus, g->bios + o + 8, 4);
        return v; }
    return 0;
}

void cpu_step(GBA *g) {
    if (__builtin_expect(SUPER_HOOKS_ARMED(g), 0) && super_sonic_music_stop_step(g)) return;
    uint32_t pc = g->r[15];
    if (g->cov && (pc >> 24) == 8) g->cov[(pc & 0x7FFFFF) >> 1] |= g->T ? 2 : 1;
    g->insn_count++;
    /* Apply only ROM-signature-verified M4A hooks while this mod's Super state is active. */
    if (__builtin_expect(g->super_sonic_active, 0)) {
        if (super_sonic_audio_intercept(g, pc)) return;
        if (super_sonic_render_intercept(g, pc)) return;
    }
    if (__builtin_expect(g->T && WS_IS_HOOK(pc), 0)) ws_interp_hook(g, pc);
    if (g->T) thumb_exec(g, fetch(g, pc, 2), pc);
    else arm_exec(g, fetch(g, pc, 4), pc);
}

void interp_run(GBA *g) {
    while (g->cycles < g->next_event) {
        if (rec_is_code(g->r[15], g->T)) return;
        cpu_step(g);
    }
}

/* out-of-line entry points used by generated code */
#include "rec_support.h"
void arm_exec_ni(GBA *g, uint32_t op, uint32_t pc) { arm_exec(g, op, pc); }
void thumb_exec_ni(GBA *g, uint32_t op, uint32_t pc) { thumb_exec(g, op, pc); }
uint32_t ldr_w(GBA *g, uint32_t a) { uint32_t v = rd32(g, a); int rot = (a & 3) * 8; return rot ? ROR32(v, rot) : v; }
uint32_t ldr_h(GBA *g, uint32_t a) { uint32_t v = rd16(g, a); return (a & 1) ? ROR32(v, 8) : v; }
void str_w(GBA *g, uint32_t a, uint32_t v) { wr32(g, a & ~3u, v); }
