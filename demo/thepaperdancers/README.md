# The Paper Dancers

The Paper Dancers is a rail shooter for one to four players on the Dreamcast. Four paper aeroplanes fly forward in a V formation over a scrolling planet. Enemies fly at them, fire at them and sit on the ground below; the planes shoot back. Each planet ends with a guardian built from six parts. Left alone, the game flies itself.

It is built from the SH4DER-PVR library's PVR tricks, and it is meant to look good: flat, loud colours, a few per planet, solid blocks and strong complements. The design, with what each part costs, is `wiki/research/formation-flight.md`.

## Playing

Each pad flies one plane, and only the planes that players picked fly. A seat no one took stays empty: its chip at the bottom of the screen says PRESS START.

After Start on the title card, the screen goes to black and the plane choice comes up: one card per plane, in its colour, left to right as they fly in the V. The pad that pressed Start has a cursor on a card; any other pad joins with Start.

| On the plane choice | What it does |
|---|---|
| Left or right (stick or D-pad) | Moves your cursor to the next plane no one has taken. |
| A (or Start) | Takes that plane. Your pad's box says READY. |
| B | Puts the plane back, or, before you took one, leaves the choice. When every pad has left, the title card comes back. |
| Start, on a pad that is READY | Starts at once. |
| Down, then A | MAIN MENU, under the cards: back to the disc's menu. It is there only when the game was started from that menu. |

When every pad that joined has taken a plane, the game starts a second and a half later, with those planes only.

| During a game | What it does |
|---|---|
| Start, on a pad with no plane | Takes the next free plane; it flies in from behind the camera. |
| Start, on a pad that flies a plane | Pauses the game for everyone and opens the pause menu. |
| Start, held for two seconds | Leaves the game; your plane is gone. When the last player leaves, the title card comes back. |
| Stick or D-pad | Moves your plane anywhere on the screen, at its own depth in the V. It stays where you leave it. |
| A, held | Fires. |
| B | A barrel roll: shots pass through you for a moment, then there is a short wait before the next. |

| In the pause menu (the pad that paused) | What it does |
|---|---|
| Up and down | Moves the bar over RESUME, EXIT TO TITLE and EXIT TO MENU. EXIT TO MENU is there only when the disc's menu started the game. |
| A | RESUME carries on. EXIT TO TITLE ends the run and the title comes back. EXIT TO MENU goes back to the disc's menu. |
| B or Start | Carries on. |
| L trigger, held | Shows one small line with the last frame's time, the PVR's time, the rule steps it ran and the tile accelerator's error events. |

A Rumble Pack, in any pad, buzzes during a run: hard and short when a plane is hit, longer when it goes down, lightly for a pickup, and for the guardian's arrival, each of its parts shot off, its fall, a level clear and the game's end. Your own shots never buzz. The first pack found is used (port A first), so with several players it answers to every player's plane. It is still on the title, the plane choice, the scores and the pause menu, and while the autopilot flies. With no pack plugged in, the game plays the same.

The rules:

- A plane takes three hits, then goes down. Four seconds later it flies back in from behind the camera, safe from shots for two seconds.
- The squadron shares 3 lives, plus one for each player who joins. A plane takes one life to come back. (In the attract mode the autopilot flies all four planes, and they come back for nothing.)
- Every enemy fires at most one shot per second. Darts fly straight through the formation, spinners turn as they come, turrets sit on the ground and are hit by shots that pass over them.
- One enemy in six leaves a pickup behind: green mends your plane, yellow doubles your rate of fire for eight seconds, red is a life for the squadron.
- When a planet's waves are done, its guardian comes and the formation stops over its ground. Break its five outer parts first: until then its core turns shots aside. When the core breaks, the guardian flies to the middle of the screen, explodes, and three rings sweep out from it, turning the picture under them into a film negative. Six seconds later the planet is clear, and each life left is worth 500 points.
- When every plane a pad flies is down and no lives are left, the game is over. Start within ten seconds continues from the start of that planet, with fresh lives and the score kept.
- After the last planet, the results page shows each player's hits and points and the squadron's time. A score that enters the table asks the best player of the run for three letters (stick up and down for the letter, right for the next, A when done; after 30 seconds the letters shown are kept).

| Shot down | Points |
|---|---|
| Dart | 100 |
| Spinner | 150 |
| Turret | 200 |
| A guardian's part | 250 |
| A guardian | 2,000 |
| Each life left when a planet is clear | 500 |

The squadron's score is the sum. Each player also has their own count of what they shot down, shown in their chip at the bottom of the screen and on the results page.

## What is on the screen while you fly

The camera sits low and straight behind the middle of the way, on every planet; it does not follow the planes sideways. Under each plane its shadow lies on the ground a few metres ahead of it, which shows how high it flies.

Your shots are bolts of light in your plane's colour: a white-hot head with a rim of the colour, a soft glow round it, and a streak behind it that fades out. They stay at least a few pixels wide however far they fly, so they read from across a room. The enemies' shots are round orbs in the planet's enemy colour.

| Where | What it shows |
|---|---|
| Top left | The squadron's score, in large figures. |
| Top right | The lives left, as paper planes. |
| Top middle | The guardian's health, while one is up. |
| Bottom, one chip per plane, left to right as they fly | The plane's colour with the number of the pad that flies it, that player's points, and three boxes for the hits the plane can still take. BACK and a count while a downed plane waits to come back, DOWN when it cannot; 2X while rapid fire lasts; PRESS START for an empty seat. |

## The title card

The game boots into its title card. When the game is built with its title picture (the default, from the two pictures in `art/`), the card is that picture, played the way a worn video tape shows a still picture (`include/sh4der_vhs.h`): the rows sway, the bottom rows jump, and now and then a torn band rolls up. PRESS START, the save's line and the words stay still over it. The same picture stands behind the plane choice, and it stops when a run starts. Without the picture, the card comes up from black over a second: a dark card over the whole screen, a little see-through, in a thin cream frame, with "The Paper Dancers" in large letters, a short rule in the four planes' colours, and PRESS START swelling slowly, once every two seconds. Behind it the four planes fly their V over the ice caps, flown by the autopilot, while the camera sweeps slowly round them; now and then they roll one after another. The card holds until someone presses Start. The credit line stays at the bottom of the screen throughout.

| What happens | What you see and hear |
|---|---|
| Start on any pad | The card goes down to black over a second while the title song fades out and the level song comes in. The plane choice then comes up from black, with that pad's cursor on the first plane. |
| No button pressed for 30 seconds | The card goes down to black and the attract mode starts: the autopilot flies all four planes through every planet, then shows the results and the high-score table, and the card comes back up. The title song plays on throughout. It plays the same way every time. |
| Start during the attract mode or its tables | The same as Start on the card: down to black, then the plane choice. |
| A game ends | After game over (or the last planet) and the high-score table, the table fades to black, the card comes back up and the title song returns. Start on the table starts another game the same way, down to black first; the level song plays on. |

If there is no music, the card says why in one quiet line, the first time it comes up after the program starts. A missing song never stops the game.

## The planets

| Planet | Ground | Air |
|---|---|---|
| Ice caps | Ice floes drawn by the PVR's depth test from 32 points, each in bands that follow its own edges, with dark water channels between them and a few open pools; the ground fades into a pink haze far ahead | A sky that darkens from pink at the horizon to deep blue overhead, a low pink moon with a glow, icebergs on the skyline, a bank of mist on the horizon, snow streaming past the planes |
| Lava | A violet crust of flat plates, with a river of gold lava that winds along the way you fly, breaks into pools and bubbles, and a red rim round it (metaballs) | A dark violet sky with twinkling stars, a rising moon, three volcanoes with glowing craters, embers rising and ash drifting |
| Ocean | A night storm sea of moving waves, from deep blue troughs to white foam on the crests, with rings of light where the rain lands | Very fast rain streaking past, storm clouds drifting, lightning, night falling slowly |
| Fog shafts | A mauve floor in stripes running toward the camera, its right wall lit by the sun and its left wall in shade; both fade into a peach haze with distance | A sunset sky in bands from peach to plum, six mesas on the horizon, and shafts of sunlight through notches in the left rim. Each shaft fades in as the planes fly into it |
| Neon grid | A black floor ruled with neon lines, whose corners the PVR places by dividing through its texture interpolation (`include/sh4der_quaddiv.h`), snapped to 64 steps so the grid jumps like a pencil sketch. It steps one line toward you on each beat, flares on the beat, snaps harder and sends a ripple out from under the planes on each bar's first beat, and changes colour each bar; a pink haze over it lies in bands that pump with the beat (fog table rings in mode 2, `include/sh4der_fogcurve.h`) | An 80s sunset: a striped sun on the horizon whose stripes slide down one step per beat, two ranges of purple mountains with glowing ridges, stars |

The lava is soft round blobs that melt into each other where they meet (`include/sh4der_blobs.h`). The PVR adds the blobs up in two hidden 256 x 256 pictures (render targets) and keeps the pixels where the sum passes a threshold: the pool at one threshold and its rim at a lower one, so the rim is a slightly larger copy of the pool. The two pictures take turns, one per frame. On the screen, the ground under the lava is cut into a grid; each grid corner is followed down to the bent ground, and the flat point it finds is looked up in each picture with the camera that picture was drawn with, so a picture drawn a frame earlier still lands in the right place.

## The curved world

Every planet is drawn as the top of a small planet (`pd_curve.c`, `pd_curve.h`, over `include/sh4der_curve.h`). The ground is flat out to 20 m from the point under the eye, then falls away, so the horizon is an arc a little under where a flat world's horizon would be, and the sky shows between the two. The planets, the formation's shadows and everything within 20 m stay exactly as they were; only the far ground bends.

| Planet | Radius as it looks | Farthest ground the eye sees |
|---|---|---|
| Ice caps | 600 m | about 88 m |
| Lava | 700 m | about 95 m |
| Ocean | 800 m | about 102 m |
| Fog shafts | 600 m | about 88 m |
| Neon grid | 400 m, the strongest bend, for the last planet | about 73 m |

The rules stay flat: every place in the game, and every hit test, is on the flat ground. Only what is drawn moves. Each frame the curve is worked out once from the camera, before anything is placed. Every model, shot, bolt, spark and piece of torn paper is then drawn lowered by the drop at its own place, so an enemy and its shots stay together and a hit still looks like a hit.

## Explosions, hits and the guardian's rings

An explosion is four things at once, so it reads on white ice as well as on dark lava:

- a white-hot core and a turning star, added to the picture;
- streaks of light flung out in every direction, falling as they fly;
- a pop: a flat disc in the explosion's colour that swells, hollows into a ring and thins away;
- torn paper: flat triangles that tumble down with air drag and settle on the ground. Each one is light on the side the sun sees and dark on the other.

A plane that is hit throws sparks and paper in its own paint, and its paint flashes toward white. The flash cannot start again within 0.7 seconds, so a plane under heavy fire never strobes.

When a guardian goes down, three rings grow from where it exploded. The picture under each ring turns into its negative; the words on screen stay as they are.

| Ring | Starts | What it does to the picture |
|---|---|---|
| First | at the explosion | a full negative: it is the explosion's flash |
| Second | 1.2 s later | red and blue inverted, green kept |
| Third | 2.4 s later | green and blue inverted, red kept |

Each ring is 120 pixels wide and grows at 200 pixels per second, and its edges fade through grey. Because the rings start more than a second apart, no pixel changes between positive and negative more than twice in any second.

| Setting (`pd_fx.c`, `pd_fx.h`) | Value | What it does |
|---|---|---|
| `PD_FX_RING_W` | 120.0 | a ring's width, pixels |
| `PD_FX_RING_SPEED` | 200.0 | how fast a ring grows, pixels per second |
| `PD_FX_RING_GAP` | 1.2 | seconds between ring starts; keep it over 1 |
| `PD_FX_RING_EDGE` | 12.0 | the soft band at each edge of a ring, pixels |
| `PD_FX_RING_FADE` | 0.25 | strength a ring has lost when it reaches the farthest corner |
| `PD_FX_RING_Z` | 12.0 | the rings' depth key: over the world, under the words |
| `PD_FX_FLASH_S` | 0.45 | seconds a plane's hit flash takes to fade |
| `PD_FX_FLASH_GAP` | 0.7 | seconds before a plane's flash may start again |
| `PD_FX_POOLS` | 4 | spark pools of 24 quads each |
| `PD_FX_SCRAPS` | 96 | paper triangles in the air at once |
| `PD_FX_POPS` | 12 | pops at once |
| `PD_FX_POP_PX_MAX` | 180.0 | a pop's radius on screen at most, pixels |
| `PD_FX_CORE_PX_MAX` | 120.0 | half an explosion's core and star on screen at most, pixels |

## Sound and the memory card

Two songs play. The title song plays under the title card, the attract mode and the high-score table between games; the level song plays during a game and does not restart when the planet changes. Each loops. Changing from one to the other fades the first out over a second and the second in over 0.6 seconds. Leaving to the suite's menu fades the song out quickly before the menu starts. The game plays its own songs, so the menu's music carries on from where it was when the menu comes back. The sound effects play beside the songs. Each plane's sounds come from its side of the V. A burst of shots never drowns out a plane going down, the guardian or the planet's jingles.

The top five squadron scores are saved to the first memory card (VMU) the console finds, in a 2-block file named PAPERDANCERS. The console's file list shows it as "PAPER DANCERS", with a paper-plane icon. With no card, or a card with fewer than 2 free blocks, the scores are kept until the console is switched off, and the title says so. A damaged file is ignored, and the next save replaces it.

Each pad's VMU screen shows that player's points and the squadron's lives during a run. A pad that flies no plane shows PRESS START TO JOIN. While initials are entered, every VMU screen shows them. At all other times the VMU screens show the high-score table.

## Building

From an MSYS2 MINGW64 shell with KallistiOS's `environ.sh` sourced and `LC_ALL=C`:

```
python demo/thepaperdancers/build.py --tag <new tag>
```

This runs the host tests of the library pieces the game uses and of the levels' plain parts (`test/`), then builds `the-paper-dancers-<tag>.elf` in `--out` (by default `J:/dev/kosmos-scratch/thepaperdancers/elf`). It refuses to overwrite an ELF that is already there. `--host-only` runs only the tests. Before the compile it makes the title picture from `art/` through `demo/pvrhacks/tools/title_art.py`, which needs Pillow and numpy: `--art-python` names a Python that has them, and `--no-art` builds without the picture.

To gather the disc's files without building:

```
python demo/thepaperdancers/build.py --tag <built tag> --stage <new folder>
```

| File on the disc | What it is |
|---|---|
| `PAPERDAN.BIN` | The game as a plain binary, the way the suite's menu loads a program |
| `SFX/*.WAV` | The sound effects, under the short names in `pd.h` (`PD_SFX_LIST`), from `--sfx` |
| `MUSIC3.ADP` | The level song "The Paper Dancers", from `--music`. The game opens it under this name on its own disc and on the suite's |
| `TITLE.ADP` | The title song, from `--title-music` (by default `J:/dev/kosmos-scratch/music/paperdancers-title/TITLE.ADP`). The same on both discs |

Both songs are 44,100 Hz track files made by `tools/music_adpcm.py`. Staging stops if `pd_audio.c` opens the songs or the effects under other names than the ones it writes, or if `PAPERDAN.BIN` does not hold the suite's mail (the few words the menu and the game hand each other, `include/sh4der_suite.h`) exactly once. The script never makes a disc image. For a disc of the game's own, give the disc tool the ELF as the boot program and the staged files.

## Video memory

The game keeps one planet in video memory at a time: `pd_main.c` lets go of the last planet's textures and pictures before it loads the next. With the frame buffers, the two 1 MB vertex buffers and the tile bins, the PVR's own buffers take a little under half of the 8 MB, and everything below fits several times over in the rest.

| What | Held | Bytes |
|---|---|---|
| The models: the x, y and depth stored views (three 256 x 256 palette textures), the face directions (64 x 64), two 64 x 128 hidden pictures | always | 237,568 |
| The words (256 x 256) and the credit line | always | 135,168 |
| The effects' spark pictures (64 x 64) | always | 8,192 |
| The title picture (640 x 480) | on the title and the plane choice; while it is held, the planet, the models and the shadows are not drawn | 614,400 |
| Ice caps: the floes with their smaller copies, the mist, the snow | the ice planet | 183,488 (and a 256 x 256 picture, 131,072, while the floes are drawn at the planet's start) |
| Lava: the two hidden lava pictures, the blob, the ember mask | the lava planet | 266,752 |
| Ocean: the rings' pattern, the rain's streaks and dots | the ocean planet | 38,912 |

The PVR draws two to four scenes per frame: the lava's hidden pictures on the lava planet, the models' hidden picture, then the screen. `pd_main.c` waits for each hidden picture to finish before the next starts, because each one changes something the next render reads (the lava's alpha threshold, the models' cut tile table). The shadows cost the PVR no scene of their own: the SH-4 draws the casters into a 128 x 128 depth map in RAM (`include/sh4der_psm_raster.h`) and compares a grid over the ground under the formation with it, and the PVR only multiplies the grid's shadowed cells over the screen. The screen's render is not waited for: it runs while the next frame's rules are worked out.

## Adding a level

Each planet is a world: one `const pd_world_t` in a file of its own, `pd_world_<name>.c`. `build.py` compiles every `.c` file in this folder, so a new world file needs no build change. The rest of the game only ever reaches a world through that struct.

### What a world file provides

The struct is in `pd.h` ("the levels and their worlds"):

| Field | What it is |
|---|---|
| `name` | The planet's name in capitals, shown on screen when the level starts ("ICE CAPS"). |
| `pal[PD_PAL_N]` | Six colours, 0xRRGGBB, by role: `PD_PAL_GROUND`, `_EDGE`, `_DEEP`, `_SKY`, `_ACCENT` and `_ENEMY`. The HUD, the effects and the enemies' paint read them, so the enemies take the level's colour from `PD_PAL_ENEMY`. |
| `bg_rgb` | What the PVR clears the screen to, under the sky. |
| `fog_rgb` | The colour far things fade to; the HUD's panels use it too. |
| `ground_y` | The height of the ground plane in metres, where the shadows fall. Every level so far uses 0. |
| `init` | Called when the level loads, with the PVR idle. Sets the planet's curve with `pd_curve_planet(radius, 20.0f, 1.0f)` (or `pd_curve_off()` for a flat world), takes the world's video memory and sets up its textures, headers, fog table and palette. Returns 0 when there is no video memory: the level is then flown over the bare sky. |
| `fini` | Called before the next level loads, with the PVR idle. Gives back everything `init` took: only one world holds video memory at a time. |
| `step(t, dt, scroll)` | Called every rule step (`PD_DT`), for the world's own motion. `t` is seconds since the level started; `scroll->dist` is how far the formation has flown, along -z. |
| `pre_pass(cam)` | Called once per frame with the PVR idle and no scene open, for the world's own hidden pictures (render targets). Open each scene with `pvr_scene_begin_rtt`, end it with `sh4der_pvrx_scene_finish`, and call `sh4der_pvrx_wait_idle` between two of your own scenes. PVR registers (the fog table, the palettes, a threshold) are written here or in `init`, nowhere else. May be NULL. |
| `draw_op(cam)` | Inside the screen's opaque list: the sky and the ground. |
| `draw_pt(cam)` | Inside the screen's punch-through list: hard-edged specks. May be NULL. |
| `draw_tr(cam)` | Inside the screen's translucent list: weather, mist and glow layers. |

The world's draws never open or close a list or a scene, and never wait for the PVR: `pd_main.c` does all of that. Project a world point with `pd_cam_point(cam, p, out)`, which gives pixels and the PVR's 1/depth. The world's palette bank is `PD_BANK_WORLD`; bank `PD_BANK_MODELS` belongs to the models.

### How each part of a level is chosen

- **Sky, ground and weather** are whatever the world's `draw_op`, `draw_pt` and `draw_tr` send.
- **Fog.** `fog_rgb` is the colour. The PVR has one fog table, and it keeps the last level's table until another is loaded. So a world that draws with table fog loads its own table in `init` (or `pre_pass`), with `pvr_fog_table_color`, `pvr_fog_far_depth` and `pvr_fog_table_custom`.
- **Music.** One level song plays through the whole run (`/cd/MUSIC3.ADP`), and a level change never restarts it. A world that moves with the beat reads `pd_music_level_ms()`, the place heard in the song in milliseconds, and passes it to `sh4der_beat_at` (`include/sh4der_beat.h`). It returns -1 while the song is not heard (the title song, a switch, no music); run on the level's own clock at the same tempo then, so the world does not stop in the attract mode.
- **The curve.** The radius given to `pd_curve_planet` in `init`: smaller bends harder. `pd_play_submit` works out the frame's bend from the camera before the world's `pre_pass` and draws run, so a world only reads `pd_curve`:
  - Lower every ground vertex, and every vertex standing on the ground (a wall, a sheet of mist, a ring on the water), by `pd_curve_drop(x, z)` at its own place, before projecting it. A ground made of one big quad only moves its corners: cut it into rows.
  - Draw no ground past `pd_curve.reach`. Pull a far vertex back onto it with `pd_curve_hold(&x, &z)` before lowering it.
  - Stand skyline things (a moon, mountains) on the bent horizon: `pd_curve_arc_y(x)` is its screen row at column x, and `pd_curve_sky(az, el, d)` with `pd_curve_dir` places a direction over it.
  - Carry the lowest sky colour down to the screen's bottom edge, so the sky fills the space the bend uncovers; the ground covers it from the arc down.
  - A screen pixel followed down to the ground goes through `pd_curve_ray(cam, sx, sy, out)`, which gives the flat world point under it and 0 past the horizon.
- **Enemies.** The kinds (darts, spinners, turrets and the six-part guardian) are the same on every planet. A level's script is a table of waves: when each wave comes, which kind, how many, on which path, where it enters and how it fires. It also gives the scroll speed and the earliest time the guardian comes. The types are in `pd_script.h`.

### Registering it

A world file only becomes a level through these lines. Each list is in the order the levels are flown; a run starts at `PD_LEVEL_ICE` and goes to the results after the last.

1. `pd.h`: a `PD_LEVEL_<NAME>` entry in the level enum, before `PD_LEVELS`, and the world's name on the `extern const pd_world_t pd_world_ice, ...` line.
2. `pd_main.c`: `&pd_world_<name>` in `pd_worlds[]`, at the same place. This is the only table of worlds: `pd_play.c` and `pd_hud.c` read it too.
3. `pd_script.h`: the level's script row in `pd_scripts[]`, at the same place: `{ pd_waves_<name>, count, guard_t, speed }`.

Write the waves as `static const pd_wave_t pd_waves_<name>[]` in a header of your own, `pd_script_<name>.h`, which `pd_script.h` includes. Then send the three registration changes above, and a row for the planets table in this README, to whoever owns `pd.h`, `pd_main.c` and `pd_script.h`. Nothing else in the game changes for a new level.

### Pitfalls

- Every PVR register a world writes is global. Write it in `init` or `pre_pass`, where the PVR is idle. Put back anything another module relies on, for example the alpha threshold the lava sets for its own render.
- Flashes, including a beat-driven glow, stay at three per second or fewer.
- Keep `fini` complete. The next level's `init` only finds video memory that `fini` gave back.
- Lower only what is drawn. A world that writes the drop into a mesh it keeps sinks it a little further every frame, because the drop moves with the eye.

## How the program is laid out

`pd.h` holds the shared types and every module's interface. Each module is its own file:

| File | What it does |
|---|---|
| `pd_main.c` | Starts the PVR, runs the frame, loads one planet's video memory at a time, goes back to the menu. It turns on the library's fault catcher (`include/sh4der_fault.h`): if the program stops on an exception, or draws no frame for two seconds, a report fills the screen with the stage of the frame it stopped in |
| `pd_play.c`, `pd_play.h`, `pd_script.h` | The rules, the state machine (with the plane choice), the camera, the autopilot's targets; what the rules tell the HUD beyond `pd_game`; the waves of each planet |
| `pd_pads.c` | The four pads, joining and leaving, the autopilot |
| `pd_models.c`, `pd_models.h` | Every model, turned and lit by the PVR; the models' shapes, which the shadows share; the players' bolts and the enemies' orbs |
| `pd_shadow.c` | The shadows on the ground: a depth map the SH-4 draws, read at a grid of points over the ground under the formation |
| `pd_curve.c`, `pd_curve.h` | The curved world: the frame's bend, the drop, the bent horizon on screen, a screen pixel followed down to the bent ground |
| `pd_world_ice.c`, `pd_world_lava.c` (with `pd_world_lava.h`), `pd_world_ocean.c`, `pd_world_fog.c` (with `pd_world_fog.h` and `pd_script_fog.h`), `pd_world_neon.c` (with `pd_script_neon.h`) | The planets; a level's `pd_script_<name>.h` holds its waves |
| `test/pd_world_fog_test.c` | The fog shaft level's plain part checked on the host; `build.py` runs it |
| `pd_fx.c`, `pd_fx.h` | Explosions, hit sparks, a plane's hit flash, the negative rings |
| `pd_hud.c` | Every word on screen and the credit line |
| `pd_audio.c` | The sound effects and the two songs |
| `pd_vmu.c` | The high-score table on the memory card and the VMU screens |

Credits and licences: `CREDITS.md`.
