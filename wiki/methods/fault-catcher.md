---
title: "The fault catcher"
tags: [method, debug]
updated: 2026-12-06
sources: [include/sh4der_fault.h, test/fault_test.c, demo/psm/fault/psm_fault_f1.c, demo/psm/fault/build.py]
---
# The fault catcher

**What you will learn:** what the fault catcher shows when a console crashes or hangs, how to read its screen, and what it cannot catch.
**For:** anyone running a test image on a real console, where there is often no serial cable and no debugger.

The fault catcher is a header, `include/sh4der_fault.h`. It is built so that when the program crashes or stops answering, it draws a report on the screen: what happened, the registers, the calls on the stack and the last frame's notes. You photograph it and read it later.

## How to use it

1. In one source file, `#define SH4DER_FAULT_IMPL` before including the header. Only one file does this.
2. Call `sh4der_fault_init(&crumbs)` after `pvr_init`, and again after any later `pvr_init`.
3. Call `sh4der_fault_beat(&crumbs)` once a frame. The watchdog is built to report a hang after `SH4DER_FAULT_HANG_VBLANKS` (120) vblanks without a beat.
4. Fill the breadcrumbs as the frame goes: stage name, scene, route, menu state, camera, vertices sent.

The plain-C part builds on a host and is tested in `test/fault_test.c`; the console part is under `_arch_dreamcast`.

## What it catches

The first line of the screen says which kind:

- `*** EXCEPTION ***`: the exception's name and code, PC, PR, SR, SP, all registers, the fault address, and return addresses from the stack.
- `*** EXCEPTION in an interrupt handler ***`: a double fault.
- `*** HANG ***`: no heartbeat for 120 vblanks. It shows the PC, the main thread's state and what it waits for, the ASIC status, whether the TA is busy, and the vertex buffer used and its maximum.
- `*** ASSERT ***` and `*** EXIT ***`.

## Reading the screen

- The top lines give the kind, the event name, the code and the address.
- CALLS are return addresses found on the stack. Old ones left on the stack can look valid, so read them as "these calls, perhaps not all still open".
- For a HANG, PC is the code that was running, and STAGE is where in the frame it was.
- The bottom line says to photograph the screen and power off to restart. Photograph it and file the photo with the run.

It draws without the PVR, printf, locks or allocation: the KallistiOS minifont straight into video memory, interrupts off, redrawn on a timer. It assumes 640 by 480 RGB565.

## What it cannot catch

- An exception while SH-4 exceptions are blocked (the CPU resets to the boot screen and nothing is shown).
- `arch_panic` and `abort` (KallistiOS resets the PVR; the message goes to serial only).
- A hang with interrupts masked.
- A wild write that destroys the handler table, the catcher or the code.
- Floating-point faults: the FPU's traps are off, so NaN and divide by zero raise nothing, and nor does an integer divide by zero on the SH-4.
- A wrong picture that still draws.

## Testing the catcher

Build with `-DSH4DER_FAULT_TEST` to get `sh4der_fault_test()`, which faults or hangs on purpose (address error, illegal instruction, spin, block, assert). The test program is `demo/psm/fault/psm_fault_f1.c`, built with `python demo/psm/fault/build.py`: A gives an address error, B an illegal instruction, X a spinning hang and Y a blocked hang. Never leave `SH4DER_FAULT_TEST` in a build for players.

How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [Benchmarking](benchmarking.md), [Send checks](../effects/guard.md)
