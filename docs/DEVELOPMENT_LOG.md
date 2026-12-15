> Historical README (builds up to 58), kept for reference. The current player README is `README.md`; the per-build history from
> build 48 on is `docs/ADDENDUM.md`. The reference frames in `assets/super_sonic_transform/` mentioned below were removed for the public release.

# Sonic Advance trilogy: 16:9 zoomed-out runtime (SA1, SA2, SA3 + SA3 SP hack)

    sa3wide.exe                                (opens the game launcher)
    sa3wide.exe "<any of the ROMs>.gba"        (SA1 / SA2 / SA3 original / SA3 SP hack: skips the launcher)

## Launcher
Starting without a ROM (or with `--launcher`) shows a picker for Sonic Advance, Advance 2, Advance 3 and Advance 3 SP.
* ROMs are found automatically: the program's folder, its `roms/` subfolder, and the current folder/`roms/`. Each file is identified
  by its header code (ASO* / A2N* / B3S*; an oversized B3S ROM is the SP hack), so file names don't matter.
* Drop a `.gba` onto the launcher window to add a ROM that lives elsewhere. Paths and the last game played are remembered in
  `launcher.cfg` beside the program; ROMs are never copied or modified.
* Up/Down (or D-pad) select, Enter/X/A play, F5 rescan, F11 fullscreen, Esc quit. **F2 in a game returns to the launcher**
  (the game saves, then the program restarts cleanly, keeping options such as `--scale`).
* Saves stay `<rom file>.sav`. `make test-launcher` covers identification, scanning, persistence and drawing;
  `make check-sdl-syntax` compiles the SDL frontend against a stub header on machines without SDL2.

The game is identified from ROM contents (header code ASO* / A2N* / B3S*, then Thumb machine-code signatures), so
file names and regional address shifts don't matter. Saves are `<rom file>.sav` (separate per ROM).

## View
* In 2D levels: 426x240 (16:9, wider AND taller field of view, like the decomp's widescreen build). Layers stream extra tile
  columns/rows, sprites aren't culled at the old 240x160 edges, HUD sprites are moved to the new corners.
* Everywhere else (title, menus, character select, special stages, cutscenes): native 240x160, centred and scaled to fit.
* `--view zoom` (default) | `--view wide` (16:9 at native height, 284x160) | `--view native` | `--aspect W:H` (wide only).
* Other options: --scale N, --fullscreen, --no-vsync, --linear, --save FILE. Keys: arrows, X=A, Z=B, A=L, S=R, Enter=Start,
  RShift/Backspace=Select, F1=menu, F11=fullscreen, Esc=quit.

## Build (Windows, MSYS2 MINGW64)
    pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-SDL2 make
    make              # copy SDL2.dll next to sa3wide.exe
Cross-build on Linux: `make win SDL2_WIN_INC=<SDL2 headers> SDL2_DLL=<SDL2.dll>` (MinGW-w64; same exe as above).
`make headless` builds a window-less test runner (env: SA_WS=93 SA_WSY=40 for the zoom canvas, SA_SAV=<file>).

## Status (what was actually tested)
* Wide tile streaming: verified headless on SA1 and SA2 from a cold boot, and on SA3 + SA3 SP (zone 1, Route 99).
* Rings in the wide view: the ring manager's 240x160 draw loops and accept tests are widened. Verified by A/B frames on SA1
  and SA2. On SA3/SP the hooks are installed and fire, but my test run never had rings near the screen edge, so
  that is not yet visually confirmed. Set `SA_WSLOG=1` to print hook hit counts.
* Known limitation: other objects use the games' own +-128px spawn/despawn windows. Near level start/end, a strip of
  up to ~58px can show late pop-in. Mid-level it is hidden.
* Super Sonic (SA1) is merged in; `make test-super-sonic` and `make test-cheats` pass. The headless runner does not
  drive Super Sonic; only the SDL build does. The SDL window code builds on the user's machine (confirmed); gameplay
  with Super Sonic in the merged build has not been played by me.
* Audio: rewritten against mGBA (see docs/AUDIO_REWRITE.md); verified numerically, not yet by ear in the SDL build.
* v44: render/hook hot paths no longer call `getenv()` (was ~1.9 M calls/s), audio pitch can no longer drift after a slow frame, and the audio callback no longer waits on the emulator. `--perf` prints frame-time and audio-buffer stats; `make bench` runs a ROM-free speed check. See docs/V44_PERFORMANCE_AND_AUDIO_REGRESSION.md.
* v45: boss acts run native (SA3 Zone Bosses 1-6) or switch to native when the boss is defeated (SA2 Zone Bosses 1-6); see docs/V45_BOSS_NATIVE_VIEW.md, V46, V47 (SA1 Zone 3 boss goes native when it spawns).
* v48: background layers follow each stage's own background routine at the full 426x240 view (ported from the SAT-R
  decompilations, checked against the ROM every frame): no mirroring or reflecting. Two zones whose art ends before 240 lines are
  scaled from the game's own art (SA1 Angel Island uniformly, SA1 Egg Rocket act 2 by 232/240 lines). SA1 Secret Base / SA2 Ice
  Paradise searchlight beams continue along their rays. Super Sonic floats 3 px higher at top speed in SA2/SA3/SP. See HANDOFF.md
  and docs/ADDENDUM.md.
* v50: Super Amy turns gold with red eyes (Super Sonic's own ramp), in every game.
* v51: SA3/SP hub and Chaos Angel outdoor backgrounds drawn from the GBA's own picture (no garbage rows, pillars run off the bottom); bonus stages and the whole ending/credits stay at the native view; SA2's normal ending no longer hangs at "Congratulations" (BIOS open bus); all eight endings tested.
* v52: Super Sonic's eyes stay red on every frame in SA2/SA3/SP (the second colour bank the games sometimes draw him with kept green eyes).
* v53: SA2 Leaf Forest (acts and boss): no blue/lime strip at the bottom of the background when the camera is low.
* v54: SA3/SP Sunset Hill sky drawn from the GBA picture (no green strip or green band); every stage swept for background rows/columns only the wide view reaches.
* v55: SA3/SP zone-select room: the zone screens stay on their monitors and the view stays wide (they were read as HUD and as a title card).
* v56: backgrounds hold still and stay correct while paused (all games); Super Sonic's eyes red in every animation in SA2/SA3/SP.
* v57: tunnel covers and other big foreground objects drawn in place at full width (no torn covers, no switch to the native view mid-level); enemies near the top/bottom edge no longer jump to the corners.
* v58: Super Tails, Knuckles, Amy and Cream pulse once a second between a mid and a bright tone (they were one fixed colour); Sonic unchanged.
* v49: SA2 boss-act backgrounds ported the same way (the Leaf Forest boss showed garbage rows at the top in v48).
* Untested: multiplayer; SA1 Cosmic Angel was checked only by forcing the level in the headless runner (see HANDOFF.md).

## Cheats
* SA1, SA2, SA3, SP: Unlimited Rings (88), Unlimited Lives, All Chaos Emeralds, Super Forms. Super forms also unlocks naturally with all 7 emeralds (cheat defaults OFF). See `docs/SUPER_PORT_SA2_SA3_SP.md`.

## SP hack
Load the SP ROM directly. `tools/sp_groups.py` can split SP into toggleable groups (audio / levels / tables); see docs/.
Distribution: ship the exe/source only; never ROMs or saves.


## Experimental Super Sonic (SA1 only)
See `docs/SUPER_SONIC_SA1_EXPERIMENT.md`. This checkpoint adds an F1 toggle and a provisional gold-palette/ring-drain experiment; it does not yet enable the game's real invincibility/speed-shoes states or death/emerald hooks. Run `make test-super-sonic` for the helper unit test.


SA1 Super Sonic activation (v18 test controls): open F1 and check that `SUPER FORMS` reads ON. On unsupported ROMs the row reads N/A. With at least 50 rings, jump normally with X/Space, then press Z (GBA B) once while airborne. The trigger uses the SA1 decompilation's `MOVESTATE_IN_AIR` bit (`0x02`) and B-button rising-edge detection. The player locator now first checks the source-derived SA1 `gPlayer` address (`0x03005A20`) before falling back to the heuristic scan; live-ROM verification is still required.


Super Sonic transform prototype update: the experimental SA1 hook now holds the detected player world position for 24 frames and releases movement on frame 25. The 12 top-row frames from the provided reference sheet are extracted in `assets/super_sonic_transform/`, with two frames per game tick. Runtime sprite replacement and a full velocity freeze remain unverified and are explicitly not claimed complete.


## Trigger test note (v6)
Super Sonic SA1 trigger is armed by default in this checkpoint. Keyboard mapping remains X/Space = GBA A and Z = GBA B. With 50+ rings, jump using X/Space, release the button, then press X/Space again while airborne. The locator now prefers the source-derived global `gPlayer` address and uses the heuristic scan only as fallback. Successful unit tests do not prove the trigger works in a live ROM session.


### v7 transformation update
The 25-frame transformation hold now restores world position plus SA1 air-X, air-Y, and ground-speed fields for frames 1–24, releasing movement on frame 25. The documented `MOVESTATE_DEAD` flag clears Super effects when the player locator finds the player. Focused synthetic tests cover the motion hold; live-gameplay behavior remains unverified.

### v9 palette pulse fix

The Super Sonic palette hook now animates from a saved mask of the original blue entries, rather than re-detecting blue after the entries have already been recolored. `make test-super-sonic` includes a regression check for the color phase change and palette restoration. This remains a heuristic OBJ palette replacement, not verified live gameplay or sprite-frame rendering.


### Super Sonic trigger diagnostics (v10)
When testing the SA1 trigger, launch the program from a MinGW64 terminal so diagnostic output is visible. Each fresh Z/B press logs the ring count and whether the heuristic player locator found a unique candidate; if found, it also logs the observed `moveState` and airborne bit. These diagnostics do not make the heuristic locator authoritative, but identify the exact gate blocking activation.

### Super Sonic trigger locator diagnostics (v12)

If the trigger is rejected because the locator finds multiple candidates, v12 prints the details of each surviving candidate. These are diagnostic observations only and do not make activation succeed automatically. Share the `[Super Sonic] candidate #...` lines to identify which candidate tracks Sonic's actual world position.


### v13 runtime locator tightening

v13 adds checks for the SA1 Player's `spriteInfoBody` pointer at `0x64` and optional `spriteInfoLimbs` pointer at `0x68`, in addition to the source-layout fields already checked. Candidate diagnostics now print Q24.8 world coordinates in raw and pixel form, plus body/limb pointers and clearly named invincibility/speed-up timers. This is an automated runtime search improvement; it remains unverified in live gameplay and still refuses ambiguous candidates. The invincibility effect uses `timerInvincibility` at `0x1E`; `timerInvulnerability` at `0x1C` is a separate field and is intentionally untouched.

### v14 RAM-bank locator correction
The SA1 player locator now searches both EWRAM and IWRAM and handles candidate addresses in either bank. The unit suite includes an IWRAM-only candidate test. Source inspection also confirms that the game's built-in `Task_8049898` Super Sonic controller is installed only for extra-stage gameplay and expects a larger task payload, so it cannot safely be installed as a normal-stage callback without adapting the task structure. Live activation remains unverified.

### v15 — Sonic 2 Mobile player-path adaptation notes

See `docs/SONIC_2_MOBILE_ACTIVATION_ADAPTATION.md` for the normal player ability/shared Super-state method mapped to this runtime. This checkpoint keeps activation in the normal frame path (fresh airborne B/Z press with 50+ rings), not a boss/mission object. The RAM player locator and live effect integration remain experimental; passing unit tests is not equivalent to verified in-game activation.


### v18 implementation status

- Gold palette substitution now happens in the PPU OBJ palette lookup, avoiding the previous pre-render palette restore timing bug. The chosen palette bank is still heuristic and requires live verification.
- Invulnerability now uses the player's collision `timerInvulnerability` field without setting the invincibility item-effect bit that requests the invincibility song. Speed-up remains enabled. Test whether this suppresses both the invincibility music and its tempo change in-game.
- The supplied 12-frame transformation PNGs are **not yet rendered over Sonic**; the position/velocity hold still does not visually display those frames. Full SDL compilation and live gameplay have not been verified in this environment.


## v20 incremental fixes (not yet fully integrated)
- Tightened the palette's blue classifier so dark navy/near-black outline colors are less likely to be recolored. Exact palette-index sharing can still prevent pixel-level distinction.
- Transformation hold now pins Sonic for 28 simulation frames and releases movement on frame 29.
- Added 14 cropped transparent frames from the updated sheet in `assets/super_sonic_transform/frame_01.png` through `frame_14.png`.
- Important: the 14 frames are assets only; the SDL renderer still needs the player-specific sprite overlay/OAM suppression hook before the animation appears in-game.
- Speed Shoes music-tempo suppression and shield-sprite hiding remain unresolved. Do not treat them as fixed in this build.


## v20 contact-destroy and palette refinement

- Tightened the blue-color classifier so dark navy/near-black outline colors are less likely to be recolored gold.
- Restored the game's invincibility item-effect bit because the separate collision timer alone did not provide the expected enemy-contact destruction.
- This means audio suppression is still not solved: invincibility music may be requested until the audio path is patched independently.
- Alternating-frame sprite visibility has not yet been fixed. The current source does not safely identify Sonic's individual OAM entries separately from other sprites, so this requires a player-specific render hook rather than hiding all objects that share a palette.


## v21: delayed end-of-level/boss deactivation

Super mode now watches the SA1 source-defined `MOVESTATE_GOAL_REACHED` bit (`0x08000000`) and `CHARSTATE_ACT_CLEAR_B` (`29`). Either event starts a 15-game-frame countdown; when it expires, the mod clears its Super effects and palette override. This is based on the decomp's goal/boss clear state conventions, but the boss path still needs live gameplay verification across boss types.


## v22: B-button airborne activation

Activation now uses one fresh GBA B press (keyboard Z) while airborne with at least 50 rings. X/Space remains the normal jump button. The trigger is rising-edge gated, so holding Z does not retrigger it. This control change is unit-tested but still requires live gameplay verification.
\n\n## v23 palette shading update\n\nThe OBJ palette lookup now detects darker blue shades as well as bright blues and maps them to a shaded gold ramp, using the supplied Super Sonic sprite sheet as a visual reference. Black/neutral pixels are excluded so outlines should remain black. This is palette-index/color based; if black and blue pixels share a single palette entry in a given sprite, palette-only recoloring cannot separate those pixels. Verify in live gameplay.\n
## v24 flicker / stage reset

Super keeps the enemy-contact destroy effect and speed effect bits, while clearing the stock invulnerability/invincibility timers to suppress the normal every-other-frame flash. Goal-post and boss-clear events retain the 15-frame deactivation delay. If the standard SA1 player object disappears during a scene transition (including Special Stage entry), Super state and palette override are cleared immediately. See `docs/V24_FLICKER_AND_STAGE_RESET.md`; live transition behavior remains to be tested.


## v27 collision protection timing fix

The live report showed that Super Sonic's invincibility effect was being applied
only after `gba_run_frame()`, meaning spike/projectile collision routines could
run before the host-side effect bit was restored. v27 adds
`super_sonic_pre_frame()` immediately before each emulated gameplay frame. It
refreshes the SA1 `PLAYER_ITEM_EFFECT__INVINCIBILITY` bit (`0x02`) before the
game's own collision logic runs, then the existing post-frame update continues
to manage ring drain, stage exit and palette state.

This is a targeted timing correction for collision code paths that honor the
game's invincibility effect. It still requires live gameplay testing; any hazard
that directly sets death state rather than calling the common damage routine
may need a separate guard.

### v27 collision protection correction
Super mode now keeps both SA1 damage-protection timer fields (`timerInvulnerability` at `+0x1C` and `timerInvincibility` at `+0x1E`) nonzero, alongside the invincibility item-effect bit. This addresses collision paths that consult timer fields directly. Run the live spike, projectile, and boss tests; unit tests do not establish full in-game immunity. Flicker/sparkle suppression remains a separate renderer task.


## v28 ring and emerald cheat fixes

Unlimited Rings now holds the counter at exactly 88 while enabled. All Chaos Emeralds writes `0x7F` to the verified `SaveGame.chaosEmeralds` byte at IWRAM offset `0x517D` (not `0x517C`, which is button configuration). Run `make test-cheats` and `make test-super-sonic`. The cheat updates live memory; persistence to save files is not claimed. See `docs/V28_RING_AND_EMERALD_CHEATS.md`.

### v29 — character-aware Super palettes

- The render-time palette hook now reads the active SA1 player character ID (Sonic=0, Tails=1, Knuckles=2, Amy=3) and selects a palette bank using that character's target color family.
- Sonic's blue shades map to a shaded gold ramp; Tails' orange fur maps to gold; Knuckles and Amy's red/pink shades pulse between pink and white in palette space. Black outlines and unrelated blue details are excluded by the color classifiers.
- This remains a heuristic palette-bank/color-family conversion. Shared palette entries can still affect objects using the same bank, and actual results require live-ROM verification.
- Cream is not a playable character in Sonic Advance 1, so her pearl-gold mapping is not activated by this SA1-only hook. Sonic Advance 2/3 need their own game-specific character identification and palette hooks before Cream can be safely enabled.
- `make test-super-sonic` now includes RGB555 tests for each supported SA1 character mapping and checks that black and unrelated blue details are preserved.

### v30 signed damage-timer correction
The invulnerability and invincibility fields are signed 16-bit values in the SA1 Player struct. The previous `0xFFFF` keepalive equals `-1` and fails the game's `timer > 0` damage guards. v30 uses `0x7FFF` and adds regression assertions. See `docs/V30_SIGNED_DAMAGE_TIMERS.md`. This fixes the identified timer-value bug; it does not by itself establish live immunity or visual flicker suppression.

### v31 palette retry
The character-color classifiers now accept a wider range of Tails orange/yellow and Knuckles/Amy red/pink shades, and the selected OBJ palette bank is rechecked if it stops matching. The v30 collision protection and invincibility/contact-destroy effects are unchanged. See `docs/V31_PALETTE_RETRY_AND_NEXT_HOOKS.md`: flicker suppression, scoped music-tempo suppression, and actual in-game rendering of Sonic's transformation frames remain unfinished and are not claimed fixed.

## v33 palette-bank rescan

Build 33 re-evaluates the candidate OBJ palette bank every frame to avoid retaining a stale selection across character-animation and scene changes. See `docs/V33_PALETTE_BANK_RESCAN.md`. This remains a color-family heuristic and does not claim to fix the game's player-only flicker, audio tempo, or transformation rendering.

## v34 — Stable validated palette-bank selection
- Retain the active palette bank only while it remains referenced by visible OAM and still contains the current character's target color family.
- When the old bank is no longer valid, rescan all banks; palette-family matches dominate the score and OAM usage is only a tie-breaker.
- Invincibility timers, contact-destroy effect, speed effect, and collision-related behavior are unchanged.
- Flicker/audio tempo and transformation sprite injection remain unresolved and are not claimed fixed.

### v35 character-specific palette refinement

Tails now uses a brighter solar-gold fur ramp; Knuckles and Amy retain the agreed pink/white pulse but use distinct magenta-pink and rose-pink ramps. Cream's pearl-gold helper is documented but remains inactive in Sonic Advance 1. The color substitutions are render-time only; invincibility and contact-damage protection code is unchanged. See `docs/V35_CHARACTER_PALETTE_REFINEMENT.md`. Palette-bank matching remains heuristic and requires live gameplay verification.


### Build 36 — Audio tempo tracing

Adds the opt-in `--trace-super-audio` diagnostic. It records the ROM PCs that read the active player's item-effect byte during Super mode, with hit counts on exit. It intentionally leaves both the invincibility/contact-destroy and speed effect flags intact; music suppression is not yet claimed fixed until the sound/tempo call sites are identified. See `docs/V36_AUDIO_TEMPO_TRACE.md`.


### v37 — Audio register write tracing
Extends `--trace-super-audio` with unique sound/timer/DMA register write sites and hit counts while Super is active. This is diagnostic only; it does not yet claim to fix music suppression or tempo. See `docs/V37_AUDIO_REGISTER_TRACE.md`.


### v38 — Audio call-site context trace
Adds the link register, selected CPU registers, and raw ROM instruction bytes around each unique `itemEffect` read site. This is intended to map the audio path in the actual runtime ROM before a narrow fix is attempted. It is diagnostic only and does not claim to fix music or tempo yet. See `docs/V38_AUDIO_CALLSITE_CONTEXT.md`.

## v39 — targeted Super Sonic audio fix

See `docs/V39_TARGETED_AUDIO_FIX.md`. The runtime now signature-checks the supplied Sonic Advance Europe ROM's M4A entry points, suppresses invincibility-song starts while the mod's Super state is active, and normalizes 2x BGM tempo requests to 1x without clearing gameplay effect flags. This has unit-test and ROM-byte verification; full SDL/in-game validation remains pending in an environment with SDL2.

### v40 — Super-only invincibility flicker suppression

The ROM-verified player draw hook bypasses only the timer-driven blink test while the mod's Super state is active. It preserves invincibility timers/effect flags and the game's separate intentional-invisibility gate. See `docs/V40_SUPER_NO_FLICKER.md`.


### v41 — invincibility music request/active-track fix and trilogy port plan

`docs/V41_INVINCIBILITY_MUSIC_FLAG_FIX.md` documents the new one-shot, ROM-signature-guarded stop of an already-playing invincibility song, suppression of new starts, and clearing of the pending music-manager request without changing invincibility/contact-destroy or speed-up gameplay flags. `docs/ADVANCE2_ADVANCE3_SUPER_PORT_PLAN.md` starts the separate SA2 and SA3 investigation/port roadmap. Unit tests pass; the actual audible result still requires live gameplay verification because SDL2 is unavailable in this environment.

### v42 audio-dispatch correction

v42 applies the Super invincibility-song, tempo and rendering guards at the shared CPU dispatch boundary before selecting generated-code versus interpreter execution. This closes a path where generated code could bypass interpreter-only hooks. The pending music request is cleared independently, and invincibility/contact-destroy gameplay remains enabled. See `docs/V42_AUDIO_DISPATCH_FIX.md`. Live audio still needs in-game verification.

### Build 43 audio suppression follow-up

Build 43 re-arms the targeted invincibility-song stop on every active Super frame, in addition to blocking future song-start calls and clearing the pending music-manager request. See `docs/V43_REPEATED_INVINCIBILITY_MUSIC_STOP.md`. Live in-game audio verification is still required.
