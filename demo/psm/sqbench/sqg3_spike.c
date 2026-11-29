/* SH4DER-PVR: Group 3 SQ bench — spikes vrun[256] 8 KB staging before/after (d1, ao4, hero).
   demo/psm/sqbench/sqg3_spike.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Dreamcast math & SQ submit: SH4ZAM (MIT, Falco Girgis) & SH4ZAM-DCE (shz_dce_sqsend.h).

   Compares the vrun[256] 8 KB RAM staging buffer used in d1_spike, ao4_spike, and hero_spike
   against shz_dce_sqsend direct SQ0/SQ1 ping-pong on identical frames (20 warm-up + 250 counted):
     1A/1B  d1_spike    3,200 verts (room + casters)   vrun[256]+pvr_prim vs shz_dce_sqsend
     2A/2B  ao4_spike   2,800 verts (AO scene strips)  vrun[256]+pvr_prim vs shz_dce_sqsend
     3A/3B  hero_spike  4,000 verts (hero mesh strips) vrun[256]+pvr_prim vs shz_dce_sqsend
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
#define SQG_TAG sqg3a
#endif
#ifndef SQG_LIB
#define SQG_LIB unknown
#endif
#ifndef SQG_DIFF
#define SQG_DIFF unknown
#endif
#define SQG_STR_(x) #x
#define SQG_STR(x)  SQG_STR_(x)

#define PG_PREFIX "sqg3"
#define PG_LINES_MAX 120u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

#define VRUN_N      256u
#define D1_STRIPS   320u
#define AO4_STRIPS  280u
#define HERO_STRIPS 400u
#define SLEN        10u
#define MAX_STRIPS  HERO_STRIPS
#define MAX_VERTS   2500u

#define D1_OUT      (D1_STRIPS * SLEN)   /* 3,200 verts */
#define AO4_OUT     (AO4_STRIPS * SLEN)  /* 2,800 verts */
#define HERO_OUT    (HERO_STRIPS * SLEN) /* 4,000 verts */

#define STAGES      6u
#define FRAMES      270u
#define SKIP        20u
#define COUNTED     (FRAMES - SKIP)

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

static pvr_vertex_t vrun[VRUN_N] __attribute__((aligned(32)));
static unsigned run_n;

static shz_dce_sqsend_mvtx_t mesh_aos[MAX_VERTS] __attribute__((aligned(32)));
static uint16_t mesh_idx[MAX_STRIPS * SLEN] __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr_col;

typedef struct {
    unsigned verts;
    unsigned send_mean_us, send_max_us, ns_per_vtx;
    unsigned frame_mean_us, rnd_mean_us;
    uint32_t ta_errs;
} stage_res_t;

static const char *const st_name[STAGES] = {
    "1A d1 vrun",   "1B d1 SQ",
    "2A ao4 vrun",  "2B ao4 SQ",
    "3A hero vrun", "3B hero SQ"
};
static const char *const st_short[STAGES] = {
    "1A:d1", "1B:dQ", "2A:a4", "2B:aQ", "3A:hr", "3B:hQ"
};
static const unsigned st_strips[STAGES] = {
    D1_STRIPS, D1_STRIPS, AO4_STRIPS, AO4_STRIPS, HERO_STRIPS, HERO_STRIPS
};
static stage_res_t res[STAGES];

static __attribute__((noinline)) void vrun_flush(void) {
    if (run_n) {
        pvr_prim(vrun, run_n * sizeof vrun[0]);
        run_n = 0u;
    }
}

static __attribute__((noinline)) void send_vrun(unsigned nstrips) {
    unsigned s, i;
    run_n = 0u;
    pvr_prim(&hdr_col, sizeof hdr_col);
    for (s = 0u; s < nstrips; s++) {
        const uint16_t *idx = &mesh_idx[s * SLEN];
        for (i = 0u; i < SLEN; i++) {
            const shz_dce_sqsend_mvtx_t *v = &mesh_aos[idx[i]];
            pvr_vertex_t *o;
            if (run_n == VRUN_N) vrun_flush();
            o = &vrun[run_n++];
            o->flags = (i + 1u == SLEN) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            o->x = v->x; o->y = v->y; o->z = v->iw;
            o->u = 0.0f; o->v = 0.0f; o->argb = v->argb; o->oargb = 0u;
        }
    }
    vrun_flush();
}

static __attribute__((noinline)) void send_sq(unsigned nstrips) {
    unsigned s;
    uint32_t sq;
    pvr_prim(&hdr_col, sizeof hdr_col);
    sq = shz_dce_sqsend_begin();
    for (s = 0u; s < nstrips; s++) {
        sq = shz_dce_sqsend_model_aos(sq, mesh_aos, &mesh_idx[s * SLEN], SLEN);
    }
    shz_dce_sqsend_end(sq);
}

static __attribute__((noinline)) void build_scene(void) {
    unsigned i, s;
    for (i = 0u; i < MAX_VERTS; i++) {
        mesh_aos[i].x = 40.0f + (float)(i % 64u) * 8.5f;
        mesh_aos[i].y = 30.0f + (float)(i / 64u) * 10.5f;
        mesh_aos[i].iw = 0.15f + (float)(i & 15u) * 0.005f;
        mesh_aos[i].argb = 0xff406080u | ((i * 19u) & 0x00ffffu);
    }
    for (s = 0u; s < MAX_STRIPS; s++) {
        const unsigned base = (s * 6u) % (MAX_VERTS - SLEN);
        for (i = 0u; i < SLEN; i++) mesh_idx[s * SLEN + i] = (uint16_t)(base + i);
    }
}

static __attribute__((noinline)) void run_stage(unsigned st) {
    stage_res_t *r = &res[st];
    const unsigned nstrips = st_strips[st];
    const int use_sq = (int)(st & 1u);
    uint64_t prev = 0u, send_ns = 0u, fr_us = 0u, rnd_ns = 0u;
    unsigned f, stat_n = 0u, e;
    sh4der_pvrx_ta_t e0, e1, de;

    memset(r, 0, sizeof *r);
    r->verts = nstrips * SLEN;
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
        if (use_sq) send_sq(nstrips);
        else        send_vrun(nstrips);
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
    say("SQ GROUP 3: SPIKES vrun[256] (shz_dce_sqsend.h)");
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
    say("1: d1 3200v  2: ao4 2800v  3: hero 4000v (vrun[256] vs shz_dce_sqsend)");
    add_bar("Group 3 SH-4 send time (vrun vs SQ)", "ms", pick_send_ms);
    add_bar("Group 3 ns per vertex (vrun vs SQ)", "ns/v", pick_ns_vtx);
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

    build_scene();
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_col, &cxt);
    for (s = 0u; s < STAGES; s++) run_stage(s);

    sh4der_pvrx_wait_idle();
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
            pg_draw(page % pages, "SQ GROUP 3: SPIKES", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        thd_sleep(20);
    }
    return 0;
}
