---
title: "Crash and hang screen [fault]: the fault catcher"
tags: [effect, debug, fault]
updated: 2026-12-06
sources: [include/sh4der_fault.h, test/fault_test.c, wiki/methods/fault-catcher.md, wiki/reference.md "The fault catcher"]
---
# Crash and hang screen [fault]: the fault catcher

**What you will learn:** how to make a Dreamcast program show a readable report when it crashes, freezes, fails an assert or quits, instead of a blank screen.
**For:** a programmer whose test disc dies with nothing on screen.

## What it is

When the program fails, the fault catcher writes a text report straight into the frame buffer (the memory the screen shows) and stops. The report says what kind of failure it was, what was in the processor's registers, which functions the program was called from, and the notes (breadcrumbs) your program left during the last frame.

**What it looks like:** a black screen with lines of text on it (the catcher clears the picture first). The first line says which kind of failure it was:

| First line | When you see it |
|---|---|
| `*** EXCEPTION ***` | The processor stopped on a bad instruction or a bad memory access: an address error, an illegal instruction, or a TLB fault (an address the memory mapping does not cover) |
| `*** EXCEPTION in an interrupt handler ***` | The same, but inside an interrupt handler; the rest of the report is the same as for an exception |
| `*** HANG ***` | No frame finished for `SH4DER_FAULT_HANG_VBLANKS` vertical blanks (the short gap between two screen refreshes, about 60 a second on NTSC TVs and 50 on PAL) |
| `*** ASSERT ***` | An `assert` failed |
| `*** EXIT ***` | The program returned from `main` or called `exit` |

Below the title, for an exception or a hang, come the error code and the registers: PC (the instruction that was running), PR (the return address of the current function), SR (the status register), SP (the stack pointer) and the rest. Then come the address at fault, where there is one, and the return addresses found on the stack, under CALLS. A hang is found by the watchdog: a small check that runs once every screen refresh and reports a hang when your program's heartbeat (the frame counter in the breadcrumbs) stops moving. A hang report also shows the instruction that was running when the watchdog noticed, where the main thread was and what it was waiting for, and the ASIC (the system chip) and PVR (the graphics chip) status lines. An assert or an exit shows its own text lines instead. Every kind ends with your breadcrumbs (frame, stage, pad, menu, camera, vertices), if your program gave them.

It hooks in through KallistiOS's own hooks (the handler for exceptions nothing else handles, the vertical blank handler, and the assert and exit hooks) and replaces none of them. It draws without the graphics chip and without printf, and allocates no memory once the report is taken.

## Try this first

1. In exactly one source file, define `SH4DER_FAULT_IMPL` before including `sh4der_fault.h`. Include it plainly everywhere else.
2. Call `sh4der_fault_init(&crumbs)` after `pvr_init`.
3. Call `sh4der_fault_beat(&crumbs)` once every frame. This heartbeat tells the catcher the program is still alive.
4. Leave `SH4DER_FAULT_HANG_VBLANKS` at its default of 120.

The code is all in one header, [include/sh4der_fault.h](../../include/sh4der_fault.h), with no `.c` file to build.

## How to add it

1. Keep one `sh4der_fault_crumbs_t` for the whole program, as a global or a static.
2. After `pvr_init`, call `sh4der_fault_init(&crumbs)`. It returns 0, or -1 if a hook was refused. Call it again after any later `pvr_init`. If you pass NULL, the report has no breadcrumbs and there is no hang watchdog, because the watchdog needs the heartbeat.
3. Once every frame, call `sh4der_fault_beat(&crumbs)`. Then, as the frame goes on, call whichever of these you want:
   - `sh4der_fault_stage(&crumbs, "world")`: where in the frame you are (11 characters are kept).
   - `sh4der_fault_frame(&crumbs, frame, pad, scene, route)`: the frame counter, the pad's buttons, and two small numbers of your own.
   - `sh4der_fault_menu(&crumbs, open, row, value)`: whether a menu is open, and its row and value.
   - `sh4der_fault_camera(&crumbs, x, y, z, yaw_deg, pitch_deg)`: the camera's place and angles.
   - `sh4der_fault_counts(&crumbs, ground, models, other, tris)`: how many vertices and triangles were sent.
4. To see the report screens on purpose, build a test image with `SH4DER_FAULT_TEST` defined and call `sh4der_fault_test(SH4DER_FAULT_TEST_ADDRESS)` (or `_ILLEGAL`, `_SPIN`, `_BLOCK`, `_ASSERT`). Or call `sh4der_fault_test_combo(buttons, ltrig, rtrig)` every frame: then hold both triggers and Start, and press X for an address error, Y for an illegal instruction, B for a hang in a busy loop, or A for a hang where the thread is blocked waiting.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_FAULT_HANG_VBLANKS` | 120 | How many vertical blanks with no heartbeat before the HANG report |
| `SH4DER_FAULT_COLS` | 64 | Characters per line (fixed by the screen) |
| `SH4DER_FAULT_ROWS` | 26 | Lines on the screen (fixed by the screen) |
| `SH4DER_FAULT_TRACE_MAX` | 12 | How many return addresses it keeps from the stack |
| `SH4DER_FAULT_STAGE_LEN` | 12 | Size of the stage name buffer; 11 characters are kept |

## Pitfalls

- Never define `SH4DER_FAULT_TEST` in a build for players: it adds ways to crash on purpose.
- The report assumes a 640 x 480 RGB565 screen. In any other video mode it is drawn in the wrong place.
- A hang is caught only while interrupts are running. A loop with interrupts switched off, or a freeze inside an interrupt handler, stops the picture with no report.
- It cannot catch an exception while exceptions are blocked (the processor resets instead). It also cannot catch KallistiOS's own panic and abort, which have no hook.
- CALLS lists return addresses found on the stack, and stale ones from earlier calls can be there too. Read the list as "these functions were called, but perhaps not all are still running".
- If a second fault happens while the catcher is drawing, the program stops on the spot.
- A planned exit shows the `*** EXIT ***` screen and stops there, unless `sh4der_fault_disarm()` is called first. The [reset buttons](reset.md) call it for you.

## See also

- [The fault catcher method](../methods/fault-catcher.md), [Submission Guards](guard.md), [Host test first](../methods/host-test-first.md)
