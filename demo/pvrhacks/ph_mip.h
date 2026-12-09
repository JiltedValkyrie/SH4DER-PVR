/* SH4DER-PVR demo: the PVR hacks disc's tenth scene (a convoy at dusk over grass, sand and haze), no KallistiOS in it

   demo/pvrhacks/ph_mip.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   Three hover craft race over open ground at dusk toward a low sun, their headlights throwing slatted beams on the
   ground ahead of them. The ground turns from grass near the camera to sand further out and into the orange haze of
   the horizon, and no vertex says so: the ground is one texture whose mip levels are different pictures
   (include/sh4der_mipmask.h), and the PVR's own choice of level for each pixel, which follows the distance and the
   slant, picks the picture. Each beam is one quad whose two texture coordinates run across and along it; the texture
   is a table of the beam's light at every place, so its shape (slats, rays, rings) costs no vertex.

   This file holds the level pictures (the material horizon, a rainbow of flat levels, and the whispering floor whose
   levels hold words), the beam tables, the ground, the posts, the craft and their beams, the sky, mesas and sun, the
   camera, and the check's quads with their expected results: the level of every pixel of a floor by the chip's rule,
   and the table read through a beam in perspective. ph_s10.c draws it; test/ph_mip_test.c checks it on the host. */

#ifndef PH_MIP_H
#define PH_MIP_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_mipmask.h"
#include "sh4der_negative.h"
#include "sh4der_chase.h"
#include "sh4der_sqsend.h"

#define PHM_TEX       256u                  /* the ground textures' side */
#define PHM_LEVELS    9u                    /* 256 down to 1 */
#define PHM_WORDS     ((0xAAB0u + 2u * PHM_TEX * PHM_TEX) / 2u)   /* sh4der_mipmask_bytes(PHM_TEX) / 2 */
#define PHM_CT        SH4DER_MIPMASK_CURVE_TEX   /* the beam tables' side */
#define PHM_LOOP_S    40.0f                 /* the camera's sway and the craft's weave repeat */
#define PHM_SPEED     12.0f                 /* metres per second the ground runs toward the camera */
#define PHM_TILE_M    4.0f                  /* one copy of the ground texture on the ground */
#define PHM_FLOOR_X   48.0f
#define PHM_FLOOR_Z0  8.0f
#define PHM_FLOOR_Z1  (-150.0f)
#define PHM_QX_M      8.0f                  /* the ground's quads */
#define PHM_QZ_M      6.0f
#define PHM_NEAR_M    0.3f
#define PHM_CRAFT     3u
#define PHM_CRAFT_S   1.5f                  /* the craft's size over the shape's numbers */
#define PHM_LEAN      0.3f                  /* a craft's lean, radians per m/s^2 of the weave's sideways pull */
#define PHM_LAMPS     2u                    /* headlights per craft */
#define PHM_REACH_M   15.0f                 /* a beam's length */
#define PHM_SPREAD    0.3f                  /* a beam's half width at its reach, over its reach */
#define PHM_BEAM_NEAR 0.12f                 /* a beam's half width at the lamp */
#define PHM_BEAM_LIFT 0.02f                 /* the beams lie this far over the ground */
#define PHM_POSTS     12u                   /* roadside posts per side */
#define PHM_POST_GAP  10.0f
#define PHM_POST_X    8.5f
#define PHM_SUN_SIDES 24u
#define PHM_CK_W      256u                  /* the check's target */
#define PHM_CK_H      128u
#define PHM_CK_QT     0.03f                 /* the check floor's 1/w at the top row and at the bottom row */
#define PHM_CK_QB     0.9f
#define PHM_CK_SU     (1.0f / 512.0f)       /* the check floor's u across a pixel at 1/w = 1 */
#define PHM_CK_SV     0.28f                 /* the check floor's v times 1/w */
#define PHM_CK_BQT    0.12f                 /* the check beam's 1/w at the top row and at the bottom row */
#define PHM_CK_BQB    0.9f
#define PHM_CK_SHAPE  SH4DER_MIPMASK_SLAT   /* the check beam's table */
#define PHM_CK_CLOSE  3u                    /* D this many 8-bit steps from a level's edge is too close to call */
#define PHM_CK_EDGE   0.25f                 /* a texel place this near a texel's side may read the neighbour */
#define PHM_CK_BAND   0.02f                 /* a level band may have this share of its pixels wrong */
#define PHM_CK_MARK   0x5aa5u               /* the read-back's fill before each download: no rainbow colour, no grey */

/* the look: an indigo dusk over green grass, warm sand and an orange haze; craft in loud colours; cyan light */
#define PHM_C_HAZE    0xffa45cu             /* the horizon, and the ground's smallest levels */
#define PHM_C_SKY1    0xf0705au
#define PHM_C_SKY2    0xb83f6eu
#define PHM_C_SKY3    0x5b2770u
#define PHM_C_SKY4    0x241445u             /* the top of the sky */
#define PHM_C_SUN     0xffe08au
#define PHM_C_MESA    0x4a2a63u
#define PHM_C_GRASS   0x23703au
#define PHM_C_GRASS_D 0x16492cu
#define PHM_C_GRASS_L 0x63b552u
#define PHM_C_FLOWER  0xf2c23au
#define PHM_C_SAND    0xb98450u
#define PHM_C_SAND_D  0x94603au
#define PHM_C_SAND_L  0xd8a86cu
#define PHM_C_PEBBLE  0x5e3622u
#define PHM_C_POST    0x3a2350u
#define PHM_C_CAP     0xff7a2fu
#define PHM_C_BEAM    0x6adcffu
#define PHM_C_TAIL    0xff2e6au
#define PHM_C_LAMP    0xe8fdffu
#define PHM_C_INK     0xffd23fu             /* the whispering floor's words */
#define PHM_C_SHADOW  0x70000000u           /* a craft's shadow: black, blended */

enum { PHM_LOOK_HORIZON, PHM_LOOK_RAINBOW, PHM_LOOK_WHISPER, PHM_LOOKS };
enum { PHM_FILTER_BILINEAR, PHM_FILTER_TRILINEAR, PHM_FILTER_POINT, PHM_FILTERS };
enum { PHM_P_SKY, PHM_P_MESA, PHM_P_FLOOR, PHM_P_POST, PHM_P_CRAFT, PHM_P_GLOW, PHM_P_SHADOW, PHM_P_N };

typedef struct {
    unsigned look;                          /* PHM_LOOK_* */
    unsigned filter;                        /* PHM_FILTER_* */
    unsigned bias;                          /* the mip bias code, 1 .. 15, 4 none */
    unsigned shape;                         /* SH4DER_MIPMASK_SOFT .. RING */
    int beams;                              /* the headlights on */
} phm_dial_t;

/* the rainbow look's levels, and their grid lines at a little under half */
static const uint32_t phm_rainbow[PHM_LEVELS] = { 0xff3b30u, 0xff9500u, 0xffd60au, 0x34c759u, 0x00c7beu, 0x0a84ffu, 0x5e5ce6u, 0xbf5af2u, 0xff6faeu };

#define PHM_V_MAX     2560u
#define PHM_POLY_MAX  640u
#define PHM_BV        (PHM_CRAFT * PHM_LAMPS * 4u)

static uint16_t phm_pic[2][PHM_WORDS] __attribute__((aligned(32)));   /* the horizon and the whispering floor */
static uint16_t phm_rain[PHM_WORDS] __attribute__((aligned(32)));     /* the rainbow, also the check's */
static uint16_t phm_table[SH4DER_MIPMASK_SHAPES][PHM_CT * PHM_CT] __attribute__((aligned(32)));
static struct { sh4der_sqsend_rec_t src[PHM_V_MAX]; sh4der_sqsend_rec_t gap; sh4der_sqsend_rec_t scr[PHM_V_MAX]; } phm_v;
static ph_poly_t phm_poly[PHM_POLY_MAX];
static unsigned  phm_npoly, phm_nv, phm_nv_world, phm_full;
static struct { sh4der_sqsend_rec_t src[PHM_BV]; sh4der_sqsend_rec_t gap; sh4der_sqsend_rec_t scr[PHM_BV]; } phm_b;
static ph_poly_t phm_bpoly[PHM_CRAFT * PHM_LAMPS];
static unsigned  phm_nbeam;
static sh4der_sqsend_rec_t phm_sun[PHM_SUN_SIDES] __attribute__((aligned(32)));
static struct { float eye[3], target[3], horizon, sun_x, scroll, fade_k; sh4der_chase_cam_t cam; shz_mat4x4_t mtx; } phm_f;
static float phm_craft[PHM_CRAFT][3];     /* each craft's place: x, the hull's bottom, z of its middle */
static float phm_roll[2] = { 0.0f, 1.0f };   /* the craft being built: the sine and cosine of its lean into the turn */

static const uint32_t phm_hull[PHM_CRAFT] = { 0x22d3eeu, 0xff3d8bu, 0xffd23fu };

static inline uint32_t phm_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float phm_rand_(uint32_t k, uint32_t salt) { return (float)(phm_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

/* ---- the level pictures ---- */

/* a few block letters, 3 x 5, '#' ink, the top row first */
static const struct { char c; const char *row[5]; } phm_font[] = {
    { 'H', { "#.#", "#.#", "###", "#.#", "#.#" } }, { 'I', { "###", ".#.", ".#.", ".#.", "###" } },
    { 'L', { "#..", "#..", "#..", "#..", "###" } }, { 'O', { "###", "#.#", "#.#", "#.#", "###" } },
    { 'K', { "#.#", "#.#", "##.", "#.#", "#.#" } }, { 'F', { "###", "#..", "##.", "#..", "#.." } },
    { 'A', { ".#.", "#.#", "###", "#.#", "#.#" } }, { 'R', { "##.", "#.#", "##.", "#.#", "#.#" } },
};

static inline void phm_put_(uint16_t *tex, unsigned level, unsigned x, unsigned y, uint32_t rgb) {
    const unsigned s = PHM_TEX >> level;

    tex[sh4der_mipmask_index(PHM_TEX, level, x % s, y % s)] = sh4der_mipmask_565(rgb);
}

/* a word on a level, each letter's texel `scale` texels per side, centred; the letters' tops toward larger v (farther
   from the camera), so the word reads upright from the camera */
static void phm_word_(uint16_t *tex, unsigned level, const char *w, unsigned scale, uint32_t ink) {
    const unsigned s = PHM_TEX >> level, n = (unsigned)strlen(w), wide = (4u * n - 1u) * scale, tall = 5u * scale;
    const unsigned x0 = (s - wide) / 2u, y0 = (s - tall) / 2u;
    unsigned i, k, r, c, a, b;

    for (i = 0; i < n; i++) {
        for (k = 0; k < sizeof phm_font / sizeof phm_font[0] && phm_font[k].c != w[i]; k++) {}
        if (k == sizeof phm_font / sizeof phm_font[0]) continue;
        for (r = 0; r < 5u; r++)
            for (c = 0; c < 3u; c++)
                if (phm_font[k].row[r][c] == '#')
                    for (b = 0; b < scale; b++)
                        for (a = 0; a < scale; a++)
                            phm_put_(tex, level, x0 + (4u * i + c) * scale + a, y0 + (4u - r) * scale + b, ink);
    }
}

/* grass: a blade in each cell of `cell` texels, dark with a light tip, leaning, and now and then a flower */
static void phm_grass_(uint16_t *tex, unsigned level, unsigned cell) {
    const unsigned s = PHM_TEX >> level;
    unsigned x, y, cx, cy, k;

    for (y = 0; y < s; y++)
        for (x = 0; x < s; x++) phm_put_(tex, level, x, y, (phm_hash_(y * s + x + 9u * level) & 7u) ? PHM_C_GRASS : PHM_C_GRASS_D);
    for (cy = 0; cy < s / cell; cy++)
        for (cx = 0; cx < s / cell; cx++) {
            const uint32_t h = phm_hash_(cy * 977u + cx + 31u * level);
            const unsigned len = cell / 2u + (h >> 4) % (cell / 2u), bx = cx * cell + 1u + h % (cell - 2u);
            const int lean = (int)((h >> 9) % 3u) - 1;

            for (k = 0; k < len; k++) {
                const unsigned px = (unsigned)((int)bx + (lean * (int)k) / 2), py = cy * cell + k;

                phm_put_(tex, level, px, py, k + 1u == len ? PHM_C_GRASS_L : PHM_C_GRASS_D);
                if (k < len / 2u && cell >= 8u) phm_put_(tex, level, px + 1u, py, PHM_C_GRASS_D);
            }
            if (((h >> 14) % 23u) == 0u && cell >= 4u) {
                phm_put_(tex, level, cx * cell + 2u, cy * cell + 2u, PHM_C_FLOWER);
                if (cell >= 8u) { phm_put_(tex, level, cx * cell + 3u, cy * cell + 2u, PHM_C_FLOWER); phm_put_(tex, level, cx * cell + 2u, cy * cell + 3u, PHM_C_FLOWER); phm_put_(tex, level, cx * cell + 3u, cy * cell + 3u, PHM_C_FLOWER); }
            }
        }
}

/* the material horizon: grass at levels 0 and 1, grass with sand patches at 2, sand with pebbles at 3, dune ripples at
   4, sand into haze at 5, the haze from 6 */
static void phm_make_horizon_(uint16_t *tex) {
    unsigned l, x, y;

    phm_grass_(tex, 0u, 8u);
    phm_grass_(tex, 1u, 4u);
    for (y = 0; y < 64u; y++)                /* level 2: patches from a coarse grid of values, blended across each cell */
        for (x = 0; x < 64u; x++) {
            const unsigned gx = x / 16u, gy = y / 16u;
            const float fx = (float)(x % 16u) * (1.0f / 16.0f), fy = (float)(y % 16u) * (1.0f / 16.0f);
            const float a = phm_rand_(gy * 4u + gx, 81u), b = phm_rand_(gy * 4u + (gx + 1u) % 4u, 81u);
            const float c = phm_rand_(((gy + 1u) % 4u) * 4u + gx, 81u), d = phm_rand_(((gy + 1u) % 4u) * 4u + (gx + 1u) % 4u, 81u);
            const float v = sh4der_lerp_(sh4der_lerp_(a, b, fx), sh4der_lerp_(c, d, fx), fy);
            const uint32_t h = phm_hash_(y * 64u + x + 555u);

            phm_put_(tex, 2u, x, y, v > 0.58f ? ((h & 7u) ? PHM_C_SAND : PHM_C_SAND_D) : ((h % 5u) ? PHM_C_GRASS : PHM_C_GRASS_D));
        }
    for (y = 0; y < 32u; y++)
        for (x = 0; x < 32u; x++) {
            const uint32_t h = phm_hash_(y * 32u + x + 777u);

            phm_put_(tex, 3u, x, y, (h % 7u) == 0u ? PHM_C_PEBBLE : (h % 9u) == 0u ? PHM_C_SAND_L : PHM_C_SAND);
        }
    for (y = 0; y < 16u; y++)
        for (x = 0; x < 16u; x++) phm_put_(tex, 4u, x, y, ((y + (x / 5u)) / 2u) & 1u ? PHM_C_SAND_D : PHM_C_SAND);
    for (y = 0; y < 8u; y++)
        for (x = 0; x < 8u; x++) phm_put_(tex, 5u, x, y, ((x + y) & 1u) ? ph_mix(PHM_C_SAND, PHM_C_HAZE, 0.5f) : ph_mix(PHM_C_SAND, PHM_C_HAZE, 0.7f));
    for (l = 6u; l < PHM_LEVELS; l++) sh4der_mipmask_fill(tex, PHM_TEX, l, sh4der_mipmask_565(PHM_C_HAZE));
}

/* the rainbow: each level one colour, with grid lines a quarter of its side apart from 8 x 8 up */
static void phm_make_rainbow_(uint16_t *tex) {
    unsigned l, x, y;

    for (l = 0; l < PHM_LEVELS; l++) {
        const unsigned s = PHM_TEX >> l, g = s / 4u;

        for (y = 0; y < s; y++)
            for (x = 0; x < s; x++)
                phm_put_(tex, l, x, y, s >= 8u && (x % g == 0u || y % g == 0u) ? ph_shade(phm_rainbow[l], 0.45f) & 0xffffffu : phm_rainbow[l]);
    }
}

/* the whispering floor: grass near, then a word, a face, a word and a heart, each at its own distance, then the haze */
static void phm_make_whisper_(uint16_t *tex) {
    static const char *const heart[8] = { "........", ".##..##.", "########", "########", ".######.", "..####..", "...##...", "........" };
    unsigned l, x, y;

    phm_grass_(tex, 0u, 8u);
    phm_grass_(tex, 1u, 4u);
    phm_word_(tex, 1u, "HI", 8u, PHM_C_INK);
    for (y = 0; y < 64u; y++) for (x = 0; x < 64u; x++) phm_put_(tex, 2u, x, y, PHM_C_SKY3);
    phm_word_(tex, 2u, "LOOK", 3u, PHM_C_INK);
    for (y = 0; y < 32u; y++)
        for (x = 0; x < 32u; x++) {
            const float dx = (float)x + 0.5f - 16.0f, dy = (float)y + 0.5f - 16.0f, r2 = dx * dx + dy * dy;
            const float ex = sh4der_abs_(dx) - 5.0f, ey = dy - 4.0f, m2 = dx * dx + (dy + 1.0f) * (dy + 1.0f);
            int ink = r2 < 13.0f * 13.0f;

            if (ex * ex + ey * ey < 4.5f || (dy < -2.0f && m2 > 30.0f && m2 < 64.0f)) ink = 0;   /* eyes, and a smile toward the camera */
            phm_put_(tex, 3u, x, y, ink ? PHM_C_INK : 0xd23a8cu);
        }
    for (y = 0; y < 16u; y++) for (x = 0; x < 16u; x++) phm_put_(tex, 4u, x, y, 0x1f4fd6u);
    phm_word_(tex, 4u, "FAR", 1u, 0xffffffu);
    for (y = 0; y < 8u; y++)
        for (x = 0; x < 8u; x++) phm_put_(tex, 5u, x, 7u - y, heart[y][x] == '#' ? 0xff2e6au : PHM_C_HAZE);
    for (l = 6u; l < PHM_LEVELS; l++) sh4der_mipmask_fill(tex, PHM_TEX, l, sh4der_mipmask_565(PHM_C_HAZE));
}

static int phm_init(void) {
    unsigned s;

    ph_strip_init();
    memset(phm_pic, 0, sizeof phm_pic);
    memset(phm_rain, 0, sizeof phm_rain);
    phm_make_horizon_(phm_pic[0]);
    phm_make_whisper_(phm_pic[1]);
    phm_make_rainbow_(phm_rain);
    for (s = 0; s < SH4DER_MIPMASK_SHAPES; s++) sh4der_mipmask_curve_table(phm_table[s], PHM_CT, s, PHM_SPREAD, SH4DER_MIPMASK_STEPS);
    return 1;
}

/* the RAM copy a look draws from (the rainbow for PHM_LOOK_RAINBOW) */
static inline const uint16_t *phm_pic_of(unsigned look) {
    return look == PHM_LOOK_RAINBOW ? phm_rain : look == PHM_LOOK_WHISPER ? phm_pic[1] : phm_pic[0];
}

/* a rainbow texel's level, or PHM_LEVELS when the colour is none of them */
static inline unsigned phm_level_of(uint16_t c) {
    unsigned l;

    for (l = 0; l < PHM_LEVELS; l++)
        if (c == sh4der_mipmask_565(phm_rainbow[l]) || c == sh4der_mipmask_565(ph_shade(phm_rainbow[l], 0.45f) & 0xffffffu)) return l;
    return PHM_LEVELS;
}

/* ---- the camera ---- */

static void phm_camera_(float t) {
    float s, c, d[3];

    sh4der_sincos_(t * (2.0f * PH_PI / PHM_LOOP_S), &s, &c);
    phm_f.eye[0] = 0.8f * s; phm_f.eye[1] = 4.2f + 0.2f * c; phm_f.eye[2] = 10.0f;
    phm_f.target[0] = 0.3f * s; phm_f.target[1] = 0.0f; phm_f.target[2] = -16.0f;
    sh4der_chase_cam_look(&phm_f.cam, phm_f.eye, phm_f.target, PH_FOCAL);
    sh4der_chase_cam_matrix(&phm_f.cam, &phm_f.mtx);
    d[0] = phm_f.cam.f[0]; d[1] = 0.0f; d[2] = phm_f.cam.f[2];
    sh4der_norm3_(d);
    phm_f.horizon = 240.0f - PH_FOCAL * sh4der_div_(sh4der_dot3_(phm_f.cam.u, d), sh4der_dot3_(phm_f.cam.f, d));
    d[0] = 0.0f; d[2] = -1.0f;               /* the sun, straight down the road */
    phm_f.sun_x = 320.0f + PH_FOCAL * sh4der_div_(sh4der_dot3_(phm_f.cam.r, d), sh4der_dot3_(phm_f.cam.f, d));
    phm_f.fade_k = sh4der_div_(1.0f, phm_f.eye[2] - PHM_FLOOR_Z1 - 20.0f);
}

/* how far into the haze a point at z is: 0 near, 1 at the ground's far edge */
static inline float phm_fade_(float z) {
    float f;

    ph_smooth_((phm_f.eye[2] - z - 20.0f) * phm_f.fade_k, &f);
    return f;
}

static inline sh4der_sqsend_rec_t *phm_add_(unsigned pass, unsigned n) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phm_npoly >= PHM_POLY_MAX || phm_nv + n > PHM_V_MAX) { phm_full++; return NULL; }
    phm_poly[phm_npoly].off = (uint16_t)phm_nv; phm_poly[phm_npoly].n = (uint8_t)n; phm_poly[phm_npoly].pass = (uint8_t)pass;
    phm_npoly++;
    v = &phm_v.src[phm_nv];
    phm_nv += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

static inline int phm_ahead_(const float *p) {
    const float d[3] = { p[0] - phm_f.eye[0], p[1] - phm_f.eye[1], p[2] - phm_f.eye[2] };

    return sh4der_dot3_(d, phm_f.cam.f) > PHM_NEAR_M;
}

/* a world polygon of n corners in one colour (argb, alpha included), skipped when a corner is behind the near plane */
static void phm_poly_(unsigned pass, unsigned n, const float (*p)[3], uint32_t argb) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    for (i = 0; i < n; i++) if (!phm_ahead_(p[i])) return;
    v = phm_add_(pass, n);
    if (!v) return;
    for (i = 0; i < n; i++) { v[i].x = p[i][0]; v[i].y = p[i][1]; v[i].z = p[i][2]; v[i].argb = argb; }
}

/* ---- the ground, the posts ---- */

/* the ground: one texture mapping for every quad, u across and v along, v running with the scroll so the ground moves
   toward the camera; the vertex colour is white and unused (the ground's header shows the texture as it is) */
static void phm_build_floor_(void) {
    const unsigned cols = (unsigned)(2.0f * PHM_FLOOR_X / PHM_QX_M), rows = (unsigned)((PHM_FLOOR_Z0 - PHM_FLOOR_Z1) / PHM_QZ_M + 0.5f);
    unsigned i, j, c;

    for (j = 0; j < rows; j++)
        for (i = 0; i < cols; i++) {
            const float x0 = -PHM_FLOOR_X + PHM_QX_M * (float)i, z0 = PHM_FLOOR_Z0 - PHM_QZ_M * (float)j;
            const float q[4][3] = { { x0, 0.0f, z0 }, { x0 + PHM_QX_M, 0.0f, z0 }, { x0 + PHM_QX_M, 0.0f, z0 - PHM_QZ_M }, { x0, 0.0f, z0 - PHM_QZ_M } };
            sh4der_sqsend_rec_t *v;
            int ok = 1;

            for (c = 0; c < 4u; c++) ok &= phm_ahead_(q[c]);
            if (!ok) continue;
            v = phm_add_(PHM_P_FLOOR, 4u);
            if (!v) return;
            for (c = 0; c < 4u; c++) {
                v[c].x = q[c][0]; v[c].y = 0.0f; v[c].z = q[c][2];
                v[c].u = (q[c][0] + PHM_FLOOR_X) * (1.0f / PHM_TILE_M);
                v[c].v = (PHM_FLOOR_Z0 - q[c][2]) * (1.0f / PHM_TILE_M) + phm_f.scroll;
                v[c].argb = 0xffffffffu;
            }
        }
}

/* a box from (x0, y0, z0) to (x1, y1, z1): its top, its face toward +z and its face toward the road's middle */
static void phm_box_(unsigned pass, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t top, uint32_t side, float fade) {
    const float tq[4][3] = { { x0, y1, z1 }, { x1, y1, z1 }, { x1, y1, z0 }, { x0, y1, z0 } };
    const float fq[4][3] = { { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 } };
    const float xi = x0 > 0.0f ? x0 : x1;
    const float iq[4][3] = { { xi, y0, z0 }, { xi, y0, z1 }, { xi, y1, z1 }, { xi, y1, z0 } };

    phm_poly_(pass, 4u, tq, 0xff000000u | ph_mix(top, PHM_C_HAZE, fade));
    phm_poly_(pass, 4u, fq, 0xff000000u | ph_mix(side, PHM_C_HAZE, fade));
    phm_poly_(pass, 4u, iq, 0xff000000u | ph_mix(ph_shade(side, 0.75f) & 0xffffffu, PHM_C_HAZE, fade));
}

/* the roadside posts, each a dark box with a glowing cap, running toward the camera with the ground */
static void phm_build_posts_(float t) {
    const float span = PHM_POST_GAP * (float)PHM_POSTS, run = PHM_SPEED * t;
    unsigned k, side;

    for (side = 0; side < 2u; side++)
        for (k = 0; k < PHM_POSTS; k++) {
            float d = PHM_POST_GAP * (float)k + 5.0f * (float)side - run;
            float z, x, fade, far;

            d -= span * sh4der_floor_(d * (1.0f / span));
            z = PHM_FLOOR_Z0 - d;
            x = side ? PHM_POST_X : -PHM_POST_X;
            fade = phm_fade_(z);
            ph_smooth_((d - 0.7f * span) * (1.0f / (0.3f * span)), &far);   /* all haze where it wraps round, so no post pops in */
            if (far > fade) fade = far;
            phm_box_(PHM_P_POST, x - 0.15f, 0.0f, z - 0.15f, x + 0.15f, 1.3f, z + 0.15f, PHM_C_POST, PHM_C_POST, fade);
            phm_box_(PHM_P_GLOW, x - 0.17f, 1.3f, z - 0.17f, x + 0.17f, 1.55f, z + 0.17f, PHM_C_CAP, ph_shade(PHM_C_CAP, 0.8f) & 0xffffffu, fade);
        }
}

/* ---- the craft and their beams ---- */

/* craft c's place and heading at t: weaving across the ground, bobbing; fwd its unit heading on the ground, *roll its
   lean into the turn in radians (toward +x while the weave pulls it that way) */
static void phm_craft_at_(unsigned c, float t, float p[3], float fwd[3], float *roll) {
    static const float base_x[PHM_CRAFT] = { -3.0f, 2.8f, 0.2f }, base_z[PHM_CRAFT] = { -1.0f, -6.5f, -13.0f };
    const float w = 2.0f * PH_PI / PHM_LOOP_S * (float)(c + 2u), ph = 1.7f * (float)c;
    float s, co, sb, cb, len;

    sh4der_sincos_(w * t + ph, &s, &co);
    sh4der_sincos_(t * (2.2f + 0.4f * (float)c) + (float)c, &sb, &cb);
    (void)cb;
    p[0] = base_x[c] + 2.2f * s;
    p[1] = 0.55f + 0.08f * sb;
    p[2] = base_z[c] + 1.5f * co;
    fwd[0] = 2.2f * w * co * (1.0f / PHM_SPEED);   /* the weave's sideways speed over the forward speed */
    fwd[1] = 0.0f;
    fwd[2] = -1.0f;
    len = sh4der_recip_pos_(sh4der_sqrt_(fwd[0] * fwd[0] + 1.0f));
    fwd[0] *= len; fwd[2] *= len;
    *roll = PHM_LEAN * (-2.2f * w * w * s);         /* the weave's sideways pull, m/s^2 */
}

/* a point in a craft's frame (across, up, along its heading; scaled by PHM_CRAFT_S) into the world, leant by phm_roll
   about the heading */
static inline void phm_local_(const float p[3], const float fwd[3], float a, float up, float al, float out[3]) {
    float ra, ru;

    a *= PHM_CRAFT_S; up *= PHM_CRAFT_S; al *= PHM_CRAFT_S;
    ra = a * phm_roll[1] + up * phm_roll[0];
    ru = up * phm_roll[1] - a * phm_roll[0];
    out[0] = p[0] - fwd[2] * ra + fwd[0] * al;
    out[1] = p[1] + ru;
    out[2] = p[2] + fwd[0] * ra + fwd[2] * al;
}

/* each craft: a flat wedge with a canopy and two fins, its tail lights and headlamps glowing, its shadow under it,
   and its two beams on the ground ahead (into phm_b) */
static void phm_build_craft_(float t, const phm_dial_t *d) {
    unsigned c, k;

    phm_nbeam = 0u;
    for (c = 0; c < PHM_CRAFT; c++) {
        float p[3], fwd[3], right[3], roll;
        const uint32_t hull = phm_hull[c];

        phm_craft_at_(c, t, p, fwd, &roll);
        sh4der_sincos_(roll, &phm_roll[0], &phm_roll[1]);
        right[0] = -fwd[2]; right[1] = 0.0f; right[2] = fwd[0];
        phm_craft[c][0] = p[0]; phm_craft[c][1] = p[1]; phm_craft[c][2] = p[2];
        {
            /* the corners: back (toward the camera) at along -1.2, the nose at +1.6 */
            static const float hb[6][3] = {        /* across, up, along */
                { -0.85f, 0.0f, -1.2f }, { 0.85f, 0.0f, -1.2f }, { 0.85f, 0.42f, -1.2f }, { -0.85f, 0.42f, -1.2f },
                { -0.22f, 0.12f, 1.6f }, { 0.22f, 0.12f, 1.6f },
            };
            float w[6][3], q[4][3];
            unsigned i;

            for (i = 0; i < 6u; i++) phm_local_(p, fwd, hb[i][0], hb[i][1], hb[i][2], w[i]);
            memcpy(q[0], w[3], sizeof q[0]); memcpy(q[1], w[2], sizeof q[0]); memcpy(q[2], w[5], sizeof q[0]); memcpy(q[3], w[4], sizeof q[0]);
            phm_poly_(PHM_P_CRAFT, 4u, (const float (*)[3])q, 0xff000000u | hull);                                   /* the deck */
            memcpy(q[0], w[0], sizeof q[0]); memcpy(q[1], w[1], sizeof q[0]); memcpy(q[2], w[2], sizeof q[0]); memcpy(q[3], w[3], sizeof q[0]);
            phm_poly_(PHM_P_CRAFT, 4u, (const float (*)[3])q, 0xff000000u | (ph_shade(hull, 0.45f) & 0xffffffu));   /* the back */
            memcpy(q[0], w[0], sizeof q[0]); memcpy(q[1], w[3], sizeof q[0]); memcpy(q[2], w[4], sizeof q[0]);
            phm_poly_(PHM_P_CRAFT, 3u, (const float (*)[3])q, 0xff000000u | (ph_shade(hull, 0.7f) & 0xffffffu));    /* the sides */
            memcpy(q[0], w[1], sizeof q[0]); memcpy(q[1], w[2], sizeof q[0]); memcpy(q[2], w[5], sizeof q[0]);
            phm_poly_(PHM_P_CRAFT, 3u, (const float (*)[3])q, 0xff000000u | (ph_shade(hull, 0.6f) & 0xffffffu));
            memcpy(q[0], w[0], sizeof q[0]); memcpy(q[1], w[1], sizeof q[0]); memcpy(q[2], w[5], sizeof q[0]); memcpy(q[3], w[4], sizeof q[0]);
            phm_poly_(PHM_P_CRAFT, 4u, (const float (*)[3])q, 0xff000000u | (ph_shade(hull, 0.3f) & 0xffffffu));   /* the belly */
        }
        {
            float a[3], b[3], e[3], f[3];
            float q[4][3];

            phm_local_(p, fwd, -0.35f, 0.42f, -0.7f, a); phm_local_(p, fwd, 0.35f, 0.42f, -0.7f, b);   /* the canopy */
            phm_local_(p, fwd, 0.0f, 0.68f, -0.4f, e); phm_local_(p, fwd, 0.0f, 0.3f, 0.6f, f);
            memcpy(q[0], a, sizeof a); memcpy(q[1], b, sizeof b); memcpy(q[2], e, sizeof e);
            phm_poly_(PHM_P_CRAFT, 3u, (const float (*)[3])q, 0xff1b1530u);
            memcpy(q[0], b, sizeof b); memcpy(q[1], f, sizeof f); memcpy(q[2], e, sizeof e);
            phm_poly_(PHM_P_CRAFT, 3u, (const float (*)[3])q, 0xff3e2f6au);
            for (k = 0; k < 2u; k++) {            /* the fins */
                const float s = k ? 1.0f : -1.0f;

                phm_local_(p, fwd, 0.75f * s, 0.42f, -1.2f, a); phm_local_(p, fwd, 0.75f * s, 0.42f, -0.4f, b);
                phm_local_(p, fwd, 0.8f * s, 0.95f, -1.3f, e);
                memcpy(q[0], a, sizeof a); memcpy(q[1], b, sizeof b); memcpy(q[2], e, sizeof e);
                phm_poly_(PHM_P_CRAFT, 3u, (const float (*)[3])q, 0xff000000u | (ph_shade(hull, 0.85f) & 0xffffffu));
                phm_local_(p, fwd, 0.62f * s - 0.13f, 0.12f, -1.215f, a); phm_local_(p, fwd, 0.62f * s + 0.13f, 0.12f, -1.215f, b);   /* a tail light */
                phm_local_(p, fwd, 0.62f * s + 0.13f, 0.3f, -1.215f, e); phm_local_(p, fwd, 0.62f * s - 0.13f, 0.3f, -1.215f, f);
                memcpy(q[0], a, sizeof a); memcpy(q[1], b, sizeof b); memcpy(q[2], e, sizeof e); memcpy(q[3], f, sizeof f);
                phm_poly_(PHM_P_GLOW, 4u, (const float (*)[3])q, 0xff000000u | PHM_C_TAIL);
            }
        }
        {
            float q[8][3];                        /* the shadow: an octagon on the ground under the hull */

            for (k = 0; k < 8u; k++) {
                float s, co;

                sh4der_sincos_((float)k * (PH_PI / 4.0f), &s, &co);
                phm_local_(p, fwd, 1.0f * co, 0.0f, 1.5f * s + 0.2f, q[k]);
                q[k][1] = 0.01f;
            }
            phm_poly_(PHM_P_SHADOW, 8u, (const float (*)[3])q, PHM_C_SHADOW);
        }
        for (k = 0; k < PHM_LAMPS; k++) {         /* the beams, from under the nose's two lamps */
            const float s = k ? 1.0f : -1.0f;
            float apex[3];

            phm_local_(p, fwd, 0.3f * s, 0.0f, 1.3f, apex);
            apex[1] = PHM_BEAM_LIFT;
            if (d->beams && phm_ahead_(apex) &&
                sh4der_mipmask_beam(&phm_b.src[phm_nbeam * 4u], apex, fwd, right, PHM_REACH_M, PHM_BEAM_NEAR, PHM_SPREAD,
                                    0xc8000000u | PHM_C_BEAM)) {
                phm_bpoly[phm_nbeam].off = (uint16_t)(phm_nbeam * 4u); phm_bpoly[phm_nbeam].n = 4u; phm_bpoly[phm_nbeam].pass = 0u;
                phm_nbeam++;
            }
            {
                float a[3], b[3], e[3], f[3], q[4][3];   /* the headlamp */

                phm_local_(p, fwd, 0.3f * s - 0.1f, 0.06f, 1.55f, a); phm_local_(p, fwd, 0.3f * s + 0.1f, 0.06f, 1.55f, b);
                phm_local_(p, fwd, 0.3f * s + 0.1f, 0.18f, 1.55f, e); phm_local_(p, fwd, 0.3f * s - 0.1f, 0.18f, 1.55f, f);
                memcpy(q[0], a, sizeof a); memcpy(q[1], b, sizeof b); memcpy(q[2], e, sizeof e); memcpy(q[3], f, sizeof f);
                phm_poly_(PHM_P_GLOW, 4u, (const float (*)[3])q, 0xff000000u | PHM_C_LAMP);
            }
        }
    }
    phm_roll[0] = 0.0f; phm_roll[1] = 1.0f;
}

/* ---- the sky ---- */

/* the sky in screen-space bands, the sun sitting on the horizon, and flat-topped mesas either side of it */
static void phm_build_sky_(void) {
    static const uint32_t band[5] = { PHM_C_HAZE, PHM_C_SKY1, PHM_C_SKY2, PHM_C_SKY3, PHM_C_SKY4 };
    static const float edge[6] = { 0.0f, 22.0f, 58.0f, 120.0f, 210.0f, 900.0f };
    const float h = phm_f.horizon, z = 2.0f * PH_BG_Z;
    sh4der_sqsend_rec_t *v;
    unsigned b;

    for (b = 0; b < 5u; b++) {
        const float y1 = h - edge[b], y0 = h - edge[b + 1u];

        if (y1 <= -8.0f) break;
        v = phm_add_(PHM_P_SKY, 4u);
        if (!v) return;
        v[0].x = -8.0f;  v[0].y = y0 < -8.0f ? -8.0f : y0;
        v[1].x = 648.0f; v[1].y = v[0].y;
        v[2].x = 648.0f; v[2].y = y1;
        v[3].x = -8.0f;  v[3].y = y1;
        v[0].z = v[1].z = v[2].z = v[3].z = z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | band[b];
    }
    v = phm_add_(PHM_P_SKY, 4u);             /* under the horizon, behind the ground's far edge */
    if (!v) return;
    v[0].x = -8.0f; v[0].y = h; v[1].x = 648.0f; v[1].y = h; v[2].x = 648.0f; v[2].y = 488.0f; v[3].x = -8.0f; v[3].y = 488.0f;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | PHM_C_HAZE;
    for (b = 0; b < 8u; b++) {               /* the mesas: a flat top and sloped sides, two shades */
        const float cx = phm_f.sun_x - 320.0f + (b < 4u ? 20.0f : 410.0f) + 58.0f * (float)(b & 3u) + 20.0f * phm_rand_(b, 91u);
        const float w = 22.0f + 26.0f * phm_rand_(b, 92u), top = h - 10.0f - 22.0f * phm_rand_(b, 93u), base = h + 1.0f;
        const uint32_t col = ph_mix(PHM_C_MESA, PHM_C_HAZE, 0.15f + 0.3f * phm_rand_(b, 94u));

        v = phm_add_(PHM_P_MESA, 4u);
        if (!v) return;
        v[0].x = cx - w - 14.0f; v[0].y = base;
        v[1].x = cx - w;         v[1].y = top;
        v[2].x = cx + w;         v[2].y = top;
        v[3].x = cx + w + 14.0f; v[3].y = base;
        v[0].z = v[1].z = v[2].z = v[3].z = (3.0f + 0.1f * (float)b) * PH_BG_Z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | col;
        v = phm_add_(PHM_P_MESA, 3u);        /* the shaded flank */
        if (!v) return;
        v[0].x = cx + w * 0.35f; v[0].y = top; v[1].x = cx + w; v[1].y = top; v[2].x = cx + w + 14.0f; v[2].y = base;
        v[0].z = v[1].z = v[2].z = (3.05f + 0.1f * (float)b) * PH_BG_Z;
        v[0].argb = v[1].argb = v[2].argb = 0xff000000u | ph_shade(col, 0.72f);
    }
    (void)sh4der_negative_iris(phm_sun, PHM_SUN_SIDES, phm_f.sun_x, h + 4.0f, 44.0f,
                               2.5f * PH_BG_Z, 0xff000000u | PHM_C_SUN);
}

/* the frame at time t: the camera, the ground, the posts and the craft (world, the first phm_nv_world records; the
   beams in phm_b), then the sky (screen space) */
static void phm_build(float t, const phm_dial_t *d) {
    const float run = PHM_SPEED * t * (1.0f / PHM_TILE_M);

    phm_npoly = phm_nv = phm_full = 0u;
    phm_f.scroll = run - sh4der_floor_(run);
    phm_camera_(t);
    phm_build_floor_();
    phm_build_posts_(t);
    phm_build_craft_(t, d);
    phm_nv_world = phm_nv;
    phm_build_sky_();
}

static void phm_after_project(void) {
    unsigned i;

    for (i = phm_nv_world; i < phm_nv; i++) phm_v.scr[i] = phm_v.src[i];
}

/* ---- the check ---- */

/* the cases: a floor under the rainbow at bias 1.00; the same floor's mapping turned 30 degrees at bias 0.50; the
   slatted beam's table through a beam in perspective */
enum { PHM_CK_FLOOR, PHM_CK_TURNED, PHM_CK_BEAM, PHM_CK_N };

static inline float phm_ck_q_(unsigned ck, float y) {
    const float qt = ck == PHM_CK_BEAM ? PHM_CK_BQT : PHM_CK_QT, qb = ck == PHM_CK_BEAM ? PHM_CK_BQB : PHM_CK_QB;

    return qt + (qb - qt) * y * (1.0f / (float)PHM_CK_H);
}

/* the mip bias code a case draws with */
static inline unsigned phm_ck_bias(unsigned ck) { return ck == PHM_CK_TURNED ? 2u : SH4DER_MIPMASK_BIAS_ONE; }

/* a case's u and v at screen place (x, y) of the target: a floor seen in perspective (u across, v = SV / q), or a
   beam whose far end spans the target's top row and whose lamp sits at the bottom middle */
static inline void phm_ck_uv_(unsigned ck, float x, float y, float *u, float *v) {
    const float q = phm_ck_q_(ck, y), iq = sh4der_recip_pos_(q);

    if (ck == PHM_CK_BEAM) {
        const float a = 1.0f / (1.0f / PHM_CK_BQT - 1.0f / PHM_CK_BQB);

        *u = 0.5f + (x - 0.5f * (float)PHM_CK_W) * (0.5f * PHM_CK_BQT / (0.5f * (float)PHM_CK_W)) * iq;
        *v = a * iq - a * (1.0f / PHM_CK_BQB);
    } else {
        const float fx = (x - 0.5f * (float)PHM_CK_W) * PHM_CK_SU * iq, fz = PHM_CK_SV * iq;
        const float cs = ck == PHM_CK_TURNED ? 0.8660254f : 1.0f, sn = ck == PHM_CK_TURNED ? 0.5f : 0.0f;

        *u = cs * fx - sn * fz + 0.37f;
        *v = sn * fx + cs * fz + 0.13f;
    }
}

/* the case's quad over the whole target, four screen records in strip order (top left, top right, bottom left, bottom
   right; the last ended) */
static void phm_ck_quad(unsigned ck, sh4der_sqsend_rec_t r[4]) {
    unsigned i;

    for (i = 0; i < 4u; i++) {
        const float x = (i & 1u) ? (float)PHM_CK_W : 0.0f, y = (i & 2u) ? (float)PHM_CK_H : 0.0f;

        r[i].flags = i == 3u ? 0xf0000000u : PH_CMD_VERTEX;
        r[i].x = x; r[i].y = y; r[i].z = phm_ck_q_(ck, y);
        phm_ck_uv_(ck, x, y, &r[i].u, &r[i].v);
        r[i].argb = 0xffffffffu; r[i].oargb = 0u;
    }
}

/* a floor case's K for each of its quad's two triangles (the strip's first, corners 0 1 2, and its second, 1 2 3):
   one value per polygon, worked out once per read-back */
static inline void phm_ck_k(unsigned ck, const sh4der_sqsend_rec_t r[4], float k[2]) {
    k[0] = sh4der_mipmask_k(&r[0], &r[1], &r[2], PHM_TEX, phm_ck_bias(ck));
    k[1] = sh4der_mipmask_k(&r[1], &r[2], &r[3], PHM_TEX, phm_ck_bias(ck));
}

/* the floor cases: pixel (x, y)'s expected level by the chip's rule, from the K of the triangle that holds it (k from
   phm_ck_k); *close is 1 when D is within PHM_CK_CLOSE steps of a level's edge (too close to call) */
static unsigned phm_ck_level(unsigned ck, const float k[2], unsigned x, unsigned y, int *close) {
    const float px = (float)x + 0.5f, py = (float)y + 0.5f;
    const int second = px * (1.0f / (float)PHM_CK_W) + py * (1.0f / (float)PHM_CK_H) > 1.0f;
    const float d = sh4der_mipmask_d(k[second], phm_ck_q_(ck, py));
    unsigned m, e = sh4der_mipmask_level(d, 0u, &m);

    /* the levels change where D doubles past 2: just above one of those (e from 1 up), or just under the next */
    *close = d >= 1.0f && ((e >= 1u && e < PHM_LEVELS && m <= 128u + PHM_CK_CLOSE) || (e + 1u < PHM_LEVELS && m >= 255u - PHM_CK_CLOSE));
    return e < PHM_LEVELS ? e : PHM_LEVELS - 1u;
}

/* the beam case: pixel (x, y)'s expected texel value; alt[] the other values it may read instead, from the neighbours
   whose side its place is within PHM_CK_EDGE of (*nalt of them, 0 inside a texel or where the neighbours match) */
static uint16_t phm_ck_beam_pixel(unsigned x, unsigned y, uint16_t alt[3], unsigned *nalt) {
    const uint16_t *tab = phm_table[PHM_CK_SHAPE];
    float u, v, fu, fv;
    int i, j, di = 0, dj = 0;

    phm_ck_uv_(PHM_CK_BEAM, (float)x + 0.5f, (float)y + 0.5f, &u, &v);
    fu = sh4der_clamp_(u, 0.0f, 0.99999f) * (float)PHM_CT;
    fv = sh4der_clamp_(v, 0.0f, 0.99999f) * (float)PHM_CT;
    i = (int)fu; j = (int)fv;
    if (fu - (float)i < PHM_CK_EDGE && i > 0) di = -1;
    if ((float)(i + 1) - fu < PHM_CK_EDGE && i + 1 < (int)PHM_CT) di = 1;
    if (fv - (float)j < PHM_CK_EDGE && j > 0) dj = -1;
    if ((float)(j + 1) - fv < PHM_CK_EDGE && j + 1 < (int)PHM_CT) dj = 1;
    {
        const uint16_t want = tab[sh4der_mipmask_twiddle((unsigned)i, (unsigned)j)];
        uint16_t c;

        *nalt = 0u;
        if (di && (c = tab[sh4der_mipmask_twiddle((unsigned)(i + di), (unsigned)j)]) != want) alt[(*nalt)++] = c;
        if (dj && (c = tab[sh4der_mipmask_twiddle((unsigned)i, (unsigned)(j + dj))]) != want) alt[(*nalt)++] = c;
        if (di && dj && (c = tab[sh4der_mipmask_twiddle((unsigned)(i + di), (unsigned)(j + dj))]) != want) alt[(*nalt)++] = c;
        return want;
    }
}

#endif /* PH_MIP_H */
