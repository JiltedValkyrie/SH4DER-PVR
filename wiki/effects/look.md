---
title: "Eye Adaptation and Colour Grading"
tags: [effect, look, post]
updated: 2026-12-06
sources: [include/sh4der_look.h, wiki/reference.md "The look effect", wiki/reference.md "Look tuning", wiki/reference.md "Recommended settings"]
---
# Eye Adaptation and Colour Grading

**What you will learn:** how to make the picture adjust its brightness like an eye, how to grade its colours over the whole screen, and how to add fog glare near a bright light.

**For:** a programmer who wants automatic exposure and a colour grade over the whole screen on the PVR, the Dreamcast's graphics chip.

> **In plain words.** The eye makes the picture brighter in a dark place and dimmer in a bright one, the way your own eyes adjust when you walk out into sunshine. It adjusts quickly when the scene gets brighter, and slowly when it gets darker. The grade is a straight-line change to each colour, so the whole picture takes on one mood. Glare makes fog glow near a bright light. The effect reads a few samples of the picture through the [frame read](frame.md), which copies samples of the picture on screen, and then draws a few full-screen layers over the picture.

## Words used on this page

- **Eye:** the part of this effect that remembers how bright the picture has been. It moves its adapted level (the brightness it has settled on) toward the brightness of the scene, a little at a time. The gain comes from how far the scene is from that level, with a pull toward middle grey.
- **Gain:** how many times brighter (or darker) the picture is made. A gain of 1 leaves it as it is.
- **Luma:** the brightness of one pixel, leaving out its colour.
- **Log-average:** the average brightness of the samples, taken on a logarithm scale (a scale that squeezes very large numbers together).
- **Grade:** a set of colour changes applied to the whole picture. A grade can change the gain of each colour, lift the darks, or change the contrast.
- **Layer:** one full-screen coloured shape laid over the picture. A grade is drawn as a few layers.
- **RGB565:** a 16-bit colour format that stores 5 bits of red, 6 of green and 5 of blue.
- **Fog table:** a list of fog amounts, from 0 (no fog) to 1 (full fog), one for each distance from the camera.

## What it looks like

- **Exposure:** a scene that swings from a dark corridor into daylight does not stay washed out for long. The picture darkens after a moment in the bright, and opens up in the dark.
- **Grade:** the whole picture takes on a tint or a lift. Examples are a day and night tint, an underwater blue, a fade to black or white, a red flash when the player is hurt, or a sepia flashback.
- **Glare:** fog near a bright light glows white, and thickens where it already is.

## How to add it

The library is maths, in one header. Your program reads the picture, works out the gain, and draws the layers.

**At load:**

1. Call `sh4der_look_bins(&bins);` (with `sh4der_look_bins_t bins;`). This fills the table of logarithms for the brightness bins. It only needs doing once.

2. Call `sh4der_look_params_default(&p);` (with `sh4der_look_params_t p;`). This fills the eye's values with the `SH4DER_LOOK_*` settings. To make the eye gentler, scale the values as the recommended settings below describe.

3. Declare `sh4der_look_eye_t eye;` and call `sh4der_look_eye_reset(&eye);`. Call the reset again when the player moves to a new place. The next step then adapts at once.

**Each frame:**

4. **Read the frame.** Sample the picture on the screen at a grid of `SH4DER_LOOK_GRID_X` by `SH4DER_LOOK_GRID_Y` points (80 by 60), in RGB565, through the [frame read](frame.md). For each sample, count which brightness bin its luma falls in with `hist[sh4der_look_luma565(pixel)]++;`. Here `hist` is a `uint16_t` array of `SH4DER_LOOK_BINS` entries that you clear each frame, and `n` is the number of samples. Then call `float read_ln = sh4der_look_log_average(&bins, hist, n);`. That gives the log-average brightness of the frame. Pass `read_ln` to the next step unchanged. The eye step takes off the gain the eye gave last frame by itself, so do not subtract that gain yourself.

5. **Step the eye.** Call `float gain = sh4der_look_eye_step(&eye, &p, read_ln, dt);`, with `dt` in seconds. It gives the gain for this frame. Skip this step while a flashlight is lit. If you skip it, the eye keeps its gain, so it does not open up against the lamp itself.

6. **Set the grade.** Declare `sh4der_look_grade_t gr` with `gain[3]` (one value per channel, where 1 is neutral), `lift[3]` (from -1 to 1, where 0 is neutral), `contrast` (where 1 is neutral) and `exposure`. Put the eye's gain in `exposure` with `gr.exposure = gain;`. For a colour grade, set `gain[]` for each channel instead.

7. **Solve the grade into layers.** Declare `sh4der_look_layer_t layers[SH4DER_LOOK_LAYERS];` and call `int n = sh4der_look_solve(&gr, layers);`. Each channel of the frame comes out as clamp(A x + B), where A = gain x exposure x contrast and B = lift + (1 - contrast) / 2. The clamp limits the result to the 0 to 1 range. The solver gives at most `SH4DER_LOOK_LAYERS` layers, in drawing order. It leaves out any layer that would change no channel by 1/255.

8. **Draw each layer.** For `i` from 0 to `n - 1`, draw a full-screen untextured quad in the colour `sh4der_look_argb(&layers[i])`. Use the blend for that layer's kind, set out in the table below. (The README "The look effect" has more detail.) In the table, `x` is the picture already drawn on the screen.

    | Kind | What the layer does | Blend |
    |---|---|---|
    | `SH4DER_LOOK_MULTIPLY` | x times the colour | source ZERO, destination takes the source colour |
    | `SH4DER_LOOK_BOOST` | x times (1 + the colour) | source DESTCOLOR, destination ONE |
    | `SH4DER_LOOK_ADD` | x plus the colour | ONE, ONE |
    | `SH4DER_LOOK_INVERT` | 1 minus x | white, source inverse destination colour, destination ZERO |

    Draw under the HUD, with the depth test set to "always" and no depth writes.

9. **Optional: glare.** When a bright light is in view, call `sh4der_look_glare(t, fog_rgb, fog_table, n);`. Here `t` is a number from 0 to 1 that shows how bright the light is. `fog_table` is the fog table, with `n` entries. The call leans the fog colour toward white, and it thickens the fog table in place (it changes the table you pass in). So give it copies of the program's fog colour and fog table, and then load the copies as the fog.

## Variants

- **A fade:** set `lift` to move every channel toward black (negative) or toward white (positive), and set `gain` to scale. A fade to black or white is then one grade, with no eye.
- **A tint:** set `gain[]` for each channel, for example a red tint for a hurt flash.
- **Glare only:** call `sh4der_look_glare` on the fog, without any eye.

## Settings

The default values are the header's macros (`include/sh4der_look.h`, lines 86 to 99).

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_LOOK_GRID_X` | 80 | Samples across the frame. |
| `SH4DER_LOOK_GRID_Y` | 60 | Samples down the frame. |
| `SH4DER_LOOK_BINS` | 64 | Brightness bins in the read. |
| `SH4DER_LOOK_FLOOR` | 0.004 | Brightness added before the logarithm, so black does not give minus infinity. |
| `SH4DER_LOOK_REF` | 0.18 | Middle grey, which an adapted eye is pulled toward. |
| `SH4DER_LOOK_TRANSIENT` | 0.5 | Share of the gap between the scene and the eye (measured on a logarithm scale) that shows as over-bright or dark. |
| `SH4DER_LOOK_OPEN` | 0.3 | Share of the gap between middle grey and the eye that is kept once the eye has adapted, so a dark scene still opens up. |
| `SH4DER_LOOK_GAIN_LO` | 0.75 | Lowest gain the eye lays over the frame. |
| `SH4DER_LOOK_GAIN_HI` | 1.5 | Highest gain the eye lays over the frame. |
| `SH4DER_LOOK_LIGHT_S` | 2.0 | Seconds to reach 95 % when the scene gets brighter. |
| `SH4DER_LOOK_DARK_S` | 6.0 | Seconds to reach 95 % when the scene gets darker. |
| `SH4DER_LOOK_GLARE_TINT` | 0.6 | How far the fog colour leans to white at full glare. |
| `SH4DER_LOOK_GLARE_FOG` | 1.5 | Fog thickening at full glare: the fog table times (1 + this). |
| `SH4DER_LOOK_LAYERS` | 6 | Most layers that `sh4der_look_solve` gives. |

**Recommended eye strength 0.25.** The header's recommended settings scale the eye down to 0.25, so the eye is felt and not seen:

- `transient` = `SH4DER_LOOK_TRANSIENT` x 0.25 = 0.125
- `open` = `SH4DER_LOOK_OPEN` x 0.25 = 0.075
- `gain_hi` = 1 + (`SH4DER_LOOK_GAIN_HI` - 1) x 0.25 = 1.125
- `gain_lo` = 1 - (1 - `SH4DER_LOOK_GAIN_LO`) x 0.25 = 0.9375

At any strength, keep `gain_hi` at 2.0 or less, and `gain_lo` at 0.4 or more. Past those limits, RGB565 shows bands.

## Pitfalls

- **Do not take the gain off twice.** `sh4der_look_eye_step` removes the eye's own last gain by itself. A second removal makes the eye drift.
- **Hold the eye while a flashlight is lit.** Skip the step, or the eye opens up against the lamp and looks like a fault.
- **Keep the gain in range.** Stay between `GAIN_LO` (0.4 at least) and `GAIN_HI` (2.0 at most), or RGB565 bands show.
- **The logarithm is the library's own, and the exponential is KOSMOS Maths's.** The logarithm is a short sum written in the library. The exponential is `ksma_expf`: within 2e-7 relative near 0 and within 4e-6 over the gains' range. Neither uses SH4ZAM's fast versions, which are not exact near 1, so a neutral frame would take on a grey cast and slowly drift. The gain may differ slightly from older builds, by up to 2e-4 at an exponent of 1.
- **Draw under the HUD.** The layers are full-screen. Draw them before the HUD, with the depth test off ("always") and no depth writes.
- **The grid read is slow memory work.** Every frame, the grid reads one 16-bit value at each grid point straight from video memory, skipping the cache, so each read is slow. Keep the grid at its default size, and read it no more often than the eye needs.
- **Reset the eye for a new place.** After a teleport or a level change, call `sh4der_look_eye_reset`. Otherwise the eye takes time to catch up with the new light.

## Related

- [Frame read](frame.md): the grid read this effect uses.
- [Screen bloom](glow.md): a glow on the bright parts of the picture.
- [Screen spotlight](torch.md): a flashlight's hotspot. While the flashlight is on, the eye's gain is not updated, so it stays where it was.
- [Screen filters](visor.md): visor looks with their own grade.
