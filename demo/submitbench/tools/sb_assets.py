#!/usr/bin/env python3
"""The submit bench's detail texture: a grey grain from a picture in this repository.

demo/submitbench/tools/sb_assets.py
Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

    python demo/submitbench/tools/sb_assets.py <out.h>

Writes one header (refused when it is there already) with sb_tex_detail: 256 x 256 RGB565 in the
PVR's twiddled order, 32-byte aligned. It is the concrete picture
demo/pl4nar/assets/ambientcg/Concrete034_1K-JPG_Color.jpg made grey, scaled to 64 x 64, tiled 4 x 4, and squeezed to the range DETAIL_LO..1 so that a
multiply pass darkens a surface a little and never blacks it out. The picture in the repository
is never changed. Needs Pillow and numpy.
"""
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
PICTURE = os.path.join(ROOT, "demo", "pl4nar", "assets", "ambientcg",
                       "Concrete034_1K-JPG_Color.jpg")
SIZE = 256
TILE = 64
DETAIL_LO = 0.62
SPREAD = 2.5          # standard deviations mapped onto the range


def spread_bits(v):
    """The bits of v moved to the even places: the PVR's twiddled order interleaves x and y."""
    out = np.zeros_like(v)
    for bit in range(9):
        out |= ((v >> bit) & 1) << (2 * bit)
    return out


def detail():
    grey = np.asarray(Image.open(PICTURE).convert("L").resize((TILE, TILE), Image.LANCZOS),
                      dtype=np.float64)
    norm = (grey - grey.mean()) / (grey.std() * SPREAD) * 0.5 + 0.5
    level = DETAIL_LO + (1.0 - DETAIL_LO) * np.clip(norm, 0.0, 1.0)
    tiled = np.tile(level, (SIZE // TILE, SIZE // TILE))
    v = np.round(tiled * 255.0).astype(np.uint16)
    texels = ((v >> 3) << 11) | ((v >> 2) << 5) | (v >> 3)
    y, x = np.mgrid[0:SIZE, 0:SIZE].astype(np.uint32)
    order = spread_bits(y) | (spread_bits(x) << 1)       # y in the low bit of each pair
    out = np.zeros(SIZE * SIZE, dtype=np.uint16)
    out[order.reshape(-1)] = texels.reshape(-1)
    return out


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    path = sys.argv[1]
    if os.path.exists(path):
        raise SystemExit("refuse existing file: %s" % path)
    texels = detail()
    with open(path, "w") as f:
        f.write("/* made by demo/submitbench/tools/sb_assets.py: do not edit */\n")
        f.write("#define SB_DETAIL_SIZE %du\n\n" % SIZE)
        f.write("static const uint16_t sb_tex_detail[%du] __attribute__((aligned(32))) = {\n"
                % texels.size)
        for i in range(0, texels.size, 16):
            f.write("    " + ", ".join("0x%04x" % v for v in texels[i:i + 16]) + ",\n")
        f.write("};\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
