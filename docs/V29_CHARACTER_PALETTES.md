# v29 character-aware Super palettes

## Agreed visual targets

- Sonic: existing blue-to-shaded-gold ramp.
- Tails: orange fur to solar gold, preserving non-fur blue details.
- Knuckles: red/pink family pulsing between pink and white.
- Amy: red/pink family pulsing between pink and white.
- Cream: pearl gold; not enabled in the SA1 runtime because Cream is not playable in Sonic Advance 1.

## Implementation

The PPU still performs render-time RGB555 substitution; live PRAM is not rewritten. The active player character ID is sampled from the source-derived SA1 Player layout at offset `0x59`. Palette-bank selection now scores entries matching the selected character's color family instead of assuming every character uses Sonic's blue palette.

The pink/white phase alternates every eight Super frames. It is a palette-color pulse, not object-visibility flicker. The transform retains source brightness variation to preserve shading and excludes pure black.

## Limitations

This is a color-family heuristic, not exact per-pixel sprite segmentation. If an enemy or object shares the selected OBJ palette bank and matching colors, it may be recolored too. Exact palette offsets and character IDs must be independently verified for each ROM/game. SA2/SA3/SA3 SP have not been modified by this SA1-only change. The change has unit coverage only; full SDL build and live gameplay are not verified here.
