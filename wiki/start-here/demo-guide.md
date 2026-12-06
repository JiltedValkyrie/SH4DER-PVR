---
title: "Demo guide: what each program shows"
tags: [start, demos, names]
updated: 2026-12-06
sources: [demo/psm/suite/suite_13.json, wiki/effects/names.md, wiki/methods/suite-13.md, demo/pl4nar/src/demo.c, demo/ocean.c, demo/torchwalk_ab.c, demo/main.c, demo/matchlight/matchlight_scene.h, demo/OCEAN.md]
---
# Demo guide: what each program shows

**What you will learn:** which program on the Dreamcast disc shows which effect, what each program is called in its menu, and the code name the files use for it.
**For:** anyone who wants to run a demo, and anyone who meets a code name such as car-tech, hero1 or square on a page and wants the plain name.

A demo program is a program that runs on the Dreamcast and shows effects on the screen. Each program's menu title is its plain name. The code name is what the suite list file and the disc file names call the same program. Each row gives both.

Each effect named in a row links to its page, with the module name in brackets. An effect with no page is named without a link.

How far each program has been proven is on the [maturity page](../status/maturity.md).

## The suite disc

The menu titles and descriptions come from the suite list (`demo/psm/suite/suite_13.json`). The code name is the `name` field of that list. [Suite 13](../methods/suite-13.md) says what to look at in each program.

| Plain name | What you see | Effects it shows | Code | Code name |
|---|---|---|---|---|
| Room shading, four ways | corner shading: none, baked, ground, texture | [Baked corner shading [aobake]](../effects/aobake.md), [Sky shading [aosky]](../effects/aosky.md) (the ground case) | [demo/psm/ao/ao4_scene.h](../../demo/psm/ao/ao4_scene.h) | ao4 |
| Lamp with a lit shade | light through a thin shade, glow halo | [Light through thin parts [sss]](../effects/sss.md), [Mesh bloom [bloom]](../effects/bloom.md) (the halo) | [demo/psm/ao/lamp_spike.c](../../demo/psm/ao/lamp_spike.c) | ao-lamp |
| Space soldier on a street | running figure, his shadow, hangars, long street | [Sun shadow map [psm]](../effects/psm.md) (his shadow) | [demo/psm/hero/hero_strip.h](../../demo/psm/hero/hero_strip.h) | hero1 |
| Glow that meets a wall | a glow that fades where it meets a wall | no effect page: see [Depth shading ideas](../research/depth-shading-ideas.md) | [demo/psm/ao/d1_spike.c](../../demo/psm/ao/d1_spike.c) | d1 |
| Hens that see the room | two ways to steer hens | no effect page: ray tests, see [Ray uses beyond shadows](../research/ray-uses.md) | [demo/psm/ao/hen_spike.c](../../demo/psm/ao/hen_spike.c) | hens-eyes |
| Copy video memory to RAM | a copy of video memory to RAM by the graphics chip, checked | [PVR extras [pvrx]](../effects/pvrx.md) | [demo/psm/ao/pd_spike.c](../../demo/psm/ao/pd_spike.c) | pvr-dma |
| Car in a city by day | reflection, car shadow, corner shading, heat haze | [Planar reflection [pl4nar]](../effects/pl4nar.md); [Sun shadow map [psm]](../effects/psm.md) (the car's shadow tiles); [Bake tool [ao-bake]](../effects/ao-bake.md) (the road's corner shading); the heat haze is the street demo's own [heat.h](../../demo/pl4nar/src/heat.h), and [Heat haze hexagons [hexheat]](../effects/hexheat.md) is an option | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | car-tech |
| Car on hills | car shadow on sloped ground, reflection | [Sun shadow map [psm]](../effects/psm.md); [Planar reflection [pl4nar]](../effects/pl4nar.md) | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | car-hills |
| Car on a wet night road | rain, wet road, light pools, reflection, grit | [Light pools [pool]](../effects/pool.md); [Planar reflection [pl4nar]](../effects/pl4nar.md); the rain and the grit are the street demo's own (the grit is made by [grit_gen.py](../../demo/pl4nar/tools/grit_gen.py)) | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | car-wet |
| Drive a car in a city | you drive: reflection, shadow, low camera | [Planar reflection [pl4nar]](../effects/pl4nar.md); [Sun shadow map [psm]](../effects/psm.md) | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | drive-map |
| Drive a car on hills | you drive: slopes, lights that stay on the car | [Light pools [pool]](../effects/pool.md) | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | drv-hills |
| Drive a wet night road | you drive: rain, light pools, wet road | [Light pools [pool]](../effects/pool.md); the rain and the wet road are the street demo's own | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | drv-wet |
| Walled town square | corner shading, sun shadows, hens; Y+A hides the HUD | corner shading from the demo's own [psm_ao.h](../../demo/psm/psm_ao.h); [Sun shadow map [psm]](../effects/psm.md) | [demo/psm/tools/bake_square.py](../../demo/psm/tools/bake_square.py) (the square's build) and [demo/psm/psm_ao.h](../../demo/psm/psm_ao.h) | square |

The suite menu's rules (the list with headings, the tabs, the scrolled text, the held direction and the hold) come from the library's [menu page](../effects/menu.md). On a test's last result page, a tap of A goes to the next page, and holding A for 2 seconds goes back to the menu.

## Other demo programs

| Plain name | What you see | Effects it shows | Code | Code name |
|---|---|---|---|---|
| Street car demo | A night street drive: planar reflection on a car body, light pools, halos and shadow tiles | [Planar reflection [pl4nar]](../effects/pl4nar.md); [Light pools [pool]](../effects/pool.md); [Sparks and tracers [spark]](../effects/spark.md) (the halos); [Sun shadow map [psm]](../effects/psm.md) (the shadow tiles) | [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c); built by [demo/pl4nar/build.py](../../demo/pl4nar/build.py) | pl4nar |
| Heat haze on a hot road | The street demo with the heat on from the start, by day: a shimmer of hot air over the road ahead, drawn as hexagons. It has no menu. | [Heat haze hexagons [hexheat]](../effects/hexheat.md); [Planar reflection [pl4nar]](../effects/pl4nar.md) | [demo/pl4nar/src/heat_hex.h](../../demo/pl4nar/src/heat_hex.h) and [demo/pl4nar/src/demo.c](../../demo/pl4nar/src/demo.c) | none (no suite name); built with `-DPL4NAR_HEAT_HEX -DPL4NAR_HEAT_HEX_FREE` on `build.py`'s default, which adds `-DPL4NAR_DRIVE` |
| Match Light | A scripted 120-second film of a snowy night street: a dent grid, a mist bank, rising lights, spark pools and motes | [Dented ground [deform]](../effects/deform.md); [Mist bank [mist]](../effects/mist.md); [Rising lights [rise]](../effects/rise.md); [Sparks and tracers [spark]](../effects/spark.md); [Drifting specks [motes]](../effects/motes.md); [Old film wear [film]](../effects/film.md); [Smooth edges over time [taa]](../effects/taa.md) | [demo/matchlight/matchlight_scene.h](../../demo/matchlight/matchlight_scene.h) | matchlight |
| Sunset sea | The wave surface, crest transmission, sky reflection and soft sun shadow, with live rows | [Water waves [water]](../effects/water.md); [Light through thin parts [sss]](../effects/sss.md) (crest transmission) | [demo/ocean.c](../../demo/ocean.c) and [demo/ocean_scene.h](../../demo/ocean_scene.h) (see [demo/OCEAN.md](../../demo/OCEAN.md)) | ocean |
| Torch walk | A first-person walk over a dark floor: a normal map lit by the screen spotlight and a fired point light, with a label for the cost | [Normal map [normalmap]](../effects/normalmap.md); [Screen spotlight [torch]](../effects/torch.md) | [demo/torchwalk_ab.c](../../demo/torchwalk_ab.c) | torchwalk-ab |
| Demo disc | Six screen effects as live rows (exposure and grade, screen bloom, spotlight, dark rays, TAA, chromatic aberration) plus soft character shadows | [Exposure and grade [look]](../effects/look.md); [Screen bloom [glow]](../effects/glow.md); [Screen spotlight [torch]](../effects/torch.md); [Dark shafts of light [shafts]](../effects/shafts.md); [Smooth edges over time [taa]](../effects/taa.md); [Colour fringe [ca]](../effects/ca.md); [Soft character shadows [sh4dow]](../effects/sh4dow.md) | [demo/main.c](../../demo/main.c) | demo (`make demo`) |
| Shadow demo on its own disc | The shadow demo as a program of its own: sun shadows, corner shading and hens | [Sun shadow map [psm]](../effects/psm.md); the shadow routes are in [sun shadows](../shadows/psm-routes.md) | [demo/psm/](../../demo/psm/) | none (no suite name); built with `make psm-dc` |
| Walled square build | Not a screen program: a host script that builds the walled square's set (walls from quads, pieces from the kit) | none; it writes the set that the walled square program uses | [demo/psm/tools/bake_square.py](../../demo/psm/tools/bake_square.py) | square (build) |
| Software shadow demo | Pictures from a host program: the same scene with a uniform map and a perspective shadow map, at one map size | [Sun shadow map [psm]](../effects/psm.md) | [demo/psm/psm_demo.c](../../demo/psm/psm_demo.c) | psm-demo |

## Keys of the heat haze demo

X steps the heat OFF, LIGHT, STRONG (it starts on STRONG). In `build.py`'s default build (it adds `-DPL4NAR_DRIVE`), A puts the car back at the start when the overlay is closed; in a build without it (`--tech`), A switches the textures. B + X is the fly-by. Do not press A+B+X+Y: there is no menu on this disc.

## Older suites

The lists of earlier suites are in `demo/psm/suite/`. [Suite 12](../methods/suite-12.md) is kept for reference.

## Related

- [What do you want to make?](what-do-you-want.md)
- [Effect index](../effects/README.md)
- [Suite 13](../methods/suite-13.md)
- [Demo readability](../limits/demo-readability.md)
- [Names](../effects/names.md)
- [Shadows guide](../shadows/README.md)
