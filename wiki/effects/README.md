---
title: "Effects index"
tags: [effect, index]
updated: 2026-12-06
sources: [README.md effect table, include/*.h]
---
# Effects index

**What you will learn:** what each effect and helper in the library does, in one line each, with a link to the page that shows how to use it.
**For:** anyone choosing an effect.

This page lists the effects and helpers in the library. Each row is one effect or helper, and a few rows cover two closely related headers. The left column is the effect's plain name, with its short code name in square brackets; the code name is the one used in file names such as `include/sh4der_glow.h`. Click a name to open its page, which says what it looks like, how to add it and which settings to start from.

A few words come up again and again. The **SH-4** is the Dreamcast's main processor. The **PVR** (PowerVR2) is its graphics chip, and the **TA** (tile accelerator) is the part of it that takes in triangles. A **vertex colour** is the colour stored at each corner of a triangle, which the PVR blends across it. A **render target** is a picture the PVR draws into video memory so it can be used as a texture afterwards. The [glossary](../glossary.md) explains these and the rest.

**Start with a goal.** [What do you want to make?](../start-here/what-do-you-want.md) groups these effects into six genres, each with starting settings: [light and glow](../start-here/genre-light-and-glow.md), [water and weather](../start-here/genre-water-and-weather.md), [shadows](../start-here/genre-shadows.md), [surfaces and materials](../start-here/genre-surfaces-and-materials.md), [camera and screen](../start-here/genre-camera-and-screen.md), [tools and safety](../start-here/genre-tools-and-safety.md).

**Names.** Many code names come from the first place an effect was used, not from the technique. [Names](names.md) gives what each module actually is and the other names people search for. How far along each part is lives in [maturity](../features.md).

| Effect | What it does |
|---|---|
| [A ray against a triangle [raytri]](raytri.md) | Tests whether a ray hits a triangle and how far away, without any slow divide; used by the mesh bake |
| [Bake tool [ao-bake]](aobake.md#how-to-add-it) | A tool that runs on your PC at build time and bakes corner shading over any list of triangles; it is covered on the baked corner shading page |
| [Baked corner shading [aobake]](aobake.md) | Darker corners and contact shadows, baked once into a byte per vertex at load by testing rays against boxes, spheres and a floor |
| [Baked shading over a mesh [aomesh]](aomesh.md) | Darker corners and contact shadows, baked once at load into a byte per vertex by testing rays against your own triangle mesh |
| [Block characters [boxfig]](boxfig.md) | A cartoon figure from boxes on a skeleton, with a grid of points on each face |
| [Camera shake [shake]](shake.md) | A camera jolt from an impact's strength, age and distance, and a launch kick |
| [Cat and mouse chase [chase]](chase.md) | A cat-and-mouse chase and its camera as a function of time |
| [Cloud deck [cloudvolume]](cloudvolume.md) | A layer of clouds you can fly through, worked out on the main processor by stepping along a ray for each pixel of a small picture |
| [Colour fringe [ca]](ca.md) | Colour fringes at the edges of the picture, like a cheap lens (chromatic aberration), made by drawing the finished picture again as a texture |
| [Corner darkening [ao]](ao.md) | Darkens creases and inside corners, worked out once when the model is baked, plus a cheap darkening of hollows read from the picture on screen |
| [Corner darkening look [aolook]](aolook.md) | A curve that makes baked corner shading easier to see (a helper) |
| [Cost sweep [costsweep]](costsweep.md) | Measures how much graphics chip time an effect takes at each setting over the same camera walk, and picks the setting that fits your budget (a helper) |
| [Crash and hang screen [fault]](fault.md) | When the program crashes or hangs, shows a report on the screen: the processor's registers, the chain of function calls, and the last notes the program left |
| [Dark shafts of light [shafts]](shafts.md) | Dark rays streaming away from a bright light, made from the dark shapes in the picture |
| [Depth fade [depthfade]](depthfade.md) | A halo that fades out where it meets the scene, from a depth map of the scene seen by the camera |
| [Dented ground [deform]](deform.md) | Ground that keeps a dent, such as footprints and tyre tracks in snow or mud, plus printed footprint marks |
| [Distance ramp [ramp]](ramp.md) | A linear 0..1 ramp between two distances (a helper) |
| [Drifting specks [motes]](motes.md) | Drifting specks such as dust or embers; nothing is stored for each speck, every position is worked out from the time |
| [Effect labels [fxlabel]](fxlabel.md) | The line on a result page that names each effect, says whether the main processor or the graphics chip does the work, and whether it is baked, a texture or worked out live |
| [Effect world [fxbase]](fxbase.md) | Where rain, snow, ash and embers fall, and how the wind moves them: wet and dry boxes with soft edges, a field fixed to the world |
| [Effect world camera for the scene [fxcam]](fxcam.md) | The rain's camera for your own ground and walls; the way a test camera's scripted walk faces (its yaw, the turn left or right, see [campath](campath.md)) turned into that camera's own convention; and a quad cut at the near plane |
| [Emitter [emit]](emit.md) | Rain, drizzle, snow, falling sparks, ash and rising embers from the effect world: streaks and specks, blended or added |
| [Exposure and grade [look]](look.md) | Lets the picture brighten or darken slowly like an eye getting used to the light, tints the whole picture with full-screen layers, and makes fog glow round bright lights |
| [Fake focus blur [focus]](focus.md) | Blurs what is out of focus by drawing a blurred copy of the picture over it, faded in and out by how see-through each vertex is |
| [Focus pull by texture blur [dofmip]](dofmip.md) | Blurs textures by distance: each polygon is told to use a smaller, blurrier copy of its texture (a mip level) the further it is from where the camera focuses |
| [Frame read [frame]](frame.md) | Reads the finished picture back at a grid of points, and marks each frame with a number |
| [Fur on a block animal [boxfur]](boxfur.md) | Fur on a mesh of boxes, with a blocky colour pattern per face cell; `sh4der_critter.h` holds the cat and mouse |
| [Glowing tubes [blade]](blade.md) | Makes a blade glow by brightening its vertex colours along light tubes, with a shape that blocks the light and a pulse that runs along it |
| [Ground colours [colour]](colour.md) | Works out each ground vertex's colour from two small tables, writing the results 32 bytes at a time for speed (a helper) |
| [Heat haze hexagons [hexheat]](hexheat.md) | Heat haze as a honeycomb of small hexagons fixed on the screen, each nudged by a smooth rising wave (2 pixels with the default hexagon size of 8 pixels; never more than 0.32 of the hexagon's size, which is 2.56 pixels at that size); the picture under them is drawn again into a strip of a render target |
| [Impacts [impact]](impact.md) | Dust, sparks and a hole for a bullet; a fireball, ring, debris and scorch for a rocket |
| [Inner light [holo]](holo.md) | An inner light in a translucent body that follows its breathing |
| [Light pools [pool]](pool.md) | Pools of light under lamps and soft blob shadows under cars, drawn as fans of triangles that fade at the edge |
| [Light through thin parts [sss]](sss.md) | Light shining through thin parts such as ears, leaves or fruit when the light is behind them, worked out for each vertex |
| [Lightning [bolt]](bolt.md) | Branching lightning strands that are redrawn in a new shape a few times a second |
| [Menu logic [menu]](menu.md) | The rules of a menu with no drawing: a list with headings the cursor skips, tabs, scrolling text, and a button that must be held |
| [Menu music [music]](music.md) | Tracks streamed from the disc, looping |
| [Mesh bloom [bloom]](bloom.md) | A soft glow drawn as extra triangles round a blade, and round glows made of rings for suns and lamps |
| [Mist bank [mist]](mist.md) | A fog bank with a shape, as upright translucent sheets |
| [Motion blur [trail]](trail.md) | Lays the previous frame over this one, for motion blur and for the edge smoothing of [taa](taa.md) |
| [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md) | Shadows of up to four moving objects from one light: the graphics chip draws them into a 128 x 128 shadow map that is kept between frames, rendering only the map's own 32 x 32 pixel tiles of the PVR's tile table (the list of screen squares it draws, see [tilecut](tilecut.md)), cut at the map's first row |
| [Normal map [normalmap]](normalmap.md) | Bumpy-looking surfaces under a moving light: a normal map (a texture that stores which way each spot of the surface faces) lit by several blended passes |
| [Off-screen skip [viewcull]](viewcull.md) | Leaves out a box or a block of ground that is wholly off the screen, before any work is spent on it (a helper) |
| [Old film wear [film]](film.md) | Old projector wear: flicker, scratches, dust, gate weave |
| [Paving texture [ground]](ground.md) | A paving slab texture made at load from a seed number: 64 x 64 pixels, 16-bit colour, and it repeats without a seam both ways |
| [Planar reflection [pl4nar]](pl4nar.md) | Reflections in a flat surface such as a wet road: the world is drawn mirrored into a small render target, then laid over the surface |
| [Puddles [puddle]](puddle.md) | Wet patches that fill in the rain and dry after, with rings where drops land |
| [PVR extras [pvrx]](pvrx.md) | Extras on top of KallistiOS's graphics driver: a wait for the end of a render that wakes up at once, a copy from video memory to RAM by DMA, counts of the tile accelerator's errors, the graphics chip's revision number, and a change of the clip rectangle |
| [QR test page [qrpage]](qrpage.md) | A page of QR codes with known contents, shown on a result page and read back from a photograph to check the screen |
| [Rain splashes [splash]](splash.md) | Little crowns of water where rain lands, from the emitter's own drops and a few extra |
| [Result pages [page]](page.md) | Result pages for the console tests: text with a checksum line (so a photo of the screen can be checked) and graphs, drawn straight into the screen after the graphics chip is shut down |
| [Rising lights [rise]](rise.md) | Lights that lift off, drift up and become stars |
| [Screen bloom [glow]](glow.md) | Bright parts of the picture glow, from a small copy of the frame that keeps only the bright parts; also a wide halo, a darkening layer and rays from the sun |
| [Screen filters [visor]](visor.md) | Night, amber and thermal visor looks |
| [Screen overlays [lens]](lens.md) | Layers drawn over the picture: dark corners (a vignette), film grain, wedges that show where a hit came from, and a full-screen flash |
| [Screen spotlight [torch]](torch.md) | A flashlight carved on screen, with fog bent to black |
| [Screen warp [warp]](warp.md) | Draws the finished picture again through a bent grid of triangles: a shockwave, heat haze, an underwater wobble, a speed blur, big pixels, or a dither pattern |
| [Send checks [guard]](guard.md) | Safety checks before sending: drops triangles with no area on screen, and refuses a polygon header (the settings block sent before a group of triangles) that was never compiled |
| [Shadow fade by distance [distfade]](distfade.md) | Fades a layer laid over the ground (such as a shadow) out with distance from the camera, and skips the ground squares past the fade |
| [Shared parts [core]](core.md) | Small pieces the other effects share: a soft edge (the feather), a glowing tube and a shape that blocks it, a tracker that follows a body's breathing, a glint, a colour ramp, and helpers around SH4ZAM, the separate maths library (by Falco Girgis) that every effect uses for square roots, sines, matrices and the like |
| [Sharp slanted textures [fakeaf]](fakeaf.md) | Keeps textures on the ground sharp at a slant (fake anisotropic filtering): each polygon picks a sharper texture level by how steeply it is seen, with stretched copies of the texture for distance bands |
| [Shell fur [fur]](fur.md) | Hair on a mesh from stacked, fainter copies of it |
| [Skateboard run [skate]](skate.md) | A skater's push, roll, hop and kickflip as a function of the clock |
| [Sky shading [aosky]](aosky.md) | Darkens places that see little of the sky, drawn into the same render target as the sun's shadow |
| [Smooth edges over time [taa]](taa.md) | The maths for smoothing jagged edges by blending each frame with the one before (temporal anti-aliasing): the small camera shake, how much of the old frame to keep, and how to shift it when the camera pans |
| [Soft character shadows [sh4dow]](sh4dow.md) | Soft shadows on characters: their limbs shade their own body, and a soft dark patch sits under each foot. A separate, experimental header (`include/sh4dow_heightfield.h`) shades ground where hills block the sun |
| [Soft edges for light [softfade]](softfade.md) | Soft edges for light: a glow, a pool or a beam fades out where it meets a wall or floor that you describe to the library |
| [Sparks and tracers [spark]](spark.md) | Sparks and tracers: up to 24 short-lived glowing quads that always face the camera and add their light to the picture |
| [Split screen [split]](split.md) | A screen split into a left and a right half by a divider you move with the triggers, in steps of 32 pixels |
| [Store-queue vertex sender [sqsend]](../methods/sq-vertex-submit.md) | Sends a model's or a ground strip's vertices to the graphics chip through the main processor's two 32-byte write buffers (store queues) instead of KallistiOS's `pvr_prim` |
| [Sun shadow map [psm]](psm.md) | Where to place a sun's shadow map so it covers what the camera sees, and two ways to draw it: by the main processor or by the graphics chip |
| [Tape wobble [timebase]](timebase.md) | The bent, wobbly picture of an old video tape: each screen row shifted sideways by its own amount |
| [Test camera walk [campath]](campath.md) | A test camera's moves, worked out from the frame number alone, so every run is the same (a helper) |
| [Test disc menu [suite]](suite.md) | One disc with a menu and many test programs, and a way back to the menu after each one |
| [Texture ripple [uvwarp]](uvwarp.md) | Makes a texture ripple by moving each vertex's texture position by an amount read from a small scrolling table |
| [Tile-cut pass [tilecut]](tilecut.md) | Makes the graphics chip render only the part of the screen a small render target needs, instead of the whole screen's tiles (the tile table is its list of 32 x 32 pixel squares) |
| [Timed run [waitrun]](waitrun.md) | A live demo that ends on a results page after a timed run |
| [Water waves [water]](water.md) | Moving waves, small ripples on the surface, more reflection at low angles (the Fresnel effect), the reflected direction, and light shining through the tops of the waves |

## Related

- [Call orders](../start-here/call-orders.md)
- [Budgets](../limits/budgets.md), [recommended limits](../limits/recommended-limits.md)
- [Open questions](../open-questions.md)
