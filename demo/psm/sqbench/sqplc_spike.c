/* SH4DER-PVR: the SH-4 placement and viewcull, timed in isolation: the town's placement step while the camera turns.
   demo/psm/sqbench/sqplc_spike.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM & SH4ZAM-DCE (shz_dce_planes.h, shz_dce_pvr.h).

   Measures the town's placement bottleneck (about 5.2 ms while turning) in isolation:
     (a) vc box (256)      sh4der_viewcull_box over 256 4x4 ground blocks (18 FIPR/box)
     (b) vc planes6 (256)  shz_dce_planes6_spheres over same 256 blocks (XMTRX FTRV + 2 FIPR)
     (c) place SoA (3000)  per-point shz_xmtrx_transform_vec4 + finite + shz_invf_fsrra (SoA gclip/gscr)
     (d) place dce (3000)  shz_dce_pvr_project 2-in-flight FTRV+FSRRA+MOVCA+PREF asm loop
*/

#include <kos.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include <sh4zam_dce/shz_dce_planes.h>
#include <sh4zam_dce/shz_dce_pvr.h>

#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_suite.h"
#include "sh4der_pvrx.h"
#include "sh4der_viewcull.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifndef SQP_TAG
#define SQP_TAG sqplc1
#endif
#ifndef SQP_LIB
#define SQP_LIB unknown
#endif
#define SQP_STR_(x) #x
#define SQP_STR(x)  SQP_STR_(x)

#define PG_PREFIX "sqplc"
#define PG_LINES_MAX 120u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

#define BLOCKS   256u
#define PTS      3000u
#define STAGES   4u
#define WARMUP   20u
#define RUNS     250u

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

static sh4der_viewcull_t vc;
static shz_dce_planes6_t pl6 __attribute__((aligned(32)));
static float blo[BLOCKS][3] __attribute__((aligned(32)));
static float bhi[BLOCKS][3] __attribute__((aligned(32)));
static float bsph[BLOCKS][4] __attribute__((aligned(32)));
static uint8_t vout[BLOCKS] __attribute__((aligned(32)));

/* Ground points: SoA (c) vs 32B PVR-ready AoS (d), placed 4 KB apart mod 16 KB (no OC collision) */
static float gpos[PTS][3]  __attribute__((aligned(32)));
static uint8_t pad1[4096];
static float gclip[PTS][3] __attribute__((aligned(32)));
static uint8_t pad2[4096];
static float gscr[PTS][3]  __attribute__((aligned(32)));

static pvr_vertex_t pv_in[PTS]  __attribute__((aligned(32)));
static uint8_t pad3[4096];
static pvr_vertex_t pv_out[PTS] __attribute__((aligned(32)));

static shz_mat4x4_t cam_m __attribute__((aligned(32)));
static uint32_t oc_flush[8192] __attribute__((aligned(32)));
static volatile uint32_t sink_acc;

static __attribute__((noinline)) void thrash_oc(void) {
    unsigned i;
    uint32_t s = 0u;
    for (i = 0u; i < 8192u; i += 8u) s += oc_flush[i];
    sink_acc ^= s;
}

static __attribute__((noinline)) void run_vc_box(void) {
    unsigned i;
    for (i = 0u; i < BLOCKS; i++) vout[i] = (uint8_t)sh4der_viewcull_box(&vc, blo[i], bhi[i]);
}

static __attribute__((noinline)) void run_vc_pl6(void) {
    shz_dce_planes6_load(&pl6);
    shz_dce_planes6_cull_batch(vout, &pl6, &bsph[0][0], sizeof(bsph[0]), BLOCKS);
}

static __attribute__((noinline)) void run_place_soa(void) {
    unsigned i;
    shz_xmtrx_load_4x4(&cam_m);
    for (i = 0u; i < PTS; i++) {
        const shz_vec4_t c = shz_xmtrx_transform_vec4(shz_vec4_init(gpos[i][0], gpos[i][1], gpos[i][2], 1.0f));
        gclip[i][0] = c.x; gclip[i][1] = c.y; gclip[i][2] = c.w;
        if (c.w > 0.1f) {
            const float inv = shz_invf_fsrra(c.w);
            gscr[i][0] = 320.0f + c.x * inv;
            gscr[i][1] = 240.0f - c.y * inv;
            gscr[i][2] = inv;
        }
    }
}

static __attribute__((noinline)) void run_place_dce(void) {
    shz_xmtrx_load_4x4(&cam_m);
    shz_dce_pvr_project(pv_out, pv_in, PTS);
}

typedef struct {
    unsigned items;
    unsigned mean_us, max_us, ns_per_item;
} stage_res_t;

static const char *const st_name[STAGES] = {
    "(a) vc box 256", "(b) vc pl6 256",
    "(c) plc SoA 3k", "(d) plc dce 3k"
};
static const char *const st_short[STAGES] = {
    "a:vcB", "b:vc6", "c:pSA", "d:pDC"
};
static const unsigned st_items[STAGES] = { BLOCKS, BLOCKS, PTS, PTS };
static stage_res_t res[STAGES];

static void init_data(void) {
    const float m[16] = {
        320.0f, 0.0f,   0.0f, 0.0f,
        0.0f,   240.0f, 0.0f, 0.0f,
        320.0f, 240.0f, 1.0f, 1.0f,
        0.0f,   0.0f,   2.0f, 2.0f
    };
    shz_vec4_t pl[6];
    unsigned i;

    (void)pad1; (void)pad2; (void)pad3;
    memcpy(&cam_m, m, sizeof m);
    sh4der_viewcull_prepare(&vc, m, 0.1f, 80.0f);
    for (i = 0u; i < 6u; i++) {
        pl[i] = shz_vec4_init(vc.pl[i][0], vc.pl[i][1], vc.pl[i][2], vc.pl[i][3]);
    }
    shz_dce_planes6_set(&pl6, pl);

    for (i = 0u; i < BLOCKS; i++) {
        const float x = -30.0f + (float)(i & 15u) * 4.0f;
        const float z = 2.0f + (float)(i >> 4) * 4.0f;
        blo[i][0] = x;        blo[i][1] = -0.5f; blo[i][2] = z;
        bhi[i][0] = x + 4.0f; bhi[i][1] =  0.5f; bhi[i][2] = z + 4.0f;
        bsph[i][0] = x + 2.0f; bsph[i][1] = 0.0f; bsph[i][2] = z + 2.0f; bsph[i][3] = 2.9f;
    }
    for (i = 0u; i < PTS; i++) {
        const float x = -25.0f + (float)(i % 60u) * 0.85f;
        const float z = 2.0f + (float)(i / 60u) * 1.1f;
        gpos[i][0] = x; gpos[i][1] = 0.0f; gpos[i][2] = z;
        pv_in[i].flags = PVR_CMD_VERTEX;
        pv_in[i].x = x; pv_in[i].y = 0.0f; pv_in[i].z = z;
        pv_in[i].u = x * 0.1f; pv_in[i].v = z * 0.1f;
        pv_in[i].argb = 0xff809080u; pv_in[i].oargb = 0u;
    }
    for (i = 0u; i < 8192u; i++) oc_flush[i] = i;
}

static void run_stage(unsigned st) {
    stage_res_t *r = &res[st];
    uint64_t sum_ns = 0u;
    unsigned k;

    memset(r, 0, sizeof *r);
    r->items = st_items[st];
    for (k = 0u; k < WARMUP + RUNS; k++) {
        uint64_t t0, t1;
        thrash_oc();
        t0 = ns_now();
        switch (st) {
            case 0u: run_vc_box();    break;
            case 1u: run_vc_pl6();    break;
            case 2u: run_place_soa(); break;
            default: run_place_dce(); break;
        }
        t1 = ns_now();
        sink_acc ^= (st < 2u ? vout[k & 255u] : (uint32_t)pv_out[k % PTS].argb);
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
    say("SH-4 PLACEMENT & VIEWCULL BENCH (sqplc1)");
    say("build %s  lib %s  HOLLY %04lx SB %02lx (%s)",
        SQP_STR(SQP_TAG), SQP_STR(SQP_LIB),
        (unsigned long)rev, (unsigned long)sb, sh4der_pvrx_revision_name(rev, sb));
    say("Cold OC before every pass (%u warmup + %u runs/stage)", (unsigned)WARMUP, (unsigned)RUNS);
    say("");
    say("STAGE            ITEMS  MEAN us  MAX us  ns/it  cyc/it");
    for (s = 0u; s < STAGES; s++) {
        const stage_res_t *r = &res[s];
        say("%-15s  %4u   %6u  %6u  %5u  %6u",
            st_name[s], r->items, r->mean_us, r->max_us, r->ns_per_item, r->ns_per_item / 5u);
    }
    say("");
    say("a: sh4der_viewcull_box (18 FIPR/box)  b: shz_dce_planes6_spheres");
    say("c: per-point FTRV+FSRRA SoA           d: shz_dce_pvr_project asm");
    add_bar("Placement & viewcull time (us, cold OC)", "us", pick_us);
    add_bar("Cost per item (ns/item)", "ns", pick_nsi);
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
            pg_draw(page % pages, "SH-4 PLACE BENCH", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        thd_sleep(20);
    }
    return 0;
}
