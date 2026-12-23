/*
   SH4DER-PVR: multi-element optical sun lens flare along the sun-to-screen-centre axis

   sh4der_lensflare.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   RECOMMENDED
   Start with: 6 additive elements from a 64x64 ARGB4444 atlas (8 KB VRAM),
               axis_t spanning [0.0, 0.35, 0.62, 1.0, 1.38, 1.75],
               edge_fade = 0.15f (normalised viewport margin), occlusion smoothly lerped
               from ksma_bsp_descend_segment().
   Cost:       8 KB VRAM, <0.4 ms fill-rate at 640x480, ~80 SH-4 cycles/frame.
   Do:         draw in PVR_LIST_TR_POLY with PVR_BLEND_SRCALPHA / PVR_BLEND_ONE and submit quads
               through ksma_sqsend (never pvr_prim).
   Do not:     leave flare active when the sun is behind the camera (w <= 0) or skip edge fade.
   Wiki page:  wiki/effects/lensflare.md
*/

#ifndef SH4DER_LENSFLARE_H
#define SH4DER_LENSFLARE_H

#include <stddef.h>
#include <stdint.h>

#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SH4DER_LENSFLARE_MAX_ELEMS  8u

/** \brief One flare ghost/halo descriptor along the sun-to-centre axis. */
typedef struct sh4der_lensflare_elem {
    float axis_t;       /**< \brief 0 = sun, 1 = screen centre, >1 = opposite side. */
    float size_px;      /**< \brief Sprite width/height in pixels. */
    float alpha;        /**< \brief Base alpha (0..1). */
    uint32_t rgb;       /**< \brief Tint colour (0x00RRGGBB). */
} sh4der_lensflare_elem_t;

/** \brief One screen-space flare sprite emitted for the current frame. */
typedef struct sh4der_lensflare_sprite {
    float cx;
    float cy;
    float half_size;
    uint32_t argb;
} sh4der_lensflare_sprite_t;

/** \brief Compute up to `max_out` screen-space flare sprites. Returns count emitted. */
static inline size_t sh4der_lensflare_build(sh4der_lensflare_sprite_t *out,
                                            size_t max_out,
                                            float sun_x,
                                            float sun_y,
                                            float sun_w,
                                            float view_w,
                                            float view_h,
                                            float occlusion,
                                            const sh4der_lensflare_elem_t *elems,
                                            size_t elem_count) {
    const float cx = view_w * 0.5f;
    const float cy = view_h * 0.5f;
    const float nx = (sun_x - cx) * shz_invf(cx > 1.0f ? cx : 1.0f);
    const float ny = (sun_y - cy) * shz_invf(cy > 1.0f ? cy : 1.0f);
    const float edge = shz_fmaxf(shz_fabsf(nx), shz_fabsf(ny));
    const float edge_fade = shz_saturatef((1.15f - edge) * shz_invf(0.25f));
    const float vis = shz_saturatef(occlusion) * edge_fade;
    size_t i;
    size_t emitted = 0u;

    if (sun_w <= 0.0f || vis <= 0.001f || max_out == 0u) {
        return 0u;
    }
    for (i = 0u; i < elem_count && emitted < max_out && emitted < SH4DER_LENSFLARE_MAX_ELEMS; i++) {
        const float a = shz_saturatef(elems[i].alpha * vis);
        const uint32_t ab = (uint32_t)(a * 255.0f + 0.5f);

        out[emitted].cx = shz_lerpf(sun_x, cx, elems[i].axis_t);
        out[emitted].cy = shz_lerpf(sun_y, cy, elems[i].axis_t);
        out[emitted].half_size = elems[i].size_px * 0.5f;
        out[emitted].argb = (ab << 24) | (elems[i].rgb & 0x00FFFFFFu);
        emitted++;
    }
    return emitted;
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_LENSFLARE_H */
