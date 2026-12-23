/*
   SH4DER-PVR: unified 64-entry ring-buffer surface decal projector

   sh4der_decal.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   RECOMMENDED
   Start with: 64-entry ring buffer, 128x128 ARGB4444 decal atlas (16 KB VRAM),
               normal_offset = 0.005f m, fade_tail_s = 2.0f s, lifetime_s = 12.0f..20.0f.
   Cost:       16 KB VRAM, ~4 KB RAM, <0.3 ms fill-rate at 640x480.
   Do:         draw in PVR_LIST_TR_POLY with PVR_DEPTHCMP_GEQUAL and PVR_DEPTHWRITE_DISABLE;
               stream quads through ksma_sqsend.
   Do not:     allocate decals per frame or use a zero normal offset (causes Z-fighting).
   Wiki page:  wiki/effects/decal.md
*/

#ifndef SH4DER_DECAL_H
#define SH4DER_DECAL_H

#include <stddef.h>
#include <stdint.h>

#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SH4DER_DECAL_MAX           64u
#define SH4DER_DECAL_NORMAL_OFFSET 0.005f
#define SH4DER_DECAL_FADE_TAIL_S   2.0f

/** \brief One active surface-aligned decal quad in the ring buffer. */
typedef struct sh4der_decal {
    float corners[4][3];    /**< \brief World-space quad corners (offset along normal). */
    float life_left;        /**< \brief Remaining lifetime in seconds (0 = inactive). */
    float fade_tail_s;      /**< \brief Seconds over which alpha fades to zero. */
    uint8_t tile;           /**< \brief Sub-tile index in the caller's decal atlas. */
    uint8_t pad[3];
    uint32_t rgb;           /**< \brief Base RGB tint (0x00RRGGBB). */
} sh4der_decal_t;

/** \brief Fixed-size ring buffer pool of up to 64 surface decals. */
typedef struct sh4der_decal_pool {
    sh4der_decal_t items[SH4DER_DECAL_MAX];
    uint32_t cursor;
} sh4der_decal_pool_t;

/** \brief Clear the decal pool. */
static inline void sh4der_decal_pool_init(sh4der_decal_pool_t *pool) {
    uint32_t i;

    pool->cursor = 0u;
    for (i = 0u; i < SH4DER_DECAL_MAX; i++) {
        pool->items[i].life_left = 0.0f;
        pool->items[i].fade_tail_s = SH4DER_DECAL_FADE_TAIL_S;
        pool->items[i].tile = 0u;
        pool->items[i].rgb = 0x00FFFFFFu;
    }
}

/** \brief Stamp a surface-aligned square decal into the next ring slot. */
static inline void sh4der_decal_stamp(sh4der_decal_pool_t *pool,
                                      const float pos[3],
                                      const float normal[3],
                                      float half_size,
                                      float lifetime_s,
                                      uint8_t tile,
                                      uint32_t rgb) {
    sh4der_decal_t *d = &pool->items[pool->cursor];
    const float ref_up[3] = {
        shz_fabsf(normal[1]) < 0.9f ? 0.0f : 1.0f,
        shz_fabsf(normal[1]) < 0.9f ? 1.0f : 0.0f,
        0.0f
    };
    float tx = ref_up[1] * normal[2] - ref_up[2] * normal[1];
    float ty = ref_up[2] * normal[0] - ref_up[0] * normal[2];
    float tz = ref_up[0] * normal[1] - ref_up[1] * normal[0];
    const float t_len2 = shz_dot6f(tx, ty, tz, tx, ty, tz);
    const float inv_t = t_len2 > 1e-6f ? shz_inv_sqrtf_fsrra(t_len2) : 0.0f;
    float bx, by, bz;
    float cx, cy, cz;

    tx *= inv_t * half_size;
    ty *= inv_t * half_size;
    tz *= inv_t * half_size;
    bx = (normal[1] * tz - normal[2] * ty);
    by = (normal[2] * tx - normal[0] * tz);
    bz = (normal[0] * ty - normal[1] * tx);
    cx = shz_fmaf(normal[0], SH4DER_DECAL_NORMAL_OFFSET, pos[0]);
    cy = shz_fmaf(normal[1], SH4DER_DECAL_NORMAL_OFFSET, pos[1]);
    cz = shz_fmaf(normal[2], SH4DER_DECAL_NORMAL_OFFSET, pos[2]);

    d->corners[0][0] = cx - tx - bx;
    d->corners[0][1] = cy - ty - by;
    d->corners[0][2] = cz - tz - bz;
    d->corners[1][0] = cx + tx - bx;
    d->corners[1][1] = cy + ty - by;
    d->corners[1][2] = cz + tz - bz;
    d->corners[2][0] = cx - tx + bx;
    d->corners[2][1] = cy - ty + by;
    d->corners[2][2] = cz - tz + bz;
    d->corners[3][0] = cx + tx + bx;
    d->corners[3][1] = cy + ty + by;
    d->corners[3][2] = cz + tz + bz;
    d->life_left = lifetime_s > 0.0f ? lifetime_s : 0.0f;
    d->fade_tail_s = SH4DER_DECAL_FADE_TAIL_S;
    d->tile = tile;
    d->rgb = rgb & 0x00FFFFFFu;
    pool->cursor = (pool->cursor + 1u) % SH4DER_DECAL_MAX;
}

/** \brief Advance lifetimes by dt seconds and return active decal count. */
static inline uint32_t sh4der_decal_step(sh4der_decal_pool_t *pool, float dt) {
    uint32_t i;
    uint32_t active = 0u;

    for (i = 0u; i < SH4DER_DECAL_MAX; i++) {
        if (pool->items[i].life_left > 0.0f) {
            pool->items[i].life_left = shz_fmaxf(pool->items[i].life_left - dt, 0.0f);
            if (pool->items[i].life_left > 0.0f) {
                active++;
            }
        }
    }
    return active;
}

/** \brief Compute packed ARGB colour with smooth fade over the last fade_tail_s seconds. */
static inline uint32_t sh4der_decal_argb(const sh4der_decal_t *d) {
    float a = 1.0f;
    uint32_t ab;

    if (d->life_left <= 0.0f) {
        return 0u;
    }
    if (d->fade_tail_s > 0.0f && d->life_left < d->fade_tail_s) {
        a = shz_saturatef(d->life_left * shz_invf(d->fade_tail_s));
    }
    ab = (uint32_t)(a * 255.0f + 0.5f);
    return (ab << 24) | d->rgb;
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_DECAL_H */
