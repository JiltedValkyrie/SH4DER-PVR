---
title: Tricks from after and around the PVR
tags: [research, pvr, shading, history]
updated: 2026-12-06
sources: [wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-sh4.md, src/sh4der_trail.c, demo/psm/POLLY2_NOTES.md, public papers and manuals listed under Sources]
---
# Tricks from after and around the PVR

**What you will learn:** which graphics techniques from about 2003 to 2010 could be done, in the same spirit, on the PVR (the Dreamcast's graphics chip) and the SH-4 (its main processor). The page also covers the tricks that earlier consoles with fixed-function hardware used to get masks and depth out of that hardware. For each idea it says what it would cost, using the rows we have measured, and which ideas look most useful and which look craziest.
**For:** the owner, and anyone choosing the next spike (a small test program written to answer one question). Research, not a recipe.

**Status: research ideas only.** Nothing here was built or run. Every mapping to the PVR is **ESTIMATE** or **OPEN**. The costs are built from MEASURED ledger rows. The sources were read for the mechanism and are explained in our own words; nothing is copied. In the tables below, F after a source means we fetched and read it, and S means we only saw it in search results.

## The PVR pieces, and what each costs

Each row below is one thing the PVR or the SH-4 can do, with a short key such as CMP or RAMP. Every idea on this page, and on [GPU Gems depth techniques](gems-depth-techniques.md), says which of these pieces it would use by naming its key. The costs were MEASURED on one console on 2026-11-25 unless a row says otherwise. The last column gives the ledger row (the numbered record in the hardware ledger) where each figure is kept. The PVR draws the screen as a grid of small square tiles, and several costs below depend on how many tiles a pass has to go through.

| Key | Piece | What it gives | Measured cost | Ledger |
|---|---|---|---|---|
| CMP | A depth compare, as in the Full compare chain test [c4] | A depth code taken from a map and tested for each pixel against one comparison value Q that is set for each polygon. On a sloping surface the result comes out as bands | The map pass takes 3.3 ms when sent through the whole tile list and 375 us when cut down to 20 tiles. The mask pass takes 5.0-9.1 ms depending on band width, and 3.76 ms when cut down to 80 tiles | PVR-092, PVR-100 |
| RAMP | Ramp texture | A texture used as a curve: the result for each pixel is a function of a coordinate that the PVR interpolates across the polygon. For example a depth code from 1/(2z), or any one-dimensional curve | Within 1 code of the exact value when 8 sub-steps are used; one textured pass | PVR-095, PVR-006 |
| BUMP | Bump unit | A level for each pixel, worked out from a texel of a bump map and one light (or, in our compare uses, one value Q) set for each polygon. With the comparison window set to 32, the console passes differences of 99 to 157, measured at boot | The same as the mask pass in the first row | PVR-045, PVR-096, PVR-102 |
| TILE | Tile-list cut | A render target drawn through only the tiles it covers, instead of the whole screen's tile list | The map pass goes from 3,312 to 375 us, and the mask pass from 6,130 to 3,760 us | PVR-092, PVR-093 |
| FOG | Table fog | Blends each pixel toward one colour by an amount looked up from a table of 128 entries, indexed by 1/w (the reciprocal of the pixel's depth) | Nothing on the SH-4 until the table changes | PVR-049 |
| PT | Punch-through | A pixel is kept only if its texture alpha times its vertex alpha is at least one reference value, so pixels are cut away one by one. With the bump level used as the alpha, it gives the same mask as the 1555 route (the mask route that draws into a target in the 1555 pixel format: 16 bits a pixel, with one bit of alpha and five bits for each colour channel) | 3.3-4.3 ms for a full-screen layer in 4444 format (16 bits a pixel, with four bits each for alpha, red, green and blue). As a mask route it costs 14-18 % more than the 1555 route (7.2-7.9 ms for a 320 × 240 mask) | PVR-060, PVR-064, PVR-006, PVR-105 |
| TR | Translucent layer | A blended layer | 3.1 ms for a full-screen layer at 640 × 480, and 0.77 ms at 320 × 240 on top of the 3.2 ms floor that a render target pass costs | PVR-002, PVR-004 |
| DA | Destination alpha | The frame keeps an alpha value for each pixel, and later blends can read it (the blend modes DESTALPHA and INVDESTALPHA) | A compare written into destination alpha worked in the Compare by blending test [c1]. The library's trail pass uses it as a mask over columns of the screen | PVR-040; `src/sh4der_trail.c:127-151` |
| MV | Modifier volume | A 3-D shape that the PVR uses, exactly and in hardware, to decide which pixels are inside it and which are outside | No cost showed in one test | PVR-044 |
| RTT | Render to texture | A drawing pass into a 16-bit target, which the next pass can use as a texture | A floor of 3.2 ms for each pass sent through the whole tile list | PVR-004, PVR-020, PVR-021 |
| READ | Frame read | The SH-4 reads the drawn pixels back | By PVR DMA (a hardware copy that needs no processor time) 36-38 MB/s; read through the SH-4's cache 38.7 MB/s; read uncached 7.5 MB/s | BUS-021, BUS-051, SH4-040, SH4-041 |
| VTX | Vertices | What every extra copy of a mesh costs | 142 ns per vertex when vertices are sent in runs through the store queues (the SH-4's fast write path to the PVR), and 260 ns per vertex when they are sent one at a time | BUS-003, BUS-001 |
| SH4 | SH-4 maths for each vertex | Any function can be worked out for each vertex and written into its colour, alpha or texture coordinates (UV) | FIPR (a four-term dot product) costs 38.1 cycles per point and FTRV (a matrix times a vector) 16.6 cycles, with the data in the cache. A ray through a 64 × 64 height grid costs 22 cycles per grid cell plus 71-74 cycles per ray. A proxy test (a test against a simple stand-in shape) costs 138 cycles per pair | SH4-017, SH4-020, SH4-052, SH4-055 |

**What the PVR cannot do** (FACT unless marked):

- It cannot read the depth buffer. The depth buffer stays on the chip, one tile at a time (PVR-083).
- It cannot offset a texture coordinate for each pixel using another texture. There is no dependent read: the bump unit gives a level, not an offset.
- It cannot use a rendered colour as a texture coordinate, so there is no colour lookup table on the finished frame.
- It has no 3-D textures and no float render targets.

## Corrections to the sources' "fits the PVR" remarks

The agent that read the sources judged how well each idea fits the PVR from a short brief. Five of its remarks are wrong when checked against our own ledger, and they are corrected here:

| Idea | What the reader said | What our ledger says |
|---|---|---|
| Mask bit, stencil-less volumes (Part 2) | The PVR has no destination alpha to read | It has one: blends read and write the frame's alpha (PVR-040), and the library already masks a pass with it (`sh4der_trail.c:127-151`) |
| Stencil-less shadow volumes | Would need a per-pixel count that the PVR lacks | The PVR's modifier volumes do the inside test in hardware, and in one test it was exact (PVR-044) |
| Colour grading by a lookup table | A 2-D strip of slices works as a post pass | No: the PVR cannot use a rendered colour as a texture coordinate. Grades are blend layers (`sh4der_look.h`) or palette rewrites of paletted art |
| Fog table "129 entries, OPEN" | A conflict with our 128 | Not a conflict. The hardware has 128 entries of two bytes, and each entry holds a value and its neighbour so the PVR can interpolate (Sega §3.4.8.1, FACT; `POLLY2_NOTES.md` (3), REPORTED). KallistiOS takes 129 points to fill those 128 pairs (ESTIMATE from the two) |
| In-place drawing on aliased buffers | Out of reach | The same buffer cannot be read and written in one pass, but a target rendered in one pass is a texture in the next (PVR-020), so the two-pass form works |

## Part 1: GPU techniques of about 2003-2010

Each row names a technique and its source, says in short how it works, and then says how it could be done on our hardware. "Route" names the pieces from the table above by their key. "Host test" is the check we could run on an ordinary computer to test the maths before any console run. "Useful / crazy" gives two ratings, how useful the idea would be and how crazy it is, each as high, med or low.

| # | Technique (source) | Mechanism, in short | Route on our hardware | Cost (ledger) | Host test | Useful / crazy | Status |
|---|---|---|---|---|---|---|---|
| N1 | Spherical-harmonic irradiance (Ramamoorthi, Hanrahan 2001, F) | The diffuse light from a whole sky can be written as a quadratic function of the surface normal, so nine numbers describe one environment | SH4: for each vertex, three FIPR instructions per colour channel, written into the vertex colour | About 9 FIPRs per vertex, which is roughly 340 cycles if each costs the 38.1 cycles of SH4-017 (ESTIMATE; FIPRs that overlap in the pipeline should cost less) | Compare with a brute-force sum over the hemisphere for a picture of a sky (the paper's mean error is about 1 %) | high / low | ESTIMATE |
| N2 | Precomputed radiance transfer (Sloan, Kautz, Snyder 2002, F abstract) | For each vertex, a vector worked out in advance (baked) turns a smooth, low-frequency light into the light leaving the surface, self-shadowing included. At run time it takes one dot product | SH4: 9 or 16 floats per vertex, with FIPR taking four terms at a time; for static geometry | 3-4 FIPRs per vertex per colour channel; 36-64 bytes of RAM per vertex (ESTIMATE) | Do the baking on the host computer and compare with a ray-traced reference for one sun | med / low | ESTIMATE |
| N3 | Ambient occlusion fields (Kontkanen, Laine 2005, F) | Around each occluder (an object that blocks light) a stored field says how much it blocks; receivers sample the nearby fields | SH4: a small radial table for each object, read for each ground vertex | A few table reads per vertex (ESTIMATE) | Compare with ray-cast occlusion for a box on a plane | med / low | ESTIMATE |
| N4 | Ambient aperture lighting (Oat 2006, F outline; Oat, Sander 2007, S) | The visible sky is stored as a spherical cap for each vertex, and overlapping light is worked out as overlapping caps | SH4: one cap per vertex from a bake, and one dot product per light | A dot product and a table lookup per vertex (ESTIMATE) | Compare with the visible fraction found by ray casting | med / low | ESTIMATE |
| N5 | Fur by shells and fins (Lengyel et al. 2001, F) | Stacked copies of the mesh are pushed out along the normal, each cut by a hair texture, with fins at the silhouettes | PT and VTX: each shell's cut-off is set by its vertex alpha (PVR-064). Same family as ideas C5 and M3 on the [depth shading ideas](depth-shading-ideas.md) page | For N shells: N times the mesh's vertices at 142 ns each, and N times the punch-through fill (3.3-4.3 ms for a full-screen layer) | Count the punch-through pixels of each shell under the product rule (texture alpha times vertex alpha) and compare them with the height slices we intended | high / low | ESTIMATE; how the product rounds is OPEN (open question Q16) |
| N6 | Stochastic (screen-door) transparency (Enderton et al. 2010, F) | A transparent surface covers a random share of the samples, equal to its alpha, so nothing needs sorting | PT: a dither texture's alpha times the vertex alpha, tested against one reference (PVR-064), in one layer with no sorting. This is idea C6 on the [depth shading ideas](depth-shading-ideas.md) page | One punch-through layer of the object | For each vertex alpha step, the share of pixels that a 4 × 4 pattern keeps, compared with the intended alpha | high / med | ESTIMATE |
| N7 | Billboard clouds (Décoret et al. 2003, F) | A model is replaced by a few textured planes with alpha, chosen so the error stays small | PT and VTX: a handful of quads for each tree or far prop | A tiny vertex count. The cost is overdraw in a tile (PVR-009: 256 translucent triangles in one tile took 6.4 ms) | Silhouette difference against the model seen from 16 views | med / low | ESTIMATE |
| N8 | View-aligned volume slices (Engel, Kraus, Ertl 2001, F) | A volume is drawn as a stack of slices that face the eye, blended together | TR and FOG: 4-8 slices, with the fog table as a free falloff for each pixel; `sh4der_mist.h` is in this family | 0.77 ms per slice layer at 320 × 240, and 3.1 ms at 640 × 480 | How the number of slices affects how visible the steps between them are, checked in a host render | med / med | ESTIMATE |
| N9 | Soft particles (Lorach 2007, F) | A sprite fades out where the scene behind it is close | CMP, with the depth map made from the camera (idea D1 on the [depth shading ideas](depth-shading-ideas.md) page); or a fade against a fixed plane, worked out for each vertex with no map | The camera map pass (3.3 ms through the whole tile list) plus drawing the sprite twice | Check the fade curve against the depth gap, using the host model from the Full compare chain test | med / low | ESTIMATE; needs the camera map |
| N10 | Cascaded shadow maps (Dimitrov 2007, F) | Several shadow maps, one for each slice of the view's depth | For each slice, either route B's shadow map in RAM or route A's PVR-drawn silhouettes. The rule for where to split is already in `GPU_GEMS_NOTES.md` | One map pass for each slice (PVR-092: 375 us for a small map cut to its tiles) | Check the split depths against the size of a shadow-map texel on the ground, in the terms used by `test/psm_test.c` | med / low | ESTIMATE |
| N11 | Reverse reprojection cache (Nehab et al. 2007, F) | Last frame's shading is reused where the surface point is still the same | SH4: each vertex's lit colour is kept and refreshed a band at a time. This is the cached per-vertex sun visibility of [the shadow thesis](../shadows/thesis.md) in another form | Saves the lighting work for vertices that did not change (ESTIMATE) | Measure the error of the stale colour against a fresh one along a camera path | med / med | ESTIMATE |
| N12 | Depth and normal outlines (Saito, Takahashi 1990, F) | Edges are found where a depth image and a normal image jump | Use mesh outlines instead (an inverted hull, idea D6 on the [depth shading ideas](depth-shading-ideas.md) page). The image-based form would need compares between neighbouring pixels (OPEN) | Doubles the vertices of the outline mesh | Compare the edge set with a host image-space edge detector | med / low | ESTIMATE |
| N13 | Parallax occlusion and relief mapping (Tatarchuk 2006, F partial; Policarpo et al. 2005, S) | For each pixel, a ray from the eye is marched through a height map | Not possible for each pixel, because the PVR has no dependent reads. Shells with one height texture (idea M3 on the [depth shading ideas](depth-shading-ideas.md) page) give real parallax in layers | N layers of fill | The same as N5 | med / low | not possible for each pixel; the layered form is ESTIMATE |
| N14 | Bokeh sprites (GPU Gems 3, chapter 28 summary, S) | Bright out-of-focus points are drawn as sprites shaped like the lens aperture | READ to find the bright points (an 80 × 60 grid of the frame already exists in `sh4der_frame.h`), then additive sprites (`sh4der_spark.h`) | The fill cost of the sprites, plus 1.2 ms to read the frame at 80 × 60 (VID-005, REPORTED) | Check how bright points are picked, on a frame rendered on the host | low / med | ESTIMATE |
| N15 | Morphological antialiasing (Reshetov 2009, S) | Edge shapes are found in the finished image and blended along their length | READ, plus a pattern search on the SH-4 | Reading and searching a full frame is far over budget (ESTIMATE) | — | low / low | ESTIMATE: no |
| N16 | Variance and exponential shadow maps (Donnelly, Lauritzen 2006, S; Annen et al. 2008, F) | The map stores moments, or an exponential, so that it can be filtered | Route B's RAM map could hold a moment map in 16 bits, but the whitepaper says 16 bits are too few for moments | — | Check light bleed and precision at 16 bits in the host model | low / high | ESTIMATE: poor |
| N17 | Light pre-pass and inferred lighting (Engel 2008, F; Kircher, Lawrance 2009, F) | The light is drawn into a buffer first, and the scene is then shaded from that buffer | This needs several render targets that can be read back, which the PVR does not have. The idea that survives is a small lit field kept in a texture and drawn back (RTT) | — | — | low / med | ESTIMATE: no |
| N18 | Screen-space reflections (McGuire, Mara 2014, F) | A reflected ray is marched across the depth image | The PVR cannot read depth. Planar reflections are already covered by `sh4der_pl4nar.h` | — | — | low / med | ESTIMATE: no |
| N19 | Light propagation volumes (Kaplanyan, Dachsbacher 2010, F via a blog) | Light spreads from cell to cell through a coarse 3-D grid | SH4: a coarse grid of spherical-harmonic (SH) coefficients, updated slowly and read for each vertex | Very large (ESTIMATE) | — | low / high | ESTIMATE |
| N20 | Reflective shadow maps (Dachsbacher, Stamminger 2005, S) | The light's view is treated as a set of small secondary lights, to give one bounce of light | Route B's RAM map with a colour for each texel, and a few samples for each vertex | Large (ESTIMATE) | Compare one-bounce colour with a host path tracer on a box-shaped room | med / high | ESTIMATE |
| N21 | Fresnel, wrap, subsurface layers (Schlick 1994, S; Hanrahan, Krueger 1993, F) | Rim reflection, and soft terms where light fades into shadow | SH4, for each vertex (`sh4der_water.h`, `sh4der_sss.h`); or for each pixel through a ramp (idea M1 on the [depth shading ideas](depth-shading-ideas.md) page) | One FIPR per vertex | Already host tested in the library | high / low | in the library; M1 is ESTIMATE |

Not ported, because they need something the PVR lacks and no version in the same spirit survives: horizon-based screen-space occlusion from depth (it needs the depths of neighbouring pixels, OPEN) and 3-D colour lookup tables (they need dependent reads).

## Part 2: fixed-function tricks of about 1995-2005

These are tricks from consoles and graphics cards whose hardware did a fixed set of jobs instead of running programs. Each row says how the trick works, what we have that comes nearest to it, and its status.

| # | Trick (hardware, source) | Mechanism, in short | Our nearest | Status |
|---|---|---|---|---|
| H1 | **Mask bit** (a 1994 console's GPU; nocash PSX-SPX reference, F, REPORTED) | The top bit of each 16-bit pixel can be set when the pixel is written, and a mode then refuses to overwrite any pixel whose bit is set | **Destination alpha.** A blend with DESTALPHA or INVDESTALPHA lands only where the frame's alpha says so (the library's trail pass, `sh4der_trail.c:127-151`). This is a candidate for the open question of joining several compares into one mask [Q58]: a shadow pass that never clears a bit that an earlier pass set | ESTIMATE; for the question of joining compares (Q58), whether the bump level can drive it is OPEN |
| H2 | Four semi-transparency formulas to choose from for each drawn shape (same console, F) | Average, add, subtract, or add a quarter | The PVR's blend factors express average and add directly; subtract has no factor (ESTIMATE) | ESTIMATE |
| H3 | **Shadow by halving marked pixels** (a 1994 console's sprite processor; Sega's manual, F, FACT for that chip) | A "shadow" draw halves the colour of pixels that are already drawn and whose top bit is set | Modifier volume shading (MV), or a DESTCOLOR multiply layer over a destination-alpha mask (DA) | ESTIMATE |
| H4 | Alpha compare with a random threshold (a 1996 console's display processor; its programming manual, F, FACT; the manual disagrees with itself on modes, DISPUTED) | Pixels are dropped by comparing against a fixed threshold or a noise threshold | Punch-through with a noise texture times the vertex alpha (PVR-064): the threshold is fixed, and the noise is in the texture | ESTIMATE |
| H5 | Stenciled shadow volumes, made robust (Everitt, Kilgard 2002, F) | The faces of the volume are counted for each pixel, with the far plane moved to infinity | The PVR's modifier volumes do the inside test in hardware (PVR-044); the owner excluded volumes as the shadow method here | FACT (PVR-044); route not chosen |
| H6 | **Cheap-shadow modifier volumes** (KallistiOS docs, F, REPORTED) | Inside a volume, the final colour is multiplied by one scale value that is set once per frame | MV: exact in our test, and no cost showed (PVR-044). The test at town scale is Town-scale test [c2], which is built but not run (open question Q19) | MEASURED (one test); scale OPEN |
| H7 | Projected textures and planar shadows (Segal et al. 1992, S) | A light's picture is projected onto the receiving surfaces | Route A's silhouette map; blob shadows in `sh4der_pool.h` | in the library |
| H8 | Accumulation buffer (Haeberli, Akeley 1990, F) | The average of several jittered passes gives antialiasing, soft shadow or blur | TR adds passes together into a 16-bit target, 2-4 passes. The soft shadows we shelved (T1) are this technique, and a mask pass at 6.1-10.2 ms is too expensive | ESTIMATE |
| H9 | Environment-mapped bump (a 1999 vendor article, F, REPORTED) | A per-pixel offset from a bump map shifts a second lookup | Not possible for each pixel on the PVR; done for each vertex in `sh4der_warp.h` and `sh4der_uvwarp.h` | not possible for each pixel |
| H10 | Dot-product bump by combiners (Kilgard 2000, F partial) | N·L (the surface normal dotted with the light direction) is worked out for each pixel in the texture stage | The PVR's bump unit does this in hardware (PVR-045) | FACT (unit) |
| H11 | Depth as a texture (ARB_depth_texture, 2002, F, FACT) | The depth buffer is copied into a texture that can be read | The PVR cannot read depth; the Full compare chain test's ramp pass makes a depth code instead (PVR-095) | MEASURED (the ramp form) |
| H12 | Fog table as a depth ramp (KallistiOS docs, F) | A free function of depth for each pixel | FOG: one colour and any curve (PVR-049); `sh4der_torch.h` bends it | FACT |
| H13 | **Palette cycling** (a long-known technique of paletted displays) | Palette entries are rotated, so the image seems to move at no cost per pixel | Paletted textures with one palette value set per scene (PVR-043): water, fire and signs with no per-pixel cost. Palette textures are always twiddled (stored in the PVR's interleaved texture order, PVR-072), so they cannot be a rendered target | ESTIMATE |
| H14 | Render to texture and frame copy (KallistiOS docs, F partial) | Draw into a texture, then draw that texture back | RTT: the base of the glow, warp, trail, ca and focus effects in this library | in the library |
| H15 | Scaled-copy blur (a 2003 talk, S) | Several passes, each of four offset bilinear samples | RTT and TR: `sh4der_glow.h` and `sh4der_warp.h` do scaled copies | in the library |
| H16 | In-place drawing on aliased buffers (a 2000 console's GS reference, F, REPORTED) | The frame is read as a texture while it is being written | Two passes through RTT (PVR-020) | ESTIMATE |
| H17 | 4 × 4 ordered dither before 15-bit output (a 1994 console, F) | Banding is turned into fine noise | The PVR's own dither switch; it must be off for depth codes in a target (PVR-022) | MEASURED (PVR-022) |
| H18 | Coverage bits in alpha (a 1996 console's manual, F, FACT) | A pixel's partial coverage is kept in spare alpha bits | ARGB4444 or 1555 targets keep 4 or 1 alpha bits (PVR-028, PVR-029) | MEASURED (formats) |

## Most useful (ESTIMATE, our ranking)

1. **N1, spherical-harmonic sky light for each vertex.** Nine numbers describe a whole sky. The SH-4 works out each vertex's colour with FIPR instructions, so there is no texture and no extra drawing pass. A host test settles the error before any console run.
2. **N6, screen-door transparency by punch-through.** It gives translucency that needs no sorting, in one layer, and rests on PVR-064.
3. **N5 and M3, shells for fur, grass, moss and relief.** Each shell's cut-off is set by its vertex alpha.
4. **H6, modifier-volume shadows.** They are exact on the PVR, though in one test no cost showed. The town-scale version is the Town-scale test (open question Q19).
5. **N2, precomputed radiance transfer** for a static set: vectors for each vertex, worked out with FIPR, give soft self-shadowing in a sky light.
6. **H1, the destination-alpha mask** as the way to join several shadow compares into one mask (open question Q58). The library already uses the mechanism in `sh4der_trail.c`.

## Craziest (ESTIMATE)

1. **H1, for the open question of joining compares (Q58):** a protect bit like the one older consoles had, rebuilt from destination alpha, used to join the three compares of the Full compare chain test into one mask.
2. **N20, one bounce of colour from route B's RAM map**, worked out for each vertex.
3. **N19, a slow light grid** of spherical-harmonic coefficients on the SH-4.
4. **H13, palette cycling on paletted ground art** for animated water and lamps, with one palette value set per scene.
5. **N16, moments in a 16-bit RAM map**, to see how bad the light bleed is.
6. **H3, shadow by halving marked pixels:** a DESTCOLOR multiply that lands only where destination alpha marks the pixel. This is the sprite-processor shadow in PVR terms.

## Ideas from three test runs, 2026-11-30 (vertex sender, shadow fade, 16-bit angles)

**Status: ideas only, all OPEN or ESTIMATE.** This section collects the ideas and questions that came out of three test runs on 2026-11-30:

- The shadow fade sweep tested how much a distance fade on the shadow layer saves. It is in the ledger as PVR-212 to PVR-215 (one console, one run; PVR-215 keeps the question of lost vertices open).
- The 16-bit angle test [sqb12] is in the ledger as SH4-087 to SH4-091. See [16-bit angles](../methods/u16-angles.md).
- The vertex sender test [sqb11] checked the code that sends vertices to the TA (the tile accelerator, the part of the PVR that takes the triangles) through the SH-4's store queues. The notes on it are in `demo/psm/sqbench/SQB11_NOTES.md`. Its row for the byte-for-byte check waits for the owner to say it is kept, and every timing row from it is void.

Nothing here quotes a void figure. Figures marked DERIVED are arithmetic on a ledger row (BUS-056 for the 159 ns) or on a count in the code. Nothing on this page is measured.

| # | Idea or question | What the run says | Tag | What settles it |
|---|---|---|---|---|
| S1 | **Fix the overflow before naming a speed floor (vertex sender test [sqb11]).** The byte matches stand; the timings do not. | The TA's object pointer buffer (OPB) overflowed on every row. In build c2 of the test, OPB was the only TA error counter that fired; the other counters (ISP, STRIP, PARAM, ERR and QOVF) all read 0. So the timings are void, and the stamp option's "+0 ns" is not a result. All 24 senders' vertex bytes equal their C reference (MEASURED, one console, 2026-11-30, video). | CLOSED | The owner stopped store-queue speed work, so there is no run of the next build (c3). `KSMA_SQSEND_STAMP` stays 0. The record is `demo/psm/sqbench/SQB11_NOTES.md`. |
| S2 | **Test whether the TA is the limit before saying it is.** | Once the overflow flag (OVF) is clear, two cuts can tell the costs apart. If you vary the number of vertices, a cost for each vertex stays flat, while a setup cost is a fixed amount added to the total. If the time follows the number of bytes, the TA's input is the limit. If it follows the number of vertices, the limit is the store-queue path or the work for each vertex. | OPEN | (a) Measure the ns per vertex at 1/4, 1/2 and the full count. (b) Send the same count once as 16-byte untextured vertices and once as 32-byte textured vertices. Only then call it "TA-bound". |
| S3 | **Does a faster sender help other effects?** Only by sending fewer vertices, and only for dense meshes. | Take 159 ns per vertex from BUS-056 (the sender test [sqb8], not the void timing from sqb11). Then, DERIVED: 1,000 vertices cost 0.16 ms. The spark effect (24 quads, 96 vertices) costs about 15 µs; the motes effect (96 sprites, which is 384 vertices if each is a quad) about 61 µs; the bolt effect (240 vertices) about 38 µs. A caster pass of route A (up to 2,200 triangles) takes 0.35 to 1 ms, depending on how many triangle strips share vertices. A faster sender cannot change the particle effects. A dense pass can gain only by sending fewer vertices, for example by culling or by sharing vertices between strips. | ESTIMATE | Read each effect's vertex count for each frame from its own counter before doing any sender work. |
| S4 | **Does the overflow also happen in the other demos?** | The same flag may be set in the shipped demos at their heaviest stage. Nothing has checked. | OPEN | Read `sh4der_pvrx_ta_overflow` every frame in the test disc's demos, at their heaviest stage. |
| F1 | **In that scene the PVR is not the limit on the frame time.** | The fade saves at most 1.2 ms of PVR time (PVR-213) and no frame time (PVR-212). The frame is limited by the CPU at about 25 ms. The map pass takes 3.5 ms and the full layer about 7 ms. A cut that saves only PVR time buys nothing there. This is one console and one run, and PVR-215's caveat applies to all of these figures. | OPEN | Compare the PVR time with the frame time before adding any distance cut (see F3). |
| F2 | **Fill is not the limit, so should we speed up the cell test?** Not yet. | The sweep times whole frames, so the cell test's own share of the CPU time is not visible in it, and the 25 ms holds all of the frame's CPU work. From D30 up (a fade distance of 30 m or more) the test runs but cuts nothing, because the farthest ground point is 31.6 m and so D30 equals FULL. There the test's cost is pure overhead. | OPEN | Measure the CPU time three ways: (1) run the cell test and list the cells, but send nothing; (2) send the cells with no test; (3) do both together at D8 and at D75. The test's share is the time in (1). Only then work on speeding it up. |
| F3 | **Distance cuts for other ground layers** (lamp pools, deform footprints, mist). | The fade (`sh4der_distfade.h`) and the reach fade (`sh4der_pool_reach_fade`) are used in those effects. A distance cut helps only when the PVR is what limits the frame, and this run says the shadow town is limited by the CPU. | ESTIMATE | Before adding a cut, read what limits the frame in the street demo and in the deform demo. |
| F4 | **The TA's error counter reads 1460 in every row, including the row with the layer off.** | The count is the same in every row, so it does not follow the layer. What raises it is not known (PVR-215, OPEN). The counter counts the TA's error events after KallistiOS's own handler has run. An error event is the same kind of signal as the overflow in S1. | OPEN (PVR-215) | Check whether the fade rows also set the overflow flag (OVF). If they did, their PVR times carry the same doubt as S1. |
| A1 | **The 16-bit sine-and-cosine call (`shz_sincosu16`) does not help the sparks, motes or rise effects.** | The ledger row SH4-088 gives 83.5 ns for the 16-bit call against 156.2 ns for the float call. Those are the whole timed stages as run, and the ledger cannot split them: the baseline row, at 147.5 ns, is higher than the 16-bit call, so the timing loop's own cost cannot be subtracted. The extra work in the float call is a multiply, a conversion to a whole number and a wrap before the sine instruction. That comes from the [16-bit angles](../methods/u16-angles.md) page, not from a measurement here. These effects take their phase from a time held as a float, so the conversion comes back at each call. The motes effect draws at most 96 specks, so 96 × 72 ns is about 7 µs per frame (DERIVED). | ESTIMATE | Nothing, unless a count proves otherwise. |
| A2 | **Where 16-bit angles pay off.** | When an angle starts out as an integer (a frame counter, a hash, a count of turns) and goes straight into a matrix with no float step in between, the conversion disappears. The town's 16-bit rows are slower (SH4-089, SH4-090), so the town keeps float angles. | ESTIMATE | Run the matrix route with an integer angle, on a console. |
| A3 | **A sine table read with a 16-bit phase:** 256 entries and linear interpolation, with no FSCA instruction and no conversion, for the motes' sway and the rise effect's lift. | This was not in the 16-bit angle test [sqb12]. The error bound for linear interpolation is h²/8, where h = 2π/256 = 0.0245 rad is the spacing between entries. That is about 7.5 × 10⁻⁵ (DERIVED), and the host still has to check it against `sinf`. The table is 512 bytes of 16-bit values. | OPEN | A host check of the error, then a console run of the table read, compared with the 83.5 ns of the 16-bit call in the angle test [sqb12]. |

## Sources

Each source is explained here in our own words, and nothing is copied. Where a source is a talk or document about a named commercial product, it is not listed here; the lead keeps those.

- Ravi Ramamoorthi, Pat Hanrahan, "An Efficient Representation for Irradiance Environment Maps", SIGGRAPH 2001 (F).
- Peter-Pike Sloan, Jan Kautz, John Snyder, "Precomputed Radiance Transfer for Real-Time Rendering in Dynamic, Low-Frequency Lighting Environments", SIGGRAPH 2002 (F, abstract).
- Janne Kontkanen, Samuli Laine, "Ambient Occlusion Fields", I3D 2005 (F).
- Chris Oat, "Ambient Aperture Lighting", SIGGRAPH 2006 course (F, outline); Chris Oat, Pedro Sander, I3D 2007 (S).
- Jerome Lengyel, Emil Praun, Adam Finkelstein, Hugues Hoppe, "Real-Time Fur over Arbitrary Surfaces", I3D 2001 (F).
- Eric Enderton, Erik Sintorn, Peter Shirley, David Luebke, "Stochastic Transparency", I3D 2010 (F, abstract).
- Xavier Décoret, Frédo Durand, François Sillion, Julie Dorsey, "Billboard Clouds for Extreme Model Simplification", ACM TOG 22(3), 2003 (F).
- Klaus Engel, Martin Kraus, Thomas Ertl, "High-Quality Pre-Integrated Volume Rendering Using Hardware-Accelerated Pixel Shading", Graphics Hardware 2001 (F).
- Tristan Lorach, "Soft Particles", NVIDIA whitepaper, 2007 (F).
- Rouslan Dimitrov, "Cascaded Shadow Maps", NVIDIA whitepaper, 2007 (F).
- Diego Nehab et al., "Accelerating Real-Time Shading with Reverse Reprojection Caching", Graphics Hardware 2007 (F).
- Takafumi Saito, Tokiichiro Takahashi, "Comprehensible Rendering of 3-D Shapes", SIGGRAPH 1990 (F, abstract).
- Natalya Tatarchuk, "Practical Parallax Occlusion Mapping", SIGGRAPH 2006 course (F, partial); Fabio Policarpo, Manuel Oliveira, João Comba, "Real-Time Relief Mapping on Arbitrary Polygonal Surfaces", I3D 2005 (S).
- Alexander Reshetov, "Morphological Antialiasing", HPG 2009 (S).
- Kevin Myers, "Variance Shadow Mapping", NVIDIA whitepaper, 2007 (F); William Donnelly, Andrew Lauritzen, I3D 2006 (S); Thomas Annen et al., "Exponential Shadow Maps", GI 2008 (F, abstract).
- Wolfgang Engel, "Light Pre-Pass Renderer", blog, 2008 (F); Scott Kircher, Alan Lawrance, "Inferred Lighting", SIGGRAPH 2009 Sandbox (F, abstract).
- Morgan McGuire, Michael Mara, "Efficient GPU Screen-Space Ray Tracing", JCGT 3(4), 2014 (F, abstract).
- Anton Kaplanyan, Carsten Dachsbacher, "Cascaded Light Propagation Volumes", I3D 2010 (F, via a blog summary).
- Carsten Dachsbacher, Marc Stamminger, "Reflective Shadow Maps", I3D 2005 (S).
- Pat Hanrahan, Wolfgang Krueger, "Reflection from Layered Surfaces due to Subsurface Scattering", SIGGRAPH 1993 (F, abstract); Schlick 1994 (S; see [depth shading ideas](depth-shading-ideas.md)).
- Martin Korth, "nocash PSX-SPX" GPU reference, a community reverse-engineering document (F, REPORTED).
- Sega, VDP1 User's Manual, ch. 6 "Color calculation", via a fan-hosted copy of the Saturn hardware manual (F, FACT for that chip).
- Nintendo / SGI, Ultra64 Programming Manual, ch. 15 "Color Blend Hardware" (F, FACT for that chip).
- Cass Everitt, Mark Kilgard, "Practical and Robust Stenciled Shadow Volumes for Hardware-Accelerated Rendering", NVIDIA 2002 (F).
- KallistiOS API documentation: `pvr_global` (shadow scale), `pvr_fog`, `pvr_txr_mgmt` (F).
- Mark Segal et al., "Fast Shadows and Lighting Effects Using Texture Mapping", SIGGRAPH 1992 (S).
- Paul Haeberli, Kurt Akeley, "The Accumulation Buffer", SIGGRAPH 1990 (F, abstract page).
- A 1999 graphics vendor article on environment-mapped bump mapping (F, vendor claims not checked).
- Mark Kilgard, "A Practical and Robust Bump-mapping Technique for Today's GPUs", GDC 2000 (F, partial).
- Khronos, GL_ARB_depth_texture specification, 2002 (F).
- A community reference document for the graphics chip of a 2000 console (F, REPORTED).

## Related

- [GPU Gems depth techniques](gems-depth-techniques.md)
- [Depth shading ideas](depth-shading-ideas.md)
- [Depth fog ideas](depth-fog-ideas.md)
- [PVR ledger](../hardware/ledger-pvr.md)
- [Open questions](../open-questions.md)
