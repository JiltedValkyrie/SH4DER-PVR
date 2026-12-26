/* SH4DER-PVR: pvrx, a layer over KallistiOS's PVR driver: the Dreamcast side

   sh4der_pvrx.c
   Maturity: wiki/features.md
   The effect: nothing on screen. Shorter frames where a render target pass is
     waited for, a copy of video memory in RAM, a flag when the tile
     accelerator ran out.
   Developed for: this library's own render target passes and console tests.
   Use it for: any KallistiOS program that renders to a texture every frame,
     reads a render target back, or wants to know that a frame overflowed.

   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE); it needs a current one
   (written against 568c3404, 2026-10-11). Nothing of KallistiOS is copied or changed.
*/

/* Every function here comes from a test program; the comment over each names the file. A sequence marked "do not
   change without re-measuring" is one a program's timing depends on: change it only after a console run.
   No maths in this file: counts, register writes and KallistiOS calls. Compiles to nothing off the Dreamcast. */

#ifdef _arch_dreamcast

#include <kos.h>
#include <stdlib.h>
#include <ksma_sqsend.h>
#include "sh4der_pvrx.h"

#define REG32(a) (*(volatile uint32_t *)(a))

/* ---- 1. the polled waits ---------------------------------------------------------------------------------------------
   Source: demo/psm/patches/a3e_poll.diff (rd_evt, rd_hook, scene_finish_, wait_ready_, wait_done_), the count form of
   demo/psm/compare/c4_spike.c test 8b.
   Figures: the hardware ledger (wiki/hardware/).
   Replaces: pvr_wait_ready and pvr_wait_render_done, which sleep and wake on the 100 Hz tick.
   Fallback: not hooked, the render-done wait is KallistiOS's.
   Interrupts stay on: the spin reads a counter the handler writes. */

static asic_evt_handler_entry_t rd_prev;
static volatile uint32_t rd_n;            /* render-done events seen */
static uint32_t rd_want;                  /* scenes finished since the hook */
static int rd_hooked;
static int rd_wake;                       /* any hook: also reschedule at once (thd_schedule), no polling */
static unsigned long wait_timeouts;

/* KallistiOS's handler first, then the count. Do not change without re-measuring. */
static void rd_evt(uint32_t code, void *data) {
    (void)data;
    if (rd_prev.hdl) rd_prev.hdl(code, rd_prev.data);
    rd_n++;
    if (rd_wake) thd_schedule(true);        /* set by any non-zero hook: KallistiOS's handler wakes the sleeper (genwait_wake_all) but does not reschedule, so without this the wake waits for the next scheduler tick; its ready-wait handler does reschedule (pvr_irq.c). */
}

int sh4der_pvrx_wait_hook(int on) {
    rd_wake = on != 0;                       /* any hook is the woken wait */
    if (on && !rd_hooked) {
        pvr_wait_render_done();           /* a render still in flight would fire the handler after the counters are zeroed: rd_n one ahead of rd_want for ever, the polled wait then returns at once and the backstop sleeps. Returns at once when idle. */
        rd_n = 0u; rd_want = 0u; wait_timeouts = 0ul;
        rd_prev = asic_evt_set_handler(ASIC_EVT_PVR_RENDERDONE_TSP, rd_evt, NULL);
        rd_hooked = rd_prev.hdl != NULL;
        if (!rd_hooked) asic_evt_set_handler(ASIC_EVT_PVR_RENDERDONE_TSP, NULL, NULL);   /* none to chain: KallistiOS's waits */
    } else if (!on && rd_hooked) {
        asic_evt_set_handler(ASIC_EVT_PVR_RENDERDONE_TSP, rd_prev.hdl, rd_prev.data);    /* KallistiOS's own back */
        rd_hooked = 0;
    }
    return rd_hooked;
}

static int scene_wrapped;                 /* 1 once the link-time wrap (src/sh4der_pvrx_wrap.c) has counted a scene */
static int begin_wrapped;                 /* 1 once the begin wrap (src/sh4der_pvrx_wrap_begin.c) has seen a scene begin */
static sh4der_pvrx_guard_t guard;         /* the wait guard: the header's section 1b */

/* A wait for ready inside an open scene, or a scene ended where the guard could not see it. With SH4DER_PVRX_STRICT the
   program stops here with the message on the debug log; the fault catcher, when linked, shows the exit. */
static void guard_report(const char *what) {
#if SH4DER_PVRX_STRICT
    dbglog(DBG_ERROR, "pvrx: %s\n", what);
    abort();
#else
    (void)what;
#endif
}

static void (*watch_begun)(void);       /* the scene watch: the DMA queue's gate */
static void (*watch_finished)(void);

void sh4der_pvrx_scene_watch(void (*begun)(void), void (*finished)(void)) {
    watch_begun = begun;
    watch_finished = finished;
}

static void guard_begin(void) {
    if (!sh4der_pvrx_guard_begin(&guard))
        guard_report("a scene began while the one before was still open: it was ended with a plain pvr_scene_finish. "
                     "End every scene through sh4der_pvrx_scene_finish, or link src/sh4der_pvrx_wrap.c");
    if (watch_begun)
        watch_begun();
}

/* 1 when a wait for ready may go on; 0 inside an open scene (counted and reported). */
static int guard_ready(const char *which) {
    if (sh4der_pvrx_guard_ready(&guard)) return 1;
    guard_report(which);
    return 0;
}

static void guard_finish(void) {
    sh4der_pvrx_guard_finish(&guard);
    if (watch_finished)
        watch_finished();
}

/* The wrap's count: every pvr_scene_finish in the program, plain or ours, comes here after the real one. */
void sh4der_pvrx_scene_noted(void) {
    scene_wrapped = 1;
    if (rd_hooked) rd_want++;
    guard_finish();
}

int sh4der_pvrx_wrapped(void) { return scene_wrapped; }

int sh4der_pvrx_scene_finish(void) {
    const int r = pvr_scene_finish();       /* with the wrap linked this is the wrapped call, which has counted the scene already */

    if (!scene_wrapped) {
        if (rd_hooked) rd_want++;
        guard_finish();
    }
    return r;
}

/* The begin wrap's note: every pvr_scene_begin in the program comes here after the real one. */
void sh4der_pvrx_scene_begin_noted(void) {
    begin_wrapped = 1;
    guard_begin();
}

int sh4der_pvrx_begin_wrapped(void) { return begin_wrapped; }

void sh4der_pvrx_scene_begun(void) {
    if (!begin_wrapped) guard_begin();
}

void sh4der_pvrx_scene_begin(void) {
    pvr_scene_begin();                      /* with the begin wrap linked this is the wrapped call, which has noted it */
    sh4der_pvrx_scene_begun();
}

#ifdef SH4DER_PVRX_HAVE_RTT
int sh4der_pvrx_scene_begin_rtt(pvr_ptr_t txr, uint32_t render_w, uint32_t render_h, uint32_t stride_px) {
    const int r = pvr_scene_begin_rtt(txr, render_w, render_h, stride_px);

    if (r == 0) sh4der_pvrx_scene_begun();   /* a refused begin opens no scene */
    return r;
}
#endif

/* Time one wait and count it (the guard's waits, timeouts and slow ones; wait_timeouts since the hook). */
static int timed(int r, uint64_t t0) {
    const uint64_t us = timer_us_gettime64() - t0;

    sh4der_pvrx_guard_waited(&guard, us > 0xffffffffu ? 0xffffffffu : (uint32_t)us, r);
    if (r < 0) wait_timeouts++;
    return r;
}

int sh4der_pvrx_wait_ready_poll(uint32_t timeout_us) {
    const uint64_t t0 = timer_us_gettime64();

    if (!guard_ready("sh4der_pvrx_wait_ready_poll inside an open scene: KallistiOS reports ready only after the scene's "
                     "finish has sent every list pvr_init gave room to. Finish the scene first"))
        return SH4DER_PVRX_WAIT_MISUSE;
    while (pvr_check_ready() < 0)
        if (timer_us_gettime64() - t0 > timeout_us) return timed(-1, t0);
    return timed(0, t0);
}

/* The render-done wait, untimed: KallistiOS's sleeping one, or the count with the hook in its old polled mode. */
static int render_done(uint32_t timeout_us) {
    uint64_t t0;

    if (!rd_hooked || rd_wake) return pvr_wait_render_done();   /* mode 2: a sleeping wait, woken at once by the handler */
    t0 = timer_us_gettime64();
    while (sh4der_pvrx_wait_behind(rd_n, rd_want))
        if (timer_us_gettime64() - t0 > timeout_us) { rd_want = rd_n; return -1; }
    return 0;
}

int sh4der_pvrx_wait_render_done_poll(uint32_t timeout_us) {
    const uint64_t t0 = timer_us_gettime64();

    return timed(render_done(timeout_us), t0);
}

int sh4der_pvrx_wait_idle(void) {
    const uint64_t t0 = timer_us_gettime64();
    int r;

    if (!guard_ready("sh4der_pvrx_wait_idle inside an open scene: KallistiOS reports ready only after the scene's finish "
                     "has sent every list pvr_init gave room to. Finish the scene first"))
        return SH4DER_PVRX_WAIT_MISUSE;
    r = pvr_wait_ready();                   /* stays sleeping: a console stall separates ready from render-done */
    if (render_done(SH4DER_PVRX_WAIT_US) < 0) r = -1;
    if (pvr_wait_render_done() < 0) r = -1;   /* backstop: returns at once when idle (pvr_scene.c) */
    return timed(r, t0);
}

unsigned long sh4der_pvrx_wait_timeouts(void) { return wait_timeouts; }

unsigned long sh4der_pvrx_wait_misuse(void) { return guard.misuse; }

int sh4der_pvrx_frame_check(sh4der_pvrx_frame_t *f) {
    return sh4der_pvrx_guard_frame(&guard, timer_us_gettime64(), f);
}

const sh4der_pvrx_guard_t *sh4der_pvrx_guard(void) { return &guard; }

/* ---- 1c. the clear guard ---------------------------------------------------------------------------------------------- */

void sh4der_pvrx_clear_hdr(pvr_poly_hdr_t *hdr, pvr_list_t list) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, list);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.alpha = PVR_ALPHA_ENABLE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(hdr, &cxt);
}

int sh4der_pvrx_clear(const pvr_poly_hdr_t *hdr, float x0, float y0, float x1, float y1, uint32_t argb) {
    uint32_t sq;
    unsigned i;

#ifndef NDEBUG   /* checked in a debug build only: sh4der_pvrx_clear_hdr compiles it once */
    if (!sh4der_pvrx_clear_hdr_ok((const uint32_t *)hdr)) {
        sh4der_pvrx_guard_clear_bad(&guard);
        guard_report("sh4der_pvrx_clear: the header writes depth or was never compiled, so shapes drawn over the clear "
                     "would lose triangles. Compile it with sh4der_pvrx_clear_hdr");
        return 0;
    }
#endif
    sq = ksma_sqsend_begin();
    sq = ksma_sqsend_hdr(sq, hdr);
    for (i = 0; i < 4u; i++) {
        const uint32_t flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

        sq = ksma_sqsend_vtx(sq, flags, (i & 1u) ? x1 : x0, (i & 2u) ? y1 : y0,
                             SH4DER_PVRX_CLEAR_Z, 0.0f, 0.0f, argb);
    }
    ksma_sqsend_end(sq);
    return 1;
}

int sh4der_pvrx_over(float z, const char *who) {
    if (sh4der_pvrx_over_ok(z)) return 1;
    sh4der_pvrx_guard_clear_bad(&guard);
#if SH4DER_PVRX_STRICT
    dbglog(DBG_ERROR, "pvrx: %s: a shape at depth %g is drawn over a clear; keep it at SH4DER_PVRX_OVER_Z (%g) or "
                      "nearer, or it ties with the clear and loses triangles\n", who ? who : "?", (double)z,
           (double)SH4DER_PVRX_OVER_Z);
    abort();
#else
    (void)who;
#endif
    return 0;
}

/* ---- 2. video memory to RAM by PVR-DMA -------------------------------------------------------------------------------
   Source: demo/psm/bench/bench_h1.c (pd_start, pd_busy, pd_end), the same in demo/psm/compare/c4_spike.c with its test 7
   (t_dma: the end polled and by interrupt); demo/psm/spike/ab_spike.c for the 32-bit area form.
   Figures: the hardware ledger (wiki/hardware/). The end is ISTNRM bit 11, event 0x000b; KallistiOS's ASIC_EVT_PVR_DMA is another
   DMA's.
   Replaces: nothing. KallistiOS has no download.
   NEVER USE DURING A DISC READ: PVR-DMA shares DMAC channel 0 (DDT mode) with GD-ROM G1 DMA (BUS-060, BUS-074).
   Use only for lazy hot-swaps when VRAM is low and you need to emergency-swap an asset without using the SH-4,
   through the DMA queue (sh4der_dmaq). Use CPU pvr_txr_load for normal loads and uploads between scenes.
   Fallback: none; a refused or timed-out copy returns -1 and the caller reads video memory itself (slow) or skips. */

#define SB_ISTNRM   REG32(0xa05f6900)
#define SB_PDSTAP   REG32(0xa05f7c00)
#define SB_PDSTAR   REG32(0xa05f7c04)
#define SB_PDLEN    REG32(0xa05f7c08)
#define SB_PDDIR    REG32(0xa05f7c0c)
#define SB_PDTSEL   REG32(0xa05f7c10)
#define SB_PDEN     REG32(0xa05f7c14)
#define SB_PDST     REG32(0xa05f7c18)
#define SB_PDAPRO   REG32(0xa05f7c80)
#define ISTNRM_PVR_DMA (1u << 11)
/* SB_PDAPRO: the security code 0x6702 with the address range the console tests set
   (bench_h1.c pd_start). Measured for the download only. */
#define PDAPRO_TESTED 0x6702007fu
#define PDDIR_TO_PVR 0u
#define PDDIR_TO_RAM 1u
#define EVT_PVR_DMA_END 0x000bu            /* the same bit as an event code: register 0, bit 11 */

static volatile uint32_t dma_ended;
static int dma_claimed;                    /* 1 while the DMA queue owns the channel and its interrupt */

void sh4der_pvrx_dma_claim(int on) {
    dma_claimed = on != 0;
}

static void dma_evt(uint32_t code, void *data) {
    (void)code; (void)data;
    dma_ended = 1u;
}

/* The order and the values of these writes (bench_h1.c pd_start). Do not change without re-measuring. */
int sh4der_pvrx_vram_download_start(void *dst, pvr_ptr_t vram, uint32_t bytes, int area) {
    if (!vram || !sh4der_pvrx_dma_ok(dst, bytes)) return -1;
    if (sh4der_pvrx_vram_download_busy())
        return -1;   /* one channel: a running upload or download keeps it */
    /* dst is whole 32-byte lines the copy overwrites: drop its cached lines, never write them back
       (a purge would also link KallistiOS's 16 KB purge-all buffer). */
    dcache_inval_range((uintptr_t)dst, bytes);
    SB_PDEN = 0;
    SB_ISTNRM = ISTNRM_PVR_DMA;
    SB_PDAPRO = PDAPRO_TESTED;
    SB_PDSTAP = sh4der_pvrx_dma_src((uint32_t)(uintptr_t)vram, area);
    SB_PDSTAR = sh4der_pvrx_dma_dst((uint32_t)(uintptr_t)dst);
    SB_PDLEN = bytes;
    SB_PDDIR = PDDIR_TO_RAM;
    SB_PDTSEL = 0;
    SB_PDEN = 1;
    SB_PDST = 1;
    return 0;
}

int sh4der_pvrx_vram_download_busy(void) { return (SB_PDST & 1u) != 0; }

/* As bench_h1.c pd_end. Do not change without re-measuring. */
void sh4der_pvrx_vram_download_end(void) {
    if (sh4der_pvrx_vram_download_busy()) SB_PDST = 0;
    SB_PDEN = 0;
    SB_ISTNRM = ISTNRM_PVR_DMA;
}

/* The two ends of c4_spike.c t_dma. By interrupt: the handler goes on before the start and comes off after, as there.
   Polled: bench_h1.c t_pvrdma's loop, the busy bit read as fast as the timer allows (one test read it once in
   250 us or 1 ms, because reading it slows the copy; a client that wants that uses start / busy / end). */
/* The end interrupt for a blocking copy. The old end bit is cleared first, so a copy that
   ended without its _end call cannot end the next one at once. */
static void dma_irq_on(void) {
    dma_ended = 0u;
    SB_ISTNRM = ISTNRM_PVR_DMA;
    asic_evt_set_handler(EVT_PVR_DMA_END, dma_evt, NULL);
    asic_evt_enable(EVT_PVR_DMA_END, ASIC_IRQ_DEFAULT);
}

static void dma_irq_off(void) {
    asic_evt_disable(EVT_PVR_DMA_END, ASIC_IRQ_DEFAULT);
    asic_evt_remove_handler(EVT_PVR_DMA_END);
}

int sh4der_pvrx_vram_download(void *dst, pvr_ptr_t vram, uint32_t bytes, int area,
                              int end_mode, uint32_t timeout_us) {
    const int irq = end_mode == SH4DER_PVRX_END_IRQ;
    uint64_t t0;
    int ended;

    if (!vram || !sh4der_pvrx_dma_ok(dst, bytes))
        return -1;
    if (dma_claimed || sh4der_pvrx_vram_download_busy())
        return -1;   /* one channel: the queue, or a running copy either way, keeps it */
    if (irq)
        dma_irq_on();
    if (sh4der_pvrx_vram_download_start(dst, vram, bytes, area) != 0) {
        if (irq)
            dma_irq_off();
        return -1;
    }
    t0 = timer_us_gettime64();
    if (irq) {
        while (!dma_ended && timer_us_gettime64() - t0 < timeout_us) { }
        ended = dma_ended != 0u;
        dma_irq_off();
    } else {
        while (sh4der_pvrx_vram_download_busy() && timer_us_gettime64() - t0 < timeout_us) { }
        ended = !sh4der_pvrx_vram_download_busy();
    }
    sh4der_pvrx_vram_download_end();
    return ended ? 0 : -1;
}

/* ---- 2b. RAM to video memory by PVR-DMA --------------------------------------------------
   The download's register sequence with SB_PDDIR 0 (system memory to the PVR). The source's
   cache lines are written back first, so the channel reads what the CPU wrote.
   Figures: the hardware ledger (wiki/hardware/).
   Replaces: the CPU copy (store queues) for a texture the CPU need not wait on.
   Fallback: a refused or timed-out copy returns -1; the caller copies another way or
   tries again later. */

int sh4der_pvrx_vram_upload_busy(void) {
    return sh4der_pvrx_vram_download_busy();
}

void sh4der_pvrx_vram_upload_end(void) {
    sh4der_pvrx_vram_download_end();
}

int sh4der_pvrx_vram_upload_start(pvr_ptr_t vram, const void *src, uint32_t bytes, int area) {
    if (!vram || !sh4der_pvrx_dma_ok(src, bytes))
        return -1;
    if (sh4der_pvrx_vram_upload_busy())
        return -1;
    dcache_wback_range((uintptr_t)src, bytes);
    SB_PDEN = 0;
    SB_ISTNRM = ISTNRM_PVR_DMA;
    SB_PDAPRO = PDAPRO_TESTED;
    SB_PDSTAP = sh4der_pvrx_dma_src((uint32_t)(uintptr_t)vram, area);
    SB_PDSTAR = sh4der_pvrx_dma_dst((uint32_t)(uintptr_t)src);
    SB_PDLEN = bytes;
    SB_PDDIR = PDDIR_TO_PVR;
    SB_PDTSEL = 0;
    SB_PDEN = 1;
    SB_PDST = 1;
    return 0;
}

/* Ended by the interrupt, as the download's IRQ end: the busy bit is not read while the copy
   runs. */
int sh4der_pvrx_vram_upload(pvr_ptr_t vram, const void *src, uint32_t bytes, int area,
                            uint32_t timeout_us) {
    if (!vram || !sh4der_pvrx_dma_ok(src, bytes) || dma_claimed || sh4der_pvrx_vram_upload_busy())
        return -1;
    dma_irq_on();
    if (sh4der_pvrx_vram_upload_start(vram, src, bytes, area) != 0) {
        dma_irq_off();
        return -1;
    }
    const uint64_t t0 = timer_us_gettime64();
    while (!dma_ended && timer_us_gettime64() - t0 < timeout_us)
        ;
    const int ended = dma_ended != 0u;
    dma_irq_off();
    sh4der_pvrx_vram_upload_end();
    return ended ? 0 : -1;
}

static uint32_t txr_copied;    /* texture copies that ended */
static uint32_t txr_refused;   /* texture copies refused, or failed */

/* A texture rewrite: the last scene's render must be done before its texture is written. */
int sh4der_pvrx_txr_upload(pvr_ptr_t dst, const void *src, uint32_t bytes) {
    int r = -1;

    if (sh4der_pvrx_wait_render_done_poll(SH4DER_PVRX_DMA_US) == 0)
        r = sh4der_pvrx_vram_upload(dst, src, bytes, SH4DER_PVRX_AREA_64, SH4DER_PVRX_DMA_US);
    if (r == 0)
        txr_copied++;
    else
        txr_refused++;
    return r;
}

void sh4der_pvrx_txr_counts(uint32_t *copied, uint32_t *refused) {
    *copied = txr_copied;
    *refused = txr_refused;
}

#define TXR_UNIT 32u

/* A load-time fill through the store queues: the texture is not drawn yet, so no render wait is
   needed. KallistiOS's store-queue fill must not run beside a PVR DMA transfer, so a transfer
   in progress (pvrx's own or the transfer queue's on the PVR's DMA) refuses it. */
int sh4der_pvrx_txr_clear(pvr_ptr_t dst, uint32_t bytes) {
    if (!dst || ((uintptr_t)dst % TXR_UNIT) != 0u || (bytes % TXR_UNIT) != 0u)
        return -1;
    if (sh4der_pvrx_vram_download_busy())
        return -1;
    pvr_sq_set32(dst, 0u, bytes, PVR_DMA_VRAM64);
    return 0;
}

/* ---- 3. the TA's error events ----------------------------------------------------------------------------------------
   Source: demo/psm/patches/auto.diff (auto_evt_hnd, auto_hook, auto_evt_now), the town's autorun counters; the same
   handler as demo/psm/patches/hud1.diff diag_evt_hnd.
   Note: KallistiOS 568c3404 hooks these events only under PVR_RENDER_DBG and only logs them:
   an overflow drops nothing and sets no flag. KallistiOS's switch to its other buffer set
   (pvr_sync_reg_buffer) raises the OPB event with nothing lost; the handler reads four TA
   registers and counts that one apart (sh4der_pvrx_ta_opb_at_switch).
   Replaces: nothing a program can read.
   Fallback: not hooked, the counts stay 0.
   Opt-in, and only after pvr_init and the program's load: a program that hooked these events earlier hung at its first
   frame (wiki/hardware/ledger-pvr.md). */

/* Written only in the interrupt; read through volatile pointers. */
static sh4der_pvrx_ta_t ta_evt;
static uint32_t ta_opb_switch;
static asic_evt_handler_entry_t ta_prev[SH4DER_PVRX_TA_EVENTS];
static int ta_hooked;

/* The four TA registers that tell an OPB event at a buffer switch from a real overflow. */
static void ta_read_regs(sh4der_pvrx_ta_regs_t *r) {
    r->opb_pos = PVR_GET(PVR_TA_OPB_POS);
    r->opb_init = PVR_GET(PVR_TA_OPB_INIT);
    r->vtx_pos = PVR_GET(PVR_TA_VERTBUF_POS);
    r->vtx_start = PVR_GET(PVR_TA_VERTBUF_START);
}

/* The count (an OPB event at a buffer switch counts apart), then KallistiOS's handler if it
   has one. */
static void ta_evt_hnd(uint32_t code, void *data) {
    const unsigned i = (unsigned)(code - ASIC_EVT_PVR_ISP_OUTOFMEM);
    sh4der_pvrx_ta_regs_t r = { 0u, 0u, 0u, 0u };

    (void)data;
    if (i >= SH4DER_PVRX_TA_EVENTS)
        return;
    if (i == SH4DER_PVRX_TA_OPB)
        ta_read_regs(&r);
    (void)sh4der_pvrx_ta_count(&ta_evt, &ta_opb_switch, i, &r);
    if (ta_prev[i].hdl)
        ta_prev[i].hdl(code, ta_prev[i].data);
}

void sh4der_pvrx_ta_errors_hook(int on) {
    unsigned i;

    if ((on != 0) == ta_hooked) return;
    for (i = 0; i < SH4DER_PVRX_TA_EVENTS; i++) {
        const uint16_t code = (uint16_t)(ASIC_EVT_PVR_ISP_OUTOFMEM + i);

        if (on) {
            ta_prev[i] = asic_evt_set_handler(code, ta_evt_hnd, NULL);
            asic_evt_enable(code, ASIC_IRQ_DEFAULT);
        } else {
            asic_evt_set_handler(code, ta_prev[i].hdl, ta_prev[i].data);
            if (!ta_prev[i].hdl)
                asic_evt_disable(code, ASIC_IRQ_DEFAULT);   /* nobody handles it: not left armed */
        }
    }
    ta_hooked = on != 0;
}

void sh4der_pvrx_ta_errors(sh4der_pvrx_ta_t *out) {
    const volatile uint32_t *n = ta_evt.n;
    unsigned i;

    for (i = 0; i < SH4DER_PVRX_TA_EVENTS; i++)
        out->n[i] = n[i];
}

unsigned long sh4der_pvrx_ta_opb_switches(void) {
    const volatile uint32_t *n = &ta_opb_switch;

    return *n;
}

/* ---- 4. the revision -------------------------------------------------------------------------------------------------
   Source: include/sh4der_suite.h suite_rev_text.
   REVISION 0x0011 with SB_REVISION 0x0B is Holly 2.42 by Sega's table.
   Replaces: nothing; KallistiOS has no call. Through the uncached mirror, nothing written. */

void sh4der_pvrx_revision(uint32_t *revision, uint32_t *sb_revision) {
    if (revision) *revision = REG32(0xa05f8004u);
    if (sb_revision) *sb_revision = REG32(0xa05f689cu);
}

/* ---- 5. the user clip ------------------------------------------------------------------------------------------------
   Source: demo/psm/ao/ao4_spike.c user_clip.
   KallistiOS writes the user clip bits into every header it compiles, so Sega's CORE 27 does not
   bite. Sega's bug list CORE 18: a change of user clip takes effect one polygon too soon, on every revision
   (wiki/research/pvr-bugs-as-features.md).
   Replaces: sending PVR_CMD_USERCLIP by hand with no polygon before it.
   Sent through the store queues (ksma_sqsend), five 32-byte blocks: the header, the three
   vertices and the clip command. A list built for vertex DMA is refused.
   Fallback: refused (0), nothing sent: the old clip stays. */

int sh4der_pvrx_clip_set(const pvr_poly_hdr_t *dummy, unsigned tx0, unsigned ty0, unsigned tx1, unsigned ty1) {
    static uint32_t cmd[8] __attribute__((aligned(32)));
    static pvr_vertex_t tri[3] __attribute__((aligned(32)));
    float v[3][3];
    unsigned i;
    uint32_t sq;

    if (!dummy || !sh4der_poly_hdr_ok((const uint32_t *)(const void *)dummy)) return 0;
    if (pvr_vertex_dma_enabled()) return 0;
    if (!sh4der_pvrx_clip_cmd(cmd, tx0, ty0, tx1, ty1, ((unsigned)vid_mode->width + 31u) >> 5, ((unsigned)vid_mode->height + 31u) >> 5)) return 0;
    if (!sh4der_pvrx_clip_dummy(v)) return 0;
    for (i = 0; i < 3u; i++) {
        tri[i].flags = i == 2u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        tri[i].x = v[i][0]; tri[i].y = v[i][1]; tri[i].z = v[i][2];
        tri[i].u = 0.0f; tri[i].v = 0.0f; tri[i].argb = 0xff000000u; tri[i].oargb = 0u;
    }
    sq = ksma_sqsend_begin();
    sq = ksma_sqsend_hdr32(sq, dummy);
    for (i = 0; i < 3u; i++)
        sq = ksma_sqsend_hdr32(sq, &tri[i]);
    sq = ksma_sqsend_hdr32(sq, cmd);
    ksma_sqsend_end(sq);
    return 1;
}

#endif /* _arch_dreamcast */
