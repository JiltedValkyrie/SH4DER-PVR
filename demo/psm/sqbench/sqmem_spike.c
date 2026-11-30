/* SH4DER-PVR: shz_dce_sqsend against SH4ZAM's shz_sq_memcpy32 and its xmtrx form, on 11,000 vertices a frame.
   demo/psm/sqbench/sqmem_spike.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM & SH4ZAM-DCE (shz_dce_sqsend.h).

   Same 11,000 vertices/frame (6,000 ground + 5,000 model strips) and same idle-PVR wait (sh4der_pvrx_wait_idle) as the
   other store-queue runs, so the uncontended bus floors agree directly.
   Short autorun: 15 warm-up + 120 counted frames per stage (about 15 s total).

   Six stages:
     (1) KOS pvr_dr          pvr_dr_target/commit (AoS + SHZ_PREFETCH + peeled EOL)
     (2) shz_dce reg-C       shz_dce_sqsend_ground_aos / _model_aos (32B/16B AoS)
     (3) shz_dce FMOV.D      shz_dce_sqsend_ground / _model (default FSCHG FMOV.D asm)
     (4) shz_sq_memcpy32     pre-ordered strip buffers copied via shz_sq_memcpy32
     (5) shz_sq_memcpy32_xm  pre-ordered strip buffers via shz_sq_memcpy32_xmtrx (CLOBBERS XMTRX!)
     (6) pvr_prim floor      pre-ordered strip buffers via KOS pvr_prim (sq_fast_cpy, the bus floor)

   Reports BOTH:
     - Send only (data already laid out)
     - Layout + Send (adds measured strip-order gather cost for stages 4-6; 0 for stages 1-3, which gather strips
       on the fly as they submit).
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

#ifndef SQM_TAG
#define SQM_TAG sqb6
#endif
#ifndef SQM_LIB
#define SQM_LIB unknown
#endif
#define SQM_STR_(x) #x
#define SQM_STR(x)  SQM_STR_(x)

#define PG_PREFIX "sqmem"
#define PG_LINES_MAX 120u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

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

#define STAGES    6u
#define FRAMES    135u
#define SKIP      15u
#define COUNTED   (FRAMES - SKIP)
#define TEX_SIDE  64u

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

static float    g_scr[G_VERTS * 3u] __attribute__((aligned(32)));
static float    g_uv[G_VERTS * 2u]  __attribute__((aligned(32)));
static uint32_t g_col[G_VERTS]      __attribute__((aligned(32)));
static float    m_scr[M_VERTS * 3u] __attribute__((aligned(32)));
static uint32_t m_col[M_VERTS]      __attribute__((aligned(32)));
static uint16_t m_idx[M_STRIPS * M_SLEN] __attribute__((aligned(32)));

static shz_dce_sqsend_gvtx_t g_aos[G_VERTS] __attribute__((aligned(32)));
static shz_dce_sqsend_mvtx_t m_aos[M_VERTS] __attribute__((aligned(32)));
static shz_dce_sqsend_rec_t  g_rec[G_VERTS] __attribute__((aligned(32)));
static shz_dce_sqsend_rec_t  m_rec[M_VERTS] __attribute__((aligned(32)));

static pvr_vertex_t pre_g[G_OUT] __attribute__((aligned(32)));
static pvr_vertex_t pre_m[M_OUT] __attribute__((aligned(32)));

static uint16_t tex_src[TEX_SIDE * TEX_SIDE] __attribute__((aligned(32)));
static pvr_ptr_t tex_vram;
static pvr_poly_hdr_t hdr_ground, hdr_model;

typedef struct {
    unsigned send_mean_us, ns_per_vtx;
    unsigned tot_mean_us, tot_ns_per_vtx;
    unsigned frame_mean_us, rnd_mean_us;
} stage_res_t;

static const char *const st_name[STAGES] = {
    "1 KOS pvr_dr",
    "2 dce reg-C",
    "3 dce FMOV.D",
    "4 shz_sq_cpy",
    "5 shz_sq_xmt*",
    "6 pvr_prim"
};
static const char *const st_short[STAGES] = {
    "1:dr", "2:rC", "3:fD", "4:sq", "5:xm", "6:pr"
};
static stage_res_t res[STAGES];
static unsigned layout_mean_us;

/* Measure cost of laying out strip-ordered pre_g[6000] + pre_m[5000] from g_rec/m_rec + m_idx
   using MOVCA + PREF (what memcpy32 / _xmtrx / pvr_prim require before sending). */
static __attribute__((noinline)) void build_strip_order(void) {
    unsigned r, c, s, i, out_g = 0u, out_m = 0u;
    for (r = 0u; r < G_STRIPS; r++) {
        const shz_dce_sqsend_rec_t *r0 = &g_rec[r * G_COLS];
        const shz_dce_sqsend_rec_t *r1 = &g_rec[(r + 1u) * G_COLS];
        for (c = 0u; c < G_COLS; c++) {
            pvr_vertex_t *a = &pre_g[out_g++];
            pvr_vertex_t *b = &pre_g[out_g++];
            if (c + 2u < G_COLS) { SHZ_PREFETCH(&r0[c + 2u]); SHZ_PREFETCH(&r1[c + 2u]); }
            shz_dcache_alloc_line(a);
            memcpy(a, &r0[c], 32u);
            a->flags = PVR_CMD_VERTEX;
            shz_dcache_alloc_line(b);
            memcpy(b, &r1[c], 32u);
            b->flags = (c + 1u == G_COLS) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        }
    }
    for (s = 0u; s < M_STRIPS; s++) {
        const uint16_t *idx = &m_idx[s * M_SLEN];
        for (i = 0u; i < M_SLEN; i++) {
            pvr_vertex_t *o = &pre_m[out_m++];
            if (i + 2u < M_SLEN) SHZ_PREFETCH(&m_rec[idx[i + 2u]]);
            shz_dcache_alloc_line(o);
            memcpy(o, &m_rec[idx[i]], 32u);
            o->flags = (i + 1u == M_SLEN) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        }
    }
}

/* Stage 1: KOS pvr_dr (AoS + PREF + peeled EOL) */
static __attribute__((noinline)) void send_s1_dr(void) {
    unsigned r, c, s, i;
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    for (r = 0u; r < G_STRIPS; r++) {
        const shz_dce_sqsend_gvtx_t *r0 = &g_aos[r * G_COLS], *r1 = &g_aos[(r + 1u) * G_COLS];
        SHZ_PREFETCH(&r0[0]); SHZ_PREFETCH(&r1[0]);
        for (c = 0u; c + 1u < G_COLS; c++) {
            pvr_vertex_t *o;
            if (c + 2u < G_COLS) { SHZ_PREFETCH(&r0[c + 2u]); SHZ_PREFETCH(&r1[c + 2u]); }
            o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX; o->x = r0[c].x; o->y = r0[c].y; o->z = r0[c].iw;
            o->u = r0[c].u; o->v = r0[c].v; o->argb = r0[c].argb; o->oargb = 0u;
            pvr_dr_commit(o);
            o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX; o->x = r1[c].x; o->y = r1[c].y; o->z = r1[c].iw;
            o->u = r1[c].u; o->v = r1[c].v; o->argb = r1[c].argb; o->oargb = 0u;
            pvr_dr_commit(o);
        }
        {
            const unsigned lc = G_COLS - 1u;
            pvr_vertex_t *o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX; o->x = r0[lc].x; o->y = r0[lc].y; o->z = r0[lc].iw;
            o->u = r0[lc].u; o->v = r0[lc].v; o->argb = r0[lc].argb; o->oargb = 0u;
            pvr_dr_commit(o);
            o = pvr_dr_target();
            o->flags = PVR_CMD_VERTEX_EOL; o->x = r1[lc].x; o->y = r1[lc].y; o->z = r1[lc].iw;
            o->u = r1[lc].u; o->v = r1[lc].v; o->argb = r1[lc].argb; o->oargb = 0u;
            pvr_dr_commit(o);
        }
    }
    pvr_prim(&hdr_model, sizeof hdr_model);
    for (s = 0u; s < M_STRIPS; s++) {
        const uint16_t *idx = &m_idx[s * M_SLEN];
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

/* Stage 2: shz_dce_sqsend reg-C */
static __attribute__((noinline)) void send_s2_regc(void) {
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

/* Stage 3: shz_dce_sqsend FMOV.D (default) */
static __attribute__((noinline)) void send_s3_fmovd(void) {
    unsigned r, s;
    uint32_t sq;
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    sq = shz_dce_sqsend_begin();
    for (r = 0u; r < G_STRIPS; r++)
        sq = shz_dce_sqsend_ground(sq, &g_rec[r * G_COLS], &g_rec[(r + 1u) * G_COLS], G_COLS);
    shz_dce_sqsend_end(sq);
    pvr_prim(&hdr_model, sizeof hdr_model);
    sq = shz_dce_sqsend_begin();
    for (s = 0u; s < M_STRIPS; s++)
        sq = shz_dce_sqsend_model(sq, m_rec, &m_idx[s * M_SLEN], M_SLEN);
    shz_dce_sqsend_end(sq);
}

/* Stage 4: SH4ZAM shz_sq_memcpy32 (pre-ordered strip buffers) */
static __attribute__((noinline)) void send_s4_shzsq(void) {
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    shz_sq_memcpy32((void *)0xe0000000u, pre_g, sizeof pre_g);
    pvr_prim(&hdr_model, sizeof hdr_model);
    shz_sq_memcpy32((void *)0xe0000000u, pre_m, sizeof pre_m);
}

/* Stage 5: SH4ZAM shz_sq_memcpy32_xmtrx (pre-ordered strip buffers; CLOBBERS XMTRX!) */
static __attribute__((noinline)) void send_s5_shzxm(void) {
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    shz_sq_memcpy32_xmtrx((void *)0xe0000000u, pre_g, sizeof pre_g);
    pvr_prim(&hdr_model, sizeof hdr_model);
    shz_sq_memcpy32_xmtrx((void *)0xe0000000u, pre_m, sizeof pre_m);
}

/* Stage 6: KOS pvr_prim (sq_fast_cpy, the bus floor) */
static __attribute__((noinline)) void send_s6_prim(void) {
    pvr_prim(&hdr_ground, sizeof hdr_ground);
    pvr_prim(pre_g, sizeof pre_g);
    pvr_prim(&hdr_model, sizeof hdr_model);
    pvr_prim(pre_m, sizeof pre_m);
}

static __attribute__((noinline)) void build_scene(void) {
    unsigned r, c, s, i;
    uint64_t t0, t1;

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
    shz_dce_sqsend_pack_ground_rec(g_rec, g_scr, g_uv, g_col, G_VERTS);
    shz_dce_sqsend_pack_model_rec(m_rec, m_scr, m_col, M_VERTS);

    /* Measure strip-order gather/layout cost over 40 passes */
    build_strip_order();
    t0 = ns_now();
    for (i = 0u; i < 40u; i++) build_strip_order();
    t1 = ns_now();
    layout_mean_us = (unsigned)((t1 - t0) / 40000ull);
}

static __attribute__((noinline)) void run_stage(unsigned st) {
    stage_res_t *r = &res[st];
    uint64_t prev = 0u, send_ns = 0u, fr_us = 0u, rnd_ns = 0u;
    unsigned f, stat_n = 0u;

    memset(r, 0, sizeof *r);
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
            case 0u: send_s1_dr();    break;
            case 1u: send_s2_regc();  break;
            case 2u: send_s3_fmovd(); break;
            case 3u: send_s4_shzsq(); break;
            case 4u: send_s5_shzxm(); break;
            default: send_s6_prim();  break;
        }
        t1 = ns_now();
        pvr_list_finish();
        sh4der_pvrx_scene_finish();

        if (f >= SKIP) {
            send_ns += (t1 - t0);
            if ((f % 10u) == 0u) {
                pvr_stats_t ps;
                if (pvr_get_stats(&ps) == 0) { rnd_ns += ps.rnd_last_time; stat_n++; }
            }
        }
        sh4der_fault_stage(&crumbs, st_name[st]);
        sh4der_fault_beat(&crumbs);
    }
    sh4der_pvrx_wait_idle();
    r->send_mean_us   = (unsigned)((send_ns / COUNTED) / 1000ull);
    r->ns_per_vtx     = (unsigned)(send_ns / ((uint64_t)COUNTED * VERTS_PER_FRAME));
    r->tot_mean_us    = r->send_mean_us + (st >= 3u ? layout_mean_us : 0u);
    r->tot_ns_per_vtx = (unsigned)(((uint64_t)r->tot_mean_us * 1000ull) / VERTS_PER_FRAME);
    r->frame_mean_us  = (unsigned)(fr_us / COUNTED);
    r->rnd_mean_us    = stat_n ? (unsigned)((rnd_ns / stat_n) / 1000ull) : 0u;
}

static void add_bar(const char *title, const char *unit, float (*pick)(const stage_res_t *)) {
    pg_plot_t *p = pg_plot(title, "stage", unit, 1);
    unsigned s;
    pg_series(p, "mean");
    for (s = 0u; s < STAGES; s++) { pg_cat(p, st_short[s]); pg_point(p, (float)s, pick(&res[s])); }
}
static float pick_send_ns(const stage_res_t *r) { return (float)r->ns_per_vtx; }
static float pick_tot_ns(const stage_res_t *r)  { return (float)r->tot_ns_per_vtx; }

static void report(uint32_t rev, uint32_t sb) {
    unsigned s;
    pg_nlines = 0; pg_nplots = 0;
    say("shz_dce_sqsend vs SH4ZAM shz_sq_memcpy32 (sqb6, 11k v)");
    say("build %s  lib %s  HOLLY %04lx SB %02lx (%s)",
        SQM_STR(SQM_TAG), SQM_STR(SQM_LIB),
        (unsigned long)rev, (unsigned long)sb, sh4der_pvrx_revision_name(rev, sb));
    say("Idle PVR wait (same as sqb5), %u+%u fr/stage", (unsigned)SKIP, (unsigned)COUNTED);
    say("Strip-order layout (for 4-6): %u.%02u ms (%u ns/v)",
        layout_mean_us / 1000u, (layout_mean_us % 1000u) / 10u,
        (unsigned)(((uint64_t)layout_mean_us * 1000ull) / VERTS_PER_FRAME));
    say("");
    say("STAGE            SEND ms  ns/v   TOT ms  tot_ns  PVR ms");
    for (s = 0u; s < STAGES; s++) {
        const stage_res_t *r = &res[s];
        say("%-15s  %3u.%02u  %4u   %3u.%02u   %4u   %3u.%02u",
            st_name[s],
            r->send_mean_us / 1000u, (r->send_mean_us % 1000u) / 10u, r->ns_per_vtx,
            r->tot_mean_us / 1000u,  (r->tot_mean_us % 1000u) / 10u,  r->tot_ns_per_vtx,
            r->rnd_mean_us / 1000u,  (r->rnd_mean_us % 1000u) / 10u);
    }
    say("");
    say("*Stage 5 (shz_sq_memcpy32_xmtrx) CLOBBERS XMTRX!");
    say("TOT = send + strip layout (0 for 1-3; +%u.%02u ms for 4-6)",
        layout_mean_us / 1000u, (layout_mean_us % 1000u) / 10u);
    say("Note: pvr_prim (168ns) is KOS sq_fast_cpy, not true SQ floor");

    add_bar("Send only (ns/vertex, PVR idle)", "ns/v", pick_send_ns);
    add_bar("Layout + Send total (ns/vertex)", "ns/v", pick_tot_ns);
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
            pg_draw(page % pages, "SQ vs SHZ_MEMCPY32", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        thd_sleep(20);
    }
    return 0;
}
