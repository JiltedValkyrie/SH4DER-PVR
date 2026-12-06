---
title: "Demo guide: what each program shows"
tags: [start, demos, names]
updated: 2026-12-06
sources: [demo/psm/suite/suite_14.json, wiki/effects/names.md, wiki/methods/test-disc.md, demo/pl4nar/src/demo.c, demo/pl4nar/src/controls.h, demo/pl4nar/build.py, demo/ocean.c, demo/torchwalk_ab.c, demo/main.c, demo/matchlight/matchlight_scene.h, demo/OCEAN.md, demo/psm/psm_scene.h, demo/psm/psm_send.h, include/sh4der_suite.h, include/sh4der_waitrun.h]
---
# Demo guide: what each program shows

**What you will learn:** which program on the Dreamcast disc shows which effect, what each program is called in its menu, and the code name the files use for it.
**For:** anyone who wants to run a demo, and anyone who meets a code name such as car-tech, hero1 or square on a page and wants the plain name.

A demo program is a program that runs on the Dreamcast and shows effects on the screen. Each program's menu title is its plain name. The code name is what the suite list file and the disc file names call the same program. Each row gives both.

Each effect named in a row links to its page, with the module name in brackets. An effect with no page is named without a link.

How mature each program is, is on the [maturity page](../status/maturity.md).

## The suite disc

A suite is the disc's menu program together with its list of demo programs. The menu titles and descriptions come from the suite list (`demo/psm/suite/suite_14.json`). The code name is the `name` field of that list. [The test disc](../methods/test-disc.md) says what to look at in each program.

| Plain name | What you see | Effects it shows | Code | Code name |
|---|---|---|---|---|
| Room shading, four ways | corner shading: none, baked, ground, texture | [Baked corner shading [aobake]](../effects/aobake.md), [Sky shading [aosky]](../effects/aosky.md) (the "ground" mode of the four, where the darkening lies on the flat ground only) | [demo/psm/ao/ao4_scene.h](../../demo/psm/ao/ao4_scene.h) | ao4 |
| Lamp with a lit shade | light through a thin shade, glow halo | [Light through thin parts [sss]](../effects/sss.md), [Mesh bloom [bloom]](../effects/bloom.md) (the halo) | [demo/psm/ao/lamp_spike.c](../../demo/psm/ao/lamp_spike.c) | ao-lamp |
| Space soldier on a street | running figure, his shadow, hangars, long street | [Sun shadow map [psm]](../effects/psm.md) (his shadow) | [demo/psm/hero/hero_strip.h](../../demo/psm/hero/hero_strip.h) | hero1 |
| Glow that meets a wall | a glow that fades where it meets a wall | no effect page: see [Depth shading ideas](../research/depth-shading-ideas.md) | [demo/psm/ao/d1_spike.c](../../demo/psm/ao/d1_spike.c) | d1 |
| Hens that see the room | two ways to steer hens (the walking animals in the demo's scenes) | no effect page: ray tests, see [Ray uses beyond shadows](../research/ray-uses.md) | [demo/psm/ao/hen_spike.c](../../demo/psm/ao/hen_spike.c) | hens-eyes |
| Copy video memory to RAM | a copy of video memory to RAM by the graphics chip, checked | [PVR extras [pvrx]](../effects/pvrx.md) | [demo/psm/ao/pd_spike.c](../../demo/psm/ao/pd_spike.c) | pvr-dma |
| Car in a city by day | reflection, car shadow, corner shading, heat haze | [Planar reflection [pl4nar]](../effects/pl4nar.md); [Sun shadow map [psm]](../effects/psm.md) (the car's shadow tiles); [Bake tool [ao-bake]](../effects/ao-bake.md) (the road's corner shading); the heat haze is the street demo's own [heat.h](../../demo/pl4nar/src/heat.h), and [Heat haze hexagons [hexheat]](../effects/hexheat.md) is an option | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | car-tech |
| Car on hills | car shadow on sloped ground, reflection | [Sun shadow map [psm]](../effects/psm.md); [Planar reflection [pl4nar]](../effects/pl4nar.md) | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | car-hills |
| Car on a wet night road | rain, wet road, light pools, reflection, grit | [Light pools [pool]](../effects/pool.md); [Planar reflection [pl4nar]](../effects/pl4nar.md); the rain and the grit are the street demo's own (the grit is made by [grit_gen.py](../../demo/pl4nar/tools/grit_gen.py)) | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | car-wet |
| Drive a car in a city | you drive: reflection, shadow, low camera | [Planar reflection [pl4nar]](../effects/pl4nar.md); [Sun shadow map [psm]](../effects/psm.md) | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | drive-map |
| Drive a car on hills | you drive: slopes, lights that stay on the car | [Light pools [pool]](../effects/pool.md) | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | drv-hills |
| Drive a wet night road | you drive: rain, light pools, wet road | [Light pools [pool]](../effects/pool.md); the rain and the wet road are the street demo's own | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | drv-wet |
| Walled town square | corner shading, sun shadows, hens. With the settings panel closed, Y and A together hides the text lines at the top left (the readout), the small picture of the shadow map (the inset) and the heartbeat (a small square in the top right corner that moves every frame) | corner shading from the demo's own [psm_ao.h](../../demo/psm/psm_ao.h); [Sun shadow map [psm]](../effects/psm.md) | [demo/psm/tools/bake_square.py](../../demo/psm/tools/bake_square.py) (the square's build) and [demo/psm/psm_ao.h](../../demo/psm/psm_ao.h) | square |

The menu's behaviour (a list with headings, tabs, scrolling text, a direction that repeats while held, and a button you hold) comes from the library's [menu page](../effects/menu.md). On a test's result pages (the pages of numbers and graphs that a timed test shows when it ends), A turns to the next page, and B turns back to the page before. On the last page, a tap of A goes to the next page, which is the first one, and holding A for 2 seconds goes back to the menu.

## Other demo programs

| Plain name | What you see | Effects it shows | Code | Code name |
|---|---|---|---|---|
| Street car demo | A night street drive: planar reflection on a car body, light pools, halos and shadow tiles | [Planar reflection [pl4nar]](../effects/pl4nar.md); [Light pools [pool]](../effects/pool.md); [Sparks and tracers [spark]](../effects/spark.md) (the halos); [Sun shadow map [psm]](../effects/psm.md) (the shadow tiles) | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c); built by [demo/pl4nar/build.py](../../demo/pl4nar/build.py) | pl4nar |
| Heat haze on a hot road | The street demo with the heat on from the start, by day: a shimmer of hot air over the road ahead, drawn as hexagons. It has no menu. | [Heat haze hexagons [hexheat]](../effects/hexheat.md); [Planar reflection [pl4nar]](../effects/pl4nar.md) | [demo/pl4nar/src/heat_hex.h](../../demo/pl4nar/src/heat_hex.h) and [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | `heat-haze`; built with `-DPL4NAR_HEAT_HEX -DPL4NAR_HEAT_HEX_FREE` on `build.py`'s default, which adds `-DPL4NAR_DRIVE` |
| Match Light | A scripted 120-second film of a snowy night street: a dent grid (ground that keeps the marks of feet and wheels), a mist bank, rising lights, spark pools (a fixed set of short-lived sparks) and motes (drifting specks) | [Dented ground [deform]](../effects/deform.md); [Mist bank [mist]](../effects/mist.md); [Rising lights [rise]](../effects/rise.md); [Sparks and tracers [spark]](../effects/spark.md); [Drifting specks [motes]](../effects/motes.md); [Old film wear [film]](../effects/film.md); [Smooth edges over time [taa]](../effects/taa.md) | [demo/matchlight/matchlight_scene.h](../../demo/matchlight/matchlight_scene.h) | matchlight |
| Sunset sea | The wave surface, crest transmission, sky reflection and soft sun shadow, with live rows (the settings you switch with the buttons while it runs) | [Water waves [water]](../effects/water.md); [Light through thin parts [sss]](../effects/sss.md) (crest transmission) | [demo/ocean.c](../../demo/ocean.c) and [demo/ocean_scene.h](../../demo/ocean_scene.h) (see [demo/OCEAN.md](../../demo/OCEAN.md)) | ocean |
| Torch walk | A first-person walk over a dark floor: a normal map lit by the screen spotlight and by a point light (one that shines in every direction from one spot) that lights up at the gun's muzzle while you hold the R trigger, with a label for the cost | [Normal map [normalmap]](../effects/normalmap.md); [Screen spotlight [torch]](../effects/torch.md) | [demo/torchwalk_ab.c](../../demo/torchwalk_ab.c) | torchwalk-ab |
| Demo disc | Six screen effects as live rows (settings you switch with the buttons: exposure and grade, screen bloom, spotlight, dark rays, TAA, chromatic aberration) plus soft character shadows | [Exposure and grade [look]](../effects/look.md); [Screen bloom [glow]](../effects/glow.md); [Screen spotlight [torch]](../effects/torch.md); [Dark shafts of light [shafts]](../effects/shafts.md); [Smooth edges over time [taa]](../effects/taa.md); [Colour fringe [ca]](../effects/ca.md); [Soft character shadows [sh4dow]](../effects/sh4dow.md) | [demo/main.c](../../demo/main.c) | demo (`make demo`) |
| Shadow demo on its own disc | The shadow demo as a program of its own: sun shadows, corner shading and hens | [Sun shadow map [psm]](../effects/psm.md); the shadow routes are in [sun shadows](../shadows/psm-routes.md) | [demo/psm/](../../demo/psm/) | none (no suite name); built with `make psm-dc` |
| Walled square build | Not a screen program: a host script that builds the walled square's set (walls from quads, pieces from the kit) | none; it writes the set that the walled square program uses | [demo/psm/tools/bake_square.py](../../demo/psm/tools/bake_square.py) | square (build) |
| Software shadow demo | Pictures from a host program: the same scene with a uniform map and a perspective shadow map, at one map size | [Sun shadow map [psm]](../effects/psm.md) | [demo/psm/psm_demo.c](../../demo/psm/psm_demo.c) | psm-demo |

## Keys of the heat haze demo

The overlay is the information panel that START opens and closes. It shows the times, the triangle counts, the memory use and the reflection target as a small picture.

| Button | What it does |
|---|---|
| X | Steps the heat through OFF, LIGHT and STRONG (it starts on STRONG) |
| A | In `build.py`'s default build (it adds `-DPL4NAR_DRIVE`), puts the car back at the start when the overlay is closed. In a build without that flag (`--tech`, the measuring autorun built in place of the drive mode), switches the textures. |
| B + X | Starts the fly-by: a fixed camera low at the kerb ahead, with the car sweeping past through the heat, then the camera goes back to following the car |

Do not press A, B, X and Y together: there is no menu on this disc to return to.

## Older suites

The earlier suite lists are in `demo/psm/suite/` and in git history.

## Related

- [What do you want to make?](what-do-you-want.md)
- [Effect index](../effects/README.md)
- [The test disc](../methods/test-disc.md)
- [Demo readability](../limits/demo-readability.md)
- [Names](../effects/names.md)
- [Shadows guide](../shadows/README.md)
