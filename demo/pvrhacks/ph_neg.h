/* SH4DER-PVR demo: the PVR hacks disc's film negatives scene (a harbour at noon), no KallistiOS in it

   demo/pvrhacks/ph_neg.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A harbour at noon: a blue sea under a bright sky, green hills on the far shore, a wooden pier, and five sailing boats
   that bob and drift. Over it one translucent polygon turns the picture into a film negative (include/sh4der_negative.h):
   a full screen, an iris that opens and closes, a wipe from the bottom, or the sea alone.

   This file holds the scene and the check's cells and their model: 32 flat cells in a 256 x 256 target with the layer
   over them, each pixel worked out by the console's blend and the frame's pack. ph_s7.c draws it;
   test/ph_neg_test.c checks it on the host. */

#ifndef PH_NEG_H
#define PH_NEG_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_negative.h"
#include "sh4der_chase.h"
#include "sh4der_sqsend.h"

#define PHN_LOOP_S    36.0f                 /* the boats' drift and the camera's sway repeat */
#define PHN_SHAPE_S   6.0f                  /* the iris and the wipe open and close */
#define PHN_BOATS     5u
#define PHN_Q_M       8.0f                  /* the sea's quads */
#define PHN_SEA_X     64.0f
#define PHN_SEA_Z0    8.0f
#define PHN_SEA_Z1    (-104.0f)
#define PHN_NEAR_M    0.3f
#define PHN_SUN_SIDES 16u
#define PHN_TW        256u                  /* the check's target */
#define PHN_CK_COLS   8u
#define PHN_CK_ROWS   4u
#define PHN_EDGE      0.25f                 /* the check's edges sit a quarter pixel past a whole one: no pixel's sample on one */
#define PHN_PIER_Z0   (-14.0f)              /* the pier's far end; the boats sail beyond it */
#define PHN_BOAT_Z    (-19.0f)              /* the nearest boat's line */
#define PHN_CUT_LIFT  2e-4f                 /* the sea's cut pieces lifted this share nearer, so depth GEQUAL keeps them */
#define PHN_CUT_SLANT 0.35f                 /* the sea's cutting edge leans this many pixels across per pixel down */
#define PHN_CUT_P     512u
#define PHN_CUT_V     2048u

/* the look: noon colours that invert clearly */
#define PHN_C_SEA_N   0x146a96u             /* the sea, near */
#define PHN_C_SEA_F   0x4aa6cfu             /* the sea, far */
#define PHN_C_HAZE    0xc4e6f4u             /* the horizon */
#define PHN_C_SKY0    0x2a74cfu
#define PHN_C_SKY1    0x4b90dcu
#define PHN_C_SKY2    0x7fb3e6u
#define PHN_C_SUN     0xfff3b0u
#define PHN_C_HILL_A  0x3f8f3au
#define PHN_C_HILL_B  0x2b6e33u
#define PHN_C_DECK    0x9a6a3cu
#define PHN_C_DECK_S  0x63401fu
#define PHN_C_SAIL    0xfafaf2u

enum { PHN_P_SKY, PHN_P_HILL, PHN_P_SEA, PHN_P_PIER, PHN_P_BOAT, PHN_P_N };
enum { PHN_SHAPE_FULL, PHN_SHAPE_IRIS, PHN_SHAPE_WIPE, PHN_SHAPE_SEA, PHN_SHAPES };

typedef struct {
    unsigned look;                          /* SH4DER_NEGATIVE_* */
    float a;                                /* the fade's share, 0 .. 1 */
    uint32_t tint;                          /* the mask look's colour */
    unsigned shape;                         /* PHN_SHAPE_* */
    float size;                             /* the iris's and the wipe's opening, 0 .. 1 */
} phn_dial_t;

#define PHN_V_MAX     2048u
#define PHN_POLY_MAX  512u

static struct { sh4der_sqsend_rec_t src[PHN_V_MAX]; sh4der_sqsend_rec_t gap; sh4der_sqsend_rec_t scr[PHN_V_MAX]; } phn_v;
static ph_poly_t phn_poly[PHN_POLY_MAX];
static unsigned  phn_npoly, phn_nv, phn_nv_world, phn_full;
static sh4der_sqsend_rec_t phn_sun[PHN_SUN_SIDES] __attribute__((aligned(32)));
static struct { float eye[3], target[3], horizon; sh4der_chase_cam_t cam; shz_mat4x4_t mtx; } phn_f;
static uint32_t phn_cell[PHN_CK_COLS * PHN_CK_ROWS];
static float    phn_boat[PHN_BOATS][4];     /* each boat's footprint on the water: x0, x1, z0, z1 */
static sh4der_sqsend_rec_t phn_cut[PHN_CUT_V] __attribute__((aligned(32)));
static ph_poly_t phn_cut_poly[PHN_CUT_P];
static unsigned  phn_ncut, phn_ncut_v;

static const uint32_t phn_hull[PHN_BOATS] = { 0xd2342bu, 0xf2f2ec, 0x2348a8u, 0xf0b81eu, 0x1f8a70u };
static const uint32_t phn_sail[PHN_BOATS] = { PHN_C_SAIL, 0xe8402fu, PHN_C_SAIL, 0x2a5fd0u, 0xf6d23au };

static inline uint32_t phn_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float phn_rand_(uint32_t k, uint32_t salt) { return (float)(phn_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

/* ---- set up: the check's cells ---- */

static int phn_init(void) {
    static const uint32_t fixed[][2] = {    /* the extremes every case must get right */
        { 0u, 0x000000u }, { 31u, 0xffffffu }, { 7u, 0xff0000u }, { 8u, 0x00ff00u }, { 9u, 0x0000ffu },
        { 16u, 0x808080u }, { 17u, 0x7f7f7fu }, { 18u, 0x01fe02u }, { 24u, 0x2864b4u }, { 25u, 0xc8e6ffu },
    };
    unsigned i;

    ph_strip_init();
    for (i = 0; i < PHN_CK_COLS * PHN_CK_ROWS; i++) phn_cell[i] = phn_hash_(i + 1000u) & 0xffffffu;
    for (i = 0; i < sizeof fixed / sizeof fixed[0]; i++) phn_cell[fixed[i][0]] = fixed[i][1];
    return 1;
}

/* ---- the camera ---- */

static void phn_camera_(float t) {
    float s, c, d[3];

    sh4der_sincos_(t * (2.0f * PH_PI / PHN_LOOP_S), &s, &c);
    phn_f.eye[0] = 1.5f * s; phn_f.eye[1] = 3.0f + 0.2f * c; phn_f.eye[2] = 10.0f;
    phn_f.target[0] = 0.4f * s; phn_f.target[1] = 0.8f; phn_f.target[2] = -10.0f;
    sh4der_chase_cam_look(&phn_f.cam, phn_f.eye, phn_f.target, PH_FOCAL);
    sh4der_chase_cam_matrix(&phn_f.cam, &phn_f.mtx);
    d[0] = phn_f.cam.f[0]; d[1] = 0.0f; d[2] = phn_f.cam.f[2];
    sh4der_norm3_(d);
    phn_f.horizon = 240.0f - PH_FOCAL * sh4der_dot3_(phn_f.cam.u, d) / sh4der_dot3_(phn_f.cam.f, d);
}

static inline float phn_fade_(float z) {
    float f;

    ph_smooth_((phn_f.eye[2] - z - 14.0f) * (1.0f / (phn_f.eye[2] - PHN_SEA_Z1 - 14.0f)), &f);
    return f;
}

static inline sh4der_sqsend_rec_t *phn_add_(unsigned pass, unsigned n) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phn_npoly >= PHN_POLY_MAX || phn_nv + n > PHN_V_MAX) { phn_full++; return NULL; }
    phn_poly[phn_npoly].off = (uint16_t)phn_nv; phn_poly[phn_npoly].n = (uint8_t)n; phn_poly[phn_npoly].pass = (uint8_t)pass;
    phn_npoly++;
    v = &phn_v.src[phn_nv];
    phn_nv += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

static inline int phn_ahead_(const float *p) {
    const float d[3] = { p[0] - phn_f.eye[0], p[1] - phn_f.eye[1], p[2] - phn_f.eye[2] };

    return sh4der_dot3_(d, phn_f.cam.f) > PHN_NEAR_M;
}

/* a world polygon of n corners in one flat colour (each corner's colour when `rgbs`), skipped when a corner is behind
   the near plane */
static void phn_poly_(unsigned pass, unsigned n, const float (*p)[3], uint32_t rgb, const uint32_t *rgbs) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    for (i = 0; i < n; i++) if (!phn_ahead_(p[i])) return;
    v = phn_add_(pass, n);
    if (!v) return;
    for (i = 0; i < n; i++) {
        v[i].x = p[i][0]; v[i].y = p[i][1]; v[i].z = p[i][2];
        v[i].argb = 0xff000000u | (rgbs ? rgbs[i] : rgb);
    }
}

/* ---- the sea, the pier and the boats ---- */

static inline float phn_wave_(float x, float z, float t) {
    float s1, c1, s2, c2;

    sh4der_sincos_(0.55f * x + 0.9f * t, &s1, &c1);
    sh4der_sincos_(0.4f * z - 1.3f * t + 0.3f * x, &s2, &c2);
    return 0.06f * s1 + 0.05f * s2;
}

/* the sea's colour: near to far by k, then into the haze by f, blended in floats and packed once (a packed colour
   turned back into floats here makes the SH-4 compiler fail at -O3 with fast maths) */
static inline uint32_t phn_sea_rgb_(float k, float f) {
    uint32_t out = 0u;
    unsigned sh;

    for (sh = 0; sh < 24u; sh += 8u) {
        const float n = (float)((PHN_C_SEA_N >> sh) & 255u), fa = (float)((PHN_C_SEA_F >> sh) & 255u), h = (float)((PHN_C_HAZE >> sh) & 255u);

        out |= (uint32_t)(sh4der_lerp_(sh4der_lerp_(n, fa, k), h, f) + 0.5f) << sh;
    }
    return out;
}

static void phn_build_sea_(float t) {
    const unsigned cols = (unsigned)(2.0f * PHN_SEA_X / PHN_Q_M), rows = (unsigned)((PHN_SEA_Z0 - PHN_SEA_Z1) / PHN_Q_M);
    unsigned i, j, c;

    for (j = 0; j < rows; j++)
        for (i = 0; i < cols; i++) {
            const float x0 = -PHN_SEA_X + PHN_Q_M * (float)i, z0 = PHN_SEA_Z0 - PHN_Q_M * (float)j;
            float q[4][3] = { { x0, 0.0f, z0 }, { x0 + PHN_Q_M, 0.0f, z0 }, { x0 + PHN_Q_M, 0.0f, z0 - PHN_Q_M }, { x0, 0.0f, z0 - PHN_Q_M } };
            uint32_t col[4];

            for (c = 0; c < 4u; c++) {
                const float f = phn_fade_(q[c][2]), w = phn_wave_(q[c][0], q[c][2], t), lit = 0.5f + 6.0f * w;

                q[c][1] = w;
                col[c] = phn_sea_rgb_(sh4der_sat_(lit * 0.5f + 0.25f * f), f);
            }
            phn_poly_(PHN_P_SEA, 4u, (const float (*)[3])q, 0u, col);
        }
}

/* a box from (x0, y0, z0) to (x1, y1, z1): its top, its face toward +z and its face toward -x */
static void phn_box_(unsigned pass, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t top, uint32_t side) {
    const float tq[4][3] = { { x0, y1, z1 }, { x1, y1, z1 }, { x1, y1, z0 }, { x0, y1, z0 } };
    const float fq[4][3] = { { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 } };
    const float lq[4][3] = { { x0, y0, z0 }, { x0, y0, z1 }, { x0, y1, z1 }, { x0, y1, z0 } };

    phn_poly_(pass, 4u, tq, top, NULL);
    phn_poly_(pass, 4u, fq, side, NULL);
    phn_poly_(pass, 4u, lq, ph_shade(side, 0.8f) & 0xffffffu, NULL);
}

static void phn_build_pier_(void) {
    float z;

    phn_box_(PHN_P_PIER, -4.6f, 0.45f, PHN_PIER_Z0, -2.6f, 0.7f, 6.0f, PHN_C_DECK, PHN_C_DECK_S);
    for (z = PHN_PIER_Z0 + 0.5f; z < 6.0f; z += 4.5f) {               /* the posts */
        phn_box_(PHN_P_PIER, -4.75f, -0.2f, z - 0.15f, -4.45f, 1.1f, z + 0.15f, PHN_C_DECK_S, ph_shade(PHN_C_DECK_S, 0.85f) & 0xffffffu);
        phn_box_(PHN_P_PIER, -2.75f, -0.2f, z - 0.15f, -2.45f, 1.1f, z + 0.15f, PHN_C_DECK_S, ph_shade(PHN_C_DECK_S, 0.85f) & 0xffffffu);
    }
}

/* each boat side on to the camera: a hull that narrows to its keel, a deck, a mast and a sail in two halves */
static void phn_build_boats_(float t) {
    unsigned b;

    for (b = 0; b < PHN_BOATS; b++) {
        const float z = PHN_BOAT_Z - 6.5f * (float)b - 2.0f * phn_rand_(b, 61u), len = 2.2f + 1.2f * phn_rand_(b, 62u);
        const float span = 34.0f + 10.0f * (float)b, speed = (b & 1u) ? -1.0f : 1.0f;
        float x = phn_rand_(b, 63u) * span + speed * t * (span / PHN_LOOP_S) * 2.0f;
        float bob, s, c;

        x = x - span * sh4der_floor_(x / span) - 0.5f * span + 3.0f;
        sh4der_sincos_(t * (1.6f + 0.3f * (float)b) + (float)b, &s, &c);
        bob = 0.08f * s;
        {
            const float y0 = -0.15f + bob, y1 = 0.45f + bob, h = 0.5f * len;
            const float hull[4][3] = { { x - 0.7f * h, y0, z }, { x + 0.75f * h, y0, z }, { x + h, y1, z }, { x - h, y1, z } };
            const float deck[4][3] = { { x - h, y1, z }, { x + h, y1, z }, { x + h, y1, z - 0.9f }, { x - h, y1, z - 0.9f } };
            const float mast = 2.6f + 0.8f * phn_rand_(b, 64u), lean = 0.06f * c;
            const float sail_a[3][3] = { { x - 0.05f, y1 + 0.15f, z - 0.45f }, { x - 0.05f + lean, y1 + mast, z - 0.45f }, { x - 0.85f * h, y1 + 0.15f, z - 0.45f } };
            const float sail_b[3][3] = { { x + 0.05f, y1 + 0.3f, z - 0.45f }, { x + 0.05f + lean, y1 + 0.9f * mast, z - 0.45f }, { x + 0.8f * h, y1 + 0.3f, z - 0.45f } };
            const float pole[4][3] = { { x - 0.05f, y1, z - 0.45f }, { x + 0.05f, y1, z - 0.45f }, { x + 0.05f + lean, y1 + mast, z - 0.45f }, { x - 0.05f + lean, y1 + mast, z - 0.45f } };

            phn_boat[b][0] = x - h; phn_boat[b][1] = x + h; phn_boat[b][2] = z - 0.9f; phn_boat[b][3] = z;
            phn_poly_(PHN_P_BOAT, 4u, hull, phn_hull[b], NULL);
            phn_poly_(PHN_P_BOAT, 4u, deck, ph_shade(PHN_C_DECK, 1.1f) & 0xffffffu, NULL);
            phn_poly_(PHN_P_BOAT, 4u, pole, 0x5a3a1eu, NULL);
            phn_poly_(PHN_P_BOAT, 3u, sail_a, phn_sail[b], NULL);
            phn_poly_(PHN_P_BOAT, 3u, sail_b, ph_shade(phn_sail[b], 0.86f) & 0xffffffu, NULL);
        }
    }
}

/* the sky in screen-space bands, the hills along the horizon and the sun */
static void phn_build_sky_(void) {
    static const uint32_t band[4] = { PHN_C_HAZE, PHN_C_SKY2, PHN_C_SKY1, PHN_C_SKY0 };
    static const float edge[5] = { 0.0f, 26.0f, 70.0f, 150.0f, 900.0f };
    const float h = phn_f.horizon, z = 2.0f * PH_BG_Z;
    sh4der_sqsend_rec_t *v;
    unsigned b;

    for (b = 0; b < 4u; b++) {
        const float y1 = h - edge[b], y0 = h - edge[b + 1u];

        if (y1 <= -8.0f) break;
        v = phn_add_(PHN_P_SKY, 4u);
        if (!v) return;
        v[0].x = -8.0f;  v[0].y = y0 < -8.0f ? -8.0f : y0;
        v[1].x = 648.0f; v[1].y = v[0].y;
        v[2].x = 648.0f; v[2].y = y1;
        v[3].x = -8.0f;  v[3].y = y1;
        v[0].z = v[1].z = v[2].z = v[3].z = z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | band[b];
    }
    v = phn_add_(PHN_P_SKY, 4u);
    if (!v) return;
    v[0].x = -8.0f; v[0].y = h; v[1].x = 648.0f; v[1].y = h; v[2].x = 648.0f; v[2].y = 488.0f; v[3].x = -8.0f; v[3].y = 488.0f;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | PHN_C_HAZE;
    for (b = 0; b < 9u; b++) {               /* the hills: a lit face and a shaded face either side of each top */
        const float cx = -40.0f + 90.0f * (float)b + 30.0f * phn_rand_(b, 71u), w = 50.0f + 40.0f * phn_rand_(b, 72u);
        const float top = h - 12.0f - 26.0f * phn_rand_(b, 73u), base = h + 1.0f;
        unsigned f;

        for (f = 0; f < 2u; f++) {
            v = phn_add_(PHN_P_HILL, 3u);
            if (!v) return;
            v[0].x = f ? cx : cx - w; v[0].y = base;
            v[1].x = cx;              v[1].y = top;
            v[2].x = f ? cx + w : cx; v[2].y = base;
            v[0].z = v[1].z = v[2].z = 3.0f * PH_BG_Z;
            v[0].argb = v[1].argb = v[2].argb = 0xff000000u | ph_mix(f ? PHN_C_HILL_B : PHN_C_HILL_A, PHN_C_HAZE, 0.25f);
        }
    }
    (void)sh4der_negative_iris(phn_sun, PHN_SUN_SIDES, 470.0f, h - 150.0f, 26.0f, 2.5f * PH_BG_Z, 0xff000000u | PHN_C_SUN);
}

/* the frame at time t: the world (the first phn_nv_world records), then the sky and the hills (screen space) */
static void phn_build(float t) {
    phn_npoly = phn_nv = phn_full = 0u;
    phn_camera_(t);
    phn_build_sea_(t);
    phn_build_pier_();
    phn_build_boats_(t);
    phn_nv_world = phn_nv;
    phn_build_sky_();
}

static void phn_after_project(void) {
    unsigned i;

    for (i = phn_nv_world; i < phn_nv; i++) phn_v.scr[i] = phn_v.src[i];
}

/* the iris's radius and the wipe's height in pixels for an opening of 0 .. 1 */
static inline float phn_iris_r(float size) { return 12.0f + 400.0f * sh4der_sat_(size); }
static inline float phn_wipe_h(float size) { return 480.0f * sh4der_sat_(size); }

/* the sea's cutting edge for an opening of 0 .. 1: a slanted line that sweeps from off the left of the screen to off the
   right; a point is inside when x + PHN_CUT_SLANT (y - 240) is at most this */
static inline float phn_cut_edge(float size) { return -100.0f + 840.0f * sh4der_sat_(size); }

/* one screen triangle cut to the inside of the edge, appended as one polygon of 3 or 4 corners in loop order, every
   corner in the triangle's own plane (1/w is linear across the screen), lifted PHN_CUT_LIFT nearer */
static void phn_cut_tri_(const sh4der_sqsend_rec_t *a, const sh4der_sqsend_rec_t *b, const sh4der_sqsend_rec_t *c, float edge, uint32_t argb) {
    const sh4der_sqsend_rec_t *p[3] = { a, b, c };
    float d[3];
    sh4der_sqsend_rec_t *o;
    unsigned i, n = 0u;

    for (i = 0; i < 3u; i++) d[i] = edge - (p[i]->x + PHN_CUT_SLANT * (p[i]->y - 240.0f));
    if (d[0] < 0.0f && d[1] < 0.0f && d[2] < 0.0f) return;
    if (phn_ncut >= PHN_CUT_P || phn_ncut_v + 4u > PHN_CUT_V) { phn_full++; return; }
    o = &phn_cut[phn_ncut_v];
    for (i = 0; i < 3u; i++) {
        const unsigned j = (i + 1u) % 3u;

        if (d[i] >= 0.0f) o[n++] = *p[i];
        if ((d[i] >= 0.0f) != (d[j] >= 0.0f)) {
            const float k = d[i] / (d[i] - d[j]);

            o[n] = *p[i];
            o[n].x = p[i]->x + k * (p[j]->x - p[i]->x);
            o[n].y = p[i]->y + k * (p[j]->y - p[i]->y);
            o[n].z = p[i]->z + k * (p[j]->z - p[i]->z);
            n++;
        }
    }
    for (i = 0; i < n; i++) { o[i].z *= 1.0f + PHN_CUT_LIFT; o[i].argb = argb; o[i].flags = PH_CMD_VERTEX; }
    phn_cut_poly[phn_ncut].off = (uint16_t)phn_ncut_v; phn_cut_poly[phn_ncut].n = (uint8_t)n; phn_cut_poly[phn_ncut].pass = 0u;
    phn_ncut++;
    phn_ncut_v += n;
}

/* the sea's polygons on screen (after projection), each cut along its strip's diagonal into its two triangles and each
   triangle cut to the inside of `edge` (phn_cut_edge): the sea-only layer's polygons, at the sea's own depth */
static void phn_cut_sea(float edge, uint32_t argb) {
    unsigned i;

    phn_ncut = phn_ncut_v = 0u;
    for (i = 0; i < phn_npoly; i++) {
        const sh4der_sqsend_rec_t *q = &phn_v.scr[phn_poly[i].off];

        if (phn_poly[i].pass != PHN_P_SEA || phn_poly[i].n != 4u) continue;
        phn_cut_tri_(&q[0], &q[1], &q[3], edge, argb);   /* the strip 0, 1, 3, 2: triangles 0 1 3 and 1 3 2 */
        phn_cut_tri_(&q[1], &q[2], &q[3], edge, argb);
    }
}

/* the opening the shapes take at time t when nobody holds them: open, close, open */
static inline float phn_size_at(float t) {
    float s, c;

    sh4der_sincos_(t * (2.0f * PH_PI / PHN_SHAPE_S), &s, &c);
    (void)s;
    return 0.5f - 0.5f * c;
}

/* ---- the check: 32 flat cells under the layer ---- */

/* the three cases: the layer over the whole target; three bands of the fade; the mask look over the left half and red
   alone over the right */
enum { PHN_CK_FULL, PHN_CK_FADE, PHN_CK_SPLIT, PHN_CK_N };

static const float phn_band_y[4] = { 0.0f, 96.0f + PHN_EDGE, 160.0f + PHN_EDGE, 256.0f };
static const float phn_band_a[3] = { 0.25f, 0.5f, 0.75f };

/* cell (i, j)'s rectangle */
static inline void phn_cell_rect(unsigned i, unsigned j, float *x0, float *y0, float *x1, float *y1) {
    const float w = (float)PHN_TW / (float)PHN_CK_COLS, h = (float)PHN_TW / (float)PHN_CK_ROWS;

    *x0 = i ? w * (float)i + PHN_EDGE : 0.0f;
    *x1 = i + 1u < PHN_CK_COLS ? w * (float)(i + 1u) + PHN_EDGE : (float)PHN_TW;
    *y0 = j ? h * (float)j + PHN_EDGE : 0.0f;
    *y1 = j + 1u < PHN_CK_ROWS ? h * (float)(j + 1u) + PHN_EDGE : (float)PHN_TW;
}

/* the model of pixel (x, y), its sample at +sample: the cell's colour, the case's layer over it, packed */
static uint16_t phn_ck_model(unsigned ck, unsigned x, unsigned y, float sample) {
    const float px = (float)x + sample, py = (float)y + sample;
    const float w = (float)PHN_TW / (float)PHN_CK_COLS, h = (float)PHN_TW / (float)PHN_CK_ROWS;
    unsigned i = (unsigned)((px - PHN_EDGE) / w), j = (unsigned)((py - PHN_EDGE) / h), b;
    uint32_t d;

    if (px < PHN_EDGE) i = 0u;
    if (py < PHN_EDGE) j = 0u;
    if (i >= PHN_CK_COLS) i = PHN_CK_COLS - 1u;
    if (j >= PHN_CK_ROWS) j = PHN_CK_ROWS - 1u;
    d = phn_cell[j * PHN_CK_COLS + i];
    if (ck == PHN_CK_FULL) return sh4der_negative_565(sh4der_negative_rgb(0xffffffu, d, 0));
    if (ck == PHN_CK_FADE) {
        for (b = 0; b < 2u && py >= phn_band_y[b + 1u]; b++) {}
        return sh4der_negative_565(sh4der_negative_rgb(sh4der_negative_argb(SH4DER_NEGATIVE_FADE, phn_band_a[b], 0u), d, 1));
    }
    if (px < 128.0f + PHN_EDGE) return sh4der_negative_565(sh4der_negative_rgb(SH4DER_NEGATIVE_ORANGE, d, 0));
    return sh4der_negative_565(sh4der_negative_rgb(0xff0000u, d, 1));
}

#endif /* PH_NEG_H */
