/* SH4DER-PVR demo: what the PVR hacks disc's scenes share, no KallistiOS in it

   demo/pvrhacks/ph_common.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   The screen and camera constants, the colour helpers and the strip order of a convex polygon. */

#ifndef PH_COMMON_H
#define PH_COMMON_H

#include <stdint.h>
#include "sh4der_core.h"

#define PH_CMD_VERTEX   0xe0000000u         /* PVR_CMD_VERTEX, spelled out so a host build needs no KallistiOS */
#define PH_FOCAL        600.0f              /* pixels: about 56 degrees across the 640-pixel screen */
#define PH_BG_Z         0.0001f             /* KallistiOS's background plane depth */
#define PH_PI           3.14159265f
#define PH_POLY_N_MAX   8u                  /* corners of a polygon at most (a clipped pentagon has 6) */

/* a colour times k, each channel held in 0 .. 255, opaque */
static inline uint32_t ph_shade(uint32_t rgb, float k) {
    const float r = (float)((rgb >> 16) & 255u) * k, g = (float)((rgb >> 8) & 255u) * k, b = (float)(rgb & 255u) * k;

    return 0xff000000u | ((uint32_t)sh4der_clamp_(r, 0.0f, 255.0f) << 16) | ((uint32_t)sh4der_clamp_(g, 0.0f, 255.0f) << 8) | (uint32_t)sh4der_clamp_(b, 0.0f, 255.0f);
}

/* a share t of the way from colour a to colour b (no alpha) */
static inline uint32_t ph_mix(uint32_t a, uint32_t b, float t) {
    const float r = sh4der_lerp_((float)((a >> 16) & 255u), (float)((b >> 16) & 255u), t);
    const float g = sh4der_lerp_((float)((a >> 8) & 255u), (float)((b >> 8) & 255u), t);
    const float c = sh4der_lerp_((float)(a & 255u), (float)(b & 255u), t);

    return ((uint32_t)(r + 0.5f) << 16) | ((uint32_t)(g + 0.5f) << 8) | (uint32_t)(c + 0.5f);
}

/* a convex polygon in a vertex list: its first corner, its corner count and its pass */
typedef struct { uint16_t off; uint8_t n, pass; } ph_poly_t;

/* 0 .. 1 with no jolt at either end */
static inline void ph_smooth_(float x, float *out) { x = sh4der_sat_(x); *out = x * x * (3.0f - 2.0f * x); }

/* a convex polygon's corners as one strip: 0, 1, n-1, 2, n-2 .. (filled by ph_strip_init) */
static uint16_t ph_strip[PH_POLY_N_MAX + 1u][PH_POLY_N_MAX];

static inline void ph_strip_init(void) {
    unsigned n, i;

    for (n = 1; n <= PH_POLY_N_MAX; n++) {
        unsigned lo = 1u, hi = n - 1u;

        ph_strip[n][0] = 0u;
        for (i = 1; i < n; i++) ph_strip[n][i] = (uint16_t)((i & 1u) ? lo++ : hi--);
    }
}

#endif /* PH_COMMON_H */
