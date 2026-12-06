---
title: "Crash and hang screen [fault]: the fault catcher"
tags: [effect, debug, fault]
updated: 2026-12-06
sources: [include/sh4der_fault.h, test/fault_test.c, wiki/methods/fault-catcher.md, README.md "The fault catcher"]
---
# Crash and hang screen [fault]: the fault catcher

**What you will learn:** how to make a console program show a readable report when it crashes, freezes, fails an assert or quits, instead of a blank screen.
**For:** a programmer whose test image dies with nothing on screen.

## What it is

When the program fails, the catcher draws a report straight into the frame buffer and stops. The report names the kind of failure, the processor's registers, the places the program was called from (return addresses found on the stack), and the notes (breadcrumbs) your program left during the last frame.

**What it looks like:** a screen of text drawn over the frame. The first line says which kind:

| Kind | When |
|---|---|
| `*** EXCEPTION ***` | An address error, an illegal instruction, a TLB fault |
| `*** EXCEPTION in an interrupt handler ***` | An exception inside an interrupt handler; the rest of the report is the same as an exception's |
| `*** HANG ***` | No frame finished for `SH4DER_FAULT_HANG_VBLANKS` vertical blanks |
| `*** ASSERT ***` | An `assert` failed |
| `*** EXIT ***` | The program returned from `main` or called `exit` |

Under the title: for an exception or a hang, the code, PC, PR, SR, SP and the registers, the address at fault where there is one, and the return addresses (CALLS). A hang adds the PC that was running when the watchdog looked, the main thread's PC and what it waits for, and the ASIC and PVR status lines. An assert or an exit shows its own text lines instead. Every kind ends with the breadcrumbs (frame, stage, pad, menu, camera, vertices) when the program gave them.

It uses KallistiOS's own hooks (the unhandled-exception handler, the vblank handler, the assert and exit hooks) and replaces none of them. It draws with neither the PVR nor printf, and allocates nothing once the report is taken.

## Try this first

1. Define `SH4DER_FAULT_IMPL` in one source file before including `sh4der_fault.h`; include it plainly everywhere else.
2. Call `sh4der_fault_init(&crumbs)` after `pvr_init`.
3. Call `sh4der_fault_beat(&crumbs)` once a frame.
4. Leave `SH4DER_FAULT_HANG_VBLANKS` at 120 (the default).

Header: [include/sh4der_fault.h](../../include/sh4der_fault.h). Header only.

## How to add it

1. Keep one `sh4der_fault_crumbs_t` for the whole program (a global or a static).
2. After `pvr_init`: `sh4der_fault_init(&crumbs)`. It returns 0, or -1 when a hook was refused. Call it again after any later `pvr_init`. Passing NULL gives a report with no breadcrumbs and no hang watchdog (the watchdog needs the heartbeat).
3. Once a frame: `sh4der_fault_beat(&crumbs)`. Then, as the frame goes, the setters you want:
   - `sh4der_fault_stage(&crumbs, "world")`: where in the frame (11 characters kept).
   - `sh4der_fault_frame(&crumbs, frame, pad, scene, route)`: the frame counter, the pad's buttons, and two small numbers of your own.
   - `sh4der_fault_menu(&crumbs, open, row, value)`: a menu and its row.
   - `sh4der_fault_camera(&crumbs, x, y, z, yaw_deg, pitch_deg)`.
   - `sh4der_fault_counts(&crumbs, ground, models, other, tris)`: vertices and triangles sent.
4. To see the screens on purpose, build a test image with `SH4DER_FAULT_TEST` defined and call `sh4der_fault_test(SH4DER_FAULT_TEST_ADDRESS)` (or `_ILLEGAL`, `_SPIN`, `_BLOCK`, `_ASSERT`), or `sh4der_fault_test_combo(buttons, ltrig, rtrig)` each frame: both triggers and Start held, then X an address error, Y an illegal instruction, B a spinning hang, A a blocked hang.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_FAULT_HANG_VBLANKS` | 120 | Vertical blanks with no heartbeat before the HANG report |
| `SH4DER_FAULT_COLS` | 64 | Characters a line (fixed by the screen) |
| `SH4DER_FAULT_ROWS` | 26 | Lines on the screen (fixed by the screen) |
| `SH4DER_FAULT_TRACE_MAX` | 12 | Return addresses kept from the stack |
| `SH4DER_FAULT_STAGE_LEN` | 12 | Stage name buffer, 11 characters kept |

## Pitfalls

- Never define `SH4DER_FAULT_TEST` in a build for players: it adds ways to crash on purpose.
- The report assumes a 640 x 480 RGB565 screen. Another mode draws it in the wrong place.
- A hang is caught only while interrupts run. A loop with interrupts masked, or a freeze inside an interrupt handler, shows nothing.
- A freeze can stop the picture with no report. The watchdog reports only while interrupts run, so a freeze of the kind named above shows nothing.
- It cannot catch an exception while exceptions are blocked (the CPU resets), nor KallistiOS's own panic and abort (they have no hook).
- CALLS are return addresses found on the stack; old ones can be there too. Read them as "these calls, perhaps not all still open".
- A fault while the catcher is drawing stops the program on the spot.

## See also

- [The fault catcher method](../methods/fault-catcher.md), [Send checks [guard]](guard.md), [Host test first](../methods/host-test-first.md)
