---
title: "Genre guide: light and glow"
tags: [start, guide, effect, light]
updated: 2026-12-07
sources: [include/sh4der_blade.h, include/sh4der_bloom.h, include/sh4der_glow.h, include/sh4der_torch.h, include/sh4der_pool.h, include/sh4der_shafts.h, include/sh4der_spark.h, include/sh4der_bolt.h, include/sh4der_bumplit.h, README.md, AGENTS.md, wiki/effects/blade.md, wiki/effects/bloom.md, wiki/effects/glow.md, wiki/effects/torch.md, wiki/effects/pool.md, wiki/effects/shafts.md, wiki/effects/spark.md, wiki/effects/bolt.md, wiki/effects/bumplit.md, wiki/effects/frame.md, include/sh4der_clampblend.h, wiki/effects/clampblend.md, include/sh4der_modbox.h, wiki/effects/modbox.md, include/sh4der_fogcurve.h, wiki/effects/fogcurve.md]
---
# Genre guide: light and glow

**What you will learn:** which light and glow effect fits a picture, what each one does, and how to start it.
**For:** a programmer adding light, glow, sparks or lightning to a Dreamcast game that uses SH4DER-PVR.

This page covers thirteen effects. The [glossary](../glossary.md) explains the PVR (the graphics chip) and other terms. *Additive* blending adds a colour to the picture under it. *Alpha* is see-through: 0 is clear and 1 is solid. A *vertex colour* is a colour stored at each corner of a triangle.

## What you can make

You can make a glowing blade, a lamp that lights the ground under it, and a sun that bleeds glow into the picture. You can make a flashlight that lights one circle in a dark corridor, and muzzle flashes, tracers, sparks and lightning. You can light the faces of a whole yard of crates or blocks under a fixed sun with no light worked out on the SH-4. Screen bloom and dark shafts read the finished picture back first, through the [frame read](../effects/frame.md). The others draw only their own shapes.

## The effects

### Glowing tubes [blade]

**What it looks like:** bright streaks circle inside a flat, see-through blade, and a dark knot moves along it.
**What it does:** it works out a brightness for each vertex of the blade's model, and you draw the model additively with that colour.
**How to use it:** pick the vertices of the material groups that should glow (a group is the set of vertices that share one material), in the effect's own space with x running along the blade. Call `sh4der_blade_prepare` once per blade per frame, then `sh4der_blade_argb` for each group. The steps are in AGENTS.md under "Call order: blade".
**Read more:** [header](../../include/sh4der_blade.h), [effect page](../effects/blade.md). Defaults are in the README "Blade tuning" table.

### Mesh bloom [bloom]

**What it looks like:** a soft, feathered glow sits on a blade's tip, or a round glow with rings sits round a lamp or a sun.
**What it does:** it works out a brightness for each corner of the shape (a vertex level) for a feathered ribbon and disc, or for rings that each have their own level. It does not read the picture on the screen. You draw the vertices with your own list and blend.
**How to use it:** call `sh4der_bloom_blade` for a blade, or `sh4der_bloom_rings` with `sh4der_bloom_rings_tris` for a round glow.
**Read more:** [header](../../include/sh4der_bloom.h), [effect page](../effects/bloom.md).

### Screen bloom [glow]

**What it looks like:** bright parts of the picture spill a soft halo over what is round them, and the sun can throw streaks of light.
**What it does:** it reads a small bright map of the frame, so the dark parts stop glowing and the bright parts keep their glow. Then it draws a halo, a darken layer (it dims the picture by just enough to take back the light the glow adds, so the scene's average brightness stays the same) and optional rays.
**How to use it:** read the frame, draw the glow layers after the world, and never draw the darken without the bloom.
**Starting settings:** `SH4DER_GLOW_THRESHOLD` 0.62, `SH4DER_GLOW_POWER` 2, `SH4DER_GLOW_STRENGTH` 0.45, `SH4DER_GLOW_RADIUS` 0.5 and `SH4DER_GLOW_DARKEN_MAX` 0.25. If mid-bright walls glow too much, raise the threshold (`SH4DER_GLOW_THRESHOLD`, the brightness from 0 to 1 where the glow starts) and try again by eye.
**Read more:** [header](../../include/sh4der_glow.h), [effect page](../effects/glow.md).

### Screen spotlight [torch]

**What it looks like:** a round patch of light with a hot centre sits on the screen, and the area outside it goes dark.
**What it does:** a radial mesh darkens outside the circle and boosts a hot core. It does not read the frame. The light switches on only in dark places: it reads the light that was baked into the level (a smoothed sample of it), not the picture on the screen.
**How to use it:** draw it over the picture each frame and give it the level's darkness.
**Starting settings:** `SH4DER_TORCH_DARK_LO` 0.30 and `SH4DER_TORCH_DARK_HI` 0.80 (keep LO under HI), `SH4DER_TORCH_RISE_S` 0.2, `SH4DER_TORCH_FALL_S` 0.8 and `SH4DER_TORCH_UMAX` 1.6. `SH4DER_TORCH_SPOKES` stays 16, because the table of directions in `src/sh4der_torch.c` has 16 entries. The spotlight is a circle made of 16 spokes (thin wedges that run from the centre out to the edge).
**Read more:** [header](../../include/sh4der_torch.h), [effect page](../effects/torch.md). The header's distances assume a world unit of about 3 metres, so scale them to yours. With 2X anti-aliasing (the chip draws the picture at twice the width, 1,280 across for a 640 picture, and the picture is halved on the way out to smooth the edges), scale the x values (the centre, the x pixel scale and the width) exactly once, or the spot sits on the right edge as an oval.

### Light pools [pool]

**What it looks like:** a soft patch of light lies on the ground, bright at its centre and gone at its rim. A dark version makes a blob shadow.
**What it does:** it makes a fan of triangles (a disc, or a wedge for a headlight) whose vertex alpha fades to nothing at the rim.
**How to use it:** the steps are in the "Try this first" section below and in AGENTS.md under "Call order: pool".
**Starting settings:** a disc of 10 triangles for a lamp, 8 for a blob shadow, and a wedge of 2 to 4 for a headlight. `SH4DER_POOL_MAX_N` 16 is the most triangles in one fan. Lift the fan 2 to 4 cm off the ground. A blob shadow uses alpha 0.50 by day and 0.25 at night.
**Read more:** [header](../../include/sh4der_pool.h), [effect page](../effects/pool.md). Limit lamps by distance, because a pool is translucent fill.

### Dark shafts of light [shafts]

**What it looks like:** dark shapes in the picture cast darker copies away from a light.
**What it does:** it reads the frame and draws copies of its dark shapes, stretched away from the light.
**How to use it:** draw it under the exposure and grade layers (the look effect) and under the glow. Clear the shade map (the small map the shafts are drawn from) once when the light leaves the view, not every frame. Keep the strength low: a strong shade reads as a second, wrong shadow.
**Read more:** [header](../../include/sh4der_shafts.h), [effect page](../effects/shafts.md).

### Sparks and tracers [spark]

**What it looks like:** short bright flashes, sparks and streaks fly out, fade and fall.
**What it does:** it keeps a pool of short-lived camera-facing quads: a billboard (a flash) and a streak (a tracer or spark).
**How to use it:** follow AGENTS.md "Call order: spark": load an atlas, call `sh4der_spark_init`, spawn on events, call `sh4der_spark_update` each frame, then `sh4der_spark_draw` in the translucent list. Give `SH4DER_SPARK_KEEP` to what must never be pushed out, such as a flash or a tracer. When the pool is full, a new quad takes the place of the plain quad (one without the KEEP mark) nearest its end. Only when no plain quad is left does a new KEEP quad take the place of the KEEP quad nearest its end. A new plain quad is dropped when every quad in the pool has KEEP.
**Starting settings:** `SH4DER_SPARK_MAX` 24, `SH4DER_SPARK_MIN_PX` 0.8 and `SH4DER_SPARK_INSET` 0.0078125 (for a 64 x 64 atlas: a thin margin at the edge of each atlas cell that the picture is not read from, so the blend stays inside the cell).
**Read more:** [header](../../include/sh4der_spark.h), [effect page](../effects/spark.md).

### Lightning [bolt]

**What it looks like:** thin, jagged strands of light branch from a root and are drawn again a few times a second.
**What it does:** it keeps the first half of each strand and draws the rest again in a new random shape, for an arc, a spark gap or a storm.
**How to use it:** call `sh4der_bolt_draw` in the translucent list. Defaults are in the README "Bolt tuning" table.
**Read more:** [header](../../include/sh4der_bolt.h), [effect page](../effects/bolt.md).

### Soft edges for light [softfade]

**What it looks like:** a glow, a pool or a beam dies softly at a wall or a plane instead of stopping in a hard line.
**Use it when:** a light sits near a flat wall or floor. Planes and rectangles only: nothing against a car, a person or a curved shape.
**How to use it:** call `sh4der_softfade_near` first, and fade only when it says 1. Then `sh4der_softfade_fit` for a four-vertex halo, or `sh4der_softfade_point`, `_levels` or `_argb` for each vertex.
**Starting settings:** `SH4DER_SOFTFADE_DIST` 0.30 (metres in front of a surface over which the light comes back to full) and `SH4DER_SOFTFADE_MAX` 8 (the most planes, and the most walls, one call takes).
**Read more:** [header](../../include/sh4der_softfade.h), [effect page](../effects/softfade.md).

### PVR lighting: a model's faces lit without the SH-4 [bumplit]

**What it looks like:** blocks, crates or rocks whose faces are lit by a fixed sun, the shadowed sides half lit. The objects turn or move under the sun, and their faces stay right.
**Use it when:** a model, or a group of models, turns or moves under a fixed light, and its lighting takes SH-4 time you want back.
**How to use it:** each face of each object gets one texel of a small direction texture, holding the face's direction. Each frame, the light is turned into each object's own frame and packed into one word, and one quad an object goes through the PVR's bump unit into a small render target. Each pixel is then one face's light, and the faces on screen are textured from their own pixel with their paint as the vertex colour. The calls in order are on [the effect page](../effects/bumplit.md).
**Starting settings:** `SH4DER_BUMPLIT_STRENGTH` 0.5 (half-Lambert: a face turned away from the light is half lit; 1 turns it black) and `SH4DER_BUMPLIT_LIFT` 0 (nothing added to the darkest level).
**Pitfalls:** keep the direction texture twiddled and point sampled: one that is not twiddled, and is filtered, hangs the render. A face that points down needs its own quad with `sh4der_bumplit_flat`.
**Read more:** [header](../../include/sh4der_bumplit.h), [effect page](../effects/bumplit.md).

### Colour clamp and screen blend [clampblend]

**What it looks like:** the whole world graded like a film print, with no pure black and no pure white; shadows that are never fully black and carry a colour (indigo for a night, red for horror); neon and lamp glows that brighten softly toward white where they overlap instead of turning into a flat white patch.
**Use it when:** a scene should have one grade on every pixel for nothing per pixel, its shadows should take a colour, or many glows overlap.
**How to use it:** compile the world's header with the clamp on, `sh4der_clampblend_hdr(&hdr, PVR_LIST_OP_POLY, 0, 0, 1)`, and the glows' with the screen blend and the clamp off, `sh4der_clampblend_hdr_named(&glow, SH4DER_CLAMPBLEND_SCREEN, 0)`. While no render runs (`sh4der_pvrx_wait_idle()` first), set the floor and the ceiling with `sh4der_clampblend_set`. Draw shadows black, blended by their alpha, under `SH4DER_CLAMPBLEND_SHADE` with the clamp on. `sh4der_clampblend_glow` makes a soft glow as two strips.
**Starting settings:** the film print, `SH4DER_CLAMPBLEND_FILM_FLOOR` `0x00141414` and `SH4DER_CLAMPBLEND_FILM_CEIL` `0xa6ebebeb` (every channel between 0.08 and 0.92; shadows at most 0.65 deep), and glows with `SH4DER_CLAMPBLEND_GLOW_SIDES` 16 corners.
**Pitfalls:** the floor and the ceiling are the whole frame's, and change only while no render runs. Keep the clamp off for a glow: the floor lifts its black rim and the whole quad shows.
**Read more:** [header](../../include/sh4der_clampblend.h), [effect page](../effects/clampblend.md).

### Modifier volumes: shadows that bend over everything [modbox]

**What it looks like:** a flat puppet's shadow, a hen, a hand or a paper dart, lying exactly over a street of steps, walls and kerbs, bending at every edge.
**Use it when:** a few flat or convex shapes should throw sharp shadows over uneven opaque ground, and the ground's polygons should not be cut or drawn twice.
**How to use it:** each puppet's flat convex pieces are pushed along the light into closed prisms that reach under the floor, and sent in the opaque modifier list. The chip marks every pixel whose surface lies inside a prism, and the ground, compiled as a receiver, draws darker there by one scale for the whole frame. The calls in order are on [the effect page](../effects/modbox.md).
**Starting settings:** `SH4DER_MODBOX_SCALE` 0.5 (a marked surface keeps half its colour) and `SH4DER_MODBOX_LIFT` 0.05 (the prism starts just off the card, so the card is not marked).
**Pitfalls:** the program's `pvr_init` must give the opaque modifier list bins, or nothing is marked. Only opaque surfaces darken, all by the same scale, and a texture in decal mode does not darken at all. Keep every prism closed, convex and wholly in front of the camera.
**Read more:** [header](../../include/sh4der_modbox.h), [effect page](../effects/modbox.md).

### Fog table curves [fogcurve]

**What it looks like:** haze that thins with distance, a sunbeam that glows far off and fades away as you fly into it, and a model that flashes white when it is hit.
**Use it when:** you want distance haze or light shafts that cost nothing per pixel, or a hit flash with no extra polygons.
**How to use it:** fill the fog table with a curve (`sh4der_fogcurve_table`) and load it (`sh4der_fogcurve_load`) while no render runs. Draw haze sheets and light shafts with `sh4der_fogcurve_sheet_hdr`, which uses fog mode 2. For a flash, `sh4der_fogcurve_flash_cxt` turns a textured context to per-vertex fog and each frame `sh4der_fogcurve_oargb` gives the flash colour.
**Starting settings:** `SH4DER_FOGCURVE_FAR` 128.0, `SH4DER_FOGCURVE_NEAR` 2.0, `SH4DER_FOGCURVE_THICK` 48.0, `SH4DER_FOGCURVE_PEAK` 0.85, and a flash of `SH4DER_FOGCURVE_FLASH_S` 0.12 seconds.
**Pitfalls:** a polygon has one fog type, so a flashing model cannot also use table fog. Keep a model's flashes under three per second (`sh4der_fogcurve_flash_ok`).
**Read more:** [header](../../include/sh4der_fogcurve.h), [effect page](../effects/fogcurve.md).

## Which to pick

- A lamp's light on the road: light pools. A halo round the lamp: mesh bloom.
- A bright sun or neon that should bleed into the picture: screen bloom. Add dark shafts for trees against a low sun.
- A flashlight in a dark corridor: screen spotlight.
- An energy blade: glowing tubes, with mesh bloom for the tip.
- Flashes and tracers: sparks. A storm or an arc: lightning.
- Many crates or blocks that turn or move under a fixed sun, lit without the SH-4: PVR lighting.
- A glow close to a wall, the floor or furniture that is cut along a hard line: [Soft Particles (Depth Fade)](../effects/depthfade.md) makes it fade out softly in front of whatever is behind it.
- A grade on the whole world, or shadows that take a colour instead of going black: colour clamp. Many neon or lamp glows that overlap: the screen blend from the same page.
- A sharp shadow from a few flat shapes over uneven ground: modifier volumes.
- A haze that thins with distance, sunbeams that fade as you fly into them, or a flash on a hit: fog table curves.

## Pitfalls

- Screen bloom and dark shafts read the finished picture. If the glow keeps brightening or the HUD glows like a lamp, see [When it looks wrong](looks-wrong.md).
- Many translucent quads stacked in one place draw the same pixels again and again. Spread them out. See [When it is too slow](too-slow.md).

## Try this first

Light pools [pool] make the simplest start, because they use no texture.

1. Include `sh4der_pool.h` and `sh4der_guard.h` (the area test). The Dreamcast build must link SH4ZAM, a separate maths library that the effects use for their square roots, sines and other sums. See [setup](setup.md).
2. At load, make two untextured translucent headers, with the depth test on, depth writes off and no culling. One blends additively (source alpha, then one) for light. The other blends source alpha with one minus source alpha, for a blob shadow.
3. Each frame, after the ground, in the translucent list: call `sh4der_pool_disc` for each lamp near the camera. Lift the centre off the ground, use two axes in the ground plane as the radii, set n (the number of triangles in the disc) to 10, and pass the lamp's colour and brightness as alpha. The output array must hold `SH4DER_POOL_MAX_N` + 2 vertices.
4. Transform the vertices with your own matrix. Send disc triangle k as 0, k + 1 and (k + 1) % n + 1. Test each triangle with `sh4der_tri_area_ok` before you send it.
5. A soft patch of colour should lie on the road under the lamp, brightest at the centre and gone at the rim. If it flickers against the ground, lift it a little more. If the edge looks hard, check that the rim alpha is 0.

How mature each part is, is on the [maturity page](../features.md).

## Related

- [What do you want to make?](what-do-you-want.md)
- [Effect index](../effects/README.md)
- [Recommended limits](../limits/recommended-limits.md)
- [Glossary](../glossary.md)
- [Licence and credit](license-and-credit.md)
- [Demo guide](demo-guide.md)
- [Call orders](call-orders.md)
