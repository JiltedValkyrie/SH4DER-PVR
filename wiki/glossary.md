---
title: Glossary
tags: [glossary]
updated: 2026-12-06
sources: [demo/psm/PVR_FEATURES.md, demo/psm/POLLY2_NOTES.md, AGENTS.md, include/sh4der_frame.h, include/sh4der_trail.h, include/sh4der_blade.h, include/sh4der_pvrx.h, include/sh4der_tilecut.h, include/sh4der_dofmip.h, include/sh4der_film.h, include/sh4der_ca.h, include/sh4der_taa.h, include/sh4der_torch.h]
---
# Glossary

**What you will learn:** what the words on these pages mean.
**For:** everyone, and especially readers new to the Dreamcast.

These are short definitions in our own words. Where a term has an entry in the hardware ledger (our record of hardware facts: those measured on a real console, those from the manuals, and those reported by others, each marked as such), the [hardware ledger](hardware/README.md) holds the facts about it.

## The machine

- **Dreamcast**: Sega's game console. It is made of:
  - an SH-4 main processor;
  - a PowerVR2 graphics chip, which sits inside a larger chip called Holly;
  - an AICA sound chip;
  - three kinds of memory: 16 MB of main RAM, 8 MB of video RAM and 2 MB of sound RAM.
- **SH-4**: the console's main processor, a Hitachi SH7750-series chip running at 200 MHz. Its FPU (floating-point unit, the part that does maths on numbers with a fractional part) is fast for single-precision numbers. It also has:
  - an 8 KB instruction cache and a 16 KB operand cache (the cache for data). Both are direct-mapped, which means each memory address can sit in only one place in the cache (Sega, *System Architecture*, Table 2-4);
  - two 32-byte store queues, which are write buffers (see "Store queue" below).
- **Holly**: Sega's chip that holds the PowerVR2 core, the tile accelerator and the logic for the system bus (the wiring that carries data between the parts of the console).
- **PVR, PowerVR2, CLX2**: three names for the graphics core. It draws the screen in tiles of 32 × 32 pixels, and keeps each tile's depth and colour on the chip while it works on that tile.
- **TA (tile accelerator)**: the part of the PVR that takes polygons from the SH-4 and sorts them into lists in video memory, one list for each tile.
- **ISP**: the stage of the PVR that decides which polygon is visible at each pixel, using the depth test and coverage.
- **TSP**: the stage of the PVR that works out the colour of a pixel once it is known to be visible. It applies the texture, the colour, the fog and the blending.
- **AICA**: the sound chip. Its manual is Yamaha and Sega's *AICA Sound-block User's Manual*. It contains an ARM7DI processor, 64 voices (sounds that can play at the same time) and a DSP (a processor that does multiply-and-add maths on each sound sample, which sound effects use). See the [AICA ledger](hardware/ledger-aica.md).
- **ARM7DI**: the sound chip's own processor. It follows architecture ARMv3 and runs ARM instructions only, so it has no Thumb mode, no 16-bit load or store and no 64-bit multiply (see the ledger).
- **G2**: the bus (the data path) that joins Holly to the sound chip and to expansion devices. It is slow, and every device on it shares it.
- **KallistiOS (KOS)**: the open-source Dreamcast operating system and library that this project builds on.
- **SH4ZAM**: a separate maths library for the SH-4 by Falco Girgis (MIT licence). This library does every square root, sine, cosine, dot product and matrix step through it, so every program that uses this library links SH4ZAM as well. On a PC (for the tests) the same calls run on SH4ZAM's plain software version.
- **XMTRX**: a second set of 16 floating-point registers on the SH-4 that holds one 4 × 4 matrix. SH4ZAM loads a matrix there so it can transform many points quickly. Many calls in this library load their own matrix into it, so load yours again afterwards.
- **FTRV**: the SH-4 instruction that multiplies four numbers (a point or a direction) by the matrix in XMTRX, in one step.
- **FIPR**: the SH-4 instruction that takes the dot product of two sets of four numbers in one step.
- **FSRRA**: the SH-4 instruction that gives an approximate 1 / square root of a number in one step. It is how lengths are normalised quickly.
- **FSCA**: the SH-4 instruction that gives the sine and the cosine of an angle together. It takes the angle as a 16-bit number, where 65,536 is one full turn.
- **Host**: your PC, as opposed to the Dreamcast. The tests and the build tools run on the host, using SH4ZAM's software version of the maths.
- **Client**: a program that uses this library, such as a game or one of the demos. "The client's job" means something the library leaves to the program that calls it.
- **Suite (the test disc)**: one disc image that holds a menu and several test programs. You pick a test from the menu, it runs and shows its results, and you go back to the menu. See [the test disc](methods/test-disc.md).

## Drawing

- **Display list**: the PVR draws polygons in lists, one list for each kind of polygon:
  - **opaque** (OP): solid polygons. A pixel that is hidden behind another polygon costs nothing.
  - **punch-through** (PT): polygons whose pixels are either drawn fully or skipped, decided by an alpha test (a check of each pixel's see-through value).
  - **translucent** (TR): polygons that are blended with what is behind them. The PVR can sort them pixel by pixel for you ("autosort"), or draw them in the order you sent them ("presort").
- **1/w**: the PVR's depth value. A larger 1/w means nearer to the camera. A vertex (one corner of a polygon) carries this value, and KOS calls it `z`.
- **Depth compare mode**: the rule the PVR uses to decide whether a new pixel is in front of what is already drawn. There are 8: never, less, equal, less or equal, greater, not equal, greater or equal, and always. "Greater or equal" means "equal or nearer", because a larger 1/w is nearer.
- **Blend**: the way a new colour is combined with the colour already on the screen. The result is the new colour times a factor, plus the old colour times a factor, clamped at 255 so it never goes higher.
- **Offset colour**: a second colour carried by each vertex, which the PVR adds after the texture. The bump unit uses it as its light, in the form of the four numbers K1, K2, K3 and Q.
- **Bump unit**: the PVR's normal-map hardware. (A normal map is a texture that stores which way the surface faces at each texel, and a texel is one pixel of a texture.) The bump unit gives each pixel a brightness, worked out from the texel's two angles (S and R) and four numbers that are set once for each polygon:
  - K1: the base brightness level.
  - K2 and K3: gains (multipliers).
  - Q: an angle.

  We also use the bump unit as a per-pixel compare, which tests each pixel against a value instead of lighting it. See [bump compare chain](shadows/bump-compare-chain.md).

The next picture shows where the offset colour, the bump unit and the punch-through test sit in the path a pixel takes through the PVR. It also shows one drawing pass written out field by field:

![A diagram of one PVR drawing pass. On the left is the path a pixel takes: depth test, texel or bump level, combine with the vertex colour, offset colour added, colour clamp, fog, blend and write-out. The punch-through test applies only in its own list. On the right is a card with one row for every setting of a pass, filled in as a worked example for the bump draw of the mask pass in Full compare chain [c4]. Each entry is labelled with its status: FACT (from Sega's manual or our code) or MEASURED (from our console).](images/pvr-pass-recipe.svg)

The next picture shows the bump unit used as a comparator in an object's own texture space:

![A diagram of the bump unit used to compare values in a texture's own coordinates. M is a texture laid out in the object's own u and v coordinates (a height or a noise), and Q is one value for the whole object (a water level or a dissolve time). The bump unit's window then passes exactly the pixels where |M - Q| <= w, with no bands, no camera depth map and no screen coordinates.](images/bump-texture-space.svg)

- **Fog table**: a table of 128 entries that the PVR looks up using each pixel's 1/w. It gives every pixel a depth code without the program having to read the depth back.
- **Render to texture (RTT)**: drawing into video memory and then using what was drawn as a texture. It works only in 16-bit formats (565, 1555, 4444 and 0555).
- **Pack mode, 565 / 1555 / 4444**: the pixel format the PVR writes out. The digits are the number of bits given to each colour channel, with alpha (the see-through value) first where there is one. For example, 1555 is 16 bits: one bit of alpha, then five bits each for red, green and blue. In 1555 the top bit means "alpha is at least a threshold" (set in the FB_W_CTRL register).
- **Twiddled**: the PVR's preferred order for the pixels of a texture, in which the bits of the x and y coordinates are interleaved (mixed together bit by bit). The alternative, called "raster" or "non-twiddled", stores the texture row by row.
- **Store queue (SQ)**: one of two 32-byte write buffers on the SH-4. You fill one and send it in a single burst, which moves 32 bytes (the size of one PVR vertex) to the TA or to video memory.
- **DMA**: copying done by a separate controller instead of the processor. There are three kinds that we use:
  - **PVR-DMA** moves data between main RAM and video memory, in both directions.
  - **ch2 DMA** is the DMA channel that feeds the TA.
  - **G2 DMA** reaches sound RAM.
- **Polygon header**: the short record sent to the PVR before a run of vertices. It says which list the polygons go in, which texture they use, how they blend and how they are depth tested. KallistiOS builds one (`pvr_poly_hdr_t`) from a description with `pvr_poly_compile`; you compile it once and send it with `pvr_prim` each frame.
- **Scene**: everything the PVR draws for one frame. KallistiOS opens it with `pvr_scene_begin`, you send your lists, and `pvr_scene_finish` hands it to the PVR to draw.
- **Render-done wait**: waiting until the PVR has finished drawing a scene, before the program changes something the PVR is still reading (a texture, a tile table).
- **Wait hook**: a small handler this library adds to KallistiOS (`sh4der_pvrx_wait_hook(1)`) so that a program waiting for the render to finish is woken up as soon as it finishes, instead of on the scheduler's next tick. Turn it on after every `pvr_init` and off before `pvr_shutdown`. See [pvrx](effects/pvrx.md).
- **Render target**: an area of video memory the PVR draws into instead of the screen, so the picture can be used as a texture afterwards (see "Render to texture" above).
- **Tile table**: the list in video memory that tells the PVR which tiles of 32 × 32 pixels to draw and where each tile's polygon lists are. KallistiOS uses the screen's table (20 × 15 tiles) for every render target, whatever its size; the tilecut pass shortens it so a small target draws only its own tiles. See [tilecut](effects/tilecut.md).
- **Frame stamp**: a small block of colour drawn in a corner of every frame that names which frame it is. When the program reads the screen back, the stamp tells it which frame it actually read. See [frame read](effects/frame.md).
- **Direct list**: a way KallistiOS sends polygons, where the SH-4 writes each vertex straight to the TA (through the store queues) while the list is open.
- **Vertex DMA list**: the other way, where KallistiOS collects the vertices in main RAM first and DMA sends them to the TA. The library's store-queue senders work with direct lists only. See [store-queue vertex submit](methods/sq-vertex-submit.md).
- **Mip map**: a texture stored at several sizes, each half the one before. The PVR picks a smaller size for parts of a polygon that are far away, so they do not flicker.
- **Mip bias**: a number in the polygon header that makes the PVR pick a sharper or a blurrier mip size than it would on its own. It goes from 1 to 15 in quarter steps; 4 means no change, and under 4 is sharper.
- **Triangle strip**: a run of vertices where each new vertex makes a triangle with the two before it, so a row of triangles needs far fewer vertices. The last vertex of a strip carries the end-of-strip flag (`PVR_CMD_VERTEX_EOL`, from KallistiOS).
- **Command word**: the first 32-bit word of every record sent to the TA. It says what the record is: a polygon header, a vertex (`PVR_CMD_VERTEX`) or the last vertex of a strip (`PVR_CMD_VERTEX_EOL`). A command word of 0 ends the whole list.
- **Frame texture**: the world drawn into a render target of 640 × 480 or 320 × 240 pixels instead of the screen, so that an effect can draw the picture again through a texture, for example shifted or bent. See [colour fringe](effects/ca.md).
- **Jitter**: a tiny shift of the camera by a fraction of a pixel, different each frame. The edge smoothing effect blends these slightly different frames together to soften jagged edges. See [edge smoothing](effects/taa.md).
- **2X anti-aliasing mode**: a KallistiOS start-up setting (`fsaa_enabled` in `pvr_init_params_t`) where the PVR draws the picture at twice the width and shrinks it to the screen, which smooths edges. Anything that works in screen pixels across must then be scaled for the doubled width.
- **HUD**: the on-screen display drawn over the game picture, such as a health bar, a score or a map. It is drawn last, above every effect.
- **Frame read**: reading the picture that is on the screen back into the program, on a small grid of points (80 across and 60 down, `SH4DER_FRAME_GRID_X` and `SH4DER_FRAME_GRID_Y`) rather than every pixel. The exposure and glow effects use it to see how bright the scene is. See [frame read](effects/frame.md).
- **History**: in the motion blur and edge smoothing effects, the picture of an earlier frame, drawn again over the new one. The copies of it are called history copies. See [motion blur](effects/trail.md).
- **Tick**: one step of an effect's own counter. Each effect sets its own rate: the blade's goes up 30 times a second, so 192 ticks is 6.4 seconds; the film's goes up 60 times a second by default.
- **Cache aliasing**: on a direct-mapped cache, two memory addresses that are a whole multiple of the cache's size apart want the same cache line, so each one keeps pushing the other out. See the [SH-4 ledger](hardware/ledger-sh4.md).

## Shadows

- **Shadow map**: a picture of depth, drawn from the light's point of view. A point is in shadow when the map shows something nearer to the light than that point.
- **PSM (perspective shadow map)**: a shadow map fitted to the camera's view, so that objects near the camera get more of the map's texels than far ones.
- **Route A**: one of the library's two ways to make a shadow map (with route B; route AB is a third, only planned). The PVR draws the map (a silhouette in a render target), and the SH-4 only makes the coordinates used to look it up. An object cannot shadow itself this way (no self-shadowing). See [PSM routes](shadows/psm-routes.md).
- **Route B**: the SH-4 draws a 16-bit depth map in RAM, and compares it against each vertex of the surfaces that receive shadow. See [PSM routes](shadows/psm-routes.md).
- **Route AB**: a planned third way, not in the library: the PVR would draw the map, DMA copies it back to RAM, and the SH-4 does the compare. See [PSM routes](shadows/psm-routes.md).
- **Caster / receiver**: the caster is the object that throws a shadow, and the receiver is the surface the shadow falls on.
- **Acne**: false self-shadowing on a lit surface, which shows as speckles. It comes from too little depth precision. A **bias** nudges the compare away from the surface to avoid it.
- **Band**: in the bump compare, a strip of a receiver polygon that shares one depth code. Bands exist because Q is a single value for each polygon.

## Our evidence words

- MEASURED, FACT, REPORTED, ESTIMATE, DISPUTED and OPEN say how well a number is known. [STRUCTURE.md](STRUCTURE.md) defines each one, under "Status legend".
- PROVEN and ADVISED describe a recommended limit. A limit is PROVEN when a MEASURED number backs it, and ADVISED when no measurement backs it yet. See [Recommended limits](limits/recommended-limits.md).
