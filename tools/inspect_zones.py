#!/usr/bin/env python3
"""Zone inspector: drives the headless runner through Time Attack -> level select, runs right through the
level and writes a contact sheet of the widened view.  Games: sa1 (zones 1-6), sa2 (zones 1-7), sa3 (zones 1-7, acts 1-2;
also the SP hack).  usage: inspect_zones.py GAME ROM SAVE OUTDIR [zones e.g. 1-7] [acts e.g. 1,2]
The SAVE must have the zones unlocked (never shipped).  Needs Pillow."""
import sys, os, subprocess, glob, shutil
from PIL import Image
game = sys.argv.pop(1); rom, sav, out = sys.argv[1:4]
zones = [int(x) for x in (sys.argv[4] if len(sys.argv) > 4 else "1-7").replace("-", ",").split(",")] if len(sys.argv) > 4 else [1, 7]
if len(sys.argv) > 4 and "-" in sys.argv[4]:
    a, b = map(int, sys.argv[4].split("-")); zones = list(range(a, b + 1))
acts = [int(x) for x in (sys.argv[5] if len(sys.argv) > 5 else "1,2").split(",")]
here = os.path.dirname(os.path.abspath(__file__)); hl = os.path.join(here, "..", "sa3headless")
os.makedirs(out, exist_ok=True)
def tap(t, k): return [(t, k), (t + 4, 0)]
def script(z, a):
    ev = []
    if game == "sa1":
        for t in range(500, 1000, 60): ev += tap(t, 0x8)           # intro/title -> main menu
        ev += tap(1300, 0x80) + tap(1360, 0x80) + tap(1420, 1)      # Time Attack
        ev += tap(1700, 1) + tap(2050, 1)                           # (start prompt) character
        t = 2400
        for _ in range((z - 1) * 2 + (a - 1)): ev += tap(t, 0x80); t += 40   # level list: Down = next act
        t0 = t + 60; ev += tap(t0, 1)
    elif game == "sa2":
        for t in range(400, 800, 70): ev += tap(t, 0x8)             # intro/title -> main menu
        ev += tap(1000, 1) + tap(1300, 0x80) + tap(1360, 1)         # Single Player, Time Attack
        ev += tap(1700, 1) + tap(2300, 1)                           # Zone, character
        t = 2500
        for _ in range((z - 1) * 2 + (a - 1)): ev += tap(t, 0x10); t += 40   # Right = next act/zone
        t0 = t + 60; ev += tap(t0, 1)
    else:
        for t in range(1500, 1800, 50): ev += tap(t, 0x8)            # intro/title -> main menu
        ev += tap(2040, 0x80) + tap(2080, 0x80) + tap(2120, 1) + tap(2250, 1)       # Time Attack -> Zone
        ev += tap(2330, 1) + tap(2420, 1)                              # character, partner
        t = 2700
        for _ in range(z - 1): ev += tap(t, 0x40); t += 50             # Up = next zone
        for _ in range(a - 1): ev += tap(t, 0x10); t += 50             # Right = next act
        t0 = t + 60; ev += tap(t0, 1)
    ev.append((t0 + 500, 0x10))                                    # run right
    j = t0 + 560
    while j < t0 + 2400: ev += [(j, 0x11), (j + 8, 0x10)]; j += 90
    return ",".join(f"{f}:{k:x}" for f, k in sorted(ev)), t0
for z in zones:
    for a in acts:
        sc, t0 = script(z, a); d = os.path.join(out, f"z{z}a{a}"); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
        env = dict(os.environ, SA_SAV=sav, SA_WS=os.environ.get("SA_WS", "93"), SA_WSY=os.environ.get("SA_WSY", "40"))
        subprocess.run([hl, rom, str(t0 + 2500), d, "100", "-", sc], env=env, stdout=subprocess.DEVNULL, stderr=open(os.path.join(out, f"z{z}a{a}.err"), "w") if os.environ.get("SA_BGDBG") else subprocess.DEVNULL)
        fs = [f for f in sorted(glob.glob(d + "/*.ppm")) if int(os.path.basename(f)[1:6]) >= t0 + 450][:16]
        W = Image.new("RGB", (4 * 320, 4 * 180))
        for i, f in enumerate(fs): W.paste(Image.open(f).resize((320, 180)), ((i % 4) * 320, (i // 4) * 180))
        W.save(os.path.join(out, f"z{z}a{a}.png")); shutil.rmtree(d); print("zone", z, "act", a, len(fs), "frames")
