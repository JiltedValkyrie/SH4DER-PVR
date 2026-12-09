/*
   ███╗   ██╗███████╗ ██████╗  █████╗ ████████╗██╗██╗   ██╗███████╗
   ████╗  ██║██╔════╝██╔════╝ ██╔══██╗╚══██╔══╝██║██║   ██║██╔════╝
   ██╔██╗ ██║█████╗  ██║  ███╗███████║   ██║   ██║██║   ██║█████╗
   ██║╚██╗██║██╔══╝  ██║   ██║██╔══██║   ██║   ██║╚██╗ ██╔╝██╔══╝
   ██║ ╚████║███████╗╚██████╔╝██║  ██║   ██║   ██║ ╚████╔╝ ███████╗
   ╚═╝  ╚═══╝╚══════╝ ╚═════╝ ╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═══╝  ╚══════╝

   SH4DER-PVR: film negatives (the picture under one translucent polygon turned into a negative by the PVR's blend:
   fully, part way, one channel, or tinted like colour-negative film)

   sh4der_negative.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: one layer polygon in the translucent list after the scene and before the HUD, the full negative
               (SH4DER_NEGATIVE_FULL), depth compare always, no depth write
   Do:         draw the HUD after the layer, so its text stays positive; fade through the middle quickly (at half way
               every pixel is mid grey); keep a full-screen flip between positive and negative under three per second
   Do not:     expect a negative from reading a picture in another texture format or from the display's settings (the
               bits move, none is flipped); write the frame as 4444 or 1555 and expect the model to hold
   See:        wiki/effects/negative.md (settings, human guide), README.md "The negative effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_negative.h
    \brief   Film negatives: one translucent polygon whose blend takes 1 minus the colour already on screen.

    How it works. The PVR blends a translucent polygon's colour c with the colour d already in the tile as
    c x (source factor) + d x (destination factor), per channel. With the source factor "1 minus the other colour"
    (1 - d) and the destination factor zero, a white polygon gives 1 - d: a negative of whatever is under it. With the
    destination factor "1 minus the polygon's colour" (1 - c), a grey polygon of level a gives a (1 - d) + (1 - a) d: the
    picture faded part way to its negative. A polygon of one primary colour inverts that channel and keeps the others.
    A tinted polygon over the zero factor gives tint x (1 - d): the orange-based look of colour-negative film.

    The blend runs on the chip's 8-bit tile colours, before the frame is packed into 16 bits, so a layer drawn in the
    same frame as the scene inverts the 8-bit colours.

    Use.
      1. At load: sh4der_negative_hdr for each blend you use (sh4der_negative_mixes says which a look needs).
      2. Each frame, in the translucent list after the scene and before the HUD: the header, then the layer's shape
         with sh4der_negative_argb as every vertex's colour: a full-screen quad, an iris (sh4der_negative_iris), a
         wipe, or an object's own polygons sent again (with depth compare GEQUAL, so only where the object is nearest).

    The model. sh4der_negative_channel is the console's blend of one 8-bit channel (a factor of 255 counts as 256, each
    product shifted down 8 bits, the sum held at 255); sh4der_negative_rgb a whole colour; sh4der_negative_565 the
    frame's pack with dithering off (plain truncation). Under flat colours with dithering off, a read-back should equal
    the model to the bit.

    No allocation, no globals.

    Maturity: wiki/features.md
    The effect: a photographic negative of the picture, in a shape, faded, per channel or orange-tinted.
    Typical use: a flashback, a camera flash's after-image, a hit, a psychic vision, a scanner's view.
    Use it for: inverting part of the finished picture for one polygon's fill, with no read of the frame.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_NEGATIVE_H
#define SH4DER_NEGATIVE_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_sqsend.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#endif

#define SH4DER_NEGATIVE_ORANGE      0xff994du   /**< \brief Colour-negative film's orange base, (255, 153, 77). */
#define SH4DER_NEGATIVE_CYAN        0x4dd9ffu   /**< \brief A cold tint for the mask look, (77, 217, 255). */
#define SH4DER_NEGATIVE_SEPIA       0xffd699u   /**< \brief A warm paper tint for the mask look, (255, 214, 153). */
#define SH4DER_NEGATIVE_IRIS_SIDES  32u         /**< \brief The iris's corners. */
#define SH4DER_NEGATIVE_SIDES_MAX   64u         /**< \brief sh4der_negative_iris refuses more corners than this. */

#define SH4DER_NEGATIVE_PI_         3.14159265358979f

/** \brief The looks: what the layer's colour and blend make of the picture under it. */
enum {
    SH4DER_NEGATIVE_FULL,               /**< \brief 1 - d: a full negative. */
    SH4DER_NEGATIVE_FADE,               /**< \brief a (1 - d) + (1 - a) d: part way from the picture to its negative. */
    SH4DER_NEGATIVE_RED,                /**< \brief Red inverted, green and blue kept. */
    SH4DER_NEGATIVE_GREEN,              /**< \brief Green inverted, red and blue kept. */
    SH4DER_NEGATIVE_BLUE,               /**< \brief Blue inverted, red and green kept. */
    SH4DER_NEGATIVE_MASK,               /**< \brief tint x (1 - d): colour-negative film. */
    SH4DER_NEGATIVE_LOOKS
};

/** \brief 1 when a look's blend keeps part of the picture (destination factor 1 minus the polygon's colour), 0 when it
    keeps none (destination factor zero). */
static inline int sh4der_negative_mixes(unsigned look) {
    return look == SH4DER_NEGATIVE_FADE || look == SH4DER_NEGATIVE_RED || look == SH4DER_NEGATIVE_GREEN || look == SH4DER_NEGATIVE_BLUE;
}

/** \brief The layer's vertex colour for a look: `a` (0 .. 1) is the fade's share of the negative, `tint` the mask
    look's colour (0xRRGGBB). */
static inline uint32_t sh4der_negative_argb(unsigned look, float a, uint32_t tint) {
    const unsigned g = (unsigned)(sh4der_clamp_(a, 0.0f, 1.0f) * 255.0f + 0.5f);

    switch (look) {
    case SH4DER_NEGATIVE_FADE:  return 0xff000000u | (g << 16) | (g << 8) | g;
    case SH4DER_NEGATIVE_RED:   return 0xffff0000u;
    case SH4DER_NEGATIVE_GREEN: return 0xff00ff00u;
    case SH4DER_NEGATIVE_BLUE:  return 0xff0000ffu;
    case SH4DER_NEGATIVE_MASK:  return 0xff000000u | (tint & 0xffffffu);
    default:                    return 0xffffffffu;
    }
}

/** \brief A blend factor as the console takes it: 255 counts as 256; `inv` gives 256 minus that. */
static inline unsigned sh4der_negative_k(unsigned x, int inv) {
    const unsigned k = x + (x == 255u);

    return inv ? 256u - k : k;
}

/** \brief One 8-bit channel after the layer: the layer's c over the picture's d, the source factor 1 - d, the
    destination factor 1 - c when `mix`, else zero. */
static inline unsigned sh4der_negative_channel(unsigned c, unsigned d, int mix) {
    const unsigned s = (c * sh4der_negative_k(d, 1)) >> 8, t = mix ? (d * sh4der_negative_k(c, 1)) >> 8 : 0u;

    return s + t > 255u ? 255u : s + t;
}

/** \brief A whole colour after the layer (0xRRGGBB in and out, the layer's alpha not used). */
static inline uint32_t sh4der_negative_rgb(uint32_t layer, uint32_t under, int mix) {
    uint32_t out = 0u;
    unsigned sh;

    for (sh = 0; sh < 24u; sh += 8u) out |= sh4der_negative_channel((layer >> sh) & 255u, (under >> sh) & 255u, mix) << sh;
    return out;
}

/** \brief The frame's pack of an 8-bit colour into RGB565 with dithering off: each channel truncated. */
static inline uint16_t sh4der_negative_565(uint32_t rgb) {
    return (uint16_t)((((rgb >> 16) & 255u) >> 3) << 11 | (((rgb >> 8) & 255u) >> 2) << 5 | ((rgb & 255u) >> 3));
}

/** \brief An iris: a convex n-cornered disc round (cx, cy) of radius r pixels, at depth z (1/w), as n records in strip
    order, the last ended; returns n, or 0 when n is under 3 or over SH4DER_NEGATIVE_SIDES_MAX or r is not above 0. */
static inline unsigned sh4der_negative_iris(sh4der_sqsend_rec_t *out, unsigned n, float cx, float cy, float r, float z, uint32_t argb) {
    unsigned i, lo = 1u, hi;

    if (n < 3u || n > SH4DER_NEGATIVE_SIDES_MAX || !(r > 0.0f)) return 0u;
    hi = n - 1u;
    for (i = 0; i < n; i++) {
        const unsigned k = i == 0u ? 0u : (i & 1u) ? lo++ : hi--;   /* 0, 1, n-1, 2, n-2 .. */
        float s, c;

        sh4der_sincos_((float)k * (2.0f * SH4DER_NEGATIVE_PI_) * sh4der_div_(1.0f, (float)n), &s, &c);
        out[i].flags = i + 1u == n ? 0xf0000000u : 0xe0000000u;
        out[i].x = cx + r * c;
        out[i].y = cy + r * s;
        out[i].z = z;
        out[i].u = out[i].v = 0.0f;
        out[i].argb = argb;
        out[i].oargb = 0u;
    }
    return n;
}

#ifdef _arch_dreamcast
/** \brief The layer's header: the translucent list, no texture, source factor 1 minus the other colour, destination
    factor 1 minus the polygon's colour when `mix` (else zero), depth compare `depthcmp` (PVR_DEPTHCMP_ALWAYS for a
    shape over everything, PVR_DEPTHCMP_GEQUAL for an object's own polygons sent again), no depth write, no culling.
    As a destination factor KallistiOS's PVR_BLEND_INVDESTCOLOR code means 1 minus the polygon's own colour. */
static inline void sh4der_negative_hdr(pvr_poly_hdr_t *hd, int mix, int depthcmp) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.blend.src = PVR_BLEND_INVDESTCOLOR;
    cxt.blend.dst = mix ? PVR_BLEND_INVDESTCOLOR : PVR_BLEND_ZERO;
    cxt.depth.comparison = depthcmp;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(hd, &cxt);
}
#endif

#endif /* SH4DER_NEGATIVE_H */
