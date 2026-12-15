# v28 Ring and Chaos Emerald Cheat Corrections

- Unlimited Rings now writes exactly 88 to the live ring counter (`IWRAM + 0x4FEC`) every frame while enabled. It no longer only raises the count to 999.
- All Chaos Emeralds now writes `0x7F` to `gLoadedSaveGame.chaosEmeralds`. The SA1 linker places `gLoadedSaveGame` at IWRAM offset `0x5160`, and `SaveGame.chaosEmeralds` is field offset `0x1D`, so the correct byte is `IWRAM + 0x517D`. The old `0x517C` location is `btnConfig`, not the emerald field.
- Emerald state is held while the cheat is enabled. This implementation changes live IWRAM only; persistence across save/reload is not claimed.

Test with `make test-cheats` and `make test-super-sonic`. Live in-game course-select and unlock behavior still needs user confirmation.
