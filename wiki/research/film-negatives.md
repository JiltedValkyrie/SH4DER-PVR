---
title: "Film negatives: an inverted picture as a layer on the PVR"
tags: [research, pvr, blend, negative, palette, texture-format, display]
updated: 2026-12-07
sources: [third_party/sega-docs/DreamcastDevBoxSystemArchitecture.pdf (pp.138, 142-143, 153, 207, 342-344), third_party/skmp/polly2-rtl docs/spec/tsp.md (53a62f5, sections 10, 17, 19), third_party/skmp/polly2-rtl docs/conventions.md (7.3), KallistiOS 568c3404 (hardware/video.c, hardware/pvr/pvr_misc.c, pvr_irq.c, pvr_init_shutdown.c), demo/pvrhacks/ph_s4.c, demo/pvrhacks/ph_cells.h, wiki/research/pvr-fixed-function-hacks.md]
---
# Film negatives: an inverted picture as a layer on the PVR

**What you will learn:** how to make the PVR (the Dreamcast's graphics chip) turn the picture under one polygon into a film negative: fully, partly, one channel at a time, or tinted like orange colour-negative film. It is one translucent polygon drawn over the finished scene, and its result can be checked to the bit against the expected result worked out on the SH-4. The page also says why the other places that change colours (reading a picture in another texture format, the display's read settings) cannot make a negative. It ends with a recipe for a test scene.
**For:** whoever builds the film negatives scene on the PVR hacks disc, and anyone who wants the look in a game. Research, not a recipe for the library yet.

**Status words.** FACT means Sega's *Dev.Box System Architecture* manual (by page) or code read in this repository or in KallistiOS (by file). REPORTED means skmp's console-measured model of the PVR (`third_party/skmp/polly2-rtl`, read for facts only). DERIVED means worked out from those. ESTIMATE means a guess at a number. UNKNOWN means nobody has looked. Nothing on this page has run as a negative on a console yet.

## The negative layer (the blend unit)

Film negatives means this layer. Draw one polygon in the translucent list after the scene, with a blend that takes 1 minus the colour already on screen. Everything under the polygon is inverted; everything outside it is left alone.

### How the blend works

When the PVR draws a polygon with blending, each channel of the result is the polygon's colour times a source factor, plus the colour already in the tile buffer times a destination factor (FACT, p.207). The source factor can be the colour already there, called the "other" colour, or 1 minus it. The destination factor can be the polygon's own colour or 1 minus it. Both work on each channel separately (FACT, p.207; REPORTED with every case measured, tsp.md 19.2).

The console's arithmetic, per channel, in 8 bits (REPORTED, tsp.md 19.2):

```
K(x, inv): x' = x + (x == 255);  inv ? 256 - x' : x'      // 255 counts as 256
out = min( (src * K(fs, src_inv) >> 8) + (dst * K(fd, dst_inv) >> 8), 255 )
```

The blend runs in the tile buffer, the chip's own 32 × 32 colour store, which holds 8 bits per channel. The picture is packed into the frame's 16-bit format only when the tile is written out (REPORTED, tsp.md 17.1 and 17.3). A layer drawn in the same frame as the scene therefore inverts the 8-bit colours, not the 16-bit ones. With dithering off, the pack simply truncates each channel (REPORTED, tsp.md 17.3).

### The variants

Every variant is one polygon in the translucent list, drawn after the scene. Below, `d` is the colour already on screen and `c` is the layer polygon's colour.

| Look | Polygon colour c | Source factor | Destination factor | Result per channel |
|---|---|---|---|---|
| Full negative | white | inverse other (1 − d) | zero | 1 − d |
| Fade from picture to negative | grey a | inverse other (1 − d) | inverse source colour (1 − c) | a(1 − d) + (1 − a)d |
| One channel inverted | (1, 0, 0) for red | inverse other | inverse source colour | red inverted, green and blue kept |
| Orange-mask colour negative | orange, for example (255, 153, 77) | inverse other | zero | orange × (1 − d) |
| Shaped negative | any colour, alpha by vertex | as above | as above | inside a circle, a wipe or an iris only |

Notes on the variants:

- **The fade goes through grey.** At a = 0.5 every pixel becomes mid grey, whatever was there: 128 for black and 127 for white in the console's arithmetic (DERIVED from the formula above). A fade from picture to negative therefore passes through a flat grey frame. That reads like a film being pulled through the projector. Fade quickly through the middle, or treat the grey as part of the look.
- **Colour-negative film** has an orange base. The orange-mask row gives that in one polygon: the image is inverted and tinted orange. Blue water at (40, 100, 180) becomes (215, 93, 22), and pale sky at (200, 230, 255) becomes (55, 15, 0) (DERIVED, worked with the formula).
- **Only the floor.** Send the floor's own polygons again in the translucent list as the layer, with the same vertices. With autosort on, the translucent list compares "greater or equal", so the layer passes wherever the floor itself was nearest. Objects standing on the floor stay positive (DERIVED). The same works for any one object: send its polygons again as the layer.
- **Per vertex.** The layer's colour is interpolated across the polygon. A gradient of grey gives a negative that fades in across the screen, such as a burn moving up from the bottom.

### Rings and the iris

**Two inversions give back the picture exactly.** With a white polygon, source factor inverse other and destination factor zero, the console's arithmetic gives exactly 255 − d for every 8-bit value d. A second full negative gives d back, bit for bit (DERIVED: checked for all 256 values with the blend rule above). So a pixel covered by an even number of full-negative polygons looks normal, and one covered by an odd number looks negative. The order the polygons are drawn in does not matter.

That gives two ways to draw a ring:

| Way | Polygons per ring | Picture | Fill |
|---|---|---|---|
| Two nested discs: the outer disc inverts, the inner disc inverts back | 2 fans of 64 triangles (66 vertices each) | negative between the two circles | both discs' whole area |
| One annulus: a strip between the two circles | 1 strip of 128 triangles (130 vertices) | the same | only the ring's area |

Use the annulus. The picture is the same, and the fill is only the ring. Nested discs fill the whole area inside each circle. Three rings of full-screen size as six discs fill up to six screens, about 18 ms. As annuli they fill at most about one screen, about 3 ms (ESTIMATE: about 3.1 ms per full-screen translucent layer, PVR-002 and PVR-004, MEASURED, scaled by the area covered).

**Segments.** A circle of radius R pixels needs about π ÷ arccos(1 − 0.5 ÷ R) segments for its straight edges to stay within half a pixel of the true circle. That is 32 segments at 100 pixels and 64 at 400 pixels, the distance from the screen's centre to a corner (DERIVED). Use 64 for rings that reach the corners. At 245 ns per vertex to send (BUS-054, MEASURED), a ring of 130 vertices costs about 32 µs of SH-4 time (DERIVED).

**The iris** shows the picture normal inside a circle and negative outside it. Draw it as one annulus from the circle's edge out past the screen's corners: 64 segments, filling only the outside. A full-screen quad plus a disc gives the same picture at more fill.

**Overlaps need nothing special.** Where two rings cross, the parity rule above makes their overlap normal again.

### Flashes: the limit and how rings keep under it

A project rule keeps any pixel from flipping between positive and negative more than three times per second. Read strictly, "under three" means at most two flips in any one-second window.

A ring that grows from the centre flips each pixel twice: once when its outer edge passes, and once when its inner edge passes. For rings that all grow at the same speed, a pixel's flips are spaced by the ring's width ÷ its speed and by the time between ring starts. Any three flips in a row then span exactly the time between ring starts. So the rule holds for any width and any speed as long as **each ring starts more than one second after the one before** (DERIVED; checked by stepping every radius out to 400 pixels).

| Setting | Safe default |
|---|---|
| Rings | 3 |
| Width | 120 pixels |
| Speed | 200 pixels per second |
| Time between ring starts | 1.2 s |
| Gone from the screen | 5.0 s after the first ring starts |

Any other negative flash in the same second counts too: a full-screen flash at the moment of an explosion adds two flips to every pixel. Let the first ring be the flash. To make the rings softer, fade each ring's strength through grey as it grows (the fade row above). That keeps the count the same but lowers the contrast of each flip.

### Cost

One extra polygon per frame, so almost nothing on the SH-4. On the PVR the layer is one more translucent layer over the area it covers. For the full screen that is one translucent pass of 640 × 480 pixels (ESTIMATE: the disc's PVR time line will measure it). A shaped layer costs only its own area.

### The expected result

The model is exact if the scene under the layer has known 8-bit colours: flat-shaded polygons, no texture, dithering off. For each pixel, take the polygon colour the depth test kept, apply the blend formula above, then truncate to 5, 6 and 5 bits. That is what the read-back shows (REPORTED: plain truncation without dither, tsp.md 17.3).

## Why nothing else makes a negative

A negative of a channel is 255 minus its value: every bit flipped. The chip can flip values in only three places:

- the blend unit's "inverse" factors, which compute 1 minus a colour or an alpha (FACT, p.207): the layer above;
- a palette, which maps an index to any colour you store, but only for textures drawn with a palette (see "Palette reads" below);
- the fog table, which maps depth to any amount you store. That is a depth effect, not a colour one.

Reading the same bits in another format only moves them. Some bits change channel, some are dropped, some are repeated to fill the low end, but none is turned over (DERIVED from the bit layouts, p.138, and the widening rules, REPORTED, tsp.md section 10). The next two sections say what those reads do give, so nobody spends a scene looking for a negative there.

| Way | What you see | True negative? | Cost | Status |
|---|---|---|---|---|
| **Another format** (the texture unit reads a render target as 4444, 1555, YUV or bump) | Channels moved into each other: posterised bands, a red key, false colour, an embossed look | No: the bits move, none is flipped | One render target and one textured quad | DERIVED; not run |
| **Palette lookup** (an 8-bit index through a 256-colour table) | Any colour grade, a negative included, on textures drawn with a palette | Yes, for paletted textures only | One palette write between frames | FACT; the palette burn of scene 7 already plans it |
| **The display** (how the screen reads video memory) | The whole screen sheared, or its colour bits read as another 16-bit layout, or its blacks lifted a little | No | Nothing per frame | DERIVED; not run |

## Reading a render target in another format (the texture unit)

The scene is drawn into a render target as RGB565: 5 bits red, 6 green, 5 blue. A quad then draws that target as a texture, but its texture header names another format. Non-twiddled textures (stored row by row) may use every pixel format except the palette ones (FACT, p.143). The bits stay where they are, and the texture unit reads them as the other layout.

Each read-back channel is widened to 8 bits by repeating its top bits: 5 bits as `v << 3 | v >> 2`, 6 bits as `v << 2 | v >> 4`, 4 bits as v × 17 (REPORTED, tsp.md section 10). Below, R5, G6 and B5 are the bits written.

| Read as | What each field takes | What you see |
|---|---|---|
| ARGB4444 | alpha = R5's top 4 bits; red = R5's lowest bit plus G6's top 3; green = G6's low 3 plus B5's top bit; blue = B5's low 4 | Red parts become opaque and the rest see-through: a **red key** the layer can blend with. The colours fold into hard bands. |
| ARGB1555 | alpha = R5's top bit; red = R5's low 4 bits plus G6's top bit; green = G6's low 5; blue = B5 | A one-bit mask where red is at least half. Green **wraps** every 32 steps, so a smooth green ramp becomes contour bands. In the punch-through list the mask cuts the picture out. |
| YUV422 | each texel's brightness is its high byte (R5 and G6's top 3 bits); each pair of texels shares two colour bytes taken from the low bytes (G6's low 3 bits and B5) | **False colour**, like a video signal fed into the wrong input. The colour comes out in pairs of pixels (conversion REPORTED, tsp.md section 10). |
| Bump map | elevation = high byte (R5, G6's top 3); direction = low byte (G6's low 3, B5) | The picture becomes lighting: red areas stand up toward the light and the rest falls away, an **embossed** look. Lit the same way as scene 3's blocks. |

Worked examples (DERIVED with the formulas above): the ice scene's blue water (40, 100, 180) read as 4444 gives alpha 34 and colour (187, 51, 102), a dim pink. Read as 1555 it gives alpha 0 and colour (82, 206, 181). The pale sky (200, 230, 255) read as 4444 gives alpha 204 and colour (255, 51, 255): magenta.

**Palette reads do not work on a render target.** A palette texture must be twiddled: its texels are stored in a fixed zig-zag order rather than row by row (FACT, p.143). A render writes rows. Reading those rows as an 8-bit palette texture therefore takes the texels in the zig-zag order, which scrambles the picture into a pattern of blocks. That is a glitch look, and plain code on the SH-4 can predict it exactly (it is a fixed reordering of the pixels). It is not a colour lookup of the picture.

To look a picture up through a palette, draw the objects themselves with palette textures and change the palette. That is scene 7's palette burn: a negative palette inverts every paletted texture for one register write. Write it only between renders, because the chip reads one palette value per render (ledger PVR-043).

**The render target's own pack mode.** The frame buffer write can also pack the picture as 0555, 4444 or 1555 before the read (FACT, p.343). A target written as 0555 and read back as 565 halves the red and moves red's lowest bit into green's top bit. That gives more bands. These pack modes are on the hazard list below: change one only between renders, and restore it after.

**Cost:** one render target the size of the effect (a 256 × 256 target is 128 KB) and one textured quad. The target needs its own scene each frame, the same as scenes 2 and 4 already do.

**The expected result:** read the target back by DMA as 565 words, apply the read format's bit layout and widening above, and compare with a second target that holds the reinterpreted quad drawn 1:1 with point sampling. Both are exact.

## What the display can do (whole screen, nothing per frame)

The screen is read from video memory by its own settings: a start address, a pixel layout, a line length and a gap between lines (FACT, pp.342-344).

| Setting | What it can do | What you see | Status |
|---|---|---|---|
| Pixel layout (`FB_R_CTRL` bits 3-2) | Read the 565 frame as 0555 | Red loses its top bit and takes green's top bit as its lowest. Colours shift, but it is not a negative. | DERIVED; not run |
| Low-bit fill (`FB_R_CTRL` bits 6-4) | Fill the bits below each 5- or 6-bit channel with a value from 0 to 7 | Blacks lift to at most 7 out of 255: a faint milky base, like the fog on film stock | FACT p.342; the look not seen |
| Gap between lines (`FB_R_SIZE` bits 29-20) | Read each line further along than it was written | The picture shears diagonally and wraps, like a television losing horizontal hold | DERIVED; not run |
| Line doubling (`FB_R_CTRL` bit 1) | Read each line twice | Half the height, stretched | FACT p.342 |
| Start address (`FB_R_SOF1`) | Show another frame buffer | A held or older frame: a stutter, a freeze | FACT p.344 |

The display has only four pixel layouts: 0555, 565, 888 and 0888 (FACT, p.342). None swaps or inverts channels. The display always changes the whole screen, the HUD included, so it is never a layer.

Each setting takes effect from the next field (FACT, p.344). KallistiOS rewrites the start address at each page flip in its vertical-blank handler (FACT, `pvr_irq.c`). A program that changes it must write after the flip, or the change lasts one frame.

On a television picture (interlaced), KallistiOS already sets the gap between lines to one whole line, because each field reads every other line (FACT, `video.c`). A shear must add to that value, not replace it.

## Kept off the menu

Nothing below is offered as a dial. Where a rule says "between renders", the scene waits for the PVR to finish first.

| Setting | Why | Source |
|---|---|---|
| Frame buffer pack mode 6 (8888) and 7 | The manual prohibits 8888; 7 is reserved | FACT p.343 |
| The 1555 pack and its alpha threshold (`FB_W_CTRL`) | Change only between renders, save the old value first, and restore it after the render. Never change the other bits. | `include/sh4der_blobs.h` (`sh4der_blobs_threshold_begin`, `_end` do exactly this) |
| Palette entries and the palette format | Only between renders. The format applies to the whole chip. | PVR-043 |
| Fog table and fog colour | Not while the chip draws | `demo/psm/PVR_FEATURES.md`, row 26 |
| The second tile buffer (the blend's buffer-select bits) | Two empty "keep depth" tiles in a row hang the render, and a polygon that reads it while the tile before is written out damages 3 to 5 lines differently every run | REPORTED, tsp.md 17.1 |
| Display timing and sync registers | Can lose the television's picture. Only the `FB_R_*` read settings above are used. | the project's rule |
| A line gap or start address that reads past the end of video memory | What the display does there is UNKNOWN | UNKNOWN |
| Flipping the whole screen between positive and negative | A full-screen brightness flip is a flash. Keep any flip under three per second; prefer fades. | a project rule |

## Pass colours: a debugging view, not an effect

The scenes' checks draw each pass or cell in its own flat colour, picked from its number, so a read-back pixel says at once which one the chip kept. In the Ice Floes check (`s4_check`, `demo/pvrhacks/ph_s4.c`) cell i gets red 8i + 4, green 128, blue 64 (`ph_cells.h`), so the cells run from dark green to orange (FACT). Over a blue and white ice scene this can look like a negative, because orange is the colour opposite blue. It is not one, and it is not offered as an effect.

It is a debugging view for layers and passes: draw each pass in its own flat colour, and a wrong order, a gap or a pass that never drew shows up at a glance. The helper is `include/sh4der_passcol.h`, and its page is [Pass colours](../effects/passcol.md). Two choices differ from the notes below. The tag's bits are dealt out to the top bits of each channel, so small tags are bright and distinct and the read-back stays exact. The colours sit in the middle of each 565 step, not at its bottom, so a small drift still reads back the same. The 5-bit pass number of the recipe is not built in: a game numbers its draws as it likes. Each check holds its frame on screen while the SH-4 compares the read-back with the expected result, so how long the colours stay up depends on how long that scene's model takes (DERIVED; the times are an ESTIMATE).

### Recipe notes for the helper

**An ID colour that reads back exactly.** With dithering off, the chip packs each 8-bit channel into the frame's 565 word by plain truncation (REPORTED, tsp.md 17.3). So give an ID n, from 0 to 65,535, the vertex colour whose top bits are n's bits and whose low bits are 0:

```
red   = (n >> 11) << 3          // 5 bits
green = ((n >> 5) & 63) << 2    // 6 bits
blue  = (n & 31) << 3           // 5 bits
```

The 565 word read back is then n itself (DERIVED from the pack rule). The Ice Floes check uses 8i + 4 instead of 8i for red, the middle of the 5-bit step; it reads back the same with dithering off (DERIVED).

**How many IDs.** One 565 word separates 65,536 values. Two are worth reserving (a suggestion, not a measured need):

| ID | Meaning |
|---|---|
| 0x0000 | nothing drawn: set the cleared colour to black with `pvr_set_bg_color(0, 0, 0)` |
| 0xFFFF | the overlay or a marker, so text never reads as a pass |

That leaves 65,534 for passes and objects. One split that keeps both readable: the 5 red bits as the pass number (up to 31 passes; 0 is the background) and the 11 green and blue bits as the object within the pass (up to 2,047). How many passes the helper must separate is the scene builder's call; the scenes on the PVR hacks disc each use a handful.

**Drawing a frame in ID colours.** Every setting below keeps the colour the chip writes equal to the vertex colour:

1. Dithering off: `vid_set_dithering(false)` before the frame, `vid_set_dithering(true)` after, as every check on the disc does (FACT, `ph_s2.c` to `ph_s6.c`). With dithering on, the pack adds up to 7 to a 5-bit channel before it truncates, which moves an ID to the next one (DERIVED from tsp.md 17.3).
2. Blending off: the opaque list, or for a translucent pass a blend of source ONE and destination ZERO, so the last polygon drawn wins outright.
3. No texture, fog off, offset colour (specular) off, no modifier volume: each of these changes the colour after the vertex colour is set.
4. Every vertex of a polygon the same colour. Flat shading is the safe choice; with Gouraud shading and three equal colours the result should be the same, but that is not checked (UNKNOWN).
5. Write 565, not 1555 or 4444: those packs drop bits, so fewer IDs survive.
6. Read the picture back by DMA from a non-twiddled RGB565 render target (`sh4der_pvrx_vram_download`, as `ph_s4.c` does), or from the frame buffer after the render is done.

**Overdraw instead of IDs.** Draw every polygon with source ONE and destination ONE in the colour (0, 0, 8). Each layer adds 8 to blue, so the blue field of the read-back word counts the layers over that pixel, up to 31 before the channel saturates (DERIVED from the blend rule, tsp.md 19.2).

**Open for the helper:**

- A punch-through polygon gets its shape from its texture's alpha, so it cannot drop the texture. With a white texture shaped by its alpha and the MODULATE mode, the colour should be the vertex colour, but whether the multiply by 255 is exact is UNKNOWN. Check it with a read-back before using it.
- A frame with several renders (a render target pass, then the screen) needs one ID view per render; the pass number in the red bits is how they are told apart afterwards.

## A recipe for the test scene: film negatives

**Plain name:** film negatives. The library already has a film wear effect (`sh4der_film.h`: flicker, scratches, dust), so the code name must be different. It is the scene builder's call.

**What the viewer sees:** the Ice Floes floor (or any earlier scene's picture) turning into a negative under an iris that opens from the centre. It goes through the full negative, the orange-mask colour negative and the single-channel negatives, and back.

### Call order, each frame

1. **The scene,** as in scene 4: the cones into the 256 × 256 target, then the screen's opaque list. Dithering off for the check frames.
2. **The negative layer,** in the translucent list, after the scene and before the overlay. Use one polygon with source factor `PVR_BLEND_INVDESTCOLOR` and destination factor `PVR_BLEND_INVSRCCOLOR` (or `PVR_BLEND_ZERO` for the full and orange-mask rows), depth compare "always", no depth write. Its shape is a fan of 32 triangles for the iris, or the floor's own polygons for a floor-only negative. Its colour comes from the dial.
3. **The overlay and times line** as on every scene. Keep the overlay drawn after the layer, so the text never turns negative.

### The check, four cases

Each case draws into a 256 × 256 render target, reads it back by DMA and compares every pixel with the expected result. Polygons are flat-coloured, there is no texture under the layer, and dithering is off.

| Case | What is drawn | Expected result |
|---|---|---|
| 1. Full negative | 32 flat cells, then a white layer, inverse other / zero | `out = 255 - d` (with the 255-counts-as-256 rule), truncated to 565 |
| 2. Fade at a = 0.25, 0.5, 0.75 in three bands | the same cells, a grey layer, inverse other / inverse source colour | `a(1 - d) + (1 - a)d` by the formula, truncated |
| 3. Orange mask and one channel in two bands | the same cells; an orange layer, inverse other / zero, over one half; a red-only layer, inverse other / inverse source colour, over the other | `orange × (1 - d)` and the red-only row, by the formula, truncated |
| 4. Rings | the same cells; three annuli of 64 segments and two nested pairs of discs, some overlapping, white layers, inverse other / zero | for each pixel's centre, count the polygons that hold it (the same 64-sided polygons, not true circles); an odd count gives `255 - d`, an even count gives `d` exactly; truncated. Pixels within 1.5 pixels of any edge are left out, as Ice Floes leaves out its borders (`S4_MARGIN_PX`), because the chip's edge rule decides them. |

Every case must match to the bit. A case with any pixel off is a fail, and the page shows the first wrong pixel with its expected and read colours.

### Dials (the scene's buttons)

| Dial | Values |
|---|---|
| Layer | full negative, fade (a from 0 to 1), red only, green only, blue only, orange-mask |
| Shape | full screen, iris, rings (the safe default above), wipe from the bottom, floor only |
| Mask colour | orange, cyan, sepia (the orange-mask row's colour) |

### Floor variant

The floor-only negative (the layer drawn with the floor's own polygons) is the floor variant. It works because the layer reuses the floor's own vertices.

### When the layer meets other scenes

- A negative of the fog-mode-2 haze inverts the haze too, so distant things go dark instead of pale.

## Open questions

- The PVR cost of one full-screen translucent layer: the scene's times line will measure it. ESTIMATE until then.
- Whether a render target written in 4444 or 1555 packs as the model says. skmp lists render to texture in these two formats as not covered (tsp.md 17.3), so any read in another format should keep the 565 write.
- What the display shows when the gap between lines makes it read past the end of video memory: UNKNOWN, and kept off.
