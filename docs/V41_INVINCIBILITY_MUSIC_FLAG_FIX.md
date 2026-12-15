# v41 — Invincibility music request flag and already-playing song fix

## Problem

The v39 hook blocked future calls to `m4aSongNumStart(28)` and normalized `0x200` tempo requests, but that alone could not stop song 28 if it had started before Super activated. The game also has a pending invincibility-song request byte in `gMusicManagerState`.

## Changes

- Added a one-shot, ROM-signature-guarded emulator trampoline to the actual Europe-ROM `m4aSongNumStop(28)` entry at `0x08097BDC`. When Super activates, it runs this stop routine inside the emulated CPU and restores the interrupted register/flag context afterward. It waits until ordinary system-mode ROM execution rather than running from an IRQ/exception context.
- Retained the existing `m4aSongNumStart(28)` gate, so the music manager and item-box start paths cannot restart invincibility music while the mod's Super state is active.
- Clear the pending request byte (`gMusicManagerState.unk2`, IWRAM `0x03005042` / `iwram[0x5042]`) while Super is active, preventing a queued item-box/music-manager request from lingering.
- Retained the existing `m4aMPlayTempoControl` hook to convert 2x tempo requests to normal tempo while Super is active.
- Do not clear `Player.itemEffect & 0x02`, `timerInvulnerability`, `timerInvincibility`, or the speed-up gameplay flag. Contact-destroy/invulnerability and movement behavior are intentionally preserved.

## ROM evidence

The supplied Europe ROM contains the M4A stop routine entry at `0x08097BDC`, with entry bytes `00 B5 00 04 09 4A 0A 49`; the distinguishing body bytes at `0x08097BFC` are `10 1C FF F7 0D FF 01 BC 00 47 00 00`. The signature checks must pass before the CPU is redirected. The separate song-start and tempo entry signatures remain checked as in v39.

## Tests and limits

- `make test-super-sonic` passes, including stop-trampoline context restoration, pending-request clearing, start suppression, tempo normalization, and render-hook tests.
- `make test-cheats` passes.
- `runtime/cpu.c` and `runtime/super_sonic.c` compile individually with the host C compiler.
- The signatures were checked against the supplied Europe ROM.
- A full SDL build and live in-game audio test remain unavailable here because `sdl2-config`/SDL2 is not installed. Thus the implementation is source- and unit-tested, but the audible result still needs a gameplay check. Do not treat this as live-playback verified.
