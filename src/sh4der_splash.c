/* SH4DER-PVR: splash, the draw of the crowns where rain meets the ground

   sh4der_splash.c
   Wiki page: wiki/effects/splash.md
   Maturity: wiki/features.md
   The effect: little crowns of water jumping up where rain lands, thick on the ground round the player.
   Developed for: the weather (rain); sparks can use it for flashes where they land.
   Use it for: rain on a yard, a road or a roof seen from above.

   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
*/

/* The contacts, the untied splashes and the atlas are in the headers (host tested). This file
   builds each crown's quad through sh4der_spark_quad and hands it, behind one header, to the
   splash's send hook: plain C that builds on a host, where a test counts what is sent. The
   Dreamcast part makes the atlas, compiles the headers and points the hook at the store-queue
   senders (sh4der_sqsend.h). Nothing here opens or closes a list or a scene, waits for the PVR,
   or loads XMTRX. */

#include "sh4der_splash.h"

#define SPLASH_CMD_VERTEX     0xE0000000u   /* the tile accelerator's vertex command */
#define SPLASH_CMD_VERTEX_EOL 0xF0000000u   /* and the last vertex of a strip */

/* one record out through the hook, counted */
static void splash_send_(sh4der_splash_t *s, const void *data, uint32_t bytes) {
    s->send(s->user, data, bytes);
    s->bytes += bytes;
}

/* a view-space point onto the screen, with the world's depth key */
static void splash_project_(const sh4der_fxworld_t *w, float vx, float vy, float vz, sh4der_emit_rec_t *r) {
    const float iz = shz_invf(vz);

    r->x = sh4der_fma_(vx * iz, w->focal_px, w->cx);
    r->y = sh4der_fma_(vy * iz, -w->focal_px, w->cy);
    r->z = sh4der_fma_(w->z_scale, iz, w->z_base);
    r->oargb = 0u;
}

static int splash_tri_ok_(const sh4der_emit_rec_t *a, const sh4der_emit_rec_t *b, const sh4der_emit_rec_t *c) {
    return sh4der_tri_area_px_ok(a->x, a->y, b->x, b->y, c->x, c->y, SH4DER_GUARD_MIN_AREA2_PX);
}

/* one crown at a ground point, age seconds old, of alpha k: 4 vertices out, the header first; 1 when sent */
static int splash_one_(sh4der_splash_t *s, const sh4der_fxworld_t *w, const sh4der_spark_view_t *sv, const uint32_t hdr[8],
                       int *hdr_sent, float x, float ground, float z, float age, float k) {
    const float t = sh4der_sat_(age * (1.0f / SH4DER_SPLASH_LIFE));
    const float half = 0.5f * s->size * sh4der_fma_(SH4DER_SPLASH_GROW, t, 1.0f);
    sh4der_spark_t sp;
    sh4der_spark_vtx_t c[4];
    /* Static and 32-byte aligned: the store queues read these records, and they need that. */
    static sh4der_emit_rec_t q[4] __attribute__((aligned(32)));
    uint32_t argb;
    unsigned i;

    sp.p[0] = x; sp.p[1] = ground + half; sp.p[2] = z;
    sp.q[0] = half; sp.q[1] = 0.0f; sp.q[2] = 0.0f;
    sp.v[0] = sp.v[1] = sp.v[2] = 0.0f;
    sp.width = 0.0f;
    sp.argb = 0xFFFFFFFFu;
    sp.age_ms = 0u; sp.life_ms = 1u;
    sp.shape = SH4DER_SPARK_BILLBOARD;
    sp.cell = (uint8_t)(t < 0.5f ? SH4DER_SPLASH_CELL_CROWN0 : SH4DER_SPLASH_CELL_CROWN1);
    sp.flags = 0u; sp.pad_ = 0u;
    if (!sh4der_spark_quad(&sp, sv, c)) return 0;
    argb = sh4der_splash_argb(s, k * (1.0f - t));
    for (i = 0; i < 4u; i++) {
        splash_project_(w, c[i].x, c[i].y, c[i].z, &q[i]);
        q[i].u = c[i].u; q[i].v = c[i].v;
        q[i].argb = argb;
    }
    if (!splash_tri_ok_(&q[0], &q[1], &q[2]) || !splash_tri_ok_(&q[1], &q[2], &q[3])) return 0;
    if (!*hdr_sent) { splash_send_(s, hdr, 32u); *hdr_sent = 1; }
    for (i = 0; i < 4u; i++) {
        q[i].flags = i == 3u ? SPLASH_CMD_VERTEX_EOL : SPLASH_CMD_VERTEX;
        splash_send_(s, &q[i], (uint32_t)sizeof(q[i]));
    }
    s->verts += 4u;
    s->drawn++;
    return 1;
}

unsigned sh4der_splash_draw(sh4der_splash_t *splash, const sh4der_emit_t *emit, sh4der_fxworld_t *world, float weight) {
    sh4der_fx_iter_t it;
    sh4der_fx_particle_t p;
    sh4der_fx_field_t f;
    sh4der_spark_view_t sv;
    sh4der_ramp_t far;
    const uint32_t *hdr;
    int hdr_sent = 0;
    int32_t r, rmax, ex, ez;

    if (!splash) return 0u;
    splash->drawn = splash->tied = splash->verts = splash->bytes = 0u;
    if (!emit || !world || !splash->send || emit->contacts != SH4DER_EMIT_CONTACT_SPLASH) return 0u;
    hdr = splash->hdr[splash->blend == SH4DER_EMIT_ADD ? SH4DER_SPLASH_HDR_ADD : SH4DER_SPLASH_HDR_BLEND];
    if (!sh4der_poly_hdr_ok(hdr)) return 0u;
    f = sh4der_emit_field(emit, world, weight);
    if (!sh4der_fx_contact_begin(&it, world, &f, SH4DER_SPLASH_REACH)) return 0u;
    sh4der_fx_spark_view(world, SH4DER_EMIT_MIN_PX, &sv);
    sv.cols = 2u; sv.rows = 2u;
    sv.inset = 0.5f / (float)SH4DER_SPLASH_ATLAS_SIDE;

    /* the drops' own */
    while (splash->drawn < (unsigned)SH4DER_SPLASH_MAX_DRAW && sh4der_fx_contact_next(&it, SH4DER_SPLASH_LIFE, &p))
        splash_one_(splash, world, &sv, hdr, &hdr_sent, p.p[0], p.p[1], p.p[2], p.contact, p.alpha);
    splash->tied = splash->drawn;

    /* the untied ones, on ground squares in rings out from the eye's */
    if (!(splash->extra > 0.0f)) return splash->drawn;
    sh4der_ramp_make(&far, SH4DER_SPLASH_REACH - SH4DER_SPLASH_FADE_W, SH4DER_SPLASH_REACH);
    ex = (int32_t)shz_floorf(world->eye[0] * (1.0f / SH4DER_SPLASH_EXTRA_CELL));
    ez = (int32_t)shz_floorf(world->eye[2] * (1.0f / SH4DER_SPLASH_EXTRA_CELL));
    rmax = (int32_t)shz_ceilf(SH4DER_SPLASH_REACH * (1.0f / SH4DER_SPLASH_EXTRA_CELL)) + 1;
    for (r = 0; r <= rmax && splash->drawn < (unsigned)SH4DER_SPLASH_MAX_DRAW; r++) {
        const int32_t nj = r ? 8 * r : 1;
        int32_t j;

        for (j = 0; j < nj && splash->drawn < (unsigned)SH4DER_SPLASH_MAX_DRAW; j++) {
            int32_t dx = 0, dz = 0, ix, iz;
            float x0, z0, ground = 0.0f, band = 0.0f, colw, need, lo[3], hi[3];
            unsigned k, nk;

            if (r) {
                const int32_t side = j / (2 * r), o = j % (2 * r);

                if (side == 0)      { dx = -r + o; dz = -r; }
                else if (side == 1) { dx = r;      dz = -r + o; }
                else if (side == 2) { dx = r - o;  dz = r; }
                else                { dx = -r;     dz = r - o; }
            }
            ix = ex + dx; iz = ez + dz;
            x0 = (float)ix * SH4DER_SPLASH_EXTRA_CELL; z0 = (float)iz * SH4DER_SPLASH_EXTRA_CELL;
            colw = sh4der_fx_weight_at(world, x0 + 0.5f * SH4DER_SPLASH_EXTRA_CELL, z0 + 0.5f * SH4DER_SPLASH_EXTRA_CELL, &ground, &band);
            need = colw * it.f.weight * it.f.density * splash->extra * (float)SH4DER_SPLASH_EXTRA_PER_CELL;
            if (!(need > 0.0f)) continue;
            lo[0] = x0; lo[1] = ground; lo[2] = z0;
            hi[0] = x0 + SH4DER_SPLASH_EXTRA_CELL; hi[1] = ground + splash->size * (1.0f + SH4DER_SPLASH_GROW); hi[2] = z0 + SH4DER_SPLASH_EXTRA_CELL;
            if (!sh4der_viewcull_box(&world->cull, lo, hi)) continue;
            nk = (unsigned)shz_ceilf(need);
            if (nk > (unsigned)SH4DER_SPLASH_EXTRA_PER_CELL) nk = (unsigned)SH4DER_SPLASH_EXTRA_PER_CELL;
            for (k = 0; k < nk && splash->drawn < (unsigned)SH4DER_SPLASH_MAX_DRAW; k++) {
                float age, x, z, fa, pt[3], view[3];

                if (!sh4der_splash_extra_at(ix, iz, k, splash->seed, world->clock, &age, &x, &z)) continue;
                fa = sh4der_ramp_down(&far, sh4der_sqrt_(sh4der_len2_(x - world->eye[0], z - world->eye[2])));
                if (!(fa > 0.0f)) continue;
                pt[0] = x; pt[1] = ground; pt[2] = z;
                if (!sh4der_fx_seen_(world, pt, view)) continue;
                splash_one_(splash, world, &sv, hdr, &hdr_sent, x, ground, z, age, fa * sh4der_sat_(need - (float)k));
            }
        }
    }
    return splash->drawn;
}

#ifdef _arch_dreamcast

#include <kos.h>
#include "sh4der_pvrx.h"
#include "sh4der_sqsend.h"

static void splash_pvr_send_(void *user, const void *data, uint32_t bytes) {
    (void)user;
    sh4der_sqsend_bytes_run(data, bytes);
}

static void splash_hdr_(uint32_t out[8], void *tex, int add) {
    pvr_poly_cxt_t c;

    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, SH4DER_SPLASH_ATLAS_SIDE,
                     SH4DER_SPLASH_ATLAS_SIDE, (pvr_ptr_t)tex, PVR_FILTER_BILINEAR);
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = add ? PVR_BLEND_ONE : PVR_BLEND_INVSRCALPHA;
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;       /* hidden behind the world */
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.gen.culling = PVR_CULLING_NONE;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;           /* texture x vertex colour, alpha too */
    c.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile((pvr_poly_hdr_t *)(void *)out, &c);
}

int sh4der_splash_setup(sh4der_splash_t *splash) {
    static const size_t bytes = (size_t)SH4DER_SPLASH_ATLAS_SIDE * (size_t)SH4DER_SPLASH_ATLAS_SIDE * 2u;
    uint16_t texels[SH4DER_SPLASH_ATLAS_SIDE * SH4DER_SPLASH_ATLAS_SIDE] __attribute__((aligned(32)));
    pvr_ptr_t t;

    if (!splash) return 0;
    sh4der_splash_free(splash);
    sh4der_splash_atlas_texels(texels);
    t = pvr_mem_malloc(bytes);
    if (!t) return 0;
    if (sh4der_pvrx_txr_upload(t, texels, (uint32_t)bytes) != 0) {
        pvr_mem_free(t);
        return 0;
    }
    splash->tex_atlas = (void *)t;
    splash_hdr_(splash->hdr[SH4DER_SPLASH_HDR_BLEND], splash->tex_atlas, 0);
    splash_hdr_(splash->hdr[SH4DER_SPLASH_HDR_ADD], splash->tex_atlas, 1);
    sh4der_splash_sink(splash, splash_pvr_send_, 0);
    return 1;
}

void sh4der_splash_free(sh4der_splash_t *splash) {
    unsigned i, k;

    if (!splash) return;
    if (splash->tex_atlas) pvr_mem_free((pvr_ptr_t)splash->tex_atlas);
    splash->tex_atlas = 0;
    for (i = 0; i < (unsigned)SH4DER_SPLASH_HDRS; i++) for (k = 0; k < 8u; k++) splash->hdr[i][k] = 0u;
}

#endif /* _arch_dreamcast */
