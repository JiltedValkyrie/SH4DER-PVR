/* SH4DER-PVR demo: the PVR hacks disc's first scene (a hen behind a picket fence at dusk), no KallistiOS in it

   demo/pvrhacks/ph_scene.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A white hen built from boxes (include/sh4der_boxfig.h) struts along behind a picket fence, turns, pecks and ruffles her
   wings, and walks back. The sky is a banded dusk with a striped sun. Where the fence's planks and rails cover her, her
   skeleton and a dark ghost of her body show through them (include/sh4der_xray.h); in the gaps and in the open she is an
   ordinary flat-shaded hen. Everything is a function of the time and loops every PH_LOOP_S seconds.

   This file builds the frame's polygons (flat colours, convex, cyclic order, one pass each), the camera's matrix, the order
   each variant sends the passes in, and the expected result of that order (the ID picture the console's picture is checked against,
   and the host preview). pvrhacks.c projects and sends; test/ph_scene_test.c checks it on the host. */

#ifndef PH_SCENE_H
#define PH_SCENE_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_boxfig.h"
#include "sh4der_chase.h"
#include "sh4der_xray.h"
#include "sh4der_sqsend.h"

#define PH_LOOP_S       20.0f               /* the scene repeats every 20 seconds */

#define PH_V_MAX        4096u
#define PH_POLY_MAX     1200u

/* the passes, each one header */
enum { PH_P_SKY, PH_P_GROUND, PH_P_FENCE, PH_P_GHOST, PH_P_BONES, PH_P_HEN, PH_P_N };

/* the variants: the right order; the model sent first (the whole hen X-rayed); the roles turned round (a skeleton in the open,
   the hen alive behind the fence); the hidden layers in the chip-sorted translucent list (the compare ignored: nothing shows) */
enum { PH_V_RIGHT, PH_V_WRONG, PH_V_LIFE, PH_V_SORTED, PH_V_N };

/* the hidden layers shown */
enum { PH_L_BOTH, PH_L_GHOST, PH_L_BONES, PH_L_NONE, PH_L_N };

typedef struct { uint8_t pass, kind; } ph_step_t;   /* kind: SH4DER_XRAY_SOLID or _HIDDEN */

/* The opaque list's order a variant (PH_V_SORTED's hidden layers go in the translucent list after it; a kind of 0xff is a
   pass the variant leaves out). The roles turned round send the hen as the hidden layer first, then the bones as the solid
   model: sent the other way, the hen's body would show wherever a bone (a wing's, a leg's) stands in front of it. */
static const ph_step_t ph_order[PH_V_N][PH_P_N] = {
    { { PH_P_SKY, SH4DER_XRAY_SOLID }, { PH_P_GROUND, SH4DER_XRAY_SOLID }, { PH_P_FENCE, SH4DER_XRAY_SOLID },
      { PH_P_GHOST, SH4DER_XRAY_HIDDEN }, { PH_P_BONES, SH4DER_XRAY_HIDDEN }, { PH_P_HEN, SH4DER_XRAY_SOLID } },
    { { PH_P_SKY, SH4DER_XRAY_SOLID }, { PH_P_GROUND, SH4DER_XRAY_SOLID }, { PH_P_FENCE, SH4DER_XRAY_SOLID },
      { PH_P_HEN, SH4DER_XRAY_SOLID }, { PH_P_GHOST, SH4DER_XRAY_HIDDEN }, { PH_P_BONES, SH4DER_XRAY_HIDDEN } },
    { { PH_P_SKY, SH4DER_XRAY_SOLID }, { PH_P_GROUND, SH4DER_XRAY_SOLID }, { PH_P_FENCE, SH4DER_XRAY_SOLID },
      { PH_P_HEN, SH4DER_XRAY_HIDDEN }, { PH_P_BONES, SH4DER_XRAY_SOLID }, { PH_P_GHOST, 0xff } },
    { { PH_P_SKY, SH4DER_XRAY_SOLID }, { PH_P_GROUND, SH4DER_XRAY_SOLID }, { PH_P_FENCE, SH4DER_XRAY_SOLID },
      { PH_P_HEN, SH4DER_XRAY_SOLID }, { PH_P_GHOST, 0xff }, { PH_P_BONES, 0xff } },
};

static const char *const ph_variant_name[PH_V_N] = { "RIGHT ORDER", "MODEL FIRST", "LIFE WALL", "SORTED LIST" };
static const char *const ph_variant_line[PH_V_N] = {
    "bones and ghost before the hen: X-ray only behind the fence",
    "the hen sent first: her own body is X-rayed everywhere",
    "a skeleton in the open; the fence shows her alive",
    "hidden layers in the sorted list: the compare is ignored",
};
static const char *const ph_layer_name[PH_L_N] = { "GHOST+BONES", "GHOST", "BONES", "NO LAYERS" };

/* one flat ID colour a pass for the check (RGB565 on the screen) */
static const uint16_t ph_id565[PH_P_N] = { 0x0000u, 0x07e0u, 0xf800u, 0x001fu, 0xffffu, 0xffe0u };

/* ---- the look: dusk, a flat loud palette ---- */
#define PH_C_SKY0   0x2a1a5eu               /* the top of the sky, deep violet */
#define PH_C_SKY1   0x5a2380u
#define PH_C_SKY2   0x9c2f86u
#define PH_C_SKY3   0xd44a7au               /* magenta */
#define PH_C_SKY4   0xf06e5cu
#define PH_C_SKY5   0xff9447u               /* the horizon, orange */
#define PH_C_HAZE   0x6e3468u               /* the ground's far colour and the sky under the horizon */
#define PH_C_SUN    0xffd35au
#define PH_C_GND_A  0x3a2152u
#define PH_C_GND_B  0x452a5eu
#define PH_C_PLANK  0xf6e7c8u
#define PH_C_RAIL   0xc39c6cu
#define PH_C_HEN    0xf7f2e8u
#define PH_C_WING   0xe6dccbu
#define PH_C_COMB   0xe5352cu
#define PH_C_BEAK   0xf4a93au
#define PH_C_EYE    0x1b1326u
#define PH_C_GHOST  0x0f5463u
#define PH_C_BONE   0xe2fcffu

#define PH_AMBIENT  0.70f
#define PH_KEY      0.45f                   /* the key light's share, from the sky in front and to the left */

/* ---- the set ---- */
#define PH_FENCE_X0     (-0.25f)
#define PH_PLANKS       20u
#define PH_PLANK_STEP   0.14f
#define PH_PLANK_W      0.09f
#define PH_PLANK_H      0.60f
#define PH_PLANK_TIP    0.07f
#define PH_PLANK_T      0.02f
#define PH_RAIL_Y0      0.16f
#define PH_RAIL_Y1      0.46f
#define PH_RAIL_HALF_Y  0.025f
#define PH_RAIL_Z       (-0.025f)
#define PH_RAIL_HALF_Z  0.012f
#define PH_HEN_Z        (-0.32f)            /* the hen walks along this line, behind the fence */
#define PH_WALK_X0      (-1.05f)            /* in the open, left of the fence */
#define PH_WALK_X1      1.95f               /* behind it */
#define PH_TILE         0.6f
#define PH_TILES_X      22u
#define PH_TILES_Z      19u
#define PH_GROUND_Z0    0.9f                /* the ground's near edge (the eye is at z 1.2) */
#define PH_SKY_Z        (-30.0f)

/* ---- the hen: a box on each joint, about 0.4 m tall, facing -z in her own frame (Kang's table) ---- */
enum { PH_H_BODY, PH_H_NECK, PH_H_HEAD, PH_H_BEAK, PH_H_COMB, PH_H_TAIL, PH_H_WING_L, PH_H_WING_R, PH_H_THIGH_L, PH_H_THIGH_R,
       PH_H_SHIN_L, PH_H_SHIN_R, PH_H_FOOT_L, PH_H_FOOT_R, PH_H_EYE_L, PH_H_EYE_R, PH_H_WATTLE, PH_H_N };

static const sh4der_boxfig_part_t ph_hen_rig[PH_H_N] = {
    { -1, { 1, 1, 1 }, PH_C_HEN,  {  0.00f,  0.22f,  0.00f }, {  0.00f,  0.00f,  0.00f }, { 0.090f, 0.080f, 0.130f } },
    {  0, { 1, 1, 1 }, PH_C_HEN,  {  0.00f,  0.05f, -0.10f }, {  0.00f,  0.05f,  0.00f }, { 0.035f, 0.060f, 0.035f } },
    {  1, { 1, 1, 1 }, PH_C_HEN,  {  0.00f,  0.11f,  0.00f }, {  0.00f,  0.03f, -0.01f }, { 0.040f, 0.040f, 0.045f } },
    {  2, { 1, 1, 1 }, PH_C_BEAK, {  0.00f,  0.02f, -0.055f }, { 0.00f,  0.00f, -0.02f }, { 0.012f, 0.010f, 0.020f } },
    {  2, { 1, 1, 1 }, PH_C_COMB, {  0.00f,  0.07f,  0.00f }, {  0.00f,  0.015f, 0.00f }, { 0.008f, 0.020f, 0.035f } },
    {  0, { 1, 1, 1 }, PH_C_HEN,  {  0.00f,  0.04f,  0.12f }, {  0.00f,  0.04f,  0.03f }, { 0.060f, 0.060f, 0.030f } },
    {  0, { 1, 1, 1 }, PH_C_WING, {  0.09f,  0.02f,  0.00f }, {  0.01f,  0.00f,  0.01f }, { 0.015f, 0.060f, 0.100f } },
    {  0, { 1, 1, 1 }, PH_C_WING, { -0.09f,  0.02f,  0.00f }, { -0.01f,  0.00f,  0.01f }, { 0.015f, 0.060f, 0.100f } },
    {  0, { 1, 1, 1 }, PH_C_HEN,  {  0.04f, -0.06f,  0.01f }, {  0.00f, -0.04f,  0.00f }, { 0.025f, 0.040f, 0.030f } },
    {  0, { 1, 1, 1 }, PH_C_HEN,  { -0.04f, -0.06f,  0.01f }, {  0.00f, -0.04f,  0.00f }, { 0.025f, 0.040f, 0.030f } },
    {  8, { 1, 1, 1 }, PH_C_BEAK, {  0.00f, -0.08f,  0.00f }, {  0.00f, -0.04f,  0.00f }, { 0.008f, 0.040f, 0.008f } },
    {  9, { 1, 1, 1 }, PH_C_BEAK, {  0.00f, -0.08f,  0.00f }, {  0.00f, -0.04f,  0.00f }, { 0.008f, 0.040f, 0.008f } },
    { 10, { 1, 1, 1 }, PH_C_BEAK, {  0.00f, -0.08f,  0.00f }, {  0.00f, -0.005f, -0.02f }, { 0.025f, 0.005f, 0.035f } },
    { 11, { 1, 1, 1 }, PH_C_BEAK, {  0.00f, -0.08f,  0.00f }, {  0.00f, -0.005f, -0.02f }, { 0.025f, 0.005f, 0.035f } },
    {  2, { 1, 1, 1 }, PH_C_EYE,  {  0.00f,  0.00f,  0.00f }, {  0.041f, 0.045f, -0.03f }, { 0.004f, 0.009f, 0.009f } },
    {  2, { 1, 1, 1 }, PH_C_EYE,  {  0.00f,  0.00f,  0.00f }, { -0.041f, 0.045f, -0.03f }, { 0.004f, 0.009f, 0.009f } },
    {  2, { 1, 1, 1 }, PH_C_COMB, {  0.00f,  0.00f,  0.00f }, {  0.00f, -0.018f, -0.05f }, { 0.008f, 0.016f, 0.008f } },
};

/* the bones: a box in the frame of the part named, turned `yaw` radians about that part's y (the toes' fan) */
typedef struct { uint8_t part; float centre[3], half[3], yaw; } ph_bone_t;

#define PH_BONES 29u
static const ph_bone_t ph_bone[PH_BONES] = {
    { PH_H_HEAD,  { 0.00f, 0.030f, -0.010f }, { 0.028f, 0.028f, 0.032f }, 0.0f },     /* skull */
    { PH_H_BEAK,  { 0.00f, -0.003f, -0.018f }, { 0.008f, 0.005f, 0.016f }, 0.0f },    /* jaw */
    { PH_H_NECK,  { 0.00f, 0.020f, 0.000f }, { 0.012f, 0.010f, 0.012f }, 0.0f },
    { PH_H_NECK,  { 0.00f, 0.050f, 0.000f }, { 0.012f, 0.010f, 0.012f }, 0.0f },
    { PH_H_NECK,  { 0.00f, 0.080f, 0.000f }, { 0.012f, 0.010f, 0.012f }, 0.0f },
    { PH_H_BODY,  { 0.00f, 0.050f, -0.080f }, { 0.012f, 0.012f, 0.018f }, 0.0f },     /* spine */
    { PH_H_BODY,  { 0.00f, 0.050f, -0.027f }, { 0.012f, 0.012f, 0.018f }, 0.0f },
    { PH_H_BODY,  { 0.00f, 0.050f, 0.027f }, { 0.012f, 0.012f, 0.018f }, 0.0f },
    { PH_H_BODY,  { 0.00f, 0.050f, 0.080f }, { 0.012f, 0.012f, 0.018f }, 0.0f },
    { PH_H_BODY,  { 0.00f, 0.010f, -0.060f }, { 0.075f, 0.008f, 0.006f }, 0.0f },     /* ribs */
    { PH_H_BODY,  { 0.00f, 0.010f, -0.020f }, { 0.075f, 0.008f, 0.006f }, 0.0f },
    { PH_H_BODY,  { 0.00f, 0.010f, 0.020f }, { 0.075f, 0.008f, 0.006f }, 0.0f },
    { PH_H_BODY,  { 0.00f, -0.060f, -0.020f }, { 0.005f, 0.020f, 0.070f }, 0.0f },    /* keel */
    { PH_H_BODY,  { 0.00f, 0.020f, 0.080f }, { 0.050f, 0.010f, 0.030f }, 0.0f },      /* pelvis */
    { PH_H_WING_L, { 0.01f, 0.000f, 0.010f }, { 0.006f, 0.006f, 0.085f }, 0.0f },
    { PH_H_WING_R, { -0.01f, 0.000f, 0.010f }, { 0.006f, 0.006f, 0.085f }, 0.0f },
    { PH_H_THIGH_L, { 0.00f, -0.040f, 0.000f }, { 0.008f, 0.038f, 0.008f }, 0.0f },
    { PH_H_THIGH_R, { 0.00f, -0.040f, 0.000f }, { 0.008f, 0.038f, 0.008f }, 0.0f },
    { PH_H_SHIN_L, { 0.00f, -0.040f, 0.000f }, { 0.006f, 0.038f, 0.006f }, 0.0f },
    { PH_H_SHIN_R, { 0.00f, -0.040f, 0.000f }, { 0.006f, 0.038f, 0.006f }, 0.0f },
    { PH_H_FOOT_L, { -0.010f, -0.005f, -0.024f }, { 0.004f, 0.004f, 0.026f }, 0.4f },  /* toes: three forward in a fan, one back, all inside the foot box */
    { PH_H_FOOT_L, { 0.000f, -0.005f, -0.026f }, { 0.004f, 0.004f, 0.026f }, 0.0f },
    { PH_H_FOOT_L, { 0.010f, -0.005f, -0.024f }, { 0.004f, 0.004f, 0.026f }, -0.4f },
    { PH_H_FOOT_L, { 0.000f, -0.005f, 0.006f }, { 0.004f, 0.004f, 0.008f }, 0.0f },
    { PH_H_FOOT_R, { -0.010f, -0.005f, -0.024f }, { 0.004f, 0.004f, 0.026f }, 0.4f },
    { PH_H_FOOT_R, { 0.000f, -0.005f, -0.026f }, { 0.004f, 0.004f, 0.026f }, 0.0f },
    { PH_H_FOOT_R, { 0.010f, -0.005f, -0.024f }, { 0.004f, 0.004f, 0.026f }, -0.4f },
    { PH_H_FOOT_R, { 0.000f, -0.005f, 0.006f }, { 0.004f, 0.004f, 0.008f }, 0.0f },
    { PH_H_TAIL,  { 0.00f, 0.030f, 0.020f }, { 0.008f, 0.030f, 0.008f }, 0.0f },
};

/* ---- the state ---- */

typedef struct {
    float x, yaw, speed;            /* the hen's place along her line, her heading, her speed as a share of the most */
    float eye[3];
    sh4der_chase_cam_t cam;
    shz_mat4x4_t mtx;               /* the camera: world to (X, Y, W) for ksma_pvr_project */
} ph_frame_t;

/* The frame's vertices, before and after the projector, in one struct so the two arrays are not a multiple of the operand
   cache's 16 KB apart (4096 records is 131,072 bytes, so one extra record sits between them). */
static struct { ksma_sqsend_rec_t src[PH_V_MAX]; ksma_sqsend_rec_t gap; ksma_sqsend_rec_t scr[PH_V_MAX]; } ph_v;
static ph_poly_t ph_poly[PH_POLY_MAX];
static unsigned ph_npoly, ph_nv, ph_full;              /* ph_full: polygons refused for want of room this frame */
static sh4der_boxfig_mat_t ph_hw[PH_H_N];               /* the hen's parts in the world */
static float ph_light[3];
static ph_frame_t ph_f;

/* 1 when ready; 0 when the rig is not usable */
static int ph_init(void) {
    unsigned i;

    if (!sh4der_boxfig_ok(ph_hen_rig, PH_H_N)) return 0;
    ph_strip_init();
    ph_light[0] = -0.40f; ph_light[1] = 0.80f; ph_light[2] = 0.45f;
    sh4der_norm3_(ph_light);
    for (i = 0; i < PH_V_MAX; i++) { ph_v.src[i].flags = PH_CMD_VERTEX; ph_v.src[i].u = ph_v.src[i].v = 0.0f; ph_v.src[i].oargb = 0u; }
    return 1;
}

/* ---- the motion: a pure function of the time ---- */

/* distance along a leg of length L taken in time T, at time u, with the speed ramped up and down over r seconds; *s gets the
   speed as a share of the most */
static inline float ph_leg_(float u, float T, float r, float L, float *s) {
    const float vmax = L * sh4der_recip_pos_(T - r);

    if (u <= 0.0f) { *s = 0.0f; return 0.0f; }
    if (u >= T) { *s = 0.0f; return L; }
    if (u < r) { *s = u * sh4der_recip_pos_(r); return vmax * u * u * sh4der_recip_pos_(2.0f * r); }
    if (u > T - r) { const float v = T - u; *s = v * sh4der_recip_pos_(r); return L - vmax * v * v * sh4der_recip_pos_(2.0f * r); }
    *s = 1.0f;
    return vmax * (u - 0.5f * r);
}

#define PH_WALK_T   8.0f                    /* a walk across: 8 s, then 2 s stopped at the end */
#define PH_RAMP_T   0.7f

/* the hen's place, heading, speed and step phase at time t (any t: it is taken modulo the loop) */
static void ph_hen_track(float t, float *x, float *yaw, float *speed, float *phase) {
    const float L = PH_WALK_X1 - PH_WALK_X0, vmax = L * sh4der_recip_pos_(PH_WALK_T - PH_RAMP_T);
    float u, d, s, k, done;

    t = t - sh4der_floor_(t * (1.0f / PH_LOOP_S)) * PH_LOOP_S;
    if (t < 10.0f) {
        d = ph_leg_(t, PH_WALK_T, PH_RAMP_T, L, &s);
        *x = PH_WALK_X0 + d;
        done = d;
        u = t - 8.3f;                       /* the turn at the right end: from facing +x round past the camera to facing -x */
        ph_smooth_(u * (1.0f / 1.0f), &k);
        *yaw = -0.5f * PH_PI - PH_PI * k;
    } else {
        d = ph_leg_(t - 10.0f, PH_WALK_T, PH_RAMP_T, L, &s);
        *x = PH_WALK_X1 - d;
        done = L + d;
        u = t - 18.3f;                      /* and back at the left end, again past the camera */
        ph_smooth_(u, &k);
        *yaw = -1.5f * PH_PI + PH_PI * k;
    }
    *speed = s;
    *phase = 4.0f * PH_PI * done * sh4der_recip_pos_(vmax);   /* two strides a second at full speed; the feet never slide */
}

/* a peck: 0 .. 1 .. 0 over 0.4 s with no jolt at either end, every 3 s while she walks and once more at each end */
#define PH_PECK_S 0.4f
static inline float ph_peck_(float t) {
    float u = t - sh4der_floor_(t * (1.0f / 3.0f)) * 3.0f, e, c;

    if (u > PH_PECK_S) return 0.0f;
    sh4der_sincos_(PH_PI * u * (1.0f / PH_PECK_S), &e, &c);
    return e * e;
}

/* Pose the hen at time t: fills ph_hw and ph_f.x, .yaw, .speed. Leaves XMTRX changed. */
static void ph_hen_pose(float t) {
    float rot[PH_H_N][3], x, yaw, speed, phase, s1, c1, s2, c2, bob, peck, flap, fs, fc, tl;
    sh4der_boxfig_mat_t root;

    memset(rot, 0, sizeof rot);
    ph_hen_track(t, &x, &yaw, &speed, &phase);
    tl = t - sh4der_floor_(t * (1.0f / PH_LOOP_S)) * PH_LOOP_S;
    sh4der_sincos_(phase, &s1, &c1);
    sh4der_sincos_(2.0f * phase, &s2, &c2);
    bob = 0.01f * sh4der_abs_(s1) * speed;
    peck = ph_peck_(tl) + ((tl > 9.45f && tl < 9.45f + PH_PECK_S) ? ph_peck_(tl - 9.45f) : (tl > 19.45f && tl < 19.45f + PH_PECK_S) ? ph_peck_(tl - 19.45f) : 0.0f);
    peck = sh4der_sat_(peck);

    /* the ruffle: the wings lift and shiver for 0.6 s after each turn */
    sh4der_sincos_(2.0f * PH_PI * 7.0f * tl, &fs, &fc);
    flap = ((tl > 8.8f && tl < 9.4f) || (tl > 18.8f && tl < 19.4f)) ? 0.30f + 0.12f * fs : 0.0f;

    rot[PH_H_THIGH_L][0] = 0.5f * s1 * speed;
    rot[PH_H_THIGH_R][0] = -0.5f * s1 * speed;
    rot[PH_H_SHIN_L][0] = 0.4f * shz_fmaxf(0.0f, -c1) * speed;
    rot[PH_H_SHIN_R][0] = 0.4f * shz_fmaxf(0.0f, c1) * speed;
    rot[PH_H_FOOT_L][0] = -rot[PH_H_THIGH_L][0] - rot[PH_H_SHIN_L][0];   /* the feet stay flat */
    rot[PH_H_FOOT_R][0] = -rot[PH_H_THIGH_R][0] - rot[PH_H_SHIN_R][0];
    rot[PH_H_NECK][0] = 0.25f * s2 * speed - 0.9f * peck;
    rot[PH_H_BODY][0] = -0.12f * peck;
    rot[PH_H_HEAD][0] = 0.5f * peck;
    rot[PH_H_TAIL][0] = 0.08f * s2 * speed;
    rot[PH_H_WING_L][2] = flap;
    rot[PH_H_WING_R][2] = -flap;

    shz_xmtrx_init_identity();
    shz_xmtrx_translate(x, 0.02f + bob, PH_HEN_Z);
    shz_xmtrx_rotate_y(yaw);
    shz_xmtrx_store_4x4(&root);
    sh4der_boxfig_pose(ph_hen_rig, PH_H_N, &root, (const float (*)[3])rot, ph_hw);
    ph_f.x = x; ph_f.yaw = yaw; ph_f.speed = speed;
}

/* The camera at time t: it follows the hen a little late and sways, a loop of the scene's own length. */
static void ph_camera(float t) {
    float hx, yaw, sp, ph, s, c, s2, c2, target[3];

    ph_hen_track(t - 0.6f, &hx, &yaw, &sp, &ph);
    sh4der_sincos_(2.0f * PH_PI * t * (1.0f / PH_LOOP_S), &s, &c);
    sh4der_sincos_(4.0f * PH_PI * t * (1.0f / PH_LOOP_S), &s2, &c2);
    target[0] = 0.8f * hx + 0.10f + 0.06f * s;
    target[1] = 0.24f;
    target[2] = -0.30f;
    ph_f.eye[0] = target[0] + 0.30f * s;
    ph_f.eye[1] = 0.50f + 0.06f * s2;
    ph_f.eye[2] = 1.20f;
    sh4der_chase_cam_look(&ph_f.cam, ph_f.eye, target, PH_FOCAL);
    sh4der_chase_cam_matrix(&ph_f.cam, &ph_f.mtx);
}

/* ---- the polygons ---- */

static inline int ph_add_(unsigned pass, unsigned n, const float (*p)[3], uint32_t argb) {
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || ph_npoly >= PH_POLY_MAX || ph_nv + n > PH_V_MAX) { ph_full++; return 0; }
    ph_poly[ph_npoly].off = (uint16_t)ph_nv; ph_poly[ph_npoly].n = (uint8_t)n; ph_poly[ph_npoly].pass = (uint8_t)pass;
    ph_npoly++;
    for (i = 0; i < n; i++) {
        ksma_sqsend_rec_t *v = &ph_v.src[ph_nv++];

        v->x = p[i][0]; v->y = p[i][1]; v->z = p[i][2]; v->argb = argb;
    }
    return 1;
}

/* A face of a solid (corners in order round it) whose middle is `inside`: dropped when it faces away from the eye, else lit
   by its outward normal and added. */
static inline void ph_face_(unsigned pass, unsigned n, const float (*p)[3], const float inside[3], uint32_t rgb, float amb, float key) {
    float e1[3], e2[3], nr[3], mid[3] = { 0.0f, 0.0f, 0.0f }, out[3], view[3], ndl;
    unsigned i;

    for (i = 0; i < n; i++) { mid[0] += p[i][0]; mid[1] += p[i][1]; mid[2] += p[i][2]; }
    for (i = 0; i < 3u; i++) {
        mid[i] *= sh4der_recip_pos_((float)n);
        e1[i] = p[1][i] - p[0][i];
        e2[i] = p[2][i] - p[0][i];
        out[i] = mid[i] - inside[i];
        view[i] = ph_f.eye[i] - mid[i];
    }
    sh4der_cross_(e1, e2, nr);
    if (sh4der_dot3_(nr, out) < 0.0f) { nr[0] = -nr[0]; nr[1] = -nr[1]; nr[2] = -nr[2]; }
    if (!(sh4der_dot3_(nr, view) > 0.0f)) return;
    sh4der_norm3_(nr);
    ndl = shz_fmaxf(sh4der_dot3_(nr, ph_light), 0.0f);
    (void)ph_add_(pass, n, p, ph_shade(rgb, amb + key * ndl));
}

/* the faces of a box's eight corners (bit 0 + x, bit 1 + y, bit 2 + z), corners in order round each face */
static const uint8_t ph_box_face[6][4] = { { 0, 2, 6, 4 }, { 1, 5, 7, 3 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 1, 3, 2 }, { 4, 6, 7, 5 } };

static inline void ph_box_(unsigned pass, const float (*c)[3], uint32_t rgb, float amb, float key) {
    float mid[3], q[4][3];
    unsigned f, k, i;

    for (i = 0; i < 3u; i++) mid[i] = 0.5f * (c[0][i] + c[7][i]);
    for (f = 0; f < 6u; f++) {
        for (k = 0; k < 4u; k++) for (i = 0; i < 3u; i++) q[k][i] = c[ph_box_face[f][k]][i];
        ph_face_(pass, 4u, (const float (*)[3])q, mid, rgb, amb, key);
    }
}

static inline void ph_box_world_(unsigned pass, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t rgb) {
    float c[8][3];
    unsigned k;

    for (k = 0; k < 8u; k++) { c[k][0] = (k & 1u) ? x1 : x0; c[k][1] = (k & 2u) ? y1 : y0; c[k][2] = (k & 4u) ? z1 : z0; }
    ph_box_(pass, (const float (*)[3])c, rgb, PH_AMBIENT, PH_KEY);
}

static void ph_build_sky(void) {
    static const uint32_t band[7] = { PH_C_HAZE, PH_C_SKY5, PH_C_SKY4, PH_C_SKY3, PH_C_SKY2, PH_C_SKY1, PH_C_SKY0 };
    static const float edge[8] = { -14.0f, 0.0f, 1.2f, 2.6f, 4.4f, 6.8f, 10.0f, 22.0f };
    const float cx = ph_f.eye[0], hw = 26.0f, sun_x = ph_f.eye[0] + 4.0f, sun_y = 2.4f, r = 2.4f;
    float q[4][3];
    unsigned b;

    for (b = 0; b < 7u; b++) {
        q[0][0] = cx - hw; q[0][1] = edge[b];      q[0][2] = PH_SKY_Z;
        q[1][0] = cx + hw; q[1][1] = edge[b];      q[1][2] = PH_SKY_Z;
        q[2][0] = cx + hw; q[2][1] = edge[b + 1u]; q[2][2] = PH_SKY_Z;
        q[3][0] = cx - hw; q[3][1] = edge[b + 1u]; q[3][2] = PH_SKY_Z;
        (void)ph_add_(PH_P_SKY, 4u, (const float (*)[3])q, 0xff000000u | band[b]);
    }
    /* the sun: horizontal slabs of a disc, the gaps between them widening toward its foot */
    for (b = 0; b < 9u; b++) {
        const float y0 = -0.94f + (float)b * (1.94f / 9.0f), h = (1.94f / 9.0f) * (b < 5u ? 0.45f + 0.11f * (float)b : 1.0f);
        const float y1 = y0 + h * 0.999f;
        const float w0 = sh4der_sqrt_(shz_fmaxf(1.0f - y0 * y0, 0.0f)) * r, w1 = sh4der_sqrt_(shz_fmaxf(1.0f - y1 * y1, 0.0f)) * r;

        q[0][0] = sun_x - w0; q[0][1] = sun_y + y0 * r; q[0][2] = PH_SKY_Z + 0.5f;
        q[1][0] = sun_x + w0; q[1][1] = sun_y + y0 * r; q[1][2] = PH_SKY_Z + 0.5f;
        q[2][0] = sun_x + w1; q[2][1] = sun_y + y1 * r; q[2][2] = PH_SKY_Z + 0.5f;
        q[3][0] = sun_x - w1; q[3][1] = sun_y + y1 * r; q[3][2] = PH_SKY_Z + 0.5f;
        if (w1 > 0.01f) (void)ph_add_(PH_P_SKY, 4u, (const float (*)[3])q, 0xff000000u | ph_mix(PH_C_SUN, PH_C_SKY5, 0.35f * (1.0f - (float)b / 8.0f)));
    }
}

/* 1 when every corner is at least PH_NEAR_M in front of the eye */
#define PH_NEAR_M 0.2f
static inline int ph_ahead_(const float (*p)[3], unsigned n) {
    unsigned i;

    for (i = 0; i < n; i++) {
        const float d[3] = { p[i][0] - ph_f.eye[0], p[i][1] - ph_f.eye[1], p[i][2] - ph_f.eye[2] };

        if (!(sh4der_dot3_(d, ph_f.cam.f) > PH_NEAR_M)) return 0;
    }
    return 1;
}

static void ph_build_ground(void) {
    const float x0 = sh4der_floor_(ph_f.eye[0] * (1.0f / PH_TILE)) * PH_TILE - 0.5f * (float)PH_TILES_X * PH_TILE;
    float q[4][3];
    unsigned i, j;

    for (j = 0; j < PH_TILES_Z; j++)
        for (i = 0; i < PH_TILES_X; i++) {
            const float a = x0 + (float)i * PH_TILE, z = PH_GROUND_Z0 - (float)j * PH_TILE;
            const int par = ((int)sh4der_floor_(a * (1.0f / PH_TILE) + 0.5f) + (int)j) & 1;
            float fade;

            ph_smooth_(((float)j - 2.0f) * (1.0f / 15.0f), &fade);
            q[0][0] = a;           q[0][1] = 0.0f; q[0][2] = z;
            q[1][0] = a + PH_TILE; q[1][1] = 0.0f; q[1][2] = z;
            q[2][0] = a + PH_TILE; q[2][1] = 0.0f; q[2][2] = z - PH_TILE;
            q[3][0] = a;           q[3][1] = 0.0f; q[3][2] = z - PH_TILE;
            if (!ph_ahead_(q, 4u)) continue;          /* a tile off to the side of the eye: not seen, and the projector needs depth */
            (void)ph_add_(PH_P_GROUND, 4u, (const float (*)[3])q, 0xff000000u | ph_mix(par ? PH_C_GND_A : PH_C_GND_B, PH_C_HAZE, fade));
        }
}

static void ph_build_fence(void) {
    const float zf = 0.5f * PH_PLANK_T, zb = -0.5f * PH_PLANK_T;
    unsigned i;

    for (i = 0; i < PH_PLANKS; i++) {
        const float x0 = PH_FENCE_X0 + (float)i * PH_PLANK_STEP, x1 = x0 + PH_PLANK_W, xm = 0.5f * (x0 + x1);
        const float H = PH_PLANK_H, T = PH_PLANK_H + PH_PLANK_TIP;
        const float in[3] = { xm, 0.5f * H, 0.0f };
        const float front[5][3] = { { x0, 0, zf }, { x1, 0, zf }, { x1, H, zf }, { xm, T, zf }, { x0, H, zf } };
        const float back[5][3]  = { { x0, 0, zb }, { x0, H, zb }, { xm, T, zb }, { x1, H, zb }, { x1, 0, zb } };
        const float left[4][3]  = { { x0, 0, zb }, { x0, 0, zf }, { x0, H, zf }, { x0, H, zb } };
        const float right[4][3] = { { x1, 0, zf }, { x1, 0, zb }, { x1, H, zb }, { x1, H, zf } };
        const float roofl[4][3] = { { x0, H, zb }, { x0, H, zf }, { xm, T, zf }, { xm, T, zb } };
        const float roofr[4][3] = { { xm, T, zb }, { xm, T, zf }, { x1, H, zf }, { x1, H, zb } };

        ph_face_(PH_P_FENCE, 5u, front, in, PH_C_PLANK, PH_AMBIENT, PH_KEY);
        ph_face_(PH_P_FENCE, 5u, back, in, PH_C_PLANK, PH_AMBIENT, PH_KEY);
        ph_face_(PH_P_FENCE, 4u, left, in, PH_C_PLANK, PH_AMBIENT, PH_KEY);
        ph_face_(PH_P_FENCE, 4u, right, in, PH_C_PLANK, PH_AMBIENT, PH_KEY);
        ph_face_(PH_P_FENCE, 4u, roofl, in, PH_C_PLANK, PH_AMBIENT, PH_KEY);
        ph_face_(PH_P_FENCE, 4u, roofr, in, PH_C_PLANK, PH_AMBIENT, PH_KEY);
    }
    for (i = 0; i < 2u; i++) {
        const float y = i ? PH_RAIL_Y1 : PH_RAIL_Y0;

        ph_box_world_(PH_P_FENCE, PH_FENCE_X0 - 0.05f, y - PH_RAIL_HALF_Y, PH_RAIL_Z - PH_RAIL_HALF_Z,
                      PH_FENCE_X0 + (float)PH_PLANKS * PH_PLANK_STEP + 0.05f, y + PH_RAIL_HALF_Y, PH_RAIL_Z + PH_RAIL_HALF_Z, PH_C_RAIL);
    }
}

/* the eight corners of bone b in the world */
static inline void ph_bone_corners(unsigned b, float c[8][3]) {
    const ph_bone_t *bn = &ph_bone[b];
    float s, co;
    unsigned k;

    sh4der_sincos_(bn->yaw, &s, &co);
    for (k = 0; k < 8u; k++) {
        const float hx = (k & 1u) ? bn->half[0] : -bn->half[0], hy = (k & 2u) ? bn->half[1] : -bn->half[1], hz = (k & 4u) ? bn->half[2] : -bn->half[2];
        const float p[3] = { bn->centre[0] + hx * co + hz * s, bn->centre[1] + hy, bn->centre[2] - hx * s + hz * co };

        sh4der_boxfig_point(&ph_hw[bn->part], p, c[k]);
    }
}

static void ph_build_hen(void) {
    float c[8][3];
    unsigned p, b;

    for (p = 0; p < PH_H_N; p++) {
        sh4der_boxfig_corners(&ph_hen_rig[p], &ph_hw[p], c);
        ph_box_(PH_P_GHOST, (const float (*)[3])c, PH_C_GHOST, 1.0f, 0.0f);
    }
    for (b = 0; b < PH_BONES; b++) {
        ph_bone_corners(b, c);
        ph_box_(PH_P_BONES, (const float (*)[3])c, PH_C_BONE, 0.62f, 0.40f);
    }
    for (p = 0; p < PH_H_N; p++) {
        sh4der_boxfig_corners(&ph_hen_rig[p], &ph_hw[p], c);
        ph_box_(PH_P_HEN, (const float (*)[3])c, ph_hen_rig[p].rgb, PH_AMBIENT, PH_KEY);
    }
}

/* Everything for time t: the pose, the camera and every polygon (world space, in ph_v.src). Leaves XMTRX changed. */
static void ph_build(float t) {
    ph_npoly = 0u; ph_nv = 0u; ph_full = 0u;
    ph_hen_pose(t);
    ph_camera(t);
    ph_build_sky();
    ph_build_ground();
    ph_build_fence();
    ph_build_hen();
}

/* ---- the expected picture ---- */

/* Polygon i (projected, in ph_v.scr) into a picture, fanned from its first corner, with compare `cmp`, write `write`, ID `id`. */
static inline unsigned ph_model_poly(sh4der_xray_buf_t *b, unsigned i, int cmp, int write, uint16_t id) {
    const ph_poly_t *p = &ph_poly[i];
    const ksma_sqsend_rec_t *v = &ph_v.scr[p->off];
    float q[PH_POLY_N_MAX][3];
    unsigned k, n = 0;

    for (k = 0; k < p->n; k++) { q[k][0] = v[k].x; q[k][1] = v[k].y; q[k][2] = v[k].z; }
    for (k = 1; k + 1u < p->n; k++)
        n += sh4der_xray_tri(b, q[0], q[k], q[k + 1u], cmp, write, id);
    return n;
}

/* The opaque list of variant `var` (PH_V_SORTED: only its opaque part) into a picture, one ID a pass from `id` (PH_P_N of
   them), the hidden layers as `layers` says. Projected polygons from ph_v.scr. Returns the samples each pass took in
   `taken` (may be NULL). */
static void ph_model(sh4der_xray_buf_t *b, int var, int layers, const uint16_t *id, unsigned taken[PH_P_N]) {
    unsigned s, i;

    sh4der_xray_clear(b, PH_BG_Z, id[PH_P_SKY]);
    if (taken) memset(taken, 0, PH_P_N * sizeof taken[0]);
    for (s = 0; s < PH_P_N; s++) {
        const ph_step_t st = ph_order[var][s];
        const int cmp = st.kind == SH4DER_XRAY_HIDDEN ? SH4DER_XRAY_CMP_LESS : SH4DER_XRAY_CMP_GREATER;
        const int write = st.kind == SH4DER_XRAY_SOLID;

        if (st.kind == 0xff) continue;
        if (st.pass == PH_P_GHOST && (layers == PH_L_BONES || layers == PH_L_NONE)) continue;
        if (st.pass == PH_P_BONES && (layers == PH_L_GHOST || layers == PH_L_NONE)) continue;
        for (i = 0; i < ph_npoly; i++)
            if (ph_poly[i].pass == st.pass) {
                const unsigned n = ph_model_poly(b, i, cmp, write, id[st.pass]);

                if (taken) taken[st.pass] += n;
            }
    }
}

#endif /* PH_SCENE_H */
