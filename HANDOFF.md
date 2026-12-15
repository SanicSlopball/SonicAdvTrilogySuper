# Sonic Advance Trilogy Wide: HANDOFF (current as of build 58, 2026-11-22)

This file is always current. What changed in each build is in `docs/ADDENDUM.md` (one entry per build, newest first).
The older per-version notes `docs/V*.md` are kept for history only.

## What the port is
A GBA recompilation-style runner for Sonic Advance 1, 2, 3 and the SA3 SP hack, with a 426x240 (16:9) gameplay view.
One exe (`sa3wide.exe`) and a launcher; ROMs, BIOS, saves and `launcher.cfg` live beside it (not shipped).

## Standing rules (carried over from the Rush ports)
- Remove limits instead of working around them, and use only the games' own art. Don't mirror, reflect or invent scenery.
- Match the SAT-R decompilations' widescreen build (`WIDESCREEN_HACK`, `DISPLAY_HEIGHT 240`) first. Deviate only where the decomp's own output is
  visibly broken, and list every deviation below.
- Stop breaking things. Before every build, run an A/B of old against new on the same inputs (gate, below). Every new rule ships with an `*_OLD=1` switch.
- Use only the user's ROMs, saves and states. Reproduce an issue before asking for a state.
- Each build ships as two zips: **win** (exe + SDL2.dll + assets + README + HANDOFF, no dev scripts) and **src** (everything, including `tools/dev`).

## Backgrounds (build 48 design)
- **Line programs** (`runtime/bgprog.c`): each stage's background routine (`StageBgUpdate_*` in SA1/SA2, `sub_8050xxx` in SA3) is
  ported from the decomp as a pure function. It runs twice per frame:
  - **native** (240x160): must reproduce what the ROM wrote for lines 0..159. This is the self-check, run every frame. A layer that fails is
    drawn 1:1 from the ROM's own registers for that frame.
  - **wide** (426x240): the decomp's widescreen version of the same routine: loops run to 240, camera at the top-left of the wide
    view, and the decomp's clamps (Hot Crater `camFracY <= 153`, Secret Base `512 - DISPLAY_HEIGHT`, `256 - DISPLAY_HEIGHT`) and remaps
    (Sky Canyon and Egg Utopia exterior `originalLine`).
- **Parallax bands are keyed by map row, not screen line**, so the extra lines show more map rows at each row's own speed
  (Music Plant is the reference case). The HBlank callbacks are ported too.
- **Deferred composition** (`runtime/ppu.c`): per-line register and palette snapshots are taken while the GBA draws its 160 lines, and all 240
  canvas lines are composed at frame end. `SA_LIVE_PPU=1` draws live as v47 did.
- **Windows:** full-height windows (`WIN_RANGE(0,160)`) cover the extra lines. Searchlights (SA1 Secret Base, SA2 Ice Paradise)
  use the beam task's own rays (`Task_SpotlightBeam`) across the whole view. They fall back to fitting the visible edges when the rays don't match.
- **Water:** in SA3 the water task's BG3 sway is re-applied at full height. When the surface is above the GBA screen, rows above it use the stage's
  normal palette (`gBgPalette` / `gObjPalette`) instead of the underwater one.
- **Deviations from the decomp** (its own 1:1 output would show VRAM garbage):
  - SA3/SP Sunset Hill (build 54): BG3 is one 240x160 picture at 0,0 (columns 240..255 a green strip, rows 160+ a green dither); BG3 and the palm
    layer BG0 use fit mode U like Angel Island. `SA_SHZOOM_OLD=1`.
  - SA1 Angel Island: BG3 and the cloud overlay hold one 240x160 picture with nothing beyond it. They are drawn scaled uniformly 1.775x,
    nearest-neighbour, from the program's native origin (fit mode U). These layers have no per-line scroll. `SA_AIZOOM_OLD=1` = 1:1.
  - SA1 Egg Rocket act 2: the art is 232 rows (rows 232+ are garbage) and does not repeat. Canvas line L shows art row L x 232/240 with that
    row's own band scroll (fit mode V, the decomp's Sky Canyon method). The layer's 72 px vertical drift over the act is dropped. `SA_ERREMAP_OLD=1`.
  - SA1 Neo Green Hill water rows and SA2 Leaf Forest: the decomp loops stop at a hard-coded line 159. The last band's formula is continued.
  - Build 51, fit mode N (`render_native_zoom`): the layer exactly as the GBA drew its 160 lines (each line's own HOFS/VOFS from the
    snapshots), scaled 1.5x uniformly, GBA screen centre at the view's centre. Used where the art ends just past what the GBA shows:
    SA3/SP hubs 1-7 (sky map clean only in rows 0..199; `SA_HUBZOOM_OLD=1`) and Chaos Angel outdoor (`sub_8050EE4`, BG0+BG3 in the lower half
    of a 256x512 map, pillars end at row ~440; `SA_Z7ZOOM_OLD=1`). It does not need the self-check to pass.
  - SA2 Leaf Forest (build 53, acts and boss): both maps hold art in rows 0..239 only (240..255: a blue / lime strip). BG0 VOFS is clamped
    so the last line is row 239 (the decomp's Secret Base kind of clamp; the layer drifts 1 px per 512 px); BG3's lower part repeats every
    16 rows exactly, so rows past 239 show the same row 16 up (`lf_v0`, `lf_bg3_rows`). `SA_LFCLAMP_OLD=1`.
- **SA2 boss acts** (build 49) have their own routines (`StageBgUpdate_ZoneNActBoss`, Ice Paradise uses `StageBgUpdate_Dummy`). They are ported
  like the acts: static and timer-driven layers are anchored at the top-left of the wide view, as the decomp draws them. Lines that an HBlank
  callback writes from a timer while the frame is drawn (Leaf Forest boss `HBlankCB_801E434`, Sky Canyon boss
  `HBlankCB_BgUpdateZone5ActBoss`) are recomputed at frame composition from the timer's value then. The Hot Crater and Egg Utopia bosses call the act routines
  with the stage timer instead of the camera; those arguments are not shifted for the wide view.
- **Native views are untouched:** title, menus, special stages, title cards, SA2 results, all bosses that go native (v45-v47), and final stages.
  Build 51 adds: SA3/SP bonus stages (acts 8/9, single-screen arenas; `SA_BONUSWIDE_OLD=1`) and the SA3/SP credits, which replay stage
  scenes with `gStageData.gameMode = GAME_MODE_CREDITS_DEMO` (2) (`SA_CREDITS_OLD=1`). The endings before them already ran native (levels 71/72).
- **SA3/SP zone-select room (level 1, build 55):** its zone screens are priority-0 sprites in the top band at x >= 48 (GBA screen). They are
  level objects there: not moved by the HUD rules (`room_world_spr`, `SA_ROOMSPR_OLD=1`), and the title-card detector is off in that room (the
  row of screens is wider than 150 px and read as a card banner, dropping the view to native for 70 frames; `SA_ROOMCARD_OLD=1`). Fit mode N
  is now also limited to layers that passed the self-check this frame (`SA_NZOOMCHK_OLD=1`).
- **Sprites: HUD vs level objects (build 57, `runtime/ppu.c`).** Priority-0 sprites are grouped into blocks (touching, same palette). A block is HUD
  only if it lies in a top/bottom band, is at most 48 px tall, and (while the stage timer runs) is on the GBA screen; everything else is a level
  object and is never moved to the wide view's corners/edges (`SA_HUDGROUP_OLD=1`). The title-card detector only runs while the stage timer
  stands still (cards, act banners, pause); timers matched to the HUD: SA1 0x03005034, SA2 0x03005490, SA3/SP 0x0300094E (u16)
  (`SA_CARDTIMER_OLD=1`). `SA_LVLDBG=1` prints the blocks.
- **Pause (build 56):** no age limit on the last line-program run; the per-layer self-check still compares it with what the GBA draws, so a
  paused frame keeps the wide output (before: after 30 paused frames the ROM's 160-line registers were stretched, `SA_PAUSEBG_OLD=1`).
  Test: `ZR_PATTERN=pause` in `zone_run.py`.
- **Stale wide buffer guard (build 51):** in the native view a layer whose BGxCNT changed since it was redirected is drawn from VRAM
  (`SA_WSINFO_OLD=1`). Without it a cutscene set up straight after a wide stage could show the stage's old wide map.
- **BIOS open bus (build 51, `runtime/mem.c`, `cpu.c`):** a BIOS read from outside the BIOS returns the last BIOS prefetch (0xE129F000 at start,
  0xE55EC002 after an IRQ, 0xE3A02004 after an SWI), as on hardware. SA2's normal ending calls `UpdateSpriteAnimation(NULL)` at "Congratulations"
  (a game bug the decomp marks `BUG_FIX`); with zeros its animation loop never ended and the game hung there. `SA_BIOSBUS_OLD=1`.

## Gate (run before every build; scripts in `tools/dev`)
0. Junk check (build 54): `rowsweep.sh` per act (`SA_ROWSWEEP=<frame>`): sweeps the camera over the act's whole range (gCamera minX..maxX,
   minY..maxY) through the line program and lists the map rows and columns only the wide view can reach, with map dumps. Look at those rows in
   the map. Routes alone miss strips that need a low camera (Leaf Forest, build 53).
1. `identity.sh OLD NEW GAME 1500 50`: intro, title and menus must be pixel-identical (sa1, sa2, sa3, sp).
2. `scan.py`: every zone and act; self-check pass rate per program (`SA_BGLOG=1`) plus a montage to look at.
3. `snapone.sh`: snap check (`SA_SNAPLOG=1`), per map row. It compares the wide view's snap rate with the ROM's own native rate; a zone fails when the wide
   view snaps and the ROM does not.
4. `make test-super-sonic test-cheats test-launcher check-sdl-syntax` and `make win`.

Endings (build 51): `tools/dev/ending.sh CASE OUT FRAMES` starts each ending through the game's own routine (headless test aids `SA_ENDING`,
`SA_STUB`, see `tools/dev/README.md`): sa1n/sa1x (Congratulations / Extra), sa2n/sa2x (final / extra), sa3n/sa3t, spn/spt (normal / true).
All eight run to the credits' end and back to the title and demo (36000 frames), and under ASan/UBSan with the Super cheat on: no memory errors.

Build 48 results: identity 31/31 identical in all four ROMs. Self-check passes on 97-100% of frames in every zone (misses are act
start and transition frames, which fall back to the ROM's lines). Snaps: none in the wide view beyond the ROM's own effects. Five zones snap at the same rate as the ROM:
Secret Base 2 bars, Hot Crater lava, Egg Rocket 1, Ice Paradise snow, Techno Base overlay. Egg Utopia's death-camera hits were checked pixel by pixel: the
starfield is unchanged, so it is a metric artifact. Chaos Angel's water-ripple bands are the decomp formula.

## Debug switches (read once, cached)
`SA_BG_LEGACY=1` (v47 mirror/reflect/zoom fills), `SA_BGP_OFF=1` (no line programs), `SA_BGP_NOCLAMP=1`, `SA_BGLOG=1` (self-check
report), `SA_SNAPLOG=1`, `SA_WIN_OLD=1`, `SA_BEAM_FIT=1` (fit beams from visible edges only), `SA_WATERTOP_OLD=1`, `SA_AIZOOM_OLD=1`,
`SA_ERREMAP_OLD=1`, `SA_LIVE_PPU=1`, `SA_SUPER_LIFT=0..6` (Super Sonic float lift, default 3), `SA_WATERLOG=1`, `SA_WINDUMP=<frame>`,
`SA_BGDUMP=<prefix>` (dump BG0/BG3 maps), build 51: `SA_HUBZOOM_OLD`, `SA_Z7ZOOM_OLD`, `SA_CREDITS_OLD`, `SA_BONUSWIDE_OLD`, `SA_WSINFO_OLD`, `SA_BIOSBUS_OLD`, build 52: `SA_EYEBANK_OLD`, build 53: `SA_LFCLAMP_OLD`, build 54: `SA_SHZOOM_OLD`, build 55: `SA_ROOMCARD_OLD`, `SA_ROOMSPR_OLD`, `SA_NZOOMCHK_OLD`, build 56: `SA_PAUSEBG_OLD`, `SA_EYESLOT_OLD`, build 57: `SA_HUDGROUP_OLD`, `SA_CARDTIMER_OLD`. Headless test aids: `SA_UNLOCKALL=1`, `SA_FORCELEVEL=<n>` with `SA_FORCEFROM=<frame>` (SA1), `SA_SA2BOSS=1` (SA2 Boss Time
Attack: `zone_run.py ... sa2 1 <k>` runs the boss of zone k), `SA_LVLOG=1` (print the current level), `SA_ENDING=frame:fn[:level]` (the task
running a stage background routine continues at ROM routine `fn`), `SA_STUB=addr:hex` (code written into the ROM copy), `SA_REGDUMP=frame`, `SA_NOSUPERPROF=1`, `SA_SAVEOUT=<path>` (where the headless runner writes the save at exit).

## Super Sonic
SA1 float frames were lifted in an earlier build. Build 48 lifts the SA2/SA3/SP top-speed float frames 3 px (`sar_pack`, feet row 61 -> 58).
If a pose would be cropped at the top of its 64x64 block, the lift is reduced for that pose and a message is logged.
Super Amy (build 50, all games): her pink fur ramp takes Super Sonic's exact gold ramp (shadow (23,4,10) -> (25,12,0), mid (29,8,19) -> (31,23,0),
highlight (31,19,23) -> (31,31,0), with his shimmer) and her green eyes (0,21,0) turn red like his. Her red dress, skin and outlines stay.
`SA_AMY_OLD=1` = the previous whitish pink.
Eyes (build 52): the green-to-red eye swap runs in every bank the Super code recolours, not just the main one. SA2 (bank 1) and SA3/SP
(banks 0/2) hold a second copy of Sonic's palette the game draws him with on some frames; there his fur went gold but his eyes stayed green.
In those banks only the slot that holds the eye green in the main bank changes (another sprite's greens in a recoloured bank stay, e.g. SP
bank 5). `SA_EYEBANK_OLD=1`. During SA1's own transformation animation (first ~18 frames) Sonic is still blue with green eyes, as the ROM draws it.
Build 56: the eye slot is learned from the main bank (SA2/SA3/SP: slot 5) and swapped in every recoloured bank at that slot: the main bank
sometimes already holds the game's gold copy while the frame is drawn from a second copy (SA2 bank 1, SA3 bank 2). `SA_EYESLOT_OLD=1`.
Pulse (build 58): Tails, Knuckles, Amy and Cream pulse once a second between a mid and a bright tone (`super_character_palette_color` wraps `super_character_base_color`; clock = `super_sonic_frames` 0..59; `SA_PULSE_OLD=1` = static). Sonic is not pulsed. `ZR_CHAR=n` in `zone_run.py` picks the SA2 character (1 Cream, 2 Tails, 3 Knuckles, 4 Amy).
Headless can drive Super now (`ZR_PATTERN=superall` exercises idle, look, crouch, spin dash, brake, jump, trick): `ZR_PATTERN=super SA_CHEATS=9` (zone_run), `SA_EYECHECK=1` (every frame, every recoloured bank in use: reports
eye greens still shown), `SA_EYEDUMP=1`.

## Known gaps / not verified
- The Windows exe is cross-built; I have not run it on Windows. Super Sonic's lift is checked by the packing code, not by eye.
- SA1 Cosmic Angel isn't in the test save's Time Attack list. It was checked by forcing the level in the headless runner, not by play.
- SA2 results screens and SA3 bosses were not re-captured. SA2 bosses were tested through Boss Time Attack, not story mode. Their code path doesn't run line programs (native view), and the menus are pixel-identical.
- Multiplayer modes are not tested.
- Endings were started by the test aid, not by beating the final bosses; the paths after that point are the games' own. SA3/SP normal ending was
  run with Tails as leader (the test save sends Sonic to Nonaggression).
