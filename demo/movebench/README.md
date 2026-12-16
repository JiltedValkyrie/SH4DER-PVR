# Moving-object benches: spike 2, lit props

This page describes spike 2, the bench for lighting many moving props. The program is
`spike2_props.c`. It is built with `build.py --spike 2`. The build compiles this spike's
functions aligned to 32 bytes (`-falign-functions=32`), and no other spike is built that way.

## What the bench draws

256 open barrels (see `mb_scene.h`) turn and orbit the camera, as they do in spike 3. Each
barrel is 550 vertices when sent. The vertex budget of one frame holds about 74 barrels, so the
rest are counted as "no room" and not sent. Every row prints how many barrels were drawn.

Each frame, every barrel:

1. gets its world matrix, and XMTRX is set to View x World;
2. is classified by `ksma_mesh_classify`:
   - wholly in view: fast path, lit and sent;
   - cut by the view's edges: clipped path, lit in C on a copy and drawn by `ksma_mesh_draw_with`;
   - outside the view: culled and not sent.

## The lights

Both lights are given in view space and moved into each barrel's own space every frame.

| Light | Direction (view space) | Colour (red, green, blue, 0 to 1) |
|---|---|---|
| Key | 0.48, 0.64, -0.6 (the direction the barrels' baked shade uses) | 0.75, 0.70, 0.60 |
| Fill | 0, 1, 0 (straight above) | 0.10, 0.16, 0.26 |
| Ambient | none | 0.12, 0.12, 0.14 |

For each vertex, the normal is dotted with each light's direction. A light pointing away from
the surface adds nothing. The sum is clamped to 1 for each colour channel.

## The rows

Each row runs twice, in order: pass 1 runs rows 2.0 to 2.6, then pass 2 runs the same seven rows
again. Pass 2 shows whether a row's numbers hold on a second run. Its row lines, results and
screenshots say "pass 2".

| Row | Name | What happens for each barrel that is in view | What it proves |
|---|---|---|---|
| 2.0 | Unlit send | `ksma_mesh_send` sends the barrel's own records. No light is worked out and nothing is copied. A clipped barrel is copied and drawn by `ksma_mesh_draw_with`, as in the other rows. | The floor for the lit rows: the cost of sending the barrels with no light at all. |
| 2.1 | Light pass | The barrel's records are copied. A separate C loop then sets the colour of each copied vertex. The copy is sent with `ksma_mesh_send`. | The cost of a light pass as a separate step over the vertices. |
| 2.2 | Fused | One C loop copies each record and sets its colour in the same step. The copy is sent with `ksma_mesh_send`. | The cost of the same light done in one loop, with no second pass over the vertices. |
| 2.3 | Lit send | `ksma_mesh_send_lit2` sets each colour as the vertex is sent. XMTRX holds Screen x View x World. No copy is made. The light moves into the barrel's space by XMTRX: transpose, transform the two directions, transpose back. | The cost of lighting inside the send, with no copy and no C pass. |
| 2.4 | Lit send, transpose | As 2.3, but the two directions move into the barrel's space with SH4ZAM's `shz_mat4x4_transform_vec3_transpose`, which takes the barrel's world matrix. | Whether the one-call transpose is cheaper than the XMTRX transpose. The view has no rotation, so the 3 x 3 part of View x World is the world's own. |
| 2.5 | Light2 in place | `ksma_light2_pass` writes the colour of each vertex straight into the shared barrel mesh's own records, in one SH-4 loop. No copy is made. The View x World matrix is loaded again, then the mesh itself is sent with `ksma_mesh_send`. A clipped barrel is lit the same way and drawn by `mb_draw_mesh`. | The cost of a light pass that writes the records in place, with no copy. |
| 2.6 | Light2 copy | The barrel's records are copied with `shz_memcpy32`. `ksma_light2_pass` then sets the colour of each copied vertex in one SH-4 loop. The copy is sent with `ksma_mesh_send`. | The cost of the same light pass with the copy, set against 2.5. |

Rows 2.1 to 2.6 use the same header rule as 2.0: a barrel's header is sent only when the material
changes.

Rows 2.3 and 2.4 differ only in the light setup: how the two light directions move into each
barrel's space. The light setup runs once per barrel, and its time is printed on each row as
`light setup us`.

A clipped barrel takes the C copy path in rows 2.0 to 2.4 and 2.6, because `ksma_mesh_send_lit2`
does not clip and the copy rows copy the barrel first. Row 2.5 lights a clipped barrel in place
and draws the mesh with `mb_draw_mesh`. So the rows 2.3 and 2.4 are not lit sends for every
barrel; the clipped count on each row shows how many took the copy path.

Row 2.5 rewrites the colour words of the shared barrel mesh before each send. A game must not
queue a send of the same mesh with another light until that send has gone, because the next light
would overwrite the colours the queued send still needs.

## What the result lines show

- `barrels that fit a frame`, at start: the vertex budget divided by one barrel's send count plus
  its header.
- `barrels drawn ... (no room ..., culled ...), clipped ...`, on each row: the last measured frame.
- `light check`: the key light's object-space sum over the barrels sent in that frame. The same
  barrels should give the same sum on each row. Row 2.0 has no light, so its sum is 0.
- `light setup us`: the time for the light setup of each barrel, averaged over the measured
  frames. Row 2.0 has none.
- `cycles a vertex`: the row's SH-4 time per frame (the `cpu us` on the row line) times 200 (the
  SH-4 clock in MHz), over the vertices sent per frame. The second figure takes row 2.0 of the same
  pass off first, so it is the cost the light adds. Whole cycles, integer maths, printed once at
  the end of the row.

## Pictures

Each row takes a screenshot after it finishes. Pass 1 names them `s2-row2-0` to `s2-row2-6`.
Pass 2 names them `s2-row2-0-p2` to `s2-row2-6-p2`. All names are in the screenshot folder.

The copy and lit pictures (2.1 to 2.6) should match closely. Row 2.0 has no light, so its colours
differ. Row 2.0 of pass 2 also draws the colours that row 2.5 left in the shared records.

Rows 2.3 and 2.4 compute the screen position with one matrix multiply in the send, so their
pictures can differ from 2.1, 2.2, 2.5 and 2.6 by a few units in the last place of each
coordinate.

## Pitfalls

- Each row takes the same 30 warm-up frames and 240 timed frames as the other benches.
- The light directions and colours are chosen for the bench. They are not taken from a game.
- Row 2.5 leaves its colours in the shared barrel records. Row 2.0 sends those records as they
  are, so from pass 2 on it draws the last lit colours. Its cost is the same.
- The props are culled first. The vertex budget then caps how many fit a frame, so the "no room"
  count is part of every row's result.
