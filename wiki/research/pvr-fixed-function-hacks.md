---
title: "PVR fixed-function hacks"
tags: [research, pvr, blend, fog, palette, bump, modifier-volume, depth]
updated: 2026-12-07
sources: [third_party/sega-docs/DreamcastDevBoxSystemArchitecture.pdf (pp.103-123, 127, 139-140, 203-211, 353, 405-407), wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-bus-dma.md, wiki/hardware/ledger-sh4.md, demo/psm/PVR_FEATURES.md, demo/probe/README.md, third_party/skmp/dreamcast-tests (a932980) pvr-tests/PIPELINE_SHAPE.md and README.md (modvol), third_party/skmp/polly2-rtl docs/spec/isp.md (§11.2), KallistiOS kernel/arch/dreamcast/hardware/pvr/pvr_misc.c and pvr_palette.c]
---
# PVR fixed-function hacks

**What you will learn:** which fixed parts of the PVR (the Dreamcast's graphics chip) can be bent into doing extra arithmetic for an effect, beyond the bump compare, the alpha tricks and the depth compare the library already uses. The first half checks a list of claims about the chip that came with no sources. The second half lists the tricks that do hold, with what each computes, which parts of the chip it uses, which effect it would help, its status and the smallest test that would prove it.
**For:** anyone choosing the next spike (a small one-off test program). Research, not a recipe. For making the PVR do the SH-4's vertex work (lighting, a matrix transform, a morph), see [Making the PVR do vertex work](pvr-vertex-work.md).

**Status words.** FACT: Sega's *Dev.Box System Architecture* manual, by page. MEASURED: a row in our hardware ledger. REPORTED: skmp's console tests of the PVR (`third_party/skmp/dreamcast-tests`, commit a932980; read for facts only, nothing copied; credit to skmp). OBSERVED: seen working on a console with no figures kept, here the probe disc's build 2 (`demo/probe/README.md`). ESTIMATE: our reasoning, not run. OPEN: not known. DISPUTED: the sources disagree. WRONG: the documents or our rows say otherwise.

**Read first:** [Tricks from after and around the PVR](post-pvr-tricks.md) has the cost of each PVR part, and [PVR bugs as features](pvr-bugs-as-features.md) has the hangs to stay clear of. This page does not repeat them.

## What a pixel goes through

Every trick below rides on this order, which is fixed (FACT, Fig. 3-14, p.110; the details are in `demo/psm/PVR_FEATURES.md`, the per-pixel operations table):

1. **Depth test** against the tile's own depth buffer (1/w, nearer is larger). Eight modes: never, less, equal, less or equal, greater, not equal, greater or equal, always (p.203). The translucent list sorted by the chip ignores the mode and always uses "greater or equal" (pp.103, 203), and the punch-through list ignores it too (p.203).
2. **Texture read**, and a palette lookup or the bump unit when the texture is of that kind.
3. **Texture and colour combine**: decal, modulate, decal alpha or modulate alpha, then the offset colour added (p.210).
4. **Colour clamp**: a floor and a ceiling for each of A, R, G and B, one pair for the whole frame, switched on for each polygon (pp.208, 353).
5. **Fog**: toward one colour, by a 128-entry table looked up by the pixel's 1/w, or by the vertex's offset alpha (pp.122-123).
6. **Blend** into the tile: `dst = src × a + dst × b`, then a saturating add (p.207).
7. **Write-out** to video memory, which may cut the alpha to one bit at a threshold (PVR-028).

## The claims, checked

The list mixed real hardware with things the chip does not have. Each claim below is marked with the page or ledger row that settles it.

| Claim | Verdict | Why |
|---|---|---|
| A subtract, max or min **blend** mode | **WRONG** | The blend is always an add of two products, with eight factors to choose from: 0, 1, the other colour, 1 minus it, source alpha, 1 minus it, destination alpha, 1 minus it (FACT, p.207). A subtract can be built from three layers (invert, add, invert; see "Subtract in three layers" below). A **max or min against one fixed value** does exist, but in the colour clamp stage, not the blend (FACT, pp.208, 353; OBSERVED, probe screen 6) |
| A stencil buffer | **WRONG** | There is none. The nearest things: a modifier volume keeps one flag a pixel, which each volume combines with "inside this volume" by OR (inclusion) or AND (exclusion) (FACT, p.108; see trick 3 for what the AND really does); the depth test's eight modes (FACT, p.203); destination alpha (MEASURED, PVR-040); the one-bit alpha of a 1555 write-out (MEASURED, PVR-028) |
| Reading depth back into colour through the fog table | **FACT** (the mechanism), **MEASURED** (a depth code) | Fog "mode 2" replaces the polygon's colour with the fog colour and its alpha with the table's value at the pixel's depth (FACT, p.123), so the depth comes out as a colour. It gave a depth code a pixel, about one 6-bit step low (PVR-049), and drew right on the probe disc (OBSERVED, screen 4). The depth is the drawn polygon's own, so it takes a second draw of the scene, and reading it back is a frame read (below) |
| A multiply lookup table through UV | **WRONG** as stated | A rendered colour cannot become a texture coordinate (post-PVR tricks, "What the PVR cannot do"). Plain multiplies exist without a table: texture times vertex colour (FACT, p.210), and a layer that multiplies the frame by its own colour (blend factor "other colour", FACT, p.207). What does work is a 2-D texture read at two values the polygon interpolates (see "A 2-D curve of two interpolated values") |
| "Fog = quantised Z fed in as a UV offset" | **WRONG** | Fog only blends a colour (FACT, p.122). Nothing feeds a per-pixel value into a texture coordinate: the PVR has no dependent texture read (post-PVR tricks). The wobble effects in the library move UVs per vertex on the SH-4 instead (`sh4der_warp.h`, `sh4der_uvwarp.h`) |
| Skinning weights read back from vertex colour | **WRONG** | The PVR does no skinning, and nothing in it writes or returns a vertex. The SH-4 holds the weights in its own RAM, so storing them in the colour word would only take the colour away. The PVR can do a morph and per-bone lighting instead ([vertex work](pvr-vertex-work.md)) |
| The 128-entry fog table is indexed by 1/w | **FACT**, with detail | The index is 1/w times the FOG_DENSITY register, clamped to 1 to 255.99, and read as a small float: 3 bits of exponent and 4 of mantissa, so 16 entries for each doubling of distance. Each 16-bit table word holds two 8-bit values, this entry's and the next, and the chip interpolates between them (FACT, p.122; MEASURED, PVR-049). skmp reports the texture stage's own 1/w is used (REPORTED) |
| "Fog table: 8-bit depth in, 16-bit out" | **WRONG** | Input: the float above. Output: one 8-bit coefficient. The 16 bits are the two stored neighbours (FACT, pp.122-123) |
| Frame reads are cheap | **Depends on size** | A few pixels: yes. A whole 640 × 480 16-bit frame (600 KB) takes about 16 ms by PVR DMA at 37.6 to 38.1 MB/s (BUS-021) or 36.1 to 37.8 MB/s (BUS-051), and about 80 ms read uncached at 7.5 MB/s (SH4-040). Read through the cache: 38.7 MB/s (SH4-041). The DMA does not use the SH-4, but the read must wait for the render to finish, and the frame on screen is one or two frames old (VID-006). An 80 × 60 grid took about 1.2 ms in another program (VID-005, REPORTED) |
| A second pass where a full-screen quad runs the frame through the per-pixel stages | **Partly** | The frame can be a texture (render to texture, PVR-020), and a full-screen quad runs it through combine, clamp, fog and blend. But the depth-based stages see the quad's own flat depth, not the scene's, so fog and the depth test do nothing useful there (ESTIMATE from p.110) |
| A depth colour grade, a custom fog curve | **FACT** | The table holds any curve (p.122); one fog colour a mode; there are two fog colours in all, one for table fog and one for per-vertex fog (FACT, p.122) |
| Heat shimmer and water refraction from fog as a UV offset | **WRONG** | No dependent texture read (as above) |
| A depth threshold mask (speed lines) | **ESTIMATE** | A step in the fog table, through fog mode 2, gives alpha 0 or 1 by depth; a 1555 target cuts it to a bit (PVR-028) |
| Slope of depth from the bump unit (fake AO, edges, a focus mask, a fake specular) | **WRONG** as stated | The bump unit reads a stored normal (two angles a texel) and one light a polygon (FACT, pp.118-120). It never sees depth or its slope. Our depth-fade glow uses it as a subtract on a stored depth code (MEASURED, PVR-045), which is a different thing |
| Additive bloom | **FACT** | ONE / ONE, saturating (`sh4der_glow.h` does it) |
| A shadow by subtracting | **WRONG** as a blend; a darkening multiply is FACT | `dst × (1 − src)` is one blend (destination factor "1 minus other colour"). An exact subtract takes three layers |
| A screen blend | **FACT**, one layer | Source factor ONE, destination factor "1 minus other colour" gives `src + dst·(1 − src)`, which is the screen blend (FACT, p.207). The library does not use it yet |
| Motion blur by a lookup table | **WRONG** as stated | No lookup on a rendered frame. Motion blur by blending last frame in is `sh4der_trail.h` |
| A dissolve by max(noise, threshold) | **WRONG** as a blend; the dissolve itself is MEASURED | Punch-through draws a pixel when texture alpha times vertex alpha reaches a reference (PVR-060, PVR-064): a noise texture and one vertex alpha make a dissolve. The colour clamp's floor is a per-pixel max against a fixed value |
| Shadow volumes with the depth test as a stencil | **WRONG** as stated; modifier volumes do the job | The depth buffer cannot count faces. A modifier volume decides inside or outside in hardware, exactly (PVR-044). A project decision excluded volumes as the shadow method |
| An outline by "not equal" on a scaled second draw | **WRONG** | A scaled copy's depth differs from the original almost everywhere, so "not equal" passes almost everywhere. Outlines on the PVR are an inverted hull (a slightly larger copy drawn with the cull reversed) |
| Decals by "greater" | **WRONG**; "greater or equal" is MEASURED | "Greater" means strictly nearer (p.203), so a decal at the same depth fails it. A second pass at equal depth with "greater or equal" leaves 0 holes (PVR-097) |
| A cutout by "equal" | **ESTIMATE** | Drawing the same vertices again with "equal" should land only on that surface's visible pixels, in the opaque list or a translucent list the program sorts itself (the chip-sorted list ignores the mode, p.103). Untested |
| Depth writes as a mask inside a translucent pass | **MEASURED: unreliable** | A depth test "greater" with depth write in a render-to-texture translucent pass gave 477 to 2,541 wrong texels (PVR-127). Why is OPEN (Q76) |
| A material ID in UV | **FACT**, trivially | UV picks texels, so an ID in UV is a texture atlas. Nothing new |
| Fake god rays: a cone added, the scene subtracted, a fog pass | **Partly** | No subtract blend. An additive cone with a fog curve is ESTIMATE; radial copies are in `sh4der_glow.h` |
| An impact flash from a depth read-back | **ESTIMATE**, low value | Possible through fog mode 2 and a read, but the game already knows where the hit is |
| The SH-4 keeps matrices, branching, video memory reads and spawn decisions | **FACT** | It is the only part that can branch; read-back costs are above |

## Tricks that hold

Each row says what the trick computes, the stages it uses, the effect it would help, its status, and the smallest test that would prove it. Every test is a one-off disc that runs by itself and ends on one or two result pages (Start on the last page runs it again), on a real console.

### 1. A per-pixel max across many polygons, from the depth test

**What it computes:** draw flat shapes and choose each one's 1/w yourself. With depth test "greater" and depth write on, each pixel keeps the shape with the largest 1/w, and its colour. That is a maximum (and which shape gave it) over any number of overlapping shapes, at the depth buffer's float precision. Draw a cone for each point (1/w highest at the tip, lower toward the rim, colour from 0 at the tip to bright at the rim) and each pixel ends up coloured by its distance to the nearest point: a cell pattern (a Voronoi diagram, or cellular noise).
**Stages:** depth test, Gouraud colour, opaque list.
**Why it is cheap:** hidden opaque layers cost nothing that shows (PVR-005); the cost is a few triangles per cone.
**Helps:** an animated cell or crackle texture each frame for water caustics, lava, ice cracks, shields, stone (`sh4der_water.h`, the ocean demo); "which lamp is nearest" for each pixel of a pool layer.
**Status:** ESTIMATE. The depth modes are FACT (p.203).
**Test:** 32 moving points as 16-triangle cones into a 256 × 256 render target; copy it back and compare each pixel's nearest point with the expected result worked out on the SH-4 in plain code; count wrong pixels; render time from `pvr_get_stats`.

### 2. Metaballs: additive blobs cut at a threshold

**What it computes:** soft round blobs added together, then cut where the sum crosses a level, which gives blobs that melt into each other (a liquid, slime, a lava lamp).
**Stages:** additive blend into the alpha of a render target written as 1555, whose one alpha bit is "alpha at or over a threshold" (PVR-028, exact at thresholds 1, 2 and 128); then the target drawn as a punch-through texture.
**Helps:** liquid and blob looks for the emitter and splash effects (`sh4der_emit.h`, `sh4der_splash.h`), a new blob effect.
**Status:** ESTIMATE. The saturating add (PVR-040) and the threshold (PVR-028) are MEASURED.
**Test:** 16 blobs as textured quads into a 320 × 240 target; compare the bit picture with the same sum and threshold worked out in plain code; count wrong pixels.

### 3. Modifier volumes as a mask that costs no fill

**What it computes:** for every pixel, exactly, whether the surface there is inside a closed shape. An inclusion volume sets the pixel's flag where the surface is inside it (flag OR inside). Area 1, where the flag is set, can then be drawn differently from area 0.
**What an exclusion volume does is DISPUTED.** Page 108 says in words that an exclusion volume makes the inside of the volume area 0, but its formula on the same page is `new flag = flag AND inside`, which keeps area 1 only inside the volume. skmp's model of the chip follows the formula: after a volume whose last triangle is marked "outside last", each pixel the volume covers on the screen gets `flag AND inside`, and pixels it never covers keep their flag; his exclusion-volume arrangement matched the console (REPORTED, `polly2-rtl/docs/spec/isp.md` §11.2, marked there as not separately pinned). Under that reading, "a big inclusion volume, then an exclusion cone" does **not** cut the cone out of the shadow. Do not build on either reading until a test shows which one the console follows.
**The route the formula supports:** one inclusion volume shaped like the torch's cone, so area 1 is what the cone really reaches in 3-D. The intensity mode cannot light area 1: it only multiplies area 1's base and offset colours by one value for the whole screen, at most 1 (FPU_SHAD_SCALE, p.109). So the lit look needs the two-parameter mode (p.109: each polygon carries a dark set for area 0 and a lit set for area 1), which doubles each polygon's data.
**Stages:** the opaque modifier list; the polygons' "shadow" bit.
**Cost:** a volume costs time only in the first stage of the chip (REPORTED, skmp: 65 clocks for a 2-triangle volume); PVR-044 saw no cost.
**Helps:** `sh4der_torch.h` (today it carves a circle on the screen; a cone in 3-D would light walls and floor exactly), spotlights, a window that shows another texture.
**Limits:** one darkness for the whole screen in the intensity mode; translucent volumes only act in the chip-sorted list (REPORTED), and skmp's own translucent volume test gave a black frame, cause not found (REPORTED); the cheap-shadow scale does not darken a texture drawn in decal mode, because it scales the vertex colours (REPORTED, skmp; FACT, p.109). The two-parameter mode failed on our console and is parked (OBSERVED, probe build 2, screens 2 and 3). skmp reports that two-parameter polygons draw right on his console with the cheap shadow register's enable bit (bit 8) off and come out black with it on (REPORTED). Build 2 ran them with that bit off, so the failure is more likely in how the probe builds the polygon than in the chip (ESTIMATE); the probe's build 3 variants are there to find out. A project decision excluded volumes as the shadow method; a torch mask is a different use, so ask before building it.
**Status:** the inclusion mask is MEASURED (PVR-044) and OBSERVED (probe screen 1); the exclusion rule is DISPUTED; the torch use is ESTIMATE.
**Test:** first, one inclusion box and one exclusion box overlapping over a floor, read back, to settle which reading of p.108 the console follows. Then the torch cone over a floor and a wall; count lit and dark pixels against the same cone test worked out in plain code; PVR time with and without the volumes.

### 4. A moving pattern from one bump texture and one number a frame

**What it computes:** the bump unit gives `K1 + K2·sin S + K3·cos S·cos(R − Q)` (p.120). Store S = 0 in every texel, so the K2 term is 0 and the K3 term swings fully, and store a phase in R (for example, the distance from a centre). Step Q each frame: the level is a cosine wave of (phase − Q), so rings move outward, stripes scroll, or an interference pattern shimmers, all from one static texture. skmp reports that bilinear filtering takes R the short way round the circle, so a phase that wraps from 255 to 0 filters cleanly (REPORTED).
**Stages:** bump texture, then modulate alpha (the texture's colour is white and its alpha is the level, p.118), then an additive blend with source factor "source alpha" and destination factor one, so the level scales the vertex colour as it is added. The vertex colour tints it. No secondary buffer is needed.
**Helps:** a shockwave ring, sonar or scan lines for the holo and visor looks (`sh4der_holo.h`, `sh4der_visor.h`), caustic shimmer on water, a shield hit.
**Status:** ESTIMATE. The unit's level as a function of the stored value minus Q is MEASURED (PVR-045). Bilinear filtering on a twiddled bump texture is REPORTED safe (skmp); on a non-twiddled one it hangs (CORE 26, PVR-071), so the test stays twiddled.
**Test:** a 64 × 64 ring texture, Q swept 0 to 255; compare one row of copied-back levels with the cosine for each Q.

### 5. Palette textures as a curve on stored values

**What it computes:** any function of an 8-bit value stored in a texture, changed each frame by rewriting the palette: 256 entries a bank (1 KB, since every entry takes 32 bits whatever the format), four banks for 8-bit textures and 64 banks of 16 for 4-bit ones, each texture choosing its bank (FACT, p.140). Store a distance or a noise field as the index, and the palette decides the colour and alpha: a burn edge that moves (alpha 0 below t, a glowing band near t, the picture above), a wipe, a heat map, a toon ramp, animated water by palette cycling.
**Limits:** one palette value for the whole render (PVR-043); one palette format a frame (p.140); palette textures are always twiddled, so they cannot be render targets (PVR-072); ARGB8888 entries with filtering draw at about half speed (FACT, p.140; REPORTED, skmp: one clock more a pixel). In KallistiOS, `pvr_set_pal_format` and `pvr_set_pal_entry` write the chip's registers at once, with no queue, so a palette written while an earlier render is still drawing changes that render too: wait for render done (`sh4der_pvrx_wait_idle`) before rewriting a bank another render reads. The format is one register for the whole program, so every palette texture on screen shares it.
**Helps:** dissolves and burns for the impact and lens effects, palette cycling for water and signs (post-PVR tricks H13).
**Status:** palette drawing is MEASURED (PVR-006); the curve use is ESTIMATE.
**Test:** a dissolve on a 128 × 128 noise index texture, the threshold stepped by palette; count each step's drawn pixels against the expected result.

### 6. The fog table as a free per-pixel curve, and per-vertex fog as a second blend

**What it computes:**
- **Fog mode 2** puts the table's value at the polygon's own depth into its alpha, with the fog colour as its colour (p.123). A translucent sheet or cone then fades by its own distance through any curve, at no SH-4 cost, for example a light shaft that thins out far away or a ground mist sheet.
- **Per-vertex fog** takes its amount from the offset colour's alpha, interpolated (p.123), and blends toward a second fog colour (FOG_COL_VERT). That is a free "fade toward one colour" for each vertex that leaves the base colour and alpha alone: flash an enemy white when hit, tint by height, glow with heat.
**Limits:** one table and two fog colours a frame; the fog registers must not be rewritten while the chip draws (`PVR_FEATURES.md`, row 26). Per-vertex fog needs the offset colour on, which costs the chip a little more a triangle (REPORTED, skmp: 64 clocks of setup instead of 48).
**Helps:** `sh4der_mist.h` and `sh4der_shafts.h` (fade by depth for each pixel), a hit flash for any model.
**Status:** fog mode 2 is OBSERVED (probe screen 4) and its depth code MEASURED (PVR-049); the uses are ESTIMATE.
**Test:** two sheets, one with mode 2 and a step curve, one with vertex fog; copy back and compare with the table.

### 7. The colour clamp as a per-pixel floor and ceiling

**What it computes:** `min(max(colour, floor), ceiling)` for each of A, R, G and B, before fog and blending, on every polygon that switches it on; the floor and ceiling are one pair of registers for the whole frame (FACT, pp.208, 353).
**Helps:** a floor on a multiply shadow layer, so a shadow never goes darker than the ambient light (route A's layer, `sh4der_psm_a.h`); a floor or ceiling on alpha before a punch-through test.
**Status:** OBSERVED (probe screen 6, two ramps squeezed between a floor and a ceiling); KallistiOS has no call for the registers, so the probe writes them itself.
**Test:** a grey ramp with clamp on and off; read back and compare every step.

### 8. Blends the library does not use yet

All FACT from p.207, all in one layer except the subtract:

| Result | Source factor | Destination factor | Layers |
|---|---|---|---|
| Screen: `src + dst·(1 − src)` | one | 1 − other colour | 1 |
| Invert the frame: `1 − dst` | 1 − other colour, on a white polygon | zero | 1 |
| Multiply the frame by itself: `dst × dst` | other colour, on a polygon textured with last frame's copy of the same picture | zero | 1, plus the copy |
| **Subtract in three layers:** `max(dst − s, 0)` | invert; add s; invert | | 3 |
| A bright pass for glow: `max(dst − t, 0)` | the same three layers with s = t | | 3 |

The subtract was the mechanism of the Compare by blending test (MEASURED, PVR-040, one level off from the doubling layers, PVR-041). On a full 640 × 480 screen each layer costs about 3.1 ms (PVR-002), so three layers belong on a small target (0.77 ms a layer at 320 × 240, PVR-004).
**Helps:** a soft glow bright pass (`sh4der_glow.h`), a screen-blend glare in `sh4der_look.h`.

### 9. "Show me what is behind the wall": the depth test in the order you send

**What it computes:** in the opaque list, or the translucent list when the program sorts it itself (autosort off), the depth test honours its mode (p.203). Depth is 1/w, so "less" means farther than what is already there. Send, in this order: the ground and the wall; then the hidden layer (a silhouette, or a bones mesh) with "less" and no depth write; then the character's body with the normal compare ("greater") and depth write on. The hidden layer passes only where the wall is in front of it, and the body then hides it wherever the body itself shows.
**Why the order matters:** each pixel keeps the last polygon that passed its test (REPORTED, skmp, `polly2-rtl/docs/spec/isp.md` §11.1). If the body goes first and the "less" layer second, the body is already in the depth buffer, so bones behind the body's own front surface pass and paint over the body everywhere, not only behind the wall.
**Helps:** an X-ray or "seen through the wall" look for any client: a character's bones, or a silhouette, behind cover. Showcase scene 1 below builds it. The depth-fade glow already turns autosort off for its four layers, which a translucent version would need.
**Status:** ESTIMATE; the modes are FACT.
**Test:** a box with a smaller box inside it, walking behind a wall, sent in that order. Count the inner box's pixels against a rasteriser written in plain code that draws in the same order: it must show only where the wall covers the outer box.

### 10. A 2-D curve of two interpolated values

**What it computes:** a texture read at (u, v), where u and v are any two numbers the SH-4 puts on the vertices and the chip interpolates (perspective-correct). The texture is then a table of any function f(u, v), for each pixel. The one-dimensional form is the ramp that already makes our depth codes, within one code (PVR-095).
**Helps:** soft falloffs that depend on two things at once (distance and angle for a beam, `sh4der_pool.h`), lighting curves for a lit sheet.
**Status:** ESTIMATE; the 1-D ramp is MEASURED.

### 11. A textured background for nothing

**What it computes:** the chip shades a background polygon in every tile of every render, even when nothing else is drawn there (REPORTED, skmp: about one clock a pixel, always paid). Its parameters are a polygon like any other (FACT, `PVR_FEATURES.md` row 5: ISP_BACKGND_T and ISP_BACKGND_D). If it carried a texture (a sky), the separate full-screen sky layer, about 1.1 ms (PVR-006, first textured layer), would go.
**Status:** OPEN, and **not reachable without changing KallistiOS.** KallistiOS writes the background polygon itself at the start of every render (`pvr_begin_queued_render` in `pvr_misc.c`, called from the render interrupt in `pvr_irq.c`): three untextured vertices of x, y, z and one colour (`pvr_set_bg_color`), placed after the last vertex in the vertex buffer. In the same function it points ISP_BACKGND_T at them and then starts the render, so a program has no moment in which to put a texture there. A linker wrap of that function would have to replace all of it, which means copying KallistiOS's render start and its private state (`pvr_internal.h`); that is a fork in all but name. The clean route is a small addition to KallistiOS upstream (a call that sets the background polygon's words). skmp's tests write the background polygon themselves because they drive the chip without KallistiOS's render start (REPORTED). The saving is also smaller than "nothing": a textured background still pays for its own texture reads wherever it shows (ESTIMATE).

### 12. Mip levels as a per-pixel "how far, how slanted" value

**What it computes:** the chip picks a mip level from how fast the texture coordinates change on the screen (the D value, p.210), which grows with distance and with a slanting view. A texture whose mip levels are flat colours (level 0 white, the smaller ones darker) turns that choice into a colour, for each pixel, with no per-vertex work. Trilinear filtering (two passes, p.209) makes the change smooth.
**Helps:** fading detail or a decal out with distance on static ground; a grazing-angle mask.
**Status:** ESTIMATE. The mip bias per polygon is in the library (`sh4der_fakeaf.h`, `sh4der_dofmip.h`). Render targets have no mip levels, so this works only on loaded textures.

## Showcase disc: scene recipes

A disc of scenes that puts these tricks on screen, with a flat-shaded, low-polygon look, a camera on rails, and floors that scroll toward the camera. Each recipe gives the call order, the settings, the sizes, a check against the expected result, two or three looks to choose from (with the one to pick first), a floor variant, and the error sources that can become a dial. The live picture follows "What every spike disc shows on screen" on [Making the PVR do vertex work](pvr-vertex-work.md). The baked-view craft scene is on that page. Nothing here has run.

Every scene follows the library's call order for the PVR: `sh4der_pvrx_wait_hook(1)` after `pvr_init`, every scene ended through `sh4der_pvrx_scene_finish`, every header through `sh4der_poly_hdr_ok` and every triangle through `sh4der_tri_area_ok`. Every dial in these recipes is safe: none touches the hang list. A dial that could hang is named as such and not offered.

### Scene 1: the X-ray hen

**What the viewer sees:** a hen walks along behind a fence. Where the fence hides her, her skeleton glows through it, inside a dim ghost of her body. Where she is in the open, she is an ordinary flat-shaded hen.

**How it works:** everything is in the opaque list, which keeps the order it is sent in. Each pixel ends with the last polygon that passed its depth test (trick 9; depth modes FACT, p.203). Depth here is 1/w, so a larger value is nearer, and "less" means "farther than what is already there".

| Order | What | Depth compare | Depth write | Colour |
|---|---|---|---|---|
| 1 | Ground | greater | on | flat-shaded tiles |
| 2 | Fence or wall | greater | on | flat-shaded planks |
| 3 | Ghost body: the hen's body boxes again | **less** | **off** | one dark tone, front faces only |
| 4 | Bones: a second mesh on the same skeleton | **less** | **off** | bright bone colour, three tones by face direction |
| 5 | Hen body | greater | on | her normal colours |

Steps 3 and 4 only pass where something already drawn (the fence) is in front of them, and they write no depth. So the hen in step 5 still meets the fence's depth and is hidden behind it, and the bones stay on top of the ghost. All of this works with the translucent list's autosort on, because nothing in it is translucent.

**Headers** (KallistiOS): `pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY)`, `c.gen.shading = PVR_SHADE_FLAT` (the colour of each triangle's third vertex, p.204), then for steps 3 and 4 `c.depth.comparison = PVR_DEPTHCMP_LESS` and `c.depth.write = PVR_DEPTHWRITE_DISABLE`, and for the others `PVR_DEPTHCMP_GREATER` and `PVR_DEPTHWRITE_ENABLE`. Set both fields every time, never trust the defaults. Use the same culling on the ghost as on the body, so only the ghost's front faces draw.

**The hen and her bones** come from `include/sh4der_boxfig.h`. Pose the body's parts once a frame with `sh4der_boxfig_pose`. Each bone is a thin box given to `sh4der_boxfig_corners` with the matrix of the body part it belongs to, so body and bones always move together. Sizes in metres, the hen about 0.4 m tall:

| Body part (parent) | Pivot in the parent | Box centre from the pivot | Half sizes |
|---|---|---|---|
| 0 body (root) | 0, 0.22, 0 | 0, 0, 0 | 0.09, 0.08, 0.13 |
| 1 neck (0) | 0, 0.05, −0.10 | 0, 0.05, 0 | 0.035, 0.06, 0.035 |
| 2 head (1) | 0, 0.11, 0 | 0, 0.03, −0.01 | 0.04, 0.04, 0.045 |
| 3 beak (2) | 0, 0.02, −0.055 | 0, 0, −0.02 | 0.012, 0.01, 0.02 |
| 4 comb (2) | 0, 0.07, 0 | 0, 0.015, 0 | 0.008, 0.02, 0.035 |
| 5 tail (0) | 0, 0.04, 0.12 | 0, 0.04, 0.03 | 0.06, 0.06, 0.03 |
| 6, 7 wings (0) | ±0.09, 0.02, 0 | ±0.01, 0, 0.01 | 0.015, 0.06, 0.10 |
| 8, 9 thighs (0) | ±0.04, −0.06, 0.01 | 0, −0.04, 0 | 0.025, 0.04, 0.03 |
| 10, 11 shins (8, 9) | 0, −0.08, 0 | 0, −0.04, 0 | 0.008, 0.04, 0.008 |
| 12, 13 feet (10, 11) | 0, −0.08, 0 | 0, −0.005, −0.02 | 0.025, 0.005, 0.035 |

Bones, each a box in the frame of the body part named: the skull in the head (centre 0, 0.03, −0.01; half 0.028, 0.028, 0.032); three neck bones in the neck (y 0.02, 0.05, 0.08; half 0.012, 0.01, 0.012); four spine bones along the body (y 0.05, z −0.08 to 0.08; half 0.012, 0.012, 0.018); three ribs across the body (z −0.06, −0.02, 0.02; half 0.075, 0.008, 0.006); a keel under them (0, −0.06, −0.02; half 0.005, 0.02, 0.07); a pelvis (0, 0.02, 0.08; half 0.05, 0.01, 0.03); one long bone in each wing, thigh and shin; four toes a foot in a fan; one tail bone. About 28 boxes, 336 triangles.

**The walk,** a function of time t at two steps a second (ω = 4π): thigh `rot.x = 0.5 sin(ωt)` (the other leg half a cycle behind), shin `rot.x = 0.4 max(0, −cos ωt)`, neck `rot.x = 0.25 sin 2ωt` (the head bobs twice a step), body height plus `0.01 |sin ωt|`, and a peck every 3 seconds (neck to 0.9 rad and back in 0.3 s). Lift the feet 1 cm above the ground, or the ground in front of them at a low camera angle shows toe bones through it.

**The check.** Every 2 seconds, and on a button, draw the same five steps into a 320 × 240 RGB565 render target with flat ID colours: background 0x0000, ground 0x07E0, fence 0xF800, ghost 0x001F, bones 0xFFFF, hen 0xFFE0. Read it back with `sh4der_pvrx_vram_download`. On the SH-4, a rasteriser written in plain code draws the same triangles in the same order with the same depth modes, sampling each pixel where the HALF_OFFSET register (0x005F8080) says. Count the pixels that differ and do not lie within one pixel of an edge between two IDs. Expect 0. The result page shows that count and the bone pixels counted both ways.

**Looks to choose from:**

1. **A picket fence at dusk (pick this one).** Cream planks with gaps between them against a sky from orange to violet. As the hen walks, she turns from hen to skeleton and back with every plank, which reads at once. Ghost deep teal, bones pale cyan-white. Add the moving bump ring (scene 6) as a scanner line that sweeps the fence in time with her steps.
2. **The barn door scanner.** A barn door slides shut over her. A vertical scan bar runs across the door, and the SH-4 brightens each bone vertex by its distance to the bar, so the bones flare as it passes.
3. **Wild: the wall that brings her to life.** Turn the roles round. In the open she is a walking skeleton (bones with "greater" and depth write on; the body not drawn). Behind the fence the body is drawn with "less", so the fence shows a full-colour hen walking inside it. A button flips between the two.

**Floor variant: the fossil bed.** On a ground of flat-shaded earth tiles scrolling toward the camera, skeletons lie buried half a metre down: the hen's bones at ten times the size, or fish. Draw them with "less" and no depth write, so they glow through the ground. Where the floor has a hole (a crack, or a lava pit from scene 5), draw them again with "greater", so the real bone shows solid in the gap. The fossils ride with their floor tile. When a tile wraps round to the far end, it takes new fossils. Give the bones' header table fog (`PVR_FOG_TABLE`), so distant fossils fade into the haze. The X-ray itself cannot be a floor texture: it is an order of depth tests, not a picture. A floor shows it only through things buried in it.

**Error sources and dials** (all safe):

| Dial | How to expose it | What it looks like |
|---|---|---|
| The bones' depth compare | Compile the bones header in all eight modes; a button steps through them | "Always": bones on top everywhere, like a cartoon. "Not equal": the same. "Greater": almost none. "Equal" and "never": none |
| X-ray range | Multiply the bones' 1/w by k from 0.5 to 1.5 (keep it positive) | k above 1 pulls the bones forward: they show only when the hen is well behind the fence and vanish as she nears it |
| Draw order | Send the bones after the hen body instead of before (the wrong order of trick 9, on purpose) | The bones show through her own body everywhere, not only behind the fence: the whole hen is X-rayed |
| Ghost on or off | Leave out step 3 | Bare bones floating behind the planks |

Not offered: culling off on the thin bone boxes. A box with a zero half size would make triangles with no area, which fill whole 32-pixel tile rows (PVR-082). That is a smear, not a hang, but it is not this scene's look. Keep every half size above 0.

**When tricks meet:**
- **Bones through lava** (scene 5) needs care. The punch-through list is drawn after the opaque list, so bones drawn in the opaque list never see the lava's depth. Draw the lava's fully covered middle as opaque polygons, or move the bones to a translucent list sorted by the program (autosort off, `pvr_init_params_t.autosort_disabled = 1`, a whole-program setting: re-run `pvr_init` for that scene).
- **Under the haze of scene 8** the bones keep their colour. The haze is a translucent sheet with no depth write, so it neither hides the bones nor changes the depth test.

### Scene 2: the baked-view craft

On [Making the PVR do vertex work](pvr-vertex-work.md), "Showcase scene 2".

### Scene 3: bump-lit blocks

**What the viewer sees:** chunky toy blocks hop and turn on a conveyor under a fixed sun. Every face is lit by the PVR, and the SH-4 never works out a face's brightness.

**How it works:** Route 1 of the vertex page, in its form that never comes back to the SH-4.
1. **At load,** make a 32 × 32 bump texture, twiddled. Each block owns a 4 × 2 patch of texels: one for each face that can face up or sideways (top, then the four sides), and one for the bottom. A bump texel is two angles of the normal: the high byte its elevation (0 lying in the surface, 255 straight up), the low byte its direction round the surface (0 to 255 a full turn) (`demo/probe/probe.c`, `make_bump`; FACT, p.138). Top: 0xFF00. Sides: elevation 0 and direction 0, 64, 128, 192: 0x0000, 0x0040, 0x0080, 0x00C0. Sixty-four blocks fill the 32 × 32 texture.
2. **Each frame,** for each block, turn the fixed sun into the block's own frame (one rotation for each block) and take its elevation e above the block's top and its direction q round it.
3. **Render target pass:** a 32 × 32 RGB565 target, not twiddled (2 KB). For each block, one quad over its five upper texels with the light packed into every vertex's offset colour as `bump_light(0.5, e, q)` (`probe.c`: K1 = 128, K2 = 127 sin e, K3 = 127 cos e, Q = q), vertex colour black. For the bottom texel, a second quad with K1 = (0.5 − 0.5 sin e) × 255 and K2 = K3 = 0. Header as the probe's bump polygon: `pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_BUMP | PVR_TXRFMT_TWIDDLED, 32, 32, tex_bump, PVR_FILTER_NONE)`, `c.gen.specular = 1`, `c.txr.env = PVR_TXRENV_DECAL`. Each texel then holds `0.5 + 0.5 N·L`: half-Lambert lighting, where a face turned away from the sun is half lit, not black.
4. **The main scene:** draw each block's faces textured with the target (`PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED`, point sampled), all four corners of a face pointing at the middle of that face's texel, `PVR_TXRENV_MODULATE` with the block's paint colour as the vertex colour. Each face's colour is paint × light. Flat shading, no read-back.

This only gains when one quad covers several normals: a block's five faces, or a model's vertices for one bone. A surface with one normal (a single tilted tile) gives the bump unit nothing to do, because its K numbers already are N·L.

**The check:** every 2 seconds, read the 32 × 32 target back (2 KB) and compare each texel's green with `0.5 + 0.5 N·L` in floats. The console's curve is not an exact cosine (PVR-096), so allow 3 codes of green's 64.

**Looks to choose from:**

1. **Toy blocks on a conveyor at noon (pick this one).** Primary-coloured blocks hop, land and spin a quarter turn, under a high sun from one side. The half-Lambert light reads as soft plastic. The corner thumbnail is the 32 × 32 light picture drawn eight times larger: a mosaic of greys that flickers as the blocks turn.
2. **Lantern stacks at night.** Paper-coloured blocks in tall stacks, a low warm light. Add per-vertex fog (scene 8) toward orange on the faces nearest the light for a glow.
3. **Wild: crossed light.** Point each block's faces at another block's texels. Every block then wears a neighbour's light, so highlights jump between blocks out of step with their turning. Or sample the target with bilinear filtering and stretch each face's coordinates over two texels: the light runs across the faces in smooth gradients, like a soft render of a hard shape.

**Floor variant:** a field of stones on the scrolling floor, each a block or a rough six-sided rock that tumbles slightly as the floor passes. The floor surface itself gains nothing: under a fixed sun its light never changes, so bake it once.

**Error sources and dials** (all safe):

| Dial | How to expose it | What it looks like |
|---|---|---|
| Strength h | `bump_light(h, …)` from 0 to 1 | 0: flat grey; 1: hard light with black backs |
| Ambient lift | Raise K1 above 1 − h | Washed-out, pastel light |
| Light spin | Add a different turn to q for each block | Each block lit from its own direction: a disco floor |
| Elevation steps | Round e to 4 or 8 steps | Faces snap between a few levels: posterised light |
| Filter on the target | Bilinear with face coordinates across texels (the target is RGB565, not a bump texture) | Smooth gradients across faces |
| Filter on the bump texture | Bilinear, twiddled bump texture only | Neighbouring faces' normals blend: soft edges between faces |

Not offered: bilinear filtering of a bump texture that is not twiddled. It hangs the render (CORE 26, PVR-071). The bump texture here is always twiddled, and a render target is never used as this scene's bump texture.

### Scene 4: cells from the depth test (Voronoi)

**What the viewer sees:** a floor of moving cells, like ice floes, cracked mud or stained glass, made from a few dozen cones each frame.

**How it works** (trick 1):
1. **A 256 × 256 RGB565 render target,** opaque list, depth "greater" with write on.
2. **32 seeds** drifting on slow closed paths. Each seed is a cone: 16 separate triangles round it (48 vertices; the TA takes strips, so each triangle ends its own strip). The tip is at the seed with 1/w = 2.0, the rim at radius 96 pixels with 1/w = 0.5. 1/w is linear across each triangle on the screen, so the depth falls in a straight line with distance, and each pixel keeps the nearest seed. A seed within 96 pixels of the target's edge is drawn again, moved by 256, at each edge it is near, so the texture tiles without a seam.
3. **Colour:** one flat colour for each seed (every vertex the same), so the colour is not bent by perspective.
4. **The seams, by fog** (trick 6). Turn table fog on in the cones' header (`c.gen.fog_type = PVR_FOG_TABLE`). The fog table is indexed by the pixel's own 1/w, and here 1/w is the distance to the nearest seed, so the table becomes any curve of that distance. With `pvr_fog_far_depth(64.0f)` the scaled 1/w runs from 32 at the rim to 128 at the tip: table entries 80 to 112, 32 entries across the cone. Entry k stands for a scaled 1/w of `2^(k >> 4) × (1 + (k & 15)/16)` (`demo/psm/psm_sky.h`, `psm_fog_table`); load the table with `pvr_fog_table_custom` as the ocean demo does. Set the fog colour to the seam colour and the table to 0 (no fog) near the seeds, rising to 1 at a distance d₁: pixels far from every seed, which are the borders between cells, turn the seam colour. Background (`pvr_set_bg_color`) is the seam colour too.

**The check:** every 2 seconds, read the target back (128 KB, about 3.5 ms, BUS-021). For each pixel, plain code on the SH-4 finds the nearest seed under the same 16-sided distance, the target's wrap included. Count pixels whose cell colour differs, leaving out pixels within one pixel of a border. Expect 0. The seam level must lie within 2 codes of the table's value.

**Looks to choose from:**

1. **An ice floe floor (pick this one).** Pale cyan cells with deep-blue seams drift slowly while the floor scrolls under a camera on rails. Scene 6's rings add caustic shimmer on top, additively.
2. **A cut-paper floor.** Cells in flat, saturated paper colours with black seams. The seeds move only every 8th frame, so the floor steps like paper cut-outs moved by hand. Draw the floor texture twice, the lower copy 2 pixels down and darkened, for a paper drop shadow.
3. **Wild: a cracking lava crust.** Use fog mode 2 (`PVR_FOG_TABLE2`): the table's value becomes the cones' alpha and the fog colour their colour (p.123). Write the target as ARGB1555 with its alpha threshold (scene 5), so the seams have alpha bit 0. Draw it as a punch-through texture over scene 5's lava: the crust is dark basalt and the lava glows through the cracks. Shrink the cones over time and the cracks widen. Every cell is one colour in this mode, because fog mode 2 replaces the colour.

**Floor variant:** the target is the floor texture: a floor quad grid textured with it, `PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED`, bilinear allowed (it is not a bump texture), coordinates running 0 to 4 across the floor so it repeats four times. Scroll it by adding the floor's speed to v every frame; the wrap copies keep it seamless. Light it by vertex colour (darker toward the horizon) with `PVR_TXRENV_MODULATE`.

**Error sources and dials** (all safe):

| Dial | How to expose it | What it looks like |
|---|---|---|
| Sides of a cone | 3 to 32 | 4 sides make square or diamond cells, depending on the turn; 6 make honeycomb-like cells; 32 are close to round |
| Cone slope for each seed | A different rim 1/w for each seed | Some cells grow at the others' cost: organic, uneven cells |
| Depth range | Squeeze tip and rim to 1.0 and 0.9999 | The depth buffer's 19-bit mantissa runs out: the borders turn jagged and stepped |
| Seed steps | Move the seeds every n frames | Stop-motion cells |
| Table bands | Fill the fog table in steps | Rings of equal distance round every seed: a contour map |

**When tricks meet:** there is one fog table for each render. If this floor and scene 8's haze share a frame, draw the cells in their own render target pass with their table, wait for that render to finish (`sh4der_pvrx_wait_idle`), then load the haze's table for the main scene. Writing the table while the chip draws changes the render in flight (`PVR_FEATURES.md`, row 26).

### Scene 5: metaballs

**What the viewer sees:** soft blobs that melt into each other where they meet: lava, slime or ink.

**How it works** (trick 2):
1. **A blob texture:** 64 × 64, 8-bit palette, twiddled, filtered. Texel = 255 × (1 − r²)², r the distance from the middle as a share of the radius (0 outside). Palette bank 1 in ARGB8888, entry k = `(k << 24) | 0xFFFFFF`: white with alpha k. That keeps the falloff at 8 bits; a 4444 texture would keep 4.
2. **Render target pass:** a 256 × 256 target. In the translucent list, each blob is a quad with that texture, blend `PVR_BLEND_ONE` / `PVR_BLEND_ONE`, `PVR_TXRENV_MODULATEALPHA`, vertex colour the blob's colour with alpha its strength (160 of 255). Adds do not care about order, so autosort can stay on. The alphas add in the tile, saturating at 255; the colours add too, so a blob's core can carry its own colour.
3. **The threshold:** write the target as ARGB1555, whose one alpha bit is "alpha at or above the threshold" (PVR-028, exact at 128). Set it as `demo/psm/compare/c4_spike.c` does: before the scene is finished, `PVR_SET(PVR_FB_CFG_2, (saved & ~0x00ff0007) | (128 << 16) | 3)`, and put the saved value back after the render is done. A blob alone crosses 128 at a third of its radius; two blobs close together cross it in the gap between them, and merge.
4. **The main scene:** draw the target in the punch-through list (`PVR_LIST_PT_POLY`, `PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED`): alpha bit 0 does not draw. With bilinear filtering, the edge sits where the filtered alpha crosses the punch-through reference (`PT_ALPHA_REF`, 0x005F811C, FACT p.104), which smooths the stair-steps when the target is stretched.
5. **A rim from two thresholds:** draw the same blobs into a second target with threshold 96. It is the same shape, slightly larger. Draw it first in a dark crust colour, then the threshold-128 pool over it: a rim round every blob, with no extra geometry.

**The check:** every 2 seconds, read the target back. On the SH-4, add the same blob texels with the same saturating 8-bit adds and the same threshold. Count pixels whose alpha bit differs, leaving out pixels whose sum is within 2 levels of the threshold (the adds can sit one level off, PVR-040). Expect 0.

**Looks to choose from:**

1. **A lava pool in the floor (pick this one).** Yellow-orange cores from the colour sums, a dark red rim from the second threshold, and scene 4's basalt crust over it, so the lava shows through widening cracks. Blobs rise and sink slowly, like a lava lamp seen from above.
2. **Ink in water.** Black blobs on a paper-white floor. Each starts small at a dropper point, grows and drifts. The second threshold gives a grey bleed round the ink.
3. **Wild: slime on the glass.** The target drawn in front of the whole scene as punch-through: green slime oozes down from the top edge of the screen and the scene shows through the gaps. Make the slime a window instead: inside it, the X-ray hen's bones show (scene 1 drawn inside the slime's mask only).

**Floor variant:** the blobs move in floor coordinates. The target scrolls with the floor (v plus the floor's speed every frame), and blobs near an edge are drawn again on the other side, so the pool tiles. Lift the pool's quad 1 cm above the floor, in the punch-through list.

**Error sources and dials:**

| Dial | How to expose it | What it looks like |
|---|---|---|
| Threshold | Bits 23 to 16 of `PVR_FB_CFG_2`, 1 to 254 | Low: fat, merged blobs; high: small cores |
| Strength | Each blob's vertex alpha | Stronger blobs reach further |
| Falloff shape | Rewrite palette bank 1 (between renders) | A sharp curve makes star-shaped blobs; steps make contour lines, like a topographic map |
| Saturation | Strength near 255 | Peaks flatten into plateaus; with the rim threshold near 255 they show as flat islands |

Not offered: the pack-mode bits (2 to 0) of `PVR_FB_CFG_2`. They stay 3 (ARGB1555). A pack mode with 24 or 32 bits a pixel writes more bytes than the target holds, over whatever lies next to it in video memory, which can be another texture or the display lists, and that can crash the program. Only bits 23 to 16 are a dial.

### Scene 6: moving bump rings

**What the viewer sees:** ripples that run outward across water or ice, scan rings, or a spinning spiral, from one fixed texture and one number a frame.

**How it works** (trick 4):
1. **A 128 × 128 bump texture, twiddled:** elevation 0 everywhere (high byte 0), direction = the phase, `(distance from the middle × 256 / 16) & 255`, so a wave every 16 texels.
2. **Each frame,** Q = (t × speed) & 255. The light word for every vertex is `bump_light(0.5, 0, Q)`: K1 = 128, K2 = 0, K3 = 127. The unit gives `0.5 + 0.5 cos(phase − Q)`, so crests sit where the phase equals Q and move outward as Q grows.
3. **The draw:** a disc mesh (16 sectors × 6 rings) in the translucent list, the bump texture, `c.gen.specular = 1`, `PVR_TXRENV_MODULATEALPHA` (the texel's colour is white and its alpha the level, p.118), blend `PVR_BLEND_SRCALPHA` / `PVR_BLEND_ONE`, so the level scales the vertex colour as it is added. Bilinear filtering is allowed on a twiddled bump texture (REPORTED, skmp: the direction is filtered the short way round the circle).
4. **One ring at a time:** the SH-4 sets each mesh ring's vertex alpha to an envelope, `exp(−((r − c·t) / w)²)`, so one band of ripples travels out and fades. The bump unit draws the fine waves inside it.

**The check:** every 2 seconds, read back one row of levels at 32 values of Q and compare with `128 + 127 cos(phase − Q)`, allowing the measured curve's offset (PVR-096): 3 codes of 8 bits.

**Looks to choose from:**

1. **Rain on a frozen pond (pick this one).** Scene 4's ice floor, ripple rings appearing at random points, each band expanding and fading over 1.2 seconds, pale cyan added over the ice, under a cold fog-mode-2 haze (scene 8).
2. **Sonar.** One big ring from a craft (scene 2) sweeps a dark floor. The fossils of scene 1's floor variant brighten as the ring passes them (the SH-4 sets each fossil vertex's colour from the envelope at its place).
3. **Wild: an op-art floor.** The phase is a spiral (angle plus distance), so Q turns it into a spinning hypnotic spiral. Two layers with Q running opposite ways make moiré storms. Scene 9's colour clamp posterises them.

**Floor variant:** the discs lie on the floor in floor coordinates and scroll with it. The phase texture can also tile across the whole floor (the stripes or a checker of rings), for a sea of moving glints.

**Error sources and dials** (all safe):

| Dial | How to expose it | What it looks like |
|---|---|---|
| Speed and direction | Q's step a frame, negative for inward | Rings out, rings in, or still |
| Contrast | h in `bump_light(h, 0, Q)` | Faint shimmer to hard bands |
| Pattern | Swap the phase texture: rings, spiral, stripes, two centres added | Ripples, hypnosis, scrolling bars, interference |
| Point sampling with a short wave | Point filter, a wave every 2 or 3 texels | Aliasing: shimmering moiré, a deliberate glitch |

Not offered: a bump texture that is not twiddled with bilinear filtering (hangs, CORE 26, PVR-071), so never draw a render target as this scene's bump texture with the filter on. Point-sampled, a render target as a bump texture works (PVR-070).

### Scene 7: palette burn

**What the viewer sees:** a sheet burns: a ragged glowing edge eats across it and leaves a hole, for 1 KB of palette writes a frame and no pixel work.

**How it works** (trick 5):
1. **A 128 × 128 texture, 8-bit palette, twiddled.** Each texel's index is when that texel burns: its distance from where the fire starts plus noise, scaled to 0 to 255, so the edge is ragged.
2. **A palette bank,** ARGB8888, rewritten each frame from the burn level t: entries below t − w are burnt through (alpha 0); entries from t − w to t are the glowing edge, a ramp from deep red at the burnt side to yellow-white at the fresh side, alpha 255; entries from t up are the paper, its own flat colour, alpha 255.
3. **Draw** the sheet in the punch-through list: alpha 0 does not draw, so the hole shows what is behind it. Point sampled for hard edges, or bilinear for a softer edge (the edge then follows `PT_ALPHA_REF`, 0x005F811C).
4. **A glow from the same texels:** the same texture address with another bank (`PVR_TXRFMT_8BPP_PAL(b)` in the header) whose entries are bright only in the edge band and 0 elsewhere, drawn again in the translucent list with blend `PVR_BLEND_ONE` / `PVR_BLEND_ONE`, bilinear. The edge then glows, with no second texture in video memory.
5. **Write the palette only between renders:** after `sh4der_pvrx_wait_idle` and before the next scene begins. A palette holds one value for each render (PVR-043). Each burning surface that needs its own t takes its own bank: four banks for 8-bit textures.

**The check:** draw the sheet 1 : 1, point sampled, into a 128 × 128 RGB565 target, read it back, and compare every pixel with index → palette entry → RGB565 worked out on the SH-4. A point-sampled texel reaches a target exactly with dither off (PVR-023), so expect 0 differences.

**Looks to choose from:**

1. **Burning paper craft (pick this one).** The baked-view craft of scene 2 are paper. When one is hit, its faces burn from the hit point and it flies on as a burning, shrinking outline, then is gone. The glow bank makes the edge shine.
2. **Burning field.** The floor is grass in an 8-bit palette texture whose index is its distance along the floor plus noise. A fire line runs toward the camera ahead of the flight, leaving black char behind it.
3. **Wild: a palette river.** No burn: rotate the palette one entry a frame (classic colour cycling) over an index texture that holds the flow's phase. Water, lava or neon light flows down a channel in the floor with no geometry changing. Rotate two banks at different speeds for crossing currents.

**Floor variant:** looks 2 and 3. The index texture tiles; the floor scrolls by moving v.

**Error sources and dials** (all safe):

| Dial | How to expose it | What it looks like |
|---|---|---|
| Burn speed | t's step a frame | A slow smoulder or a flash fire |
| Edge width | w | A thin crisp line or a wide band of embers |
| Noise | Bake two index textures, smooth and rough | Round burn or ragged lace |
| Palette steps | Edge ramp in 2 to 4 flat steps | A banded, cartoon fire edge |
| Cycling | Rotate the entries by n each frame | Flowing colour |

Not offered: writing a palette entry while the chip is drawing. The palette is one value for each render (PVR-043), the documents say nothing of what a write in the middle does, and the fog registers in the same area are documented as not to be rewritten while drawing (`demo/psm/PVR_FEATURES.md`, row 26).

### Scene 8: fog mode 2 haze and per-vertex fog

**What the viewer sees:** layers of haze that thicken toward the horizon, and models that flash or tint toward a second colour, all from the fog unit.

**How it works** (trick 6):
1. **The haze sheets.** One or two big quads lying over the floor (at 0.5 m and 1.5 m above it), in the translucent list, header `c.gen.fog_type = PVR_FOG_TABLE2`, blend `PVR_BLEND_SRCALPHA` / `PVR_BLEND_INVSRCALPHA`, depth write off. Each pixel's alpha becomes the table's value at that pixel's own depth, and its colour becomes the fog colour (p.123). So the sheet is clear near the camera and thick far away, through any curve.
2. **The table.** 129 values loaded with `pvr_fog_table_custom`, the scale set with `pvr_fog_far_depth(D)`. Entry k stands for a scaled 1/w of `2^(k >> 4) × (1 + (k & 15)/16)`, where the scaled 1/w is D × 1/w clamped to 1 to 255.99 (FACT, p.122; `demo/psm/psm_sky.h`). Fog colour from `pvr_fog_table_color`. Write all of it between renders only (`PVR_FEATURES.md`, row 26).
3. **Per-vertex fog.** A model's header gets `c.gen.fog_type = PVR_FOG_VERTEX` and `c.gen.specular = 1`. The amount is the offset colour's alpha, interpolated (p.123), and the colour is the vertex fog colour register FOG_COL_VERT (0x005F80B4), written with `PVR_SET` as the probe writes the clamp registers. Base colour and alpha are left alone. A polygon has one fog mode, so a model with vertex fog does not also get table fog.

**The check:** a sheet with a step curve, read back over black, compared with the table: the scaled 1/w of each pixel gives the entry pair, interpolated as `demo/psm/compare/sub_spike.c` models it. Allow one 6-bit step (the fog code ran one step low, PVR-049).

**Looks to choose from:**

1. **A canyon run into the heat haze (pick this one).** Two dusty-orange haze sheets thicken toward a pale horizon. The craft of scene 2 fly through it and fade into it with distance. When a craft is hit, vertex fog flashes it white for 4 frames.
2. **A moonlit marsh.** Cold blue-green sheets low over scene 4's ice and scene 6's ripples. Vertex fog tints each tree and post by height, so they rise out of the mist.
3. **Wild: speed rings.** Fill the table in bands (alternating 0 and 1 a few entries wide) and shift the bands by one entry every frame. Haze rings rush toward the camera through every sheet: a warp tunnel from one table. Or put mode 2 on a light-shaft cone with a banded table, so the shaft shows depth slices.

**Floor variant:** the haze sheets lie over the floor and need no scrolling: they show depth, and the depth does not move with the floor.

**Error sources and dials** (all safe):

| Dial | How to expose it | What it looks like |
|---|---|---|
| Table shape | Smooth curve, steps, bands | Soft haze, layered cut-out haze, rings |
| Band shift | Rotate the table one entry a frame, between renders | Rings that rush in or drift out |
| Density | `pvr_fog_far_depth` | The haze moves nearer or farther |
| Flash | Vertex fog amount over 4 frames | A hit flash. Keep flashes under three a second |

**When tricks meet:** one fog table for each render, shared by table fog and mode 2. Scene 4's seams and this haze need separate renders (see scene 4).

### Scene 9: colour clamp and the unused blends

**What the viewer sees:** a neon night street whose glows add up softly instead of clipping to white, shadows that never go fully black, and a film-negative flash.

**How it works** (tricks 7 and 8):
1. **The clamp.** Between renders, `PVR_SET(PVR_COLOR_CLAMP_MIN, PVR_PACK_COLOR(a, r, g, b))` and the same for `PVR_COLOR_CLAMP_MAX`, as the probe disc does. A polygon opts in with `c.gen.color_clamp = 1`. The clamp acts before fog (FACT, p.208). With a floor of 0.08 and a ceiling of 0.92 on every world polygon, blacks lift and whites soften, like a film print.
2. **Screen blend for glows:** soft glow quads in the translucent list with `c.blend.src = PVR_BLEND_ONE`, `c.blend.dst = PVR_BLEND_INVDESTCOLOR`. As a destination factor, KallistiOS's "dest colour" names mean the other colour, the source's. The result is `src + dst × (1 − src)`: overlapping glows approach white and never clip to a flat patch.
3. **The negative flash:** a white full-screen quad with `src = PVR_BLEND_INVDESTCOLOR` (1 − the frame), `dst = PVR_BLEND_ZERO`. One or two frames at a time, never more than three flashes a second.
4. **A bright pass by subtraction:** three layers, invert, add s, invert, leave `max(frame − s, 0)` (trick 8). Only the brightest neon is left.

**The check:** a grey ramp with the clamp on and off, and a ramp under a screen-blended ramp, read back. Compare with `min(max(v, floor), ceiling)` and with skmp's blend rule: `out = sat((src × ks >> 8) + (dst × kd >> 8))`, where a factor of 255 counts as 256 (REPORTED). Expect exact matches, before the 565 cut.

**Looks to choose from:**

1. **A neon street on rails (pick this one).** Flat-shaded buildings, signs drawn as screen-blended glow quads, the film-print clamp on the world, and blob shadows on the floor through a multiply layer whose clamp floor keeps them from going black.
2. **Negative beat.** Every second beat (at most three a second), the invert pass flips the street to its negative for one frame.
3. **Wild: blend roulette.** A button steps the glow layer through all 64 pairs of the eight source and eight destination factors. Some pairs darken, some invert, some multiply the frame by itself; a few are beautiful. Clamp the floor in one channel only (red 0.3) for red shadows everywhere.

**Floor variant:** screen-blended light pools (`sh4der_pool.h` discs and wedges) on the scrolling floor, which overlap without clipping, and the clamped shadow layer.

**Error sources and dials** (all safe):

| Dial | How to expose it | What it looks like |
|---|---|---|
| Clamp floor and ceiling, each channel | The two registers, between renders | Lifted blacks, soft whites, tinted shadows |
| Blend pair | Step through the 64 factor pairs | Everything from soft glow to inverted mess |
| Subtract level s | The middle layer's colour | More or less of the picture survives the bright pass |

Not offered: the blend's source and destination select bits (the secondary accumulation buffer). These are separate bits from the factors. Reading that buffer races the tile write-out, and one setting leaves later polygons' alpha stuck at 0 (REPORTED, skmp).

### Scene 10: mip-level masks and the 2-D curve

**What the viewer sees:** a floor whose material changes with distance with no per-vertex work, and headlight pools with shaped beams.

**How it works:**
1. **Mip levels as pictures** (trick 12). A 256 × 256 RGB565 texture, twiddled and square (mip maps need both, p.147), mip mapped: `c.txr.mipmap = PVR_MIPMAP_ENABLE`. Its levels lie in video memory from 1 × 1 up, each at its own offset (FACT, p.148, for textures without a palette): 1 × 1 at byte 0x6, 2 × 2 at 0x8, 4 × 4 at 0x10, 8 × 8 at 0x30, 16 × 16 at 0xB0, 32 × 32 at 0x2B0, 64 × 64 at 0xAB0, 128 × 128 at 0x2AB0, 256 × 256 at 0xAAB0. Fill each level with a different picture, not a smaller copy: the chip picks the level from how fast the texture coordinates change on screen, which grows with distance and with a slanting view (p.210). So level 0 shows near the camera, the small levels far away.
2. **The 2-D curve** (trick 10). A 64 × 64 texture holding `falloff(u) × shape(v)`. A headlight's wedge on the floor (`sh4der_pool_wedge`) carries u = distance along the beam over its reach and v = the angle from its axis over the half angle, per vertex. The chip interpolates u and v (perspective-correct) and reads the table for each pixel. Additive blend. The shape can be anything: a soft cone, slats, a star.

**The check:** the 2-D curve point-sampled 1 : 1 into a target and compared with the table at the interpolated coordinates (within one texel at the edges). The mip bands: count the pixels of each level on a floor plane and compare with skmp's level rule worked out in plain code (REPORTED: K from the coordinates' slopes, times w², cut to 8 bits). Allow 2 % of a band's pixels, since the rule is reported, not measured by us.

**Looks to choose from:**

1. **A material horizon (pick this one).** Level 0 is grass blades, the middle levels pebbles and sand, the small levels the haze colour: the floor turns from grass to sand to haze as it recedes, and meets scene 8's haze seamlessly. The craft carry headlights with slatted beams from the 2-D curve.
2. **A speed rainbow.** Each level a flat colour of the rainbow on a dark floor. The bands sit still in front of the camera while the floor races under them.
3. **Wild: the floor that whispers.** Each level an unrelated picture: a face at level 3, a word at level 5. The messages show only at their own distance and slide along as the camera moves.

**Floor variant:** it is a floor. A render target has no mip levels, so this works only on textures loaded at start, never on an animated floor (scenes 4 and 5).

**Error sources and dials:**

| Dial | How to expose it | What it looks like |
|---|---|---|
| Mip bias | `c.txr.mipmap_bias`, from `PVR_MIPBIAS_0_25` up | The bands slide nearer or farther |
| Trilinear | `PVR_FILTER_TRILINEAR1` and `2`, two passes (p.209) | Hard bands turn into smooth blends |
| Level pictures | Swap the level contents | Grass to sand, rainbow, hidden words |
| Beam shape | Rewrite the 64 × 64 table | Soft, slatted or star beams |

Not offered: mip maps on a texture that is not square and twiddled. The documents support only twiddled squares and do not say what the chip does with anything else.

**Built:** `include/sh4der_mipmask.h` ([page](../effects/mipmask.md)); the scene is DUSK CONVOY on the PVR hacks disc (`demo/pvrhacks/ph_s10.c`). The beam carries u across and v along (not the angle): on a flat quad both are affine in the world position, so the interpolation is exact.

### Scene 11: the modifier-volume box test

**What the viewer sees:** shadow shapes that wrap exactly over every block and the floor, like a shadow-puppet theatre in 3-D. Its first job is to settle the disputed exclusion rule (trick 3).

**How it works:**
1. **Init** with modifier bins on: `pvr_init_params_t` with 16 for the opaque modifier list, as the probe disc does (`demo/probe/probe.c`, `main`).
2. **The receivers:** floor and blocks with the probe's cheap-shadow header: `c.fmt.modifier = 1`, `c.gen.modifier_mode = 0`. Every frame, `pvr_set_shadow_scale(1, 0.5f)` (one switch for the whole frame).
3. **The volumes,** in `PVR_LIST_OP_MOD`: each a closed box of 12 triangles, the first 11 under a header from `pvr_mod_compile(&h, PVR_LIST_OP_MOD, PVR_MODIFIER_OTHER_POLY, PVR_CULLING_NONE)`, the last under one that closes the volume: `PVR_MODIFIER_INCLUDE_LAST_POLY` for an inclusion box, `PVR_MODIFIER_EXCLUDE_LAST_POLY` for an exclusion box.
4. **The test:** box A, inclusion, and box B, exclusion, overlapping over the floor. Page 108's words predict a shadow of A less B. Its formula, and skmp's model, predict A inside B's screen footprint only where B also holds the surface, and A unchanged elsewhere. Read the frame back (the floor white, shadow grey) and compare it with both predictions, each worked out in plain code. The result page names the reading the console follows. That decides whether exclusion can carve lights out of darkness.

**The check:** the same read-back, pixel by pixel against the winning prediction, leaving out one pixel at every edge. Expect 0 (an inclusion volume was exact, PVR-044).

**Looks to choose from:**

1. **A shadow-puppet street (pick this one).** Volumes extruded from flat silhouettes (a hen, a hand, a craft) glide over the floor and the blocks. The darkness bends exactly over every step and edge, which no projected texture does.
2. **Shadows from the eye.** Extrude each craft's own triangles straight back along the view, a few pixels lower: everything behind a craft darkens, offset slightly, like a light just above the camera. A 3-D drop shadow with no light maths.
3. **Wild: cut-out light.** Only if the console follows the words of p.108: one inclusion volume over the whole scene (everything dark) and exclusion volumes as torch cones that cut light out of it.

**Floor variant:** the puppets' shadows over the scrolling floor and its stones. The volumes are world shapes, so they need no scrolling of their own.

**Dials:** shadow scale 0 to 1 (one value a frame); the number of volumes; the extrusion offset of look 2. The two-parameter mode (a lit and a dark set of colours on each polygon) failed on our console and is not part of this scene. It is not a hang, but it is unsettled (trick 3).

Not offered: modifier volumes in the translucent list. skmp's test of them gave a black frame, cause not found (REPORTED). Every volume is closed: an open one gives wrong areas.

### Scene 12: a divide across a quad

**What the viewer sees:** a perspective floor grid whose screen places come from a divide done by the PVR's texture unit, drawn over the SH-4's own answer.

**How it works** ("A divide, by interpolating across a quad" on the vertex page):
1. **Per vertex,** the SH-4 forms p = w − x and q = w + x (and the same with y). This scene shows the divide, so it lets the SH-4 do those two adds; the full PVR transform is Route 2's job.
2. **The divide pass:** for each vertex and each coordinate, one quad one pixel wide and one tall in a 32 × 16 RGB565 target (a 16 × 16 grid: 256 vertices, 512 quads). Its left corners carry 1/w = p and U = 0, its right corners 1/w = q and U = 1. The pixel's sample point must sit in the middle of the quad: with HALF_OFFSET bit 1 set the sample is at the pixel's centre, so the quad spans the pixel exactly; with it clear, shift the quad by half a pixel. Depth compare "always", no depth write.
3. **The function texture:** 1024 × 8 RGB565, not twiddled, point sampled, clamped. Texel k holds the top 16 bits of the float `640 × (k + 0.5) / 1024` (for y, 480). The pixel the quad writes is then the top half of the screen coordinate.
4. **Read back** with `sh4der_pvrx_vram_download`, and copy each halfword into the top half of the vertex's X or Y, the bottom half 0. Draw the floor grid one frame late.

For a finer answer, a second texture holds the low 16 bits of the same floats, and a second quad for each coordinate writes them: the whole float arrives. Clip the grid at a near plane on the SH-4 first: a vertex outside the view makes p or q negative, and the divider negates a negative 1/w wrongly (REPORTED).

**The check:** each read-back coordinate against the SH-4's own divide. Allow 1 pixel with one texture, 0.2 with two.

**What the built scene does instead:**

1. Texel k holds the middle of its step as a 16-bit fraction, 64 k + 32 (the answer's place in a range, not a float).
   One texture gives one part in 1,024 of the range: 1.25 pixels per step for a range of 1,280 pixels, so at most
   0.625 pixels off, inside the check's 1 pixel.
2. The finer answer: a second triangle whose U runs from 0 to 8, through the same texture with U repeating, picks
   texel (8,192 t) mod 1,024. The coarse answer says which of the eight turns it was. Together: one part in 8,192,
   at most 0.08 pixels off, inside the check's 0.2.
3. One triangle per divide, not a quad: two corners on the pixel's left edge with p, one at the middle of its right
   edge with q. Its 1/w and U are the same planes as the quad's, and the pixel's centre is strictly inside it.
4. The rows of 256, 64 and 16 steps give the "hand-drawn perspective" look from the same texture, chosen by V.
5. p and q come from a range [lo, hi]: b = (2n - (lo + hi) d) / (hi - lo), p = d - b, q = d + b. A corner whose answer
   falls outside the range gets p = q = 1 and is not drawn; the scene keeps its range and its nearest row such that no
   such corner's line would show on screen.
6. The target in the scene is 64 x 32 (four blocks of 16 x 16: coarse x, coarse y, fine x, fine y), not 32 x 16.
7. The function texture is twiddled, not "not twiddled" as step 3 says: the fine pass needs U to repeat, and a repeat
   on a texture that is not twiddled has not been shown on this console. Twiddling changes where each texel is kept,
   not what it holds, so the pixel the triangle writes is the same.

**Looks to choose from:**

1. **A neon grid at sunset (pick this one).** Magenta lines on black scroll toward a banded sun; the SH-4's answer is a thin cyan wire under them. The corner thumbnail shows the target: a strip of the floats' bit patterns, which looks like a barcode.
2. **Hand-drawn perspective.** A function texture with 64 steps instead of 1,024: the grid snaps to a coarse lattice and wobbles like a pencil sketch.
3. **Wild: the dolly zoom.** Feed `p = w − k·x` and `q = w + k·x` with k swinging slowly: the field of view breathes while the floor stays put under the craft, the vertigo shot. Push k past the edges and the floor curls up at the sides.

**Floor variant:** it is the floor. This is the route a floor needs, since scene 2's baked views cannot be one.

**Error sources and dials** (all safe):

| Dial | How to expose it | What it looks like |
|---|---|---|
| Function texture size | 64 to 1,024 texels | Coarse snapping to smooth |
| k | The SH-4's scale on x and y | Dolly zoom, curling floor |
| Lag | Draw from an older read-back | The grid trails the camera |
| High half only, or both | Use one texture or two | Coarse or exact |

Not offered: anything but finite on-screen numbers in the function textures. Their values go straight into the vertices the TA draws.

### New scenes not on the list

- **Fossil sonar.** Scene 1's buried skeletons under scene 4's ice, with scene 6's sonar ring brightening each bone as it passes and scene 8's cold haze over all.
- **The burning squadron.** Scene 2's paper craft burn with scene 7's palette as they fly, over scene 5's lava, which their ash falls into.
- **Ink tide.** Scene 5's ink blobs spread over a paper floor, scene 6's rings run through the ink, and scene 9's screen blend lights it from below.


## Dead ends and hazards

| Thing | Why not | Source |
|---|---|---|
| The secondary accumulation buffer as a second register for each pixel | It is the tile buffer that is being written out: reading it races the write-out and corrupts lines at random, and one blend setting leaves later polygons' alpha stuck at 0 | REPORTED (skmp, accbuf and blendsel tests); FACT for the buffer itself (p.111) |
| Multipass region entries that keep depth between passes | Two empty such tiles in a row hang the render | REPORTED (skmp) |
| Changing the translucent sort mode for one tile | Can hang the render (CORE 22) | FACT (p.406) |
| Bilinear filtering of a bump texture that is not twiddled | Hangs (CORE 26) | FACT (p.407); PVR-071 |
| Degenerate triangles with culling off | Fill whole 32-pixel tile rows | REPORTED (skmp); PVR-082 |
| Fog as a depth code for the depth-fade map | Works, but runs about one 6-bit step low, where the ramp is within one code | PVR-049, PVR-095 |
| A palette on a rendered picture | Palette textures are twiddled; render targets are not | PVR-072 |
| A lookup table on the finished frame, or an offset read | No dependent read | post-PVR tricks |

## Ranked by value against the cost of testing

Ranked for effects (for vertex work, see the other page). Each saves or adds at least a whole effect, not a few microseconds.

1. **Modifier-volume torch cone (3).** An exact 3-D torch light for almost no fill. Needs a project decision first, then the exclusion test, and the lit look needs the two-parameter mode, which has not yet drawn right on our console.
2. **Per-pixel max from the depth test (1).** A new family of animated cell textures from a handful of triangles.
3. **Moving bump patterns (4).** Rings, scans and shimmer from one static texture; the mechanism is measured.
4. **Palette curves (5).** Burns, wipes and dissolves for 1 KB a frame.
5. **Fog mode 2 and per-vertex fog (6).** Free depth fades and hit flashes; both modes seen working.
6. **Metaballs (2).** A new look, two measured parts.
7. **The screen blend and the three-layer subtract (8).** Small, cheap to try inside an existing effect.
8. **Colour clamp floor (7)**, **silhouettes (9)**, **2-D curves (10)**, **mip-level masks (12)**.
9. **Textured background (11).** Needs a change to KallistiOS before any test.

## Ledger rows to write

The probe disc's build 2 results are only in `demo/probe/README.md`: cheap shadow, fog mode 2, the bump format and the colour clamp passed; the two-parameter volume mode failed on the opaque and translucent lists. Each should have its own ledger row (OBSERVED, one console) before anything is built on it.

## Cross-use: where these finds could help the effects

For each find above, this section asks which effect in the library could use it and what has to be settled first. Every row is an idea, not a plan. Status is ESTIMATE unless the row says otherwise. The numbers in the first column are the sections above.

| Find (section) | Effects it could help | What it would add | What stands in the way |
|---|---|---|---|
| Nearest-point cells from the depth test (1) | [Water](../effects/water.md): cell light for caustics, the moving light pattern on the floor under water (the per-vertex version is in [the gems page](gems-depth-techniques.md), J5). [Pool](../effects/pool.md): where two lamp pools overlap, keep the brighter one instead of adding them. [Puddle](../effects/puddle.md): rings that meet with no seam | Moving cell patterns from a few flat cones, and a maximum where a sum runs now | Each cone is made of flat facets, so its cells are polygons, not circles. Cost not measured |
| Metaballs (2) | [Puddle](../effects/puddle.md): two puddles join as they fill. [Splash](../effects/splash.md): neighbouring crowns join. [Emit](../effects/emit.md): drips that run together | A liquid edge with no extra geometry | A render target pass for the blobs. The threshold is one bit of alpha (PVR-028) |
| Moving bump pattern (4) | [Holo](../effects/holo.md): a scan ring over the chest, as a second layer. [Visor](../effects/visor.md): a rolling bar across the picture. [Water](../effects/water.md): glitter that moves across the ripples | A pattern that travels, from one texture and one number a frame | The pattern repeats, so one ring needs a window: a mask in a second texture, or a punch-through. The texture stays twiddled (PVR-071) |
| Palette curves (5) | [Cloud volume](../effects/cloudvolume.md) already draws through a palette. A palette changed each frame could turn the clouds to sunset colours with no new march. [Impact](../effects/impact.md): a burn edge that spreads over a scorch. [Blade](../effects/blade.md): a pulse that runs along the blade | Colour changes for 1 KB written each frame, with no pixel work on the SH-4 | One palette value for each render (PVR-043). Each texture picks its own bank, so each can have its own curve |
| Fog mode 2 (6) | [Mist](../effects/mist.md): a sheet fades by its own depth across its width. The mist's near fade is one value per sheet now. [Distance fade](../effects/distfade.md): a layer's fade could come from the fog table instead of per-vertex bytes | A per-pixel fade curve on alpha, free on the SH-4 | One fog table a frame. The [torch](../effects/torch.md) bends that same table for its reach, and the [look](../effects/look.md) glare changes the fog too. The depth is the distance along the view, not along the ground |
| Per-vertex fog as a second colour (6) | [Fur](../effects/fur.md) and [boxfur](../effects/boxfur.md): a hit flash to white on a furry model. [Blade](../effects/blade.md): a fade to a colour in place of its cloak fade | A model flashes or tints, with its base colour left alone | One second fog colour a frame. The offset colour must be on, which adds setup for each triangle (REPORTED, skmp) |
| Screen blend, one layer (8) | [Look](../effects/look.md): a grade kind that lifts the picture without the hard clip of an add. [Glow](../effects/glow.md): the bloom added with the screen blend, so a bright spot does not go flat white | Softer light in one layer, with no read-back | The glow adds its bloom now, so the new blend changes how it looks. Judge it on a console |
| Modifier-volume torch cone (3) | [Torch](../effects/torch.md): a light cone in the world that lights walls and floors exactly. The screen circle fits only the view | Exact three-dimensional light for a few triangles | A project decision. Modifier volumes were excluded, with no reason recorded (`demo/psm/PVR_FEATURES.md`). A torch is a different use, but it is the same decision, so ask before any spike. The cone can only mark what it lights, and lighting it needs the two-parameter mode, which has not drawn right on our console yet (section 3) |
| Per-pixel Fresnel, the curve of two values (10) | [Water](../effects/water.md): the reflection's share per pixel. The coarse setting of the ocean demo (about 2,000 triangles) would look smoother | A smooth Fresnel on big water triangles | The value is worked out per vertex, then read through a one-dimensional ramp texture. ESTIMATE |

**Materials.** Of the material ideas, only the Fresnel row is new. A sharper highlight already comes from the normal map's grey squares ([normal map](../effects/normalmap.md)), so no find adds to it.

**Shafts.** None of the finds fits [shafts](../effects/shafts.md). It works on the frame read, and no find writes depth back into the picture.

**From the vertex page:**

- **Bump lighting for each vertex (route 1)** fits models that move or bend under a fixed light. A static model under a fixed light can have its lighting baked once at load. But a character that turns or animates changes its angle to a fixed sun every frame: each bone sees the light from a new direction. The skinned hero's per-vertex lighting costs the SH-4 0.40 ms a frame (SH4-079), and that is the job route 1 takes over, one quad per bone. It needs no moving light ([static lights](../methods/static-lights.md)).
- **Matrix by palette (route 2)** is too coarse for a shadow map. Its numbers keep only 5 or 6 bits, and a shadow map needs more.
- **Morph (route 3)** has no user yet. A flag, a cloth or a face pose would be the first.

**Dead ends:**

- **A toon ramp on the lit level** cannot be built. The bump unit's output cannot index a palette, and a palette texture cannot be a render target (PVR-072). A toon ramp works only on values stored ahead of time.
- **The visor's night and thermal looks** read the picture, so no stored curve or palette reaches them.
- **A three-layer subtract for the glow's bright pass** costs about 2.3 ms at 320 × 240 (0.77 ms a layer, PVR-004). It is worth it only if the picture read it would replace costs more.

**Decision for the lead:** whether a torch cone may use modifier volumes.

## Related

- [Making the PVR do vertex work](pvr-vertex-work.md)
- [Tricks from after and around the PVR](post-pvr-tricks.md)
- [PVR bugs as features](pvr-bugs-as-features.md)
- [Depth fog ideas](depth-fog-ideas.md), [depth shading ideas](depth-shading-ideas.md), [GPU Gems depth techniques](gems-depth-techniques.md)
- [Bump compare chain](../shadows/bump-compare-chain.md), [Soft Particles (Depth Fade)](../effects/depthfade.md)
- [PVR ledger](../hardware/ledger-pvr.md)
