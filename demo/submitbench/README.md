# Submit-path bench

This bench compares four ways of getting a game map's vertices from the SH-4 to the PowerVR's tile
accelerator (the TA). Everything else is the same in every row. It is for people choosing how a
renderer should send its geometry.

The program reads a test map from the PC through dcload when it starts. The map is not in this
repository. The map is drawn the way a game draws it:

1. Each piece whose bounding box is not wholly outside the view is kept, and the kept pieces are
   drawn nearest first.
2. Each piece is transformed by `ksma_xform_vertex32`. The clip test it runs is picked from where
   the box lies: none when the box is wholly on screen, the four sides when it is in front of the
   near plane and inside the guard band, otherwise the full test.
3. One textured pass is drawn per piece, with the colour baked into each vertex sent unchanged.
   Opaque pieces go in the opaque list, cut-out pieces in the punch-through list, and blended
   pieces in the translucent list.
4. A strip walker joins consecutive triangles into one strip. A culled triangle ends the strip.
   A triangle that crosses the near plane or the guard band is clipped and sent on its own.

The camera circles the map's centre slowly.

## The four rows

Every piece is split at load time into batches of at most 256 vertices (8 KB of 32-byte vertices,
the size of the cache's scratch area), so every row draws exactly the same batches.

| Row | Name | Where the transform lands | How each vertex is sent |
|---|---|---|---|
| 1 | RAM | A buffer in RAM | Written to `pvr_dr_target` and committed (KallistiOS direct rendering) |
| 1b | SQSEND | A buffer in RAM | `sh4der_sqsend_vtx` (the library's store-queue sender) |
| 2 | SCRATCH | The operand cache's 8 KB scratch area (the cache's RAM mode) | `pvr_dr_target` |
| 3 | PINNED | A buffer in RAM | Written into a cache line held over the TA's input, then written back with OCBWB |

In row 3 the cache is indexed by address bit 25, and 8 KB of cache lines are claimed over a cached
mirror of the TA's input. Writing a line back sends its 32 bytes to the TA. Where the lines do not
hold (an emulator without the bit-25 index), row 3 sends by store queue instead and its line says
so. This is Falco Girgis's technique; see `CREDITS.md`.

## Building and running

Source KallistiOS's `environ.sh`, then:

```
python demo/submitbench/build.py --tag <new tag> --map-dir /pc/<folder holding the map>
```

`--map-dir` is the folder as the console sees it through dcload's `/pc`. The folder must hold
`geometry.dcb` and `textures.pak`. The build makes no disc. Send the ELF with `tools/netload.py`.
The program carries the network loader, so the next program can be sent to it.

## What it reports

Each row runs 30 frames to settle, then 240 measured frames, and sends one line over the network:

| Field | What it is |
|---|---|
| sh4 | The SH-4's time per frame to cull, sort, transform and send all three lists. |
| list | The TA's time to take in the lists. |
| render | The PowerVR's render time. |
| frame | The time from one frame to the next. |
| triangles | The triangles sent in the last frame. |

The first line says how many batches, materials and textures were loaded, and whether the pinned
lines held. The rows then repeat until a new program is sent.

## Pitfalls

- Portal culling is left out, so more of the map is drawn than a game with portals would draw.
  It is left out of every row alike.
- Rows 2 and 3 switch the cache mode at the start and end of every frame, and that time is counted
  in their SH-4 time.
