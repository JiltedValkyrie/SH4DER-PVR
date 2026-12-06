---
title: "First-person shooter: a recipe for the gun, the hits and the dark"
tags: [guide, shooter, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_spark.h, include/sh4der_pool.h, include/sh4der_aobake.h, include/sh4der_warp.h, include/sh4der_lens.h, include/sh4der_torch.h, include/sh4der_frame.h, include/sh4der_fault.h, include/sh4der_guard.h, demo/torchwalk_ab.c, README.md, AGENTS.md]
---
# First-person shooter: a recipe for the gun, the hits and the dark

**What you will learn:** how to build one frame of a first-person shooter: a gun's flashes and tracers, hit feedback on the screen, dark rooms and a few outdoor props. You will also learn what to cut first and what goes wrong.
**For:** a developer making a first-person shooter on the Dreamcast who has never used SH4DER-PVR.

The library gives you picture parts, not game logic. It has no gun, no hit test, no ammo and no enemies. You write those, and call the library to draw the results. The nearest demo is `demo/torchwalk_ab.c`, a first-person walk with the torch. Where each part stands is on the [maturity page](../status/maturity.md).

## What you can make

- A muzzle flash, a tracer and impact sparks.
- A red hit wedge, a damage flash, a vignette (a darkened screen edge) and film grain.
- A flashlight in a dark corridor.
- Shaded corners in rooms, a lamp's pool of light, fog low in a yard, dust in a beam, footprints in snow.
- A shockwave from an explosion, and a scope as a second view.

## The effects, in the order to add them

Each effect has its own page. The tables list the settings with their exact macro names and default values; they are start values you can change.

### 1. Sparks and tracers [spark]

The library keeps a fixed pool of small quads (flat four-cornered sprites) that always face the camera. They are cut from a 64 x 64 picture atlas (one texture holding several small pictures). Mark only the flash and the tracer with `SH4DER_SPARK_KEEP`. Then plain sparks can never push them out of a full pool. See "Try this first" below. Page: [sparks](../effects/spark.md).

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_SPARK_MAX` | 24 | How many quads the pool holds at once. |
| `SH4DER_SPARK_KEEP` | 1u | A flag. A quad with it is never pushed out by a quad without it. Use it for a flash or a tracer. |

### 2. Screen overlays [lens]

Hit wedges, a damage flash, a vignette and film grain, all drawn over the finished picture. Pick your own flash colour for damage. Page: [screen overlays](../effects/lens.md).

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_LENS_HIT_LIFE_S` | 1.5 | Seconds a hit wedge lasts. It is gone at this age. |
| `SH4DER_LENS_VIG_SPOKES` | 32 | How many spokes the vignette mesh has round the screen. More spokes give a smoother edge. |
| `SH4DER_LENS_GRAIN_AMP` | 0.06 | How strongly the grain swings the picture's brightness. 0.06 is about 3 % up or down. |

### 3. Screen spotlight [torch]

A flashlight: a round lit patch with a hot centre, with the rest of the screen darkened. The effect decides whether to darken by reading the light baked into the level, not by reading the frame. Its "carve" is the mesh that darkens the screen outside the circle. The defaults are in `include/sh4der_torch.h`. Page: [screen spotlight](../effects/torch.md).

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_TORCH_NEAR_WU` | 7.0f | How far the extra light near the eye reaches, in world units. |
| `SH4DER_TORCH_NEAR_K` | 0.425f | How much light is added at the eye. |
| `SH4DER_TORCH_DARK_LO` | 0.30f | Baked brightness up to which the darkening is at full strength. |
| `SH4DER_TORCH_DARK_HI` | 0.80f | Baked brightness from which there is no darkening at all (daylight). |

### 4. Baked corner shading [aobake]

Shading in room corners and creases, worked out once when the level loads. Page: [baked corner shading](../effects/aobake.md).

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_AOBAKE_RAYS` | 64 | Rays sent from each point. More is smoother and slower. |
| `SH4DER_AOBAKE_REACH` | 3.0f | Metres a ray searches for something blocking it. A hit beyond this counts as open. |
| `SH4DER_AOBAKE_PUSH` | 0.02f | Metres a ray starts off its surface, so it does not hit the surface it leaves. |

### 5. Light pools [pool]

A patch of light on the floor under a lamp, or a dark blob under each enemy. Lift it 2 to 4 cm above the floor, at car scale (a car about 4 m long). Scale that figure to your game's own units. The two values below are street values; a shorter indoor reach is likely better. Page: [light pools](../effects/pool.md).

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_POOL_REACH` | 60.0f | Metres from the camera within which a lamp's pool is drawn. |
| `SH4DER_POOL_FADE_W` | 10.0f | Metres over which a pool fades out at the end of the reach, so it does not pop. |

### 6. Exposure and grade [look]

The picture's brightness adjusts, as eyes do, when the player leaves a dark room. Hold that adjustment steady while a torch is lit. Keep the gain between 0.4 and 2.0. Page: [exposure and grade](../effects/look.md).

### 7. Air and ground

| Effect | Setting | Value | What it does |
|---|---|---|---|
| [Specks](../effects/motes.md) | `max_draw` | 96 | How many of the brightest specks are drawn. |
| [Mist](../effects/mist.md) | `SH4DER_MIST_SLICES` | 12 | How many upright translucent sheets make the mist bank. |
| [Dented ground](../effects/deform.md) | `SH4DER_DEFORM_CELL` | 0.25f | Size of one cell of the dent grid, in metres. |

### 8. Big moments

| Effect | Setting | Value | What it does |
|---|---|---|---|
| [Screen warp](../effects/warp.md), a shockwave | `SH4DER_WARP_RING_SPEED` | 180.0f | How fast the ring spreads, in frame pixels per second. |
| [Screen warp](../effects/warp.md), a shockwave | `SH4DER_WARP_RING_AMP` | 5.0f | How far the ring pushes the picture at full strength, in pixels. |

Use [lightning](../effects/bolt.md) for an electric weapon, and [screen filters](../effects/visor.md) for night goggles.

### 9. A second view

For a scope, draw it into a small render target (a texture the PVR draws into instead of the screen). Make that pass cheaper with [tilecut](../effects/tilecut.md).

### 10. Development aid

The [crash and hang screen](../effects/fault.md) shows a report on screen when your program crashes or hangs. Never define `SH4DER_FAULT_TEST` in a build for players.

A sun shadow map suits a yard poorly; a blob under each enemy is the simpler choice (see [light pools](../effects/pool.md)). For real sun shadows see the [shadows hub](../shadows/README.md).

## The order of one frame

1. At load, do these once: bake the room's corner shading, load the spark atlas, make the mist noise and the speck mask, set up the window of ground that can be dented, and set up the brightness bins that the exposure effect counts into. `sh4der_spark_init` returns 0 when it is given no atlas: draw no sparks then. Each other setup says on its own effect page how it reports a failure; check that before you draw the effect.
2. Update before you draw anything: start the sparks for this frame's shot, press dents into the ground, step the torch, and call `sh4der_spark_update`.
3. Read the picture on screen for the exposure effect. A [frame read](../effects/frame.md) copies a grid of colour samples from that picture. The exposure's gain (the brightness the exposure lays over the picture) is already in the read, and the exposure step takes it off by itself, so do not take it off yourself.
4. If you use warp, draw the world into a render target and wait for it before the screen uses it.
5. Opaque list: the world with baked corner bytes multiplied into ambient light, the gun and the dented ground.
6. Punch-through list: the specks, after the world.
7. Translucent list, after the world: pools, mist, sparks and tracers, lightning and footprints in the dents.
8. Overlays: the torch's darkening, then the lens vignette, grain, hit wedges and flash.
9. The exposure and grade layers under the HUD, then the HUD. If the vertex buffer can fill, send the HUD before the scene instead, which changes this order (see [frame budget](../limits/frame-budget.md)).
10. At every send: `sh4der_poly_hdr_ok` on each header and `sh4der_tri_area_ok` on each triangle.

## What to cut first

1. Second views, such as the scope, cut down to the screen tiles they cover.
2. Specks and far pools.
3. Grain, then the vignette.
4. Mist: fewer sheets.
5. Exposure: with a neutral grade, no layer is drawn.
6. Warp: use the coarse grid, then drop the effect. The grid is `SH4DER_WARP_GRID_X` 20 cells across by `SH4DER_WARP_GRID_Y` 15 cells down.
7. Lightning, then the torch last, because its darkening covers the whole screen.

## Common mistakes

- **Every spark marked KEEP.** A full pool then refuses new plain quads, and only counts them.
- **Zero-area triangles.** They draw bright lines on a real console; an emulator draws nothing.
- **A polygon header that was never compiled.** On a real console it ends the list.
- **Baking in a frame.** Bake at load.
- **Reading video memory the slow way.** Do not read it one pixel at a time through the uncached address in a loop. Uncached means each read goes straight to memory and skips the processor's fast copy of it, so it is slow. The frame read already makes about 4,800 uncached 16-bit reads each frame, so do not add reads of that kind. For bulk copies see [recommended limits](../limits/recommended-limits.md) (PVR-DMA, which copies video memory in bulk without the processor doing each byte, or the cached address after `dcache_inval_range`).
- **Scaling the x axis twice under the 2X anti-aliasing mode.** In that mode the PVR draws at twice the width (1,280 pixels for a 640-pixel screen), and the scaler halves it on the way out. Scale x once, or the torch's round spot becomes an oval.

## Try this first

1. Include `sh4der_spark.h` in the file that owns the gun. Link SH4ZAM as KallistiOS says. SH4ZAM is the maths library for the Dreamcast's SH-4 processor, and this library uses it for square roots, sines, cosines and matrices. Credit the library.
2. At load, load a 64 x 64 atlas with no alpha, then `sh4der_spark_init(texture, 64, 64, format)` and `sh4der_spark_reset(&pool)`.
3. On a shot, add three things:
   1. A KEEP billboard (a small square that always turns to face the camera, marked `SH4DER_SPARK_KEEP`) at the muzzle that lasts two frames.
   2. A KEEP streak (a thin line of light, drawn from a tail point to a head point, marked `SH4DER_SPARK_KEEP`) from the muzzle to the hit that lasts four frames.
   3. A billboard plus `sh4der_spark_burst` at the hit. The burst is a set of short streaks that fly out from one point in a spread of directions and fall under gravity.

   A spark's life is given in seconds, so pass the frame time multiplied by the frame count, not the count itself.
4. Each frame, call `sh4der_spark_update(&pool, dt, gravity)`. In the translucent list after the world, fill a view (`sh4der_spark_view_t`: the camera's three axes and its position, the atlas's cells across and down, and its other fields) and a screen (`sh4der_spark_screen_make`: the middle of the picture and its focal length in pixels), then call `sh4der_spark_draw`.
5. You should see a muzzle flash for two frames and a streak that shrinks at its muzzle end. Even when the pool is full of burst sparks, the flash and the tracer stay.

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
- Genre guides: [light and glow](../start-here/genre-light-and-glow.md), [shadows](../start-here/genre-shadows.md), [camera and screen](../start-here/genre-camera-and-screen.md), [tools and safety](../start-here/genre-tools-and-safety.md).
- [Frame budget](../limits/frame-budget.md), [recommended limits](../limits/recommended-limits.md)
- [Glossary](../glossary.md), [effect names](../effects/names.md), [licence and credit](../start-here/license-and-credit.md)
