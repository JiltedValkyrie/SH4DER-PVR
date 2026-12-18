/* SH4DER-PVR spike: the same vertex records fed to the tile accelerator by the store queues and
   by DMA, timed, with a CPU loop running beside each DMA.
   demo/apexfeed/apexfeed.c (build: demo/apexfeed/build.py)
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KallistiOS.

   Every frame sends one opaque list: one textured polygon header and 32 triangle strips of
   1,024 vertices (32,768 vertices, 1,048,608 bytes of 32-byte records) that cover the screen.
   The records are made by a generator from small tables (a stand-in for a transform kernel), so
   every route sends the same bytes and should draw the same picture.

   The routes:
     GEN SQ     the generator writes each record into a store queue aimed at the TA.
     COPY SQ    shz_sq_memcpy32 copies the records, built once in RAM, to the TA.
     DMA        the records, built once in RAM and written back, go to the TA input (physical
                0x10000000) by DMA:
                  ch2  through the graphics chip's TA DMA (SB_C2DSTAT / SB_C2DLEN / SB_C2DST),
                       the path KallistiOS's pvr_dma_load_ta uses, without its cache write-back;
                  ch1, ch3  SH-4 DMAC auto request, 32-byte units, both addresses counting up.
                Each in burst and in cycle-steal mode. Each runs three times: the CPU only
                polling, the CPU running a transform loop, and the CPU running a loop that
                misses the cache on every read.
     PIPE       the generator writes 32 KB pieces into two RAM buffers, by store queue or by
                MOVCA plus one OCBWB per 32-byte line, while DMA sends the previous piece.
   Before the frames, the generator writes the whole buffer to RAM four ways (store-queue copy,
   store-queue generator, MOVCA plus OCBWB, cached stores and a whole-buffer write-back), each
   timed and checked word for word through the uncached mirror.

   A result line per row goes out by printf through dcload. A screenshot of each route goes out
   as a file (sh4der_netshot_files). The program then puts the DMA channels and their interrupt
   handlers back, shuts the PVR down and returns from main. */

#include <kos.h>
#include "sh4der_reset.h"
#include <arch/dmac.h>
#include <dc/sq.h>
#include <stdint.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>

#include "sh4der_pvrx.h"
#include "sh4der_netload.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifndef FEED_TAG
#define FEED_TAG apexfeed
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
#define REC_WORDS      8u
#define REC_BYTES      32u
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
#define STAGE_RUNS     8u
#define CHUNK_RECORDS  1024u                    /* 32 KB pieces in the PIPE rows */
#define VERTEX_BUF     (2560 * 1024)
#define OPB_OVERFLOW   8
#define BASE_NS        4000000u                 /* how long each CPU loop runs alone */
#define FEED_TIMEOUT   200000000u               /* a DMA slower than this has failed */
#define LINE_TEXT      200u

/* ---- the CPU loops ---- */

#define XF_N           64u                      /* vectors per transform step, in cache */
#define MISS_BYTES     (2u * 1024u * 1024u)
#define MISS_WORDS     (MISS_BYTES / 4u)
#define MISS_STEP      8u                       /* words: one read per 32-byte line */
#define MISS_CHUNK     64u
#define IDLE_SPIN      256u                     /* about 2.5 us of register-only loop */

/* ---- the DMA controller and the TA DMA registers ---- */

#define DMAC_BASE      0xffa00000u
#define DMAC_STEP      0x10u
#define DMAC_SAR       0x00u
#define DMAC_DAR       0x04u
#define DMAC_TCR       0x08u
#define DMAC_CHCR      0x0cu
#define DMAC_DMAOR     0xffa00040u
#define CHCR_DE        (1u << 0)
#define CHCR_TE        (1u << 1)
#define DMAOR_DME      (1u << 0)
#define DMAOR_NMIF     (1u << 1)
#define DMAOR_AE       (1u << 2)
#define DMAOR_STOPPED  (DMAOR_NMIF | DMAOR_AE)
#define C2DSTAT        0xa05f6800u              /* the TA DMA's destination */
#define C2DLEN         0xa05f6804u              /* its length in bytes */
#define C2DST          0xa05f6808u              /* 1 starts it; reads 0 once it has ended */
#define TA_INPUT_PHYS  0x10000000u
#define PHYS_MASK      0x1fffffffu
#define UNCACHED_BASE  0xa0000000u

#define REG32(a)       (*(volatile uint32_t *)(uintptr_t)(a))

static volatile uint32_t *dmac_reg(uint32_t ch, uint32_t reg) {
    return (volatile uint32_t *)(uintptr_t)(DMAC_BASE + ch * DMAC_STEP + reg);
}

/* ---- the DMA modes ---- */

enum {
    MODE_CH2_BURST,
    MODE_CH2_STEAL,
    MODE_CH1_STEAL,
    MODE_CH3_STEAL,
    MODE_CH1_BURST,
    MODE_CH3_BURST,
    N_MODES
};

static const dma_config_t mode_cfg[N_MODES] = {
    {
        .channel = DMA_CHANNEL_2,
        .request = DMA_REQUEST_EXTERNAL_MEM_TO_DEV,
        .unit_size = DMA_UNITSIZE_32BYTE,
        .src_mode = DMA_ADDRMODE_INCREMENT,
        .dst_mode = DMA_ADDRMODE_FIXED,
        .transmit_mode = DMA_TRANSMITMODE_BURST,
    },
    {
        .channel = DMA_CHANNEL_2,
        .request = DMA_REQUEST_EXTERNAL_MEM_TO_DEV,
        .unit_size = DMA_UNITSIZE_32BYTE,
        .src_mode = DMA_ADDRMODE_INCREMENT,
        .dst_mode = DMA_ADDRMODE_FIXED,
        .transmit_mode = DMA_TRANSMITMODE_CYCLE_STEAL,
    },
    {
        .channel = DMA_CHANNEL_1,
        .request = DMA_REQUEST_AUTO_MEM_TO_MEM,
        .unit_size = DMA_UNITSIZE_32BYTE,
        .src_mode = DMA_ADDRMODE_INCREMENT,
        .dst_mode = DMA_ADDRMODE_INCREMENT,
        .transmit_mode = DMA_TRANSMITMODE_CYCLE_STEAL,
    },
    {
        .channel = DMA_CHANNEL_3,
        .request = DMA_REQUEST_AUTO_MEM_TO_MEM,
        .unit_size = DMA_UNITSIZE_32BYTE,
        .src_mode = DMA_ADDRMODE_INCREMENT,
        .dst_mode = DMA_ADDRMODE_INCREMENT,
        .transmit_mode = DMA_TRANSMITMODE_CYCLE_STEAL,
    },
    {
        .channel = DMA_CHANNEL_1,
        .request = DMA_REQUEST_AUTO_MEM_TO_MEM,
        .unit_size = DMA_UNITSIZE_32BYTE,
        .src_mode = DMA_ADDRMODE_INCREMENT,
        .dst_mode = DMA_ADDRMODE_INCREMENT,
        .transmit_mode = DMA_TRANSMITMODE_BURST,
    },
    {
        .channel = DMA_CHANNEL_3,
        .request = DMA_REQUEST_AUTO_MEM_TO_MEM,
        .unit_size = DMA_UNITSIZE_32BYTE,
        .src_mode = DMA_ADDRMODE_INCREMENT,
        .dst_mode = DMA_ADDRMODE_INCREMENT,
        .transmit_mode = DMA_TRANSMITMODE_BURST,
    },
};

static const char *const mode_name[N_MODES] = {
    "ch2 burst",
    "ch2 steal",
    "ch1 steal",
    "ch3 steal",
    "ch1 burst",
    "ch3 burst",
};

static const char *const mode_shot[N_MODES] = {
    "ch2b",
    "ch2s",
    "ch1s",
    "ch3s",
    "ch1b",
    "ch3b",
};

/* The channels this program uses, as KallistiOS numbers them. */
static const uint32_t used_ch[] = { 1u, 2u, 3u };
#define N_USED_CH (sizeof used_ch / sizeof used_ch[0])

typedef struct {
    uint32_t sar;
    uint32_t dar;
    uint32_t tcr;
    uint32_t chcr;
    irq_cb_t end_irq;
} ch_saved_t;

static ch_saved_t ch_saved[4];
static uint32_t dmaor_start;
static uint32_t ch_bad[4];                      /* 1: held at start, failed or stopped */

/* ---- buffers and tables ---- */

static uint32_t src_rec[N_RECORDS * REC_WORDS] __attribute__((aligned(32)));
static uint32_t stage_rec[N_RECORDS * REC_WORDS] __attribute__((aligned(32)));
static volatile uint32_t miss_buf[MISS_WORDS] __attribute__((aligned(32)));
static uint16_t tex_texels[TEX_SIDE * TEX_SIDE] __attribute__((aligned(32)));
static shz_vec4_t xf_in[XF_N] __attribute__((aligned(32)));
static shz_vec4_t xf_out[XF_N] __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr __attribute__((aligned(32)));

static uint32_t col_x[COLS];
static uint32_t col_u[COLS];
static uint32_t row_y[STRIPS + 1u];
static uint32_t row_argb[STRIPS];
static uint32_t side_v[2];

static uint32_t miss_at;
static volatile uint32_t miss_sum;

static uint32_t float_bits(float f) {
    union {
        float f;
        uint32_t u;
    } v;

    v.f = f;
    return v.u;
}

static uint32_t phys(const void *p) {
    return (uint32_t)(uintptr_t)p & PHYS_MASK;
}

static const uint32_t *uncached(const void *p) {
    return (const uint32_t *)(uintptr_t)(phys(p) | UNCACHED_BASE);
}

static uint64_t now_ns(void) {
    return timer_ns_gettime64();
}

/* ---- the generator ---- */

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
static inline __attribute__((always_inline)) void gen_vertex(uint32_t v, uint32_t w[REC_WORDS]) {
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

/* A 32-bit word that may alias any type: the header is read as words after being written
   through KallistiOS's struct and bitfields. */
typedef uint32_t __attribute__((may_alias)) word_alias_t;

static const word_alias_t *hdr_words(void) {
    return (const word_alias_t *)(const void *)&hdr;
}

/* ---- the three ways the generator writes a record ---- */

/* Into a store queue; PREF sends the 32 bytes to wherever QACR aims the queues. */
static inline __attribute__((always_inline)) uint32_t *sq_put(uint32_t *d,
                                                             const word_alias_t w[REC_WORDS]) {
    d[0] = w[0];
    d[1] = w[1];
    d[2] = w[2];
    d[3] = w[3];
    d[4] = w[4];
    d[5] = w[5];
    d[6] = w[6];
    d[7] = w[7];
    __asm__ __volatile__("pref @%0" : : "r"(d) : "memory");
    return d + REC_WORDS;
}

/* Into a cache line claimed by MOVCA.L (no read from RAM), then written back by OCBWB. */
static inline __attribute__((always_inline)) uint32_t *line_put(uint32_t *d,
                                                               const word_alias_t w[REC_WORDS]) {
    register uint32_t first __asm__("r0") = w[0];

    __asm__ __volatile__("movca.l r0, @%1" : : "z"(first), "r"(d) : "memory");
    d[1] = w[1];
    d[2] = w[2];
    d[3] = w[3];
    d[4] = w[4];
    d[5] = w[5];
    d[6] = w[6];
    d[7] = w[7];
    __asm__ __volatile__("ocbwb @%0" : : "r"(d) : "memory");
    return d + REC_WORDS;
}

/* Plain cached stores; the caller writes the range back afterwards. */
static inline __attribute__((always_inline)) uint32_t *cached_put(uint32_t *d,
                                                                 const word_alias_t w[REC_WORDS]) {
    d[0] = w[0];
    d[1] = w[1];
    d[2] = w[2];
    d[3] = w[3];
    d[4] = w[4];
    d[5] = w[5];
    d[6] = w[6];
    d[7] = w[7];
    return d + REC_WORDS;
}

/* Records [first, first + n) through a store-queue pointer. */
static uint32_t *sq_records(uint32_t *d, uint32_t first, uint32_t n) {
    const uint32_t end = first + n;
    uint32_t i = first;

    if (i == 0u && n != 0u) {
        d = sq_put(d, hdr_words());
        i = 1u;
    }
    for (; i < end; i++) {
        uint32_t w[REC_WORDS];

        gen_vertex(i - 1u, w);
        d = sq_put(d, w);
    }
    return d;
}

static void line_records(uint32_t *d, uint32_t first, uint32_t n) {
    const uint32_t end = first + n;
    uint32_t i = first;

    if (i == 0u && n != 0u) {
        d = line_put(d, hdr_words());
        i = 1u;
    }
    for (; i < end; i++) {
        uint32_t w[REC_WORDS];

        gen_vertex(i - 1u, w);
        d = line_put(d, w);
    }
}

static void cached_records(uint32_t *d, uint32_t first, uint32_t n) {
    const uint32_t end = first + n;
    uint32_t i = first;

    if (i == 0u && n != 0u) {
        d = cached_put(d, hdr_words());
        i = 1u;
    }
    for (; i < end; i++) {
        uint32_t w[REC_WORDS];

        gen_vertex(i - 1u, w);
        d = cached_put(d, w);
    }
}

/* Records into RAM through the store queues, waited for, the queues given back. */
static void stage_sq(uint32_t *dst, uint32_t first, uint32_t n) {
    uint32_t *d = sq_lock(dst);

    sq_records(d, first, n);
    sq_wait();
    sq_unlock();
}

/* Records into RAM through the cache, one OCBWB a line. The uncached read of the last word
   comes after the last write-back on the bus, so the data is in RAM once it returns. */
static void stage_line(uint32_t *dst, uint32_t first, uint32_t n) {
    line_records(dst, first, n);
    (void)*(volatile const uint32_t *)uncached(dst + (n - 1u) * REC_WORDS);
}

/* ---- the CPU loops ---- */

enum {
    LOAD_IDLE,
    LOAD_XFORM,
    LOAD_MISS,
    N_LOADS
};

static const char *const load_name[N_LOADS] = { "idle", "xform", "miss" };

static uint32_t xform_step(void) {
    uint32_t i;

    for (i = 0u; i < XF_N; i++)
        xf_out[i] = shz_xmtrx_transform_vec4(xf_in[i]);
    return XF_N;
}

static uint32_t miss_step(void) {
    uint32_t sum = 0u;
    uint32_t at = miss_at;
    uint32_t i;

    for (i = 0u; i < MISS_CHUNK; i++) {
        sum += miss_buf[at];
        at = (at + MISS_STEP) & (MISS_WORDS - 1u);
    }
    miss_at = at;
    miss_sum += sum;
    return MISS_CHUNK;
}

/* A short register-only wait, so the idle poll does not read the channel and the clock (both
   on the SH-4's peripheral bus) back to back. */
static uint32_t idle_step(void) {
    uint32_t n = IDLE_SPIN;

    __asm__ __volatile__("1: dt %0\n\t"
                         "bf 1b"
                         : "+r"(n)
                         :
                         : "t");
    return 0u;
}

static uint32_t load_step(uint32_t load) {
    if (load == LOAD_XFORM)
        return xform_step();
    if (load == LOAD_MISS)
        return miss_step();
    return idle_step();
}

static void load_prepare(void) {
    uint32_t i;

    shz_xmtrx_init_identity();
    for (i = 0u; i < XF_N; i++)
        xf_in[i] = shz_vec4_init((float)i, 1.0f, 2.0f, 1.0f);
}

typedef struct {
    uint64_t ns;
    uint32_t iters;
} rate_t;

static rate_t base_rate[N_LOADS];

/* A CPU loop alone for BASE_NS, with the same channel read a DMA wait makes each step. */
static rate_t base_run(uint32_t load) {
    const uint64_t t0 = now_ns();
    rate_t r = { 0u, 0u };

    load_prepare();
    for (;;) {
        const uint64_t t = now_ns();

        (void)*dmac_reg(3u, DMAC_CHCR);
        if (t - t0 >= BASE_NS) {
            r.ns = t - t0;
            break;
        }
        r.iters += load_step(load);
    }
    return r;
}

/* The loop's speed beside a DMA against alone, in tenths of a percent. */
static uint32_t load_pct10(uint32_t load, uint32_t iters, uint64_t ns) {
    const rate_t *b = &base_rate[load];

    if (!b->iters || !ns)
        return 0u;
    return (uint32_t)(((uint64_t)iters * b->ns * 1000u) / (ns * b->iters));
}

/* ---- DMA to the TA ---- */

static uint32_t mode_ch(uint32_t mode) {
    return (uint32_t)mode_cfg[mode].channel;
}

/* 0 started, -1 refused. The clock is read before the call: a burst can hold the CPU until the
   copy is all but done. */
static int feed_start(uint32_t mode, uint32_t src_phys, uint32_t bytes) {
    const dma_config_t *c = &mode_cfg[mode];
    int rc;
    int old;

    if (c->channel != DMA_CHANNEL_2)
        return dma_transfer(c, TA_INPUT_PHYS, src_phys, bytes, NULL);
    old = irq_disable();
    if (REG32(C2DST) != 0u) {
        irq_restore(old);
        return -1;
    }
    rc = dma_transfer(c, 0u, src_phys, bytes, NULL);
    if (rc == 0) {
        REG32(C2DSTAT) = TA_INPUT_PHYS;
        REG32(C2DLEN) = bytes;
        REG32(C2DST) = 1u;
    }
    irq_restore(old);
    return rc;
}

static int feed_done(uint32_t mode) {
    const uint32_t ch = mode_ch(mode);

    if (!(*dmac_reg(ch, DMAC_CHCR) & CHCR_TE))
        return 0;
    if (ch == 2u)
        return REG32(C2DST) == 0u;
    return 1;
}

/* Turns the channel off; the read first lets the write clear a set end flag. */
static void ch_off(uint32_t ch) {
    (void)*dmac_reg(ch, DMAC_CHCR);
    *dmac_reg(ch, DMAC_CHCR) = 0u;
}

/* After a DMA: channel off, and DMAOR put back when a stop flag is in it. 1 on a stop flag. */
static int feed_end(uint32_t mode) {
    const uint32_t v = *(volatile uint32_t *)(uintptr_t)DMAC_DMAOR;

    ch_off(mode_ch(mode));
    if (!(v & DMAOR_STOPPED))
        return 0;
    *(volatile uint32_t *)(uintptr_t)DMAC_DMAOR = dmaor_start;
    return 1;
}

/* A DMA past FEED_TIMEOUT: the TA DMA and the channel are stopped. */
static void feed_abort(uint32_t mode) {
    const uint32_t ch = mode_ch(mode);

    if (ch == 2u)
        REG32(C2DST) = 0u;
    ch_off(ch);
    ch_bad[ch] = 1u;
}

typedef struct {
    uint64_t ns;
    uint32_t iters;
    int ok;
} wait_t;

/* Waits for the DMA started at t0, running the CPU loop between reads. */
static wait_t feed_wait(uint32_t mode, uint32_t load, uint64_t t0) {
    wait_t w = { 0u, 0u, 1 };

    for (;;) {
        const uint64_t t = now_ns();

        if (feed_done(mode)) {
            w.ns = t - t0;
            break;
        }
        if (t - t0 > FEED_TIMEOUT) {
            feed_abort(mode);
            w.ns = t - t0;
            w.ok = 0;
            return w;
        }
        w.iters += load_step(load);
    }
    if (feed_end(mode)) {
        ch_bad[mode_ch(mode)] = 1u;
        w.ok = 0;
    }
    return w;
}

/* ---- the channels saved and put back ---- */

static irq_t end_irq_of(uint32_t ch) {
    if (ch == 1u)
        return EXC_DMAC_DMTE1;
    if (ch == 2u)
        return EXC_DMAC_DMTE2;
    return EXC_DMAC_DMTE3;
}

static void dma_save(void) {
    uint32_t i;

    dmaor_start = *(volatile uint32_t *)(uintptr_t)DMAC_DMAOR;
    for (i = 0u; i < N_USED_CH; i++) {
        const uint32_t ch = used_ch[i];
        ch_saved_t *s = &ch_saved[ch];
        const uint32_t chcr = *dmac_reg(ch, DMAC_CHCR);

        s->sar = *dmac_reg(ch, DMAC_SAR);
        s->dar = *dmac_reg(ch, DMAC_DAR);
        s->tcr = *dmac_reg(ch, DMAC_TCR);
        s->chcr = chcr;
        s->end_irq = irq_get_handler(end_irq_of(ch));
        ch_bad[ch] = (chcr & (CHCR_DE | CHCR_TE)) == CHCR_DE;
    }
    if (!(dmaor_start & DMAOR_DME) || (dmaor_start & DMAOR_STOPPED)) {
        ch_bad[1] = 1u;
        ch_bad[2] = 1u;
        ch_bad[3] = 1u;
    }
}

/* The saved registers back, the enable bit left off; the end handlers back. A channel whose
   TA DMA may still run is left as it is. */
static void dma_restore(void) {
    uint32_t i;

    for (i = 0u; i < N_USED_CH; i++) {
        const uint32_t ch = used_ch[i];
        const ch_saved_t *s = &ch_saved[ch];

        if (ch == 2u && REG32(C2DST) != 0u)
            continue;
        ch_off(ch);
        *dmac_reg(ch, DMAC_SAR) = s->sar;
        *dmac_reg(ch, DMAC_DAR) = s->dar;
        *dmac_reg(ch, DMAC_TCR) = s->tcr;
        *dmac_reg(ch, DMAC_CHCR) = s->chcr & ~(CHCR_DE | CHCR_TE);
        irq_set_handler(end_irq_of(ch), s->end_irq.hdl, s->end_irq.data);
    }
}

/* ---- setup ---- */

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

static void header_build(pvr_ptr_t tex) {
    pvr_poly_cxt_t cxt;
    const int fmt = PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, fmt, TEX_SIDE, TEX_SIDE, tex, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr, &cxt);
    hdr.m0.strip_len = PVR_STRIP_LEN_6;     /* the TA keeps up to 6 triangles per strip */
}

static void source_build(void) {
    cached_records(src_rec, 0u, N_RECORDS);
    dcache_wback_range((uintptr_t)src_rec, FEED_BYTES);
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

/* ---- the staging rows: the generator into RAM, no TA ---- */

enum {
    STAGE_COPY_SQ,
    STAGE_GEN_SQ,
    STAGE_GEN_LINE,
    STAGE_GEN_CACHED,
    N_STAGES
};

static const char *const stage_name[N_STAGES] = {
    "copy sq->ram",
    "gen sq->ram",
    "gen movca+ocbwb",
    "gen cached+wback",
};

static uint64_t stage_alone_ns[N_STAGES];

static uint32_t wrong_words(void) {
    const uint32_t *got = uncached(stage_rec);
    uint32_t bad = 0u;
    uint32_t i;

    for (i = 0u; i < N_RECORDS * REC_WORDS; i++)
        bad += got[i] != src_rec[i];
    return bad;
}

/* Clears the stage buffer in RAM, so a write that did nothing is counted wrong. */
static void stage_clear(void) {
    shz_memset8(stage_rec, 0u, FEED_BYTES);
    dcache_wback_range((uintptr_t)stage_rec, FEED_BYTES);
}

static void stage_once(uint32_t s, uint64_t *flush_ns) {
    uint64_t t;

    if (s == STAGE_COPY_SQ) {
        uint32_t *d = sq_lock(stage_rec);

        shz_sq_memcpy32(d, src_rec, FEED_BYTES);
        sq_wait();
        sq_unlock();
        return;
    }
    if (s == STAGE_GEN_SQ) {
        stage_sq(stage_rec, 0u, N_RECORDS);
        return;
    }
    if (s == STAGE_GEN_LINE) {
        stage_line(stage_rec, 0u, N_RECORDS);
        return;
    }
    cached_records(stage_rec, 0u, N_RECORDS);
    t = now_ns();
    dcache_wback_range((uintptr_t)stage_rec, FEED_BYTES);
    *flush_ns += now_ns() - t;
}

static void stage_row(uint32_t s) {
    char line[LINE_TEXT];
    uint64_t sum = 0u;
    uint64_t flush = 0u;
    uint32_t bad;
    uint32_t r;

    for (r = 0u; r < STAGE_RUNS; r++) {
        const uint64_t t0 = now_ns();

        stage_once(s, &flush);
        sum += now_ns() - t0;
    }
    stage_clear();
    stage_once(s, &flush);
    bad = wrong_words();
    stage_alone_ns[s] = sum / STAGE_RUNS;
    snprintf(line, sizeof line,
             "apexfeed stage %-16s: %lu ns/vtx, %lu MB/s, flush part %lu ns/vtx, "
             "wrong words %lu",
             stage_name[s], (unsigned long)(sum / STAGE_RUNS / N_VERTS),
             (unsigned long)((uint64_t)FEED_BYTES * 1000u * STAGE_RUNS / sum),
             (unsigned long)(flush / (STAGE_RUNS + 1u) / N_VERTS), (unsigned long)bad);
    printf("%s\n", line);
}

/* ---- the scene rows ---- */

enum {
    KIND_GEN_SQ,
    KIND_COPY_SQ,
    KIND_DMA,
    KIND_PIPE_SQ,
    KIND_PIPE_LINE
};

typedef struct {
    uint32_t kind;
    uint32_t mode;
    uint32_t load;
} row_t;

typedef struct {
    uint64_t feed_ns;
    uint64_t feed_min;
    uint64_t feed_max;
    uint64_t stage_ns;
    uint64_t wait_ns;
    uint64_t iters;
    uint64_t reg_ns;
    uint64_t rnd_ns;
    uint32_t vbuf;
    uint32_t vbuf_changed;
    uint32_t frames;
    uint32_t failed;
} row_result_t;
_Static_assert(sizeof(row_result_t) % 8u == 0u, "shz_memset8 clears whole 8-byte words");

typedef struct {
    uint64_t feed_ns;
    uint64_t stage_ns;
    uint64_t wait_ns;
    uint32_t iters;
    int ok;
} frame_feed_t;

/* The whole frame by DMA from the prebuilt records. */
static frame_feed_t feed_dma(const row_t *r) {
    frame_feed_t f = { 0u, 0u, 0u, 0u, 1 };
    const uint64_t t0 = now_ns();
    wait_t w;

    if (feed_start(r->mode, phys(src_rec), FEED_BYTES) != 0) {
        f.ok = 0;
        return f;
    }
    w = feed_wait(r->mode, r->load, t0);
    f.feed_ns = w.ns;
    f.iters = w.iters;
    f.ok = w.ok;
    return f;
}

static uint32_t *pipe_buf(uint32_t which) {
    return stage_rec + which * CHUNK_RECORDS * REC_WORDS;
}

static uint32_t chunk_len(uint32_t first) {
    const uint32_t left = N_RECORDS - first;

    return left < CHUNK_RECORDS ? left : CHUNK_RECORDS;
}

static void pipe_stage(uint32_t kind, uint32_t which, uint32_t first, uint32_t n) {
    if (kind == KIND_PIPE_SQ)
        stage_sq(pipe_buf(which), first, n);
    else
        stage_line(pipe_buf(which), first, n);
}

/* The generator writes piece k + 1 while DMA sends piece k. */
static frame_feed_t feed_pipe(const row_t *r) {
    frame_feed_t f = { 0u, 0u, 0u, 0u, 1 };
    const uint64_t t0 = now_ns();
    uint32_t first = 0u;
    uint32_t n = chunk_len(0u);
    uint32_t cur = 0u;
    uint64_t t;

    pipe_stage(r->kind, cur, first, n);
    f.stage_ns += now_ns() - t0;
    for (;;) {
        const uint64_t ts = now_ns();
        const uint32_t next = first + n;
        const uint32_t next_n = next < N_RECORDS ? chunk_len(next) : 0u;
        wait_t w;

        if (feed_start(r->mode, phys(pipe_buf(cur)), n * REC_BYTES) != 0) {
            f.ok = 0;
            break;
        }
        if (next_n) {
            t = now_ns();
            pipe_stage(r->kind, cur ^ 1u, next, next_n);
            f.stage_ns += now_ns() - t;
        }
        t = now_ns();
        w = feed_wait(r->mode, LOAD_IDLE, ts);
        f.wait_ns += now_ns() - t;
        if (!w.ok) {
            f.ok = 0;
            break;
        }
        if (!next_n)
            break;
        first = next;
        n = next_n;
        cur ^= 1u;
    }
    f.feed_ns = now_ns() - t0;
    return f;
}

static frame_feed_t feed_sq(const row_t *r) {
    frame_feed_t f = { 0u, 0u, 0u, 0u, 1 };
    uint32_t *d = SQ_MASK_DEST(PVR_TA_INPUT);
    const uint64_t t0 = now_ns();

    if (r->kind == KIND_GEN_SQ)
        sq_records(d, 0u, N_RECORDS);
    else
        shz_sq_memcpy32(d, src_rec, FEED_BYTES);
    f.feed_ns = now_ns() - t0;
    return f;
}

static frame_feed_t frame_feed(const row_t *r) {
    if (r->kind == KIND_GEN_SQ || r->kind == KIND_COPY_SQ)
        return feed_sq(r);
    if (r->kind == KIND_DMA)
        return feed_dma(r);
    return feed_pipe(r);
}

/* One frame: the list sent by the row's route, then waited for; its stats added. */
static int frame_run(const row_t *r, row_result_t *res, int measure) {
    pvr_stats_t st;
    frame_feed_t f;

    load_prepare();
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    f = frame_feed(r);
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
    pvr_get_stats(&st);
    if (!f.ok) {
        res->failed++;
        return 0;
    }
    if (!measure)
        return 1;
    if (res->frames && res->vbuf != (uint32_t)st.vtx_buffer_used)
        res->vbuf_changed++;
    res->vbuf = (uint32_t)st.vtx_buffer_used;
    res->feed_ns += f.feed_ns;
    res->feed_min = !res->frames || f.feed_ns < res->feed_min ? f.feed_ns : res->feed_min;
    res->feed_max = f.feed_ns > res->feed_max ? f.feed_ns : res->feed_max;
    res->stage_ns += f.stage_ns;
    res->wait_ns += f.wait_ns;
    res->iters += f.iters;
    res->reg_ns += st.reg_last_time;
    res->rnd_ns += st.rnd_last_time;
    res->frames++;
    return 1;
}

static void row_label(const row_t *r, char *out, uint32_t size) {
    if (r->kind == KIND_GEN_SQ)
        snprintf(out, size, "gen sq->ta");
    else if (r->kind == KIND_COPY_SQ)
        snprintf(out, size, "copy sq->ta");
    else if (r->kind == KIND_DMA)
        snprintf(out, size, "dma %s %s", mode_name[r->mode], load_name[r->load]);
    else
        snprintf(out, size, "pipe %s %s", r->kind == KIND_PIPE_SQ ? "sq" : "movca",
                 mode_name[r->mode]);
}

static void row_shot_name(const row_t *r, char *out, uint32_t size) {
    out[0] = '\0';
    if (r->kind == KIND_GEN_SQ)
        snprintf(out, size, "gen");
    else if (r->kind == KIND_COPY_SQ)
        snprintf(out, size, "copy");
    else if (r->kind == KIND_DMA && r->load == LOAD_IDLE)
        snprintf(out, size, "%s", mode_shot[r->mode]);
    else if (r->kind == KIND_PIPE_SQ)
        snprintf(out, size, "pipesq-%s", mode_shot[r->mode]);
    else if (r->kind == KIND_PIPE_LINE)
        snprintf(out, size, "pipeln-%s", mode_shot[r->mode]);
}

static void ta_line(const char *label, const sh4der_pvrx_ta_t *t) {
    printf("apexfeed ta %-24s: vbuf-full %lu, bins-full %lu, input-overflow %lu, "
           "input-error %lu\n",
           label, (unsigned long)t->n[SH4DER_PVRX_TA_PARAM],
           (unsigned long)t->n[SH4DER_PVRX_TA_OPB],
           (unsigned long)t->n[SH4DER_PVRX_TA_INPUT_OVERFLOW],
           (unsigned long)t->n[SH4DER_PVRX_TA_INPUT_ERR]);
}

static void row_report(const row_t *r, const row_result_t *res, const char *label) {
    const uint64_t n = res->frames ? res->frames : 1u;
    const uint64_t feed = res->feed_ns / n;
    const uint32_t per10 = (uint32_t)(feed * 10u / N_VERTS);
    const uint32_t mbs = feed ? (uint32_t)((uint64_t)FEED_BYTES * 1000u / feed) : 0u;
    uint32_t pct = 0u;

    if (r->kind == KIND_DMA && r->load != LOAD_IDLE)
        pct = load_pct10(r->load, (uint32_t)res->iters, res->feed_ns);
    printf("apexfeed row %-24s: feed %lu.%lu ns/vtx, %lu MB/s, min %lu us, max %lu us; "
           "loop %lu.%lu%%; ta reg %lu us, render %lu us, vbuf %lu%s; frames %lu, failed %lu\n",
           label, (unsigned long)(per10 / 10u), (unsigned long)(per10 % 10u),
           (unsigned long)mbs,
           (unsigned long)(res->feed_min / 1000u), (unsigned long)(res->feed_max / 1000u),
           (unsigned long)(pct / 10u), (unsigned long)(pct % 10u),
           (unsigned long)(res->reg_ns / n / 1000u), (unsigned long)(res->rnd_ns / n / 1000u),
           (unsigned long)res->vbuf, res->vbuf_changed ? " CHANGED" : "",
           (unsigned long)res->frames, (unsigned long)res->failed);
    if (r->kind == KIND_PIPE_SQ || r->kind == KIND_PIPE_LINE) {
        const uint32_t s = r->kind == KIND_PIPE_SQ ? STAGE_GEN_SQ : STAGE_GEN_LINE;

        printf("apexfeed pipe %-23s: cpu writing %lu ns/vtx (alone %lu), waiting on dma %lu "
               "ns/vtx\n",
               label, (unsigned long)(res->stage_ns / n / N_VERTS),
               (unsigned long)(stage_alone_ns[s] / N_VERTS),
               (unsigned long)(res->wait_ns / n / N_VERTS));
    }
}

static int row_skipped(const row_t *r) {
    if (r->kind == KIND_GEN_SQ || r->kind == KIND_COPY_SQ)
        return 0;
    return (int)ch_bad[mode_ch(r->mode)];
}

static void row_run(const row_t *r) {
    char label[48];
    char shot[24];
    row_result_t res __attribute__((aligned(8)));
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t ta1;
    sh4der_pvrx_ta_t ta;
    uint32_t f;

    row_label(r, label, sizeof label);
    if (row_skipped(r)) {
        printf("apexfeed row %-24s: skipped (channel held, stopped or failed earlier)\n",
               label);
        return;
    }
    printf("apexfeed start %s\n", label);
    shz_memset8(&res, 0u, sizeof res);
    sh4der_pvrx_ta_errors(&ta0);
    for (f = 0u; f < WARM_FRAMES + MEAS_FRAMES; f++)
        if (!frame_run(r, &res, f >= WARM_FRAMES))
            break;
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&ta1, &ta0, &ta);
    row_report(r, &res, label);
    if (sh4der_pvrx_ta_any(&ta))
        ta_line(label, &ta);
    row_shot_name(r, shot, sizeof shot);
    if (shot[0] && !res.failed) {
        vid_waitvbl();
        vid_waitvbl();
        sh4der_netshot(shot);
    }
}

static void dma_rows(uint32_t mode) {
    uint32_t load;

    for (load = 0u; load < N_LOADS; load++) {
        const row_t r = { KIND_DMA, mode, load };

        row_run(&r);
    }
}

static void pipe_rows(uint32_t kind) {
    uint32_t mode;

    for (mode = 0u; mode < N_MODES; mode++) {
        const row_t r = { kind, mode, LOAD_IDLE };

        row_run(&r);
    }
}

static void base_rows(void) {
    uint32_t load;

    for (load = LOAD_XFORM; load < N_LOADS; load++) {
        base_rate[load] = base_run(load);
        printf("apexfeed base %s loop alone: %lu per ms\n", load_name[load],
               (unsigned long)((uint64_t)base_rate[load].iters * 1000000u
                               / base_rate[load].ns));
    }
}

static void dma_state_line(void) {
    printf("apexfeed dmaor %08lx; ch1 chcr %08lx, ch2 chcr %08lx, ch3 chcr %08lx; "
           "skip ch1 %lu ch2 %lu ch3 %lu\n",
           (unsigned long)dmaor_start, (unsigned long)ch_saved[1].chcr,
           (unsigned long)ch_saved[2].chcr, (unsigned long)ch_saved[3].chcr,
           (unsigned long)ch_bad[1], (unsigned long)ch_bad[2], (unsigned long)ch_bad[3]);
}

int main(int argc, char **argv) {
    const row_t gen = { KIND_GEN_SQ, 0u, LOAD_IDLE };
    const row_t copy = { KIND_COPY_SQ, 0u, LOAD_IDLE };
    pvr_ptr_t tex;
    uint32_t s;
    uint32_t mode;

    (void)argc;
    (void)argv;
    sh4der_reset_install();
    printf("apexfeed %s: %lu vertices, %lu bytes a frame\n", FEED_TEXT(FEED_TAG),
           (unsigned long)N_VERTS, (unsigned long)FEED_BYTES);
    pvr_start();
    sh4der_netshot_files(SHOT_PREFIX);
    tex = pvr_mem_malloc(sizeof tex_texels);
    texture_build(tex);
    header_build(tex);
    tables_build();
    source_build();
    printf("apexfeed header word 0: compiled %08lx, in the records %08lx\n",
           (unsigned long)hdr_words()[0], (unsigned long)src_rec[0]);
    dma_save();
    dma_state_line();
    base_rows();
    for (s = 0u; s < N_STAGES; s++)
        stage_row(s);
    row_run(&gen);
    row_run(&copy);
    for (mode = 0u; mode < N_MODES; mode++)
        dma_rows(mode);
    pipe_rows(KIND_PIPE_SQ);
    pipe_rows(KIND_PIPE_LINE);
    dma_restore();
    pvr_stop(tex);
    printf("apexfeed done\n");
    return 0;
}
