/* SH4DER-PVR demo: the PVR hacks disc's fog shaft scene (a canyon at sunset), no KallistiOS in it

   demo/pvrhacks/ph_fog.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A canyon at sunset, flown down on rails: terracotta walls lit on one side and plum in shade on the other, a mauve
   floor in stripes that run toward the camera, a peach haze that thickens toward the horizon. Shafts of sun fall
   through notches in the left rim across the canyon, and five teal paper darts fly ahead of the camera; each dart that
   flies into a shaft flashes white. All of it from the fog unit (include/sh4der_fogcurve.h):
     - the world (floor and walls) in table fog: the haze is one fog table, a curve of each pixel's distance;
     - two haze sheets over the floor and each shaft (a see-through box) in fog mode 2: their alpha is the table's value
       at each pixel's own depth, so a shaft is clear right in front of the camera and the camera flies through it;
     - the darts in per-vertex fog toward white: the flash's amount in each corner's offset alpha. Their haze by distance
       is in their vertex colour, worked out on the SH-4 from the same table.

   This file holds the scene, the darts' flashes, the fog table's graph, and the check's layout and its expected
   result: a see-through sheet whose 1/w runs over nearly eight halvings of the distance, drawn in mode 2 into a
   128 x 256 target, each pixel worked out from the table as the chip reads it; and a quad in per-vertex fog whose
   amount runs from 0 to 255. ph_s8.c draws it; test/ph_fog_test.c checks it on the host. */

#ifndef PH_FOG_H
#define PH_FOG_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_fogcurve.h"
#include "sh4der_chase.h"
#include "sh4der_sqsend.h"

#define PHF_SEG_M       4.0f                /* a wall slab's length along the canyon, and a floor stripe's */
#define PHF_SEGS        36u                 /* slabs per wall in view: 144 m of canyon */
#define PHF_PERIOD      960u                /* slabs before the canyon repeats (a whole number of shaft spacings) */
#define PHF_W           6.0f                /* half the canyon's width */
#define PHF_H           10.0f               /* the rim's height */
#define PHF_NOTCH       3.5f                /* how far the rim dips where a shaft comes in */
#define PHF_SHAFT_EVERY 6u                  /* a notch and a shaft every this many slabs of the left wall */
#define PHF_SHAFTS_MAX  8u
#define PHF_SHAFT_UP    5.0f                /* metres a shaft carries on above the rim */
#define PHF_DARTS       5u
#define PHF_NEAR_M      0.3f
#define PHF_SPEED       9.0f                /* metres per second down the canyon */
#define PHF_SWAY_S      14.0f               /* the camera's sway repeats */
#define PHF_SHEET_Y0    0.7f                /* the haze sheets' heights over the floor */
#define PHF_SHEET_Y1    1.7f
#define PHF_FLASH_DELAY 0.05f               /* the flash reaches a dart's wingtips this long after its nose */
#define PHF_DART_SPAN   1.0f                /* a dart's half span, wingtip to middle */
#define PHF_DART_RISE   0.42f               /* how far its wingtips stand above its spine: a V seen from behind */
#define PHF_DART_KEEL   0.4f                /* how far its keel hangs under its spine */
#define PHF_LIT_A       0.4f                /* a shaft's patch of light on the floor, added */

/* the sun's travel, fixed: down to the right, a little toward the camera (unit length) */
#define PHF_LX          0.7493f
#define PHF_LY          (-0.6556f)
#define PHF_LZ          0.0937f

/* the look: few colours, loud, orange against teal */
#define PHF_C_HAZE      0xf29c66u           /* the haze and the shafts: the table fog colour */
#define PHF_C_SKY0      0x3b1f5eu           /* the sky, top down */
#define PHF_C_SKY1      0x7a2f6eu
#define PHF_C_SKY2      0xd2506au
#define PHF_C_SKY3      0xff8a5cu
#define PHF_C_LIT       0xe2622au           /* the right wall's face, in the sun */
#define PHF_C_LIT_END   0xa8401fu
#define PHF_C_SHADE     0x5e2a66u           /* the left wall's face, in shade */
#define PHF_C_SHADE_END 0x47204fu
#define PHF_C_FLOOR_A   0x7c3358u
#define PHF_C_FLOOR_B   0x6a2b4cu
#define PHF_C_GOLD      0xffd27au           /* a shaft's patch on the floor */
#define PHF_C_MESA      0x8a3a6au
#define PHF_C_WING_A    0x1fd6c4u
#define PHF_C_WING_B    0x12a89cu
#define PHF_C_KEEL      0x0b6b66u
#define PHF_C_FLASH     0xffffffu           /* the vertex fog colour */

enum { PHF_P_SKY, PHF_P_FLOOR, PHF_P_WALL, PHF_P_DART, PHF_P_SHEET, PHF_P_SHAFT, PHF_P_LIT, PHF_P_N };

/* what the fog does: everything; the sheets and shafts without mode 2 (a fixed alpha); the world without table fog */
enum { PHF_SHOW_ALL, PHF_SHOW_FLAT, PHF_SHOW_NOFOG, PHF_SHOWS };
#define PHF_FLAT_A      0.35f               /* the flat sheets' and shafts' alpha */

#define PHF_V_MAX       2048u
#define PHF_POLY_MAX    512u

static struct { sh4der_sqsend_rec_t src[PHF_V_MAX]; sh4der_sqsend_rec_t gap; sh4der_sqsend_rec_t scr[PHF_V_MAX]; } phf_v;
static ph_poly_t phf_poly[PHF_POLY_MAX];
static unsigned  phf_npoly, phf_nv, phf_nv_world, phf_full;
static struct { float eye[3], target[3], horizon; sh4der_chase_cam_t cam; shz_mat4x4_t mtx; } phf_f;

/* the table as it is in the chip: the darts' haze is worked out from it */
static struct { float tbl[SH4DER_FOGCURVE_TABLE]; float far; uint32_t rgb; int world; } phf_t;

/* a shaft: the notch's rectangle at the rim (x0 .. x1, z0 .. z1) at height h */
typedef struct { float x0, x1, z0, z1, h; } phf_shaft_t;
static phf_shaft_t phf_shaft[PHF_SHAFTS_MAX];
static unsigned    phf_nshaft;

/* the darts: where each is, the time since its last flash began, whether it was in a shaft last frame */
static struct { float p[PHF_DARTS][3], bank[PHF_DARTS], yaw[PHF_DARTS], since[PHF_DARTS]; int inside[PHF_DARTS], fire; unsigned flashes; } phf_d;

static inline uint32_t phf_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float phf_rand_(uint32_t k, uint32_t salt) { return (float)(phf_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

static void phf_init(void) {
    unsigned j;

    ph_strip_init();
    memset(&phf_d, 0, sizeof phf_d);
    for (j = 0; j < PHF_DARTS; j++) phf_d.since[j] = 10.0f;
}

/* the table in the chip, as phf_build reads it for the darts' haze: `world` 0 when the world has no table fog */
static void phf_set_table(const float tbl[SH4DER_FOGCURVE_TABLE], float far, uint32_t rgb, int world) {
    memcpy(phf_t.tbl, tbl, sizeof phf_t.tbl);
    phf_t.far = far;
    phf_t.rgb = rgb;
    phf_t.world = world;
}

/* ---- the camera ---- */

static void phf_camera_(float t) {
    float s, c, s2, c2, d[3];

    sh4der_sincos_(t * (2.0f * PH_PI / PHF_SWAY_S), &s, &c);
    sh4der_sincos_(t * (2.0f * PH_PI / 5.0f), &s2, &c2);
    phf_f.eye[0] = 1.1f * s; phf_f.eye[1] = 3.6f + 0.15f * s2; phf_f.eye[2] = 0.0f;
    phf_f.target[0] = 0.4f * s; phf_f.target[1] = 2.0f; phf_f.target[2] = -24.0f;
    sh4der_chase_cam_look(&phf_f.cam, phf_f.eye, phf_f.target, PH_FOCAL);
    sh4der_chase_cam_matrix(&phf_f.cam, &phf_f.mtx);
    d[0] = phf_f.cam.f[0]; d[1] = 0.0f; d[2] = phf_f.cam.f[2];
    sh4der_norm3_(d);
    phf_f.horizon = 240.0f - PH_FOCAL * sh4der_dot3_(phf_f.cam.u, d) / sh4der_dot3_(phf_f.cam.f, d);
}

/* a point's distance along the view */
static inline float phf_depth_(const float *p) {
    const float d[3] = { p[0] - phf_f.eye[0], p[1] - phf_f.eye[1], p[2] - phf_f.eye[2] };

    return sh4der_dot3_(d, phf_f.cam.f);
}

static inline sh4der_sqsend_rec_t *phf_add_(unsigned pass, unsigned n) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phf_npoly >= PHF_POLY_MAX || phf_nv + n > PHF_V_MAX) { phf_full++; return NULL; }
    phf_poly[phf_npoly].off = (uint16_t)phf_nv; phf_poly[phf_npoly].n = (uint8_t)n; phf_poly[phf_npoly].pass = (uint8_t)pass;
    phf_npoly++;
    v = &phf_v.src[phf_nv];
    phf_nv += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].u = v[i].v = 0.5f; v[i].oargb = 0u; }
    return v;
}

/* a world polygon of n corners (at most 7) in one colour (with its alpha), cut at the near plane */
static void phf_poly_(unsigned pass, unsigned n, const float (*p)[3], uint32_t argb) {
    sh4der_chase_vert_t in[SH4DER_CHASE_CLIP_MAX], out[SH4DER_CHASE_CLIP_MAX];
    sh4der_sqsend_rec_t *v;
    unsigned i, m;

    if (n < 3u || n >= SH4DER_CHASE_CLIP_MAX) return;
    for (i = 0; i < n; i++) {
        in[i].p[0] = p[i][0]; in[i].p[1] = p[i][1]; in[i].p[2] = p[i][2];
        in[i].u = in[i].v = 0.5f;
        in[i].argb = argb;
    }
    m = sh4der_chase_cam_clip(&phf_f.cam, PHF_NEAR_M, in, n, out);
    if (m < 3u) return;
    v = phf_add_(pass, m);
    if (!v) return;
    for (i = 0; i < m; i++) { v[i].x = out[i].p[0]; v[i].y = out[i].p[1]; v[i].z = out[i].p[2]; v[i].argb = argb; }
}

static inline void phf_quad_(unsigned pass, const float a[3], const float b[3], const float c[3], const float d[3], uint32_t argb) {
    const float q[4][3] = { { a[0], a[1], a[2] }, { b[0], b[1], b[2] }, { c[0], c[1], c[2] }, { d[0], d[1], d[2] } };

    phf_poly_(pass, 4u, q, argb);
}

/* ---- the floor, the walls and the shafts ---- */

/* the slab k's place in the canyon: its index along the view i, its near edge z0 for the scroll s */
static inline float phf_slab_z_(unsigned i, float s) {
    return 4.0f - (float)i * PHF_SEG_M + sh4der_frac_(s * (1.0f / PHF_SEG_M)) * PHF_SEG_M;
}

static inline unsigned phf_slab_k_(unsigned i, float s) {
    return (i + (unsigned)(s * (1.0f / PHF_SEG_M))) % PHF_PERIOD;
}

static void phf_build_floor_(float s) {
    const float x = PHF_W + 4.0f;
    unsigned i;

    for (i = 0; i < PHF_SEGS; i++) {
        const float z0 = phf_slab_z_(i, s), z1 = z0 - PHF_SEG_M;
        const float a[3] = { -x, 0.0f, z0 }, b[3] = { x, 0.0f, z0 }, c[3] = { x, 0.0f, z1 }, d[3] = { -x, 0.0f, z1 };

        phf_quad_(PHF_P_FLOOR, a, b, c, d, 0xff000000u | ((phf_slab_k_(i, s) & 1u) ? PHF_C_FLOOR_B : PHF_C_FLOOR_A));
    }
}

/* one wall: side -1 the left (in shade, with the notches), +1 the right (in the sun) */
static void phf_build_wall_(float s, int side) {
    const float sd = (float)side;
    unsigned i;

    for (i = 0; i < PHF_SEGS; i++) {
        const unsigned k = phf_slab_k_(i, s);
        const float z0 = phf_slab_z_(i, s), z1 = z0 - PHF_SEG_M;
        const float xin = sd * (PHF_W + 0.7f * (phf_rand_(k, side > 0 ? 11u : 12u) - 0.5f)), xout = sd * (PHF_W + 5.0f);
        const float tone = 0.92f + 0.14f * phf_rand_(k, side > 0 ? 13u : 14u);
        const int notch = side < 0 && k % PHF_SHAFT_EVERY == 0u;
        const float h = PHF_H + 2.5f * phf_rand_(k, side > 0 ? 15u : 16u) - (notch ? PHF_NOTCH : 0.0f);
        const uint32_t face = ph_shade(side > 0 ? PHF_C_LIT : PHF_C_SHADE, tone), end = ph_shade(side > 0 ? PHF_C_LIT_END : PHF_C_SHADE_END, tone);
        const float f0[3] = { xin, 0.0f, z0 }, f1[3] = { xin, h, z0 }, f2[3] = { xin, h, z1 }, f3[3] = { xin, 0.0f, z1 };
        const float e0[3] = { xout, 0.0f, z0 }, e1[3] = { xout, h, z0 };

        phf_quad_(PHF_P_WALL, f0, f1, f2, f3, face);
        phf_quad_(PHF_P_WALL, f0, e0, e1, f1, end);
        if (notch && phf_nshaft < PHF_SHAFTS_MAX) {
            phf_shaft_t *sh = &phf_shaft[phf_nshaft++];

            sh->x0 = xin - 1.6f; sh->x1 = xin + 0.8f;
            sh->z0 = z1 + 0.8f;  sh->z1 = z0 - 0.8f;
            sh->h = h;
        }
    }
}

/* a point moved along the sun's travel until its height is y */
static inline void phf_along_(const float p[3], float y, float out[3]) {
    const float t = (y - p[1]) * (1.0f / PHF_LY);

    out[0] = p[0] + PHF_LX * t; out[1] = y; out[2] = p[2] + PHF_LZ * t;
}

/* each shaft: a box along the sun's travel through its notch, from above the rim down to the floor, the long sides
   that face the camera (so the light is added once, not twice); and its patch of light on the floor */
static void phf_build_shafts_(void) {
    const uint32_t col = ((uint32_t)(255.0f * PHF_FLAT_A) << 24) | PHF_C_HAZE;
    const uint32_t gold = ((uint32_t)(255.0f * PHF_LIT_A) << 24) | PHF_C_GOLD;
    unsigned i, c;

    for (i = 0; i < phf_nshaft; i++) {
        const phf_shaft_t *sh = &phf_shaft[i];
        const float rim[4][3] = { { sh->x0, sh->h, sh->z1 }, { sh->x1, sh->h, sh->z1 }, { sh->x1, sh->h, sh->z0 }, { sh->x0, sh->h, sh->z0 } };
        float top[4][3], bot[4][3];

        for (c = 0; c < 4u; c++) {
            phf_along_(rim[c], sh->h + PHF_SHAFT_UP, top[c]);
            phf_along_(rim[c], 0.0f, bot[c]);
        }
        for (c = 0; c < 4u; c++) {
            const float *a = top[c], *b = top[(c + 1u) & 3u], *d = bot[c];
            const float e[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, g[3] = { d[0] - a[0], d[1] - a[1], d[2] - a[2] };
            const float out[3] = { a[0] - top[(c + 2u) & 3u][0], 0.0f, a[2] - top[(c + 2u) & 3u][2] };   /* away from the box */
            const float eye[3] = { phf_f.eye[0] - a[0], phf_f.eye[1] - a[1], phf_f.eye[2] - a[2] };
            float n[3];

            sh4der_cross_(e, g, n);
            if (sh4der_dot3_(n, out) < 0.0f) { n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2]; }
            if (sh4der_dot3_(n, eye) > 0.0f) phf_quad_(PHF_P_SHAFT, a, b, bot[(c + 1u) & 3u], d, col);
        }
        for (c = 0; c < 4u; c++) bot[c][1] = 0.03f;
        phf_quad_(PHF_P_LIT, bot[0], bot[1], bot[2], bot[3], gold);
    }
}

/* 1 when p is inside a shaft's box (between the floor and the rim) */
static inline int phf_in_shaft_(const phf_shaft_t *sh, const float p[3]) {
    float q[3];

    if (!(p[1] < sh->h) || p[1] < 0.0f) return 0;
    phf_along_(p, sh->h, q);
    return q[0] >= sh->x0 && q[0] <= sh->x1 && q[2] >= sh->z0 && q[2] <= sh->z1;
}

static void phf_build_sheets_(void) {
    const float x = PHF_W + 4.0f, z0 = 2.0f, z1 = 4.0f - (float)PHF_SEGS * PHF_SEG_M;
    const uint32_t col = ((uint32_t)(255.0f * PHF_FLAT_A) << 24) | PHF_C_HAZE;
    unsigned s;

    for (s = 0; s < 2u; s++) {
        const float y = s ? PHF_SHEET_Y1 : PHF_SHEET_Y0;
        const float a[3] = { -x, y, z0 }, b[3] = { x, y, z0 }, c[3] = { x, y, z1 }, d[3] = { -x, y, z1 };

        phf_quad_(PHF_P_SHEET, a, b, c, d, col);
    }
}

/* ---- the darts ---- */

/* dart j at time t: its place, its bank (radians, into its turn) and its yaw (radians, its nose toward the way it
   weaves, so the camera behind it sees its wings at an angle and not edge on) */
static inline void phf_dart_at(unsigned j, float t, float p[3], float *bank, float *yaw) {
    const float ph = 1.3f * (float)j, w = 0.45f + 0.07f * (float)j;
    float s1, c1, s2, c2, s3, c3;

    sh4der_sincos_(w * t + ph, &s1, &c1);
    sh4der_sincos_(0.7f * t + 2.1f * (float)j, &s2, &c2);
    sh4der_sincos_(0.3f * t + (float)j, &s3, &c3);
    p[0] = 2.6f * s1;
    p[1] = 1.5f + 0.45f * (1.0f + s2);
    p[2] = -9.0f - 6.5f * (float)j + 1.5f * s3;
    *bank = -0.55f * c1;
    *yaw = 0.38f * c1;
    (void)c2; (void)c3;
}

/* the darts' flashes: a dart that comes into a shaft, or every dart when fire is set, begins a flash, at most once per
   SH4DER_FOGCURVE_FLASH_GAP */
static void phf_flash_step_(float dt) {
    unsigned j, i;

    for (j = 0; j < PHF_DARTS; j++) {
        int in = 0;

        for (i = 0; i < phf_nshaft && !in; i++) in = phf_in_shaft_(&phf_shaft[i], phf_d.p[j]);
        phf_d.since[j] += dt;
        if (((in && !phf_d.inside[j]) || phf_d.fire) && sh4der_fogcurve_flash_ok(phf_d.since[j])) {
            phf_d.since[j] = 0.0f;
            phf_d.flashes++;
        }
        phf_d.inside[j] = in;
    }
    phf_d.fire = 0;
}

/* one corner of a dart: its colour hazed by the table at its distance (as the world's table fog does it), the flash's
   amount, `delay` seconds after the dart's flash began, in its offset alpha */
static inline void phf_dart_corner_(sh4der_sqsend_rec_t *v, const float p[3], uint32_t rgb, float since, float delay) {
    float f = 0.0f;

    v->x = p[0]; v->y = p[1]; v->z = p[2];
    if (phf_t.world) f = sh4der_fogcurve_at_depth(phf_t.tbl, phf_t.far, phf_depth_(p));
    v->argb = 0xff000000u | ph_mix(rgb, phf_t.rgb, f);
    v->oargb = sh4der_fogcurve_oargb(sh4der_fogcurve_flash(since - delay, SH4DER_FOGCURVE_FLASH_S));
}

static void phf_build_darts_(void) {
    /* nose, left wingtip, right wingtip, tail, keel: right, up, along (toward the camera). The wings rise to their tips
       and the dart is yawed into its weave, so the camera, a little above and behind, sees a V and not a thin line */
    static const float shape[5][3] = { { 0.0f, 0.0f, -1.1f }, { -PHF_DART_SPAN, PHF_DART_RISE, 0.85f }, { PHF_DART_SPAN, PHF_DART_RISE, 0.85f },
                                       { 0.0f, 0.02f, 0.7f }, { 0.0f, -PHF_DART_KEEL, 0.45f } };
    static const float delay[5] = { 0.0f, PHF_FLASH_DELAY, PHF_FLASH_DELAY, 0.6f * PHF_FLASH_DELAY, 0.4f * PHF_FLASH_DELAY };
    static const uint8_t tri[3][3] = { { 0, 1, 3 }, { 0, 3, 2 }, { 0, 4, 3 } };
    static const uint32_t col[3] = { PHF_C_WING_A, PHF_C_WING_B, PHF_C_KEEL };
    unsigned j, c, t;

    for (j = 0; j < PHF_DARTS; j++) {
        float s, co, sy, cy, w[5][3];

        sh4der_sincos_(phf_d.bank[j], &s, &co);
        sh4der_sincos_(phf_d.yaw[j], &sy, &cy);
        for (c = 0; c < 5u; c++) {
            const float x = co * shape[c][0] - s * shape[c][1], z = shape[c][2];   /* rolled, then turned */

            w[c][0] = phf_d.p[j][0] + cy * x - sy * z;
            w[c][1] = phf_d.p[j][1] + s * shape[c][0] + co * shape[c][1];
            w[c][2] = phf_d.p[j][2] + sy * x + cy * z;
            if (phf_depth_(w[c]) < 2.0f) break;
        }
        if (c < 5u) continue;
        for (t = 0; t < 3u; t++) {
            sh4der_sqsend_rec_t *v = phf_add_(PHF_P_DART, 3u);

            if (!v) return;
            for (c = 0; c < 3u; c++) phf_dart_corner_(&v[c], w[tri[t][c]], col[t], phf_d.since[j], delay[tri[t][c]]);
        }
    }
}

/* ---- the sky ---- */

/* the sky in screen-space bands, the mesas on the horizon at the canyon's end, and the haze under the horizon */
static void phf_build_sky_(void) {
    static const uint32_t band[5] = { PHF_C_HAZE, PHF_C_SKY3, PHF_C_SKY2, PHF_C_SKY1, PHF_C_SKY0 };
    static const float edge[6] = { 0.0f, 22.0f, 60.0f, 120.0f, 200.0f, 900.0f };
    const float h = phf_f.horizon, z = 2.0f * PH_BG_Z;
    sh4der_sqsend_rec_t *v;
    unsigned b;

    for (b = 0; b < 5u; b++) {
        const float y1 = h - edge[b], y0 = h - edge[b + 1u];

        if (y1 <= -8.0f) break;
        v = phf_add_(PHF_P_SKY, 4u);
        if (!v) return;
        v[0].x = -8.0f;  v[0].y = y0 < -8.0f ? -8.0f : y0;
        v[1].x = 648.0f; v[1].y = v[0].y;
        v[2].x = 648.0f; v[2].y = y1;
        v[3].x = -8.0f;  v[3].y = y1;
        v[0].z = v[1].z = v[2].z = v[3].z = z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | band[b];
    }
    v = phf_add_(PHF_P_SKY, 4u);
    if (!v) return;
    v[0].x = -8.0f; v[0].y = h; v[1].x = 648.0f; v[1].y = h; v[2].x = 648.0f; v[2].y = 488.0f; v[3].x = -8.0f; v[3].y = 488.0f;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | PHF_C_HAZE;
    for (b = 0; b < 6u; b++) {               /* flat-topped mesas: a trapezoid each */
        const float cx = 170.0f + 60.0f * (float)b + 20.0f * phf_rand_(b, 71u), w = 18.0f + 22.0f * phf_rand_(b, 72u);
        const float top = h - 8.0f - 16.0f * phf_rand_(b, 73u), base = h + 1.0f;

        v = phf_add_(PHF_P_SKY, 4u);
        if (!v) return;
        v[0].x = cx - w;        v[0].y = base;
        v[1].x = cx - 0.6f * w; v[1].y = top;
        v[2].x = cx + 0.6f * w; v[2].y = top;
        v[3].x = cx + w;        v[3].y = base;
        v[0].z = v[1].z = v[2].z = v[3].z = 3.0f * PH_BG_Z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | ph_mix(PHF_C_MESA, PHF_C_HAZE, 0.45f + 0.2f * phf_rand_(b, 74u));
    }
}

/* ---- the frame ---- */

/* the frame for the scroll s (metres flown), the time t, the time since the last frame dt (the flashes' clock); the
   world first (the first phf_nv_world records), then the sky (screen space). The sheets' and shafts' vertex alpha is
   PHF_FLAT_A, which counts only under a header without mode 2 */
static void phf_build(float s, float t, float dt) {
    unsigned j;

    phf_npoly = phf_nv = phf_full = phf_nshaft = 0u;
    phf_camera_(t);
    phf_build_floor_(s);
    phf_build_wall_(s, -1);
    phf_build_wall_(s, 1);
    phf_build_shafts_();
    phf_build_sheets_();
    for (j = 0; j < PHF_DARTS; j++) phf_dart_at(j, t, phf_d.p[j], &phf_d.bank[j], &phf_d.yaw[j]);
    phf_flash_step_(dt);
    phf_build_darts_();
    phf_nv_world = phf_nv;
    phf_build_sky_();
}

static void phf_after_project(void) {
    unsigned i;

    for (i = phf_nv_world; i < phf_nv; i++) phf_v.scr[i] = phf_v.src[i];
}

/* ---- the table's graph (top right): near on the left, far on the right, one column per entry ---- */

#define PHF_GRAPH_W   128.0f
#define PHF_GRAPH_H   56.0f

static sh4der_sqsend_rec_t phf_graph[2u * SH4DER_FOGCURVE_TABLE] __attribute__((aligned(32)));

/* the graph as one strip of two rows (the base, the curve), every column at least 2 pixels tall */
static void phf_graph_build(float x0, float y0, uint32_t argb) {
    unsigned k;

    for (k = 0; k < SH4DER_FOGCURVE_TABLE; k++) {
        const float x = x0 + PHF_GRAPH_W * (float)(128u - k) * (1.0f / 128.0f);
        const float v = (float)sh4der_fogcurve_byte(phf_t.tbl[k]) * (1.0f / 255.0f);
        sh4der_sqsend_rec_t *b = &phf_graph[2u * k], *u = b + 1;

        b->flags = u->flags = PH_CMD_VERTEX;
        b->x = u->x = x;
        b->y = y0 + PHF_GRAPH_H;
        u->y = y0 + PHF_GRAPH_H - 2.0f - (PHF_GRAPH_H - 2.0f) * v;
        b->z = u->z = 9.0f;
        b->u = b->v = u->u = u->v = 0.0f;
        b->argb = u->argb = argb;
        b->oargb = u->oargb = 0u;
    }
}

/* ---- the check: a mode 2 sheet over nearly eight halvings of the distance, and a quad in per-vertex fog ---- */

#define PHF_TW        128u                  /* the check's target */
#define PHF_TH        256u
#define PHF_STRIPS    32u                   /* the sheet's strips, 8 rows each */
#define PHF_CK_OCT    7.9f                  /* halvings of the distance from the top row to the bottom: nearly eight */
#define PHF_CK_BG     0x103060u             /* the right half's ground, under the added sheet */
#define PHF_CK_SLACK  0.25f                 /* entries either side of a pixel's own 1/w the expected value may come from */
#define PHF_CK_CODES  2u                    /* green codes (of 63) a pixel may differ by */
#define PHF_CK_BLUE   0x2a5aa0u             /* the right half's base colour in the per-vertex case */

/* the three cases: the layered curve, far depth 128; the smooth curve, far depth 64; per-vertex fog */
enum { PHF_CK_LAYERS, PHF_CK_FAR, PHF_CK_VERTEX, PHF_CK_N };

static float phf_ck_z[PHF_STRIPS + 1u];     /* the sheet's 1/w at each strip edge */

/* a case's curve and far depth (the per-vertex case has none: the scene's) */
static inline void phf_ck_curve(unsigned ck, sh4der_fogcurve_t *c, float *far) {
    sh4der_fogcurve_init(c, ck == PHF_CK_LAYERS ? SH4DER_FOGCURVE_LAYERS : SH4DER_FOGCURVE_SMOOTH);
    *far = sh4der_fogcurve_far_held(ck == PHF_CK_FAR ? 64.0f : SH4DER_FOGCURVE_FAR);
}

/* the strip edges' 1/w for a far depth: the scaled 1/w from 1 at the top to 2^PHF_CK_OCT at the bottom, evenly in
   halvings (each edge PHF_CK_STEP times the one above it) */
#define PHF_CK_STEP   1.1866340f            /* 2^(PHF_CK_OCT / PHF_STRIPS) */

static void phf_ck_edges(float far) {
    const float inv = sh4der_div_(1.0f, far);
    float x = 1.0f;
    unsigned b;

    for (b = 0; b <= PHF_STRIPS; b++, x *= PHF_CK_STEP) phf_ck_z[b] = x * inv;
}

/* the 1/w of row y's pixels (sampled at the row's middle): straight across its strip, as the chip interpolates it */
static inline float phf_ck_invw(unsigned y) {
    const unsigned b = y / (PHF_TH / PHF_STRIPS);
    const float f = ((float)(y - b * (PHF_TH / PHF_STRIPS)) + 0.5f) * (1.0f / (float)(PHF_TH / PHF_STRIPS));

    return sh4der_lerp_(phf_ck_z[b], phf_ck_z[b + 1u], f);
}

static inline unsigned phf_green_(uint32_t rgb) { return ((rgb >> 8) & 255u) >> 2; }

/* the expected green code of a mode 2 pixel (column x, row y) with fog colour fog, as a range: the table read at the
   pixel's own place in it and PHF_CK_SLACK entries either side; left half blended over black, right half added over
   PHF_CK_BG */
static void phf_ck_sheet(const float *tbl, float far, uint32_t fog, unsigned x, unsigned y, unsigned *lo, unsigned *hi, unsigned *mid) {
    static const float slack[3] = { 0.0f, -PHF_CK_SLACK, PHF_CK_SLACK };
    const float pos = sh4der_fogcurve_entry(far, phf_ck_invw(y));
    const int add = x >= PHF_TW / 2u;
    unsigned s;

    *lo = 255u; *hi = 0u;
    for (s = 0; s < 3u; s++) {
        const unsigned a = (unsigned)(sh4der_fogcurve_at_entry(tbl, pos + slack[s]) * 255.0f + 0.5f);
        const unsigned g = phf_green_(sh4der_fogcurve_mode2(fog, add ? PHF_CK_BG : 0x000000u, a, add));

        if (s == 0u) *mid = g;
        if (g < *lo) *lo = g;
        if (g > *hi) *hi = g;
    }
}

/* the expected green code of the per-vertex case: the amount 255 (y + 0.5) / 256 toward white, over black on the left
   and PHF_CK_BLUE on the right, as a range one amount either side */
static void phf_ck_vertex(unsigned x, unsigned y, unsigned *lo, unsigned *hi, unsigned *mid) {
    const uint32_t base = x >= PHF_TW / 2u ? PHF_CK_BLUE : 0x000000u;
    const unsigned a = (unsigned)(255.0f * ((float)y + 0.5f) * (1.0f / (float)PHF_TH) + 0.5f);

    *mid = phf_green_(sh4der_fogcurve_vertex_mix(base, PHF_C_FLASH, a));
    *lo = phf_green_(sh4der_fogcurve_vertex_mix(base, PHF_C_FLASH, a ? a - 1u : 0u));
    *hi = phf_green_(sh4der_fogcurve_vertex_mix(base, PHF_C_FLASH, a < 255u ? a + 1u : 255u));
}

#endif /* PH_FOG_H */
