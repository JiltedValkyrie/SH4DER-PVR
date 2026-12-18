#!/usr/bin/env python3
"""SH4DER-PVR: a rough picture of a test map from the bench camera, drawn on the PC.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python tools/apex/preview.py <geometry.dcb> <out.png> [--frame F] [--wire]

Draws every triangle that faces the eye in its vertex colour, farthest first, with the
camera of apex_report.py (bench frame F). There is no texture and no depth buffer, so it only
shows where the geometry is and how dense it is; the console screenshot is the real picture.
`--wire` outlines each triangle, to show the triangle size.
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import apex_report as ar  # noqa: E402
import dcbs  # noqa: E402

SKY = (64, 77, 102)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("map")
    ap.add_argument("out")
    ap.add_argument("--frame", type=int, default=0)
    ap.add_argument("--wire", action="store_true")
    a = ap.parse_args()
    flat = ar.Flat(dcbs.read(a.map))
    eye, at = ar.orbit_camera(flat, a.frame)
    basis = ar.view_basis(eye, at)
    v = ar.to_view(flat.pos, eye, basis)
    z = v[:, 2]
    zs = np.where(z > ar.NEAR_Z, z, 1.0)
    sx = ar.SCREEN_W * 0.5 + ar.FOCAL * v[:, 0] / zs
    sy = ar.SCREEN_H * 0.5 - ar.FOCAL * v[:, 1] / zs
    tri = flat.slots
    keep = ~(z[tri] <= ar.NEAR_Z).any(axis=1) & ~flat.zero_area
    px, py = sx[tri], -sy[tri]
    area2 = (px[:, 1] - px[:, 0]) * (py[:, 2] - py[:, 0]) - \
            (px[:, 2] - px[:, 0]) * (py[:, 1] - py[:, 0])
    keep &= area2 > 0
    idx = np.nonzero(keep)[0]
    depth = z[tri[idx]].mean(axis=1)
    idx = idx[np.argsort(-depth)]
    argb = np.concatenate([c.vtx["argb"] for c in dcbs.read(a.map).chunks]).astype(np.int64)
    img = Image.new("RGB", (ar.SCREEN_W, ar.SCREEN_H), SKY)
    draw = ImageDraw.Draw(img)
    for t in idx:
        a3 = tri[t]
        col = argb[a3]
        rgb = tuple(int(((col >> s) & 255).mean()) for s in (16, 8, 0))
        poly = [(float(sx[i]), float(sy[i])) for i in a3]
        draw.polygon(poly, fill=rgb, outline=(0, 0, 0) if a.wire else None)
    img.save(a.out)
    print("%s: %d triangles drawn" % (a.out, len(idx)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
