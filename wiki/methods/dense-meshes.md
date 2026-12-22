---
title: "Dense lit meshes [dense]"
tags: [method, performance, meshes, lighting]
updated: 2026-12-18
sources: [include/sh4der_dense.h, third_party/kosmaths/include/ksma_ta_bytes.h, third_party/kosmaths/tests/host/ta_bytes_test.c, third_party/kosmaths/include/ksma_mesh_ram_lit.h, third_party/kosmaths/include/ksma_mesh.h, include/sh4der_pvrx.h, include/sh4der_sqsend.h, demo/apexframe/apexframe.c]
---
# Dense lit meshes [dense]

**What you will learn:** how to draw a scene of tens of thousands of textured triangles, each vertex transformed and lit every frame, at 30 frames a second.
**For:** anyone drawing a large world or many objects who has outgrown `ksma_mesh_draw` with baked colours.

To compare this path with every other vertex routine in the two libraries, see [Vertex performance](vertex-performance.md).

Three pieces work together:

1. **The lit kernel** (`ksma_meshr_lit_send_ta`, KOSMOS Maths `ksma_mesh_ram_lit.h`). For each vertex it does the transform, the divide by depth and one sun plus an ambient term, and writes the finished vertex straight to the tile accelerator (the TA, the part of the graphics chip that takes the triangles) through the store queues. It is one pass with no buffer in between.
2. **Strip length 6 in every polygon header** (`sh4der_dense_lit_header`, `sh4der_dense_strip6`). The TA stores each strip in pieces, and each piece keeps its own header words and vertices. Depending on its version, KallistiOS's `pvr_poly_compile` makes pieces of two or of six triangles; these headers always make six. A long textured strip then stores 34 bytes a triangle in video memory instead of 54.
3. **Overlap.** Each frame starts as soon as the graphics chip has taken the last one, not when it has finished drawing it. The CPU builds frame N+1 while the chip draws frame N.

A byte budget (KOSMOS Maths `ksma_ta_bytes.h`) keeps each frame inside the vertex buffer. That matters: when the vertex buffer fills, the TA stops working until the chip is reset.

## How much a frame holds

With the settings below, a scene of about 70,000 lit, textured vertices holds 30 fps on a console. The CPU is the busiest part, at about 0.3 microseconds a vertex. Near 80,000 vertices the 2.5 MB vertex buffer fills before time runs out, and the budget starts leaving far meshes out. The [Apex Render research page](../research/apex-render.md) has the measurements and the model behind them.

## Settings

| Setting | Value | Why |
|---|---|---|
| `vertex_buf_size` in `pvr_init_params_t` | `2560 * 1024` | Fits beside a 640 x 480 frame and its bins in one half of video memory, with room left for textures |
| Opaque bin size (`opb_sizes[0]`) | `PVR_BINSIZE_16` | Dense scenes put many pieces in each tile |
| `opb_overflow_count` | `3` | Room for tiles that overflow their bin |
| Header strip length | 6, with the group bit | Set by `sh4der_dense_lit_header` or `sh4der_dense_strip6` |
| Vertex colour | Intensity (`PVR_CLRFMT_INTENSITY`) | The kernel writes one light value a vertex; the header's face colour is the light's colour |
| Mesh size | Up to 256 vertices | Small meshes are culled tightly and few of them get cut by the near plane |

## At load time

1. `pvr_init` with the settings above, then `sh4der_pvrx_wait_hook(1)`.
2. Load textures with `pvr_txr_load`.
3. For each material, build its context (`pvr_poly_cxt_txr`, culling as usual) and make two headers from it:
   - the lit header for the kernel: `sh4der_dense_lit_header(&lit_hdr, &cxt, sun_r, sun_g, sun_b);`
   - the header for meshes the near plane cuts, which go through `ksma_mesh_draw` with ARGB colours: set `cxt.fmt.color` back to `PVR_CLRFMT_ARGBPACKED`, then `pvr_poly_compile(&clip_hdr, &cxt); sh4der_dense_strip6(&clip_hdr);`
4. For each mesh, build its KOSMOS Maths mesh (`ksma_mesh.h`, strip-ordered form) with `clip_hdr` as its header, then bake its lit stream:
   ```c
   uint32_t words = ksma_meshr_lit_words(mesh.send_count);
   uint32_t *stream = memalign(32, words * sizeof(uint32_t));
   ksma_meshr_lit_bake(stream, words, &mesh, normals);  /* one normal (nx, ny, nz, 0) a record */
   ```
5. For each mesh, work out what it can store in the vertex buffer on each path:
   ```c
   fast_bytes = ksma_mesh_ta_bytes(&mesh, KSMA_TA_VTX_TEXTURED);
   clip_bytes = ksma_mesh_ta_clip_bytes(&mesh, KSMA_TA_VTX_TEXTURED);
   ```

## Each frame

```c
/* No vertex-count limit for ksma_mesh_draw: the byte budget decides what fits. */
#define MESH_ROOM_UNLIMITED 0x7fffffffu

ksma_ta_budget_t budget;
uint32_t room = MESH_ROOM_UNLIMITED;
uint32_t sq;

/* Wait until the chip has taken the last frame's lists. It may still be drawing them. */
sh4der_pvrx_wait_ready_poll(SH4DER_PVRX_WAIT_US);
sh4der_pvrx_scene_begin();
ksma_ta_budget_start(&budget, VERTEX_BUF_BYTES, KSMA_TA_SLACK_BYTES);
pvr_list_begin(PVR_LIST_OP_POLY);
sq = sh4der_sqsend_begin();
for (each mesh in view, nearest first) {
    int path;

    shz_xmtrx_load_4x4(&view_world);                  /* View x World */
    path = ksma_mesh_classify(&m->mesh, &view, view.scale);
    if (path == KSMA_MESH_CULLED) {
        continue;
    }
    if (path == KSMA_MESH_FAST) {
        if (!ksma_ta_budget_take(&budget, m->fast_bytes)) {
            continue;
        }
        ksma_mesh_light_make(&light, sun_in_object_space, SUN_DIFFUSE, SUN_AMBIENT);
        sq = sh4der_sqsend_hdr32(sq, &m->lit_hdr);
        ksma_meshr_xmtrx_apply(&view);                 /* projection folded in */
        ksma_meshr_lit_send_ta(m->stream, m->mesh.send_count, &light, &sq);
    } else {
        uint32_t room_before = room;

        if (!ksma_ta_budget_fits(&budget, m->clip_bytes)) {
            continue;
        }
        light_colours(m);                              /* ksma_light2_pass on its records */
        ksma_mesh_draw(&m->mesh, &view, &scratch, &sq, &room);
        ksma_ta_budget_charge_clip(&budget, m->clip_bytes, room_before - room,
                                   KSMA_TA_VTX_TEXTURED);
    }
}
sh4der_sqsend_end(sq);
pvr_list_finish();
sh4der_pvrx_scene_finish();
```

What each step is for:

- **Nearest first.** The meshes the near plane cuts are near, so they are charged before the budget runs low, and a full buffer drops far meshes, not the ones in front of the camera.
- **The light in object space.** `ksma_mesh_light_make` takes the sun's direction in the mesh's own space. For world geometry with no rotation, that is the world direction.
- **The cut meshes.** The kernel has no clipping. A mesh the near plane cuts goes through `ksma_mesh_draw`, lit beforehand on its records by `ksma_light2_pass`, so both paths show the same light.
- **Two-phase clip charge.** Pre-checking `m->clip_bytes` with `ksma_ta_budget_fits` prevents the vertex buffer from filling in the worst case. Calling `ksma_ta_budget_charge_clip` afterward charges only the upper bound for vertices actually emitted (`ksma_ta_emitted_bytes`), leaving bytes reserved for dropped or back-face-culled faces available to later meshes in the same frame.

## Shutting down

`sh4der_pvrx_wait_idle()`, `sh4der_pvrx_wait_hook(0)`, then `pvr_shutdown()`, as for any SH4DER-PVR program.

## Pitfalls

- **The vertex buffer must never fill.** Charge every mesh before it is sent. A frame that runs out leaves the TA broken until the chip is reset, and the screen stops updating.
- **The lit header needs the intensity colour format.** With an ARGB header the TA reads the kernel's light value as a colour and the mesh shows the wrong colours.
- **Streams on 32 bytes.** Allocate each stream with `memalign(32, ...)`. The kernel reads ahead with prefetches and paired 8-byte loads, and an unaligned stream hangs the console.
- **Do not mix with `pvr_prim` inside a run.** End the run with `sh4der_sqsend_end` before any KallistiOS vertex call or `pvr_list_finish`.
- **The DMA feeder (`sh4der_apexfeed.h`) and bands (`sh4der_band.h`) are for other jobs.** The feeder is for geometry built once and sent unchanged many frames. Bands help only when a scene no longer fits one vertex buffer; below that they cost more, because meshes that cross a band edge are sent twice.

## Example and tests

- `demo/apexframe` draws a dense map this way (`build.py --lit kernel --strip-len 6 --sweep ...`) and sweeps the vertex count to find the most a frame holds at 30 fps.
- KOSMOS Maths' `tests/host/ta_bytes_test.c` checks the byte counts and the budget on a PC.
- KOSMOS Maths' `tests/host/mesh_ram_test.c` and `tests/sh4/mesh_ram_check.c` check the kernel against its plain C reference.
