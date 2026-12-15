/* SH4DER-PVR: the SH-4 colour step, ground and model vertex colour, timed in isolation.
   demo/psm/sqbench/sqcol_spike.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM & KOSMOS Maths (ksma_colour.h).

   Measures the town's `co` step (about 7,000 vertices a frame: 3,000 ground + 4,000 models) in isolation:
     (a) gnd base     glut_a[gao] + glut_s[glit] (no PREF, no MOVCA) — 3,000 verts
     (b) gnd dce      ksma_colour_ground (SWAR + SHZ_PREFETCH + MOVCA) — 3,000 verts
     (c) mod LUT 0pad mlut_a[64][256] + mlut_s[64][256] 64 KB apart (0 mod 16 KB collision) — 4,000 verts
     (d) mod LUT pad  same 128 KB LUT with 256 B pad + SHZ_PREFETCH + MOVCA — 4,000 verts
     (e) mod dce 512B ksma_colour_models (512 B L1-resident palette + PREF + MOVCA) — 4,000 verts
*/

#include <kos.h>
#include "sh4der_reset.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_colour.h>

#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_suite.h"
#include "sh4der_pvrx.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifndef SQC_TAG
#define SQC_TAG sqcol1
#endif
#ifndef SQC_LIB
#define SQC_LIB unknown
#endif
#define SQC_STR_(x) #x
#define SQC_STR(x)  SQC_STR_(x)

#define PG_PREFIX "sqcol"
#define PG_LINES_MAX 120u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

#define GND_N    3000u
#define MOD_N    4000u
#define PAL_N    32u
#define PAL_MAX  64u
#define STAGES   5u
#define WARMUP   20u
#define RUNS     300u

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

static uint32_t glut_a[256] __attribute__((aligned(32)));
static uint32_t glut_s[256] __attribute__((aligned(32)));
static uint8_t  gao[GND_N]  __attribute__((aligned(32)));
static uint8_t  glit[GND_N] __attribute__((aligned(32)));
static uint32_t gcol[GND_N] __attribute__((aligned(32)));

/* Exact town layout: mlut_a and mlut_s 64 KB apart (0 mod 16 KB!) */
typedef struct {
    uint32_t a[PAL_MAX][256];
    uint32_t s[PAL_MAX][256];
} lut_unpad_t;
typedef struct {
    uint32_t a[PAL_MAX][256];
    uint8_t  pad[256];
    uint32_t s[PAL_MAX][256];
} lut_pad_t;

static lut_unpad_t mlut_0 __attribute__((aligned(32)));
static lut_pad_t   mlut_p __attribute__((aligned(32)));
static ksma_colour_pal_t mpal[PAL_MAX] __attribute__((aligned(32)));

static uint8_t  mkind[MOD_N] __attribute__((aligned(32)));
static uint8_t  mao[MOD_N]   __attribute__((aligned(32)));
static uint8_t  mlit[MOD_N]  __attribute__((aligned(32)));
static uint32_t mcol[MOD_N]  __attribute__((aligned(32)));

/* Dummy 32 KB array to flush the 16 KB OC between runs so DRAM miss cost is real */
static uint32_t oc_flush[8192] __attribute__((aligned(32)));
static volatile uint32_t sink_acc;

static __attribute__((noinline)) void thrash_oc(void) {
    unsigned i;
    uint32_t s = 0u;
    for (i = 0u; i < 8192u; i += 8u) s += oc_flush[i];
    sink_acc ^= s;
}

static __attribute__((noinline)) void run_gnd_base(void) {
    unsigned i;
    for (i = 0u; i < GND_N; i++)
        gcol[i] = ksma_colour_rgb_add(glut_a[gao[i]], glut_s[glit[i]]);
}

static __attribute__((noinline)) void run_gnd_dce(void) {
    ksma_colour_ground(gcol, gao, glit, glut_a, glut_s, GND_N);
}

static __attribute__((noinline)) void run_mod_lut0(void) {
    unsigned i;
    for (i = 0u; i < MOD_N; i++) {
        const unsigned k = mkind[i] < PAL_N ? mkind[i] : 0u;
        mcol[i] = ksma_colour_rgb_add(mlut_0.a[k][mao[i]], mlut_0.s[k][mlit[i]]);
    }
}

static __attribute__((noinline)) void run_mod_lutp(void) {
    unsigned i;
    for (i = 0u; i < MOD_N; i += 8u) {
        unsigned j;
        if (i + 32u < MOD_N) {
            SHZ_PREFETCH(&mkind[i + 32u]);
            SHZ_PREFETCH(&mao[i + 32u]);
            SHZ_PREFETCH(&mlit[i + 32u]);
        }
        shz_dcache_alloc_line(&mcol[i]);
        for (j = 0u; j < 8u; j++) {
            const unsigned idx = i + j;
            const unsigned k = mkind[idx] < PAL_N ? mkind[idx] : 0u;
            mcol[idx] = ksma_colour_rgb_add(mlut_p.a[k][mao[idx]], mlut_p.s[k][mlit[idx]]);
        }
    }
}

static __attribute__((noinline)) void run_mod_dce(void) {
    ksma_colour_models(mcol, mkind, mao, mlit, mpal, PAL_N, MOD_N);
}

typedef struct {
    unsigned verts;
    unsigned mean_us, max_us, ns_per_vtx;
} stage_res_t;

static const char *const st_name[STAGES] = {
    "(a) gnd base", "(b) gnd dce",
    "(c) mod LUT0", "(d) mod LUTp", "(e) mod dce512"
};
static const char *const st_short[STAGES] = {
    "a:gBs", "b:gDC", "c:mL0", "d:mLp", "e:mDC"
};
static const unsigned st_verts[STAGES] = { GND_N, GND_N, MOD_N, MOD_N, MOD_N };
static stage_res_t res[STAGES];

static void init_data(void) {
    const float amb[3] = { 0.30f, 0.34f, 0.40f }, sunc[3] = { 0.92f, 0.85f, 0.70f };
    float pal_f[PAL_MAX][3];
    unsigned i, k;
    uint32_t rng = 0x13579bdfu;

    for (k = 0u; k < PAL_MAX; k++) {
        pal_f[k][0] = 0.2f + (float)((k * 17u) & 31u) * 0.024f;
        pal_f[k][1] = 0.2f + (float)((k * 23u) & 31u) * 0.024f;
        pal_f[k][2] = 0.2f + (float)((k * 29u) & 31u) * 0.024f;
    }
    ksma_colour_pal_build(mpal, pal_f, PAL_MAX, amb, sunc);
    for (i = 0u; i < 256u; i++) {
        glut_a[i] = 0xff000000u | ((i * 76u / 255u) << 16) | ((i * 86u / 255u) << 8) | (i * 102u / 255u);
        glut_s[i] = 0xff000000u | ((i * 234u / 255u) << 16) | ((i * 216u / 255u) << 8) | (i * 178u / 255u);
        for (k = 0u; k < PAL_MAX; k++) {
            const uint32_t va = 0xff000000u | (((uint32_t)mpal[k].ar * i >> 8) << 16) | (((uint32_t)mpal[k].ag * i >> 8) << 8) | ((uint32_t)mpal[k].ab * i >> 8);
            const uint32_t vs = 0xff000000u | (((uint32_t)mpal[k].sr * i >> 8) << 16) | (((uint32_t)mpal[k].sg * i >> 8) << 8) | ((uint32_t)mpal[k].sb * i >> 8);
            mlut_0.a[k][i] = va; mlut_0.s[k][i] = vs;
            mlut_p.a[k][i] = va; mlut_p.s[k][i] = vs;
        }
    }
    for (i = 0u; i < GND_N; i++) {
        rng = rng * 1664525u + 1013904223u;
        gao[i] = (uint8_t)(rng >> 24);
        glit[i] = (uint8_t)((rng >> 16) & 0xffu);
    }
    for (i = 0u; i < MOD_N; i++) {
        rng = rng * 1664525u + 1013904223u;
        /* Realistic runs of 8-16 verts per material + varying AO/sun */
        mkind[i] = (uint8_t)((i >> 3) % PAL_N);
        mao[i]   = (uint8_t)(128u + ((rng >> 25) & 127u));
        mlit[i]  = (uint8_t)(128u + ((rng >> 17) & 127u));
    }
    for (i = 0u; i < 8192u; i++) oc_flush[i] = i;
}

static void run_stage(unsigned st) {
    stage_res_t *r = &res[st];
    uint64_t sum_ns = 0u;
    unsigned k;

    memset(r, 0, sizeof *r);
    r->verts = st_verts[st];
    for (k = 0u; k < WARMUP + RUNS; k++) {
        uint64_t t0, t1;
        thrash_oc();
        t0 = ns_now();
        switch (st) {
            case 0u: run_gnd_base(); break;
            case 1u: run_gnd_dce();  break;
            case 2u: run_mod_lut0(); break;
            case 3u: run_mod_lutp(); break;
            default: run_mod_dce();  break;
        }
        t1 = ns_now();
        sink_acc ^= (st < 2u ? gcol[k % GND_N] : mcol[k % MOD_N]);
        if (k >= WARMUP) {
            const uint64_t dns = t1 - t0;
            const unsigned dus = (unsigned)(dns / 1000ull);
            sum_ns += dns;
            if (dus > r->max_us) r->max_us = dus;
        }
        sh4der_fault_stage(&crumbs, st_name[st]);
        sh4der_fault_beat(&crumbs);
    }
    r->mean_us    = (unsigned)((sum_ns / RUNS) / 1000ull);
    r->ns_per_vtx = (unsigned)(sum_ns / ((uint64_t)RUNS * r->verts));
}

static void add_bar(const char *title, const char *unit, float (*pick)(const stage_res_t *)) {
    pg_plot_t *p = pg_plot(title, "stage", unit, 1);
    unsigned s;
    pg_series(p, "mean");
    for (s = 0u; s < STAGES; s++) { pg_cat(p, st_short[s]); pg_point(p, (float)s, pick(&res[s])); }
}
static float pick_us(const stage_res_t *r)  { return (float)r->mean_us; }
static float pick_nsv(const stage_res_t *r) { return (float)r->ns_per_vtx; }

static void report(uint32_t rev, uint32_t sb) {
    unsigned s;
    pg_nlines = 0; pg_nplots = 0;
    say("SH-4 COLOUR STEP BENCH (ksma_colour.h)");
    say("build %s  lib %s  HOLLY %04lx SB %02lx (%s)",
        SQC_STR(SQC_TAG), SQC_STR(SQC_LIB),
        (unsigned long)rev, (unsigned long)sb, sh4der_pvrx_revision_name(rev, sb));
    say("Cold OC before every pass (%u warmup + %u runs/stage)", (unsigned)WARMUP, (unsigned)RUNS);
    say("");
    say("STAGE            VTX   MEAN us  MAX us  ns/v  cyc/v");
    for (s = 0u; s < STAGES; s++) {
        const stage_res_t *r = &res[s];
        say("%-14s  %4u   %6u  %6u  %4u  %5u",
            st_name[s], r->verts, r->mean_us, r->max_us, r->ns_per_vtx, r->ns_per_vtx / 5u);
    }
    say("");
    say("gnd: 3000v (a) base LUT vs (b) ksma_colour_ground (PREF+MOVCA)");
    say("mod: 4000v (c) 128KB LUT 0pad (d) +256B pad (e) 512B L1 palette");
    add_bar("Colour pass time (us, cold OC)", "us", pick_us);
    add_bar("Colour cost per vertex (ns/v)", "ns/v", pick_nsv);
}

static int fault_done;
static void run_all(uint32_t *rev, uint32_t *sb) {
    unsigned s;
    sh4der_pvrx_revision(rev, sb);
    if (!fault_done) { fault_done = 1; sh4der_fault_init(&crumbs); }
    init_data();
    for (s = 0u; s < STAGES; s++) run_stage(s);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    unsigned page = 0u, pages, prev = 0u;
    uint32_t rev = 0u, sb = 0u;
    int redraw = 1;

    suite_init();
    sh4der_reset_install();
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
            pg_draw(page % pages, "SH-4 COLOUR BENCH", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        thd_sleep(20);
    }
    return 0;
}
