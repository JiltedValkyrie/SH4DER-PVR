---
title: "Timed run [waitrun]: how a live demo ends on a results page"
tags: [effect, waitrun, suite, test, pages]
updated: 2026-12-06
sources: [include/sh4der_waitrun.h, include/sh4der_suite.h, include/sh4der_pvrx.h, README.md "The waitrun ending", demo/ocean.c, demo/cloudvolume.c]
---
# Timed run [waitrun]: how a live demo ends on a results page

**What you will learn:** how to make a demo that otherwise runs for ever run for a fixed time, then show a page of frame-time figures and two graphs, and how to start it from the suite's menu.
**For:** a programmer whose live demo is started from the suite disc's menu and needs a result a person can read and photograph.

> **In plain words.** A live demo has no result. You run it, you look at it, and afterwards there is nothing to read. This adds a timer. The demo runs for a set time while the program notes how long each frame took. Then the screen shows a page of numbers (frames, average, best, worst) and two graphs. Press A and B to turn the pages. Hold A for two seconds on the last page, or press A, B, X and Y together, to go back to the menu.

## Try this first

1. `SH4DER_WAITRUN_SECONDS` is 20: the length of the run, in seconds.
2. `SH4DER_WAITRUN_SKIP` is 20: the first 20 frames are left out of the figures, so the start of the run does not count.
3. Start the run only from the suite menu: guard both calls with `suite_present()`.
4. Call `sh4der_waitrun_frame` in the same place every frame, at the top of the frame loop.

Header: [include/sh4der_waitrun.h](../../include/sh4der_waitrun.h). It brings in the suite, the pvrx layer and the page kit. Guide: [Genre guide: tools and safety](../start-here/genre-tools-and-safety.md) lists it with the other helpers.

## What it does

`sh4der_waitrun_frame` notes each frame's time, from the start of one frame to the start of the next, in microseconds. It returns 1 when the run's time is up, or when the table of 1,500 frames is full.

`sh4der_waitrun_show` then:

1. waits for the PVR to finish its last render, then shuts the PVR down;
2. shows a text page: the number of frames, the mean, best and worst frame times, and the count of frames over the slow limit. The skipped frames are not counted;
3. shows two graphs over 64 slices of the run: the mean frame time and the worst frame time in each slice.

It does not return to your program. It ends in the suite's page loop. A and B turn the pages. Holding A for two seconds on the last page, or pressing A, B, X and Y together, goes back to the menu.

The run uses the woken wait from [PVR extras [pvrx]](pvrx.md): every wait sleeps and is woken as soon as the render is done. The pages are drawn with the [result page kit [page]](page.md).

## When to use it

- **Use it** for a live demo that runs for ever and should give a result a person can read: a scene, a walk through a town, a camera move.
- **Use it only from the suite menu.** A program started from its own disc keeps its live behaviour. Guard the calls with `suite_present()`, and they do nothing there.
- **Do not use it** in a program that draws its own result pages. The waitrun pages shut the PVR down and take over the screen.

## How to add it

What you need first: the suite's start and return (`sh4der_suite.h`), the pvrx layer (`sh4der_pvrx.h`), and KallistiOS's clock (`timer_us_gettime64`, from `<kos.h>`).

### At load

1. Include in this order: `<kos.h>`, then `"sh4der_suite.h"`, then `"sh4der_pvrx.h"`, then `"sh4der_waitrun.h"`. The last one brings in the page kit on the Dreamcast.
2. Call `suite_init()` first in `main`, after `<kos.h>`.
3. Set up the program as usual. Then `if (suite_present()) sh4der_waitrun_init(&wr, SH4DER_WAITRUN_SECONDS);`.

### Each frame

1. At the top of the frame loop: `if (suite_present() && sh4der_waitrun_frame(&wr, timer_us_gettime64())) sh4der_waitrun_show(&wr, "NAME");`. Once the pages are shown the call does not return.
2. End every scene with `sh4der_pvrx_scene_finish()`, not `pvr_scene_finish()`. The first timed frame turns the pvrx wait on. A scene ended any other way is not counted, and the wait can return too early.

### Code sketch

```c
#include <kos.h>
#include "sh4der_suite.h"
#include "sh4der_pvrx.h"
#include "sh4der_waitrun.h"

static sh4der_waitrun_t wr;

int main(void) {
    suite_init();                          /* first, after <kos.h> */
    /* pvr_init and the program's own set-up go here */
    sh4der_pvrx_wait_hook(1);              /* after every pvr_init; the first timed frame switches it to the woken wait */
    if (suite_present()) sh4der_waitrun_init(&wr, SH4DER_WAITRUN_SECONDS);

    for (;;) {
        if (suite_present() && sh4der_waitrun_frame(&wr, timer_us_gettime64()))
            sh4der_waitrun_show(&wr, "OCEAN");   /* never returns: the page loop takes over */

        /* the program's own scene: pvr_scene_begin, its lists, then the pvrx end below */
        sh4der_pvrx_scene_finish();
    }
}
```

## Settings that matter

| Macro | Default | What it does |
| --- | --- | --- |
| `SH4DER_WAITRUN_SECONDS` | 20 | The length of the run in seconds. Passed to `sh4der_waitrun_init`. |
| `SH4DER_WAITRUN_SKIP` | 20 | Frames at the start that are left out of the figures. |
| `SH4DER_WAITRUN_MAX` | 1500 | Frames the table holds. Fixed in the header. Each frame takes 4 bytes, so the table is about 6 KB of RAM. The run ends early when the table is full. |
| `SH4DER_WAITRUN_SLICES` | 64 | Points on each graph. Fixed in the header. |
| `SH4DER_WAITRUN_MODES` | 1 | One run, in the woken wait. Fixed in the header. Leave it at 1. |
| `PG_PREFIX` | "wr" | The text that starts each debug line the page kit writes to the serial line. It does not rename the kit's functions. Define it before the include to change that text. |

## Pitfalls

- **Start from the menu only.** Guard `sh4der_waitrun_init` and `sh4der_waitrun_frame` with `suite_present()`.
- **Do not draw your own result pages in the same program.** The waitrun pages shut the PVR down.
- **Call it in one place, every frame.** Each call times the frame from the call before. A call moved into a branch measures only that branch.
- **Scene ends.** From the first timed frame on, every scene must end through `sh4der_pvrx_scene_finish()`.
- **The run ends early when the table fills.** A run stops when its time is up or when the table holds 1,500 frames, whichever comes first.
- **The first frames are left out.** The figures start after `SH4DER_WAITRUN_SKIP` frames. A run too short to have any counted frames shows empty figures.
- **One mode.** The run measures the program as it plays, in the woken wait only. A comparison of two waits needs a separate test, where both modes draw the same frames.
- **Pick the setting a player sees.** The ocean demo, for example, starts the run on a lighter preset when it is started from the menu. The figures describe whatever setting is running.
- **`sh4der_waitrun_show` does not return.** Put any clean-up before the call, not after it.
- **Include order.** `<kos.h>` must come first. The page kit uses KallistiOS's font and video calls.

## Related

- [Test disc menu [suite]](suite.md): the menu, its start and its page loop.
- [Result pages [page]](page.md): the text and graph pages this uses.
- [PVR extras [pvrx]](pvrx.md): the woken render wait and the scene ends.
- [Genre guide: tools and safety](../start-here/genre-tools-and-safety.md), [What do you want to make?](../start-here/what-do-you-want.md).
