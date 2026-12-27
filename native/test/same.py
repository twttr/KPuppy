#!/usr/bin/env python3
"""Whether the screens look the same after a change, and KinoPub is asked for the same: same.py <folder> <folder>, both filled by KPUPPY_SHOTS=<folder> python3 test/walk.py.
Names those that differ and by how many of their pixels. The clock is left out; a spinner and the film's own time may differ between two runs
of one build too. Needs Pillow."""
import os, sys
from PIL import Image, ImageChops, ImageDraw

a, b = sys.argv[1:3]
names = sorted(set(os.listdir(a)) | set(os.listdir(b)))
wrong = 0
for name in names:
    if not (os.path.exists(os.path.join(a, name)) and os.path.exists(os.path.join(b, name))):
        print("%s: only in one" % name)
        wrong += 1
        continue
    if name.endswith(".log"):  # (it has times)
        continue
    if name.endswith((".asked", ".vokino")):  # (how often, and in what order, depends on the time)
        one, two = (set(open(os.path.join(d, name)).read().split("\n")) for d in (a, b))
        for line in sorted(one ^ two):
            print("%s: only in the %s: %s" % (name, "first" if line in one else "second", line))
        wrong += one != two
        continue
    one, two = (Image.open(os.path.join(d, name)).convert("RGB") for d in (a, b))
    off = ImageChops.difference(one, two)
    for clock in (1720, 40, 1900, 120), (1600, 895, 1725, 935):  # and when the film ends
        ImageDraw.Draw(off).rectangle(clock, 0)
    r, g, bl = off.split()
    n = sum(ImageChops.lighter(ImageChops.lighter(r, g), bl).histogram()[9:])
    if n > 200:
        print("%s: %d pixels, in %s" % (name, n, off.point(lambda v: 255 * (v > 8)).getbbox()))
        wrong += 1
print("%d of %d differ" % (wrong, len(names)))
sys.exit(wrong > 0)
