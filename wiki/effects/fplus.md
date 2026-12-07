---
title: "Tiled point lights [fplus]"
tags: [effect, fplus, light, routine, design]
updated: 2026-12-06
sources: [third_party/kosmaths/include/kosmaths/ksma_light.h, include/sh4der_viewcull.h, include/sh4der_torch.h]
---
# Tiled point lights [fplus]

**What you will learn:** the plan for lighting a dark level with many small lights (lamps, a torch, gunfire) while each vertex is lit by no more than four of them.
**For:** a programmer making a dark first-person game, or any dark scene with many small lights.

> **This is a design page.** The names below are planned; the library has no calls for them yet. What you can use today are the two parts the design is built from. One is the sphere test in [viewcull](viewcull.md), which says whether a ball-shaped region is inside the camera's view. The other is `ksma_light_rgb4_batch` in KOSMOS Maths (our maths library beside SH4ZAM), which lights vertices by four lights at once. It takes four light directions only, with no positions and no fading with distance, so today it suits a sun, not a point light.

## What it is

A point light is a light at one place that lights things around it and fades out with distance, like a lamp. Lighting every vertex by every lamp in a level costs far too much. So the plan is that each vertex is lit by at most four lights: the four that matter most where it is.

- Lamps that never move are sorted once, at load, into **room cells**. A cell is a room, or a piece of a long room. Each cell keeps a list of its four best lamps.
- A few lights move: the torch, a gun's flash, and at most one more moving light per room. Every frame, the library checks which of them the camera can see, and adds each one to the cells it reaches, ahead of the lamps.
- Each vertex is lit by the list of the cell it is in.

**What it looks like:** walls and floors near each lamp glow in its colour, the torch lights what it points at, and a muzzle flash lights the corridor for a moment.

## The parts

| Part | What it does |
|---|---|
| **Light list** | A list of fixed size (size still to be chosen). Each light has a position, a radius (it lights nothing beyond the radius), a colour, and a kind: STATIC (never moves) or MOVING. |
| **Room cells** | The static lights are sorted into each room's cells at load. A light only lights its own room and the rooms that open onto it, so it does not shine through a wall. |
| **Moving light check** | Every frame, each moving light's sphere of reach is tested against the camera's view (`sh4der_viewcull_sph_prepare`, `sh4der_viewcull_sph_test`), then against the cells it touches. |
| **Shading** | Each vertex is lit by its cell's four lights, and the result goes into the vertex colour. How light fades with distance is not chosen yet. |

Why cells and not tiles of the screen: if one large floor triangle crosses two screen tiles that have different light lists, you see a hard line across it. Inside one cell, every vertex has the same list, so there is no seam. A change of list happens at a wall or a doorway, where a change of light looks natural.

## Try this first (design)

1. Pick a size for the light list and a limit on lights per cell (both still to be chosen).
2. Give the library your rooms as boxes, and the pairs of rooms that open onto each other. Sort the static lights into the cells at load.
3. Every frame, add the torch, a short weapon flash and at most one moving light per room.
4. Light the walls that only static lamps reach once, at load, and keep those colours. Each frame, light again only the vertices in cells that a moving light reaches this frame.

Guides: [Light and glow](../start-here/genre-light-and-glow.md), [What do you want](../start-here/what-do-you-want.md).

## How to add it (planned order)

1. **At load:** fill the light list. Give the cells: the room boxes, cut into pieces no longer than the planned `SH4DER_FPLUS_CELL_M`, and the pairs of rooms that open onto each other. Then build each cell's list of lights and the light data the shading needs, ready to use.
2. **Every frame:** call `sh4der_viewcull_prepare` on the camera's view (its six edge planes), then `sh4der_viewcull_sph_prepare` once on that view, then `sh4der_viewcull_sph_test` on the moving lights' spheres (`{x, y, z, r}` each). Add each light that passes to every cell whose box its sphere meets, ahead of the static lights.
3. **Shading:** for each cell whose list changed, light its vertices by its four lights by calling `ksma_light_rgb4_batch` (a KOSMOS Maths routine that lights many vertices by four point lights in one go), and pack the colours it gives.

## The moving lights

- **The torch.** [Torch](torch.md) stays what it is: a circle cut out on the screen, with the fog bent to black for reach. This design adds a point light a short way in front of the eye. Its reach comes from `SH4DER_TORCH_NEAR_WU` (7.0 world units), and its brightness from the torch's power and its on/off gate. The screen circle darkens what is outside the beam; the point light lights the walls inside it.
- **Weapon fire.** One light at the gun's muzzle, only while the flash lasts.
- **One per room.** For example a swinging lamp, a burning barrel someone carries, or a passing vehicle.

The order of a cell's list is: the torch, the flash, the room's moving light, then the static lamps from brightest down. The torch is never dropped.

Each of these moving lights needs a project decision before it is built, because the project's rule is to keep light sources still ([static lights](../methods/static-lights.md)).

## Settings (planned)

| Macro | Planned value | Meaning |
|---|---|---|
| `SH4DER_FPLUS_LIGHTS` | planned | How many lights the list holds |
| `SH4DER_FPLUS_PER_TILE` | planned | How many lights each cell's list holds (a cell is a piece of a room, not a screen tile, despite the macro's name) |
| `SH4DER_FPLUS_FLASH_FRAMES` | planned | How many frames a weapon flash gives light |
| `SH4DER_FPLUS_CELL_M` | not chosen | The longest side of a room cell |

## Lights stay still

The library's rule is that lights stay where they are ([static lights](../methods/static-lights.md)). This design keeps that rule for every lamp: a lamp is sorted into its cells once and never checked again. A lamp that a switch turns on or off, or that flickers in colour, still counts as static: only its colour changes, and the cells that hold it are lit again on the frame it changes. Only the three kinds of moving light above go through the every-frame check. A program that wants more moving lights needs a project decision first.

## Pitfalls

- **More than four lights in one place.** The fifth one is dropped. Cut a room with many lamps into smaller cells.
- **Light through a doorway.** List the light in both rooms' cells when you sort them, or its light stops dead at the door.
- **Moving lights push lamps out.** With the torch, a flash and a moving light in one cell, only one lamp is left. Check that a room does not go too dark with the torch on.
- **Outdoors under the sun** there are no cells: the sun is a light from one direction, lit with `ksma_light_rgb4_batch` as it is today.
- **Lights stay still.** A lamp is sorted once, and a moving light needs a project decision first (AGENTS.md: keep light sources static).

## See also

- [Torch](torch.md): the screen circle the torch light works with.
- [Viewcull](viewcull.md): the sphere test the moving lights use.
- [Static lights](../methods/static-lights.md): the library's rule.
