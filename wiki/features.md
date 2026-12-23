---
title: "Features"
tags: [features, index, start]
updated: 2026-12-13
sources: [wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-sh4.md, wiki/hardware/ledger-bus-dma.md, wiki/hardware/ledger-video.md, wiki/effects/README.md, README.md effect table, wiki/effects/*.md, AGENTS.md Files, third_party/kosmaths/README.md]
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

Each effect carries a version, and the version sets its label.

| Version | Meaning |
|---|---|
| v0.10 | Passes its host maths tests. |
| v0.50 | Runs on screen in a demo that has run on a console. |
| v1.00 | Finished: complete and run on a console, or used in a released game. |

| Label | Rule |
|---|---|
| **PROTOTYPE** | v0.10. Behaviour or API may change. |
| **ALPHA** | v0.20 and up. The API may still change. |
| **BETA** | v0.50 and up. |
| **STABLE** | v1.00. |

## Shadows

| Feature | Description | Version |
|---|---|---|
| [ao](effects/ao.md)<br>`sh4der_ao.h` | Ambient occlusion: darker creases from the angle between faces, baked once, and darker hollows read from the screen | v1.00 |
| [baked AO](effects/aobake.md)<br>`sh4der_aobake.h` | Baked ambient occlusion: one byte per vertex, baked at load against spheres, boxes and a ground plane | v1.00 |
| [shadow maps: moving shadows pass](effects/psm-route-a.md)<br>`sh4der_psm_a.h` | Shadow map, drawn by the PVR, for up to four moving objects and one light | v1.00 |
| [shadow maps: drawn by the PVR](effects/psm.md)<br>`sh4der_psm_pvr.h` | Shadow map, drawn by the PVR (route A) | v1.00 |
| [shadow maps: drawn by the SH-4](effects/psm.md)<br>`sh4der_psm_raster.h` | Shadow map, drawn in RAM by the SH-4, with self-shadowing (route B) | v1.00 |
| [sh4dow](effects/sh4dow.md)<br>`sh4dow_dc.h` | Soft shadows on characters per vertex: limb columns, foot cones, a heightfield sun (experimental) | v1.00 |
| [canopy_proj](effects/canopy_proj.md)<br>`sh4der_canopy_proj.h` | Scrolling orthographic dappled sunlight or cloud shadow projection across opaque geometry | v0.10 |
| [shafts](effects/shafts.md)<br>`sh4der_shafts.h` | Dark shapes cast away from a light | v1.00 |
| [sky AO (method 2)](effects/aosky.md)<br>`sh4der_aosky.h` | Sky ambient occlusion: places that see little sky drawn darker, into the sun's shadow map | v1.00 |

## Light and glow

| Feature | Description | Version |
|---|---|---|
| [blade](effects/blade.md)<br>`sh4der_blade.h` | Light tubes, a blocker and a pulse in vertex colours for a glowing blade | v1.00 |
| [bloom: blade glow](effects/bloom.md)<br>`sh4der_bloom.h` | The feathered ribbon and tip disc round a blade (`sh4der_bloom_blade`) | v1.00 |
| [bloom: rings](effects/bloom.md)<br>`sh4der_bloom.h` | A round glow with a level per ring (`sh4der_bloom_rings`) | v0.50 |
| [PVR lighting: a model's faces lit without the SH-4](effects/bumplit.md)<br>`sh4der_bumplit.h` | The light on each face of a model, worked out by the PVR instead of the SH-4, which takes that lighting work off the SH-4: one small quad an object, a level of 0 to 1 for every face, and each face reads its light from the result | v0.20 |
| [depth fade](effects/depthfade.md)<br>`sh4der_depthfade.h` | A halo that fades where it meets the scene, by a camera depth map | v0.50 |
| [Fog table curves: haze by any curve, light shafts that fade, a vertex-fog flash](effects/fogcurve.md)<br>`sh4der_fogcurve.h` | Haze that thickens along any curve of distance, light shafts that fade as the camera flies into them, and a flash on a hit through each vertex's fog | v0.50 |
| [glow](effects/glow.md)<br>`sh4der_glow.h` | Screen bloom from a small bright map, halo, darken layer, god rays | v1.00 |
| [holo](effects/holo.md)<br>`sh4der_holo.h` | An inner light in a translucent body that follows its breathing | v0.10 |
| [pool](effects/pool.md)<br>`sh4der_pool.h` | Light pools and blob shadows as fading fans | v0.50 |
| [softfade](effects/softfade.md)<br>`sh4der_softfade.h` | Soft edges for light: a per-vertex fade near planes and walls the caller names | v0.50 |
| [sss](effects/sss.md)<br>`sh4der_sss.h` | Subsurface scattering: light shining through thin parts such as ears, leaves or fruit, per vertex | v0.50 |
| [torch](effects/torch.md)<br>`sh4der_torch.h` | A flashlight carved on screen, fog bent to black | v0.50 |

## Surfaces and materials

| Feature | Description | Version |
|---|---|---|
| [turning objects from pre-drawn views (baked views)](effects/bakeview.md)<br>`sh4der_bakeview.h` | Spin lots of small rigid objects (ships, crates, pickups) with almost no SH-4 work: each object is drawn once from a set of angles, and the PVR's texture filter blends the nearest views to fill in the angle between. Not pixel-accurate, but cheap, and it has a look of its own | v0.20 |
| [Metaballs: blobs joined by an alpha threshold](effects/blobs.md)<br>`sh4der_blobs.h` | Soft blobs added up by the PVR in a render target and cut at a level, so they join and part like lava or slime | v0.50 |
| [Voronoi cells from the depth test](effects/cells.md)<br>`sh4der_cells.h` | A moving cell pattern (ice floes, cracked mud) drawn by the depth test from one cone per point | v0.50 |
| [deform](effects/deform.md)<br>`sh4der_deform.h` | Ground that keeps a dent | v0.50 |
| [decal](effects/decal.md)<br>`sh4der_decal.h` | Fixed 64-entry ring-buffer surface decal projector with normal offset and fade tail | v0.50 |
| [foliage](effects/foliage.md)<br>`sh4der_foliage.h` | Vertex wind sway, up to four actor bend spheres, and near/far aiming fade | v0.10 |
| [refract_mesh](effects/refract_mesh.md)<br>`sh4der_refract_mesh.h` | Normal-perturbed screen-space refraction with Fresnel `oargb` rim | v0.10 |
| [fakeaf bias code](effects/fakeaf.md)<br>`sh4der_fakeaf.h` | Fake anisotropic filtering: a sharper or softer texture level for each polygon, set by its slope to the eye | v0.50 |
| [fur](effects/fur.md)<br>`sh4der_fur.h` | Shell fur: a mesh drawn as a skin and as stacked, fainter shells pulled by gravity (`sh4der_fur.h`) | v0.50 |
| [Mip-level masks and 2-D curves: ground that changes with distance, beams shaped by a table](effects/mipmask.md)<br>`sh4der_mipmask.h` | Ground that turns from one material to another with distance, and beams of any shape from a table, no per-vertex work on the SH-4 | v0.50 |
| [normalmap](effects/normalmap.md)<br>`sh4der_normalmap.h` | A normal map lit by blend passes, no bump unit (`sh4der_normalmap.h`) | v0.50 |
| [uvwarp](effects/uvwarp.md)<br>`sh4der_uvwarp.h` | A per-vertex texture offset from a small scrolling table | v0.10 |

## Water

| Feature | Description | Version |
|---|---|---|
| [pl4nar](effects/pl4nar.md)<br>`sh4der_pl4nar.h` | Planar reflection through a small render target | v0.50 |
| [Light rings: waves moved by one number per polygon](effects/ripple.md)<br>`sh4der_ripple.h` | Rings of light running across a surface, from one texture made once and one number per polygon | v0.50 |
| [water](effects/water.md)<br>`sh4der_water.h` | Waves, ripple normals, Fresnel, reflected direction, crest transmission | v0.50 |

## Particles and weather

| Feature | Description | Version |
|---|---|---|
| [bolt](effects/bolt.md)<br>`sh4der_bolt.h` | Branching lightning strands that re-roll | v0.10 |
| [cloudvolume](effects/cloudvolume.md)<br>`sh4der_cloudvolume.h` | A ray-marched cloud deck into a small buffer | v0.50 |
| [emit](effects/emit.md)<br>`sh4der_emit.h` | The emitter on the fx base: streaks or specks, blended or added, untextured, textured or as hard dots on the punch-through list, presets rain, drizzle, snow, ash, sparks and embers, and what each leaves on the ground (none, rings, splash) (`sh4der_emit.h`, `src/sh4der_emit.c`) | v0.10 |
| [impact](effects/impact.md)<br>`sh4der_impact.h` | Bullet and rocket impacts: dust, sparks, holes, fireball, ring, debris, scorch (`sh4der_impact.h`, `sh4der_impact_rocket.h`) | v0.10 |
| [mist](effects/mist.md)<br>`sh4der_mist.h` | A fog bank as upright translucent sheets | v0.50 |
| [motes](effects/motes.md)<br>`sh4der_motes.h` | Stateless drifting specks | v0.50 |
| [puddle](effects/puddle.md)<br>`sh4der_puddle.h` | Dark puddles at placed and hashed spots that fill while it rains and dry after, held inside the wet boxes, with rings where an emitter's drops land in them (`sh4der_puddle.h`, `src/sh4der_puddle.c`) | v0.10 |
| [rise](effects/rise.md)<br>`sh4der_rise.h` | Lights that lift off and become stars | v0.50 |
| [spark](effects/spark.md)<br>`sh4der_spark.h` | A pool of 24 additive camera-facing quads | v0.50 |
| [splash](effects/splash.md)<br>`sh4der_splash.h` | Small crowns of water where an emitter's drops meet the ground: the drops' own contacts plus a few untied ones, camera-facing quads from a 64 x 64 atlas made at setup (`sh4der_splash.h`, `src/sh4der_splash.c`) | v0.10 |

## Whole-screen effects

| Feature | Description | Version |
|---|---|---|
| [ca](effects/ca.md)<br>`sh4der_ca.h` | Chromatic aberration: colour fringes at the edges of the picture, through a frame texture | v0.50 |
| [film](effects/film.md)<br>`sh4der_film.h` | Old film wear: flicker, scratches, dust, weave | v0.50 |
| [focus](effects/focus.md)<br>`sh4der_focus.h` | Fake depth of field through a vertex-alpha mask | v0.10 |
| [hexheat](effects/hexheat.md)<br>`sh4der_hexheat.h` | Heat haze as a lattice of hexagons fixed on the screen, each moved about 2 pixels at most (2.56 the limit) by a smooth rising wave and sampling a band of a render target drawn the same frame (the street demo: its reflection target). The second design, 2026-11-26: the first (a few floating hexagons that popped) was judged wrong by eye | v0.50 |
| [lens](effects/lens.md)<br>`sh4der_lens.h` | Vignette, film grain, hit wedges, flash | v0.50 |
| [lensflare](effects/lensflare.md)<br>`sh4der_lensflare.h` | Multi-element additive optical sun lens flare along the sun-to-centre axis | v0.50 |
| [look](effects/look.md)<br>`sh4der_look.h` | Eye adaptation, a grade as full-screen layers, fog glare | v0.50 |
| [Film negatives: the picture inverted by one polygon's blend](effects/negative.md)<br>`sh4der_negative.h` | The picture under one see-through polygon turned negative by the PVR's blend, no read of the frame | v0.50 |
| [shake](effects/shake.md)<br>`sh4der_shake.h` | Camera shake: an offset and a small roll from an impact's strength, age and distance, and a launch kick (one heavy low jolt, `sh4der_shake_kick_at`) (`sh4der_shake.h`) | v0.10 |
| [taa](effects/taa.md)<br>`sh4der_taa.h` | Temporal anti-aliasing: camera jitter, how much of the last frame to keep, and the shift for a panning camera | v1.00 |
| [timebase](effects/timebase.md)<br>`sh4der_timebase.h` | A video tape's bent picture: a sideways shift a row, drawn as bands of the frame texture (`sh4der_ca_channel_rows`) | v1.00 |
| [trail](effects/trail.md)<br>`sh4der_trail.h` | The previous frame laid over this one: motion blur and the temporal anti-aliasing blend | v0.10 |
| [visor](effects/visor.md)<br>`sh4der_visor.h` | Night, amber and thermal visor looks (experimental: switching modes has frozen the console, cause unknown) | v0.20 |
| [warp](effects/warp.md)<br>`sh4der_warp.h` | The frame through a mesh: shockwave, haze, wobble, blur, pixelate, dither | v0.50 |
| [xray](effects/xray.md)<br>`sh4der_xray.h` | A hidden part of a model (its skeleton, a ghost of its body) shows only where cover hides it, from the order of polygons in the opaque list | v0.20 |

## Core

Shared code the effects are built on.

| Feature | Description | Version |
|---|---|---|
| [core](effects/core.md)<br>`sh4der_core.h` | Shared parts: the SH4ZAM switch and helpers, the feather, tube and blocker shapes, the breath tracker, the glint | v1.00 |
| [frame](effects/frame.md)<br>`sh4der_frame.h` | The frame read back on a grid; a stamp on every frame | v0.50 |
| [fxbase](effects/fxbase.md)<br>`sh4der_fxbase.h` | The shared base of the effect emitters: wet and dry boxes with soft edges, a particle field fixed to the world, the game's wind and gusts as inputs, a clock that wraps without a jump, and a walk over the ground contacts of the field (`sh4der_fxbase.h`). Draws nothing | v0.10 |
| [fxcam](effects/fxcam.md)<br>`sh4der_fxcam.h` | The effect world's camera shared with a scene's own ground and walls: a walk's yaw turned into the world's, the world's camera at a walk's pose, the chase kit's camera from it, and a world quad cut at a near depth as one strip of 3 to 5 records (`sh4der_fxcam.h`). A helper: draws nothing | v0.10 |
| [guard](effects/guard.md)<br>`sh4der_guard.h` | Drops zero-area triangles and never-compiled headers | v0.50 |
| [Large triangle split](effects/tri-split.md)<br>`sh4der_tri_split.h` | Cuts one large triangle into n by n smaller ones that cover the same area and keep its winding, so the PVR can sort them into tiles in another way | v0.10 |
| [shadow maps: placement](effects/psm.md)<br>`sh4der_psm.h` | Shadow map placement: where a uniform or perspective shadow map covers what the camera sees | v1.00 |
| [PVR-DMA download](effects/pvrx.md)<br>`sh4der_pvrx.h` | Video memory back to RAM by Holly's own DMA | v0.50 |
| [pvrx](effects/pvrx.md)<br>`sh4der_pvrx.h` | A layer over KallistiOS's PVR driver: polled waits, PVR-DMA download, TA error counts, Holly revision, user clip with its dummy | v0.50 |
| [PVR DMA transfer queue](effects/dmaq.md)<br>`sh4der_dmaq.h` | Copies textures between RAM and video memory in the background, one copy at a time and only between scenes, through the PVR's direct memory access (DMA) or channel 3 of the SH-4's DMA controller, so no copy runs while vertices are sent | v0.50 |
| [raytri](effects/raytri.md)<br>`sh4der_raytri.h` | A ray against a triangle: one kernel for the mesh bake and the ray bench | v0.50 |
| [tile cut](effects/tilecut.md)<br>`sh4der_tilecut.h` | A render pass through a tile table cut to the tiles drawn | v0.50 |
| user clip<br>`sh4der_pvrx.h` | The screen split by the PVR's user tile clip, as the suite's split code does it (Room shading, four ways, the lamp, the street demo's split); not the library's pvrx clip change, which stays PROTOTYPE | BETA | v0.50 |

## Related

- [Hardware ledger](hardware/README.md): where every label's evidence lives
- [Effects index](effects/README.md): one line for each effect
- [Recommended limits](limits/recommended-limits.md)
- [Frame budget: practices](limits/frame-budget.md): what each part costs in each frame
- [Open questions](open-questions.md): the OPEN items that cap the ALPHA rows
