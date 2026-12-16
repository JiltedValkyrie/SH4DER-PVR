---
title: Fast vertex path, bench report
tags: [research, sh4, pvr, vertex, bench]
updated: 2026-12-15
sources: [third_party/kosmaths/include/ksma_mesh.h, demo/submitbench/README.md]
---
# Fast vertex path: performance claim and how to check it

For an independent reviewer. It states what is claimed, how it was measured on a real Dreamcast, the numbers, what the numbers do not show, and how to repeat the runs.

## The claim

On a dense test map, a new mesh send path for the SH-4 cuts the CPU time of drawing the map from about 35 ms to about 14 ms a frame, and the frame time from about 48 ms to about 28 ms. It draws the same picture.

## What the new path is

A one-call mesh draw (`ksma_mesh_draw`, in KOSMOS Maths) that replaces the usual transform, cull and send steps for meshes that are wholly in front of the near plane:

- One pass per vertex: load, transform (`ftrv`), reciprocal (`fsrra`), write straight to the store queue that feeds the PowerVR's tile accelerator (TA). Three vertices are in flight at once.
- Back faces are dropped by the PowerVR (culling mode clockwise), not by the CPU.
- Each vertex is a 32-byte record with its TA command already stored in it, so there is no per-strip loop.
- Meshes whose bounding sphere touches the near plane go through the existing clipping path.
- Two mesh layouts: strip-ordered (shared vertices stored twice; faster; more RAM; the default) and indexed (each vertex stored once; slower; less RAM).
- The reciprocal is chosen at build time: `fsrra` (default) or the `fdiv` instruction.

## The files, with an example of each

### The test map: two files the bench reads at start

`geometry.dcb` (1.6 MB), magic `DCBS`. Little-endian, 32-bit words unless noted.

| Part | Size | What it holds |
|---|---|---|
| Header | 128 bytes | Magic, counts of materials, chunks, vertices and indices, the map's bounding box, and the offset of each table below |
| Materials | 16 bytes each | Texture number (or none), kind (0 opaque, 1 blended, 3 punch-through), two-sided flag |
| Chunks | 48 bytes each | Material, first vertex and count (at most 4096), first index and count |
| Vertices | 32 bytes each | `x y z u v`, two unused words, `argb` colour |
| Indices | 16-bit | Strips: each a count, then that many vertex numbers local to its chunk |

Example, one strip of five vertices in the index list: `5, 0, 1, 2, 3, 4`. The next strip starts right after it.

`textures.pak` (588 KB), magic `DCBM`. An 8-byte header, then 32-byte entries (texture tag, offset, size, side length, PowerVR texture format byte, vector-quantised flag), then the texture data. A texture is one square side.

The bench cuts every chunk into batches of at most 256 vertices at load, so every row draws the same batches.

### The new path's records (`ksma_mesh.h`)

One vertex record, 32 bytes, aligned to 32:

| Field | Type | Meaning |
|---|---|---|
| `x y z` | 3 floats | Position in model space |
| `u v` | 2 floats | Texture coordinates |
| `argb` | 32-bit | Vertex colour |
| `cmd` | 32-bit | The TA command, stored in the record: `0xe0000000` (vertex) or `0xf0000000` (last vertex of a strip) |
| `spare` | 32-bit | Unused |

A mesh is the records, the strip list, a bounding sphere (centre and radius) and a form:

- Strip-ordered (default): the records are in send order. A vertex shared by two strips is stored twice. The kernel reads the records in a straight run and needs no index.
- Indexed: each vertex is stored once. The strip list holds 16-bit indices into the records, as in the map file.

Both forms give the same words to the TA. `ksma_mesh_bake()` builds either form once, at load time.

## The other project's path (row 6)

This is the vertex send path of another project (`draw3d_pvr_mesh_batched` in its `draw3d.c`). It is run in the bench because it solves the same job.

- Vertices are 32-byte records `{flags, x, y, z, u, v, argb, oargb}`, aligned to 32. The records nearly match ours.
- Pass 1: it transforms and projects every vertex with the matrix register (`ksma_pvr_project`) into a scratch buffer of 2048 + 256 records. The 256-record offset keeps the output off the cache lines the source uses.
- Pass 2: it reads the scratch records back through the strip index lists and sends them with one store-queue burst per run (`ksma_sqsend_model_batch`).
- At load, strips of equal length are grouped into runs `{length, number of strips, first}` that share one index array, so the send loop runs once per run.
- No near clip and no per-triangle cull. The project only uses it for meshes whose bounding sphere clears the near plane. The PowerVR drops back faces. A batch over 2048 vertices is refused.
- Each vertex is stored once and transformed once. The cost is one extra 32-byte write and read in RAM per vertex.

In the bench the adapter converts each batch into those records and strip lists, with the same culling header per batch. Batches that need clipping (11 of 521) go through the clipping path of the new code, because that path does not clip. The run logged: 0 batches over 2048 vertices, 0 stub calls, 137,373 vertices classed fast and 137,373 sent by this path, 0 refused.

The two designs differ in one way. The new fused path makes one pass and writes straight to the store queue, so a vertex shared by two strips is transformed twice in the strip-ordered form. The other path makes two passes but transforms each vertex once. In the bench the indexed form of the new path and the other path land within 0.3 ms of each other on CPU time (20.7 and 21.0 ms). The strip-ordered form is 7.2 ms faster, for more RAM.

## How it was measured

- Hardware: one Dreamcast with a Broadband Adapter, programs sent through dcload-ip. Times are taken on the console and printed back through dcload. They are not from an emulator.
- Test program: a bench that draws one map eight ways. Every row draws exactly the same batches (at most 256 vertices each, 521 batches, 42 materials, 41 textures). Each row runs 30 frames to settle, then 240 measured frames, and prints the mean.
- Columns: CPU time (the SH-4's time per frame to cull, sort, transform and send all three lists), PVR wait (time waiting for the previous frame's render), frame (time from one frame to the next). The bench does not wait for the screen refresh, so the frame time is a raw time, not a display rate. The bench also waits for each render to finish before it starts the next frame's CPU work, so the frame time is the CPU time plus the PVR wait (35.1 + 12.6 = 47.7 ms in row 1, 13.8 + 14.1 = 28.0 ms in row 4). A program that overlaps the CPU work of frame N+1 with the render of frame N would see a frame time near the larger of the two, not their sum. That case has not been measured.
- Rows 1 to 3 are the old path with different ways of sending a vertex. Row 4 is the new path, strip-ordered. Row 5 is the new path, indexed. Row 6 is a mesh path from another project (it projects every vertex into a scratch buffer, then sends from it), run through a small adapter on the same batches.
- Tile lists: opaque lists of 16 words with 3 extra sets (KallistiOS's default). With 0 extra sets the PowerVR lost whole tiles on this map (the picture had holes), so those runs are not used for comparison.

## Results (ms per frame, 240-frame mean, FSRRA build, console run)

| Row | Path | CPU | PVR wait | Frame | Frames per second |
|---|---|---|---|---|---|
| 1 | old, direct render | 35.1 | 12.6 | 47.7 | 20.9 |
| 1b | old, store queue sender | 36.2 | 12.6 | 48.9 | 20.4 |
| 2 | old, cache scratch area | 32.7 | 12.6 | 45.4 | 21.9 |
| 3 | old, pinned cache lines | 41.0 | 12.6 | 53.6 | 18.6 |
| 4 | new, strip-ordered | 13.8 | 14.1 | 28.0 | 35.7 |
| 5 | new, indexed | 20.7 | 13.7 | 34.5 | 28.9 |
| 6 | other path (scratch buffer, two passes) | 21.0 | 13.7 | 34.8 | 28.7 |

A second, earlier run of the same rows (same map, same tile lists) gave row 1 CPU 35.3 ms, row 4 CPU 13.4 ms, row 5 CPU 20.2 ms: the run-to-run difference is about 0.4 ms.

Frame time as bars (one character is 1 ms; the 30 fps line is at 33 ms, the 60 fps line at 17 ms):

```
1  old, direct render      ###############################################  47.7
3  old, pinned lines       #####################################################  53.6
5  new, indexed            ##################################  34.5
6  other path              ##################################  34.8
4  new, strip-ordered      ############################  28.0
                           |               |               |
                           0               17              33 ms
```

CPU time as bars (one character is 1 ms):

```
3  old, pinned lines       #########################################  41.0
1  old, direct render      ###################################  35.1
6  other path              #####################  21.0
5  new, indexed            #####################  20.7
4  new, strip-ordered      ##############  13.8
```

Other results:

- Picture: old path against new path, two fixed views, 307,200 pixels each. View 0: 23 pixels differ (13 ignoring differences of 24 or less per channel). View 120: 245 differ (41). The differing pixels are scattered single pixels, no runs or edges. Strip-ordered and indexed give identical pictures (0 differ). Culling direction was checked on the shots: nothing is missing and nothing is inside out.
- Reciprocal: `fdiv` against `fsrra` on the new strip path, 13.5 ms against 13.7 ms CPU (an earlier run with the 0-extra-sets tile lists). No difference worth a choice, so `fsrra` is the default.
- TA errors: the parameter, bin and input error counters read 0 in every row. The ISP counter (the PowerVR's parameter cache filling inside a tile) did not: it read 904 to 911 events over the 240 measured frames in every row of the runs above (about 3.8 a frame), and the program's pass/fail check does not look at it. In the runs with 0 extra tile-list sets the ISP counter read 0, and those runs lost whole tiles.
- Debug build: the same program built with its asserts on ran all rows with no assert and no crash.

## What the numbers do not show

- One console, one map, one program. The map is a test map that is not in the repository.
- The old rows are the bench's own walker, written for the comparison. They are not the code of a shipped program, so the gain in a real program is not shown.
- The units differ. Old rows report triangles the CPU kept (16,314). New rows report vertices sent, headers included (50,802), and send every triangle of each batch, leaving back faces to the PowerVR. The PowerVR does more work on the new rows; the PVR wait column shows it. The frame time already includes that.
- Only the map draw is measured: no game logic, sound, physics, characters or effects.
- The modelled cost of the loop (24 cycles a vertex for the three-in-flight form against 33 for one at a time) comes from an interpreter and is a model, not a measurement.
- Row 6 is another project's code behind an adapter built for this bench. Its result says how that code performs in this setup, not how it performs in that project.
- The cause of the picture differences was not isolated. One reading, that the two paths compute the depth reciprocal differently, is doubtful: in the `fsrra` build both the old row and the new row use `fsrra`. A reviewer's alternative reading is that the old rows clip against five planes and the new fast rows against one, that the old clipped triangles use `shz_invf`, and that the old walker breaks a strip at every back face. None of these has been checked yet.
- A first bench build crashed on the console. The cause was the bench's own results structure, not the new path: on this compiler a 64-bit integer is only 4-byte aligned, so a structure holding one was not 8-byte aligned and a fast clear instruction faulted. It is fixed and the debug build's asserts caught it.

## What a reviewer could check

1. That every row draws the same geometry and the same culling (read `demo/submitbench/submitbench.c`: one list of batches feeds every row).
2. That the timers cover the same work in every row (the code between the frame's start and its end).
3. That the picture really matches (run `tools/shotdiff.py` on the two shots, or look at the diff images).
4. Whether the PVR wait difference is explained by the extra triangles the new rows send.
5. Whether a second run on another console, or another map, gives the same ordering.
6. Alignment and register handling in the assembly loops (the FPSCR is saved, cleared and restored; 8-byte moves are on 8-byte addresses; store queue targets are on 32 bytes).

## Where things are

| What | Where |
|---|---|
| New path, headers and tests | `third_party/kosmaths/include/ksma_mesh.h` and `tests/` in the KOSMOS Maths worktree (branch `wip/fast-mesh`, new files not yet committed) |
| Bench | `demo/submitbench/` in a worktree (branch `wip/mesh-bench`, not yet committed); its `README.md` lists every row |
| Programs, console logs, picture shots and diffs | Kept outside the repository, with the test map. Ask the author for them |

To repeat a run: send the program with `dc-tool-ip -t <console address> -x <file.elf>`, started from a drive where `/pc/j/...` maps to the folder holding the map files. The program prints its table through dcload and shows it on screen, then returns the console to dcload-ip by itself.
