# Sonic 2 (2013 Mobile) Super-form activation method adapted to Sonic Advance 1

## Reference behavior verified in the decompiled Sonic 2 player script

`Player_Action_DblJumpSonic` routes the normal player ability input into `Player_TryTransform`; it does not depend on the Super Sonic mission object. The normal handler checks a fresh ability press, ring count (>49), current Super state, and stage completion before entering the shared transform path. `Player_TryTransform` initializes shared Super state, sets a transform player state and timer, disables collision during the animation, and selects Super Sonic animation resources. `Player_HandleSuperForm` then manages the shared state, character-specific palettes, physics, ring drain, and fade/reversion. Other characters wire their own `jumpAbility` handlers and character-specific palette/physics paths into the same shared state controller.

Reference: https://github.com/RSDKModding/RSDKv4-Script-Decompilation/blob/master/Sonic%202/Scripts/Players/PlayerObject.txt

## Adaptation in this experimental runtime

- Activation is checked from the ordinary frame/input path, not from a boss or mission object.
- It requires a *rising edge* of GBA A (keyboard X/Space), at least 50 rings, and `MOVESTATE_IN_AIR` (`0x02`). The first A press jumps from the ground and cannot activate because the player is not airborne yet; release A, then press A again in midair to request Super. B/Z no longer activates the form.
- The runtime owns a shared Super state and transform timer, rather than borrowing the end-boss state. The current transform hold is 25 game frames; the game itself continues to tick.
- The controller drains one ring per 60 game frames, restores the saved palette at zero rings/death, and reapplies the invincibility/speed-up effect bits while active. It deliberately does not request Super/invincibility music or create the sparkle task.
- The runtime currently does **not** render the 12 transform frames as sprite replacements. The supplied sheet is retained as extracted reference assets.

## Important verification boundary

The locator now prefers the source-derived SA1 `gPlayer` address at `0x03005A20`, based on the decompilation linker script's `gCamera` placement and `player.o(.data)` placement, and validates the expected player/sprite pointers before using it. The previous EWRAM/IWRAM scan remains a fallback when that address is not live. Synthetic tests cover direct-address priority as well as the input edge, ring/air gates, transformation hold, palette restore, ring drain, and fallback scanning; they do not prove the address assumptions match every ROM revision or that activation works in live gameplay. The effects/timer field offsets are source-derived; their behavior in a live ROM has not been verified here. The SDL frontend has not been linked in this environment because `sdl2-config` is unavailable. Do not treat this checkpoint as a verified playable release.
