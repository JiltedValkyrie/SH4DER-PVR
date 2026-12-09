/* SH4DER-PVR demo: the PVR hacks disc's third scene (toy blocks on a conveyor at noon), no KallistiOS in it

   demo/pvrhacks/ph_blocks.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   Sixty-four toy blocks ride a conveyor toward the camera under a high sun. Every so often each one hops, turns a quarter
   turn in the air and rocks as it lands. The SH-4 never works out a face's light: each frame it sends one quad a block
   through the PVR's bump unit (include/sh4der_bumplit.h), with the sun turned into the
   block's own frame, and the unit lights the block's five upper faces, one pixel each, into a 64 x 64 render target. The faces on screen are textured
   with that picture, each at the middle of its pixel, the block's paint as the vertex colour.

   This file holds the blocks' motion, the conveyor, the ground and the sky, the bump texture, the light quads, the model
   of what the target then holds, and the true half-Lambert light it is measured against. ph_s3.c draws it;
   test/ph_blocks_test.c checks it on the host. */

#ifndef PH_BLOCKS_H
#define PH_BLOCKS_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_bumplit.h"
#include "sh4der_chase.h"
#include "sh4der_normalmap.h"
#include "sh4der_sqsend.h"

#define PHB_N         64u                   /* blocks */
#define PHB_TW        32u                   /* the bump texture's side */
#define PHB_RT        64u                   /* the render target's side: its top left 32 x 16 pixels are used */
#define PHB_LANES     8u
#define PHB_LANE_W    1.6f
#define PHB_Z_FAR     (-12.0f)              /* where blocks come onto the belt */
#define PHB_BELT_L    18.0f                 /* and travel this far before they leave it, under the camera */
#define PHB_SPEED     1.2f                  /* metres a second toward the camera */
#define PHB_HOP_S     2.4f                  /* each block hops once in this long */
#define PHB_HOP_T     0.6f                  /* a hop lasts this long */
#define PHB_HOP_H     0.9f                  /* and rises this high */
#define PHB_LOOP_S    (PHB_BELT_L / PHB_SPEED)
#define PHB_NEAR_M    0.3f
#define PHB_BELT_HW   6.6f                  /* the belt's half width */

/* a block's texels, one a face, in a row of eight from its patch's corner */
enum { PHB_F_TOP, PHB_F_PX, PHB_F_PZ, PHB_F_NX, PHB_F_NZ, PHB_F_BOTTOM, PHB_F_N };
#define PHB_UP        5u                    /* the upper faces: one bump quad */
/* the passes */
enum { PHB_P_SKY, PHB_P_GROUND, PHB_P_BELT, PHB_P_BLOCK, PHB_P_BLOB, PHB_P_N };

/* ---- the look: noon, primary paint ---- */
#define PHB_C_SKY0    0x4f8fe0u             /* the top of the sky */
#define PHB_C_SKY1    0x77aef0u
#define PHB_C_SKY2    0xa5cdf6u
#define PHB_C_SKY3    0xd4e8fbu             /* the horizon */
#define PHB_C_SAND_A  0xe9d6a0u
#define PHB_C_SAND_B  0xe1cc92u
#define PHB_C_HAZE    0xdfe9f2u
#define PHB_C_SLAT_A  0x3c4150u
#define PHB_C_SLAT_B  0x4b5263u
#define PHB_C_RAIL    0xff8c32u
static const uint32_t phb_paint_rgb[6] = { 0xe63946u, 0xffcf3fu, 0x2f6fdeu, 0x3aa655u, 0xf4efe6u, 0xff8c32u };

/* the face corners in the block's frame (signs of the half size), each face a loop that turns the same way seen from outside */
static const signed char phb_corner[PHB_UP][4][3] = {
    { { -1, 1, -1 }, { -1, 1, 1 }, { 1, 1, 1 }, { 1, 1, -1 } },        /* top */
    { { 1, -1, -1 }, { 1, 1, -1 }, { 1, 1, 1 }, { 1, -1, 1 } },        /* +x */
    { { -1, -1, 1 }, { 1, -1, 1 }, { 1, 1, 1 }, { -1, 1, 1 } },        /* +z */
    { { -1, -1, -1 }, { -1, -1, 1 }, { -1, 1, 1 }, { -1, 1, -1 } },    /* -x */
    { { -1, -1, -1 }, { -1, 1, -1 }, { 1, 1, -1 }, { 1, -1, -1 } },    /* -z */
};
static const float phb_normal[PHB_F_N][3] = {
    { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { -1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, -1.0f, 0.0f },
};

/* ---- the frame ---- */
typedef struct {
    float h, lift;                          /* the light's strength and lift (sh4der_bumplit_word) */
    int spin;                               /* each block lit from its own direction */
    unsigned steps;                         /* the fixed sun's height in each block's frame rounded to this many steps (0: not rounded) */
    int smooth;                             /* the faces' coordinates across two pixels, for a filtered target */
} phb_dial_t;

typedef struct {
    int on;                                 /* on the belt, big enough to draw */
    float c[3], s, m[9];                    /* centre, half size, turn (block to world, rows first) */
    float lift_y;                           /* the hop's height */
    float l[3];                             /* the sun in the block's frame */
    uint32_t paint, word, bottom;           /* the paint, the upper faces' light word, the bottom's */
} phb_block_t;

typedef struct {
    float eye[3], target[3], horizon;
    sh4der_chase_cam_t cam;
    shz_mat4x4_t mtx;
    phb_block_t b[PHB_N];
} phb_frame_t;

#define PHB_V_MAX     4096u
#define PHB_POLY_MAX  1024u

static uint16_t phb_bump[PHB_TW * PHB_TW] __attribute__((aligned(32)));   /* twiddled */
static float    phb_sun[3];
static struct { ksma_sqsend_rec_t src[PHB_V_MAX]; ksma_sqsend_rec_t gap; ksma_sqsend_rec_t scr[PHB_V_MAX]; } phb_v;
static ph_poly_t phb_poly[PHB_POLY_MAX];
static unsigned  phb_npoly, phb_nv, phb_full;
static phb_frame_t phb_f;

/* ---- the target's layout: four blocks a row, eight texels each ---- */

static inline void phb_patch(unsigned k, unsigned *x, unsigned *y) { *x = (k & 3u) * 8u; *y = k >> 2; }
static inline unsigned phb_target_rows(void) { return PHB_N / 4u; }

/* ---- set up: the bump texture and the sun ---- */

static int phb_init(void) {
    unsigned k, f;

    ph_strip_init();
    phb_sun[0] = -0.45f; phb_sun[1] = 0.84f; phb_sun[2] = 0.30f;
    sh4der_norm3_(phb_sun);
    memset(phb_bump, 0, sizeof phb_bump);
    for (k = 0; k < PHB_N; k++) {
        unsigned x, y;

        phb_patch(k, &x, &y);
        for (f = 0; f < PHB_F_N; f++) phb_bump[sh4der_normalmap_twiddle(x + f, y)] = sh4der_bumplit_texel(phb_normal[f]);
    }
    for (k = 0; k < PHB_V_MAX; k++) { phb_v.src[k].flags = PH_CMD_VERTEX; phb_v.src[k].oargb = 0u; }
    return phb_target_rows() <= PHB_TW;
}

/* ---- the motion: a pure function of the time ---- */

static inline uint32_t phb_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float phb_rand_(uint32_t k, uint32_t salt) { return (float)(phb_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

/* block k at time t: centre, half size, turn, hop height */
static void phb_pose_(float t, unsigned k, phb_block_t *b) {
    const unsigned lane = k % PHB_LANES, row = k / PHB_LANES;
    const float z0 = (float)row * (PHB_BELT_L / (float)(PHB_N / PHB_LANES)) + phb_rand_(k, 1u) * 0.6f;
    const float run = z0 + PHB_SPEED * t;
    const float z = PHB_Z_FAR + (run - PHB_BELT_L * sh4der_floor_(run * (1.0f / PHB_BELT_L)));
    const float ph = phb_rand_(k, 2u) * PHB_HOP_S, u = (t + ph) * (1.0f / PHB_HOP_S);
    const float n = sh4der_floor_(u), frac = (u - n) * PHB_HOP_S;
    float grow, turn, hop = 0.0f, rock = 0.0f, sy, cy, sr, cr, yaw;

    b->s = 0.28f + 0.14f * phb_rand_(k, 3u);   /* turned, at most 1.19 m across: lanes and rows keep them apart */
    ph_smooth_((z - PHB_Z_FAR) * 0.5f, &grow);     /* grows as it comes onto the belt */
    b->s *= grow;
    if (frac < PHB_HOP_T) {
        const float a = frac * (1.0f / PHB_HOP_T);

        hop = 4.0f * a * (1.0f - a) * PHB_HOP_H;
        ph_smooth_(a, &turn);
    } else {
        const float after = frac - PHB_HOP_T;

        turn = 1.0f;
        rock = 0.32f * sh4der_exp_(-4.0f * after) * shz_sinf(11.0f * after);
    }
    yaw = phb_rand_(k, 4u) * 6.2831853f + (n + turn) * (0.5f * PH_PI);
    b->lift_y = hop;
    b->c[0] = ((float)lane - 3.5f) * PHB_LANE_W + (phb_rand_(k, 5u) - 0.5f) * 0.2f;
    b->c[1] = b->s + hop;
    b->c[2] = z;
    sh4der_sincos_(yaw, &sy, &cy);
    sh4der_sincos_(rock, &sr, &cr);
    /* m = Ry(yaw) Rx(rock): the block rocks about its own x, then turns; Ry takes +x toward +z */
    b->m[0] = cy;  b->m[1] = -sy * sr; b->m[2] = -sy * cr;
    b->m[3] = 0.0f; b->m[4] = cr;      b->m[5] = -sr;
    b->m[6] = sy;  b->m[7] = cy * sr;  b->m[8] = cy * cr;
    b->paint = 0xff000000u | phb_paint_rgb[phb_hash_(k + 77u) % 6u];
    b->on = b->s > 0.02f;
}

static inline void phb_mul_(const float m[9], const float v[3], float out[3]) {
    out[0] = m[0] * v[0] + m[1] * v[1] + m[2] * v[2];
    out[1] = m[3] * v[0] + m[4] * v[1] + m[5] * v[2];
    out[2] = m[6] * v[0] + m[7] * v[1] + m[8] * v[2];
}

static inline void phb_mul_t_(const float m[9], const float v[3], float out[3]) {
    out[0] = m[0] * v[0] + m[3] * v[1] + m[6] * v[2];
    out[1] = m[1] * v[0] + m[4] * v[1] + m[7] * v[2];
    out[2] = m[2] * v[0] + m[5] * v[1] + m[8] * v[2];
}

/* the light words of block b: the sun turned into its frame, then rounded and spun as the dials say */
static void phb_light_(unsigned k, phb_block_t *b, const phb_dial_t *d) {
    float e, q, below;

    phb_mul_t_(b->m, phb_sun, b->l);
    sh4der_bumplit_angles(b->l, &e, &q);
    if (d->steps) {
        const float step = 0.5f * PH_PI / (float)d->steps;

        e = sh4der_floor_(e / step + 0.5f) * step;
    }
    if (d->spin) q += phb_rand_(k, 6u) * 6.2831853f;
    b->word = sh4der_bumplit_word(d->h, d->lift, e, q);
    below = 1.0f - d->h + d->lift - d->h * shz_sinf(e);   /* the bottom: N.L is -sin e */
    b->bottom = sh4der_bumplit_flat(below);
}

/* ---- the camera ---- */

static void phb_camera_(float t) {
    float s, c, d[3];

    sh4der_sincos_(t * (2.0f * PH_PI / PHB_LOOP_S), &s, &c);
    phb_f.eye[0] = 1.6f * s; phb_f.eye[1] = 6.5f + 0.3f * c; phb_f.eye[2] = 9.5f;
    phb_f.target[0] = 0.4f * s; phb_f.target[1] = 0.0f; phb_f.target[2] = -3.5f;
    sh4der_chase_cam_look(&phb_f.cam, phb_f.eye, phb_f.target, PH_FOCAL);
    sh4der_chase_cam_matrix(&phb_f.cam, &phb_f.mtx);
    d[0] = phb_f.cam.f[0]; d[1] = 0.0f; d[2] = phb_f.cam.f[2];   /* the horizon: a level direction ahead */
    sh4der_norm3_(d);
    phb_f.horizon = 240.0f - PH_FOCAL * sh4der_dot3_(phb_f.cam.u, d) / sh4der_dot3_(phb_f.cam.f, d);
}

/* ---- the polygons ---- */

static inline ksma_sqsend_rec_t *phb_add_(unsigned pass, unsigned n) {
    ksma_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phb_npoly >= PHB_POLY_MAX || phb_nv + n > PHB_V_MAX) { phb_full++; return NULL; }
    phb_poly[phb_npoly].off = (uint16_t)phb_nv; phb_poly[phb_npoly].n = (uint8_t)n; phb_poly[phb_npoly].pass = (uint8_t)pass;
    phb_npoly++;
    v = &phb_v.src[phb_nv];
    phb_nv += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

static inline int phb_ahead_(const float (*p)[3], unsigned n) {
    unsigned i;

    for (i = 0; i < n; i++) {
        const float d[3] = { p[i][0] - phb_f.eye[0], p[i][1] - phb_f.eye[1], p[i][2] - phb_f.eye[2] };

        if (!(sh4der_dot3_(d, phb_f.cam.f) > PHB_NEAR_M)) return 0;
    }
    return 1;
}

/* a world quad, faded into the haze with distance */
static void phb_quad_(unsigned pass, const float (*q)[3], uint32_t rgb) {
    const float d = phb_f.eye[2] - 0.25f * (q[0][2] + q[1][2] + q[2][2] + q[3][2]);
    ksma_sqsend_rec_t *v;
    float fade;
    unsigned i;

    if (!phb_ahead_(q, 4u)) return;
    v = phb_add_(pass, 4u);
    if (!v) return;
    ph_smooth_((d - 18.0f) * (1.0f / 30.0f), &fade);
    for (i = 0; i < 4u; i++) { v[i].x = q[i][0]; v[i].y = q[i][1]; v[i].z = q[i][2]; v[i].argb = 0xff000000u | ph_mix(rgb, PHB_C_HAZE, fade); }
}

/* the sky as screen-space bands just in front of the background: z is 1 / w already, so the caller leaves them out of
   the projection (they come after phb_nv_world) */
static unsigned phb_nv_world, phb_npoly_world;

static void phb_build_sky_(void) {
    static const uint32_t band[4] = { PHB_C_SKY3, PHB_C_SKY2, PHB_C_SKY1, PHB_C_SKY0 };
    static const float edge[5] = { 0.0f, 30.0f, 80.0f, 150.0f, 900.0f };
    const float h = phb_f.horizon, z = 2.0f * PH_BG_Z;
    ksma_sqsend_rec_t *v;
    unsigned b;

    v = phb_add_(PHB_P_SKY, 4u);             /* under the horizon, behind the ground's far edge */
    if (!v) return;
    v[0].x = -8.0f; v[0].y = h; v[1].x = 648.0f; v[1].y = h; v[2].x = 648.0f; v[2].y = 488.0f; v[3].x = -8.0f; v[3].y = 488.0f;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | PHB_C_HAZE;
    for (b = 0; b < 4u; b++) {
        const float y1 = h - edge[b], y0 = h - edge[b + 1u];

        if (y1 <= -8.0f) break;
        v = phb_add_(PHB_P_SKY, 4u);
        if (!v) return;
        v[0].x = -8.0f;  v[0].y = y0 < -8.0f ? -8.0f : y0;
        v[1].x = 648.0f; v[1].y = v[0].y;
        v[2].x = 648.0f; v[2].y = y1;
        v[3].x = -8.0f;  v[3].y = y1;
        v[0].z = v[1].z = v[2].z = v[3].z = z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | band[b];
    }
}

/* the sand on either side, the belt's slats scrolling toward the camera, and its two rails */
static void phb_build_ground_(float t) {
    const float slat = 0.75f, run = PHB_SPEED * t, off = run - 2.0f * slat * sh4der_floor_(run * (0.5f / slat));
    float q[4][3];
    unsigned i, j;

    for (j = 0; j < 14u; j++)                /* sand: 4 m squares from behind the camera into the haze */
        for (i = 0; i < 12u; i++) {
            const float x0 = -24.0f + 4.0f * (float)i, z0 = 12.0f - 4.0f * (float)j;

            if (x0 + 4.0f > -PHB_BELT_HW - 0.4f && x0 < PHB_BELT_HW + 0.4f) {
                /* the strip under the belt is the belt's: cut the square to the belt's sides */
                if (x0 < -PHB_BELT_HW - 0.4f) {
                    q[0][0] = x0; q[1][0] = -PHB_BELT_HW - 0.4f;
                } else if (x0 + 4.0f > PHB_BELT_HW + 0.4f) {
                    q[0][0] = PHB_BELT_HW + 0.4f; q[1][0] = x0 + 4.0f;
                } else {
                    continue;
                }
            } else {
                q[0][0] = x0; q[1][0] = x0 + 4.0f;
            }
            q[2][0] = q[1][0]; q[3][0] = q[0][0];
            q[0][1] = q[1][1] = q[2][1] = q[3][1] = -0.3f;
            q[0][2] = q[1][2] = z0; q[2][2] = q[3][2] = z0 - 4.0f;
            phb_quad_(PHB_P_GROUND, (const float (*)[3])q, ((i + j) & 1u) ? PHB_C_SAND_A : PHB_C_SAND_B);
        }
    for (j = 0; j < 64u; j++) {              /* the slats */
        const float z1 = 10.0f + off - slat * (float)j, z0 = z1 - slat;

        q[0][0] = -PHB_BELT_HW; q[1][0] = PHB_BELT_HW; q[2][0] = PHB_BELT_HW; q[3][0] = -PHB_BELT_HW;
        q[0][1] = q[1][1] = q[2][1] = q[3][1] = 0.0f;
        q[0][2] = q[1][2] = z1; q[2][2] = q[3][2] = z0;
        phb_quad_(PHB_P_BELT, (const float (*)[3])q, (j & 1u) ? PHB_C_SLAT_A : PHB_C_SLAT_B);
    }
    for (j = 0; j < 16u; j++)                /* the rails, either side */
        for (i = 0; i < 2u; i++) {
            const float x0 = i ? PHB_BELT_HW : -PHB_BELT_HW - 0.4f, z1 = 10.0f - 3.0f * (float)j;

            q[0][0] = x0; q[1][0] = x0 + 0.4f; q[2][0] = x0 + 0.4f; q[3][0] = x0;
            q[0][1] = q[1][1] = q[2][1] = q[3][1] = 0.12f;
            q[0][2] = q[1][2] = z1; q[2][2] = q[3][2] = z1 - 3.0f;
            phb_quad_(PHB_P_BELT, (const float (*)[3])q, PHB_C_RAIL);
        }
}

/* each block's upper faces that look toward the eye, textured at its pixels of the target */
static void phb_build_blocks_(const phb_dial_t *d) {
    unsigned k, f, i;

    for (k = 0; k < PHB_N; k++) {
        const phb_block_t *b = &phb_f.b[k];
        unsigned px, py;

        if (!b->on) continue;
        phb_patch(k, &px, &py);
        for (f = 0; f < PHB_UP; f++) {
            float n[3], ctr[3], w[4][3], toward[3];
            ksma_sqsend_rec_t *v;

            phb_mul_(b->m, phb_normal[f], n);
            for (i = 0; i < 3u; i++) ctr[i] = b->c[i] + n[i] * b->s;
            for (i = 0; i < 3u; i++) toward[i] = phb_f.eye[i] - ctr[i];
            if (!(sh4der_dot3_(n, toward) > 0.0f)) continue;         /* faces away: never sent */
            for (i = 0; i < 4u; i++) {
                const float l[3] = { (float)phb_corner[f][i][0] * b->s, (float)phb_corner[f][i][1] * b->s, (float)phb_corner[f][i][2] * b->s };
                float r[3];

                phb_mul_(b->m, l, r);
                w[i][0] = b->c[0] + r[0]; w[i][1] = b->c[1] + r[1]; w[i][2] = b->c[2] + r[2];
            }
            if (!phb_ahead_((const float (*)[3])w, 4u)) continue;
            v = phb_add_(PHB_P_BLOCK, 4u);
            if (!v) return;
            for (i = 0; i < 4u; i++) {
                const float across = d->smooth && (i == 1u || i == 2u) ? 1.0f : 0.0f;

                v[i].x = w[i][0]; v[i].y = w[i][1]; v[i].z = w[i][2];
                v[i].u = ((float)(px + f) + 0.5f + across) * (1.0f / (float)PHB_RT);
                v[i].v = ((float)py + 0.5f) * (1.0f / (float)PHB_RT);
                v[i].argb = b->paint;
            }
        }
    }
}

/* a soft dark patch on the belt under each block, smaller and fainter as it hops */
static void phb_build_blobs_(void) {
    unsigned k, i;

    for (k = 0; k < PHB_N; k++) {
        const phb_block_t *b = &phb_f.b[k];
        const float r = b->s * (1.55f - 0.3f * b->lift_y), a = sh4der_clamp_(0.45f - 0.3f * b->lift_y, 0.12f, 0.45f);
        float q[8][3];
        ksma_sqsend_rec_t *v;

        if (!b->on) continue;
        for (i = 0; i < 8u; i++) {
            float s, c;

            sh4der_sincos_((float)i * (PH_PI / 4.0f), &s, &c);
            q[i][0] = b->c[0] + r * c; q[i][1] = 0.02f; q[i][2] = b->c[2] + r * s;
        }
        if (!phb_ahead_((const float (*)[3])q, 8u)) continue;
        v = phb_add_(PHB_P_BLOB, 8u);
        if (!v) return;
        for (i = 0; i < 8u; i++) { v[i].x = q[i][0]; v[i].y = q[i][1]; v[i].z = q[i][2]; v[i].argb = ((uint32_t)(a * 255.0f) << 24) | 0x1a2030u; }
    }
}

/* the frame at time t: the camera, the blocks and their light words, the world's polygons, then the sky (screen space,
   after phb_nv_world vertices: project only the first phb_nv_world) */
static void phb_build(float t, const phb_dial_t *d) {
    unsigned k;

    phb_npoly = phb_nv = phb_full = 0u;
    phb_camera_(t);
    for (k = 0; k < PHB_N; k++) {
        phb_pose_(t, k, &phb_f.b[k]);
        phb_light_(k, &phb_f.b[k], d);
    }
    phb_build_ground_(t);
    phb_build_blocks_(d);
    phb_build_blobs_();
    phb_nv_world = phb_nv;
    phb_npoly_world = phb_npoly;
    phb_build_sky_();
}

/* the projected list: the world's vertices through the camera, the sky's copied as they are */
static void phb_after_project(void) {
    unsigned i;

    for (i = phb_nv_world; i < phb_nv; i++) phb_v.scr[i] = phb_v.src[i];
}

/* ---- the model of the target, and the truth ---- */

/* what the bump pass leaves in the PHB_RT x PHB_RT target: each block's six pixels as RGB565 greys (the rest 0) */
static void phb_model_target(uint16_t *rb) {
    unsigned k, f;

    memset(rb, 0, PHB_RT * PHB_RT * sizeof rb[0]);
    for (k = 0; k < PHB_N; k++) {
        const phb_block_t *b = &phb_f.b[k];
        unsigned x, y;

        phb_patch(k, &x, &y);
        for (f = 0; f < PHB_F_N; f++) {
            const float lv = f == PHB_F_BOTTOM ? (float)(b->bottom >> 24) * (1.0f / 255.0f)
                                               : sh4der_bumplit_level(phb_bump[sh4der_normalmap_twiddle(x + f, y)], b->word);
            const unsigned g = (unsigned)(lv * 255.0f + 0.5f);

            rb[y * PHB_RT + x + f] = (uint16_t)(((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3));
        }
    }
}

/* the true light of block k's face f, (1 - h) + h N.L with the lift, 0 .. 1 */
static inline float phb_true(unsigned k, unsigned f, const phb_dial_t *d) {
    return sh4der_clamp_(sh4der_bumplit_lambert(phb_normal[f], phb_f.b[k].l, d->h) + d->lift, 0.0f, 1.0f);
}

/* the faces in the list lit by the SH-4 instead: each face's paint times its true light, for the layer to compare.
   A face's block and face come from its first corner's texture place, the middle of its pixel. */
static void phb_true_colours(const phb_dial_t *d) {
    unsigned i, j;

    for (i = 0; i < phb_npoly_world; i++) {
        ksma_sqsend_rec_t *v = &phb_v.src[phb_poly[i].off];
        const unsigned x = (unsigned)(v[0].u * (float)PHB_RT), y = (unsigned)(v[0].v * (float)PHB_RT);
        const unsigned k = y * 4u + (x >> 3), f = x & 7u;
        uint32_t c;

        if (phb_poly[i].pass != PHB_P_BLOCK || k >= PHB_N || f >= PHB_F_N) continue;
        c = ph_shade(phb_f.b[k].paint, phb_true(k, f, d));
        for (j = 0; j < phb_poly[i].n; j++) v[j].argb = c;
    }
}

/* the worst green difference, in 6-bit codes, between a read-back and the model over every block's texels; and between
   the read-back and the true light */
static void phb_compare(const uint16_t *seen, const uint16_t *model, const phb_dial_t *d, unsigned *worst_model, unsigned *worst_true, unsigned *texels) {
    unsigned k, f;

    *worst_model = *worst_true = *texels = 0u;
    for (k = 0; k < PHB_N; k++) {
        unsigned x, y;

        phb_patch(k, &x, &y);
        for (f = 0; f < PHB_F_N; f++) {
            const unsigned at = y * PHB_RT + x + f, s = (seen[at] >> 5) & 63u, m = (model[at] >> 5) & 63u;
            const unsigned tr = (unsigned)(phb_true(k, f, d) * 63.0f + 0.5f);
            const unsigned dm = s > m ? s - m : m - s, dt = s > tr ? s - tr : tr - s;

            if (dm > *worst_model) *worst_model = dm;
            if (dt > *worst_true) *worst_true = dt;
            (*texels)++;
        }
    }
}

#endif /* PH_BLOCKS_H */
