# Sonic Advance 2 and Sonic Advance 3 — Super feature port plan

## Guiding rule learned from Advance 1

Keep the mod's Super state independent from the game's ordinary power-up flags. Use the game's real collision-protection fields for invulnerability/contact-destroy, but gate music separately. Never clear the invincibility gameplay bit just to silence the invincibility song; never assume a music-start hook also stops a song already playing.

## Reusable design from Advance 1

1. **Independent state machine:** `inactive -> transforming -> active -> deactivating`. Track the mod's state separately from native boss/cutscene Super states.
2. **Gameplay effect adapter:** each game's own player structure and collision paths determine which flags/timers must be kept alive. Preserve existing shields and unrelated power-ups on exit.
3. **Music gate has three layers:** clear the game's pending invincibility-music request, block all invincibility-song start routes while Super is active, and stop the song once on Super activation if it was already playing. Normalize any Speed Shoes tempo request without removing Speed Shoes physics.
4. **Presentation is separate:** player palette cycling and transformation/running sprites should be character-scoped and must not modify collision geometry or unrelated sprite palettes. Restore original palette/sprite state on every exit path.
5. **Lifecycle:** ring drain, zero-ring reversion, death/drowning, stage transitions, boss/goal exits, and cheat disable must all converge on one cleanup path.
6. **ROM/build safety:** every address hook needs the target ROM revision/hash, instruction signature, a fail-closed mismatch path, unit tests, and an actual gameplay check before it is called complete.

## Advance 2 — first port target

The `sa2-main` decompilation archive is available and includes the shared stage/player and music-manager code with `GAME_SA2` branches. Initial source findings:

- `PLAYER_ITEM_EFFECT__INVINCIBILITY` is `0x02`, and `PLAYER_ITEM_EFFECT__SPEED_UP` is `0x04`.
- The shared player definition lists `timerInvulnerability` at `+0x1C`, `timerInvincibility` at `+0x1E`, and `itemEffect` at `+0x26` for the common layout; validate the actual SA2 build/ROM before applying offsets to the runtime.
- SA2's `MUS_INVINCIBILITY` is song **29**, not SA1's 28.
- The SA2 music manager has both a pending-request path (`gMusicManagerState.unk2`) and a direct `itemEffect & INVINCIBILITY` path, so it needs the same layered music gate learned in SA1. Its tempo manager also reapplies Speed Shoes tempo.

Use source to map ring access, player/partner identity, animation/palette path, and the actual ROM-specific music entry points before writing hooks.

### Planned phases

- **A2-1: Baseline map.** Record exact ROM region/revision/hash. Locate player state, character/partner model, ring count, `itemEffect`, signed protection timers, speed timer, music-manager state, and song ID for invincibility. Identify all song-start and tempo paths, including monitor and manager routes.
- **A2-2: Read-only tracing.** Build a runtime trace for player pointer/fields, song-manager request bytes, song start/stop calls, and palette ownership. Do not patch gameplay yet.
- **A2-3: Minimal feature slice.** Add independent Super activation/deactivation and the invincibility effect using verified fields; test all playable characters and partner behavior. Keep collision boxes unchanged.
- **A2-4: Music and speed.** Implement request clearing, start suppression, one-shot stop, and tempo normalization with ROM signatures. Verify starting Super while invincibility music is already playing, collecting an invincibility monitor during Super, and exiting Super without a stuck request.
- **A2-5: Presentation and lifecycle.** Add palette flash and transformation only after the correct player sprite/palette path is traced. Test slopes, loops, water, damage, rings reaching zero, death, stage change, and boss/goal clear.

## Advance 3 — separate discovery track

The `sa3-main` decompilation archive is now staged at `/mnt/data/research/sa3-main.zip` and extracted for source inspection at `/tmp/sa3scan/sa3-main`. A matching SA3 ROM revision still needs to be supplied/identified before runtime addresses can be validated. Never carry SA1/SA2 RAM addresses or M4A hook addresses over to SA3.

Initial source findings:

- SA3 uses `PLAYER_ITEM_EFFECT__INVINCIBILITY = 0x02` and `PLAYER_ITEM_EFFECT__SPEED_UP = 0x04`, but its music manager's invincibility decision is based on `framesInvincible`, not the item-effect bit.
- `Player.framesInvulnerable` is at `+0x4A`, `Player.framesInvincible` at `+0x4C`, and `timerSpeedup` follows at `+0x5E` in the shared SA3 player structure.
- SA3's `MUS_INVINCIBILITY` is song **0x49**. Its music manager has both a pending `gMusicManagerState.unk2` request path and a `framesInvincible`-driven path. Therefore an SA3 port must gate both, stop any already-playing song once on activation, and preserve `framesInvincible` for the intended protection behavior.

### Planned phases

- **A3-1: Establish revision and source coverage.** Hash the ROM and identify whether a matching decompilation exists. Document the source/ROM correspondence before relying on symbols.
- **A3-2: Discover player and audio state.** Trace player structures, per-character identity, invincibility flags/timers, Speed Shoes, ring count, music request fields, M4A start/stop, tempo-control calls, and current song state.
- **A3-3: Implement gameplay independently.** Use SA3-specific offsets and lifecycle rules; preserve any native SA3-specific Super/boss behavior and avoid globally overriding shared player code.
- **A3-4: Port presentation.** Locate SA3-native palette and transformation assets/animation tables. Scope changes to the intended playable character and restore them on all exits.
- **A3-5: Test matrix.** Run the same gameplay/music/lifecycle matrix as A2, but capture separate baseline logs and regression tests for SA3.

## Shared acceptance checklist for both ports

- Invincibility/contact-destroy works for every supported character without clearing the normal protection state.
- No invincibility music starts during Super; music already playing stops when Super begins; no queued request restarts it mid-Super.
- Speed-up gameplay works without a Super-triggered 2x music tempo, and music returns correctly after deactivation.
- Palette and sprite changes are character-scoped; collision bounds remain unchanged.
- Ring drain is one ring per second; zero rings/death/drowning/stage transition reliably clean up Super-only effects.
- ROM mismatch disables hooks safely; unit tests pass; full build and real gameplay checks are recorded separately.

## Current readiness

- **Advance 2:** source-level investigation is underway; implementation must wait until the relevant layouts/call paths and target ROM revision are confirmed.
- **Advance 3:** source-level investigation is underway; runtime address mapping is blocked until a matching ROM revision/hash is available.
