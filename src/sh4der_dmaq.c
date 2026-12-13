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

/* The queue itself is the inline part of include/sh4der_dmaq.h. This file gives it the
   PVR DMA's end interrupt, the gate (opened at every scene finish pvrx sees, shut at every
   begin and while paused for a GD-ROM read) and a sleeping wait. Every change to the queue
   is made with interrupts off, so the interrupt handler and the program never change it at
   the same time. No maths here.
   Compiles to nothing off the Dreamcast. */

#ifdef _arch_dreamcast

#include <kos.h>
#include "sh4der_dmaq.h"
#include "sh4der_pvrx.h"

#define EVT_PVR_DMA_END 0x000bu   /* ISTNRM bit 11, the PVR DMA's end; KallistiOS has no name */
#define WAIT_MS_MIN     1u        /* genwait reads a timeout of 0 as no timeout */
#define IDLE_TRUST_US   20u       /* an idle channel means a piece ended once it is this old */
#define BUSY_READ_US    50u       /* a begin reads the busy bit this often; a read slows the copy */

static sh4der_dmaq_t q;
static int on;
static int held;                  /* 1: the queue is off but still holds the channel */
static int sleepers;              /* threads asleep in sh4der_dmaq_wait */

static uint64_t now_us(void) {
    return timer_us_gettime64();
}

/* 1 while a piece runs, read fresh each time (the interrupt clears it). */
static uint32_t piece_running(void) {
    return *(volatile uint32_t *)&q.piece;
}

static int start_piece(const sh4der_dmaq_piece_t *p) {
    if (p->dir == SH4DER_DMAQ_UP)
        return sh4der_pvrx_vram_upload_start((pvr_ptr_t)p->vram, p->ram, p->bytes, (int)p->area);
    return sh4der_pvrx_vram_download_start(p->ram, (pvr_ptr_t)p->vram, p->bytes, (int)p->area);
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

/* The running piece's end: the channel off, the piece counted. Interrupts off. */
static void end_piece(void) {
    sh4der_pvrx_vram_download_end();
    sh4der_dmaq_ended(&q, now_us());
}

/* 1 when the running piece is old enough to trust the channel's busy bit, and it reads idle:
   the copy has ended, its interrupt not yet taken (or lost). */
static int piece_idle(uint64_t now) {
    return now - q.piece_us >= IDLE_TRUST_US && !sh4der_pvrx_vram_download_busy();
}

/* A piece that is still set after a wait: ended when the channel reads idle, otherwise
   overdue, and the queue halts. A running copy is never stopped. Interrupts off. */
static void settle_piece(void) {
    if (!q.piece)
        return;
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

/* The PVR DMA's end. KallistiOS has cleared the status bit before this runs. A channel that
   still reads busy gets no stop write: the piece is left for a begin to settle. */
static void dmaq_evt(uint32_t code, void *data) {
    (void)code;
    (void)data;
    if (!q.piece)
        return;                   /* not a piece of ours */
    if (sh4der_pvrx_vram_download_busy()) {
        q.ends_busy++;
        return;
    }
    end_piece();
    kick();
    if (wake_if_empty())
        thd_schedule(true);       /* genwait does not reschedule: run the sleeper now */
}

/* A scene was handed off: open the gate (unless paused), settle an overdue piece, start the
   next. No scene open means a scene began where pvrx could not see it. */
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

/* Give the channel back once it reads idle. The stop write then clears the DMA's enable and
   stops nothing. 1 given back (or not held), 0 still busy: the channel stays claimed. */
static int release_channel(void) {
    if (!held)
        return 1;
    if (sh4der_pvrx_vram_download_busy())
        return 0;
    sh4der_pvrx_vram_download_end();
    sh4der_pvrx_dma_claim(0);
    held = 0;
    return 1;
}

int sh4der_dmaq_init(void) {
    uint32_t pauses;

    if (on)
        return 1;
    if (sh4der_pvrx_vram_download_busy())
        return 0;
    held = 0;
    pauses = q.pauses;                /* a pause made with the queue off still holds */
    sh4der_dmaq_reset(&q);
    q.pauses = pauses;
    sh4der_dmaq_gate(&q, !sh4der_pvrx_guard()->open);   /* inside a scene, it opens at the finish */
    sh4der_pvrx_dma_claim(1);
    sh4der_pvrx_vram_download_end();
    asic_evt_set_handler(EVT_PVR_DMA_END, dmaq_evt, NULL);
    asic_evt_enable(EVT_PVR_DMA_END, ASIC_IRQ_DEFAULT);
    sh4der_pvrx_scene_watch(gate_shut, gate_open);
    on = 1;
    return 1;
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
    irq_restore(old);
    asic_evt_disable(EVT_PVR_DMA_END, ASIC_IRQ_DEFAULT);
    asic_evt_remove_handler(EVT_PVR_DMA_END);
    on = 0;
    held = 1;
    return release_channel();         /* busy only after a halt: no stop write then */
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

int sh4der_dmaq_pause(void) {
    irq_mask_t old = irq_disable();

    sh4der_dmaq_pause_count(&q);
    irq_restore(old);
    if (on && piece_running())
        (void)drain_piece();
    if (!piece_running() && !sh4der_pvrx_vram_download_busy())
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

#endif /* _arch_dreamcast */
