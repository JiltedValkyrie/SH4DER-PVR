/* SH4DER-PVR: Group 1 SQ bench — library passes before/after (warp mesh, psm_a casters, motes+bolt).
   demo/psm/sqbench/sqg1_spike.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Dreamcast math & SQ submit: SH4ZAM (MIT, Falco Girgis) & SH4ZAM-DCE (shz_dce_sqsend.h).

   Compares each library pass's current per-vertex pvr_prim(&v, 32) submit against shz_dce_sqsend
   on identical geometry and frames (20 warm-up + 250 counted frames per stage):
     1A/1B  sh4der_warp mesh   2,460 verts (30 x 41 grid strips)   pvr_prim vs shz_dce_sqsend_ground_aos
     2A/2B  sh4der_psm_a cast  3,600 verts (1,200 triangles)       pvr_prim vs shz_dce_sqsend_vtx_col
     3A/3B  motes + bolt         752 verts (128 sprites + 60 quads) pvr_prim vs shz_dce_sqsend_vtx/_col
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

#ifndef SQG_TAG
#define SQG_TAG sqg1a
#endif
#ifndef SQG_LIB
#define SQG_LIB unknown
#endif
#ifndef SQG_DIFF
#define SQG_DIFF unknown
#endif
#define SQG_STR_(x) #x
#define SQG_STR(x)  SQG_STR_(x)

#define PG_PREFIX "sqg1"
#define PG_LINES_MAX 120u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

/* ---- Workload dimensions (matching src/sh4der_warp.c, sh4der_psm_a.c, sh4der_motes.c, sh4der_bolt.c) ---- */
#define WARP_ROWS   31u
#define WARP_COLS   41u
#define WARP_VERTS  (WARP_ROWS * WARP_COLS)
#define WARP_STRIPS (WARP_ROWS - 1u)
#define WARP_OUT    (WARP_STRIPS * WARP_COLS * 2u)   /* 2,460 verts */

#define PSMA_TRIS   1200u
#define PSMA_OUT    (PSMA_TRIS * 3u)                 /* 3,600 verts */

#define MOTE_QUADS  128u
#define BOLT_QUADS  60u
#define MB_OUT      ((MOTE_QUADS + BOLT_QUADS) * 4u) /* 752 verts */

#define STAGES      6u
#define FRAMES      270u
#define SKIP        20u
#define COUNTED     (FRAMES - SKIP)
#define TEX_SIDE    64u

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

static shz_dce_sqsend_gvtx_t warp_aos[WARP_VERTS] __attribute__((aligned(32)));
static shz_dce_sqsend_mvtx_t psma_aos[PSMA_OUT]   __attribute__((aligned(32)));
static shz_dce_sqsend_gvtx_t mote_aos[MOTE_QUADS * 4u] __attribute__((aligned(32)));
static shz_dce_sqsend_mvtx_t bolt_aos[BOLT_QUADS * 4u] __attribute__((aligned(32)));

static uint16_t tex_src[TEX_SIDE * TEX_SIDE] __attribute__((aligned(32)));
static pvr_ptr_t tex_vram;
static pvr_poly_hdr_t hdr_tex, hdr_col;

typedef struct {
    unsigned verts;
    unsigned send_mean_us, send_max_us, ns_per_vtx;
    unsigned frame_mean_us, rnd_mean_us;
    uint32_t ta_errs;
} stage_res_t;

static const char *const st_name[STAGES] = {
    "1A warp prim",  "1B warp SQ",
    "2A psmA prim",  "2B psmA SQ",
    "3A mt+bl prim", "3B mt+bl SQ"
};
static const char *const st_short[STAGES] = {
    "1A:wp", "1B:wQ", "2A:pa", "2B:pQ", "3A:mb", "3B:mQ"
};
static const unsigned st_verts[STAGES] = {
    WARP_OUT, WARP_OUT, PSMA_OUT, PSMA_OUT, MB_OUT, MB_OUT
};
static stage_res_t res[STAGES];

/* ---- 1A/1B: sh4der_warp mesh (2,460 verts) ---- */
static __attribute__((noinline)) void send_warp_prim(void) {
    unsigned r, c;
    pvr_prim(&hdr_tex, sizeof hdr_tex);
    for (r = 0u; r < WARP_STRIPS; r++) {
        const shz_dce_sqsend_gvtx_t *r0 = &warp_aos[r * WARP_COLS];
        const shz_dce_sqsend_gvtx_t *r1 = &warp_aos[(r + 1u) * WARP_COLS];
        for (c = 0u; c < WARP_COLS; c++) {
            pvr_vertex_t v;
            v.flags = PVR_CMD_VERTEX;
            v.x = r0[c].x; v.y = r0[c].y; v.z = r0[c].iw;
            v.u = r0[c].u; v.v = r0[c].v; v.argb = r0[c].argb; v.oargb = 0u;
            pvr_prim(&v, sizeof v);
            v.flags = (c + 1u == WARP_COLS) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v.x = r1[c].x; v.y = r1[c].y; v.z = r1[c].iw;
            v.u = r1[c].u; v.v = r1[c].v; v.argb = r1[c].argb; v.oargb = 0u;
            pvr_prim(&v, sizeof v);
        }
    }
}

static __attribute__((noinline)) void send_warp_sq(void) {
    unsigned r;
    uint32_t sq;
    pvr_prim(&hdr_tex, sizeof hdr_tex);
    sq = shz_dce_sqsend_begin();
    for (r = 0u; r < WARP_STRIPS; r++) {
        sq = shz_dce_sqsend_ground_aos(sq, &warp_aos[r * WARP_COLS], &warp_aos[(r + 1u) * WARP_COLS], WARP_COLS);
    }
    shz_dce_sqsend_end(sq);
}

/* ---- 2A/2B: sh4der_psm_a caster submit (3,600 verts = 1,200 tris) ---- */
static __attribute__((noinline)) void send_psma_prim(void) {
    unsigned t;
    pvr_prim(&hdr_col, sizeof hdr_col);
    for (t = 0u; t < PSMA_TRIS; t++) {
        const shz_dce_sqsend_mvtx_t *p = &psma_aos[t * 3u];
        pvr_vertex_t v;
        v.u = 0.0f; v.v = 0.0f; v.oargb = 0u;
        v.flags = PVR_CMD_VERTEX;     v.x = p[0].x; v.y = p[0].y; v.z = p[0].iw; v.argb = p[0].argb; pvr_prim(&v, sizeof v);
        v.flags = PVR_CMD_VERTEX;     v.x = p[1].x; v.y = p[1].y; v.z = p[1].iw; v.argb = p[1].argb; pvr_prim(&v, sizeof v);
        v.flags = PVR_CMD_VERTEX_EOL; v.x = p[2].x; v.y = p[2].y; v.z = p[2].iw; v.argb = p[2].argb; pvr_prim(&v, sizeof v);
    }
}

static __attribute__((noinline)) void send_psma_sq(void) {
    unsigned t;
    uint32_t sq;
    pvr_prim(&hdr_col, sizeof hdr_col);
    sq = shz_dce_sqsend_begin();
    for (t = 0u; t < PSMA_TRIS; t++) {
        const shz_dce_sqsend_mvtx_t *p = &psma_aos[t * 3u];
        if (t + 2u < PSMA_TRIS) SHZ_PREFETCH(&psma_aos[(t + 2u) * 3u]);
        sq = shz_dce_sqsend_vtx_col(sq, PVR_CMD_VERTEX,     p[0].x, p[0].y, p[0].iw, p[0].argb);
        sq = shz_dce_sqsend_vtx_col(sq, PVR_CMD_VERTEX,     p[1].x, p[1].y, p[1].iw, p[1].argb);
        sq = shz_dce_sqsend_vtx_col(sq, PVR_CMD_VERTEX_EOL, p[2].x, p[2].y, p[2].iw, p[2].argb);
    }
    shz_dce_sqsend_end(sq);
}

/* ---- 3A/3B: sh4der_motes (128 quads) + sh4der_bolt (60 quads) ---- */
static __attribute__((noinline)) void send_mb_prim(void) {
    unsigned q, k;
    pvr_prim(&hdr_tex, sizeof hdr_tex);
    for (q = 0u; q < MOTE_QUADS; q++) {
        const shz_dce_sqsend_gvtx_t *p = &mote_aos[q * 4u];
        for (k = 0u; k < 4u; k++) {
            pvr_vertex_t v;
            v.flags = (k == 3u) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v.x = p[k].x; v.y = p[k].y; v.z = p[k].iw;
            v.u = p[k].u; v.v = p[k].v; v.argb = p[k].argb; v.oargb = 0u;
            pvr_prim(&v, sizeof v);
        }
    }
    pvr_prim(&hdr_col, sizeof hdr_col);
    for (q = 0u; q < BOLT_QUADS; q++) {
        const shz_dce_sqsend_mvtx_t *p = &bolt_aos[q * 4u];
        for (k = 0u; k < 4u; k++) {
            pvr_vertex_t v;
            v.flags = (k == 3u) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v.x = p[k].x; v.y = p[k].y; v.z = p[k].iw;
            v.u = 0.0f; v.v = 0.0f; v.argb = p[k].argb; v.oargb = 0u;
            pvr_prim(&v, sizeof v);
        }
    }
}

static __attribute__((noinline)) void send_mb_sq(void) {
    unsigned q;
    uint32_t sq;
    pvr_prim(&hdr_tex, sizeof hdr_tex);
    sq = shz_dce_sqsend_begin();
    for (q = 0u; q < MOTE_QUADS; q++) {
        const shz_dce_sqsend_gvtx_t *p = &mote_aos[q * 4u];
        if (q + 1u < MOTE_QUADS) SHZ_PREFETCH(&mote_aos[(q + 1u) * 4u]);
        sq = shz_dce_sqsend_vtx(sq, PVR_CMD_VERTEX,     p[0].x, p[0].y, p[0].iw, p[0].u, p[0].v, p[0].argb);
        sq = shz_dce_sqsend_vtx(sq, PVR_CMD_VERTEX,     p[1].x, p[1].y, p[1].iw, p[1].u, p[1].v, p[1].argb);
        sq = shz_dce_sqsend_vtx(sq, PVR_CMD_VERTEX,     p[2].x, p[2].y, p[2].iw, p[2].u, p[2].v, p[2].argb);
        sq = shz_dce_sqsend_vtx(sq, PVR_CMD_VERTEX_EOL, p[3].x, p[3].y, p[3].iw, p[3].u, p[3].v, p[3].argb);
    }
    shz_dce_sqsend_end(sq);
    pvr_prim(&hdr_col, sizeof hdr_col);
    sq = shz_dce_sqsend_begin();
    for (q = 0u; q < BOLT_QUADS; q++) {
        const shz_dce_sqsend_mvtx_t *p = &bolt_aos[q * 4u];
        if (q + 1u < BOLT_QUADS) SHZ_PREFETCH(&bolt_aos[(q + 1u) * 4u]);
        sq = shz_dce_sqsend_vtx_col(sq, PVR_CMD_VERTEX,     p[0].x, p[0].y, p[0].iw, p[0].argb);
        sq = shz_dce_sqsend_vtx_col(sq, PVR_CMD_VERTEX,     p[1].x, p[1].y, p[1].iw, p[1].argb);
        sq = shz_dce_sqsend_vtx_col(sq, PVR_CMD_VERTEX,     p[2].x, p[2].y, p[2].iw, p[2].argb);
        sq = shz_dce_sqsend_vtx_col(sq, PVR_CMD_VERTEX_EOL, p[3].x, p[3].y, p[3].iw, p[3].argb);
    }
    shz_dce_sqsend_end(sq);
}

static __attribute__((noinline)) void build_scene(void) {
    unsigned r, c, t, q;
    for (r = 0u; r < TEX_SIDE * TEX_SIDE; r++)
        tex_src[r] = (((r >> 3) ^ (r >> 9)) & 1u) ? 0x8410u : 0x528au;
    for (r = 0u; r < WARP_ROWS; r++) {
        for (c = 0u; c < WARP_COLS; c++) {
            shz_dce_sqsend_gvtx_t *v = &warp_aos[r * WARP_COLS + c];
            v->x = 16.0f + (float)c * 15.0f;
            v->y = 16.0f + (float)r * 14.5f;
            v->iw = 0.25f;
            v->u = (float)c * 0.025f;
            v->v = (float)r * 0.033f;
            v->argb = 0xffffffffu;
            v->u2 = 0.0f; v->v2 = 0.0f;
        }
    }
    for (t = 0u; t < PSMA_TRIS; t++) {
        const float x0 = 20.0f + (float)(t % 40u) * 15.0f;
        const float y0 = 20.0f + (float)(t / 40u) * 14.0f;
        shz_dce_sqsend_mvtx_t *p = &psma_aos[t * 3u];
        p[0].x = x0;         p[0].y = y0;         p[0].iw = 0.30f; p[0].argb = 0xff404040u;
        p[1].x = x0 + 12.0f; p[1].y = y0;         p[1].iw = 0.30f; p[1].argb = 0xff404040u;
        p[2].x = x0 + 6.0f;  p[2].y = y0 + 11.0f; p[2].iw = 0.30f; p[2].argb = 0xff404040u;
    }
    for (q = 0u; q < MOTE_QUADS; q++) {
        const float x0 = 24.0f + (float)(q % 16u) * 36.0f;
        const float y0 = 24.0f + (float)(q / 16u) * 48.0f;
        shz_dce_sqsend_gvtx_t *p = &mote_aos[q * 4u];
        p[0].x = x0;        p[0].y = y0;        p[0].iw = 0.4f; p[0].u = 0.0f; p[0].v = 0.0f; p[0].argb = 0xffffc080u;
        p[1].x = x0 + 6.0f; p[1].y = y0;        p[1].iw = 0.4f; p[1].u = 1.0f; p[1].v = 0.0f; p[1].argb = 0xffffc080u;
        p[2].x = x0;        p[2].y = y0 + 6.0f; p[2].iw = 0.4f; p[2].u = 0.0f; p[2].v = 1.0f; p[2].argb = 0xffffc080u;
        p[3].x = x0 + 6.0f; p[3].y = y0 + 6.0f; p[3].iw = 0.4f; p[3].u = 1.0f; p[3].v = 1.0f; p[3].argb = 0xffffc080u;
    }
    for (q = 0u; q < BOLT_QUADS; q++) {
        const float x0 = 40.0f + (float)(q % 15u) * 36.0f;
        const float y0 = 40.0f + (float)(q / 15u) * 90.0f;
        shz_dce_sqsend_mvtx_t *p = &bolt_aos[q * 4u];
        p[0].x = x0;         p[0].y = y0;        p[0].iw = 0.45f; p[0].argb = 0xff80c0ffu;
        p[1].x = x0 + 30.0f; p[1].y = y0 + 3.0f; p[1].iw = 0.45f; p[1].argb = 0xff80c0ffu;
        p[2].x = x0;         p[2].y = y0 + 4.0f; p[2].iw = 0.45f; p[2].argb = 0xff80c0ffu;
        p[3].x = x0 + 30.0f; p[3].y = y0 + 7.0f; p[3].iw = 0.45f; p[3].argb = 0xff80c0ffu;
    }
}

static __attribute__((noinline)) void run_stage(unsigned st) {
    stage_res_t *r = &res[st];
    uint64_t prev = 0u, send_ns = 0u, fr_us = 0u, rnd_ns = 0u;
    unsigned f, stat_n = 0u, e;
    sh4der_pvrx_ta_t e0, e1, de;

    memset(r, 0, sizeof *r);
    r->verts = st_verts[st];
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
            case 0u: send_warp_prim(); break;
            case 1u: send_warp_sq();   break;
            case 2u: send_psma_prim(); break;
            case 3u: send_psma_sq();   break;
            case 4u: send_mb_prim();   break;
            default: send_mb_sq();     break;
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
                if (pvr_get_stats(&ps) == 0) { rnd_ns += ps.rnd_last_time; stat_n++; }
            }
        }
        sh4der_fault_stage(&crumbs, st_name[st]);
        sh4der_fault_beat(&crumbs);
    }
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&e1);
    sh4der_pvrx_ta_since(&e1, &e0, &de);
    for (e = 0u; e < SH4DER_PVRX_TA_EVENTS; e++) r->ta_errs += de.n[e];
    r->send_mean_us  = (unsigned)((send_ns / COUNTED) / 1000ull);
    r->ns_per_vtx    = (unsigned)(send_ns / ((uint64_t)COUNTED * r->verts));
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
    pg_nlines = 0; pg_nplots = 0;
    say("SQ GROUP 1: LIBRARY PASSES (shz_dce_sqsend.h)");
    say("build %s  lib %s  diff %s", SQG_STR(SQG_TAG), SQG_STR(SQG_LIB), SQG_STR(SQG_DIFF));
    say("HOLLY %04lx SB %02lx (%s)  %u+%u fr/stage",
        (unsigned long)rev, (unsigned long)sb, sh4der_pvrx_revision_name(rev, sb),
        (unsigned)SKIP, (unsigned)COUNTED);
    say("");
    say("STAGE          VTX   SEND ms  ns/v  FRAME ms  PVR ms  ERR");
    for (s = 0u; s < STAGES; s++) {
        const stage_res_t *r = &res[s];
        say("%-13s %4u   %3u.%02u  %4u   %3u.%02u   %3u.%02u  %lu",
            st_name[s], r->verts,
            r->send_mean_us / 1000u, (r->send_mean_us % 1000u) / 10u,
            r->ns_per_vtx,
            r->frame_mean_us / 1000u, (r->frame_mean_us % 1000u) / 10u,
            r->rnd_mean_us / 1000u, (r->rnd_mean_us % 1000u) / 10u,
            (unsigned long)r->ta_errs);
    }
    say("");
    say("1: sh4der_warp mesh 2460v  2: sh4der_psm_a 3600v  3: motes+bolt 752v");
    add_bar("Group 1 SH-4 send time (before vs SQ)", "ms", pick_send_ms);
    add_bar("Group 1 ns per vertex (before vs SQ)", "ns/v", pick_ns_vtx);
}

static int fault_done;
static void run_all(uint32_t *rev_out, uint32_t *sb_out) {
    pvr_init_params_t init = pvr_default_params;
    pvr_poly_cxt_t cxt;
    unsigned s;

    init.vertex_buf_size = 1024u * 1024u;
    init.opb_overflow_count = 4u;
    init.autosort_disabled = 1;
    if (pvr_init(&init) < 0) return;
    sh4der_pvrx_wait_hook(2);
    sh4der_pvrx_revision(rev_out, sb_out);
    pvr_set_bg_color(0.06f, 0.08f, 0.12f);
    if (!fault_done) { fault_done = 1; sh4der_fault_init(&crumbs); }

    tex_vram = pvr_mem_malloc(sizeof tex_src);
    build_scene();
    if (tex_vram) {
        pvr_txr_load(tex_src, tex_vram, sizeof tex_src);
        pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED,
                         (int)TEX_SIDE, (int)TEX_SIDE, tex_vram, PVR_FILTER_BILINEAR);
        cxt.gen.culling = PVR_CULLING_NONE;
        pvr_poly_compile(&hdr_tex, &cxt);
        pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
        cxt.gen.culling = PVR_CULLING_NONE;
        pvr_poly_compile(&hdr_col, &cxt);
        for (s = 0u; s < STAGES; s++) run_stage(s);
    }
    sh4der_pvrx_wait_idle();
    if (tex_vram) { pvr_mem_free(tex_vram); tex_vram = NULL; }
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
            pg_draw(page % pages, "SQ GROUP 1: LIB", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        thd_sleep(20);
    }
    return 0;
}
