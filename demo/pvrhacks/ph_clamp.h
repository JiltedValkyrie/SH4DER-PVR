/* SH4DER-PVR demo: the PVR hacks disc's colour clamp scene (a neon street at night), no KallistiOS in it

   demo/pvrhacks/ph_clamp.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A neon street at night, driven down on rails: dark blocks of flats with lit windows, neon bands whose light streaks
   the wet road along the kerb, blade signs that stick out over the pavement, lamp posts, cars that pass, an octagon
   moon. The street's polygons go through the colour clamp (include/sh4der_clampblend.h): a floor and a ceiling on
   every colour, chosen by a preset and faded from one preset to the next. The glows are
   screen-blended, so where they overlap they approach white and never clip to a flat patch. The cars' shadows are a
   black layer blended by its alpha, and the clamp's alpha ceiling stops them short of black while its colour floor
   tints them.

   This file holds the scene (built in world space, clipped at the near plane, faded into the haze with distance), the
   screen glows, the clamp presets, and the check's cells and their model: three cases in a 256 x 256 target, each pixel
   worked out by the console's clamp, blend and the frame's pack. ph_s9.c draws it; test/ph_clamp_test.c checks it on
   the host. */

#ifndef PH_CLAMP_H
#define PH_CLAMP_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_clampblend.h"
#include "sh4der_chase.h"
#include "sh4der_sqsend.h"

#define PHC_LOOP_S    24.0f                 /* the drive repeats: the street is PHC_BLOCKS blocks long, and loops */
#define PHC_SPEED     6.0f                  /* metres per second down the street (toward -z) */
#define PHC_BLOCK     16.0f                 /* a block's length */
#define PHC_BLOCKS    9                     /* blocks before the street repeats: PHC_SPEED x PHC_LOOP_S / PHC_BLOCK */
#define PHC_WORLD     (PHC_BLOCK * (float)PHC_BLOCKS)
#define PHC_ROAD_X    6.0f                  /* the road's half width; the kerb is there */
#define PHC_FRONT_X   9.5f                  /* the nearest a building's front comes to the middle of the road */
#define PHC_KERB_H    0.15f
#define PHC_TILE      4.0f                  /* the road's tiles along the street */
#define PHC_AHEAD     112.0f                /* what is built ahead of the eye */
#define PHC_BEHIND    4.0f
#define PHC_HAZE0     30.0f                 /* the haze starts here (metres ahead) and is whole at PHC_HAZE1 */
#define PHC_HAZE1     104.0f
#define PHC_WIN_AHEAD 72.0f                 /* windows are built this far ahead; further on they are lost in the haze */
#define PHC_NEAR_M    0.3f
#define PHC_GLOW_LIFT 0.6f                  /* a glow's depth is this much nearer than its light, so its own wall keeps out of it */
#define PHC_GLOW_SIDES 12u
#define PHC_GLOW_RECS (3u * PHC_GLOW_SIDES + 2u)
#define PHC_GLOW_MAX  96u
#define PHC_RING_SIDES 8u                   /* a pool's or a shadow's corners */
#define PHC_CARS      7u
#define PHC_STARS     28u
#define PHC_V_MAX     6144u
#define PHC_POLY_MAX  1600u
#define PHC_BEAT_S    0.75f                 /* the negative beat: one flash every second beat */

/* the look: a night street in violet, teal and four neons */
#define PHC_C_SKY0    0x07041au             /* the sky, high */
#define PHC_C_SKY1    0x1a0b3cu
#define PHC_C_HAZE    0x46165eu             /* the horizon and the far street */
#define PHC_C_MOON    0xf4eeffu
#define PHC_C_ROAD_A  0x0e0a1cu
#define PHC_C_ROAD_B  0x130e26u
#define PHC_C_DASH    0xd6ccf4u
#define PHC_C_KERB    0x3a3064u
#define PHC_C_WALK_A  0x1c1638u
#define PHC_C_WALK_B  0x221b42u
#define PHC_C_BLD_A   0x1d1240u             /* violet blocks */
#define PHC_C_BLD_B   0x0b2438u             /* teal blocks */
#define PHC_C_WIN_ON  0xffd27au
#define PHC_C_WIN_CY  0x9af4ffu
#define PHC_C_WIN_OFF 0x050309u
#define PHC_C_SHOP    0xc8784cu
#define PHC_C_BOARD   0x0c0618u
#define PHC_C_POLE    0x2a2450u
#define PHC_C_LAMP    0xffd09au
#define PHC_C_SODIUM  0xff9a4au             /* the lamps' light */
#define PHC_C_GLASS   0x0a1222u
#define PHC_C_TYRE    0x050308u

static const uint32_t phc_neon[4] = { 0xff2e88u, 0x22f0ffu, 0xffe83au, 0x8aff3cu };

enum { PHC_P_SKY, PHC_P_WORLD, PHC_P_SHADE, PHC_P_POOL, PHC_P_N };

/* ---- the dials ---- */

enum { PHC_GLOW_SCREEN, PHC_GLOW_ADD, PHC_GLOW_ROULETTE, PHC_GLOWS };
enum { PHC_LAYER_NONE, PHC_LAYER_BRIGHT, PHC_LAYER_NEGATIVE, PHC_LAYERS };

typedef struct { const char *name, *says; uint32_t floor, ceil; } phc_preset_t;

/* the clamp presets: the colour floor lifts every black, the ceiling softens every white; the alpha ceiling is how dark
   a car's shadow may get (255 - alpha ceiling of the street shows through) and the colour floor is its tint */
enum { PHC_CLAMP_OFF, PHC_CLAMP_FILM, PHC_CLAMP_INDIGO, PHC_CLAMP_RED, PHC_CLAMP_FADED, PHC_CLAMPS };
static const phc_preset_t phc_preset[PHC_CLAMPS] = {
    { "CLAMP OFF",    "no floor, no ceiling: black shadows, white clips",       SH4DER_CLAMPBLEND_OPEN_FLOOR, SH4DER_CLAMPBLEND_OPEN_CEIL },
    { "FILM PRINT",   "floor 0.08, ceiling 0.92: no pure black or white",       SH4DER_CLAMPBLEND_FILM_FLOOR, SH4DER_CLAMPBLEND_FILM_CEIL },
    { "INDIGO NIGHT", "floor 34,16,64 per channel: every black is indigo",       0x00221040u, 0xc8fff0dcu },
    { "RED SHADOWS",  "red alone has a floor, 0.3: red shadows and red blacks",  0x004c0000u, 0xe0ffffffu },
    { "FADED PRINT",  "floor 60, ceiling 190: a print left in the sun",          0x003c3446u, 0x99beb8b0u },
};

typedef struct {
    unsigned clamp;                         /* PHC_CLAMP_* */
    unsigned glow;                          /* PHC_GLOW_* */
    unsigned pair;                          /* the roulette's pair: source factor pair / 8, destination factor pair % 8 */
    unsigned layer;                         /* PHC_LAYER_* */
    float level;                            /* the bright pass's level, 0 .. 1 */
} phc_dial_t;

/* the factors' names, as a source factor and as a destination factor */
static const char *const phc_src_name[SH4DER_CLAMPBLEND_FACTORS] = { "0", "1", "STREET", "1-STREET", "GLOW A", "1-GLOW A", "STREET A", "1-STREET A" };
static const char *const phc_dst_name[SH4DER_CLAMPBLEND_FACTORS] = { "0", "1", "GLOW", "1-GLOW", "GLOW A", "1-GLOW A", "STREET A", "1-STREET A" };

/* ---- the frame's polygons ---- */

static struct { sh4der_sqsend_rec_t src[PHC_V_MAX]; sh4der_sqsend_rec_t gap; sh4der_sqsend_rec_t scr[PHC_V_MAX]; } phc_v __attribute__((aligned(32)));
static ph_poly_t phc_poly[PHC_POLY_MAX];
static unsigned  phc_npoly, phc_nv, phc_nv_world, phc_full;
static struct { float eye[3], target[3], horizon, t; sh4der_chase_cam_t cam; shz_mat4x4_t mtx; } phc_f;

/* the screen glows: PHC_GLOW_RECS records each (a core disc then a ring, two strips) */
static sh4der_sqsend_rec_t phc_glow[PHC_GLOW_MAX * PHC_GLOW_RECS] __attribute__((aligned(32)));
static unsigned phc_nglow, phc_glow_skipped;

/* the cars this frame: their middles, for the host test */
static float phc_car[PHC_CARS][2];
static unsigned phc_car_on[PHC_CARS];

static inline uint32_t phc_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float phc_rand_(uint32_t k, uint32_t salt) { return (float)(phc_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

/* a colour times k, held at 255, no alpha */
static inline uint32_t phc_scale_(uint32_t rgb, float k) { return ph_shade(rgb, k) & 0xffffffu; }

/* ---- the camera on its rails ---- */

static inline float phc_loop_t_(float t) { return t - PHC_LOOP_S * sh4der_floor_(t * (1.0f / PHC_LOOP_S)); }

static void phc_camera_(float t) {
    const float tl = phc_loop_t_(t), ez = -PHC_SPEED * tl;
    float s1, c1, s2, c2, d[3];

    sh4der_sincos_(t * (2.0f * PH_PI / 12.0f), &s1, &c1);
    sh4der_sincos_(t * (2.0f * PH_PI / 3.0f), &s2, &c2);
    (void)c1; (void)c2;
    phc_f.t = t;
    phc_f.eye[0] = 0.55f * s1; phc_f.eye[1] = 2.5f + 0.05f * s2; phc_f.eye[2] = ez;
    phc_f.target[0] = 1.4f * s1; phc_f.target[1] = 1.85f; phc_f.target[2] = ez - 24.0f;
    sh4der_chase_cam_look(&phc_f.cam, phc_f.eye, phc_f.target, PH_FOCAL);
    sh4der_chase_cam_matrix(&phc_f.cam, &phc_f.mtx);
    d[0] = phc_f.cam.f[0]; d[1] = 0.0f; d[2] = phc_f.cam.f[2];
    sh4der_norm3_(d);
    phc_f.horizon = 240.0f - PH_FOCAL * sh4der_dot3_(phc_f.cam.u, d) / sh4der_dot3_(phc_f.cam.f, d);
}

/* how far ahead of the eye a point is, along the view */
static inline float phc_ahead_(const float *p) {
    const float d[3] = { p[0] - phc_f.eye[0], p[1] - phc_f.eye[1], p[2] - phc_f.eye[2] };

    return sh4der_dot3_(d, phc_f.cam.f);
}

/* the haze's share at a distance ahead: 0 near, 1 at PHC_HAZE1 and beyond */
static inline float phc_haze_(float ahead) {
    float f;

    ph_smooth_((ahead - PHC_HAZE0) * (1.0f / (PHC_HAZE1 - PHC_HAZE0)), &f);
    return f;
}

/* the colour a corner takes, by its pass and its distance: the world into the haze, a pool and a glow toward black, a
   shade toward no alpha */
static inline uint32_t phc_corner_(unsigned pass, uint32_t argb, float ahead) {
    const float f = phc_haze_(ahead);

    if (pass == PHC_P_WORLD) return 0xff000000u | ph_mix(argb & 0xffffffu, PHC_C_HAZE, f);
    if (pass == PHC_P_SHADE) return ((uint32_t)((float)(argb >> 24) * (1.0f - f) + 0.5f) << 24) | (argb & 0xffffffu);
    return (argb & 0xff000000u) | phc_scale_(argb, 1.0f - f);
}

static inline sh4der_sqsend_rec_t *phc_add_(unsigned pass, unsigned n) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phc_npoly >= PHC_POLY_MAX || phc_nv + n > PHC_V_MAX) { phc_full++; return NULL; }
    phc_poly[phc_npoly].off = (uint16_t)phc_nv; phc_poly[phc_npoly].n = (uint8_t)n; phc_poly[phc_npoly].pass = (uint8_t)pass;
    phc_npoly++;
    v = &phc_v.src[phc_nv];
    phc_nv += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

/* a world polygon of n corners (at most 7), each corner its own colour (argb[i], or argb[0] for all when `one`), cut at
   the near plane, its colours faded by distance */
static void phc_poly_(unsigned pass, unsigned n, const float (*p)[3], const uint32_t *argb, int one) {
    sh4der_chase_vert_t in[SH4DER_CHASE_CLIP_MAX], out[SH4DER_CHASE_CLIP_MAX];
    sh4der_sqsend_rec_t *v;
    unsigned i, m, front = 0u;

    memset(in, 0, sizeof in);
    for (i = 0; i < n; i++) {
        in[i].p[0] = p[i][0]; in[i].p[1] = p[i][1]; in[i].p[2] = p[i][2];
        in[i].u = in[i].v = 0.0f;
        in[i].argb = phc_corner_(pass, argb[one ? 0u : i], phc_ahead_(p[i]));
        front += phc_ahead_(p[i]) >= PHC_NEAR_M;
    }
    if (!front) return;
    m = front == n ? n : sh4der_chase_cam_clip(&phc_f.cam, PHC_NEAR_M, in, n, out);
    if (m < 3u) return;
    v = phc_add_(pass, m);
    if (!v) return;
    for (i = 0; i < m; i++) {
        const sh4der_chase_vert_t *q = front == n ? &in[i] : &out[i];

        v[i].x = q->p[0]; v[i].y = q->p[1]; v[i].z = q->p[2];
        v[i].argb = q->argb;
    }
}

/* a flat quad in one colour */
static inline void phc_quad_(unsigned pass, const float (*q)[3], uint32_t rgb) {
    const uint32_t c = 0xff000000u | rgb;

    phc_poly_(pass, 4u, q, &c, 1);
}

/* an upright quad facing +z (toward the eye) at depth z: x0 .. x1, y0 .. y1 */
static inline void phc_face_z_(float x0, float x1, float y0, float y1, float z, uint32_t rgb) {
    const float q[4][3] = { { x0, y0, z }, { x1, y0, z }, { x1, y1, z }, { x0, y1, z } };

    phc_quad_(PHC_P_WORLD, q, rgb);
}

/* an upright quad in the plane x = x, from z0 to z1, y0 .. y1 */
static inline void phc_face_x_(float x, float z0, float z1, float y0, float y1, uint32_t rgb) {
    const float q[4][3] = { { x, y0, z0 }, { x, y0, z1 }, { x, y1, z1 }, { x, y1, z0 } };

    phc_quad_(PHC_P_WORLD, q, rgb);
}

/* a flat ellipse on the ground at height y round (cx, cz), half axes ax (across) and az (along): a core of `core_k` of
   the size in colour `core`, then a ring of quads out to the rim in colour `rim` */
static void phc_ring_(unsigned pass, float cx, float y, float cz, float ax, float az, float core_k, uint32_t core, uint32_t rim) {
    float ci[PHC_RING_SIDES][3], co[PHC_RING_SIDES][3];
    const uint32_t band[4] = { core, core, rim, rim };
    unsigned i;

    for (i = 0; i < PHC_RING_SIDES; i++) {
        float s, c;

        sh4der_sincos_((float)i * (2.0f * PH_PI / (float)PHC_RING_SIDES), &s, &c);
        ci[i][0] = cx + core_k * ax * c; ci[i][1] = y; ci[i][2] = cz + core_k * az * s;
        co[i][0] = cx + ax * c;          co[i][1] = y; co[i][2] = cz + az * s;
    }
    phc_poly_(pass, 4u, (const float (*)[3])ci, &core, 1);                  /* the core in two halves (8 corners would */
    {                                                                       /* leave no room for the near cut) */
        const float h[5][3] = { { ci[4][0], y, ci[4][2] }, { ci[5][0], y, ci[5][2] }, { ci[6][0], y, ci[6][2] }, { ci[7][0], y, ci[7][2] }, { ci[0][0], y, ci[0][2] } };

        phc_poly_(pass, 5u, h, &core, 1);
    }
    {
        const float h[3][3] = { { ci[0][0], y, ci[0][2] }, { ci[3][0], y, ci[3][2] }, { ci[4][0], y, ci[4][2] } };

        phc_poly_(pass, 3u, h, &core, 1);
    }
    for (i = 0; i < PHC_RING_SIDES; i++) {
        const unsigned j = (i + 1u) % PHC_RING_SIDES;
        const float q[4][3] = { { ci[i][0], y, ci[i][2] }, { ci[j][0], y, ci[j][2] }, { co[j][0], y, co[j][2] }, { co[i][0], y, co[i][2] } };

        phc_poly_(pass, 4u, q, band, 0);
    }
}

/* ---- the screen glows ---- */

/* a glow round the world point p: a core of r0 metres in colour `core`, faded out by r1 metres; nothing when it is
   behind the eye, off the screen or under 3.5 pixels across its rim */
static void phc_glow_(const float *p, float r0, float r1, uint32_t core) {
    float s[3], depth, px0, px1;
    uint32_t c;

    depth = sh4der_chase_cam_point(&phc_f.cam, p, s);
    if (depth < PHC_NEAR_M + PHC_GLOW_LIFT + 0.2f) return;
    px0 = r0 * PH_FOCAL * s[2];
    px1 = r1 * PH_FOCAL * s[2];
    if (px1 < 3.5f || s[0] < -px1 || s[0] > 640.0f + px1 || s[1] < -px1 || s[1] > 480.0f + px1) return;
    if (px0 < 2.0f) px0 = 2.0f;             /* every triangle of the glow then has a screen area the guard keeps */
    if (px1 < px0 + 1.5f) px1 = px0 + 1.5f;
    if (phc_nglow >= PHC_GLOW_MAX) { phc_glow_skipped++; return; }
    c = 0xff000000u | phc_scale_(core, 1.0f - phc_haze_(depth));
    (void)sh4der_clampblend_glow(&phc_glow[phc_nglow * PHC_GLOW_RECS], PHC_GLOW_SIDES, s[0], s[1], px0, px1,
                                 sh4der_recip_pos_(depth - PHC_GLOW_LIFT), c, 0x00000000u);
    phc_nglow++;
}

/* ---- the street ---- */

/* the road, the kerbs and the pavements, tile by tile: the dashes and the tiles' two shades scroll past */
static void phc_build_road_(void) {
    const float ez = phc_f.eye[2];
    int j = (int)sh4der_floor_((ez + PHC_BEHIND) * (1.0f / PHC_TILE)) + 1;
    const int last = (int)sh4der_floor_((ez - PHC_AHEAD) * (1.0f / PHC_TILE));
    unsigned s;

    for (; j > last; j--) {
        const float z0 = (float)j * PHC_TILE, z1 = z0 - PHC_TILE;
        const int odd = j & 1;
        const uint32_t road = odd ? PHC_C_ROAD_A : PHC_C_ROAD_B;

        {
            const float l[4][3] = { { -PHC_ROAD_X, 0.0f, z0 }, { -0.12f, 0.0f, z0 }, { -0.12f, 0.0f, z1 }, { -PHC_ROAD_X, 0.0f, z1 } };
            const float r[4][3] = { { 0.12f, 0.0f, z0 }, { PHC_ROAD_X, 0.0f, z0 }, { PHC_ROAD_X, 0.0f, z1 }, { 0.12f, 0.0f, z1 } };
            const float m[4][3] = { { -0.12f, 0.0f, z0 }, { 0.12f, 0.0f, z0 }, { 0.12f, 0.0f, z1 }, { -0.12f, 0.0f, z1 } };

            phc_quad_(PHC_P_WORLD, l, road);
            phc_quad_(PHC_P_WORLD, r, road);
            phc_quad_(PHC_P_WORLD, m, odd ? PHC_C_DASH : road);
        }
        for (s = 0; s < 2u; s++) {
            const float sg = s ? 1.0f : -1.0f;
            const float walk[4][3] = { { sg * PHC_ROAD_X, PHC_KERB_H, z0 }, { sg * 13.0f, PHC_KERB_H, z0 }, { sg * 13.0f, PHC_KERB_H, z1 }, { sg * PHC_ROAD_X, PHC_KERB_H, z1 } };

            phc_face_x_(sg * PHC_ROAD_X, z0, z1, 0.0f, PHC_KERB_H, PHC_C_KERB);
            phc_quad_(PHC_P_WORLD, walk, odd ? PHC_C_WALK_A : PHC_C_WALK_B);
        }
    }
}

/* one building on side sg (-1 left, +1 right) from z_near to z_far: its street face with windows, a lit shop front, a
   neon band, maybe a blade sign with its glow and its reflection, and its near face */
static void phc_building_(uint32_t key, float sg, float z_near, float z_far) {
    const float xf = PHC_FRONT_X + 1.6f * phc_rand_(key, 1u), h = 9.0f + 20.0f * phc_rand_(key, 2u);
    const uint32_t wall = phc_rand_(key, 3u) < 0.5f ? PHC_C_BLD_A : PHC_C_BLD_B;
    const uint32_t neon = phc_neon[phc_hash_(key * 31u + 7u) & 3u];
    const float x = sg * xf, ahead = phc_f.eye[2] - z_near;
    float y, z;
    unsigned r, c;

    phc_face_x_(x, z_near, z_far, 0.0f, h, wall);
    phc_face_z_(sg < 0.0f ? x - 16.0f : x, sg < 0.0f ? x : x + 16.0f, 0.0f, h, z_near, phc_scale_(wall, 0.62f));
    /* the shop windows at street level, each lit its own way, and a neon band over them */
    for (c = 0, z = z_near - 0.7f; z - 2.4f > z_far + 0.5f; c++, z -= 3.1f)
        phc_face_x_(x - sg * 0.04f, z, z - 2.4f, 0.45f, 2.5f, phc_scale_(PHC_C_SHOP, 0.35f + 0.65f * phc_rand_(key * 131u + c, 4u)));
    if (phc_rand_(key, 5u) < 0.6f) {
        /* the band, and its streak on the wet road: brightest along the kerb, gone 1.8 m out into the road */
        const float zn = z_near - 0.6f, zf = z_far + 0.6f, xk = sg * PHC_ROAD_X, xi = sg * (PHC_ROAD_X - 1.8f);
        const float wet[4][3] = { { xk, 0.01f, zn }, { xk, 0.01f, zf }, { xi, 0.01f, zf }, { xi, 0.01f, zn } };
        const uint32_t glint = 0xff000000u | phc_scale_(neon, 0.45f);
        const uint32_t wc[4] = { glint, glint, 0xff000000u, 0xff000000u };

        phc_face_x_(x - sg * 0.05f, zn, zf, 3.0f, 3.45f, neon);
        phc_poly_(PHC_P_POOL, 4u, wet, wc, 0);
    }
    /* the windows */
    if (ahead < PHC_WIN_AHEAD + PHC_BLOCK)
        for (r = 0, y = 4.6f; r < 6u && y + 1.6f < h - 0.8f; r++, y += 3.0f)
            for (c = 0, z = z_near - 1.4f; z - 1.2f > z_far + 0.6f; c++, z -= 2.6f) {
                const float k = phc_rand_(key * 977u + r * 37u + c, 6u);
                const uint32_t lit = k < 0.34f ? PHC_C_WIN_ON : k < 0.46f ? PHC_C_WIN_CY : PHC_C_WIN_OFF;

                if (phc_f.eye[2] - z > PHC_WIN_AHEAD) continue;
                phc_face_x_(x - sg * 0.04f, z, z - 1.2f, y, y + 1.6f, lit);
            }
    /* a blade sign: a dark board facing the street's end, a neon tube in it, a glow, and its smear on the wet pavement */
    if (phc_rand_(key, 7u) < 0.6f) {
        const float w = 1.0f + 0.7f * phc_rand_(key, 8u), y0 = 3.9f, y1 = y0 + 2.6f + 2.2f * phc_rand_(key, 9u);
        const float xa = x - sg * 0.3f, xb = x - sg * (0.3f + w), zs = z_near - 1.3f;
        const float lo = xa < xb ? xa : xb, hi = xa < xb ? xb : xa, mid = 0.5f * (xa + xb);
        const float glow_at[3] = { mid, 0.5f * (y0 + y1), zs + 0.1f };
        const float smear[4][3] = { { mid - 0.55f, PHC_KERB_H + 0.02f, zs + 7.5f }, { mid + 0.55f, PHC_KERB_H + 0.02f, zs + 7.5f },
                                    { mid + 0.45f, PHC_KERB_H + 0.02f, zs }, { mid - 0.45f, PHC_KERB_H + 0.02f, zs } };
        const uint32_t sm[4] = { 0xff000000u, 0xff000000u, 0xff000000u | phc_scale_(neon, 0.42f), 0xff000000u | phc_scale_(neon, 0.42f) };

        phc_face_z_(lo, hi, y0, y1, zs, PHC_C_BOARD);
        phc_face_z_(lo + 0.16f, hi - 0.16f, y0 + 0.16f, y1 - 0.16f, zs + 0.03f, neon);
        phc_face_z_(lo + 0.38f, hi - 0.38f, y0 + 0.5f, y1 - 0.5f, zs + 0.05f, PHC_C_BOARD);
        phc_poly_(PHC_P_POOL, 4u, smear, sm, 0);
        phc_glow_(glow_at, 0.45f * w, 2.2f + 1.4f * w, phc_scale_(neon, 0.6f));
    }
}

/* the blocks of flats from just behind the eye to PHC_AHEAD, both sides, and a lamp post per block and side */
static void phc_build_blocks_(void) {
    const float ez = phc_f.eye[2];
    int k = (int)sh4der_floor_(-(ez + PHC_BEHIND) * (1.0f / PHC_BLOCK));
    const int last = (int)sh4der_floor_(-(ez - PHC_AHEAD) * (1.0f / PHC_BLOCK));
    unsigned s;

    for (; k <= last; k++) {
        const uint32_t km = (uint32_t)(((k % PHC_BLOCKS) + PHC_BLOCKS) % PHC_BLOCKS);
        const float z0 = -PHC_BLOCK * (float)k, z1 = z0 - PHC_BLOCK;

        for (s = 0; s < 2u; s++) {
            const float sg = s ? 1.0f : -1.0f;
            const uint32_t key = km * 2u + s + 1u;
            const float zl = z0 - 8.0f;                     /* the lamp, mid block */

            if (phc_rand_(key, 11u) < 0.55f) {              /* two buildings with an alley between */
                const float cut = z0 - 6.0f - 4.0f * phc_rand_(key, 12u), gap = 0.6f + 1.2f * phc_rand_(key, 13u);

                phc_building_(key * 4u + 1u, sg, z0, cut);
                phc_building_(key * 4u + 2u, sg, cut - gap, z1);
            } else
                phc_building_(key * 4u + 1u, sg, z0, z1);
            {
                const float xp = sg * 6.55f, xh = sg * 5.25f;
                const float head[3] = { xh, 6.0f, zl };

                phc_face_z_(xp - 0.08f, xp + 0.08f, PHC_KERB_H, 6.25f, zl, PHC_C_POLE);
                phc_face_x_(xp - sg * 0.08f, zl, zl - 0.16f, PHC_KERB_H, 6.25f, phc_scale_(PHC_C_POLE, 0.7f));
                phc_face_z_(sg < 0.0f ? xp : xh, sg < 0.0f ? xh : xp, 6.1f, 6.25f, zl, PHC_C_POLE);
                phc_face_z_(xh - 0.32f, xh + 0.32f, 5.92f, 6.1f, zl + 0.01f, PHC_C_LAMP);
                phc_glow_(head, 0.22f, 1.35f, phc_scale_(PHC_C_SODIUM, 0.5f));
                phc_ring_(PHC_P_POOL, xh, 0.02f, zl, 4.2f, 4.2f, 0.25f, 0xff000000u | phc_scale_(PHC_C_SODIUM, 0.24f), 0xff000000u);
            }
        }
    }
}

/* ---- the cars ---- */

typedef struct { float x, v, z0, sway; uint32_t body; int parked; } phc_car_t;

/* lanes: x below 0 runs away from the eye (toward -z) at the eye's own speed, so those cars keep ahead of it with their
   gap breathing by `sway` metres; above 0 runs toward the eye and passes it. Speeds are whole multiples of PHC_WORLD
   per PHC_LOOP_S, so the street and the cars repeat together */
#define PHC_SWAY_S 12.0f                    /* the gaps breathe once per this many seconds */
static const phc_car_t phc_cars[PHC_CARS] = {
    { -3.35f, -PHC_SPEED, -15.0f, 3.0f, 0xffc21au, 0 }, { -3.35f, -PHC_SPEED, -44.0f, 5.0f, 0xe4e2f0u, 0 },
    { 3.35f,  PHC_SPEED,  -20.0f, 0.0f, 0xe0283cu, 0 }, { 3.35f,  PHC_SPEED,  -70.0f, 0.0f, 0x1ab8d0u, 0 }, { 3.35f, PHC_SPEED, -118.0f, 0.0f, 0xffc21au, 0 },
    { -5.2f,  0.0f,       -60.0f, 0.0f, 0x1ab8d0u, 1 }, { 5.2f,   0.0f,       -91.0f, 0.0f, 0xe4e2f0u, 1 },
};

static void phc_build_car_(unsigned i) {
    const phc_car_t *c = &phc_cars[i];
    const float ez = phc_f.eye[2], tl = phc_loop_t_(phc_f.t);
    float z = c->z0 + c->v * tl, ss, sc;
    const int toward = c->v > 0.0f;         /* its front, and its headlights, face the eye */
    const float x = c->x, hl = 2.1f, hw = 0.9f, sx = x < phc_f.eye[0] ? 1.0f : -1.0f;

    sh4der_sincos_(phc_f.t * (2.0f * PH_PI / PHC_SWAY_S) + c->z0, &ss, &sc);
    (void)sc;
    z += c->sway * ss;
    z -= PHC_WORLD * sh4der_floor_((z - (ez - PHC_AHEAD)) * (1.0f / PHC_WORLD));   /* the copy in the window ahead */
    if (z > ez + 3.0f) z -= PHC_WORLD;
    phc_car[i][0] = x; phc_car[i][1] = z;
    /* drawn while any of it is ahead of the near plane: a passing car is cut by it */
    phc_car_on[i] = z > ez - PHC_AHEAD && z - hl < ez - PHC_NEAR_M;
    if (!phc_car_on[i]) return;
    {
        const float zf2 = z + hl, zb = z - hl, sd = x < phc_f.eye[0] ? x + hw : x - hw;
        const float top[4][3] = { { x - hw, 0.95f, zf2 }, { x + hw, 0.95f, zf2 }, { x + hw, 0.95f, zb }, { x - hw, 0.95f, zb } };
        const float roof[4][3] = { { x - 0.75f, 1.45f, z + 0.7f }, { x + 0.75f, 1.45f, z + 0.7f }, { x + 0.75f, 1.45f, z - 1.2f }, { x - 0.75f, 1.45f, z - 1.2f } };
        const float glass[4][3] = { { x - hw + 0.08f, 0.95f, z + 1.05f }, { x + hw - 0.08f, 0.95f, z + 1.05f }, { x + 0.75f, 1.45f, z + 0.7f }, { x - 0.75f, 1.45f, z + 0.7f } };
        const float cab = x < phc_f.eye[0] ? x + 0.75f : x - 0.75f;
        const float sglass[4][3] = { { sd - sx * 0.08f, 0.95f, z + 1.05f }, { sd - sx * 0.08f, 0.95f, z - 1.6f }, { cab, 1.45f, z - 1.2f }, { cab, 1.45f, z + 0.7f } };
        const uint32_t lamp = toward ? 0xfff2d6u : 0xff1a2eu;
        const float l0[3] = { x - 0.62f, 0.66f, zf2 + 0.05f }, l1[3] = { x + 0.62f, 0.66f, zf2 + 0.05f };

        phc_ring_(PHC_P_SHADE, x, 0.015f, z, 1.35f, 2.75f, 0.5f, 0xe6000000u, 0x00000000u);
        if (toward) phc_ring_(PHC_P_POOL, x, 0.02f, zf2 + 4.2f, 1.7f, 4.2f, 0.2f, 0xff000000u | 0x2e2a22u, 0xff000000u);
        phc_quad_(PHC_P_WORLD, top, c->body);
        phc_face_z_(x - hw, x + hw, 0.3f, 0.95f, zf2, phc_scale_(c->body, 0.72f));
        phc_face_x_(sd, zf2, zb, 0.3f, 0.95f, phc_scale_(c->body, 0.86f));
        phc_quad_(PHC_P_WORLD, glass, PHC_C_GLASS);
        phc_quad_(PHC_P_WORLD, sglass, phc_scale_(PHC_C_GLASS, 1.4f));
        phc_quad_(PHC_P_WORLD, roof, c->body);
        phc_face_z_(x - hw + 0.1f, x + hw - 0.1f, 0.0f, 0.3f, zf2 - 0.1f, PHC_C_TYRE);
        phc_face_x_(sd + sx * 0.02f, zf2 - 0.5f, zf2 - 1.25f, 0.0f, 0.48f, PHC_C_TYRE);
        phc_face_x_(sd + sx * 0.02f, zb + 1.25f, zb + 0.5f, 0.0f, 0.48f, PHC_C_TYRE);
        if (!c->parked) {
            phc_face_z_(x - 0.8f, x - 0.44f, 0.58f, 0.74f, zf2 + 0.02f, lamp);
            phc_face_z_(x + 0.44f, x + 0.8f, 0.58f, 0.74f, zf2 + 0.02f, lamp);
            phc_glow_(l0, 0.16f, toward ? 1.5f : 0.95f, phc_scale_(lamp, toward ? 0.7f : 0.8f));
            phc_glow_(l1, 0.16f, toward ? 1.5f : 0.95f, phc_scale_(lamp, toward ? 0.7f : 0.8f));
        }
    }
}

/* ---- the sky ---- */

static sh4der_sqsend_rec_t *phc_sky_quad_(float y0, float y1, uint32_t top, uint32_t bottom, float z) {
    sh4der_sqsend_rec_t *v = phc_add_(PHC_P_SKY, 4u);

    if (!v) return NULL;
    v[0].x = -8.0f;  v[0].y = y0; v[1].x = 648.0f; v[1].y = y0;
    v[2].x = 648.0f; v[2].y = y1; v[3].x = -8.0f;  v[3].y = y1;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].argb = v[1].argb = 0xff000000u | top;
    v[2].argb = v[3].argb = 0xff000000u | bottom;
    return v;
}

/* the sky in screen space: a gradient down to the haze, the haze below the horizon, the stars and the moon */
static void phc_build_sky_(void) {
    const float h = phc_f.horizon, z = 2.0f * PH_BG_Z;
    const float mx = 500.0f, my = h - 175.0f;
    sh4der_sqsend_rec_t *v;
    unsigned i;

    (void)phc_sky_quad_(-8.0f, h - 150.0f, PHC_C_SKY0, PHC_C_SKY0, z);
    (void)phc_sky_quad_(h - 150.0f, h - 45.0f, PHC_C_SKY0, PHC_C_SKY1, z);
    (void)phc_sky_quad_(h - 45.0f, h, PHC_C_SKY1, PHC_C_HAZE, z);
    (void)phc_sky_quad_(h, 488.0f, PHC_C_HAZE, PHC_C_HAZE, z);
    for (i = 0; i < PHC_STARS; i++) {             /* fixed to the sky: they keep their place as the street goes by */
        const float sx = 640.0f * phc_rand_(i, 21u), sy = h - 60.0f - (h + 10.0f) * phc_rand_(i, 22u), r = 0.8f + 0.9f * phc_rand_(i, 23u);

        if (sy < 2.0f || (sx - mx) * (sx - mx) + (sy - my) * (sy - my) < 60.0f * 60.0f) continue;
        v = phc_add_(PHC_P_SKY, 4u);
        if (!v) return;
        v[0].x = sx - r; v[0].y = sy - r; v[1].x = sx + r; v[1].y = sy - r; v[2].x = sx + r; v[2].y = sy + r; v[3].x = sx - r; v[3].y = sy + r;
        v[0].z = v[1].z = v[2].z = v[3].z = 2.5f * PH_BG_Z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | ph_mix(0xbfb4ffu, 0xffffffu, phc_rand_(i, 24u));
    }
    v = phc_add_(PHC_P_SKY, 8u);                  /* the moon: an octagon */
    if (!v) return;
    for (i = 0; i < 8u; i++) {
        float s, c;

        sh4der_sincos_(((float)i + 0.5f) * (PH_PI / 4.0f), &s, &c);
        v[i].x = mx + 24.0f * c; v[i].y = my + 24.0f * s; v[i].z = 3.0f * PH_BG_Z;
        v[i].argb = 0xff000000u | (i < 4u ? PHC_C_MOON : ph_mix(PHC_C_MOON, 0xb8aee6u, 0.6f));
    }
    if (phc_nglow < PHC_GLOW_MAX) {
        (void)sh4der_clampblend_glow(&phc_glow[phc_nglow * PHC_GLOW_RECS], PHC_GLOW_SIDES, mx, my, 24.0f, 96.0f, 3.5f * PH_BG_Z,
                                     0xff000000u | 0x3c2e66u, 0x00000000u);
        phc_nglow++;
    }
}

/* the frame at time t: the street, the shades and pools, the cars (the first phc_nv_world records, in the world), then
   the sky (screen space); the glows into phc_glow */
static void phc_build(float t) {
    unsigned i;

    phc_npoly = phc_nv = phc_full = phc_nglow = phc_glow_skipped = 0u;
    phc_camera_(t);
    phc_build_road_();
    phc_build_blocks_();
    for (i = 0; i < PHC_CARS; i++) phc_build_car_(i);
    phc_nv_world = phc_nv;
    phc_build_sky_();
}

static void phc_after_project(void) {
    unsigned i;

    for (i = phc_nv_world; i < phc_nv; i++) phc_v.scr[i] = phc_v.src[i];
}

/* the glows' colours times `gain` (the negative beat's pulse), held at 255 */
static void phc_glow_gain(float gain) {
    unsigned i;

    for (i = 0; i < phc_nglow * PHC_GLOW_RECS; i++)
        if (phc_glow[i].argb >> 24) phc_glow[i].argb = 0xff000000u | phc_scale_(phc_glow[i].argb, gain);
}

/* ---- the dials over time ---- */

/* the clamp's registers part way from preset a to preset b (k 0 .. 1), each byte rounded */
static inline void phc_clamp_mix(unsigned a, unsigned b, float k, uint32_t *floor, uint32_t *ceil) {
    const uint32_t fa = phc_preset[a % PHC_CLAMPS].floor, fb = phc_preset[b % PHC_CLAMPS].floor;
    const uint32_t ca = phc_preset[a % PHC_CLAMPS].ceil, cb = phc_preset[b % PHC_CLAMPS].ceil;
    unsigned sh;

    *floor = *ceil = 0u;
    for (sh = 0; sh < 32u; sh += 8u) {
        *floor |= (uint32_t)(sh4der_lerp_((float)((fa >> sh) & 255u), (float)((fb >> sh) & 255u), sh4der_sat_(k)) + 0.5f) << sh;
        *ceil  |= (uint32_t)(sh4der_lerp_((float)((ca >> sh) & 255u), (float)((cb >> sh) & 255u), sh4der_sat_(k)) + 0.5f) << sh;
    }
}

/* 1 on the frames the negative beat flashes: the first 1/30 s of every second beat, never more than once per 1.5 s */
static inline int phc_beat_flash(float t) {
    const float p = t - 2.0f * PHC_BEAT_S * sh4der_floor_(t * (1.0f / (2.0f * PHC_BEAT_S)));

    return p < (1.0f / 30.0f);
}

/* the glows' pulse on the beat: 1.35 on the beat, back to 1 by the next */
static inline float phc_beat_gain(float t) {
    const float p = (t - PHC_BEAT_S * sh4der_floor_(t * (1.0f / PHC_BEAT_S))) * (1.0f / PHC_BEAT_S);

    return 1.0f + 0.35f * (1.0f - p) * (1.0f - p);
}

/* ---- the check: three cases in a 256 x 256 target ---- */

#define PHC_TW        256u
#define PHC_EDGE      0.25f                 /* every edge a quarter pixel past a whole one: no pixel's sample is on one */
#define PHC_CK_FLOOR  0x00301848u           /* the check's floor and ceiling, every channel its own */
#define PHC_CK_CEIL   0xa0c8e8b0u
#define PHC_CK_SUB    0x6080a0u             /* the subtract's level, per channel */
#define PHC_RAMP_N    32u                   /* the clamp case's grey steps */
#define PHC_SCR_N     16u                   /* the screen case's columns and rows */
#define PHC_SUB_COLS  8u
#define PHC_SUB_ROWS  4u

/* the clamp case's three bands: the ramp plain, the ramp through the clamp, the ramp under a black shade through it;
   the screen case: 16 colours across under 16 screen-blended colours down; the subtract case: 32 cells under the
   three layers */
enum { PHC_CK_CLAMP, PHC_CK_SCREEN, PHC_CK_SUB_CASE, PHC_CK_N };

static const float phc_band_y[4] = { 0.0f, 85.0f + PHC_EDGE, 170.0f + PHC_EDGE, (float)PHC_TW };
static uint32_t phc_sub_cell[PHC_SUB_COLS * PHC_SUB_ROWS];

/* grey step i of the ramp: 0 .. 255 */
static inline unsigned phc_ramp(unsigned i) { return (i * 255u + (PHC_RAMP_N - 1u) / 2u) / (PHC_RAMP_N - 1u); }

/* the screen case's colours: under it, column c; over it, row r */
static inline uint32_t phc_scr_under(unsigned c) { return (17u * c) << 16 | (255u - 17u * c) << 8 | ((51u * c + 40u) & 255u); }
static inline uint32_t phc_scr_over(unsigned r)  { return (255u - 17u * r) << 16 | ((17u * r + 128u) & 255u) << 8 | (17u * r); }

/* edge k of n equal parts of the target: the first at 0, the last at its side, the rest a quarter pixel on */
static inline float phc_edge(unsigned k, unsigned n) {
    return k == 0u ? 0.0f : k >= n ? (float)PHC_TW : (float)PHC_TW / (float)n * (float)k + PHC_EDGE;
}

/* which of n equal parts a sample at p falls in */
static inline unsigned phc_part(float p, unsigned n) {
    const float w = (float)PHC_TW / (float)n;
    unsigned i;

    if (p < PHC_EDGE) return 0u;
    i = (unsigned)((p - PHC_EDGE) / w);
    return i >= n ? n - 1u : i;
}

static int phc_init(void) {
    static const uint32_t fixed[][2] = {    /* the extremes the subtract must get right: 0, 255, at s, one over, one under */
        { 0u, 0x000000u }, { 31u, 0xffffffu }, { 7u, 0xff0000u }, { 8u, 0x00ff00u }, { 9u, 0x0000ffu },
        { 16u, PHC_CK_SUB }, { 17u, PHC_CK_SUB + 0x010101u }, { 18u, PHC_CK_SUB - 0x010101u }, { 24u, 0x808080u }, { 25u, 0x7f7f7fu },
    };
    unsigned i;

    ph_strip_init();
    for (i = 0; i < PHC_SUB_COLS * PHC_SUB_ROWS; i++) phc_sub_cell[i] = phc_hash_(i + 2000u) & 0xffffffu;
    for (i = 0; i < sizeof fixed / sizeof fixed[0]; i++) phc_sub_cell[fixed[i][0]] = fixed[i][1];
    return 1;
}

/* the 8-bit colour of pixel (x, y), its sample at +sample, in case ck */
static uint32_t phc_ck_rgb(unsigned ck, unsigned x, unsigned y, float sample) {
    const float px = (float)x + sample, py = (float)y + sample;

    if (ck == PHC_CK_CLAMP) {
        const unsigned g = phc_ramp(phc_part(px, PHC_RAMP_N));
        const uint32_t d = 0xff000000u | g * 0x010101u;
        unsigned b;

        for (b = 0; b < 2u && py >= phc_band_y[b + 1u]; b++) {}
        if (b == 0u) return d & 0xffffffu;
        if (b == 1u) return sh4der_clampblend_clamp(d, PHC_CK_FLOOR, PHC_CK_CEIL) & 0xffffffu;
        return sh4der_clampblend_named(SH4DER_CLAMPBLEND_SHADE, sh4der_clampblend_clamp(0xff000000u, PHC_CK_FLOOR, PHC_CK_CEIL), d) & 0xffffffu;
    }
    if (ck == PHC_CK_SCREEN)
        return sh4der_clampblend_named(SH4DER_CLAMPBLEND_SCREEN, 0xff000000u | phc_scr_over(phc_part(py, PHC_SCR_N)),
                                       0xff000000u | phc_scr_under(phc_part(px, PHC_SCR_N))) & 0xffffffu;
    return sh4der_clampblend_subtract(0xff000000u | phc_sub_cell[phc_part(py, PHC_SUB_ROWS) * PHC_SUB_COLS + phc_part(px, PHC_SUB_COLS)], PHC_CK_SUB) & 0xffffffu;
}

/* the same, packed as the frame packs it with dithering off */
static inline uint16_t phc_ck_model(unsigned ck, unsigned x, unsigned y, float sample) {
    return sh4der_clampblend_565(phc_ck_rgb(ck, x, y, sample));
}

/* which row of cells a pixel row's sample falls in, in case ck: rows with the same key expect the same colours */
static inline unsigned phc_ck_rowkey(unsigned ck, unsigned y, float sample) {
    const float py = (float)y + sample;
    unsigned b;

    if (ck == PHC_CK_CLAMP) {
        for (b = 0; b < 2u && py >= phc_band_y[b + 1u]; b++) {}
        return b;
    }
    return phc_part(py, ck == PHC_CK_SCREEN ? PHC_SCR_N : PHC_SUB_ROWS);
}

/* the expected colours of pixel row y, all PHC_TW of them: every cell is one flat colour, so the model is worked out
   once per cell and copied across it (a read-back compares 65536 pixels; the model runs a few hundred times) */
static void phc_ck_row(unsigned ck, unsigned y, float sample, uint16_t *row) {
    const unsigned n = ck == PHC_CK_CLAMP ? PHC_RAMP_N : ck == PHC_CK_SCREEN ? PHC_SCR_N : PHC_SUB_COLS;
    unsigned x, part = ~0u;
    uint16_t want = 0u;

    for (x = 0; x < PHC_TW; x++) {
        const unsigned p = phc_part((float)x + sample, n);

        if (p != part) { part = p; want = phc_ck_model(ck, x, y, sample); }
        row[x] = want;
    }
}

#endif /* PH_CLAMP_H */
