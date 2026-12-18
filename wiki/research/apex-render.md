---
title: Apex Render, overlapped design for 90,000 lit triangles at 30 fps
tags: [research, design, sh4, pvr, budget, overlap]
updated: 2026-12-18
sources: [wiki/research/fast-vertex-path-bench.md, wiki/research/fast_vertex_path_sh4_pvr2_review.md, wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-bus-dma.md, wiki/hardware/ledger-sh4.md, wiki/hardware/ledger-video.md, wiki/research/pvr-bugs-as-features.md, wiki/research/post-pvr-tricks.md, third_party/sega-docs/DreamcastDevBoxSystemArchitecture.pdf, KallistiOS kernel/arch/dreamcast/hardware/pvr/, third_party/kosmaths/include/ksma_mesh.h, dc-render-research notes]
---
# Apex Render: an overlapped design for 90,000 lit triangles at 30 fps

**What you will learn:** how the Dreamcast's four busy parts (the SH-4 CPU, the bus into the graphics chip, the tile accelerator (TA) and the pixel stages (ISP and TSP)) can all work at once on one frame, where each one has to wait for another, and how to remove each wait. It also gives the budget for 90,000 textured triangles a frame and the realistic ceiling.

**Who it is for:** the person who will write the render loop and the KallistiOS change that goes with it. To draw dense meshes in a game, use [Dense lit meshes](../methods/dense-meshes.md) instead.

**How to read the numbers.** Each number carries one label:

| Label | Meaning |
|---|---|
| MEASURED (ledger row) | Taken on a real console. The row name is in brackets, for example PVR-009. |
| DOC (section) | Taken from the Sega system architecture document, with the section or page. |
| KOS (file) | Read from the KallistiOS source, with the file name. |
| COMMERCIAL | Taken from the binary notes in `dc-render-research`. Those notes come from static reading, not from running the games. |
| MODEL | Output of the host scripts in `J:\dev\kosmos-scratch\apex\`. The model's inputs carry their own labels. |
| ESTIMATE | A guess that a console test must confirm. |
| OPEN | Not known. The experiment list names the test. |

## The frame as a timeline

The diagram shows two things at once: when each unit is busy, and when it waits. The steady state is one frame of 33.3 ms (30 fps), with the 90,000-triangle scene split into three bands (horizontal strips of the screen, 160 lines each) and two parameter sets (the video memory each band is written into). Time runs left to right, one character is one millisecond, and the digits are band numbers.

```
time (ms, from 333)  333       343       353       363       373       383       393
                           |         |         |         |         |         |         |
SH-4 CPU            gggggggg000000111111ww2222222....gggggggg000000111111ww2222222....gggg
TA in/bin           ........000000111111+.222222+............000000111111+.222222++.......
PVR render          22222.........0000000011111111222222222........00000000111111112222222
set A               22222.........11111111111111111..........00000000000000222222222222222
set B               ........0000000000000022222222222222222........11111111111111111......
screen              F................................F................................FF..
```

| Mark | Meaning |
|---|---|
| `g` on the CPU lane | Game logic: input, animation, culling, sound. |
| digit on the CPU lane | Building that band's vertices and writing them to the TA with the store queues. |
| `w` on the CPU lane | The CPU has nothing else to do and waits for a parameter set to be free. |
| digit on the TA lane | The TA takes and bins that band's vertices. |
| `+` on the TA lane | The end-of-list tail: the TA finishes the band's list. |
| digit on the PVR lane | The pixel stages draw that band from its set. |
| digit on a set lane | The set is busy from the start of the band's build until its render ends. |
| `F` on the screen lane | A frame goes to the screen at a 30 fps refresh. |

The point of the diagram: the CPU, the TA and the PVR run at the same time, on different bands. The CPU is building band 2 while the PVR draws band 1 and the TA bins band 0 of the next frame. The frame is limited by the screen's 30 fps refresh, not by one unit in turn.

The picture comes from `apex_timeline.py` (MODEL). The costs in it are the ones in the budget section below.

## The rule of this design

Every unit must work on something at every moment. A frame then costs the largest of the unit times, not their sum.

The current bench does the opposite. It does the CPU work for a frame, waits for the render to finish, and only then starts the next frame. Its numbers show it: 13.8 ms CPU, 14.1 ms PVR wait, 28.0 ms frame (MEASURED, [fast-vertex-path-bench](fast-vertex-path-bench.md)). The CPU and the PVR could each have done their 14 ms in parallel, so a frame near 14 ms is possible once the wait is removed. The bench's own reviewer names the same wait ([review](fast_vertex_path_sh4_pvr2_review.md), section 2.1).

Two things decide whether the overlap works:

1. Two or more parameter sets, so the CPU can write one set while the PVR reads the other.
2. Every wait is either removed or moved into work that would otherwise be idle.

## What each unit costs per frame

Figures are for 90,000 triangles, 1.3 vertices per triangle, 10% of triangles cut by a band edge, and textured vertices. Costs come from the budget model.

| Unit | Work per frame | Share of 33.3 ms | Label and source |
|---|---|---|---|
| SH-4 game logic | 8.0 ms | 24% | ESTIMATE (game logic is not in any measurement here) |
| SH-4 build and store-queue write to the TA | 18.0 ms (128,700 vertices at 0.14 us) | 54% | 0.14 us is ESTIMATE. The store-queue run alone is 0.142 us (MEASURED BUS-003). Today's code is 0.272 us (MEASURED, bench row 4). |
| Waiting for a parameter set | 2.0 to 2.4 ms | 6 to 7% | MODEL |
| TA takes and bins the vertices | not measured | not known | OPEN. The TA's own time per vertex is not in any ledger row. |
| PVR setup per triangle (ISP and TSP setup, one per triangle per tile listed) | 18.5 ms (128,700 at 0.144 us) | 56% | 0.144 us MEASURED PVR-009. The setup is 14 cycles (140 ns) DOC 3.1.1.6. |
| PVR tile walk, whole screen | 3.2 ms | 10% | MEASURED PVR-001, PVR-004 |
| PVR textured opaque fill, whole screen | 2.0 ms | 6% | MEASURED PVR-006 (1.1 ms nearest, 2.1 ms bilinear) |
| Video memory bus, param writes and reads | about 0.3 GB/s of 0.8 GB/s peak | about 40% | ESTIMATE. The peak is DOC (100 MHz, 64 bits). The traffic is a guess to be measured. |
| Screen | one refresh every 33.3 ms | 100% | DOC (30 fps target) |

Reading the table: the CPU is busy 26 ms of 33.3 with its waits, the PVR 24 ms. Both fit. Neither is the limit at this size. The limit is the parameter buffer (below).

## Where each unit waits, and how each wait goes away

Each row is one wait. The size column is what the model or a measurement gives for that wait.

| # | Wait | Forced by | Size | Removed by |
|---|---|---|---|---|
| W1 | CPU waits for a parameter set | A set can be written only after the band that used it has rendered. With 2 sets and 3 bands, band 2 must wait for band 0's render. | 2.0 to 2.4 ms a frame (MODEL) | Three sets make the wait zero (MODEL). Two sets are kept while CPU busy plus wait stays under 33.3 ms, which it does here (28.4 ms). |
| W2 | PVR waits for the list to finish | The render can start only after the TA has the band's end-of-list. | 0.5 ms tail a band (ESTIMATE) | Build band b+1 while the PVR draws band b. The schedule above does this. |
| W3 | Sleeping wait wakes late | KallistiOS's `pvr_wait_render_done` sleeps and wakes only on the 100 Hz tick, so it returns 2.9 to 9.9 ms after the render-done interrupt (MEASURED PVR-117). | Up to 10 ms each time | The pvrx wait hook (already in the library) wakes it at once. In the CPU's set wait, poll a flag between 1 ms chunks of game logic. A poll returns 7 to 8 us after the interrupt (MEASURED PVR-117). |
| W4 | TA list switch | KallistiOS writes the TA's list registers inside the render-start interrupt, in a fixed order (`pvr_irq.c` around line 92, and the comment at its head). A wrong order raised an out-of-memory event on every switch (MEASURED PVR-223). | Overlap is lost for the switch time (ESTIMATE, a few us to tens of us) | Write each set's register image once at start-up. The interrupt then flips one state and writes only the render's tile-matrix pointer. Start the TA once per set, not once per band. Test: E7. |
| W5 | Cache flush before a DMA | Data built in cacheable RAM must be written back before the DMA reads it. Write-back costs 12.9 cycles per 32-byte line (MEASURED SH4-005). Per frame that is 4.4 MB of staged vertices, about 138,000 lines, about 8.9 ms (DERIVED). | Kills the DMA path for per-frame data | Per-frame geometry goes through the store queues straight to the TA, which bypass the cache. Static geometry is written and flushed once at load, then DMA'd from RAM every frame. |
| W6 | Two producers on one TA input | The store queues and channel 2 DMA both feed the TA's input. Whether they can run together on different lists is not known (BUS-029 is OPEN). | Unknown | One producer per list: store queues for per-frame lists, DMA for static lists, never both in one list. Test: E8. |
| W7 | Video memory bus shared by TA, pixel stages and textures | The parameter writes, the pixel stages' parameter reads and the texel reads all use the texture memory bus (100 MHz, 64 bits, DOC). | About 40% of the bus at 90,000 triangles (ESTIMATE) | Fewer re-reads (strips stay inside one band), smaller textures (16-bit or VQ), and measure first: E9. |
| W8 | Screen refresh | A frame that is ready early waits for the next refresh (idle, no loss). A frame that is late loses a full 33.3 ms step. | 0 when the frame ends inside 33.3 ms | Keep margin: the model shows each frame two refresh periods after its game logic starts (first frame at 66.7 ms). Overlap is what holds the rate, not a short frame. |
| W9 | Disc reads and texture swaps | A disc read hung while the DMA queue copied (MEASURED BUS-060). Texture swaps during play use the PVR DMA and take the bus. | Unknown | Pause the DMA queue around disc reads. Do swaps only in the PVR's idle time (8.2 ms a frame in the model). |
| W10 | Band 0 needs its frame's game logic | Game logic has to be finished before the frame's first band is built. | Forces game logic to run early | Run game logic one frame ahead (ESTIMATE). That delays input by one frame. |

### What the overlap model says about the waits

The model (`apex_timeline.py`, MODEL) runs the schedule above with the costs from the table. Results per scenario, 20 frames, 90,000 triangles unless changed:

| Scenario | CPU work per frame | CPU waits for a set | PVR idle per frame | Frame shown every |
|---|---|---|---|---|
| S1 2 sets, 3 bands, game logic fills gaps | 26.0 ms | 2.0 ms | 8.2 ms | 33.3 ms |
| S2 2 sets, 3 bands, CPU sits idle on set waits | 26.0 ms | 2.4 ms | 8.2 ms | 33.3 ms |
| S3 3 sets, 3 bands | 26.0 ms | 0.0 ms | 8.2 ms | 33.3 ms |
| S4 2 sets, 6 bands | 26.0 ms | 3.6 ms | 8.0 ms | 33.3 ms |
| S5 1 set, 3 bands (no overlap) | 26.0 ms | 17.2 ms | 19.9 ms | 43.6 ms |
| S6 2 sets, 3 bands, today's CPU cost 0.272 us | 43.0 ms | 0.0 ms | 19.7 ms | 43.6 ms |
| S7 2 sets, 3 bands, objects spread over 3 tiles each | 26.0 ms | 21.4 ms | 0.7 ms | 48.7 ms |

What this shows:

- Overlap is the whole gain. With one set (S5) the frame grows from 33.3 ms to 43.6 ms and misses 30 fps.
- Game logic one frame ahead (the filler) removes only about 0.4 ms of the 2.4 ms wait. Three sets remove the wait completely. The CPU's total of 28.4 ms still fits inside the 33.3 ms frame, so two sets hold 30 fps.
- The CPU's own cost decides everything when it is high (S6). This is why the store-queue kernel matters.
- Objects that cover three tiles make the PVR the limit (S7). Object size is a design lever, not a detail.
- The model shows each frame at the second refresh after its game logic starts (first frame at 66.7 ms). The rate holds at 30 fps, but the latency is two frames.

## Limits in order: the chain from the CPU to the screen

Each link has the number that limits it at 90,000 triangles. The chain is the order a triangle meets the hardware.

| Link | Limit | Value | Label |
|---|---|---|---|
| 1. CPU transform and store-queue write | cost per vertex | 0.14 us (target), 0.272 us (today) | ESTIMATE, MEASURED |
| 2. Bus into the TA | store-queue run, 32 bytes a vertex | 142 ns a vertex, about 225 MB/s | MEASURED BUS-003 |
| 3. TA binning | the TA's own time per vertex | not measured | OPEN |
| 4. Parameter buffer in video memory | 34.4 bytes a textured vertex, including headers and pointers | 4.4 MB a frame at 90,000; each set holds one band | MEASURED PVR-209 (derived), DOC slot 32 bytes 3.7.5.3 |
| 5. Tile lists (object pointer blocks) | one pointer per object per tile | about 24,750 pointers a frame at 8-triangle objects over 2 tiles (MODEL) | DOC 3.7.3.4.2, KOS `pvr_buffers.c` |
| 6. ISP and TSP setup | 14 cycles per triangle per tile listed | 0.144 us; 18.5 ms at 90,000 | DOC 3.1.1.6, MEASURED PVR-009 |
| 7. Pixel fill | one pixel per cycle at 100 MHz | about 100 million pixels a second; opaque textured screen 2.0 ms | MEASURED PVR-001, PVR-006 |
| 8. Screen refresh | 30 fps | 33.3 ms | DOC |

The chain has one link that binds first: link 4, the parameter buffer. That is the next section.

## The budget and the realistic ceiling

### Why two whole-frame sets fail

KallistiOS gives the TA two whole-frame sets, each with its own vertex buffer, object pointer blocks, tile matrix and frame buffer (KOS `pvr_buffers.c`, `pvr_allocate_buffers`). At 90,000 textured triangles one set's parameters are 4.4 MB. Two sets are 8.9 MB, more than the whole 8 MB of video memory. The model reproduces the measured town layout within 2% (4,630 KB against 4,554 KB free, MEASURED VID-012), so the memory arithmetic can be trusted.

### Why bands fix it

Cut the screen into three bands of five tile rows (160 lines). Each band is one list with its own set. The render draws one band through only that band's tiles. A tile-cut render takes time in proportion to the tiles it covers and keeps the picture (MEASURED PVR-092: 20 tiles in 375 us against 3,312 us for the whole list, same picture). Two band sets then hold two thirds of a frame's parameters: 3.4 MB at 90,000 (1.7 MB a set, with a 15% allowance for uneven bands), against 8.9 MB for two whole-frame sets.

Triangles that cross a band edge are sent to both bands, or cut at the edge at load time. Both add vertices. The model uses a duplication factor of 1.1 for three bands (two band edges times an 8-line average triangle height, over 160 lines, ESTIMATE). For five bands the factor is 1.33.

### Scenario table

Largest triangle count per frame at 30 fps for each limit. Textures take 3 MB unless the row says otherwise. MODEL, from `apex_budget.py`.

| Scenario | CPU limit | PVR limit | Video memory limit | First limit reached |
|---|---|---|---|---|
| A  Whole frame, textured, KOS default two sets | 138,000 | 150,000 | 42,600 | video memory |
| B  Whole frame, untextured, two sets | 138,000 | 150,000 | 73,200 | video memory |
| C  3 bands, two sets, textured | 125,600 | 136,600 | 97,000 | video memory |
| D  5 bands, two sets, textured (dup 1.33) | 103,900 | 113,000 | 140,300 | CPU |
| E  3 bands, one set (serial) | 125,600 | 49,400 (CPU plus PVR in series) | 206,400 | PVR serial |
| F  C with today's CPU cost (0.272 us) | 64,600 | 136,600 | 97,000 | CPU |
| G  C with objects spread over 3 tiles | 125,600 | 59,200 | 97,000 | PVR |
| H  C with poor strips (1.6 to 2.2 vertices a triangle) | 74,800 | 136,600 | 57,700 | video memory |
| I  C with the target CPU cost (0.090 us) | 195,300 | 136,600 | 97,000 | video memory |
| J  3 bands, two sets, untextured (16-byte vertices) | 125,600 | 136,600 | 166,800 | CPU |

Textures versus the ceiling for scenario C:

| Texture budget | Largest triangle count |
|---|---|
| 2 MB | 123,000 |
| 3 MB | 97,000 |
| 4 MB | 70,600 |
| 5 MB | 44,300 |

**Realistic ceiling:** about 97,000 textured, lit (baked) triangles at 30 fps, with 3 MB of textures, limited by video memory. The 90,000 target fits with about 7% of room on that budget. If the textures grow past about 3.3 MB, the target does not fit.

### The object-pointer check

Object pointers at 90,000 triangles: each band holds about 6,400 pointers in the KOS default layout (16-word bins, overflow 3) and needs 2,100 to 24,800 depending on object size and tiles per object. The default bins are too small for 8-triangle objects, even over 2 tiles (8,250 needed). The tuned layout (32-word bins, overflow 8) holds 28,800 per band and fits every case. The tuned layout costs about 0.46 MB across two sets.

## Architecture

### Parts

| Part | Choice | Why |
|---|---|---|
| Screen split | 3 bands of 5 tile rows | 15 tile rows divide evenly. Five bands cost more CPU and PVR time from duplicated edge triangles. |
| Parameter sets | 2 (3 for zero set wait) | Two sets give the overlap. Three remove the set wait at about 1.7 MB more video memory. Start with two. |
| Vertex path | Store queues straight to the TA for per-frame geometry | No RAM copy, no cache flush (W5). A store-queue run is the measured cheap way to move a 32-byte vertex: 142 ns (MEASURED BUS-003), against 260 ns one vertex at a time (MEASURED BUS-001). |
| Static geometry | Built at load, cut into band lists, DMA'd from RAM each frame | The DMA runs without the CPU. Its data is flushed once. Never used for a list the CPU builds each frame (W6). |
| Lighting | Baked into the vertex colour at load, with the offset colour for a second term | A per-vertex dot product costs 273 ns a vertex (MEASURED SH4-079): about 32 ms at 90,000 triangles (117,000 vertices), which does not fit. The offset colour is in the same 32-byte slot, so it costs no extra parameter bytes (DOC 3.7.5.3). |
| Opaque first | All triangles opaque or punch-through | A translucent triangle in a dense tile costs about 25 us (MEASURED PVR-009: 256 translucent triangles in one tile, 6.4 ms). |
| Strips | Long strips (6 or more triangles), one object per small region | Strip entries per triangle decide the vertex count. The commercial notes show 1.3 entries per triangle on characters and 1.6 on stages (COMMERCIAL). A strip of L triangles costs 1 + 2 / L vertices a triangle. |
| Objects | Each object covers at most 2 tiles | An object is one header and its strips, and it is listed in every tile it touches. The pixel stages set up every triangle of the object in each listed tile (ESTIMATE, from the one-tile and spread numbers in PVR-009). |

### Parameter set life cycle

Each set moves through four states. The interrupts only change states and start the next step. They never sleep.

| State | Set is used by | Left when |
|---|---|---|
| Empty | nothing | the CPU starts writing its band |
| Filling | the CPU and the TA | the TA's end-of-list arrives |
| Listed | nothing yet | the PVR starts the render |
| Rendering | the PVR | the render-done interrupt arrives, then the set is empty again |

The CPU may start filling a set only when it is empty. The PVR starts a listed set when it is idle. Both checks are one flag read each.

## KallistiOS add-on: band scenes

### What KallistiOS does now, and what it cannot do

| Current behaviour (KOS) | Limit for this design |
|---|---|
| Two TA sets, switched with `ta_target ^= vbuf_doublebuf` (`pvr_irq.c` around line 92) | Needs N sets, not two. |
| One `vertex_buf_size` for every set (`pvr_init_params_t`) | Bands need a size per band. |
| Each render flips the view to the new frame buffer (`pvr_sync_view`) | Bands of one frame must draw into one frame buffer and flip once. |
| `lists_transferred == lists_enabled` gates the render start (`pvr_irq.c`) | Counts one scene, not bands. |
| Register writes for a set happen in the interrupt, in a fixed order (`pvr_sync_reg_buffer`, `pvr_misc.c` around line 150) | Must be written once per set, not per switch. |
| Tile matrix covers the whole screen (`pvr_init_tile_matrix`, `pvr_buffers.c` around line 39) | Needs a subset tile list for a band. The format allows it: each tile entry carries its own x and y, and the last entry has bit 31 set (`pvr_buffers.c` around line 128). |
| Render-done wait sleeps to the 100 Hz tick (MEASURED PVR-117) | Fixed in the library by the pvrx hook. KOS itself is unchanged. |
| Overflow of object pointer blocks loses polygons silently at overflow count 0 (MEASURED PVR-227) | The add-on must set the overflow count and check it. |

### Proposed API

| Call | Does |
|---|---|
| `pvr_band_init(params)` | Allocates N sets (vertex buffer, object pointer blocks, tile matrix per set) and one frame buffer pair. Pre-writes each set's register image. |
| `pvr_band_begin(set, band)` | Waits until the set is empty. Starts the TA list for the band with that set's registers. |
| `pvr_band_end(set)` | Closes the TA list. The set is now filling until the end-of-list arrives. |
| `pvr_band_frame_end()` | Flips the view after all bands of the frame have rendered. |
| `pvr_band_wait_free(set)` | Polled, returns at once if the set is empty. The CPU calls it between 1 ms game chunks. |

With `pvr_init` defaults the add-on does nothing, so every current program behaves the same.

### Patch layout

| File | Change |
|---|---|
| `include/dc/pvr.h` | Band parameters in `pvr_init_params_t`, the new calls, and their comments. |
| `pvr_internal.h` | Set states and the band list. |
| `pvr_buffers.c` | Allocates N sets. Writes a band's subset tile matrix. |
| `pvr_irq.c` | The state machine: end-of-list and render-done only change states and start the next step. |
| `pvr_misc.c` | Writes a set's register image. |
| `pvr_scene.c` | The new calls. |

Size estimate: 400 to 500 lines, mostly new code, ESTIMATE. The design is meant to be sent upstream as an option that is off by default.

## Hacks, ranked by gain, with their risk

Gain is the change in the ceiling or the frame time, from the tables above.

| Rank | Hack | Gain | Risk |
|---|---|---|---|
| 1 | Remove the wait in the bench (`sh4der_pvrx_wait_idle` between frames, pvrx hook) and overlap CPU with render | Frame from 28 ms to about 14 ms (ESTIMATE from measured parts) | Low. The picture must match (shot diff). |
| 2 | Bands with two sets (scenario C) | Ceiling from 42,600 to 97,000 triangles | Medium. A KOS add-on. The picture must show no band seams. |
| 3 | Strip quality: from 2.2 to 1.3 vertices a triangle | Ceiling from 57,700 to 97,000 (VRAM) and CPU from 74,800 to 125,600 | Low. Offline tool. |
| 4 | Small objects (at most 2 tiles) | PVR ceiling from 59,200 to 136,600 | Low to medium. More headers and object pointers. |
| 5 | Baked lighting in vertex colour, offset colour for the second term | Removes a per-vertex dot product, about 32 ms at 90,000 | Visual. The lights do not move. Moving lights need a different route. |
| 6 | Fast CPU kernel (18 cycles a vertex, review section 6) | CPU from 0.272 to 0.09 us: CPU ceiling from 64,600 to 195,300. The video memory limit stays. | Medium. Needs an SH-4 assembly path and a host test. |
| 7 | VQ textures (about 2 bits a texel) | Frees video memory for parameters: 2 MB textures gives 123,000 | Image quality. Bug C28 is absent on this console (PVR-123, bug table). |
| 8 | Sprites for flat decals (64 bytes for a quad against 128 bytes as a strip) | Halves the bytes for flat quads | Flat colour only. Not lit per vertex. |

## Contradictions with the 90,000 target

| What | Where | What it means |
|---|---|---|
| The Sega document says 1 million polygons a second, for 100-pixel triangles | DOC (system architecture, hardware specification) | At 30 fps that is 33,000 triangles a frame. The target is about 2.7 times that. The figure is for large triangles, which are fill-bound. At 90,000 triangles the average visible triangle is at most about 3.4 pixels, so the setup (14 cycles) is the limit, not the fill. The target does not contradict the chip, but it does contradict the headline figure. |
| No title in the notes budgets more than about 37,000 strip vertices a frame | COMMERCIAL (racing title notes) | The target needs about 129,000 vertices. No example in the notes reaches it. |
| Two whole-frame sets cannot hold 90,000 textured triangles | MODEL | Bands are required. |
| 16-bit texture coordinates do not save parameter bytes | DOC 3.7.5.3 (type 4 is still a 32-byte slot) | Do not count on them to save memory. |
| Untextured vertices measured at about 20 bytes, not the 32-byte slot in the Sega table | MEASURED PVR-130 (KOS figure) | Unexplained. Test: E3. |
| Per-vertex dynamic lighting | MEASURED SH4-079 (273 ns a vertex) | Does not fit at 90,000. Bake it. |

## Experiments, smallest and safest first

No experiment is sent to the console in this phase. Each one needs a code review before it is sent, and each run ends with the console back in dcload-ip.

| # | Test | What it proves | Pass when |
|---|---|---|---|
| E1 | Done: budget model and overlap model (host only). | The numbers in this page. | Reproduces the town layout memory within 2%. |
| E2 | The bench, with the wait removed between frames (rank 1). | W3 and W8: how much overlap really gains. | Frame near 14 ms, picture matches the serial run. |
| E3 | Send N textured and N untextured triangles, read the KOS buffer reading. | Bytes per vertex in the parameter buffer (the 34.4 and 20 figures, and the 32-byte discrepancy). | Byte count per vertex within 5% of the model. |
| E4 | The same triangle count with objects of 1 tile, 2 tiles and 6 tiles. | The setup-per-tile model behind W-link 6 and the object rule. | Render time scales with tiles listed. |
| E5 | Three band passes into one frame buffer (subset tile list), against one full pass. | The band mechanism: picture and time. | Same picture within a few pixels, band times add to about the full time. |
| E6 | Set wait: polled flag against the sleeping wait. | W3: the late-wake cost in the new loop. | Polled wait returns within 10 us of the interrupt. |
| E7 | Per-set register images, switching sets at each band, with overflow count set. | W4: no out-of-memory events on the switch. | Zero switch events (MEASURED PVR-223 is the reference). |
| E8 | Store-queue writes into RAM, then DMA of that RAM, with the CPU working at the same time. | W5 and W6: whether DMA and CPU overlap, and the CPU cost of staging. | DMA finishes, CPU time per vertex stays near the direct path. |
| E9 | Same scene textured and untextured, PVR time against parameter bytes. | W7: video memory bus share. | Time scales with bytes as the model says. |
| E10 | 90,000 triangles, 3 bands, 2 sets, overlapped, screen and timing. | The whole design. | 30 fps, picture matches a reference, no lost polygons. |

## Changes to KallistiOS, and what else is needed

| Need | Where | Status |
|---|---|---|
| Band sets and the subset tile list | KOS add-on (above) | Design only |
| Band-aware overflow sizing | KOS add-on: set the overflow count per band | Design only |
| Fast fused transform and store-queue send, per band | `ksma_mesh.h` (existing fused path) plus a band list | Existing path measured at 272 ns a vertex; the 18-cycle kernel is ESTIMATE |
| Load-time band split with edge clipping | KOSMOS Maths, new `ksma_` routine, host test | Not written |
| Object tile span (for the object rule) | KOSMOS Maths, load time | Not written |
| Baked lighting into colour words | KOSMOS Maths colour helpers | Check `ksma_colour.h` first; not written |

### SH4ZAM

The existing routines (`shz_mat4x4_transform_vec4`, `shz_invf` and `shz_invf_fsrra`, `shz_sq_memcpy32`) cover the transform, the reciprocal and the store-queue copy. No SH4ZAM routine fuses a transform with a store-queue send, so the fused kernel is a KOSMOS Maths routine. SH4ZAM itself is not changed.

## Reading the notes that were not checked

What was read: the wiki's PVR and store-queue pages, the hardware ledgers (PVR, bus and DMA, SH-4, video), the Sega system architecture PDF (text extracted with `pdftotext` to `J:\dev\kosmos-scratch\apex\sega_arch.txt`, sections 2.6, 3.1, 3.7 and the register list), the KallistiOS PVR sources named above, the KOSMOS Maths mesh header, and the commercial notes.

What was not checked: the TA's own time per vertex (OPEN), the TSP setup cache's key (the Sega text does not say what it is keyed on), the ch2 DMA and store-queue overlap (OPEN), and the video memory bus load (ESTIMATE). No console run was made, so every MEASURED figure here is an older one from the ledgers.

## Files

| What | Where |
|---|---|
| Budget model | `J:\dev\kosmos-scratch\apex\apex_budget.py`, output in `apex_budget_out.txt` |
| Overlap model and timeline | `J:\dev\kosmos-scratch\apex\apex_timeline.py`, output in `apex_timeline_out.txt` |
| Lookahead check | `J:\dev\kosmos-scratch\apex\lookahead_check_out.txt` |
| Sega architecture text | `J:\dev\kosmos-scratch\apex\sega_arch.txt` |
