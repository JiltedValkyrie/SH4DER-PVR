---
title: Effects index
tags: [effect, index]
updated: 2026-12-06
sources: [README.md effect table, include/*.h]
---
# Effects index

**What you will learn:** every effect and helper in the library in one line, with a link to the page that shows how to use it.
**For:** anyone choosing an effect.

**Start with a goal.** [What do you want to make?](../start-here/what-do-you-want.md) groups these effects into six genres, each with starting settings: [light and glow](../start-here/genre-light-and-glow.md), [water and weather](../start-here/genre-water-and-weather.md), [shadows](../start-here/genre-shadows.md), [surfaces and materials](../start-here/genre-surfaces-and-materials.md), [camera and screen](../start-here/genre-camera-and-screen.md), [tools and safety](../start-here/genre-tools-and-safety.md).

**Names.** Many names here come from a first use, not the technique. [Names](names.md) gives what each module actually is and the other names people search for. How far along each part is lives in [maturity](../status/maturity.md).

| Effect | What it does |
|---|---|
| [Shared parts [core]](core.md) | Shared parts: feather, tube and blocker, breath tracker, glint, colour ramp, SH4ZAM helpers |
| [Glowing tubes [blade]](blade.md) | Light tubes, a blocker and a pulse in vertex colours, for a glowing blade |
| [Inner light [holo]](holo.md) | An inner light in a translucent body that follows its breathing |
| [Mesh bloom [bloom]](bloom.md) | Feathered glow polygons round a blade; ring glows for suns and lamps |
| [Water waves [water]](water.md) | Waves, ripple normals, Fresnel, reflected direction, crest transmission |
| [Exposure and grade [look]](look.md) | Eye adaptation, a grade as full-screen layers, fog glare |
| [Frame read [frame]](frame.md) | Reads the frame back on a grid; stamps each frame with a number |
| [Smooth edges over time [taa]](taa.md) | Jitter, history weight and pan shift for temporal AA |
| [Screen bloom [glow]](glow.md) | Screen bloom from a small bright map; halo, darken layer, god rays |
| [Screen warp [warp]](warp.md) | The frame through a mesh: shockwave, heat haze, wobble, blur, pixelate, dither |
| [Motion blur [trail]](trail.md) | The frame before over this one: motion blur and the TAA blend |
| [Screen overlays [lens]](lens.md) | Vignette, film grain, hit wedges, flash |
| [Fake focus blur [focus]](focus.md) | Fake depth of field through a vertex-alpha mask |
| [Focus pull by texture blur [dofmip]](dofmip.md) | Depth-driven focus blur: a mip bias a polygon from its distance to a focus plane |
| [Screen filters [visor]](visor.md) | Night, amber and thermal visor looks |
| [Screen spotlight [torch]](torch.md) | A flashlight carved on screen, with fog bent to black |
| [Send checks [guard]](guard.md) | Drops zero-area triangles and uncompiled headers |
| [Normal map [normalmap]](normalmap.md) | Blended passes that simulate complex surface details when a dynamic light source hits a surface with a normal map. |
| [Light through thin parts [sss]](sss.md) | Back-lit transmission, per vertex |
| [Texture ripple [uvwarp]](uvwarp.md) | Per-vertex texture offset from a small scrolling table |
| [Shell fur [fur]](fur.md) | Hair on a mesh from stacked, fainter copies of it |
| [Block characters [boxfig]](boxfig.md) | A cartoon figure from boxes on a skeleton, with a grid of points on each face |
| [Skateboard run [skate]](skate.md) | A skater's push, roll, hop and kickflip as a function of the clock |
| [Camera shake [shake]](shake.md) | A camera jolt from an impact's strength, age and distance, and a launch kick |
| [Impacts [impact]](impact.md) | Dust, sparks and a hole for a bullet; a fireball, ring, debris and scorch for a rocket |
| [Effect world [fxbase]](fxbase.md) | Where rain, snow, ash and embers fall, and how the wind moves them: wet and dry boxes with soft edges, a field fixed to the world |
| [Emitter [emit]](emit.md) | Rain, drizzle, snow, falling sparks, ash and rising embers from the effect world: streaks and specks, blended or added |
| [Rain splashes [splash]](splash.md) | Little crowns of water where rain lands, from the emitter's own drops and a few extra |
| [Puddles [puddle]](puddle.md) | Wet patches that fill in the rain and dry after, with rings where drops land |
| [Effect world camera for the scene [fxcam]](fxcam.md) | The rain's camera for your own ground and walls, a walk's yaw turned into it, and a quad cut at the near plane |
| [Fur on a block animal [boxfur]](boxfur.md) | Fur on a mesh of boxes, a blocky pattern a face cell; `sh4der_critter.h` holds the cat and mouse |
| [Cat and mouse chase [chase]](chase.md) | A cat-and-mouse chase and its camera as a function of time |
| [Menu music [music]](music.md) | Tracks streamed from the disc, looping |
| [Sparks and tracers [spark]](spark.md) | A pool of 24 additive camera-facing quads |
| [Lightning [bolt]](bolt.md) | Branching lightning strands that re-roll |
| [Drifting specks [motes]](motes.md) | Stateless drifting specks |
| [Planar reflection [pl4nar]](pl4nar.md) | Planar reflection through a small render target |
| [Light pools [pool]](pool.md) | Light pools and blob shadows as fading fans |
| [softfade](softfade.md) | Soft edges for light: a glow, a pool or a beam fades at a wall the SH-4 knows |
| [page](page.md) | Result pages for the console tests: text with a CRC line, graphs, drawn after the PVR is shut down |
| [fxlabel](fxlabel.md) | The effect label line: each effect by its name, who does the work and when |
| [PVR extras [pvrx]](pvrx.md) | A woken render-done wait, a video memory copy by DMA, tile accelerator error counts, the Holly revision, a user clip change |
| [Timed run [waitrun]](waitrun.md) | A live demo that ends on a results page after a timed run |
| [qrpage](qrpage.md) | The QR test set on result pages, read back from a photograph |
| [Distance ramp [ramp]](ramp.md) | A linear 0..1 ramp between two distances (a helper) |
| [Off-screen skip [viewcull]](viewcull.md) | Leaves out a box or a block of ground that is wholly off the screen before it is placed (a helper) |
| [Shadow fade by distance [distfade]](distfade.md) | A ground layer faded out by distance from the eye, the cells past the fade left out |
| [Corner darkening look [aolook]](aolook.md) | A curve that makes baked corner shading read plainly (a helper) |
| [Test camera walk [campath]](campath.md) | A test camera's moves as a pure function of the frame (a helper) |
| [Cost sweep [costsweep]](costsweep.md) | An effect's own PVR time at each setting over the same camera walk, and the setting inside a budget (a helper) |
| [Ground colours [colour]](colour.md) | A vertex's colour from two small tables, the output written a whole cache line at a time (a helper) |
| [Crash and hang screen [fault]](fault.md) | A report on the screen for an exception or a hang: registers, calls, breadcrumbs |
| [Split screen [split]](split.md) | A movable divider for a left and a right half (tile columns, held triggers) |
| [Tile-cut pass [tilecut]](tilecut.md) | A render target pass through a tile table its own size |
| [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md) | Route A as a library pass: four casters, one light, a held 128 map, the tile cut at a row origin |
| [Sun shadow map [psm]](psm.md) | Shadow map placement; the SH-4 and PVR map routes |
| [Corner darkening [ao]](ao.md) | Crease darkening (bake) and a screen cavity cue |
| [Baked corner shading [aobake]](aobake.md) | Baked ambient occlusion against exact shapes, at load (the console bake) |
| [fakeaf](fakeaf.md) | Fake anisotropic filtering: a mip bias a polygon by slope, and distance ranges with stretched copies |
| [ground](ground.md) | A paving slab texture made at load from a seed (64 x 64 RGB565, tiles both ways) |
| [aomesh](aomesh.md) | Baked ambient occlusion over a triangle mesh, at load |
| [A ray against a triangle [raytri]](raytri.md) | One ray-triangle kernel shared by the mesh bake and the ray bench: a distance by the reciprocal form, a hit with no divide |
| [Test disc menu [suite]](suite.md) | A menu and many test programs on one disc, with a way back after each |
| [Menu logic [menu]](menu.md) | Menu rules with nothing drawn: a list with headings, tabs, a scrolled text, a held button |
| [Sky shading [aosky]](aosky.md) | Occlusion of the sky drawn into the sun's shadow target |
| [Bake tool [ao-bake]](aobake.md#how-to-add-it) | Host build tool: baked occlusion over any triangle list, covered on the baked corner shading page |
| [Colour fringe [ca]](ca.md) | The frame texture and chromatic aberration |
| [Dark shafts of light [shafts]](shafts.md) | Dark shapes cast away from a light |
| [Soft character shadows [sh4dow]](sh4dow.md) | Soft character shadows by limb columns, foot cones and a heightfield sun, in this library |
| [Dented ground [deform]](deform.md) | Ground that keeps a dent: footprints and tracks, plus decal prints |
| [Mist bank [mist]](mist.md) | A fog bank with a shape, as upright translucent sheets |
| [Rising lights [rise]](rise.md) | Lights that lift off, drift up and become stars |
| [Old film wear [film]](film.md) | Old projector wear: flicker, scratches, dust, gate weave |
| [Tape wobble [timebase]](timebase.md) | A video tape's bent picture: one sideways shift a row, drawn as bands of the frame texture |
| [Heat haze hexagons [hexheat]](hexheat.md) | Heat haze as a honeycomb of small hexagons fixed on the screen, each nudged 2 pixels by default, never more than 2.56 at the default scale, by a smooth rising wave; the picture comes from a band of a render target |
| [Store-queue vertex sender [sqsend]](../methods/sq-vertex-submit.md) | Sends a model's or a ground strip's vertices to the PVR through the SH-4's two store queues instead of `pvr_prim`; for passes of hundreds of vertices or more |
| [Cloud deck [cloudvolume]](cloudvolume.md) | A ray-marched cloud deck you fly through |

## Related

- [Call orders](../start-here/call-orders.md)
- [Budgets](../limits/budgets.md), [recommended limits](../limits/recommended-limits.md)
- [Open questions](../open-questions.md)
