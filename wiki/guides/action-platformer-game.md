---
title: "Third-person action and platformer: a recipe for the hero, the world and the glow"
tags: [guide, action, platformer, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_pool.h, include/sh4der_guard.h, include/sh4der_frame.h, include/sh4der_glow.h, include/sh4der_shafts.h, include/sh4der_look.h, include/sh4der_aobake.h, include/sh4der_spark.h, include/sh4der_psm.h, include/sh4der_bloom.h, include/sh4der_blade.h, include/sh4der_holo.h, include/sh4der_motes.h, include/sh4der_rise.h, include/sh4der_uvwarp.h, include/sh4der_sss.h, include/sh4der_trail.h, include/sh4der_taa.h, include/sh4der_pvrx.h, README.md, AGENTS.md]
---
# Third-person action and platformer: a recipe for the hero, the world and the glow

**What you will learn:** how to build one frame of a third-person action or platformer game: a hero with a shadow, glowing items, and rooms with corner shading. You will also learn what to cut first and what goes wrong.
**For:** a developer making a game like this on the Dreamcast who has never used SH4DER-PVR.

Your hero is a skinned body: a mesh that bends over a set of bones. He is opaque and needs a shadow. Glowing items, animals, plants and water sit beside him. The camera follows him, so the picture changes every frame. Rooms and ruins stay still, so their corner shading can be worked out once, when the level loads. Where each part stands is on the [maturity page](../status/maturity.md).

## What you can make

- A soft shadow under the hero, or a real sun shadow with his shape.
- A glowing sword or power rod, with a glow round its tip.
- A crystal or spirit with a breathing light inside.
- Flags and force fields that ripple, leaves and ears that glow with the sun behind.
- Pollen, dust, lanterns that lift off and settle as stars, sun shapes through trees.

## The effects, in the order to add them

Each effect has its own page. The tables list settings with their exact macro names and default values; they are start values you can change.

### 1. A shadow under the hero [pool]

The simplest shadow is a dark blob: a disc of 8 triangles from [light pools](../effects/pool.md), with colour 0 and alpha 0.50 by day or 0.25 at night. Lift its centre 2 to 4 cm above the ground. That figure is for a world at car scale, so scale it to your own world's units. To draw it:

1. At load, make one untextured translucent polygon header: source-alpha blending, depth test on, depth write off, no culling.
2. Each frame, after the ground, call `sh4der_pool_disc` with the centre under his feet.
3. Transform the triangle fan with your own matrix.
4. Test each triangle with `sh4der_tri_area_ok`, then send it.

### 2. Baked corner shading [aobake]

Shading in room corners, worked out once when the level loads. Page: [baked corner shading](../effects/aobake.md).

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_AOBAKE_RAYS` | 64 | Rays sent from each point. More is smoother and slower. |
| `SH4DER_AOBAKE_REACH` | 3.0f | Metres a ray searches for something blocking it. A hit beyond this counts as open. |
| `SH4DER_AOBAKE_PUSH` | 0.02f | Metres a ray starts off its surface, so it does not hit the surface it leaves. |

### 3. Glowing items

- [Glowing tubes](../effects/blade.md) for a sword or rod. Give each blade its own phase: a number you add to its tick, which sets where in the cycle that blade starts.
- [Mesh bloom](../effects/bloom.md) puts a glow round the tip of the blade without reading the frame.
- [Inner light](../effects/holo.md) is a breathing glow inside a crystal or spirit. Its brightness follows the breath: a number from 0 (breath out) to 1 (breath in), read from the body's own motion in the pose it is skinned with (the mesh bent over its bones). The light brightens as the breath goes in and dims as it goes out.

The glowing tubes count time in ticks. A tick is one step of a counter that goes up 30 times a second, so 192 ticks is 6.4 seconds ([glossary](../glossary.md)).

| Effect | Setting | Value | What it does |
|---|---|---|---|
| Glowing tubes | `SH4DER_BLADE_PERIOD` | 192 | Ticks in one full cycle of the effect. |
| Glowing tubes | `SH4DER_BLADE_PULSES` | 2 | Glow pulses in one period. |
| Mesh bloom | `SH4DER_BLOOM_TIP` | 0.90f | Brightness of the glow ribbon at the blade tip. |
| Mesh bloom | `SH4DER_BLOOM_DISC_RADIUS` | 0.14f | Radius of the glow disc at the tip. |
| Inner light | `SH4DER_HOLO_BASE` | 0.60f | Core strength when the breath is out. It is never off. |
| Inner light | `SH4DER_HOLO_AMP` | 0.40f | Core strength added when the breath is in. |
| Inner light | `SH4DER_HOLO_BODY` | 0.62f | Vertex brightness away from the core. Make the texture 1 divided by this brighter: multiply its brightness by about 1.6 (1 / 0.62). |

### 4. Surfaces that move or glow

- [Texture ripple](../effects/uvwarp.md) for a flag or force field. Fade its `weight` to 0 at both ends of the cloth. The weight is a number from 0 to 1 that you set for each vertex (each corner point of the mesh): at 0 the vertex stays put, and at 1 it takes the full push from the table.
- [Light through thin parts](../effects/sss.md) makes leaves and ears glow with the sun behind. Pass the `visibility` argument, a number from 0 to 1 for how much of the light reaches the surface, so that leaves in shade do not glow. Leaf starting values are in the table at [light through thin parts](../effects/sss.md#starting-values-per-material).

### 5. Air and small lights

| Effect | Setting | Value | What it does |
|---|---|---|---|
| [Specks](../effects/motes.md) | `max_draw` | 96 | How many of the brightest specks are drawn. Drawn in the punch-through list after the world. |
| [Specks](../effects/motes.md) | `SH4DER_MOTES_DRAW_MAX` | 128 | The most `max_draw` can be. |
| [Rising lights](../effects/rise.md) | `SH4DER_RISE_TWINKLE_IN` | 1.0f | Seconds over which the twinkle fades in after a light arrives. The twinkle starts at once and reaches full strength over this time, so the brightness does not jump. |
| [Sparks](../effects/spark.md), for hit sparks and halos around lights | `SH4DER_SPARK_MAX` | 24 | How many quads the pool holds at once. |

### 6. A real sun shadow

To cast the hero's own shape on the ground, use the sun shadow map (a picture taken from the light's side). It has two routes, and you choose one from the [shadows hub](../shadows/README.md). In route A the graphics chip draws the shadow map. Route A cannot make a model shadow itself. In route B the program draws the map in its own memory and checks each vertex of the surfaces that receive the shadow against it, so a model can shadow itself. The [glossary](../glossary.md) defines both routes. Page: [sun shadow map](../effects/psm.md). The two bias settings stop a surface from shadowing itself by mistake.

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_PSM_BIAS_A` | 0.02f | The fixed part of the bias, in metres. |
| `SH4DER_PSM_BIAS_B` | 1.5f | The part of the bias that scales with the shadow map's texel size, in texels. |

### 7. Screen looks

- [Exposure and grade](../effects/look.md). Keep the gain between 0.4 and 2.0.
- [Screen bloom](../effects/glow.md). Never draw the darkening layer without the bloom. The darkening layer darkens the frame by the brightness the bloom adds, so the scene's average brightness stays the same. Without the bloom, that average drops.
- [Dark shafts](../effects/shafts.md) for sun shapes through trees.

| Effect | Setting | Value | What it does |
|---|---|---|---|
| Exposure and grade | `SH4DER_LOOK_GAIN_HI` | 1.5f | The highest gain laid over the frame. |
| Exposure and grade | `SH4DER_LOOK_LIGHT_S` | 2.0f | Seconds to adapt 95 % of the way when the scene gets brighter. |
| Exposure and grade | `SH4DER_LOOK_DARK_S` | 6.0f | Seconds to adapt 95 % of the way when the scene gets darker. |
| Screen bloom | `SH4DER_GLOW_THRESHOLD` | 0.62f | Brightness (0 to 1) where the glow starts. |
| Screen bloom | `SH4DER_GLOW_POWER` | 2 | A whole number from 1 to 3. Higher keeps only the brightest parts glowing. |
| Screen bloom | `SH4DER_GLOW_STRENGTH` | 0.45f | How strong the glow is at full bloom, from 0 to 1. |
| Dark shafts | `SH4DER_SHAFTS_NEAR` | 0.25f | Distance from the light on screen, in screen heights, within which the shafts are at full strength. |
| Dark shafts | `SH4DER_SHAFTS_FAR` | 0.9f | From this distance the shafts are gone. |

[Motion blur](../effects/trail.md) and [smooth edges over time](../effects/taa.md) blend whole-screen layers of earlier frames, so use them only where the frame has time for the extra full-screen layers (see [frame budget](../limits/frame-budget.md)).

## The order of one frame

The frame read is the program reading the finished picture back from the screen, as a grid of sample points rather than every pixel. The exposure (the automatic brightness adjustment) and the screen bloom both start from it.

1. Read last frame's picture. The exposure, the screen bloom and the dark shafts all start from it.
2. Do the per-frame maths: the `prepare` calls for the blade and the inner light, the light direction for light through thin parts, and the calls for pools, sparks, specks and rising lights.
3. If you use a shadow render target, draw it and let it finish before the screen scene starts.
4. Opaque ground, props, then the hero. His skinning (bending the mesh over its bones) runs on the SH-4 processor before the vertices are sent.
5. Specks, if you use the masked kind, in the punch-through list.
6. Translucent list, after the world: blob shadow, light pools, the glowing tubes and their mesh bloom, sparks, rising lights.
7. Dark shafts, then the exposure and grade layers, then the screen bloom, all under the HUD.
8. The HUD. Anything that must not glow stays under the screen bloom's brightness threshold, or is drawn after the screen bloom.
9. `sh4der_frame_stamp_draw` last. The frame stamp is a small marked block in the top left corner that tells the frame read which frame it found. Then call `sh4der_frame_read`. Then take the exposure gain (the brightening the exposure laid over the frame) and the screen bloom's own light off the read, with `sh4der_frame_degain` and `sh4der_glow_unfeed`. Otherwise the glow feeds on itself.

## What to cut first

1. The screen bloom's ray copies (`SH4DER_GLOW_RAYS`, 4 by default: the number of scaled copies of the picture drawn about the sun).
2. Fewer specks: lower `max_draw`.
3. Shafts off.
4. The extra detail layer on the hero, if you have one.
5. The shadow render target: go back to simple blobs.
6. The grade layers.
7. The screen bloom.
8. Shorten the pool reach (`SH4DER_POOL_REACH`, the distance within which a lamp's pool is drawn).

## Common mistakes

- **Drawing a pool before the ground, or writing depth from it.**
- **Making the pool reach separately for each lamp.** The pool reach is the fade-by-distance setting that every lamp shares. Call `sh4der_pool_reach_make` once per frame, not once for each lamp.
- **Piling many translucent quads into one screen tile.** Spread them out.
- **An unaligned 4-byte write.** It stops a console. Also, a triangle with no screen area draws bright lines.
- **Baking inside a frame.** Bake when the level loads.
- **A plain sleeping wait every frame, with the wait hook off.** A sleeping wait lets the program sleep until the graphics chip has finished the picture, instead of checking again and again. The plain wait wakes only at the system's next scheduler tick, so the program can sit idle for a while after the picture is already done. Turn the library's wait hook on after `pvr_init` with `sh4der_pvrx_wait_hook(1)`, and wait with `sh4der_pvrx_wait_idle()`. Then the same sleeping wait wakes at once. End every scene with `sh4der_pvrx_scene_finish`. The full rules are on [PVR extras [pvrx]](../effects/pvrx.md).
- **An emulator reads the frame as black.** Judge the frame read on a console.

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md), [call orders](../start-here/call-orders.md), [effect index](../effects/README.md)
- Genre guides: [light and glow](../start-here/genre-light-and-glow.md), [surfaces](../start-here/genre-surfaces-and-materials.md), [shadows](../start-here/genre-shadows.md), [camera](../start-here/genre-camera-and-screen.md).
- [Frame budget](../limits/frame-budget.md), [budgets](../limits/budgets.md), [recommended limits](../limits/recommended-limits.md)
- [Licence and credit](../start-here/license-and-credit.md): required when you ship any of this.
