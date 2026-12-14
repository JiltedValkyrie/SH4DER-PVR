---
title: "Shadow Shafts"
tags: [effect, shafts, post]
updated: 2026-12-06
sources: [include/sh4der_shafts.h, src/sh4der_shafts.c, test/shafts_test.c, wiki/reference.md "The shadow shafts", wiki/reference.md "Shafts tuning", demo/main.c]
---
# Shadow Shafts

![Hands held against a bright sky, their dark shapes cast away from the light](../images/shafts.png)

**What you will learn:** how the dark parts of a picture can throw darker copies of themselves away from a light, how to add the effect to a frame, the settings, and the mistakes to avoid.
**For:** a programmer who wants shade to fall toward the viewer from a low sun, a window or a bright doorway: a tree or a set of bars standing between the eye and the light.

> **In plain words.** Stand a tree in front of a low sun and the tree looks dark against a bright sky. Shafts make the dark parts of the picture throw a darker copy of themselves away from the light, so the shade seems to reach toward you. It only works near the light on the screen, and only when you turn toward the light. It is the dark twin of the god rays in [Bloom and God Rays](glow.md): those spread the bright parts, and this spreads the dark ones. Keep the strength low. A strong shade looks like a second, wrong shadow. Words you may not know are in the [glossary](../glossary.md).

## Try this first

1. Choose `strength`, the amount of shade. Pass it to `sh4der_shafts_depth` and `sh4der_shafts_scale`. Start at 0.50. The useful range is 0.25 to 3.00.
2. Leave the cell thresholds at their defaults: `SH4DER_SHAFTS_DARK_FROM` 0.30 and `SH4DER_SHAFTS_DARK_FULL` 0.10. A cell of the picture darker than 0.30 casts shade, and a cell below 0.10 casts it fully.
3. Leave the distance and the facing at their defaults. `SH4DER_SHAFTS_NEAR` 0.25 and `SH4DER_SHAFTS_FAR` 0.9 are distances from the light on the screen, in screen heights. `SH4DER_SHAFTS_FACE_FROM` 0.5 and `SH4DER_SHAFTS_FACE_FULL` 0.95 are cosines of the angle between your view and the light. The shade starts at about 60 degrees off the light, and it is full at about 18 degrees off.
4. Each frame, map the shade, upload it outside any list, then draw it in the translucent list.
5. When the light leaves the view, clear the map once with `sh4der_shafts_clear`.

Header: [sh4der_shafts.h](../../include/sh4der_shafts.h). Source: [sh4der_shafts.c](../../src/sh4der_shafts.c). The test program is `test/shafts_test.c`, run by `make test`. The frame read it needs: [Frame Readback](frame.md). Guide: [Light and glow](../start-here/genre-light-and-glow.md).

## What it does

Each frame does three things:

1. **Read the picture.** The frame on the screen is sampled on a grid of 80 x 60 points (the [frame read](frame.md)). Each point holds a colour taken from the picture.
2. **Make the shade map.** A grid cell darker than the threshold casts shade, and the darker it is, the more it casts. Only cells near the light on the screen count, and only as the camera turns toward the light. The result is a small 128 x 64 picture of shade, where white means no shade. A texel is one dot of a texture, so the shade map is 128 x 64 texels. Each new map eases halfway toward its new values, because the read is a frame or two old and already carries shade of its own. Without the easing, the shade would flicker.
3. **Draw the map.** The map is stretched over the screen as a mesh of 8 x 6 cells and multiplied over what is already drawn. Its texture coordinates are scaled about the light, so the copy lies further from the light than the dark thing that cast it.

## When to use it

- Trees, pillars, a figure or window bars against a low sun, a bright window or a bright doorway.
- Not for a shadow that lies on a surface in the world. This is a screen effect on the picture. For shadows on the ground and on models, see [Shadow Maps](psm.md).
- Draw it under the look effect's layers (the exposure and colour grade, see [Eye Adaptation and Colour Grading](look.md)) and the glow, not over the HUD (the on-screen display). The demo draws it at depth 425 among its layers (`demo/main.c`, function `effects`).

## How to add it

What you need: a translucent screen layer, the frame read (a grid of 80 x 60 colours from the picture), SH4ZAM linked (a separate maths library, by another author, that this library depends on), and the light's place on the screen and its facing.

### At load

1. Call `sh4der_shafts_init(&gpu)`. It makes the 128 x 64 shade texture in video memory, which takes 16 KB. It returns 0 on success and -1 when video memory is short. Draw no shafts on -1.
2. Make the RAM copy of the map: `uint16_t map[SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H]`, aligned to 32 bytes. Clear it with `sh4der_shafts_clear(map, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H)`.
3. Make the read grid: `uint16_t raw[SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y]`, which is 80 x 60.

### Each frame

4. Work out the light. `su` and `sv` are its place on the screen, from 0 to 1, with 0, 0 at the top left. `facing` is the cosine of the angle between the camera's forward axis and the direction from the camera to the light. A `facing` of 1 means the light is dead ahead.
5. Map and upload, between scenes, before the next scene begins. If the light is on the screen and `sh4der_shafts_toward(facing)` is above 0.01, call `sh4der_shafts_map(map, 128, raw, su, sv, sh4der_shafts_depth(strength, toward))`, then `sh4der_shafts_upload(&gpu, map)`. The upload copies the map into video memory by PVR-DMA and returns when the copy has ended. It returns 0 when the copy is done, and -1 when it was refused.
6. Draw, in the translucent list after the world, with `sh4der_shafts_draw(&gpu, su, sv, sh4der_shafts_scale(strength), screen_w, screen_h, z)`. Draw it only when step 5 returned 0 for this frame.
7. Otherwise, clear the RAM map once, when the light leaves the view. Keep a flag so that you do not clear it every frame.
8. Read the frame once the picture is on the screen, with `sh4der_frame_read(raw, NULL, screen_w, screen_h)` (see [Frame Readback](frame.md)). The demo reads it every frame in its effects step (`demo/main.c`, function `effects`). That step calls a function the demo has of its own, `frame_read`, and not `sh4der_frame_read`. The map uses the grid from the read before it.

### Code sketch

```c
#include "sh4der_shafts.h"
#include "sh4der_frame.h"

static sh4der_shafts_gpu_t gpu;
static uint16_t map[SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H] __attribute__((aligned(32)));
static uint16_t raw[SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y];
static int map_dirty;

void shafts_load(void) {                    /* after pvr_init */
    if (sh4der_shafts_init(&gpu) != 0) {
        /* no video memory: shafts_prepare then returns 0 and nothing is drawn */
    }
    sh4der_shafts_clear(map, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);
}

/* Before the translucent list. Returns 1 when shafts_draw should run this frame. */
int shafts_prepare(float su, float sv, float facing, float strength, int on_screen) {
    const float toward = sh4der_shafts_toward(facing);

    if (!gpu.tex || !on_screen || !(toward > 0.01f)) {
        if (map_dirty) {
            sh4der_shafts_clear(map, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);
            map_dirty = 0;
        }
        return 0;
    }
    sh4der_shafts_map(map, SH4DER_GLOW_TEX_W, raw, su, sv, sh4der_shafts_depth(strength, toward));
    if (sh4der_shafts_upload(&gpu, map) != 0)   /* a refused copy: nothing is drawn this frame */
        return 0;
    map_dirty = 1;
    return 1;
}

/* Inside the translucent list, after the world, when shafts_prepare returned 1. */
void shafts_draw(float su, float sv, float strength, float z) {
    sh4der_shafts_draw(&gpu, su, sv, sh4der_shafts_scale(strength), 640.0f, 480.0f, z);
}

/* At the end of the frame, once the picture is on the screen: */
/* sh4der_frame_read(raw, NULL, 640, 480); */
```

### Settings that matter

From README "Shafts tuning" and the header's defaults. Define a macro before including the header to change it.

| Setting | Default | What it does |
|---|---|---|
| `strength` (your value) | 0.50 to start; useful 0.25 to 3.00 | How strong the shade is. Passed to `sh4der_shafts_depth` and `sh4der_shafts_scale`. |
| `SH4DER_SHAFTS_DARK_FROM` | 0.30 | Brightness (luma), 0 to 1: a cell darker than this casts shade. |
| `SH4DER_SHAFTS_DARK_FULL` | 0.10 | Brightness from which down a cell casts fully: any cell at or below this casts fully. |
| `SH4DER_SHAFTS_DEPTH` | 0.45 | How much light a full cast takes away, at strength 1. |
| `SH4DER_SHAFTS_DEPTH_MAX` | 0.9 | The most light any cast ever takes away. |
| `SH4DER_SHAFTS_PUSH` | 0.12 | How far the copy is pushed from the light. The copy's scale is 1 - PUSH x strength (strength up to 3). |
| `SH4DER_SHAFTS_NEAR` | 0.25 | A cell within this distance of the light on the screen (in screen heights) casts fully. |
| `SH4DER_SHAFTS_FAR` | 0.9 | A cell this far from the light (in screen heights) casts nothing. |
| `SH4DER_SHAFTS_FACE_FROM` | 0.5 | The cosine where the shade starts: about 60 degrees off the light. |
| `SH4DER_SHAFTS_FACE_FULL` | 0.95 | The cosine from which the shade is full: about 18 degrees off. |
| `SH4DER_GLOW_TEX_W` x `SH4DER_GLOW_TEX_H` | 128 x 64 | Size of the shade map and its texture. The whole map is uploaded. |
| `SH4DER_FRAME_GRID_X` x `SH4DER_FRAME_GRID_Y` | 80 x 60 | Size of the read grid. |

## Pitfalls

- **The read must be real.** Shafts work from the frame read. Where the read sees black, the whole frame counts as dark, and every cell casts. Check the read on your target. Gate the effect (switch it on only when the read works) the same way you gate the look (the exposure and colour grade) and the glow.
- **Clear the map when the light leaves.** Otherwise the last shade hangs on the picture.
- **Upload between scenes.** Call `sh4der_shafts_upload` after a scene has finished and before the next one begins. Its wait is for the last render, and that wait must not run inside an open scene. The copy is blocking, so it ends before the call returns.
- **A copy is refused while the transfer queue runs.** While the [PVR DMA Transfer Queue](dmaq.md) holds the channel, the copy is refused and `sh4der_shafts_upload` returns -1. Nothing is drawn that frame. The queue cannot carry this copy, because it starts copies only between scenes, and the map must be in video memory before the scene that draws it.
- **The shade trails.** Each map eases halfway toward the new values, and the read is a frame or two old. A fast move of the light or the camera lags behind. That is by design.
- **The shade lags the sun by one frame in the demo.** The demo copies the shade map between scenes, before it works out where the sun is for this frame. So the map and its draw both use the sun of the frame before. The god rays use this frame's sun. A fast move of the sun shows as a small offset between the shade and the thing that casts it. Work out the sun before the copy if your game needs the shade in step with it.
- **A strong shade looks wrong.** A strong shade reads as a second, wrong shadow. Keep the strength within the useful range (0.25 to 3.00) and judge it by eye.
- **Facing is a cosine, not an angle.** If the shade never shows, check that `facing` is the cosine of the angle between the camera's forward axis and the light. Dead ahead is 1.
- **The map is the whole texture.** Give `sh4der_shafts_map` a stride of at least 80 and a map of the full 128 x 64 size. `sh4der_shafts_upload` loads all of it.
- **Pick `z` with your other layers.** `z` is the depth of the draw in your translucent layers. Use the same scale as the rest of the screen layers. The demo uses 425 (`demo/main.c`, function `effects`).

## Related

- [Bloom and God Rays](glow.md): the god rays, the bright twin of this effect.
- [Frame Readback](frame.md): how the grid is read and stamped, and in what order.
- [God rays: a tutorial](../guides/god-rays.md): the bright and dark parts together.
- [Light and glow](../start-here/genre-light-and-glow.md), [What do you want to make?](../start-here/what-do-you-want.md).
- [Shadow Maps](psm.md): real shadows that lie on surfaces.
