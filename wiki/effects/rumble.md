---
title: "Rumble [rumble]: buzz the rumble pack"
tags: [routine, rumble, controller, game]
updated: 2026-12-08
sources: [include/sh4der_rumble.h, src/sh4der_rumble.c, wiki/reference.md "The rumble helper"]
---
# Rumble [rumble]: buzz the rumble pack

**What you will learn:** how to make the controller's rumble pack buzz for a hit, a crash or an explosion, and how to make sure it stops.
**For:** a programmer adding rumble to a game.

> **In plain words.** The rumble pack is the small add-on that plugs into the controller's second slot and shakes. Your game says how strong a buzz is and how many frames it lasts. The helper finds the pack, starts it, keeps it going for that long and stops it. With no pack plugged in, nothing happens and nothing breaks.

## What it does

The helper sends the buzz to the first rumble pack KallistiOS finds, starting from port A. KallistiOS's rumble pack driver is called purupuru, the pack's name at Sega. A pack plugged in or pulled out during play is picked up on the next frame. While a buzz runs, a new one at least as strong takes over, and lasts for whichever of the two has longer to go. A weaker one is dropped, so a small knock never cuts a big hit short.

The pack is only told something when the strength changes: once to start, once to stop. If the controller bus is busy, the helper tries again on the next frame.

## How to add it

1. Build `src/sh4der_rumble.c` with your game, and include `sh4der_rumble.h`.
2. Once, after KallistiOS starts: `sh4der_rumble_init();`
3. On an event, ask for a buzz: `sh4der_rumble_buzz(strength, frames);` The strength runs from 0 to 1, and frames is how long the buzz lasts.
4. Once per frame, wherever your game reads the pads: `sh4der_rumble_update();`
5. Before going back to a menu, before exiting, and on any screen where you stop calling the update (a pause screen, a load): `sh4der_rumble_stop();`

```c
#include "sh4der_rumble.h"

sh4der_rumble_init();                      /* at start */

if (player_hit) sh4der_rumble_buzz(1.0f, 12);   /* in the game's step */
if (wall_bump)  sh4der_rumble_buzz(0.4f, 6);

sh4der_rumble_update();                    /* once per frame */

sh4der_rumble_stop();                      /* before suite_exit, a pause, or the end */
```

## Try this first

| Event | Call |
|---|---|
| A hit taken, an explosion | `sh4der_rumble_buzz(1.0f, 12)` |
| A small knock, a landing | `sh4der_rumble_buzz(0.4f, 6)` |
| An engine at full throttle | `sh4der_rumble_buzz(0.3f, 2)` every frame it holds |

## Calls

| Call | What it does |
|---|---|
| `sh4der_rumble_init()` | Forgets any buzz and looks for a pack. Call once. |
| `sh4der_rumble_buzz(strength, frames)` | Asks for a buzz. A strength of 0 or less, or 0 frames, does nothing. |
| `sh4der_rumble_update()` | Once per frame: finds the pack, starts, changes or stops the buzz, counts its frames down. |
| `sh4der_rumble_stop()` | Stops now. It waits at most `SH4DER_RUMBLE_STOP_MS` for the controller bus. |
| `sh4der_rumble_present()` | Returns 1 when a pack was plugged in at the last update. Use it to grey out a rumble option. |

## Settings

| Macro | Value | What it sets |
|---|---|---|
| `SH4DER_RUMBLE_LEVELS` | 7 | The pack's strength levels. A strength of 1 is level 7, a small strength is level 1. |
| `SH4DER_RUMBLE_FREQ` | 26 | The motor's vibration frequency setting. Most packs take 4 to 59. |
| `SH4DER_RUMBLE_STOP_MS` | 50 | The longest `sh4der_rumble_stop` waits for the controller bus, in milliseconds. |

## Pitfalls

- **A buzz keeps going until the pack is told to stop.** Call `sh4der_rumble_stop` before every way out of the game's loop. A game that returns to a menu with a buzz running leaves the controller shaking.
- **A buzz counts frames, not seconds.** At 60 frames a second, 12 frames is a fifth of a second. A game running at 30 frames a second feels twice the length.
- **Call it from the game's main thread only.** The helper keeps one copy of its state for the whole program.
- **Packs differ.** Some third-party packs feel weaker, or ignore the lowest levels. Check a buzz on a real pack.
- **The menu's rumble icon is not set by the program.** A GDemu menu (openMenu) shows the rumble pack from its own database, `META.DAT`, not from the disc. Set bit 0 of the disc's record's accessory flags there (`ACCESORIES_JUMP_PACK` in openMenu's `backend/db_item.h`).

## See also

- [High scores](hiscore.md): the other controller-port helper, the memory card.
- [Features and maturity](../features.md)
