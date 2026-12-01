#!/usr/bin/env python3
"""Box art for the suite disc: the clay room with its baked occlusion and the hens, with the title on top.

Copyright (c) 2026 Jilted Valkyrie. See ../../../../LICENSE.

Input: boxart_render.png, a host render of the AO split demo's scene C (demo/psm/ao): the baked-occlusion clay look,
1920 x 1440, made by demo/psm/ao/test/ao4_scene_test.c in its "boxart" mode (see CREDITS.md for the command line).
Output: boxart_1024.png (the square master), boxart_512.png, boxart_128.png.

The title is drawn here from a 5 x 7 grid of cells, glyph shapes of our own: no font file is used.

Run:  py boxart.py            (needs Pillow; reads and writes next to this script)
"""
import os
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
TITLE = ("SH4DER-PVR", "DEMO SUITE")
SIZE = 1024
SS = 4                      # drawing scale for the title's anti-aliasing

GLYPHS = {
    "S": (".####", "#....", "#....", ".###.", "....#", "....#", "####."),
    "H": ("#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"),
    "4": ("...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."),
    "D": ("####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."),
    "E": ("#####", "#....", "#....", "####.", "#....", "#....", "#####"),
    "R": ("####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"),
    "-": (".....", ".....", ".....", "#####", ".....", ".....", "....."),
    "P": ("####.", "#...#", "#...#", "####.", "#....", "#....", "#...."),
    "V": ("#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."),
    "M": ("#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"),
    "O": (".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."),
    "U": ("#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."),
    "I": ("#####", "..#..", "..#..", "..#..", "..#..", "..#..", "#####"),
    "T": ("#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."),
    " ": (".....",) * 7,
}


def title_layer(size, cell, gap, x0, y0, line_gap):
    """An RGBA layer with the two title lines: white cells, a soft dark shadow under them."""
    big = size * SS
    mask = Image.new("L", (big, big), 0)
    d = ImageDraw.Draw(mask)
    step = cell + gap
    for li, line in enumerate(TITLE):
        for ci, ch in enumerate(line):
            gx = x0 + ci * 6 * step
            gy = y0 + li * (7 * step + line_gap)
            for ry, row in enumerate(GLYPHS[ch]):
                for rx, c in enumerate(row):
                    if c == "#":
                        px, py = (gx + rx * step) * SS, (gy + ry * step) * SS
                        d.rounded_rectangle((px, py, px + cell * SS, py + cell * SS), radius=cell * SS // 12, fill=255)
    mask = mask.resize((size, size), Image.LANCZOS)
    return mask


def main():
    src = Image.open(os.path.join(HERE, "boxart_render.png")).convert("RGB")
    w, h = src.size
    side = min(w, h)
    left = (w - side) // 2 + 0
    art = src.crop((left, 0, left + side, side)).resize((SIZE, SIZE), Image.LANCZOS)

    # a dark fade from the top so the title reads on the walls
    fade = Image.new("L", (1, SIZE), 0)
    for y in range(SIZE):
        t = max(0.0, 1.0 - y / (SIZE * 0.42))
        fade.putpixel((0, y), int(255 * 0.78 * t))
    fade = fade.resize((SIZE, SIZE))
    art = Image.composite(Image.new("RGB", (SIZE, SIZE), (14, 16, 22)), art, fade)

    cell, gap = 14, 0
    step = cell + gap
    text_w = (10 * 6 - 1) * step - gap
    x0 = (SIZE - text_w) // 2
    y0 = 58
    line_gap = 26
    mask = title_layer(SIZE, cell, gap, x0, y0, line_gap)

    from PIL import ImageFilter
    shadow = mask.filter(ImageFilter.GaussianBlur(7)).point(lambda v: int(v * 0.8))
    shadow_off = Image.new("L", (SIZE, SIZE), 0)
    shadow_off.paste(shadow, (0, 4))
    art = Image.composite(Image.new("RGB", (SIZE, SIZE), (0, 0, 0)), art, shadow_off)
    art = Image.composite(Image.new("RGB", (SIZE, SIZE), (250, 250, 246)), art, mask)

    art.save(os.path.join(HERE, "boxart_1024.png"))
    art.resize((512, 512), Image.LANCZOS).save(os.path.join(HERE, "boxart_512.png"))
    art.resize((128, 128), Image.LANCZOS).save(os.path.join(HERE, "boxart_128.png"))
    print("wrote boxart_1024.png, boxart_512.png, boxart_128.png in", HERE)
    return 0


if __name__ == "__main__":
    sys.exit(main())
