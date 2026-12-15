# Build 36 — Audio/tempo trace checkpoint

This checkpoint adds an opt-in runtime trace to identify the ROM instruction sites that read the active player's `itemEffect` byte while Super is active. Launch with `--trace-super-audio`; each unique read PC is logged once, and the hit counts are printed at exit.

The trace is deliberately observational. It does not clear `itemEffect & 0x02` (required for invincibility/contact-destroy behavior), does not clear `itemEffect & 0x04` (the existing speed effect), and does not alter timers, movement, audio sample rate, or song state.

Why this checkpoint is diagnostic rather than claiming the audio bug fixed: the current runtime loads an original ROM and executes its code, so the sound request/tempo logic must be identified at actual ROM PCs before a scoped patch can be made safely. Guessing a global address or changing the emulator sample rate would risk corrupting gameplay or slowing all sound. The SDL2 frontend cannot be launched in this environment because `sdl2-config` is unavailable; collect the trace from a local SDL2 build while Super is active, then the highest-value call sites can be disassembled and patched.

Tests: `make test-super-sonic` includes a regression check that tracing only records reads overlapping the player `itemEffect` byte; `make test-cheats` remains passing.
