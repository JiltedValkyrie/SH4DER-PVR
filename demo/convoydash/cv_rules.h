/* Convoy Dash: the rules of a run, no KallistiOS in it

   demo/convoydash/cv_rules.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A run is a hover craft on a winding road across five flat planets, one after the other, against a clock. This file
   is everything about a run that is not drawing: the road's bends, the craft's speed and place across the road, the
   convoy's craft to overtake, crashes, the clock and its extensions, the score, and a driver that plays by itself
   for the title screen. test/cv_rules_test.c runs it on the host.

   PLACES. A place on the road is a distance along it in metres (s) and a distance across it from its middle (l,
   positive to the right). The road is CV_LAP_M long: CV_PLANETS zones of CV_ZONE_M each, then round again (a lap).
   A zone's end is a checkpoint.

   THE FRAME THE WORLD IS DRAWN IN. Each frame the world is drawn in a frame of its own: the origin on the road's
   middle at the player's s, -z along the road there, +x to the right, y up. cv_road_local gives the road's middle
   line in that frame, in steps of CV_STEP_M tied to the road (so a stripe painted on a step stays on it). The ground
   texture's place under that frame is run.theta (the frame's turn in the world) and run.gu, run.gv (the origin's
   place in the world, in ground tiles, wrapped): cv_ground_uv turns a point of the frame into the ground's texture
   coordinates, one mapping for the whole ground. */

#ifndef CV_RULES_H
#define CV_RULES_H

#include <stdint.h>
#include <string.h>
#include "sh4der_core.h"

#define CV_PLANETS      5u
#define CV_ZONE_M       3000.0f             /* one planet's road */
#define CV_LAP_M        (CV_ZONE_M * (float)CV_PLANETS)
#define CV_SEGS         10u                 /* bends per zone, CV_ZONE_M / CV_SEGS each */
#define CV_ROAD_W       7.0f                /* the road's half width */
#define CV_EDGE_M       1.6f                /* the posts stand this far outside the road's edge */
#define CV_STEP_M       6.0f                /* the road's middle line is sampled this far apart */
#define CV_SAMPLES      29u                 /* samples per frame: two steps behind the player to about 150 m ahead */
#define CV_TILE_M       12.0f               /* one copy of the ground texture on the ground: larger puts the level bands further off */
#define CV_SPEED_MAX    75.0f               /* m/s on the first lap */
#define CV_SPEED_LAP    5.0f                /* more per lap */
#define CV_SPEED_TOP    95.0f               /* and never over this */
#define CV_ACCEL        18.0f               /* m/s^2 from a stop, falling to 0 at the top speed */
#define CV_COAST        6.0f                /* m/s^2 lost with the throttle let go */
#define CV_BRAKE        40.0f
#define CV_OFFROAD      30.0f               /* m/s^2 lost outside the road's edge, above CV_OFFROAD_V */
#define CV_OFFROAD_V    30.0f
#define CV_STEER        16.0f               /* m/s across the road at full stick */
#define CV_STEER_V      30.0f               /* below this speed the steering is weaker in proportion */
#define CV_DRIFT        0.4f                /* a bend pushes the craft outward: curvature x speed^2 x this, m/s */
#define CV_TRAFFIC      6u                  /* convoy craft on the road at once */
#define CV_GAP_M        60.0f               /* the convoy's craft are at least this far apart along the road */
#define CV_HIT_S        2.8f                /* a crash: closer than this along the road */
#define CV_HIT_L        1.8f                /* and this across it */
#define CV_SCRAPE_L     2.4f                /* closer than this across: a scrape, speed lost */
#define CV_SCRAPE       20.0f               /* m/s^2 lost while scraping */
#define CV_SPIN_S       1.4f                /* a crash: seconds spinning with no control */
#define CV_SAFE_S       3.0f                /* seconds after a crash in which nothing can crash the craft again */
#define CV_TIME_START   60.0f               /* seconds on the clock at the start */
#define CV_TIME_EXT     45.0f               /* seconds a checkpoint adds on the first lap */
#define CV_TIME_EXT_LAP 3.0f                /* fewer per lap */
#define CV_TIME_EXT_MIN 30.0f
#define CV_PTS_PASS     200u                /* points per craft overtaken */
#define CV_PTS_SECOND   100u                /* points per second left at a checkpoint */
#define CV_PTS_CLEAN    5000u               /* points for a zone with no crash */

enum { CV_EV_CRASH = 1u, CV_EV_SCRAPE = 2u, CV_EV_PASS = 4u, CV_EV_CHECKPOINT = 8u, CV_EV_TIMEUP = 16u, CV_EV_LAP = 32u };

typedef struct { float steer, gas, brake; } cv_in_t;      /* -1 .. 1, 0 .. 1, 0 .. 1 */

typedef struct {
    float d;                                /* metres ahead of the player along the road (behind when under 0) */
    float lane, l;                          /* its lane's middle, and its place across the road now */
    float v, phase;
    uint8_t on, passed, hull;
} cv_traffic_t;

typedef struct {
    float s, l, v;                          /* the player: along the lap (0 .. CV_LAP_M), across, speed */
    float steer;                            /* the stick as it was last step, for the craft's lean */
    float spin, safe;                       /* seconds left of a crash's spin, and of the time nothing can crash it */
    float theta, gu, gv;                    /* the drawing frame's turn in the world, its origin in ground tiles */
    float time_left, t;
    float ext;                              /* seconds the last checkpoint added */
    uint32_t bonus, metres;                 /* points from overtakes and checkpoints; whole metres flown */
    float metre_part;
    unsigned lap, zones, overtakes, crashes;
    int clean, over;                        /* no crash in this zone yet; the clock ran out */
    uint32_t rng;
    cv_traffic_t tr[CV_TRAFFIC];
} cv_run_t;

typedef struct { float x, z, phi, sn, cs; int32_t k; } cv_sample_t;   /* a point of the middle line; phi its turn from -z toward +x; k its step along the lap */

/* each zone's bends, thousandths of a radian per metre, positive to the right; a zone starts and ends straight */
static const int8_t cv_bend[CV_PLANETS][CV_SEGS] = {
    { 0, 2, 0, -3, 0, 3, 3, -2, 0, 0 },
    { 0, -3, -3, 0, 4, 0, -2, 4, 0, 0 },
    { 0, 4, -4, 0, 3, -3, 0, 5, -2, 0 },
    { 0, -5, 0, 5, -3, 0, 4, -5, 2, 0 },
    { 0, 5, 5, -5, 0, -4, 5, -5, 3, 0 },
};

static inline uint32_t cv_hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float cv_rand(cv_run_t *r) { r->rng = cv_hash(r->rng + 0x9e3779b9u); return (float)(r->rng >> 8) * (1.0f / 16777216.0f); }
static inline float cv_smooth(float x) { x = sh4der_sat_(x); return x * x * (3.0f - 2.0f * x); }

/* a distance along the road wrapped into the lap */
static inline float cv_wrap(float s) {
    return s - CV_LAP_M * sh4der_floor_(s * (1.0f / CV_LAP_M));
}

/* the zone a place is in, 0 .. CV_PLANETS - 1, and how far through it, 0 .. 1 */
static inline unsigned cv_zone_of(float s, float *part) {
    const float z = cv_wrap(s) * (1.0f / CV_ZONE_M), f = sh4der_floor_(z);
    unsigned i = (unsigned)f;

    if (i >= CV_PLANETS) i = CV_PLANETS - 1u;
    if (part) *part = z - f;
    return i;
}

/* the road's curvature at s, radians per metre: each bend eased into the next over its last fifth */
static inline float cv_curve(float s) {
    float part, u, f;
    const unsigned z = cv_zone_of(s, &part);
    unsigned i;

    u = part * (float)CV_SEGS;
    f = sh4der_floor_(u);
    i = (unsigned)f;
    if (i >= CV_SEGS) i = CV_SEGS - 1u;
    u -= f;
    {
        const float a = (float)cv_bend[z][i] * 0.001f;
        const float b = i + 1u < CV_SEGS ? (float)cv_bend[z][i + 1u] * 0.001f : 0.0f;

        return sh4der_lerp_(a, b, cv_smooth((u - 0.8f) * 5.0f));
    }
}

/* the curvature of the road's step k (the stretch from k to k + 1 times CV_STEP_M): one value per step, so the road
   is the same chain of arcs whoever looks at it */
static inline float cv_curve_step(float k) { return cv_curve((k + 0.5f) * CV_STEP_M); }

/* the unit direction of a turn phi from -z toward +x */
static inline void cv_dir_(float phi, float *x, float *z) {
    float sn, cs;

    sh4der_sincos_(phi, &sn, &cs);
    *x = sn; *z = -cs;
}

/* the road's middle line in the drawing frame of a player at s: CV_SAMPLES points CV_STEP_M apart, on the road's own
   steps (out[i].k), the first two steps behind the player. Each step is an arc of that step's curvature. */
static inline void cv_road_local(float s, cv_sample_t out[CV_SAMPLES]) {
    const float kp = sh4der_floor_(s * (1.0f / CV_STEP_M)), part = s - kp * CV_STEP_M;
    float phi, x, z, dx, dz, k;
    unsigned i;

    k = cv_curve_step(kp);                  /* back along the player's own step to its start */
    phi = -k * part;
    cv_dir_(0.5f * phi, &dx, &dz);
    x = -part * dx;
    z = -part * dz;
    for (i = 1; i <= 2u; i++) {             /* and back over the two steps before it */
        k = cv_curve_step(kp - (float)i);
        cv_dir_(phi - 0.5f * k * CV_STEP_M, &dx, &dz);
        x -= CV_STEP_M * dx;
        z -= CV_STEP_M * dz;
        phi -= k * CV_STEP_M;
    }
    for (i = 0; i < CV_SAMPLES; i++) {
        k = cv_curve_step(kp - 2.0f + (float)i);
        sh4der_sincos_(phi, &out[i].sn, &out[i].cs);
        out[i].x = x; out[i].z = z; out[i].phi = phi;
        out[i].k = (int32_t)kp - 2 + (int32_t)i;
        cv_dir_(phi + 0.5f * k * CV_STEP_M, &dx, &dz);
        x += CV_STEP_M * dx;
        z += CV_STEP_M * dz;
        phi += k * CV_STEP_M;
    }
}

/* how far ahead of the player sample 0 lies (under 0: behind) */
static inline float cv_road_d0(float s) {
    return (sh4der_floor_(s * (1.0f / CV_STEP_M)) - 2.0f) * CV_STEP_M - s;
}

/* the place in the drawing frame of a point d metres ahead of the player along the road and l across it, and the
   road's turn there (sine and cosine); 0 when d is outside the samples */
static inline int cv_road_at(const cv_sample_t sm[CV_SAMPLES], float d0, float d, float l, float p[3], float *sn, float *cs) {
    const float u = (d - d0) * (1.0f / CV_STEP_M), f = sh4der_floor_(u);
    const int i = (int)f;
    float t, s, c;

    if (i < 0 || i + 1 >= (int)CV_SAMPLES) return 0;
    t = u - f;
    s = sh4der_lerp_(sm[i].sn, sm[i + 1].sn, t);
    c = sh4der_lerp_(sm[i].cs, sm[i + 1].cs, t);
    p[0] = sh4der_lerp_(sm[i].x, sm[i + 1].x, t) + l * c;
    p[1] = 0.0f;
    p[2] = sh4der_lerp_(sm[i].z, sm[i + 1].z, t) + l * s;
    *sn = s; *cs = c;
    return 1;
}

/* the ground's texture coordinates at point (x, z) of the drawing frame: one mapping for the whole ground */
static inline void cv_ground_uv(const cv_run_t *r, float sn, float cs, float x, float z, float *u, float *v) {
    *u = (cs * x + sn * z) * (1.0f / CV_TILE_M) + r->gu;
    *v = (cs * z - sn * x) * (1.0f / CV_TILE_M) + r->gv;
}

/* the top speed on a lap */
static inline float cv_speed_max(unsigned lap) {
    const float v = CV_SPEED_MAX + CV_SPEED_LAP * (float)lap;

    return v < CV_SPEED_TOP ? v : CV_SPEED_TOP;
}

/* the seconds a checkpoint adds on a lap */
static inline float cv_time_ext(unsigned lap) {
    const float e = CV_TIME_EXT - CV_TIME_EXT_LAP * (float)lap;

    return e > CV_TIME_EXT_MIN ? e : CV_TIME_EXT_MIN;
}

static inline uint32_t cv_score(const cv_run_t *r) { return r->bonus + r->metres; }

/* a convoy craft put on the road ahead of every other, out of sight */
static inline void cv_traffic_spawn(cv_run_t *r, cv_traffic_t *c) {
    static const float lanes[3] = { -4.4f, 0.0f, 4.4f };
    float far = 150.0f;
    unsigned i;

    for (i = 0; i < CV_TRAFFIC; i++) if (r->tr[i].on && r->tr[i].d + CV_GAP_M > far) far = r->tr[i].d + CV_GAP_M;
    c->d = far + CV_GAP_M * cv_rand(r);
    c->lane = lanes[(unsigned)(cv_rand(r) * 3.0f) % 3u];
    c->l = c->lane;
    c->v = 34.0f + 14.0f * cv_rand(r) + 3.0f * (float)(r->lap < 6u ? r->lap : 6u);
    c->phase = 6.2831853f * cv_rand(r);
    c->hull = (uint8_t)(cv_rand(r) * 251.0f);
    c->on = 1u;
    c->passed = 0u;
}

static inline void cv_run_init(cv_run_t *r, uint32_t seed) {
    unsigned i;

    memset(r, 0, sizeof *r);
    r->rng = seed ? seed : 1u;
    r->time_left = CV_TIME_START;
    r->clean = 1;
    for (i = 0; i < CV_TRAFFIC; i++) cv_traffic_spawn(r, &r->tr[i]);
}

static inline void cv_crash_(cv_run_t *r, unsigned *ev) {
    if (r->safe > 0.0f) return;
    r->spin = CV_SPIN_S;
    r->safe = CV_SAFE_S;
    r->v *= 0.25f;
    r->clean = 0;
    r->crashes++;
    *ev |= CV_EV_CRASH;
}

/* one step of dt seconds. timed 0: the clock stands still (the title screen's driver). Returns CV_EV_* bits. */
static inline unsigned cv_run_step(cv_run_t *r, const cv_in_t *in, float dt, int timed) {
    const float vmax = cv_speed_max(r->lap), k = cv_curve_step(sh4der_floor_(r->s * (1.0f / CV_STEP_M)));
    const unsigned zone_before = cv_zone_of(r->s, NULL);
    const int drive = r->spin <= 0.0f && !r->over;
    float a, ds, sn, cs, edge;
    unsigned ev = 0u, i;

    r->t += dt;
    if (r->spin > 0.0f) r->spin -= dt;
    if (r->safe > 0.0f) r->safe -= dt;
    r->steer = drive ? sh4der_clamp_(in->steer, -1.0f, 1.0f) : 0.0f;

    /* speed */
    if (!drive) a = -(r->over ? 14.0f : 4.0f);
    else if (in->brake > 0.05f) a = -CV_BRAKE * in->brake;
    else if (in->gas > 0.05f) a = CV_ACCEL * in->gas * (1.0f - r->v * sh4der_div_(1.0f, vmax));
    else a = -CV_COAST;
    edge = sh4der_abs_(r->l) - CV_ROAD_W;
    if (edge > 0.0f && r->v > CV_OFFROAD_V) a -= CV_OFFROAD;
    r->v += a * dt;
    if (r->v < 0.0f) r->v = 0.0f;
    if (r->v > vmax + 2.0f) r->v = vmax + 2.0f;

    /* across the road: the stick, and the bend pushing the craft outward */
    r->l += r->steer * CV_STEER * sh4der_min1_(r->v * (1.0f / CV_STEER_V)) * dt;
    r->l -= k * r->v * r->v * CV_DRIFT * dt;
    if (edge > CV_EDGE_M - 0.6f) {          /* into the posts */
        cv_crash_(r, &ev);
        r->l = r->l > 0.0f ? CV_ROAD_W - 0.5f : -(CV_ROAD_W - 0.5f);
    }

    /* along the road, and the drawing frame's place over the ground */
    ds = r->v * dt;
    sh4der_sincos_(r->theta - 0.5f * k * ds, &sn, &cs);     /* the heading half way through the step */
    r->theta -= k * ds;
    if (r->theta > 3.14159265f) r->theta -= 6.2831853f;
    if (r->theta < -3.14159265f) r->theta += 6.2831853f;
    r->gu -= sn * ds * (1.0f / CV_TILE_M);
    r->gv -= cs * ds * (1.0f / CV_TILE_M);
    r->gu -= sh4der_floor_(r->gu);
    r->gv -= sh4der_floor_(r->gv);
    r->s += ds;
    r->metre_part += ds;
    if (r->metre_part >= 1.0f) {
        const float whole = sh4der_floor_(r->metre_part);

        if (!r->over) r->metres += (uint32_t)whole;
        r->metre_part -= whole;
    }

    /* the convoy */
    for (i = 0; i < CV_TRAFFIC; i++) {
        cv_traffic_t *c = &r->tr[i];
        float wave, dummy, dl;

        if (!c->on || c->d < -25.0f || c->d > 900.0f) { cv_traffic_spawn(r, c); continue; }
        c->d += (c->v - r->v) * dt;
        sh4der_sincos_(c->phase + 0.7f * r->t, &wave, &dummy);
        c->l = c->lane + 1.2f * wave;
        dl = sh4der_abs_(c->l - r->l);
        if (sh4der_abs_(c->d) < CV_HIT_S && !r->over) {
            if (dl < CV_HIT_L) cv_crash_(r, &ev);
            else if (dl < CV_SCRAPE_L && r->v > c->v) { r->v -= CV_SCRAPE * dt; ev |= CV_EV_SCRAPE; }
        }
        if (c->d < -3.0f && !c->passed) {
            c->passed = 1u;
            if (!r->over) { r->overtakes++; r->bonus += CV_PTS_PASS; ev |= CV_EV_PASS; }
        }
    }

    /* a checkpoint at each zone's end, the lap's end among them */
    if (r->s >= CV_LAP_M) { r->s -= CV_LAP_M; r->lap++; ev |= CV_EV_LAP; }
    if (cv_zone_of(r->s, NULL) != zone_before) {
        r->zones++;
        if (timed && !r->over) {
            r->ext = cv_time_ext(r->lap);
            r->bonus += (uint32_t)r->time_left * CV_PTS_SECOND + (r->clean ? CV_PTS_CLEAN : 0u);
            r->time_left += r->ext;
        }
        r->clean = 1;
        ev |= CV_EV_CHECKPOINT;
    }

    /* the clock */
    if (timed && !r->over) {
        r->time_left -= dt;
        if (r->time_left <= 0.0f) { r->time_left = 0.0f; r->over = 1; ev |= CV_EV_TIMEUP; }
    }
    return ev;
}

/* the driver of the title screen: picks the lane with the most room ahead, holds it against the bend, and cruises
   under the top speed */
static inline void cv_auto(const cv_run_t *r, cv_in_t *in) {
    static const float lanes[3] = { -4.6f, 0.0f, 4.6f };
    const float k = cv_curve(r->s + 0.3f * r->v), grip = CV_STEER * sh4der_min1_(r->v * (1.0f / CV_STEER_V));
    float want = 0.0f, best = 1.0e9f;
    unsigned i, j;

    for (j = 0; j < 3u; j++) {
        float cost = 0.04f * sh4der_abs_(lanes[j] - r->l) + 0.01f * sh4der_abs_(lanes[j]);

        for (i = 0; i < CV_TRAFFIC; i++) {
            const cv_traffic_t *c = &r->tr[i];

            if (c->on && c->d > -8.0f && c->d < 90.0f && sh4der_abs_(c->l - lanes[j]) < 3.4f) cost += 100.0f * sh4der_div_(1.0f, c->d + 12.0f);
        }
        if (cost < best) { best = cost; want = lanes[j]; }
    }
    in->steer = sh4der_clamp_((want - r->l) * 0.5f + (grip > 1.0f ? k * r->v * r->v * CV_DRIFT * sh4der_div_(1.0f, grip) : 0.0f), -1.0f, 1.0f);
    in->gas = r->v < 0.7f * cv_speed_max(r->lap) ? 1.0f : 0.0f;
    in->brake = 0.0f;
}

#endif /* CV_RULES_H */
