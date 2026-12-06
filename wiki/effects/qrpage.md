---
title: "QR result pages [qrpage]: the test set"
tags: [effect, qr, page, photograph, test]
updated: 2026-12-06
sources: [include/sh4der_qrpage.h, test/qrpage_test.c, tools/qr_check.py, demo/psm/qr/qr_page.h, demo/psm/tools/fetch.py, demo/psm/fetch_table.json]
---
# QR result pages [qrpage]: the test set

**What you will learn:** what a QR code on a result page is for, the seven sets the header draws, where the encoder comes from (the code that makes the QR pattern), and how to draw a set step by step.
**For:** a programmer who wants a result to reach a phone as a code, instead of being typed from a photograph of the screen.

> **In plain words.** A result page is photographed off a television, and the numbers on it are typed in by hand. A QR code (the square of black and white dots a phone camera reads) on the same page carries the same text, so nothing has to be typed. This header draws 16 codes, each with a known text, at several sizes, so you can see which size a phone can still read off a screen. Each code's text checks itself: it holds an id and a CRC (a checksum), so a decoded string can be checked against what it should say.

## What it looks like

Each code sits on a light square (the panel), with an empty border round it. The QR standard asks for that border, called the quiet zone. The code itself is black squares on that panel. A page has one set of codes. If the page has room to the right of its codes, the text goes there: a header, the version and size, the bytes a code holds, the panel level, and the id and CRC (a checksum) of each code. If there is no room, a header line is drawn above the codes, and the ids are listed below them. All of it stays inside the title-safe area of the screen (x 64 to 575, y 48 to 431). That is the part of the screen a television is sure to show.

## How to add it

1. **Get the encoder.** The codes are made by Project Nayuki's QR Code generator library (C, MIT licence). It is not in this repository. `python demo/psm/tools/fetch.py` downloads `qrcodegen.c` and `qrcodegen.h` into `demo/psm/assets/_dl` and checks their sha256 against `demo/psm/fetch_table.json`. A client gets the same two files from the same URLs, or from any copy of them.
2. **Include in this order:** `qrcodegen.h` first (this header needs its buffer size macro), then `sh4der_page.h` (the page kit, which draws text and rectangles into the frame buffer, the picture memory the screen shows, and clears it with `vid_clear`), then `sh4der_qrpage.h`. The header stops with `#error` when `sh4der_page.h` has not been included before it.
3. **Pick a set** from the table `qr_sets`, a `const qr_set_t` per page. For example `const qr_set_t *s = &qr_sets[0];` is the set of one 10-pixel code.
4. **Draw the page:** `qr_draw(&qr_sets[k], page, pages, 232);`. The last argument is the panel's level, 0 to 255. `page` (counted from 0) and `pages` only fill in the header line ("p1/7"). `qr_draw` clears the frame buffer first, then draws the page. It returns 1 when every code was encoded, and 0 when the encoder refused one (that panel is left empty).
5. **To get one code's text** without drawing it: `qr_fill(s, k, payload);` writes code `k`'s payload into a buffer of `QR_PAYLOAD_MAX + 1` bytes. `qr_encode(s, payload, code);` makes the code's modules in a `QR_BUF` buffer and returns 1 when the encoder took it. `qr_draw` does both steps itself; use these two calls when the same text must go somewhere else too.
6. **Send a code as its own payload string**, the text `q1 <id> <crc>|<data>` (see below). Do not use a code for a number that is not already on a text page.

Every payload has the same shape:

    q1 3-08-a 1a2b3c4d|...23 or 65 characters...

The id is `version-pixels-letter`. In `3-08-a`, 3 is the version, 08 is 8 pixels per module (a module is one black or white square of the code), and `a` is the first code of that size. The data is 23 characters for version 3 and 65 for version 5. A fixed generator makes it, seeded by the id. The CRC is the CRC-32 (the one zip uses) of the data, as eight hex digits. So a decoded string checks itself, and `tools/qr_check.py` can make every payload again from its id.

## Variants

**The seven sets** (`qr_sets`). Each row is one page. The row gives the version, the pixels per module, the number of codes on the page, and the number of columns they sit in.

| Index | Version | Pixels per module | Codes | Columns |
|---|---|---|---|---|
| 0 | 3 | 10 | 1 | 1 |
| 1 | 3 | 8 | 1 | 1 |
| 2 | 5 | 8 | 1 | 1 |
| 3 | 3 | 6 | 2 | 2 |
| 4 | 5 | 6 | 1 | 1 |
| 5 | 3 | 4 | 6 | 3 |
| 6 | 5 | 4 | 4 | 2 |

Version 3 is 29 modules along each side and holds 42 bytes. Version 5 is 37 modules along each side and holds 84 bytes. Both use error correction level M and byte mode, and every code is filled to its capacity. Error correction is extra data in the code that lets a phone rebuild a part that is smudged or unclear. The QR standard has four levels, L, M, Q and H, and M is the second, with a moderate amount of correction. Byte mode stores the text as one byte for each character. Together the seven sets make 16 codes.

**Text beside the codes or below them.** `qr_side_text(s)` says whether the page has room for the text at the right of its codes. `qr_draw` chooses the layout by it; you do not have to.

## Settings

| Name | Value | What it does |
|---|---|---|
| `QR_QUIET` | `4` | The light border round a code, in modules (the standard's quiet zone) |
| `QR_PAYLOAD_MAX` | `84` | The longest payload, in bytes (version 5's capacity) |
| `QR_BUF` | the encoder's buffer length for version 5 | The buffer a code's modules are written into |
| panel level (`qr_draw`'s last argument) | `232` of 255 to start | How light the panel is. 255 can bloom on a tube |
| `qr_sets` | the seven rows above | Which codes a page holds |

## Pitfalls

- **Include the encoder and the page kit before this header.** Without `qrcodegen.h` the buffer size macro is missing. Without `sh4der_page.h` the header stops with `#error`.
- **A code repeats the text on the page; it does not replace it.** Keep the number on the text page too.
- **A photograph is not a clean copy.** A code a phone reads from a television picture may still be read wrong. Check each decoded string against its CRC, and against its id: `tools/qr_check.py` does both, and with `--matrices <dump>` decodes the module dump that `test/qrpage_test.c` writes, using a decoder that shares no code with the encoder.
- **`qr_draw` clears the screen first.** Draw anything else on the page after the call, not before it.
- **The panel level is yours to set.** Start at 232. A brighter panel can bloom on some screens.
- **The test does not run without the encoder.** `test/qrpage_test.c` checks every payload's length, prefix and CRC, that the encoder takes each code at its fixed version, that a drawn page has every module the encoder gives, and that nothing is drawn outside the title-safe area. Without the encoder files the test is skipped and says so.

## Checks

- `test/qrpage_test.c`, run by `make test-demo` (with the encoder in place).
- `tools/qr_check.py --self-test` (run by `make test`), and `tools/qr_check.py --matrices <dump>` to decode a module dump.
- `demo/psm/qr/build.py` builds the test image (host test, then the program, then the disc).

## Related

- [Text result pages [page]](page.md): the text pages the codes sit beside. Every code's number must already be on one.
- Credit: the encoder is Project Nayuki's QR Code generator (MIT), https://www.nayuki.io/page/qr-code-generator-library. Its notice stays in the files; the credit is in `demo/psm/CREDITS.md`.

Header: [include/sh4der_qrpage.h](../../include/sh4der_qrpage.h). Test: [test/qrpage_test.c](../../test/qrpage_test.c). Decoder check: [tools/qr_check.py](../../tools/qr_check.py).
