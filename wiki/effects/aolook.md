---
title: "Corner darkening look [aolook]: making baked corner shading read plainly"
tags: [effect, aolook, ao, routine]
updated: 2026-12-06
sources: [include/sh4der_aolook.h, test/aolook_test.c, README.md "The aolook helper"]
---
# Corner darkening look [aolook]: making baked corner shading read plainly

**What you will learn:** why baked corner shading can vanish in a sunny scene, and the one-line curve that brings it back.
**For:** a programmer who baked corner shading ([aomesh](aomesh.md), [aobake](aobake.md)) and sees little difference on screen.

## What it is

Baked corner shading only dims the soft, shadowless (ambient) part of the light. In bright sun that part is small, so the creases hardly show. This helper bends the baked share so deep corners get darker while open surfaces stay exactly as they were. 0 stays 0, 1 stays 1, and no value ever gets brighter.

**What it looks like:** the same bake, but the corners and the foot of each wall read clearly as darker.

## The three looks

| Look | What it does |
|---|---|
| `SH4DER_AOLOOK_PLAIN` | The share as baked. |
| `SH4DER_AOLOOK_STRONG` | The share squared: creases clearly darker. |
| `SH4DER_AOLOOK_DEEP` | The share to the fourth power: deep corners near black. |

## Try this first

1. Use `SH4DER_AOLOOK_STRONG`.
2. Where you build your table of ambient light per baked byte, put each share through `sh4der_aolook_share(SH4DER_AOLOOK_STRONG, a)`.
3. Still too faint: switch to `SH4DER_AOLOOK_DEEP`.

Header: [include/sh4der_aolook.h](../../include/sh4der_aolook.h).

## How to add it

1. Make a 256-entry table, one entry a baked byte. For each byte `b`: `a = b / 255.0f`, then `share = sh4der_aolook_share(look, a)`, then the entry is the ambient colour x `share`.
2. Rebuild the table only when the light or the look changes. Each vertex then reads its entry: nothing extra a vertex.
3. For a settings panel, `sh4der_aolook_name(look)` gives the row's text. `SH4DER_AOLOOK_N` (3) is the number of looks, for stepping through them. An unknown look is treated as plain.

## Settings

No tuning numbers: the three looks are kinds. Constants in the header: `SH4DER_AOLOOK_PLAIN` 0, `SH4DER_AOLOOK_STRONG` 1, `SH4DER_AOLOOK_DEEP` 2, `SH4DER_AOLOOK_N` 3.

## Pitfalls

- **Apply it to the table, not the baked bytes.** Then the look can change with no new bake.
- **It still only dims ambient light.** A scene with strong sun and very little ambient shows less, whatever the look.

## See also

- [aobake](aobake.md), [aomesh](aomesh.md): the bakes that make the bytes.
- [Shadow fade by distance [distfade]](distfade.md).
