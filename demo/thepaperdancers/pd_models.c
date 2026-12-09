/* The Paper Dancers: every model on screen, turned and lit by the PVR

   demo/thepaperdancers/pd_models.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   What this module does (pd.h, "pd_models.c"): every plane, enemy, guardian part, shot and pickup is drawn without the
   SH-4 turning a single corner, and without it working out a single face's light.

   AT LOAD. Each kind's mesh (pd_models.h) is built in code. The corners of every kind are baked together into three
   256 x 256 palette textures, x, y and depth, as seen from 16 turns by 9 tilts (include/sh4der_bakeview.h); each kind
   takes whole rows of blocks, 15 corners to a row. Each face's direction becomes one texel of a 64 x 64 bump texture
   (include/sh4der_bumplit.h): faces that look up or sideways in a row of their own, faces that look down in the next
   row with their direction mirrored top to bottom, because a bump texel cannot point below its surface.

   EACH FRAME, FOR EACH MODEL (pd_models_add):
     1. Its turn against the line from the eye to its centre, split into a turn, a tilt and a roll. The turn and tilt
        pick the four nearest stored views; the roll is turned into the model's two screen slopes
        (sh4der_bakeview_roll), so a banking plane or a barrel roll costs nothing per corner.
     2. Room in this frame's hidden picture (64 x 128, RGB565): one 16-pixel slot per row of corners per texture, from
        the top down, and a run of pixels for its faces' light, from the bottom up.
     3. The sun turned into the model's own frame, packed into two light words: one for the faces that look up, one,
        mirrored, for those that look down. Where the light falls below a row's horizon, the bump unit cannot take the
        negative share, so the average height of that row's faces takes it off the base level instead.

   THE HIDDEN PASS (pd_models_target_pass, the PVR idle): one scene into this frame's target. For each texture, one quad
   per row of corners: the PVR's filter blends the four stored views, and each pixel becomes one corner, turned. Then
   two bump quads per model: each pixel becomes one face's light. The target's tile table is cut to its 8 tiles for the
   pass (include/sh4der_tilecut.h), and put back before the pass returns.

   ONE FRAME LATE. Two targets take turns. The pass first copies back, by DMA, the corner rows of the target drawn in
   the last frame, then draws this frame's: the SH-4 never waits for a render to read its corners. Each model drawn this
   frame takes its shape (the blended corners) and its light from last frame's picture, found by its kind and its place
   among the models of that kind added in that frame (or, when that one is too far away, the nearest of its kind), and
   its place on screen, its size and its roll from this frame.
   A model that is new this frame is drawn from the next frame on.

   THE SCREEN (pd_models_draw_op, the opaque list): each corner's screen place is the centre plus two multiplies by
   the rolled slopes, its depth one reciprocal. Faces that look away are dropped by their signed area on screen (which
   also drops any face with no area). The rest are sent through the store queues (sh4der_sqsend.h), textured from their
   own light pixel of last frame's target, times their material's colour; a hit adds white through the offset colour.
   Enemy shots are round orbs: a camera-facing square from sh4der_spark_quad, filled as two discs (a rim in the
   enemy's paint, a hot core), with a soft glow added in the translucent list (pd_models_draw_tr). */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "pd.h"
#include "pd_models.h"
#include "pd_curve.h"
#include "sh4der_bakeview.h"
#include "sh4der_bumplit.h"
#include "sh4der_guard.h"
#include "sh4der_pvrx.h"
#include "sh4der_spark.h"
#include "sh4der_sqsend.h"
#include "sh4der_tilecut.h"

/* ---- the look ---------------------------------------------------------------------------------------------------- */

#define PD_LIGHT_H      0.42f               /* how much of a face's light follows the sun (0.5: half-Lambert) */
#define PD_LIGHT_LIFT   0.04f               /* added to every face's light: faces turned from the sun stay coloured */
#define PD_C_INK        0x1c1633u           /* the hard accent */
#define PD_C_HOT        0xfff2c4u           /* a glowing part */
#define PD_HOT_ADD      0.55f               /* how much of a glowing part's colour is added after the light */
#define PD_ORB_CORE     0.55f               /* an orb's hot core, as a share of its radius */
#define PD_ORB_GLOW     2.6f                /* its glow's radius, as a multiple of its radius */
#define PD_ORB_GLOW_A   0.55f               /* the glow's strength at its middle */
#define PD_BOLT_R       0.42f               /* a player's bolt: its head's radius, metres */
#define PD_BOLT_MIN_PX  3.0f                /* and never smaller than this on screen, so it reads at any distance */
#define PD_BOLT_GLOW    3.0f                /* its glow's radius, as a multiple of the head's */
#define PD_BOLT_GLOW_A  0.75f               /* the glow's strength at its middle */
#define PD_BOLT_TAIL_A  0.85f               /* the streak's strength at the head; it fades to nothing at the tail */
#define PD_BOLT_TAIL_W  0.8f                /* the streak's half width at the head, as a share of the head's radius */

/* ---- sizes ------------------------------------------------------------------------------------------------------- */

#define PD_TW           64u                 /* the hidden target: 64 x 128 RGB565, 16 KB, two of them */
#define PD_TH           128u
#define PD_BUMP         64u                 /* the bump texture's side */
#define PD_SLOT_W       16u                 /* a corner row's slot in the target: 15 pixels used */
#define PD_SLOTS_ROW    (PD_TW / PD_SLOT_W)
#define PD_KEY_ROWS     28u                 /* rows of blocks a key texture holds */
#define PD_TRIS_MAX     1200u               /* faces sent per frame */
#define PD_ORB_RECS     (PD_ESHOTS_MAX * 24u)
#define PD_BOLT_RECS    (PD_SHOTS_MAX * 24u)   /* per bolt: a glow fan of 24 corners (the heads and streaks need fewer) */
#define PD_NEAR_PX      1.0f                /* a model smaller than this on screen is not drawn */
#define PD_MATCH_M      0.8f                /* how far a model may move in a frame and still be found in the last one */

/* ---- the meshes ---------------------------------------------------------------------------------------------------- */

static pd_mesh_t mesh[PD_KINDS];
static int mesh_built;

/* the radius in the world of each kind, metres */
static const float kind_radius[PD_KINDS] = {
    0.80f,  /* PD_K_PLANE */
    0.85f,  /* PD_K_DART */
    0.90f,  /* PD_K_SPINNER */
    1.10f,  /* PD_K_TURRET */
    1.60f,  /* PD_K_GUARD_CORE */
    1.00f,  /* PD_K_GUARD_PART */
    0.30f,  /* PD_K_SHOT */
    0.20f,  /* PD_K_ESHOT */
    0.50f,  /* PD_K_PICKUP */
};

static unsigned mv_(pd_mesh_t *m, float x, float y, float z) {
    m->v[m->nv][0] = x; m->v[m->nv][1] = y; m->v[m->nv][2] = z;
    return m->nv++;
}

/* a face, wound so that its normal points along `out` */
static void mf_(pd_mesh_t *m, unsigned a, unsigned b, unsigned c, const float out[3], unsigned mat) {
    const float *p = m->v[a], *q = m->v[b], *r = m->v[c];
    float e1[3] = { q[0] - p[0], q[1] - p[1], q[2] - p[2] }, e2[3] = { r[0] - p[0], r[1] - p[1], r[2] - p[2] }, n[3];

    if (m->nf >= PD_MESH_F_MAX) return;
    sh4der_cross_(e1, e2, n);
    if (sh4der_dot3_(n, out) < 0.0f) { const unsigned t = b; b = c; c = t; n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2]; }
    sh4der_norm3_(n);
    m->f[m->nf][0] = (uint8_t)a; m->f[m->nf][1] = (uint8_t)b; m->f[m->nf][2] = (uint8_t)c;
    m->n[m->nf][0] = n[0]; m->n[m->nf][1] = n[1]; m->n[m->nf][2] = n[2];
    m->mat[m->nf] = (uint8_t)mat;
    m->nf++;
}

/* a face of a closed solid: its normal points away from the solid's middle */
static void msolid_(pd_mesh_t *m, unsigned a, unsigned b, unsigned c, const float mid[3], unsigned mat) {
    float out[3];
    unsigned k;

    for (k = 0; k < 3u; k++) out[k] = (m->v[a][k] + m->v[b][k] + m->v[c][k]) * (1.0f / 3.0f) - mid[k];
    mf_(m, a, b, c, out, mat);
}

/* a sheet of paper: two faces on the same corners, one looking along `side`, one the other way */
static void msheet_(pd_mesh_t *m, unsigned a, unsigned b, unsigned c, float sx, float sy, float sz, unsigned mat_a, unsigned mat_b) {
    const float s[3] = { sx, sy, sz }, t[3] = { -sx, -sy, -sz };

    mf_(m, a, b, c, s, mat_a);
    mf_(m, a, b, c, t, mat_b);
}

static void ms_(pd_mesh_t *m, unsigned a, unsigned b, unsigned c) {
    if (m->ns >= PD_MESH_S_MAX) return;
    m->s[m->ns][0] = (uint8_t)a; m->s[m->ns][1] = (uint8_t)b; m->s[m->ns][2] = (uint8_t)c;
    m->ns++;
}

/* the paper aeroplane: a dart folded from one sheet, wings in a shallow V, a keel under the spine, a winglet on each tip */
static void build_plane_(pd_mesh_t *m) {
    const unsigned N = mv_(m, 0.0f, 0.0f, -1.0f), S = mv_(m, 0.0f, 0.0f, 0.80f);
    const unsigned K = mv_(m, 0.0f, -0.27f, 0.66f), Km = mv_(m, 0.0f, -0.12f, -0.20f);
    int side;

    for (side = -1; side <= 1; side += 2) {
        const float s = (float)side;
        const unsigned A = mv_(m, 0.36f * s, 0.05f, 0.02f), W = mv_(m, 0.78f * s, 0.11f, 0.50f), T = mv_(m, 0.88f * s, 0.13f, 0.72f);
        const unsigned B = mv_(m, 0.44f * s, 0.06f, 0.78f), U = mv_(m, 0.90f * s, 0.38f, 0.76f);

        msheet_(m, N, A, B, 0.0f, 1.0f, 0.0f, PD_MAT_IVORY, PD_MAT_IVORY);   /* the inner panel */
        msheet_(m, N, B, S, 0.0f, 1.0f, 0.0f, PD_MAT_IVORY, PD_MAT_IVORY);
        msheet_(m, A, W, B, 0.0f, 1.0f, 0.0f, PD_MAT_PAINT, PD_MAT_PAINT);   /* the painted band along the tip */
        msheet_(m, W, T, B, 0.0f, 1.0f, 0.0f, PD_MAT_PAINT, PD_MAT_PAINT);
        msheet_(m, W, T, U, s, 0.0f, 0.0f, PD_MAT_PAINT, PD_MAT_SHADE);      /* the winglet */
        ms_(m, N, A, B); ms_(m, N, B, S); ms_(m, A, W, B); ms_(m, W, T, B);
    }
    msheet_(m, N, Km, S, 1.0f, 0.0f, 0.0f, PD_MAT_PAINT, PD_MAT_PAINT);      /* the keel */
    msheet_(m, Km, K, S, 1.0f, 0.0f, 0.0f, PD_MAT_PAINT, PD_MAT_PAINT);
}

/* the dart: an arrowhead with a notched tail and a glowing fin */
static void build_dart_(pd_mesh_t *m) {
    const unsigned N = mv_(m, 0.0f, 0.0f, -1.0f), T = mv_(m, 0.0f, 0.24f, 0.18f), B = mv_(m, 0.0f, -0.18f, 0.25f);
    const unsigned R = mv_(m, 0.78f, 0.0f, 0.62f), L = mv_(m, -0.78f, 0.0f, 0.62f), Q = mv_(m, 0.0f, 0.02f, 0.48f);
    const unsigned F = mv_(m, 0.0f, 0.56f, 0.80f);
    const float up[3] = { 0.0f, 1.0f, 0.0f }, dn[3] = { 0.0f, -1.0f, 0.0f };

    mf_(m, N, R, T, up, PD_MAT_PAINT); mf_(m, N, T, L, up, PD_MAT_PAINT);
    mf_(m, T, R, Q, up, PD_MAT_SHADE); mf_(m, T, Q, L, up, PD_MAT_SHADE);
    mf_(m, N, B, R, dn, PD_MAT_INK);   mf_(m, N, L, B, dn, PD_MAT_INK);
    mf_(m, B, Q, R, dn, PD_MAT_INK);   mf_(m, B, L, Q, dn, PD_MAT_INK);
    msheet_(m, T, F, Q, 1.0f, 0.0f, 0.0f, PD_MAT_HOT, PD_MAT_HOT);
    ms_(m, N, R, T); ms_(m, N, T, L); ms_(m, T, R, Q); ms_(m, T, Q, L);
}

/* the spinner: a four-pointed star, a pinwheel of paint and paper on top, ink below */
static void build_spinner_(pd_mesh_t *m) {
    const unsigned T = mv_(m, 0.0f, 0.30f, 0.0f), B = mv_(m, 0.0f, -0.30f, 0.0f);
    unsigned o[8], k;
    const float up[3] = { 0.0f, 1.0f, 0.0f }, dn[3] = { 0.0f, -1.0f, 0.0f };

    for (k = 0; k < 8u; k++) {
        float s, c;
        const float r = (k & 1u) ? 0.36f : 1.0f;

        sh4der_sincos_((float)k * (0.25f * 3.14159265f), &s, &c);
        o[k] = mv_(m, r * c, 0.0f, r * s);
    }
    for (k = 0; k < 8u; k++) {
        const unsigned a = o[k], b = o[(k + 1u) & 7u];

        mf_(m, T, a, b, up, (k & 1u) ? PD_MAT_IVORY : PD_MAT_PAINT);
        mf_(m, B, a, b, dn, (k & 1u) ? PD_MAT_INK : PD_MAT_SHADE);
        ms_(m, T, a, b);
    }
}

/* the turret: a six-sided base in stripes, a domed top in paint, a barrel in ink with a glowing muzzle */
static void build_turret_(pd_mesh_t *m) {
    const float mid[3] = { 0.0f, 0.0f, 0.0f }, bmid[3] = { 0.0f, 0.29f, -0.6f }, fwd[3] = { 0.0f, 0.0f, -1.0f };
    unsigned b[6], t[6], k, A, rl, rr, rt, tl, tr, tt;

    for (k = 0; k < 6u; k++) {
        float s, c;

        sh4der_sincos_((float)k * (3.14159265f / 3.0f) + 3.14159265f / 6.0f, &s, &c);
        b[k] = mv_(m, 0.85f * c, -0.50f, 0.85f * s);
        t[k] = mv_(m, 0.55f * c, 0.05f, 0.55f * s);
    }
    A = mv_(m, 0.0f, 0.38f, 0.0f);
    rl = mv_(m, -0.09f, 0.22f, -0.25f); rr = mv_(m, 0.09f, 0.22f, -0.25f); rt = mv_(m, 0.0f, 0.36f, -0.22f);
    tl = mv_(m, -0.09f, 0.22f, -1.0f);  tr = mv_(m, 0.09f, 0.22f, -1.0f);  tt = mv_(m, 0.0f, 0.36f, -1.0f);
    for (k = 0; k < 6u; k++) {
        const unsigned k1 = (k + 1u) % 6u, mat = (k & 1u) ? PD_MAT_INK : PD_MAT_SHADE;

        msolid_(m, b[k], b[k1], t[k1], mid, mat);
        msolid_(m, b[k], t[k1], t[k], mid, mat);
        msolid_(m, A, t[k], t[k1], mid, PD_MAT_PAINT);
        ms_(m, A, t[k], t[k1]);
    }
    msolid_(m, rl, rt, tt, bmid, PD_MAT_INK); msolid_(m, rl, tt, tl, bmid, PD_MAT_INK);
    msolid_(m, rr, tr, tt, bmid, PD_MAT_INK); msolid_(m, rr, tt, rt, bmid, PD_MAT_INK);
    msolid_(m, rl, tl, tr, bmid, PD_MAT_INK); msolid_(m, rl, tr, rr, bmid, PD_MAT_INK);
    mf_(m, tl, tt, tr, fwd, PD_MAT_HOT);
    ms_(m, rl, tl, tr); ms_(m, rl, tr, rr);
}

/* the guardian's core: a cut jewel with a glowing crown */
static void build_core_(pd_mesh_t *m) {
    const float mid[3] = { 0.0f, 0.0f, 0.0f };
    const unsigned P = mv_(m, 0.0f, 1.0f, 0.0f), Q = mv_(m, 0.0f, -0.85f, 0.0f);
    unsigned u[6], w[6], k;

    for (k = 0; k < 6u; k++) {
        float s, c, s2, c2;

        sh4der_sincos_((float)k * (3.14159265f / 3.0f), &s, &c);
        sh4der_sincos_((float)k * (3.14159265f / 3.0f) + 3.14159265f / 6.0f, &s2, &c2);
        u[k] = mv_(m, 0.50f * c, 0.48f, 0.50f * s);
        w[k] = mv_(m, 0.95f * c2, 0.0f, 0.95f * s2);
    }
    for (k = 0; k < 6u; k++) {
        const unsigned k1 = (k + 1u) % 6u;

        msolid_(m, P, u[k], u[k1], mid, (k & 1u) ? PD_MAT_PAINT : PD_MAT_HOT);
        msolid_(m, u[k], w[k], u[k1], mid, PD_MAT_PAINT);
        msolid_(m, w[k], w[k1], u[k1], mid, PD_MAT_SHADE);
        msolid_(m, Q, w[k], w[k1], mid, PD_MAT_INK);
    }
    for (k = 1; k + 1u < 6u; k++) ms_(m, w[0], w[k], w[k + 1u]);
}

/* one of the guardian's outer parts: a long shard, paint on top, a glow underneath at the front */
static void build_part_(pd_mesh_t *m) {
    const float mid[3] = { 0.0f, 0.02f, -0.1f };
    const unsigned N = mv_(m, 0.0f, 0.0f, -1.0f), K = mv_(m, 0.0f, 0.0f, 0.62f), R = mv_(m, 0.60f, 0.0f, -0.05f);
    const unsigned L = mv_(m, -0.60f, 0.0f, -0.05f), T = mv_(m, 0.0f, 0.30f, 0.0f), B = mv_(m, 0.0f, -0.24f, 0.05f);

    msolid_(m, N, R, T, mid, PD_MAT_PAINT); msolid_(m, N, T, L, mid, PD_MAT_PAINT);
    msolid_(m, T, R, K, mid, PD_MAT_SHADE); msolid_(m, T, K, L, mid, PD_MAT_SHADE);
    msolid_(m, N, B, R, mid, PD_MAT_HOT);   msolid_(m, N, L, B, mid, PD_MAT_HOT);
    msolid_(m, B, K, R, mid, PD_MAT_INK);   msolid_(m, B, L, K, mid, PD_MAT_INK);
    ms_(m, N, R, K); ms_(m, N, K, L);
}

/* a player's shot: a small paper dart, its keel in the player's paint */
static void build_shot_(pd_mesh_t *m) {
    const unsigned N = mv_(m, 0.0f, 0.0f, -1.0f), R = mv_(m, 0.50f, 0.06f, 0.75f), L = mv_(m, -0.50f, 0.06f, 0.75f);
    const unsigned S = mv_(m, 0.0f, 0.0f, 0.60f), K = mv_(m, 0.0f, -0.28f, 0.62f);

    msheet_(m, N, R, S, 0.0f, 1.0f, 0.0f, PD_MAT_IVORY, PD_MAT_IVORY);
    msheet_(m, N, S, L, 0.0f, 1.0f, 0.0f, PD_MAT_IVORY, PD_MAT_IVORY);
    msheet_(m, N, K, S, 1.0f, 0.0f, 0.0f, PD_MAT_PAINT, PD_MAT_PAINT);
    ms_(m, N, R, S); ms_(m, N, S, L);
}

/* a pickup: a gem in candy stripes */
static void build_pickup_(pd_mesh_t *m) {
    const float mid[3] = { 0.0f, 0.0f, 0.0f };
    const unsigned T = mv_(m, 0.0f, 1.0f, 0.0f), B = mv_(m, 0.0f, -1.0f, 0.0f);
    const unsigned r0 = mv_(m, 0.72f, 0.0f, 0.0f), r1 = mv_(m, 0.0f, 0.0f, 0.72f), r2 = mv_(m, -0.72f, 0.0f, 0.0f), r3 = mv_(m, 0.0f, 0.0f, -0.72f);
    const unsigned r[4] = { r0, r1, r2, r3 };
    unsigned k;

    for (k = 0; k < 4u; k++) {
        msolid_(m, T, r[k], r[(k + 1u) & 3u], mid, (k & 1u) ? PD_MAT_IVORY : PD_MAT_PAINT);
        msolid_(m, B, r[k], r[(k + 1u) & 3u], mid, (k & 1u) ? PD_MAT_PAINT : PD_MAT_SHADE);
    }
    ms_(m, r0, r1, r2); ms_(m, r0, r2, r3);
}

/* an enemy shot's shadow: a square */
static void build_eshot_(pd_mesh_t *m) {
    const unsigned a = mv_(m, -0.8f, 0.0f, -0.8f), b = mv_(m, 0.8f, 0.0f, -0.8f), c = mv_(m, 0.8f, 0.0f, 0.8f), d = mv_(m, -0.8f, 0.0f, 0.8f);

    ms_(m, a, b, c); ms_(m, a, c, d);
}

static void meshes_build_(void) {
    unsigned k, i;

    if (mesh_built) return;
    memset(mesh, 0, sizeof mesh);
    build_plane_(&mesh[PD_K_PLANE]);
    build_dart_(&mesh[PD_K_DART]);
    build_spinner_(&mesh[PD_K_SPINNER]);
    build_turret_(&mesh[PD_K_TURRET]);
    build_core_(&mesh[PD_K_GUARD_CORE]);
    build_part_(&mesh[PD_K_GUARD_PART]);
    build_shot_(&mesh[PD_K_SHOT]);
    build_eshot_(&mesh[PD_K_ESHOT]);
    build_pickup_(&mesh[PD_K_PICKUP]);
    for (k = 0; k < PD_KINDS; k++) {        /* the farthest corner at 1 */
        pd_mesh_t *m = &mesh[k];
        float far = 0.0f, inv;

        for (i = 0; i < m->nv; i++) far = shz_fmaxf(far, sh4der_dot3_(m->v[i], m->v[i]));
        inv = far > 0.0f ? shz_inv_sqrtf(far) : 1.0f;
        for (i = 0; i < m->nv; i++) { m->v[i][0] *= inv; m->v[i][1] *= inv; m->v[i][2] *= inv; }
        m->radius = kind_radius[k];
    }
    mesh_built = 1;
}

const pd_mesh_t *pd_model_mesh(unsigned kind) {
    meshes_build_();
    return kind < PD_KINDS ? &mesh[kind] : NULL;
}

float pd_model_radius(unsigned kind) { return kind < PD_KINDS ? kind_radius[kind] : 0.0f; }

static void mul3_(const float a[9], const float b[9], float out[9]) {
    unsigned i, k;

    for (i = 0; i < 3u; i++)
        for (k = 0; k < 3u; k++) out[3u * i + k] = a[3u * i] * b[k] + a[3u * i + 1u] * b[3u + k] + a[3u * i + 2u] * b[6u + k];
}

void pd_model_turn(float yaw, float pitch, float roll, float m[9]) {
    float sy, cy, sp, cp, sr, cr, ry[9], rx[9], rz[9], t[9];

    sh4der_sincos_(yaw, &sy, &cy);
    sh4der_sincos_(pitch, &sp, &cp);
    sh4der_sincos_(roll, &sr, &cr);
    ry[0] = cy;   ry[1] = 0.0f; ry[2] = sy;   ry[3] = 0.0f; ry[4] = 1.0f; ry[5] = 0.0f; ry[6] = -sy;  ry[7] = 0.0f; ry[8] = cy;
    rx[0] = 1.0f; rx[1] = 0.0f; rx[2] = 0.0f; rx[3] = 0.0f; rx[4] = cp;   rx[5] = -sp;  rx[6] = 0.0f; rx[7] = sp;   rx[8] = cp;
    rz[0] = cr;   rz[1] = -sr;  rz[2] = 0.0f; rz[3] = sr;   rz[4] = cr;   rz[5] = 0.0f; rz[6] = 0.0f; rz[7] = 0.0f; rz[8] = 1.0f;
    mul3_(ry, rx, t);
    mul3_(t, rz, m);
}

/* ---- the stored views and the faces' light texels ---------------------------------------------------------------- */

typedef struct {
    unsigned row0, rows;                    /* the kind's rows of blocks in the key textures */
    unsigned nup, ndn;                      /* faces that look up or sideways, faces that look down */
    uint8_t grp[PD_MESH_F_MAX];             /* each face: 0 up, 1 down */
    uint8_t at[PD_MESH_F_MAX];              /* its place in its group's run */
    float sbar[2];                          /* each group's average height (sine of its texels' elevation) */
} kind_info_t;

static kind_info_t info[PD_KINDS];
static sh4der_bakeview_layout_t lay;
static float code_val[SH4DER_BAKEVIEW_CODES];
static float sample, half;

static uint8_t key_buf[SH4DER_BAKEVIEW_SIDE * SH4DER_BAKEVIEW_SIDE] __attribute__((aligned(32)));
static uint16_t bump_buf[PD_BUMP * PD_BUMP] __attribute__((aligned(32)));
static float corners[PD_KEY_ROWS * 15u][3];

static pvr_ptr_t key_tex[3], bump_tex, target[2];
static pvr_poly_hdr_t hdr_key[3], hdr_bump, hdr_face[2], hdr_orb, hdr_glow;
static int ready;

/* the tile table cut for the hidden pass */
static sh4der_tilecut_t cut;
static int cut_dead;

static int is_baked_(unsigned kind) { return kind < PD_KINDS && mesh[kind].nf > 0u; }

/* which faces look down, their texels, and the corners of every kind in one list, each kind from a whole row */
static int layout_kinds_(void) {
    unsigned k, f, row = 0, e;

    memset(corners, 0, sizeof corners);
    memset(bump_buf, 0, sizeof bump_buf);
    for (k = 0; k < PD_KINDS; k++) {
        const pd_mesh_t *m = &mesh[k];
        kind_info_t *ki = &info[k];
        float sum[2] = { 0.0f, 0.0f };

        memset(ki, 0, sizeof *ki);
        if (!is_baked_(k)) continue;
        ki->row0 = row;
        ki->rows = sh4der_bakeview_rows(&lay, m->nv);
        row += ki->rows;
        if (row > PD_KEY_ROWS || 2u * k + 1u >= PD_BUMP) return 0;
        for (e = 0; e < m->nv; e++) {
            corners[ki->row0 * lay.across + e][0] = m->v[e][0];
            corners[ki->row0 * lay.across + e][1] = m->v[e][1];
            corners[ki->row0 * lay.across + e][2] = m->v[e][2];
        }
        for (f = 0; f < m->nf; f++) {
            const int down = m->n[f][1] < -0.2f;
            const float n[3] = { m->n[f][0], down ? -m->n[f][1] : m->n[f][1], m->n[f][2] };
            const unsigned g = down ? 1u : 0u, at = g ? ki->ndn++ : ki->nup++;

            ki->grp[f] = (uint8_t)g;
            ki->at[f] = (uint8_t)at;
            bump_buf[sh4der_normalmap_twiddle(at, 2u * k + g)] = sh4der_bumplit_texel(n);
            sum[g] += sh4der_clamp_(n[1], 0.0f, 1.0f);
        }
        ki->sbar[0] = ki->nup ? sum[0] / (float)ki->nup : 0.0f;
        ki->sbar[1] = ki->ndn ? sum[1] / (float)ki->ndn : 0.0f;
        if (ki->nup + ki->ndn > PD_TW) return 0;
    }
    return 1;
}

/* ---- this frame's models: two sets that take turns ----------------------------------------------------------------- */

typedef struct {
    uint8_t kind, ord;                      /* its kind, and its place among this frame's models of that kind */
    uint8_t lx, ly;                         /* the start of its light run in the target */
    uint16_t slot0;                         /* its first corner slot in the target */
    sh4der_bakeview_cell_t cell;            /* the four stored views and the filter's weights */
    uint32_t word[2];                       /* the light words: faces that look up, faces that look down */
    float X, Y, depth;                      /* its centre on screen, pixels, and its depth, metres */
    float ax, bx, ay, by;                   /* the rolled slopes times its radius: a corner at (u, v) lands at X + ax u + bx v */
    float kz;                               /* its depth per unit of a corner's depth code */
    float rpx;                              /* its radius on screen, pixels */
    float pos[3];                           /* its centre in the world */
    uint32_t paint;
    float flash;
} obj_t;

typedef struct {
    obj_t o[PD_MODELS_MAX];
    unsigned n;
    unsigned slots;                         /* corner slots taken */
    unsigned lx, ly;                        /* the light cursor: x in the row ly, rows taken from the bottom up */
    unsigned count[PD_KINDS];
    int16_t by_kind[PD_KINDS][PD_MODELS_MAX];   /* the model of each kind's n-th place */
    int drawn;                              /* 1: its target was drawn */
} set_t;

static set_t sets[2];
static unsigned frame_n;                    /* frames begun */
static const pd_cam_t *cam_now;
static sh4der_bakeview_cam_t bcam;
static uint16_t rb[PD_TW * PD_TH] __attribute__((aligned(32)));
static int rb_ok;                           /* 1: rb holds the last frame's corners */

static ksma_sqsend_rec_t rec[3u * PD_TRIS_MAX];
static ksma_sqsend_rec_t orb_rec[PD_ORB_RECS];
static ksma_sqsend_rec_t bolt_rec[PD_BOLT_RECS];

typedef struct {
    float hx, hy, hz;                       /* the head on screen, pixels, and 1 / depth */
    float tx, ty, tz;                       /* the tail likewise, pulled in front of the near plane */
    float r;                                /* the head's radius, pixels */
    uint32_t paint;
} bolt_t;

static bolt_t bolt[PD_SHOTS_MAX];
static unsigned nbolt;
static uint16_t ident[3u * PD_TRIS_MAX];

static set_t *set_now_(void) { return &sets[frame_n & 1u]; }
static set_t *set_last_(void) { return &sets[(frame_n & 1u) ^ 1u]; }

/* ---- load and unload ----------------------------------------------------------------------------------------------- */

void pd_models_fini(void) {
    unsigned k;

    if (cut.on) { sh4der_pvrx_wait_idle(); (void)sh4der_tilecut_end(&cut); }
    for (k = 0; k < 3u; k++) { if (key_tex[k]) pvr_mem_free(key_tex[k]); key_tex[k] = NULL; }
    for (k = 0; k < 2u; k++) { if (target[k]) pvr_mem_free(target[k]); target[k] = NULL; }
    if (bump_tex) pvr_mem_free(bump_tex);
    bump_tex = NULL;
    ready = 0;
    memset(sets, 0, sizeof sets);
}

int pd_models_init(void) {
    pvr_poly_cxt_t cxt;
    unsigned k, half_offset;

    memset(key_tex, 0, sizeof key_tex);
    memset(target, 0, sizeof target);
    bump_tex = NULL;
    ready = 0;
    meshes_build_();
    if (!sh4der_bakeview_layout(&lay, SH4DER_BAKEVIEW_YAW) || !layout_kinds_()) return 0;
    for (k = 0; k < SH4DER_BAKEVIEW_CODES; k++) code_val[k] = sh4der_bakeview_value(k, 0u);
    for (k = 0; k < 3u * PD_TRIS_MAX; k++) ident[k] = (uint16_t)k;

    for (k = 0; k < 3u; k++) {              /* x, y, depth: baked one at a time through the same buffer */
        key_tex[k] = pvr_mem_malloc(sizeof key_buf);
        if (!key_tex[k]) { pd_models_fini(); return 0; }
        memset(key_buf, 128, sizeof key_buf);
        if (!sh4der_bakeview_bake_xyz(&lay, &corners[0][0], sizeof corners[0], PD_KEY_ROWS * lay.across, 1.0f,
                                      k == 0u ? key_buf : NULL, k == 1u ? key_buf : NULL, k == 2u ? key_buf : NULL)) {
            pd_models_fini();
            return 0;
        }
        pvr_txr_load(key_buf, key_tex[k], sizeof key_buf);
        sh4der_bakeview_hdr(&hdr_key[k], key_tex[k], PD_BANK_MODELS);
    }
    bump_tex = pvr_mem_malloc(sizeof bump_buf);
    for (k = 0; k < 2u; k++) target[k] = pvr_mem_malloc(PD_TW * PD_TH * 2u);
    if (!bump_tex || !target[0] || !target[1]) { pd_models_fini(); return 0; }
    pvr_txr_load(bump_buf, bump_tex, sizeof bump_buf);
    sh4der_bumplit_hdr(&hdr_bump, bump_tex, PD_BUMP, PD_BUMP);
    sh4der_bakeview_palette(PD_BANK_MODELS);

    /* where a pixel samples and where a texel's middle is (KallistiOS sets both bits) */
    half_offset = PVR_GET(PVR_HALF_OFFSET);
    sample = (half_offset & 1u) ? 0.5f : 0.0f;
    half = (half_offset & 4u) ? 0.5f : 0.0f;

    for (k = 0; k < 2u; k++) {              /* the faces: their light pixel times their colour, a hit added on top */
        pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, PD_TW, PD_TH, target[k], PVR_FILTER_NONE);
        cxt.gen.culling = PVR_CULLING_NONE;   /* faces that look away are dropped on the SH-4 */
        cxt.gen.specular = 1;
        cxt.txr.env = PVR_TXRENV_MODULATE;
        pvr_poly_compile(&hdr_face[k], &cxt);
    }
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the orbs */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_orb, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);   /* the orbs' glow, added */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_glow, &cxt);

    for (k = 0; k < 3u; k++) if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr_key[k])) { pd_models_fini(); return 0; }
    if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr_bump) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_face[0])
        || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_face[1]) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_orb)
        || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_glow)) { pd_models_fini(); return 0; }

    sh4der_tilecut_init(&cut, 20u, 15u);
    cut_dead = 0;
    memset(sets, 0, sizeof sets);
    frame_n = 0u;
    rb_ok = 0;
    ready = 1;
    return 1;
}

/* ---- each frame: the models ---------------------------------------------------------------------------------------- */

void pd_models_begin(const pd_cam_t *cam) {
    set_t *s;
    unsigned k;

    frame_n++;
    s = set_now_();
    s->n = s->slots = 0u;
    s->lx = 0u;
    s->ly = PD_TH - 1u;
    s->drawn = 0;
    for (k = 0; k < PD_KINDS; k++) s->count[k] = 0u;
    cam_now = cam;
    nbolt = 0u;
    for (k = 0; k < 3u; k++) { bcam.eye[k] = cam->view.e[k]; bcam.right[k] = cam->view.r[k]; bcam.up[k] = cam->view.u[k]; bcam.fwd[k] = cam->view.f[k]; }
    bcam.focal = cam->focal;
    bcam.cx = 0.5f * (float)PD_SCREEN_W;
    bcam.cy = 0.5f * (float)PD_SCREEN_H;
}

/* the light words of a model: the sun in its own frame, and mirrored for the faces that look down */
static void light_words_(const kind_info_t *ki, const float m[9], uint32_t word[2]) {
    const float sun[3] = { PD_SUN_X, PD_SUN_Y, PD_SUN_Z };
    float l[3];
    unsigned g;

    l[0] = m[0] * sun[0] + m[3] * sun[1] + m[6] * sun[2];     /* the turn's transpose: world to the model's frame */
    l[1] = m[1] * sun[0] + m[4] * sun[1] + m[7] * sun[2];
    l[2] = m[2] * sun[0] + m[5] * sun[1] + m[8] * sun[2];
    for (g = 0; g < 2u; g++) {
        const float lg[3] = { l[0], g ? -l[1] : l[1], l[2] };
        float e, q, lift = PD_LIGHT_LIFT;

        sh4der_bumplit_angles(lg, &e, &q);
        if (e < 0.0f) lift += PD_LIGHT_H * shz_sinf(e) * ki->sbar[g];   /* the share the unit cannot take below its horizon */
        word[g] = sh4der_bumplit_word(PD_LIGHT_H, lift, e, q);
    }
}

int pd_models_add(unsigned kind, const float at[3], float yaw, float pitch, float roll, uint32_t paint_rgb, float flash) {
    set_t *s;
    obj_t *o;
    float b[9], m[9], r[9], ky, kp, kr, jx[2], jy[2], X, Y, depth, R, rpx, pos[3];

    if (!ready || !cam_now || kind >= PD_KINDS || !at) return -1;
    pos[0] = at[0];                         /* drawn on the bent world: lowered by the drop at its own place */
    pos[1] = at[1] - pd_curve_drop(at[0], at[2]);
    pos[2] = at[2];
    s = set_now_();
    if (s->n >= PD_MODELS_MAX) return -1;
    R = kind_radius[kind];
    if (!sh4der_bakeview_los(bcam.eye, pos, bcam.up, b) || !sh4der_bakeview_screen(&bcam, pos, b, &X, &Y, &depth, jx, jy)) return -1;
    if (depth < cam_now->near + R) return -1;
    rpx = cam_now->focal * R * sh4der_recip_pos_(depth);
    if (rpx < PD_NEAR_PX || X < -rpx || X > (float)PD_SCREEN_W + rpx || Y < -rpx || Y > (float)PD_SCREEN_H + rpx) return -1;

    o = &s->o[s->n];
    o->kind = (uint8_t)kind;
    o->X = X; o->Y = Y; o->depth = depth; o->rpx = rpx;
    o->pos[0] = pos[0]; o->pos[1] = pos[1]; o->pos[2] = pos[2];
    o->paint = paint_rgb & 0xffffffu;
    o->flash = sh4der_sat_(flash);
    if (is_baked_(kind)) {
        const kind_info_t *ki = &info[kind];
        const unsigned need = 3u * ki->rows, run = ki->nup + ki->ndn;
        unsigned lx = s->lx, ly = s->ly;

        if (lx + run > PD_TW) { lx = 0u; ly--; }           /* the light run in one row of the target */
        if ((s->slots + need + PD_SLOTS_ROW - 1u) / PD_SLOTS_ROW > ly) return -1;   /* the picture is full */
        o->slot0 = (uint16_t)s->slots;
        o->lx = (uint8_t)lx; o->ly = (uint8_t)ly;
        s->slots += need;
        s->lx = lx + run; s->ly = ly;

        pd_model_turn(yaw, pitch, roll, m);
        sh4der_bakeview_rel(b, m, r);
        sh4der_bakeview_angles(r, &ky, &kp, &kr);
        sh4der_bakeview_cell(&lay, ky, kp, &o->cell);
        sh4der_bakeview_roll(kr, jx, jy);
        o->ax = jx[0] * R; o->bx = jx[1] * R;
        o->ay = jy[0] * R; o->by = jy[1] * R;
        o->kz = R * sh4der_dot3_(bcam.fwd, b + 6);
        light_words_(ki, m, o->word);
    }
    o->ord = (uint8_t)s->count[kind];
    s->by_kind[kind][s->count[kind]++] = (int16_t)s->n;
    return (int)s->n++;
}

/* ---- the hidden pass ---------------------------------------------------------------------------------------------- */

/* one bump quad: target pixels x .. x + n on row y, over texels 0 .. n of the bump texture's row `trow` */
static void bump_quad_(unsigned x, unsigned y, unsigned n, unsigned trow, uint32_t word) {
    pvr_vertex_t v[4];
    unsigned k;

    for (k = 0; k < 4u; k++) {
        v[k].flags = k == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[k].x = (float)(x + ((k & 2u) ? n : 0u));
        v[k].y = (float)(y + (k & 1u));
        v[k].z = 1.0f;
        v[k].u = (float)((k & 2u) ? n : 0u) * (1.0f / (float)PD_BUMP);
        v[k].v = (float)(trow + (k & 1u)) * (1.0f / (float)PD_BUMP);
        v[k].argb = 0xff000000u;
        v[k].oargb = word;
    }
    pvr_prim(v, sizeof v);
}

void pd_models_target_pass(void) {
    set_t *now = set_now_(), *last = set_last_();
    const unsigned cur = frame_n & 1u;
    unsigned t, i, r;
    int cut_on = 0;

    if (!ready) return;

    /* last frame's corners back to RAM: only the rows its corner slots took */
    rb_ok = 0;
    if (last->drawn && last->slots) {
        const uint32_t rows = (last->slots + PD_SLOTS_ROW - 1u) / PD_SLOTS_ROW;

        rb_ok = sh4der_pvrx_vram_download(rb, target[cur ^ 1u], rows * PD_TW * 2u, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL,
                                          SH4DER_PVRX_DMA_US) >= 0;
    }

    now->drawn = 0;
    if (!now->n || !now->slots) return;
    if (!cut_dead) {                        /* the PVR visits only the target's 2 x 4 tiles */
        if (cut.n < cut.need) (void)sh4der_tilecut_find(&cut);
        cut_on = sh4der_tilecut_begin(&cut, PD_TW / 32u, PD_TH / 32u);
    }
    if (sh4der_pvrx_scene_begin_rtt(target[cur], PD_TW, PD_TH, PD_TW) < 0) {
        if (cut_on && sh4der_tilecut_end(&cut)) cut_dead = 1;
        return;
    }
    pvr_list_begin(PVR_LIST_OP_POLY);
    for (t = 0; t < 3u; t++) {              /* x, y, depth: one quad per row of corners */
        pvr_prim(&hdr_key[t], sizeof hdr_key[t]);
        for (i = 0; i < now->n; i++) {
            const obj_t *o = &now->o[i];
            const kind_info_t *ki = &info[o->kind];

            if (!is_baked_(o->kind)) continue;
            for (r = 0; r < ki->rows; r++) {
                const unsigned slot = o->slot0 + t * ki->rows + r;
                sh4der_bakeview_row_t q;

                sh4der_bakeview_row(&lay, &o->cell, ki->row0 + r, (float)((slot % PD_SLOTS_ROW) * PD_SLOT_W), (float)(slot / PD_SLOTS_ROW),
                                    sample, half, &q);
                sh4der_bakeview_send_row(&q);
            }
        }
    }
    pvr_prim(&hdr_bump, sizeof hdr_bump);   /* the faces' light: one pixel per face */
    for (i = 0; i < now->n; i++) {
        const obj_t *o = &now->o[i];
        const kind_info_t *ki = &info[o->kind];

        if (!is_baked_(o->kind)) continue;
        if (ki->nup) bump_quad_(o->lx, o->ly, ki->nup, 2u * o->kind, o->word[0]);
        if (ki->ndn) bump_quad_(o->lx + ki->nup, o->ly, ki->ndn, 2u * o->kind + 1u, o->word[1]);
    }
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    if (cut_on) {                           /* the table back before any other render goes through it */
        sh4der_pvrx_wait_idle();
        if (sh4der_tilecut_end(&cut)) { cut_dead = 1; printf("paperdancers: the models' tile cut did not restore; passes run uncut\n"); }
    }
    now->drawn = 1;
}

/* ---- the screen ----------------------------------------------------------------------------------------------------- */

static inline uint32_t shade_(uint32_t rgb, float k) {
    const unsigned r = (unsigned)((float)((rgb >> 16) & 255u) * k), g = (unsigned)((float)((rgb >> 8) & 255u) * k), b = (unsigned)((float)(rgb & 255u) * k);

    return (r << 16) | (g << 8) | b;
}

static inline uint32_t add_(uint32_t a, uint32_t b) {
    unsigned r = ((a >> 16) & 255u) + ((b >> 16) & 255u), g = ((a >> 8) & 255u) + ((b >> 8) & 255u), c = (a & 255u) + (b & 255u);

    return ((r > 255u ? 255u : r) << 16) | ((g > 255u ? 255u : g) << 8) | (c > 255u ? 255u : c);
}

/* the corner code of corner e of model `o` (last frame's set) in texture t */
static inline unsigned code_(const obj_t *o, const kind_info_t *ki, unsigned t, unsigned e) {
    const unsigned slot = o->slot0 + t * ki->rows + e / lay.across;
    const unsigned x = (slot % PD_SLOTS_ROW) * PD_SLOT_W + e % lay.across, y = slot / PD_SLOTS_ROW;

    return sh4der_bakeview_g6_565(rb[y * PD_TW + x]);
}

/* every face of one model that looks toward the eye, into rec; returns the records written */
static unsigned model_faces_(const obj_t *o, const obj_t *p, ksma_sqsend_rec_t *out, unsigned room) {
    const pd_mesh_t *m = &mesh[o->kind];
    const kind_info_t *ki = &info[o->kind];
    float sx[PD_MESH_V_MAX], sy[PD_MESH_V_MAX], sz[PD_MESH_V_MAX];
    uint32_t col[PD_MATS], off[PD_MATS];
    unsigned e, f, n = 0;
    const uint32_t flash = (uint32_t)(o->flash * 255.0f) * 0x010101u;

    for (e = 0; e < m->nv; e++) {           /* the shape from last frame, the place and the roll from this frame */
        const float u = code_val[code_(p, ki, 0u, e)], v = code_val[code_(p, ki, 1u, e)], w = code_val[code_(p, ki, 2u, e)];

        sx[e] = o->X + o->ax * u + o->bx * v;
        sy[e] = o->Y + o->ay * u + o->by * v;
        sz[e] = sh4der_recip_pos_(shz_fmaxf(o->depth + o->kz * w, PD_NEAR));
    }
    col[PD_MAT_IVORY] = add_(shade_(PD_PAPER_RGB, 0.45f), shade_(o->paint, 0.55f));   /* paper dyed in the paint: reads at a glance */
    col[PD_MAT_PAINT] = o->paint;
    col[PD_MAT_SHADE] = shade_(o->paint, 0.5f);
    col[PD_MAT_INK] = PD_C_INK;
    col[PD_MAT_HOT] = PD_C_HOT;
    for (e = 0; e < PD_MATS; e++) off[e] = flash;
    off[PD_MAT_HOT] = add_(shade_(PD_C_HOT, PD_HOT_ADD), flash);
    for (f = 0; f < m->nf && n + 3u <= room; f++) {
        const unsigned a = m->f[f][0], b = m->f[f][1], c = m->f[f][2];
        const float area2 = (sx[b] - sx[a]) * (sy[c] - sy[a]) - (sx[c] - sx[a]) * (sy[b] - sy[a]);
        const float u = ((float)(p->lx + (ki->grp[f] ? ki->nup : 0u) + ki->at[f]) + 0.5f) * (1.0f / (float)PD_TW);
        const float v = ((float)p->ly + 0.5f) * (1.0f / (float)PD_TH);
        const unsigned idx[3] = { a, b, c };
        unsigned k;

        if (!(area2 <= -SH4DER_GUARD_MIN_AREA2_PX)) continue;   /* looks away, or has no area: never sent */
        for (k = 0; k < 3u; k++) {
            ksma_sqsend_rec_t *q = &out[n + k];

            q->flags = k == 2u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            q->x = sx[idx[k]]; q->y = sy[idx[k]]; q->z = sz[idx[k]];
            q->u = u; q->v = v;
            q->argb = 0xff000000u | col[m->mat[f]];
            q->oargb = 0xff000000u | off[m->mat[f]];
        }
        n += 3u;
    }
    return n;
}

static inline float far2_(const float a[3], const float b[3]) {
    const float d[3] = { a[0] - b[0], a[1] - b[1], a[2] - b[2] };

    return sh4der_dot3_(d, d);
}

/* the same model in last frame's set: the one of its kind at the same place in the list, or, when that one is too far
   away (a model before it in the list was removed or added), the nearest of its kind close enough; NULL when none is */
static const obj_t *match_(const set_t *last, const obj_t *o) {
    const float reach = 2.0f * kind_radius[o->kind] + PD_MATCH_M, reach2 = reach * reach;
    const obj_t *best = NULL;
    float best2 = reach2;
    unsigned k;

    if (o->ord < last->count[o->kind]) {
        const obj_t *p = &last->o[last->by_kind[o->kind][o->ord]];

        if (far2_(p->pos, o->pos) <= reach2) return p;
    }
    for (k = 0; k < last->count[o->kind]; k++) {
        const obj_t *p = &last->o[last->by_kind[o->kind][k]];
        const float d2 = far2_(p->pos, o->pos);

        if (d2 <= best2) { best2 = d2; best = p; }
    }
    return best;
}

/* an orb's square on screen, through the spark quad: its middle and its half size, pixels, and its 1 / depth */
static int orb_square_(const obj_t *o, float *cx, float *cy, float *h, float *iz) {
    sh4der_spark_t sp;
    sh4der_spark_view_t vw;
    sh4der_spark_vtx_t q[4];
    unsigned k;
    float x = 0.0f, y = 0.0f, z;

    memset(&sp, 0, sizeof sp);
    sp.p[0] = o->pos[0]; sp.p[1] = o->pos[1]; sp.p[2] = o->pos[2];
    sp.q[0] = kind_radius[PD_K_ESHOT];
    sp.shape = SH4DER_SPARK_BILLBOARD;
    sp.life_ms = 1000u;
    sp.argb = 0xffffffffu;
    memset(&vw, 0, sizeof vw);
    for (k = 0; k < 3u; k++) { vw.right[k] = bcam.right[k]; vw.up[k] = bcam.up[k]; vw.fwd[k] = bcam.fwd[k]; vw.eye[k] = bcam.eye[k]; }
    vw.near_z = cam_now ? cam_now->near : PD_NEAR;
    vw.focal_px = bcam.focal;
    vw.min_px = SH4DER_SPARK_MIN_PX;
    vw.cols = vw.rows = 1u;
    if (!sh4der_spark_quad(&sp, &vw, q)) return 0;
    z = sh4der_recip_pos_(q[0].z);
    for (k = 0; k < 4u; k++) { x += q[k].x; y += q[k].y; }
    *cx = bcam.cx + bcam.focal * 0.25f * x * z;
    *cy = bcam.cy - bcam.focal * 0.25f * y * z;
    *h = bcam.focal * 0.5f * (q[2].x - q[0].x) * z;
    *iz = z;
    return *h >= PD_NEAR_PX;
}

/* a world point on the screen through this frame's camera: x and y in pixels, 1 / depth; returns the depth */
static float bolt_point_(const float p[3], float *x, float *y, float *iz) {
    const float d[3] = { p[0] - bcam.eye[0], p[1] - bcam.eye[1], p[2] - bcam.eye[2] };
    const float z = sh4der_dot3_(d, bcam.fwd);

    if (z <= 0.0f) return z;
    *iz = sh4der_recip_pos_(z);
    *x = bcam.cx + bcam.focal * sh4der_dot3_(d, bcam.right) * *iz;
    *y = bcam.cy - bcam.focal * sh4der_dot3_(d, bcam.up) * *iz;
    return z;
}

int pd_models_bolt(const float head_at[3], const float tail_at[3], uint32_t paint_rgb) {
    const float near = cam_now ? cam_now->near : PD_NEAR;
    bolt_t *b;
    float head[3], tail[3], t[3], d[3], zh, zt, x = 0.0f, y = 0.0f, iz = 0.0f;
    unsigned k;

    if (!ready || nbolt >= PD_SHOTS_MAX) return 0;
    for (k = 0; k < 3u; k++) { head[k] = head_at[k]; tail[k] = tail_at[k]; }
    head[1] -= pd_curve_drop(head[0], head[2]);   /* each end lowered by the drop at its own place */
    tail[1] -= pd_curve_drop(tail[0], tail[2]);
    zh = bolt_point_(head, &x, &y, &iz);
    if (zh <= near || x < -64.0f || x > (float)PD_SCREEN_W + 64.0f || y < -64.0f || y > (float)PD_SCREEN_H + 64.0f) return 0;
    b = &bolt[nbolt];
    b->hx = x; b->hy = y; b->hz = iz;
    b->r = shz_fmaxf(bcam.focal * PD_BOLT_R * iz, PD_BOLT_MIN_PX);
    for (k = 0; k < 3u; k++) { t[k] = tail[k]; d[k] = tail[k] - bcam.eye[k]; }
    zt = sh4der_dot3_(d, bcam.fwd);
    if (zt < near + 0.1f) {                 /* the streak is cut where it would pass the near plane */
        const float s = (zh - (near + 0.1f)) * sh4der_recip_pos_(shz_fmaxf(zh - zt, 1.0e-3f));

        for (k = 0; k < 3u; k++) t[k] = head[k] + s * (tail[k] - head[k]);
    }
    if (bolt_point_(t, &b->tx, &b->ty, &b->tz) <= 0.0f) { b->tx = x; b->ty = y; b->tz = iz; }
    b->paint = paint_rgb & 0xffffffu;
    nbolt++;
    return 1;
}

/* a disc as one strip of eight corners, zig-zagging across it */
static void disc_(ksma_sqsend_rec_t *out, float cx, float cy, float r, float z, uint32_t argb) {
    static const unsigned order[8] = { 0u, 1u, 7u, 2u, 6u, 3u, 5u, 4u };
    unsigned k;

    for (k = 0; k < 8u; k++) {
        float s, c;

        sh4der_sincos_((float)order[k] * (0.25f * 3.14159265f) + 0.3927f, &s, &c);
        out[k].flags = k == 7u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        out[k].x = cx + r * c; out[k].y = cy + r * s; out[k].z = z;
        out[k].u = out[k].v = 0.0f;
        out[k].argb = argb; out[k].oargb = 0u;
    }
}

static void send_(const pvr_poly_hdr_t *h, const ksma_sqsend_rec_t *v, unsigned nstrips, unsigned slen) {
    uint32_t sq;

    if (!nstrips) return;
    pvr_prim((void *)h, sizeof *h);
    sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_model_batch(sq, v, ident, nstrips, slen);
    sh4der_sqsend_end(sq);
}

void pd_models_draw_op(void) {
    const set_t *now = set_now_(), *last = set_last_();
    const unsigned cur = frame_n & 1u;
    unsigned i, n = 0, orbs = 0;

    if (!ready) return;
    if (rb_ok) {
        for (i = 0; i < now->n; i++) {
            const obj_t *o = &now->o[i];
            const obj_t *p = is_baked_(o->kind) ? match_(last, o) : NULL;

            if (p) n += model_faces_(o, p, rec + n, 3u * PD_TRIS_MAX - n);   /* none: new this frame, drawn from the next */
        }
        send_(&hdr_face[cur ^ 1u], rec, n / 3u, 3u);
    }
    for (i = 0; i < now->n && orbs + 2u <= PD_ORB_RECS / 8u; i++) {   /* the enemy shots: a rim and a hot core */
        const obj_t *o = &now->o[i];
        float cx, cy, h, iz;

        if (o->kind != PD_K_ESHOT || !orb_square_(o, &cx, &cy, &h, &iz)) continue;
        disc_(&orb_rec[8u * orbs++], cx, cy, h, iz, 0xff000000u | o->paint);
        disc_(&orb_rec[8u * orbs++], cx, cy, h * PD_ORB_CORE, iz * 1.002f, 0xff000000u | PD_C_HOT);
    }
    send_(&hdr_orb, orb_rec, orbs, 8u);
    for (i = 0, orbs = 0u; i < nbolt; i++) {   /* the players' bolts: a rim of the plane's paint and a white-hot core */
        const bolt_t *b = &bolt[i];

        disc_(&bolt_rec[8u * orbs++], b->hx, b->hy, b->r, b->hz, 0xff000000u | add_(b->paint, 0x101010u));
        disc_(&bolt_rec[8u * orbs++], b->hx, b->hy, b->r * 0.6f, b->hz * 1.002f, 0xff000000u | PD_C_HOT);
    }
    send_(&hdr_orb, bolt_rec, orbs, 8u);
}

/* one triangle of a glow fan round (cx, cy); 0 when it has no area on screen */
static int fan_tri_(ksma_sqsend_rec_t *q, float cx, float cy, float r, float iz, unsigned k, uint32_t mid, uint32_t rim) {
    float s0, c0, s1, c1;

    sh4der_sincos_((float)k * (0.25f * 3.14159265f), &s0, &c0);
    sh4der_sincos_((float)(k + 1u) * (0.25f * 3.14159265f), &s1, &c1);
    q[0].x = cx;          q[0].y = cy;          q[0].argb = mid;
    q[1].x = cx + r * c0; q[1].y = cy + r * s0; q[1].argb = rim;
    q[2].x = cx + r * c1; q[2].y = cy + r * s1; q[2].argb = rim;
    if (!sh4der_tri_area_px_ok(q[0].x, q[0].y, q[1].x, q[1].y, q[2].x, q[2].y, SH4DER_GUARD_MIN_AREA2_PX)) return 0;
    q[0].flags = q[1].flags = PVR_CMD_VERTEX;
    q[2].flags = PVR_CMD_VERTEX_EOL;
    q[0].z = q[1].z = q[2].z = iz;
    q[0].u = q[0].v = q[1].u = q[1].v = q[2].u = q[2].v = 0.0f;
    q[0].oargb = q[1].oargb = q[2].oargb = 0u;
    return 1;
}

/* each bolt's streak (a strip of four, bright at the head, gone at the tail) and its glow (a fan of eight) */
static void bolts_tr_(void) {
    unsigned i, k, n = 0u, ns = 0u;

    for (i = 0; i < nbolt; i++) {           /* the streaks first, as strips of four */
        const bolt_t *b = &bolt[i];
        const float dx = b->tx - b->hx, dy = b->ty - b->hy, len2 = dx * dx + dy * dy;
        ksma_sqsend_rec_t *q = &bolt_rec[4u * ns];
        float il, px, py, w0, w1;

        if (len2 < 4.0f) continue;          /* coming straight at the camera: the glow alone */
        il = sh4der_recip_pos_(sh4der_sqrt_(len2));
        px = -dy * il; py = dx * il;        /* across the streak */
        w0 = b->r * PD_BOLT_TAIL_W;
        w1 = w0 * 0.25f;
        q[0].x = b->hx + px * w0; q[0].y = b->hy + py * w0; q[0].z = b->hz;
        q[1].x = b->hx - px * w0; q[1].y = b->hy - py * w0; q[1].z = b->hz;
        q[2].x = b->tx + px * w1; q[2].y = b->ty + py * w1; q[2].z = b->tz;
        q[3].x = b->tx - px * w1; q[3].y = b->ty - py * w1; q[3].z = b->tz;
        q[0].argb = q[1].argb = ((uint32_t)(PD_BOLT_TAIL_A * 255.0f) << 24) | add_(b->paint, 0x181818u);
        q[2].argb = q[3].argb = b->paint;
        for (k = 0; k < 4u; k++) { q[k].flags = k == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; q[k].u = q[k].v = 0.0f; q[k].oargb = 0u; }
        if (!sh4der_tri_area_px_ok(q[0].x, q[0].y, q[1].x, q[1].y, q[2].x, q[2].y, SH4DER_GUARD_MIN_AREA2_PX)
            || !sh4der_tri_area_px_ok(q[1].x, q[1].y, q[2].x, q[2].y, q[3].x, q[3].y, SH4DER_GUARD_MIN_AREA2_PX)) continue;
        ns++;
    }
    send_(&hdr_glow, bolt_rec, ns, 4u);
    for (i = 0; i < nbolt; i++) {
        const bolt_t *b = &bolt[i];
        const uint32_t mid = ((uint32_t)(PD_BOLT_GLOW_A * 255.0f) << 24) | add_(b->paint, 0x141414u);

        for (k = 0; k < 8u && n + 3u <= PD_BOLT_RECS; k++)
            n += 3u * (unsigned)fan_tri_(&bolt_rec[n], b->hx, b->hy, b->r * PD_BOLT_GLOW, b->hz, k, mid, b->paint);
    }
    send_(&hdr_glow, bolt_rec, n / 3u, 3u);
}

void pd_models_draw_tr(void) {
    const set_t *now = set_now_();
    unsigned i, k, n = 0;

    if (!ready) return;
    for (i = 0; i < now->n && n + 24u <= PD_ORB_RECS; i++) {   /* each orb's glow: a fan of eight, bright in the middle */
        const obj_t *o = &now->o[i];
        float cx, cy, h, iz;
        uint32_t mid;

        if (o->kind != PD_K_ESHOT || !orb_square_(o, &cx, &cy, &h, &iz)) continue;
        mid = ((uint32_t)(PD_ORB_GLOW_A * 255.0f) << 24) | add_(o->paint, 0x0c0c0cu);
        for (k = 0; k < 8u; k++)
            n += 3u * (unsigned)fan_tri_(&orb_rec[n], cx, cy, h * PD_ORB_GLOW, iz, k, mid, o->paint & 0xffffffu);
    }
    send_(&hdr_glow, orb_rec, n / 3u, 3u);
    bolts_tr_();
}
