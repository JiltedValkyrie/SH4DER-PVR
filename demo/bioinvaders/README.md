# Bio Invaders

A game for one player on the Dreamcast, built on SH4DER-PVR. You look down a microscope at living tissue under a blood vessel. Germs get in through cracks and multiply. You run the body's defence: you decide where the white cells go and where the defences stand. One game is one infection, and you can beat it.

This page says how to play it, what is on the screen, and how to build it.

## Playing

You win by getting rid of every germ before the fever fills the thermometer on the left. White cells ride the blood along the top: open a gate in the vessel's wall with X so they can climb out and fight.

On the title screen press Start. Pick Easy, Normal or Hard with left and right, then press A or Start. Under the difficulties, HOW TO PLAY shows the goal and the buttons; it is also shown once before your first game. When the game was started from a disc's menu, MAIN MENU sits under it and goes back to that menu. During play, a line at the bottom of the screen says what each button does.

| Button | What it does |
|---|---|
| Stick or D-pad | Moves the microscope. The crosshair in the middle of the view is where you act. |
| A, tapped | Sounds an alarm. The white cells near the crosshair crawl to it. |
| A, held | Calls every white cell in the tissue. |
| X | Marks a gate on the vessel's wall. Put the crosshair on the wall first. |
| Y | Posts a big eater at the crosshair. |
| B, held on a crack | Plugs the crack. It takes three seconds. |
| R trigger | Focus. Pressed in, the microscope looks deep into the tissue. |
| Start | Pauses the game. The pause menu has RESUME, EXIT TO TITLE, and EXIT TO MENU when a disc's menu started the game. |

A Rumble Pack in the controller buzzes hard when a swimmer reaches the blood, at each quarter of the fever thermometer and when the game is lost. It gives a small knock when you place a gate, a plug or a big eater and when a white cell dies, and a lighter buzz when you win.

How a game goes:

1. White cells ride the blood along the top of the field. They cannot reach the tissue until you mark a gate. They climb out where the gate is, so a gate decides where your help arrives.
2. In the tissue a white cell hunts the germs near it by itself. It does not see far. Your alarm sends white cells to where they are needed.
3. A white cell dies after it has eaten six germs.
4. Every germ eaten gives one energy. A gate costs 4, a plug 8 and a big eater 10.
5. A big eater stays where you put it and eats every germ that comes inside its circle.
6. A crack shows once its first germ has come through. A plugged crack lets no more germs in.
7. The fever rises while more than a few germs are alive. When the thermometer is full, the game is lost.
8. The game is won when no germ is alive and no crack can let another in.

## The infections

Each game picks one kind of germ. Normal mixes in one crack of a second kind, and Hard two.

| Germ | Colour | What it does | What helps |
|---|---|---|---|
| Clumpers | Yellow-green | Divide fast where they sit | Get white cells to the colony early |
| Swimmers | Cyan | Come in a rush and swim for the vessel. Each one that reaches the blood makes the fever jump | Gates above them, so white cells meet them at the wall |
| Burners | Orange | Poison a circle round themselves. A white cell inside it dies | A big eater. The poison does not hurt it |
| Hiders | Violet | Go inside a tissue cell after a few seconds. White cells cannot find them there | Hold R and look at them. The cell they are in turns pale violet, and they can be hunted for four seconds |
| Slime builders | Olive | Grow a coat that makes them slow to eat | Reach them before the coat is whole |

## What is on the screen

- The round view is the microscope's eyepiece. The pink cells are tissue. The red band at the top of the field is the blood vessel, with red cells drifting in it.
- White cells are pale with a purple nucleus. Big eaters are larger and lilac, with a faint circle that shows their reach.
- The thermometer on the left is the fever.
- The squares on the right are your energy.
- Small arrows on the rim of the eyepiece point at germs and open cracks that are out of view. A white arrow is a crack.
- The number at the top right is the score.
- "SH4DER-PVR by Jilted Valkyrie (2026)" is at the bottom of every screen.

## Scoring and the memory card

Each germ eaten is 10 points on Easy, 20 on Normal and 30 on Hard. A win adds a large bonus, more for a fast win, for a low fever and for each white cell still alive. A win always scores more than a loss on the same difficulty.

The best five scores are kept in the file BIOINVADERS on the first memory card, with three initials each. With no card, or a full one, the scores last until the console is switched off, and the menu says so. A memory card with a screen shows the fever during play.

## Building

```
python demo/bioinvaders/build.py --tag <new tag>
python demo/bioinvaders/build.py --tag <built tag> --stage <new folder>
```

The first command runs the host tests and builds `bio-invaders-<tag>.elf`. Source KallistiOS's `environ.sh` first. Add `--host-only` to run only the host tests, which need no KallistiOS.

The second command copies what the disc needs into a new folder: the program as `BIOINVAD.BIN`, the sound effects in `BISFX/`, the songs `BITITLE.ADP` and `BILOOP.ADP`, and the title picture `BITITLE.TEX`. The picture is made from the original in `art/` by `tools/bi_art.py`, which needs Pillow. The script makes no disc image.

## How the program is laid out

| File | What it holds |
|---|---|
| `bi_sim.h` | The rules, in plain C with nothing drawn: germs, cracks, white cells, gates, big eaters, the fever, the difficulties and the score |
| `bi_view.h` | What a frame draws, as vertex records, in plain C |
| `bi_sfx.h` | The one table of sound effects: each sound's file, volume and the least time between two plays |
| `bi_main.c` | The Dreamcast program: the pad, the screens, the sounds, the memory card and the frame |
| `test/bi_sim_test.c` | The host test of the rules. Three scripted players of different skill play every infection on every difficulty |
| `test/bi_view_test.c` | The host test of what a frame draws |
| `build.py`, `tools/bi_art.py` | The build and the picture converter |
| `art/`, `music/`, `sfx/` | The title art, the two songs and the sound effects, as they were made |

Each frame the PVR draws four hidden pictures before the screen: the tissue's cells (the library's cells effect, `include/sh4der_cells.h`) and the rims, bodies and nuclei of everything alive (the blobs effect, `include/sh4der_blobs.h`). On screen the three blob pictures are drawn only over the parts of the view that hold a cell or a germ. A white cell under the vessel's wall glows through it (the X-ray order, `include/sh4der_xray.h`). The alarm sends light rings out across the tissue (`include/sh4der_ripple.h`). The focus is a haze read from the PVR's fog table, made again each frame for where the microscope is focused (`include/sh4der_fogcurve.h`). The title, the difficulty screen and HOW TO PLAY show the title picture as a worn video tape plays it (`include/sh4der_vhs.h`), with the words held still over it. The high scores use the library's high-score helper (`include/sh4der_hiscore.h`), the songs its music player (`include/sh4der_music.h`), and the Rumble Pack its rumble helper (`include/sh4der_rumble.h`).

Credits are in `CREDITS.md`.
