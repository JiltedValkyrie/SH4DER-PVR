#!/usr/bin/env python3
"""SH4DER-PVR: turn screenshot .raw and .raw32 files into PNGs.
Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

    python tools/shot565.py <file or folder> ... [--width 640]
    python tools/shot565.py --self-test

These are the files sh4der_netshot writes in file mode (tools/netload/sh4der_netload.h): the pixel
rows, top row first, with no header.

| File   | Display mode | Each pixel                                         |
|--------|--------------|----------------------------------------------------|
| .raw   | RGB565       | two bytes, little-endian: red 5 bits high, blue low |
| .raw32 | 32-bit       | four bytes: blue, green, red, unused               |

The height is the file size over one row. Each PNG is written next to its file, with the same
name. Needs Pillow.
"""
import argparse
import glob
import os
import sys

PIXEL_BYTES = {".raw": 2, ".raw32": 4}
# Pillow's raw decoders for each pixel size: RGB565 and blue-green-red-unused.
DECODER = {2: "BGR;16", 4: "BGRX"}


def to_image(data, width, pixel):
    """A Pillow RGB image of `data`: rows of `width` pixels, `pixel` bytes each."""
    from PIL import Image

    row = width * pixel
    if width <= 0 or not data or len(data) % row:
        raise ValueError("%d bytes is not whole rows of %d pixels" % (len(data), width))
    return Image.frombytes("RGB", (width, len(data) // row), bytes(data), "raw", DECODER[pixel])


def convert(path, width):
    pixel = PIXEL_BYTES.get(os.path.splitext(path)[1].lower())
    if pixel is None:
        print("%s: not a .raw or .raw32 file; skipped" % path)
        return False
    with open(path, "rb") as f:
        data = f.read()
    try:
        img = to_image(data, width, pixel)
    except ValueError as e:
        print("%s: %s; skipped" % (path, e))
        return False
    out = os.path.splitext(path)[0] + ".png"
    img.save(out)
    print("%s: %d x %d" % (out, img.width, img.height))
    return True


def self_test():
    """Decodes a known 2 x 2 picture in each format: red, green / blue, white."""
    want = [(255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255)]
    pictures = {
        2: bytes([0x00, 0xf8, 0xe0, 0x07, 0x1f, 0x00, 0xff, 0xff]),
        4: bytes([0, 0, 255, 0, 0, 255, 0, 0, 255, 0, 0, 0, 255, 255, 255, 0]),
    }
    for pixel, data in pictures.items():
        img = to_image(data, 2, pixel)
        got = [img.getpixel((x, y)) for y in range(2) for x in range(2)]
        if got != want:
            raise SystemExit("shot565 self-test: %d-byte pixels gave %s" % (pixel, got))
    try:
        to_image(bytes(6), 2, 2)
    except ValueError:
        pass
    else:
        raise SystemExit("shot565 self-test: a part row was accepted")
    print("shot565 self-test ok")
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("paths", nargs="*", help=".raw or .raw32 files, or folders of them")
    ap.add_argument("--width", type=int, default=640, help="pixels in a row (default 640)")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if not a.paths:
        ap.error("give files or folders")
    files = []
    for p in a.paths:
        if os.path.isdir(p):
            files += sorted(glob.glob(os.path.join(p, "*.raw")) +
                            glob.glob(os.path.join(p, "*.raw32")))
        else:
            files.append(p)
    ok = all([convert(f, a.width) for f in files])
    return 0 if ok and files else 1


if __name__ == "__main__":
    sys.exit(main())
