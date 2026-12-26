/*
   SH4DER-PVR: the PVR DMA transfer queue

   sh4der_dmaq.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE). Nothing of KallistiOS is
   copied or changed.
*/

/** \file    sh4der_dmaq.h
    \brief   One queue that owns a DMA channel and moves textures between RAM and video
             memory in the background, only while no scene is being sent.

    This queue keeps a texture upload from failing for lack of room in video memory while the
    game is being played. It is not for loading and not a general copier. A game swaps
    graphics in and out of video memory as it runs: a weapon's textures are copied back to RAM
    to free their space, and the next weapon's are copied in. The channel copies the bytes
    (direct memory access) while the CPU does other work. Loads upload with pvr_txr_load:
    nothing else runs during a load, so the CPU is free to copy, and it copies faster than
    this queue. Keep the queue empty (nothing pushed) through a load.

    NEVER USE DURING A DISC READ. Use PVR-DMA only for lazy hot-swaps when VRAM is low and
    you need to emergency-swap an asset out/in without using the SH-4, through this queue.

    Two suspected hangs shape the queue. A queue copy that runs while the CPU sends vertices
    to the tile accelerator through the store queues is suspected of hanging the console;
    the gate keeps the two apart. This says nothing about the CPU copying textures with
    pvr_txr_load between scenes. A queue copy that runs beside a GD-ROM read is suspected of
    hanging the read (see pause below). The queue is the one owner of its channel. The channel
    is chosen at init:
    - SH4DER_DMAQ_PVR (the default): the PVR's own DMA (PVR-DMA), the one pvrx's copies use,
      with its end interrupt from the ASIC. While the queue is on, pvrx refuses its blocking
      copies (sh4der_pvrx_vram_download, sh4der_pvrx_vram_upload).
    - SH4DER_DMAQ_CH3: channel 3 of the SH-4's DMA controller (DMAC), with its end interrupt
      (DMTE3). A game that uses it must not use channel 3 itself (KallistiOS's own drivers do
      not). The queue never touches channel 0, 1 or 2. A channel 3 queue uses
      SH4DER_DMAQ_CH3_BUDGET (32 KB per gap between scenes) by default: it holds each frame's
      copies down so frames stay short, and leaves the copy rate as it was (BUS-072). PVR-DMA
      has no budget by default. The first gap after init has no budget: it starts at the
      first scene hand-off.
    Which channel does what (wiki/hardware/ledger-bus-dma.md, BUS-074, reported): PVR-DMA, the
    GD-ROM's G1 DMA and G2 DMA run through DMAC channel 0 in DDT mode; KallistiOS's
    pvr_dma_transfer, which KallistiOS also calls PVR DMA, is a different copier on channel 2
    (the tile accelerator path); KallistiOS's SCI driver uses channel 1; channel 3 is free.
    An address error flag in DMAOR stops all four channels, channel 0's disc reads included
    (BUS-075). On channel 3 the queue reads DMAOR, clears the flag and halts at once. On
    PVR-DMA an address error shows only as an overdue piece, so the queue halts later, after
    SH4DER_DMAQ_STALL_US.

    How it works:
    - The game pushes jobs (sh4der_dmaq_push). A job is one copy: a direction (up, RAM to
      video memory; or down, video memory to RAM), the video memory address, the RAM address,
      the length, and an optional done flag and callback. The queue holds SH4DER_DMAQ_SLOTS
      jobs and runs them in the order they were pushed, so a download pushed before an upload
      into the same space has finished before the upload starts: a weapon swap is those two.
    - Copies start only while no scene is open: the gate is open before the first scene and
      from each scene's hand-off through sh4der_pvrx_scene_finish (or the finish wrap) until
      the next scene begins through sh4der_pvrx_scene_begin (or the begin wrap). No copy
      starts while vertices are sent.
    - A job is moved in pieces of at most SH4DER_DMAQ_CHUNK bytes, one piece at a time in
      either direction. The channel's end interrupt takes each piece as done and starts the
      next while the gate is open. When a scene begins, the begin waits for the piece that
      is running (at most one piece) before the program sends its first vertex. A running copy
      is never stopped.
    - A budget (SH4DER_DMAQ_CH3_BUDGET on channel 3, 0 on PVR-DMA, or sh4der_dmaq_budget for
      either) caps the bytes started between one hand-off and the next begin; the last piece
      is cut to fit. Copies run while the PVR renders; a smaller budget moves fewer bytes per
      frame (effect on frame time: ledger BUS-072). 0 is no limit. sh4der_dmaq_wait
      lifts the budget until the next hand-off.
    - A piece still running SH4DER_DMAQ_STALL_US after its start is overdue. The queue then
      turns itself off (halted): every job left fails with -1, pushes return
      SH4DER_DMAQ_OFF, and the program carries on. sh4der_dmaq_shutdown and sh4der_dmaq_init
      turn it on again once the channel reads idle.
    - When a job is done the queue writes 1 into its done flag and calls its callback; a job
      that failed gets -1. Code that needs every copy finished (before it frees a block, or
      before it shuts down) calls sh4der_dmaq_wait, which sleeps until the queue is empty:
      nobody polls a register.
    - Free or reuse a video memory block, or a job's RAM, only after every copy into or out of
      it is done: its done flag reads 1, or sh4der_dmaq_wait returned 0. A flag of -1 does
      not free it: after a halt the copy may still run.
    - sh4der_dmaq_pause shuts the gate outside the scenes too, and sh4der_dmaq_resume opens it
      again. Bracket every GD-ROM read (and any other G1 DMA) with them, whichever channel the
      queue uses: a copy beside a disc read can hang the read (BUS-060). Pauses nest, each
      pause that returned 1 needs its own resume, and a scene's finish does not open a paused
      gate. While paused, do not run pvrx's blocking copies (sh4der_pvrx_vram_download,
      sh4der_pvrx_vram_upload): they use PVR-DMA on channel 0, beside the disc read.

    Use (Dreamcast):
      pvr_init(...);  sh4der_pvrx_wait_hook(1);  sh4der_dmaq_init();
        (or sh4der_dmaq_init_on(SH4DER_DMAQ_CH3) for channel 3)
      each frame, between scenes: push jobs; the frame's scenes begin and end through pvrx
      at exit: sh4der_dmaq_shutdown() until it returns 1;  sh4der_pvrx_wait_hook(0);
               pvr_shutdown();  (0: a copy may still run, so do not shut the PVR down yet)

    On channel 3 the queue reaches video memory at the same physical addresses as PVR-DMA
    (sh4der_pvrx_dma_src: 0x04000000 + offset for SH4DER_PVRX_AREA_64, 0x05000000 + offset for
    _AREA_32). pvrx's PVR-DMA copies (sh4der_pvrx_vram_download, sh4der_pvrx_vram_upload and
    their start calls) are not refused while a channel 3 queue is on, and run on channel 0
    beside it; do not point one at video memory or RAM that a queued job still uses. On
    PVR-DMA the low-level starts (sh4der_pvrx_vram_download_start and the upload's) are not
    refused either, because the queue calls them: a program that calls them while the queue
    is on takes the channel from under it. Do not.

    The inline part below is the queue itself in plain C, with no KallistiOS in it: the
    clock is passed in, and the hardware is told what to do by the return values.
    test/dmaq_test.c runs it on a host. src/sh4der_dmaq.c is the Dreamcast side: the
    interrupt, the gate and the sleeping wait.

    Wiki page (calls in order, settings, pitfalls): wiki/effects/dmaq.md
    Maturity: wiki/features.md
    The effect: nothing on screen. Textures move between RAM and video memory while the
      game runs, without the CPU copying them and without a copy beside a vertex send.
    Developed for: weapon and HUD texture swaps in a game that streams graphics.
    Use it for: any KallistiOS program that moves textures in or out of video memory while
      it draws.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_DMAQ_H
#define SH4DER_DMAQ_H

#include <stddef.h>
#include <stdint.h>
#include <sh4zam/shz_mem.h>

#ifdef __cplusplus
extern "C" {
#endif

/** \name Settings
    @{ */
/** \brief Jobs the ring holds; a power of two. 16 jobs of 32 bytes: 512 bytes. */
#define SH4DER_DMAQ_SLOTS     16u
/** \brief Bytes one start moves at most; whole 32-byte units. The longest wait at a scene's
    begin is one piece. */
#define SH4DER_DMAQ_CHUNK     8192u
/** \brief A piece still running this many microseconds after it started is overdue: the
    queue turns itself off and fails its jobs. A copy that is running is never stopped. */
#define SH4DER_DMAQ_STALL_US  50000u
/** \brief The channel an init without a choice uses: PVR-DMA, the PVR's own DMA. */
#define SH4DER_DMAQ_PVR       0u
/** \brief The other channel init_on takes: channel 3 of the SH-4's DMA controller. */
#define SH4DER_DMAQ_CH3       1u
/** \brief Bytes channel 3's queue may start between one scene's hand-off and the next scene's
    begin; whole 32-byte units, 0: no limit. A smaller budget moves fewer bytes per frame;
    its effect on frame time: ledger BUS-072.
    PVR-DMA's queue has no budget unless sh4der_dmaq_budget gives it one. */
#define SH4DER_DMAQ_CH3_BUDGET 32768u
/** \brief Video memory size: a job must end inside it. */
#define SH4DER_DMAQ_VRAM_BYTES 0x00800000u
/** @} */

#define SH4DER_DMAQ_UNIT      32u       /**< \brief Alignment and length step of every copy. */

_Static_assert(SH4DER_DMAQ_CH3_BUDGET % SH4DER_DMAQ_UNIT == 0u,
               "the budget is whole 32-byte units");

#define SH4DER_DMAQ_UP        0u        /**< \brief RAM to video memory. */
#define SH4DER_DMAQ_DOWN      1u        /**< \brief Video memory to RAM. */

#define SH4DER_DMAQ_FULL      (-1)      /**< \brief Push: the ring is full; push again later. */
#define SH4DER_DMAQ_BAD       (-2)      /**< \brief Push: the job is wrong (sh4der_dmaq_job_ok). */
#define SH4DER_DMAQ_OFF       (-3)      /**< \brief Push or wait: the queue is not on, or halted. */
#define SH4DER_DMAQ_MISUSE    (-4)      /**< \brief Wait: in a scene or paused; resume: none. */

#define SH4DER_DMAQ_TICKET_MASK 0x7fffffffu

/** \brief One copy. Fill every field; zero the ones you do not use. */
typedef struct sh4der_dmaq_job {
    uint32_t dir;                         /**< \brief SH4DER_DMAQ_UP or SH4DER_DMAQ_DOWN */
    uint32_t vram;                        /**< \brief video memory address (a pvr_ptr_t's value) */
    void *ram;                            /**< \brief RAM, 32-byte aligned */
    uint32_t bytes;                       /**< \brief whole 32-byte units, not 0 */
    uint32_t area;                        /**< \brief SH4DER_PVRX_AREA_64 (0) or _32 (1) */
    volatile int32_t *done;               /**< \brief optional: 0 at push, 1 copied, -1 failed */
    void (*cb)(void *arg, int status);    /**< \brief optional: called in the interrupt, 1 or -1 */
    void *arg;                            /**< \brief passed to cb */
} sh4der_dmaq_job_t;

/** \brief The piece the hardware is told to move next. */
typedef struct sh4der_dmaq_piece {
    uint32_t dir;
    uint32_t vram;
    uint8_t *ram;
    uint32_t bytes;
    uint32_t area;
} sh4der_dmaq_piece_t;

/** \brief The queue and its counts since sh4der_dmaq_reset. Every count wraps. 8-byte
    aligned, so sh4der_dmaq_reset clears it in 8-byte steps (shz_memset8). */
typedef struct SHZ_ALIGNAS(8) sh4der_dmaq {
    sh4der_dmaq_job_t job[SH4DER_DMAQ_SLOTS];
    uint32_t pushed;          /**< \brief jobs pushed: the next ticket */
    uint32_t finished;        /**< \brief jobs finished, copied or failed */
    uint32_t offset;          /**< \brief bytes of the oldest job already moved */
    uint32_t piece;           /**< \brief bytes of the running piece; 0 when none runs */
    uint32_t halted;          /**< \brief 1: a piece was overdue; nothing starts until reset */
    uint32_t gate;            /**< \brief 1: pieces may start (no scene open, not paused) */
    uint32_t scene_open;      /**< \brief 1: a scene has begun and not yet been handed off */
    uint32_t pauses;          /**< \brief pauses not yet resumed; the gate is shut while > 0 */
    uint64_t piece_us;        /**< \brief the clock when the running piece started */
    uint32_t copied;          /**< \brief jobs copied */
    uint32_t failed;          /**< \brief jobs failed */
    uint32_t pieces;          /**< \brief pieces that ended */
    uint32_t overdue;         /**< \brief pieces still running SH4DER_DMAQ_STALL_US after start */
    uint32_t refused;         /**< \brief starts the channel refused (busy with another copy) */
    uint32_t bytes_up;        /**< \brief bytes copied up */
    uint32_t bytes_down;      /**< \brief bytes copied down */
    uint32_t us_up;           /**< \brief microseconds the up pieces ran */
    uint32_t us_down;         /**< \brief microseconds the down pieces ran */
    uint32_t begin_waits;     /**< \brief scene begins that found a piece running */
    uint32_t begin_wait_us;   /**< \brief microseconds those begins waited */
    uint32_t begin_wait_max;  /**< \brief the longest of those waits */
    uint32_t ends_late;       /**< \brief pieces a begin found ended with no end interrupt taken */
    uint32_t ends_busy;       /**< \brief end interrupts taken while the channel still read busy */
    uint32_t begins_unseen;   /**< \brief finishes that found the gate open: a begin unseen */
    uint32_t addr_errors;     /**< \brief pieces stopped by an address error in DMAOR */
    uint32_t gap_budget;      /**< \brief bytes per gap between scenes; 0: no limit */
    uint32_t gap_bytes;       /**< \brief bytes started in this gap */
    uint32_t gap_limited;     /**< \brief 1: the budget holds in this gap */
    uint32_t gaps_full;       /**< \brief gaps that used their whole budget */
    uint32_t pause_sleeps;    /**< \brief times a pause went to sleep for the running piece */
    uint32_t pause_wakes;     /**< \brief times a sleeping pause was woken (or its time ran out) */
    uint32_t pause_no_sleep;  /**< \brief pauses that found a piece but could not sleep */
    uint32_t pause_max_us;    /**< \brief the longest a pause waited for the running piece */
} sh4der_dmaq_t;

_Static_assert(sizeof(sh4der_dmaq_t) % 8u == 0u, "the queue is cleared in 8-byte steps");

/** \brief Empty the queue, zero the counts and the pauses, open the gate. The budget is 0, no
    limit; it holds from the first scene hand-off on once set. */
static inline void sh4der_dmaq_reset(sh4der_dmaq_t *q) {
    shz_memset8(q, 0u, sizeof *q);
    q->gate = 1u;
}

/** \brief A scene was handed off: a new gap starts, with the whole budget. */
static inline void sh4der_dmaq_gap_begin(sh4der_dmaq_t *q) {
    q->gap_bytes = 0u;
    q->gap_limited = 1u;
}

/** \brief The budget is lifted until the next hand-off: a program that waits for every copy
    draws no scene until they are done, so the budget has no frame to protect. */
static inline void sh4der_dmaq_gap_lift(sh4der_dmaq_t *q) {
    q->gap_limited = 0u;
}

/** \brief Bytes the next piece may move under the budget; 0: none in this gap. */
static inline uint32_t sh4der_dmaq_gap_left(const sh4der_dmaq_t *q) {
    if (!q->gap_limited || q->gap_budget == 0u)
        return SH4DER_DMAQ_CHUNK;
    if (q->gap_bytes >= q->gap_budget)
        return 0u;
    return q->gap_budget - q->gap_bytes;
}

/** \brief 1 when the queue can do this job: a known direction, video memory and RAM both
    non-zero and 32-byte aligned, a length of whole 32-byte units that is not 0, and the copy
    ends inside video memory. Nothing is read. */
static inline int sh4der_dmaq_job_ok(const sh4der_dmaq_job_t *j) {
    const uint32_t mask = SH4DER_DMAQ_UNIT - 1u;
    const uint32_t at = j->vram & (SH4DER_DMAQ_VRAM_BYTES - 1u);
    const uintptr_t ram = (uintptr_t)j->ram;

    if (j->dir != SH4DER_DMAQ_UP && j->dir != SH4DER_DMAQ_DOWN)
        return 0;
    if (j->vram == 0u || ram == 0u || j->bytes == 0u || j->area > 1u)
        return 0;
    if ((j->vram & mask) != 0u || (ram & mask) != 0u || (j->bytes & mask) != 0u)
        return 0;
    return j->bytes <= SH4DER_DMAQ_VRAM_BYTES - at;
}

/** \brief Jobs pushed and not yet finished. */
static inline uint32_t sh4der_dmaq_count(const sh4der_dmaq_t *q) {
    return q->pushed - q->finished;
}

/** \brief Add a job at the back. Its ticket (0 or more), SH4DER_DMAQ_FULL, SH4DER_DMAQ_BAD, or
    SH4DER_DMAQ_OFF when the queue is halted. Its done flag, if it has one, is set to 0. */
static inline int sh4der_dmaq_push_job(sh4der_dmaq_t *q, const sh4der_dmaq_job_t *j) {
    if (q->halted)
        return SH4DER_DMAQ_OFF;
    if (!sh4der_dmaq_job_ok(j))
        return SH4DER_DMAQ_BAD;
    if (sh4der_dmaq_count(q) >= SH4DER_DMAQ_SLOTS)
        return SH4DER_DMAQ_FULL;
    q->job[q->pushed & (SH4DER_DMAQ_SLOTS - 1u)] = *j;
    if (j->done)
        *j->done = 0;
    q->pushed++;
    return (int)((q->pushed - 1u) & SH4DER_DMAQ_TICKET_MASK);
}

/** \brief 1 when the job with this ticket has finished (copied or failed). A ticket is good
    until 2^30 more jobs are pushed. */
static inline int sh4der_dmaq_ticket_done(const sh4der_dmaq_t *q, int ticket) {
    const uint32_t d = (q->finished - (uint32_t)ticket) & SH4DER_DMAQ_TICKET_MASK;

    return d != 0u && d < 0x40000000u;
}

/** \brief The gate from its two causes: open only with no scene open and no pause. */
static inline void sh4der_dmaq_gate_update_(sh4der_dmaq_t *q) {
    q->gate = q->scene_open == 0u && q->pauses == 0u;
}

/** \brief A scene was handed off (1) or has begun (0). The gate opens at a hand-off only when
    the queue is not paused. */
static inline void sh4der_dmaq_gate(sh4der_dmaq_t *q, int open) {
    q->scene_open = open == 0;
    sh4der_dmaq_gate_update_(q);
}

/** \brief One more pause: the gate shuts until every pause is resumed. */
static inline void sh4der_dmaq_pause_count(sh4der_dmaq_t *q) {
    q->pauses++;
    sh4der_dmaq_gate_update_(q);
}

/** \brief One pause resumed. 1 when the gate opened now; 0 when it stays shut (another pause
    holds it, or a scene is open: it then opens at the scene's hand-off); SH4DER_DMAQ_MISUSE
    when the queue was not paused (nothing changes). */
static inline int sh4der_dmaq_resume_count(sh4der_dmaq_t *q) {
    if (q->pauses == 0u)
        return SH4DER_DMAQ_MISUSE;
    q->pauses--;
    sh4der_dmaq_gate_update_(q);
    return (int)q->gate;
}

/** \brief The next piece to start, into `out`: 1 when one should start now (the queue is
    not halted, the gate is open, no piece runs, a job waits); it then counts as running from
    `now_us`. 0: start nothing. */
static inline int sh4der_dmaq_next(sh4der_dmaq_t *q, uint64_t now_us, sh4der_dmaq_piece_t *out) {
    const uint32_t room = sh4der_dmaq_gap_left(q);
    const sh4der_dmaq_job_t *j;
    uint32_t left;

    if (q->halted || !q->gate || q->piece != 0u || sh4der_dmaq_count(q) == 0u)
        return 0;
    if (room == 0u)
        return 0;
    j = &q->job[q->finished & (SH4DER_DMAQ_SLOTS - 1u)];
    left = j->bytes - q->offset;
    out->dir = j->dir;
    out->vram = j->vram + q->offset;
    out->ram = (uint8_t *)j->ram + q->offset;
    out->bytes = left < SH4DER_DMAQ_CHUNK ? left : SH4DER_DMAQ_CHUNK;
    if (out->bytes > room)
        out->bytes = room;
    out->area = j->area;
    q->gap_bytes += out->bytes;
    if (q->gap_limited && q->gap_budget != 0u && q->gap_bytes >= q->gap_budget)
        q->gaps_full++;
    q->piece = out->bytes;
    q->piece_us = now_us;
    return 1;
}

/** \brief The oldest job is finished with `status` (1 copied, -1 failed): its flag and its
    callback are told, and the next job becomes the oldest. */
static inline void sh4der_dmaq_finish_(sh4der_dmaq_t *q, int status) {
    const sh4der_dmaq_job_t j = q->job[q->finished & (SH4DER_DMAQ_SLOTS - 1u)];

    q->finished++;
    q->offset = 0u;
    if (status > 0)
        q->copied++;
    else
        q->failed++;
    if (j.done)
        *j.done = status;
    if (j.cb)
        j.cb(j.arg, status);
}

/** \brief The hardware refused to start the piece (the channel is busy with another copy):
    nothing runs; the same piece is tried at the next start. */
static inline void sh4der_dmaq_refused(sh4der_dmaq_t *q) {
    q->piece = 0u;
    q->refused++;
}

/** \brief The running piece ended at `now_us`. Returns 1 when that finished its job. */
static inline int sh4der_dmaq_ended(sh4der_dmaq_t *q, uint64_t now_us) {
    const sh4der_dmaq_job_t *j = &q->job[q->finished & (SH4DER_DMAQ_SLOTS - 1u)];
    const uint64_t us = now_us - q->piece_us;
    const uint32_t us32 = us > 0xffffffffu ? 0xffffffffu : (uint32_t)us;

    if (q->piece == 0u)
        return 0;
    if (j->dir == SH4DER_DMAQ_UP) {
        q->bytes_up += q->piece;
        q->us_up += us32;
    } else {
        q->bytes_down += q->piece;
        q->us_down += us32;
    }
    q->offset += q->piece;
    q->piece = 0u;
    q->pieces++;
    if (q->offset < j->bytes)
        return 0;
    sh4der_dmaq_finish_(q, 1);
    return 1;
}

/** \brief 1 when a piece runs and has run longer than SH4DER_DMAQ_STALL_US at `now_us`:
    it is overdue. */
static inline int sh4der_dmaq_stalled(const sh4der_dmaq_t *q, uint64_t now_us) {
    return q->piece != 0u && now_us - q->piece_us > SH4DER_DMAQ_STALL_US;
}

/** \name What a sleeping pause does next (sh4der_dmaq_pause_step_)
    @{ */
#define SH4DER_DMAQ_STEP_DONE   0u      /**< \brief no piece runs: stop waiting */
#define SH4DER_DMAQ_STEP_SLEEP  1u      /**< \brief sleep until the piece's end wakes it */
#define SH4DER_DMAQ_STEP_SETTLE 2u      /**< \brief settle the piece now, then stop waiting */
/** @} */

/** \brief Internal: one look by a sleeping pause at `now_us`. `idle` is 1 when the channel
    has read idle for long enough to trust it: the piece ended and its interrupt was lost.
    `time_limit` is 1 in SH4DER_DMAQ_PAUSE_SLEEP, where an overdue piece is settled (the queue
    halts); 0 in SH4DER_DMAQ_PAUSE_SLEEP_ONLY, where only an idle channel settles it. */
static inline uint32_t sh4der_dmaq_pause_step_(const sh4der_dmaq_t *q, uint64_t now_us,
                                               int idle, int time_limit) {
    if (q->piece == 0u)
        return SH4DER_DMAQ_STEP_DONE;
    if (idle)
        return SH4DER_DMAQ_STEP_SETTLE;
    if (time_limit && sh4der_dmaq_stalled(q, now_us))
        return SH4DER_DMAQ_STEP_SETTLE;
    return SH4DER_DMAQ_STEP_SLEEP;
}

/** \brief Count one pause that waited `us` microseconds for the running piece. */
static inline void sh4der_dmaq_pause_waited(sh4der_dmaq_t *q, uint32_t us) {
    if (us > q->pause_max_us)
        q->pause_max_us = us;
}

/** \brief Count one scene begin that waited `us` microseconds for the running piece. */
static inline void sh4der_dmaq_begin_waited(sh4der_dmaq_t *q, uint32_t us) {
    q->begin_waits++;
    q->begin_wait_us += us;
    if (us > q->begin_wait_max)
        q->begin_wait_max = us;
}

/** \brief Fail every job left (each flag -1, each callback told), with nothing running. */
static inline void sh4der_dmaq_drop(sh4der_dmaq_t *q) {
    q->piece = 0u;
    while (sh4der_dmaq_count(q) != 0u)
        sh4der_dmaq_finish_(q, -1);
}

/** \brief The running piece is overdue and the channel still reads busy: the queue turns
    itself off. Every job left fails, and nothing starts again until sh4der_dmaq_reset. The
    copy is left to end on its own; with no piece set, its end interrupt is ignored. */
static inline void sh4der_dmaq_halt(sh4der_dmaq_t *q) {
    q->overdue++;
    q->halted = 1u;
    sh4der_dmaq_drop(q);
}

/** \brief The running piece was stopped by an address error: the queue turns itself off as
    after an overdue piece. Every job left fails, and nothing starts again until
    sh4der_dmaq_reset. */
static inline void sh4der_dmaq_addr_error(sh4der_dmaq_t *q) {
    q->addr_errors++;
    q->halted = 1u;
    sh4der_dmaq_drop(q);
}

/* ---- the Dreamcast side (src/sh4der_dmaq.c) ------------------------------------------- */

#ifdef _arch_dreamcast

/** \brief Turn the queue on with the channel `channel`: SH4DER_DMAQ_PVR or SH4DER_DMAQ_CH3.
    PVR-DMA: it takes the PVR DMA's end interrupt and the channel, and pvrx refuses its
    blocking copies from now on. Channel 3: it saves the channel's registers and
    KallistiOS's handler for its end interrupt (EXC_DMAC_DMTE3) and puts its own handler in;
    its budget per gap is SH4DER_DMAQ_CH3_BUDGET unless sh4der_dmaq_budget chose one. Either
    way it opens and closes its gate at every scene pvrx sees end and begin. Call after
    pvr_init and sh4der_pvrx_wait_hook(1), between scenes. 1 on (also when it is already on
    with this channel); 0 refused: the channel holds a copy that is not the queue's, the
    DMAC is off or stopped (DMAOR, channel 3), the queue is on with the other channel, or an
    earlier shutdown has not given its channel back yet. */
int sh4der_dmaq_init_on(uint32_t channel);

/** \brief sh4der_dmaq_init_on(SH4DER_DMAQ_PVR). */
int sh4der_dmaq_init(void);

/** \brief The channel in use, held or last used: SH4DER_DMAQ_PVR or SH4DER_DMAQ_CH3. */
int sh4der_dmaq_channel(void);

/** \brief Turn the queue off: the running piece is waited for (up to SH4DER_DMAQ_STALL_US,
    as at a scene's begin), every job left fails, and the channel is given back: PVR-DMA's
    interrupt goes back and pvrx's blocking copies are allowed again; channel 3 gets back its
    registers as init found them (its enable bit off) and KallistiOS's end handler. A running
    copy is never stopped. Call between scenes, before sh4der_pvrx_wait_hook(0) and pvr_shutdown.
    1: the channel reads idle and is given back. 0: a copy may still be running (the piece was
    overdue, or the queue had halted). The channel then stays held, the RAM and video memory of
    the jobs pushed must not be freed or reused yet, and pvr_shutdown must not be called. Call
    it again later: each call reads the channel and gives it back once idle. sh4der_dmaq_init
    also gives it back once idle, then takes it again. */
int sh4der_dmaq_shutdown(void);

/** \brief Add a job. Its ticket (0 or more), SH4DER_DMAQ_FULL, SH4DER_DMAQ_BAD or
    SH4DER_DMAQ_OFF (not on, or halted). Between scenes it starts at once when the channel is
    free; inside a scene at the scene's finish. Until its done flag is set, do not touch the
    RAM, and do not draw from that video memory in any scene not yet rendered. */
int sh4der_dmaq_push(const sh4der_dmaq_job_t *job);

/** \brief Jobs pushed and not yet finished. */
unsigned sh4der_dmaq_pending(void);

/** \brief 1 while the queue's channel holds a copy that has not ended. For a check that no
    copy runs inside a scene. On channel 3 it is an on-chip read that does not slow the
    copy; on PVR-DMA it reads the DMA's busy register, which does. */
int sh4der_dmaq_channel_busy(void);

/** \brief 1 when the job with this ticket has finished (its flag says how). */
int sh4der_dmaq_done(int ticket);

/** \brief Sleep until the queue is empty, between scenes: before freeing a block the jobs
    use, or before shutdown. Not a way to load: loads use pvr_txr_load. The budget is
    lifted until the next scene's hand-off, so a wait with no scene drawn still empties the
    queue. 0 empty, -1 timed out, SH4DER_DMAQ_MISUSE at once inside an open
    scene or while paused (the gate is shut, nothing would move), SH4DER_DMAQ_OFF when the
    queue is not on or has halted. */
int sh4der_dmaq_wait(uint32_t timeout_us);

/** \brief Shut the gate for a GD-ROM read (or any other G1 DMA): a safety rule, so no copy of
    the queue's runs beside a disc read. When a piece runs, the pause waits for it; how it
    waits is set when the library is built (sh4der_dmaq_pause_mode). A running copy is never
    stopped.
    1: paused, and the channel reads idle. Start the read, then call sh4der_dmaq_resume once.
    0: not paused (the count is undone), because a copy may still run on the channel (a piece
    was overdue and the queue halted, or a copy that is not the queue's). Do not start the
    read and do not call resume; call sh4der_dmaq_pause again later until it returns 1.
    Pauses nest: each 1 needs its own resume. Pushes are still taken and wait. Works with the
    queue off too; the count is kept across sh4der_dmaq_init. Call it outside interrupts,
    between scenes or inside one. */
int sh4der_dmaq_pause(void);

/** \name How sh4der_dmaq_pause waits for the running piece
    Chosen when src/sh4der_dmaq.c is built, with -DSH4DER_DMAQ_PAUSE_MODE=<mode>.
    - SH4DER_DMAQ_PAUSE_SPIN (3, the default): the pause spins until the piece ends, reading
      the channel now and then, for at most SH4DER_DMAQ_STALL_US; an overdue piece halts the
      queue. The same wait as at a scene's begin.
    - SH4DER_DMAQ_PAUSE_SLEEP (1): the pause sleeps, and the piece's end interrupt wakes it.
      If no end comes, it wakes at SH4DER_DMAQ_STALL_US, and the overdue piece halts the
      queue as in mode 3.
    - SH4DER_DMAQ_PAUSE_SLEEP_ONLY (2): the pause sleeps until the piece's end interrupt, with
      no time limit. If the end never comes, the pause sleeps until sh4der_dmaq_shutdown
      wakes it, and returns 0. The program must notice a call that has not returned (a hang
      watch) and shut the queue down itself.
    In modes 1 and 2 a pause that cannot sleep (inside an interrupt, or with interrupts
    already off) does not wait at all: it returns 0 while a piece runs, and the caller tries
    again. A scene's begin always waits as in mode 3.
    @{ */
#define SH4DER_DMAQ_PAUSE_SLEEP      1
#define SH4DER_DMAQ_PAUSE_SLEEP_ONLY 2
#define SH4DER_DMAQ_PAUSE_SPIN       3
/** @} */

/** \brief The mode sh4der_dmaq_pause was built with: SH4DER_DMAQ_PAUSE_SLEEP, _SLEEP_ONLY or
    _SPIN. */
int sh4der_dmaq_pause_mode(void);

/** \brief Resume one pause. When it was the last and no scene is open, the gate opens and the
    next piece starts; inside a scene it opens at the scene's hand-off. 1 opened now, 0 still
    shut, SH4DER_DMAQ_MISUSE when not paused. */
int sh4der_dmaq_resume(void);

/** \brief The queue and its counts, to read. */
const sh4der_dmaq_t *sh4der_dmaq_state(void);

/** \brief Set the bytes the queue may start between a scene's hand-off and the next begin
    (rounded down to 32-byte units); 0: no limit. It applies at once and is kept across
    sh4der_dmaq_init_on and overrides the channel's default (SH4DER_DMAQ_CH3_BUDGET on
    channel 3, none on PVR-DMA). Call it outside interrupts. */
void sh4der_dmaq_budget(uint32_t bytes);

#endif /* _arch_dreamcast */

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_DMAQ_H */
