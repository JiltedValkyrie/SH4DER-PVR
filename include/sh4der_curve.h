/*
    ██████╗██╗   ██╗██████╗ ██╗   ██╗███████╗
   ██╔════╝██║   ██║██╔══██╗██║   ██║██╔════╝
   ██║     ██║   ██║██████╔╝██║   ██║█████╗
   ██║     ██║   ██║██╔══██╗╚██╗ ██╔╝██╔══╝
   ╚██████╗╚██████╔╝██║  ██║ ╚████╔╝ ███████╗
    ╚═════╝ ╚═════╝ ╚═╝  ╚═╝  ╚═══╝  ╚══════╝

   SH4DER-PVR: a curved planet horizon: ground vertices bent down by their squared distance from the eye

   sh4der_curve.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: SH4DER_CURVE_RADIUS (400 m), SH4DER_CURVE_START (20 m) and SH4DER_CURVE_SIDE (1: the horizon curves
               down at both sides of the screen as well as ahead); sh4der_curve_make once a frame with the camera's eye
               and forward, then sh4der_curve_apply_n over the ground's world positions before they are projected
   Do:         keep the start past every flat layer drawn on the ground (a shadow map's square, decals), so they still
               lie on it; bend everything that stands on the ground by the same drop; draw the sky down to the screen's
               bottom edge or at least past the flat horizon, because the bent ground uncovers what is behind it
   Do not:     bend positions that have already been projected; give a start of 0 under a camera low over the ground
               (the ground then falls away right under the eye)
   See:        wiki/effects/curve.md (settings, human guide), README.md "The curve helper"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_curve.h
    \brief   A curved planet horizon: each ground vertex lowered by its squared distance from the eye, so a flat world
             looks like the top of a small planet.

    How it works. The ground is a flat plane, y up. For a point on it at x, z, the distance from the point under the eye
    is split into the part along the camera's level forward direction (ahead) and the part across it (to the side). The
    distance used is d = sqrt(ahead^2 + side x across^2), and the point is lowered by

        drop = (d - start)^2 / (2 radius)     beyond `start`, and 0 nearer than it.

    That is the drop of a sphere of that radius, to a close approximation while d is small next to the radius (at a
    quarter of the radius the two differ by under 2 percent). The ground under and near the camera stays flat, and the
    drop grows smoothly from 0 at the start, with no crease. With `side` 1 the drop is the same in every direction, so
    the horizon bends down toward both sides of the screen, an arc like the edge of a planet. With `side` 0 only the
    distance ahead counts: the far ground falls away but the horizon stays a straight line.

    Use.
      1. Once a frame: sh4der_curve_make(&c, eye, forward, SH4DER_CURVE_RADIUS, SH4DER_CURVE_START, SH4DER_CURVE_SIDE),
         with the camera's eye and its forward direction (any length; only its level part is used).
      2. Before the ground is projected: sh4der_curve_apply_n(&c, xyz, n, stride) over its world positions, or
         sh4der_curve_apply on one point, or y -= sh4der_curve_drop(&c, x, z) in a loop of your own. Do the same for
         anything that stands on the ground (a turret, a tree, a building) at its base.
      3. Project and draw as before.

    The horizon. From an eye `height` metres over the ground, the bent ground can be seen out to sh4der_curve_reach;
    beyond it lies the planet's far side, which must not be drawn (a mesh drawn with no depth test, or translucent,
    would show it over the near side). Stop the ground there, or pull its far vertices onto it with sh4der_curve_hold.
    sh4der_curve_horizon_dir gives the direction to the bent horizon at any angle from the view: project it to find
    where the sky must reach down to, and stand the skyline's mountains and sun on it. sh4der_curve_ray goes the other
    way: a ray from the eye (a screen point followed down) to the flat world point whose bent place it meets, for a
    world map looked up under each pixel.

    The drop depends on the eye, so a vertex's bent place changes as the camera moves: bend a copy every frame, not
    the mesh itself.

    No allocation, no globals. The maths is SH4ZAM through sh4der_core.h (one square root per point beyond the start,
    none nearer). The test is test/curve_test.c.

    Maturity: wiki/features.md
    The effect: a flat world shown as the top of a small planet: the ground falls away with distance and the horizon
                curves.
    Typical use: a flying or racing game over open ground, a planet seen from low orbit, a stylised world map.
    Use it for: a curved horizon with no change to the world's data or its physics: only the drawn positions move.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_CURVE_H
#define SH4DER_CURVE_H

#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SH4DER_CURVE_RADIUS  400.0f     /**< \brief Metres: the planet's radius as it looks. Smaller bends harder. */
#define SH4DER_CURVE_START   20.0f      /**< \brief Metres from the point under the eye where the ground starts to fall. */
#define SH4DER_CURVE_SIDE    1.0f       /**< \brief The weight of the distance across the view: 1 a round planet, 0 a bend ahead only. */

/** \brief One frame's bend: the point under the eye, the level forward direction and the curve. Made by
    sh4der_curve_make. */
typedef struct sh4der_curve {
    float x, z;                         /**< \brief the point under the eye */
    float fx, fz;                       /**< \brief the camera's forward direction on the ground, unit length */
    float k;                            /**< \brief 1 / (2 radius); 0 bends nothing */
    float start, start2;                /**< \brief the start, and its square */
    float side;                         /**< \brief the weight of the distance across the view, 0 .. 1 */
} sh4der_curve_t;

/** \brief Sets one frame's bend from the camera's `eye` and `forward` (any length; its level part is used), the
    planet's `radius` in metres, the `start` distance and the `side` weight (held in 0 .. 1). Returns 1. Returns 0, and
    sets a bend that lowers nothing, when the radius is not above 0 or not a number, the start is below 0 or not a
    number, or the forward direction has no level part (the camera looks straight up or down). */
static inline int sh4der_curve_make(sh4der_curve_t *c, const float eye[3], const float forward[3], float radius, float start,
                                    float side) {
    const float l2 = forward[0] * forward[0] + forward[2] * forward[2];
    float inv;

    c->x = eye[0];
    c->z = eye[2];
    c->fx = 0.0f;
    c->fz = -1.0f;
    c->k = 0.0f;
    c->start = c->start2 = 0.0f;
    c->side = sh4der_finite_(side) ? sh4der_sat_(side) : 0.0f;
    if (!(radius > 0.0f) || !sh4der_finite_(radius) || !(start >= 0.0f) || !sh4der_finite_(start) || !(l2 > 1.0e-8f))
        return 0;
    inv = shz_inv_sqrtf(l2);
    c->fx = forward[0] * inv;
    c->fz = forward[2] * inv;
    c->k = 0.5f * sh4der_recip_pos_(radius);
    c->start = start;
    c->start2 = start * start;
    return 1;
}

/** \brief How far the ground at x, z is lowered, metres: 0 nearer than the start, (d - start)^2 / (2 radius) beyond it. */
static inline float sh4der_curve_drop(const sh4der_curve_t *c, float x, float z) {
    const float dx = x - c->x, dz = z - c->z;
    const float ahead = dx * c->fx + dz * c->fz, across = dz * c->fx - dx * c->fz;
    const float d2 = sh4der_fma_(c->side * across, across, ahead * ahead);
    float e;

    if (!(d2 > c->start2)) return 0.0f;
    e = sh4der_sqrt_(d2) - c->start;
    return c->k * e * e;
}

/** \brief Lowers one world position p (x, y, z) by its drop. */
static inline void sh4der_curve_apply(const sh4der_curve_t *c, float p[3]) {
    p[1] -= sh4der_curve_drop(c, p[0], p[2]);
}

/** \brief Lowers n world positions, each x, y, z at the start of `stride` floats (3 or more): a packed array of
    positions has stride 3, a vertex of eight floats with its position first has stride 8. Only each y is written. */
static inline void sh4der_curve_apply_n(const sh4der_curve_t *c, float *xyz, unsigned n, unsigned stride) {
    unsigned i;

    if (stride < 3u) return;
    for (i = 0; i < n; i++, xyz += stride) xyz[1] -= sh4der_curve_drop(c, xyz[0], xyz[2]);
}

/** \brief How far the ground can be seen from an eye `height` metres over it, in the bend's distance (ahead, and
    across weighted by side): sqrt(2 radius height + start^2). There the line of sight just touches the bent ground;
    beyond it the ground is the planet's far side, hidden behind the near side. Draw the ground out to here and no
    farther. A bend that lowers nothing gives 1e30. */
static inline float sh4der_curve_reach(const sh4der_curve_t *c, float height) {
    if (!(c->k > 0.0f)) return 1.0e30f;
    return sh4der_sqrt_(sh4der_fma_(shz_fmaxf(height, 0.0f), sh4der_recip_pos_(c->k), c->start2));
}

/** \brief Pulls a ground point beyond `reach` (sh4der_curve_reach) back onto it, toward the point under the eye along
    the same direction, so a mesh that runs past the horizon ends along it. Returns 1 when the point was moved. */
static inline int sh4der_curve_hold(const sh4der_curve_t *c, float reach, float *x, float *z) {
    const float dx = *x - c->x, dz = *z - c->z;
    const float ahead = dx * c->fx + dz * c->fz, across = dz * c->fx - dx * c->fz;
    const float d2 = sh4der_fma_(c->side * across, across, ahead * ahead);
    float s;

    if (!(d2 > reach * reach) || !(reach > 0.0f)) return 0;
    s = reach * shz_inv_sqrtf(d2);
    *x = c->x + dx * s;
    *z = c->z + dz * s;
    return 1;
}

/** \brief The direction from an eye `height` metres over the ground to the bent horizon, `azimuth` radians to the
    right of the camera's level forward direction: out[0] and out[2] a unit direction on the ground, out[1] minus the
    tangent of how far the horizon lies below level there. Not of unit length: project it as a direction. The sky
    must reach down to it, and things on the skyline (mountains, a sun) stand on it. With side 1 the horizon lies the
    same angle below level all round; with side under 1 it lies higher at the sides. */
static inline void sh4der_curve_horizon_dir(const sh4der_curve_t *c, float height, float azimuth, float out[3]) {
    float s, co, m, d, e, dip;

    sh4der_sincos_(azimuth, &s, &co);
    out[0] = c->fx * co - c->fz * s;
    out[2] = c->fz * co + c->fx * s;
    out[1] = 0.0f;
    if (!(c->k > 0.0f) || !(height > 0.0f)) return;
    m = sh4der_sqrt_(sh4der_fma_(c->side * s, s, co * co));   /* the bend's distance per metre along this direction */
    d = sh4der_curve_reach(c, height);
    e = d - c->start;
    dip = sh4der_fma_(c->k * e, e, height) * sh4der_recip_pos_(d);
    out[1] = -m * dip;
}

/** \brief A ray from the eye, `height` metres straight over the point under it (the bend's centre), along `dir` (any
    length), against the bent ground: the inverse of the bend, for a screen point followed down to the ground. Returns
    1 and writes the flat world point whose bent place the ray meets: out[0] and out[2] its x and z (look up the
    world's maps and rules there), out[1] its height after the bend, minus the drop (add the ground's height). Returns
    0 when the ray passes over the horizon or does not point down. */
static inline int sh4der_curve_ray(const sh4der_curve_t *c, float height, const float dir[3], float out[3]) {
    const float l2 = dir[0] * dir[0] + dir[2] * dir[2];
    float inv, ux, uz, t, a, b, m, rho, e, disc, bb, cc;

    out[0] = c->x;
    out[1] = 0.0f;
    out[2] = c->z;
    if (!(height > 0.0f)) return 0;
    if (!(l2 > 1.0e-12f)) return dir[1] < 0.0f;   /* straight down: the point under the eye */
    inv = shz_inv_sqrtf(l2);
    ux = dir[0] * inv;
    uz = dir[2] * inv;
    t = -dir[1] * inv;                      /* how far the ray falls per metre along the ground */
    if (!(t > 0.0f)) return 0;
    a = ux * c->fx + uz * c->fz;
    b = uz * c->fx - ux * c->fz;
    m = sh4der_sqrt_(sh4der_fma_(c->side * b, b, a * a));   /* the bend's distance per metre along the ground */
    rho = height * sh4der_recip_pos_(t);    /* where it meets the flat ground */
    if (c->k > 0.0f && m * rho > c->start) {
        /* past the start: k (m rho - start)^2 = t rho - height, the nearer root, in the form that does not cancel */
        bb = sh4der_fma_(2.0f * c->k * m, c->start, t);
        cc = sh4der_fma_(c->k, c->start2, height);
        disc = bb * bb - 4.0f * c->k * m * m * cc;
        if (!(disc >= 0.0f)) return 0;
        rho = 2.0f * cc * sh4der_recip_pos_(bb + sh4der_sqrt_(disc));
        e = m * rho - c->start;
        out[1] = -c->k * e * e;
    }
    out[0] = c->x + ux * rho;
    out[2] = c->z + uz * rho;
    return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_CURVE_H */
