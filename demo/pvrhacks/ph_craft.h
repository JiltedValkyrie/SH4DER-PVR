/* SH4DER-PVR demo: the PVR hacks disc's second scene (a paper squadron at golden hour), no KallistiOS in it

   demo/pvrhacks/ph_craft.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   Eight paper darts weave in a V over a scrolling floor, lit from low on the left. No craft is transformed on the SH-4:
   the PVR blends each vertex's stored views through its texture filter (include/sh4der_bakeview.h) into a small render
   target, and each vertex's screen place is two look-ups in its craft's tables. The floor and the sky are drawn the
   usual way.

   This file holds the dart, the formation, the camera, the floor and the sky, the row quads each craft sends to the
   render target, the model of what the target then holds, the route from a read-back to screen triangles, and the true
   projection the route is measured against. ph_s2.c draws it; test/ph_craft_test.c checks it on the host. */

#ifndef PH_CRAFT_H
#define PH_CRAFT_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_bakeview.h"
#include "sh4der_chase.h"
#include "sh4der_guard.h"
#include "sh4der_sqsend.h"

#define PHC_N           8u                  /* craft */
#define PHC_NV          29u                 /* a dart's vertices */
#define PHC_NT          42u                 /* and triangles */
#define PHC_TW          64u                 /* the render target's side */
#define PHC_LOOP_S      24.0f               /* the weave repeats */
#define PHC_SPEED       7.0f                /* metres a second over the floor */
#define PHC_FLOOR_Y     (-2.4f)
#define PHC_TILE        2.0f
#define PHC_TILES       26u
#define PHC_NEAR_M      0.3f

/* the key tables: 16 yaw keys, or the coarse 8 */
enum { PHC_K16, PHC_K8, PHC_KN };
/* the textures: x, y, z (toward the eye) a vertex, and the light a face */
enum { PHC_TX, PHC_TY, PHC_TZ, PHC_TL, PHC_TN };
/* the passes */
enum { PHC_P_SKY, PHC_P_FLOOR, PHC_P_CRAFT, PHC_P_BLOB, PHC_P_WIRE, PHC_P_N };
/* the materials */
enum { PHC_M_IVORY, PHC_M_TERRA, PHC_M_CANOPY, PHC_M_GLOW, PHC_M_N };

/* ---- the look: golden hour, a flat warm palette ---- */
#define PHC_C_SKY0   0x3b2a6eu              /* the top of the sky */
#define PHC_C_SKY1   0x7a3a83u
#define PHC_C_SKY2   0xc0507au
#define PHC_C_SKY3   0xee7a5cu
#define PHC_C_SKY4   0xffa24au
#define PHC_C_SKY5   0xffc86bu              /* the horizon */
#define PHC_C_SUN    0xfff0b0u
#define PHC_C_FLOOR_A 0xd98a5au
#define PHC_C_FLOOR_B 0xe7b47au
#define PHC_C_HAZE   0xf3b77au
static const uint32_t phc_mat_rgb[PHC_M_N] = { 0xf6e7c8u, 0xc8553du, 0x1f6f78u, 0xffb347u };
#define PHC_C_WIRE   0xffe14au
#define PHC_AMBIENT  0.38f
#define PHC_KEY      0.78f

/* ---- the dart: nose along -z, y up, about 1 unit from its middle to its nose ---- */
static const float phc_dart_v[PHC_NV][3] = {
    {  0.00f,  0.02f, -1.00f },                                                                  /* 0 the nose */
    {  0.00f,  0.15f, -0.40f }, {  0.13f,  0.02f, -0.40f }, {  0.00f, -0.10f, -0.40f }, { -0.13f,  0.02f, -0.40f },   /* 1-4 */
    {  0.00f,  0.20f,  0.35f }, {  0.17f,  0.02f,  0.35f }, {  0.00f, -0.13f,  0.35f }, { -0.17f,  0.02f,  0.35f },   /* 5-8 */
    {  0.00f,  0.13f,  0.80f }, {  0.11f,  0.02f,  0.80f }, {  0.00f, -0.08f,  0.80f }, { -0.11f,  0.02f,  0.80f },   /* 9-12 */
    {  0.00f,  0.03f,  0.88f },                                                                  /* 13 the engine */
    {  0.12f,  0.02f, -0.25f }, {  1.00f, -0.03f,  0.62f }, {  0.14f,  0.02f,  0.66f }, {  0.38f,  0.08f,  0.40f }, {  0.38f, -0.03f,  0.40f },  /* 14-18 the right wing */
    { -0.12f,  0.02f, -0.25f }, { -1.00f, -0.03f,  0.62f }, { -0.14f,  0.02f,  0.66f }, { -0.38f,  0.08f,  0.40f }, { -0.38f, -0.03f,  0.40f },  /* 19-23 the left wing */
    {  0.00f,  0.17f,  0.30f }, {  0.00f,  0.55f,  0.86f }, {  0.00f,  0.12f,  0.84f }, {  0.035f, 0.27f,  0.62f }, { -0.035f, 0.27f,  0.62f }, /* 24-28 the fin */
};

static uint8_t phc_tri[PHC_NT][3], phc_mat[PHC_NT];
static float   phc_nrm[PHC_NT][3], phc_radius;

/* ---- the frame ---- */
typedef struct {
    int ok;                                 /* in front of the eye */
    float c[3], m[9], b[9];                 /* the centre, its turn (model to world, rows first) and its line of sight */
    float yaw, pitch;
    sh4der_bakeview_cell_t cell;
    float X, Y, depth, jx[2], jy[2];
} phc_craft_t;

typedef struct {
    unsigned keys;                          /* PHC_K16 or PHC_K8 */
    unsigned frac_bits;                     /* 0 .. 5: the filter's weights kept to this many bits (5: all) */
    unsigned drop;                          /* 0 .. 4: read-back bits ignored */
    unsigned shift;                         /* blocks each row starts later: every vertex takes another's place */
} phc_dial_t;

typedef struct {
    float eye[3], target[3];
    sh4der_chase_cam_t cam;
    sh4der_bakeview_cam_t bcam;
    shz_mat4x4_t mtx;                       /* world to (X, Y, W) for ksma_pvr_project */
    float horizon;                          /* the horizon's screen y */
    phc_craft_t k[PHC_N];
} phc_frame_t;

/* a row quad for the render target: its texture and the quad */
typedef struct { uint8_t tex, craft, slot; sh4der_bakeview_row_t q; } phc_row_t;

#define PHC_V_MAX     4096u
#define PHC_POLY_MAX  1200u
#define PHC_S_MAX     6144u
#define PHC_SPOLY_MAX 2400u
#define PHC_ROWS_MAX  (PHC_N * 12u)

static sh4der_bakeview_layout_t phc_lay[PHC_KN];
static uint8_t  phc_tex[PHC_KN][PHC_TN][SH4DER_BAKEVIEW_SIDE * SH4DER_BAKEVIEW_SIDE] __attribute__((aligned(32)));
static uint32_t phc_ctab[PHC_M_N][SH4DER_BAKEVIEW_CODES];   /* a face's colour from its light code */
static float    phc_light[3];               /* toward the light, against the line of sight */

/* the world's polygons (projected by the caller) and the screen's (already in pixels) */
static struct { ksma_sqsend_rec_t src[PHC_V_MAX]; ksma_sqsend_rec_t gap; ksma_sqsend_rec_t scr[PHC_V_MAX]; } phc_v;
static ph_poly_t phc_poly[PHC_POLY_MAX];
static unsigned   phc_npoly, phc_nv;
static ksma_sqsend_rec_t phc_s[PHC_S_MAX];
static ph_poly_t phc_spoly[PHC_SPOLY_MAX];
static unsigned   phc_nspoly, phc_ns, phc_full;
static phc_row_t  phc_rows[PHC_ROWS_MAX];
static unsigned   phc_nrows;
static phc_frame_t phc_f;
static float      phc_true[PHC_N][PHC_NV][3];   /* the true projection: X, Y, 1 / w */
static float      phc_err_max, phc_err_sum;      /* the route against it, pixels, this frame */
static unsigned   phc_err_n;

/* ---- the render target's layout: each craft's rows (x, y, z, then light) in columns of a block's width ---- */

static inline unsigned phc_slots(unsigned keys) {
    const sh4der_bakeview_layout_t *l = &phc_lay[keys];

    return 3u * sh4der_bakeview_rows(l, PHC_NV) + sh4der_bakeview_rows(l, PHC_NT);
}

static inline unsigned phc_col_w(unsigned keys) { return phc_lay[keys].across > 16u ? 32u : 16u; }

/* the first pixel of craft k's slot s */
static inline void phc_slot_xy(unsigned keys, unsigned k, unsigned s, unsigned *x, unsigned *y) {
    const unsigned g = k * phc_slots(keys) + s, w = phc_col_w(keys), cols = PHC_TW / w;

    *x = (g % cols) * w;
    *y = g / cols;
}

/* the target's rows a frame uses */
static inline unsigned phc_target_rows(unsigned keys) {
    const unsigned cols = PHC_TW / phc_col_w(keys);

    return (PHC_N * phc_slots(keys) + cols - 1u) / cols;
}

/* the slot of texture t's row of blocks r */
static inline unsigned phc_slot_of(unsigned keys, unsigned t, unsigned r) {
    return t < PHC_TL ? t * sh4der_bakeview_rows(&phc_lay[keys], PHC_NV) + r : 3u * sh4der_bakeview_rows(&phc_lay[keys], PHC_NV) + r;
}

/* ---- set up: the dart's triangles, faces turned outward, the materials, the keys baked ---- */

static inline void phc_add_tri_(unsigned *n, unsigned a, unsigned b, unsigned c, const float inside[3]) {
    const float *p = phc_dart_v[a], *q = phc_dart_v[b], *r = phc_dart_v[c];
    float e1[3] = { q[0] - p[0], q[1] - p[1], q[2] - p[2] }, e2[3] = { r[0] - p[0], r[1] - p[1], r[2] - p[2] }, nr[3], out[3];
    unsigned k;

    sh4der_cross_(e1, e2, nr);
    for (k = 0; k < 3u; k++) out[k] = (p[k] + q[k] + r[k]) * (1.0f / 3.0f) - inside[k];
    if (sh4der_dot3_(nr, out) < 0.0f) { const unsigned t = b; b = c; c = t; nr[0] = -nr[0]; nr[1] = -nr[1]; nr[2] = -nr[2]; }
    sh4der_norm3_(nr);
    phc_tri[*n][0] = (uint8_t)a; phc_tri[*n][1] = (uint8_t)b; phc_tri[*n][2] = (uint8_t)c;
    phc_nrm[*n][0] = nr[0]; phc_nrm[*n][1] = nr[1]; phc_nrm[*n][2] = nr[2];
    (*n)++;
}

/* a pyramid on each side of a thin base triangle (a wing, the fin): its faces turned away from the two apexes' middle */
static inline void phc_bipyramid_(unsigned *n, unsigned a, unsigned b, unsigned c, unsigned up, unsigned dn) {
    float in[3];
    unsigned k;

    for (k = 0; k < 3u; k++) in[k] = 0.5f * (phc_dart_v[up][k] + phc_dart_v[dn][k]);
    phc_add_tri_(n, a, b, up, in); phc_add_tri_(n, b, c, up, in); phc_add_tri_(n, c, a, up, in);
    phc_add_tri_(n, a, b, dn, in); phc_add_tri_(n, b, c, dn, in); phc_add_tri_(n, c, a, dn, in);
}

static void phc_mesh_(void) {
    unsigned n = 0, k, i;

    for (k = 0; k < 4u; k++) {              /* the body: the nose cone, two lofts between rings of four, the tail cap */
        const unsigned a = 1u + k, a2 = 1u + (k + 1u) % 4u;
        const float in_n[3] = { 0.0f, 0.02f, -0.6f }, in_t[3] = { 0.0f, 0.02f, 0.82f };

        phc_add_tri_(&n, 0u, a, a2, in_n);
        for (i = 0; i < 2u; i++) {
            const unsigned p = a + 4u * i, p2 = a2 + 4u * i, q = p + 4u, q2 = p2 + 4u;
            const float in[3] = { 0.0f, 0.02f, i ? 0.57f : -0.02f };

            phc_add_tri_(&n, p, q, p2, in);
            phc_add_tri_(&n, p2, q, q2, in);
        }
        phc_add_tri_(&n, 9u + k, 13u, 9u + (k + 1u) % 4u, in_t);
    }
    phc_bipyramid_(&n, 14u, 15u, 16u, 17u, 18u);
    phc_bipyramid_(&n, 19u, 20u, 21u, 22u, 23u);
    phc_bipyramid_(&n, 24u, 25u, 26u, 27u, 28u);
    for (i = 0; i < PHC_NT; i++) {
        const uint8_t *t = phc_tri[i];
        int has1 = 0, has5 = 0, has13 = 0;

        for (k = 0; k < 3u; k++) { has1 |= t[k] == 1u; has5 |= t[k] == 5u; has13 |= t[k] == 13u; }
        if (has13) phc_mat[i] = PHC_M_GLOW;
        else if (has1 && has5) phc_mat[i] = PHC_M_CANOPY;
        else if (t[0] >= 24u || phc_nrm[i][1] < -0.25f) phc_mat[i] = PHC_M_TERRA;
        else phc_mat[i] = PHC_M_IVORY;
    }
    phc_radius = 0.0f;
    for (i = 0; i < PHC_NV; i++) phc_radius = shz_fmaxf(phc_radius, sh4der_sqrt_(sh4der_dot3_(phc_dart_v[i], phc_dart_v[i])));
}

/* 1 when ready */
static int phc_init(void) {
    unsigned k, m, c;

    ph_strip_init();
    phc_mesh_();
    phc_light[0] = -0.72f; phc_light[1] = 0.42f; phc_light[2] = 0.55f;
    sh4der_norm3_(phc_light);
    if (!sh4der_bakeview_layout(&phc_lay[PHC_K16], 16u) || !sh4der_bakeview_layout(&phc_lay[PHC_K8], 8u)) return 0;
    memset(phc_tex, 0, sizeof phc_tex);
    for (k = 0; k < PHC_KN; k++) {
        if (phc_target_rows(k) > PHC_TW) return 0;
        if (!sh4der_bakeview_bake_xyz(&phc_lay[k], &phc_dart_v[0][0], sizeof phc_dart_v[0], PHC_NV, phc_radius,
                                      phc_tex[k][PHC_TX], phc_tex[k][PHC_TY], phc_tex[k][PHC_TZ])) return 0;
        if (!sh4der_bakeview_bake_light(&phc_lay[k], &phc_nrm[0][0], sizeof phc_nrm[0], PHC_NT, phc_light, PHC_AMBIENT, PHC_KEY,
                                        phc_tex[k][PHC_TL])) return 0;
    }
    for (m = 0; m < PHC_M_N; m++)
        for (c = 0; c < SH4DER_BAKEVIEW_CODES; c++) {
            const float b = 0.5f * (sh4der_bakeview_value(c, 0u) + 1.0f);   /* the code's brightness, 0 .. 1 */

            phc_ctab[m][c] = m == PHC_M_GLOW ? 0xff000000u | phc_mat_rgb[m] : ph_shade(phc_mat_rgb[m], 1.05f * b);
        }
    for (k = 0; k < PHC_V_MAX; k++) { phc_v.src[k].flags = PH_CMD_VERTEX; phc_v.src[k].u = phc_v.src[k].v = 0.0f; phc_v.src[k].oargb = 0u; }
    return 1;
}

/* ---- the motion: a pure function of the time ---- */

static const float phc_slot_off[PHC_N][3] = {   /* across, back, up: a V with one more at the back */
    { 0.0f, 0.0f, 0.0f }, { -1.3f, 1.1f, 0.35f }, { 1.3f, 1.1f, -0.25f }, { -2.6f, 2.2f, 0.10f },
    { 2.6f, 2.2f, 0.45f }, { -3.9f, 3.3f, -0.20f }, { 3.9f, 3.3f, 0.15f }, { 0.0f, 2.6f, 0.80f },
};
#define PHC_MID_BACK 1.8f                   /* the V's middle, this far back from the leader */

/* the heading over the floor: right and away from the eye */
static const float phc_head[3] = { 0.8f, 0.0f, -0.6f };
static const float phc_side[3] = { 0.6f, 0.0f, 0.8f };
static const float phc_home[3] = { 1.0f, 0.6f, -15.0f };

/* craft k's centre and turn (model to world) at time t, before the turn about the line of sight is taken out */
static void phc_pose_(float t, unsigned k, float c[3], float m[9]) {
    const float w = 2.0f * PH_PI / PHC_LOOP_S, ph = 0.9f * (float)k;
    float s1, c1, s2, c2, s3, c3, yaw, pitch, f[3], up[3], x[3], z[3];
    unsigned i;

    sh4der_sincos_(3.0f * w * t + ph, &s1, &c1);
    sh4der_sincos_(5.0f * w * t + 1.7f * ph, &s2, &c2);
    sh4der_sincos_(w * t, &s3, &c3);
    for (i = 0; i < 3u; i++)
        c[i] = phc_home[i] + phc_side[i] * (phc_slot_off[k][0] + 0.45f * s1 + 0.6f * s3) - phc_head[i] * phc_slot_off[k][1];
    c[1] += phc_slot_off[k][2] + 0.18f * s2;
    yaw = 0.32f * c1 * (3.0f * w) * 0.45f * 4.0f + 0.10f * s3;   /* the nose follows the weave */
    pitch = 0.10f * c2;
    sh4der_sincos_(yaw, &s1, &c1);
    sh4der_sincos_(pitch, &s2, &c2);
    for (i = 0; i < 3u; i++) f[i] = (phc_head[i] * c1 + phc_side[i] * s1) * c2;
    f[1] += s2;
    sh4der_norm3_(f);
    up[0] = 0.0f; up[1] = 1.0f; up[2] = 0.0f;
    z[0] = -f[0]; z[1] = -f[1]; z[2] = -f[2];  /* the model's +z is its tail */
    sh4der_cross_(up, z, x);
    sh4der_norm3_(x);
    sh4der_cross_(z, x, up);
    for (i = 0; i < 3u; i++) { m[3u * i] = x[i]; m[3u * i + 1u] = up[i]; m[3u * i + 2u] = z[i]; }
}

/* the camera: it rides beside the squadron and drifts a little */
static void phc_camera_(float t) {
    const float w = 2.0f * PH_PI / PHC_LOOP_S;
    float s, c, s2, c2, d[3];
    unsigned i;

    sh4der_sincos_(w * t, &s, &c);
    sh4der_sincos_(2.0f * w * t, &s2, &c2);
    for (i = 0; i < 3u; i++) d[i] = phc_home[i] - phc_head[i] * PHC_MID_BACK;   /* the V's middle */
    phc_f.target[0] = d[0] + 0.4f; phc_f.target[1] = d[1] - 0.3f; phc_f.target[2] = d[2];
    phc_f.eye[0] = d[0] - 1.0f + 1.0f * s;
    phc_f.eye[1] = d[1] + 3.0f + 0.3f * s2;
    phc_f.eye[2] = d[2] + 13.5f;
    sh4der_chase_cam_look(&phc_f.cam, phc_f.eye, phc_f.target, PH_FOCAL);
    sh4der_chase_cam_matrix(&phc_f.cam, &phc_f.mtx);
    for (i = 0; i < 3u; i++) {
        phc_f.bcam.eye[i] = phc_f.eye[i];
        phc_f.bcam.right[i] = phc_f.cam.r[i];
        phc_f.bcam.up[i] = phc_f.cam.u[i];
        phc_f.bcam.fwd[i] = phc_f.cam.f[i];
    }
    phc_f.bcam.focal = PH_FOCAL; phc_f.bcam.cx = 320.0f; phc_f.bcam.cy = 240.0f;
    d[0] = phc_f.cam.f[0]; d[1] = 0.0f; d[2] = phc_f.cam.f[2];   /* the horizon: a level direction ahead */
    sh4der_norm3_(d);
    phc_f.horizon = 240.0f - PH_FOCAL * sh4der_dot3_(phc_f.cam.u, d) / sh4der_dot3_(phc_f.cam.f, d);
}

/* ---- the polygons ---- */

static inline int phc_add_(unsigned pass, unsigned n, const float (*p)[3], uint32_t argb) {
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phc_npoly >= PHC_POLY_MAX || phc_nv + n > PHC_V_MAX) { phc_full++; return 0; }
    phc_poly[phc_npoly].off = (uint16_t)phc_nv; phc_poly[phc_npoly].n = (uint8_t)n; phc_poly[phc_npoly].pass = (uint8_t)pass;
    phc_npoly++;
    for (i = 0; i < n; i++) {
        ksma_sqsend_rec_t *v = &phc_v.src[phc_nv++];

        v->x = p[i][0]; v->y = p[i][1]; v->z = p[i][2]; v->argb = argb;
    }
    return 1;
}

/* a polygon already in screen pixels (x, y, 1 / w a corner) */
static inline ksma_sqsend_rec_t *phc_sadd_(unsigned pass, unsigned n) {
    ksma_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phc_nspoly >= PHC_SPOLY_MAX || phc_ns + n > PHC_S_MAX) { phc_full++; return NULL; }
    phc_spoly[phc_nspoly].off = (uint16_t)phc_ns; phc_spoly[phc_nspoly].n = (uint8_t)n; phc_spoly[phc_nspoly].pass = (uint8_t)pass;
    phc_nspoly++;
    v = &phc_s[phc_ns];
    phc_ns += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

static inline void phc_srect_(unsigned pass, float x0, float y0, float x1, float y1, float z, uint32_t argb) {
    ksma_sqsend_rec_t *v = phc_sadd_(pass, 4u);

    if (!v) return;
    v[0].x = x0; v[0].y = y0; v[1].x = x1; v[1].y = y0; v[2].x = x1; v[2].y = y1; v[3].x = x0; v[3].y = y1;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].argb = v[1].argb = v[2].argb = v[3].argb = argb;
}

/* the sky: bands above the horizon and a striped sun, low on the left, in screen space just in front of the background */
static void phc_build_sky_(void) {
    static const uint32_t band[6] = { PHC_C_SKY5, PHC_C_SKY4, PHC_C_SKY3, PHC_C_SKY2, PHC_C_SKY1, PHC_C_SKY0 };
    static const float edge[7] = { 0.0f, 26.0f, 60.0f, 104.0f, 160.0f, 230.0f, 900.0f };
    const float h = phc_f.horizon, z = 2.0f * PH_BG_Z, sx = 150.0f, sy = h - 58.0f, r = 46.0f;
    unsigned b;

    phc_srect_(PHC_P_SKY, -8.0f, h, 648.0f, 488.0f, z, 0xff000000u | PHC_C_HAZE);   /* under the horizon, behind the floor's far edge */
    for (b = 0; b < 6u; b++) {
        const float y1 = h - edge[b], y0 = h - edge[b + 1u];

        if (y1 <= -8.0f) break;
        phc_srect_(PHC_P_SKY, -8.0f, y0 < -8.0f ? -8.0f : y0, 648.0f, y1, z, 0xff000000u | band[b]);
    }
    for (b = 0; b < 9u; b++) {              /* the sun: slabs of a disc, the gaps widening toward its foot */
        const float y0 = -0.94f + (float)b * (1.94f / 9.0f), hh = (1.94f / 9.0f) * (b < 5u ? 1.0f : 1.05f - 0.11f * (float)(b - 4u));
        const float y1 = y0 + hh * 0.999f;
        const float w0 = sh4der_sqrt_(shz_fmaxf(1.0f - y0 * y0, 0.0f)) * r, w1 = sh4der_sqrt_(shz_fmaxf(1.0f - y1 * y1, 0.0f)) * r;
        ksma_sqsend_rec_t *v;

        if (w1 < 0.5f || sy + y1 * r > h) continue;
        v = phc_sadd_(PHC_P_SKY, 4u);
        if (!v) break;
        v[0].x = sx - w0; v[0].y = sy + y0 * r; v[1].x = sx + w0; v[1].y = sy + y0 * r;
        v[2].x = sx + w1; v[2].y = sy + y1 * r; v[3].x = sx - w1; v[3].y = sy + y1 * r;
        v[0].z = v[1].z = v[2].z = v[3].z = 3.0f * PH_BG_Z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | ph_mix(PHC_C_SUN, PHC_C_SKY5, 0.08f * (float)b);
    }
}

static inline int phc_ahead_(const float (*p)[3], unsigned n) {
    unsigned i;

    for (i = 0; i < n; i++) {
        const float d[3] = { p[i][0] - phc_f.eye[0], p[i][1] - phc_f.eye[1], p[i][2] - phc_f.eye[2] };

        if (!(sh4der_dot3_(d, phc_f.cam.f) > PHC_NEAR_M)) return 0;
    }
    return 1;
}

/* the floor: a checker that scrolls back under the squadron, fading into the haze */
static void phc_build_floor_(float t) {
    const float run = PHC_SPEED * t, sx = run * phc_head[0], sz = run * phc_head[2];
    const float ox = sx - sh4der_floor_(sx * (1.0f / (2.0f * PHC_TILE))) * 2.0f * PHC_TILE;
    const float oz = sz - sh4der_floor_(sz * (1.0f / (2.0f * PHC_TILE))) * 2.0f * PHC_TILE;
    const float x0 = phc_f.eye[0] - 0.5f * (float)PHC_TILES * PHC_TILE - ox, z0 = phc_f.eye[2] + 4.0f - oz;
    float q[4][3];
    unsigned i, j;

    for (j = 0; j < PHC_TILES; j++)
        for (i = 0; i < PHC_TILES; i++) {
            const float a = x0 + (float)i * PHC_TILE, z = z0 - (float)j * PHC_TILE;
            const float d = phc_f.eye[2] - z;
            float fade;

            q[0][0] = a;            q[0][1] = PHC_FLOOR_Y; q[0][2] = z;
            q[1][0] = a + PHC_TILE; q[1][1] = PHC_FLOOR_Y; q[1][2] = z;
            q[2][0] = a + PHC_TILE; q[2][1] = PHC_FLOOR_Y; q[2][2] = z - PHC_TILE;
            q[3][0] = a;            q[3][1] = PHC_FLOOR_Y; q[3][2] = z - PHC_TILE;
            if (!phc_ahead_(q, 4u)) continue;
            ph_smooth_((d - 12.0f) * (1.0f / 34.0f), &fade);
            (void)phc_add_(PHC_P_FLOOR, 4u, (const float (*)[3])q, 0xff000000u | ph_mix(((i + j) & 1u) ? PHC_C_FLOOR_A : PHC_C_FLOOR_B, PHC_C_HAZE, fade));
        }
}

/* a soft dark patch on the floor under each craft */
static void phc_build_blobs_(void) {
    unsigned k, i;

    for (k = 0; k < PHC_N; k++) {
        const float h = phc_f.k[k].c[1] - PHC_FLOOR_Y, r = 0.95f + 0.08f * h, a = sh4der_clamp_(0.42f - 0.05f * h, 0.12f, 0.42f);
        float q[8][3];

        if (!phc_f.k[k].ok) continue;
        for (i = 0; i < 8u; i++) {
            float s, c;

            sh4der_sincos_((float)i * (PH_PI / 4.0f), &s, &c);
            q[i][0] = phc_f.k[k].c[0] + r * c;
            q[i][1] = PHC_FLOOR_Y + 0.03f;
            q[i][2] = phc_f.k[k].c[2] + 0.62f * r * s;
        }
        if (phc_ahead_(q, 8u)) (void)phc_add_(PHC_P_BLOB, 8u, (const float (*)[3])q, ((uint32_t)(a * 255.0f) << 24) | 0x3a1420u);
    }
}

/* ---- each craft against its line of sight, and its row quads ---- */

/* the weights kept to `bits` bits (5: all), rounded, a carry moving to the next key */
static inline void phc_frac_(const sh4der_bakeview_layout_t *l, sh4der_bakeview_cell_t *c, unsigned bits) {
    const unsigned q = 1u << (5u - bits);

    if (bits >= 5u) return;
    c->wu = ((c->wu + q / 2u) / q) * q;
    c->wv = ((c->wv + q / 2u) / q) * q;
    if (c->wu >= SH4DER_BAKEVIEW_STEPS) { c->wu = 0u; c->i = (c->i + 1u) % l->yaw; }
    if (c->wv >= SH4DER_BAKEVIEW_STEPS) { c->wv = 0u; c->j++; }
    if (c->j >= SH4DER_BAKEVIEW_PITCH - 1u) { c->j = SH4DER_BAKEVIEW_PITCH - 1u; c->wv = 0u; }
}

/* the frame at time t: the camera, the craft, the floor, the sky, the blobs and the row quads. `sample` and `half` are the
   PVR's two HALF_OFFSET bits as sh4der_bakeview_row takes them. */
static void phc_build(float t, const phc_dial_t *d, float sample, float half) {
    const sh4der_bakeview_layout_t *l = &phc_lay[d->keys];
    unsigned k, tx, r;

    phc_npoly = phc_nv = phc_nspoly = phc_ns = phc_nrows = phc_full = 0u;
    phc_camera_(t);
    for (k = 0; k < PHC_N; k++) {
        phc_craft_t *c = &phc_f.k[k];
        float m0[9], rel[9], roll, sy, cy, sp, cp, cut[9];
        unsigned i, j;

        phc_pose_(t, k, c->c, m0);
        c->ok = sh4der_bakeview_los(phc_f.eye, c->c, phc_f.cam.u, c->b);
        if (!c->ok) continue;
        sh4der_bakeview_rel(c->b, m0, rel);
        sh4der_bakeview_angles(rel, &c->yaw, &c->pitch, &roll);
        /* the turn about the line of sight is not in the keys: the craft flies without it. Its turn in the world is
           rebuilt from yaw and pitch alone, so the true projection and the lighting see the same craft. */
        sh4der_sincos_(c->yaw, &sy, &cy);
        sh4der_sincos_(c->pitch, &sp, &cp);
        cut[0] = cy;       cut[1] = 0.0f; cut[2] = sy;
        cut[3] = sp * sy;  cut[4] = cp;   cut[5] = -sp * cy;
        cut[6] = -cp * sy; cut[7] = sp;   cut[8] = cp * cy;
        for (i = 0; i < 3u; i++)            /* m = b transposed x cut */
            for (j = 0; j < 3u; j++) c->m[3u * i + j] = c->b[i] * cut[j] + c->b[3u + i] * cut[3u + j] + c->b[6u + i] * cut[6u + j];
        c->ok = sh4der_bakeview_screen(&phc_f.bcam, c->c, c->b, &c->X, &c->Y, &c->depth, c->jx, c->jy) && c->depth > 2.0f;
        sh4der_bakeview_cell(l, c->yaw, c->pitch, &c->cell);
        phc_frac_(l, &c->cell, d->frac_bits);
    }
    phc_build_sky_();
    phc_build_floor_(t);
    phc_build_blobs_();
    for (tx = 0; tx < PHC_TN; tx++)         /* texture by texture, so one header serves each run */
        for (k = 0; k < PHC_N; k++) {
            const unsigned rows = sh4der_bakeview_rows(l, tx == PHC_TL ? PHC_NT : PHC_NV);

            if (!phc_f.k[k].ok) continue;
            for (r = 0; r < rows && phc_nrows < PHC_ROWS_MAX; r++) {
                phc_row_t *w = &phc_rows[phc_nrows++];
                const unsigned s = phc_slot_of(d->keys, tx, r);
                unsigned x, y;

                phc_slot_xy(d->keys, k, s, &x, &y);
                w->tex = (uint8_t)tx; w->craft = (uint8_t)k; w->slot = (uint8_t)s;
                sh4der_bakeview_row(l, &phc_f.k[k].cell, r, (float)x, (float)y, sample, half, &w->q);
                if (d->shift) {
                    const float du = (float)(d->shift * l->bw) * (1.0f / (float)SH4DER_BAKEVIEW_SIDE);

                    w->q.u0 += du; w->q.u1 += du;
                }
            }
        }
}

/* ---- the model of the render target, and the route from it to the screen ---- */

/* what the PVR leaves in the target: each row's pixels as RGB565 greys (the rest 0) */
static void phc_model_target(const phc_dial_t *d, uint16_t *rb, float sample, float half) {
    unsigned i, p;

    memset(rb, 0, PHC_TW * PHC_TW * sizeof rb[0]);
    for (i = 0; i < phc_nrows; i++) {
        const phc_row_t *w = &phc_rows[i];
        const unsigned x0 = (unsigned)w->q.x0, y0 = (unsigned)w->q.y0;

        for (p = 0; p < phc_lay[d->keys].across; p++) {
            const unsigned g = sh4der_bakeview_pixel(phc_tex[d->keys][w->tex], &w->q, p, sample, half);

            rb[y0 * PHC_TW + x0 + p] = (uint16_t)(((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3));
        }
    }
}

/* the code read back for entry e of texture tx, craft k */
static inline unsigned phc_code_(const phc_dial_t *d, const uint16_t *rb, unsigned k, unsigned tx, unsigned e) {
    const sh4der_bakeview_layout_t *l = &phc_lay[d->keys];
    unsigned x, y;

    phc_slot_xy(d->keys, k, phc_slot_of(d->keys, tx, e / l->across), &x, &y);
    return sh4der_bakeview_g6_565(rb[y * PHC_TW + x + e % l->across]);
}

/* the true projection of every craft's vertices (the reference) */
static void phc_true_(void) {
    unsigned k, v;

    for (k = 0; k < PHC_N; k++) {
        const phc_craft_t *c = &phc_f.k[k];

        if (!c->ok) continue;
        for (v = 0; v < PHC_NV; v++) {
            const float *p = phc_dart_v[v];
            float w[3], d[3], z;
            unsigned i;

            for (i = 0; i < 3u; i++) w[i] = c->c[i] + c->m[3u * i] * p[0] + c->m[3u * i + 1u] * p[1] + c->m[3u * i + 2u] * p[2];
            for (i = 0; i < 3u; i++) d[i] = w[i] - phc_f.eye[i];
            z = sh4der_dot3_(phc_f.cam.f, d);
            phc_true[k][v][0] = 320.0f + PH_FOCAL * sh4der_dot3_(phc_f.cam.r, d) / z;
            phc_true[k][v][1] = 240.0f - PH_FOCAL * sh4der_dot3_(phc_f.cam.u, d) / z;
            phc_true[k][v][2] = 1.0f / z;
        }
    }
}

/* the craft's triangles from a read-back (`rb`, the target's 64 x 64 RGB565 pixels) into the screen list, each front
   face once, its colour from its light code; the error against the true projection is kept in phc_err_* */
static void phc_route(const phc_dial_t *d, const uint16_t *rb) {
    float sx[PHC_NV], sy[PHC_NV], sz[PHC_NV];
    unsigned k, v, f;

    phc_true_();
    phc_err_max = phc_err_sum = 0.0f;
    phc_err_n = 0u;
    for (k = 0; k < PHC_N; k++) {
        const phc_craft_t *c = &phc_f.k[k];
        float txx[SH4DER_BAKEVIEW_CODES], txy[SH4DER_BAKEVIEW_CODES], tyx[SH4DER_BAKEVIEW_CODES], tyy[SH4DER_BAKEVIEW_CODES], tz[SH4DER_BAKEVIEW_CODES];
        const float kz = phc_radius * sh4der_dot3_(phc_f.cam.f, c->b + 6);
        unsigned i;

        if (!c->ok) continue;
        sh4der_bakeview_table(txx, c->X, c->jx[0] * phc_radius, d->drop);
        sh4der_bakeview_table(txy, 0.0f, c->jx[1] * phc_radius, d->drop);
        sh4der_bakeview_table(tyx, c->Y, c->jy[0] * phc_radius, d->drop);
        sh4der_bakeview_table(tyy, 0.0f, c->jy[1] * phc_radius, d->drop);
        for (i = 0; i < SH4DER_BAKEVIEW_CODES; i++)
            tz[i] = sh4der_recip_pos_(shz_fmaxf(c->depth + kz * sh4der_bakeview_value(i, d->drop), 0.5f));
        for (v = 0; v < PHC_NV; v++) {      /* two look-ups and an add a coordinate: no multiply a vertex */
            const unsigned cx = phc_code_(d, rb, k, PHC_TX, v), cy = phc_code_(d, rb, k, PHC_TY, v), cz = phc_code_(d, rb, k, PHC_TZ, v);
            float e;

            sx[v] = txx[cx] + txy[cy];
            sy[v] = tyx[cx] + tyy[cy];
            sz[v] = tz[cz];
            e = sh4der_sqrt_((sx[v] - phc_true[k][v][0]) * (sx[v] - phc_true[k][v][0]) + (sy[v] - phc_true[k][v][1]) * (sy[v] - phc_true[k][v][1]));
            if (e > phc_err_max) phc_err_max = e;
            phc_err_sum += e;
            phc_err_n++;
        }
        for (f = 0; f < PHC_NT; f++) {
            const unsigned a = phc_tri[f][0], b = phc_tri[f][1], cc = phc_tri[f][2];
            const float area2 = (sx[b] - sx[a]) * (sy[cc] - sy[a]) - (sx[cc] - sx[a]) * (sy[b] - sy[a]);
            ksma_sqsend_rec_t *o;

            if (!(area2 <= -SH4DER_GUARD_MIN_AREA2_PX)) continue;   /* faces away, or no area: never sent */
            o = phc_sadd_(PHC_P_CRAFT, 3u);
            if (!o) return;
            o[0].x = sx[a];  o[0].y = sy[a];  o[0].z = sz[a];
            o[1].x = sx[b];  o[1].y = sy[b];  o[1].z = sz[b];
            o[2].x = sx[cc]; o[2].y = sy[cc]; o[2].z = sz[cc];
            o[0].argb = o[1].argb = o[2].argb = phc_ctab[phc_mat[f]][phc_code_(d, rb, k, PHC_TL, f)];
        }
    }
}

/* the reference: the true shape's front edges as thin lines */
static void phc_wire(void) {
    unsigned k, f, e;

    for (k = 0; k < PHC_N; k++) {
        if (!phc_f.k[k].ok) continue;
        for (f = 0; f < PHC_NT; f++) {
            const float *a = phc_true[k][phc_tri[f][0]], *b = phc_true[k][phc_tri[f][1]], *c = phc_true[k][phc_tri[f][2]];

            if (!((b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]) < 0.0f)) continue;
            for (e = 0; e < 3u; e++) {
                const float *p = phc_true[k][phc_tri[f][e]], *q = phc_true[k][phc_tri[f][(e + 1u) % 3u]];
                float nx = q[1] - p[1], ny = p[0] - q[0], len = sh4der_sqrt_(nx * nx + ny * ny);
                ksma_sqsend_rec_t *o;

                if (len < 0.5f) continue;
                nx *= 0.6f / len; ny *= 0.6f / len;
                o = phc_sadd_(PHC_P_WIRE, 4u);
                if (!o) return;
                o[0].x = p[0] - nx; o[0].y = p[1] - ny; o[1].x = q[0] - nx; o[1].y = q[1] - ny;
                o[2].x = q[0] + nx; o[2].y = q[1] + ny; o[3].x = p[0] + nx; o[3].y = p[1] + ny;
                o[0].z = o[1].z = o[2].z = o[3].z = 20.0f;
                o[0].argb = o[1].argb = o[2].argb = o[3].argb = 0xe0000000u | PHC_C_WIRE;
            }
        }
    }
}

/* how many of the target's used pixels differ from the model (the byte check) */
static unsigned phc_target_diff(const uint16_t *seen, const uint16_t *model, unsigned keys, unsigned *used) {
    unsigned i, p, n = 0;

    *used = 0u;
    for (i = 0; i < phc_nrows; i++) {
        const unsigned x0 = (unsigned)phc_rows[i].q.x0, y0 = (unsigned)phc_rows[i].q.y0;

        for (p = 0; p < phc_lay[keys].across; p++) {
            const unsigned at = y0 * PHC_TW + x0 + p;

            n += sh4der_bakeview_g6_565(seen[at]) != sh4der_bakeview_g6_565(model[at]);
            (*used)++;
        }
    }
    return n;
}

#endif /* PH_CRAFT_H */
