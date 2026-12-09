/* SH4DER-PVR demo: the PVR hacks disc's neon grid scene (a floor placed by the PVR's divide), no KallistiOS in it

   demo/pvrhacks/ph_div.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A neon grid at sunset: magenta lines on a black floor scroll toward the camera under a banded sun, between two ranges
   of purple mountains, with a small craft gliding ahead. The SH-4 never divides to place the grid's corners. For each
   corner it turns x and y into p and q (a multiply and two adds each), and the PVR's texture interpolation works out
   x / z and y / z across one-pixel triangles in a 64 x 32 render target (include/sh4der_quaddiv.h). The target is read
   back, and its pixels are the corners' places on the screen. The SH-4's own divide is drawn as a thin cyan wire over
   the magenta lines.

   The grid is 16 x 16 corners: 16 lines across the floor, 1.2 m apart, and 16 along it, 0.9 m apart. Its rows are taken
   from the world as the camera moves, so the floor scrolls; a corner outside the divider's range (off the screen's
   sides, or under its bottom edge) is not drawn, nor any line to it, and none of those lines crosses the screen.

   This file holds the scene: the camera, the grid and its divides, the decode of a read-back, the lines, the sky, the
   sun and the mountains, the craft, and the expected result of the check. ph_s12.c draws it; test/ph_div_test.c checks
   it on the host. */

#ifndef PH_DIV_H
#define PH_DIV_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_quaddiv.h"
#include "sh4der_chase.h"
#include "sh4der_sqsend.h"

#define PHD_N         16u                   /* the grid's corners along each side */
#define PHD_NV        (PHD_N * PHD_N)
#define PHD_TW        64u                   /* the target: coarse x and y in its left tile, fine x and y in its right */
#define PHD_TH        32u                   /* its top 16 rows are used */
#define PHD_DX        0.9f                  /* the lines along the floor, apart */
#define PHD_DZ        1.2f                  /* the lines across it, apart */
#define PHD_H         0.8f                  /* the eye over the floor */
#define PHD_BOB       0.04f                 /* and its rise and fall */
#define PHD_SPEED     4.0f                  /* metres per second along the rail */
#define PHD_NEAR      1.3f                  /* the nearest row's least distance ahead, at zoom 1 */
#define PHD_YAW       0.10f                 /* the camera's turn either way, radians */
#define PHD_SWAY_S    20.0f                 /* and its period */
#define PHD_X_LO      (-320.0f)             /* the divider's ranges: half a screen past each side, */
#define PHD_X_HI      960.0f
#define PHD_Y_LO      112.0f                /* and from over the horizon to 400 pixels under the screen */
#define PHD_Y_HI      880.0f
#define PHD_CRAFT_D   4.0f                  /* the craft ahead of the eye, at zoom 1 */
#define PHD_CRAFT_Y   0.30f
#define PHD_ZOOM_MAX  1.8f                  /* the dolly zoom's narrowest lens, as a multiple of the focal length */
#define PHD_ZOOM_S    8.0f                  /* and its period */
#define PHD_LAG_MAX   16u                   /* read-backs kept for drawing late */
#define PHD_LAGS      4u
#define PHD_SUN_R     0.17f                 /* the sun's radius and height, radians */
#define PHD_SUN_EL    0.12f
#define PHD_SUN_SLICES 12u                  /* the sun's solid top, in flat slices */
#define PHD_STARS     30u
#define PHD_TOL1      1.0f                  /* the check: pixels allowed off the SH-4's divide, one texture */
#define PHD_TOL2      0.2f                  /* and two */

/* the look: few colours, loud */
#define PHD_C_SKY0    0x0d0322u             /* the sky, top */
#define PHD_C_SKY1    0x260845u
#define PHD_C_SKY2    0x4a0d63u
#define PHD_C_SKY3    0x7a1468u             /* the sky over the horizon */
#define PHD_C_FLOOR   0x0b0119u
#define PHD_C_GRID    0xff2bd6u             /* the PVR's lines */
#define PHD_C_FAR     0x8a2cffu             /* the lines far off */
#define PHD_C_WIRE    0x2af6ffu             /* the SH-4's wire */
#define PHD_C_HAZE    0xff3aa8u
#define PHD_C_MTN_B   0x3a0f5fu
#define PHD_C_MTN_F   0x1c0636u
#define PHD_C_SKIN    0xf4f0ffu             /* the craft */
#define PHD_C_SKIN2   0xb7a8ffu
#define PHD_C_REAR    0x6a24d0u
#define PHD_C_REAR2   0x45168fu

static const uint32_t phd_c_sun[5] = { 0xffe14au, 0xffb236u, 0xff7a3au, 0xff4a6au, 0xe8338fu };
static const unsigned phd_lags[PHD_LAGS] = { 0u, 3u, 8u, 15u };

/* the screen's polygons by pass: the opaque ones first, then the added light, then the blended */
enum { PHD_P_SKY, PHD_P_SUN, PHD_P_MTN, PHD_P_FLOOR, PHD_P_STAR, PHD_P_HAZE, PHD_P_GLOW, PHD_P_CORE, PHD_P_WIRE, PHD_P_EDGE, PHD_P_N };
enum { PHD_W_CRAFT, PHD_W_FLAME };

typedef struct {
    unsigned fine;                          /* 0: one texture; 1: two (the fine pass too) */
    unsigned row;                           /* the coarse pass's row: 1,024, 256, 64 or 16 steps */
    unsigned dolly;                         /* the dolly zoom swings */
    unsigned lag;                           /* PHD_LAGS: which of phd_lags */
    float k;                                /* the zoom, 1 .. PHD_ZOOM_MAX */
} phd_dial_t;

/* one read-back's corners: where the PVR put them, their colour, whether they are drawn */
typedef struct { float x[PHD_NV], y[PHD_NV]; uint32_t argb[PHD_NV]; uint8_t ok[PHD_NV]; } phd_grid_t;

#define PHD_S_MAX     8192u                 /* screen records */
#define PHD_P_MAX     2400u
#define PHD_W_MAX     64u                   /* the craft's world records */
#define PHD_WP_MAX    16u

static struct {
    sh4der_chase_cam_t cam;
    shz_mat4x4_t mtx;
    float eye[3], yaw, k, d_min;
    float t;
} phd_f;

static sh4der_quaddiv_range_t phd_rx, phd_ry;
static float   phd_vx[PHD_NV], phd_vy[PHD_NV], phd_vz[PHD_NV];   /* the corners in the camera's frame */
static float   phd_sx[PHD_NV], phd_sy[PHD_NV];                    /* the SH-4's own divide */
static float   phd_pq[PHD_NV][4];                                 /* p and q for x, then for y */
static uint8_t phd_in[PHD_NV];                                    /* inside both ranges */
static phd_grid_t phd_now;                                        /* the SH-4's answers and the colours, this frame */

/* the divides: [coarse, fine][x, y][corner], three records each, on pixel (i + 16 axis + 32 pass, j) */
static sh4der_sqsend_rec_t phd_tri[2][2][PHD_NV][3] __attribute__((aligned(32)));

static sh4der_sqsend_rec_t phd_s[PHD_S_MAX] __attribute__((aligned(32)));
static ph_poly_t phd_poly[PHD_P_MAX];
static unsigned  phd_ns, phd_np, phd_full;
static struct { sh4der_sqsend_rec_t src[PHD_W_MAX]; sh4der_sqsend_rec_t gap; sh4der_sqsend_rec_t scr[PHD_W_MAX]; } phd_w;
static ph_poly_t phd_wpoly[PHD_WP_MAX];
static unsigned  phd_nw, phd_nwp;

static inline uint32_t phd_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float phd_rand_(uint32_t k, uint32_t salt) { return (float)(phd_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

/* the pixel of a divide in the target */
static inline unsigned phd_px(unsigned pass, unsigned axis, unsigned v) {
    return (v / PHD_N) * PHD_TW + 32u * pass + 16u * axis + v % PHD_N;
}

/* ---- set up ---- */

static void phd_set_row(unsigned row) {
    const float v = sh4der_quaddiv_v(row);
    unsigned a, i, c;

    for (a = 0; a < 2u; a++)
        for (i = 0; i < PHD_NV; i++)
            for (c = 0; c < 3u; c++) phd_tri[0][a][i][c].v = v;
}

static int phd_init(void) {
    unsigned pass, a, i;

    ph_strip_init();
    if (!sh4der_quaddiv_range(&phd_rx, PHD_X_LO, PHD_X_HI) || !sh4der_quaddiv_range(&phd_ry, PHD_Y_LO, PHD_Y_HI)) return 0;
    for (pass = 0; pass < 2u; pass++)
        for (a = 0; a < 2u; a++)
            for (i = 0; i < PHD_NV; i++) {
                const unsigned px = phd_px(pass, a, i);

                sh4der_quaddiv_tri(phd_tri[pass][a][i], (float)(px % PHD_TW), (float)(px / PHD_TW), pass ? SH4DER_QUADDIV_FINE : 1u, 0u);
            }
    return 1;
}

/* ---- the camera ---- */

/* the zoom of the dolly's swing at time z of its own clock: 1, out to PHD_ZOOM_MAX and back */
static inline float phd_zoom_at(float z) {
    float s, c;

    sh4der_sincos_(z * (2.0f * PH_PI / PHD_ZOOM_S), &s, &c);
    (void)s;
    return 1.0f + (PHD_ZOOM_MAX - 1.0f) * (0.5f - 0.5f * c);
}

static void phd_camera_(float t, float k) {
    float s, c, sb, cb, f[3], tg[3];

    sh4der_sincos_(t * (2.0f * PH_PI / PHD_SWAY_S), &s, &c);
    phd_f.yaw = PHD_YAW * s;
    sh4der_sincos_(phd_f.yaw, &sb, &cb);
    f[0] = sb; f[1] = 0.0f; f[2] = -cb;
    sh4der_sincos_(t * (2.0f * PH_PI / 7.0f), &s, &c);
    /* the rail, then backed off along the view by the dolly: the craft ahead keeps its size */
    phd_f.eye[0] = -f[0] * (k - 1.0f) * PHD_CRAFT_D;
    phd_f.eye[1] = PHD_H + PHD_BOB * s;
    phd_f.eye[2] = -PHD_SPEED * t - f[2] * (k - 1.0f) * PHD_CRAFT_D;
    tg[0] = phd_f.eye[0] + f[0]; tg[1] = phd_f.eye[1]; tg[2] = phd_f.eye[2] + f[2];
    sh4der_chase_cam_look(&phd_f.cam, phd_f.eye, tg, PH_FOCAL * k);
    sh4der_chase_cam_matrix(&phd_f.cam, &phd_f.mtx);
    phd_f.k = k;
    phd_f.d_min = PHD_NEAR * k;
}

/* a direction's place on the screen (the sky's things, far off); 0 when it is behind or too far to the side */
static inline int phd_dir_(const float d[3], float *x, float *y) {
    const float z = sh4der_dot3_(d, phd_f.cam.f);

    if (!(z > 0.25f)) return 0;
    {
        const float iz = sh4der_recip_pos_(z);

        *x = 320.0f + phd_f.cam.focal * sh4der_dot3_(d, phd_f.cam.r) * iz;
        *y = 240.0f - phd_f.cam.focal * sh4der_dot3_(d, phd_f.cam.u) * iz;
    }
    return 1;
}

static inline void phd_az_el_(float az, float el, float d[3]) {
    float sa, ca, se, ce;

    sh4der_sincos_(az, &sa, &ca);
    sh4der_sincos_(el, &se, &ce);
    d[0] = sa * ce; d[1] = se; d[2] = -ca * ce;
}

/* ---- the grid and its divides ---- */

static void phd_build_grid_(void) {
    const float fz = -phd_f.eye[2];          /* the eye's distance along the rail */
    const float n0 = sh4der_floor_((phd_f.d_min + fz) * (1.0f / PHD_DZ)) + 1.0f;
    unsigned i, j;

    for (j = 0; j < PHD_N; j++)
        for (i = 0; i < PHD_N; i++) {
            const unsigned v = j * PHD_N + i;
            const float w[3] = { ((float)i - 7.5f) * PHD_DX, 0.0f, -(n0 + (float)j) * PHD_DZ };
            const float d[3] = { w[0] - phd_f.eye[0], w[1] - phd_f.eye[1], w[2] - phd_f.eye[2] };
            const float x = sh4der_dot3_(d, phd_f.cam.r), y = sh4der_dot3_(d, phd_f.cam.u), z = sh4der_dot3_(d, phd_f.cam.f);
            const float fo = phd_f.cam.focal;
            float fade, far;
            int okx, oky;

            phd_vx[v] = x; phd_vy[v] = y; phd_vz[v] = z;
            /* x / z and y / z as screen places: n = focal x + 320 z, n = 240 z - focal y, over d = z */
            okx = sh4der_quaddiv_pq(&phd_rx, fo * x + 320.0f * z, z, &phd_pq[v][0], &phd_pq[v][1]);
            oky = sh4der_quaddiv_pq(&phd_ry, 240.0f * z - fo * y, z, &phd_pq[v][2], &phd_pq[v][3]);
            phd_in[v] = (uint8_t)(okx && oky);
            if (phd_in[v]) {
                const float iz = sh4der_recip_pos_(z);

                phd_sx[v] = 320.0f + fo * x * iz;
                phd_sy[v] = 240.0f - fo * y * iz;
            } else phd_sx[v] = phd_sy[v] = 0.0f;
            /* full near, gone by the far row, so a row coming in at the back is not seen to pop in */
            ph_smooth_(((float)j - 7.5f) * (1.0f / 7.5f) + (n0 * PHD_DZ - phd_f.d_min - fz) * (1.0f / (7.5f * PHD_DZ)), &far);
            fade = 1.0f - far;
            phd_now.x[v] = phd_sx[v]; phd_now.y[v] = phd_sy[v]; phd_now.ok[v] = phd_in[v];
            phd_now.argb[v] = ((uint32_t)(255.0f * sh4der_sat_(fade) + 0.5f) << 24) | ph_mix(PHD_C_GRID, PHD_C_FAR, sh4der_sat_(1.25f * far));
            sh4der_quaddiv_set(phd_tri[0][0][v], phd_pq[v][0], phd_pq[v][1]);
            sh4der_quaddiv_set(phd_tri[1][0][v], phd_pq[v][0], phd_pq[v][1]);
            sh4der_quaddiv_set(phd_tri[0][1][v], phd_pq[v][2], phd_pq[v][3]);
            sh4der_quaddiv_set(phd_tri[1][1][v], phd_pq[v][2], phd_pq[v][3]);
        }
}

/* a read-back's corners: each place from its pixels (both passes when `fine`), the colours and the drawn ones from
   this frame's grid */
static void phd_decode(const uint16_t *rb, unsigned fine, phd_grid_t *g) {
    unsigned v;

    for (v = 0; v < PHD_NV; v++) {
        const uint16_t cx = rb[phd_px(0u, 0u, v)], cy = rb[phd_px(0u, 1u, v)];
        const float tx = fine ? sh4der_quaddiv_t2(cx, rb[phd_px(1u, 0u, v)]) : sh4der_quaddiv_t1(cx);
        const float ty = fine ? sh4der_quaddiv_t2(cy, rb[phd_px(1u, 1u, v)]) : sh4der_quaddiv_t1(cy);

        g->x[v] = sh4der_quaddiv_answer(&phd_rx, tx);
        g->y[v] = sh4der_quaddiv_answer(&phd_ry, ty);
        g->argb[v] = phd_now.argb[v];
        g->ok[v] = phd_in[v];
    }
}

/* the largest distance, x and y apart, of a grid's drawn corners from the SH-4's divide this frame; the count */
static unsigned phd_err(const phd_grid_t *g, float *ex, float *ey) {
    unsigned v, n = 0u;

    *ex = *ey = 0.0f;
    for (v = 0; v < PHD_NV; v++) {
        if (!g->ok[v]) continue;
        *ex = shz_fmaxf(*ex, sh4der_abs_(g->x[v] - phd_sx[v]));
        *ey = shz_fmaxf(*ey, sh4der_abs_(g->y[v] - phd_sy[v]));
        n++;
    }
    return n;
}

/* ---- the screen's polygons ---- */

static inline sh4der_sqsend_rec_t *phd_add_(unsigned pass, unsigned n) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phd_np >= PHD_P_MAX || phd_ns + n > PHD_S_MAX) { phd_full++; return NULL; }
    phd_poly[phd_np].off = (uint16_t)phd_ns; phd_poly[phd_np].n = (uint8_t)n; phd_poly[phd_np].pass = (uint8_t)pass;
    phd_np++;
    v = &phd_s[phd_ns];
    phd_ns += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

/* a screen rectangle in one colour, or a colour at its top and one at its bottom */
static void phd_rect_(unsigned pass, float x0, float y0, float x1, float y1, float z, uint32_t top, uint32_t bottom) {
    sh4der_sqsend_rec_t *v = phd_add_(pass, 4u);

    if (!v) return;
    v[0].x = x0; v[0].y = y0; v[1].x = x1; v[1].y = y0; v[2].x = x1; v[2].y = y1; v[3].x = x0; v[3].y = y1;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].argb = v[1].argb = top;
    v[2].argb = v[3].argb = bottom;
}

/* a line from (x0, y0) to (x1, y1) as a quad `half` pixels to each side, its ends pushed out by `half` so lines meet
   with no notch; each end in its own colour */
static void phd_line_(unsigned pass, float x0, float y0, float x1, float y1, float half, float z, uint32_t c0, uint32_t c1) {
    const float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    sh4der_sqsend_rec_t *v;
    float k, nx, ny, ex, ey;

    if (!(l2 > 0.01f)) return;
    k = half * shz_inv_sqrtf(l2);
    nx = -dy * k; ny = dx * k; ex = dx * k; ey = dy * k;
    v = phd_add_(pass, 4u);
    if (!v) return;
    v[0].x = x0 - ex + nx; v[0].y = y0 - ey + ny;
    v[1].x = x1 + ex + nx; v[1].y = y1 + ey + ny;
    v[2].x = x1 + ex - nx; v[2].y = y1 + ey - ny;
    v[3].x = x0 - ex - nx; v[3].y = y0 - ey - ny;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].argb = v[3].argb = c0;
    v[1].argb = v[2].argb = c1;
}

static inline uint32_t phd_alpha_(uint32_t argb, float k) {
    return ((uint32_t)((float)(argb >> 24) * sh4der_sat_(k) + 0.5f) << 24) | (argb & 0xffffffu);
}

/* where a line along the floor, from corner b through the nearest row's corner a, meets the screen's bottom edge (20
   pixels under it): a straight line stays straight on the screen, so the two corners' places give it with no divide of
   the SH-4's per corner. 0 when the line does not run down the screen. */
#define PHD_REACH_Y   500.0f

static inline int phd_reach_(float ax, float ay, float bx, float by, float *x, float *y) {
    const float dy = ay - by;

    if (!(dy > 0.5f) || !(ay < PHD_REACH_Y)) return 0;
    *x = ax + (ax - bx) * (PHD_REACH_Y - ay) * sh4der_recip_pos_(dy);
    *y = PHD_REACH_Y;
    return 1;
}

/* every line of a grid between two drawn corners: across the floor, then along it, the lines along it carried on from
   the nearest row to the bottom of the screen */
static void phd_grid_lines_(const phd_grid_t *g, unsigned pass, float half, float alpha, float z, int own_colour, uint32_t rgb) {
    unsigned i, j;

    for (j = 0; j < PHD_N; j++)
        for (i = 0; i < PHD_N; i++) {
            const unsigned v = j * PHD_N + i;
            const uint32_t c0 = own_colour ? phd_alpha_(g->argb[v], alpha) : phd_alpha_((g->argb[v] & 0xff000000u) | rgb, alpha);

            if (!g->ok[v]) continue;
            if (i + 1u < PHD_N && g->ok[v + 1u]) {
                const uint32_t c1 = own_colour ? phd_alpha_(g->argb[v + 1u], alpha) : phd_alpha_((g->argb[v + 1u] & 0xff000000u) | rgb, alpha);

                phd_line_(pass, g->x[v], g->y[v], g->x[v + 1u], g->y[v + 1u], half, z, c0, c1);
            }
            if (j + 1u < PHD_N && g->ok[v + PHD_N]) {
                const uint32_t c1 = own_colour ? phd_alpha_(g->argb[v + PHD_N], alpha) : phd_alpha_((g->argb[v + PHD_N] & 0xff000000u) | rgb, alpha);

                phd_line_(pass, g->x[v], g->y[v], g->x[v + PHD_N], g->y[v + PHD_N], half, z, c0, c1);
                if (j == 0u) {
                    float ex, ey;

                    if (phd_reach_(g->x[v], g->y[v], g->x[v + PHD_N], g->y[v + PHD_N], &ex, &ey)) phd_line_(pass, ex, ey, g->x[v], g->y[v], half, z, c0, c0);
                }
            }
        }
}

/* the PVR's grid (a glow and a core of added light) and the SH-4's wire over it */
static void phd_lines(const phd_grid_t *g, int wire) {
    phd_grid_lines_(g, PHD_P_GLOW, 3.5f, 0.28f, 4.0f * PH_BG_Z, 1, 0u);
    phd_grid_lines_(g, PHD_P_CORE, 1.1f, 1.0f, 4.5f * PH_BG_Z, 1, 0u);
    if (wire) phd_grid_lines_(&phd_now, PHD_P_WIRE, 0.55f, 0.9f, 5.0f * PH_BG_Z, 0, PHD_C_WIRE);
}

/* the sun: flat bands top to bottom, solid above its middle and cut into stripes below it that slide down */
static void phd_build_sun_(float t) {
    float d[3], cx, cy, ys, ph;
    const float r = phd_f.cam.focal * PHD_SUN_R, per = 0.16f * r, band = sh4der_recip_pos_(1.15f * r);
    unsigned b;

    phd_az_el_(0.0f, PHD_SUN_EL, d);
    if (!phd_dir_(d, &cx, &cy)) return;
    ys = cy - 0.15f * r;
    for (b = 0; b < PHD_SUN_SLICES; b++) {   /* the solid top: slices thin enough to read as round, two flat colours */
        const float a = cy - r + (ys - (cy - r)) * (float)b * (1.0f / (float)PHD_SUN_SLICES);
        const float z = cy - r + (ys - (cy - r)) * (float)(b + 1u) * (1.0f / (float)PHD_SUN_SLICES);
        const float ha = sh4der_sqrt_(shz_fmaxf(r * r - (a - cy) * (a - cy), 0.0f)), hz = sh4der_sqrt_(shz_fmaxf(r * r - (z - cy) * (z - cy), 0.0f));
        sh4der_sqsend_rec_t *v;

        if (a >= 240.0f) break;
        v = phd_add_(PHD_P_SUN, 4u);
        if (!v) return;
        v[0].x = cx - ha; v[0].y = a; v[1].x = cx + ha; v[1].y = a; v[2].x = cx + hz; v[2].y = z; v[3].x = cx - hz; v[3].y = z;
        v[0].z = v[1].z = v[2].z = v[3].z = 1.4f * PH_BG_Z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | phd_c_sun[2u * b < PHD_SUN_SLICES ? 0u : 1u];
    }
    ph = sh4der_frac_(t * 0.4f) * per;
    for (b = 0; b < 9u; b++) {               /* the stripes: each gap wider than the last */
        const float rel = (float)b * (1.0f / 8.0f), gap = per * (0.12f + 0.5f * rel);
        float a = ys + per * ((float)b - 1.0f) + ph, z = a + per - gap, ha, hz;
        sh4der_sqsend_rec_t *v;

        a = shz_fmaxf(a, ys);
        z = shz_fminf(shz_fminf(z, cy + r), 240.0f);
        if (!(z > a + 0.5f)) continue;
        ha = sh4der_sqrt_(shz_fmaxf(r * r - (a - cy) * (a - cy), 0.0f));
        hz = sh4der_sqrt_(shz_fmaxf(r * r - (z - cy) * (z - cy), 0.0f));
        v = phd_add_(PHD_P_SUN, 4u);
        if (!v) return;
        v[0].x = cx - ha; v[0].y = a; v[1].x = cx + ha; v[1].y = a; v[2].x = cx + hz; v[2].y = z; v[3].x = cx - hz; v[3].y = z;
        v[0].z = v[1].z = v[2].z = v[3].z = 1.4f * PH_BG_Z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | phd_c_sun[2u + (unsigned)(3.0f * sh4der_sat_((0.5f * (a + z) - ys) * band) * 0.999f)];
    }
}

/* the two ranges: peaks, the first one's direction, the step between them, the least height and its spread (radians),
   the depth and the colour */
static const struct { unsigned n; float a0, step, el, el_more, z; uint32_t rgb; } phd_range[2] = {
    { 12u, -1.25f, 0.23f, 0.055f, 0.045f, 1.6f * PH_BG_Z, PHD_C_MTN_B },
    { 16u, -1.30f, 0.17f, 0.030f, 0.030f, 1.8f * PH_BG_Z, PHD_C_MTN_F },
};

/* one peak: a triangle on the horizon; the near range's ridges lit by the sun's glow. Out of line: inlined into its loop,
   the SH-4 compiler at -O3 with fast maths stops with an internal error */
static __attribute__((noinline)) void phd_peak_(unsigned layer, unsigned k) {
    const float step = phd_range[layer].step;
    const float az = phd_range[layer].a0 + step * (float)k + 0.06f * phd_rand_(k, 31u + layer);
    const float half = step * (0.55f + 0.35f * phd_rand_(k, 41u + layer)), lean = 0.3f * half * (phd_rand_(k, 51u + layer) - 0.5f);
    const float el = phd_range[layer].el + phd_range[layer].el_more * phd_rand_(k, 61u + layer);
    float d[3], x0, y0, x1, y1, x2, y2;
    sh4der_sqsend_rec_t *v;

    phd_az_el_(az - half, 0.0f, d);
    if (!phd_dir_(d, &x0, &y0)) return;
    phd_az_el_(az + lean, el, d);
    if (!phd_dir_(d, &x1, &y1)) return;
    phd_az_el_(az + half, 0.0f, d);
    if (!phd_dir_(d, &x2, &y2)) return;
    if (x2 < -20.0f || x0 > 660.0f) return;
    v = phd_add_(PHD_P_MTN, 3u);
    if (!v) return;
    v[0].x = x0; v[0].y = y0 + 2.0f; v[1].x = x1; v[1].y = y1; v[2].x = x2; v[2].y = y2 + 2.0f;
    v[0].z = v[1].z = v[2].z = phd_range[layer].z;
    v[0].argb = v[1].argb = v[2].argb = 0xff000000u | phd_range[layer].rgb;
    if (layer) {
        phd_line_(PHD_P_GLOW, x0, y0, x1, y1, 1.0f, 3.0f * PH_BG_Z, 0x10000000u | PHD_C_HAZE, 0x90000000u | PHD_C_HAZE);
        phd_line_(PHD_P_GLOW, x1, y1, x2, y2, 1.0f, 3.0f * PH_BG_Z, 0x90000000u | PHD_C_HAZE, 0x10000000u | PHD_C_HAZE);
    }
}

/* the mountains: a far range and a near one */
static void phd_build_mountains_(void) {
    unsigned layer, k;

    for (layer = 0; layer < 2u; layer++)
        for (k = 0; k < phd_range[layer].n; k++) phd_peak_(layer, k);
}

/* the sky's bands, the floor, the haze on the horizon and the stars */
static void phd_build_sky_(float t) {
    static const uint32_t band[4] = { PHD_C_SKY3, PHD_C_SKY2, PHD_C_SKY1, PHD_C_SKY0 };
    static const float edge[5] = { 0.0f, 36.0f, 90.0f, 160.0f, 600.0f };
    float hz, d[3], x;
    unsigned b;

    d[0] = phd_f.cam.f[0]; d[1] = 0.0f; d[2] = phd_f.cam.f[2];
    if (!phd_dir_(d, &x, &hz)) hz = 240.0f;
    for (b = 0; b < 4u; b++) {
        const float y1 = hz - edge[b], y0 = hz - edge[b + 1u];

        if (y1 <= -8.0f) break;
        phd_rect_(PHD_P_SKY, -8.0f, y0 < -8.0f ? -8.0f : y0, 648.0f, y1, 1.2f * PH_BG_Z, 0xff000000u | band[b], 0xff000000u | band[b]);
    }
    phd_rect_(PHD_P_FLOOR, -8.0f, hz, 648.0f, 488.0f, 2.0f * PH_BG_Z, 0xff000000u | PHD_C_FLOOR, 0xff000000u | PHD_C_FLOOR);
    phd_rect_(PHD_P_HAZE, -8.0f, hz - 12.0f, 648.0f, hz, 2.5f * PH_BG_Z, PHD_C_HAZE, 0x8c000000u | PHD_C_HAZE);
    phd_rect_(PHD_P_HAZE, -8.0f, hz, 648.0f, hz + 54.0f, 2.5f * PH_BG_Z, 0x8c000000u | PHD_C_HAZE, PHD_C_HAZE);
    for (b = 0; b < PHD_STARS; b++) {
        const float az = -1.1f + 2.2f * phd_rand_(b, 11u), el = 0.14f + 0.42f * phd_rand_(b, 12u), sz = phd_rand_(b, 13u) < 0.3f ? 1.5f : 1.0f;
        float s, c, sx, sy, dx, dy;

        phd_az_el_(az, el, d);
        if (!phd_dir_(d, &sx, &sy)) continue;
        phd_az_el_(0.0f, PHD_SUN_EL, d);
        if (phd_dir_(d, &dx, &dy)) {         /* none in front of the sun */
            const float r = phd_f.cam.focal * PHD_SUN_R + 6.0f;

            dx -= sx; dy -= sy;
            if (dx * dx + dy * dy < r * r) continue;
        }
        sh4der_sincos_(t * (1.5f + 2.0f * phd_rand_(b, 14u)) + 6.0f * phd_rand_(b, 15u), &s, &c);
        (void)c;
        phd_rect_(PHD_P_STAR, sx - sz, sy - sz, sx + sz, sy + sz, 3.0f * PH_BG_Z, 0xffe8e0ffu & (((uint32_t)(150.0f + 100.0f * s) << 24) | 0xffffffu),
                  0xffe8e0ffu & (((uint32_t)(150.0f + 100.0f * s) << 24) | 0xffffffu));
    }
}

/* ---- the craft: a low delta that glides ahead, leaning into the camera's turns ---- */

static inline sh4der_sqsend_rec_t *phd_wadd_(unsigned pass, unsigned n) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || phd_nwp >= PHD_WP_MAX || phd_nw + n > PHD_W_MAX) { phd_full++; return NULL; }
    phd_wpoly[phd_nwp].off = (uint16_t)phd_nw; phd_wpoly[phd_nwp].n = (uint8_t)n; phd_wpoly[phd_nwp].pass = (uint8_t)pass;
    phd_nwp++;
    v = &phd_w.src[phd_nw];
    phd_nw += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

static void phd_build_craft_(float t) {
    static const float shape[6][3] = {      /* right, up, forward */
        { 0.00f, 0.06f, 0.85f }, { -0.62f, 0.00f, -0.30f }, { 0.62f, 0.00f, -0.30f },
        { 0.00f, 0.17f, -0.22f }, { 0.00f, -0.05f, -0.30f }, { 0.00f, 0.05f, -0.34f },
    };
    static const uint8_t face[4][3] = { { 0, 3, 1 }, { 0, 2, 3 }, { 1, 3, 4 }, { 3, 2, 4 } };
    static const uint32_t col[4] = { PHD_C_SKIN, PHD_C_SKIN2, PHD_C_REAR, PHD_C_REAR2 };
    float s, c, sb, cb, fw[3], rt[3], up[3], ctr[3], p[6][3];
    unsigned i, k;

    sh4der_sincos_(t * (2.0f * PH_PI / PHD_SWAY_S), &s, &c);
    sh4der_sincos_(-0.25f * c, &sb, &cb);    /* the lean: into the turn */
    fw[0] = phd_f.cam.f[0]; fw[1] = 0.0f; fw[2] = phd_f.cam.f[2];
    sh4der_norm3_(fw);
    rt[0] = -fw[2] * cb; rt[1] = sb; rt[2] = fw[0] * cb;
    up[0] = fw[2] * sb; up[1] = cb; up[2] = -fw[0] * sb;
    sh4der_sincos_(t * (2.0f * PH_PI / 3.1f), &s, &c);
    for (i = 0; i < 3u; i++) ctr[i] = phd_f.eye[i] + fw[i] * PHD_CRAFT_D * phd_f.k;
    ctr[1] = PHD_CRAFT_Y + 0.03f * s;
    for (k = 0; k < 6u; k++)
        for (i = 0; i < 3u; i++) p[k][i] = ctr[i] + rt[i] * shape[k][0] + up[i] * shape[k][1] + fw[i] * shape[k][2];
    for (k = 0; k < 4u; k++) {
        sh4der_sqsend_rec_t *v = phd_wadd_(PHD_W_CRAFT, 3u);

        if (!v) return;
        for (i = 0; i < 3u; i++) { v[i].x = p[face[k][i]][0]; v[i].y = p[face[k][i]][1]; v[i].z = p[face[k][i]][2]; v[i].argb = 0xff000000u | col[k]; }
    }
    for (k = 0; k < 2u; k++) {               /* the engine: a hot core in a wider glow */
        const float w = k ? 0.06f : 0.13f, a = k ? 0.95f : 0.35f + 0.1f * s;
        sh4der_sqsend_rec_t *v = phd_wadd_(PHD_W_FLAME, 4u);

        if (!v) return;
        for (i = 0; i < 4u; i++) {
            const float sx = (i == 0u || i == 3u) ? -w : w, sy = i < 2u ? w : -w;
            unsigned a3;

            for (a3 = 0; a3 < 3u; a3++) (&v[i].x)[a3] = p[5][a3] + rt[a3] * sx + up[a3] * sy - fw[a3] * 0.02f * (float)k;
            v[i].argb = ((uint32_t)(255.0f * a) << 24) | PHD_C_WIRE;
        }
    }
}

/* the craft's neon outline, from its corners on the screen (call after ksma_pvr_project has filled phd_w.scr): the wings'
   leading edges in magenta, the tail's V in cyan, each a little nearer than the craft so the depth test keeps it */
static void phd_craft_edges(void) {
    /* the corners' records in phd_w: the nose 0, the left tip 2, the right tip 4, the bottom of the tail 8 */
    static const uint8_t edge[4][2] = { { 0, 2 }, { 0, 4 }, { 2, 8 }, { 8, 4 } };
    unsigned e;

    if (phd_nwp < 4u) return;
    for (e = 0; e < 4u; e++) {
        const sh4der_sqsend_rec_t *a = &phd_w.scr[edge[e][0]], *b = &phd_w.scr[edge[e][1]];
        const uint32_t rgb = e < 2u ? PHD_C_GRID : PHD_C_WIRE;
        const float z = 1.05f * shz_fmaxf(a->z, b->z);

        if (!(a->z > 0.0f) || !(b->z > 0.0f)) continue;
        phd_line_(PHD_P_EDGE, a->x, a->y, b->x, b->y, 2.6f, z, 0x40000000u | rgb, 0x40000000u | rgb);
        phd_line_(PHD_P_EDGE, a->x, a->y, b->x, b->y, 0.8f, z * 1.01f, 0xff000000u | rgb, 0xff000000u | rgb);
    }
}

/* ---- the frame ---- */

/* the frame's first part, at time t with the zoom k: the camera, and the grid with its divides, ready for the target */
static void phd_build_divides(float t, float k) {
    phd_f.t = t;
    phd_ns = phd_np = phd_full = 0u;
    phd_nw = phd_nwp = 0u;
    phd_camera_(t, k);
    phd_build_grid_();
}

/* the frame's second part, built while the PVR renders the target: the sky, the sun, the mountains and the craft */
static void phd_build_world(float t) {
    phd_build_sky_(t);
    phd_build_sun_(t);
    phd_build_mountains_();
    phd_build_craft_(t);
}

/* the whole frame at time t with the zoom k; the lines come after the read-back (phd_lines) */
static void phd_build(float t, float k) {
    phd_build_divides(t, k);
    phd_build_world(t);
}

/* ---- the expected result ---- */

/* the pixel the target should hold for corner v, `axis` 0 x 1 y, in a pass (row: the coarse pass's), when the chip's
   interpolation is exact: the texel at q / (p + q) */
static inline uint16_t phd_expect(unsigned v, unsigned axis, unsigned pass, unsigned row) {
    const float p = phd_pq[v][2u * axis], q = phd_pq[v][2u * axis + 1u];

    return sh4der_quaddiv_code(sh4der_quaddiv_u(p, q, 1.0f, 0.5f), pass ? SH4DER_QUADDIV_FINE : 1u, pass ? 0u : row);
}

/* the SH-4's own divide of corner v, the expected place of the check: a true divide */
static inline void phd_true(unsigned v, float *x, float *y) {
    const float fo = phd_f.cam.focal;

    *x = 320.0f + sh4der_div_(fo * phd_vx[v], phd_vz[v]);
    *y = 240.0f - sh4der_div_(fo * phd_vy[v], phd_vz[v]);
}

#endif /* PH_DIV_H */
