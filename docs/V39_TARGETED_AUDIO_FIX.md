# v39 — Targeted Super Sonic audio suppression

## What changed

- Added a runtime interception at the verified Sonic Advance Europe M4A song-start entry `0x08097BA8`. While the mod's own `g->super_sonic_active` is true, calls to `m4aSongNumStart(28)` return without starting the invincibility song. This catches both observed invincibility-start paths (the shared music-manager path and the item-box monitor path), rather than relying on one caller.
- Added an interception at the verified M4A tempo-control entry `0x08098A5C`. While Super is active, a `0x200` (2×) tempo request is converted to `0x100` (normal tempo) and the original music-driver routine still runs. This covers the item-box speed-up request and later shared-manager reapplications while leaving the speed-up itemEffect bit, timer, and movement physics untouched.
- Both hooks validate the actual ROM entry signatures before applying. No decompilation-only Super Sonic state is used; `g->super_sonic_active` is authoritative.
- No changes were made to invincibility/contact-destroy flags, ring drain, palette code, character logic, or transformation logic.

## ROM verification

The supplied `Sonic Advance (Europe) (En,Ja,Fr,De,Es).gba` is 8 MiB. Its bytes at `0x08097BA8` begin `00 B5 00 04 09 4A 0A 49`; its bytes at `0x08098A5C` begin `10 B5 02 1C 09 04 09 0C`. In the actual ROM, the monitor's `m4aSongNumStart(28)` call and the shared music manager's corresponding call both resolve to `0x08097BA8`. Speed-up tempo call sites resolve to `0x08098A5C`.

## Tests and limits

- `make test-super-sonic`: passed, including new checks for song-start suppression, tempo normalization, ROM signature checks, and inactive-state passthrough.
- `make test-cheats`: passed.
- `runtime/cpu.c` and `runtime/super_sonic.c` compile individually.
- Full SDL build could not be run in this environment because `sdl2-config` is not installed. No in-game runtime session was available here, so the patch is source- and ROM-verified but still needs gameplay confirmation.

## Scope note

This version prevents new invincibility-song starts while Super is active and prevents/reverses 2× BGM tempo requests. If an invincibility song was already playing before Super was activated, a separate stop/resume transition may still be needed; this checkpoint does not claim to have verified that edge case.
