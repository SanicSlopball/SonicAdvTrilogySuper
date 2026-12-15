#ifndef REC_SUPPORT_H
#define REC_SUPPORT_H
#include "cpu_exec.h"
#define CHK(t) do { if (__builtin_expect(g->cycles >= g->next_event, 0)) { g->r[15] = (t); return 1; } } while (0)
#define EXIT(t) do { g->r[15] = (t); return 1; } while (0)
void arm_exec_ni(GBA *g, uint32_t op, uint32_t pc);
void thumb_exec_ni(GBA *g, uint32_t op, uint32_t pc);
uint32_t ldr_w(GBA *g, uint32_t a);
uint32_t ldr_h(GBA *g, uint32_t a);
void str_w(GBA *g, uint32_t a, uint32_t v);
#endif
