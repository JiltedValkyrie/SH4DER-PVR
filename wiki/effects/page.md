---
title: "page (result pages for console tests)"
tags: [effect, page, text, graph, result]
updated: 2026-12-06
sources: [include/sh4der_page.h, test/page_test.c, tools/page_crc.py, wiki/reference.md "The page kit (result pages)", demo/psm/psm_page.h (forward)]
---
# page: result pages for console tests

**What you will learn:** how a test program prints its numbers on a page that can be photographed and checked, how the CRC line works, how to draw a graph beside the numbers, and how to read a typed page back.
**For:** a programmer who runs timing or capture tests on a Dreamcast and needs the results on the television, readable and checkable.

> **In plain words.** A test program writes its numbers as lines of text, and this kit draws them as pages on the television: 64 characters a line, 22 lines a page, with a title and a checksum at the top. Someone photographs the page and types it back, and the checksum tells whether the typing matches what the program wrote. Graph pages show the shape of a result (a line over frames, bars over passes). The exact numbers stay on the text pages.

## What it looks like

A page has a header line: the title, the page number out of the total, the button hints, and `CRC xxxxxxxx`. The CRC is a short code worked out from the page's text (a checksum), so a typed copy can be checked against it. Under it come up to 22 rows of text, in a small 8 x 16 font cut down from the console's BIOS font. All of it sits inside the title-safe area of the picture (x 64 .. 575, y 48 .. 431), which is the part of the picture a television will not cut off at the edges. A graph page has a title, two labelled axes with numbered ticks, up to four series as lines with point marks or as grouped bars, and a legend.

## How to add it

Header: [include/sh4der_page.h](../../include/sh4der_page.h).

1. **Include it after `<kos.h>`.** `<kos.h>` is the header of KallistiOS, the open-source system library for the Dreamcast. The kit uses `bfont_draw`, `vram_s` and `vid_clear` from it. Set the prefix before the include if you want something other than `pg` on the serial line (the text output that goes to a debug cable): `#define PG_PREFIX "app"`.
2. **Once, after the video mode is 640 x 480 RGB565 (16-bit colour):** `pg_init()`. It draws the letter shapes (the glyphs) into RAM.
3. **As the test runs, write its lines:** `pg_say("fmt", ...)` for each line, with `printf` style arguments. Each line also goes to the serial line with the prefix. A line longer than the page goes on, indented, on the next row. The kit cuts the line at a space in its second half when there is one, so a number is usually not split. When there is no space in that half, the line is cut at the full width, which can split a word or a number.
4. **Start a new page where you want one:** `pg_break()`.
5. **For a graph:** `pg_plot(title, xlabel, ylabel, bars)` makes a graph and returns a pointer to it. `bars` is 0 for lines with point marks (x is a number) and 1 for grouped bars (x is ignored: the points are taken in order, one for each group). Then `pg_series(p, name)` starts a series (one line, or one set of bars), and the points that follow belong to it: `pg_point(p, x, y)`. For bars, `pg_cat(p, name)` gives the name under each group, in order.
6. **Once the PVR (the Dreamcast's graphics chip) is shut down, show a page:** `pg_draw(page, title, keys)`. `keys` is the text of the button hints, which appears after `A/B` in the header line. `page` counts from 0, and `pg_pages()` gives the number of pages (text pages first, then graphs). `pg_page_crc(page)` gives a page's CRC.
7. **Check a photographed page.** Type its lines into a text file, then run `python tools/page_crc.py page.txt <CRC from the page header>`. The tool prints whether the typed page matches the CRC, and which line needed a trailing space if one was needed. `python tools/page_crc.py --self-test` checks the tool itself.

In order: call `pg_init` once. Then call `pg_say`, `pg_break` and the graph calls as the test runs. Call `pg_draw` after the PVR is shut down.

## Settings

These are defined by the client before the include. Each has a default when the client leaves it out.

| Macro | Default | What it does |
|---|---|---|
| `PG_PREFIX` | `"pg"` | The prefix on each serial line. Set it before the include. |
| `PG_BIG` | 0 | 0 uses the 8 x 16 small font: 64 x 22 characters. 1 uses the BIOS font's own size, 12 x 24: 42 x 14 characters. |
| `PG_TOP` | 0 | Rows kept free under the header line. 1 keeps one more (21 rows a page), for [the effect label line](fxlabel.md) when it takes two rows. |
| `PG_LINES_MAX` | 900 | The most text lines kept for one test run. |

The graph limits are fixed in the header: up to 16 graphs in a run (`PG_PLOTS`), 4 series a graph (`PG_SERIES`), 64 points a series (`PG_POINTS`), and 12 bar groups (`PG_CATS`). The y axis starts at 0 unless a series goes below 0; the x axis runs from the least x to the greatest x. The top is rounded up to 1, 2 or 5 times a power of ten.

## Pitfalls

- **Draw only after the PVR is shut down.** The kit draws straight into the frame buffer and does not change the PVR's settings. Do not use it for a live view.
- **Put the numbers you will read back on a text page.** A graph shows the shape of a result, not its exact values.
- **The CRC is of the content, not the picture.** It is the CRC-32 of each text line as shown, with a line feed after each, up to the last line that is not empty. For a graph it is the title, each series' name, and each point's y value rounded to a whole number.
- **A trailing space at a cut is invisible in a photograph.** The cut takes its space with it; where the text had two spaces there, the first one stays at the end of the line and cannot be seen. `tools/page_crc.py` tries one more trailing space at the end of a line that a continued line follows, and reports which line needed it.
- **Include `<kos.h>` first,** or the kit's `bfont_draw`, `vram_s` and `vid_clear` are not defined.
- **Keep `PG_TOP` at 1** when the effect label line takes two rows (see [fxlabel](fxlabel.md)).

## Related

- [fxlabel](fxlabel.md): the label line on a page.
- [qrpage](qrpage.md): the same text as QR codes.
- `demo/psm/`: the programs that print pages. `demo/psm/psm_page.h` forwards to this kit and uses the same `pg_*` and `PG_*` names.
