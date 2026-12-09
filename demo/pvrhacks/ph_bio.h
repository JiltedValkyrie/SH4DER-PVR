/* SH4DER-PVR demo: the PVR hacks disc's thirteenth scene (white blood cells hunting bacteria under a microscope), no
   KallistiOS in it

   demo/pvrhacks/ph_bio.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A small infection seen down a microscope, from the splinter that lets the germs in to the healed tissue. The camera
   looks straight down at a sheet of tissue through a round eyepiece; the stage drifts and stops as if moved by hand.
   Everything on screen is one of the disc's tricks:

     - the tissue (cells from the depth test, include/sh4der_cells.h): one flat cone per tissue cell into a render
       target, the depth test keeping the nearest; the fog table, read with each pixel's distance to its cell's middle,
       draws both the membranes between the cells and a nucleus in each. Each germ has a cone of its own, steeper, so
       it claims a small pink patch of infected ground with its own dark ring round it;
     - the white cells, the germs and the macrophage (metaballs, include/sh4der_blobs.h): soft blobs added up in three
       render targets and cut at a threshold: a membrane, the cell's body (the colours of the blobs, added), and the
       lobed nucleus. A germ is two blobs that pull apart when it splits; a white cell's two arms meet behind a germ and
       the threshold closes the cup by itself;
     - the alarm (light rings, include/sh4der_ripple.h): rings that run out from each colony, one fixed bump texture
       moved by one number per ring;
     - the damage (a palette burn): an 8-bit texture whose index is the distance from a colony plus noise; the palette,
       rewritten every frame, decides which texels are burnt, which glow at the edge and which are untouched;
     - the depth of focus (fog mode 2, include/sh4der_fogcurve.h): loose cells drifting above the tissue, and the mist
       of leaking fluid, are sent again with fog mode 2, which puts the fog table's value at their own depth into their
       alpha: the farther from the focal plane, the more they wash out to the tissue's mean colour. The focus is pulled
       by rewriting the table.
     - a white cell inside the vessel wall glows through it (the X-ray order of the opaque list, include/sh4der_xray.h).

   The whole story is a function of the time: the germs' births, splits and deaths, the white cells' paths, the
   macrophage's path and the camera are worked out once at load (phi_init) and read at any moment (phi_build).

   This file holds the story, the looks, the geometry in screen space, the records of the four render targets and the
   expected result of what the targets then hold. ph_s13.c draws it; test/ph_bio_test.c checks it on the host. */

#ifndef PH_BIO_H
#define PH_BIO_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_cells.h"
#include "sh4der_blobs.h"
#include "sh4der_ripple.h"
#include "sh4der_fogcurve.h"
#include "sh4der_sqsend.h"

/* ---- sizes, places and times (lengths in micrometres, times in seconds of the story) ---- */

#define PHI_TW         256u                 /* the render targets' side */
#define PHI_WIN        524.0f               /* the targets' square on screen, centred on (320, 240) */
#define PHI_TPX        (256.0f / 524.0f)    /* target pixels per screen pixel */
#define PHI_EYE_R      258.0f               /* the eyepiece's radius on screen */
#define PHI_PLAY_S     77.0f                /* the story's whole length, final card included (the host check sweeps it) */
#define PHI_LOOP_S     71.0f                /* free play loops the story without the final card */
#define PHI_ACTS       12u
#define PHI_NEVER      1.0e9f

#define PHI_NB         24u                  /* germs */
#define PHI_NF         4u                   /* of them, the founders that come in through the crack */
#define PHI_NC         3u                   /* colonies */
#define PHI_NH         4u                   /* white cells (neutrophils) */
#define PHI_HK_MAX     40u                  /* keys of a path */
#define PHI_EAT_MAX    12u
#define PHI_NRBC       14u                  /* red cells in the vessel */
#define PHI_NFLOAT     8u                   /* loose cells drifting above the focal plane */

#define PHI_G          16.0f                /* the tissue's cells: a honeycomb, PHI_G between neighbours */
#define PHI_ROW        (PHI_G * 0.8660254f) /* the honeycomb's rows */
#define PHI_CONE_R     20.0f                /* a tissue cone's radius: past the farthest pixel a tissue cell owns */
#define PHI_GERM_R     6.0f                 /* a germ's cone: steeper, so it claims a small patch */
#define PHI_GERM_CLAIM 0.5f                 /* how far a cone reaches against a tissue cone, as a share */
#define PHI_SIDES      10u                  /* sides of every cone */
#define PHI_TURN       0.2f                 /* every cone's first corner */
#define PHI_TIP        SH4DER_CELLS_TIP_W
#define PHI_RIM        SH4DER_CELLS_RIM_W   /* a tissue cone's rim */
#define PHI_SEAM_FAR   SH4DER_CELLS_FAR     /* the tissue's fog table: its far depth */
#define PHI_HAZE_FAR   128.0f               /* the screen's fog table (fog mode 2): z 1 at entry 112 */

#define PHI_THR_BODY   128u                 /* the cells' bodies */
#define PHI_THR_RIM    88u                  /* the membrane round them: the same blobs, cut lower */
#define PHI_THR_NUC    128u                 /* the nuclei's lobes */
#define PHI_STR_HUNT   175u                 /* blob strengths */
#define PHI_STR_GERM   225u
#define PHI_STR_NUC    200u
#define PHI_STR_MAC    168u
#define PHI_TINT_HUNT  0.36f                /* a blob's colour as a share of the look's: the blobs' colours add up */
#define PHI_TINT_GERM  0.72f
#define PHI_TINT_MAC   0.30f
#define PHI_GERM_L     0.95f                /* half the distance between a germ's two blobs */
#define PHI_GERM_B     2.6f                 /* a germ blob's half side */
#define PHI_TILES      8u                   /* the targets are shown in 8 x 8 tiles, only where a blob is */
#define PHI_BURN_TEX   128u                 /* the burn's 8-bit texture: its side in texels */

/* the vessel: a horizontal band, its lower wall made of lining cells whose junctions sit every PHI_WALL_LEN */
#define PHI_LOW_TOP    (-39.0f)             /* the lower wall's lumen side */
#define PHI_LOW_BOT    (-33.0f)             /* its tissue side */
#define PHI_UP_BOT     (-57.0f)             /* the upper wall's lumen side, before the vessel widens */
#define PHI_WALL_W     6.0f
#define PHI_WALL_LEN   15.0f
#define PHI_LOW_J0     2.0f                 /* a junction of the lower wall */
#define PHI_UP_J0      9.5f
#define PHI_ROLL_Y     (-43.8f)             /* a rolling white cell's middle, inside the lumen */

/* depths (1/w) on the screen: the tissue's layers at about 1, the wall nearer, the drifting things above */
#define PHI_Z_FLOOR    1.000f
#define PHI_Z_LUMEN    1.001f
#define PHI_Z_CRACK    1.002f
#define PHI_Z_BURN     1.003f
#define PHI_Z_RING     1.004f
#define PHI_Z_RBC      1.005f
#define PHI_Z_RIM      1.006f
#define PHI_Z_BODY     1.008f               /* the cells' bodies, and the ghosts that glow through the wall */
#define PHI_Z_NUC      1.010f
#define PHI_Z_FX       1.014f               /* sparks, tags, sticky spots */
#define PHI_Z_WALL     1.050f
#define PHI_Z_HAZE     1.060f               /* the sheet that washes the whole tissue out of focus */
#define PHI_Z_EYE      4.0f

/* ---- the looks: the colours of a stained slide, of fluorescence, and of phase contrast ---- */

enum {
    PHI_C_BG, PHI_C_CELL_A, PHI_C_CELL_B, PHI_C_SEAM, PHI_C_INFLAMED, PHI_C_GERM_GND,
    PHI_C_LUMEN, PHI_C_LUMEN_HOT, PHI_C_WALL, PHI_C_WALL_SEAM, PHI_C_RBC, PHI_C_RBC_MID, PHI_C_CRACK, PHI_C_CRACK_EDGE,
    PHI_C_MEMBRANE, PHI_C_CYTO, PHI_C_GERM, PHI_C_NUCLEUS, PHI_C_MACRO, PHI_C_DEAD,
    PHI_C_DAMAGE, PHI_C_EDGE, PHI_C_GLOW, PHI_C_PUS, PHI_C_RING, PHI_C_TAG, PHI_C_SPARK, PHI_C_GHOST, PHI_C_STICKY,
    PHI_C_FLOATER, PHI_C_FEVER, PHI_C_N
};
enum { PHI_LOOK_STAIN, PHI_LOOK_GLOW, PHI_LOOK_PHASE, PHI_LOOKS };

static const uint32_t phi_looks[PHI_LOOKS][PHI_C_N] = {
    {   /* a stained slide: cream tissue, purple membranes and nuclei, lilac hunters, violet germs */
        0xf2e4ccu, 0xf6e2c6u, 0xf0cfbau, 0x7b4fa0u, 0xec8a86u, 0xd9577eu,
        0xf2b9a6u, 0xe86a6au, 0xd89cc4u, 0x5c2a62u, 0xd9433fu, 0xf08a78u, 0x3a1424u, 0xb07a3au,
        0x4f2a8au, 0xd9bff2u, 0x8a24c8u, 0x3a1c96u, 0xf0a6cfu, 0x9c949eu,
        0x8c1d3cu, 0xff4a68u, 0xff8a3au, 0xc2c43cu, 0x3a50d8u, 0xffd23cu, 0xfff2a8u, 0xff3cc8u, 0xffe25au,
        0xb79ad0u, 0xb0141cu,
    },
    {   /* fluorescence: a black ground, magenta hunters, acid-green germs, blue nuclei */
        0x05040au, 0x120e1eu, 0x1a1028u, 0x2e5cffu, 0x4a0c3au, 0x0e3a12u,
        0x2a0610u, 0x5a0a1au, 0x1c2a5au, 0x060818u, 0x5a1010u, 0x7a2020u, 0x000000u, 0x3a2a10u,
        0xa0108au, 0xff38d2u, 0x8cff1eu, 0x3a6cffu, 0xff6ab0u, 0x4a3a4au,
        0x3a0618u, 0xff2a8au, 0xff40a0u, 0x5a7a10u, 0x30ff9au, 0xfff6c8u, 0xffffffu, 0x40e0ffu, 0x80ffd0u,
        0x3a2a6au, 0x6a0010u,
    },
    {   /* phase contrast: grey, dark nuclei, a bright halo round every cell */
        0x8e8e8au, 0x9e9e98u, 0x92928cu, 0x30302eu, 0x7a7a76u, 0x6a6a66u,
        0x7c7c78u, 0x6c6c68u, 0xb0b0aau, 0x262624u, 0x4e4e4cu, 0x8a8a86u, 0x1a1a1au, 0x606060u,
        0xf6f6f0u, 0x6a6a6eu, 0x3a3a3au, 0x262628u, 0x7a7a7eu, 0x9a9a98u,
        0x404040u, 0x202020u, 0x9a9a9au, 0x5a5a58u, 0xd0d0d0u, 0xffffffu, 0xffffffu, 0xffffffu, 0xffffffu,
        0x5a5a5au, 0x3a3a3au,
    },
};

/* the act each caption belongs to starts here (the last entry: the story's end) */
static const float phi_act_t[PHI_ACTS + 1u] = { 0.0f, 6.0f, 12.0f, 19.0f, 25.0f, 31.0f, 37.0f, 43.0f, 51.0f, 59.0f, 65.0f, 71.0f, 77.0f };

/* what the scene shows: the look (a share k of the way from look a to look b), what is drawn, the focus moved */
enum { PHI_VIEW_ALL, PHI_VIEW_TISSUE, PHI_VIEW_CELLS, PHI_VIEWS };
typedef struct {
    unsigned look_a, look_b;
    float look_k;
    unsigned view;                          /* PHI_VIEW_* */
    float focus;                            /* added to the story's focal depth */
    int ids;                                /* the tissue target: 0 the look; 1 every cone its own number; 2 every cone white */
} phi_dial_t;

/* ---- small helpers ---- */

static inline uint32_t phi_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float phi_rand_(uint32_t k, uint32_t salt) { return (float)(phi_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

/* 0 before a, 1 after b, smooth between */
static inline float phi_ramp_(float t, float a, float b) {
    float s;

    ph_smooth_((t - a) * sh4der_recip_pos_(b - a), &s);
    return s;
}

static inline void phi_rot_(const float d[2], float ang, float out[2]) {
    float s, c;

    sh4der_sincos_(ang, &s, &c);
    out[0] = d[0] * c - d[1] * s;
    out[1] = d[0] * s + d[1] * c;
}

static inline float phi_len_(float x, float y) { return sh4der_sqrt_(sh4der_len2_(x, y)); }

/* a colour a share k of the way from a to b, opaque */
static inline uint32_t phi_argb_(uint32_t a, uint32_t b, float k) { return 0xff000000u | ph_mix(a, b, sh4der_sat_(k)); }

/* ---- the story's things ---- */

typedef struct { float t, x, y; uint8_t stop, mode; } phi_key_t;
enum { PHI_M_CRAWL, PHI_M_ROLL, PHI_M_SQUEEZE };
typedef struct { phi_key_t k[PHI_HK_MAX]; unsigned n; } phi_path_t;

typedef struct {
    float born, home[2], ang, from[2], from_ang;
    int parent;
    unsigned colony;
    float eaten;                            /* when it is caught, or PHI_NEVER */
    int by;                                 /* the white cell that catches it, PHI_BY_MAC, or -1 */
    float ph[4];
} phi_germ_t;
#define PHI_BY_MAC 100

typedef struct { unsigned h, b; float t; } phi_eat_t;

static const float phi_colony[PHI_NC][2] = { { 58.0f, 24.0f }, { 96.0f, 40.0f }, { 30.0f, 46.0f } };
static const float phi_crack[2][2] = { { 6.0f, 2.0f }, { 130.0f, 31.0f } };
static const uint8_t phi_founder_colony[PHI_NF] = { 0u, 1u, 2u, 0u };
static const uint8_t phi_child_colony[PHI_NB - PHI_NF] = { 0, 1, 2, 0, 1, 0, 2, 1, 0, 1, 0, 2, 1, 0, 1, 2, 0, 1, 0, 2 };
static const float phi_jx[PHI_NH] = { 17.0f, 47.0f, 2.0f, 92.0f };         /* each white cell's junction in the wall */
static const float phi_ts[PHI_NH] = { 25.6f, 26.8f, 28.6f, 29.4f };        /* when it reaches it */
static const uint8_t phi_hunt_colony[PHI_NH] = { 0u, 0u, 2u, 1u };
static const float phi_eat_at[PHI_NH][3] = { { 41.5f, 45.0f, 48.5f }, { 43.0f, 46.6f, 50.0f }, { 44.2f, 47.8f, 0.0f }, { 42.4f, 49.2f, 0.0f } };
static const float phi_die_at[PHI_NH] = { PHI_NEVER, 53.0f, PHI_NEVER, 52.2f };
static const float phi_cam_k[][4] = {      /* the camera: time, middle (x, y), pixels per micrometre; row 14 and 15 are on a catch */
    { 0.0f, 63.0f, 32.0f, 5.0f },  { 5.0f, 64.0f, 33.0f, 5.2f },  { 6.5f, 62.0f, 34.0f, 5.4f },  { 11.0f, 60.0f, 34.0f, 5.6f },
    { 13.0f, 46.0f, -6.0f, 4.3f }, { 18.0f, 42.0f, -9.0f, 4.3f }, { 19.8f, -14.0f, -44.0f, 5.6f }, { 24.0f, 8.0f, -44.0f, 6.0f },
    { 25.6f, 17.0f, -38.0f, 7.4f }, { 29.6f, 18.0f, -36.0f, 7.4f }, { 32.0f, 26.0f, -16.0f, 5.2f }, { 36.0f, 44.0f, 6.0f, 5.2f },
    { 38.0f, 62.0f, 26.0f, 6.2f }, { 42.0f, 64.0f, 28.0f, 6.2f }, { 43.6f, 0.0f, 0.0f, 8.8f },  { 49.6f, 0.0f, 0.0f, 8.8f },
    { 51.5f, 82.0f, 36.0f, 4.8f }, { 57.5f, 52.0f, 36.0f, 4.8f }, { 59.5f, 56.0f, 30.0f, 5.0f }, { 64.0f, 54.0f, 28.0f, 5.0f },
    { 65.5f, 50.0f, 22.0f, 4.6f }, { 77.0f, 48.0f, 20.0f, 4.4f },
};
#define PHI_CAM_N (sizeof phi_cam_k / sizeof phi_cam_k[0])

static phi_germ_t phi_germ[PHI_NB];
static phi_path_t phi_hun[PHI_NH], phi_mac;
static float      phi_mac_eats[PHI_NH];     /* when the macrophage takes each dead white cell, or PHI_NEVER */
static phi_eat_t  phi_eat[PHI_EAT_MAX];
static unsigned   phi_neat;
static float      phi_cam[PHI_CAM_N][4];
static float      phi_rbc[PHI_NRBC][5];     /* start along the vessel, offset across it, tumble phase and speed, turn */
static float      phi_float[PHI_NFLOAT][7]; /* x, y, depth, drift x, drift y, angle, size */
static uint8_t    phi_btex[SH4DER_BLOBS_TEX * SH4DER_BLOBS_TEX], phi_lv[256];
static uint8_t    phi_burn_idx[PHI_BURN_TEX * PHI_BURN_TEX];
static uint16_t   phi_ring_tex[SH4DER_RIPPLE_TEX * SH4DER_RIPPLE_TEX];
static float      phi_seam_tbl[SH4DER_CELLS_TABLE];

/* ---- paths: keys in time, a cubic through them that stops dead at a key marked stop ---- */

static inline void phi_key_(phi_path_t *p, float t, float x, float y, int stop, unsigned mode) {
    if (p->n >= PHI_HK_MAX) return;
    p->k[p->n].t = t; p->k[p->n].x = x; p->k[p->n].y = y; p->k[p->n].stop = (uint8_t)stop; p->k[p->n].mode = (uint8_t)mode;
    p->n++;
}

static inline void phi_tangent_(const phi_path_t *p, unsigned i, float m[2]) {
    if (p->k[i].stop || i == 0u || i + 1u >= p->n) { m[0] = m[1] = 0.0f; return; }
    {
        const float inv = sh4der_recip_pos_(p->k[i + 1u].t - p->k[i - 1u].t);

        m[0] = (p->k[i + 1u].x - p->k[i - 1u].x) * inv;
        m[1] = (p->k[i + 1u].y - p->k[i - 1u].y) * inv;
    }
}

static void phi_path_at(const phi_path_t *p, float t, float out[2], unsigned *mode) {
    unsigned i = 0;
    float h, u, u2, u3, m0[2], m1[2];

    if (!p->n) { out[0] = out[1] = 0.0f; if (mode) *mode = PHI_M_CRAWL; return; }
    if (t <= p->k[0].t || p->n == 1u) { out[0] = p->k[0].x; out[1] = p->k[0].y; if (mode) *mode = p->k[0].mode; return; }
    if (t >= p->k[p->n - 1u].t) { out[0] = p->k[p->n - 1u].x; out[1] = p->k[p->n - 1u].y; if (mode) *mode = p->k[p->n - 1u].mode; return; }
    while (i + 2u < p->n && t >= p->k[i + 1u].t) i++;
    h = p->k[i + 1u].t - p->k[i].t;
    u = (t - p->k[i].t) * sh4der_recip_pos_(h);
    u2 = u * u; u3 = u2 * u;
    phi_tangent_(p, i, m0);
    phi_tangent_(p, i + 1u, m1);
    out[0] = (2.0f * u3 - 3.0f * u2 + 1.0f) * p->k[i].x + (u3 - 2.0f * u2 + u) * h * m0[0] + (-2.0f * u3 + 3.0f * u2) * p->k[i + 1u].x + (u3 - u2) * h * m1[0];
    out[1] = (2.0f * u3 - 3.0f * u2 + 1.0f) * p->k[i].y + (u3 - 2.0f * u2 + u) * h * m0[1] + (-2.0f * u3 + 3.0f * u2) * p->k[i + 1u].y + (u3 - u2) * h * m1[1];
    if (mode) *mode = p->k[i].mode;
}

/* ---- the germs ---- */

/* a germ where it would be if nothing caught it: its middle and its angle; 0 before it is born */
static int phi_germ_free_(unsigned i, float t, float p[2], float *ang) {
    const phi_germ_t *g = &phi_germ[i];
    float j[2];

    if (t < g->born) return 0;
    if (g->parent < 0) {                    /* a founder drifts in from the crack */
        const float u = phi_ramp_(t, g->born, g->born + 3.0f);

        p[0] = sh4der_lerp_(g->from[0], g->home[0], u);
        p[1] = sh4der_lerp_(g->from[1], g->home[1], u);
        *ang = sh4der_lerp_(g->from_ang, g->ang, u);
    } else {                                /* a daughter slides off its parent end to end, then drifts to its place */
        const float u1 = phi_ramp_(t, g->born, g->born + 1.1f), u2 = phi_ramp_(t, g->born + 1.1f, g->born + 3.3f);
        float s, c, q[2];

        sh4der_sincos_(g->from_ang, &s, &c);
        q[0] = g->from[0] + c * 4.4f * u1;
        q[1] = g->from[1] + s * 4.4f * u1;
        p[0] = sh4der_lerp_(q[0], g->home[0], u2);
        p[1] = sh4der_lerp_(q[1], g->home[1], u2);
        *ang = sh4der_lerp_(g->from_ang, g->ang, u2);
    }
    j[0] = 0.6f * shz_sinf(7.1f * t + g->ph[0]) + 0.4f * shz_sinf(11.3f * t + g->ph[1]);   /* the jostle of the water */
    j[1] = 0.6f * shz_sinf(6.3f * t + g->ph[2]) + 0.4f * shz_sinf(12.7f * t + g->ph[3]);
    p[0] += 0.32f * j[0];
    p[1] += 0.32f * j[1];
    *ang += 0.15f * shz_sinf(3.1f * t + g->ph[0]);
    return 1;
}

static void phi_mac_at_(float t, float p[2]) { phi_path_at(&phi_mac, t, p, NULL); }

/* a germ at time t: its middle, its angle and how much of it is left (1 alive, falling to 0 as it is digested); 0 when
   it is not there */
static int phi_germ_at(unsigned i, float t, float p[2], float *ang, float *left) {
    const phi_germ_t *g = &phi_germ[i];
    float pe[2], ce[2], c[2], w;

    *left = 1.0f;
    if (t < g->eaten) return phi_germ_free_(i, t, p, ang);
    if (!phi_germ_free_(i, g->eaten, pe, ang)) return 0;
    if (g->by == PHI_BY_MAC) { phi_mac_at_(g->eaten, ce); phi_mac_at_(t, c); }
    else { phi_path_at(&phi_hun[g->by], g->eaten, ce, NULL); phi_path_at(&phi_hun[g->by], t, c, NULL); }
    w = phi_ramp_(t, g->eaten, g->eaten + 1.2f);
    w = sh4der_lerp_(1.0f, g->by == PHI_BY_MAC ? 0.5f : 0.3f, w);   /* drawn in toward the middle */
    p[0] = c[0] + (pe[0] - ce[0]) * w;
    p[1] = c[1] + (pe[1] - ce[1]) * w;
    *left = g->by == PHI_BY_MAC ? 1.0f - phi_ramp_(t, g->eaten + 0.3f, g->eaten + 2.8f) : 1.0f - phi_ramp_(t, g->eaten + 0.8f, g->eaten + 4.0f);
    return *left > 0.0f;
}

/* ---- the white cells ---- */

typedef struct { float p[2], d[2], e, dead, gone, mac[2]; unsigned mode; } phi_hstate_t;

static void phi_hunter_at(unsigned h, float t, phi_hstate_t *s) {
    const phi_path_t *p = &phi_hun[h];
    float a[2], b[2], dx, dy, n;
    static const float span[3] = { 0.35f, 1.2f, 3.0f };
    unsigned k;

    phi_path_at(p, t, s->p, &s->mode);
    s->d[0] = 0.0f; s->d[1] = 1.0f;
    for (k = 0; k < 3u; k++) {              /* the way it faces: where its path goes, looked at over a wider span when it rests */
        phi_path_at(p, t - span[k], a, NULL);
        phi_path_at(p, t + span[k], b, NULL);
        dx = b[0] - a[0]; dy = b[1] - a[1];
        n = sh4der_len2_(dx, dy);
        if (n > 0.04f) { n = shz_inv_sqrtf(n); s->d[0] = dx * n; s->d[1] = dy * n; break; }
    }
    phi_path_at(p, t - 0.12f, a, NULL);
    phi_path_at(p, t + 0.12f, b, NULL);
    s->e = sh4der_sat_(phi_len_(b[0] - a[0], b[1] - a[1]) * (1.0f / (0.24f * 9.0f)));
    s->dead = phi_ramp_(t, phi_die_at[h], phi_die_at[h] + 1.6f);
    s->gone = phi_ramp_(t, phi_mac_eats[h], phi_mac_eats[h] + 2.6f);
    phi_mac_at_(t, s->mac);
}

/* ---- set up: the germs' family tree and places, the white cells' and the macrophage's paths, the camera ---- */

static void phi_build_germs_(void) {
    unsigned i, j, per[PHI_NC] = { 0u, 0u, 0u }, splits[PHI_NB];

    memset(splits, 0, sizeof splits);
    for (i = 0; i < PHI_NB; i++) {
        phi_germ_t *g = &phi_germ[i];
        const unsigned col = i < PHI_NF ? phi_founder_colony[i] : phi_child_colony[i - PHI_NF];
        const float k = (float)per[col], r = 4.3f * sh4der_sqrt_(k + 0.5f), a = 2.39996f * k + 1.3f * (float)col;
        float s, co;

        per[col]++;
        sh4der_sincos_(a, &s, &co);
        g->colony = col;
        g->home[0] = phi_colony[col][0] + r * co;
        g->home[1] = phi_colony[col][1] + r * s;
        g->ang = 6.2831853f * phi_rand_(i, 51u);
        g->eaten = PHI_NEVER;
        g->by = -1;
        for (j = 0; j < 4u; j++) g->ph[j] = 6.2831853f * phi_rand_(i * 4u + j, 52u);
        if (i < PHI_NF) {                   /* the founders: from the crack's nearest point, in turn */
            const float ex = phi_crack[1][0] - phi_crack[0][0], ey = phi_crack[1][1] - phi_crack[0][1];
            const float u = sh4der_clamp_(((g->home[0] - phi_crack[0][0]) * ex + (g->home[1] - phi_crack[0][1]) * ey) *
                                          sh4der_recip_pos_(ex * ex + ey * ey), 0.05f, 0.95f);

            g->parent = -1;
            g->born = 1.0f + 0.9f * (float)i;
            g->from[0] = phi_crack[0][0] + u * ex;
            g->from[1] = phi_crack[0][1] + u * ey;
            g->from_ang = shz_atan2f(ey, ex);
        } else {                            /* a daughter of the oldest settled germ of its colony that has split least */
            const float t = 6.2f + 0.42f * (float)(i - PHI_NF);
            int best = -1;

            for (j = 0; j < i; j++) {
                if (phi_germ[j].colony != col || phi_germ[j].born + 3.3f > t) continue;
                if (best < 0 || splits[j] < splits[best]) best = (int)j;
            }
            if (best < 0) for (j = 0; j < i; j++) if (phi_germ[j].colony == col) { best = (int)j; break; }
            if (best < 0) best = 0;
            splits[best]++;
            g->parent = best;
            g->born = t;
            (void)phi_germ_free_((unsigned)best, t, g->from, &g->from_ang);
        }
    }
}

/* the white cells: rolling in the vessel, squeezing out through their junction, then crawling to each germ they catch */
static void phi_build_hunters_(void) {
    float pos[PHI_NH][2], prev_t[PHI_NH];
    unsigned order[PHI_NH * 3u][2], n = 0, i, j, h;

    phi_neat = 0u;
    for (h = 0; h < PHI_NH; h++) {
        phi_path_t *p = &phi_hun[h];
        const float jx = phi_jx[h], ts = phi_ts[h];

        p->n = 0u;
        phi_key_(p, 0.0f, jx - 150.0f, PHI_ROLL_Y, 1, PHI_M_ROLL);
        phi_key_(p, ts - 12.0f, jx - 140.0f, PHI_ROLL_Y, 0, PHI_M_ROLL);
        phi_key_(p, ts - 8.3f, jx - 92.0f, PHI_ROLL_Y, 0, PHI_M_ROLL);
        phi_key_(p, ts - 5.8f, jx - 62.0f, PHI_ROLL_Y, 0, PHI_M_ROLL);
        phi_key_(p, ts - 4.9f, jx - 60.0f, PHI_ROLL_Y, 1, PHI_M_ROLL);      /* caught on a sticky spot */
        phi_key_(p, ts - 3.4f, jx - 38.0f, PHI_ROLL_Y, 0, PHI_M_ROLL);
        phi_key_(p, ts - 2.6f, jx - 36.0f, PHI_ROLL_Y, 1, PHI_M_ROLL);
        phi_key_(p, ts - 1.0f, jx - 9.0f, PHI_ROLL_Y, 0, PHI_M_ROLL);
        phi_key_(p, ts, jx, -42.0f, 1, PHI_M_SQUEEZE);                      /* locked on, flattening against the wall */
        phi_key_(p, ts + 1.4f, jx, -36.0f, 0, PHI_M_SQUEEZE);              /* inside the junction */
        phi_key_(p, ts + 2.8f, jx + 0.5f, -27.5f, 1, PHI_M_CRAWL);         /* out on the tissue side */
        pos[h][0] = jx + 0.5f; pos[h][1] = -27.5f;
        prev_t[h] = ts + 2.8f;
        for (j = 0; j < 3u; j++) if (phi_eat_at[h][j] > 0.0f) { order[n][0] = h; order[n][1] = j; n++; }
    }
    for (i = 1; i < n; i++)                 /* the catches in time order, so each white cell picks from what is left */
        for (j = i; j > 0u && phi_eat_at[order[j][0]][order[j][1]] < phi_eat_at[order[j - 1u][0]][order[j - 1u][1]]; j--) {
            const unsigned a = order[j][0], b = order[j][1];

            order[j][0] = order[j - 1u][0]; order[j][1] = order[j - 1u][1];
            order[j - 1u][0] = a; order[j - 1u][1] = b;
        }
    for (i = 0; i < n && phi_neat < PHI_EAT_MAX; i++) {
        const unsigned hh = order[i][0];
        const float te = phi_eat_at[hh][order[i][1]];
        phi_path_t *p = &phi_hun[hh];
        int best = -1;
        float bd = 1e9f, dir[2], a[2], inv, lat;

        for (j = 0; j < PHI_NB; j++) {      /* the nearest germ of its colony not yet taken (any colony when none is left) */
            const phi_germ_t *g = &phi_germ[j];
            float d;

            if (g->by >= 0 || g->born + 3.6f > te) continue;
            d = sh4der_len2_(g->home[0] - pos[hh][0], g->home[1] - pos[hh][1]) + (g->colony == phi_hunt_colony[hh] ? 0.0f : 1e6f);
            if (d < bd) { bd = d; best = (int)j; }
        }
        if (best < 0) continue;
        phi_germ[best].eaten = te;
        phi_germ[best].by = (int)hh;
        phi_eat[phi_neat].h = hh; phi_eat[phi_neat].b = (unsigned)best; phi_eat[phi_neat].t = te;
        phi_neat++;
        dir[0] = phi_germ[best].home[0] - pos[hh][0];
        dir[1] = phi_germ[best].home[1] - pos[hh][1];
        inv = shz_inv_sqrtf(sh4der_len2_(dir[0], dir[1]) + 1e-6f);
        dir[0] *= inv; dir[1] *= inv;
        a[0] = phi_germ[best].home[0] - dir[0] * 5.2f;
        a[1] = phi_germ[best].home[1] - dir[1] * 5.2f;
        if (te - 0.9f - prev_t[hh] > 3.0f) {    /* a long way: a bend on the way, so it weaves as it follows the trail */
            lat = (hh & 1u) ? 7.0f : -7.0f;
            phi_key_(p, prev_t[hh] + 0.5f * (te - 0.9f - prev_t[hh]), 0.5f * (pos[hh][0] + a[0] - 2.0f * dir[0]) - dir[1] * lat,
                     0.5f * (pos[hh][1] + a[1] - 2.0f * dir[1]) + dir[0] * lat, 0, PHI_M_CRAWL);
        }
        phi_key_(p, te - 0.9f, a[0] - 1.6f * dir[0], a[1] - 1.6f * dir[1], 0, PHI_M_CRAWL);
        phi_key_(p, te, a[0], a[1], 1, PHI_M_CRAWL);
        phi_key_(p, te + 1.0f, a[0], a[1], 1, PHI_M_CRAWL);
        pos[hh][0] = a[0]; pos[hh][1] = a[1];
        prev_t[hh] = te + 1.0f;
    }
    for (h = 0; h < PHI_NH; h++) {          /* the survivors rest, then crawl off; the dead stay */
        phi_path_t *p = &phi_hun[h];

        if (phi_die_at[h] < PHI_NEVER) { phi_key_(p, 90.0f, pos[h][0], pos[h][1], 1, PHI_M_CRAWL); continue; }
        phi_key_(p, 64.0f, pos[h][0], pos[h][1], 1, PHI_M_CRAWL);
        phi_key_(p, 70.0f, pos[h][0] - 14.0f, pos[h][1] - 26.0f, 0, PHI_M_CRAWL);
        phi_key_(p, 78.0f, pos[h][0] - 28.0f, pos[h][1] - 52.0f, 0, PHI_M_CRAWL);
    }
}

/* the macrophage: in from the right, through the colonies, to each dead white cell, and away; it takes every germ it
   passes over */
static void phi_build_mac_(void) {
    float rest[PHI_NH][2], p[2], q[2], ang;
    unsigned h, i;
    float t;

    for (h = 0; h < PHI_NH; h++) { phi_path_at(&phi_hun[h], 60.0f, rest[h], NULL); phi_mac_eats[h] = PHI_NEVER; }
    phi_mac.n = 0u;
    phi_key_(&phi_mac, 0.0f, 170.0f, 52.0f, 1, PHI_M_CRAWL);
    phi_key_(&phi_mac, 47.5f, 150.0f, 52.0f, 0, PHI_M_CRAWL);
    phi_key_(&phi_mac, 52.0f, phi_colony[1][0], phi_colony[1][1], 0, PHI_M_CRAWL);
    phi_key_(&phi_mac, 53.6f, rest[3][0] + 2.0f, rest[3][1] + 2.0f, 1, PHI_M_CRAWL);
    phi_key_(&phi_mac, 56.5f, phi_colony[0][0] + 3.0f, phi_colony[0][1] + 3.0f, 0, PHI_M_CRAWL);
    phi_key_(&phi_mac, 59.0f, phi_colony[2][0], phi_colony[2][1], 0, PHI_M_CRAWL);
    phi_key_(&phi_mac, 63.5f, rest[1][0] + 2.0f, rest[1][1] + 2.0f, 1, PHI_M_CRAWL);
    phi_key_(&phi_mac, 71.0f, 0.0f, 110.0f, 0, PHI_M_CRAWL);
    phi_mac_eats[3] = 53.6f;
    phi_mac_eats[1] = 63.5f;
    for (i = 0; i < PHI_NB; i++) {          /* a germ is taken the first time the macrophage's middle comes near it */
        if (phi_germ[i].by >= 0) continue;
        for (t = 50.0f; t < 71.0f; t += 0.05f) {
            if (!phi_germ_free_(i, t, q, &ang)) continue;
            phi_mac_at_(t, p);
            if (sh4der_len2_(p[0] - q[0], p[1] - q[1]) < 11.0f * 11.0f) { phi_germ[i].eaten = t; phi_germ[i].by = PHI_BY_MAC; break; }
        }
    }
}

static void phi_build_camera_(void) {
    unsigned i;
    int e2 = -1;

    for (i = 0; i < phi_neat; i++) if (phi_eat[i].h == 0u && (e2 < 0 || phi_eat[i].t < 46.0f)) e2 = (int)i;
    for (i = 0; i < PHI_CAM_N; i++) {
        phi_cam[i][0] = phi_cam_k[i][0]; phi_cam[i][1] = phi_cam_k[i][1]; phi_cam[i][2] = phi_cam_k[i][2]; phi_cam[i][3] = phi_cam_k[i][3];
    }
    for (i = 14u; i < 16u; i++) {           /* the close-up: on the first white cell's second catch */
        const phi_germ_t *g = e2 >= 0 ? &phi_germ[phi_eat[e2].b] : &phi_germ[0];

        phi_cam[i][1] = g->home[0] + (i == 15u ? 2.0f : 0.0f);
        phi_cam[i][2] = g->home[1] + (i == 15u ? 1.5f : 0.0f) - 2.0f;
    }
}

/* the tissue's fog table: dark where a pixel is far from every cell's middle (the membranes) and where it is very near
   one (the nucleus) */
static void phi_seam_table(float tbl[SH4DER_CELLS_TABLE]) {
    unsigned k;

    sh4der_cells_fog_table(tbl, PHI_SEAM_FAR, PHI_TIP, PHI_RIM, 0.375f, 0.425f, 0u);
    for (k = 0; k < SH4DER_CELLS_TABLE; k++) {
        const float x = (float)(1u << (k >> 4)) * (float)(16u + (k & 15u)) * (1.0f / 16.0f);
        const float d = (PHI_TIP - x * (1.0f / PHI_SEAM_FAR)) * (1.0f / (PHI_TIP - PHI_RIM));
        float nuc;

        if (d < 0.0f) continue;
        ph_smooth_((0.15f - d) * (1.0f / 0.08f), &nuc);
        tbl[k] = shz_fmaxf(tbl[k], 0.9f * nuc);
    }
}

/* the screen's fog table: clear at the focal depth zf, washing out to `most` away from it (fog mode 2 reads it) */
static void phi_haze_table(float tbl[SH4DER_CELLS_TABLE], float zf, float most) {
    unsigned k;

    for (k = 0; k < SH4DER_CELLS_TABLE; k++) {
        const float x = (float)(1u << (k >> 4)) * (float)(16u + (k & 15u)) * (1.0f / 16.0f), z = x * (1.0f / PHI_HAZE_FAR);
        float f;

        ph_smooth_((sh4der_abs_(z - zf) - 0.07f) * (1.0f / 0.3f), &f);
        tbl[k] = most * f;
    }
}

/* value noise in 0 .. 1 on a lattice of `cell` texels, wrapping every PHI_BURN_TEX */
static float phi_noise_(float x, float y, float cell, uint32_t salt) {
    const float inv = sh4der_recip_pos_(cell), gx = x * inv, gy = y * inv, fx = gx - sh4der_floor_(gx), fy = gy - sh4der_floor_(gy);
    const unsigned n = (unsigned)((float)PHI_BURN_TEX * inv + 0.5f), ix = (unsigned)sh4der_floor_(gx) % n, iy = (unsigned)sh4der_floor_(gy) % n;
    float sx, sy;

    ph_smooth_(fx, &sx);
    ph_smooth_(fy, &sy);
    return sh4der_lerp_(sh4der_lerp_(phi_rand_(iy * n + ix, salt), phi_rand_(iy * n + (ix + 1u) % n, salt), sx),
                        sh4der_lerp_(phi_rand_(((iy + 1u) % n) * n + ix, salt), phi_rand_(((iy + 1u) % n) * n + (ix + 1u) % n, salt), sx), sy);
}

static int phi_init(void) {
    unsigned i, x, y;

    ph_strip_init();
    sh4der_blobs_texels(phi_btex, SH4DER_BLOBS_TEX);
    for (i = 0; i < 256u; i++) phi_lv[i] = sh4der_blobs_curve(i, SH4DER_BLOBS_SMOOTH);
    sh4der_ripple_texels(phi_ring_tex, SH4DER_RIPPLE_TEX, SH4DER_RIPPLE_CIRCLES, SH4DER_RIPPLE_WAVE);
    phi_seam_table(phi_seam_tbl);
    for (y = 0; y < PHI_BURN_TEX; y++)       /* the burn's index: when a texel burns, its distance out plus ragged noise */
        for (x = 0; x < PHI_BURN_TEX; x++) {
            const float half = 2.0f / (float)PHI_BURN_TEX;
            const float dx = ((float)x + 0.5f) * half - 1.0f, dy = ((float)y + 0.5f) * half - 1.0f;
            const float n = 0.65f * phi_noise_((float)x, (float)y, 16.0f, 61u) + 0.35f * phi_noise_((float)x, (float)y, 4.0f, 62u);
            const float v = phi_len_(dx, dy) * 230.0f + (n - 0.5f) * 90.0f;

            phi_burn_idx[y * PHI_BURN_TEX + x] = (uint8_t)sh4der_clamp_(v, 1.0f, 255.0f);
        }
    for (i = 0; i < PHI_NRBC; i++) {
        phi_rbc[i][0] = (float)i * (240.0f / (float)PHI_NRBC) + 6.0f * phi_rand_(i, 71u);
        phi_rbc[i][1] = (phi_rand_(i, 72u) - 0.5f) * 7.0f;
        phi_rbc[i][2] = 6.2831853f * phi_rand_(i, 73u);
        phi_rbc[i][3] = 1.6f + 2.2f * phi_rand_(i, 74u);
        phi_rbc[i][4] = (phi_rand_(i, 75u) - 0.5f) * 1.2f;
    }
    for (i = 0; i < PHI_NFLOAT; i++) {
        phi_float[i][0] = -60.0f + 200.0f * phi_rand_(i, 81u);
        phi_float[i][1] = -80.0f + 160.0f * phi_rand_(i, 82u);
        phi_float[i][2] = 1.16f + 0.42f * phi_rand_(i, 83u);
        phi_float[i][3] = 0.5f + 1.2f * phi_rand_(i, 84u);
        phi_float[i][4] = (phi_rand_(i, 85u) - 0.5f) * 1.0f;
        phi_float[i][5] = 3.14159265f * phi_rand_(i, 86u);
        phi_float[i][6] = 0.7f + 0.6f * phi_rand_(i, 87u);
    }
    phi_build_germs_();
    phi_build_hunters_();
    phi_build_mac_();
    phi_build_camera_();
    return phi_neat >= 8u;
}

/* ---- the frame ---- */

#define PHI_SITE_MAX   220u
#define PHI_CV_MAX     (PHI_SITE_MAX * PHI_SIDES * 3u)
#define PHI_BODY_MAX   96u
#define PHI_NUC_MAX    24u
#define PHI_V_MAX      6144u
#define PHI_POLY_MAX   1600u
#define PHI_DISC_MAX   6u

enum {                                      /* the screen's passes, in the order the frame sends them */
    PHI_P_FLOOR, PHI_P_OP, PHI_P_GHOST, PHI_P_EYE,                       /* opaque */
    PHI_P_BURN, PHI_P_GLOW, PHI_P_RIM, PHI_P_BODY, PHI_P_NUC, PHI_P_ADD, PHI_P_BLEND, PHI_P_HAZE,   /* translucent */
    PHI_P_N
};

typedef struct { float x, y, rim, r; unsigned id; uint32_t rgb; } phi_site_t;

static struct {
    float t, cx, cy, k, zf, haze_most, burn, pus, rings, fever, eye_r, hot;
    uint32_t haze_rgb;                      /* what is out of focus fades to: the tissue's mean colour */
    unsigned act;
    uint32_t c[PHI_C_N];
    uint32_t pal[2][256];                   /* the burn's palette banks: the damage, and the glow at its edge */
    float haze_tbl[SH4DER_CELLS_TABLE];
} phi_f;

static phi_site_t phi_site[PHI_SITE_MAX];
static unsigned   phi_nsite;
static sh4der_sqsend_rec_t phi_cone[PHI_CV_MAX] __attribute__((aligned(32)));
static ph_poly_t  phi_cpoly[PHI_CV_MAX / 3u];
static unsigned   phi_ncone, phi_ncpoly;
static sh4der_blobs_t phi_body[PHI_BODY_MAX], phi_nuc[PHI_NUC_MAX];
static unsigned   phi_nbody, phi_nnuc;
static sh4der_sqsend_rec_t phi_brec[PHI_BODY_MAX * 4u] __attribute__((aligned(32))), phi_nrec[PHI_NUC_MAX * 4u] __attribute__((aligned(32)));
static ph_poly_t  phi_bpoly[PHI_BODY_MAX], phi_nupoly[PHI_NUC_MAX];
static uint8_t    phi_mask[2][PHI_TILES * PHI_TILES];   /* the tiles a body or a nucleus touches */
static sh4der_sqsend_rec_t phi_v[PHI_V_MAX] __attribute__((aligned(32)));
static ph_poly_t  phi_poly[PHI_POLY_MAX];
static unsigned   phi_npoly, phi_nv, phi_full;
static sh4der_sqsend_rec_t phi_rs[PHI_DISC_MAX * SH4DER_RIPPLE_VERTS] __attribute__((aligned(32)));
static sh4der_sqsend_rec_t phi_rv[PHI_DISC_MAX * SH4DER_RIPPLE_CELLS * 4u] __attribute__((aligned(32)));
static ph_poly_t  phi_rpoly[PHI_DISC_MAX * SH4DER_RIPPLE_CELLS];
static unsigned   phi_ndisc, phi_nrpoly;

static inline unsigned phi_act_of(float t) {
    unsigned a = 0;

    while (a + 1u < PHI_ACTS && t >= phi_act_t[a + 1u]) a++;
    return a;
}

static inline float phi_sx_(float x) { return 320.0f + (x - phi_f.cx) * phi_f.k; }
static inline float phi_sy_(float y) { return 240.0f + (y - phi_f.cy) * phi_f.k; }
static inline float phi_tx_(float s) { return (s - (320.0f - 0.5f * PHI_WIN)) * PHI_TPX; }
static inline float phi_ty_(float s) { return (s - (240.0f - 0.5f * PHI_WIN)) * PHI_TPX; }

static inline sh4der_sqsend_rec_t *phi_add_(unsigned pass, unsigned n, float z) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phi_npoly >= PHI_POLY_MAX || phi_nv + n > PHI_V_MAX) { phi_full++; return NULL; }
    phi_poly[phi_npoly].off = (uint16_t)phi_nv; phi_poly[phi_npoly].n = (uint8_t)n; phi_poly[phi_npoly].pass = (uint8_t)pass;
    phi_npoly++;
    v = &phi_v[phi_nv];
    phi_nv += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].z = z; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

/* is a shape round (sx, sy) of radius r anywhere in the eyepiece? */
static inline int phi_seen_(float sx, float sy, float r) {
    return sx + r > 320.0f - PHI_EYE_R && sx - r < 320.0f + PHI_EYE_R && sy + r > -4.0f && sy - r < 484.0f &&
           sh4der_len2_(sx - 320.0f, sy - 240.0f) < (PHI_EYE_R + r) * (PHI_EYE_R + r);
}

/* an n-gon round a screen point, radius rx along angle `rot` and ry across it */
static void phi_ngon_(unsigned pass, unsigned n, float sx, float sy, float rx, float ry, float rot, float z, uint32_t argb) {
    sh4der_sqsend_rec_t *v;
    float cs, sn, step;
    unsigned i;

    if (!phi_seen_(sx, sy, shz_fmaxf(rx, ry))) return;
    v = phi_add_(pass, n, z);
    if (!v) return;
    sh4der_sincos_(rot, &sn, &cs);
    step = 6.2831853f * sh4der_recip_pos_((float)n);
    for (i = 0; i < n; i++) {
        float s, c;

        sh4der_sincos_(step * (float)i, &s, &c);
        v[i].x = sx + rx * c * cs - ry * s * sn;
        v[i].y = sy + rx * c * sn + ry * s * cs;
        v[i].argb = argb;
    }
}

/* a thin bar on screen from a to b, w wide */
static void phi_bar_(unsigned pass, float ax, float ay, float bx, float by, float w, float z, uint32_t ca, uint32_t cb) {
    const float dx = bx - ax, dy = by - ay, inv = shz_inv_sqrtf(sh4der_len2_(dx, dy) + 1e-6f), nx = -dy * inv * 0.5f * w, ny = dx * inv * 0.5f * w;
    sh4der_sqsend_rec_t *v;

    if (!phi_seen_(0.5f * (ax + bx), 0.5f * (ay + by), 0.5f * phi_len_(dx, dy) + w)) return;
    v = phi_add_(pass, 4u, z);
    if (!v) return;
    v[0].x = ax + nx; v[0].y = ay + ny; v[0].argb = ca;
    v[1].x = bx + nx; v[1].y = by + ny; v[1].argb = cb;
    v[2].x = bx - nx; v[2].y = by - ny; v[2].argb = cb;
    v[3].x = ax - nx; v[3].y = ay - ny; v[3].argb = ca;
}

/* ---- the story's dials at time t ---- */

static void phi_camera_(float t, const phi_dial_t *d) {
    unsigned i = 0;
    float u, hx, hy;

    while (i + 2u < PHI_CAM_N && t >= phi_cam[i + 1u][0]) i++;
    u = phi_ramp_(t, phi_cam[i][0], phi_cam[i + 1u][0]);
    phi_f.cx = sh4der_lerp_(phi_cam[i][1], phi_cam[i + 1u][1], u);
    phi_f.cy = sh4der_lerp_(phi_cam[i][2], phi_cam[i + 1u][2], u);
    phi_f.k = sh4der_lerp_(phi_cam[i][3], phi_cam[i + 1u][3], u);
    hx = 0.30f * shz_sinf(0.53f * t) + 0.18f * shz_sinf(1.31f * t + 1.0f);   /* a hand on the stage */
    hy = 0.26f * shz_sinf(0.47f * t + 2.0f) + 0.16f * shz_sinf(1.13f * t);
    phi_f.cx += hx; phi_f.cy += hy;
    {                                       /* one small shake when the first white cell breaks through the wall */
        const float a = t - (phi_ts[0] + 1.4f);

        if (a > 0.0f && a < 0.7f) phi_f.cy += 1.1f * sh4der_exp_(-6.0f * a) * shz_sinf(38.0f * a);
    }
    phi_f.fever = phi_ramp_(t, 59.0f, 60.5f) * (1.0f - phi_ramp_(t, 64.5f, 66.5f));
    phi_f.cx += 1.4f * phi_f.fever * shz_sinf(3.77f * t);
    phi_f.cy += 0.9f * phi_f.fever * shz_sinf(2.83f * t + 1.0f);
    phi_f.zf = 1.0f + 0.48f * (1.0f - phi_ramp_(t, 0.6f, 4.2f)) + 0.5f * phi_ramp_(t, 71.5f, 75.5f) + d->focus;
    phi_f.eye_r = PHI_EYE_R - 44.0f * phi_ramp_(t, 72.0f, 76.5f);
}

static void phi_story_(float t, const phi_dial_t *d) {
    unsigned i;

    phi_f.t = t;
    phi_f.act = phi_act_of(t);
    for (i = 0; i < PHI_C_N; i++)
        phi_f.c[i] = ph_mix(phi_looks[d->look_a % PHI_LOOKS][i], phi_looks[d->look_b % PHI_LOOKS][i], d->look_k);
    phi_f.burn = (0.48f * phi_ramp_(t, 7.0f, 14.0f) + 0.14f * phi_ramp_(t, 15.0f, 23.0f) + 0.08f * phi_ramp_(t, 40.0f, 50.0f)) * (1.0f - phi_ramp_(t, 61.0f, 71.0f));
    phi_f.pus = phi_ramp_(t, 58.5f, 60.5f) * (1.0f - phi_ramp_(t, 66.0f, 70.0f));
    phi_f.rings = phi_ramp_(t, 12.0f, 13.5f) * (1.0f - phi_ramp_(t, 51.0f, 57.0f));
    phi_f.hot = phi_ramp_(t, 12.5f, 14.5f) * (1.0f - phi_ramp_(t, 30.0f, 36.0f));
    phi_f.haze_most = 0.86f;
    phi_f.haze_rgb = ph_mix(ph_mix(phi_f.c[PHI_C_CELL_A], phi_f.c[PHI_C_INFLAMED], 0.3f * phi_ramp_(t, 6.0f, 16.0f) * (1.0f - phi_ramp_(t, 63.0f, 71.0f))), phi_f.c[PHI_C_SEAM], 0.32f);
    phi_camera_(t, d);
}

/* ---- the tissue's cones ---- */

static inline uint32_t phi_id_rgb_(unsigned id) {
    return ((((id & 31u) << 3) | 4u) << 16) | (((((id >> 5) & 63u) << 2) | 2u) << 8) | 0x40u;
}

/* how red the tissue is at (x, y) */
static float phi_inflamed_(float x, float y, float t) {
    const float lvl = phi_ramp_(t, 6.0f, 16.0f) * (1.0f - phi_ramp_(t, 63.0f, 71.0f));
    const float s = 18.0f + 12.0f * phi_ramp_(t, 6.0f, 22.0f), k = -0.5f * sh4der_recip_pos_(s * s);
    float f = 0.0f;
    unsigned c;

    if (lvl <= 0.0f) return 0.0f;
    for (c = 0; c < PHI_NC; c++) f += sh4der_exp_(k * sh4der_len2_(x - phi_colony[c][0], y - phi_colony[c][1]));
    return 0.85f * lvl * sh4der_sat_(f);
}

static void phi_site_(float x, float y, float r_um, float claim, uint32_t rgb) {
    phi_site_t *s;
    const float sx = phi_sx_(x), sy = phi_sy_(y), r = r_um * phi_f.k * PHI_TPX;

    if (phi_nsite >= PHI_SITE_MAX) { phi_full++; return; }
    s = &phi_site[phi_nsite];
    s->x = phi_tx_(sx); s->y = phi_ty_(sy); s->r = r;
    if (s->x + r < 0.0f || s->y + r < 0.0f || s->x - r > (float)PHI_TW || s->y - r > (float)PHI_TW) return;
    /* a claim of c against a tissue cone means a slope of the tissue's over c, so the rim at this radius */
    s->rim = PHI_TIP - (PHI_TIP - PHI_RIM) * (r_um * (1.0f / PHI_CONE_R)) * sh4der_recip_pos_(claim);
    s->id = phi_nsite;
    s->rgb = rgb;
    phi_nsite++;
}

static void phi_build_sites_(float t, const phi_dial_t *d) {
    const float half = 0.5f * PHI_WIN / phi_f.k + PHI_CONE_R;
    const int gx0 = (int)sh4der_floor_((phi_f.cx - half) * (1.0f / PHI_G)), gx1 = (int)sh4der_floor_((phi_f.cx + half) * (1.0f / PHI_G));
    const int gy0 = (int)sh4der_floor_((phi_f.cy - half) * (1.0f / PHI_ROW)), gy1 = (int)sh4der_floor_((phi_f.cy + half) * (1.0f / PHI_ROW));
    float p[2], ang, left;
    int gx, gy;
    unsigned i;

    phi_nsite = 0u;
    for (gy = gy0; gy <= gy1; gy++)
        for (gx = gx0; gx <= gx1; gx++) {
            const uint32_t key = (uint32_t)(gx + 4096) * 8191u + (uint32_t)(gy + 4096);
            const float x = ((float)gx + 0.5f * (float)(gy & 1) + 0.16f * (phi_rand_(key, 91u) - 0.5f)) * PHI_G + 0.3f * shz_sinf(0.7f * t + 6.0f * phi_rand_(key, 93u));
            const float y = ((float)gy + 0.16f * (phi_rand_(key, 92u) - 0.5f)) * PHI_ROW + 0.3f * shz_sinf(0.6f * t + 6.0f * phi_rand_(key, 94u));
            const uint32_t base = ph_mix(phi_f.c[PHI_C_CELL_A], phi_f.c[PHI_C_CELL_B], phi_rand_(key, 95u));

            phi_site_(x, y, PHI_CONE_R, 1.0f, ph_mix(base, phi_f.c[PHI_C_INFLAMED], phi_inflamed_(x, y, t)));
        }
    for (i = 0; i < PHI_NB; i++)            /* each germ claims a patch of infected ground */
        if (phi_germ_at(i, t, p, &ang, &left) && left > 0.5f) phi_site_(p[0], p[1], PHI_GERM_R, PHI_GERM_CLAIM, phi_f.c[PHI_C_GERM_GND]);
    phi_ncone = 0u;
    for (i = 0; i < phi_nsite; i++) {
        const phi_site_t *s = &phi_site[i];
        const uint32_t c = d->ids == 1 ? phi_id_rgb_(s->id) : d->ids == 2 ? 0xffffffu : s->rgb;

        phi_ncone += sh4der_cells_cone(&phi_cone[phi_ncone], s->x, s->y, s->r, PHI_SIDES, PHI_TURN, PHI_TIP, s->rim, 0xff000000u | c);
    }
    for (phi_ncpoly = 0; 3u * phi_ncpoly < phi_ncone; phi_ncpoly++) {
        phi_cpoly[phi_ncpoly].off = (uint16_t)(3u * phi_ncpoly);
        phi_cpoly[phi_ncpoly].n = 3u;
        phi_cpoly[phi_ncpoly].pass = 0u;
    }
}

/* ---- the blobs: white cells, germs, the macrophage, the nuclei ---- */

static void phi_blob_(int nuc, float x, float y, float r_um, float strength, uint32_t rgb) {
    sh4der_blobs_t *b;
    const float k = phi_f.k * PHI_TPX;

    if (strength < 1.0f) return;
    if (nuc ? phi_nnuc >= PHI_NUC_MAX : phi_nbody >= PHI_BODY_MAX) { phi_full++; return; }
    b = nuc ? &phi_nuc[phi_nnuc] : &phi_body[phi_nbody];
    b->x = phi_tx_(phi_sx_(x)); b->y = phi_ty_(phi_sy_(y)); b->r = r_um * k;
    if (b->x + b->r < 0.0f || b->y + b->r < 0.0f || b->x - b->r > (float)PHI_TW || b->y - b->r > (float)PHI_TW) return;
    b->argb = ((uint32_t)(sh4der_clamp_(strength, 0.0f, 255.0f) + 0.5f) << 24) | (rgb & 0xffffffu);
    if (nuc) phi_nnuc++; else phi_nbody++;
}

/* one white cell's six blobs and four nucleus lobes; ghost: its outline for the X-ray pass, as (x, y, r) in micrometres */
static unsigned phi_hunter_blobs_(unsigned h, float t, float ghost[6][3]) {
    phi_hstate_t s;
    float b[6][3], n[4][2], q[2];
    const float ph = 1.7f * (float)h;
    uint32_t col;
    float str, e, f, tl, pod, kd;
    unsigned i, m;

    phi_hunter_at(h, t, &s);
    if (s.gone >= 1.0f) return 0u;
    e = s.mode == PHI_M_ROLL ? 0.0f : s.e * (1.0f - s.dead);
    f = s.mode == PHI_M_ROLL ? 1.4f : 3.0f + 2.6f * e;
    tl = s.mode == PHI_M_ROLL ? 1.4f : 2.8f + 3.0f * e;
    pod = s.mode == PHI_M_SQUEEZE ? 0.55f : 1.0f;
    b[0][0] = s.p[0] - s.d[0] * 0.4f * e;  b[0][1] = s.p[1] - s.d[1] * 0.4f * e;  b[0][2] = 11.5f;
    b[1][0] = s.p[0] + s.d[0] * f;         b[1][1] = s.p[1] + s.d[1] * f;         b[1][2] = 8.0f * (1.0f + 0.07f * shz_sinf(2.1f * t + ph));
    b[2][0] = s.p[0] - s.d[0] * tl;        b[2][1] = s.p[1] - s.d[1] * tl;        b[2][2] = 6.2f;
    phi_rot_(s.d, 0.45f * shz_sinf(1.6f * t + ph), q);                       /* the ruffled front */
    b[3][0] = s.p[0] + q[0] * (f + 1.8f);  b[3][1] = s.p[1] + q[1] * (f + 1.8f);  b[3][2] = 5.0f * (s.mode == PHI_M_ROLL ? 0.6f : 1.0f);
    for (i = 0; i < 2u; i++) {              /* the two side arms */
        const float side = i ? -1.0f : 1.0f;

        phi_rot_(s.d, side * (0.95f + 0.25f * shz_sinf(1.3f * t + ph + 2.0f * (float)i)), q);
        b[4u + i][0] = s.p[0] + q[0] * (3.6f + 0.6f * shz_sinf(0.9f * t + ph + (float)i));
        b[4u + i][1] = s.p[1] + q[1] * (3.6f + 0.6f * shz_sinf(0.9f * t + ph + (float)i));
        b[4u + i][2] = 6.2f * pod;
    }
    for (m = 0; m < phi_neat; m++) {        /* the arms swing round a germ and meet behind it */
        const phi_eat_t *ev = &phi_eat[m];
        float gp[2], ga, a, w;

        if (ev->h != h || t < ev->t - 1.3f || t > ev->t + 1.0f) continue;
        if (!phi_germ_free_(ev->b, ev->t, gp, &ga)) continue;
        a = sh4der_lerp_(1.9f, 0.22f, phi_ramp_(t, ev->t - 1.3f, ev->t));
        w = phi_ramp_(t, ev->t, ev->t + 1.0f);
        for (i = 0; i < 2u; i++) {
            phi_rot_(s.d, i ? -a : a, q);
            b[4u + i][0] = sh4der_lerp_(gp[0] + q[0] * 3.0f, b[4u + i][0], w);
            b[4u + i][1] = sh4der_lerp_(gp[1] + q[1] * 3.0f, b[4u + i][1], w);
            b[4u + i][2] = sh4der_lerp_(5.6f, b[4u + i][2], w);
        }
    }
    for (i = 0; i < 4u; i++) {              /* the nucleus: four lobes on an arc behind the middle */
        const float r = 2.75f * (1.0f - 0.65f * s.dead);

        phi_rot_(s.d, 3.14159265f + ((float)i - 1.5f) * 0.9f + 0.08f * shz_sinf(1.1f * t + ph + (float)i), q);
        n[i][0] = s.p[0] - s.d[0] * (1.0f + 0.8f * e) + q[0] * r;
        n[i][1] = s.p[1] - s.d[1] * (1.0f + 0.8f * e) + q[1] * r;
    }
    kd = 0.6f * s.dead;                     /* a dead cell rounds up; one being eaten is drawn into the macrophage */
    for (i = 0; i < 6u; i++) {
        b[i][0] = sh4der_lerp_(sh4der_lerp_(b[i][0], s.p[0], kd), s.mac[0], 0.7f * s.gone);
        b[i][1] = sh4der_lerp_(sh4der_lerp_(b[i][1], s.p[1], kd), s.mac[1], 0.7f * s.gone);
    }
    for (i = 0; i < 4u; i++) {
        n[i][0] = sh4der_lerp_(n[i][0], s.mac[0], 0.7f * s.gone);
        n[i][1] = sh4der_lerp_(n[i][1], s.mac[1], 0.7f * s.gone);
    }
    col = ph_shade(ph_mix(phi_f.c[PHI_C_CYTO], phi_f.c[PHI_C_DEAD], s.dead), PHI_TINT_HUNT);
    str = (float)PHI_STR_HUNT * (1.0f - 0.12f * s.dead) * (1.0f - s.gone);
    for (i = 0; i < 6u; i++) {
        phi_blob_(0, b[i][0], b[i][1], b[i][2], str, col);
        ghost[i][0] = b[i][0]; ghost[i][1] = b[i][1]; ghost[i][2] = 0.42f * b[i][2] * (1.0f - s.gone);
    }
    for (i = 0; i < 4u; i++)
        phi_blob_(1, n[i][0], n[i][1], 3.5f, (float)PHI_STR_NUC * (1.0f - s.gone), ph_mix(phi_f.c[PHI_C_NUCLEUS], phi_f.c[PHI_C_DEAD], 0.5f * s.dead));
    return 6u;
}

/* the macrophage: a big body, eight arms that reach and pull back, a kidney nucleus; it grows as it eats */
static void phi_mac_blobs_(float t) {
    float p[2], q[2];
    unsigned i, eaten = 0;
    float g;

    if (t < 47.0f || t > 76.0f) return;
    phi_mac_at_(t, p);
    for (i = 0; i < PHI_NB; i++) eaten += phi_germ[i].by == PHI_BY_MAC && phi_germ[i].eaten < t;
    g = 1.0f + 0.012f * (float)eaten;
    const uint32_t col = ph_shade(phi_f.c[PHI_C_MACRO], PHI_TINT_MAC);

    phi_blob_(0, p[0], p[1], 18.0f * g, (float)PHI_STR_MAC, col);
    for (i = 0; i < 8u; i++) {
        const float a = 0.785398f * (float)i + 0.3f * shz_sinf(0.7f * t + (float)i), r = (7.0f + 2.0f * shz_sinf(0.9f * t + 1.7f * (float)i)) * g;
        float s, c;

        sh4der_sincos_(a, &s, &c);
        phi_blob_(0, p[0] + c * r, p[1] + s * r, 9.5f * g, (float)PHI_STR_MAC, col);
    }
    q[0] = 1.0f; q[1] = 0.3f;
    for (i = 0; i < 2u; i++)
        phi_blob_(1, p[0] + (i ? 2.4f : -2.4f) * q[0], p[1] + (i ? 2.4f : -2.4f) * q[1] + 1.0f, 5.6f, (float)PHI_STR_NUC, phi_f.c[PHI_C_NUCLEUS]);
}

static void phi_mask_(unsigned which, const sh4der_blobs_t *b, float reach) {
    const float tile = (float)PHI_TW / (float)PHI_TILES, r = reach * b->r;
    const int x0 = (int)sh4der_floor_((b->x - r) / tile), x1 = (int)sh4der_floor_((b->x + r) / tile);
    const int y0 = (int)sh4der_floor_((b->y - r) / tile), y1 = (int)sh4der_floor_((b->y + r) / tile);
    int x, y;

    for (y = y0 < 0 ? 0 : y0; y <= y1 && y < (int)PHI_TILES; y++)
        for (x = x0 < 0 ? 0 : x0; x <= x1 && x < (int)PHI_TILES; x++) phi_mask[which][y * (int)PHI_TILES + x] = 1u;
}

static void phi_blob_records_(const sh4der_blobs_t *b, unsigned n, sh4der_sqsend_rec_t *rec, ph_poly_t *poly) {
    unsigned i, k;

    for (i = 0; i < n; i++) {
        sh4der_sqsend_rec_t *r = &rec[4u * i], keep;

        sh4der_blobs_quad(r, &b[i], 1.0f);
        keep = r[2]; r[2] = r[3]; r[3] = keep;   /* round the quad's corners: ph_send makes the strip */
        for (k = 0; k < 4u; k++) r[k].flags = PH_CMD_VERTEX;
        poly[i].off = (uint16_t)(4u * i); poly[i].n = 4u; poly[i].pass = 0u;
    }
}

static void phi_build_blobs_(float t, float ghosts[PHI_NH][6][3], unsigned *nghost) {
    float p[2], ang, left;
    unsigned i, k;

    phi_nbody = phi_nnuc = 0u;
    memset(phi_mask, 0, sizeof phi_mask);
    for (i = 0; i < PHI_NH; i++) nghost[i] = phi_hunter_blobs_(i, t, ghosts[i]);
    phi_mac_blobs_(t);
    for (i = 0; i < PHI_NB; i++) {          /* a germ: two blobs along its axis, fading as it is digested */
        float s, c;

        if (!phi_germ_at(i, t, p, &ang, &left)) continue;
        sh4der_sincos_(ang, &s, &c);
        for (k = 0; k < 2u; k++) {
            const float o = k ? PHI_GERM_L : -PHI_GERM_L;

            phi_blob_(0, p[0] + c * o, p[1] + s * o, PHI_GERM_B, (float)PHI_STR_GERM * left, ph_shade(phi_f.c[PHI_C_GERM], PHI_TINT_GERM));
        }
    }
    for (i = 0; i < phi_nbody; i++) phi_mask_(0, &phi_body[i], 0.8f);   /* at these strengths no bit is set past 0.8 of a */
    for (i = 0; i < phi_nnuc; i++) phi_mask_(1, &phi_nuc[i], 0.8f);     /* quad's half side (the host test checks it) */
    phi_blob_records_(phi_body, phi_nbody, phi_brec, phi_bpoly);
    phi_blob_records_(phi_nuc, phi_nnuc, phi_nrec, phi_nupoly);
}

/* ---- the screen ---- */

/* the eyepiece's square, textured with the tissue's target (or flat, with the tissue left out) */
static void phi_floor_(const phi_dial_t *d) {
    const float x0 = 320.0f - 0.5f * PHI_WIN, y0 = 240.0f - 0.5f * PHI_WIN;
    sh4der_sqsend_rec_t *v = phi_add_(d->view == PHI_VIEW_CELLS ? PHI_P_OP : PHI_P_FLOOR, 4u, PHI_Z_FLOOR);
    unsigned c;

    if (!v) return;
    for (c = 0; c < 4u; c++) {
        const unsigned ux = c == 1u || c == 2u, vy = c >= 2u;

        v[c].x = x0 + (ux ? PHI_WIN : 0.0f);
        v[c].y = y0 + (vy ? PHI_WIN : 0.0f);
        v[c].u = (float)ux; v[c].v = (float)vy;
        v[c].argb = d->view == PHI_VIEW_CELLS ? 0xff000000u | phi_f.c[PHI_C_BG] : 0xffffffffu;
    }
}

/* the cells' bodies, shown only in the tiles a blob touches */
static void phi_show_(unsigned pass, unsigned which, float z, uint32_t argb, uint32_t oargb) {
    const float step = PHI_WIN / (float)PHI_TILES, x0 = 320.0f - 0.5f * PHI_WIN, y0 = 240.0f - 0.5f * PHI_WIN;
    unsigned tx, ty, c;

    for (ty = 0; ty < PHI_TILES; ty++)
        for (tx = 0; tx < PHI_TILES; tx++) {
            sh4der_sqsend_rec_t *v;

            if (!phi_mask[which][ty * PHI_TILES + tx]) continue;
            v = phi_add_(pass, 4u, z);
            if (!v) return;
            for (c = 0; c < 4u; c++) {
                const unsigned ux = tx + (c == 1u || c == 2u), vy = ty + (c >= 2u);

                v[c].x = x0 + step * (float)ux; v[c].y = y0 + step * (float)vy;
                v[c].u = (float)ux * (1.0f / (float)PHI_TILES); v[c].v = (float)vy * (1.0f / (float)PHI_TILES);
                v[c].argb = argb; v[c].oargb = oargb;
            }
        }
}

/* the vessel: the lumen, the red cells tumbling through it, the two walls of lining cells (the lower one's junctions
   open where a white cell squeezes through), and the sticky spots that light up on its lining */
static float phi_gap_(float x, float t) {
    unsigned h;
    float g = 0.7f;

    for (h = 0; h < PHI_NH; h++)
        if (sh4der_abs_(x - phi_jx[h]) < 0.5f) g += 3.8f * phi_ramp_(t, phi_ts[h] - 0.3f, phi_ts[h] + 0.6f) * (1.0f - phi_ramp_(t, phi_ts[h] + 2.6f, phi_ts[h] + 3.6f));
    return g;
}

static void phi_wall_(float y0, float y1, float j0, float t, int lower) {
    const float half = 0.5f * PHI_WIN / phi_f.k + PHI_WALL_LEN;
    const int i0 = (int)sh4der_floor_((phi_f.cx - half - j0) * (1.0f / PHI_WALL_LEN)), i1 = (int)sh4der_floor_((phi_f.cx + half - j0) * (1.0f / PHI_WALL_LEN));
    const float sy0 = phi_sy_(y0), sy1 = phi_sy_(y1), ym = 0.5f * (sy0 + sy1), inset = 0.6f * phi_f.k;
    sh4der_sqsend_rec_t *v;
    int i;

    if (sy1 < -8.0f || sy0 > 488.0f) return;
    v = phi_add_(PHI_P_OP, 4u, PHI_Z_WALL - 0.001f);     /* the dark under the junctions */
    if (v) {
        v[0].x = phi_sx_(phi_f.cx - half); v[0].y = sy0; v[1].x = phi_sx_(phi_f.cx + half); v[1].y = sy0;
        v[2].x = v[1].x; v[2].y = sy1; v[3].x = v[0].x; v[3].y = sy1;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | phi_f.c[PHI_C_WALL_SEAM];
    }
    for (i = i0; i <= i1; i++) {
        const float xa = j0 + PHI_WALL_LEN * (float)i, xb = xa + PHI_WALL_LEN;
        const float l = phi_sx_(xa + 0.5f * (lower ? phi_gap_(xa, t) : 0.7f)), r = phi_sx_(xb - 0.5f * (lower ? phi_gap_(xb, t) : 0.7f));
        const float tip = shz_fminf(2.6f * phi_f.k, 0.45f * (r - l));
        const uint32_t c = phi_argb_(phi_f.c[PHI_C_WALL], 0xffffffu, 0.12f * phi_rand_((uint32_t)(i + 1000) * 3u + (lower ? 1u : 0u), 97u));
        const uint32_t cd = phi_argb_(phi_f.c[PHI_C_WALL], phi_f.c[PHI_C_WALL_SEAM], 0.25f);

        if (r - l < 1.0f) continue;
        v = phi_add_(PHI_P_OP, 6u, PHI_Z_WALL);
        if (!v) return;
        v[0].x = l;       v[0].y = ym;
        v[1].x = l + tip; v[1].y = sy0 + inset;
        v[2].x = r - tip; v[2].y = sy0 + inset;
        v[3].x = r;       v[3].y = ym;
        v[4].x = r - tip; v[4].y = sy1 - inset;
        v[5].x = l + tip; v[5].y = sy1 - inset;
        v[0].argb = v[3].argb = c;
        v[1].argb = v[2].argb = lower ? cd : c;
        v[4].argb = v[5].argb = lower ? c : cd;
    }
}

static void phi_vessel_(float t, const phi_dial_t *d) {
    const float top = PHI_UP_BOT - 1.2f * phi_f.hot, mid = 0.5f * (top + PHI_LOW_TOP);
    const float half = 0.5f * PHI_WIN / phi_f.k + 6.0f, xa = phi_sx_(phi_f.cx - half), xb = phi_sx_(phi_f.cx + half);
    const uint32_t lc = ph_mix(phi_f.c[PHI_C_LUMEN], phi_f.c[PHI_C_LUMEN_HOT], phi_f.hot);
    const float flow = 28.0f * t + 14.0f * (sh4der_clamp_(t, 12.0f, 19.0f) - 12.0f);
    sh4der_sqsend_rec_t *v;
    unsigned i, half_n;

    if (d->view == PHI_VIEW_TISSUE) return;
    if (phi_sy_(top - PHI_WALL_W) > 488.0f || phi_sy_(PHI_LOW_BOT) < -8.0f) return;
    for (half_n = 0; half_n < 2u; half_n++) {   /* the lumen, darker toward the walls */
        const float ya = phi_sy_(half_n ? mid : top), yb = phi_sy_(half_n ? PHI_LOW_TOP : mid);

        v = phi_add_(PHI_P_OP, 4u, PHI_Z_LUMEN);
        if (!v) return;
        v[0].x = xa; v[0].y = ya; v[1].x = xb; v[1].y = ya; v[2].x = xb; v[2].y = yb; v[3].x = xa; v[3].y = yb;
        v[0].argb = v[1].argb = half_n ? 0xff000000u | lc : phi_argb_(lc, 0x000000u, 0.18f);
        v[2].argb = v[3].argb = half_n ? phi_argb_(lc, 0x000000u, 0.18f) : 0xff000000u | lc;
    }
    for (i = 0; i < PHI_NRBC; i++) {        /* the red cells, in a loop of 240 micrometres round the camera */
        const float base = phi_f.cx - 120.0f, x = base + 240.0f * sh4der_frac_((phi_rbc[i][0] + flow - base) * (1.0f / 240.0f));
        const float y = mid + phi_rbc[i][1] * (1.0f + 0.15f * phi_f.hot) + 0.6f * shz_sinf(1.3f * t + phi_rbc[i][2]);
        const float tum = shz_cosf(phi_rbc[i][2] + phi_rbc[i][3] * t), across = shz_fmaxf(sh4der_abs_(tum), 0.28f);
        const float rot = phi_rbc[i][4] + 0.3f * shz_sinf(0.5f * t + phi_rbc[i][2]), r = 3.9f * phi_f.k;

        phi_ngon_(PHI_P_OP, 8u, phi_sx_(x), phi_sy_(y), r, r * across, rot, PHI_Z_RBC, 0xff000000u | phi_f.c[PHI_C_RBC]);
        if (across > 0.4f)                  /* the pale dimple, seen face on */
            phi_ngon_(PHI_P_OP, 8u, phi_sx_(x), phi_sy_(y), 0.45f * r, 0.45f * r * across, rot, PHI_Z_RBC + 0.0005f,
                      phi_argb_(phi_f.c[PHI_C_RBC], phi_f.c[PHI_C_RBC_MID], (across - 0.4f) * 2.0f));
    }
    phi_wall_(top - PHI_WALL_W, top, PHI_UP_J0, t, 0);
    phi_wall_(PHI_LOW_TOP, PHI_LOW_BOT, PHI_LOW_J0, t, 1);
    {                                       /* the sticky spots on the lower wall's lining */
        const float on = phi_ramp_(t, 19.0f, 20.5f) * (1.0f - phi_ramp_(t, 31.0f, 33.0f));
        const int s0 = (int)sh4der_floor_((phi_f.cx - half) * 0.2f), s1 = (int)sh4der_floor_((phi_f.cx + half) * 0.2f);
        int s;

        if (on > 0.0f)
            for (s = s0; s <= s1; s++) {
                const float x = 5.0f * (float)s + 2.0f * phi_rand_((uint32_t)(s + 5000), 98u);
                const float lit = on * phi_ramp_(t, 19.0f + 2.0f * phi_rand_((uint32_t)(s + 5000), 99u), 20.0f + 2.0f * phi_rand_((uint32_t)(s + 5000), 99u));
                const float a = lit * (0.75f + 0.25f * shz_sinf(4.0f * t + (float)s));

                if (a > 0.02f)
                    phi_ngon_(PHI_P_ADD, 4u, phi_sx_(x), phi_sy_(PHI_LOW_TOP - 0.9f), 0.9f * phi_f.k, 0.9f * phi_f.k, 0.785f, PHI_Z_FX,
                              ((uint32_t)(255.0f * sh4der_sat_(a)) << 24) | phi_f.c[PHI_C_STICKY]);
            }
    }
}

/* the crack the splinter left: a jagged dark gap lined with the skin's dead outer cells; it closes as the tissue heals */
static void phi_crack_(float t) {
    const unsigned n = 14u;
    const float inv_n = 1.0f / (float)n;
    const float open = 1.0f - 0.92f * phi_ramp_(t, 62.0f, 71.0f);
    const float ex = phi_crack[1][0] - phi_crack[0][0], ey = phi_crack[1][1] - phi_crack[0][1], inv = shz_inv_sqrtf(ex * ex + ey * ey);
    float px[15][2], w[15];
    unsigned i, l;

    for (i = 0; i <= n; i++) {
        const float u = (float)i * inv_n, jag = (phi_rand_(i, 41u) - 0.5f) * 3.0f;

        px[i][0] = phi_crack[0][0] + u * ex - ey * inv * jag;
        px[i][1] = phi_crack[0][1] + u * ey + ex * inv * jag;
        w[i] = (1.3f + 1.4f * phi_rand_(i, 42u)) * open * (i == 0u || i == n ? 0.2f : 1.0f);
    }
    for (l = 0; l < 2u; l++)                /* the lining, then the gap */
        for (i = 0; i < n; i++) {
            const float k = l ? 1.0f : 1.9f, z = PHI_Z_CRACK + (l ? 0.0004f : 0.0f);
            const uint32_t c = 0xff000000u | phi_f.c[l ? PHI_C_CRACK : PHI_C_CRACK_EDGE];
            const float nx = -ey * inv, ny = ex * inv;
            sh4der_sqsend_rec_t *v;

            if (!phi_seen_(phi_sx_(0.5f * (px[i][0] + px[i + 1u][0])), phi_sy_(0.5f * (px[i][1] + px[i + 1u][1])), 10.0f * phi_f.k)) continue;
            v = phi_add_(PHI_P_OP, 4u, z);
            if (!v) return;
            v[0].x = phi_sx_(px[i][0] + nx * k * w[i]);           v[0].y = phi_sy_(px[i][1] + ny * k * w[i]);
            v[1].x = phi_sx_(px[i + 1u][0] + nx * k * w[i + 1u]); v[1].y = phi_sy_(px[i + 1u][1] + ny * k * w[i + 1u]);
            v[2].x = phi_sx_(px[i + 1u][0] - nx * k * w[i + 1u]); v[2].y = phi_sy_(px[i + 1u][1] - ny * k * w[i + 1u]);
            v[3].x = phi_sx_(px[i][0] - nx * k * w[i]);           v[3].y = phi_sy_(px[i][1] - ny * k * w[i]);
            v[0].argb = v[1].argb = v[2].argb = v[3].argb = c;
        }
}

/* the damage: the burn's texture on a square round each colony, and the glow of its edge */
static void phi_burn_(const phi_dial_t *d) {
    static const float size[PHI_NC] = { 38.0f, 32.0f, 27.0f };
    unsigned c, l, k;

    if (d->view != PHI_VIEW_ALL || phi_f.burn <= 0.0f) return;
    for (c = 0; c < PHI_NC; c++)
        for (l = 0; l < 2u; l++) {
            const float sx = phi_sx_(phi_colony[c][0]), sy = phi_sy_(phi_colony[c][1]), r = size[c] * phi_f.k;
            sh4der_sqsend_rec_t *v;

            if (!phi_seen_(sx, sy, 1.42f * r)) continue;
            v = phi_add_(l ? PHI_P_GLOW : PHI_P_BURN, 4u, PHI_Z_BURN + (l ? 0.0005f : 0.0f));
            if (!v) return;
            for (k = 0; k < 4u; k++) {      /* each colony's square turned a quarter more, so the three do not match */
                const unsigned ux = k == 1u || k == 2u, vy = k >= 2u, q = (k + c) & 3u;

                v[k].x = sx + (ux ? r : -r);
                v[k].y = sy + (vy ? r : -r);
                v[k].u = (float)(q == 1u || q == 2u);
                v[k].v = (float)(q >= 2u);
                v[k].argb = 0xffffffffu;
            }
        }
}

/* the burn's two palette banks for burn level b: below the edge the damage (mottled, going to pus), in the edge band
   the bright rim, beyond it nothing; and the glow, bright only in the edge band */
static void phi_burn_palette_(void) {
    const float lvl = phi_f.burn * 255.0f, band = 26.0f;
    const uint32_t dmg = ph_mix(phi_f.c[PHI_C_DAMAGE], phi_f.c[PHI_C_PUS], phi_f.pus);
    unsigned i;

    for (i = 0; i < 256u; i++) {
        const float x = (float)i;

        if (x >= lvl) { phi_f.pal[0][i] = phi_f.pal[1][i] = 0u; continue; }
        if (x >= lvl - band) {
            const float s = (x - (lvl - band)) * (1.0f / 26.0f);

            phi_f.pal[0][i] = ((uint32_t)(120.0f + 90.0f * s) << 24) | ph_mix(dmg, phi_f.c[PHI_C_EDGE], s);
            phi_f.pal[1][i] = ((uint32_t)(140.0f * shz_sinf(3.14159265f * s)) << 24) | phi_f.c[PHI_C_GLOW];
        } else {
            const float m = phi_rand_(i, 101u);

            phi_f.pal[0][i] = ((uint32_t)(70.0f + 50.0f * m + 50.0f * phi_f.pus) << 24) | ph_mix(dmg, 0x000000u, 0.25f * m);
            phi_f.pal[1][i] = 0u;
        }
    }
}

/* the ghosts of the white cells' outlines for the X-ray pass: opaque, depth LESS, so only where the wall covers them */
static void phi_ghosts_(float ghosts[PHI_NH][6][3], const unsigned *nghost, const phi_dial_t *d) {
    unsigned h, i;

    if (d->view == PHI_VIEW_TISSUE) return;
    for (h = 0; h < PHI_NH; h++)
        for (i = 0; i < nghost[h]; i++)
            if (ghosts[h][i][1] < PHI_LOW_BOT + 6.0f && ghosts[h][i][2] > 0.2f)
                phi_ngon_(PHI_P_GHOST, 8u, phi_sx_(ghosts[h][i][0]), phi_sy_(ghosts[h][i][1]), ghosts[h][i][2] * phi_f.k,
                          ghosts[h][i][2] * phi_f.k, 0.2f, PHI_Z_BODY, 0xff000000u | phi_f.c[PHI_C_GHOST]);
}

/* the tags: little stars that fly in and settle on every germ still free, then twinkle */
static void phi_tags_(float t) {
    float p[2], ang, left;
    unsigned i, j;

    if (t < 36.0f) return;
    for (i = 0; i < PHI_NB; i++) {
        if (!phi_germ_at(i, t, p, &ang, &left) || phi_germ[i].eaten < 37.5f) continue;
        for (j = 0; j < 3u; j++) {
            const uint32_t key = i * 3u + j;
            const float at = 37.3f + 2.6f * phi_rand_(key, 111u), fly = phi_ramp_(t, at - 1.1f, at);
            const float a0 = 6.2831853f * phi_rand_(key, 112u), a1 = ang + 2.094f * (float)j + 0.5f;
            const float tw = (0.85f + 0.3f * shz_sinf(5.0f * t + 6.0f * phi_rand_(key, 113u))) * left;
            float s0, c0, s1, c1, x, y, r;
            uint32_t col;

            if (t < at - 1.1f) continue;
            sh4der_sincos_(a0, &s0, &c0);
            sh4der_sincos_(a1, &s1, &c1);
            x = sh4der_lerp_(p[0] + 10.0f * c0, p[0] + 1.7f * c1, fly);
            y = sh4der_lerp_(p[1] + 10.0f * s0, p[1] + 1.7f * s1, fly);
            r = (0.5f + 0.9f * fly) * tw * phi_f.k;
            col = ((uint32_t)(255.0f * sh4der_sat_(0.4f + 0.6f * fly) * sh4der_sat_(left)) << 24) | phi_f.c[PHI_C_TAG];
            phi_bar_(PHI_P_ADD, phi_sx_(x) - r, phi_sy_(y), phi_sx_(x) + r, phi_sy_(y), 0.22f * r + 1.0f, PHI_Z_FX, col, col);
            phi_bar_(PHI_P_ADD, phi_sx_(x), phi_sy_(y) - r, phi_sx_(x), phi_sy_(y) + r, 0.22f * r + 1.0f, PHI_Z_FX, col, col);
        }
    }
}

/* one burst of sparks inside each new bubble, under a second long, at most one at a time */
static void phi_sparks_(float t) {
    unsigned m, j;

    for (m = 0; m < phi_neat; m++) {
        const float a = t - (phi_eat[m].t + 0.35f);
        float p[2], ang, left, u;

        if (a < 0.0f || a > 0.6f || !phi_germ_at(phi_eat[m].b, t, p, &ang, &left)) continue;
        u = a * (1.0f / 0.6f);
        for (j = 0; j < 10u; j++) {
            const float th = 0.628f * (float)j + 0.4f * phi_rand_(m * 10u + j, 121u);
            const float r0 = 0.6f + 1.6f * u, r1 = r0 + (1.0f + 2.2f * phi_rand_(m * 10u + j, 122u)) * (1.0f - 0.5f * u);
            const uint32_t al = (uint32_t)(255.0f * (1.0f - u) * (1.0f - u));
            float s, c;

            sh4der_sincos_(th, &s, &c);
            phi_bar_(PHI_P_ADD, phi_sx_(p[0] + c * r0), phi_sy_(p[1] + s * r0), phi_sx_(p[0] + c * r1), phi_sy_(p[1] + s * r1),
                     0.45f * phi_f.k, PHI_Z_FX, (al << 24) | phi_f.c[PHI_C_SPARK], phi_f.c[PHI_C_SPARK]);
        }
    }
}

/* the loose cells drifting above the focal plane: their own colour, then again with fog mode 2 */
static void phi_floaters_(float t, const phi_dial_t *d) {
    unsigned i, l;

    if (d->view != PHI_VIEW_ALL) return;
    for (i = 0; i < PHI_NFLOAT; i++) {
        const float z = phi_float[i][2], k = phi_f.k * z;
        const float x = phi_float[i][0] + phi_float[i][3] * t, y = phi_float[i][1] + phi_float[i][4] * t;
        const float sx = 320.0f + (x - phi_f.cx) * k, sy = 240.0f + (y - phi_f.cy) * k;
        const float rot = phi_float[i][5] + 0.05f * t, sz = phi_float[i][6];

        for (l = 0; l < 2u; l++) {
            const unsigned pass = l ? PHI_P_HAZE : PHI_P_BLEND;
            const float zz = z + (l ? 0.0004f : 0.0f);
            const uint32_t col = 0xa0000000u | phi_f.c[PHI_C_FLOATER];

            phi_ngon_(pass, 8u, sx, sy, 7.0f * sz * k, 6.0f * sz * k, rot, zz, col);
        }
    }
}

/* the mist of fluid: puffs that seep from the vessel in the alarm, and lie over the wound in the bill; each one's own
   depth gives its alpha through the fog table (fog mode 2), so the mist is layers of flat haze */
static void phi_mist_(float t, const phi_dial_t *d) {
    unsigned i;

    if (d->view != PHI_VIEW_ALL) return;
    for (i = 0; i < 8u; i++) {              /* from the vessel */
        const float b = 12.6f + 0.6f * (float)i, age = t - b;
        float r, z;

        if (age < 0.0f || age > 7.5f) continue;
        r = (4.0f + 1.6f * age) * (1.0f - phi_ramp_(age, 6.5f, 7.5f));
        z = 1.02f + 0.13f * phi_ramp_(age, 0.0f, 1.6f) + 0.05f * (float)(i % 3u);
        phi_ngon_(PHI_P_HAZE, 8u, phi_sx_(phi_f.cx - 40.0f + 11.0f * (float)i + 1.5f * age), phi_sy_(PHI_LOW_BOT + 2.0f + 2.4f * age),
                  r * phi_f.k, 0.8f * r * phi_f.k, 0.3f * (float)i, z, 0xff000000u);
    }
    for (i = 0; i < 9u; i++) {              /* over the wound */
        const unsigned c = i % PHI_NC;
        const float on = phi_ramp_(t, 59.0f + 0.3f * (float)i, 61.0f + 0.3f * (float)i) * (1.0f - phi_ramp_(t, 64.5f + 0.2f * (float)i, 67.5f + 0.2f * (float)i));
        const float a = 0.7f * (float)i + 0.2f * t, r = (9.0f + 6.0f * phi_rand_(i, 131u)) * on;
        float s, co;

        if (on <= 0.0f) continue;
        sh4der_sincos_(a, &s, &co);
        phi_ngon_(PHI_P_HAZE, 8u, phi_sx_(phi_colony[c][0] + 12.0f * co), phi_sy_(phi_colony[c][1] + 9.0f * s), r * phi_f.k, 0.75f * r * phi_f.k,
                  0.4f * (float)i, 1.10f + 0.06f * (float)(i % 4u), 0xff000000u);
    }
}

/* the eyepiece: black outside the field (opaque), a soft dark edge inside it, warm in the fever */
static void phi_eye_(float t) {
    const unsigned n = 32u;
    const float step = 6.2831853f / (float)n;
    const float r0 = phi_f.eye_r, r1 = 640.0f, rs = r0 - 28.0f;
    const float pulse = phi_f.fever * (0.55f + 0.45f * shz_sinf(4.4f * t));
    const uint32_t edge = ph_mix(0x000000u, phi_f.c[PHI_C_FEVER], pulse);
    unsigned i, l;

    for (l = 0; l < 2u; l++)
        for (i = 0; i < n; i++) {
            float s0, c0, s1, c1;
            const float a = l ? rs : r0, b = l ? r0 + 0.5f : r1;
            sh4der_sqsend_rec_t *v = phi_add_(l ? PHI_P_BLEND : PHI_P_EYE, 4u, PHI_Z_EYE);

            if (!v) return;
            sh4der_sincos_(step * (float)i, &s0, &c0);
            sh4der_sincos_(step * (float)(i + 1u), &s1, &c1);
            v[0].x = 320.0f + a * c0; v[0].y = 240.0f + a * s0;
            v[1].x = 320.0f + a * c1; v[1].y = 240.0f + a * s1;
            v[2].x = 320.0f + b * c1; v[2].y = 240.0f + b * s1;
            v[3].x = 320.0f + b * c0; v[3].y = 240.0f + b * s0;
            v[0].argb = v[1].argb = l ? edge : 0xff000000u;
            v[2].argb = v[3].argb = l ? 0xff000000u | edge : 0xff000000u;
        }
}

/* the alarm's rings: one disc per ring, its band running out from the colony as it ages */
static void phi_rings_(float t, const phi_dial_t *d) {
    const float period = 2.4f, life = 3.2f;
    unsigned c, j, k, idx[4];

    phi_ndisc = phi_nrpoly = 0u;
    if (d->view != PHI_VIEW_ALL || phi_f.rings <= 0.0f) return;
    for (c = 0; c < PHI_NC; c++) {
        const float run = t - 12.0f - 0.8f * (float)c, sx = phi_sx_(phi_colony[c][0]), sy = phi_sy_(phi_colony[c][1]), r = 42.0f * phi_f.k;

        if (run < 0.0f || !phi_seen_(sx, sy, r)) continue;
        for (j = 0; j < 2u; j++) {
            const float age = run - period * (sh4der_floor_(run * (1.0f / period)) - (float)j);
            const float centre[3] = { sx, sy, PHI_Z_RING }, au[3] = { r, 0.0f, 0.0f }, av[3] = { 0.0f, r, 0.0f };
            sh4der_sqsend_rec_t *disc;
            float fade;

            if (age < 0.0f || age > life || phi_ndisc >= PHI_DISC_MAX) continue;
            fade = phi_f.rings * sh4der_sat_(1.0f - age * (1.0f / life)) * phi_ramp_(age, 0.0f, 0.3f);
            disc = &phi_rs[phi_ndisc * SH4DER_RIPPLE_VERTS];
            sh4der_ripple_disc(disc, centre, au, av, age * (1.0f / life), SH4DER_RIPPLE_WIDTH, fade, phi_f.c[PHI_C_RING],
                               sh4der_ripple_word(SH4DER_RIPPLE_CONTRAST, sh4der_ripple_q(age, 1.6f)));
            for (k = 0; k < SH4DER_RIPPLE_CELLS; k++) {
                const unsigned n = sh4der_ripple_cell(k / SH4DER_RIPPLE_SECTORS, k % SH4DER_RIPPLE_SECTORS, idx);
                sh4der_sqsend_rec_t *q = &phi_rv[4u * phi_nrpoly];
                unsigned m;

                for (m = 0; m < n; m++) q[m] = disc[idx[m]];
                phi_rpoly[phi_nrpoly].off = (uint16_t)(4u * phi_nrpoly);
                phi_rpoly[phi_nrpoly].n = (uint8_t)n;
                phi_rpoly[phi_nrpoly].pass = (uint8_t)(((q[0].argb | q[1].argb | q[2].argb | (n > 3u ? q[3].argb : 0u)) >> 24) ? 0u : 1u);
                phi_nrpoly++;
            }
            phi_ndisc++;
        }
    }
}

/* the frame at time t: the story, the tissue's cones, the blobs, then the screen */
static void phi_build(float t, const phi_dial_t *d) {
    static float ghosts[PHI_NH][6][3];
    static unsigned nghost[PHI_NH];

    phi_npoly = phi_nv = phi_full = 0u;
    phi_story_(t, d);
    phi_build_sites_(t, d);
    phi_build_blobs_(t, ghosts, nghost);
    if (d->view == PHI_VIEW_TISSUE) { phi_nbody = phi_nnuc = 0u; memset(phi_mask, 0, sizeof phi_mask); }
    phi_burn_palette_();
    phi_haze_table(phi_f.haze_tbl, phi_f.zf, phi_f.haze_most);
    phi_floor_(d);
    if (d->view != PHI_VIEW_TISSUE) phi_crack_(t);
    phi_vessel_(t, d);
    phi_ghosts_(ghosts, nghost, d);
    phi_eye_(t);
    phi_burn_(d);
    phi_show_(PHI_P_RIM, 0u, PHI_Z_RIM, 0xff000000u, 0xff000000u | phi_f.c[PHI_C_MEMBRANE]);
    phi_show_(PHI_P_BODY, 0u, PHI_Z_BODY, 0xffffffffu, 0u);
    phi_show_(PHI_P_NUC, 1u, PHI_Z_NUC, 0xff000000u, 0xff000000u | phi_f.c[PHI_C_NUCLEUS]);
    if (d->view == PHI_VIEW_ALL) {
        phi_tags_(t);
        phi_sparks_(t);
    }
    phi_floaters_(t, d);
    phi_mist_(t, d);
    if (d->view == PHI_VIEW_ALL && sh4der_fogcurve_at(phi_f.haze_tbl, PHI_HAZE_FAR, PHI_Z_HAZE) > 0.008f) {   /* the tissue out of focus */
        sh4der_sqsend_rec_t *v = phi_add_(PHI_P_HAZE, 4u, PHI_Z_HAZE);
        const float x0 = 320.0f - 0.5f * PHI_WIN, y0 = 240.0f - 0.5f * PHI_WIN;

        if (v) {
            v[0].x = x0; v[0].y = y0; v[1].x = x0 + PHI_WIN; v[1].y = y0; v[2].x = x0 + PHI_WIN; v[2].y = y0 + PHI_WIN; v[3].x = x0; v[3].y = y0 + PHI_WIN;
            v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u;
        }
    }
    phi_rings_(t, d);
}

/* ---- the expected result in the targets ---- */

static inline uint16_t phi_565_(uint32_t rgb) {
    return (uint16_t)((((rgb >> 16) & 255u) >> 3) << 11 | (((rgb >> 8) & 255u) >> 2) << 5 | ((rgb & 255u) >> 3));
}

/* what the tissue's cones leave at pixel (x, y) with the pixel sample at +sample: its 565 colour; *border when the
   runner-up is within `margin` pixels of the winner (the chip's own fill rule decides there); *none when no cone
   reaches it; fog: the seam table on, with the fog colour `fog_rgb` */
static uint16_t phi_model_cell(const phi_dial_t *d, int fog, uint32_t fog_rgb, unsigned x, unsigned y, float sample, float margin,
                               int *border, int *none) {
    const float px = (float)x + sample, py = (float)y + sample;
    float z1 = -1.0f, z2 = -1.0f, s1 = 0.0f, s2 = 0.0f;
    unsigned i, win = 0;
    uint32_t rgb;

    for (i = 0; i < phi_nsite; i++) {
        const phi_site_t *s = &phi_site[i];
        float z;

        if (sh4der_abs_(px - s->x) > s->r || sh4der_abs_(py - s->y) > s->r) continue;
        z = sh4der_cells_depth(px, py, s->x, s->y, s->r, PHI_SIDES, PHI_TURN, PHI_TIP, s->rim);
        if (z > z1) { z2 = z1; s2 = s1; z1 = z; s1 = (PHI_TIP - s->rim) * sh4der_recip_pos_(s->r); win = i; }
        else if (z > z2) { z2 = z; s2 = (PHI_TIP - s->rim) * sh4der_recip_pos_(s->r); }
    }
    *none = z1 < 0.0f;
    *border = 0;
    if (*none) return phi_565_(fog_rgb);
    *border = z2 >= 0.0f && z1 - z2 < margin * (s1 + s2);
    rgb = d->ids == 1 ? phi_id_rgb_(phi_site[win].id) : d->ids == 2 ? 0xffffffu : phi_site[win].rgb;
    if (fog) rgb = ph_mix(rgb, fog_rgb, sh4der_cells_fog_at(phi_seam_tbl, PHI_SEAM_FAR, z1));
    return phi_565_(rgb);
}

/* the bit the bodies' target at `threshold` holds at pixel (x, y); *unsure where the chip's rounding decides; rgb, when
   not NULL, the colours' sum */
static int phi_model_bit(unsigned threshold, unsigned x, unsigned y, float sample, int *unsure, float rgb[3]) {
    unsigned count;
    const float s = sh4der_blobs_sum(phi_btex, SH4DER_BLOBS_TEX, phi_lv, phi_body, phi_nbody, (float)x + sample, (float)y + sample, &count, rgb);

    return sh4der_blobs_bit(s, count, threshold, unsure);
}

/* the same for the nuclei's target */
static int phi_model_nuc(unsigned x, unsigned y, float sample, int *unsure) {
    unsigned count;
    const float s = sh4der_blobs_sum(phi_btex, SH4DER_BLOBS_TEX, phi_lv, phi_nuc, phi_nnuc, (float)x + sample, (float)y + sample, &count, NULL);

    return sh4der_blobs_bit(s, count, PHI_THR_NUC, unsure);
}

#endif /* PH_BIO_H */
