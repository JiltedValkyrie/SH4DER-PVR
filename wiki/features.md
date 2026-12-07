---
title: "Features"
tags: [features, index, start]
updated: 2026-12-06
sources: [wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-sh4.md, wiki/hardware/ledger-bus-dma.md, wiki/hardware/ledger-video.md, wiki/effects/README.md, README.md effect table, include/*.h version lines, AGENTS.md Files, third_party/kosmaths/README.md]
---
# Features

All visual effects in SH4DER-PVR, grouped by category. Each entry links to its reference page and gives its header, maturity label and version. Terms are defined in the [glossary](glossary.md).

## Contents

- [The scale](#the-scale)
- [Shadows](#shadows)
- [Light and glow](#light-and-glow)
- [Surfaces and materials](#surfaces-and-materials)
- [Water](#water)
- [Particles and weather](#particles-and-weather)
- [Whole-screen effects](#whole-screen-effects)
- [Core](#core)

## The scale

Each effect carries a version and a label. The version records how far the effect has been run; the label records how much measured evidence the [hardware ledger](hardware/README.md) holds for it. The two are independent, so PROTOTYPE v0.50 is a valid pair.

| Version | Meaning |
|---|---|
| v0.10 | Passes its host maths tests. |
| v0.50 | Runs on screen in a demo or suite program that has run on a console. |
| v1.00 | Finished: complete and run on a console, or used in a released game. |

| Label | Rule |
|---|---|
| **PROTOTYPE** | No measured ledger result of its own. Behaviour or API may change. |
| **ALPHA** | A measured console result in the ledger. The API may still change. |
| **BETA** | Measured on a console, used by a client, no known open defect in its call order, covered by tests. |
| **STABLE** | Repeated on more than one console, tuning documented, nothing open in its ledger results. |

An effect is never labelled above its weakest claim, so one open question caps it at ALPHA. All console results to date come from a single console, so no effect is STABLE yet.

## Shadows

| Feature | Description | Label | Version |
|---|---|---|---|
| [ao](effects/ao.md)<br>`sh4der_ao.h` | Ambient occlusion: darker creases from the angle between faces, baked once, and darker hollows read from the screen | PROTOTYPE | v1.00 |
| [baked AO](effects/aobake.md)<br>`sh4der_aobake.h` | Baked ambient occlusion: one byte per vertex, baked at load against spheres, boxes and a ground plane | ALPHA | v1.00 |
| [psm_a](effects/psm-route-a.md)<br>`sh4der_psm_a.h` | Perspective shadow map, drawn by the PVR, for up to four moving objects and one light | PROTOTYPE | v1.00 |
| [psm_pvr](effects/psm.md)<br>`sh4der_psm_pvr.h` | Perspective shadow map, drawn by the PVR (route A) | ALPHA | v1.00 |
| [psm_raster](effects/psm.md)<br>`sh4der_psm_raster.h` | Perspective shadow map, drawn in RAM by the SH-4 (route B) | ALPHA | v1.00 |
| [sh4dow](effects/sh4dow.md)<br>`sh4dow_dc.h` | Soft shadows on characters per vertex: limb columns, foot cones, a heightfield sun (experimental) | PROTOTYPE | v1.00 |
| [shafts](effects/shafts.md)<br>`sh4der_shafts.h` | Dark shapes cast away from a light | PROTOTYPE | v1.00 |
| [sky AO (method 2)](effects/aosky.md)<br>`sh4der_aosky.h` | Sky ambient occlusion: places that see little sky drawn darker, into the sun's shadow map | PROTOTYPE | v1.00 |

## Light and glow

| Feature | Description | Label | Version |
|---|---|---|---|
| [blade](effects/blade.md)<br>`sh4der_blade.h` | Light tubes, a blocker and a pulse in vertex colours for a glowing blade | PROTOTYPE | v1.00 |
| [bloom: blade glow](effects/bloom.md)<br>`sh4der_bloom.h` | The feathered ribbon and tip disc round a blade (`sh4der_bloom_blade`) | PROTOTYPE | v1.00 |
| [bloom: rings](effects/bloom.md)<br>`sh4der_bloom.h` | A round glow with a level per ring (`sh4der_bloom_rings`) | ALPHA | v0.50 |
| [depth fade](effects/depthfade.md)<br>`sh4der_depthfade.h` | A halo that fades where it meets the scene, by a camera depth map | ALPHA | v0.50 |
| [glow](effects/glow.md)<br>`sh4der_glow.h` | Screen bloom from a small bright map, halo, darken layer, god rays | PROTOTYPE | v1.00 |
| [holo](effects/holo.md)<br>`sh4der_holo.h` | An inner light in a translucent body that follows its breathing | PROTOTYPE | v0.10 |
| [pool](effects/pool.md)<br>`sh4der_pool.h` | Light pools and blob shadows as fading fans | ALPHA | v0.50 |
| [softfade](effects/softfade.md)<br>`sh4der_softfade.h` | Soft edges for light: a per-vertex fade near planes and walls the caller names | PROTOTYPE | v0.50 |
| [sss](effects/sss.md)<br>`sh4der_sss.h` | Subsurface scattering: light shining through thin parts such as ears, leaves or fruit, per vertex | ALPHA | v0.50 |
| [torch](effects/torch.md)<br>`sh4der_torch.h` | A flashlight carved on screen, fog bent to black | PROTOTYPE | v0.50 |

## Surfaces and materials

| Feature | Description | Label | Version |
|---|---|---|---|
| [deform](effects/deform.md)<br>`sh4der_deform.h` | Ground that keeps a dent | PROTOTYPE | v0.50 |
| [fakeaf bias code](effects/fakeaf.md)<br>`sh4der_fakeaf.h` | Fake anisotropic filtering: a sharper or softer texture level for each polygon, set by its slope to the eye | ALPHA | v0.50 |
| [fur](effects/fur.md)<br>`sh4der_fur.h` | Shell fur: a mesh drawn as a skin and as stacked, fainter shells pulled by gravity (`sh4der_fur.h`) | PROTOTYPE | v0.50 |
| [normalmap](effects/normalmap.md)<br>`sh4der_normalmap.h` | A normal map lit by blend passes, no bump unit (`sh4der_normalmap.h`) | PROTOTYPE | v0.50 |
| [uvwarp](effects/uvwarp.md)<br>`sh4der_uvwarp.h` | A per-vertex texture offset from a small scrolling table | PROTOTYPE | v0.10 |

## Water

| Feature | Description | Label | Version |
|---|---|---|---|
| [pl4nar](effects/pl4nar.md)<br>`sh4der_pl4nar.h` | Planar reflection through a small render target | ALPHA | v0.50 |
| [water](effects/water.md)<br>`sh4der_water.h` | Waves, ripple normals, Fresnel, reflected direction, crest transmission | PROTOTYPE | v0.50 |

## Particles and weather

| Feature | Description | Label | Version |
|---|---|---|---|
| [bolt](effects/bolt.md)<br>`sh4der_bolt.h` | Branching lightning strands that re-roll | PROTOTYPE | v0.10 |
| [cloudvolume](effects/cloudvolume.md)<br>`sh4der_cloudvolume.h` | A ray-marched cloud deck into a small buffer | PROTOTYPE | v0.50 |
| [emit](effects/emit.md)<br>`sh4der_emit.h` | The emitter on the fx base: streaks or specks, blended or added, untextured, textured or as hard dots on the punch-through list, presets rain, drizzle, snow, ash, sparks and embers, and what each leaves on the ground (none, rings, splash) (`sh4der_emit.h`, `src/sh4der_emit.c`) | PROTOTYPE | v0.10 |
| [impact](effects/impact.md)<br>`sh4der_impact.h` | Bullet and rocket impacts: dust, sparks, holes, fireball, ring, debris, scorch (`sh4der_impact.h`, `sh4der_impact_rocket.h`) | PROTOTYPE | v0.10 |
| [mist](effects/mist.md)<br>`sh4der_mist.h` | A fog bank as upright translucent sheets | PROTOTYPE | v0.50 |
| [motes](effects/motes.md)<br>`sh4der_motes.h` | Stateless drifting specks | PROTOTYPE | v0.50 |
| [puddle](effects/puddle.md)<br>`sh4der_puddle.h` | Dark puddles at placed and hashed spots that fill while it rains and dry after, held inside the wet boxes, with rings where an emitter's drops land in them (`sh4der_puddle.h`, `src/sh4der_puddle.c`) | PROTOTYPE | v0.10 |
| [rise](effects/rise.md)<br>`sh4der_rise.h` | Lights that lift off and become stars | PROTOTYPE | v0.50 |
| [spark](effects/spark.md)<br>`sh4der_spark.h` | A pool of 24 additive camera-facing quads | PROTOTYPE | v0.50 |
| [splash](effects/splash.md)<br>`sh4der_splash.h` | Small crowns of water where an emitter's drops meet the ground: the drops' own contacts plus a few untied ones, camera-facing quads from a 64 x 64 atlas made at setup (`sh4der_splash.h`, `src/sh4der_splash.c`) | PROTOTYPE | v0.10 |

## Whole-screen effects

| Feature | Description | Label | Version |
|---|---|---|---|
| [ca](effects/ca.md)<br>`sh4der_ca.h` | Chromatic aberration: colour fringes at the edges of the picture, through a frame texture | PROTOTYPE | v0.50 |
| [film](effects/film.md)<br>`sh4der_film.h` | Old film wear: flicker, scratches, dust, weave | PROTOTYPE | v0.50 |
| [focus](effects/focus.md)<br>`sh4der_focus.h` | Fake depth of field through a vertex-alpha mask | PROTOTYPE | v0.10 |
| [hexheat](effects/hexheat.md)<br>`sh4der_hexheat.h` | Heat haze as a lattice of hexagons fixed on the screen, each moved about 2 pixels at most (2.56 the limit) by a smooth rising wave and sampling a band of a render target drawn the same frame (the street demo: its reflection target). The second design, 2026-11-26: the first (a few floating hexagons that popped) was judged wrong by eye | PROTOTYPE | v0.50 |
| [lens](effects/lens.md)<br>`sh4der_lens.h` | Vignette, film grain, hit wedges, flash | PROTOTYPE | v0.50 |
| [look](effects/look.md)<br>`sh4der_look.h` | Eye adaptation, a grade as full-screen layers, fog glare | PROTOTYPE | v0.50 |
| [shake](effects/shake.md)<br>`sh4der_shake.h` | Camera shake: an offset and a small roll from an impact's strength, age and distance, and a launch kick (one heavy low jolt, `sh4der_shake_kick_at`) (`sh4der_shake.h`) | PROTOTYPE | v0.10 |
| [taa](effects/taa.md)<br>`sh4der_taa.h` | Temporal anti-aliasing: camera jitter, how much of the last frame to keep, and the shift for a panning camera | PROTOTYPE | v1.00 |
| [timebase](effects/timebase.md)<br>`sh4der_timebase.h` | A video tape's bent picture: a sideways shift a row, drawn as bands of the frame texture (`sh4der_ca_channel_rows`) | PROTOTYPE | v1.00 |
| [trail](effects/trail.md)<br>`sh4der_trail.h` | The previous frame laid over this one: motion blur and the temporal anti-aliasing blend | PROTOTYPE | v0.10 |
| [visor](effects/visor.md)<br>`sh4der_visor.h` | Night, amber and thermal visor looks | PROTOTYPE | v0.10 |
| [warp](effects/warp.md)<br>`sh4der_warp.h` | The frame through a mesh: shockwave, haze, wobble, blur, pixelate, dither | ALPHA | v0.50 |

## Core

Shared code the effects are built on.

| Feature | Description | Label | Version |
|---|---|---|---|
| [core](effects/core.md)<br>`sh4der_core.h` | Shared parts: the SH4ZAM switch and helpers, the feather, tube and blocker shapes, the breath tracker, the glint | PROTOTYPE | v1.00 |
| [frame](effects/frame.md)<br>`sh4der_frame.h` | The frame read back on a grid; a stamp on every frame | PROTOTYPE | v0.50 |
| [fxbase](effects/fxbase.md)<br>`sh4der_fxbase.h` | The shared base of the effect emitters: wet and dry boxes with soft edges, a particle field fixed to the world, the game's wind and gusts as inputs, a clock that wraps without a jump, and a walk over the ground contacts of the field (`sh4der_fxbase.h`). Draws nothing | PROTOTYPE | v0.10 |
| [fxcam](effects/fxcam.md)<br>`sh4der_fxcam.h` | The effect world's camera shared with a scene's own ground and walls: a walk's yaw turned into the world's, the world's camera at a walk's pose, the chase kit's camera from it, and a world quad cut at a near depth as one strip of 3 to 5 records (`sh4der_fxcam.h`). A helper: draws nothing | PROTOTYPE | v0.10 |
| [guard](effects/guard.md)<br>`sh4der_guard.h` | Drops zero-area triangles and never-compiled headers | ALPHA | v0.50 |
| [psm](effects/psm.md)<br>`sh4der_psm.h` | Perspective shadow map placement: where a uniform or perspective shadow map covers what the camera sees | ALPHA | v1.00 |
| [PVR-DMA download](effects/pvrx.md)<br>`sh4der_pvrx.h` | Video memory back to RAM by Holly's own DMA | ALPHA | v0.50 |
| [pvrx](effects/pvrx.md)<br>`sh4der_pvrx.h` | A layer over KallistiOS's PVR driver: polled waits, PVR-DMA download, TA error counts, Holly revision, user clip with its dummy | PROTOTYPE | v0.50 |
| [raytri](effects/raytri.md)<br>`sh4der_raytri.h` | A ray against a triangle: one kernel for the mesh bake and the ray bench | PROTOTYPE | v0.50 |
| [tile cut](effects/tilecut.md)<br>`sh4der_tilecut.h` | A render pass through a tile table cut to the tiles drawn | ALPHA | v0.50 |
| user clip<br>`sh4der_pvrx.h` | The screen split by the PVR's user tile clip, as the suite's split code does it (Room shading, four ways, the lamp, the street demo's split); not the library's pvrx clip change, which stays PROTOTYPE | ALPHA | v0.50 |

## Related

- [Hardware ledger](hardware/README.md): where every label's evidence lives
- [Effects index](effects/README.md): one line for each effect
- [Recommended limits](limits/recommended-limits.md)
- [Frame budget: practices](limits/frame-budget.md): what each part costs in each frame
- [Open questions](open-questions.md): the OPEN items that cap the ALPHA rows
