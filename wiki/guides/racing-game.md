---
title: "Racing game: a recipe for the car, its shadow and its lights"
tags: [guide, racing, game-type, recipe, effect]
updated: 2026-12-06
sources: [demo/pl4nar/src/demo.c, demo/pl4nar/README.md, include/sh4der_pool.h, include/sh4der_pl4nar.h, include/sh4der_tilecut.h, include/sh4der_spark.h, include/sh4der_softfade.h, README.md, AGENTS.md]
---
# Racing game: a recipe for the car, its shadow and its lights

**What you will learn:** how to build one racing frame with this library: a car on a road, its reflection in the paint and the wet tarmac, a shadow under the car, and street lamps and headlights. You will also learn what to turn off first when the frame is too slow, and what goes wrong.
**For:** a developer making a racing game on the Dreamcast who has never used SH4DER-PVR.

The guide follows one working example: the street driving demo in `demo/pl4nar`. How far each part has been proven is on the [maturity page](../status/maturity.md).

## What you can make

- A car whose paint and glass show the street, and a wet road that mirrors the lamps.
- A shadow under each car, as a soft blob or as a small shadow picture shaped like the car.
- Street lamps with a pool of light on the road and a glow round the bulb.
- Headlights that throw a cone of light ahead of the car.

## The effects, in the order to add them

### 1. Reflection on the paint and the road [pl4nar]

A planar reflection draws the world a second time, flipped about one flat plane (the road), into a small render target (a texture the graphics chip draws into). The car's paint and glass look that picture up, one vertex at a time. More shows at a shallow angle (a Fresnel share). Effect page: [pl4nar](../effects/pl4nar.md). Header: [`sh4der_pl4nar.h`](../../include/sh4der_pl4nar.h).

How to use it, in short (the full seven steps are "Call order: pl4nar" in [AGENTS.md](../../AGENTS.md)):

1. At load, make the target, one layer header for each blend you use, and a material for each surface kind.
2. Each frame, before the screen is drawn, build the mirrored view. If it fails, draw no layer.
3. Run the mirror pass: the world at low detail with culling reversed, and without the car.
4. Draw the opaque road and car as usual and keep the car's screen vertices.
5. Look up each paint or glass vertex and send it in the translucent list after the world.
6. At exit or on a size change, free the target.

Settings to start with, from the header:

- `SH4DER_PL4NAR_F0_PAINT` 0.06: the share of light seen head on. If the paint reads dead, raise it.
- `SH4DER_PL4NAR_GROUND_KEEP` 0.55: how much of the layer stays where the reflected ray runs into the road.
- `SH4DER_PL4NAR_REACH` 18.0: how far a body's reflected ray is followed.
- `SH4DER_PL4NAR_FOV_SCALE` 1.55 for a body, 1 for a flat surface: wider keeps more picture and costs sharpness.
- Start the target at 256 x 128 and go down if you must.

Tune in this order: the paint's `f0`, the layer's `gain`, `ground_keep`, `reach`, then the field-of-view scale. The wet road uses the `SH4DER_PL4NAR_WET_ROAD` material preset (from `sh4der_pl4nar_preset`); the demo's wet build (compiled with `PL4NAR_WET`, night only) cycles dry, damp and wet, which raises the road's reflection, streaks it toward the horizon and dims the light pools.

### 2. A shadow under the car

Two choices, from cheap to shaped:

- **Blob.** One soft dark disc under the car from [light pools](../effects/pool.md): 8 triangles, alpha 0.50 by day and 0.25 at night, lifted 2 to 4 cm off the road.
- **Shadow tile.** A small square of shadow picture for the nearest cars. The mirror pass draws the car's outline dark into a patch of the target, and a flat square on the ground multiplies the road by that patch. In the demo each tile covers 10 m (`TILE_M` in `demo/pl4nar/src/demo.c`), and a tile fades out between 40 m and 50 m so it never pops. A tile uses the same trick as route A of the sun shadow, with the car's boxes as the casters, drawn flat dark.

To keep the tile pass cheap, cut the target pass to the tiles it uses with [`sh4der_tilecut`](../effects/tilecut.md). Wait for render done after every cut pass, and cut every table the pass uses, not one of two.

For a full sun shadow on a track, see the [shadows hub](../shadows/README.md).

### 3. Lamp pools and headlights [pool]

A pool is a flat fan of triangles on the road, drawn additively so it only brightens. A lamp gets a disc. A headlight gets a wedge. Effect page: [light pools](../effects/pool.md). Header: [`sh4der_pool.h`](../../include/sh4der_pool.h).

1. At load, compile two untextured translucent headers: one additive for light, one blended for shadow (depth test on, depth write off, no culling).
2. Each frame, in the translucent list after the road, send a disc for each lamp near the camera and a wedge for each headlight. Test each triangle with `sh4der_tri_area_ok`.
3. Fade lamps by distance: call `sh4der_pool_reach_make` once a frame with `SH4DER_POOL_REACH` 60.0 and `SH4DER_POOL_FADE_W` 10.0, then `sh4der_pool_reach_fade` for each lamp, and skip the lamp when it returns 0. Another car's headlight uses `sh4der_pool_beam`. Your own headlights stay a plain wedge with no reach.

The demo draws one disc of 10 triangles for each lamp (radius 7.5 m, alpha 0.60 times the lamp's brightness) and two wedges for each headlight (a long narrow beam and a short wide spill).

### 4. Glow round the lamps [spark]

Draw each lamp's halo as one camera-facing square with `sh4der_spark_quad`. Halos are not part of the spark pool, so the pool's limit does not cap them. Page: [sparks](../effects/spark.md). In the mirror pass, draw each lamp's halo at its mirrored place. To soften a light where it meets a wall, see [soft edges for light](../effects/softfade.md).

## The order of one frame

1. Copy anything you read back from the screen (for example the heat window) before a scene opens.
2. Draw the mirror pass into the render target, and finish it before the screen reads it.
3. Draw the opaque street and the car body; keep the car's screen vertices.
4. Look up each paint and glass vertex.
5. Open the translucent list: shadow tiles, light pools and headlight beams, the reflection layer (paint added, then glass blended), then halos.
6. Draw the heat haze if you use it, then the HUD, and end the frame.

If your program waits for the graphics chip every frame, follow the wait rules in [AGENTS.md](../../AGENTS.md) ("Waiting for the PVR").

## What to cut first

Least picture lost first:

1. Heat haze, if it is on.
2. Halos.
3. Light pools.
4. The mirror target's size.
5. The mirror pass's detail and draw distance.
6. Shadow tiles, in favour of blobs.
7. The reflection itself.

## Common mistakes

- **Shadow tiles pop on and off.** A tile that is dropped the frame a car passes its limit looks like a pop. Give each tile a fade and keep it until it has faded.
- **The reflection is upside down, missing or empty.** Upright means the mirror is missing: check that the plane is set, and that its unit normal points toward the side the camera is on. Empty means the culling in the mirror pass is the wrong way round. A 0 from the target or view call means no layer is drawn, with no error on screen.
- **A headlight flickers or covers the car.** Lift the pool 2 to 4 cm. A fan seen edge on has no area and drops out. Draw the pool after the car body.
- **A lamp's reach is made once for each lamp.** Make it once a frame.
- **The wet road's extra work.** It adds a grid of flat lookups (35 rows, 455 vertices with the car's), a grit layer and long lamp reach. Cut the lookups or the lamp range first.
- **The mirror target is the wrong width.** Without `SH4DER_PL4NAR_HAVE_RTT` the library's target is 1,024 pixels wide. Set it only where `pvr_scene_begin_rtt` exists.

## Related

- [What do you want to make?](../start-here/what-do-you-want.md)
- [Demo guide](../start-here/demo-guide.md): the street driving demo.
- [Shadows hub](../shadows/README.md)
- [Frame budget](../limits/frame-budget.md) and [recommended limits](../limits/recommended-limits.md)
- [Call orders](../start-here/call-orders.md)
- [Licence and credit](../start-here/license-and-credit.md): required when you ship any of this.
