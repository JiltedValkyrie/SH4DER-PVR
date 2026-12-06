---
title: "Suite 13: the car, street and spike test disc"
tags: [method, suite, disc]
updated: 2026-12-06
sources: [demo/psm/suite/suite_13.json, demo/pl4nar/src/main.c, demo/psm/hero/hero_strip.h, demo/psm/psm_ao.h, demo/psm/suite/suite_menu.c]
---
# Suite 13: the car, street and spike test disc

**What you will learn:** what the suite 13 disc holds and how to run it.
**For:** the owner, running a test disc.

Suite 13 is a test disc whose list is `demo/psm/suite/suite_13.json`. [Suite 14](suite-14.md) has the same programs and a new menu; use it instead. This page is a candidate to archive.

## What is on it

- **Car in a city by day**, **Car on hills**, **Car on a wet night road**: autoruns that show the reflection, the car's shadow, corner shading and, in the day runs, a fly-by with the heat haze drawn while the camera stands still. The wet road has rain, a soft reflection pool, grit and light pools, and no heat haze.
- **Drive a car in a city**, **on hills**, **a wet night road**: you drive. Y turns rain on and off on the wet road; X steps the heat haze, which is drawn only while the camera is still; B + X starts the fly-by on the map and the hills.
- **Space soldier on a street**: a running figure, his shadow, hangars, a long street and three hens with blob shadows.
- **Walled town square**: kit-piece walls with baked corner shading, sun shadows and hens. You walk it; it has no result pages.
- Spikes: room shading four ways, a lamp with a lit shade, a glow that meets a wall, hens that see the room, and a video-memory copy.
- The menu itself, with plain titles.

## How to use it

- One video of the whole run is enough. Each result page has a CRC line at its foot that checks a typed-in copy.
- Do not press keys during an autorun: a key press marks the stage touched, and a touched stage is not compared.
- A page that says the run did not finish is still worth filming.
- To go back to the menu from result pages, hold A + B + X + Y.
- RUN ALL leaves out the walled town square; start it from the list. B + Y hides the HUD in the car programs (START brings it back); Y + A hides it in the square.
- If the serial cable is on, keep the log: the menu writes its redraw times there.

How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [Suite 12](suite-12.md), [Suite 14](suite-14.md)
- [Heat haze reference](../research/heat-haze-reference.md), [Demo guide](../start-here/demo-guide.md)
