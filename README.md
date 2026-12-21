[README.md](https://github.com/user-attachments/files/36641216/README.md)
# Sonic Advance Trilogy Widescreen Super Edition

**Sonic Advance, Sonic Advance 2 and Sonic Advance 3** (Game Boy Advance), plus the **Sonic Advance 2 SP** and **Sonic Advance 3 SP** fan hacks, on Windows PC in a **426×240 (16:9) view**: wider *and* taller than the GBA's 240×160. It also has **Super forms for every character in every game**, cheats, custom controls and a five-game launcher, all in one Windows program. Current build: **59**.

The games run from your own cartridge images on an ARM7TDMI interpreter written for this project. ROM-specific hooks, which find each game by its header and machine-code signatures, widen the camera, the culling and the HUD. A renderer then draws the extra area, using each stage's own background routines (ported from the [SAT-R decompilations](https://github.com/SAT-R)) so the layers scroll exactly as they do on the GBA. Nothing is mirrored, stretched or invented.

**No game data is included:** no ROMs, BIOS or saves. You need your own copies of the games.

---

## Features

### 16:9 view in every 2D stage
- **426×240 gameplay view:** about 1.8× the width and 1.5× the height of the original screen, matching the framing of the decompilations' own widescreen build.
- **Tile layers stream the extra columns and rows**, and sprites aren't culled at the old 240×160 edges. Rings, enemies and objects are drawn across the whole view.
- **The HUD moves to the new corners.** Big foreground objects, such as tunnel covers, are drawn in place at full width.
- **Backgrounds come from each stage's own background routine.** Every stage's background code is ported to C and runs twice each frame:
  - once at the GBA's size, where it must reproduce the ROM's own output exactly (a self-check every frame; a layer that fails falls back to the ROM's own picture for that frame)
  - once at the full 426×240 view, as the decompilations' widescreen build does
  
  Parallax bands, HBlank effects, searchlight beams, SA3's water sway and full-screen windows all extend correctly.
- **Covers all three games and both SP hacks:** every zone and act, the boss acts, SA3's hubs and Chao Playground, Chaos Angel and the bonus stages.
- **Special views stay native:** boss fights where the game zooms in, the final stages, special stages, menus, cutscenes, endings and credits show the original 240×160 picture, centred and scaled.
- **Two places use scaled art**, because their art ends before 240 lines. Each is documented and can be switched back:
  - SA1 Angel Island and SA3 Sunset Hill: scaled uniformly from the GBA's own picture
  - SA1 Egg Rocket act 2: remapped line by line
  
  The SA3/SP hub skies and the Chao Playground sky are drawn from the GBA's own picture, scaled 1.5×, because their maps hold nothing beyond what the GBA shows.
- **Other view options:** `--view wide` gives 16:9 at the native height (284×160), `--view native` the original 240×160, and `--aspect` another shape.

### Super forms for everyone
- **Super Sonic in every game, including both SP hacks.** In Sonic Advance (SA1) he uses the ROM's own Super Sonic art. In SA2 and SA3 his top-speed float frames are repacked from the game's sprites.
- **Super Tails, Knuckles, Amy and Cream**, each recoloured:
  - Tails: solar gold
  - Knuckles: hot pink
  - Amy: Super Sonic's gold palette
  - Cream: orange-gold fur
  
  All four pulse once a second. Eyes turn red in every animation and colour bank.
- **How to transform:** with 50 rings or more, press B in the air. Super forms unlock with all seven Chaos Emeralds, or straight away with the cheat.
- **Rings drain while Super**, and Super Sonic is invincible, without the normal invincibility flicker or music.

### Cheats (F1 menu)
- **Unlimited rings, unlimited lives, all Chaos Emeralds and Super forms**, in all five games. Cheats are off by default.

### Sonic Advance 2 SP
- **A fifth game in the launcher**, between Sonic Advance 2 and 3. It gets every Sonic Advance 2 feature: the widescreen view and backgrounds, Super forms and cheats.
- The hack's own rule change is kept: special stages open with **5 special rings instead of 7**. The port reads this number from the ROM.

### Launcher and PC features
- **One program for all five games** (SA1, SA2, the SA2 SP hack, SA3 and the SA3 SP hack). The launcher finds each ROM beside the exe, in its `roms/` folder or in the current folder. Each one is identified by its header, so file names don't matter.
- **Drag a `.gba` onto the launcher** to add a ROM stored elsewhere. Paths and the last game played are remembered in `launcher.cfg`.
- **F2 in a game returns to the launcher.** The game saves first.
- **Saves** are `<rom file>.sav` next to each ROM. ROMs are never modified.
- **Custom controls:** the launcher's CONTROLS screen (`C`, or Y on a controller) rebinds every GBA button, with two keyboard keys and two controller inputs each. Controller inputs can be buttons, stick directions or triggers (XInput / SDL game controllers). Keys are labelled as they are on a keyboard. The bindings apply to all five games and are saved in `controls.cfg`. Delete that file to get the defaults back.
- **Keyboard and gamepad**, fullscreen (F11), vsync, nearest or linear scaling, a 60 FPS lock, and audio rewritten to match mGBA's behaviour.

---

## Getting started (Windows)

1. Download the latest release and extract it.
2. Put your ROMs (`.gba`) next to `sa3wide.exe` or in a `roms` folder beside it. Any file names work:
   - Sonic Advance (header code `ASO`)
   - Sonic Advance 2 (`A2N`)
   - The Sonic Advance 2 "SP" hack (an oversized `A2N` ROM)
   - Sonic Advance 3 (`B3S`)
   - The Sonic Advance 3 "SP" hack (an oversized `B3S` ROM)
3. Run `sa3wide.exe` and pick a game. To skip the launcher, start it with a ROM: `sa3wide.exe "Sonic Advance 2.gba"`.

**Releases tested:** the widescreen background programs were matched against the SAT-R decompilation builds, which means Sonic Advance 2 (Europe) and Sonic Advance 3 (Europe). The Sonic Advance 2 SP hack (v1.02) is built on the Europe code at the same addresses. The Sonic Advance 3 SP hack (v1.03) is located by code signature. Other releases are recognised and play, but their backgrounds may fall back to plainer behaviour.

If you upgrade, extract a new release over your folder. Your ROMs, saves, `launcher.cfg` and `controls.cfg` aren't in the zip, so they're kept. A `launcher.cfg` from build 58 or older is converted to the five-game layout automatically.

## Controls

These are the defaults. Change them in the launcher's CONTROLS screen (`C` key or Y on a controller). The new bindings apply to all five games.

| GBA | Keyboard | Gamepad |
|---|---|---|
| D-pad | Arrow keys | D-pad / left stick |
| A | X or Space | A |
| B | Z | B or X |
| L / R | A / S | LB / RB |
| Start | Enter | Start |
| Select | Right Shift or Backspace | Back |

| Key | Action |
|---|---|
| F1 | Menu: vsync, unlimited rings, unlimited lives, all Chaos Emeralds, Super forms |
| F2 | Back to the launcher (the game saves first) |
| F11 | Fullscreen |
| Esc | Quit (or close the menu) |
| In the launcher | Up / Down select, Enter play, C controls, F5 rescan |
| In CONTROLS | Arrows / D-pad move, Enter / A rebind, Del / X clear, Esc / B back (saves) |

## Command line

```
sa3wide [options] [game.gba]
  --launcher                      always show the launcher first
  --view zoom|wide|native         zoom (default): 426x240 in levels; wide: 16:9 at native height; native: 240x160
  --aspect 16:9|16:10|21:9|4:3|3:2
  --scale N  --fullscreen  --fps N  --no-vsync  --linear  --save FILE  --perf
```

### Launcher posters
The launcher shows `assets/poster1.bmp` to `poster5.bmp` (24-bit BMP, any size, shown at 9:16) for SA1, SA2, SA2 SP, SA3 and SA3 SP. The Windows release ships the games' cover art. The source repository has plain title cards in their place. You can replace either with your own pictures.

---

## Building from source

**Windows (MSYS2 MINGW64):**
```sh
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-SDL2 make
make              # then copy SDL2.dll next to sa3wide.exe
```

**Cross-building the Windows exe on Linux** (MinGW-w64 and the SDL2 MinGW development files):
```sh
make win SDL2_WIN_INC=<SDL2 mingw headers>/include/SDL2 SDL2_DLL=<path to SDL2.dll>
```
Rebuilt from this source with GCC 13 (`x86_64-w64-mingw32-gcc-posix`) and the release's `SDL2.dll`, the exe is byte-identical to the released one apart from the PE timestamp and checksum.

**Tests and tools (Linux):**
```sh
make headless                                             # sa3headless: the window-less runner the test scripts use
make test-super-sonic test-cheats test-launcher test-controls check-sdl-syntax
```
`tools/dev/` holds the test gate: Time Attack zone runs, identity checks, background sweeps, snap checks, map dumps and ending runs. The scripts expect your ROMs in `roms/`, or set `SA_ROMS=<dir>`. See [`tools/dev/README.md`](tools/dev/README.md).

### Source layout
| Path | What it is |
|---|---|
| `runtime/cpu.c`, `cpu_exec.h` | ARM7TDMI interpreter |
| `runtime/mem.c`, `bios.c`, `gba.c` | Memory map, DMA, timers, flash saves, BIOS emulation (no BIOS file needed), frame loop |
| `runtime/widescreen.c` | Game detection, signature-based hooks, camera, culling and HUD widening, native-view switching |
| `runtime/ppu.c` | Renderer: deferred 240-line composition, windows and blending, fit modes |
| `runtime/bgprog.c` | Background line programs ported from the decompilations, with the per-frame self-check |
| `runtime/super_sonic.c` | Super forms: per-game profiles, palettes, SA1 ROM art, SA2/SA3 sprite repacking |
| `runtime/apu.c` | GBA audio (DirectSound and PSG) |
| `runtime/launcher.c`, `main_sdl.c` | Launcher and SDL2 front end |
| `runtime/controls.c` | Custom key and controller bindings, the CONTROLS screen |
| `runtime/main_headless.c` | Headless test runner |
| `HANDOFF.md`, `docs/ADDENDUM.md` | Current technical state and per-build change history |

---

## Release history (recent)

| Build | Change |
|---|---|
| 59 | Sonic Advance 2 SP hack as a fifth game (every SA2 feature); custom keyboard and controller bindings for all games (launcher CONTROLS); SA3/SP Chao Playground garbage above the room fixed |
| 58 | Super Tails, Knuckles, Amy and Cream pulse once a second between a mid and a bright tone |
| 57 | Tunnel covers and big foreground objects drawn in place at full width; enemies near the edges no longer jump to the corners |
| 56 | Backgrounds hold still and stay correct while paused; Super Sonic's eyes red in every animation (SA2/SA3/SP) |
| 55 | SA3/SP zone-select room: zone screens stay on their monitors, and the view stays wide |
| 54 | Every stage swept for background rows only the wide view reaches; SA3/SP Sunset Hill sky without the green strip |
| 53 | SA2 Leaf Forest: no blue/lime strip at the bottom with a low camera |
| 52 | Super Sonic's eyes stay red in every colour bank |
| 51 | SA3/SP hubs and Chaos Angel from the GBA's own picture; endings and credits native; SA2's normal ending no longer hangs |
| 50 | Super Amy turns gold with red eyes |
| 49 | SA2 boss-act backgrounds ported (no garbage rows at the top) |
| 48 | Backgrounds rebuilt from the decompilations' line programs for every game; searchlights, water and windows at full size |
| 45–47 | Native view for boss fights and final stages |

The full history is in [`docs/ADDENDUM.md`](docs/ADDENDUM.md) (build 48 on) and [`docs/DEVELOPMENT_LOG.md`](docs/DEVELOPMENT_LOG.md) (earlier builds).

## Known limits

- **Pop-in near level ends.** Objects use the games' own ±128-pixel spawn windows, so a strip of up to about 58 pixels can show late pop-in near a level's start or end.
- **Self-check fallbacks:** on 0–5% of frames (act start, death, transitions) a background layer falls back to the ROM's own picture for that frame.
- **Not tested:**
  - multiplayer
  - SA1 Cosmic Angel in normal play (only by forcing the level)
  - SA2 bosses in story mode (only through Boss Time Attack)
  - Sonic Advance 2 SP's special stages, bosses and endings, and Super forms other than Sonic there
  - the Chao Playground's indoor parts and the Chao map
- **The Windows exe hasn't been run by the developer's test setup.** It's cross-built and checked headless on Linux. That includes the CONTROLS screen: rebinding with a real keyboard and XInput controller is covered by unit tests and screen renders only.

## Credits

- **[SAT-R](https://github.com/SAT-R)**, for the Sonic Advance 1 & 2 (`sa2`) and Sonic Advance 3 (`sa3`) decompilations. The background routines, symbol addresses and widescreen framing used here come from their work.
- **[mGBA](https://mgba.io)**, as the reference the audio was written against (no mGBA code is included).
- **SDL2** (zlib licence) for the window, input and audio.

## Licence

This repository doesn't include a licence for its own code yet.

## Legal

Sonic the Hedgehog, Sonic Advance, Sonic Advance 2 and Sonic Advance 3 are trademarks of SEGA. Game Boy Advance is a trademark of Nintendo. This project is not affiliated with or endorsed by SEGA, Nintendo, SAT-R or the authors of the SP hacks, and it contains no ROMs, BIOS, saves or art taken from the games. The launcher posters in the Windows release are the games' cover art, © SEGA.
