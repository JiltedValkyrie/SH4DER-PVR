/* SH4DER-PVR demo: the PVR hacks disc's shadow puppet scene (a street of blocks at dusk), no KallistiOS in it

   demo/pvrhacks/ph_box.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A street of yellow paving and teal blocks at dusk, the camera gliding down it on rails. Three flat card puppets, a
   hen, a hand and a paper dart, fly over the street and face a fixed light low behind the camera. Each card's shadow is
   a set of closed prisms, one per convex piece of the card, pushed from the card along the light to under the floor
   (include/sh4der_modbox.h). The PVR tests every pixel against them, so the shadows bend exactly over every step and
   edge of the blocks and cost no fill.

   Three modes: PUPPETS (the prisms as inclusion volumes: shadows), CUT-OUT (one big inclusion box over the street,
   everything dark, the puppets' prisms as exclusion volumes) and BOX TEST (box A, inclusion, and a tall box B,
   exclusion, sliding through it). Under the hardware manual's words an exclusion volume cuts light out of the dark;
   under its formula, every pixel the volume covers on the screen keeps its darkness only where the surface is inside
   the volume. The scene shows which the console does.

   This file also holds the check: a white floor filling a 256 x 256 target with box A and box B over it, each pixel's
   expected flag under each reading, and the pixels left out at edges. ph_s11.c draws it all; test/ph_box_test.c checks
   it on the host. */

#ifndef PH_BOX_H
#define PH_BOX_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_modbox.h"
#include "sh4der_sqsend.h"

#define PHB_SPEED     2.2f                  /* the camera's glide down the street, m/s */
#define PHB_EYE_Y     4.4f
#define PHB_LOOK_Y    1.0f
#define PHB_LOOK_Z    10.0f                 /* the camera looks at a point this far ahead */
#define PHB_ROW       2.0f                  /* the paving's rows near the camera */
#define PHB_NEAR_ROWS 42.0f                 /* metres of 2 m rows, then long rows to PHB_FAR */
#define PHB_FAR_ROW   8.0f
#define PHB_FAR       162.0f
#define PHB_CELL      6.0f                  /* the blocks' cells along the street */
#define PHB_BLOCK_GEN  50.0f                /* blocks are made in the cells this far ahead of the eye */
#define PHB_BLOCK_FAR  46.0f                /* a block this far ahead still lies flat in the street ... */
#define PHB_BLOCK_RISE 10.0f                /* ... and rises to its full height over this many metres nearer */
#define PHB_STREET    6.0f                  /* the street's half width; kerbs then pavements beyond */
#define PHB_KERB      0.6f
#define PHB_SIDE      60.0f                 /* the pavements reach this far out */
#define PHB_UNDER     (-0.3f)               /* every volume's bottom cap: under the floor */
#define PHB_PUPPETS   3u
#define PHB_SCALE_K   4u                    /* the dial's start: the scale is k / 8 */
#define PHB_TW        256u                  /* the check's target */
#define PHB_CK_FOCAL  210.0f
#define PHB_V_MAX     4608u
#define PHB_POLY_MAX  1024u
#define PHB_VOL_MAX   40u
#define PHB_GV_MAX    3600u                 /* the glass view: three corners per volume triangle */
#define PHB_GP_MAX    1200u
#define PHB_PIECES    10u                   /* a puppet's pieces at most */
#define PHB_PIECE_STEP 0.02f                /* each later piece of a card drawn this much nearer the light */

/* the light travels this way: down, toward +x and away from the camera (fixed when the disc is built) */
static const float phb_light[3] = { 0.55f, -1.0f, -0.6f };

/* the look: dusk over a yellow street, teal blocks, a pink kerb */
#define PHB_C_SKY0    0x1e1652u
#define PHB_C_SKY1    0x45237au
#define PHB_C_SKY2    0x93368eu
#define PHB_C_HAZE    0xf07a62u
#define PHB_C_TOWN0   0x2c2064u
#define PHB_C_TOWN1   0x3d2a7eu
#define PHB_C_TILE_A  0xffd23fu
#define PHB_C_TILE_B  0xffbc2eu
#define PHB_C_KERB    0xff4f8bu
#define PHB_C_WALK    0xfff0c8u
#define PHB_C_BLOCK   0x21c7b5u
#define PHB_C_BLOCK2  0xff4f8bu
#define PHB_C_HEN     0xf0283cu
#define PHB_C_HEN2    0xffb21fu
#define PHB_C_HAND    0xfff3dcu
#define PHB_C_DART    0x2f6bffu
#define PHB_C_DART2   0x6f9bffu
#define PHB_C_GLASS_I 0x1800e5ffu           /* the glass view: an inclusion volume's faces, added */
#define PHB_C_GLASS_E 0x20ff3cc8u           /* an exclusion volume's */

enum { PHB_P_PLAIN, PHB_P_RCV };            /* no modifier bit; the receivers */
enum { PHB_MODE_PUPPETS, PHB_MODE_CUTOUT, PHB_MODE_BOXES, PHB_MODES };

typedef struct {
    unsigned mode;                          /* PHB_MODE_* */
    int glass;                              /* the volumes drawn as added glass */
    unsigned scale_k;                       /* the shadow's scale, k / 8 */
    unsigned puppets;                       /* 0 .. PHB_PUPPETS */
} phb_dial_t;

typedef struct {
    sh4der_modbox_t m;
    int kind;                               /* SH4DER_MODBOX_INCLUDE or _EXCLUDE */
    int glass;                              /* drawn in the glass view (the cut-out's box over the whole street is not) */
    float scr[SH4DER_MODBOX_CORNERS_MAX][3], vw[SH4DER_MODBOX_CORNERS_MAX][3];
} phb_vol_t;

static sh4der_sqsend_rec_t phb_v[PHB_V_MAX];
static ph_poly_t phb_poly[PHB_POLY_MAX];
static unsigned  phb_npoly, phb_nv, phb_full;
static phb_vol_t phb_vol[PHB_VOL_MAX];
static unsigned  phb_nvol, phb_refused;    /* volumes this frame; prisms left out (not wholly in front, or no room) */
static sh4der_sqsend_rec_t phb_gv[PHB_GV_MAX];
static ph_poly_t phb_gpoly[PHB_GP_MAX];
static unsigned  phb_ngp, phb_ngv;
static sh4der_modbox_view_t phb_view;
static float     phb_zc, phb_horizon, phb_sky_dx;   /* the camera's place, the horizon's screen row, the far town's sideways shift */
static float     phb_card[PHB_PUPPETS][3]; /* each puppet's centre this frame */

static inline uint32_t phb_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float phb_rand_(uint32_t k, uint32_t salt) { return (float)(phb_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

static inline float phb_scale(const phb_dial_t *d) { return (float)(d->scale_k > 8u ? 8u : d->scale_k) * 0.125f; }

/* ---- polygons: clipped at the near plane in view space, then put on the screen ---- */

static void phb_poly_(unsigned pass, unsigned n, const float (*w)[3], uint32_t rgb) {
    float in[PH_POLY_N_MAX][3], out[PH_POLY_N_MAX][3];
    const float near = phb_view.near;
    unsigned i, k, m = 0u;
    sh4der_sqsend_rec_t *v;

    if (n < 3u || n + 1u > PH_POLY_N_MAX) { phb_full++; return; }
    for (i = 0; i < n; i++) sh4der_modbox_to_view(&phb_view, w[i], in[i]);
    for (i = 0; i < n; i++) {
        const float *a = in[i], *b = in[(i + 1u) % n];
        const int ia = a[2] >= near, ib = b[2] >= near;

        if (ia) { out[m][0] = a[0]; out[m][1] = a[1]; out[m][2] = a[2]; m++; }
        if (ia != ib) {
            const float t = sh4der_div_(near - a[2], b[2] - a[2]);

            for (k = 0; k < 3u; k++) out[m][k] = a[k] + t * (b[k] - a[k]);
            out[m][2] = near;
            m++;
        }
    }
    if (m < 3u) return;
    if (phb_npoly >= PHB_POLY_MAX || phb_nv + m > PHB_V_MAX) { phb_full++; return; }
    phb_poly[phb_npoly].off = (uint16_t)phb_nv; phb_poly[phb_npoly].n = (uint8_t)m; phb_poly[phb_npoly].pass = (uint8_t)pass;
    phb_npoly++;
    v = &phb_v[phb_nv];
    phb_nv += m;
    for (i = 0; i < m; i++) {
        float s[3];

        sh4der_modbox_to_screen(&phb_view, out[i], s);
        v[i].flags = PH_CMD_VERTEX; v[i].x = s[0]; v[i].y = s[1]; v[i].z = s[2];
        v[i].u = v[i].v = 0.0f; v[i].argb = 0xff000000u | rgb; v[i].oargb = 0u;
    }
}

/* a screen rectangle at depth z (the sky, the skyline) */
static void phb_rect_(float x0, float y0, float x1, float y1, float z, uint32_t rgb) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (phb_npoly >= PHB_POLY_MAX || phb_nv + 4u > PHB_V_MAX) { phb_full++; return; }
    phb_poly[phb_npoly].off = (uint16_t)phb_nv; phb_poly[phb_npoly].n = 4u; phb_poly[phb_npoly].pass = PHB_P_PLAIN;
    phb_npoly++;
    v = &phb_v[phb_nv];
    phb_nv += 4u;
    for (i = 0; i < 4u; i++) {
        v[i].flags = PH_CMD_VERTEX; v[i].x = (i == 1u || i == 2u) ? x1 : x0; v[i].y = i < 2u ? y0 : y1; v[i].z = z;
        v[i].u = v[i].v = 0.0f; v[i].argb = 0xff000000u | rgb; v[i].oargb = 0u;
    }
}

/* ---- the camera on its rails ---- */

static void phb_camera_(float t) {
    float s, c, h[3], e[3], a[3];

    sh4der_sincos_(0.21f * t, &s, &c);      /* a slow sway from side to side */
    (void)c;
    phb_zc = -PHB_SPEED * t;
    e[0] = 0.6f * s; e[1] = PHB_EYE_Y;  e[2] = phb_zc;
    a[0] = 0.3f * s; a[1] = PHB_LOOK_Y; a[2] = phb_zc - PHB_LOOK_Z;
    (void)sh4der_modbox_view(&phb_view, e, a, PH_FOCAL, 320.0f, 240.0f, SH4DER_MODBOX_NEAR);
    h[0] = phb_view.f[0]; h[1] = 0.0f; h[2] = phb_view.f[2];
    sh4der_norm3_(h);
    phb_horizon = 240.0f - PH_FOCAL * sh4der_div_(sh4der_dot3_(phb_view.u, h), sh4der_dot3_(phb_view.f, h));
    /* the far town lies straight down the street, (0, 0, -1) at infinity: it slides sideways as the camera sways */
    phb_sky_dx = PH_FOCAL * phb_view.r[2] * shz_invf(phb_view.f[2]);
}

/* how far a point is toward the haze: 0 near, 1 before the floor's far end, so the floor meets the sky with no seam */
static inline float phb_haze_(const float *p) {
    float d[3], k;

    sh4der_modbox_to_view(&phb_view, p, d);
    ph_smooth_((d[2] - 16.0f) * (1.0f / (PHB_FAR - 36.0f)), &k);
    return k;
}

/* ---- the floor, the blocks and the sky ---- */

static void phb_quad_(unsigned pass, float x0, float x1, float z0, float z1, uint32_t rgb) {
    const float q[4][3] = { { x0, 0.0f, z0 }, { x1, 0.0f, z0 }, { x1, 0.0f, z1 }, { x0, 0.0f, z1 } };
    const float mid[3] = { 0.5f * (x0 + x1), 0.0f, 0.5f * (z0 + z1) };

    phb_poly_(pass, 4u, q, ph_mix(rgb, PHB_C_HAZE, phb_haze_(mid)));
}

/* one row of the street from z0 to z1 (z1 farther): six paving slabs, chequered by the row's number, the two kerbs
   and the two pavements */
static void phb_row_(float z0, float z1, int row) {
    int i;

    for (i = 0; i < 6; i++) {
        const float x0 = -PHB_STREET + 2.0f * (float)i;

        phb_quad_(PHB_P_RCV, x0, x0 + 2.0f, z0, z1, ((i + row) & 1) ? PHB_C_TILE_A : PHB_C_TILE_B);
    }
    phb_quad_(PHB_P_RCV, -PHB_STREET - PHB_KERB, -PHB_STREET, z0, z1, PHB_C_KERB);
    phb_quad_(PHB_P_RCV, PHB_STREET, PHB_STREET + PHB_KERB, z0, z1, PHB_C_KERB);
    phb_quad_(PHB_P_RCV, -PHB_SIDE, -PHB_STREET - PHB_KERB, z0, z1, PHB_C_WALK);
    phb_quad_(PHB_P_RCV, PHB_STREET + PHB_KERB, PHB_SIDE, z0, z1, PHB_C_WALK);
}

/* 2 m rows near the eye, then 8 m rows to the far end; every row's edges are fixed in the world, so nothing jumps as
   the camera glides */
static void phb_build_floor_(void) {
    const int j0 = (int)sh4der_floor_((phb_zc + 2.0f) * (1.0f / PHB_ROW)), j1 = (int)sh4der_floor_((phb_zc - PHB_NEAR_ROWS) * (1.0f / PHB_ROW));
    const float zn = PHB_ROW * (float)(j1 + 1);                 /* where the 2 m rows end */
    int j, k;

    for (j = j0; j > j1; j--) phb_row_(PHB_ROW * (float)(j + 1), PHB_ROW * (float)j, j);
    for (k = (int)sh4der_floor_(zn * (1.0f / PHB_FAR_ROW)); PHB_FAR_ROW * (float)(k + 1) > phb_zc - PHB_FAR; k--) {
        const float z0 = shz_fminf(PHB_FAR_ROW * (float)(k + 1), zn), z1 = PHB_FAR_ROW * (float)k;

        if (z0 - z1 > 0.01f) phb_row_(z0, z1, k);
    }
}

/* how far a block whose near face is at z1 has risen out of the street: 0 flat (not drawn) far ahead, 1 at full height
   from PHB_BLOCK_RISE nearer, so blocks fold up like a pop-up book instead of appearing at the edge of the town */
static inline float phb_rise(float z1) {
    float k;

    ph_smooth_((PHB_BLOCK_FAR - (phb_zc - z1)) * (1.0f / PHB_BLOCK_RISE), &k);
    return k;
}

/* a block from (x0, 0, z0) to (x1, h, z1) at full height, z1 nearer the camera: its top, its face toward the camera
   and its face toward -x are lit by the light and receive shadows; its face toward +x turns away from the light and is
   drawn in the shadow's own colour, with no modifier bit */
static void phb_block_(float x0, float x1, float z0, float z1, float full_h, uint32_t rgb, float scale) {
    const float h = full_h * phb_rise(z1);
    const float top[4][3] = { { x0, h, z1 }, { x1, h, z1 }, { x1, h, z0 }, { x0, h, z0 } };
    const float front[4][3] = { { x0, 0.0f, z1 }, { x1, 0.0f, z1 }, { x1, h, z1 }, { x0, h, z1 } };
    const float left[4][3] = { { x0, 0.0f, z0 }, { x0, 0.0f, z1 }, { x0, h, z1 }, { x0, h, z0 } };
    const float right[4][3] = { { x1, 0.0f, z1 }, { x1, 0.0f, z0 }, { x1, h, z0 }, { x1, h, z1 } };
    const float mid[3] = { 0.5f * (x0 + x1), 0.5f * h, 0.5f * (z0 + z1) };
    const uint32_t c = ph_mix(rgb, PHB_C_HAZE, phb_haze_(mid));

    if (h < 0.02f) return;                  /* still flat: the sides would have no area */
    phb_poly_(PHB_P_RCV, 4u, top, c);
    phb_poly_(PHB_P_RCV, 4u, front, ph_shade(c, 0.82f) & 0xffffffu);
    phb_poly_(PHB_P_RCV, 4u, left, ph_shade(c, 0.70f) & 0xffffffu);
    phb_poly_(PHB_P_PLAIN, 4u, right, ph_shade(c, 0.82f * scale) & 0xffffffu);
}

/* one group of blocks in a cell, its left end near x: a staircase, a pillar, a low wall, two cubes, or nothing */
static void phb_group_(uint32_t k, float x, float z1, float scale) {
    const float z0 = z1 - 1.6f;
    const uint32_t rgb = phb_rand_(k, 2u) < 0.2f ? PHB_C_BLOCK2 : PHB_C_BLOCK;
    unsigned i;

    switch (phb_hash_(k + 3u) % 5u) {
    case 0:
        for (i = 0; i < 3u; i++)
            phb_block_(x + 1.0f * (float)i, x + 1.0f * (float)(i + 1u), z0, z1, 0.4f + 0.4f * (float)i, rgb, scale);
        break;
    case 1:
        phb_block_(x, x + 0.9f, z0 + 0.4f, z1 - 0.3f, 1.5f + 0.3f * phb_rand_(k, 4u), rgb, scale);
        break;
    case 2:
        phb_block_(x - 0.5f, x + 2.5f, z0 + 0.6f, z1, 0.6f, rgb, scale);
        break;
    case 3:
        phb_block_(x, x + 1.2f, z0, z0 + 1.2f, 1.0f, rgb, scale);
        phb_block_(x + 1.6f, x + 2.4f, z0 + 0.4f, z1, 0.5f, rgb, scale);
        break;
    default:
        break;
    }
}

/* the blocks of one 6 m cell: a group on each side of the street's middle, staggered */
static void phb_cell_(int cell, float scale) {
    const uint32_t k = (uint32_t)(cell * 7919);
    const float z1 = PHB_CELL * (float)(cell + 1) - 1.0f;

    phb_group_(k, -4.8f + 2.0f * phb_rand_(k, 1u), z1, scale);
    phb_group_(k + 101u, 0.4f + 2.0f * phb_rand_(k, 5u), z1 - 2.8f, scale);
}

static void phb_build_blocks_(float scale) {
    const int c0 = (int)sh4der_floor_((phb_zc + 2.0f) * (1.0f / PHB_CELL)), c1 = (int)sh4der_floor_((phb_zc - PHB_BLOCK_GEN) * (1.0f / PHB_CELL));
    int c;

    for (c = c0; c >= c1; c--) phb_cell_(c, scale);
}

static void phb_build_sky_(void) {
    static const uint32_t band[4] = { PHB_C_HAZE, PHB_C_SKY2, PHB_C_SKY1, PHB_C_SKY0 };
    static const float edge[5] = { 0.0f, 14.0f, 34.0f, 64.0f, 900.0f };
    const float h = phb_horizon, z = 2.0f * PH_BG_Z;
    unsigned b;

    for (b = 0; b < 4u; b++) {
        const float y1 = h - edge[b], y0 = h - edge[b + 1u];

        if (y1 <= -8.0f) break;
        phb_rect_(-8.0f, y0 < -8.0f ? -8.0f : y0, 648.0f, y1, z, band[b]);
    }
    phb_rect_(-8.0f, h, 648.0f, 488.0f, z, PHB_C_HAZE);
    for (b = 0; b < 16u; b++) {               /* the far town: flat blocks along the horizon, two rows */
        const float x = -68.0f + phb_sky_dx + 48.0f * (float)b + 20.0f * phb_rand_(b, 81u), w = 30.0f + 34.0f * phb_rand_(b, 82u);
        const float top = h - 8.0f - 26.0f * phb_rand_(b, 83u);

        phb_rect_(x, top, x + w, h + 2.0f, (b & 1u) ? 3.0f * PH_BG_Z : 4.0f * PH_BG_Z, (b & 1u) ? PHB_C_TOWN0 : PHB_C_TOWN1);
    }
}

/* ---- the puppets ---- */

/* one convex piece of a card: corners in the card's own units, its colour, and a swing about a pivot */
typedef struct {
    uint8_t n;
    uint32_t rgb;
    float p[6][2];
    float pivot[2], rot0, amp, freq, phase;
} phb_piece_t;

static const phb_piece_t phb_hen[] = {
    { 6u, PHB_C_HEN,  { { -0.55f, -0.05f }, { -0.25f, -0.42f }, { 0.30f, -0.40f }, { 0.58f, -0.02f }, { 0.38f, 0.22f }, { -0.30f, 0.20f } }, { 0, 0 }, 0, 0, 0, 0 },
    { 3u, PHB_C_HEN,  { { -0.42f, 0.12f }, { -0.60f, -0.10f }, { -0.88f, 0.50f } }, { -0.45f, 0.05f }, 0.0f, 0.12f, 3.0f, 0.0f },
    { 4u, PHB_C_HEN,  { { 0.28f, 0.12f }, { 0.50f, 0.00f }, { 0.74f, 0.50f }, { 0.50f, 0.66f } }, { 0.40f, 0.10f }, 0.0f, 0.10f, 2.0f, 1.0f },
    { 3u, PHB_C_HEN2, { { 0.72f, 0.52f }, { 0.94f, 0.44f }, { 0.70f, 0.40f } }, { 0.40f, 0.10f }, 0.0f, 0.10f, 2.0f, 1.0f },
    { 3u, PHB_C_HEN2, { { 0.48f, 0.62f }, { 0.56f, 0.82f }, { 0.72f, 0.58f } }, { 0.40f, 0.10f }, 0.0f, 0.10f, 2.0f, 1.0f },
    { 3u, PHB_C_HEN,  { { -0.28f, 0.06f }, { 0.30f, 0.08f }, { -0.15f, 0.55f } }, { 0.05f, 0.08f }, -0.1f, 0.55f, 7.0f, 0.0f },
    { 4u, PHB_C_HEN2, { { -0.05f, -0.36f }, { 0.03f, -0.36f }, { 0.00f, -0.78f }, { -0.08f, -0.78f } }, { -0.01f, -0.36f }, 0.0f, 0.35f, 6.0f, 0.0f },
    { 4u, PHB_C_HEN2, { { 0.12f, -0.36f }, { 0.20f, -0.36f }, { 0.17f, -0.78f }, { 0.09f, -0.78f } }, { 0.16f, -0.36f }, 0.0f, 0.35f, 6.0f, 3.14159f },
};

#define PHB_FINGER_(bx, len, rot, ph) \
    { 4u, PHB_C_HAND, { { (bx) - 0.065f, 0.20f }, { (bx) + 0.065f, 0.20f }, { (bx) + 0.055f, 0.20f + (len) }, { (bx) - 0.055f, 0.20f + (len) } }, \
      { (bx), 0.22f }, (rot), 0.14f, 3.0f, (ph) }

static const phb_piece_t phb_hand[] = {
    { 6u, PHB_C_HAND, { { -0.34f, -0.45f }, { 0.30f, -0.45f }, { 0.40f, 0.05f }, { 0.26f, 0.28f }, { -0.28f, 0.28f }, { -0.42f, 0.00f } }, { 0, 0 }, 0, 0, 0, 0 },
    { 4u, PHB_C_HAND, { { -0.24f, -0.45f }, { 0.22f, -0.45f }, { 0.20f, -0.95f }, { -0.22f, -0.95f } }, { 0, 0 }, 0, 0, 0, 0 },
    PHB_FINGER_(-0.22f, 0.48f, 0.18f, 0.0f),
    PHB_FINGER_(-0.07f, 0.56f, 0.06f, 0.8f),
    PHB_FINGER_(0.08f, 0.52f, -0.06f, 1.6f),
    PHB_FINGER_(0.22f, 0.42f, -0.18f, 2.4f),
    { 4u, PHB_C_HAND, { { -0.40f, -0.10f }, { -0.30f, 0.05f }, { -0.72f, 0.35f }, { -0.80f, 0.25f } }, { -0.36f, -0.02f }, 0.0f, 0.18f, 2.0f, 0.5f },
};

static const phb_piece_t phb_dart[] = {
    { 3u, PHB_C_DART,  { { -0.75f, -0.07f }, { 0.95f, 0.00f }, { -0.75f, 0.07f } }, { 0, 0 }, 0, 0, 0, 0 },
    { 3u, PHB_C_DART2, { { 0.45f, 0.02f }, { -0.65f, 0.04f }, { -0.85f, 0.75f } }, { 0.0f, 0.0f }, 0.0f, 0.06f, 5.0f, 0.0f },
    { 3u, PHB_C_DART2, { { 0.45f, -0.02f }, { -0.65f, -0.04f }, { -0.85f, -0.75f } }, { 0.0f, 0.0f }, 0.0f, 0.06f, 5.0f, 3.14159f },
    { 3u, PHB_C_DART,  { { -0.50f, 0.00f }, { -0.80f, 0.00f }, { -0.95f, 0.30f } }, { 0, 0 }, 0, 0, 0, 0 },
};

static const struct { const phb_piece_t *piece; unsigned n; float size; } phb_puppet[PHB_PUPPETS] = {
    { phb_hen,  sizeof phb_hen / sizeof phb_hen[0],   0.95f },
    { phb_hand, sizeof phb_hand / sizeof phb_hand[0], 0.85f },
    { phb_dart, sizeof phb_dart / sizeof phb_dart[0], 1.00f },
};

/* puppet k's centre and its turn in the card's plane at time t, the camera at phb_zc */
static void phb_puppet_at(unsigned k, float t, float c[3], float *roll) {
    float s1, c1, s2, c2, s3, c3;

    if (k == 0u) {
        sh4der_sincos_(0.5f * t, &s1, &c1); sh4der_sincos_(1.3f * t, &s2, &c2); sh4der_sincos_(0.37f * t, &s3, &c3);
        c[0] = -2.4f + 1.2f * s1; c[1] = 3.0f + 0.2f * s2; c[2] = phb_zc - 8.0f + 1.0f * s3;
        *roll = 0.15f * c2;
    } else if (k == 1u) {
        sh4der_sincos_(0.41f * t + 2.0f, &s1, &c1); sh4der_sincos_(1.1f * t + 1.0f, &s2, &c2); sh4der_sincos_(0.29f * t + 1.0f, &s3, &c3);
        c[0] = 2.0f + 1.0f * s1; c[1] = 2.75f + 0.15f * s2; c[2] = phb_zc - 11.0f + 1.2f * s3;
        *roll = 0.25f * c1;
    } else {
        sh4der_sincos_(0.33f * t + 4.0f, &s1, &c1); sh4der_sincos_(0.8f * t, &s2, &c2); sh4der_sincos_(0.23f * t, &s3, &c3);
        c[0] = -0.5f + 3.0f * s1; c[1] = 2.65f + 0.08f * s2; c[2] = phb_zc - 14.0f + 1.5f * s3;
        *roll = 0.25f * c1;
    }
}

/* the card's axes: facing the light, `b` as near world up as it can be, `a` to its right as the camera sees it */
static void phb_card_axes_(float a[3], float b[3]) {
    float l[3] = { phb_light[0], phb_light[1], phb_light[2] }, nrm[3], k;

    sh4der_norm3_(l);
    k = -l[1];                                   /* up . l, negated */
    b[0] = k * l[0]; b[1] = 1.0f + k * l[1]; b[2] = k * l[2];
    sh4der_norm3_(b);
    nrm[0] = -l[0]; nrm[1] = -l[1]; nrm[2] = -l[2];
    sh4der_cross_(b, nrm, a);
    sh4der_norm3_(a);
}

/* piece p of a puppet as world corners at time t */
static unsigned phb_piece_world(const phb_piece_t *p, const float c[3], float roll, float size, float t, float out[6][3]) {
    float a[3], b[3], sr, cr, s, cc, sw, cw;
    unsigned i, k;

    phb_card_axes_(a, b);
    sh4der_sincos_(roll, &sr, &cr);
    sh4der_sincos_(p->freq * t + p->phase, &sw, &cw);   /* the piece's swing about its pivot */
    (void)cw;
    sh4der_sincos_(p->rot0 + p->amp * sw, &s, &cc);
    for (i = 0; i < p->n; i++) {
        const float x0 = p->p[i][0] - p->pivot[0], y0 = p->p[i][1] - p->pivot[1];
        const float x1 = p->pivot[0] + cc * x0 - s * y0, y1 = p->pivot[1] + s * x0 + cc * y0;
        const float x = size * (cr * x1 - sr * y1), y = size * (sr * x1 + cr * y1);

        for (k = 0; k < 3u; k++) out[i][k] = c[k] + x * a[k] + y * b[k];
    }
    return p->n;
}

/* ---- the volumes ---- */

/* a prism made ready for the frame: projected, or left out whole when a corner is not in front */
static void phb_vol_add_(const sh4der_modbox_t *m, int kind, int glass) {
    phb_vol_t *v;

    if (!m->n) { phb_refused++; return; }
    if (phb_nvol >= PHB_VOL_MAX) { phb_refused++; return; }
    v = &phb_vol[phb_nvol];
    v->m = *m;
    v->kind = kind;
    v->glass = glass;
    if (!sh4der_modbox_project(&phb_view, &v->m, v->scr, v->vw)) { phb_refused++; return; }
    phb_nvol++;
}

static void phb_box_(const float lo[3], const float hi[3], int kind, int glass) {
    sh4der_modbox_t m;

    if (!sh4der_modbox_box(&m, lo, hi)) m.n = 0u;
    phb_vol_add_(&m, kind, glass);
}

/* the glass view: every volume triangle as an added triangle */
static void phb_glass_(void) {
    unsigned i, k, c, idx[3];

    phb_ngp = phb_ngv = 0u;
    for (i = 0; i < phb_nvol; i++) {
        const phb_vol_t *v = &phb_vol[i];
        const uint32_t argb = v->kind == SH4DER_MODBOX_EXCLUDE ? PHB_C_GLASS_E : PHB_C_GLASS_I;

        if (!v->glass) continue;
        for (k = 0; k < sh4der_modbox_ntri(&v->m); k++) {
            if (phb_ngp >= PHB_GP_MAX || phb_ngv + 3u > PHB_GV_MAX) { phb_full++; return; }
            sh4der_modbox_tri(&v->m, k, idx);
            if (!sh4der_tri_area_ok(v->vw[idx[0]], v->vw[idx[1]], v->vw[idx[2]], phb_view.near, SH4DER_GUARD_MIN_AREA2)) continue;
            phb_gpoly[phb_ngp].off = (uint16_t)phb_ngv; phb_gpoly[phb_ngp].n = 3u; phb_gpoly[phb_ngp].pass = 0u;
            phb_ngp++;
            for (c = 0; c < 3u; c++) {
                sh4der_sqsend_rec_t *r = &phb_gv[phb_ngv++];

                r->flags = PH_CMD_VERTEX; r->x = v->scr[idx[c]][0]; r->y = v->scr[idx[c]][1]; r->z = v->scr[idx[c]][2];
                r->u = r->v = 0.0f; r->argb = argb; r->oargb = 0u;
            }
        }
    }
}

/* box B's slide across box A in the BOX TEST mode */
static inline float phb_slide(float t) {
    float s, c;

    sh4der_sincos_(0.6f * t, &s, &c);
    (void)c;
    return 1.8f * s;
}

/* the frame at time t: the street, the blocks, the sky, the cards and the volumes of the dial's mode */
static void phb_build(float t, const phb_dial_t *d) {
    const float scale = phb_scale(d);
    float lu[3] = { phb_light[0], phb_light[1], phb_light[2] };
    unsigned k, i;

    sh4der_norm3_(lu);

    phb_npoly = phb_nv = phb_full = phb_nvol = phb_refused = 0u;
    phb_camera_(t);
    phb_build_floor_();
    phb_build_blocks_(scale);
    phb_build_sky_();
    if (d->mode == PHB_MODE_CUTOUT) {           /* one big box over the whole visible street, first */
        const float lo[3] = { -(PHB_SIDE + 2.0f), PHB_UNDER, phb_zc - PHB_FAR - 8.0f }, hi[3] = { PHB_SIDE + 2.0f, 1.9f, phb_zc - 3.0f };

        phb_box_(lo, hi, SH4DER_MODBOX_INCLUDE, 0);
    }
    for (k = 0; k < PHB_PUPPETS; k++) {
        float c[3], roll;

        phb_puppet_at(k, t, c, &roll);
        phb_card[k][0] = c[0]; phb_card[k][1] = c[1]; phb_card[k][2] = c[2];
        if (k >= d->puppets) continue;
        for (i = 0; i < phb_puppet[k].n; i++) {
            const phb_piece_t *p = &phb_puppet[k].piece[i];
            float w[6][3];
            sh4der_modbox_t m;
            const unsigned n = phb_piece_world(p, c, roll, phb_puppet[k].size, t, w);
            float drawn[6][3];
            unsigned j, q;

            /* the pieces of a card share its plane and overlap: each later piece is drawn PHB_PIECE_STEP nearer the
               light, which is also nearer the camera, so overlaps never fight for a pixel; the prism keeps the card */
            for (j = 0; j < n; j++)
                for (q = 0; q < 3u; q++) drawn[j][q] = w[j][q] - PHB_PIECE_STEP * (float)i * lu[q];
            phb_poly_(PHB_P_PLAIN, n, (const float (*)[3])drawn, p->rgb);
            if (d->mode == PHB_MODE_BOXES) continue;
            if (!sh4der_modbox_extrude(&m, (const float (*)[3])w, n, phb_light, SH4DER_MODBOX_LIFT, PHB_UNDER)) m.n = 0u;
            phb_vol_add_(&m, d->mode == PHB_MODE_CUTOUT ? SH4DER_MODBOX_EXCLUDE : SH4DER_MODBOX_INCLUDE, 1);
        }
    }
    if (d->mode == PHB_MODE_BOXES) {            /* box A, inclusion, then box B, exclusion, sliding through it */
        const float s = phb_slide(t);
        const float alo[3] = { -3.4f, PHB_UNDER, phb_zc - 15.0f }, ahi[3] = { 1.4f, 1.6f, phb_zc - 8.5f };
        const float blo[3] = { -1.2f + s, PHB_UNDER, phb_zc - 13.0f }, bhi[3] = { 1.4f + s, 3.4f, phb_zc - 10.5f };

        phb_box_(alo, ahi, SH4DER_MODBOX_INCLUDE, 1);
        phb_box_(blo, bhi, SH4DER_MODBOX_EXCLUDE, 1);
    }
    if (d->glass) phb_glass_();
    else phb_ngp = phb_ngv = 0u;
}

/* ---- the check: a white floor filling a 256 x 256 target, box A and box B over it ---- */

/* the cases: box A alone (inclusion); box A, then box B as an exclusion volume; both as inclusion volumes */
enum { PHB_CK_ALONE, PHB_CK_EXCLUDE, PHB_CK_BOTH, PHB_CK_N };

/* each pixel's tests: inside A, inside B (in the world), A and B covering it on the screen, and left out at an edge */
enum { PHB_IN_A = 1, PHB_IN_B = 2, PHB_FP_A = 4, PHB_FP_B = 8, PHB_EDGE = 128 };

static sh4der_modbox_view_t phb_ck_view;
static sh4der_modbox_t phb_ck_box[2];
static float    phb_ck_scr[2][SH4DER_MODBOX_CORNERS_MAX][3], phb_ck_vw[2][SH4DER_MODBOX_CORNERS_MAX][3];
static float    phb_ck_corner_iz[4];        /* the floor's 1/w at the target's corners: (0,0), (256,0), (256,256), (0,256) */
static uint8_t  phb_ck_bits[PHB_TW * PHB_TW];
static unsigned phb_ck_ready;

/* the floor point under the screen point (px, py) of the check's view, and its 1/w */
static inline void phb_ck_floor_(float px, float py, float q[3], float *iz) {
    const sh4der_modbox_view_t *v = &phb_ck_view;
    const float x = (px - v->cx) * (1.0f / PHB_CK_FOCAL), y = (v->cy - py) * (1.0f / PHB_CK_FOCAL);
    float dir[3], t;
    unsigned k;

    for (k = 0; k < 3u; k++) dir[k] = x * v->r[k] + y * v->u[k] + v->f[k];
    *iz = -dir[1] * shz_invf(v->eye[1]);    /* 1 / t: the view depth is t, as dir's forward part is 1 */
    t = shz_invf(*iz);
    for (k = 0; k < 3u; k++) q[k] = v->eye[k] + t * dir[k];
}

/* the check's view and boxes, and every pixel's tests (once: they do not change) */
static int phb_ck_init(void) {
    static const float eye[3] = { 0.0f, 7.0f, 7.0f }, at[3] = { 0.0f, 0.0f, -1.5f };
    static const float alo[3] = { -3.5f, -1.0f, -6.0f }, ahi[3] = { 1.5f, 1.2f, 1.0f };
    static const float blo[3] = { -1.0f, -1.0f, -3.0f }, bhi[3] = { 3.0f, 4.0f, -0.5f };
    static const float cx[4] = { 0.0f, 256.0f, 256.0f, 0.0f }, cy[4] = { 0.0f, 0.0f, 256.0f, 256.0f };
    static uint8_t raw[PHB_TW * PHB_TW];
    unsigned x, y, b, i;
    float q[3], iz;

    if (phb_ck_ready) return 1;
    if (!sh4der_modbox_view(&phb_ck_view, eye, at, PHB_CK_FOCAL, 128.0f, 128.0f, SH4DER_MODBOX_NEAR)) return 0;
    if (!sh4der_modbox_box(&phb_ck_box[0], alo, ahi) || !sh4der_modbox_box(&phb_ck_box[1], blo, bhi)) return 0;
    for (b = 0; b < 2u; b++)
        if (!sh4der_modbox_project(&phb_ck_view, &phb_ck_box[b], phb_ck_scr[b], phb_ck_vw[b])) return 0;
    for (i = 0; i < 4u; i++) phb_ck_floor_(cx[i], cy[i], q, &phb_ck_corner_iz[i]);
    for (y = 0; y < PHB_TW; y++)
        for (x = 0; x < PHB_TW; x++) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            int in, cov;
            uint8_t bits = 0u;

            phb_ck_floor_(px, py, q, &iz);
            for (b = 0; b < 2u; b++) {
                bits |= (uint8_t)(sh4der_modbox_inside(&phb_ck_box[b], q) ? (b ? PHB_IN_B : PHB_IN_A) : 0);
                sh4der_modbox_sample(&phb_ck_box[b], (const float (*)[3])phb_ck_scr[b], px, py, iz, &in, &cov);
                bits |= (uint8_t)(cov ? (b ? PHB_FP_B : PHB_FP_A) : 0);
            }
            raw[y * PHB_TW + x] = bits;
        }
    for (y = 0; y < PHB_TW; y++)               /* left out: a pixel whose tests differ from a neighbour's */
        for (x = 0; x < PHB_TW; x++) {
            const uint8_t me = raw[y * PHB_TW + x];
            uint8_t out = me;
            int dx, dy;

            for (dy = -1; dy <= 1; dy++)
                for (dx = -1; dx <= 1; dx++) {
                    const int nx = (int)x + dx, ny = (int)y + dy;

                    if (nx < 0 || ny < 0 || nx >= (int)PHB_TW || ny >= (int)PHB_TW) continue;
                    if (raw[(unsigned)ny * PHB_TW + (unsigned)nx] != me) out |= PHB_EDGE;
                }
            phb_ck_bits[y * PHB_TW + x] = out;
        }
    phb_ck_ready = 1u;
    return 1;
}

/* the expected flag at pixel (x, y) for a case under a reading: 1 dark, 0 lit, -1 left out */
static inline int phb_ck_expect(unsigned ck, unsigned reading, unsigned x, unsigned y) {
    const uint8_t b = phb_ck_bits[y * PHB_TW + x];
    const int ia = (b & PHB_IN_A) != 0, ib = (b & PHB_IN_B) != 0, fa = (b & PHB_FP_A) != 0, fb = (b & PHB_FP_B) != 0;
    int f;

    if (b & PHB_EDGE) return -1;
    f = sh4der_modbox_apply(0, SH4DER_MODBOX_INCLUDE, reading, ia, fa);
    if (ck == PHB_CK_ALONE) return f;
    return sh4der_modbox_apply(f, ck == PHB_CK_BOTH ? SH4DER_MODBOX_INCLUDE : SH4DER_MODBOX_EXCLUDE, reading, ib, fb);
}

/* for a case, the readings under which a pixel is dark, by its four tests (bits 0 .. 3 of phb_ck_bits): bit r of
   out[tests] set when reading r makes it dark. The read-back's comparison is then one look-up per pixel. */
static inline void phb_ck_masks(unsigned ck, uint8_t out[16]) {
    unsigned t, r;

    for (t = 0; t < 16u; t++) {
        const int ia = (t & PHB_IN_A) != 0, ib = (t & PHB_IN_B) != 0, fa = (t & PHB_FP_A) != 0, fb = (t & PHB_FP_B) != 0;

        out[t] = 0u;
        for (r = 0; r < SH4DER_MODBOX_READINGS; r++) {
            int f = sh4der_modbox_apply(0, SH4DER_MODBOX_INCLUDE, r, ia, fa);

            if (ck != PHB_CK_ALONE) f = sh4der_modbox_apply(f, ck == PHB_CK_BOTH ? SH4DER_MODBOX_INCLUDE : SH4DER_MODBOX_EXCLUDE, r, ib, fb);
            out[t] |= (uint8_t)(f << r);
        }
    }
}

/* a read-back pixel of the white floor: 1 dark (the cheap shadow's grey), 0 lit (white), -1 neither */
static inline int phb_ck_class(uint16_t px) {
    const unsigned g = (px >> 5) & 63u;

    return g >= 48u ? 0 : g >= 8u ? 1 : -1;
}

#endif /* PH_BOX_H */
