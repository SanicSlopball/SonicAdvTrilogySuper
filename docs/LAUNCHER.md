# Game launcher

`runtime/launcher.c` is SDL-free (identify, scan, config, draw) and unit-tested; `main_sdl.c` provides the window and input.

* Identification: header game code at 0xAC. `ASO*` = SA1, `A2N*` = SA2, `B3S*` = SA3, and a `B3S*` ROM over 16 MB = SA3 SP (same rule as `ws_select_rom`).
* Search order: program folder, `<program folder>/roms`, `./`, `./roms`; remembered paths in `launcher.cfg` win over scan results and are re-checked on load (a deleted or swapped ROM is forgotten).
* Return to launcher (F2): the frontend exits its loop (save flushed), then re-executes itself with `--launcher`, dropping the ROM argument and any `--save` path. This gives each game a fresh process, so no state (hook tables, caches, Super Sonic trampolines) leaks between games.
* Not verified here: the SDL window, input and re-exec were only syntax-checked (no SDL2 in the build container) and the Windows `_execvp` path is untested. The launcher picture was rendered from the same draw routine used by the window.

## Widescreen fix shipped with this build
SA2 HUD sprites are now relocated as touching groups (`render_objs` in `ppu.c`). Before, each priority-0 sprite was sent to a corner by its own centre, so the centred timer split (`1:22:67` showed as `:22:6` in the middle with `1` and `7` at the screen edges). Checked headless on SA1, SA2 and SA3 stage starts. A suspected SA1 sky seam was investigated; the mirrored alternative looked worse, so it was left unchanged.

## Layout / posters
Game tabs sit in a compact column on the left; the right side shows the four box-art posters as 9:16 tiles
(`assets/poster1..4.bmp`, 24-bit BMP, any size; box-filtered at load). The selected game's poster is highlighted,
others are dimmed. Missing art falls back to a "NO ART" tile.
