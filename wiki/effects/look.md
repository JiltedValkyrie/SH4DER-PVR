---
title: Exposure and grade [look]
tags: [effect, look, post]
updated: 2026-12-06
sources: [include/sh4der_look.h, README.md "The look effect", README.md "Look tuning", README.md "Recommended settings"]
---
# Exposure and grade [look]

**What you will learn:** how to make the picture adjust its brightness like an eye, how to grade its colours over the whole screen, and how to add fog glare near a bright light.

**For:** a programmer who wants automatic exposure and a colour grade over the whole screen on the PVR.

> **In plain words.** The eye makes the picture brighter in a dark place and dimmer in a bright one, the way your own eyes adjust when you walk out into sunshine. It adjusts quickly when the scene gets brighter and slowly when it gets darker. The grade is a straight-line change to each colour, so the whole picture takes one mood. Glare makes fog glow near a bright light. It reads a few samples of the picture from the [frame read](frame.md), then draws a few full-screen layers over the picture.

## What it looks like

- **Exposure:** a scene that swings from a dark corridor to daylight does not stay blown out for long. The picture darkens after a moment in the bright, and opens up in the dark.
- **Grade:** the whole picture takes a tint or a lift. Examples are a day and night tint, an underwater blue, a fade to black or white, a red flash when hurt, or a sepia flashback.
- **Glare:** fog near a bright light glows white and thickens where it already is.

## How to add it

The library is maths, in one header. The client reads the picture, works out the gain, and draws the layers.

**At load:**

1. Call `sh4der_look_bins(&bins);` (with `sh4der_look_bins_t bins;`). It fills the table of logs for the luma bins, once.

2. Call `sh4der_look_params_default(&p);` (with `sh4der_look_params_t p;`). It fills the eye's values with the `SH4DER_LOOK_*` settings. To make the eye gentler, scale them as the recommended settings below say.

3. Declare `sh4der_look_eye_t eye;` and call `sh4der_look_eye_reset(&eye);`. Call the reset again when the player moves to a new place: the next step then adapts at once.

**Each frame:**

4. **Read the frame.** Sample the frame on the screen on a grid of `SH4DER_LOOK_GRID_X` by `SH4DER_LOOK_GRID_Y` points (80 by 60) in RGB565, through the [frame read](frame.md). For each sample, count its bin: `hist[sh4der_look_luma565(pixel)]++;`, where `hist` is a `uint16_t` array of `SH4DER_LOOK_BINS` entries, zeroed each frame, and `n` counts the samples. Then `float read_ln = sh4der_look_log_average(&bins, hist, n);`. Pass the read as it comes off the frame read: `sh4der_look_eye_step` removes the gain this eye gave last itself, so do not take that gain off the read again.

5. **Step the eye.** `float gain = sh4der_look_eye_step(&eye, &p, read_ln, dt);`, with `dt` in seconds. It gives the gain for this frame. Skip the step while a flashlight is lit: the eye would open up against its own lamp.

6. **Set the grade.** Declare `sh4der_look_grade_t gr` with `gain[3]` (per channel, 1 is neutral), `lift[3]` (-1 to 1, 0 is neutral), `contrast` (1 is neutral) and `exposure`. Put the eye's gain in `exposure`: `gr.exposure = gain;`. For a colour grade, set `gain[]` per channel instead.

7. **Solve the grade into layers.** `sh4der_look_layer_t layers[SH4DER_LOOK_LAYERS]; int n = sh4der_look_solve(&gr, layers);`. The frame comes out as clamp(A x + B) per channel, with A = gain x exposure x contrast and B = lift + (1 - contrast) / 2. The solver gives at most `SH4DER_LOOK_LAYERS` layers, in drawing order, and leaves out any layer that would change no channel by 1/255.

8. **Draw each layer.** For `i` from 0 to `n - 1`, draw a full-screen untextured quad in the colour `sh4der_look_argb(&layers[i])`, with the blend for its kind (README "The look effect"):
   - `SH4DER_LOOK_MULTIPLY` (x times the colour): source ZERO, destination takes the source colour.
   - `SH4DER_LOOK_BOOST` (x times (1 + the colour)): source DESTCOLOR, destination ONE.
   - `SH4DER_LOOK_ADD` (x plus the colour): ONE, ONE.
   - `SH4DER_LOOK_INVERT` (1 minus x): white, source inverse destination colour, destination ZERO.
   Draw under the HUD, with the depth test set to "always" and no depth write.

9. **Optional: glare.** When a bright light is in view, call `sh4der_look_glare(t, fog_rgb, fog_table, n);`, where `t` is 0 to 1 (how bright the light is) and `fog_table` holds the fog amounts from 0 to 1 by depth, `n` entries. It leans the fog colour to white and thickens the fog table in place. Give it copies of the client's fog colour and table, then load the copies as the fog.

## Variants

- **A fade:** set `lift` to move every channel toward black (negative) or white (positive), and `gain` to scale. The fade to black or white is one grade with no eye.
- **A tint:** set `gain[]` per channel, for example a red tint for a hurt flash.
- **Glare only:** call `sh4der_look_glare` on the fog without any eye.

## Settings

Default values are the header's macros (`include/sh4der_look.h`, lines 86 to 99).

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_LOOK_GRID_X` | 80 | Samples across the frame. |
| `SH4DER_LOOK_GRID_Y` | 60 | Samples down the frame. |
| `SH4DER_LOOK_BINS` | 64 | Luma bins of the read. |
| `SH4DER_LOOK_FLOOR` | 0.004 | Luma added before the log, so black is not minus infinity. |
| `SH4DER_LOOK_REF` | 0.18 | Middle grey that an adapted eye is pulled toward. |
| `SH4DER_LOOK_TRANSIENT` | 0.5 | Share of (scene - eye) that shows as over-bright or dark (log). |
| `SH4DER_LOOK_OPEN` | 0.3 | Share of (middle grey - eye) kept once adapted, so a dark scene opens up. |
| `SH4DER_LOOK_GAIN_LO` | 0.75 | Lowest gain the eye lays over the frame. |
| `SH4DER_LOOK_GAIN_HI` | 1.5 | Highest gain the eye lays over the frame. |
| `SH4DER_LOOK_LIGHT_S` | 2.0 | Seconds to 95 % when the scene gets brighter. |
| `SH4DER_LOOK_DARK_S` | 6.0 | Seconds to 95 % when the scene gets darker. |
| `SH4DER_LOOK_GLARE_TINT` | 0.6 | How far the fog colour leans to white at full glare. |
| `SH4DER_LOOK_GLARE_FOG` | 1.5 | Fog thickening at full glare: the table times (1 + this). |
| `SH4DER_LOOK_LAYERS` | 6 | Most layers `sh4der_look_solve` gives. |

**Recommended eye strength 0.25.** The header's recommended settings scale the eye down to 0.25, so it is felt and not seen:

- `transient` = `SH4DER_LOOK_TRANSIENT` x 0.25 = 0.125
- `open` = `SH4DER_LOOK_OPEN` x 0.25 = 0.075
- `gain_hi` = 1 + (`SH4DER_LOOK_GAIN_HI` - 1) x 0.25 = 1.125
- `gain_lo` = 1 - (1 - `SH4DER_LOOK_GAIN_LO`) x 0.25 = 0.9375

At any strength, keep `gain_hi` at 2.0 or less and `gain_lo` at 0.4 or more. Past those, RGB565 shows bands.

## Pitfalls

- **Do not take the gain off twice.** `sh4der_look_eye_step` removes the eye's own last gain; a second removal makes the eye drift.
- **Hold the eye while a flashlight is lit.** Skip the step, or the eye opens up against the lamp and reads as a fault.
- **Keep the gain in range.** Stay between `GAIN_LO` (0.4 at least) and `GAIN_HI` (2.0 at most), or RGB565 bands show.
- **The logs and exponentials are the header's own.** The library uses short series for log and exp, not SH4ZAM's fast forms: those are not exact near 1, and a neutral frame would take a grey cast and drift.
- **Draw under the HUD.** The layers are full-screen. Draw them before the HUD, with the depth test off (always) and no depth write.
- **The grid read is 4,800 uncached 16-bit loads a frame.** Keep the grid at its default size, and read it no more often than the eye needs.
- **Reset the eye for a new place.** After a teleport or a level change, call `sh4der_look_eye_reset`, or the eye takes time to catch up with the new light.

## Related

- [Frame read](frame.md): the grid read this effect uses.
- [Screen bloom](glow.md): a glow on the bright parts of the picture.
- [Screen spotlight](torch.md): a flashlight's hotspot, which holds the eye.
- [Screen filters](visor.md): visor looks with their own grade.
