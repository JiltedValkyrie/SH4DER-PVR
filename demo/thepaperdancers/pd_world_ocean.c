/* The Paper Dancers: the ocean level

   demo/thepaperdancers/pd_world_ocean.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   What this module does (pd.h, "the worlds"): the ground is a storm sea under a low grey-blue sky, rain rushing past
   the formation and rings of light spreading where it lands. Night falls slowly over the level.

   THE SEA. A sum of five directional waves (include/sh4der_water.h): four long swells rolling toward the camera at an
   angle and one small ripple. It is drawn as one grid of 36 x 28 cells (2,016 triangles) laid on the water in front of
   the camera every frame: its rows sit at equal steps of the angle below the horizon, so each row is about the same
   height on screen, fine near the camera and wide far away. Every corner takes the wave's height and slope at its
   place in the world, so the waves stay put on the sea while the camera flies over them; waves too short for a row's
   spacing fade out instead of shimmering. A corner's colour is worked out on the SH-4 in a few short ramps: deep blue
   in the troughs, sea blue, then cyan crests and white foam as the water rises, lit by the fixed sun, and turning toward the
   sky's colour where the eye looks along the water and in the distance.

   THE RINGS. Each drop that lands far enough out to be seen leaves a disc of rings lying on the waves
   (include/sh4der_ripple.h): one fixed 128 x 128 texture of rings stored as bump directions, moved outward by the
   PVR's bump unit from one number per disc taken from the drop's age, while the SH-4 sets only a band of vertex alpha
   that travels out and fades. The discs are added on top in the crest's cyan.

   THE RAIN. Two layers of the emitter's RAIN streaks (include/sh4der_emit.h over include/sh4der_fxbase.h): one falling
   at the emitter's fastest, 20 metres per second, 1.6 m long and one pixel wide, untextured, and a fainter one a little
   slower and shorter behind it, so the rain has depth. The rain's field is fixed to the world and
   the wind blows it against the flight at the formation's own speed and a little across, so the streaks lean back and
   to one side like rain on a windscreen and rush toward the camera.

   NIGHT. Over the level the colours of the sea and the sky are taken part of the way toward their own squares, the
   result a destination-times-destination layer would give: darks sink to navy and the bright crests and rings stay
   bright. It is done on each corner's colour, because the blend itself needs a copy of the frame as a texture.

   LIGHTNING. Now and then the clouds, the sky and the sea flash pale for a moment, never more than twice per second.

   THE CURVE. The sea is drawn on a small planet (pd_curve.h, radius OC_CURVE_R): flat out to 20 m from the point under
   the eye, then falling away. The grid's farthest row is the farthest water the eye can see, a corner past it is pulled
   back onto it, and every corner takes the wave's height and is then lowered by the drop at its place; each ring disc
   is lowered by the drop at its middle. The sky's horizon colour runs on down to the screen's bottom edge, so it shows
   between the bent horizon and the flat one.

   The waves move about the sea's mean level, y = 0, which is the level's ground (pd_world_ocean.ground_y). The crests
   rise up to 0.8 m over it, so a shadow layer drawn on that plane with a depth test is hidden where a crest stands
   over it.

   Colours: sea 0E5A8A, crest 6FE7FF, foam FFFFFF, sky 39466B, rain C8F4FF. */

#include <kos.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>

#include "pd.h"
#include "pd_curve.h"
#include "sh4der_water.h"
#include "sh4der_ripple.h"
#include "sh4der_fxbase.h"
#include "sh4der_emit.h"
#include "sh4der_guard.h"
#include "sh4der_sqsend.h"

/* ---- the look ---------------------------------------------------------------------------------------------------- */

#define OC_SEA          0x0e5a8au
#define OC_CREST        0x6fe7ffu
#define OC_FOAM         0xffffffu
#define OC_SKY          0x39466bu
#define OC_RAIN         0xc8f4ffu
#define OC_DEEP         0x0a2f4fu           /* the troughs */
#define OC_DARK         0x141a33u           /* the top of the sky, the clouds' undersides */
#define OC_FLASH        0xdcdcffu           /* lightning */
#define OC_GROUND_Y     0.0f                /* the level's ground: the sea's mean level (the swells' heights add to 0.78) */

/* ---- the sea's grid ---------------------------------------------------------------------------------------------- */

#define OC_COLS         36u
#define OC_ROWS         28u
#define OC_VX           (OC_COLS + 1u)
#define OC_NV           (OC_VX * (OC_ROWS + 1u))
#define OC_CURVE_R      800.0f              /* metres: the planet's radius as it looks (pd_curve_planet) */
#define OC_CURVE_START  20.0f               /* metres from the point under the eye where the sea starts to fall */
#define OC_CURVE_SIDE   1.0f                /* a round planet */
#define OC_BELOW        0.045f              /* radians of extra rows under the screen's bottom edge, for the crests */
#define OC_WIDE         1.12f               /* the rows reach this much wider than the view */
#define OC_FOG_NEAR     35.0f               /* the haze starts here, metres from the eye */
#define OC_FOG_FAR      230.0f              /* and is whole here */
#define OC_SKY_Z        0.0002f             /* the sky's depth key: in front of the background, behind the farthest row */

/* ---- the rings --------------------------------------------------------------------------------------------------- */

#define OC_RINGS        24u                 /* ring discs alive at once, at most */
#define OC_RING_LIFE    1.0f                /* seconds a disc lasts */
#define OC_RING_PERIOD  (OC_RING_LIFE / (float)OC_RINGS)
#define OC_RING_NEAR    3.0f                /* metres past the screen's bottom edge a drop may land */
#define OC_RING_FAR     46.0f               /* and how far out, metres from the eye */
#define OC_RING_LIFT    0.05f               /* metres a disc lies over the wave */
#define OC_RING_H       0.5f                /* the rings' contrast */

/* ---- the rain ---------------------------------------------------------------------------------------------------- */

#define OC_RAIN_SPEED   20.0f               /* metres per second: the emitter's fastest */
#define OC_RAIN_LEN     1.6f                /* metres of fall per streak */
#define OC_RAIN_WIDTH   1.0f                /* pixels */
#define OC_RAIN_ALPHA   0.6f
#define OC_RAIN2_SPEED  17.0f               /* the second, fainter layer of streaks: a little slower and shorter, so */
#define OC_RAIN2_LEN    1.1f                /* the rain has depth instead of one sheet */
#define OC_RAIN2_ALPHA  0.4f
#define OC_WIND_DIR     28.0f               /* degrees from +z (against the flight) toward +x */
#define OC_WIND_CALM    1.5f                /* metres per second over the flight's speed between gusts */
#define OC_WIND_GUST    6.0f                /* and at a gust's height */
#define OC_SEED         0x0ceau

/* ---- night and lightning ----------------------------------------------------------------------------------------- */

#define OC_NIGHT_FROM   6.0f                /* seconds into the level night starts to fall */
#define OC_NIGHT_OVER   34.0f               /* seconds it takes */
#define OC_NIGHT_MOST   0.9f                /* how far toward the squares it goes */
#define OC_BOLT_FIRST   6.0f                /* the first flash, seconds into the level */
#define OC_BOLT_EVERY   8.5f                /* seconds between flashes, give or take 3 */

/* five waves: four swells rolling toward the camera at an angle, one ripple that only bends the light */
static const sh4der_water_wave_t oc_waves[] = {
    {  0.300f, 0.954f, 0.46f, 19.0f, 5.4f, 0.3f, 0 },
    { -0.550f, 0.835f, 0.17f, 11.5f, 4.2f, 1.9f, 0 },
    {  0.780f, 0.626f, 0.09f,  6.8f, 3.2f, 4.1f, 0 },
    { -0.900f, 0.436f, 0.06f,  4.1f, 2.5f, 2.6f, 0 },
    {  0.199f, 0.980f, 0.012f, 1.9f, 1.7f, 0.9f, 1 },
};
#define OC_WAVES        (sizeof oc_waves / sizeof oc_waves[0])

typedef struct { float r, g, b; } oc_rgb_t;

/* what this frame's camera sees of the sea, kept for the rings' placing in the next steps */
typedef struct {
    int ok;
    float eye[3];
    float fh[3], sh[3];                     /* the view's way along the sea and its right, level */
    float h;                                /* the eye over the sea's mean level, metres */
    float cp, sp;                           /* the view's level and upward shares (cos and sin of its pitch) */
    float tan_x;
    float r_bot;                            /* metres along the sea to where the screen's bottom edge meets it */
    float da;                               /* radians between two of the grid's rows */
} oc_view_t;

typedef struct { float x, z, rad, speed, born; int live; } oc_ring_t;

static struct {
    float t;                                /* seconds since the level started, from the steps */
    float last_t;
    float wind;                             /* the flight's speed as the wind follows it, smoothed */
    oc_view_t view;
    oc_ring_t ring[OC_RINGS];
    uint32_t ring_next;                     /* the next drop to land */
    unsigned nring;                         /* discs built this frame */
    int have_rings, have_rain;
    oc_rgb_t sea, crest, foam, deep, sky, dark, hor, flash, top;
} oc;

static sh4der_sqsend_rec_t oc_src[OC_NV], oc_scr[OC_NV];
static float oc_rowr[OC_ROWS + 1u];
static uint16_t oc_sidx[2u * OC_VX];
static uint8_t oc_keep[2u * OC_COLS];
static sh4der_sqsend_rec_t oc_ring_src[OC_RINGS * SH4DER_RIPPLE_VERTS], oc_ring_scr[OC_RINGS * SH4DER_RIPPLE_VERTS];
static uint16_t oc_ring_texels[SH4DER_RIPPLE_TEX * SH4DER_RIPPLE_TEX] __attribute__((aligned(32)));
static pvr_ptr_t oc_ring_tex;
static pvr_poly_hdr_t oc_hdr_op, oc_hdr_ring;
static sh4der_fxworld_t oc_fx;
static sh4der_emit_t oc_rain, oc_rain2;

/* ---- small helpers ----------------------------------------------------------------------------------------------- */

static inline uint32_t oc_hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float oc_rand(uint32_t k, uint32_t salt) { return (float)(oc_hash(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }

static inline float oc_smooth(float x) { x = sh4der_sat_(x); return x * x * (3.0f - 2.0f * x); }

static inline oc_rgb_t oc_unpack(uint32_t c) {
    const oc_rgb_t o = { (float)((c >> 16) & 255u) * (1.0f / 255.0f), (float)((c >> 8) & 255u) * (1.0f / 255.0f),
                         (float)(c & 255u) * (1.0f / 255.0f) };
    return o;
}
static inline oc_rgb_t oc_mix(oc_rgb_t a, oc_rgb_t b, float k) {
    const oc_rgb_t o = { sh4der_lerp_(a.r, b.r, k), sh4der_lerp_(a.g, b.g, k), sh4der_lerp_(a.b, b.b, k) };
    return o;
}
static inline oc_rgb_t oc_scale(oc_rgb_t a, float k) {
    const oc_rgb_t o = { a.r * k, a.g * k, a.b * k };
    return o;
}
/* a share k of the way from the colour to its square: what a destination-times-destination layer gives */
static inline oc_rgb_t oc_night(oc_rgb_t a, float k) {
    const oc_rgb_t o = { a.r * sh4der_fma_(k, a.r - 1.0f, 1.0f), a.g * sh4der_fma_(k, a.g - 1.0f, 1.0f), a.b * sh4der_fma_(k, a.b - 1.0f, 1.0f) };
    return o;
}
static inline uint32_t oc_pack(oc_rgb_t c) {
    return 0xff000000u | ((uint32_t)(sh4der_sat_(c.r) * 255.0f + 0.5f) << 16) | ((uint32_t)(sh4der_sat_(c.g) * 255.0f + 0.5f) << 8) |
           (uint32_t)(sh4der_sat_(c.b) * 255.0f + 0.5f);
}

/* 0 .. OC_NIGHT_MOST: how far night has fallen at t */
static inline float oc_night_at(float t) { return OC_NIGHT_MOST * oc_smooth((t - OC_NIGHT_FROM) * (1.0f / OC_NIGHT_OVER)); }

/* one lightning flash, d seconds after its strike: a bright first stroke and a second one just after */
static inline float oc_bolt_(float d) {
    float f;

    if (d < 0.0f || d > 0.7f) return 0.0f;
    f = sh4der_exp_(-9.0f * d);
    if (d > 0.13f) f += 0.7f * sh4der_exp_(-9.0f * (d - 0.13f));
    return shz_fminf(f, 1.0f);
}

/* 0 .. 1: the lightning at t (strike k lands at OC_BOLT_FIRST + k OC_BOLT_EVERY, moved by up to 3 s) */
static float oc_flash_at(float t) {
    const float k = sh4der_floor_((t - OC_BOLT_FIRST) * (1.0f / OC_BOLT_EVERY));
    float f = 0.0f;
    int i;

    for (i = -1; i <= 0; i++) {
        const float kk = k + (float)i;

        if (kk < 0.0f) continue;
        f = shz_fmaxf(f, oc_bolt_(t - (OC_BOLT_FIRST + kk * OC_BOLT_EVERY + 3.0f * oc_rand((uint32_t)kk, 71u))));
    }
    return f;
}

/* the wind's gusts: a slow swell of 0 .. 1 */
static inline float oc_gust_at(float t) {
    float s1, c1, s2, c2;

    sh4der_sincos_(0.9f * t, &s1, &c1);
    sh4der_sincos_(0.37f * t + 1.0f, &s2, &c2);
    return sh4der_sat_(0.5f + 0.5f * s1 * s2);
}

/* the footprint of the sea's grid at d metres from the eye: the larger of a row's and a column's spacing there */
static inline float oc_footprint(const oc_view_t *v, float d) {
    const float row = v->da * (v->h * v->h + d * d) * sh4der_recip_pos_(shz_fmaxf(v->h, 0.5f));
    const float col = 2.0f * OC_WIDE * (d * v->cp - v->h * v->sp) * v->tan_x * (1.0f / (float)OC_COLS);

    return shz_fmaxf(row, col);
}

/* ---- the camera -------------------------------------------------------------------------------------------------- */

/* this frame's view of the sea from the camera; *da gets the angle between two rows, *a0 the lowest row's angle below
   the horizon and *a1 the farthest's; 0 when no sea is in view */
static int oc_view_make(const pd_cam_t *cam, oc_view_t *v, float *a0, float *a1, float *da) {
    const float *f = cam->view.f, *u = cam->view.u;
    float l2, il, dy, dh, tan_y;

    v->ok = 0;
    v->eye[0] = cam->eye[0]; v->eye[1] = cam->eye[1]; v->eye[2] = cam->eye[2];
    l2 = sh4der_len2_(f[0], f[2]);
    if (l2 > 1.0e-6f) {
        il = shz_inv_sqrtf(l2);
        v->fh[0] = f[0] * il; v->fh[1] = 0.0f; v->fh[2] = f[2] * il;
    } else { v->fh[0] = PD_FWD[0]; v->fh[1] = 0.0f; v->fh[2] = PD_FWD[2]; }
    v->sh[0] = -v->fh[2]; v->sh[1] = 0.0f; v->sh[2] = v->fh[0];
    v->h = shz_fmaxf(cam->eye[1], 0.5f);
    v->cp = sh4der_dot3_(f, v->fh);
    v->sp = f[1];
    tan_y = 240.0f * sh4der_recip_pos_(cam->focal);
    v->tan_x = 320.0f * sh4der_recip_pos_(cam->focal);
    /* the screen's bottom edge: the ray f - u tan_y, its fall and its way along the sea */
    dy = f[1] - u[1] * tan_y;
    dh = v->cp - sh4der_dot3_(u, v->fh) * tan_y;
    *a1 = shz_atan2f(v->h, pd_curve.reach);   /* the farthest row: the farthest water the eye can see */
    *a0 = dy < 0.0f ? shz_atan2f(-dy, shz_fmaxf(dh, 1.0e-3f)) + OC_BELOW : *a1;
    if (*a0 > 1.45f) *a0 = 1.45f;
    if (!(*a0 > *a1 + 0.01f) || v->cp < 0.05f) return 0;
    *da = (*a0 - *a1) * (1.0f / (float)OC_ROWS);
    v->da = *da;
    v->r_bot = v->h * sh4der_recip_pos_(shz_fmaxf(sh4der_div_(-dy, shz_fmaxf(dh, 1.0e-3f)), 1.0e-3f));
    v->ok = 1;
    return 1;
}

/* screen y of the horizon */
static float oc_horizon_y(const pd_cam_t *cam, const oc_view_t *v) {
    const float fd = sh4der_dot3_(cam->view.f, v->fh);

    if (fd < 0.05f) return cam->view.f[1] > 0.0f ? 560.0f : -80.0f;
    return 240.0f - cam->focal * sh4der_dot3_(cam->view.u, v->fh) * sh4der_recip_pos_(fd);
}

/* world records onto the screen with the game's camera (XMTRX is left holding its matrix) */
static __attribute__((noinline)) void oc_project(const pd_cam_t *cam, sh4der_sqsend_rec_t *out, const sh4der_sqsend_rec_t *in, unsigned n) {
    shz_xmtrx_load_4x4(&cam->mtx);
    ksma_pvr_project(out, in, n);
}

/* ---- the sky ----------------------------------------------------------------------------------------------------- */

/* one screen-space strip of four corners (top left, bottom left, top right, bottom right), each triangle tested */
static void oc_strip4(const float x[4], const float y[4], float z, const uint32_t argb[4]) {
    pvr_vertex_t v[4];
    unsigned k;

    if (!sh4der_tri_area_px_ok(x[0], y[0], x[1], y[1], x[2], y[2], SH4DER_GUARD_MIN_AREA2_PX) ||
        !sh4der_tri_area_px_ok(x[1], y[1], x[2], y[2], x[3], y[3], SH4DER_GUARD_MIN_AREA2_PX)) return;
    for (k = 0; k < 4u; k++) {
        v[k].flags = k == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[k].x = x[k]; v[k].y = y[k]; v[k].z = z;
        v[k].u = v[k].v = 0.0f;
        v[k].argb = argb[k];
        v[k].oargb = 0u;
    }
    pvr_prim(v, sizeof v);
}

/* a band across the screen from y0 to y1, colour c0 at its top and c1 at its bottom */
static void oc_band(float y0, float y1, oc_rgb_t c0, oc_rgb_t c1, float night, float z) {
    const float x[4] = { -8.0f, -8.0f, 648.0f, 648.0f };
    float y[4];
    uint32_t a, b;

    if (y1 <= -8.0f || y0 >= 488.0f || y1 - y0 < 0.5f) return;
    if (y0 < -8.0f) { c0 = oc_mix(c0, c1, (-8.0f - y0) * sh4der_recip_pos_(y1 - y0)); y0 = -8.0f; }
    if (y1 > 488.0f) { c1 = oc_mix(c0, c1, (488.0f - y0) * sh4der_recip_pos_(y1 - y0)); y1 = 488.0f; }
    a = oc_pack(oc_night(c0, night));
    b = oc_pack(oc_night(c1, night));
    {
        const uint32_t argb[4] = { a, b, a, b };

        y[0] = y0; y[1] = y1; y[2] = y0; y[3] = y1;
        oc_strip4(x, y, z, argb);
    }
}

/* a bank of storm cloud hanging from the top of the screen, its jagged lower edge `drop` pixels over the horizon on
   average, `jag` pixels deep, sliding sideways at `px_s` pixels per second */
static void oc_clouds(float hy, float drop, float jag, float px_s, uint32_t salt, oc_rgb_t c, oc_rgb_t rim, float night, float z) {
    const float seg = 640.0f / 11.0f, drift = oc.t * px_s * (1.0f / seg);
    const float base = sh4der_floor_(drift), off = (drift - base) * seg;
    const uint32_t top = oc_pack(oc_night(c, night)), low = oc_pack(oc_night(rim, night));
    unsigned k;

    for (k = 0; k < 13u; k++) {
        const uint32_t i0 = (uint32_t)(int32_t)base + k, i1 = i0 + 1u;
        const float x0 = -seg + (float)k * seg - off, x1 = x0 + seg;
        const float y0 = hy - drop - jag * oc_rand(i0, salt), y1 = hy - drop - jag * oc_rand(i1, salt);
        const float x[4] = { x0, x0, x1, x1 }, y[4] = { -8.0f, y0, -8.0f, y1 };
        const uint32_t argb[4] = { top, low, top, low };

        if (x1 < -8.0f || x0 > 648.0f || (y0 <= -8.0f && y1 <= -8.0f)) continue;
        oc_strip4(x, y, z, argb);
    }
}

static void oc_sky_draw(float hy, float night, float flash) {
    const oc_rgb_t sky = oc_mix(oc.sky, oc.flash, 0.45f * flash), top = oc_mix(oc.top, oc.flash, 0.3f * flash);
    const oc_rgb_t hor = oc_mix(oc.hor, oc.flash, 0.4f * flash);
    const oc_rgb_t cloud = oc_mix(oc.dark, oc.flash, 0.55f * flash), cloud_rim = oc_mix(oc_mix(oc.dark, oc.sky, 0.45f), oc.flash, 0.7f * flash);
    const oc_rgb_t haze = oc_mix(oc_mix(oc.sky, oc.hor, 0.35f), oc.flash, 0.5f * flash);

    oc_band(hy - 900.0f, hy - 110.0f, top, sky, night, OC_SKY_Z);
    oc_band(hy - 110.0f, hy - 26.0f, sky, oc_mix(sky, hor, 0.45f), night, OC_SKY_Z);
    oc_band(hy - 26.0f, hy, oc_mix(sky, hor, 0.45f), hor, night, OC_SKY_Z);
    oc_band(hy, 488.0f, hor, hor, night, OC_SKY_Z);   /* down to the bottom edge: the sea covers it from the bent horizon */
    oc_clouds(hy, 14.0f, 10.0f, 4.0f, 91u, haze, oc_mix(haze, hor, 0.5f), night, 1.1f * OC_SKY_Z);
    oc_clouds(hy, 30.0f, 22.0f, 9.0f, 92u, cloud, cloud_rim, night, 1.2f * OC_SKY_Z);
}

/* ---- the sea ----------------------------------------------------------------------------------------------------- */

/* the sea at (x, z) now, the first n waves, those shorter than a few footprints faded out. The count reaches the sum
   as a number the compiler cannot see: unrolled over a known count, the sum asks more registers of it than it has. */
static __attribute__((noipa)) void oc_wave_at(unsigned n, float x, float z, float footprint, sh4der_water_surface_t *out) {
    *out = sh4der_water_sample(oc_waves, n, x, z, oc.t, footprint, 1.0f, 1.0f);
}

/* every corner of the grid: its place on the waves and its colour; returns 0 when no sea is in view. Kept out of line:
   inlined into the draw it asks more registers of the compiler than it can give. */
static __attribute__((noinline)) int oc_sea_build(const pd_cam_t *cam, float night, float flash) {
    const float sun[3] = { PD_SUN_X, PD_SUN_Y, PD_SUN_Z };
    oc_view_t *v = &oc.view;
    float a0, a1, da;
    unsigned i, j;

    if (!oc_view_make(cam, v, &a0, &a1, &da)) return 0;
    for (j = 0; j <= OC_ROWS; j++) {
        float s, c;

        sh4der_sincos_(a0 - (float)j * da, &s, &c);
        oc_rowr[j] = v->h * c * sh4der_recip_pos_(s);
    }
    for (j = 0; j <= OC_ROWS; j++) {
        const float r = oc_rowr[j];
        const float step = j < OC_ROWS ? oc_rowr[j + 1u] - r : r - oc_rowr[j - 1u];
        const float w = sh4der_fma_((r * v->cp - v->h * v->sp) * v->tan_x, OC_WIDE, 1.5f);
        const float cstep = 2.0f * w * (1.0f / (float)OC_COLS);
        const float fp = shz_fmaxf(step, cstep);
        const float fog = oc_smooth((r - OC_FOG_NEAR) * (1.0f / (OC_FOG_FAR - OC_FOG_NEAR)));
        const float gx = sh4der_fma_(r, v->fh[0], v->eye[0]), gz = sh4der_fma_(r, v->fh[2], v->eye[2]);

        for (i = 0; i <= OC_COLS; i++) {
            const float x = sh4der_fma_((float)i, cstep, -w);
            float wx = sh4der_fma_(x, v->sh[0], gx), wz = sh4der_fma_(x, v->sh[2], gz);
            sh4der_water_surface_t sf;
            float hgt;
            sh4der_sqsend_rec_t *rec = &oc_src[j * OC_VX + i];
            float n[3], view[3], lam, fres, shade;
            oc_rgb_t col;

            pd_curve_hold(&wx, &wz);
            oc_wave_at(OC_WAVES, wx, wz, fp, &sf);
            hgt = sf.height;
            sh4der_water_normal(sf, n);
            view[0] = v->eye[0] - wx; view[1] = v->eye[1] - hgt; view[2] = v->eye[2] - wz;
            sh4der_norm3_(view);
            fres = sh4der_water_fresnel(sh4der_sat_(sh4der_dot3_(n, view)));
            lam = sh4der_sat_(sh4der_dot3_(n, sun));
            shade = sh4der_fma_(0.5f, lam, 0.62f);
            /* the steps: sea, then crest in two rises, foam on the tops, deep blue in the troughs */
            col = oc_scale(oc.sea, shade);
            col = oc_mix(col, oc_scale(oc.crest, shade), 0.5f * oc_smooth((hgt - 0.05f) * 4.0f) + 0.5f * oc_smooth((hgt - 0.32f) * 5.0f));
            col = oc_mix(col, oc.deep, 0.65f * oc_smooth((-hgt - 0.15f) * 4.0f));
            col = oc_mix(col, oc.foam, oc_smooth((hgt - 0.55f) * 7.0f));
            col = oc_mix(col, oc.hor, 0.7f * fres);
            col = oc_mix(col, oc.hor, fog);
            if (flash > 0.0f) col = oc_mix(col, oc.flash, flash * 0.3f * (0.3f + fres));
            col = oc_night(col, night);
            rec->flags = PVR_CMD_VERTEX;
            rec->x = wx; rec->y = hgt - pd_curve_drop(wx, wz); rec->z = wz;
            rec->u = rec->v = 0.0f;
            rec->argb = oc_pack(col);
            rec->oargb = 0u;
        }
    }
    oc_project(cam, oc_scr, oc_src, OC_NV);
    return 1;
}

/* the grid's rows as strips, each cut round the triangles that have no area on screen */
static __attribute__((noinline)) void oc_sea_send(void) {
    uint32_t sq;
    unsigned i, j;

    sq = sh4der_sqsend_begin();
    for (j = 0; j < OC_ROWS; j++) {
        const sh4der_sqsend_rec_t *r0 = &oc_scr[j * OC_VX], *r1 = &oc_scr[(j + 1u) * OC_VX];
        unsigned t = 0u, first, len;

        if (!sh4der_strip_rows_keep(&r0->x, &r1->x, 8u, OC_VX, SH4DER_GUARD_MIN_AREA2_PX, oc_keep)) continue;
        for (i = 0; i < OC_VX; i++) {
            oc_sidx[2u * i] = (uint16_t)(j * OC_VX + i);
            oc_sidx[2u * i + 1u] = (uint16_t)((j + 1u) * OC_VX + i);
        }
        while ((len = sh4der_strip_run(oc_keep, 2u * OC_COLS, &t, &first)) != 0u)
            sq = sh4der_sqsend_model(sq, oc_scr, &oc_sidx[first], len + 2u);
    }
    sh4der_sqsend_end(sq);
}

/* ---- the rings --------------------------------------------------------------------------------------------------- */

/* drop i lands: where (in front of the camera that drew the last frame), how big, how fast its rings run */
static void oc_ring_spawn(uint32_t i) {
    const oc_view_t *v = &oc.view;
    oc_ring_t *g = &oc.ring[i % OC_RINGS];
    const float lo = shz_fmaxf(v->r_bot + OC_RING_NEAR, 4.0f), hi = shz_fmaxf(OC_RING_FAR, lo + 4.0f);
    const float u1 = oc_rand(i, 11u);
    const float r = sh4der_fma_(hi - lo, u1 * sh4der_sqrt_(u1), lo);
    const float w = (r * v->cp - v->h * v->sp) * v->tan_x;
    const float x = (2.0f * oc_rand(i, 12u) - 1.0f) * 0.85f * w;

    g->x = v->eye[0] + r * v->fh[0] + x * v->sh[0];
    g->z = v->eye[2] + r * v->fh[2] + x * v->sh[2];
    g->rad = (0.7f + 0.6f * oc_rand(i, 13u)) * sh4der_fma_(0.02f, r, 1.0f);
    g->speed = 2.2f + 1.2f * oc_rand(i, 14u);
    g->born = (float)i * OC_RING_PERIOD;
    g->live = 1;
}

/* the drops that land in this step; a level that starts again empties the pool */
static void oc_rings_step(float t) {
    unsigned k;

    if (t < oc.last_t - 1.0e-3f || oc.ring_next == 0u) {
        for (k = 0; k < OC_RINGS; k++) oc.ring[k].live = 0;
        oc.ring_next = (uint32_t)(t * (1.0f / OC_RING_PERIOD)) + 1u;
    }
    if (t - (float)oc.ring_next * OC_RING_PERIOD > OC_RING_LIFE) oc.ring_next = (uint32_t)((t - OC_RING_LIFE) * (1.0f / OC_RING_PERIOD)) + 1u;
    while ((float)oc.ring_next * OC_RING_PERIOD <= t) {
        if (oc.view.ok) oc_ring_spawn(oc.ring_next);
        oc.ring_next++;
    }
}

/* one disc lying on the wave under it (sf: the wave there), its rings' band at `front` of its radius. Kept out of
   line, as oc_sea_build. */
static __attribute__((noinline)) void oc_ring_disc(sh4der_sqsend_rec_t *out, const oc_ring_t *g, const sh4der_water_surface_t *sf, float dist,
                                                   float front, float fade, uint32_t word) {
    const float c[3] = { g->x, sf->height + OC_RING_LIFT + 0.002f * dist - pd_curve_drop(g->x, g->z), g->z };
    const float au[3] = { g->rad, g->rad * sf->dx, 0.0f }, av[3] = { 0.0f, -g->rad * sf->dz, -g->rad };

    sh4der_ripple_disc(out, c, au, av, front, SH4DER_RIPPLE_WIDTH, fade, OC_CREST, word);
}

/* every disc alive this frame, lying on the waves, projected */
static __attribute__((noinline)) void oc_rings_build(const pd_cam_t *cam) {
    unsigned k;

    oc.nring = 0u;
    if (!oc.have_rings || !oc.view.ok) return;
    for (k = 0; k < OC_RINGS; k++) {
        const oc_ring_t *g = &oc.ring[k];
        const float age = oc.t - g->born;
        float d[3], depth, dist, fade, a;
        sh4der_water_surface_t sf;

        if (!g->live || age < 0.0f || age >= OC_RING_LIFE) continue;
        d[0] = g->x - cam->eye[0]; d[1] = -cam->eye[1]; d[2] = g->z - cam->eye[2];
        depth = sh4der_dot3_(d, cam->view.f);
        if (depth < g->rad + 1.5f) continue;
        dist = sh4der_sqrt_(sh4der_len2_(d[0], d[2]));
        oc_wave_at(OC_WAVES, g->x, g->z, oc_footprint(&oc.view, dist), &sf);
        a = age * (1.0f / OC_RING_LIFE);
        fade = (1.0f - a * a) * (1.0f - oc_smooth((dist - 26.0f) * (1.0f / 20.0f)));
        oc_ring_disc(&oc_ring_src[oc.nring * SH4DER_RIPPLE_VERTS], g, &sf, dist, a, fade, sh4der_ripple_word(OC_RING_H, sh4der_ripple_q(age, g->speed)));
        oc.nring++;
    }
    if (!oc.nring) return;
    oc_project(cam, oc_ring_scr, oc_ring_src, oc.nring * SH4DER_RIPPLE_VERTS);
}

/* each disc's cells that the travelling band still lights, as strips of three or four corners */
static void oc_rings_send(void) {
    uint32_t sq;
    unsigned d, j, k, c;

    if (!oc.nring || !sh4der_poly_hdr_ok((const uint32_t *)&oc_hdr_ring)) return;
    pvr_prim(&oc_hdr_ring, sizeof oc_hdr_ring);
    sq = sh4der_sqsend_begin();
    for (d = 0; d < oc.nring; d++) {
        const sh4der_sqsend_rec_t *g = &oc_ring_scr[d * SH4DER_RIPPLE_VERTS];

        for (j = 0; j < SH4DER_RIPPLE_BANDS; j++)
            for (k = 0; k < SH4DER_RIPPLE_SECTORS; k++) {
                unsigned idx[4], lit = 0u;
                const unsigned m = sh4der_ripple_cell(j, k, idx);
                uint16_t s[4];

                for (c = 0; c < m; c++) lit |= g[idx[c]].argb >> 24;
                if (!lit) continue;
                /* loop order 0 1 2 3 as a strip: 0 1 3 2 */
                s[0] = (uint16_t)idx[0]; s[1] = (uint16_t)idx[1];
                if (m == 4u) { s[2] = (uint16_t)idx[3]; s[3] = (uint16_t)idx[2]; }
                else s[2] = (uint16_t)idx[2];
                if (!sh4der_tri_area_px_ok(g[s[0]].x, g[s[0]].y, g[s[1]].x, g[s[1]].y, g[s[2]].x, g[s[2]].y, SH4DER_GUARD_MIN_AREA2_PX)) continue;
                if (m == 4u && !sh4der_tri_area_px_ok(g[s[1]].x, g[s[1]].y, g[s[2]].x, g[s[2]].y, g[s[3]].x, g[s[3]].y, SH4DER_GUARD_MIN_AREA2_PX)) continue;
                sq = sh4der_sqsend_model(sq, g, s, m);
            }
    }
    sh4der_sqsend_end(sq);
}

/* ---- the rain ---------------------------------------------------------------------------------------------------- */

/* the effect world's camera from the game's. The effect world turns its view by a yaw and a pitch with its right on the
   other side of the screen from the game's camera; its view planes are the same either way, so its axes are set to the
   game's own after the call, and the streaks land where the sea and the planes are drawn. */
static int oc_fx_camera(const pd_cam_t *cam) {
    const float *f = cam->view.f;
    unsigned k;

    if (!sh4der_fx_camera(&oc_fx, cam->eye[0], cam->eye[1], cam->eye[2], shz_atan2f(f[0], f[2]),
                          shz_asinf(sh4der_clamp_(f[1], -0.99f, 0.99f)), cam->fovy, (int)PD_SCREEN_W, (int)PD_SCREEN_H)) return 0;
    for (k = 0; k < 3u; k++) { oc_fx.right[k] = cam->view.r[k]; oc_fx.up[k] = cam->view.u[k]; oc_fx.fwd[k] = f[k]; }
    oc_fx.focal_px = cam->focal;
    return 1;
}

static void oc_rain_draw(const pd_cam_t *cam, float night, float flash) {
    oc_rgb_t c = oc_mix(oc_unpack(OC_RAIN), oc.flash, 0.5f * flash);
    const float weight = sh4der_sat_(oc.t * 0.5f);   /* the rain thickens over the level's first two seconds */

    if (!oc.have_rain || !oc_fx_camera(cam)) return;
    c = oc_scale(c, 1.0f - 0.3f * night);
    sh4der_emit_colour(&oc_rain2, c.r, c.g, c.b, 1.0f, SH4DER_EMIT_BLEND);
    (void)sh4der_emit_draw(&oc_rain2, &oc_fx, SH4DER_EMIT_TRI, weight);
    sh4der_emit_colour(&oc_rain, c.r, c.g, c.b, 1.0f, SH4DER_EMIT_BLEND);
    (void)sh4der_emit_draw(&oc_rain, &oc_fx, SH4DER_EMIT_TRI, weight);
}

/* ---- the world's calls ------------------------------------------------------------------------------------------- */

static void ocean_fini(void) {
    if (oc_ring_tex) pvr_mem_free(oc_ring_tex);
    oc_ring_tex = NULL;
    sh4der_emit_free(&oc_rain);
    sh4der_emit_free(&oc_rain2);
    oc.have_rings = oc.have_rain = 0;
}

static int ocean_init(void) {
    pvr_poly_cxt_t cxt;

    pd_curve_planet(OC_CURVE_R, OC_CURVE_START, OC_CURVE_SIDE);
    memset(&oc, 0, sizeof oc);
    oc.sea = oc_unpack(OC_SEA); oc.crest = oc_unpack(OC_CREST); oc.foam = oc_unpack(OC_FOAM); oc.deep = oc_unpack(OC_DEEP);
    oc.sky = oc_unpack(OC_SKY); oc.dark = oc_mix(oc.sky, oc_unpack(OC_DARK), 0.6f); oc.flash = oc_unpack(OC_FLASH);
    oc.hor = oc_mix(oc.sky, oc.crest, 0.32f);
    oc.top = oc_mix(oc.sky, oc_unpack(OC_DARK), 0.55f);

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky and the sea: colour only, smooth between corners */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&oc_hdr_op, &cxt);

    sh4der_ripple_texels(oc_ring_texels, SH4DER_RIPPLE_TEX, SH4DER_RIPPLE_CIRCLES, SH4DER_RIPPLE_WAVE);
    oc_ring_tex = pvr_mem_malloc(sizeof oc_ring_texels);
    if (oc_ring_tex) {
        pvr_txr_load(oc_ring_texels, oc_ring_tex, sizeof oc_ring_texels);   /* twiddled as it was written */
        sh4der_ripple_hdr(&oc_hdr_ring, oc_ring_tex, SH4DER_RIPPLE_TEX, PVR_FILTER_BILINEAR);
        oc.have_rings = 1;
    } else printf("paperdancers: no video memory for the ocean's rings\n");

    sh4der_fx_init(&oc_fx, (int)OC_SEED);
    sh4der_emit_init(&oc_rain, (int)OC_SEED);
    sh4der_emit_preset(&oc_rain, SH4DER_EMIT_RAIN);
    sh4der_emit_shape(&oc_rain, SH4DER_EMIT_STREAK, OC_RAIN_LEN, OC_RAIN_WIDTH, 0.03f, OC_RAIN_SPEED, 0.0f, 0.0f, 1.0f, 1.0f, OC_RAIN_ALPHA);
    sh4der_emit_contacts(&oc_rain, SH4DER_EMIT_CONTACT_NONE);
    sh4der_emit_init(&oc_rain2, (int)(OC_SEED + 1u));
    sh4der_emit_preset(&oc_rain2, SH4DER_EMIT_RAIN);
    sh4der_emit_shape(&oc_rain2, SH4DER_EMIT_STREAK, OC_RAIN2_LEN, OC_RAIN_WIDTH, 0.03f, OC_RAIN2_SPEED, 0.0f, 0.0f, 1.0f, 1.0f, OC_RAIN2_ALPHA);
    sh4der_emit_contacts(&oc_rain2, SH4DER_EMIT_CONTACT_NONE);
    (void)sh4der_emit_setup(&oc_rain);      /* short of video memory: the untextured streaks still draw */
    (void)sh4der_emit_setup(&oc_rain2);
    oc.have_rain = sh4der_poly_hdr_ok(oc_rain.hdr[SH4DER_EMIT_HDR_TRI_BLEND]) && sh4der_poly_hdr_ok(oc_rain2.hdr[SH4DER_EMIT_HDR_TRI_BLEND]);
    if (!sh4der_poly_hdr_ok((const uint32_t *)&oc_hdr_op)) {
        ocean_fini();                       /* a world whose init fails is never given its fini */
        return 0;
    }
    return 1;
}

static void ocean_step(float t, float dt, const pd_scroll_t *s) {
    const float ahead = oc_gust_at(t + (float)SH4DER_FX_AHEAD_FRAMES * PD_DT);
    const float cz = oc.view.ok ? oc.view.eye[2] : -s->dist, cx = oc.view.ok ? oc.view.eye[0] : 0.0f;

    oc.last_t = oc.t;
    oc.t = t;
    oc.wind = sh4der_fma_(shz_fminf(dt * 1.5f, 1.0f), s->speed - oc.wind, oc.wind);
    sh4der_fx_wind(&oc_fx, oc_gust_at(t), ahead, OC_WIND_DIR, oc.wind + OC_WIND_CALM, oc.wind + OC_WIND_GUST);
    sh4der_fx_step(&oc_fx, dt);
    /* one wet box round the camera, its floor the sea's mean level, 12 m of rain over it */
    (void)sh4der_fx_volume(&oc_fx, 0, cx, 6.0f, cz, 60.0f, 6.0f, 60.0f, SH4DER_FX_FEATHER, 1.0f, 0);
    oc_rings_step(t);
}

static void ocean_draw_op(const pd_cam_t *cam) {
    const float night = oc_night_at(oc.t), flash = oc_flash_at(oc.t);
    const int sea = oc_sea_build(cam, night, flash);

    if (!sh4der_poly_hdr_ok((const uint32_t *)&oc_hdr_op)) return;
    pvr_prim(&oc_hdr_op, sizeof oc_hdr_op);
    oc_sky_draw(oc_horizon_y(cam, &oc.view), night, flash);
    if (sea) oc_sea_send();
}

static void ocean_draw_tr(const pd_cam_t *cam) {
    const float night = oc_night_at(oc.t), flash = oc_flash_at(oc.t);

    oc_rings_build(cam);
    oc_rings_send();
    oc_rain_draw(cam, night, flash);
}

const pd_world_t pd_world_ocean = {
    "OCEAN",
    { OC_SEA, OC_CREST, OC_DEEP, OC_SKY, OC_FOAM, 0xff8a3bu },
    OC_SKY,                                 /* the storm sky */
    OC_SKY,
    OC_GROUND_Y,
    ocean_init, ocean_fini, ocean_step, NULL, ocean_draw_op, NULL, ocean_draw_tr,
};
