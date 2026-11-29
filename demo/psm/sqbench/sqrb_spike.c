/* SH4DER-PVR: Step 3 Route B depth compare & mover triangle raster benchmark (sqrb1).
   demo/psm/sqbench/sqrb_spike.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Dreamcast math & batch kernels: SH4ZAM (MIT, Falco Girgis) & SH4ZAM-DCE (shz_dce_shadow.h).

   Isolates where Route B spends its time on 4,000 receiver compares and 320 mover triangles (~16 texels/tri):
     (a) lit scalar (4k)   per-vertex sh4der_psm_raster_lit (3 FTRV/pt)
     (b) lit batch (4k)    sh4der_psm_raster_lit_n -> shz_dce_shadow_compare_batch (1 FTRV/pt)
     (c) tri full (320)    sh4der_psm_raster_tri (world xform + homogeneous clip + ___udivsi3 + fill)
     (d) tri_h clip (320)  sh4der_psm_raster_tri_h (pre-xformed + homogeneous clip + fill)
     (e) tri noclip (320)  unclipped fast path (inside-map check -> direct sh4der_psm_raster_px_, 0 clip/udiv)
*/

#include <kos.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_suite.h"
#include "sh4der_pvrx.h"
#include "sh4der_psm_raster.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifndef SQR_TAG
#define SQR_TAG sqrb1
#endif
#ifndef SQR_LIB
#define SQR_LIB unknown
#endif
#define SQR_STR_(x) #x
#define SQR_STR(x)  SQR_STR_(x)

#define PG_PREFIX "sqrb"
#define PG_LINES_MAX 120u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

#define MAP_SIDE  256u
#define RECV_N    4000u
#define MOVER_T   320u
#define STAGES    5u
#define WARMUP    15u
#define RUNS      150u

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

static uint16_t depth_buf[MAP_SIDE * MAP_SIDE] __attribute__((aligned(32)));
static sh4der_psm_raster_t rast;
static sh4der_psm_t map_cfg;

static float rpos[RECV_N][3] __attribute__((aligned(32)));
static uint8_t rlit[RECV_N]  __attribute__((aligned(32)));

static float mtri_w[MOVER_T][3][3] __attribute__((aligned(32)));
static float mtri_h[MOVER_T][3][4] __attribute__((aligned(32)));
static volatile uint32_t sink_acc;

static __attribute__((noinline)) void run_lit_scalar(void) {
    const float t1[3] = { 1.0f, 0.0f, 0.0f }, t2[3] = { 0.0f, 0.0f, 1.0f };
    unsigned i;
    for (i = 0u; i < RECV_N; i++)
        rlit[i] = (uint8_t)(sh4der_psm_raster_lit_plane(&rast, rpos[i], t1, t2, 0.04f, 0) * 255.0f);
}

static __attribute__((noinline)) void run_lit_batch(void) {
    const float t1[3] = { 1.0f, 0.0f, 0.0f }, t2[3] = { 0.0f, 0.0f, 1.0f };
    sh4der_psm_raster_lit_n(&rast, &rpos[0][0], sizeof(rpos[0]), RECV_N, t1, t2, 0.04f, 0.5f, 0, rlit, 1u);
}

static __attribute__((noinline)) void run_tri_full(void) {
    unsigned i;
    for (i = 0u; i < MOVER_T; i++)
        sh4der_psm_raster_tri(&rast, mtri_w[i][0], mtri_w[i][1], mtri_w[i][2]);
}

static __attribute__((noinline)) void run_tri_h(void) {
    unsigned i;
    for (i = 0u; i < MOVER_T; i++)
        sh4der_psm_raster_tri_h(&rast, mtri_h[i][0], mtri_h[i][1], mtri_h[i][2]);
}

/* Unclipped fast path: when all 3 homogeneous vertices satisfy w > 0 and |X|<=w, |Y|<=w,
   project directly and call sh4der_psm_raster_px_, bypassing homogeneous clip & ___udivsi3_i4i. */
static __attribute__((noinline)) void run_tri_noclip(void) {
    const float half = 0.5f * (float)rast.size;
    unsigned i;
    for (i = 0u; i < MOVER_T; i++) {
        const float *a = mtri_h[i][0], *b = mtri_h[i][1], *c = mtri_h[i][2];
        if (a[3] > 1e-6f && b[3] > 1e-6f && c[3] > 1e-6f &&
            a[0] >= -a[3] && a[0] <= a[3] && a[1] >= -a[3] && a[1] <= a[3] &&
            b[0] >= -b[3] && b[0] <= b[3] && b[1] >= -b[3] && b[1] <= b[3] &&
            c[0] >= -c[3] && c[0] <= c[3] && c[1] >= -c[3] && c[1] <= c[3]) {
            const float ia = sh4der_recip_pos_(a[3]);
            const float ib = sh4der_recip_pos_(b[3]);
            const float ic = sh4der_recip_pos_(c[3]);
            const float s0[4] = { (a[0] * ia + 1.0f) * half, (1.0f - a[1] * ia) * half, ia, a[2] * ia };
            const float s1[4] = { (b[0] * ib + 1.0f) * half, (1.0f - b[1] * ib) * half, ib, b[2] * ib };
            const float s2[4] = { (c[0] * ic + 1.0f) * half, (1.0f - c[1] * ic) * half, ic, c[2] * ic };
            sh4der_psm_raster_px_(&rast, s0, s1, s2);
        } else {
            sh4der_psm_raster_tri_h(&rast, a, b, c);
        }
    }
}

typedef struct {
    unsigned items;
    unsigned mean_us, max_us, ns_per_item;
} stage_res_t;

static const char *const st_name[STAGES] = {
    "(a) lit scalar", "(b) lit batch",
    "(c) tri full",   "(d) tri_h clip", "(e) tri noclip"
};
static const char *const st_short[STAGES] = {
    "a:ltS", "b:ltB", "c:trF", "d:trH", "e:trN"
};
static const unsigned st_items[STAGES] = { RECV_N, RECV_N, MOVER_T, MOVER_T, MOVER_T };
static stage_res_t res[STAGES];

static void init_data(void) {
    const float sun[3] = { 0.45f, 0.78f, 0.43f };
    const float box_pts[24] = {
        -20.0f, -1.0f, -20.0f,   20.0f, -1.0f, -20.0f,
        -20.0f,  6.0f, -20.0f,   20.0f,  6.0f, -20.0f,
        -20.0f, -1.0f,  20.0f,   20.0f, -1.0f,  20.0f,
        -20.0f,  6.0f,  20.0f,   20.0f,  6.0f,  20.0f
    };
    unsigned i;

    sh4der_psm_build_uniform(&map_cfg, sun, box_pts, 8u);
    sh4der_psm_raster_begin(&rast, &map_cfg, depth_buf, MAP_SIDE, -30.0f, 30.0f);

    for (i = 0u; i < RECV_N; i++) {
        rpos[i][0] = -16.0f + (float)(i % 64u) * 0.5f;
        rpos[i][1] = 0.0f;
        rpos[i][2] = -16.0f + (float)(i / 64u) * 0.5f;
    }
    /* 320 mover triangles covering ~16 texels each (~0.9m x 0.9m inside the 40m x 40m map) */
    for (i = 0u; i < MOVER_T; i++) {
        const float x0 = -12.0f + (float)(i % 20u) * 1.2f;
        const float z0 = -12.0f + (float)(i / 20u) * 1.5f;
        mtri_w[i][0][0] = x0;        mtri_w[i][0][1] = 1.5f; mtri_w[i][0][2] = z0;
        mtri_w[i][1][0] = x0 + 0.9f; mtri_w[i][1][1] = 1.5f; mtri_w[i][1][2] = z0;
        mtri_w[i][2][0] = x0 + 0.4f; mtri_w[i][2][1] = 2.2f; mtri_w[i][2][2] = z0 + 0.9f;
        sh4der_psm_raster_xform(&rast, mtri_w[i][0], mtri_h[i][0]);
        sh4der_psm_raster_xform(&rast, mtri_w[i][1], mtri_h[i][1]);
        sh4der_psm_raster_xform(&rast, mtri_w[i][2], mtri_h[i][2]);
    }
    /* Pre-populate depth map once so lit compares see real shadow edges */
    run_tri_noclip();
}

static void run_stage(unsigned st) {
    stage_res_t *r = &res[st];
    uint64_t sum_ns = 0u;
    unsigned k;

    memset(r, 0, sizeof *r);
    r->items = st_items[st];
    for (k = 0u; k < WARMUP + RUNS; k++) {
        uint64_t t0, t1;
        t0 = ns_now();
        switch (st) {
            case 0u: run_lit_scalar(); break;
            case 1u: run_lit_batch();  break;
            case 2u: run_tri_full();   break;
            case 3u: run_tri_h();      break;
            default: run_tri_noclip(); break;
        }
        t1 = ns_now();
        sink_acc ^= (st < 2u ? rlit[k % RECV_N] : depth_buf[k & 65535u]);
        if (k >= WARMUP) {
            const uint64_t dns = t1 - t0;
            const unsigned dus = (unsigned)(dns / 1000ull);
            sum_ns += dns;
            if (dus > r->max_us) r->max_us = dus;
        }
        sh4der_fault_stage(&crumbs, st_name[st]);
        sh4der_fault_beat(&crumbs);
    }
    r->mean_us     = (unsigned)((sum_ns / RUNS) / 1000ull);
    r->ns_per_item = (unsigned)(sum_ns / ((uint64_t)RUNS * r->items));
}

static void add_bar(const char *title, const char *unit, float (*pick)(const stage_res_t *)) {
    pg_plot_t *p = pg_plot(title, "stage", unit, 1);
    unsigned s;
    pg_series(p, "mean");
    for (s = 0u; s < STAGES; s++) { pg_cat(p, st_short[s]); pg_point(p, (float)s, pick(&res[s])); }
}
static float pick_us(const stage_res_t *r)  { return (float)r->mean_us; }
static float pick_nsi(const stage_res_t *r) { return (float)r->ns_per_item; }

static void report(uint32_t rev, uint32_t sb) {
    unsigned s;
    pg_nlines = 0; pg_nplots = 0;
    say("ROUTE B COMPARE & RASTER BENCH (sqrb1)");
    say("build %s  lib %s  HOLLY %04lx SB %02lx (%s)",
        SQR_STR(SQR_TAG), SQR_STR(SQR_LIB),
        (unsigned long)rev, (unsigned long)sb, sh4der_pvrx_revision_name(rev, sb));
    say("256x256 map, 4000 recv verts, 320 mover tris (~16 texels/tri)");
    say("");
    say("STAGE            ITEMS  MEAN us  MAX us  ns/it  us/it");
    for (s = 0u; s < STAGES; s++) {
        const stage_res_t *r = &res[s];
        say("%-15s  %4u   %6u  %6u  %5u  %2u.%02u",
            st_name[s], r->items, r->mean_us, r->max_us, r->ns_per_item,
            r->ns_per_item / 1000u, (r->ns_per_item % 1000u) / 10u);
    }
    say("");
    say("a: lit scalar (3 FTRV)  b: lit_n -> shz_dce_shadow_compare_batch");
    say("c: tri full (clip+udiv) d: tri_h (clip)  e: unclipped fast path");
    add_bar("Route B pass time (us)", "us", pick_us);
    add_bar("Route B ns per item", "ns", pick_nsi);
}

static int fault_done;
static void run_all(uint32_t *rev, uint32_t *sb) {
    unsigned s;
    sh4der_pvrx_revision(rev, sb);
    if (!fault_done) { fault_done = 1; sh4der_fault_init(&crumbs); }
    init_data();
    for (s = 0u; s < STAGES; s++) run_stage(s);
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
            pg_draw(page % pages, "ROUTE B BENCH", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        thd_sleep(20);
    }
    return 0;
}
