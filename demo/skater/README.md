# Skater demo

A cartoon skater built from boxes (`include/sh4der_boxfig.h`) rolls round a ring on a four-wheel board (`include/sh4der_skate.h`) over a clay floor. His mohawk is shell fur (`include/sh4der_fur.h`). Route B's self-shadow (`include/sh4der_psm_raster.h`, a fixed sun) lets his limbs, board and the floor shadow each other. It runs by itself; A+B+X+Y, or A held 2 s, goes back to the suite menu.

- `skater_scene.h`: the scene (plain C, host tested).
- `skater.c`: the Dreamcast program.
- `test/skater_scene_test.c`: checks and a software preview (`make test-demo`).
- `build.py --tag <new tag>`: host tests, then the ELF in `build/skater/` (refuses an existing file).
- `suite_card.json`: the suite menu card.

Status: PROTOTYPE, NOT RUN on a console. Credits: `CREDITS.md`. Guides: `wiki/effects/boxfig.md`, `wiki/effects/skate.md`, `wiki/effects/fur.md`.
