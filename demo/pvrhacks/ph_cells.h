/* SH4DER-PVR demo: the PVR hacks disc's fourth scene (an ice floe floor under a pale sky), no KallistiOS in it

   demo/pvrhacks/ph_cells.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A floor of ice floes drifts toward the camera, the floes slowly jostling, with icebergs on the horizon. The floes are
   a 256 x 256 picture the PVR draws every frame from 32 drifting points (include/sh4der_cells.h): one flat cone a point
   into a render target, the depth test keeping the nearest point at each pixel and the fog table darkening the seams
   between them. The floor is a grid of quads textured with that picture, four times across, scrolling.

   This file holds the points and their drift, the cones, the floor, the sky and the bergs, and the expected result of what the
   render target then holds. ph_s4.c draws it; test/ph_cells_test.c checks it on the host. */

#ifndef PH_CELLS_H
#define PH_CELLS_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_cells.h"
#include "sh4der_chase.h"
#include "sh4der_sqsend.h"

#define PHV_N         32u                   /* points */
#define PHV_TW        256u                  /* the render target's side */
#define PHV_LOOP_S    32.0f                 /* the drift repeats */
#define PHV_STEP_FR   8u                    /* stop-motion: the points move every this many frames */
#define PHV_SPEED     1.6f                  /* the floor, metres a second toward the camera */
#define PHV_TILE_M    14.0f                 /* one copy of the picture on the floor */
#define PHV_Q_M       6.0f                  /* the floor's quads */
#define PHV_FLOOR_X   48.0f                 /* the floor runs this far either side */
#define PHV_FLOOR_Z0  8.0f                  /* and from here, under the eye */
#define PHV_FLOOR_Z1  (-88.0f)              /* to here, in the haze */
#define PHV_NEAR_M    0.3f
#define PHV_TURN      0.1f                  /* every cone's first corner */

/* the look: pale floes, deep-blue water in the seams */
#define PHV_C_SEAM    0x1d4c86u
#define PHV_C_ICE_A   0xeaf7fcu
#define PHV_C_ICE_B   0x9fd0e8u
#define PHV_C_SKY0    0x6f9fd0u             /* the top of the sky */
#define PHV_C_SKY1    0x9cc0e2u
#define PHV_C_SKY2    0xc7dcefu
#define PHV_C_SKY3    0xe6eff7u             /* the horizon */
#define PHV_C_BERG_L  0xf4f9fcu
#define PHV_C_BERG_D  0xa9c6dcu

enum { PHV_P_SKY, PHV_P_BERG, PHV_P_FLOOR, PHV_P_N };
enum { PHV_STYLE_EVEN, PHV_STYLE_UNEVEN, PHV_STYLE_STEP, PHV_STYLE_N };
enum { PHV_TABLE_SOFT, PHV_TABLE_THIN, PHV_TABLE_BANDS, PHV_TABLE_N };

typedef struct {
    unsigned sides;                         /* 3 .. 32 */
    unsigned style;                         /* PHV_STYLE_* */
    int squeeze;                            /* tip and rim 1/w squeezed to 1.0 and 0.9999 */
    int ids;                                /* 0 the ice; 1 every point its own colour, 2 every point white (the checks) */
} phv_dial_t;

#define PHV_CV_MAX    (PHV_N * 4u * SH4DER_CELLS_SIDES_MAX * 3u)
#define PHV_V_MAX     2048u
#define PHV_POLY_MAX  512u

static sh4der_cells_seed_t phv_seed[PHV_N];
static float    phv_home[PHV_N][2], phv_orbit[PHV_N][3];   /* the drift: centre; radius, cycles a loop, phase */
static uint32_t phv_ice[PHV_N];
static sh4der_sqsend_rec_t phv_cone[PHV_CV_MAX] __attribute__((aligned(32)));
static unsigned phv_ncone;                  /* records */
static ph_poly_t phv_cpoly[PHV_CV_MAX / 3u]; /* each cone triangle as a polygon of three, for ph_send */
static unsigned phv_ncpoly;
static float    phv_tip, phv_rim_even;
static uint32_t phv_fog_rgb = PHV_C_SEAM;   /* the fog table's colour, as set in the chip */
static struct { sh4der_sqsend_rec_t src[PHV_V_MAX]; sh4der_sqsend_rec_t gap; sh4der_sqsend_rec_t scr[PHV_V_MAX]; } phv_v;
static ph_poly_t phv_poly[PHV_POLY_MAX];
static unsigned  phv_npoly, phv_nv, phv_nv_world, phv_full;
static struct { float eye[3], target[3], horizon; sh4der_chase_cam_t cam; shz_mat4x4_t mtx; } phv_f;

static inline uint32_t phv_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float phv_rand_(uint32_t k, uint32_t salt) { return (float)(phv_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

/* the shortest way from a to b on a circle of PHV_TW */
static inline float phv_wrap_d_(float d) { return d - (float)PHV_TW * sh4der_floor_(d * (1.0f / (float)PHV_TW) + 0.5f); }

/* ---- set up: the points' homes, spread out on the tiling square ---- */

static int phv_init(void) {
    unsigned i, j, tries = 0;

    ph_strip_init();
    for (i = 0; i < PHV_N; i++) {
        for (;;) {
            const float x = phv_rand_(tries, 11u) * (float)PHV_TW, y = phv_rand_(tries, 12u) * (float)PHV_TW;
            int ok = 1;

            tries++;
            for (j = 0; j < i && ok; j++) {
                const float dx = phv_wrap_d_(x - phv_home[j][0]), dy = phv_wrap_d_(y - phv_home[j][1]);

                ok = dx * dx + dy * dy > 30.0f * 30.0f;
            }
            if (ok || tries > 20000u) { phv_home[i][0] = x; phv_home[i][1] = y; break; }
        }
        phv_orbit[i][0] = 5.0f + 9.0f * phv_rand_(i, 13u);
        phv_orbit[i][1] = (float)(1u + phv_hash_(i + 99u) % 2u) * (phv_hash_(i + 7u) & 1u ? 1.0f : -1.0f);
        phv_orbit[i][2] = phv_rand_(i, 14u) * 6.2831853f;
        phv_ice[i] = 0xff000000u | ph_mix(PHV_C_ICE_A, PHV_C_ICE_B, phv_rand_(i, 15u));
    }
    return tries <= 20000u;
}

/* ---- the points at time t, and their cones ---- */

static void phv_seeds_(float t, const phv_dial_t *d) {
    unsigned i;

    if (d->style == PHV_STYLE_STEP) t = sh4der_floor_(t * (60.0f / (float)PHV_STEP_FR)) * ((float)PHV_STEP_FR / 60.0f);
    phv_tip = d->squeeze ? 1.0f : SH4DER_CELLS_TIP_W;
    phv_rim_even = d->squeeze ? 0.9999f : SH4DER_CELLS_RIM_W;
    for (i = 0; i < PHV_N; i++) {
        float s, c, x, y;

        sh4der_sincos_(phv_orbit[i][2] + phv_orbit[i][1] * t * (6.2831853f / PHV_LOOP_S), &s, &c);
        x = phv_home[i][0] + phv_orbit[i][0] * c;
        y = phv_home[i][1] + phv_orbit[i][0] * s;
        phv_seed[i].x = x - (float)PHV_TW * sh4der_floor_(x * (1.0f / (float)PHV_TW));
        phv_seed[i].y = y - (float)PHV_TW * sh4der_floor_(y * (1.0f / (float)PHV_TW));
        phv_seed[i].id = i;
        phv_seed[i].rim = phv_rim_even;
        if (d->style == PHV_STYLE_UNEVEN && !d->squeeze) phv_seed[i].rim = 0.25f + 0.6f * phv_rand_(i, 16u);
    }
}

/* the colour a point's cone is drawn in */
static inline uint32_t phv_colour(const phv_dial_t *d, unsigned i) {
    return d->ids == 1 ? 0xff000000u | ((i * 8u + 4u) << 16) | 0x8040u : d->ids == 2 ? 0xffffffffu : phv_ice[i];
}

static void phv_build_cones_(const phv_dial_t *d) {
    unsigned i, k;

    phv_ncone = 0u;
    for (i = 0; i < PHV_N; i++) {
        float ox[4], oy[4];
        const unsigned m = sh4der_cells_wraps(phv_seed[i].x, phv_seed[i].y, SH4DER_CELLS_RADIUS, (float)PHV_TW, ox, oy);

        for (k = 0; k < m; k++)
            phv_ncone += sh4der_cells_cone(&phv_cone[phv_ncone], ox[k], oy[k], SH4DER_CELLS_RADIUS, d->sides, PHV_TURN,
                                           phv_tip, phv_seed[i].rim, phv_colour(d, i));
    }
    for (phv_ncpoly = 0; 3u * phv_ncpoly < phv_ncone; phv_ncpoly++) {
        phv_cpoly[phv_ncpoly].off = (uint16_t)(3u * phv_ncpoly);
        phv_cpoly[phv_ncpoly].n = 3u;
        phv_cpoly[phv_ncpoly].pass = 0u;
    }
}

/* ---- the fog table a setting wants ---- */

static void phv_table(unsigned which, float tbl[SH4DER_CELLS_TABLE]) {
    if (which == PHV_TABLE_THIN)       sh4der_cells_fog_table(tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_TIP_W, SH4DER_CELLS_RIM_W, 0.33f, 0.36f, 0u);
    else if (which == PHV_TABLE_BANDS) sh4der_cells_fog_table(tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_TIP_W, SH4DER_CELLS_RIM_W, 0.26f, 0.36f, 3u);
    else                               sh4der_cells_fog_table(tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_TIP_W, SH4DER_CELLS_RIM_W, 0.26f, 0.36f, 0u);
}

/* ---- the camera, the floor, the sky and the bergs ---- */

static void phv_camera_(float t) {
    float s, c, d[3];

    sh4der_sincos_(t * (2.0f * PH_PI / PHV_LOOP_S), &s, &c);
    phv_f.eye[0] = 0.8f * s; phv_f.eye[1] = 3.2f + 0.2f * c; phv_f.eye[2] = 9.0f;
    phv_f.target[0] = 0.3f * s; phv_f.target[1] = 0.0f; phv_f.target[2] = -8.0f;
    sh4der_chase_cam_look(&phv_f.cam, phv_f.eye, phv_f.target, PH_FOCAL);
    sh4der_chase_cam_matrix(&phv_f.cam, &phv_f.mtx);
    d[0] = phv_f.cam.f[0]; d[1] = 0.0f; d[2] = phv_f.cam.f[2];
    sh4der_norm3_(d);
    phv_f.horizon = 240.0f - PH_FOCAL * sh4der_dot3_(phv_f.cam.u, d) / sh4der_dot3_(phv_f.cam.f, d);
}

/* how far into the haze a floor point at z is, before the smoothing: 0 near, 1 at the floor's far edge */
static inline float phv_fade_(float z) { return (phv_f.eye[2] - z - 12.0f) * (1.0f / (phv_f.eye[2] - PHV_FLOOR_Z1 - 12.0f)); }

static inline sh4der_sqsend_rec_t *phv_add_(unsigned pass, unsigned n) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phv_npoly >= PHV_POLY_MAX || phv_nv + n > PHV_V_MAX) { phv_full++; return NULL; }
    phv_poly[phv_npoly].off = (uint16_t)phv_nv; phv_poly[phv_npoly].n = (uint8_t)n; phv_poly[phv_npoly].pass = (uint8_t)pass;
    phv_npoly++;
    v = &phv_v.src[phv_nv];
    phv_nv += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

static inline int phv_ahead_(const float (*p)[3], unsigned n) {
    unsigned i;

    for (i = 0; i < n; i++) {
        const float d[3] = { p[i][0] - phv_f.eye[0], p[i][1] - phv_f.eye[1], p[i][2] - phv_f.eye[2] };

        if (!(sh4der_dot3_(d, phv_f.cam.f) > PHV_NEAR_M)) return 0;
    }
    return 1;
}

/* the floor: 6 m quads from just under the eye to the haze, the picture 14 m a copy, scrolling toward the camera; it
   fades into the horizon's colour with distance (the picture times 1 - fade, plus the haze times fade, in the offset
   colour) */
static void phv_build_floor_(float t) {
    const float run = PHV_SPEED * t * (1.0f / PHV_TILE_M), off = run - sh4der_floor_(run);
    float q[4][3];
    unsigned i, j, c;

    const unsigned cols = (unsigned)(2.0f * PHV_FLOOR_X / PHV_Q_M), rows = (unsigned)((PHV_FLOOR_Z0 - PHV_FLOOR_Z1) / PHV_Q_M);

    for (j = 0; j < rows; j++)
        for (i = 0; i < cols; i++) {
            const float x0 = -PHV_FLOOR_X + PHV_Q_M * (float)i, z0 = PHV_FLOOR_Z0 - PHV_Q_M * (float)j;
            sh4der_sqsend_rec_t *v;

            q[0][0] = x0;           q[0][2] = z0;
            q[1][0] = x0 + PHV_Q_M; q[1][2] = z0;
            q[2][0] = x0 + PHV_Q_M; q[2][2] = z0 - PHV_Q_M;
            q[3][0] = x0;           q[3][2] = z0 - PHV_Q_M;
            q[0][1] = q[1][1] = q[2][1] = q[3][1] = 0.0f;
            if (!phv_ahead_((const float (*)[3])q, 4u)) continue;
            v = phv_add_(PHV_P_FLOOR, 4u);
            if (!v) return;
            for (c = 0; c < 4u; c++) {
                float fade;

                ph_smooth_(phv_fade_(q[c][2]), &fade);
                v[c].x = q[c][0]; v[c].y = q[c][1]; v[c].z = q[c][2];
                v[c].u = (q[c][0] + PHV_FLOOR_X) * (1.0f / PHV_TILE_M);
                v[c].v = (PHV_FLOOR_Z0 - q[c][2]) * (1.0f / PHV_TILE_M) + off;
                v[c].argb = 0xff000000u | ph_mix(0xffffffu, 0x000000u, fade);
                v[c].oargb = 0xff000000u | ph_mix(0x000000u, PHV_C_SKY3, fade);
            }
        }
}

/* the sky as screen-space bands just in front of the background, and five bergs on the horizon */
static void phv_build_sky_(void) {
    static const uint32_t band[4] = { PHV_C_SKY3, PHV_C_SKY2, PHV_C_SKY1, PHV_C_SKY0 };
    static const float edge[5] = { 0.0f, 24.0f, 70.0f, 140.0f, 900.0f };
    static const float berg[5][4] = {           /* x, half width, height, peak across (0 .. 1) */
        { 70.0f, 46.0f, 22.0f, 0.35f }, { 190.0f, 30.0f, 14.0f, 0.55f }, { 330.0f, 64.0f, 30.0f, 0.42f },
        { 470.0f, 26.0f, 11.0f, 0.6f }, { 585.0f, 40.0f, 19.0f, 0.3f },
    };
    const float h = phv_f.horizon, z = 2.0f * PH_BG_Z;
    sh4der_sqsend_rec_t *v;
    unsigned b;

    for (b = 0; b < 4u; b++) {
        const float y1 = h - edge[b], y0 = h - edge[b + 1u];

        if (y1 <= -8.0f) break;
        v = phv_add_(PHV_P_SKY, 4u);
        if (!v) return;
        v[0].x = -8.0f;  v[0].y = y0 < -8.0f ? -8.0f : y0;
        v[1].x = 648.0f; v[1].y = v[0].y;
        v[2].x = 648.0f; v[2].y = y1;
        v[3].x = -8.0f;  v[3].y = y1;
        v[0].z = v[1].z = v[2].z = v[3].z = z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | band[b];
    }
    v = phv_add_(PHV_P_SKY, 4u);             /* under the horizon, behind the floor's far edge */
    if (!v) return;
    v[0].x = -8.0f; v[0].y = h; v[1].x = 648.0f; v[1].y = h; v[2].x = 648.0f; v[2].y = 488.0f; v[3].x = -8.0f; v[3].y = 488.0f;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | PHV_C_SKY3;
    for (b = 0; b < 5u; b++) {               /* each berg: a lit face and a shaded face, either side of its peak */
        const float x0 = berg[b][0] - berg[b][1], x1 = berg[b][0] + berg[b][1], px = x0 + berg[b][3] * (x1 - x0);
        const float base = h + 1.0f, top = h - berg[b][2];
        unsigned f;

        for (f = 0; f < 2u; f++) {
            v = phv_add_(PHV_P_BERG, 3u);
            if (!v) return;
            v[0].x = f ? px : x0; v[0].y = base;
            v[1].x = px;          v[1].y = top;
            v[2].x = f ? x1 : px; v[2].y = base;
            v[0].z = v[1].z = v[2].z = 3.0f * PH_BG_Z;
            v[0].argb = v[1].argb = v[2].argb = 0xff000000u | (f ? PHV_C_BERG_D : PHV_C_BERG_L);
        }
    }
}

/* the frame at time t: the points and their cones, the camera, the floor, then the sky and the bergs (screen space,
   after phv_nv_world vertices: project only the first phv_nv_world) */
static void phv_build(float t, const phv_dial_t *d) {
    phv_npoly = phv_nv = phv_full = 0u;
    phv_seeds_(t, d);
    phv_build_cones_(d);
    phv_camera_(t);
    phv_build_floor_(t);
    phv_nv_world = phv_nv;
    phv_build_sky_();
}

static void phv_after_project(void) {
    unsigned i;

    for (i = phv_nv_world; i < phv_nv; i++) phv_v.scr[i] = phv_v.src[i];
}

/* ---- the model of the target ---- */

static inline uint16_t phv_565_(uint32_t rgb) {
    return (uint16_t)((((rgb >> 16) & 255u) >> 3) << 11 | (((rgb >> 8) & 255u) >> 2) << 5 | ((rgb & 255u) >> 3));
}

/* what the cones leave at pixel (x, y) with the pixel sample at +sample: its 565 colour; *border when the runner-up is
   within `margin` pixels of the winner (the chip's own fill rule decides there); *none when no cone reaches it */
static uint16_t phv_model_pixel(const phv_dial_t *d, const float *tbl, int fog, unsigned x, unsigned y, float sample,
                                float margin, int *border, int *none) {
    const float px = (float)x + sample, py = (float)y + sample;
    const float slope = (phv_tip - phv_rim_even) * (1.0f / SH4DER_CELLS_RADIUS);
    unsigned id;
    float z1, z2, f;
    uint32_t rgb;

    *none = !sh4der_cells_nearest(phv_seed, PHV_N, (float)PHV_TW, SH4DER_CELLS_RADIUS, d->sides, PHV_TURN, phv_tip, px, py, &id, &z1, &z2);
    if (*none) { *border = 0; return phv_565_(PHV_C_SEAM); }
    *border = z2 >= 0.0f && z1 - z2 < 2.0f * margin * slope;
    rgb = phv_colour(d, id) & 0xffffffu;
    if (fog) {
        f = sh4der_cells_fog_at(tbl, SH4DER_CELLS_FAR, z1);
        rgb = ph_mix(rgb, phv_fog_rgb, f);
    }
    return phv_565_(rgb);
}

#endif /* PH_CELLS_H */
