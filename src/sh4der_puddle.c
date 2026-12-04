/* SH4DER-PVR: puddle, the draw of the puddles and the rings where drops land in them

   sh4der_puddle.c
   Version and maturity: wiki/status/maturity.md
   The effect: dark wet patches on the ground that spread while it rains and dry after, rippling where drops land.
   Developed for: the weather (rain, drizzle).
   Use it for: a yard, a street or a path in the rain; a floor under a leak.

   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
*/

/* Where the puddles are, how big and whether a point is in one are in the header (host tested). This file lays each
   puddle and ring flat on the ground as a quad from the splash atlas, cuts it at the near plane, and hands it, behind
   one header, to the record's send hook: plain C that builds on a host, where a test counts what is sent. The
   Dreamcast part compiles the header over the splash record's atlas and points the hook at pvr_prim. Nothing here
   opens or closes a list or a scene, waits for the PVR, loads XMTRX or changes the wetness. */

#include "sh4der_puddle.h"

#define PUDDLE_CMD_VERTEX     0xE0000000u   /* the tile accelerator's vertex command */
#define PUDDLE_CMD_VERTEX_EOL 0xF0000000u   /* and the last vertex of a strip */
#define PUDDLE_RING_LINE      0.75f         /* the ring cell's line, a share of the cell's half side */

/* one record out through the hook, counted */
static void puddle_send_(sh4der_puddle_t *s, const void *data, uint32_t bytes) {
    s->send(s->user, data, bytes);
    s->bytes += bytes;
}

static uint32_t puddle_argb_(float r, float g, float b, float a) {
    return ((uint32_t)(sh4der_sat_(a) * 255.0f + 0.5f) << 24) | ((uint32_t)(sh4der_sat_(r) * 255.0f + 0.5f) << 16) |
           ((uint32_t)(sh4der_sat_(g) * 255.0f + 0.5f) << 8) | (uint32_t)(sh4der_sat_(b) * 255.0f + 0.5f);
}

/* a view-space point with its texture place */
typedef struct { float v[3], u, t; } puddle_pt_t;

/* the part of a convex polygon at or past the near depth; returns its corners (at most n + 1) */
static unsigned puddle_cut_(const puddle_pt_t *in, unsigned n, puddle_pt_t *out) {
    unsigned i, m = 0u;

    for (i = 0; i < n; i++) {
        const puddle_pt_t *a = &in[i], *b = &in[(i + 1u) % n];
        const int ai = a->v[2] >= SH4DER_PUDDLE_NEAR, bi = b->v[2] >= SH4DER_PUDDLE_NEAR;

        if (ai) out[m++] = *a;
        if (ai != bi) {
            const float k = (SH4DER_PUDDLE_NEAR - a->v[2]) * sh4der_div_(1.0f, b->v[2] - a->v[2]);
            puddle_pt_t *c = &out[m++];
            unsigned j;

            for (j = 0; j < 3u; j++) c->v[j] = sh4der_lerp_(a->v[j], b->v[j], k);
            c->v[2] = SH4DER_PUDDLE_NEAR;
            c->u = sh4der_lerp_(a->u, b->u, k);
            c->t = sh4der_lerp_(a->t, b->t, k);
        }
    }
    return m;
}

/* a flat quad of half side half at (x, y, z) from atlas cell `cell`, cut at the near plane and sent as one strip
   behind the header; 1 when sent */
static int puddle_quad_(sh4der_puddle_t *s, const sh4der_fxworld_t *w, int *hdr_sent, float x, float y, float z,
                        float half, unsigned cell, uint32_t argb) {
    const float inset = 0.5f / (float)SH4DER_SPLASH_ATLAS_SIDE;
    const float u0 = 0.5f * (float)(cell & 1u) + inset, u1 = u0 + 0.5f - 2.0f * inset;
    const float t0 = 0.5f * (float)(cell >> 1) + inset, t1 = t0 + 0.5f - 2.0f * inset;
    puddle_pt_t q[4], c[5];
    sh4der_emit_rec_t r[5];
    unsigned i, n, order[5];
    float p[3];

    for (i = 0; i < 4u; i++) {
        p[0] = x + (i == 1u || i == 2u ? half : -half);
        p[1] = y;
        p[2] = z + (i >= 2u ? half : -half);
        sh4der_fx_to_view(w, p, q[i].v);
        q[i].u = i == 1u || i == 2u ? u1 : u0;
        q[i].t = i >= 2u ? t1 : t0;
    }
    n = puddle_cut_(q, 4u, c);
    if (n < 3u) return 0;
    /* a convex polygon as a strip: 0, 1, n-1, 2, n-2, ... */
    order[0] = 0u;
    for (i = 1; i < n; i++) order[i] = (i & 1u) ? (i + 1u) / 2u : n - i / 2u;
    for (i = 0; i < n; i++) {
        const puddle_pt_t *v = &c[order[i]];
        const float iz = shz_invf(v->v[2]);

        r[i].x = sh4der_fma_(v->v[0] * iz, w->focal_px, w->cx);
        r[i].y = sh4der_fma_(v->v[1] * iz, -w->focal_px, w->cy);
        r[i].z = sh4der_fma_(w->z_scale, iz, w->z_base);
        r[i].u = v->u; r[i].v = v->t;
        r[i].argb = argb;
        r[i].oargb = 0u;
    }
    for (i = 2; i < n; i++)
        if (!sh4der_tri_area_px_ok(r[i - 2u].x, r[i - 2u].y, r[i - 1u].x, r[i - 1u].y, r[i].x, r[i].y, SH4DER_GUARD_MIN_AREA2_PX)) return 0;
    if (!*hdr_sent) { puddle_send_(s, s->hdr, 32u); *hdr_sent = 1; }
    for (i = 0; i < n; i++) {
        r[i].flags = i + 1u == n ? PUDDLE_CMD_VERTEX_EOL : PUDDLE_CMD_VERTEX;
        puddle_send_(s, &r[i], (uint32_t)sizeof(r[i]));
    }
    s->verts += n;
    return 1;
}

/* the box a flat disc of radius rad at height y fills, against the view */
static int puddle_in_view_(const sh4der_fxworld_t *w, float x, float y, float z, float rad) {
    const float lo[3] = { x - rad, y, z - rad }, hi[3] = { x + rad, y + SH4DER_PUDDLE_LIFT, z + rad };

    return sh4der_viewcull_box(&w->cull, lo, hi);
}

/* one puddle: its colour faded by the weight there, the far fade and the draw's weight */
static void puddle_one_(sh4der_puddle_t *s, const sh4der_fxworld_t *w, const sh4der_ramp_t *far, int *hdr_sent,
                        float x, float y, float z, float rad, float weight) {
    const float d = sh4der_sqrt_(sh4der_len2_(x - w->eye[0], z - w->eye[2]));
    float k;

    if (!(d - rad < SH4DER_PUDDLE_REACH)) return;
    k = weight * sh4der_ramp_down(far, shz_fmaxf(d - rad, 0.0f)) * sh4der_fx_weight_at(w, x, z, 0, 0);
    if (!(k > 0.0f) || !puddle_in_view_(w, x, y, z, rad)) return;
    if (puddle_quad_(s, w, hdr_sent, x, y + SH4DER_PUDDLE_LIFT, z, rad, SH4DER_SPLASH_CELL_BLOT, puddle_argb_(s->r, s->g, s->b, s->a * k)))
        s->drawn++;
}

unsigned sh4der_puddle_draw(sh4der_puddle_t *puddle, const sh4der_emit_t *emit, sh4der_fxworld_t *world, float weight) {
    sh4der_ramp_t far;
    int hdr_sent = 0;
    int32_t r, rmax, ex, ez;
    unsigned i;

    if (!puddle) return 0u;
    puddle->drawn = puddle->rings = puddle->verts = puddle->bytes = 0u;
    if (!world || !world->cam_ok || !puddle->send || !sh4der_poly_hdr_ok(puddle->hdr)) return 0u;
    if (!sh4der_finite_(weight) || !(weight > 0.0f) || !(puddle->wet > 0.0f)) return 0u;
    weight = sh4der_sat_(weight);
    sh4der_ramp_make(&far, SH4DER_PUDDLE_REACH - SH4DER_PUDDLE_FADE_W, SH4DER_PUDDLE_REACH);

    /* the placed ones, then the hashed ones on squares in rings out from the eye's */
    for (i = 0; i < (unsigned)SH4DER_PUDDLE_PLACED && puddle->drawn < (unsigned)SH4DER_PUDDLE_MAX_DRAW; i++) {
        float rad;

        if (sh4der_puddle_placed_now(puddle, world, i, &rad))
            puddle_one_(puddle, world, &far, &hdr_sent, puddle->placed[i].c[0], puddle->placed[i].c[1], puddle->placed[i].c[2], rad, weight);
    }
    ex = (int32_t)shz_floorf(world->eye[0] * (1.0f / SH4DER_PUDDLE_CELL));
    ez = (int32_t)shz_floorf(world->eye[2] * (1.0f / SH4DER_PUDDLE_CELL));
    rmax = (int32_t)shz_ceilf(SH4DER_PUDDLE_REACH * (1.0f / SH4DER_PUDDLE_CELL)) + 1;
    if (puddle->share > 0.0f)
        for (r = 0; r <= rmax && puddle->drawn < (unsigned)SH4DER_PUDDLE_MAX_DRAW; r++) {
            const int32_t nj = r ? 8 * r : 1;
            int32_t j;

            for (j = 0; j < nj && puddle->drawn < (unsigned)SH4DER_PUDDLE_MAX_DRAW; j++) {
                int32_t dx = 0, dz = 0;
                float x, z, ground = 0.0f, rad;

                if (r) {
                    const int32_t side = j / (2 * r), o = j % (2 * r);

                    if (side == 0)      { dx = -r + o; dz = -r; }
                    else if (side == 1) { dx = r;      dz = -r + o; }
                    else if (side == 2) { dx = r - o;  dz = r; }
                    else                { dx = -r;     dz = r - o; }
                }
                if (sh4der_puddle_cell(puddle, world, ex + dx, ez + dz, &x, &z, &ground, &rad))
                    puddle_one_(puddle, world, &far, &hdr_sent, x, ground, z, rad, weight);
            }
        }

    /* the rings: the emitter's drops that met the ground inside a puddle */
    if (emit && (emit->contacts == SH4DER_EMIT_CONTACT_RINGS || emit->contacts == SH4DER_EMIT_CONTACT_SPLASH) && puddle->alpha > 0.0f) {
        sh4der_fx_iter_t it;
        sh4der_fx_particle_t p;
        const sh4der_fx_field_t f = sh4der_emit_field(emit, world, weight);
        const uint32_t argb_rgb = puddle_argb_(puddle->ring_r, puddle->ring_g, puddle->ring_b, 0.0f);

        if (sh4der_fx_contact_begin(&it, world, &f, SH4DER_PUDDLE_REACH))
            while (puddle->rings < (unsigned)SH4DER_PUDDLE_RING_MAX && sh4der_fx_contact_next(&it, SH4DER_PUDDLE_RING_LIFE, &p)) {
                const float t = p.contact * (1.0f / SH4DER_PUDDLE_RING_LIFE);
                const float half = puddle->ring * sh4der_fma_(0.8f, t, 0.2f) * (1.0f / PUDDLE_RING_LINE);
                const float a = puddle->alpha * p.alpha * (1.0f - t);
                float ground;
                uint32_t ia;

                if (!(a > 0.0f) || !sh4der_puddle_inside(puddle, world, p.p[0], p.p[2], &ground)) continue;
                ia = (uint32_t)(sh4der_sat_(a) * 255.0f + 0.5f);
                if (puddle_quad_(puddle, world, &hdr_sent, p.p[0], ground + 2.0f * SH4DER_PUDDLE_LIFT, p.p[2], half,
                                 SH4DER_SPLASH_CELL_RING, argb_rgb | (ia << 24)))
                    puddle->rings++;
            }
    }
    return puddle->drawn + puddle->rings;
}

#ifdef _arch_dreamcast

#include <kos.h>

static void puddle_pvr_send_(void *user, const void *data, uint32_t bytes) {
    (void)user;
    pvr_prim(data, bytes);
}

int sh4der_puddle_setup(sh4der_puddle_t *puddle, const sh4der_splash_t *splash) {
    pvr_poly_cxt_t c;

    if (!puddle) return 0;
    sh4der_puddle_free(puddle);
    if (!splash || !splash->tex_atlas) return 0;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, SH4DER_SPLASH_ATLAS_SIDE,
                     SH4DER_SPLASH_ATLAS_SIDE, (pvr_ptr_t)splash->tex_atlas, PVR_FILTER_BILINEAR);
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_INVSRCALPHA;
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;       /* hidden behind the world */
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.gen.culling = PVR_CULLING_NONE;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;           /* texture x vertex colour, alpha too */
    c.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile((pvr_poly_hdr_t *)(void *)puddle->hdr, &c);
    sh4der_puddle_sink(puddle, puddle_pvr_send_, 0);
    return 1;
}

void sh4der_puddle_free(sh4der_puddle_t *puddle) {
    unsigned k;

    if (!puddle) return;
    for (k = 0; k < 8u; k++) puddle->hdr[k] = 0u;
}

#endif /* _arch_dreamcast */
