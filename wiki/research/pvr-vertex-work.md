---
title: "Making the PVR do vertex work"
tags: [research, pvr, vertex, lighting, transform, palette, bump]
updated: 2026-12-07
sources: [third_party/sega-docs/DreamcastDevBoxSystemArchitecture.pdf (pp.91, 96, 102, 107-123, 127, 139-140, 153, 178-186, 203-211), wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-sh4.md, wiki/hardware/ledger-bus-dma.md, demo/probe/README.md, third_party/skmp/dreamcast-tests (a932980) pvr-tests/PIPELINE_SHAPE.md, third_party/skmp/polly2-rtl docs/spec/tsp.md]
---
# Making the PVR do vertex work

**What you will learn:** whether the PVR (the Dreamcast's graphics chip) can be made to do jobs that normally belong to the SH-4 (the main processor) before a vertex is sent: moving points (a transform), lighting them (a brightness from the angle between the surface and the light, N·L), or blending two shapes (a morph). For each job the page says whether the hardware can do it at all, which parts of the chip do the arithmetic, how precise the answer is, and what it costs. It ends with the design of one small test disc that would prove it on a console.
**For:** anyone deciding whether to build that test. Research, not a recipe.

**Status: nothing on this page has run.** Every route is **ESTIMATE** until the test disc runs. Each route is built from parts that have their own rows: FACT means Sega's *Dev.Box System Architecture* manual (cited by page), MEASURED means a row in our hardware ledger, REPORTED means skmp's console tests of the PVR (`third_party/skmp/dreamcast-tests`, commit a932980, read for facts only), OBSERVED means seen working on a console with no figures kept. Speed and precision are reported for every route, but neither rules a route out: the question here is only whether the chip can do the work.

## The short answer

Yes, for four jobs, using parts we have already seen working on a console:

| Job | How the PVR does it | Pieces | Likely to run |
|---|---|---|---|
| **Placing rigid models from baked views** (the first spike) | The texture filter blends, for every vertex at once, screen places stored at build time for a grid of orientations | palette texture, bilinear filter, render target, read-back, a table copy on the SH-4 | **Most likely.** Only ordinary paths. See "Baked views" |
| **N·L lighting for each vertex** | The bump unit: one quad, one pixel for each vertex, the vertex's normal stored as a bump texel | bump unit, render target, read-back | **Most likely.** Every piece is MEASURED |
| **A matrix times a point** (a 2-D rotate and scale, or a 3 × 3 matrix with a translation) | Palette lookups that hold the matrix's products, added together in two or three passes | palette texture, additive blend, render target, read-back | Likely. One piece (8-bit palette entries) is FACT, not run here |
| **A morph between two shapes** | One alpha blend of shape B over shape A | two textures, alpha blend, render target, read-back | Likely: plain blending |

Two more are possible but crude, and one is blocked:

- **Points on a plane moved by the PVR's own texture mapping** (a picture of dots drawn onto a transformed quad). The chip really moves the points, but finding them again means reading and searching the whole picture.
- **Testing whether each vertex is inside a volume** (a shadow volume, a light cone) with a modifier volume. Possible, one vertex a pixel at its own screen place.
- **The projection divide (x / w) of a point the PVR has transformed is blocked.** See "What the PVR cannot do".

The idea under all of them: **make a small picture in which each pixel stands for one vertex.** The inputs sit in textures, one texel for each vertex, made once at load when they do not change (a model's normals, its rest pose). Each frame the PVR draws one quad per pass over that picture into a render target (a texture the PVR draws into). The per-pixel parts of the chip do the arithmetic. Then either the SH-4 copies the result back (the copy by PVR DMA runs at about 37 MB/s, BUS-021, BUS-051), or a later pass uses it as a texture.

## Where the arithmetic comes from

The PVR has no vertex unit: the tile accelerator (the TA, the part that takes the triangles) takes vertices that are already on the screen, as x, y and 1/w (FACT, §3.7.4.3 and §3.7.5.3, pp.178-186: the vertex formats). So every route below does vertex work in the **per-pixel** stages, with one pixel standing for one vertex. These are the stages, in the order a pixel meets them (FACT, Fig. 3-14, p.110):

| Stage | What it computes on a pixel | Precision | Status |
|---|---|---|---|
| Texture read, point sampled | One texel copied exactly when dither is off | 16-bit texel | MEASURED (PVR-023, PVR-025) |
| Palette texture | An 8-bit index looks up one of 256 entries (4 banks of 256 for 8-bit indices); an entry can be 8 bits for each of A, R, G, B | 8 bits a channel | FACT (p.140); one value a render, MEASURED (PVR-043) |
| Texture times vertex colour (modulate) | `colour × texel` for each channel, cut to 8 bits | 8 bits, truncated | FACT (p.210); the rounding REPORTED (skmp: `(a × b) >> 8`) |
| Bump unit | `K1 + K2·sin S + K3·cos S·cos(R − Q)`: a dot product of the texel's normal (angles S, R) with a light given by four numbers per polygon | 8 bits | FACT (pp.118-120); MEASURED (PVR-045, PVR-096) |
| Offset colour | An add after the texture | 8 bits | FACT (p.210) |
| Colour clamp | A floor and a ceiling for each channel, one pair for the whole frame | 8 bits | FACT (pp.208, 353); OBSERVED (probe disc, screen 6) |
| Fog table | A curve of 128 entries looked up by the pixel's own 1/w | 8 bits | FACT (p.122); MEASURED (PVR-049) |
| Blend | `out = src × a + dst × b`, each of a and b one of eight factors, then a saturating add. No subtract, no min or max | 8 bits a channel in the tile | FACT (p.207); MEASURED (PVR-040, PVR-041) |
| Write-out to a render target | 16 bits a pixel only: RGB565, 1555, 4444 or 0555. Dither off keeps the top bits | 4, 5 or 6 bits a channel | FACT (p.127); MEASURED (PVR-022, PVR-028) |

Two limits matter for every route:

- **A render target keeps 5 or 6 bits a channel.** The arithmetic inside the chip is 8 bits a channel, but a render target can only be written as RGB565, 1555 or 4444 (PVR-027). In RGB565, red and blue keep 5 bits and green keeps 6. So a result copied back from a render target is good to about 1 part in 32 (red, blue) or 64 (green). The screen itself can be written at 8 bits a channel (RGB888, 0888 or 8888, p.127), which would keep all 8 bits if the SH-4 reads the screen instead; that path is untried here. Under KallistiOS a render target takes the screen's pixel mode, and a 32-bit screen breaks render targets (PVR-027), so one program cannot use both without a mode change between them.
- **There is no subtract.** A signed value is stored with a bias (0.5 means zero), and every table is built so its entries never go below 0 or above 1. The SH-4 takes the bias off when it reads the result.

## Route 1: N·L lighting for each vertex, through the bump unit

**What it computes:** for every vertex of a model, how much it faces a light, `N·L`, the same number the SH-4's lighting loop works out.

**How it works:**

1. **At load,** turn each vertex's unit normal into one bump texel: the angle S (0 to 90 degrees above the texture's plane, 0 to 255) and the angle R (round the plane, 0 to 360 degrees, 0 to 255) (FACT, p.139). Lay the texels out as a square picture, one texel per vertex. A bump texel only describes the upper half of a sphere (S is 0 to 90 degrees), so split the vertices into two groups. Call the axis out of the texture's plane "up" (Sega's page calls it y, p.119; this page calls it z). Those whose normal points up (z ≥ 0) are stored as they are, and the others are stored with z made positive. Each group has its own picture, or its own half of one picture.
2. **Each frame,** turn the light into the model's own space: one rotation per model, on the SH-4. For each group, set the four bump numbers from the light (FACT, p.120): `K1 = 1 − h`, `K2 = h·sin(elevation)`, `K3 = h·cos(elevation)`, `Q` the light's angle round the plane. For the second group, flip the light's z the same way the normals were flipped; the dot product does not change.
3. **The sign problem.** K1, K2 and K3 are bytes from 0 to 1 (p.119), so a light below the texture's plane (a negative elevation, which would need a negative K2) cannot be given. Use the opposite light, `−L`, for that group instead: the unit then gives `K1 − h·(N·L)`, and the SH-4 turns the byte the other way round when it reads it. With `K1 = 0.5` and `h = 0.5` every group's answer lands between 0 and 1, centred on 0.5. This is the same encoding our shadow compares already use (128 + 127·sin, PVR-045).
4. **Draw** one quad per group into a small render target, point sampled, one pixel per texel, with the texture mode that turns the bump level into a grey: Decal Alpha over a black base colour, blend ONE / ZERO. The texel's colour is white and its alpha is the level (p.118), so Decal Alpha gives `white × level + black × (1 − level)`, a grey equal to the level in R, G and B. This is the first pass of Sega's own recipe (method A, Fig. 3-23, p.120) and what the probe disc's bump screen does. The K numbers are read from the third vertex of the strip and every one after it (p.118), so give every vertex of the quad the same K1K2K3Q in its offset colour.
5. **Read back** the green channel (6 bits) of each pixel, and remove the bias.

**Why it should run:** a render target read as a bump texture worked (PVR-070), the bump unit's output as a level is measured (PVR-045, PVR-096), a punch-through test on that level was measured (PVR-065), and the bump format drew right on the probe disc (OBSERVED, `demo/probe/README.md`, build 2).

**Precision (ESTIMATE):** the level is 8 bits, but its curve is a measured table, not an exact sine (PVR-096: at a window of 32, the console's edges sit 2 codes inside the cosine's). The normal is stored to about 0.35 degree (S) and 1.4 degrees (R). Written as RGB565, the green channel keeps 6 bits. So expect the answer within about 2 to 3 % of full scale, against a float N·L.

**For skinned models:** a vertex that follows one bone keeps its normal fixed in that bone's space. Put each bone's vertices in their own block of the picture and give each block's quad that bone's light. One quad per bone, with no per-vertex work on the SH-4 for the light. Vertices shared between bones get the main bone's answer (crude).

**Cost (reported, not a reason to drop it):** for the 1,465 vertices of the skinned hero, a 64 × 24 picture (1,536 texels) is two tiles of 32 × 32 pixels (a 40 × 40 one would cover four). The fill is a few microseconds. The render target pass has a floor of about 3.2 ms when it goes through the whole screen's tile list, and much less when the tile list is cut to the target's tiles (375 µs for 20 tiles; PVR-004, PVR-092). Copying 64 × 26 × 2 bytes back by PVR DMA takes about 90 µs at 37.6 MB/s (BUS-021; DERIVED). For comparison, the SH-4 lights those 1,465 vertices in 0.40 ms (SH4-079). To avoid a stall, use the answer one frame late: compute in this frame's render, read it in the next.

**A version that never comes back to the SH-4:** give each triangle of the model its own texel and point it at that texel with its UVs. The model then samples the lighting picture directly, which gives one light level per face (flat shading), and the SH-4 never touches the light result at all. A per-vertex (smooth) version this way is not exact, because bilinear filtering over a triangle is not a straight interpolation.

## Route 2: a matrix times a point, through palette lookups

**What it computes:** `x' = a·x + b·y + c·z + t` for every vertex, for each of up to three outputs at once (in red, green and blue). A 2-D rotate and scale is the two-input case.

**How it works:** a matrix times a point is a sum of terms, and each term depends on one input only. A palette is a table of 256 entries with 8 bits in each of A, R, G and B. So a palette can hold one input's three products at once.

1. **At load,** store each input coordinate of each vertex as an 8-bit index in its own palette texture (x in one, y in another, z in a third), one texel per vertex. The 8-bit index is a fixed-point value from −1 to +1. Palette textures must be in the PVR's interleaved (twiddled) order (PVR-072), so the SH-4 writes them in that order once.
2. **Each frame,** the SH-4 fills one palette bank for each input: entry `i` of the x bank holds `(a_R·v(i), a_G·v(i), a_B·v(i))`, where v(i) is the value index i stands for and a_R, a_G, a_B are the matrix entries in x's column, each with a bias so the entry stays between 0 and 1. The banks' biases must add up to the output's one bias (0.5), and the passes' terms together must stay inside 0 to 1, so split the bias between the banks and scale the matrix to fit; a bias of 0.5 in each bank would saturate. That is 256 entries a bank, 768 for three inputs, 3 KB in all. The fourth bank can hold the translation, or a second matrix's column.
3. **Draw** one quad per input into the render target: the first with blend ONE / ZERO (a plain write), the others with ONE / ONE (a saturating add). Point sampling, dither off. Each pixel then holds `M·p + bias` in its red, green and blue.
4. **Read back,** take the bias off on the SH-4.

The palette format is set for the whole frame (one format a frame, p.140), and a palette entry has one value for the whole render (PVR-043). So one render does one matrix, or four matrices if each uses one bank for a 1-input job. For a model with many bones, the second form below takes over.

**KallistiOS's palette calls, and what bites.** `pvr_set_pal_format(PVR_PAL_ARGB8888)` writes the format register and `pvr_set_pal_entry(idx, value)` writes one entry (idx 0 to 1023; bank b of an 8-bit texture is entries 256·b to 256·b + 255). Both write the chip at once, with no queue:

- A bank rewritten while an earlier render is still drawing changes that render too. Write the banks for render N + 1 only after render N's render-done wait (`sh4der_pvrx_wait_idle`), and the 8 angles of test stage 1 are 8 renders with a wait between each.
- The format register is one for the whole program. Set it after every `pvr_init`, and check that nothing else on screen (a menu, a font) uses palettes in another format.
- The bank goes in the texture format word with `PVR_TXRFMT_8BPP_PAL(b)`, b from 0 to 3. Those bits are the same bits as the non-twiddled and stride flags, so never OR `PVR_TXRFMT_NONTWIDDLED` into a palette texture's format (KallistiOS's own header says so).
- Keep the palette textures point sampled: ARGB8888 entries with filtering draw at about half speed (p.140).

**A second form with no palettes:** use plain grey textures and set each quad's vertex colour to the matrix entries. The unit multiplies each texel by the vertex colour (modulate, p.210), and the additive passes sum the terms. Negative entries use a second texture that holds `1 − value`. This form takes one quad per bone, so a skinned model with many bones is one render, but each product is cut to 8 bits (REPORTED, skmp: `(a × b) >> 8`, no rounding).

**Why it should run:** additive blending saturates as expected (PVR-040), a texel reaches a render target exactly with dither off (PVR-023), and palette textures draw (PVR-006). The 8-bit-a-channel palette entry format (ARGB8888) is FACT (p.140) but has not been drawn in any of our programs.

**Precision (ESTIMATE):** each term is rounded once, to 8 bits, when the SH-4 fills the table. The adds are exact until they saturate, which the bias prevents. Then RGB565 keeps 5, 6 and 5 bits. With the bias, an output from −1 to +1 uses the range from 0 to 1, so the error is about ±1/16 in red and blue and ±1/32 in green, in the units of the point's coordinates. In plain words: a 2-D rotate of points in a box 64 pixels across lands within about 1 pixel (green) to 2 pixels (red), plus the rounding of each term (DERIVED). To keep all 8 bits, read the screen (RGB888) instead of a render target, or run one render per output with that output in green.

**Cost (reported):** three passes over N pixels; the SH-4 writes 768 palette words a frame. For N = 4,096 (64 × 64 pixels, four tiles), the fill is about 12,000 pixels, well under a millisecond (PVR-006 gives 3,034 µs for a whole 640 × 480 paletted layer, so about 10 µs per thousand pixels; DERIVED). The SH-4's own cost for the same job is FTRV at 16.6 cycles a point (SH4-017): about 340 µs for 4,096 points at 200 MHz (DERIVED).

## Route 3: a morph between two shapes

**What it computes:** `p = A·(1 − t) + B·t` for every vertex, where A and B are two stored shapes (two poses of a face, a flag at rest and in the wind) and t is one number a frame.

**How it works:** store each shape's x, y and z in the red, green and blue of a texture, one texel a vertex. Draw A with a plain write, then draw B over it with blend SRC_ALPHA / INV_SRC_ALPHA and the quad's alpha set to t. Read back. That is all: one ordinary alpha blend does the morph. Several shapes with their own weights (A, B, C, ...) are more passes, each added with its weight (the weights must add up to at most 1, so the sum does not saturate).

**Precision (ESTIMATE):** the inputs are RGB565 (5 or 6 bits) unless stored as palette textures (8 bits); the blend is 8 bits; the read-back is RGB565 again. Expect 5 to 6 bits.

**Why it should run:** plain alpha blending, the most tested path on the chip.

## Route 4 (crude): points on a plane, moved by the texture mapper

The PVR's texture mapping already does a full projective transform: a texture drawn onto a quad lands where the quad's four corners say, with the perspective divide done for each pixel. So for points that all lie on one plane (a flat mesh, a decal, a sprite sheet of points), draw a small picture with one coloured dot per point, the colour being the point's number, onto a quad whose four corners the SH-4 has transformed. Each dot lands at its transformed place, done by the PVR's own rasteriser and divider.

The catch: to find where each dot went, the SH-4 must read and search the whole picture, and dots can merge or vanish when the picture is shrunk. Precision is one pixel. It does the transform "literally", but it is the crudest route here.

## Route 5 (crude): is each vertex inside a volume?

A modifier volume decides, for each pixel and exactly, whether the surface drawn there is inside a closed shape (PVR-044: 11,008 pixels in shadow, 0 wrong). Draw each vertex as a one-pixel quad at its own place on the screen and its own depth, then a volume (a shadow volume, a torch cone). Read back the pixels: darkened means inside. That is a per-vertex visibility test done by the PVR. Two vertices on the same pixel collide, so this suits sparse sets. A project decision excluded modifier volumes as the shadow method; this would be a different use of them, and needs that decision checked before any work.

## What the PVR cannot do, and which stage stops it

| Job | Blocked by | Source |
|---|---|---|
| Transforming vertices before they are drawn | The TA only takes vertices already on the screen (x, y, 1/w). There is no vertex stage to borrow | FACT (pp.178-186, the vertex formats) |
| The projection divide of a point the PVR transformed | The divide needs a lookup on a value the PVR computed. Palette lookups only read textures the SH-4 wrote, because a render target cannot be a palette texture (palette textures are twiddled, render targets are not) | FACT (p.140); PVR-072 |
| A lookup table on any rendered value | A rendered colour cannot be used as a texture coordinate. The bump unit is the only table that reads a rendered texture (PVR-070), and its curve is fixed (a sine) | post-PVR tricks, "What the PVR cannot do" |
| Sending results back into vertex colours with no read-back | Nothing in the chip writes a vertex; the next draw can only read the result as a texture | FACT (no such path in Fig. 3-14) |
| More than 6 bits a channel from a render target | Render targets are 16-bit only | FACT (p.127); PVR-027 |

The perspective divide inside texture mapping cannot be used as a divider for vertex data either: it only divides values that come from a polygon's own corners, not from a texture.

**These blocks hold only while the PVR works alone.** Once the SH-4 copies results from one render into the next render's vertices, the second and third rows stop being blocks: see the next section. The first row stays true, but a result that arrives one frame late gets round it.

## Closing the loop through the SH-4

**What changes:** the SH-4 is allowed in the loop, but only as a courier. It copies words and does no arithmetic on vertex data. One frame of delay is accepted. The loop is:

1. A PVR render computes results into a small render target.
2. PVR DMA copies the target to main RAM (MEASURED: BUS-020, 0 bytes wrong in 512 KB; BUS-021, about 37.6 MB/s).
3. The SH-4 copies words from that RAM into the next draw's vertices, its sprite depths, or its texture.
4. The next render uses them.

### How data can travel, and what cannot carry it

| Path | Possible? | Source |
|---|---|---|
| Video memory to main RAM by PVR DMA | Yes | FACT (p.329: PVR DMA reaches texture memory through either area); MEASURED (BUS-020) |
| Main RAM to the palette or the fog table by PVR DMA | Yes: both sit in the PVR's register space, which PVR DMA can write | FACT (p.80: PVR DMA "overwrites palette RAM"; p.329: register area 0x005F8000 to 0x005F9FE0, which holds the fog table and the palette) |
| Video memory straight to the TA | **No** | FACT: PVR DMA reaches only registers and texture memory (p.329); channel 2 DMA, the path into the TA, takes its source from main RAM only (p.52) |
| Main RAM to the TA by channel 2 DMA | Yes, in 32-byte units from a 32-byte boundary | FACT (p.52; p.49: it cannot run the other way) |

So a result needs two DMA hops to reach the TA, video memory to RAM and RAM to the TA, and the two must not overlap on the same buffer. Before the SH-4 reads a buffer that PVR DMA has just filled, its cache lines for that buffer must be invalidated. Before channel 2 DMA reads a buffer the SH-4 wrote, those lines must be written back (ESTIMATE; the usual rule for DMA on the SH-4).

### The reciprocal 1/w, through the fog table

With the loop, the fog table becomes a lookup on a value the PVR computed:

1. Pass 1 computes w for each vertex (Route 2, its fourth output) into a render target.
2. The SH-4 copies each result into the depth field (1/w) of a one-pixel sprite at a fixed place in a second target. This is a copy, not arithmetic.
3. Pass 2 draws those sprites with fog mode 2. Each sprite's alpha becomes the table's value at its own depth (FACT, p.123; OBSERVED, probe screen 4). Fill the table with 1/w.
4. Pass 3 multiplies: draw the x result as a texture first, then each sprite with blend "zero, source alpha", which leaves x × alpha = x/w (FACT, p.207).

**How fine the table is.** The fog unit takes the depth field times FOG_DENSITY, clamps it to 1 to 255.99, and reads it like a small float: 3 bits of exponent (8 doublings) and the top 4 bits of mantissa (16 entries for each doubling). Between two entries it interpolates in a straight line (FACT, p.122). For a smooth curve like 1/x, the interpolation error is about 0.1 %, which is far below the table's 8-bit output (DERIVED: on a step of 1/16 of a doubling, the error of a straight line on 1/x is about (1/16)²/4).

**Two limits:**
- **The output is 8 bits, so the depth range must be small.** Over 8 doublings, 1/x falls from 1 to 1/256, and everything past a few doublings rounds to 0 or 1. Over a depth range of about 4 to 1, the answer keeps about 6 to 7 bits.
- **The input is what the copy delivers.** A plain halfword copy puts the 16-bit pixel in the top half of the 32-bit float, with the bottom half 0 (the "bfloat" idea, below). The fog unit then reads bits 9 to 3 of the pixel as its index once FOG_DENSITY has moved the right 8 doublings into place. In RGB565, those bits are the low 5 bits of green and the top 2 of blue. With w written into green alone, that gives 32 usable inputs. A copy through a small table (pixel in, float out: a lookup, still no arithmetic) gives all 64 levels of green and any spacing.

Status: ESTIMATE; the fog mode and the blend are FACT, fog mode 2 is OBSERVED.

**A simpler route for small flat-shaded craft seen at a distance:** a whole object shares one depth. Small, faraway objects barely change depth from one vertex to the next, so take one 1/w for each object (one sprite, one table lookup) and fold it into that object's matrix as a scale. Then there is no divide for each vertex at all, and the TA gets the same 1/w for every vertex of the object (objects then sort as wholes, and two that cross may fight). This weak perspective wobbles at close range, which suits the look.

### Rendered rows as TA vertex records (the bfloat idea)

The idea: lay the render target out so each row of 16 pixels (32 bytes) is one TA vertex record. A 32-bit float whose low 16 bits are 0 is fully described by its top 16 bits, the format machine-learning chips call bfloat16. The TA itself already accepts this form for texture coordinates: in its "16-bit UV" vertex formats, U and V are the top 16 bits of their floats, packed into one word (FACT, p.178).

**The record.** An untextured vertex with a packed colour is 8 words: the command word, X, Y, Z, two ignored words, the colour, one ignored word (FACT, p.186). The SH-4 is little-endian, so a 32-bit word at byte 4k holds pixel 2k in its low half and pixel 2k + 1 in its high half. So, along one row:

| Pixels | Word | What the PVR must write |
|---|---|---|
| 0, 1 | Command word | 0x0000, then 0xE000 (a vertex) or 0xF000 (the last vertex of a strip): flat colours, exact with dither off (PVR-023) |
| 2, 3 | X | 0x0000, then the top half of X |
| 4, 5 | Y | 0x0000, then the top half of Y |
| 6, 7 | Z (1/w) | 0x0000, then the top half of 1/w |
| 8 to 11 | Ignored | anything |
| 12, 13 | Colour | the colour word as two pixels |
| 14, 15 | Ignored | anything |

The polygon header (also 32 bytes) and the list's end can be fixed records the SH-4 keeps in RAM next to the copied rows.

**Why it is crude (ESTIMATE).** Within one doubling, a float is a straight line in its top bits, so a pixel can stand for a coordinate. But the varying part must sit in one colour channel, because the PVR's arithmetic never carries from one channel to the next. In RGB565, the only channel that lies wholly inside the mantissa is blue (5 bits). So X can take 32 values in steps of 2 pixels, a window 64 pixels wide (between 256 and 512 on the screen; 128 pixels wide in steps of 4 between 512 and 640). Every other bit of the pixel must be held fixed by the drawing. That proves the path, but it is a toy. With a table copy in the SH-4 instead (pixel in, float out), the full screen is reachable with 6 bits of green: steps of 10 pixels across 640.

**A finer table copy (ESTIMATE).** Have the PVR write the same value into red, green and blue, each with a different small offset. The three cuts to 5, 6 and 5 bits then each round at different places, and one 64K-entry table (256 KB of RAM) indexed by the whole 16-bit pixel gives the value to about 7 bits. The SH-4 still only looks up.

**Hazards:**
- **A command word of 0 ends the list.** Sega's command word type 0 is the end of the list, so a stray black pixel pair at the start of a row drops everything after it. Draw the command pixels last, with depth test "always", so nothing can overwrite them. Then have the SH-4 compare each row's command word against the two allowed values before the DMA starts, and refuse to send a row that fails. A compare is a check, not vertex maths.
- **Odd floats.** A coordinate with an all-ones exponent is infinity, and huge values saturate (REPORTED, skmp's far-edge and NaN tests). Hold the exponent bits fixed by the drawing, so they cannot appear.
- **The TA's list must be open,** with its polygon header sent first, as for any send. KallistiOS's vertex DMA mode is the channel 2 path; the library's store-queue senders are for direct lists only (`Call order: sqsend` in `AGENTS.md`), so the two must not be mixed in one list.

Status: the record layout is FACT, the DMA path's parts are FACT and MEASURED, and the whole route is ESTIMATE. Nothing here has sent a record to the TA.

### What it costs with 10 to 20 objects

Reported, not a reason to drop it:

| Form | Renders a frame | Floor | 20 objects |
|---|---|---|---|
| Palette matrix (Route 2): one matrix per render, because a palette holds one value for each render (PVR-043) | one per object, 2 or 3 passes each | about 3.2 ms for each render through the whole tile list (PVR-004), about 0.4 ms cut to a few tiles (PVR-092) | about 8 ms with the cut, about 64 ms without (DERIVED: 20 × 0.4 and 20 × 3.2) |
| Modulate matrix (Route 2, second form): each object is a block of the picture with its own vertex colours | one for all objects, 3 passes | one floor | about 0.4 to 3.2 ms, plus a little fill (DERIVED) |

So with many objects, the modulate form wins: its cost follows the vertices (a pixel each, a few microseconds a thousand) and adds only quads for each object, while the palette form pays a whole render for each object. Each render also needs a wait for its end before its read-back; with the woken wait that is the render time itself. The read-back of a few thousand vertices is a few kilobytes: under 0.3 ms at 37 MB/s (BUS-021).

**What is still SH-4 work in this design:** the matrix entries of each object (about 12 numbers from its angles and position). That is work for each object, not for each vertex. If even that must go, the sines and cosines can come from a palette of the angle (an 8-bit angle as the index, a sine table in the palette), and the SH-4 only copies the angle byte.

### The record spike: the loop with a fixed triangle

This spike tests the record route (rendered rows sent as TA records). It comes after the baked-answer spike below, which needs no record path. Build the path first, with no arithmetic in it, so that every later failure is the arithmetic's:

| Stage | What runs | What it proves |
|---|---|---|
| 1 Record in a picture | The PVR draws one 16-pixel row holding a fixed vertex record (command word, X, Y, Z, colour) with flat colours; PVR DMA copies it to RAM; the SH-4 compares the 32 bytes with the record it expects | The bfloat layout and the exact colours, byte for byte |
| 2 Record to the TA | Three such rows (one triangle) and a fixed header in RAM, sent to the TA by channel 2 DMA in KallistiOS's vertex DMA mode | The two-hop path: count the triangle's pixels in a frame read and compare with the triangle drawn in plain code on the SH-4 |
| 3 Moving triangle | The three X values come from Route 2's palette rotate (blue channel window), one frame late | The loop with real arithmetic: the largest position error in pixels |
| 4 Table copy | Stage 3 again, the SH-4 copying through a pixel-to-float table instead of a plain copy | Full-screen reach and its error |

On screen (see "What every spike disc shows on screen"): stage 1 shows a row of squares, one for each byte compare, green for a match and red for a miss, next to a thumbnail of the render target; stages 2 to 4 show the expected triangle as thin lines and the triangle the TA drew over it. It ends on one result page (byte compare, pixel counts, largest error, the TA's error and overflow counts from `sh4der_pvrx_ta_errors`) and a second with the five worst vertices; Start on the last page runs it again. Every row's command word is checked before any DMA to the TA, so a wrong picture can never send the TA a stray command. It uses the same safety list as the test disc below.

## Baked views: the PVR blends stored answers instead of transforming (the first spike)

**The idea:** nothing computes a transform. At build time, the host works out where every vertex of a rigid model lands on the screen for a grid of orientations (the keys). Each frame the PVR blends, for every vertex at once, the stored answers of the keys nearest to the object's real orientation. The SH-4 only chooses, once for each object, which keys and how far between them.

**How it works:**

1. **At build time,** for each vertex and each key, rotate the vertex by the key's orientation and keep its x and y as seen by a camera looking along z (no perspective yet). Divide both by the model's radius so they lie in −1 to +1, and store them biased into 0 to 1. A key is a yaw (the turn about the vertical axis), in 16 steps of 22.5 degrees, and a pitch (nose up or down), in 9 steps from −90 to +90 degrees.
2. **Store the keys as two textures,** one for x and one for y. Each vertex owns a block 17 texels wide and 9 tall: the 16 yaws plus a copy of the first, so the blend wraps round from 337.5 to 360 degrees. Use an 8-bit palette texture whose palette is a plain ramp in ARGB8888 (entry k holds k in every channel), so each stored value keeps 8 bits (FACT, p.140; a palette with 8-bit entries filters at one clock more a pixel, REPORTED). A 40-vertex craft fits in a 1024 × 16 texture, 16 KB a coordinate; 200 vertices fit in 1024 × 64, 64 KB a coordinate.
3. **Each frame, for each object,** the SH-4 splits its rotation relative to the camera into yaw, pitch and a roll about the view axis, and finds the key cell (i, j) and the fractions across it. It also takes the object's screen centre and a scale (the focal length over the object's depth). This is work for each object, not for each vertex.
4. **The PVR blends.** For each object, one quad covers a row of pixels in a small render target, one pixel for each vertex. The quad's texture coordinates step 17 texels for each pixel and start at the point (i + fraction, j + fraction) inside the first vertex's block. With bilinear filtering on and mipmaps off, every pixel gets its own vertex's four keys round that point, blended. One row for x, one for y. Every object goes in the same render, because what differs between objects is only its quads' texture coordinates.
5. **Roll** about the view axis is exactly a turn of the finished x and y on the screen, so it is not a key. Turn them with Route 2's modulate form, one more pass that reads the render target as a texture (one more cut to 6 bits). A craft that banks a lot can have roll keys of its own instead (for example 9 steps over ±60 degrees, nine times the table).
6. **Read back** the render target by PVR DMA. For each vertex, the SH-4 reads a small table for its object: 64 floats, indexed by the 6-bit green value, holding `centre + scale × value`. The table is filled once for each object each frame. The float goes into the vertex the TA draws. The SH-4 does no multiply for any vertex: it looks up and copies.
7. **Depth** is the same 1/w for every vertex of an object (weak perspective, from the object's distance). If the depth test is needed inside one object, bake its z as a third texture and map it through another table of the object's to a 1/w for each vertex. Large objects close to the camera (the ground, a big ship passing near) need true perspective: Route 2 and the divide described under "Stranger routes", or the SH-4.

The answers are tied to the orientation, so a still object stands still and a turning one moves by small, smooth steps. Lighting can be baked into the same keys when the light keeps its direction relative to the camera; otherwise use Route 1.

**The shrink between keys.** A straight-line blend between two directions a step apart is shorter than either, by a factor of cos(half the step) at the middle. For a point at the model's radius r, the largest error of one coordinate is `r × (1 − cos(step / 2))`. Where yaw and pitch are both half-way, the two errors add, though not fully (DERIVED, worked out on the host over 400 points on a sphere):

| Keys in a full turn | Step | Error, one axis | Error, middle of a cell | At r = 64 pixels, middle of a cell |
|---|---|---|---|---|
| 8 | 45° | 7.6 % of r | 14.6 % of r | 9.3 px |
| 16 | 22.5° | 1.9 % of r | 3.0 % of r | 1.9 px |
| 24 | 15° | 0.85 % of r | 1.1 % of r | 0.7 px |
| 32 | 11.25° | 0.48 % of r | 0.58 % of r | 0.4 px |

**Precision of the whole route (ESTIMATE),** for a craft of radius r on screen:

| Source | Error | At r = 64 px |
|---|---|---|
| Blend between keys 22.5° apart | up to 3.0 % of r | 1.9 px |
| Filter weights: the 1/256-texel fraction cut to a 5-bit weight (REPORTED) | the fraction cut down by up to 1/32 of a key step, always toward the lower key. Aiming every coordinate 4/256 texel past the point you want centres it: ±1/64 | up to 0.8 px; ±0.4 px centred |
| The filter's two blend steps, each cut down (`>> 5`, REPORTED) | up to 2 codes of 8 bits low, about 1 on average | up to 1 px low, about 0.5 px on average |
| Stored keys at 8 bits | ±r/256 | ±0.25 px |
| Read-back in the 6 bits of green | a step of r/32; ±r/64 only if the SH-4's table maps each code to the middle of its step (dither off cuts down) | ±1 px |

So expect 1 to 2 pixels for a craft 128 pixels across, and up to 4 or 5 pixels in the worst corner. **16 yaw and 9 pitch keys is the right size** while the read-back keeps 6 bits: finer keys cost table space and gain less than the read-back loses. With about 7 bits (the three-channel table copy in the record route) or 8 bits (a read of a 32-bit screen), 24 yaw keys would match.

**Why it should run:** every piece is ordinary. Bilinear filtering is the chip's everyday path, palette textures draw (PVR-006), a render target reaches RAM exactly with dither off (PVR-023, BUS-020), and nothing here uses a mode on the hang list: the key textures are twiddled palette textures, not bump maps (CORE 26), and nothing selects the secondary buffer. Three things to watch, none a hang. A quad one pixel tall draws only the pixels whose sample point lies inside it, and a thinner one can draw nothing (PVR-082), so make each row quad cover its pixel row whole and send it through `sh4der_tri_area_ok`. The roll pass reads the non-twiddled render target in the same render as the palette textures, which gives two wrong pixels at the edges where they meet on Holly 2.2 and 2.3 only (CORE 23, p.407; fixed on our 2.42). The ramp palette is written once and never changed, so one palette value a render (PVR-043) costs nothing here. The palette's ARGB8888 entries are the one piece not yet drawn in our programs (FACT, p.140).

**Off-centre objects.** The keys are views along one axis. A craft away from the middle of the screen is seen along the line from the eye to it, not along the camera's axis, so take its yaw and pitch relative to that line. Otherwise a craft that slides sideways without turning would seem to turn (ESTIMATE).

**What the host model must copy to match the console byte for byte** (all REPORTED, skmp's `polly2-rtl/docs/spec/tsp.md`, sections 6, 9.1 and 11.2, and `dreamcast-tests/pvr-tests/PIPELINE_SHAPE.md`):
- **The filter.** The weights are the fraction's top 5 bits (0 to 31, never 32), and each of the three blends is cut down: `row = (a·(32 − w) + b·w) >> 5` across, then the same down. A fraction 0 gives the texel exactly.
- **The half texel.** With bilinear filtering it is taken off at the full size, before the coordinate is split into texel and weight, but only when bit 2 of HALF_OFFSET is set. Bits 0 and 1 of the same register move where inside a pixel coverage and the colour and UV are sampled (1,080 of 1,080 cases matching). Read the register at start and use all three bits in the model.
- **How U reaches the filter.** U is not the float the SH-4 sent. The chip carries U/w and 1/w as planes whose coefficients are cut to 16-bit floats toward zero. Each pixel's value is built from the plane's constant and its slopes times the screen x and y, each product cut on its own grid. It is then divided by 1/w through a 512-entry reciprocal table, and floored to 1/256 texel. At the far end of a 1,024-texel row, U keeps about 1/64 texel, half a weight step, so a model that copies only the filter will disagree by one weight step on some pixels.
- **How to keep that part simple:** give every corner of every quad 1/w = 1.0. The 1/w plane is then flat, and the divide is the one known factor 65,535/65,536 (REPORTED). Keep the step across a quad an exact short binary fraction (17/1,024 is). Aim each coordinate 4/256 texel past the key point, the middle of the weight-0 step, so that a value cut a little low still reads the right key. Stage 1 then checks the model of U as well as the filter.

**Cost (reported):** one render for all objects. A pixel for each vertex and coordinate, so a few thousand pixels, a few microseconds of fill. The render's floor is about 0.4 ms with the tile list cut to the target and about 3.2 ms without (PVR-092, PVR-004). Read-back is 4 bytes a vertex: 16 KB for 4,000 vertices, about 0.4 ms at 37 MB/s (BUS-021). The SH-4 does two table reads and a record write for each vertex.

### The spike: one craft turning

A disc that runs by itself. The model is a small craft of 30 to 40 vertices, built in code (no outside art). The host bakes its keys. The expected result is the true projection (the rotation and the full perspective divide), worked out in plain code, and a second host model does the same blend the PVR does (the filter rule, the palette ramp, the 6-bit cut), so the console must match that model to the byte.

| Stage | What runs | What it proves | On screen |
|---|---|---|---|
| 1 Filter check | One quad over a test texture of known ramps, sampled at 33 fractions, read back | The filter's weights and the half texel: every byte against the host model | A row of 33 squares, green for a match and red for a miss, and the render target as a thumbnail |
| 2 Keys at rest | The craft at exact key angles (fraction 0) | The read-back equals the stored keys after the cut; the only error is the 6-bit step | The expected result's wireframe and the PVR route's craft, in two colours |
| 3 Turning | Yaw and pitch sweep steadily, the result used one frame late | 0 bytes differ from the host model; the error against the true projection in pixels | The same two layers; the gap shows as a small wobble |
| 4 Flight | Eight craft at different distances, with roll (the extra pass), all in one render, sent to the TA | The whole loop at once | The craft flying, both layers, the target's thumbnail in a corner |

It ends on two result pages: for each stage, the worst and mean error in pixels against the true projection, how many bytes differ from the host model, and the worst five vertices with their angles. Start on the last page runs it again. Waits, scene ends and the read-back follow the library's call order, as in "The test disc that would prove it" below, and the same safety list applies. Where the key baker and the blend model live (a tool, the test's own folder, or the library) is to be agreed before writing them.

### Showcase scene 2: the baked-view craft

The showcase disc's version of the spike above (the disc's other scenes are on [PVR fixed-function hacks](pvr-fixed-function-hacks.md), "Showcase disc: scene recipes"). The recipe is the spike's, with these exact sizes:

| Part | Setting |
|---|---|
| Craft | A dart built in code: 32 vertices that are not repeated, 48 triangles, flat shading (each triangle takes its third vertex's colour, p.204), so a vertex shared by several faces is stored once |
| Key textures | Square 256 × 256, 8-bit palette indices, twiddled (`PVR_TXRFMT_PAL8BPP \| PVR_TXRFMT_8BPP_PAL(0) \| PVR_TXRFMT_TWIDDLED`), bilinear filter, 64 KB each. Each vertex owns a block 17 × 9; 15 blocks fit across, so a 32-vertex craft uses 3 rows of blocks. A square texture keeps the twiddle simple: `sh4der_normalmap_twiddle(x, y)` gives each texel's place |
| Which key textures | x and y. With the roll pass, also 1 − x and 1 − y, baked the same way, because the PVR cannot subtract: four textures, 256 KB |
| Palette | Bank 0, `pvr_set_pal_format(PVR_PAL_ARGB8888)`, entry k = `0xFF000000 \| k × 0x010101`, written once after `pvr_init` |
| Render target | 64 × 64 RGB565, not twiddled (`pvr_scene_begin_rtt(target, 64, 64, 64)`), 8 KB. Each craft takes one pixel row for each coordinate and row of blocks (6 rows); 8 craft fill 48 rows |
| Quads | One for each craft, coordinate and row of blocks: one pixel tall, from x = 0 to x = 15 and from y = r to y = r + 1 exactly, so it covers its pixel row whole (PVR-082) |
| Texture coordinates | Along the quad u steps 17 texels for each pixel: 17/256, an exact binary fraction. At pixel p's sample point u must be `17p + i + 0.5 + f + 4/256` texels (i the key, f the fraction, 0.5 the half texel the filter takes off when HALF_OFFSET bit 2 is set, 4/256 the aim from the precision section). Set the corner values so the plane gives that; a corner may hold a negative u, only the sample points matter. 1/w = 1.0 on every corner |
| Read-back | `sh4der_pvrx_wait_idle`, then `sh4der_pvrx_vram_download(dst, target, 8192, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US)` into a 32-byte aligned buffer, used next frame |
| Each craft's table | 64 floats: code c gives `cx + s × (2 (c + 0.5) / 64 − 1)` for x (y the same with its own sign and centre), where s is the craft's radius × focal length / depth. The 0.5 puts each code at the middle of its step |
| Angles | Yaw and pitch of the craft against the line from the eye to the craft, roll about that line; `shz_atan2f` and `shz_asinf`, once for each craft |
| HALF_OFFSET | Read the register at 0x005F8080 at start and use its three bits in the host model |

**Light.** For a flat-shaded look, bake each face's brightness into the keys as well: one more 256 × 256 texture, one texel for each face and key, filtered with the same fractions, read back and copied through a small table into the face's third vertex colour. That holds while the light keeps its direction relative to the camera, which a camera on rails flying forward allows. Roll is left out, so the light banks with the craft. Or light the craft with scene 3's bump unit.

**Looks to choose from:**

1. **A paper squadron at golden hour (pick this one).** Eight darts in a weaving formation over the scrolling floor, ivory on top and terracotta underneath, lit by the baked light from low on the left. With the expected-result layer on, the true shape is a thin yellow wireframe. The corner thumbnail is the render target drawn four times larger, point sampled: a striped strip of colour, one pixel for each vertex, which reads as a strange barcode of the flight.
2. **Stop-motion.** Set every fraction to 0, so each craft snaps to the nearest key and turns in clicks of 22.5 degrees, like a puppet animated a frame at a time. Add two frames of lag for a heavier feel.
3. **Wild: the murmuration crumple.** 64 craft in one render, the read-back cut to 3 bits so every vertex snaps to an 8 × 8 lattice and the craft fold like crushed paper. On a beat, the vertex-shift dial sends each craft's vertices to their neighbours' places, so the flock bursts into spikes and folds back. Older read-backs drawn as faint copies behind make echo trails.

**Floor variant: none.** Baked views cannot be a floor. The keys hold turns of a small rigid object about its own centre under one depth for the whole object, and a floor runs from the camera's feet to the horizon, so it needs a real perspective divide at every vertex. Draw the floor with the SH-4 as usual, or with the divide across a quad ("Stranger routes"). The craft can still cast a blob shadow each on the floor: a disc placed by the SH-4 under each craft's centre.

**Error sources and dials** (all safe):

| Dial | How to expose it | What it looks like |
|---|---|---|
| Key step | Bake a second table with 8 yaw keys (one more 64 KB texture a coordinate) and switch between them | At 8 keys the craft shrink by up to 15 % between keys: they breathe as they turn |
| Fraction steps | Round each craft's fractions to 1/2ⁿ on the SH-4, n from 0 to 5 | n = 0 is the stop-motion look; n = 2 or 3 is a jerky, hand-cranked turn |
| Fraction jitter | Add a random ± j/32 to each craft's fractions every frame | A shimmer, as if seen through heat |
| Read-back bits | Make each craft's table map code c to the middle of the bucket c >> m | Vertices snap to a coarser grid: 3 bits is the crumple; 4 to 5 bits is the wobble of early 3-D hardware |
| Stored bits | Rewrite the ramp palette as entry k = (k >> m) << m, after the render is done | The keys themselves go coarse: the shape steps between a few fixed outlines |
| Lag | Keep a ring of up to 8 read-back buffers and draw from an older one | The craft trail their true place; with the expected-result layer on, the gap is plain |
| Vertex shift | Start each craft's quads k blocks later (texture wrap on) | Every vertex takes another's place: a burst of spikes. k = 0 puts it back |
| Axis swap | Read the y row as x and the x row as y | The craft lie on their sides and fly true |

Snapping and vertex shift make triangles with no area. Send every triangle through `sh4der_tri_area_ok`: with culling off, a triangle with no area fills whole 32-pixel tile rows (PVR-082). That is a smear across the screen, not a hang, and it is not offered as a dial.

Error sources that are not dials: the filter's rounding down (up to 1 px, always toward the lower key), and the roll pass's two wrong edge pixels on Holly 2.2 and 2.3 (CORE 23, p.407). On those consoles two vertices fly off; our 2.42 does not do it, so it cannot be shown.

**When tricks meet:** craft over scene 5's metaball lava, under scene 8's fog-mode-2 haze. The far craft fade into the haze by the fog table, because their one depth each is a real 1/w, and the lava's glow is a colour the craft's baked light ignores. For a surprise, use the vertex thumbnail as the floor's texture: the floor then shows the squadron's own vertex pattern scrolling past.

## Stranger routes, checked

Each of these was checked against Sega's manual and skmp's console tests. None has run.

### A divide, by interpolating across a quad

**Status: ESTIMATE, likely.** Its parts are FACT and REPORTED.

The PVR corrects every interpolated value for perspective: U, V, alpha, R, G, B and fog (FACT, p.96; for Gouraud colours, p.204). Inside, it carries U/w and 1/w as planes and divides one by the other at every pixel (REPORTED: the planes are 16-bit floats, cut toward zero, and the divide uses a 512-entry reciprocal table with the product kept to 17 fraction bits).

Draw a quad whose left edge has 1/w = p and U = 0, and whose right edge has 1/w = q and U = 1. At a fraction s of the way across, the PVR gives `U = s·q / ((1 − s)·p + s·q)`, and at the middle `U = q / (p + q)`. With `q = w + x` and `p = w − x`, that is `U = (1 + x/w) / 2`: the projected x, mapped to 0 to 1, so the screen x is 640·U. That is a true divide for each vertex, done by the texture unit.

- **Is it perspective-correct in this form?** Yes: the manual's own statement above.
- **The range of 1/w.** p and q must be positive. Inside the view |x| < w, so both are. A negative 1/w is negated wrongly by the divider (REPORTED), so a point outside the view gives a wrong answer, not a hang; such a point is culled anyway. Exponent 0 counts as zero and 255 as infinity, saturating, with no hang reported.
- **Is the middle pixel stable?** The quad's corners are fixed places on the screen, and the sample point inside a pixel is fixed by the HALF_OFFSET bit (REPORTED). If the sample is not exactly at the middle, its known fraction s is folded into p (p times s/(1 − s)) by the pass that makes p, so the exact middle is not needed.
- **Through a render target?** Yes. The texture unit does not know where its pixels go.

**The output.** As a colour the answer has 8 bits (REPORTED: rounded to nearest), and 6 after the RGB565 cut. As U it is much finer: draw the quad with a point-sampled "function texture" 1,024 texels wide whose texel k holds the 16-bit pattern of the answer for k (for example the top half of the float 640·k/1024). A texel reaches the target exactly (PVR-023), so a plain halfword copy puts it into a record. Two such textures, one for the top half and one for the bottom half of the float, give the whole float, in steps of 0.6 pixels.

**The inputs** p and q are rendered values (Route 2, 6 bits each) that reach the 1/w field through the SH-4's table copy. They limit the answer: x/w to about 5 to 6 bits (ESTIMATE). One quad, 4 TA vertices, for each divide.

### The PVR rendering straight into the TA's parameter area

**Status: OPEN. Not proposed as a test.**

What makes it possible on paper:
- The display list (the object lists and the polygon parameters the TA writes) lives in the 32-bit access area of video memory, and so does the frame buffer a render writes (FACT, p.153). Render targets read back as textures live in the 64-bit area, where the two banks are interleaved every 32 bits (FACT, p.127). So a render can address the parameter area.
- A polygon's parameters are three words (the ISP/TSP instruction word, the TSP instruction word and the texture control word), then for each vertex X, Y, Z, U, V, base colour and offset colour, with unused fields left out (FACT, Fig. 3-7, p.102). The background polygon's parameters are written into video memory without the TA (FACT, p.102), so parameters the TA did not make are a normal thing.
- If it worked, one render's output would be the next render's geometry, with no read-back, no copy and no TA.

What stops it:
- **The binning is done.** The TA has already listed each triangle in the tiles its vertices touched when it saw them. A triangle moved afterwards is drawn only in those tiles, so the placeholder vertices must cover every tile the real ones might reach (the whole screen, or the object's box from the last frame). That is slow, not a block.
- **A render writes whole rectangles.** Every word in the rectangle is written, including the instruction words and the texture control word between the vertices. They would have to be drawn as exact flat colours, like the command words in the record route. Nothing bounds what the core does with a wrong instruction word, and a target one row too tall writes over the next polygon's.
- **Order and ownership.** The TA must have finished list 2 before render 1 writes into it, and KallistiOS sets the frame buffer address itself, so the render would be pointed there behind KallistiOS's back.
- **Odd floats are not the danger.** The setup saturates exponent 255 to infinity without hanging (REPORTED for the TSP's setup, inferred for the ISP), and the drawing can hold exponent bits fixed. The danger is a malformed instruction word, and there is no known safe way to try one on a retail console.

### The SH-4 copying rendered values into texture coordinates

**Status: ESTIMATE, likely.** The format is FACT.

The TA's 16-bit UV formats take U and V as the top 16 bits of their floats, packed into one word (FACT, p.178). So two rendered pixels, one 32-bit word, copied into that word become a texture coordinate pair: the next render looks up a table at a place the last render computed. That removes the block "a rendered value cannot be a texture coordinate", with one copy and one frame of delay.

- **What the copied pixels can hold.** A pixel made by blending varies freely only in the channel that sits inside the float's mantissa (blue, 5 bits), as in the record route. A pixel made by a point-sampled function texture can hold any pattern. Or the SH-4 copies through a table.
- **Quarter squares are not needed.** `a·b = ((a + b)² − (a − b)²) / 4` takes a sum, a difference, two lookups and a biased add: two round trips. A 2-D table texture whose texel (i, j) holds i·j does it in one lookup: 128 × 128 texels (32 KB) for 7-bit inputs, up to 1,024 × 1,024. The same texture can hold any function of two inputs, a divide included.
- **Round trips for a matrix product:** none. Route 2's modulate form multiplies by vertex colours in one render. A lookup is needed only where a value the PVR computed must become a factor or an index. A transform and then a divide is two renders with one copy between them, plus the last copy into the records: two round trips, two frames late, or one frame with waits between the renders.

### Smaller leads

| Lead | Status | Why |
|---|---|---|
| The fourth vertex of a quad, worked out by the hardware and read back as A + C − B | **WRONG** | The fourth vertex's Z, U, V and colours are never stored: the hardware takes them from the polygon's planes (FACT, p.91), and its parameters are not kept (FACT, Fig. 3-7, p.102). The plane's value at that corner can be drawn as a pixel, which is the interpolation above |
| The largest of many values, with a payload, by the depth test | ESTIMATE, likely | Draw each candidate as a quad over the same pixels, its value as 1/w and its payload (an index, a colour) as its colour, with depth compare "greater" in the opaque list (FACT, p.203). The pixel keeps the winner's payload. Depth is a float with a 24-bit mantissa in the setup, but the tile's depth buffer keeps 19 bits of mantissa, so values closer than that compare as equal (REPORTED). With "greater", a tie keeps the first drawn. Uses: the nearest key, the brightest light, a winner for each vertex |
| Vertex-colour interpolation as a weighted sum | ESTIMATE, very likely | A pixel at a fixed place inside a triangle gets `Σ λᵢ·cᵢ`, where λ comes from where it sits and, because colours are corrected for perspective (FACT, p.204), from the corners' 1/w: weights `λᵢ·(1/wᵢ) / Σ λⱼ·(1/wⱼ)`. That is a weighted average of three inputs, never a general matrix: no negative weights, and they add to 1. Carried in U with a function texture instead of in colour, it keeps the 16-bit planes' precision |

## What every spike disc shows on screen

The numbers alone do not show what goes wrong, so every spike disc on this page starts with a live picture and ends with its result pages.

- **Two layers.** The true answer, worked out on the SH-4 in plain code, as thin lines or dots in one colour. The PVR route's answer over it in another colour. The error is then the visible gap, wobble or shrink.
- **Something recognisable,** a cube, a craft or a ring of points, turning or moving, not loose dots.
- **The middle stage** where it helps: the render target drawn as a small thumbnail in a corner, so the viewer sees what the PVR draws into its own vertex data. A stage that only compares bytes shows a row of squares, green for a match and red for a miss.
- **Buttons.** One button cycles the layers: reference, PVR route, both. A one-line label names the route that is running.
- **A line of three times,** in milliseconds, in small text (the page kit's minifont) in a corner, refreshed every frame or every few frames. On by default; a button turns it off for a clean screenshot.

| Time | How it is read |
|---|---|
| SH-4 | The frame's time on the SH-4's clock, less the time spent inside waits (the render-done wait, the DMA waits) |
| PVR | The render time of the passes, as the PVR reports it through KallistiOS's `pvr_get_stats`. Never a timer round a pass: that reads the PVR's queue, not its work |
| DMA | Each hop on its own, from its start to the moment it reports done: PVR DMA from video memory to RAM, then channel 2 DMA from RAM to the TA. Two clock reads a hop |

The live line is a view, not a record. The result pages and the ledger rows are the record, and spike results stay on the machine that ran them: none of it goes into the repository.

## Which route to build first

Ranked by how likely each is to run, then by how much of a scene of small flat-shaded craft it carries:

| Order | Route | Likely to run | What it gives |
|---|---|---|---|
| 1 | Baked views | Very likely: filtering, palette textures, a render target and a read-back, all ordinary | The whole placing of rigid craft, 1 to 2 pixels, weak perspective |
| 2 | Route 1, bump lighting | Very likely: every piece MEASURED | The light on every vertex or face |
| 3 | Route 2, matrix by palettes or modulate | Likely | Any rotation (and the roll pass of the baked views), 6 bits |
| 4 | A divide across a quad | Likely | True perspective for objects close to the camera |
| 5 | Rows as TA records | Possible, crude | Takes out the table copy |
| — | Rendering into the parameter area | Not proposed | Would take out the SH-4 entirely |

## The test disc that would prove it

The smallest test that settles the question: **a one-off disc that runs by itself, pushes a few thousand vertices through Routes 1, 2 and 3, compares every answer with the expected result worked out on the SH-4 in plain code, and ends on two result pages.** Start on the last page runs it again. Real console only; an emulator result is not evidence. Before the result pages it shows each stage live, as "What every spike disc shows on screen" says: the reference and the PVR route's answer as two layers (for the light, a lit sphere drawn both ways side by side).

**What it does, in order (about 10 seconds):**

| Stage | What runs | N | Passes | Compared with |
|---|---|---|---|---|
| 0 Read check | A known RGB565 pattern copied through a render target and back | 4,096 | 1 | The pattern. If this fails, every later stage reads "N/A" |
| 1 Rotate | 2-D rotate and scale of points, palette route, 8 angles | 4,096 | 2 a render | Float rotate on the SH-4 |
| 2 Matrix | 3 × 3 matrix plus translation, palette route, one random rotation and scale | 4,096 | 3 | `shz_xmtrx` transform |
| 3 Light | N·L by the bump unit, normals spread over the whole sphere (two groups), 8 light directions | 4,096 | 2 a render | Float dot product |
| 4 Morph | Two shapes, t from 0 to 1 in 8 steps | 4,096 | 2 | Float lerp |

**Result page 1:** for each stage, the largest error and the mean error (in the units of the job: pixels for the rotate, a fraction of 1 for N·L), how many vertices are off by more than 2 codes, the PVR's render time from `pvr_get_stats`, the read-back time, and the SH-4's own time for the same N vertices. The times are reported only; the page's job is to show that the answers are right.
**Result page 2:** for each stage, a bar graph of the error spread, and the five worst vertices with their inputs.

**How it is built:**

- The arithmetic of every route is modelled in plain code on the host: the palette tables, the saturating add with the rounding skmp reports, the 565 cut, and the bump formula with a cosine. A host test checks the model against the float reference and fixes the error each route is allowed. The console's bump curve is not a cosine (PVR-096), so the bump stage's allowance comes from the measured edges, not from the model alone.
- The encoders (normal to bump texel, matrix to palette banks, value to index) are routines a second program could call. Before writing them, agree where they live: the library is for visual effects and their core, so this may belong in the test's own folder unless it becomes an effect.
- The PVR waits use the library's call order: `sh4der_pvrx_wait_hook(1)` after `pvr_init`, every scene ended through `sh4der_pvrx_scene_finish`, `sh4der_pvrx_wait_idle` before each read-back, the hook off before `pvr_shutdown`. The read-back uses `sh4der_pvrx_vram_download`.
- Each render target is 2 rows taller than its picture (PVR-021), with dither off for the pass (PVR-022). The tile-list cut (`sh4der_tilecut.h`) is optional.

**Safety (none of these is used):**

- No bilinear filtering on a bump texture that is not twiddled: that hangs the render (CORE 26; PVR-071). Stage 3 uses point sampling and a twiddled bump texture.
- No secondary accumulation buffer (the blend's source and destination select bits): skmp reports that reading it races the tile write-out and that one setting leaves later polygons' alpha stuck at 0 (REPORTED).
- No multipass region-array entries that keep depth between passes: skmp reports that two empty such tiles in a row hang the render.
- No change of translucent sort mode inside one render (CORE 22, a hang).
- Every header through `sh4der_poly_hdr_ok`, every triangle through `sh4der_tri_area_ok`.

**What each answer would mean:**

- All stages within their allowance: the PVR can do lighting, a matrix transform and a morph for the SH-4, with the precision on the page.
- Stage 3 wrong while stage 0 passes: the bump unit's curve or its sign handling is not what Sega's page and our rows say; the five worst vertices show which.
- Stage 0 wrong: the read-back path is broken, and nothing else on the page can be trusted.

## Related

- [PVR fixed-function hacks](pvr-fixed-function-hacks.md): the parts of the chip one by one, and a check of a list of claims about them.
- [Tricks from after and around the PVR](post-pvr-tricks.md): the cost of each PVR part.
- [PVR bugs as features](pvr-bugs-as-features.md): the hangs to stay clear of.
- [Bump compare chain](../shadows/bump-compare-chain.md): the bump unit as a subtract, and its measured curve.
- [PVR ledger](../hardware/ledger-pvr.md), [SH-4 ledger](../hardware/ledger-sh4.md), [bus ledger](../hardware/ledger-bus-dma.md).
