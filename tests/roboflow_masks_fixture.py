#!/usr/bin/env python3
"""Generate small OpenCV contour inputs; native CTest owns assertions."""
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
import json
import sys
import cv2
import numpy as np

cases = []
def add(mask):
    contours = cv2.findContours(mask, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)[0]
    points = max(contours, key=len).reshape(-1, 2).tolist() if contours else []
    cases.append({"width": int(mask.shape[1]), "height": int(mask.shape[0]),
                  "pixels": "".join("1" if x else "0" for x in mask.flat), "points": points})

for shape in ((1, 1), (1, 12), (12, 1), (8, 9)):
    for fill in (0, 1):
        add(np.full(shape, fill, dtype=np.uint8))
nested = np.zeros((29, 31), dtype=np.uint8)
nested[1:28, 1:30] = 1
nested[3:26, 3:28] = 0
for y in range(6, 23):
    nested[y, 6:25 if y % 2 else 9] = 1
add(nested)
rng = np.random.default_rng(49174)
for _ in range(24):
    add((rng.random((17, 19)) > .55).astype(np.uint8))
with open(sys.argv[1], "w", encoding="utf-8") as out:
    json.dump({"opencv": cv2.__version__, "numpy": np.__version__, "cases": cases}, out, separators=(",", ":"))
