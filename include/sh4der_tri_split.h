/* SH4DER-PVR: split one large triangle into smaller ones.
   include/sh4der_tri_split.h
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM.

   What it is. A triangle that covers much of the screen is cut into n x n smaller triangles
   that together cover exactly the same area. Corner positions of every piece lie on a regular
   grid between the three original corners, so no gap or overlap appears between pieces.

   How to use it. Call sh4der_tri_split_count(n) to size the output, then
   sh4der_tri_split_xyz(out, abc, n). abc is the three corners as nine floats (screen x, screen
   y, 1/w for each); out receives nine floats per piece, every piece wound as the original.
   Send each piece as its own three-vertex strip. Screen x, y and 1/w are linear in screen
   space, so they split exactly.

   Texture coordinates and colours are not linear in screen space on a perspective triangle.
   The routine splits any three values per corner, so pack them as values that are: for each
   corner put (u/w, v/w, 1/w) in the x, y, z slots (u and v times that corner's 1/w), split with
   the same n, then sh4der_tri_split_unpack turns each new corner back into (u, v). A colour
   goes the same way, two channels per call (r/w, g/w, 1/w).

   Settings. n is 1 (a copy) up to SH4DER_TRI_SPLIT_MAX. The wiki page for the Tile Accelerator
   cost of splitting is wiki/effects/tri-split.md.
   Maturity: wiki/features.md */

#ifndef SH4DER_TRI_SPLIT_H
#define SH4DER_TRI_SPLIT_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define SH4DER_TRI_SPLIT_MAX 16u
#define SH4DER_TRI_SPLIT_VALUES 9u   /* floats per triangle: three corners of x, y, 1/w */

/* Triangles that n x n pieces make. */
static inline uint32_t sh4der_tri_split_count(uint32_t n) {
    return n * n;
}

static inline void sh4der_tri_split_corner(float *out, const float *abc, uint32_t i, uint32_t j,
                                           float step) {
    const float fi = (float)i * step;
    const float fj = (float)j * step;
    uint32_t k;

    for (k = 0u; k < 3u; k++)
        out[k] = abc[k] + (abc[3u + k] - abc[k]) * fi + (abc[6u + k] - abc[k]) * fj;
}

static inline void sh4der_tri_split_put(float *out, const float *abc, uint32_t i0, uint32_t j0,
                                        uint32_t i1, uint32_t j1, uint32_t i2, uint32_t j2,
                                        float step) {
    sh4der_tri_split_corner(out, abc, i0, j0, step);
    sh4der_tri_split_corner(out + 3, abc, i1, j1, step);
    sh4der_tri_split_corner(out + 6, abc, i2, j2, step);
}

/* Returns the number of pieces written (n * n); 0 when n is 0 or above the maximum.
   Pieces keep the original's winding: their corners go in the same order round the grid. */
static inline uint32_t sh4der_tri_split_xyz(float *out, const float *abc, uint32_t n) {
    const float step = n ? shz_invf((float)n) : 0.0f;
    uint32_t count = 0u;
    uint32_t i;
    uint32_t j;

    if (n == 0u || n > SH4DER_TRI_SPLIT_MAX)
        return 0u;
    for (i = 0u; i < n; i++) {
        for (j = 0u; i + j < n; j++) {
            sh4der_tri_split_put(out + count * SH4DER_TRI_SPLIT_VALUES, abc, i, j, i + 1u, j,
                                 i, j + 1u, step);
            count++;
            if (i + j + 1u < n) {
                sh4der_tri_split_put(out + count * SH4DER_TRI_SPLIT_VALUES, abc, i + 1u, j,
                                     i + 1u, j + 1u, i, j + 1u, step);
                count++;
            }
        }
    }
    return count;
}

/* The values a perspective-correct split gives: for each of the `count` pieces in `packed`
   (nine floats each, from sh4der_tri_split_xyz on corners packed as (a/w, b/w, 1/w)), writes
   six floats to out, (a, b) for each corner. 1/w must not be 0. */
static inline void sh4der_tri_split_unpack(float *out, const float *packed, uint32_t count) {
    uint32_t c;

    for (c = 0u; c < count * 3u; c++) {
        const float *v = packed + c * 3u;
        const float w = shz_invf(v[2]);

        out[c * 2u] = v[0] * w;
        out[c * 2u + 1u] = v[1] * w;
    }
}

#endif /* SH4DER_TRI_SPLIT_H */
