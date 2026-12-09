---
title: "Genre guide: water and weather"
tags: [start, guide, effect, water, mist, motes, rise, cloudvolume, deform, blobs, ripple]
updated: 2026-12-07
sources: [include/sh4der_water.h, include/sh4der_mist.h, include/sh4der_motes.h, include/sh4der_fxbase.h, include/sh4der_emit.h, include/sh4der_splash.h, include/sh4der_puddle.h, include/sh4der_rise.h, include/sh4der_cloudvolume.h, include/sh4der_deform.h, include/sh4der_blobs.h, wiki/effects/blobs.md, include/sh4der_ripple.h, wiki/effects/ripple.md, README.md, AGENTS.md, demo/OCEAN.md, wiki/effects/water.md, wiki/effects/mist.md, wiki/effects/motes.md, wiki/effects/fxbase.md, wiki/effects/emit.md, wiki/effects/splash.md, wiki/effects/puddle.md, wiki/effects/rise.md, wiki/effects/cloudvolume.md, wiki/effects/deform.md]
---
# Genre guide: water and weather

**What you will learn:** which water and weather effect to use, what it looks like, and how to start it.
**For:** a programmer adding a sea, fog, drifting specks, rain, rising lights, clouds or footprints to a Dreamcast game built on SH4DER-PVR.

This genre makes the air and the ground look alive. Terms such as PVR and video memory are in the [glossary](../glossary.md). The values below are starting points to tune by eye.

## What you can make

You can make a sea or lake with rolling waves and light that shows through the crests. You can make a fog bank with a shape that a figure can walk into. You can make dust, embers or snow that drifts through the air without storing anything for each speck, and rain with splashes and puddles. You can make lanterns that lift off and settle as stars. You can make a cloud deck to fly through, and footprints that stay in snow or close up in mud. You can make lava or slime whose blobs run together and pull apart, and rings that run out across water where rain lands. The sunset sea demo, the short film and the cloud deck demo show these effects (see the [demo guide](demo-guide.md)).

## The effects

### Water waves [water]

**What it looks like:** a sea or lake of rolling waves, with ripples, a sky reflection, and light showing through the crests.
**Use it when:** you need a wave surface shaded per vertex, for a sea, a lake or a puddle.
**How to use it:** the header holds the wave sums, the ripple normals, Fresnel, the reflected direction and the crest light. Set `footprint` to your vertex spacing, or to 0 to turn the fade off: a wave fades from full strength at 6 footprints to nothing at 2. The sunset sea demo (`demo/ocean.c`, `demo/OCEAN.md`) is the program to follow. A program that calls the library is called a client, and this one is a client. Its PERFORMANT preset turns the soft character shadows off and uses a smaller mesh.
**Read more:** [header](../../include/sh4der_water.h), [effect page](../effects/water.md). There is no water tuning table in the README.

### Mist bank [mist]

**What it looks like:** a low fog bank with a shape: upright see-through sheets stacked one behind another, each with a soft top and slow drifting noise.
**Use it when:** fog must have a place and a shape, such as mist on a street or steam over water.
**How to use it:** make a 64 x 64 16-bit noise texture, then build and send the sheets. You project and submit the triangles yourself.
**Starting settings:** `SH4DER_MIST_SLICES` 12 (the sheet count; use fewer, or keep the bank low and partial), `SH4DER_MIST_OPACITY` 0.7 (the share of light the whole bank stops) and `SH4DER_MIST_FEATHER` 2.0 (metres of soft top).
**Read more:** [header](../../include/sh4der_mist.h), [effect page](../effects/mist.md).

### Drifting specks [motes]

**What it looks like:** a steady field of small round dots (dust, embers, pollen, ash) that are born, drift, fall, fade and are born again.
**Use it when:** you want life in the air round a player or a light, without storing anything for each speck.
**How to use it:** the steps are under "Try this first" below.
**Starting settings:** `max_draw` is 96 in the default parameters, inside `SH4DER_MOTES_DRAW_MAX` 128. `flat_px` is 3.0: specks this wide or less may use the untextured opaque draw. Spread the specks over the screen rather than stacking them.
**Read more:** [header](../../include/sh4der_motes.h), [effect page](../effects/motes.md).

### Effect world and emitter [fxbase, emit]

**What it looks like:** rain, drizzle, snow, ash, falling sparks or rising embers filling the air all round the player, starting softly at the edge of an area, leaning and drifting with your game's wind, thicker in a gust.
**Use it when:** the particles belong to a place (a rainy yard, a snowy street, a burning street), not to one source. The effect falls inside wet boxes, which are box-shaped areas of the world, and a dry box, another box-shaped area, takes it away. A dry box keeps the particles out of rooms.
**How to use it:** make one `sh4der_fxworld_t` for the scene with its wet and dry boxes, set the camera with `sh4der_fx_camera`, give the wind once a step with `sh4der_fx_wind`, step it, then draw an emitter on it. Start from a preset: `SH4DER_EMIT_RAIN`, `_DRIZZLE`, `_SNOW`, `_ASH`, `_SPARKS` or `_EMBERS`.
**Starting settings:** `SH4DER_FX_FEATHER` 4.0 m (the soft edge of an area), `SH4DER_FX_REACH` 12.0 m and `SH4DER_FX_PER_CELL` 12 (how far out and how thick), and `SH4DER_EMIT_MAX_DRAW` 384 (the most particles a draw sends).
**Read more:** [effect world header](../../include/sh4der_fxbase.h) and [page](../effects/fxbase.md); [emitter header](../../include/sh4der_emit.h) and [page](../effects/emit.md). The weather demo `demo/weather/` shows them together.

### Rain splashes [splash]

**What it looks like:** little crowns of water jumping up for a moment where the rain lands, thick on the ground round the player.
**Use it when:** you have rain from the emitter and the ground looks dry under it.
**How to use it:** set the emitter's contacts to SPLASH. The contacts are what each drop leaves behind where it lands on the ground. The splash record (the struct that keeps the splash state) draws the crowns from a small atlas (a picture that holds several small shapes) made at setup.
**Starting settings:** `SH4DER_SPLASH_REACH` 6.0 m, `SH4DER_SPLASH_LIFE` 0.2 s and `SH4DER_SPLASH_MAX_DRAW` 64. If the ground looks too busy, lower the `extra` field of the splash record first. It is the share, from 0 to 1, of the extra splashes: those placed on the ground at random spots, with no drop behind them. At 0 only the splashes of drops that were drawn are shown.
**Read more:** [header](../../include/sh4der_splash.h), [effect page](../effects/splash.md).

### Puddles [puddle]

**What it looks like:** dark wet patches on the ground that spread while it rains and shrink after it stops, with small rings where drops land in them.
**Use it when:** you have rain or drizzle from the emitter and want the ground to get wet over time.
**How to use it:** call `sh4der_puddle_step` each frame with the rain, so the wetness moves. The wetness is a level kept in the puddle record (the struct that keeps the puddle's state). A puddle whose record has never been stepped stays dry, and draws nothing.
**Starting settings:** `SH4DER_PUDDLE_FILL_S` 60 s to fill and `SH4DER_PUDDLE_DRY_S` 180 s to dry. `SH4DER_PUDDLE_REACH` 10.0 m, `SH4DER_PUDDLE_MAX_DRAW` 32 and `SH4DER_PUDDLE_RING_MAX` 32. Lower the share (`sh4der_puddle_shape` sets it; 0.25 by default) for a drier street. The share is the fraction of the ground's squares that hold a puddle.
**Read more:** [header](../../include/sh4der_puddle.h), [effect page](../effects/puddle.md).

### Rising lights [rise]

**What it looks like:** points of light that sit still, lift off one after another, drift up with a small sway, shrink and cool, then settle as twinkling stars.
**Use it when:** you want lanterns, candles or fireflies that leave their place and become stars.
**How to use it:** nothing is stored for each light: every value comes from the light's number, the time and a seed. `SH4DER_RISE_TWINKLE_IN` 1.0 is the seconds over which the twinkle fades in after arrival. Spread the lights over the screen.
**Read more:** [header](../../include/sh4der_rise.h), [effect page](../effects/rise.md).

### Cloud deck [cloudvolume]

**What it looks like:** a sunlit cumulus layer you fly over and into. Moving noise carves its edges, and it is drawn as one filtered quad over the sky.
**Use it when:** you want clouds to fly through, and the processor can run a ray march (tracing light rays step by step through the cloud) each frame.
**How to use it:** the march runs on the CPU, so tune the step count first. `SH4DER_CLOUDVOLUME_STEPS` 16 is the default and `SH4DER_CLOUDVOLUME_MAX_STEPS` 64 is the most steps one ray may take. `make cloudvolume` builds the demo `demo/cloudvolume.c`.
**Read more:** [header](../../include/sh4der_cloudvolume.h), [effect page](../effects/cloudvolume.md).

### Dented ground [deform]

**What it looks like:** snow or mud that keeps the dent of a foot or a wheel, with a raised rim. Footprint decals (flat pictures laid on the ground) add crisp prints on a coarse mesh.
**Use it when:** a character or vehicle crosses ground you already draw, and the marks must stay (snow) or close up (mud).
**How to use it:** the grid sits under your ground mesh. Feet and wheels stamp it, and you read the height under each ground vertex. The effect draws nothing itself. For snow, set the struct field `refill` to 0 so dents stay; for mud, set it above 0 so they close over a few steps a second.
**Starting settings:** `SH4DER_DEFORM_CELL` 0.25 metres a cell, so the default 160 x 160 window covers 40 m.
**Read more:** [header](../../include/sh4der_deform.h), [effect page](../effects/deform.md).

### Metaballs [blobs]

**What it looks like:** soft blobs of a liquid that run together where they meet and pull apart again: lava, slime, ink, mercury, a lava lamp.
**Use it when:** a liquid's edge must join and split as it moves, with no extra geometry and no work a pixel on the SH-4.
**How to use it:** each blob is one quad with a soft round texture, added into a render target, so where blobs overlap their glows add up. The chip writes the target with one alpha bit that says whether the sum is over a level, so two blobs close together pass it in the gap between them and join. Draw the target on screen blended by that bit. A second target cut at a lower level, drawn under the first in a darker colour, gives a rim. The calls in order are on [the effect page](../effects/blobs.md).
**Try this first:** a 64 x 64 blob texture (`SH4DER_BLOBS_TEX` 64) in palette bank 1 (`SH4DER_BLOBS_BANK` 1) with the smooth curve, a 256 x 256 render target, each blob's strength `SH4DER_BLOBS_STRENGTH` 160, the threshold `SH4DER_BLOBS_THRESHOLD` 128, and `SH4DER_BLOBS_RIM` 96 for the rim.
**Pitfalls:** the threshold is the chip's write setting, not the target's: set it with the PVR idle just before the scene's finish, and put it back after that render, or the next picture is written wrong. The palette format is the whole chip's: every palette texture in the frame must read ARGB8888.
**Read more:** [header](../../include/sh4der_blobs.h), [effect page](../effects/blobs.md).

### Light rings [ripple]

**What it looks like:** rings of light that run out across water or ice and fade: rain on a pond, a stone dropped in, a sonar ping. Or a turning spiral, scrolling bars, or two sets of rings with still lines where they cancel.
**Use it when:** many sets of rings must move every frame, each at its own age, with no texture written and no work per pixel on the SH-4.
**How to use it:** make one texture at load that stores each texel's place in a wave (for rings, its distance from the middle). Each set of rings is a disc on the surface with that texture, and one number per disc, worked out from its age, says where the crests are; the PVR draws the waves. The disc's vertex alpha is a band that travels out and fades, so the waves show only inside it. The calls in order are on [the effect page](../effects/ripple.md).
**Try this first:** a 128 x 128 ring texture (`SH4DER_RIPPLE_TEX` 128) with a wave every 16 texels (`SH4DER_RIPPLE_WAVE` 16), contrast `SH4DER_RIPPLE_CONTRAST` 0.5, discs of `SH4DER_RIPPLE_SECTORS` 16 by `SH4DER_RIPPLE_BANDS` 6 cells, a band `SH4DER_RIPPLE_WIDTH` 0.25 of the radius wide, and waves at 3 per second.
**Pitfalls:** keep the texture twiddled: filtered bilinear, a bump texture that is not twiddled hangs the render. Give every vertex of a disc the same number, because the PVR takes it from one vertex.
**Read more:** [header](../../include/sh4der_ripple.h), [effect page](../effects/ripple.md).

## Which to pick

- A sea or lake: water waves. Fog with a shape: mist bank.
- A little life in the air near one spot: drifting specks. Weather that fills a whole place: effect world and emitter, with splashes and puddles on the ground.
- Lanterns or fireflies: rising lights. Clouds to fly through: cloud deck.
- Marks that stay on the ground: dented ground.
- A liquid whose blobs join and part: metaballs.
- Rings that run out where rain lands, or a scan ring: light rings.

## Pitfalls

- Many see-through quads stacked in one place are expensive. Spread specks, lights and sprays out. See [When it is too slow](too-slow.md).
- Square dots instead of round ones mean the specks' mask texture did not load.
- A puddle that never appears means `sh4der_puddle_step` was never called for its record, so it stayed dry.

## Try this first

Start with the drifting specks [motes]: they need no state for each speck and a small mask. The steps follow the header's per-frame order. The shape all call orders share is in [call orders](call-orders.md).

1. Add `sh4der_motes.h` and `src/sh4der_motes.c` to the build with KallistiOS and SH4ZAM (the maths library), as [setup](setup.md) says. Credit the library as [licence and credit](license-and-credit.md) asks.
2. At load, `sh4der_motes_params_default` fills the parameters; check `sh4der_motes_params_valid` returns 1. Set one emitter: an `anchor` (its place in the world, where its specks are born) near the player, and a `seed` (a number that makes its specks differ from another emitter's).
3. At load, `sh4der_motes_mask_make` fills 256 values for a 16 x 16 round mask. Load them into video memory as a 16-bit texture in the PVR's own pixel order (twiddled, see the [glossary](../glossary.md)), with one bit of alpha and five bits for each colour (ARGB1555), then call `sh4der_motes_init_masked`. It returns 1 when the header passes.
4. Each frame, fill two small records. The view record holds the camera's three axes (right, up and forward, each a direction in the world), its eye position, the near plane (anything closer to the eye than this is not drawn) and the focal length in pixels (the larger it is, the more the picture zooms in). The screen record holds the centre of the picture and its vertical focal length in pixels. Then call `sh4der_motes_collect` with the parameters, the emitters and how many there are, the time in seconds, the view, the screen and an array of `SH4DER_MOTES_DRAW_MAX` entries. It returns how many sprites it kept.
5. Inside an open punch-through list, after the world, call `sh4der_motes_draw_masked(draw, n, 1, &view, &screen)`. The `1` sends the flat specks too.
6. You should see round dots that drift, fall, and fade in and out with no sudden pops.

How mature each part is, is on the [maturity page](../features.md).

## Related

- [What do you want to make?](what-do-you-want.md)
- [Effect index](../effects/README.md)
- [Recommended limits](../limits/recommended-limits.md)
- [Glossary](../glossary.md)
- [Licence and credit](license-and-credit.md)
- [Demo guide](demo-guide.md)
- [Scenes](../limits/scenes.md)
