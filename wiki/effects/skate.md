---
title: "Skateboard run [skate]: a rider's tricks as a function of the clock"
tags: [effect, skate, character, animation, routine]
updated: 2026-12-06
sources: [include/sh4der_skate.h, test/skate_test.c, demo/skater/skater_scene.h, README.md "The skate effect", AGENTS.md "Files"]
---
# Skateboard run [skate]: a rider's tricks as a function of the clock

**What you will learn:** how a skateboard rider's run (pushing, rolling, crouching, a hop and a kickflip) comes from one function of the time, how to pose a board and a rider with its numbers, the settings, and the mistakes to avoid.
**For:** a programmer animating a skater, or any wheeled toy, who wants the motion to be a pure function of the clock with no state to keep.

> **In plain words.** You tell the function how many seconds the run has lasted. It tells you where the board is on the ground, which way it points, how deep the rider is crouched, how high the board is lifted, how far its nose is tipped up, and how far it has turned in the air. Nothing is remembered between calls, so you can jump to any second, or play the run back exactly. The rider repeats the same cycle again and again: three pushes, a roll, a crouch, a little jump, and a landing. Every second cycle, the board turns once in the air. Words you may not know are in the [glossary](../glossary.md).

## Try this first

1. Call `sh4der_skate_init(&p)` once, at load. Its defaults are: `radius` 3.2 m (the ring the board rolls round), `speed` 2.6 m/s, `cycle_s` 6.4 s (one trick cycle), `hop` 0.32 m (the height of the ollie, a jump in which the board leaves the ground), and `breathe` 0.25 (how much the speed swells over a cycle).
2. Each frame, call `sh4der_skate_at(&p, t, &s)`, with `t` the seconds since the run began. It returns 1 when the run is valid. A 0 means a bad setting or a bad time: skip the update and draw nothing new.
3. Place the board at `s.x` and `s.z`, turned by `s.heading` and lifted by `s.hop`. Tip its nose up by `s.pitch`, and turn it about its length by `s.flip`.
4. Pose the rider with `s.crouch`, `s.push_amt` and `s.push_phase` (the pushing foot). Turn the wheels by `s.dist` (the distance the board has rolled since the run began, in metres) over the wheel's radius. Pose the body with [Block characters [boxfig]](boxfig.md). The demo in `demo/skater/skater_scene.h` shows all of it.
5. The shares of a cycle are fixed by these macros: `SH4DER_SKATE_PUSH_END` 0.35, `SH4DER_SKATE_ROLL_END` 0.62, `SH4DER_SKATE_POP` 0.70, `SH4DER_SKATE_LAND` 0.80 and `SH4DER_SKATE_PUSHES` 3. Leave them unless the timing of a trick must change.

Header: [sh4der_skate.h](../../include/sh4der_skate.h). The test program is `test/skate_test.c`, run by `make test`. The scene that uses it is `demo/skater/`. Guide: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md).

## What it does

A cycle lasts `cycle_s` seconds and then repeats. Each part of the cycle has a fixed share of its length, and the rider does something different in each part:

| Share of the cycle | Phase (`s.phase`) | What the rider does |
|---|---|---|
| 0 to 0.35 | 0 push | Three pushes with the rear foot. `push_amt` rises and falls, and `push_phase` runs from 0 to 1 through each push. |
| 0.35 to 0.62 | 1 roll | Rolling on the board, standing. |
| 0.62 to 0.70 | 2 crouch | Down into a crouch, ready for the ollie. |
| 0.70 to 0.80 | 3 air | An ollie: the board lifts by `hop` on a curve, and its nose rises and falls back. |
| 0.80 to 1 | 4 roll out | Rolling out of the landing's crouch. |

Every second cycle (when `s.cycle` is odd), the board also turns once about its length in the air: a kickflip. In that case `s.flip` is an angle from 0 to 2 pi. Position, heading, pitch, hop and crouch are continuous across the edges of the shares. Flip is the exception. On an odd cycle it is 2 pi at the end of the air and 0 after the landing, which is the same pose, one full turn apart.

The path is a ring of `radius` metres. The board starts at the origin, facing +z, and turns toward +x. Its forward direction is (sin `heading`, 0, cos `heading`). Its speed breathes: it is `speed` times (1 plus `breathe` times a cosine that goes round once every `cycle_s` seconds), so it never runs backward while `breathe` is 0.5 or less. `s.lean` is the roll into the turn, in radians, positive toward the middle of the ring.

## When to use it

- A rider or a skateboard in a character animation, where the motion must be a function of the clock.
- A wheeled toy or a character that repeats the same trick cycle.
- Replays, and scrubbing (moving back and forth through a run): jump to any time and get the same pose.
- Not for physics. The path is fixed. A rider who must react to the ground, or a board that the player pushes, needs your own motion on top.

## How to add it

What you need: a clock in seconds since the run began, and your own way to draw the board and the rider (for example, boxes posed with [boxfig](boxfig.md)).

### At load

1. Call `sh4der_skate_init(&p)` on a `sh4der_skate_params_t`. Change `radius`, `speed`, `cycle_s`, `hop` or `breathe` if you need a different run. `breathe` must be 0 to 0.5.

### Each frame

2. Pass `t`, the seconds since the run began, as a number of 0 or more. `sh4der_skate_at(&p, t, &s)` returns 0 and writes nothing for a bad setting, a null pointer, or a negative or non-number `t`.
3. The board: move to `(s.x, s.hop, s.z)`, and turn by `s.heading` about the up axis. For the lean into the turn, tilt the board by a fraction of `s.lean`. The demo tilts by -0.6 times `s.lean`.
4. The deck: tip it nose up by `s.pitch`, and turn it about its length by `s.flip`.
5. The wheels: turn each one by `s.dist` divided by the wheel's radius.
6. The rider: crouch by `s.crouch` (0 standing, 1 deepest). Put the pushing foot where `s.push_amt` and `s.push_phase` say, and the other foot on the board. The legs reach for the feet with a two-bone solve, which bends each leg's two bones so the foot lands where it must (`sh4der_boxfig_ik2` in the demo).

### Code sketch

```c
#include "sh4der_skate.h"

static sh4der_skate_params_t run;
static sh4der_skate_t st;

void skate_load(void) {
    sh4der_skate_init(&run);
}

/* Each frame. t: seconds since the run began. */
void skate_frame(float t) {
    if (!sh4der_skate_at(&run, t, &st))
        return;                                  /* bad setting or time: draw nothing new */

    shz_xmtrx_init_identity();
    shz_xmtrx_translate(st.x, st.hop, st.z);     /* the ground point, lifted in the air */
    shz_xmtrx_rotate_y(st.heading);              /* turn to the way it rolls */
    /* then, with the matrix above: */
    /*   the deck: nose up by st.pitch, turn about its length by st.flip */
    /*   the wheels: turn by st.dist over the wheel's radius */
    /*   the rider: crouch by st.crouch; the pushing foot from st.push_amt and st.push_phase */
    draw_board_and_rider(&st);                   /* your own drawing */
}
```

### Settings that matter

These are the fields of `sh4der_skate_params_t` (set by `sh4der_skate_init`). The cycle shares are macros. The values come from README "The skate effect" and the header.

| Setting | Default | What it does |
|---|---|---|
| `radius` | 3.2 m | Radius of the ring the board rolls round. Must be above 0. |
| `speed` | 2.6 m/s | Mean speed. Must be above 0. |
| `cycle_s` | 6.4 s | Seconds in one trick cycle. Must be above 0. |
| `hop` | 0.32 m | Height of the ollie. Must be 0 or more. |
| `breathe` | 0.25 | How much the speed swells over a cycle. 0 to 0.5. |
| `SH4DER_SKATE_PUSH_END` | 0.35 | Share of the cycle where the three pushes end. |
| `SH4DER_SKATE_ROLL_END` | 0.62 | Share where the rolling ends and the crouch begins. |
| `SH4DER_SKATE_POP` | 0.70 | Share where the board leaves the ground. |
| `SH4DER_SKATE_LAND` | 0.80 | Share where the board lands. |
| `SH4DER_SKATE_PUSHES` | 3 | Number of pushes in the push share. |

## Pitfalls

- **`flip` is an angle, not a count.** It runs from 0 to 2 pi. It is 0 outside the air, and in every cycle with an even `s.cycle`. Do not read it as a number of turns.
- **Pass the time since the run began.** The function is pure, so the time is all it knows. A time that is negative or not a number is refused.
- **Do not keep the result.** Call the function again each frame. A stored `s` from last frame is last frame's pose.
- **The path starts at the origin.** The ring starts at (0, 0), facing +z. Add your own offset to ride somewhere else, and rotate the whole run if the course must face another way.
- **Keep `breathe` at 0.5 or below.** Above 0.5 the call refuses: `sh4der_skate_at` returns 0 and writes nothing.
- **The feet are your job.** The function gives the board's motion and the rider's crouch and push. The legs and feet must reach the board in your own pose. Keep the feet on the deck, or the rider floats.
- **It draws nothing.** Each part is drawn by your own code, with the matrices you build.

## Related

- [Block characters [boxfig]](boxfig.md): the boxes and the two-bone solve the rider is posed with.
- [Shell fur [fur]](fur.md): a fur mohawk on the same rider in the demo.
- [Camera shake [shake]](shake.md): another pure function of the clock, for a camera.
- [Surfaces and materials](../start-here/genre-surfaces-and-materials.md), [What do you want to make?](../start-here/what-do-you-want.md).
