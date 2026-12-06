---
title: Call orders
tags: [start, effect]
updated: 2026-12-06
sources: [AGENTS.md, README.md]
---
# Call orders

**What you will learn:** where to find the exact order of calls for each effect, and the shape all of them share.
**For:** a programmer wiring an effect into a game loop.

The steps themselves live in [`AGENTS.md`](../../AGENTS.md) and [`README.md`](../../README.md). This page does not repeat them. It tells you where they are.

## The shape most effects share

1. **At load:**
   - fill a parameter struct from the header's defaults;
   - allocate anything in video memory once;
   - check the result: a 0 means there was no room, so draw nothing for that effect.
2. **Each frame, before drawing:**
   - a `*_prepare` / `*_update` / `*_step` call does the per-frame maths on the SH-4;
   - it can refuse, and a refused frame draws nothing.
3. **For each vertex or quad:** a small inline call gives you a colour, an alpha or an offset colour.
4. **While drawing:**
   - put the result in the right display list (opaque, punch-through or translucent; a punch-through list draws each pixel either fully or not at all, by an alpha test: a check of how see-through the pixel is);
   - check every header with `sh4der_poly_hdr_ok`;
   - check every triangle with `sh4der_tri_area_ok` (see [Send checks](../effects/guard.md)).

## Where each one is

| Effect | Call order |
|---|---|
| Glowing tubes [blade] | `AGENTS.md` "Call order: blade" |
| Inner light [holo] | `AGENTS.md` "Call order: holo" |
| Exposure and grade [look] | `AGENTS.md` "Call order: look" |
| Sparks and tracers [spark] | `AGENTS.md` "Call order: spark" |
| Planar reflection [pl4nar] | `AGENTS.md` "Call order: pl4nar"; for an engine with no normals, "pl4nar in an engine that has no normals" and `demo/pl4nar/AGENT_WORKFLOW.md` |
| Light pools [pool] | `AGENTS.md` "Call order: pool" |
| Normal map [normalmap] | `AGENTS.md` "Call order: normal map (highlight power 2)" |
| Light through thin parts [sss] | `AGENTS.md` "Call order: sss (transmission)", with starting values per material |
| Fast vertex sending [sqsend] | `AGENTS.md` "Call order: sqsend"; `example/sqsend.c` runs on a PC; [guide](../methods/sq-vertex-submit.md) |
| PVR extras [pvrx] | `AGENTS.md` "Call order: pvrx" |
| Soft character shadows [sh4dow] | `AGENTS.md` "Call order: sh4dow"; [guide](../effects/sh4dow.md) |
| Any kind of shadow | the [shadows guide](../shadows/README.md) picks the kind and links its steps |
| The maths library [SH4ZAM] | `AGENTS.md` "Call order: SH4ZAM 0.11.0" |
| every other effect | its section in `README.md` ("The <name> effect") and its header's top comment |

Some [effect pages](../effects/README.md) link their own call order again. The table above says where each one is.

## Rules that apply to all of them

- The maths goes through SH4ZAM: [the SH4ZAM rule](../methods/sh4zam-rule.md).
- Tuning values stay in your code. The library's maths is changed once, in the library.
- Some calls change the SH-4's matrix register (XMTRX) and leave it changed. The planar reflection lookups do (the calls that read the reflection at each vertex, such as `sh4der_pl4nar_shade` and `sh4der_pl4nar_flat`). Load your own matrix again before you transform anything else.

## Related

- [Setup](setup.md)
- [What do you want to make?](what-do-you-want.md)
- [Maturity page](../status/maturity.md): the state of each part.
