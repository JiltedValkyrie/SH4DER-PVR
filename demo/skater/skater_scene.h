/* SH4DER-PVR demo: the skater's scene (the rig, the pose, the shadow, the vertices), no KallistiOS in it

   demo/skater/skater_scene.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A cartoon skater built from boxes (include/sh4der_boxfig.h) rolls round a ring on a board (include/sh4der_skate.h)
   over a clay floor. The light is fixed. Every frame the shadow map (include/sh4der_psm_raster.h, the uniform map fitted
   to the skater and the floor under him, so the map follows him) is drawn from the boxes' triangles, and every vertex of
   the skater, the floor window and the mohawk's skin is compared against it (self-shadow: the arms, the head and the
   board shadow each other and the floor). The mohawk is shell fur (include/sh4der_fur.h) on an ellipsoid on the head; it
   is lit by the fur's own grey and darkened by the same shadow compare. This file is plain C: the Dreamcast program
   (skater.c) projects and sends what it fills, and the host test (test/skater_scene_test.c) draws the same arrays.

   Status: PROTOTYPE, NOT RUN on a console. Every value is ADVISED (a starting point, not measured). */

#ifndef SKATER_SCENE_H
#define SKATER_SCENE_H

#include <string.h>
#include "sh4der_boxfig.h"
#include "sh4der_skate.h"
#include "sh4der_fur.h"
#include "sh4der_psm.h"
#include "sh4der_psm_raster.h"
#include "sh4der_sqsend.h"

#define SK_CMD_VERTEX   0xe0000000u         /* PVR_CMD_VERTEX, spelled out so a host build needs no KallistiOS */
#define SK_SCREEN_W     640.0f
#define SK_SCREEN_H     480.0f
#define SK_FOV_DEGREES  40.0f

/* the floor: a lattice window that follows the skater, snapped so its vertices stay on the world's lattice */
#define SK_FLOOR_N      21u                 /* vertices a side */
#define SK_CELL         0.25f               /* metres a cell */
#define SK_FADE_FROM    1.3f                /* the floor fades into the background from this far from the middle, metres */
#define SK_FADE_TO      2.4f

/* the light and the look */
#define SK_AMBIENT      0.42f
#define SK_SUN          0.80f
#define SK_MAP_SIZE     128u                /* the shadow map, texels a side (2 bytes each) */
#define SK_BIAS_M       0.02f               /* metres toward the light, in the compare */
#define SK_NUDGE_M      0.02f               /* a skater's vertex is moved this far out along its normal before the compare */

/* the mohawk: an ellipsoid of rings x slices on the head, fur on it */
#define SK_MO_RINGS     8u
#define SK_MO_SLICES    12u
#define SK_MO_COLS      (SK_MO_SLICES + 1u)
#define SK_MO_ROWS      (SK_MO_RINGS + 1u)
#define SK_MO_V         (SK_MO_ROWS * SK_MO_COLS)
#define SK_FUR_SHELLS   8u
#define SK_FUR_LENGTH   0.16f
#define SK_FUR_SWAY     0.06f
#define SK_FUR_AMBIENT  0.50f
#define SK_FUR_ROOT     0.70f
#define SK_FUR_UV       3.0f
#define SK_FUR_TINT     0xff3c96u           /* the hair's colour, hot pink */

/* ---- the rig: the board's parts and the rider's. The rider's frame is the place on the ground; he faces +x, the board runs along z. */
#define SK_B_DECK   0u
#define SK_B_WHEEL  1u                      /* four wheels, 1 .. 4 */
#define SK_B_N      5u

enum { SK_R_PELVIS, SK_R_TORSO, SK_R_HEAD, SK_R_EYE_L, SK_R_EYE_R, SK_R_MOUTH,
       SK_R_UARM_L, SK_R_FARM_L, SK_R_HAND_L, SK_R_UARM_R, SK_R_FARM_R, SK_R_HAND_R,
       SK_R_THIGH_F, SK_R_SHIN_F, SK_R_FOOT_F, SK_R_THIGH_B, SK_R_SHIN_B, SK_R_FOOT_B,
       SK_R_RIDGE, SK_R_N };                /* F: the front leg (+z), B: the back leg; the ridge is the mohawk's box: a caster, not drawn */

#define SK_C_SKIN   0xe9b98au
#define SK_C_SHIRT  0x2e9ccau
#define SK_C_PANTS  0x3b4a8cu
#define SK_C_SHOE   0xf2f0e8u
#define SK_C_DECK   0xf0c040u
#define SK_C_WHEEL  0xf5f0e6u
#define SK_C_DARK   0x20202cu
#define SK_C_FLOOR  0xc9b9a4u

static const sh4der_boxfig_part_t sk_rig_board[SK_B_N] = {
    { -1, { 1, 1, 3 }, SK_C_DECK, { 0.00f, 0.14f, 0.00f }, { 0.0f, 0.0f, 0.0f }, { 0.13f, 0.02f, 0.40f } },
    {  0, { 1, 1, 1 }, SK_C_WHEEL, {  0.11f, -0.095f,  0.27f }, { 0.0f, 0.0f, 0.0f }, { 0.03f, 0.045f, 0.045f } },
    {  0, { 1, 1, 1 }, SK_C_WHEEL, { -0.11f, -0.095f,  0.27f }, { 0.0f, 0.0f, 0.0f }, { 0.03f, 0.045f, 0.045f } },
    {  0, { 1, 1, 1 }, SK_C_WHEEL, {  0.11f, -0.095f, -0.27f }, { 0.0f, 0.0f, 0.0f }, { 0.03f, 0.045f, 0.045f } },
    {  0, { 1, 1, 1 }, SK_C_WHEEL, { -0.11f, -0.095f, -0.27f }, { 0.0f, 0.0f, 0.0f }, { 0.03f, 0.045f, 0.045f } },
};

static const sh4der_boxfig_part_t sk_rig_rider[SK_R_N] = {
    { -1, { 1, 1, 2 }, SK_C_PANTS, { 0.00f, 0.00f, 0.00f }, { 0.00f, 0.00f, 0.0f }, { 0.12f, 0.09f, 0.17f } },
    {  0, { 1, 2, 2 }, SK_C_SHIRT, { 0.00f, 0.09f, 0.00f }, { 0.00f, 0.22f, 0.0f }, { 0.13f, 0.22f, 0.20f } },
    {  1, { 2, 2, 2 }, SK_C_SKIN,  { 0.00f, 0.46f, 0.00f }, { 0.00f, 0.26f, 0.0f }, { 0.25f, 0.26f, 0.25f } },
    {  2, { 1, 1, 1 }, SK_C_DARK,  { 0.25f, 0.30f, 0.11f }, { 0.01f, 0.00f, 0.0f }, { 0.02f, 0.07f, 0.05f } },
    {  2, { 1, 1, 1 }, SK_C_DARK,  { 0.25f, 0.30f, -0.11f }, { 0.01f, 0.00f, 0.0f }, { 0.02f, 0.07f, 0.05f } },
    {  2, { 1, 1, 1 }, SK_C_DARK,  { 0.25f, 0.12f, 0.00f }, { 0.01f, 0.00f, 0.0f }, { 0.015f, 0.015f, 0.09f } },
    {  1, { 1, 2, 1 }, SK_C_SHIRT, { 0.00f, 0.40f, 0.25f }, { 0.00f, -0.15f, 0.0f }, { 0.055f, 0.15f, 0.055f } },
    {  6, { 1, 1, 1 }, SK_C_SKIN,  { 0.00f, -0.30f, 0.00f }, { 0.00f, -0.13f, 0.0f }, { 0.05f, 0.13f, 0.05f } },
    {  7, { 1, 1, 1 }, SK_C_SKIN,  { 0.00f, -0.26f, 0.00f }, { 0.00f, -0.05f, 0.0f }, { 0.065f, 0.065f, 0.065f } },
    {  1, { 1, 2, 1 }, SK_C_SHIRT, { 0.00f, 0.40f, -0.25f }, { 0.00f, -0.15f, 0.0f }, { 0.055f, 0.15f, 0.055f } },
    {  9, { 1, 1, 1 }, SK_C_SKIN,  { 0.00f, -0.30f, 0.00f }, { 0.00f, -0.13f, 0.0f }, { 0.05f, 0.13f, 0.05f } },
    { 10, { 1, 1, 1 }, SK_C_SKIN,  { 0.00f, -0.26f, 0.00f }, { 0.00f, -0.05f, 0.0f }, { 0.065f, 0.065f, 0.065f } },
    {  0, { 1, 2, 1 }, SK_C_PANTS, { 0.00f, -0.06f, 0.11f }, { 0.00f, -0.20f, 0.0f }, { 0.085f, 0.20f, 0.085f } },
    { 12, { 1, 2, 1 }, SK_C_PANTS, { 0.00f, -0.40f, 0.00f }, { 0.00f, -0.19f, 0.0f }, { 0.07f, 0.19f, 0.07f } },
    { 13, { 2, 1, 1 }, SK_C_SHOE,  { 0.00f, -0.38f, 0.00f }, { 0.07f, -0.04f, 0.0f }, { 0.15f, 0.05f, 0.075f } },
    {  0, { 1, 2, 1 }, SK_C_PANTS, { 0.00f, -0.06f, -0.11f }, { 0.00f, -0.20f, 0.0f }, { 0.085f, 0.20f, 0.085f } },
    { 15, { 1, 2, 1 }, SK_C_PANTS, { 0.00f, -0.40f, 0.00f }, { 0.00f, -0.19f, 0.0f }, { 0.07f, 0.19f, 0.07f } },
    { 16, { 2, 1, 1 }, SK_C_SHOE,  { 0.00f, -0.38f, 0.00f }, { 0.07f, -0.04f, 0.0f }, { 0.15f, 0.05f, 0.075f } },
    {  2, { 1, 1, 1 }, SK_C_DARK,  { 0.00f, 0.00f, 0.00f }, { -0.02f, 0.62f, 0.0f }, { 0.25f, 0.18f, 0.045f } },
};

#define SK_LEG_L1       0.40f
#define SK_LEG_L2       0.38f
#define SK_HIP_DZ       0.11f
#define SK_HIP_DY       (-0.06f)
#define SK_ANKLE_Y      0.25f               /* the ankle's height over the ground with the foot on the deck */
#define SK_FOOT_Z       0.28f

/* the mohawk's ellipsoid, in the head's frame */
static const float sk_mo_centre[3] = { -0.02f, 0.62f, 0.0f };
static const float sk_mo_radii[3]  = { 0.25f, 0.18f, 0.045f };

/* ---- the state ---- */

#define SK_PATCH_MAX 160u
typedef struct { unsigned off, cols, rows; } sk_patch_t;

#define SK_FLOOR_V      (SK_FLOOR_N * SK_FLOOR_N)
#define SK_FIG_V_MAX    1100u
#define SK_V_MAX        (SK_FLOOR_V + SK_FIG_V_MAX)

/* The opaque list's vertices, before and after the projector, in one struct so the two arrays are not a multiple of the
   operand cache's 16 KB apart. SK_V_MAX records is 59,200 bytes, which is not a multiple of 16,384. */
static struct { shz_dce_sqsend_rec_t src[SK_V_MAX]; shz_dce_sqsend_rec_t scr[SK_V_MAX]; } sk_v;
static struct { shz_dce_sqsend_rec_t src[SK_MO_V]; shz_dce_sqsend_rec_t scr[SK_MO_V]; } sk_m;

static sk_patch_t sk_patch[SK_PATCH_MAX];
static unsigned sk_patches, sk_fig_v;                 /* patches (the floor is the first), figure vertices */
static unsigned sk_part_off[SK_B_N + SK_R_N];          /* each part's first figure vertex */

static sh4der_skate_params_t sk_skate;
static sh4der_fur_params_t   sk_fur;
static float sk_light[3];                              /* the unit direction from the surface to the sun */
static sh4der_boxfig_mat_t sk_wb[SK_B_N], sk_wr[SK_R_N];   /* the parts' frames in the world */
static sh4der_skate_t sk_state;
static float sk_floor_cx, sk_floor_cz;
static float sk_gravity_local[3], sk_light_local[3];   /* the world's gravity and light in the head's frame */

static float sk_fpos[SK_FIG_V_MAX][3], sk_fnrm[SK_FIG_V_MAX][3], sk_frcv[SK_FIG_V_MAX][3];
static float sk_gpos[SK_FLOOR_V][3];
static float sk_mpos[SK_MO_V][3], sk_mnrm[SK_MO_V][3];    /* the mohawk, in the head's frame */
static float sk_mworld[SK_MO_V][3];
static uint8_t sk_flit[SK_FIG_V_MAX], sk_glit[SK_FLOOR_V], sk_mlit[SK_MO_V];
static uint32_t sk_mshade[SK_MO_V];
static uint16_t sk_depth[SK_MAP_SIZE * SK_MAP_SIZE] __attribute__((aligned(32)));
static sh4der_psm_t sk_map;
static sh4der_psm_raster_t sk_raster;
static unsigned sk_casters, sk_caster_tris;           /* this frame's caster triangles */

static inline uint32_t sk_shade_rgb(uint32_t rgb, float k) {
    const float r = (float)((rgb >> 16) & 255u) * k, g = (float)((rgb >> 8) & 255u) * k, b = (float)(rgb & 255u) * k;

    return 0xff000000u | ((uint32_t)sh4der_clamp_(r, 0.0f, 255.0f) << 16) | ((uint32_t)sh4der_clamp_(g, 0.0f, 255.0f) << 8) | (uint32_t)sh4der_clamp_(b, 0.0f, 255.0f);
}

/* ---- set up once ---- */

/* 1 when ready; 0 when a table does not fit (the program draws nothing). */
static int skater_init(void) {
    unsigned i, p, v;

    if (!sh4der_boxfig_ok(sk_rig_board, SK_B_N) || !sh4der_boxfig_ok(sk_rig_rider, SK_R_N)) return 0;
    sh4der_skate_init(&sk_skate);
    sh4der_fur_init(&sk_fur);
    sk_fur.shells = SK_FUR_SHELLS; sk_fur.length = SK_FUR_LENGTH; sk_fur.sway = SK_FUR_SWAY; sk_fur.ambient = SK_FUR_AMBIENT; sk_fur.root = SK_FUR_ROOT;
    sk_light[0] = -0.45f; sk_light[1] = 0.80f; sk_light[2] = 0.40f;
    sh4der_norm3_(sk_light);

    sk_patches = 0;
    sk_patch[sk_patches].off = 0; sk_patch[sk_patches].cols = SK_FLOOR_N; sk_patch[sk_patches].rows = SK_FLOOR_N; sk_patches++;
    sk_fig_v = 0;
    for (p = 0; p < SK_B_N + SK_R_N; p++) {
        const sh4der_boxfig_part_t *part = p < SK_B_N ? &sk_rig_board[p] : &sk_rig_rider[p - SK_B_N];
        unsigned f;

        sk_part_off[p] = sk_fig_v;
        if (p == SK_B_N + SK_R_RIDGE) continue;                /* the mohawk's box casts; the fur is what is drawn */
        for (f = 0; f < 6u; f++) {
            unsigned c, r;

            sh4der_boxfig_face_dims(part, f, &c, &r);
            if (sk_patches >= SK_PATCH_MAX) return 0;
            sk_patch[sk_patches].off = SK_FLOOR_V + sk_fig_v; sk_patch[sk_patches].cols = c; sk_patch[sk_patches].rows = r; sk_patches++;
            sk_fig_v += c * r;
        }
    }
    if (sk_fig_v > SK_FIG_V_MAX) return 0;
    if ((sizeof sk_v.src & 16383u) == 0u) return 0;

    for (v = 0; v < SK_V_MAX; v++) { sk_v.src[v].flags = SK_CMD_VERTEX; sk_v.src[v].u = sk_v.src[v].v = 0.0f; sk_v.src[v].oargb = 0u; }

    /* the mohawk's skin: an ellipsoid; the strand goes out along the normal of the surface (the gradient), not of the sphere */
    for (i = 0; i < SK_MO_ROWS; i++) {
        float rs, rc;

        sh4der_sincos_((float)i * (3.14159265f / (float)SK_MO_RINGS), &rs, &rc);
        for (p = 0; p < SK_MO_COLS; p++) {
            float ss, sc, n[3], q[3];
            const unsigned k = i * SK_MO_COLS + p;

            sh4der_sincos_((float)p * (6.2831853f / (float)SK_MO_SLICES), &ss, &sc);
            n[0] = rc; n[1] = rs * sc; n[2] = rs * ss;          /* poles on the x axis: the ridge's length */
            for (v = 0; v < 3u; v++) {
                sk_mpos[k][v] = sk_mo_centre[v] + n[v] * sk_mo_radii[v];
                q[v] = n[v] * sh4der_recip_pos_(sk_mo_radii[v]);
            }
            sh4der_norm3_(q);
            sk_mnrm[k][0] = q[0]; sk_mnrm[k][1] = q[1]; sk_mnrm[k][2] = q[2];
            sk_m.src[k].flags = SK_CMD_VERTEX; sk_m.src[k].oargb = 0u;
            sk_m.src[k].u = (float)p * (SK_FUR_UV / (float)SK_MO_SLICES);
            sk_m.src[k].v = (float)i * (SK_FUR_UV / (float)SK_MO_RINGS);
        }
    }
    return 1;
}

/* ---- the pose ---- */

static inline void sk_smooth2_(float x, float *out) { x = sh4der_sat_(x); *out = x * x * (3.0f - 2.0f * x); }

/* The rear foot's place (z, y over the ground) in the rider's frame while pushing: down from the board, the stroke back along the
   ground, up and forward in an arc, on the board again. `pp` is the push's phase, `amt` how much of it there is. */
static inline void sk_rear_foot(float pp, float amt, float *z, float *y) {
    const float bz = -SK_FOOT_Z, by = SK_ANKLE_Y;
    float pz, py, s, k, arc, c;

    if (pp < 0.15f) {
        sk_smooth2_(pp * (1.0f / 0.15f), &s);
        pz = sh4der_lerp_(bz, -0.16f, s); py = sh4der_lerp_(by, 0.09f, s);
    } else if (pp < 0.55f) {
        s = (pp - 0.15f) * (1.0f / 0.40f);
        pz = sh4der_lerp_(-0.16f, -0.55f, s); py = 0.09f;
    } else if (pp < 0.85f) {
        s = (pp - 0.55f) * (1.0f / 0.30f);
        sk_smooth2_(s, &k);
        sh4der_sincos_(3.14159265f * s, &arc, &c);
        pz = sh4der_lerp_(-0.55f, bz, k); py = sh4der_lerp_(0.09f, by, k) + 0.14f * arc;
    } else {
        pz = bz; py = by;
    }
    *z = sh4der_lerp_(bz, pz, amt);
    *y = sh4der_lerp_(by, py, amt);
}

/* One frame of the pose: fills sk_state, sk_wb and sk_wr from the run at time t. */
static void skater_pose(float t) {
    float rot_b[SK_B_N][3], rot_r[SK_R_N][3];
    sh4der_boxfig_mat_t root_b, root_r;
    const sh4der_skate_t *s;
    float pelvis_y, hip_y, fz[2], fy[2], a1, a2, sh, cs, abd, hopn, swing;
    unsigned leg;

    memset(rot_b, 0, sizeof rot_b);
    memset(rot_r, 0, sizeof rot_r);
    sh4der_skate_at(&sk_skate, t, &sk_state);
    s = &sk_state;

    /* the place: move to the ground point (and the hop), turn to the heading, lean into the turn */
    shz_xmtrx_init_identity();
    shz_xmtrx_translate(s->x, s->hop, s->z);
    shz_xmtrx_rotate_y(s->heading);
    shz_xmtrx_rotate_z(-0.6f * s->lean);
    shz_xmtrx_store_4x4(&root_b);
    pelvis_y = 1.0f - 0.24f * s->crouch;
    shz_xmtrx_translate(0.0f, pelvis_y, 0.0f);
    shz_xmtrx_store_4x4(&root_r);

    /* the board: pitch and flip about its middle; the wheels turn with the rolling */
    rot_b[SK_B_DECK][0] = -s->pitch;
    rot_b[SK_B_DECK][2] = s->flip;
    for (leg = 0; leg < 4u; leg++) rot_b[SK_B_WHEEL + leg][0] = s->dist * sh4der_recip_pos_(0.045f);

    /* the legs reach for the feet, which stay on the board (the rear one pushes) */
    fz[0] = SK_FOOT_Z;
    fy[0] = SK_ANKLE_Y + SK_FOOT_Z * s->pitch * 0.9f;
    sk_rear_foot(s->push_phase, s->push_amt, &fz[1], &fy[1]);
    fy[1] -= SK_FOOT_Z * s->pitch * 0.9f * (1.0f - s->push_amt);
    hip_y = pelvis_y + SK_HIP_DY;
    for (leg = 0; leg < 2u; leg++) {
        const float side = leg == 0u ? 1.0f : -1.0f;       /* the front leg is on +z with its knee toward +z */
        const unsigned th = leg == 0u ? SK_R_THIGH_F : SK_R_THIGH_B;

        sh4der_boxfig_ik2(SK_LEG_L1, SK_LEG_L2, fz[leg] - side * SK_HIP_DZ, fy[leg] - hip_y, side, &a1, &a2);
        rot_r[th][0] = -a1;
        rot_r[th + 1u][0] = -a2;
        rot_r[th + 2u][0] = a1 + a2;                        /* the shoe flat again */
    }

    /* the torso twists toward the way he rolls and leans forward as he crouches; the head looks ahead */
    rot_r[SK_R_TORSO][1] = -0.5f;
    rot_r[SK_R_TORSO][2] = -(0.10f + 0.30f * s->crouch);
    rot_r[SK_R_HEAD][1] = -0.55f;
    rot_r[SK_R_HEAD][2] = 0.12f * s->crouch;

    /* the arms: out to the sides for balance, up in the air, a counter swing in the push */
    hopn = sk_skate.hop > 0.0f ? s->hop * sh4der_recip_pos_(sk_skate.hop) : 0.0f;
    abd = 0.35f + 0.5f * s->crouch + 0.8f * sh4der_sat_(hopn * 2.0f);
    sh4der_sincos_(6.2831853f * s->push_phase, &sh, &cs);
    swing = 0.5f * sh * s->push_amt;
    rot_r[SK_R_UARM_L][0] = -abd;  rot_r[SK_R_UARM_L][2] = swing;
    rot_r[SK_R_UARM_R][0] = abd;   rot_r[SK_R_UARM_R][2] = -swing;
    rot_r[SK_R_FARM_L][2] = 0.5f;  rot_r[SK_R_FARM_R][2] = 0.5f;

    sh4der_boxfig_pose(sk_rig_board, SK_B_N, &root_b, (const float (*)[3])rot_b, sk_wb);
    sh4der_boxfig_pose(sk_rig_rider, SK_R_N, &root_r, (const float (*)[3])rot_r, sk_wr);
}

/* ---- the camera ---- */

/* The orbit camera at time t: the eye round the skater at `SK_CAM_DIST`, kept outside the floor window's corners so every floor
   vertex has a positive depth. Writes the screen matrix and the eye. */
#define SK_CAM_DIST 4.2f
static void skater_camera(float t, shz_mat4x4_t *out, float eye[3]) {
    float phi = 0.30f * t + 0.6f, e, se, ce, sp, cp;

    sh4der_sincos_(0.4f * t, &se, &ce);
    e = 0.30f + 0.06f * se;
    sh4der_sincos_(e, &se, &ce);
    sh4der_sincos_(phi, &sp, &cp);
    eye[0] = sk_state.x + SK_CAM_DIST * ce * sp;
    eye[1] = 1.0f + sk_state.hop * 0.5f + SK_CAM_DIST * se;
    eye[2] = sk_state.z + SK_CAM_DIST * ce * cp;
    shz_xmtrx_init_identity();
    shz_xmtrx_screen(SK_SCREEN_W, SK_SCREEN_H);
    shz_xmtrx_perspective(SHZ_DEG_TO_RAD(SK_FOV_DEGREES), SK_SCREEN_W / SK_SCREEN_H, 0.0f);
    shz_xmtrx_translate(0.0f, 0.0f, -SK_CAM_DIST);
    shz_xmtrx_rotate_x(e);
    shz_xmtrx_rotate_y(-phi);
    shz_xmtrx_translate(-sk_state.x, -(1.0f + sk_state.hop * 0.5f), -sk_state.z);
    shz_xmtrx_store_4x4(out);
}

/* ---- the shadow, the light and the vertices ---- */

/* Fills this frame's vertices: pose, the shadow map, every compare, the colours. Call skater_pose first. */
static void skater_light(void) {
    float pts[16][3], lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    float key_lo, key_hi;
    unsigned p, i, v, n = 0, nf = 0;
    const float t1[3] = { 1.0f, 0.0f, 0.0f }, t2[3] = { 0.0f, 0.0f, 1.0f };

    /* the figure's vertices in the world, and the casters' corners with the floor spots under them (the map's fit) */
    for (p = 0; p < SK_B_N + SK_R_N; p++) {
        const sh4der_boxfig_part_t *part = p < SK_B_N ? &sk_rig_board[p] : &sk_rig_rider[p - SK_B_N];
        const sh4der_boxfig_mat_t *w = p < SK_B_N ? &sk_wb[p] : &sk_wr[p - SK_B_N];
        float c[8][3];

        if (p != SK_B_N + SK_R_RIDGE) nf += sh4der_boxfig_emit(part, w, &sk_fpos[sk_part_off[p]], &sk_fnrm[sk_part_off[p]]);
        sh4der_boxfig_corners(part, w, c);
        for (i = 0; i < 8u; i++)
            for (v = 0; v < 3u; v++) {
                if (c[i][v] < lo[v]) lo[v] = c[i][v];
                if (c[i][v] > hi[v]) hi[v] = c[i][v];
            }
    }
    /* the casters' box and the floor spots under its corners along the light: sixteen points, all the fit takes in */
    for (i = 0; i < 8u; i++) {
        float *a = pts[n], *b = pts[n + 1u], down;

        a[0] = (i & 1u) ? hi[0] : lo[0]; a[1] = (i & 2u) ? hi[1] : lo[1]; a[2] = (i & 4u) ? hi[2] : lo[2];
        down = a[1] > 0.0f ? a[1] * sh4der_recip_pos_(sk_light[1]) : 0.0f;
        b[0] = a[0] - sk_light[0] * down; b[1] = a[1] - sk_light[1] * down; b[2] = a[2] - sk_light[2] * down;
        n += 2u;
    }

    /* the map, fitted to the skater and the floor under his shadow, then drawn from the boxes' triangles */
    sk_casters = 0;
    if (sh4der_psm_build_uniform(&sk_map, sk_light, &pts[0][0], n) &&
        sh4der_psm_raster_key_range(sk_light, &pts[0][0], 3u * sizeof(float), n, &key_lo, &key_hi) &&
        sh4der_psm_raster_begin(&sk_raster, &sk_map, sk_depth, SK_MAP_SIZE, key_lo - 0.05f, key_hi + 0.05f)) {
        for (p = 0; p < SK_B_N + SK_R_N; p++) {
            const sh4der_boxfig_part_t *part = p < SK_B_N ? &sk_rig_board[p] : &sk_rig_rider[p - SK_B_N];
            const sh4der_boxfig_mat_t *w = p < SK_B_N ? &sk_wb[p] : &sk_wr[p - SK_B_N];
            float c[8][3];

            sh4der_boxfig_corners(part, w, c);
            for (i = 0; i < 12u; i++) sh4der_psm_raster_tri(&sk_raster, c[sh4der_boxfig_tri[i][0]], c[sh4der_boxfig_tri[i][1]], c[sh4der_boxfig_tri[i][2]]);
            sk_casters++;
        }
        sk_caster_tris = sk_raster.tris;
    } else {
        sk_raster.depth = 0; sk_raster.size = 0;
    }

    /* the floor window: lattice points round the skater */
    sk_floor_cx = sh4der_floor_(sk_state.x * (1.0f / SK_CELL) + 0.5f) * SK_CELL;
    sk_floor_cz = sh4der_floor_(sk_state.z * (1.0f / SK_CELL) + 0.5f) * SK_CELL;
    for (v = 0; v < SK_FLOOR_N; v++)
        for (i = 0; i < SK_FLOOR_N; i++) {
            float *g = sk_gpos[v * SK_FLOOR_N + i];

            g[0] = sk_floor_cx + ((float)i - 0.5f * (float)(SK_FLOOR_N - 1u)) * SK_CELL;
            g[1] = 0.0f;
            g[2] = sk_floor_cz + ((float)v - 0.5f * (float)(SK_FLOOR_N - 1u)) * SK_CELL;
        }

    /* the mohawk into the world through the head's frame */
    {
        const sh4der_boxfig_mat_t *h = &sk_wr[SK_R_HEAD];
        float nw[3], hx[3], hy[3], hz[3];

        sh4der_boxfig_axis(h, 0, hx); sh4der_boxfig_axis(h, 1, hy); sh4der_boxfig_axis(h, 2, hz);
        for (i = 0; i < SK_MO_V; i++) {
            sh4der_boxfig_point(h, sk_mpos[i], sk_mworld[i]);
            nw[0] = sk_mnrm[i][0] * hx[0] + sk_mnrm[i][1] * hy[0] + sk_mnrm[i][2] * hz[0];
            nw[1] = sk_mnrm[i][0] * hx[1] + sk_mnrm[i][1] * hy[1] + sk_mnrm[i][2] * hz[1];
            nw[2] = sk_mnrm[i][0] * hx[2] + sk_mnrm[i][1] * hy[2] + sk_mnrm[i][2] * hz[2];
            sk_mworld[i][0] += nw[0] * SK_NUDGE_M; sk_mworld[i][1] += nw[1] * SK_NUDGE_M; sk_mworld[i][2] += nw[2] * SK_NUDGE_M;
        }
        /* the light and gravity in the head's frame: the transpose of its turn */
        for (i = 0; i < 3u; i++) {
            float ax[3], g[3] = { 0.0f, -2.0f, 0.0f };

            sh4der_boxfig_axis(h, i, ax);
            sk_light_local[i] = sh4der_dot3_(ax, sk_light);
            sk_gravity_local[i] = sh4der_dot3_(ax, g);
        }
    }

    /* the compares: a skater's vertex is nudged out along its normal first; the floor is compared as a plane; the mohawk as the skater */
    for (i = 0; i < nf; i++)
        for (v = 0; v < 3u; v++) sk_frcv[i][v] = sk_fpos[i][v] + sk_fnrm[i][v] * SK_NUDGE_M;
    if (sk_raster.depth) {
        sh4der_psm_raster_lit_n(&sk_raster, &sk_frcv[0][0], 3u * sizeof(float), nf, NULL, NULL, SK_BIAS_M, 0.0f, 1, sk_flit, 1u);
        sh4der_psm_raster_lit_n(&sk_raster, &sk_gpos[0][0], 3u * sizeof(float), SK_FLOOR_V, t1, t2, SK_BIAS_M, 0.0f, 1, sk_glit, 1u);
        sh4der_psm_raster_lit_n(&sk_raster, &sk_mworld[0][0], 3u * sizeof(float), SK_MO_V, NULL, NULL, SK_BIAS_M, 0.0f, 1, sk_mlit, 1u);
    } else {
        memset(sk_flit, 255, sizeof sk_flit); memset(sk_glit, 255, sizeof sk_glit); memset(sk_mlit, 255, sizeof sk_mlit);
    }

    /* the colours: the floor (clay, soft lines a metre apart, fading into the background at the window's edge) */
    {
        const float bg = SK_AMBIENT + SK_SUN * sk_light[1];

        for (v = 0; v < SK_FLOOR_N; v++)
            for (i = 0; i < SK_FLOOR_N; i++) {
                const unsigned k = v * SK_FLOOR_N + i;
                const float dx = sk_gpos[k][0] - sk_floor_cx, dz = sk_gpos[k][2] - sk_floor_cz;
                const float d = shz_fmaxf(sh4der_abs_(dx), sh4der_abs_(dz));
                float fade, line = 1.0f, lit = (float)sk_glit[k] * (1.0f / 255.0f), shade;
                const float gx = sk_gpos[k][0] * (1.0f / SK_CELL), gz = sk_gpos[k][2] * (1.0f / SK_CELL);

                sk_smooth2_((d - SK_FADE_FROM) * (1.0f / (SK_FADE_TO - SK_FADE_FROM)), &fade);
                if (sh4der_abs_(sh4der_frac_(gx * 0.25f + 0.5f) - 0.5f) < 0.01f || sh4der_abs_(sh4der_frac_(gz * 0.25f + 0.5f) - 0.5f) < 0.01f) line = 0.95f;
                shade = (SK_AMBIENT + SK_SUN * sk_light[1] * lit) * line;
                shade = sh4der_lerp_(shade, bg, fade);
                sk_v.src[k].x = sk_gpos[k][0]; sk_v.src[k].y = 0.0f; sk_v.src[k].z = sk_gpos[k][2];
                sk_v.src[k].argb = sk_shade_rgb(SK_C_FLOOR, shade);
            }
    }

    /* the skater's colours, and the vertices in the world */
    for (p = 0; p < SK_B_N + SK_R_N; p++) {
        const sh4der_boxfig_part_t *part = p < SK_B_N ? &sk_rig_board[p] : &sk_rig_rider[p - SK_B_N];
        const unsigned count = p == SK_B_N + SK_R_RIDGE ? 0u : sh4der_boxfig_part_verts(part);

        for (i = 0; i < count; i++) {
            const unsigned k = sk_part_off[p] + i;
            const float ndl = shz_fmaxf(sh4der_dot3_(sk_fnrm[k], sk_light), 0.0f);
            const float shade = SK_AMBIENT + SK_SUN * ndl * ((float)sk_flit[k] * (1.0f / 255.0f));

            sk_v.src[SK_FLOOR_V + k].x = sk_fpos[k][0]; sk_v.src[SK_FLOOR_V + k].y = sk_fpos[k][1]; sk_v.src[SK_FLOOR_V + k].z = sk_fpos[k][2];
            sk_v.src[SK_FLOOR_V + k].argb = sk_shade_rgb(part->rgb, shade);
        }
    }

    /* the mohawk: the fur's grey for the light, times the shadow's share; once a frame, not once a shell */
    for (i = 0; i < SK_MO_V; i++) {
        const uint32_t grey = sh4der_fur_grey(shz_vec3_init(sk_light_local[0], sk_light_local[1], sk_light_local[2]),
                                              shz_vec3_init(sk_mnrm[i][0], sk_mnrm[i][1], sk_mnrm[i][2]), sk_fur.ambient);
        const float share = 0.45f + 0.55f * ((float)sk_mlit[i] * (1.0f / 255.0f));

        sk_mshade[i] = (uint32_t)((float)grey * share);
    }
}

/* A shell's colour: its alpha over the hair's colour, the grey scaling each channel. */
static inline uint32_t sk_fur_argb(const sh4der_fur_shell_t *shell, uint32_t grey) {
    const uint32_t g = sh4der_fur_argb(shell, grey) & 255u;
    const uint32_t r = (g * ((SK_FUR_TINT >> 16) & 255u)) >> 8, gg = (g * ((SK_FUR_TINT >> 8) & 255u)) >> 8, b = (g * (SK_FUR_TINT & 255u)) >> 8;

    return (shell->alpha & 0xff000000u) | (r << 16) | (gg << 8) | b;
}

/* One shell's vertices into sk_m.src: the strand out along the surface's normal and the colour. */
static void skater_fur_shell(const sh4der_fur_shell_t *shell) {
    unsigned i;

    for (i = 0; i < SK_MO_V; i++) {
        const shz_vec3_t strand = sh4der_fur_strand(shz_vec3_init(sk_mpos[i][0], sk_mpos[i][1], sk_mpos[i][2]),
                                                    shz_vec3_init(sk_mnrm[i][0], sk_mnrm[i][1], sk_mnrm[i][2]), shell->puff);

        sk_m.src[i].x = strand.x; sk_m.src[i].y = strand.y; sk_m.src[i].z = strand.z;
        sk_m.src[i].argb = sk_fur_argb(shell, sk_mshade[i]);
    }
}

#endif /* SKATER_SCENE_H */
