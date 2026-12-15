# v35 character-specific Super palettes

## Changes

- Tails' orange-fur mapping now produces a brighter, more yellow solar-gold ramp while retaining darker amber shading.
- Knuckles and Amy still pulse between pink and white every eight Super frames, but use separate pink ramps: deeper magenta-pink for Knuckles and lighter rose-pink for Amy.
- The color-family matcher now includes more shaded orange/pink colors while rejecting near-black outlines and neutral/blue details.
- Cream's pearl-gold helper uses a lighter gold ramp. It remains inactive in Sonic Advance 1 because SA1's playable character IDs are Sonic, Tails, Knuckles, and Amy (0..3).
- Sonic's existing gold mapping and all gameplay effects/timers remain unchanged.

## Safety and limitations

The renderer performs RGB555 color substitution at OBJ palette lookup time and does not rewrite palette RAM. This preserves original palette data for deactivation. Selection is still a palette-bank/color-family heuristic rather than exact sprite-specific palette indexing; if a non-player object shares the chosen OBJ bank and a matching hue, it may also be recolored. The code and unit tests are verified; live gameplay verification is still required for each character and animation.

## Tests

`make test-super-sonic` covers the distinct Tails gold ramp, distinct Amy/Knuckles pink ramps, pink-to-white phase changes, outline preservation, and the inactive Cream helper. `make test-cheats` verifies the separate cheat logic remains unaffected.
