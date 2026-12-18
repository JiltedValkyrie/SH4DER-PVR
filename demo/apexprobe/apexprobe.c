/* SH4DER-PVR probe: what the tile accelerator and the pixel stages cost on a real console

   demo/apexprobe/apexprobe.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS, and the screenshot code in
   tools/netload/sh4der_netload.c

   What it does. Each case of apexprobe_cases.h is built once into RAM as the exact 32-byte
   records the tile accelerator (TA) takes, then sent to the TA in the opaque list for a run of
   frames by one store-queue copy (shz_sq_memcpy32), with nothing else running: every frame
   waits until the last render is done before the next one starts. For each case it prints one
   line, averaged over the measured frames:

   - send: the SH-4's time to push the records into the TA. The TA's input stalls the store
     queues when it is full, so a slow TA shows here.
   - ta: from the first record to the TA's end-of-list interrupt for the opaque list.
   - tail: from the last record to that interrupt (what the TA still had to do).
   - render: the pixel stages' time for the frame (KallistiOS's render timer).
   - param: bytes the TA wrote to the parameter buffer, and the spare tile-list blocks it took.

   Then, in order:
   1. A copy of every case's first 1 KB of parameter buffer, and for the cases marked `dump`
      the TA's 600 object-list pointer registers and the tile lists, as files on the PC.
   2. Reference copies of the same bytes with the same store-queue routine: into video memory
      through the TA's texture path (the TA's input, no binning), and into main RAM.
   3. The tile-list check: four cases again with 16-word and 8-word tile bins.
   4. Register checks: the cases again with other values in FPU_PARAM_CFG (how the pixel
      stages read the tile lists), FPU_CULL_VAL (the smallest triangle the pixel stages draw)
      and SDRAM_ARB_CFG (who wins video memory), each put back after; and the base case with
      the next frame sent while the last one renders.
   It then shuts down what it started and returns from main. No button is pressed.

   Run: start dc-tool-ip from D:\ with -t <console address> -x <elf>, output to a log on J:.
   Files: J:\dev\kosmos-scratch\apex\results\probe-*.bin, screenshots in
   J:\dev\kosmos-scratch\pvr-shots\apexprobe-*.raw
*/

#include <kos.h>
#include "sh4der_reset.h"
#include <dc/asic.h>
#include <dc/pvr.h>
#include <dc/sq.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_sqsend.h>

#include "sh4der_netload.h"
#include "sh4der_pvrx.h"
#include "apexprobe_cases.h"

#define SHOT_PREFIX       "/pc/j/dev/kosmos-scratch/pvr-shots/apexprobe-"
#define FILE_PREFIX       "/pc/j/dev/kosmos-scratch/apex/results/probe-"
#define PATH_MAX_CHARS    128u
#define FILE_PIECE        4096u

#define STREAM_BYTES      (2400u * 1024u)
#define STREAM_WORDS      (STREAM_BYTES / 4u)
#define VERTEX_BUF_BYTES  (2560u * 1024u)
#define WARM_FRAMES       3u
#define MEAS_FRAMES       16u
#define REF_RUNS          8u
#define TILES             (APX_TILES_X * APX_TILES_Y)

#define TXR_SIDE          32u
#define TXR_BYTES         (TXR_SIDE * TXR_SIDE * 2u)
#define VRAM_SCRATCH      (128u * 1024u)
#define VRAM_SLACK        (16u * 1024u)  /* the video memory allocator's own overhead */
#define VRAM_BANK         0x400000u      /* pvr_init puts each buffer set in one 4 MB bank */
#define TILE_MATRIX_HEADER 0x48u
#define TILE_MATRIX_BYTES ((6u + 6u * TILES) * 4u)
#define FRAME_BYTES       (640u * 480u * 2u)
#define TA_TEX_PATH       0x11000000u    /* the TA's path into 64-bit video memory */
#define SQ_TA_BASE        0xe0000000u    /* the store-queue area, pointed at the TA input */

#define OLP_REG           0x0600u        /* TA_OL_POINTERS: one word a tile, 40 x 15 */
#define OLP_WORDS         600u
#define PARAM_DUMP        1024u
#define OPB_DUMP_SPARE    (64u * 1024u)  /* spare-block bytes saved after the tile bins */
#define DMA_TIMEOUT_US    200000u

#define REG_FPU_CULL_VAL  0x0078u
#define REG_FPU_PARAM_CFG 0x007cu
#define REG_SDRAM_ARB_CFG 0x00a4u
#define PARAM_CFG_KOS     0x0027df77u    /* what pvr_init writes */
#define CULL_HALF_PIXEL   0x3f000000u    /* 0.5f: drops triangles under half a pixel's area */
#define ARB_OVERRIDE_ISP  ((0xau << 18) | (1u << 16))   /* ISP parameters first */
#define ARB_LOW_MASK      0x0000ffffu

#ifndef APEXPROBE_SET
#define APEXPROBE_SET     1              /* which case table runs: build with -DAPEXPROBE_SET=2 */
#endif

#if APEXPROBE_SET == 2
#define CASES             apx_cases_set2
#define CASE_COUNT        APX_CASES_SET2
#else
#define CASES             apx_cases_set1
#define CASE_COUNT        APX_CASES_SET1
#endif

#define BG_R              0.05f
#define BG_G              0.05f
#define BG_B              0.10f

/* A pvr_init layout: the opaque list's bin size and its spare blocks. */
typedef struct {
    const char *name;
    int bin;
    uint32_t bin_words;
    int spare_sets;
} layout_t;

static const layout_t layouts[] = {
    { "bins32", PVR_BINSIZE_32, 32u, 10 },
    { "bins16", PVR_BINSIZE_16, 16u, 21 },
    { "bins8", PVR_BINSIZE_8, 8u, 43 },
};

/* What the TA's end-of-list interrupt saw. */
typedef struct {
    volatile uint64_t done_ns;
    volatile uint32_t opb_pos;
    volatile uint32_t ol_base;
    volatile uint32_t isp_base;
    volatile uint32_t isp_pos;
    volatile uint32_t want_olp;
} watch_t;

/* One case's figures, summed over the measured frames. */
typedef struct {
    uint64_t send_ns;
    uint64_t ta_ns;
    uint64_t tail_ns;
    uint64_t render_ns;
    uint32_t render_min;
    uint32_t render_max;
    uint32_t frames;
    uint32_t sends;
    uint32_t missed;
    uint32_t param_bytes;
    uint32_t spare_bytes;
    uint32_t ta_events;
    int overflow;
} __attribute__((aligned(8))) result_t;   /* shz_memset8 clears it with 8-byte stores */

/* A header, as KallistiOS compiles it and as eight words. */
typedef union {
    pvr_poly_hdr_t hdr;
    uint32_t words[APX_RECORD_WORDS];
} hdr_words_t;

/* Results live here, not on the stack: the SH-4 stack is only 4-byte aligned. */
static result_t case_result;
static result_t dump_result;
static watch_t watch;
static asic_evt_handler_entry_t op_prev;
static uint32_t olp_words[OLP_WORDS] __attribute__((aligned(32)));
static uint32_t hdrs[APX_FMTS][APX_RECORD_WORDS];
static uint16_t txr_src[TXR_SIDE * TXR_SIDE] __attribute__((aligned(32)));
static uint32_t *stream;
static uint32_t *ram_sink;
static uint8_t *dump_buf;
static pvr_ptr_t txr;
static pvr_ptr_t vram_scratch;
static const layout_t *layout;
static int failures;

/* ---- the end-of-list watch ---- */

/* Runs in the interrupt before KallistiOS's own handler, which may start the render and
   switch the TA to the other buffer set: the registers still describe the list just done. */
static void op_done_evt(uint32_t code, void *data) {
    uint32_t i;

    watch.done_ns = timer_ns_gettime64();
    watch.opb_pos = PVR_GET(PVR_TA_OPB_POS);
    watch.ol_base = PVR_GET(PVR_TA_OPB_START);
    watch.isp_base = PVR_GET(PVR_TA_VERTBUF_START);
    watch.isp_pos = PVR_GET(PVR_TA_VERTBUF_POS);
    if (watch.want_olp) {
        for (i = 0u; i < OLP_WORDS; i++)
            olp_words[i] = PVR_GET(OLP_REG + 4u * i);
        watch.want_olp = 0u;
    }
    (void)data;
    if (op_prev.hdl)
        op_prev.hdl(code, op_prev.data);
}

static void watch_hook(int on) {
    if (on)
        op_prev = asic_evt_set_handler(ASIC_EVT_PVR_OPAQUEDONE, op_done_evt, NULL);
    else
        asic_evt_set_handler(ASIC_EVT_PVR_OPAQUEDONE, op_prev.hdl, op_prev.data);
}

/* ---- set-up ---- */

/* A 32 x 32 checker, twiddled order does not matter for a checker of 4 x 4 cells. */
static void texture_build(void) {
    uint32_t i;

    for (i = 0u; i < TXR_SIDE * TXR_SIDE; i++)
        txr_src[i] = ((i >> 4) ^ (i >> 8)) & 1u ? 0xffffu : 0x8410u;
}

static void hdr_take(hdr_words_t *h, uint32_t *out) {
    uint32_t k;

    for (k = 0u; k < APX_RECORD_WORDS; k++)
        out[k] = h->words[k];
}

/* The compiled header of every format, opaque, culling off, nearest filtering. */
static void headers_compile(void) {
    const int fmt = PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED;
    pvr_poly_cxt_t cxt;
    pvr_sprite_cxt_t scxt;
    hdr_words_t h;
    unsigned f;

    for (f = 0u; f < APX_FMTS; f++) {
        if (f == APX_FMT_SPRITE) {
            pvr_sprite_cxt_txr(&scxt, PVR_LIST_OP_POLY, fmt, TXR_SIDE, TXR_SIDE, txr,
                               PVR_FILTER_NONE);
            scxt.gen.culling = PVR_CULLING_NONE;
            pvr_sprite_compile(&h.hdr, &scxt);
            h.hdr.argb = 0xffffffffu;
            h.hdr.oargb = 0u;
            hdr_take(&h, hdrs[f]);
            continue;
        }
        if (f == APX_FMT_COL || f == APX_FMT_INT)
            pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
        else
            pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, fmt, TXR_SIDE, TXR_SIDE, txr,
                             PVR_FILTER_NONE);
        cxt.gen.culling = PVR_CULLING_NONE;
        if (f == APX_FMT_TEXOFS)
            cxt.gen.specular = true;
        if (f == APX_FMT_TEX16)
            cxt.fmt.uv = true;
        if (f == APX_FMT_INT || f == APX_FMT_TEXINT)
            cxt.fmt.color = PVR_CLRFMT_INTENSITY;
        pvr_poly_compile(&h.hdr, &cxt);
        if (f == APX_FMT_INT || f == APX_FMT_TEXINT) {
            h.hdr.a = 1.0f;
            h.hdr.r = 1.0f;
            h.hdr.g = 1.0f;
            h.hdr.b = 1.0f;
        }
        hdr_take(&h, hdrs[f]);
    }
}

static int pvr_is_up;

/* Undoes pvr_up: waits for the last render, removes the hooks, shuts the PVR down. Does
   nothing when the PVR is not up. */
static void pvr_down(void) {
    if (!pvr_is_up)
        return;
    pvr_is_up = 0;
    sh4der_pvrx_wait_idle();
    watch_hook(0);
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
}

static uint32_t align128(uint32_t bytes) {
    return (bytes + 127u) & ~127u;
}

/* The video memory left for textures with layout l, worked out the way pvr_init lays out each
   buffer set in one 4 MB bank: vertices, tile bins with their spare sets, tile matrix, frame.
   0 when a set does not fit its bank (pvr_init would overlap the sets). */
static uint32_t layout_texture_bytes(const layout_t *l) {
    uint32_t set = align128(VERTEX_BUF_BYTES);

    set += TILES * l->bin_words * 4u * (1u + (uint32_t)l->spare_sets);
    set = align128(set) + TILE_MATRIX_HEADER + TILE_MATRIX_BYTES;
    set = align128(align128(set) + FRAME_BYTES);
    return set <= VRAM_BANK ? 2u * (VRAM_BANK - set) : 0u;
}

/* pvr_init with layout l, the hooks, the texture and the headers. 1 ready. Anything else: the
   PVR is not up (a later failure shuts it down again). */
static int pvr_up(const layout_t *l) {
    pvr_init_params_t params = {
        .opb_sizes = { l->bin, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0 },
        .vertex_buf_size = VERTEX_BUF_BYTES,
        .opb_overflow_count = l->spare_sets
    };
    const uint32_t texture_bytes = layout_texture_bytes(l);

    if (texture_bytes < TXR_BYTES + VRAM_SCRATCH + VRAM_SLACK) {
        printf("apexprobe: layout %s leaves %lu B of video memory, too little\n", l->name,
               (unsigned long)texture_bytes);
        return -1;
    }
    if (pvr_init(&params) != 0) {
        printf("apexprobe: pvr_init FAILED for %s\n", l->name);
        return -1;
    }
    pvr_is_up = 1;
    layout = l;
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    watch_hook(1);
    pvr_set_bg_color(BG_R, BG_G, BG_B);
    txr = pvr_mem_malloc(TXR_BYTES);
    vram_scratch = pvr_mem_malloc(VRAM_SCRATCH);
    if (!txr || !vram_scratch) {
        printf("apexprobe: no video memory for the texture or the scratch area\n");
        pvr_down();
        return 0;
    }
    pvr_txr_load(txr_src, txr, TXR_BYTES);
    headers_compile();
    printf("apexprobe: pvr up, %s (%lu-word bins, %d spare sets), %lu KB video memory free\n",
           l->name, (unsigned long)l->bin_words, l->spare_sets,
           (unsigned long)(pvr_mem_available() / 1024u));
    return 1;
}

/* ---- files ---- */

static void save_file(const char *what, const char *suffix, const void *data, uint32_t bytes) {
    char path[PATH_MAX_CHARS];
    const uint8_t *p = (const uint8_t *)data;
    uint32_t done = 0u;
    FILE *f;

    snprintf(path, sizeof path, "%s%s-%s-%s.bin", FILE_PREFIX, layout->name, what, suffix);
    f = fopen(path, "wb");
    if (!f) {
        printf("apexprobe: cannot write %s\n", path);
        return;
    }
    while (done < bytes) {
        const uint32_t n = bytes - done < FILE_PIECE ? bytes - done : FILE_PIECE;

        if (fwrite(p + done, 1, n, f) != n)
            break;
        done += n;
    }
    fclose(f);
}

/* Copies video memory (32-bit area offset `at`) to the dump buffer by PVR DMA and saves it. */
static void save_vram(const char *what, const char *suffix, uint32_t at, uint32_t bytes) {
    bytes = sh4der_pvrx_dma_round(bytes);
    if (sh4der_pvrx_vram_download(dump_buf, (pvr_ptr_t)(uintptr_t)(PVR_RAM_BASE | at), bytes,
                                  SH4DER_PVRX_AREA_32, SH4DER_PVRX_END_POLL,
                                  DMA_TIMEOUT_US) != 0) {
        printf("apexprobe: video memory copy FAILED (%s %s)\n", what, suffix);
        return;
    }
    dcache_inval_range((uintptr_t)dump_buf, bytes);
    save_file(what, suffix, dump_buf, bytes);
}

/* ---- sending ---- */

/* The stream into the open list: one store-queue copy, or the hot block again and again. */
static void send_stream(uint32_t bytes, uint32_t hot_bytes) {
    void *const ta = (void *)(uintptr_t)SQ_TA_BASE;
    const uint32_t sq = ksma_sqsend_begin();
    uint32_t sent;

    if (hot_bytes == 0u)
        shz_sq_memcpy32(ta, stream, bytes);
    else
        for (sent = 0u; sent + hot_bytes <= bytes; sent += hot_bytes)
            shz_sq_memcpy32(ta, stream, hot_bytes);
    ksma_sqsend_end(sq);
}

/* One frame with nothing else running. Returns 0 when the list would not open. */
static int frame_alone(uint32_t bytes, uint32_t hot_bytes, result_t *r, int measure) {
    pvr_stats_t st;
    uint64_t t0;
    uint64_t t1;

    sh4der_pvrx_wait_idle();
    watch.done_ns = 0u;
    sh4der_pvrx_scene_begin();
    if (pvr_list_begin(PVR_LIST_OP_POLY) != 0) {
        sh4der_pvrx_scene_finish();
        return 0;
    }
    t0 = timer_ns_gettime64();
    send_stream(bytes, hot_bytes);
    t1 = timer_ns_gettime64();
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
    if (!measure)
        return 1;
    pvr_get_stats(&st);
    r->frames++;
    r->send_ns += t1 - t0;
    if (watch.done_ns > t1) {
        r->ta_ns += watch.done_ns - t0;
        r->tail_ns += watch.done_ns - t1;
    } else {
        r->missed++;
    }
    r->render_ns += st.rnd_last_time;
    if (r->render_min == 0u || st.rnd_last_time < r->render_min)
        r->render_min = (uint32_t)st.rnd_last_time;
    if (st.rnd_last_time > r->render_max)
        r->render_max = (uint32_t)st.rnd_last_time;
    r->param_bytes = watch.isp_pos - watch.isp_base;
    return 1;
}

/* One frame sent while the frame before still renders (no wait between frames). The TA time
   of a frame is read at the next frame, once KallistiOS has let the list open. */
static void frame_overlap(uint32_t bytes, result_t *r, uint64_t *prev_t0, int measure) {
    pvr_stats_t st;
    uint64_t t0;
    uint64_t t1;

    sh4der_pvrx_scene_begin();
    if (pvr_list_begin(PVR_LIST_OP_POLY) != 0) {
        sh4der_pvrx_scene_finish();
        return;
    }
    if (measure && *prev_t0 != 0u && watch.done_ns > *prev_t0) {
        r->ta_ns += watch.done_ns - *prev_t0;
        pvr_get_stats(&st);
        r->render_ns += st.rnd_last_time;
        r->frames++;
    }
    t0 = timer_ns_gettime64();
    send_stream(bytes, 0u);
    t1 = timer_ns_gettime64();
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    if (measure) {
        r->send_ns += t1 - t0;
        r->sends++;
    }
    *prev_t0 = t0;
}

/* The spare tile-list bytes the TA took: its next-block pointer past the tiles' own bins. */
static uint32_t spare_bytes(void) {
    const uint32_t first_spare = watch.ol_base + TILES * layout->bin_words * 4u;
    const uint32_t pos = watch.opb_pos << 2;

    return pos > first_spare ? pos - first_spare : 0u;
}

static void ta_events(result_t *r, const sh4der_pvrx_ta_t *a, const sh4der_pvrx_ta_t *b) {
    sh4der_pvrx_ta_t d;
    unsigned e;

    sh4der_pvrx_ta_since(b, a, &d);
    for (e = 0u; e < SH4DER_PVRX_TA_EVENTS; e++)
        r->ta_events += d.n[e];
    r->overflow = sh4der_pvrx_ta_overflow(&d);
}

static uint32_t avg_us(uint64_t ns, uint32_t n) {
    return n ? (uint32_t)(ns / ((uint64_t)n * 1000u)) : 0u;
}

/* Nanoseconds for each of `n` items, from a total in ns summed over `frames` frames. */
static uint32_t per_ns(uint64_t ns, uint32_t frames, uint32_t n) {
    return frames && n ? (uint32_t)(ns / ((uint64_t)frames * n)) : 0u;
}

static void report(const char *tag, const apx_case_t *c, const apx_info_t *in, uint32_t verts,
                   uint32_t bytes, const result_t *r) {
    printf("apexprobe %s %s %s: tris %lu verts %lu strips %lu hdrs %lu bbox %lu degen %lu "
           "in %lu B | send %lu us (%lu ns/v) ta %lu us (%lu ns/v) tail %lu us | render %lu us "
           "(min %lu max %lu) | param %lu B (%lu.%02lu B/v) spare %lu B | events %lu%s "
           "missed %lu\n",
           layout->name, tag, c->name, (unsigned long)in->tris, (unsigned long)verts,
           (unsigned long)in->strips, (unsigned long)in->hdrs, (unsigned long)in->bbox_tiles,
           (unsigned long)in->degen, (unsigned long)bytes,
           (unsigned long)avg_us(r->send_ns, r->frames),
           (unsigned long)per_ns(r->send_ns, r->frames, verts),
           (unsigned long)avg_us(r->ta_ns, r->frames - r->missed),
           (unsigned long)per_ns(r->ta_ns, r->frames - r->missed, verts),
           (unsigned long)avg_us(r->tail_ns, r->frames - r->missed),
           (unsigned long)avg_us(r->render_ns, r->frames),
           (unsigned long)(r->render_min / 1000u), (unsigned long)(r->render_max / 1000u),
           (unsigned long)r->param_bytes,
           (unsigned long)(verts ? r->param_bytes / verts : 0u),
           (unsigned long)(verts ? (r->param_bytes % verts) * 100u / verts : 0u),
           (unsigned long)r->spare_bytes, (unsigned long)r->ta_events,
           r->overflow ? " OVERFLOW" : "", (unsigned long)r->missed);
}

/* Builds case c into the stream. Returns its bytes, 0 when it does not fit. */
static uint32_t build(const apx_case_t *c, apx_info_t *in) {
    const uint32_t words = apx_build(c, (const uint32_t (*)[APX_RECORD_WORDS])hdrs, stream,
                                     STREAM_WORDS, in);

    if (words == 0u) {
        printf("apexprobe: case %s does not fit the stream buffer, SKIPPED\n", c->name);
        failures++;
        return 0u;
    }
    dcache_wback_range((uintptr_t)stream, words * 4u);
    return words * 4u;
}

/* The saved copies after case c's frames: its parameters, and for a dump case the pointer
   registers (read in one more frame) and the tile lists. */
static void case_dump(const apx_case_t *c, uint32_t bytes, uint32_t hot_bytes) {
    save_vram(c->name, "param", watch.isp_base, PARAM_DUMP);
    if (!c->dump)
        return;
    watch.want_olp = 1u;
    frame_alone(bytes, hot_bytes, &dump_result, 0);
    save_file(c->name, "olp", olp_words, sizeof olp_words);
    save_vram(c->name, "opb", watch.ol_base,
              TILES * layout->bin_words * 4u + OPB_DUMP_SPARE);
    printf("apexprobe %s dump %s: param at %06lx, tile lists at %06lx, next block %06lx\n",
           layout->name, c->name, (unsigned long)watch.isp_base,
           (unsigned long)watch.ol_base, (unsigned long)(watch.opb_pos << 2));
}

/* A TA input error leaves the TA broken until the PVR restarts: restart it with the same
   layout. When that fails the PVR stays down and pvr_ready says so. */
static int pvr_ready = 1;

static void ta_restart(void) {
    const layout_t *const l = layout;

    printf("apexprobe: TA error, restarting the PVR\n");
    pvr_down();
    if (pvr_up(l) != 1)
        pvr_ready = 0;
}

/* Runs case c alone for its frames and prints its line. */
static void run_case(const char *tag, const apx_case_t *c, int dump) {
    sh4der_pvrx_ta_t ta_a;
    sh4der_pvrx_ta_t ta_b;
    apx_info_t in;
    result_t *const r = &case_result;
    uint32_t bytes = build(c, &in);
    uint32_t hot_bytes = 0u;
    uint32_t verts = in.verts;
    uint32_t sent = bytes;
    uint32_t f;

    if (bytes == 0u || !pvr_ready)
        return;
    if (c->hot) {
        const uint32_t repeats = bytes / (in.hot_records * APX_RECORD_BYTES);

        hot_bytes = in.hot_records * APX_RECORD_BYTES;
        dcache_wback_range((uintptr_t)stream, hot_bytes);
        sent = repeats * hot_bytes;
        verts = repeats * in.hot_verts;
    }
    shz_memset8(r, 0u, sizeof *r);
    for (f = 0u; f < WARM_FRAMES; f++)
        frame_alone(bytes, hot_bytes, r, 0);
    sh4der_pvrx_ta_errors(&ta_a);
    for (f = 0u; f < MEAS_FRAMES; f++)
        frame_alone(bytes, hot_bytes, r, 1);
    sh4der_pvrx_ta_errors(&ta_b);
    ta_events(r, &ta_a, &ta_b);
    r->spare_bytes = spare_bytes();
    report(tag, c, &in, verts, sent, r);
    if (r->frames != MEAS_FRAMES || r->missed)
        failures++;
    if (r->ta_events != 0u) {
        failures++;
        ta_restart();
        return;
    }
    if (dump)
        case_dump(c, bytes, hot_bytes);
}

/* Runs case c with each frame sent while the last one renders. */
static void run_overlap(const char *tag, const apx_case_t *c) {
    apx_info_t in;
    result_t *const r = &case_result;
    uint64_t prev_t0 = 0u;
    uint32_t bytes = build(c, &in);
    uint32_t f;

    if (bytes == 0u || !pvr_ready)
        return;
    shz_memset8(r, 0u, sizeof *r);
    sh4der_pvrx_wait_idle();
    for (f = 0u; f < WARM_FRAMES + MEAS_FRAMES + 1u; f++)
        frame_overlap(bytes, r, &prev_t0, f >= WARM_FRAMES);
    sh4der_pvrx_wait_idle();
    printf("apexprobe %s %s %s: frames %lu | send %lu us ta %lu us render %lu us\n",
           layout->name, tag, c->name, (unsigned long)r->frames,
           (unsigned long)avg_us(r->send_ns, r->sends), (unsigned long)avg_us(r->ta_ns, r->frames),
           (unsigned long)avg_us(r->render_ns, r->frames));
}

static const apx_case_t *case_named(const char *name) {
    uint32_t k;

    for (k = 0u; k < CASE_COUNT; k++) {
        const char *a = CASES[k].name;
        const char *b = name;

        while (*a && *a == *b) {
            a++;
            b++;
        }
        if (*a == *b)
            return &CASES[k];
    }
    return NULL;
}

/* ---- the reference copies ---- */

/* Copies `bytes` of the stream through the store queues to `dest` (wrapping every `window`
   bytes), `runs` times; returns the mean time in ns. hot: the first 8 KB again and again. */
static uint32_t ref_copy(void *dest, uint32_t window, uint32_t bytes, int hot) {
    uint64_t total = 0u;
    uint32_t run;

    for (run = 0u; run < REF_RUNS; run++) {
        uint32_t *const sq = sq_lock(dest);
        const uint64_t t0 = timer_ns_gettime64();
        uint32_t done = 0u;

        while (done < bytes) {
            uint32_t n = bytes - done < window ? bytes - done : window;

            if (hot)
                n = APX_HOT_RECORDS * APX_RECORD_BYTES;
            shz_sq_memcpy32(sq, hot ? stream : stream + done / 4u, n);
            done += n;
        }
        total += timer_ns_gettime64() - t0;
        sq_unlock();
    }
    return (uint32_t)(total / REF_RUNS);
}

static void run_references(void) {
    const apx_case_t *c = case_named("tex-l6-h1");
    void *const tex = (void *)(uintptr_t)(TA_TEX_PATH | ((uintptr_t)vram_scratch & 0x00ffffffu));
    apx_info_t in;
    uint32_t bytes;
    uint32_t ns;

    if (!c || (bytes = build(c, &in)) == 0u)
        return;
    sh4der_pvrx_wait_idle();
    ns = ref_copy(tex, VRAM_SCRATCH, bytes, 0);
    printf("apexprobe ref ta-texture-path cold: %lu B in %lu us, %lu ns a 32-byte record\n",
           (unsigned long)bytes, (unsigned long)(ns / 1000u),
           (unsigned long)(ns / (bytes / APX_RECORD_BYTES)));
    ns = ref_copy(tex, VRAM_SCRATCH, bytes, 1);
    printf("apexprobe ref ta-texture-path hot: %lu B in %lu us, %lu ns a 32-byte record\n",
           (unsigned long)bytes, (unsigned long)(ns / 1000u),
           (unsigned long)(ns / (bytes / APX_RECORD_BYTES)));
    ns = ref_copy(ram_sink, STREAM_BYTES, bytes, 0);
    printf("apexprobe ref main-ram cold: %lu B in %lu us, %lu ns a 32-byte record\n",
           (unsigned long)bytes, (unsigned long)(ns / 1000u),
           (unsigned long)(ns / (bytes / APX_RECORD_BYTES)));
    ns = ref_copy(ram_sink, STREAM_BYTES, bytes, 1);
    printf("apexprobe ref main-ram hot: %lu B in %lu us, %lu ns a 32-byte record\n",
           (unsigned long)bytes, (unsigned long)(ns / 1000u),
           (unsigned long)(ns / (bytes / APX_RECORD_BYTES)));
}

/* ---- the register checks ---- */

static void run_with_reg(uint32_t reg, uint32_t value, const char *tag, const char *name) {
    const apx_case_t *c = case_named(name);
    const uint32_t old = PVR_GET(reg);

    if (!c)
        return;
    sh4der_pvrx_wait_idle();
    PVR_SET(reg, value);
    run_case(tag, c, 0);
    sh4der_pvrx_wait_idle();
    PVR_SET(reg, old);
}

static void run_registers(void) {
    static const uint32_t param_cfg[] = { 0x0027df73u, 0x0027dff7u, 0x002fff77u };
    const uint32_t arb = PVR_GET(REG_SDRAM_ARB_CFG);
    const apx_case_t *const overlap_case = case_named("tex-l6");
    char tag[24];
    uint32_t k;

    printf("apexprobe registers as found: FPU_PARAM_CFG %08lx FPU_CULL_VAL %08lx "
           "SDRAM_ARB_CFG %08lx ISP_FEED_CFG %08lx SPAN_SORT_CFG %08lx\n",
           (unsigned long)PVR_GET(REG_FPU_PARAM_CFG), (unsigned long)PVR_GET(REG_FPU_CULL_VAL),
           (unsigned long)arb, (unsigned long)PVR_GET(PVR_ISP_FEED_CFG),
           (unsigned long)PVR_GET(PVR_SPANSORT_CFG));
    for (k = 0u; k < sizeof param_cfg / sizeof param_cfg[0]; k++) {
        snprintf(tag, sizeof tag, "param%08lx", (unsigned long)param_cfg[k]);
        run_with_reg(REG_FPU_PARAM_CFG, param_cfg[k], tag, "tex-t3");
        run_with_reg(REG_FPU_PARAM_CFG, param_cfg[k], tag, "tex-l6");
    }
    run_with_reg(REG_FPU_CULL_VAL, CULL_HALF_PIXEL, "cull0.5", "join-l6");
    run_with_reg(REG_FPU_CULL_VAL, CULL_HALF_PIXEL, "cull0.5", "tex-l6");
    run_with_reg(REG_SDRAM_ARB_CFG, ARB_OVERRIDE_ISP | (arb & ARB_LOW_MASK), "arb-isp", "tex-t3");
    if (!overlap_case)
        return;
    run_overlap("overlap", overlap_case);
    sh4der_pvrx_wait_idle();
    PVR_SET(REG_SDRAM_ARB_CFG, ARB_OVERRIDE_ISP | (arb & ARB_LOW_MASK));
    run_overlap("overlap-arb-isp", overlap_case);
    sh4der_pvrx_wait_idle();
    PVR_SET(REG_SDRAM_ARB_CFG, arb);
}

/* ---- the program ---- */

static void shot(const char *name) {
    vid_waitvbl();
    vid_waitvbl();
    if (sh4der_netshot(name) != 0)
        printf("apexprobe: screenshot %s FAILED\n", name);
}

static void run_all_cases(void) {
    uint32_t k;

    for (k = 0u; k < CASE_COUNT && pvr_ready; k++) {
        run_case("alone", &CASES[k], 1);
        if (CASES[k].dump && pvr_ready)
            shot(CASES[k].name);
    }
}

/* The bin cases under each smaller layout, then the first layout back. 1 when the PVR is up
   and ready at the end; 0 when a pvr_up failed (the PVR is shut down then). */
static int run_bins(void) {
    uint32_t l;
    uint32_t k;

    for (l = 1u; l < sizeof layouts / sizeof layouts[0]; l++) {
        pvr_down();
        if (pvr_up(&layouts[l]) != 1) {
            failures++;
            return 0;
        }
        for (k = 0u; k < APX_BIN_CASES; k++) {
            const apx_case_t *c = case_named(apx_bin_cases[k]);

            if (c)
                run_case("alone", c, c->dump);
        }
    }
    pvr_down();
    if (pvr_up(&layouts[0]) != 1) {
        failures++;
        return 0;
    }
    return 1;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    sh4der_reset_install();

    stream = memalign(32, STREAM_BYTES);
    ram_sink = memalign(32, STREAM_BYTES);
    dump_buf = memalign(32, TILES * 32u * 4u + OPB_DUMP_SPARE);
    if (!stream || !ram_sink || !dump_buf) {
        printf("apexprobe: no RAM for the buffers\n");
        return 1;
    }
    texture_build();
    if (pvr_up(&layouts[0]) != 1)
        return 1;
    sh4der_netshot_files(SHOT_PREFIX);
    printf("apexprobe: set %d, %u cases, %u warm and %u measured frames each\n", APEXPROBE_SET,
           (unsigned)CASE_COUNT, WARM_FRAMES, MEAS_FRAMES);

    run_all_cases();
    if (APEXPROBE_SET == 1 && pvr_ready) {
        run_references();
        if (!run_bins())
            pvr_ready = 0;
        else
            run_registers();
    }
    if (!pvr_ready) {
        printf("apexprobe: done early, %d failures, the PVR is shut down\n", failures);
        return 1;
    }

    printf("apexprobe: done, %d failures, shutting down\n", failures);
    pvr_down();
    return failures != 0 ? 1 : 0;
}
