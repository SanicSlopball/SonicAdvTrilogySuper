# v33 — Per-frame OBJ palette-bank re-evaluation

## Change
- The render-time Super palette selector now re-evaluates all OBJ palette banks each frame instead of retaining a previously selected bank whenever that bank still contains a matching color family.
- This addresses a stale-selection case: character animation or scene changes can leave blue/orange/pink colors in the old bank while the player's sprites use a different bank.
- The selection remains heuristic: it scores OAM palette-bank usage and character color-family matches. Exact player-sprite identity is not yet available, so live verification remains necessary.
- No palette RAM is written. No player timers, item-effect bits, collision logic, movement speed, audio flags, or invincibility behavior were changed.
- Removed a duplicate assignment in the cleanup path; behavior is unchanged.

## Verification
- Run `make test-super-sonic` and `make test-cheats`.
- Runtime/SDL build and in-game scene-transition verification are separate and must be performed in an environment with SDL2 development files and the game ROM.

## Still unresolved
- Player flicker caused by the game's own visibility logic.
- Sound-driver tempo/speed-up behavior.
- Exact character palette-bank identification and live verification for Sonic, Tails, Knuckles, and Amy.
- Integrating transformation frames into Sonic's existing OAM/tile path; assets remain assets only.

## v34 follow-up — stable, validated bank choice
The rescan now counts actual OAM references before selecting a palette bank. It
keeps the previous bank only while that bank is still referenced by at least
one non-disabled OBJ and still contains colors from the active character's
recognized color family. If either condition fails, it reselects, prioritizing
color-family evidence and using OAM usage only as a tie-breaker. This avoids
both the v31 stale-bank behavior (unused old bank retained) and the v33 risk of
switching banks just because per-frame object counts fluctuate. It remains a
heuristic; live gameplay is required to prove the selected bank belongs to the
player rather than another object sharing the same color family.
