/* SH4DER-PVR: console test of the tile accelerator feeder (include/sh4der_apexfeed.h)

   feedtest.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../../LICENSE.

   Builds one opaque list of 32,768 textured vertices in RAM (a header and 32 strips of 1,024
   vertices, the same scene as apexfeed.c), writes it back once, and then:
     1. checks that the feeder refuses a misaligned or empty send, a send while a store-queue
        run is open, a send while paused, and a send or store-queue run while a send runs;
     2. draws the list four ways, 2 warm-up and 12 measured frames each:
          whole    one send of the whole buffer, polled with a spin between polls;
          pieces   four sends one after the other, as a band renderer would;
          sq+dma   the first half by store queue, the rest by the feeder, in one list;
          sq       the whole buffer by store queue, for comparison;
     3. prints, per way, the send time a vertex, the TA's time to the end of the list, the
        render time and the vertex buffer used (it must be the same every way), and takes a
        screenshot (sh4der_netshot_files) of each.
   It then shuts the feeder, puts the PVR down and returns from main, so the console goes back
   to dcload-ip. */

#include <kos.h>
#include <dc/sq.h>
#include <stdint.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>

#include "sh4der_apexfeed.h"
#include "sh4der_dense.h"
#include "sh4der_pvrx.h"
#include "sh4der_netload.h"
#include "sh4der_reset.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifndef FEED_TAG
#define FEED_TAG feedtest
#endif
#define FEED_TEXT_(x) #x
#define FEED_TEXT(x)  FEED_TEXT_(x)
#define SHOT_PREFIX   "/pc/j/dev/kosmos-scratch/pvr-shots/" FEED_TEXT(FEED_TAG) "-"

/* ---- the scene ---- */

#define STRIPS         32u
#define COLS           512u
#define STRIP_VERTS    (2u * COLS)
#define STRIP_LAST     (STRIP_VERTS - 1u)
#define STRIP_SHIFT    10u                      /* log2 of STRIP_VERTS */
#define N_VERTS        (STRIPS * STRIP_VERTS)
#define N_RECORDS      (N_VERTS + 1u)           /* the header, then the vertices */
#define REC_WORDS      SH4DER_APEXFEED_RECORD_WORDS
#define REC_BYTES      SH4DER_APEXFEED_RECORD
#define FEED_BYTES     (N_RECORDS * REC_BYTES)
#define SCREEN_W       640.0f
#define SCREEN_H       480.0f
#define VERTEX_Z       0.5f
#define U_PER_COL      0.0625f
#define TEX_SIDE       64u
#define TEX_SQUARE     3u                       /* log2 of the checker square's side */
#define CMD_EOL_BIT    0x10000000u              /* PVR_CMD_VERTEX | this = PVR_CMD_VERTEX_EOL */

/* ---- the frames ---- */

#define WARM_FRAMES    2u
#define MEAS_FRAMES    12u
#define PIECES         4u
#define PIECE_RECORDS  (N_RECORDS / PIECES)     /* the last piece takes the rest */
#define SQ_RECORDS     (N_RECORDS / 2u)         /* the store-queue half of the sq+dma way */
#define VERTEX_BUF     (2560 * 1024)
#define OPB_OVERFLOW   8
#define WAIT_US        200000u                  /* a send slower than this has failed */
#define PAUSE_US       1000u

static uint32_t src_rec[N_RECORDS * REC_WORDS] __attribute__((aligned(32)));
static uint16_t tex_texels[TEX_SIDE * TEX_SIDE] __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr __attribute__((aligned(32)));

static uint32_t col_x[COLS];
static uint32_t col_u[COLS];
static uint32_t row_y[STRIPS + 1u];
static uint32_t row_argb[STRIPS];
static uint32_t side_v[2];

static uint32_t checks_bad;

static uint32_t float_bits(float f) {
    union {
        float f;
        uint32_t u;
    } v;

    v.f = f;
    return v.u;
}

static void tables_build(void) {
    const float dx = SCREEN_W * shz_invf((float)(COLS - 1u));
    const float dy = SCREEN_H * shz_invf((float)STRIPS);
    uint32_t i;

    for (i = 0u; i < COLS; i++) {
        col_x[i] = float_bits((float)i * dx);
        col_u[i] = float_bits((float)i * U_PER_COL);
    }
    for (i = 0u; i <= STRIPS; i++)
        row_y[i] = float_bits((float)i * dy);
    for (i = 0u; i < STRIPS; i++) {
        const uint32_t red = (i * 8u) & 0xffu;
        const uint32_t green = 0xffu - red;

        row_argb[i] = 0xff000000u | (red << 16) | (green << 8) | 0x80u;
    }
    side_v[0] = float_bits(0.0f);
    side_v[1] = float_bits(1.0f);
}

/* Vertex v of the frame: strip v / 1024, column (v % 1024) / 2, top row when even. */
static void vertex_put(uint32_t v, uint32_t *w) {
    const uint32_t strip = v >> STRIP_SHIFT;
    const uint32_t k = v & STRIP_LAST;
    const uint32_t col = k >> 1;
    const uint32_t lower = k & 1u;

    w[0] = PVR_CMD_VERTEX | ((uint32_t)(k == STRIP_LAST) * CMD_EOL_BIT);
    w[1] = col_x[col];
    w[2] = row_y[strip + lower];
    w[3] = float_bits(VERTEX_Z);
    w[4] = col_u[col];
    w[5] = side_v[lower];
    w[6] = row_argb[strip];
    w[7] = 0u;
}

static void texture_build(pvr_ptr_t tex) {
    uint32_t y;
    uint32_t x;

    for (y = 0u; y < TEX_SIDE; y++)
        for (x = 0u; x < TEX_SIDE; x++) {
            const uint32_t odd = ((x >> TEX_SQUARE) ^ (y >> TEX_SQUARE)) & 1u;

            tex_texels[y * TEX_SIDE + x] = odd ? 0xffffu : 0x4208u;
        }
    pvr_txr_load(tex_texels, tex, sizeof tex_texels);
}

/* The records once: the header through the feeder's aliasing copy, then the vertices, then
   one write-back. */
static int records_build(pvr_ptr_t tex) {
    pvr_poly_cxt_t cxt;
    const int fmt = PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED;
    uint32_t v;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, fmt, TEX_SIDE, TEX_SIDE, tex, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr, &cxt);
    sh4der_dense_strip6(&hdr);
    sh4der_apexfeed_put_header(src_rec, &hdr);
    for (v = 0u; v < N_VERTS; v++)
        vertex_put(v, src_rec + (v + 1u) * REC_WORDS);
    return sh4der_apexfeed_wback(src_rec, FEED_BYTES);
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

static void check(const char *what, int got, int want) {
    const int ok = got == want;

    checks_bad += !ok;
    printf("feedtest check %-28s: got %d, want %d, %s\n", what, got, want, ok ? "ok" : "BAD");
}

/* ---- the refusals ---- */

static void refusal_checks(void) {
    const uint8_t *bytes = (const uint8_t *)src_rec;

    check("misaligned send", sh4der_apexfeed_send(bytes + 4, REC_BYTES),
          SH4DER_APEXFEED_ERR_ALIGN);
    check("empty send", sh4der_apexfeed_send(src_rec, 0u), SH4DER_APEXFEED_ERR_ALIGN);
    check("sq run opens", sh4der_apexfeed_sq_begin(), SH4DER_APEXFEED_OK);
    check("send with sq run open", sh4der_apexfeed_send(src_rec, REC_BYTES),
          SH4DER_APEXFEED_ERR_SQ_OPEN);
    sh4der_apexfeed_sq_end();
    check("pause", sh4der_apexfeed_pause(PAUSE_US), SH4DER_APEXFEED_OK);
    check("send while paused", sh4der_apexfeed_send(src_rec, REC_BYTES),
          SH4DER_APEXFEED_ERR_PAUSED);
    sh4der_apexfeed_resume();
}

/* ---- the ways of sending ---- */

enum {
    WAY_WHOLE,
    WAY_PIECES,
    WAY_SQ_DMA,
    WAY_SQ,
    N_WAYS
};

static const char *const way_name[N_WAYS] = { "whole", "pieces", "sq+dma", "sq" };


/* Checks that a second send and a store-queue run are refused while a send runs. An emulator
   may end the send at once; then nothing is checked. */
static void running_checks(const uint32_t *src) {
    int rc;

    if (sh4der_apexfeed_poll() != SH4DER_APEXFEED_BUSY) {
        printf("feedtest running checks skipped: the send had already ended\n");
        return;
    }
    check("second send while running", sh4der_apexfeed_send(src, REC_BYTES),
          SH4DER_APEXFEED_ERR_RUNNING);
    rc = sh4der_apexfeed_sq_begin();
    if (rc == SH4DER_APEXFEED_OK)
        sh4der_apexfeed_sq_end();
    check("sq run while running", rc, SH4DER_APEXFEED_ERR_RUNNING);
}

/* One send waited for with a spin between polls; on `probe` it also runs the checks above. */
static int feeder_send(const uint32_t *src, uint32_t records, int probe) {
    int rc = sh4der_apexfeed_send(src, records * REC_BYTES);

    if (rc != SH4DER_APEXFEED_OK) {
        printf("feedtest send refused: %d\n", rc);
        return 0;
    }
    if (probe)
        running_checks(src);
    rc = sh4der_apexfeed_wait(WAIT_US);
    if (rc != SH4DER_APEXFEED_OK) {
        printf("feedtest send failed: %d\n", rc);
        return 0;
    }
    return 1;
}

static void sq_send(const uint32_t *src, uint32_t records) {
    uint32_t *d = SQ_MASK_DEST(PVR_TA_INPUT);

    shz_sq_memcpy32(d, src, records * REC_BYTES);
    sq_wait();
}

static int pieces_send(void) {
    uint32_t first = 0u;
    uint32_t p;

    for (p = 0u; p < PIECES; p++) {
        const uint32_t n = p + 1u < PIECES ? PIECE_RECORDS : N_RECORDS - first;

        if (!feeder_send(src_rec + first * REC_WORDS, n, 0))
            return 0;
        first += n;
    }
    return 1;
}

static int sq_part_send(uint32_t records) {
    const int rc = sh4der_apexfeed_sq_begin();

    if (rc != SH4DER_APEXFEED_OK) {
        printf("feedtest sq run refused: %d\n", rc);
        return 0;
    }
    sq_send(src_rec, records);
    sh4der_apexfeed_sq_end();
    return 1;
}

static int way_send(uint32_t way, int probe, uint64_t *ns) {
    const uint64_t t0 = timer_ns_gettime64();
    int ok;

    if (way == WAY_WHOLE)
        ok = feeder_send(src_rec, N_RECORDS, probe);
    else if (way == WAY_PIECES)
        ok = pieces_send();
    else if (way == WAY_SQ_DMA)
        ok = sq_part_send(SQ_RECORDS)
             && feeder_send(src_rec + SQ_RECORDS * REC_WORDS, N_RECORDS - SQ_RECORDS, 0);
    else
        ok = sq_part_send(N_RECORDS);
    *ns = timer_ns_gettime64() - t0;
    return ok;
}

typedef struct {
    uint64_t send_ns;
    uint64_t reg_ns;
    uint64_t rnd_ns;
    uint32_t vbuf;
    uint32_t vbuf_changed;
    uint32_t frames;
    uint32_t failed;
} SH4DER_APEXFEED_ALIGN8 way_result_t;

/* One frame: the list sent the way given, then waited for. */
static int frame_run(uint32_t way, int probe, int measure, way_result_t *res) {
    uint64_t ns = 0u;
    pvr_stats_t st;
    int ok;

    sh4der_pvrx_wait_idle();
    sh4der_pvrx_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ok = way_send(way, probe, &ns);
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
    pvr_get_stats(&st);
    if (!ok) {
        res->failed++;
        return 0;
    }
    if (!measure)
        return 1;
    if (res->frames && res->vbuf != (uint32_t)st.vtx_buffer_used)
        res->vbuf_changed++;
    res->vbuf = (uint32_t)st.vtx_buffer_used;
    res->send_ns += ns;
    res->reg_ns += st.reg_last_time;
    res->rnd_ns += st.rnd_last_time;
    res->frames++;
    return 1;
}

static uint32_t first_vbuf;

static void way_report(uint32_t way, const way_result_t *res) {
    const uint64_t n = res->frames ? res->frames : 1u;
    const uint32_t per10 = (uint32_t)(res->send_ns * 10u / n / N_VERTS);

    printf("feedtest way %-7s: send %lu.%lu ns/vtx, ta list done %lu us, render %lu us, "
           "vbuf %lu%s; frames %lu, failed %lu\n",
           way_name[way], (unsigned long)(per10 / 10u), (unsigned long)(per10 % 10u),
           (unsigned long)(res->reg_ns / n / 1000u), (unsigned long)(res->rnd_ns / n / 1000u),
           (unsigned long)res->vbuf, res->vbuf_changed ? " CHANGED" : "",
           (unsigned long)res->frames, (unsigned long)res->failed);
    if (!first_vbuf)
        first_vbuf = res->vbuf;
    checks_bad += res->vbuf != first_vbuf || res->vbuf_changed || res->failed;
}

static void ta_line(const char *way, const sh4der_pvrx_ta_t *t) {
    printf("feedtest ta %-7s: vbuf-full %lu, bins-full %lu, input-overflow %lu, "
           "input-error %lu\n",
           way, (unsigned long)t->n[SH4DER_PVRX_TA_PARAM],
           (unsigned long)t->n[SH4DER_PVRX_TA_OPB],
           (unsigned long)t->n[SH4DER_PVRX_TA_INPUT_OVERFLOW],
           (unsigned long)t->n[SH4DER_PVRX_TA_INPUT_ERR]);
}

/* 0 when a frame failed: the TA may be wedged, so no more ways are run. */
static int way_run(uint32_t way) {
    way_result_t res __attribute__((aligned(8)));
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t ta1;
    sh4der_pvrx_ta_t ta;
    uint32_t f;

    shz_memset8(&res, 0u, sizeof res);
    sh4der_pvrx_ta_errors(&ta0);
    for (f = 0u; f < WARM_FRAMES + MEAS_FRAMES; f++)
        if (!frame_run(way, f == 0u, f >= WARM_FRAMES, &res))
            break;
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&ta1, &ta0, &ta);
    way_report(way, &res);
    if (sh4der_pvrx_ta_any(&ta)) {
        ta_line(way_name[way], &ta);
        checks_bad++;
    }
    if (res.failed)
        return 0;
    vid_waitvbl();
    vid_waitvbl();
    sh4der_netshot(way_name[way]);
    return 1;
}

static void stats_line(void) {
    sh4der_apexfeed_stats_t st;

    sh4der_apexfeed_stats(&st);
    printf("feedtest stats: sends %lu, bytes %lu, failed %lu, refused %lu\n",
           (unsigned long)st.sends, (unsigned long)st.bytes, (unsigned long)st.failed,
           (unsigned long)st.refused);
}

int main(int argc, char **argv) {
    pvr_ptr_t tex;
    uint32_t way;
    int rc;

    (void)argc;
    (void)argv;
    sh4der_reset_install();
    printf("feedtest %s: %lu vertices, %lu bytes a frame\n", FEED_TEXT(FEED_TAG),
           (unsigned long)N_VERTS, (unsigned long)FEED_BYTES);
    pvr_start();
    sh4der_netshot_files(SHOT_PREFIX);
    tex = pvr_mem_malloc(sizeof tex_texels);
    texture_build(tex);
    tables_build();
    check("write-back", records_build(tex), SH4DER_APEXFEED_OK);
    printf("feedtest header word 0: %08lx\n", (unsigned long)src_rec[0]);
    rc = sh4der_apexfeed_init();
    check("init", rc, SH4DER_APEXFEED_OK);
    if (rc == SH4DER_APEXFEED_OK) {
        refusal_checks();
        for (way = 0u; way < N_WAYS; way++)
            if (!way_run(way))
                break;
        stats_line();
        check("shutdown", sh4der_apexfeed_shutdown(), SH4DER_APEXFEED_OK);
    }
    pvr_stop(tex);
    printf("feedtest %s: %lu checks bad\n", checks_bad ? "FAIL" : "PASS",
           (unsigned long)checks_bad);
    printf("feedtest done\n");
    return 0;
}
