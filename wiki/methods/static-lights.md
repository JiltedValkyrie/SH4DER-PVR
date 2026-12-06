---
title: "Static lights: keep your sun and lamps still"
tags: [method, shadows, light, psm]
updated: 2026-12-06
sources: [wiki/methods/small-world.md, README.md "The shadow demo's kept caster map (route B)", demo/psm/psm_scene.h (psm_frame_b_keep, PSM_KEEP_CAST), include/sh4der_psm_a.h, AGENTS.md]
---
# Static lights: keep your sun and lamps still

**What you will learn:** why a light that moves makes a shadowed scene do more work, how to build the scene so the light never moves, and which shadow route to pick when you need a light that does move.
**For:** anyone who wants a sun or lamp with shadows and is thinking about a time of day, a swinging lamp or a moving sun.

> **In plain words.** Shadows are worked out from where the light is. If the light never moves, the walls, towers and ground get their shadows once and keep them. If the light moves, a lot of that work has to be done again. Keep your light sources still and the console has far more time left for everything else. Things that walk around (people, animals, cars) can still have live shadows: those stay cheap.

## How to do it

1. Fix the sun's direction when you build the scene. Do not move it in play. The shadow demo's town does this with `PSM_SUN_FIXED` 1: the sun is worked out at build time from `PSM_SUN_HOUR`, or from `PSM_SUN_AZ` and `PSM_SUN_EL` (both) in degrees, and the clock and sun rows do nothing.
2. Pick the shadow route (next section).
3. On route B, turn on the kept caster map: `PSM_KEEP_CAST` 2. Walls, towers and other still casters are drawn into the shadow map once and a copy is kept. Each frame only the small patches the movers covered last frame are copied back (`PSM_CK_RECTS` 16 patches), and the movers are drawn again. It needs the small world ([small world](small-world.md): `PSM_WORLD_BOUND` 1) and the plain (uniform) map. A fixed sun is what makes it pay, because a sun step draws every static caster again.
4. Also on route B, `PSM_KEEP_RECV` 8 (with `PSM_KEEP_CAST`) checks the still models' vertices against the map once and re-checks only those near a mover, and `PSM_KEEP_COLOUR` 4 keeps the floor's and still buildings' colours while the camera stands still.
5. Want more than one look (day, dusk, night)? Build one scene per look, each with its own fixed light, and switch between them at a loading moment (a door, a loading screen), never in a frame.
6. Keep movers' shadows live. People, animals and cars cover few texels, so their live shadows stay cheap. Do not try to bake them.
7. A light that must move (a swinging lamp, a torch, a time of day): use route A for the shadow, or use the effects made for moving lights instead of the sun shadow map. See [shadows and depth](../start-here/genre-shadows.md) and [light pools](../start-here/genre-light-and-glow.md). If you are unsure whether a moving light is worth it, ask first.

## Which route

The sun shadow map has two main routes ([routes](../shadows/psm-routes.md)). Route A: the graphics chip (PVR) draws the map; nothing shadows itself. Route B: the main processor (SH-4) draws the map and compares depths, so things can shadow themselves.

| What you have | Route | Why | Settings to start from |
|---|---|---|---|
| A moving light or a time of day | **A** (highly recommended) | A light step is cheap there, because the map is redrawn each pass anyway. No self-shadowing | `SH4DER_PSM_A_SIZE` 128, `SH4DER_PSM_A_SQUARE_M` 8.0, `SH4DER_PSM_A_CASTERS` 4, `SH4DER_PSM_A_TRIS` 2200, `SH4DER_PSM_A_HOLD_COS` 0.99999 |
| No time of day, and you want things to shadow themselves | **B** (recommended) | Route B is the one with self-shadowing. It needs a still light: a light step makes its kept work wrong, and a frame that has to redo it is much longer than a normal one | Map 256 x 256 (`PSM_MAP_STATIC` 256). Small world: `PSM_WORLD_BOUND` 1. Kept map: `PSM_KEEP_CAST` 2, `PSM_CK_RECTS` 16. Ground shadow as a picture: `PSM_GTEX_B` 1. Ground size: `PSM_GROUND_CK_DEFAULT` 1 and `PSM_GROUND_RK_DEFAULT` 1.0 are the full lattice (see [small world](small-world.md)) |
| A still sun for the scenery, a few movers | Route B with the kept caster map (row 2 settings), and bake only the sky occlusion at load (aobake) | The still casters' sun shadow is kept, not baked: route B copies the kept map back and draws only the movers. The sky occlusion is what is baked at load | The route A row above |

Do not draw a whole town through route B with no limits: it is for a few low-detail casters. Keep the world small and the light still.

## Why a moving light costs

When the light moves, three things are no longer true and must be made again:

- **The baked light on static things.** Each vertex of the ground and the walls holds a light byte worked out from the sun's direction. A new direction means new bytes.
- **The ground's shadow coordinates.** Where each ground point lands in the shadow map depends on the light. They are redone.
- **The shadow map of the things that do not move.** The walls, towers and the keep are drawn into the map. With a still light that is done once and a copy is kept. A moving light makes the copy wrong, so they are drawn again.

With a still light, each frame only copies back the small patches the movers covered last frame, and draws the movers again. That is the cheap part. The kept map gives the same picture as drawing everything each frame; it only skips repeated work.

A frame where the light steps on route B is far longer than a normal frame, so a scene that steps its light every few frames would keep missing its frame rate. On route A a step is cheap.

## Pitfalls

- Switch looks at a loading moment. A swap inside a frame redoes everything that depended on the light.
- `PSM_KEEP_CAST` needs the small world and the uniform map. Without both the keep is not used.
- The movers' patches are `PSM_CK_RECTS` boxes; more movers than that share the last box.
- Do not bake movers' shadows: they would be wrong the moment the mover moves.

## Related

- [Small world](small-world.md): the cut that the kept map needs
- [Shadows and depth](../start-here/genre-shadows.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
- [PSM routes](../shadows/psm-routes.md)
