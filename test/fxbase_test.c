/* SH4DER-PVR: host test of the effect base (include/sh4der_fxbase.h)

   fxbase_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   The volumes (feather ends, overlap takes the larger, dry takes away, a hard edge, bad input), the doorway (an eye
   in a dry room still has the columns outside), the camera's axes, the wind inputs (the lookahead, its absence, the
   direction across 360, the lead and density levels), the drift (the sum of the wind x dt, its share, untouched by the
   lookahead), the field fixed to the world (no particle moves at a drift's cell wrap, at the clock's wrap, or when the
   gust steps, by more than its own motion), the weight as a prefix (a higher weight only adds), the density's calm
   share, a rising speed that wraps, the contact time and place from the hash, and the cull and far fade. On SH4ZAM's
   software back end. */

#include "fx_harness.h"

static int near_(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static void volumes(void) {
    sh4der_fxworld_t w;
    float g = -9.0f, band = 0.0f;

    sh4der_fx_init(&w, 1);
    FXH_CHECK(sh4der_fx_weight_at(&w, 0.0f, 0.0f, 0, 0) == 0.0f, "no box gives 0");
    FXH_CHECK(sh4der_fx_volume(&w, 0, 0.0f, 3.0f, 0.0f, 10.0f, 3.0f, 10.0f, 4.0f, 1.0f, 0), "set box 0");
    FXH_CHECK(near_(sh4der_fx_weight_at(&w, 0.0f, 0.0f, &g, &band), 1.0f, 1e-6f), "inside is the weight");
    FXH_CHECK(near_(g, 0.0f, 1e-6f) && near_(band, 6.0f, 1e-6f), "ground %g band %g", g, band);
    FXH_CHECK(near_(sh4der_fx_weight_at(&w, 10.0f, 0.0f, 0, 0), 1.0f, 1e-6f), "the edge is full");
    FXH_CHECK(near_(sh4der_fx_weight_at(&w, 12.0f, 0.0f, 0, 0), 0.5f, 1e-4f), "half the feather is half");
    FXH_CHECK(sh4der_fx_weight_at(&w, 14.0f, 0.0f, 0, 0) == 0.0f, "the feather's end is 0");
    FXH_CHECK(near_(sh4der_fx_weight_at(&w, 12.0f, 13.0f, 0, 0), 0.25f, 1e-4f), "the largest axis distance (z 3 out of 4)");
    FXH_CHECK(near_(sh4der_fx_weight_at(&w, 12.0f, 11.0f, 0, 0), 0.5f, 1e-4f), "largest axis: x 2 out, z 1 out");
    /* an overlap takes the larger */
    sh4der_fx_volume(&w, 1, 14.0f, 3.0f, 0.0f, 1.0f, 3.0f, 1.0f, 4.0f, 0.3f, 0);
    FXH_CHECK(near_(sh4der_fx_weight_at(&w, 12.0f, 0.0f, 0, 0), 0.5f, 1e-4f), "overlap: max(0.5, 0.3 x 0.75), not the sum");
    FXH_CHECK(near_(sh4der_fx_weight_at(&w, 14.0f, 0.0f, 0, 0), 0.3f, 1e-4f), "overlap: the second box where the first is 0");
    /* a dry box takes away */
    sh4der_fx_volume(&w, 2, 0.0f, 3.0f, 0.0f, 2.0f, 3.0f, 2.0f, 0.0f, 1.0f, 1);
    FXH_CHECK(sh4der_fx_weight_at(&w, 0.0f, 0.0f, 0, 0) == 0.0f, "a hard dry box is 0 inside");
    FXH_CHECK(near_(sh4der_fx_weight_at(&w, 2.5f, 0.0f, 0, 0), 1.0f, 1e-6f), "a hard dry box ends at its edge");
    sh4der_fx_volume(&w, 2, 0.0f, 3.0f, 0.0f, 2.0f, 3.0f, 2.0f, 1.0f, 1.0f, 1);
    FXH_CHECK(near_(sh4der_fx_weight_at(&w, 2.5f, 0.0f, 0, 0), 0.5f, 1e-4f), "a feathered dry box thins its eaves");
    /* bad input */
    FXH_CHECK(!sh4der_fx_volume(&w, 8, 0, 0, 0, 1, 1, 1, 1, 1, 0) && !sh4der_fx_volume(&w, -1, 0, 0, 0, 1, 1, 1, 1, 1, 0), "bad index");
    FXH_CHECK(!sh4der_fx_volume(&w, 3, NAN, 0, 0, 1, 1, 1, 1, 1, 0) && w.vol[3].weight == 0.0f, "not finite turns the box off");
    sh4der_fx_volume(&w, 1, 0, 0, 0, 1, 1, 1, 1, 0.0f, 0);
    FXH_CHECK(w.vol[1].weight == 0.0f, "weight 0 is off");
    /* a flat box still has a band */
    sh4der_fx_init(&w, 1);
    sh4der_fx_volume(&w, 0, 0.0f, 0.0f, 0.0f, 5.0f, 0.1f, 5.0f, 1.0f, 1.0f, 0);
    sh4der_fx_weight_at(&w, 0.0f, 0.0f, &g, &band);
    FXH_CHECK(near_(band, SH4DER_FX_BAND_MIN, 1e-6f), "band floor %g", band);
}

static void camera(void) {
    sh4der_fxworld_t w;

    sh4der_fx_init(&w, 1);
    FXH_CHECK(sh4der_fx_camera(&w, 1.0f, 2.0f, 3.0f, 0.0f, 0.0f, 1.0f, 640, 480), "camera");
    FXH_CHECK(near_(w.fwd[2], 1.0f, 1e-5f) && near_(w.right[0], 1.0f, 1e-5f) && near_(w.up[1], 1.0f, 1e-5f), "yaw 0 looks along +z, right +x, up +y");
    sh4der_fx_camera(&w, 0.0f, 0.0f, 0.0f, 0.5f * SHZ_F_PI, 0.0f, 1.0f, 640, 480);
    FXH_CHECK(near_(w.fwd[0], 1.0f, 1e-4f) && near_(w.right[2], -1.0f, 1e-4f), "a positive yaw turns toward +x");
    sh4der_fx_camera(&w, 0.0f, 0.0f, 0.0f, 0.0f, 0.3f, 1.0f, 640, 480);
    FXH_CHECK(w.fwd[1] > 0.29f, "a positive pitch looks up");
    FXH_CHECK(near_(w.focal_px, 240.0f / tanf(0.5f), 0.05f), "focal %g", w.focal_px);
    FXH_CHECK(!sh4der_fx_camera(&w, 0.0f, 0.0f, 0.0f, 0.0f, 1.6f, 1.0f, 640, 480) && !w.cam_ok, "pitch over the limit refused");
    FXH_CHECK(!sh4der_fx_camera(&w, NAN, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 640, 480), "not finite refused");
    FXH_CHECK(!sh4der_fx_camera(&w, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0, 480), "no width refused");
    FXH_CHECK(sh4der_fx_eye_weight(&w) == 0.0f, "no camera, no eye weight");
}

static void wind_inputs(void) {
    sh4der_fxworld_t w;
    float a[3], b[3];

    sh4der_fx_init(&w, 1);
    sh4der_fx_wind(&w, 0.5f, -1.0f, 90.0f, 2.0f, 10.0f);
    sh4der_fx_step(&w, 1.0f / 60.0f);
    FXH_CHECK(w.g == 0.5f && w.a == 0.5f, "absent ahead is the gust (tau 0 passes the input)");
    FXH_CHECK(near_(w.wind[0], 6.0f, 1e-4f) && near_(w.wind[2], 0.0f, 1e-4f), "90 degrees blows toward +x at base + g (peak - base): %g %g", w.wind[0], w.wind[2]);
    FXH_CHECK(sh4der_fx_gust_lead(&w) == 0.5f && sh4der_fx_gust_density(&w) == 0.5f, "no lookahead, no lead");
    sh4der_fx_wind(&w, 0.2f, 0.8f, 0.0f, 2.0f, 10.0f);
    sh4der_fx_step(&w, 1.0f / 60.0f);
    FXH_CHECK(near_(w.wind[2], 3.6f, 1e-4f) && near_(w.wind[0], 0.0f, 1e-4f), "0 degrees blows toward +z, the speed from g only");
    FXH_CHECK(near_(sh4der_fx_gust_lead(&w), 0.5f, 1e-6f), "lead level halfway to the lookahead");
    FXH_CHECK(near_(sh4der_fx_gust_density(&w), 0.8f, 1e-6f), "density follows the lookahead on a rise");
    sh4der_fx_wind(&w, 0.8f, 0.2f, 0.0f, 2.0f, 10.0f);
    sh4der_fx_step(&w, 1.0f / 60.0f);
    FXH_CHECK(near_(sh4der_fx_gust_density(&w), 0.5f, 1e-6f), "density eases down at the lead level on a fall");
    /* across 360 */
    sh4der_fx_wind(&w, 0.0f, -1.0f, 359.9f, 5.0f, 5.0f); sh4der_fx_step(&w, 0.0f); sh4der_fx_wind_now(&w, a);
    sh4der_fx_wind(&w, 0.0f, -1.0f, 0.1f, 5.0f, 5.0f); sh4der_fx_step(&w, 0.0f); sh4der_fx_wind_now(&w, b);
    FXH_CHECK(near_(a[0], b[0], 0.02f) && near_(a[2], b[2], 0.001f), "359.9 and 0.1 degrees are neighbours");
    sh4der_fx_wind(&w, 0.0f, -1.0f, -0.1f, 5.0f, 5.0f); sh4der_fx_step(&w, 0.0f); sh4der_fx_wind_now(&w, b);
    FXH_CHECK(near_(a[0], b[0], 1e-4f) && near_(a[2], b[2], 1e-4f), "-0.1 is 359.9");
    sh4der_fx_wind(&w, 0.0f, -1.0f, 0.0f, 5.0f, 2.0f); sh4der_fx_step(&w, 0.0f);
    FXH_CHECK(w.peak == w.base, "peak at least base");
    sh4der_fx_wind(&w, NAN, NAN, NAN, NAN, NAN);
    FXH_CHECK(w.in_gust == 0.0f && w.base == 5.0f, "not finite ignored");
}

static void drift(void) {
    sh4der_fxworld_t w, w2;
    double sx = 0.0, sz = 0.0, err;
    unsigned i;
    const float dt = 1.0f / 60.0f;

    sh4der_fx_init(&w, 1);
    sh4der_fx_init(&w2, 1);
    for (i = 0; i < 100000u; i++) {
        const float g = 0.5f + 0.5f * sinf((float)i * 0.0137f), dir = (float)i * 0.01f;

        sh4der_fx_wind(&w, g, -1.0f, dir, 1.5f, 8.0f);
        sh4der_fx_wind(&w2, g, g + 0.3f, dir, 1.5f, 8.0f);   /* another lookahead */
        sh4der_fx_step(&w, dt);
        sh4der_fx_step(&w2, dt);
        sx += (double)w.wind[0] * dt;
        sz += (double)w.wind[2] * dt;
    }
    err = fabs((double)w.drift[0].nx * SH4DER_FX_CELL + w.drift[0].rx - sx) + fabs((double)w.drift[0].nz * SH4DER_FX_CELL + w.drift[0].rz - sz);
    printf("fxbase_test: drift over 100000 steps: %.1f m and %.1f m, off the sum of W dt by %.2e m\n", sx, sz, err);
    FXH_CHECK(err < 2e-3, "drift is the sum of the wind x dt (%.3g m)", err);
    FXH_CHECK(w.drift[0].rx >= 0.0f && w.drift[0].rx < SH4DER_FX_CELL && w.drift[0].rz >= 0.0f && w.drift[0].rz < SH4DER_FX_CELL, "remainders in a cell");
    FXH_CHECK(w.drift[0].nx == w2.drift[0].nx && w.drift[0].rx == w2.drift[0].rx && w.drift[0].rz == w2.drift[0].rz, "the drift ignores the lookahead");
    /* shares */
    sh4der_fx_init(&w, 1);
    FXH_CHECK(sh4der_fx_drift_for(&w, 1.0f) == 0u, "share 1 is drift 0");
    FXH_CHECK(sh4der_fx_drift_for(&w, 0.2f) == 1u && sh4der_fx_drift_for(&w, 0.2f) == 1u, "share 0.2 takes and keeps drift 1");
    sh4der_fx_drift_for(&w, 0.4f); sh4der_fx_drift_for(&w, 0.6f);
    FXH_CHECK(sh4der_fx_drift_for(&w, 0.55f) == 3u, "full: the nearest share");
    sh4der_fx_wind(&w, 0.0f, -1.0f, 90.0f, 3.0f, 3.0f);
    fxh_steps(&w, 600, dt);
    FXH_CHECK(near_((float)w.drift[1].nx * SH4DER_FX_CELL + w.drift[1].rx, 0.2f * ((float)w.drift[0].nx * SH4DER_FX_CELL + w.drift[0].rx), 1e-3f), "a share drifts that share");
}

/* the largest horizontal move of a particle of set a found in set b; returns how many were matched */
static unsigned moved_at_most(const fxh_set_t *a, const fxh_set_t *b, float *worst) {
    unsigned i, m = 0;

    *worst = 0.0f;
    for (i = 0; i < a->n; i++) {
        const sh4der_fx_particle_t *q = fxh_find(b, a->p[i].hash);
        float d;

        if (!q) continue;
        m++;
        d = fmaxf(fabsf(q->p[0] - a->p[i].p[0]), fabsf(q->p[2] - a->p[i].p[2]));
        if (d > *worst) *worst = d;
    }
    return m;
}

static fxh_set_t s1, s2;

static void world_lock(void) {
    sh4der_fxworld_t w;
    sh4der_fx_field_t f = { 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 7u };   /* no fall, no sway: only the drift moves */
    const float dt = 1.0f / 60.0f;
    unsigned i, wraps = 0, matched = 0;
    float worst = 0.0f, wst;

    fxh_world(&w);
    sh4der_fx_wind(&w, 0.0f, -1.0f, 30.0f, 4.0f, 4.0f);
    fxh_collect(&w, &f, &s1);
    FXH_CHECK(s1.n > 100u, "a field (%u)", s1.n);
    for (i = 0; i < 400u; i++) {
        const int32_t nx = w.drift[0].nx, nz = w.drift[0].nz;

        sh4der_fx_step(&w, dt);
        wraps += (unsigned)(w.drift[0].nx != nx) + (unsigned)(w.drift[0].nz != nz);
        fxh_collect(&w, &f, &s2);
        matched += moved_at_most(&s1, &s2, &wst);
        if (wst > worst) worst = wst;
        s1 = s2;
    }
    printf("fxbase_test: world lock: %u cell wraps, %u particles followed, largest move a step %.4f m (wind x dt %.4f m)\n",
           wraps, matched, worst, 4.0f * dt);
    FXH_CHECK(wraps > 0u, "the walk crossed a wrap");
    FXH_CHECK(worst <= 4.0f * dt + 1e-3f, "no particle moved more than the wind a step (%g)", worst);
    /* the gust steps from 0 to 1 */
    sh4der_fx_wind(&w, 0.0f, -1.0f, 30.0f, 1.5f, 8.0f);
    sh4der_fx_step(&w, dt);
    fxh_collect(&w, &f, &s1);
    sh4der_fx_wind(&w, 1.0f, -1.0f, 30.0f, 1.5f, 8.0f);
    sh4der_fx_step(&w, dt);
    fxh_collect(&w, &f, &s2);
    moved_at_most(&s1, &s2, &worst);
    FXH_CHECK(worst <= 8.0f * dt + 1e-3f, "a gust step moves a particle by at most W dt (%g)", worst);
}

static void clock_wrap(void) {
    sh4der_fxworld_t w;
    sh4der_fx_field_t f = { 9.0f, 0.15f, 0.3f, 0.8f, 1.0f, 1.0f, 1.0f, 7u };
    const float dt = 1.0f / 60.0f;
    unsigned i, jumps = 0, m = 0;

    fxh_world(&w);
    sh4der_fx_wind(&w, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f);
    w.clock = SH4DER_FX_CLOCK_WRAP - 3.0f * dt;
    fxh_collect(&w, &f, &s1);
    for (i = 0; i < 6u; i++) {
        unsigned k;

        sh4der_fx_step(&w, dt);
        fxh_collect(&w, &f, &s2);
        for (k = 0; k < s1.n; k++) {
            const sh4der_fx_particle_t *q = fxh_find(&s2, s1.p[k].hash);
            float dy;

            if (!q) continue;
            m++;
            dy = s1.p[k].p[1] - q->p[1];
            /* a fall of up to 9 x 1.15 m/s x dt, or a wrap of the band (about its height) */
            if (!(dy >= -1e-3f && dy <= 9.0f * 1.15f * dt + 2e-3f) && !(dy < -5.0f)) jumps++;
            if (fabsf(q->p[0] - s1.p[k].p[0]) > 0.3f * 2.0f * SHZ_F_PI * 0.8f * dt + 2e-3f) jumps++;
        }
        s1 = s2;
    }
    printf("fxbase_test: clock wrap: %u particle steps followed across the wrap, %u jumps\n", m, jumps);
    FXH_CHECK(m > 100u && jumps == 0u, "no particle jumps at the clock's wrap (%u of %u)", jumps, m);
}

static void prefix_and_calm(void) {
    sh4der_fxworld_t w;
    sh4der_fx_field_t f = { 9.0f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 0.3f, 3u };
    unsigned i, missing = 0, n3, n6;

    fxh_world(&w);
    sh4der_fx_wind(&w, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f);
    sh4der_fx_step(&w, 0.01f);
    n3 = fxh_collect(&w, &f, &s1);
    f.weight = 0.6f;
    n6 = fxh_collect(&w, &f, &s2);
    for (i = 0; i < s1.n; i++) if (!fxh_find(&s2, s1.p[i].hash)) missing++;
    printf("fxbase_test: weight 0.3: %u particles, 0.6: %u\n", n3, n6);
    FXH_CHECK(n6 > n3 && missing == 0u, "a higher weight only adds (%u missing)", missing);
    f.weight = 0.0f;
    FXH_CHECK(fxh_collect(&w, &f, &s1) == 0u, "weight 0 has none");
    f.weight = 1.0f; f.density = 0.0f;
    FXH_CHECK(fxh_collect(&w, &f, &s1) == 0u, "density 0 has none");
}

static void rising(void) {
    sh4der_fxworld_t w;
    sh4der_fx_field_t f = { -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 5u };
    const float dt = 1.0f / 60.0f;
    unsigned i, k, up = 0, wraps = 0, bad = 0;

    fxh_world(&w);
    sh4der_fx_camera(&w, 0.0f, 1.7f, 0.0f, 0.0f, 0.5f, 1.2f, 640, 480);   /* tilted up: the band's top in view */
    sh4der_fx_wind(&w, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f);
    fxh_collect(&w, &f, &s1);
    FXH_CHECK(s1.n > 0u && s1.p[0].contact == -1.0f, "a rising particle has no contact");
    for (i = 0; i < 400u; i++) {
        sh4der_fx_step(&w, dt);
        fxh_collect(&w, &f, &s2);
        for (k = 0; k < s1.n; k++) {     /* consecutive steps only */
            const sh4der_fx_particle_t *q = fxh_find(&s2, s1.p[k].hash);
            float d;

            if (!q) continue;
            d = q->p[1] - s1.p[k].p[1];
            if (d > 0.0f && d < 2.0f * 2.0f * dt) up++;
            else if (d < -5.0f) wraps++;
            else bad++;
        }
        s1 = s2;
    }
    FXH_CHECK(up > 1000u && wraps >= 1u && bad == 0u, "a negative speed rises and wraps (%u up, %u wraps, %u other)", up, wraps, bad);
}

static void contact(void) {
    sh4der_fxworld_t w;
    sh4der_fx_field_t f = { 6.0f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 9u };
    unsigned i, bad = 0;

    fxh_world(&w);
    sh4der_fx_wind(&w, 0.0f, -1.0f, 45.0f, 2.0f, 2.0f);
    fxh_steps(&w, 100, 1.0f / 60.0f);
    fxh_collect(&w, &f, &s1);
    for (i = 0; i < s1.n; i++) {
        const sh4der_fx_particle_t *p = &s1.p[i];
        const float spd = 6.0f * (1.0f + 0.15f * (2.0f * (float)(p->hash >> 24) / 256.0f - 1.0f));
        const float fallen = 12.0f - (p->p[1] - p->ground);     /* the band is 12 m here */

        if (fabsf(p->contact - fallen / spd) > 2e-3f) bad++;
        if (fabsf(p->hit[0] - (p->p[0] - p->vel[0] * p->contact)) > 1e-3f || fabsf(p->hit[1] - (p->p[2] - p->vel[2] * p->contact)) > 1e-3f) bad++;
        if (p->depth < SH4DER_FX_NEAR || p->alpha < 0.0f || p->alpha > 1.0f) bad++;
        if (hypotf(p->p[0] - w.eye[0], p->p[2] - w.eye[2]) > SH4DER_FX_REACH + 0.01f) bad++;
    }
    FXH_CHECK(s1.n > 0u && bad == 0u, "contact time and place, depth, alpha, reach (%u bad of %u)", bad, s1.n);
}

static void doorway(void) {
    sh4der_fxworld_t w;
    sh4der_fx_field_t f = { 9.0f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 11u };
    unsigned i, inside = 0, beyond = 0;

    fxh_world(&w);
    sh4der_fx_volume(&w, 1, 0.0f, 3.0f, 0.0f, 3.0f, 3.0f, 3.0f, 0.0f, 1.0f, 1);   /* a room round the eye */
    sh4der_fx_wind(&w, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f);
    sh4der_fx_step(&w, 0.01f);
    FXH_CHECK(sh4der_fx_eye_weight(&w) == 0.0f, "the eye is dry");
    fxh_collect(&w, &f, &s1);
    for (i = 0; i < s1.n; i++) {
        if (fabsf(s1.p[i].p[0]) < 2.9f && fabsf(s1.p[i].p[2]) < 2.9f) inside++;
        else beyond++;
    }
    printf("fxbase_test: doorway: %u particles beyond the room, %u inside\n", beyond, inside);
    FXH_CHECK(beyond > 50u && inside == 0u, "a dry room still sees the columns outside, none in it");
    /* no wet box within reach: nothing at all */
    sh4der_fx_init(&w, 1);
    sh4der_fx_volume(&w, 0, 100.0f, 3.0f, 0.0f, 5.0f, 3.0f, 5.0f, 2.0f, 1.0f, 0);
    sh4der_fx_camera(&w, 0.0f, 1.7f, 0.0f, 0.0f, 0.0f, 1.0f, 640, 480);
    FXH_CHECK(fxh_collect(&w, &f, &s1) == 0u, "far box: early out");
}

static void cull(void) {
    sh4der_fxworld_t w;
    sh4der_fx_field_t f = { 9.0f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 13u };
    unsigned i, off = 0, behind = 0;

    fxh_world(&w);
    fxh_collect(&w, &f, &s1);
    for (i = 0; i < s1.n; i++) {
        float v[3];

        sh4der_fx_to_view(&w, s1.p[i].p, v);
        if (v[2] < SH4DER_FX_NEAR) behind++;
        else if (fabsf(v[0] / v[2]) > w.tan_x + SH4DER_FX_CELL / v[2] * 1.5f + 0.01f) off++;
    }
    FXH_CHECK(behind == 0u, "nothing behind the near cut");
    FXH_CHECK(off < s1.n / 4u, "the columns are culled to the view (%u of %u well off screen)", off, s1.n);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    volumes();
    camera();
    wind_inputs();
    drift();
    world_lock();
    clock_wrap();
    prefix_and_calm();
    rising();
    contact();
    doorway();
    cull();
    if (fxh_fails) { printf("fxbase_test: %d FAILED\n", fxh_fails); return 1; }
    printf("fxbase_test: ok\n");
    return 0;
}
