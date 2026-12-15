/* SH4DER-PVR: splash host test

   splash_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   On SH4ZAM's software back end, through test/fx_harness.h: the field's contact walk against its particle walk (the
   same hits and ages), the contacts' count against the density, the untied splashes' count and place, the clock's wrap
   moving no untied splash, what sends nothing, whole strips behind one header, XMTRX kept, the atlas's cells. */

#include "sh4der_splash.h"
#include "fx_harness.h"

static int near_(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static void setup_(sh4der_fxworld_t *w, sh4der_emit_t *e, sh4der_splash_t *s, fxh_count_t *c) {
    unsigned i, k;

    fxh_world(w);
    sh4der_fx_wind(w, 0.0f, -1.0f, 0.0f, 1.5f, 8.0f);
    sh4der_fx_step(w, 1.0f / 60.0f);
    sh4der_emit_init(e, 21);
    sh4der_emit_preset(e, SH4DER_EMIT_RAIN);
    sh4der_splash_init(s, 5);
    for (i = 0; i < (unsigned)SH4DER_SPLASH_HDRS; i++) {
        s->hdr[i][0] = 0x80000000u | (0x10u + i);
        for (k = 1; k < 8u; k++) s->hdr[i][k] = 0u;
    }
    fxh_count_reset(c);
    sh4der_splash_sink(s, fxh_count_send, c);
}

/* every contact of the walk is a particle of the field that landed under life seconds ago, at the same place */
static void contacts_match(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    sh4der_fx_field_t f;
    sh4der_fx_iter_t it;
    sh4der_fx_particle_t p;
    static fxh_set_t all;
    unsigned n = 0, matched = 0, bad = 0, i, frame;

    fxh_world(&w);
    sh4der_fx_volume(&w, 0, 0.0f, 1.0f, 0.0f, 20.0f, 1.0f, 20.0f, 4.0f, 1.0f, 0);   /* a 2 m band: the landed drops stay in view */
    sh4der_fx_wind(&w, 0.4f, -1.0f, 30.0f, 1.5f, 8.0f);
    sh4der_emit_init(&e, 9);
    sh4der_fx_camera(&w, 0.0f, 9.0f, 0.0f, 0.0f, -1.5f, 2.6f, 640, 480);     /* looking down: the whole reach in view */
    for (frame = 0; frame < 40u; frame++) {
        sh4der_fx_step(&w, 1.0f / 60.0f);
        f = sh4der_emit_field(&e, &w, 1.0f);
        fxh_collect(&w, &f, &all);
        if (!sh4der_fx_contact_begin(&it, &w, &f, SH4DER_SPLASH_REACH)) { bad++; continue; }
        while (sh4der_fx_contact_next(&it, SH4DER_SPLASH_LIFE, &p)) {
            const sh4der_fx_particle_t *q = fxh_find(&all, p.hash);
            const float d = sqrtf((p.p[0] - w.eye[0]) * (p.p[0] - w.eye[0]) + (p.p[2] - w.eye[2]) * (p.p[2] - w.eye[2]));

            n++;
            if (!(p.contact >= 0.0f && p.contact < SH4DER_SPLASH_LIFE) || p.p[1] != p.ground || d > SH4DER_SPLASH_REACH ||
                p.depth < SH4DER_FX_NEAR || !(p.alpha > 0.0f)) bad++;
            if (q) {     /* the particle walk drew it too: the same hit and age */
                if (near_(q->contact, p.contact, 1e-5f) && near_(q->hit[0], p.hit[0], 1e-4f) && near_(q->hit[1], p.hit[1], 1e-4f)) matched++;
                else bad++;
            }
        }
        /* and every drawn particle that landed in the reach under life ago is a contact */
        for (i = 0; i < all.n; i++) {
            const sh4der_fx_particle_t *q = &all.p[i];
            float pt[3], view[3], d;

            if (!(q->contact >= 0.0f && q->contact < SH4DER_SPLASH_LIFE)) continue;
            d = sqrtf((q->hit[0] - w.eye[0]) * (q->hit[0] - w.eye[0]) + (q->hit[1] - w.eye[2]) * (q->hit[1] - w.eye[2]));
            if (d > SH4DER_SPLASH_REACH - 0.01f) continue;
            pt[0] = q->hit[0]; pt[1] = q->ground; pt[2] = q->hit[1];
            if (!sh4der_fx_seen_(&w, pt, view)) continue;
            sh4der_fx_contact_begin(&it, &w, &f, SH4DER_SPLASH_REACH);
            p.hash = ~q->hash;
            while (sh4der_fx_contact_next(&it, SH4DER_SPLASH_LIFE, &p) && p.hash != q->hash) {}
            if (p.hash != q->hash) bad++;
        }
    }
    printf("splash_test: contacts: %u over 40 frames, %u also drawn as drops and the same, %u wrong\n", n, matched, bad);
    FXH_CHECK(n > 100u && matched > 0u && bad == 0u, "the contact walk is the field's contacts (%u, %u wrong)", n, bad);
}

/* the contacts a frame on average against the density: (K x density / cell^2) x (life x speed / band) x pi reach^2 */
static void contact_rate(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    sh4der_fx_field_t f;
    sh4der_fx_iter_t it;
    sh4der_fx_particle_t p;
    unsigned frame, total = 0;
    float expect, mean;

    fxh_world(&w);
    sh4der_fx_volume(&w, 0, 0.0f, 6.0f, 0.0f, 40.0f, 6.0f, 40.0f, 4.0f, 1.0f, 0);
    sh4der_fx_wind(&w, 0.0f, -1.0f, 0.0f, 1.5f, 8.0f);
    sh4der_emit_init(&e, 4);
    sh4der_fx_camera(&w, 0.0f, 9.0f, 0.0f, 0.0f, -1.5f, 2.6f, 640, 480);
    for (frame = 0; frame < 600u; frame++) {
        sh4der_fx_step(&w, 1.0f / 60.0f);
        f = sh4der_emit_field(&e, &w, 1.0f);
        if (!sh4der_fx_contact_begin(&it, &w, &f, SH4DER_SPLASH_REACH)) continue;
        while (sh4der_fx_contact_next(&it, SH4DER_SPLASH_LIFE, &p)) total++;
    }
    f = sh4der_emit_field(&e, &w, 1.0f);
    expect = (float)SH4DER_FX_PER_CELL * f.density / (SH4DER_FX_CELL * SH4DER_FX_CELL) *
             (SH4DER_SPLASH_LIFE * e.speed / SH4DER_FX_HEIGHT) * 3.14159265f * SH4DER_SPLASH_REACH * SH4DER_SPLASH_REACH;
    mean = (float)total / 600.0f;
    printf("splash_test: contacts a frame: %.1f, expected %.1f\n", mean, expect);
    FXH_CHECK(mean > 0.8f * expect && mean < 1.2f * expect, "contact rate %.1f against %.1f", mean, expect);
}

/* untied splashes: inside the wet box only, their count against the expectation, and nothing at extra 0 */
static void extras(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    sh4der_splash_t s;
    fxh_count_t c;
    unsigned frame, total = 0, outside = 0;
    float expect, mean, need;

    setup_(&w, &e, &s, &c);
    sh4der_fx_volume(&w, 0, 0.0f, 6.0f, 0.0f, 2.0f, 6.0f, 2.0f, 0.0f, 1.0f, 0);     /* a 4 x 4 m box, hard edge */
    sh4der_fx_camera(&w, 0.0f, 9.0f, 0.0f, 0.0f, -1.5f, 2.6f, 640, 480);
    for (frame = 0; frame < 600u; frame++) {
        unsigned n;

        sh4der_fx_step(&w, 1.0f / 60.0f);
        fxh_count_reset(&c);
        n = sh4der_splash_draw(&s, &e, &w, 1.0f);
        total += n - s.tied;
        if (c.min_x < 0.0f || c.max_x > 640.0f) outside++;
    }
    /* need a square = density x 3; slots ceil(need), each alive life x hz of the time */
    need = sh4der_emit_field(&e, &w, 1.0f).density * (float)SH4DER_SPLASH_EXTRA_PER_CELL;
    expect = 16.0f * shz_ceilf(need) * SH4DER_SPLASH_LIFE * SH4DER_SPLASH_EXTRA_HZ;
    mean = (float)total / 600.0f;
    printf("splash_test: untied a frame in a 4 x 4 m box: %.1f, expected %.1f\n", mean, expect);
    FXH_CHECK(mean > 0.8f * expect && mean < 1.2f * expect, "untied rate %.1f against %.1f", mean, expect);
    FXH_CHECK(outside == 0u, "the box's splashes stay on its part of the screen (%u frames off)", outside);

    sh4der_splash_shape(&s, 0.12f, 0.5f, 0.0f);
    fxh_count_reset(&c);
    sh4der_splash_draw(&s, &e, &w, 1.0f);
    FXH_CHECK(s.drawn == s.tied, "extra 0: only the drops' own (%u, %u)", s.drawn, s.tied);
}

/* the clock's wrap moves no untied splash */
static void extras_wrap(void) {
    unsigned k, alive = 0, bad = 0;
    int32_t ix;

    for (ix = -20; ix < 20; ix++) for (k = 0; k < 3u; k++) {
        float a0, x0, z0, a1, x1, z1;
        const float t = 0.05f + 0.013f * (float)(ix + 20);
        const int l0 = sh4der_splash_extra_at(ix, 3, k, 7u, t, &a0, &x0, &z0);
        const int l1 = sh4der_splash_extra_at(ix, 3, k, 7u, t + SH4DER_FX_CLOCK_WRAP, &a1, &x1, &z1);

        if (l0 != l1) { bad++; continue; }
        if (!l0) continue;
        alive++;
        if (!near_(a0, a1, 2e-3f) || x0 != x1 || z0 != z1) bad++;
    }
    printf("splash_test: wrap: %u live untied splashes compared across the clock's period, %u moved\n", alive, bad);
    FXH_CHECK(alive > 5u && bad == 0u, "the wrap moves no untied splash (%u of %u)", bad, alive);
}

static void sends(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    sh4der_splash_t s;
    fxh_count_t c;
    unsigned n;

    setup_(&w, &e, &s, &c);
    sh4der_fx_camera(&w, 0.0f, 1.7f, 0.0f, 0.0f, -0.35f, 1.0f, 640, 480);     /* standing, looking a little down */
    fxh_xm_load();
    n = sh4der_splash_draw(&s, &e, &w, 1.0f);
    FXH_CHECK(fxh_xm_same(), "XMTRX unchanged by a splash draw");
    FXH_CHECK(n > 0u && c.hdrs == 1u && c.last_hdr0 == (0x80000000u | 0x10u) && c.verts == 4u * n && c.strips == n && c.bad == 0u &&
              c.short_strips == 0u && c.bytes == 32u + 128u * n && s.bytes == c.bytes, "one header and whole strips (%u splashes)", n);
    printf("splash_test: standing view, rain at weight 1: %u splashes (%u the drops' own), %u bytes\n", n, s.tied, c.bytes);
    FXH_CHECK(n <= (unsigned)SH4DER_SPLASH_MAX_DRAW, "the cap");

    sh4der_splash_colour(&s, 1.0f, 0.7f, 0.3f, 1.0f, SH4DER_EMIT_ADD);
    fxh_count_reset(&c);
    sh4der_splash_draw(&s, &e, &w, 1.0f);
    FXH_CHECK(c.last_hdr0 == (0x80000000u | 0x11u), "ADD takes the added header");

    fxh_count_reset(&c);
    FXH_CHECK(sh4der_splash_draw(&s, &e, &w, 0.0f) == 0u && c.bytes == 0u, "weight 0 sends nothing");
    sh4der_emit_contacts(&e, SH4DER_EMIT_CONTACT_RINGS);
    FXH_CHECK(sh4der_splash_draw(&s, &e, &w, 1.0f) == 0u && c.bytes == 0u, "an emitter of rings does not splash");
    sh4der_emit_preset(&e, SH4DER_EMIT_SNOW);
    FXH_CHECK(sh4der_splash_draw(&s, &e, &w, 1.0f) == 0u && c.bytes == 0u, "snow does not splash");
    sh4der_emit_preset(&e, SH4DER_EMIT_RAIN);
    s.hdr[SH4DER_SPLASH_HDR_ADD][0] = 0u;
    FXH_CHECK(sh4der_splash_draw(&s, &e, &w, 1.0f) == 0u && c.bytes == 0u, "an uncompiled header sends nothing");
    sh4der_splash_sink(&s, 0, 0);
    FXH_CHECK(sh4der_splash_draw(&s, &e, &w, 1.0f) == 0u, "no hook sends nothing");
    FXH_CHECK(sh4der_splash_draw(0, &e, &w, 1.0f) == 0u && sh4der_splash_draw(&s, 0, &w, 1.0f) == 0u && sh4der_splash_draw(&s, &e, 0, 1.0f) == 0u, "null");
    FXH_CHECK(sh4der_emit_preset_row(SH4DER_EMIT_RAIN)->contacts == SH4DER_EMIT_CONTACT_SPLASH &&
              sh4der_emit_preset_row(SH4DER_EMIT_DRIZZLE)->contacts == SH4DER_EMIT_CONTACT_RINGS &&
              sh4der_emit_preset_row(SH4DER_EMIT_SNOW)->contacts == SH4DER_EMIT_CONTACT_NONE, "the presets' contacts");
}

/* a tied splash lives for life seconds, its age rising with the clock */
static void lifetime(void) {
    sh4der_fxworld_t w;
    sh4der_emit_t e;
    sh4der_fx_field_t f;
    sh4der_fx_iter_t it;
    sh4der_fx_particle_t p;
    uint32_t h = 0u;
    float last = -1.0f;
    unsigned frame, seen = 0, bad = 0;

    fxh_world(&w);
    sh4der_fx_wind(&w, 0.0f, -1.0f, 0.0f, 1.5f, 8.0f);
    sh4der_emit_init(&e, 4);
    sh4der_fx_camera(&w, 0.0f, 9.0f, 0.0f, 0.0f, -1.5f, 2.6f, 640, 480);
    for (frame = 0; frame < 30u; frame++) {
        int found = 0;

        sh4der_fx_step(&w, 1.0f / 60.0f);
        f = sh4der_emit_field(&e, &w, 1.0f);
        sh4der_fx_contact_begin(&it, &w, &f, SH4DER_SPLASH_REACH);
        while (sh4der_fx_contact_next(&it, SH4DER_SPLASH_LIFE, &p)) {
            if (!h && p.contact < 0.01f) h = p.hash;
            if (p.hash == h) { found = 1; break; }
        }
        if (!h) continue;
        if (found) {
            if (last >= 0.0f && !near_(p.contact - last, 1.0f / 60.0f, 1e-3f)) bad++;
            last = p.contact;
            seen++;
        } else if (last >= 0.0f) break;
    }
    printf("splash_test: one splash followed: %u frames (life %.2f s), %u steps wrong\n", seen, (double)SH4DER_SPLASH_LIFE, bad);
    FXH_CHECK(h && bad == 0u && seen >= 11u && seen <= 13u, "a splash lives its life (%u frames)", seen);
}

static void atlas(void) {
    static uint16_t t[SH4DER_SPLASH_ATLAS_SIDE * SH4DER_SPLASH_ATLAS_SIDE];
    const unsigned n = (unsigned)SH4DER_SPLASH_ATLAS_SIDE, h = n / 2u;
    unsigned i, sum[4] = { 0, 0, 0, 0 }, white = 1;

    sh4der_splash_atlas_texels(t);
    for (i = 0; i < n * n; i++) {
        const unsigned cell = ((i % n) >= h ? 1u : 0u) + ((i / n) >= h ? 2u : 0u);

        sum[cell] += t[i] >> 12;
        if ((t[i] & 0x0FFFu) != 0x0FFFu) white = 0;
    }
    FXH_CHECK(white, "every texel is white");
    FXH_CHECK(sum[0] > 200u && sum[1] > 200u && sum[2] > 200u && sum[3] > 1000u, "every cell has a shape (%u %u %u %u)", sum[0], sum[1], sum[2], sum[3]);
    FXH_CHECK((t[(h + h / 2u) * n + h / 2u] >> 12) == 0u, "the ring is clear at its middle");
    FXH_CHECK((t[(h + h / 2u) * n + h + h / 2u] >> 12) == 15u && (t[(n - 1u) * n + n - 1u] >> 12) == 0u, "the blot: full at its middle, clear at its corner");
    FXH_CHECK((t[(h - 1u) * n + h / 2u] >> 12) > 0u && (t[0] >> 12) == 0u, "a crown stands on its cell's foot, clear at its top corner");
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    contacts_match();
    contact_rate();
    extras();
    extras_wrap();
    sends();
    lifetime();
    atlas();
    if (fxh_fails) { printf("splash_test: %d FAILED\n", fxh_fails); return 1; }
    printf("splash_test: ok\n");
    return 0;
}
