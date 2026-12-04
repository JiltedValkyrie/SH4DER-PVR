/* SH4DER-PVR: the host harness for the effect emitter tests

   fx_harness.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   What an emitter test needs on a host, on SH4ZAM's software back end: a camera, a clock moved in fixed steps, a
   counter in place of pvr_prim (headers, vertices, bytes, strips ended), headers that pass sh4der_poly_hdr_ok without
   KallistiOS, a check that a call left XMTRX as it found it, the particles a field gives (for a test to compare sets),
   and the check that a weight of 0 sends nothing. Any emitter's test includes it after its own header. */

#ifndef FX_HARNESS_H
#define FX_HARNESS_H

#include <stdio.h>
#include <string.h>
#include <math.h>
#include "sh4der_emit.h"

static int fxh_fails;
#define FXH_CHECK(c, ...) do { if (!(c)) { fxh_fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- the send counter ---- */

typedef struct fxh_count {
    uint32_t bytes, hdrs, verts, strips;
    uint32_t bad;              /* a record that is neither a polygon header nor a vertex, or a vertex before any header */
    uint32_t open;             /* vertices of the strip not yet ended */
    uint32_t short_strips;     /* strips of under 3 vertices */
    uint32_t last_hdr0;        /* the last header's first word */
    float min_x, max_x, min_y, max_y;
} fxh_count_t;

static inline void fxh_count_reset(fxh_count_t *c) {
    memset(c, 0, sizeof(*c));
    c->min_x = c->min_y = 1.0e30f; c->max_x = c->max_y = -1.0e30f;
}

static inline void fxh_count_send(void *user, const void *data, uint32_t bytes) {
    fxh_count_t *c = (fxh_count_t *)user;
    uint32_t w0;

    memcpy(&w0, data, 4);
    c->bytes += bytes;
    if (bytes != 32u) { c->bad++; return; }
    if ((w0 >> 29) == 4u) { c->hdrs++; c->last_hdr0 = w0; if (c->open) c->bad++; return; }
    if (w0 == 0xE0000000u || w0 == 0xF0000000u) {
        sh4der_emit_rec_t r;

        memcpy(&r, data, sizeof(r));
        if (!c->hdrs) c->bad++;
        c->verts++; c->open++;
        if (r.x < c->min_x) c->min_x = r.x;
        if (r.x > c->max_x) c->max_x = r.x;
        if (r.y < c->min_y) c->min_y = r.y;
        if (r.y > c->max_y) c->max_y = r.y;
        if (w0 == 0xF0000000u) { if (c->open < 3u) c->short_strips++; c->strips++; c->open = 0u; }
        return;
    }
    c->bad++;
}

/* headers that pass sh4der_poly_hdr_ok, each its own first word (polygon header type 4) */
static inline void fxh_fake_headers(sh4der_emit_t *e) {
    unsigned i, k;

    for (i = 0; i < (unsigned)SH4DER_EMIT_HDRS; i++) {
        e->hdr[i][0] = 0x80000000u | i;
        for (k = 1; k < 8u; k++) e->hdr[i][k] = 0u;
    }
}

/* ---- world, camera, clock ---- */

/* one wet box 40 x 40 m round the origin, ground at 0, a 12 m band; the eye at (0, 1.7, 0) looking along +z */
static inline void fxh_world(sh4der_fxworld_t *w) {
    sh4der_fx_init(w, 1);
    sh4der_fx_volume(w, 0, 0.0f, 6.0f, 0.0f, 20.0f, 6.0f, 20.0f, SH4DER_FX_FEATHER, 1.0f, 0);
    sh4der_fx_camera(w, 0.0f, 1.7f, 0.0f, 0.0f, 0.0f, 1.0f, 640, 480);
}

/* fixed steps of dt until n steps were taken */
static inline void fxh_steps(sh4der_fxworld_t *w, unsigned n, float dt) {
    unsigned i;

    for (i = 0; i < n; i++) sh4der_fx_step(w, dt);
}

/* ---- XMTRX ---- */

static shz_mat4x4_t fxh_xm_;

/* loads a known matrix into XMTRX and keeps it */
static inline void fxh_xm_load(void) {
    unsigned i;

    for (i = 0; i < 16u; i++) fxh_xm_.elem[i] = (float)i * 0.25f - 1.5f;
    shz_xmtrx_load_4x4(&fxh_xm_);
}

/* 1 when XMTRX still holds what fxh_xm_load put there */
static inline int fxh_xm_same(void) {
    shz_mat4x4_t m;
    unsigned i;

    shz_xmtrx_store_4x4(&m);
    for (i = 0; i < 16u; i++) if (m.elem[i] != fxh_xm_.elem[i]) return 0;
    return 1;
}

/* ---- the field's particles ---- */

#define FXH_MAXP 4096

typedef struct fxh_set {
    unsigned n;
    sh4der_fx_particle_t p[FXH_MAXP];
} fxh_set_t;

/* every particle of a field, in the walk's order */
static inline unsigned fxh_collect(sh4der_fxworld_t *w, const sh4der_fx_field_t *f, fxh_set_t *s) {
    sh4der_fx_iter_t it;

    s->n = 0u;
    if (!sh4der_fx_field_begin(&it, w, f)) return 0u;
    while (s->n < FXH_MAXP && sh4der_fx_field_next(&it, &s->p[s->n])) s->n++;
    return s->n;
}

/* the particle of hash h in a set, or 0 */
static inline const sh4der_fx_particle_t *fxh_find(const fxh_set_t *s, uint32_t h) {
    unsigned i;

    for (i = 0; i < s->n; i++) if (s->p[i].hash == h) return &s->p[i];
    return 0;
}

/* 1 when a weight of 0 sends nothing, in this mode */
static inline int fxh_weight0(sh4der_emit_t *e, sh4der_fxworld_t *w, int mode) {
    fxh_count_t c;

    fxh_count_reset(&c);
    sh4der_emit_sink(e, fxh_count_send, &c);
    return sh4der_emit_draw(e, w, mode, 0.0f) == 0u && c.bytes == 0u && sh4der_emit_draw_dots(e, w, 0.0f) == 0u && c.bytes == 0u;
}

#endif /* FX_HARNESS_H */
