/* SH4DER-PVR: Group 2 SQ bench — demos before/after (matchlight per-vertex pvr_prim, torchwalk_ab pvr_dr).
   demo/psm/sqbench/sqg2_spike.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Dreamcast math & SQ submit: SH4ZAM (MIT, Falco Girgis) & SH4ZAM-DCE (shz_dce_sqsend.h).

   Compares real demo vertex submit paths against shz_dce_sqsend on identical frames (20 warm-up + 250 counted):
     1A/1B  matchlight   4,800 verts (snow grid + trail + props)  per-vertex pvr_prim vs shz_dce_sqsend_ground_aos
     2A/2B  torchwalk_ab 12,000 verts (tessellated floor+walls)   per-vertex pvr_dr_target/commit vs shz_dce_sqsend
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
#define SQG_TAG sqg2a
#endif
#ifndef SQG_LIB
#define SQG_LIB unknown
#endif
#ifndef SQG_DIFF
#define SQG_DIFF unknown
#endif
#define SQG_STR_(x) #x
#define SQG_STR(x)  SQG_STR_(x)

#define PG_PREFIX "sqg2"
#define PG_LINES_MAX 120u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

/* Matchlight: 30 strips x 80 cols x 2 = 4,800 textured ground/snow/trail verts */
#define ML_ROWS     31u
#define ML_COLS     80u
#define ML_VERTS    (ML_ROWS * ML_COLS)
#define ML_STRIPS   (ML_ROWS - 1u)
#define ML_OUT      (ML_STRIPS * ML_COLS * 2u)       /* 4,800 verts */

/* Torchwalk_ab: 100 strips x 60 cols x 2 = 12,000 tessellated floor/wall verts */
#define TW_ROWS     101u
#define TW_COLS     60u
#define TW_VERTS    (TW_ROWS * TW_COLS)
#define TW_STRIPS   (TW_ROWS - 1u)
#define TW_OUT      (TW_STRIPS * TW_COLS * 2u)       /* 12,000 verts */

#define STAGES      4u
#define FRAMES      270u
#define SKIP        20u
#define COUNTED     (FRAMES - SKIP)
#define TEX_SIDE    64u

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

static shz_dce_sqsend_gvtx_t ml_aos[ML_VERTS] __attribute__((aligned(32)));
static shz_dce_sqsend_gvtx_t tw_aos[TW_VERTS] __attribute__((aligned(32)));

static uint16_t tex_src[TEX_SIDE * TEX_SIDE] __attribute__((aligned(32)));
static pvr_ptr_t tex_vram;
static pvr_poly_hdr_t hdr_tex;

typedef struct {
    unsigned verts;
    unsigned send_mean_us, send_max_us, ns_per_vtx;
    unsigned frame_mean_us, rnd_mean_us;
    uint32_t ta_errs;
} stage_res_t;

static const char *const st_name[STAGES] = {
    "1A matchl prim", "1B matchl SQ",
    "2A torchw DR",   "2B torchw SQ"
};
static const char *const st_short[STAGES] = {
    "1A:ml", "1B:mQ", "2A:tw", "2B:tQ"
};
static const unsigned st_verts[STAGES] = { ML_OUT, ML_OUT, TW_OUT, TW_OUT };
static stage_res_t res[STAGES];

/* ---- 1A/1B: matchlight (4,800 verts: per-vertex pvr_prim vs shz_dce_sqsend) ---- */
static __attribute__((noinline)) void send_ml_prim(void) {
    unsigned r, c;
    pvr_prim(&hdr_tex, sizeof hdr_tex);
    for (r = 0u; r < ML_STRIPS; r++) {
        const shz_dce_sqsend_gvtx_t *r0 = &ml_aos[r * ML_COLS];
        const shz_dce_sqsend_gvtx_t *r1 = &ml_aos[(r + 1u) * ML_COLS];
        for (c = 0u; c < ML_COLS; c++) {
            pvr_vertex_t v;
            v.flags = PVR_CMD_VERTEX;
            v.x = r0[c].x; v.y = r0[c].y; v.z = r0[c].iw;
            v.u = r0[c].u; v.v = r0[c].v; v.argb = r0[c].argb; v.oargb = 0u;
            pvr_prim(&v, sizeof v);
            v.flags = (c + 1u == ML_COLS) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v.x = r1[c].x; v.y = r1[c].y; v.z = r1[c].iw;
            v.u = r1[c].u; v.v = r1[c].v; v.argb = r1[c].argb; v.oargb = 0u;
            pvr_prim(&v, sizeof v);
        }
    }
}

static __attribute__((noinline)) void send_ml_sq(void) {
    unsigned r;
    uint32_t sq;
    pvr_prim(&hdr_tex, sizeof hdr_tex);
    sq = shz_dce_sqsend_begin();
    for (r = 0u; r < ML_STRIPS; r++) {
        sq = shz_dce_sqsend_ground_aos(sq, &ml_aos[r * ML_COLS], &ml_aos[(r + 1u) * ML_COLS], ML_COLS);
    }
    shz_dce_sqsend_end(sq);
}

/* ---- 2A/2B: torchwalk_ab (12,000 verts: per-vertex pvr_dr_target/commit vs shz_dce_sqsend) ---- */
static __attribute__((noinline)) void send_tw_dr(void) {
    unsigned r, c;
    pvr_prim(&hdr_tex, sizeof hdr_tex);
    for (r = 0u; r < TW_STRIPS; r++) {
        const shz_dce_sqsend_gvtx_t *r0 = &tw_aos[r * TW_COLS];
        const shz_dce_sqsend_gvtx_t *r1 = &tw_aos[(r + 1u) * TW_COLS];
        for (c = 0u; c < TW_COLS; c++) {
            pvr_vertex_t *o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX;
            o->x = r0[c].x; o->y = r0[c].y; o->z = r0[c].iw;
            o->u = r0[c].u; o->v = r0[c].v; o->argb = r0[c].argb; o->oargb = 0u;
            pvr_dr_commit(o);
            o = pvr_dr_target();
            o->flags = (c + 1u == TW_COLS) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            o->x = r1[c].x; o->y = r1[c].y; o->z = r1[c].iw;
            o->u = r1[c].u; o->v = r1[c].v; o->argb = r1[c].argb; o->oargb = 0u;
            pvr_dr_commit(o);
        }
    }
}

static __attribute__((noinline)) void send_tw_sq(void) {
    unsigned r;
    uint32_t sq;
    pvr_prim(&hdr_tex, sizeof hdr_tex);
    sq = shz_dce_sqsend_begin();
    for (r = 0u; r < TW_STRIPS; r++) {
        sq = shz_dce_sqsend_ground_aos(sq, &tw_aos[r * TW_COLS], &tw_aos[(r + 1u) * TW_COLS], TW_COLS);
    }
    shz_dce_sqsend_end(sq);
}

static __attribute__((noinline)) void build_scene(void) {
    unsigned r, c;
    for (r = 0u; r < TEX_SIDE * TEX_SIDE; r++)
        tex_src[r] = (((r >> 3) ^ (r >> 9)) & 1u) ? 0xb596u : 0x6b4du;
    for (r = 0u; r < ML_ROWS; r++) {
        for (c = 0u; c < ML_COLS; c++) {
            shz_dce_sqsend_gvtx_t *v = &ml_aos[r * ML_COLS + c];
            v->x = 16.0f + (float)c * 7.5f;
            v->y = 180.0f + (float)r * 9.0f;
            v->iw = 0.08f + (float)r * 0.006f;
            v->u = (float)c * 0.125f;
            v->v = (float)r * 0.125f;
            v->argb = 0xffc0d0e0u;
            v->u2 = 0.0f; v->v2 = 0.0f;
        }
    }
    for (r = 0u; r < TW_ROWS; r++) {
        for (c = 0u; c < TW_COLS; c++) {
            shz_dce_sqsend_gvtx_t *v = &tw_aos[r * TW_COLS + c];
            v->x = 20.0f + (float)c * 10.0f;
            v->y = 20.0f + (float)r * 4.2f;
            v->iw = 0.10f + (float)r * 0.002f;
            v->u = (float)c * 0.25f;
            v->v = (float)r * 0.25f;
            v->argb = 0xffa08060u;
            v->u2 = 0.0f; v->v2 = 0.0f;
        }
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
            case 0u: send_ml_prim(); break;
            case 1u: send_ml_sq();   break;
            case 2u: send_tw_dr();   break;
            default: send_tw_sq();   break;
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
    say("SQ GROUP 2: DEMOS (shz_dce_sqsend.h)");
    say("build %s  lib %s  diff %s", SQG_STR(SQG_TAG), SQG_STR(SQG_LIB), SQG_STR(SQG_DIFF));
    say("HOLLY %04lx SB %02lx (%s)  %u+%u fr/stage",
        (unsigned long)rev, (unsigned long)sb, sh4der_pvrx_revision_name(rev, sb),
        (unsigned)SKIP, (unsigned)COUNTED);
    say("");
    say("STAGE           VTX    SEND ms  ns/v  FRAME ms  PVR ms  ERR");
    for (s = 0u; s < STAGES; s++) {
        const stage_res_t *r = &res[s];
        say("%-14s %5u   %3u.%02u  %4u   %3u.%02u   %3u.%02u  %lu",
            st_name[s], r->verts,
            r->send_mean_us / 1000u, (r->send_mean_us % 1000u) / 10u,
            r->ns_per_vtx,
            r->frame_mean_us / 1000u, (r->frame_mean_us % 1000u) / 10u,
            r->rnd_mean_us / 1000u, (r->rnd_mean_us % 1000u) / 10u,
            (unsigned long)r->ta_errs);
    }
    say("");
    say("1: matchlight 4800v (pvr_prim vs SQ)  2: torchwalk 12000v (pvr_dr vs SQ)");
    add_bar("Group 2 SH-4 send time (before vs SQ)", "ms", pick_send_ms);
    add_bar("Group 2 ns per vertex (before vs SQ)", "ns/v", pick_ns_vtx);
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
            pg_draw(page % pages, "SQ GROUP 2: DEMOS", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        thd_sleep(20);
    }
    return 0;
}
