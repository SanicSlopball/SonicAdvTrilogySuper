/* ARM7TDMI instruction semantics. Included by the interpreter (runtime operands) and by
 * generated code (compile-time constant operands, so gcc folds the decode away). */
#ifndef CPU_EXEC_H
#define CPU_EXEC_H
#include "gba.h"

#define INL static inline __attribute__((always_inline))
#define ROR32(v, n) (((v) >> (n)) | ((v) << ((32 - (n)) & 31)))

/* out-of-line helpers (cpu.c) */
void arm_ldm_stm(GBA *g, uint32_t op, uint32_t pc);
void arm_misc(GBA *g, uint32_t op, uint32_t pc);      /* psr, swp, long mul, halfword xfer, swi, bx */
void thumb_push_pop(GBA *g, uint32_t op, uint32_t pc);
void thumb_ldm_stm(GBA *g, uint32_t op, uint32_t pc);
void thumb_misc(GBA *g, uint32_t op, uint32_t pc);    /* swi, bl, hi-reg ops with pc/bx */
void cpu_do_swi(GBA *g, uint32_t num, uint32_t pc, int thumb);

INL int cond_pass(GBA *g, uint32_t c) {
    switch (c) {
    case 0: return g->Z;
    case 1: return !g->Z;
    case 2: return g->C;
    case 3: return !g->C;
    case 4: return g->N;
    case 5: return !g->N;
    case 6: return g->V;
    case 7: return !g->V;
    case 8: return g->C && !g->Z;
    case 9: return !g->C || g->Z;
    case 10: return g->N == g->V;
    case 11: return g->N != g->V;
    case 12: return !g->Z && (g->N == g->V);
    case 13: return g->Z || (g->N != g->V);
    default: return 1;
    }
}

INL uint32_t shift_imm(GBA *g, int type, uint32_t v, uint32_t amt, uint32_t *c) {
    switch (type) {
    case 0: if (amt == 0) return v; *c = (v >> (32 - amt)) & 1; return v << amt;
    case 1: if (amt == 0) { *c = v >> 31; return 0; } *c = (v >> (amt - 1)) & 1; return v >> amt;
    case 2: if (amt == 0) { *c = v >> 31; return (uint32_t)((int32_t)v >> 31); }
            *c = ((int32_t)v >> (amt - 1)) & 1; return (uint32_t)((int32_t)v >> amt);
    default: if (amt == 0) { uint32_t nc = v & 1; *c = nc; return (v >> 1) | (g->C << 31); }
            *c = (v >> (amt - 1)) & 1; return ROR32(v, amt);
    }
}
INL uint32_t shift_reg(GBA *g, int type, uint32_t v, uint32_t amt, uint32_t *c) {
    (void)g;
    if (amt == 0) return v;
    switch (type) {
    case 0: if (amt < 32) { *c = (v >> (32 - amt)) & 1; return v << amt; }
            if (amt == 32) { *c = v & 1; return 0; } *c = 0; return 0;
    case 1: if (amt < 32) { *c = (v >> (amt - 1)) & 1; return v >> amt; }
            if (amt == 32) { *c = v >> 31; return 0; } *c = 0; return 0;
    case 2: if (amt < 32) { *c = ((int32_t)v >> (amt - 1)) & 1; return (uint32_t)((int32_t)v >> amt); }
            *c = v >> 31; return (uint32_t)((int32_t)v >> 31);
    default: amt &= 31; if (amt == 0) { *c = v >> 31; return v; }
            *c = (v >> (amt - 1)) & 1; return ROR32(v, amt);
    }
}
INL uint32_t add_f(GBA *g, uint32_t a, uint32_t b, uint32_t cin, int s) {
    uint64_t r = (uint64_t)a + b + cin; uint32_t res = (uint32_t)r;
    if (s) { g->N = res >> 31; g->Z = (res == 0); g->C = (uint32_t)(r >> 32); g->V = ((~(a ^ b) & (a ^ res)) >> 31) & 1; }
    return res;
}
INL uint32_t sub_f(GBA *g, uint32_t a, uint32_t b, uint32_t cin, int s) {
    uint64_t r = (uint64_t)a + (uint32_t)(~b) + cin; uint32_t res = (uint32_t)r;
    if (s) { g->N = res >> 31; g->Z = (res == 0); g->C = (uint32_t)(r >> 32); g->V = (((a ^ b) & (a ^ res)) >> 31) & 1; }
    return res;
}
INL void set_nz(GBA *g, uint32_t v) { g->N = v >> 31; g->Z = (v == 0); }

/* write to PC in ARM state after a data op / load */
INL void arm_write_pc(GBA *g, uint32_t v) { g->r[15] = v & ~3u; }

/* -------- ARM -------- */
INL void arm_dp(GBA *g, uint32_t op, uint32_t pc) {
    int opc = (op >> 21) & 15, s = (op >> 20) & 1, rn = (op >> 16) & 15, rd = (op >> 12) & 15;
    uint32_t c = g->C, b, a;
    if ((op >> 25) & 1) {
        uint32_t v = op & 0xFF; int rot = ((op >> 8) & 15) * 2;
        b = rot ? ROR32(v, rot) : v;
        if (rot) c = b >> 31;
        a = (rn == 15) ? pc + 8 : g->r[rn];
    } else {
        int rm = op & 15, type = (op >> 5) & 3;
        if (op & 0x10) {
            int rs = (op >> 8) & 15;
            uint32_t m = (rm == 15) ? pc + 12 : g->r[rm];
            uint32_t amt = ((rs == 15) ? pc + 12 : g->r[rs]) & 0xFF;
            b = shift_reg(g, type, m, amt, &c);
            a = (rn == 15) ? pc + 12 : g->r[rn];
            g->cycles += 1;
        } else {
            uint32_t m = (rm == 15) ? pc + 8 : g->r[rm];
            b = shift_imm(g, type, m, (op >> 7) & 31, &c);
            a = (rn == 15) ? pc + 8 : g->r[rn];
        }
    }
    uint32_t res; int wr = 1, logical = 0;
    switch (opc) {
    case 0: res = a & b; logical = 1; break;
    case 1: res = a ^ b; logical = 1; break;
    case 2: res = sub_f(g, a, b, 1, s); break;
    case 3: res = sub_f(g, b, a, 1, s); break;
    case 4: res = add_f(g, a, b, 0, s); break;
    case 5: res = add_f(g, a, b, g->C, s); break;
    case 6: res = sub_f(g, a, b, g->C, s); break;
    case 7: res = sub_f(g, b, a, g->C, s); break;
    case 8: res = a & b; logical = 1; wr = 0; s = 1; break;
    case 9: res = a ^ b; logical = 1; wr = 0; s = 1; break;
    case 10: res = sub_f(g, a, b, 1, 1); wr = 0; break;
    case 11: res = add_f(g, a, b, 0, 1); wr = 0; break;
    case 12: res = a | b; logical = 1; break;
    case 13: res = b; logical = 1; break;
    case 14: res = a & ~b; logical = 1; break;
    default: res = ~b; logical = 1; break;
    }
    if (logical && s && rd != 15) { set_nz(g, res); g->C = c; }
    if (wr) {
        if (rd == 15) {
            if (s) { cpsr_set(g, g->spsr[g->mode & 15], 1); g->r[15] = res & (g->T ? ~1u : ~3u); }
            else arm_write_pc(g, res);
            g->cycles += 2;
        } else g->r[rd] = res;
    }
}

INL void arm_ldr_str(GBA *g, uint32_t op, uint32_t pc) {
    int rn = (op >> 16) & 15, rd = (op >> 12) & 15;
    int P = (op >> 24) & 1, U = (op >> 23) & 1, B = (op >> 22) & 1, W = (op >> 21) & 1, L = (op >> 20) & 1;
    uint32_t off;
    if ((op >> 25) & 1) {
        uint32_t c = g->C; int rm = op & 15;
        uint32_t m = (rm == 15) ? pc + 8 : g->r[rm];
        off = shift_imm(g, (op >> 5) & 3, m, (op >> 7) & 31, &c);
    } else off = op & 0xFFF;
    uint32_t base = (rn == 15) ? pc + 8 : g->r[rn];
    uint32_t addr = P ? (U ? base + off : base - off) : base;
    uint32_t wb = U ? base + off : base - off;
    if (L) {
        uint32_t v;
        if (B) v = rd8(g, addr);
        else { v = rd32(g, addr); int rot = (addr & 3) * 8; if (rot) v = ROR32(v, rot); }
        if ((!P || W) && rn != rd) g->r[rn] = wb;
        if (rd == 15) { arm_write_pc(g, v); g->cycles += 2; } else g->r[rd] = v;
        g->cycles += 1;
    } else {
        uint32_t v = (rd == 15) ? pc + 12 : g->r[rd];
        if (B) wr8(g, addr, v); else wr32(g, addr & ~3u, v);
        if (!P || W) g->r[rn] = wb;
    }
}

INL void arm_branch(GBA *g, uint32_t op, uint32_t pc) {
    if ((op >> 24) & 1) g->r[14] = pc + 4;
    g->r[15] = pc + 8 + (uint32_t)(((int32_t)(op << 8)) >> 6);
    g->cycles += 2;
}

INL void arm_mul(GBA *g, uint32_t op) {
    int rd = (op >> 16) & 15, rn = (op >> 12) & 15, rs = (op >> 8) & 15, rm = op & 15;
    uint32_t res = g->r[rm] * g->r[rs];
    if ((op >> 21) & 1) res += g->r[rn];
    g->r[rd] = res;
    if ((op >> 20) & 1) set_nz(g, res);
    g->cycles += 3;
}

INL void arm_exec(GBA *g, uint32_t op, uint32_t pc) {
    g->r[15] = pc + 4;
    g->cycles += 1;
    if (!cond_pass(g, op >> 28)) return;
    switch ((op >> 25) & 7) {
    case 0: case 1:
        if ((op & 0x0FC000F0) == 0x00000090) { arm_mul(g, op); return; }
        if (((op >> 25) & 7) == 1 || (op & 0x90) != 0x90) {
            /* data processing unless it's a psr/bx/swp pattern (S=0 for opc 8-11) */
            if (((op >> 23) & 3) == 2 && !((op >> 20) & 1)) { arm_misc(g, op, pc); return; }
            arm_dp(g, op, pc); return;
        }
        arm_misc(g, op, pc); return;
    case 2: case 3:
        if ((op & 0x0E000010) == 0x06000010) { arm_misc(g, op, pc); return; } /* undefined */
        arm_ldr_str(g, op, pc); return;
    case 4: arm_ldm_stm(g, op, pc); return;
    case 5: arm_branch(g, op, pc); return;
    default: arm_misc(g, op, pc); return;
    }
}

/* -------- Thumb -------- */
INL void thumb_alu(GBA *g, int opc, int rd, uint32_t b) {
    uint32_t a = g->r[rd], res, c = g->C; int wr = 1;
    switch (opc) {
    case 0: res = a & b; set_nz(g, res); break;
    case 1: res = a ^ b; set_nz(g, res); break;
    case 2: res = shift_reg(g, 0, a, b & 0xFF, &c); g->C = c; set_nz(g, res); g->cycles += 1; break;
    case 3: res = shift_reg(g, 1, a, b & 0xFF, &c); g->C = c; set_nz(g, res); g->cycles += 1; break;
    case 4: res = shift_reg(g, 2, a, b & 0xFF, &c); g->C = c; set_nz(g, res); g->cycles += 1; break;
    case 5: res = add_f(g, a, b, g->C, 1); break;
    case 6: res = sub_f(g, a, b, g->C, 1); break;
    case 7: res = shift_reg(g, 3, a, b & 0xFF, &c); g->C = c; set_nz(g, res); g->cycles += 1; break;
    case 8: res = a & b; set_nz(g, res); wr = 0; break;
    case 9: res = sub_f(g, 0, b, 1, 1); break;
    case 10: res = sub_f(g, a, b, 1, 1); wr = 0; break;
    case 11: res = add_f(g, a, b, 0, 1); wr = 0; break;
    case 12: res = a | b; set_nz(g, res); break;
    case 13: res = a * b; set_nz(g, res); g->cycles += 3; break;
    case 14: res = a & ~b; set_nz(g, res); break;
    default: res = ~b; set_nz(g, res); break;
    }
    if (wr) g->r[rd] = res;
}

INL void thumb_exec(GBA *g, uint32_t op, uint32_t pc) {
    g->r[15] = pc + 2;
    g->cycles += 1;
    uint32_t c;
    switch (op >> 11) {
    case 0: case 1: case 2: { /* shift by imm: LSL LSR ASR */
        c = g->C;
        uint32_t v = shift_imm(g, op >> 11, g->r[(op >> 3) & 7], (op >> 6) & 31, &c);
        g->r[op & 7] = v; g->C = c; set_nz(g, v); return; }
    case 3: { /* add/sub */
        uint32_t rs = g->r[(op >> 3) & 7];
        uint32_t b = ((op >> 10) & 1) ? ((op >> 6) & 7) : g->r[(op >> 6) & 7];
        g->r[op & 7] = ((op >> 9) & 1) ? sub_f(g, rs, b, 1, 1) : add_f(g, rs, b, 0, 1); return; }
    case 4: g->r[(op >> 8) & 7] = op & 0xFF; set_nz(g, op & 0xFF); return;
    case 5: sub_f(g, g->r[(op >> 8) & 7], op & 0xFF, 1, 1); return;
    case 6: { int rd = (op >> 8) & 7; g->r[rd] = add_f(g, g->r[rd], op & 0xFF, 0, 1); return; }
    case 7: { int rd = (op >> 8) & 7; g->r[rd] = sub_f(g, g->r[rd], op & 0xFF, 1, 1); return; }
    case 8: /* 01000: alu or hi-reg */
        if (op & 0x400) { thumb_misc(g, op, pc); return; }
        thumb_alu(g, (op >> 6) & 15, op & 7, g->r[(op >> 3) & 7]); return;
    case 9: { /* ldr pc-rel */
        uint32_t addr = ((pc + 4) & ~3u) + ((op & 0xFF) << 2);
        g->r[(op >> 8) & 7] = rd32(g, addr); g->cycles += 1; return; }
    case 10: case 11: { /* ld/st reg offset */
        uint32_t addr = g->r[(op >> 3) & 7] + g->r[(op >> 6) & 7]; int rd = op & 7;
        if (!(op & 0x200)) {
            switch ((op >> 10) & 3) {
            case 0: wr32(g, addr & ~3u, g->r[rd]); break;
            case 1: wr8(g, addr, g->r[rd]); break;
            case 2: { uint32_t v = rd32(g, addr); int rot = (addr & 3) * 8; g->r[rd] = rot ? ROR32(v, rot) : v; g->cycles += 1; break; }
            default: g->r[rd] = rd8(g, addr); g->cycles += 1; break;
            }
        } else {
            switch ((op >> 10) & 3) {
            case 0: wr16(g, addr & ~1u, g->r[rd]); break;
            case 1: g->r[rd] = (uint32_t)(int32_t)(int8_t)rd8(g, addr); g->cycles += 1; break;
            case 2: { uint32_t v = rd16(g, addr); if (addr & 1) v = ROR32(v, 8); g->r[rd] = v; g->cycles += 1; break; }
            default: if (addr & 1) g->r[rd] = (uint32_t)(int32_t)(int8_t)rd8(g, addr);
                     else g->r[rd] = (uint32_t)(int32_t)(int16_t)rd16(g, addr);
                     g->cycles += 1; break;
            }
        }
        return; }
    case 12: case 13: case 14: case 15: { /* ld/st imm5 word/byte */
        int B = (op >> 12) & 1, L = (op >> 11) & 1; int imm = (op >> 6) & 31; int rd = op & 7;
        uint32_t base = g->r[(op >> 3) & 7];
        if (!B) {
            uint32_t addr = base + imm * 4;
            if (L) { uint32_t v = rd32(g, addr); int rot = (addr & 3) * 8; g->r[rd] = rot ? ROR32(v, rot) : v; g->cycles += 1; }
            else wr32(g, addr & ~3u, g->r[rd]);
        } else {
            uint32_t addr = base + imm;
            if (L) { g->r[rd] = rd8(g, addr); g->cycles += 1; } else wr8(g, addr, g->r[rd]);
        }
        return; }
    case 16: case 17: { /* ldrh/strh imm */
        uint32_t addr = g->r[(op >> 3) & 7] + ((op >> 6) & 31) * 2; int rd = op & 7;
        if (op & 0x800) { uint32_t v = rd16(g, addr); if (addr & 1) v = ROR32(v, 8); g->r[rd] = v; g->cycles += 1; }
        else wr16(g, addr & ~1u, g->r[rd]);
        return; }
    case 18: case 19: { /* sp-relative */
        uint32_t addr = g->r[13] + ((op & 0xFF) << 2); int rd = (op >> 8) & 7;
        if (op & 0x800) { uint32_t v = rd32(g, addr); int rot = (addr & 3) * 8; g->r[rd] = rot ? ROR32(v, rot) : v; g->cycles += 1; }
        else wr32(g, addr & ~3u, g->r[rd]);
        return; }
    case 20: case 21: { /* add rd, pc/sp, imm */
        uint32_t base = (op & 0x800) ? g->r[13] : (((pc + 4) & ~3u));
        g->r[(op >> 8) & 7] = base + ((op & 0xFF) << 2); return; }
    case 22: case 23: /* misc: add sp / push pop */
        if ((op & 0xFF00) == 0xB000) {
            uint32_t imm = (op & 0x7F) << 2;
            g->r[13] = (op & 0x80) ? g->r[13] - imm : g->r[13] + imm; return;
        }
        thumb_push_pop(g, op, pc); return;
    case 24: case 25: thumb_ldm_stm(g, op, pc); return;
    case 26: case 27: {
        uint32_t cc = (op >> 8) & 15;
        if (cc == 15) { thumb_misc(g, op, pc); return; }
        if (cond_pass(g, cc)) { g->r[15] = pc + 4 + (uint32_t)((int32_t)(int8_t)(op & 0xFF) * 2); g->cycles += 2; }
        return; }
    case 28: g->r[15] = pc + 4 + (uint32_t)(((int32_t)(op << 21)) >> 20); g->cycles += 2; return;
    default: thumb_misc(g, op, pc); return; /* 29: undefined(BLX), 30/31: BL halves */
    }
}
#endif
