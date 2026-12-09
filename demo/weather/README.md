# Weather cost run

A night street with one lamp, in rain, timed by the library's cost sweep. The weather is the library's: the effect world (`include/sh4der_fxbase.h`), the rain (`include/sh4der_emit.h`, RAIN), the splashes (`include/sh4der_splash.h`) and the puddles (`include/sh4der_puddle.h`). The gusts come from a table in the scene, as a game would take them from its sound.

It runs by itself:

1. **The sweep** (`include/sh4der_costsweep.h`): OFF (no weather: the reference), then the weight 0.25, 0.5 and 1 in TRI and in QUAD. Each setting walks the same three moves (`include/sh4der_campath.h`: 8 m forward and back, a full turn on the spot, a circle of 4 m), each move twice: once for the frame time, once waiting for every render for the PVR's time.
2. **The walk** at weight 1, TRI: from the dry room out through the doorway, across the street to the ground's edge where the rain fades out, and back. Out reads the frame time, back the PVR's, in 8 bins along the way.
3. **Two result pages.** Page 1: each setting's frame time and the weather's own PVR time on each move. Page 2: the vertices, the verdict against 5 to 10 ms, and the walk's rows. A and B turn the pages; Start on the last page runs it all again; A held 2 s on the last page, or during the run, goes back to the suite's menu.

Reading page 1: the cost sweep's own lines say "shd: the shadow's own PVR ms" and "its map's render"; that wording is the library's, written for the shadow fade test. Here the column is the weather's own PVR time (the screen with the weather less OFF's screen at the same frame), and the map's render is 0: the line under the title says so.

Every value in the scene is invented for the test scene, to tune by eye.

The gusts come from a small table in `weather_scene.h` (`wx_gusts`, read by `wx_gust_at` and `wx_wind`), for this test only. A game's real gust schedule is the audio library's: a client reads its own and gives the gust to `sh4der_fx_wind` each step.

The puddles are held full for the whole run, so every setting draws the same puddles. The street is the same in every setting and comes off with OFF's screen time.

- `weather_scene.h`: the scene (plain C, host tested; the camera and the near cut are the library's, `include/sh4der_fxcam.h`): the street's quads and the lamp's light, the boxes, the puddles, the gust table, the run's settings, moves and walk.
- `weather.c`: the Dreamcast program.
- `test/weather_scene_test.c`: the moves clear of the house and the lamp, the walk through the doorway, the gusts, the street's strips, and the whole run counted through the library's draws (the vertices a setting: a host count).
- `build.py --tag <new tag>`: the host checks, then the ELF in `build/weather/` (refuses an existing file).
- `suite_card.json`: the suite menu card.

Credits: `CREDITS.md`. Guides: `wiki/effects/emit.md`, `wiki/effects/splash.md`, `wiki/effects/puddle.md`, `wiki/effects/costsweep.md`.
