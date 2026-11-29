/* SH4DER-PVR: vertex colours from a small palette and two light bytes (thin forward to SH4ZAM-DCE shz_dce_colour.h)

   include/sh4der_colour.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE. Dreamcast math & cache helpers: SH4ZAM, Copyright (C) 2025, 2026 Falco Girgis (MIT).

   RECOMMENDED (from the wiki ledger; wiki/limits/header-recommended.md)
   Start with: one sh4der_colour_pal_t a palette entry (8 bytes, 64 entries = 512 bytes, 16 cache lines), made with
               sh4der_colour_pal_build when the light or the palette changes; then sh4der_colour_models a run of vertices
               (palette entry, occlusion byte, sun byte each) into ARGB8888, out on 32 bytes so each line is taken with
               MOVCA and not read from RAM. The ground: sh4der_colour_ground (two 256-entry tables, an add a vertex).
   Cost:       not measured. Tanaka-san's console spike is demo/psm/sqbench/sqcol_spike.c. It replaces two 64 KB tables
               (psm_frame_t's mlut_a, mlut_s) that thrash the 16 KB operand cache when they sit 64 KB apart.
   Status:     ADVISED; to prove: the shadow demo's short run with PSM_COLOUR_PAL on and off (co, on a still camera and a
               turn), on a console
   Do:         rebuild the palette when amb, sunc or the palette changes; keep the output 32-byte aligned
   Do not:     expect the same bytes as two separately rounded tables: within 2 of 255 a channel of the float sum
               (test/colour_test.c counts it); sh4der_colour_ground is bit for bit the table add
   Maturity:   PROTOTYPE v0.1 (backed by third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_colour.h, Tanaka-san's, host
               tested there: third_party/sh4zam-dce/tests/host/colour_test.c); NOT RUN on a console
   Needs:      SH4ZAM-DCE (<sh4zam_dce/shz_dce_colour.h>) and SH4ZAM. Define SH4DER_CORE_NO_SH4ZAM for the plain C host
               form, the same arithmetic as SH4ZAM-DCE's _c references.

   colour = albedo x (ambient x a + sun x d), a and d bytes 0 .. 255: the palette entry holds round(255 x albedo x ambient)
   and round(255 x albedo x sun) a channel, and the colour is (pa x a + ps x d + 128) / 256, held at 255.

   Version: v0.1
   The effect: nothing on screen (vertex colours within 2 of 255 a channel of the float form). Fewer cache misses.
   Developed for: the shadow demo's model colours with baked occlusion (demo/psm/psm_scene.h, PSM_COLOUR_PAL).
   Use it for: thousands of lit vertices a frame from a small palette.

   \author Jilted Valkyrie
*/

#ifndef SH4DER_COLOUR_H
#define SH4DER_COLOUR_H

#ifndef SH4DER_CORE_NO_SH4ZAM

#include <sh4zam_dce/shz_dce_colour.h>

typedef shz_dce_colour_pal_t sh4der_colour_pal_t;

#define sh4der_colour_rgb_add      shz_dce_colour_rgb_add
#define sh4der_colour_pal_build    shz_dce_colour_pal_build
#define sh4der_colour_eval_one     shz_dce_colour_eval_one
#define sh4der_colour_ground       shz_dce_colour_ground
#define sh4der_colour_ground_c     shz_dce_colour_ground_c
#define sh4der_colour_models       shz_dce_colour_models
#define sh4der_colour_models_c     shz_dce_colour_models_c

#else /* SH4DER_CORE_NO_SH4ZAM: the plain C host form, SH4ZAM-DCE's _c references written without SH4ZAM's headers */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** \brief One palette entry, pre-multiplied by the light: ambient (ar, ag, ab) and sun (sr, sg, sb), 0 .. 255. 8 bytes. */
typedef struct sh4der_colour_pal {
    uint8_t ar, ag, ab, pad0;
    uint8_t sr, sg, sb, pad1;
} sh4der_colour_pal_t;

typedef char sh4der_colour_chk_pal_[sizeof(sh4der_colour_pal_t) == 8u ? 1 : -1];

/** \brief a + b a channel, each held at 255; alpha 255. */
static inline uint32_t sh4der_colour_rgb_add(uint32_t a, uint32_t b) {
    uint32_t rb = (a & 0x00ff00ffu) + (b & 0x00ff00ffu);
    uint32_t g  = (a & 0x0000ff00u) + (b & 0x0000ff00u);

    rb |= ((rb >> 8) & 0x00010001u) * 0xffu;
    g  |= ((g  >> 8) & 0x00000100u) * 0xffu;
    return 0xff000000u | (rb & 0x00ff00ffu) | (g & 0x0000ff00u);
}

static inline float sh4der_colour_clamp01_(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }

/** \brief n palette entries from albedos pal[n][3], the ambient light amb[3] and the sun's sunc[3]. */
static inline void sh4der_colour_pal_build(sh4der_colour_pal_t *dst, const float (*pal)[3], size_t n, const float amb[3], const float sunc[3]) {
    size_t k;

    for (k = 0u; k < n; k++) {
        dst[k].ar = (uint8_t)(sh4der_colour_clamp01_(pal[k][0] * amb[0]) * 255.0f + 0.5f);
        dst[k].ag = (uint8_t)(sh4der_colour_clamp01_(pal[k][1] * amb[1]) * 255.0f + 0.5f);
        dst[k].ab = (uint8_t)(sh4der_colour_clamp01_(pal[k][2] * amb[2]) * 255.0f + 0.5f);
        dst[k].sr = (uint8_t)(sh4der_colour_clamp01_(pal[k][0] * sunc[0]) * 255.0f + 0.5f);
        dst[k].sg = (uint8_t)(sh4der_colour_clamp01_(pal[k][1] * sunc[1]) * 255.0f + 0.5f);
        dst[k].sb = (uint8_t)(sh4der_colour_clamp01_(pal[k][2] * sunc[2]) * 255.0f + 0.5f);
        dst[k].pad0 = dst[k].pad1 = 0u;
    }
}

/** \brief One colour from a palette entry, the occlusion byte a and the sun byte d. */
static inline uint32_t sh4der_colour_eval_one(const sh4der_colour_pal_t *p, uint32_t a, uint32_t d) {
    uint32_t r = ((uint32_t)p->ar * a + (uint32_t)p->sr * d + 128u) >> 8;
    uint32_t g = ((uint32_t)p->ag * a + (uint32_t)p->sg * d + 128u) >> 8;
    uint32_t b = ((uint32_t)p->ab * a + (uint32_t)p->sb * d + 128u) >> 8;

    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    return 0xff000000u | (r << 16) | (g << 8) | b;
}

/** \brief out[i] = lut_a[ao[i]] + lut_s[lit[i]] a channel, held at 255. */
static inline void sh4der_colour_ground(uint32_t *out, const uint8_t *ao, const uint8_t *lit, const uint32_t *lut_a, const uint32_t *lut_s, size_t n) {
    size_t i;

    for (i = 0u; i < n; i++) out[i] = sh4der_colour_rgb_add(lut_a[ao[i]], lut_s[lit[i]]);
}
#define sh4der_colour_ground_c sh4der_colour_ground

/** \brief out[i] from palette entry kind[i] (past pal_n: entry 0), occlusion ao[i] and sun lit[i]. */
static inline void sh4der_colour_models(uint32_t *out, const uint8_t *kind, const uint8_t *ao, const uint8_t *lit, const sh4der_colour_pal_t *pal,
                                        size_t pal_n, size_t n) {
    size_t i;

    if (!n || !pal_n) return;
    for (i = 0u; i < n; i++) out[i] = sh4der_colour_eval_one(&pal[kind[i] < pal_n ? (size_t)kind[i] : 0u], ao[i], lit[i]);
}
#define sh4der_colour_models_c sh4der_colour_models

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_CORE_NO_SH4ZAM */

#endif /* SH4DER_COLOUR_H */
