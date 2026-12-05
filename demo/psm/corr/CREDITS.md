# Credits: corr-a, the texture filtering corridor

## Art

None of this art is in the repository. `demo/pl4nar/tools/fetch.py --root demo/psm/corr` checks the pack (table: `fetch_table.json`, with the sha256 of the downloaded pack) and `tools/corr_bake.py` bakes it. It is CC0 1.0, a public domain dedication: no credit is required; this row is thanks, and a record. The legal text is in `licenses/CC0-1.0.txt`.

| Pack | Author | Source | Licence | Used for |
| --- | --- | --- | --- | --- |
| Retro Textures Fantasy | Kenney (kenney.nl) | https://kenney.nl/assets/retro-textures-fantasy | CC0 1.0 | the floor (floor_stone_pattern), the walls (wall_brick_stone_center), the ceiling (floor_wood_planks_wide) and the doorway (door_metal_gate), upscaled and given mipmaps by `tools/corr_bake.py` |

## Own work

The corridor's layout, the torch, the bake tool and every line of the program are this repository's own work, under its `LICENSE` (Copyright (c) 2026 Jilted Valkyrie). The page font is `../psm_page.h`'s.

## Tools and libraries the build calls (none is vendored here, none is claimed)

| Tool | Licence | Role |
| --- | --- | --- |
| KallistiOS | the KallistiOS licence (BSD-style) | the Dreamcast runtime: PVR, controller |
| SH4ZAM, Copyright (C) 2025, 2026 Falco Girgis | MIT | all Dreamcast maths; linked as a library, its notice kept with it |
| Python 3, Pillow | PSF licence, MIT-CMU | the bake script |

## SH4DER-PVR's terms

- **SH4DER-PVR**, Copyright (c) 2026 Jilted Valkyrie: under the terms of the `LICENSE` file of SH4DER-PVR (this repository). SH4DER-PVR is not MIT. The original implementation, or substantially similar derivatives, may not be sold as standalone shading or effect source code, libraries, plugins, or software packages. A program built from this demo credits SH4DER-PVR and its author in its own credits, and keeps the copyright and licence notices with the source.
- **KOSMOS Maths** (`third_party/kosmaths`): a bridge layer on top of SH4ZAM, its own repository (https://github.com/JiltedValkyrie/kosmaths), MIT License, Copyright (c) 2026 Jilted Valkyrie. It is not owned by, maintained by, endorsed by or affiliated with Falco Girgis or the SH4ZAM project.
