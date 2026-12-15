/* SH4DER-PVR: impact test

   test/impact_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of include/sh4der_impact.h and sh4der_impact_rocket.h: reset empties every slot; spawn refuses a bad kind or a
   point that is not a number, raises a point under the ground to y 0 and gives each event its own seed; a full ring takes the
   oldest slot first, each kind its own ring; step ages every event, ignores a bad dt and empties an event past its kind's
   life; the byte lerp's ends are exact; a particle is the same for the same event, layer and index, is its birth size and
   colour at age 0, eases out, holds its alpha, cools its colour over its colour time, is not drawn past its life, and a
   landed ground particle is not drawn; the quad walk gives each pass's quads in view space with every corner in front of the
   near plane and a finite UV and colour, takes rockets first and bullets newest first, never sends more than the frame
   budget (SH4DER_IMPACT_PARTICLES, _MARKS, _GLOWS), applies the 160 pixel cap and the hole core's show size, and sends
   nothing for an impact behind the eye, a bad view or an empty set; the shake of the live impacts is the sum of
   sh4der_shake_at over them; the sheet's texels are the alpha the formulas give, with its empty border.
   The KallistiOS draw (src/sh4der_impact.c) is Dreamcast only and is not run here.
*/

#include <stdio.h>
#include <string.h>
#include "../include/sh4der_impact.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR_(a, b, e) (sh4der_abs_((a) - (b)) <= (e))

static sh4der_spark_view_t view_default(void) {
    sh4der_spark_view_t v;

    memset(&v, 0, sizeof v);
    v.right[0] = 1.0f; v.up[1] = 1.0f; v.fwd[2] = 1.0f;          /* the eye at (0, 1.5, 0), looking down +z */
    v.eye[1] = 1.5f;
    v.near_z = 0.1f; v.focal_px = 377.4f; v.min_px = SH4DER_SPARK_MIN_PX; v.inset = 0.0f;
    v.cols = 2; v.rows = 2;
    return v;
}

/* the checks every quad passes */
static void check_quad(const sh4der_spark_vtx_t q[4], const sh4der_spark_view_t *vw) {
    unsigned k;

    for (k = 0; k < 4; k++) {
        CHECK(sh4der_finite_(q[k].x) && sh4der_finite_(q[k].y) && sh4der_finite_(q[k].z));
        CHECK(q[k].z >= vw->near_z - 1e-5f);
        CHECK(sh4der_finite_(q[k].u) && sh4der_finite_(q[k].v) && q[k].u >= 0.0f && q[k].u <= 1.0f && q[k].v >= 0.0f && q[k].v <= 1.0f);
    }
}

/* the draw's four passes, in its order: the marks, the blended particles, the added ones, then the punch-through ones.
   Counts a pass in n[]; fills `first` with the first quad of each pass that had one. */
typedef struct { unsigned n[4]; sh4der_spark_vtx_t first[4][4]; } walk_t;

static unsigned walk_all(const sh4der_impact_t *im, const sh4der_spark_view_t *vw, sh4der_impact_budget_t *bud, walk_t *w) {
    static const uint32_t blend[4] = { SH4DER_IMPACT_BLEND, SH4DER_IMPACT_BLEND, SH4DER_IMPACT_ADD, SH4DER_IMPACT_PUNCH };
    static const uint32_t flat[4]  = { 1u, 0u, 2u, 0u };
    unsigned total = 0, pass;

    memset(w, 0, sizeof *w);
    for (pass = 0; pass < 4; pass++) {
        sh4der_impact_iter_t it;
        sh4der_spark_vtx_t q[4];

        memset(&it, 0, sizeof it);
        it.blend = blend[pass]; it.flat = flat[pass];
        while (sh4der_impact_next(im, vw, bud, &it, q)) {
            check_quad(q, vw);
            if (!w->n[pass]) memcpy(w->first[pass], q, sizeof q);
            w->n[pass]++;
            total++;
            CHECK(total < 4096u);                       /* a walk that never ends fails here */
            if (total >= 4096u) return total;
        }
    }
    return total;
}

static unsigned count(const sh4der_impact_t *im, const sh4der_spark_view_t *vw) {
    sh4der_impact_budget_t b;
    walk_t w;

    sh4der_impact_budget_init(&b, im);
    return walk_all(im, vw, &b, &w);
}

static void reset_and_spawn(void) {
    sh4der_impact_t im;
    unsigned i;

    memset(&im, 0x5a, sizeof im);
    sh4der_impact_reset(&im);
    for (i = 0; i < SH4DER_IMPACT_BULLETS; i++) CHECK(im.bullet[i].age < 0.0f && im.bullet[i].kind == SH4DER_IMPACT_BULLET);
    for (i = 0; i < SH4DER_IMPACT_ROCKETS; i++) CHECK(im.rocket[i].age < 0.0f && im.rocket[i].kind == SH4DER_IMPACT_ROCKET);
    CHECK(im.next_bullet == 0u && im.next_rocket == 0u && im.seed == 0u && im.refused == 0u);

    CHECK(!sh4der_impact_spawn(&im, 7u, 0.0f, 0.0f, 0.0f) && im.refused == 1u);
    CHECK(!sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, NAN, 0.0f, 0.0f) && im.refused == 2u);
    CHECK(!sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, 0.0f, INFINITY, 0.0f) && im.refused == 3u);
    CHECK(!sh4der_impact_spawn(&im, SH4DER_IMPACT_ROCKET, 0.0f, 0.0f, -INFINITY) && im.refused == 4u);
    CHECK(im.next_bullet == 0u && im.next_rocket == 0u && im.seed == 0u);      /* a refused spawn changes no slot */

    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, 1.0f, -3.0f, 2.0f));
    CHECK(im.bullet[0].p[0] == 1.0f && im.bullet[0].p[1] == 0.0f && im.bullet[0].p[2] == 2.0f);    /* raised to the ground */
    CHECK(im.bullet[0].age == 0.0f && im.bullet[0].kind == SH4DER_IMPACT_BULLET);
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_ROCKET, 4.0f, 0.5f, 6.0f));
    CHECK(im.rocket[0].p[1] == 0.5f && im.rocket[0].kind == SH4DER_IMPACT_ROCKET);
    CHECK(im.bullet[0].seed != im.rocket[0].seed);                                                  /* each its own seed */
    CHECK(im.bullet[1].age < 0.0f && im.rocket[1].age < 0.0f);
}

static void recycle_oldest(void) {
    sh4der_impact_t im;
    unsigned i;

    sh4der_impact_reset(&im);
    for (i = 0; i < SH4DER_IMPACT_BULLETS + 5u; i++) {
        CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, (float)i, 0.0f, 1.0f));
        sh4der_impact_step(&im, 0.001f);                                         /* older slots are older */
    }
    for (i = 0; i < 5u; i++) CHECK(im.bullet[i].p[0] == (float)(SH4DER_IMPACT_BULLETS + i));   /* the five oldest were replaced */
    for (i = 5u; i < SH4DER_IMPACT_BULLETS; i++) CHECK(im.bullet[i].p[0] == (float)i);
    CHECK(im.next_bullet == 5u);
    for (i = 0; i < SH4DER_IMPACT_BULLETS; i++) CHECK(im.bullet[i].age >= 0.0f);
    CHECK(im.bullet[4].age < im.bullet[5].age);                                   /* the newest is younger than the oldest left */

    for (i = 0; i < SH4DER_IMPACT_ROCKETS + 1u; i++) CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_ROCKET, (float)i, 0.0f, 1.0f));
    CHECK(im.rocket[0].p[0] == (float)SH4DER_IMPACT_ROCKETS && im.rocket[1].p[0] == 1.0f);
    CHECK(im.next_rocket == 1u);
    CHECK(im.next_bullet == 5u);                                                  /* the kinds' rings are apart: a rocket never takes a hole's slot */
}

static void stepping(void) {
    sh4der_impact_t im;
    const float lb = sh4der_impact_life(SH4DER_IMPACT_BULLET), lr = sh4der_impact_life(SH4DER_IMPACT_ROCKET);
    float t;
    unsigned n;

    CHECK(NEAR_(lb, 4.0f, 1e-3f) && NEAR_(lr, 10.0f, 1e-3f));                    /* the hole and the scorch outlast their puffs */
    sh4der_impact_reset(&im);
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, 0.0f, 0.0f, 5.0f));
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_ROCKET, 0.0f, 0.0f, 5.0f));

    sh4der_impact_step(&im, NAN);      sh4der_impact_step(&im, -1.0f);
    sh4der_impact_step(&im, 0.0f);     sh4der_impact_step(&im, INFINITY);
    CHECK(im.bullet[0].age == 0.0f && im.rocket[0].age == 0.0f);                 /* a bad dt changes nothing */
    sh4der_impact_step(&im, 0.25f);
    CHECK(im.bullet[0].age == 0.25f && im.rocket[0].age == 0.25f);
    CHECK(im.bullet[1].age < 0.0f);                                              /* an empty slot stays empty */

    for (t = 0.25f, n = 0; im.bullet[0].age >= 0.0f && n < 100000u; n++) { sh4der_impact_step(&im, 1.0f / 60.0f); t += 1.0f / 60.0f; }
    CHECK(im.bullet[0].age < 0.0f && t >= lb && t < lb + 0.05f);                 /* it lasts its life, no longer */
    for (n = 0; im.rocket[0].age >= 0.0f && n < 100000u; n++) { sh4der_impact_step(&im, 1.0f / 60.0f); t += 1.0f / 60.0f; }
    CHECK(im.rocket[0].age < 0.0f && t >= lr && t < lr + 0.05f);
}

static void tables(void) {
    unsigned bl, rl, i, bq = 0, rq = 0;
    const sh4der_impact_layer_t *bs = sh4der_impact_layers(SH4DER_IMPACT_BULLET, &bl), *rs = sh4der_impact_layers(SH4DER_IMPACT_ROCKET, &rl);

    CHECK(bl == SH4DER_IMPACT_BULLET_LAYERS && rl == SH4DER_IMPACT_ROCKET_LAYERS);
    for (i = 0; i < bl; i++) { CHECK(bs[i].cell <= SH4DER_IMPACT_RING && bs[i].blend <= SH4DER_IMPACT_PUNCH); bq += bs[i].n; }
    for (i = 0; i < rl; i++) { CHECK(rs[i].cell <= SH4DER_IMPACT_RING && rs[i].blend <= SH4DER_IMPACT_PUNCH); rq += rs[i].n; }
    CHECK(rq == SH4DER_IMPACT_ROCKET_QUADS);
    CHECK(SH4DER_IMPACT_QUADS_MAX == SH4DER_IMPACT_PARTICLES + SH4DER_IMPACT_MARKS + SH4DER_IMPACT_GLOWS && SH4DER_IMPACT_QUADS_MAX == 115u);
    CHECK(bq == 8u);                                                              /* 2 dust, 4 sparks, a hole and its core */
}

static void lerp_and_part(void) {
    unsigned nl, l, i;
    const sh4der_impact_layer_t *ls = sh4der_impact_layers(SH4DER_IMPACT_ROCKET, &nl);
    sh4der_impact_event_t e, e2;
    sh4der_impact_part_t a, b;

    CHECK(sh4der_impact_lerp8_(0x10u, 0xF0u, 0.0f) == 0x10u && sh4der_impact_lerp8_(0x10u, 0xF0u, -3.0f) == 0x10u);
    CHECK(sh4der_impact_lerp8_(0x10u, 0xF0u, 1.0f) == 0xF0u && sh4der_impact_lerp8_(0x10u, 0xF0u, 9.0f) == 0xF0u);
    CHECK(NEAR_((float)sh4der_impact_lerp8_(0x10u, 0xF0u, 0.5f), 0x80, 1.0f));

    memset(&e, 0, sizeof e);
    e.p[0] = 2.0f; e.p[1] = 0.0f; e.p[2] = 8.0f; e.seed = 7919u; e.kind = SH4DER_IMPACT_ROCKET; e.age = 0.0f;
    e2 = e; e2.seed = 15838u;
    for (l = 0; l < nl; l++)
        for (i = 0; i < ls[l].n; i++) {
            /* at age 0 every particle is born: its size and colour are the birth ones, and it is at its lift */
            CHECK(sh4der_impact_part(&ls[l], l, &e, i, &a));
            CHECK(a.half == ls[l].half0 && a.argb == ls[l].argb0);
            CHECK(sh4der_finite_(a.p[0]) && sh4der_finite_(a.p[1]) && sh4der_finite_(a.p[2]) && sh4der_finite_(a.spin));
            CHECK(a.p[1] == ls[l].lift);
            /* the same event, the same particle */
            CHECK(sh4der_impact_part(&ls[l], l, &e, i, &b) && a.p[0] == b.p[0] && a.p[1] == b.p[1] && a.p[2] == b.p[2] && a.spin == b.spin);
            /* past its life: not drawn */
            e.age = ls[l].life + (float)i * ls[l].life_step + 1e-3f;
            CHECK(!sh4der_impact_part(&ls[l], l, &e, i, &b));
            e.age = 0.0f;
        }
    {   /* the debris (layer 4): another seed another throw; up first, all landed by 3 s; the colour cooled by 0.6 s */
        const sh4der_impact_layer_t *d = &ls[4];

        CHECK(d->blend == SH4DER_IMPACT_PUNCH && d->n == 12u);
        e.age = e2.age = 0.1f;
        CHECK(sh4der_impact_part(d, 4u, &e, 0u, &a) && sh4der_impact_part(d, 4u, &e2, 0u, &b));
        CHECK(a.p[0] != b.p[0] || a.p[2] != b.p[2] || a.p[1] != b.p[1]);
        e.age = 3.0f;
        for (i = 0; i < d->n; i++) CHECK(!sh4der_impact_part(d, 4u, &e, i, &a));
        e.age = 0.05f;
        for (i = 0; i < d->n; i++) CHECK(sh4der_impact_part(d, 4u, &e, i, &a) && a.p[1] > 0.0f);
        e.age = 0.7f;                                                                /* after col_time 0.6 the RGB is the end one */
        for (i = 0; i < d->n; i++)
            if (sh4der_impact_part(d, 4u, &e, i, &a)) CHECK((a.argb & 0x00FFFFFFu) == (d->argb1 & 0x00FFFFFFu));
        e.age = 0.3f;                                                                /* half way through: between the two */
        if (sh4der_impact_part(d, 4u, &e, 0u, &a)) {
            const uint32_t r = (a.argb >> 16) & 0xFFu;
            CHECK(r < ((d->argb0 >> 16) & 0xFFu) && r > ((d->argb1 >> 16) & 0xFFu));
        }
        /* the tumble: a piece's spin changes with time */
        e.age = 0.1f; sh4der_impact_part(d, 4u, &e, 1u, &a);
        e.age = 0.3f; sh4der_impact_part(d, 4u, &e, 1u, &b);
        CHECK(a.spin != b.spin);
    }
    {   /* the fireball (layer 1) eases out: at half its life it is 3/4 of the way to its end size */
        const sh4der_impact_layer_t *f = &ls[1];

        e.age = f->life * 0.5f;
        CHECK(sh4der_impact_part(f, 1u, &e, 0u, &a) && NEAR_(a.half, f->half0 + 0.75f * (f->half1 - f->half0), 1e-4f));
    }
    {   /* the scorch (layer 5) holds its alpha for half its life, then fades */
        const sh4der_impact_layer_t *s = &ls[5];

        e.age = s->life * 0.4f;
        CHECK(sh4der_impact_part(s, 5u, &e, 0u, &a) && (a.argb >> 24) == (s->argb0 >> 24));
        e.age = s->life * 0.9f;
        CHECK(sh4der_impact_part(s, 5u, &e, 0u, &a) && (a.argb >> 24) < (s->argb0 >> 24) && (a.argb >> 24) > 0u);
    }
}

static void walking(void) {
    sh4der_impact_t im, empty;
    const sh4der_spark_view_t vw = view_default();
    sh4der_spark_view_t bad = vw;
    sh4der_impact_budget_t b, nb;
    sh4der_impact_iter_t it;
    sh4der_spark_vtx_t q[4];
    walk_t w;
    unsigned total, i;

    sh4der_impact_reset(&empty);
    CHECK(count(&empty, &vw) == 0u);
    sh4der_impact_budget_init(&b, &empty);
    CHECK(b.particles == SH4DER_IMPACT_PARTICLES && b.marks == SH4DER_IMPACT_MARKS && b.glows == SH4DER_IMPACT_GLOWS && b.punch == 0u);

    /* one bullet, 10 m ahead: 2 dust and 4 sparks (camera-facing), the hole and its core (flat) */
    sh4der_impact_reset(&im);
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, 0.0f, 0.0f, 10.0f));
    sh4der_impact_step(&im, 0.01f);
    sh4der_impact_budget_init(&b, &im);
    total = walk_all(&im, &vw, &b, &w);
    CHECK(total == 8u && w.n[0] == 2u && w.n[1] == 2u && w.n[2] == 4u && w.n[3] == 0u);
    CHECK(b.marks == SH4DER_IMPACT_MARKS - 2u && b.particles == SH4DER_IMPACT_PARTICLES - 6u && b.glows == SH4DER_IMPACT_GLOWS);

    /* far away (100 m) the core's show size (1 pixel) is not met: it is not drawn; the rest are kept by their floors */
    sh4der_impact_reset(&im);
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, 0.0f, 0.0f, 100.0f));
    sh4der_impact_step(&im, 0.01f);
    CHECK(count(&im, &vw) == 7u);

    /* a rocket, 14 m ahead: 1 + 3 + 4 camera-facing, the ring, 12 debris, the scorch and the embers; the debris is punch-through */
    sh4der_impact_reset(&im);
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_ROCKET, 3.0f, 0.0f, 14.0f));
    sh4der_impact_step(&im, 0.01f);
    sh4der_impact_budget_init(&b, &im);
    CHECK(b.punch == 12u);
    total = walk_all(&im, &vw, &b, &w);
    CHECK(total == SH4DER_IMPACT_ROCKET_QUADS);
    CHECK(w.n[0] == 1u && w.n[1] == 4u && w.n[2] == 1u + 3u + 1u + 1u && w.n[3] == 12u);   /* the scorch; the smoke; flash, fireball, ring, embers; the debris */
    CHECK(b.glows == SH4DER_IMPACT_GLOWS - 2u && b.punch == 0u);

    /* the ring's UV is in the bottom right cell (the walk of the added pass) */
    {
        unsigned rings = 0;

        sh4der_impact_budget_init(&b, &im);
        memset(&it, 0, sizeof it);
        it.blend = SH4DER_IMPACT_ADD; it.flat = 2u;
        while (sh4der_impact_next(&im, &vw, &b, &it, q)) if (q[0].u >= 0.5f && q[0].v >= 0.5f) rings++;
        CHECK(rings == 1u);
    }

    /* behind the eye: nothing at all */
    sh4der_impact_reset(&im);
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, 0.0f, 0.0f, -10.0f));
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_ROCKET, 0.0f, 0.0f, -10.0f));
    sh4der_impact_step(&im, 0.01f);
    CHECK(count(&im, &vw) == 0u);

    /* a bad view, or no budget, or no iterator: nothing, and no loop */
    sh4der_impact_reset(&im);
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, 0.0f, 0.0f, 10.0f));
    sh4der_impact_budget_init(&nb, &im);
    memset(&it, 0, sizeof it); it.blend = SH4DER_IMPACT_BLEND; it.flat = 2u;
    bad.near_z = 0.0f;
    CHECK(!sh4der_impact_next(&im, &bad, &nb, &it, q));
    bad = vw; bad.focal_px = 0.0f;
    CHECK(!sh4der_impact_next(&im, &bad, &nb, &it, q));
    CHECK(!sh4der_impact_next(&im, &vw, 0, &it, q));
    CHECK(!sh4der_impact_next(&im, &vw, &nb, 0, q));
    CHECK(!sh4der_impact_next(0, &vw, &nb, &it, q));
    CHECK(!sh4der_impact_next(&im, 0, &nb, &it, q));

    /* the order: rockets first, then bullets, each newest first */
    sh4der_impact_reset(&im);
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, 0.0f, 0.0f, 10.0f));       /* older bullet */
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, 0.0f, 0.0f, 20.0f));       /* newer bullet */
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_ROCKET, 0.0f, 0.0f, 30.0f));
    sh4der_impact_step(&im, 0.01f);
    sh4der_impact_budget_init(&b, &im);
    walk_all(&im, &vw, &b, &w);
    CHECK(w.first[0][0].z > 26.0f);                                                  /* the scorch, a rocket's, comes before the holes */
    CHECK(w.first[1][0].z > 25.0f);                                                  /* the smoke before the dust */
    memset(&it, 0, sizeof it); it.blend = SH4DER_IMPACT_BLEND; it.flat = 1u;
    sh4der_impact_budget_init(&b, &im);
    CHECK(sh4der_impact_next(&im, &vw, &b, &it, q));                                 /* the scorch */
    CHECK(sh4der_impact_next(&im, &vw, &b, &it, q));                                 /* the newer bullet's hole */
    CHECK(q[0].z > 15.0f && q[0].z < 25.0f);

    /* the caps: more impacts than slots, near and in view, never take more than the frame budget */
    sh4der_impact_reset(&im);
    for (i = 0; i < SH4DER_IMPACT_BULLETS + 12u; i++) sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, ((float)(i % 8u) - 4.0f) * 0.7f, 0.0f, 6.0f + (float)(i / 8u));
    for (i = 0; i < SH4DER_IMPACT_ROCKETS + 3u; i++) sh4der_impact_spawn(&im, SH4DER_IMPACT_ROCKET, ((float)i - 1.0f) * 3.0f, 0.0f, 12.0f);
    sh4der_impact_step(&im, 0.1f);
    sh4der_impact_budget_init(&b, &im);
    total = walk_all(&im, &vw, &b, &w);
    CHECK(total <= SH4DER_IMPACT_QUADS_MAX);
    CHECK(w.n[0] <= SH4DER_IMPACT_MARKS);
    CHECK(w.n[1] + w.n[3] + (w.n[2] > SH4DER_IMPACT_GLOWS ? w.n[2] - SH4DER_IMPACT_GLOWS : 0u) <= SH4DER_IMPACT_PARTICLES);   /* camera-facing: the kinds share one 64 */
    CHECK(total >= SH4DER_IMPACT_QUADS_MAX - SH4DER_IMPACT_GLOWS);                 /* a crowd uses the budget */
    CHECK(w.n[3] > 0u);                                                            /* the debris kept its room though it is drawn last */

    /* the pixel cap: a flash close to the eye is held to 160 pixels of half size */
    sh4der_impact_reset(&im);
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_ROCKET, 0.0f, 0.5f, 3.0f));
    sh4der_impact_step(&im, 0.1f);
    sh4der_impact_budget_init(&b, &im);
    memset(&it, 0, sizeof it); it.blend = SH4DER_IMPACT_ADD; it.flat = 0u;
    while (sh4der_impact_next(&im, &vw, &b, &it, q)) {
        unsigned k;
        /* the corners of a quad of half h turned by any angle lie within h x sqrt 2 of its centre */
        const float cx = 0.25f * (q[0].x + q[1].x + q[2].x + q[3].x), cy = 0.25f * (q[0].y + q[1].y + q[2].y + q[3].y);

        for (k = 0; k < 4; k++) {
            const float r = sh4der_sqrt_((q[k].x - cx) * (q[k].x - cx) + (q[k].y - cy) * (q[k].y - cy));

            CHECK(r * vw.focal_px / q[k].z <= SH4DER_IMPACT_MAX_PX * 1.4143f + 1.0f);
        }
    }
}

static void near_and_shake(void) {
    sh4der_impact_t im;
    sh4der_shake_params_t p;
    sh4der_shake_t out, one = { { 0.0f, 0.0f, 0.0f }, 0.0f };
    const float eye_far[3] = { 0.0f, 1.5f, -200.0f }, eye_near[3] = { 0.0f, 1.5f, 8.0f };

    sh4der_impact_reset(&im);
    CHECK(!sh4der_impact_near(&im, SH4DER_IMPACT_BULLET, 0.0f, 0.0f, 100.0f));         /* nothing live: nothing near */
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, 3.0f, 0.0f, 4.0f));
    CHECK(sh4der_impact_near(&im, SH4DER_IMPACT_BULLET, 3.0f, 4.5f, 1.0f));
    CHECK(!sh4der_impact_near(&im, SH4DER_IMPACT_BULLET, 3.0f, 6.0f, 1.0f));
    CHECK(!sh4der_impact_near(&im, SH4DER_IMPACT_ROCKET, 3.0f, 4.0f, 1.0f));           /* the kinds are apart */

    sh4der_shake_init(&p);
    sh4der_impact_reset(&im);
    sh4der_impact_shake(&im, &p, eye_near, &out);
    CHECK(out.offset[0] == 0.0f && out.offset[1] == 0.0f && out.offset[2] == 0.0f && out.roll == 0.0f);
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, 0.0f, 0.0f, 10.0f));          /* a bullet shakes nothing at the defaults */
    sh4der_impact_step(&im, 0.05f);
    sh4der_impact_shake(&im, &p, eye_near, &out);
    CHECK(out.offset[0] == 0.0f && out.offset[1] == 0.0f && out.roll == 0.0f);
    CHECK(sh4der_impact_spawn(&im, SH4DER_IMPACT_ROCKET, 0.0f, 0.0f, 10.0f));          /* a rocket 2 m away does */
    sh4der_impact_step(&im, 0.05f);
    sh4der_impact_shake(&im, &p, eye_near, &out);
    CHECK(sh4der_abs_(out.offset[0]) + sh4der_abs_(out.offset[1]) + sh4der_abs_(out.roll) > 0.0f);
    CHECK(sh4der_abs_(out.offset[0]) <= p.offset && sh4der_abs_(out.offset[1]) <= p.offset);
    /* it is the shake of the rocket event alone: the same call by hand (eye to the blast, 1.5 m up and 2 m across) */
    CHECK(sh4der_shake_at(&p, SH4DER_IMPACT_SHAKE_ROCKET, im.rocket[0].age, sh4der_sqrt_(1.5f * 1.5f + 2.0f * 2.0f), im.rocket[0].seed, &one));
    CHECK(sh4der_abs_(one.offset[0] - out.offset[0]) < 1e-6f && sh4der_abs_(one.roll - out.roll) < 1e-6f);
    /* too far to feel, and null arguments */
    sh4der_impact_shake(&im, &p, eye_far, &out);
    CHECK(out.offset[0] == 0.0f && out.offset[1] == 0.0f && out.roll == 0.0f);
    sh4der_impact_shake(&im, 0, eye_near, &out);
    CHECK(out.offset[0] == 0.0f && out.roll == 0.0f);
    /* a bad shake setting is refused by the call and adds nothing */
    p.reach = 0.0f;
    sh4der_impact_shake(&im, &p, eye_near, &out);
    CHECK(out.offset[0] == 0.0f && out.offset[1] == 0.0f && out.roll == 0.0f);
    p.reach = 40.0f;
    /* after the shake's own time it is nothing, though the scorch lives on */
    sh4der_impact_step(&im, p.time_s + 0.1f);
    sh4der_impact_shake(&im, &p, eye_near, &out);
    CHECK(out.offset[0] == 0.0f && out.offset[1] == 0.0f && out.roll == 0.0f && im.rocket[0].age >= 0.0f);
}

static void sheet(void) {
    static uint16_t tex[SH4DER_IMPACT_SHEET * SH4DER_IMPACT_SHEET];
    unsigned x, y, bad = 0, border = 0;

    sh4der_impact_sheet(tex);
    for (y = 0; y < SH4DER_IMPACT_SHEET; y++)
        for (x = 0; x < SH4DER_IMPACT_SHEET; x++) {
            const uint16_t t = tex[y * SH4DER_IMPACT_SHEET + x];
            const float a = sh4der_impact_sheet_alpha(x, y);

            if (t != sh4der_impact_sheet_texel(x, y) || (t & 0x0FFFu) != 0x0FFFu) bad++;    /* white, only the alpha nibble varies */
            if (!(a >= 0.0f && a <= 1.0f)) bad++;
            if ((x % 32u == 0u || y % 32u == 0u || x % 32u == 31u || y % 32u == 31u) && (t >> 12) != 0u) border++;
        }
    CHECK(bad == 0u && border == 0u);                                                        /* the cells' outer texel rows are empty */
    /* puff (cell 0): solid at its middle, clear at its corner */
    CHECK(sh4der_impact_sheet_alpha(15, 15) > 0.95f && sh4der_impact_sheet_alpha(2, 2) == 0.0f);
    /* spark (cell 1, top right): a bright core and arms along both axes, clear in the corners */
    CHECK(sh4der_impact_sheet_alpha(32 + 15, 15) > 0.8f && sh4der_impact_sheet_alpha(32 + 15 + 8, 15) > 0.1f && sh4der_impact_sheet_alpha(32 + 15, 15 + 8) > 0.1f);
    CHECK(sh4der_impact_sheet_alpha(32 + 4, 4) < 0.05f);
    /* blot (cell 2, bottom left): solid at its middle, clear in its corner */
    CHECK(sh4der_impact_sheet_alpha(15, 32 + 15) == 1.0f && sh4der_impact_sheet_alpha(2, 32 + 2) == 0.0f);
    /* ring (cell 3, bottom right): clear at its middle, solid on the circle of radius 13.5 */
    CHECK(sh4der_impact_sheet_alpha(32 + 15, 32 + 15) < 0.01f);
    CHECK(sh4der_impact_sheet_alpha(32 + 15 + 14, 32 + 15) > 0.5f && sh4der_impact_sheet_alpha(32 + 15 - 13, 32 + 15) > 0.5f);
    /* the cell's UV never reads the border row of its neighbour */
    {
        float u0, v0, u1, v1;
        unsigned c;

        for (c = 0; c < 4u; c++) {
            sh4der_impact_cell_uv_(c, &u0, &v0, &u1, &v1);
            CHECK(u0 > (float)(c & 1u) * 0.5f && u1 < (float)(c & 1u) * 0.5f + 0.5f && v0 > (float)(c >> 1) * 0.5f && v1 < (float)(c >> 1) * 0.5f + 0.5f);
        }
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    reset_and_spawn();
    recycle_oldest();
    stepping();
    tables();
    lerp_and_part();
    walking();
    near_and_shake();
    sheet();
    if (fails) { fprintf(stderr, "impact_test: %d FAILED\n", fails); return 1; }
    printf("impact_test: all passed\n");
    return 0;
}
