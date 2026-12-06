---
title: "Tiled point lights [fplus]"
tags: [effect, fplus, light, routine, design]
updated: 2026-12-06
sources: [third_party/kosmaths/include/kosmaths/ksma_light.h, include/sh4der_viewcull.h, include/sh4der_torch.h]
---
# Tiled point lights [fplus]

**What you will learn:** how a dark level can hold small lights (lamps, a torch, gunfire) when each vertex is lit by at most four.
**For:** a programmer making a dark first-person game, or any dark scene with many small lights.

> **This is a design page.** The names below are planned, and the library has no calls for them. What you can use today are the parts it is built from: the sphere cull in [viewcull](viewcull.md) and the four-light batch `ksma_light_rgb4_batch` in KOSMOS Maths (four light directions, no positions, no falloff: a sun, not yet a point light).

## What it is

Lighting every vertex by every lamp in the level costs too much. So the plan is: each vertex is lit by four lights at most, the four that matter most where it is.

- Lamps that never move are sorted once, at load, into **room cells** (a room, or a long room cut into pieces). Each cell keeps its four best lamps.
- The few lights that move (the torch, a gun's flash, one more moving light a room) are culled against the view each frame and added to the cells they reach, ahead of the lamps.
- A vertex is lit by its cell's list.

**What it looks like:** walls and floors near each lamp glow in its colour, the torch lights what it points at, and a muzzle flash lights the corridor for a moment.

## The parts

| Part | What it does |
|---|---|
| **Light list** | A fixed-size list (size planned): position, radius (reaches nothing at the radius), colour, STATIC or MOVING |
| **Room cells** | Static lights baked per room at load; a light only lights its own room and rooms that open onto it, so it does not shine through a wall |
| **Moving light cull** | Each frame, the moving lights' spheres against the view (`sh4der_viewcull_sph_prepare`, `sh4der_viewcull_sph_test`), then against the cells they touch |
| **Shade** | A vertex from its cell's four lights, falloff not yet chosen, the result in the vertex colour |

Why cells and not screen tiles: a big floor triangle that crosses two tiles with different lists shows a hard line. Inside one cell every vertex has the same list, so there is no seam; a change of list falls at a wall or a doorway, where a light change looks natural.

## Try this first (design)

1. A light list and a per-cell limit, both planned.
2. Give the library your rooms as boxes and the pairs of rooms that open onto each other. Bake the static lights into the cells at load.
3. Add the torch, a short weapon flash and one moving light a room each frame.
4. Light walls lit only by static lamps once at load and keep their colours; light again only the vertices in cells a moving light reaches this frame.

Guides: [Light and glow](../start-here/genre-light-and-glow.md), [What do you want](../start-here/what-do-you-want.md).

## How to add it (planned order)

1. **At load:** fill the light list; give the cells (room boxes, cut into pieces no longer than the planned `SH4DER_FPLUS_CELL_M`) and the room pairs; bake each cell's list and its prepared light data.
2. **Each frame:** `sh4der_viewcull_prepare` on the camera's view (the six planes), then `sh4der_viewcull_sph_prepare` on that view once, then `sh4der_viewcull_sph_test` on the moving lights' spheres (`{x, y, z, r}` each). Add each one that stands to the cells whose box it meets, ahead of the static lights.
3. **Shade:** for each cell that changed, light its vertices with its four lights through the planned four-point-light batch, and pack the colours as with `ksma_light_rgb4_batch`.

## The moving lights

- **The torch.** [Torch](torch.md) stays a screen carve with a fog bend. fplus adds a point light a short way in front of the eye, reach from `SH4DER_TORCH_NEAR_WU` (7.0 world units), brightness from the torch's power and gate. The carve darkens what is outside the beam; fplus lights the walls inside it.
- **Weapon fire.** One light at the muzzle for the flash only.
- **One per room.** A swinging lamp, a carried burning barrel, a passing vehicle.

Order in a cell's list: torch, flash, the room's moving light, then the static lamps by brightness. The torch is never dropped.

Each of these moving lights needs the owner's go-ahead before it is built (AGENTS.md: keep light sources static).

## Settings (planned)

| Macro | Planned value | Meaning |
|---|---|---|
| `SH4DER_FPLUS_LIGHTS` | planned | Lights in the list |
| `SH4DER_FPLUS_PER_TILE` | planned | Lights a cell |
| `SH4DER_FPLUS_FLASH_FRAMES` | planned | Frames a weapon flash lights |
| `SH4DER_FPLUS_CELL_M` | not chosen | Longest side of a room cell |

## Static lights

The library's rule is that lights stay still ([static lights](../methods/static-lights.md)). fplus keeps it for every lamp: lamps are baked once and never culled again. A lamp that a switch turns on or off, or that flickers in colour, stays static: only its colour changes, and the cells that hold it are lit again on that frame. Only the three kinds of moving light above go through the per-frame cull; a client that wants more asks the owner first.

## Pitfalls

- **More than four lights in one place.** The fifth is dropped. A room with many lamps should be cut into smaller cells.
- **Light through a doorway.** List it in both rooms' cells at bake, or it stops dead at the door.
- **Moving lights push lamps out.** With the torch, a flash and a moving light in a cell, only one lamp is left. Check that a room does not go too dark with the torch on.
- **Outdoors under the sun** has no cells: the sun is a directional light (`ksma_light_rgb4_batch` as it is).
- **Lights stay static.** A lamp is baked once and a moving light needs the owner's OK first (AGENTS.md: keep light sources static).

## See also

- [Torch](torch.md): the screen carve the torch light joins.
- [Viewcull](viewcull.md): the sphere cull the moving lights use.
- [Static lights](../methods/static-lights.md): the library's rule.
