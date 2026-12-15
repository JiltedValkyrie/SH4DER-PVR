/* SH4DER-PVR: puddle host test

   puddle_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   On SH4ZAM's software back end, through test/fx_harness.h: a record never stepped draws nothing, the wetness's fill and
   dry rates and its bad inputs, the share of squares that hold a puddle, every puddle inside its wet box and outside
   the dry ones, whole strips behind one header with XMTRX kept, the rings against the contacts that land in a puddle,
   and a puddle under the eye cut at the near plane, not dropped. */

#include "sh4der_puddle.h"
#include "fx_harness.h"

static int near_(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static void setup_(sh4der_fxworld_t *w, sh4der_emit_t *e, sh4der_puddle_t *p, fxh_count_t *c) {
    unsigned k;

    fxh_world(w);
    sh4der_fx_wind(w, 0.0f, -1.0f, 0.0f, 1.5f, 8.0f);
    sh4der_fx_step(w, 1.0f / 60.0f);
    sh4der_emit_init(e, 21);
    sh4der_emit_preset(e, SH4DER_EMIT_RAIN);
    sh4der_puddle_init(p, 7);
    p->hdr[0] = 0x80000000u | 0x20u;
    for (k = 1; k < 8u; k++) p->hdr[k] = 0u;
    fxh_count_reset(c);
    sh4der_puddle_sink(p, fxh_count_send, c);
}

/* a record that was never stepped is dry: nothing is sent, nothing breaks */
static void never_stepped(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    sh4der_puddle_t p;
    fxh_count_t c;

    setup_(&w, &e, &p, &c);
    sh4der_puddle_place(&p, 0, 0.0f, 0.0f, 3.0f, 1.0f);
    FXH_CHECK(p.wet == 0.0f && sh4der_puddle_draw(&p, &e, &w, 1.0f) == 0u && c.bytes == 0u, "never stepped: dry, nothing sent");
    FXH_CHECK(sh4der_puddle_draw(&p, 0, &w, 1.0f) == 0u && c.bytes == 0u, "never stepped, no emitter");
}

static void wetness(void) {
    sh4der_fxworld_t w;
    sh4der_puddle_t p;
    unsigned i;
    int over = 0;

    fxh_world(&w);
    sh4der_puddle_init(&p, 1);
    for (i = 0; i < 1800u; i++) sh4der_puddle_step(&p, &w, 1.0f, 1.0f / 60.0f);
    FXH_CHECK(near_(p.wet, 30.0f / SH4DER_PUDDLE_FILL_S, 1e-3f), "30 s of full rain: %f", (double)p.wet);
    for (i = 0; i < 3600u; i++) sh4der_puddle_step(&p, &w, 1.0f, 1.0f / 60.0f);
    FXH_CHECK(p.wet == 1.0f && p.rain == 1.0f, "full");
    for (i = 0; i < 5400u; i++) sh4der_puddle_step(&p, &w, 0.0f, 1.0f / 60.0f);
    FXH_CHECK(near_(p.wet, 1.0f - 90.0f / SH4DER_PUDDLE_DRY_S, 1e-3f), "90 s dry: %f", (double)p.wet);
    for (i = 0; i < 20000u; i++) { sh4der_puddle_step(&p, &w, 0.4f, 1.0f / 60.0f); if (p.wet < 0.4f - 1e-6f && i > 10000u) over = 1; }
    FXH_CHECK(near_(p.wet, 0.4f, 1e-6f) && !over, "settles on a light shower's 0.4 from above");
    for (i = 0; i < 4000u; i++) sh4der_puddle_step(&p, &w, 1.0f, 1.0f / 60.0f);
    FXH_CHECK(p.wet <= 1.0f, "never over 1");

    sh4der_puddle_init(&p, 1);
    sh4der_puddle_step(&p, &w, 1.0f, -1.0f);
    sh4der_puddle_step(&p, &w, 1.0f, NAN);
    FXH_CHECK(p.wet == 0.0f, "a negative or NaN step moves nothing");
    sh4der_puddle_step(&p, &w, 1.0f, 100.0f);
    FXH_CHECK(near_(p.wet, SH4DER_FX_DT_MAX / SH4DER_PUDDLE_FILL_S, 1e-6f), "a long step is cut to SH4DER_FX_DT_MAX");
    sh4der_puddle_step(&p, &w, NAN, 0.25f);
    FXH_CHECK(p.wet < SH4DER_FX_DT_MAX / SH4DER_PUDDLE_FILL_S && p.rain == 0.0f, "NaN rain is no rain");
    sh4der_puddle_step(&p, 0, 1.0f, 0.25f);
    FXH_CHECK(p.rain == 0.0f, "no world is no rain");
}

/* the share of lattice squares that hold a puddle, and their sizes */
static void share(void) {
    sh4der_fxworld_t w;
    sh4der_puddle_t p;
    unsigned n = 0, held = 0, big = 0;
    int32_t ix, iz;

    sh4der_fx_init(&w, 1);
    sh4der_fx_volume(&w, 0, 0.0f, 6.0f, 0.0f, 500.0f, 6.0f, 500.0f, SH4DER_FX_FEATHER, 1.0f, 0);
    sh4der_puddle_init(&p, 3);
    p.wet = 1.0f;
    for (iz = -100; iz < 100; iz++) for (ix = -100; ix < 100; ix++) {
        float x, z, g = -1.0f, r;

        n++;
        if (!sh4der_puddle_cell(&p, &w, ix, iz, &x, &z, &g, &r)) continue;
        held++;
        if (r > p.size + 1e-5f || r < 0.6f * p.size - 1e-5f || g != 0.0f) big++;
    }
    printf("puddle_test: %u of %u squares hold a puddle (share %.2f)\n", held, n, (double)p.share);
    FXH_CHECK(near_((float)held / (float)n, p.share, 0.01f), "share %f", (double)held / (double)n);
    FXH_CHECK(big == 0u, "every radius between 0.6 and 1 of the size, on the ground (%u not)", big);
}

/* no puddle reaches past its wet box or into a dry box */
static void clamped(void) {
    sh4der_fxworld_t w;
    sh4der_puddle_t p;
    unsigned held = 0, out = 0, cut = 0;
    int32_t ix, iz;

    sh4der_fx_init(&w, 1);
    sh4der_fx_volume(&w, 0, 0.0f, 1.0f, 0.0f, 9.0f, 1.0f, 7.0f, SH4DER_FX_FEATHER, 1.0f, 0);
    sh4der_fx_volume(&w, 1, 2.0f, 2.0f, 1.0f, 2.0f, 2.0f, 1.5f, SH4DER_FX_FEATHER, 1.0f, 1);   /* a roof */
    sh4der_puddle_init(&p, 11);
    sh4der_puddle_shape(&p, 1.0f, 3.0f, 0.2f, 0.4f);   /* every square, large */
    p.wet = 1.0f;
    for (iz = -8; iz < 8; iz++) for (ix = -8; ix < 8; ix++) {
        float x, z, g, r;

        if (!sh4der_puddle_cell(&p, &w, ix, iz, &x, &z, &g, &r)) continue;
        held++;
        if (r < 0.6f * p.size - 1e-5f) cut++;
        if (fabsf(x) + r > 9.0f + 1e-4f || fabsf(z) + r > 7.0f + 1e-4f) out++;
        if (fabsf(x - 2.0f) - r < 2.0f - 1e-4f && fabsf(z - 1.0f) - r < 1.5f - 1e-4f) out++;
    }
    FXH_CHECK(held > 10u && cut > 0u && out == 0u, "%u puddles, %u held in, %u past an edge", held, cut, out);
    FXH_CHECK(sh4der_puddle_place(&p, 0, 30.0f, 0.0f, 0.0f, 1.0f) == 1, "place");
    {
        float r;

        FXH_CHECK(!sh4der_puddle_placed_now(&p, &w, 0u, &r), "a placed puddle outside every wet box is not there");
    }
    FXH_CHECK(sh4der_puddle_place(&p, SH4DER_PUDDLE_PLACED, 0.0f, 0.0f, 0.0f, 1.0f) == 0 && sh4der_puddle_place(&p, -1, 0.0f, 0.0f, 0.0f, 1.0f) == 0 &&
              sh4der_puddle_place(&p, 1, NAN, 0.0f, 0.0f, 1.0f) == 0 && p.placed[1].r == 0.0f, "bad places refused");
}

static void sends(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    sh4der_puddle_t p;
    fxh_count_t c;
    unsigned n;

    setup_(&w, &e, &p, &c);
    sh4der_fx_camera(&w, 0.0f, 1.7f, 0.0f, 0.0f, -0.35f, 1.0f, 640, 480);
    for (n = 0; n < 7200u; n++) sh4der_puddle_step(&p, &w, 1.0f, 1.0f / 60.0f);
    fxh_xm_load();
    n = sh4der_puddle_draw(&p, &e, &w, 1.0f);
    FXH_CHECK(fxh_xm_same(), "XMTRX unchanged by a puddle draw");
    FXH_CHECK(n > 0u && n == p.drawn + p.rings && c.hdrs == 1u && c.last_hdr0 == (0x80000000u | 0x20u) && c.strips == n && c.bad == 0u &&
              c.short_strips == 0u && c.verts == p.verts && c.bytes == 32u + 32u * p.verts && p.bytes == c.bytes,
              "one header and whole strips (%u puddles, %u rings)", p.drawn, p.rings);
    FXH_CHECK(p.drawn <= (unsigned)SH4DER_PUDDLE_MAX_DRAW && p.rings <= (unsigned)SH4DER_PUDDLE_RING_MAX, "the caps");
    printf("puddle_test: standing view, wet 1, rain at weight 1: %u puddles, %u rings, %u vertices, %u bytes\n", p.drawn, p.rings, p.verts, c.bytes);

    fxh_count_reset(&c);
    FXH_CHECK(sh4der_puddle_draw(&p, &e, &w, 0.0f) == 0u && c.bytes == 0u, "weight 0 sends nothing");
    sh4der_emit_preset(&e, SH4DER_EMIT_SNOW);
    sh4der_puddle_draw(&p, &e, &w, 1.0f);
    FXH_CHECK(p.rings == 0u && p.drawn > 0u, "snow leaves puddles and no rings");
    p.hdr[0] = 0u;
    fxh_count_reset(&c);
    FXH_CHECK(sh4der_puddle_draw(&p, &e, &w, 1.0f) == 0u && c.bytes == 0u, "an uncompiled header sends nothing");
    sh4der_puddle_sink(&p, 0, 0);
    FXH_CHECK(sh4der_puddle_draw(&p, &e, &w, 1.0f) == 0u && sh4der_puddle_draw(0, &e, &w, 1.0f) == 0u &&
              sh4der_puddle_draw(&p, &e, 0, 1.0f) == 0u, "no hook, null");
}

/* every ring is a contact of the emitter inside a puddle: the count is the walk's */
static void rings(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    sh4der_puddle_t p;
    fxh_count_t c;
    unsigned frame, total = 0, want_total = 0, bad = 0, preset;

    for (preset = 0; preset < 2u; preset++) {
        setup_(&w, &e, &p, &c);
        sh4der_fx_volume(&w, 0, 0.0f, 1.0f, 0.0f, 20.0f, 1.0f, 20.0f, 4.0f, 1.0f, 0);   /* a 2 m band */
        sh4der_emit_preset(&e, preset ? SH4DER_EMIT_DRIZZLE : SH4DER_EMIT_RAIN);
        sh4der_fx_camera(&w, 0.0f, 9.0f, 0.0f, 0.0f, -1.5f, 2.6f, 640, 480);
        sh4der_puddle_shape(&p, 0.15f, 0.5f, 0.2f, 0.4f);   /* few and small: under the ring cap */
        p.wet = 1.0f;
        for (frame = 0; frame < 30u; frame++) {
            sh4der_fx_field_t f;
            sh4der_fx_iter_t it;
            sh4der_fx_particle_t q;
            unsigned want = 0;

            sh4der_fx_step(&w, 1.0f / 60.0f);
            sh4der_puddle_draw(&p, &e, &w, 1.0f);
            f = sh4der_emit_field(&e, &w, 1.0f);
            sh4der_fx_contact_begin(&it, &w, &f, SH4DER_PUDDLE_REACH);
            while (want < (unsigned)SH4DER_PUDDLE_RING_MAX && sh4der_fx_contact_next(&it, SH4DER_PUDDLE_RING_LIFE, &q)) {
                float g;

                if (q.alpha * (1.0f - q.contact / SH4DER_PUDDLE_RING_LIFE) > 0.0f && sh4der_puddle_inside(&p, &w, q.p[0], q.p[2], &g)) want++;
            }
            if (p.rings != want) bad++;
            total += p.rings; want_total += want;
        }
    }
    printf("puddle_test: rings over 60 frames: %u, the contacts in a puddle: %u; record %u B\n", total, want_total, (unsigned)sizeof(sh4der_puddle_t));
    FXH_CHECK(total > 0u && bad == 0u, "rings = contacts inside a puddle (%u frames differ)", bad);
}

/* a puddle under the eye is cut at the near plane, not dropped */
static void near_cut(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    sh4der_puddle_t p;
    fxh_count_t c;

    setup_(&w, &e, &p, &c);
    sh4der_fx_camera(&w, 0.0f, 1.7f, 0.0f, 0.0f, -1.0f, 1.0f, 640, 480);     /* looking down at the feet: the eye over the puddle */
    sh4der_puddle_shape(&p, 0.0f, 0.8f, 0.2f, 0.0f);
    sh4der_puddle_place(&p, 0, 0.0f, 0.0f, 0.5f, 2.0f);
    p.wet = 1.0f;
    sh4der_puddle_draw(&p, 0, &w, 1.0f);
    FXH_CHECK(p.drawn == 1u && c.strips == 1u && c.verts >= 3u && c.verts <= 5u && c.bad == 0u && isfinite(c.min_y) && isfinite(c.max_y),
              "the puddle at the feet is drawn, cut (%u vertices)", c.verts);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    never_stepped();
    wetness();
    share();
    clamped();
    sends();
    rings();
    near_cut();
    if (fxh_fails) { printf("puddle_test: %d FAILED\n", fxh_fails); return 1; }
    printf("puddle_test: ok\n");
    return 0;
}
