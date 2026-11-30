/* SH4DER-PVR: KOS pvr_dr against shz_dce_sqsend and an FSCHG FMOV.D pairwise store-queue bench, 11,000 vertices a frame.
   demo/psm/sqbench/sqdr_spike.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM & SH4ZAM-DCE (shz_dce_sqsend.h).

   Answers a hardware question from Falco Girgis on the same 11,000-vertex frame as the other store-queue runs:
     (f) KOS DR SoA      pvr_dr_target() / pvr_dr_commit() per vertex, SoA inputs (naive KOS DR)
     (g) KOS DR AoS+PF   pvr_dr_target() / pvr_dr_commit() per vertex, 32B/16B AoS + SHZ_PREFETCH
                         (best possible use of KOS DR API — fair fight)
     (d) shz_dce_sqsend  register-held SQ0/SQ1 ping-pong + 32B/16B AoS + SHZ_PREFETCH + peeled EOL
     (h) FSCHG FMOV.D    inline SH-4 asm (fschg + 64-bit fmov.d pair loads & pre-dec SQ stores)
     (e) bus floor       pre-packed 32B pvr_vertex_t via pvr_prim (sq_fast_cpy hardware floor)

   Also prints individual TA error event counters (ISP, FIFO, OPB, PARAM) to diagnose the 160 per stage seen in
   the first store-queue run.
   KOS <dc/pvr.h>:1015: pvr_dr_target() = __builtin_assume_aligned((void *)(pvr_dr_addr ^= 32), 32)
   (loads, xors, and stores global extern uint32_t pvr_dr_addr every vertex); pvr_dr_commit = sq_flush.
*/

#include <kos.h>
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

#ifndef SQDR_TAG
#define SQDR_TAG sqb5
#endif
#ifndef SQDR_LIB
#define SQDR_LIB unknown
#endif
#ifndef SQDR_DIFF
#define SQDR_DIFF unknown
#endif
#define SQDR_STR_(x) #x
#define SQDR_STR(x)  SQDR_STR_(x)

#define PG_PREFIX "sqdr"
#define PG_LINES_MAX 120u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

/* Identical 11,000-vertex/frame topology to the other store-queue runs (6,000 ground + 5,000 model strips). */
#define G_ROWS    31u
#define G_COLS    100u
#define G_VERTS   (G_ROWS * G_COLS)
#define G_STRIPS  (G_ROWS - 1u)
#define G_OUT     (G_STRIPS * G_COLS * 2u)

#define M_VERTS   2500u
#define M_STRIPS  500u
#define M_SLEN    10u
#define M_OUT     (M_STRIPS * M_SLEN)
#define VERTS_PER_FRAME (G_OUT + M_OUT)

#define STAGES    5u
#define FRAMES    320u
#define SKIP      20u
#define COUNTED   (FRAMES - SKIP)
#define TEX_SIDE  64u

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

/* SoA arrays (stage f) */
static float    g_scr[G_VERTS * 3u] __attribute__((aligned(32)));
static float    g_uv[G_VERTS * 2u]  __attribute__((aligned(32)));
static uint32_t g_col[G_VERTS]      __attribute__((aligned(32)));
static float    m_scr[M_VERTS * 3u] __attribute__((aligned(32)));
static uint32_t m_col[M_VERTS]      __attribute__((aligned(32)));
static uint16_t m_idx[M_STRIPS * M_SLEN] __attribute__((aligned(32)));

/* 32B/16B AoS arrays (stages g, d) */
static shz_dce_sqsend_gvtx_t g_aos[G_VERTS] __attribute__((aligned(32)));
static shz_dce_sqsend_mvtx_t m_aos[M_VERTS] __attribute__((aligned(32)));

/* 32B PVR-aligned 8-byte-pair records (stage h: FSCHG FMOV.D) */
static shz_dce_sqsend_rec_t g_rec[G_VERTS] __attribute__((aligned(32)));
static shz_dce_sqsend_rec_t m_rec[M_VERTS] __attribute__((aligned(32)));

/* Pre-packed TA buffers (stage e: bus floor) */
static pvr_vertex_t pre_g[G_OUT] __attribute__((aligned(32)));
static pvr_vertex_t pre_m[M_OUT] __attribute__((aligned(32)));

static uint16_t tex_src[TEX_SIDE * TEX_SIDE] __attribute__((aligned(32)));
static pvr_ptr_t tex_vram;
static pvr_poly_hdr_t hdr_ground, hdr_model;

typedef struct {
    unsigned send_mean_us, send_max_us, ns_per_vtx;
    unsigned frame_mean_us, rnd_mean_us, vtx_buf_max;
    uint32_t ta_ev[SH4DER_PVRX_TA_EVENTS];
} stage_res_t;

static const char *const st_name[STAGES] = {
    "(f) KOS DR SoA",
    "(g) KOS DR AoS+PF",
    "(d) shz_dce SQ",
    "(h) FSCHG FMOV.D",
    "(e) bus floor"
};
static const char *const st_short[STAGES] = {
    "f:drSoA", "g:drAoS", "d:dceSQ", "h:fmovD", "e:floor"
};
static stage_res_t res[STAGES];

/* ---- Stage (f): naive KOS pvr_dr_target/pvr_dr_commit per vertex, SoA inputs ---- */
static __attribute__((noinline)) void send_stage_f(void) {
    unsigned r, c, s, i;
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    for (r = 0u; r < G_STRIPS; r++) {
        const unsigned row0 = r * G_COLS, row1 = (r + 1u) * G_COLS;
        for (c = 0u; c < G_COLS; c++) {
            const unsigned i0 = row0 + c, i1 = row1 + c;
            pvr_vertex_t *o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX;
            o->x = g_scr[i0 * 3u]; o->y = g_scr[i0 * 3u + 1u]; o->z = g_scr[i0 * 3u + 2u];
            o->u = g_uv[i0 * 2u];  o->v = g_uv[i0 * 2u + 1u];  o->argb = g_col[i0]; o->oargb = 0u;
            pvr_dr_commit(o);
            o = pvr_dr_target();
            o->flags = (c + 1u == G_COLS) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            o->x = g_scr[i1 * 3u]; o->y = g_scr[i1 * 3u + 1u]; o->z = g_scr[i1 * 3u + 2u];
            o->u = g_uv[i1 * 2u];  o->v = g_uv[i1 * 2u + 1u];  o->argb = g_col[i1]; o->oargb = 0u;
            pvr_dr_commit(o);
        }
    }
    pvr_prim(&hdr_model, sizeof hdr_model);
    for (s = 0u; s < M_STRIPS; s++) {
        const uint16_t *idx = &m_idx[s * M_SLEN];
        for (i = 0u; i < M_SLEN; i++) {
            const unsigned v = idx[i];
            pvr_vertex_t *o = pvr_dr_target();
            o->flags = (i + 1u == M_SLEN) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            o->x = m_scr[v * 3u]; o->y = m_scr[v * 3u + 1u]; o->z = m_scr[v * 3u + 2u];
            o->u = 0.0f; o->v = 0.0f; o->argb = m_col[v]; o->oargb = 0u;
            pvr_dr_commit(o);
        }
    }
}

/* ---- Stage (g): BEST KOS pvr_dr_target/commit with same AoS + SHZ_PREFETCH + peeled EOL ---- */
static __attribute__((noinline)) void send_stage_g(void) {
    unsigned r, c, s, i;
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    for (r = 0u; r < G_STRIPS; r++) {
        const shz_dce_sqsend_gvtx_t *row0 = &g_aos[r * G_COLS];
        const shz_dce_sqsend_gvtx_t *row1 = &g_aos[(r + 1u) * G_COLS];
        SHZ_PREFETCH(&row0[0]); SHZ_PREFETCH(&row1[0]);
        SHZ_PREFETCH(&row0[1]); SHZ_PREFETCH(&row1[1]);
        for (c = 0u; c + 1u < G_COLS; c++) {
            const shz_dce_sqsend_gvtx_t *a = &row0[c], *b = &row1[c];
            pvr_vertex_t *o;
            if (c + 2u < G_COLS) { SHZ_PREFETCH(&row0[c + 2u]); SHZ_PREFETCH(&row1[c + 2u]); }
            o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX; o->x = a->x; o->y = a->y; o->z = a->iw;
            o->u = a->u; o->v = a->v; o->argb = a->argb; o->oargb = 0u;
            pvr_dr_commit(o);
            o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX; o->x = b->x; o->y = b->y; o->z = b->iw;
            o->u = b->u; o->v = b->v; o->argb = b->argb; o->oargb = 0u;
            pvr_dr_commit(o);
        }
        {
            const shz_dce_sqsend_gvtx_t *a = &row0[G_COLS - 1u], *b = &row1[G_COLS - 1u];
            pvr_vertex_t *o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX; o->x = a->x; o->y = a->y; o->z = a->iw;
            o->u = a->u; o->v = a->v; o->argb = a->argb; o->oargb = 0u;
            pvr_dr_commit(o);
            o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX_EOL; o->x = b->x; o->y = b->y; o->z = b->iw;
            o->u = b->u; o->v = b->v; o->argb = b->argb; o->oargb = 0u;
            pvr_dr_commit(o);
        }
    }
    pvr_prim(&hdr_model, sizeof hdr_model);
    for (s = 0u; s < M_STRIPS; s++) {
        const uint16_t *idx = &m_idx[s * M_SLEN];
        SHZ_PREFETCH(&m_aos[idx[0]]); SHZ_PREFETCH(&m_aos[idx[1]]);
        for (i = 0u; i + 1u < M_SLEN; i++) {
            const shz_dce_sqsend_mvtx_t *v = &m_aos[idx[i]];
            pvr_vertex_t *o;
            if (i + 2u < M_SLEN) SHZ_PREFETCH(&m_aos[idx[i + 2u]]);
            o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX; o->x = v->x; o->y = v->y; o->z = v->iw;
            o->u = 0.0f; o->v = 0.0f; o->argb = v->argb; o->oargb = 0u;
            pvr_dr_commit(o);
        }
        {
            const shz_dce_sqsend_mvtx_t *v = &m_aos[idx[M_SLEN - 1u]];
            pvr_vertex_t *o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX_EOL; o->x = v->x; o->y = v->y; o->z = v->iw;
            o->u = 0.0f; o->v = 0.0f; o->argb = v->argb; o->oargb = 0u;
            pvr_dr_commit(o);
        }
    }
}

/* ---- Stage (d): shz_dce_sqsend register-held SQ0/SQ1 + AoS + PREF + peeled EOL ---- */
static __attribute__((noinline)) void send_stage_d(void) {
    unsigned r, s;
    uint32_t sq;
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = shz_dce_sqsend_begin();
    for (r = 0u; r < G_STRIPS; r++)
        sq = shz_dce_sqsend_ground_aos(sq, &g_aos[r * G_COLS], &g_aos[(r + 1u) * G_COLS], G_COLS);
    shz_dce_sqsend_end(sq);
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    for (s = 0u; s < M_STRIPS; s++)
        sq = shz_dce_sqsend_model_aos(sq, m_aos, &m_idx[s * M_SLEN], M_SLEN);
    shz_dce_sqsend_end(sq);
}

/* ---- Stage (h): FSCHG 64-bit FMOV.D pairwise loads & SQ stores (inline SH-4 asm) ---- */
static __attribute__((noinline)) void send_stage_h(void) {
    unsigned r, s;
    uint32_t sq;
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = shz_dce_sqsend_begin();
    for (r = 0u; r < G_STRIPS; r++)
        sq = shz_dce_sqsend_ground_fmovd(sq, &g_rec[r * G_COLS], &g_rec[(r + 1u) * G_COLS], G_COLS);
    shz_dce_sqsend_end(sq);
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    for (s = 0u; s < M_STRIPS; s++)
        sq = shz_dce_sqsend_model_fmovd(sq, m_rec, &m_idx[s * M_SLEN], M_SLEN);
    shz_dce_sqsend_end(sq);
}

/* ---- Stage (e): hardware bus floor (pre-packed 32B pvr_vertex_t via pvr_prim) ---- */
static __attribute__((noinline)) void send_stage_e(void) {
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    pvr_prim(pre_g, sizeof pre_g);
    pvr_prim(&hdr_model, sizeof hdr_model);
    pvr_prim(pre_m, sizeof pre_m);
}

static __attribute__((noinline)) void build_scene(void) {
    unsigned r, c, s, i, out_g = 0u, out_m = 0u;
    for (r = 0u; r < TEX_SIDE * TEX_SIDE; r++)
        tex_src[r] = (((r >> 3) ^ (r >> 9)) & 1u) ? 0x632cu : 0x4208u;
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
    shz_dce_sqsend_pack_ground(g_aos, g_scr, g_uv, g_col, NULL, G_VERTS);
    shz_dce_sqsend_pack_model(m_aos, m_scr, m_col, M_VERTS);
    for (i = 0u; i < G_VERTS; i++) {
        g_rec[i].flags = PVR_CMD_VERTEX;
        g_rec[i].x = g_aos[i].x; g_rec[i].y = g_aos[i].y; g_rec[i].z = g_aos[i].iw;
        g_rec[i].u = g_aos[i].u; g_rec[i].v = g_aos[i].v;
        g_rec[i].argb = g_aos[i].argb; g_rec[i].oargb = 0u;
    }
    for (i = 0u; i < M_VERTS; i++) {
        m_rec[i].flags = PVR_CMD_VERTEX;
        m_rec[i].x = m_aos[i].x; m_rec[i].y = m_aos[i].y; m_rec[i].z = m_aos[i].iw;
        m_rec[i].u = 0.0f; m_rec[i].v = 0.0f;
        m_rec[i].argb = m_aos[i].argb; m_rec[i].oargb = 0u;
    }
    for (r = 0u; r < G_STRIPS; r++) {
        const shz_dce_sqsend_gvtx_t *row0 = &g_aos[r * G_COLS], *row1 = &g_aos[(r + 1u) * G_COLS];
        for (c = 0u; c < G_COLS; c++) {
            pvr_vertex_t *a = &pre_g[out_g++], *b = &pre_g[out_g++];
            a->flags = PVR_CMD_VERTEX; a->x = row0[c].x; a->y = row0[c].y; a->z = row0[c].iw;
            a->u = row0[c].u; a->v = row0[c].v; a->argb = row0[c].argb; a->oargb = 0u;
            b->flags = (c + 1u == G_COLS) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            b->x = row1[c].x; b->y = row1[c].y; b->z = row1[c].iw;
            b->u = row1[c].u; b->v = row1[c].v; b->argb = row1[c].argb; b->oargb = 0u;
        }
    }
    for (s = 0u; s < M_STRIPS; s++) {
        const uint16_t *idx = &m_idx[s * M_SLEN];
        for (i = 0u; i < M_SLEN; i++) {
            const shz_dce_sqsend_mvtx_t *v = &m_aos[idx[i]];
            pvr_vertex_t *o = &pre_m[out_m++];
            o->flags = (i + 1u == M_SLEN) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            o->x = v->x; o->y = v->y; o->z = v->iw;
            o->u = 0.0f; o->v = 0.0f; o->argb = v->argb; o->oargb = 0u;
        }
    }
}

static __attribute__((noinline)) void run_stage(unsigned st) {
    stage_res_t *r = &res[st];
    uint64_t prev = 0u, send_ns = 0u, fr_us = 0u, rnd_ns = 0u;
    unsigned f, stat_n = 0u, e;
    sh4der_pvrx_ta_t e0, e1, de;

    memset(r, 0, sizeof *r);
    sh4der_pvrx_ta_errors(&e0);
    for (f = 0u; f < FRAMES; f++) {
        uint64_t tf, t0, t1;
        sh4der_pvrx_wait_idle();
        tf = ns_now();
        if (f > 0u && f >= SKIP) fr_us += (unsigned)((tf - prev) / 1000ull);
        prev = tf;

        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        t0 = ns_now();
        switch (st) {
            case 0u: send_stage_f(); break;
            case 1u: send_stage_g(); break;
            case 2u: send_stage_d(); break;
            case 3u: send_stage_h(); break;
            default: send_stage_e(); break;
        }
        t1 = ns_now();
        pvr_list_finish();
        sh4der_pvrx_scene_finish();

        if (f >= SKIP) {
            const uint64_t dns = t1 - t0;
            const unsigned dus = (unsigned)(dns / 1000ull);
            send_ns += dns;
            if (dus > r->send_max_us) r->send_max_us = dus;
            if ((f % 10u) == 0u) {
                pvr_stats_t ps;
                if (pvr_get_stats(&ps) == 0) {
                    rnd_ns += ps.rnd_last_time;
                    if ((unsigned)ps.vtx_buffer_used_max > r->vtx_buf_max)
                        r->vtx_buf_max = (unsigned)ps.vtx_buffer_used_max;
                    stat_n++;
                }
            }
        }
        sh4der_fault_stage(&crumbs, st_name[st]);
        sh4der_fault_beat(&crumbs);
    }
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&e1);
    sh4der_pvrx_ta_since(&e1, &e0, &de);
    for (e = 0u; e < SH4DER_PVRX_TA_EVENTS; e++) r->ta_ev[e] = de.n[e];
    r->send_mean_us  = (unsigned)((send_ns / COUNTED) / 1000ull);
    r->ns_per_vtx    = (unsigned)(send_ns / ((uint64_t)COUNTED * VERTS_PER_FRAME));
    r->frame_mean_us = (unsigned)(fr_us / COUNTED);
    r->rnd_mean_us   = stat_n ? (unsigned)((rnd_ns / stat_n) / 1000ull) : 0u;
}

static void add_bar(const char *title, const char *unit, float (*pick)(const stage_res_t *)) {
    pg_plot_t *p = pg_plot(title, "stage", unit, 1);
    unsigned s;
    pg_series(p, "mean");
    for (s = 0u; s < STAGES; s++) { pg_cat(p, st_short[s]); pg_point(p, (float)s, pick(&res[s])); }
}
static float pick_send_ms(const stage_res_t *r) { return (float)r->send_mean_us * 0.001f; }
static float pick_ns_vtx(const stage_res_t *r)  { return (float)r->ns_per_vtx; }

static void report(uint32_t rev, uint32_t sb) {
    unsigned s;
    const int floor_ns = (int)res[4].ns_per_vtx;
    pg_nlines = 0; pg_nplots = 0;
    say("KOS pvr_dr vs shz_dce_sqsend vs FSCHG FMOV.D (11k v)");
    say("build %s  lib %s  diff %s", SQDR_STR(SQDR_TAG), SQDR_STR(SQDR_LIB), SQDR_STR(SQDR_DIFF));
    say("HOLLY %04lx SB %02lx (%s)  %u+%u fr/stage",
        (unsigned long)rev, (unsigned long)sb, sh4der_pvrx_revision_name(rev, sb),
        (unsigned)SKIP, (unsigned)COUNTED);
    say("");
    say("STAGE              SEND ms  ns/v  vs(e)  FRM ms  PVR ms");
    for (s = 0u; s < STAGES; s++) {
        const stage_res_t *r = &res[s];
        const int gap = (int)r->ns_per_vtx - floor_ns;
        say("%-17s  %3u.%02u  %4u  %+4d   %3u.%02u  %3u.%02u",
            st_name[s],
            r->send_mean_us / 1000u, (r->send_mean_us % 1000u) / 10u,
            r->ns_per_vtx, gap,
            r->frame_mean_us / 1000u, (r->frame_mean_us % 1000u) / 10u,
            r->rnd_mean_us / 1000u, (r->rnd_mean_us % 1000u) / 10u);
    }
    say("");
    say("vtx_buf peak: %u B   stage(d) TA ev [ISP/FIFO/OPB/PRM]: %lu/%lu/%lu/%lu",
        res[2].vtx_buf_max,
        (unsigned long)res[2].ta_ev[0], (unsigned long)res[2].ta_ev[1],
        (unsigned long)res[2].ta_ev[2], (unsigned long)res[2].ta_ev[3]);
    say("KOS <dc/pvr.h>:1015 pvr_dr_target() = (void*)(pvr_dr_addr ^= 32)");
    say("  loads+stores global pvr_dr_addr per vertex; commit = sq_flush");
    say("h: FSCHG 64-bit fmov.d pair loads & pre-dec SQ stores (32B rec)");

    add_bar("SH-4 submit ms (KOS DR vs dceSQ vs FMOV.D)", "ms", pick_send_ms);
    add_bar("SH-4 ns/vertex (KOS DR vs dceSQ vs FMOV.D)", "ns/v", pick_ns_vtx);
}

static int fault_done;
static void run_all(uint32_t *rev_out, uint32_t *sb_out) {
    pvr_init_params_t params = {
        { PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0 },
        1024u * 1024u, 0, 0, 0, 3, 0
    };
    pvr_poly_cxt_t cxt;
    unsigned s;

    if (pvr_init(&params) < 0) return;
    sh4der_pvrx_wait_hook(2);
    sh4der_pvrx_ta_errors_hook(1);
    sh4der_pvrx_revision(rev_out, sb_out);
    pvr_set_bg_color(0.08f, 0.10f, 0.14f);
    if (!fault_done) { fault_done = 1; sh4der_fault_init(&crumbs); }

    tex_vram = pvr_mem_malloc(sizeof tex_src);
    if (tex_vram) {
        build_scene();
        pvr_txr_load(tex_src, tex_vram, sizeof tex_src);
        pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED,
                         (int)TEX_SIDE, (int)TEX_SIDE, tex_vram, PVR_FILTER_BILINEAR);
        cxt.gen.culling = PVR_CULLING_NONE;
        pvr_poly_compile(&hdr_ground, &cxt);
        pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
        cxt.gen.culling = PVR_CULLING_NONE;
        pvr_poly_compile(&hdr_model, &cxt);
        for (s = 0u; s < STAGES; s++) run_stage(s);
        sh4der_pvrx_wait_idle();
        pvr_mem_free(tex_vram); tex_vram = NULL;
    }
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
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
        prev = now;
        if (redraw) {
            pg_draw(page % pages, "SQ DR vs FMOV.D", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        thd_sleep(20);
    }
    return 0;
}
