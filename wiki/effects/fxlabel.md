---
title: "fxlabel (the effect label line)"
tags: [effect, label, page, live view, credits]
updated: 2026-12-06
sources: [include/sh4der_fxlabel.h, test/fxlabel_test.c, demo/psm/test/fx_tables_test.c, demo/psm/ao/ao_fx.h, demo/psm/hero/hero_fx.h, demo/pl4nar/src/pl4nar_fx.h, README.md "The effect labels"]
---
# fxlabel: the effect label line

**What you will learn:** how a demo screen says, in one small line, which effects are in use and how each is done, and the rules that keep such a label true.
**For:** a programmer whose demo or test screen should say honestly what it draws.

## What it is

Each screen says, in small text, things like "Ambient Occlusion  SH-4  Baked". The words are the field's usual names, and each entry says who does the work (the SH-4, the PVR, or both) and when it is worked out (baked before the frame, kept in a texture, or every frame). This header turns a table of such entries into lines that fit the screen, and it refuses to shorten a name to make a table fit. The tables stay in each program; the rules and the formatter are the library's.

**What it looks like:** one or two lines of small grey text, with every "Realtime<<" in yellow.

## The rules

- **name:** the field's usual name, not a module's name. "Shadow Mapping" only where a depth is compared against a map; casters drawn into a render target and laid on the ground with no compare are a "Projected Shadow".
- **Bloom** only for a bright map taken from the finished frame. A glow mesh round a light is a "Soft Halo" or "Glow".
- **who:** `FX_SH4`, `FX_PVR` or `FX_BOTH`. The PVR counts only when it does work that belongs to the effect (a render target pass, a texture that carries the effect, an alpha test). Drawing what the SH-4 computed (a vertex colour, an offset colour) is the SH-4's effect. `FX_NONE` prints the name alone.
- **when:** `FX_BAKED` (before the frame loop, kept in a vertex), `FX_TEXTURE` (before the loop, kept in a texture), `FX_REALTIME` (every frame, marked `<<`).

## Try this first

1. One table of `fx_entry_t` per mode your program has: `{ name, who, when, detail }` (detail may be NULL).
2. Live view: `fx_format(&t, table, n)`, then draw `t.line[0]` and `t.line[1]` with your own text path.
3. Result page: after `pg_draw`, `fx_page(table, n)`.

Header: [include/sh4der_fxlabel.h](../../include/sh4der_fxlabel.h).

## How to add it

1. **Each mode:** a table of `fx_entry_t`, at most `FX_MAX` entries.
2. **Live view:** one of
   - `fx_format(fx_text_t *t, const fx_entry_t *e, unsigned n)`: a whole screen;
   - `fx_format_merged(t, e, n)`: as `fx_format`; when that does not fit, the names that share who and when are grouped ("N1, N2: WHO When") and the details are left out;
   - `fx_format_split(t, left, nl, right, nr)`: a screen cut in two; matching entries are joined with their side (L, R, L+R).
   Each returns 1 when everything fitted (also `t.fits`). Draw `t.line[0]` to `t.line[t.lines - 1]`; `fx_marked(&t, line, column)` says whether a character is inside a Realtime mark, for its colour.
3. **Result page:** `fx_page(e, n)` after `pg_draw` draws the label in the row under the title. It needs `sh4der_page.h` included first. A second line shows only with `PG_TOP 1` defined before the include, a third with `PG_TOP 2`. Or `fx_format_page(&t, e, n)` / `fx_format_page_n(&t, e, n, max_lines)` to get the text and draw it yourself. A detail is left out of a page.
4. **Hiding:** your program's own button chord through `fx_hide_chord(held, hit, &hidden)`. Result pages always show the line.

## Settings

| Name | Value | Meaning |
|---|---|---|
| `FX_COLS` | 64 | Characters a line |
| `FX_LINES` | 2 | Lines in a live view |
| `FX_LINES_MAX` | 3 | Lines on a result page (with `PG_TOP 2`) |
| `FX_MAX` | 16 | Entries a table (both halves of a split together) |
| `FX_MARK` | `"<<"` | The Realtime mark |

## Pitfalls

- A table that does not fit says so (a return of 0). Shorten the table, never the names.
- A label that names an effect the program does not draw is a lie the header forbids; check each name against the code it names.
- Turn the label off during timed autorun stages: it is a blended strip of text and adds fill.
- `fx_page` needs `sh4der_page.h` first.
- `demo/psm/test/fx_tables_test.c` (in `make test-demo`) checks every program's tables; add yours there.

## See also

- [page](page.md): the result page the label line sits on.
- The tables in the programs: `demo/psm/ao/ao_fx.h`, `demo/psm/hero/hero_fx.h`, `demo/pl4nar/src/pl4nar_fx.h`.
