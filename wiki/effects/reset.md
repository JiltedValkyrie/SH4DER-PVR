---
title: "Reset buttons [reset]: leave a program from the controller"
tags: [routine, reset, controller, safety]
updated: 2026-12-14
sources: [include/sh4der_reset.h, include/sh4der_fault.h]
---
# Reset buttons [reset]: leave a program from the controller

**What you will learn:** how to let a person end a Dreamcast program by holding five buttons, and what the program does on the way out.
**For:** a programmer whose program runs on a development console and should hand the console back without a power cycle.

> **In plain words.** Hold A, B, X, Y and Start together on any controller. The program ends at once and the console goes back to the loader that started it. On a development console that is dcload-ip, ready for the next program.

## What it does

KallistiOS's controller driver watches the pads. When all five buttons are down on any controller, it runs the reset on a thread of its own, so the program's frame loop needs no change. These five buttons are the ones KallistiOS names `CONT_RESET_BUTTONS`.

The reset then:

1. Turns off the [fault catcher](fault.md) when the program links it. The fault catcher treats any exit as a fault and stops on its `*** EXIT ***` screen; turned off, it lets the exit through quietly.
2. Calls KallistiOS's `arch_exit`. That runs the program's `atexit` handlers, shuts KallistiOS down (the graphics chip, sound and the controller bus included), and returns to the loader.

## How to add it

1. Include the header after `<kos.h>`:

   ```c
   #include <kos.h>
   #include "sh4der_reset.h"
   ```

2. Call the install once, at the top of `main`. When the program calls `suite_init` (the test disc's start-up), call it just after that:

   ```c
   int main(int argc, char **argv) {
       (void)argc;
       (void)argv;
       suite_init();
       sh4der_reset_install();
       /* the program's own set-up and frame loop */
   }
   ```

`sh4der_reset_install` returns 0, or -1 when KallistiOS could not add the callback (it is out of memory). On a host build it does nothing and returns 0, so a program that builds for both needs no `#ifdef`.

## Try this first

| Step | What to do |
|---|---|
| Install | `sh4der_reset_install();` once, at the top of `main` |
| Leave the program | Hold A, B, X, Y and Start together |

## Calls

| Call | What it does |
|---|---|
| `sh4der_reset_install()` | Adds the reset to KallistiOS's controller driver. Call once. |
| `sh4der_fault_disarm()` | Turns the fault catcher off before a planned exit. The reset calls it for you; call it yourself only for an exit of your own that should not show the exit screen. |

## Pitfalls

- **The program's own clean-up is skipped.** The reset does not return to your frame loop, so code after the loop never runs. Put anything that must happen on the way out (stopping a rumble pack, saving to the memory card) in an `atexit` handler.
- **It can end the program in the middle of a frame.** The exit runs on the controller thread, so a render or a PVR DMA copy may still be running when KallistiOS shuts the graphics chip down.
- **Do not use the five buttons together for anything else.** The reset runs as soon as all five are down.
- **It cannot end a program that has frozen with interrupts off.** The controller driver needs interrupts to read the pads.
- **Started from a disc, it does not go back to the test disc's menu.** It returns to whatever loaded the program. The [test disc menu](suite.md) has its own way back.
- **Call it after KallistiOS has started,** which is any point in `main`. KallistiOS starts its controller driver before `main` runs.

## See also

- [Crash and hang screen [fault]](fault.md): the fault catcher the reset turns off.
- [Genre guide: tools and safety](../start-here/genre-tools-and-safety.md)
- [Features and maturity](../features.md)
