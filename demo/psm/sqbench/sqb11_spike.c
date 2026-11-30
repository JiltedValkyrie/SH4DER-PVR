/* SH4DER-PVR: the store-queue senders' bytes on a console, and the stamp A/B.
   demo/psm/sqbench/sqb11_spike.c (with sqb11_stamp1.c: the defaults built with STAMP 1)
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM, KallistiOS (pvr_prim, sq_fast_cpy), SH4ZAM-DCE (shz_dce_sqsend.h).

   One autorun, then result pages (A/B turn the pages; Start on the last page runs it again).

   Part 1, the byte check. Every sender of shz_dce_sqsend.h that sends records (the defaults with STAMP 0 and 1,
   their plain C path on records 4 bytes off a multiple of 8, the FMOV.D kernels with and without the stamp, the
   back-bank form, the C senders, the 16-byte senders) sends the cold scene's ground (6,000 vertices) or models
   (5,000) in a frame of its own. The TA's vertex buffer for that frame ([TA_VERTBUF_START, + the frame's used bytes
   from pvr_get_stats) is read back through the 32-bit video memory area after the render, and compared word for word
   with the frame of the C reference (shz_dce_sqsend_*_ref, the words the sender must send) sent by pvr_prim. The
   reference runs twice (both TA buffers), the sender four times. The stamp senders get records whose command word
   is 0 (a zeroed buffer: the end of the list if sent), so a match proves the stamp. A control frame (one vertex's
   y + 1) must DIFFER, or the check is blind. The TA's error events are counted for every frame (pvrx).

   Part 2, the stamp A/B: ns a vertex for the swap kernels with and without the stamp (ground, models) and for the
   two defaults (STAMP 0 against STAMP 1, both one call a frame), with pvr_prim of pre-packed records as the anchor,
   on three sets: COLD (the 352 KB scene, the operand cache flushed each frame), WARM (under 14 KB, read into the
   cache each frame, sent 28 times) and TALL (the warm set's shape with triangles 150 to 200 pixels tall, so each
   covers 5 to 7 tile rows: the TA's binning is the limit, not the SH-4).

   Nothing here is kept until its rows are in wiki/hardware/ (one console, one run). */

#include <kos.h>
#include <dc/sq.h>
#include <dc/pvr/pvr_regs.h>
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

#ifndef SQ11_TAG
#define SQ11_TAG sqb11
#endif
#ifndef SQ11_LIB
#define SQ11_LIB unknown
#endif
#define SQ11_STR_(x) #x
#define SQ11_STR(x)  SQ11_STR_(x)

#define PG_PREFIX "sqb11"
#define PG_LINES_MAX 160u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

static void ta_add(uint32_t *sum, const sh4der_pvrx_ta_t *ev) {
    unsigned i;
    for (i = 0u; i < SH4DER_PVRX_TA_EVENTS; i++) sum[i] += ev->n[i];
}
#define TA_N(a) (unsigned long)(a)[0], (unsigned long)(a)[1], (unsigned long)(a)[2], \
                (unsigned long)(a)[3], (unsigned long)(a)[4], (unsigned long)(a)[5]

/* The cold scene: (6,000 ground + 5,000 model vertices a frame) */
#define G_ROWS    31u
#define G_COLS    100u
#define G_VERTS   (G_ROWS * G_COLS)
#define G_STRIPS  (G_ROWS - 1u)
#define G_OUT     (G_STRIPS * G_COLS * 2u)
#define M_VERTS   2500u
#define M_STRIPS  500u
#define M_SLEN    10u
#define M_OUT     (M_STRIPS * M_SLEN)

/* The warm and tall sets: the warm shape, sent W_REPS times */
#define WG_ROWS   3u
#define WG_COLS   64u
#define WG_VERTS  (WG_ROWS * WG_COLS)
#define WG_STRIPS (WG_ROWS - 1u)
#define WG_OUT    (WG_STRIPS * WG_COLS * 2u)
#define WM_VERTS  128u
#define WM_STRIPS 16u
#define WM_OUT    (WM_STRIPS * M_SLEN)
#define W_REPS    28u

#define K_REF     2u        /* reference frames a sender (both TA buffers) */
#define K_DUT     4u        /* the sender's frames */
#define VB_WORDS  131072u   /* 512 KB of vertex buffer kept a frame: the cold frame is 352 KB of vertices */
#define SKIP      6u
#define COUNTED   30u
#define FRAMES    (SKIP + COUNTED)
#define TEX_SIDE  64u

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;
}

/* ---- the scene ---- */
static float    g_scr[G_VERTS * 3u] __attribute__((aligned(32)));
static float    g_uv[G_VERTS * 2u]  __attribute__((aligned(32)));
static uint32_t g_col[G_VERTS]      __attribute__((aligned(32)));
static float    m_scr[M_VERTS * 3u] __attribute__((aligned(32)));
static uint32_t m_col[M_VERTS]      __attribute__((aligned(32)));
static uint16_t m_idx[M_OUT + 8u]   __attribute__((aligned(32)));

static shz_dce_sqsend_rec_t  g_rec[G_VERTS], g_recz[G_VERTS];
static shz_dce_sqsend_rec_t  m_rec[M_VERTS], m_recz[M_VERTS];
static shz_dce_sqsend_gvtx_t g_aos[G_VERTS] __attribute__((aligned(32)));
static shz_dce_sqsend_mvtx_t g_16[G_VERTS]  __attribute__((aligned(32)));
static shz_dce_sqsend_mvtx_t m_aos[M_VERTS] __attribute__((aligned(32)));

/* records 4 bytes off a multiple of 8: the defaults must take their plain C path */
static uint8_t off_raw[4][G_VERTS * 32u + 64u] __attribute__((aligned(32)));
static volatile uintptr_t off_bias = 4u;
static const shz_dce_sqsend_rec_t *g_off, *g_offz, *m_off, *m_offz;

static shz_dce_sqsend_rec_t refbuf[G_OUT];
static size_t ref_n;
static pvr_vertex_t pre_g[G_OUT] __attribute__((aligned(32)));
static pvr_vertex_t pre_m[M_OUT] __attribute__((aligned(32)));

static uint32_t vb_ref[K_REF][VB_WORDS] __attribute__((aligned(32)));
static uint32_t vb_dut[VB_WORDS]        __attribute__((aligned(32)));

typedef struct {
    shz_dce_sqsend_rec_t g[WG_VERTS];  /* 6,144 B */
    shz_dce_sqsend_rec_t m[WM_VERTS];  /* 4,096 B */
    uint16_t idx[WM_OUT + 8u];         /*   336 B */
} wrec_t;
typedef struct {
    pvr_vertex_t g[WG_OUT];            /* 8,192 B */
    pvr_vertex_t m[WM_OUT];            /* 5,120 B */
} wlin_t;
static wrec_t w_rec, t_rec;
static wlin_t w_lin, t_lin;

static uint32_t oc_flush[8192] __attribute__((aligned(32)));
static volatile uint32_t sink_acc;
static uint16_t tex_src[TEX_SIDE * TEX_SIDE] __attribute__((aligned(32)));
static pvr_ptr_t tex_vram;
static pvr_poly_hdr_t hdr_ground, hdr_model;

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

/* ---- the defaults, STAMP 0 here and STAMP 1 in sqb11_stamp1.c, the same shape ---- */
uint32_t sqb11_def0_ground(uint32_t sq, const shz_dce_sqsend_rec_t *g, unsigned cols, unsigned strips,
                           unsigned reps);
uint32_t sqb11_def0_batch(uint32_t sq, const shz_dce_sqsend_rec_t *m, const uint16_t *idx, unsigned nstrips,
                          unsigned slen, unsigned reps);
uint32_t sqb11_def1_ground(uint32_t sq, const shz_dce_sqsend_rec_t *g, unsigned cols, unsigned strips,
                           unsigned reps);
uint32_t sqb11_def1_batch(uint32_t sq, const shz_dce_sqsend_rec_t *m, const uint16_t *idx, unsigned nstrips,
                          unsigned slen, unsigned reps);

__attribute__((noipa)) uint32_t sqb11_def0_ground(uint32_t sq, const shz_dce_sqsend_rec_t *g, unsigned cols,
                                                  unsigned strips, unsigned reps) {
    unsigned rep, r;

    for (rep = 0u; rep < reps; rep++)
        for (r = 0u; r < strips; r++)
            sq = shz_dce_sqsend_ground(sq, &g[r * cols], &g[(r + 1u) * cols], cols);
    return sq;
}

__attribute__((noipa)) uint32_t sqb11_def0_batch(uint32_t sq, const shz_dce_sqsend_rec_t *m, const uint16_t *idx,
                                                 unsigned nstrips, unsigned slen, unsigned reps) {
    unsigned rep;

    for (rep = 0u; rep < reps; rep++)
        sq = shz_dce_sqsend_model_batch(sq, m, idx, nstrips, slen);
    return sq;
}

/* ---- PART K: one loop a sender, each out of line ---- */
enum {
    GK_DEF0, GK_DEF1, GK_SWP, GK_SWP_STAMP, GK_SWP_XM, GK_FMOVD, GK_AOS, GK_16B, GK_RECC, GK_RECC_STAMP,
    MK_DEF0 = 16, MK_DEF1, MK_SWP, MK_SWP_STAMP, MK_FMOVD, MK_AOS, MK_16B, MK_16B_PF2, MK_RECC, MK_RECC_STAMP,
    K_CTRL = 31
};

#define SQB11_G_LOOP(fn, CALL)                                                            \
    static __attribute__((noinline)) uint32_t fn(uint32_t sq, const shz_dce_sqsend_rec_t *g) { \
        unsigned r;                                                                       \
        (void)g;                                                                          \
        for (r = 0u; r < G_STRIPS; r++) sq = (CALL);                                      \
        return sq;                                                                        \
    }
#define R0 (&g[r * G_COLS])
#define R1 (&g[(r + 1u) * G_COLS])
SQB11_G_LOOP(kg_swp,        shz_dce_sqsend_ground_fmovd_swp(sq, R0, R1, G_COLS))
SQB11_G_LOOP(kg_swp_stamp,  shz_dce_sqsend_ground_fmovd_swp_stamp(sq, R0, R1, G_COLS))
SQB11_G_LOOP(kg_swp_xm,     shz_dce_sqsend_ground_fmovd_swp_xmtrx(sq, R0, R1, G_COLS))
SQB11_G_LOOP(kg_fmovd,      shz_dce_sqsend_ground_fmovd(sq, R0, R1, G_COLS))
SQB11_G_LOOP(kg_aos,        shz_dce_sqsend_ground_aos(sq, &g_aos[r * G_COLS], &g_aos[(r + 1u) * G_COLS], G_COLS))
SQB11_G_LOOP(kg_16b,        shz_dce_sqsend_ground_16b_swp(sq, &g_16[r * G_COLS], &g_16[(r + 1u) * G_COLS], G_COLS,
                                                          0.0f, 0.25f, (float)r * 0.25f, (float)(r + 1u) * 0.25f))
SQB11_G_LOOP(kg_recc,       shz_dce_sqsend_ground_rec_c(sq, R0, R1, G_COLS, 0))
SQB11_G_LOOP(kg_recc_stamp, shz_dce_sqsend_ground_rec_c(sq, R0, R1, G_COLS, 1))
#undef R0
#undef R1

static __attribute__((noinline)) uint32_t km_fmovd(uint32_t sq, const shz_dce_sqsend_rec_t *m) {
    unsigned s;
    for (s = 0u; s < M_STRIPS; s++) sq = shz_dce_sqsend_model_fmovd(sq, m, &m_idx[s * M_SLEN], M_SLEN);
    return sq;
}
static __attribute__((noinline)) uint32_t km_aos(uint32_t sq) {
    unsigned s;
    for (s = 0u; s < M_STRIPS; s++) sq = shz_dce_sqsend_model_aos(sq, m_aos, &m_idx[s * M_SLEN], M_SLEN);
    return sq;
}
static __attribute__((noinline)) uint32_t km_swp(uint32_t sq, const shz_dce_sqsend_rec_t *m) {
    return shz_dce_sqsend_model_batch_fmovd_swp(sq, m, m_idx, M_STRIPS, M_SLEN);
}
static __attribute__((noinline)) uint32_t km_swp_stamp(uint32_t sq, const shz_dce_sqsend_rec_t *m) {
    return shz_dce_sqsend_model_batch_fmovd_swp_stamp(sq, m, m_idx, M_STRIPS, M_SLEN);
}
static __attribute__((noinline)) uint32_t km_16b(uint32_t sq) {
    return shz_dce_sqsend_model_batch_16b_swp(sq, m_aos, m_idx, M_STRIPS, M_SLEN);
}
static __attribute__((noinline)) uint32_t km_16b_pf2(uint32_t sq) {
    return shz_dce_sqsend_model_batch_16b_swp_pf2(sq, m_aos, m_idx, M_STRIPS, M_SLEN);
}
static __attribute__((noinline)) uint32_t km_recc(uint32_t sq, const shz_dce_sqsend_rec_t *m, int stamp) {
    return shz_dce_sqsend_model_batch_rec_c(sq, m, m_idx, M_STRIPS, M_SLEN, stamp);
}

static void k_send(unsigned kind, const shz_dce_sqsend_rec_t *src) {
    uint32_t sq;

    pvr_prim(kind < MK_DEF0 ? &hdr_ground : &hdr_model, sizeof(pvr_poly_hdr_t));
    sq = shz_dce_sqsend_begin();
    switch (kind) {
        case GK_DEF0:       sq = sqb11_def0_ground(sq, src, G_COLS, G_STRIPS, 1u); break;
        case GK_DEF1:       sq = sqb11_def1_ground(sq, src, G_COLS, G_STRIPS, 1u); break;
        case GK_SWP:        sq = kg_swp(sq, src); break;
        case GK_SWP_STAMP:  sq = kg_swp_stamp(sq, src); break;
        case GK_SWP_XM:     sq = kg_swp_xm(sq, src); break;
        case GK_FMOVD:      sq = kg_fmovd(sq, src); break;
        case GK_AOS:        sq = kg_aos(sq, src); break;
        case GK_16B:        sq = kg_16b(sq, src); break;
        case GK_RECC:       sq = kg_recc(sq, src); break;
        case GK_RECC_STAMP: sq = kg_recc_stamp(sq, src); break;
        case MK_DEF0:       sq = sqb11_def0_batch(sq, src, m_idx, M_STRIPS, M_SLEN, 1u); break;
        case MK_DEF1:       sq = sqb11_def1_batch(sq, src, m_idx, M_STRIPS, M_SLEN, 1u); break;
        case MK_SWP:        sq = km_swp(sq, src); break;
        case MK_SWP_STAMP:  sq = km_swp_stamp(sq, src); break;
        case MK_FMOVD:      sq = km_fmovd(sq, src); break;
        case MK_AOS:        sq = km_aos(sq); break;
        case MK_16B:        sq = km_16b(sq); break;
        case MK_16B_PF2:    sq = km_16b_pf2(sq); break;
        case MK_RECC:       sq = km_recc(sq, src, 0); break;
        default:            sq = km_recc(sq, src, 1); break;
    }
    shz_dce_sqsend_end(sq);
}

/* the references: the words each sender must send */
enum { RF_G_STAMP, RF_G_PASS, RF_G_AOS, RF_G_16, RF_M_STAMP, RF_M_PASS, RF_M_AOS, RF_M_16 };
enum { SRC_NONE, SRC_G, SRC_GZ, SRC_GOFF, SRC_GOFFZ, SRC_M, SRC_MZ, SRC_MOFF, SRC_MOFFZ };

static const shz_dce_sqsend_rec_t *src_ptr(unsigned s) {
    switch (s) {
        case SRC_G:     return g_rec;
        case SRC_GZ:    return g_recz;
        case SRC_GOFF:  return g_off;
        case SRC_GOFFZ: return g_offz;
        case SRC_M:     return m_rec;
        case SRC_MZ:    return m_recz;
        case SRC_MOFF:  return m_off;
        case SRC_MOFFZ: return m_offz;
        default:        return g_rec;
    }
}

static void ref_build(unsigned rf, const shz_dce_sqsend_rec_t *src) {
    shz_dce_sqsend_ref_t rr;
    unsigned r, s;

    shz_dce_sqsend_ref_init(&rr, refbuf, G_OUT);
    switch (rf) {
        case RF_G_STAMP:
            for (r = 0u; r < G_STRIPS; r++)
                shz_dce_sqsend_ground_fmovd_ref(&rr, &src[r * G_COLS], &src[(r + 1u) * G_COLS], G_COLS);
            break;
        case RF_G_PASS:
            for (r = 0u; r < G_STRIPS; r++)
                shz_dce_sqsend_ground_pass_ref(&rr, &src[r * G_COLS], &src[(r + 1u) * G_COLS], G_COLS);
            break;
        case RF_G_AOS:
            for (r = 0u; r < G_STRIPS; r++)
                shz_dce_sqsend_ground_aos_c(&rr, &g_aos[r * G_COLS], &g_aos[(r + 1u) * G_COLS], G_COLS);
            break;
        case RF_G_16:
            for (r = 0u; r < G_STRIPS; r++)
                shz_dce_sqsend_ground_16b_ref(&rr, &g_16[r * G_COLS], &g_16[(r + 1u) * G_COLS], G_COLS,
                                              0.0f, 0.25f, (float)r * 0.25f, (float)(r + 1u) * 0.25f);
            break;
        case RF_M_STAMP: shz_dce_sqsend_model_batch_fmovd_ref(&rr, src, m_idx, M_STRIPS, M_SLEN); break;
        case RF_M_PASS:  shz_dce_sqsend_model_batch_pass_ref(&rr, src, m_idx, M_STRIPS, M_SLEN); break;
        case RF_M_AOS:
            for (s = 0u; s < M_STRIPS; s++) shz_dce_sqsend_model_aos_c(&rr, m_aos, &m_idx[s * M_SLEN], M_SLEN);
            break;
        default:         shz_dce_sqsend_model_batch_16b_ref(&rr, m_aos, m_idx, M_STRIPS, M_SLEN); break;
    }
    ref_n = rr.n;
}

typedef struct {
    const char *name;
    unsigned kind, rf, dsrc, rsrc;
} kst_t;

#define K_STAGES 25u
static const kst_t k_st[K_STAGES] = {
    { "G def0 pass",    GK_DEF0,       RF_G_PASS,  SRC_G,     SRC_G  },
    { "G def0 C+4",     GK_DEF0,       RF_G_PASS,  SRC_GOFF,  SRC_G  },
    { "G def1 stmp z",  GK_DEF1,       RF_G_STAMP, SRC_GZ,    SRC_GZ },
    { "G def1 C+4 z",   GK_DEF1,       RF_G_STAMP, SRC_GOFFZ, SRC_GZ },
    { "G swp pass",     GK_SWP,        RF_G_PASS,  SRC_G,     SRC_G  },
    { "G swp stmp z",   GK_SWP_STAMP,  RF_G_STAMP, SRC_GZ,    SRC_GZ },
    { "G swp xmtrx",    GK_SWP_XM,     RF_G_PASS,  SRC_G,     SRC_G  },
    { "G fmovd z",      GK_FMOVD,      RF_G_STAMP, SRC_GZ,    SRC_GZ },
    { "G aos C",        GK_AOS,        RF_G_AOS,   SRC_NONE,  SRC_NONE },
    { "G 16B swp",      GK_16B,        RF_G_16,    SRC_NONE,  SRC_NONE },
    { "G rec_c pass",   GK_RECC,       RF_G_PASS,  SRC_G,     SRC_G  },
    { "G rec_c stmp z", GK_RECC_STAMP, RF_G_STAMP, SRC_GZ,    SRC_GZ },
    { "M def0 pass",    MK_DEF0,       RF_M_PASS,  SRC_M,     SRC_M  },
    { "M def0 C+4",     MK_DEF0,       RF_M_PASS,  SRC_MOFF,  SRC_M  },
    { "M def1 stmp z",  MK_DEF1,       RF_M_STAMP, SRC_MZ,    SRC_MZ },
    { "M def1 C+4 z",   MK_DEF1,       RF_M_STAMP, SRC_MOFFZ, SRC_MZ },
    { "M swp pass",     MK_SWP,        RF_M_PASS,  SRC_M,     SRC_M  },
    { "M swp stmp z",   MK_SWP_STAMP,  RF_M_STAMP, SRC_MZ,    SRC_MZ },
    { "M fmovd z",      MK_FMOVD,      RF_M_STAMP, SRC_MZ,    SRC_MZ },
    { "M aos C",        MK_AOS,        RF_M_AOS,   SRC_NONE,  SRC_NONE },
    { "M 16B swp",      MK_16B,        RF_M_16,    SRC_NONE,  SRC_NONE },
    { "M 16B pf2",      MK_16B_PF2,    RF_M_16,    SRC_NONE,  SRC_NONE },
    { "M rec_c pass",   MK_RECC,       RF_M_PASS,  SRC_M,     SRC_M  },
    { "M rec_c stmp z", MK_RECC_STAMP, RF_M_STAMP, SRC_MZ,    SRC_MZ },
    { "CTRL y+1 DIFF",  K_CTRL,        RF_G_PASS,  SRC_G,     SRC_G  },
};

typedef struct {
    unsigned ok;                 /* the sender's frames equal to the reference of the same TA buffer */
    unsigned ref_stable;         /* the two reference frames equal */
    unsigned trunc;              /* a frame used more than VB_WORDS words */
    uint32_t ref_bytes, dut_bytes, crc;
    uint32_t diff_at, diff_ref, diff_dut, ndiff;
    unsigned len_diff;           /* the first differing frame's used bytes differ: diff_ref, _dut are the sizes */
    unsigned ta_any, ta_ovf;
    uint32_t ta_n[SH4DER_PVRX_TA_EVENTS];   /* events by kind over the stage's frames */
} kres_t;
static kres_t res_k[K_STAGES];

static uint32_t crc_tab[256];
static void crc_init(void) {
    uint32_t i, k, c;
    for (i = 0u; i < 256u; i++) {
        c = i;
        for (k = 0u; k < 8u; k++) c = (c & 1u) ? 0xedb88320u ^ (c >> 1) : c >> 1;
        crc_tab[i] = c;
    }
}
static uint32_t crc32w(const uint32_t *w, uint32_t n) {
    const uint8_t *p = (const uint8_t *)w;
    uint32_t c = 0xffffffffu, i;
    for (i = 0u; i < n * 4u; i++) c = crc_tab[(c ^ p[i]) & 0xffu] ^ (c >> 8);
    return ~c;
}

typedef struct { uint32_t start, bytes, words; unsigned trunc; } vbinfo_t;

/* One frame of PART K: send, render, wait, read the TA's vertex buffer for this frame. */
static void k_frame(const kst_t *k, int is_ref, uint32_t *dst, vbinfo_t *o, sh4der_pvrx_ta_t *ev) {
    sh4der_pvrx_ta_t a, b;
    pvr_stats_t st;
    const volatile uint32_t *vb;
    uint32_t start, n, i;

    sh4der_pvrx_wait_idle();
    start = PVR_GET(PVR_TA_VERTBUF_START);  /* set at the last render's start (pvr_sync_reg_buffer) */
    sh4der_pvrx_ta_errors(&a);
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    if (is_ref || k->kind == K_CTRL) {
        pvr_prim(k->rf < RF_M_STAMP ? &hdr_ground : &hdr_model, sizeof(pvr_poly_hdr_t));
        pvr_prim(refbuf, ref_n * sizeof(shz_dce_sqsend_rec_t));
    } else {
        k_send(k->kind, src_ptr(k->dsrc));
    }
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&b);
    sh4der_pvrx_ta_since(&b, &a, ev);
    pvr_get_stats(&st);

    n = (uint32_t)(st.vtx_buffer_used >> 2);
    o->start = start;
    o->bytes = (uint32_t)st.vtx_buffer_used;
    o->trunc = n > VB_WORDS;
    if (n > VB_WORDS) n = VB_WORDS;
    vb = (const volatile uint32_t *)(uintptr_t)(PVR_RAM_BASE | start);
    for (i = 0u; i < n; i++) dst[i] = vb[i];
    o->words = n;
    sh4der_fault_stage(&crumbs, k->name);
    sh4der_fault_beat(&crumbs);
}

static void run_k(unsigned si, kres_t *out) {
    const kst_t *k = &k_st[si];
    vbinfo_t ri[K_REF], di;
    sh4der_pvrx_ta_t ev;
    unsigned f, j;

    memset(out, 0, sizeof *out);
    ref_build(k->rf, src_ptr(k->rsrc));
    for (f = 0u; f < K_REF; f++) {
        k_frame(k, 1, vb_ref[f], &ri[f], &ev);
        ta_add(out->ta_n, &ev);
        out->ta_any |= sh4der_pvrx_ta_any(&ev);
        out->ta_ovf |= sh4der_pvrx_ta_overflow(&ev);
        out->trunc |= ri[f].trunc;
    }
    out->ref_bytes = ri[0].bytes;
    out->crc = crc32w(vb_ref[0], ri[0].words);
    out->ref_stable = ri[0].bytes == ri[1].bytes && ri[0].bytes > 0u &&
                      memcmp(vb_ref[0], vb_ref[1], ri[0].words * 4u) == 0;
    if (k->kind == K_CTRL) refbuf[G_OUT / 2u + 1u].y += 1.0f;

    for (f = 0u; f < K_DUT; f++) {
        const uint32_t *r;
        uint32_t w, nd = 0u, first = 0xffffffffu;
        unsigned use = 0u;

        k_frame(k, 0, vb_dut, &di, &ev);
        ta_add(out->ta_n, &ev);
        out->ta_any |= sh4der_pvrx_ta_any(&ev);
        out->ta_ovf |= sh4der_pvrx_ta_overflow(&ev);
        out->trunc |= di.trunc;
        out->dut_bytes = di.bytes;
        for (j = 0u; j < K_REF; j++) if (ri[j].start == di.start) use = j;
        r = vb_ref[use];
        if (di.bytes == ri[use].bytes && di.bytes > 0u) {
            for (w = 0u; w < di.words; w++) {
                if (vb_dut[w] != r[w]) {
                    if (first == 0xffffffffu) first = w;
                    nd++;
                }
            }
        } else {
            nd = 1u;
        }
        if (nd == 0u) out->ok++;
        else if (out->ndiff == 0u) {
            out->ndiff = nd;
            out->len_diff = first == 0xffffffffu;
            out->diff_at = out->len_diff ? 0u : first;
            out->diff_ref = out->len_diff ? ri[use].bytes : r[first];
            out->diff_dut = out->len_diff ? di.bytes : vb_dut[first];
        }
    }
}

/* ---- PART T: the stamp A/B ---- */
typedef struct {
    const char *name;
    const shz_dce_sqsend_rec_t *g, *m;
    const uint16_t *idx;
    const pvr_vertex_t *lg, *lm;
    unsigned gcols, gstr, mstr, reps, gout, mout, cold;
    const void *wrec, *wlin;
    size_t wrec_n, wlin_n;
} set_t;

enum { T_GPASS, T_GSTAMP, T_MPASS, T_MSTAMP, T_DEF0, T_DEF1, T_PRIM, T_STAGES };
static const char *const t_name[T_STAGES] = {
    "G swp pass", "G swp stamp", "M swp pass", "M swp stamp", "def0 G+M", "def1 G+M", "pvr_prim G+M"
};
static const char *const t_short[T_STAGES] = { "Gp", "Gs", "Mp", "Ms", "D0", "D1", "prim" };

static __attribute__((noinline)) uint32_t t_g_pass(uint32_t sq, const set_t *s) {
    unsigned rep, r;
    for (rep = 0u; rep < s->reps; rep++)
        for (r = 0u; r < s->gstr; r++)
            sq = shz_dce_sqsend_ground_fmovd_swp(sq, &s->g[r * s->gcols], &s->g[(r + 1u) * s->gcols], s->gcols);
    return sq;
}
static __attribute__((noinline)) uint32_t t_g_stamp(uint32_t sq, const set_t *s) {
    unsigned rep, r;
    for (rep = 0u; rep < s->reps; rep++)
        for (r = 0u; r < s->gstr; r++)
            sq = shz_dce_sqsend_ground_fmovd_swp_stamp(sq, &s->g[r * s->gcols], &s->g[(r + 1u) * s->gcols], s->gcols);
    return sq;
}
static __attribute__((noinline)) uint32_t t_m_pass(uint32_t sq, const set_t *s) {
    unsigned rep;
    for (rep = 0u; rep < s->reps; rep++)
        sq = shz_dce_sqsend_model_batch_fmovd_swp(sq, s->m, s->idx, s->mstr, M_SLEN);
    return sq;
}
static __attribute__((noinline)) uint32_t t_m_stamp(uint32_t sq, const set_t *s) {
    unsigned rep;
    for (rep = 0u; rep < s->reps; rep++)
        sq = shz_dce_sqsend_model_batch_fmovd_swp_stamp(sq, s->m, s->idx, s->mstr, M_SLEN);
    return sq;
}

static void t_send(unsigned st, const set_t *s) {
    uint32_t sq;
    unsigned rep;

    if (st == T_PRIM) {
        pvr_prim(&hdr_ground, sizeof hdr_ground);
        for (rep = 0u; rep < s->reps; rep++) pvr_prim(s->lg, s->gout * sizeof(pvr_vertex_t));
        pvr_prim(&hdr_model, sizeof hdr_model);
        for (rep = 0u; rep < s->reps; rep++) pvr_prim(s->lm, s->mout * sizeof(pvr_vertex_t));
        return;
    }
    if (st != T_MPASS && st != T_MSTAMP) {
        pvr_prim(&hdr_ground, sizeof hdr_ground);
        sq = shz_dce_sqsend_begin();
        if (st == T_GPASS)       sq = t_g_pass(sq, s);
        else if (st == T_GSTAMP) sq = t_g_stamp(sq, s);
        else if (st == T_DEF0)   sq = sqb11_def0_ground(sq, s->g, s->gcols, s->gstr, s->reps);
        else                     sq = sqb11_def1_ground(sq, s->g, s->gcols, s->gstr, s->reps);
        shz_dce_sqsend_end(sq);
    }
    if (st != T_GPASS && st != T_GSTAMP) {
        pvr_prim(&hdr_model, sizeof hdr_model);
        sq = shz_dce_sqsend_begin();
        if (st == T_MPASS)       sq = t_m_pass(sq, s);
        else if (st == T_MSTAMP) sq = t_m_stamp(sq, s);
        else if (st == T_DEF0)   sq = sqb11_def0_batch(sq, s->m, s->idx, s->mstr, M_SLEN, s->reps);
        else                     sq = sqb11_def1_batch(sq, s->m, s->idx, s->mstr, M_SLEN, s->reps);
        shz_dce_sqsend_end(sq);
    }
}

typedef struct { unsigned us, nsv, nsv_min; } bench_t;
#define T_SETS 3u
static set_t sets[T_SETS];
static bench_t res_t[T_SETS][T_STAGES];
static unsigned t_ta_any[T_SETS], t_ta_ovf[T_SETS];
static uint32_t t_ta_n[T_SETS][SH4DER_PVRX_TA_EVENTS];

static void run_t(unsigned si, unsigned st, bench_t *out) {
    const set_t *s = &sets[si];
    const unsigned verts = ((st == T_GPASS || st == T_GSTAMP) ? s->gout
                          : (st == T_MPASS || st == T_MSTAMP) ? s->mout : s->gout + s->mout) * s->reps;
    uint64_t sum_ns = 0u, min_ns = ~0ull;
    sh4der_pvrx_ta_t a, b, d;
    unsigned f;

    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&a);
    for (f = 0u; f < FRAMES; f++) {
        uint64_t t0, t1;
        sh4der_pvrx_wait_idle();
        if (s->cold) thrash_oc();
        else if (st == T_PRIM) warm_region(s->wlin, s->wlin_n);
        else warm_region(s->wrec, s->wrec_n);
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        t0 = ns_now();
        t_send(st, s);
        t1 = ns_now();
        pvr_list_finish();
        sh4der_pvrx_scene_finish();
        if (f >= SKIP) {
            sum_ns += t1 - t0;
            if (t1 - t0 < min_ns) min_ns = t1 - t0;
        }
        sh4der_fault_stage(&crumbs, t_name[st]);
        sh4der_fault_beat(&crumbs);
    }
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&b);
    sh4der_pvrx_ta_since(&b, &a, &d);
    ta_add(t_ta_n[si], &d);
    t_ta_any[si] |= sh4der_pvrx_ta_any(&d);
    t_ta_ovf[si] |= sh4der_pvrx_ta_overflow(&d);
    out->us      = (unsigned)((sum_ns / COUNTED) / 1000ull);
    out->nsv     = (unsigned)(sum_ns / ((uint64_t)COUNTED * verts));
    out->nsv_min = (unsigned)(min_ns / verts);
}

/* ---- the scene's data ---- */
static void lin_build(pvr_vertex_t *lg, pvr_vertex_t *lm, const shz_dce_sqsend_rec_t *g,
                      const shz_dce_sqsend_rec_t *m, const uint16_t *idx,
                      unsigned gcols, unsigned gstr, unsigned mstr) {
    shz_dce_sqsend_ref_t rr;
    unsigned r;

    shz_dce_sqsend_ref_init(&rr, refbuf, G_OUT);
    for (r = 0u; r < gstr; r++) shz_dce_sqsend_ground_fmovd_ref(&rr, &g[r * gcols], &g[(r + 1u) * gcols], gcols);
    memcpy(lg, refbuf, rr.n * sizeof(pvr_vertex_t));
    shz_dce_sqsend_ref_init(&rr, refbuf, G_OUT);
    shz_dce_sqsend_model_batch_fmovd_ref(&rr, m, idx, mstr, M_SLEN);
    memcpy(lm, refbuf, rr.n * sizeof(pvr_vertex_t));
}

static void small_build(wrec_t *w, wlin_t *l, int tall) {
    unsigned r, c, i, s;

    for (r = 0u; r < WG_ROWS; r++) {
        for (c = 0u; c < WG_COLS; c++) {
            shz_dce_sqsend_rec_t *o = &w->g[r * WG_COLS + c];
            o->flags = SHZ_DCE_SQSEND_CMD_VTX;
            o->x = 100.0f + (float)c * 4.0f;
            o->y = tall ? 40.0f + (float)r * 200.0f : 100.0f + (float)r * 4.0f;
            o->z = 0.25f;
            o->u = (float)c * 0.25f; o->v = (float)r * 0.25f;
            o->argb = 0xff608058u; o->oargb = 0u;
        }
    }
    for (i = 0u; i < WM_VERTS; i++) {
        shz_dce_sqsend_rec_t *o = &w->m[i];
        o->flags = SHZ_DCE_SQSEND_CMD_VTX;
        o->x = 120.0f + (float)(i & 31u) * 3.0f;
        o->y = tall ? 40.0f + (float)(i & 1u) * 150.0f + (float)((i >> 5) & 3u) * 40.0f
                    : 150.0f + (float)(i >> 5) * 3.0f;
        o->z = 0.30f;
        o->u = 0.0f; o->v = 0.0f;
        o->argb = 0xff907860u; o->oargb = 0u;
    }
    for (s = 0u; s < WM_STRIPS; s++) {
        const unsigned base = (s * 7u) % (WM_VERTS - M_SLEN);
        for (i = 0u; i < M_SLEN; i++) w->idx[s * M_SLEN + i] = (uint16_t)(base + i);
    }
    for (i = 0u; i < 8u; i++) w->idx[WM_OUT + i] = 0u;
    lin_build(l->g, l->m, w->g, w->m, w->idx, WG_COLS, WG_STRIPS, WM_STRIPS);
}

static const shz_dce_sqsend_rec_t *off_copy(unsigned k, const shz_dce_sqsend_rec_t *src, unsigned n) {
    uint8_t *p = off_raw[k] + off_bias;
    memcpy(p, src, n * sizeof(shz_dce_sqsend_rec_t));
    return (const shz_dce_sqsend_rec_t *)(const void *)p;
}

static void build_scene(void) {
    unsigned r, c, s, i;

    for (r = 0u; r < TEX_SIDE * TEX_SIDE; r++) {
        const unsigned tx = r & (TEX_SIDE - 1u), ty = r >> 6;
        tex_src[r] = ((tx >> 3) ^ (ty >> 3)) & 1u ? 0x6b4du : 0x528au;
    }
    for (r = 0u; r < G_ROWS; r++) {
        for (c = 0u; c < G_COLS; c++) {
            const unsigned idx = r * G_COLS + c;
            g_scr[idx * 3u + 0u] = 20.0f + (float)c * 6.0f;
            g_scr[idx * 3u + 1u] = 200.0f + (float)r * 8.0f;
            g_scr[idx * 3u + 2u] = 0.05f + (float)r * 0.01f;
            g_uv[idx * 2u + 0u]  = (float)c * 0.25f;
            g_uv[idx * 2u + 1u]  = (float)r * 0.25f;
            g_col[idx]           = 0xff608058u + ((r & 15u) << 8);
        }
    }
    for (i = 0u; i < M_VERTS; i++) {
        m_scr[i * 3u + 0u] = 80.0f + (float)(i % 64u) * 7.5f;
        m_scr[i * 3u + 1u] = 40.0f + (float)(i / 64u) * 4.0f;
        m_scr[i * 3u + 2u] = 0.20f + (float)(i & 15u) * 0.005f;
        m_col[i]           = 0xff907860u + ((i & 31u) << 16);
    }
    for (s = 0u; s < M_STRIPS; s++) {
        const unsigned base = (s * 5u) % (M_VERTS - M_SLEN);
        for (i = 0u; i < M_SLEN; i++) m_idx[s * M_SLEN + i] = (uint16_t)(base + i);
    }
    for (i = 0u; i < 8u; i++) m_idx[M_OUT + i] = 0u;

    shz_dce_sqsend_pack_ground(g_aos, g_scr, g_uv, g_col, NULL, G_VERTS);
    shz_dce_sqsend_pack_model(g_16, g_scr, g_col, G_VERTS);
    shz_dce_sqsend_pack_model(m_aos, m_scr, m_col, M_VERTS);
    shz_dce_sqsend_pack_ground_rec(g_rec, g_scr, g_uv, g_col, G_VERTS);
    shz_dce_sqsend_pack_model_rec(m_rec, m_scr, m_col, M_VERTS);
    memcpy(g_recz, g_rec, sizeof g_rec);
    memcpy(m_recz, m_rec, sizeof m_rec);
    for (i = 0u; i < G_VERTS; i++) g_recz[i].flags = 0u;   /* a zeroed buffer's word: the end of the list */
    for (i = 0u; i < M_VERTS; i++) m_recz[i].flags = 0u;
    g_off  = off_copy(0u, g_rec,  G_VERTS);
    g_offz = off_copy(1u, g_recz, G_VERTS);
    m_off  = off_copy(2u, m_rec,  M_VERTS);
    m_offz = off_copy(3u, m_recz, M_VERTS);

    lin_build(pre_g, pre_m, g_rec, m_rec, m_idx, G_COLS, G_STRIPS, M_STRIPS);
    small_build(&w_rec, &w_lin, 0);
    small_build(&t_rec, &t_lin, 1);
    for (i = 0u; i < 8192u; i++) oc_flush[i] = i;

    sets[0] = (set_t){ "COLD", g_rec, m_rec, m_idx, pre_g, pre_m, G_COLS, G_STRIPS, M_STRIPS, 1u, G_OUT, M_OUT, 1u,
                       NULL, NULL, 0u, 0u };
    sets[1] = (set_t){ "WARM", w_rec.g, w_rec.m, w_rec.idx, w_lin.g, w_lin.m, WG_COLS, WG_STRIPS, WM_STRIPS, W_REPS,
                       WG_OUT, WM_OUT, 0u, &w_rec, &w_lin, sizeof w_rec, sizeof w_lin };
    sets[2] = (set_t){ "TALL", t_rec.g, t_rec.m, t_rec.idx, t_lin.g, t_lin.m, WG_COLS, WG_STRIPS, WM_STRIPS, W_REPS,
                       WG_OUT, WM_OUT, 0u, &t_rec, &t_lin, sizeof t_rec, sizeof t_lin };
}

static void init_pvr(void) {
    pvr_init_params_t p = {
        { PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0 },
        1024 * 1024, 0, 0, 0, 4, 0
    };
    pvr_poly_cxt_t cxt;

    pvr_init(&p);
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    pvr_set_bg_color(0.05f, 0.08f, 0.14f);
    tex_vram = pvr_mem_malloc(TEX_SIDE * TEX_SIDE * 2u);
    pvr_txr_load_ex(tex_src, tex_vram, TEX_SIDE, TEX_SIDE, PVR_TXRLOAD_16BPP);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565, TEX_SIDE, TEX_SIDE, tex_vram, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_ground, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_model, &cxt);
}

/* ---- the pages ---- */
static void report(uint32_t rev, uint32_t sb) {
    unsigned s, c, bad = 0u, unstable = 0u, ctrl_ok;
    pg_plot_t *p;

    pg_nlines = 0; pg_nplots = 0;
    say("SQB11: SENDER BYTES ON THE PVR + STAMP A/B (sqsend v0.13)");
    say("build %s  lib %s  HOLLY %04lx SB %02lx (%s)",
        SQ11_STR(SQ11_TAG), SQ11_STR(SQ11_LIB),
        (unsigned long)rev, (unsigned long)sb, sh4der_pvrx_revision_name(rev, sb));
    say("K: TA vertex buffer read back, sender vs C ref by pvr_prim");
    say("ref %u frames, sender %u; z = command words 0 (stamp test)", (unsigned)K_REF, (unsigned)K_DUT);
    say("SENDER          OK  BYTES   CRC      FIRST DIFF          TA");
    for (s = 0u; s < K_STAGES; s++) {
        const kres_t *k = &res_k[s];
        char diff[48];
        if (k->ndiff && k->len_diff) snprintf(diff, sizeof diff, "LEN %lu>%lu", (unsigned long)k->diff_ref,
                                              (unsigned long)k->diff_dut);
        else if (k->ndiff) snprintf(diff, sizeof diff, "w%05lu %08lx>%08lx", (unsigned long)k->diff_at,
                                    (unsigned long)k->diff_ref, (unsigned long)k->diff_dut);
        else snprintf(diff, sizeof diff, "-");
        say("%-14s%c %u/%u %6lu %08lx %-23s %s", k_st[s].name, k->ref_stable ? ' ' : '*',
            k->ok, (unsigned)K_DUT, (unsigned long)k->dut_bytes, (unsigned long)k->crc, diff,
            k->ta_ovf ? "OVF" : k->ta_any ? "ev" : "ok");
        if (!k->ref_stable || k->trunc) unstable++;
        if (k_st[s].kind != K_CTRL && (k->ok != K_DUT || k->ta_any)) bad++;
    }
    ctrl_ok = res_k[K_STAGES - 1u].ok == 0u && res_k[K_STAGES - 1u].ndiff > 0u;
    {
        uint32_t tot[SH4DER_PVRX_TA_EVENTS] = { 0 };
        for (s = 0u; s < K_STAGES; s++)
            for (c = 0u; c < SH4DER_PVRX_TA_EVENTS; c++) tot[c] += res_k[s].ta_n[c];
        say("TA events, all stages: ISP %lu STRIP %lu PARAM %lu OPB %lu ERR %lu QOVF %lu", TA_N(tot));
    }
    say("%s: %u of %u senders differ or raised TA events", bad ? "FAIL" : "PASS", bad, K_STAGES - 1u);
    say("control %s; %u stages void (* ref frames differ, or cut)",
        ctrl_ok ? "DIFFERS (the check sees a change)" : "MATCHED: CHECK BLIND, ALL VOID", unstable);
    pg_break();

    say("T: STAMP A/B, ns a vertex, mean of %u frames (min)", (unsigned)COUNTED);
    say("COLD 352 KB flushed; WARM <14 KB x%u; TALL warm, 5-7 tile rows", (unsigned)W_REPS);
    say("STAGE           COLD        WARM        TALL");
    for (s = 0u; s < T_STAGES; s++) {
        say("%-13s %5u (%4u) %5u (%4u) %5u (%4u)", t_name[s],
            res_t[0][s].nsv, res_t[0][s].nsv_min, res_t[1][s].nsv, res_t[1][s].nsv_min,
            res_t[2][s].nsv, res_t[2][s].nsv_min);
    }
    say("");
    say("stamp - pass (ns/v, mean):  COLD  WARM  TALL");
    say("  ground  _swp_stamp      %+5d %+5d %+5d",
        (int)res_t[0][T_GSTAMP].nsv - (int)res_t[0][T_GPASS].nsv,
        (int)res_t[1][T_GSTAMP].nsv - (int)res_t[1][T_GPASS].nsv,
        (int)res_t[2][T_GSTAMP].nsv - (int)res_t[2][T_GPASS].nsv);
    say("  models  _batch_stamp    %+5d %+5d %+5d",
        (int)res_t[0][T_MSTAMP].nsv - (int)res_t[0][T_MPASS].nsv,
        (int)res_t[1][T_MSTAMP].nsv - (int)res_t[1][T_MPASS].nsv,
        (int)res_t[2][T_MSTAMP].nsv - (int)res_t[2][T_MPASS].nsv);
    say("  defaults def1 - def0    %+5d %+5d %+5d",
        (int)res_t[0][T_DEF1].nsv - (int)res_t[0][T_DEF0].nsv,
        (int)res_t[1][T_DEF1].nsv - (int)res_t[1][T_DEF0].nsv,
        (int)res_t[2][T_DEF1].nsv - (int)res_t[2][T_DEF0].nsv);
    for (c = 0u; c < T_SETS; c++)
    {
        say("TA events %s: %s", sets[c].name, t_ta_ovf[c] ? "OVERFLOW (that set's rows void)" :
                                             t_ta_any[c] ? "events (see serial)" : "none");
        say("  ISP %lu STRIP %lu PARAM %lu OPB %lu ERR %lu QOVF %lu", TA_N(t_ta_n[c]));
    }
    say("send us a frame, mean: COLD def0 %u def1 %u  prim %u",
        res_t[0][T_DEF0].us, res_t[0][T_DEF1].us, res_t[0][T_PRIM].us);
    say("one console, one run: not kept until its ledger rows exist");

    p = pg_plot("T. stamp A/B (ns/vertex, mean)", "stage", "ns/v", 1);
    for (c = 0u; c < T_SETS; c++) {
        pg_series(p, sets[c].name);
        for (s = 0u; s < T_STAGES; s++) {
            if (c == 0u) pg_cat(p, t_short[s]);
            pg_point(p, (float)s, (float)res_t[c][s].nsv);
        }
    }
}

static int fault_done;
static void run_all(uint32_t *rev, uint32_t *sb) {
    unsigned s, c;

    sh4der_pvrx_revision(rev, sb);
    if (!fault_done) { fault_done = 1; sh4der_fault_init(&crumbs); }
    crc_init();
    build_scene();
    init_pvr();
    for (s = 0u; s < K_STAGES; s++) run_k(s, &res_k[s]);
    for (c = 0u; c < T_SETS; c++) {
        t_ta_any[c] = t_ta_ovf[c] = 0u;
        memset(t_ta_n[c], 0, sizeof t_ta_n[c]);
        for (s = 0u; s < T_STAGES; s++) run_t(c, s, &res_t[c][s]);
    }
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    if (tex_vram) { pvr_mem_free(tex_vram); tex_vram = NULL; }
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
        if (redraw) {
            pg_draw(page % pages, "SQB11 BYTES + STAMP A/B", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        prev = now;
        thd_sleep(16);
    }
    return 0;
}
