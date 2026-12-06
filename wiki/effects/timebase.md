---
title: "Tape wobble [timebase]: how to bend a picture like a worn tape"
tags: [effect, timebase, tape, frame-texture]
updated: 2026-12-06
sources: [include/sh4der_timebase.h, include/sh4der_ca.h, src/sh4der_ca.c, README.md "The timebase effect", README.md "Timebase tuning", README.md "The frame texture and chromatic aberration", test/timebase_test.c]
---
# Tape wobble [timebase]: how to bend a picture like a worn tape

**What you will learn:** what the module works out each field, how to turn its shifts into bands of the finished picture, and the credit NTSCRT needs.
**For:** a programmer who wants a video tape look for a cutscene, a security monitor, a flashback or a broken broadcast.

> **In plain words.** A video tape never gives its lines exactly on time, so a picture played from one tears and wobbles sideways. The top rows hook to one side, the rows weave, and the bottom rows jump where the two heads take over from each other. This module works out how far each row slides in one frame. You draw the finished picture as bands, and slide each band by its row's amount. The timing model is a C port of parts of NTSCRT by Finn McKenty (MIT), so a program that uses it credits NTSCRT and its author.

## Try this first

Slide the rows of the finished picture sideways, as a worn tape would.

1. At load: `sh4der_timebase_init(&deck, 360, 640.0f);` for a 640-pixel-wide picture of 360 rows (the header's example). Then set the starting values on the struct: `tension` 0.375 (the header's recommended start, `include/sh4der_timebase.h`), `flutter` 0.135, `head_switch_us` 0.6, `afc_speed` 0.0 and `amount` 1.0. `init` sets `afc_speed` to 0.5, so the start value has to be set after it.
2. At load: `sh4der_timebase_reset(&st);`.
3. Each displayed field, from the main thread: `sh4der_timebase_field(&deck, &st, field, shift);`. Count `field` 0, 1, 2 and so on.
4. Draw the frame texture as bands: a mesh row every six picture rows, an overscan of 8 pixels, and `sh4der_ca_channel_rows` (two mesh cells across, `SH4DER_CA_ROWS_MESH_X`).
5. Draw the HUD and text after the bent picture, not through it.

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md) (the old film and tape row), or [Camera and screen](../start-here/genre-camera-and-screen.md). Header: [sh4der_timebase.h](../../include/sh4der_timebase.h).

## What it does

For one displayed field, the module works out how far each row sits sideways. It models four faults:

- **Head switching.** The deck's two heads take turns, one field each. The change-over, a few lines above the bottom, shows as a step: the bottom rows jump sideways. `head_switch_us` sets the step.
- **Drum flutter.** The drum's speed wavers, so the rows weave. `flutter` sets the amount.
- **Tension skew.** A tape pulled tighter or slacker than when it was recorded delivers its lines later, or earlier, down the field. The top rows hook sideways. `tension` runs from -1 to 1, and positive is tighter.
- **The television's lock.** A loop steers each scanned line toward the lines before it. It follows slow errors and cannot follow sudden ones, so the sudden ones show. `afc_speed` sets how fast the loop follows.

`amount` scales the three faults together. `line_noise` 1 adds the flutter's line-by-line roughness; 0 leaves it out.

The output is one shift in pixels for each row, positive to the right. The module draws nothing itself.

Not ported from the model: the capstan servo, tape stick-slip, creases, dubbing generations, picture search, signal noise and hum, the horizontal hold control, and the vertical oscillator (the rows never roll).

**Credit.** The model is a port to C of parts of NTSCRT, by Finn McKenty, under the MIT licence (Copyright (c) 2026 Finn McKenty). His notice is at the top of the header and stays there. A program that uses this module credits NTSCRT and its author beside SH4DER-PVR.

## How to add it

The module needs about 4.2 KB of stack during `sh4der_timebase_field`. It holds parameters (40 bytes) and state (4 bytes). The picture itself goes through a frame texture (see step 3 below).

### At load

1. `sh4der_timebase_init(&deck, rows, width_px);`. `rows` is the picture's rows, 1 to `SH4DER_TIMEBASE_ROWS_MAX` (480). `width_px` is the picture's width in pixels, 1 to 4096. Then set the fields (table below). `sh4der_timebase_valid(&deck)` says whether every field is in range.
2. `sh4der_timebase_reset(&st);`. This puts the television's loop at rest.
3. `sh4der_ca_setup(&gpu, 0, 1)` holds one full-size frame texture (640 x 480). `half` 1 gives 320 x 240. A return of 0 means no video memory: draw the picture without the tape look.

### Each displayed field

4. Draw the world into the texture: `sh4der_ca_begin(&gpu, 0)` in place of `pvr_scene_begin`. Draw the world in the opaque list, close the list, and end the scene (`sh4der_pvrx_scene_finish()` with the wait hook on). Then `sh4der_pvrx_wait_idle()`, because the screen must not read the texture until it is rendered.
5. `n = sh4der_timebase_field(&deck, &st, field, shift);`. It fills `shift[0]` to `shift[n - 1]`, one per row. It returns the rows written. It returns 0 and writes nothing for an invalid block, a missing pointer or a loop state that is not a number.
6. Choose the mesh rows: every sixth picture row. Each mesh row has a screen height, rising down the screen and never falling, and the shift for its picture row. If the picture has fewer rows than the screen has lines, scale the heights to the screen. Two mesh rows at the same height make a break, which is what a head switch looks like. Add the bottom row as well, so the bottom edge has its own shift.
7. In a new scene, draw the bands: `sh4der_ca_channel_rows(&gpu, 0, SH4DER_CA_GREEN, 0.0f, 640.0f, 480.0f, z, row_y, row_shift, m, 8.0f);` in the opaque list. Then `SH4DER_CA_RED` and `SH4DER_CA_BLUE` with the same arguments in the translucent list. Strength 0 gives no colour split. Draw the HUD after the three calls.

The overscan (the last argument, 8 pixels to start) must be at least as large as the largest shift. Otherwise the bend shows what is behind the picture at its edge.

### Code sketch

```c
#include <kos.h>
#include "sh4der_timebase.h"
#include "sh4der_ca.h"

#define PIC_ROWS  360u                 /* the picture's rows, the header's example */
#define MESH_STEP 6u                   /* a mesh row every six picture rows */
#define SCR_W     640.0f
#define SCR_H     480.0f

static sh4der_timebase_t deck;
static sh4der_timebase_state_t st;
static sh4der_ca_gpu_t gpu;
static float shift[PIC_ROWS];
static float row_y[PIC_ROWS / MESH_STEP + 2u], row_shift[PIC_ROWS / MESH_STEP + 2u];

void tape_load(void) {                         /* after pvr_init */
    sh4der_timebase_init(&deck, PIC_ROWS, SCR_W);
    sh4der_pvrx_wait_hook(1);
    deck.tension = 0.375f;
    deck.flutter = 0.135f;
    deck.head_switch_us = 0.6f;
    deck.afc_speed = 0.0f;
    deck.amount = 1.0f;
    sh4der_timebase_reset(&st);
    (void)sh4der_ca_setup(&gpu, 0, 1u);
}

/* field: counts from 0. z: the depth of the bands in the lists. */
void tape_frame(uint32_t field, float z) {
    unsigned m = 0, y;

    sh4der_ca_begin(&gpu, 0);                  /* the world goes into the frame texture */
    pvr_list_begin(PVR_LIST_OP_POLY);
    /* ... the world ... */
    pvr_list_finish();
    sh4der_pvrx_scene_finish();                /* the texture's scene ends here */
    sh4der_pvrx_wait_idle();                   /* and is rendered before the screen reads it */

    if (sh4der_timebase_field(&deck, &st, field, shift) != PIC_ROWS) return;
    for (y = 0; y < PIC_ROWS; y += MESH_STEP, m++) {
        row_y[m] = (float)y * (SCR_H / (float)PIC_ROWS);
        row_shift[m] = shift[y];
    }
    row_y[m] = SCR_H;                          /* the bottom edge, with its own shift */
    row_shift[m] = shift[PIC_ROWS - 1u];
    m++;

    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    sh4der_ca_channel_rows(&gpu, 0, SH4DER_CA_GREEN, 0.0f, SCR_W, SCR_H, z, row_y, row_shift, m, 8.0f);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    sh4der_ca_channel_rows(&gpu, 0, SH4DER_CA_RED, 0.0f, SCR_W, SCR_H, z, row_y, row_shift, m, 8.0f);
    sh4der_ca_channel_rows(&gpu, 0, SH4DER_CA_BLUE, 0.0f, SCR_W, SCR_H, z, row_y, row_shift, m, 8.0f);
    /* the HUD goes here, after the bent picture */
    pvr_list_finish();
    sh4der_pvrx_scene_finish();                /* the wait hook is on */
}
```

## Settings that matter

| Field | Start value | Range | What it does |
|---|---|---|---|
| `amount` | 1.0 | 0 to 1 | Scales the three faults together. 0 is no error at all. |
| `head_switch_us` | 0.6 | 0 to 8.0 | The step at the head switch. |
| `flutter` | 0.135 | 0 to 5.0 | The drum's weave. 1 is a worn deck at its realistic worst. |
| `tension` | 0.375 | -1 to 1 | Positive is tighter: the top rows hook. |
| `afc_speed` | 0.0 | 0 to 1 | How fast the television's lock follows. `init` sets 0.5. |
| `line_noise` | 1 (from `init`) | 0 or 1 | The flutter's line-by-line roughness: 1 adds it, 0 leaves it out. |
| `seed_lo`, `seed_hi` | the model's seed (from `init`) | any | Picks the wobble. Change it for a different tape. |
| `rows` | as given to `init` | 1 to 480 | Rows the module simulates (`SH4DER_TIMEBASE_ROWS_MAX`). |

Memory: 40 bytes of parameters and 4 bytes of state. About 4.2 KB of stack during a call. The frame texture is 640 KB at 640 x 480, or 160 KB at 320 x 240. The module itself uses no video memory.

## Pitfalls

- **Stack.** Call `sh4der_timebase_field` from the main thread, or any thread with about 4.2 KB of stack to spare. It keeps two arrays of one float a line on the stack. Do not call it from a small worker stack or an interrupt.
- **Overscan.** An overscan smaller than the largest shift shows what lies behind the picture at its edge.
- **Field order.** Pass the fields in order. A jump in the field number still gives a valid picture, but the loop has to settle again. `sh4der_timebase_reset` puts it back at rest.
- **Text.** Draw the HUD and text after the bent pass, on the screen. Anything drawn through the bands is bent too.
- **Bad input.** Check `sh4der_timebase_valid` at load. `sh4der_timebase_field` writes nothing when the block is not valid.
- **The credit.** Keep the NTSCRT notice in the header. Credit NTSCRT and Finn McKenty in your program's credits.

## Related

- [Colour fringe [ca]](ca.md): the frame texture and the band call, `sh4der_ca_channel_rows`.
- [Old film wear [film]](film.md): the wear of old film, laid over the same picture.
- [Camera and screen guide](../start-here/genre-camera-and-screen.md).
- [Frame budgets](../limits/budgets.md).
