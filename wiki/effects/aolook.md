---
title: "Corner darkening look [aolook]: making baked corner shading read plainly"
tags: [effect, aolook, ao, routine, prototype]
updated: 2026-11-29
sources: [include/sh4der_aolook.h, test/aolook_test.c, README.md "The aolook helper", demo/psm/psm_scene.h, AGENTS.md "Files"]
---
# Corner darkening look [aolook]: making baked corner shading read plainly

**What you will learn:** why baked corner shading can be hard to see in a sunny scene, and the one-line curve that makes it show.
**For:** a programmer who baked corner shading ([aomesh](aomesh.md), [aobake](aobake.md)) and sees no difference on screen.

> **In plain words.** Baked corner shading only dims the soft, shadowless part of the light. In bright sun that is a small share, so the dark creases hardly show. This bends the baked number so deep corners get darker while open surfaces stay as they were.

## Try this first

1. Start with `SH4DER_AOLOOK_STRONG` (the share squared). ADVISED, no console run.
2. Apply `sh4der_aolook_share(look, a)` where the table of ambient parts is made, not to the baked bytes. ADVISED.
3. If the creases still do not read, `SH4DER_AOLOOK_DEEP` (fourth power). ADVISED.

On a console: NOT RUN, no figures.

## What it does

PLAIN keeps the share as baked. STRONG squares it, DEEP takes it to the fourth power. 0 stays 0, 1 stays 1, and no share goes above its plain value. Because it works in a 256-entry table, it costs a few multiplies when the light or the look changes and nothing a vertex.

Header only. Version PROTOTYPE v0.1, host tested (`test/aolook_test.c`); NOT RUN on a console.

## Cost

| Item | Cost | Status |
|---|---|---|
| CPU | 1 to 3 multiplies a table entry, when the light or the look changes | NOT MEASURED. ESTIMATE |
| VRAM / RAM | 0 | |

## Tuning

None: the three looks are kinds, not numbers.

## Pitfalls

- A look made from the baked bytes would need a new bake for each change: use the table.
- It dims only the ambient part: a scene with strong sun and little ambient shows less.

## Open

- How it looks on a console (the playable town starts on STRONG, NOT RUN).

## Related

- [Baked corner shading [aobake]](aobake.md), [Mesh occlusion bake [aomesh]](aomesh.md), [Shadow fade by distance [distfade]](distfade.md)
