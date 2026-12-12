---
title: "Effect label line [fxlabel]: what a screen says it draws"
tags: [effect, label, page, live view, credits]
updated: 2026-12-06
sources: [include/sh4der_fxlabel.h, test/fxlabel_test.c, demo/psm/test/fx_tables_test.c, demo/psm/ao/ao_fx.h, demo/psm/hero/hero_fx.h, demo/pl4nar/src/pl4nar_fx.h, wiki/reference.md "The effect labels"]
---
# Effect label line [fxlabel]: what a screen says it draws

**What you will learn:** how a demo screen says, in one small line of text, which effects it uses and how each one is done, and the rules that keep that label true.
**For:** a programmer whose demo or test screen should say honestly what it draws.

## What it is

Each demo screen shows a small line of text such as "Ambient Occlusion  SH-4  Baked". Every entry in it has three parts:

- the effect's name, as graphics programmers usually call it;
- who does the work: the SH-4 (the Dreamcast's main processor), the PVR (its graphics chip), or both (see the [glossary](../glossary.md));
- when the work is done: baked before the game starts drawing frames, kept in a texture, or redone every frame.

This header (fxlabel, `sh4der_fxlabel.h`) turns a table of such entries into lines that fit on the screen. It refuses to shorten a name to make a table fit. Each program keeps its own tables; the rules and the code that lays out the text belong to the library.

**What it looks like:** one or two lines of small grey text, with every "Realtime<<" in yellow.

## Rules for an honest label

- **The name** is the usual name in the graphics field, not the name of one of our modules. Call it "Shadow Mapping" only where a depth is compared against a shadow map. If the objects that cast shadows are drawn into a texture and that texture is laid on the ground with no depth compare, call it a "Projected Shadow".
- **Bloom** is only for a bright map taken from the finished frame. A glowing mesh drawn round a light is a "Soft Halo" or a "Glow".
- **Who does the work** is `FX_SH4`, `FX_PVR` or `FX_BOTH`. The graphics chip counts only when it does work that belongs to the effect: drawing into a texture for the effect (a render target pass), a texture that carries the effect, or an alpha test. Simply drawing something the processor worked out (a vertex colour, or an offset colour, the second vertex colour added after the texture) counts as the processor's work. `FX_NONE` prints the name alone.
- **When it is done** is `FX_BAKED` (worked out before the frame loop and kept in each vertex), `FX_TEXTURE` (worked out before the frame loop and kept in a texture) or `FX_REALTIME` (worked out every frame, and marked with `<<`).

## Try this first

1. Write one table of `fx_entry_t` for each mode your program has. Each entry is `{ name, who, when, detail }`, and `detail` may be NULL. `detail` is a short note that tells two entries of the same name apart, such as "Lightmap" or "movers".
2. On a live screen: call `fx_format(&t, table, n)`, then draw `t.line[0]` and `t.line[1]` with your own text drawing code.
3. On a result page: after `pg_draw`, call `fx_page(table, n)`.

Header: [include/sh4der_fxlabel.h](../../include/sh4der_fxlabel.h).

## How to add it

1. **For each mode:** write a table of `fx_entry_t`, with at most `FX_MAX` entries.
2. **On a live screen**, call one of these:
   - `fx_format(fx_text_t *t, const fx_entry_t *e, unsigned n)` for a whole screen.
   - `fx_format_merged(t, e, n)` works like `fx_format`. When that does not fit, it groups the names that share who and when into one entry ("N1, N2: WHO When") and leaves the details out.
   - `fx_format_split(t, left, nl, right, nr)` for a screen cut into two halves. Entries that match on both sides are joined and marked with their side: L for the left half, R for the right half, L+R for both.

   Each returns 1 when everything fitted (the same value is in `t.fits`). Draw `t.line[0]` to `t.line[t.lines - 1]`. To colour the Realtime marks, `fx_marked(&t, line, column)` says whether a character lies inside one.
3. **On a result page** (one of the text pages a test program shows at its end, see [page](page.md)): `fx_page(e, n)`, called after `pg_draw`, draws the label in the row under the title. Include `sh4der_page.h` before this header. A second line appears only if you define `PG_TOP 1` before you include `sh4der_page.h`, and a third only with `PG_TOP 2`. If you want the text so that you can draw it yourself, call `fx_format_page(&t, e, n)` or `fx_format_page_n(&t, e, n, max_lines)` instead. Details are always left out on a page.
4. **Hiding the label:** pass your program's own button combination through `fx_hide_chord(held, hit, &hidden)`: `held` is 1 while your program's own modifier button is down, and `hit` is 1 on the frame its own hide button is pressed. Result pages always show the label.

## Settings

| Name | Value | Meaning |
|---|---|---|
| `FX_COLS` | 64 | Characters per line |
| `FX_LINES` | 2 | Lines on a live screen |
| `FX_LINES_MAX` | 3 | Lines on a result page (with `PG_TOP 2`) |
| `FX_MAX` | 16 | Entries per table (both halves of a split screen counted together) |
| `FX_MARK` | `"<<"` | The mark after Realtime |

## Pitfalls

- A table that does not fit says so by returning 0. Shorten the table, never the names.
- A label that names an effect the program does not draw is a lie, and the header forbids it. Check each name against the code it names.
- Turn the label off while a demo times itself automatically. The label is a blended strip of text, so it adds pixels for the graphics chip to fill and changes the timing.
- `fx_page` needs `sh4der_page.h` to be included first.
- `demo/psm/test/fx_tables_test.c` (run by `make test-demo`) checks every program's tables. Add yours there.

## See also

- [page](page.md): the result page the label line sits on.
- The tables in the programs: `demo/psm/ao/ao_fx.h`, `demo/psm/hero/hero_fx.h`, `demo/pl4nar/src/pl4nar_fx.h`.
