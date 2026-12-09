/* The Paper Dancers: the lava level's plain part (no KallistiOS in it)

   demo/thepaperdancers/pd_world_lava.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   The lava planet's ground is a plain of dark crust. A river of lava winds along the formation's way, breaking now and
   then into long pools; bubbles swell at its edges and sink back; pools beside it churn like a lava lamp seen from
   above. Every patch of lava is a few soft blobs (include/sh4der_blobs.h), and this file says where each blob is at
   any time: the same time always gives the same blobs, so nothing is stored between frames.

   THE TWO HIDDEN PICTURES. The PVR adds the blobs up in two 256 x 256 render targets: the pool, cut at
   PDL_POOL_THRESHOLD, and the rim, the same blobs cut lower at PDL_RIM_THRESHOLD, so it is a little larger and shows
   as a red edge round the gold. Each picture is the ground as the camera saw it when the picture was drawn: it covers
   the screen from the horizon down, with a margin of PDL_MARGIN pixels (pdl_map_t), so a far blob is small in it and a
   near one large, and the picture has the screen's own sharpness everywhere. A blob's quad in a picture is the
   blob's ground square as that camera sees it (pdl_blob_screen, then pdl_strip6).

   ON SCREEN. A grid of screen rows (pdl_grid_rows) covers the ground. Each corner is followed down to the bent ground
   (pd_curve_ray in pd_curve.h), and the flat ground point it gives is looked up in each picture with the camera that
   picture was drawn with (pdl_map_uv). So a picture drawn one frame earlier, from a camera a little further back,
   still lands on the right ground; this is what lets the two pictures take turns, one drawn per frame.

   Also here: the colours, the haze by distance, the crust's plates, the horizon line, and the two fields of specks,
   embers and ash (include/sh4der_motes.h). pd_world_lava.c draws it all. */

#ifndef PD_WORLD_LAVA_H
#define PD_WORLD_LAVA_H

#include <stdint.h>
#include "pd.h"
#include "sh4der_blobs.h"
#include "sh4der_motes.h"
#include "sh4der_sqsend.h"

/* ---- the colours (0xRRGGBB) ---- */

#define PDL_C_CRUST      0x2a0f3du          /* the crust */
#define PDL_C_CRUST_HI   0x37133fu          /* a lighter plate of crust */
#define PDL_C_CRUST_LO   0x1f0a2eu          /* a darker plate */
#define PDL_C_CRUST_WARM 0x4a1238u          /* a plate near the river, warmed by it */
#define PDL_C_RIM        0xff3b1fu          /* the lava's edge */
#define PDL_C_POOL       0xffc23bu          /* the lava */
#define PDL_C_GLOW       0xfff3a0u          /* the hottest lava, where blobs pile up */
#define PDL_C_SKY        0x3b0a5cu
#define PDL_C_ZENITH     0x1a0532u          /* the top of the sky */
#define PDL_C_HAZE       0x7a1b50u          /* the horizon, and the ground far away: the sky lit red by the lava */
#define PDL_C_PEAK       0x17061eu          /* the far volcanoes */
#define PDL_C_HALO       0x380f0au          /* the lava's light on the crust, screen-blended over it */
#define PDL_C_EMBER      0xffe27au          /* an ember as it leaves the lava */
#define PDL_C_EMBER_END  0x9a1a1cu          /* an ember as it cools */
#define PDL_C_ASH        0x9c86b4u          /* a flake of ash */

/* The pool picture holds the blobs' colours added up; on screen it is the offset colour PDL_C_POOL_BASE plus that sum
   times PDL_POOL_GAIN. With these, a pool's edge (the sum of levels about 0.75) shows PDL_C_POOL and a place where
   blobs pile up (about 3) shows PDL_C_GLOW, held there. */
#define PDL_C_POOL_BASE  0xffac07u
#define PDL_C_BLOB       0x002143u          /* a blob's colour in the pool picture */
#define PDL_C_BUBBLE     0x003a78u          /* a bubble's: hotter */
#define PDL_POOL_GAIN    0xaau              /* the pool picture's colour on screen, of 255 */

/* ---- the blobs and the pictures ---- */

#define PDL_TW              256u            /* the pictures' side, pixels */
#define PDL_MARGIN          32.0f           /* screen pixels a picture reaches past each side and the bottom */
#define PDL_STRENGTH        170u            /* a blob's strength at full swell (its alpha, of 255) */
#define PDL_POOL_THRESHOLD  128u            /* the pool picture's cut */
#define PDL_RIM_THRESHOLD   104u            /* the rim picture's cut: lower, so the same blobs show larger */
#define PDL_CURVE           SH4DER_BLOBS_SMOOTH
#define PDL_BLOBS_MAX       96u
#define PDL_BLOB_MIN_PX     0.5f            /* a blob narrower than this in a picture, in pixels, is not drawn */

#define PDL_RIVER_STEP      3.0f            /* metres between two of the river's blobs */
#define PDL_RIVER_R         4.8f            /* a river blob's half side, metres */
#define PDL_RIVER_FAR       100.0f          /* the river is drawn to this far ahead of the eye */
#define PDL_GROUP           8               /* river blobs in a group; some groups end early, which breaks the river */
#define PDL_BUBBLE_R        2.6f
#define PDL_BUBBLE_FAR      50.0f
#define PDL_POOL_CELL       18.0f           /* the side pools: one chance per cell of this length on each side */
#define PDL_POOL_R          4.2f
#define PDL_POOL_FAR        84.0f

/* ---- the screen ---- */

#define PDL_HAZE_NEAR       38.0f           /* metres: the ground starts fading into the haze here */
#define PDL_HAZE_FAR        104.0f          /* and is all haze here */
#define PDL_GRID_ROWS       18u             /* the overlay grid's rows between the horizon and the bottom */
#define PDL_GRID_COLS       10u             /* its columns, 64 pixels each */
#define PDL_HALO_SCALE      2.0f            /* a blob's glow on the crust, as a share of the blob's quad */

/* depth keys (1 / depth: larger is nearer). Everything the level draws on and over the ground sits just in front of
   KallistiOS's background plane (0.0001) and behind anything real, in this order, so a model, a speck, a shadow or an
   effect is never hidden by the ground or the lava, and the shadows fall on the lava as well as on the crust. */
#define PDL_Z_SKY           0.00020f
#define PDL_Z_STAR          0.00021f
#define PDL_Z_MOON          0.00022f
#define PDL_Z_PEAK          0.00030f
#define PDL_Z_BACK          0.00040f        /* the ground's haze band, from the horizon down */
#define PDL_Z_GROUND        0.00050f
#define PDL_Z_RIM           0.00060f
#define PDL_Z_POOL          0.00070f
#define PDL_Z_HALO          0.00080f

/* ---- small helpers ---- */

static inline float pdl_rand(int a, int b, uint32_t salt) {
    return sh4der_motes_hash01((uint32_t)a * 7919u + (uint32_t)b * 104729u, salt);
}

static inline float pdl_smooth(float x) {
    const float s = sh4der_sat_(x);

    return s * s * (3.0f - 2.0f * s);
}

/* two 0xRRGGBB colours mixed, t 0 (a) .. 1 (b) */
static inline uint32_t pdl_mix(uint32_t a, uint32_t b, float t) {
    const float k = sh4der_sat_(t);
    uint32_t out = 0u;
    int s;

    for (s = 16; s >= 0; s -= 8) {
        const float ca = (float)((a >> s) & 255u), cb = (float)((b >> s) & 255u);

        out |= (uint32_t)(int)(sh4der_lerp_(ca, cb, k) + 0.5f) << s;
    }
    return out;
}

/* an 0xRRGGBB colour times k (0 .. 1) */
static inline uint32_t pdl_scale(uint32_t c, float k) {
    return pdl_mix(0u, c, k);
}

/* how far into the haze a point `dist` metres away is: 0 clear, 1 all haze; a negative distance (no ground) is haze */
static inline float pdl_haze(float dist) {
    if (dist < 0.0f) return 1.0f;
    return pdl_smooth((dist - PDL_HAZE_NEAR) * (1.0f / (PDL_HAZE_FAR - PDL_HAZE_NEAR)));
}

/* ---- the lava in the world ---- */

/* one blob: its middle on the ground and the half side of its quad, metres; its strength now, a share of
   PDL_STRENGTH; the colour it adds to the pool picture */
typedef struct {
    float x, z, r, k;
    uint32_t rgb;
    uint32_t halo;                          /* 1: it lights the crust round it (pd_world_lava.c draws its glow) */
} pdl_blob_t;

/* where the river runs across the way at z */
static inline float pdl_river_x(float z) {
    float s0, s1, s2, c;

    sh4der_sincos_(0.047f * z + 0.9f, &s0, &c);
    sh4der_sincos_(0.121f * z + 2.3f, &s1, &c);
    sh4der_sincos_(0.310f * z + 0.4f, &s2, &c);
    return 5.5f * s0 + 3.0f * s1 + 1.1f * s2;
}

/* 1 when river blob n is there: in some groups of PDL_GROUP the last three are missing, so the river breaks into a
   long pool and starts again */
static inline int pdl_river_has(int n) {
    const int g = n >= 0 ? n / PDL_GROUP : -((-n + PDL_GROUP - 1) / PDL_GROUP);
    const int i = n - g * PDL_GROUP;

    return !(pdl_rand(g, 0, 31u) < 0.38f && i >= PDL_GROUP - 3);
}

/* the blobs at time t (seconds) between z = near_z (behind the eye) and z = far_z (ahead; far_z < near_z), at most
   max; `eye_z` is where the eye is along the way, to leave out what is too far to see. Returns how many. */
static inline unsigned pdl_field(float t, float eye_z, float near_z, float far_z, pdl_blob_t *out, unsigned max) {
    const int n0 = (int)sh4der_floor_(-near_z * (1.0f / PDL_RIVER_STEP)), n1 = (int)sh4der_floor_(-far_z * (1.0f / PDL_RIVER_STEP)) + 1;
    const int m0 = (int)sh4der_floor_(-near_z * (1.0f / PDL_POOL_CELL)), m1 = (int)sh4der_floor_(-far_z * (1.0f / PDL_POOL_CELL)) + 1;
    unsigned nb = 0u;
    int n, m, side, j;

    for (n = n0; n <= n1 && nb < max; n++) {
        const float z = -(float)n * PDL_RIVER_STEP, ahead = eye_z - z;
        float s, c, sw, cw;

        if (ahead > PDL_RIVER_FAR || !pdl_river_has(n)) continue;
        sh4der_sincos_(0.8f * t + 6.2831853f * pdl_rand(n, 1, 32u), &s, &c);
        sh4der_sincos_((1.4f + 1.2f * pdl_rand(n, 2, 33u)) * t + 6.2831853f * pdl_rand(n, 3, 34u), &sw, &cw);
        out[nb].x = pdl_river_x(z) + 0.6f * s;
        out[nb].z = z + 0.5f * c;
        out[nb].r = PDL_RIVER_R * (0.9f + 0.2f * pdl_rand(n, 4, 35u));
        out[nb].k = 0.86f + 0.14f * sw;     /* each blob swells and sinks a little: the lava breathes */
        out[nb].rgb = PDL_C_BLOB;
        out[nb].halo = (uint32_t)(n & 1);
        nb++;

        /* a bubble: swells at the river's edge over about a second, sinks, and comes back somewhere else */
        if (ahead < PDL_BUBBLE_FAR && nb < max) {
            const float period = 1.8f + 1.4f * pdl_rand(n, 5, 36u), u = t * sh4der_recip_pos_(period) + pdl_rand(n, 6, 37u);
            const float cyc = sh4der_floor_(u), f = u - cyc;
            const int ci = (int)cyc;

            if (f < 0.55f) {
                const float side_s = pdl_rand(n, ci, 38u) < 0.5f ? -1.0f : 1.0f;
                float e, ec;

                sh4der_sincos_(3.14159265f * f * (1.0f / 0.55f), &e, &ec);
                out[nb].x = out[nb - 1u].x + side_s * (1.4f + 1.8f * pdl_rand(n, ci, 39u));
                out[nb].z = z + 2.4f * (pdl_rand(n, ci, 40u) - 0.5f);
                out[nb].r = PDL_BUBBLE_R * (0.85f + 0.3f * pdl_rand(n, ci, 41u));
                out[nb].k = 0.95f * e * e;
                out[nb].rgb = PDL_C_BUBBLE;
                out[nb].halo = 0u;
                if (out[nb].k > 0.05f) nb++;
            }
        }
    }

    /* pools beside the river: two or three blobs turning round each other, like a lava lamp seen from above */
    for (m = m0; m <= m1; m++)
        for (side = -1; side <= 1; side += 2) {
            const float cz = -((float)m + pdl_rand(m, side, 50u)) * PDL_POOL_CELL;
            const float cx = (float)side * (16.0f + 14.0f * pdl_rand(m, side, 51u));
            const int count = 2 + (pdl_rand(m, side, 52u) < 0.45f);

            if (pdl_rand(m, side, 53u) > 0.62f || eye_z - cz > PDL_POOL_FAR || eye_z - cz < -10.0f) continue;
            for (j = 0; j < count && nb < max; j++) {
                const float rad = 1.2f + 1.6f * pdl_rand(m * 4 + j, side, 54u);
                const float w = (0.25f + 0.3f * pdl_rand(m * 4 + j, side, 55u)) * (pdl_rand(m * 4 + j, side, 56u) < 0.5f ? -1.0f : 1.0f);
                float s, c, sp, cp;

                sh4der_sincos_(w * t + 6.2831853f * pdl_rand(m * 4 + j, side, 57u), &s, &c);
                sh4der_sincos_(1.1f * t + 6.2831853f * pdl_rand(m * 4 + j, side, 58u), &sp, &cp);
                out[nb].x = cx + rad * c;
                out[nb].z = cz + rad * s;
                out[nb].r = PDL_POOL_R * (0.85f + 0.35f * pdl_rand(m * 4 + j, side, 59u));
                out[nb].k = 0.84f + 0.16f * sp;
                out[nb].rgb = PDL_C_BLOB;
                out[nb].halo = j == 0;
                nb++;
            }
        }
    return nb;
}

/* ---- the screen and the pictures ---- */

/* the horizon's screen row at column sx (the camera may lean a little); far above the screen when the camera looks
   straight down */
static inline float pdl_horizon_y(const pd_cam_t *c, float sx) {
    const float uy = c->view.u[1];

    if (uy < 0.05f) return -1.0e4f;
    return 240.0f + sh4der_div_(c->focal * c->view.f[1] + (sx - 320.0f) * c->view.r[1], uy);
}

/* the highest horizon row on screen, held to 0 .. 480 */
static inline float pdl_horizon_top(const pd_cam_t *c) {
    return sh4der_clamp_(shz_fminf(pdl_horizon_y(c, 0.0f), pdl_horizon_y(c, 640.0f)), 0.0f, 480.0f);
}

/* the overlay grid's rows, from the horizon's top row down past the bottom: closer together near the horizon, where
   the ground's distance (and the haze) changes fastest */
static inline void pdl_grid_rows(float top, float y[PDL_GRID_ROWS + 1u]) {
    unsigned k;

    for (k = 0; k <= PDL_GRID_ROWS; k++) {
        const float s = (float)k * (1.0f / (float)PDL_GRID_ROWS);

        y[k] = top + (482.0f - top) * s * (0.3f + 0.7f * s);
    }
}

/* a picture's camera and where it lies on that camera's screen: columns -PDL_MARGIN .. 640 + PDL_MARGIN, rows y0 ..
   480 + PDL_MARGIN */
typedef struct {
    sh4der_chase_cam_t cam;
    float y0;
    float kx, ky;                           /* picture pixels per screen pixel, across and down */
} pdl_map_t;

static inline void pdl_map_make(pdl_map_t *m, const pd_cam_t *c) {
    const float top = shz_fminf(pdl_horizon_top(c), 440.0f);

    m->cam = c->view;
    m->y0 = top > 0.0f ? top : -PDL_MARGIN;
    m->kx = (float)PDL_TW * (1.0f / (640.0f + 2.0f * PDL_MARGIN));
    m->ky = sh4der_div_((float)PDL_TW, 480.0f + PDL_MARGIN - m->y0);
}

/* a ground point's place in a picture, 0 .. 1 each way; 0 when it is behind that picture's camera */
static inline int pdl_map_uv(const pdl_map_t *m, const float p[3], float *u, float *v) {
    float s[3];

    if (sh4der_chase_cam_point(&m->cam, p, s) < 0.05f) { *u = *v = 0.0f; return 0; }
    *u = (s[0] + PDL_MARGIN) * m->kx * (1.0f / (float)PDL_TW);
    *v = (s[1] - m->y0) * m->ky * (1.0f / (float)PDL_TW);
    return 1;
}

/* a blob's ground square as a camera sees it, in that camera's screen pixels: its middle, its half width, how far it
   reaches up (its far edge) and down (its near edge); depth in metres */
typedef struct { float x, y, rx, up, down, depth; } pdl_ellipse_t;

static inline int pdl_blob_screen(const sh4der_chase_cam_t *c, const pdl_blob_t *b, float gy, pdl_ellipse_t *e) {
    float g[3] = { c->f[0], 0.0f, c->f[2] }, p[3], s[3], sf[3], sn[3], dn;
    unsigned i;

    p[0] = b->x; p[1] = gy; p[2] = b->z;
    e->depth = sh4der_chase_cam_point(c, p, s);
    if (e->depth < 2.0f) return 0;
    if (sh4der_len2_(g[0], g[2]) < 1.0e-4f) { g[0] = 0.0f; g[2] = -1.0f; }
    sh4der_norm3_(g);
    for (i = 0; i < 3u; i++) { sf[i] = p[i] + b->r * g[i]; sn[i] = p[i] - b->r * g[i]; }
    e->x = s[0];
    e->y = s[1];
    e->rx = b->r * c->focal * sh4der_recip_pos_(e->depth);
    (void)sh4der_chase_cam_point(c, sf, sf);
    dn = sh4der_chase_cam_point(c, sn, sn);
    e->up = shz_fmaxf(s[1] - sf[1], 0.5f);
    e->down = dn > 0.3f ? shz_fmaxf(sn[1] - s[1], 0.5f) : 2000.0f;
    return 1;
}

/* a blob's quad as one strip of six records: three down the left (top, middle, bottom) and three down the right, so
   the texture's middle stays on the blob's middle though the near half is taller than the far half. l and r are what
   pd_world_lava.c sends as the two rows of a ground strip. */
typedef struct { sh4der_sqsend_rec_t l[3], r[3]; } pdl_strip6_t;

static inline void pdl_strip6(pdl_strip6_t *q, float cx, float cy, float rx, float up, float down, float z, uint32_t argb,
                              uint32_t oargb) {
    const float y[3] = { cy - up, cy, cy + down }, v[3] = { 0.0f, 0.5f, 1.0f };
    unsigned i;

    for (i = 0; i < 3u; i++) {
        sh4der_sqsend_rec_t *a = &q->l[i], *b = &q->r[i];

        a->flags = b->flags = SH4DER_SQSEND_CMD_VTX;
        a->x = cx - rx; b->x = cx + rx;
        a->y = b->y = y[i];
        a->z = b->z = z;
        a->u = 0.0f; b->u = 1.0f;
        a->v = b->v = v[i];
        a->argb = b->argb = argb;
        a->oargb = b->oargb = oargb;
    }
}

/* a blob's strip in a picture; 0 when it is too small or wholly outside the picture */
static inline int pdl_blob_strip(const pdl_map_t *m, const pdl_blob_t *b, float gy, pdl_strip6_t *q) {
    pdl_ellipse_t e;
    float cx, cy, rx, up, down;
    uint32_t a;

    if (!pdl_blob_screen(&m->cam, b, gy, &e)) return 0;
    cx = (e.x + PDL_MARGIN) * m->kx;
    cy = (e.y - m->y0) * m->ky;
    rx = e.rx * m->kx;
    up = e.up * m->ky;
    down = shz_fminf(e.down * m->ky, 2.0f * (float)PDL_TW);
    if (rx < PDL_BLOB_MIN_PX || cx + rx < 0.0f || cx - rx > (float)PDL_TW || cy + down < 0.0f || cy - up > (float)PDL_TW) return 0;
    a = (uint32_t)((float)PDL_STRENGTH * sh4der_sat_(b->k) + 0.5f);
    pdl_strip6(q, cx, cy, rx, up, down, 1.0f, (a << 24) | b->rgb, 0u);
    return 1;
}

/* ---- the crust ---- */

#define PDL_CELL_X          5.0f            /* the crust's plates: a grid of this size, each corner nudged */
#define PDL_CELL_Z          4.0f
#define PDL_GROUND_NEAR     2.0f            /* the crust is drawn from this far ahead of the eye */
#define PDL_GROUND_FAR      112.0f          /* to here; the haze band covers the rest up to the horizon */
#define PDL_GROUND_ROWS     30u
#define PDL_GROUND_COLS     40u

/* corner (ix, iz) of the crust's grid: its place on the ground and its plate's colour before the haze */
static inline uint32_t pdl_crust_corner(int ix, int iz, float gy, float river_x, float p[3]) {
    const float h = pdl_rand(ix, iz, 42u);

    p[0] = ((float)ix + 0.5f * (pdl_rand(ix, iz, 40u) - 0.5f)) * PDL_CELL_X;
    p[1] = gy;
    p[2] = ((float)iz + 0.5f * (pdl_rand(ix, iz, 41u) - 0.5f)) * PDL_CELL_Z;
    if (sh4der_abs_(p[0] - river_x) < 10.0f && h < 0.45f) return PDL_C_CRUST_WARM;
    return h < 0.55f ? PDL_C_CRUST : h < 0.8f ? PDL_C_CRUST_HI : PDL_C_CRUST_LO;
}

/* ---- the embers and the ash ---- */

#define PDL_MOTE_CELL       24.0f           /* one emitter per square of the ground this size */
#define PDL_MOTE_EMITTERS   16u
#define PDL_EMBERS_DRAW     96u
#define PDL_ASH_DRAW        40u

/* embers: born at the crust, rising 1.5 to 3 metres per second through the formation, yellow cooling to red */
static inline void pdl_embers_params(sh4der_motes_params_t *p) {
    unsigned i;

    sh4der_motes_params_default(p);
    p->rate = 20.0f;
    p->life_lo = 2.2f; p->life_hi = 3.6f;
    p->box_xy = PDL_MOTE_CELL;
    p->box_z_lo = 0.0f; p->box_z_hi = 0.6f;
    p->vel_lo[0] = -0.5f; p->vel_hi[0] = 0.5f;     /* motes x: across the way */
    p->vel_lo[1] = -0.5f; p->vel_hi[1] = 0.5f;     /* motes y: along it */
    p->vel_lo[2] = 1.5f;  p->vel_hi[2] = 3.0f;     /* motes z: up */
    for (i = 0; i < 3u; i++) { p->acc_lo[i] = -0.4f; p->acc_hi[i] = 0.4f; }
    p->acc_lo[2] = -0.3f; p->acc_hi[2] = 0.1f;
    p->size_lo = 0.06f; p->size_hi = 0.14f;
    p->alpha_in = 0.08f; p->clip = 0.3f;
    p->col_hold = 0.25f; p->col_end = 1.0f; p->cull_k = 0.12f;
    p->lod_cut = 80.0f;
    p->min_px = 2.0f; p->max_px = 7.0f; p->big_px = 6.0f; p->big_k = 0.9f; p->flat_px = 0.0f;
    p->max_draw = PDL_EMBERS_DRAW;
    p->color_argb = 0xff000000u | PDL_C_EMBER;
    p->fade_argb = 0xff000000u | PDL_C_EMBER_END;
}

/* ash: grey flakes high in the air, drifting slowly up and across */
static inline void pdl_ash_params(sh4der_motes_params_t *p) {
    unsigned i;

    sh4der_motes_params_default(p);
    p->rate = 4.0f;
    p->life_lo = 4.0f; p->life_hi = 6.5f;
    p->box_xy = PDL_MOTE_CELL;
    p->box_z_lo = 0.5f; p->box_z_hi = 8.0f;
    p->vel_lo[0] = -0.9f; p->vel_hi[0] = 0.9f;
    p->vel_lo[1] = -0.4f; p->vel_hi[1] = 0.4f;
    p->vel_lo[2] = 0.1f;  p->vel_hi[2] = 0.6f;
    for (i = 0; i < 3u; i++) { p->acc_lo[i] = 0.0f; p->acc_hi[i] = 0.0f; }
    p->size_lo = 0.08f; p->size_hi = 0.18f;
    p->alpha_in = 0.2f; p->clip = 0.3f;
    p->col_hold = 0.5f; p->col_end = 1.0f; p->cull_k = 0.15f;
    p->lod_cut = 70.0f;
    p->min_px = 2.0f; p->max_px = 4.0f; p->big_px = 4.0f; p->big_k = 1.0f; p->flat_px = 0.0f;
    p->max_draw = PDL_ASH_DRAW;
    p->color_argb = 0xff000000u | PDL_C_ASH;
    p->fade_argb = 0xff000000u | PDL_C_SKY;
}

/* The motes work in a space with z up: world (x, y, z) is motes (x, z, y). The camera for them, with y and z swapped
   in every axis and the eye. */
static inline void pdl_motes_view(const pd_cam_t *c, sh4der_spark_view_t *v) {
    unsigned i;
    static const unsigned sw[3] = { 0u, 2u, 1u };

    for (i = 0; i < 3u; i++) {
        v->right[i] = c->view.r[sw[i]];
        v->up[i] = c->view.u[sw[i]];
        v->fwd[i] = c->view.f[sw[i]];
        v->eye[i] = c->eye[sw[i]];
    }
    v->near_z = c->near;
    v->focal_px = c->focal;
    v->min_px = 1.0f;
    v->inset = 0.0f;
    v->cols = v->rows = 1u;
}

/* the emitters for the ground in view: one per PDL_MOTE_CELL square ahead of the eye and wide enough to fill the
   view, each with its own seed from its square, so a square's specks are the same every time it comes into view */
static inline unsigned pdl_mote_cells(const pd_cam_t *c, float gy, sh4der_motes_emitter_t *em, unsigned max) {
    const int z0 = (int)sh4der_floor_((c->eye[2] + 6.0f) * (1.0f / PDL_MOTE_CELL));
    const int z1 = (int)sh4der_floor_((c->eye[2] - 72.0f) * (1.0f / PDL_MOTE_CELL));
    unsigned n = 0u;
    int iz, ix;

    for (iz = z0; iz >= z1; iz--) {
        const float cz = ((float)iz + 0.5f) * PDL_MOTE_CELL, ahead = shz_fmaxf(c->eye[2] - cz, 0.0f);
        const float half = 0.62f * ahead + 6.0f;

        for (ix = -3; ix <= 3; ix++) {
            const float cx = (float)ix * PDL_MOTE_CELL;

            if (sh4der_abs_(cx - c->eye[0]) - 0.5f * PDL_MOTE_CELL > half || n >= max) continue;
            em[n].anchor[0] = cx;
            em[n].anchor[1] = cz;
            em[n].anchor[2] = gy;
            em[n].seed = (((uint32_t)iz & 1023u) * 8u + (uint32_t)(ix + 3)) * 1000u;
            n++;
        }
    }
    return n;
}

#endif /* PD_WORLD_LAVA_H */
