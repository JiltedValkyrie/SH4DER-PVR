/* SH4DER-PVR: zone hand-over for mip-level masks (one ground texture passed from one place's pictures to the next
   place's, far levels first, so the next place shows on the horizon and then rolls in toward the camera)

   include/sh4der_mipzone.h
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light.

   A ground drawn through include/sh4der_mipmask.h shows a different picture at each distance, because each mip level
   of its texture is a picture of its own. This header moves such a ground from one zone to the next (grass plains to
   dunes, say) with one texture in video memory and no second ground pass.

   Each zone has a full set of level pictures in RAM. The texture in video memory holds the current zone's pictures in
   its large levels (near the camera) and the next zone's in its small levels (far away), so the next zone is what
   the horizon shows. Two moves change it:

   THE DAWN. Early in a zone the small levels (SH4DER_MIPZONE_FAR and smaller: 341 texels of a 256 x 256 texture) are
   blended, a little each frame, from the current zone's pictures to the next zone's (sh4der_mipzone_mix_level). They
   are small enough to write every frame.

   THE ROLL-IN. Near the zone's end the edge between the two zones' pictures comes toward the camera. It moves in
   small steps by raising the mip bias a quarter level at a time, which brings every band nearer. After
   SH4DER_MIPZONE_BIAS_STEPS steps the bias has brought the bands one whole level nearer; the next larger level is
   then given the next zone's picture (sh4der_mipzone_copy_level) and the bias goes back to 1.00, which leaves the
   edge where it was. sh4der_mipzone_roll gives the cut (the first level that shows the next zone) and the bias for a
   progress of 0 to 1; at 1 every level is the next zone's and the hand-over is done.

   Use.
     1. At load: fill each zone's level pictures in RAM (sh4der_mipmask_index). Load the first zone's whole into
        video memory.
     2. Each frame, with the PVR idle: for the dawn, sh4der_mipzone_mix_level into a small buffer for each level from
        SH4DER_MIPZONE_FAR up, then sh4der_mipzone_copy_level from that buffer into video memory. For the roll-in,
        sh4der_mipzone_roll; when the cut went down, sh4der_mipzone_copy_level for the level that changed, a part
        per frame if it is a large one (the largest level of a 256 x 256 texture is 128 KB).
     3. Compile the ground's header with the bias sh4der_mipzone_roll gave (sh4der_mipmask_hdr) and draw the ground.

   Do:      write video memory only while no render reads the texture, or accept one frame that shows part of each
   Do not:  expect the bias alone to finish the roll-in: the largest bias is 3.75, under two levels
   See:     wiki/effects/mipzone.md (settings, human guide), README.md "The mipzone hand-over"
   Maturity: wiki/features.md

   No allocation, no globals, no KallistiOS: the destination of a copy is any memory, video memory included. */

#ifndef SH4DER_MIPZONE_H
#define SH4DER_MIPZONE_H

#include <stdint.h>
#include "sh4der_mipmask.h"

#define SH4DER_MIPZONE_FAR         4u   /**< \brief The first level that shows the next zone before the roll-in (16 x 16 of a 256 x 256 texture). */
#define SH4DER_MIPZONE_BIAS_STEPS  4u   /**< \brief Bias steps per level of the roll-in: codes 4, 5, 6, 7, then the next level changes hands. */

/** \brief The 16-bit words of one level of a mipmapped texture of side `side`, 0 for a bad side or level. */
static inline unsigned sh4der_mipzone_level_words(unsigned side, unsigned level) {
    const unsigned n = sh4der_mipmask_levels(side);

    return n && level < n ? (side >> level) * (side >> level) : 0u;
}

/** \brief Two RGB565 colours blended: t of 0 gives a, 256 gives b. */
static inline uint16_t sh4der_mipzone_mix565(uint16_t a, uint16_t b, unsigned t) {
    const unsigned ar = a >> 11, ag = (a >> 5) & 63u, ab = a & 31u, br = b >> 11, bg = (b >> 5) & 63u, bb = b & 31u;
    const unsigned u = 256u - (t > 256u ? 256u : t), w = 256u - u;

    return (uint16_t)((((ar * u + br * w + 128u) >> 8) << 11) | (((ag * u + bg * w + 128u) >> 8) << 5) | ((ab * u + bb * w + 128u) >> 8));
}

/** \brief One level blended between two whole textures' pictures of it: `out` gets the level's words (texel order as
    in the textures), each `t` of the way from `a`'s to `b`'s (0 .. 256). `a` and `b` are whole mipmapped textures of
    side `side`. Returns the words written. */
static inline unsigned sh4der_mipzone_mix_level(uint16_t *out, const uint16_t *a, const uint16_t *b, unsigned side, unsigned level, unsigned t) {
    const unsigned n = sh4der_mipzone_level_words(side, level), at = sh4der_mipmask_offset(side, level) >> 1;
    unsigned i;

    for (i = 0; i < n; i++) out[i] = sh4der_mipzone_mix565(a[at + i], b[at + i], t);
    return n;
}

/** \brief `count` words of one level, from word `first` of the level, into the whole texture `dst` from `src`, the
    level's own words (as sh4der_mipzone_mix_level writes them, or a whole texture's level: src_whole 1). The count is
    cut at the level's end. `dst` may be video memory. Returns the words written. */
static inline unsigned sh4der_mipzone_copy_level(uint16_t *dst, const uint16_t *src, int src_whole, unsigned side, unsigned level,
                                                 unsigned first, unsigned count) {
    const unsigned n = sh4der_mipzone_level_words(side, level), at = sh4der_mipmask_offset(side, level) >> 1;
    const uint16_t *s = src_whole ? src + at : src;
    unsigned i;

    if (first >= n) return 0u;
    if (count > n - first) count = n - first;
    for (i = 0; i < count; i++) dst[at + first + i] = s[first + i];
    return count;
}

/** \brief The roll-in at progress `p` (0 .. 1) from a far cut of `far` (the first level that shows the next zone when
    it starts, SH4DER_MIPZONE_FAR): *cut the first level that shows the next zone now (far down to 0), *bias the mip
    bias code to draw the ground with (4 .. 7). Returns the step, 0 .. far x SH4DER_MIPZONE_BIAS_STEPS; at the last
    one the cut is 0 and the bias 4: the next zone everywhere. */
static inline unsigned sh4der_mipzone_roll(float p, unsigned far, unsigned *cut, unsigned *bias) {
    const unsigned steps = far * SH4DER_MIPZONE_BIAS_STEPS;
    unsigned k = p > 0.0f ? (unsigned)(p * (float)steps) : 0u;

    if (k > steps) k = steps;
    *cut = far - k / SH4DER_MIPZONE_BIAS_STEPS;
    *bias = SH4DER_MIPMASK_BIAS_ONE + k % SH4DER_MIPZONE_BIAS_STEPS;
    return k;
}

/** \brief Where the edge between the two zones lies under a cut and a bias code: the D (texels of level 0 per pixel,
    sh4der_mipmask_d at bias 1.00) at and above which a pixel shows the next zone. 0 for a cut of 0. */
static inline float sh4der_mipzone_edge(unsigned cut, unsigned bias) {
    return cut ? (float)(1u << cut) * (float)SH4DER_MIPMASK_BIAS_ONE * sh4der_div_(1.0f, (float)(bias ? bias : SH4DER_MIPMASK_BIAS_ONE)) : 0.0f;
}

#endif /* SH4DER_MIPZONE_H */
