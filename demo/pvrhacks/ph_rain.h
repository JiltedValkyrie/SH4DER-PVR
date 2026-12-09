/* SH4DER-PVR demo: the PVR hacks disc's sixth scene (rain on a frozen pond at dusk), no KallistiOS in it

   demo/pvrhacks/ph_rain.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   Rain falls on a frozen pond under a dusk sky, a line of pines on the far shore. Every drop leaves a set of ripples
   that runs out from where it landed and fades. Each set is one disc lying on the ice, textured with one fixed pattern
   of rings stored as bump directions (include/sh4der_ripple.h): the PVR's bump unit draws the waves, and the drop's age
   picks the one number, Q, that moves them out. The SH-4 sets only the disc's vertex alphas: the band of ripples that
   travels out from the middle.

   This file holds the pond's ice texture, the drops, the discs, the floor, the sky and the pines, and the expected result of
   the check: one texel row of the pattern under 32 values of Q. ph_s6.c draws it; test/ph_rain_test.c checks it on
   the host. */

#ifndef PH_RAIN_H
#define PH_RAIN_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_ripple.h"
#include "sh4der_chase.h"
#include "sh4der_sqsend.h"

#define PHR_TW        SH4DER_RIPPLE_TEX     /* the ripple patterns' side */
#define PHR_SHORT_WAVE 3.0f                 /* the aliasing dial's pattern: a wave every 3 texels */
#define PHR_TEX_N     (SH4DER_RIPPLE_PATTERNS + 1u)   /* the four patterns and the short wave */
#define PHR_IT        128u                  /* the ice texture's side */
#define PHR_CRACKS    18u                   /* the ice's plates per tile */
#define PHR_LOOP_S    40.0f                 /* the camera's sway repeats */
#define PHR_PERIOD    0.16f                 /* seconds between drops */
#define PHR_LIFE      1.4f                  /* a drop's ripples last */
#define PHR_FALL      0.22f                 /* a drop's streak shows this long before it lands */
#define PHR_FALL_M    3.5f                  /* and falls this far */
#define PHR_DROPS     10u                   /* ripple sets alive at once, at most */
#define PHR_STREAKS   3u                    /* streaks in the air at once, at most */
#define PHR_TILE_M    9.0f                  /* one copy of the ice texture on the floor */
#define PHR_Q_M       6.0f                  /* the floor's quads */
#define PHR_FLOOR_X   48.0f
#define PHR_FLOOR_Z0  8.0f
#define PHR_FLOOR_Z1  (-88.0f)
#define PHR_NEAR_M    0.3f
#define PHR_LIFT_M    0.01f                 /* the discs lie this far over the ice */
#define PHR_ROW       (PHR_TW / 2u)         /* the check's texel row: through the middle */
#define PHR_CK_ROWS   32u                   /* the check's values of Q, one target row each, Q = 8 x row */

/* the look: black ice with pale cracks, pale cyan ripples, a dusk sky over dark pines */
#define PHR_C_ICE_D   0x0b1a2au
#define PHR_C_ICE_M   0x1d3550u
#define PHR_C_FROST   0x8fb3cfu
#define PHR_C_CRACK   0x9cb8cfu
#define PHR_C_RIPPLE  0xa8ecffu
#define PHR_C_STREAK  0x8fa8c0u
#define PHR_C_SKY0    0x232c4au             /* the top of the sky */
#define PHR_C_SKY1    0x3d4766u
#define PHR_C_SKY2    0x6c6f8eu
#define PHR_C_SKY3    0xa597a6u             /* the horizon, the haze */
#define PHR_C_PINE    0x1a2230u

enum { PHR_P_SKY, PHR_P_PINE, PHR_P_FLOOR, PHR_P_STREAK, PHR_P_N };

typedef struct {
    float speed;                            /* waves per second; below 0 inward */
    float h;                                /* contrast, 0 .. 1 */
    unsigned pattern;                       /* SH4DER_RIPPLE_* */
    int band;                               /* 0: the whole disc, no travelling band */
    int point;                              /* point sampled, the short-wave pattern */
} phr_dial_t;

#define PHR_V_MAX     2048u
#define PHR_POLY_MAX  512u
#define PHR_RV_MAX    (PHR_DROPS * SH4DER_RIPPLE_VERTS)
#define PHR_RP_MAX    (PHR_DROPS * SH4DER_RIPPLE_CELLS)
#define PHR_RS_MAX    (PHR_DROPS * (SH4DER_RIPPLE_SECTORS * 3u + (SH4DER_RIPPLE_CELLS - SH4DER_RIPPLE_SECTORS) * 4u))

static uint16_t phr_tex[PHR_TEX_N][PHR_TW * PHR_TW] __attribute__((aligned(32)));   /* twiddled bump texels */
static uint16_t phr_ice[PHR_IT * PHR_IT] __attribute__((aligned(32)));               /* twiddled RGB565 */
static struct { sh4der_sqsend_rec_t src[PHR_V_MAX]; sh4der_sqsend_rec_t gap; sh4der_sqsend_rec_t scr[PHR_V_MAX]; } phr_v;
static ph_poly_t phr_poly[PHR_POLY_MAX];
static unsigned  phr_npoly, phr_nv, phr_nv_world, phr_full;
/* the discs: their grids in the world, projected, then each cell's corners copied out in order for ph_send */
static struct { sh4der_sqsend_rec_t src[PHR_RV_MAX]; sh4der_sqsend_rec_t gap; sh4der_sqsend_rec_t scr[PHR_RV_MAX]; } phr_g;
static sh4der_sqsend_rec_t phr_rs[PHR_RS_MAX] __attribute__((aligned(32)));
static ph_poly_t phr_rpoly[PHR_RP_MAX];
static unsigned  phr_ndisc, phr_nrpoly;
static struct { float x, z, r, age; uint32_t word; } phr_drop[PHR_DROPS];
static struct { float eye[3], target[3], horizon; sh4der_chase_cam_t cam; shz_mat4x4_t mtx; } phr_f;

static inline uint32_t phr_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float phr_rand_(uint32_t k, uint32_t salt) { return (float)(phr_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

static inline uint16_t phr_565_(uint32_t rgb) {
    return (uint16_t)((((rgb >> 16) & 255u) >> 3) << 11 | (((rgb >> 8) & 255u) >> 2) << 5 | ((rgb & 255u) >> 3));
}

/* the shortest way across a tile of side s */
static inline float phr_wrap_d_(float d, float s) { return d - s * sh4der_floor_(d * sh4der_div_(1.0f, s) + 0.5f); }

/* ---- set up: the patterns and the ice ---- */

/* the ice: plates of dark ice with pale cracks between them and frost along the cracks, tiling; the plates from
   PHR_CRACKS points, each pixel's two nearest */
static void phr_make_ice_(void) {
    float px[PHR_CRACKS], py[PHR_CRACKS], shade[PHR_CRACKS];
    unsigned i, x, y;

    for (i = 0; i < PHR_CRACKS; i++) {
        px[i] = phr_rand_(i, 31u) * (float)PHR_IT;
        py[i] = phr_rand_(i, 32u) * (float)PHR_IT;
        shade[i] = phr_rand_(i, 33u);
    }
    for (y = 0; y < PHR_IT; y++)
        for (x = 0; x < PHR_IT; x++) {
            float d1 = 1e9f, d2 = 1e9f, gap, frost;
            unsigned near = 0u;
            uint32_t c;

            for (i = 0; i < PHR_CRACKS; i++) {
                const float dx = phr_wrap_d_((float)x + 0.5f - px[i], (float)PHR_IT), dy = phr_wrap_d_((float)y + 0.5f - py[i], (float)PHR_IT);
                const float d = sh4der_len2_(dx, dy);

                if (d < d1) { d2 = d1; d1 = d; near = i; }
                else if (d < d2) d2 = d;
            }
            gap = sh4der_sqrt_(d2) - sh4der_sqrt_(d1);
            ph_smooth_(1.0f - gap * (1.0f / 7.0f), &frost);
            c = ph_mix(PHR_C_ICE_D, PHR_C_ICE_M, 0.25f + 0.6f * shade[near]);
            c = ph_mix(c, PHR_C_FROST, 0.25f * frost);
            if (gap < 0.8f) c = ph_mix(PHR_C_CRACK, c, gap * (1.0f / 0.8f));
            if ((phr_hash_(y * PHR_IT + x + 77u) & 255u) < 3u) c = ph_mix(c, PHR_C_FROST, 0.6f);   /* bubbles */
            phr_ice[sh4der_normalmap_twiddle(x, y)] = phr_565_(c);
        }
}

static int phr_init(void) {
    unsigned p;

    ph_strip_init();
    for (p = 0; p < SH4DER_RIPPLE_PATTERNS; p++) sh4der_ripple_texels(phr_tex[p], PHR_TW, p, SH4DER_RIPPLE_WAVE);
    sh4der_ripple_texels(phr_tex[SH4DER_RIPPLE_PATTERNS], PHR_TW, SH4DER_RIPPLE_CIRCLES, PHR_SHORT_WAVE);
    phr_make_ice_();
    return 1;
}

/* the pattern a dial draws with */
static inline unsigned phr_tex_of(const phr_dial_t *d) { return d->point ? SH4DER_RIPPLE_PATTERNS : d->pattern % SH4DER_RIPPLE_PATTERNS; }

/* ---- the camera ---- */

static void phr_camera_(float t) {
    float s, c, d[3];

    sh4der_sincos_(t * (2.0f * PH_PI / PHR_LOOP_S), &s, &c);
    phr_f.eye[0] = 2.0f * s; phr_f.eye[1] = 2.6f + 0.15f * c; phr_f.eye[2] = 9.0f;
    phr_f.target[0] = 0.6f * s; phr_f.target[1] = 0.0f; phr_f.target[2] = -7.0f;
    sh4der_chase_cam_look(&phr_f.cam, phr_f.eye, phr_f.target, PH_FOCAL);
    sh4der_chase_cam_matrix(&phr_f.cam, &phr_f.mtx);
    d[0] = phr_f.cam.f[0]; d[1] = 0.0f; d[2] = phr_f.cam.f[2];
    sh4der_norm3_(d);
    phr_f.horizon = 240.0f - PH_FOCAL * sh4der_dot3_(phr_f.cam.u, d) / sh4der_dot3_(phr_f.cam.f, d);
}

/* how far into the haze a floor point at z is: 0 near, 1 at the floor's far edge */
static inline float phr_fade_(float z) {
    float f;

    ph_smooth_((phr_f.eye[2] - z - 10.0f) * (1.0f / (phr_f.eye[2] - PHR_FLOOR_Z1 - 10.0f)), &f);
    return f;
}

static inline sh4der_sqsend_rec_t *phr_add_(unsigned pass, unsigned n) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phr_npoly >= PHR_POLY_MAX || phr_nv + n > PHR_V_MAX) { phr_full++; return NULL; }
    phr_poly[phr_npoly].off = (uint16_t)phr_nv; phr_poly[phr_npoly].n = (uint8_t)n; phr_poly[phr_npoly].pass = (uint8_t)pass;
    phr_npoly++;
    v = &phr_v.src[phr_nv];
    phr_nv += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

static inline int phr_ahead_(const float *p) {
    const float d[3] = { p[0] - phr_f.eye[0], p[1] - phr_f.eye[1], p[2] - phr_f.eye[2] };

    return sh4der_dot3_(d, phr_f.cam.f) > PHR_NEAR_M;
}

/* ---- the drops ---- */

/* drop i: where it lands, its size, when */
static inline void phr_drop_at_(uint32_t i, float *x, float *z, float *r) {
    *z = -0.5f - phr_rand_(i, 42u) * 15.0f;
    *x = (phr_rand_(i, 41u) - 0.5f) * 0.7f * (PHR_FLOOR_Z0 + 1.0f - *z);   /* inside the view at its distance */
    *r = 1.3f + 1.3f * phr_rand_(i, 43u);
}

/* the drops alive at t, their discs, and the streaks of the ones about to land */
static void phr_build_drops_(float t, const phr_dial_t *d) {
    const int last = (int)sh4der_floor_(t * (1.0f / PHR_PERIOD));
    int i;

    phr_ndisc = 0u;
    for (i = last; i >= 0 && phr_ndisc < PHR_DROPS; i--) {
        const float age = t - (float)i * PHR_PERIOD;
        float x, z, r, fade;
        const float *eye = phr_f.eye;

        if (age >= PHR_LIFE) break;
        phr_drop_at_((uint32_t)i, &x, &z, &r);
        {
            const float rim[3] = { x, 0.0f, z + r }, ctr[3] = { x, 0.0f, z };

            (void)eye;
            if (!phr_ahead_(rim) || !phr_ahead_(ctr)) continue;
        }
        fade = 1.0f - age * (1.0f / PHR_LIFE);
        fade = (1.0f - fade * fade) < 1.0f ? fade * (2.0f - fade) : 0.0f;   /* 1 - (age / life)^2 */
        fade *= 1.0f - phr_fade_(z);
        phr_drop[phr_ndisc].x = x; phr_drop[phr_ndisc].z = z; phr_drop[phr_ndisc].r = r; phr_drop[phr_ndisc].age = age;
        phr_drop[phr_ndisc].word = sh4der_ripple_word(d->h, sh4der_ripple_q(age, d->speed));
        {
            const float c[3] = { x, PHR_LIFT_M, z }, au[3] = { r, 0.0f, 0.0f }, av[3] = { 0.0f, 0.0f, -r };

            sh4der_ripple_disc(&phr_g.src[phr_ndisc * SH4DER_RIPPLE_VERTS], c, au, av, age * (1.0f / PHR_LIFE),
                               d->band ? SH4DER_RIPPLE_WIDTH : 0.0f, fade, PHR_C_RIPPLE, phr_drop[phr_ndisc].word);
        }
        phr_ndisc++;
    }
    for (i = last + 1; i <= last + (int)PHR_STREAKS; i++) {   /* the streaks: drops still falling */
        const float age = t - (float)i * PHR_PERIOD;
        float x, z, r, top, k;
        sh4der_sqsend_rec_t *v;
        unsigned c;

        if (age < -PHR_FALL) break;
        phr_drop_at_((uint32_t)i, &x, &z, &r);
        top = -age * (PHR_FALL_M / PHR_FALL);
        {
            const float p[3] = { x, top, z };

            if (!phr_ahead_(p)) continue;
        }
        v = phr_add_(PHR_P_STREAK, 4u);
        if (!v) return;
        k = 0.02f;
        for (c = 0; c < 4u; c++) {
            const float side = (c == 0u || c == 3u) ? -k : k, y = (c < 2u) ? top + 0.7f : top;

            v[c].x = x + side * phr_f.cam.r[0];
            v[c].y = y;
            v[c].z = z + side * phr_f.cam.r[2];
            v[c].argb = ((c < 2u) ? 0x00000000u : 0x90000000u) | PHR_C_STREAK;
        }
    }
}

/* ---- the floor, the sky and the pines ---- */

static void phr_build_floor_(void) {
    const unsigned cols = (unsigned)(2.0f * PHR_FLOOR_X / PHR_Q_M), rows = (unsigned)((PHR_FLOOR_Z0 - PHR_FLOOR_Z1) / PHR_Q_M);
    unsigned i, j, c;

    for (j = 0; j < rows; j++)
        for (i = 0; i < cols; i++) {
            const float x0 = -PHR_FLOOR_X + PHR_Q_M * (float)i, z0 = PHR_FLOOR_Z0 - PHR_Q_M * (float)j;
            const float q[4][3] = { { x0, 0.0f, z0 }, { x0 + PHR_Q_M, 0.0f, z0 }, { x0 + PHR_Q_M, 0.0f, z0 - PHR_Q_M }, { x0, 0.0f, z0 - PHR_Q_M } };
            sh4der_sqsend_rec_t *v;
            int ok = 1;

            for (c = 0; c < 4u; c++) ok &= phr_ahead_(q[c]);
            if (!ok) continue;
            v = phr_add_(PHR_P_FLOOR, 4u);
            if (!v) return;
            for (c = 0; c < 4u; c++) {
                const float fade = phr_fade_(q[c][2]);

                v[c].x = q[c][0]; v[c].y = 0.0f; v[c].z = q[c][2];
                v[c].u = (q[c][0] + PHR_FLOOR_X) * (1.0f / PHR_TILE_M);
                v[c].v = (PHR_FLOOR_Z0 - q[c][2]) * (1.0f / PHR_TILE_M);
                v[c].argb = 0xff000000u | ph_mix(0xffffffu, 0x000000u, fade);
                v[c].oargb = 0xff000000u | ph_mix(0x000000u, PHR_C_SKY3, fade);
            }
        }
}

/* the sky as screen-space bands just in front of the background, and the pines along the horizon */
static void phr_build_sky_(void) {
    static const uint32_t band[4] = { PHR_C_SKY3, PHR_C_SKY2, PHR_C_SKY1, PHR_C_SKY0 };
    static const float edge[5] = { 0.0f, 30.0f, 80.0f, 160.0f, 900.0f };
    const float h = phr_f.horizon, z = 2.0f * PH_BG_Z;
    sh4der_sqsend_rec_t *v;
    unsigned b;

    for (b = 0; b < 4u; b++) {
        const float y1 = h - edge[b], y0 = h - edge[b + 1u];

        if (y1 <= -8.0f) break;
        v = phr_add_(PHR_P_SKY, 4u);
        if (!v) return;
        v[0].x = -8.0f;  v[0].y = y0 < -8.0f ? -8.0f : y0;
        v[1].x = 648.0f; v[1].y = v[0].y;
        v[2].x = 648.0f; v[2].y = y1;
        v[3].x = -8.0f;  v[3].y = y1;
        v[0].z = v[1].z = v[2].z = v[3].z = z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | band[b];
    }
    v = phr_add_(PHR_P_SKY, 4u);             /* under the horizon, behind the floor's far edge */
    if (!v) return;
    v[0].x = -8.0f; v[0].y = h; v[1].x = 648.0f; v[1].y = h; v[2].x = 648.0f; v[2].y = 488.0f; v[3].x = -8.0f; v[3].y = 488.0f;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | PHR_C_SKY3;
    for (b = 0; b < 44u; b++) {              /* each pine: two tiers, a little haze on the far ones */
        const float x = -10.0f + (float)b * 15.4f + 8.0f * phr_rand_(b, 51u), tall = 10.0f + 16.0f * phr_rand_(b, 52u);
        const float w = 0.32f * tall + 1.5f, base = h + 2.0f;
        const uint32_t col = 0xff000000u | ph_mix(PHR_C_PINE, PHR_C_SKY2, 0.35f * phr_rand_(b, 53u));
        unsigned k;

        for (k = 0; k < 2u; k++) {
            const float y0 = base - (float)k * 0.45f * tall, y1 = base - tall * (k ? 1.0f : 0.62f), ww = w * (k ? 0.7f : 1.0f);

            v = phr_add_(PHR_P_PINE, 3u);
            if (!v) return;
            v[0].x = x - ww; v[0].y = y0;
            v[1].x = x;      v[1].y = y1;
            v[2].x = x + ww; v[2].y = y0;
            v[0].z = v[1].z = v[2].z = 3.0f * PH_BG_Z;
            v[0].argb = v[1].argb = v[2].argb = col;
        }
    }
}

/* the frame at time t: the camera, the drops' discs (phr_g.src), the floor and the streaks (world, the first
   phr_nv_world records), then the sky and the pines (screen space) */
static void phr_build(float t, const phr_dial_t *d) {
    phr_npoly = phr_nv = phr_full = 0u;
    phr_camera_(t);
    phr_build_floor_();
    phr_build_drops_(t, d);
    phr_nv_world = phr_nv;
    phr_build_sky_();
}

/* after projecting phr_v (the first phr_nv_world) and phr_g (phr_ndisc x SH4DER_RIPPLE_VERTS): the screen-space
   records copied, and each disc's cells laid out corner by corner for ph_send */
static void phr_after_project(void) {
    unsigned i, j, k, c, n = 0u;

    for (i = phr_nv_world; i < phr_nv; i++) phr_v.scr[i] = phr_v.src[i];
    phr_nrpoly = 0u;
    for (i = 0; i < phr_ndisc; i++) {
        const sh4der_sqsend_rec_t *g = &phr_g.scr[i * SH4DER_RIPPLE_VERTS];

        for (j = 0; j < SH4DER_RIPPLE_BANDS; j++)
            for (k = 0; k < SH4DER_RIPPLE_SECTORS; k++) {
                unsigned idx[4];
                const unsigned m = sh4der_ripple_cell(j, k, idx);
                unsigned lit = 0u;

                for (c = 0; c < m; c++) lit |= g[idx[c]].argb >> 24;
                if (!lit) continue;           /* a cell the band has left: nothing to add */
                phr_rpoly[phr_nrpoly].off = (uint16_t)n; phr_rpoly[phr_nrpoly].n = (uint8_t)m; phr_rpoly[phr_nrpoly].pass = 0u;
                phr_nrpoly++;
                for (c = 0; c < m; c++) phr_rs[n++] = g[idx[c]];
            }
    }
}

/* ---- the model of the check ---- */

/* the check target's pixel (x, row y) as RGB565: texel x of row PHR_ROW under Q = 8 y, white times the level (the
   texture's colour white, its alpha the level, added with source alpha); `squared`: the level times itself, what the
   target would hold if the texture's colour were the level too */
static inline uint16_t phr_model_pixel(const phr_dial_t *d, unsigned x, unsigned y, int squared) {
    const uint32_t w = sh4der_ripple_word(d->h, y * 8u);
    float lv = sh4der_ripple_level(phr_tex[phr_tex_of(d)][sh4der_normalmap_twiddle(x, PHR_ROW)], w);
    unsigned g;

    if (squared) lv *= lv;
    g = (unsigned)(lv * 255.0f + 0.5f);
    return (uint16_t)(((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3));
}

#endif /* PH_RAIN_H */
