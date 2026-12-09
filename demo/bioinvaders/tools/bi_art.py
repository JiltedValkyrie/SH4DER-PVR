#!/usr/bin/env python3
"""Bio Invaders: turn the title picture in art/ into the texture file the game loads.
Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

    python demo/bioinvaders/tools/bi_art.py <picture.png> <out.TEX>
    python demo/bioinvaders/tools/bi_art.py --self-test

The game plays the title picture from a worn video tape (include/sh4der_vhs.h). The tape's rows sway sideways, so the
texture covers the screen's 640 pixels plus 24 more on each side. To keep the picture at its own shape, it is scaled
to 640 x 480, given 24 mirrored columns on each side, and that 688 x 480 picture is scaled back to 640 x 480 texels.
Each texel is written as RGB565 with a small ordered dither, low byte first, row by row from the top, with no header:
614,400 bytes. The original in art/ is never changed. Needs Pillow. It refuses to write over a file that is already
there.
"""
import os
import sys

W, H = 640, 480
EDGE = 24                       # SH4DER_VHS_OVERSCAN
BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5]


def pack565(rgb_bytes, width=0):
    """RGB888 bytes to RGB565, low byte first; with a width, a 4 x 4 ordered dither of under one step"""
    out = bytearray(len(rgb_bytes) // 3 * 2)
    for i in range(0, len(rgb_bytes), 3):
        r, g, b = rgb_bytes[i], rgb_bytes[i + 1], rgb_bytes[i + 2]
        if width:
            p = i // 3
            d = BAYER[(p // width % 4) * 4 + p % width % 4]
            r = min(255, r + d // 2)
            g = min(255, g + d // 4)
            b = min(255, b + d // 2)
        v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        out[i // 3 * 2] = v & 255
        out[i // 3 * 2 + 1] = v >> 8
    return bytes(out)


def tape_picture(im):
    """the picture with mirrored sides, squeezed to W x H"""
    from PIL import Image, ImageOps

    im = im.convert("RGB").resize((W, H), Image.LANCZOS)
    wide = Image.new("RGB", (W + 2 * EDGE, H))
    wide.paste(ImageOps.mirror(im.crop((0, 0, EDGE, H))), (0, 0))
    wide.paste(im, (EDGE, 0))
    wide.paste(ImageOps.mirror(im.crop((W - EDGE, 0, W, H))), (W + EDGE, 0))
    return wide.resize((W, H), Image.LANCZOS)


def convert(src, dst):
    from PIL import Image

    if os.path.exists(dst):
        raise SystemExit("refuse to write over %s" % dst)
    data = pack565(tape_picture(Image.open(src)).tobytes(), W)
    assert len(data) == W * H * 2
    with open(dst, "wb") as f:
        f.write(data)
    print("%s -> %s (%d B)" % (src, dst, len(data)))


def self_test():
    assert pack565(bytes([255, 255, 255])) == b"\xff\xff"
    assert pack565(bytes([0, 0, 0])) == b"\x00\x00"
    assert pack565(bytes([255, 0, 0])) == b"\x00\xf8"
    assert pack565(bytes([0, 255, 0])) == b"\xe0\x07"
    assert pack565(bytes([0, 0, 255])) == b"\x1f\x00"
    assert pack565(bytes([8, 4, 8, 16, 8, 16])) == b"\x21\x08\x42\x10"
    assert pack565(bytes([255, 255, 255] * 16), 4) == b"\xff\xff" * 16
    print("bi_art.py self-test: OK")


if __name__ == "__main__":
    if sys.argv[1:] == ["--self-test"]:
        self_test()
    elif len(sys.argv) == 3:
        convert(sys.argv[1], sys.argv[2])
    else:
        raise SystemExit(__doc__)
