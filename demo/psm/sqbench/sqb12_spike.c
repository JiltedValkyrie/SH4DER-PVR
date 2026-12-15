/* SH4DER-PVR: 16-bit angles (u16) against the float angle path, at the shapes the town rotates by.
   demo/psm/sqbench/sqb12_spike.c (kernels: sqb12_kernels.h; host check: test/sqb12_test.c)
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM, KallistiOS.

   One autorun, no PVR, then result pages (A/B turn the pages; Start on the last page runs it again).

   The shapes (sqb12_kernels.h): the sin and cos of one angle (SC), a model's matrix from a bearing, a tilt and a position
   (MAT, N = 6, 50, 500 models, 16 floats each into one array), the camera's forward and up vectors from a yaw and a pitch
   (VIEW). Each shape runs the town's float form, the town's form with u16 angles, SH4ZAM's float and u16 calls, and for
   the matrix a held sin and cos; a baseline stage per shape does the loads and stores alone.

   Method: every stage is one noipa function (its operands cannot be folded), blocks of about 2,048 rotations over data
   that changes every pass (a ring of angles read from a moving offset), BLOCKS blocks, the first SKIP not counted. The
   figure is the minimum block's ns a rotation (the mean is kept beside it: a timer tick lands in some blocks). After each
   stage the last pass's output is checked against a double-precision answer from the angles the pass read: the page
   lists the largest difference, SQ_TOL is the pass line (two angle units, plus the console's own sin / cos error).

   Nothing here is kept until its rows are in wiki/hardware/ (one console, one run). */

#include <kos.h>
#include "sh4der_reset.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <sh4zam/shz_sh4zam.h>

#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_suite.h"

#include "sqb12_kernels.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifndef SQ12_TAG
#define SQ12_TAG sqb12
#endif
#ifndef SQ12_LIB
#define SQ12_LIB unknown
#endif
#define SQ12_STR_(x) #x
#define SQ12_STR(x)  SQ12_STR_(x)

#define PG_PREFIX "sqb12"
#define PG_LINES_MAX 160u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

#define RING      1024u     /* angles in the ring; a pass reads n of them from an offset */
#define N_MAX     512u
#define BLOCK_ROT 2048u
#define BLOCKS    300u
#define SKIP      20u
#define SQ_TOL    2.0e-4

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

/* ---- the data ---- */
static float    ang_f[RING]  __attribute__((aligned(32)));
static float    ang2_f[RING] __attribute__((aligned(32)));
static uint16_t ang_u[RING]  __attribute__((aligned(32)));
static uint16_t ang2_u[RING] __attribute__((aligned(32)));
static float    held[RING][4] __attribute__((aligned(32)));     /* sb, cb, st, ct */
static float    pos_x[N_MAX] __attribute__((aligned(32)));
static float    pos_z[N_MAX] __attribute__((aligned(32)));
static float    mat_out[N_MAX][16] __attribute__((aligned(32)));
static float    sc_s[N_MAX] __attribute__((aligned(32)));
static float    sc_c[N_MAX] __attribute__((aligned(32)));
static float    view_out[N_MAX][6] __attribute__((aligned(32)));

/* ---- the stages: one noipa runner each ---- */
typedef void (*run_fn)(unsigned n, unsigned reps);

#define RUN(NAME, BODY) \
static __attribute__((noipa)) void NAME(unsigned n, unsigned reps) { \
    unsigned rep, i; \
    for (rep = 0u; rep < reps; rep++) { \
        const unsigned off = (rep * 37u) & 511u; \
        for (i = 0u; i < n; i++) { BODY } \
    } \
}

/* SC */
RUN(r_sc_f,   sq_sc_f(ang_f[off + i], &sc_s[i], &sc_c[i]);)
RUN(r_sc_wt,  sq_sc_f_town_wrap(ang_f[off + i], &sc_s[i], &sc_c[i]);)
RUN(r_sc_ws,  sq_sc_f_shz_wrap(ang_f[off + i], &sc_s[i], &sc_c[i]);)
RUN(r_sc_u,   sq_sc_u16(ang_u[off + i], &sc_s[i], &sc_c[i]);)
RUN(r_sc_b,   sc_s[i] = ang_f[off + i] + 1.0f; sc_c[i] = ang2_f[off + i] + 1.0f;)

/* MAT */
RUN(r_m_town, sq_mat_town(mat_out[i], ang_f[off + i], ang2_f[off + i], pos_x[i], pos_z[i]);)
RUN(r_m_wrap, sq_mat_town_wrap(mat_out[i], ang_f[off + i], ang2_f[off + i], pos_x[i], pos_z[i]);)
RUN(r_m_tu,   sq_mat_town_u16(mat_out[i], ang_u[off + i], ang2_u[off + i], pos_x[i], pos_z[i]);)
RUN(r_m_yxz,  sq_mat_yxz(mat_out[i], ang_f[off + i], ang2_f[off + i], pos_x[i], pos_z[i]);)
RUN(r_m_yu,   sq_mat_yxz_u16(mat_out[i], ang_u[off + i], ang2_u[off + i], pos_x[i], pos_z[i]);)
RUN(r_m_yx,   sq_mat_yx(mat_out[i], ang_f[off + i], ang2_f[off + i], pos_x[i], pos_z[i]);)
RUN(r_m_yxu,  sq_mat_yx_u16(mat_out[i], ang_u[off + i], ang2_u[off + i], pos_x[i], pos_z[i]);)
RUN(r_m_held, sq_mat_held(mat_out[i], held[off + i][0], held[off + i][1], held[off + i][2], held[off + i][3],
                          pos_x[i], pos_z[i]);)
RUN(r_m_bf,   { float *r = mat_out[i]; r[0] = ang_f[off + i]; r[4] = ang2_f[off + i]; r[12] = pos_x[i]; r[14] = -pos_z[i]; })
RUN(r_m_bu,   { uint32_t *r = (uint32_t *)(void *)mat_out[i]; r[0] = ang_u[off + i]; r[4] = ang2_u[off + i];
                mat_out[i][12] = pos_x[i]; mat_out[i][14] = -pos_z[i]; })

/* VIEW */
RUN(r_v_town, sq_view_town(view_out[i], ang_f[off + i], ang2_f[off + i]);)
RUN(r_v_tu,   sq_view_town_u16(view_out[i], ang_u[off + i], ang2_u[off + i]);)
RUN(r_v_vec,  sq_view_vec3(view_out[i], ang_f[off + i], ang2_f[off + i]);)
RUN(r_v_vu,   sq_view_vec3_u16(view_out[i], ang_u[off + i], ang2_u[off + i]);)
RUN(r_v_bf,   view_out[i][0] = ang_f[off + i]; view_out[i][3] = ang2_f[off + i];)

enum { SH_SC, SH_MAT, SH_VIEW };
typedef struct { const char *name, *tag; unsigned shape; int check; run_fn fn; } stage_t;

static const stage_t st_sc[] = {
    { "sincosf",        "f",   SH_SC, 1, r_sc_f  },
    { "wrap2pi+sincosf","wt",  SH_SC, 1, r_sc_wt },
    { "shz_wrapf+sincosf","ws",SH_SC, 1, r_sc_ws },
    { "sincosu16",      "u16", SH_SC, 1, r_sc_u  },
    { "base (ld/st)",   "base",SH_SC, 0, r_sc_b  },
};
#define N_SC (sizeof st_sc / sizeof st_sc[0])
static const stage_t st_mat[] = {
    { "town float",       "town",  SH_MAT, 1, r_m_town },
    { "town float+wrap",  "wrap",  SH_MAT, 1, r_m_wrap },
    { "town rows u16",    "tu16",  SH_MAT, 1, r_m_tu   },
    { "shz yxz float",    "yxz",   SH_MAT, 1, r_m_yxz  },
    { "shz yxz u16",      "yxzu",  SH_MAT, 1, r_m_yu   },
    { "shz y,x float",    "yx",    SH_MAT, 1, r_m_yx   },
    { "shz y,x u16",      "yxu",   SH_MAT, 1, r_m_yxu  },
    { "held y_xz+x_yz",   "held",  SH_MAT, 1, r_m_held },
    { "base float in",    "bf",    SH_MAT, 0, r_m_bf   },
    { "base u16 in",      "bu",    SH_MAT, 0, r_m_bu   },
};
#define N_MAT (sizeof st_mat / sizeof st_mat[0])
static const stage_t st_view[] = {
    { "town float",       "town",  SH_VIEW, 1, r_v_town },
    { "town u16",         "tu16",  SH_VIEW, 1, r_v_tu   },
    { "shz vec3 yxz",     "vec3",  SH_VIEW, 1, r_v_vec  },
    { "shz vec3 yxz u16", "vec3u", SH_VIEW, 1, r_v_vu   },
    { "base (ld/st)",     "base",  SH_VIEW, 0, r_v_bf   },
};
#define N_VIEW (sizeof st_view / sizeof st_view[0])

static const unsigned mat_n[3] = { 6u, 50u, 500u };

typedef struct { unsigned min_t, mean_t; double err; int ok; } res_t;    /* ns a rotation, in tenths */
static res_t res_sc[N_SC];
static res_t res_mat[3][N_MAT];
static res_t res_view[N_VIEW];

/* ---- the double-precision answer for the pass just run ---- */
static double worst_vec(const float *a, const double *r, unsigned n) {
    double m = 0.0; unsigned i;
    for (i = 0u; i < n; i++) { const double d = fabs((double)a[i] - r[i]); if (d > m) m = d; }
    return m;
}

static double check_stage(const stage_t *s, unsigned n, unsigned reps) {
    const unsigned off = ((reps - 1u) * 37u) & 511u;
    double w = 0.0, d;
    unsigned i;

    for (i = 0u; i < n; i++) {
        const double a = (double)ang_f[off + i], b = (double)ang2_f[off + i];
        if (s->shape == SH_SC) {
            d = fmax(fabs((double)sc_s[i] - sin(a)), fabs((double)sc_c[i] - cos(a)));
        } else if (s->shape == SH_MAT) {
            const double sb = sin(a), cb = cos(a), st = sin(b), ct = cos(b);
            const double r[16] = { cb, 0, sb, 0,  sb * st, ct, -cb * st, 0,  -sb * ct, st, cb * ct, 0,
                                   (double)pos_x[i], 0, -(double)pos_z[i], 1 };
            d = worst_vec(mat_out[i], r, 16u);
        } else {
            const double sy = sin(a), cy = cos(a), sp = sin(b), cp = cos(b);
            const double r[6] = { sy * cp, -sp, -cy * cp, sy * sp, cp, -cy * sp };
            d = worst_vec(view_out[i], r, 6u);
        }
        if (d > w) w = d;
    }
    return w;
}

static void run_stage(const stage_t *s, unsigned n, unsigned reps, res_t *out) {
    uint64_t sum = 0u, min = ~0ull;
    const unsigned rots = n * reps;
    unsigned b;

    sh4der_fault_stage(&crumbs, s->name);
    for (b = 0u; b < BLOCKS; b++) {
        const uint64_t t0 = ns_now();
        s->fn(n, reps);
        const uint64_t t1 = ns_now();
        if (b >= SKIP) {
            sum += t1 - t0;
            if (t1 - t0 < min) min = t1 - t0;
        }
        sh4der_fault_beat(&crumbs);
    }
    out->min_t  = (unsigned)((min * 10ull) / rots);
    out->mean_t = (unsigned)((sum * 10ull) / ((uint64_t)(BLOCKS - SKIP) * rots));
    out->err = s->check ? check_stage(s, n, reps) : 0.0;
    out->ok  = !s->check || out->err <= SQ_TOL;
}

static void build_data(void) {
    unsigned i;
    uint32_t seed = 987654321u;

    for (i = 0u; i < RING; i++) {
        float a, b;
        seed = seed * 1664525u + 1013904223u; a = (float)(seed >> 8) * (SQ_TWO_PI / 16777216.0f);
        seed = seed * 1664525u + 1013904223u; b = (float)(seed >> 8) * (SQ_TWO_PI / 16777216.0f);
        ang_f[i] = a; ang2_f[i] = b;
        ang_u[i]  = (uint16_t)((unsigned)lrintf(a * SQ_U16_PER_RAD) & 0xffffu);
        ang2_u[i] = (uint16_t)((unsigned)lrintf(b * SQ_U16_PER_RAD) & 0xffffu);
        held[i][0] = sinf(a); held[i][1] = cosf(a); held[i][2] = sinf(b); held[i][3] = cosf(b);
    }
    for (i = 0u; i < N_MAX; i++) {
        pos_x[i] = (float)(int)(i % 61u) * 1.5f - 40.0f;
        pos_z[i] = (float)(int)(i % 53u) * 1.5f - 40.0f;
    }
}

static unsigned reps_for(unsigned n) { const unsigned r = BLOCK_ROT / n; return r ? r : 1u; }

static int fault_done;
static void run_all(void) {
    unsigned s, k;

    if (!fault_done) { fault_done = 1; sh4der_fault_init(&crumbs); }
    build_data();
    for (s = 0u; s < N_SC; s++)   run_stage(&st_sc[s], N_MAX, reps_for(N_MAX), &res_sc[s]);
    for (k = 0u; k < 3u; k++)
        for (s = 0u; s < N_MAT; s++) run_stage(&st_mat[s], mat_n[k], reps_for(mat_n[k]), &res_mat[k][s]);
    for (s = 0u; s < N_VIEW; s++) run_stage(&st_view[s], N_MAX, reps_for(N_MAX), &res_view[s]);
}

/* ---- the pages ---- */
#define T10(v) (v) / 10u, (v) % 10u

static void report(void) {
    unsigned s, k, bad = 0u;
    pg_plot_t *p;

    pg_nlines = 0; pg_nplots = 0;
    say("SQB12: 16-BIT ANGLES AGAINST THE FLOAT PATH");
    say("build %s  lib %s  one console, one run", SQ12_STR(SQ12_TAG), SQ12_STR(SQ12_LIB));
    say("blocks %u (first %u not counted) of ~%u rotations", (unsigned)BLOCKS, (unsigned)SKIP, (unsigned)BLOCK_ROT);
    say("C: output of the last pass against double sin/cos");
    say("pass line %.1e (two angle units + the console's sin/cos)", (double)SQ_TOL);
    say("worst entry error: SC, then MAT at n=6 50 500, then VIEW");
    for (s = 0u; s < N_SC; s++)
        if (st_sc[s].check) {
            say("SC   %-18s %8.1e %s", st_sc[s].name, res_sc[s].err, res_sc[s].ok ? "ok" : "FAIL");
            bad += !res_sc[s].ok;
        }
    for (s = 0u; s < N_MAT; s++)
        if (st_mat[s].check) {
            say("MAT  %-16s %8.1e %8.1e %8.1e %s", st_mat[s].name, res_mat[0][s].err, res_mat[1][s].err,
                res_mat[2][s].err, (res_mat[0][s].ok && res_mat[1][s].ok && res_mat[2][s].ok) ? "ok" : "FAIL");
            bad += !(res_mat[0][s].ok && res_mat[1][s].ok && res_mat[2][s].ok);
        }
    for (s = 0u; s < N_VIEW; s++)
        if (st_view[s].check) {
            say("VIEW %-18s %8.1e %s", st_view[s].name, res_view[s].err, res_view[s].ok ? "ok" : "FAIL");
            bad += !res_view[s].ok;
        }
    say("%s: %u stage(s) over the pass line", bad ? "FAIL" : "PASS", bad);
    pg_break();

    say("T: ns a rotation, minimum block (mean in brackets)");
    say("SC (sin and cos of one angle, 512 angles a pass)");
    for (s = 0u; s < N_SC; s++)
        say("  %-18s %4u.%u (%4u.%u)", st_sc[s].name, T10(res_sc[s].min_t), T10(res_sc[s].mean_t));
    say("MAT (a model's matrix)       n=6          n=50         n=500");
    for (s = 0u; s < N_MAT; s++)
        say("  %-16s %4u.%u(%4u.%u) %4u.%u(%4u.%u) %4u.%u(%4u.%u)", st_mat[s].name,
            T10(res_mat[0][s].min_t), T10(res_mat[0][s].mean_t), T10(res_mat[1][s].min_t), T10(res_mat[1][s].mean_t),
            T10(res_mat[2][s].min_t), T10(res_mat[2][s].mean_t));
    say("VIEW (forward and up from yaw, pitch)");
    for (s = 0u; s < N_VIEW; s++)
        say("  %-18s %4u.%u (%4u.%u)", st_view[s].name, T10(res_view[s].min_t), T10(res_view[s].mean_t));
    pg_break();

    say("D: a frame's rotation cost, minimum ns x count (DERIVED)");
    say("                      n=6 us   n=50 us   n=500 us");
    for (s = 0u; s < N_MAT; s++) {
        unsigned us[3];
        for (k = 0u; k < 3u; k++) us[k] = (res_mat[k][s].min_t * mat_n[k]) / 10u;   /* ns */
        say("  %-18s %5u.%02u %6u.%02u %7u.%02u", st_mat[s].name, us[0] / 1000u, (us[0] % 1000u) / 10u,
            us[1] / 1000u, (us[1] % 1000u) / 10u, us[2] / 1000u, (us[2] % 1000u) / 10u);
    }
    say("view per frame (one rotation), ns:");
    for (s = 0u; s < N_VIEW; s++) say("  %-18s %5u.%u", st_view[s].name, T10(res_view[s].min_t));
    say("one console, one run: not kept until its ledger rows exist");

    p = pg_plot("MAT: ns a matrix (minimum block)", "variant", "ns", 1);
    for (k = 0u; k < 3u; k++) {
        char nm[16];
        snprintf(nm, sizeof nm, "n=%u", mat_n[k]);
        pg_series(p, nm);
        for (s = 0u; s < N_MAT; s++) {
            if (k == 0u) pg_cat(p, st_mat[s].tag);
            pg_point(p, (float)s, (float)res_mat[k][s].min_t / 10.0f);
        }
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    unsigned page = 0u, pages, prev = 0u;
    int redraw = 1;

    suite_init();
    sh4der_reset_install();
    vid_set_mode(DM_640x480, PM_RGB565);
    pg_init();
    run_all();
    report();
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        const unsigned now = st ? st->buttons : 0u;
        sh4der_fault_beat(&crumbs);
        pages = pg_pages();
        if ((now & CONT_START) && !(prev & CONT_START) && page % pages == pages - 1u) {
            run_all();
            report();
            page = 0u; redraw = 1;
        } else if (suite_page(now, &page, pages)) {
            redraw = 1;
        }
        if (redraw) {
            pg_draw(page % pages, "SQB12 U16 ANGLES", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        prev = now;
        thd_sleep(16);
    }
    return 0;
}
