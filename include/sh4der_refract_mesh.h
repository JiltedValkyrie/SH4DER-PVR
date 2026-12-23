/*
   SH4DER-PVR: optical camouflage / glass refraction mesh helper built on ksma_refract_uv.h

   sh4der_refract_mesh.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths (ksma_refract_uv.h)

   RECOMMENDED
   Start with: refract_k = 0.035f, rim_power = 3, rim_rgb = 0x558899u (cool optical edge sheen),
               reusing a shared 256x128 or 256x256 RGB565 backbuffer RTT (0 KB extra VRAM).
   Cost:       0 KB extra VRAM (shared RTT reserve), <0.5 ms fill-rate at 640x480.
   Do:         enable PVR_OFFSET_COLOUR_ENABLE in the header so Fresnel rim sheen adds cleanly
               in hardware via oargb; stream vertices through ksma_sqsend.
   Do not:     allocate a dedicated RTT when no refracting mesh is visible on screen.
   Wiki page:  wiki/effects/refract_mesh.md
*/

#ifndef SH4DER_REFRACT_MESH_H
#define SH4DER_REFRACT_MESH_H

#include <stddef.h>
#include <stdint.h>
#include <ksma_refract_uv.h>

#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \brief Parameters for an optical-refraction skinned/rigid mesh pass. */
typedef struct sh4der_refract_params {
    float refract_k;    /**< \brief Normal-driven screen UV distortion scale. */
    float rim_strength; /**< \brief Peak Fresnel edge rim intensity (0..1). */
    int rim_power;      /**< \brief Integer Fresnel exponent (1..8). */
    uint32_t rim_rgb;   /**< \brief Rim highlight tint (0x00RRGGBB). */
} sh4der_refract_params_t;

/** \brief Compute Fresnel `oargb` edge-rim highlight from view-space normal Z component. */
static inline uint32_t sh4der_refract_rim_oargb(const sh4der_refract_params_t *p, float nv_z) {
    const float edge = shz_saturatef(1.0f - shz_fabsf(nv_z));
    const float f = (p->rim_power <= 1) ? edge : shz_powif(edge, p->rim_power);
    const float s = shz_saturatef(f * p->rim_strength);
    const uint32_t r = (uint32_t)((float)((p->rim_rgb >> 16) & 0xFFu) * s + 0.5f);
    const uint32_t g = (uint32_t)((float)((p->rim_rgb >> 8) & 0xFFu) * s + 0.5f);
    const uint32_t b = (uint32_t)((float)(p->rim_rgb & 0xFFu) * s + 0.5f);

    return (r << 16) | (g << 8) | b;
}

#ifdef _arch_dreamcast
#include <dc/pvr.h>

/** \brief Build a translucent PVR header sampling the backbuffer RTT with Fresnel oargb rim. */
static inline void sh4der_refract_mesh_cxt(pvr_poly_cxt_t *cxt,
                                           pvr_ptr_t scene_rtt,
                                           int tex_w,
                                           int tex_h) {
    pvr_poly_cxt_txr(cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED,
                     tex_w, tex_h, scene_rtt, PVR_FILTER_BILINEAR);
    cxt->gen.culling = PVR_CULLING_CCW;
    cxt->gen.specular = PVR_SPECULAR_ENABLE;
    cxt->depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt->depth.write = PVR_DEPTHWRITE_ENABLE;
    cxt->blend.src = PVR_BLEND_SRCALPHA;
    cxt->blend.dst = PVR_BLEND_INVSRCALPHA;
    cxt->txr.env = PVR_TXRENV_MODULATE;
    cxt->txr.uv_clamp = PVR_UVCLAMP_UV;
}
#endif

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_REFRACT_MESH_H */
