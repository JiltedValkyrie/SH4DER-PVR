"""The PVR hacks disc's title picture: the menu's background with the logo on it, as RGB565 texels in a C file.

demo/pvrhacks/tools/title_art.py
Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

Reads the two pictures in demo/pvrhacks/art (never changes them):
  pvr-hacks-art.png    the background, scaled to the screen's 640 x 480
  pvr-hacks-title.png  the logo on a flat background; the flat colour is keyed out (each pixel's alpha from its distance
                       to that colour, its colour unmixed from it), the logo cut to its ink, scaled to LOGO_W pixels wide
                       and laid over the background's top middle, LOGO_Y pixels down
The tape look (include/sh4der_vhs.h) draws the texture over the screen's 640 pixels plus OVERSCAN more on each side, so
a row moved sideways never shows an empty edge. So the picture is given those sides (its edge columns mirrored) and
squeezed back to 640 texels: on screen its middle 640 pixels are the picture at its own shape.
Then the result is packed to RGB565 with a 4 x 4 ordered dither (the sky's and the floor's gradients would band without
it) and written as a C array, ph_title_art[640 * 480], one row of 640 after the other: the layout pvr_txr_load puts into
a 640-wide frame texture (sh4der_ca.h). The preview is the picture as the screen shows it, before the squeeze.

  python demo/pvrhacks/tools/title_art.py --out <folder>/ph_title_art.c [--preview <file>.png]

Another program's title picture is made the same way from its own two pictures: --art-dir, --back and --logo name them,
--symbol the C array, and --logo-w, --logo-y and --logo-bottom place the logo (The Paper Dancers' build.py does this).

Never overwrites a file. Needs Pillow and numpy.
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.normpath(os.path.join(HERE, "..", "art"))
W, H = 640, 480
LOGO_W = 432            # the logo's width on screen, pixels
LOGO_Y = 12             # its top, pixels from the screen's top
LOGO_BOTTOM_MAX = 150   # the menu's panels start under this (ph_menu.h, phu_layout with w->art)
KEY_LO, KEY_HI = 8.0, 28.0   # distance from the flat colour: fully clear at KEY_LO, fully ink at KEY_HI
CUT = 30.0              # the logo's ink, for its box: farther than this from the flat colour
OVERSCAN = 24           # pixels past each side the texture covers on screen (sh4der_vhs.h SH4DER_VHS_OVERSCAN)
BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], np.float32) / 16.0 - 0.5


def load(name):
    return np.asarray(Image.open(os.path.join(ART, name)).convert("RGB")).astype(np.float32)


BACK, LOGO = "pvr-hacks-art.png", "pvr-hacks-title.png"   # the two pictures in ART
KEY_FIT = False         # the logo's background is a smooth shade, not one flat colour: fit a surface to it (--key-fit)


def background_fit(im):
    """a smooth surface through the logo picture's background, channel by channel: a polynomial of the fourth degree in
    x and y fitted to the pixels far from the ink, three times, each time leaving out what the last fit called ink"""
    h, w = im.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    x, y = xx / w - 0.5, yy / h - 0.5
    terms = np.stack([np.ones_like(x), x, y, x * x, x * y, y * y, x ** 3, y ** 3, x * x * y, x * y * y, x ** 4, y ** 4,
                      x * x * y * y], axis=2).astype(np.float64)
    keep = np.ones((h, w), bool)
    bg = np.zeros_like(im)
    for _ in range(3):
        sel = keep[::4, ::4]
        a = terms[::4, ::4][sel]
        for c in range(3):
            coef, *_ = np.linalg.lstsq(a, im[::4, ::4, c][sel].astype(np.float64), rcond=None)
            bg[..., c] = terms @ coef
        keep = np.sqrt(((im - bg) ** 2).sum(axis=2)) < CUT * 0.5
    return bg


def resize(rgb, w, h):
    """a float picture scaled with Lanczos, channel by channel, kept in floats"""
    out = [np.asarray(Image.fromarray(rgb[..., c], mode="F").resize((w, h), Image.LANCZOS)) for c in range(rgb.shape[2])]
    return np.stack(out, axis=2)


def logo():
    """the logo cut to its ink, as premultiplied colour and alpha, LOGO_W wide"""
    im = load(LOGO)
    border = np.concatenate([im[:40].reshape(-1, 3), im[-40:].reshape(-1, 3), im[:, :40].reshape(-1, 3), im[:, -40:].reshape(-1, 3)])
    flat = background_fit(im) if KEY_FIT else np.median(border, axis=0)
    d = np.sqrt(((im - flat) ** 2).sum(axis=2))
    ys, xs = np.where(d > CUT)
    y0, y1, x0, x1 = max(ys.min() - 8, 0), min(ys.max() + 9, im.shape[0]), max(xs.min() - 8, 0), min(xs.max() + 9, im.shape[1])
    im, d = im[y0:y1, x0:x1], d[y0:y1, x0:x1]
    if KEY_FIT:
        flat = flat[y0:y1, x0:x1]
    a = np.clip((d - KEY_LO) / (KEY_HI - KEY_LO), 0.0, 1.0)
    pre = im - (1.0 - a[..., None]) * flat          # the colour times its alpha: the flat colour taken back out
    pre = np.clip(pre, 0.0, 255.0 * a[..., None])
    h = int(round(LOGO_W * pre.shape[0] / pre.shape[1]))
    rgba = resize(np.dstack([pre, a * 255.0]), LOGO_W, h)
    return np.clip(rgba[..., :3], 0, 255), np.clip(rgba[..., 3:] / 255.0, 0, 1)


def picture():
    back = np.clip(resize(load(BACK), W, H), 0, 255)
    pre, a = logo()
    lh = pre.shape[0]
    if LOGO_Y + lh > LOGO_BOTTOM_MAX:
        raise SystemExit("the logo is %d pixels tall: it would reach row %d, past %d" % (lh, LOGO_Y + lh, LOGO_BOTTOM_MAX))
    x = (W - LOGO_W) // 2
    region = back[LOGO_Y:LOGO_Y + lh, x:x + LOGO_W]
    back[LOGO_Y:LOGO_Y + lh, x:x + LOGO_W] = pre + (1.0 - a) * region
    return back


def squeezed(rgb):
    """the screen's picture with OVERSCAN mirrored columns each side, scaled back to W wide"""
    wide = np.pad(rgb, ((0, 0), (OVERSCAN, OVERSCAN), (0, 0)), mode="reflect")
    return np.clip(resize(wide, W, H), 0, 255)


def rgb565(rgb):
    """packed with an ordered dither of one step of each channel"""
    yy, xx = np.mgrid[0:rgb.shape[0], 0:rgb.shape[1]]
    t = BAYER[yy % 4, xx % 4]
    r = np.clip(np.floor(rgb[..., 0] / 255.0 * 31.0 + 0.5 + t), 0, 31).astype(np.uint16)
    g = np.clip(np.floor(rgb[..., 1] / 255.0 * 63.0 + 0.5 + t), 0, 63).astype(np.uint16)
    b = np.clip(np.floor(rgb[..., 2] / 255.0 * 31.0 + 0.5 + t), 0, 31).astype(np.uint16)
    return (r << 11) | (g << 5) | b


def write_new(path, mode):
    if os.path.exists(path):
        raise SystemExit("refuse existing file: %s" % path)
    return open(path, mode)


def main():
    global ART, BACK, LOGO, LOGO_W, LOGO_Y, LOGO_BOTTOM_MAX, KEY_FIT
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True, help="the C file to write")
    ap.add_argument("--preview", help="also write the picture, as packed, to this PNG")
    ap.add_argument("--art-dir", default=ART, help="the folder of the two pictures")
    ap.add_argument("--back", default=BACK, help="the background picture in --art-dir")
    ap.add_argument("--logo", default=LOGO, help="the logo on a flat background in --art-dir")
    ap.add_argument("--symbol", default="ph_title_art", help="the C array's name")
    ap.add_argument("--logo-w", type=int, default=LOGO_W, help="the logo's width on screen, pixels")
    ap.add_argument("--logo-y", type=int, default=LOGO_Y, help="its top, pixels from the screen's top")
    ap.add_argument("--logo-bottom", type=int, default=LOGO_BOTTOM_MAX, help="the lowest row the logo may reach")
    ap.add_argument("--key-fit", action="store_true", help="the logo's background is a smooth shade: fit a surface to it")
    a = ap.parse_args()
    ART, BACK, LOGO = os.path.abspath(a.art_dir), a.back, a.logo
    LOGO_W, LOGO_Y, LOGO_BOTTOM_MAX = a.logo_w, a.logo_y, a.logo_bottom
    KEY_FIT = a.key_fit
    rgb = picture()
    px = rgb565(squeezed(rgb))
    with write_new(a.out, "w") as f:
        f.write("/* A title picture, RGB565, 640 x 480, a row of 640 after the other.\n"
                "   Written by demo/pvrhacks/tools/title_art.py from %s and %s: do not edit. */\n\n"
                "#include <stdint.h>\n\n"
                "const uint16_t %s[640u * 480u] __attribute__((aligned(32))) = {\n" % (BACK, LOGO, a.symbol))
        flat = px.reshape(-1)
        for i in range(0, flat.size, 16):
            f.write("    " + ", ".join("0x%04x" % v for v in flat[i:i + 16]) + ",\n")
        f.write("};\n")
    print("title art: %s (%d texels, %d B as texels)" % (a.out, px.size, px.size * 2))
    if a.preview:
        shown = rgb565(rgb)
        out = np.dstack([(shown >> 11) * 255 // 31, ((shown >> 5) & 63) * 255 // 63, (shown & 31) * 255 // 31]).astype(np.uint8)
        with write_new(a.preview, "wb") as f:
            Image.fromarray(out, "RGB").save(f, format="PNG")
        print("preview: %s" % a.preview)
    return 0


if __name__ == "__main__":
    sys.exit(main())
