/*
    ██████╗██╗      █████╗ ███╗   ███╗██████╗ ██████╗ ██╗     ███████╗███╗   ██╗██████╗
   ██╔════╝██║     ██╔══██╗████╗ ████║██╔══██╗██╔══██╗██║     ██╔════╝████╗  ██║██╔══██╗
   ██║     ██║     ███████║██╔████╔██║██████╔╝██████╔╝██║     █████╗  ██╔██╗ ██║██║  ██║
   ██║     ██║     ██╔══██║██║╚██╔╝██║██╔═══╝ ██╔══██╗██║     ██╔══╝  ██║╚██╗██║██║  ██║
   ╚██████╗███████╗██║  ██║██║ ╚═╝ ██║██║     ██████╔╝███████╗███████╗██║ ╚████║██████╔╝
    ╚═════╝╚══════╝╚═╝  ╚═╝╚═╝     ╚═╝╚═╝     ╚═════╝ ╚══════╝╚══════╝╚═╝  ╚═══╝╚═════╝

   SH4DER-PVR: the colour clamp and the blends (a floor and a ceiling on a polygon's colour, the screen blend for glows
   that never clip, and a subtract built from three layers)

   sh4der_clampblend.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: the clamp on every world polygon at the film print (SH4DER_CLAMPBLEND_FILM_FLOOR, _FILM_CEIL); glows in
               the translucent list through the screen blend (SH4DER_CLAMPBLEND_SCREEN) with the clamp off
   Do:         write the two clamp registers only while no render runs; turn the clamp on for each polygon that should
               obey it and off for the rest; keep the three-layer subtract to a small render target, or to a few seconds
               of a full screen
   Do not:     turn the clamp on for a glow whose rim fades to black (the floor lifts the rim and the whole quad shows);
               expect a darken with a ceiling under 255 from a multiply layer whose rim is white (the ceiling darkens the
               rim); use the blend's buffer select bits (they race the tile's write-out)
   See:        wiki/effects/clampblend.md (settings, human guide), README.md "The clampblend effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_clampblend.h
    \brief   The colour clamp and three of the PVR's blends that no other effect here uses: a per-pixel floor and
             ceiling, the screen blend, a shade layer whose depth the clamp limits, and a subtract in three layers.

    The colour clamp. After a pixel's colour is shaded (texture, vertex colour, offset) and before fog and the blend,
    the PVR can hold each of A, R, G and B between a floor and a ceiling: c = max(min(c, ceiling), floor). The floor
    and the ceiling are two registers for the whole render; each polygon switches the clamp on or off in its header.
    On the world's polygons a floor lifts every black and a ceiling softens every white, like a film print. On a shade
    layer (black, blended by its alpha) the colour floor tints the shade and the alpha ceiling limits how dark it gets.

    The blends. The PVR blends a translucent polygon's colour s with the colour d already in the tile as
    s x (source factor) + d x (destination factor), per channel, from eight factors: zero, one, the other colour, one
    minus it, the source's alpha, one minus it, the destination's alpha, one minus it. "The other colour" is d for the
    source factor and s for the destination factor. Three pairs that no other effect here uses:
      - screen (one, 1 - other): s + d (1 - s). Glows that overlap approach white and never clip to a flat patch.
      - multiply (zero, other): d x s.
      - invert (1 - other, zero) on a white polygon: 255 - d.
    A subtract is three layers: invert, add s (one, one), invert again, which leaves max(d - s, 0): a bright pass.

    Use.
      1. At load: sh4der_clampblend_hdr for each kind of polygon: the world (the opaque list, clamp on), the glows
         (SH4DER_CLAMPBLEND_SCREEN, clamp off), the shade (SH4DER_CLAMPBLEND_SHADE, clamp on), the subtract's layers
         (SH4DER_CLAMPBLEND_INVERT and SH4DER_CLAMPBLEND_ADD, clamp off).
      2. While no render runs (after the wait for the last one): sh4der_clampblend_set(floor, ceiling). Change them
         again only after another such wait.
      3. Each frame: the world in the opaque list; in the translucent list the shades, the glows (sh4der_clampblend_glow
         gives a soft disc as two strips), and last the subtract's three full-screen layers, at three depths one after
         the other when the list is sorted by the chip.

    The model. sh4der_clampblend_clamp is the clamp, sh4der_clampblend_pixel the blend of one pixel for any pair of
    factors (a factor of 255 counts as 256, a factor and its inverse add to 256, each product shifted down 8 bits, the
    sum held at 255), sh4der_clampblend_subtract the three layers, sh4der_clampblend_565 the frame's pack with
    dithering off. Under flat colours with dithering off, a read-back should equal the model to the bit.

    No allocation, no globals.

    Maturity: wiki/features.md
    The effect: shadows that never go fully black, blacks lifted and whites softened, glows that add up softly, a
    bright pass that leaves only the brightest light.
    Typical use: a night street's neon, a film-print grade on the world, tinted shadows, a glow's bright pass.
    Use it for: a floor and a ceiling on a polygon's colour for nothing per pixel; blends one layer cannot give.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_CLAMPBLEND_H
#define SH4DER_CLAMPBLEND_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_sqsend.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#endif

#define SH4DER_CLAMPBLEND_OPEN_FLOOR  0x00000000u   /**< \brief No floor: the clamp leaves every colour as it is. */
#define SH4DER_CLAMPBLEND_OPEN_CEIL   0xffffffffu   /**< \brief No ceiling. */
#define SH4DER_CLAMPBLEND_FILM_FLOOR  0x00141414u   /**< \brief The film print's floor: 0.08 of each colour channel, alpha 0. */
#define SH4DER_CLAMPBLEND_FILM_CEIL   0xa6ebebebu   /**< \brief The film print's ceiling: 0.92 of each channel; alpha 0.65, a shade's darkest. */
#define SH4DER_CLAMPBLEND_GLOW_SIDES  16u           /**< \brief A glow's corners round its core and round its rim. */
#define SH4DER_CLAMPBLEND_SIDES_MAX   32u           /**< \brief sh4der_clampblend_glow refuses more corners than this. */

#define SH4DER_CLAMPBLEND_PI_         3.14159265358979f

/** \brief The eight blend factors, in the chip's order (the same as KallistiOS's PVR_BLEND_ codes). OTHER is the colour
    under the polygon for the source factor and the polygon's own colour for the destination factor. */
enum {
    SH4DER_CLAMPBLEND_ZERO,             /**< \brief 0 */
    SH4DER_CLAMPBLEND_ONE,              /**< \brief 1 */
    SH4DER_CLAMPBLEND_OTHER,            /**< \brief the other colour */
    SH4DER_CLAMPBLEND_INV_OTHER,        /**< \brief 1 minus the other colour */
    SH4DER_CLAMPBLEND_SRC_A,            /**< \brief the polygon's alpha */
    SH4DER_CLAMPBLEND_INV_SRC_A,        /**< \brief 1 minus the polygon's alpha */
    SH4DER_CLAMPBLEND_DST_A,            /**< \brief the alpha already in the tile */
    SH4DER_CLAMPBLEND_INV_DST_A,        /**< \brief 1 minus the alpha already in the tile */
    SH4DER_CLAMPBLEND_FACTORS
};

/** \brief Named blends, each a pair of factors (sh4der_clampblend_pair). */
enum {
    SH4DER_CLAMPBLEND_SCREEN,           /**< \brief s + d (1 - s): glows that never clip. */
    SH4DER_CLAMPBLEND_MULTIPLY,         /**< \brief d x s. */
    SH4DER_CLAMPBLEND_INVERT,           /**< \brief 255 - d, on a white polygon. */
    SH4DER_CLAMPBLEND_ADD,              /**< \brief s + d, held at 255. */
    SH4DER_CLAMPBLEND_SHADE,            /**< \brief s a + d (1 - a): a shade of colour s and depth a. */
    SH4DER_CLAMPBLEND_BLENDS
};

/** \brief A named blend's source factor (*src) and destination factor (*dst); 0 for a name out of range. */
static inline int sh4der_clampblend_pair(unsigned blend, unsigned *src, unsigned *dst) {
    static const uint8_t pair[SH4DER_CLAMPBLEND_BLENDS][2] = {
        { SH4DER_CLAMPBLEND_ONE, SH4DER_CLAMPBLEND_INV_OTHER }, { SH4DER_CLAMPBLEND_ZERO, SH4DER_CLAMPBLEND_OTHER },
        { SH4DER_CLAMPBLEND_INV_OTHER, SH4DER_CLAMPBLEND_ZERO }, { SH4DER_CLAMPBLEND_ONE, SH4DER_CLAMPBLEND_ONE },
        { SH4DER_CLAMPBLEND_SRC_A, SH4DER_CLAMPBLEND_INV_SRC_A },
    };

    if (blend >= SH4DER_CLAMPBLEND_BLENDS) return 0;
    *src = pair[blend][0];
    *dst = pair[blend][1];
    return 1;
}

/** \brief A colour from four levels 0 .. 1 (each rounded to 8 bits), 0xAARRGGBB. */
static inline uint32_t sh4der_clampblend_argb(float a, float r, float g, float b) {
    const float l[4] = { b, g, r, a };
    uint32_t out = 0u;
    unsigned i;

    for (i = 0; i < 4u; i++) out |= (uint32_t)(sh4der_sat_(l[i]) * 255.0f + 0.5f) << (8u * i);
    return out;
}

/** \brief The clamp of a colour: each of A, R, G, B held under the ceiling, then over the floor. Keep every floor
    byte at or under its ceiling byte: with a floor above the ceiling this gives the floor, and what the chip gives
    then has not been read back. */
static inline uint32_t sh4der_clampblend_clamp(uint32_t argb, uint32_t floor, uint32_t ceil) {
    uint32_t out = 0u;
    unsigned sh;

    for (sh = 0; sh < 32u; sh += 8u) {
        unsigned c = (argb >> sh) & 255u;
        const unsigned lo = (floor >> sh) & 255u, hi = (ceil >> sh) & 255u;

        if (c > hi) c = hi;
        if (c < lo) c = lo;
        out |= (uint32_t)c << sh;
    }
    return out;
}

/** \brief A factor's 8-bit value as the chip takes it: 255 counts as 256; `inv` gives 256 minus that. */
static inline unsigned sh4der_clampblend_k(unsigned x, int inv) {
    const unsigned k = x + (x == 255u);

    return inv ? 256u - k : k;
}

/** \brief One factor for one channel: `code` a factor (SH4DER_CLAMPBLEND_ZERO ..), `other` the other colour's channel,
    `sa` and `da` the polygon's and the tile's alpha. 0 .. 256. */
static inline unsigned sh4der_clampblend_factor(unsigned code, unsigned other, unsigned sa, unsigned da) {
    const int inv = (int)(code & 1u);

    switch ((code & 7u) >> 1) {
    case 0:  return inv ? 256u : 0u;
    case 1:  return sh4der_clampblend_k(other, inv);
    case 2:  return sh4der_clampblend_k(sa, inv);
    default: return sh4der_clampblend_k(da, inv);
    }
}

/** \brief One pixel after the blend, all four channels: the polygon's colour `src` over the tile's `dst` with source
    factor `fs` and destination factor `fd` (codes). Each product is shifted down 8 bits on its own, the sum held at 255. */
static inline uint32_t sh4der_clampblend_pixel(uint32_t src, uint32_t dst, unsigned fs, unsigned fd) {
    const unsigned sa = src >> 24, da = dst >> 24;
    uint32_t out = 0u;
    unsigned sh;

    for (sh = 0; sh < 32u; sh += 8u) {
        const unsigned s = (src >> sh) & 255u, d = (dst >> sh) & 255u;
        const unsigned v = ((s * sh4der_clampblend_factor(fs, d, sa, da)) >> 8) + ((d * sh4der_clampblend_factor(fd, s, sa, da)) >> 8);

        out |= (uint32_t)(v > 255u ? 255u : v) << sh;
    }
    return out;
}

/** \brief The same for a named blend (SH4DER_CLAMPBLEND_SCREEN ..); `dst` unchanged for a name out of range. */
static inline uint32_t sh4der_clampblend_named(unsigned blend, uint32_t src, uint32_t dst) {
    unsigned fs, fd;

    return sh4der_clampblend_pair(blend, &fs, &fd) ? sh4der_clampblend_pixel(src, dst, fs, fd) : dst;
}

/** \brief The three-layer subtract over `dst`: a white layer inverting, a layer of colour `s` added, a white layer
    inverting again; each channel comes out max(d - s, 0). The layers' alpha is 255. */
static inline uint32_t sh4der_clampblend_subtract(uint32_t dst, uint32_t s) {
    uint32_t c = sh4der_clampblend_named(SH4DER_CLAMPBLEND_INVERT, 0xffffffffu, dst);

    c = sh4der_clampblend_named(SH4DER_CLAMPBLEND_ADD, 0xff000000u | s, c);
    return sh4der_clampblend_named(SH4DER_CLAMPBLEND_INVERT, 0xffffffffu, c);
}

/** \brief The frame's pack of an 8-bit colour into RGB565 with dithering off: each channel truncated. */
static inline uint16_t sh4der_clampblend_565(uint32_t rgb) {
    return (uint16_t)((((rgb >> 16) & 255u) >> 3) << 11 | (((rgb >> 8) & 255u) >> 2) << 5 | ((rgb & 255u) >> 3));
}

/** \brief A soft round glow at (cx, cy) on screen, depth z (1/w): a core disc of radius `r_core` pixels in colour
    `core`, then a ring out to `r_edge` that runs from `core` to `edge` (black and alpha 0 for a glow that fades out).
    Writes n records (the core, strip order, the last ended) then 2n + 2 records (the ring, one strip, the last ended)
    and returns 3n + 2; 0 when n is under 3 or over SH4DER_CLAMPBLEND_SIDES_MAX, r_core is not above 0 or r_edge is
    not above r_core. Send the two strips after one header. */
static inline unsigned sh4der_clampblend_glow(sh4der_sqsend_rec_t *out, unsigned n, float cx, float cy, float r_core, float r_edge,
                                              float z, uint32_t core, uint32_t edge) {
    sh4der_sqsend_rec_t *ring = out + n;
    unsigned i, lo = 1u, hi;
    float step;

    if (n < 3u || n > SH4DER_CLAMPBLEND_SIDES_MAX || !(r_core > 0.0f) || !(r_edge > r_core)) return 0u;
    step = (2.0f * SH4DER_CLAMPBLEND_PI_) * sh4der_div_(1.0f, (float)n);
    hi = n - 1u;
    for (i = 0; i < n; i++) {
        const unsigned k = i == 0u ? 0u : (i & 1u) ? lo++ : hi--;   /* 0, 1, n-1, 2, n-2 .. */
        float s, c;

        sh4der_sincos_((float)k * step, &s, &c);
        out[i].flags = i + 1u == n ? 0xf0000000u : 0xe0000000u;
        out[i].x = cx + r_core * c;
        out[i].y = cy + r_core * s;
        out[i].z = z;
        out[i].u = out[i].v = 0.0f;
        out[i].argb = core;
        out[i].oargb = 0u;
    }
    for (i = 0; i <= n; i++) {                                     /* core, rim, core, rim .. round to the start */
        const unsigned k = i == n ? 0u : i;
        float s, c;
        unsigned j;

        sh4der_sincos_((float)k * step, &s, &c);
        for (j = 0; j < 2u; j++) {
            sh4der_sqsend_rec_t *r = &ring[2u * i + j];
            const float rad = j ? r_edge : r_core;

            r->flags = (i == n && j == 1u) ? 0xf0000000u : 0xe0000000u;
            r->x = cx + rad * c;
            r->y = cy + rad * s;
            r->z = z;
            r->u = r->v = 0.0f;
            r->argb = j ? edge : core;
            r->oargb = 0u;
        }
    }
    return 3u * n + 2u;
}

#ifdef _arch_dreamcast
/** \brief An untextured header for `list` (PVR_LIST_OP_POLY or PVR_LIST_TR_POLY): in the translucent list with source
    factor `src` and destination factor `dst` (SH4DER_CLAMPBLEND_ZERO .., the same codes as PVR_BLEND_) and no depth
    write; the clamp on when `clamp`; no culling. The opaque list keeps its own blend and depth. */
static inline void sh4der_clampblend_hdr(pvr_poly_hdr_t *hd, int list, unsigned src, unsigned dst, int clamp) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, list);
    if (list != PVR_LIST_OP_POLY) {
        cxt.blend.src = (int)(src & 7u);
        cxt.blend.dst = (int)(dst & 7u);
        cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    }
    cxt.gen.color_clamp = clamp != 0;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(hd, &cxt);
}

/** \brief The same for a named blend (SH4DER_CLAMPBLEND_SCREEN ..) in the translucent list; 0 for a name out of range. */
static inline int sh4der_clampblend_hdr_named(pvr_poly_hdr_t *hd, unsigned blend, int clamp) {
    unsigned fs, fd;

    if (!sh4der_clampblend_pair(blend, &fs, &fd)) return 0;
    sh4der_clampblend_hdr(hd, PVR_LIST_TR_POLY, fs, fd, clamp);
    return 1;
}

/** \brief The clamp's floor and ceiling (0xAARRGGBB each) for every polygon with the clamp on. Call only while no
    render runs: the registers are the whole render's. KallistiOS has no call for them. */
static inline void sh4der_clampblend_set(uint32_t floor, uint32_t ceil) {
    PVR_SET(PVR_COLOR_CLAMP_MIN, floor);
    PVR_SET(PVR_COLOR_CLAMP_MAX, ceil);
}

/** \brief The floor and the ceiling now in the registers. */
static inline void sh4der_clampblend_get(uint32_t *floor, uint32_t *ceil) {
    *floor = PVR_GET(PVR_COLOR_CLAMP_MIN);
    *ceil = PVR_GET(PVR_COLOR_CLAMP_MAX);
}
#endif

#endif /* SH4DER_CLAMPBLEND_H */
