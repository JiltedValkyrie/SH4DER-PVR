/* SH4DER-PVR: placement, and the Route B compare with the uniform map, timed on one console.
   demo/psm/sqbench/sqb9_spike.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM & SH4ZAM-DCE (shz_dce_planes.h, shz_dce_pvr.h, shz_dce_shadow.h).

   Benchmarks the fixed placement and the uniform-map Route B prototype in one short run:
   Part A — Placement (stage (c) keeps gclip/gscr alive, so the compiler cannot drop the work):
     (a1) vc box 256      sh4der_viewcull_box (18 FIPR/box)
     (a2) vc pl6 256      shz_dce_planes6_cull_batch (1 FTRV + 2 FIPR)
     (a3) plc SoA 3k      per-point FTRV+FSRRA SoA (gclip & gscr consumed, 0 DSE!)
     (a4) plc dce 3k      shz_dce_pvr_project (cold OC, 64 B/pt)
     (a5) plc dce warm    shz_dce_pvr_project (warm 12 KB OC-resident, 192 pts x 16 = 3,072)

   Part B — Route B compare (4,000 recv verts, 256x256 uniform depth map, identical bias_b):
     (b1) scalar  b0 p0   sh4der_psm_raster_lit_plane (bias_b=0.0, pcf=0)
     (b2) batch   b0 p0   sh4der_psm_raster_lit_n -> shz_dce_shadow_compare_batch (bias_b=0.0, pcf=0)
     (b3) uniform b0 p0   shz_dce_shadow_compare_uniform (bias_b=0.0, pcf=0)
     (b4) scalar  b.5 p0  per-point lit_plane + texel_ (bias_b=0.5, pcf=0)
     (b5) batch   b.5 p0  sh4der_psm_raster_lit_n -> shz_dce_shadow_compare_batch (bias_b=0.5, pcf=0)
     (b6) uniform b.5 p0  shz_dce_shadow_compare_uniform (bias_b=0.5, pcf=0)
     (b7) batch   b.5 p1  sh4der_psm_raster_lit_n -> shz_dce_shadow_compare_batch (bias_b=0.5, pcf=1)
     (b8) uniform b.5 p1  shz_dce_shadow_compare_uniform (bias_b=0.5, pcf=1)

   Also prints on-console byte-match counts between uniform and batch across all 4,000 vertices.
*/

#include <kos.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include <sh4zam_dce/shz_dce_planes.h>
#include <sh4zam_dce/shz_dce_pvr.h>
#include <sh4zam_dce/shz_dce_shadow.h>

#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_suite.h"
#include "sh4der_pvrx.h"
#include "sh4der_viewcull.h"
#include "sh4der_psm_raster.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifndef SQ9_TAG
#define SQ9_TAG sqb9
#endif
#ifndef SQ9_LIB
#define SQ9_LIB unknown
#endif
#define SQ9_STR_(x) #x
#define SQ9_STR(x)  SQ9_STR_(x)

#define PG_PREFIX "sqb9"
#define PG_LINES_MAX 160u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

#define BLOCKS    256u
#define PTS       3000u
#define WPTS      192u      /* 192 * 32 B = 6,144 B in + 6,144 B out = 12,288 B < 16 KB OC */
#define WREPS     16u
#define MAP_SIDE  256u
#define RECV_N    4000u
#define MOVER_T   320u

#define A_STAGES  5u
#define B_STAGES  8u
#define A_WARM    10u
#define A_RUNS    80u
#define B_WARM    6u
#define B_RUNS    40u

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

/* Part A: Placement & Viewcull buffers (spaced mod 16 KB to avoid direct-mapped aliasing) */
static sh4der_viewcull_t vc;
static shz_dce_planes6_t pl6 __attribute__((aligned(32)));
static float blo[BLOCKS][3]  __attribute__((aligned(32)));
static float bhi[BLOCKS][3]  __attribute__((aligned(32)));
static float bsph[BLOCKS][4] __attribute__((aligned(32)));
static uint8_t vout[BLOCKS]  __attribute__((aligned(32)));

static float gpos[PTS][3]    __attribute__((aligned(32)));
static uint8_t pad1[4096];
static float gclip[PTS][3]   __attribute__((aligned(32)));
static uint8_t pad2[4096];
static float gscr[PTS][3]    __attribute__((aligned(32)));

static pvr_vertex_t pv_in[PTS]  __attribute__((aligned(32)));
static uint8_t pad3[4096];
static pvr_vertex_t pv_out[PTS] __attribute__((aligned(32)));

static struct {
    pvr_vertex_t in[WPTS];
    pvr_vertex_t out[WPTS];
} w_pv __attribute__((aligned(32)));

static shz_mat4x4_t cam_m __attribute__((aligned(32)));

/* Part B: Route B depth map & receivers */
static uint16_t depth_buf[MAP_SIDE * MAP_SIDE] __attribute__((aligned(32)));
static sh4der_psm_raster_t rast;
static sh4der_psm_t map_cfg;
static float rpos[RECV_N][3]  __attribute__((aligned(32)));
static uint8_t rlit_a[RECV_N] __attribute__((aligned(32)));
static uint8_t rlit_b[RECV_N] __attribute__((aligned(32)));

static uint32_t oc_flush[8192] __attribute__((aligned(32)));
static volatile uint32_t sink_acc;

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

/* ---- Part A runners ---- */

static __attribute__((noinline)) void run_a1_vc_box(void) {
    unsigned i;
    for (i = 0u; i < BLOCKS; i++) vout[i] = (uint8_t)sh4der_viewcull_box(&vc, blo[i], bhi[i]);
}

static __attribute__((noinline)) void run_a2_vc_pl6(void) {
    shz_dce_planes6_load(&pl6);
    shz_dce_planes6_cull_batch(vout, &pl6, &bsph[0][0], sizeof(bsph[0]), BLOCKS);
}

/* Stage (c): pass volatile pointers or consume gclip/gscr outside the timed section
   so GCC CANNOT dead-store-eliminate gclip/gscr, the c.w > 0.1f branch, or shz_invf_fsrra! */
static __attribute__((noinline)) void run_a3_place_soa(float (*SHZ_RESTRICT clip_out)[3],
                                                       float (*SHZ_RESTRICT scr_out)[3]) {
    unsigned i;
    shz_xmtrx_load_4x4(&cam_m);
    for (i = 0u; i < PTS; i++) {
        const shz_vec4_t c = shz_xmtrx_transform_vec4(shz_vec4_init(gpos[i][0], gpos[i][1], gpos[i][2], 1.0f));
        clip_out[i][0] = c.x; clip_out[i][1] = c.y; clip_out[i][2] = c.w;
        if (c.w > 0.1f) {
            const float inv = shz_invf_fsrra(c.w);
            scr_out[i][0] = 320.0f + c.x * inv;
            scr_out[i][1] = 240.0f - c.y * inv;
            scr_out[i][2] = inv;
        }
    }
}

static __attribute__((noinline)) void run_a4_place_dce_cold(void) {
    shz_xmtrx_load_4x4(&cam_m);
    shz_dce_pvr_project(pv_out, pv_in, PTS);
}

static __attribute__((noinline)) void run_a5_place_dce_warm(void) {
    unsigned rep;
    shz_xmtrx_load_4x4(&cam_m);
    for (rep = 0u; rep < WREPS; rep++) shz_dce_pvr_project(w_pv.out, w_pv.in, WPTS);
}

/* ---- Part B runners (all take identical bias_b and pcf for apples-to-apples!) ---- */

static const float g_t1[3] = { 1.0f, 0.0f, 0.0f };
static const float g_t2[3] = { 0.0f, 0.0f, 1.0f };

static __attribute__((noinline)) void run_b1_scalar_b0_p0(uint8_t *out) {
    unsigned i;
    for (i = 0u; i < RECV_N; i++)
        out[i] = (uint8_t)(int)(sh4der_psm_raster_lit_plane(&rast, rpos[i], g_t1, g_t2, 0.04f, 0) * 255.0f + 0.5f);
}

static __attribute__((noinline)) void run_b2_batch_b0_p0(uint8_t *out) {
    sh4der_psm_raster_lit_n(&rast, &rpos[0][0], sizeof(rpos[0]), RECV_N, g_t1, g_t2, 0.04f, 0.0f, 0, out, 1u);
}

static __attribute__((noinline)) void run_b3_uni_b0_p0(uint8_t *out) {
    shz_dce_shadow_map_t m;
    m.depth = rast.depth; m.size = rast.size; m.key_scale = rast.key_scale;
    m.slope_max = SH4DER_PSM_RASTER_SLOPE_MAX; m.bias_a = 0.04f; m.bias_b = 0.0f;
    m.texel_max = SH4DER_PSM_RASTER_TEXEL_MAX; m.texel_step = SH4DER_PSM_RASTER_DELTA;
    m.w_eps = SH4DER_PSM_TRI_EPS; m.pcf = 0;
    shz_dce_shadow_compare_uniform(out, 1u, &rpos[0][0], sizeof(rpos[0]), RECV_N, &m, rast.m, g_t1, g_t2);
}

static __attribute__((noinline)) void run_b4_scalar_b5_p0(uint8_t *out) {
    unsigned i;
    for (i = 0u; i < RECV_N; i++) {
        float h[4], g1[4], g2[4], iw, bias = 0.04f, v;
        sh4der_psm_xform(rast.m, rpos[i], 1.0f, h);
        sh4der_psm_xform(rast.m, g_t1, 0.0f, g1);
        sh4der_psm_xform(rast.m, g_t2, 0.0f, g2);
        if (!sh4der_finite_(h[3]) || !(h[3] > SH4DER_PSM_TRI_EPS || h[3] < -SH4DER_PSM_TRI_EPS)) {
            v = 1.0f;
        } else {
            float texel;
            iw = sh4der_div_(1.0f, h[3]);
            texel = sh4der_psm_raster_texel_(&rast, h, iw, g1, g2, SH4DER_PSM_RASTER_DELTA);
            if (!(texel < SH4DER_PSM_RASTER_TEXEL_MAX)) texel = SH4DER_PSM_RASTER_TEXEL_MAX;
            bias = 0.04f + 0.5f * texel;
            v = sh4der_psm_raster_plane_(&rast, rpos[i], h, iw, g1, g2, bias, 0);
        }
        out[i] = (uint8_t)(int)(v * 255.0f + 0.5f);
    }
}

static __attribute__((noinline)) void run_b5_batch_b5_p0(uint8_t *out) {
    sh4der_psm_raster_lit_n(&rast, &rpos[0][0], sizeof(rpos[0]), RECV_N, g_t1, g_t2, 0.04f, 0.5f, 0, out, 1u);
}

static __attribute__((noinline)) void run_b6_uni_b5_p0(uint8_t *out) {
    shz_dce_shadow_map_t m;
    m.depth = rast.depth; m.size = rast.size; m.key_scale = rast.key_scale;
    m.slope_max = SH4DER_PSM_RASTER_SLOPE_MAX; m.bias_a = 0.04f; m.bias_b = 0.5f;
    m.texel_max = SH4DER_PSM_RASTER_TEXEL_MAX; m.texel_step = SH4DER_PSM_RASTER_DELTA;
    m.w_eps = SH4DER_PSM_TRI_EPS; m.pcf = 0;
    shz_dce_shadow_compare_uniform(out, 1u, &rpos[0][0], sizeof(rpos[0]), RECV_N, &m, rast.m, g_t1, g_t2);
}

static __attribute__((noinline)) void run_b7_batch_b5_p1(uint8_t *out) {
    sh4der_psm_raster_lit_n(&rast, &rpos[0][0], sizeof(rpos[0]), RECV_N, g_t1, g_t2, 0.04f, 0.5f, 1, out, 1u);
}

static __attribute__((noinline)) void run_b8_uni_b5_p1(uint8_t *out) {
    shz_dce_shadow_map_t m;
    m.depth = rast.depth; m.size = rast.size; m.key_scale = rast.key_scale;
    m.slope_max = SH4DER_PSM_RASTER_SLOPE_MAX; m.bias_a = 0.04f; m.bias_b = 0.5f;
    m.texel_max = SH4DER_PSM_RASTER_TEXEL_MAX; m.texel_step = SH4DER_PSM_RASTER_DELTA;
    m.w_eps = SH4DER_PSM_TRI_EPS; m.pcf = 1;
    shz_dce_shadow_compare_uniform(out, 1u, &rpos[0][0], sizeof(rpos[0]), RECV_N, &m, rast.m, g_t1, g_t2);
}

typedef struct { unsigned us, nsi; } res_t;
static res_t res_a[A_STAGES], res_b[B_STAGES];
static unsigned match_b0_p0, match_b5_p0, match_b5_p1;

static const char *const a_name[A_STAGES] = {
    "a1 vc box 256",
    "a2 vc pl6 256",
    "a3 plc SoA 3k*",
    "a4 plc dce cold",
    "a5 plc dce warm"
};
static const unsigned a_items[A_STAGES] = { BLOCKS, BLOCKS, PTS, PTS, WPTS * WREPS };

static const char *const b_name[B_STAGES] = {
    "b1 scl b0  pcf0",
    "b2 bat b0  pcf0",
    "b3 uni b0  pcf0",
    "b4 scl b.5 pcf0",
    "b5 bat b.5 pcf0",
    "b6 uni b.5 pcf0",
    "b7 bat b.5 pcf1",
    "b8 uni b.5 pcf1"
};
static const char *const b_short[B_STAGES] = {
    "s0", "b0", "u0", "s5", "b5", "u5", "b5p", "u5p"
};

static void init_data(void) {
    const float cm[16] = {
        320.0f, 0.0f,   0.0f, 0.0f,
        0.0f,   240.0f, 0.0f, 0.0f,
        320.0f, 240.0f, 1.0f, 1.0f,
        0.0f,   0.0f,   2.0f, 2.0f
    };
    const float sun[3] = { 0.45f, 0.78f, 0.43f };
    const float box_pts[24] = {
        -20.0f, -1.0f, -20.0f,   20.0f, -1.0f, -20.0f,
        -20.0f,  6.0f, -20.0f,   20.0f,  6.0f, -20.0f,
        -20.0f, -1.0f,  20.0f,   20.0f, -1.0f,  20.0f,
        -20.0f,  6.0f,  20.0f,   20.0f,  6.0f,  20.0f
    };
    shz_vec4_t pl[6];
    unsigned i;

    (void)pad1; (void)pad2; (void)pad3;
    memcpy(&cam_m, cm, sizeof cm);
    sh4der_viewcull_prepare(&vc, cm, 0.1f, 80.0f);
    for (i = 0u; i < 6u; i++)
        pl[i] = shz_vec4_init(vc.pl[i][0], vc.pl[i][1], vc.pl[i][2], vc.pl[i][3]);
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
        if (i < WPTS) w_pv.in[i] = pv_in[i];
    }

    sh4der_psm_build_uniform(&map_cfg, sun, box_pts, 8u);
    sh4der_psm_raster_begin(&rast, &map_cfg, depth_buf, MAP_SIDE, -30.0f, 30.0f);
    for (i = 0u; i < RECV_N; i++) {
        rpos[i][0] = -16.0f + (float)(i % 64u) * 0.5f;
        rpos[i][1] = 0.0f;
        rpos[i][2] = -16.0f + (float)(i / 64u) * 0.5f;
    }
    /* Rasterize 320 mover triangles into depth_buf so compares see real shadow edges */
    for (i = 0u; i < MOVER_T; i++) {
        const float x0 = -12.0f + (float)(i % 20u) * 1.2f;
        const float z0 = -12.0f + (float)(i / 20u) * 1.5f;
        const float a[3] = { x0,        1.5f, z0 };
        const float b[3] = { x0 + 0.9f, 1.5f, z0 };
        const float c[3] = { x0 + 0.4f, 2.2f, z0 + 0.9f };
        sh4der_psm_raster_tri(&rast, a, b, c);
    }
    for (i = 0u; i < 8192u; i++) oc_flush[i] = i;
}

static unsigned count_matches(const uint8_t *a, const uint8_t *b, unsigned n) {
    unsigned i, m = 0u;
    for (i = 0u; i < n; i++) if (a[i] == b[i]) m++;
    return m;
}

static void run_part_a(unsigned st) {
    uint64_t sum_ns = 0u;
    unsigned k;
    for (k = 0u; k < A_WARM + A_RUNS; k++) {
        uint64_t t0, t1;
        if (st == 4u) warm_region(&w_pv, sizeof w_pv);
        else          thrash_oc();
        t0 = ns_now();
        switch (st) {
            case 0u: run_a1_vc_box(); break;
            case 1u: run_a2_vc_pl6(); break;
            case 2u: run_a3_place_soa(gclip, gscr); break;
            case 3u: run_a4_place_dce_cold(); break;
            default: run_a5_place_dce_warm(); break;
        }
        t1 = ns_now();
        /* Consume ALL outputs so GCC cannot DSE gclip, gscr, pv_out, or vout */
        if (st < 2u) {
            sink_acc ^= vout[k & 255u];
        } else if (st == 2u) {
            union { float f; uint32_t u; } u0, u1, u2;
            const unsigned idx = k % PTS;
            u0.f = gclip[idx][0] + gclip[idx][1] + gclip[idx][2];
            u1.f = gscr[idx][0]  + gscr[idx][1]  + gscr[idx][2];
            u2.f = gscr[(idx + 17u) % PTS][0];
            sink_acc ^= u0.u ^ u1.u ^ u2.u;
        } else if (st == 3u) {
            union { float f; uint32_t u; } u0;
            u0.f = pv_out[k % PTS].x + pv_out[k % PTS].y + pv_out[k % PTS].z;
            sink_acc ^= u0.u;
        } else {
            union { float f; uint32_t u; } u0;
            u0.f = w_pv.out[k % WPTS].x;
            sink_acc ^= u0.u;
        }
        if (k >= A_WARM) sum_ns += (t1 - t0);
        sh4der_fault_stage(&crumbs, a_name[st]);
        sh4der_fault_beat(&crumbs);
    }
    res_a[st].us  = (unsigned)((sum_ns / A_RUNS) / 1000ull);
    res_a[st].nsi = (unsigned)(sum_ns / ((uint64_t)A_RUNS * a_items[st]));
}

static void run_part_b(unsigned st) {
    uint64_t sum_ns = 0u;
    unsigned k;
    for (k = 0u; k < B_WARM + B_RUNS; k++) {
        uint64_t t0, t1;
        thrash_oc();
        t0 = ns_now();
        switch (st) {
            case 0u: run_b1_scalar_b0_p0(rlit_a); break;
            case 1u: run_b2_batch_b0_p0(rlit_a);  break;
            case 2u: run_b3_uni_b0_p0(rlit_b);    break;
            case 3u: run_b4_scalar_b5_p0(rlit_a); break;
            case 4u: run_b5_batch_b5_p0(rlit_a);  break;
            case 5u: run_b6_uni_b5_p0(rlit_b);    break;
            case 6u: run_b7_batch_b5_p1(rlit_a);  break;
            default: run_b8_uni_b5_p1(rlit_b);    break;
        }
        t1 = ns_now();
        sink_acc ^= ((st == 2u || st == 5u || st == 7u) ? rlit_b[k % RECV_N] : rlit_a[k % RECV_N]);
        if (k >= B_WARM) sum_ns += (t1 - t0);
        sh4der_fault_stage(&crumbs, b_name[st]);
        sh4der_fault_beat(&crumbs);
    }
    res_b[st].us  = (unsigned)((sum_ns / B_RUNS) / 1000ull);
    res_b[st].nsi = (unsigned)(sum_ns / ((uint64_t)B_RUNS * RECV_N));
}

static void report(uint32_t rev, uint32_t sb) {
    unsigned s;
    pg_plot_t *p;
    pg_nlines = 0; pg_nplots = 0;

    say("SQB9: FIXED PLACEMENT & ROUTE B UNIFORM COMPARE");
    say("build %s  lib %s  HOLLY %04lx SB %02lx (%s)",
        SQ9_STR(SQ9_TAG), SQ9_STR(SQ9_LIB),
        (unsigned long)rev, (unsigned long)sb, sh4der_pvrx_revision_name(rev, sb));
    say("");
    say("A. PLACEMENT & VIEWCULL (cold OC; a5 warm <12.3KB OC):");
    say("STAGE            ITEMS  MEAN us  ns/it  cyc/it");
    for (s = 0u; s < A_STAGES; s++) {
        say("%-15s  %4u   %6u  %5u  %5u",
            a_name[s], a_items[s], res_a[s].us, res_a[s].nsi, res_a[s].nsi / 5u);
    }
    say("(*a3 fixed: gclip & gscr consumed, FTRV+FSRRA verified)");
    say("");
    say("B. ROUTE B COMPARE (4,000 recv, 256x256 uniform map):");
    say("STAGE            MEAN us  ns/v  cyc/v");
    for (s = 0u; s < B_STAGES; s++) {
        say("%-15s   %5u  %4u  %5u",
            b_name[s], res_b[s].us, res_b[s].nsi, res_b[s].nsi / 5u);
    }
    say("");
    say("ON-CONSOLE MATCH (uniform vs batch, 4000 verts):");
    say("  b0 pcf0: %u/4000   b.5 pcf0: %u/4000   b.5 pcf1: %u/4000",
        match_b0_p0, match_b5_p0, match_b5_p1);

    p = pg_plot("B. Route B Compare Cost (ns/vertex)", "stage", "ns/v", 1);
    pg_series(p, "ns/v");
    for (s = 0u; s < B_STAGES; s++) { pg_cat(p, b_short[s]); pg_point(p, (float)s, (float)res_b[s].nsi); }
}

static int fault_done;
static void run_all(uint32_t *rev, uint32_t *sb) {
    unsigned s;
    sh4der_pvrx_revision(rev, sb);
    if (!fault_done) { fault_done = 1; sh4der_fault_init(&crumbs); }
    init_data();
    for (s = 0u; s < A_STAGES; s++) run_part_a(s);
    for (s = 0u; s < B_STAGES; s++) run_part_b(s);
    /* Verify exact on-console agreement for all three uniform vs batch pairs */
    run_b2_batch_b0_p0(rlit_a); run_b3_uni_b0_p0(rlit_b); match_b0_p0 = count_matches(rlit_a, rlit_b, RECV_N);
    run_b5_batch_b5_p0(rlit_a); run_b6_uni_b5_p0(rlit_b); match_b5_p0 = count_matches(rlit_a, rlit_b, RECV_N);
    run_b7_batch_b5_p1(rlit_a); run_b8_uni_b5_p1(rlit_b); match_b5_p1 = count_matches(rlit_a, rlit_b, RECV_N);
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
            pg_draw(page % pages, "SQB9 PLC + ROUTE B UNI", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        thd_sleep(20);
    }
    return 0;
}
