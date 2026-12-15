#include "gba.h"
#ifndef HAVE_REC
int rec_is_code(uint32_t pc, uint32_t thumb) { (void)pc; (void)thumb; return 0; }
void rec_run(GBA *g) { (void)g; }
#endif
#ifndef HAVE_APU
void apu_fifo_pop(GBA *g, int ch) { (void)ch; (void)g; }
void apu_step(GBA *g, uint64_t d) { (void)g; (void)d; }
void apu_reg_write(GBA *g, uint32_t o, uint32_t v, int s) { (void)g; (void)o; (void)v; (void)s; }
#endif
