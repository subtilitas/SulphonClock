#!/usr/bin/env python3
"""Contact sheets from simulator screenshots: sheet.py <dir> <glob> <columns> <out-prefix> [per-sheet]"""
import glob, sys
from PIL import Image
d, pat, cols, out = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
per = int(sys.argv[5]) if len(sys.argv) > 5 else 6
fs = sorted(glob.glob(f"{d}/{pat}"))
for k in range(0, len(fs), per):
    part = [Image.open(f) for f in fs[k:k + per]]
    w, h = part[0].size
    rows = (len(part) + cols - 1) // cols
    im = Image.new("RGB", (cols * (w + 4), rows * (h + 4)), (40, 40, 40))
    for i, p in enumerate(part):
        im.paste(p, ((i % cols) * (w + 4), (i // cols) * (h + 4)))
    im.save(f"{out}{k // per}.png")
