---
title: "The fault catcher"
tags: [method, debug]
updated: 2026-12-06
sources: [include/sh4der_fault.h, test/fault_test.c, demo/psm/fault/psm_fault_f1.c, demo/psm/fault/build.py]
---
# The fault catcher

**What you will learn:** what the fault catcher shows when a console crashes or hangs, how to read its screen, and what it cannot catch.
**For:** anyone running a test image on a real console, where there is often no serial cable and no debugger.

The fault catcher is a single header, `include/sh4der_fault.h`. It is built to draw a report on the screen when your program crashes or stops responding: what happened, the registers, the chain of calls on the stack, and the notes the program left during its last frame. You photograph the screen and read it later. How far the fault catcher has been shown to work is on the [maturity page](../status/maturity.md).

## How to use it

1. In exactly one source file, add `#define SH4DER_FAULT_IMPL` before including the header.
2. Call `sh4der_fault_init(&crumbs)` after `pvr_init`, and again after any later `pvr_init`.
3. Call `sh4der_fault_beat(&crumbs)` once per frame. This is the heartbeat. The watchdog reports a hang when `SH4DER_FAULT_HANG_VBLANKS` (120) vblanks pass without a beat. A vblank is the short pause between one picture on the screen and the next. On a 60 Hz screen, 120 of them is about two seconds.
4. Fill in the breadcrumbs while the frame runs. These are small notes about where the program is: stage name, scene, route, menu state, camera, and vertices sent.

The part written in plain C builds on your own computer and is tested in `test/fault_test.c`. The part for the console sits under `_arch_dreamcast`.

## What it catches

The first line of the screen says which kind of failure it was:

| First line | What it shows |
|---|---|
| `*** EXCEPTION ***` | The exception's name and code, PC (the address of the code that was running), PR (the return address), SR (the status register: the processor's flags and mode bits), SP (the stack pointer), all registers, the fault address, and return addresses from the stack. |
| `*** EXCEPTION in an interrupt handler ***` | A double fault: a second exception while handling the first. |
| `*** HANG ***` | No heartbeat for 120 vblanks. It shows the PC, the state of the main thread and what it is waiting for, the ASIC's interrupt status (the ASIC is the console's system chip, which collects the interrupts), whether the tile accelerator (TA) is busy, and how much of the vertex buffer is used and its maximum. |
| `*** ASSERT ***` and `*** EXIT ***` | An assert that failed, or the program exiting. |

## Reading the screen

- The top lines give the kind of failure, the event name, the code and the address.
- CALLS lists return addresses found on the stack. Old ones left behind on the stack can look valid, so read the list as "these calls, perhaps not all still open".
- For a HANG, PC is the code that was running, and STAGE is where in the frame the program was.
- The bottom line says PHOTOGRAPH NOW. If the program has set a way back to the menu, it counts down to it. If the screen stays, power off. Take a photo of the screen and keep it with your notes for that test.

The report is drawn without the PVR (the graphics chip), printf, locks or memory allocation, so it can still work when those are broken. It uses the minifont (a small built-in font from KallistiOS, the open-source system software the program runs on) written straight into video memory, with interrupts off, and it redraws on a timer. It assumes a 640 by 480 RGB565 screen.

## What it cannot catch

- An exception raised while SH-4 exceptions are blocked. The CPU resets to the boot screen and nothing is shown.
- `arch_panic` and `abort`. KallistiOS resets the PVR, and the message goes to the serial port only.
- A hang with interrupts masked.
- A wild write that destroys the handler table, the catcher or the code.
- Floating-point faults. The FPU's traps are off, so NaN and divide by zero raise nothing. An integer divide by zero on the SH-4 does not raise anything either.
- A wrong picture that still draws.

## Testing the catcher

Build with `-DSH4DER_FAULT_TEST` to get `sh4der_fault_test()`. It faults or hangs on purpose, in five ways: address error, illegal instruction, spin, block and assert. The test program below has a button for each of the first four. It has no button for assert. The test program is `demo/psm/fault/psm_fault_f1.c`, built with `python demo/psm/fault/build.py`.

| Button | What it triggers |
|---|---|
| A | An address error |
| B | An illegal instruction |
| X | A spinning hang |
| Y | A blocked hang |

Never leave `SH4DER_FAULT_TEST` in a build for players.

How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [Benchmarking](benchmarking.md), [Send checks](../effects/guard.md)
