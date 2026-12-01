---
title: "Shell fur [fur]: hair on a ball from stacked copies"
tags: [effect, fur, surface, routine, prototype]
updated: 2026-11-30
sources: [include/sh4der_fur.h, test/fur_test.c, demo/fur/fur.c, README.md "The fur effect", AGENTS.md "Files"]
---
# Shell fur [fur]: hair on a ball from stacked copies

**What you will learn:** how a mesh gets a furry look from copies of itself, what each setting does, what it costs, and what is not yet known.
**For:** a programmer adding an animal, a plush toy, a moss ball or a carpet to a Dreamcast game built on SH4DER-PVR.

> **In plain words.** The graphics chip cannot grow hairs, so we fake them. Draw the ball once as a solid skin. Then draw the same ball again and again, each copy a little bigger, a little fainter, and tugged a little by gravity. Every copy wears a picture full of tiny dots with holes round them. The dots line up from one copy to the next, so a stack of dots looks like one hair. Seen together, the copies look like fur.

## Try this first

What it is for: a small furry thing on screen, with the skin solid and the hairs in front of it.

1. Start from `sh4der_fur_init` (include/sh4der_fur.h). Its values are the prototype's, ADVISED, not measured: `shells` 16 (the skin counts as one), `length` 0.25, `sway` 0.05, `ambient` 0.3, `root` 1.0.
2. Set `root` to 0.6 so the roots are darker than the tips, the way real hair shades itself (ADVISED, not measured; the demo does this). 1.0 gives the flat look.
3. Texture: `sh4der_fur_texture` with `cover` 35 (35 texels in 100 are hairs) on a 64 x 64 ARGB4444 texture, tiled 4 times round the ball (`UV_SCALE` 4 in demo/fur/fur.c). ADVISED, not measured. A bigger tile count makes the hair thinner and denser.
4. Draw the skin as an opaque, untextured pass. Draw shells 1 to `shells - 1` on the translucent list, textured, with `PVR_TXRENV_MODULATEALPHA`, no culling.
5. Count the shells against the PVR: each shell is one more pass over the whole ball's screen area. The shell count has no measured limit yet (OPEN); time the frame at 8, 12 and 16 before you pick.

Run by the owner on a console, no figures. Header: [sh4der_fur.h](../../include/sh4der_fur.h). Scene: `demo/fur/fur.c`, a spinning ball split in two halves by an automatic divider (fur OFF on the left, ON on the right; [split](split.md)), built by `demo/fur/build.py`, with its suite card in `demo/fur/suite_card.json`. Guide: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md).

## What it does

For shell *i* of *n*, the layer is *i / n* (0 is the skin, and the last shell stays under 1 because a shell at 1 would have no alpha). The shell sits `length x layer` out along every vertex normal, has alpha `1 - layer`, and is pulled by gravity by `sway x layer^3`: the roots barely move and the tips swing most. Gravity is the same for every vertex of a shell, so it is one translation folded into the matrix and costs nothing per vertex.

Lighting is once a frame, not once a shell: `ambient` plus the light's dot with the normal, clamped to 1. Every shell shares it. A shell's own alpha and its root darkening are put on that one grey (`sh4der_fur_argb`).

The texture is noise from an integer hash: no libc random, the same bytes on every machine. A hair texel has alpha 8 to 15 of 15, a hole has 0.

## Cost

| Item | Cost | Status |
|---|---|---|
| RAM, the demo's ball (13 x 25 points) | 20,800 B of vertex records, 7,800 B skin, 325 B grey | FACT (the arrays' sizes) |
| Video memory | the hair texture: 8,192 B at 64 x 64 | FACT |
| CPU a vertex a shell | three multiply-adds for the strand, one multiply, a shift and a multiply for the colour, then the projector and the sender | ESTIMATE, counts |
| PVR | `shells` passes over the ball's screen area, the translucent ones blended | not measured, OPEN |
| Console time | none measured | no figures |

## Recommended limits

- Draw an opaque skin first. Without it the ball is see-through between the hairs. The opaque skin also writes depth, so the shells behind it are cut.
- Keep the fur on things that are small on screen. The cost is the PVR's fill, a pass a shell.
- Status ADVISED. To prove a shell count: the demo at 8, 12 and 16 shells on a console, the frame time and the PVR time of each.

## Tuning

| Macro or field | Default | Meaning | Status |
|---|---|---|---|
| `SH4DER_FUR_SHELLS_MAX` | 64 | Most shells the routines accept | limit |
| `SH4DER_FUR_DARK_ONE` | 256 | A shell's `dark` for full brightness | fixed point |
| `shells` | 16 | Layers, the skin included | ADVISED, not measured |
| `length` | 0.25 | Reach of layer 1 in mesh units | ADVISED, not measured |
| `sway` | 0.05 | Gravity's pull on the tips | ADVISED, not measured |
| `ambient` | 0.3 | Light a vertex has facing away | ADVISED, not measured |
| `root` | 1.0 (the demo 0.6) | Brightness at the skin against the tips | ADVISED, not measured |

## Pitfalls

- The vertices of every shell must share their texture coordinates, or the hairs do not stack.
- The routines expect unit normals and a unit light. A mesh with scaled normals gets the wrong shell reach and the wrong grey.
- Every record of a strip but the last holds `PVR_CMD_VERTEX`; a zeroed flags word ends the whole list (see the sender's call order in AGENTS.md).
- The shells are translucent and sorted by the PVR. A hair-heavy mesh in one 32 x 32 tile is expensive (PVR-009); keep one furry thing small, not many large ones.

## Related

- [Light through thin parts](sss.md)
- [Normal map](normalmap.md)
- [Static lights](../methods/static-lights.md)
