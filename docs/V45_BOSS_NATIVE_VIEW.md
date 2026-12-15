# v45: boss acts and the native view

* **SA3 Zone Bosses 1-6** (level ids 7, 17, 27, 37, 47, 57; `ACT_BOSS` = 7 of 10 slots per zone) now run at native 240x160 for the whole act.
  Cause of the invisible ground: boss arenas run in video mode 1, which never reads the wide-view tile buffer, while the layer hook
  had already redirected the game's tile blits into it. Native-size stages (finals, bosses) no longer get their layers redirected,
  so the game draws into hardware VRAM as on a real console. Any screen in video mode >= 1 is also left alone by that hook.
* **SA2 Zone Bosses 1-6** (levels 2, 6, 10, 14, 18, 22) keep the wide view during the fight and switch to native at the instant the
  defeat starts. Signal: `Player_DisableInputAndBossTimer` sets `gStageFlags |= DISABLE_PAUSE_MENU | STAGE_FLAG__2 | ACT_START`
  (`gStageFlags` = IWRAM 0x03005424) when the boss's destruction scene begins; `STAGE_FLAG__2` is never set in a boss act before then.
  This also makes the escape/results cinematics play at native size.
* **SA1 Zone 3 boss** (level 5, the Egg Ball boss) runs native for the whole act.
* Verified headless on the SA2 EU and SA3 EU ROMs: SA2 bosses 1-6 start wide and drop to native when the flag is raised (the flag was
  raised synthetically for bosses 2-6 and by poke for 1; an unmodified boss kill was not played through). The SA3 Zone 1 boss arena floor
  now renders. Normal levels (SA2 Z1A1, SA3 Z1A1, Z3A1, SP Undub Z2A2) render byte-identical to v44.
* Not tested: SA3 Zone Bosses 2-6 (same code path as Zone 1, level ids from the decompilation), SA1 Zone 3 boss (no SA1 ROM available here).
* Dev only: headless runner gained `SA_WATCH=addr:width`, `SA_IODUMP=frame` and `SA_BOSSUNLOCK=1` (SA2 save poke that unlocks Boss Time Attack).
