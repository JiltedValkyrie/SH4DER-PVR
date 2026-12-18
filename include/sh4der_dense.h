/* SH4DER-PVR: dense lit meshes, the polygon header for KOSMOS Maths' lit kernel

   sh4der_dense.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE). Nothing of KallistiOS is
   copied or changed.
*/

/** \file    sh4der_dense.h
    \brief   The polygon headers for drawing tens of thousands of lit, textured triangles a
             frame with KOSMOS Maths' lit mesh kernel (ksma_meshr_lit_send_ta,
             ksma_mesh_ram_lit.h).

    Strip length. The tile accelerator (TA) cuts every strip into pieces and stores each
    piece's header words and its vertices in the vertex buffer. The header's group bit
    (command word bit 23, KallistiOS's auto_strip_len) and strip length say how long a piece
    may be. Depending on the KallistiOS version, pvr_poly_compile gives pieces of two or of six
    triangles. With six, a long textured strip stores 34 bytes a triangle instead of 54, and
    the TA takes it in faster. sh4der_dense_strip6 sets six on a header from any version.

    The lit header. The kernel writes one light value a vertex, so the header's colour format
    is intensity, and the face colour, which that value scales, is the light's colour.

    The vertex buffer budget that goes with these headers is KOSMOS Maths' ksma_ta_bytes.h.

    How to use the whole path: wiki/methods/dense-meshes.md
    The effect: nothing on screen by itself. Fewer bytes a triangle in the vertex buffer.
    Use it for: meshes sent every frame by ksma_meshr_lit_send_ta, and any header whose strips
      are long.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_DENSE_H
#define SH4DER_DENSE_H

#include <stdbool.h>
#include <dc/pvr.h>

#ifdef __cplusplus
extern "C" {
#endif

/** \brief The face colour's alpha in the lit header: fully opaque. */
#define SH4DER_DENSE_FACE_ALPHA 1.0f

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
    hdr->a = SH4DER_DENSE_FACE_ALPHA;
    hdr->r = r;
    hdr->g = g;
    hdr->b = b;
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_DENSE_H */
