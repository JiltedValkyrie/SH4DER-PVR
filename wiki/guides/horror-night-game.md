---
title: "Horror and night: a recipe for the dark, the torch and the bad picture"
tags: [guide, horror, night, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_torch.h, include/sh4der_look.h, include/sh4der_lens.h, include/sh4der_film.h, include/sh4der_visor.h, include/sh4der_mist.h, include/sh4der_bolt.h, include/sh4der_fault.h, include/sh4der_timebase.h, include/sh4der_taa.h, include/sh4der_trail.h, include/sh4der_aobake.h, include/sh4der_pool.h, src/sh4der_torch.c, src/sh4der_lens.c, README.md, AGENTS.md]
---
# Horror and night: a recipe for the dark, the torch and the bad picture

**What you will learn:** how to build a dark night scene: a torch as the main light, fog and dust for dread, and one camera feel. You will also learn what to cut first and what goes wrong.
**For:** a developer making a horror or night game on the Dreamcast who has never used SH4DER-PVR.

A night game needs one main light (a torch, a lamp or a window), dark that stays dark, small things for dread (fog to walk into, dust in the beam, a lightning flash), and one camera feel for the scene: old film, tape, a night screen or a shock. Each full-screen layer is real fill work, so count them. How far each part has been proven is on the [maturity page](../status/maturity.md).

## What you can make

- A round patch of torchlight with a hot centre, and dark everywhere else.
- Eyes that adapt from bright to dark and back.
- Ground fog with a shape, dust or embers in the beam, a lightning flash.
- A flashback in worn film, a worn tape, night vision, a faint ghost of the last frame.

## The effects, in the order to add them

1. **Screen spotlight [torch].** The round lit patch. At load call `sh4der_torch_gate_reset` and `sh4der_torch_headers`. Each frame step the gate from baked light, not from the frame (`sh4der_torch_gate_step`), step the power, add the near light to each near vertex with `sh4der_torch_near`, then build and draw the carve and boost meshes after the world and before the HUD. Settings in the header: `SH4DER_TORCH_DARK_LO` 0.30f and `SH4DER_TORCH_DARK_HI` 0.80f (the carve is full up to the first and gone from the second, so daylight is untouched), `SH4DER_TORCH_NEAR_WU` 7.0f and `SH4DER_TORCH_NEAR_K` 0.425f for the near light. Page: [screen spotlight](../effects/torch.md).
2. **Exposure and grade [look].** The eye adapts. Step the eye with the read, but hold it while the torch is lit. `SH4DER_LOOK_LIGHT_S` 2.0f, `SH4DER_LOOK_DARK_S` 6.0f, gain kept between 0.4 and 2.0. Page: [exposure and grade](../effects/look.md).
3. **Screen overlays [lens].** Dark corners, grain, hit wedges and a flash for a jump. `SH4DER_LENS_VIG_STRENGTH` 0.45f, `SH4DER_LENS_VIG_INNER` 0.60f, `SH4DER_LENS_VIG_OUTER` 1.10f, `SH4DER_LENS_GRAIN_AMP` 0.06f. Page: [screen overlays](../effects/lens.md).
4. **Air.** [Mist bank](../effects/mist.md) for ground fog (`SH4DER_MIST_SLICES` 12, `SH4DER_MIST_OPACITY` 0.7f). [Drifting specks](../effects/motes.md) for dust in the beam (`max_draw` 96, at most `SH4DER_MOTES_DRAW_MAX` 128). [Lightning](../effects/bolt.md) re-draws strands a few times a second (`SH4DER_BOLT_STRANDS` 4, `SH4DER_BOLT_REROLL_S` 0.1333f).
5. **Baked corners and lamp pools.** [Baked corner shading](../effects/aobake.md) darkens room corners at load (`SH4DER_AOBAKE_RAYS` 64, `SH4DER_AOBAKE_REACH` 3.0f). [Light pools](../effects/pool.md) give a lamp's pool on the floor, lifted 2 to 4 cm and limited by distance.
6. **One camera feel.** Pick one for a scene, since each adds its own work to the frame:
   - [Old film](../effects/film.md): flicker, scratches, dust specks. `SH4DER_FILM_FLICKER_MAX` 0.04f is the largest flicker depth it accepts.
   - [Tape wobble](../effects/timebase.md): rows bend sideways like a worn tape. It draws the frame as a texture in bands, so draw the HUD after it, not through it.
   - [Screen filters](../effects/visor.md): night vision, amber or thermal.
   - [Screen warp](../effects/warp.md): a shock ring or dream wobble for a moment.
   - Ghosting with TAA, below.
7. **Development aid.** The [crash and hang screen](../effects/fault.md) shows a report when the program dies (`SH4DER_FAULT_HANG_VBLANKS` 120 is the wait before it reports a hang). Never define `SH4DER_FAULT_TEST` in a build for players.

A [normal map](../effects/normalmap.md) can add relief to a torch-lit floor.

### Ghosting with TAA

At night, in fear, in a dream or on a hit, a short smear suggests a shaky eye. Two effects give it:

- **Smooth edges over time [taa]** draws the frame a fraction of a pixel to one side and blends the one before into it. `SH4DER_TAA_WEIGHT_HI` 0.75f is the history weight while the camera is still, `SH4DER_TAA_PHASES` 8. It drops its history when the view turns more than `SH4DER_TAA_CUT_RAD` 0.35 radians in one frame. A lower weight gives a lighter ghost; a higher weight leaves a longer ghost, about 1 / (1 - weight) frames. Page: [smooth edges over time](../effects/taa.md).
- **Motion blur [trail]** gives a stronger smear along the motion. `SH4DER_TRAIL_COPIES` 3, `SH4DER_TRAIL_WEIGHT_HI` 0.5f, `SH4DER_TRAIL_SHIFT_MAX` 8, `SH4DER_TRAIL_SPEED_HI` 8.0f. Each copy adds two full-screen layers; 2 or 3 are the values the header allows. Page: [motion blur](../effects/trail.md).

Keep both off in a close-up you want sharp.

## The order of one frame

1. At load: the look's bins, parameters and eye reset; the torch gate; `sh4der_lens_init`.
2. Each frame, before drawing: read the frame on screen, step the eye (not while the torch is lit), step the torch gate from baked light.
3. Light the vertices, adding the torch's near light. The carve then darkens what this light has lit.
4. Opaque world: into the frame texture if the picture is bent, otherwise onto the screen.
5. Punch-through list: drifting specks.
6. Translucent world effects: mist sheets, light pools after the ground, lightning quads.
7. Torch layers, then the look's layers (full screen, under the HUD).
8. Film, then lens overlays, under the HUD.
9. HUD and text, then the frame stamp last.

## What to cut first

1. Drifting specks: lower `max_draw`.
2. Lightning: draw it only at a flash.
3. Screen warp: draw it only for the shock.
4. Mist: fewer sheets.
5. Grain.
6. Old film.
7. Exposure: skip the read and hold the gain.
8. Tape or night screen.
9. The torch boost.
10. The torch carve last, since it is most of the look.

## Common mistakes

- **Scaling x twice under the 2X anti-aliasing mode.** The picture is 1,280 wide there; scale once or the spot is an oval.
- **Gating the torch from the frame.** It feeds back on itself. Use baked light.
- **Letting the eye chase the torch.** Hold the eye while the torch is lit, and give the step the read with the gain taken off.
- **Skipping the zero-area check.** The boost's innermost band has no area, and a console draws such triangles as bright lines. See [send checks](../effects/guard.md).
- **Sending a polygon header that was never built.** Command word 0 ends the list early on a console.
- **Stacking layers without counting.**
- **Starting the lens with no video memory.** It then draws without grain until the next PVR start, when the lens is set up again (`sh4der_lens_forget`, then `sh4der_lens_init`).
- **Tape from the wrong place.** Call it from the main thread, and give the overscan at least the largest shift.
- **Fast maths in the eye.** SH4ZAM's fast log reads log(1) as 0.040, which gives a grey cast.

## Try this first

The screen spotlight alone, with no frame read.

1. Include `include/sh4der_torch.h` and `include/sh4der_guard.h`. Build with KallistiOS and SH4ZAM. Credit the library ([licence and credit](../start-here/license-and-credit.md)).
2. At load: `sh4der_torch_gate_reset(&gate)`, then `sh4der_torch_headers(hdr)` for the multiply and boost headers.
3. Each frame: `share = sh4der_torch_gate_step(&gate, baked, dt)` with `baked` the baked light near the torch. `power = sh4der_torch_power_step(power, lit, dt)`; `k = share * power`. Per near vertex add `sh4der_torch_near(dist2, k)`.
4. Each frame, the meshes: `sh4der_torch_radii` and `sh4der_torch_umax`, then `sh4der_torch_carve_mesh` and `sh4der_torch_boost_mesh`. Test each triangle with `sh4der_tri_area_ok`. Send with `sh4der_torch_draw` after the world, before the HUD.
5. You should see a dark room with a round patch of warm light ahead and a hot centre. In a sunny hall it adds light and darkens nothing. Bright lines mean the zero-area check is missing.

Add exposure and grade after this works. The call order is in [AGENTS.md](../../AGENTS.md).

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md) and [call orders](../start-here/call-orders.md)
- Genre guides: [camera and screen](../start-here/genre-camera-and-screen.md), [light and glow](../start-here/genre-light-and-glow.md), [tools and safety](../start-here/genre-tools-and-safety.md).
- [Frame budget](../limits/frame-budget.md), [recommended limits](../limits/recommended-limits.md)
- [Glossary](../glossary.md) and [licence and credit](../start-here/license-and-credit.md)
