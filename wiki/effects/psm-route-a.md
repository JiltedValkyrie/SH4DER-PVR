---
title: "Moving shadows drawn by the PVR [psm_a]: route A step by step"
tags: [effect, shadow, psm, psm_a, pvr, render-target, tilecut, pvrx]
updated: 2026-12-06
sources: [include/sh4der_psm_a.h, src/sh4der_psm_a.c, include/sh4der_psm_pvr.h, include/sh4der_tilecut.h, include/sh4der_pvrx.h, README.md "The psm route A pass", README.md "Psm route A tuning", demo/psm/routea/routea_spike.c]
---
# Moving shadows drawn by the PVR [psm_a]: route A step by step

**What you will learn:** what route A does, when to use it, and how to add it to a game: the calls in order, a code sketch, the settings, and the mistakes to avoid.
**For:** a programmer with a few moving characters on a floor, one sun or other directional light, who wants their shadows on the ground.

> **In plain words.** Stand someone in front of a lamp and look at the floor behind them: the shadow is their outline, filled in dark. Route A does the same. From the light's side, the graphics chip (the PVR) draws each character flat grey on white into a small picture, 128 by 128 dots. Then the floor is drawn once more with that picture on it, multiplied over what is already on screen, so the floor goes dark where the picture is dark. The main CPU (the SH-4) only places the characters' triangles in the picture. A character cannot shadow itself, and there is one light. Each character has a strength from 0 to 1, so a shadow can fade in, fade out, or hand over to a round blob shadow.

## Try this first

- Map: `SH4DER_PSM_A_SIZE` 128 dots a side, over a patch of floor `SH4DER_PSM_A_SQUARE_M` 8 m across (pass the half side, 4 m, to the fit).
- At most `SH4DER_PSM_A_CASTERS` 4 characters and `SH4DER_PSM_A_TRIS` 2,200 triangles a frame. Send a low-detail body (a few hundred triangles) rather than the full one.
- Tile cut: `SH4DER_PSM_A_CUT_PASS` (what `sh4der_psm_a_cfg_default` sets).
- The woken render wait on: `sh4der_pvrx_wait_hook(1)` after `pvr_init`.

Header: [include/sh4der_psm_a.h](../../include/sh4der_psm_a.h); source: [src/sh4der_psm_a.c](../../src/sh4der_psm_a.c). Guide: [Shadows and depth](../start-here/genre-shadows.md#moving-shadows-drawn-by-the-pvr-psm_a). The other shadow routes: [Sun shadow map [psm]](psm.md).

## When to use it

- **Use it** for a few characters, animals or cars on a floor, with one sun or other directional light, and especially when the light moves (a time of day). A moving light costs route A little, because the map is redrawn every frame anyway.
- **Do not use it** when a body must shadow itself (an arm on its own chest), or when buildings must shadow the whole level. Use route B on the [psm page](psm.md) for those.
- **One light.** A second light needs a second map and a second pass.

## What happens each frame

1. **The fit.** The library's uniform shadow map is fitted to a square patch of floor round your characters and held still: its size is kept and its centre moves in whole dots, so the shadow's edge does not crawl when the camera or the patch moves.
2. **The pass.** A scene of its own, drawn into a small render target before the screen's scene: white floor, each character's triangles flat in its own grey (white at strength 0, the full shadow level at strength 1), and a white border one dot wide so anything outside the map reads as lit.
3. **The tile cut.** The PVR normally walks every tile of the screen for a render, even for a 128 x 128 target. The tile cut ([tilecut](tilecut.md)) makes it visit only the target's own tiles (4 x 4 for 128).
4. **The layer.** In the screen's translucent list, after the floor, the floor patch is sent again with the map as its texture and a multiply blend. Each vertex carries where it lands in the map.

## How to add it

What you need first: a KallistiOS that has `pvr_scene_begin_rtt` (the pass renders through it), SH4ZAM linked, `src/sh4der_psm_a.c` and `src/sh4der_pvrx.c` in your build, and your characters' triangles in world space (a skinned character: its posed vertices, once a frame).

### At load, after `pvr_init`

1. `sh4der_pvrx_wait_hook(1)`: the woken render-done wait. Call it again after every later `pvr_init`.
2. `sh4der_psm_a_cfg_default(&cfg)`: size 128, row 0, `SH4DER_PSM_A_CUT_PASS`. Change `cfg.size` or `cfg.cut` here if you need to.
3. `sh4der_psm_a_target_init(&t, &cfg)`: video memory for the target and its headers. 0 means no video memory: draw no shadows.
4. `sh4der_psm_a_init(&a, cfg.size, cfg.row)`.

### Each frame

1. **First frames only: find the tile tables.** While `t.cut.n < t.cut.need`, wait for the last render (`sh4der_pvrx_wait_idle()`) and call `sh4der_psm_a_find(&t)`. Until both tables are found the pass simply runs uncut.
2. `sh4der_psm_a_begin_frame(&a, shadow)`: `shadow` is how dark full shadow is, a level 0 to 1 a colour channel. `sh4der_psm_a_shadow_level(ambient, sun x floor cosine)` gives it from your lighting.
3. `sh4der_psm_a_fit(&a, light, centre, half, y_lo, y_hi)`: `light` is the unit direction from the floor toward the light, `centre` the patch's middle on the floor, `half` half its side, `y_lo` .. `y_hi` the thin height band round the floor that receives.
4. `sh4der_psm_a_begin(&t, &a)`. If it returns 0, nothing was opened: draw no layer this frame.
5. `sh4der_psm_a_caster(&t, &a, &c)` for each character, **strongest first**. A 0 means it was refused (too many characters or triangles): draw a blob shadow for that one.
6. `sh4der_psm_a_end(&t, &a)`: the border, and the pass's scene ended through `sh4der_pvrx_scene_finish`.
7. `sh4der_psm_a_settle(&t)`: puts the tile tables back. A result other than 0 means the tables did not come back: shut the PVR down and start it again.
8. **The screen's scene.** Draw it as usual. In its translucent list, after the floor: send `sh4der_psm_a_layer_header(&t)` with `pvr_prim`, then the floor patch's triangles, each vertex filled by `sh4der_psm_a_layer_vertex(&a, world, sx, sy, sz, eol, &v)` (the world point for the lookup, the same screen x, y, z as the floor's vertex). Leave out a triangle with no vertex inside the map (`sh4der_psm_a_covers`).
9. **End the screen's scene with `sh4der_pvrx_scene_finish()`**, never `pvr_scene_finish()`, while the wait hook is on.

### At exit, or before a video mode change

1. `sh4der_psm_a_release(&t)` (puts back a table held cut; harmless otherwise).
2. `sh4der_psm_a_target_free(&t)` at exit. For a video mode change, `sh4der_psm_a_target_forget(&t)` after the shutdown instead: the memory went with the old PVR.
3. `sh4der_pvrx_wait_hook(0)`, then `pvr_shutdown()`.
4. After a new `pvr_init`: `sh4der_pvrx_wait_hook(1)`, `sh4der_psm_a_target_init` again, and the tile tables are found again as in step 1 of each frame.

### Code sketch

```c
#include <kos.h>
#include "sh4der_psm_a.h"
#include "sh4der_pvrx.h"

static sh4der_psm_a_cfg_t cfg;
static sh4der_psm_a_target_t t;
static sh4der_psm_a_t a;
static int shadows_on;

void shadows_init(void) {                       /* after pvr_init */
    sh4der_pvrx_wait_hook(1);
    sh4der_psm_a_cfg_default(&cfg);             /* 128 map, row 0, SH4DER_PSM_A_CUT_PASS */
    shadows_on = sh4der_psm_a_target_init(&t, &cfg);
    sh4der_psm_a_init(&a, cfg.size, cfg.row);
}

/* light: unit direction from the floor toward the sun. casters[]: strongest first. Returns 1 when the layer can be drawn. */
int shadows_pass(const float light[3], const float centre[3], float ambient, float sun_cos,
                 const sh4der_psm_a_caster_t *casters, unsigned n) {
    const float lv = sh4der_psm_a_shadow_level(ambient, sun_cos);
    const float shadow[3] = { lv, lv, lv };
    unsigned k;

    if (!shadows_on) return 0;
    if (cfg.cut && t.cut.n < t.cut.need) {      /* the first frames: learn where the two tile tables are */
        sh4der_pvrx_wait_idle();
        sh4der_psm_a_find(&t);
    }
    sh4der_psm_a_begin_frame(&a, shadow);
    sh4der_psm_a_fit(&a, light, centre, 0.5f * SH4DER_PSM_A_SQUARE_M, -0.05f, 0.05f);
    if (!sh4der_psm_a_begin(&t, &a)) return 0;
    for (k = 0; k < n; k++)
        if (!sh4der_psm_a_caster(&t, &a, &casters[k])) draw_blob_shadow(k);   /* refused: your blob */
    sh4der_psm_a_end(&t, &a);
    if (sh4der_psm_a_settle(&t)) restart_pvr();                              /* the tables did not come back */
    return 1;
}

/* Inside the screen's translucent list, after the floor. */
void shadows_layer(const float (*world)[3], const float (*scr)[3], unsigned nv) {
    const pvr_poly_hdr_t *h = sh4der_psm_a_layer_header(&t);
    pvr_vertex_t v;
    unsigned i;

    if (!h) return;
    pvr_prim(h, sizeof *h);
    for (i = 0; i < nv; i++)                    /* one strip here; send yours as you send the floor */
        if (sh4der_psm_a_layer_vertex(&a, world[i], scr[i][0], scr[i][1], scr[i][2], i + 1u == nv, &v))
            pvr_prim(&v, sizeof v);
}
```

The screen's scene then ends with `sh4der_pvrx_scene_finish()`. With a uniform map, `sh4der_psm_a_layer_vertex` fails only before the first fit, so a strip is not broken by a missing vertex.

A caster is a `sh4der_psm_a_caster_t`: `pos` (vertex positions in world space), `idx` (triangles as `uint16_t` triples), `nt` (triangle count), `strength` (0 to 1) and `max_tris` (refuse this caster above this many triangles; 0 for no cap).

## The tile cut modes

Set in `cfg.cut`.

| Mode | What it does | When to use it |
|---|---|---|
| `SH4DER_PSM_A_CUT_NONE` (0) | No cut: the pass renders through the whole screen's tile table. | To compare against, or if the cut gives you trouble. |
| `SH4DER_PSM_A_CUT_PASS` (1) | Cuts both tile tables for the pass and puts them back in `sh4der_psm_a_settle`. Waits for the render twice a frame. | The default. Needs `sh4der_pvrx_wait_hook(1)` on, or each wait sleeps. |
| `SH4DER_PSM_A_CUT_HOLD` (2) | KallistiOS swaps between two tile tables every render. With one pass and one screen a frame, the pass always lands on the same table, so that table stays cut across frames and only its own tiles are written. No render wait in `begin` or `settle`. | Only when the shadow pass is **every second render**: one pass, then one screen, every frame. |

Rules for `SH4DER_PSM_A_CUT_HOLD`:

- Call `sh4der_psm_a_release(&t)` **before** opening the screen's scene on any frame with no pass, before any other scene that would use the pass's table, at exit, and before `pvr_shutdown`.
- Do not use it with a third render in the frame (a mirror pass, a second target). That puts another scene through the held table every other frame.
- If you forget the release, the screen renders through the cut table: only a few tiles are drawn and the rest of the picture is stale. The library notices only at the next `begin` and counts it in `t.cut_broken`.

## Where the pass sits on a screen with rows left out

Most programs leave this alone (`cfg.row` 0). It matters only for a program that shows a 640 x 360 band inside the 640 x 480 signal and keeps only tile rows 1 to 13 in its tile table. Row 0 then has no entry, so the pass is drawn lower, at tile row `cfg.row`, and the target is allocated taller (`row` x 32 + `size` lines) so the map is still exactly `size` x `size` from there. For that program: `cfg.row = 2; cfg.rows = 13; cfg.row0 = 1;`. KallistiOS clips a render target to the target's own size, so a narrowed screen clip does not cut the pass.

## Settings that matter

From README "Psm route A tuning". Change them in your build, not in the header.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_PSM_A_SIZE` | 128 | The map's side in dots: a multiple of 32, from 32 to 1024. |
| `SH4DER_PSM_A_SQUARE_M` | 8.0 | The floor patch's side in metres for a 128 map. A bigger patch with the same map gives a rougher shadow. `sh4der_psm_a_texel_m` tells you the size of one dot. |
| `SH4DER_PSM_A_CASTERS` | 4 | Characters a pass. |
| `SH4DER_PSM_A_TRIS` | 2200 | World triangles a pass, all characters together (for example three of 400 and one of 1,000). |
| `SH4DER_PSM_A_HOLD_COS` | 0.99999 | The light is taken again when it turns by about a quarter of a degree. |
| `SH4DER_PSM_A_AREA_MIN` | 0.001 | A triangle with less area than this in the map (texels squared, doubled) is not sent. |
| `SH4DER_PSM_A_CAST_Z` | 1.0 | A caster's depth in the target (the white floor is 0.1, the border 2.0). |

Video memory: `size` x (`row` x 32 + `size`) x 2 bytes, 32 KB for a 128 map at row 0.

## Pitfalls

- **No self-shadow.** There is no depth compare, so a body never shadows itself. Use route B ([psm](psm.md)) for that.
- **The wait hook and scene ends.** While `sh4der_pvrx_wait_hook(1)` is on, end EVERY scene, the pass's and the screen's, through `sh4der_pvrx_scene_finish()`. A scene ended with plain `pvr_scene_finish()` is not counted, and the wait returns while the render still runs. Call `sh4der_pvrx_wait_hook(0)` before `pvr_shutdown` and `(1)` again after every `pvr_init`.
- **Settle before the screen.** Call `sh4der_psm_a_settle` before the screen's scene opens. If it returns other than 0, shut the PVR down and start it again.
- **Held cut and the release.** In `SH4DER_PSM_A_CUT_HOLD`, release before any frame with no pass, before another scene on the pass's table, at exit and before `pvr_shutdown` (see the rules above).
- **Overlapping shadows.** Where two characters' shadows overlap, the first one drawn wins. Send the strongest first.
- **A refused caster.** Do not send its triangles some other way; draw a blob shadow for it instead ([Light pools [pool]](pool.md)).
- **The floor layer must be one piece.** Where two pieces of the floor overlap, the shadow is multiplied in twice and shows a darker band. Keep it a few centimetres above the floor.
- **A dark line at the foot.** Keep the floor layer's geometry clear of the characters' own floor contact if you do not want one.
- **Casters outside the patch** are cut away, whatever their height: centre the patch on your characters.
- **Not in a menu screen** that uses the 24-bit RGB888P mode.

## Related

- [Sun shadow map [psm]](psm.md): what a shadow map is, and route B.
- [PSM routes](../shadows/psm-routes.md), [Shadows on the Dreamcast](../shadows/README.md).
- [Tile-cut pass [tilecut]](tilecut.md), [pvrx](pvrx.md) (the render wait and scene end).
- [Soft character shadows [sh4dow]](sh4dow.md): soft shadows on the characters themselves.
- [Static lights](../methods/static-lights.md).
