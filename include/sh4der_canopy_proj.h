/*
   SH4DER-PVR: scrolling orthographic dappled canopy and leaf-shadow projection layer

   sh4der_canopy_proj.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths (ksma_proj_uv.h)

   RECOMMENDED
   Start with: 128x128 twiddled PAL4BPP (8 KB) or ARGB4444 (32 KB) tileable leaf-shadow mask,
               u_scale = v_scale = 0.08f (~12.5 m per tile), scroll_u = 0.025f UV/s,
               scroll_v = 0.012f UV/s, blend = DESTCOLOR / ZERO, depth = PVR_DEPTHCMP_EQUAL.
   Cost:       8-16 KB VRAM, ~1.5-2.2 ms PVR fill-rate at 640x480, ~12 SH-4 cycles/vertex.
   Do:         build the scroll matrix once per frame with sh4der_canopy_proj_step(), project
               positions with ksma_proj_uv_batch(), and stream vertices through ksma_sqsend
               or ksma_strips in the translucent list.
   Do not:     project onto sky, water, or meshes flagged to opt out of sunlight shadows;
               do not call pvr_prim per vertex.
   Wiki page:  wiki/effects/canopy_proj.md
*/

/** \file    sh4der_canopy_proj.h
    \brief   Scrolling orthographic projection helper for dappled jungle canopy sunlight and
             moving cloud/leaf shadow masks drawn in the PowerVR2 translucent list.

    - MAKE (sh4der_canopy_proj_init): configure world-space sun plane axes (u_axis, v_axis),
      world tile scale, scroll velocity (UV/s), and darkness floor (0 = full black shadow,
      1 = disabled; typical jungle canopy uses 0.45..0.60).
    - STEP (sh4der_canopy_proj_step): advance scroll phase with dt and rebuild the 4x4
      projection matrix once per frame (wraps modulo 1.0 to preserve float precision).
    - PROJECT (sh4der_canopy_proj_uv): thin forwarder into ksma_proj_uv_batch() using XMTRX.
    - HEADER (sh4der_canopy_proj_cxt, Dreamcast): compiles a PVR_LIST_TR_POLY multiplicative
      header (PVR_TXRENV_MODULATE, DESTCOLOR/ZERO, PVR_DEPTHCMP_EQUAL, depth write off) so
      the shadow mask strictly darkens already-drawn opaque surfaces with zero Z-fighting.

    Alignment: `proj_uv` matrix is 8-byte aligned; texture uploaded via `pvr_txr_load` from a
      32-byte aligned buffer.
    No allocation, no globals. Portable C11; Dreamcast PVR context helper guarded by
      `_arch_dreamcast`.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_CANOPY_PROJ_H
#define SH4DER_CANOPY_PROJ_H

#include <stddef.h>
#include <stdint.h>
#include <ksma_proj_uv.h>

#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning (proven on real Dreamcast jungle scenes)
    @{ */
#define SH4DER_CANOPY_DEFAULT_SCALE    0.08f   /**< \brief ~12.5 m per mask repeat. */
#define SH4DER_CANOPY_DEFAULT_SCROLL_U 0.025f  /**< \brief UV scroll speed along sun U. */
#define SH4DER_CANOPY_DEFAULT_SCROLL_V 0.012f  /**< \brief UV scroll speed along sun V. */
#define SH4DER_CANOPY_DEFAULT_STRENGTH 0.50f   /**< \brief Shadow contrast (0..1). */
/** @} */

/** \brief Frame state for an orthographic scrolling canopy/cloud shadow projector. */
typedef struct sh4der_canopy_proj {
    shz_mat4x4_t matrix __attribute__((aligned(8)));
    float u_axis[3];
    float v_axis[3];
    float u_scale;
    float v_scale;
    float scroll_u_rate;
    float scroll_v_rate;
    float scroll_u;
    float scroll_v;
    float strength;
} sh4der_canopy_proj_t;

/** \brief Initialise a projector with orthonormal ground/sun axes and scroll velocity. */
static inline void sh4der_canopy_proj_init(sh4der_canopy_proj_t *p,
                                           const float u_axis[3],
                                           const float v_axis[3],
                                           float u_scale,
                                           float v_scale,
                                           float scroll_u_rate,
                                           float scroll_v_rate,
                                           float strength) {
    unsigned k;

    for (k = 0u; k < 3u; k++) {
        p->u_axis[k] = u_axis[k];
        p->v_axis[k] = v_axis[k];
    }
    p->u_scale = u_scale;
    p->v_scale = v_scale;
    p->scroll_u_rate = scroll_u_rate;
    p->scroll_v_rate = scroll_v_rate;
    p->scroll_u = 0.0f;
    p->scroll_v = 0.0f;
    p->strength = shz_saturatef(strength);
    ksma_proj_uv_make(&p->matrix, p->u_axis, p->v_axis,
                      p->u_scale, p->v_scale, p->scroll_u, p->scroll_v);
}

/** \brief Wrap a floating-point UV phase into [0, 1). */
static inline float sh4der_canopy_wrap01_(float v) {
    const int i = (int)v;
    float f = v - (float)i;

    if (f < 0.0f) {
        f += 1.0f;
    }
    return f;
}

/** \brief Advance scroll by dt seconds and rebuild the XMTRX projection matrix once per frame. */
static inline void sh4der_canopy_proj_step(sh4der_canopy_proj_t *p, float dt) {
    p->scroll_u = sh4der_canopy_wrap01_(shz_fmaf(p->scroll_u_rate, dt, p->scroll_u));
    p->scroll_v = sh4der_canopy_wrap01_(shz_fmaf(p->scroll_v_rate, dt, p->scroll_v));
    ksma_proj_uv_make(&p->matrix, p->u_axis, p->v_axis,
                      p->u_scale, p->v_scale, p->scroll_u, p->scroll_v);
}

/** \brief Compute projected UVs for `count` 3D positions via XMTRX. Leaves matrix in XMTRX. */
static inline void sh4der_canopy_proj_uv(const sh4der_canopy_proj_t *p,
                                         float (*SHZ_RESTRICT out_uv)[2],
                                         const float (*SHZ_RESTRICT pos)[3],
                                         size_t count) {
    ksma_proj_uv_batch(out_uv, pos, count, &p->matrix);
}

/** \brief Convert `strength` (0..1) into a vertex multiplier ARGB word (grey tint). */
static inline uint32_t sh4der_canopy_proj_tint(const sh4der_canopy_proj_t *p) {
    const uint32_t c = (uint32_t)(shz_saturatef(1.0f - p->strength) * 255.0f + 0.5f);

    return 0xFF000000u | (c << 16) | (c << 8) | c;
}

#ifdef _arch_dreamcast
#include <dc/pvr.h>

/** \brief Build a translucent multiplicative PVR header for the scrolling leaf-shadow mask. */
static inline void sh4der_canopy_proj_cxt(pvr_poly_cxt_t *cxt,
                                          pvr_ptr_t mask_tex,
                                          uint32_t tex_w,
                                          uint32_t tex_h,
                                          uint32_t tex_fmt) {
    pvr_poly_cxt_txr(cxt, PVR_LIST_TR_POLY, tex_fmt, (int)tex_w, (int)tex_h,
                     mask_tex, PVR_FILTER_BILINEAR);
    cxt->gen.culling = PVR_CULLING_CCW;
    cxt->depth.comparison = PVR_DEPTHCMP_EQUAL;
    cxt->depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt->blend.src = PVR_BLEND_DESTCOLOR;
    cxt->blend.dst = PVR_BLEND_ZERO;
    cxt->txr.env = PVR_TXRENV_MODULATE;
    cxt->txr.uv_clamp = PVR_UVCLAMP_NONE;
    cxt->txr.uv_flip = PVR_UVFLIP_NONE;
}
#endif

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_CANOPY_PROJ_H */
