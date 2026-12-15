# Super form + cheats: SA2, SA3, SP

Per-game `SuperProfile` (runtime/super_sonic.c) holds RAM layout and ROM entry points; an unknown ROM revision fails closed (no Super).

| | SA1 | SA2 (EU) | SA3 (EU) / SP (US) |
|---|---|---|---|
| player | scan, 0x03005A20 | 0x030059E0 | 0x030015C0 + idx*0x150 |
| rings | iwram 0x4FEC | 0x53F0 (u16) | 0x094C |
| lives | 0x5024 | 0x5448 | 0x0954 |
| emeralds | 0x517D | save ptr 0x5B60/64, +0x0C[char] | 0x0562 |
| Song id | 28 | 29 | 0x49 |

Cheats (menu): Unlimited Rings (88), Unlimited Lives, All Emeralds, Super Forms. The Super cheat now defaults OFF; Super is also available naturally once all 7 emeralds are owned (all games). Activation: fresh B press in the air with 50+ rings.

Audio: the old SA1 hooks pointed at M4A Stop/Continue instead of Start/Stop; fixed with real entry points per ROM. A music-manager window hides the invincibility flag while `Task_StageMusicManager` runs so the stage song is not swapped or volume-reset.

Verified headless only (song id, RMS, palette). Not verified: SA1 live behaviour after the hook fix, Cream palette, hazard collisions in SA2/SA3, SA3/SP lives/emerald cheat visually. B may collide with native B actions; SA3 end-of-act uses the ignore-input flag (can end Super early in cutscenes).

Natural unlock (SA2): any character holding all 7 emeralds unlocks Super for every character.

## Update (v-latest)
* Unlimited Rings now holds 88 (98 sat too close to 100 and kept triggering the 1-up jingle).
* Palette: every visible OBJ bank carrying the character's colour family is recoloured (not just one), fixing SA3 Route 99 / SA2 boss stages where the HUD icon was picked instead of the body.
* Reference palettes: Knuckles = crimson-magenta fur (b = r/3 + g), Tails = yellow/amber, Amy = static lilac-pink. Gloves/shoes untouched where they are outside the fur colour family.
* SA3/SP partner system: Super belongs to the lead (slot 0) only; it cannot be started while the partner is controlled.
* Special stages: wide view is disabled whenever DISPCNT is in BG mode 2 or higher (headless-untested: no special stage was reachable).
* Knuckles: fur is hot pink; only low-green reds count as fur, so the shoes stay unchanged.
* SA3 HUD: key/token counters (just below the ring HUD) now move to the corner like the rest of the HUD.
* Music tempo: SA3/SP now hook the M4A tempo call like SA1/SA2, and the music manager no longer sees the speed-shoes state while Super is active (headless-unverified).
* Amy: pink brightened ~40% toward white, dress stays red. Sonic: slightly brighter yellow. Tails: more orange-gold.
* Performance: removed a per-instruction getenv debug hook (it slowed emulation); HUD sprite grouping is computed once per frame; fast path when no Super recolor is active.

## Update: Sonic Advance 1 Super Sonic sprites (Sonic only)
- Transformation freeze: the ROM's own cutscene anim 398 (Sonic -> Super), compressed to the 28 freeze frames; the blue-to-gold ramp plays uncoloured.
- Top-speed run (anim 5, 4 frames): the ROM's own float anim 399 (4 frames), re-packed into Sonic's 64x64 rotating run object.
- Both are in-memory ROM edits in a verified zero run, active only while Super is active, undone on exit. Other characters use other anim ids and are untouched.
- SA2 / SA3 / SP: while Super is active, Sonic's 8 top-speed run frames are replaced with the game's own Super float frames (SA2 repeats two of its six; SA3/SP use eight). Verified in-game for SA2; SA3/SP only verified as packed sprite blocks, not yet in a live run.

## SP ROM variants (Undub and standard-voice v1.03)
Both SA3 SP builds fill the one SP slot. Their game code (`B3SE`) and size class (>16 MB) match, so the launcher, widescreen hooks and Super Sonic profile treat them identically. A byte comparison showed they differ only in the voice-sample data and its pointer tables; all code, sprite tables and the free ROM zone used by the run-sprite swap are identical. A headless run of both with the same save state and inputs produced identical frames (Super activation and widescreen included).

## Cream and Cheese palette (SA2 / SA3 / SP)
Only Cream's three fur ramp colours (cream, tan, brown shade) turn gold, keeping their shading; her orange dress, shoes and outlines are untouched. Cheese's six-step sky-blue ramp turns yellow. Both are matched by exact ROM colour values (identical in the SA2 and SA3/SP ROMs). SA2 also treats HUD sprites in the band just below the ring HUD (the gold star) as top-corner HUD, as SA3 does; unverified in a live run.

## Update: Cream brighter, both Cheese palettes, water view fix
* Cream's gold is a little brighter; Cheese's other ROM blue ramp (the (0,21,31)...(0,8,29) variant, used by his in-level palette) now turns yellow too, in SA2, SA3 and SP.
* Widescreen no longer drops to 4:3 where the water surface appears (SA2 Leaf Forest Zone 1). The water line is a strip of ~16 identical sprites, which the title-card detector mistook for a banner; sprites sharing one tile eight or more times are now ignored by that detector. Reproduced and confirmed fixed headlessly.

## Update: Cheese recolour removed, Super CPU cost trimmed (audio)
* Cheese keeps his normal colours; Cream's fur gold is unchanged.
* Reported: music distortion in SA2 (possibly SA3/SP) while Super is on, not in SA1. In SA2/SA3/SP the audio and music intercepts re-verified four ROM signatures on every emulated instruction while Super was active (SA1 uses a fixed profile and skips this). That made Super about 40% slower in headless SA2, which can starve the audio ring buffer and sound like crackle. profile() is now cached per frame and the audio intercept exits unless the PC is a hooked M4A entry, so the overhead is about 10%.
* Not confirmed on a real device: 150 s of headless SA2 audio showed no level or high-frequency drift with or without Super. `SA_MUSLOG=1` (headless) logs every M4A start/stop call while Super is on.

## Update: SA1 small fixes
* SA1 Super float run sprites sit 3 px higher in their 64x64 block (art rows 31-55, nothing cut off).
* SA1 only: the native-size title-card window now ends about one frame after the card has slid off (the hold after the last card frame is 6 frames instead of 70; SA2/SA3/SP unchanged). Measured on Neo Green Hill Act 1: card gone at frame 1554, wide view starts at frame 1554. Other zones' card timing was not checked.
* F1 menu entry reads "SUPER FORMS".

## Update: special stages drop to native 240x160
From the decompilations: the SA3 special stage runs in video mode 2 (already covered by the existing "mode >= 2 is native" rule). SA1 and SA2 special stages do not use mode 2, so two extra checks were added in `ws_gameplay_active`: SA1 is native whenever BG1 is off (special stage 0x1C40 / intro 0x1140; every SA1 level turns BG1 on), and SA2 is native in mode 1 with only BG1+BG2 on and no WIN0 (special stage 0x1641 / 0x9641; the SA2 extra-stage level screen uses WIN0 and stays wide). Verified headless only that levels in SA1, SA2 and SA3/SP still go wide; no special stage could be reached to test the new checks.

## Update: final / Super boss stages are forced native
`ws_final_stage()` in widescreen.c forces the native 240x160 view (like special stages) on SA1 X-Zone and The Moon (levels 12, 13; s8 at IWRAM 0x0300514C), SA2 XX Zone and True Area 53 (28, 29; s8 at 0x030055B4) and SA3/SP Altar Emerald and Nonaggression (71, 72; u16 at 0x030008AE). Addresses come from the decompilation globals and each is referenced from 149-219 literal pools in its ROM. Verified headless by poking the level value in running SA1, SA2 and SA3/SP (wide view drops to native at once); the real stages themselves were not reached.
Background rework for the other zones has not been started: it needs a look at each zone's background in the widened view.

## Background fixes found with the zone inspector

`tools/inspect_zones.py GAME ROM SAVE OUTDIR [zones] [acts]` (GAME = sa1 | sa2 | sa3; needs Pillow and
`make headless`) drives the headless runner through Time Attack, picks a level, runs right through it and
writes a 4x4 contact sheet of the widened view per level. It needs a save with the zones unlocked (never
shipped). `SA_BGDBG=1` prints each layer's control word / hook state every 120 frames, `SA_WSLOG=1` logs which
layer each map-stream struct was matched to, `SA_LAYERS=<hex mask>` shows single layers, `SA_VRAMDUMP=file`
writes VRAM at exit, `SA_NOREFLECT` / `SA_NOVREFLECT` switch the two fixes below off for comparison.
The Time Attack menu timings are fixed frame counts for the headless runner; they were measured, not derived.

Found and fixed (headless, all zones of SA3, SA1 zones 1-6; SA2 see the sheet review):

* Back layers (priority 2/3) that only cover the native 240 columns (SA3 Sunset Hill sky, Toy Kingdom, ...)
  left the extra width showing the backdrop colour (white). They are now reflected about the native window edge.
* Tall back layers (SA3 Chaos Angel, 32x64 map) showed other scenery above the native top edge in the taller
  view (a teal band). Rows above/below the native 160 are now reflected for those layers.
* SA1 Casino Paradise: BG0 and BG1 share screenblock 30, the map-stream hook latched onto the disabled BG0, so BG1
  was drawn from an unwritten VRAM block (green noise over the whole window). The hook now prefers the enabled layer.

Not verified in the real SDL build. Cyber Track's streaky background is the original game's look (same in native).

## Zoomed back layers (default)

Back layers that are not part of the level layer (priority >= 2, not stream-widened) are no longer mirrored or tiled to fill
the 16:9 view. Each is sampled at 1/Z of the screen pixel density (Z = canvas width / 240, uniform, 1.775 at the default
size), so the layer's own native 240x160 picture fills the canvas and a 256/512-wide map no longer wraps inside the view
(`render_text_bg_zoom` in runtime/ppu.c).

* Scroll compensation: the change of scroll since the layer came on screen is divided by Z, so the layer crosses the screen at
  its original speed; its absolute map position is kept as the game set it.
* Vertical anchor: native row 100 (`SA_BGZ_ANCHOR`) keeps its screen line, rows above/below scale away from it. About 25 of the
  160 rows fall outside the view; ground-hugging scenery cannot line up with the 1:1 foreground at every height.
* Pixels of zoomed layers are 1.775x chunkier than the foreground (nearest sampling).
* Per-scanline scroll effects use the scanline's own register values, not remapped to the zoomed rows.
* `SA_NOBGZOOM=1` restores the earlier mirror/tile behaviour (kept as the fallback path). Affine (mode 1/2) layers are untouched.

### Vertical wrap guard (from the SA2 decomp/port)

The SAT-R sa2 port has no background scaling; its 426x240 mode draws layers 1:1 and clamps background scroll so the map does
not wrap into the taller view (Hot Crater, Music Plant, Ice Paradise, Sky Canyon clouds). The zoomed layers get the equivalent
guard: the ~18 extra rows below the native bottom edge hold the last map row instead of wrapping to the top, unless the original
view itself wraps there. `SA_NOBGCLAMP=1` disables it. Applies to all three games (256-high text layers).

### Per-game zoom choice (supersedes "Zoomed back layers (default)")

After review the zoom is used only where it looked better; everything else is back on the earlier mirror/tile fill:

* SA1: zoom in Casino Paradise (zone 3) and Angel Island (zone 5); Neo Green Hill, Secret Base, Ice Mountain and Egg Rocket use mirror/tile.
* SA2: zoom in zone 6 only; zones 1-5 and 7 use mirror/tile (the vertical wrap guard from the decomp review stays for zoomed layers; the mirror path already reflects rows outside the native 160 lines).
* SA3 / SP: mirror/tile everywhere.
* SA1 Secret Base: its searchlight rays were cut by the 256-wide wrap, so that zone now mirrors the sky layer even for a small seam (seam threshold 3% of rows instead of 16%).

`bg_zoom_level()` in runtime/ppu.c holds the table; `SA_BGZOOM_ALL=1` forces zoom everywhere, `SA_NOBGZOOM=1` nowhere.
