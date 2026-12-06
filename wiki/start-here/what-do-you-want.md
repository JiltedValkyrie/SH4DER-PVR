---
title: What do you want to make?
tags: [start, guide, effect]
updated: 2026-12-06
sources: [wiki/effects/names.md, wiki/effects/README.md, README.md, wiki/shadows/README.md]
---
# What do you want to make?

**What you will learn:** which effect to look at for the picture you have in mind, and which genre guide explains it in more depth.
**For:** anyone who wants a visual effect on the Dreamcast and does not yet know the library's names for things.

Pick the thing you want to see. Each row names the effect in plain words first, then its module name in brackets, then the genre guide that covers it. Each effect has its own page with its settings and its steps.

## How to use this page

1. Find your picture in the first column.
2. Open the effect named in the second column. Its page says what it does and how to call it.
3. Open the genre guide in the third column if you want the effect set among its neighbours.

For any kind of shadow, start at the [shadows guide](../shadows/README.md). It lists the kinds and which one to pick.

| I want to make | Start with | Genre guide |
|---|---|---|
| A glowing sword, a power cable, a rim of light | Glowing tubes [blade], and the glow round it, Mesh bloom [bloom] | [Light and glow](genre-light-and-glow.md) |
| A lamp, a sun or a neon sign that glows | Screen bloom [glow], Light pools [pool] | [Light and glow](genre-light-and-glow.md) |
| Beams of light from a sun, a window or a lamp (god rays) | Screen bloom [glow], Dark shafts of light [shafts], Frame read [frame] | [God rays tutorial](../guides/god-rays.md) |
| A moving light on a model (one sun, or up to four lights), with smaller normals | [Packed normals and tiered vertex light [normal]](../effects/normal-light.md) | [Light and glow](genre-light-and-glow.md) |
| A torch walk through a dark corridor | Screen spotlight [torch] | [Light and glow](genre-light-and-glow.md) |
| Sparks, muzzle flashes, tracers | Sparks and tracers [spark] | [Light and glow](genre-light-and-glow.md) |
| Lightning or an electric arc | Lightning [bolt] | [Light and glow](genre-light-and-glow.md) |
| Dark shafts of light through trees or a window | Dark shafts of light [shafts] | [Light and glow](genre-light-and-glow.md) |
| A sea or a lake | Water waves [water] | [Water and weather](genre-water-and-weather.md) |
| A bank of fog, or mist that has a shape | Mist bank [mist] | [Water and weather](genre-water-and-weather.md) |
| Dust, embers, pollen or snow in the air | Drifting specks [motes] | [Water and weather](genre-water-and-weather.md) |
| Ash, falling sparks or rising embers all round the player, that start softly as you walk in and lean with the wind | Effect world [fxbase], Emitter [emit] | [Water and weather](genre-water-and-weather.md) |
| Rain falling where the sky is open, none indoors | Emitter [emit] (RAIN), Effect world [fxbase], Rain splashes [splash], Puddles [puddle] | [Water and weather](genre-water-and-weather.md) |
| Your own street and walls drawn with the same camera as the rain, cut at your feet | Effect world camera for the scene [fxcam] | [Tools and safety](genre-tools-and-safety.md) |
| A fine drizzle and wet, grey air | Emitter [emit] (DRIZZLE), Mist bank [mist], Puddles [puddle] | [Water and weather](genre-water-and-weather.md) |
| Snow falling round the player that drifts and sways | Emitter [emit] (SNOW) | [Water and weather](genre-water-and-weather.md) |
| Puddles that spread while it rains and dry after, rippling where drops land | Puddles [puddle], Emitter [emit] (RAIN or DRIZZLE) | [Water and weather](genre-water-and-weather.md) |
| Lanterns that lift off and become stars | Rising lights [rise] | [Water and weather](genre-water-and-weather.md) |
| Clouds you fly through | Cloud deck [cloudvolume] | [Water and weather](genre-water-and-weather.md) |
| Footprints or tyre tracks in snow or mud | Dented ground [deform] | [Water and weather](genre-water-and-weather.md) |
| A shadow of the sun or another directional light on the ground | Sun shadow map [psm] | [Shadows and depth](genre-shadows.md) |
| A few characters' shadows on the ground, fading in and out | Moving shadows drawn by the PVR [psm_a] | [Shadows and depth](genre-shadows.md) |
| A sun or other directional light that moves (time of day) without the frame getting slow | Shadow route A for a moving light; route B with a still light | [Static lights](../methods/static-lights.md) |
| Send thousands of vertices a frame through the store queues (each sender's bytes are checked against its C reference) | Fast vertex sending [sqsend] | [Direct store-queue submit](../methods/sq-vertex-submit.md) |
| Turn models or the camera with a whole-number angle (a method, no effect) | Fixed 16-bit angles (a method from a spike, no library module yet) | [16-bit angles](../methods/u16-angles.md) |
| Darker corners and creases, without a bake tool | Corner darkening [ao] | [Shadows and depth](genre-shadows.md) |
| Corner shading baked into the scenery at load | Baked corner shading [aobake] | [Shadows and depth](genre-shadows.md) |
| Light glowing through a thin ear, a leaf or wax | Light through thin parts [sss] | [Surfaces and materials](genre-surfaces-and-materials.md) |
| Fur or hair on an animal, a toy or moss | Shell fur [fur] | [Surfaces and materials](genre-surfaces-and-materials.md) |
| A furry block animal, or a pet chasing a toy in a room | Fur on a block animal [boxfur], Cat-and-mouse chase [chase] | [Surfaces and materials](genre-surfaces-and-materials.md) |
| A small cartoon character built from boxes | Block characters [boxfig] | [Block characters](../effects/boxfig.md) |
| A character that skates, pushes, hops and flips by itself | Skateboard run [skate] | [Surfaces and materials](genre-surfaces-and-materials.md) |
| The camera shakes when a rocket or explosion hits near it | Camera shake [shake] | [Surfaces and materials](genre-surfaces-and-materials.md) |
| The camera is shoved to one side by a launcher or a big gun's kick (one heavy jolt, not a buzz) | Camera shake [shake], the launch kick | [Surfaces and materials](genre-surfaces-and-materials.md) |
| Bullets that kick up dust and leave holes, or rockets with a fireball, debris and a scorch | Impacts [impact] | [Impacts](../effects/impact.md) |
| A mirror-like floor, car paint or a wet road | Planar reflection [pl4nar] | [Surfaces and materials](genre-surfaces-and-materials.md) |
| Bumps that catch a moving light | Normal map [normalmap] | [Surfaces and materials](genre-surfaces-and-materials.md) |
| A flag or a force field with a scrolling ripple | Texture ripple [uvwarp] | [Surfaces and materials](genre-surfaces-and-materials.md) |
| A soft light inside a translucent body | Inner light [holo] | [Surfaces and materials](genre-surfaces-and-materials.md) |
| Exposure that adapts as you walk into a bright doorway | Exposure and grade [look] | [Camera and screen](genre-camera-and-screen.md) |
| Motion blur, or streaks behind a fast thing | Motion blur [trail] | [Camera and screen](genre-camera-and-screen.md) |
| A shockwave, a heat haze, a dream wobble | Screen warp [warp], Heat haze hexagons [hexheat] | [Camera and screen](genre-camera-and-screen.md) |
| Dark corners, film grain, a damage flash | Screen overlays [lens] | [Camera and screen](genre-camera-and-screen.md) |
| Night vision, thermal or an amber display | Screen filters [visor] | [Camera and screen](genre-camera-and-screen.md) |
| Old film, or a video tape that wobbles | Old film wear [film], Tape wobble [timebase] | [Camera and screen](genre-camera-and-screen.md) |
| Blur that keeps one band of the picture sharp | Fake focus blur [focus] | [Camera and screen](genre-camera-and-screen.md) |
| A focus pull, a soft background behind a close-up | Focus pull by texture blur [dofmip] | [Camera and screen](genre-camera-and-screen.md) |
| Smoother edges on a still or slow camera | Smooth edges over time [taa] | [Camera and screen](genre-camera-and-screen.md) |
| A colour fringe at the lens edge | Colour fringe [ca] | [Camera and screen](genre-camera-and-screen.md) |
| A split screen for comparing two looks | Split screen [split] | [Tools and safety](genre-tools-and-safety.md) |
| A render-done wait that does not sleep past the picture, or a copy of video memory into RAM | PVR extras [pvrx] | [Tools and safety](genre-tools-and-safety.md) |
| A live demo that ends on a results page after a timed run | Timed run [waitrun] | [Tools and safety](genre-tools-and-safety.md) |
| Music that loops from the disc, as in a menu | Menu music [music] | [Tools and safety](genre-tools-and-safety.md) |
| A crash or hang screen while you develop | Crash and hang screen [fault] | [Tools and safety](genre-tools-and-safety.md) |
| Fewer wasted triangles in a render target | Tile-cut pass [tilecut] | [Tools and safety](genre-tools-and-safety.md) |
| Less SH-4 work when the camera turns over a big ground or terrain | Off-screen skip [viewcull] | [Tools and safety](genre-tools-and-safety.md) |
| Baked corner darkening that shows in sun | Corner darkening look [aolook] | [Shadows and depth](genre-shadows.md) |
| A ground shadow that thins out and stops past a distance, so the far ground costs no fill | Shadow fade by distance [distfade] | [Shadows and depth](genre-shadows.md) |
| Find what one effect costs the graphics chip at each setting, over the same camera walk | Cost sweep [costsweep], Test camera walk [campath] | [Tools and safety](genre-tools-and-safety.md) |
| Colour thousands of lit ground vertices a frame with fewer cache misses | Ground colours [colour] | [Tools and safety](genre-tools-and-safety.md) |
| A walled place (a courtyard, an arena, a room) that draws nothing past its walls | Small world (the demo's PSM_WORLD_BOUND switch) [small world](../methods/small-world.md) | [Tools and safety](genre-tools-and-safety.md) |
| A racing game: the car, its shadow, its reflection and its lights, as one recipe | Planar reflection [pl4nar], Light pools [pool], Sun shadow map [psm] | [Racing game recipe](../guides/racing-game.md) |

## Before you start

- Build and test on your computer first: [Setup](setup.md) and [Host test first](../methods/host-test-first.md).
- Read the [glossary](../glossary.md) for PVR, TA and the other words a page uses.
- Use the library under its licence and credit: [Licence and credit](license-and-credit.md).
- How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [Demo guide](demo-guide.md): the programs on the demo discs, what each one shows, and which effects it uses.
- [Call orders](call-orders.md): the order of calls for each effect.
- [Recommended limits](../limits/recommended-limits.md): the limits to keep.
- [Effect index](../effects/README.md): every effect in one table.
