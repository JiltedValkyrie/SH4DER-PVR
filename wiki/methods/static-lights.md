---
title: "Static lights: keep your sun and lamps still"
tags: [method, shadows, performance, light, psm]
updated: 2026-11-29
sources: [wiki/methods/small-world.md, README.md "The shadow demo's kept caster map (route B)", demo/psm/psm_scene.h (psm_frame_b_keep, PSM_KEEP_CAST), demo/psm/psm_viewcost.h (VC_CAST), AGENTS.md]
---
# Static lights: keep your sun and lamps still

**What you will learn:** why a light that moves makes a Dreamcast scene slower, what we measured and worked out, and what to do instead.
**For:** anyone who wants a sun or lamp with shadows and is thinking about a time of day, a swinging lamp or a moving sun.

> **In plain words.** Shadows are worked out from where the light is. If the light never moves, the walls, towers and ground get their shadows once and keep them. If the light moves, a lot of that work has to be done again. Keep your light sources still and the console has far more time left for everything else. Things that walk around (people, animals, cars) can still have live shadows: those stay cheap.

## Try this first

1. Fix the sun's direction when you build the scene. Do not move it in play.
2. Turn on the kept map for route B (the shadow drawn by the SH-4): `PSM_KEEP_CAST` = 2 (README default). It needs the small world ([small world](small-world.md): `PSM_WORLD_BOUND` = 1, off by default, `PSM_WORLD_DEFAULT` = 0) and the plain (uniform) map. Its box count for movers is `PSM_CK_RECTS` = 16. NOT RUN on a console as its own change.
3. Want more than one look (day, dusk, night)? Build one scene per look and switch between them at a loading moment, never in a frame (see "What to do instead").
4. Keep movers' shadows live. Do not try to bake them.

## Which route? (owner's recommendation, 2026-11-28)

The sun shadow map has two main routes ([routes](../shadows/psm-routes.md)). Route A: the graphics chip (PVR) draws the map. Route B: the main processor (SH-4) draws it and compares depths, so things can shadow themselves.

| What you have | Route | Why | Settings to start from |
|---|---|---|---|
| A moving light or a time of day | **A** (HIGHLY RECOMMENDED) | A light step costs it about 1 to 2 ms on one frame (DERIVED, NOT run on its own). No self-shadowing | README tuning table: `SH4DER_PSM_A_SIZE` 128, `SH4DER_PSM_A_SQUARE_M` 8.0, `SH4DER_PSM_A_CASTERS` 4, `SH4DER_PSM_A_TRIS` 2200, `SH4DER_PSM_A_HOLD_COS` 0.99999. Measured so far: the per-pass tile cut took the PVR from 3.2 to 0.2 / 0.8 ms but the frame went 16.6 to 20.0 ms (MEASURED, one console, run ra2). The polled and held-cut forms are PROTOTYPE, NOT RUN |
| No time of day, and you want things to shadow themselves | **B** (RECOMMENDED) | Route B is the one with self-shadowing. It needs a still light: a light step costs about 45 ms on it, an 80 ms frame (DERIVED, NOT run on its own) | Map 256 x 256 (`PSM_MAP_STATIC` 256, 128 KB of RAM; a 512 map is not speed). Small world: `PSM_WORLD_BOUND` 1 (off by default, `PSM_WORLD_DEFAULT` 0, NOT RUN). Kept map: `PSM_KEEP_CAST` 2, `PSM_CK_RECTS` 16 (NOT RUN as its own change). Ground size: `PSM_GROUND_CK_DEFAULT` 1 and `PSM_GROUND_RK_DEFAULT` 1.0 are the full lattice, 4,612 triangles at the closed square's boot view; coarser sizes give 2,386, 1,226 and 424 (DERIVED, host count; [small world](small-world.md)). Ground shadow as a picture: `PSM_GTEX_B` 1 (default 0, NOT RUN) |
| A still sun for the scenery, a few movers | Bake the scenery, route A for the movers | The still sun's shadows belong in a bake; a map a frame is for the movers only (ADVISED, [frame budget](../limits/frame-budget.md)). A static-sun bake took 152 ms on a console, so run it at load, never in a frame (MEASURED, SH4-070) | The route A row above |

What we measured on route B: the whole town, no limits, took 40.2 to 43.9 ms of SH-4 time (MEASURED, one view, one console), so do not draw a whole town this way. Route B with the small world and the kept map: shadow work went from 58.6 ms to 18.2 ms (runs b9 and b12, MEASURED, one console, with other changes in the same runs). Keep the world small and the light still.

## Why a moving light costs

When the light moves, three things are no longer true and must be made again:

- **The baked light on static things.** Each vertex of the ground and the walls holds a light byte worked out from the sun's direction. A new direction means new bytes.
- **The ground's shadow coordinates.** Where each ground point lands in the shadow map depends on the light. They are redone.
- **The shadow map of the things that do not move.** The walls, towers and the keep are drawn into the map. With a still light that is done once and a copy is kept. A moving light makes the copy wrong, so they are drawn again.

With a still light, each frame only copies back the small patches the movers covered last frame, and draws the movers again. That is the cheap part.

## The numbers we have

| Claim | Number | Status |
|---|---|---|
| Route B's shadow work, static casters' map kept until the light moves, against drawing everything every frame | 58.6 ms down to 18.2 ms (runs b9 and b12) | MEASURED, one console. The two runs also differ in other changes, so the whole gap is not the kept map's. Ledger row to come |
| One light step on route A (the shadow drawn by the PVR) | about 1 to 2 ms | DERIVED by reading the code and the console figures. NOT RUN on its own |
| One light step on route B | about 45 ms, an 80 ms frame | DERIVED the same way. NOT RUN on its own |
| Kept map gives the same picture as drawing everything | 0 of 240 maps differ; about 1,360 texels of 65,536 copied back a step | DERIVED (host test `demo/psm/test/psm_bound_test.c`) |

Read it plainly: a frame where the light steps on route B is more than twice the length of a normal frame. A scene that steps its light every few frames would miss 30 frames a second often. A step costs far less on route A.

## What to do instead

- **Fix the light direction at build time.** Choose the sun's angle for the look you want and build for it.
- **A few baked looks per scene.** For a time of day, make two or three versions of the scene, each with its own fixed light, and switch at a loading moment (a door, a loading screen). Each version is still, so each one is cheap while you play.
- **Movers' shadows stay live.** People, animals and cars move, but they cover few texels, so their live shadows stay cheap. This is the part the kept map leaves running.
- **A light that must move** (a swinging lamp, a torch): use the effects made for that, not the sun shadow map. See [shadows and depth](../start-here/genre-shadows.md) and [light pools](../start-here/genre-light-and-glow.md).

## The owner's decision

The shadow demo's town has a static sun and no time of day (owner, 2026-11-28). The dynamic sun is parked until the owner reopens it.

## A parked idea: baked lighting keyframes

Bake the scene's light bytes for a few sun angles and blend between them as a time of day. This would let the sun seem to move without redoing the work every frame. NOT BUILT, NOT RUN, no number. Do not plan a game around it.

## What is not proven

- The kept map's own gain is not separated from the other changes in runs b9 and b12. A run with only the kept map on and off (`turncost-t7-gv` against `turncost-t8-cast`) would show it. NOT RUN.
- The light step costs are derived, not measured. A console run that steps the light on its own would prove them.

## Related

- [Small world](small-world.md): the cut that the kept map needs
- [Shadows and depth](../start-here/genre-shadows.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
- [PSM routes](../shadows/psm-routes.md)
