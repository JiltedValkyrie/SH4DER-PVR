---
title: What SH4DER-PVR is
tags: [start, overview]
updated: 2026-12-06
sources: [README.md, AGENTS.md, LICENSE]
---
# What SH4DER-PVR is

**What you will learn:** what the library does, what it needs, and where each part lives.
**For:** anyone opening this repository for the first time, person or agent.

SH4DER-PVR is a library of visual effects for the Sega Dreamcast. The Dreamcast has no programmable shaders, so each effect is built from what the hardware does have:

- the **SH-4** main processor, with its fast vector maths;
- the **PowerVR2** graphics chip (the "PVR"): a tile renderer with fixed blending, fog and bump units.

An effect here is a small amount of maths, run per frame or per vertex, plus a way of drawing that the PVR can do cheaply.

The library is licensed work, not a free sample. Before using any of it, read [License and credit](license-and-credit.md).

## What it does

It gives you ready-made effects: glow, water, shadows, reflections, weather, screen filters and more. You call them from your own game. To find the one you want, start at [What do you want to make?](what-do-you-want.md).

## The parts

| Part | Where | What it is |
|---|---|---|
| The effects | `include/sh4der_*.h`, `src/sh4der_*.c` | One header (and often one `.c`) per effect. Headers are portable and run on your computer. Some `.c` files are the Dreamcast drawing code; others are plain maths and build on your computer too (for example `src/sh4der_core.c`, `src/sh4der_bloom.c` and the soft shadow files). See [the effect pages](../effects/README.md). |
| Shared core | `include/sh4der_core.h`, `src/sh4der_core.c` | Maths helpers, the soft edge ("feather"), shapes, the breath tracker and the glint. |
| Soft character shadows | `include/sh4dow_dc.h`, `include/sh4dow_heightfield.h`, `src/sh4dow_*.c` | Limb columns that shade a character's vertices, foot cones, and the sun over a heightfield. Page: [soft character shadows](../effects/sh4dow.md). |
| Tests | `test/*.c`, `make test` | Tests that run on your computer. |
| Demos | `demo/` | The demo disc, the ocean, the street reflection demo, the torch walk, and the shadow programs in `demo/psm/`. |

## What it needs

- **SH4ZAM** (MIT, Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors): the maths library for the SH-4. It is a separate project, used as a library and never edited here. Every square root, sine, reciprocal and matrix step goes through it. It is a git submodule of this repository: see [Setup](setup.md). Our own SH-4 kernels live in `kosmaths`, a separate repository under its own MIT licence (Copyright (c) 2026 Jilted Valkyrie), pinned as a git submodule. It is a bridge to SH4ZAM and is not owned by, maintained by, endorsed by or affiliated with Falco Girgis or the SH4ZAM project.
- **KallistiOS** (KOS): the Dreamcast operating system and drawing library the `.c` files call.

SH4ZAM is required. Tools and tests on your computer run on its software back end.

## Related

- [Setup](setup.md): build, test, get SH4ZAM.
- [Call orders](call-orders.md): how each effect is called.
- [Budgets](../limits/budgets.md) and [Recommended limits](../limits/recommended-limits.md): what fits in a frame.
- [Maturity page](../status/maturity.md): how far each part has been proven.
- [Hardware notes](../hardware/README.md)
- [Glossary](../glossary.md)
