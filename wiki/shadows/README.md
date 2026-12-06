---
title: "Shadows: how to choose and implement"
tags: [shadows, guide]
updated: 2026-12-06
sources: [wiki/start-here/genre-shadows.md, include/sh4dow_dc.h, include/sh4der_pool.h, include/sh4der_psm.h, include/sh4der_psm_a.h, include/sh4der_psm_raster.h, include/sh4der_psm_pvr.h, include/sh4der_aosky.h, include/sh4der_distfade.h]
---
# Shadows: how to choose and implement

**What you will learn:** which kind of shadow fits your scene, what each kind does, and where the steps for it are.
**For:** a programmer on a Dreamcast project who wants shadows under cars, characters, props or the sun.

The graphics chip (the PVR) cannot hand its depth picture back to memory. So this library makes shadows in other ways. Some are a soft dark shape laid on the ground. Some are a shadow map, a picture taken from the light's side, drawn by the chip or by the processor. Some are worked out for each vertex by the processor. The library does not use the shadow-volume method. Pick the kind first. Each kind has its own page with the steps.

![A sun's parallel rays hit a box over the ground. Seen from the sun, each pixel of the map keeps only the nearest distance. A ground point behind the box is dark, and a ground point with a clear line back to the sun is lit.](../images/shadow-map-idea.svg)

## The kinds

**Blob and light pool.** A soft dark disc under a car or a character, or a pool of light under a street lamp. It is brightest in the middle and fades to nothing at its edge. It is a fan of flat triangles on the ground. It does not know the scene, so nothing casts it: it only makes the ground look grounded. Use it for coarse ground, or wherever a real shadow would cost too much. Steps: [light pools](../effects/pool.md).

**Soft character shadow.** Soft dark bands along a character's arms and head, away from the light. The processor darkens each vertex of the skin from the limbs' positions, so the limbs need no extra draw. Under each foot a small cone of shade lies on the floor, drawn as one quad with a small picture. The cost grows with each character and each limb. Use it for a few characters near the camera. Steps, foot cones included: [soft character shadows](../effects/sh4dow.md).

**Sun shadow map, routes A, B and AB.** The shadow of a sun or other directional light on the ground and on things, from a map drawn from the light's side. There are three ways to draw and use that map. Route A: the chip draws the objects that cast the shadow (the casters) flat dark on white and the ground gets the picture multiplied over it. It is cheap for the processor, but nothing shadows itself. Route B: the processor draws the depth into memory and checks each vertex against it, so an arm can shadow the body. It is the costliest of the three. Route AB: a design, not in the library. The chip would draw the casters' depth into a render target (a picture the chip draws into instead of the screen), and the processor would do the check on a copy read back to memory. What each route does, and how to choose: [sun shadows](psm-routes.md). Steps: [sun shadow map](../effects/psm.md) and [the route A pass](../effects/psm-route-a.md).

**Sky shading.** A faint dark patch on flat ground under props, next to the sun's shadow. The sun's shadows are drawn a few more times, each slid as if the light came from a different fixed direction in the sky, and each drawn as a faint black. Where they pile up, the ground darkens, the way it does under a prop. It is drawn into the same off-screen picture (render target) that your route A sun shadow already uses. It does not darken walls or things that move. Steps: [sky shading](../effects/aosky.md).

**Shadow fade by distance.** A ground shadow that thins out over the last few metres before a distance you pick, and then stops. The far ground squares that would show nothing are left out, so the chip does not fill them. Use it on a shadow layer that costs too much far from the camera. Steps: [shadow fade](../effects/distfade.md).

Dark creases and corners that are worked out once when the program loads, and then stored (baked), are not shadows. They are in the [shadows and depth guide](../start-here/genre-shadows.md).

## Which one do I want?

- **A blob or a pool of light on the ground, and no real shape needs to cast it:** blob and light pool.
- **Soft shade on a character's own limbs and feet, for a few characters near the camera:** soft character shadow.
- **A sun or other directional light that moves, or changes with the time of day:** route A. It is the choice that keeps the processor free.
- **A still sun or other directional light, and things that must shadow themselves:** route B. Keep the light still, and keep the area of ground and the number of objects drawn into the map small, because a moving light makes route B very costly. See [small world](../methods/small-world.md). See [static lights](../methods/static-lights.md).
- **A few people or animals moving across a floor, each able to fade in or out:** route A. If the ground is big, add the fade by distance to its shadow layer (the ground drawn a second time with the shadow on it).
- **Flat ground that already has the sun's shadow, and you want darker ground under props:** sky shading.
- **A route A shadow layer that costs too much far from the camera:** shadow fade by distance.
- **Nothing here fits, or you only want darker corners:** read the [shadows and depth guide](../start-here/genre-shadows.md).

## Before you ship

The [maturity page](../status/maturity.md) keeps track of the state of each part. Read it before you ship a shadow. Recommended limits are in [recommended limits](../limits/recommended-limits.md).

## Research notes

These two pages are research notes, not guides. They describe ideas that were tried or proposed, and are not among the routes above.

- [Bump compare chain](bump-compare-chain.md): trying to make the chip compare depths itself.
- [A sun shade stored per vertex](thesis.md): an idea for a sun shade kept at each vertex and changed as the sun moves.

## Related

- [Shadows and depth guide](../start-here/genre-shadows.md)
- [Sun shadows, routes A, B and AB](psm-routes.md)
- [Static lights](../methods/static-lights.md)
- [Licence and credit](../start-here/license-and-credit.md), for the soft character shadow code
- [Glossary](../glossary.md)
