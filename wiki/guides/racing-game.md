---
title: "Racing game: a recipe for the car, its shadow and its lights"
tags: [guide, racing, game-type, recipe, effect]
updated: 2026-12-06
sources: [demo/pl4nar/src/demo.c, demo/pl4nar/README.md, include/sh4der_pool.h, include/sh4der_pl4nar.h, include/sh4der_tilecut.h, include/sh4der_spark.h, include/sh4der_softfade.h, README.md, AGENTS.md]
---
# Racing game: a recipe for the car, its shadow and its lights

**What you will learn:** how to build one racing frame with this library: a car on a road, its reflection in the paint and the wet tarmac, a shadow under the car, and street lamps and headlights. You will also learn what to turn off first when the frame is too slow, and what goes wrong.
**For:** a developer making a racing game on the Dreamcast who has never used SH4DER-PVR.

The guide follows one working example, the street driving demo in `demo/pl4nar`. The [maturity page](../status/maturity.md) lists how much testing each part has had.

## What you can make

- A car whose paint and glass show the street, and a wet road that mirrors the lamps.
- A shadow under each car, either a soft blob or a small shadow picture shaped like the car.
- Street lamps with a pool of light on the road and a glow round the bulb.
- Headlights that throw a cone of light ahead of the car.

## The effects, in the order to add them

### 1. Reflection on the paint and the road [pl4nar]

A planar reflection draws the world a second time, flipped about one flat plane (here, the road), into a small render target. A render target is a texture that the graphics chip draws into. The car's paint and glass then look up that picture, one vertex at a time. More of the reflection shows at a shallow angle (this is the Fresnel share). Effect page: [pl4nar](../effects/pl4nar.md). Header: [`sh4der_pl4nar.h`](../../include/sh4der_pl4nar.h).

The short version of how to use it follows. The full seven steps, with code, are on the [planar reflection page](../effects/pl4nar.md#how-to-add-it).

1. At load, make the target, one layer header for each blend you use, and one material for each kind of surface.
2. Each frame, before the screen is drawn, build the mirrored view. If that fails, draw no reflection layer this frame.
3. Run the mirror pass. It draws the world at low detail, with culling reversed, and without the car.
4. Draw the opaque road and car as usual, and keep the car's screen vertices.
5. Look up the reflection for each paint or glass vertex, and send those vertices in the translucent list after the world.
6. At exit, or when the target's size changes, free the target.

Settings to start with, from the header:

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_PL4NAR_F0_PAINT` | 0.06 | The share of light seen head on. If the paint looks dead, raise it. |
| `SH4DER_PL4NAR_GROUND_KEEP` | 0.55 | How much of the layer stays where the reflected ray runs into the road. |
| `SH4DER_PL4NAR_REACH` | 18.0 | How far a body's reflected ray is followed. |
| `SH4DER_PL4NAR_FOV_SCALE` | 1.55 for a body, 1 for a flat surface | The reflection's field of view. Wider keeps more picture and costs sharpness. |
| Target size | 256 x 128 | Start here and go smaller only if you must. |

Tune in this order: the paint's `f0`, the layer's `gain` (a scale on how strong the reflection is; 1 keeps the Fresnel share as the angle sets it), `ground_keep`, `reach`, then the field-of-view scale.

The wet road uses the `SH4DER_PL4NAR_WET_ROAD` material preset, which you get from `sh4der_pl4nar_preset`. The demo's wet build is compiled with `PL4NAR_WET` and runs at night only. It cycles between dry, damp and wet. As the road gets wetter, its reflection gets stronger, a lamp's reflection stretches into a streak that runs toward you, and the light pools get dimmer.

### 2. A shadow under the car

There are two choices, from cheap to shaped.

- **Blob.** One soft dark disc under the car, made with [light pools](../effects/pool.md). It is 8 triangles, with alpha 0.50 by day and 0.25 at night, lifted 2 to 4 cm off the road.
- **Shadow tile.** A small square of shadow picture for the nearest cars. The mirror pass draws the car's outline in dark into a patch of the target. A flat square on the ground then multiplies the road by that patch. In the demo each tile covers 10 m (`TILE_M` in `demo/pl4nar/src/demo.c`). A tile fades out between 40 m and 50 m so that it never pops. A tile uses the same trick as route A of the sun shadow (the route in which the graphics chip draws the shadow map, a picture of the shadows as the light sees them), with the car's boxes as the objects that throw the shadow, drawn flat dark.

To keep the tile pass cheap, cut the target pass down to the screen tiles it uses with [`sh4der_tilecut`](../effects/tilecut.md). A screen tile is one 32 by 32 pixel square of the screen. A tile table is the graphics chip's list of which screen tiles to draw. Wait for render done (the wait until the chip has finished drawing) after every cut pass, which is a pass that draws its target through its own tiles only. KallistiOS keeps two tile tables and flips between them at each render, so cut both.

For a full sun shadow on a track, see the [shadows hub](../shadows/README.md).

### 3. Lamp pools and headlights [pool]

A pool is a flat fan of triangles on the road. It is drawn additively, so it can only brighten. A lamp gets a disc and a headlight gets a wedge. Effect page: [light pools](../effects/pool.md). Header: [`sh4der_pool.h`](../../include/sh4der_pool.h).

1. At load, compile two untextured translucent headers. One is additive, for light. The other is blended, for shadow. Both have depth test on, depth write off, and no culling.
2. Each frame, in the translucent list after the road, send a disc for each lamp near the camera and a wedge for each headlight. Test each triangle with `sh4der_tri_area_ok` before you send it.
3. Fade lamps with distance. Once per frame, call `sh4der_pool_reach_make` with `SH4DER_POOL_REACH` 60.0 and `SH4DER_POOL_FADE_W` 10.0. Then call `sh4der_pool_reach_fade` for each lamp, and skip the lamp when it returns 0. Another car's headlight uses `sh4der_pool_beam`. Your own headlights stay a plain wedge with no reach.

The demo draws one disc of 10 triangles for each lamp (radius 7.5 m, alpha 0.60 times the lamp's brightness). It draws two wedges for each headlight: a long narrow beam and a short wide spill.

### 4. Glow round the lamps [spark]

Draw each lamp's halo as one camera-facing square with `sh4der_spark_quad`. Halos are not part of the spark pool (the fixed set of 24 small quads that the spark effect keeps), so the pool's size limit does not cap them. Page: [sparks](../effects/spark.md). In the mirror pass, draw each lamp's halo at its mirrored place. To soften a light where it meets a wall, see [soft edges for light](../effects/softfade.md).

## The order of one frame

1. Copy anything you read back from the screen before a scene opens. For example, the street demo's heat haze (the shimmer over a hot road) copies a small strip of the picture, its window, into a texture, so the strip can be drawn back with a wobble.
2. Draw the mirror pass into the render target, and finish it before the screen reads it.
3. Draw the opaque street and the car body. Keep the car's screen vertices, the corners the car was just drawn with, so the reflection colour can go on a copy of each one.
4. Look up the reflection for each paint and glass vertex.
5. Open the translucent list and draw, in this order: shadow tiles, light pools and headlight beams, the reflection layer (paint added, then glass blended), then halos.
6. Draw the heat haze if you use it, then the HUD, and end the frame.

If your program waits for the graphics chip every frame, wait with `sh4der_pvrx_wait_idle()`, and end every scene with `sh4der_pvrx_scene_finish`. Turn the wait hook on with `sh4der_pvrx_wait_hook(1)` after `pvr_init`, and off with `sh4der_pvrx_wait_hook(0)` before `pvr_shutdown`. The hook wakes the program as soon as the chip has finished, instead of on the next scheduler tick. The [PVR extras page](../effects/pvrx.md) explains each call.

## What to cut first

Cut in this order, so that you lose the least picture first:

1. Heat haze, if it is on.
2. Halos.
3. Light pools.
4. The mirror target's size.
5. The mirror pass's detail and draw distance.
6. Shadow tiles, in favour of blobs.
7. The reflection itself.

## Common mistakes

- **Shadow tiles pop on and off.** A tile that is dropped the moment a car passes its distance limit looks like a pop. Give each tile a fade and keep it until it has faded out.
- **The reflection is the wrong way up, missing or empty.** A correct reflection shows the world upside down, with the horizon at the top. If the world shows upright, the mirror is missing. Check that the plane is set and that its unit normal points toward the side the camera is on. Empty means the culling in the mirror pass is the wrong way round. If the target or view call returns 0, no layer is drawn and no error shows on screen.
- **A headlight flickers or covers the car.** Lift the pool 2 to 4 cm off the road. A fan seen edge on has no area and drops out. Draw the pool after the car body.
- **The lamp reach is made for each lamp.** Make it once per frame.
- **The wet road costs extra.** It adds a grid of flat reflection lookups on the road: 35 rows and 455 vertices in all. The rows reach 14 behind the car and 20 ahead, and the one row under the car is counted too. It also adds a grit layer and a long lamp reach. Cut the lookups or the lamp range first.
- **The mirror target is the wrong width.** Without `SH4DER_PL4NAR_HAVE_RTT`, the picture stays the width you asked for, but each row takes 1,024 pixels of video memory, so the target uses four times the memory at 256 x 128. Set that macro only where `pvr_scene_begin_rtt` exists.

## Related

- [What do you want to make?](../start-here/what-do-you-want.md)
- [Demo guide](../start-here/demo-guide.md): the street driving demo.
- [Shadows hub](../shadows/README.md)
- [Frame budget](../limits/frame-budget.md) and [recommended limits](../limits/recommended-limits.md)
- [Call orders](../start-here/call-orders.md)
- [Licence and credit](../start-here/license-and-credit.md): required when you ship any of this.
