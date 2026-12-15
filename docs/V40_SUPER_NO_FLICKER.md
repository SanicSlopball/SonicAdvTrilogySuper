# v40 — Suppress invincibility flicker during Super without changing protection

## ROM/decompilation finding

The SA1 decompilation's common player draw path calls `DisplaySprite(s)` only when the player is dead or when `timerInvulnerability == 0` / the stage-time blink phase permits it (around `player.c`'s single-player draw branch). The Europe ROM confirms the corresponding Thumb sequence at `0x08046860`; at `0x0804686C`, it loads `Player.timerInvulnerability`, compares it to zero, and uses `gStageTime & 2` to decide whether to skip drawing. The prior branch has already preserved the game's explicit `MOVESTATE_100000` visibility behavior.

## Change

- Added a signature-checked, Super-only CPU interception at `0x0804686C`.
- It applies only when `r4` is the mod's currently tracked player object (`super_sonic_player_base`).
- It skips the timer/stage-time blink test and resumes at the existing `DisplaySprite` call at `0x0804687E`.
- It does **not** clear, shorten, or rewrite `timerInvulnerability`, `timerInvincibility`, `itemEffect`, or any collision/gameplay state. The preceding intentional invisibility gate is untouched.
- Outside Super, for another player pointer, or if the ROM signature differs, the hook does nothing.

## Verification

- Unit test covers signature match, correct player scoping, jump destination, cycle accounting, and verifies both protection timers remain unchanged.
- Existing Super Sonic and cheat tests are also run for regression coverage.
- This is source- and ROM-address-verified, but still requires in-game visual testing to confirm there are no other independent sources of flicker (for example, character-specific effects or stage invisibility mechanics).
