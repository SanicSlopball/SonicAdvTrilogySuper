# v30 — Signed damage timer correction

## Root cause found
The SA1 decompilation declares `Player.timerInvulnerability` and `Player.timerInvincibility` as signed 16-bit (`s16`) fields at offsets `0x1C` and `0x1E`. `Coll_DamagePlayer` checks `timerInvincibility > 0 || timerInvulnerability > 0`; several boss collision routines also check `timerInvulnerability == 0`.

The earlier keepalive wrote `0xFFFF`. In the game's signed fields that is `-1`, so `> 0` collision guards do not consider it active. It also remains nonzero, which can still trigger visual blink logic that tests `!= 0`. This explains why the old value was both ineffective protection and not a reliable flicker fix.

## Change
- Keep both timers at `0x7FFF` (INT16_MAX), a positive signed duration.
- Continue refreshing the invincibility item-effect bit and speed effect bit.
- Keep the pre-frame refresh so the guards are present before the game's simulation/collision tick.
- Do not claim visual flicker is solved by the timer change; visual blink suppression needs a separate rendering-specific change and live gameplay verification.

## Verification scope
Standalone tests assert both timers are exactly `0x7FFF`, speed duration remains 1200, and the invincibility/speed effect bits remain set. These tests verify the value written by the mod, not real in-game immunity against every hazard. Live testing against spikes, enemy projectiles, and boss contact remains required.
