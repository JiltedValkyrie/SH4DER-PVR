/* SH4DER-PVR demo: the PVR hacks disc's fifth scene (a lava pool in a basalt plain at dusk), no KallistiOS in it

   demo/pvrhacks/ph_lava.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A lava lake on the floor of a volcano's crater: the floor is bright molten lava, and the round bowl of dark rock
   round it rises to a ragged rim and falls away outside to a plain, lit orange low down by the lava; another volcano
   on the skyline. On the lake float 12 plates of dark crust, soft blobs that drift, swell and shrink, joining where
   they meet and parting again (include/sh4der_blobs.h): every frame the PVR adds them up in a 256 x 256 render target
   and keeps one alpha bit, "the sum is at or over the threshold". A second target at a lower threshold, drawn under
   the plates, gives each plate a glowing red-orange edge where the crust is thin. Both are laid over the pool's square
   on the crater's floor; the square's corners lie under the walls, so the lake shows round.

   This file holds the blobs and their drift, the camera, the crater, the plain, the sky, the pool's quads and the
   expected result of what the targets then hold. ph_s5.c draws it; test/ph_lava_test.c checks it on the host. */

#ifndef PH_LAVA_H
#define PH_LAVA_H

#include <string.h>
#include "ph_common.h"
#include "sh4der_blobs.h"
#include "sh4der_chase.h"
#include "sh4der_sqsend.h"

#define PHL_N         12u                   /* blobs */
#define PHL_TW        256u                  /* the render targets' side */
#define PHL_R         48.0f                 /* a blob quad's half side, in the targets' pixels */
#define PHL_LOOP_S    40.0f                 /* the drift and the camera's turn repeat */
#define PHL_POOL_M    12.0f                 /* the pool's square on the crater's floor, centred on the origin */
#define PHL_SEGS      28u                   /* the crater's rings are cut in this many segments round */
#define PHL_RINGS     8u                    /* from the floor's edge, up to the rim, down to the plain */
#define PHL_RIM_H     4.0f                  /* the rim's height over the lava, before its ragged top */
#define PHL_HOLE_M    14.0f                 /* the plain has no quads within this of the middle: the crater covers it */
#define PHL_OUT_Q     14.0f                 /* the plain's big quads */
#define PHL_OUT_M     70.0f                 /* to here, in the haze */
#define PHL_NEAR_M    0.3f
#define PHL_EYE_R     11.0f                 /* the camera's distance from the crater's middle */
#define PHL_EYE_H     6.6f                  /* its height over the lava */
#define PHL_LOOK_M    2.0f                  /* it looks at a point this far past the middle */
#define PHL_RIM_DROP  32u                   /* the rim's threshold: the pool's less this */

/* the look: dark basalt lit orange low down, a lake of yellow-orange lava, dark crust plates with glowing edges, a
   smoky dusk */
#define PHL_C_ROCK_A  0x2a2327u
#define PHL_C_ROCK_B  0x3a3033u
#define PHL_C_WARM    0xc8501au             /* the rock lit by the lava */
#define PHL_C_RIM     0x17121au             /* the crater's rim, far from the lava's light */
#define PHL_C_CRACK   0xff4a12u             /* the glowing edge round each crust plate */
#define PHL_C_PLATE_A 0x1e0f0bu             /* the crust plates: each one's colour in the target, added up where */
#define PHL_C_PLATE_B 0x2c150cu             /* they overlap */
#define PHL_C_LAVA_HOT 0xffd048u            /* the lake in the middle, hottest */
#define PHL_C_LAVA_EDGE 0xff7414u           /* the lake under the walls */
#define PHL_C_SKY0    0x150c1du             /* the top of the sky */
#define PHL_C_SKY1    0x2c1327u
#define PHL_C_SKY2    0x55201fu
#define PHL_C_SKY3    0x803620u             /* the horizon and the haze */
#define PHL_C_HILL    0x1c1418u
#define PHL_C_GLOW    0xe0601au             /* the volcano's mouth */

enum { PHL_P_SKY, PHL_P_ROCK, PHL_P_FLOOR, PHL_P_N };   /* the crater's floor, under the pool, is a pass of its own */

typedef struct {
    unsigned threshold;                     /* the pool's: 1 .. 254 */
    unsigned strength;                      /* every blob's peak strength: 1 .. 255 */
    unsigned curve;                         /* SH4DER_BLOBS_SMOOTH .. */
    int rim, point;                         /* the plates' glowing edge drawn; the targets point sampled on screen */
} phl_dial_t;

#define PHL_V_MAX     2048u
#define PHL_POLY_MAX  512u

static sh4der_blobs_t phl_blob[PHL_N];
static float    phl_home[PHL_N][2], phl_orbit[PHL_N][3], phl_pulse[PHL_N][2];   /* centre; radius, cycles, phase; cycles, phase */
static uint32_t phl_rgb[PHL_N];
static sh4der_sqsend_rec_t phl_brec[PHL_N * 4u] __attribute__((aligned(32)));
static ph_poly_t phl_bpoly[PHL_N];
static uint8_t  phl_idx[SH4DER_BLOBS_TEX * SH4DER_BLOBS_TEX], phl_lv[256];
static unsigned phl_curve_now = SH4DER_BLOBS_CURVES;
static struct { sh4der_sqsend_rec_t src[PHL_V_MAX]; sh4der_sqsend_rec_t gap; sh4der_sqsend_rec_t scr[PHL_V_MAX]; } phl_v;
static ph_poly_t phl_poly[PHL_POLY_MAX];
static unsigned  phl_npoly, phl_nv, phl_nv_world, phl_full;
static sh4der_sqsend_rec_t phl_pool[2][4];  /* the rim's and the lava's quads on the floor, projected each frame */
static struct { float eye[3], target[3], horizon; sh4der_chase_cam_t cam; shz_mat4x4_t mtx; } phl_f;

static inline uint32_t phl_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float phl_rand_(uint32_t k, uint32_t salt) { return (float)(phl_hash_(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

/* ---- set up: the blobs' homes, spread over the middle of the pool; the texture's indices ---- */

static int phl_init(void) {
    unsigned i, j, tries = 0;

    ph_strip_init();
    sh4der_blobs_texels(phl_idx, SH4DER_BLOBS_TEX);
    for (i = 0; i < PHL_N; i++) {
        for (;;) {
            const float x = 60.0f + 136.0f * phl_rand_(tries, 21u), y = 60.0f + 136.0f * phl_rand_(tries, 22u);
            int ok = 1;

            tries++;
            for (j = 0; j < i && ok; j++) ok = sh4der_len2_(x - phl_home[j][0], y - phl_home[j][1]) > 40.0f * 40.0f;
            if (ok || tries > 20000u) { phl_home[i][0] = x; phl_home[i][1] = y; break; }
        }
        phl_orbit[i][0] = 10.0f + 16.0f * phl_rand_(i, 23u);
        phl_orbit[i][1] = (float)(1u + phl_hash_(i + 31u) % 2u) * (phl_hash_(i + 37u) & 1u ? 1.0f : -1.0f);
        phl_orbit[i][2] = phl_rand_(i, 24u) * 6.2831853f;
        phl_pulse[i][0] = (float)(1u + phl_hash_(i + 41u) % 3u);
        phl_pulse[i][1] = phl_rand_(i, 25u) * 6.2831853f;
        phl_rgb[i] = ph_mix(PHL_C_PLATE_A, PHL_C_PLATE_B, phl_rand_(i, 26u));
    }
    return tries <= 20000u;
}

/* the level table for a curve (the palette the chip holds) */
static void phl_curve(unsigned curve) {
    unsigned k;

    if (curve == phl_curve_now) return;
    for (k = 0; k < 256u; k++) phl_lv[k] = sh4der_blobs_curve(k, curve);
    phl_curve_now = curve;
}

/* ---- the blobs at time t ---- */

static void phl_blobs_(float t, const phl_dial_t *d) {
    const float w = 6.2831853f / PHL_LOOP_S;
    unsigned i, k;

    for (i = 0; i < PHL_N; i++) {
        float s, c, ps, pc, a;
        sh4der_sqsend_rec_t *r = &phl_brec[4u * i], keep;

        sh4der_sincos_(phl_orbit[i][2] + phl_orbit[i][1] * t * w, &s, &c);
        sh4der_sincos_(phl_pulse[i][1] + phl_pulse[i][0] * t * w, &ps, &pc);
        a = (float)d->strength * (0.75f + 0.25f * ps);   /* each blob swells and shrinks: rising and sinking */
        phl_blob[i].x = phl_home[i][0] + phl_orbit[i][0] * c;
        phl_blob[i].y = phl_home[i][1] + phl_orbit[i][0] * s;
        phl_blob[i].r = PHL_R;
        phl_blob[i].argb = ((uint32_t)(a + 0.5f) << 24) | phl_rgb[i];
        sh4der_blobs_quad(r, &phl_blob[i], 1.0f);
        keep = r[2]; r[2] = r[3]; r[3] = keep;   /* round the quad's corners: ph_send makes the strip */
        for (k = 0; k < 4u; k++) r[k].flags = PH_CMD_VERTEX;
        phl_bpoly[i].off = (uint16_t)(4u * i);
        phl_bpoly[i].n = 4u;
        phl_bpoly[i].pass = 0u;
    }
}

/* ---- the camera, the crater, the plain, the sky ---- */

/* just outside and above the rim, turning slowly round the crater, looking down past the pool's middle */
static void phl_camera_(float t) {
    float s, c, d[3];

    sh4der_sincos_(0.6f + t * (6.2831853f / PHL_LOOP_S), &s, &c);
    phl_f.eye[0] = PHL_EYE_R * s; phl_f.eye[1] = PHL_EYE_H; phl_f.eye[2] = PHL_EYE_R * c;
    phl_f.target[0] = -PHL_LOOK_M * s; phl_f.target[1] = 0.0f; phl_f.target[2] = -PHL_LOOK_M * c;
    sh4der_chase_cam_look(&phl_f.cam, phl_f.eye, phl_f.target, PH_FOCAL);
    sh4der_chase_cam_matrix(&phl_f.cam, &phl_f.mtx);
    d[0] = phl_f.cam.f[0]; d[1] = 0.0f; d[2] = phl_f.cam.f[2];
    sh4der_norm3_(d);
    phl_f.horizon = 240.0f - PH_FOCAL * sh4der_dot3_(phl_f.cam.u, d) / sh4der_dot3_(phl_f.cam.f, d);
}

static inline sh4der_sqsend_rec_t *phl_add_(unsigned pass, unsigned n) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > PH_POLY_N_MAX || phl_npoly >= PHL_POLY_MAX || phl_nv + n > PHL_V_MAX) { phl_full++; return NULL; }
    phl_poly[phl_npoly].off = (uint16_t)phl_nv; phl_poly[phl_npoly].n = (uint8_t)n; phl_poly[phl_npoly].pass = (uint8_t)pass;
    phl_npoly++;
    v = &phl_v.src[phl_nv];
    phl_nv += n;
    for (i = 0; i < n; i++) { v[i].flags = PH_CMD_VERTEX; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

static inline int phl_ahead_(const float (*p)[3], unsigned n) {
    unsigned i;

    for (i = 0; i < n; i++) {
        const float d[3] = { p[i][0] - phl_f.eye[0], p[i][1] - phl_f.eye[1], p[i][2] - phl_f.eye[2] };

        if (!(sh4der_dot3_(d, phl_f.cam.f) > PHL_NEAR_M)) return 0;
    }
    return 1;
}

/* how far into the haze a floor point is, 0 near, 1 at the plain's edge */
static inline float phl_fade_(float x, float z) {
    float f;

    ph_smooth_((sh4der_sqrt_(sh4der_len2_(x - phl_f.eye[0], z - phl_f.eye[2])) - 26.0f) * (1.0f / 40.0f), &f);
    return f;
}

/* the lava's light on the rock at (x, z): the blobs' strengths over their distances, 0 .. 1 */
static float phl_glow_(float x, float z) {
    const float k = PHL_POOL_M / (float)PHL_TW;
    float g = 0.0f;
    unsigned i;

    for (i = 0; i < PHL_N; i++) {
        const float bx = ((phl_blob[i].x - 0.5f * (float)PHL_TW)) * k, bz = ((phl_blob[i].y - 0.5f * (float)PHL_TW)) * k;

        g += (float)(phl_blob[i].argb >> 24) * (1.0f / 255.0f) * sh4der_recip_pos_(1.0f + 0.35f * sh4der_len2_(x - bx, z - bz));
    }
    return sh4der_sat_(0.22f * g);
}

static void phl_quad_(unsigned pass, const float q[4][3], const uint32_t argb[4]) {
    sh4der_sqsend_rec_t *v;
    unsigned c;

    if (!phl_ahead_(q, 4u)) return;
    v = phl_add_(pass, 4u);
    if (!v) return;
    for (c = 0; c < 4u; c++) { v[c].x = q[c][0]; v[c].y = q[c][1]; v[c].z = q[c][2]; v[c].argb = argb[c]; }
}

/* the crater: rings from the floor's edge up to the rim and down to the plain, each ring's radius and height, the
   ragged part's size on each ring (a share of the radius, a height in metres) */
static const float phl_ring_r[PHL_RINGS] = { 6.0f, 7.4f, 8.8f, 10.0f, 11.0f, 12.6f, 15.5f, 21.0f };
static const float phl_ring_h[PHL_RINGS] = { 0.0f, 0.7f, 1.9f, 3.2f, PHL_RIM_H, 3.1f, 1.3f, -0.02f };
static const float phl_ring_jr[PHL_RINGS] = { 0.0f, 0.03f, 0.04f, 0.04f, 0.04f, 0.04f, 0.03f, 0.0f };
static const float phl_ring_jh[PHL_RINGS] = { 0.0f, 0.15f, 0.3f, 0.5f, 0.9f, 0.5f, 0.2f, 0.0f };

/* one vertex of the crater: ring k, segment j round (wrapping); its place and its colour, warm low down where the
   lava's light reaches, dark toward the rim, the outer slope plain rock going into the haze */
static void phl_crater_vertex_(unsigned k, unsigned j, float p[3], uint32_t *argb) {
    const unsigned jj = j % PHL_SEGS;
    const float jr = phl_rand_(k * 64u + jj, 32u) - 0.5f, jh = phl_rand_(k * 64u + jj, 33u) - 0.5f;
    const float r = phl_ring_r[k] * (1.0f + 2.0f * phl_ring_jr[k] * jr), h = phl_ring_h[k] + 2.0f * phl_ring_jh[k] * jh;
    const uint32_t base = ph_mix(PHL_C_ROCK_A, PHL_C_ROCK_B, phl_rand_(k * 64u + jj, 34u));
    float s, c;

    sh4der_sincos_(6.2831853f * (float)jj / (float)PHL_SEGS, &s, &c);
    p[0] = r * c; p[1] = h; p[2] = r * s;
    if (k <= 4u) {                          /* the inner wall: darker as it rises, the lava's light low down */
        const float low = sh4der_sat_(1.0f - h * (1.0f / PHL_RIM_H)), warm = sh4der_sat_(0.35f + 1.2f * phl_glow_(p[0], p[2])) * low;

        *argb = 0xff000000u | ph_mix(ph_mix(PHL_C_RIM, base, low), PHL_C_WARM, warm);
    } else {
        *argb = 0xff000000u | ph_mix(ph_mix(PHL_C_RIM, base, 0.5f), PHL_C_SKY3, phl_fade_(p[0], p[2]));
    }
}

/* the crater's floor (a fan round the middle, under the pool), its walls and outer slope (quads between the rings), and
   the plain beyond in big quads going into the haze */
static void phl_build_crater_(void) {
    static float p[PHL_RINGS][PHL_SEGS + 1u][3];
    static uint32_t col[PHL_RINGS][PHL_SEGS + 1u];
    const unsigned n_out = (unsigned)(2.0f * PHL_OUT_M / PHL_OUT_Q);
    const uint32_t mid = 0xff000000u | PHL_C_LAVA_HOT;
    float q[4][3];
    uint32_t qc[4];
    unsigned i, j, k, c;

    for (k = 0; k < PHL_RINGS; k++)
        for (j = 0; j <= PHL_SEGS; j++) phl_crater_vertex_(k, j, p[k][j], &col[k][j]);
    for (j = 0; j < PHL_SEGS; j++) {
        const float tri[3][3] = { { 0.0f, 0.0f, 0.0f }, { p[0][j][0], 0.0f, p[0][j][2] }, { p[0][j + 1u][0], 0.0f, p[0][j + 1u][2] } };
        sh4der_sqsend_rec_t *v;

        if (!phl_ahead_(tri, 3u)) continue;
        v = phl_add_(PHL_P_FLOOR, 3u);
        if (!v) return;
        for (c = 0; c < 3u; c++) { v[c].x = tri[c][0]; v[c].y = tri[c][1]; v[c].z = tri[c][2]; }
        v[0].argb = mid;
        v[1].argb = v[2].argb = 0xff000000u | PHL_C_LAVA_EDGE;   /* the lake: hottest in the middle */
    }
    for (k = 0; k + 1u < PHL_RINGS; k++)
        for (j = 0; j < PHL_SEGS; j++) {
            for (c = 0; c < 3u; c++) { q[0][c] = p[k][j][c]; q[1][c] = p[k][j + 1u][c]; q[2][c] = p[k + 1u][j + 1u][c]; q[3][c] = p[k + 1u][j][c]; }
            qc[0] = col[k][j]; qc[1] = col[k][j + 1u]; qc[2] = col[k + 1u][j + 1u]; qc[3] = col[k + 1u][j];
            phl_quad_(PHL_P_ROCK, (const float (*)[3])q, qc);
        }
    for (j = 0; j < n_out; j++)
        for (i = 0; i < n_out; i++) {
            const float x0 = -PHL_OUT_M + PHL_OUT_Q * (float)i, z0 = -PHL_OUT_M + PHL_OUT_Q * (float)j;

            if (x0 >= -PHL_HOLE_M && x0 + PHL_OUT_Q <= PHL_HOLE_M && z0 >= -PHL_HOLE_M && z0 + PHL_OUT_Q <= PHL_HOLE_M) continue;
            q[0][0] = x0;             q[0][2] = z0;
            q[1][0] = x0 + PHL_OUT_Q; q[1][2] = z0;
            q[2][0] = x0 + PHL_OUT_Q; q[2][2] = z0 + PHL_OUT_Q;
            q[3][0] = x0;             q[3][2] = z0 + PHL_OUT_Q;
            for (c = 0; c < 4u; c++) {
                q[c][1] = -0.05f;            /* under the crater's outer slope where they meet */
                qc[c] = 0xff000000u | ph_mix(PHL_C_ROCK_A, PHL_C_SKY3, phl_fade_(q[c][0], q[c][2]));
            }
            phl_quad_(PHL_P_ROCK, (const float (*)[3])q, qc);
        }
}

/* the sky as screen-space bands just in front of the background, and a volcano on the skyline with a glowing mouth */
static void phl_build_sky_(void) {
    static const uint32_t band[4] = { PHL_C_SKY3, PHL_C_SKY2, PHL_C_SKY1, PHL_C_SKY0 };
    static const float edge[5] = { 0.0f, 20.0f, 60.0f, 130.0f, 900.0f };
    const float h = phl_f.horizon, z = 2.0f * PH_BG_Z;
    const float side = sh4der_dot3_(phl_f.cam.r, (const float[3]){ 0.6f, 0.0f, -0.8f });   /* the volcano stands to the north west */
    const float vx = 320.0f + 900.0f * side;
    sh4der_sqsend_rec_t *v;
    unsigned b;

    for (b = 0; b < 4u; b++) {
        const float y1 = h - edge[b], y0 = h - edge[b + 1u];

        if (y1 <= -8.0f) break;
        v = phl_add_(PHL_P_SKY, 4u);
        if (!v) return;
        v[0].x = -8.0f;  v[0].y = y0 < -8.0f ? -8.0f : y0;
        v[1].x = 648.0f; v[1].y = v[0].y;
        v[2].x = 648.0f; v[2].y = y1;
        v[3].x = -8.0f;  v[3].y = y1;
        v[0].z = v[1].z = v[2].z = v[3].z = z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | band[b];
    }
    v = phl_add_(PHL_P_SKY, 4u);             /* under the horizon, behind the plain's far edge */
    if (!v) return;
    v[0].x = -8.0f; v[0].y = h; v[1].x = 648.0f; v[1].y = h; v[2].x = 648.0f; v[2].y = 488.0f; v[3].x = -8.0f; v[3].y = 488.0f;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | PHL_C_SKY3;
    if (vx < -200.0f || vx > 840.0f || sh4der_dot3_(phl_f.cam.f, (const float[3]){ 0.6f, 0.0f, -0.8f }) < 0.0f) return;
    v = phl_add_(PHL_P_SKY, 4u);             /* the cone, its top cut flat */
    if (!v) return;
    v[0].x = vx - 170.0f; v[0].y = h + 1.0f; v[1].x = vx - 22.0f; v[1].y = h - 58.0f;
    v[2].x = vx + 22.0f;  v[2].y = h - 58.0f; v[3].x = vx + 170.0f; v[3].y = h + 1.0f;
    v[0].z = v[1].z = v[2].z = v[3].z = 3.0f * PH_BG_Z;
    v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | PHL_C_HILL;
    v = phl_add_(PHL_P_SKY, 3u);             /* the mouth's glow */
    if (!v) return;
    v[0].x = vx - 22.0f; v[0].y = h - 58.0f; v[1].x = vx; v[1].y = h - 70.0f; v[2].x = vx + 22.0f; v[2].y = h - 58.0f;
    v[0].z = v[1].z = v[2].z = 4.0f * PH_BG_Z;
    v[0].argb = v[2].argb = 0xff000000u | PHL_C_GLOW;
    v[1].argb = 0xff000000u | PHL_C_SKY2;
}

/* the pool's two quads: the crust a little above the rock, the lava above it, the targets across them */
static void phl_build_pool_(void) {
    unsigned l, c;

    for (l = 0; l < 2u; l++)
        for (c = 0; c < 4u; c++) {
            sh4der_sqsend_rec_t *r = &phl_pool[l][c];
            const unsigned ux = c == 1u || c == 2u, vy = c >= 2u;   /* round the corners */

            r->flags = PH_CMD_VERTEX;
            r->x = (ux ? 0.5f : -0.5f) * PHL_POOL_M;
            r->y = l ? 0.04f : 0.02f;
            r->z = (vy ? 0.5f : -0.5f) * PHL_POOL_M;
            r->u = (float)ux;
            r->v = (float)vy;
            r->argb = l ? 0xffffffffu : 0xff000000u;     /* the plates show the target's colours; the edge its own */
            r->oargb = l ? 0u : 0xff000000u | PHL_C_CRACK;
        }
}

/* the frame at time t: the blobs, the camera, the crater and the plain, then the sky (screen space, after phl_nv_world
   vertices: project only the first phl_nv_world), and the pool's quads (project them apart) */
static void phl_build(float t, const phl_dial_t *d) {
    phl_npoly = phl_nv = phl_full = 0u;
    phl_curve(d->curve);
    phl_blobs_(t, d);
    phl_camera_(t);
    phl_build_crater_();
    phl_nv_world = phl_nv;
    phl_build_sky_();
    phl_build_pool_();
}

static void phl_after_project(void) {
    unsigned i;

    for (i = phl_nv_world; i < phl_nv; i++) phl_v.scr[i] = phl_v.src[i];
}

/* ---- the expected result in a target ---- */

/* the bit a target at `threshold` holds at pixel (x, y) with the pixel sample at +sample; *unsure where the chip's
   rounding decides; rgb, when not NULL, the colours' sum */
static int phl_model_bit(unsigned threshold, unsigned x, unsigned y, float sample, int *unsure, float rgb[3]) {
    unsigned count;
    const float s = sh4der_blobs_sum(phl_idx, SH4DER_BLOBS_TEX, phl_lv, phl_blob, PHL_N, (float)x + sample, (float)y + sample, &count, rgb);

    return sh4der_blobs_bit(s, count, threshold, unsure);
}

static inline unsigned phl_rim_threshold(unsigned threshold) {
    return threshold > PHL_RIM_DROP ? threshold - PHL_RIM_DROP : 1u;
}

#endif /* PH_LAVA_H */
