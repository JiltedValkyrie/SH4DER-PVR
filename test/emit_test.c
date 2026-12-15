/* SH4DER-PVR: host test of the effect emitter (include/sh4der_emit.h, src/sh4der_emit.c)

   emit_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   The draw through the send hook, counted: one header before any vertex, every strip ended, the bytes a mode sends
   (TRI streak 3 vertices, QUAD and specks 4, 32 B each), the same particles in TRI and QUAD, nothing at weight 0, with
   no hook or with an uncompiled header, the caps, XMTRX the same after every draw, the vertices on the screen. The
   wind: the calm density share, a gust adds particles and drops none, a missing lookahead draws what lookahead = gust
   draws, the lean held under its cap and longer in a gust. The presets, the shape and colour pins held to their
   ranges, the colour packing, the two textures, the punch-through dots. On SH4ZAM's software back end. */

#include "fx_harness.h"

static int near_(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static void setup_(sh4der_fxworld_t *w, sh4der_emit_t *e, fxh_count_t *c) {
    fxh_world(w);
    sh4der_fx_wind(w, 0.0f, -1.0f, 0.0f, 1.5f, 8.0f);
    sh4der_fx_step(w, 1.0f / 60.0f);
    sh4der_emit_init(e, 21);
    fxh_fake_headers(e);
    fxh_count_reset(c);
    sh4der_emit_sink(e, fxh_count_send, c);
}

static void draw_counts(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    fxh_count_t c;
    unsigned n_tri, n_quad, n_sp, n_spq;

    setup_(&w, &e, &c);
    fxh_xm_load();
    n_tri = sh4der_emit_draw(&e, &w, SH4DER_EMIT_TRI, 1.0f);
    FXH_CHECK(fxh_xm_same(), "XMTRX unchanged by a TRI draw");
    FXH_CHECK(n_tri > 50u && c.bad == 0u && c.short_strips == 0u && c.open == 0u, "TRI: %u particles, bad %u", n_tri, c.bad);
    FXH_CHECK(c.hdrs == 1u && c.last_hdr0 == (0x80000000u | SH4DER_EMIT_HDR_TRI_BLEND), "one TRI blend header");
    FXH_CHECK(c.verts == 3u * n_tri && c.strips == n_tri && c.bytes == 32u + 96u * n_tri && e.bytes == c.bytes, "TRI bytes %u", c.bytes);
    FXH_CHECK(c.min_x > -800.0f && c.max_x < 1440.0f && c.min_y > -800.0f && c.max_y < 1280.0f, "near the screen: x %g..%g y %g..%g", c.min_x, c.max_x, c.min_y, c.max_y);
    printf("emit_test: rain-like streaks, TRI: %u particles, %u vertices, %u bytes\n", n_tri, c.verts, c.bytes);

    fxh_count_reset(&c);
    n_quad = sh4der_emit_draw(&e, &w, SH4DER_EMIT_QUAD, 1.0f);
    FXH_CHECK(fxh_xm_same(), "XMTRX unchanged by a QUAD draw");
    FXH_CHECK(c.hdrs == 1u && c.last_hdr0 == (0x80000000u | SH4DER_EMIT_HDR_STREAK_BLEND), "one streak header");
    FXH_CHECK(c.verts == 4u * n_quad && c.bytes == 32u + 128u * n_quad && c.bad == 0u, "QUAD bytes %u", c.bytes);
    printf("emit_test: the same in QUAD: %u particles, %u bytes\n", n_quad, c.bytes);
    FXH_CHECK(n_quad == n_tri, "TRI and QUAD draw the same particles (%u, %u)", n_tri, n_quad);

    /* specks */
    sh4der_emit_preset(&e, SH4DER_EMIT_ASH);
    fxh_count_reset(&c);
    n_sp = sh4der_emit_draw(&e, &w, SH4DER_EMIT_TRI, 1.0f);
    FXH_CHECK(n_sp > 20u && c.verts == 4u * n_sp && c.last_hdr0 == (0x80000000u | SH4DER_EMIT_HDR_TRI_BLEND), "speck TRI %u", n_sp);
    fxh_count_reset(&c);
    n_spq = sh4der_emit_draw(&e, &w, SH4DER_EMIT_QUAD, 1.0f);
    FXH_CHECK(n_spq == n_sp && c.last_hdr0 == (0x80000000u | SH4DER_EMIT_HDR_DOT_BLEND), "speck QUAD %u", n_spq);
    sh4der_emit_preset(&e, SH4DER_EMIT_EMBERS);
    fxh_count_reset(&c);
    sh4der_emit_draw(&e, &w, SH4DER_EMIT_QUAD, 1.0f);
    FXH_CHECK(c.last_hdr0 == (0x80000000u | SH4DER_EMIT_HDR_DOT_ADD), "embers add");

    /* the dots */
    fxh_count_reset(&c);
    n_sp = sh4der_emit_draw_dots(&e, &w, 1.0f);
    FXH_CHECK(fxh_xm_same(), "XMTRX unchanged by the dots");
    FXH_CHECK(n_sp > 0u && n_sp <= (unsigned)SH4DER_EMIT_DOTS_MAX && c.verts == 4u * n_sp && c.last_hdr0 == (0x80000000u | SH4DER_EMIT_HDR_PT), "dots %u", n_sp);
    printf("emit_test: embers as dots: %u, %u bytes\n", n_sp, c.bytes);
}

static void nothing_sent(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    fxh_count_t c;

    setup_(&w, &e, &c);
    FXH_CHECK(fxh_weight0(&e, &w, SH4DER_EMIT_TRI) && fxh_weight0(&e, &w, SH4DER_EMIT_QUAD), "weight 0 sends nothing");
    fxh_count_reset(&c);
    sh4der_emit_sink(&e, fxh_count_send, &c);
    sh4der_emit_shape(&e, SH4DER_EMIT_STREAK, 0.36f, 1.2f, 0.03f, 9.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.35f);
    FXH_CHECK(sh4der_emit_draw(&e, &w, SH4DER_EMIT_TRI, 1.0f) == 0u && c.bytes == 0u, "density 0 sends nothing");
    sh4der_emit_shape(&e, SH4DER_EMIT_STREAK, 0.36f, 1.2f, 0.03f, 9.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.35f);
    FXH_CHECK(sh4der_emit_draw(&e, &w, 2, 1.0f) == 0u && c.bytes == 0u, "an unknown mode sends nothing");
    e.hdr[SH4DER_EMIT_HDR_TRI_BLEND][0] = 0u;
    FXH_CHECK(sh4der_emit_draw(&e, &w, SH4DER_EMIT_TRI, 1.0f) == 0u && c.bytes == 0u, "an uncompiled header sends nothing");
    fxh_fake_headers(&e);
    sh4der_emit_sink(&e, 0, 0);
    FXH_CHECK(sh4der_emit_draw(&e, &w, SH4DER_EMIT_TRI, 1.0f) == 0u, "no hook sends nothing");
    sh4der_emit_sink(&e, fxh_count_send, &c);
    w.cam_ok = 0u;
    FXH_CHECK(sh4der_emit_draw(&e, &w, SH4DER_EMIT_TRI, 1.0f) == 0u && c.bytes == 0u, "no camera sends nothing");
    FXH_CHECK(sh4der_emit_draw(0, &w, SH4DER_EMIT_TRI, 1.0f) == 0u && sh4der_emit_draw(&e, 0, SH4DER_EMIT_TRI, 1.0f) == 0u, "null");
}

static void caps(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    fxh_count_t c;

    setup_(&w, &e, &c);
    sh4der_fx_volume(&w, 0, 0.0f, 6.0f, 0.0f, 50.0f, 6.0f, 50.0f, 4.0f, 1.0f, 0);
    sh4der_fx_camera(&w, 0.0f, 9.0f, 0.0f, 0.0f, -1.5f, 2.6f, 640, 480);     /* looking down over a wide field */
    FXH_CHECK(sh4der_emit_draw(&e, &w, SH4DER_EMIT_TRI, 1.0f) == (unsigned)SH4DER_EMIT_MAX_DRAW, "the draw cap (%u)", e.drawn);
    sh4der_emit_preset(&e, SH4DER_EMIT_ASH);
    sh4der_emit_shape(&e, SH4DER_EMIT_SPECK, 0.36f, 1.2f, 0.03f, 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f);
    FXH_CHECK(sh4der_emit_draw_dots(&e, &w, 1.0f) == (unsigned)SH4DER_EMIT_DOTS_MAX, "the dots cap (%u)", e.drawn);
}

static void gusts(void) {
    sh4der_fxworld_t w, w2;
    sh4der_emit_t e;
    fxh_count_t c, c2;
    sh4der_fx_field_t f0, f1;
    unsigned n0, n1, i, missing = 0;
    float l[3], lg[3];
    static fxh_set_t a, b;

    setup_(&w, &e, &c);
    f1 = sh4der_emit_field(&e, &w, 1.0f);
    sh4der_fx_wind(&w, 1.0f, -1.0f, 0.0f, 1.5f, 8.0f);
    sh4der_fx_step(&w, 0.0f);
    f1 = sh4der_emit_field(&e, &w, 1.0f);
    sh4der_fx_wind(&w, 0.0f, -1.0f, 0.0f, 1.5f, 8.0f);
    sh4der_fx_step(&w, 0.0f);
    f0 = sh4der_emit_field(&e, &w, 1.0f);
    FXH_CHECK(near_(f0.density, SH4DER_EMIT_CALM_DENSITY, 1e-6f) && near_(f1.density, 1.0f, 1e-6f), "calm share %g, gust %g", f0.density, f1.density);
    n0 = fxh_collect(&w, &f0, &a);
    n1 = fxh_collect(&w, &f1, &b);
    for (i = 0; i < a.n; i++) if (!fxh_find(&b, a.p[i].hash)) missing++;
    printf("emit_test: calm %u particles, gust %u\n", n0, n1);
    FXH_CHECK(n1 > n0 && missing == 0u, "a gust adds particles and drops none (%u missing)", missing);

    /* a missing lookahead is lookahead = gust */
    setup_(&w, &e, &c);
    setup_(&w2, &e, &c2);
    sh4der_emit_init(&e, 21);
    fxh_fake_headers(&e);
    sh4der_fx_wind(&w, 0.4f, -1.0f, 30.0f, 1.5f, 8.0f);
    sh4der_fx_wind(&w2, 0.4f, 0.4f, 30.0f, 1.5f, 8.0f);
    sh4der_fx_step(&w, 1.0f / 60.0f);
    sh4der_fx_step(&w2, 1.0f / 60.0f);
    sh4der_emit_sink(&e, fxh_count_send, &c);
    fxh_count_reset(&c);
    sh4der_emit_draw(&e, &w, SH4DER_EMIT_TRI, 1.0f);
    sh4der_emit_sink(&e, fxh_count_send, &c2);
    fxh_count_reset(&c2);
    sh4der_emit_draw(&e, &w2, SH4DER_EMIT_TRI, 1.0f);
    FXH_CHECK(c.bytes == c2.bytes && c.min_x == c2.min_x && c.max_y == c2.max_y, "absent lookahead draws as lookahead = gust");

    /* the lean: longer in a gust, a lookahead leads it, held under the cap */
    sh4der_emit_lean(&e, &w, l);
    sh4der_fx_wind(&w, 0.4f, 1.0f, 30.0f, 1.5f, 8.0f);
    sh4der_fx_step(&w, 1.0f / 60.0f);
    sh4der_emit_lean(&e, &w, lg);
    FXH_CHECK(hypotf(lg[0], lg[2]) > hypotf(l[0], l[2]), "a rising lookahead leans the streaks ahead");
    FXH_CHECK(near_(atan2f(l[0], l[2]), 30.0f * SHZ_F_PI / 180.0f, 1e-3f), "the lean follows the wind's direction");
    sh4der_fx_wind(&w, 1.0f, -1.0f, 0.0f, 30.0f, 40.0f);
    sh4der_fx_step(&w, 1.0f / 60.0f);
    sh4der_emit_shape(&e, SH4DER_EMIT_STREAK, 0.36f, 1.2f, 0.03f, 2.0f, 45.0f, 0.0f, 1.0f, 1.0f, 0.35f);
    sh4der_emit_lean(&e, &w, l);
    FXH_CHECK(hypotf(l[0], l[2]) > 10.0f, "a storm's lean before the cap (%g)", hypotf(l[0], l[2]));
    fxh_count_reset(&c);
    sh4der_emit_sink(&e, fxh_count_send, &c);
    FXH_CHECK(sh4der_emit_draw(&e, &w, SH4DER_EMIT_TRI, 1.0f) > 0u && c.bad == 0u, "a capped storm still draws");
}

/* the lean cap, on the screen: with the view along +z and the wind toward +x a streak's tail and head share a depth, so
   its sideways run over its rise on the screen is its lean */
typedef struct strip_slope_ {
    unsigned n, k, over;
    float tail[2], worst, cap;
} strip_slope_t;

static void slope_send_(void *user, const void *data, uint32_t bytes) {
    strip_slope_t *s = (strip_slope_t *)user;
    sh4der_emit_rec_t r;

    if (bytes != 32u) return;
    memcpy(&r, data, sizeof(r));
    if ((r.flags >> 29) == 4u) return;
    if (s->k == 0u) { s->tail[0] = r.x; s->tail[1] = r.y; }
    else if (s->k == 1u) { s->tail[0] -= r.x * 0.5f; s->tail[1] -= r.y * 0.5f; }
    else {
        const float dx = s->tail[0] - r.x * 0.5f, dy = s->tail[1] - r.y * 0.5f;
        const float slope = fabsf(dy) > 1e-3f ? fabsf(dx / dy) : 0.0f;

        if (slope > s->worst) s->worst = slope;
        if (slope > s->cap * 1.02f + 0.02f) s->over++;
        s->n++;
    }
    s->k = r.flags == 0xF0000000u ? 0u : s->k + 1u;
}

static void lean_cap(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    fxh_count_t c;
    strip_slope_t sl;
    float l[3];

    setup_(&w, &e, &c);
    memset(&sl, 0, sizeof(sl));
    sl.cap = tanf(SH4DER_FX_SLANT_MAX * SHZ_F_PI / 180.0f);
    sh4der_fx_wind(&w, 1.0f, -1.0f, 90.0f, 30.0f, 40.0f);
    sh4der_fx_step(&w, 1.0f / 60.0f);
    sh4der_emit_shape(&e, SH4DER_EMIT_STREAK, 0.5f, 1.2f, 0.03f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.35f);
    sh4der_emit_lean(&e, &w, l);
    FXH_CHECK(hypotf(l[0], l[2]) > sl.cap, "the lean before the cap is past it (%g)", hypotf(l[0], l[2]));
    sh4der_emit_sink(&e, slope_send_, &sl);
    sh4der_emit_draw(&e, &w, SH4DER_EMIT_TRI, 1.0f);
    printf("emit_test: storm lean: %u streaks, steepest %.3f on screen, cap %.3f\n", sl.n, sl.worst, sl.cap);
    FXH_CHECK(sl.n > 20u && sl.over == 0u && sl.worst > sl.cap * 0.9f, "every streak held under the cap (%u over)", sl.over);
}

static void pins_and_presets(void) {
    sh4der_emit_t e;
    int k;

    sh4der_emit_init(&e, 3);
    FXH_CHECK(e.shape == SH4DER_EMIT_STREAK && e.blend == SH4DER_EMIT_BLEND && e.length == 0.36f && e.wind == 1.0f && e.seed == 3u, "init defaults");
    for (k = 0; k < SH4DER_EMIT_PRESETS; k++) {
        const sh4der_emit_preset_t *r = sh4der_emit_preset_row(k);

        FXH_CHECK(sh4der_emit_preset(&e, k) && e.preset == (uint32_t)k, "preset %d", k);
        FXH_CHECK(r->alpha > 0.0f && r->alpha <= 1.0f && r->wind >= 0.0f && r->wind <= 1.0f && r->length > 0.0f && r->size > 0.0f &&
                  r->speed >= -20.0f && r->speed <= 20.0f && (r->shape == SH4DER_EMIT_STREAK || r->shape == SH4DER_EMIT_SPECK), "row %d valid", k);
    }
    FXH_CHECK(sh4der_emit_preset_row(SH4DER_EMIT_EMBERS)->speed < 0.0f, "embers rise");
    FXH_CHECK(near_(sh4der_emit_preset_row(SH4DER_EMIT_SPARKS)->wind, 0.2f, 1e-6f), "sparks follow the wind a little");
    FXH_CHECK(!sh4der_emit_preset(&e, SH4DER_EMIT_PRESETS) && !sh4der_emit_preset(&e, -1) && e.preset == (uint32_t)(SH4DER_EMIT_PRESETS - 1),
              "unknown preset changes nothing");
    {
        const sh4der_emit_preset_t *rain = sh4der_emit_preset_row(SH4DER_EMIT_RAIN), *dz = sh4der_emit_preset_row(SH4DER_EMIT_DRIZZLE);
        const sh4der_emit_preset_t *snow = sh4der_emit_preset_row(SH4DER_EMIT_SNOW);
        sh4der_emit_t d;

        sh4der_emit_init(&d, 3);
        FXH_CHECK(rain->shape == d.shape && rain->blend == d.blend && rain->speed == d.speed && rain->length == d.length && rain->width == d.width &&
                  rain->alpha == d.alpha && rain->wind == d.wind && rain->r == d.r && rain->g == d.g && rain->b == d.b && rain->a == d.a,
                  "RAIN is the pins' defaults");
        FXH_CHECK(dz->shape == SH4DER_EMIT_STREAK && dz->speed < rain->speed && dz->length < rain->length && dz->alpha < rain->alpha,
                  "drizzle: slower, shorter and fainter than rain");
        FXH_CHECK(snow->shape == SH4DER_EMIT_SPECK && snow->speed > 0.0f && snow->speed < dz->speed && snow->sway > 0.0f && snow->sway_hz > 0.0f,
                  "snow: specks that fall slowly and sway");
    }
    sh4der_emit_shape(&e, 5, 9.0f, 9.0f, 9.0f, 99.0f, 90.0f, 5.0f, 2.0f, 2.0f, 2.0f);
    FXH_CHECK(e.shape == SH4DER_EMIT_SPECK && e.length == 2.0f && e.width == 4.0f && e.size == 0.3f && e.speed == 20.0f && e.slant == 45.0f &&
              e.sway == 1.0f && e.wind == 1.0f && e.density == 1.0f && e.alpha == 1.0f, "shape held to the pins' ranges");
    sh4der_emit_shape(&e, SH4DER_EMIT_STREAK, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN);
    FXH_CHECK(e.shape == SH4DER_EMIT_STREAK && e.length == 2.0f, "not finite ignored");
    sh4der_emit_colour(&e, 1.0f, 0.5f, 0.0f, 2.0f, SH4DER_EMIT_ADD);
    e.alpha = 0.5f;
    FXH_CHECK(e.blend == SH4DER_EMIT_ADD && sh4der_emit_argb(&e, 1.0f) == 0x80FF8000u, "packed %08x", (unsigned)sh4der_emit_argb(&e, 1.0f));
    FXH_CHECK((sh4der_emit_argb(&e, 0.0f) >> 24) == 0u, "alpha 0");
    sh4der_emit_colour(&e, 0.0f, 0.0f, 0.0f, 1.0f, 7);
    FXH_CHECK(e.blend == SH4DER_EMIT_ADD, "unknown blend ignored");
}

static void textures(void) {
    static uint16_t st[SH4DER_EMIT_STREAK_LEN * SH4DER_EMIT_STREAK_ACROSS], dt[SH4DER_EMIT_DOT_SIDE * SH4DER_EMIT_DOT_SIDE];
    const unsigned mid = (unsigned)SH4DER_EMIT_STREAK_ACROSS / 2u;

    sh4der_emit_streak_texels(st);
    sh4der_emit_dot_texels(dt);
    FXH_CHECK((st[mid * SH4DER_EMIT_STREAK_LEN + 0] >> 12) <= 1u, "the tail is clear");
    FXH_CHECK((st[mid * SH4DER_EMIT_STREAK_LEN + 50] >> 12) >= 14u, "the body near the head is full");
    FXH_CHECK((st[mid * SH4DER_EMIT_STREAK_LEN + SH4DER_EMIT_STREAK_LEN - 1] >> 12) < (st[mid * SH4DER_EMIT_STREAK_LEN + 50] >> 12), "the head is rounded");
    FXH_CHECK((st[0 * SH4DER_EMIT_STREAK_LEN + 50] >> 12) < 4u, "the edge across is soft");
    FXH_CHECK((st[mid * SH4DER_EMIT_STREAK_LEN + 50] & 0x0FFFu) == 0x0FFFu, "white");
    FXH_CHECK((dt[8 * SH4DER_EMIT_DOT_SIDE + 8] >> 12) >= 13u && (dt[0] >> 12) == 0u, "the dot: full middle, clear corner");
}

/* each weather row draws in both modes: whole strips, the header first, XMTRX kept, the right vertices a particle */
static void weather_presets(void) {
    static const int kinds[3] = { SH4DER_EMIT_RAIN, SH4DER_EMIT_DRIZZLE, SH4DER_EMIT_SNOW };
    static const char *const names[3] = { "rain", "drizzle", "snow" };
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    fxh_count_t c;
    unsigned k, m;

    setup_(&w, &e, &c);
    fxh_xm_load();
    for (k = 0; k < 3u; k++) {
        FXH_CHECK(sh4der_emit_preset(&e, kinds[k]), "%s preset", names[k]);
        for (m = 0; m < 2u; m++) {
            const unsigned per = (e.shape == SH4DER_EMIT_STREAK && m == SH4DER_EMIT_TRI) ? 3u : 4u;
            unsigned n;

            fxh_count_reset(&c);
            n = sh4der_emit_draw(&e, &w, (int)m, 1.0f);
            FXH_CHECK(n > 20u && c.bad == 0u && c.short_strips == 0u && c.hdrs == 1u && c.verts == per * n && fxh_xm_same(),
                      "%s mode %u: %u particles, %u vertices, %u bad", names[k], m, n, c.verts, c.bad);
            printf("emit_test: %s %s: %u particles, %u bytes\n", names[k], m ? "QUAD" : "TRI", n, c.bytes);
        }
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    draw_counts();
    nothing_sent();
    caps();
    gusts();
    lean_cap();
    pins_and_presets();
    weather_presets();
    textures();
    if (fxh_fails) { printf("emit_test: %d FAILED\n", fxh_fails); return 1; }
    printf("emit_test: ok\n");
    return 0;
}
