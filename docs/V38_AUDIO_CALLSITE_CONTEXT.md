# Build 38 — Audio call-site context trace

This checkpoint improves the existing opt-in `--trace-super-audio` diagnostic. For each unique instruction site that reads the active player's `itemEffect` byte while the mod's own Super state is active, it now records the link register and selected CPU registers, plus the raw ROM bytes surrounding that instruction. This gives us the evidence needed to decode the actual ROM's call paths without assuming that the decompilation's documented ROM revision matches the user's ROM.

The trace does not modify the player's `itemEffect`, audio registers, sound-driver state, tempo, movement, or Super activation. In particular, it preserves the working invincibility/contact-destroy behavior. It does not use the decompilation's final-boss-only Super Sonic implementation as a state signal.

## Why this is the next safe step

The prior trace identified reads at `0x08008350`, `0x08044D28`, `0x0804565E`, `0x0804568A`, `0x080456B2`, `0x080456D6`, `0x0803CA30`, `0x0803CB9C`, and `0x0803CA02`, but did not include sound-register writer PCs. Register-level sound writes are downstream effects and did not reveal which software request changed music or tempo. The next trace adds enough instruction context to map those reads to the actual runtime ROM and then choose a narrow suppression point rather than globally muting audio or clearing the effect bits.

## Known decompilation leads (reference only)

The source has two invincibility-song start paths in `src/game/shared/stage/music_manager.c` and applies the speed-up tempo multiplier from both the speed-up monitor and shared music manager. These are useful conceptual leads only; the mod's actual runtime patch must be based on the mod's `super_sonic_active` state and verified against the ROM that is actually being run.

## Verification

Unit tests cover trace de-duplication and ensure the trace remains observational. A live run using the user's ROM is still required before implementing a ROM-PC-specific audio patch.
