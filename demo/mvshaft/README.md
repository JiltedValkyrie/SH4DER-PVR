# Light Shaft

This demo is for Dreamcast programmers who want light through a window, or any sharp-edged patch
of light, at no extra fill cost. It shows how the PowerVR's modifier volumes can light part of a
scene rather than shade it.

A small room is lit by a shaft of light from a window. The floor, the walls and three crates are
brighter and tinted where the shaft reaches them, the crates cast shadows inside the shaft, and a
faint sheet of the shaft's colour shows the beam in the air. The camera swings slowly round the
open corner of the room.

## Controls

| Button | What it does |
|---|---|
| A | Changes the shaft's colour: warm sun, cold moon, green, rose |
| X | Makes the shaft stronger |
| B | Makes the shaft weaker |
| Y | Turns the beam in the air on and off |

## How it is done

The shaft is a modifier volume: a closed prism that the PVR tests every pixel against without
drawing it. The prism is the window pushed along the light's direction down to just under the
floor (`sh4der_modbox_extrude`), sent as an inclusion volume (`include/sh4der_modbox.h`).

Every surface is compiled in two-volume mode (`pvr_poly_cxt_txr_mod`, `pvr_poly_cxt_col_mod`).
In this mode each vertex carries two sets of colours, and the PVR picks one set for each pixel
from whether that pixel lies inside a modifier volume. Here the first set is used outside the
shaft. The second set, brighter and tinted with an added offset colour, is used inside it. So
the shaft's edge is exact on every surface and costs no extra fill.

Each crate casts a shadow inside the shaft. The crate's top is pushed along the light the same
way, giving a second prism that reaches down to the floor. It is sent after the shaft as an
exclusion volume: a pixel inside it counts as outside the shaft, so the floor behind the crate,
seen from the window, keeps its unlit colour. `include/sh4der_modbox.h` describes what inclusion
and exclusion volumes do on the chip.

The beam in the air is the prism's four sides drawn once more in the translucent list, the PVR's
list for see-through polygons, which it draws after the solid ones. They are added over the scene
(blend ONE, ONE), bright at the window and fading toward the floor.

The light's direction is fixed, so the prisms and the surfaces' lighting are worked out once at
load. Vertices go to the PVR through the store queue, the SH-4's 32-byte write buffer that sends
a whole vertex in one burst (`include/sh4der_sqsend.h`). A two-volume textured vertex is 64 bytes
and goes as two 32-byte records. The textures are copied to video memory by PVR DMA, the
graphics chip's own copy engine, which moves the data without the CPU
(`sh4der_pvrx_vram_upload`).

## Building

    python demo/mvshaft/build.py --tag <new tag> --art-python <python with Pillow and numpy>

Source KallistiOS's `environ.sh` first. The build first scans `mvshaft.c` for calls the Dreamcast
code standard forbids. The ELF lands in `build/mvshaft/`. Credits are in `CREDITS.md`.
