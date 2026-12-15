#!/usr/bin/env python3
"""scan.py HL GAME OUT zones acts [extra] [every]: run every zone/act (zone_run.py, runback pattern) in parallel with
SA_BGLOG=1; write OUT/zZaA.png contact sheets (4x4 of the frames) and print the bgprog self-check totals per program."""
import sys, os, subprocess, glob, re
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
hl, game, out = sys.argv[1:4]
zones = [int(x) for x in sys.argv[4].split(',')]; acts = [int(x) for x in sys.argv[5].split(',')]
extra = sys.argv[6] if len(sys.argv) > 6 else "2400"; every = sys.argv[7] if len(sys.argv) > 7 else "120"
os.makedirs(out, exist_ok=True)
def one(za):
    z, a = za; d = f"{out}/run_z{z}a{a}"
    env = dict(os.environ, SA_BGLOG="1", ZR_PATTERN=os.environ.get("ZR_PATTERN", "runback"))
    subprocess.run(["python3", os.path.join(os.path.dirname(os.path.abspath(__file__)), "zone_run.py"), hl, game, str(z), str(a), d, extra, every, "450"], env=env, stdout=subprocess.DEVNULL)
    fs = sorted(glob.glob(d + "/f*.ppm"))[:16]
    if fs:
        ims = [Image.open(f) for f in fs]; w, h = ims[0].size
        sheet = Image.new("RGB", (w * 4, h * ((len(ims) + 3) // 4)))
        for i, im in enumerate(ims): sheet.paste(im, ((i % 4) * w, (i // 4) * h))
        sheet.save(f"{out}/z{z}a{a}.png")
    ok = {}; bad = {}
    for line in open(d + "/stderr.txt", errors="ignore"):
        m = re.match(r"\[bgprog\] f\d+ (.*?): (\d+) ok (\d+) fail \(layers (.*)\)", line)
        if m: ok[m.group(1)] = ok.get(m.group(1), 0) + int(m.group(2)); bad[m.group(1)] = bad.get(m.group(1), 0) + int(m.group(3))
    first = [l.strip() for l in open(d + "/stderr.txt", errors="ignore") if "line" in l and "[bgprog]" in l][:3]
    return z, a, ok, bad, first, len(fs)
with ThreadPoolExecutor(int(os.environ.get("J", "8"))) as ex:
    for z, a, ok, bad, first, n in ex.map(one, [(z, a) for z in zones for a in acts]):
        print(f"z{z}a{a}: frames {n} " + " ".join(f"{k}={ok[k]}/{ok[k]+bad[k]}" for k in ok))
        for f in first: print("    ", f)
