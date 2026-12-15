# v31 — Character palette retry and render/audio follow-up

## Implemented
- Broadened the Tails orange-fur and Knuckles/Amy red-pink color-family classifiers to catch more RGB555 palette variants while continuing to exclude black and most blue details.
- The palette bank selector now retries when the previously selected bank no longer contains colors matching the active character. This addresses stale palette-bank selection across animation/scene changes.
- Kept the v30 invincibility implementation unchanged: both signed-positive protection timers remain `0x7FFF`, item-effect invincibility/contact-destroy remains set, and the speed effect remains set. No collision or obstacle behavior was modified.
- Transformation assets remain the 14 transparent PNG frames. They are still not composited into player OAM by the runtime; the 28-frame position/velocity hold alone does not display them.

## Still unresolved
- Flicker: the game omits the player sprite during some render frames based on `timerInvulnerability`. A safe fix must suppress that player-only visibility decision without clearing or shortening the protection timers or altering collision behavior. This checkpoint does not claim the flicker is fixed.
- Music tempo: the game's sound driver responds to the Speed Shoes/speed effect. Removing the speed effect bit globally could change gameplay speed, so this checkpoint leaves it intact. Audio needs a scoped sound-driver/tempo hook that blocks only the tempo acceleration while preserving movement and contact-destroy behavior.
- Transformation overlay: the source frames need a player-specific render path (tile upload plus OAM replacement/suppression) and must not overlay a second sprite on top of Sonic's normal sprite. This is not yet integrated.
- Palette recoloring is still a render-time color-family heuristic, not exact per-character palette-index mapping. Verify Tails, Amy, and Knuckles in the user's live game.

## Verification boundary
Automated helper tests verify state and palette transformations only. They do not reproduce the game's live sprite visibility branch, sound-driver tempo path, or actual sprite/OAM layout. Do not treat them as live gameplay verification.

## v32 follow-up: wrapped OAM Y visibility
The palette-bank scan no longer discards every OBJ whose raw OAM Y byte is
160..239. GBA OAM Y is an 8-bit wrapped coordinate; some such values can place
a sprite partly above the viewport, with visible rows wrapping into the top of
the screen. The prior range check could therefore omit a live character's
palette bank during vertical scrolling. Hidden OBJ entries are still excluded
using the OAM disable bit. This improves candidate-bank coverage but does not
replace exact player-sprite identification, and needs live-game confirmation.
