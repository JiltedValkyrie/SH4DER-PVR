---
title: Depth fog and glow ideas
tags: [research, pvr, fog, depth]
updated: 2026-12-06
sources: [wiki/hardware/ledger-pvr.md, demo/psm/PVR_FEATURES.md, demo/psm/compare/NOTES.md, public sources listed under Sources]
---
# Depth fog and glow ideas

**What you will learn:** which fog and light effects from film and television depend on how far away things are, what the PVR's own table fog already gives you for free, and whether fog could fill the space between the depth bands of Full compare chain [c4] more cheaply than the shadow mask does.
**For:** the owner, and anyone planning atmosphere for a Dreamcast scene. Research, not a recipe.

**Status: research ideas only.** Nothing here has been built or run. Every mapping onto the PVR (the graphics chip) is **ESTIMATE** or **OPEN**. The costs are built from MEASURED rows in the hardware ledger, but no idea is measured itself. The [status legend](../STRUCTURE.md#status-legend) explains these words.

## What the PVR already does: table fog

Before building anything, know what you get for free.

- The PVR fogs **each pixel by that pixel's own depth**, stored as 1/w (the reciprocal of its distance). It looks the depth up in a table of 128 entries, with 16 entries for each doubling of distance (each octave), starting at the far end. Then it blends the pixel toward one fog colour (PVR-049; `PVR_FEATURES.md:54`; Sega §3.4.8.1).
- The table can hold any curve: linear, exponential, exponential-squared, or one drawn by hand. The SH-4 (the main processor) only does work when the table changes.
- Fog is switched on or off for each polygon.
- **What it cannot do:**
  - It has one fog colour only, so you cannot fade the colour channels at different rates.
  - It has no height term. It works from the distance to the camera alone.
  - It does not shadow the fog. The air is lit evenly everywhere.
  - It cannot remove colour (desaturate). It can only blend toward its own colour.
- We had read the top fog code one step too low (errata K5). Keep a copy of the table in RAM, because the table cannot be read back from the chip (errata E10).

This library already bends the table in two places. `sh4der_look.h` adds glare to it, and `sh4der_torch.h` bends it to black to set how far a torch reaches.

## Film and TV effects that use depth

Each row says what the effect looks like, what causes it, how it depends on distance, the cheapest way to get it on the PVR, and which part of this library already does something close.

| # | Effect | What it looks like | Cause | How it depends on depth | Cheapest PVR route | Already in the library | Status |
|---|---|---|---|---|---|---|---|
| F1 | Aerial perspective | Far things paler and lower in contrast, pulled toward the sky colour | Light scattered by air and haze adds a veil between eye and object | Roughly exponential in distance | **Table fog**, with the curve 1 − exp(−k·d) and the fog colour set to the horizon colour | The PVR's own fog table | ESTIMATE: free |
| F2 | Depth-graded colour | Blue distance, warm foreground | Aerial perspective, used as a colour grade | Rises steadily with depth | Table fog toward a cool colour, plus a warm grade layer over the near scene | `sh4der_look.h` (grade layers) | ESTIMATE |
| F3 | Light shafts (god rays) | Beams through gaps in cloud, trees or a door | Lit air scatters light toward the eye; shadowed air does not | Not a fade with distance: it is a volume of shadowed air | Radial copies of a bright mask, scaled about the sun's point on the screen | `sh4der_glow.h` (god rays as scaled copies), `sh4der_shafts.h` (the dark version) | ESTIMATE; console cost OPEN |
| F4 | Volumetric spotlight in haze | A visible cone of light in the air | Haze droplets scatter the beam toward the eye | Added up along the view ray inside the beam | An additive cone mesh whose vertex alpha falls off across and along the cone, plus a soft fade where it meets geometry (depth-shading idea D1) | `sh4der_pool.h` (the beam's pool of light on the ground) | ESTIMATE |
| F5 | Haze glow round lamps | A soft halo round a lamp in fog or rain | Droplets scatter light strongly forward | Mostly set by the angle from the lamp; grows with fog density | Camera-facing halo quads, brighter where the fog table's density at that depth is higher | `sh4der_bloom.h` (ring glows), `sh4der_spark.h` (halo quads) | ESTIMATE |
| F6 | Underwater absorption | Red drains first, and the far scene goes blue-green | Each wavelength is absorbed and scattered at its own rate (Beer–Lambert) | Exponential, with a different rate for each colour channel | Table fog toward blue-green for the distance, plus a tint on the SH-4 for each vertex, by path length, for the loss in each channel | `sh4der_sss.h` (absorption by path length for each channel, per vertex) | ESTIMATE |
| F7 | Dust in a beam | Specks glitter only inside the beam | Particles scatter the beam toward the eye | Only inside the lit beam | Specks drawn only where the SH-4 finds them inside the cone | `sh4der_motes.h` (specks with no stored state) | ESTIMATE |
| F8 | Bloom by depth | Bright sources bleed, more when out of focus | Lens spread and diffusion; out-of-focus blur grows away from the focal plane | Our own inference only; no source found | Glow, with its strength taken from a depth window (depth-shading idea D5) | `sh4der_glow.h`, `sh4der_focus.h` | OPEN (no source) |
| F9 | Height fog, ground mist | Fog pools in low ground and is clear above, with a flat top | Haze density falls with height | Density about exp(−h/H) | Fog worked out on the SH-4 for each vertex by height, or mist sheets; the table has no height term | `sh4der_mist.h` (fog with a shape) | ESTIMATE |
| F10 | Smoke layers indoors | Layers of haze lit by windows | A field of smoke density, visible only when lit from behind | Not a fade with distance | Mist sheets, lit only on the window side | `sh4der_mist.h` | ESTIMATE |
| F11 | Rain curtains by distance | Far rain is a grey veil, near rain is streaks | Many small drops blur into a veil | Our own inference only | Streak quads that fade with distance, plus table fog | `sh4der_spark.h` (streaks) | OPEN (no source) |
| F12 | Heat haze | Shimmer over hot ground | Refraction by hot air, not scattering | Set more by heat than by depth | The frame drawn through a wobbling mesh | `sh4der_warp.h` (heat haze column) | ESTIMATE |

Cinematography advice worth keeping:

- Light beams show up only when they are backlit, with the light behind them and shining toward the camera. Aim them toward the lens, but not into it.
- Too much haze looks like a grey blob.

For the PVR, that means a light shaft or a lit haze layer only pays off when the light is in front of the camera.

## Two questions from the owner

Both questions are about Full compare chain [c4], our shadow method that uses the PVR's bump unit. It cuts the ground and walls into bands of equal depth measured from the light, and compares each pixel against the light's depth map to make a mask: one bit per pixel, lit or shadowed (PVR-028). The [bump compare chain page](../shadows/bump-compare-chain.md) describes it.

### (a) Could the space between the depth bands be filled with fog instead of a shadow mask?

First, what the bands are. They lie **on the receiving surfaces** (ground and walls), cut along lines of equal depth **from the light**. They are not slices of air. So "fog between the bands" can mean two different things.

**(a1) Fog on the surfaces, steered by the mask. ESTIMATE: yes.**

- Keep the mask from Full compare chain (lit or shadowed, one bit per pixel, PVR-028).
- In the screen layer, add a haze colour where the bit says "lit", instead of black where it says "shadowed".
- Sunlit ground then glows with haze, and shadowed ground stays clear.
- It is the same layer Full compare chain already draws, with another colour and another blend.
- It colours the surfaces, not the air between them and the camera. So it gives a sunny haze, not visible light shafts.

**(a2) Fog in the air, as light shafts. ESTIMATE: possible in principle; OPEN.**

- Draw K camera-facing slices through the view volume, the way `sh4der_mist.h` draws its sheets.
- Treat each slice as a surface that receives the mask, as Full compare chain does for the ground. Cut it into bands of equal depth from the light, and compare it against the light's depth map with the bump unit.
- Where a slice is lit, it adds a little haze. Where it is shadowed, it adds nothing.
- Summed over all the slices, the air is lit where the sun reaches it and dark inside the shadow volumes. That is a sliced version of volumetric shadowed fog.
- The risks:
  - The slices face the camera, but their depth **from the light** varies across each one. So each slice needs bands, and the vertices that go with them. Full compare chain needed 1,288 to 2,192 vertices for its receivers (PVR-090, PVR-091).
  - The bump unit counts depth in a cycle of 256 codes, which limits the depth range.
  - With too few slices, you see steps.

**A test for both:** a variant of Full compare chain.

- For (a1), switch the screen layer's colour and blend to an additive haze.
- For (a2), add K = 4 and then K = 8 slices as receivers in the mask pass.
- Photograph the picture, and read each pass's time with `pvr_get_stats` (the KallistiOS call that reports the PVR's timings).

### (b) Would that fill be cheaper than the mask pass?

**Measured numbers to build on** (one console, 2026-11-25):

| What | Time | Ledger |
|---|---|---|
| Full compare chain mask pass, bands 2 wide, 1,288 vertices | 6,137 us | PVR-090 |
| Full compare chain mask pass, bands 1 wide, 2,192 vertices | 10,171 us | PVR-091 |
| Full compare chain mask pass, bands 4 wide, 692 vertices | 5,015 us | PVR-100 |
| Mask pass: the whole tile list against the list cut down to its 80 tiles | 6,130 vs 3,760 us | PVR-092 |
| Map pass: the whole tile list against the list cut down to its 20 tiles | 3,312 vs 375 us | PVR-092 |
| Full-screen translucent layer, 640 × 480 | about 3,112 us | PVR-002 |
| Full-screen translucent layer, 320 × 240 target | about 771 us, on a floor of about 3.2 ms a pass | PVR-004 |

**Answers (ESTIMATE):**

- **(a1) does not replace the mask. It reuses it.** It costs no more than the screen layer Full compare chain already draws: it is a recolour, not a new pass. Fog this way is free only because the mask has already been paid for.
- **(a2) is not cheaper than the mask. It adds to it.**
  - At 320 × 240, each slice costs at least one translucent layer, about 0.77 ms (PVR-004). Eight slices add about 6.2 ms of fill.
  - The slices also add the vertices for their bands.
  - That puts eight slices at about the cost of one more mask pass (4.8 to 10.2 ms; PVR-090, PVR-091, PVR-100, PVR-101).
  - Cutting the tile list (PVR-092, PVR-093) lowers the fixed cost of a pass, but not the fill cost of each slice.
- **If light shafts are the goal and exact shadows are not**, the radial-copy method (F3, already in `sh4der_glow.h`) needs no mask and no depth. Try it and time it before trying (a2).

**Tests that would settle (b):**

1. Time the god rays of `sh4der_glow.h` on a console. That is the baseline.
2. Run the (a2) variant of Full compare chain with K = 4 and with K = 8.
3. Compare the PVR render times from `pvr_get_stats`, at the same camera view as PVR-090.

## Sources

Read for the facts and explained in our own words; nothing is copied. F means fetched and read in full; S means seen in search results only.

- Sean O'Neil, "Accurate Atmospheric Scattering", *GPU Gems 2*, ch. 16, NVIDIA, 2005 (F).
- Eric Bruneton, Fabrice Neyret, "Precomputed Atmospheric Scattering", *Computer Graphics Forum* 27(4), 2008 (S).
- Kenny Mitchell, "Volumetric Light Scattering as a Post-Process", *GPU Gems 3*, ch. 13, NVIDIA, 2007 (F). It describes the radial method. The method fails when the light is off screen, and it can show far shafts in front of near objects.
- Tobias Jendersie, Eugene d'Eon, "An Approximate Mie Scattering Function for Fog and Cloud Rendering", SIGGRAPH 2023 Talks, NVIDIA Research (F).
- Monzon et al., "Real-Time Underwater Spectral Rendering", 2024 (S).
- Naty Hoffman, Arcot J. Preetham, "Real-Time Light-Atmosphere Interactions for Outdoor Scenes", in *Graphics Programming Methods*, Charles River Media, 2003, pp. 337-352 (S).

Two widely cited sources on volumetric fog name a commercial engine or studio. Under the wiki's rule against engine names they are not listed here; the lead has them.

## Related

- [Depth shading ideas](depth-shading-ideas.md)
- [Bump compare chain](../shadows/bump-compare-chain.md)
- [PVR ledger](../hardware/ledger-pvr.md)
- [Open questions](../open-questions.md), T1 and T3
