/*
   ███████╗██╗  ██╗██████╗  █████╗ ██╗   ██╗
   ╚██╗██╔╝██║  ██║██╔══██╗██╔══██╗╚██╗ ██╔╝
    ╚███╔╝ ███████║██████╔╝███████║ ╚████╔╝
    ██╔██╗ ╚════██║██╔══██╗██╔══██║  ╚██╔╝
   ██╔╝ ██╗     ██║██║  ██║██║  ██║   ██║
   ╚═╝  ╚═╝     ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝

   SH4DER-PVR: xray (a model's hidden part shown through what covers it, by the depth test's order)

   sh4der_xray.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: not used here.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: everything in the opaque list, in this order: the scene, then each hidden layer (sh4der_xray_cxt with
               SH4DER_XRAY_HIDDEN), then the model itself (SH4DER_XRAY_SOLID)
   Do:         send the hidden layers before the model; set the compare and the write on every header through
               sh4der_xray_cxt; give the hidden layers one flat colour each, or cull their back faces on the SH-4
   Do not:     put a hidden layer in the translucent list with autosort on or in the punch-through list (both ignore the
               compare); send the model before its hidden layers (it is then X-rayed everywhere); give a box a zero size
   See:        wiki/effects/xray.md (settings, human guide), README.md "The xray effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_xray.h
    \brief   A model's hidden part (a skeleton, a ghost of its body, anything on the same frame) drawn only where something
             else covers the model: a hen walks behind a fence and her bones show through the planks, while in the open she
             is an ordinary hen. No stencil, no read-back, no extra pass over the screen: the opaque list's depth test does it.

    How it works. The PVR's opaque list is drawn in the order it is sent. At each pixel it keeps the depth and the colour of
    the last polygon that passed the depth test; a polygon with depth write off still takes the pixel's colour when it passes,
    but leaves the depth as it was. Depth is 1 / w, so a larger value is nearer and the usual compare is GREATER.

      1. The scene (ground, walls, fences): the usual compare, depth write on.
      2. Each hidden layer (sh4der_xray_cxt(&cxt, SH4DER_XRAY_HIDDEN)): compare LESS, depth write off. It passes only where
         something already drawn is nearer than it, that is where the scene covers it.
      3. The model (SH4DER_XRAY_SOLID): GREATER, depth write on. In the open it is nearer than whatever is behind it and
         replaces the hidden layer; behind the fence it fails against the fence's depth and the hidden layer stays.

    The model must come after its hidden layers. Sent before them, the hidden layers pass LESS behind its own front faces
    and show through it everywhere (the whole model X-rayed: a look, not the effect). Two hidden layers (a dark ghost of the
    body, then the bones) keep the later one on top where both pass.

    The expected result. `sh4der_xray_tri` draws a screen triangle into an ID picture with the same rule (depth compare, write on or
    off, the last pass keeps its ID), sampling each pixel where the PVR does (`off`: 0.5 when bit 0 of the PVR's HALF_OFFSET
    register is set, which KallistiOS sets). Draw the same triangles in the same order on the PVR with one flat ID colour a
    layer, read the frame back, and `sh4der_xray_diff` counts the pixels that differ outside the one-pixel band round each
    edge, where the PVR's own fill rule decides. The same model checks any effect built on the depth test's order.

    Hidden layers in the translucent list: the chip-sorted list (autosort on) always uses GEQUAL and ignores the compare, so
    nothing is X-rayed. A list the program sorts itself (autosort off) uses each polygon's compare; check on a console that its
    blending shows the layer as wanted. Punch-through ignores the compare.

    KallistiOS: `cxt.depth.write` holds the hardware's "write off" bit, so use PVR_DEPTHWRITE_ENABLE and
    PVR_DEPTHWRITE_DISABLE, never true and false. sh4der_xray_cxt sets both fields.

    No allocation, no globals. SH4ZAM through sh4der_core.h (the reciprocal in the model).

    Maturity: wiki/features.md
    The effect: a hidden part of a model drawn only where the scene covers it.
    Typical use: a character's skeleton or outline through a wall; a buried thing seen through the ground.
    Use it for: any "seen through cover" look that the opaque list can carry.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_XRAY_H
#define SH4DER_XRAY_H

#include <stddef.h>
#include <stdint.h>
#include "sh4der_core.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#endif

/** \brief The PVR's depth compares, in the hardware's order (KallistiOS's pvr_depthcmp_mode_t has the same values). The
    new polygon's depth is compared with the stored one: LESS passes when the new one is smaller, that is farther. */
enum {
    SH4DER_XRAY_CMP_NEVER,
    SH4DER_XRAY_CMP_LESS,
    SH4DER_XRAY_CMP_EQUAL,
    SH4DER_XRAY_CMP_LEQUAL,
    SH4DER_XRAY_CMP_GREATER,
    SH4DER_XRAY_CMP_NOTEQUAL,
    SH4DER_XRAY_CMP_GEQUAL,
    SH4DER_XRAY_CMP_ALWAYS
};

/** \brief The two kinds of header: the model and the scene (SOLID), or a hidden layer (HIDDEN). */
enum {
    SH4DER_XRAY_SOLID,
    SH4DER_XRAY_HIDDEN
};

/** \brief 1 when a new depth `z` passes compare `cmp` against the stored depth `stored`; a compare outside 0 .. 7 fails. */
static inline int sh4der_xray_pass(int cmp, float z, float stored) {
    switch (cmp) {
    case SH4DER_XRAY_CMP_LESS:     return z < stored;
    case SH4DER_XRAY_CMP_EQUAL:    return z == stored;
    case SH4DER_XRAY_CMP_LEQUAL:   return z <= stored;
    case SH4DER_XRAY_CMP_GREATER:  return z > stored;
    case SH4DER_XRAY_CMP_NOTEQUAL: return z != stored;
    case SH4DER_XRAY_CMP_GEQUAL:   return z >= stored;
    case SH4DER_XRAY_CMP_ALWAYS:   return 1;
    default:                       return 0;
    }
}

/** \brief An ID picture for the expected result: `w` x `h` samples, an ID and a depth each (both arrays the caller's). Sample (i, j)
    sits at screen point ((i + off) x scale, (j + off) x scale): scale 1 for the full screen, 2 for every other pixel. */
typedef struct {
    uint16_t *id;
    float    *z;
    unsigned  w, h;
    float     scale, off;
} sh4der_xray_buf_t;

/** \brief Set up a picture; 0 and nothing written when an array is missing, a side is 0 or the scale is not over 0. */
static inline int sh4der_xray_buf_init(sh4der_xray_buf_t *b, uint16_t *id, float *z, unsigned w, unsigned h, float scale, float off) {
    if (!b || !id || !z || !w || !h || !(scale > 0.0f) || !sh4der_finite_(off)) return 0;
    b->id = id; b->z = z; b->w = w; b->h = h; b->scale = scale; b->off = off;
    return 1;
}

/** \brief Every sample to depth `z` and ID `id`: the background plane (KallistiOS puts it at a depth of 0.0001). */
static inline void sh4der_xray_clear(sh4der_xray_buf_t *b, float z, uint16_t id) {
    const unsigned n = b->w * b->h;
    unsigned i;

    for (i = 0; i < n; i++) { b->id[i] = id; b->z[i] = z; }
}

static inline float sh4der_xray_edge_(const float a[3], const float b[3], float px, float py) {
    return (b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0]);
}

/** \brief One screen triangle (x, y in pixels, z = 1 / w) into the picture with compare `cmp`, depth write on when `write`
    is 1, ID `id`. Both windings are drawn (the model of culling off); a sample on an edge counts as inside. A triangle with
    no area draws nothing. Returns the samples that passed. */
static inline unsigned sh4der_xray_tri(sh4der_xray_buf_t *b, const float a[3], const float p[3], const float c[3],
                                       int cmp, int write, uint16_t id) {
    float area = sh4der_xray_edge_(a, p, c[0], c[1]), inv, x0, x1, y0, y1, s;
    int i0, i1, j0, j1, i, j;
    unsigned n = 0;

    if (!(area > 0.0f || area < 0.0f) || !sh4der_finite_(area)) return 0;
    inv = area > 0.0f ? sh4der_recip_pos_(area) : -sh4der_recip_pos_(-area);
    x0 = a[0] < p[0] ? a[0] : p[0]; x0 = x0 < c[0] ? x0 : c[0];
    x1 = a[0] > p[0] ? a[0] : p[0]; x1 = x1 > c[0] ? x1 : c[0];
    y0 = a[1] < p[1] ? a[1] : p[1]; y0 = y0 < c[1] ? y0 : c[1];
    y1 = a[1] > p[1] ? a[1] : p[1]; y1 = y1 > c[1] ? y1 : c[1];
    s = sh4der_recip_pos_(b->scale);
    i0 = (int)sh4der_floor_(x0 * s - b->off) ; i1 = (int)sh4der_floor_(x1 * s - b->off) + 1;
    j0 = (int)sh4der_floor_(y0 * s - b->off) ; j1 = (int)sh4der_floor_(y1 * s - b->off) + 1;
    if (i0 < 0) i0 = 0;
    if (j0 < 0) j0 = 0;
    if (i1 > (int)b->w - 1) i1 = (int)b->w - 1;
    if (j1 > (int)b->h - 1) j1 = (int)b->h - 1;
    for (j = j0; j <= j1; j++) {
        const float py = ((float)j + b->off) * b->scale;

        for (i = i0; i <= i1; i++) {
            const float px = ((float)i + b->off) * b->scale;
            const float wa = sh4der_xray_edge_(p, c, px, py) * inv, wb = sh4der_xray_edge_(c, a, px, py) * inv;
            const float wc = 1.0f - wa - wb;
            const unsigned k = (unsigned)j * b->w + (unsigned)i;
            float z;

            if (wa < 0.0f || wb < 0.0f || wc < 0.0f) continue;
            z = wa * a[2] + wb * p[2] + wc * c[2];
            if (!sh4der_xray_pass(cmp, z, b->z[k])) continue;
            b->id[k] = id;
            if (write) b->z[k] = z;
            n++;
        }
    }
    return n;
}

/** \brief A strip of `n` vertices (n >= 3) into the picture: triangle k is vertices k, k + 1, k + 2. `xyz` points at the
    first vertex's x, and each next vertex is `stride` floats on (8 for a 32-byte PVR vertex record from its x). Returns
    the samples that passed. */
static inline unsigned sh4der_xray_strip(sh4der_xray_buf_t *b, const float *xyz, size_t stride, unsigned n, int cmp, int write, uint16_t id) {
    unsigned k, sum = 0;

    for (k = 0; k + 2u < n; k++)
        sum += sh4der_xray_tri(b, xyz + k * stride, xyz + (k + 1u) * stride, xyz + (k + 2u) * stride, cmp, write, id);
    return sum;
}

/** \brief Compare two ID pictures of `w` x `h`. `*differ` gets the samples whose IDs differ and that lie more than one
    sample from any change of ID in either picture; `*edge` gets the differing samples inside that band (the fill rule's
    share, not an error). */
static inline void sh4der_xray_diff(const uint16_t *a, const uint16_t *b, unsigned w, unsigned h, unsigned *differ, unsigned *edge) {
    unsigned i, j, d = 0, e = 0;

    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            const unsigned k = j * w + i;
            int near_edge = 0, di, dj;

            if (a[k] == b[k]) continue;
            for (dj = -1; dj <= 1 && !near_edge; dj++)
                for (di = -1; di <= 1; di++) {
                    const int x = (int)i + di, y = (int)j + dj;

                    if (x < 0 || y < 0 || x >= (int)w || y >= (int)h) continue;
                    if (a[(unsigned)y * w + (unsigned)x] != a[k] || b[(unsigned)y * w + (unsigned)x] != b[k]) { near_edge = 1; break; }
                }
            if (near_edge) e++; else d++;
        }
    if (differ) *differ = d;
    if (edge) *edge = e;
}

#ifdef _arch_dreamcast
/** \brief Set a polygon context's depth for `kind`: SH4DER_XRAY_HIDDEN (compare LESS, depth write off) or SH4DER_XRAY_SOLID
    (GREATER, write on). Call after pvr_poly_cxt_col / _txr and before pvr_poly_compile. Returns 0 and changes nothing when
    the context is not for the opaque list or the kind is neither. */
static inline int sh4der_xray_cxt(pvr_poly_cxt_t *cxt, int kind) {
    if (!cxt || cxt->list_type != PVR_LIST_OP_POLY) return 0;
    if (kind == SH4DER_XRAY_HIDDEN) {
        cxt->depth.comparison = PVR_DEPTHCMP_LESS;
        cxt->depth.write      = PVR_DEPTHWRITE_DISABLE;
    } else if (kind == SH4DER_XRAY_SOLID) {
        cxt->depth.comparison = PVR_DEPTHCMP_GREATER;
        cxt->depth.write      = PVR_DEPTHWRITE_ENABLE;
    } else {
        return 0;
    }
    return 1;
}
#endif

#endif /* SH4DER_XRAY_H */
