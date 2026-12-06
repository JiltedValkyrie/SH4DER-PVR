---
title: "16-bit angles: a turn in 65,536 steps"
tags: [method, sh4, bench]
updated: 2026-12-06
sources: [demo/psm/sqbench/sqb12_kernels.h, demo/psm/sqbench/sqb12_spike.c, demo/psm/sqbench/build_sqb12.py, demo/psm/sqbench/test/sqb12_test.c, third_party/sh4zam/include/sh4zam/shz_trig.h, third_party/sh4zam/include/sh4zam/inline/sh4/shz_trig_sh4.inl.h, third_party/sh4zam/test/shz_xmtrx_test_suite.cpp, third_party/sh4zam/include/sh4zam/shz_xmtrx.h, third_party/sh4zam/include/sh4zam/shz_vector.h]
---
# 16-bit angles: a turn in 65,536 steps

**What you will learn:** what a 16-bit angle (u16) is, why it skips the conversion a float angle needs, and how to time it against a float angle.
**For:** anyone who turns a model or the camera and wants to know whether a whole-number angle suits their code.

## What it is

A float angle is measured in radians, so a full turn is 6.2831853. The SH-4's sine and cosine instruction (FSCA) does not take radians. It takes a whole number from 0 to 65,535, where 65,536 is one full turn.

With a float angle, the code has to convert before it can call FSCA:

1. Multiply by 65,536 / 2 pi.
2. Turn the result into a whole number with the FTRC instruction.
3. Call FSCA.

A **u16 angle** is already that whole number. SH4ZAM (the maths library this project uses; see the [glossary](../glossary.md)) has `shz_sincosu16`, `shz_xmtrx_rotate_*_u16` and `shz_vec3_rotate_*_u16`, and they go straight to FSCA, with no multiply and no FTRC. One step is 2 pi / 65,536, about 0.0000959 radians.

One detail about builds: with `-ffast-math`, which is how `build_sqb12.py` builds the test program, SH4ZAM's `shz_sincosf` calls the compiler's sine and cosine instead of FTRC and FSCA. The matrix routines keep their FTRC and FSCA steps in every build.

Two more things come with a u16 angle. An angle that goes past a full turn wraps by itself (65,535 + 1 is 0 in a 16-bit number), so you need no wrap step. And the angle takes 2 bytes instead of 4.

## What the test program times

The test program, `demo/psm/sqbench/sqb12_spike.c`, times three shapes of work:

| Shape | What is compared |
|---|---|
| Sine and cosine of one angle | `shz_sincosf` with and without `shz_wrapf` in front, and `shz_sincosu16` |
| A model's matrix | Float rows, and the same rows from u16 angles; `shz_xmtrx_init_rotation_yxz` in float and u16; SH4ZAM's `y` then `x` rotation in float and u16; and a held form, where the sine and cosine were saved earlier so FSCA is not called |
| The camera's forward and up vectors, from a yaw and a pitch | Float, u16, and `shz_vec3_rotate_yxz` in float and u16 |

A stage is one timed test in the program. Each shape has a baseline stage, a control test that does only the loads and stores (moving numbers in and out of memory). The cost of the maths is the difference between a stage's time and its baseline's time. After each stage, the output is compared with sine and cosine computed in double precision. The timing method is described in [benchmarking](benchmarking.md).

## What to know when choosing

- Each stage is checked against a double-precision answer, and its largest difference must be no bigger than the limit the check allows (`SQ_TOL`, 2.0e-4, in `demo/psm/sqbench/sqb12_spike.c`). A u16 angle is already a whole step, so the call does no rounding. The float path cuts the angle down to a whole step, as its FTRC does.
- SH4ZAM's `yxz` call runs FSCA for its third angle even when that angle is 0. A model that turns about only two axes should use SH4ZAM's `y` then `x` form instead.
- Whether u16 is faster depends on the code around it, so time your own code before you switch. The result pages print the accuracy check first, then the times.

## How to run it

1. Open a shell with the KallistiOS environment loaded.
2. Run `python demo/psm/sqbench/build_sqb12.py --tag <new tag>`. The script runs the host check first, and refuses to write an ELF that already exists.
3. Boot the result. The test program runs by itself and shows its result pages. A and B turn the pages, and Start on the last page runs it again.

It is also an entry on the [benchmark disc](bench-disc.md).

How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [Benchmarking](benchmarking.md), [The SH4ZAM rule](sh4zam-rule.md), [Host test first](host-test-first.md)
