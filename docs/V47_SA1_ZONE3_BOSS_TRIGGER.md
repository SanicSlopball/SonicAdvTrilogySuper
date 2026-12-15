# v47: SA1 Zone 3 boss
* Casino Paradise Act 2 stays in the wide view until the Egg Ball boss spawns, then switches to native 240x160 (the arena is only ~350px wide
  and built for that frame). Trigger: CreateEntity_EggBall -> Bosses_SetCamBounds locks gCamera.minX/maxX (s16 at +0x18/+0x1A of gCamera,
  IWRAM 0x030059D0) to the arena; before that they span the map (0..7680). Level id 5 only; other SA1 acts unchanged.
* Verified headless on your SA1 ROM by teleporting Sonic (gPlayer x poke) to the end of the act: wide until the lock, native after, arena floor
  and tiles intact. Normal SA1 Z1A1 / Z3A1 render byte-identical to v46. Not played end-to-end naturally; the revert frame is the camera lock,
  which is just before the pipes slide in.
* Dev: headless `SA_CAMADDR=1` prints the camera base captured by the ring hook.
