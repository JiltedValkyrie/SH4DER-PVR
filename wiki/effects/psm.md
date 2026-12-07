---
title: "Sun shadow map [psm]: what a shadow map is and how to add one"
tags: [effect, psm, shadows]
updated: 2026-12-06
sources: [include/sh4der_psm.h, include/sh4der_psm_raster.h, include/sh4der_psm_pvr.h, include/sh4der_psm_a.h, README.md "The psm effect", README.md "Psm tuning", demo/psm/psm_demo.c, demo/psm/psm_scene.h]
---
# Sun shadow map [psm]: what a shadow map is and how to add one

![A car casting a shadow on the road, from the SH-4 depth map (route B)](../images/psm-route-b.png)

![A skateboarder whose arms and body shadow themselves, from the SH-4 depth map (route B)](../images/psm-self-shadow.png)

**What you will learn:** what a shadow map is, the two ways to place one (plain or perspective), the ways this library draws it (routes A, B and the AB idea), which one to pick, and how to add route B step by step.
**For:** a programmer who wants the sun (or the moon) to cast shadows in a Dreamcast game.

> **In plain words.** A shadow map is a picture of the scene taken from the sun. Each dot of the picture (a texel) remembers how close the nearest thing was to the sun along that ray. To shade a point on the ground, you find its dot in the picture: if something nearer the sun was stored there, the point is in shadow. Words you may not know are in the [glossary](../glossary.md).

![The shadow map idea: seen from the sun, each pixel keeps the nearest distance, and a ground point is darker if something nearer the sun is stored at its pixel.](../images/shadow-map-idea.svg)

## Try this first

1. This library has two ways, called routes, to draw and read a shadow map. In route A the graphics chip draws it; in route B the main processor does (the routes table below has the details). Decide whether your light moves. A sun that moves (a time of day) wants [route A](psm-route-a.md). A sun that stands still, where characters and buildings must also shadow themselves, wants route B, on this page.
2. Use a uniform map first (`sh4der_psm_build_uniform`). Try the perspective map (`sh4der_psm_build_warp`) only once the plain one works.
3. Start route B with a 256 x 256 depth map in RAM (128 KB: 256 x 256 x 2 bytes). That is the size the shadow demo uses. The shadow demo (`demo/psm/psm_demo.c`) is a program that runs on a PC and draws one scene with both kinds of map into pictures.
4. Bias: `SH4DER_PSM_BIAS_A` 0.02 m and `SH4DER_PSM_BIAS_B` 1.5 dots of the map.
5. For a perspective map, set `warp_near` a little past the nearest ground you shadow. The shadow demo uses 4 m, for its eye 1.7 m up looking 7 degrees down.

Headers: [sh4der_psm.h](../../include/sh4der_psm.h) (where the map goes), [sh4der_psm_raster.h](../../include/sh4der_psm_raster.h) (route B), [sh4der_psm_pvr.h](../../include/sh4der_psm_pvr.h) and [sh4der_psm_a.h](../../include/sh4der_psm_a.h) (route A). Guide: [Shadows and depth](../start-here/genre-shadows.md).

## Two jobs: place the map, then draw and read it

Every shadow map has the same two jobs.

1. **Place it.** Decide which patch of the world the picture covers, and which way it looks. This choice is called the fit. It ends up as one 4 x 4 matrix that takes a point in the world to its place in the map. `sh4der_psm.h` makes it.
2. **Draw it and read it.** Draw the things that cast shadows (the casters) into the map, then look each receiving point up in it. Who does that work is the route.

### Placing the map: uniform or perspective

| Placement | Call | What it does | Use it when |
|---|---|---|---|
| Uniform (orthographic) | `sh4der_psm_build_uniform` | Every dot of the map covers the same size of ground. | Always first. It is also the fallback when a perspective build fails. Route A always uses it. |
| Perspective shadow map (PSM) | `sh4der_psm_build_warp` | The same map built in the camera's view, so ground near the camera gets more dots and far ground fewer. Near shadows are sharper for the same map size. | Wide outdoor ground seen at a low angle, where near shadows look blocky on a uniform map. |
| Held (either kind) | `sh4der_psm_build_uniform_held`, `sh4der_psm_build_warp_held` | Keeps the map the same size from frame to frame and moves its centre only in steps of one whole dot, so the shadow's edge does not crawl as the camera moves. | A moving camera, once the plain build works. |

Both builds take `light`, the unit direction **from the ground toward the sun**, and a list of points the map must cover (the receivers inside the camera's view). Both return 0 when they cannot make a good map; then draw no shadow, or fall back to the uniform map.

### Drawing and reading it: the routes

| Route | Who draws the map | Who reads it | Things shadow themselves? |
|---|---|---|---|
| **A** | The graphics chip (PVR), into a small render target: each caster flat dark on white (a silhouette) | Nobody compares: the ground is drawn once more with the map as its texture, multiplied over the screen | No |
| **B** | The main CPU (SH-4), as 16-bit depth in RAM | The SH-4, once per receiving vertex, and the answer goes into the vertex colour | Yes |
| **AB** (an idea, not a library pass) | The PVR draws depth as a colour; the picture is copied back to RAM by DMA | The SH-4, as in route B, one frame late | Yes |

![Routes A, B and AB side by side: who draws the map, who compares, what the ground gets, and whether a model can shade itself. Route AB is a design, not in the library.](../images/psm-routes-howto.svg)

The PVR cannot store depth in a texture or compare depth per pixel, which is why route A is a silhouette and route B does the compare on the SH-4. More on the three: [PSM routes](../shadows/psm-routes.md).

### Which one to pick

- **The light moves** (a time of day, a sun that swings): **route A**. Every step of a moving light redraws the whole map, and route A keeps that cheap. Route A has no self-shadowing: a character's arm does not shadow its own body. Page: [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md).
- **The light stands still and things must shadow themselves** (a building on its own wall, a character's arm on its body): **route B**. Fix the light's direction when you build the game, so the map of everything that does not move can be made once and kept ([static lights](../methods/static-lights.md)).
- **Only a few characters on a floor, no self-shadow needed:** route A, even with a still light.

## How to add it: route B (the SH-4 draws depth)

What you need first: SH4ZAM linked (the library's maths), KOSMOS Maths's headers on the include path (`third_party/kosmaths/include`, as the library's own build sets it), your casters' triangles in world space, and your ground's vertex positions in world space.

### At load

1. Make a depth buffer of `size` x `size` 16-bit values in RAM, 32-byte aligned. 256 is a good start (the shadow demo's size); the largest is `SH4DER_PSM_RASTER_SIZE_MAX` (1024).
2. Pick the light. For route B it should not move: write it in at build time.

### Each frame

1. **Find the points the map must cover.** `sh4der_psm_frustum` gives the eight corners of the camera's view between two depths. `sh4der_psm_slab_pts` cuts them to a flat slab round the ground (the axis is up, the slab from just under the ground to the top of your tallest receiver) and returns up to 32 points.
2. **Place the map.** `sh4der_psm_build_warp` with those points and `warp_near`; if it returns 0, `sh4der_psm_build_uniform` with the same points. (Or start with the uniform build alone.)
3. **Start the map.** `sh4der_psm_raster_key_range` gives the casters' depth range along the light. Pass it, a little wider, to `sh4der_psm_raster_begin`, which also clears the buffer.
4. **Draw the casters.** `sh4der_psm_raster_tri` for each caster triangle, in world space, either winding. (Faster for a whole mesh: `sh4der_psm_raster_xform_n` once over its vertices, then `sh4der_psm_raster_tri_h` per triangle.)
5. **Read the map for the ground.** `sh4der_psm_raster_lit_n` over the ground's vertices with the ground's two axes (x and z). Each vertex gets one byte: 255 lit, 0 in shadow, values between at the soft edge.
6. **Read the map for models.** `sh4der_psm_raster_lit_n` with NULL axes, or `sh4der_psm_raster_lit` one point at a time. A model drawn into the map and read from it shadows itself.
7. **Use the byte.** Multiply the sun's share of each vertex's light by it: colour = base x (ambient + sun x N.L x lit / 255).
8. **Load your own matrix again.** `sh4der_psm_raster_xform_n` and `sh4der_psm_raster_lit_n` leave the map's matrix in the SH-4's matrix register (XMTRX).

### Code sketch

```c
#include "sh4der_psm_raster.h"

#define MAP 256u
static uint16_t depth[MAP * MAP] __attribute__((aligned(32)));
static sh4der_psm_raster_t r;

/* sun: unit direction from the ground toward the sun. cam: your camera as a sh4der_psm_cam_t. */
void shadow_frame(const sh4der_psm_cam_t *cam, const float sun[3],
                  const float (*cpos)[3], unsigned cnv, const uint16_t (*cidx)[3], unsigned cnt,
                  const float (*gpos)[3], unsigned gnv, uint8_t *glit) {
    static const float up[3] = { 0.0f, 1.0f, 0.0f }, gx[3] = { 1.0f, 0.0f, 0.0f }, gz[3] = { 0.0f, 0.0f, 1.0f };
    float corners[8][3], pts[32][3], lo, hi;
    unsigned n = 0, i;
    sh4der_psm_t map;
    int ok = 0;

    /* 1, 2: place the map over the ground the camera sees (here up to 2 m above it) */
    if (sh4der_psm_frustum(cam, cam->znear, 60.0f, corners))
        n = sh4der_psm_slab_pts((const float (*)[3])corners, up, -0.01f, 2.0f, pts);
    if (n) ok = sh4der_psm_build_warp(&map, cam, 4.0f, sun, &pts[0][0], n);
    if (n && !ok) ok = sh4der_psm_build_uniform(&map, sun, &pts[0][0], n);

    /* 3: start the map over the casters' depth range */
    if (!ok || !sh4der_psm_raster_key_range(map.light, &cpos[0][0], 3u * sizeof(float), cnv, &lo, &hi)
            || !sh4der_psm_raster_begin(&r, &map, depth, MAP, lo - 0.25f, hi + 0.25f)) {
        for (i = 0; i < gnv; i++) glit[i] = 255u;               /* no map this frame: all lit */
        return;
    }
    /* 4: draw the casters */
    for (i = 0; i < cnt; i++) sh4der_psm_raster_tri(&r, cpos[cidx[i][0]], cpos[cidx[i][1]], cpos[cidx[i][2]]);

    /* 5: the ground, one byte for each vertex. pcf 1: compare the four dots round each point, then blend the answers, for a soft edge */
    sh4der_psm_raster_lit_n(&r, &gpos[0][0], 3u * sizeof(float), gnv, gx, gz,
                            SH4DER_PSM_BIAS_A, SH4DER_PSM_BIAS_B, 1, glit, 1u);
    /* 6, 7: the models and the vertex colour, as in the steps above (left out of this sketch) */
    /* 8: XMTRX now holds the map's matrix: load your own before you transform anything else */
}
```

### Ground too coarse to carry the shadow's edge

The ground's shadow lives in its vertex colours, so a ground made of big cells gives a blurred, blocky edge. Two ways out: cut the ground finer near the casters, or let the SH-4 write the ground's shadow as a picture. `sh4der_psm_raster_plane_tex` compares every map dot against a flat ground plane and writes an RGB565 texture, with the lit colour or the shadow colour in each dot. Draw that texture over the ground as a multiply layer: the ground is sent once more with the texture on it, and the texture's colour is multiplied with the colour already on the screen, the way route A draws its map. It works on a uniform map only.

## Settings that matter

From README "Psm tuning". Change them in your build, not in the header.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_PSM_BIAS_A` | 0.02 | Bias in metres: how far toward the sun a receiver is moved before the compare. Too small: speckled shadow on lit ground ("acne"). Too large: shadows come loose from the feet. |
| `SH4DER_PSM_BIAS_B` | 1.5 | Extra bias in map dots, times the ground one dot covers there. Bigger dots need more bias. |
| `SH4DER_PSM_MARGIN` | 1.01 | The fit is this much bigger than its points, so the edge of the map is not on the edge of the view. |
| `SH4DER_PSM_MAX_PTS` | 64 | Most points a fit takes. A slab cut of the view gives up to 32. |
| `SH4DER_PSM_HOLD_GROW` | 1.10 | A held map is made this much bigger than the view needs, so the same size can be kept for a while. |
| `SH4DER_PSM_HOLD_BAND` | 1.30 | A held map keeps its size until the view needs more room, or needs this many times less. |
| `SH4DER_PSM_HOLD_PAD` | 2.0 | Spare dots on each side of a held map, so its centre can jump to the next whole dot without the view running off the edge. |
| `SH4DER_PSM_RASTER_SIZE_MAX` | 1024 | Largest depth map side. |
| `SH4DER_PSM_RASTER_TEXEL_MAX` | 5 | The largest dot size, in metres, that the bias follows. |
| `SH4DER_PSM_RASTER_SLOPE_MAX` | 8 | The most depth, in metres, that a sloped surface may add across one dot when the ground is compared. |
| `warp_near` (an argument) | 4 m in the shadow demo | The perspective map's own near plane. Set it a little past the nearest receiver, or use `sh4der_psm_near_from_pts`. |

Memory: route B's depth map is `size` x `size` x 2 bytes of RAM (128 KB at 256) and no video memory.

## Pitfalls

- **A build returned 0.** The perspective map cannot be made for this view and sun (seen from the sun, the points the map must cover spread over a cone of 90 degrees or more, which means the sun sits inside the area to cover; or one of the points is behind the camera). Use the uniform map this frame.
- **The perspective map looks worse than the plain one.** `warp_near` is too small. Near the camera the perspective warp spends depth fast: with a 1 m near plane the first metre after it takes half the depth range (`include/sh4der_psm.h`), so a near plane close to the eye leaves little of the map for the rest. Raise it to just past the nearest ground you shadow.
- **Speckles or stripes on lit ground.** Not enough bias. Raise `SH4DER_PSM_BIAS_A` a little, keep `SH4DER_PSM_BIAS_B` on, and pass the ground's two axes to `sh4der_psm_raster_lit_n` (the ground compare follows the ground's slope inside each dot).
- **Shadows float away from the feet.** Too much bias. Lower `SH4DER_PSM_BIAS_A`.
- **Faces turned away from the sun show stripes.** Multiply by N.L as well as by the shadow byte: a face turned away is dark anyway.
- **Route A and a perspective map.** The PVR has no fourth texture coordinate, so it can only spread a perspective map's lookup straight across each triangle. That is exact at the corners and off inside. Cut the ground into fine cells near the camera, or use the uniform map, which is always exact. `sh4der_psm_pvr_uv_error` tells you how many dots a triangle is off.
- **Route A has no self-shadowing.** If an arm must shadow its own body, use route B.
- **The ground layer that carries the shadow must be one piece.** This is the ground sent a second time with the shadow on it: route A's map, or the picture from `sh4der_psm_raster_plane_tex`. Where two pieces of the ground overlap, the shadow is multiplied in twice and shows a darker band. Keep it a few centimetres above the floor.
- **Your own matrix is gone.** The batch calls leave the map's matrix in XMTRX. Load yours again.
- **The light moved.** A moving light means a new map and new compares every step. On route B that is the costly part: fix the light at build time, or use route A.

## Related

- [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md): route A step by step.
- [Shadows on the Dreamcast](../shadows/README.md) and [PSM routes](../shadows/psm-routes.md): the bigger picture.
- [Static lights](../methods/static-lights.md): why a fixed sun keeps shadows cheap.
- [Soft character shadows [sh4dow]](sh4dow.md), [Light pools [pool]](pool.md) (blob shadows).
- [What do you want to make?](../start-here/what-do-you-want.md)
