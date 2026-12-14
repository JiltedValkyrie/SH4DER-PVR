/* SH4DER-PVR: emit, the draw of the effect emitters

   sh4der_emit.c
   Wiki page: wiki/effects/emit.md
   Maturity: wiki/features.md
   The effect: rain, snow, ash, falling sparks or rising embers round the player, drifting with the wind.
   Developed for: the weather emitters and any other world-filling particles.
   Use it for: a field of small falling or rising particles over the volumes of sh4der_fxbase.h.

   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
*/

/* The particle maths, the field and the textures are in the headers (host tested). This file
   builds each particle's vertices and hands them, behind one header, to the emitter's send hook:
   that part is plain C and builds on a host, where a test counts what is sent. The Dreamcast part
   makes the textures, compiles the headers and points the hook at the store-queue senders
   (sh4der_sqsend.h). Nothing here opens or closes a list or a scene, waits for the PVR, or loads
   XMTRX. */

#include "sh4der_emit.h"

#define EMIT_CMD_VERTEX     0xE0000000u   /* the tile accelerator's vertex command */
#define EMIT_CMD_VERTEX_EOL 0xF0000000u   /* and the last vertex of a strip */

/* one record out through the hook, counted */
static void emit_send_(sh4der_emit_t *e, const void *data, uint32_t bytes) {
    e->send(e->user, data, bytes);
    e->bytes += bytes;
}

/* a view-space point onto the screen, with the world's depth key */
static void emit_project_(const sh4der_fxworld_t *w, float vx, float vy, float vz, sh4der_emit_rec_t *r) {
    const float iz = shz_invf(vz);

    r->x = sh4der_fma_(vx * iz, w->focal_px, w->cx);
    r->y = sh4der_fma_(vy * iz, -w->focal_px, w->cy);
    r->z = sh4der_fma_(w->z_scale, iz, w->z_base);
    r->oargb = 0u;
}

static int emit_tri_ok_(const sh4der_emit_rec_t *a, const sh4der_emit_rec_t *b, const sh4der_emit_rec_t *c) {
    return sh4der_tri_area_px_ok(a->x, a->y, b->x, b->y, c->x, c->y, SH4DER_GUARD_MIN_AREA2_PX);
}

/* the frame's lean (sh4der_emit_lean) and its scatter */
typedef struct emit_lean_ {
    float l[3];                /* horizontal travel a metre of fall */
    float ux, uz;              /* the wind's unit */
    float jit;                 /* the scatter at this gust, radians (small: its tangent) */
    float cap2;                /* the square of the largest lean's tangent */
} emit_lean_t;

/* the streak's tail: length metres of fall back from the head, along its lean */
static void emit_tail_(const sh4der_emit_t *e, const sh4der_fx_particle_t *p, const emit_lean_t *ln, float tail[3]) {
    const float s = ln->jit * (2.0f * (float)(p->hash >> 24 & 0x0Fu) * (1.0f / 15.0f) - 1.0f);
    float lx = sh4der_fma_(s, ln->ux, ln->l[0]), lz = sh4der_fma_(s, ln->uz, ln->l[2]);
    const float l2 = sh4der_len2_(lx, lz);
    const float up = p->vel[1] > 0.0f ? 1.0f : -1.0f;

    if (l2 > ln->cap2) {
        const float k = sh4der_sqrt_(ln->cap2) * shz_inv_sqrtf(l2);

        lx *= k; lz *= k;
    }
    tail[0] = sh4der_fma_(-e->length, lx, p->p[0]);
    tail[1] = sh4der_fma_(-e->length, up, p->p[1]);
    tail[2] = sh4der_fma_(-e->length, lz, p->p[2]);
}

/* TRI streak: tail at alpha 0, the head as two vertices across the screen line. 3 vertices, or 0. */
static unsigned emit_streak_tri_(const sh4der_emit_t *e, const sh4der_fxworld_t *w, const sh4der_fx_particle_t *p,
                                 const emit_lean_t *lean, sh4der_emit_rec_t q[4]) {
    float tail[3], hv[3], tv[3], dx, dy, len2, nx, ny, hw, k;
    const float wpx = shz_fmaxf(e->width, SH4DER_EMIT_MIN_PX);

    emit_tail_(e, p, lean, tail);
    sh4der_fx_to_view(w, p->p, hv);
    sh4der_fx_to_view(w, tail, tv);
    if (tv[2] < SH4DER_FX_NEAR || hv[2] < SH4DER_FX_NEAR) return 0u;
    emit_project_(w, tv[0], tv[1], tv[2], &q[0]);
    emit_project_(w, hv[0], hv[1], hv[2], &q[1]);
    q[2] = q[1];
    dx = q[1].x - q[0].x; dy = q[1].y - q[0].y;
    len2 = sh4der_len2_(dx, dy);
    if (len2 > 1.0e-8f) {
        const float il = shz_invf(sh4der_sqrt_(len2));

        nx = -dy * il; ny = dx * il;
    } else { nx = 1.0f; ny = 0.0f; }
    hw = 0.5f * wpx;
    q[1].x = sh4der_fma_(nx, hw, q[1].x); q[1].y = sh4der_fma_(ny, hw, q[1].y);
    q[2].x = sh4der_fma_(nx, -hw, q[2].x); q[2].y = sh4der_fma_(ny, -hw, q[2].y);
    if (!emit_tri_ok_(&q[0], &q[1], &q[2])) return 0u;
    k = p->alpha * shz_fminf(sh4der_div_(e->width, SH4DER_EMIT_MIN_PX), 1.0f);
    q[0].argb = sh4der_emit_argb(e, 0.0f);
    q[1].argb = q[2].argb = sh4der_emit_argb(e, k);
    q[0].u = 0.0f; q[0].v = 0.5f; q[1].u = q[2].u = 1.0f; q[1].v = 0.0f; q[2].v = 1.0f;
    return 3u;
}

/* QUAD streak through sh4der_spark_quad: the texture gives the taper. 4 vertices, or 0. */
static unsigned emit_streak_quad_(const sh4der_emit_t *e, const sh4der_fxworld_t *w, const sh4der_fx_particle_t *p,
                                  const emit_lean_t *lean, const sh4der_spark_view_t *sv, sh4der_emit_rec_t q[4]) {
    sh4der_spark_t s;
    sh4der_spark_vtx_t c[4];
    uint32_t argb;
    unsigned k;

    s.p[0] = p->p[0]; s.p[1] = p->p[1]; s.p[2] = p->p[2];
    emit_tail_(e, p, lean, s.q);
    s.v[0] = s.v[1] = s.v[2] = 0.0f;
    s.width = 0.0f;                                     /* the view's least width gives every pixel of it */
    s.argb = 0xFFFFFFFFu;
    s.age_ms = 0u; s.life_ms = 1u;
    s.shape = SH4DER_SPARK_STREAK; s.cell = 0u; s.flags = 0u; s.pad_ = 0u;
    if (!sh4der_spark_quad(&s, sv, c)) return 0u;
    argb = sh4der_emit_argb(e, p->alpha * shz_fminf(sh4der_div_(e->width, SH4DER_EMIT_MIN_PX), 1.0f));
    for (k = 0; k < 4u; k++) {
        emit_project_(w, c[k].x, c[k].y, c[k].z, &q[k]);
        q[k].u = c[k].u; q[k].v = c[k].v;
        q[k].argb = argb;
    }
    if (!emit_tri_ok_(&q[0], &q[1], &q[2]) || !emit_tri_ok_(&q[1], &q[2], &q[3])) return 0u;
    return 4u;
}

/* a speck as a square facing the camera through sh4der_motes_quad: its side on screen and the light it keeps.
   4 vertices, or 0. *k_out gets the alpha share (under the least side the same light in fewer pixels). */
static unsigned emit_speck_(const sh4der_emit_t *e, const sh4der_fxworld_t *w, const sh4der_fx_particle_t *p,
                            sh4der_emit_rec_t q[4], float *k_out) {
    sh4der_motes_draw_t d;
    sh4der_spark_vtx_t c[4];
    float side, k = 1.0f;
    unsigned i;

    sh4der_fx_to_view(w, p->p, d.c);
    side = e->size * w->focal_px * shz_invf(d.c[2]);
    if (side < SH4DER_EMIT_MIN_PX) { const float r = side * (1.0f / SH4DER_EMIT_MIN_PX); k = r * r; side = SH4DER_EMIT_MIN_PX; }
    if (side > SH4DER_EMIT_SPECK_MAX_PX) side = SH4DER_EMIT_SPECK_MAX_PX;
    d.half = 0.5f * side * d.c[2] * shz_invf(w->focal_px);
    d.score = 0.0f; d.argb = 0u; d.flat = 0u; d.pad_ = 0u;
    if (!sh4der_motes_quad(&d, c)) return 0u;
    for (i = 0; i < 4u; i++) {
        emit_project_(w, c[i].x, c[i].y, c[i].z, &q[i]);
        q[i].u = c[i].u; q[i].v = c[i].v;
    }
    if (!emit_tri_ok_(&q[0], &q[1], &q[2]) || !emit_tri_ok_(&q[1], &q[2], &q[3])) return 0u;
    *k_out = k;
    return 4u;
}

/* sends one particle's n vertices, the header first when none was sent yet */
static void emit_out_(sh4der_emit_t *e, const uint32_t hdr[8], int *hdr_sent, sh4der_emit_rec_t *q, unsigned n) {
    unsigned k;

    if (!*hdr_sent) { emit_send_(e, hdr, 32u); *hdr_sent = 1; }
    for (k = 0; k < n; k++) {
        q[k].flags = k + 1u == n ? EMIT_CMD_VERTEX_EOL : EMIT_CMD_VERTEX;
        emit_send_(e, &q[k], (uint32_t)sizeof(q[k]));
    }
    e->verts += n;
    e->drawn++;
}

unsigned sh4der_emit_draw(sh4der_emit_t *emit, sh4der_fxworld_t *world, int mode, float weight) {
    sh4der_fx_iter_t it;
    sh4der_fx_particle_t p;
    sh4der_fx_field_t f;
    sh4der_spark_view_t sv;
    emit_lean_t lean;
    unsigned hi;
    int hdr_sent = 0;

    if (!emit) return 0u;
    emit->drawn = emit->verts = emit->bytes = 0u;
    if (!world || !emit->send || (mode != SH4DER_EMIT_TRI && mode != SH4DER_EMIT_QUAD)) return 0u;
    if (mode == SH4DER_EMIT_TRI) hi = emit->blend == SH4DER_EMIT_ADD ? SH4DER_EMIT_HDR_TRI_ADD : SH4DER_EMIT_HDR_TRI_BLEND;
    else if (emit->shape == SH4DER_EMIT_STREAK) hi = emit->blend == SH4DER_EMIT_ADD ? SH4DER_EMIT_HDR_STREAK_ADD : SH4DER_EMIT_HDR_STREAK_BLEND;
    else hi = emit->blend == SH4DER_EMIT_ADD ? SH4DER_EMIT_HDR_DOT_ADD : SH4DER_EMIT_HDR_DOT_BLEND;
    if (!sh4der_poly_hdr_ok(emit->hdr[hi])) return 0u;
    f = sh4der_emit_field(emit, world, weight);
    if (!sh4der_fx_field_begin(&it, world, &f)) return 0u;
    sh4der_fx_spark_view(world, shz_fmaxf(emit->width, SH4DER_EMIT_MIN_PX), &sv);
    lean.l[0] = lean.l[1] = lean.l[2] = lean.ux = lean.uz = lean.jit = lean.cap2 = 0.0f;
    if (emit->shape == SH4DER_EMIT_STREAK) {
        const shz_sincos_t sc = shz_sincosf_deg(SH4DER_FX_SLANT_MAX);
        const float cap = sh4der_div_(sc.sin, sc.cos);

        sh4der_emit_lean(emit, world, lean.l);
        lean.ux = world->ux; lean.uz = world->uz;
        lean.jit = SH4DER_EMIT_LEAN_JIT * (SHZ_F_PI / 180.0f) * sh4der_fx_gust_lead(world);
        lean.cap2 = cap * cap;
    }
    while (emit->drawn < (unsigned)SH4DER_EMIT_MAX_DRAW && sh4der_fx_field_next(&it, &p)) {
        /* Static and 32-byte aligned: the store queues read these records, and they need that. */
        static sh4der_emit_rec_t q[4] __attribute__((aligned(32)));
        unsigned n;

        if (emit->shape == SH4DER_EMIT_STREAK)
            n = mode == SH4DER_EMIT_TRI ? emit_streak_tri_(emit, world, &p, &lean, q) : emit_streak_quad_(emit, world, &p, &lean, &sv, q);
        else {
            float k = 1.0f;

            n = emit_speck_(emit, world, &p, q, &k);
            if (n) q[0].argb = q[1].argb = q[2].argb = q[3].argb = sh4der_emit_argb(emit, p.alpha * k);
        }
        if (n) emit_out_(emit, emit->hdr[hi], &hdr_sent, q, n);
    }
    return emit->drawn;
}

unsigned sh4der_emit_draw_dots(sh4der_emit_t *emit, sh4der_fxworld_t *world, float weight) {
    sh4der_fx_iter_t it;
    sh4der_fx_particle_t p;
    sh4der_fx_field_t f;
    uint32_t argb;
    int hdr_sent = 0;

    if (!emit) return 0u;
    emit->drawn = emit->verts = emit->bytes = 0u;
    if (!world || !emit->send || !sh4der_poly_hdr_ok(emit->hdr[SH4DER_EMIT_HDR_PT])) return 0u;
    f = sh4der_emit_field(emit, world, weight);
    if (!sh4der_fx_field_begin(&it, world, &f)) return 0u;
    argb = sh4der_emit_argb(emit, 1.0f) | 0xFF000000u;   /* punch-through: the mask decides, the vertex is opaque */
    while (emit->drawn < (unsigned)SH4DER_EMIT_DOTS_MAX && sh4der_fx_field_next(&it, &p)) {
        /* Static and 32-byte aligned: the store queues read these records, and they need that. */
        static sh4der_emit_rec_t q[4] __attribute__((aligned(32)));
        float k = 1.0f;
        unsigned n;

        /* a dot is all or nothing: a fading one is drawn when its alpha passes a threshold from its own hash */
        if (p.alpha * 256.0f <= (float)((p.hash >> 12) & 0xFFu)) continue;
        n = emit_speck_(emit, world, &p, q, &k);
        if (!n) continue;
        q[0].argb = q[1].argb = q[2].argb = q[3].argb = argb;
        emit_out_(emit, emit->hdr[SH4DER_EMIT_HDR_PT], &hdr_sent, q, n);
    }
    return emit->drawn;
}

#ifdef _arch_dreamcast

#include <kos.h>
#include "sh4der_pvrx.h"
#include "sh4der_sqsend.h"

static void emit_pvr_send_(void *user, const void *data, uint32_t bytes) {
    (void)user;
    sh4der_sqsend_bytes_run(data, bytes);
}

/* a 16-bit texture, row by row (not twiddled), into new video memory by PVR DMA; src is 32-byte
   aligned and w x h x 2 a multiple of 32. 0 when video memory is short or the copy is refused */
static void *emit_tex_(const uint16_t *src, int w, int h) {
    const size_t bytes = (size_t)w * (size_t)h * 2u;
    pvr_ptr_t t = pvr_mem_malloc(bytes);

    if (t && sh4der_pvrx_txr_upload(t, src, (uint32_t)bytes) != 0) {
        pvr_mem_free(t);
        t = NULL;
    }
    return (void *)t;
}

static void emit_hdr_col_(uint32_t out[8], int add) {
    pvr_poly_cxt_t c;

    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = add ? PVR_BLEND_ONE : PVR_BLEND_INVSRCALPHA;
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;       /* hidden behind the world */
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.shading = PVR_SHADE_GOURAUD;              /* the streak's tail fades to 0 */
    pvr_poly_compile((pvr_poly_hdr_t *)(void *)out, &c);
}

static void emit_hdr_txr_(uint32_t out[8], int list, void *tex, int w, int h, int fmt, int filter, int add) {
    pvr_poly_cxt_t c;

    pvr_poly_cxt_txr(&c, list, fmt, w, h, (pvr_ptr_t)tex, filter);
    if (list == PVR_LIST_TR_POLY) {
        c.blend.src = PVR_BLEND_SRCALPHA;
        c.blend.dst = add ? PVR_BLEND_ONE : PVR_BLEND_INVSRCALPHA;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
    }
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    c.gen.culling = PVR_CULLING_NONE;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;           /* texture x vertex colour, alpha too */
    c.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile((pvr_poly_hdr_t *)(void *)out, &c);
}

int sh4der_emit_setup(sh4der_emit_t *emit) {
    uint16_t streak[SH4DER_EMIT_STREAK_LEN * SH4DER_EMIT_STREAK_ACROSS] __attribute__((aligned(32)));
    uint16_t dot[SH4DER_EMIT_DOT_SIDE * SH4DER_EMIT_DOT_SIDE] __attribute__((aligned(32)));
    uint16_t mask[SH4DER_MOTES_MASK_SIDE * SH4DER_MOTES_MASK_SIDE] __attribute__((aligned(32)));
    const int fmt = PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED;
    unsigned i, k;

    if (!emit) return 0;
    sh4der_emit_free(emit);
    for (i = 0; i < (unsigned)SH4DER_EMIT_HDRS; i++) for (k = 0; k < 8u; k++) emit->hdr[i][k] = 0u;
    emit_hdr_col_(emit->hdr[SH4DER_EMIT_HDR_TRI_BLEND], 0);
    emit_hdr_col_(emit->hdr[SH4DER_EMIT_HDR_TRI_ADD], 1);
    sh4der_emit_streak_texels(streak);
    sh4der_emit_dot_texels(dot);
    sh4der_motes_mask_make(mask);
    emit->tex_streak = emit_tex_(streak, SH4DER_EMIT_STREAK_LEN, SH4DER_EMIT_STREAK_ACROSS);
    emit->tex_dot = emit_tex_(dot, SH4DER_EMIT_DOT_SIDE, SH4DER_EMIT_DOT_SIDE);
    emit->tex_mask = emit_tex_(mask, SH4DER_MOTES_MASK_SIDE, SH4DER_MOTES_MASK_SIDE);
    if (emit->tex_streak) {
        emit_hdr_txr_(emit->hdr[SH4DER_EMIT_HDR_STREAK_BLEND], PVR_LIST_TR_POLY, emit->tex_streak, SH4DER_EMIT_STREAK_LEN, SH4DER_EMIT_STREAK_ACROSS, fmt, PVR_FILTER_BILINEAR, 0);
        emit_hdr_txr_(emit->hdr[SH4DER_EMIT_HDR_STREAK_ADD], PVR_LIST_TR_POLY, emit->tex_streak, SH4DER_EMIT_STREAK_LEN, SH4DER_EMIT_STREAK_ACROSS, fmt, PVR_FILTER_BILINEAR, 1);
    }
    if (emit->tex_dot) {
        emit_hdr_txr_(emit->hdr[SH4DER_EMIT_HDR_DOT_BLEND], PVR_LIST_TR_POLY, emit->tex_dot, SH4DER_EMIT_DOT_SIDE, SH4DER_EMIT_DOT_SIDE, fmt, PVR_FILTER_BILINEAR, 0);
        emit_hdr_txr_(emit->hdr[SH4DER_EMIT_HDR_DOT_ADD], PVR_LIST_TR_POLY, emit->tex_dot, SH4DER_EMIT_DOT_SIDE, SH4DER_EMIT_DOT_SIDE, fmt, PVR_FILTER_BILINEAR, 1);
    }
    if (emit->tex_mask)
        emit_hdr_txr_(emit->hdr[SH4DER_EMIT_HDR_PT], PVR_LIST_PT_POLY, emit->tex_mask, SH4DER_MOTES_MASK_SIDE, SH4DER_MOTES_MASK_SIDE,
                      PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED, PVR_FILTER_NONE, 0);
    sh4der_emit_sink(emit, emit_pvr_send_, 0);
    return emit->tex_streak && emit->tex_dot && emit->tex_mask;
}

void sh4der_emit_free(sh4der_emit_t *emit) {
    unsigned i, k;

    if (!emit) return;
    if (emit->tex_streak) pvr_mem_free((pvr_ptr_t)emit->tex_streak);
    if (emit->tex_dot) pvr_mem_free((pvr_ptr_t)emit->tex_dot);
    if (emit->tex_mask) pvr_mem_free((pvr_ptr_t)emit->tex_mask);
    emit->tex_streak = emit->tex_dot = emit->tex_mask = 0;
    for (i = 0; i < (unsigned)SH4DER_EMIT_HDRS; i++) for (k = 0; k < 8u; k++) emit->hdr[i][k] = 0u;
}

#endif /* _arch_dreamcast */
