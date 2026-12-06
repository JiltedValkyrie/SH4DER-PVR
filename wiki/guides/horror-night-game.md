---
title: "Horror and night: a recipe for the dark, the torch and the bad picture"
tags: [guide, horror, night, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_torch.h, include/sh4der_look.h, include/sh4der_lens.h, include/sh4der_film.h, include/sh4der_visor.h, include/sh4der_mist.h, include/sh4der_bolt.h, include/sh4der_fault.h, include/sh4der_timebase.h, include/sh4der_taa.h, include/sh4der_trail.h, include/sh4der_aobake.h, include/sh4der_pool.h, src/sh4der_torch.c, src/sh4der_lens.c, README.md, AGENTS.md]
---
# Horror and night: a recipe for the dark, the torch and the bad picture

**What you will learn:** how to build a dark night scene: a torch as the main light, fog and dust for dread, and one camera feel. You will also learn what to cut first and what goes wrong.
**For:** a developer making a horror or night game on the Dreamcast who has never used SH4DER-PVR.

A night game needs one main light (a torch, a lamp or a window) and darkness that stays dark. It also needs small things that build dread, such as fog to walk into, dust floating in the beam and a lightning flash. Finally, pick one camera feel for the scene: old film, worn tape, a night-vision screen or a shock. Each full-screen layer costs real drawing time, so count them. How far each part has been tested is on the [maturity page](../status/maturity.md). Words this page uses that you may not know are in the [glossary](../glossary.md).

## What you can make

- A round patch of torchlight with a hot centre, and dark everywhere else.
- An eye that adapts from bright to dark and back.
- Ground fog with a shape, dust or embers in the beam, a lightning flash.
- A flashback in worn film, a worn tape, night vision, a faint ghost of the last frame.

## The effects, in the order to add them

### 1. Screen spotlight [torch]

This is the round lit patch. Three terms are used below:

- The **gate** is a switch that decides how much of the torch effect applies. It is driven by how dark the level is where you stand. In daylight the gate is off, so the near light (the extra light on the walls close to your eye) and the darkening do nothing. The boost still runs, mildly, on the torch's power alone.
- The **carve** is a mesh that darkens the screen outside the patch.
- The **boost** is a mesh that brightens the centre of the patch.

Steps:

1. At load, call `sh4der_torch_gate_reset` and `sh4der_torch_headers`.
2. Each frame, step the gate from the light that was baked into the level, not from the frame on screen (`sh4der_torch_gate_step`). Also step the torch power (`sh4der_torch_power_step`), the torch's strength from 0 (off) to 1 (full). It takes 0.2 seconds to come up to full and 0.8 seconds to go out.
3. For each vertex close to the torch, add the near light with `sh4der_torch_near`.
4. Build the carve and boost meshes, and draw them after the world and before the HUD.

Settings in the header:

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_TORCH_DARK_LO` | 0.30f | The baked brightness up to which the carve is at full strength. |
| `SH4DER_TORCH_DARK_HI` | 0.80f | The baked brightness from which there is no carve at all (daylight), so the darkening leaves daylight alone. |
| `SH4DER_TORCH_NEAR_WU` | 7.0f | How far the near light reaches, in world units. |
| `SH4DER_TORCH_NEAR_K` | 0.425f | How strong the near light is at the eye, before it is scaled by the gate and the power. |

Page: [screen spotlight](../effects/torch.md).

### 2. Exposure and grade [look]

The picture's brightness adapts, as an eye does. Step this adaptation with the frame read (a sample of the picture currently on screen), but hold it steady while the torch is lit. The gain (how much the picture is brightened or darkened) is kept between 0.4 and 2.0.

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_LOOK_LIGHT_S` | 2.0f | Seconds the eye takes to adapt (95 % of the way) when the scene gets brighter. |
| `SH4DER_LOOK_DARK_S` | 6.0f | Seconds the eye takes to adapt (95 % of the way) when the scene gets darker. |

Page: [exposure and grade](../effects/look.md).

### 3. Screen overlays [lens]

Dark corners (a vignette), film grain, hit wedges (a red glow at the screen edge on the side a hit came from, which fades as it moves in) and a flash for a jump scare.

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_LENS_VIG_STRENGTH` | 0.45f | How dark the corners get at full strength (0 to 1): the picture is multiplied down to 1 minus this. |
| `SH4DER_LENS_VIG_INNER` | 0.60f | The radius from the centre where the darkening starts, in units where 1 is the middle of a screen edge. |
| `SH4DER_LENS_VIG_OUTER` | 1.10f | The radius from the centre where the darkening is at full strength, in the same units (1 is the middle of a screen edge). |
| `SH4DER_LENS_GRAIN_AMP` | 0.06f | How much the grain swings the picture, about 3 % either way. |

Page: [screen overlays](../effects/lens.md).

### 4. Air

- [Mist bank](../effects/mist.md): ground fog, made of stacked see-through sheets.
- [Drifting specks](../effects/motes.md): dust in the beam.
- [Lightning](../effects/bolt.md): thin jagged strands that are drawn again a few times a second.

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_MIST_SLICES` | 12 | The default number of mist sheets in a bank. |
| `SH4DER_MIST_OPACITY` | 0.7f | The share of the light the whole bank stops when you look through all of it. |
| `max_draw` | 96 | The most specks drawn each frame (the brightest ones). |
| `SH4DER_MOTES_DRAW_MAX` | 128 | The most `max_draw` can ever be. |
| `SH4DER_BOLT_STRANDS` | 4 | The default number of lightning strands. |
| `SH4DER_BOLT_REROLL_S` | 0.1333f | Seconds between redraws of the strands: 4 pictures at 30 a second. |

### 5. Baked corners and lamp pools

[Baked corner shading](../effects/aobake.md) darkens room corners. It is worked out once, when the level loads. [Light pools](../effects/pool.md) put a patch of lamp light on the floor. Lift each patch above the floor so it does not fight with the floor: 2 to 4 cm at car scale, so scale that figure to your own world. Limit them by distance.

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_AOBAKE_RAYS` | 64 | Rays shot from each point: more is smoother and slower. |
| `SH4DER_AOBAKE_REACH` | 3.0f | How far in metres a ray looks for something blocking it. A hit beyond that counts as open. |

### 6. One camera feel

Pick one for a scene, since each adds its own work to the frame:

- [Old film](../effects/film.md): flicker, scratches and dust specks. `SH4DER_FILM_FLICKER_MAX` 0.04f is the deepest flicker it accepts (the brightness then swings by twice that).
- [Tape wobble](../effects/timebase.md): the rows of the picture bend sideways like a worn tape. It draws the frame as a texture in horizontal bands, so draw the HUD after it, not through it.
- [Screen filters](../effects/visor.md): night vision, amber or thermal.
- [Screen warp](../effects/warp.md): a shock ring or a dream wobble for a moment.
- Ghosting with temporal smoothing, described next.

### 7. Development aid

The [crash and hang screen](../effects/fault.md) shows a report when the program dies. `SH4DER_FAULT_HANG_VBLANKS` 120 is the number of screen refreshes without progress before it reports a hang. Never define `SH4DER_FAULT_TEST` in a build for players.

A [normal map](../effects/normalmap.md) can add relief to a torch-lit floor.

## Ghosting with temporal smoothing

At night, in fear, in a dream or on a hit, a short smear suggests a shaky eye. Two effects give you that:

- **Smooth edges over time [taa]** draws each frame shifted by a fraction of a pixel, sideways or up and down, and blends the previous frame into it. The shifts repeat in a set pattern called the jitter. A lower weight gives a lighter ghost. A higher weight leaves a longer one, lasting about 1 / (1 - weight) frames. Page: [smooth edges over time](../effects/taa.md).
- **Motion blur [trail]** gives a stronger smear along the motion. Each copy adds two full-screen layers. The header allows 2 or 3 copies. Page: [motion blur](../effects/trail.md).

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_TAA_WEIGHT_HI` | 0.75f | How strongly the previous frame is blended in while the camera is still. |
| `SH4DER_TAA_PHASES` | 8 | The number of shifts in one jitter cycle, before the pattern starts again. |
| `SH4DER_TAA_CUT_RAD` | 0.35 | The turn in radians, in one frame, past which the previous frame is thrown away. |
| `SH4DER_TRAIL_COPIES` | 3 | How many copies of the history (last frame's picture, drawn again) are spread along the motion. |
| `SH4DER_TRAIL_WEIGHT_HI` | 0.5f | The most the history is blended in, reached at the top speed. |
| `SH4DER_TRAIL_SHIFT_MAX` | 8 | The longest copy offset in pixels, which caps the streak length. |
| `SH4DER_TRAIL_SPEED_HI` | 8.0f | The picture speed in pixels per frame from which the weight is full. |

Keep both off in a close-up you want sharp.

## The order of one frame

1. At load: set up the exposure effect (its brightness bins, which are the counting buckets for the frame read, and its parameters, and reset its eye), reset the torch gate, and call `sh4der_lens_init`.
2. Each frame, before drawing: read the frame on screen, step the exposure (not while the torch is lit), and step the torch gate from the baked light.
3. Light the vertices, adding the torch's near light. The carve then darkens what that light has lit.
4. Opaque world: draw it into the frame texture (the whole picture drawn into a texture, so a later pass can bend it) if the picture is bent (tape wobble or warp), otherwise onto the screen.
5. Punch-through list: drifting specks.
6. Translucent world effects: mist sheets, light pools after the ground, lightning quads.
7. Torch layers, then the exposure and grade layers (full screen, under the HUD).
8. Film, then lens overlays, under the HUD.
9. HUD and text, then the frame stamp last of all.

## What to cut first

Cut in this order when the frame takes too long:

1. Drifting specks: lower `max_draw`.
2. Lightning: draw it only at a flash.
3. Screen warp: draw it only for the shock.
4. Mist: fewer sheets.
5. Grain.
6. Old film.
7. Exposure: skip the frame read and hold the gain fixed.
8. The tape or night-vision screen.
9. The torch boost.
10. The torch's darkening last, since it is most of the look.

## Common mistakes

- **Scaling x twice under the 2X anti-aliasing mode.** In that mode the PVR draws at twice the width, so the picture is 1,280 pixels wide for a 640-pixel screen. Scale once, or the spot becomes an oval.
- **Gating the torch from the frame.** Step the gate (`sh4der_torch_gate_step`) from the baked light, never from the frame. The carve darkens the frame, so a gate read from the frame would change the very carve it reads.
- **Letting the exposure chase the torch.** Hold the exposure while the torch is lit. The exposure step takes its own gain off the read, so do not take the gain off yourself.
- **Skipping the zero-area check.** The boost mesh's innermost band, the one that starts at the centre of the patch, has triangles with no area, and a console draws such triangles as bright lines. `sh4der_tri_area_ok` drops them before they are sent. See [send checks](../effects/guard.md).
- **Sending a polygon header that was never built.** A polygon header is the block of settings that says how the shapes after it are drawn, such as the blend and the texture. Its first word is the command word, which says what the block is. A command word of 0 ends the list early on a console.
- **Stacking full-screen layers without counting them.**
- **Starting the lens with no video memory.** It then draws without grain until the PVR starts again. Then call `sh4der_lens_forget`, then `sh4der_lens_init` and `sh4der_lens_vignette_setup`.
- **Calling the tape effect from the wrong place.** Call it from the main thread, and give the overscan (the extra picture past the screen edge) at least the largest sideways shift.
- **Fast maths in the exposure.** SH4ZAM, the maths library the library needs, has a fast log that reads log(1) as 0.040 where it should read 0. That gives a grey cast.

## Try this first

The screen spotlight alone, with no frame read.

1. Include `include/sh4der_torch.h` and `include/sh4der_guard.h`. Build with KallistiOS and SH4ZAM. Credit the library ([licence and credit](../start-here/license-and-credit.md)).
2. At load: `sh4der_torch_gate_reset(&gate)`, then `sh4der_torch_headers(hdr)` for the multiply and boost headers.
3. Each frame: `share = sh4der_torch_gate_step(&gate, baked, dt)`, where `baked` is the baked light near the torch. Then `power = sh4der_torch_power_step(power, lit, dt)` and `k = share * power`. Here `lit` is 1 while the torch is on and 0 while it is off. `share` is the gate's value from this step, and `k` is the torch's overall strength (the gate times the power). For each vertex near the torch, add `sh4der_torch_near(dist2, k)`.
4. Each frame, the meshes: `sh4der_torch_radii` and `sh4der_torch_umax`, then `sh4der_torch_carve_mesh` and `sh4der_torch_boost_mesh`. Test each triangle with `sh4der_tri_area_ok`. Send with `sh4der_torch_draw` after the world, before the HUD.
5. You should see a dark room with a round patch of warm light ahead and a hot centre. In a sunny hall it only adds light and darkens nothing. Bright lines mean the zero-area check is missing.

Add exposure and grade once this works. Its steps, in order, are on the [exposure and grade page](../effects/look.md).

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md) and [call orders](../start-here/call-orders.md)
- Genre guides: [camera and screen](../start-here/genre-camera-and-screen.md), [light and glow](../start-here/genre-light-and-glow.md), [tools and safety](../start-here/genre-tools-and-safety.md).
- [Frame budget](../limits/frame-budget.md), [recommended limits](../limits/recommended-limits.md)
- [Glossary](../glossary.md) and [licence and credit](../start-here/license-and-credit.md)
