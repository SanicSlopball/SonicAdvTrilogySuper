#!/usr/bin/env python3
"""Run one zone/act headless (Time Attack route of tools/inspect_zones.py) and dump frames.
usage: zone_run.py HL GAME ZONE ACT OUTDIR [extra_frames=2400] [every=20] [from_offset=450]
env passes through (SA_WS/SA_WSY default 93/40). Prints t0."""
import sys, os, subprocess, shutil
sys.argv_saved = list(sys.argv)
hl, game, z, a, out = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), sys.argv[5]
extra = int(sys.argv[6]) if len(sys.argv) > 6 else 2400
every = int(sys.argv[7]) if len(sys.argv) > 7 else 20
fromoff = int(sys.argv[8]) if len(sys.argv) > 8 else 450
roms = os.environ.get("SA_ROMS", "roms")   # folder with sa1.gba sa2.gba sa2sp.gba sa3.gba sp.gba (+ .gba.sav)
rom = {"sa1": "sa1", "sa2": "sa2", "sa2sp": "sa2sp", "sa3": "sa3", "sp": "sp"}[game]   # build 59: sa2sp = Sonic Advance 2 SP hack
g = {"sp": "sa3", "sa2sp": "sa2"}.get(game, game)
def tap(t, k): return [(t, k), (t + 4, 0)]
def script(z, a):
    ev = []
    if g == "sa1":
        for t in range(500, 1000, 60): ev += tap(t, 0x8)
        ev += tap(1300, 0x80) + tap(1360, 0x80) + tap(1420, 1)
        ev += tap(1700, 1) + tap(2050, 1)
        t = 2400
        for _ in range((z - 1) * 2 + (a - 1)): ev += tap(t, 0x80); t += 40
        t0 = t + 60; ev += tap(t0, 1)
    elif g == "sa2":
        for t in range(400, 800, 70): ev += tap(t, 0x8)
        ev += tap(1000, 1) + tap(1300, 0x80) + tap(1360, 1)
        ev += tap(1700, 1)
        for k in range(int(os.environ.get("ZR_CHAR", "0"))): ev += tap(1950 + 60 * k, 0x80)   # test aid (build 58): press Down on the SA2 character select (0 Sonic, 1 Tails, 2 Knuckles, ...)
        ev += tap(2300, 1)
        t = 2500
        for _ in range((z - 1) * 2 + (a - 1)): ev += tap(t, 0x10); t += 40
        t0 = t + 60; ev += tap(t0, 1)
    else:
        for t in range(1500, 1800, 50): ev += tap(t, 0x8)
        ev += tap(2040, 0x80) + tap(2080, 0x80) + tap(2120, 1) + tap(2250, 1)
        ev += tap(2330, 1) + tap(2420, 1)
        t = 2700
        for _ in range(z - 1): ev += tap(t, 0x40); t += 50
        for _ in range(a - 1): ev += tap(t, 0x10); t += 50
        t0 = t + 60; ev += tap(t0, 1)
    pat = os.environ.get("ZR_PATTERN", "run")
    if pat == "run":
        ev.append((t0 + 500, 0x10)); j = t0 + 560
        while j < t0 + extra: ev += [(j, 0x11), (j + 8, 0x10)]; j += 90
    elif pat == "runback":   # snap-check route: run right with jumps, then turn back
        ev.append((t0 + 500, 0x10)); j = t0 + 560; half = t0 + extra * 2 // 3
        while j < half: ev += [(j, 0x11), (j + 8, 0x10)]; j += 90
        ev.append((half, 0x20)); j = half + 60
        while j < t0 + extra: ev += [(j, 0x21), (j + 8, 0x20)]; j += 90
    elif pat == "super":     # Super test (SA_CHEATS=9): run right, jump, then B in the air (SA2/SA3: A then B; SA1: same)
        ev.append((t0 + 500, 0x10)); j = t0 + 600
        while j < t0 + extra: ev += [(j, 0x11), (j + 10, 0x10), (j + 14, 0x12), (j + 20, 0x10)]; j += 300
    elif pat == "superall":  # Super with every kind of move: idle, look up/down, walk, run, brake, spin dash, jump, trick, hurt-free (SA_CHEATS=9)
        ev.append((t0 + 500, 0x10)); ev += [(t0 + 520, 0x11), (t0 + 530, 0x10), (t0 + 534, 0x12), (t0 + 540, 0x10)]; j = t0 + 700
        seq = [(0, 0), (90, 0x40), (150, 0), (200, 0x80), (260, 0x81), (266, 0x80), (272, 0x81), (278, 0x80), (300, 0), (360, 0x10), (420, 0x20), (440, 0),
               (500, 0x10), (520, 0x11), (528, 0x10), (600, 0x20), (612, 0x10), (700, 0x12), (710, 0x10), (760, 0), (820, 0x11), (830, 0x41), (840, 0x10), (900, 0x20), (960, 0)]
        while j < t0 + extra - 1000:
            for d, k in seq: ev.append((j + d, k))
            j += 1000
    elif pat == "pause":     # pause test: run right, press Start at +900 and stay paused 600 frames, then unpause and run on
        ev.append((t0 + 500, 0x10)); j = t0 + 560
        while j < t0 + 880: ev += [(j, 0x11), (j + 8, 0x10)]; j += 90
        ev += [(t0 + 890, 0), (t0 + 900, 8), (t0 + 906, 0), (t0 + 1500, 8), (t0 + 1506, 0), (t0 + 1520, 0x10)]
    return ",".join(f"{f}:{k:x}" for f, k in sorted(ev)), t0
sc, t0 = script(z, a)
shutil.rmtree(out, ignore_errors=True); os.makedirs(out)
env = dict(os.environ, SA_SAV=f"{roms}/{rom}.gba.sav", SA_WS=os.environ.get("SA_WS", "93"), SA_WSY=os.environ.get("SA_WSY", "40"), SA_DUMPFROM=str(t0 + fromoff))
r = subprocess.run([hl, f"{roms}/{rom}.gba", str(t0 + extra), out, str(every), "-", sc], env=env, stdout=subprocess.DEVNULL, stderr=open(out + "/stderr.txt", "w"))
print(t0)
