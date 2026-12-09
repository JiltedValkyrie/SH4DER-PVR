/* The Paper Dancers: the fog shaft level's layout (no KallistiOS in it)

   demo/thepaperdancers/pd_world_fog.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A canyon at sunset, flown down its length. The walls stand on both sides of the way. The right wall faces the sun and
   is lit; the left wall is in shade. Every few slabs the left rim has a notch, and a shaft of sunlight falls through it.
   A shaft is a box of light that runs along the way the light falls (the sun's direction reversed, from pd.h), so it
   slants ahead and to the right, down to the floor, and the planes fly through it. pd_world_fog.c draws it, and the fog
   fades each shaft as the planes fly into it.

   The canyon is built in slabs, each FOG_SEG metres long along the way. Slab k has its near edge at z = -FOG_SEG * k,
   and everything about a slab (its wall's height, where its notch is, the tone of its colour) comes from its number
   alone. The same number always gives the same canyon, so nothing is kept from one frame to the next.

   This file holds that layout: which slabs are drawn, the walls and their notches, the boxes of the shafts, which sides
   of a box face the eye, and the tone of each slab's colour. test/pd_world_fog_test.c checks it on the host.

   This header includes pd.h for the sun's direction. pd_script_fog.h is included by pd_script.h after the wave type is
   defined. */

#ifndef PD_WORLD_FOG_H
#define PD_WORLD_FOG_H

#include <stdint.h>
#include "pd.h"

#define FOG_W           6.0f                /* half the canyon's width, to the walls' inner faces, metres */
#define FOG_OUT         5.0f                /* the walls' outer faces stand this far beyond their inner faces */
#define FOG_FLOOR_X     10.0f               /* the floor runs this far out to each side, under the walls */
#define FOG_H           10.0f               /* the rim's height above the floor, metres */
#define FOG_H_VAR       2.5f                /* a slab's rim is higher by up to this, chosen by its number */
#define FOG_NOTCH       3.5f                /* a notch lowers its slab's rim this far */
#define FOG_NOTCH_L     1.6f                /* a notch's extent across the wall: out past the inner face ... */
#define FOG_NOTCH_R     0.8f                /* ... and in past it */
#define FOG_NOTCH_Z     0.8f                /* along the way, a notch stops this far short of its slab's two ends */
#define FOG_SEG         4.0f                /* a slab's length along the way, metres */
#define FOG_SEGS        36u                 /* slabs drawn at once: 144 m of canyon */
#define FOG_SHAFT_EVERY 6                   /* a notch, and a shaft, every this many slabs of the left wall */
#define FOG_SHAFT_UP    5.0f                /* a shaft's box runs this far above its rim, metres */
#define FOG_SHEET_Y0    0.7f                /* the two haze sheets lie this high over the floor */
#define FOG_SHEET_Y1    1.7f
#define FOG_LIT_Y       0.03f               /* a shaft's patch of light lies this high on the floor */

/* the way the light falls: the sun's direction from pd.h, reversed (a unit vector). It runs ahead (-z), down and to the
   right, so each shaft falls the way the planes' shadows fall. */
#define FOG_TRAVEL_X    (-PD_SUN_X)
#define FOG_TRAVEL_Y    (-PD_SUN_Y)
#define FOG_TRAVEL_Z    (-PD_SUN_Z)

/* a notch's box in the rim: x from xl to xr across the canyon, z from zf (the far edge, the smaller z) to zn (the near
   edge), at the rim's height h. The box runs from the rim along FOG_TRAVEL down to the floor. */
typedef struct {
    float xl, xr;
    float zf, zn;
    float h;
} fog_shaft_t;

static inline uint32_t fog_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}

/* a number in 0 .. 1 from a slab number and a salt (a different salt gives a different number for the same slab) */
static inline float fog_rand(uint32_t k, uint32_t salt) {
    return (float)(fog_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f);
}

/* the near edge's z of slab k: slab 0 starts at the origin, each slab after it lies further ahead (more negative z) */
static inline float fog_slab_near(int k) {
    return -FOG_SEG * (float)k;
}

/* the first slab that is drawn for a camera at z = cam_z: the one whose near edge lies just behind the camera */
static inline int fog_first_slab(float cam_z) {
    return (int)sh4der_floor_(-cam_z * (1.0f / FOG_SEG)) - 1;
}

/* 1 when slab k has a notch and a shaft (every FOG_SHAFT_EVERY slabs, counting negative numbers too) */
static inline int fog_has_notch(int k) {
    return ((k % FOG_SHAFT_EVERY) + FOG_SHAFT_EVERY) % FOG_SHAFT_EVERY == 0;
}

/* the inner face of the wall on `side` (-1 for the left wall, +1 for the right) at slab k: a little off the canyon's width */
static inline float fog_wall_x(int k, int side) {
    const float d = fog_rand((uint32_t)k, side > 0 ? 11u : 12u) - 0.5f;

    return (float)side * (FOG_W + 0.7f * d);
}

/* the rim's height on `side` at slab k; only the left rim has notches, so only it is lowered there */
static inline float fog_rim(int k, int side) {
    float h = FOG_H + FOG_H_VAR * fog_rand((uint32_t)k, side > 0 ? 15u : 16u);

    if (side < 0 && fog_has_notch(k)) h -= FOG_NOTCH;
    return h;
}

/* the tone of slab k's colour on `side`: 0.92 .. 1.06, so no two slabs of a wall match exactly */
static inline float fog_tone(int k, int side) {
    return 0.92f + 0.14f * fog_rand((uint32_t)k, side > 0 ? 13u : 14u);
}

/* 1 when slab k has a shaft, and its box in s; 0 for a slab with no notch (s is left alone) */
static inline int fog_shaft(int k, fog_shaft_t *s) {
    const float zn = fog_slab_near(k);

    if (!fog_has_notch(k)) return 0;
    s->xl = fog_wall_x(k, -1) - FOG_NOTCH_L;
    s->xr = fog_wall_x(k, -1) + FOG_NOTCH_R;
    s->zn = zn - FOG_NOTCH_Z;
    s->zf = zn - FOG_SEG + FOG_NOTCH_Z;
    s->h = fog_rim(k, -1);
    return 1;
}

/* the point p moved along the light's way until its height is y */
static inline void fog_along(const float p[3], float y, float out[3]) {
    const float t = sh4der_div_(y - p[1], FOG_TRAVEL_Y);

    out[0] = p[0] + FOG_TRAVEL_X * t;
    out[1] = y;
    out[2] = p[2] + FOG_TRAVEL_Z * t;
}

/* a shaft's box: top[c] at FOG_SHAFT_UP above the rim, bot[c] on the floor, for the rim's four corners in ring order
   (x left, z near; x right, z near; x right, z far; x left, z far). Side c of the box is the quad top[c], top[c+1],
   bot[c+1], bot[c]. */
static inline void fog_shaft_corners(const fog_shaft_t *s, float top[4][3], float bot[4][3]) {
    const float rim[4][3] = {
        { s->xl, s->h, s->zn }, { s->xr, s->h, s->zn }, { s->xr, s->h, s->zf }, { s->xl, s->h, s->zf },
    };
    unsigned c;

    for (c = 0; c < 4u; c++) {
        fog_along(rim[c], s->h + FOG_SHAFT_UP, top[c]);
        fog_along(rim[c], 0.0f, bot[c]);
    }
}

/* 1 when side c of the box faces the eye: the eye lies on the side of its plane that faces away from the box's middle */
static inline int fog_face_visible(const float top[4][3], const float bot[4][3], unsigned c, const float eye[3]) {
    const unsigned c1 = (c + 1u) & 3u;
    const float *a = top[c], *b = top[c1], *d = bot[c];
    const float e[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    const float g[3] = { d[0] - a[0], d[1] - a[1], d[2] - a[2] };
    float mid[3] = { 0.0f, 0.0f, 0.0f }, face[3], out[3], to[3], n[3];
    unsigned i;

    for (i = 0; i < 4u; i++) {
        mid[0] += top[i][0] + bot[i][0];
        mid[1] += top[i][1] + bot[i][1];
        mid[2] += top[i][2] + bot[i][2];
    }
    for (i = 0; i < 3u; i++) {
        mid[i] *= 0.125f;
        face[i] = 0.25f * (a[i] + b[i] + bot[c1][i] + d[i]);
        out[i] = face[i] - mid[i];
        to[i] = eye[i] - a[i];
    }
    sh4der_cross_(e, g, n);
    if (sh4der_dot3_(n, out) < 0.0f) { n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2]; }
    return sh4der_dot3_(n, to) > 0.0f;
}

/* a colour with each channel scaled by tone (0xRRGGBB, each channel held 0 .. 255) */
static inline uint32_t fog_tone_rgb(uint32_t rgb, float tone) {
    uint32_t out = 0u;
    int sh;

    for (sh = 0; sh <= 16; sh += 8) {
        float c = (float)((rgb >> sh) & 255u) * tone;

        c = sh4der_clamp_(c, 0.0f, 255.0f);
        out |= (uint32_t)(c + 0.5f) << sh;
    }
    return out;
}

/* the colour a of the way to b, t from 0 (a) to 1 (b), each channel (0xRRGGBB) */
static inline uint32_t fog_mix(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0u;
    int sh;

    t = sh4der_sat_(t);
    for (sh = 0; sh <= 16; sh += 8) {
        const float ca = (float)((a >> sh) & 255u), cb = (float)((b >> sh) & 255u);

        out |= (uint32_t)(sh4der_fma_(cb - ca, t, ca) + 0.5f) << sh;
    }
    return out;
}

#endif /* PD_WORLD_FOG_H */
