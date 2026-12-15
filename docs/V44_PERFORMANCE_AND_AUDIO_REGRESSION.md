# v44 — Slowdown / distorted sound / rising music pitch (SA1 and SA2)

## Cause
1. **`getenv()` in the hot paths.** Debug switches (`SA_WSLOG`, `SA_NOREFLECT`, `SA_NOVREFLECT`, `SA_NOBGCLAMP`, `SA_NORING`, ...) were looked up with
   `getenv()` on every use. `render_objs()` did it once per OAM entry per scanline (128 x ~240 = ~31,000 lookups per frame, ~1.9 million per second),
   `ws_interp_hook()` / `ring_hook()` did it on every widescreen hook hit (every ring, every sprite Y/cull site, so it grows with the number of
   rings and objects on screen), and the background reflect code did it per layer per scanline. `getenv()` scans the whole environment block
   (slower still on Windows), so frames ran long, the game slowed down and the audio ring ran dry (crackle / distortion).
   Fix: `SA_ENV_FLAG("NAME")` (gba.h) reads the variable once per call site and caches it.
2. **Audio recovery bent the pitch.** After a slow frame the limiter catches up with a burst of frames. The old resampler answered the resulting
   over-full ring by playing faster, up to +3 % (about +50 cents) for several seconds. The new reader plays at the nominal rate set from `--fps`
   (`apu_set_source_rate`) with a correction limited to +-0.5 %, and trims an excess backlog (> ~280 ms) instead of speeding up. Simulated 200 ms
   hiccup: worst pitch error +28.9 cents -> +8.9 cents, fewer silent callbacks.
3. **The audio callback waited for the emulator.** `SDL_LockAudioDevice()` was held for the whole emulated frame, so any long frame made the
   callback miss its deadline. The sample ring is single-producer / single-consumer and now uses acquire/release indices, so no lock is needed.

## Smaller wins
* Super Sonic ROM-address hooks (3 out-of-line calls per emulated instruction) are skipped with one inline test unless Super is active or a stop is in flight (`SUPER_HOOKS_ARMED`). Interpreter: ~72 -> ~108 Minsn/s with Super off.
* `PAL()` skips the Super palette override call when Super is off. `floor()` per pixel in the zoomed back layer is an inline exact floor.

## Measured (synthetic, `make bench`, 426x240 view, 3 BG layers + 128 sprites)
| | before | after |
|---|---|---|
| render | ~10.5 ms/frame | ~4.8 ms/frame (framebuffer hash identical) |
| getenv calls | 3,120,004 per 100 frames | 7 |
| tone through timer0 + DMA1 + APU (13379 / 10512 / 21024 / 31536 Hz) | exact (+-0.001 %) | unchanged: the emulated sound path itself was never off-pitch |

## New diagnostics
`--perf` prints, every 2 s: average / max emulation ms per frame, number of frames over budget, audio ring fill and underrun frames.

## Not verified here
No ROMs are available in this environment, so none of this was played; numbers above come from a synthetic scene and a pacing simulation.
