/* Synthetic speed benchmark (no ROM needed).  make bench
 *   ./bench_ppu 0 200   renders 200 frames of a busy 426x240 scene (3 BG layers + 128 sprites) and prints ms/frame + a framebuffer hash
 *   ./bench_ppu 1 300   interpreter speed on a tight ARM loop (Super hooks idle)
 *   ./bench_ppu 2 300   same with the Super hooks armed
 * The framebuffer hash must not change when only speed work is done; ms/frame should stay far below 16.7. */
#include "gba.h"
#include <time.h>
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec*1e-9; }
static GBA g;
static uint32_t csum(GBA*g){ uint32_t h=2166136261u; for(int i=0;i<g->screen_w*g->screen_h;i++){h^=g->fb[i];h*=16777619u;} return h; }
int main(int argc,char**argv){
  int mode = argc>1?atoi(argv[1]):0;
  static uint8_t rom[0x2000]; 
  uint32_t code[] = { 0xE2800001, 0xE2811001, 0xE5C02000, 0xEAFFFFFB }; /* add r0; add r1; strb to r0? (r0 small -> bus) ; b */
  /* safer: pure ALU loop */
  uint32_t alu[] = { 0xE2800001, 0xE2811001, 0xE0822001, 0xEAFFFFFB };
  memcpy(rom, alu, sizeof alu); (void)code;
  gba_init(&g, rom, sizeof rom);
  g.ws_extra=93; g.ws_extra_y=40; g.screen_w=426; g.screen_h=240;
  if(mode==0){ /* PPU bench */
    uint16_t dc = 0 | 0x100|0x200|0x400|0x1000|0x40; memcpy(g.io, &dc, 2);
    uint16_t cnt[3]={ (1<<8)|(0<<2)|3, (2<<8)|(0<<2)|2, (3<<8)|(0<<2)|1 }; memcpy(g.io+IO_BG0CNT,cnt,6);
    srand(1); for(int i=0;i<0x10000;i++) g.vram[i]=rand(); for(int i=0;i<0x400;i++) g.pram[i]=rand();
    for(int n=0;n<128;n++){ uint16_t a0=(n*7)%160 | 0, a1=((n*13)%400)|(2<<14), a2=n*16; memcpy(g.oam+n*8,&a0,2);memcpy(g.oam+n*8+2,&a1,2);memcpy(g.oam+n*8+4,&a2,2);} 
    g.ws_act=1; g.ws_x0=93; g.ws_y0=40;
    int F=atoi(argv[2]); double t=now();
    g.frame_count=1000; for(int f=0;f<F;f++){ g.frame_count++; for(int l=-40;l<200;l++) ppu_render_line(&g,l); }
    double e=now()-t; printf("ppu: %d frames %.3fs -> %.2f ms/frame  csum=%08x\n",F,e,e*1000/F,csum(&g));
  } else { /* CPU bench */
    int F=atoi(argv[2]); if(mode==2){ g.super_game=1; g.super_sonic_active=1; }
    double t=now(); for(int f=0;f<F;f++) gba_run_frame(&g);
    double e=now()-t; printf("cpu(mode %d): %d frames %.3fs -> %.2f ms/frame, %.1f Minsn/s\n",mode,F,e,e*1000/F,g.insn_count/e/1e6);
  }
}
