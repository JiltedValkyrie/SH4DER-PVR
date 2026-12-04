---
title: "Wet surface and specular layers: a spec by inputs and outputs (PROPOSED)"
tags: [method, material, wet, specular, proposed]
updated: 2026-12-04
sources: [the node graph's material spec (outside this repository), the owner's two reference pictures, the demo prototype's pin list and pass shape, wiki/effects/normal-light.md, wiki/effects/normalmap.md, wiki/effects/pl4nar.md, wiki/effects/puddle.md, include/sh4der_water.h, include/sh4der_distfade.h, include/sh4der_ramp.h, include/sh4der_pl4nar.h, include/sh4der_fxbase.h "Node blocks", include/sh4der_dofmip.h, demo/psm/PVR_FEATURES.md, wiki/hardware/ledger-pvr.md]
---
# Wet surface and specular layers: a spec by inputs and outputs (PROPOSED)

**PROPOSED. Nothing here is built, nothing has run on a console, and no library code exists for it.** This page says what two material layers take in, what they give back, what they draw and what they would cost in counted things. The audio demo's wet wall (a separate program, not in this repository) is built to it afterwards.

**What you will learn:** what a wet wall needs from the game, what the library would hand back each frame, and how the wet look is made from the PVR's few tools: a texture, a vertex colour, an offset colour, an extra pass.
**For:** the owner, the node graph's material layers, the audio demo, and the library's review.

> **In plain words.** A wet wall is a darker, richer version of the dry wall, with a soft shine that moves as you walk past. It is covered in tiny water beads that catch the light, with bare patches where no condensation formed. Here and there a few beads have joined and run down, leaving short bunched trails, and the foot of the wall is wetter still.
>
> The Dreamcast cannot run a program for every pixel, so each part is made from something it can do:
> - The darkening, the shine and the wet foot go into the colours at the wall's corners.
> - The beads are one extra see-through picture over the wall.
> - The trails are a second one.
>
> Nothing is a real reflection. The shine is a colour looked up from a small sky table, not a second drawing of the world.

Numbers marked as the prototype's are the demo prototype's starting values: invented, to tune by eye, none measured.

## What it should look like

The owner's two references (the pictures are not in this repository):

1. **Rain on dark glazed tile.** Beads of water over the whole surface, a dark glossy sheen, the skyline faintly there in the gloss, and dark grout lines. The owner's words: "a specular-lit reflective texture pass that allows texture scrolling; not a real reflection; not that expensive".
2. **Condensation on a glossy painted wall.** The owner said "a bit more like this".
   - Very fine, dense beads.
   - A few clusters where beads joined and ran: groups of long, roughly vertical trails, each a lighter streak with a dark wet tail. They are irregular, with wide clean gaps between clusters, and get wider and fainter further down.
   - The wet paint is darker and more saturated than dry, with a soft, broad sheen fading across it.

**Beads first, trails second.** The surface reads as covered in beads, with bare patches; trails are a smaller part, in a few clusters. A look made only of streaks reads as a rain overlay and was rejected: this spec never makes trails the main layer.

## Two layers

The node graph's material spec lists **Wet** and, separately, **Specular** with **Roughness**. The library has no specular call yet: the vertex light page lists its specular and Fresnel tier as "not built" ([normal-light.md](../effects/normal-light.md), tier T3), and no SH4ZAM function does specular or Fresnel. Wet needs a specular glint for its beads. So this page specifies both: Specular is the shared maths, and Wet calls it for its beads.

## 1. Inputs (pins)

"When" says how often a value can change:
- **at load**: once, when the surface is made, and again only when the pin changes;
- **per frame**;
- **per vertex**: a value for each corner of the wall's grid, worked out by the library or given by the caller.

The Wet pins Wetness, Scroll X and Y, Droplet Scale, Specular Strength, Reflection Strength and Light Vector come from the prototype's pin list.

### The Wet layer

| Pin | Type and range | When | What it does |
|---|---|---|---|
| **Wetness** | float, 0 to 1 | per frame | How wet the surface is. 0 draws nothing extra and leaves the base colour as it was. It scales the darkening, the sheen, the beads and the trails. It is the drawing call's weight (section 6). |
| **Scroll X**, **Scroll Y** | two floats, metres a second | per frame | How fast the beads slide over the surface, along its own across and down directions. Two floats, because the node graph has no two-number pin. The trails scroll at their own, slower rate (section 3). |
| **Droplet Scale** | float, metres | at load | How big one repeat of the bead texture is on the surface. |
| **Specular Strength** | float, 0 to 1 | per frame | How bright the glints on the beads are. 0 gives no glint: the beads only carry the sky. |
| **Reflection Strength** | float, 0 to 1 | per frame | How strong the sky sheen is. |
| **Light Vector** | vec3, toward the light | per frame | Optional. Unwired, the runtime gives the scene's sun; wired, the pin overrides it (syntax in section 6). Lights are fixed at build time ([static lights](static-lights.md)). |
| **Bead Mask Scale** | float, metres | at load | The size of the condensation patches: the world noise's cell (section 3). |
| **Bead Mask Threshold** | float, 0 to 1 | at load | How much of the surface is bare: a higher threshold leaves more bare patches. |
| **Foot Height Low**, **Foot Height High** | two floats, metres | at load | The wet band at the wall's foot reaches a height between these two, varying along the wall. The prototype's: 0.30 and 0.45 m. A High of 0 means no band. |
| **Foot Variation Scale** | float, metres | at load | How quickly the band's height changes along the wall: the world noise's cell along the foot. The prototype's: 1.1 m. |
| **Foot Softness** | float, metres | at load | How tall the band's soft top is. The prototype's: 0.15 m. |
| **Foot Columns** | float, metres | at load | The spacing of the band's vertex columns. The prototype's: 0.3 m, or 0.6 m as the cheap option (section 3 warns about a seam when it differs from the wall's). |
| **Foot Wetness Bottom**, **Foot Wetness Top** | two floats | per frame | How much wetter than the wall the band is, as a multiple of the wall's darkening: at the ground, and at the bottom of the soft top. The prototype's: 1.5 and 1.2. |
| **Foot Tone** | float, 0 to 1 | per frame | The band's diffuse colour as a share of the wall's: the band leans toward a darker tone. The prototype's: 0.45. |
| **Foot Sheen Tint** | colour | per frame | The sheen's tint in the band, a cool tone. The prototype's: (0.70, 0.82, 1.00). |
| **Foot Flash Cut** | float, 0 to 1 | per frame | How much of the point lights' highlight and glint the band loses, so it stays cool under a warm flash. The prototype's: 0.6. |
| **Base Color** | colour | per vertex | The surface's own colour after its own lighting and baked occlusion: the dry colour the wet look darkens. It comes from the material's Base Color layer, not a new pin. |
| **Eye** | vec3, world metres | per frame | Where the camera is. The library makes each vertex's view direction from it (one `shz_inv_sqrtf` a vertex). Supplied by the runtime, not wired. |
| **Reflection source** | a choice | at load | Where the sheen's colour comes from: **Sky table** (64 x 32 colours in RAM, no video memory) or **Two colours** (horizon and zenith, nothing to bake). Never a render target. The sky table is baked at build time by a library tool from a picture (section 6). |
| **Grid** | float, metres | at load | The spacing of the vertex grid the wall is cut into. The sheen, the glints and the masks are worked out at each grid corner and blended across each cell by the PVR, so a finer grid gives smoother light and costs more vertices (section 4). The prototype used 0.3 m and 0.6 m. |
| **Passes** | a choice | per frame | **Full** (beads and trails), **Beads** (no trails), **Off** (darkening, sheen and foot only, no extra pass). The fill budget's switch (section 4). |
| **Lights** | a list, up to 4 | per frame | Point lights (position, colour, reach) for the glints, as well as the Light Vector. Supplied by the runtime from the scene. Four matches the library's four-light vertex tier. |

Tuning values (macros, not pins), the prototype's starting values:
- **Darkening** 0.55: how much a fully wet surface darkens.
- **Trail repeat** 2.4 m and **trail scroll** 0.008 m/s.
- **Bead repeat** 0.6 m and **bead scroll** 0.02 m/s: the defaults of Droplet Scale and Scroll Y.

### The distance fade (shared by the material stack)

The owner's input, not yet confirmed by her on a near-side fade.

| Pin | Type and range | When | What it does |
|---|---|---|---|
| **Fade Distance** | float, metres, default 45 (ADVISED, NOT RUN) | per frame | The distance from the eye at which a layer's detail passes are gone. **0 means no fade** (the layer is drawn at every distance). |
| **Fade Range** | float, metres, default 10 (ADVISED, NOT RUN) | per frame | The feather: full strength out to Fade Distance less Fade Range (35 m at the defaults), falling to nothing at Fade Distance. |
| **Layer overrides** | a table, not a pin | at build | A row per layer that needs its own fade: the layer, its Fade Distance (0: that layer never fades) and its Fade Range. A layer with no row uses the shared pair. |

- **One pair for the whole material.** The material holds one shared Fade Distance and one Fade Range for every non-opaque layer (every layer that adds a pass: Normal, Metallic's reflection, Wet). The opaque base ignores both.
- **Overrides.** The overrides live in the material's Properties as a table the person adds rows to. The build turns them into a const C array and a count, passed to the library's call (section 6). The library never reads the node graph's table: it only takes the array and the count.
- **Only the detail passes fade.** In Wet, the fade touches the bead pass and the trail pass, nothing else. The wet darkening, the sheen and the foot band live in the base pass's own colours and do not fade, so a far wall stays wet-looking.
- **A demo sets its own values.** The audio demo's yard is about 11 m across and wants the trails gone past about 12 m. So the demo gives a smaller Fade Distance: that is its setting, not the library's default.

### The Specular layer

| Pin | Type and range | When | What it does |
|---|---|---|---|
| **Specular** | float, 0 to 1 | per frame | How bright the highlight is. |
| **Roughness** | float, 0 to 1 | per frame, or per vertex | How wide and soft the highlight is: 0 a small sharp spot, 1 a wide soft glow. A per-vertex roughness (one byte a vertex, given at load) is optional. |
| Base Color, Eye, Lights, Grid | as above | | Shared with Wet. |

**The roughness power.** The highlight is (N.H) raised to a power. N is the surface's direction; H is the half-way direction between the light and the eye.
- The power comes from Roughness, never from a constant, and it is a power of two: **k = Roughness turned to a whole number, round(8 x (1 - Roughness)), from 0 to 8**, and the power is 2^k, so 1, 2, 4 and so on up to 256.
- The highlight is (N.H) squared k times: k multiplies a light, no error growth beyond float rounding. The normal map's "highlight power 2" works the same way. `shz_powif` gives the same result.
- SH4ZAM's `shz_powf` is not used. It is `shz_pow2f(p x shz_log2f(x))`, its error grows with the power, and `shz_log2f(1)` is about 0.0573, so a highlight near N.H = 1 would be wrong by a large factor (SH4ZAM 0.11's own notes; `include/sh4der_dofmip.h` warns the same).
- The mapping is invented, to tune by eye. The prototype's fixed power 40 is nearest to k = 5 (power 32), Roughness 0.375: that is the candidate for the beads' default.

**The grid caps k.** The PVR blends the colour linearly between vertices, so a highlight narrower than about three grid cells flickers or vanishes as the camera moves. The rule keeps the highlight at least three cells wide (DERIVED here, NOT RUN):
- The highlight's half-width is about acos(0.5 ^ (1 / 2^k)) radians in H.
- On a flat surface H turns about half as fast as the view, so the spot is about 4 x that angle x the distance wide.
- On a wall 3 m away: k = 5 is about 2.5 m wide, k = 6 about 1.8 m, k = 7 about 1.25 m, k = 8 about 0.9 m.
- At a 0.3 m grid, three cells is 0.9 m, so k is capped at 7 there.
- The proposed call caps each vertex's k from the grid and the vertex's distance, so a sharp highlight on a coarse wall softens instead of flickering.

## 2. Outputs

The layers draw nothing through the graph. They are `frame` work, and by the node graph's rule a frame node gives nothing back into the graph. Everything comes back to the runtime's buffers:

| Output | Per | Where it goes |
|---|---|---|
| **Wet base colour** | vertex | The base pass's vertex colour: Base Color darkened and made a little richer by Wetness x Darkening. In the foot band: darker by the Foot Wetness multiples and leaning to Foot Tone, by the vertex's foot weight. Specular alone leaves it unchanged. |
| **Base offset colour** | vertex | The base pass's offset colour (the colour the PVR adds after the texture; [glossary](../glossary.md)). It holds the sky sheen (Wet: Fresnel x sky colour x Reflection Strength x Wetness) plus the broad highlight (Specular). The base pass's header needs the offset colour switched on. |
| **Bead pass vertices** | vertex | Position as the base. The bead texture's place: the surface's own coordinates in metres / Droplet Scale, plus this frame's scroll. A vertex colour: the sky colour the bead mirrors, with an alpha of Wetness x the condensation mask x the distance fade. An offset colour: the glint, Specular Strength x the light's colour x (N.H)^(2^k). |
| **Trail pass vertices** | vertex | Position as the base, and the trail texture's place (its own repeat and scroll). A vertex colour equal to the wet base colour with its sheen, so a trail repaints the wall under it (section 3), with an alpha of Wetness x the distance fade. |
| **Scroll offsets** | frame | The two textures' offsets: a pure function of the time, wrapped to 0..1 so they never lose precision. |
| **Ignored overrides** | call | How many override entries the call ignored (section 6): kept in the record for the runtime's log; not an out pin. |

## 3. What it draws, and with what

| Part | Looks like | PVR means | List |
|---|---|---|---|
| **Wet darkening** | the surface darker and more saturated | vertex colour of the base pass; no extra pass | the base's own (opaque or punch-through) |
| **Foot band** | a wetter, darker, cooler band along the wall's foot, its top edge soft and wandering | vertex colour and offset colour of the base pass, on three rows of vertices of its own (below); no texture | the base's own |
| **Sky sheen** | a soft, broad shine that moves with the view, the sky faint in it | offset colour of the base pass (below) | the base's own |
| **Fine beads** | tiny dense beads with bare patches, each catching the sky, the large ones the light | **one extra pass**: the bead texture (below), scrolled by Scroll X and Y. Blend source alpha x one: it adds where a bead is, nothing where none is (DERIVED, NOT RUN). Vertex colour = the mirrored sky; offset colour = the glint. | translucent |
| **Run trails** | a few clusters of long, roughly vertical trails: a lighter streak with a dark wet tail, wider and fainter lower, wide clean gaps between clusters | **a second extra pass**: a trail texture (128 x 128, ARGB4444, mipmapped, repeating along the surface's down direction, mostly empty, made at setup from a hash with no art), scrolled more slowly. Blend source alpha x inverse source alpha (DERIVED, NOT RUN). Its vertex colour is the wet base with its sheen, so where a trail is solid it paints the clean wet wall back over the beads. | translucent |
| **Glints** | sparse, larger points of light on the bigger beads | the bead pass's offset colour, per vertex, gated by the bead texture's alpha | translucent |
| **Distance fade** | beads and trails fade out far away | the detail passes' vertex alpha, scaled by the fade: 1 out to Fade Distance less Fade Range, 0 at Fade Distance, a straight ramp between. A grid cell whose corners are all at 0 is not sent. | |

**The sky sheen.**
- Each vertex's view direction is mirrored about the surface with the library's `sh4der_water_reflect(n, view, r)`. That helper negates the view around `shz_vec3_reflect`, whose incoming direction must point toward the surface.
- The mirrored direction looks up the reflection source.
- Its strength is Fresnel, Schlick's form as `sh4der_water_fresnel` makes it (its own five-multiply power, no SH4ZAM call). A wet coat's starting reflectance is to tune, not water's 0.02 by rule.

**The bead texture, made at setup from a hash, no art.**
- One 128 x 128 ARGB4444 tile, mipmapped and repeating. Bead centres and sizes come from an integer hash of the tile's cell and a seed, wrapped at the tile's edge so the repeat has no seam.
- Each bead is a small disc: its colour a bright rim and centre, its alpha the **glint weight, graded by size**. A small bead gets 2 of the 4-bit alpha's 15 steps (about 13 %), a large bead the full 15, and the sizes between a straight ramp.
- So the glint, carried in the offset colour and scaled by the texture's alpha through the source alpha blend, shows on the large beads and hardly on the small ones: sparse, larger glints, not a grainy sparkle. This rests on the PVR adding the offset colour before the blend (DERIVED, NOT RUN).
- With Specular Strength 0 there is no glint, only the dark wet look and the sky in the beads.

**The condensation mask.** Condensation does not form evenly: whole patches, sometimes a whole tile, stay bare. The mask makes that without a texture.
- At each grid vertex, value noise in **world** metres: the vertex's surface position / Bead Mask Scale, its lattice cell found with `shz_floorf`, the four cell corners' values from an integer hash (the fx base's column hash style), blended with a smooth step.
- Then the mask is a ramp of the noise above Bead Mask Threshold, with a short soft edge.
- It multiplies the bead pass's vertex alpha, so patches are bare and the bead tile's repeat stops reading as a repeat.
- It is world-fixed: worked out once at load, one byte a vertex, again only when its pins change. Because it is per vertex, a patch smaller than about two grid cells cannot show: Bead Mask Scale should be a few times the Grid (DERIVED, NOT RUN).
- SH4ZAM maths only. It touches the bead pass only, not the trails.

**The foot band.** A wetter band along the wall's foot, made in vertex rows of its own, not a texture. A texture would need a texture slot: the bead and trail passes' slots are taken, so a gradient texture would mean a third pass, which is the wall's whole fill again.
- **Its height wanders.** Each band column (every Foot Columns metres along the wall) gets its own height h between Foot Height Low and High. h comes from value noise along the wall in world metres: the column's position / Foot Variation Scale, its cell found with `shz_floorf`, the two cell ends' values from an integer hash, blended with a smooth step. It is worked out once at load. SH4ZAM maths only, no art.
- **Three rows a column.** The rows sit at 0 (the ground), at h - Foot Softness, and at h. Their foot weights are 1, 1 and 0. The PVR blends the colour between rows, so the band is solid from the ground to h - Foot Softness and fades out over the soft top.
- **The colour a vertex**, by its foot weight w:
  - the wet darkening is multiplied by Foot Wetness Bottom at the ground row and by Foot Wetness Top at the h - Foot Softness row;
  - the diffuse colour leans to Foot Tone x Base Color;
  - the sheen is tinted by Foot Sheen Tint;
  - the point lights' highlight and glint lose Foot Flash Cut of their strength (taken here as "keep 1 - Foot Flash Cut"; question 6).

  Row h has weight 0, so it is the plain wet wall.
- **The grid.** The band is two strips of cells, one from the ground to h - Foot Softness and one up to h. The wall's grid starts at the band's top row h, which wanders, and its regular rows continue above. The surface call builds both and gives back:
  - the band's strips (2) and their vertices (2 x 2 x the band's columns sent, since a strip sends both its rows);
  - the wall's strips and vertices;
  - the totals, so the caller can size its buffers.
- **The detail passes** reuse every vertex, band included, so beads also fall on the band. The distance fade never touches the band's colours.
- **A seam to watch (DERIVED, NOT RUN).** With the cheap option the band's columns (0.6 m) differ from the wall's (0.3 m). The wall's bottom row then has a vertex half-way along each band cell's top edge: a T-junction. That vertex must take the height the band's edge has there (h blended between the two band columns), or there is a crack. Even then the PVR can show a pixel seam along that edge, because the two sides are cut into triangles differently. Watch for it on a console. The safe form is band columns equal to the wall's.

**Why the trails are drawn after the beads.** Beads and trails scroll at different speeds, so their textures can never share one set of coordinates, and a mask in one cannot cut the other.
- The draw order does it instead: beads first, then trails, blended, carrying the clean wet colour. Where a trail is solid it covers the beads under it, as in the condensation picture, with no third pass and no shared coordinates.
- The prototype drew them the other way round, which leaves beads inside trails.
- **This design rests on the PVR drawing the trails after the beads at the same depth.** That is not yet shown (section 5, "How the passes meet").

**Floors.** A face that looks up has no "down" to run along, so its trails are off and only the beads draw.

**Faces.** The first version is for planar faces: the wall's own across and down directions give the texture coordinates in metres. This matches the node graph's rule that the Normal layer is limited to planar faces.

**Square textures.** Both textures are square because they are mipmapped. The PowerVR document's texture control word has the mipmapped bit, and mipmapped textures are square: REPORTED (the demo's author; no citation yet, and not in the ledger or the PVR notes here).

### The distance fade's maths

- **One fade for the layer, shared by its passes.** The bead pass and the trail pass are one layer, so they use that layer's override entry, or the shared pair, once. The fade is a per-vertex value, worked out once a vertex and used by both passes, carried in the vertex alpha.
- **Cost per pixel: nothing.** The fade is vertex alpha.
- **Worst-case fill: unchanged.** A surface inside the reach still fills its whole screen area on every detail pass.
- **What it saves.** A cell whose four corners are all past Fade Distance is not sent: no vertices, no fill. A face wholly beyond is not sent at all.
- **It is the library's own: `include/sh4der_distfade.h`** fits as it is.
  - Its make takes a centre (the eye), a reach (Fade Distance) and a feather (Fade Range), all in metres, the pins' unit.
  - A reach that is not above 0 turns the fade off, which is exactly "0 means no fade".
  - A feather below 0 is taken as 0, and one above the reach as the reach.
  - It gives the fade at a point (`sh4der_distfade_k`, `_byte`) and whether a cell keeps anything (`sh4der_distfade_quad`). Its ramp is `include/sh4der_ramp.h`'s.
  - Its header form (`sh4der_distfade_cxt`, for a multiply layer) is not used: the wet passes have their own blends and both already read the vertex alpha.
- **The distance is from the eye along the ground** (x and z only), as distfade measures it. A high vertex on a tall wall keeps the fade of the ground under it: it is kept a little longer than a straight-line distance would keep it, never cut early. Whether a wall layer should use the straight-line distance instead is open (question 10).

## 4. Costs (counted, no times)

Cost word for Wet: **not known yet** (the node graph's material spec). Specular: the same until a console run says otherwise.

**COUNTED here:**
- **Video memory.**
  - A 128 x 128 ARGB4444 texture is 32,768 B. With mipmaps it is 43,696 B: the levels sum to 43,690 B, plus KallistiOS's 6-byte start for a 16-bit mipmapped texture (the same figure as the street demo's grit texture, AGENTS.md).
  - The bead and trail textures together: 87,392 B mipmapped, 65,536 B without. At 64 x 64: 10,928 B each, 21,856 B for the pair.
  - Specular alone: 0 B.
- **RAM.**
  - The sky table: 64 x 32 RGB565 = 4,096 B, never in video memory. Two colours instead: 8 B.
  - The condensation mask: 1 B a vertex.
  - The overrides: 12 B an entry, at most 8 entries (96 B), the caller's.
- **Passes.** Specular: 0 extra. Wet on Off: 0 extra. Beads: 1 extra. Full: 2 extra.
  - Each extra pass fills the wet surface's screen area once more: a wall that fills the screen is 640 x 480 = 307,200 pixels a pass.
  - Neither the fade nor the mask lowers this worst case: a wall close enough to fill the screen is inside the reach, and bare patches are still drawn quads (their alpha is 0, their fill is not).
- **Vertices.** Each pass sends the surface's strips again. A strip of cells between two rows of C columns sends 2 x C vertices, so a row inside the grid is sent twice. Each vertex is 32 B, plus a 32 B header a pass. Example, counted from the sums, not a scene: a 4 x 3 m wall, 14 cells across, so 15 columns.
  - **Plain grid at 0.3 m, no band:** 11 rows, 10 strips x 30 = 300 vertices a pass.
  - **With the band, band columns the same:** rows 0, h - 0.15 and h (h at most 0.45), then 0.6 to 3.0 m: 12 rows, 11 strips, so 330 vertices a pass (the band's 2 strips are 60 of them). Base plus two detail passes: 990 vertices, 31,680 B, plus 3 headers (96 B) to the TA. The band adds 30 vertices a pass, 90 over the three, over the plain grid.
  - **With the cheap band columns (0.6 m: 7 cells, 8 columns):** the band's 2 strips are 32 vertices, and the wall above them (rows h, then 0.6 to 3.0 m: 10 rows, 9 strips) is 270. That is 302 a pass, 906 over three passes, with the seam in section 3.
  - **A whole wall at 0.6 m** (7 cells, 8 columns) with the band: rows 0, h - 0.15, h, then 0.6 to 3.0 m by 0.6 (5 rows): 8 rows, 7 strips x 16 = 112 a pass.
  - Halving the grid spacing roughly quadruples the vertices.
- **The override lookup.** It runs once per layer call: one call per wet surface per frame, never per vertex. It reads at most 8 entries of 12 B and compares their layer index, then makes the fade once (`sh4der_distfade_make`, which sets up one ramp). The per-vertex work is the same whether the pair came from the shared pins or an override. The overrides add nothing a vertex.

**ESTIMATE (operations, no time).** Per vertex, for each frame inside the fade:
- one `shz_inv_sqrtf` for the view direction;
- `sh4der_water_reflect` and two dots for the sheen, with a five-multiply Fresnel;
- a table read by the mirrored direction (`shz_atan2f` for the column, `shz_asinf` for the row);
- per light, a half-way direction (one `shz_inv_sqrtf`), a dot, and k squarings (at most 8);
- distfade's fade (its header's estimate: two subtracts, two multiplies, an add and two compares, and one root only in the feather);
- three colour packs.

The condensation mask is load-time work only.
- **Accuracy of the arc calls.** `shz_atan2f` and `shz_asinf` are accurate on SH4ZAM 0.11 (about 1.4e-5 and 8e-6 rad). On 0.10 they are about 1e-2 and 5e-3 rad, which still serves a 64 x 32 table, whose cells are about 0.1 rad wide.
- **Scaling.** The work scales with vertices x lights. A fixed light lets the light's direction be made once; the view still moves, so the glints are worked out per frame.

**The demo prototype's own host estimates (the demo's author's), not ours and not measured:**
- With the three-row band on 0.3 m columns: 1,800 vertices in 51 strips and 59,232 B to the TA, 256 vertices more than a band of two rows. The cheap 0.6 m band columns: 1,614 vertices and 53,280 B.
- Video memory 65,536 B (87,392 B with mipmaps) for both 128 x 128 textures; the sky table 4,096 B in RAM.
- Its earlier CPU estimate was about 0.2 to 0.3 ms.
- Fill 3.07 ms a pass at worst, 6.14 ms for both passes at worst (p50 1.95 ms, p90 5.10 ms). The fill is unchanged by the mask and by the band, because the same area is filled.

Their bytes count a header each strip; ours one a pass. Compare vertex counts, not bytes. We have not counted their scene. Their video memory and sky table figures match the sums above.

## 5. With Opaque, Normal, Metallic, Specular

Wet and Specular change the base pass's colours and add translucent passes over it. The base keeps its own list.

**Order of draws for one surface:**
1. **The base** (opaque or punch-through list): Base Color x baked occlusion x vertex light x the wet darkening and the foot band; offset colour = Specular's highlight + Wet's sheen.
2. **Normal** ([normalmap](../effects/normalmap.md)): its flat level, then its grey passes and its picture pass (translucent). Wet with Normal on is left for later in the first version (question 8).
3. **Metallic's real reflection** (opt-in, [pl4nar](../effects/pl4nar.md)): one translucent layer with Fresnel as its alpha, before the wet passes, so beads sit on top of the mirror.
4. **Wet beads** (translucent, added).
5. **Wet trails** (translucent, blended), last.

**How the passes meet.** The detail passes reuse the base's vertices exactly. Two separate questions:
- **Against the base.** The base is in the opaque (or punch-through) list, so the detail passes are compared with its depth. In auto-sort the PVR forces the translucent depth compare to greater-or-equal (`demo/psm/PVR_FEATURES.md` item 1a), so a pass at the base's exact depth passes.
- **Beads against trails.** Both are translucent, at the same depth. The translucent sort is the PVR's, set per render, not KallistiOS's:
  - **Auto-sort** sorts per pixel, back to front (item 7). Nothing in the document says what happens on an exact tie.
  - **Pre-sort** draws in the order sent, with the depth compare honoured (item 7, a document fact).
  - Ledger row PVR-012 (translucent sorting on against off) is OPEN. The normal map's grey passes are additive and add the same in any order, so the torch walk says nothing about the order of a blended pass.

The bead-then-trail design needs one of two things, both DERIVED, NOT RUN:
- **(a) Pre-sort for that render.** It needs a KallistiOS from after April 2026: `pvr_set_presort_mode()` was broken before PR #1366. The sort mode must be set for the whole render, never switched per tile: the PVR notes' CORE 22 says per-tile switching can hang.
- **(b) A tiny depth step.** The trail vertices are sent a hair nearer than the bead vertices, so auto-sort, back to front, draws them after. The step must be small enough never to lift a trail in front of anything else.

Until one is shown on a console, the trails covering the beads is a design, not a result.

**Bases.** The first version is for Opaque and Punch-through (Mask) bases only. On a Translucent base, auto-sort ignores the depth compare (item 1a), so the wet passes would be sorted as equals of the base itself.

**Metallic's tint form** (a tint on the specular and a darker base) would act on the same two outputs, the base colour and the base offset colour. It is not specified here.

**The fade across the layer set.** Every layer that adds a pass reads the material's shared Fade Distance and Fade Range, or its own override:
- **Normal:** its grey passes and its picture pass.
- **Metallic's real reflection:** its translucent layer.
- **Wet:** its beads and trails, not its base colours.

The opaque base never fades. For the node graph this is a cross-layer pin pair, not a Wet pin. Specular adds no pass (it changes only the base's colours), so it may not need the pair (question 7).

## 6. Call plan (prose, no code)

**Rules for every call:**
- All maths through SH4ZAM: `shz_inv_sqrtf`, dots, the mirror through `sh4der_water_reflect`, `shz_atan2f` and `shz_asinf` for the table, `shz_floorf` for the noise, clamps; k = round(8 x (1 - Roughness)) is a subtract, a multiply and a round. Squarings for the power. No libm, no hand-rolled maths, no `shz_powf`.
- No allocation, no globals; the caller owns every buffer.
- No draw opens a list or a scene, and none waits. XMTRX is neither loaded nor read.
- Names below are proposals.

**Specular**
- **A pure node:** `sh4der_spec_power`: Roughness in, k out, a whole number from 0 to 8 (`out: return int "Power"`; the highlight is (N.H) to 2^k). Usable any time.
- **The frame work:** `sh4der_spec_shade`, stage frame, no list (it sends nothing).
  - Runtime args: the vertex positions, unit normals, optional per-vertex roughness bytes, the eye, the lights, the grid spacing, and the offset-colour output array.
  - Pins: `specular float "Specular" min=0 max=1`, `roughness float "Roughness" min=0 max=1`.
  - It adds the broad highlight into the base offset colours, each vertex's k capped by the grid at its distance (the three-cells rule).

**Wet, at load**
- `sh4der_wet_init` (a record and a seed), and `sh4der_wet_setup`, Dreamcast only, which makes the bead and trail textures from a hash.
- `sh4der_wet_surface`, once per planar face. It takes:
  - its corner, its across and down axes in metres, and its size;
  - the grid spacing and Droplet Scale;
  - the band's Foot Height Low and High, Foot Variation Scale, Foot Softness and Foot Columns;
  - Bead Mask Scale and Bead Mask Threshold.

  It gives back the band's strips and vertices, the wall's strips and vertices, and the totals, so the caller can size its buffers. It fills the band's heights (one a column), each vertex's foot weight, and the condensation mask, one byte a vertex each.
- The reflection source: `sh4der_wet_sky_table` (a baked 64 x 32 table the caller has loaded) or `sh4der_wet_sky_colours` (horizon, zenith).

**The sky table tool (planned, `tools/`, not built).** A host tool, standard library only, with `--self-test`. It reads a sky picture and writes the table. The node graph's build runs it on the level's sky picture and keeps the output out of the repository. The library owns the format:
- 64 columns by 32 rows, one RGB565 colour (2 bytes, little-endian) each, row by row from the top: 4,096 B with no header.
- A column is a compass direction: column 0 looks along +z, and the columns go round toward +x, 360 degrees over the 64 columns.
- A row is a height: row 0 straight up, row 31 at the horizon. A mirrored direction below the horizon reads row 31.

**Wet, each frame: `sh4der_wet_shade`**, stage frame, no list.
- **One call per wet surface**; a batch comes later only if measured and needed.
- It fills the outputs of section 2 for that surface: wet base colours (with the foot band), base offset colours, bead and trail vertices, and a fade byte a vertex. It calls the Specular maths for the bead glint.
- Runtime args: the surface, the base colours, the eye, the lights, the time, the output arrays, and the overrides with their count.
- Pins: Scroll X and Y (m/s), Specular Strength, Reflection Strength, Light Vector, Foot Wetness Bottom and Top, Foot Tone, Foot Sheen Tint, Foot Flash Cut, and the shared fade pair:
  - `float "Fade Distance" min=0 default=45 unit=m` (0: no fade);
  - `float "Fade Range" min=0 default=10 unit=m`.
- The fade sits on this call because it writes the vertex alpha. Once a call it picks Wet's pair (its override entry, or the shared pair) and makes the fade with `sh4der_distfade_make` at the eye. It skips the glint and sky work of the detail passes for a vertex whose fade is 0.

**The fade overrides in C.**
- **The entry.** `sh4der_layer_fade_t` holds three fields in this order: `layer` (int32_t, the layer's index), `distance` (float, metres; 0: that layer never fades) and `feather` (float, metres). 12 bytes, 4-byte aligned.
- **The layer indices** are the library's: an enum, `SH4DER_LAYER_NORMAL` 0, `SH4DER_LAYER_REFLECT` 1 (Metallic's reflection), `SH4DER_LAYER_WET` 2. The node graph maps its layer names to them.
- **The array** is passed as `const sh4der_layer_fade_t *overrides` and `int count`. At most `SH4DER_LAYER_FADE_MAX` entries, proposed 8 (96 B). A null array or a count of 0 or less means "no overrides".
- **Bad entries.**
  - Each entry past the maximum is ignored and counted.
  - An entry whose layer is not one of the library's indices is ignored and counted.
  - Of two entries for one layer, the first is used and each later one is ignored and counted.
  - An entry whose distance is below 0 or not a number is ignored and counted.
  - A feather below 0 or not a number is taken as 0 (a hard edge); one above the distance is taken as the distance (as distfade does).
- **What the call returns.** A small helper, `sh4der_layer_fade_pick` (C only), takes the array, the count, the layer and the shared pair. It gives the pair that layer uses, and returns the number of entries it ignored. Each layer's shade call uses it and keeps that number in its record for the runtime's log; the frame still draws.
- **The lookup** runs once per layer call, never per vertex (section 4).

**Wet, the draw: `sh4der_wet_draw`**, stage frame, list TR, one call per wet surface.
- It sends the bead pass, then the trail pass, through a send sink like the emitters'. It sends only the cells that `sh4der_distfade_quad` keeps.
- Its pins: Passes (`choice: FULL / BEADS / OFF`), then the weight last.
- **The weight's label is "Wetness".** The node graph's rule is about position: the last pin is the weight, and its label is the node's own words. Its line: `arg: wetness float "Wetness" min=0 max=1 default=1`. 0 sends nothing.
- `tools/check_nodes.py` still compares the label ("Weight") today. Relaxing that to the position is part of the tool change after approval.

**The same fade on other layers.** Normal's and Metallic's layer calls take the shared pair and the overrides on the call that writes their vertex alpha, with the same labels, units, defaults and rules.

**Proposed block syntax.** `tools/check_nodes.py` is not changed until this spec is approved.
- **An optional vec3 with a runtime value.** Two new options on an arg line: `optional`, and `runtime=NAME`, the value the runtime supplies when the pin is not wired; a wired pin overrides it. Example: `arg: light vec3 "Light Vector" optional runtime=sun`. The checker would verify:
  - `optional` and `runtime=` come together;
  - only on a `vec3` arg;
  - the name is one the runtime knows (`sun` in the first version, a list held in the script and the format text);
  - no `default=`, `min=` or `max=` on the same line;
  - the C parameter is a `shz_vec3_t` by value;
  - a self-test case for each refusal.
- **An array of entries.** A new arg type `array`, with the entry's layout named in the block, and the count as the arg right after it. Example:
  - `arg: overrides array "Layer overrides" fields=layer:int,distance:float,feather:float count=override_count`
  - `arg: override_count runtime`

  The block format has no array type today (`TYPES` in `tools/check_nodes.py`). The node graph has array pins but no struct type, so this array is filled by the build from the Properties table, never wired. The checker would verify:
  - `fields=` and `count=` are both present, and no `min=`, `max=`, `default=` or `unit=`;
  - each field is `name:int` or `name:float`;
  - the C parameter is a const pointer to a struct declared in a header with exactly those fields, in that order, an int type for `int` and `float` for `float`;
  - `count=` names the very next arg, which is a runtime arg whose C parameter is an int type by value;
  - a self-test case for each refusal.

  Today the checker treats a pointer parameter as an out, so the `array` arg type must be exempted from that rule explicitly when the checker changes.

## 7. Open questions

**For the owner**
1. **Trails covering beads.** Is "beads, then trails that cover them" the look you want from the condensation picture? Or should beads show through the trails, as in the prototype?
2. **Glint sharpness.** The beads' default would be k = 5 (power 32), the nearest power of two to the prototype's 40. Keep it, or judge it on screen?
3. **Light.** Point lights for the glints. Their positions are fixed at build ([static lights](static-lights.md)); the glints still follow the view, so they are worked out every frame. Is a light that moves wanted on a wet wall?
4. **Floors.** Rain on a floor (beads only, no trails), or walls only in the first version?
5. **A near-side fade.** Does "fade in and out" also mean a fade-in near the eye, so the detail passes are thin right in front of the camera? This draft has no near pin.
6. **The flash cut.** Does Foot Flash Cut 0.6 mean the band keeps 40 % of a point light's highlight (as written here), or keeps 60 %?

**For the node graph**

7. **The fade on Specular.** Specular changes only the base pass's colours and adds no pass, so the fade would save no fill there; it could only stop the highlight's per-vertex work far away. Does Specular read the fade pair, or is the pair only for layers that add a pass?

**For the library**

8. **Wet with Normal on.** The normal map's picture pass multiplies the screen, so a sheen in the base offset colour would be dimmed by it. A shine added after the picture pass would be correct (DERIVED, NOT RUN). The first version leaves Wet with Normal for later: is that the call?
9. **Beads and trails at one depth.** Pre-sort for the render, or the tiny depth step (section 5)? Either needs a console row; PVR-012 is still OPEN.
10. **Ground or straight-line distance.** distfade measures from the eye along the ground. Is that right for a wall layer, or should walls use the straight-line distance (its own form in distfade)?
11. **Square mipmaps.** The citation from the PowerVR document's texture control word is still to add before the line can be marked FACT.
12. **Maturity.** Neither layer gets a row on the [maturity](../status/maturity.md) page until code exists.

Decided by the node graph's material spec and folded in above:
- the "Wetness" label on the weight pin (section 6);
- the optional Light Vector with `runtime=sun` (section 6);
- the sky table baked by a library tool (section 6);
- one call per wet surface (section 6);
- the fade overrides as a Properties table passed as a const array and a count (sections 1 and 6).

Answered from the library's own documents:
- Wet on a Translucent base: not in the first version (section 5).

## Related

- [Puddles [puddle]](../effects/puddle.md): wet ground from the rain's emitter, a world effect, not a surface layer.
- [Normal map [normalmap]](../effects/normalmap.md), [Planar reflection [pl4nar]](../effects/pl4nar.md), [Packed normals and vertex light [normal]](../effects/normal-light.md), [Static lights](static-lights.md).
