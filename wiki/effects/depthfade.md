---
title: "Soft Particles (Depth Fade)"
tags: [effect, depthfade, glow, halo, depth, bump]
updated: 2026-12-06
sources: [include/sh4der_depthfade.h, src/sh4der_depthfade.c, test/depthfade_test.c, "README.md: The depthfade effect", demo/psm/ao/d1_spike.c]
---
# Soft Particles (Depth Fade)

![A glow in the corner of a room: with the fade off it is cut along the walls; with it on it fades out softly in front of them](../images/depthfade.png)

**What you will learn:** what the glow that fades at walls looks like, how it works, the calls to make in order, its settings and its pitfalls.
**For:** a programmer who draws glows (a lamp's halo, a fire, a spell) as flat squares facing the camera, and sees them cut along a hard line where they touch a wall.

## What it is

A glow is usually drawn as a square that always faces the camera, with a soft round picture on it. When that square sits close to a wall or the floor, part of it is behind the wall. The graphics chip (the PVR, see the [glossary](../glossary.md)) hides that part with its depth test, so the glow is cut along a hard, straight line where it enters the wall.

This effect (`include/sh4der_depthfade.h` and `src/sh4der_depthfade.c`) makes the glow fade out over the last 30 cm in front of the wall instead. The glow gets thinner as the wall gets closer behind it, and is gone where it touches the wall. No hard line shows.

## What it looks like

Where the scene is far behind the glow, the glow looks exactly as it does without the effect. Where a wall, the floor or a piece of furniture comes within 30 cm behind the glow (`SH4DER_DEPTHFADE_FADE`), the glow thins out smoothly. Where the scene is in front of the glow, nothing of the glow shows, as with a plain glow.

## How it works

The PVR has no way to read the depth of what it has already drawn. So the effect draws that depth itself, as a picture.

1. **The depth map.** Each frame, the scene's walls and floor are drawn once more from the camera, into a small picture of half the screen's size each way (a render target: a texture that the PVR draws into). The scene is drawn through a strip of 256 grey steps (a ramp), so each pixel of the map gets an 8-bit number for the depth of the scene there. That number is called the depth code. It counts up by 256 steps every 1.2 m (`SH4DER_DEPTHFADE_TURN`, four times the fade) and then starts again from 0.
2. **The compare.** The depth map is then used as a bump texture. The PVR's bump unit normally lights a surface from a bump map, but here it is used to compare. It subtracts one number for each polygon, here the glow's own depth code, from each pixel of the map. The result is a level from 0 to 255: 0 where the scene is at the glow's depth, and full a quarter of a turn (30 cm) behind it.
3. **The glow.** The level is written into the frame's alpha channel (destination alpha), and the glow is added to the picture through that alpha. Where the level is 0 no glow is added; where it is full, all of it is.

Past a quarter of a turn the level falls again, and it comes round every 1.2 m. A second square (the far quad), drawn 30 cm behind the glow, sets the alpha to full wherever the scene is further away than that. With it, everything more than 30 cm behind the glow gets the whole glow.

So each glow is drawn as four squares, in this order:

| Layer | What it does |
|---|---|
| CLEAR | Sets the frame's alpha to 0 under the glow, and keeps the colour. |
| FADE | Adds the compare's level to the alpha. The depth test stops it where the scene is in front of the glow. |
| FAR | Sets the alpha to full where the scene is more than 30 cm behind the glow. |
| HALO | Adds your glow picture, through the alpha. |

## Try this first

1. Keep the default fade: `SH4DER_DEPTHFADE_FADE`, 0.3 m.
2. Keep the depth map at half the screen each way: `SH4DER_DEPTHFADE_MAP_W` 320 and `SH4DER_DEPTHFADE_MAP_H` 240, for a 640 x 480 screen.
3. Draw the far quad (pass 1 for `far_on`).
4. Draw only the walls, floor and big furniture into the depth map, not small props or moving people.

Header: [include/sh4der_depthfade.h](../../include/sh4der_depthfade.h).

## How to add it

1. **Before `pvr_init`:** turn the translucent list's automatic sorting off (`autosort_disabled = 1` in `pvr_init_params_t`). The four layers only work in the order you send them. Turn dithering off with `vid_set_dithering(false)`: each depth code must reach the map exactly as drawn.
2. **At load, after `pvr_init`:** call `sh4der_depthfade_init(&f)`. It makes the depth map (512 x 256 pixels as a texture, 256 KB of video memory), the 256-step ramp, and the drawing settings of the map pass and the first three layers. If it returns 0 there was not enough video memory; draw your glow the plain way.
3. **At load, for your glow picture:** make the drawing settings (`pvr_poly_cxt_t`) for your glow texture on the translucent list, pass them to `sh4der_depthfade_halo_cxt`, and compile them with `pvr_poly_compile`. That is the HALO layer's header.
4. **Each frame, before the screen's scene:** call `sh4der_depthfade_map_begin(&f)`. It waits for the PVR, opens the render target and sends the map's drawing settings. Then send your walls and floor: fill each vertex with `sh4der_depthfade_map_vertex(&v, eol, x, y, 1/w)`, using the same screen x, y and 1/w as on the screen, and send them in batches with `pvr_prim`. End with `sh4der_depthfade_map_end()`.
5. **For each glow:** call `sh4der_depthfade_halo_prepare(&h, depth)`, where `depth` is the glow's distance in front of the camera, measured along the view direction. Make the glow's square face the camera, so that all four corners are at that same depth. A return of 0 means the glow is behind the camera: skip it.
6. **In the screen's translucent list, after the opaque scene:** call `sh4der_depthfade_halo(&f, &halo_hdr, &h, x0, y0, x1, y1, u0, v0, u1, v1, colour, 1)` with the glow's rectangle on the screen and its texture corners. It sends the four layers. End your screen scene with `sh4der_pvrx_scene_finish`, as for every scene.
7. **At exit, before `pvr_shutdown`:** call `sh4der_depthfade_free(&f)`. It waits for the PVR before it frees the video memory.

A sketch of one frame:

```c
sh4der_depthfade_halo_t h;
pvr_vertex_t run[64];
unsigned n = 0;

if (sh4der_depthfade_map_begin(&f)) {
    for (i = 0; i < wall_verts; i++) {              /* your walls and floor, already on the screen */
        sh4der_depthfade_map_vertex(&run[n++], strip_end[i], sx[i], sy[i], inv_w[i]);
        if (n == 64) { pvr_prim(run, sizeof run); n = 0; }
    }
    if (n) pvr_prim(run, n * sizeof run[0]);
    sh4der_depthfade_map_end();
}
sh4der_pvrx_wait_idle();
pvr_scene_begin();
/* ... the opaque scene ... */
pvr_list_begin(PVR_LIST_TR_POLY);
if (sh4der_depthfade_halo_prepare(&h, glow_depth))
    sh4der_depthfade_halo(&f, &halo_hdr, &h, gx0, gy0, gx1, gy1, 0.0f, 0.0f, 1.0f, 1.0f, 0xffffdc9e, 1);
pvr_list_finish();
sh4der_pvrx_scene_finish();
```

## Settings

| Setting | Value | What it does |
|---|---|---|
| `SH4DER_DEPTHFADE_FADE` | 0.3 m | How far in front of the scene the glow starts to fade. Larger makes a softer, wider fade, but a code covers more depth, so the fade is coarser. |
| `SH4DER_DEPTHFADE_TURN` | 1.2 m | How much depth one full round of 256 codes covers. It is always four times the fade. |
| `SH4DER_DEPTHFADE_Q_SHIFT` | 64 | A quarter of a turn, added to the glow's own code, so that the level is 0 at the glow and full 30 cm behind it. Leave it as it is. |
| `SH4DER_DEPTHFADE_MAP_W`, `SH4DER_DEPTHFADE_MAP_H` | 320, 240 | The size of the depth map that is drawn, in pixels. |
| `SH4DER_DEPTHFADE_TEX_W`, `SH4DER_DEPTHFADE_TEX_H` | 512, 256 | The depth map's size as a texture. Each must be a power of two at least as large as the map. |
| `SH4DER_DEPTHFADE_SCALE` | 0.5 | Map pixels per screen pixel: the map's width divided by the screen's width. |

## Pitfalls

- **Load the texture before the transfer queue starts.** The texture goes into video memory by PVR DMA, and the transfer queue (`sh4der_dmaq`) holds that channel from `sh4der_dmaq_init` on, so the copy is refused. Call the setup before `sh4der_dmaq_init`, between scenes.
- **Autosort left on.** The PVR then reorders the four layers and the glow comes out wrong. Turn autosort off for the translucent list.
- **Dithering left on.** Dithering changes the lowest bits of each pixel, so the depth codes in the map come out wrong and the fade shows noise.
- **The far quad left off.** Without it, the level comes round again every 1.2 m. Scene that is more than 30 cm behind the glow can then dim the glow in bands.
- **A glow square that does not face the camera.** All four corners must be at the same depth, the glow's. A tilted square gets a different depth at each corner, and the compare uses only one.
- **The map pass misses walls.** Anything you leave out of the depth map counts as far away, so the glow does not fade in front of it. Draw every surface a glow can sit near.
- **Freeing while the PVR still draws.** Use `sh4der_depthfade_free`, which waits for the PVR first; do not free the video memory yourself.
- **A screen that is not 640 x 480.** The map's size and `SH4DER_DEPTHFADE_SCALE` assume it. Change all three together for another screen size.

## See also

- [Soft Light Edges](softfade.md): fades a glow, a pool or a beam at walls you name, with no depth map.
- [Mesh Bloom](bloom.md): the glow round a blade or a lamp, drawn from vertices.
- [Planar Reflection](pl4nar.md): another effect that draws the scene into a render target each frame.
- [Glossary](../glossary.md): the PVR and render targets.
