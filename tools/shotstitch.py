#!/usr/bin/env python3
"""SH4DER-PVR: join four quarter screenshots into one picture twice the width and height.
Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

    python tools/shotstitch.py <top-left> <top-right> <bottom-left> <bottom-right> <out.png>
        [--width 640]
    python tools/shotstitch.py --self-test

A program that renders a still picture as four quarters, each a full screen, takes one
screenshot of each (sh4der_netshot, tools/netload/sh4der_netload.h). This tool puts them side
by side with no overlap: four 640 x 480 quarters make one 1280 x 960 PNG. Each quarter is a .raw
file (RGB565), a .raw32 file (32-bit) or a PNG; tools/shot565.py describes the two raw formats.
All four must be the same size. Needs Pillow.
"""
import argparse
import os
import sys

import shot565

CORNERS = ("top-left", "top-right", "bottom-left", "bottom-right")


def load(path, width):
    """One quarter as a Pillow RGB image."""
    from PIL import Image

    pixel = shot565.PIXEL_BYTES.get(os.path.splitext(path)[1].lower())
    if pixel is None:
        return Image.open(path).convert("RGB")
    with open(path, "rb") as f:
        return shot565.to_image(f.read(), width, pixel)


def stitch(quarters):
    """The four images, in CORNERS order, joined into one."""
    from PIL import Image

    w, h = quarters[0].size
    for name, q in zip(CORNERS, quarters):
        if q.size != (w, h):
            raise ValueError("the %s quarter is %d x %d, not %d x %d" % (name, *q.size, w, h))
    out = Image.new("RGB", (2 * w, 2 * h))
    for i, q in enumerate(quarters):
        out.paste(q, ((i % 2) * w, (i // 2) * h))
    return out


def self_test():
    """Four 2 x 2 quarters, two in each raw format, each one flat colour, joined into 4 x 4."""
    colours = [(255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255)]
    raw = {
        (255, 0, 0): (2, bytes([0x00, 0xf8])),
        (0, 255, 0): (4, bytes([0, 255, 0, 0])),
        (0, 0, 255): (2, bytes([0x1f, 0x00])),
        (255, 255, 255): (4, bytes([255, 255, 255, 0])),
    }
    quarters = [shot565.to_image(raw[c][1] * 4, 2, raw[c][0]) for c in colours]
    out = stitch(quarters)
    if out.size != (4, 4):
        raise SystemExit("shotstitch self-test: size %s" % (out.size,))
    for y in range(4):
        for x in range(4):
            want = colours[(y // 2) * 2 + x // 2]
            if out.getpixel((x, y)) != want:
                raise SystemExit("shotstitch self-test: pixel %d, %d is %s, not %s"
                                 % (x, y, out.getpixel((x, y)), want))
    try:
        stitch(quarters[:3] + [shot565.to_image(bytes(4), 1, 2)])
    except ValueError:
        pass
    else:
        raise SystemExit("shotstitch self-test: quarters of different sizes were accepted")
    print("shotstitch self-test ok")
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("files", nargs="*",
                    help="top-left, top-right, bottom-left, bottom-right, out.png")
    ap.add_argument("--width", type=int, default=640, help="pixels in a raw quarter's row")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if len(a.files) != 5:
        ap.error("give the four quarters, then the PNG to write")
    try:
        out = stitch([load(p, a.width) for p in a.files[:4]])
    except ValueError as e:
        raise SystemExit("shotstitch: %s" % e)
    out.save(a.files[4])
    print("%s: %d x %d" % (a.files[4], out.width, out.height))
    return 0


if __name__ == "__main__":
    sys.exit(main())
