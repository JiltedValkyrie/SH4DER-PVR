/*
   ██████╗ ██╗   ██╗███╗   ███╗██████╗ ██╗     ██╗████████╗
   ██╔══██╗██║   ██║████╗ ████║██╔══██╗██║     ██║╚══██╔══╝
   ██████╔╝██║   ██║██╔████╔██║██████╔╝██║     ██║   ██║
   ██╔══██╗██║   ██║██║╚██╔╝██║██╔═══╝ ██║     ██║   ██║
   ██████╔╝╚██████╔╝██║ ╚═╝ ██║██║     ███████╗██║   ██║
   ╚═════╝  ╚═════╝ ╚═╝     ╚═╝╚═╝     ╚══════╝╚═╝   ╚═╝

   SH4DER-PVR: bump-lit faces (the PVR's bump unit works out each face's light, so the SH-4 never does)

   sh4der_bumplit.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: nothing is made once from the light and kept. Each object's word is made every frame from the light
   turned into that object's frame, because the objects turn.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: a 32 x 32 twiddled bump texture with one texel a face (sh4der_bumplit_texel), a 64 x 64 RGB565 render
               target, strength 0.5 and no lift (half-Lambert light), the target point sampled on the faces
   Do:         keep the bump texture twiddled; give each object's quad the light turned into the object's own frame
               (sh4der_bumplit_angles); light faces that point below the object's horizon with a second quad
               (sh4der_bumplit_flat)
   Do not:     filter a bump texture that is not twiddled (it hangs the render); use it for a surface with one normal
               (its light is one number already); draw a render target as this pass's bump texture
   See:        wiki/effects/bumplit.md (settings, human guide), README.md "The bumplit effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_bumplit.h
    \brief   Bump-lit faces: the PVR's bump unit lights many faces of an object in one quad, into a small render target
             the object's faces then sample.

    The bump unit. A bump texel holds a normal as two bytes: the high byte its elevation above the surface (0 lying in
    it, 255 straight up), the low byte its direction round the surface (0 to 255 a full turn). The light comes in the
    polygon's offset colour as four bytes K1, K2, K3 and Q, and the unit gives each pixel

        level = K1 + K2 sin S + K3 cos S cos(R - Q)

    in 255ths, with S the texel's elevation and R its direction. With K1 = 255 (1 - h), K2 = 255 h sin e and
    K3 = 255 h cos e, for a light at elevation e and direction q, that is (1 - h) + h N.L: at h = 0.5, half-Lambert light,
    where a face turned away is half lit.

    Use. At load, give each face of each object a texel (sh4der_bumplit_texel, from the face's normal in the object's
    frame, y up). Each frame, for each object:
      1. sh4der_bumplit_angles: the light turned into the object's frame, as an elevation and a direction.
      2. sh4der_bumplit_word: the offset colour.
      3. Inside a render target's opaque list, under sh4der_bumplit_hdr: sh4der_bumplit_quad over the object's texels,
         one pixel a texel. A face pointing below the horizon (a bottom) cannot be stored as a bump texel: give it a
         texel of its own and a second quad with sh4der_bumplit_flat.
    Then draw each face with the target as its texture, its corners at the middle of its texel, its paint as the
    vertex colour (modulate): paint x light.

    The model. sh4der_bumplit_level gives the level in floats with a true cosine. The console's curve is close to that
    and not equal to it: allow a few codes when a read-back is compared with it.

    No allocation, no globals. SH4ZAM through sh4der_core.h (sines, cosines, the arc sine and the arc tangent).

    Maturity: wiki/features.md
    The effect: the faces of many small objects lit by the PVR, flat shaded, the light moving freely.
    Typical use: blocks, crates, rocks, low-polygon props in numbers.
    Use it for: lighting many flat-shaded faces without an SH-4 dot product a face.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_BUMPLIT_H
#define SH4DER_BUMPLIT_H

#include <stdint.h>
#include "sh4der_core.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#include <ksma_sqsend.h>
#endif

#define SH4DER_BUMPLIT_STRENGTH  0.5f   /**< \brief h: how much of the level follows N.L (0.5: half-Lambert). */
#define SH4DER_BUMPLIT_LIFT      0.0f   /**< \brief Added to K1, in 0 .. 1: a lift above the darkest level. */

#define SH4DER_BUMPLIT_PI_       3.14159265358979f

/** \brief A vector's elevation above the xz plane (y up) and its direction round y, from +x toward +z, both in radians.
    The vector need not be unit length; a zero vector gives 0 and 0. */
static inline void sh4der_bumplit_angles(const float v[3], float *elev, float *dir) {
    const float len2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];

    if (!(len2 > 0.0f)) { *elev = 0.0f; *dir = 0.0f; return; }
    *elev = shz_asinf(sh4der_clamp_(v[1] * sh4der_div_(1.0f, sh4der_sqrt_(len2)), -1.0f, 1.0f));
    *dir = (v[0] == 0.0f && v[2] == 0.0f) ? 0.0f : shz_atan2f(v[2], v[0]);
}

/** \brief A direction in radians as the unit's byte (a full turn is 256). */
static inline unsigned sh4der_bumplit_dir_byte(float dir) {
    const float turn = 2.0f * SH4DER_BUMPLIT_PI_;
    const float a = dir - turn * sh4der_floor_(dir * (1.0f / turn));

    return (unsigned)(a * (256.0f / turn) + 0.5f) & 255u;
}

/** \brief The bump texel of a face whose normal is n, in the object's frame (y up). A normal below the xz plane is
    held at elevation 0: light such a face with its own quad (sh4der_bumplit_flat). */
static inline uint16_t sh4der_bumplit_texel(const float n[3]) {
    float e, d;
    unsigned s;

    sh4der_bumplit_angles(n, &e, &d);
    s = (unsigned)(sh4der_clamp_(e * (2.0f / SH4DER_BUMPLIT_PI_), 0.0f, 1.0f) * 255.0f + 0.5f);
    return (uint16_t)((s << 8) | sh4der_bumplit_dir_byte(d));
}

/** \brief The offset colour word for a light at elevation `elev` and direction `dir` (radians, in the object's frame),
    strength h (0 .. 1) and lift (0 .. 1, added to K1). A light below the horizon keeps only its side term. */
static inline uint32_t sh4der_bumplit_word(float h, float lift, float elev, float dir) {
    float s, c;
    unsigned k1, k2, k3;

    h = sh4der_clamp_(h, 0.0f, 1.0f);
    sh4der_sincos_(elev, &s, &c);
    k1 = (unsigned)(sh4der_clamp_(1.0f - h + lift, 0.0f, 1.0f) * 255.0f + 0.5f);
    k2 = (unsigned)(sh4der_clamp_(h * s, 0.0f, 1.0f) * 255.0f + 0.5f);
    k3 = (unsigned)(sh4der_clamp_(h * c, 0.0f, 1.0f) * 255.0f + 0.5f);
    return (k1 << 24) | (k2 << 16) | (k3 << 8) | sh4der_bumplit_dir_byte(dir);
}

/** \brief The offset colour word that gives one level (0 .. 1) to every texel: a face the bump texel cannot hold. */
static inline uint32_t sh4der_bumplit_flat(float level) {
    return (uint32_t)(sh4der_clamp_(level, 0.0f, 1.0f) * 255.0f + 0.5f) << 24;
}

/** \brief The unit's level (0 .. 1) for a texel and a word, with a true cosine. */
static inline float sh4der_bumplit_level(uint16_t texel, uint32_t word) {
    const float S = (float)(texel >> 8) * (0.5f * SH4DER_BUMPLIT_PI_ / 255.0f);
    const float R = (float)(texel & 255u) * (2.0f * SH4DER_BUMPLIT_PI_ / 256.0f);
    const float Q = (float)(word & 255u) * (2.0f * SH4DER_BUMPLIT_PI_ / 256.0f);
    const float k1 = (float)(word >> 24), k2 = (float)((word >> 16) & 255u), k3 = (float)((word >> 8) & 255u);
    float sS, cS, sD, cD;

    sh4der_sincos_(S, &sS, &cS);
    sh4der_sincos_(R - Q, &sD, &cD);
    return sh4der_clamp_((k1 + k2 * sS + k3 * cS * cD) * (1.0f / 255.0f), 0.0f, 1.0f);
}

/** \brief (1 - h) + h N.L for unit vectors n and l, held in 0 .. 1: what the level stands for. */
static inline float sh4der_bumplit_lambert(const float n[3], const float l[3], float h) {
    return sh4der_clamp_(1.0f - h + h * sh4der_dot3_(n, l), 0.0f, 1.0f);
}

#ifdef _arch_dreamcast
/** \brief The bump pass's header for a render target's opaque list: a w x h twiddled bump texture, point sampled, the
    light from the offset colour, depth always, no culling. */
static inline void sh4der_bumplit_hdr(pvr_poly_hdr_t *hd, pvr_ptr_t tex, unsigned w, unsigned h) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_BUMP | PVR_TXRFMT_TWIDDLED, w, h, tex, PVR_FILTER_NONE);
    cxt.gen.specular = 1;
    cxt.txr.env = PVR_TXRENV_DECAL;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(hd, &cxt);
}

/** \brief One quad (after the header, inside the open list): pixels x0 .. x1, y0 .. y1 of the
    target over the texels the same, in a bump texture, its light `word` in every corner's offset
    colour, 1/w 1.0. `inv_w` and `inv_h` are 1 / the texture's width and height: compute them at
    load, with shz_invf. shz_invf is an approximation, so the texture coordinates differ from an
    exact division by a very small amount, far below one texel. */
static inline void sh4der_bumplit_quad(float x0, float y0, float x1, float y1, float inv_w,
                                       float inv_h, uint32_t word) {
    uint32_t sq = ksma_sqsend_begin();
    unsigned k;

    for (k = 0; k < 4u; k++) {
        const uint32_t flags = k == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        const float x = (k & 2u) ? x1 : x0;
        const float y = (k & 1u) ? y1 : y0;

        sq = ksma_sqsend_vtx_oargb(sq, flags, x, y, 1.0f, x * inv_w, y * inv_h, 0xff000000u, word);
    }
    ksma_sqsend_end(sq);
}
#endif

#endif /* SH4DER_BUMPLIT_H */
