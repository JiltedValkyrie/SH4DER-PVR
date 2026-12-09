---
title: "Genre guide: camera and screen"
tags: [genre, guide, camera, screen, post, effect]
updated: 2026-12-08
sources: [README.md, AGENTS.md, include/sh4der_xray.h, wiki/effects/xray.md, include/sh4der_fakeaf.h, include/sh4der_look.h, include/sh4der_taa.h, include/sh4der_trail.h, include/sh4der_lens.h, include/sh4der_warp.h, include/sh4der_hexheat.h, include/sh4der_ca.h, include/sh4der_film.h, include/sh4der_negative.h, include/sh4der_timebase.h, include/sh4der_visor.h, include/sh4der_focus.h, include/sh4der_dofmip.h, wiki/effects/look.md, wiki/effects/taa.md, wiki/effects/trail.md, wiki/effects/lens.md, wiki/effects/warp.md, wiki/effects/hexheat.md, wiki/effects/ca.md, wiki/effects/film.md, wiki/effects/negative.md, wiki/effects/timebase.md, wiki/effects/visor.md, wiki/effects/focus.md, wiki/effects/dofmip.md, wiki/effects/frame.md, include/sh4der_curve.h, wiki/effects/curve.md]
---
# Genre guide: camera and screen

**What you will learn:** which screen effect fits the look you want, what each one does, and how to start it.
**For:** a programmer adding a camera feel or a screen look to a Dreamcast program that uses SH4DER-PVR.

These effects change the whole picture, or part of it, after the world is drawn. Most of them cover the whole screen. Reader names follow the [names page](../effects/names.md), section 0. The [glossary](../glossary.md) explains the terms.

## What you can make

A player's eyes can adjust when they walk from a dark room into sun. A boost can get a speed blur, a cutscene can get smoother edges, and a close-up can keep one face sharp. A horror scene can get dark corners and grain, and a flashback can get worn film, a tape wobble or a negative.

## The effects

Three of these work on the picture itself. [Eye Adaptation and Colour Grading](../effects/look.md) reads the picture on the screen back on a grid (the [frame read](../effects/frame.md)). [Motion Blur](../effects/trail.md) copies the front buffer, which holds the picture that is already on screen. [Colour fringe [ca]](../effects/ca.md) draws the world into a render target, which is a picture that the graphics chip can read back as a texture.

### Exposure and grade [look]

**What it looks like:** the picture brightens or darkens as an eye adapts, and colour layers tint, lift or fade it.
**Use it when:** a player walks from a dark place into bright light, or a scene needs a day, night or fade look.
**How to use it:** read the picture on the screen, take the log average of its brightness, step the eye with `sh4der_look_eye_step`, then draw the grade layers. The order is in AGENTS.md under "Call order: look" and in "Try this first" below.
**Starting settings:**

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_LOOK_GAIN_HI` | 1.5 | The upper gain. Keep the gain between 0.4 and 2.0, because the 16-bit RGB565 colour shows visible bands past that. |
| `SH4DER_LOOK_TRANSIENT` | 0.5 | The share of the gap between the scene's brightness and the eye's brightness that shows at once, so a sudden change looks over-bright or too dark. The brightness is worked on a log scale. |
| `SH4DER_LOOK_OPEN` | 0.3 | Once the eye has adapted, the share of the gap between middle grey and the eye's brightness that is kept, on a log scale, so a dark scene opens up. |
| `SH4DER_LOOK_LIGHT_S` | 2.0 | Seconds the eye takes to adapt to a brighter scene. |
| `SH4DER_LOOK_DARK_S` | 6.0 | Seconds the eye takes to adapt to a darker scene. |

While a torch is lit, skip the eye step (`sh4der_look_eye_step`), so the eye holds still. If you do not, the eye opens up against its own light, which looks like a fault.
**Read more:** [header](../../include/sh4der_look.h), [effect page](../effects/look.md).

### Smooth edges over time [taa]

**What it looks like:** jagged edges soften, because each frame is blended with the one before, shifted by a fraction of a pixel.
**Use it when:** the camera rests, as in a cutscene, a menu backdrop or a photo mode.
**Starting settings:** `SH4DER_TAA_WEIGHT_HI` 0.75 is how much of the earlier frames is kept while the camera is still. Keep that weight at 0.9 or below. `SH4DER_TAA_CUT_RAD` 0.35 is the size of a turn, in radians, that counts as a cut when it happens in one frame. After a cut, the earlier frames are thrown away.
**Read more:** [header](../../include/sh4der_taa.h), [effect page](../effects/taa.md). Its history layers, which draw last frame's picture over the new one, use the same drawing code as [motion blur](../effects/trail.md).

### Motion blur [trail]

**What it looks like:** when the camera turns, the picture smears into streaks, because the last frame is laid over this one and moved.
**Use it when:** a boost, a stun or a dizzy view needs a speed blur as the camera turns. It follows the camera's turn only; it draws no trails behind moving things.
**Starting settings:** `SH4DER_TRAIL_COPIES` 3 (how many earlier copies are laid over the picture, 2 or 3) and `SH4DER_TRAIL_SHIFT_MAX` 8 (the farthest a copy is moved, in pixels). `sh4der_trail_setup` returns the 128-byte mask, or NULL when video memory is short. With a NULL mask, `sh4der_trail_draw` and `sh4der_trail_draw_taa` draw nothing.
**Pitfall:** never use it together with [ca](../effects/ca.md): they share one stride register.
**Read more:** [header](../../include/sh4der_trail.h), [effect page](../effects/trail.md).

### Screen overlays [lens]

**What it looks like:** dark corners, moving grain, red wedges at the screen edge that show where a hit came from, and a white flash.
**Use it when:** a horror scene needs dark corners, a cutscene needs grain, or a hit needs a direction marker or a flash.
**Starting settings:** `SH4DER_LENS_VIG_SPOKES` 32 (the number of spokes in the dark-corner mesh; fewer spokes show a shading error in the corners). `SH4DER_LENS_GRAIN_AMP` 0.06 (the grain's strength, about plus or minus 3 %). `SH4DER_LENS_Z_VIG` 430.0 and `SH4DER_LENS_Z_FLASH` 960.0 are the depths of the dark corners and the flash. They keep both under a HUD drawn at depth 1000.
**Read more:** [header](../../include/sh4der_lens.h), [effect page](../effects/lens.md).

### Screen warp [warp]

**What it looks like:** the picture ripples out from a point, shimmers like heat, wobbles like water, or breaks into large square pixels.
**Use it when:** an explosion needs a shockwave, a fire needs haze, a level is underwater, or a boost needs a radial blur.
**Starting settings:** `SH4DER_WARP_SOURCES` 4 is the most warp sources at once, and `SH4DER_WARP_BLUR_COPIES` 4 is the most copies in the radial blur. `SH4DER_WARP_PIXEL_CELL` 16 is the size of a big pixel, chosen because it divides both 320 and 240. `src/sh4der_warp.c` sends the mesh through `pvr_prim` and sends the pixelate pass in runs of vertices. Leave those choices as they are.
**Read more:** [header](../../include/sh4der_warp.h), [effect page](../effects/warp.md).

### Heat haze hexagons [hexheat]

**What it looks like:** the far end of a hot view shimmers. The picture there is cut into a honeycomb of small hexagons, and a slow, smooth wave moves each hexagon's contents. At the defaults the move is up to about 2 pixels, largest at the road's far line (`SH4DER_HEXHEAT_PEAK` 0.25 of `SH4DER_HEXHEAT_S` 8.0). It is never more than 2.56 pixels (`SH4DER_HEXHEAT_OFFSET_MAX` 0.32 times `SH4DER_HEXHEAT_S` 8.0). The hexagons themselves never move from their places.
**Use it when:** a hot far view by day, such as a road's far end or a desert horizon, needs heat, and a spare part of a render target you already draw can hold it.
**How to use it:** draw the far world a second time into a 256 x 128 band of a render target you already fill, then draw the hexagons so they sample it. The street demo's glue is `demo/pl4nar/src/heat_hex.h`; it draws the effect in a build with `-DPL4NAR_HEAT_HEX`. The street demo also has its own smoother haze, `demo/pl4nar/src/heat.h`, which is not the library's.
**Starting settings:** `SH4DER_HEXHEAT_S` 8.0 (a hexagon's centre to corner, in pixels) and `SH4DER_HEXHEAT_PEAK` 0.25 (the largest move, as a share of that size; never more than 0.32). `SH4DER_HEXHEAT_WAVE_HEX` 7.0, `SH4DER_HEXHEAT_RISE_HEX` 1.5 and `SH4DER_HEXHEAT_WIND` 0.35 shape the wave. The band is `SH4DER_HEXHEAT_BAND_W` 256 by `SH4DER_HEXHEAT_BAND_H` 128.
**Pitfall:** every layer of the wave (one of the stacked waves that make up the shimmer) runs along the same line, so the shimmer shows as stripes across that line. In a driving game, the stripes stand still at one particular driving speed. Read "At one driving speed the pattern stands still" in the Pitfalls section of the effect page first. `SH4DER_HEXHEAT_DRIVE` (0.5) sets how much of the camera's travel goes into the scroll.
**Read more:** [header](../../include/sh4der_hexheat.h), [effect page](../effects/hexheat.md).

### Colour fringe [ca]

**What it looks like:** red and blue fringes sit toward the corners of the screen and none in the middle, as a cheap lens makes them.
**Use it when:** a camera or scope needs a colour fringe, or a hit or glitch look is wanted.
**Starting settings:** `SH4DER_CA_SPLIT_PX` 3.0: at strength 1, red and blue sit 3 pixels apart in the corner. The strength itself runs from 0.25 to 4.00. Use a 640 x 480 frame texture (a copy of the whole picture, kept as a texture the chip can draw) for the fringe alone. Use 320 x 240 when a blend with earlier frames runs on top of it, or when video memory is short. `SH4DER_CA_TEXTURES` 2 keeps an earlier frame for that blend.
**Pitfall:** if there is not enough video memory, setup returns 0 and the effect is off with no error. Read `short_kb`.
**Read more:** [header](../../include/sh4der_ca.h), [effect page](../effects/ca.md).

### Old film wear [film]

**What it looks like:** the brightness swings a little, scratches come and go, dust specks appear, and the picture weaves by a pixel.
**Use it when:** a flashback, a title card or an old newsreel needs the look of worn film.
**Starting settings:** `SH4DER_FILM_FLICKER_MAX` 0.04 and `SH4DER_FILM_RATE_MAX_HZ` 3.0: the brightness swings by at most 8 % from lowest to highest, at 3 Hz or slower. `SH4DER_FILM_SCRATCH_SLOTS` 3 is the number of scratches that can show at once, and `SH4DER_FILM_SPECKS_MAX` 12 is the most dust specks that one tick can have (a tick is one step of the film's clock).
**Read more:** [header](../../include/sh4der_film.h), [effect page](../effects/film.md).

### Film negatives [negative]

**What it looks like:** the picture, or a circle, a wipe or one object in it, turns into a photographic negative: fully, part way, in one colour channel, or orange like colour-negative film.
**Use it when:** a flashback, a camera flash's after-image, a hit or a vision should turn the world negative for a moment.
**How to use it:** compile `sh4der_negative_hdr` once. Each frame, in the translucent list after the scene and before the HUD, send that header and a shape whose vertex colour is `sh4der_negative_argb(look, a, tint)`. To invert one object only, send its own polygons again under a header made with `PVR_DEPTHCMP_GEQUAL`.
**Starting settings:** the look `SH4DER_NEGATIVE_FULL` over the whole screen. For colour-negative film, the look `SH4DER_NEGATIVE_MASK` with `SH4DER_NEGATIVE_ORANGE` `0xff994d`. A round shape has `SH4DER_NEGATIVE_IRIS_SIDES` 32 corners. Keep a full-screen flip under three per second.
**Read more:** [header](../../include/sh4der_negative.h), [effect page](../effects/negative.md).

### Tape wobble [timebase]

**What it looks like:** rows of the picture slide sideways by different amounts, with a hook at the top and a jump near the bottom, as a worn tape plays.
**Use it when:** a cutscene, a security monitor or a broken broadcast should look as if it plays from video tape.
**How to use it:** for each video field (half of an interlaced picture), call `sh4der_timebase_field`. Then draw the frame texture as horizontal bands with `sh4der_ca_channel_rows`, each band moved sideways by its own shift. The header's own block lists the starting values for tension, flutter and head switching.
**Credit:** the header is a port of parts of NTSCRT by Finn McKenty (MIT). Keep his notice in the header, and credit NTSCRT in your project ([licence and credit](license-and-credit.md)).
**Read more:** [header](../../include/sh4der_timebase.h), [effect page](../effects/timebase.md).

### Screen filters [visor]

**What it looks like:** the picture turns into green night vision, amber or thermal, with grain, scanlines and a vignette, and it fades in and out.
**Use it when:** goggles, a thermal scope or an old security monitor needs a device's look.
**Starting settings:** `SH4DER_VISOR_FADE_IN_S` 0.25 and `SH4DER_VISOR_FADE_OUT_S` 0.40 are the fade times in seconds. `SH4DER_VISOR_VIG_R` 280.0 is the radius of the clear disc in the middle, and `SH4DER_VISOR_VIG_FEATHER` 200.0 is how far its edge fades out, both in pixels.
**Read more:** [header](../../include/sh4der_visor.h), [effect page](../effects/visor.md).

### Fake focus blur [focus]

**What it looks like:** one band, disc or rectangle stays sharp while the rest of the picture goes soft.
**Use it when:** a dialogue close-up or a blurred backdrop needs one part sharp. It reads no depth, so the focus is a fake.
**Starting settings:** `SH4DER_FOCUS_FEATHER` 48.0 is the number of pixels over which the sharp part fades into the blur. The sizes of the sharp shapes are `SH4DER_FOCUS_DISC_R` 120.0, `SH4DER_FOCUS_BAND_H` 60.0, `SH4DER_FOCUS_RECT_W` 100.0 and `SH4DER_FOCUS_RECT_H` 80.0. The blurred texture is `SH4DER_FOCUS_TEX_W` 128 by `SH4DER_FOCUS_TEX_H` 64, and both sizes must be powers of two.
**Read more:** [header](../../include/sh4der_focus.h), [effect page](../effects/focus.md).

### Focus pull by texture blur [dofmip]

**What it looks like:** textures soften as things get nearer or farther than the focus distance. Flat colours and outlines stay sharp.
**Use it when:** a cutscene or close-up keys a focus distance and you want the blur to follow distance, with no extra pass and no video memory.
**How to use it:** call `sh4der_dofmip_prepare` once per frame. Then call `sh4der_dofmip_code` for each polygon or object, and put the code it returns into that polygon's mip bias (the setting that makes the PVR pick a blurrier mip level). `sh4der_dofmip_combine` joins this code with the sharper code that the fake anisotropic filtering effect, [fakeaf](../effects/fakeaf.md), gives a floor seen at a slant.
**Starting settings:** `SH4DER_DOFMIP_REACH` 1.0 and `SH4DER_DOFMIP_CURVE` 1.0 (a straight ramp). Give the near and the far side a strength of 1.0 to 2.0 mip levels each, and never more than `SH4DER_DOFMIP_LEVELS_MAX` 2.75.
**Read more:** [header](../../include/sh4der_dofmip.h), [effect page](../effects/dofmip.md).

### X-ray silhouettes [xray]

**What it looks like:** a model that walks behind a wall or a fence shows through it, as its skeleton or as a dark ghost of its body. In the open, the same model looks normal.
**Use it when:** a character should stay readable behind cover, or a hidden enemy should show as an outline the player can follow.
**Settings:** none. The effect has no tuning macros; its whole setup is the three compare modes below.
**Try this first:** draw the ground, a wall or fence, and then the model's hidden layers (a dark ghost of the body, then its bones) with `SH4DER_XRAY_HIDDEN`. Last, draw the body itself with `SH4DER_XRAY_SOLID`. Look at the model from in front of the wall, and then from behind it.
**How to use it:** draw everything in the opaque list, in this order:
1. Draw the scene that can cover the model: the ground, the wall or fence, and anything else in front of the model.
2. For each hidden layer, call `sh4der_xray_cxt(&cxt, SH4DER_XRAY_HIDDEN)`. That sets the depth compare to `PVR_DEPTHCMP_LESS` and turns the depth write off. The layer then draws only where the scene is nearer than the layer, which is the part hidden behind cover. Give each hidden layer one flat colour, and send the bones after the ghost so they draw over it.
3. For the model itself, call `sh4der_xray_cxt(&cxt, SH4DER_XRAY_SOLID)`. That sets `PVR_DEPTHCMP_GREATER` with the depth write on, which is the usual setting. In the open, the body is nearer than its own hidden layers, so it covers them.

**Pitfalls:** a model drawn before its hidden layers lets those layers show through its own body, because each pixel keeps the last polygon that passed the depth test. The translucent list with autosort on ignores the compare mode, so the effect does not work there.
**Read more:** [header](../../include/sh4der_xray.h), [effect page](../effects/xray.md).

### Curved world [curve]

**What it looks like:** the ground near the camera is flat, the far ground falls away, and the horizon is an arc, so the world looks like the top of a small planet.
**Use it when:** a flying or racing game, or a world map, should feel like a planet seen from low over it.
**Try this first:** `SH4DER_CURVE_RADIUS` 400 m, `SH4DER_CURVE_START` 20 m and `SH4DER_CURVE_SIDE` 1 (a round planet).
**How to use it:** once per frame `sh4der_curve_make(&c, eye, forward, radius, start, side)`, then `sh4der_curve_apply_n` over a copy of the ground's world positions before you project them. Lower anything standing on the ground by `sh4der_curve_drop` at its base, and draw the sky below the flat horizon so the gap the bend opens shows sky.
**Read more:** [header](../../include/sh4der_curve.h), [effect page](../effects/curve.md).

## Which to pick

- Exposure that follows the scene: look. A still camera that wants smooth edges: taa. A moving camera that wants a blur: trail.
- A hit or a mood: lens (corners, grain, wedges, flash), then film, tape wobble or visor for a device or an age.
- A flashback or a vision: film negatives, over the whole screen or one object.
- A shockwave, water or fire haze over the whole picture: warp. Heat on a far road: heat haze hexagons.
- One sharp part: fake focus blur. Focus that follows distance on textured surfaces: focus pull by texture blur.
- A hidden part of a model, seen through cover: X-ray silhouettes.
- Each full-screen layer takes drawing time. Pick the one or two that carry the look.

## Pitfalls

- The eye reads the picture on the screen (the frame read). That picture still carries the last frame's gain, so the exposure pulses. The exposure step takes that gain off itself, so do not call `sh4der_frame_degain` before it. Keep `sh4der_frame_degain` for readers such as the glow.
- A glow or blur with a grey cast, or a pulsing exposure: see [When it looks wrong](looks-wrong.md).

## Try this first

Start with exposure and grade [look]. The full order is in AGENTS.md under "Call order: look"; see also [call orders](call-orders.md).

1. Include `include/sh4der_look.h` and the frame read, `include/sh4der_frame.h` ([frame](../effects/frame.md)). The frame read's Dreamcast part is `src/sh4der_frame.c`.
2. At load, call `sh4der_look_bins`, `sh4der_look_params_default` and `sh4der_look_eye_reset`.
3. Each frame, read the picture on screen on the 80 x 60 grid, count each sample's luma bin with `sh4der_look_luma565`, and take `sh4der_look_log_average`.
4. Call `sh4der_look_eye_step` with that read and the frame time. Put the gain in a grade's exposure, call `sh4der_look_solve`, and draw each layer full screen under the HUD, with depth test always and no depth write.
5. Check it on a console. Walk from a dark room into sun: the picture should brighten and settle within the time `SH4DER_LOOK_LIGHT_S` sets (2.0, to 95 %). If it pulses, the frame read still carries last frame's gain.

The [maturity page](../features.md) lists how finished each part is.

## Related

- [What do you want to make?](what-do-you-want.md)
- [Effect index](../effects/README.md)
- [Recommended limits](../limits/recommended-limits.md)
- [Glossary](../glossary.md)
- [Licence and credit](license-and-credit.md)
- [Demo guide](demo-guide.md)
- [Call orders](call-orders.md)
- [Ghosting with temporal smoothing](../guides/horror-night-game.md#ghosting-with-temporal-smoothing)
