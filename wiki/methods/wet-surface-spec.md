---
title: "Wet surface and specular layers: a spec by inputs and outputs"
tags: [method, material, wet, specular]
updated: 2026-12-06
sources: [include/sh4der_water.h, include/sh4der_distfade.h, include/sh4der_ramp.h, include/sh4der_pl4nar.h, include/sh4der_fxbase.h, include/sh4der_dofmip.h, demo/psm/PVR_FEATURES.md, wiki/effects/normal-light.md, wiki/effects/normalmap.md, wiki/effects/pl4nar.md, wiki/effects/puddle.md]
---
# Wet surface and specular layers: a spec by inputs and outputs

**What you will learn:** what a wet wall takes in, what it hands back each frame, and how the wet look is made from the few tools of the PVR (the Dreamcast's graphics chip): a texture, a vertex colour, an offset colour and an extra pass.
**For:** anyone building a material layer for walls, and the people who review it.

This page is the plan for two material layers, Wet and Specular. The library has no code for them yet, so the call names below are proposals. A wet wall is a darker, richer version of the dry wall, with a soft shine that moves as you walk past. It is covered in tiny water beads that catch the light, with bare patches where no condensation formed. Here and there a few beads have joined and run down, leaving short trails, and the foot of the wall is wetter still.

The Dreamcast cannot run a program for every pixel, so each part is made from something it can do:

- The darkening, the shine and the wet foot go into the colours at the wall's corners.
- The beads are one extra see-through picture over the wall.
- The trails are a second one.

Nothing is a real reflection. The shine is a colour looked up from a small sky table, not a second drawing of the world.

## What it looks like

- **Rain on dark glazed tile:** beads over the whole surface, a dark glossy sheen, the skyline faint in the gloss.
- **Condensation on a glossy painted wall:** very fine, dense beads; a few clusters where beads joined and ran, as lighter streaks with a dark wet tail, wider and fainter lower down; the wet paint darker and more saturated than dry, with a soft broad sheen.

Beads come first and trails second. The surface reads as covered in beads with bare patches, and trails are a smaller part. A look made only of streaks reads as a rain overlay, so trails are never the main layer.

## Two layers

- **Specular** is the shared maths: a highlight on the base colours. It adds no pass.
- **Wet** calls Specular for the glint on its beads, and adds the sheen, the foot band, the bead pass and the trail pass.

The vertex light page says that specular and Fresnel shine (Fresnel: a surface looks shinier at a glancing angle) are not built yet ([normal-light.md](../effects/normal-light.md)). No function in SH4ZAM (the maths library this project uses; see the [glossary](../glossary.md)) does specular or Fresnel.

## What goes in

Each row below is a pin: one input that the program calling the layer sets. That program is the runtime on this page.

How often a value can change: **at load** (once, when the surface is made), **per frame**, or **per vertex**.

### Wet

| Pin | Type | When | What it does |
|---|---|---|---|
| **Wetness** | float, 0 to 1 | per frame | How wet the surface is. 0 draws nothing extra. It is the drawing call's weight: a number from 0 to 1 that scales the whole layer. |
| **Scroll X**, **Scroll Y** | floats, metres a second | per frame | How fast the beads slide along the surface's across and down directions. Trails scroll at their own, slower rate. |
| **Droplet Scale** | float, metres | at load | One repeat of the bead texture on the surface. |
| **Specular Strength** | float, 0 to 1 | per frame | How bright the glints on the beads are. |
| **Reflection Strength** | float, 0 to 1 | per frame | How strong the sky sheen is. |
| **Light Vector** | vec3, toward the light | at load | Optional. If you do not connect this input, the runtime gives the scene's sun. Lights are fixed at build time ([static lights](static-lights.md)). |
| **Bead Mask Scale** | float, metres | at load | The size of the condensation patches. |
| **Bead Mask Threshold** | float, 0 to 1 | at load | How much is bare: higher leaves more bare patches. |
| **Foot Height Low**, **Foot Height High** | floats, metres | at load | The wet band at the wall's foot reaches a height between these, varying along the wall. A High of 0 means no band. |
| **Foot Variation Scale** | float, metres | at load | How quickly the band's height changes along the wall. |
| **Foot Softness** | float, metres | at load | How tall the band's soft top is. |
| **Foot Columns** | float, metres | at load | The spacing of the band's vertex columns. |
| **Foot Wetness Bottom**, **Foot Wetness Top** | floats | per frame | How much wetter than the wall the band is, as a multiple of the wall's darkening, at the ground and at the bottom of the soft top. |
| **Foot Tone** | float, 0 to 1 | per frame | The band's diffuse colour as a share of the wall's. |
| **Foot Sheen Tint** | colour | per frame | The sheen's tint in the band, a cool tone. |
| **Foot Flash Cut** | float, 0 to 1 | per frame | How much of the point lights' highlight and glint the band loses. |
| **Base Color** | colour | per vertex | The surface's own colour after its lighting and baked occlusion: the dry colour the wet look darkens. |
| **Eye** | vec3, metres | per frame | Where the camera is. Supplied by the runtime. |
| **Reflection source** | choice | at load | **Sky table** (64 x 32 colours in RAM, no video memory) or **Two colours** (horizon and zenith). Never a render target. |
| **Grid** | float, metres | at load | The spacing of the vertex grid. The sheen, glints and masks are worked out at each corner and blended across each cell by the PVR, so a finer grid gives smoother light and costs more vertices. |
| **Passes** | choice | per frame | **Full** (beads and trails), **Beads**, or **Off** (darkening, sheen and foot only, no extra pass). |
| **Lights** | list, up to 4 | at load | Point lights (position, colour, reach) for the glints. |

### The distance fade

Detail passes fade out with distance from the eye, so far walls cost no extra fill.

| Pin | Type | What it does |
|---|---|---|
| **Fade Distance** | float, metres | The distance at which a layer's detail passes are gone. **0 means no fade.** |
| **Fade Range** | float, metres | The feather: full strength out to Fade Distance less Fade Range, nothing at Fade Distance. |
| **Layer overrides** | a table | A row per layer that needs its own fade: the layer, its Fade Distance (0: that layer never fades) and its Fade Range. A layer with no row uses the shared pair. |

- One shared pair serves every layer that adds a pass (Normal, the mirror reflection from the planar reflection effect ([pl4nar](../effects/pl4nar.md)), Wet). The base, the first solid drawing of the surface, ignores it.
- Only the detail passes fade. In Wet that is the bead pass and the trail pass. The darkening, the sheen and the foot band live in the base pass's colours and do not fade, so a far wall still looks wet.
- A small scene sets its own smaller Fade Distance.
- The fade is the library's `include/sh4der_distfade.h`: it is measured from the eye along the ground. That header calls the Fade Distance the reach, and the Fade Range the feather. A reach not above 0 turns the fade off, and a feather below 0 is taken as 0. It gives the fade at a point and whether a cell keeps anything (`sh4der_distfade_quad`).

### Specular

| Pin | Type | What it does |
|---|---|---|
| **Specular** | float, 0 to 1 | How bright the highlight is. |
| **Roughness** | float, 0 to 1 | How wide and soft it is: 0 a small sharp spot, 1 a wide soft glow. May be given per vertex (one byte per vertex, set at load). |
| Base Color, Eye, Lights, Grid | | As in Wet. |

**The roughness power.** The highlight is (N.H) raised to a power. N is the surface direction and H the half-way direction between light and eye. N.H, the dot product of N and H (1 when they point the same way), is how closely the surface faces the half-way direction.

- The power is a power of two, 2^k, with **k = round(8 x (1 - Roughness))**, from 0 to 8. The highlight is (N.H) squared k times, so error does not grow with the power.
- SH4ZAM's `shz_powf` is not used: its error grows with the power and is large near N.H = 1. `include/sh4der_dofmip.h` says the same: SH4ZAM's power call is coarse near 1, so that header does not use it.
- **The grid caps k.** The PVR blends colour linearly between vertices, so a highlight narrower than about three grid cells flickers or vanishes as the camera moves. The call caps each vertex's k from the grid and the vertex's distance, so a sharp highlight on a coarse wall softens instead of flickering.

## What comes out

The layers draw nothing themselves. They fill the arrays that the runtime draws from:

| Output | Per | Where it goes |
|---|---|---|
| **Wet base colour** | vertex | The base pass's vertex colour: Base Color darkened and made richer by Wetness. In the foot band, darker and leaning to Foot Tone. |
| **Base offset colour** | vertex | The colour the PVR adds after the texture: the sky sheen (Fresnel x sky colour x Reflection Strength x Wetness) plus Specular's broad highlight. The base header (the settings block the PVR reads for each polygon in the base) needs the offset colour switched on. |
| **Bead pass vertices** | vertex | Position as the base, the bead texture's place (surface metres / Droplet Scale plus scroll), the mirrored sky as vertex colour with an alpha of Wetness x condensation mask x fade, and the glint as offset colour. |
| **Trail pass vertices** | vertex | Position as the base, the trail texture's place, the wet base colour with its sheen as vertex colour, and an alpha of Wetness x fade. |
| **Scroll offsets** | frame | The two textures' offsets, a pure function of time, wrapped to 0..1. |

## What it draws

The list column says which list each part is drawn in. The PVR draws polygons in lists (see the [glossary](../glossary.md)): the opaque list for solid polygons, and the translucent list for see-through ones. "The base's own" means the list the base pass uses (opaque or punch-through).

| Part | PVR means | List |
|---|---|---|
| Wet darkening | vertex colour of the base pass; no extra pass | the base's own |
| Foot band | vertex and offset colour on three rows of vertices; no texture | the base's own |
| Sky sheen | offset colour of the base pass | the base's own |
| Fine beads | one extra pass: the bead texture, scrolled; blend source alpha x one | translucent |
| Run trails | a second extra pass: a mostly empty trail texture along the down direction, scrolled more slowly; blend source alpha x inverse source alpha | translucent |
| Glints | the bead pass's offset colour, gated by the bead texture's alpha | translucent |

- **The sky sheen:** each vertex's view direction is mirrored about the surface with `sh4der_water_reflect(n, view, r)`; the mirrored direction looks up the reflection source; the strength is Fresnel, Schlick's form as `sh4der_water_fresnel` makes it.
- **The bead texture** is made at setup from an integer hash, no art: one 128 x 128 ARGB4444 mipmapped tile that repeats with no seam. Each bead is a small disc whose alpha grows with its size, so glints show on large beads and hardly on small ones.
- **The condensation mask** is value noise in world metres at each grid vertex, turned into a ramp above Bead Mask Threshold. It multiplies the bead pass's alpha, so patches are bare. It is made once at load, as one byte per vertex. A patch smaller than about two grid cells cannot show, so Bead Mask Scale should be a few times the Grid.
- **The foot band** is made in vertex rows of its own, not a texture. Each column gets a wandering height from value noise along the wall; three rows a column (the ground, the top less Foot Softness, the top) carry foot weights 1, 1 and 0. A foot weight is how much of the band that row keeps, from 1 (solid) to 0 (empty), so the band is solid then fades. Detail passes reuse every vertex, so beads also fall on the band. Keep the band's columns equal to the wall's grid; a coarser band leaves a T-junction that can show a seam.
- **Why trails are drawn after beads:** beads and trails scroll at different speeds, so they cannot share coordinates. Draw order does it: beads first, then trails carrying the clean wet colour, so a solid trail paints the wet wall back over the beads. This needs the trail pass drawn after the bead pass at the same depth: either set pre-sort for that whole render (drawing translucent polygons in the order you sent them; see the [glossary](../glossary.md)), never switching it per tile (the chip notes in `demo/psm/PVR_FEATURES.md` say that switching the sort mode from one tile to the next can hang the chip), or send the trail vertices a hair nearer than the bead vertices.
- **Floors:** a face that looks up has no "down", so its trails are off and only beads draw.
- **Faces:** planar faces only, as the Normal layer.
- **Bases:** Opaque and Punch-through bases only. A base is the list that a surface is drawn in (see the [glossary](../glossary.md)). On a Translucent base the PVR ignores the depth compare, which is the test that decides whether a new pixel is in front of what is already drawn.

## Order of draws for one surface

1. The base (opaque or punch-through): Base Color x occlusion x vertex light x wet darkening and foot band; offset colour = Specular's highlight plus Wet's sheen.
2. Normal ([normalmap](../effects/normalmap.md)), if used. Wet with Normal on is not in the first version.
3. The mirror reflection from the planar reflection effect ([pl4nar](../effects/pl4nar.md)), if used, before the wet passes.
4. Wet beads (translucent, added).
5. Wet trails (translucent, blended), last.

## Call plan

Every call uses SH4ZAM for its maths (`shz_inv_sqrtf`, dots, `shz_atan2f` and `shz_asinf` for the table, `shz_floorf` for the noise), no allocation, no globals, the caller owns every buffer. No draw starts a list (a batch of polygons sent to the PVR) or a scene (one frame of drawing), and none waits for the PVR. Names are proposals.

- **Specular:** `sh4der_spec_power` (Roughness in, k out; it only computes a value and changes nothing else) and `sh4der_spec_shade` (frame work, sends nothing; adds the broad highlight into the base offset colours, k capped by the grid).
- **Wet at load:** `sh4der_wet_init`, `sh4der_wet_setup` (Dreamcast only, makes the textures from a hash), `sh4der_wet_surface` (once per planar face: builds the band and wall strips, gives their totals so the caller can size buffers, fills heights, foot weights and the mask), and the sky source `sh4der_wet_sky_table` or `sh4der_wet_sky_colours`.
- **Sky table:** a host tool will read a sky picture and write 64 columns by 32 rows of RGB565, no header. A column is a compass direction (column 0 along +z, turning toward +x); row 0 is straight up, row 31 the horizon.
- **Wet each frame:** `sh4der_wet_shade`, one call per wet surface, fills the outputs above, plus one fade byte per vertex.
- **Wet draw:** `sh4der_wet_draw`, one call per wet surface; sends the bead pass then the trail pass, only the cells `sh4der_distfade_quad` keeps. Its Passes choice comes before the weight, labelled "Wetness"; 0 sends nothing.
- **Fade overrides:** `sh4der_layer_fade_t` holds `layer` (int32_t), `distance` (float) and `feather` (float), passed as a const array and a count. A null array or a count of 0 means none. `sh4der_layer_fade_pick` gives the pair a layer uses and returns how many entries it ignored (a layer index it does not know, a repeat for one layer, a bad distance, or one past the array's limit).

## Pitfalls

- A highlight too sharp for the grid flickers: raise Roughness or use a finer Grid.
- Bare patches smaller than two grid cells do not show.
- Trails that show beads through them mean the draw order or depth step is wrong.

## Related

- [Puddles [puddle]](../effects/puddle.md): wet ground from the rain's emitter, a world effect, not a surface layer.
- [Normal map [normalmap]](../effects/normalmap.md), [Planar reflection [pl4nar]](../effects/pl4nar.md), [Packed normals and vertex light [normal]](../effects/normal-light.md), [Static lights](static-lights.md).
- How far each part has been proven is on the [maturity page](../status/maturity.md).
