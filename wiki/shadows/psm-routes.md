---
title: "Sun shadows [psm]: routes A, B and AB"
tags: [shadows, psm]
updated: 2026-12-06
sources: [include/sh4der_psm.h, include/sh4der_psm_a.h, include/sh4der_psm_raster.h, include/sh4der_psm_pvr.h, wiki/effects/psm.md, wiki/effects/psm-route-a.md]
---
# Sun shadows [psm]: routes A, B and AB

**What you will learn:** the three ways to draw a sun or other directional light's shadow from a shadow map, what each one does, and how to choose.
**For:** a programmer on a Dreamcast project who wants a sun or other directional light to cast shadows on the ground and on things.

> **In plain words.** A shadow map is a picture taken from the light's side. It records what is nearest the light along each ray. A point on the ground is in shadow when something in that picture sits between it and the light. Every route has two jobs: draw that picture, then check each point you shade against it. The three routes differ only in who does each job. On route A no one checks point by point: the chip's blending does the job, darkening the ground wherever the picture is dark.

| Route | Who draws the picture | Who checks each point | Things shadow themselves | Use it for |
|---|---|---|---|---|
| A | The graphics chip (PVR), flat dark on white | No point-by-point check. The ground is drawn again with the picture multiplied over it, so the chip's blending does the job | No | A moving light, or a time of day; a few characters on a floor |
| B | The processor, as 16-bit depth in memory | The processor, for each vertex, with a soft edge | Yes | A still light, where a body must shadow itself |
| AB | The chip draws the casters' depth into a render target, copied back to memory | The processor, one frame behind | Yes | Only a plan: a self-shadowing scene, if it is ever built |

![Routes A, B and AB side by side: who draws the map, who compares, what the ground gets, and whether a model can shade itself. Route AB is a design, not in the library.](../images/psm-routes-howto.svg)

## Placing the map

The maths that places the map is shared by the routes. On a plain map (uniform), every dot covers the same size of ground; it suits a sun that is far away. A perspective map gives the near ground more of the picture, because near ground is the big part on screen. The route A pass uses only the plain map. On route B, use the perspective map for a wide scene, and the plain map when in doubt, or when the perspective build fails and gives no map for a frame. The maths is in `include/sh4der_psm.h`. Its steps are on the [sun shadow map effect page](../effects/psm.md).

## Route A: the chip draws the shadow

The chip draws each caster flat dark on white into a small picture from the light's side. Then the ground is drawn once more with that picture multiplied over it, so the ground goes dark where the picture is dark. The processor only places the casters' triangles into the picture. Each character can have a strength from 0 to 1, so its shadow can fade in or out.

- **Good for:** a few moving characters on a flat floor, with one light.
- **Catch:** nothing shadows itself. An arm does not shade its own body.
- **Catch:** the chip finds each pixel's place in the map by spreading the triangle corners' map coordinates in a straight line across the triangle. That is exact for a plain map but not for a perspective one, so with a perspective map the ground needs small triangles near the camera.
- **Catch:** one light. A second light needs a second picture.
- **Steps:** [the route A pass](../effects/psm-route-a.md).

## Route B: the processor draws the shadow

The processor draws each caster's depth into a 16-bit picture in memory. Then, for each vertex it shades, it checks whether something sits between that vertex and the light. The answer is a light value for the vertex's colour, with a soft edge. Because the check is made on the vertices, a body can shadow itself.

- **Good for:** a still sun or other directional light, and a few low-detail casters that must shade themselves over ground with plenty of vertices.
- **Catch:** it is the costliest route. A moving light makes every step of it costly again, so keep the light still.
- **Catch:** an edge is only as sharp as the spacing of the vertices that receive it. Where a shadow edge falls on a wall, add vertices there.
- **Catch:** the map takes size x size x 2 bytes of memory, and a bigger map takes longer to clear and draw into. Keep the map to the size the scene needs.
- **Steps:** [sun shadow map effect page](../effects/psm.md), which covers the processor route.
- **Keeping it cheap:** [static lights](../methods/static-lights.md) explains how to keep the static part of the scene's shadow once and redraw only what moves.

## Route AB: a design, not in the library

This is a plan, not code in the library. The chip would draw the casters' depth into a render target (a picture the chip draws into instead of the screen). A copy of that picture would be read back to memory, and the processor would do the check. The copy arrives one frame late, so the shadow would trail a moving object by one frame. A body could shadow itself, as on route B.

## Which route?

1. **Does the light move, or change with the time of day?** Use route A.
2. **Is the light still, and must a body shadow itself?** Use route B, and keep the area of ground and the number of objects drawn into the map small (see [small world](../methods/small-world.md)).
3. **Is the light still, the scenery is the big part, and only a few things move?** Use route B with a kept caster map: the still scenery is drawn into the shadow map once and a copy is kept, and each frame only the moving things are drawn again. The method is on the [static lights page](../methods/static-lights.md).
4. **Do you want a shadow only under a car or a character, with no real shape?** That is a [blob or a light pool](../effects/pool.md), not a map.

## Related

- [Shadows: how to choose and implement](README.md), the hub with every kind
- [Sun shadow map effect page](../effects/psm.md): the steps for the placement and route B
- [The route A pass](../effects/psm-route-a.md): the steps for route A
- [Static lights](../methods/static-lights.md)
- [Glossary](../glossary.md): route, map, casters and receivers
- [Maturity](../status/maturity.md): the state of each route
