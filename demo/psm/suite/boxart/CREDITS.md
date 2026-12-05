# Suite disc box art: credits

Copyright (c) 2026 Jilted Valkyrie. The picture is part of SH4DER-PVR and is covered by the repository's `LICENSE`.

| Part | Where it comes from |
|---|---|
| The room (living room, sofa, table, ottomans, plants, lamp) | Own work, modelled from numbers (`demo/psm/ao/room/`). Its credits are `demo/psm/ao/CREDITS.md`: no third-party asset, texture or model is in it |
| The hens | Own work: the procedural hen of the town's mesh (`demo/psm/ao/CREDITS.md`) |
| The shading (baked ambient occlusion, the soft patch under each hen) | The AO split demo's scene C, drawn on the host by a software renderer (`demo/psm/ao/test/ao4_scene_test.c`, "boxart" mode) |
| The title letters | Own work: a 5 x 7 cell grid drawn in `boxart.py`. No font file is used, so no font licence applies |
| `boxart.py` | Own work. It uses Pillow (the Python imaging library, HPND licence) to compose the picture; Pillow is not shipped here |

SH4ZAM (Falco Girgis, MIT) does the maths of the render, as everywhere in this library.

## Files

- `boxart_render.png`: the 1920 x 1440 host render (the input of `boxart.py`).
- `boxart_1024.png`: the square master. `boxart_512.png`, `boxart_128.png`: smaller copies.

## Making the render again

From the repository root, with the room data already made (`python demo/psm/ao/build.py --room-only --out build/psm_ao/room`):

    gcc -O2 -std=gnu11 -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include -Iinclude -Ibuild/psm_ao/room -DAO4_TEST_ROOM \
        demo/psm/ao/test/ao4_scene_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -o build/ao4_scene_test -lm
    build/ao4_scene_test <folder> boxart 3  3.3 2.0 3.7  0.0 0.2 0.3  800  4 1 7

The arguments after `boxart` are: scale (x 640 x 480), eye x y z, target x y z, focal length in pixels, method 4 (baked room with the hens' moving patch), exaggerate 1, seconds of the hens' walk after the test's two minutes. The picture is `<folder>/boxart_raw.ppm`; convert it to `boxart_render.png`, then run `py boxart.py`.

## SH4DER-PVR's terms

- **SH4DER-PVR**, Copyright (c) 2026 Jilted Valkyrie: under the terms of the `LICENSE` file of SH4DER-PVR (this repository). SH4DER-PVR is not MIT. The original implementation, or substantially similar derivatives, may not be sold as standalone shading or effect source code, libraries, plugins, or software packages. A program built from this demo credits SH4DER-PVR and its author in its own credits, and keeps the copyright and licence notices with the source.
- **KOSMOS Maths** (`third_party/kosmaths`): a bridge layer on top of SH4ZAM, its own repository (https://github.com/JiltedValkyrie/kosmaths), MIT License, Copyright (c) 2026 Jilted Valkyrie. It is not owned by, maintained by, endorsed by or affiliated with Falco Girgis or the SH4ZAM project.
