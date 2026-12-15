# v42 — Apply Super audio guards at the shared CPU dispatch boundary

## Why v41 could still miss the music

The prior song-start, tempo and rendering guards were checked from `cpu_step()`. The runtime dispatches a ROM PC through `rec_run()` whenever `rec_is_code()` reports generated code, bypassing `cpu_step()` for that dispatch. In builds with generated/recompiled code, an M4A call could therefore evade the interpreter-only hook even though the ROM addresses and signatures were correct.

## Changes

- Added the stop-trampoline, audio and render guard checks at the shared dispatch boundary in `gba_run_frame()`, before choosing generated-code or interpreter execution.
- Kept the `cpu_step()` checks as a fallback for code reached while the interpreter is running.
- Normalize the PC by clearing its Thumb tag before comparing the M4A entry address.
- The existing signature guards, song ID 28, stop trampoline, tempo normalization and pending request-byte clear remain unchanged.
- No player invincibility flags/timers, contact-destroy behavior, speed effect or collision state are cleared to achieve silence.

## Verification

- `make test-super-sonic`: passed, including audio hook signature/scoping, Thumb-tagged PC normalization, stop trampoline context restoration, request-byte clear, and render interception tests.
- `make test-cheats`: passed.
- `runtime/gba.c`, `runtime/cpu.c` and `runtime/super_sonic.c` compile individually with the system C compiler.
- The supplied Europe-ROM M4A entry signatures were previously checked against the ROM and remain guarded at runtime.
- Live audio playback has not been verified here: SDL2 is unavailable in this environment. This is a dispatch-path correction intended to make the guards apply to both interpreter and generated-code dispatch, not a claim of confirmed in-game success.
