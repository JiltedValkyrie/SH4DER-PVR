---
title: "The Paper Dancers: a four-player rail shooter on the PVR tricks"
tags: [research, demo-plan, bakeview, bumplit, psm-route-b, cells, blobs, water, motes, emit, music, pads]
updated: 2026-12-08
sources: [include/sh4der_bakeview.h, include/sh4der_bumplit.h, include/sh4der_psm_raster.h, include/sh4der_psm.h, include/sh4der_motes.h, include/sh4der_emit.h, include/sh4der_fxbase.h, include/sh4der_cells.h, include/sh4der_blobs.h, include/sh4der_water.h, include/sh4der_mist.h, include/sh4der_music.h, include/sh4der_suite.h, tools/music_adpcm.py, demo/pvrhacks (ph_craft.h, ph_blocks.h, ph_s2.c to ph_s6.c), demo/matchlight/matchlight.c, wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-bus-dma.md, wiki/research/pvr-fixed-function-hacks.md, KallistiOS 568c3404 (sound/snd_sfxmgr.c, snd_stream.c, snd_mem.c, dc/maple/controller.h)]
---
# The Paper Dancers: a four-player rail shooter on the PVR tricks

**What you will learn:** whether a small playable game can be built from the PVR hacks disc's tricks. In it, four paper aeroplanes fly forward in formation over scrolling planets, shoot enemies and are shot at. The page says what each part costs and where it hits a limit, which library effect draws each planet, how the pads, the rules and the self-playing attract mode work, how the sound and the song are played, how high scores are kept on the VMU, and a shot list for the attract loop.
**For:** whoever builds the demo after the PVR hacks disc's scenes 6 to 12, and anyone sizing a game on these tricks. This is a plan; nothing on this page has been built.

**Status words.** FACT means read in this repository, in KallistiOS or in Sega's manual (by file and line or page). MEASURED means a console result, with its ledger row where it has one. DERIVED means worked out from those. ESTIMATE means a guess at a number. UNKNOWN means nobody has looked.

## The answers in short

| Question | Answer |
|---|---|
| Can every model be turned by baked views and lit by the PVR? | Yes, if every model stays small on screen. All models share one 64 × 128 hidden picture per frame, read back by DMA. ESTIMATE: about 40 craft-sized models plus about 60 bullet-sized ones per frame. The first limits are the hidden picture's room and the SH-4 sending the faces, not the PVR. |
| Can the planes bank (roll)? | Yes, at no cost. The roll goes into each object's screen tables instead of into the stored views (DERIVED). |
| Which shadow route, and a perspective map? | Route B: the SH-4 draws the shadow map in main memory, so the PVR gets no shadow pass of its own, and the fixed sun is what route B needs. The map is uniform, not a perspective one: the casters fly in a small group near the camera, where a map over their footprint alone is sharp. The shadows are still drawn in the screen's perspective. |
| Do only the four planes cast? | No. The planes, the enemies with the guardian's parts, and the shots cast. Each object casts a low-polygon stand-in, because baked views give screen places, not the world places a shadow map needs. |
| Super fast rain on the ocean | Use the emitter's RAIN preset at its 20 m/s limit with long, thin, untextured streaks. Motes cannot draw streaks (FACT). |
| Autorun or playable? | Playable, with one pad per plane. Players drop in; seats with no player are flown by the same autopilot that flies the attract mode. |
| Sound effects beside the song | KallistiOS can do it, but the library's music layer forbids other sound while it plays (FACT). That rule must be changed and run on a console before the demo can have both. |

## A. Every model through baked views and PVR lighting

### How a model gets onto the screen

1. **At load**, each model kind's corners are baked into three 256 × 256 palette textures (x, y and depth). Each corner gets its place from 16 turns × 9 tilts (`sh4der_bakeview.h`, FACT). Each face's normal becomes one texel of a 32 × 32 bump texture (`sh4der_bumplit.h`, FACT).
2. **Each frame**, every object in the air gets two things in the same hidden render target (an off-screen picture the PVR draws into):
   - one row quad per row of its corners. The texture filter blends the four nearest stored views, giving each corner's screen code.
   - one bump quad over its faces' texels, which writes each face's light level (half-Lambert by default) into one pixel.

   Doing both in one target is DERIVED. The disc's scenes use one target per trick.
3. **After that render**, the SH-4 reads back only the corner codes by DMA. It places each corner with two table look-ups per axis and sends the faces that face the eye. Each face takes its light pixel from the target as a texture, multiplied by its paint colour (FACT, both headers).

### The limits

| Limit | Value | Source |
|---|---|---|
| Corners and faces in the key textures | 15 blocks across × 28 rows = 420 corners in total, shared by every model kind; the bump texture holds 1,024 faces | DERIVED from `sh4der_bakeview_layout` and the 32 × 32 bump texture |
| Video memory for all models | x, y and depth textures 3 × 64 KB = 192 KB, bump texture 2 KB, target 16 KB (32 KB if two are kept for the one-frame-late form) | DERIVED |
| Precision on screen | 64 codes per axis, so a corner lands on a grid of radius ÷ 32 pixels: 1.25 pixels for a model 40 pixels in radius | FACT (`SH4DER_BAKEVIEW_CODES`), DERIVED |
| Size on screen | Under about 80 pixels in radius before the single perspective per object bends it; under about 40 pixels before the corner grid shows | FACT (wiki/effects/bakeview.md), DERIVED |
| Depth | One perspective (1/w) per object; the depth texture gives each corner its depth inside the object, so faces of one model still sort | FACT |
| Roll | Not in the stored views as built | FACT (`sh4der_bakeview.h`) |
| Faces pointing down | The bump texel cannot hold a normal below the horizon. Faces like that get one level from a second quad (`sh4der_bumplit_flat`). | FACT |
| Dithering | Off while the target is drawn | FACT |
| Palette format | ARGB8888 for the whole chip while baked views are used, so every palette texture in the scene is read that way | FACT |

**Roll at no cost (DERIVED).** `sh4der_bakeview_angles` already splits an object's turn into yaw, pitch and roll. A roll is a turn of the finished corners in the screen plane. Each corner's screen x is `xx[code_x] + xy[code_y]`, and its y works the same way. So turn the two slopes the tables are built from (`jx`, `jy` of `sh4der_bakeview_screen`) by the roll angle before building them. The look-ups stay two additions per axis. A host test against the true projection proves it before the console sees it. That test is not a layer on screen.

**Sizes to design for:** planes 24 to 40 pixels in radius, enemies up to 48, bullets 6 to 12. A large guardian is built from several small parts, each its own object.

### Cost for four players with their shots and the enemies

The design caps are 4 planes, 12 enemies, 4 pickups, a guardian of 6 parts, 32 player shots and 24 enemy shots.

**Room in the hidden picture.** A plane-sized model of 29 corners takes 6 slots of 16 pixels (two rows each of x, y and depth). A bullet of 6 corners takes 3. That makes 26 × 6 + 56 × 3 = 324 slots, at 4 slots per 64-pixel row: 81 rows (DERIVED). The light pixels fit in the 47 rows below: 26 × 48 + 56 × 8 = 1,696 of 3,008 pixels (DERIVED). **Target: 64 × 128 RGB565, 16 KB.** Only the top 81 rows come back: 10.4 KB by DMA, about 0.3 ms at the layer's 37 MB/s (FACT for the rate, DERIVED for the time).

**SH-4 time per frame (ESTIMATE).**

| Work | Per object | For the caps above |
|---|---|---|
| Angles, filter cell and five 64-entry tables | about 7 µs | 0.6 ms |
| Corner look-ups | under 1 µs | under 0.1 ms |
| Faces that face the eye, sent at 245 ns per vertex (BUS-054, MEASURED) | about 15 µs for a plane, 3 µs for a bullet | 0.6 ms |
| Shadow stand-ins turned | about 1 µs | 0.1 ms |
| Total for the models | | about 1.5 ms |

The shadows' depth map and the compares at the ground's points are SH-4 work too (section B). Nobody has timed them on a console (UNKNOWN).

**PVR time per frame (ESTIMATE).**

| Pass | Time | Basis |
|---|---|---|
| The models' target | about 0.4 ms with its tile table cut to its 8 tiles; about 3.2 ms without the cut | PVR-092 and PVR-004 (MEASURED) |
| The screen: sky, ground, models | 3 to 4 ms | ESTIMATE |
| The shadowed cells over the ground | only the cells a shadow falls on, untextured | DERIVED |
| Weather | about 1 ms | ESTIMATE |
| Each full-screen blend layer | about 3.1 ms | PVR-002 (MEASURED) |

That totals 9 to 13 ms with one blend layer. Sixty frames per second (16.7 ms) is in reach only if the blend layers cover part of the screen. Thirty is safe. Measure the first build before choosing.

**Most models per frame (ESTIMATE): about 40 plane-sized and 60 bullet-sized.** The 64 × 128 target's corner rows fill first. A 64 × 256 target doubles the room for 16 KB more and about 0.3 ms more read-back. After that the SH-4's face sending, about 20 µs per plane-sized model, is the limit.

**Do not stall on the read-back.** Use the one-frame-late form (wiki/effects/bakeview.md, Variants). This frame's corners come from last frame's read-back, so the SH-4 never waits for the models' render. Keep two targets and two sets of tables.

**A saving worth taking.** An enemy shot shaped as a round orb looks the same from every side, so a camera-facing quad (`sh4der_spark_quad`) draws it with no baked view. Keep baked views for the shots that have a shape (paper darts, shards).

### Sending the quads through the store queues

KOSMOS Maths (`third_party/kosmaths`) now has a textured store-queue send that carries its own offset colour word (`ksma_sqsend_vtx_oargb` in `ksma_sqsend.h`, FACT). It writes the same eight words as `ksma_sqsend_vtx`, except that the offset colour is copied from the caller. That is exactly what a PVR lighting quad needs, because its light sits in the offset colour of every corner (`sh4der_bumplit_quad`, FACT). The baked-view row quads carry no offset colour, so the existing `ksma_sqsend_vtx` already fits them.

**Is it worth it here?** At the design caps above, the hidden picture takes about 1,730 vertices per frame. That is 324 row quads (26 plane-sized models × 6 rows, 56 bullets × 3) and about 108 lighting quads, 4 vertices each (DERIVED). On the console, `pvr_prim` took 245 ns per vertex, and the store-queue senders between 159 and 246 ns per vertex, one console and one run each (BUS-054 to BUS-056, MEASURED; a later byte check had its timings voided). So the most these sends could save is about (245 − 159) × 1,730 ≈ 0.15 ms per frame (DERIVED, best case). That is far under the 1 ms per frame a change must win before a console A/B is worth running.

So no speed test is planned. If the demo already sends through the store queues, the lighting quads can use `ksma_sqsend_vtx_oargb` to keep one send path, inside a direct list only (never a vertex-DMA list, FACT `ksma_sqsend.h`). The new tree walk (`ksma_bsp.h`) has no use here: the game has no BSP tree.

### Watch the TA

Four players firing send many vertices. Watch the TA's error counters (`sh4der_pvrx_ta_errors`) on every run. Give `pvr_init` a larger vertex buffer if the parameter-full event (bit 2) appears.

## B. Route B shadows on the ground

The ground shadows use route B: the SH-4 works the shadows out in main memory, and the PVR only darkens the ground where a shadow falls. The PVR already carries most of this game's work (the models' hidden picture, the lava's pictures, the screen), and route B gives it no shadow pass of its own. Route B needs a light that does not move, and the game's sun is fixed.

**How it works (`include/sh4der_psm_raster.h`):**

1. Each frame, every caster's stand-in triangles are drawn on the SH-4 into a small depth map in main memory. For each texel the map keeps how near the sun the nearest caster is.
2. The map covers a square of ground under the formation, placed where the planes' shadows fall. Its centre moves by whole texels, so shadow edges do not crawl as the ground scrolls.
3. A grid of points over that square is compared with the map. A point with a caster between it and the sun is in shadow. Each point gets one byte, from lit to fully shadowed, softened over the four nearest texels.
4. Only the grid's cells with a shadowed corner are sent to the PVR: untextured, in the translucent list, their colour multiplied over what is already on the screen. A shadow fades out before the square's edge instead of being cut by it.

**The uniform map.** The map is uniform, not a perspective map (a project decision). Every caster flies in a small group a few metres ahead of the camera, so a map that covers only the formation's footprint is sharp where the shadows are. The shadows still sit on the ground in perspective, because the grid's cells are drawn with the screen's own camera. A held perspective map also changes its size, not just its place, at each step (FACT, `sh4der_psm.h`); on a ground that never stops scrolling that would show as shimmer (DERIVED).

**What casts.** The planes, the enemies with the guardian's parts, and the shots. Pickups cast nothing. Baked views give each model's places on the screen, not in the world, so each object also has a small stand-in outline of a few triangles, turned on the SH-4 by its yaw, pitch and roll. A banking plane's shadow narrows, and a barrel roll's shadow flickers.

**The curved world.** The square lies inside the flat middle of the curved ground, so its points are not lowered. On the ocean the grid lies on a plane just over the highest crest, so no swell hides the shadow.

**Fixed sun.** The light never moves, so the map's fit is kept (the STATIC LIGHT notes in the headers). The only change is the square scrolling by whole texels.

## C. The planets of The Paper Dancers

**The look.** The PVR hacks disc's flat, loud colours: few colours per level, each a solid block, strong complements, no textures on the models. Each level keeps the paper planes ivory with one paint colour per player (`phc_mat_rgb` in `ph_craft.h` is the start).

| Level | Ground | Sky and air | Colours (hex) |
|---|---|---|---|
| **Ice caps** | Voronoi floes (`sh4der_cells.h`, as Ice Floes): 32 points into a 256 × 256 target, its seams from the fog table as dark water channels | a gradient sky, a mist bank on the horizon (`sh4der_mist.h`, 12 slices, 48 triangles) | ice F4FBFF, floe edge 7FE3FF, water 1B3A8C, seam 0B1440, sun FF7AA8 |
| **Lava planet** | metaballs (`sh4der_blobs.h`, as Lava Pool): 12 blobs in two 256 × 256 targets, the pool and a rim at a lower threshold | a dark violet sky, embers rising | crust 2A0F3D, rim FF3B1F, pool FFC23B, glow FFF3A0, sky 3B0A5C |
| **Ocean planet** | waves (`sh4der_water.h`) on a coarse grid (the ocean demo's PERFORMANT mesh: 2,016 triangles); light rings where rain hits (the bump unit, as the light ring scene) | storm grey-blue, super fast rain | sea 0E5A8A, crest 6FE7FF, foam FFFFFF, sky 39466B, rain C8F4FF |
| **Spore garden** (suggested) | Voronoi cells as moss tiles, light rings as pulsing spores, the palette burn for a colour wave | pollen motes | moss 2BD96B, cell wall 0F3D2E, spore FF4FD8, sky FFE66B |
| **Storm top** (suggested) | above the clouds: mist slices as the cloud floor, no ground shadows (a shadow needs ground) | bolts (`sh4der_bolt.h`) inside the clouds | cloud E8E4FF, shade 7A6FD0, bolt FFFFFF, sky 1A1446 |

**Draw the cells once per level, not every frame.** The cell picture tiles: `sh4der_cells_wraps` draws edge points again across the edge (FACT). So render it once at the level's start and scroll its texture coordinates on the ground. Ice Floes repeats every 14 m and scrolls at 1.6 m/s this way (FACT, `ph_cells.h`). The blobs move, so they are drawn every frame, or every second frame to halve their cost (DERIVED).

**Video memory per level (DERIVED):**

| Level | Targets |
|---|---|
| Ice caps | cells 128 KB |
| Lava | two blob targets 256 KB |
| Ocean | ring bump texture 32 KB |
| Every level | models 16 to 32 KB, key textures 194 KB (the shadows' depth map is in main memory) |

Only one level's targets are loaded at a time.

### Blending ideas

Every idea below is on the fixed-function list (`wiki/research/pvr-fixed-function-hacks.md`), with its line there:

| Idea | What it does in the game | Notes |
|---|---|---|
| Negative layer (`wiki/research/film-negatives.md`) | rings grow from a downed guardian; one enemy flips to a negative when hit | Every pixel under three flips per second: rings start more than one second apart |
| Screen blend (:129) | glow on the lava without washing it out | one full-screen layer, about 3.1 ms |
| Destination × destination (:129) | deepens colours: night falls on the ocean level | |
| Three-layer subtract (:129) | a cut-out bite in the sky when the guardian enters | |
| Palette burn (:104, :371) | the spore garden's colour wave; a plane flashing its paint when hit | Write the palette only between renders |
| Fog mode 2 and table curves (:112, :404) | the ice level's bands of colour by distance; heat haze bands on lava | One fog table per render; the cells need theirs first |
| Colour clamp (:122) | saturated highlights on crests and lava | OBSERVED, no figures |
| Modifier volume mask (:84, :493) | a searchlight cone that recolours the ground under an enemy | opaque list only |
| Mip masks (:163) | ground detail that fades with distance at no extra cost | |

**Kept off** (the list's hazards table, :557 to :568, and its "not offered" lines): multipass region entries, changing the translucent sort mode per tile, bilinear filtering of a bump texture that is not twiddled, a palette on a rendered picture, modifier volumes in the translucent list (they gave a black frame), and writing the fog table or a palette while the chip draws. Degenerate triangles with culling off fill whole tile rows, so drop them (`sh4der_tri_area_ok`).

## D. Weather

| Level | Weather | Effect and settings | Cost per frame |
|---|---|---|---|
| Ice caps | snow | motes (`sh4der_motes.h`): white specks, slow fall, up to 96 drawn (limit 128) | at most 128 sprites of 4 vertices: about 0.13 ms to send (DERIVED from BUS-054) |
| Lava | embers and ash | motes rising (negative fall speed), orange and grey | the same |
| Ocean | **super fast rain** | the emitter (`sh4der_emit.h`), RAIN preset at speed 20 m/s, length 1.2 to 2 m, width 1 pixel, TRI form; splashes where the wet box's floor sits at sea level | up to 384 streaks, 1,152 vertices: about 0.28 ms to send (DERIVED); thin streaks fill little |
| Spore garden | pollen | motes, slow, wide drift | as snow |
| Storm top | sparks | motes near the bolts | as snow |

**Why the emitter for the rain (FACT):**
- Motes are screen-facing squares and cannot be streaks (`sh4der_motes.h`).
- The emitter's streaks run from 0.01 to 2 m long and fall at up to 20 m/s, the fastest `sh4der_emit_shape` accepts. The RAIN preset itself falls at 9 m/s.
- Streaks lean with the wind, up to 60 degrees.

**Making the rain look fast against a forward-flying camera (DERIVED; not run).** The emitter's field is fixed to the world and walked round the eye, so the drops stream past as the camera flies. A streak's lean comes from the wind, not from the camera's motion. So give the wind the opposite direction to the flight, at the scroll speed. The streaks then lean like rain on a windscreen. How the wind inputs (`sh4der_fx_wind`: gust, ahead, direction, base, peak) map to that lean must be read against `sh4der_fxbase.h` when it is built (UNKNOWN).

**Motes have no wind setting.** Drift comes from each axis's speed and acceleration ranges (FACT). For a level that scrolls, set the motes' speed against the flight the same way.

## Playing it

### The pads: one pad per plane, with drop-in

Recommended: **each pad flies one plane, and a seat with no player is flown by the autopilot.** Press Start on any pad to take the next free plane; hold Start for two seconds to give it back.

- The game is meant for four players, and drop-in keeps a lone player in a full formation.
- The autopilot is needed anyway: it flies the attract mode. Giving it the empty seats costs nothing more.
- The other plan, one pad leading and three planes following, is simply this plan with one player.

| Control | Does |
|---|---|
| Stick or D-pad | moves the plane inside its own box of the formation (each plane keeps its corner of the V, so planes never cross) |
| A, held | fires; a held button repeats at the plane's fire rate |
| B | a barrel roll: a dodge with a short time when shots pass through, then a wait before the next. It shows the free roll from part A. |
| Start | joins; pauses the game for all |
| A + B + X + Y | back to the suite's menu, on any pad (the suite's rule) |

**Reading four pads (FACT, KallistiOS):**
- The Dreamcast has four ports. `maple_enum_type(n, MAPLE_FUNC_CONTROLLER)` gives the n-th controller.
- Hot-plugging works.
- Every program in this repository reads pad 0 only, so the four-pad read is new. It goes in the demo's folder.

### Enemies and shots

- **Enemy kinds.**

  | Kind | What it does | Why it is in the game |
  |---|---|---|
  | Dart | flies straight through the formation | |
  | Spinner | turns as it flies | shows the stored views |
  | Turret | sits on the ground | casts a shadow and is lit by the ground's light |
  | Guardian | made of six parts | ends each level |

- **Level scripts** are tables in the demo's folder. Each row is a time, a kind, a path and a firing pattern.
- **Player shots** fly straight ahead, fast.
- **Enemy shots** are slower and aimed at the nearest plane, so a player can see them coming. Each enemy fires at most one shot per second.
- **Hits** are tested on the SH-4 as spheres in the world. The game never needs the screen places for this.

### Winning and losing

| Rule | Detail |
|---|---|
| A plane is hit | it takes 3 hits, then goes down |
| A downed plane | rejoins after 4 seconds while the squadron has lives |
| Squadron lives | 3 + the number of players, shared |
| A level is won | when its guardian is destroyed; the camera holds over the guardian's ground until then |
| A level is lost | when the squadron has no lives and every plane is down. Continue (Start) restarts that level. |
| The run is won | after the last level, with a score page: each player's hits and the squadron's time |

### When a guardian goes down

| Time | What happens |
|---|---|
| 0.0 to 1.0 s | The guardian's parts stop firing and fly to the centre of the screen on a smooth ease-in and ease-out. Shots already in the air keep flying; new shots pass through it. |
| 1.0 s | It explodes. The `guardian_down` sound plays (1.5 s), the parts scatter, and the first negative ring starts at the centre. There is no separate full-screen flash: the first ring is the flash. |
| 1.0 to 6.0 s | Three negative rings grow from the centre (`wiki/research/film-negatives.md`, "Rings and the iris"): 120 pixels wide, 200 pixels per second, each started 1.2 s after the one before. They keep every pixel under three flips per second. They are drawn as annuli, so they cost at most about one full-screen translucent layer (ESTIMATE). |
| 6.0 s | Level clear: the level-clear sound and the score line. |

### The attract mode

- The title card comes up at boot and holds until Start on a pad. With no button pressed on any pad for 30 seconds, the attract mode starts.
- The autopilot flies all four planes through every level in order, with PRESS START on screen.
- It is deterministic: the same seed and no pad input give the same run every time, so it can be recorded.
- Start on any pad leaves it for the title.

### High scores on the VMU

Nothing in this repository has used the VMU (the Dreamcast's memory card, which has a small screen of its own) so far (FACT: no `vmu_` or `vmufs` call outside `third_party`). The save below follows the shape of another Dreamcast project's high-score save, read for this page. That project's saves have run on a console; its save time has not been measured. Its code is credited in the demo's credits file.

**What is scored (a design choice):**

| Event | Points |
|---|---|
| Dart down | 100 |
| Spinner down | 150 |
| Turret down | 200 |
| Guardian part down | 250 |
| Guardian down | 2,000 |
| Level clear | 500 for each squadron life left |

- **The squadron's score** is the sum of everything above. It is what the table keeps.
- **Each player's own count** is the points from enemies that player shot down, shown on the score page and on that player's VMU screen. It is not saved.

**The table: top five squadron scores, three-letter initials (recommended).** The initials are entered by the pad of the player with the most points in the run: stick up and down for a letter, right for the next, A to finish, 30 seconds before the letters shown are kept. Five rows because five rows of `AAA 12345` in a 4 × 5 pixel font fill the VMU's 48 × 32 screen exactly: 9 characters × 5 pixels = 45 across, 5 rows × 6 pixels = 30 down (DERIVED). The attract mode never enters the table.

**The file:**

| Part | Value | Status |
|---|---|---|
| Name | `PAPERDANCERS`, 12 characters, the most a VMU file name holds | FACT (`VMU_FILENAME_SIZE` 12, `dc/vmufs.h`) |
| Short description (the console's file list) | `PAPER DANCERS`, at most 16 characters | FACT (`vmu_hdr_t.desc_short[16]`, `dc/vmu_pkg.h`) |
| Long description | `The Paper Dancers high scores`, at most 32 characters | FACT (`desc_long[32]`) |
| Application ID | `PAPERDANCERS`, at most 16 characters | FACT (`app_id[16]`) |
| Icon | one frame: a 32 × 32 paper plane in 16 colours (ARGB4444 palette), 512 bytes | FACT for the format; one frame is a design choice |
| Package header | 128 bytes | FACT (`vmu_hdr_t`) |
| Data | 12-byte head (4-byte magic `PDH1` that is also the version, a count byte, a flags byte, 2 pad bytes, a CRC32 of the entries), then 5 entries of 12 bytes (3 initials, players 1 to 4, score as 4 bytes little-endian, levels cleared, 3 pad bytes), each written field by field: 72 bytes | design choice, in the other project's shape |
| Size | 128 + 512 + 72 = 712 bytes: 2 blocks of 512. Always five entries (empty ones zeroed), so always the same size. With no icon it would be 1 block. | DERIVED |

**The calls (FACT: `dc/vmufs.h`, `dc/vmu_pkg.h`, and the other project's working code):**

1. Find the card: `maple_enum_type(0, MAPLE_FUNC_MEMCARD)`, the first memory card in KallistiOS's search order. With several VMUs plugged in, that one is always used and there is no picker.
2. Load once at boot:
   - `vmufs_read(dev, "PAPERDANCERS", &buf, &size)`;
   - then `vmu_pkg_parse(buf, size, &pkg)`, which returns -1 when the package's own CRC is wrong;
   - then `free(buf)`.
3. Save:
   - fill a `vmu_pkg_t` (descriptions, ID, icon, `data`, `data_len`);
   - `vmu_pkg_build(&pkg, &out, &out_size)`;
   - check room with `vmufs_free_blocks(dev)` when the file is new;
   - `vmufs_write(dev, "PAPERDANCERS", out, out_size, VMUFS_OVERWRITE)`;
   - `free(out)`.

**A damaged file is ignored (DERIVED, as the other project does).** On load, the table is used only if all of these hold:
- the package parses;
- `data_len` is in range;
- the count is 5 or less;
- the magic matches;
- the CRC32 of the entries matches.

Otherwise the table starts empty and the game carries on. The next save writes a good file over it.

| Case | What the demo does |
|---|---|
| No VMU | The table lives in memory for this session only; the title shows "NO VMU: SCORES NOT SAVED" |
| VMU full | Before writing a new file, `vmufs_free_blocks` must show 2 blocks free; if not, "VMU FULL: SCORES NOT SAVED", and the table stays in memory |
| VMU pulled out during a save | No special handling. A half-written file fails its CRC and loads as an empty table: the old scores are lost, the game is not. |
| Several VMUs | The first memory card found, always |

**When it saves.** Only when a new score has entered the table, after the initials are entered, on the still table screen. Never during play, and never every frame. `vmufs_write` waits for the card: KallistiOS's block write sleeps up to 100 ms per wait for each block (FACT, `hardware/maple/vmu.c`). A save writes the two data blocks plus the card's file table and directory, so the screen shows "SAVING" first and the frame is allowed to stall. **Console question:** how long one save takes on a real VMU (UNKNOWN; no figure exists in either project).

**The VMU's own screen (DERIVED, cheap if kept rare).** `vmu_draw_lcd(dev, bitmap)` sends a 48 × 32 one-bit picture: 192 bytes (FACT, `dc/maple/vmu.h`). Each pad's VMU is found with `maple_enum_type(n, MAPLE_FUNC_LCD)`.
- During play, each player's VMU shows that player's own points and the squadron's lives.
- On the title, every VMU shows the top five.

Send a picture only when it changes, and at most once per second per VMU. **Console question:** whether `vmu_draw_lcd` waits for the card, and for how long (UNKNOWN). If it waits, update the screens only between levels.

### Where the code goes

The game rules, the level scripts, the autopilot, the four-pad read, the high-score table and its save, the title and the score page are the demo's (a folder such as `demo/formation/`). The library is only called. The roll in the screen tables is something any program using baked views would want, so it belongs in `sh4der_bakeview.h`, with its own host test.

## Sound

### The song

Build on the library's music layer (`sh4der_music.h`, header only; all FACT):

| Part | What the layer does |
|---|---|
| Files | `/cd/MUSIC1.ADP` up to `MUSIC8.ADP` on the disc, at most 8 tracks |
| Format | a 2,048-byte header, then 4-bit ADPCM (the sound chip's own compression), stereo, in whole 2,048-byte sectors; 8,000 to 48,000 Hz, every track at one rate |
| Playback | streamed from the disc by two threads of its own, with nothing to call each frame; sound memory 2 × 32 KB, main memory 160 KB |
| Start | `sh4der_music_start`, rising from silence over its ramp |
| Loop | the whole file loops; tracks play in file order and wrap; there are no loop points |
| Stop | `sh4der_music_stop`, at once (there is no fade-out call) |
| Making a track | `python tools/music_adpcm.py --out <folder> song.wav`; needs ffmpeg and KallistiOS's `wav2adpcm` |
| On a console | the stream, its threads and the sound driver are NOT RUN on a console (the header's own words) |

**What the song file must be (DERIVED from the converter and the player):**

| Setting | Value |
|---|---|
| File | WAV, 16-bit |
| Rate | 44,100 Hz, the converter's default and every track's rate on the disc |
| Channels | stereo; mono is turned into stereo by the converter |
| Length | no limit in the code. Disc space: 44,100 bytes per second, about 2.6 MB per minute. |
| A seamless loop | the end must flow into the start. Convert with `--fade-in-ms 0 --fade-out-ms 0 --tail-ms 0`. Make the length a whole number of 2,048-frame blocks (46.4 ms each at 44,100 Hz) so no silence is padded on. Without that, the gap at the loop is the fade-out, the tail and the padding. |

**The song for The Paper Dancers.** The game and its song share the name "The Paper Dancers". The facts below come from probing the delivered WAV with ffprobe. Nobody has listened to it for this page.

| Point | Value | Status |
|---|---|---|
| Format | PCM WAV, 16-bit, 44,100 Hz, stereo: what the converter takes, at the disc's rate | FACT (probed) |
| Length | 256.1 s (4:16.1), 11,294,720 samples per channel | FACT (probed) |
| Blocks | exactly 5,515 blocks of 2,048 samples, so a conversion with no tail pads no silence | FACT (probed), DERIVED |
| Size as delivered | 45,179,020 bytes; 176,400 bytes per second uncompressed | FACT |
| Size on the disc | the player streams 4-bit ADPCM, not the WAV: one byte per stereo sample pair, so 11,294,720 bytes of sound plus the 2,048-byte header, about 10.8 MB | DERIVED |
| Read from the disc | 44,100 bytes per second while it plays | DERIVED |
| Sound memory | the same 2 × 32 KB stream buffers whatever the song's length; main memory 160 KB | FACT (`sh4der_music.h`) |
| Level at the start | the first 0.5 s peaks at -1.3 dB (RMS -14.6 dB) | FACT (probed) |
| Level at the end | the last 0.6 s peaks at -34.4 dB (RMS -46.6 dB): the song ends in a fade or a quiet tail | FACT (probed) |
| Use | one song, repeated across every level and every attract lap | decided |

**The loop: the song simply restarts (decided).** Convert it with a 20 ms fade-out, because the song already ends quietly: `python tools/music_adpcm.py --out <folder> --fade-out-ms 20 "The Paper Dancers.wav"`. There is no edit to the song and no second cut. Looped as it is, the song fades to near silence over its last second, and the next pass is back at almost full level about a fifth of a second after the restart. Because the end is quiet, that wrap sounds like the song finishing and starting again, not like a click (DERIVED). The 20 ms fade-in keeps the first note from clicking. The 20 ms fade-out takes the last of the song's own quiet ending to exactly 0, and the 60 ms tail adds a short breath before the restart. That tail is not a whole sector, so the converter pads it to the next 2,048-byte boundary, under 47 ms more (DERIVED).

The song (4:16) is longer than the attract loop (about 2:40), so in the attract mode it runs on across laps and levels rather than restarting with each level (DERIVED: the demo starts it once and never restarts it on a level change).

**Inside the suite (DERIVED from `sh4der_suite.h`).** On exit, a program writes the place of whatever stream it is playing into the menu's music note. If the demo plays its own song, the menu would then resume the menu music at the song's track and position. The demo must keep the place it was handed and hand that back instead. This is a small change to the suite's hand-over, and it needs a host test.

### The sound effects

**The blocker (FACT).** The music layer says not to use the sound chip for anything else while the music plays, and its stop calls `snd_shutdown`, which would end every effect. KallistiOS itself allows effects beside a stream:
- A stream reserves its two channels (`snd_sfx_chn_alloc`), and `snd_sfx_play` skips reserved channels.
- The Match Light demo already plays effects beside streams.

The music layer must be changed to allow effects and to stop without shutting the sound driver down. That change has to run on a console before this demo has sound.

**Voices at once (FACT and DERIVED).**
- The sound chip has 64 channels. The song takes 2.
- `snd_sfx_play` picks the next unreserved channel in turn, stepping by 2. A channel is reused only after about 31 newer starts, whether or not it is still sounding.
- The demo keeps a budget of 16 effects at once:

  | Source | Voices |
  |---|---|
  | each player's shots | 1 per player, 4 in all |
  | enemy shots | 4 |
  | hits and explosions | 6 |
  | pickups and menu | 2 |

- The demo also starts at most 4 effects per frame and drops a repeat of the same effect within 50 ms.
- `snd_sfx_play` takes a volume and a pan. Pan each plane's sounds to its side of the formation.

**Sound memory (FACT and DERIVED).**
- A retail console's sound memory is 2 MB less a 192 KB reserve: 1,856 KB.
- The song's stream takes 64 KB.
- Effects at 22,050 Hz, 16-bit and mono take 44 KB per second of sound. Twenty effects averaging 0.3 seconds come to about 265 KB.

**The effect files.** Export each as a WAV: 22,050 Hz, 16-bit, mono, under 65,534 samples (2.97 seconds, the loader's limit). `snd_sfx_load` reads that as it is (FACT), so no conversion tool is needed. To save memory, 8-bit PCM halves it. KallistiOS's `wav2adpcm` (the tool the music converter already uses) quarters it, at some loss of clarity.

**Generated in the style of 8-bit console sound.** The voices are pulse waves (12.5, 25 and 50 % duty), a triangle and noise, with pitch sweeps and short arpeggios (a chord played as fast single notes). At 22,050 Hz a hard-edged pulse wave folds its top harmonics back into the sound. A band-limited oscillator avoids that.

| Event | Wave | Pitch start → end | Length | Arpeggio | Notes |
|---|---|---|---|---|---|
| Player shot (one per plane) | pulse 12.5 % | 1,760 → 880 Hz (planes 2 to 4 start at 1,568, 1,397, 1,319 Hz) | 0.08 s | none | each player hears their own pitch |
| Enemy shot | pulse 50 % | 440 → 330 Hz | 0.12 s | none | |
| Shot hits an enemy | noise | 6,000 → 3,000 Hz | 0.05 s | none | |
| Enemy down | noise | 4,000 → 300 Hz | 0.40 s | none | |
| Plane hit | pulse 25 % | 330 → 110 Hz | 0.25 s | none | add a 0.05 s noise burst at 5,000 Hz |
| Plane down | noise | 2,000 → 100 Hz | 0.80 s | none | |
| Barrel roll | triangle | 300 → 900 Hz | 0.20 s | none | |
| Pickup | pulse 25 % | 1,047 Hz | 0.24 s | 0, +4, +7 semitones at 24 notes per second | |
| Player joins | pulse 50 % | 523 Hz | 0.30 s | 0, +7, +12 at 16 per second | |
| Plane rejoins | triangle | 523 Hz | 0.30 s | 0, +4, +7 at 16 per second | |
| Guardian appears | pulse 50 % | 110 → 55 Hz | 1.00 s | 0, +1 at 8 per second | an alarm |
| Guardian down (`guardian_down`) | noise | 3,000 → 60 Hz | 1.50 s | none | with the first negative ring |
| Level start | pulse 25 % | 523 Hz | 0.75 s | 0, +4, +7, +12 at 8 per second | |
| Level clear | pulse 25 % | 659 Hz | 1.20 s | 0, +4, +7, +12, +16 at 8 per second | |
| Game over | triangle | 440 → 110 Hz | 1.00 s | none | |
| Low lives warning | pulse 50 % | 880 Hz | 0.10 s | none | played twice |
| Menu move | pulse 50 % | 880 Hz | 0.03 s | none | |
| Menu select | pulse 25 % | 1,047 → 1,568 Hz | 0.08 s | none | |
| Menu back | pulse 25 % | 660 → 440 Hz | 0.06 s | none | |

Any tool that writes the WAV format above can make these. An optional route is a simple Csound template, one score line per effect. It has not been run here.

```csound
<CsoundSynthesizer>
<CsOptions>
-W -s -o effect.wav
</CsOptions>
<CsInstruments>
sr     = 22050
ksmps  = 1
nchnls = 1
0dbfs  = 1

; p4 wave: 0 pulse 12.5 %, 1 pulse 25 %, 2 pulse 50 %, 3 triangle, 4 noise
; p5 start Hz, p6 end Hz, p7 and p8 the arpeggio's 2nd and 3rd notes in semitones (0 0 for none),
; p9 arpeggio notes per second, p10 level 0 .. 1
instr 1
  kf    expseg p5, p3, p6
  if p9 > 0 then
    kn    = int(timeinsts() * p9) % 3
    ksemi = (kn == 0 ? 0 : (kn == 1 ? p7 : p8))
    kf    = kf * semitone(ksemi)
  endif
  kenv  linseg p10, p3 * 0.85, p10 * 0.6, p3 * 0.15, 0
  if p4 < 3 then
    ipw = (p4 == 0 ? 0.125 : (p4 == 1 ? 0.25 : 0.5))
    a1  vco2 1, kf, 2, ipw          ; band-limited pulse
  elseif p4 == 3 then
    a1  vco2 1, kf, 12              ; band-limited triangle
  else
    a1  randh 1, kf                 ; stepped noise, its pitch is the step rate
  endif
  out a1 * kenv
endin
</CsInstruments>
<CsScore>
; player shot:  wave start end  arp2 arp3 rate level
i 1 0 0.08      0    1760  880  0    0    0    0.6
</CsScore>
</CsoundSynthesizer>
```

## E. The attract loop

### Shot list (about 2 minutes 40 seconds, looping)

| Time | Shot | What it shows |
|---|---|---|
| 0:00 until Start | Title card: PAPER DANCERS; the four planes fly past the camera in a V; PRESS START | baked views at their largest allowed size; the free roll as they peel off |
| 0:08 to 0:45 | Ice caps: floes scroll under the formation, snow, darts and spinners in waves; the ice guardian | cells drawn once and scrolled; the planes' shadows on the floes; PVR lighting as the spinners turn |
| 0:39 to 0:45 | The ice guardian goes down: it flies to the centre (1.0 s), explodes with `guardian_down` (1.5 s), and three negative rings grow out (5 s) | the negative layer as rings, under three flips per second |
| 0:45 to 0:50 | Level clear, the score line | |
| 0:50 to 1:25 | Lava: metaballs bubbling, embers rising, turrets on the crust | blobs per frame; screen blend glow; shadows on the moving lava |
| 1:25 to 2:05 | Ocean: waves, the super fast rain, rain rings on the sea; night falls (destination × destination) | the emitter at its limit; light rings; the blend that darkens |
| 2:05 to 2:30 | Spore garden or storm top: the palette burn's colour wave, or bolts in the clouds | the palette written between renders; bolts |
| 2:30 to 2:40 | The run's score page and the high-score table, then back to the title | |

Nothing is drawn on screen to compare shapes: no SH-4 wireframe and no true-shape layer.

### Testing

The game's rules and its save code are not tested on the host, by decision: it is a simple game. A console run shows instead that the game plays through every level with one to four pads, and that a score is saved to the VMU and loaded again after a power cycle. The library pieces it calls (baked views, PVR lighting, cells, metaballs, light rings, the negative layer, and the roll in the screen tables) keep their own host tests.

## Open items

1. **The music layer forbids effects.** It must be changed to allow effects and to stop without shutting the sound driver down, and run on a console. The stream itself has not run on a console.
2. **The suite's hand-over** must return the menu's place, not the demo song's.
3. **The rain's lean** from the wind inputs against a forward-flying camera: read `sh4der_fxbase.h` when building (UNKNOWN).
4. **All costs above are ESTIMATE** except the ledger rows named. The first build should show its SH-4, PVR and DMA times line per level, as the disc's scenes do.
5. **Models' target and light in one render target:** DERIVED, not run.
