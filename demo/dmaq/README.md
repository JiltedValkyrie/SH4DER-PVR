# PVR DMA queue spike

A console test of the [PVR DMA Transfer Queue](../../wiki/effects/dmaq.md). Real textures from this repository are swapped in and out of video memory through the queue, the way a game swaps a weapon's textures. Every copy, in both directions, is checked byte for byte.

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

Four places in video memory (slots) each hold one texture. A swap copies a slot's texture down to RAM and the next texture up into the same place. Half the swaps are pushed between scenes and half inside the scene just before its finish, so they start the moment the scene is handed off. Each frame also sends 12,288 vertices through the store queues. The round is 1,500 copies: four uploads that fill the slots, the swaps, and a last download of every slot. The first 120 frames push no copies, so the result page can show the tile accelerator's error counts for the vertex load alone and for the time copies run.

The program boots into the round. When it ends, its result page appears. Start on the result page runs the round again. A and B turn the pages.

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
