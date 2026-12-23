/*
   SH4DER-PVR: foliage wind sway, actor bend spheres, and near/far aiming fade

   sh4der_foliage.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   RECOMMENDED
   Start with: wind_amp = 0.08f, wind_freq = {0.75f, 0.55f}, push = 0.35f with actor sphere
               radius = 0.90f, far_start = 16.0f, far_end = 26.0f,
               near_clear = 0.35f, near_solid = 1.10f (during first-person aiming).
   Cost:       0 KB VRAM, ~0.8 ms SH-4 for 1,500 grass vertices.
   Do:         pack grass strips with flex = 0.0f at the root and flex = 1.0f at the tip;
               stream output positions straight into ksma_sqsend / ksma_strips.
   Do not:     bend rooted vertices (flex == 0) or leave near-camera fade off during FPV
               aiming.
   Wiki page:  wiki/effects/foliage.md
*/

/** \file    sh4der_foliage.h
    \brief   Displace grass, fern, or brush vertices with global wind sway, up to four actor
             repulsion bend spheres, and combined far-distance plus near-camera aiming fade.

    FORMULAS. For each vertex `v` with base position `pos[3]` and `flex` (0 = rooted, 1 = tip):
      wind = sin(wind_phase + dot(pos.xz, wind_freq)) * wind_amp * flex
      out.x += wind_dir.x * wind
      out.z += wind_dir.z * wind
    For each active bend sphere `s` (`pos, inv_r2, push`):
      d = base - sphere_pos;  t = clamp01(1 - (d.d) * inv_r2) * flex * push
      out.xz += normalize_xz(d) * t;  out.y -= t * 0.45
    Alpha fade multiplies far-distance fade (`far_start .. far_end`) by near-camera fade
    (`near_clear .. near_solid`) so tall blades never block first-person aiming.

    Inputs:
      - `in_vtx`: `const sh4der_foliage_vtx_t *`, 4-byte aligned.
      - `params`: `const sh4der_foliage_params_t *`, 4-byte aligned.
      - `out_pos`: `float (*)[3]`, 4-byte aligned.
      - `out_alpha`: optional `float *` (0..1), 4-byte aligned (NULL skips alpha output).
    Overwrites: `count` positions (and optional alphas). Does not touch XMTRX or FPSCR.
    Error bound: `shz_sinf` gives ~1e-3 max error on wind offset; matches `_c` within 0.005 m.
    Bit-identical to `_c`: NO (uses `shz_sinf` and `shz_inv_sqrtf_fsrra`).
    No allocation, no globals. Portable C11; test is `test/foliage_test.c`.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_FOLIAGE_H
#define SH4DER_FOLIAGE_H

#include <stddef.h>
#include <stdint.h>

#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Limits and defaults
    @{ */
#define SH4DER_FOLIAGE_MAX_SPHERES  4u     /**< \brief Maximum actor bend spheres per batch. */
#define SH4DER_FOLIAGE_BEND_DROP    0.45f  /**< \brief Vertical drop ratio when flattened. */
#define SH4DER_FOLIAGE_EPS2         1e-5f  /**< \brief Floor for safe XZ normalise. */
/** @} */

/** \brief One packed foliage vertex. */
typedef struct sh4der_foliage_vtx {
    float pos[3];       /**< \brief Rest-pose world/local position. */
    float flex;         /**< \brief Flexibility weight (0 = root, 1 = blade tip). */
} sh4der_foliage_vtx_t;

/** \brief One actor/object repulsion sphere that flattens nearby blades. */
typedef struct sh4der_foliage_sphere {
    float pos[3];       /**< \brief Sphere centre. */
    float inv_r2;       /**< \brief Precomputed 1 / (radius * radius). */
    float push;         /**< \brief Peak horizontal displacement in metres. */
} sh4der_foliage_sphere_t;

/** \brief Global wind, bend-sphere, and fade parameters for one foliage batch. */
typedef struct sh4der_foliage_params {
    float wind_phase;
    float wind_amp;
    float wind_dir[2];
    float wind_freq[2];
    float cam_pos[3];
    float far_start;
    float far_inv_span;
    float near_clear;
    float near_inv_span;
    unsigned sphere_count;
    sh4der_foliage_sphere_t spheres[SH4DER_FOLIAGE_MAX_SPHERES];
} sh4der_foliage_params_t;

/** \brief Plain-C reference batch for host tests. */
static inline void sh4der_foliage_batch_c(float (*SHZ_RESTRICT out_pos)[3],
                                          float *SHZ_RESTRICT out_alpha,
                                          const sh4der_foliage_vtx_t *SHZ_RESTRICT in_vtx,
                                          size_t count,
                                          const sh4der_foliage_params_t *p) {
    size_t i;
    unsigned s;

    for (i = 0u; i < count; i++) {
        const float bx = in_vtx[i].pos[0];
        const float by = in_vtx[i].pos[1];
        const float bz = in_vtx[i].pos[2];
        const float flex = in_vtx[i].flex;
        float px = bx;
        float py = by;
        float pz = bz;

        if (flex > 0.0f) {
            const float ph = p->wind_phase + bx * p->wind_freq[0] + bz * p->wind_freq[1];
            const float sway = (float)__builtin_sin((double)ph) * p->wind_amp * flex;

            px += p->wind_dir[0] * sway;
            pz += p->wind_dir[1] * sway;
            for (s = 0u; s < p->sphere_count && s < SH4DER_FOLIAGE_MAX_SPHERES; s++) {
                const sh4der_foliage_sphere_t *sp = &p->spheres[s];
                const float dx = bx - sp->pos[0];
                const float dy = by - sp->pos[1];
                const float dz = bz - sp->pos[2];
                const float d2 = dx * dx + dy * dy + dz * dz;
                float t = 1.0f - d2 * sp->inv_r2;

                if (t <= 0.0f) {
                    continue;
                }
                if (t > 1.0f) {
                    t = 1.0f;
                }
                t *= flex * sp->push;
                {
                    const float h2 = dx * dx + dz * dz;

                    if (h2 > SH4DER_FOLIAGE_EPS2) {
                        const float inv_h = 1.0f / (float)__builtin_sqrt((double)h2);

                        px += dx * inv_h * t;
                        pz += dz * inv_h * t;
                    }
                    py -= t * SH4DER_FOLIAGE_BEND_DROP;
                }
            }
        }
        out_pos[i][0] = px;
        out_pos[i][1] = py;
        out_pos[i][2] = pz;
        if (out_alpha != NULL) {
            const float cx = bx - p->cam_pos[0];
            const float cy = by - p->cam_pos[1];
            const float cz = bz - p->cam_pos[2];
            const float dist = (float)__builtin_sqrt((double)(cx * cx + cy * cy + cz * cz));
            float a_far = 1.0f;
            float a_near = 1.0f;

            if (p->far_inv_span > 0.0f) {
                a_far = 1.0f - (dist - p->far_start) * p->far_inv_span;
                a_far = a_far < 0.0f ? 0.0f : (a_far > 1.0f ? 1.0f : a_far);
            }
            if (p->near_inv_span > 0.0f) {
                a_near = (dist - p->near_clear) * p->near_inv_span;
                a_near = a_near < 0.0f ? 0.0f : (a_near > 1.0f ? 1.0f : a_near);
            }
            out_alpha[i] = a_far * a_near;
        }
    }
}

/** \brief Fast SH-4 batch computing foliage sway, bend spheres, and fade alpha. */
static inline void sh4der_foliage_batch(float (*SHZ_RESTRICT out_pos)[3],
                                        float *SHZ_RESTRICT out_alpha,
                                        const sh4der_foliage_vtx_t *SHZ_RESTRICT in_vtx,
                                        size_t count,
                                        const sh4der_foliage_params_t *p) {
    const unsigned sc = p->sphere_count < SH4DER_FOLIAGE_MAX_SPHERES
                            ? p->sphere_count
                            : SH4DER_FOLIAGE_MAX_SPHERES;
    size_t i;
    unsigned s;

    for (i = 0u; i < count; i++) {
        const float bx = in_vtx[i].pos[0];
        const float by = in_vtx[i].pos[1];
        const float bz = in_vtx[i].pos[2];
        const float flex = in_vtx[i].flex;
        float px = bx;
        float py = by;
        float pz = bz;

        if (flex > 0.0f) {
            const float ph = p->wind_phase + bx * p->wind_freq[0] + bz * p->wind_freq[1];
            const float sway = shz_sinf(ph) * p->wind_amp * flex;

            px = shz_fmaf(p->wind_dir[0], sway, px);
            pz = shz_fmaf(p->wind_dir[1], sway, pz);
            for (s = 0u; s < sc; s++) {
                const sh4der_foliage_sphere_t *sp = &p->spheres[s];
                const float dx = bx - sp->pos[0];
                const float dy = by - sp->pos[1];
                const float dz = bz - sp->pos[2];
                const float d2 = shz_dot6f(dx, dy, dz, dx, dy, dz);
                float t = shz_saturatef(1.0f - d2 * sp->inv_r2);

                if (t <= 0.0f) {
                    continue;
                }
                t *= flex * sp->push;
                {
                    const float h2 = shz_fmaf(dx, dx, dz * dz);

                    if (h2 > SH4DER_FOLIAGE_EPS2) {
                        const float inv_h = shz_inv_sqrtf_fsrra(h2);

                        px = shz_fmaf(dx * inv_h, t, px);
                        pz = shz_fmaf(dz * inv_h, t, pz);
                    }
                    py = shz_fmaf(-t, SH4DER_FOLIAGE_BEND_DROP, py);
                }
            }
        }
        out_pos[i][0] = px;
        out_pos[i][1] = py;
        out_pos[i][2] = pz;
        if (out_alpha != NULL) {
            const float cx = bx - p->cam_pos[0];
            const float cy = by - p->cam_pos[1];
            const float cz = bz - p->cam_pos[2];
            const float d2 = shz_dot6f(cx, cy, cz, cx, cy, cz);
            const float dist = (d2 > 0.0f) ? (d2 * shz_inv_sqrtf_fsrra(d2)) : 0.0f;
            float a_far = 1.0f;
            float a_near = 1.0f;

            if (p->far_inv_span > 0.0f) {
                a_far = shz_saturatef(1.0f - (dist - p->far_start) * p->far_inv_span);
            }
            if (p->near_inv_span > 0.0f) {
                a_near = shz_saturatef((dist - p->near_clear) * p->near_inv_span);
            }
            out_alpha[i] = a_far * a_near;
        }
    }
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_FOLIAGE_H */
