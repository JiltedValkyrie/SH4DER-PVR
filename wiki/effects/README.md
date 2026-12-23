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
| [Ambient Occlusion Contrast Curve](aolook.md) | A curve that makes baked corner shading easier to see (a helper) |
| [Ambient Occlusion: Crease and Screen-Space](ao.md) | Darkens creases and inside corners, worked out once when the model is baked, plus a cheap darkening of hollows read from the picture on screen |
| [Bake tool [ao-bake]](aobake.md#how-to-add-it) | A tool that runs on your PC at build time and bakes corner shading over any list of triangles; it is covered on the baked corner shading page |
| [Baked Ambient Occlusion: Boxes, Spheres and Ground](aobake.md) | Darker corners and contact shadows, baked once into a byte per vertex at load by testing rays against boxes, spheres and a floor |
| [Baked shading over a mesh [aomesh]](aomesh.md) | Darker corners and contact shadows, baked once at load into a byte per vertex by testing rays against your own triangle mesh |
| [Turning objects from pre-drawn views (baked views)](bakeview.md) | Spin lots of small rigid objects (ships, crates, pickups) with almost no SH-4 work: each object is drawn once from a set of angles, and the PVR's texture filter blends the nearest views to fill in the angle between |
| [Blade Glow](blade.md) | Makes a blade glow by brightening its vertex colours along light tubes, with a shape that blocks the light and a pulse that runs along it |
| [Block characters [boxfig]](boxfig.md) | A cartoon figure from boxes on a skeleton, with a grid of points on each face |
| [PVR lighting: a model's faces lit without the SH-4](bumplit.md) | A model's faces lit by the PVR into a small picture they sample, so the SH-4 works out no face's light |
| [Metaballs: Blobs Joined by an Alpha Threshold](blobs.md) | Soft blobs added up by the PVR in a render target and cut at a level by the alpha threshold, so they join and part like lava or slime |
| [Bloom and God Rays](glow.md) | Bright parts of the picture glow, from a small copy of the frame that keeps only the bright parts; also a wide halo, a darkening layer and rays from the sun |
| [Bullet and Rocket Impacts](impact.md) | Dust, sparks and a hole for a bullet; a fireball, ring, debris and scorch for a rocket |
| [Camera Shake](shake.md) | A camera jolt from an impact's strength, age and distance, and a launch kick |
| [Canopy / Leaf-Shadow Projection](canopy_proj.md) | Scrolling orthographic dappled sunlight or cloud shadows across opaque geometry in one multiplicative pass |
| [Cat and mouse chase [chase]](chase.md) | A cat-and-mouse chase and its camera as a function of time |
| [Voronoi Cells from the Depth Test](cells.md) | A moving cell pattern (ice floes, cracked mud, scales) drawn by the PVR's depth test from one cone per point, with seams from the fog table |
| [Cloud deck [cloudvolume]](cloudvolume.md) | A layer of clouds you can fly through, worked out on the main processor by stepping along a ray for each pixel of a small picture |
| [Colour Clamp and Screen Blend: a Floor and a Ceiling on Every Pixel](clampblend.md) | A floor and a ceiling on every pixel of the world (a film-print grade, tinted shadows that never go black) through the PVR's colour clamp, glows that overlap without clipping through the screen blend, and a bright pass as three layers |
| [Colour fringe [ca]](ca.md) | Colour fringes at the edges of the picture, like a cheap lens (chromatic aberration), made by drawing the finished picture again as a texture |
| [Cost sweep [costsweep]](costsweep.md) | Measures how much graphics chip time an effect takes at each setting over the same camera walk, and picks the setting that fits your budget (a helper) |
| [Crash and hang screen [fault]](fault.md) | When the program crashes or hangs, shows a report on the screen: the processor's registers, the chain of function calls, and the last notes the program left |
| [Curved World](curve.md) | Makes a flat world look like the top of a small planet: each ground vertex is lowered by its squared distance from the camera, so the far ground falls away and the horizon curves (a helper) |
| [Deformable Ground](deform.md) | Ground that keeps a dent, such as footprints and tyre tracks in snow or mud, plus printed footprint marks |
| [Surface Decal Ring Buffer](decal.md) | Fixed 64-entry ring-buffer decal projector for footprints, bullet marks, knife scars, and mud prints |
| [Depth fade [depthfade]](depthfade.md) | A halo that fades out where it meets the scene, from a depth map of the scene seen by the camera |
| [Depth of Field by Mip Bias](dofmip.md) | Blurs textures by distance: each polygon is told to use a smaller, blurrier copy of its texture (a mip level) the further it is from where the camera focuses |
| [Depth of Field](focus.md) | Blurs what is out of focus by drawing a blurred copy of the picture over it, faded in and out by how see-through each vertex is |
| [Distance Fade](distfade.md) | Fades a layer laid over the ground (such as a shadow) out with distance from the camera, and skips the ground squares past the fade |
| [Distance Ramp](ramp.md) | A linear 0..1 ramp between two distances (a helper) |
| [Divide by Interpolation: Many Divides Worked Out by the Texture Unit](quaddiv.md) | Many divides per frame worked out by the PVR: each one a one-pixel triangle whose texture coordinate the chip corrects for perspective, read back from a render target as numbers, to one part in 1,024 or, with a second pass, 8,192 |
| [Dust and Embers](motes.md) | Drifting specks such as dust or embers; nothing is stored for each speck, every position is worked out from the time |
| [Effect labels [fxlabel]](fxlabel.md) | The line on a result page that names each effect, says whether the main processor or the graphics chip does the work, and whether it is baked, a texture or worked out live |
| [Effect World Camera](fxcam.md) | The rain's camera for your own ground and walls; the way a test camera's scripted walk faces (its yaw, the turn left or right, see [campath](campath.md)) turned into that camera's own convention; and a quad cut at the near plane |
| [Effect World](fxbase.md) | Where rain, snow, ash and embers fall, and how the wind moves them: wet and dry boxes with soft edges, a field fixed to the world |
| [Eye Adaptation and Colour Grading](look.md) | Lets the picture brighten or darken slowly like an eye getting used to the light, tints the whole picture with full-screen layers, and makes fog glow round bright lights |
| [Film Grain and Wear](film.md) | Old projector wear: flicker, scratches, dust, gate weave |
| [Film Negatives: the Picture Inverted by One Polygon's Blend](negative.md) | The picture under one see-through polygon turned negative by the PVR's blend: fully, part way, one channel, or orange like colour-negative film, in any shape |
| [Flashlight](torch.md) | A flashlight carved on screen, with fog bent to black |
| [Fog Table Curves: Haze by Any Curve, Light Shafts That Fade, and a Vertex-Fog Flash](fogcurve.md) | The fog table filled with a curve of distance: haze, haze in layers, rings that rush in; fog mode 2 for haze sheets and sunbeams that fade as the camera flies into them; per-vertex fog for a hit flash |
| [Foliage Sway & Actor Bend](foliage.md) | Wind-swaying grass and brush with up to four actor bend spheres and near/far aiming fade |
| [Optical Sun Lens Flare](lensflare.md) | Multi-element additive sun lens flare along the sun-to-centre axis with edge fade |
| [Refraction Mesh / Optical Camouflage](refract_mesh.md) | Normal-perturbed screen-space refraction with Fresnel `oargb` edge rim |
| [Camera-Wrapped 3D Rain & Petals [rain]](rain.md) | Stateless toroidal weather particle emitter for rain streaks, snow, and drifting petals |
| [Screen-Space Lens Droplets & Streaks [lensdrop]](lensdrop.md) | Stateless hash-driven screen-space water droplets with UV refraction offsets and sliding streaks |
| [Frame Readback](frame.md) | Reads the finished picture back at a grid of points, and marks each frame with a number |
| [Frustum Culling](viewcull.md) | Leaves out a box or a block of ground that is wholly off the screen, before any work is spent on it (a helper) |
| [Fur on a block animal [boxfur]](boxfur.md) | Fur on a mesh of boxes, with a blocky colour pattern per face cell; `sh4der_critter.h` holds the cat and mouse |
| [Ground colours [colour]](colour.md) | Works out each ground vertex's colour from two small tables, writing the results 32 bytes at a time for speed (a helper) |
| [Heat Haze](hexheat.md) | Heat haze as a honeycomb of small hexagons fixed on the screen, each nudged by a smooth rising wave (2 pixels with the default hexagon size of 8 pixels; never more than 0.32 of the hexagon's size, which is 2.56 pixels at that size); the picture under them is drawn again into a strip of a render target |
| [High scores [hiscore]](hiscore.md) | A game's best scores in a table saved on the memory card, with a picture for the card's small screen (a helper) |
| [Hologram Inner Light](holo.md) | An inner light in a translucent body that follows its breathing |
| [Light Pools and Blob Shadows](pool.md) | Pools of light under lamps and soft blob shadows under cars, drawn as fans of triangles that fade at the edge |
| [Light Rings: Waves Moved by One Number per Polygon](ripple.md) | Rings of light that run across a surface (rain rings, a scan ring, a turning spiral) from one fixed texture and one number per polygon, drawn by the PVR |
| [Large Triangle Split](tri-split.md) | Cuts one large triangle into smaller ones that cover the same area, so the PVR can sort them into tiles in another way (a helper) |
| [Lightning [bolt]](bolt.md) | Branching lightning strands that are redrawn in a new shape a few times a second |
| [Menu logic [menu]](menu.md) | The rules of a menu with no drawing: a list with headings the cursor skips, tabs, scrolling text, and a button that must be held |
| [Menu music [music]](music.md) | Tracks streamed from the disc, looping |
| [Mesh Bloom](bloom.md) | A soft glow drawn as extra triangles round a blade, and round glows made of rings for suns and lamps |
| [Mip-Level Masks and 2-D Curves: Ground That Changes with Distance, Beams Shaped by a Table](mipmask.md) | Ground whose texture holds a different picture at each mip level, so the chip's own choice of level per pixel turns grass into sand into haze as it recedes; and beams of any shape (slats, rays, rings) from one quad whose texture is a table read at two interpolated values. Header only. |
| [Modifier Volumes: Closed Shapes That Mark the Pixels Inside Them](modbox.md) | Closed prisms the PVR tests every pixel against, for no fill: card puppets' shadows that bend exactly over every step and edge, or a mask with the shape of any closed solid |
| [Motion Blur](trail.md) | Lays the previous frame over this one, for motion blur and for the edge smoothing of [taa](taa.md) |
| [Normal Mapping](normalmap.md) | Bumpy-looking surfaces under a moving light: a normal map (a texture that stores which way each spot of the surface faces) lit by several blended passes |
| [Particle Emitter](emit.md) | Rain, drizzle, snow, falling sparks, ash and rising embers from the effect world: streaks and specks, blended or added |
| [Pass colours](passcol.md) | A debugging view: every tagged draw in its own flat colour, so a missing pass, a gap or a wrong order shows at a glance, and a pixel read back gives the draw's number; a second view counts see-through layers |
| [Paving texture [ground]](ground.md) | A paving slab texture made at load from a seed number: 64 x 64 pixels, 16-bit colour, and it repeats without a seam both ways |
| [Planar Reflection](pl4nar.md) | Reflections in a flat surface such as a wet road: the world is drawn mirrored into a small render target, then laid over the surface |
| [Puddles](puddle.md) | Wet patches that fill in the rain and dry after, with rings where drops land |
| [PVR DMA Transfer Queue](dmaq.md) | One queue that owns the PVR's DMA channel: textures move between RAM and video memory in the background, only between a scene's finish and the next scene's begin |
| [PVR Extensions](pvrx.md) | Extras on top of KallistiOS's graphics driver: a wait for the end of a render that wakes up at once, a copy from video memory to RAM by DMA, counts of the tile accelerator's errors, the graphics chip's revision number, and a change of the clip rectangle |
| [QR test page [qrpage]](qrpage.md) | A page of QR codes with known contents, shown on a result page and read back from a photograph to check the screen |
| [Rain Splashes](splash.md) | Little crowns of water where rain lands, from the emitter's own drops and a few extra |
| [Reset buttons [reset]](reset.md) | Hold A, B, X, Y and Start on any controller to end the program and go back to the loader, with the fault catcher turned off first (a helper) |
| [Result pages [page]](page.md) | Result pages for the console tests: text with a checksum line (so a photo of the screen can be checked) and graphs, drawn straight into the screen after the graphics chip is shut down |
| [Rising Lights](rise.md) | Lights that lift off, drift up and become stars |
| [Screen Distortion](warp.md) | Draws the finished picture again through a bent grid of triangles: a shockwave, heat haze, an underwater wobble, a speed blur, big pixels, or a dither pattern |
| [Screen filters [visor]](visor.md) | Night, amber and thermal visor looks |
| [Shadow Maps: Drawn by the PVR](psm-route-a.md) | Shadows of up to four moving objects from one light: the graphics chip draws them into a 128 x 128 shadow map that is kept between frames, rendering only the map's own 32 x 32 pixel tiles of the PVR's tile table (the list of screen squares it draws, see [tilecut](tilecut.md)), cut at the map's first row |
| [Shadow Maps](psm.md) | Where to place a sun's shadow map so it covers what the camera sees, and two ways to draw it: by the main processor or by the graphics chip |
| [Shadow Shafts](shafts.md) | Dark rays streaming away from a bright light, made from the dark shapes in the picture |
| [Shared parts [core]](core.md) | Small pieces the other effects share: a soft edge (the feather), a glowing tube and a shape that blocks it, a tracker that follows a body's breathing, a glint, a colour ramp, and helpers around SH4ZAM, the separate maths library (by Falco Girgis) that every effect uses for square roots, sines, matrices and the like |
| [Sharp slanted textures [fakeaf]](fakeaf.md) | Keeps textures on the ground sharp at a slant (fake anisotropic filtering): each polygon picks a sharper texture level by how steeply it is seen, with stretched copies of the texture for distance bands |
| [Shell Fur](fur.md) | Hair on a mesh from stacked, fainter copies of it |
| [Skateboard run [skate]](skate.md) | A skater's push, roll, hop and kickflip as a function of the clock |
| [Sky Ambient Occlusion](aosky.md) | Darkens places that see little of the sky, drawn into the same render target as the sun's shadow |
| [Soft Character Shadows](sh4dow.md) | Soft shadows on characters: their limbs shade their own body, and a soft dark patch sits under each foot. A separate, experimental header (`include/sh4dow_heightfield.h`) shades ground where hills block the sun |
| [Soft Light Edges](softfade.md) | Soft edges for light: a glow, a pool or a beam fades out where it meets a wall or floor that you describe to the library |
| [Sparks and Tracers](spark.md) | Sparks and tracers: up to 24 short-lived glowing quads that always face the camera and add their light to the picture |
| [Split screen [split]](split.md) | A screen split into a left and a right half by a divider you move with the triggers, in steps of 32 pixels |
| [Store-queue vertex sender [sqsend]](../methods/sq-vertex-submit.md) | Sends a model's or a ground strip's vertices to the graphics chip through the main processor's two 32-byte write buffers (store queues) instead of KallistiOS's `pvr_prim` |
| [Submission Guards](guard.md) | Safety checks before sending: drops triangles with no area on screen, and refuses a polygon header (the settings block sent before a group of triangles) that was never compiled |
| [Subsurface Scattering](sss.md) | Light shining through thin parts such as ears, leaves or fruit when the light is behind them, worked out for each vertex |
| [Tape Wobble](timebase.md) | The bent, wobbly picture of an old video tape: each screen row shifted sideways by its own amount |
| [Temporal Anti-Aliasing](taa.md) | The maths for smoothing jagged edges by blending each frame with the one before (temporal anti-aliasing): the small camera shake, how much of the old frame to keep, and how to shift it when the camera pans |
| [Test camera walk [campath]](campath.md) | A test camera's moves, worked out from the frame number alone, so every run is the same (a helper) |
| [Test disc menu [suite]](suite.md) | One disc with a menu and many test programs, and a way back to the menu after each one |
| [Tile-Cut Render Pass](tilecut.md) | Makes the graphics chip render only the part of the screen a small render target needs, instead of the whole screen's tiles (the tile table is its list of 32 x 32 pixel squares) |
| [Timed run [waitrun]](waitrun.md) | A live demo that ends on a results page after a timed run |
| [VHS Playback](vhs.md) | A still picture, such as a title screen, played as a worn video tape shows it: swaying rows, a jump at the bottom, a slight colour smear, faint wear, and now and then a tracking slip |
| [UV Distortion](uvwarp.md) | Makes a texture ripple by moving each vertex's texture position by an amount read from a small scrolling table |
| [Vignette, Film Grain and Flash](lens.md) | Layers drawn over the picture: dark corners (a vignette), film grain, wedges that show where a hit came from, and a full-screen flash |
| [Volumetric Fog Bank](mist.md) | A fog bank with a shape, as upright translucent sheets |
| [Water](water.md) | Moving waves, small ripples on the surface, more reflection at low angles (the Fresnel effect), the reflected direction, and light shining through the tops of the waves |
| [X-Ray Silhouettes Behind Cover](xray.md) | A model's skeleton or ghost shown only where a wall or fence covers it, from the order of depth tests in the opaque list |

## Related

- [Call orders](../start-here/call-orders.md)
- [Budgets](../limits/budgets.md), [recommended limits](../limits/recommended-limits.md)
- [Open questions](../open-questions.md)
