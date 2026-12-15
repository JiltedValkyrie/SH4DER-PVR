/* SH4DER-PVR: the PVR DMA transfer queue, the Dreamcast side

   sh4der_dmaq.c
   Wiki page: wiki/effects/dmaq.md
   Maturity: wiki/features.md
   The effect: nothing on screen. Textures move between RAM and video memory while the
     game runs, only while no scene is being sent.
   Developed for: weapon and HUD texture swaps in a game that streams graphics.
   Use it for: any KallistiOS program that moves textures in or out of video memory while
     it draws.

   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE). Nothing of KallistiOS is
   copied or changed.
*/

/* The queue itself is the inline part of include/sh4der_dmaq.h. This file gives it its
   channel, chosen at init: the PVR's own DMA (PVR-DMA, through pvrx, with its end interrupt
   from the ASIC), or channel 3 of the SH-4's DMA controller (DMAC, with its end interrupt
   DMTE3), in both directions either way. It also gives the gate (opened at every scene
   finish pvrx sees, shut at every begin and while paused for a GD-ROM read) and a sleeping
   wait. Every change to the queue is made with interrupts off, so the interrupt handler and
   the program never change it at the same time. On channel 3, channels 0, 1 and 2 are never
   touched, and DMAOR is only read unless a piece leaves an address error in it: then the
   value read at init is written back, so the other channels run again. No maths here.
   Compiles to nothing off the Dreamcast. */

#ifdef _arch_dreamcast

#include <kos.h>
#include "sh4der_dmaq.h"
#include "sh4der_pvrx.h"

#define EVT_PVR_DMA_END 0x000bu   /* ISTNRM bit 11, the PVR DMA's end; KallistiOS has no name */
#define WAIT_MS_MIN     1u        /* genwait reads a timeout of 0 as no timeout */
#define IDLE_TRUST_US   20u       /* an idle channel means a piece ended once it is this old */
#define BUSY_READ_US    50u       /* a begin reads the channel this often while it waits */
#define SR_IMASK        0x000000f0u   /* the status register's interrupt mask bits */
#define US_PER_MS       1000u

/* How sh4der_dmaq_pause waits for the running piece (include/sh4der_dmaq.h). */
#ifndef SH4DER_DMAQ_PAUSE_MODE
#define SH4DER_DMAQ_PAUSE_MODE SH4DER_DMAQ_PAUSE_SPIN
#endif
_Static_assert(SH4DER_DMAQ_PAUSE_MODE >= SH4DER_DMAQ_PAUSE_SLEEP
               && SH4DER_DMAQ_PAUSE_MODE <= SH4DER_DMAQ_PAUSE_SPIN,
               "SH4DER_DMAQ_PAUSE_MODE is 1, 2 or 3");

/* ---- channel 3 of the SH-4's DMA controller ---- */

#define CH3_SAR        0xffa00030u
#define CH3_DAR        0xffa00034u
#define CH3_TCR        0xffa00038u
#define CH3_CHCR       0xffa0003cu
#define DMAC_DMAOR     0xffa00040u
#define CHCR_DE        (1u << 0)       /* the channel is enabled */
#define CHCR_TE        (1u << 1)       /* the transfer ended */
#define CHCR_IE        (1u << 2)       /* its end raises DMTE3 */
#define CHCR_TS_32B    (4u << 4)       /* 32-byte units */
#define CHCR_RS_AUTO   (4u << 8)       /* auto request, memory to memory */
#define CHCR_SM_INC    (1u << 12)
#define CHCR_DM_INC    (1u << 14)
/* Cycle steal (the channel gives the bus back after every 32 bytes), counting up both ways. */
#define CHCR_COPY      (CHCR_DM_INC | CHCR_SM_INC | CHCR_RS_AUTO | CHCR_TS_32B | CHCR_IE \
                        | CHCR_DE)
#define DMAOR_DME      (1u << 0)       /* every channel on */
#define DMAOR_NMIF     (1u << 1)       /* an NMI stopped the channels */
#define DMAOR_AE       (1u << 2)       /* an address error stopped the channels */
#define DMAOR_STOPPED  (DMAOR_NMIF | DMAOR_AE)
#define PHYS_MASK      0x1fffffffu

typedef struct {
    uint32_t sar;
    uint32_t dar;
    uint32_t tcr;
    uint32_t chcr;
} ch3_regs_t;

static sh4der_dmaq_t q;
static int on;
static uint32_t way = SH4DER_DMAQ_PVR;   /* the channel in use, or held, or last used */
static int held;                  /* 1: the queue is off but still holds its channel */
static int sleepers;              /* threads asleep in sh4der_dmaq_wait */
static int pause_sleepers;        /* threads asleep in sh4der_dmaq_pause */
static int pause_wait_obj;        /* what those threads sleep on: only its address is used */
static int budget_set;            /* 1: sh4der_dmaq_budget chose the budget */
static uint32_t budget;           /* the budget sh4der_dmaq_budget chose; kept across init */
static ch3_regs_t ch3_saved;      /* channel 3 as init found it */
static irq_cb_t dmte3_saved;      /* KallistiOS's DMTE3 handler as init found it */
static uint32_t dmaor_saved;      /* DMAOR as init found it, with no stop flag */

static volatile uint32_t *reg(uint32_t addr) {
    return (volatile uint32_t *)(uintptr_t)addr;
}

/* 1 while channel 3 holds a copy that has not ended. A read of an on-chip register: it
   does not slow the copy. */
static int ch3_busy(void) {
    return (*reg(CH3_CHCR) & (CHCR_DE | CHCR_TE)) == CHCR_DE;
}

/* Turns an idle channel off and clears its end flag (and with it DMTE3). The read first lets
   the write of 0 clear the flag. Never called while a copy runs. */
static void ch3_clear(void) {
    (void)*reg(CH3_CHCR);
    *reg(CH3_CHCR) = 0u;
}

static ch3_regs_t ch3_read(void) {
    ch3_regs_t r;

    r.sar = *reg(CH3_SAR);
    r.dar = *reg(CH3_DAR);
    r.tcr = *reg(CH3_TCR);
    r.chcr = *reg(CH3_CHCR);
    return r;
}

/* Writes the saved registers back, its enable bit off: with the end flag cleared, a saved
   enable would start a copy. */
static void ch3_restore(void) {
    ch3_clear();
    *reg(CH3_SAR) = ch3_saved.sar;
    *reg(CH3_DAR) = ch3_saved.dar;
    *reg(CH3_TCR) = ch3_saved.tcr;
    *reg(CH3_CHCR) = ch3_saved.chcr & ~(CHCR_DE | CHCR_TE);
}

/* 1 when DMAOR lets channel 3 run: every channel on and no stop flag. */
static int dmaor_ok(uint32_t v) {
    return (v & DMAOR_DME) != 0u && (v & DMAOR_STOPPED) == 0u;
}

/* ---- the channel in use ---- */

/* 1 while the channel holds a copy that has not ended. */
static int chan_busy(void) {
    if (way == SH4DER_DMAQ_CH3)
        return ch3_busy();
    return sh4der_pvrx_vram_download_busy();
}

/* Turns an idle channel off. */
static void chan_end(void) {
    if (way == SH4DER_DMAQ_CH3)
        ch3_clear();
    else
        sh4der_pvrx_vram_download_end();
}

/* Starts one piece on channel 3. An upload's RAM is written back from the cache first, so
   the channel reads what the CPU wrote; a download's RAM has its cache lines dropped, so the
   CPU reads what the channel wrote. 0 started, -1 refused (the channel is busy). */
static int ch3_start(const sh4der_dmaq_piece_t *p) {
    const uint32_t vram = sh4der_pvrx_dma_src(p->vram, (int)p->area);
    const uint32_t ram = (uint32_t)(uintptr_t)p->ram & PHYS_MASK;

    if (ch3_busy())
        return -1;
    ch3_clear();
    if (p->dir == SH4DER_DMAQ_UP) {
        dcache_wback_range((uintptr_t)p->ram, p->bytes);
        *reg(CH3_SAR) = ram;
        *reg(CH3_DAR) = vram;
    } else {
        dcache_inval_range((uintptr_t)p->ram, p->bytes);
        *reg(CH3_SAR) = vram;
        *reg(CH3_DAR) = ram;
    }
    *reg(CH3_TCR) = p->bytes / SH4DER_DMAQ_UNIT;
    *reg(CH3_CHCR) = CHCR_COPY;
    return 0;
}

/* Starts one piece on the channel in use; pvrx's starts do the same cache steps. 0 started,
   -1 refused. */
static int start_piece(const sh4der_dmaq_piece_t *p) {
    if (way == SH4DER_DMAQ_CH3)
        return ch3_start(p);
    if (p->dir == SH4DER_DMAQ_UP)
        return sh4der_pvrx_vram_upload_start((pvr_ptr_t)p->vram, p->ram, p->bytes, (int)p->area);
    return sh4der_pvrx_vram_download_start(p->ram, (pvr_ptr_t)p->vram, p->bytes, (int)p->area);
}

/* ---- the queue ---- */

static uint64_t now_us(void) {
    return timer_us_gettime64();
}

/* 1 while a piece runs, read fresh each time (the interrupt clears it). */
static uint32_t piece_running(void) {
    return *(volatile uint32_t *)&q.piece;
}

/* Start the next piece when the gate is open and the channel free. Interrupts off. */
static void kick(void) {
    sh4der_dmaq_piece_t p;

    if (!sh4der_dmaq_next(&q, now_us(), &p))
        return;
    if (start_piece(&p) != 0)
        sh4der_dmaq_refused(&q);
}

/* Wake the sleepers once the queue is empty. Interrupts off. 1 when it woke someone. */
static int wake_if_empty(void) {
    if (!sleepers || sh4der_dmaq_count(&q) != 0u)
        return 0;
    genwait_wake_all(&q);
    return 1;
}

/* Wake every pause that sleeps for the running piece, whether or not the queue is empty: the
   pause waits for one piece, not for the queue. Each woken pause looks at the piece again and
   sleeps again if it still runs. Interrupts off. 1 when it woke someone. */
static int wake_paused(void) {
    if (!pause_sleepers)
        return 0;
    genwait_wake_all(&pause_wait_obj);
    return 1;
}

/* The running piece's end: the channel off, the piece counted. Interrupts off. */
static void end_piece(void) {
    chan_end();
    sh4der_dmaq_ended(&q, now_us());
}

/* 1 when the running piece is old enough to trust the channel's state, and it reads idle:
   the copy has ended, its interrupt not yet taken (or lost). */
static int piece_idle(uint64_t now) {
    return now - q.piece_us >= IDLE_TRUST_US && !chan_busy();
}

/* A piece that is still set after a wait. On channel 3 an address error stops the channel
   without its end flag: DMAOR is written back so the other channels run again, the channel
   (already stopped) is cleared, and the queue halts. Otherwise the piece has ended when the
   channel reads idle, and is overdue when it does not: the queue halts. A running copy is
   never stopped. Interrupts off. */
static void settle_piece_now(void) {
    if (!q.piece)
        return;
    if (way == SH4DER_DMAQ_CH3 && (*reg(DMAC_DMAOR) & DMAOR_STOPPED)) {
        *reg(DMAC_DMAOR) = dmaor_saved;
        ch3_clear();
        sh4der_dmaq_addr_error(&q);
        return;
    }
    if (piece_idle(now_us())) {
        q.ends_late++;
        end_piece();
        return;
    }
    sh4der_dmaq_halt(&q);
#if SH4DER_PVRX_STRICT
    dbglog(DBG_ERROR, "dmaq: a piece ran past SH4DER_DMAQ_STALL_US; the queue has halted\n");
#endif
}

/* Settle the piece, then wake any pause sleeping for it: whoever settles a piece (a scene's
   begin, a wait, a resume) also ends a sleeping pause's wait. Interrupts off. */
static void settle_piece(void) {
    settle_piece_now();
    (void)wake_paused();
}

/* A piece's end taken: count it, start the next, wake a sleeper. Interrupts off. */
static void piece_done(void) {
    int woke;

    end_piece();
    kick();
    woke = wake_paused();
    woke |= wake_if_empty();
    if (woke)
        thd_schedule(true);       /* genwait does not reschedule: run the sleeper now */
}

/* The PVR DMA's end. KallistiOS has cleared the status bit before this runs. A channel that
   still reads busy gets no stop write: the piece is left for a begin to settle. */
static void pvr_evt(uint32_t code, void *data) {
    (void)code;
    (void)data;
    if (!q.piece)
        return;                   /* not a piece of ours */
    if (sh4der_pvrx_vram_download_busy()) {
        q.ends_busy++;
        if (wake_paused())        /* the pause looks again: the channel may read idle by then */
            thd_schedule(true);
        return;
    }
    piece_done();
}

/* Channel 3's end (DMTE3). The end flag raised it, so the copy has ended; clearing the flag
   takes the interrupt down, also for an end that is not a piece of ours. */
static void dmte3_evt(irq_t code, irq_context_t *context, void *data) {
    (void)code;
    (void)context;
    (void)data;
    if (!q.piece) {
        if (!ch3_busy())
            ch3_clear();
        return;
    }
    piece_done();
}

/* A scene was handed off: open the gate (unless paused), start a new gap with the whole
   budget, settle an overdue piece, start the next. No scene open means a scene began where
   pvrx could not see it. */
static void gate_open(void) {
    const irq_mask_t old = irq_disable();

    if (!q.scene_open) {
        q.begins_unseen++;
#if SH4DER_PVRX_STRICT
        dbglog(DBG_ERROR, "dmaq: a scene finished whose begin pvrx did not see: copies may have "
                          "run beside its vertices. Begin it through sh4der_pvrx_scene_begin\n");
#endif
    }
    sh4der_dmaq_gate(&q, 1);
    sh4der_dmaq_gap_begin(&q);
    if (sh4der_dmaq_stalled(&q, now_us()))
        settle_piece();
    kick();
    wake_if_empty();
    irq_restore(old);
}

/* With the gate shut, wait for the running piece to end. No piece starts, so the running
   one's start time stays put while this reads it. The wait ends when the end interrupt clears
   the piece, when the channel reads idle (read every BUSY_READ_US), or at
   SH4DER_DMAQ_STALL_US, when the queue halts. Returns the wait in us. */
static uint32_t drain_piece(void) {
    irq_mask_t old;
    uint64_t t0;
    uint64_t next_read;
    uint64_t waited;

    t0 = now_us();
    next_read = t0;
    while (piece_running()) {
        const uint64_t now = now_us();

        if (now - q.piece_us > SH4DER_DMAQ_STALL_US)
            break;
        if (now < next_read)
            continue;
        if (piece_idle(now))
            break;
        next_read = now + BUSY_READ_US;
    }
    old = irq_disable();
    settle_piece();
    waited = now_us() - t0;
    wake_if_empty();
    irq_restore(old);
    return waited > 0xffffffffu ? 0xffffffffu : (uint32_t)waited;
}

/* A scene began: shut the gate and wait for the running piece, so no copy runs while the
   program sends vertices. */
static void gate_shut(void) {
    irq_mask_t old = irq_disable();
    uint32_t waited;

    sh4der_dmaq_gate(&q, 0);
    irq_restore(old);
    if (!piece_running())
        return;
    waited = drain_piece();
    old = irq_disable();
    sh4der_dmaq_begin_waited(&q, waited);
    irq_restore(old);
}

/* Give the channel back once it reads idle. PVR-DMA: the stop write then clears the DMA's
   enable and stops nothing, and pvrx's blocking copies are allowed again. Channel 3: its
   registers as init found them, and KallistiOS's DMTE3 handler. 1 given back (or not held),
   0 still busy: the channel stays held. */
static int release_channel(void) {
    irq_mask_t old;

    if (!held)
        return 1;
    if (chan_busy())
        return 0;
    old = irq_disable();
    if (way == SH4DER_DMAQ_CH3) {
        ch3_restore();
        irq_set_handler(EXC_DMAC_DMTE3, dmte3_saved.hdl, dmte3_saved.data);
    } else {
        sh4der_pvrx_vram_download_end();
        sh4der_pvrx_dma_claim(0);
    }
    held = 0;
    irq_restore(old);
    return 1;
}

/* Takes channel 3 and its end interrupt. 0 refused: someone else's copy runs on it, or the
   DMA controller is off or stopped. */
static int take_ch3(void) {
    const uint32_t dmaor = *reg(DMAC_DMAOR);
    irq_mask_t old;

    if (ch3_busy() || !dmaor_ok(dmaor))
        return 0;
    old = irq_disable();
    dmaor_saved = dmaor;
    ch3_saved = ch3_read();
    dmte3_saved = irq_get_handler(EXC_DMAC_DMTE3);
    ch3_clear();
    irq_set_handler(EXC_DMAC_DMTE3, dmte3_evt, NULL);
    irq_restore(old);
    return 1;
}

/* Takes PVR-DMA and its end interrupt; pvrx's blocking copies refuse from now on. 0 refused:
   a copy is running. */
static int take_pvr(void) {
    if (sh4der_pvrx_vram_download_busy())
        return 0;
    sh4der_pvrx_dma_claim(1);
    sh4der_pvrx_vram_download_end();
    asic_evt_set_handler(EVT_PVR_DMA_END, pvr_evt, NULL);
    asic_evt_enable(EVT_PVR_DMA_END, ASIC_IRQ_DEFAULT);
    return 1;
}

int sh4der_dmaq_init_on(uint32_t channel) {
    const uint32_t previous = way;
    uint32_t pauses;
    int took;

    if (on)
        return channel == way;
    if (channel != SH4DER_DMAQ_PVR && channel != SH4DER_DMAQ_CH3)
        return 0;
    if (!release_channel())
        return 0;                 /* an earlier shutdown has not given its channel back yet */
    way = channel;                /* take_ch3 and take_pvr read it through chan_busy */
    took = way == SH4DER_DMAQ_CH3 ? take_ch3() : take_pvr();
    if (!took) {
        way = previous;
        return 0;
    }
    held = 1;
    pauses = q.pauses;            /* a pause made with the queue off still holds */
    sh4der_dmaq_reset(&q);
    q.pauses = pauses;
    if (budget_set)
        q.gap_budget = budget;
    else
        q.gap_budget = way == SH4DER_DMAQ_CH3 ? SH4DER_DMAQ_CH3_BUDGET : 0u;
    sh4der_dmaq_gate(&q, !sh4der_pvrx_guard()->open);   /* inside a scene, it opens at the finish */
    sh4der_pvrx_scene_watch(gate_shut, gate_open);
    on = 1;
    return 1;
}

int sh4der_dmaq_init(void) {
    return sh4der_dmaq_init_on(SH4DER_DMAQ_PVR);
}

int sh4der_dmaq_shutdown(void) {
    irq_mask_t old;

    if (!on)
        return release_channel();
    sh4der_pvrx_scene_watch(NULL, NULL);
    gate_shut();                      /* waits for the running piece up to STALL_US, as a begin */
    old = irq_disable();
    sh4der_dmaq_drop(&q);
    if (sleepers)
        genwait_wake_all(&q);
    (void)wake_paused();              /* a pause still asleep wakes, sees the queue off, returns */
    irq_restore(old);
    if (way == SH4DER_DMAQ_PVR) {
        asic_evt_disable(EVT_PVR_DMA_END, ASIC_IRQ_DEFAULT);
        asic_evt_remove_handler(EVT_PVR_DMA_END);
    }
    on = 0;
    return release_channel();         /* busy only after a halt: no write to the channel then */
}

int sh4der_dmaq_channel(void) {
    return (int)way;
}

int sh4der_dmaq_channel_busy(void) {
    return chan_busy();
}

int sh4der_dmaq_push(const sh4der_dmaq_job_t *job) {
    irq_mask_t old;
    int t;

    if (!on)
        return SH4DER_DMAQ_OFF;
    old = irq_disable();
    t = sh4der_dmaq_push_job(&q, job);
    if (t >= 0)
        kick();
    irq_restore(old);
    return t;
}

unsigned sh4der_dmaq_pending(void) {
    const irq_mask_t old = irq_disable();
    const unsigned n = sh4der_dmaq_count(&q);

    irq_restore(old);
    return n;
}

int sh4der_dmaq_done(int ticket) {
    const irq_mask_t old = irq_disable();
    const int d = sh4der_dmaq_ticket_done(&q, ticket);

    irq_restore(old);
    return d;
}

int sh4der_dmaq_wait(uint32_t timeout_us) {
    const uint64_t t0 = now_us();
    irq_mask_t old;
    int r = 0;

    if (!on || q.halted)
        return SH4DER_DMAQ_OFF;
    old = irq_disable();
    if (!q.gate && sh4der_dmaq_count(&q) != 0u) {
        irq_restore(old);
        return SH4DER_DMAQ_MISUSE;
    }
    sh4der_dmaq_gap_lift(&q);     /* no budget until the next scene: nothing is drawn meanwhile */
    kick();
    while (sh4der_dmaq_count(&q) != 0u) {
        const uint64_t spent = now_us() - t0;
        uint32_t ms;

        if (spent >= timeout_us) {
            r = -1;
            break;
        }
        ms = (uint32_t)((timeout_us - spent + 999u) / 1000u);
        if (ms > SH4DER_DMAQ_STALL_US / 1000u)
            ms = SH4DER_DMAQ_STALL_US / 1000u;   /* wake in slices: a refused start or a lost end */
        sleepers++;
        genwait_wait(&q, "sh4der_dmaq_wait", ms < WAIT_MS_MIN ? WAIT_MS_MIN : ms);
        sleepers--;
        if (sh4der_dmaq_stalled(&q, now_us()))
            settle_piece();
        kick();                   /* a start refused while the channel was busy is tried again */
    }
    if (q.halted)
        r = SH4DER_DMAQ_OFF;
    irq_restore(old);
    return r;
}

/* 1 when the caller may sleep: not in an interrupt, and interrupts were on when it called
   (`caller` is the status register irq_disable saved). A thread that sleeps with interrupts
   off would keep them off until something else runs. */
static int may_sleep(irq_mask_t caller) {
    return !irq_inside_int() && (caller & SR_IMASK) != SR_IMASK;
}

/* How long a sleeping pause may sleep before it must look at the piece again, in ms; 0 is
   no limit. With the time limit, the sleep ends when the piece becomes overdue. */
static unsigned int pause_sleep_ms(uint64_t now) {
    uint64_t left;

    if (SH4DER_DMAQ_PAUSE_MODE == SH4DER_DMAQ_PAUSE_SLEEP_ONLY)
        return 0u;
    left = SH4DER_DMAQ_STALL_US - (now - q.piece_us);
    if (now - q.piece_us >= SH4DER_DMAQ_STALL_US)
        left = 0u;
    return (unsigned int)(left / US_PER_MS) + WAIT_MS_MIN;   /* rounded up, never 0 */
}

/* Sleep until the running piece ends: its end interrupt, or anything that settles it, wakes
   this thread (wake_paused). The look at the piece and the sleep happen with interrupts off,
   so an end cannot come between them unseen: genwait queues this thread before interrupts
   come back. In SH4DER_DMAQ_PAUSE_SLEEP the sleep also ends when the piece becomes overdue,
   and the piece is then settled (the queue halts). In SH4DER_DMAQ_PAUSE_SLEEP_ONLY there is
   no time limit; sh4der_dmaq_shutdown wakes a pause still asleep. */
static void pause_sleep(void) {
    const int time_limit = SH4DER_DMAQ_PAUSE_MODE == SH4DER_DMAQ_PAUSE_SLEEP;
    const irq_mask_t old = irq_disable();
    const uint64_t t0 = now_us();

    while (on) {
        const uint64_t now = now_us();
        const uint32_t step = sh4der_dmaq_pause_step_(&q, now, piece_idle(now), time_limit);

        if (step == SH4DER_DMAQ_STEP_DONE)
            break;
        if (step == SH4DER_DMAQ_STEP_SETTLE) {
            settle_piece();
            break;
        }
        q.pause_sleeps++;
        pause_sleepers++;
        (void)genwait_wait(&pause_wait_obj, "sh4der_dmaq_pause", pause_sleep_ms(now));
        pause_sleepers--;
        q.pause_wakes++;
    }
    sh4der_dmaq_pause_waited(&q, (uint32_t)(now_us() - t0));
    wake_if_empty();
    irq_restore(old);
}

/* The pause's wait for a running piece, as the build chose (SH4DER_DMAQ_PAUSE_MODE). */
static void pause_wait_piece(irq_mask_t caller) {
    if (SH4DER_DMAQ_PAUSE_MODE == SH4DER_DMAQ_PAUSE_SPIN) {
        sh4der_dmaq_pause_waited(&q, drain_piece());
        return;
    }
    if (!may_sleep(caller)) {
        const irq_mask_t old = irq_disable();

        q.pause_no_sleep++;       /* no wait: the pause returns 0 and the caller tries again */
        irq_restore(old);
        return;
    }
    pause_sleep();
}

int sh4der_dmaq_pause_mode(void) {
    return SH4DER_DMAQ_PAUSE_MODE;
}

int sh4der_dmaq_pause(void) {
    irq_mask_t old = irq_disable();
    const irq_mask_t caller = old;

    sh4der_dmaq_pause_count(&q);
    irq_restore(old);
    if (on && piece_running())
        pause_wait_piece(caller);
    if (!piece_running() && !chan_busy())
        return 1;
    old = irq_disable();
    (void)sh4der_dmaq_resume_count(&q);   /* not paused: the caller tries again later */
    irq_restore(old);
    return 0;
}

int sh4der_dmaq_resume(void) {
    const irq_mask_t old = irq_disable();
    const int r = sh4der_dmaq_resume_count(&q);

    if (r == 1 && on) {
        if (sh4der_dmaq_stalled(&q, now_us()))
            settle_piece();
        kick();
        wake_if_empty();
    }
    irq_restore(old);
    return r;
}

const sh4der_dmaq_t *sh4der_dmaq_state(void) {
    return &q;
}

void sh4der_dmaq_budget(uint32_t bytes) {
    const irq_mask_t old = irq_disable();

    budget = bytes & ~(SH4DER_DMAQ_UNIT - 1u);
    budget_set = 1;
    q.gap_budget = budget;
    if (on)
        kick();                   /* a larger budget may let a piece start now */
    irq_restore(old);
}

#endif /* _arch_dreamcast */
