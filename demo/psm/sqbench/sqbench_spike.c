/* SH4DER-PVR: SH-4 vertex submit benchmark (ta_run vs direct SQ vs AoS+PREF vs inline vs bus floor).
   demo/psm/sqbench/sqbench_spike.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Dreamcast math & cache helpers: SH4ZAM, Copyright (C) 2025, 2026 Falco Girgis (MIT).

   Compares five ways to feed 11,000 vertices/frame (6,000 textured ground + 5,000 untextured model
   strip vertices, 530 strips, identical screen geometry) to the PowerVR2 Tile Accelerator:

     (a) ta_run        8 KB RAM staging (MOVCA + out-of-line sink_vtx + pvr_prim + OCBI), SoA inputs
     (b) SQ SoA        register SQ0/SQ1 ping-pong (sq ^= 32 + sq_flush), SoA inputs
     (c) SQ AoS+PREF   direct SQ0/SQ1 + 32 B ground / 16 B model AoS + SHZ_PREFETCH, noinline strip calls
     (d) SQ AoS+inl    include/sh4der_sqsend.h: (c) with hot strip loops inline, branchless EOL, hoisted counts
     (e) bus floor     pre-packed 32 B pvr_vertex_t buffers sent via pvr_prim (sq_fast_cpy to TA)

   Each stage runs 20 warm-up frames + 300 counted frames. Reports per stage:
     - pure SH-4 vertex submit time (ms/frame and ns/vertex)
     - frame start-to-start time (mean and max ms)
     - PVR render time and TA registration time (pvr_get_stats)
     - AoS pack time (measured separately over 20 runs)
     - TA error counter (sh4der_pvrx_ta_errors) and peak vertex buffer bytes

   Output uses sh4der_page.h (text pages + 3 bar graphs) and sh4der_suite.h (works standalone or from
   the suite disc). Start on the last page reruns the benchmark.
   Build: python demo/psm/sqbench/build.py --tag <new tag> [--elf-only]
*/

#include <kos.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_suite.h"
#include "sh4der_pvrx.h"
#include <sh4zam_dce/shz_dce_sqsend.h>
#include "sh4der_sqsend.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifndef SQB_TAG
#define SQB_TAG untagged
#endif
#ifndef SQB_LIB
#define SQB_LIB unknown
#endif
#ifndef SQB_DIFF
#define SQB_DIFF unknown
#endif
#define SQB_STR_(x) #x
#define SQB_STR(x) SQB_STR_(x)

#define PG_PREFIX "sqb"
#define PG_LINES_MAX 120u
#include "sh4der_page.h"

#define say pg_say
static sh4der_fault_crumbs_t crumbs;

/* Geometry: 11,000 vertices/frame (6,000 textured ground + 5,000 untextured model strips). */
#define G_ROWS    31u
#define G_COLS    100u
#define G_VERTS   (G_ROWS * G_COLS)             /* 3,100 unique ground vertices */
#define G_STRIPS  (G_ROWS - 1u)                 /* 30 strips */
#define G_OUT     (G_STRIPS * G_COLS * 2u)      /* 6,000 submitted vertices */

#define M_VERTS   2500u                         /* 2,500 unique model vertices */
#define M_STRIPS  500u                          /* 500 strips */
#define M_SLEN    10u                           /* 10 vertices per strip */
#define M_OUT     (M_STRIPS * M_SLEN)           /* 5,000 submitted vertices */

#define VERTS_PER_FRAME (G_OUT + M_OUT)         /* 11,000 vertices/frame */

#define STAGES    5u
#define FRAMES    320u
#define SKIP      20u
#define COUNTED   (FRAMES - SKIP)               /* 300 counted frames/stage */
#define TEX_SIDE  64u

/* Reload-corrected SH-4 nanosecond clock (SH4-057, same formula as waitpoll_spike.c). */
static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

/* ---- Scene arrays (32-byte aligned) --------------------------------------------------- */

/* SoA arrays (used by stages a & b, matching psm_scene.h layout). */
static float    g_scr[G_VERTS * 3u] __attribute__((aligned(32)));
static float    g_uv[G_VERTS * 2u]  __attribute__((aligned(32)));
static uint32_t g_col[G_VERTS]      __attribute__((aligned(32)));

static float    m_scr[M_VERTS * 3u] __attribute__((aligned(32)));
static uint32_t m_col[M_VERTS]      __attribute__((aligned(32)));
static uint16_t m_idx[M_STRIPS * M_SLEN] __attribute__((aligned(32)));

/* Packed AoS arrays (used by stages c & d: 32 B ground, 16 B model). */
static sh4der_sqsend_gvtx_t g_aos[G_VERTS] __attribute__((aligned(32)));
static sh4der_sqsend_mvtx_t m_aos[M_VERTS] __attribute__((aligned(32)));

/* Pre-packed TA vertex buffers (used by stage e bus-floor reference). */
static pvr_vertex_t pre_g[G_OUT] __attribute__((aligned(32)));
static pvr_vertex_t pre_m[M_OUT] __attribute__((aligned(32)));

/* Stage (a) 8 KB staging buffer (identical to demo/psm/psm_dc.c ta_run). */
#define TA_RUN 256u
static uint32_t ta_run[TA_RUN][8] __attribute__((aligned(32)));
static unsigned ta_run_n;

/* Texture and compiled PVR polygon headers. */
static uint16_t tex_src[TEX_SIDE * TEX_SIDE] __attribute__((aligned(32)));
static pvr_ptr_t tex_vram;
static pvr_poly_hdr_t hdr_ground, hdr_model;

/* ---- Per-stage results ---------------------------------------------------------------- */

typedef struct {
    int ran;
    unsigned send_mean_us;      /* mean pure SH-4 vertex submit time (us) */
    unsigned send_max_us;       /* worst pure SH-4 vertex submit time (us) */
    unsigned ns_per_vtx;        /* exact ns/vertex over all counted frames */
    unsigned frame_mean_us;     /* mean frame start-to-start (us) */
    unsigned frame_max_us;      /* worst frame start-to-start (us) */
    unsigned rnd_mean_us;       /* mean PVR render time from pvr_get_stats (us) */
    unsigned reg_mean_us;       /* mean TA reg time from pvr_get_stats (us) */
    unsigned vtx_buf_max;       /* peak vertex buffer bytes */
    uint32_t ta_errs;           /* TA error count delta */
} stage_res_t;

static const char *const stage_name[STAGES] = {
    "(a) ta_run",
    "(b) SQ SoA",
    "(c) SQ AoS+PREF",
    "(d) shz_dce_sq",
    "(e) bus floor",
};

static const char *const stage_short[STAGES] = {
    "a:ta", "b:soa", "c:aos", "d:dce", "e:bus"
};

static stage_res_t res[STAGES];
static unsigned pack_mean_us;   /* AoS pack cost (ground + model) measured separately */

/* ---- Stage (a): ta_run 8 KB staging (MOVCA + noinline sink_vtx + pvr_prim + OCBI) ----- */

static __attribute__((noinline)) void a_ta_flush(void) {
    if (!ta_run_n) return;
    pvr_prim(ta_run, ta_run_n * 32u);
    dcache_inval_range((uintptr_t)ta_run, ta_run_n * 32u);
    ta_run_n = 0u;
}

static __attribute__((noinline)) void a_sink_vtx(int eol, float x, float y, float iw,
                                                 float u, float v, uint32_t argb) {
    pvr_vertex_t *o;

    if (ta_run_n == TA_RUN) a_ta_flush();
    o = (pvr_vertex_t *)ta_run[ta_run_n++];
    shz_dcache_alloc_line(o);
    o->flags = eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
    o->x = x; o->y = y; o->z = iw;
    o->u = u; o->v = v;
    o->argb = argb; o->oargb = 0u;
}

static __attribute__((noinline)) void send_stage_a(void) {
    unsigned r, c, s, i;

    ta_run_n = 0u;
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    for (r = 0u; r < G_STRIPS; r++) {
        const unsigned row0 = r * G_COLS;
        const unsigned row1 = (r + 1u) * G_COLS;
        for (c = 0u; c < G_COLS; c++) {
            const unsigned i0 = row0 + c;
            const unsigned i1 = row1 + c;
            a_sink_vtx(0,
                       g_scr[i0 * 3u], g_scr[i0 * 3u + 1u], g_scr[i0 * 3u + 2u],
                       g_uv[i0 * 2u], g_uv[i0 * 2u + 1u], g_col[i0]);
            a_sink_vtx(c + 1u == G_COLS,
                       g_scr[i1 * 3u], g_scr[i1 * 3u + 1u], g_scr[i1 * 3u + 2u],
                       g_uv[i1 * 2u], g_uv[i1 * 2u + 1u], g_col[i1]);
        }
    }
    a_ta_flush();
    pvr_prim(&hdr_model, sizeof hdr_model);
    for (s = 0u; s < M_STRIPS; s++) {
        const uint16_t *idx = &m_idx[s * M_SLEN];
        for (i = 0u; i < M_SLEN; i++) {
            const unsigned v = idx[i];
            a_sink_vtx(i + 1u == M_SLEN,
                       m_scr[v * 3u], m_scr[v * 3u + 1u], m_scr[v * 3u + 2u],
                       0.0f, 0.0f, m_col[v]);
        }
    }
    a_ta_flush();
}

/* ---- Stage (b): direct register SQ0/SQ1 ping-pong with SoA inputs --------------------- */

static __attribute__((noinline)) void send_stage_b(void) {
    unsigned r, c, s, i;
    uint32_t sq;

    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = sh4der_sqsend_begin();
    for (r = 0u; r < G_STRIPS; r++) {
        const unsigned row0 = r * G_COLS;
        const unsigned row1 = (r + 1u) * G_COLS;
        for (c = 0u; c < G_COLS; c++) {
            const unsigned i0 = row0 + c;
            const unsigned i1 = row1 + c;
            const uint32_t f1 = (c + 1u == G_COLS) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX,
                                   g_scr[i0 * 3u], g_scr[i0 * 3u + 1u], g_scr[i0 * 3u + 2u],
                                   g_uv[i0 * 2u], g_uv[i0 * 2u + 1u], g_col[i0]);
            sq = sh4der_sqsend_vtx(sq, f1,
                                   g_scr[i1 * 3u], g_scr[i1 * 3u + 1u], g_scr[i1 * 3u + 2u],
                                   g_uv[i1 * 2u], g_uv[i1 * 2u + 1u], g_col[i1]);
        }
    }
    sh4der_sqsend_end(sq);

    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = sh4der_sqsend_begin();
    for (s = 0u; s < M_STRIPS; s++) {
        const uint16_t *idx = &m_idx[s * M_SLEN];
        for (i = 0u; i < M_SLEN; i++) {
            const unsigned v = idx[i];
            const uint32_t fl = (i + 1u == M_SLEN) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            sq = sh4der_sqsend_vtx_col(sq, fl,
                                       m_scr[v * 3u], m_scr[v * 3u + 1u], m_scr[v * 3u + 2u],
                                       m_col[v]);
        }
    }
    sh4der_sqsend_end(sq);
}

/* ---- Stage (c): direct SQ + 32 B / 16 B AoS + PREF (noinline per-strip calls) --------- */

static __attribute__((noinline)) uint32_t c_ground_strip(uint32_t sq,
                                                         const sh4der_sqsend_gvtx_t *row0,
                                                         const sh4der_sqsend_gvtx_t *row1,
                                                         unsigned cols) {
    unsigned c;

    SHZ_PREFETCH(&row0[0]);
    SHZ_PREFETCH(&row1[0]);
    for (c = 0u; c < cols; c++) {
        const sh4der_sqsend_gvtx_t *a = &row0[c];
        const sh4der_sqsend_gvtx_t *b = &row1[c];
        const uint32_t f1 = (c + 1u == cols) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

        if (c + 2u < cols) {
            SHZ_PREFETCH(&row0[c + 2u]);
            SHZ_PREFETCH(&row1[c + 2u]);
        }
        sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, a->x, a->y, a->iw, a->u, a->v, a->argb);
        sq = sh4der_sqsend_vtx(sq, f1,             b->x, b->y, b->iw, b->u, b->v, b->argb);
    }
    return sq;
}

static __attribute__((noinline)) uint32_t c_model_strip(uint32_t sq,
                                                        const sh4der_sqsend_mvtx_t *verts,
                                                        const uint16_t *idx,
                                                        unsigned count) {
    unsigned i;

    SHZ_PREFETCH(&verts[idx[0]]);
    for (i = 0u; i < count; i++) {
        const sh4der_sqsend_mvtx_t *v = &verts[idx[i]];
        const uint32_t fl = (i + 1u == count) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

        if (i + 2u < count) SHZ_PREFETCH(&verts[idx[i + 2u]]);
        sq = sh4der_sqsend_vtx_col(sq, fl, v->x, v->y, v->iw, v->argb);
    }
    return sq;
}

static __attribute__((noinline)) void send_stage_c(void) {
    unsigned r, s;
    uint32_t sq;

    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = sh4der_sqsend_begin();
    for (r = 0u; r < G_STRIPS; r++) {
        sq = c_ground_strip(sq, &g_aos[r * G_COLS], &g_aos[(r + 1u) * G_COLS], G_COLS);
    }
    sh4der_sqsend_end(sq);

    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = sh4der_sqsend_begin();
    for (s = 0u; s < M_STRIPS; s++) {
        sq = c_model_strip(sq, m_aos, &m_idx[s * M_SLEN], M_SLEN);
    }
    sh4der_sqsend_end(sq);
}

/* ---- Stage (d): sh4zam-dce shz_dce_sqsend.h inline AoS + PREF + branchless EOL -------- */

static __attribute__((noinline)) void send_stage_d(void) {
    unsigned r, s;
    uint32_t sq;

    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = shz_dce_sqsend_begin();
    for (r = 0u; r < G_STRIPS; r++) {
        sq = shz_dce_sqsend_ground_aos(sq, &g_aos[r * G_COLS], &g_aos[(r + 1u) * G_COLS], G_COLS);
    }
    shz_dce_sqsend_end(sq);

    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    for (s = 0u; s < M_STRIPS; s++) {
        sq = shz_dce_sqsend_model_aos(sq, m_aos, &m_idx[s * M_SLEN], M_SLEN);
    }
    shz_dce_sqsend_end(sq);
}

/* ---- Stage (e): pre-packed 32 B pvr_vertex_t bus-floor reference (pvr_prim) ----------- */

static __attribute__((noinline)) void send_stage_e(void) {
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    pvr_prim(pre_g, sizeof pre_g);
    pvr_prim(&hdr_model, sizeof hdr_model);
    pvr_prim(pre_m, sizeof pre_m);
}

/* ---- Cold setup (noinline so it stays out of hot I-cache lines) ----------------------- */

static __attribute__((noinline)) void build_scene(void) {
    unsigned r, c, s, i, out_g = 0u, out_m = 0u;

    for (r = 0u; r < TEX_SIDE; r++) {
        for (c = 0u; c < TEX_SIDE; c++) {
            const int chk = ((r >> 3) ^ (c >> 3)) & 1;
            tex_src[r * TEX_SIDE + c] = chk ? 0x632cu : 0x4208u;
        }
    }

    for (r = 0u; r < G_ROWS; r++) {
        for (c = 0u; c < G_COLS; c++) {
            const unsigned idx = r * G_COLS + c;
            g_scr[idx * 3u + 0u] = 20.0f + (float)c * 6.0f;
            g_scr[idx * 3u + 1u] = 200.0f + (float)r * 8.0f;
            g_scr[idx * 3u + 2u] = 0.05f + (float)r * 0.01f;
            g_uv[idx * 2u + 0u]  = (float)c * 0.25f;
            g_uv[idx * 2u + 1u]  = (float)r * 0.25f;
            g_col[idx]           = 0xff000000u | ((r * 7u & 0xffu) << 16) | ((c * 2u & 0xffu) << 8) | 0x40u;
        }
    }
    for (i = 0u; i < M_VERTS; i++) {
        m_scr[i * 3u + 0u] = 60.0f + (float)(i % 64u) * 8.0f;
        m_scr[i * 3u + 1u] = 40.0f + (float)(i / 64u) * 4.5f;
        m_scr[i * 3u + 2u] = 0.20f + (float)(i & 15u) * 0.005f;
        m_col[i]           = 0xff300000u | ((i * 13u) & 0x00ffffu);
    }
    for (s = 0u; s < M_STRIPS; s++) {
        const unsigned base = (s * 5u) % (M_VERTS - M_SLEN);
        for (i = 0u; i < M_SLEN; i++) m_idx[s * M_SLEN + i] = (uint16_t)(base + i);
    }

    /* Pack AoS and time 20 packing passes for the report. */
    {
        uint64_t t0 = ns_now(), t1;
        unsigned k;
        for (k = 0u; k < 20u; k++) {
            sh4der_sqsend_pack_ground(g_aos, g_scr, g_uv, g_col, NULL, G_VERTS);
            sh4der_sqsend_pack_model(m_aos, m_scr, m_col, M_VERTS);
        }
        t1 = ns_now();
        pack_mean_us = (unsigned)((t1 - t0) / 20000ull);
    }

    /* Pre-pack stage (e) buffers identically to (a)-(d). */
    for (r = 0u; r < G_STRIPS; r++) {
        const sh4der_sqsend_gvtx_t *row0 = &g_aos[r * G_COLS];
        const sh4der_sqsend_gvtx_t *row1 = &g_aos[(r + 1u) * G_COLS];
        for (c = 0u; c < G_COLS; c++) {
            pvr_vertex_t *a = &pre_g[out_g++];
            pvr_vertex_t *b = &pre_g[out_g++];
            a->flags = PVR_CMD_VERTEX;
            a->x = row0[c].x; a->y = row0[c].y; a->z = row0[c].iw;
            a->u = row0[c].u; a->v = row0[c].v;
            a->argb = row0[c].argb; a->oargb = 0u;

            b->flags = (c + 1u == G_COLS) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            b->x = row1[c].x; b->y = row1[c].y; b->z = row1[c].iw;
            b->u = row1[c].u; b->v = row1[c].v;
            b->argb = row1[c].argb; b->oargb = 0u;
        }
    }
    for (s = 0u; s < M_STRIPS; s++) {
        const uint16_t *idx = &m_idx[s * M_SLEN];
        for (i = 0u; i < M_SLEN; i++) {
            const sh4der_sqsend_mvtx_t *v = &m_aos[idx[i]];
            pvr_vertex_t *o = &pre_m[out_m++];
            o->flags = (i + 1u == M_SLEN) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            o->x = v->x; o->y = v->y; o->z = v->iw;
            o->u = 0.0f; o->v = 0.0f;
            o->argb = v->argb; o->oargb = 0u;
        }
    }
}

static __attribute__((noinline)) void compile_headers(void) {
    pvr_poly_cxt_t cxt;

    pvr_txr_load(tex_src, tex_vram, TEX_SIDE * TEX_SIDE * 2u);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY,
                     PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED,
                     TEX_SIDE, TEX_SIDE, tex_vram, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_ground, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_model, &cxt);
}

/* ---- Stage runner --------------------------------------------------------------------- */

static __attribute__((noinline)) void run_stage(unsigned st) {
    stage_res_t *r = &res[st];
    uint64_t prev = 0u, send_ns_sum = 0u, frame_us_sum = 0u, rnd_ns_sum = 0u, reg_ns_sum = 0u;
    unsigned f, stat_n = 0u;
    sh4der_pvrx_ta_t err0, err1, derr;
    unsigned e;

    memset(r, 0, sizeof *r);
    sh4der_pvrx_ta_errors(&err0);

    for (f = 0u; f < FRAMES; f++) {
        uint64_t t_frame, t0, t1;

        sh4der_pvrx_wait_idle();
        t_frame = ns_now();
        if (f > 0u && f >= SKIP) {
            const unsigned fus = (unsigned)((t_frame - prev) / 1000ull);
            frame_us_sum += fus;
            if (fus > r->frame_max_us) r->frame_max_us = fus;
        }
        prev = t_frame;

        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        t0 = ns_now();
        switch (st) {
            case 0u: send_stage_a(); break;
            case 1u: send_stage_b(); break;
            case 2u: send_stage_c(); break;
            case 3u: send_stage_d(); break;
            default: send_stage_e(); break;
        }
        t1 = ns_now();
        pvr_list_finish();
        sh4der_pvrx_scene_finish();

        if (f >= SKIP) {
            const uint64_t dns = t1 - t0;
            const unsigned dus = (unsigned)(dns / 1000ull);
            send_ns_sum += dns;
            if (dus > r->send_max_us) r->send_max_us = dus;
            if ((f % 10u) == 0u) {
                pvr_stats_t ps;
                if (pvr_get_stats(&ps) == 0) {
                    rnd_ns_sum += ps.rnd_last_time;
                    reg_ns_sum += ps.reg_last_time;
                    if ((unsigned)ps.vtx_buffer_used_max > r->vtx_buf_max)
                        r->vtx_buf_max = (unsigned)ps.vtx_buffer_used_max;
                    stat_n++;
                }
            }
        }
        sh4der_fault_stage(&crumbs, stage_name[st]);
        sh4der_fault_beat(&crumbs);
    }

    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&err1);
    sh4der_pvrx_ta_since(&err1, &err0, &derr);

    r->send_mean_us  = (unsigned)((send_ns_sum / COUNTED) / 1000ull);
    r->ns_per_vtx    = (unsigned)(send_ns_sum / ((uint64_t)COUNTED * VERTS_PER_FRAME));
    r->frame_mean_us = (unsigned)(frame_us_sum / COUNTED);
    r->rnd_mean_us   = stat_n ? (unsigned)((rnd_ns_sum / stat_n) / 1000ull) : 0u;
    r->reg_mean_us   = stat_n ? (unsigned)((reg_ns_sum / stat_n) / 1000ull) : 0u;
    r->ta_errs       = 0u;
    for (e = 0u; e < SH4DER_PVRX_TA_EVENTS; e++) r->ta_errs += derr.n[e];
    r->ran = 1;
}

/* ---- Report & bar graphs (sh4der_page.h) ---------------------------------------------- */

static __attribute__((noinline)) void report(unsigned done) {
    unsigned k;
    pg_plot_t *p;

    pg_nlines = 0u; pg_nplots = 0u;
    say("SH-4 VERTEX SUBMIT BENCHMARK (sqbench)");
    say("build %s  lib HEAD %s  diff %s", SQB_STR(SQB_TAG), SQB_STR(SQB_LIB), SQB_STR(SQB_DIFF));
    say("stages %u/%u  %u verts/frame (%u ground + %u model, %u strips)",
        done, STAGES, VERTS_PER_FRAME, G_OUT, M_OUT, G_STRIPS + M_STRIPS);
    say("counted %u frames/stage (skip %u). One console, one run.", COUNTED, SKIP);
    say("");
    say("STAGE            send_ms  ns/v  frm_ms  max_ms  rnd_ms  reg_ms");
    for (k = 0u; k < STAGES; k++) {
        const stage_res_t *r = &res[k];
        if (!r->ran) continue;
        say("%-15s  %4u.%02u  %4u  %3u.%02u  %3u.%02u  %3u.%02u  %3u.%02u",
            stage_name[k],
            r->send_mean_us / 1000u, (r->send_mean_us % 1000u) / 10u,
            r->ns_per_vtx,
            r->frame_mean_us / 1000u, (r->frame_mean_us % 1000u) / 10u,
            r->frame_max_us / 1000u, (r->frame_max_us % 1000u) / 10u,
            r->rnd_mean_us / 1000u, (r->rnd_mean_us % 1000u) / 10u,
            r->reg_mean_us / 1000u, (r->reg_mean_us % 1000u) / 10u);
    }
    say("");
    if (res[0].ran && res[3].ran) {
        const unsigned saved_us = res[0].send_mean_us > res[3].send_mean_us
                                ? (res[0].send_mean_us - res[3].send_mean_us) : 0u;
        say("delta (a)->(d): -%u.%02u ms/frame (%u -> %u ns/vtx)",
            saved_us / 1000u, (saved_us % 1000u) / 10u,
            res[0].ns_per_vtx, res[3].ns_per_vtx);
    }
    if (res[3].ran && res[4].ran) {
        const int gap = (int)res[3].ns_per_vtx - (int)res[4].ns_per_vtx;
        say("gap (d) vs (e) bus floor: %+d ns/vtx", gap);
    }
    say("AoS pack (3100g+2500m SoA->AoS): %u.%02u ms (0 if written direct)",
        pack_mean_us / 1000u, (pack_mean_us % 1000u) / 10u);
    say("vtx_buf peak: %u B   TA errs: %lu %lu %lu %lu %lu",
        res[3].ran ? res[3].vtx_buf_max : 0u,
        (unsigned long)res[0].ta_errs, (unsigned long)res[1].ta_errs,
        (unsigned long)res[2].ta_errs, (unsigned long)res[3].ta_errs,
        (unsigned long)res[4].ta_errs);
    say("");
    say("a: 8KB ta_run MOVCA+noinline+pvr_prim+OCBI (SoA)");
    say("b: register SQ0/SQ1 ping-pong (SoA)");
    say("c: direct SQ + 32B/16B AoS + PREF (noinline strips)");
    say("d: sh4der_sqsend.h inline AoS + PREF + branchless EOL");
    say("e: pre-packed pvr_vertex_t via pvr_prim (bus floor)");

    /* Plot 1: SH-4 submit ms/frame */
    p = pg_plot("SH-4 vertex submit (11k verts)", "stage", "ms", 1);
    pg_series(p, "send ms");
    for (k = 0u; k < STAGES; k++) pg_point(p, (float)k, (float)res[k].send_mean_us * 0.001f);
    for (k = 0u; k < STAGES; k++) pg_cat(p, stage_short[k]);

    /* Plot 2: ns/vertex */
    p = pg_plot("SH-4 submit cost per vertex", "stage", "ns/vtx", 1);
    pg_series(p, "ns/vtx");
    for (k = 0u; k < STAGES; k++) pg_point(p, (float)k, (float)res[k].ns_per_vtx);
    for (k = 0u; k < STAGES; k++) pg_cat(p, stage_short[k]);

    /* Plot 3: Frame mean ms vs PVR render ms */
    p = pg_plot("Frame time vs PVR render", "stage", "ms", 1);
    pg_series(p, "frame");
    for (k = 0u; k < STAGES; k++) pg_point(p, (float)k, (float)res[k].frame_mean_us * 0.001f);
    pg_series(p, "PVR rnd");
    for (k = 0u; k < STAGES; k++) pg_point(p, (float)k, (float)res[k].rnd_mean_us * 0.001f);
    for (k = 0u; k < STAGES; k++) pg_cat(p, stage_short[k]);
}

static int fault_done;

static __attribute__((noinline)) unsigned run_all(void) {
    pvr_init_params_t params = {
        { PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0 },
        1024u * 1024u,
        0, 0, 0, 3, 0
    };
    unsigned k, done = 0u;

    memset(res, 0, sizeof res);
    if (pvr_init(&params) < 0) return 0u;
    sh4der_pvrx_wait_hook(2);               /* woken render-done wait (AGENTS.md 2026-11-28) */
    sh4der_pvrx_ta_errors_hook(1);
    pvr_set_bg_color(0.08f, 0.10f, 0.14f);
    vid_set_dithering(false);
    if (!fault_done) {
        fault_done = 1;
        if (sh4der_fault_init(&crumbs) < 0) say("fault catcher: a hook was refused");
    }

    tex_vram = pvr_mem_malloc(TEX_SIDE * TEX_SIDE * 2u);
    if (tex_vram) {
        build_scene();
        compile_headers();
        for (k = 0u; k < STAGES; k++) {
            run_stage(k);
            done++;
        }
        sh4der_pvrx_wait_idle();
        pvr_mem_free(tex_vram);
        tex_vram = NULL;
    }

    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);               /* before pvr_shutdown */
    vid_set_dithering(true);
    pvr_shutdown();
    return done;
}

int main(void) {
    unsigned page = 0u, pages, prev_buttons = 0u;
    int redraw = 1;

    suite_init();
    vid_set_mode(DM_640x480, PM_RGB565);
    pg_init();
    report(run_all());
    vid_set_mode(DM_640x480, PM_RGB565);
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        const unsigned now = st ? st->buttons : 0u;

        sh4der_fault_beat(&crumbs);
        pages = pg_pages();
        if ((now & CONT_START) && !(prev_buttons & CONT_START) && page % pages == pages - 1u) {
            report(run_all());
            vid_set_mode(DM_640x480, PM_RGB565);
            page = 0u; redraw = 1;
        } else if (suite_page(now, &page, pages)) {
            redraw = 1;
        }
        prev_buttons = now;
        if (redraw) {
            pg_draw(page % pages, "SQBENCH", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        thd_sleep(20);
    }
    return 0;
}
