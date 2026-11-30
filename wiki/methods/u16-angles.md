---
title: "16-bit angles: a turn in 65,536 steps"
tags: [method, sh4, bench, prototype]
updated: 2026-11-29
sources: [demo/psm/sqbench/sqb12_kernels.h, demo/psm/sqbench/sqb12_spike.c, demo/psm/sqbench/test/sqb12_test.c, demo/psm/sqbench/test/sqb12_interp.py, third_party/sh4zam/include/sh4zam/shz_trig.h, third_party/sh4zam/include/sh4zam/shz_xmtrx.h, third_party/sh4zam/include/sh4zam/shz_vector.h]
---
# 16-bit angles: a turn in 65,536 steps

**What you will learn:** what a 16-bit angle (u16) is, why the Dreamcast likes it, which of the town's rotations it could replace, and what has and has not been measured.
**For:** anyone who turns a model or the camera and wants to know if a whole-number angle is faster than a float one. Status: **PROTOTYPE, MEASURED on one console, one run (2026-11-30).** The town is not changed.

## What it is

A float angle is in radians: a full turn is 6.2831853. The SH-4's sine and cosine instruction (FSCA) does not take radians. It takes a whole number from 0 to 65,535 where 65,536 is one full turn. So with a float angle the code first multiplies by 65,536 / 2 pi, turns the result into a whole number (FTRC), and only then calls FSCA. A **u16 angle** is already that whole number: SH4ZAM 0.11.0's `shz_sincosu16`, `shz_xmtrx_rotate_*_u16` and `shz_vec3_rotate_*_u16` go straight to FSCA, with no multiply and no FTRC. One step is 2 pi / 65,536, about 0.0000959 radians (0.0055 degrees).

Two more things come with it. An angle that goes past a turn wraps by itself (65,535 + 1 is 0 in a 16-bit number), so the town's `psm_wrap_2pi_` (two compares) is not needed. And the angle takes 2 bytes instead of 4.

## What the spike times

`demo/psm/sqbench/sqb12_spike.c` runs three shapes the town uses. Each runs the town's float form, the town's form with u16 angles, SH4ZAM's float and u16 calls, and a **held** form for the matrix (the model's sine and cosine kept from earlier, so FSCA is not called at all). A baseline stage does the loads and stores alone, so the cost of the maths is the difference.

- **Sin and cos of one angle** (`sq_sc_*`): `shz_sincosf`, with the town's wrap and with `shz_wrapf` in front, and `shz_sincosu16`.
- **A model's matrix** (`sq_mat_*`, 16 floats into an array, N = 6, 50 and 500 models): the town's float rows, the same rows from u16 angles, `shz_xmtrx_init_rotation_yxz` float and u16, SH4ZAM's `y` then `x` float and u16 (two angles, no third), and the held form. The town's matrix is the SH4ZAM `yxz` with both angles negated and the third angle 0; the hip offset the town adds is not in any SH4ZAM call and is left out of every variant.
- **The camera's forward and up vectors** from a yaw and a pitch (`sq_view_*`): the town's form, the same from u16 angles, and `shz_vec3_rotate_yxz` float and u16 (called twice, once a vector).

The method is the project's usual one ([benchmarking](benchmarking.md)): each stage is its own `noipa` function, a block is about 2,048 rotations over data that changes every pass, 300 blocks with the first 20 not counted, and the figure is the **minimum** block (a timer tick lands in some blocks; the mean is printed beside it). The pages show the answer's size too: after each stage the last pass's output is compared with sin and cos in double precision.

## What is known now

- **Host test (FACT, SH4ZAM's software back end, `demo/psm/sqbench/test/sqb12_test.c`):** every variant gives the same matrix, forward and up vector as the double-precision answer, within 2e-4. This proved the conventions, which are not obvious: the town's matrix is `yxz(-bearing, -tilt, 0)`, the held form is `y_xz(-sb, cb)` then `x_yz(st, ct)`, and the town's view is `shz_vec3_rotate_yxz(v, -yaw, -pitch, 0)`.
- **SH-4 interpreter (DERIVED, not a console: `demo/psm/sqbench/test/sqb12_interp.py`, the project's SH-4 interpreter with its bit-exact FSCA model, the four flag sets, 131,072 checks, 0 failed):** the float forms are off by up to 9.6e-5 in a matrix entry, about one angle step, because the float-to-whole-number step cuts the angle down instead of rounding it. The u16 forms are off by up to 4.8e-5, half a step, which is the rounding of the angle we gave them. The held form is exact to 1e-7 (its sine and cosine came from float libm). So u16 is not less accurate than the float path; both are far inside what a vertex colour or a screen position can show.
- **Compiled code (FACT, `objdump` of the spike's ELF, -O3 with the spike's flags):** in the loops, the float forms hold one FTRC and one FSCA for each angle; the u16 forms hold one LDS and one FSCA and no FTRC; the held form holds no FSCA. No variant calls the maths library. `shz_wrapf` before `shz_sincosf` costs 2 FDIV in the loop and the town's two-compare wrap costs none. SH4ZAM's `yxz` runs FSCA for its third angle even when it is 0, so a two-angle model should use its `y` then `x` form.

## What was measured

One console, one run, 2026-11-30 (ledger SH4-087 to SH4-091; page CRCs 2d92a379, b38f8473, 72485b44, e7e6c7cd, cf298705, 94d9791c). Every stage passes the 2.0e-4 check; the u16 error is 9.6e-5, one angle step.

| Stage (ns, minimum block) | N = 6 | N = 50 | N = 500 |
|---|---|---|---|
| Town matrix, float | 316 | 342 | 694 |
| Town matrix, u16 | 355 | 379 | 711 |
| SH4ZAM `yxz`, float | 403 | 430 | 784 |
| SH4ZAM `yxz`, u16 | 347 | 371 | 713 |
| SH4ZAM `y` then `x`, float | 391 | 416 | 772 |
| SH4ZAM `y` then `x`, u16 | 372 | 401 | 744 |
| Held `y_xz` + `x_yz` | 336 | 362 | 730 |

Sine and cosine of one angle: `shz_sincosu16` 83.5, `shz_sincosf` 156.2. The loop's base row (147.5) is higher than `sincosu16`, so it cannot be subtracted: read these as the stages as run. The camera's view vectors: town float 211, town u16 232, SH4ZAM `vec3` `yxz` 295, u16 334.

What it means: u16 is about 14 % faster only in SH4ZAM's `yxz` matrix call. In the town's own matrix and view code it is slower. A frame's rotations cost about 2 us at N = 6 (DERIVED), against a frame of about 25 ms. **There is no reason to move the town to u16.**

## To run it

`python demo/psm/sqbench/build_sqb12.py --tag <new tag>` in a shell with the KallistiOS environment sourced (it runs the host check first and refuses an ELF that already exists). The spike runs by itself, shows its pages (A and B turn them) and runs again on Start on the last page. The pages list the check first, then the times, then the per-frame costs worked out from them (DERIVED).

## Links

[Benchmarking](benchmarking.md) · [The SH4ZAM rule](sh4zam-rule.md) · [Host test first](host-test-first.md)
