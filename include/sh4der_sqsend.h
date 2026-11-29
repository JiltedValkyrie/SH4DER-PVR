/* SH4DER-PVR: direct store-queue vertex submission (thin forward to SH4ZAM-DCE shz_dce_sqsend.h)

   include/sh4der_sqsend.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE. Dreamcast math & cache helpers: SH4ZAM, Copyright (C) 2025, 2026 Falco Girgis (MIT).
   Runs on KallistiOS (see its LICENSE); nothing of KallistiOS is copied or changed.

   RECOMMENDED (console: demo/psm/sqbench/, build sqb1, 2026-11-28, one console, 11,000 verts/frame)
   Cost:       MEASURED on one console (2026-11-28, sqb1): 2.71 ms / 246 ns per vertex (down from
               7.21 ms / 655 ns per vertex for 8 KB ta_run staging — 2.66x faster, 4.50 ms/frame
               saved; within 1 ns/vertex of the 2.70 ms / 245 ns/vertex pvr_prim bus floor).
   Start with: pack textured vertices into 32-byte shz_dce_sqsend_gvtx_t (1 SH-4 OC line) and
               untextured vertices into 16-byte shz_dce_sqsend_mvtx_t (2 per OC line), then submit
               strips inside pvr_list_begin()..pvr_list_end() with shz_dce_sqsend_begin /
               _ground_aos / _model_aos / _end (or the sh4der_sqsend_* aliases below).
   Status:     MEASURED on one console (sqb1, 2026-11-28); host-tested (test/sqsend_test.c and
               third_party/sh4zam-dce/tests/host/sqsend_test.c).
   Do:         send the compiled pvr_poly_hdr_t before calling sh4der_sqsend_begin(), keep the hot
               strip loop inline (fits well inside the 8 KB SH-4 I-cache), and call
               sh4der_sqsend_end() before any KallistiOS pvr_prim / pvr_dr_* call or pvr_list_end().
   Do not:     call outside pvr_list_begin()..pvr_list_end() (SQ QACR0/QACR1 are locked to TA by
               pvr_list_begin); mix with buffered ta_run records without flushing them first.
   Maturity:   MEASURED v0.2 (backed by third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_sqsend.h)
   Needs:      SH4ZAM-DCE (<sh4zam_dce/shz_dce_sqsend.h>) and SH4ZAM (<sh4zam/shz_sh4zam.h>: uses
               SHZ_PREFETCH and shz_dcache_alloc_line directly). On Dreamcast: <dc/pvr.h> and
               <dc/sq.h>. Define SH4DER_CORE_NO_SH4ZAM for the plain-C host fallback without SH4ZAM.
*/

#ifndef SH4DER_SQSEND_H
#define SH4DER_SQSEND_H

#ifndef SH4DER_CORE_NO_SH4ZAM

#include <sh4zam_dce/shz_dce_sqsend.h>

#define SH4DER_SQSEND_CMD_VTX SHZ_DCE_SQSEND_CMD_VTX
#define SH4DER_SQSEND_CMD_EOL SHZ_DCE_SQSEND_CMD_EOL

typedef shz_dce_sqsend_gvtx_t sh4der_sqsend_gvtx_t;
typedef shz_dce_sqsend_mvtx_t sh4der_sqsend_mvtx_t;
typedef shz_dce_sqsend_rec_t  sh4der_sqsend_rec_t;
typedef shz_dce_sqsend_ref_t  sh4der_sqsend_ref_t;

#define sh4der_sqsend_pack_ground       shz_dce_sqsend_pack_ground
#define sh4der_sqsend_pack_model        shz_dce_sqsend_pack_model
#define sh4der_sqsend_pack_ground_rec   shz_dce_sqsend_pack_ground_rec
#define sh4der_sqsend_pack_model_rec    shz_dce_sqsend_pack_model_rec
#define sh4der_sqsend_ref_init          shz_dce_sqsend_ref_init
#define sh4der_sqsend_ref_emit          shz_dce_sqsend_ref_emit
#define sh4der_sqsend_ground_ref        shz_dce_sqsend_ground_ref
#define sh4der_sqsend_model_ref         shz_dce_sqsend_model_ref
#define sh4der_sqsend_ground_aos_ref    shz_dce_sqsend_ground_aos_ref
#define sh4der_sqsend_model_aos_ref     shz_dce_sqsend_model_aos_ref

#ifdef _arch_dreamcast
#define sh4der_sqsend_begin             shz_dce_sqsend_begin
#define sh4der_sqsend_end               shz_dce_sqsend_end
#define sh4der_sqsend_vtx               shz_dce_sqsend_vtx
#define sh4der_sqsend_vtx_col           shz_dce_sqsend_vtx_col
#define sh4der_sqsend_ground            shz_dce_sqsend_ground
#define sh4der_sqsend_model             shz_dce_sqsend_model
#define sh4der_sqsend_ground_aos        shz_dce_sqsend_ground_aos
#define sh4der_sqsend_model_aos         shz_dce_sqsend_model_aos
#endif

#else /* SH4DER_CORE_NO_SH4ZAM: plain-C host fallback without SH4ZAM headers */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SH4DER_SQSEND_CMD_VTX 0xe0000000u
#define SH4DER_SQSEND_CMD_EOL 0xf0000000u

typedef struct sh4der_sqsend_gvtx {
    float    x, y, iw;
    float    u, v;
    uint32_t argb;
    float    u2, v2;
} sh4der_sqsend_gvtx_t;

typedef struct sh4der_sqsend_mvtx {
    float    x, y, iw;
    uint32_t argb;
} sh4der_sqsend_mvtx_t;

typedef struct sh4der_sqsend_rec {
    uint32_t flags;
    float    x, y, z;
    float    u, v;
    uint32_t argb;
    uint32_t oargb;
} sh4der_sqsend_rec_t;

typedef char sh4der_sqsend_chk_gvtx_[sizeof(sh4der_sqsend_gvtx_t) == 32u ? 1 : -1];
typedef char sh4der_sqsend_chk_mvtx_[sizeof(sh4der_sqsend_mvtx_t) == 16u ? 1 : -1];
typedef char sh4der_sqsend_chk_rec_[sizeof(sh4der_sqsend_rec_t)   == 32u ? 1 : -1];

static inline void sh4der_sqsend_pack_ground(sh4der_sqsend_gvtx_t *dst,
                                             const float *scr_xyz3,
                                             const float *uv2,
                                             const uint32_t *argb,
                                             const float *uv2_alt,
                                             size_t n) {
    size_t i;
    for (i = 0u; i < n; i++) {
        sh4der_sqsend_gvtx_t *d = &dst[i];
        const float *s = &scr_xyz3[i * 3u];
        const float *t = &uv2[i * 2u];
        d->x = s[0]; d->y = s[1]; d->iw = s[2];
        d->u = t[0]; d->v = t[1]; d->argb = argb[i];
        if (uv2_alt) { d->u2 = uv2_alt[i * 2u]; d->v2 = uv2_alt[i * 2u + 1u]; }
        else         { d->u2 = 0.0f;            d->v2 = 0.0f; }
    }
}

static inline void sh4der_sqsend_pack_model(sh4der_sqsend_mvtx_t *dst,
                                            const float *scr_xyz3,
                                            const uint32_t *argb,
                                            size_t n) {
    size_t i;
    for (i = 0u; i < n; i++) {
        sh4der_sqsend_mvtx_t *d = &dst[i];
        const float *s = &scr_xyz3[i * 3u];
        d->x = s[0]; d->y = s[1]; d->iw = s[2]; d->argb = argb[i];
    }
}

typedef struct sh4der_sqsend_ref {
    sh4der_sqsend_rec_t *out;
    size_t n;
    size_t cap;
    size_t overflow;
} sh4der_sqsend_ref_t;

static inline void sh4der_sqsend_ref_init(sh4der_sqsend_ref_t *r, sh4der_sqsend_rec_t *buf, size_t cap) {
    r->out = buf; r->n = 0u; r->cap = cap; r->overflow = 0u;
}

static inline void sh4der_sqsend_ref_emit(sh4der_sqsend_ref_t *r, uint32_t flags,
                                          float x, float y, float iw, float u, float v, uint32_t argb) {
    if (r->n < r->cap) {
        sh4der_sqsend_rec_t *o = &r->out[r->n++];
        o->flags = flags; o->x = x; o->y = y; o->z = iw;
        o->u = u; o->v = v; o->argb = argb; o->oargb = 0u;
    } else {
        r->overflow++;
    }
}

static inline void sh4der_sqsend_ground_aos_ref(sh4der_sqsend_ref_t *r,
                                                const sh4der_sqsend_gvtx_t *row0,
                                                const sh4der_sqsend_gvtx_t *row1,
                                                size_t cols) {
    size_t c;
    if (cols < 2u) return;
    for (c = 0u; c + 1u < cols; c++) {
        const sh4der_sqsend_gvtx_t *a = &row0[c], *b = &row1[c];
        sh4der_sqsend_ref_emit(r, SH4DER_SQSEND_CMD_VTX, a->x, a->y, a->iw, a->u, a->v, a->argb);
        sh4der_sqsend_ref_emit(r, SH4DER_SQSEND_CMD_VTX, b->x, b->y, b->iw, b->u, b->v, b->argb);
    }
    {
        const sh4der_sqsend_gvtx_t *a = &row0[cols - 1u], *b = &row1[cols - 1u];
        sh4der_sqsend_ref_emit(r, SH4DER_SQSEND_CMD_VTX, a->x, a->y, a->iw, a->u, a->v, a->argb);
        sh4der_sqsend_ref_emit(r, SH4DER_SQSEND_CMD_EOL, b->x, b->y, b->iw, b->u, b->v, b->argb);
    }
}

static inline void sh4der_sqsend_model_aos_ref(sh4der_sqsend_ref_t *r,
                                               const sh4der_sqsend_mvtx_t *verts,
                                               const uint16_t *idx,
                                               size_t count) {
    size_t i;
    if (count < 3u) return;
    for (i = 0u; i + 1u < count; i++) {
        const sh4der_sqsend_mvtx_t *v = &verts[idx[i]];
        sh4der_sqsend_ref_emit(r, SH4DER_SQSEND_CMD_VTX, v->x, v->y, v->iw, 0.0f, 0.0f, v->argb);
    }
    {
        const sh4der_sqsend_mvtx_t *v = &verts[idx[count - 1u]];
        sh4der_sqsend_ref_emit(r, SH4DER_SQSEND_CMD_EOL, v->x, v->y, v->iw, 0.0f, 0.0f, v->argb);
    }
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_CORE_NO_SH4ZAM */

#endif /* SH4DER_SQSEND_H */
