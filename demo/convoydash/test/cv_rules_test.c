/* Convoy Dash: host test of the rules of a run and of the planets' pictures

   demo/convoydash/test/cv_rules_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Checks the road (every zone starts and ends straight, the bends change smoothly, the middle line's samples are one
   step apart and tied to the road's own steps), that the ground stays still under the road (a point of the road
   keeps its place in the ground texture from one step to the next, through a bend), the craft's speed, a crash and
   the time nothing can crash it again, the convoy's overtakes, the checkpoints' time and points, the clock running
   out once, the self-playing driver staying on the road for two laps, and the planets' pictures.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Idemo/convoydash -Ithird_party/sh4zam/include
              -Ithird_party/kosmaths/include demo/convoydash/test/cv_rules_test.c and SH4ZAM's source/sw files, -lm */

#include <stdio.h>
#include <math.h>
#include <string.h>
#include "cv_rules.h"
#include "cv_planets.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static const float dt = 1.0f / 60.0f;

static void road(void) {
    static cv_sample_t sm[CV_SAMPLES];
    unsigned z, i, bad = 0u;
    float s, part;

    for (z = 0; z < CV_PLANETS; z++) {
        CHECK(fabsf(cv_curve((float)z * CV_ZONE_M + 1.0f)) < 1e-6f);
        CHECK(fabsf(cv_curve((float)(z + 1u) * CV_ZONE_M - 1.0f)) < 1e-6f);
    }
    for (s = 0.0f; s < CV_LAP_M - 1.0f; s += 1.0f)
        bad += fabsf(cv_curve(s)) > 0.0051f || fabsf(cv_curve(s + 1.0f) - cv_curve(s)) > 0.0004f;
    CHECK(bad == 0u);
    CHECK(cv_zone_of(0.0f, &part) == 0u && part == 0.0f);
    CHECK(cv_zone_of(CV_ZONE_M * 2.5f, &part) == 2u && fabsf(part - 0.5f) < 1e-4f);
    CHECK(cv_zone_of(CV_LAP_M + 10.0f, NULL) == 0u);
    for (s = 3.0f; s < CV_LAP_M; s += 173.7f) {
        const float d0 = cv_road_d0(s);
        float p[3], sn, cs;

        cv_road_local(s, sm);
        bad += d0 > -2.0f * CV_STEP_M + 0.01f || d0 < -3.0f * CV_STEP_M - 0.01f;
        bad += sm[0].k != (int32_t)floorf(s / CV_STEP_M) - 2;
        for (i = 0; i + 1u < CV_SAMPLES; i++) {
            const float dx = sm[i + 1u].x - sm[i].x, dz = sm[i + 1u].z - sm[i].z;

            bad += fabsf(sqrtf(dx * dx + dz * dz) - CV_STEP_M) > 0.01f || sm[i + 1u].k != sm[i].k + 1 || sm[i + 1u].z > sm[i].z;
        }
        /* the player's own place is the frame's origin, and a sample is where cv_road_at says */
        bad += !cv_road_at(sm, d0, 0.0f, 0.0f, p, &sn, &cs) || fabsf(p[0]) > 0.05f || fabsf(p[2]) > 0.05f;
        bad += !cv_road_at(sm, d0, d0 + 5.0f * CV_STEP_M, 0.0f, p, &sn, &cs) || fabsf(p[0] - sm[5].x) > 0.01f || fabsf(p[2] - sm[5].z) > 0.01f;
        bad += cv_road_at(sm, d0, 400.0f, 0.0f, p, &sn, &cs) || cv_road_at(sm, d0, -60.0f, 0.0f, p, &sn, &cs);
    }
    CHECK(bad == 0u);
}

/* the ground's texture place of the road's step k, seen from a player at run r; 0 when that step is not in view */
static int ground_of(const cv_run_t *r, int32_t k, float *u, float *v) {
    static cv_sample_t sm[CV_SAMPLES];
    float sn, cs;
    unsigned i;

    cv_road_local(r->s, sm);
    sh4der_sincos_(r->theta, &sn, &cs);
    for (i = 0; i < CV_SAMPLES; i++)
        if (sm[i].k == k) { cv_ground_uv(r, sn, cs, sm[i].x, sm[i].z, u, v); return 1; }
    return 0;
}

static float wrapped(float d) { d -= floorf(d + 0.5f); return fabsf(d); }

static void ground_still(void) {
    cv_run_t r;
    cv_in_t in = { 0.0f, 1.0f, 0.0f };
    float worst = 0.0f;
    unsigned i, n = 0u;

    cv_run_init(&r, 7u);
    for (i = 0; i < CV_TRAFFIC; i++) r.tr[i].d = 300.0f;     /* out of the way */
    r.s = CV_ZONE_M * 4.0f + 200.0f;                          /* the last zone: the sharpest bends */
    r.v = 60.0f;
    for (i = 0; i < 1500u; i++) {
        const int32_t k = (int32_t)floorf(r.s / CV_STEP_M) + 8;   /* a step about 48 m ahead */
        float u0, v0, u1, v1;
        const int a = ground_of(&r, k, &u0, &v0);

        in.steer = cv_curve(r.s) > 0.0f ? 0.7f : cv_curve(r.s) < 0.0f ? -0.7f : 0.0f;
        (void)cv_run_step(&r, &in, dt, 0);
        r.l = 0.0f;
        if (r.s < CV_ZONE_M * 4.0f) break;                    /* round the lap's end the step numbers start again */
        if (a && ground_of(&r, k, &u1, &v1)) {
            const float e = wrapped(u1 - u0) > wrapped(v1 - v0) ? wrapped(u1 - u0) : wrapped(v1 - v0);

            if (e > worst) worst = e;
            n++;
        }
    }
    printf("   ground under the road: %u steps, worst slip %.4f of a tile (%.1f cm)\n", n, (double)worst, (double)(worst * CV_TILE_M * 100.0f));
    CHECK(n > 1000u);
    CHECK(worst < 0.02f);                   /* under 8 cm per step, 48 m ahead, in the sharpest bend */
}

static void speed_and_crash(void) {
    cv_run_t r;
    cv_in_t in = { 0.0f, 1.0f, 0.0f };
    unsigned i, ev = 0u;

    cv_run_init(&r, 3u);
    for (i = 0; i < CV_TRAFFIC; i++) r.tr[i].d = 380.0f;
    for (i = 0; i < 20u * 60u; i++) { (void)cv_run_step(&r, &in, dt, 0); r.l = 0.0f; }
    CHECK(r.v > 0.9f * CV_SPEED_MAX && r.v <= CV_SPEED_MAX + 2.0f);
    CHECK(cv_speed_max(0u) == CV_SPEED_MAX && cv_speed_max(1u) == CV_SPEED_MAX + CV_SPEED_LAP && cv_speed_max(50u) == CV_SPEED_TOP);
    CHECK(cv_time_ext(0u) == CV_TIME_EXT && cv_time_ext(50u) == CV_TIME_EXT_MIN);

    /* a convoy craft right in front: a crash, once; nothing crashes the craft again while it is safe */
    for (i = 0; i < CV_TRAFFIC; i++) r.tr[i].d = 200.0f + 30.0f * (float)i;
    r.tr[0].d = 2.0f; r.tr[0].lane = r.l; r.tr[0].v = 30.0f; r.tr[0].phase = 0.0f - 0.7f * r.t;
    {
        const float before = r.v;

        ev = cv_run_step(&r, &in, dt, 0);
        CHECK(ev & CV_EV_CRASH);
        CHECK(r.spin > 0.0f && r.safe > 0.0f && r.v < 0.3f * before && r.crashes == 1u && !r.clean);
    }
    r.tr[0].d = 1.0f;
    ev = cv_run_step(&r, &in, dt, 0);
    CHECK(!(ev & CV_EV_CRASH) && r.crashes == 1u);

    /* off the road into the posts: a crash, and the craft is back on the road */
    cv_run_init(&r, 4u);
    for (i = 0; i < CV_TRAFFIC; i++) r.tr[i].d = 380.0f;
    r.v = 50.0f;
    in.steer = 1.0f;
    for (i = 0, ev = 0u; i < 120u && !(ev & CV_EV_CRASH); i++) ev = cv_run_step(&r, &in, dt, 0);
    CHECK((ev & CV_EV_CRASH) && fabsf(r.l) < CV_ROAD_W);

    /* overtaking: a slower craft in another lane goes by, once */
    cv_run_init(&r, 5u);
    for (i = 0; i < CV_TRAFFIC; i++) r.tr[i].d = 380.0f;
    r.v = 60.0f; r.l = -4.0f;
    r.tr[0].d = 20.0f; r.tr[0].lane = 4.4f; r.tr[0].v = 30.0f;
    in.steer = 0.0f;
    for (i = 0, ev = 0u; i < 120u; i++) { ev |= cv_run_step(&r, &in, dt, 0); r.l = -4.0f; }
    CHECK((ev & CV_EV_PASS) && r.overtakes == 1u && r.bonus == CV_PTS_PASS && !(ev & CV_EV_CRASH));
}

static void clock_and_score(void) {
    cv_run_t r;
    cv_in_t in = { 0.0f, 1.0f, 0.0f };
    unsigned i, ev, ups = 0u, cps = 0u;
    uint32_t last = 0u, at_end;
    float before;

    /* a checkpoint adds its seconds and pays for the time left and for a clean zone */
    cv_run_init(&r, 9u);
    for (i = 0; i < CV_TRAFFIC; i++) r.tr[i].d = 380.0f;
    r.s = CV_ZONE_M - 5.0f; r.v = 60.0f; r.time_left = 20.5f;
    before = r.time_left;
    for (i = 0, ev = 0u; i < 30u && !(ev & CV_EV_CHECKPOINT); i++) { ev = cv_run_step(&r, &in, dt, 1); r.l = 0.0f; }
    CHECK(ev & CV_EV_CHECKPOINT);
    CHECK(r.zones == 1u && r.time_left > before + CV_TIME_EXT - 1.0f && r.ext == CV_TIME_EXT);
    CHECK(r.bonus == 20u * CV_PTS_SECOND + CV_PTS_CLEAN);

    /* the throttle let go: the clock runs out once, and the score stands still after it */
    cv_run_init(&r, 11u);
    memset(&in, 0, sizeof in);
    in.gas = 1.0f;
    for (i = 0; i < 90u * 60u; i++) {
        if (i == 600u) in.gas = 0.0f;
        ev = cv_run_step(&r, &in, dt, 1);
        r.l = 0.0f;
        ups += (ev & CV_EV_TIMEUP) != 0u;
        cps += (ev & CV_EV_CHECKPOINT) != 0u;
        CHECK(cv_score(&r) >= last);
        last = cv_score(&r);
        if (r.over && r.v == 0.0f) break;
    }
    CHECK(ups == 1u && r.over && r.time_left == 0.0f && cps == 0u);
    at_end = cv_score(&r);
    for (i = 0; i < 120u; i++) (void)cv_run_step(&r, &in, dt, 1);
    CHECK(cv_score(&r) == at_end && r.v == 0.0f);
}

static void self_driver(void) {
    cv_run_t r;
    cv_in_t in;
    unsigned i, cps = 0u, laps = 0u, bad = 0u;

    cv_run_init(&r, 21u);
    for (i = 0; i < 12u * 60u * 60u && laps < 2u; i++) {
        unsigned ev;

        cv_auto(&r, &in);
        ev = cv_run_step(&r, &in, dt, 0);
        cps += (ev & CV_EV_CHECKPOINT) != 0u;
        laps += (ev & CV_EV_LAP) != 0u;
        bad += !(r.l == r.l) || !(r.v == r.v) || fabsf(r.l) > CV_ROAD_W + CV_EDGE_M || r.s < 0.0f || r.s >= CV_LAP_M || r.gu < 0.0f || r.gu >= 1.0f;
    }
    printf("   the self-playing driver: 2 laps in %.0f s, %u crashes, %u overtakes\n", (double)r.t, r.crashes, r.overtakes);
    CHECK(bad == 0u && laps == 2u && cps == 2u * CV_PLANETS && r.lap == 2u);
    CHECK(r.crashes < 12u);                 /* it is a careful driver, not a perfect one */
    CHECK(r.time_left == CV_TIME_START);    /* the clock stood still */
}

static void pictures(void) {
    static uint16_t tex[CV_WORDS];
    unsigned p, l, x, y, bad = 0u;

    CHECK(sh4der_mipmask_bytes(CV_TEX) == 2u * CV_WORDS && sh4der_mipmask_levels(CV_TEX) == CV_LEVELS);
    for (p = 0; p < CV_PLANETS; p++) {
        const cv_planet_t *pl = &cv_planet[p];
        unsigned kinds;

        memset(tex, 0xa5, sizeof tex);
        cv_planet_paint(tex, p);
        /* the largest level holds only the near and mid materials' colours, the near base among them */
        for (y = 0, kinds = 0u; y < CV_TEX; y++)
            for (x = 0; x < CV_TEX; x++) {
                const uint16_t c = tex[sh4der_mipmask_index(CV_TEX, 0u, x, y)];

                if (c == sh4der_mipmask_565(pl->near.a)) kinds |= 1u;
                else if (c == sh4der_mipmask_565(pl->near.b) || c == sh4der_mipmask_565(pl->near.c)) kinds |= 2u;
                else if (c == sh4der_mipmask_565(pl->mid.a) || c == sh4der_mipmask_565(pl->mid.b) || c == sh4der_mipmask_565(pl->mid.c)) kinds |= 4u;
                else bad++;
            }
        bad += (kinds & 1u) == 0u;
        for (l = 0; l < CV_LEVELS; l++)     /* every texel of every level was written */
            for (y = 0; y < (CV_TEX >> l); y++)
                for (x = 0; x < (CV_TEX >> l); x++) bad += tex[sh4der_mipmask_index(CV_TEX, l, x, y)] == 0xa5a5u;
    }
    CHECK(bad == 0u);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    road();
    ground_still();
    speed_and_crash();
    clock_and_score();
    self_driver();
    pictures();
    if (fails) { printf("cv_rules_test: %d FAILED\n", fails); return 1; }
    printf("cv_rules_test: ok\n");
    return 0;
}
