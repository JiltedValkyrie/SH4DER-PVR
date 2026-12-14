/* SH4DER-PVR: depthfade, a halo that fades out where it meets the scene, the KallistiOS part

   sh4der_depthfade.c
   Wiki page: wiki/effects/depthfade.md
   Maturity: wiki/features.md
   The effect: a camera-facing glow that softens to nothing at the wall it touches.
   Developed for: a glow in the corner of a room, beside a lamp.
   Use it for: any camera-facing glow close to walls, a floor or furniture.

   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
*/

/* The maths is sh4der_depthfade.h (host tested). This file is the PVR side: the depth map target and the code ramp in
   video memory, the map pass's scene, and the four layers of a halo with their headers. KallistiOS path: pvr_mem_malloc,
   sh4der_pvrx_txr_clear (the target cleared once), sh4der_pvrx_txr_upload (the ramp),
   pvr_scene_begin_rtt (a sized render to texture at a row pitch of SH4DER_DEPTHFADE_TEX_W),
   pvr_poly_cxt_txr / _col +
   pvr_poly_compile, pvr_prim. Waits go through the pvrx
   layer: the client's wait hook decides how a wait sleeps. The client ends its own screen scenes through
   sh4der_pvrx_scene_finish. Compiles to nothing off the Dreamcast. */

#ifdef _arch_dreamcast

#include <kos.h>
#include "sh4der_depthfade.h"
#include "sh4der_guard.h"
#include <ksma_fill.h>
#include "sh4der_pvrx.h"

#define DF_RAMP_W 256u
#define DF_RAMP_H 8u
#define DF_MAP_ROWS (SH4DER_DEPTHFADE_MAP_H + 2u)    /* two rows more than the halo reads */
#define DF_CLEAR_C 0x00ffffffu                      /* CLEAR's colour: the colour kept, alpha to 0 */
#define DF_BLACK_A 0xff000000u                      /* FADE's and FAR's: nothing for the colour, all for alpha */

static uint16_t df_ramp_px[DF_RAMP_W * DF_RAMP_H] __attribute__((aligned(32)));

static void df_empty(sh4der_depthfade_t *f) { KSMA_ZERO_OBJECT(f); }

/* The untextured translucent layers: no culling, depth not written. */
static void df_col_cxt(pvr_poly_cxt_t *c, int src, int dst, int cmp) {
    pvr_poly_cxt_col(c, PVR_LIST_TR_POLY);
    c->gen.culling = PVR_CULLING_NONE;
    c->blend.src = src; c->blend.dst = dst;
    c->depth.comparison = cmp; c->depth.write = PVR_DEPTHWRITE_DISABLE;
}

int sh4der_depthfade_init(sh4der_depthfade_t *f) {
    pvr_poly_cxt_t c;
    unsigned x, y;

    if (!f) return 0;
    df_empty(f);
    f->target = pvr_mem_malloc(SH4DER_DEPTHFADE_TEX_W * SH4DER_DEPTHFADE_TEX_H * 2u);
    f->ramp = pvr_mem_malloc(sizeof df_ramp_px);
    if (!f->target || !f->ramp) {
        if (f->target) pvr_mem_free(f->target);
        if (f->ramp) pvr_mem_free(f->ramp);
        df_empty(f);
        return 0;
    }
    if (sh4der_pvrx_txr_clear(f->target,
                              SH4DER_DEPTHFADE_TEX_W * SH4DER_DEPTHFADE_TEX_H * 2u) != 0) {
        pvr_mem_free(f->target);
        pvr_mem_free(f->ramp);
        df_empty(f);
        return 0;
    }
    for (y = 0; y < DF_RAMP_H; y++)
        for (x = 0; x < DF_RAMP_W; x++) df_ramp_px[y * DF_RAMP_W + x] = (uint16_t)x;    /* texel x is code x */
    if (sh4der_pvrx_txr_upload(f->ramp, df_ramp_px, sizeof df_ramp_px) != 0) {
        pvr_mem_free(f->target);
        pvr_mem_free(f->ramp);
        df_empty(f);
        return 0;
    }

    /* the map pass: the ramp, u repeats (a turn a repeat), v clamped */
    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, (int)DF_RAMP_W, (int)DF_RAMP_H, f->ramp, PVR_FILTER_NEAREST);
    c.gen.culling = PVR_CULLING_NONE; c.txr.env = PVR_TXRENV_REPLACE; c.txr.uv_clamp = PVR_UVCLAMP_V;
    pvr_poly_compile(&f->h_map, &c);
    /* CLEAR: dst x (1, 1, 1, 0) */
    df_col_cxt(&c, PVR_BLEND_ZERO, PVR_BLEND_DESTCOLOR, PVR_DEPTHCMP_ALWAYS);
    pvr_poly_compile(&f->h_clear, &c);
    /* FADE: the map as a bump texture; the offset colour carries K1, K2, K3 and Q; (0, 0, 0, level) added */
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_BUMP | PVR_TXRFMT_NONTWIDDLED, (int)SH4DER_DEPTHFADE_TEX_W, (int)SH4DER_DEPTHFADE_TEX_H,
                     f->target, PVR_FILTER_NEAREST);
    c.gen.culling = PVR_CULLING_NONE; c.gen.specular = 1;
    c.txr.env = PVR_TXRENV_MODULATE; c.txr.alpha = PVR_TXRALPHA_ENABLE; c.txr.uv_clamp = PVR_UVCLAMP_UV;
    c.blend.src = PVR_BLEND_ONE; c.blend.dst = PVR_BLEND_ONE;
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL; c.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&f->h_fade, &c);
    /* FAR: (0, 0, 0, 255) added where the scene is behind it */
    df_col_cxt(&c, PVR_BLEND_ONE, PVR_BLEND_ONE, PVR_DEPTHCMP_GEQUAL);
    pvr_poly_compile(&f->h_far, &c);
    return 1;
}

void sh4der_depthfade_free(sh4der_depthfade_t *f) {
    if (!f || !f->target) return;
    sh4der_pvrx_wait_idle();                         /* no render reads the target while it is freed */
    pvr_mem_free(f->target);
    pvr_mem_free(f->ramp);
    df_empty(f);
}

void sh4der_depthfade_halo_cxt(pvr_poly_cxt_t *c) {
    c->gen.culling = PVR_CULLING_NONE;
    c->txr.env = PVR_TXRENV_MODULATE;
    c->blend.src = PVR_BLEND_DESTALPHA; c->blend.dst = PVR_BLEND_ONE;   /* the glow x destination alpha, added */
    c->depth.comparison = PVR_DEPTHCMP_ALWAYS; c->depth.write = PVR_DEPTHWRITE_DISABLE;
}

int sh4der_depthfade_map_begin(const sh4der_depthfade_t *f) {
    if (!f || !f->target) return 0;
    sh4der_pvrx_wait_idle();
    if (pvr_scene_begin_rtt(f->target, SH4DER_DEPTHFADE_MAP_W, DF_MAP_ROWS, SH4DER_DEPTHFADE_TEX_W) < 0) return 0;
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim((void *)(uintptr_t)&f->h_map, sizeof f->h_map);
    return 1;
}

void sh4der_depthfade_map_end(void) {
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
}

/* A header, then a rectangle (one strip of four) through it. */
static void df_layer(const pvr_poly_hdr_t *hdr, float x0, float y0, float x1, float y1, float z,
                     float u0, float v0, float u1, float v1, uint32_t argb, uint32_t oargb) {
    pvr_vertex_t q[4] __attribute__((aligned(32)));
    const float x[4] = { x0, x0, x1, x1 }, y[4] = { y1, y0, y1, y0 }, u[4] = { u0, u0, u1, u1 }, v[4] = { v1, v0, v1, v0 };
    unsigned i;

    for (i = 0; i < 4u; i++) {
        q[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        q[i].x = x[i]; q[i].y = y[i]; q[i].z = z; q[i].u = u[i]; q[i].v = v[i];
        q[i].argb = argb; q[i].oargb = oargb;
    }
    pvr_prim((void *)(uintptr_t)hdr, sizeof *hdr);
    pvr_prim(q, sizeof q);
}

int sh4der_depthfade_halo(const sh4der_depthfade_t *f, const pvr_poly_hdr_t *halo_hdr, const sh4der_depthfade_halo_t *h,
                          float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t argb, int far_on) {
    const float su = SH4DER_DEPTHFADE_SCALE * (1.0f / (float)SH4DER_DEPTHFADE_TEX_W), sv = SH4DER_DEPTHFADE_SCALE * (1.0f / (float)SH4DER_DEPTHFADE_TEX_H);

    if (!f || !f->target || !h || !(h->z > 0.0f) || !(x1 > x0) || !(y1 > y0)) return 0;
    if (!halo_hdr || !sh4der_poly_hdr_ok((const uint32_t *)halo_hdr) || !sh4der_poly_hdr_ok((const uint32_t *)&f->h_fade)) return 0;
    df_layer(&f->h_clear, x0, y0, x1, y1, h->z, 0.0f, 0.0f, 0.0f, 0.0f, DF_CLEAR_C, 0u);
    df_layer(&f->h_fade, x0, y0, x1, y1, h->z, x0 * su, y0 * sv, x1 * su, y1 * sv, DF_BLACK_A, h->kq);
    if (far_on) df_layer(&f->h_far, x0, y0, x1, y1, h->z_far, 0.0f, 0.0f, 0.0f, 0.0f, DF_BLACK_A, 0u);
    df_layer(halo_hdr, x0, y0, x1, y1, h->z, u0, v0, u1, v1, argb, 0u);
    return 1;
}

#endif /* _arch_dreamcast */
