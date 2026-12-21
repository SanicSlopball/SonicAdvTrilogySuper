Dev scripts (src zip only). Run from the source folder after `make headless`; ROMs as roms/sa1.gba, sa2.gba, sa2sp.gba, sa3.gba, sp.gba with
their .gba.sav (or SA_ROMS=<dir>).
  zone_run.py HL GAME ZONE ACT OUTDIR [frames] [every] [offset]   Time Attack run of one act, dumps frames (PPM) + stderr
  scan.py HL GAME OUTDIR ZONES ACTS [frames] [every]               every listed act: montage + self-check summary (J=parallel jobs)
  identity.sh OLD NEW GAME FRAMES EVERY                            menus/title pixel identity between two builds
  snapone.sh GAME ZONE ACT                                         snap check (HL=<headless binary>), writes /tmp/snap
  mapdump.sh GAME ZONE ACT                                         dump BG0/BG3 maps to /tmp/maps
  hub.sh GAME ZONE OUT [frames] [every]                            SA3/SP hub ZONE (LV=8/9 for bonus stages), story start
  ending.sh CASE OUT FRAMES                                        one ending (sa1n sa1x sa2n sa2x sa3n sa3t spn spt), see the script header
  ab.sh GAME ZONE ACT                                              OLD=<previous headless> vs ./sa3headless, same Time Attack inputs
  inputs.py / stub.py                                              helpers (menu inputs; Thumb stub for SA_STUB)
  rowsweep.sh GAME ZONE ACT [ENV...]                              camera-range sweep: rows/columns only the wide view reaches (junk check)
