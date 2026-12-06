---
title: "Corner darkening look [aolook]: making baked corner shading easy to see"
tags: [effect, aolook, ao, routine]
updated: 2026-12-06
sources: [include/sh4der_aolook.h, test/aolook_test.c, README.md "The aolook helper"]
---
# Corner darkening look [aolook]: making baked corner shading easy to see

**What you will learn:** why baked corner shading can almost vanish in a sunny scene, and the one-line curve that brings it back.
**For:** a programmer who baked corner shading ([aomesh](aomesh.md) or [aobake](aobake.md)) and sees little difference on screen.

## What it is

Baked corner shading (ambient occlusion) gives each vertex a byte that says how open it is, and you use it to dim the ambient light: the soft, shadowless light that comes from all around. In bright sun the ambient light is only a small part of the total, so the darker corners hardly show.

This helper (`include/sh4der_aolook.h`) bends the baked value along a curve, so deep corners get darker while open surfaces stay exactly as they were. A value of 0 stays 0, 1 stays 1, and no value ever gets brighter.

**What it looks like:** the same bake, but the corners and the foot of each wall are clearly darker.

## The three looks

| Look | What it does |
|---|---|
| `SH4DER_AOLOOK_PLAIN` | Uses the value as it was baked. |
| `SH4DER_AOLOOK_STRONG` | Squares the value, so creases are clearly darker. |
| `SH4DER_AOLOOK_DEEP` | Raises the value to the fourth power, so deep corners are nearly black. |

## Try this first

1. Use `SH4DER_AOLOOK_STRONG`.
2. Where you build your table of ambient light for each baked byte, put each value through `sh4der_aolook_share(SH4DER_AOLOOK_STRONG, a)`.
3. If the corners are still too faint, switch to `SH4DER_AOLOOK_DEEP`.

Header: [include/sh4der_aolook.h](../../include/sh4der_aolook.h).

## How to add it

The baked byte for a corner says how much of the ambient light (the even, directionless light that fills the scene) the corner keeps. Divided by 255 it becomes the **share**, a fraction from 0 (fully shaded) to 1 (fully open).

1. Make a table with 256 entries, one for each possible baked byte. For each byte `b`, work out `a = b / 255.0f`, then `share = sh4der_aolook_share(look, a)`. The table entry is the ambient colour times `share`.
2. Build the table again only when the light or the look changes. Each vertex then just reads its entry, so the look adds no work per vertex.
3. For a settings menu, `sh4der_aolook_name(look)` gives the text to show. `SH4DER_AOLOOK_N` (3) is the number of looks, for stepping through them. A look number that is not one of the three is treated as plain.

## Settings

There are no tuning numbers: the three looks are choices, not amounts. The header's constants are `SH4DER_AOLOOK_PLAIN` 0, `SH4DER_AOLOOK_STRONG` 1, `SH4DER_AOLOOK_DEEP` 2 and `SH4DER_AOLOOK_N` 3.

## Pitfalls

- **Apply the look to the table, not to the baked bytes.** Then you can change the look without baking again.
- **It still only dims ambient light.** In a scene with strong sun and very little ambient light, the corners show less, whichever look you pick.

## See also

- [Baked corner shading [aobake]](aobake.md) and [Baked occlusion over a triangle mesh [aomesh]](aomesh.md): the bakes that make the bytes.
- [Shadow fade by distance [distfade]](distfade.md).
