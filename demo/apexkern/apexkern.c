/* SH4DER-PVR spike: the mesh vertex loops timed on the console, to the tile accelerator and to RAM.
   demo/apexkern/apexkern.c (build: demo/apexkern/build.py)
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS.

   One textured grid of 32 triangle strips of 1,024 vertices (32,768 vertices) covers the
   screen. It is baked twice: as a ksma_mesh mesh (ksma_mesh.h) and as the 64-bit stream of
   ksma_mesh_ram.h. Each row times one way of sending 32,768 vertices, in nanoseconds a vertex:

     ta mesh big       ksma_mesh_send, the whole grid (1 MB of records: read from RAM, out of
                       the cache)
     ta meshr big      ksma_meshr_send_ta, the whole grid
     ta mesh small     ksma_mesh_send, one 256-vertex strip (8 KB, held in the cache) sent 128
                       times, each copy moved by its own matrix so the copies tile the screen
     ta meshr small    ksma_meshr_send_ta, the same
     ta raw            fixed records written from registers into the store queues, no reads and
                       no maths: the tile accelerator's own rate
     ta meshr big s6   ksma_meshr_send_ta, the whole grid, the header's strip length set to 6
     ta lit mesh big   ksma_mesh_send_lit (intensity form), the whole grid, one normal a record
     ta litr big       ksma_meshr_lit_send_ta, the whole grid lit in the same pass
     ta litr big s6    the same, the header's strip length set to 6
     ta lit mesh small ksma_mesh_send_lit, the small strip 128 times
     ta litr small     ksma_meshr_lit_send_ta, the small strip 128 times
     ram meshr big     ksma_meshr_send_ram, the whole grid into a RAM buffer, then waited for
     ram2 meshr big    ksma_meshr_send_ram2, the whole grid into two RAM buffers at once
     ram meshr small   ksma_meshr_send_ram, the small strip 128 times into one buffer
     ram2 meshr small  ksma_meshr_send_ram2, the same into two buffers
     ram raw           fixed records from registers into a RAM buffer: the bus's own rate
     ram c             ksma_meshr_send_c, the plain C form, into a cached buffer
     ram litr big      ksma_meshr_lit_send_ram, the whole grid into a RAM buffer
     ram litr small    ksma_meshr_lit_send_ram, the small strip 128 times

   The lit rows use a header in the PVR's intensity colour format: the light's colour is the
   header's face colour and each vertex carries a float intensity.

   The word checks, on the console: the RAM buffers written by the store-queue loops against the
   plain C form, word for word; the second buffer of the two-buffer loop against the first; and
   the C form against ksma_mesh_send_c within the bound of ksma_mesh_ram.h (x and y within
   2^-16 (|x| + 320 + 1), depth within 2^-18 of itself, the other words exact). The lit loop
   the same way against ksma_meshr_lit_send_c and ksma_mesh_send_lit, the intensity within
   LIT_TOL (the loop's FIPR against the C forms' plain sum).

   A result line per row goes out by printf through dcload, and screenshots as files
   (sh4der_netshot_files). The program then shuts the PVR down and returns from main. */

#include <kos.h>
#include "sh4der_reset.h"
#include <dc/sq.h>
#include <stdint.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_mesh_ram.h>
#include <ksma_mesh_ram_lit.h>

#include "sh4der_pvrx.h"
#include "sh4der_sqsend.h"
#include "sh4der_netload.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifndef KERN_TAG
#define KERN_TAG apexkern
#endif
#define KERN_TEXT_(x) #x
#define KERN_TEXT(x)  KERN_TEXT_(x)
#define SHOT_PREFIX   "/pc/j/dev/kosmos-scratch/pvr-shots/" KERN_TEXT(KERN_TAG) "-"

/* The grid */
#define STRIPS         32u
#define COLS           512u
#define ROWS           (STRIPS + 1u)
#define STRIP_VERTS    (2u * COLS)
#define N_VERTS        (STRIPS * STRIP_VERTS)
#define SRC_VERTS      (ROWS * COLS)
#define LIST_LEN       (STRIPS * (1u + STRIP_VERTS))
#define SCREEN_W       640.0f
#define SCREEN_H       480.0f
#define FOCAL          320.0f
#define INV_FOCAL      (1.0f / FOCAL)
#define CENTRE_X       320.0f
#define CENTRE_Y       240.0f
#define Z_NEAR         3.0f
#define Z_STEP         0.03f
#define COL_PX         (SCREEN_W / (float)(COLS - 1u))
#define ROW_PX         (SCREEN_H / (float)STRIPS)
#define U_STEP         0.0625f
#define V_STEP         0.5f

/* The small mesh: the first 128 columns of the first strip, sent 128 times */
#define SMALL_COLS     128u
#define SMALL_VERTS    (2u * SMALL_COLS)
#define SMALL_LIST_LEN (1u + SMALL_VERTS)
#define COPIES         (N_VERTS / SMALL_VERTS)
#define COPY_ACROSS    4u
#define COPY_DX_PX     ((float)SMALL_COLS * COL_PX)

/* The texture */
#define TEX_SIDE       64u
#define TEX_SQUARE     3u                /* log2 of the checker square's side */
#define TEX_LIGHT      0xffffu
#define TEX_DARK       0x4208u

/* The PVR */
#define VERTEX_BUF     (2560 * 1024)
#define OPB_OVERFLOW   8

/* The runs */
#define WARM_RUNS      2u
#define MEAS_RUNS      10u
#define LINE_TEXT      200u
#define REC_WORDS      8u
#define REC_BYTES      32u
#define OUT_BYTES      (N_VERTS * REC_BYTES)
#define RAW_ARGB       0xff808080u
#define RAW_XY         16.0f
#define RAW_Z          0.25f

/* The bound the C form keeps from ksma_mesh_send_c: 2^-16 and 2^-18 */
#define XY_REL         (1.0f / 65536.0f)
#define DEPTH_REL      (1.0f / 262144.0f)

/* The light: the surface's normals ripple across the grid, lit from the upper left */
#define LIT_WORD       6u
#define LIT_TOL        1.0e-5f
#define NRM_AMP        0.6f
#define NRM_FREQ_X     4.0f
#define NRM_FREQ_Y     3.0f
#define LIGHT_X        (-0.3f)
#define LIGHT_Y        0.4f
#define LIGHT_Z        (-0.866f)
#define LIGHT_KD       0.8f
#define LIGHT_AMB      0.2f
#define FACE_A         1.0f
#define FACE_R         1.0f
#define FACE_G         0.85f
#define FACE_B         0.6f
#define LIT_WORDS      (10u * (N_VERTS + 1u))
#define SMALL_LIT_WORDS (10u * (SMALL_VERTS + 1u))

typedef union {
    uint32_t u;
    float f;
} word_t;

static ksma_mesh_vtx_t src_vtx[SRC_VERTS] __attribute__((aligned(32)));
static uint16_t src_list[LIST_LEN] __attribute__((aligned(32)));
static uint16_t small_src_list[SMALL_LIST_LEN] __attribute__((aligned(32)));
static ksma_mesh_vtx_t mesh_vtx[N_VERTS] __attribute__((aligned(32)));
static uint16_t mesh_list[LIST_LEN] __attribute__((aligned(32)));
static ksma_mesh_vtx_t small_vtx[SMALL_VERTS] __attribute__((aligned(32)));
static uint16_t small_list[SMALL_LIST_LEN] __attribute__((aligned(32)));
static ksma_meshr_blk_t stream[N_VERTS + 1u];
static ksma_meshr_blk_t small_stream[SMALL_VERTS + 1u];
static uint32_t out_a[N_VERTS * REC_WORDS] __attribute__((aligned(64)));
static uint32_t out_b[N_VERTS * REC_WORDS] __attribute__((aligned(64)));
static uint32_t ref_c[N_VERTS * REC_WORDS] __attribute__((aligned(32)));
static uint32_t ref_mesh[N_VERTS * REC_WORDS] __attribute__((aligned(32)));
static uint16_t tex_texels[TEX_SIDE * TEX_SIDE] __attribute__((aligned(32)));
static shz_mat4x4_t copy_mv[COPIES];
static shz_mat4x4_t copy_pmv[COPIES];
static shz_mat4x4_t grid_pmv;
static shz_mat4x4_t copy_smv[COPIES];
static shz_mat4x4_t screen_mat;
static uint32_t lit_stream[LIT_WORDS] __attribute__((aligned(32)));
static uint32_t small_lit_stream[SMALL_LIT_WORDS] __attribute__((aligned(32)));
static float grid_nrm[N_VERTS][4] __attribute__((aligned(32)));
static float small_nrm[SMALL_VERTS][4] __attribute__((aligned(32)));
static ksma_mesh_light_t light;
static pvr_poly_hdr_t hdr __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr6 __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr_lit __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr_lit6 __attribute__((aligned(32)));
static ksma_mesh_t mesh;
static ksma_mesh_t small_mesh;
static ksma_mesh_view_t view;

static uint64_t now_ns(void) {
    return timer_ns_gettime64();
}

/* ---- the grid ---- */

static uint32_t grid_argb(uint32_t r, uint32_t c) {
    const uint32_t red = (r * 7u) & 0xffu;
    const uint32_t green = (c >> 1) & 0xffu;

    return 0xff000080u | (red << 16) | (green << 8);
}

/* Each grid point placed so that the projection (focal 320, centre 320, 240) puts column c at
   x = c * COL_PX and row r at y = r * ROW_PX, at a depth that grows down the screen. */
static void grid_build(void) {
    uint32_t r;
    uint32_t c;

    for (r = 0u; r < ROWS; r++) {
        const float z = Z_NEAR + (float)r * Z_STEP;
        const float sy = (float)r * ROW_PX;

        for (c = 0u; c < COLS; c++) {
            ksma_mesh_vtx_t *v = &src_vtx[r * COLS + c];
            const float sx = (float)c * COL_PX;

            v->x = (sx - CENTRE_X) * INV_FOCAL * z;
            v->y = (CENTRE_Y - sy) * INV_FOCAL * z;
            v->z = z;
            v->u = (float)c * U_STEP;
            v->v = (float)r * V_STEP;
            v->argb = grid_argb(r, c);
            v->cmd = 0u;
            v->spare = 0u;
        }
    }
}

/* Strip s runs along rows s and s + 1: top, bottom, top, bottom. */
static void list_build(void) {
    uint32_t at = 0u;
    uint32_t s;
    uint32_t c;

    for (s = 0u; s < STRIPS; s++) {
        src_list[at++] = (uint16_t)STRIP_VERTS;
        for (c = 0u; c < COLS; c++) {
            src_list[at++] = (uint16_t)(s * COLS + c);
            src_list[at++] = (uint16_t)((s + 1u) * COLS + c);
        }
    }
    small_src_list[0] = (uint16_t)SMALL_VERTS;
    for (c = 0u; c < SMALL_COLS; c++) {
        small_src_list[1u + 2u * c] = (uint16_t)c;
        small_src_list[2u + 2u * c] = (uint16_t)(COLS + c);
    }
}

static int bake_one(ksma_mesh_t *m, ksma_mesh_vtx_t *vtx, uint32_t vtx_cap, uint16_t *list,
                    const uint16_t *from, uint32_t len) {
    ksma_mesh_src_t s;

    s.vtx = src_vtx;
    s.vtx_count = SRC_VERTS;
    s.strips = from;
    s.strips_len = len;
    return ksma_mesh_bake(m, vtx, vtx_cap, list, len, &s, KSMA_MESH_STRIPS, &hdr);
}

static void view_build(void) {
    view.sx = FOCAL;
    view.sy = FOCAL;
    view.cx = CENTRE_X;
    view.cy = CENTRE_Y;
    view.zs = 1.0f;
    view.oargb = 0u;
}

/* The small strip's copies, four across and 32 down, as view matrices (copy_mv, for
   ksma_mesh) and with the projection folded in (copy_pmv, for ksma_mesh_ram). */
static void copies_build(void) {
    uint32_t k;

    ksma_screen_matrix(&screen_mat, &view);
    for (k = 0u; k < COPIES; k++) {
        const float dx = (float)(k % COPY_ACROSS) * COPY_DX_PX;
        const float dy = (float)(k / COPY_ACROSS) * ROW_PX;

        shz_xmtrx_init_translation(dx * INV_FOCAL * Z_NEAR, -dy * INV_FOCAL * Z_NEAR, 0.0f);
        shz_xmtrx_store_4x4(&copy_mv[k]);
        ksma_meshr_xmtrx_apply(&view);
        shz_xmtrx_store_4x4(&copy_pmv[k]);
        shz_xmtrx_load_apply_4x4(&screen_mat, &copy_mv[k]);
        shz_xmtrx_store_4x4(&copy_smv[k]);
    }
    shz_xmtrx_init_identity();
    ksma_meshr_xmtrx_apply(&view);
    shz_xmtrx_store_4x4(&grid_pmv);
}

/* A rippled surface's unit normal at each record's position, facing the eye (-z). */
static void normals_build(float (*nrm)[4], const ksma_mesh_vtx_t *vtx, uint32_t count) {
    uint32_t i;

    for (i = 0u; i < count; i++) {
        const float nx = NRM_AMP * shz_sinf(vtx[i].x * NRM_FREQ_X);
        const float ny = NRM_AMP * shz_cosf(vtx[i].y * NRM_FREQ_Y);
        const float inv_len = shz_inv_sqrtf(nx * nx + ny * ny + 1.0f);

        nrm[i][0] = nx * inv_len;
        nrm[i][1] = ny * inv_len;
        nrm[i][2] = -inv_len;
        nrm[i][3] = 0.0f;
    }
}

static int lit_build(void) {
    static const float dir[3] = { LIGHT_X, LIGHT_Y, LIGHT_Z };
    uint32_t n;
    uint32_t sn;

    normals_build(grid_nrm, mesh_vtx, N_VERTS);
    normals_build(small_nrm, small_vtx, SMALL_VERTS);
    ksma_mesh_light_make(&light, dir, LIGHT_KD, LIGHT_AMB);
    n = ksma_meshr_lit_bake(lit_stream, LIT_WORDS, &mesh, (const float (*)[4])grid_nrm);
    sn = ksma_meshr_lit_bake(small_lit_stream, SMALL_LIT_WORDS, &small_mesh,
                             (const float (*)[4])small_nrm);
    return n == N_VERTS && sn == SMALL_VERTS;
}

static int meshes_build(void) {
    uint32_t n;
    uint32_t sn;

    grid_build();
    list_build();
    view_build();
    if (!bake_one(&mesh, mesh_vtx, N_VERTS, mesh_list, src_list, LIST_LEN))
        return 0;
    if (!bake_one(&small_mesh, small_vtx, SMALL_VERTS, small_list, small_src_list,
                  SMALL_LIST_LEN))
        return 0;
    n = ksma_meshr_bake(stream, N_VERTS + 1u, &mesh, view.oargb);
    sn = ksma_meshr_bake(small_stream, SMALL_VERTS + 1u, &small_mesh, view.oargb);
    copies_build();
    return n == N_VERTS && sn == SMALL_VERTS && lit_build();
}

/* ---- the PVR ---- */

static void texture_build(pvr_ptr_t tex) {
    uint32_t y;
    uint32_t x;

    for (y = 0u; y < TEX_SIDE; y++) {
        for (x = 0u; x < TEX_SIDE; x++) {
            const uint32_t odd = ((x >> TEX_SQUARE) ^ (y >> TEX_SQUARE)) & 1u;

            tex_texels[y * TEX_SIDE + x] = odd ? TEX_LIGHT : TEX_DARK;
        }
    }
    pvr_txr_load(tex_texels, tex, sizeof tex_texels);
}

static void header_build(pvr_ptr_t tex) {
    pvr_poly_cxt_t cxt;
    const int fmt = PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, fmt, TEX_SIDE, TEX_SIDE, tex, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr, &cxt);
    hdr6 = hdr;
    hdr6.m0.strip_len = PVR_STRIP_LEN_6;
    hdr6.m0.auto_strip_len = true;      /* bit 23, group enable: the length counts only with it */

    cxt.fmt.color = PVR_CLRFMT_INTENSITY;
    pvr_poly_compile(&hdr_lit, &cxt);
    hdr_lit.a = FACE_A;
    hdr_lit.r = FACE_R;
    hdr_lit.g = FACE_G;
    hdr_lit.b = FACE_B;
    hdr_lit6 = hdr_lit;
    hdr_lit6.m0.strip_len = PVR_STRIP_LEN_6;
    hdr_lit6.m0.auto_strip_len = true;
}

static void pvr_start(void) {
    pvr_init_params_t p = {
        .opb_sizes = { PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0,
                       PVR_BINSIZE_0 },
        .vertex_buf_size = VERTEX_BUF,
        .dma_enabled = 0,
        .opb_overflow_count = OPB_OVERFLOW,
    };

    vid_set_mode(DM_640x480, PM_RGB565);
    pvr_init(&p);
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    pvr_set_bg_color(0.1f, 0.1f, 0.15f);
}

static void pvr_stop(pvr_ptr_t tex) {
    sh4der_pvrx_wait_idle();
    pvr_mem_free(tex);
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
}

/* ---- fixed records from registers: the store queues' own rate ---- */

static void raw_put(uint32_t *d, uint32_t cmd) {
    word_t xy;
    word_t z;

    xy.f = RAW_XY;
    z.f = RAW_Z;
    d[0] = cmd;
    d[1] = xy.u;
    d[2] = xy.u;
    d[3] = z.u;
    d[4] = 0u;
    d[5] = 0u;
    d[6] = RAW_ARGB;
    d[7] = 0u;
    __asm__ __volatile__("pref @%0" : : "r" (d) : "memory");
}

/* n records, each strip of STRIP_VERTS ended; ring: the two queues in turn (the tile
   accelerator), otherwise one after another (RAM). Returns the last address written. */
static uintptr_t raw_records(uintptr_t sq, uint32_t n, int ring) {
    uint32_t i;

    for (i = 0u; i < n; i++) {
        const int last = (i & (STRIP_VERTS - 1u)) == STRIP_VERTS - 1u;

        sq = ring ? (sq ^ REC_BYTES) : (sq + REC_BYTES);
        raw_put((uint32_t *)sq, last ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX);
    }
    return sq;
}

/* ---- the rows ---- */

enum {
    ROW_TA_MESH_BIG,
    ROW_TA_MESHR_BIG,
    ROW_TA_MESH_SMALL,
    ROW_TA_MESHR_SMALL,
    ROW_TA_RAW,
    ROW_TA_MESHR_BIG_S6,
    ROW_TA_LIT_MESH_BIG,
    ROW_TA_LITR_BIG,
    ROW_TA_LITR_BIG_S6,
    ROW_TA_LIT_MESH_SMALL,
    ROW_TA_LITR_SMALL,
    ROW_RAM_MESHR_BIG,
    ROW_RAM2_MESHR_BIG,
    ROW_RAM_MESHR_SMALL,
    ROW_RAM2_MESHR_SMALL,
    ROW_RAM_RAW,
    ROW_RAM_C,
    ROW_RAM_LITR_BIG,
    ROW_RAM_LITR_SMALL,
    N_ROWS
};

#define ROW_TA_LAST ROW_TA_LITR_SMALL

static const char *const row_name[N_ROWS] = {
    "ta mesh big",
    "ta meshr big",
    "ta mesh small",
    "ta meshr small",
    "ta raw",
    "ta meshr big s6",
    "ta lit mesh big",
    "ta litr big",
    "ta litr big s6",
    "ta lit mesh small",
    "ta litr small",
    "ram meshr big",
    "ram2 meshr big",
    "ram meshr small",
    "ram2 meshr small",
    "ram raw",
    "ram c",
    "ram litr big",
    "ram litr small",
};

typedef struct {
    uint64_t ns;
    uint64_t min_ns;
    uint64_t reg_ns;
    uint64_t rnd_ns;
    uint32_t runs;
} row_result_t;

#define ZERO_RESULT { 0u, 0u, 0u, 0u, 0u }

/* The vertices of one row's run into the tile accelerator's queues; returns the queue
   address after the last. */
static uint32_t ta_send(uint32_t row, uint32_t sq) {
    uintptr_t a = sq;
    uint32_t k;

    switch (row) {
    case ROW_TA_MESH_BIG:
        shz_xmtrx_init_identity();
        ksma_mesh_send(&mesh, &view, &a);
        return (uint32_t)a;
    case ROW_TA_MESHR_BIG:
    case ROW_TA_MESHR_BIG_S6:
        shz_xmtrx_load_4x4(&grid_pmv);
        ksma_meshr_send_ta(stream, N_VERTS, &sq);
        return sq;
    case ROW_TA_LIT_MESH_BIG:
        shz_xmtrx_load_4x4(&screen_mat);
        ksma_mesh_send_lit(&mesh, &view, (const float (*)[4])grid_nrm, &light,
                           KSMA_MESH_LIT_INTENSITY, &a, 1);
        return (uint32_t)a;
    case ROW_TA_LITR_BIG:
    case ROW_TA_LITR_BIG_S6:
        shz_xmtrx_load_4x4(&grid_pmv);
        ksma_meshr_lit_send_ta(lit_stream, N_VERTS, &light, &sq);
        return sq;
    case ROW_TA_LIT_MESH_SMALL:
        for (k = 0u; k < COPIES; k++) {
            shz_xmtrx_load_4x4(&copy_smv[k]);
            ksma_mesh_send_lit(&small_mesh, &view, (const float (*)[4])small_nrm, &light,
                               KSMA_MESH_LIT_INTENSITY, &a, 1);
        }
        return (uint32_t)a;
    case ROW_TA_LITR_SMALL:
        for (k = 0u; k < COPIES; k++) {
            shz_xmtrx_load_4x4(&copy_pmv[k]);
            ksma_meshr_lit_send_ta(small_lit_stream, SMALL_VERTS, &light, &sq);
        }
        return sq;
    case ROW_TA_MESH_SMALL:
        for (k = 0u; k < COPIES; k++) {
            shz_xmtrx_load_4x4(&copy_mv[k]);
            ksma_mesh_send(&small_mesh, &view, &a);
        }
        return (uint32_t)a;
    case ROW_TA_MESHR_SMALL:
        for (k = 0u; k < COPIES; k++) {
            shz_xmtrx_load_4x4(&copy_pmv[k]);
            ksma_meshr_send_ta(small_stream, SMALL_VERTS, &sq);
        }
        return sq;
    default:
        return (uint32_t)raw_records(a, N_VERTS, 1);
    }
}

/* The header a row's list starts with. */
static pvr_poly_hdr_t *row_hdr(uint32_t row) {
    switch (row) {
    case ROW_TA_MESHR_BIG_S6:
        return &hdr6;
    case ROW_TA_LIT_MESH_BIG:
    case ROW_TA_LITR_BIG:
    case ROW_TA_LIT_MESH_SMALL:
    case ROW_TA_LITR_SMALL:
        return &hdr_lit;
    case ROW_TA_LITR_BIG_S6:
        return &hdr_lit6;
    default:
        return &hdr;
    }
}

static uint64_t ta_run(uint32_t row, row_result_t *res, int measure) {
    pvr_stats_t st;
    uint32_t sq;
    uint64_t t0;
    uint64_t t1;

    sh4der_pvrx_wait_idle();
    sh4der_pvrx_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_hdr(sq, row_hdr(row));
    t0 = now_ns();
    sq = ta_send(row, sq);
    t1 = now_ns();
    sh4der_sqsend_end(sq);
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
    pvr_get_stats(&st);
    if (measure) {
        res->reg_ns += st.reg_last_time;
        res->rnd_ns += st.rnd_last_time;
    }
    return t1 - t0;
}

/* The vertices of one row's run into RAM, waited for until both queues have written. */
static uint64_t ram_run(uint32_t row) {
    uintptr_t a;
    uintptr_t b;
    uint64_t t0;
    uint64_t t1;
    uint32_t k;

    if (row == ROW_RAM_C) {
        shz_xmtrx_load_4x4(&grid_pmv);
        a = (uintptr_t)ref_c - REC_BYTES;
        t0 = now_ns();
        ksma_meshr_send_c(stream, N_VERTS, &a, KSMA_MESHR_LINEAR);
        return now_ns() - t0;
    }
    a = ksma_meshr_ram_begin(out_a);
    b = ksma_meshr_ram_addr(out_b);
    shz_xmtrx_load_4x4(&grid_pmv);
    t0 = now_ns();
    switch (row) {
    case ROW_RAM_MESHR_BIG:
        ksma_meshr_send_ram(stream, N_VERTS, &a);
        break;
    case ROW_RAM2_MESHR_BIG:
        ksma_meshr_send_ram2(stream, N_VERTS, &a, &b);
        break;
    case ROW_RAM_MESHR_SMALL:
        for (k = 0u; k < COPIES; k++) {
            ksma_meshr_send_ram(small_stream, SMALL_VERTS, &a);
        }
        break;
    case ROW_RAM2_MESHR_SMALL:
        for (k = 0u; k < COPIES; k++) {
            ksma_meshr_send_ram2(small_stream, SMALL_VERTS, &a, &b);
        }
        break;
    case ROW_RAM_LITR_BIG:
        ksma_meshr_lit_send_ram(lit_stream, N_VERTS, &light, &a);
        break;
    case ROW_RAM_LITR_SMALL:
        for (k = 0u; k < COPIES; k++) {
            ksma_meshr_lit_send_ram(small_lit_stream, SMALL_VERTS, &light, &a);
        }
        break;
    default:
        (void)raw_records(a, N_VERTS, 0);
        break;
    }
    ksma_meshr_ram_end();
    t1 = now_ns();
    return t1 - t0;
}

static void row_report(uint32_t row, const row_result_t *r) {
    const uint64_t per100 = r->ns * 100u / ((uint64_t)r->runs * N_VERTS);
    const uint64_t min100 = r->min_ns * 100u / N_VERTS;

    printf("apexkern row %-16s: %lu.%02lu ns/vtx (best %lu.%02lu), %lu us a run",
           row_name[row], (unsigned long)(per100 / 100u), (unsigned long)(per100 % 100u),
           (unsigned long)(min100 / 100u), (unsigned long)(min100 % 100u),
           (unsigned long)(r->ns / r->runs / 1000u));
    if (row <= ROW_TA_LAST) {
        printf(", ta list %lu us, render %lu us",
               (unsigned long)(r->reg_ns / r->runs / 1000u),
               (unsigned long)(r->rnd_ns / r->runs / 1000u));
    }
    printf("\n");
}

static void row_run(uint32_t row) {
    row_result_t res = ZERO_RESULT;
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t ta1;
    sh4der_pvrx_ta_t ta;
    uint32_t i;

    sh4der_pvrx_ta_errors(&ta0);
    for (i = 0u; i < WARM_RUNS + MEAS_RUNS; i++) {
        const int measure = i >= WARM_RUNS;
        const uint64_t ns = row <= ROW_TA_LAST ? ta_run(row, &res, measure) : ram_run(row);

        if (!measure)
            continue;
        res.min_ns = !res.runs || ns < res.min_ns ? ns : res.min_ns;
        res.ns += ns;
        res.runs++;
    }
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&ta1, &ta0, &ta);
    row_report(row, &res);
    if (sh4der_pvrx_ta_any(&ta)) {
        printf("apexkern ta %-16s: vbuf-full %lu, bins-full %lu, input-overflow %lu, "
               "input-error %lu\n", row_name[row],
               (unsigned long)ta.n[SH4DER_PVRX_TA_PARAM],
               (unsigned long)ta.n[SH4DER_PVRX_TA_OPB],
               (unsigned long)ta.n[SH4DER_PVRX_TA_INPUT_OVERFLOW],
               (unsigned long)ta.n[SH4DER_PVRX_TA_INPUT_ERR]);
    }
}

/* ---- the word checks ---- */

static float abs_of(float x) {
    return x < 0.0f ? -x : x;
}

/* 1 when word i of two records agrees: exactly, or for a lit record's intensity, within
   LIT_TOL. */
static int word_same(const uint32_t *got, const uint32_t *want, uint32_t i, int lit) {
    word_t g;
    word_t w;

    if (got[i] == want[i])
        return 1;
    if (!lit || i % REC_WORDS != LIT_WORD)
        return 0;
    g.u = got[i];
    w.u = want[i];
    return abs_of(g.f - w.f) <= LIT_TOL;
}

/* The words where the store-queue output `got` differs from the C form's. */
static uint32_t words_differ(const uint32_t *got, const uint32_t *want, uint32_t *first,
                             int lit) {
    uint32_t bad = 0u;
    uint32_t i;

    *first = 0xffffffffu;
    for (i = 0u; i < N_VERTS * REC_WORDS; i++) {
        if (!word_same(got, want, i, lit)) {
            if (!bad)
                *first = i;
            bad++;
        }
    }
    return bad;
}

/* Vertices of the C form outside the bound from ksma_mesh_send_c's (or ksma_mesh_send_lit's)
   words. */
static uint32_t outside_bound(int lit) {
    uint32_t bad = 0u;
    uint32_t k;

    for (k = 0u; k < N_VERTS; k++) {
        const uint32_t *g = &ref_c[k * REC_WORDS];
        const uint32_t *w = &ref_mesh[k * REC_WORDS];
        word_t gx = { g[1] };
        word_t gy = { g[2] };
        word_t gd = { g[3] };
        word_t wx = { w[1] };
        word_t wy = { w[2] };
        word_t wd = { w[3] };
        const float bx = (abs_of(wx.f) + CENTRE_X + 1.0f) * XY_REL;
        const float by = (abs_of(wy.f) + CENTRE_Y + 1.0f) * XY_REL;
        const int exact = g[0] == w[0] && g[4] == w[4] && g[5] == w[5]
                          && word_same(g, w, LIT_WORD, lit) && g[7] == w[7];
        const int near_x = abs_of(gx.f - wx.f) <= bx;
        const int near_y = abs_of(gy.f - wy.f) <= by;
        const int near_d = abs_of(gd.f - wd.f) <= wd.f * DEPTH_REL;

        if (!exact || !near_x || !near_y || !near_d)
            bad++;
    }
    return bad;
}

static void ram_out_clean(void) {
    dcache_inval_range((uintptr_t)out_a, OUT_BYTES);
    dcache_inval_range((uintptr_t)out_b, OUT_BYTES);
}

static void check_line(const char *what, uint32_t bad, uint32_t first, const uint32_t *got,
                       const uint32_t *want) {
    if (!bad) {
        printf("apexkern check %-28s: all %lu words the same\n", what,
               (unsigned long)(N_VERTS * REC_WORDS));
        return;
    }
    printf("apexkern check %-28s: %lu words differ, first at word %lu: %08lx, want %08lx\n",
           what, (unsigned long)bad, (unsigned long)first, (unsigned long)got[first],
           (unsigned long)want[first]);
}

static void word_checks(void) {
    uint32_t first;
    uint32_t bad;
    uintptr_t a;

    shz_xmtrx_init_identity();
    a = (uintptr_t)ref_mesh;
    ksma_mesh_send_c(&mesh, &view, &a, 0);
    (void)ram_run(ROW_RAM_C);
    bad = outside_bound(0);
    printf("apexkern check %-28s: %lu of %lu vertices outside the bound\n",
           "c form vs ksma_mesh_send_c", (unsigned long)bad, (unsigned long)N_VERTS);

    (void)ram_run(ROW_RAM_MESHR_BIG);
    ram_out_clean();
    bad = words_differ(out_a, ref_c, &first, 0);
    check_line("ram loop vs c form", bad, first, out_a, ref_c);

    (void)ram_run(ROW_RAM2_MESHR_BIG);
    ram_out_clean();
    bad = words_differ(out_a, ref_c, &first, 0);
    check_line("two-buffer loop, first", bad, first, out_a, ref_c);
    bad = words_differ(out_b, ref_c, &first, 0);
    check_line("two-buffer loop, second", bad, first, out_b, ref_c);
}

/* The lit loop into RAM against its C form, and the C form against ksma_mesh_send_lit. */
static void lit_checks(void) {
    uint32_t first;
    uint32_t bad;
    uintptr_t a;

    shz_xmtrx_load_4x4(&screen_mat);
    a = (uintptr_t)ref_mesh;
    ksma_mesh_send_lit(&mesh, &view, (const float (*)[4])grid_nrm, &light,
                       KSMA_MESH_LIT_INTENSITY, &a, 0);
    shz_xmtrx_load_4x4(&grid_pmv);
    a = (uintptr_t)ref_c - REC_BYTES;
    ksma_meshr_lit_send_c(lit_stream, N_VERTS, &light, &a, KSMA_MESHR_LINEAR);
    bad = outside_bound(1);
    printf("apexkern check %-28s: %lu of %lu vertices outside the bound\n",
           "lit c form vs send_lit", (unsigned long)bad, (unsigned long)N_VERTS);

    (void)ram_run(ROW_RAM_LITR_BIG);
    ram_out_clean();
    bad = words_differ(out_a, ref_c, &first, 1);
    check_line("lit ram loop vs lit c form", bad, first, out_a, ref_c);
}

/* ---- the screenshots ---- */

static void shot(uint32_t row, const char *name) {
    row_result_t res = ZERO_RESULT;

    (void)ta_run(row, &res, 0);
    vid_waitvbl();
    vid_waitvbl();
    sh4der_netshot(name);
}

int main(int argc, char **argv) {
    pvr_ptr_t tex;
    uint32_t row;

    (void)argc;
    (void)argv;
    sh4der_reset_install();
    printf("apexkern %s: %lu vertices a run, prefetch %lu blocks ahead\n", KERN_TEXT(KERN_TAG),
           (unsigned long)N_VERTS, (unsigned long)KSMA_MESHR_PREF_AHEAD);
    if (!meshes_build()) {
        printf("apexkern: the bake failed\n");
        return 0;
    }
    dcache_purge_range((uintptr_t)out_a, OUT_BYTES);
    dcache_purge_range((uintptr_t)out_b, OUT_BYTES);
    pvr_start();
    sh4der_netshot_files(SHOT_PREFIX);
    tex = pvr_mem_malloc(sizeof tex_texels);
    texture_build(tex);
    header_build(tex);
    word_checks();
    lit_checks();
    for (row = 0u; row < N_ROWS; row++)
        row_run(row);
    shot(ROW_TA_MESH_BIG, "mesh");
    shot(ROW_TA_MESHR_BIG, "meshr");
    shot(ROW_TA_MESHR_SMALL, "meshr-small");
    shot(ROW_TA_LIT_MESH_BIG, "lit-mesh");
    shot(ROW_TA_LITR_BIG, "litr");
    shot(ROW_TA_LITR_SMALL, "litr-small");
    pvr_stop(tex);
    printf("apexkern done\n");
    return 0;
}
