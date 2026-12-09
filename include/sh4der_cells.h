/*
    ██████╗███████╗██╗     ██╗     ███████╗
   ██╔════╝██╔════╝██║     ██║     ██╔════╝
   ██║     █████╗  ██║     ██║     ███████╗
   ██║     ██╔══╝  ██║     ██║     ╚════██║
   ╚██████╗███████╗███████╗███████╗███████║
    ╚═════╝╚══════╝╚══════╝╚══════╝╚══════╝

   SH4DER-PVR: cells from the depth test (a Voronoi pattern drawn by the PVR, one cone a point)

   sh4der_cells.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light. The pattern is drawn again every frame from the points' places.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: 32 points in a 256 x 256 RGB565 render target, a cone of 16 sides a point, radius 96 pixels, 1/w 2.0 at
               the tip and 0.5 at the rim, the fog table's far depth 64, seams from the fog table
               (sh4der_cells_fog_table)
   Do:         draw every point again near an edge (sh4der_cells_wraps) so the picture tiles; give each cone one flat
               colour; wait for the render before the fog table changes, and before another render loads its own table
   Do not:     share a frame's fog table with another effect that wants its own; send a cone with culling on (its
               triangles wind both ways once wrapped)
   See:        wiki/effects/cells.md (settings, human guide), README.md "The cells effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_cells.h
    \brief   Cells from the depth test: each pixel of a render target coloured by the nearest of many points, and
             darkened by its distance to it, from the opaque list's depth test and the fog table.

    The trick. Each point is drawn as a flat cone: triangles round it, 1/w highest at the point and lower toward the rim.
    1/w runs in a straight line across each triangle on the screen, so a pixel's 1/w falls in a straight line with its
    distance from the point (the distance of a polygon of `sides` sides, close to round at 16). With the depth compare
    GREATER and the depth write on, each pixel keeps the cone with the largest 1/w: the nearest point, and its colour.
    The fog table is read with the pixel's own 1/w, so with table fog on the table is any curve of the distance to the
    nearest point: dark seams where the pixel is far from every point, which is between the cells.

    Use. At load: compile the cones' header (sh4der_cells_hdr), set the fog colour, the far depth and the table
    (sh4der_cells_fog_table, KallistiOS's pvr_fog_table_custom). Each frame, into a render target's opaque list: for each
    point, sh4der_cells_wraps gives the places it is drawn (itself, and again across each edge it is near), and
    sh4der_cells_cone the cone's triangles at each, one strip of three a triangle.

    The expected result. sh4der_cells_depth is a cone's 1/w at a pixel, sh4der_cells_nearest the winner over a set of points with
    the wrap, and sh4der_cells_fog_at what the table gives a 1/w: enough to check a read-back pixel by pixel.

    No allocation, no globals. SH4ZAM through sh4der_core.h (sines and cosines).

    Maturity: wiki/features.md
    The effect: a moving pattern of cells (ice floes, cracked mud, stained glass, scales) drawn by the PVR.
    Typical use: an animated floor or wall texture, cellular noise for water, lava or a shield.
    Use it for: a cell pattern each frame with no per-pixel work on the SH-4.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_CELLS_H
#define SH4DER_CELLS_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_sqsend.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#endif

#define SH4DER_CELLS_SIDES     16u      /**< \brief Sides of a cone: 3 to SH4DER_CELLS_SIDES_MAX; 16 is close to round. */
#define SH4DER_CELLS_SIDES_MAX 32u
#define SH4DER_CELLS_RADIUS    96.0f    /**< \brief A cone's radius in pixels: past the farthest pixel any cell owns. */
#define SH4DER_CELLS_TIP_W     2.0f     /**< \brief 1/w at the point. */
#define SH4DER_CELLS_RIM_W     0.5f     /**< \brief 1/w at the rim. */
#define SH4DER_CELLS_FAR       64.0f    /**< \brief pvr_fog_far_depth: the table is read at 1/w x this (32 at the rim, 128 at the tip). */
#define SH4DER_CELLS_TABLE     129u     /**< \brief Entries of KallistiOS's custom fog table. */

#define SH4DER_CELLS_PI_       3.14159265358979f

/** \brief The places a point is drawn in a size x size picture that tiles: the point, and again moved by size across
    each edge within r of it (corners too). Returns how many (1 to 4) and fills ox, oy. */
static inline unsigned sh4der_cells_wraps(float x, float y, float r, float size, float ox[4], float oy[4]) {
    const float dx = x < r ? size : x > size - r ? -size : 0.0f;
    const float dy = y < r ? size : y > size - r ? -size : 0.0f;
    unsigned n = 0;

    ox[n] = x; oy[n] = y; n++;
    if (dx != 0.0f) { ox[n] = x + dx; oy[n] = y; n++; }
    if (dy != 0.0f) { ox[n] = x; oy[n] = y + dy; n++; }
    if (dx != 0.0f && dy != 0.0f) { ox[n] = x + dx; oy[n] = y + dy; n++; }
    return n;
}

/** \brief A cone at (x, y): `sides` triangles (3 to SH4DER_CELLS_SIDES_MAX), the first corner at angle `turn` (radians),
    radius r, 1/w `tip` at the point and `rim` at the rim, every vertex `argb`. Writes 3 x sides records into out, each
    triangle its own strip (the third vertex ends it). Returns the records written (0 for a side count out of range). */
static inline unsigned sh4der_cells_cone(sh4der_sqsend_rec_t *out, float x, float y, float r, unsigned sides, float turn,
                                         float tip, float rim, uint32_t argb) {
    const float step = 2.0f * SH4DER_CELLS_PI_ / (float)sides;
    float s0, c0;
    unsigned i;

    if (sides < 3u || sides > SH4DER_CELLS_SIDES_MAX) return 0;
    sh4der_sincos_(turn, &s0, &c0);
    for (i = 0; i < sides; i++) {
        sh4der_sqsend_rec_t *v = out + 3u * i;
        float s1, c1;

        sh4der_sincos_(turn + step * (float)(i + 1u), &s1, &c1);
        v[0].flags = 0xe0000000u; v[0].x = x;          v[0].y = y;          v[0].z = tip;
        v[1].flags = 0xe0000000u; v[1].x = x + r * c0; v[1].y = y + r * s0; v[1].z = rim;
        v[2].flags = 0xf0000000u; v[2].x = x + r * c1; v[2].y = y + r * s1; v[2].z = rim;
        v[0].u = v[0].v = v[1].u = v[1].v = v[2].u = v[2].v = 0.0f;
        v[0].argb = v[1].argb = v[2].argb = argb;
        v[0].oargb = v[1].oargb = v[2].oargb = 0u;
        s0 = s1; c0 = c1;
    }
    return 3u * sides;
}

/** \brief A cone's 1/w at the pixel sample (px, py), as the PVR fills it: falling in a straight line from `tip` at the
    point to `rim` at the edge of the polygon. Below 0 outside the cone. */
static inline float sh4der_cells_depth(float px, float py, float x, float y, float r, unsigned sides, float turn,
                                       float tip, float rim) {
    const float half = SH4DER_CELLS_PI_ / (float)sides, dx = px - x, dy = py - y;
    const float inv = sh4der_div_(1.0f, r * shz_cosf(half));   /* the inradius: the rim's chord at its middle */
    float most = 0.0f;
    unsigned i;

    for (i = 0; i < sides; i++) {                    /* the polygon distance: the largest reach onto a chord's normal */
        float s, c, d;

        sh4der_sincos_(turn + half * (float)(2u * i + 1u), &s, &c);
        d = dx * c + dy * s;
        if (d > most) most = d;
    }
    most *= inv;
    return most > 1.0f ? -1.0f : tip + (rim - tip) * most;
}

/** \brief One point of a cell picture: its place, its cone's rim 1/w (the tip is shared) and its id. */
typedef struct { float x, y, rim; unsigned id; } sh4der_cells_seed_t;

/** \brief The point whose cone wins at (px, py) in a size x size picture that tiles: its id, its 1/w and the runner-up's
    (below 0 when nothing else reaches the pixel). Returns 0 when no cone reaches it. */
static inline int sh4der_cells_nearest(const sh4der_cells_seed_t *seed, unsigned n, float size, float r, unsigned sides,
                                       float turn, float tip, float px, float py, unsigned *id, float *z1, float *z2) {
    unsigned i, k;

    *z1 = *z2 = -1.0f;
    *id = 0u;
    for (i = 0; i < n; i++) {
        float ox[4], oy[4];
        const unsigned m = sh4der_cells_wraps(seed[i].x, seed[i].y, r, size, ox, oy);

        for (k = 0; k < m; k++) {
            float z;

            if (sh4der_abs_(px - ox[k]) > r || sh4der_abs_(py - oy[k]) > r) continue;
            z = sh4der_cells_depth(px, py, ox[k], oy[k], r, sides, turn, tip, seed[i].rim);
            if (z > *z1) { *z2 = *z1; *z1 = z; *id = seed[i].id; }
            else if (z > *z2) *z2 = z;
        }
    }
    return *z1 >= 0.0f;
}

/** \brief The fog table for seams: each entry k stands for a scaled 1/w of 2^(k / 16) x (1 + (k % 16) / 16) (the PVR's
    index), which is a distance from the point of (tip - x / far) / (tip - rim) of the radius. The fog is 0 up to `d0` of
    the radius, rises to 1 at `d1` (smoothly), and holds there. bands > 0 adds that many rings of fog between the point
    and d1 (a contour map); the table has about 9 entries in the first third of the radius, so keep bands at 3 or less
    there. */
static inline void sh4der_cells_fog_table(float tbl[SH4DER_CELLS_TABLE], float far, float tip, float rim, float d0,
                                          float d1, unsigned bands) {
    unsigned k;

    for (k = 0; k < SH4DER_CELLS_TABLE; k++) {
        const float x = (float)(1u << (k >> 4)) * (float)(16u + (k & 15u)) * (1.0f / 16.0f);
        const float d = sh4der_div_(tip - sh4der_div_(x, far), tip - rim);
        float f = sh4der_clamp_(sh4der_div_(d - d0, d1 - d0), 0.0f, 1.0f);

        f = f * f * (3.0f - 2.0f * f);
        if (bands && d < d1) {   /* each ring half a period wide: near the point one entry is about 0.04 of the radius */
            const float ring = sh4der_div_(d * (float)bands, d1), frac = ring - sh4der_floor_(ring);
            const float g = 1.0f - sh4der_abs_(2.0f * frac - 1.0f);

            f = shz_fmaxf(f, 0.7f * sh4der_clamp_(2.0f * g - 1.0f, 0.0f, 1.0f));
        }
        tbl[k] = d < 0.0f ? 0.0f : f;
    }
}

/** \brief What the table gives a pixel of 1/w z, with the table's far depth: the entry pair round it, linearly (the PVR
    interpolates between an entry's two bytes), each entry as the byte KallistiOS writes. */
static inline float sh4der_cells_fog_at(const float tbl[SH4DER_CELLS_TABLE], float far, float z) {
    const float x = z * far;
    unsigned e = 0, k;
    float m, f, a, b;

    if (!(x >= 1.0f)) return (float)(unsigned)(sh4der_clamp_(tbl[0], 0.0f, 1.0f) * 255.0f) * (1.0f / 255.0f);
    while (e < 7u && x >= (float)(2u << e)) e++;
    m = x * (16.0f / (float)(1u << e)) - 16.0f;
    k = e * 16u + (unsigned)m;
    if (k >= SH4DER_CELLS_TABLE - 1u) k = SH4DER_CELLS_TABLE - 2u;
    f = m - (float)(unsigned)m;
    a = (float)(unsigned)(sh4der_clamp_(tbl[k], 0.0f, 1.0f) * 255.0f) * (1.0f / 255.0f);
    b = (float)(unsigned)(sh4der_clamp_(tbl[k + 1u], 0.0f, 1.0f) * 255.0f) * (1.0f / 255.0f);
    return a + (b - a) * f;
}

#ifdef _arch_dreamcast
/** \brief The cones' header for a render target's opaque list: untextured, depth GREATER with the write on, no culling,
    table fog on or off. */
static inline void sh4der_cells_hdr(pvr_poly_hdr_t *hd, int fog) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.depth.comparison = PVR_DEPTHCMP_GREATER;
    cxt.depth.write = PVR_DEPTHWRITE_ENABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.fog_type = fog ? PVR_FOG_TABLE : PVR_FOG_DISABLE;
    pvr_poly_compile(hd, &cxt);
}
#endif

#endif /* SH4DER_CELLS_H */
