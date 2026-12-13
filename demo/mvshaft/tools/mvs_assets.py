#!/usr/bin/env python3
"""The light shaft demo's textures: two real pictures from this repository as C arrays.

demo/mvshaft/tools/mvs_assets.py
Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

    python demo/mvshaft/tools/mvs_assets.py <out.h>

Writes one header (refused when it is there already) with two 256 x 256 RGB565 textures in the
PVR's twiddled order, each 32-byte aligned:
  mvs_tex_floor   demo/pl4nar/assets/ambientcg/Concrete034_1K-JPG_Color.jpg
  mvs_tex_wall    demo/pl4nar/assets/ambientcg/Bricks075A_1K-JPG_Color.jpg
The pictures in the repository are never changed. Needs Pillow and numpy.
"""
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
ART = os.path.join(ROOT, "demo", "pl4nar", "assets", "ambientcg")
SIZE = 256
TEXTURES = [
    ("mvs_tex_floor", "Concrete034_1K-JPG_Color.jpg"),
    ("mvs_tex_wall", "Bricks075A_1K-JPG_Color.jpg"),
]


def spread(v):
    """The bits of v moved to the even places: the PVR's twiddled order interleaves x and y."""
    out = np.zeros_like(v)
    for bit in range(9):
        out |= ((v >> bit) & 1) << (2 * bit)
    return out


def twiddled_565(path):
    rgb = np.asarray(Image.open(path).convert("RGB").resize((SIZE, SIZE), Image.LANCZOS),
                     dtype=np.uint16)
    texels = ((rgb[..., 0] >> 3) << 11) | ((rgb[..., 1] >> 2) << 5) | (rgb[..., 2] >> 3)
    y, x = np.mgrid[0:SIZE, 0:SIZE].astype(np.uint32)
    order = spread(y) | (spread(x) << 1)       # y in the low bit of each pair, x above it
    out = np.zeros(SIZE * SIZE, dtype=np.uint16)
    out[order.reshape(-1)] = texels.reshape(-1)
    return out


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    path = sys.argv[1]
    if os.path.exists(path):
        raise SystemExit("refuse existing file: %s" % path)
    with open(path, "w") as f:
        f.write("/* made by demo/mvshaft/tools/mvs_assets.py: do not edit */\n")
        f.write("#define MVS_TEX_SIZE %du\n\n" % SIZE)
        for name, picture in TEXTURES:
            texels = twiddled_565(os.path.join(ART, picture))
            f.write("/* %s, %d x %d RGB565 twiddled */\n" % (picture, SIZE, SIZE))
            f.write("static const uint16_t %s[%du] __attribute__((aligned(32))) = {\n"
                    % (name, texels.size))
            for i in range(0, texels.size, 16):
                f.write("    " + ", ".join("0x%04x" % v for v in texels[i:i + 16]) + ",\n")
            f.write("};\n\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
