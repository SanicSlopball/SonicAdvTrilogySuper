#!/usr/bin/env python3
"""inputs.py GAME [tails]: menu-input scripts used by ending.sh / hub.sh (story mode / SA3 Game Start, then run right; A every 600 frames
from 6000 so end screens move on)."""
import sys
g = sys.argv[1]; ev = []
def tap(t, k): return [(t, k), (t + 4, 0)]
if g == "sa1":
    for t in range(500, 1000, 60): ev += tap(t, 8)
    for t in range(1300, 2700, 150): ev += tap(t, 1)
    run = 2800
elif g == "sa2":
    for t in range(400, 800, 70): ev += tap(t, 8)
    for t in range(1000, 2600, 150): ev += tap(t, 1)
    run = 2700
else:
    for t in range(1500, 1800, 50): ev += tap(t, 8)
    for t in range(2040, 2700, 120): ev += tap(t, 1)
    run = 2900
ev.append((run, 0x10)); j = run + 60
while j < run + 1700: ev += [(j, 0x11), (j + 8, 0x10)]; j += 90
ev.append((j, 0))
for t in range(6000, 90000, 600): ev += [(t, 1), (t + 6, 0)]
print(",".join(f"{f}:{k:x}" for f, k in sorted(ev)))
