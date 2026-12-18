/* SH4DER-PVR: the tile accelerator feeder, the Dreamcast side

   sh4der_apexfeed.c
   The effect: nothing on screen. Vertex records built in RAM reach the tile accelerator by
     DMA channel 2 while the CPU does other work.
   Use it for: geometry that is built once and sent many times.

   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE). Nothing of KallistiOS is
   copied or changed.
*/

/* A send programs DMA channel 2 through KallistiOS's dma_transfer (32-byte units, source
   counting up, burst, no end interrupt) and then starts the graphics chip's TA DMA through its
   three registers, the way KallistiOS's pvr_dma_load_ta does, but without writing the whole
   range back from the cache each time. A send has ended when the channel shows its end flag
   and the graphics chip's start register reads 0. Only channel 2 is written. DMAOR is only
   read, unless a send leaves an address error in it: then the value read at init is written
   back, so the other channels run again. Compiles to nothing off the Dreamcast. */

#ifdef _arch_dreamcast

#include <kos.h>
#include <arch/dmac.h>
#include <sh4zam/shz_mem.h>
#include "sh4der_apexfeed.h"

/* The SH-4's DMA controller, channel 2. */
#define DMAC_CH2       0xffa00020u
#define DMAC_SAR       0x00u
#define DMAC_DAR       0x04u
#define DMAC_TCR       0x08u
#define DMAC_CHCR      0x0cu
#define DMAC_DMAOR     0xffa00040u
#define CHCR_DE        (1u << 0)                /* the channel is enabled */
#define CHCR_TE        (1u << 1)                /* the channel's count has run out */
#define DMAOR_DME      (1u << 0)                /* the DMA unit is on */
#define DMAOR_NMIF     (1u << 1)
#define DMAOR_AE       (1u << 2)
#define DMAOR_STOPPED  (DMAOR_NMIF | DMAOR_AE)  /* either flag stops all four channels */

/* The graphics chip's TA DMA. */
#define C2DSTAT        0xa05f6800u              /* destination */
#define C2DLEN         0xa05f6804u              /* length in bytes */
#define C2DST          0xa05f6808u              /* 1 starts it; reads 0 once it has ended */
#define TA_INPUT_PHYS  0x10000000u

/* The G1 bus DMA the GD-ROM drive uses: reads non-zero while a transfer runs. */
#define G1_DMA_STATUS  0xa05f7418u

#define PHYS_MASK      0x1fffffffu
#define UNCACHED_BASE  0xa0000000u

#define REG32(a)       (*(volatile uint32_t *)(uintptr_t)(a))

typedef struct {
    uint32_t sar;
    uint32_t dar;
    uint32_t tcr;
    uint32_t chcr;
    uint32_t dmaor;
    irq_cb_t end_irq;
} saved_t;

typedef struct {
    uint32_t on;
    uint32_t running;
    uint32_t sq_open;
    uint32_t pauses;
    uint32_t bytes;                             /* the running send's length */
} feed_state_t;

static const dma_config_t feed_cfg = {
    .channel = DMA_CHANNEL_2,
    .request = DMA_REQUEST_EXTERNAL_MEM_TO_DEV,
    .unit_size = DMA_UNITSIZE_32BYTE,
    .src_mode = DMA_ADDRMODE_INCREMENT,
    .dst_mode = DMA_ADDRMODE_FIXED,
    .transmit_mode = DMA_TRANSMITMODE_BURST,
};

static volatile feed_state_t feed;
static sh4der_apexfeed_stats_t counts;
static saved_t saved;

static volatile uint32_t *ch2_reg(uint32_t reg) {
    return (volatile uint32_t *)(uintptr_t)(DMAC_CH2 + reg);
}

static uint32_t phys(const void *p) {
    return (uint32_t)(uintptr_t)p & PHYS_MASK;
}

/* 1 while channel 2 is enabled and its count has not run out. */
static int ch2_running(void) {
    return (*ch2_reg(DMAC_CHCR) & (CHCR_DE | CHCR_TE)) == CHCR_DE;
}

/* Turns channel 2 off; the read first lets the write clear a set end flag. */
static void ch2_off(void) {
    (void)*ch2_reg(DMAC_CHCR);
    *ch2_reg(DMAC_CHCR) = 0u;
}

/* Puts DMAOR back after a stop flag. 1 when a flag was found. */
static int dmaor_recover(void) {
    if (!(REG32(DMAC_DMAOR) & DMAOR_STOPPED))
        return 0;
    REG32(DMAC_DMAOR) = saved.dmaor;
    return 1;
}

/* A short wait on CPU registers only, about 2.5 us, so a poll loop does not keep the
   peripheral bus busy. */
static void spin(void) {
    uint32_t n = SH4DER_APEXFEED_SPIN;

    __asm__ __volatile__("1: dt %0\n\t"
                         "bf 1b"
                         : "+r"(n)
                         :
                         : "t");
}

/* ---- start and end of a send; each runs with interrupts off ---- */

/* Ends a send whose channel and TA DMA have both finished. */
static int send_end(void) {
    const int stopped = dmaor_recover();

    ch2_off();
    feed.running = 0u;
    if (stopped) {
        counts.failed++;
        return SH4DER_APEXFEED_ERR_FAILED;
    }
    counts.sends++;
    counts.bytes += feed.bytes;
    return SH4DER_APEXFEED_OK;
}

/* Stops a send that is overdue or stuck behind a stop flag. */
static int send_abort(void) {
    if (!feed.running)
        return SH4DER_APEXFEED_OK;
    REG32(C2DST) = 0u;
    ch2_off();
    (void)dmaor_recover();
    feed.running = 0u;
    counts.failed++;
    return SH4DER_APEXFEED_ERR_FAILED;
}

static int send_check(void) {
    if (!feed.on)
        return SH4DER_APEXFEED_ERR_OFF;
    if (feed.running)
        return SH4DER_APEXFEED_ERR_RUNNING;
    if (feed.sq_open)
        return SH4DER_APEXFEED_ERR_SQ_OPEN;
    if (feed.pauses)
        return SH4DER_APEXFEED_ERR_PAUSED;
    if (REG32(G1_DMA_STATUS) != 0u)
        return SH4DER_APEXFEED_ERR_GDROM;
    if (ch2_running() || REG32(C2DST) != 0u)
        return SH4DER_APEXFEED_ERR_CHANNEL;
    return SH4DER_APEXFEED_OK;
}

static int send_start(const void *src, size_t bytes) {
    if (dma_transfer(&feed_cfg, 0u, phys(src), bytes, NULL) != 0)
        return SH4DER_APEXFEED_ERR_CHANNEL;
    REG32(C2DSTAT) = TA_INPUT_PHYS;
    REG32(C2DLEN) = (uint32_t)bytes;
    REG32(C2DST) = 1u;
    feed.bytes = (uint32_t)bytes;
    feed.running = 1u;
    return SH4DER_APEXFEED_OK;
}

static int refuse(int rc) {
    const int old = irq_disable();

    counts.refused++;
    irq_restore(old);
    return rc;
}

/* ---- the calls ---- */

int sh4der_apexfeed_init(void) {
    const uint32_t dmaor = REG32(DMAC_DMAOR);

    if (feed.on)
        return SH4DER_APEXFEED_OK;
    if (!(dmaor & DMAOR_DME) || (dmaor & DMAOR_STOPPED))
        return SH4DER_APEXFEED_ERR_CHANNEL;
    if (ch2_running() || REG32(C2DST) != 0u)
        return SH4DER_APEXFEED_ERR_CHANNEL;
    saved.sar = *ch2_reg(DMAC_SAR);
    saved.dar = *ch2_reg(DMAC_DAR);
    saved.tcr = *ch2_reg(DMAC_TCR);
    saved.chcr = *ch2_reg(DMAC_CHCR);
    saved.dmaor = dmaor;
    saved.end_irq = irq_get_handler(EXC_DMAC_DMTE2);
    shz_memset8(&counts, 0u, sizeof counts);
    feed.running = 0u;
    feed.sq_open = 0u;
    feed.pauses = 0u;
    feed.bytes = 0u;
    feed.on = 1u;
    return SH4DER_APEXFEED_OK;
}

int sh4der_apexfeed_shutdown(void) {
    int rc;

    if (!feed.on)
        return SH4DER_APEXFEED_OK;
    rc = sh4der_apexfeed_wait(SH4DER_APEXFEED_TIMEOUT_US);
    feed.on = 0u;
    if (REG32(C2DST) != 0u)
        return SH4DER_APEXFEED_ERR_FAILED;      /* the TA DMA did not stop: leave the channel */
    ch2_off();
    *ch2_reg(DMAC_SAR) = saved.sar;
    *ch2_reg(DMAC_DAR) = saved.dar;
    *ch2_reg(DMAC_TCR) = saved.tcr;
    *ch2_reg(DMAC_CHCR) = saved.chcr & ~(CHCR_DE | CHCR_TE);
    irq_set_handler(EXC_DMAC_DMTE2, saved.end_irq.hdl, saved.end_irq.data);
    return rc;
}

void sh4der_apexfeed_header(pvr_poly_hdr_t *out, const pvr_poly_cxt_t *cxt) {
    pvr_poly_compile(out, cxt);
    out->m0.strip_len = PVR_STRIP_LEN_6;    /* the TA keeps up to 6 triangles a strip */
}

/* Word by word through the aliasing type: the header was just written through bitfields,
   and a plain uint32_t read may be moved before those writes. */
void sh4der_apexfeed_put_header(uint32_t dst[SH4DER_APEXFEED_RECORD_WORDS],
                                const pvr_poly_hdr_t *hdr) {
    const sh4der_apexfeed_word_t *w = (const sh4der_apexfeed_word_t *)(const void *)hdr;
    uint32_t i;

    for (i = 0u; i < SH4DER_APEXFEED_RECORD_WORDS; i++)
        dst[i] = w[i];
}

int sh4der_apexfeed_wback(const void *buf, size_t bytes) {
    const uint8_t *p = (const uint8_t *)buf;
    const uint8_t *end = p + bytes;
    const uint8_t *last = end - SH4DER_APEXFEED_RECORD;

    if (!sh4der_apexfeed_fits(buf, bytes))
        return SH4DER_APEXFEED_ERR_ALIGN;
    for (; p < end; p += SH4DER_APEXFEED_RECORD)
        __asm__ __volatile__("ocbwb @%0" : : "r"(p) : "memory");
    /* The uncached read goes out on the bus after the write-backs, so it returns only once
       they are in RAM. */
    (void)*(volatile const uint32_t *)(uintptr_t)(phys(last) | UNCACHED_BASE);
    return SH4DER_APEXFEED_OK;
}

int sh4der_apexfeed_send(const void *src, size_t bytes) {
    int old;
    int rc;

    if (!sh4der_apexfeed_fits(src, bytes))
        return refuse(SH4DER_APEXFEED_ERR_ALIGN);
    if (sh4der_apexfeed_poll() == SH4DER_APEXFEED_BUSY)
        return refuse(SH4DER_APEXFEED_ERR_RUNNING);
    old = irq_disable();
    rc = send_check();
    if (rc == SH4DER_APEXFEED_OK)
        rc = send_start(src, bytes);
    if (rc != SH4DER_APEXFEED_OK)
        counts.refused++;
    irq_restore(old);
    return rc;
}

int sh4der_apexfeed_poll(void) {
    int old;
    int rc;

    if (!feed.running)
        return SH4DER_APEXFEED_OK;
    if (!(*ch2_reg(DMAC_CHCR) & CHCR_TE))
        return SH4DER_APEXFEED_BUSY;
    if (REG32(C2DST) != 0u)
        return SH4DER_APEXFEED_BUSY;
    old = irq_disable();
    rc = feed.running ? send_end() : SH4DER_APEXFEED_OK;
    irq_restore(old);
    return rc;
}

/* 1 when the wait started at t0 has run out, or a stop flag means the send cannot end. */
static int wait_overdue(uint64_t t0, uint32_t timeout_us) {
    if (REG32(DMAC_DMAOR) & DMAOR_STOPPED)
        return 1;
    return timer_us_gettime64() - t0 > timeout_us;
}

static int abort_now(void) {
    const int old = irq_disable();
    const int rc = send_abort();

    irq_restore(old);
    return rc;
}

int sh4der_apexfeed_wait(uint32_t timeout_us) {
    const uint64_t t0 = timer_us_gettime64();
    uint32_t polls = 0u;

    for (;;) {
        const int rc = sh4der_apexfeed_poll();

        if (rc != SH4DER_APEXFEED_BUSY)
            return rc;
        polls++;
        if (polls % SH4DER_APEXFEED_POLLS_PER_CLOCK == 0u && wait_overdue(t0, timeout_us))
            return abort_now();
        spin();
    }
}

int sh4der_apexfeed_sq_begin(void) {
    int old;
    int rc = SH4DER_APEXFEED_OK;

    if (sh4der_apexfeed_poll() == SH4DER_APEXFEED_BUSY)
        return refuse(SH4DER_APEXFEED_ERR_RUNNING);
    old = irq_disable();
    if (feed.running) {
        counts.refused++;
        rc = SH4DER_APEXFEED_ERR_RUNNING;
    } else {
        feed.sq_open = 1u;
    }
    irq_restore(old);
    return rc;
}

void sh4der_apexfeed_sq_end(void) {
    feed.sq_open = 0u;
}

int sh4der_apexfeed_pause(uint32_t timeout_us) {
    const int old = irq_disable();

    feed.pauses++;
    irq_restore(old);
    return sh4der_apexfeed_wait(timeout_us);
}

void sh4der_apexfeed_resume(void) {
    const int old = irq_disable();

    if (feed.pauses)
        feed.pauses--;
    irq_restore(old);
}

void sh4der_apexfeed_stats(sh4der_apexfeed_stats_t *out) {
    const int old = irq_disable();

    out->bytes = counts.bytes;
    out->sends = counts.sends;
    out->failed = counts.failed;
    out->refused = counts.refused;
    out->pad = 0u;
    irq_restore(old);
}

#endif /* _arch_dreamcast */
