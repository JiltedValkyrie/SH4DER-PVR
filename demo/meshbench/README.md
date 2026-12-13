# Mesh spike

A console test of four things about sending a real mesh to the PVR. The mesh is the first 170 triangles of the wagon model in `demo/models`, lit once by a fixed light. The result prints as text when the program is built with `--netrun`, and on pages otherwise.

| Row | Question | What is compared |
|---|---|---|
| 1 | Is the operand cache's 8 KB RAM faster than ordinary cached RAM for the transformed mesh? | The SH-4 time per frame to turn 16 copies, pack them to 16-byte vertices and send them, with the packed vertices in each place |
| 2 | Are intensity vertices cheaper than packed ARGB? | Send time, time until the list closes and render time for the same 16 lit copies |
| 3 | Does splitting large triangles help? | The same 24 screen-filling triangles sent whole, split 2 x 2 and split 4 x 4: send time, list time, render time, full-pool events, vertex bytes |
| 4 | How does a torch beam look and cost on big triangles? | Lit per vertex on whole triangles; lit per vertex on triangles split 4 x 4; a per-pixel beam (a beam texture sent with intensity vertices, with a bump pass) on whole triangles; the same beam with packed ARGB vertices; and the beam as one quad over its circle on screen, added over the scene after the bump pass, at one depth so the texture does not bend and with no fade with distance; and that quad dimmed by each surface's distance, built in the PVR's secondary colour buffer (black under the circle, each surface's fade at its own depth, times the beam texture, then added onto the picture), so the background stays dark |

The list time is from the start of the scene to the return of the call that closes the list. The send stalls when the tile accelerator's input is full, so it follows the accelerator's time. It is not a timestamp taken inside the accelerator.

Row 4 holds each variant on screen for three seconds after its measured frames, with its name in the top left corner, so a video capture of the console can catch it. It also prints how far the PVR's perspective correction moves the beam texture from where a torch at the eye would put it, in texels of the 64 by 64 beam texture.

## Build

    python demo/meshbench/build.py --tag <new tag> [--netrun]

A build made with `--netrun` starts dcload-ip again on exit (see `tools/netload/sh4der_netrun.h`). The copy of dcload-ip is in network test ELFs only, never in a disc or in the library; dcload-ip has its own licence.
