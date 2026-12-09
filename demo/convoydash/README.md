# Convoy Dash

Convoy Dash is a road racing game for the Dreamcast. You fly a hover craft down a winding road across five planets, overtaking a convoy of slower craft, against a clock. Every planet you finish gives you more time. The run ends when the time runs out, and the five best scores are kept on a memory card.

Its author names two inspirations: Rad Racer, for the road, the clock and the time extensions, and Phantasy Star, for planets that each look like a place of their own. The game uses none of their art, music or names.

Each planet has a ground of its own: one mipmapped texture that slides and turns under a flat sheet as you fly. Distance fades the ground, the road and the craft into the horizon's colour through the PVR's fog table (`include/sh4der_fogcurve.h`). The title picture plays as a worn video tape shows it (`include/sh4der_vhs.h`).

## Playing

| Control | What it does |
|---|---|
| Start, on the title screen | Starts a run. The pad that pressed Start drives it. When the game was started from the suite's menu, Start first shows START RACE and MAIN MENU: up and down pick, A or Start confirms, B goes back. |
| Stick or D-pad, left and right | Steers. |
| A, or the right trigger | The throttle. |
| B, or the left trigger | The brake. |
| Start, during a run | Pauses, with RESUME, EXIT TO TITLE and, when the game was started from the suite's menu, EXIT TO MENU. Up and down pick, A or Start confirms, B resumes. EXIT TO TITLE drops the run without a score. |
| Y, held | Shows one small line: the last frame's time (F), the PVR's time (PVR), the vertices sent (V) and the polygons left out because the game's vertex array was full (X, normally 0). |

A rumble pack, if one is plugged in, buzzes during a run for a crash, a scrape, a gate and the time running out (`include/sh4der_rumble.h`). It stops on pause and on every other screen.

For the initials after a run: up and down change the letter, left and right move to the next one, and A or Start confirms.

The rules:

- **The clock is the sun.** It stands high when you have a minute or more and sinks toward the horizon as your time runs out. Under ten seconds the seconds also show as a number. You start with 60 seconds.
- **Each planet is 3 km of road and ends at a gate.** Flying through the gate adds 45 seconds on the first lap. After the fifth planet the road goes round again: the craft's top speed is a little higher each lap and the gates add 3 seconds less, down to 30.
- **Bends push you outward.** The faster you are, the harder you have to steer into them. Leaving the road slows you down; hitting the posts beside it is a crash.
- **The convoy.** Slower craft weave in three lanes. Touching one from close beside it scrapes speed off you. Running into one is a crash.
- **A crash** spins you for a second and a half and takes most of your speed. Nothing can crash you again for three seconds. There are no lives: a crash costs time.
- **Score.** One point per metre, 200 for each craft you overtake, 100 for each second left when you reach a gate, and 5,000 for a planet finished with no crash.
- When the time runs out the craft coasts to a stop. A score that enters the table asks for three initials and is saved.

Left alone on the title screen, the game drives a run by itself for a while, then shows the title again.

Up to four people can take turns: whoever presses Start drives the next run, and all scores go into the one table.

## Sound

The game has one song, "Convoy Dash". It starts on the title screen, plays on through the run the game drives by itself and into your run, loops, and fades out when the time runs out. It is 181.9 seconds long at 118 beats per minute, four beats to a bar, with its first beat 81 ms in; nothing in the game follows the beat. The initials and the save are silent.

The engine is one looped sound in eight gears: as the craft speeds up, the loop is played a quarter of an octave higher per gear. The other sounds are a crash, a scrape, a gate, an overtake, the start of a run, the time running out, and a tick for each change of an initial.

## The planets

| Planet | The ground | Its patches |
|---|---|---|
| Meadow | Grass | Sand |
| Dunes | Rippled sand | Red rock |
| Glacier | Cracked ice | Deep blue ice |
| Cinder | Dark crust with glowing seams | Lava |
| Prism | A grid of teal facets | Magenta crystal |

## How the planets change

Every planet's ground texture is in video memory from the start: 256 x 256 texels with ordinary mip levels, each level the one above it averaged. The ground changes to the next planet's as the craft flies through the gate. Over the last seventh of each planet the sky, the sun, the mesas, the posts and the haze cross over to the next planet's colours.

## What the ground cannot do

The ground is flat, with no hills: a flat sheet keeps one texture mapping under the whole road. The road bends freely, because a bend turns the texture under the ground and leaves the plane alone.

## Building

```
python demo/convoydash/build.py --tag <new tag>
python demo/convoydash/build.py --tag <new tag> --host-only
python demo/convoydash/build.py --tag <built tag> --stage <new folder>
```

Source KallistiOS's `environ.sh` first. The build runs the host tests, turns the two pictures in `art/` into textures (this needs Pillow), and writes `convoy-dash-<tag>.elf`. `--host-only` runs the host tests alone and needs no KallistiOS. The script never makes a disc image.

`--stage` writes what the disc needs into a new folder:

| On the disc | What it is | Where it comes from |
|---|---|---|
| `CONVOYD.BIN` | The program, as the suite's menu loads it. | The ELF of that tag. |
| `CVSFX/*.WAV` | The eight sound effects. | `sfx/`, made by `python -I demo/convoydash/tools/sfxgen.py`. |
| `CVDASH.ADP` | The song. | The one `.adp` file in `music/`, or `--music <file>`. |

The game runs without the song and without any effect that is missing; that part is silent.

`art/` holds the title picture and the logo as they were supplied, and `music/` the song as it was supplied beside the file made from it. The build reads them and never changes them.

## The files

| File | What it holds |
|---|---|
| `cv_rules.h` | The rules of a run in plain C: the road's bends, speed, the convoy, crashes, the clock, the score, the driver that plays by itself. |
| `cv_planets.h` | The five planets' colours and ground pictures in plain C. |
| `test/cv_rules_test.c` | The host test of both. |
| `cv_main.c` | Boot, the pads, the rumble pack, the frame loop, the way back to the suite's menu. |
| `cv_play.c` | The game's states, the high-score table and the memory card, through `include/sh4der_hiscore.h`. |
| `cv_world.c` | The 3D picture: ground, road, posts, gate, craft, beams, sky, sun and the haze. |
| `cv_hud.c` | The title picture through the tape wobble, the logo, the words and numbers, the pause menu, the credit line. |
| `cv_audio.c` | The song through `include/sh4der_music.h`, the engine and the sound effects. |
| `tools/sfxgen.py` | Makes the sound effects in `sfx/`. Standard library only. |
| `suite_card.json` | The game's entry for the suite's menu. |

## Settings

The numbers a player feels are macros at the top of `cv_rules.h`:

| Macro | Value | What it sets |
|---|---|---|
| `CV_ZONE_M` | 3000 | Metres of road per planet. |
| `CV_ROAD_W` | 7 | The road's half width, metres. |
| `CV_SPEED_MAX` | 75 | Top speed on the first lap, metres per second. |
| `CV_SPEED_LAP` | 5 | Top speed added per lap, up to `CV_SPEED_TOP` 95. |
| `CV_STEER` | 16 | Metres per second across the road at full stick. |
| `CV_DRIFT` | 0.4 | How hard a bend pushes the craft outward. |
| `CV_TRAFFIC` | 6 | Convoy craft on the road at once. |
| `CV_GAP_M` | 60 | The least distance between two of them, metres. |
| `CV_TIME_START` | 60 | Seconds on the clock at the start. |
| `CV_TIME_EXT` | 45 | Seconds a gate adds on the first lap. |
| `CV_TILE_M` | 12 | Metres one copy of the ground texture covers. A larger tile moves every band between levels further from the camera. |

## Pitfalls

- Include `sh4der_suite.h` in `cv_main.c` only. The suite's menu looks for one mark in the program and finds none when there are two.
- The PVR gives each 32 x 32 pixel tile a list of the polygons that touch it. A list that runs out drops every polygon sent after that, with no error. The tiles on the horizon hold every far ground row, and the title's tiles hold every row of the tape wobble, so `cv_main.c` asks for 32-word bins and `CV_OPB_SPARE` spare sets. Fewer, and the far road, the posts, the convoy and the title's words go missing.
- `cv_world_sync` writes the fog table's colour. Call it only after `sh4der_pvrx_wait_idle`, as `cv_main.c` does.
- The sky is drawn first in the opaque list with no depth test and no depth write. Anything drawn with that header after the world would cover it.
- The title picture's frame texture sets the PVR's texture stride to 640 (`include/sh4der_ca.h`). A stride texture of another width needs the stride set again.
- The save stalls the frame while the memory card is written. The game shows SAVING for a few frames first.
- The fault catcher is started after the sounds load. Loading them takes longer than the two seconds without a frame that it waits for.
- To change the song, replace the `.adp` file in `music/` (44,100 Hz, made by `tools/music_adpcm.py`). Keep one `.adp` file there, or give `--music`.
- `sfx/_preview_all.wav` is every effect in turn, to listen through. It is not staged.
