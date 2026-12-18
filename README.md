# SH4DER-PVR

Shadow maps, normal maps, reflections and screen effects for the Sega Dreamcast, a console with (formerly) no shaders.

SH4DER-PVR is SH-4 software plus PVR compositing. It is not a PVR shader pipeline. For real PVR2 shader support, use HACC (link coming soon). Follow me on X: @jiltedvalkyrie

## Get it and keep it up to date

SH4DER-PVR pins its libraries (KOSMOS Maths, SH4ZAM and polly2-rtl) as submodules, each at an exact tested commit. Pull them with it.

Download:

```
git clone --recursive https://github.com/JiltedValkyrie/SH4DER-PVR.git
```

Update:

```
git pull
git submodule update --init --recursive
```

If you cloned without `--recursive`, run the second update command once.

![A skateboarder whose arms and body shadow themselves, from a shadow map the SH-4 draws in RAM](wiki/images/psm-self-shadow.png)

The Dreamcast's graphics chip (the PVR) has no pixel shader and no depth compare against a texture. SH4DER-PVR splits the work instead. The SH-4 (the CPU) does what a shader would: it draws a 16-bit depth map in RAM, compares each vertex against it, and lights vertices. The PVR does what it is good at: blended layers, small render targets and the fog table. The picture above is that route: a real-time shadow map in which a body shadows itself.

The PVR can also compare depth itself, per pixel, by turning its bump unit into a comparator, with the receiving surfaces cut into bands of equal depth. It works on a console, with some banding, at a higher cost; the [compare chain](wiki/shadows/bump-compare-chain.md) page has the method and measurements.

| | | |
| --- | --- | --- |
| ![Car shadow on a road](wiki/images/psm-route-b.png) | ![Normal map lit by blend passes](wiki/images/normalmap.gif) | ![Planar reflection](wiki/images/pl4nar.png) |
| [Shadow maps](wiki/effects/psm.md), drawn by the SH-4 or the PVR | [Normal maps](wiki/effects/normalmap.md) from blend passes, no bump unit | [Planar reflection](wiki/effects/pl4nar.md) through a small render target |
| ![Soft character shadows](wiki/images/sh4dow.png) | ![Heat haze](wiki/images/hexheat.gif) | ![Water](wiki/images/water.png) |
| [Soft character shadows](wiki/effects/sh4dow.md) per vertex | [Heat haze](wiki/effects/hexheat.md) | [Water](wiki/effects/water.md): waves and Fresnel |

Every effect, with its header, maturity and version, is on the [features page](wiki/features.md).

## A shadow map in one frame

This is route B from the [shadow map page](wiki/effects/psm.md): the SH-4 draws the casters into a 256 x 256 depth map (128 KB of RAM) and gives each ground vertex one light byte, which you multiply into its vertex colour.

```c
#include "sh4der_psm_raster.h"

#define MAP 256u
static uint16_t depth[MAP * MAP] __attribute__((aligned(32)));
static sh4der_psm_raster_t r;

void shadow_frame(const sh4der_psm_t *map,
                  const float (*cpos)[3], unsigned cnv, const uint16_t (*cidx)[3], unsigned cnt,
                  const float (*gpos)[3], unsigned gnv, uint8_t *glit) {
    static const float gx[3] = { 1.0f, 0.0f, 0.0f }, gz[3] = { 0.0f, 0.0f, 1.0f };
    float lo, hi;
    unsigned i;

    /* start the map over the casters' depth range; no map this frame means all lit */
    if (!sh4der_psm_raster_key_range(map->light, &cpos[0][0], 3u * sizeof(float), cnv, &lo, &hi)
            || !sh4der_psm_raster_begin(&r, map, depth, MAP, lo - 0.25f, hi + 0.25f)) {
        for (i = 0; i < gnv; i++)
            glit[i] = 255u;
        return;
    }

    /* draw every triangle that casts a shadow */
    for (i = 0; i < cnt; i++)
        sh4der_psm_raster_tri(&r, cpos[cidx[i][0]], cpos[cidx[i][1]], cpos[cidx[i][2]]);

    /* one light byte for each ground vertex, with a soft edge */
    sh4der_psm_raster_lit_n(&r, &gpos[0][0], 3u * sizeof(float), gnv, gx, gz,
                            SH4DER_PSM_BIAS_A, SH4DER_PSM_BIAS_B, 1, glit, 1u);
}
```

The map itself (`map`) is placed once a frame over what the camera sees, with `sh4der_psm_build_uniform` or `sh4der_psm_build_warp`. The [shadow map page](wiki/effects/psm.md) walks through the whole frame, including the models and the matrix to reload afterwards, and when to pick route A, where the PVR draws the map instead.

## Getting the most speed

Every Dreamcast game makes two kinds of transfer many times a frame: it sends vertices to the graphics chip, and it moves pictures between RAM and video memory. The library ships fast paths for both. Every number below was measured on a real console ([bus and DMA ledger](wiki/hardware/ledger-bus-dma.md)).

| Job | Plain way | Fast way | Measured |
| --- | --- | --- | --- |
| Send vertices while the PVR draws | Copy into a staging buffer, then `pvr_prim`: 655 ns a vertex | [KOSMOS Maths store-queue senders](wiki/methods/sq-vertex-submit.md) (`ksma_sqsend_*`): each vertex is written once, straight into the SH-4's store queues | 246 ns a vertex |
| Send vertices, best case | KallistiOS `pvr_dr`: 228 ns a vertex | The `_fmovd` senders, with the matrix kept loaded | 159 ns a vertex |
| Upload 512 KB to video memory | Store queue (`pvr_txr_load`): 216 to 224 MB/s | DMA on channel 2 | 498 MB/s |
| Copy video memory back to RAM | A CPU loop over uncached video memory: KallistiOS has no DMA in this direction | [PVR DMA](wiki/effects/pvrx.md) (`sh4der_pvrx_vram_download_start`, `_busy`, `_end`), which runs in the background while the CPU keeps working | 37 MB/s, every byte right |

The copy back to RAM lets a game move a texture out of video memory when it runs short, and bring it back later without reading the disc again or spending CPU time on the copy.

[KOSMOS Maths](https://github.com/JiltedValkyrie/kosmaths) is a separate, header-only library of SH-4 routines that SH4ZAM does not have: the vertex senders, batch transforms and the texture twiddle, among others. It comes here as a submodule, and you can also use it on its own.

For fast world geometry and moving objects, read the [KOSMOS Maths settings and object guide](third_party/kosmaths/README.md#fast-vertices-settings-and-world-objects). It explains how to prepare meshes once at load, split the world into small pieces drawn together (batches), skip objects outside the camera view, and send vertices straight to the graphics chip. Start with `KSMA_MESH_STRIPS`, which stores vertices in drawing order for speed at the cost of extra RAM.

On one Dreamcast test map, this path cut CPU drawing work from **35.1 ms to 13.8 ms per frame**, and whole-frame time from **47.7 ms to 28.0 ms**. The map used 521 pieces, each with at most 256 source vertices before preparing the strips. These averages cover map drawing only, with CPU work and graphics work running one after the other. The guide explains each number and links the [full test report](wiki/research/fast-vertex-path-bench.md).

## Documentation

| Page | What it holds |
| --- | --- |
| [What do you want to make?](wiki/start-here/what-do-you-want.md) | Which effect gives the look you want |
| [Setup](wiki/start-here/setup.md) and [first hour](wiki/start-here/first-hour.md) | Getting a first scene on screen |
| [Effects](wiki/effects/README.md) | One page per effect: what it does and how to use it |
| [Reference](wiki/reference.md) | Every call and tuning table, the tests, the demos, the real-hardware rules |
| [Glossary](wiki/glossary.md) | What the words mean |
| [Reset buttons](wiki/effects/reset.md) | Hold A, B, X, Y and Start to leave a program and go back to the loader |

## Add it to a project

You need [KallistiOS](https://github.com/KallistiOS/KallistiOS) (the Dreamcast SDK) and [SH4ZAM](https://github.com/gyrovorbis/sh4zam) 0.11.0 (the SH-4 maths library). [KOSMOS Maths](third_party/kosmaths) comes as a submodule, so clone with `git clone --recurse-submodules`.

Each effect is one header in `include/`, plus a `.c` file in `src/` when it draws. Put `include` and SH4ZAM's `include` on your include path, then either:

1. run `make dc SH4ZAM=/path/to/sh4zam` and link `build/libsh4der_core.a`; or
2. compile `src/sh4der_core.c` and the `.c` files of the effects you use with `kos-cc` and the flags in the Makefile's `DC_FLAGS`.

To let a player leave the program by holding A, B, X, Y and Start, include `sh4der_reset.h` after `<kos.h>` and call `sh4der_reset_install()` once at the top of `main` ([reset buttons](wiki/effects/reset.md)).

## Build and test

```sh
make test                            # every test on a PC, against SH4ZAM's software back end
make dc SH4ZAM=/path/to/sh4zam       # the Dreamcast library: build/libsh4der_core.a
make test-dc SH4ZAM=/path/to/sh4zam  # the tests as Dreamcast programs
make demo                            # the demo disc
```

Test on a real Dreamcast before you call an effect done: an emulator forgives faults a console does not. See [real hardware notes](wiki/reference.md#real-hardware-notes).

## Credits and license

SH4DER-PVR is by Jilted Valkyrie, 2026. GitHub: [JiltedValkyrie](https://github.com/JiltedValkyrie). The credit line to show in a client's credits:

> SH4DER-PVR, Copyright (c) 2026 Jilted Valkyrie, under the terms of its LICENSE file. Dreamcast math: SH4ZAM by Falco Girgis (MIT License).

The soft shadows, the foot cones and the heightfield sun are part of this library, under its LICENSE.

SH4DER-PVR is not MIT: its terms are the [LICENSE](LICENSE) file. The original implementation, or substantially similar derivatives, may not be sold as standalone shading or effect source code, libraries, plugins, or software packages.

Dreamcast math: [SH4ZAM](https://github.com/gyrovorbis/sh4zam), a separate project by Falco Girgis that SH4DER-PVR depends on, Copyright (c) 2025, 2026 Falco Girgis, MIT. Keep that notice with SH4ZAM.

Dreamcast kernels: [KOSMOS Maths](third_party/kosmaths) is its own repository (a git submodule pinned to one commit, MIT, Copyright (c) 2026 Jilted Valkyrie), a bridge that is not owned by, maintained by, endorsed by or affiliated with Falco Girgis or the SH4ZAM project. Clone with `git clone --recurse-submodules`, or run `git submodule update --init`. It holds routines SH4ZAM does not have: it uses SH4ZAM as its library and adds the batch and array kernels, and where SH4ZAM has a routine it only wraps it. **It is not affiliated with, endorsed by or maintained by Falco Girgis or the SH4ZAM project: report problems with it here, not to them.** The ocean demo uses `ksma_project_vertices` and `ksma_vec3_normalize_safe`.

QR codes: the QR Code generator library (C) by Project Nayuki, MIT License (https://www.nayuki.io/page/qr-code-generator-library). The QR test set (`include/sh4der_qrpage.h`) uses it as a library; its two files are not in this repository (`demo/psm/tools/fetch.py` downloads them, sha256 checked), and its copyright and permission notice stays in them.

Drawing: [KallistiOS](https://github.com/KallistiOS/KallistiOS), under its own license.

The license is in [LICENSE](LICENSE).

## Credits

This library is a collaboration between the mind of Jilted Valkyrie, her visual effects industry experience, her sleepless nights researching Dreamcast hardware, and, with the assistance of the Claude Squad: Lead, Senior, Junior, Scholar, Parity, Gouache, and Cortana; for their expertise in contextual application and all of their time spent debating about the direction and application with each other.
