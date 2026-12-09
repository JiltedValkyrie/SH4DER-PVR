---
title: "Genre guide: surfaces and materials"
tags: [start, guide, genre, surfaces, materials]
updated: 2026-12-07
sources: [include/sh4der_core.h, include/sh4der_normalmap.h, include/sh4der_pl4nar.h, include/sh4der_uvwarp.h, include/sh4der_sss.h, include/sh4der_holo.h, include/sh4der_fur.h, include/sh4der_boxfur.h, include/sh4der_chase.h, include/sh4der_bakeview.h, wiki/effects/bakeview.md, include/sh4der_cells.h, wiki/effects/cells.md, README.md, AGENTS.md, wiki/effects/normalmap.md, wiki/effects/pl4nar.md, wiki/effects/uvwarp.md, wiki/effects/sss.md, wiki/effects/holo.md, wiki/effects/fur.md, wiki/effects/boxfur.md, wiki/effects/chase.md, wiki/effects/water.md, include/sh4der_mipmask.h, wiki/effects/mipmask.md]
---
# Genre guide: surfaces and materials

**What you will learn:** which effect gives a surface its look (bumps, a mirror, a rippling texture, light through a thin edge, fur, or a glow inside a body), and how to start it.

**For:** a programmer adding surface detail to a Dreamcast game, and any agent choosing an effect for a surface.

This genre has eleven effects. Terms are defined on first use or linked to the [glossary](../glossary.md).

## What you can make

A floor or a wall can show grooves and ribs that catch a moving torch, with no bump hardware. A car body, a window or a wet road can show the street mirrored in it. A flag, a banner or an electric arc can ripple, because each vertex's texture coordinate is pushed by a small table. A thin ear, a leaf or a wax candle can glow when the light sits behind it. A ball or a block animal can be covered in hair. A hologram's chest or a ghost can hold a soft light that brightens and dims with its breathing.

## The effects

### Normal map [normalmap]

**What it looks like:** a flat surface shows grooves and ribs that catch a moving light, drawn with blend passes of grey textures instead of the PowerVR's [bump unit](../glossary.md).
**Use it when:** a large flat surface, such as a floor or a wall, is lit by a torch or another light that moves.
**How to use it:**
1. Once, at load, make a normal map texture and the grey maps that come from it.
2. Cut the floor into cells, and give each cell one light.
3. For each cell, draw the grey passes, then draw the picture.

The torch walk, `demo/torchwalk_ab.c`, shows the passes. The helpers are listed in AGENTS.md under "Call order: normal map".
**Starting settings:** `SH4DER_NORMALMAP_STRENGTH` 0.65 (the highlight at full light). `SH4DER_NORMALMAP_MAX_FAN` 12 is the most corners one sent polygon may have; the code refuses more. A map side is a power of two up to 256.
**Read more:** [header](../../include/sh4der_normalmap.h), [effect page](../effects/normalmap.md).

### Planar reflection [pl4nar]

**What it looks like:** a car body, glass or a wet road shows the world mirrored in it, from a small second picture drawn by [render to texture](../glossary.md) and looked up per vertex.
**Use it when:** a surface lies in or near one plane, such as a road, a floor, or a car body above a road, and a mirror look is worth a second draw of the world.
**How to use it:**
1. Make the target (the small second picture) once.
2. Each frame, build the mirrored view.
3. Draw the world, mirrored, into the target.
4. For each vertex that reflects, look up the point in the target that it shows.
5. Draw one translucent layer over the surface. Its alpha follows the Fresnel term, which makes a surface more mirror-like when you see it at a shallow angle.

The steps are in AGENTS.md under "Call order: pl4nar", and "pl4nar in an engine that has no normals" covers engines with no normals. The street demo ([demo/pl4nar](../../demo/pl4nar/README.md)) is the program to follow. A program that calls the library is called a client, and this one is a client.
**Starting settings:** a target of 256 x 128 (compile `src/sh4der_pl4nar.c` with `-DSH4DER_PL4NAR_HAVE_RTT` where KallistiOS has `pvr_scene_begin_rtt`). `SH4DER_PL4NAR_FOV_SCALE` 1.55 for a body, and 1 for a flat surface. `SH4DER_PL4NAR_F0_PAINT` 0.06 and `SH4DER_PL4NAR_F0_GLASS` 0.10. `SH4DER_PL4NAR_REACH` 18.0 and `SH4DER_PL4NAR_GROUND_KEEP` 0.55.
**Read more:** [header](../../include/sh4der_pl4nar.h), [effect page](../effects/pl4nar.md).

### Texture ripple [uvwarp]

**What it looks like:** the texture on a strip, flag or arc slides and wobbles, because each vertex's texture coordinate is pushed by a small scrolling table.
**Use it when:** you want the look of a distortion map, which the PowerVR cannot read per pixel, and the mesh has enough vertices along the motion.
**How to use it:** the steps are under "Try this first" below.
**Starting settings:** the header gives no recommended table size; the README's example is 64 x 16 pairs of bytes (2 KB). `SH4DER_UVWARP_SIDE_MAX` 256 is the largest side of a table. `SH4DER_UVWARP_UV_MAX` 8388608.0f (2^23) is the coordinate past which the call gives 0, 0. Fade the weight to 0 at both ends of a strip, so the ends do not slide off their anchors (the places that must stay still).
**Read more:** [header](../../include/sh4der_uvwarp.h), [effect page](../effects/uvwarp.md).

### Light through thin parts [sss]

**What it looks like:** a thin edge (an ear against the sun, a leaf, a wave crest) glows in the light's colour when the light sits behind it.
**What it does:** it works out a colour per vertex from the light behind a thin part. It is a shortcut, not a solve of light bouncing inside the material, and it draws nothing itself: you add the colour to the vertex's offset colour.
**Use it when:** the light is behind a thin part of a model and the eye sees the front, as at dusk, against a window or in a low sun. It is not for thick opaque bodies or front-lit scenes.
**How to use it:**
1. Fill a `sh4der_sss_t` with `sh4der_sss_init`.
2. Bake a thickness for each vertex, and paint a mask that marks the thin parts.
3. Each frame, call `sh4der_sss_rgb` for each vertex.

 The worked example is in AGENTS.md under "Call order: sss".
**Starting settings:** there are no macros; the values go into `sh4der_sss_init`. Absorption is how much of each colour the material soaks up for each unit of thickness the light passes through, so a bigger number takes more of that colour. Wrap is how far the light wraps round to the side of the surface (0 lights only what is straight behind it). Distortion is how much the light bends along the surface's normal, the direction the surface faces (0 sends it straight through). Gain is the overall strength. Skin: absorption 0.5, 1.8, 3.0; wrap 0.5; distortion 0.3; gain 0.4 to 0.8. Leaf: absorption 1.2, 0.3, 1.8; wrap 0.8; distortion 0.2. Wax or candle: absorption 0.3, 0.4, 0.9; wrap 0.6; distortion 0.2. More materials are in the AGENTS.md table. These are starting values to tune by eye.
**Read more:** [header](../../include/sh4der_sss.h), [effect page](../effects/sss.md). Water crests use the same maths through the [water effect](../effects/water.md).

### Shell fur [fur]

**What it looks like:** a ball or an animal covered in short hair that sags a little under gravity. The mesh is drawn again and again, and each copy is a bit bigger and fainter than the one before.
**Use it when:** a soft, hairy thing is small on screen (an animal, a plush toy, a moss ball). Each shell is the whole mesh drawn again, a little further out, as a see-through layer.
**How to use it:** draw an opaque skin, then draw the shells on the translucent list. `sh4der_fur_shell` gives the constants of one shell (the shell's number goes in, and out come how far out it sits, how much gravity pulls it, its alpha and how dark its roots are). `sh4der_fur_droop` gives gravity's pull on a whole shell as one move. `sh4der_fur_texture` makes the hair texture. The scene `demo/fur/fur.c` shows it. `SH4DER_FUR_SHELLS_MAX` 64 is the most shells the routines accept (the skin counts as one). The defaults are in the README "Fur tuning" table.
**Read more:** [header](../../include/sh4der_fur.h), [effect page](../effects/fur.md).

### Fur on a block animal [boxfur] and its chase [chase]

**What it looks like:** a cat and a mouse built from boxes, each box covered in fur shells, moving about a room.
**Use it when:** a small furry creature is built from boxes. Use fewer shells in a close-up: pick the count with `sh4der_boxfur_lod`.
**How to use it:** `sh4der_critter_cat_build` and `_mouse_build` make the animals. `sh4der_critter_cat_pose` and `sh4der_critter_mouse_pose` pose their parts. `sh4der_chase.h` gives the cat's stalk and pounce and the mouse's dart as a function of time, and it comes with a camera kit (a few helper calls for the camera: the eye and its three axes, the screen position of a world point, and a close-up that follows a target). The scene is `demo/fur/catmouse.c`.
**Read more:** [boxfur](../effects/boxfur.md) and [chase](../effects/chase.md).

### Inner light [holo]

**What it looks like:** a soft light inside a translucent body, such as a hologram's chest, brightens as the body breathes in and dims as it breathes out.
**Use it when:** a see-through body should look lit from within, and the body's own motion should drive the light.
**How to use it:** the steps are in AGENTS.md under "Call order: holo". In short: at load, call `sh4der_holo_weights` once. It gives each vertex a core weight, a number from 0 to 63 that sets how much the core lights that vertex, worked out from its place in the model. Each frame, call `sh4der_breath_push` with the breath (the body's own breathing motion, from the chest and pelvis: 0 when it is breathed out, 1 when it is breathed in). Then call `sh4der_holo_prepare` once per frame, and `sh4der_holo_argb` for each vertex.
**Starting settings:** `SH4DER_HOLO_BASE` 0.60 and `SH4DER_HOLO_AMP` 0.40 (the core's strength when the body has breathed out, and the amount added when it breathes in). `SH4DER_HOLO_BODY` 0.62 is the vertex brightness away from the core, so make the body's texture brighter to make up for it: multiply its brightness by 1 / 0.62, about 1.6. `SH4DER_HOLO_INNER` 0.010 and `SH4DER_HOLO_OUTER` 0.055 set the core's feather, its soft edge: the core is full within the inner distance and gone beyond the outer one. The centre (`SH4DER_HOLO_X`, `_Y`, `_Z`) is a chest marker for one bind model, so a new body needs its own.
**Read more:** [header](../../include/sh4der_holo.h), [effect page](../effects/holo.md).

### Camera shake [shake]

**What it looks like:** the camera jolts after an impact and settles, with nothing kept between frames.
**Use it when:** a rocket or an explosion goes off near the camera, a heavy landing, or a big gun's kick.
**How to use it:** each frame, call `sh4der_shake_add_at` once for each impact that is still alive. Then move the camera by the sum of the offsets, in the camera's own axes. A heavy launch uses `sh4der_shake_kick_init` and `sh4der_shake_kick_at` instead.
**Starting settings:** `sh4der_shake_init` gives reach 40 m, `time_s` 0.8, `freq` 13, `offset` 0.08 m, `roll` 0.03 rad and `cutoff` 0.05. A rocket is strength 1; a bullet, about 0.02, gives nothing at the default cutoff.
**Read more:** [header](../../include/sh4der_shake.h), [effect page](../effects/shake.md).

### Skateboard run [skate]

**What it looks like:** a rider pushes, rolls, hops with the nose up and flips the board on every second cycle, round a ring.
**Use it when:** a skater or a wheeled toy needs a motion that is a function of the clock.
**How to use it:** call `sh4der_skate_at` with the time since the run began. It fills the board's place, heading, hop, pitch and flip, and the rider's crouch and push. Your own pose puts the feet on the board. The scene is `demo/skater/`.
**Starting settings:** `sh4der_skate_init` gives a ring radius of 3.2 m, speed 2.6, `cycle_s` 6.4, hop 0.32 m and `breathe` 0.25. Keep `breathe` at 0.5 or below. These mark four points in one trick cycle, each as a share of the cycle: the pushes end at `SH4DER_SKATE_PUSH_END` 0.35, the roll ends at `SH4DER_SKATE_ROLL_END` 0.62, the board leaves the ground at `SH4DER_SKATE_POP` 0.70, and it lands at `SH4DER_SKATE_LAND` 0.80.
**Read more:** [header](../../include/sh4der_skate.h), [effect page](../effects/skate.md).

### Turning objects from pre-drawn views (baked views) [bakeview]

**What it looks like:** a squadron of paper darts, a flock or a cloud of debris that turns as one group. Each object is a small rigid model, and the crowd costs little SH-4 time however many there are.
**Use it when:** a crowd of small rigid models takes more SH-4 time than the frame can spare, and each model is small on screen. Keep each object under about 80 pixels in radius: a bigger one near the camera bends.
**How to use it:** the chip's own texture filter turns the objects, so the SH-4 transforms none of their corners. At load, the place of every corner is stored for 16 turns by 9 tilts, as bytes in palette textures. Each frame, the program draws one thin quad per row of corners into a small render target, reads the target back, and looks up each corner's screen place in a 64-entry table. The calls in order, and what goes wrong when a step is off, are on [the effect page](../effects/bakeview.md).
**Try this first:** start from the README's defaults, which are the header's own values. `SH4DER_BAKEVIEW_SIDE` 256 is a key texture's side in texels. `SH4DER_BAKEVIEW_YAW` 16 is the stored turns in a full circle, and `SH4DER_BAKEVIEW_PITCH` 9 is the stored tilts, both ends kept. Turn dithering off with `vid_set_dithering(false)` while the target is drawn, or the read-back will not hold the filter's bytes.
**Pitfalls:** `sh4der_bakeview_palette` sets the palette format for the whole chip to ARGB8888, so any other palette texture drawn in that frame must use the same format. Roll is not stored, and one depth serves the whole object. At a yaw of 8 the stored turns are coarser, and the in-between views wobble more.
**Read more:** [header](../../include/sh4der_bakeview.h), [effect page](../effects/bakeview.md).

### Voronoi cells [cells]

**What it looks like:** a sheet of cells that drift and change shape every frame, with dark seams between them: ice floes on dark water, cracked mud, scales, the cells of a force shield.
**Use it when:** a surface needs a cell pattern that moves, and the SH-4 has no time to work it out a pixel at a time.
**How to use it:** each point is sent into a small render target as a flat cone of triangles, highest at the point. The depth test keeps the highest cone at each pixel, which is the nearest point, so each pixel takes that point's colour. The fog table is read from each pixel's depth, which on a cone is its distance from the point, so a table that turns to fog far from every point paints the seams. Draw the target as a texture wherever you want the pattern. The calls in order are on [the effect page](../effects/cells.md).
**Try this first:** 32 points in a 256 x 256 render target, `SH4DER_CELLS_SIDES` 16 sides per cone, `SH4DER_CELLS_RADIUS` 96 pixels, 1/w `SH4DER_CELLS_TIP_W` 2.0 at the point and `SH4DER_CELLS_RIM_W` 0.5 at the rim, the table's far depth `SH4DER_CELLS_FAR` 64, and seams from 0.26 to 0.36 of the radius (`sh4der_cells_fog_table`).
**Pitfalls:** the fog table belongs to the whole chip: load it only while no render runs, and no other effect in that frame can have its own. Set the background colour to the seams' colour, so a pixel no cone reaches looks like a seam.
**Read more:** [header](../../include/sh4der_cells.h), [effect page](../effects/cells.md).

### Mip-level masks and 2-D curves [mipmask]

**What it looks like:** open ground that turns from one material to another as it recedes (grass at your feet, sand further out, the haze colour at the horizon), and headlight or torch beams with a shape: slats, rays or rings.
**Use it when:** wide ground must fade into the distance with no fog pass and no vertex colours, or a lamp's beam on the floor should have a shape without more polygons.
**How to use it:** fill each level of a mipmapped 256 x 256 texture with its own picture (`sh4der_mipmask_index`, `sh4der_mipmask_fill`), load it whole and draw the ground through `sh4der_mipmask_hdr`. For a beam, make a table with `sh4der_mipmask_curve_table`, and each frame one quad per lamp from `sh4der_mipmask_beam`, added in the translucent list through `sh4der_mipmask_curve_hdr`.
**Starting settings:** `SH4DER_MIPMASK_BIAS_ONE` 4 (a mip bias of 1.00), bilinear. Beams: `SH4DER_MIPMASK_SPREAD` 0.45, `SH4DER_MIPMASK_STEPS` 4, the table 64 x 64 (`SH4DER_MIPMASK_CURVE_TEX`).
**Read more:** [header](../../include/sh4der_mipmask.h), [effect page](../effects/mipmask.md).

## Which to pick

- Detail on a big flat surface under a moving light: normal map.
- A mirror look on a road, glass or a car: planar reflection.
- A flag, banner or arc that moves: texture ripple.
- Glow through a thin part: light through thin parts. Glow inside a whole body: inner light.
- Hair on a small thing: shell fur, or fur on a block animal for a boxy creature.
- A cell pattern that moves: Voronoi cells.
- Ground that fades from grass to sand to haze with distance, or a shaped headlight beam: mip-level masks and 2-D curves.

## Pitfalls

- Texture ripple needs vertices where it varies. Few large triangles smear it.
- Light through thin parts shows nothing front-lit, and shines through shadow unless you pass a shadow term as `visibility`.
- Planar reflection draws the world a second time. If the target shows the world upright, the mirror is missing; if it shows nothing, the cull is the wrong way round.

## Try this first

This recipe uses the texture ripple, the smallest effect here: one header, no render target, no video memory. The steps follow the README section "The uvwarp effect". The other call orders are in [call orders](call-orders.md).

1. **Test on the host** (on your PC, not on the Dreamcast). Run `make test`, which includes `test/uvwarp_test.c` ([setup](setup.md); [host test first](../methods/host-test-first.md)).
2. **Include the header.** Put `include/` on the include path and write `#include "sh4der_uvwarp.h"`. Link SH4ZAM (the maths library that the effects use for their square roots and similar sums, see the [glossary](../glossary.md)) as KallistiOS says. Keep the credit: see [licence and credit](license-and-credit.md).
3. **At load, fill a table.** Make a `sh4der_uvwarp_t` whose `rg` points at w x h pairs of bytes (red, then green, row by row). Keep w and h from 1 to `SH4DER_UVWARP_SIDE_MAX`, and use the README's example, 64 x 16. For a trial run, any pattern will do.
4. **At load, weight the strip.** Give each vertex a weight from 0 to 1, and fade it to 0 at both ends.
5. **Each frame, push the vertices.** Call `sh4der_uvwarp_prepare(&prep, &table, su, sv, time)` once. A return of 0 means you skip the loop. Then, for each vertex, call `sh4der_uvwarp_offset_p(&prep, u, v, weight, &du, &dv)` and add `du` and `dv` to the vertex's texture coordinate. Both forms take the raw time. The prepared form works out the scroll and the table size once, before the loop, instead of for every vertex.
6. **What you should see.** The texture slides along the strip and wobbles, and the ends stay put. If an end slides, its weight is above 0.

The [maturity page](../features.md) lists how finished each part is.

## Related

- [What do you want to make?](what-do-you-want.md)
- [Effect index](../effects/README.md)
- [Recommended limits](../limits/recommended-limits.md)
- [Glossary](../glossary.md)
- [Licence and credit](license-and-credit.md)
- [Demo guide](demo-guide.md)
- [Call orders](call-orders.md)
- [README](../../README.md)
