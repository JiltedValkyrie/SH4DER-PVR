/*
   ███╗   ███╗██╗██████╗ ███╗   ███╗ █████╗ ███████╗██╗  ██╗
   ████╗ ████║██║██╔══██╗████╗ ████║██╔══██╗██╔════╝██║ ██╔╝
   ██╔████╔██║██║██████╔╝██╔████╔██║███████║███████╗█████╔╝
   ██║╚██╔╝██║██║██╔═══╝ ██║╚██╔╝██║██╔══██║╚════██║██╔═██╗
   ██║ ╚═╝ ██║██║██║     ██║ ╚═╝ ██║██║  ██║███████║██║  ██╗
   ╚═╝     ╚═╝╚═╝╚═╝     ╚═╝     ╚═╝╚═╝  ╚═╝╚══════╝╚═╝  ╚═╝

   SH4DER-PVR: mip-level masks and 2-D curves (a texture's mip levels as different pictures, so the PVR's own choice of
   level paints a floor by how far and how slanted it is; and a small texture read at two interpolated values as a
   table of any function of both)

   sh4der_mipmask.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: a 256 x 256 RGB565 mipmapped texture whose level 0 is the near ground's picture and whose small levels
               are the haze colour; bilinear filtering, mip bias 1.00 (SH4DER_MIPMASK_BIAS_ONE); a 64 x 64 curve table
               (SH4DER_MIPMASK_CURVE_TEX) for a headlight's beam, added, its strength in the vertex alpha
   Do:         keep every level a picture of its own, not a smaller copy; give the floor one texture mapping across all
               its polygons, so the bands meet; draw the trilinear pair (pass A opaque, pass B added) for smooth bands
   Do not:     mipmap a texture that is not square and twiddled; expect a render target to have mip levels; give the
               curve's two values anything but an affine function of the world position (a radius or an angle per
               vertex is interpolated wrongly across a polygon)
   See:        wiki/effects/mipmask.md (settings, human guide), README.md "The mipmask effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_mipmask.h
    \brief   Mip-level masks and 2-D curves: two fixed-function reads of the PVR's texture unit used as arithmetic.

    Mip-level masks. For each pixel the PVR picks a mip level from how fast the texture coordinates change on screen,
    which grows with distance and with a slanting view. A texture whose levels are different pictures (grass at level 0,
    sand in the middle, the haze colour at the smallest) turns that choice into a picture: the floor changes material
    with distance, with no work per vertex and none per pixel on the SH-4. The level is chosen per pixel, so one large
    polygon shows every band.

    The levels of a mipmapped 16-bit texture lie in video memory from 1 x 1 up, each at its own offset
    (sh4der_mipmask_offset); a level's texels are twiddled like any square texture's (sh4der_mipmask_index).

    The level rule (the expected result). Per polygon, the chip takes the plane of each of 1/w, u/w and v/w across the
    screen, forms the derivative numerators of u and v along x and along y at the screen origin, makes one length per
    direction (the larger numerator plus 27146 / 65536 of the smaller), keeps the longer, and multiplies it by the
    texture's side and the mip bias over 4: K, cut to 8 significant bits (sh4der_mipmask_k). Per pixel, w = 1 / (1/w)
    cut to 8 bits, w x w cut to 8 bits, and D = K x w x w cut to 8 bits (sh4der_mipmask_d). D is texels of level 0 per
    pixel; the level is D's power of two, 0 below 1, and the next 7 bits are the trilinear blend's fraction
    (sh4der_mipmask_level).

    2-D curves. A texture read at (u, v), where u and v are any two values the SH-4 gives the corners and the PVR
    interpolates with perspective, is a table of any f(u, v) for each pixel. sh4der_mipmask_curve is one such table:
    a headlight's beam on the ground, u across it and v along it, so that the beam's shape (soft, slatted, rays,
    rings) is in the table and one quad draws it (sh4der_mipmask_beam). Both values must be affine in the world
    position for the interpolation to be exact; a beam's distance and angle are worked out inside the table instead.

    Use.
      1. At load: fill each level of a mipmapped texture (sh4der_mipmask_index, or sh4der_mipmask_fill for a flat
         level) and load it whole (sh4der_mipmask_bytes); compile its header (sh4der_mipmask_hdr). For a beam:
         sh4der_mipmask_curve_table into a 64 x 64 texture, and sh4der_mipmask_curve_hdr.
      2. Each frame: draw the floor with u and v from the world position (one mapping for the whole floor), in the
         opaque list; for the trilinear pair, the same polygons again under the SH4DER_MIPMASK_TRI_B header in the
         translucent list. Then each beam: sh4der_mipmask_beam gives its four corners in the world, projected by the
         caller, sent after the curve header in the translucent list; the vertex alpha sets the beam's strength.

    No allocation, no globals.

    Maturity: wiki/features.md
    The effect: ground whose material changes with distance and slant; light shapes on the ground from one quad.
    Typical use: grass to sand to haze on open ground, a headlight's slatted beam, a fade of a decal with distance.
    Use it for: a per-pixel distance mask or a per-pixel two-value curve the PVR works out for nothing.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_MIPMASK_H
#define SH4DER_MIPMASK_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_sqsend.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#endif

#define SH4DER_MIPMASK_SIDE_MIN     8u          /**< \brief The smallest mipmapped texture's side. */
#define SH4DER_MIPMASK_SIDE_MAX     1024u       /**< \brief The largest mipmapped texture's side. */
#define SH4DER_MIPMASK_BIAS_ONE     4u          /**< \brief The mip bias code that leaves the level as it is (1.00). */
#define SH4DER_MIPMASK_LEN_K        27146u      /**< \brief The chip's sqrt(2) - 1, of 65536, for a length of two numerators. */
#define SH4DER_MIPMASK_CURVE_TEX    64u         /**< \brief The curve table's side. */
#define SH4DER_MIPMASK_SPREAD       0.45f       /**< \brief A beam's half width at its reach, over its reach. */
#define SH4DER_MIPMASK_STEPS        4u          /**< \brief The curve's levels above black (0: smooth). */
#define SH4DER_MIPMASK_SLATS        5u          /**< \brief Bars across a slatted beam. */
#define SH4DER_MIPMASK_RAYS         5u          /**< \brief Rays in a beam of rays. */
#define SH4DER_MIPMASK_RINGS        6u          /**< \brief Bands along a beam of rings. */

/** \brief The beam shapes of sh4der_mipmask_curve. */
enum {
    SH4DER_MIPMASK_SOFT,                /**< \brief A soft cone. */
    SH4DER_MIPMASK_SLAT,                /**< \brief The cone cut into bars, like a lamp behind slats. */
    SH4DER_MIPMASK_RAY,                 /**< \brief Thin rays fanning out over a faint cone. */
    SH4DER_MIPMASK_RING,                /**< \brief The cone in bands across its length. */
    SH4DER_MIPMASK_SHAPES
};

/** \brief The filter modes of sh4der_mipmask_hdr. */
enum {
    SH4DER_MIPMASK_POINT,               /**< \brief One texel of the chosen level: hard bands. */
    SH4DER_MIPMASK_BILINEAR,            /**< \brief Four texels of the chosen level: hard bands, soft texels. */
    SH4DER_MIPMASK_TRI_A,               /**< \brief The trilinear pair's first pass: this level, opaque. */
    SH4DER_MIPMASK_TRI_B,               /**< \brief The trilinear pair's second pass: the next level, added. */
    SH4DER_MIPMASK_MODES
};

/* ---- the layout of a mipmapped 16-bit texture ---- */

/** \brief The levels of a mipmapped square texture of side `side` (level 0 is the full size, the last is 1 x 1), or
    0 when the side is not a power of two from SH4DER_MIPMASK_SIDE_MIN to SH4DER_MIPMASK_SIDE_MAX. */
static inline unsigned sh4der_mipmask_levels(unsigned side) {
    unsigned n = 1u;

    if (side < SH4DER_MIPMASK_SIDE_MIN || side > SH4DER_MIPMASK_SIDE_MAX || (side & (side - 1u))) return 0u;
    while ((1u << (n - 1u)) < side) n++;
    return n;
}

/** \brief The byte offset of level `level` (0 the full size) in a mipmapped 16-bit texture of side `side`: a level of
    side 2^k lies at 6 + 2 (4^k - 1) / 3 (the 1 x 1 at 6, the 2 x 2 at 8, the 4 x 4 at 16 ..). 0 for a bad side or
    level. */
static inline unsigned sh4der_mipmask_offset(unsigned side, unsigned level) {
    const unsigned n = sh4der_mipmask_levels(side);
    unsigned k;

    if (!n || level >= n) return 0u;
    k = n - 1u - level;
    return 6u + 2u * (((1u << (2u * k)) - 1u) / 3u);
}

/** \brief The bytes of a whole mipmapped 16-bit texture of side `side` (every level), 0 for a bad side. */
static inline unsigned sh4der_mipmask_bytes(unsigned side) {
    return sh4der_mipmask_levels(side) ? sh4der_mipmask_offset(side, 0u) + 2u * side * side : 0u;
}

/** \brief A texel's place in a twiddled square: y's bits in the even places, x's in the odd. */
static inline unsigned sh4der_mipmask_twiddle(unsigned x, unsigned y) {
    unsigned r = 0u, i;

    for (i = 0; i < 10u; i++) r |= (((y >> i) & 1u) << (2u * i)) | (((x >> i) & 1u) << (2u * i + 1u));
    return r;
}

/** \brief The 16-bit word of texel (x, y) of level `level` in a mipmapped texture of side `side` (x, y below the
    level's side, side >> level). */
static inline unsigned sh4der_mipmask_index(unsigned side, unsigned level, unsigned x, unsigned y) {
    return (sh4der_mipmask_offset(side, level) >> 1) + sh4der_mipmask_twiddle(x, y);
}

/** \brief An 8-bit colour (0xRRGGBB) as RGB565, each channel truncated. */
static inline uint16_t sh4der_mipmask_565(uint32_t rgb) {
    return (uint16_t)((((rgb >> 16) & 255u) >> 3) << 11 | (((rgb >> 8) & 255u) >> 2) << 5 | ((rgb & 255u) >> 3));
}

/** \brief Every texel of one level in one colour (RGB565). */
static inline void sh4der_mipmask_fill(uint16_t *tex, unsigned side, unsigned level, uint16_t c) {
    const unsigned s = side >> level, at = sh4der_mipmask_offset(side, level) >> 1;
    unsigned i;

    if (!sh4der_mipmask_levels(side) || !s) return;
    for (i = 0; i < s * s; i++) tex[at + i] = c;
}

/* ---- the level rule: the expected result ---- */

/** \brief x cut to 8 significant bits (toward zero): the chip's 8-bit numbers. */
static inline float sh4der_mipmask_cut8(float x) {
    union { float f; uint32_t u; } b;

    b.f = x;
    b.u &= 0xffff0000u;
    return b.f;
}

/** \brief The length of two derivative numerators as the chip makes it: the larger plus 27146 / 65536 of the smaller. */
static inline float sh4der_mipmask_len(float a, float b) {
    const float x = sh4der_abs_(a), y = sh4der_abs_(b);

    return x > y ? x + y * ((float)SH4DER_MIPMASK_LEN_K * (1.0f / 65536.0f)) : y + x * ((float)SH4DER_MIPMASK_LEN_K * (1.0f / 65536.0f));
}

/** \brief A polygon's K from three of its corners on screen (x, y in pixels, z = 1/w, u, v), for a texture of side
    `side` under mip bias code `bias` (1 .. 15, a quarter level each, SH4DER_MIPMASK_BIAS_ONE none; 0 counts as 4):
    the longer of the two lengths of the derivative numerators at the screen origin, times the side and the bias over
    4, cut to 8 bits. 0 when the corners have no area on screen. */
static inline float sh4der_mipmask_k(const sh4der_sqsend_rec_t *a, const sh4der_sqsend_rec_t *b, const sh4der_sqsend_rec_t *c,
                                     unsigned side, unsigned bias) {
    const float x1 = b->x - a->x, y1 = b->y - a->y, x2 = c->x - a->x, y2 = c->y - a->y;
    const float det = x1 * y2 - x2 * y1;
    const float f0[3] = { a->z, a->u * a->z, a->v * a->z }, f1[3] = { b->z, b->u * b->z, b->v * b->z }, f2[3] = { c->z, c->u * c->z, c->v * c->z };
    float pa[3], pb[3], pc[3], inv, lx, ly;
    unsigned i;

    if (!(sh4der_abs_(det) > 1e-6f)) return 0.0f;
    inv = sh4der_div_(1.0f, det);
    for (i = 0; i < 3u; i++) {             /* the plane f = A x + B y + C of 1/w, u/w and v/w */
        const float d1 = f1[i] - f0[i], d2 = f2[i] - f0[i];

        pa[i] = (d1 * y2 - d2 * y1) * inv;
        pb[i] = (x1 * d2 - x2 * d1) * inv;
        pc[i] = f0[i] - pa[i] * a->x - pb[i] * a->y;
    }
    lx = sh4der_mipmask_len(pa[1] * pc[0] - pc[1] * pa[0], pa[2] * pc[0] - pc[2] * pa[0]);
    ly = sh4der_mipmask_len(pb[1] * pc[0] - pc[1] * pb[0], pb[2] * pc[0] - pc[2] * pb[0]);
    return sh4der_mipmask_cut8((lx > ly ? lx : ly) * (float)side * (float)(bias ? bias : SH4DER_MIPMASK_BIAS_ONE) * 0.25f);
}

/** \brief D at a pixel whose 1/w is `q` (above 0): texels of level 0 per pixel, from the polygon's K, with the chip's
    8-bit cuts of w, of w x w and of the product. The reciprocal is FSRRA's, refined by one Newton step: the 8-bit cut
    truncates, so a w a hair under a power of two would otherwise lose a whole step. */
static inline float sh4der_mipmask_d(float k, float q) {
    const float r = sh4der_recip_pos_(q);
    const float w = sh4der_mipmask_cut8(sh4der_fma_(r, 1.0f - q * r, r));

    return sh4der_mipmask_cut8(k * sh4der_mipmask_cut8(w * w));
}

/** \brief The level D picks among `levels` (0 the full size, held at levels - 1), and in *m the 8 bits of D under its
    power of two, 128 .. 255 (the trilinear fraction is m - 128, of 128; 128 below level 0). */
static inline unsigned sh4der_mipmask_level(float d, unsigned levels, unsigned *m) {
    union { float f; uint32_t u; } b;
    int e;

    b.f = d;
    e = (int)((b.u >> 23) & 255u) - 127;
    *m = 128u | ((b.u >> 16) & 127u);
    if (!(d >= 1.0f)) { *m = 128u; return 0u; }
    if (levels && (unsigned)e >= levels) return levels - 1u;
    return (unsigned)e;
}

/* ---- 2-D curves: a beam on the ground as a table ---- */

/** \brief A beam's brightness, 0 .. 1, at table place (u, v): u across the beam (0 .. 1, the axis at 0.5, the far
    corners' edges at 0 and 1), v along it (0 at the lamp, 1 at its reach). `spread` is the beam's half width at its
    reach over its reach. Zero outside the cone and past the reach. */
static inline float sh4der_mipmask_curve(unsigned shape, float u, float v, float spread) {
    const float lat = 2.0f * u - 1.0f, a = v;
    float t, r, s, fall, form, best;
    unsigned k;

    if (!(a > 0.0f) || a > 1.0f || sh4der_abs_(lat) > a) return 0.0f;
    t = sh4der_div_(lat, a);
    r = sh4der_sqrt_(a * a + lat * lat * spread * spread);
    s = sh4der_sat_(1.0f - r);
    fall = s * (2.0f - s) * sh4der_sat_(a * 8.0f);
    switch (shape) {
    case SH4DER_MIPMASK_SLAT:
        form = sh4der_frac_(sh4der_abs_(t) * 0.5f * (float)SH4DER_MIPMASK_SLATS + 0.31f) < 0.62f ? 1.0f - t * t : 0.0f;
        break;
    case SH4DER_MIPMASK_RAY:
        best = 0.0f;
        for (k = 0; k < SH4DER_MIPMASK_RAYS; k++) {
            const float at = -0.8f + 1.6f * (float)k * (1.0f / (float)(SH4DER_MIPMASK_RAYS - 1u));
            const float ray = sh4der_sat_(1.0f - sh4der_abs_(t - at) * (1.0f / 0.09f));

            if (ray > best) best = ray;
        }
        form = best + 0.2f * (1.0f - t * t);
        break;
    case SH4DER_MIPMASK_RING:
        form = (1.0f - t * t) * (sh4der_frac_(r * (float)SH4DER_MIPMASK_RINGS) < 0.5f ? 1.0f : 0.3f);
        break;
    default:
        form = (1.0f - t * t) * (1.0f - t * t);
    }
    return sh4der_sat_(fall * form);
}

/** \brief A value 0 .. 1 cut to `steps` levels above black (rounded; 0 steps leaves it smooth). */
static inline float sh4der_mipmask_steps(float x, unsigned steps) {
    return steps ? sh4der_floor_(sh4der_sat_(x) * (float)steps + 0.5f) * sh4der_div_(1.0f, (float)steps) : sh4der_sat_(x);
}

/** \brief The curve table: `side` x `side` twiddled RGB565 greys, texel (i, j) the curve at its middle, u = (i + 0.5)
    / side across, v = (j + 0.5) / side along, cut to `steps` levels. `tex` holds side x side words. */
static inline void sh4der_mipmask_curve_table(uint16_t *tex, unsigned side, unsigned shape, float spread, unsigned steps) {
    const float inv = sh4der_div_(1.0f, (float)side);
    unsigned i, j;

    for (j = 0; j < side; j++)
        for (i = 0; i < side; i++) {
            const float f = sh4der_mipmask_steps(sh4der_mipmask_curve(shape, ((float)i + 0.5f) * inv, ((float)j + 0.5f) * inv, spread), steps);
            const unsigned g = (unsigned)(f * 255.0f + 0.5f);

            tex[sh4der_mipmask_twiddle(i, j)] = sh4der_mipmask_565((g << 16) | (g << 8) | g);
        }
}

/** \brief A beam's quad on the ground, four world records in strip order (near left, near right, far left, far right;
    the last ended): from `apex` along the unit `fwd` to `reach`, across the unit `right`, `near_w` either side at the
    lamp and spread x reach at the far end. u and v are the curve table's places, affine in the world position, so the
    PVR's interpolation reads the table exactly. Returns 4, or 0 when the reach or the spread is not above 0. */
static inline unsigned sh4der_mipmask_beam(sh4der_sqsend_rec_t out[4], const float apex[3], const float fwd[3], const float right[3],
                                           float reach, float near_w, float spread, uint32_t argb) {
    unsigned i;
    float half, inv_half, inv_reach;

    if (!(reach > 0.0f) || !(spread > 0.0f)) return 0u;
    half = spread * reach;
    inv_half = sh4der_div_(1.0f, half);
    inv_reach = sh4der_div_(1.0f, reach);
    for (i = 0; i < 4u; i++) {
        const float along = (i & 2u) ? reach : 0.0f, w = (i & 2u) ? half : near_w, lat = (i & 1u) ? w : -w;

        out[i].flags = i == 3u ? 0xf0000000u : 0xe0000000u;
        out[i].x = apex[0] + fwd[0] * along + right[0] * lat;
        out[i].y = apex[1] + fwd[1] * along + right[1] * lat;
        out[i].z = apex[2] + fwd[2] * along + right[2] * lat;
        out[i].u = 0.5f + 0.5f * lat * inv_half;
        out[i].v = along * inv_reach;
        out[i].argb = argb;
        out[i].oargb = 0u;
    }
    return 4u;
}

#ifdef _arch_dreamcast
/** \brief A mipmapped RGB565 twiddled texture's header for the ground: `mode` SH4DER_MIPMASK_POINT, _BILINEAR or
    _TRI_A in the opaque list, _TRI_B (the next level, added with one and one, depth compare GEQUAL, no depth write) in
    the translucent list; `bias` the mip bias code (1 .. 15); `decal` 1 shows the texture as it is, 0 modulates it by
    the vertex colour. No culling. */
static inline void sh4der_mipmask_hdr(pvr_poly_hdr_t *hd, pvr_ptr_t tex, unsigned side, unsigned mode, unsigned bias, int decal) {
    static const int filter[SH4DER_MIPMASK_MODES] = { PVR_FILTER_NONE, PVR_FILTER_BILINEAR, PVR_FILTER_TRILINEAR1, PVR_FILTER_TRILINEAR2 };
    pvr_poly_cxt_t cxt;

    mode = mode < SH4DER_MIPMASK_MODES ? mode : SH4DER_MIPMASK_BILINEAR;
    pvr_poly_cxt_txr(&cxt, mode == SH4DER_MIPMASK_TRI_B ? PVR_LIST_TR_POLY : PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED,
                     (int)side, (int)side, tex, filter[mode]);
    cxt.txr.mipmap = PVR_MIPMAP_ENABLE;
    cxt.txr.mipmap_bias = (int)(bias >= 1u && bias <= 15u ? bias : SH4DER_MIPMASK_BIAS_ONE);
    cxt.txr.env = decal ? PVR_TXRENV_DECAL : PVR_TXRENV_MODULATE;
    cxt.gen.culling = PVR_CULLING_NONE;
    if (mode == SH4DER_MIPMASK_TRI_B) {
        cxt.blend.src = PVR_BLEND_ONE;
        cxt.blend.dst = PVR_BLEND_ONE;
        cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
        cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    }
    pvr_poly_compile(hd, &cxt);
}

/** \brief The curve table's header: the translucent list, RGB565 twiddled, the texture times the vertex colour and
    the vertex alpha (MODULATEALPHA: an RGB565 texel has no alpha, so under plain MODULATE the vertex alpha would be
    ignored), added with source alpha and one, u and v clamped, depth compare GEQUAL, no depth write, no culling;
    `filter` PVR_FILTER_NONE or PVR_FILTER_BILINEAR. */
static inline void sh4der_mipmask_curve_hdr(pvr_poly_hdr_t *hd, pvr_ptr_t tex, unsigned side, int filter) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, (int)side, (int)side, tex, filter);
    cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(hd, &cxt);
}
#endif

#endif /* SH4DER_MIPMASK_H */
