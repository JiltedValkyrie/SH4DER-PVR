---
title: "Soft character shadows [sh4dow]: limb columns, foot cones and a heightfield sun"
tags: [effect, shadows, character, cpu, foot, heightfield]
updated: 2026-12-06
sources: [include/sh4dow_dc.h, src/sh4dow_dc.c, src/sh4dow_foot.c, include/sh4dow_heightfield.h, test/shade_test.c, test/foot_test.c, example/example.c, example/quickstart.c, example/feet.c, README.md "The sh4dow effect (soft character shadows)", AGENTS.md "Call order: sh4dow"]
---
# Soft character shadows [sh4dow]: limb columns, foot cones and a heightfield sun

**What you will learn:** how to give a posed character soft shade on its own body (limb columns), a small shadow under each foot (foot cones), and a sun shadow over a heightfield.
**For:** a programmer who wants a skinned character to shade itself on the Dreamcast without a shadow map.

> **In plain words.** Each limb (the head, a neck, an arm) casts a soft column of shade away from the light, and every vertex of the character that sits inside a column gets darker. Under each foot a small cone of shade lies on the floor. The limb columns need no shadow picture, no extra render pass and no video memory: the processor works out one darkness number per vertex, and you multiply the vertex colour by it. The foot cones are the exception: a small 32 x 32 picture, uploaded as a texture, and one quad under each foot.

## What it looks like

- **Limb columns.** A column is a cylinder that starts at a joint and runs along the light. A vertex inside it is dark in the core and fades to nothing at the outer radius. It is full strength along the first part of the length and fades out at the end. Columns do not add up: the darkest one wins. A column never shades the vertices of its own bone, so a limb is not shaded by itself, but every other column still shades it. The colour is scaled by `1 - dark * strength`, so a fully shaded vertex keeps `1 - dark` of its colour.
- **The chin rule.** The head column can start at the neck, so the chin stays lit.
- **Foot cones.** One quad on the floor under each foot: a round heel that widens away from the light and fades out. It is long when the light is low and short when the light is overhead. The picture on it is a small texture you make once; you draw the quad multiplied over the floor.
- **Heightfield sun.** A separate sweep over a regular grid of heights (terrain, water) that says for each cell whether the sun reaches it. It does not handle overhangs.

Header: [include/sh4dow_dc.h](../../include/sh4dow_dc.h). Call order in short form: [AGENTS.md "Call order: sh4dow"](../../AGENTS.md).

## How to add limb columns

1. Pose the skeleton and light the vertices first. The shade only dims a colour that already exists.
2. Fill one `sh4dow_limb_t` per limb that casts: `position` (the joint centre, in the vertices' space), `radius` (a sphere radius in that same space; 0 or less casts nothing), `bone` (the first-bone id whose vertices this column skips; `SH4DOW_BONE_NONE` skips none) and `flags`: `SH4DOW_LIMB_HEAD` on the head limb and `SH4DOW_LIMB_NECK` on the neck limb, otherwise 0.
3. Once per character per frame, after posing: `sh4dow_prepare(&frame, NULL, limbs, limb_count, direction)`.
   - `frame` is a `sh4dow_frame_t` (about 4.3 KB). One per character drawn, or one reused if you shade the characters one after another.
   - `NULL` for `params` takes the shipped tuning. To tune, call `sh4dow_params_default(&p)`, change fields, pass `&p`.
   - `direction` is the way the shadow falls, away from the light, any length. A zero or non-finite direction stores no columns and the call returns 0.
   - Limbs past `SH4DOW_COLUMN_MAX` (32) are ignored.
4. Shade the vertices, after lighting and before you pack colours: `sh4dow_shade(&frame, xyz, xyz_stride, bone0, bone_stride, rgb, rgb_stride, count)`. It reads positions and first-bone ids and multiplies each float colour triple by `1 - dark * strength`. Pass `NULL` for `bone0` to skip no bones.
5. If you need the strength itself (to fold it into your own colour maths), call `sh4dow_axes(&frame)` once, then `sh4dow_strength(&frame, &axes, x, y, z, own)` for each vertex. `own` is the vertex's first bone, or `SH4DOW_BONE_NONE`. It returns 0 to 1. The frame must hold at least one column.

### The fast loop for many vertices

For a character with many vertices, group them by bone and use a column list per bone. The list is exact for every vertex inside the ball you give it.

1. Per bone: project the bone's ball centre with `sh4dow_project(&frame, x, y, z, out)` (it gives the light-axis, u and w coordinates), then `sh4dow_ball_pack(&frame, out[0], out[1], out[2], r, own, &packed)`. `r` must cover every vertex of that bone. `own` is the bone's id. For a bone whose vertices blend with a neighbour, `sh4dow_capsule_pack(&frame, a, ra, b, rb, own, &packed)` takes two projected balls.
2. Then `sh4dow_strength_packed_n(&frame, &packed, xyz, xyz_stride, out, count)` writes one strength (0 to 1) per vertex. A pack with `count` 0 writes zeros; one with `solid` set writes ones, without reading positions.
3. The packed loop loads the frame into XMTRX. Load your own matrix again afterwards.

## How to add foot cones

1. Once per model: `sh4dow_pick_feet(centre, radius, count, up_axis, side_axis, lo, hi, out)` over the bind-pose node spheres finds the two feet (`out[2]` holds node indices, `SH4DOW_NO_FOOT` for none; it returns how many it found). A foot must lie in the lowest `SH4DOW_FOOT_ZONE` (0.25) of the model's height.
2. Once at load: make the picture. `sh4dow_foot_texture565(out, 32)` fills a 32 x 32 grey RGB565 texture (`sh4dow_foot_texture` gives bytes). Upload it as the texture the GPU multiplies in.
3. Set the parameters: `sh4dow_foot_params_default(&fp)`. The distances in them are in reference units (1 unit = 3.048 m); if your world is in metres call `sh4dow_foot_params_scale(&fp, 3.048f)` once. The length and width ratios are in foot radii and need no scaling.
4. Per foot per frame:
   - `sh4dow_foot_place(&foot, &fp, centre, sphere_radius, forward, up)` from the posed foot sphere. It sets `heel` and `radius`.
   - Set `foot.away` yourself: the light's travel at the foot, from the light toward the heel. Straight down if you have no light.
   - `sh4dow_foot_cone(&foot, &fp, floor_point, floor_normal, up, forward, quad)` puts the cone on the floor plane as four corners (TL, TR, BL, BR). It returns the fade, 1 with the heel on the floor down to 0 at `SH4DOW_FOOT_FADE_HEIGHT` above it. A return of 0 means no quad: draw nothing.
5. Draw the quad with the foot picture, blended `dst * (1 - src)`, at a grey strength of: your darkness x the cone's returned fade x `sh4dow_foot_range_fade(&fp, camera_distance, zoom)` (`zoom` is 1 without a scope).
6. More lights: for each further light that points a visibly different way, `sh4dow_foot_layer_distinct(&fp, away_a, away_b, up)` says whether it needs its own cone, and `sh4dow_foot_layer_weight(&fp, distance, reach)` gives how dark that cone is against the main one (reach 0 or less for a distant light). At most `SH4DOW_FOOT_LAYERS` (4) extra cones per foot.

## How to add the heightfield sun

`sh4dow_heightfield_sun(height, w, h, cell, sun, bias, feather, shadow, scratch)` (header `include/sh4dow_heightfield.h`):

- `height` and `shadow` are `w * h` floats; `scratch` is `2 * max(w, h)` floats; the three arrays must be separate, float-aligned and finite.
- `cell` is the grid spacing, `sun` points from the surface toward the sun (needs `sun[1] > 0`), `bias` is 0 or more and `feather` is above 0, both as heights.
- It writes 0 where the sun reaches and 1 where it is blocked, with a soft edge `feather` wide. It returns 0 on bad arguments.
- Use the result as a visibility term, for example for [sss](sss.md) transmission on water crests.

## Settings

Column shape (`sh4dow_params_t`, defaults from `sh4dow_params_default`):

| Macro | Value | What it does |
|---|---|---|
| `SH4DOW_INNER` | 1.25 | Solid core radius, in limb radii |
| `SH4DOW_OUTER` | 1.35 | Radius where the shade reaches zero, in limb radii |
| `SH4DOW_LENGTH` | 1.8 | Column length along the light, in vertex units |
| `SH4DOW_HOLD` | 0.8 | Fraction of the length at full strength |
| `SH4DOW_DARK` | 0.65 | Colour lost at full strength |
| `SH4DOW_COLLAR` | 0.8 | Neck radii past the neck where the head column starts |
| `SH4DOW_FADE_IN` | 0.1 | Past the start, before full strength: a multiple of each limb's radius (the code multiplies it by the radius) |
| `SH4DOW_COLUMN_MAX` | 32 | Columns one frame holds |

Foot cones (`sh4dow_foot_params_t`):

| Macro | Value | What it does |
|---|---|---|
| `SH4DOW_FOOT_MIN_LEN` | 3.0 | Cone length with the light overhead, in foot radii |
| `SH4DOW_FOOT_GAIN` | 3.0 | Extra radii of length per unit of light slope |
| `SH4DOW_FOOT_MAX_SLOPE` | 2.0 | Slope where the cone stops growing |
| `SH4DOW_FOOT_MIN_FACING` | 0.25 | Floor normal dot up at or below which there is no cone (a wall) |
| `SH4DOW_FOOT_HEEL_BACK` | 0.7 | Heel position, in foot sphere radii behind the centre |
| `SH4DOW_FOOT_WIDTH` | 0.8 | Half width at the heel, in foot sphere radii |
| `SH4DOW_FOOT_WIDTH_MIN` / `_MAX` | 0.03 / 0.12 | Half width clamp, in distance units |
| `SH4DOW_FOOT_FADE_HEIGHT` | 0.35 | Heel height above the floor where the cone is gone |
| `SH4DOW_FOOT_LIFT` | 0.012 | Quad offset off the floor, against depth fighting |
| `SH4DOW_FOOT_RANGE` | 20.0 | Camera distance where the cone is gone |
| `SH4DOW_FOOT_RANGE_FADE` | 2.0 | Width of the fade before that range |

Which knob first: `SH4DOW_DARK` sets how dark the shade gets. If a column stains the chin, raise `SH4DOW_COLLAR`: the head column starts lower and misses the jaw. If a column's start flickers, raise `SH4DOW_FADE_IN`. A cone that is too short or long: `SH4DOW_FOOT_MIN_LEN` and `SH4DOW_FOOT_GAIN`. Full tables: README "The sh4dow effect".

## Pitfalls

- The shade falls toward the light: `direction` is flipped. It is the way the shadow falls, away from the light.
- The whole character darkens: `SH4DOW_OUTER` times your limb radii is larger than the body. Use smaller radii.
- A radius is in the vertices' space. A units mismatch makes columns the wrong size.
- A foot cone points at the light: `foot.away` runs the wrong way. It runs from the light toward the foot.
- Cones vanish: the floor normal and `up` disagree (a wall), or the heel is more than `SH4DOW_FOOT_FADE_HEIGHT` above the plane.
- A vertex whose first bone is a limb's bone is not shaded by that limb's column, only by the others.
- `sh4dow_strength_list` on a column far thinner than its distance from the frame's origin loses precision. Use `sh4dow_strength` or the packed loop for such a limb.
- The list and packed loops are exact only inside the ball you gave. A vertex outside it can get the wrong strength.
- `sh4dow_load_xmtrx` and `sh4dow_strength_packed_n` leave the frame in XMTRX. Load your own matrix again before you transform anything else.
- The heightfield sun treats the ground as one height per cell: no overhangs, no occluders off the grid.

## Related

- [aomesh](aomesh.md) and [aobake](aobake.md): baked occlusion, a different method with no per-frame columns.
- [What do you want to make?](../start-here/what-do-you-want.md): the starter, for a picture you have in mind.
- [Shadows and depth](../start-here/genre-shadows.md): the genre guide that puts this beside the other shadow methods.
- [sss](sss.md): transmission, which takes a visibility term such as the heightfield sun.
- [water](water.md): the ocean demo, which uses the heightfield sun.
- The library's own feather (`sh4dow_feather_in_`) is the soft edge of every effect: [core](core.md).
