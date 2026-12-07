---
title: "Tape wobble [timebase]: how to bend a picture like a worn tape"
tags: [effect, timebase, tape, frame-texture]
updated: 2026-12-06
sources: [include/sh4der_timebase.h, include/sh4der_ca.h, src/sh4der_ca.c, README.md "The timebase effect", README.md "Timebase tuning", README.md "The frame texture and chromatic aberration", test/timebase_test.c]
---
# Tape wobble [timebase]: how to bend a picture like a worn tape

![tape wobble over a snowy street](../images/timebase.png)

**What you will learn:** what the module works out for each field of the picture, how to turn those shifts into bands on the finished picture, and the credit that NTSCRT needs.
**For:** a programmer who wants a video tape look for a cutscene, a security monitor, a flashback or a broken broadcast.

> **In plain words.** A video tape never gives its lines exactly on time, so a picture played from one tears and wobbles sideways. The top rows hook to one side, the rows weave, and the bottom rows jump where the two heads take over from each other. This module works out how far each row slides in one frame. You draw the finished picture as bands, and slide each band by its row's amount. The timing model is a C port of parts of NTSCRT by Finn McKenty (MIT), so a program that uses it credits NTSCRT and its author.

## Try this first

Slide the rows of the finished picture sideways, as a worn tape would.

1. At load, call `sh4der_timebase_init(&deck, 360, 640.0f);` for a picture 640 pixels wide and 360 rows high (the header's example). Then set the starting values on the struct. `tension` 0.375 sets how tight the tape is pulled, which makes the top rows hook sideways (the header's recommended start, `include/sh4der_timebase.h`). `flutter` 0.135 sets how much the spinning drum wavers. `head_switch_us` 0.6 sets the size of the step where the two heads take over. `afc_speed` 0.0 sets how fast the television steers each line to match the lines before it (its lock), and `amount` 1.0 sets how strong the three faults are together. `init` sets `afc_speed` to 0.5, so set it after the init call.
2. At load, call `sh4der_timebase_reset(&st);`.
3. For each field as it is shown, from the main thread, call `sh4der_timebase_field(&deck, &st, field, shift);`. Count `field` up from 0: 0, 1, 2 and so on.
4. Draw the frame texture as bands. The frame texture is the picture drawn into a texture, which the PVR (the Dreamcast's graphics chip) can then draw onto the screen. It is set up in step 3 of How to add it, under At load. Lay the bands on a mesh (a grid of triangles) with one mesh row for every six picture rows. Use an overscan of 8 pixels: the picture hangs that many pixels past the screen's left and right edges, so a bent row does not show what lies behind the picture at its edge. Draw with `sh4der_ca_channel_rows`, with two mesh cells across (`SH4DER_CA_ROWS_MESH_X`).
5. Draw the HUD (the on-screen display) and text after the bent picture, not through it.

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md) (the old film and tape row), or [Camera and screen](../start-here/genre-camera-and-screen.md). Header: [sh4der_timebase.h](../../include/sh4der_timebase.h).

## What it does

For one displayed field, the module works out how far each row sits sideways. A field is one half of a television picture: its alternate lines. The module models four faults:

- **Head switching.** A video deck has two heads that take turns, one field each. The change-over, a few lines above the bottom, shows as a step: the bottom rows jump sideways. `head_switch_us` sets the size of the step.
- **Drum flutter.** The drum (the spinning part that carries the heads) wavers in speed, so the rows weave from side to side. `flutter` sets how much.
- **Tension skew.** A tape pulled tighter or looser than it was when recorded delivers its lines later, or earlier, down the field. The top rows hook sideways. `tension` runs from -1 to 1. Positive means tighter.
- **The television's lock.** The television steers each scanned line toward the lines before it, using a loop. The loop follows slow errors but cannot follow sudden ones, so the sudden ones show. `afc_speed` sets how fast the loop follows.

`amount` scales the deck's three faults together: head switching, drum flutter and tension skew. It does not change the television's lock (`afc_speed`). `line_noise` 1 adds the flutter's roughness from line to line, and 0 leaves it out.

The output is one shift in pixels for each row, positive to the right. The module draws nothing itself.

Left out of the port, from the model: the capstan servo (the motor control that drives the tape at a steady speed), tape stick-slip, creases, dubbing generations, picture search, signal noise and hum, the horizontal hold control, and the vertical oscillator, so the rows never roll.

**Credit.** The model is a C port of parts of NTSCRT, by Finn McKenty, under the MIT licence (Copyright (c) 2026 Finn McKenty). His notice is at the top of the header, and it stays there. A program that uses this module credits NTSCRT and its author, beside SH4DER-PVR.

## How to add it

The module needs about 4.2 KB of stack space while `sh4der_timebase_field` runs. It keeps its settings in 40 bytes and its state in 4 bytes. The picture itself goes through a frame texture, which is set up in step 3 below.

### At load

1. Call `sh4der_timebase_init(&deck, rows, width_px);`. `rows` is the number of rows in the picture, from 1 up to `SH4DER_TIMEBASE_ROWS_MAX` (480). `width_px` is the picture's width in pixels, from 1 to 4096. Then set the fields (see the table below). `sh4der_timebase_valid(&deck)` returns whether every field is in range.
2. Call `sh4der_timebase_reset(&st);`. This sets the television's loop to rest.
3. In `sh4der_ca_setup(&gpu, 0, 1)`, the middle number, `half`, is 0 for full size, which makes one frame texture of 640 x 480. The last number is how many frame textures to make, here 1. Set `half` to 1 for 320 x 240. A return of 0 means there is no video memory for the texture: draw the picture without the tape look.

### Each displayed field

4. Draw the world into the texture. Call `sh4der_ca_begin(&gpu, 0)` in place of `pvr_scene_begin`. Draw the world in the opaque list, close the list, and end the scene with `sh4der_pvrx_scene_finish()`. Use that call and not `pvr_scene_finish()`, because the wait hook is on. The wait hook is the switch that the code sketch turns on at load (`sh4der_pvrx_wait_hook(1)`, see [PVR extras [pvrx]](pvrx.md)). With it on, a wait for the PVR to finish drawing wakes as soon as the drawing is done, and only the scenes ended through this call are counted for that wait. Then call `sh4der_pvrx_wait_idle()`, because the screen must not read the texture until it has finished rendering.
5. Call `n = sh4der_timebase_field(&deck, &st, field, shift);`. It fills `shift[0]` to `shift[n - 1]`, one value for each row, and returns how many rows it wrote. It returns 0 and writes nothing when the settings are invalid, when a pointer is missing, or when the loop's state holds a value that is not a number.
6. Choose the mesh rows: one for every sixth picture row. Each mesh row has a height on the screen and the shift for its picture row. Heights rise down the screen and never fall. If the picture has fewer rows than the screen has lines, scale the heights to the screen. Two mesh rows at the same height make a break, which is what a head switch looks like. Add the bottom row too, so the bottom edge has its own shift.
7. In a new scene, draw the bands. Call `sh4der_ca_channel_rows(&gpu, 0, SH4DER_CA_GREEN, 0.0f, 640.0f, 480.0f, z, row_y, row_shift, m, 8.0f);` in the opaque list. Then draw `SH4DER_CA_RED` and `SH4DER_CA_BLUE` with the same arguments in the translucent list. The fourth argument is the strength of the colour split, and 0 gives no split. Draw the HUD after the three calls.

The overscan, the last argument (8 pixels to start with), is how many pixels of the picture hang over the screen's left and right edges. It must be at least as large as the largest shift. Otherwise the bend shows what is behind the picture at its edge.

### Code sketch

```c
#include <kos.h>
#include "sh4der_timebase.h"
#include "sh4der_ca.h"

#define PIC_ROWS  360u                 /* the picture's rows (the header's example) */
#define MESH_STEP 6u                   /* one mesh row for every six picture rows */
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
    sh4der_pvrx_wait_idle();                   /* and has finished rendering before the screen reads it */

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
| `amount` | 1.0 | 0 to 1 | Scales the deck's three faults together: head switching, drum flutter and tension skew. 0 means no error at all. |
| `head_switch_us` | 0.6 | 0 to 8.0 | The size of the step at the head switch. |
| `flutter` | 0.135 | 0 to 5.0 | How much the drum weaves. 1 is a worn deck at its realistic worst. |
| `tension` | 0.375 | -1 to 1 | Positive is tighter, which makes the top rows hook. |
| `afc_speed` | 0.0 | 0 to 1 | How fast the television's lock follows. `init` sets it to 0.5. |
| `line_noise` | 1 (from `init`) | 0 or 1 | Adds the flutter's roughness from line to line (1), or leaves it out (0). |
| `seed_lo`, `seed_hi` | the model's seed (from `init`) | any | The low and high parts of the seed, which picks the wobble. Change it for a different tape. |
| `rows` | as given to `init` | 1 to 480 | The number of rows the module works out (`SH4DER_TIMEBASE_ROWS_MAX`). |

Memory: the settings take 40 bytes and the state takes 4 bytes. A call needs about 4.2 KB of stack. The frame texture takes 640 KB at 640 x 480, or 160 KB at 320 x 240. The module itself uses no video memory.

## Pitfalls

- **Stack.** Call `sh4der_timebase_field` from the main thread, or from a thread with about 4.2 KB of stack to spare. It keeps two arrays of one float per line on the stack. Do not call it from a small worker stack or from an interrupt.
- **Overscan.** An overscan smaller than the largest shift shows what lies behind the picture at its edge.
- **Field order.** Pass the fields in order. A jump in the field number still gives a valid picture, but the television's loop has to settle again. `sh4der_timebase_reset` sets it back to rest.
- **Text.** Draw the HUD and text after the bent picture, straight onto the screen. Anything drawn through the bands is bent too.
- **Bad settings.** Check `sh4der_timebase_valid` at load. `sh4der_timebase_field` writes nothing when the settings are not valid.
- **The credit.** Keep the NTSCRT notice in the header. Credit NTSCRT and Finn McKenty in your program's credits.

## Related

- [Colour fringe [ca]](ca.md): the frame texture, and the band call `sh4der_ca_channel_rows`.
- [Old film wear [film]](film.md): the wear of old film, laid over the same picture.
- [Camera and screen guide](../start-here/genre-camera-and-screen.md).
- [Frame budgets](../limits/budgets.md).
