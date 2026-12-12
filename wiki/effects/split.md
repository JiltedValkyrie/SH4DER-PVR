---
title: "Split screen [split]: a movable divider for a left and a right half, and how to add it"
tags: [effect, split, clip, divider]
updated: 2026-12-06
sources: [include/sh4der_split.h, test/split_test.c, include/sh4der_pvrx.h, wiki/reference.md "The split screen divider", wiki/reference.md "Split tuning"]
---
# Split screen [split]: a movable divider for a left and a right half, and how to add it

**What you will learn:** how the divider's place is kept and moved, what a clip rectangle is for each half and how to set it, how to draw one look on the left and another on the right, and how the automatic sweep works.
**For:** a programmer who wants two looks side by side, one on the left and one on the right, with a divider the player moves with the triggers, or one that sweeps by itself.

> **In plain words.** The screen is cut into a left half and a right half by a dividing line. Each half shows its own look, which is whatever your program draws inside that half. So you can compare two versions of a scene. The line moves one column of [tiles](../glossary.md) (32 pixels) at a time, either with the triggers or on its own. A half that is hidden, because the line is at the very edge, draws nothing at all.

## Try this first

1. The screen is cut into tiles. The tile size is `SH4DER_SPLIT_TILE` pixels (32). On a 640 by 480 screen there are `SH4DER_SPLIT_COLS` columns (20) and `SH4DER_SPLIT_ROWS` rows (15).
2. Start the line in the middle with `sh4der_split_middle(SH4DER_SPLIT_COLS)`. That gives 10, the middle place.
3. Move the line each frame with `sh4der_split_step`. One press of a trigger moves the line one column. Held down, the line moves one column every `SH4DER_SPLIT_REPEAT` (6) frames, so it can cross all 20 columns. If both triggers are down, or neither is, the line does not move.
4. Call `sh4der_split_halves` to get each half's clip rectangle. Send a half's look only when that half is not hidden.
5. Keep the labels inside the title-safe area, which is the part of the screen that stays visible on any TV. It runs from `SH4DER_SPLIT_SAFE_X0` (64) to `SH4DER_SPLIT_SAFE_X1` (576) pixels. `sh4der_split_label_x` gives the place for a label, or -1 when there is no room for it.

Header: [sh4der_split.h](../../include/sh4der_split.h). Guide: [Tools and safety](../start-here/genre-tools-and-safety.md), a guide to effects like this one.

## What it does

The PVR (the graphics chip) can limit drawing to a rectangle that your program sets. This is called the user clip. The chip counts that clip in 32-pixel tiles. On a 640 by 480 screen there are 20 tile columns, so the line can stand in 21 places. The place is called `d`, and it runs from 0 to 20. The left half is tile columns 0 up to `d` minus 1. The right half is columns `d` up to 19. At `d` 0 the left half is hidden, and at `d` 20 the right half is hidden. A hidden half has no clip rectangle, so send nothing for it.

The header holds only the maths and the held-trigger stepping. It sends nothing. Your program sets each half's clip and sends that half's look. The header makes no calls to SH4ZAM (a separate maths library, by another author, that this library depends on) and needs only the C library.

**The held trigger.** A press moves the line one column, at once. While the trigger stays down, the line moves one column each time the repeat count runs out. The repeat count is the number of frames set by `SH4DER_SPLIT_REPEAT`. If the trigger is let go and pressed again, the count starts over.

**The automatic sweep.** `sh4der_split_sweep` moves the line from the middle to the left end, then to the right end, then back to the middle, one column at a time. It pauses at the middle so that both halves can be read, and then it starts again. A trigger held down stops the sweep where it is. When the trigger is let go, the sweep carries on from there. If the player has moved the line, the sweep picks it up from where it stands.

## When to use it

- A before-and-after comparison: the same scene with two settings, one setting on each side.
- A divider the player moves with the triggers, or the automatic sweep, for when nobody is holding the pad.

## How to add it

### What you need

- `include/` on your include path. The header is plain C.
- A way to set the user clip inside an open drawing list (the batch of polygons the chip is given in one go). The [PVR Extensions](pvrx.md) layer gives `sh4der_pvrx_clip_set`.
- A dummy polygon header for that list: a polygon header that is untextured and can use any clip mode, compiled once at load.

### At load

1. Put the line in the middle with `d = sh4der_split_middle(SH4DER_SPLIT_COLS);`.
2. Keep one `sh4der_split_step_t`, zeroed, and two `sh4der_split_half_t` values (one for each half) in the program.
3. Compile the dummy polygon header for the list you draw the looks in.
4. For the automatic sweep, keep a `sh4der_split_sweep_t` in the program, and start it with `sh4der_split_sweep_init(&sweep, now_ms)`.

### Each frame

5. Move the line with `d = sh4der_split_step(&step, d, SH4DER_SPLIT_COLS, lt_down, rt_down);`. Pass each trigger as 1 when it is down. To use the sweep instead, call `d = sh4der_split_sweep(&sweep, d, SH4DER_SPLIT_COLS, now_ms, trigger_held);`.
6. Work out each half's clip with `sh4der_split_halves(d, SH4DER_SPLIT_COLS, SH4DER_SPLIT_ROWS, &left, &right);`.
7. Inside the open list, do the following for each half that is not hidden. Set its clip with `sh4der_pvrx_clip_set(&dummy, tx0, ty0, tx1, ty1)`, then send that half's look. The polygon headers in the look must use a user clip mode (`PVR_USERCLIP_INSIDE` or `PVR_USERCLIP_OUTSIDE`). Otherwise the clip does nothing.
8. Draw the dividing line at the pixel column `sh4der_split_x(d)`. Skip it when `sh4der_split_at_end(d, SH4DER_SPLIT_COLS)` says the line is at an edge.
9. Place each side's label with `sh4der_split_label_x(&left, width)` for the left half, and `sh4der_split_label_x(&right, width)` for the right. Draw a label only where the result is not -1.

### Code sketch

The looks are your own drawing code. `draw_look_a` and `draw_look_b` stand in for them.

```c
#include <kos.h>
#include "sh4der_split.h"
#include "sh4der_pvrx.h"

static unsigned d;                          /* the line's place: from 0 to SH4DER_SPLIT_COLS */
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

The values below come from the README's "Split tuning" section. They are the header's macros. All are plain integers, and none can be changed while the program runs.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_SPLIT_TILE` | 32 | The tile size in pixels. It is the unit the PVR's user clip uses. |
| `SH4DER_SPLIT_COLS` | 20 | The tile columns across the screen (640 / 32). The line has `COLS + 1` places. |
| `SH4DER_SPLIT_ROWS` | 15 | The tile rows down the screen (480 / 32). |
| `SH4DER_SPLIT_REPEAT` | 6 | The frames between steps while a trigger is held. |
| `SH4DER_SPLIT_SWEEP_STEP_MS` | 150 | Automatic sweep: the wait between two steps, in milliseconds. Going from one end to the other is 20 columns. Going from the middle to one end, on to the other end, and back to the middle is 40 steps. |
| `SH4DER_SPLIT_SWEEP_HOLD_MS` | 2500 | Automatic sweep: the pause at the middle at the end of each sweep, in milliseconds. |
| `SH4DER_SPLIT_SAFE_X0` | 64 | The left edge of the title-safe area, in pixels. |
| `SH4DER_SPLIT_SAFE_X1` | 576 | The right edge of the title-safe area, in pixels. |

## Pitfalls

- **A hidden half gets no send and no clip.** A clip rectangle cannot be empty, so leave the half out of the list entirely.
- **Set both clips every frame.** The PVR applies a new clip one polygon too early: the polygon sent just before the clip change is already clipped with the new rectangle. So the change would land on the last real polygon before it. A dummy polygon (a triangle off the left edge of the screen that draws nothing) has to go before each change of clip, so the early change lands on it instead. `sh4der_pvrx_clip_set` sends the dummy for you. Call it for each half every frame, not once at load.
- **The clip counts whole tiles, and both ends count.** `tx1` is the last tile column that the half keeps. With `d` at 10, the left half's `tx1` is 9.
- **A look without a user clip mode ignores the clip.** Its polygon headers must use `PVR_USERCLIP_INSIDE` or `PVR_USERCLIP_OUTSIDE`.
- **Both triggers together do nothing.** With both down, or neither, the line does not move. That is by design.
- **The sweep pauses while a trigger is held.** Pass the trigger as `trigger_held`. Do not call the step and the sweep in the same frame. Each one returns the new place, so the line would move twice.
- **A label result of -1 means there is no room.** Check the result before you draw.
- **The line stops at the ends.** `sh4der_split_step` and the sweep both keep `d` between 0 and `SH4DER_SPLIT_COLS`.

## Related

- [PVR Extensions](pvrx.md): the clip call, and the dummy polygon it sends.
- [Result pages [page]](page.md): the title-safe area that the labels stay inside.
- [Tools and safety](../start-here/genre-tools-and-safety.md): a guide to effects like this one.
