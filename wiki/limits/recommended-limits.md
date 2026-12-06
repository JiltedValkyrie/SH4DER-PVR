---
title: Recommended limits
tags: [limits]
updated: 2026-12-06
sources: [wiki/hardware/, demo/psm/bench/NOTES.md, demo/psm/ROUTE_AB_NOTES.md, README.md 'The sh4dow effect']
---
# Recommended limits

**What you will learn:** the limits we recommend when you use this library on a real Dreamcast, and how sure we are of each one.
**For:** anyone setting up a project with SH4DER-PVR, and any agent tuning a scene.

Every limit is one of two kinds:

- **PROVEN**: a MEASURED number from our console backs it, and the ledger row is named.
- **ADVISED**: it is our best judgement, but no measured number backs it yet. The test that would prove it is named.

All PROVEN limits rest on one console. Each row shows how many runs back it, but the count does not decide the label: a limit is PROVEN when a MEASURED number backs it, and where a repeat run that would make it firmer is cheap, the row names it. A limit worked out by arithmetic from a measured cost says so.

## How to read the tables

- The SH-4 is the Dreamcast's CPU, and the PVR is its graphics chip. The TA is the tile accelerator, the part of the PVR that takes the triangles you send. A tile is a 32 × 32 pixel square of the screen. KOS is KallistiOS, the Dreamcast's operating system library.
- us means microseconds, ns means nanoseconds, and "cycles" are SH-4 clock cycles.
- AO is ambient occlusion, the darkening of corners and creases where little light arrives. The town is the market-square shadow demo, and route A, route B and route AB are its three shadow methods (see [scenes](scenes.md)).
- The Backing column gives ledger rows. Each ID such as PVR-092 or SH4-066 is one row in the hardware ledger for that part (`wiki/hardware/`). IDs that start with Q are entries in [open questions](../open-questions.md), and "errata" entries (such as K7 and K8) are numbered notes in the project's errata list.
- A name followed by a tag in brackets, such as Shadow chain with measured edges [c4b], is a test program and its short build tag. Short tags such as h1, h2, s2, s3 and s7 also name test programs.

## Hard rules (seen on a real console)

These are faults that the console showed and an emulator hid. If you break them, the console draws garbage or stops.

- Test every triangle with `sh4der_tri_area_ok` before you send it. A triangle with no screen area draws bright lines (PVR-080).
- Test every polygon header with `sh4der_poly_hdr_ok`. A header that was never compiled ends the list (PVR-081).
- Keep every 4-byte access aligned. Code that writes colours needs a stride that is a multiple of 4 (VID-009).

## Sending and copying

| Limit | Kind | Backing |
|---|---|---|
| Send long meshes through the store queues in runs (batches of vertices written back to back), not by calling `pvr_prim` once for each vertex: 142 ns for each vertex against 260 ns. **But measure your own mesh:** the screen-warp effect's mesh ran 6 % slower sent in runs (973 ns against 914 ns), for a reason not yet known, so the warp sends its mesh with `pvr_prim` and its pixelate pass in runs. | PROVEN (the TA test in h1 and h2, and the warp's pixelate pass: two runs, one console); the warp-mesh exception is OPEN | BUS-001, BUS-003, BUS-004 |
| Never put the source and the destination of a copy or a transform an exact multiple of 16 KB apart. It cost up to 8.5 times as much. The projection in Shadow chain with measured edges [c4b] ran 2.2 times faster once its arrays were placed apart. | PROVEN (h2, Full compare chain on a console [c4] and Shadow chain with measured edges: three runs, one console) | SH4-031, SH4-032, SH4-046, SH4-048 |
| Copy RAM to RAM with `shz_sq_memcpy32` or `sq_cpy` (150 MB/s), or with `shz_memcpy` (132 MB/s), not with `memcpy` (63 MB/s). | PROVEN (h2: one run, one console; repeat: h2's copy test in a later image) | SH4-030 |
| Use `mat_transform`, not a C loop of single SH4ZAM calls: 13.16 cycles for each vertex against 28.67. Our `ksma_xmtrx_project_point3_batch` is 5.7 to 6.0 % slower than `mat_transform` when the data is in the cache, and 5.5 to 7.3 % slower when it is not, so it has no measured gain. | PROVEN (`mat_transform` and the C loop: h2, Sun-ray walk timing bench [ray1] and Sun-ray walk timing, clock checked [ray2], three runs; the batch: Sun-ray walk timing bench and Sun-ray walk timing, clock checked, two runs; one console) | SH4-020, SH4-022, SH4-050, SH4-065 |
| Do not keep a lookup grid in OC-RAM (the SH-4's operand cache switched to act as RAM, 8,192 bytes) in a frame that also transforms vertices. The cache left for ordinary RAM access is halved, the vertices cost 6.8 % more, and the variant that interleaved the grid work in slices was slower overall. | PROVEN (Sun-ray walk timing bench and Sun-ray walk timing, clock checked: two runs, one console) | SH4-054, SH4-063, SH4-012 |
| A DMAC (DMA controller) copy in burst mode holds the SH-4 for the whole copy. For a copy in the background, use cycle-steal mode, which leaves 84 % of the SH-4 free for other work. | PROVEN (h2, and h1 for BUS-032: one console) | BUS-031, BUS-032 |

## Reading back

| Limit | Kind | Backing |
|---|---|---|
| Never read video memory one pixel at a time through its uncached address inside a hot loop (3.7 MB/s). Copy it with PVR-DMA (38 MB/s), or read it through the cached address after calling `dcache_inval_range` first (38.7 MB/s). | PROVEN (h2: one run, one console) | SH4-040, SH4-041, BUS-021 |
| Before every read of video memory through the cached address, invalidate the cache for that range. Without it, 238 of 256 lines read stale data. Never write through that address. | PROVEN (h2: one run, one console) | SH4-006 |
| Copy a map to RAM before you read it at random: 20,000 scattered reads took 12.9 ms from video memory and 2.8 ms from RAM. | PROVEN (spike s2: one run, one console) | SH4-042 |
| Do not move data that changes every frame through sound RAM: it transfers at 5.0 to 5.7 MB/s, so 32 KB costs 6.5 ms. Sound RAM suits data that is made once or rarely. | PROVEN (the rates, h2: one run, one console; the 6.5 ms is arithmetic on them, and one 32 KB copy to texture memory measured 6,511 us) | AICA-020, AICA-021, AICA-023 |

## Render targets

| Limit | Kind | Backing |
|---|---|---|
| Render a target 2 rows taller than the map you need, because the last 32 bytes arrive one render late. | PROVEN (spike s3: one run, one console) | PVR-021 |
| Turn dithering off while you draw into a target that holds codes (numbers stored as colours, such as depth codes), and turn it back on afterwards. | PROVEN (spikes s2 and s3: two runs, one console) | PVR-022 |
| Keep a render target to at most 480 rows under KOS. | PROVEN (spike s3: one run, one console) | PVR-026 |
| Keep a 16-bit depth code below 16,384 (that is, to 14 bits) if the code must come back exactly. | PROVEN (spike s3: one run, one console) | PVR-024 |
| Budget at least 3.2 ms of PVR time for a render target pass, whatever its size, when the pass is rendered through the screen's whole tile list. | PROVEN (320 × 240 in Shadow test by blending layers [c1]; a 128 × 128 map in Full compare chain on a console: 3,312 us, and 3,311 to 3,314 us in four more lines of that test's results; one console) | PVR-004, PVR-092, PVR-100 |
| Render a small target through a tile list cut to the tiles it covers. The 128 × 128 map fell from 3,312 to 375 us and the 320 × 240 mask from 6,130 to 3,760 us, with the same picture. | PROVEN (one run, one console); the library's own passes do not use it yet (Q54) | PVR-092 |
| Start the target of pl4nar (planar reflection) at 256 × 128. In the car runs, the target's size did not change the PVR time of the mirror pass (3.20 to 3.31 ms, PVR-174 and PVR-175, MEASURED, one console). Measure the mirror pass before you cut the size. | ADVISED | The test that would prove it: fill in the pl4nar cost table at 128 × 64, 256 × 128 and 512 × 256 with the mirror pass's PVR time, with no key pressed during the run (`demo/pl4nar/AGENT_WORKFLOW.md:60-71`) |

## Fill

Fill is the PVR's work of painting pixels.

| Limit | Kind | Backing |
|---|---|---|
| Count 3.1 ms of PVR time for each full-screen translucent layer at 640 × 480. At 30 fps that is about 9 layers before anything else is drawn (arithmetic). | The layer cost is PROVEN (h1 and Shadow test by blending layers: two runs, one console); the count of layers is an ESTIMATE | PVR-002 |
| Do not let translucent triangles pile up in one tile. 256 of them in one tile took 6.4 ms, but only 82 us when spread out. Spread particles out, and cap the number of overlapping quads. | PROVEN (h1: one run, one console) | PVR-009 |
| Use mipmaps (pre-shrunk copies of a texture) on any texture that is drawn smaller than its own size. Without them, a texture shrunk 16 times cost 21 times as much as one drawn at its own size. | PROVEN (h1: one run, one console) | PVR-008 |
| Limit light pools and halos by distance. They are translucent layers, so their cost is translucent fill. | ADVISED | The test that would prove it: a town or street scene with pools on and off, comparing the PVR render time from `pvr_get_stats` |

## Shadows

| Limit | Kind | Backing |
|---|---|---|
| In Full compare chain on a console, build the values Q from the window edges that the program measures at boot, not from a cosine table. The bias is a small nudge to the compare that keeps a lit surface from shadowing itself, and b0 is the base part of that bias, in depth codes. With the measured edges the ground showed 0 acne (false shadow speckle on lit surfaces) at every b0 from 0 to 3. With the cosine table it needed b0 1.5. | PROVEN (ground alone, one sun; Shadow chain with measured edges and Shadow chain with polled waits [c4g]: two runs, one console) | PVR-102, PVR-103, PVR-116 |
| In Full compare chain on a console, with the measured edges, set b0 (the base part of the bias) between 0 and 1. Acne was 0 at every b0 from 0 to 3 in both scenes at two sun positions. A higher b0 only trades a few edge pixels for real shadow that is shown lit (under 0.1 % of the mask). | PROVEN that b0 from 0 to 3 gives 0 acne (two suns, one run, one console); the choice of 0 to 1 is ADVISED | PVR-119. Test: a third sun (Q57) |
| For the mask of Full compare chain on a console, use the 1555 route (the 1555 pixel format). The punch-through route (the PVR's alpha-tested polygon list) gives the same pixels but costs 14 to 18 % more PVR time. Use punch-through only where its alpha test is needed, for example to join compares (Q58). | PROVEN (the cost, two suns; Shadow chain with measured edges and Shadow chain with polled waits: two runs, one console); the join is ADVISED | PVR-105, PVR-116 |
| Budget a ray through a height grid at 22 cycles for each grid cell it crosses plus 74 cycles for each ray (76 at worst), not the thesis's figures of 12 to 16 for each cell plus 30. | PROVEN (Sun-ray walk timing bench and Sun-ray walk timing, clock checked: two runs, twelve fits, one console; the two constants are this page's fit to the MEASURED cycles for each ray) | SH4-052, SH4-059 |
| Budget a ray-triangle test at 33 cycles when every ray shares one direction (each triangle is prepared once, 64 bytes for each triangle), and at 62 cycles for any direction. Both figures assume early outs (the test stops as soon as the answer is known) and triangles in the cache. If the triangles are not in the cache, measure. | PROVEN in the cache (one run, one console, 96 triangles); a town-sized set is ADVISED | SH4-066. Test: TOWN-085 |
| Time work with the cycle counter, not with `timer_ns_gettime64`. The nanosecond clock jumps by 2.5 ms each time it reloads, about once a second, so any interval that spans a reload reads 2.5 ms too long. But the cycle counter stops while the CPU sleeps inside a KOS wait. To time a whole frame (wall-clock time), use the nanosecond clock with the 2.5 ms step taken out. | PROVEN (the step: one run, one console, and predicted from the KOS source; the sleep: one run, one console; repeat: Shadow chain with polled waits, test 8 again) | SH4-057, SH4-067 |
| Where a frame waits for the render-done event on every frame, turn the pvrx hook on (`sh4der_pvrx_wait_hook(1)` after every `pvr_init`) and wait through `sh4der_pvrx_wait_idle()`, as [PVR extras](../effects/pvrx.md) describes. The wait stays KOS's own sleeping `pvr_wait_render_done`, woken at once by the hook; nothing polls. On its own, KOS's sleeping wait wakes only on the 100 Hz tick, so it can return up to 10 ms late for each pass. In Shadow chain with polled waits, polling the event instead (the version the library no longer uses) took the frame from 39.9 to 23.3 ms. **Where the wait is rare, it gains nothing:** in the town the wait happens on about one frame in six, and when it was polled, route B was unchanged, route A was 3 ms slower, and the worst waits were only halved. The woken wait has one console result of its own: a waitpoll frame fell from 24.96 to 16.64 ms (MEASURED, one console, one run, build wp7). | The sleeping wait's lateness and the polled gain are PROVEN for Shadow chain with polled waits (two runs, one console: PVR-117, PVR-133); PROVEN that polling did not pay in the town (one run, one console: PVR-136); the woken wait is the owner's decision of 2026-11-28, with the one waitpoll result above and the demos' own runs NOT RUN; why route A slowed when polled is OPEN (Q79) | PVR-117, PVR-133, PVR-136, errata K8 |
| **Sky AO from the shadow map (method 2): budget 1.8 ms of SH-4 time, 1.2 ms of PVR time and 68 KB of TA data for each direction** of occlusion, for about 1,160 caster triangles drawn on both sides. In the town, K = 4 directions added 10 ms to the frame (SH-4 +9.8 ms, 2.4 ms for each direction). Draw **only one side** of each triangle once the casters are known to be closed shapes whose triangles all wind the same way (Q78). That costs about 1.3 ms of SH-4 time, 0.75 ms of PVR time and 34 KB for each direction (DERIVED). The depth union (combining the directions' depths) buys nothing: it fails, and with one side it saves no PVR time. | PROVEN (Sky shadow overlap and cost [ao0] and Town corner shading, three ways [ao1]: one run each, one console; the one-side figures are DERIVED); one side is ADVISED until Q78 | PVR-127 to PVR-130, PVR-135, SH4-071 to SH4-073 |
| **Baked AO (method 1) costs almost nothing while the program runs.** Storing one occlusion byte for each vertex changed the town's frame by under 0.6 ms (53.2 → 53.4 ms with the camera still), and it left the frame of Room shading, four ways [ao4] unchanged (27.9 ms before and after, in route A). Applying the byte to the vertex when drawing costs 32 to 44 ns for each vertex. Pay for the baking when you build or load: tracing 64 rays for each vertex against exact shapes took 254 ms for 2,142 vertices and 393 ms for 2,544 vertices. Prefer it for anything that does not move. | PROVEN (Town corner shading, three ways and Room shading, four ways, build d: two programs, one run each, one console) | PVR-135, PVR-138, SH4-073, SH4-076, SH4-077 |
| **Every extra render-to-texture pass costs about its whole PVR time in the frame, and at least about 3.3 ms, even at 128 × 130.** The hens' target M in Room shading, four ways, build d (576 vertices) added 3.5 ms to the frame, and the split's second shadow target added 7.1 to 10.2 ms. Draw small extras (the movers' AO tiles, an inset) into a target you already render, or cut the pass to its tiles (PVR-092). **The 3.3 ms is the cost of the whole tile table, not of the pixels:** cut to 4 × 5 tiles, the same pass took 344 us (s7, PVR-156). | PROVEN that the passes add their time (two runs, one console); the remedy is ADVISED until Q82 | PVR-004, PVR-139 to PVR-141, PVR-152, PVR-153, PVR-156 |
| **AO shows where the ambient light dominates.** The owner saw it only in the CLAY look (ambient light 0.72, sun 0.30), not in the COLOUR look (0.50, 0.50). Spend AO where a scene is in shade, indoors or overcast, or exaggerate it. In direct sun with colour it is not seen. | ADVISED (the owner's eyes, one run; Q86) | PVR-145 |
| **Use lightmap quads (flat quads textured with a baked light map) for flat surfaces that need AO.** In room C, one half of the room drew 4,268 vertices (83 KB of TA data, estimated) with lightmaps, against 6,680 vertices (147 KB) with AO stored in the vertices, at a cost of 64 KB of textures. Use lightmaps where the TA is running short. | ADVISED (the counts are exact; the frame difference, 19.3 against 20.2 ms, is from one run) | PVR-138, PVR-142 |
| Bake static shadows onto static surfaces (the sun bake) at load time, or spread over several frames in slices, never inside a single frame: the bake took 152 ms on the console. | PROVEN that a bake does not fit in a frame (152 ms; one run, one console); how to slice it is ADVISED | SH4-070 |
| Do not rely on the town's estimate of TA use as a limit. At an estimated 74 % of the buffer, route A's vertex buffer overflowed (PARAM) on every frame, and on route B the estimate read 21 % under KOS's count. Town HUD, no debug texture [hud1c-3] shows it again (754 KB estimated at the full 1,024 KB, PVR-149). Count the PVR's PARAM events (KOS does not report them, errata K7), or watch KOS's "used" figure reach the whole buffer. The OPB events are not a count of overflows until Q81's proof test. Send the HUD (the on-screen text) in a way that an overflow cannot cut: when the text was sent first, the HUD stayed whole (PVR-150). | PROVEN that the estimate is no limit (route A overflowed on every frame at an estimated 74 %; one run, one console, three binaries); counting the PARAM events is ADVISED; sending the HUD first is PROVEN at one view (PVR-150, one run) | PVR-121, PVR-122, PVR-149, PVR-150 |
| **One skinned hero (an animated character with 1,660 triangles and 33 bones) drawn with every pass costs 18.8 ms a frame on the clay set and 23.7 ms in a furnished room. The opaque pass alone holds 60 Hz.** The shadow is the most expensive pass (+4.80 ms of PVR time, +1.98 ms of SH-4 time), so budget for it first. | PROVEN (two runs, one console; s7 repeats within 0.15 ms) | PVR-146, PVR-147, SH4-079, PVR-159, SH4-084 |
| **Run each agent's sweep of the grid on a timer tick, not on every step.** The hens' grid sweep, run on a 100 ms tick, cost 5,392 cycles a step for 4 hens and 36,328 for 16 hens. Run on every step it cost 49,810 and 221,541 cycles. A naive sweep is dearer again, by 6 to 36 times. | PROVEN (two runs, one console; s7 within 5 %) | SH4-080, SH4-085 |
| **When you report a stretch of a run (a segment), quote its mean frame time, not its largest frame.** Town corner shading, clay view [ao1c] was run twice. The means repeated within 0.1 ms in all six segments, while the largest frame moved by up to 10.5 ms (87.3 → 97.8). | PROVEN (two runs, one console) | PVR-148 |
| **Cut a small render target's tile list to the tiles it draws.** The 128 × 128 target M in Room shading, four ways took 3,256 us of PVR time through the screen's whole tile table (20 × 15 tiles of 32 × 32 pixels), and 344 us when cut to its own 4 × 5 tiles (128 × 160 pixels), with the same texels. | PROVEN for that target and that cut (one run, one console) | PVR-156 |
| **Lighting vertices with a point light on the SH-4 costs about 1.17 us for each vertex.** Lighting 3,883 vertices took 4.5 ms and pushed the room in Lamp with a lit shade [ao-lamp] from 16.2 to 20.6 ms. Light only the vertices that the lamp reaches. | PROVEN (one run, one console) | SH4-083, PVR-157 |
| **Opening a punch-through list and then drawing nothing in it costs about 45 us of PVR time each frame.** A punch-through lamp shade (96 triangles) ran with no hang beside the user clip (the PVR's screen rectangle that limits drawing). | PROVEN (one run, one console) | PVR-157 |
| **The street map of the Street car demo [pl4m], build c5, is limited by the SH-4, at about 110 ms a frame with the reflection and 69 ms without it. The mirror pass takes about 41 ms of SH-4 time, and the target's size does not change that.** Cut the map's per-vertex work before you tune the target. | PROVEN (one run, one console); the per-vertex cost is an ESTIMATE | PVR-160, SH4-086 |
| Draw QR codes on a result page at 8 pixels for each module (one dot of the code) by default. 6 pixels is safe. At 4 pixels, with six codes on a page, a second photo is needed to read them. Also print the numbers as text. | PROVEN for 8 and 6 px (every code read; one run, one console, one television, one phone; repeat: another television); printing the text beside the code is ADVISED | VID-014 |
| **Do not cast shadows to infinity.** In the town at draw distance INF with all casters, route A ran at 18 fps and route B at 13 to 14 fps. Limit the casters to the shadow map's square, and set a shadow draw distance. | PROVEN that INF with all casters misses 30 fps in that view (one run, one console, HUD photos; PVR-108 to PVR-113); the remedy is ADVISED | Town photos (see [scenes](scenes.md)). Test: sweep the demo's CASTERS and DRAW DISTANCE rows and log SH-4 time, PVR time and fps |
| Route B (the SH-4 fills a depth map) cost 40 to 44 ms of SH-4 time in the town view, so do not use it for a whole town at 30 fps. | PROVEN (one view, one run, one console; the automatic run of test disc s1, at another view, ran route B at 42 to 45 ms, SH4-069) | PVR-112, PVR-113 ([scenes](scenes.md)) |
| Use a shadow map of at most 256 × 256 for route AB. A 512 × 512 map needs 13.7 ms just to download when the download is ended by its interrupt (14.8 ms when polled), and it cannot render past row 479. | PROVEN (s3 and h2: one run each, one console) | PVR-026, BUS-021 |
| **Soft character shadows: shade at most N characters, and only those within R metres of the camera.** N and R are not yet known. | **OPEN** | See the bench request below |
| Drop the soft character shadows' foot cones past 20 units of camera distance (they fade from 18). | ADVISED (the library's default, not measured) | `README.md`, 'The sh4dow effect' (line 1794) |

The render-done wait row, in one picture. The picture shows the sleeping wait against the polled one that was measured; the library now wakes the sleeping wait at once instead of polling.

![The render-done wait over one frame, sleeping against polled](../images/render-wait-poll.svg)

What the picture shows (Shadow chain with polled waits, its tests 8 and 8b, 60 frames each, one console, one run, 2026-11-25, PVR-117, closes Q53):

- With KOS's sleeping `pvr_wait_render_done`, the render-done interrupt comes at the end of each render, but the wait returns 4,645, 2,929 and 9,940 us later (for the map, the mask and the screen). It returns on the next 100 Hz tick, and the frame is 39.9 ms, which is 4.00 ticks of 9,983 us.
- With the event polled in that test, each wait returns 7 to 8 us after its interrupt, and the frame is 22.4 to 22.6 ms, mean 23,264 us, which is 42 % shorter (MEASURED).
- Where the SH-4's own work sits between the waits is DERIVED.
- With both waits polled in that test, about 1 frame in 5 still takes about 26.5 ms (OPEN, Q69).

The picture places the SH-4's work between the waits (the 2.05, 0.94 and 0.13 ms gaps). That placing is **DERIVED**, not measured. The waits, the interrupt times and the frame lengths are MEASURED (PVR-117).

### Bench request: soft character shadows, N casters × R metres

**Question:** how many characters (N), within what distance (R), can the soft character shadows shade each frame within a budget of 3 ms of SH-4 time?

**What we have:**

- Six characters with 84 shadow columns and 5,406 vertices took 14.70 ms before column lists were used and 4.5 ms after. The author of the original timed this on one console, with no date given. It is REPORTED, and it is not from our console (README.md, 'The sh4dow effect', line 1759).
- Timings of packed lists exist as emulator numbers only. They are REPORTED, and "emulator, not evidence" (README.md, 'The sh4dow effect' (line 1761)).
- The original budget was 14 casting limbs for each character and the six nearest characters in each frame (README.md, 'The sh4dow effect' (line 1755)). That is a choice, not a measured limit.

**Proposed test:**

- Make a benchmark disc image with placeholder characters at known vertex counts: 1, 2, 4, 6, 8 and 12 characters, each with 14 columns.
- Place the characters at 5, 10, 20 and 40 m.
- With the cycle counter, time the `sh4dow_*` prepare step and the vertex pass separately, for both the plain list path and the packed path.
- Print the vertex count and the ms for each frame, for each N and R.
- Run it on one console, then run it a second time.

**Result:** a PROVEN row in the [SH-4 ledger](../hardware/ledger-sh4.md) and a filled-in row in this table.

## Effects

| Limit | Kind | Backing |
|---|---|---|
| Look effect: keep the eye's gain (its automatic exposure) between 0.4 and 2.0. Past that, RGB565 shows bands. | ADVISED (the author's eye) | `README.md:1219`; test: a photo of a ramp at gains 1.5, 2.0 and 2.5 |
| TAA (temporal anti-aliasing): never give the previous frame a weight above 0.9. | ADVISED | `include/sh4der_taa.h` top comment |
| Never use the trail effect and the ca (chromatic aberration) effect at the same time, because they share one stride register. | Hard rule (one register) | VID-003 |
| With AA 2X, scale the screen's x coordinate exactly once (in the torch effect). | Hard rule (design) | VID-010 |

### Ray-triangle kernel (raytri)

| Limit | Status | The test that would prove it |
|---|---|---|
| raytri is not watertight (neighbouring triangles may leave a gap): a ray through a shared edge can in principle be missed by both triangles. | ADVISED | A sweep of rays across a shared edge on the console, or a host sweep with exact arithmetic. `test/raytri_test.c` samples the diagonal only |
| `sh4der_raytri_hit` has no far limit: it answers at any distance beyond eps. A reach limit needs `sh4der_raytri_t`. | ADVISED | By construction; `test/raytri_test.c` checks the reach of `sh4der_raytri_t` |
| A NaN direction or origin misses (the numerators are NaN, so the comparisons are false). | ADVISED | `test/raytri_test.c` (edge cases) |
| `sh4der_raytri_t` takes a non-NULL `recips` counter. | ADVISED | By the caller's code; there is no test on the hot path, by design |
| The raytri time on the SH-4 (the bench's cycle figure assumes 50 cycles a test). | NOT MEASURED | The ray bench on a console |

## Related

- [Budgets](budgets.md)
- [Frame budget: practices](frame-budget.md)
- [Scenes](scenes.md)
- [Open questions](../open-questions.md)
