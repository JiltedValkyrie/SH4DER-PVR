---
title: "Split screen [split]: a movable divider for a left and a right half, and how to add it"
tags: [effect, split, clip, divider]
updated: 2026-12-06
sources: [include/sh4der_split.h, test/split_test.c, include/sh4der_pvrx.h, README.md "The split screen divider", README.md "Split tuning"]
---
# Split screen [split]: a movable divider for a left and a right half, and how to add it

**What you will learn:** how the divider's place is kept and stepped, what each half's clip rectangle is, how to draw a left look and a right look, and how the automatic sweep works.
**For:** a programmer who wants two looks side by side, one on the left and one on the right, with a divider the player moves with the triggers, or one that sweeps by itself.

> **In plain words.** The screen is cut into a left half and a right half by a dividing line. Each half shows its own look, so you can compare two versions of a scene. The line moves one column of [tiles](../glossary.md) (32 pixels) at a time, with the triggers or on its own. A half that is hidden, because the line is at the very edge, draws nothing at all.

## Try this first

1. The screen grid: `SH4DER_SPLIT_TILE` 32 pixels, `SH4DER_SPLIT_COLS` 20 columns and `SH4DER_SPLIT_ROWS` 15 rows, for a 640 by 480 screen.
2. Start the line in the middle: `sh4der_split_middle(SH4DER_SPLIT_COLS)`, which gives 10.
3. Move it each frame with `sh4der_split_step`. A press moves it once. Held, it moves one column every `SH4DER_SPLIT_REPEAT` (6) frames, across the 20 columns. With both triggers down, or neither, it does not move.
4. Call `sh4der_split_halves` for each half's clip. Send a half's look only when that half is not hidden.
5. Keep the labels in the title-safe area, from `SH4DER_SPLIT_SAFE_X0` (64) to `SH4DER_SPLIT_SAFE_X1` (576) pixels. `sh4der_split_label_x` gives the place, or -1 when there is no room.

Header: [sh4der_split.h](../../include/sh4der_split.h). Guide: [Tools and safety](../start-here/genre-tools-and-safety.md).

## What it does

The PVR's user clip works in 32-pixel tiles. On a 640 by 480 screen that is 20 columns, so the line has 21 places, `d` from 0 to 20. The left half is tile columns 0 to d minus 1. The right half is columns d to 19. At `d` 0 the left half is hidden, and at `d` 20 the right half is hidden. A hidden half has no clip rectangle, so send nothing for it.

The header is maths and the held-trigger stepping. It sends nothing. Your program sets each half's clip and sends its look. The header needs no SH4ZAM call, only the C library.

**The held trigger.** A press moves the line one column, at once. While the trigger stays down, the line moves one column each time the repeat count runs out. If the trigger is let go and pressed again, the count starts over.

**The automatic sweep.** `sh4der_split_sweep` moves the line from the middle to the left end, to the right end, and back to the middle, one column at a time. At the middle it pauses, so both halves can be read, and then it goes again. A trigger held down stops the sweep where it is, and the sweep carries on from there when the trigger is let go. A line the player has moved is picked up from where it stands.

## When to use it

- A before-and-after comparison: the same scene with two settings, one on each side.
- A divider the player moves with the triggers, or the automatic sweep when nobody holds the pad.

## How to add it

### What you need

- `include/` on the include path. The header is plain C.
- A way to set the user clip inside an open list. The [PVR extras [pvrx]](pvrx.md) layer gives `sh4der_pvrx_clip_set`.
- A dummy polygon header for that list (untextured, any clip mode), compiled once at load.

### At load

1. Put the line in the middle: `d = sh4der_split_middle(SH4DER_SPLIT_COLS);`
2. Keep a `sh4der_split_step_t` (zeroed) and two `sh4der_split_half_t` in the program.
3. Compile the dummy polygon header for the list you draw the looks in.
4. For the automatic sweep: `sh4der_split_sweep_init(&sweep, now_ms)`, with a `sh4der_split_sweep_t` kept in the program.

### Each frame

5. Step the line: `d = sh4der_split_step(&step, d, SH4DER_SPLIT_COLS, lt_down, rt_down);`, passing each trigger as 1 when down. Or, for the sweep, `d = sh4der_split_sweep(&sweep, d, SH4DER_SPLIT_COLS, now_ms, trigger_held);`.
6. `sh4der_split_halves(d, SH4DER_SPLIT_COLS, SH4DER_SPLIT_ROWS, &left, &right);`
7. Inside the open list, for each half that is not hidden: set its clip with `sh4der_pvrx_clip_set(&dummy, tx0, ty0, tx1, ty1)`, then send that half's look. The look's polygon headers must use a user clip mode (`PVR_USERCLIP_INSIDE` or `PVR_USERCLIP_OUTSIDE`), or the clip does nothing.
8. Draw the dividing line at `sh4der_split_x(d)`, unless `sh4der_split_at_end(d, SH4DER_SPLIT_COLS)` says the line is at an edge.
9. Put each side's label at `sh4der_split_label_x(&left, width)` and `sh4der_split_label_x(&right, width)`. Draw it only where the result is not -1.

### Code sketch

The looks are your own draws. `draw_look_a` and `draw_look_b` stand for them.

```c
#include <kos.h>
#include "sh4der_split.h"
#include "sh4der_pvrx.h"

static unsigned d;                          /* the line: 0 .. SH4DER_SPLIT_COLS */
static sh4der_split_step_t step;            /* zeroed */
static sh4der_split_half_t left, right;
static pvr_poly_hdr_t dummy;                /* compiled once at load, for the list the looks are in */

void split_init(void) {
    d = sh4der_split_middle(SH4DER_SPLIT_COLS);
}

/* Inside the open list. lt, rt: the triggers, 1 when down. */
void split_frame(int lt, int rt) {
    d = sh4der_split_step(&step, d, SH4DER_SPLIT_COLS, lt, rt);
    sh4der_split_halves(d, SH4DER_SPLIT_COLS, SH4DER_SPLIT_ROWS, &left, &right);

    if (!left.hidden) {
        sh4der_pvrx_clip_set(&dummy, left.tx0, left.ty0, left.tx1, left.ty1);
        draw_look_a();                      /* its polygon headers use a user clip mode */
    }
    if (!right.hidden) {
        sh4der_pvrx_clip_set(&dummy, right.tx0, right.ty0, right.tx1, right.ty1);
        draw_look_b();
    }
    if (!sh4der_split_at_end(d, SH4DER_SPLIT_COLS))
        draw_divider(sh4der_split_x(d));    /* your line, at this pixel column */
}

/* The automatic sweep, in place of the triggers: */
static sh4der_split_sweep_t sweep;
/* at load:   sh4der_split_sweep_init(&sweep, now_ms);                        */
/* each frame: d = sh4der_split_sweep(&sweep, d, SH4DER_SPLIT_COLS, now_ms, trigger_held); */
```

## Settings that matter

From README "Split tuning". These are the header's macros. All are plain integers, and none is set at run time.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_SPLIT_TILE` | 32 | Tile size in pixels, the PVR's user clip unit. |
| `SH4DER_SPLIT_COLS` | 20 | Tile columns across the screen (640 / 32). The line has `COLS + 1` places. |
| `SH4DER_SPLIT_ROWS` | 15 | Tile rows down the screen (480 / 32). |
| `SH4DER_SPLIT_REPEAT` | 6 | Frames between steps while a trigger is held. |
| `SH4DER_SPLIT_SWEEP_STEP_MS` | 150 | Automatic sweep: the wait between two steps. One end to the other is 20 columns; middle to an end, to the other end and back to the middle is 40 steps. |
| `SH4DER_SPLIT_SWEEP_HOLD_MS` | 2500 | Automatic sweep: the pause at the middle at the end of each sweep. |
| `SH4DER_SPLIT_SAFE_X0` | 64 | Title-safe area, left side, in pixels. |
| `SH4DER_SPLIT_SAFE_X1` | 576 | Title-safe area, right side, in pixels. |

## Pitfalls

- **A hidden half gets no send and no clip.** A clip rectangle cannot be empty. Leave the half out of the list entirely.
- **Set both clips every frame.** The PVR takes a new clip one polygon early, so a dummy polygon has to go before each change of clip. `sh4der_pvrx_clip_set` sends the dummy for you. Call it for each half every frame, not once at load.
- **The clip is in whole tiles, and both ends count.** `tx1` is the last tile column the half keeps. With `d` at 10, the left half's `tx1` is 9.
- **A look with no user clip ignores the clip.** Its polygon headers must use `PVR_USERCLIP_INSIDE` or `PVR_USERCLIP_OUTSIDE`.
- **The triggers together do nothing.** Both down, or neither, is no move, by design.
- **The sweep waits while a trigger is held.** Pass the trigger as `trigger_held`. Do not call the step and the sweep in the same frame: each returns the new place, so the line would move twice.
- **Labels: -1 means no room.** Check the result before you draw.
- **The line stops at the ends.** `sh4der_split_step` and the sweep both hold `d` between 0 and `SH4DER_SPLIT_COLS`.

## Related

- [PVR extras [pvrx]](pvrx.md): the clip call and the dummy polygon it sends.
- [Result pages [page]](page.md): the title-safe area the labels keep to.
- [Tools and safety](../start-here/genre-tools-and-safety.md): the genre guide.
