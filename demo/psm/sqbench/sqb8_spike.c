/* SH4DER-PVR: cold and warm operand cache, 16-byte against 32-byte store-queue sends.
   demo/psm/sqbench/sqb8_spike.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM, KallistiOS (sq_fast_cpy), SH4ZAM-DCE (shz_dce_sqsend.h).

   Compares the senders with the operand cache cold and warm, in one ~17-second autorun (PVR idle via
   sh4der_pvrx_wait_idle, 6 warmup + 30 counted frames/stage):

   Part A — Full Scene COLD (352 KB, 11,000 v) vs WARM (<14 KB contiguous OC-resident, 11,648 v):
     1. KOS pvr_dr          pvr_dr_target/commit (32B gnd + 16B mdl)
     2. dce reg-C           shz_dce_sqsend_ground_aos (32B) + _model_aos (16B)
     3. FMOV.D v1           baseline (32B gnd + 32B mdl)
     4. FMOV.D v2 SWP       xd0..xd14 ground (32B) + batch model (32B, 1 fschg, narrow "m")
     5. 16B+16B SWP         16B regular-grid ground (live u+=du) + 16B pf=2 model (0 fschg)
     6. shz_sq_memcpy32     SH4ZAM linear 32B copy (pre-ordered strip buffers)
     7. shz_sq_memcpy32_xm  SH4ZAM linear 32B back-bank copy (clobbers XMTRX)
     8. KOS sq_fast_cpy     KallistiOS sq_fast_cpy linear 32B copy

   Part B — Isolated COLD Models (5,000 v from 2,500 unique verts, OC flushed every frame):
     32B FMOV.D v1 (80 KB) vs 32B FMOV.D v2 SWP (80 KB) vs 16B reg-C (40 KB) at pf=0,1,2,4
     vs 16B ASM SWP at pf=1 and pf=2 vs 32B shz_sq_memcpy32 (160 KB linear ref).

   Part C — Isolated COLD Ground (6,000 v from 3,100 unique verts, OC flushed every frame):
     32B FMOV.D v1 (99 KB) vs 32B FMOV.D v2 xd (99 KB) vs 16B ASM ground (49.6 KB, about 8 B/v)
     vs 32B shz_sq_memcpy32 (192 KB linear ref).
*/

#include <kos.h>
#include <dc/sq.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include <sh4zam_dce/shz_dce_sqsend.h>

#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_suite.h"
#include "sh4der_pvrx.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifndef SQ8_TAG
#define SQ8_TAG sqb8
#endif
#ifndef SQ8_LIB
#define SQ8_LIB unknown
#endif
#define SQ8_STR_(x) #x
#define SQ8_STR(x)  SQ8_STR_(x)

#define PG_PREFIX "sqb8"
#define PG_LINES_MAX 160u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

/* Cold full-town dimensions (11,000 vertices/frame, 352 KB linear) */
#define G_ROWS    31u
#define G_COLS    100u
#define G_VERTS   (G_ROWS * G_COLS)
#define G_STRIPS  (G_ROWS - 1u)
#define G_OUT     (G_STRIPS * G_COLS * 2u)

#define M_VERTS   2500u
#define M_STRIPS  500u
#define M_SLEN    10u
#define M_OUT     (M_STRIPS * M_SLEN)
#define COLD_V    (G_OUT + M_OUT)

/* Warm OC-resident dimensions (<= 13.5 KB contiguous -> ZERO direct-mapped OC conflict misses!) */
#define WG_ROWS   3u
#define WG_COLS   64u
#define WG_VERTS  (WG_ROWS * WG_COLS)
#define WG_STRIPS (WG_ROWS - 1u)
#define WG_OUT    (WG_STRIPS * WG_COLS * 2u)    /* 256 verts */
#define WM_VERTS  128u
#define WM_STRIPS 16u
#define WM_SLEN   10u
#define WM_OUT    (WM_STRIPS * WM_SLEN)         /* 160 verts */
#define W_REPS    28u
#define WARM_V    ((WG_OUT + WM_OUT) * W_REPS)  /* 11,648 verts */

#define A_STAGES  8u
#define B_STAGES  9u
#define C_STAGES  4u
#define SKIP      6u
#define COUNTED   30u
#define FRAMES    (SKIP + COUNTED)
#define TEX_SIDE  64u

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

/* Cold scene source arrays */
static float    g_scr[G_VERTS * 3u] __attribute__((aligned(32)));
static float    g_uv[G_VERTS * 2u]  __attribute__((aligned(32)));
static uint32_t g_col[G_VERTS]      __attribute__((aligned(32)));
static float    m_scr[M_VERTS * 3u] __attribute__((aligned(32)));
static uint32_t m_col[M_VERTS]      __attribute__((aligned(32)));
static uint16_t m_idx[M_STRIPS * M_SLEN + 8u] __attribute__((aligned(32)));

static shz_dce_sqsend_gvtx_t g_aos[G_VERTS] __attribute__((aligned(32)));
static shz_dce_sqsend_mvtx_t g_16[G_VERTS]  __attribute__((aligned(32)));
static shz_dce_sqsend_mvtx_t m_aos[M_VERTS] __attribute__((aligned(32)));
static shz_dce_sqsend_rec_t  g_rec[G_VERTS] __attribute__((aligned(32)));
static shz_dce_sqsend_rec_t  m_rec[M_VERTS] __attribute__((aligned(32)));

static pvr_vertex_t pre_g[G_OUT] __attribute__((aligned(32)));
static pvr_vertex_t pre_m[M_OUT] __attribute__((aligned(32)));

/* Warm contiguous working sets (each <= 13.5 KB -> 100% OC-resident, zero mod-16KB conflict) */
static struct {
    shz_dce_sqsend_gvtx_t g_aos[WG_VERTS]; /* 6,144 B */
    shz_dce_sqsend_mvtx_t m_aos[WM_VERTS]; /* 2,048 B */
    uint16_t idx[WM_OUT + 8u];             /*   336 B -> 8,528 B total */
} w_aos __attribute__((aligned(32)));

static struct {
    shz_dce_sqsend_rec_t g_rec[WG_VERTS];  /* 6,144 B */
    shz_dce_sqsend_rec_t m_rec[WM_VERTS];  /* 4,096 B */
    uint16_t idx[WM_OUT + 8u];             /*   336 B -> 10,576 B total */
} w_rec __attribute__((aligned(32)));

static struct {
    shz_dce_sqsend_mvtx_t g_16[WG_VERTS];  /* 3,072 B */
    shz_dce_sqsend_mvtx_t m_16[WM_VERTS];  /* 2,048 B */
    uint16_t idx[WM_OUT + 8u];             /*   336 B -> 5,456 B total */
} w_16 __attribute__((aligned(32)));

static struct {
    pvr_vertex_t pre_g[WG_OUT];            /* 8,192 B */
    pvr_vertex_t pre_m[WM_OUT];            /* 5,120 B -> 13,312 B total */
} w_lin __attribute__((aligned(32)));

static uint32_t oc_flush[8192] __attribute__((aligned(32)));
static volatile uint32_t sink_acc;

static uint16_t tex_src[TEX_SIDE * TEX_SIDE] __attribute__((aligned(32)));
static pvr_ptr_t tex_vram;
static pvr_poly_hdr_t hdr_ground, hdr_model;

static __attribute__((noinline)) void thrash_oc(void) {
    unsigned i;
    uint32_t s = 0u;
    for (i = 0u; i < 8192u; i += 8u) s += oc_flush[i];
    sink_acc ^= s;
}

static __attribute__((noinline)) void warm_region(const void *p, size_t bytes) {
    const volatile uint32_t *u = (const volatile uint32_t *)p;
    size_t i, n = bytes >> 2;
    uint32_t s = 0u;
    for (i = 0u; i < n; i += 8u) s += u[i];
    sink_acc ^= s;
}

/* ---- Generic 16B reg-C model sender parameterized by prefetch distance (0, 1, 2, 4) ---- */
static __attribute__((noinline)) void send_m_regc_pf(unsigned pf_dist) {
    unsigned s, i;
    uint32_t sq;
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    for (s = 0u; s < M_STRIPS; s++) {
        const uint16_t *idx = &m_idx[s * M_SLEN];
        if (pf_dist > 0u) {
            unsigned p;
            for (p = 0u; p < pf_dist && p < M_SLEN; p++) SHZ_PREFETCH(&m_aos[idx[p]]);
        }
        for (i = 0u; i + 1u < M_SLEN; i++) {
            const shz_dce_sqsend_mvtx_t *v = &m_aos[idx[i]];
            if (pf_dist > 0u && i + pf_dist < M_SLEN) SHZ_PREFETCH(&m_aos[idx[i + pf_dist]]);
            sq = shz_dce_sqsend_vtx_col(sq, PVR_CMD_VERTEX, v->x, v->y, v->iw, v->argb);
        }
        {
            const shz_dce_sqsend_mvtx_t *v = &m_aos[idx[M_SLEN - 1u]];
            sq = shz_dce_sqsend_vtx_col(sq, PVR_CMD_VERTEX_EOL, v->x, v->y, v->iw, v->argb);
        }
    }
    shz_dce_sqsend_end(sq);
}

/* ---- PART A: Cold & Warm Full-Scene Senders ---- */

static __attribute__((noinline)) void send_a_dr(int warm) {
    const unsigned reps = warm ? W_REPS : 1u;
    const unsigned gstr = warm ? WG_STRIPS : G_STRIPS;
    const unsigned gcol = warm ? WG_COLS : G_COLS;
    const unsigned mstr = warm ? WM_STRIPS : M_STRIPS;
    const shz_dce_sqsend_gvtx_t *ga = warm ? w_aos.g_aos : g_aos;
    const shz_dce_sqsend_mvtx_t *ma = warm ? w_aos.m_aos : m_aos;
    const uint16_t *mi = warm ? w_aos.idx : m_idx;
    unsigned rep, r, c, s, i;

    pvr_prim(&hdr_ground, sizeof hdr_ground);
    for (rep = 0u; rep < reps; rep++) {
        for (r = 0u; r < gstr; r++) {
            const shz_dce_sqsend_gvtx_t *r0 = &ga[r * gcol], *r1 = &ga[(r + 1u) * gcol];
            SHZ_PREFETCH(&r0[0]); SHZ_PREFETCH(&r1[0]);
            for (c = 0u; c + 1u < gcol; c++) {
                pvr_vertex_t *o;
                if (c + 2u < gcol) { SHZ_PREFETCH(&r0[c + 2u]); SHZ_PREFETCH(&r1[c + 2u]); }
                o = pvr_dr_target();
                o->flags = PVR_CMD_VERTEX; o->x = r0[c].x; o->y = r0[c].y; o->z = r0[c].iw;
                o->u = r0[c].u; o->v = r0[c].v; o->argb = r0[c].argb; o->oargb = 0u;
                pvr_dr_commit(o);
                o = pvr_dr_target();
                o->flags = PVR_CMD_VERTEX; o->x = r1[c].x; o->y = r1[c].y; o->z = r1[c].iw;
                o->u = r1[c].u; o->v = r1[c].v; o->argb = r1[c].argb; o->oargb = 0u;
                pvr_dr_commit(o);
            }
            {
                const unsigned lc = gcol - 1u;
                pvr_vertex_t *o = pvr_dr_target();
                o->flags = PVR_CMD_VERTEX; o->x = r0[lc].x; o->y = r0[lc].y; o->z = r0[lc].iw;
                o->u = r0[lc].u; o->v = r0[lc].v; o->argb = r0[lc].argb; o->oargb = 0u;
                pvr_dr_commit(o);
                o = pvr_dr_target();
                o->flags = PVR_CMD_VERTEX_EOL; o->x = r1[lc].x; o->y = r1[lc].y; o->z = r1[lc].iw;
                o->u = r1[lc].u; o->v = r1[lc].v; o->argb = r1[lc].argb; o->oargb = 0u;
                pvr_dr_commit(o);
            }
        }
    }
    pvr_prim(&hdr_model, sizeof hdr_model);
    for (rep = 0u; rep < reps; rep++) {
        for (s = 0u; s < mstr; s++) {
            const uint16_t *idx = &mi[s * M_SLEN];
            for (i = 0u; i + 1u < M_SLEN; i++) {
                const shz_dce_sqsend_mvtx_t *v = &ma[idx[i]];
                pvr_vertex_t *o;
                if (i + 2u < M_SLEN) SHZ_PREFETCH(&ma[idx[i + 2u]]);
                o = pvr_dr_target();
                o->flags = PVR_CMD_VERTEX; o->x = v->x; o->y = v->y; o->z = v->iw;
                o->u = 0.0f; o->v = 0.0f; o->argb = v->argb; o->oargb = 0u;
                pvr_dr_commit(o);
            }
            {
                const shz_dce_sqsend_mvtx_t *v = &ma[idx[M_SLEN - 1u]];
                pvr_vertex_t *o = pvr_dr_target();
                o->flags = PVR_CMD_VERTEX_EOL; o->x = v->x; o->y = v->y; o->z = v->iw;
                o->u = 0.0f; o->v = 0.0f; o->argb = v->argb; o->oargb = 0u;
                pvr_dr_commit(o);
            }
        }
    }
}

static __attribute__((noinline)) void send_a_regc(int warm) {
    const unsigned reps = warm ? W_REPS : 1u;
    const unsigned gstr = warm ? WG_STRIPS : G_STRIPS;
    const unsigned gcol = warm ? WG_COLS : G_COLS;
    const unsigned mstr = warm ? WM_STRIPS : M_STRIPS;
    const shz_dce_sqsend_gvtx_t *ga = warm ? w_aos.g_aos : g_aos;
    const shz_dce_sqsend_mvtx_t *ma = warm ? w_aos.m_aos : m_aos;
    const uint16_t *mi = warm ? w_aos.idx : m_idx;
    unsigned rep, r, s;
    uint32_t sq;

    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = shz_dce_sqsend_begin();
    for (rep = 0u; rep < reps; rep++)
        for (r = 0u; r < gstr; r++)
            sq = shz_dce_sqsend_ground_aos(sq, &ga[r * gcol], &ga[(r + 1u) * gcol], gcol);
    shz_dce_sqsend_end(sq);
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    for (rep = 0u; rep < reps; rep++)
        for (s = 0u; s < mstr; s++)
            sq = shz_dce_sqsend_model_aos(sq, ma, &mi[s * M_SLEN], M_SLEN);
    shz_dce_sqsend_end(sq);
}

static __attribute__((noinline)) void send_a_v1(int warm) {
    const unsigned reps = warm ? W_REPS : 1u;
    const unsigned gstr = warm ? WG_STRIPS : G_STRIPS;
    const unsigned gcol = warm ? WG_COLS : G_COLS;
    const unsigned mstr = warm ? WM_STRIPS : M_STRIPS;
    const shz_dce_sqsend_rec_t *gr = warm ? w_rec.g_rec : g_rec;
    const shz_dce_sqsend_rec_t *mr = warm ? w_rec.m_rec : m_rec;
    const uint16_t *mi = warm ? w_rec.idx : m_idx;
    unsigned rep, r, s;
    uint32_t sq;

    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = shz_dce_sqsend_begin();
    for (rep = 0u; rep < reps; rep++)
        for (r = 0u; r < gstr; r++)
            sq = shz_dce_sqsend_ground_fmovd(sq, &gr[r * gcol], &gr[(r + 1u) * gcol], gcol);
    shz_dce_sqsend_end(sq);
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    for (rep = 0u; rep < reps; rep++)
        for (s = 0u; s < mstr; s++)
            sq = shz_dce_sqsend_model_fmovd(sq, mr, &mi[s * M_SLEN], M_SLEN);
    shz_dce_sqsend_end(sq);
}

static __attribute__((noinline)) void send_a_v2_32b(int warm) {
    const unsigned reps = warm ? W_REPS : 1u;
    const unsigned gstr = warm ? WG_STRIPS : G_STRIPS;
    const unsigned gcol = warm ? WG_COLS : G_COLS;
    const unsigned mstr = warm ? WM_STRIPS : M_STRIPS;
    const shz_dce_sqsend_rec_t *gr = warm ? w_rec.g_rec : g_rec;
    const shz_dce_sqsend_rec_t *mr = warm ? w_rec.m_rec : m_rec;
    const uint16_t *mi = warm ? w_rec.idx : m_idx;
    unsigned rep, r;
    uint32_t sq;

    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = shz_dce_sqsend_begin();
    for (rep = 0u; rep < reps; rep++)
        for (r = 0u; r < gstr; r++)
            sq = shz_dce_sqsend_ground_fmovd_swp_xmtrx(sq, &gr[r * gcol], &gr[(r + 1u) * gcol], gcol);
    shz_dce_sqsend_end(sq);
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    for (rep = 0u; rep < reps; rep++)
        sq = shz_dce_sqsend_model_batch_fmovd_swp(sq, mr, mi, mstr, M_SLEN);
    shz_dce_sqsend_end(sq);
}

static __attribute__((noinline)) void send_a_zen16b(int warm) {
    const unsigned reps = warm ? W_REPS : 1u;
    const unsigned gstr = warm ? WG_STRIPS : G_STRIPS;
    const unsigned gcol = warm ? WG_COLS : G_COLS;
    const unsigned mstr = warm ? WM_STRIPS : M_STRIPS;
    const shz_dce_sqsend_mvtx_t *g16 = warm ? w_16.g_16 : g_16;
    const shz_dce_sqsend_mvtx_t *m16 = warm ? w_16.m_16 : m_aos;
    const uint16_t *mi = warm ? w_16.idx : m_idx;
    unsigned rep, r;
    uint32_t sq;

    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = shz_dce_sqsend_begin();
    for (rep = 0u; rep < reps; rep++)
        for (r = 0u; r < gstr; r++)
            sq = shz_dce_sqsend_ground_16b_swp(sq, &g16[r * gcol], &g16[(r + 1u) * gcol], gcol,
                                               0.0f, 0.25f, (float)r * 0.25f, (float)(r + 1u) * 0.25f);
    shz_dce_sqsend_end(sq);
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    for (rep = 0u; rep < reps; rep++)
        sq = shz_dce_sqsend_model_batch_16b_swp_pf2(sq, m16, mi, mstr, M_SLEN);
    shz_dce_sqsend_end(sq);
}

static __attribute__((noinline)) void send_a_shzsq(int warm) {
    const unsigned reps = warm ? W_REPS : 1u;
    const pvr_vertex_t *pg = warm ? w_lin.pre_g : pre_g;
    const pvr_vertex_t *pm = warm ? w_lin.pre_m : pre_m;
    const size_t bg = (warm ? WG_OUT : G_OUT) * sizeof(pvr_vertex_t);
    const size_t bm = (warm ? WM_OUT : M_OUT) * sizeof(pvr_vertex_t);
    unsigned rep;

    pvr_prim(&hdr_ground, sizeof hdr_ground);
    for (rep = 0u; rep < reps; rep++) shz_sq_memcpy32((void *)0xe0000000u, pg, bg);
    pvr_prim(&hdr_model, sizeof hdr_model);
    for (rep = 0u; rep < reps; rep++) shz_sq_memcpy32((void *)0xe0000000u, pm, bm);
}

static __attribute__((noinline)) void send_a_shzxm(int warm) {
    const unsigned reps = warm ? W_REPS : 1u;
    const pvr_vertex_t *pg = warm ? w_lin.pre_g : pre_g;
    const pvr_vertex_t *pm = warm ? w_lin.pre_m : pre_m;
    const size_t bg = (warm ? WG_OUT : G_OUT) * sizeof(pvr_vertex_t);
    const size_t bm = (warm ? WM_OUT : M_OUT) * sizeof(pvr_vertex_t);
    unsigned rep;

    pvr_prim(&hdr_ground, sizeof hdr_ground);
    for (rep = 0u; rep < reps; rep++) shz_sq_memcpy32_xmtrx((void *)0xe0000000u, pg, bg);
    pvr_prim(&hdr_model, sizeof hdr_model);
    for (rep = 0u; rep < reps; rep++) shz_sq_memcpy32_xmtrx((void *)0xe0000000u, pm, bm);
}

static __attribute__((noinline)) void send_a_sqfast(int warm) {
    const unsigned reps = warm ? W_REPS : 1u;
    const pvr_vertex_t *pg = warm ? w_lin.pre_g : pre_g;
    const pvr_vertex_t *pm = warm ? w_lin.pre_m : pre_m;
    const size_t ng = warm ? WG_OUT : G_OUT;
    const size_t nm = warm ? WM_OUT : M_OUT;
    unsigned rep;

    pvr_prim(&hdr_ground, sizeof hdr_ground);
    for (rep = 0u; rep < reps; rep++) sq_fast_cpy((void *)0xe0000000u, pg, ng);
    pvr_prim(&hdr_model, sizeof hdr_model);
    for (rep = 0u; rep < reps; rep++) sq_fast_cpy((void *)0xe0000000u, pm, nm);
}

/* ---- PART B: Isolated Cold Models Senders (5,000 v) ---- */

static __attribute__((noinline)) void send_b_m1_v1(void) {
    unsigned s; uint32_t sq;
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    for (s = 0u; s < M_STRIPS; s++)
        sq = shz_dce_sqsend_model_fmovd(sq, m_rec, &m_idx[s * M_SLEN], M_SLEN);
    shz_dce_sqsend_end(sq);
}
static __attribute__((noinline)) void send_b_m2_v2(void) {
    uint32_t sq;
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    sq = shz_dce_sqsend_model_batch_fmovd_swp(sq, m_rec, m_idx, M_STRIPS, M_SLEN);
    shz_dce_sqsend_end(sq);
}
static __attribute__((noinline)) void send_b_m7_z16p1(void) {
    uint32_t sq;
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    sq = shz_dce_sqsend_model_batch_16b_swp(sq, m_aos, m_idx, M_STRIPS, M_SLEN);
    shz_dce_sqsend_end(sq);
}
static __attribute__((noinline)) void send_b_m8_z16p2(void) {
    uint32_t sq;
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    sq = shz_dce_sqsend_model_batch_16b_swp_pf2(sq, m_aos, m_idx, M_STRIPS, M_SLEN);
    shz_dce_sqsend_end(sq);
}
static __attribute__((noinline)) void send_b_m9_shzsq(void) {
    pvr_prim(&hdr_model, sizeof hdr_model);
    shz_sq_memcpy32((void *)0xe0000000u, pre_m, sizeof pre_m);
}

static __attribute__((noinline)) void send_b_stage(unsigned st) {
    switch (st) {
        case 0u: send_b_m1_v1();    break;
        case 1u: send_b_m2_v2();    break;
        case 2u: send_m_regc_pf(0u); break;
        case 3u: send_m_regc_pf(1u); break;
        case 4u: send_m_regc_pf(2u); break;
        case 5u: send_m_regc_pf(4u); break;
        case 6u: send_b_m7_z16p1(); break;
        case 7u: send_b_m8_z16p2(); break;
        default: send_b_m9_shzsq(); break;
    }
}

/* ---- PART C: Isolated Cold Ground Senders (6,000 v) ---- */

static __attribute__((noinline)) void send_c_g1_v1(void) {
    unsigned r; uint32_t sq;
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = shz_dce_sqsend_begin();
    for (r = 0u; r < G_STRIPS; r++)
        sq = shz_dce_sqsend_ground_fmovd(sq, &g_rec[r * G_COLS], &g_rec[(r + 1u) * G_COLS], G_COLS);
    shz_dce_sqsend_end(sq);
}
static __attribute__((noinline)) void send_c_g2_v2xd(void) {
    unsigned r; uint32_t sq;
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = shz_dce_sqsend_begin();
    for (r = 0u; r < G_STRIPS; r++)
        sq = shz_dce_sqsend_ground_fmovd_swp_xmtrx(sq, &g_rec[r * G_COLS], &g_rec[(r + 1u) * G_COLS], G_COLS);
    shz_dce_sqsend_end(sq);
}
static __attribute__((noinline)) void send_c_g3_16b(void) {
    unsigned r; uint32_t sq;
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = shz_dce_sqsend_begin();
    for (r = 0u; r < G_STRIPS; r++)
        sq = shz_dce_sqsend_ground_16b_swp(sq, &g_16[r * G_COLS], &g_16[(r + 1u) * G_COLS], G_COLS,
                                           0.0f, 0.25f, (float)r * 0.25f, (float)(r + 1u) * 0.25f);
    shz_dce_sqsend_end(sq);
}
static __attribute__((noinline)) void send_c_g4_shzsq(void) {
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    shz_sq_memcpy32((void *)0xe0000000u, pre_g, sizeof pre_g);
}

static __attribute__((noinline)) void send_c_stage(unsigned st) {
    switch (st) {
        case 0u: send_c_g1_v1();    break;
        case 1u: send_c_g2_v2xd();  break;
        case 2u: send_c_g3_16b();   break;
        default: send_c_g4_shzsq(); break;
    }
}

/* ---- Results ---- */
typedef struct { unsigned us, nsv; } bench_t;

static bench_t res_cold[A_STAGES], res_warm[A_STAGES];
static bench_t res_b[B_STAGES];
static bench_t res_c[C_STAGES];

static const char *const a_name[A_STAGES] = {
    "1 KOS pvr_dr",
    "2 dce reg-C",
    "3 FMOV.D v1",
    "4 FMOV.D v2 SWP",
    "5 Zen 16B+16B",
    "6 shz_sq_cpy",
    "7 shz_sq_xmt*",
    "8 KOS sq_fast"
};
static const char *const a_short[A_STAGES] = {
    "1:dr", "2:rC", "3:v1", "4:v2", "5:16B", "6:sq", "7:xm", "8:kf"
};

static const char *const b_name[B_STAGES] = {
    "m1 32B FMOV v1",
    "m2 32B FMOV v2",
    "m3 16B rC pf=0",
    "m4 16B rC pf=1",
    "m5 16B rC pf=2",
    "m6 16B rC pf=4",
    "m7 16B Zen pf=1",
    "m8 16B Zen pf=2",
    "m9 32B shz_sq"
};
static const char *const b_short[B_STAGES] = {
    "32v1", "32v2", "rC0", "rC1", "rC2", "rC4", "Z16p1", "Z16p2", "shzSq"
};

static const char *const c_name[C_STAGES] = {
    "g1 32B FMOV v1",
    "g2 32B FMOV xd",
    "g3 16B Zen Gnd",
    "g4 32B shz_sq"
};

static void build_scene(void) {
    unsigned r, c, s, i, og, om;
    for (r = 0u; r < TEX_SIDE * TEX_SIDE; r++) {
        const unsigned tx = r & (TEX_SIDE - 1u), ty = r >> 6;
        tex_src[r] = ((tx >> 3) ^ (ty >> 3)) & 1u ? 0x6b4du : 0x528au;
    }
    for (r = 0u; r < G_ROWS; r++) {
        for (c = 0u; c < G_COLS; c++) {
            const unsigned idx = r * G_COLS + c;
            g_scr[idx * 3u + 0u] = 20.0f + (float)c * 6.0f;
            g_scr[idx * 3u + 1u] = 200.0f + (float)r * 8.0f;
            g_scr[idx * 3u + 2u] = 0.05f + (float)r * 0.01f;
            g_uv[idx * 2u + 0u]  = (float)c * 0.25f;
            g_uv[idx * 2u + 1u]  = (float)r * 0.25f;
            g_col[idx]           = 0xff608058u + ((r & 15u) << 8);
        }
    }
    for (i = 0u; i < M_VERTS; i++) {
        m_scr[i * 3u + 0u] = 80.0f + (float)(i % 64u) * 7.5f;
        m_scr[i * 3u + 1u] = 40.0f + (float)(i / 64u) * 4.0f;
        m_scr[i * 3u + 2u] = 0.20f + (float)(i & 15u) * 0.005f;
        m_col[i]           = 0xff907860u + ((i & 31u) << 16);
    }
    for (s = 0u; s < M_STRIPS; s++) {
        const unsigned base = (s * 5u) % (M_VERTS - M_SLEN);
        for (i = 0u; i < M_SLEN; i++) m_idx[s * M_SLEN + i] = (uint16_t)(base + i);
    }
    for (i = 0u; i < 8u; i++) m_idx[M_STRIPS * M_SLEN + i] = 0u;

    shz_dce_sqsend_pack_ground(g_aos, g_scr, g_uv, g_col, NULL, G_VERTS);
    shz_dce_sqsend_pack_model(g_16, g_scr, g_col, G_VERTS);
    shz_dce_sqsend_pack_model(m_aos, m_scr, m_col, M_VERTS);
    shz_dce_sqsend_pack_ground_rec(g_rec, g_scr, g_uv, g_col, G_VERTS);
    shz_dce_sqsend_pack_model_rec(m_rec, m_scr, m_col, M_VERTS);

    og = 0u;
    for (r = 0u; r < G_STRIPS; r++) {
        for (c = 0u; c < G_COLS; c++) {
            memcpy(&pre_g[og], &g_rec[r * G_COLS + c], 32u); pre_g[og++].flags = PVR_CMD_VERTEX;
            memcpy(&pre_g[og], &g_rec[(r + 1u) * G_COLS + c], 32u);
            pre_g[og++].flags = (c + 1u == G_COLS) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        }
    }
    om = 0u;
    for (s = 0u; s < M_STRIPS; s++) {
        for (i = 0u; i < M_SLEN; i++) {
            memcpy(&pre_m[om], &m_rec[m_idx[s * M_SLEN + i]], 32u);
            pre_m[om++].flags = (i + 1u == M_SLEN) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        }
    }

    /* Warm OC-resident tiny triangles (low PVR fillrate, exact same strip shapes) */
    for (r = 0u; r < WG_ROWS; r++) {
        for (c = 0u; c < WG_COLS; c++) {
            const unsigned idx = r * WG_COLS + c;
            const float x = 100.0f + (float)c * 4.0f, y = 100.0f + (float)r * 4.0f, iw = 0.25f;
            const float u = (float)c * 0.25f, v = (float)r * 0.25f;
            const uint32_t col = 0xff608058u;
            w_aos.g_aos[idx].x = x; w_aos.g_aos[idx].y = y; w_aos.g_aos[idx].iw = iw;
            w_aos.g_aos[idx].u = u; w_aos.g_aos[idx].v = v; w_aos.g_aos[idx].argb = col;
            w_16.g_16[idx].x = x; w_16.g_16[idx].y = y; w_16.g_16[idx].iw = iw; w_16.g_16[idx].argb = col;
            w_rec.g_rec[idx].flags = PVR_CMD_VERTEX; w_rec.g_rec[idx].x = x; w_rec.g_rec[idx].y = y;
            w_rec.g_rec[idx].z = iw; w_rec.g_rec[idx].u = u; w_rec.g_rec[idx].v = v;
            w_rec.g_rec[idx].argb = col; w_rec.g_rec[idx].oargb = 0u;
        }
    }
    for (i = 0u; i < WM_VERTS; i++) {
        const float x = 120.0f + (float)(i & 31u) * 3.0f, y = 150.0f + (float)(i >> 5) * 3.0f, iw = 0.30f;
        const uint32_t col = 0xff907860u;
        w_aos.m_aos[i].x = x; w_aos.m_aos[i].y = y; w_aos.m_aos[i].iw = iw; w_aos.m_aos[i].argb = col;
        w_16.m_16[i] = w_aos.m_aos[i];
        w_rec.m_rec[i].flags = PVR_CMD_VERTEX; w_rec.m_rec[i].x = x; w_rec.m_rec[i].y = y;
        w_rec.m_rec[i].z = iw; w_rec.m_rec[i].u = 0.0f; w_rec.m_rec[i].v = 0.0f;
        w_rec.m_rec[i].argb = col; w_rec.m_rec[i].oargb = 0u;
    }
    for (s = 0u; s < WM_STRIPS; s++) {
        const unsigned base = (s * 7u) % (WM_VERTS - WM_SLEN);
        for (i = 0u; i < WM_SLEN; i++) {
            const uint16_t v = (uint16_t)(base + i);
            w_aos.idx[s * WM_SLEN + i] = v;
            w_rec.idx[s * WM_SLEN + i] = v;
            w_16.idx[s * WM_SLEN + i]  = v;
        }
    }
    for (i = 0u; i < 8u; i++) w_aos.idx[WM_OUT + i] = w_rec.idx[WM_OUT + i] = w_16.idx[WM_OUT + i] = 0u;

    og = 0u;
    for (r = 0u; r < WG_STRIPS; r++) {
        for (c = 0u; c < WG_COLS; c++) {
            memcpy(&w_lin.pre_g[og], &w_rec.g_rec[r * WG_COLS + c], 32u); w_lin.pre_g[og++].flags = PVR_CMD_VERTEX;
            memcpy(&w_lin.pre_g[og], &w_rec.g_rec[(r + 1u) * WG_COLS + c], 32u);
            w_lin.pre_g[og++].flags = (c + 1u == WG_COLS) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        }
    }
    om = 0u;
    for (s = 0u; s < WM_STRIPS; s++) {
        for (i = 0u; i < WM_SLEN; i++) {
            memcpy(&w_lin.pre_m[om], &w_rec.m_rec[w_rec.idx[s * WM_SLEN + i]], 32u);
            w_lin.pre_m[om++].flags = (i + 1u == WM_SLEN) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        }
    }
    for (i = 0u; i < 8192u; i++) oc_flush[i] = i;
}

static void init_pvr(void) {
    pvr_init_params_t p = {
        { PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0 },
        512 * 1024, 0, 0, 0, 4, 0
    };
    pvr_poly_cxt_t cxt;
    pvr_init(&p);
    sh4der_pvrx_wait_hook(1);
    pvr_set_bg_color(0.05f, 0.08f, 0.14f);
    tex_vram = pvr_mem_malloc(TEX_SIDE * TEX_SIDE * 2u);
    pvr_txr_load_ex(tex_src, tex_vram, TEX_SIDE, TEX_SIDE, PVR_TXRLOAD_16BPP);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565, TEX_SIDE, TEX_SIDE, tex_vram, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_ground, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_model, &cxt);
}

static void run_part_a(unsigned st, int warm, bench_t *out) {
    uint64_t sum_ns = 0u;
    const unsigned verts = warm ? WARM_V : COLD_V;
    unsigned f;

    for (f = 0u; f < FRAMES; f++) {
        uint64_t t0, t1;
        sh4der_pvrx_wait_idle();
        if (warm) {
            if (st <= 1u)      warm_region(&w_aos, sizeof w_aos);
            else if (st <= 3u) warm_region(&w_rec, sizeof w_rec);
            else if (st == 4u) warm_region(&w_16,  sizeof w_16);
            else               warm_region(&w_lin, sizeof w_lin);
        } else {
            thrash_oc();
        }
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        t0 = ns_now();
        switch (st) {
            case 0u: send_a_dr(warm);     break;
            case 1u: send_a_regc(warm);   break;
            case 2u: send_a_v1(warm);     break;
            case 3u: send_a_v2_32b(warm); break;
            case 4u: send_a_zen16b(warm); break;
            case 5u: send_a_shzsq(warm);  break;
            case 6u: send_a_shzxm(warm);  break;
            default: send_a_sqfast(warm); break;
        }
        t1 = ns_now();
        pvr_list_finish();
        sh4der_pvrx_scene_finish();
        if (f >= SKIP) sum_ns += (t1 - t0);
        sh4der_fault_stage(&crumbs, a_name[st]);
        sh4der_fault_beat(&crumbs);
    }
    out->us  = (unsigned)((sum_ns / COUNTED) / 1000ull);
    out->nsv = (unsigned)(sum_ns / ((uint64_t)COUNTED * verts));
}

static void run_part_b(unsigned st, bench_t *out) {
    uint64_t sum_ns = 0u;
    unsigned f;
    for (f = 0u; f < FRAMES; f++) {
        uint64_t t0, t1;
        sh4der_pvrx_wait_idle();
        thrash_oc();
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        t0 = ns_now();
        send_b_stage(st);
        t1 = ns_now();
        pvr_list_finish();
        sh4der_pvrx_scene_finish();
        if (f >= SKIP) sum_ns += (t1 - t0);
        sh4der_fault_stage(&crumbs, b_name[st]);
        sh4der_fault_beat(&crumbs);
    }
    out->us  = (unsigned)((sum_ns / COUNTED) / 1000ull);
    out->nsv = (unsigned)(sum_ns / ((uint64_t)COUNTED * M_OUT));
}

static void run_part_c(unsigned st, bench_t *out) {
    uint64_t sum_ns = 0u;
    unsigned f;
    for (f = 0u; f < FRAMES; f++) {
        uint64_t t0, t1;
        sh4der_pvrx_wait_idle();
        thrash_oc();
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        t0 = ns_now();
        send_c_stage(st);
        t1 = ns_now();
        pvr_list_finish();
        sh4der_pvrx_scene_finish();
        if (f >= SKIP) sum_ns += (t1 - t0);
        sh4der_fault_stage(&crumbs, c_name[st]);
        sh4der_fault_beat(&crumbs);
    }
    out->us  = (unsigned)((sum_ns / COUNTED) / 1000ull);
    out->nsv = (unsigned)(sum_ns / ((uint64_t)COUNTED * G_OUT));
}

static void report(uint32_t rev, uint32_t sb) {
    unsigned s;
    pg_plot_t *p;
    pg_nlines = 0; pg_nplots = 0;

    say("SQB8: COLD vs WARM OC & 16B vs 32B DATA-SIDE SHOWDOWN");
    say("build %s  lib %s  HOLLY %04lx SB %02lx (%s)",
        SQ8_STR(SQ8_TAG), SQ8_STR(SQ8_LIB),
        (unsigned long)rev, (unsigned long)sb, sh4der_pvrx_revision_name(rev, sb));
    say("PVR idle (wait_idle), %u warmup + %u counted frames/stage", (unsigned)SKIP, (unsigned)COUNTED);
    say("");
    say("A. FULL SCENE: COLD (352KB,11k) vs WARM (<14KB OC,11.6k)");
    say("STAGE            COLD us  ns/v  cyc | WARM us  ns/v  cyc");
    for (s = 0u; s < A_STAGES; s++) {
        say("%-15s   %5u  %4u  %2u.%u |  %5u  %4u  %2u.%u",
            a_name[s],
            res_cold[s].us, res_cold[s].nsv, res_cold[s].nsv / 5u, (res_cold[s].nsv % 5u) * 2u,
            res_warm[s].us, res_warm[s].nsv, res_warm[s].nsv / 5u, (res_warm[s].nsv % 5u) * 2u);
    }
    say("(*st 4&7 clobber XMTRX; st 6-8 need pre-ordered linear buf)");
    say("");
    say("B. COLD MODELS ONLY (5,000 v, 2,500 uniq, OC flushed):");
    say("STAGE            SEND us  ns/v  cyc  MB/s_eq");
    for (s = 0u; s < B_STAGES; s++) {
        const unsigned mb = res_b[s].nsv ? (32000u / res_b[s].nsv) : 0u;
        say("%-15s   %5u  %4u  %2u.%u   %4u",
            b_name[s], res_b[s].us, res_b[s].nsv,
            res_b[s].nsv / 5u, (res_b[s].nsv % 5u) * 2u, mb);
    }
    say("");
    say("C. COLD GROUND ONLY (6,000 v, 3,100 uniq, OC flushed):");
    say("STAGE            SEND us  ns/v  cyc  MB/s_eq");
    for (s = 0u; s < C_STAGES; s++) {
        const unsigned mb = res_c[s].nsv ? (32000u / res_c[s].nsv) : 0u;
        say("%-15s   %5u  %4u  %2u.%u   %4u",
            c_name[s], res_c[s].us, res_c[s].nsv,
            res_c[s].nsv / 5u, (res_c[s].nsv % 5u) * 2u, mb);
    }

    p = pg_plot("A. Cold vs Warm OC (ns/vertex)", "stage", "ns/v", 1);
    pg_series(p, "cold");
    for (s = 0u; s < A_STAGES; s++) { pg_cat(p, a_short[s]); pg_point(p, (float)s, (float)res_cold[s].nsv); }
    pg_series(p, "warm");
    for (s = 0u; s < A_STAGES; s++) { pg_point(p, (float)s, (float)res_warm[s].nsv); }

    p = pg_plot("B. Cold Models: 32B vs 16B & PREF dist (ns/v)", "stage", "ns/v", 1);
    pg_series(p, "ns/v");
    for (s = 0u; s < B_STAGES; s++) { pg_cat(p, b_short[s]); pg_point(p, (float)s, (float)res_b[s].nsv); }
}

static int fault_done;
static void run_all(uint32_t *rev, uint32_t *sb) {
    unsigned s;
    sh4der_pvrx_revision(rev, sb);
    if (!fault_done) { fault_done = 1; sh4der_fault_init(&crumbs); }
    build_scene();
    init_pvr();
    for (s = 0u; s < A_STAGES; s++) run_part_a(s, 0, &res_cold[s]);
    for (s = 0u; s < A_STAGES; s++) run_part_a(s, 1, &res_warm[s]);
    for (s = 0u; s < B_STAGES; s++) run_part_b(s, &res_b[s]);
    for (s = 0u; s < C_STAGES; s++) run_part_c(s, &res_c[s]);
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_wait_hook(0);
    if (tex_vram) { pvr_mem_free(tex_vram); tex_vram = NULL; }
    pvr_shutdown();
}

int main(void) {
    unsigned page = 0u, pages, prev = 0u;
    uint32_t rev = 0u, sb = 0u;
    int redraw = 1;

    suite_init();
    vid_set_mode(DM_640x480, PM_RGB565);
    pg_init();
    run_all(&rev, &sb);
    report(rev, sb);
    vid_set_mode(DM_640x480, PM_RGB565);
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        const unsigned now = st ? st->buttons : 0u;
        sh4der_fault_beat(&crumbs);
        pages = pg_pages();
        if ((now & CONT_START) && !(prev & CONT_START) && page % pages == pages - 1u) {
            run_all(&rev, &sb);
            report(rev, sb);
            vid_set_mode(DM_640x480, PM_RGB565);
            page = 0u; redraw = 1;
        } else if (suite_page(now, &page, pages)) {
            redraw = 1;
        }
        if (redraw) {
            pg_draw(page % pages, "SQB8 COLD/WARM + 16B", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        prev = now;
        thd_sleep(16);
    }
    return 0;
}
