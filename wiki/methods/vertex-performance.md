---
title: "Vertex performance: which routine to send vertices with"
tags: [method, performance, meshes, vertices, store-queues]
updated: 2026-12-18
sources: [wiki/methods/dense-meshes.md, wiki/methods/sq-vertex-submit.md, wiki/research/apex-render.md, wiki/research/fast-vertex-path-bench.md, wiki/hardware/ledger-sh4.md, wiki/hardware/ledger-bus-dma.md, third_party/kosmaths/README.md, third_party/kosmaths/include/ksma_mesh.h, third_party/kosmaths/include/ksma_mesh_ram.h, third_party/kosmaths/include/ksma_mesh_ram_lit.h, third_party/kosmaths/include/ksma_light2_pass.h, third_party/kosmaths/include/ksma_ta_bytes.h, include/sh4der_dense.h, include/sh4der_apexfeed.h, include/sh4der_band.h]
---
# Vertex performance: which routine to send vertices with

**What you will learn:** which routine to use to send a game's vertices to the graphics chip, what every vertex routine in SH4DER-PVR and KOSMOS Maths does, and what each one costs.
**For:** anyone choosing how to draw meshes on the Dreamcast, by hand or by an agent.

A vertex goes through four steps before the graphics chip draws it: it is moved into place on screen (transformed), lit, sent to the tile accelerator (the TA, the part of the chip that takes the triangles), and stored by the TA in video memory until the frame is drawn. The routines below differ in which of these steps they do, and how fast.

## The recommendation for a game

A game's vertices are lit, textured and transformed every frame. For that, use the dense mesh path. [Dense lit meshes](dense-meshes.md) shows how to set it up, step by step.

| Part | Routine | Why |
|---|---|---|
| Meshes wholly in view | `ksma_meshr_lit_send_ta` (KOSMOS Maths `ksma_mesh_ram_lit.h`) | Transforms, lights and sends each vertex in one pass, through the store queues |
| Meshes the near plane cuts | `ksma_light2_pass` on the mesh's records, then `ksma_mesh_draw` (`ksma_mesh.h`) | The lit kernel cannot clip; this path clips and shows the same light |
| Polygon headers | `sh4der_dense_lit_header` and `sh4der_dense_strip6` (`sh4der_dense.h`) | Strip length 6: fewer bytes a triangle in video memory, and a faster TA |
| Vertex buffer | `ksma_mesh_ta_bytes`, `ksma_mesh_ta_clip_bytes`, `ksma_ta_budget_take` (`ksma_ta_bytes.h`) | A frame never asks for more video memory than the buffer holds |
| Frame loop | Overlap: `sh4der_pvrx_wait_ready_poll`, then build the next frame | The CPU builds frame N+1 while the chip draws frame N |

What it holds, measured on a console: a scene of 69,795 lit, textured, transformed vertices kept 30 fps. Over 240 frames the CPU took 21.7 ms a frame on average (25.2 ms at most), and no frame took longer than two vertical blanks (33.3 ms). At 78,689 vertices the 2.5 MB vertex buffer ran out before the time did. So the vertex buffer, not the CPU, sets the ceiling.

Two cases call for something else:

- **More than one coloured light on a mesh.** Light the records with `ksma_light2_pass` (an ambient colour and two coloured lights) and draw with `ksma_mesh_draw`. It also clips. `ksma_mesh_send_lit2` does the same light in the send itself, for meshes wholly in view, but it has no timing yet.
- **A scene that does not fit one vertex buffer.** Use bands (`sh4der_band.h`). They reuse the buffer several times a frame. Below that size they are slower than the overlap, because meshes that cross a band edge are sent twice.

## Every vertex routine

These are all the routines that send vertices, including the ones a game would not choose. Pick by what your vertices need.

How to read the cost column:
- **console**: timed on a Dreamcast.
- **model**: cycles a vertex in the SH-4 interpreter's model, where every memory read hits the cache. A model figure compares routines with each other; it is not a time on a console.
- A cost "a frame" is a whole-frame CPU time from a console test, with culling and the other work of the frame in it.

| Routine | Header | Lit | Textured | Transforms | Clips | Sends to | Cost |
|---|---|---|---|---|---|---|---|
| `ksma_meshr_lit_send_ta` | `ksma_mesh_ram_lit.h` | Yes: one light and ambient, in the send | Yes | Yes | No | Store queues | model 18.25 cycles; console: 69,795 vertices in 21.7 ms a frame with the cut meshes |
| `ksma_meshr_lit_send_ram` | `ksma_mesh_ram_lit.h` | Yes, as above | Yes | Yes | No | RAM, for a later DMA | no figure |
| `ksma_meshr_send_ta` | `ksma_mesh_ram.h` | No: baked colours | Yes | Yes | No | Store queues | model 12.34 cycles |
| `ksma_meshr_send_ram` | `ksma_mesh_ram.h` | No: baked colours | Yes | Yes | No | RAM | model 12.34 cycles |
| `ksma_meshr_send_ram2` | `ksma_mesh_ram.h` | No: baked colours | Yes | Yes | No | Two RAM buffers at once | model 13.99 cycles |
| `ksma_mesh_draw` (strip order) | `ksma_mesh.h` | No: baked colours, or colours from `ksma_light2_pass` | Yes | Yes | Yes | Store queues | console: 13.8 ms for a 50,802-vertex map; model 24 cycles on its fast path |
| `ksma_mesh_draw` (indexed) | `ksma_mesh.h` | As above | Yes | Yes | Yes | Store queues | console: 20.7 ms for the same map |
| `ksma_mesh_send` | `ksma_mesh.h` | No: baked colours | Yes | Yes | No | Store queues or RAM | console: 13.7 ms for the same map (inside `ksma_mesh_draw`) |
| `ksma_mesh_send_lit` | `ksma_mesh_lit.h` | Yes: one light and ambient, in the send | Yes | Yes | No | Store queues or RAM | console: 32.7 ms a frame for about 40,000 vertices; model 44 cycles |
| `ksma_mesh_send_lit2` | `ksma_mesh_lit2.h` | Yes: ambient and two coloured lights, in the send | Yes | Yes | No | Store queues or RAM | no figure |
| `ksma_light2_pass` | `ksma_light2_pass.h` | Yes: ambient and two coloured lights, written into the records | (any) | No: lights only | (any) | The mesh's own records | model 34.7 cycles |
| `ksma_strips_send`, `_capture`, `_near_send` | `ksma_strips.h` | No: baked colours | Yes | Projects vertices already in view space | Near plane, by handing back triangles | Store queues or RAM | model 144 cycles a strip of 3.2 vertices on average |
| `ksma_pvr_project` | `ksma_pvr.h` | No: baked colours | Yes | Yes | No | RAM records, sent after | console: 21.15 cycles in the cache, 58.09 out of it |
| `ksma_sqsend_ground_*`, `_model_*` | `ksma_sqsend.h`, `sh4der_sqsend.h` | No: baked colours | Ground yes, model no | No: screen-space vertices | No | Store queues | console: 159 to 246 ns a vertex, by variant and load |
| `ksma_sqsend_vtx`, `_vtx_col`, `_vtx_oargb` | `ksma_sqsend.h` | No | Yes | No | No | Store queues | model 19 cycles (`_vtx_oargb`) |
| `sh4der_apexfeed_send` | `sh4der_apexfeed.h` | Whatever the records hold | Yes | No: finished records | No | DMA channel 2 | console: 110.6 ns a vertex for records built once |
| `sh4der_band_*` | `sh4der_band.h` | (frame scheme, any sender) | | | | | console: 59,757 lit vertices at 30 fps; 69,795 missed |

The store-queue senders' figures (`ksma_sqsend_*`) come from a mix of 6,000 textured ground vertices and 5,000 untextured model vertices. KallistiOS's own `pvr_dr` sender took 191 to 228 ns a vertex in the same test.

## Numbers that hold for every routine

| What | Strip length 6 | Pieces of 2 | Measured |
|---|---|---|---|
| TA intake, a vertex | 85 ns | 132 ns | console; 142 ns for every case when the vertices are read from RAM |
| Video memory, a textured triangle | 34 bytes | 54 bytes | console |
| Video memory, a triangle with a packed colour and no texture | 23.3 bytes | 38 bytes | console |
| Video memory, a triangle with 16-bit u and v | 28.7 bytes | 46 bytes | console |
| Video memory, a single triangle | 84 bytes | 84 bytes | console |

Strip length 6 is set in the polygon header (`sh4der_dense_strip6`). `ksma_ta_bytes.h` works out these byte counts for a mesh.

## Store queue or DMA

The SH-4 can write vertices to the TA itself, through the store queues, or write them to RAM and let DMA channel 2 carry them.

| Vertices | Store queues | DMA channel 2 | Use |
|---|---|---|---|
| Built once and sent unchanged many frames | 143.2 ns a vertex | 110.6 ns a vertex | DMA (`sh4der_apexfeed.h`) |
| Built every frame | 154.1 ns a vertex | 225.8 ns a vertex (written to RAM, then sent) | Store queues |

All four are console figures. Vertices that change every frame cost more by DMA, because writing them to RAM costs as much as writing them to the TA. That is why the recommended path sends through the store queues. DMA channels 1 and 3 stop the CPU while they run and are not used.

## Pitfalls

- **Model cycles are not console times.** The interpreter's model assumes every read hits the cache. Compare routines by their model figures, and plan a frame with console figures.
- **The vertex buffer fills before the CPU runs out.** In dense scenes the ceiling is video memory. Charge every mesh with `ksma_ta_budget_take` before it is sent. A frame that overfills the buffer leaves the TA broken until the chip is reset.
- **No routine without clipping can draw a mesh the near plane cuts.** Pair every fast sender with `ksma_mesh_draw` for those meshes.
