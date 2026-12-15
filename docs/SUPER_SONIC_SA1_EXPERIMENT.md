# Experimental Super Sonic hook — Sonic Advance 1

This is a first runtime-side experiment for the supplied `sa3wide` emulator build. It is restricted to ROMs identified as Sonic Advance 1 (`ws_game == 1`). It does not patch or redistribute ROM data.

## What is implemented in this checkpoint

- Adds a fifth F1 menu option, `SUPER SONIC (SA1)`.
- F1 option now arms/disarms the gameplay trigger; it no longer activates the form immediately.
- With the option armed, activation requires at least 50 rings and an unambiguous player candidate in `MOVESTATE_IN_AIR` (`moveState & 0x02`). Only a fresh A/jump-button press while airborne activates the form. The first press is the normal ground jump; release it and press A again in midair to request transformation. B is not used for activation in the current temporary control scheme.
- Applies a temporary bright-gold replacement to blue-dominant entries in the most-used visible OBJ palette bank, attempting to target Sonic without replacing sprites.
- Drains one ring every 60 emulator frames and turns the experimental state off at zero rings.
- Adds a 25-frame transformation hold state: player world position and the SA1 `qSpeedAirX`, `qSpeedAirY`, and `qSpeedGround` values are restored for transform frames 1–24, then normal motion is released on frame 25. The supplied top-row sprite sheet has been split into 12 numbered PNG frames (two-frame timing per frame) under `assets/super_sonic_transform/`.
- Restores changed palette entries before the next emulated frame and when the state is turned off.
- The ring/palette/timer helper has a standalone unit test.

## Important limitations — not yet a gameplay-complete transformation

- The 12 extracted PNG frames are assets only in this checkpoint: the runtime does **not yet render them over Sonic** because the live OAM/player-sprite tile ownership has not been verified. Thus the 25-frame position hold is implemented, but the visible 12-frame animation still needs the sprite-rendering integration. The hold restores the player world position but does not yet freeze velocity/internal movement state, so it is a first testable approximation rather than a verified full stop.
- This checkpoint does **not yet** set the game's actual invincibility and speed-shoes timers/flags. We have not verified their live SA1 RAM locations or object/player state from in-level gameplay, so writing guessed addresses would risk corrupting gameplay.
- The activation trigger now checks the source-derived airborne bit and fresh B-button key edge, but the player scan remains heuristic. Real-gameplay confirmation of the player candidate and controller behavior is still required. Pit/crush death flags and the seven-Emerald unlock remain outstanding.
- The palette-bank heuristic is provisional. It can select another blue-heavy sprite bank in scenes with multiple objects; verify in real gameplay before treating it as final.
- The F1 SDL frontend could not be built or run in this environment because SDL2 development headers/tools are not installed. The runtime helper unit test and headless SA1 boot smoke test passed; neither proves the visual palette hook in the SDL window.
- The archive's existing `make headless` target refers to `runtime/mgba_state.c`, which is absent from the supplied archive. A temporary local stub was used only for the smoke test and is not part of the deliverable.

## F1 usage

In Sonic Advance 1, open F1, select `SUPER SONIC (SA1)`, and press Enter to arm the trigger. With 50 or more rings, press X/Space to jump, release it, then press X/Space again while still airborne. Z/B does not activate the form. The form should activate only on a fresh button press. Select the F1 option again to disarm it and clear the form. A press rejected for insufficient rings must be released before a later press can trigger. The `UNLIMITED RINGS` cheat conflicts with the drain by refilling rings every frame, so leave that option off when testing the timer.

## Follow-up: source-layout locator and gameplay effect hook

The follow-up now adds a conservative EWRAM scan using SA1 `Player` layout fields (`qWorldX/Y`, `moveState`, `playerID`, `charState`, `character`, `itemEffect`, and `spriteTask`). It returns a base only when exactly one candidate matches the constraints; if multiple candidates match, it refuses to write. While Super Sonic is active, a unique candidate receives `itemEffect |= 0x02 | 0x04` and both 20-second timers are refreshed. Manual F1 deactivation and ring depletion clear those two bits/timers while preserving unrelated item-effect bits.

This scan is still a heuristic, not a verified symbol address: synthetic tests validate uniqueness/fail-closed behavior, but no live in-level capture has yet proved that the retail SA1 `gPlayer` structure is uniquely found. Do not treat this as final gameplay verification.

## Still outstanding

- Suppression of the invincibility and speed-up music requests is not implemented yet.
- Preventing the game's invincibility sparkle task from being created is not implemented yet.
- The airborne jump-button second-press activation route is implemented in this checkpoint; live-gameplay verification, death/crush/pit cleanup, and seven-Emerald bonus access remain outstanding.
- SDL frontend build is still blocked here by missing `sdl2-config`/SDL2 development headers. Core runtime sources compile and focused tests pass, but this does not establish a playable release.


### v6 trigger test setup
The frontend now starts with the SA1 Super Sonic toggle armed to remove an easy-to-miss setup prerequisite during testing. Pressing F1 still allows the toggle to be changed. The keyboard mapping is X/Space = GBA A and Z = GBA B. This is a diagnostic/testing convenience, not evidence that the heuristic player locator has been validated against live gameplay.


### v7 transformation motion/death handling

- The 25-frame transform now preserves the SA1 player world position and all three documented movement-speed fields (`qSpeedAirX`, `qSpeedAirY`, `qSpeedGround`) on frames 1–24. This prevents normal midair velocity from carrying Sonic away during the pose hold while allowing the rest of the game to continue updating. Movement resumes on frame 25.
- If the located player's `moveState` contains the source-defined `MOVESTATE_DEAD` (`0x80`) bit, Super mode, its timers/effect bits, and the gold palette are cleared. This is death-flag cleanup, not a verified test of every pit, drowning, or crushing path.
- The unit test now checks position and velocity restoration. Tests use synthetic player data and do not validate the heuristic player locator against a live ROM.

### v9 palette pulse regression fix

- Palette application now snapshots the original blue entries once and animates the replacement colors from that saved mask. Previously, the first gold write meant later frames no longer recognized those entries as blue, so the two-color pulse could stop after its first application.
- Added a regression assertion that advances the pulse across the phase boundary and confirms the displayed color changes while remaining distinct from the original blue. Palette restore still returns the original saved entry.
- This does not resolve the larger limitation: the chosen OBJ palette bank remains heuristic and may affect other sprites sharing that palette. The transformation PNG frames are still not drawn over Sonic; music/sparkle hooks and full live gameplay verification remain outstanding.


## v10 trigger diagnosis
A fresh activation-button press now emits a one-line diagnostic to stderr containing the ring count and player-locator result; when a candidate exists it includes the observed `moveState` and airborne-bit result. This is intended to diagnose the first failed live trigger before changing the locator or input handling. It does not claim that live activation is fixed.

### v11 locator-stage diagnostics

The live v10 report confirmed that the previous B rising-edge input was detected but the EWRAM Player scan returns no unique candidate. v11 reports counts after each filter stage (`id/char`, `coords/move`, `effects`, `task`, `final`) on a fresh B press. This does not change activation safety or assume a player address; it identifies which heuristic predicate excludes the real structure. The SA1 decomp `Player` layout supplies offsets, but not the absolute runtime address in this emulator/ROM combination. Use the stage counts to guide replacing the scan with a verified address or better source-grounded discovery method.

## v12 candidate detail diagnostics

The broad EWRAM locator remains intentionally fail-closed when multiple candidate structures survive. v12 prints each surviving candidate's base address and the values at the currently assumed Player offsets (world X/Y, move state, player ID, character state, character, item effect, sprite task, and item timers). This is evidence collection only; it does not select a candidate or write game state. Use the values to correlate likely player coordinates and task pointer against live gameplay before hard-coding or deriving a game-specific reference.


## v13: stronger runtime player-candidate validation

v13 now checks the source-documented SA1 `Player.spriteInfoBody` pointer at offset `0x64` and the optional `spriteInfoLimbs` pointer at `0x68` after validating `spriteTask` at `0x60`. It also bounds the source Q24.8 world-coordinate fields and prints raw plus pixel-converted coordinates, allowing the scan to reject many false positives without requiring the user to hand-identify arbitrary memory. Ambiguous candidates still fail closed; this is not a claim that live activation is verified. Effect fields are named explicitly: `timerInvulnerability` is at `0x1C`, `timerInvincibility` at `0x1E`, and `timerSpeedup` at `0x20`.

## v14: scan both GBA RAM banks and source callback audit

- The locator now scans both EWRAM (`0x02000000`) and IWRAM (`0x03000000`), and all candidate reads/writes use the candidate's actual memory bank. This addresses a major blind spot: the decomp declares `gPlayer` as a global and the prior EWRAM-only scan could miss a player structure located in IWRAM.
- Added a synthetic IWRAM-only player-layout regression test; it passes alongside the existing activation, palette, ring-drain, and transform timing tests.
- Static source inspection found `CreatePlayer()` installs `Task_8049898` only for `IS_EXTRA_STAGE(levelId)`. That callback is the special-stage Super Sonic controller and expects a `MaybeSuperSonic` task payload (`0x8C` bytes) with position history. Normal stages instead install `Task_PlayerMain` with a smaller task payload. Therefore redirecting a normal player's task to `Task_8049898` is not a safe shortcut; this experiment still needs a normal-stage activation hook.
- `make test-super-sonic` passes. The SDL build could not be attempted in this environment because `sdl2-config` is unavailable. No live-ROM activation is claimed verified.


## v16 activation-input update

For the temporary control scheme, activation now uses the normal jump button: press A (keyboard X/Space) to jump, release it, then press A a second time while airborne. This follows Sonic 2 Mobile's approach of routing Super transformation through the normal jump/ability handler, while keeping the SA1-specific 50-ring and airborne gates. B/Z is no longer the activation input. This remains an experimental RAM-hook implementation and requires live-game testing.


### v17 — F1 and player lookup follow-up

- F1 key repeat is ignored so holding Enter/X/Z/left/right cannot toggle a setting repeatedly.
- The Super Sonic row now displays `N/A` when the detected ROM is not Sonic Advance, instead of looking like an ordinary OFF state. On Sonic Advance it shows the actual armed state.
- Player lookup first validates the decompilation-derived SA1 global `gPlayer` location (`0x03005A20`) before attempting the legacy RAM scan. This is intended to prevent unrelated task data from making the player locator ambiguous.
- The current experimental trigger remains X/Space (GBA A): jump, release, then press again while airborne with at least 50 rings. Unit tests pass; live ROM activation and the full SDL frontend build remain unverified.

### v18 — render-time palette and music-trigger separation (2026-10-16)

- Moved the gold pulse from writes to live OBJ palette RAM into the PPU's OBJ palette lookup. This avoids the old frontend timing bug where the source palette was restored immediately before `gba_run_frame()` and the gold was only written after that frame had already rendered.
- The runtime still chooses the target OBJ palette bank heuristically from visible OAM and blue-dominant palette entries. This can still affect another object sharing that bank; the real-game result needs confirmation.
- Super invulnerability now uses the SA1 `timerInvulnerability` field at player offset `0x1C`, which collision code checks, without setting the `INVINCIBILITY` item-effect bit. The SA1 music manager uses that bit to request the invincibility song. Speed-up remains enabled through the `SPEED_UP` effect bit.
- Added tests proving the PPU color lookup returns alternating gold colors without mutating palette RAM, and the Super effect setup does not set the invincibility-song trigger bit.
- The transformation PNGs remain assets only: OAM-aware replacement/rendering is **not implemented in v18**. Speed-up tempo and invincibility-song behavior must still be checked in live gameplay; the unit test cannot prove music behavior. Full SDL build and live-game verification were not available in this environment.


## v22 B-button activation update

The active trigger is now a fresh B/Z press while airborne and with 50+ rings. The previous A/X/Space trigger is disabled; normal jumping remains on A/X/Space. The B input is edge-detected so a held button cannot repeatedly activate.

## v27 collision protection correction

SA1 shared collision routines include checks of `timerInvincibility > 0 || timerInvulnerability > 0`, while other paths inspect `itemEffect & PLAYER_ITEM_EFFECT__INVINCIBILITY`. Earlier prototype code zeroed `timerInvulnerability` to reduce flicker; that created an avoidable gap for paths that did not use the item-effect bit. v27 keeps both timer fields at `0xFFFF` and retains itemEffect `0x02`, with speed-up at `0x04`. This is source-informed and unit-tested, but spikes/projectiles/boss collision still require live gameplay verification. The visual flicker/sparkle suppression must be implemented independently in rendering; this change does not claim to solve it.
