#!/usr/bin/env python3
"""The DMA queue spike's textures: real pictures from this repository, at their real sizes,
as C arrays.

demo/dmaq/tools/dq_assets.py
Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

    python demo/dmaq/tools/dq_assets.py --out <folder>

Writes three C files into <folder> (each refused when it is there already):
  dq_title_ph.c   the PVR hacks disc's title picture, through
                  demo/pvrhacks/tools/title_art.py (ph_title_art)
  dq_title_pd.c   The Paper Dancers' title picture, the same tool with that game's settings
                  (pd_title_art)
  dq_assets.c     the rest:
    dq_tex_bio      Bio Invaders' title picture, through demo/bioinvaders/tools/bi_art.py
                    (640 x 480 RGB565, 614,400 bytes)
    dq_tex_box256   the box art texture demo/psm/suite/boxart/0GDTEX.PVR, its texels as the
                    file holds them (256 x 256 RGB565, twiddled, 131,072 bytes)
    dq_tex_box512   demo/psm/suite/boxart/boxart_512.png as RGB565, row after row
                    (524,288 bytes)
    dq_tex_icon128  demo/psm/suite/boxart/boxart_128.png as RGB565, row after row
                    (32,768 bytes)
Every array is 32-byte aligned. The pictures in the repository are never changed.
Needs Pillow and numpy.
"""
import argparse
import os
import struct
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
BOXART = os.path.join(ROOT, "demo", "psm", "suite", "boxart")
PVR_HEADER = 32                       # GBIX (16 bytes) and PVRT (16 bytes) in front of the texels


def refuse_existing(path):
    if os.path.exists(path):
        raise SystemExit("refuse existing file: %s" % path)


def run(argv):
    if subprocess.run(argv, cwd=ROOT).returncode:
        raise SystemExit("failed: %s" % " ".join(argv))


def rgb565(path):
    rgb = np.asarray(Image.open(path).convert("RGB"), dtype=np.uint16)
    return ((rgb[..., 0] >> 3) << 11) | ((rgb[..., 1] >> 2) << 5) | (rgb[..., 2] >> 3)


def pvr_texels(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"GBIX" or data[16:20] != b"PVRT":
        raise SystemExit("not a PVR texture: %s" % path)
    size = struct.unpack_from("<I", data, 20)[0] - 8
    return np.frombuffer(data[PVR_HEADER:PVR_HEADER + size], dtype="<u2")


def raw565(path):
    with open(path, "rb") as f:
        return np.frombuffer(f.read(), dtype="<u2")


def write_array(f, name, texels, note):
    flat = texels.reshape(-1)
    f.write("/* %s: %d bytes */\n" % (note, flat.size * 2))
    f.write("const uint16_t %s[%du] __attribute__((aligned(32))) = {\n" % (name, flat.size))
    for i in range(0, flat.size, 16):
        f.write("    " + ", ".join("0x%04x" % v for v in flat[i:i + 16]) + ",\n")
    f.write("};\n\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    title_ph = os.path.join(out, "dq_title_ph.c")
    title_pd = os.path.join(out, "dq_title_pd.c")
    rest = os.path.join(out, "dq_assets.c")
    bio_tex = os.path.join(out, "dq_bio.tex")
    for p in (title_ph, title_pd, rest, bio_tex):
        refuse_existing(p)

    title_art = os.path.join(ROOT, "demo", "pvrhacks", "tools", "title_art.py")
    run([sys.executable, title_art, "--out", title_ph])
    pd_art = os.path.join(ROOT, "demo", "thepaperdancers", "art")
    run([sys.executable, title_art, "--art-dir", pd_art,
         "--back", "the-paper-dancers-art.png", "--logo", "the-paper-dancers-title.png",
         "--symbol", "pd_title_art", "--logo-w", "380", "--logo-y", "6", "--logo-bottom", "230",
         "--key-fit", "--out", title_pd])
    run([sys.executable, os.path.join(ROOT, "demo", "bioinvaders", "tools", "bi_art.py"),
         os.path.join(ROOT, "demo", "bioinvaders", "art", "bio-invaders-title.png"), bio_tex])

    bio = raw565(bio_tex)
    box256 = pvr_texels(os.path.join(BOXART, "0GDTEX.PVR"))
    box512 = rgb565(os.path.join(BOXART, "boxart_512.png"))
    icon128 = rgb565(os.path.join(BOXART, "boxart_128.png"))
    sizes = ((bio, 640 * 480), (box256, 256 * 256), (box512, 512 * 512), (icon128, 128 * 128))
    if any(t.size != n for t, n in sizes):
        raise SystemExit("a texture is not the size expected")
    with open(rest, "w") as f:
        f.write("/* The DMA queue spike's textures, written by demo/dmaq/tools/dq_assets.py: "
                "do not edit. */\n\n")
        f.write("#include <stdint.h>\n\n")
        write_array(f, "dq_tex_bio", bio, "Bio Invaders' title picture, 640 x 480 RGB565")
        write_array(f, "dq_tex_box256", box256, "0GDTEX.PVR's texels, 256 x 256 RGB565 twiddled")
        write_array(f, "dq_tex_box512", box512, "boxart_512.png, 512 x 512 RGB565")
        write_array(f, "dq_tex_icon128", icon128, "boxart_128.png, 128 x 128 RGB565")
    print("assets: %s, %s, %s" % (title_ph, title_pd, rest))
    return 0


if __name__ == "__main__":
    sys.exit(main())
