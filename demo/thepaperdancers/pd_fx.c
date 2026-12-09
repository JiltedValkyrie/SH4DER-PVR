/* The Paper Dancers: explosions, hit sparks, a plane's hit flash and the rings of a fallen guardian

   demo/thepaperdancers/pd_fx.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   WHAT IS ON SCREEN
   An explosion (pd_fx_explosion) is four things at once, so it reads on every level, on white ice as on dark lava:
     - a white-hot core and a turning four-pointed star, added to the picture (the spark pool, include/sh4der_spark.h);
     - streaks of light flung out in every direction, falling as they fly (the same pool's bursts);
     - a pop: a flat solid disc in the explosion's colour that swells, hollows into a ring and thins away;
     - torn paper: flat triangles in the explosion's colour, the paper's ivory and the level's loud colour, tumbling
       down with air drag, each one light on the side the sun sees and dark on the other, settling on the ground.
   A hit (pd_fx_hit) is a small white star, three short sparks and a small pop in the level's loud colour.
   A plane hit (pd_fx_plane_hit, pd_fx.h) throws sparks and paper in that plane's paint, pops a ring of its paint and
   starts its hit flash. The debris keeps most of the formation's speed for a moment, so it does not vanish behind.

   THE GUARDIAN'S RINGS (pd_fx_guardian_down). Three rings grow from the screen place given, one started every
   PD_FX_RING_GAP seconds, PD_FX_RING_W pixels wide, growing at PD_FX_RING_SPEED pixels per second. The picture under
   each ring is turned into its negative by one translucent polygon's blend (include/sh4der_negative.h): the layer's
   colour c and the colour on screen d give c (1 - d) + (1 - c) d per channel. The first ring is white, a full
   negative, and it is the explosion's flash: there is no other. The second inverts red and blue, the third green and
   blue, so each ring paints the level in a different pair of loud complements. Each ring is drawn as annuli (strips
   between two circles), so it fills only its own area. Its edges fade through grey over PD_FX_RING_EDGE pixels, and its
   strength eases down by PD_FX_RING_FADE as it reaches the far corner.

   WHY IT IS SAFE TO LOOK AT. A growing ring changes each pixel twice: once as its outer edge passes and once as its
   inner edge passes. With every ring growing at one speed, any three changes in a row at one pixel span exactly the time
   between two ring starts, so rings started more than a second apart keep every pixel under three changes per second
   (wiki/research/film-negatives.md, "Flashes: the limit and how rings keep under it"). This module never starts a ring
   sooner than PD_FX_RING_GAP after the one before, even when a second guardian falls while rings are still growing, and
   then grows the new rings from the same place as the old. The soft edges spread each change over a twentieth of a
   second. A plane's hit flash cannot restart within PD_FX_FLASH_GAP, and an explosion's core and pop are held under a
   set size in pixels, so an explosion right in front of the camera never fills the screen.

   DEPTH. The translucent list is sorted per pixel by its depth key (larger is nearer). Sparks, pops and paper use 1 /
   depth, the same as the world, and hide behind nearer solid models. The rings sit at PD_FX_RING_Z: over everything the
   world draws, under the HUD.

   PER FRAME, ON THE PVR: up to PD_FX_POOLS x SH4DER_SPARK_MAX additive quads, PD_FX_SCRAPS triangles, PD_FX_POPS pops of
   PD_FX_POP_SEG segments, and while a guardian falls one or two rings of PD_FX_RING_SEG segments. Video memory: the
   64 x 64 spark atlas (8 KB). */

#include <kos.h>
#include <sh4zam/shz_sh4zam.h>

#include "pd.h"
#include "pd_fx.h"
#include "pd_curve.h"
#include "sh4der_spark.h"
#include "sh4der_negative.h"
#include "sh4der_guard.h"

/* ---- settings ---------------------------------------------------------------------------------------------------- */

#define PD_FX_POOLS        4u               /* spark pools of SH4DER_SPARK_MAX quads each */
#define PD_FX_SCRAPS       96u              /* paper triangles in the air at once */
#define PD_FX_POPS         12u              /* pops at once */
#define PD_FX_RINGS_MAX    6u               /* negative rings queued or growing at once */

#define PD_FX_RING_W       120.0f           /* a ring's width, pixels */
#define PD_FX_RING_SPEED   200.0f           /* how fast a ring grows, pixels per second */
#define PD_FX_RING_GAP     1.2f             /* seconds from one ring's start to the next; over 1 s keeps the flips safe */
#define PD_FX_RING_EDGE    12.0f            /* the soft band at each edge of a ring, pixels */
#define PD_FX_RING_FADE    0.25f            /* strength a ring has lost by the time it reaches the farthest corner */
#define PD_FX_RING_SEG     64u              /* a ring's segments: its edge stays within half a pixel out to the corners */
#define PD_FX_POP_SEG      32u              /* a pop's segments */

#define PD_FX_POP_S        0.32f            /* a pop's life, seconds */
#define PD_FX_POP_PX_MAX   180.0f           /* a pop's radius on screen at most, pixels */
#define PD_FX_CORE_PX_MAX  120.0f           /* an explosion's core and star: half their size on screen at most, pixels */
#define PD_FX_SCRAP_DRAG   3.0f             /* the paper's air drag, per second: it falls at about 3 m/s at most */
#define PD_FX_CARRY        0.8f             /* share of the formation's speed a plane's debris keeps */
#define PD_FX_GRAVITY      9.8f             /* metres per second squared */

#define PD_FX_FLASH_TOP_S  0.05f            /* a hit flash holds full for this long before it fades */

/* the spark atlas: 64 x 64 grey texels, 2 x 2 cells of 32 */
#define PD_FX_ATLAS        64u
#define PD_FX_CELL_GLOW    0u               /* a soft round glow */
#define PD_FX_CELL_STAR    1u               /* a four-pointed star */
#define PD_FX_CELL_DOT     2u               /* a hard round dot */
#define PD_FX_CELL_STREAK  3u               /* a bar, soft across, for streaks */

#define PD_FX_PI           3.14159265358979f

/* the three rings' layer colours: white is the full negative; a channel at 255 is inverted, one at 0 is kept */
static const uint32_t ring_mask[3] = { 0xffffffu, 0xff00ffu, 0x00ffffu };

/* ---- state ------------------------------------------------------------------------------------------------------- */

typedef struct fx_scrap {
    float p[3], v[3];                       /* world metres, metres per second */
    float yaw, pitch, dyaw, dpitch;         /* its turn, radians, and how fast it turns */
    float size;                             /* metres from its middle to its corners */
    float age, life;                        /* seconds */
    uint32_t rgb;
    int on, landed;
} fx_scrap_t;

typedef struct fx_pop {
    float p[3];
    float r;                                /* its widest radius, metres */
    float age;
    uint32_t rgb;
    int on;
} fx_pop_t;

typedef struct fx_ring {
    float cx, cy;                           /* where it grows from, pixels */
    float age;                              /* seconds since it started; under 0 while it waits its turn */
    float end_s;                            /* the age at which its inner edge has passed the farthest corner */
    float inv_far;                          /* 1 / the distance to the farthest corner */
    uint32_t mask;
    int on;
} fx_ring_t;

static sh4der_spark_pool_t pools[PD_FX_POOLS];
static fx_scrap_t scraps[PD_FX_SCRAPS];
static fx_pop_t pops[PD_FX_POPS];
static fx_ring_t rings[PD_FX_RINGS_MAX];
static float flash_t[PD_PLAYERS];           /* seconds since each plane's flash started */
static unsigned scrap_next, pop_next;
static uint32_t rnd = 0x9e3779b9u;

static pvr_ptr_t atlas;
static int ready;                           /* the atlas and the headers are in place */
static pvr_poly_hdr_t hdr_flat __attribute__((aligned(32)));   /* pops and paper: blended by alpha, depth tested */
static pvr_poly_hdr_t hdr_neg __attribute__((aligned(32)));    /* the rings: the negative's blend, keeping 1 - c */
static float circ[PD_FX_RING_SEG][2];       /* the unit circle, PD_FX_RING_SEG points */
static pvr_vertex_t sv[2u * (PD_FX_RING_SEG + 1u)] __attribute__((aligned(32)));   /* one strip being sent */
static uint8_t keep[2u * PD_FX_RING_SEG];

/* ---- small helpers ----------------------------------------------------------------------------------------------- */

static float rand01(void) {
    rnd = rnd * 1664525u + 1013904223u;
    return (float)(rnd >> 8) * (1.0f / 16777216.0f);
}

static float rand_pm(void) { return sh4der_fma_(rand01(), 2.0f, -1.0f); }

/* each channel of a colour times k (0 .. 1) */
static uint32_t rgb_scale(uint32_t rgb, float k) {
    const uint32_t g = (uint32_t)(sh4der_sat_(k) * 256.0f);
    const uint32_t r = (((rgb >> 16) & 255u) * g) >> 8, gg = (((rgb >> 8) & 255u) * g) >> 8, b = ((rgb & 255u) * g) >> 8;

    return (r > 255u ? 255u : r) << 16 | (gg > 255u ? 255u : gg) << 8 | (b > 255u ? 255u : b);
}

/* a colour moved toward another by t (0 .. 1) */
static uint32_t rgb_mix(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0u;
    unsigned sh;

    for (sh = 0; sh < 24u; sh += 8u)
        out |= (uint32_t)(sh4der_lerp_((float)((a >> sh) & 255u), (float)((b >> sh) & 255u), sh4der_sat_(t)) + 0.5f) << sh;
    return out;
}

static uint32_t level_rgb(unsigned role, uint32_t fallback) {
    const pd_world_t *w = pd_world_now();

    return w ? w->pal[role] : fallback;
}

static sh4der_spark_pool_t *pool_pick(void) {
    unsigned i, best = 0;

    for (i = 1; i < PD_FX_POOLS; i++)
        if (pools[i].live < pools[best].live) best = i;
    return &pools[best];
}

/* a world point's depth along the camera, and its place in the view (x right, y up, z depth); the point is drawn on
   the bent world, lowered by the drop at its own place (pd_curve.h) */
static float view_of(const pd_cam_t *c, const float p[3], float out[3]) {
    const float d[3] = { p[0] - c->view.e[0], p[1] - pd_curve_drop(p[0], p[2]) - c->view.e[1], p[2] - c->view.e[2] };

    out[0] = sh4der_dot3_(d, c->view.r);
    out[1] = sh4der_dot3_(d, c->view.u);
    out[2] = sh4der_dot3_(d, c->view.f);
    return out[2];
}

/* the most world metres a thing at p may measure and still be under px pixels on screen */
static float px_cap(const float p[3], float px, float want) {
    const pd_cam_t *c = &pd_game.cam;
    float v[3];
    const float z = view_of(c, p, v);

    if (!(z > c->near) || !(c->focal > 0.0f)) return want;
    return shz_fminf(want, px * z * sh4der_recip_pos_(c->focal));
}

/* ---- spawning ---------------------------------------------------------------------------------------------------- */

static void scrap_add(const float p[3], const float v[3], float size, uint32_t rgb, float life) {
    fx_scrap_t *s = &scraps[scrap_next];
    unsigned k;

    scrap_next = (scrap_next + 1u) % PD_FX_SCRAPS;     /* the oldest makes way */
    for (k = 0; k < 3u; k++) { s->p[k] = p[k]; s->v[k] = v[k]; }
    s->yaw = rand01() * (2.0f * PD_FX_PI);
    s->pitch = rand01() * (2.0f * PD_FX_PI);
    s->dyaw = rand_pm() * 9.0f;
    s->dpitch = rand_pm() * 12.0f;
    s->size = size;
    s->age = 0.0f;
    s->life = life;
    s->rgb = rgb;
    s->on = 1;
    s->landed = 0;
}

static void pop_add(const float p[3], float r, uint32_t rgb) {
    fx_pop_t *q = &pops[pop_next];

    pop_next = (pop_next + 1u) % PD_FX_POPS;
    q->p[0] = p[0]; q->p[1] = p[1]; q->p[2] = p[2];
    q->r = r;
    q->age = 0.0f;
    q->rgb = rgb;
    q->on = 1;
}

/* n paper triangles flung from p at up to `speed`, plus a carried velocity (NULL: none), in the colours given */
static void paper_burst(const float p[3], const float carry[3], unsigned n, float speed, float size,
                        const uint32_t *rgb, unsigned nrgb) {
    unsigned i, k;

    for (i = 0; i < n; i++) {
        float v[3], at[3];

        v[0] = rand_pm() * speed;
        v[1] = sh4der_fma_(rand01(), speed, 0.3f * speed);   /* mostly upward first, then the drag and gravity win */
        v[2] = rand_pm() * speed;
        for (k = 0; k < 3u; k++) {
            if (carry) v[k] += carry[k];
            at[k] = sh4der_fma_(v[k], 0.03f, p[k]);
        }
        scrap_add(at, v, size * sh4der_fma_(rand01(), 0.6f, 0.7f), rgb[i % nrgb], sh4der_fma_(rand01(), 0.6f, 1.1f));
    }
}

/* sparks flung from p in every direction; with a carried velocity each streak is moved along with it */
static void spark_burst(const float p[3], const float carry[3], unsigned n, float speed, float len, float width,
                        uint32_t rgb, float life) {
    static const float up[3] = { 0.0f, 1.0f, 0.0f };
    sh4der_spark_pool_t *pool = pool_pick();
    unsigned i, k;

    sh4der_spark_burst(pool, p, up, n, PD_FX_PI, speed, 0.5f * len, len, width, 0xff000000u | rgb, life, PD_FX_CELL_STREAK);
    if (!carry) return;
    for (i = 0; i < SH4DER_SPARK_MAX; i++) {          /* the streaks just made: born this step at p */
        sh4der_spark_t *s = &pool->s[i];

        if (s->shape != SH4DER_SPARK_STREAK || s->age_ms || s->q[0] != p[0] || s->q[1] != p[1] || s->q[2] != p[2]) continue;
        for (k = 0; k < 3u; k++) s->v[k] += carry[k];
    }
}

void pd_fx_explosion(const float pos[3], float size, uint32_t rgb) {
    sh4der_spark_pool_t *pool;
    uint32_t cols[3];
    unsigned n;
    float half;

    if (!pos || !sh4der_finite_(size) || !(size > 0.0f)) return;
    rgb &= 0xffffffu;
    cols[0] = rgb;
    cols[1] = PD_PAPER_RGB;
    cols[2] = level_rgb(PD_PAL_ACCENT, 0xffffffu);

    pool = pool_pick();
    half = px_cap(pos, PD_FX_CORE_PX_MAX, 0.32f * size);
    sh4der_spark_billboard(pool, pos, half, 0.0f, 0xff000000u | rgb_mix(rgb, 0xffffffu, 0.7f), 0.2f, PD_FX_CELL_GLOW,
                           SH4DER_SPARK_KEEP);
    half = px_cap(pos, PD_FX_CORE_PX_MAX, 0.55f * size);
    sh4der_spark_billboard(pool_pick(), pos, half, rand01() * PD_FX_PI, 0xff000000u | rgb, 0.36f, PD_FX_CELL_STAR, 0u);
    spark_burst(pos, NULL, 10u, sh4der_fma_(size, 5.0f, 2.0f), 0.35f * size, 0.03f * size, rgb_mix(rgb, 0xffffffu, 0.35f), 0.5f);
    pop_add(pos, 0.6f * size, rgb);
    n = 8u + (unsigned)(size * 2.0f);
    if (n > 16u) n = 16u;
    paper_burst(pos, NULL, n, sh4der_fma_(size, 1.5f, 1.0f), 0.12f * sh4der_fma_(size, 0.5f, 1.0f), cols, 3u);
}

void pd_fx_hit(const float pos[3]) {
    if (!pos) return;
    sh4der_spark_billboard(pool_pick(), pos, px_cap(pos, 40.0f, 0.22f), rand01() * PD_FX_PI, 0xffffffffu, 0.12f,
                           PD_FX_CELL_STAR, 0u);
    spark_burst(pos, NULL, 3u, 4.0f, 0.2f, 0.02f, 0xffe9a0u, 0.22f);
    pop_add(pos, 0.2f, level_rgb(PD_PAL_ACCENT, 0xffffffu));
}

void pd_fx_plane_hit(unsigned seat, const float pos[3]) {
    float carry[3];
    uint32_t cols[2];
    unsigned k;

    if (seat >= PD_PLAYERS || !pos) return;
    for (k = 0; k < 3u; k++) carry[k] = PD_FWD[k] * pd_game.scroll.speed * PD_FX_CARRY;
    cols[0] = pd_seat_paint[seat];
    cols[1] = PD_PAPER_RGB;
    sh4der_spark_billboard(pool_pick(), pos, px_cap(pos, 60.0f, 0.4f), rand01() * PD_FX_PI, 0xffffffffu, 0.16f,
                           PD_FX_CELL_STAR, 0u);
    spark_burst(pos, carry, 6u, 5.0f, 0.3f, 0.025f, pd_seat_paint[seat], 0.4f);
    paper_burst(pos, carry, 5u, 1.8f, 0.1f, cols, 2u);
    pop_add(pos, 0.5f, pd_seat_paint[seat]);
    if (ready && flash_t[seat] >= PD_FX_FLASH_GAP) flash_t[seat] = 0.0f;   /* no flash when the step never runs */
}

float pd_fx_plane_flash(unsigned seat) {
    float t, x;

    if (seat >= PD_PLAYERS) return 0.0f;
    t = flash_t[seat];
    if (t >= PD_FX_FLASH_S) return 0.0f;
    if (t < PD_FX_FLASH_TOP_S) return 1.0f;
    x = 1.0f - (t - PD_FX_FLASH_TOP_S) * (1.0f / (PD_FX_FLASH_S - PD_FX_FLASH_TOP_S));
    return x * x;
}

uint32_t pd_fx_flash_paint(uint32_t paint_rgb, float flash) {
    return rgb_mix(paint_rgb & 0xffffffu, 0xffffffu, flash);
}

void pd_fx_guardian_down(float sx, float sy) {
    float start = 0.0f, dx, dy, far;
    unsigned i, k;

    if (!sh4der_finite_(sx) || !sh4der_finite_(sy)) { sx = 0.5f * (float)PD_SCREEN_W; sy = 0.5f * (float)PD_SCREEN_H; }
    /* the first ring may not start sooner than PD_FX_RING_GAP after the last ring started or queued, and grows from the
       same place as the rings still on screen: the three-changes-per-second rule holds only for rings of one centre */
    for (i = 0; i < PD_FX_RINGS_MAX; i++)
        if (rings[i].on) {
            start = shz_fmaxf(start, PD_FX_RING_GAP - rings[i].age);
            sx = rings[i].cx;
            sy = rings[i].cy;
        }
    dx = shz_fmaxf(sx, (float)PD_SCREEN_W - sx);
    dy = shz_fmaxf(sy, (float)PD_SCREEN_H - sy);
    far = shz_sqrtf(dx * dx + dy * dy);
    for (k = 0; k < 3u; k++) {
        fx_ring_t *r = NULL;

        for (i = 0; i < PD_FX_RINGS_MAX && !r; i++)
            if (!rings[i].on) r = &rings[i];
        if (!r) return;                                 /* full: the rings already queued are enough */
        r->cx = sx;
        r->cy = sy;
        r->age = -(start + (float)k * PD_FX_RING_GAP);
        r->end_s = (far + PD_FX_RING_W + 1.0f) * (1.0f / PD_FX_RING_SPEED);
        r->inv_far = sh4der_recip_pos_(shz_fmaxf(far, 1.0f));
        r->mask = ring_mask[k];
        r->on = 1;
    }
}

/* ---- the rule step ----------------------------------------------------------------------------------------------- */

void pd_fx_step(float dt) {
    static const float gravity[3] = { 0.0f, -PD_FX_GRAVITY, 0.0f };
    const float ground = pd_game.scroll.ground_y;
    const float drag = 1.0f - sh4der_sat_(PD_FX_SCRAP_DRAG * dt);
    unsigned i, k;

    if (pd_game.state == PD_ST_PAUSE || !(dt > 0.0f)) return;
    for (i = 0; i < PD_FX_POOLS; i++) sh4der_spark_update(&pools[i], dt, gravity);
    for (i = 0; i < PD_PLAYERS; i++) if (flash_t[i] < 60.0f) flash_t[i] += dt;

    for (i = 0; i < PD_FX_SCRAPS; i++) {
        fx_scrap_t *s = &scraps[i];

        if (!s->on) continue;
        s->age += dt;
        if (s->age >= s->life) { s->on = 0; continue; }
        if (s->landed) continue;
        s->v[1] -= PD_FX_GRAVITY * dt;
        for (k = 0; k < 3u; k++) {
            s->v[k] *= drag;
            s->p[k] = sh4der_fma_(s->v[k], dt, s->p[k]);
        }
        s->yaw += s->dyaw * dt;
        s->pitch += s->dpitch * dt;
        if (s->p[1] < ground + 0.03f) {                 /* settled: it lies flat on the ground until it fades */
            s->p[1] = ground + 0.03f;
            s->pitch = 0.5f * PD_FX_PI;
            s->landed = 1;
        }
    }
    for (i = 0; i < PD_FX_POPS; i++)
        if (pops[i].on && (pops[i].age += dt) >= PD_FX_POP_S) pops[i].on = 0;
    for (i = 0; i < PD_FX_RINGS_MAX; i++)
        if (rings[i].on && (rings[i].age += dt) >= rings[i].end_s) rings[i].on = 0;
}

/* ---- drawing: discs and bands in screen pixels ------------------------------------------------------------------- */

/* the strip sv[0 .. nv - 1] sent in runs, with every triangle that has no area on screen left out */
static void strip_send(const pvr_poly_hdr_t *hd, unsigned nv, int rows) {
    unsigned t = 0, first, len, i, ntri = nv - 2u;
    int sent = 0;

    if (nv < 3u) return;
    if (rows) sh4der_strip_rows_keep(&sv[0].x, &sv[1].x, 16u, nv / 2u, SH4DER_GUARD_MIN_AREA2_PX, keep);
    else
        for (i = 0; i < ntri; i++)
            keep[i] = (uint8_t)sh4der_tri_area_px_ok(sv[i].x, sv[i].y, sv[i + 1u].x, sv[i + 1u].y, sv[i + 2u].x, sv[i + 2u].y,
                                                     SH4DER_GUARD_MIN_AREA2_PX);
    while ((len = sh4der_strip_run(keep, ntri, &t, &first)) != 0u) {
        pvr_vertex_t *last = &sv[first + len + 1u];

        if (!sent) { pvr_prim(hd, sizeof *hd); sent = 1; }
        last->flags = PVR_CMD_VERTEX_EOL;
        pvr_prim(&sv[first], (len + 2u) * sizeof sv[0]);
        last->flags = PVR_CMD_VERTEX;
    }
}

static void sv_set(pvr_vertex_t *v, float x, float y, float z, uint32_t argb) {
    v->flags = PVR_CMD_VERTEX;
    v->x = x; v->y = y; v->z = z;
    v->u = v->v = 0.0f;
    v->argb = argb;
    v->oargb = 0u;
}

/* a filled disc round (cx, cy), corners in the order 0, 1, n-1, 2, n-2 .. so it is one strip with no thin triangles;
   `step` picks every step-th point of the circle table */
static void disc_send(const pvr_poly_hdr_t *hd, float cx, float cy, float r, float z, uint32_t argb, unsigned step) {
    const unsigned n = PD_FX_RING_SEG / step;
    unsigned i, lo = 1u, hi = n - 1u;

    if (!(r >= 1.0f)) return;
    for (i = 0; i < n; i++) {
        const unsigned k = i == 0u ? 0u : (i & 1u) ? lo++ : hi--;
        const float *c = circ[k * step];

        sv_set(&sv[i], shz_fmaf(r, c[0], cx), shz_fmaf(r, c[1], cy), z, argb);
    }
    strip_send(hd, n, 0);
}

/* the band between two circles round (cx, cy): radius r0 in colour c0, r1 in c1 (Gouraud between) */
static void band_send(const pvr_poly_hdr_t *hd, float cx, float cy, float r0, float r1, uint32_t c0, uint32_t c1, float z,
                      unsigned step) {
    const unsigned n = PD_FX_RING_SEG / step;
    unsigned i;

    if (!(r1 - r0 >= 1.0f)) return;
    for (i = 0; i <= n; i++) {
        const float *c = circ[(i * step) % PD_FX_RING_SEG];   /* the last point is the first again, bit for bit */

        sv_set(&sv[2u * i], shz_fmaf(r0, c[0], cx), shz_fmaf(r0, c[1], cy), z, c0);
        sv_set(&sv[2u * i + 1u], shz_fmaf(r1, c[0], cx), shz_fmaf(r1, c[1], cy), z, c1);
    }
    strip_send(hd, 2u * (n + 1u), 1);
}

/* one negative ring now: a disc while it is young, then a soft-edged band */
static void ring_draw(const fx_ring_t *r) {
    const float out = r->age * PD_FX_RING_SPEED, in = out - PD_FX_RING_W;
    const float e = shz_fminf(PD_FX_RING_EDGE, 0.5f * out);
    const float k = 1.0f - PD_FX_RING_FADE * sh4der_sat_(out * r->inv_far);
    const uint32_t c = 0xff000000u | rgb_scale(r->mask, k), none = 0xff000000u;

    if (!(out > 0.0f)) return;
    if (in < 1.0f) {
        disc_send(&hdr_neg, r->cx, r->cy, out - e, PD_FX_RING_Z, c, 1u);
        if (out - e >= 1.0f) band_send(&hdr_neg, r->cx, r->cy, out - e, out, c, none, PD_FX_RING_Z, 1u);
        else disc_send(&hdr_neg, r->cx, r->cy, out, PD_FX_RING_Z, c, 1u);
        return;
    }
    band_send(&hdr_neg, r->cx, r->cy, in, in + PD_FX_RING_EDGE, none, c, PD_FX_RING_Z, 1u);
    band_send(&hdr_neg, r->cx, r->cy, in + PD_FX_RING_EDGE, out - PD_FX_RING_EDGE, c, c, PD_FX_RING_Z, 1u);
    band_send(&hdr_neg, r->cx, r->cy, out - PD_FX_RING_EDGE, out, c, none, PD_FX_RING_Z, 1u);
}

/* one pop: a solid disc that swells, hollows into a ring and thins away */
static void pop_draw(const pd_cam_t *cam, const fx_pop_t *q) {
    const float x = q->age * (1.0f / PD_FX_POP_S), ox = 1.0f - x;
    float v[3], iz, rpx, rin, alpha;
    uint32_t argb;

    if (!(view_of(cam, q->p, v) > cam->near)) return;
    iz = sh4der_recip_pos_(v[2]);
    rpx = shz_fminf(q->r * (1.0f - ox * ox * ox) * cam->focal * iz, PD_FX_POP_PX_MAX);
    rin = rpx * x * x * (3.0f - 2.0f * x);
    alpha = x < 0.8f ? 1.0f : (1.0f - x) * 5.0f;
    argb = (uint32_t)(sh4der_sat_(alpha) * 255.0f) << 24 | q->rgb;
    if (rin < 1.0f) disc_send(&hdr_flat, shz_fmaf(cam->focal * iz, v[0], 320.0f), shz_fmaf(-cam->focal * iz, v[1], 240.0f), rpx,
                              iz, argb, PD_FX_RING_SEG / PD_FX_POP_SEG);
    else band_send(&hdr_flat, shz_fmaf(cam->focal * iz, v[0], 320.0f), shz_fmaf(-cam->focal * iz, v[1], 240.0f), rin, rpx, argb,
                   argb, iz, PD_FX_RING_SEG / PD_FX_POP_SEG);
}

/* one paper triangle, flat: light on the side the sun sees, dark on the other */
static void scrap_draw(const pd_cam_t *cam, const fx_scrap_t *s) {
    static const float shape[3][2] = { { 0.0f, 1.0f }, { -0.85f, -0.55f }, { 0.9f, -0.45f } };
    float sy, cy, sp, cp, w[3][3], vv[3][3], n[3], toeye[3], lit, alpha, iz;
    pvr_vertex_t tv[3] __attribute__((aligned(32)));
    uint32_t argb;
    unsigned i, k;

    sh4der_sincos_(s->yaw, &sy, &cy);
    sh4der_sincos_(s->pitch, &sp, &cp);
    for (i = 0; i < 3u; i++) {                          /* the shape turned about x by pitch, then about y by yaw */
        const float lx = shape[i][0] * s->size, ly = shape[i][1] * s->size;
        const float ry = ly * cp, rz = ly * sp;

        w[i][0] = s->p[0] + lx * cy + rz * sy;
        w[i][1] = s->p[1] + ry;
        w[i][2] = s->p[2] - lx * sy + rz * cy;
        if (!(view_of(cam, w[i], vv[i]) > cam->near)) return;
    }
    if (!sh4der_tri_area_ok(vv[0], vv[1], vv[2], cam->near, SH4DER_GUARD_MIN_AREA2)) return;
    n[0] = cp * sy; n[1] = -sp; n[2] = cp * cy;         /* the paper's normal: local z turned the same way */
    for (k = 0; k < 3u; k++) toeye[k] = cam->view.e[k] - s->p[k];
    lit = n[0] * PD_SUN_X + n[1] * PD_SUN_Y + n[2] * PD_SUN_Z;
    if (sh4der_dot3_(n, toeye) < 0.0f) lit = -lit;      /* the side the eye sees */
    alpha = sh4der_sat_((s->life - s->age) * 4.0f);     /* the last quarter second fades out */
    argb = (uint32_t)(alpha * 255.0f) << 24 | (lit > 0.0f ? s->rgb : rgb_scale(s->rgb, 0.55f));
    for (i = 0; i < 3u; i++) {
        iz = sh4der_recip_pos_(vv[i][2]);
        sv_set(&tv[i], shz_fmaf(cam->focal * iz, vv[i][0], 320.0f), shz_fmaf(-cam->focal * iz, vv[i][1], 240.0f), iz, argb);
    }
    tv[2].flags = PVR_CMD_VERTEX_EOL;
    pvr_prim(tv, sizeof tv);
}

void pd_fx_draw_tr(const pd_cam_t *cam) {
    sh4der_spark_view_t view;
    sh4der_spark_screen_t screen;
    unsigned i, k, any;

    if (!ready || !cam) return;

    /* the paper, under one header */
    for (i = 0, any = 0; i < PD_FX_SCRAPS; i++) {
        if (!scraps[i].on) continue;
        if (!any) { pvr_prim(&hdr_flat, sizeof hdr_flat); any = 1; }
        scrap_draw(cam, &scraps[i]);
    }
    for (i = 0; i < PD_FX_POPS; i++)
        if (pops[i].on) pop_draw(cam, &pops[i]);

    /* the sparks: the shared spark header is bound to this module's atlas each frame, so a world that also draws
       sparks with its own atlas cannot leave ours pointing at its texture */
    if (sh4der_spark_init(atlas, (int)PD_FX_ATLAS, (int)PD_FX_ATLAS, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED)) {
        for (k = 0; k < 3u; k++) {
            view.right[k] = cam->view.r[k];
            view.up[k] = cam->view.u[k];
            view.fwd[k] = cam->view.f[k];
            view.eye[k] = cam->view.e[k];
        }
        view.near_z = cam->near;
        view.focal_px = cam->focal;
        view.min_px = SH4DER_SPARK_MIN_PX;
        view.inset = SH4DER_SPARK_INSET;
        view.cols = view.rows = 2u;
        screen = sh4der_spark_screen_make(0.5f * (float)PD_SCREEN_W, 0.5f * (float)PD_SCREEN_H, cam->focal);
        for (i = 0; i < PD_FX_POOLS; i++) {   /* a copy, lowered onto the bent world: the pool itself stays flat */
            static sh4der_spark_pool_t bent;
            unsigned j;

            if (!pools[i].live) continue;
            bent = pools[i];
            for (j = 0; j < SH4DER_SPARK_MAX; j++) {
                sh4der_spark_t *q = &bent.s[j];

                if (!q->life_ms) continue;
                q->p[1] -= pd_curve_drop(q->p[0], q->p[2]);
                if (q->shape == SH4DER_SPARK_STREAK) q->q[1] -= pd_curve_drop(q->q[0], q->q[2]);
            }
            (void)sh4der_spark_draw(&bent, &view, &screen);
        }
    }

    /* the guardian's rings, last in the list's order and over everything by their depth key */
    for (i = 0; i < PD_FX_RINGS_MAX; i++)
        if (rings[i].on && rings[i].age > 0.0f) ring_draw(&rings[i]);
}

/* ---- load and reset ---------------------------------------------------------------------------------------------- */

/* the four cells of the spark atlas, grey (the vertex colour gives the colour) */
static float atlas_texel(unsigned cell, float u, float v) {
    const float au = shz_fabsf(u), av = shz_fabsf(v), d = shz_sqrtf(u * u + v * v);
    float a, b;

    switch (cell) {
    case PD_FX_CELL_GLOW:
        a = sh4der_sat_(1.3f * (1.0f - d));
        return a * a * (3.0f - 2.0f * a);
    case PD_FX_CELL_STAR:
        a = sh4der_sat_(1.0f - au) * sh4der_sat_(1.0f - 7.0f * av);
        b = sh4der_sat_(1.0f - av) * sh4der_sat_(1.0f - 7.0f * au);
        return shz_fmaxf(shz_fmaxf(a, b), sh4der_sat_(1.0f - 2.6f * d));
    case PD_FX_CELL_DOT:
        return sh4der_sat_((0.8f - d) * 16.0f);
    default:                                            /* the streak: u along it, v across */
        return sh4der_sat_(1.6f * (1.0f - av)) * sh4der_sat_(5.0f * (1.0f - au));
    }
}

static int atlas_make(void) {
    static uint16_t tex[PD_FX_ATLAS * PD_FX_ATLAS] __attribute__((aligned(32)));
    const unsigned half = PD_FX_ATLAS / 2u;
    const float step = 2.0f / (float)half;
    unsigned x, y;

    for (y = 0; y < PD_FX_ATLAS; y++)
        for (x = 0; x < PD_FX_ATLAS; x++) {
            const unsigned cell = (y / half) * 2u + x / half;
            const float u = sh4der_fma_((float)(x % half) + 0.5f, step, -1.0f), v = sh4der_fma_((float)(y % half) + 0.5f, step, -1.0f);
            const float i = sh4der_sat_(atlas_texel(cell, u, v));
            const unsigned r5 = (unsigned)sh4der_fma_(i, 31.0f, 0.5f), g6 = (unsigned)sh4der_fma_(i, 63.0f, 0.5f);

            tex[y * PD_FX_ATLAS + x] = (uint16_t)(r5 << 11 | g6 << 5 | r5);
        }
    atlas = pvr_mem_malloc(sizeof tex);
    if (!atlas) return 0;
    pvr_txr_load(tex, atlas, sizeof tex);
    return 1;
}

void pd_fx_reset(void) {
    unsigned i;

    for (i = 0; i < PD_FX_POOLS; i++) sh4der_spark_reset(&pools[i]);
    memset(scraps, 0, sizeof scraps);
    memset(pops, 0, sizeof pops);
    memset(rings, 0, sizeof rings);
    for (i = 0; i < PD_PLAYERS; i++) flash_t[i] = 60.0f;
    scrap_next = pop_next = 0u;
    rnd = 0x9e3779b9u;
}

int pd_fx_init(void) {
    pvr_poly_cxt_t cxt;
    unsigned i;

    ready = 0;
    pd_fx_reset();
    for (i = 0; i < PD_FX_RING_SEG; i++)
        sh4der_sincos_((float)i * (2.0f * PD_FX_PI / (float)PD_FX_RING_SEG), &circ[i][1], &circ[i][0]);

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_INVSRCALPHA;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;         /* hidden behind nearer solid models */
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_flat, &cxt);
    sh4der_negative_hdr(&hdr_neg, 1, PVR_DEPTHCMP_ALWAYS);
    if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr_flat) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_neg)) return 0;
    if (!atlas_make()) return 0;
    ready = 1;
    return 1;
}

void pd_fx_fini(void) {
    ready = 0;
    if (atlas) pvr_mem_free(atlas);
    atlas = NULL;
}
