/*
   SH4DER-PVR: camera-wrapped 3D rain, snow, and petal volume emitter

   sh4der_rain.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   RECOMMENDED
   Start with: half_xz = 1.25f, height_y = 5.0f, vel_y = -6.0f, streak_len = 0.18f,
               streak_width = 0.008f, count = 96..160 for dense rain streaks;
               half_xz = 3.5f, vel_y = -0.8f, sway_amp = 0.35f, count = 128..205 for petals/snow.
   Cost:       0 KB VRAM (untextured alpha ribbons), zero persistent particle RAM array.
   Do:         submit quads directly to PVR_LIST_TR_POLY via ksma_sqsend with depth write off.
   Do not:     exceed 256 active particles per frame on low-budget scenes.
   Wiki page:  wiki/effects/rain.md
*/

#ifndef SH4DER_RAIN_H
#define SH4DER_RAIN_H

#include <stdint.h>
#include <sh4zam/shz_scalar.h>
#include <sh4zam/shz_trig.h>
#include <sh4zam/shz_vector.h>

#ifdef __cplusplus
extern "C" {
#endif

/** \brief Configuration for a camera-wrapped toroidal particle volume. */
typedef struct sh4der_rain_cfg {
    float half_xz;       /**< \brief Half-extent of camera wrap box on X and Z (metres). */
    float height_y;      /**< \brief Full vertical wrap span around camera Y (metres). */
    float vel_x;         /**< \brief Constant drift velocity X (m/s). */
    float vel_y;         /**< \brief Constant fall velocity Y (m/s, negative downward). */
    float vel_z;         /**< \brief Constant drift velocity Z (m/s). */
    float streak_len;    /**< \brief Ribbon length along motion direction (metres). */
    float streak_width;  /**< \brief Ribbon width perpendicular to view ray (metres). */
    float sway_amp;      /**< \brief Sinusoidal lateral sway amplitude (metres). */
    float sway_freq;     /**< \brief Sinusoidal sway frequency (rad/s). */
    uint32_t count;      /**< \brief Active particle count (recommended <= 256). */
    uint32_t argb;       /**< \brief Base vertex tint (0xAARRGGBB). */
} sh4der_rain_cfg_t;

/** \brief Evaluated camera-facing particle ribbon geometry. */
typedef struct sh4der_rain_particle {
    shz_vec3_t head;
    shz_vec3_t tail;
    shz_vec3_t right;
    uint32_t argb;
} sh4der_rain_particle_t;

/** \brief Deterministic integer hash to [0, 1). */
static inline float sh4der_rain_hash01_(uint32_t x) {
    x ^= x >> 16u;
    x *= 0x7FEB352Du;
    x ^= x >> 15u;
    x *= 0x846CA68Bu;
    x ^= x >> 16u;
    return (float)(x & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

/** \brief Wrap `val` into `[center - half, center + half)` using SH4ZAM floor. */
static inline float sh4der_rain_wrap_(float val, float center, float half) {
    const float span = half * 2.0f;

    if (span <= 1e-4f) {
        return center;
    }
    const float rel = (val - (center - half)) * shz_invf(span);
    const float frac = rel - shz_floorf(rel);

    return shz_fmaf(frac, span, center - half);
}

/** \brief Evaluate one stateless, camera-wrapped particle ribbon for the current frame. */
static inline void sh4der_rain_eval_particle(const sh4der_rain_cfg_t *cfg,
                                             uint32_t index,
                                             shz_vec3_t cam_pos,
                                             float time_s,
                                             sh4der_rain_particle_t *out) {
    const float hx = sh4der_rain_hash01_(index * 3u + 1u);
    const float hy = sh4der_rain_hash01_(index * 3u + 2u);
    const float hz = sh4der_rain_hash01_(index * 3u + 3u);
    const float span_xz = cfg->half_xz * 2.0f;
    const float half_y = cfg->height_y * 0.5f;
    float px = shz_fmaf(hx, span_xz, shz_fmaf(cfg->vel_x, time_s, 0.0f));
    float py = shz_fmaf(hy, cfg->height_y, shz_fmaf(cfg->vel_y, time_s, 0.0f));
    float pz = shz_fmaf(hz, span_xz, shz_fmaf(cfg->vel_z, time_s, 0.0f));

    if (cfg->sway_amp > 0.0f) {
        const float phase = shz_fmaf(time_s, cfg->sway_freq, hx * 6.2831853f);
        const shz_sincos_t sc = shz_sincosf(phase);

        px = shz_fmaf(sc.sin, cfg->sway_amp, px);
        pz = shz_fmaf(sc.cos, cfg->sway_amp, pz);
    }
    px = sh4der_rain_wrap_(px, cam_pos.x, cfg->half_xz);
    py = sh4der_rain_wrap_(py, cam_pos.y, half_y);
    pz = sh4der_rain_wrap_(pz, cam_pos.z, cfg->half_xz);

    const shz_vec3_t head = shz_vec3_init(px, py, pz);
    const shz_vec3_t vel = shz_vec3_init(cfg->vel_x, cfg->vel_y, cfg->vel_z);
    const float vlen2 = shz_vec3_magnitude_sqr(vel);
    const shz_vec3_t vdir = (vlen2 > 1e-6f)
        ? shz_vec3_scale(vel, shz_inv_sqrtf(vlen2))
        : shz_vec3_init(0.0f, -1.0f, 0.0f);
    const shz_vec3_t to_cam = shz_vec3_sub(cam_pos, head);
    const shz_vec3_t cross = shz_vec3_cross(vdir, to_cam);
    const float clen2 = shz_vec3_magnitude_sqr(cross);
    const shz_vec3_t right_dir = (clen2 > 1e-6f)
        ? shz_vec3_scale(cross, shz_inv_sqrtf(clen2))
        : shz_vec3_init(1.0f, 0.0f, 0.0f);

    out->head = head;
    out->tail = shz_vec3_sub(head, shz_vec3_scale(vdir, cfg->streak_len));
    out->right = shz_vec3_scale(right_dir, cfg->streak_width * 0.5f);
    out->argb = cfg->argb;
}

#ifdef _arch_dreamcast
#include <dc/pvr.h>

/** \brief Build a translucent untextured PVR header for streak/petal ribbons. */
static inline void sh4der_rain_cxt(pvr_poly_cxt_t *cxt) {
    pvr_poly_cxt_col(cxt, PVR_LIST_TR_POLY);
    cxt->gen.culling = PVR_CULLING_NONE;
    cxt->depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt->depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt->blend.src = PVR_BLEND_SRCALPHA;
    cxt->blend.dst = PVR_BLEND_INVSRCALPHA;
}
#endif

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_RAIN_H */
