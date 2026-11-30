---
title: The SH4ZAM rule
tags: [method, sh4]
updated: 2026-11-29
sources: [AGENTS.md "Maths and speed: standing rule for every agent", third_party/sh4zam-dce/README.md, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_atan2.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_cdefs.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_colour.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_gather.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_override.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_planes.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_project.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_pvr.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_quat.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_shadow.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_sqrt.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_tri_row.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_trig.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_vector.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_vertex.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_xform.h, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_xmtrx.h]
---
# The SH4ZAM rule

**What you will learn:** why all maths goes through SH4ZAM, what to do when SH4ZAM has no call for it, and what counts as "slow".
**For:** anyone writing or changing code in this library, person or agent.

The rule is in [`AGENTS.md`](../../AGENTS.md), "Maths and speed". In plain words:

**Whose code is whose.** SH4ZAM is upstream: Falco Girgis's library, MIT licence, at [github.com/gyrovorbis/sh4zam](https://github.com/gyrovorbis/sh4zam). `third_party/sh4zam` is a plain checkout of its master branch: we never edit it, never change or pin its version, never commit it; we only `git pull`. It is v0.11.0-1 here; what 0.11.0 changed for us is in [Setup](../start-here/setup.md#what-sh4zam-0110-changes). `sh4zam-dce` (`third_party/sh4zam-dce`, names `shz_dce_*`) is **our own layer** beside it: part of SH4DER-PVR under its LICENSE (it has no licence of its own), a stop-gap for SH4ZAM routines, and not affiliated with, endorsed by or maintained by SH4ZAM or Falco Girgis. It is not part of SH4ZAM: it follows SH4ZAM's style and calls SH4ZAM, and its optional override header puts SH4ZAM's names on our routines at compile time without touching SH4ZAM's files. What we measure or find about SH4ZAM (SH4-019, SH4-022) is our notes; a fix we think upstream could use is offered to its author, never applied to the checkout.

## 1. SH4ZAM everywhere on the Dreamcast path

On the Dreamcast path, these maths steps go through SH4ZAM's `shz_*` calls, never libm or hand-written C:

- square roots, sines and cosines;
- reciprocals;
- dot and cross products;
- matrix and vector steps.

SH4ZAM uses the SH-4's own instructions for them:

- **FSRRA**: a fast reciprocal square root.
- **FSCA**: sine and cosine.
- **FIPR**: a four-term dot product.
- **FTRV**: a 4 × 4 matrix times a vector.

There is no plain-C path: on a host the same calls run on SH4ZAM's software back end.

## 2. When SH4ZAM has no call for it, write a hook

- Write a thin SH-4 assembly (or inline assembly) kernel in our own file.
- Use SH4ZAM's style and naming (`shz_dce_`) and put it in our `sh4zam-dce` layer (`third_party/sh4zam-dce`), never in SH4ZAM's checkout. Call it from C.
- Keep a C reference beside it, and a host test that checks the two agree.
- Do not copy SH4ZAM's files here. Keep Falco Girgis's MIT notice with SH4ZAM.
- Offer a hook that proves useful to SH4ZAM's author; whether it goes upstream is their call.

Our hooks that exist so far are listed in `third_party/sh4zam-dce/README.md`. One example is `shz_dce_pvr_project`, which transforms and projects vertices for the PVR.

## 3. No slow code

- No float divide in a loop where a reciprocal does it (FSRRA, FIPR, FTRV).
- No libm call per vertex.
- No uncached read in a hot loop.
- No copy that the store queue or DMA can do.


Uncached and badly placed buffers are the commonest slow code here:

![The placing trap: the SH-4 operand cache is 16 KB, direct-mapped, indexed by address bits 13..5, so two arrays a multiple of 16 KB apart put line i of each in the same entry and every access misses; measured on one console, mat_transform 13.16 against 38.67 cycles a vertex (1 MB apart), pvr_project 21.15 against 132.5 (256 KB apart in Full compare chain [c4]), memcpy 398.0 against 46.6 MB/s; the fix is one pool with the second array 8 KB off modulo 16 KB (SH4-002, 003, 020-023, 030-032, 046).](../images/cache-placing-trap.svg)

## 4. Proof is a console number

An assembly kernel is kept only with a measured gain on a real console. An emulator number is not evidence. The numbers we have are in the [SH-4 ledger](../hardware/ledger-sh4.md). For example, in our h2 run (one console):

- FTRV took 16.58 cycles a point;
- FIPR took 38.10;
- plain C took 72.43;
- FIPR and FTRV gave bit-identical results.

The rule also cuts the other way. In Ray bench, run one [ray1] (one console, one run) our batch kernel `shz_dce_xmtrx_project_point3_batch` gave the right bytes and ran 2 times faster than a C loop of SH4ZAM calls, but 5.8 % slower than KallistiOS's `mat_transform` in the cache and 7.3 % out of it (SH4-050). It has no measured gain over the routine it would replace; whether it stays is the owner's call.

## 5. Kernel figures from the sh4zam-dce headers

**What is here.** The numbers that the comments in `third_party/sh4zam-dce/include/sh4zam_dce/` give about how fast a routine is, and about its tests. Each row copies the header's own status word. A console run that has a ledger row is pointed to, not copied. Every other figure is written here, so the page keeps it when a header drops it.

Two rules for reading the rows:

- **"cycles E" is an ESTIMATE.** `shz_dce_cdefs.h` (lines 39-41) says so: a cycle count in a comment is a model of the SH-4's pipeline (the SH7750) run on the compiled code, with every memory access a cache hit. It compares two routines. It is not a console's time.
- **A host run is not a console.** A figure from the host, or from the SH-4 interpreter, is marked "host only".

### 5.1 Console figures the headers quote (already in the ledger)

| Routine | Figure as the header gives it (file, lines) | Status word | Console and date | Where it is kept |
|---|---|---|---|---|
| Perspective point batch [`shz_dce_xmtrx_project_point3_batch`] (`shz_dce_xmtrx.h` 64-67, 86-93, 463-464) | Cycles a vector, in the cache / out of it: the batch 14.15 / 45.99 with prefetch and 14.14 / 48.14 without; `mat_transform` 13.38 / 42.86; SH4ZAM's C loop 28.60 / 57.12. The batch is 5.8 % and 7.3 % slower than `mat_transform`; prefetch saves 4.5 % out of the cache | MEASURED | One console, ray bench run one (tag h3), 2026-11-25 | ALREADY COMPLETE: SH4-050 in [the SH-4 ledger](../hardware/ledger-sh4.md). The repeat is SH4-065 |
| same | "2.0 times the loop's speed in the cache" | no status word in the header (arithmetic on the MEASURED pair 28.60 / 14.15) | as above | Not written in SH4-050; arithmetic only |
| Projecting PVR vertices [`shz_dce_pvr_project`] (`shz_dce_pvr.h` 68-69) | Cycles a vertex: 21.15 against 43.19 for its C form, in the cache; 58.09 against 74.07 out of it | MEASURED | One console, bench h2, 2026-11-25 | ALREADY COMPLETE: SH4-023 |
| same (`shz_dce_pvr.h` 70-71) | Spike c4b: 60.5 to 61.7 against 76.7 to 79.2 cycles a vertex, for 1,288 to 2,464 vertices, on a clean placing | MEASURED | 2026-11-25; the photos are named in SH4-048 | ALREADY COMPLETE for the figures: SH4-048 (its bands give 60.8, 61.7, 60.5 against 76.7, 77.6, 79.2, and 692 vertices too). The ledger row names no console count, so none is claimed here |
| same (`shz_dce_pvr.h` 71-72) | 58.91 / 59.04 cycles a vertex for 28,699 vertices, out of the cache | MEASURED | One console, 2026-11-25. The header calls it "Ray bench h3" | ALREADY COMPLETE for the figures: SH4-053 (ray bench run one, the P2 slice). The header's label "Ray bench h3" is not the ledger's; the ledger row is the source |
| same (`shz_dce_pvr.h` 47-49) | "132 cycles a vertex" on a bad placing; "21" with both arrays in the cache; "58" with neither in it | no status word ("One console measured this loop") | Not dated in the header; the ledger rows are 2026-11-25 | ALREADY COMPLETE for the figures, rounded in the header: SH4-046 (132.5 / 132.3 / 115.7) and SH4-023 (21.15; 58.09) |

The ground colour figures (`shz_dce_colour.h`) have no ledger row. They are on [the colour page](../effects/colour.md).

### 5.2 Estimates and host figures with no ledger row

| Routine | Figure as the header gives it (file, lines) | Status word | Host or console | Ledger row |
|---|---|---|---|---|
| XMTRX batches [`shz_dce_xmtrx_project_point3_batch`, `shz_dce_xmtrx_transform_point3_batch`, `_vec3_batch`, `_vec4_batch`] (`shz_dce_xmtrx.h` 78-84) | Cycles E a vector, in three columns (SH4ZAM's loop / this routine / this routine without prefetch): projecting 26.0 (30.0 with a divide) / 11.0 / 11.0; point3 and vec3 13.0 / 9.5 / 7.5; vec4 15.0 / 10.5 / 9.0. The header says the model's 11.0 for the projection is contradicted by the console (SH4-050) | ESTIMATE | model | none |
| XMTRX batches, the FTRV timing (`shz_dce_xmtrx.h` 17-18; `shz_dce_xform.h` 17) | FTRV takes 7 cycles to its last result, and FSRRA 5 more | no status word; no source given | not stated | none |
| XMTRX batches, the pipeline model (`shz_dce_xmtrx.h` 70-72, 237, 324-346) | In the model FTRV holds the FPU 4 cycles and FSRRA 3 (the 3 is the model's assumption). The projecting routine needs at least 10 FPU cycles and a chain of 18. One step of the projecting loop is 11 cycles; a step of three numbers is 7 and of four is 8 | ESTIMATE (model) | model | none |
| PVR vertices [`shz_dce_pvr_project`] (`shz_dce_pvr.h` 59-64, 121) | The model: 18 loads, stores and moves, so 18 cycles a vertex; the chain is transform 7, square 3, reciprocal root 5, product 3 | ESTIMATE (model) | model | none |
| Packed vertex gather [`shz_dce_unpack3_gather`, `shz_dce_copy3_gather`] (`shz_dce_gather.h` 333-343) | Cycles E a vertex: unpack of 32-bit vertices (11, 11, 10) 36.50 in a batch of 64 to 192 and 34.00 in calls of 8; 24.12 without the prefetch passes; 44.00 byte by byte. (12, 10, 10): 36.75, 34.62, 25.12, 43.00. A 30-bit vertex (11, 10, 9): 63.38 against 65.00 byte by byte | ESTIMATE | model | none |
| same (`shz_dce_gather.h` 42-44, 336, 344-349) | Per index or entry: prefetch 12.00; copy 12.62 in a batch, 13.00 in calls of 8, 16.00 as a plain scalar copy. Pass 3 about 3.5 and pass 4 about 12.5 a vertex. A prefetch in pass 2 gained 2.4 (36.50 to 34.12) in batches of 64 to 192 and did not gain in calls of 8 (34.00 to 34.12). One cycle an index | ESTIMATE | model | none |
| One-element quaternion routines, not kept [`shz_dce_quat_nlerp`, `shz_dce_quat_mult`, `shz_dce_quat_normalize`] (`shz_dce_quat.h` 58-62) | Cycles E an element, -O3: nlerp 88 against 71.44 for SH4ZAM's loop; mult 81 against 55.00; normalise 53 against 31.00. At -O2: 115, 92 and 70 | ESTIMATE | model | none |
| Quaternion batch routines [`shz_dce_quat_mult_batch`, `shz_dce_quat_normalize_batch`] (`shz_dce_quat.h` 39-46, 332-338) | Normalise: about 1e-4 at length 1e-17 with a plain C form (no FIPR). The squared length by FIPR is 6e-8 off at 1e-18. Hamilton product error 1.6e-7 times (P plus the size of R) on the software back end and 1.2e-7 to 1.7e-7 times (P plus the size of R) on the SH-4 interpreter (P the largest product, R the result). The same bits as SH4ZAM's routine in 5818 of 5818 elements per flag set | the header says "measured" and gives no status word | host only: the SH-4 interpreter, not a console | none |
| Vector routines [`shz_dce_vec3_dot_batch`, `shz_dce_vec3_dot4`, `shz_dce_vec3_normalize_batch`, `shz_dce_vec3_cross_batch`] (`shz_dce_vector.h` 89-91, 197, 215-216, 227, 385) | Cycles E, per element (the header does not give the -O level for the dot, dot4 and cross lines; the normalise line gives -O3 and -O2): dot batch 7 against 14 for SH4ZAM's loop (a gain of 50 %); plain C dot batch 14 (the same as the loop); dot4 50 a quad against 61 for four SH4ZAM calls (18 %); normalise batch 12.75 against 24 (47 %); cross product plain C 20 against 20: does not pay | ESTIMATE | model | none |
| Vector routines not shipped (`shz_dce_vector.h` 62-69) | Cycles E: one-call normalise 22 [SH4ZAM 24]; safe normalise 25 [27]; inverse length 18 [21], a 14 % gain; distance 27 [31], 13 %; cross product plain C 20 [20]; batch dot, pointer form, plain C 14 [14] | The header's line says "Measured and NOT shipped", but the unit is "cycles E" (the interpreter's model). Read as ESTIMATE; word conflict, see the report | model | none |
| Removed FIPR length bodies (`shz_dce_vector.h` 404-408) | 25 to 20 cycles E in the model | ESTIMATE; the header says never measured on a console | model | none |
| Vector tests (`shz_dce_vector.h` 15, 46-47, 55-58, 213-216) | FIPR latency 4 (line 15). Worst relative error about 2e-7 for the normalisations (line 47). "2 and 3 ulp" for the one-call length and vec4 normalise "on the SH-4" (lines 55-57). Zero differences for the cross product "on the SH-4 and the host" (line 58). 0 of 800 dot4 lanes differ (line 213); 0 of 1,200 random lanes (line 215) | no status word; test counts | "the SH-4" is not said to be a console or the interpreter; the rest is host | none |
| Planes against points and spheres [`shz_dce_planes4_outcode_batch`, `shz_dce_planes6_sphere`, `shz_dce_planes6_cull_batch`] (`shz_dce_planes.h` 47-54, 103) | Cycles E. A point against four planes with its outcode: 57 scalar, 50 with SH4ZAM's dot per plane, 18 with one FTRV (25 for the plain C form). A sphere against six planes: 89 scalar, 28 with the batch (50 plain C). Frustum side planes as their own loop: 26. Loading the planes into XMTRX: about 10 | ESTIMATE | model | none |
| Clip and project stream [`shz_dce_project_vertices`] (`shz_dce_project.h` 68-80, 173-175, 199-200, 238) | Cycles E a vertex: 33 with the clip tests and 26 without, in the model; the compiled plain loop 80. Plain loop against this routine: without clip tests 45 to 26; behind the near plane 38 to 24; a marked vertex 11 to 7. Per vertex 27 loads, stores and moves, 17 FPU, 63 instructions in all; x' and y' after 5 cycles, z' after 6; FSRRA 3 cycles | ESTIMATE | model | none |
| Transform and clip stream [`shz_dce_xform_vertex32`] (`shz_dce_xform.h` 42-47) | Cycles E a vertex, plain loop to this routine: positions only 19 to 14; with the four side bits 36 to 22; with all seven bits 58 to 33. A plain loop that also tests prefetch and stores codes: 24, 45, 59 | ESTIMATE | model | none |
| Packed vertex unpack [`shz_dce_vertex20_unpack`] (`shz_dce_vertex.h` 67-76) | Cycles E a vertex: scalar loop 67; plain C 51; SH-4 loop with output on a multiple of 32 bytes 29; on a multiple of 8 but not 32, 27; output on a multiple of 4 only 50 at -O2, 49 at -O3. The MOVCA loop is 2 cycles E slower than the plain pair loop in the model | ESTIMATE. The console gain: the header says "not measured here", so there is no figure | model; no console figure | none |
| Triangle texel row [`shz_dce_tri_row_step_c`, `shz_dce_tri_row_step_sh4`] (`shz_dce_tri_row.h` 56-59) | Cycles E a texel, the running-add row as the before: rejected texel 12 to 10 at both levels; covered perspective texel 50 to 44 at -O2 and 43 to 44 at -O3; covered flat texel 32 to 30 at -O2 and 27 to 30 at -O3; the flat covered path at -O3 about 11 % slower | ESTIMATE | model | none |
| same (`shz_dce_tri_row.h` 47-50) | Host test: every texel of 20,000 random triangles bit-identical for the `_c` routine. Under -ffast-math 50,128 texels differ (none in coverage; the largest by 748 units) | no status word; test counts | host only | none |
| Shadow-map batch compare [`shz_dce_shadow_compare_batch`] (`shz_dce_shadow.h` 86-92) | In the paragraph headed "cycles E a point": the loads and stores a point fall from 104 and 41 to 64 and 11 at -O3; at -O2 the gain is 4 % | no status word of its own (read as ESTIMATE; flagged in the report) | model | none |
| same (`shz_dce_shadow.h` 69-75) | Host test: 0 of 96,000 points differ from the point-by-point compare in strict builds, and 72 scene configurations. Under plain -ffast-math 30 of 96,000 host points differ | no status word; test counts | host only | none |
| Uniform-map batch compare [`shz_dce_shadow_compare_uniform`] (`shz_dce_shadow.h` 320-324) | Against the general batch: about 2e-5 texels and 2e-4 depth units of rounding. 0 bytes differ away from the decision boundaries (`tests/host/shadow_test.c`) | no status word; host test | host only | none |
| same (`shz_dce_shadow.h` 327) | "PROTOTYPE, host tested, NOT RUN on a real console yet (console spike: sqb9)". The spike tag sqb9 is in no ledger | NOT RUN | not run on a console | none; no ledger row for sqb9 |
| Arcsine and arccosine [`shz_dce_asinf`, `shz_dce_acosf`] (`shz_dce_trig.h` 15-24) | History: the reworked acos was "about 850 times closer to the true angle" than SH4ZAM 0.10's form. The reworked and SH4ZAM master gave the same bits for 35,204,650 arguments (every 61st float in [0, 2) and its negative) | no status word; host check | host only | none |
| same (`shz_dce_trig.h` 22-24) | "a console had shown" the barrier variant "no gain in range and a loss over [-pi, pi]", cited to doc/THESIS.md, section 7. No number is given | no status word; no number | a console; the count is not given | none. NEEDS DECISION: REPORTED or OBSERVED |
| Angle [`shz_dce_atan2f`] (`shz_dce_atan2.h` 15-24) | An interpolated rotation that jittered with SH4ZAM 0.10's cubic "was steady on a console", cited as reported by Falco Girgis (doc/THESIS.md, 2.5). No number. The same bits as SH4ZAM master for 4,000,000 points (host) | REPORTED (console claim); no status word (host check) | a console, count not given; host only for the check | no ledger row yet |
| same (`shz_dce_atan2.h` 31-32) | SH4ZAM's own bound: the error is at most 1.4e-5 rad with five terms | SH4ZAM's statement, not a run here | not run here | none |
| Square root (`shz_dce_sqrt.h` 16-29; `shz_sqrtf` and the FSRRA form in the header's history) | "A console measured single calls": the FSRRA x x form of the rework was 29 cycles a call, against 28 for FSQRT (cached) | REPORTED (by Falco Girgis, doc/THESIS.md, section 7) | a console, count not given | no ledger row yet |

### 5.3 The text the headers dropped, as it stood (2026-11-29)

The headers now say "figures: wiki/methods/sh4zam-rule.md, section 5" where they had figures, run counts or console counts. Each block below is the header's own wording, as it stood before the change, so no figure is lost. A figure with a ledger row (5.1) is kept there; every other figure is an ESTIMATE (the interpreter's model, cache hits) or a host test count unless the text says MEASURED. Rows 5.1 and 5.2 above are the same figures in table form where they were listed.

**`shz_dce_atan2.h`**

```text
the same bits for 4,000,000 points (a third of them on the x axis with a zero y of either
    sign), strict and -ffast-math builds alike.
```

**`shz_dce_colour.h`**

```text
    Status (MEASURED b20, 2026-11-28, 1 console, 1 run, cold OC, sqcol1):
    - shz_dce_colour_ground (3,000 v): 540 -> 490 us (9% faster, KEEP).
    - Model LUT + 256 B pad + PREF + MOVCA (4,000 v): 1,690 -> 1,590 us (6% faster, KEEP in caller).
    - shz_dce_colour_models (512 B palette, 4,000 v): 1,730 us (NO GAIN: 6 scalar mulu.w + sts macl
      stalls + 3 branches cost ~70 CPU cyc/v on SH-4). DROPPED for the town; retained only for
      compatibility with sh4der_colour.h and host tests.
```

**`shz_dce_gather.h`**

```text
(traced: 3 issue cycles against 1 for a prefetch from a register, about 3.5 E a vertex).
    Prefetching each entry in pass 2, while its address is in a register, was tried: batches of 64
    to 192 gained 2.4 E a vertex (36.50 to 34.12 E), calls of 8 did not (34.00 to 34.12 E; 34.62 to
    35.38 E for 12, 10, 10), so the four-pass order is kept.
```

```text
so it cannot show any of this: every cycle
    figure below is the cache-hit case, an ESTIMATE.
```

```text
in the cache-hit model a taken branch costs two
    cycles E and the repeat costs one load slot, so the repeat is issued.
```

```text
    Where it pays, and where it does not: the cycle figures are in the notes at the end of this file
    (cycles_gather.txt, cache-hit model, ESTIMATES).
```

```text
    Cycles E per vertex, -O3, cache hits, (11, 11, 10): 36.50 with its prefetch passes, 34.00 in calls of 8, 24.12 without the prefetch
    passes, 44.00 for the byte-by-byte reader (the notes at the end give the other width sets). */
```

```text
Cycles E per entry, -O3, cache hits: 12.62 in a batch, 13.00 in calls of 8,
    16.00 for the plain scalar copy. */
```

```text
    Cycles E: 12.00 per index in the cache-hit model (a cost there, not a gain). */
```

```text
    Cycles E: 12.00 per entry in the cache-hit model (a cost there, not a gain). */
```

```text
/* Notes. The figures are ESTIMATES (E) from the interpreter's cache-hit model, read from cycles_gather.txt, per vertex or per index
   (-O2 and -O3 give the same figures for this code). A batch figure is the slope between batches of 64 and 192 elements (sh4bench).
   The figures are built without NDEBUG, so the assert of the index limit is in them: its compare waits for the index load, about
   1 cycle E an index (traced: 17 waits in 16 vertices). A build without asserts is not measured here.
   The 32-bit path issues 4 prefetches a vertex (one stream line, three table entries); the general path 5 (two stream lines, three
   table entries). The tests count them.
   - unpack3, 32-bit vertices, (bx, by, bz) = (11, 11, 10): 36.50 E in a batch of 64 to 192; 34.00 E in calls of 8. The same code without
     its prefetch passes: 24.12 E. The byte-by-byte reader written as a plain loop: 44.00 E.
   - unpack3, 32-bit vertices, (12, 10, 10): 36.75 E in a batch; 34.62 E in calls of 8. Without the prefetch passes: 25.12 E. The
     byte-by-byte reader: 43.00 E.
   - unpack3, a 30-bit vertex, (11, 10, 9) (most vertices span two words, so the second word is read): 63.38 E. The byte-by-byte reader: 65.00 E.
   - prefetch_gather: 12.00 E per index. prefetch_copy3_gather: 12.00 E per entry. A caller that prefetches the next batch pays this on top.
   - copy3: 12.62 E per entry in a batch; 13.00 E in calls of 8. The plain scalar copy of the same entries: 16.00 E.
   In the cache-hit model the prefetch passes cost cycles and buy nothing: the unpack with them is 36.50 E against 24.12 E without them.
   Their gain exists only where the console misses in the cache. That case is not measured here, and no figure for it is given.
   Where the cycles go (traced, 16 vertices of the 32-bit path, with the prefetch passes): pass 3 as above, about 3.5 E a vertex;
   pass 4, the copies, about 100 issue cycles per block of 8 (about 12.5 E a vertex), with a load-use wait on nearly every word:
   a pointer load, a dependent word load and a store, per word. The copies are in the no-prefetch core too (24.12 E in all). Not
   changed:
```

**`shz_dce_planes.h`**

```text
    Where it pays, and where it does not (cycles E a point or sphere, see shz_dce_cdefs.h): four
    ARBITRARY planes cost four inner products of three multiplies and three adds each in scalar
    code: 57 E a point with its outcode, 50 E with SH4ZAM's shz_vec4_dot per plane; here one
    FTRV: 18 E (25 E for the plain C form). Six planes against a sphere: 89 E scalar, 28 E here
    (50 E for the plain C form). Planes of a special shape do not gain: a view-space frustum's
    side planes are x +- k z and y +- k z, two multiplies for all four (26 E as a loop of its
    own, less inside a loop that already holds the point), and the compare chain is the same
    length either way: four compares, two cycles each, as there is one T bit.
```

```text
 planes: on a multiple of 8. About 10 cycles E. */
```

**`shz_dce_project.h`**

```text
    Where the cycles go (E: estimates from the pipeline model, cache hits). A vertex with the
    clip tests is 27 loads, stores and register moves (one a cycle), 17 instructions of the
    FPU's execute stage (one a cycle, FTRV and FSRRA holding it 4 and 3) and 63 instructions
    in all, two a cycle at best; the four side compares share the one T bit, two cycles each,
    and a cycle that reads T beside the next compare has no room for a load or store. That
    makes 27 + 5 + the loop branch = 33 cycles, which the loop reaches. The compiled plain
    loop takes 80: it waits where the in-order pipeline makes it, for the transform, for each
    compare in turn, for the reciprocal root. The loop here loads
```

```text
    Without the clip tests: 45 -> 26. Behind the near plane: 38 -> 24. A marked vertex: 11 -> 7.
```

```text
    Cycles E a vertex, the plain loop -> this: with the clip tests 80 -> 33 (86 at -O3), without 45 -> 26, behind the near
    plane 38 -> 24, a marked vertex 11 -> 7. The plain C form of this header (out off a multiple of 32) is no faster than the
    plain loop. */
```

```text
Written so that nothing waits: 33 cycles a vertex with the clip
   tests, 26 without, in the model.
```

**`shz_dce_pvr.h`**

```text
One console measured this loop at 132 cycles a vertex on
    such a placing, against 21 with both arrays in the cache and 58 with neither in it on a
    placing that shares no entry (half a cache apart at equal offsets). The same holds
```

```text
Where the cycles go (E: estimates from the pipeline model, cache hits). A vertex is 18 loads,
    stores and register moves, one a cycle: 8 words in, 8 words out, the constant 1 and the
    prefetch. Its latency chain is longer than that (the transform 7, the square 3, the
    reciprocal root 5, the product 3), so the loop
```

```text
    MEASURED on a console (one console, cycles a vertex, this routine against its plain C form,
    bytes the same each time): bench h2, 2026-11-25: 21.15 against 43.19 in the cache, 58.09
    against 74.07 out of it. Spike c4b, 2026-11-25 (1,288 to 2,464 vertices, a clean placing):
    60.5 to 61.7 against 76.7 to 79.2. Ray bench h3, 2026-11-25: 58.91 / 59.04 for 28,699
    vertices out of the cache. KallistiOS has no routine
```

```text
ordered so that nothing waits: 18 loads, stores and moves, 18 cycles in the model. */
```

**`shz_dce_quat.h`**

```text
measured with the normalise on the SH-4 interpreter
    (direction (1, 0.01, 0.01, 0.01)), its error is about 1e-4 at length 1e-17 (both flag sets), and SH4ZAM's own
    routine is the same. The loop's squared length is a FIPR, which the bit-exact model keeps whole: 6e-8 off at
    1e-18 (measured, not promised: the console's FIPR is not checked here).
```

```text
the figures are with the routines, per element, at -O3).
```

```text
A loop over them costs more than SH4ZAM's own loop at -O3:
    nlerp 88 E against 71.44 E, mult 81 E against 55.00 E, normalise 53 E against 31.00 E (cycles E per element, the
    interpreter's model; rows _bench_nlerp_one, _bench_mult_one, _bench_normalize_one at -O3; at -O2 they are 115, 92
    and 70 E). The batch wins;
```

```text
    Cycles E per element, from the model: 28.20 (SH4ZAM's loop: 71.44). */
```

```text
    Cycles E per element, from the model: 27.00 (SH4ZAM's loop: 55.00). */
```

```text
    Cycles E per element, from the model: 10.66 (SH4ZAM's loop: 31.00). */
```

**`shz_dce_shadow.h`**

```text
    for byte (shadow_test: 0 of 96,000 points; the scene harness: 72 configurations) in strict
    builds
```

```text
each inline context, and 30 of 96,000 host points differ (KERNEL_GUIDE.md section 8; not fixed).
```

```text
    Where it pays, and where it does not (cycles E a point, see the bench in tests/sh4/shadow_bench.c
    and KERNEL_GUIDE.md section 8): the per-point code makes three transforms a point (the point and
    its two axes) and copies each of the results through memory. This routine makes one FTRV a point
    and reads the two axes from a block the caller fills once a batch. The gain is in those transforms
    and copies: at -O3 the loads and stores a point fall from 104 and 41 to 64 and 11; at -O2 the gain
    is small (4%), and for pcf 0 with no bias there is none at -O2. See KERNEL_GUIDE.md section 8 for
    the numbers and what did not pay.
```

```text
    Cycles E a point (interpreter model, pcf 1, bias 1.5): 489 at -O3 -ffast-math against 634 for the planar loop; KERNEL_GUIDE.md section 8. */
```

```text
Cycles E a point: the same as the plain form (the same
    code): 489 at -O3 -ffast-math, 647 at -O2 (KERNEL_GUIDE.md section 8). */
```

```text
Cycles E a point: 489 at -O3 -ffast-math,
    647 at -O2, against the planar loop's 634 and 677 (KERNEL_GUIDE.md section 8). */
```

```text
(0 bytes differ away from exact half-texel/integer-depth decision boundaries,
     verified in tests/host/shadow_test.c).
```

**`shz_dce_sqrt.h`**

```text
A console measured single calls (reported by Falco Girgis; doc/THESIS.md, section 7) and
    did not confirm the gain the pipeline model had promised.
```

```text
overflow. The FSRRA x x form of the rework was 29 cycles a call on that console against 28
      for FSQRT (cached).
```

**`shz_dce_sqsend.h`**

```text
records off a multiple of 8 through plain C (the ground's cycles 2.7 times the asm's, a
      batch's 1.8 to 2.4 times: ESTIMATE, tests/sh4/sqsend_bench.c).
```

```text
    Console runs (one console, Holly 2.42, 11,000 vertices a frame; ns a vertex, the PVR idle unless
    said). All ran v0.12 code: the v0.13 senders (FPSCR entry, "memory" clobber, flags check,
    fallback) are NOT RUN on a console. SH4DER-PVR's hardware ledger holds them as BUS-054 (sqb1),
    BUS-055 (sqb5) and BUS-056 (sqb8).
    - sqb1 (2026-11-28, the PVR rendering during the send): 8 KB ta_run staging 655; the C senders
      shz_dce_sqsend_ground_aos / _model_aos 246; pvr_prim of pre-packed records 245.
    - sqb5 (2026-11-28): KOS pvr_dr 231-232; the C senders 195; shz_dce_sqsend_ground_fmovd /
      _model_fmovd 183; pvr_prim of pre-packed records 168.
    - sqb7 stage 4: shz_dce_sqsend_ground_fmovd_swp (today's default ground kernel) and
      _model_batch_fmovd_swp, once; the figures were not written down.
    - sqb8 (2026-11-29, one run; cold: 352 KB of records, warm: under 14 KB), cold / warm:
        KOS pvr_dr 228 / 191; the C senders 194 / 180; _ground_fmovd + _model_fmovd 182 / 159;
        _ground_fmovd_swp_xmtrx + _model_batch_fmovd_swp 162 / 159 (sqb8_spike.c:318, 323);
        _ground_16b_swp + _model_batch_16b_swp_pf2 162 / 159 (342, 348);
        shz_sq_memcpy32, _xmtrx and sq_fast_cpy of pre-ordered records 168 / 159.
      Models alone, cold (5,000 vertices): _model_fmovd 175; _model_batch_fmovd_swp 131;
        _model_batch_16b_swp 130, _pf2 130; shz_sq_memcpy32 of pre-ordered records 144.
      Ground alone, cold (6,000 vertices): _ground_fmovd, _swp_xmtrx, _16b_swp and
        shz_sq_memcpy32 all 189.
    sqb8's ground kernel was the back-bank _swp_xmtrx, not the default's _swp: the default ground
    has no console figure of its own. The fastest whole scene measured is sqb8's 162 cold (the
    _swp_xmtrx and the 16-byte pairs) and 159 warm (several kernels, and the copies of pre-ordered
    records): one run, not a proven bus floor. pvr_prim of pre-packed records was the fastest of
    sqb1 (245, the PVR rendering) and of sqb5 (168), and slower than sqb8's kernels.
```

```text
Cost: 7 instructions in, 1 out, against the 2 FSCHG they replace: 13 cycles a call
   against 4 (ESTIMATE, the interpreter's pipeline model, tests/sh4/sqsend_bench.c, -O2 and -O3),
   once a call, not a vertex.
```

```text
    Console: sqb1 (one console, one run, 11,000 v with the model sender, no ledger row): 246 ns a
    vertex, pvr_prim of pre-packed records 245 (that run's fastest, the PVR rendering during the
    send); sqb5 195, sqb8 194 cold / 180 warm (the fastest measured: see this file's head). */
(twice: shz_dce_sqsend_ground_aos and shz_dce_sqsend_model_aos)
```

```text
    - 10 LS slots a vertex (4 loads, 4 stores, a source PREF, a queue PREF): 20 cycles a column,
      ESTIMATE (a hand schedule from the SH7750 tables and the interpreter agree). An issue count,
      not a time: the console takes 142 to 189 ns a vertex (28 to 38 cycles) in every store-queue
      run measured so far, because the tile accelerator's intake, not this loop, sets the pace.
    - The two queues are flushed 11 and 9 cycles apart (ESTIMATE); every register stored was
      loaded 11 to 18 cycles before.
```

```text
EX / MT slots of this vertex's stores: 12 cycles, 11 LS slots a vertex (ESTIMATE; an issue
      count, not a time: see shz_dce_sqsend_ground_fmovd_swp).
```

```text
    - 12 cycles a vertex by hand count (12 LS slots, EX/MT/BR dual-issued, 0 load-use stalls,
      6-cycle gap between pref @sq and next SQ write): ESTIMATE, not a measurement.
```

```text
    - The same 12 cycles a vertex by hand count (ESTIMATE; 0 fschg
```

```text
    - 11 cycles a vertex by hand count (22 LS slots / 2 vertices; ESTIMATE), 0 fschg, 0
      callee-saved FP clobbers, 0 XMTRX clobbers, 4-5 cycle SQ-flush separation, 64 B-ahead PREF.
```

```text
multiple of 4. 53 cycles a column against the asm's 20 (ESTIMATE, the interpreter, cache hits,
    tests/sh4/sqsend_bench.c); for what the asm refuses. */
```

```text
Console: NOT RUN as this function. The front-bank kernel it calls ran once, as stage 4
    of tag sqb7 (one console, figures not written down); sqb8's rows are the back-bank kernel
    _swp_xmtrx (see the file's head). */
```

```text
Console: the pass-through kernel is the one of sqb8's "500-strip batch" model rows (one
    console, one run, no ledger row); NOT RUN as this function. */
```

**`shz_dce_tri_row.h`**

```text
measured on the same triangles, 50128 texels
    differ (none in coverage; the largest by 748 units, on slivers).
```

```text
the host test checks every texel of 20000 random triangles).
```

```text
    Where it pays (cycles E a texel, the interpreter's pipeline model, not a console; -O2 and -O3 of the same source; the running-add
    row is the BEFORE): a rejected texel 12 -> 10 at both levels; a covered perspective texel 50 -> 44 at -O2 and 43 -> 44 at -O3; a
    covered flat texel 32 -> 30 at -O2 and 27 -> 30 at -O3. The gain is on the rejected texels, which are most of a shadow map. On
    covered texels it is neutral or worse: the flat covered path at -O3 is about 11% slower. The row start
```

```text
    Cycles E at -O3 (-O2 in brackets): persp covered 43 (43), persp rejected 12 (12), flat covered 27 (27), flat rejected 11 (11).
    The running-add row it replaces: 43 (50), 12 (12), 27 (32), 11 (12). */
```

```text
    Cycles E at -O3 and -O2 (the same): persp covered 44, persp rejected 10, flat covered 30, flat rejected 10.
```

**`shz_dce_trig.h`**

```text
one FSRRA and one quartic, about 850 times closer to the true angle than SH4ZAM 0.10's
    atan(x / sqrt(1 - x x)), and defined past +-1.
```

```text
for 35,204,650 arguments each (every 61st float in [0, 2) and its negative), strict and
    -ffast-math builds alike.
```

**`shz_dce_vector.h`**

```text
the worst relative error is printed there (about 2e-7 for the normalisations).
```

```text
(2 and 3 ulp for the one-call length and vec4 normalise on the SH-4; the normalising batch
    differs in many components); the FIPR dot batch is compared with the single-element FIPR form (zero differences),
```

```text
    Measured and NOT shipped (cycles E per element, -O3, the interpreter's model; the SH4ZAM row in brackets): the
    one-call normalise 22 [24], the one-call safe normalise 25 [27], the one-call inverse length 18 [21] (a gain of
    14%, under the bar), the one-call distance 27 [31] (13%). The cross product does not pay: each component is a difference of two products, and the
    FPU's two-operand instructions are destructive and fmac takes its first factor from fr0, so the compiled loop
    spends 16 load, store, move and negate slots an element (6 loads, 3 stores, 4 register moves, 3 negations; the
    SH-4 assembly of the bench loop) against 20 E: the slots, not the arithmetic, set the pace.
```

```text
Cycles E: 7 (bench row dot_batch) against 14 for the SH4ZAM loop: a gain of 50%. */
```

```text
(0 of 800 lanes differ in the tests, signed zeros included)
```

```text
Every differing lane is such a zero (tested), and 0 of 1200 random lanes differ. Cycles E per quad: 50 (bench row
    dot4_dce) against 61 for four SH4ZAM calls: a gain of 18%. */
```

```text
the
    tests measure the worst relative error (about 2e-7). Cycles E: 12.75 against 24 for the SH4ZAM loop (bench rows normalize_batch and
    normalize_shz, at -O3 and at -O2): a gain of 47%. */
```

```text
the gain the pipeline model gave them (25 -> 20 E) was
   never measured on a console.
```

**`shz_dce_vertex.h`**

```text
    Where it pays, and where it does not (cycles E per vertex, read from cycles_vertex.txt; -O2 and -O3
    agree within one cycle; see tests/sh4/vertex_bench.c): the scalar loop that reads the 16-bit fields one
    by one and stores each float costs 67; the plain C form (shz_dce_vertex20_unpack_c) 51; the SH-4 loop on
    output on a multiple of 32 costs 29, and on a multiple of 8 but not 32, 27. On output on a multiple of 4
    only, the SH-4 form runs the plain form (50 at -O2, 49 at -O3). The SH-4 loop does two records an
```

```text
    The MOVCA loop is 2 E per vertex slower than the plain pair loop in this model, which charges no line
```

```text
    Error bound: none. Cycles E: 51 (-O2 and -O3); the scalar loop, 67. */
```

```text
    Error bound: none. Cycles E: 29 per vertex (-O2 and -O3), see the file comment. */
```

```text
pairs = 0 returns at once. Error bound: none. Cycles E: 27 per vertex (-O2 and -O3). */
```

```text
Error bound: none. Cycles E per vertex: 29 (output on a multiple of 32),
    27 (on a multiple of 8, not 32), 50 at -O2 and 49 at -O3 (on a multiple of 4 only); the scalar loop, 67. */
```

**`shz_dce_xform.h`**

```text
    Cycles E a vertex (see shz_dce_cdefs.h), the plain loop -> this: positions only 19 -> 14;
    with the four side bits 36 -> 22; with all seven bits 58 -> 33. A plain loop that also
    tests its prefetch and stores a code per vertex costs more (24, 45, 59). Where the cycles
    go: 13 loads and stores a vertex, one a cycle, is the floor of the positions; the side bits
```

```text
Bit-identical to the plain loop: yes. Cycles E a vertex: 14 (NONE), 22 (SIDES), 33 (FULL); the plain loop: 19, 36, 58. */
```

**`shz_dce_xmtrx.h`**

```text
    MEASURED on a console (ray bench h3, 2026-11-25, one console), the projecting routine in
    cycles a vector: with the prefetch 14.15 in the cache and 45.99 out of it; without 14.14 and
    48.14. The prefetch saves 4.5 % out of the cache and nothing in it; the default stays 1. Do
    not overwrite or replace in a SH4ZAM sync pass without re-measuring on a console.
```

```text
    Where the cycles go (E: estimates from the pipeline model, cache hits; not a console's).
    One FPU instruction can start a cycle, and FTRV keeps the FPU for 4, FSRRA for 3 (the 3 is
    the model's assumption). The projecting routine is FTRV, a square, FSRRA and two products a
    vector: 10 cycles of the FPU at the least, against a chain of 18 from the first load to the
    last result. So it keeps
```

```text
        cycles E a vector            the loop of SH4ZAM's call   here   here, no prefetch
        project_point3_batch         26.0 (30.0 with a divide)   11.0   11.0
        transform_point3 / _vec3     13.0                         9.5    7.5
        transform_vec4               15.0                        10.5    9.0
    (build/sh4zam-dce/cycles_xmtrx.txt and cycles_xmtrxnp.txt; the same at -O2 and -O3.)
    The model's 11.0 for the projection is contradicted by the console (below); the other
    three rows are model only.

    MEASURED on a console (ray bench h3, 2026-11-25, one console), cycles a vector, in the cache
    / out of it: shz_dce_xmtrx_project_point3_batch 14.15 / 45.99; KallistiOS's mat_transform
    13.38 / 42.86; the loop of SH4ZAM's calls 28.60 / 57.12. The batch is 2.0 times the loop's
    speed in the cache, but 5.8 % and 7.3 % slower than mat_transform. Demoted: for a hot path
    use mat_transform
```

```text
the prefetches a step of three numbers is 7 cycles in the model, one load or store a cycle; of four numbers 8 (the
   vector of four has its source step after its fourth load, one cycle later).
```

```text
/* A step, 11 cycles in the model. This vector
```

```text
    Demoted (MEASURED, ray bench h3, 2026-11-25, one console): 14.15 / 45.99 cycles a point in / out of the cache against
    mat_transform's 13.38 / 42.86. Use mat_transform
```

```text
    Cycles E a vector: see the file comment's table. */
```

## Related

- [Host test first](host-test-first.md)
- [Benchmarking](benchmarking.md)
- [SH-4 ledger](../hardware/ledger-sh4.md)
