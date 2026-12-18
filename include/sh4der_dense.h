/* SH4DER-PVR: dense lit meshes, the polygon header bits and the vertex buffer budget

   sh4der_dense.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE). Nothing of KallistiOS is
   copied or changed.
*/

/** \file    sh4der_dense.h
    \brief   What a game needs around KOSMOS Maths' lit mesh kernel (ksma_mesh_ram_lit.h) to
             draw tens of thousands of lit, textured triangles a frame: polygon headers that
             make the tile accelerator (TA) keep strips in pieces of six triangles, and the
             bytes each mesh stores in the frame's vertex buffer, so a frame never asks the
             buffer for more than it holds.

    Strip length. The TA cuts every strip into pieces and stores each piece's header words and
    its vertices in the vertex buffer. KallistiOS's pvr_poly_compile leaves the header's group
    bit (command word bit 23, KallistiOS's auto_strip_len) clear, and then the TA cuts after
    every two triangles. With the bit set and strip length 6, a long textured strip stores
    34 bytes a triangle instead of 54, and the TA takes it in faster. sh4der_dense_strip6 sets
    both on any compiled header; sh4der_dense_lit_header compiles the intensity header the lit
    kernel needs and sets them.

    The budget. When the vertex buffer fills, the TA stops working until the PVR is reset. So
    each mesh is charged what it can store before it is sent, and a mesh that does not fit is
    left out of that frame. sh4der_dense_strips_bytes gives the exact bytes of a strip list on
    the fast path; work it out once at load time. sh4der_dense_clip_bytes gives the most a mesh
    can store on the clipping path (ksma_mesh_draw), where each triangle may become two pieces
    of one triangle: charge that to a mesh the near plane cuts. Send meshes nearest first, so
    the cut meshes, which are near, are charged before the budget runs low.

    Calls:
      Load time: sh4der_dense_lit_header for each material, ksma_meshr_lit_bake for each mesh,
        sh4der_dense_strips_bytes and sh4der_dense_clip_bytes for each mesh.
      Each frame: sh4der_dense_budget_start, then for each mesh sh4der_dense_budget_take before
        it is sent, with the bytes of the path it takes.

    The byte counts and the budget are plain C with no KallistiOS in them: test/dense_test.c
    checks them on a host. The header calls are Dreamcast only.

    How to use the whole path: wiki/methods/dense-meshes.md
    The effect: nothing on screen by itself. Fewer bytes a triangle in the vertex buffer, and a
      frame that never overfills it.
    Use it for: dense meshes sent every frame by ksma_meshr_lit_send_ta.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_DENSE_H
#define SH4DER_DENSE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** \brief Triangles in one piece of a strip with the group bit and strip length 6. */
#define SH4DER_DENSE_PIECE_TRIS       6u

/** \brief Fewest vertices a strip needs to draw a triangle. */
#define SH4DER_DENSE_STRIP_MIN_VERTS  3u

/** \brief Vertices each piece holds beyond its triangles: the two that start a strip. */
#define SH4DER_DENSE_PIECE_EXTRA_VERTS 2u

/** \brief Bytes the TA stores for each piece's header words (ISP/TSP, TSP, texture). */
#define SH4DER_DENSE_PIECE_HDR_BYTES  12u

/** \brief Bytes the TA stores for one vertex: x, y, z, u, v and the intensity. */
#define SH4DER_DENSE_VTX_TEXTURED     24u

/** \brief Bytes for one vertex with 16-bit u and v (the header's 16-bit UV format). */
#define SH4DER_DENSE_VTX_UV16         20u

/** \brief Bytes for one untextured vertex: x, y, z and the intensity. */
#define SH4DER_DENSE_VTX_PLAIN        16u

/** \brief Vertices of a piece on the clipping path, where a triangle is a piece of its own. */
#define SH4DER_DENSE_CLIP_PIECE_VERTS 3u

/** \brief Pieces one triangle can become on the clipping path (a quad cut by the near plane). */
#define SH4DER_DENSE_CLIP_PIECES      2u

/** \brief Vertex buffer bytes kept back for the background polygon and the end-of-list words. */
#define SH4DER_DENSE_SLACK_BYTES      (64u * 1024u)

/** \brief sh4der_dense_strips_bytes' answer for a strip list that is not well formed. It never
    fits a budget. */
#define SH4DER_DENSE_BAD              0xffffffffu

/** \brief The frame's vertex buffer bytes still free. */
typedef struct {
    uint32_t left;
} sh4der_dense_budget_t;

/** \brief Bytes the TA stores for one strip of n vertices cut into pieces of six triangles:
    each piece keeps its header words and its own vertices, so neighbouring pieces repeat two
    vertices. 0 for n below 3. */
static inline uint32_t sh4der_dense_strip_bytes(uint32_t n, uint32_t vtx_bytes) {
    uint32_t tris;
    uint32_t pieces;

    if (n < SH4DER_DENSE_STRIP_MIN_VERTS) {
        return 0u;
    }
    tris = n - SH4DER_DENSE_PIECE_EXTRA_VERTS;
    pieces = (tris + SH4DER_DENSE_PIECE_TRIS - 1u) / SH4DER_DENSE_PIECE_TRIS;
    return SH4DER_DENSE_PIECE_HDR_BYTES * pieces
           + vtx_bytes * (tris + SH4DER_DENSE_PIECE_EXTRA_VERTS * pieces);
}

/** \brief Bytes the TA stores for a whole strip list on the fast path. The list is KOSMOS
    Maths' (ksma_mesh_t's strips and strips_len): a vertex count n, then n indices, again and
    again. SH4DER_DENSE_BAD when a strip has fewer than 3 vertices or runs past len. Load time. */
static inline uint32_t sh4der_dense_strips_bytes(const uint16_t *list, uint32_t len,
                                                 uint32_t vtx_bytes) {
    uint64_t bytes = 0u;
    uint32_t at = 0u;

    while (at < len) {
        const uint32_t n = list[at];

        /* The count word itself takes one entry, so at most len - at - 1 indices follow. */
        if (n < SH4DER_DENSE_STRIP_MIN_VERTS || n > len - at - 1u) {
            return SH4DER_DENSE_BAD;
        }
        bytes += sh4der_dense_strip_bytes(n, vtx_bytes);
        at += n + 1u;
    }
    return bytes >= SH4DER_DENSE_BAD ? SH4DER_DENSE_BAD : (uint32_t)bytes;
}

/** \brief The most a mesh of `tris` triangles can store on the clipping path: every triangle
    as two pieces of one triangle. For a ksma_mesh_t, tris is send_count - 2 strip_count. */
static inline uint32_t sh4der_dense_clip_bytes(uint32_t tris, uint32_t vtx_bytes) {
    const uint64_t piece = SH4DER_DENSE_PIECE_HDR_BYTES
                           + (uint64_t)SH4DER_DENSE_CLIP_PIECE_VERTS * vtx_bytes;
    const uint64_t bytes = (uint64_t)tris * SH4DER_DENSE_CLIP_PIECES * piece;

    return bytes >= SH4DER_DENSE_BAD ? SH4DER_DENSE_BAD : (uint32_t)bytes;
}

/** \brief Starts a frame's budget: the vertex buffer's size (pvr_init_params_t's
    vertex_buf_size) less `reserve`. Pass SH4DER_DENSE_SLACK_BYTES, plus the bytes of anything
    else the frame sends outside the budget. */
static inline void sh4der_dense_budget_start(sh4der_dense_budget_t *b, uint32_t vertex_buf_bytes,
                                             uint32_t reserve) {
    b->left = vertex_buf_bytes > reserve ? vertex_buf_bytes - reserve : 0u;
}

/** \brief Charges `bytes` and returns 1 when they fit; returns 0 and charges nothing when they
    do not, and the mesh is left out of the frame. */
static inline int sh4der_dense_budget_take(sh4der_dense_budget_t *b, uint32_t bytes) {
    if (bytes > b->left) {
        return 0;
    }
    b->left -= bytes;
    return 1;
}

#ifdef _arch_dreamcast
#include <stdbool.h>
#include <dc/pvr.h>

/** \brief Sets the group bit and strip length 6 on a header pvr_poly_compile made. */
static inline void sh4der_dense_strip6(pvr_poly_hdr_t *hdr) {
    hdr->m0.strip_len = PVR_STRIP_LEN_6;
    hdr->m0.auto_strip_len = true;
}

/** \brief Compiles the header the lit kernel sends its vertices after: the vertex colour an
    intensity (PVR_CLRFMT_INTENSITY), strip length 6, and the face colour, which the intensity
    scales, set to the light's colour (0 to 1 each). Changes cxt's colour format. Load time. */
static inline void sh4der_dense_lit_header(pvr_poly_hdr_t *hdr, pvr_poly_cxt_t *cxt, float r,
                                           float g, float b) {
    cxt->fmt.color = PVR_CLRFMT_INTENSITY;
    pvr_poly_compile(hdr, cxt);
    sh4der_dense_strip6(hdr);
    hdr->a = 1.0f;
    hdr->r = r;
    hdr->g = g;
    hdr->b = b;
}
#endif /* _arch_dreamcast */

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_DENSE_H */
