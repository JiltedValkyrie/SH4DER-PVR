# PVR DMA queue spike

A console test of the [PVR DMA Transfer Queue](../../wiki/effects/dmaq.md). Real textures from this repository are swapped in and out of video memory through the queue, the way a game swaps a weapon's textures. The queue copies on channel 3 of the SH-4's DMA controller, up and down, and the result page says so. Every copy, in both directions, is checked word for word.

## The textures

All of them come from this repository, at their real sizes. `tools/dq_assets.py` writes them as C arrays at build time:

| Texture | Where it comes from | Bytes |
|---|---|---|
| PVR hacks title picture | `demo/pvrhacks/art`, through `demo/pvrhacks/tools/title_art.py` | 614,400 |
| The Paper Dancers title picture | `demo/thepaperdancers/art`, through the same tool | 614,400 |
| Bio Invaders title picture | `demo/bioinvaders/art`, through `demo/bioinvaders/tools/bi_art.py` | 614,400 |
| Box art 512 | `demo/psm/suite/boxart/boxart_512.png` as RGB565 | 524,288 |
| Box art 256 | the texels of `demo/psm/suite/boxart/0GDTEX.PVR`, as the file holds them | 131,072 |
| Icon 128 | `demo/psm/suite/boxart/boxart_128.png` as RGB565 | 32,768 |

## What it does

Four places in video memory (slots) each hold one texture. A swap copies a slot's texture down to RAM and the next texture up into the same place. Half the swaps are pushed between scenes and half inside the scene just before its finish, so they start the moment the scene is handed off. Each frame also sends 12,288 vertices through the store queues. A round is a number of copies: four uploads that fill the slots, the swaps, and a last download of every slot. The first 120 frames of each round push no copies, so the result page can show the frame times, render times and the tile accelerator's error counts for the vertex load alone, next to those while copies run.

## The budget sweep

The program runs three rounds in one boot, one per byte budget: the bytes the queue may start between a scene's hand-off and the next scene's begin (`sh4der_dmaq_budget`). A smaller budget moves fewer bytes per frame, so its round has fewer copies, and the rounds with a budget all run about the same number of frames:

| Budget per gap | Copies in the round |
|---|---|
| 8 KB | 64 |
| 32 KB | 256 |
| no limit | 512 |

The result page starts with two lines per round: whether its checks passed, the copy rate up and down, the frame period (mean and longest, from one return of the ready wait to the next) while copying and in the quiet frames, and the PVR's mean render time in both. Each round's full checks follow, then two graphs: the copy rate and the mean frame period for each budget.

The program boots into the sweep. When it ends, its result page appears. Start on the result page runs the sweep again. A and B turn the pages.

| On screen | What it shows |
|---|---|
| Four pictures | The slots as they are in video memory. A slot that is being swapped is not drawn |
| The square under each | Green: its last download was right. Red: it had wrong bytes. Grey: not checked yet |
| The blue bar along the top | The copies pushed so far |
| Three bars at the bottom | The SH-4's time (white), the PVR's render time (cyan) and the DMA's busy time (yellow) in the last frame; one pixel is 0.05 ms and the white tick is one 60 Hz frame. B hides them |

## Building

Source KallistiOS's `environ.sh` first, then:

    python demo/dmaq/build.py --tag <new tag> --art-python <python with Pillow and numpy>

It runs `test/dmaq_test.c` on the host, writes the textures into `build/dmaq/assets-<tag>/`, and builds `build/dmaq/sh4der-dmaq-<tag>.elf`. It builds no disc.

## Running over the network

A build made with `--netrun` prints its result as text and then starts dcload-ip again, so the console takes the next program. The ELF carries a copy of the dcload-ip binary for this (`--dcload <dcload.bin>`, or the `DCLOAD_BIN` variable). dcload-ip has its own licence. The copy is in network test ELFs only, never in a disc or in the library.
