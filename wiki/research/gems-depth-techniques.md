---
title: GPU Gems depth techniques on the PVR
tags: [research, pvr, depth, gpu-gems]
updated: 2026-12-06
sources: [demo/psm/GPU_GEMS_NOTES.md, GPU Gems 1-3 (NVIDIA online editions), wiki/hardware/ledger-pvr.md, wiki/research/post-pvr-tricks.md]
---
# GPU Gems depth techniques on the PVR

**What you will learn:** every chapter of the three GPU Gems books that uses depth, or that a depth-aware trick could imitate, sorted by what it does. For each chapter: what it needs, which part of the PVR (the graphics chip) or the SH-4 (the main processor) could carry it, what that costs by our measured ledger rows, and the host test (a test run on an ordinary computer, not on the console) that would check it.
**For:** the owner (who calls the books "the GPU bible"), and anyone choosing the next spike (a small one-off test program). Research, not a recipe.

**Status: research ideas only.** Nothing here was built or run. Every mapping onto the PVR is **ESTIMATE** or **OPEN**. The costs come from MEASURED ledger rows. The figures quoted from a chapter are the chapter's own, measured on the chapter's hardware, so they are not evidence for ours. The [status legend](../STRUCTURE.md#status-legend) explains these words.

**How the chapters were read.** We used NVIDIA's free online editions on 2026-11-25. We read 33 chapters for this page: 9 from Gems 1, 13 from Gems 2 and 11 from Gems 3. We did not read the 17 shadow, occlusion and visibility chapters again, because they are already covered in `demo/psm/GPU_GEMS_NOTES.md`. We judged 81 other chapters from their tables of contents only. The tool we used to fetch pages returns a summary of a page, not its text, so every mechanism below is our own paraphrase. Check any chapter number, or any number quoted from a chapter, on the page itself before it goes into a ledger. Chapters whose title or body names a commercial game, engine or studio are cited by book and chapter number only, under the wiki's rule against naming games and engines.

**The building blocks and their costs.** The tables below name the PVR and SH-4 building blocks each technique would use, by a short key: CMP (the compare step of Full compare chain [c4]), RAMP (a ramp texture), BUMP (the bump unit), TILE (cutting the tile list), FOG (table fog), PT (punch-through transparency), TR (a translucent layer), DA (destination alpha), MV (modifier volume), RTT (render to texture), READ (reading the frame back to the SH-4), VTX (sending vertices) and SH4 (per-vertex maths on the SH-4). Each is defined once, with its ledger rows, in [post-PVR tricks](post-pvr-tricks.md#the-pvr-pieces-and-what-each-costs).

## What the PVR already does that these chapters work hard for

Three things the chapters build with shaders are fixed hardware here:

- **Order-independent transparency.** Depth peeling (Gems 2 ch. 13 and 15, Gems 3 ch. 17) exists to sort translucent layers pixel by pixel. The PVR's translucent list can already sort pixel by pixel by itself ("autosort", see the [glossary](../glossary.md)). Its cost shows up when many layers pile into one tile: 256 sorted translucent triangles cost 82 us when they are spread over the screen, and 6,385 us when they all sit in one tile (PVR-009, MEASURED).
- **Hidden-surface removal before shading.** The main advice of Gems 1 ch. 28 is a depth-only pre-pass (draw the scene once for depth alone), so that hidden pixels are not shaded. The PVR works out which surface is visible in each tile before it textures anything. Hidden opaque layers cost nothing measurable (PVR-005, MEASURED, 0 ± 2 us). So a depth pre-pass buys nothing here (ESTIMATE).
- **Per-pixel depth fog.** The fog table (PVR-049) gives a free function of each pixel's 1/w (the reciprocal of its depth).

## By category

In every table, "Needs" is what the chapter's technique requires, "PVR route" is how we think the PVR could do it, and "Host test" is the check we would run on an ordinary computer first.

### Soft particles and off-screen particles

| Chapter | Needs | PVR route | Cost (ledger) | Host test | Status |
|---|---|---|---|---|---|
| Gems 3 ch. 23, "High-Speed, Off-Screen Particles" (Cantlay) | A reduced-size copy of the scene's depth. The particles are drawn small, tested against that depth, faded by the gap between them and the scene, and then composited back up. | **A small render target, without the depth test:** draw the particles into a 320 × 240 target, then draw that target back over the frame. A translucent layer costs 0.77 ms at 320 × 240 and 3.1 ms at 640 × 480 (PVR-004, PVR-002), so the fill cost drops about 4 times. The target's own fixed cost of 3.2 ms must first be cut down by trimming the tile list to the target's tiles (PVR-092). The fade by depth gap needs the camera's depth map ([D1](depth-shading-ideas.md)). Without it, a fade by each vertex's height above the floor stands in. | The particles' fill cost divided by 4, plus one full-screen layer, plus the pass that draws the target | The error at the particles' edges after compositing, compared with a full-size render on the host | ESTIMATE |

### Outlines and edges

| Chapter | Needs | PVR route | Cost | Host test | Status |
|---|---|---|---|---|---|
| Gems 2 ch. 15, "Blueprint Rendering and Sketchy Drawings" (Nienhaus, Döllner) | Edges found from depth and from normals; depth peeling for hidden edges | Outlines by the inverted hull trick ([D6](depth-shading-ideas.md)): draw the model again, slightly larger, with its faces turned inside out. Hidden edges come from a second draw with the depth test reversed ([D3](depth-shading-ideas.md)). | Doubles the outline mesh (the cost of sending vertices, VTX) | The set of edges, compared with a detector that works on a host image | ESTIMATE |
| Gems 3 ch. 16, vegetation animation and shading (Sousa) | Bending each vertex; smoothing the edges of leaf cards from a depth target | Bend the vertices on the SH-4. Draw the leaf cards with punch-through transparency (PT), with a fade at each vertex for the edges. | The cards' fill cost (PT costs 3.3 to 4.3 ms for a full-screen layer) | The bend deformation, compared with the chapter's two-step form | ESTIMATE |

### Depth of field

| Chapter | Needs | PVR route | Cost | Host test | Status |
|---|---|---|---|---|---|
| Gems 1 ch. 23, "Depth of Field: A Survey of Techniques" (Demers) | Five methods: ray-traced, accumulation, layered, forward-mapped and reverse-mapped | **Layered** fits: mix sharp and blurred copies, per object or per depth band, as `sh4der_focus.h` does by shape. **Accumulation** means adding several shifted copies (translucent layers); with 8-bit colour it shows banding quickly. | `sh4der_focus.h` uses a 128 × 64 blurred texture drawn through a mask held in vertex alpha. A 320 × 240 layer costs 0.77 ms (PVR-004). | The blend weight of each band, compared with a reference blur on the host | ESTIMATE |
| Gems 3 ch. 28, "Practical Post-Process Depth of Field" (Hammon) | A blur radius from depth, three blur sizes, and a fix for blur in the near field | Real depth through the camera's depth map and the bump unit's window ([D5](depth-shading-ideas.md)); otherwise a blur chosen per object | The camera map pass (3.3 ms through the whole tile list, 375 us when cut) plus one layer | The radius curve, compared with the chapter's piecewise form | ESTIMATE; the camera map is OPEN |

### Light shafts, volumes and the sky

| Chapter | Needs | PVR route | Cost | Host test | Status |
|---|---|---|---|---|---|
| Gems 3 ch. 13, "Volumetric Light Scattering as a Post-Process" (Mitchell) | Samples taken toward the sun's point on the screen; a mask of the things that block the light | The chapter's own fixed-function fallback: add scaled copies of the frame about the sun. `sh4der_glow.h` already does god rays this way. For the mask, draw the blockers black, or use destination alpha (DA). | Each copy costs one layer, 0.77 ms at 320 × 240 (PVR-004). The console cost of `sh4der_glow.h` is OPEN (Q39). | The shape of the ray streaks, compared with the chapter's per-pixel sum on a host frame | ESTIMATE |
| Gems 1 ch. 39, "Volume Rendering Techniques" (Ikits, Kniss, Lefohn, Hansen) | Slices that face the eye, a transfer function (a rule that turns a value into colour and opacity), and culling by depth against geometry | Draw the slices as translucent quads (TR), with the fog table or the vertex colour acting as the transfer function. `sh4der_mist.h` belongs to this family. | 0.77 ms for a 320 × 240 slice, 3.1 ms full screen | The number of slices, compared with how many steps are visible | ESTIMATE |
| Gems 2 ch. 16, "Accurate Atmospheric Scattering" (O'Neil) | Scattering worked out in closed form for each vertex, and the phase for each pixel | Work it out for each vertex on the SH-4 for the sky dome (a few hundred vertices), and do the haze with the fog table | The chapter needs about 60 evaluations for each vertex. On the SH-4 that is affordable for only a few hundred vertices (ESTIMATE). | The sky colour, compared with the chapter's reference values | ESTIMATE |

### Fur, grass and hair

| Chapter | Needs | PVR route | Cost | Host test | Status |
|---|---|---|---|---|---|
| Gems 1 ch. 7, "Rendering Countless Blades of Waving Grass" (Pelzer) | Three crossed quads with transparency for each patch of grass, sorted, with the tips moved by wind | Already possible with the fixed-function hardware: crossed quads drawn with punch-through (no sorting needed), with the tips moved on the SH-4 | 12 vertices for each patch (VTX, 142 ns each), plus punch-through fill | The wind motion, compared with the chapter's trigonometry | ESTIMATE |
| Gems 2 ch. 23, hair animation and rendering (Nguyen, Donnelly) | Hair as lines, and opacity shadow maps in 16 slices | Strips with a ramp of transparency. The opacity shadow map has no form on the PVR. Shells are the other route (N5 on the [post-PVR tricks](post-pvr-tricks.md) page). | — | — | ESTIMATE: not a fit |

No chapter in the three books uses shells and fins. The shell method comes from Lengyel et al. 2001 (N5 on the [post-PVR tricks](post-pvr-tricks.md) page).

### Relief, parallax and displacement

| Chapter | Needs | PVR route | Cost | Host test | Status |
|---|---|---|---|---|---|
| Gems 2 ch. 8, "Per-Pixel Displacement Mapping with Distance Functions" (Donnelly) | For each pixel, a ray marched through a 3-D distance map | Not possible per pixel, because the PVR has no dependent reads (it cannot read a texture at a position worked out from another texture). Layered relief is possible with shells and one height texture ([M3](depth-shading-ideas.md)). | N layers of punch-through fill | As for M3 | Not possible per pixel |
| Gems 3 ch. 18, "Relaxed Cone Stepping for Relief Mapping" (Policarpo, Oliveira) | For each pixel, cone-limited steps and a binary search; it writes depth | As above | — | — | Not possible per pixel |
| Gems 2 ch. 7, adaptive tessellation with displacement (Bunnell) | A measure of how flat each edge is on the screen, and subdivision by render passes | The SH-4 chooses a subdivision level for each patch and displaces the vertices. The flatness test is cheap for each edge. | The cost of sending the extra vertices (VTX) | Tessellation with no cracks, checked on the host | ESTIMATE |

### Impostors

| Chapter | Needs | PVR route | Cost | Host test | Status |
|---|---|---|---|---|---|
| Gems 3 ch. 21, "True Impostors" (Risser) | For each pixel, a ray marched through a four-layer height texture | An impostor atlas: a camera-facing quad that shows one of a few pre-rendered views, chosen by viewing angle, with punch-through edges | 4 vertices for each object, plus punch-through fill | The error when switching views, compared with the model seen from 16 views | ESTIMATE |

### Deferred shading

| Chapter | Needs | PVR route | Cost | Host test | Status |
|---|---|---|---|---|---|
| Gems 2 ch. 9, deferred shading in a shipped game (Shishkovtsov) | Several render targets at once, a depth buffer that can be read, and a stencil for each light | None. What survives: lights drawn as additive passes over only the pixels they reach (a light volume's area on the screen), and the PVR's free hidden-surface removal. | Each light pass costs translucent fill over its own screen area. | — | ESTIMATE: no (does not fit) |
| Gems 3 ch. 19, deferred shading in a shipped online game (Koonce) | As above, with targets that accumulate the light | As above | — | — | ESTIMATE: no (does not fit) |

### Water

| Chapter | Needs | PVR route | Cost | Host test | Status |
|---|---|---|---|---|---|
| Gems 2 ch. 18, water by vertex-texture displacement (Kryachko) | Height maps read in the vertex stage; foam taken from vertex height | Displace each vertex on the SH-4. `sh4der_water.h` already does directional waves and crest transmission. Foam comes from crest height, not from depth. | As for the ocean demo (Q38) | Already host tested (`make test-water`) | In the library |
| Gems 2 ch. 19, "Generic Refraction Simulation" (Sousa) | The frame used as a texture and read at an offset taken from a normal map; a mask kept in alpha | **Fits in spirit:** use the frame as a texture (render to texture, RTT), draw the refracting mesh with a UV offset on each vertex (`sh4der_warp.h`, `sh4der_uvwarp.h`), and keep the mask in destination alpha (DA). | One pass to make the frame texture (the PVR's fixed cost per pass, PVR-004, or a cut tile list) plus the mesh | The offset field, compared with the chapter's per-pixel offset on a host frame | ESTIMATE |
| Gems 1 ch. 2, "Rendering Water Caustics" (Guardado, Sánchez-Crespo) | Rays from the floor up through the waves to the sun | Work out a caustic brightness for each floor vertex on the SH-4 (refract once, look up a sun disc), and add it (TR) | For each floor vertex: one refraction and one table read (ESTIMATE) | The caustic pattern, compared with the chapter's analytic form | ESTIMATE |

None of the water chapters reads scene depth, so there is no foam from depth and no absorption from depth. Those stay as ideas [D2](depth-shading-ideas.md) and [F6](depth-fog-ideas.md).

### Transparency, peeling and tracing

| Chapter | Needs | PVR route | Cost | Host test | Status |
|---|---|---|---|---|---|
| Gems 3 ch. 17, multiple reflections and refractions (Umenhoffer, Patow, Szirmay-Kalos) | Layered distance cube maps, and a ray marched for each pixel | None per pixel. A pre-rendered environment for reflection. Per-pixel sorted translucency is the PVR's own autosort. | PVR-009 | — | ESTIMATE: no (does not fit) |
| Gems 2 ch. 13, a production renderer on the GPU (Lefrançois) | Shader graphs flattened into one program; depth peeling for transparency | Use autosort for the transparency | PVR-009 | — | ESTIMATE |

### Pipeline, motion and coverage

| Chapter | Needs | PVR route | Cost | Host test | Status |
|---|---|---|---|---|---|
| Gems 1 ch. 28, "Graphics Pipeline Performance" (Cebenoyan) | A depth pre-pass and front-to-back drawing order | **Not needed:** the PVR removes hidden pixels for each tile (PVR-005). The advice that does carry over is about how vertices are sent (compare BUS-001 with BUS-003) and which texture format to use (PVR-006). | — | — | MEASURED (PVR-005) for the hidden-surface part |
| Gems 3 ch. 27, "Motion Blur as a Post-Processing Effect" (Rosado) | Depth, inverse matrices and a velocity for each pixel | Blur an object by drawing earlier copies of it at falling alpha. Blur the full frame through the front-buffer copy (`sh4der_trail.h`). | The two copies of `sh4der_trail.h` cost about 19 ms of PVR time (Q40, ESTIMATE). | The blur length, compared with the chapter's velocity form | ESTIMATE |
| Gems 2 ch. 42, "Conservative Rasterization" (Hasselgren, Akenine-Möller, Ohlsson) | Triangles grown by half a pixel, so that every pixel they touch is covered | **Already used:** Full compare chain [c4] grows the faces of its depth map by 0.75 of a texel, so that no map pixel at an edge holds the far scene (the rim count is 0, PVR-099). The code that cuts the bands must also avoid slivers (PVR-082). | — | `demo/psm/compare/test/c4_model_test.c` already counts the rim | MEASURED (rim 0) |

### Subsurface and translucency

| Chapter | Needs | PVR route | Cost | Host test | Status |
|---|---|---|---|---|---|
| Gems 1 ch. 16, "Real-Time Approximations to Subsurface Scattering" (Green) | Wrap lighting (light that wraps a little past the lit edge); thickness taken from a depth map made from the light; a blur in texture space | Wrap lighting for each vertex (`sh4der_sss.h`). **New idea: take the thickness from route B's shadow map in RAM.** Route B already keeps a 16-bit depth map, seen from the light, in RAM, and compares each receiver vertex against it (`sh4der_psm_raster.h`). The difference between a vertex's own depth from the light and the map's nearest depth is the distance the light travels through the object. That is the `path` input of `sh4der_sss.h`, available for each vertex with no bake. | One extra subtraction for each receiver vertex, on top of route B's compare (ESTIMATE) | The thickness from the map, compared with a ray cast on the host through a sphere and a slab | ESTIMATE |
| Gems 3 ch. 14, "Advanced Techniques for Realistic Real-Time Skin Rendering" (d'Eon, Luebke; the last tenth of the page was not read) | Diffusion in texture space by six Gaussians (bell-shaped blurs); translucent shadow maps for thin parts | As above for the thickness. Diffusion has no form on the PVR. | — | — | ESTIMATE |

### Other chapters that use depth

| Chapter | Needs | PVR route | Status |
|---|---|---|---|
| Gems 1 ch. 41, "Real-Time Stereograms" (Policarpo) | The depth buffer copied every frame, and strips of the picture shifted by depth | **A crazy one:** draw a low-resolution depth code of the camera view on the PVR (route AB), copy it to RAM by PVR-DMA (36 to 38 MB/s, BUS-051 and BUS-021), read it on the SH-4, and build a random-dot strip pattern for each row. A 160 × 120 map at 16 bits a pixel is 38 KB, about 1 ms of PVR-DMA (arithmetic). | ESTIMATE |
| Gems 2 ch. 38, global illumination by rasterization (Hachisuka) | Depth peeling along many directions | Offline only: a bake on the host computer into vertex colours | ESTIMATE |
| Gems 2 ch. 39, progressive refinement radiosity (Coombe, Harris) | Item buffers and form factors | Offline only: a bake on the host computer | ESTIMATE |
| Gems 3 ch. 34, signed distance fields by scan conversion (Erleben, Dohlmann) | The depth test used as a "keep the smallest" selector | This is the same trick the map pass of Full compare chain uses: the PVR's depth test keeps the nearest code for each pixel (PVR-095). Any per-pixel minimum or maximum of a value written as depth can use it. | MEASURED (the Full compare chain map) |
| Gems 1 ch. 21, "Real-Time Glow" (James, O'Rorke) | A glow mask, a reduced-size target, a separable blur and an add; a fixed-function path with the weights held in vertex colour | The fixed-function path belongs to the same family as `sh4der_glow.h` | In the library |

Two chapters we read use no depth and add nothing here: Gems 1 ch. 35, which bakes detail from a dense model onto a light one (an offline bake), and Gems 2 ch. 41, deferred filtering of volume data.

## Ideas this page adds

| # | Idea | From | Status |
|---|---|---|---|
| J1 | **Thickness from route B's shadow map in RAM** for transmission (light passing through a thin part): worked out for each vertex, with no bake, so it works with a moving light | Gems 1 ch. 16; Gems 3 ch. 14 | ESTIMATE |
| J2 | **Particles drawn into a small target** to cut their fill cost about 4 times, once the target's fixed cost is cut by trimming the tile list | Gems 3 ch. 23 | ESTIMATE |
| J3 | **Refraction from the frame texture**, with an offset for each vertex and a destination-alpha mask | Gems 2 ch. 19 | ESTIMATE |
| J4 | **The depth test as a per-pixel minimum or maximum selector** for any value written as depth | Gems 3 ch. 34; the Full compare chain map | MEASURED as used in Full compare chain; other uses ESTIMATE |
| J5 | **Caustics for each floor vertex** | Gems 1 ch. 2 | ESTIMATE |
| J6 | **A stereogram made from a camera depth code read back to the SH-4** | Gems 1 ch. 41 | ESTIMATE; crazy |

## Not found in the three books

Our reader found no chapter on any of these: screen-space occlusion from depth, beyond the chapters already in `GPU_GEMS_NOTES.md`; shells and fins; water that reads scene depth (foam, absorption); particle collisions against the depth buffer; a fog table indexed by depth. That is judged from the tables of contents and the chapters we read, not by reading every chapter.

## Sources

NVIDIA, *GPU Gems* (2004), *GPU Gems 2* (2005) and *GPU Gems 3* (2007), in their free online editions. We read them on 2026-11-25 as summaries, and the chapters are listed above by book and number. Four of the chapters carry a commercial game or renderer name in their address, so they are not listed here.

## Related

- `demo/psm/GPU_GEMS_NOTES.md` (the shadow and visibility chapters)
- [Tricks from after and around the PVR](post-pvr-tricks.md)
- [Depth shading ideas](depth-shading-ideas.md)
- [Depth fog ideas](depth-fog-ideas.md)
- [PVR ledger](../hardware/ledger-pvr.md)
