---
title: "Static lights: keep your sun and lamps still"
tags: [method, shadows, light, psm]
updated: 2026-12-06
sources: [wiki/methods/small-world.md, wiki/reference.md "The shadow demo's kept caster map (route B)", demo/psm/psm_scene.h (psm_frame_b_keep, PSM_KEEP_CAST), include/sh4der_psm_a.h, AGENTS.md]
---
# Static lights: keep your sun and lamps still

**What you will learn:** why a light that moves makes a shadowed scene do more work, how to build the scene so the light never moves, and which shadow route to pick when you need a light that does move.
**For:** anyone who wants a sun or lamp with shadows and is thinking about a time of day, a swinging lamp or a moving sun.

> **In plain words.** Shadows are worked out from where the light is. If the light never moves, the walls, towers and ground get their shadows once and keep them. If the light moves, a lot of that work has to be done again. Keep your light sources still and the console has far more time left for everything else. Things that walk around (people, animals, cars) can still have live shadows, and those stay cheap.

## Words used on this page

- **Shadow map:** a small picture of the scene as the light sees it. Every point on the ground or on a model is checked against it to see whether it is in shadow.
- **Route A and route B:** the two ways the shadow demo makes that map. The shadow demo is the Dreamcast program in the repository's `demo/psm/` folder. It shows one scene with sun shadows, made two ways that you can switch between live. Route A and route B are explained in the "Which route" section below.
- **Still casters:** the objects that cast shadows and never move (walls, towers).
- **Movers:** the objects that cast shadows and do move (people, animals, cars).
- **Kept caster map:** a copy of the shadow map that holds only the still casters. It is made once and reused.
- **Uniform map:** the plain shadow map, where every texel (one dot of the map) covers the same size of ground. The other kind (the perspective or "warp" map) stretches the texels to give more detail near the camera.
- **Small world:** the shadow demo's mode where ground and map stop at the walls of a closed place. See [small world](small-world.md).

## How to do it

1. Fix the sun's direction when you build the scene, and do not move it in play. The town (the walled square in the shadow demo, see [small world](small-world.md)) does this with `PSM_SUN_FIXED` 1. The sun is worked out at build time from `PSM_SUN_HOUR`, or from `PSM_SUN_AZ` and `PSM_SUN_EL` (both) in degrees. The clock and sun lines of the settings panel (the list that opens when you press Start) then do nothing.
2. Pick the shadow route (next section).
3. On route B, turn on the kept caster map with `PSM_KEEP_CAST` 2. Walls, towers and other still casters are drawn into the shadow map once, and a copy is kept. Each frame, only the small rectangles of the map (patches) that the movers covered last frame are copied back from the kept copy into the working map, and the movers are drawn again. This needs the small world (`PSM_WORLD_BOUND` 1, see [small world](small-world.md)) and the uniform map. A fixed sun is what makes it pay, because every time the light changes, every still caster has to be drawn again.
4. Also on route B, `PSM_KEEP_RECV` 8 (used together with `PSM_KEEP_CAST`) checks, once, whether each vertex of the still models is in shadow (a shadow check against the map), and after that re-checks only the vertices near a mover. `PSM_KEEP_COLOUR` 4 keeps the floor's and the still buildings' colours while the camera stands still.
5. If you want more than one look (day, dusk, night), build one scene per look, each with its own fixed light. Switch between them at a loading moment (a door, a loading screen), never in the middle of a frame.
6. Keep the movers' shadows live. People, animals and cars cover few texels of the map, so their live shadows stay cheap. Do not try to bake them.
7. If a light really must move (a swinging lamp, a torch, a time of day), use route A for the shadow, or use the effects made for moving lights instead of the sun shadow map. See [shadows and depth](../start-here/genre-shadows.md) and [light pools](../start-here/genre-light-and-glow.md). If you are unsure whether a moving light is worth it, get a project decision before you build it.

The settings from these steps:

| Setting | Value | What it does |
|---|---|---|
| `PSM_SUN_FIXED` | 1 | The sun is fixed when the scene is built; the clock and sun lines of the settings panel do nothing |
| `PSM_SUN_HOUR` | 14:00, the hour the program starts at (the default is `PSM_CLOCK_BOOT`, 14.0) | The time of day the fixed sun is worked out from |
| `PSM_SUN_AZ` and `PSM_SUN_EL` | degrees, both given | The fixed sun's compass direction and height, used instead of the hour |
| `PSM_KEEP_CAST` | 2 | Route B draws the still casters into the map once and keeps a copy |
| `PSM_CK_RECTS` | 16 | How many small patches of the kept copy are restored each frame (one per mover; more movers share the last patch) |
| `PSM_WORLD_BOUND` | 1 | The small world, which the kept map needs |
| `PSM_KEEP_RECV` | 8 | Route B checks the still models' vertices against the map once, then only those near a mover |
| `PSM_KEEP_COLOUR` | 4 | Keep the floor's and the still buildings' colours while the camera is still |

## Which route

The sun shadow map has two main routes ([routes](../shadows/psm-routes.md)). Route A: the graphics chip (PVR) draws the map, and nothing shadows itself. Route B: the main processor (SH-4) draws the map and compares depths, so things can shadow themselves.

| What you have | Route | Why |
|---|---|---|
| A moving light or a time of day | **A** (highly recommended) | A change of light is cheap there, because the shadow map is drawn again on every pass (one drawing of the map) anyway. Nothing shadows itself. |
| No time of day, and you want things to shadow themselves | **B** (recommended) | Route B is the one with self-shadowing. It needs a still light: a light change makes the shadow work saved from earlier frames out of date, and a frame that has to redo it is much longer than a normal one. |
| A still sun for the scenery, a few movers | Route B with the kept caster map, and bake only the sky occlusion at load (aobake) | The still casters' sun shadow is kept, not baked. Kept means it is drawn into the map once, and copied aside, and drawn again only if the light moves. Baked means worked out in advance and stored. Route B copies the kept copy back into the working map and draws only the movers. Sky occlusion (how much of the sky a point cannot see, which darkens corners) is what is baked at load. |

Starting settings for each row:

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_PSM_A_SIZE` | 128 | Route A: the map's side in texels |
| `SH4DER_PSM_A_SQUARE_M` | 8.0 | Route A: the side of the patch of ground that receives shadows, in metres, for a 128 map |
| `SH4DER_PSM_A_CASTERS` | 4 | Route A: how many shadow-casting objects one pass takes |
| `SH4DER_PSM_A_TRIS` | 2200 | Route A: how many world triangles one pass takes |
| `SH4DER_PSM_A_HOLD_COS` | 0.99999 | Route A: the light's direction is read again, and the map redone for it, only when the light has turned about a quarter of a degree |
| `PSM_MAP_STATIC` | 256 | Route B: map size 256 x 256, the largest with buffers fixed at build time |
| `PSM_WORLD_BOUND` | 1 | Route B: the small world |
| `PSM_KEEP_CAST` | 2 | Route B: the kept caster map |
| `PSM_CK_RECTS` | 16 | Route B: patches restored each frame |
| `PSM_GTEX_B` | 1 | Route B: the ground's shadow drawn as a picture |
| `PSM_GROUND_CK_DEFAULT` | 1 | Every spoke of the full ground grid (the spokes are the lines running out from the camera across the ground; see [small world](small-world.md)) |
| `PSM_GROUND_RK_DEFAULT` | 1.0 | The full ring step of the ground grid (the rings are circles round the camera; see [small world](small-world.md)) |

The row for a still sun with a few movers, in the route table, uses the route B settings above.

Do not draw a whole town through route B with no limits. It is for a few low-detail casters. Keep the world small and the light still.

## Why a moving light costs

When the light moves, three things are no longer true and must be made again:

- **The baked light on still things.** Each vertex of the ground and the walls holds one byte of light, worked out from the sun's direction. A new direction means new bytes.
- **The ground's shadow coordinates.** Where each ground point lands in the shadow map depends on the light, so they are redone.
- **The shadow map of the things that do not move.** The walls, towers and the keep (the tower where the church tower once stood) are drawn into the map. With a still light that is done once and a copy is kept. A moving light makes the copy wrong, so they are drawn again.

With a still light, each frame only copies back the small patches the movers covered last frame, and draws the movers again. That is the cheap part. The kept map gives the same picture as drawing everything each frame, and only skips repeated work.

A frame where the light changes on route B is far longer than a normal frame, so a scene that changes its light every few frames would keep missing its frame rate. On route A a change is cheap.

## Pitfalls

- Switch looks at a loading moment. A swap inside a frame redoes everything that depended on the light.
- `PSM_KEEP_CAST` needs the small world and the uniform map. Without both, the kept map is not used.
- Each mover has its own patch of the map, up to `PSM_CK_RECTS` patches in all. If there are more movers than that, the extra movers share the last patch, which grows to cover all of them.
- Do not bake the movers' shadows. They would be wrong the moment the mover moves.

## Related

- [Small world](small-world.md): the cut that the kept map needs
- [Shadows and depth](../start-here/genre-shadows.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
- [Shadow map routes](../shadows/psm-routes.md)
