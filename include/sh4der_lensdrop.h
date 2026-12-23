/*
   SH4DER-PVR: screen-space lens droplet & sliding water streak emitter

   sh4der_lensdrop.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   RECOMMENDED
   Start with: cycle_s = 3.2f, hold_frac = 0.35f, slide_speed = 0.22f, refract_scale = 0.014f,
               min_radius_px = 4.0f, max_radius_px = 14.0f, count = 16..24, wetness = 1.0f.
   Cost:       0 KB extra VRAM (stateless hash evaluation, reuses existing frame target if
               refracting or untextured alpha quad highlights). Zero persistent droplet array.
   Do:         scale `wetness` smoothly with rain exposure and submit quads in PVR_LIST_TR_POLY.
   Do not:     exceed 32 active droplets per frame on 30 fps scenes with post-process passes.
   Wiki page:  wiki/effects/lensdrop.md
*/

#ifndef SH4DER_LENSDROP_H
#define SH4DER_LENSDROP_H

#include <stdint.h>
#include <sh4zam/shz_scalar.h>

#ifdef __cplusplus
extern "C" {
#endif

/** \brief Configuration for stateless screen-space lens droplets and sliding streaks. */
typedef struct sh4der_lensdrop_cfg {
    float cycle_s;        /**< \brief Full droplet lifetime cycle in seconds. */
    float hold_frac;      /**< \brief Fraction of cycle spent stationary before sliding [0, 1). */
    float slide_speed;    /**< \brief Downward screen-height fraction per second while sliding. */
    float refract_scale;  /**< \brief Peak UV refraction offset magnitude. */
    float min_radius_px;  /**< \brief Minimum droplet radius in pixels. */
    float max_radius_px;  /**< \brief Maximum droplet radius in pixels. */
    float screen_w;       /**< \brief Viewport width in pixels (e.g. 640.0f). */
    float screen_h;       /**< \brief Viewport height in pixels (e.g. 480.0f). */
    uint32_t count;       /**< \brief Active droplet slot count (recommended <= 32). */
    float wetness;        /**< \brief Global visibility/intensity multiplier [0, 1]. */
} sh4der_lensdrop_cfg_t;

/** \brief Evaluated screen-space droplet geometry and refraction offset. */
typedef struct sh4der_lensdrop_drop {
    float x;              /**< \brief Screen-space centre X (pixels). */
    float y;              /**< \brief Screen-space centre Y (pixels). */
    float radius_px;      /**< \brief Current droplet radius (pixels). */
    float du;             /**< \brief Screen UV refraction offset U. */
    float dv;             /**< \brief Screen UV refraction offset V. */
    float alpha;          /**< \brief Envelope alpha [0, 1] scaled by wetness. */
    float streak_len_px;  /**< \brief Trailing water streak length above droplet (pixels). */
} sh4der_lensdrop_drop_t;

/** \brief Deterministic integer hash to [0, 1). */
static inline float sh4der_lensdrop_hash01_(uint32_t x) {
    x ^= x >> 16u;
    x *= 0x7FEB352Du;
    x ^= x >> 15u;
    x *= 0x846CA68Bu;
    x ^= x >> 16u;
    return (float)(x & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

/** \brief Evaluate one stateless lens droplet slot for the given frame time. */
static inline void sh4der_lensdrop_eval(const sh4der_lensdrop_cfg_t *cfg,
                                        uint32_t index,
                                        float time_s,
                                        sh4der_lensdrop_drop_t *out) {
    const float hx = sh4der_lensdrop_hash01_(index * 5u + 1u);
    const float hy = sh4der_lensdrop_hash01_(index * 5u + 2u);
    const float hr = sh4der_lensdrop_hash01_(index * 5u + 3u);
    const float hp = sh4der_lensdrop_hash01_(index * 5u + 4u);
    const float hu = sh4der_lensdrop_hash01_(index * 5u + 5u);
    const float cycle = shz_fmaxf(cfg->cycle_s, 0.25f);
    const float hold = shz_clampf(cfg->hold_frac, 0.05f, 0.90f);
    const float wet = shz_clampf(cfg->wetness, 0.0f, 1.0f);

    const float raw_phase = shz_fmaf(time_s, shz_invf(cycle), hp);
    const float age = raw_phase - shz_floorf(raw_phase);
    const float slide_span = shz_fmaxf(1.0f - hold, 0.05f);
    const float inv_slide = shz_invf(slide_span);
    const float radius = shz_lerpf(cfg->min_radius_px, cfg->max_radius_px, hr);
    const float r_norm = shz_lerpf(0.55f, 1.0f, hr);

    float env;
    float slide_t = 0.0f;

    if (age < 0.10f) {
        env = age * 10.0f;
    } else if (age <= hold) {
        env = 1.0f;
    } else {
        slide_t = shz_clampf((age - hold) * inv_slide, 0.0f, 1.0f);
        env = 1.0f - slide_t;
    }

    const float slide_s = slide_t * slide_span * cycle;
    const float slide_px = shz_fmaf(slide_s, cfg->slide_speed * cfg->screen_h, 0.0f);
    const float base_y = hy * cfg->screen_h * 0.85f;
    const float alpha = shz_clampf(env * wet, 0.0f, 1.0f);
    const float dir_u = shz_fmaf(hu, 2.0f, -1.0f);
    const float ref_amp = cfg->refract_scale * r_norm * alpha;

    out->x = shz_lerpf(radius, shz_fmaxf(cfg->screen_w - radius, radius), hx);
    out->y = shz_clampf(base_y + slide_px, radius, cfg->screen_h + radius);
    out->radius_px = radius * shz_lerpf(0.85f, 1.0f, shz_clampf(env, 0.0f, 1.0f));
    out->du = dir_u * ref_amp;
    out->dv = ref_amp;
    out->alpha = alpha;
    out->streak_len_px = (slide_t > 0.0f)
        ? shz_fmaf(slide_px, 0.45f, radius * 0.5f)
        : 0.0f;
}

#ifdef _arch_dreamcast
#include <dc/pvr.h>

/** \brief Build a translucent PVR context for lens droplet quads (depth write off). */
static inline void sh4der_lensdrop_cxt(pvr_poly_cxt_t *cxt) {
    pvr_poly_cxt_col(cxt, PVR_LIST_TR_POLY);
    cxt->gen.culling = PVR_CULLING_NONE;
    cxt->depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt->depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt->blend.src = PVR_BLEND_SRCALPHA;
    cxt->blend.dst = PVR_BLEND_INVSRCALPHA;
}
#endif

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_LENSDROP_H */
