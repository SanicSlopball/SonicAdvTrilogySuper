# Interpreter build of the widescreen runtime (Sonic Advance 3 original + SP hack, and Sonic Advance).
# Windows (MSYS2 MINGW64):  pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-SDL2 make   then:  make
CC      ?= gcc
CFLAGS  ?= -O2 -w -Iruntime -DHAVE_APU
SDL_CFLAGS := $(shell sdl2-config --cflags)
SDL_LIBS   := $(shell sdl2-config --libs)
SRC := runtime/gba.c runtime/cpu.c runtime/mem.c runtime/bios.c runtime/ppu.c runtime/apu.c runtime/widescreen.c runtime/cheats.c runtime/super_sonic.c runtime/launcher.c runtime/controls.c runtime/stubs.c runtime/bgprog.c
ifeq ($(OS),Windows_NT)
  EXE := sa3wide.exe
else
  EXE := sa3wide
endif
$(EXE): $(SRC) runtime/main_sdl.c
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -o $@ runtime/main_sdl.c $(SRC) $(SDL_LIBS) -lm
headless: $(SRC) runtime/main_headless.c
	$(CC) $(CFLAGS) -o sa3headless runtime/main_headless.c runtime/mgba_state.c $(SRC) -lm
clean:
	rm -f sa3wide sa3wide.exe sa3headless bench_ppu
.PHONY: clean headless

test-super-sonic:
	$(CC) -O2 -Iruntime -o /tmp/sa1-super-test tests/test_super_sonic.c runtime/super_sonic.c
	/tmp/sa1-super-test
.PHONY: test-super-sonic


test-cheats:
	$(CC) -O2 -Iruntime -o /tmp/sa1-cheats-test tests/test_cheats.c runtime/cheats.c
	/tmp/sa1-cheats-test
.PHONY: test-cheats

test-controls:
	$(CC) -O2 -Iruntime -o /tmp/controls-test tests/test_controls.c runtime/controls.c runtime/launcher.c
	/tmp/controls-test /tmp/controls.ppm
.PHONY: test-controls

test-launcher:
	$(CC) -O2 -Iruntime -o /tmp/launcher-test tests/test_launcher.c runtime/launcher.c
	/tmp/launcher-test /tmp/launcher.ppm
.PHONY: test-launcher

# Syntax-only check of the SDL frontend using a declarations-only stub (for machines without SDL2 installed).
check-sdl-syntax:
	$(CC) $(CFLAGS) -Itests/sdl_stub -fsyntax-only runtime/main_sdl.c
.PHONY: check-sdl-syntax

# Synthetic speed benchmark (see tools/bench_ppu.c): guards against per-sprite / per-scanline / per-instruction overhead creeping back in.
bench: $(SRC) tools/bench_ppu.c
	$(CC) $(CFLAGS) -o bench_ppu tools/bench_ppu.c $(SRC) -lm
	./bench_ppu 0 200
	./bench_ppu 1 300
	./bench_ppu 2 300
.PHONY: bench

# Windows exe cross-built on Linux (MinGW-w64): make win SDL2_WIN_INC=<SDL2 headers dir> SDL2_DLL=<path to SDL2.dll>
SDL2_WIN_INC ?= /usr/x86_64-w64-mingw32/include/SDL2
SDL2_DLL ?= SDL2.dll
win: $(SRC) runtime/main_sdl.c
	x86_64-w64-mingw32-gcc -O2 -w -Iruntime -DHAVE_APU -DSDL_MAIN_HANDLED -I$(SDL2_WIN_INC) -mwindows -s -o sa3wide.exe runtime/main_sdl.c $(SRC) $(SDL2_DLL) -lm -static-libgcc
.PHONY: win
