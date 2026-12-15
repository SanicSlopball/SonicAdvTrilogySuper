# v46
* SA2 Zone Boss 1-6 endings: the floor vanished some seconds after the boss exploded. After a defeat the game stops redrawing its tile
  layers while the explosion / results play, and the wide tile buffer expired 600 frames after the last redraw, leaving the (redirected,
  empty) hardware map. The expiry is now skipped while the stage is in its native boss ending. Verified by real defeats (boss health poked
  to 0) in all six zones: view drops to native at once, floor stays through the flash and the BOSS DESTROYED results.
* SA1 Zone 3 boss: v45 wrongly forced the whole act native (the boss sits at the end of act 2). Reverted to the normal wide view until a
  boss-spawn trigger can be added (needs the SA1 ROM to find and test it).
* Dev: headless `SA_KILLBOSS=taskptr:healthoff:frame` (SA2 EU ROM: 3005b4c; offsets z1 b0, z2 70, z3 32, z4 14, z5 10, z6 28).
