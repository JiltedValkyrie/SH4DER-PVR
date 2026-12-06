---
title: "16-bit angles: a turn in 65,536 steps"
tags: [method, sh4, bench]
updated: 2026-12-06
sources: [demo/psm/sqbench/sqb12_kernels.h, demo/psm/sqbench/sqb12_spike.c, demo/psm/sqbench/build_sqb12.py, demo/psm/sqbench/test/sqb12_test.c, third_party/sh4zam/include/sh4zam/shz_trig.h, third_party/sh4zam/include/sh4zam/inline/sh4/shz_trig_sh4.inl.h, third_party/sh4zam/test/shz_xmtrx_test_suite.cpp, third_party/sh4zam/include/sh4zam/shz_xmtrx.h, third_party/sh4zam/include/sh4zam/shz_vector.h]
---
# 16-bit angles: a turn in 65,536 steps

**What you will learn:** what a 16-bit angle (u16) is, why it skips the conversion a float angle needs, and how to time it against a float angle.
**For:** anyone who turns a model or the camera and wants to know if a whole-number angle suits their code.

## What it is

A float angle is in radians: a full turn is 6.2831853. The SH-4's sine and cosine instruction (FSCA) does not take radians. It takes a whole number from 0 to 65,535 where 65,536 is one full turn. With a float angle the code first multiplies by 65,536 / 2 pi, turns the result into a whole number (FTRC), and only then calls FSCA. In a build with `-ffast-math`, as `build_sqb12.py` makes the spike, SH4ZAM's `shz_sincosf` calls the compiler's sine and cosine instead of FTRC and FSCA; the matrix kernels keep their FTRC and FSCA steps in every build. A **u16 angle** is already that whole number. SH4ZAM's `shz_sincosu16`, `shz_xmtrx_rotate_*_u16` and `shz_vec3_rotate_*_u16` go straight to FSCA, with no multiply and no FTRC. One step is 2 pi / 65,536, about 0.0000959 radians.

Two more things come with it. An angle that goes past a turn wraps by itself (65,535 + 1 is 0 in a 16-bit number), so no wrap step is needed. And the angle takes 2 bytes instead of 4.

## What the spike times

`demo/psm/sqbench/sqb12_spike.c` runs three shapes:

- **Sine and cosine of one angle:** `shz_sincosf`, with and without `shz_wrapf` in front, and `shz_sincosu16`.
- **A model's matrix:** float rows, the same rows from u16 angles, `shz_xmtrx_init_rotation_yxz` in float and u16, SH4ZAM's `y` then `x` in float and u16, and a held form (the sine and cosine kept from earlier, so FSCA is not called).
- **The camera's forward and up vectors** from a yaw and a pitch: float, u16, and `shz_vec3_rotate_yxz` in float and u16.

A baseline stage does the loads and stores alone, so the cost of the maths is the difference. After each stage the output is compared with sine and cosine in double precision. The timing method is in [benchmarking](benchmarking.md).

## What to know when choosing

- Each stage is checked against a double-precision answer within the spike's pass line (`SQ_TOL` in `demo/psm/sqbench/sqb12_spike.c`). A u16 angle is already a whole step, so the call does no rounding; the float path cuts the angle down to a whole step, as its FTRC does.
- SH4ZAM's `yxz` call runs FSCA for its third angle even when that angle is 0, so a model with two angles should use SH4ZAM's `y` then `x` form.
- Whether u16 is faster depends on the code around it, so time your own shape before moving to it. The result pages print the check first, then the times.

## How to run it

`python demo/psm/sqbench/build_sqb12.py --tag <new tag>` in a shell with the KallistiOS environment sourced. It runs the host check first and refuses an ELF that already exists. The spike runs by itself, shows its pages (A and B turn them) and runs again on Start on the last page. It is also an entry on the [benchmark disc](bench-disc.md).

How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [Benchmarking](benchmarking.md), [The SH4ZAM rule](sh4zam-rule.md), [Host test first](host-test-first.md)
