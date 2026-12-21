# Change history (one entry per build, newest first)

Older builds are described in `docs/V*.md` (v23-v47). From build 48 on, every build adds one entry here and updates `HANDOFF.md`.

## Build 59: Sonic Advance 2 SP hack as a fifth game (2026-12-21)

**Why:** the user asked for the Sonic Advance 2 SP hack (v1.02) as a fifth game between SA2 and SA3, with every SA2 feature, the same way
the SA3 SP hack is supported.

**What the hack changes (byte compare against the user's SA2 Europe ROM):** the code is the Europe build at the same addresses. The
differences are:
- the header (`A2NE`, title);
- fifteen 1-byte patches, all of the same kind: `gSpecialRingCount` (0x030054F4) checks go from `cmp r0,#6` to `cmp r0,#4`, so 5 special rings
  open the special stage instead of 7 (0x0801c838, 0x0801c8c2, 0x0801c972, 0x0801cc2c, 0x0801ce08, 0x0801d9f6, 0x080233d6, 0x08027434,
  0x0803055c, 0x08030fa4, 0x0803107e, 0x080933f6, 0x0809408c, 0x080940e8), plus `movs r0,#2` -> `#1` at 0x0805c7a4;
- pointer tables at 0x080d4bfc-0x080d62d8 and 0x080f40e8 repointed into data appended past 16 MB, plus small data edits at 6-12 MB.
None of the port's fixed SA2 addresses (widescreen hooks, cheats RAM, Super profile, Super art at 0x08135EC4-0x081709A8, bg tables
0x080d5b20/c62/ca2) is touched. The bg entry points at 0x0801c818/94c/be8/df0 contain one of the ring-count patches.

**What changed**
- `widescreen.c`: `A2N*` with a size over 16 MB is reported as "Sonic Advance 2 (extended ROM / SP hack)"; `ws_game` stays 2, so every
  SA2 hook, cheat, the Super profile (P_SA2 / SAR_SA2) and the line programs apply unchanged.
- `bgprog.c`: the SA2 goal rule (`gSpecialRingCount >= 7`, Leaf Forest's special-ring goal effect) now reads the count from the game's own
  `cmp r0,#N-1` at 0x0801c838: 7 for retail SA2, 5 for the hack. `SA_RINGREQ_OLD=1` restores the fixed 7.
- Launcher: fifth slot `LG_SA2SP` between SA2 and SA3 (ids now follow the menu order), `launcher.cfg` gets a `cfg=2` line and old files are
  migrated (see docs/LAUNCHER.md), five-poster layout. `assets/poster3.bmp` is SA2 SP; the old 3 and 4 are now 4 and 5. Windows package: the
  games' cover art, with SA2 SP centre-cropped from the user's portrait cover. Source: plain title cards (new green "2 SP" card).
- `tools/dev/zone_run.py`: game `sa2sp` (roms/sa2sp.gba).
- `tests/test_launcher.c`: SA2 SP identification, slot, round trip, and the build-58 cfg migration.

**Verified (headless, the user's ROMs; the SA2 SP runs used a copy of the user's SA2 Europe save, since there's no SA2 SP save)**
- Self-check, every zone and act of SA2 SP (zones 1-7, acts 1-2, 2160 frames each): Leaf Forest through Techno Base give exactly the same totals as
  SA2 Europe (for example Leaf Forest 2153/2160 on both, with the same 3-frame miss that v58 already has). Egg Utopia: SP 1888 and 1926 of 2040 against
  Europe's 1947 and 1913. v58 gives exactly the same numbers per ROM, and v58 and v59 frames on SA2 SP are byte-identical (17/17 each act),
  so the gap is the hack's own gameplay, not this build.
- Super: `ZR_PATTERN=super SA_CHEATS=9` in Leaf Forest transforms identically on SA2 and SA2 SP (40 Super samples each, gold palette checked
  in the dumped frames). The cheats use the same RAM (88 rings shown).
- Identity, v58 against v59: SA1, SA2, SA3 and SA3 SP intro, title and menus are 13/13 pixel-identical.
- `make test-super-sonic test-cheats test-launcher check-sdl-syntax` pass. `make win` builds `sa3wide.exe`.

**Also in build 59: custom controls (user request)**
- New `runtime/controls.c/.h` (no SDL, unit-tested): each GBA button has 2 keyboard slots (SDL scancodes) and 2 controller slots (XInput / SDL
  game controller buttons, stick directions, triggers). The defaults are exactly the build-58 mapping. Saved in `controls.cfg` beside the exe
  (not shipped; delete it for the defaults) and used by all five games.
- Launcher: a CONTROLS item under the games (`C` key or controller Y). The screen shows both keyboard and both controller slots per button.
  Enter / A rebinds (the next key, or the next button / stick direction / trigger), Del / X clears, Esc / B goes back and saves. An input bound
  to a new button is removed from its old one. Esc, F1, F2, F5, F11 and the Guide button can't be bound. A rebind with no input cancels after 8 s.
- Keyboard slots show keyboard legends from our own table (`controls_key_label`): A-Z, 0-9, F1-F24, ENTER, SPACE, BACKSPACE, R SHIFT, NUM 1, ;
  ' , . / and arrow symbols; SDL's name only for keys outside the table. The launcher font gained , ; ' = ` \ * < and four arrow glyphs.
- `main_sdl.c`: in-game input comes from the bindings. `SA_CONTROLS_OLD=1` restores the fixed build-58 code. Launcher and F1-menu
  navigation keep their fixed keys (arrows / Enter / D-pad / A), so the menus always work whatever is bound.

**Also in build 59: SA3 / SA3 SP Chao Playground garbage (user report)**
- Level 11 (zone 2, slot 1: the outdoor Chao Playground with the "ZONE n / CHAO COUNT" sign) had no line program. Its routine
  `sub_80512F4` pins BG0 (the sign) at (0,-16) and BG3 (the sky) at (0,0); both maps hold art only for what the GBA screen shows.
  1:1 in the 426x240 view, the 40 lines above the GBA screen showed BG3's junk map rows (the reported garbage), and BG0's 256-px map wrapped
  into a cut-off second sign at the left.
- `bgprog.c`: program `sa3_chaopg` for `sub_80512F4` (signature added to `bgprog_sa3sig.h`; at -4 bytes in the SP hack). BG3: fit mode N, like the
  hubs. BG0 stays on the ROM's registers 1:1 (its digits and gem are sprites placed against it) and gets new fit mode C (`ppu.c`): drawn only
  inside the GBA screen's 240x160 rectangle. `SA_CHAOPG_OLD=1` = build 58.
- Verified headless (level forced with SA_POKE after a menu route; the user's SP save, and a copy of it on the Europe ROM since the Europe save
  didn't extract): the garbage shows on both ROMs before the fix and is gone after. Self-check 60/60 on every room frame (misses only at load and exit).
  The sign lines up with its sprites, and `SA_CHAOPG_OLD=1` reproduces the old frame byte for byte. SP hubs 1, 3 and 7 and the zone-select room
  are byte-identical to the build before the fix.
- `main_headless.c`: `SA_LVLOG=1` now logs SA3/SP's current level too.

**Not verified:** the exe on Windows (launcher drawing checked through the headless launcher renderer only). SA2 SP special stages The controls screen and rebinding on Windows with a real keyboard and XInput pad (unit tests and rendering only).
The Chao Playground's indoor parts and the Chao map were not visited., bosses,
endings and its own extras (if the hack adds any); characters other than Sonic in Super on SA2 SP; a real SA2 SP save (a copy of the Europe save was used).
The 6-12 MB data edits were not identified individually (no port code reads them).

## Public release preparation (build 58 code, 2026-12-14)

**Why:** first public release (GitHub source + Windows package). No emulation or gameplay code changed.

**What changed:**
- `assets/poster1..4.bmp`: the Windows release keeps the games' cover art (the user's decision: it is not in the ROMs). The source
  repository has original title cards in their place (game name + number on a gradient), loaded the same way (24-bit BMP, shown at 58x103).
- `assets/super_sonic_transform/`: removed (frames extracted from the game's sprites; no code used them).
- `README.md` rewritten for players; the old per-version README moved to `docs/DEVELOPMENT_LOG.md`. The README now carries a short
  "Release history" table instead of the long status list: add one line there per build.
- `.gitignore` added (ROMs, saves, mGBA states, `roms/`, `launcher.cfg`, build output).

**Verified:** `make win` from this tree with `x86_64-w64-mingw32-gcc-posix` (GCC 13) and the shipped `SDL2.dll` gives an exe
byte-identical to the v58 release apart from the PE timestamp/checksum; `make headless`, `test-super-sonic`, `test-cheats`,
`test-launcher`, `check-sdl-syntax` pass; the launcher drawn with the new posters through `launcher_load_posters` / `launcher_draw`.

**Not verified:** no ROM gate run (no ROMs in this workspace); the exe was not run on Windows.

## Build 58 (2026-11-22): Super Tails, Knuckles, Amy and Cream pulse once a second

**Why:** their Super colours were one fixed colour (Tails' solar gold, Knuckles' hot pink, Amy's gold ramp, Cream's gold fur), which does not match
the other 2D Sonic games, where a Super form's palette pulses. The user asked for a bright / mid-tone pulse once a second, the same as the
Chaos Forms patch for Chaotix.

**What changed** (`runtime/super_sonic.c`): `super_character_palette_color` is now a wrapper. The recolour itself is unchanged and moved to
`super_character_base_color` (declared in `gba.h`, used by the tests). For characters 1-4 the wrapper moves each recoloured fur colour along a
cosine between a MID tone (colour x 0.78) and a BRIGHT tone (colour x 1.2, then mixed towards white by 40% of its own brightness, so outlines and
deep shadows barely move). The clock is `g->super_sonic_frames`, 0..59, which already restarts every second (it is the one-ring-a-second drain):
mid at frame 0, bright at frame 30, so the pulse is in step with the drain and stands still while paused. It is a fixed 60-entry table with integer maths and a
4096-entry direct-mapped cache of (character, frame, colour), because the PPU asks once per palette lookup (v44 lesson). Only colours the Super
code already recoloured are touched: eyes (Amy's go red as before), dresses, shoes, skin, outlines and Cheese are not. Sonic is untouched
(his own ramp and shimmer). `SA_PULSE_OLD=1`: the static v57 colours.

**Verified:** `make test-super-sonic test-cheats test-launcher` pass; the Super palette test now checks, for all four characters, that the bright
tone is brighter than the recolour and the mid tone darker, that the pulse rises to frame 30 and falls back, that frame 60 = frame 0, and that
non-fur colours do not move. Headless, SA2 Leaf Forest 1, Time Attack, each character made Super (`ZR_PATTERN=super SA_CHEATS=9`, new test aid
`ZR_CHAR=n`: Down presses on the SA2 character select, 1 Cream, 2 Tails, 3 Knuckles, 4 Amy): on the same inputs, v57's mean fur brightness stays flat
and v58's runs through the same cycle for all four, with its peaks exactly 60 frames apart (Tails 147..233, Knuckles 80..161, Amy 121..223, Cream 159..233,
on a 0..255 scale). Super Sonic: 67/67 frames pixel-identical to v57. Intro, title and menus: 31/31 frames identical to v57 in SA1, SA2, SA3 and SP.

**Not verified:** the exe on Windows. The four characters were driven end to end only in SA2; SA1, SA3 and SP use the same function (and their Sonic and menu
frames are identical), but Super Tails/Knuckles/Amy/Cream were not played there. Background scan not re-run (no renderer or background code changed). By eye in
play, and whether the size of the pulse suits the user: the mid and bright factors are the two constants in `pulse_colour`.

## Build 57 (2026-11-18): tunnel covers and other big priority-0 objects

**Why:** reported on build 56 (video, SA3 Ocean Base; also SA1 zone 6): speed-tunnel covers drawn wrong or missing, and the view switching
to the native picture next to them, like the zone-select room did. The user asked for a general fix.

**Cause:** two sprite heuristics in `ppu.c` judged single sprites, not objects. (1) HUD rule: a priority-0 sprite centred in the top or bottom band
was moved with the HUD to the wide view's corner or edge. Tunnel covers are blocks of priority-0 sprites: their rows in the bands moved, the
rest stayed (torn covers, pieces gone off-view). The same hit enemies and objects near the top/bottom edge (Toy Kingdom's hanging enemies, SA1
bees, Egg Rocket's arrow pipes). (2) Title-card rule: any row of priority-0 sprites wider than 150 px read as a card banner and dropped the view
to native for 70 frames: covers, monitor rows.

**What changed:** (1) Priority-0 sprites are grouped into blocks (touching, same palette). Only a block that fits in a band, is at most 48 px tall,
and (while the timer runs) lies on the GBA screen is HUD; any other block is a level object and stays at its place in the level as a whole.
`SA_HUDGROUP_OLD=1`. (2) Cards and act banners only appear while the stage timer stands still, so the card detector runs only then; timers found by
matching the HUD clock (SA1 0x03005034, SA2 0x03005490, SA3/SP 0x0300094E). `SA_CARDTIMER_OLD=1`. The build 55 zone-select room rules stay.

**Verified:** same build with and without the new rules, same inputs (6000 frames each): SA1 zones 1, 3, 6 (both acts), SA2 1, 3, 5, SA3 1, 3 (acts
1-3), 4, 6, SP 1, 3. Title cards still switch to native at act start in every game (same count of native switches); no other switch happens.
Differing frames, all checked: Egg Rocket arrow-pipe covers whole and in place (were torn at the bottom edge), Ocean Base water line and
partner/bubble sprites in place, Toy Kingdom hanging enemies and edge cannons now drawn (were pushed off-view), SA1 bees in place; the HUD stays
in the corners (a HUD counter next to a cover is not swallowed: palette rule). One frame at the end of each title card places its last pieces
differently. Menus 31/31 identical in all four ROMs; unit tests pass; `make win` builds.

**Not verified:** the exact tunnel in the user's video (Super Sonic, Ocean Base at 1'27) was not reached headless; the fix is general (any
priority-0 block), checked on the covers and objects the runs reach.

## Build 56 (2026-11-17): backgrounds while paused; Super Sonic's eyes in every animation

**Why:** reported on build 55: backgrounds distort while the game is paused (most in SA3/SP); Super Sonic's eyes still green on some
frames in SA2/SA3/SP (not the float or run frames).

**Pause, cause:** the stage background routine does not run while paused. After 30 frames without a run, `bgprog` stopped using the line program and
the renderer drew the ROM's 160-line registers stretched to 240 lines: bands moved (Route 99 sky, Music Plant top strip), Toy Kingdom's castle
appeared, Sunset Hill's green strip showed. **Fix** (`runtime/bgprog.c`): no age limit; the per-layer self-check still compares the last run against
the registers the GBA draws with (unchanged while paused), so another screen still fails it. Same for fit mode N. `SA_PAUSEBG_OLD=1`.
**Verified** (`ZR_PATTERN=pause`, 600 paused frames): SA3 Route 99, Toy Kingdom, Twinkle Snow, SA2 Music Plant, SP Sunset Hill: every paused frame
identical to the first paused frame and to the frame before pausing; SA1 Neo Green Hill only changes by its flashing pause text.

**Eyes, cause:** build 52 swapped the eye green in Sonic's other recoloured banks only when the main bank's same slot was still green. On some
frames the main bank already holds the game's own gold copy, while Sonic is drawn from the second copy (SA2 bank 1, SA3/SP bank 2) at slot 5,
still green. **Fix** (`runtime/super_sonic.c`): the eye slot is learned from the main bank once per game and swapped in every recoloured bank
at that slot. `SA_EYESLOT_OLD=1`. **Verified:** new `ZR_PATTERN=superall` (idle, look up, crouch, spin dash, walk, brake, jump, trick, about
4,300-5,400 Super frames per stage) with `SA_EYEANY=1` (any green in any recoloured bank in use): build 55 showed slot 5 green in SA2 bank 1 and
SA3 bank 2; build 56 none in SA2 zones 1/3, SA3 1/3, SP 1/3 (also zones 5/6/7 with the eye-slot audit). The only greens left are entries 10-14
of bank 5, another object's palette, not Sonic. Crops show the eye red where it was green.

**Gate:** menus 31/31 identical in all four ROMs; SA1/SA2/SA3 gameplay frames identical to build 55; unit tests pass; `make win` builds.

## Build 55 (2026-11-17): SA3/SP zone-select room

**Why:** reported on build 54 (video): in the zone-select room (the room with the numbered monitors), the zone screens moved off their monitors,
and the view kept jumping between the wide and the native picture.

**Cause:** the screens are priority-0 sprites in the top band of the GBA screen, the same place and priority as the HUD. (1) The HUD rule moved
them to the wide view's corners as a group (left of centre: to the left edge; right: to the right edge), so they slid off the monitors as the
camera moved. (2) Together they form a row of sprites over 150 px wide, which the title-card detector reads as a card banner: each time, the view
went native for 70 frames, then back. Not a background problem: build 51's hub zoom never applied in this room (level 1 runs its own routine).

**What changed:** `runtime/ppu.c`: in SA3/SP level 1 (gStageData.currentLevel = 1, "Sonic Factory"), top/bottom-band sprites centred at x >= 48
are level objects (`SA_ROOMSPR_OLD=1`), and the card detector is off there (`SA_ROOMCARD_OLD=1`). `runtime/bgprog.c`: fit mode N only for layers
that passed the self-check this frame (`SA_NZOOMCHK_OLD=1`; defensive, no visible change in the tested stages).

**Verified:** reproduced headless (hub 7, left into the room, spring to the monitor row): build 54 shows the screens on the wrong monitors and the
view going native at the monitors; build 55 keeps all screens on their monitors and the view wide (SA3 and SP). The HUD (rings, key, lives, zone
name) still sits in the corners. Menus 31/31 identical in all four ROMs; SA3 zones 1, 3, 5 unchanged; unit tests pass; `make win` builds.

## Build 54 (2026-11-16): junk sweep of every stage; SA3/SP Sunset Hill

**Why:** after the Leaf Forest strip (build 53), the user asked to check every other stage for the same kind of overscan junk.

**Method:** new test aid `SA_ROWSWEEP=<frame>` (`tools/dev/rowsweep.sh`): at that frame the act's background program is run for the whole camera
range of the act (gCamera minX..maxX, minY..maxY, native and wide), and for each layer it lists the map rows, and for layers that never scroll
sideways the columns, that only the wide view can reach. Every flagged range was then looked at in the act's map dump; where it was not
obviously art, in rendered frames (layers alone with `SA_LAYERS` and in play). Covered: SA1 all 12 acts, SA2 all 14 acts and the 7 bosses
(Boss Time Attack), SA3 all 21 acts (SP uses the same maps and gave the same ranges); hubs, Chaos Angel outdoor (fit mode N) and Angel Island
(fit mode U) draw from the GBA picture; bonus stages, zone bosses, final stages and endings run native.

**Findings:** Leaf Forest rows 240-247 in build 52 (fixed in 53; the sweep reproduces it and shows build 53 stops at row 239). **SA3/SP Sunset Hill**:
BG3 is one 240x160 picture at map 0,0 that never scrolls; columns 240-255 hold a green strip and rows 160-255 a green dither. In play the strip
showed as a bright green vertical bar in the sky each time the picture repeated across the 426-wide view. Everything else reached is the stage's
own art: water (Neo Green Hill), sky above the city (Secret Base 1, Egg Rocket), Music Plant and Ice Paradise lower bands, Techno Base circuit board,
Route 99 water, Toy Kingdom floor and castle sky (seamless at column 256), Twinkle Snow ice and sky, Cyber Track streaks, Egg Utopia interior,
the SA2 boss backdrops. The Sky Canyon boss's sky map holds junk from row ~185, but the arena floor always covers those lines; the Ice Paradise
boss's flat near layer is transparent.

**What changed:** `runtime/bgprog.c`: Sunset Hill BG3 and the palm layer BG0 in fit mode U (scaled 1.775x from the GBA picture, as SA1 Angel
Island), so the picture fills the view's width exactly. `SA_SHZOOM_OLD=1` = build 53. Test aid `SA_ROWSWEEP`.

**Verified:** Sunset Hill acts 1-3 and SP act 1: no green bar or band, palms aligned with the hills; self-check 2339/2340 frames per act. Menus 31/31
identical in all four ROMs; SA3 zones 1, 3, 4, 5 identical to build 53; unit tests pass; `make win` builds.

## Build 53 (2026-11-16): SA2 Leaf Forest background bottom

**Why:** reported on build 52 (screenshot): a strip of dark blue blocks at the bottom of Leaf Forest's background.

**Cause:** both Leaf Forest background maps hold art in rows 0..239; rows 240..255 hold other tiles (a blue strip on BG0, a lime strip on BG3).
The GBA's 160 lines never reach them. The 240-line view's bottom lines did when the camera is low (camera y above ~512 for BG0, ~256 for BG3):
up to about 8 lines of the strip. The build 48-51 scans did not catch it because the route rarely took the camera that low.

**What changed:** `runtime/bgprog.c`: Leaf Forest acts and boss. BG0 (checkered hills, does not repeat): VOFS clamped so the last line shows row 239,
the decomp's Secret Base kind of clamp (deviation from the decomp's 1:1 Leaf Forest; the layer drifts only 1 px per 512 px of camera). BG3: its
lower part repeats exactly every 16 rows (tile rows 27 = 29, 24 = 26), so a line past row 239 shows the same row 16 rows up; it keeps its own
scroll. `SA_LFCLAMP_OLD=1` = build 52.

**Verified:** at the lowest camera of the act 2 route (y 1163, frame 4915) build 52 shows the strip, build 53 the hills' checker to the bottom
edge. Leaf Forest self-check 2153/2160 frames in both acts (unchanged), boss 1250/1260; boss checked by eye. Menus 31/31 identical in all four
ROMs; SA2 zones 2, 3, 5 identical to build 52; unit tests pass; `make win` builds.

## Build 52 (2026-11-16): Super Sonic's eyes red on every frame

**Why:** reported on build 51: Super Sonic's eyes were sometimes green on normal frames.

**Cause:** the Super code recolours Sonic's fur in every OBJ bank that carries his blues, but swapped the green eyes for red only in the one
bank it picks as his main bank. SA2 (bank 1) and SA3/SP (banks 0 and 2) keep a second copy of his palette that the game draws him with on some
frames: gold fur, green eyes.

**What changed:** `runtime/super_sonic.c`: the eye swap also runs in the other recoloured banks, at the slot that holds the eye green in the
main bank only (so other sprites' greens in a recoloured bank, such as SP bank 5, stay). `SA_EYEBANK_OLD=1` = build 51.
Headless: the runner can now make Sonic Super (`ZR_PATTERN=super SA_CHEATS=9`); `SA_EYECHECK=1` checks every frame and every recoloured bank in
use; `SA_EYEDUMP=1`, `SA_SAVEOUT=<path>`.

**Verified:** stress test, 16 stages (SA1 zones 1/2/4/6, SA2 1/3/5/7, SA3 1/3/5/7, SP 1/3/6/7-2, including water stages), Super from the
first jump, about 2,400-3,500 Super frames each. Build 51: 4,100+ frames with a green eye shown in SA2/SA3/SP (bank 1 / bank 2 / bank 0). Build 52:
0 in every stage. SA1: the only green-eye frames are the first ~18 of the ROM's own transformation animation, where Sonic is still blue
(checked by eye). Menus 31/31 identical to v50 in all four ROMs; unit tests pass; `make win` builds.
Also checked this round (no change needed): SA1/SA2/SA3/SP background scan of every act, hub and bonus stage; speed v51 = v50 (about 3.5 ms
per frame on the heaviest stages); the save the SP true ending writes loads cleanly. (The other endings, started by the test aid, did not write.)

**Not verified:** the exe on Windows (the user confirmed the SA2 Congratulations fix of build 51 there). Other characters' Super palettes
were not stress-tested.

## Build 51 (2026-11-16): SA3 hubs and Chaos Angel outdoor, native credits and bonus stages, endings crash test

**Why:** reported on build 50. (1) The SA3 hub ("level select") backgrounds showed garbage blocks: the hub sky map is clean only in rows
0..199, and the 240-line view reached rows 200..255 (red/cyan tiles that other layers overwrite) at the bottom, or wrapped to them at the top.
(2) Chaos Angel outdoor wasn't framed right: the pillars' bottoms showed (their art ends at map row ~440 with nothing below), because the wide
view anchors the background 40 lines higher than the GBA. (3) The SA3/SP credits were stretched to the wide view and tiles showed around the slides.
(4) Request: crash test every ending (normal and Super/true) in all four ROMs.

**What changed**
- `runtime/bgprog.c`, `runtime/ppu.c`: fit mode N. The layer is drawn exactly as the GBA drew its 160 lines, scaled 1.5x. Used for hubs 1-7
  (`SA_HUBZOOM_OLD=1`) and Chaos Angel outdoor `sub_8050EE4`, BG0 + BG3 (`SA_Z7ZOOM_OLD=1`). Deviation from the decomp (its 1:1 output shows the garbage rows).
- `runtime/widescreen.c`: SA3/SP credits (`gameMode == GAME_MODE_CREDITS_DEMO`) and bonus stages (acts 8 and 9) run at the native view
  (`SA_CREDITS_OLD=1`, `SA_BONUSWIDE_OLD=1`). The bonus arenas showed backdrop and empty space past their walls in the wide view.
- `runtime/widescreen.c`: in the native view, a redirected layer whose control word changed is drawn from VRAM, not the stage's stale wide buffer
  (`SA_WSINFO_OLD=1`). Found by the ending test (an ending set up right after a wide stage showed the stage's map).
- `runtime/mem.c`, `cpu.c`, `bios.c`, `gba.c`: BIOS open bus. **SA2's normal ending hung forever at "Congratulations"**: the game calls
  `UpdateSpriteAnimation(NULL)` there (decomp `BUG_FIX` note), reading a sprite from address 0. The runner returned zeros, the real GBA
  returns the BIOS's last prefetched opcode; with zeros the animation loop never ended. `SA_BIOSBUS_OLD=1`.
- Headless test aids: `SA_ENDING`, `SA_STUB`, `SA_REGDUMP`, `SA_NOSUPERPROF`; `tools/dev/ending.sh`, `stub.py`, `hub.sh`, `ab.sh`.

**Verified (headless, the user's ROMs and saves)**
- Hubs 1-7 (SA3) and hub 3 (SP), with the player running both ways: no garbage rows, sky top to bottom. Chaos Angel acts 1-3: outdoor pillars run
  off the bottom as on the GBA; interior unchanged.
- Endings, 36000 frames each, all reach the credits' end and return to title and demos: SA1 normal + Extra, SA2 normal (from XX) + extra (from True
  Area 53), SA3 normal (Tails) + true, SP normal + true. The whole SA3/SP ending and credits stay native. Again under ASan/UBSan with the Super cheat
  on: no memory errors (only shifts of negative values in apu/bios/bgprog, harmless).
- Identity: intro, title and menus 31/31 identical to v50 in sa1, sa2, sa3, sp. Gameplay A/B, zones 1-7 act 1 of all four ROMs (10 frames each): identical
  to v50 except Chaos Angel (outdoor background only, as intended).
- `make test-super-sonic test-cheats test-launcher check-sdl-syntax` pass; `make win` builds.

**Not verified:** the exe on Windows. Endings reached by the test aid, not by beating the final bosses. Bonus stages entered by forcing the level.
Super forms by eye.

## Build 50 (2026-11-09): Super Amy gold with red eyes

**Why:** Amy's Super palette (a whiter pink) was too close to her normal colours.

**What changed:** `runtime/super_sonic.c`. Amy's pink fur now uses Super Sonic's own gold ramp, and the green-to-red eye rule now also covers Amy.
Her player palette is the same in SA1, SA2 and SA3/SP (SA1 obj pal 7, SA2 pal 27, SA3 pal 72), so one mapping covers every game:
shadow (23,4,10) -> (25,12,0), mid (29,8,19) -> (31,23,0), highlight (31,19,23) -> (31,31,0), eyes (0,21,0) -> red (31,6,4).
Her red dress (21,0,0)/(31,0,0), skin (31,21,10), gloves, shoes and outlines are unchanged. `SA_AMY_OLD=1` = build 49 colours.

**Verified:** `make test-super-sonic` asserts Amy's three shades equal Sonic's three gold steps, contain no blue, and get brighter in order,
and that her dress and skin stay. All 16 entries of her real palette were run through the mapping: only the three fur pinks change
(plus the eyes, through the same rule as Sonic). Not seen in the SDL build (the headless runner does not drive Super).

## Build 49 (2026-11-09): SA2 boss backgrounds

**Why:** reported on build 48. In the SA2 Leaf Forest boss, the top 40 lines showed the background map's garbage rows (the strip below map row 240).
The boss acts use their own background routines, which build 48 had not ported. The extra lines fell back to the ROM's line-0 registers,
which wrap into rows that hold no art. The build 48 scan only covered acts 1 and 2.

**What changed**
- `runtime/bgprog.c`: line programs for all SA2 boss acts: Leaf Forest (`StageBgUpdate_Zone1ActBoss` + `HBlankCB_801E434`), Hot Crater
  (Zone2Acts12 with timer arguments), Music Plant (static), Ice Paradise (`StageBgUpdate_Dummy`, static), Sky Canyon (`Zone5ActBoss` +
  `HBlankCB_BgUpdateZone5ActBoss`, table continued past line 159), Techno Base (`Zone6ActBoss`), Egg Utopia (`Zone7BgUpdate_Inside(gStageTime, 945)`).
- Lines written by HBlank callbacks from a timer are recomputed at frame composition (the callback reads the timer while the frame is drawn).
- SA2 boss acts: routine arguments that are timers/constants are not shifted by the wide view.
- Headless: `SA_SA2BOSS=1` runs SA2 Boss Time Attack; `SA_LVLOG=1`.

**Verified:** every SA2 boss, Boss Time Attack, 1020-1260 frames each. Self-check pass rate: Leaf Forest 99.2%, Hot Crater 99.4%,
Music Plant 100%, Ice Paradise 97.1%, Sky Canyon 97.4%, Techno Base 99.9%, Egg Utopia 95.5%. Misses are the post-defeat menu and transition frames,
which use the ROM's lines. Every boss checked by eye: no garbage rows, sky at the top of the Leaf Forest boss. Menus are pixel-identical to v47
(31/31). Act programs are unchanged.

## Build 48 (2026-11-09): backgrounds rebuilt from the decompilations; Super Sonic float lift

**Why:** v47 filled the extra 80 lines and 186 columns of the 426x240 view by mirroring, reflecting, and a per-level uniform zoom. The
games only compute background scroll for 160 lines, so parallax bands froze at the edges, the scenery was mirrored, and the Secret Base light
bars stopped at line 160. Full-height windows were clipped to 160 lines, which made the black bands in Secret Base.

**What changed**
- New `runtime/bgprog.c`: per-stage line programs ported from SAT-R sa2 (SA1 + SA2) and sa3 for every zone and act of SA1, SA2, SA3 and SP,
  including the SA3 hubs and bonus stage. Each is self-checked against the ROM every frame and evaluated again at 426x240 the way the decomp's
  widescreen build does it.
- `runtime/ppu.c`: deferred frame composition from per-line snapshots (registers and palette), the full-height window rule, searchlight
  rays from the game's beam task, fit modes U and V for the two zones whose art ends before 240 lines, and the water-surface palette rule.
- The v47 heuristics (`layer_seamless` mirror, vertical and edge reflect, `bg_zoom_level`) no longer run. They stay behind `SA_BG_LEGACY=1`.
- `runtime/super_sonic.c`: SA2/SA3/SP top-speed float frames sit 3 px higher (`SA_SUPER_LIFT`, default 3).
- Headless runner: `SA_UNLOCKALL` also unlocks SA1 Time Attack courses; `SA_FORCELEVEL` / `SA_FORCEFROM` for SA1.
- Packaging: `HANDOFF.md` plus this file, and win and src zips (Rush convention). Dev scripts are in `tools/dev` (src zip only).

**Verified (headless, the user's ROMs and saves)**
- Identity: intro, title and menus are pixel-identical to v47 (31/31 frames each for sa1, sa2, sa3 and sp).
- Self-check pass rate per zone, 1800-2160 frames each: SA1 99.9-100%, SA2 97.7-99.9%, SA3/SP 99.8-99.9%. Misses are act start, death and transition frames,
  which use the ROM's own lines.
- Snap check per map row: Neo Green Hill, Secret Base 1, Casino Paradise, Ice Mountain, Angel Island, Egg Rocket 2, Leaf Forest,
  Music Plant, Sky Canyon, Route 99, Sunset Hill, Ocean Base, Toy Kingdom, Twinkle Snow and Cyber Track have 0 snaps. Secret Base 2, Hot Crater,
  Egg Rocket 1, Ice Paradise and Techno Base snap at the ROM's own rate (their effects). Egg Utopia (death camera; the pixels show
  the starfield unchanged, so it is a metric artifact) and Chaos Angel act 1 (water-ripple bands from the decomp formula, rows not on the GBA screen
  in that run) were checked by hand.
- Every zone's montage reviewed: no mirrored or reflected scenery, no garbage rows, no black bands. Secret Base beams run the full height.
- `make test-super-sonic test-cheats test-launcher check-sdl-syntax` pass. `make win` builds `sa3wide.exe`.
- Speed: about 5-8% more host time per frame on a real stage, about 5 ms per frame, well inside 16.7 ms.

**Not verified:** the exe on Windows. Super Sonic's lift by eye (the headless runner doesn't drive Super). SA1 Cosmic Angel in normal play
(forced-level test only). SA2 results and SA3 bosses re-captured.
