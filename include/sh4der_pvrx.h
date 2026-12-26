/*
   ██████╗ ██╗   ██╗██████╗
   ██╔══██╗██║   ██║██╔══██╗
   ██████╔╝██║   ██║██████╔╝
   ██╔═══╝ ╚██╗ ██╔╝██╔══██╗
   ██║      ╚████╔╝ ██║  ██║
   ╚═╝       ╚═══╝  ╚═╝  ╚═╝
   ███████╗██╗  ██╗████████╗███████╗███╗   ██╗███████╗██╗ ██████╗ ███╗   ██╗███████╗
   ██╔════╝╚██╗██╔╝╚══██╔══╝██╔════╝████╗  ██║██╔════╝██║██╔═══██╗████╗  ██║██╔════╝
   █████╗   ╚███╔╝    ██║   █████╗  ██╔██╗ ██║███████╗██║██║   ██║██╔██╗ ██║███████╗
   ██╔══╝   ██╔██╗    ██║   ██╔══╝  ██║╚██╗██║╚════██║██║██║   ██║██║╚██╗██║╚════██║
   ███████╗██╔╝ ██╗   ██║   ███████╗██║ ╚████║███████║██║╚██████╔╝██║ ╚████║███████║
   ╚══════╝╚═╝  ╚═╝   ╚═╝   ╚══════╝╚═╝  ╚═══╝╚══════╝╚═╝ ╚═════╝ ╚═╝  ╚═══╝╚══════╝

   SH4DER-PVR: pvrx, a layer over KallistiOS's PVR driver

   sh4der_pvrx.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE); it needs a current one
   (written against 568c3404, 2026-10-11). Nothing of KallistiOS is copied or changed.
*/

/** \file    sh4der_pvrx.h
    \brief   Five things this project's console tests showed KallistiOS's PVR driver does not
             do, or does slowly, gathered from the test programs into one place.

    It is a layer: it calls KallistiOS and reads or writes Holly's registers beside it. It
    does not fork KallistiOS and edits none of its files. Every Dreamcast function has a
    fallback to KallistiOS's own call, or refuses and says so.

    Each function below comes from a test program; its comment names the file it came from.
    A sequence marked "do not change without re-measuring" is one whose timing a program
    depends on.

    The left column is what KallistiOS does with the same job, for comparison. Clients use the
    right-hand calls; the copies into video memory in the first two rows are PVR DMA.

    | Call | What KallistiOS does (for comparison) | What this does |
    |---|---|---|
    | sh4der_pvrx_wait_render_done_poll | pvr_wait_render_done sleeps; it wakes on the scheduler tick, after the render is done | the same sleeping wait; the hook's handler wakes the sleeper at once |
    | sh4der_pvrx_vram_download | no call | PVR-DMA, video memory to RAM |
    | sh4der_pvrx_vram_upload | pvr_txr_load / sq_cpy, a CPU copy | PVR-DMA, RAM to video memory |
    | sh4der_pvrx_txr_upload | pvr_txr_load, a CPU copy, no render wait | render wait, PVR-DMA |
    | sh4der_pvrx_ta_errors | hooks the TA's error events only under PVR_RENDER_DBG, and only logs | counts them after KallistiOS's handler, gives an overflow flag |
    | sh4der_pvrx_revision | no call | reads REVISION and SB_REVISION |
    | sh4der_pvrx_clip_set | PVR_CMD_USERCLIP is the client's to send | a dummy polygon, then the clip (Sega's bug list, CORE 18) |

    PVR-DMA rule: NEVER USE DURING A DISC READ. Holly PVR-DMA and GD-ROM G1 DMA share SH-4
    DMAC channel 0 in DDT mode (BUS-060, BUS-074), so concurrent disc reads can hang the drive.
    Use PVR-DMA only for lazy hot-swaps when VRAM is low and you need to emergency-swap an
    asset out/in without using the SH-4, through the DMA queue (sh4der_dmaq). Use CPU
    pvr_txr_load for normal loads and uploads between scenes.

    Measurements and recommended settings: wiki/effects/pvrx.md

    The waits: sh4der_pvrx_wait_hook(1) after every pvr_init, every scene ended through
    sh4der_pvrx_scene_finish, sh4der_pvrx_wait_idle where the program waits, and
    sh4der_pvrx_wait_hook(0) before pvr_shutdown. Each wait is KallistiOS's sleeping one,
    woken at once by the render-done handler; nothing spins on a clock.

    Never wait for ready inside a scene: wait between scenes. Begin scenes through
    sh4der_pvrx_scene_begin (or link the begin wrap) and the wait guard (section 1b) refuses
    such a wait at once and counts it, instead of letting it run out its timeout every frame.
    sh4der_pvrx_frame_check gives an overlay the frame's waits in one call.

    Clear a picture only through sh4der_pvrx_clear (section 1c): its quad never writes depth,
    so nothing drawn over it can tie with it and lose triangles.

    Not in v1 (design only, see the end of this file): a render target pass through a tile
    list cut to the target; the 480-row limit of a target.

    The inline part (alignment, addresses, the counters' arithmetic, the clip words, the
    revision table) is plain C with no KallistiOS in it: test/pvrx_test.c checks it on a
    host. The rest is src/sh4der_pvrx.c, Dreamcast only.

    Maturity: wiki/features.md
    The effect: nothing on screen. Shorter frames where a render target pass is waited
      for, a copy of video memory in RAM, a flag when the tile accelerator ran out.
    Developed for: this library's own render target passes and console tests.
    Use it for: any KallistiOS program that renders to a texture every frame, reads a
      render target back, or wants to know that a frame overflowed.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_PVRX_H
#define SH4DER_PVRX_H

#include <stddef.h>
#include <stdint.h>
#include "sh4der_guard.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning
    @{ */
#define SH4DER_PVRX_WAIT_US       100000u   /**< \brief sh4der_pvrx_wait_ready_poll's timeout; the woken waits do not read it. */
/** \brief A copy, either way, gives up after this long (the benches' limit). */
#define SH4DER_PVRX_DMA_US        200000u
#define SH4DER_PVRX_DMA_UNIT      32u       /**< \brief PVR-DMA moves 32-byte units: the destination's alignment and the length's step. */
/** @} */

/* ---- 1. the wait: the render-done count ----------------------------------------------- */

/** \brief 1 while fewer render-done events were seen than scenes were finished.
    Both are counts that wrap; the difference as a signed number is right as long as fewer
    than 2^31 scenes are outstanding. `seen` is the render-done events the hook's handler
    counted, `want` the scenes sh4der_pvrx_scene_finish (or the wrap) counted; a 0 means
    every finished scene has rendered. */
static inline int sh4der_pvrx_wait_behind(uint32_t seen, uint32_t want) {
    return (int32_t)(seen - want) < 0;
}

/* ---- 1b. the wait guard: never wait for ready inside a scene --------------------------
   KallistiOS says the PVR is ready for a new scene only once every list that pvr_init gave
   room to has been sent, and pvr_scene_finish sends the ones a program left out. So a wait
   for ready between a scene's begin and its finish can run out its whole timeout (100 ms)
   every frame, with nothing on screen to say why. The guard knows when a scene is open:
   the waits for ready (sh4der_pvrx_wait_ready_poll, sh4der_pvrx_wait_idle) refuse there,
   return SH4DER_PVRX_WAIT_MISUSE at once and count it; with SH4DER_PVRX_STRICT 1 they also
   print what went wrong and stop the program. A wait for render done stays allowed inside a
   scene: it waits for the scene before. Every wait is timed: the timeouts, the waits longer
   than SH4DER_PVRX_WAIT_SLOW_US and the time spent waiting are counted, and
   sh4der_pvrx_frame_check gives them per frame for an overlay.

   The guard sees a scene open only when it was begun through pvrx (sh4der_pvrx_scene_begin,
   sh4der_pvrx_scene_begin_rtt, sh4der_pvrx_scene_begun after a begin of your own, or the
   begin wrap) and ended through sh4der_pvrx_scene_finish or the finish wrap. If a scene it
   saw begin is ended with a plain pvr_scene_finish, the next begin finds the scene still
   open: the guard counts that (`unfinished`), stops refusing waits for the rest of the run
   (it can no longer tell where scenes end) and, with SH4DER_PVRX_STRICT 1, stops the
   program with a message. A program that begins no scene through pvrx sees no change.

   This part is plain C (test/pvrx_test.c runs it with a made-up clock); src/sh4der_pvrx.c
   keeps one guard for the program and calls it. */

#define SH4DER_PVRX_WAIT_SLOW_US  16667u    /**< \brief A wait longer than this (one frame at 60 Hz) is counted as slow. */
#define SH4DER_PVRX_WAIT_MISUSE   (-2)      /**< \brief What a wait for ready returns when it is called inside an open scene. */
#define SH4DER_PVRX_LINE          48u       /**< \brief Bytes sh4der_pvrx_frame_line writes at most, the closing 0 included. */

/** \brief 1: a wait for ready inside a scene, or a scene ended where the guard could not see it, prints a message and
    stops the program. Defaults to 1 in a build without NDEBUG and 0 in one with it; define it to choose. Read when
    src/sh4der_pvrx.c is compiled. */
#ifndef SH4DER_PVRX_STRICT
#ifndef NDEBUG
#define SH4DER_PVRX_STRICT 1
#else
#define SH4DER_PVRX_STRICT 0
#endif
#endif

/** \brief The guard's counts since the program started (every count wraps). Zero it to start. */
typedef struct sh4der_pvrx_guard {
    uint32_t open;          /**< \brief 1 between a scene's begin and its finish */
    uint32_t untracked;     /**< \brief 1 once a scene ended where the guard could not see it: no more refusals */
    uint32_t begins;        /**< \brief scenes begun */
    uint32_t unfinished;    /**< \brief begins that found the scene before still open (a plain pvr_scene_finish) */
    uint32_t misuse;        /**< \brief waits for ready refused inside a scene */
    uint32_t waits;         /**< \brief waits timed */
    uint32_t timeouts;      /**< \brief waits that failed or timed out */
    uint32_t slow;          /**< \brief waits longer than SH4DER_PVRX_WAIT_SLOW_US */
    uint32_t wait_us;       /**< \brief time spent waiting, microseconds */
    uint32_t marked;        /**< \brief 1 once sh4der_pvrx_guard_frame has run: the marks below are set */
    uint64_t mark_us;       /**< \brief the clock at the last frame check */
    uint32_t mark_misuse, mark_waits, mark_timeouts, mark_slow, mark_wait_us, mark_unfinished;
    uint32_t clears;        /**< \brief clears and shapes refused by the clear guard (section 1c) */
    uint32_t mark_clears;
} sh4der_pvrx_guard_t;

/** \brief What happened to the waits since the last frame check: what sh4der_pvrx_frame_check gives an overlay. */
typedef struct sh4der_pvrx_frame {
    uint32_t frame_us;      /**< \brief time since the last check (0 on the first) */
    uint32_t wait_us;       /**< \brief of it, time spent in pvrx's waits */
    uint32_t waits;         /**< \brief waits */
    uint32_t misuse;        /**< \brief waits for ready refused inside a scene */
    uint32_t timeouts;      /**< \brief waits that failed or timed out */
    uint32_t slow;          /**< \brief waits longer than SH4DER_PVRX_WAIT_SLOW_US */
    uint32_t unfinished;    /**< \brief scenes ended where the guard could not see it */
    uint32_t open;          /**< \brief 1 when a scene is open at the check (check between frames, so this should be 0) */
    uint32_t untracked;     /**< \brief 1 once the guard has stopped refusing (see unfinished) */
    uint32_t misuse_total;  /**< \brief refusals since the start */
    uint32_t timeouts_total;/**< \brief timeouts since the start */
    uint32_t clears;        /**< \brief clears and shapes refused by the clear guard (section 1c) */
} sh4der_pvrx_frame_t;

/** \brief A scene begins. Returns 1; 0 when the scene before was still open (it was ended with a plain
    pvr_scene_finish): that is counted and the guard stops refusing. */
static inline int sh4der_pvrx_guard_begin(sh4der_pvrx_guard_t *g) {
    int ok = 1;

    if (g->open) { g->unfinished++; g->untracked = 1u; ok = 0; }
    g->open = 1u;
    g->begins++;
    return ok;
}

/** \brief The open scene is finished. */
static inline void sh4der_pvrx_guard_finish(sh4der_pvrx_guard_t *g) {
    g->open = 0u;
}

/** \brief May a wait for ready go on now? 1 yes; 0 inside an open scene, and the refusal is counted. */
static inline int sh4der_pvrx_guard_ready(sh4der_pvrx_guard_t *g) {
    if (g->open && !g->untracked) { g->misuse++; return 0; }
    return 1;
}

/** \brief Count one wait that took `us` microseconds and returned `r` (below 0: failed or timed out). */
static inline void sh4der_pvrx_guard_waited(sh4der_pvrx_guard_t *g, uint32_t us, int r) {
    g->waits++;
    g->wait_us += us;
    if (r < 0) g->timeouts++;
    if (us > SH4DER_PVRX_WAIT_SLOW_US) g->slow++;
}

/** \brief The frame check: what changed since the last call, with `now_us` the clock now, into `f`; the marks move to
    now. Returns 1 when this frame had a refusal, a timeout, a slow wait or an unseen scene end; 0 otherwise. */
static inline int sh4der_pvrx_guard_frame(sh4der_pvrx_guard_t *g, uint64_t now_us, sh4der_pvrx_frame_t *f) {
    const uint64_t dt = g->marked ? now_us - g->mark_us : 0u;

    f->frame_us = dt > 0xffffffffu ? 0xffffffffu : (uint32_t)dt;
    f->wait_us = g->wait_us - g->mark_wait_us;
    f->waits = g->waits - g->mark_waits;
    f->misuse = g->misuse - g->mark_misuse;
    f->timeouts = g->timeouts - g->mark_timeouts;
    f->slow = g->slow - g->mark_slow;
    f->unfinished = g->unfinished - g->mark_unfinished;
    f->open = g->open;
    f->untracked = g->untracked;
    f->misuse_total = g->misuse;
    f->timeouts_total = g->timeouts;
    f->clears = g->clears - g->mark_clears;
    g->marked = 1u;
    g->mark_us = now_us;
    g->mark_wait_us = g->wait_us;
    g->mark_waits = g->waits;
    g->mark_misuse = g->misuse;
    g->mark_timeouts = g->timeouts;
    g->mark_slow = g->slow;
    g->mark_unfinished = g->unfinished;
    g->mark_clears = g->clears;
    return (f->misuse | f->timeouts | f->slow | f->unfinished | f->clears) != 0u;
}

/** \brief Appends the number `v` / 10^`dec` in decimal at `p` (at most `room` bytes, no closing 0); returns the bytes
    written. */
static inline unsigned sh4der_pvrx_put_num_(char *p, unsigned room, uint32_t v, unsigned dec) {
    char t[12];
    unsigned n = 0u, d = 0u, k = 0u;

    do {
        if (dec && d == dec) t[n++] = '.';
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
        d++;
    } while (v || d <= dec);
    while (n && k < room) p[k++] = t[--n];
    return k;
}

/** \brief Appends the text `s` at `p` (at most `room` bytes, no closing 0); returns the bytes written. */
static inline unsigned sh4der_pvrx_put_str_(char *p, unsigned room, const char *s) {
    unsigned k = 0u;

    while (s[k] && k < room) { p[k] = s[k]; k++; }
    return k;
}

/** \brief One line for an overlay, at most SH4DER_PVRX_LINE bytes with its closing 0. A good frame reads
    "waits ok 0.4 of 16.7 ms"; a bad one names what went wrong: "waits: 1 in a scene 0 timed out 1 slow", or
    "waits: a scene ended unseen" once the guard has stopped refusing, "clears: 1 refused" when the clear guard
    (section 1c) refused a clear or a shape. Returns 1 for a bad frame. */
static inline int sh4der_pvrx_frame_line(const sh4der_pvrx_frame_t *f, char *buf) {
    const unsigned room = SH4DER_PVRX_LINE - 1u;
    unsigned n = 0u;
    int bad = (f->misuse | f->timeouts | f->slow | f->unfinished | f->clears) != 0u;

    if (f->clears) {
        n += sh4der_pvrx_put_str_(buf + n, room - n, "clears: ");
        n += sh4der_pvrx_put_num_(buf + n, room - n, f->clears, 0u);
        n += sh4der_pvrx_put_str_(buf + n, room - n, " refused");
    } else if (f->unfinished || (f->untracked && !bad)) {
        n += sh4der_pvrx_put_str_(buf + n, room - n, "waits: a scene ended unseen");
        bad = 1;
    } else if (bad) {
        n += sh4der_pvrx_put_str_(buf + n, room - n, "waits: ");
        n += sh4der_pvrx_put_num_(buf + n, room - n, f->misuse, 0u);
        n += sh4der_pvrx_put_str_(buf + n, room - n, " in a scene ");
        n += sh4der_pvrx_put_num_(buf + n, room - n, f->timeouts, 0u);
        n += sh4der_pvrx_put_str_(buf + n, room - n, " timed out ");
        n += sh4der_pvrx_put_num_(buf + n, room - n, f->slow, 0u);
        n += sh4der_pvrx_put_str_(buf + n, room - n, " slow");
    } else {
        n += sh4der_pvrx_put_str_(buf + n, room - n, "waits ok ");
        n += sh4der_pvrx_put_num_(buf + n, room - n, f->wait_us / 100u, 1u);
        n += sh4der_pvrx_put_str_(buf + n, room - n, " of ");
        n += sh4der_pvrx_put_num_(buf + n, room - n, f->frame_us / 100u, 1u);
        n += sh4der_pvrx_put_str_(buf + n, room - n, " ms");
    }
    buf[n] = '\0';
    return bad;
}

/* ---- 1c. the clear guard: a clear never ties with what is drawn over it ---------------
   A picture (a render target, or part of the screen) is cleared by a flat opaque quad drawn
   first. The chip works out a flat triangle's depth a unit above or below its corners' value,
   and which way differs from triangle to triangle. So a shape drawn over the clear at the
   clear's own depth wins or loses each of its triangles on its own: with the translucent list
   sorted per pixel, a translucent fragment is drawn only above the opaque depth, and an opaque
   one with a compare of greater, less or equal ties the same way. The shape then shows with
   straight cuts along its triangles' edges.

   The one way to clear: compile the header with sh4der_pvrx_clear_hdr and send the quad with
   sh4der_pvrx_clear. Its quad never writes depth, so what is drawn over it compares with the
   background plane, far behind, and it sits at SH4DER_PVRX_CLEAR_Z. sh4der_pvrx_clear refuses
   a header that writes depth. A shape drawn over a clear sits at SH4DER_PVRX_OVER_Z or nearer;
   an effect that draws over a clear checks its depth with SH4DER_PVRX_OVER (a build without
   NDEBUG; a build with it checks nothing). Each refusal is counted (the frame check's
   `clears`) and, with SH4DER_PVRX_STRICT 1, stops the program with a message naming the call.
   tools/check_clears.py (in make test) fails on a clear header that writes depth and on a
   clear quad sent another way. */

#define SH4DER_PVRX_CLEAR_Z   0.001f    /**< \brief The clear quad's depth (1/w): in front of the background plane (KallistiOS's 0.0001), behind every shape. */
#define SH4DER_PVRX_OVER_Z    0.01f     /**< \brief The least depth (1/w) of a shape drawn over a clear. */
#define SH4DER_PVRX_ISP_ZWRITE_OFF 0x04000000u  /**< \brief The header's second word, bit 26: depth write off. */

/** \brief 1 when this compiled header (KallistiOS pvr_poly_hdr_t, eight 32-bit words) may clear a picture: it was
    compiled (sh4der_poly_hdr_ok) and its depth write is off. */
static inline int sh4der_pvrx_clear_hdr_ok(const uint32_t hdr[8]) {
    return sh4der_poly_hdr_ok(hdr) && (hdr[1] & SH4DER_PVRX_ISP_ZWRITE_OFF) != 0u;
}

/** \brief 1 when a shape at depth z (1/w) may be drawn over a clear: finite and at SH4DER_PVRX_OVER_Z or nearer. */
static inline int sh4der_pvrx_over_ok(float z) {
    return sh4der_finite_(z) && z >= SH4DER_PVRX_OVER_Z;
}

/** \brief Count one refusal of the clear guard. */
static inline void sh4der_pvrx_guard_clear_bad(sh4der_pvrx_guard_t *g) {
    g->clears++;
}

/* ---- 2. the download: addresses ------------------------------------------------------- */

#define SH4DER_PVRX_AREA_64   0   /**< \brief Video memory through the 64-bit area (0x04000000): what a texture and a render target use. */
#define SH4DER_PVRX_AREA_32   1   /**< \brief Through the 32-bit area (0x05000000). */

#define SH4DER_PVRX_END_POLL  0   /**< \brief The end is read from the busy bit (SB_PDST). */
#define SH4DER_PVRX_END_IRQ   1   /**< \brief The end is taken from the interrupt (ISTNRM bit 11, event 0x000b). */

/** \brief 1 when PVR-DMA can fill this destination: not null, 32-byte aligned, a length
    that is a whole number of 32-byte units and not 0. The address is the pointer's value;
    nothing is read. */
static inline int sh4der_pvrx_dma_ok(const void *dst, uint32_t bytes) {
    const uintptr_t a = (uintptr_t)dst;

    return a != 0u && (a & (SH4DER_PVRX_DMA_UNIT - 1u)) == 0u && bytes != 0u && (bytes & (SH4DER_PVRX_DMA_UNIT - 1u)) == 0u;
}

/** \brief The length rounded up to whole 32-byte units: the size to give the buffer. */
static inline uint32_t sh4der_pvrx_dma_round(uint32_t bytes) {
    return (bytes + (SH4DER_PVRX_DMA_UNIT - 1u)) & ~(SH4DER_PVRX_DMA_UNIT - 1u);
}

/** \brief The word for SB_PDSTAP: the video memory address in the chosen area.
    From demo/psm/bench/bench_h1.c pd_start (64-bit form) and demo/psm/spike/ab_spike.c
    (both forms).
    Measured: do not change without re-measuring. */
static inline uint32_t sh4der_pvrx_dma_src(uint32_t vram_addr, int area) {
    return (area == SH4DER_PVRX_AREA_32 ? 0x05000000u : 0x04000000u) | (vram_addr & 0x00ffffffu);
}

/** \brief The word for SB_PDSTAR: the RAM address with the segment bits and the low five
    bits off. From bench_h1.c pd_start. Measured: do not change without re-measuring. */
static inline uint32_t sh4der_pvrx_dma_dst(uint32_t ram_addr) {
    return ram_addr & 0x1fffffe0u;
}

/* ---- 3. the TA's error events: the counts --------------------------------------------- */

/** \brief The six events, in the order of their codes 0x0200 to 0x0205 (KallistiOS's ASIC_EVT_PVR_ISP_OUTOFMEM + i is
    bit i of the system bus's error status, SB_ISTERR). */
enum {
    SH4DER_PVRX_TA_ISP = 0,        /**< A render filled the ISP's parameter cache (its sort cache, not the vertex buffer). */
    SH4DER_PVRX_TA_STRIP,          /**< A render was stopped because the strip buffer was switched. */
    SH4DER_PVRX_TA_PARAM,          /**< The TA's parameters reached TA_ISP_LIMIT: the vertex buffer is full. */
    SH4DER_PVRX_TA_OPB,            /**< The object lists reached TA_OL_LIMIT: the bin pool is full. */
    SH4DER_PVRX_TA_INPUT_ERR,      /**< An illegal parameter: a strip of one or two vertices, or a record cut short. */
    SH4DER_PVRX_TA_INPUT_OVERFLOW, /**< The TA's input queue overflowed. */
    SH4DER_PVRX_TA_EVENTS
};

/** \brief Event counts since the hook (or since boot of the layer); they wrap. */
typedef struct sh4der_pvrx_ta {
    uint32_t n[SH4DER_PVRX_TA_EVENTS];
} sh4der_pvrx_ta_t;

/** \brief out = now - base, per event: the events between two readings (wrap safe).
    From demo/psm/patches/auto.diff, psm_auto_frame (the town's autorun). */
static inline void sh4der_pvrx_ta_since(const sh4der_pvrx_ta_t *now, const sh4der_pvrx_ta_t *base, sh4der_pvrx_ta_t *out) {
    unsigned i;

    for (i = 0; i < SH4DER_PVRX_TA_EVENTS; i++) out->n[i] = now->n[i] - base->n[i];
}

/** \brief The TA registers read when an OPB event comes, to tell a buffer switch from a real
    overflow. */
typedef struct sh4der_pvrx_ta_regs {
    uint32_t opb_pos;       /**< PVR_TA_OPB_POS as read: the next spare block, in 4-byte words */
    uint32_t opb_init;      /**< PVR_TA_OPB_INIT: where the spare area starts, in bytes */
    uint32_t vtx_pos;       /**< PVR_TA_VERTBUF_POS: the next free byte of the vertex buffer */
    uint32_t vtx_start;     /**< PVR_TA_VERTBUF_START: where the vertex buffer starts */
} sh4der_pvrx_ta_regs_t;

/** \brief PVR_TA_OPB_POS counts 4-byte words: shifted left by this, it is a byte address. */
#define SH4DER_PVRX_OPB_POS_SHIFT 2u

/** \brief 1 when an OPB event was raised by KallistiOS switching the TA to its other buffer
    set, with nothing lost. At the switch KallistiOS writes the new set's OPB registers and
    restarts the TA; the event comes from that switch, so when it is read the TA has taken no
    spare block (the position is at INIT) and no vertex (the vertex position is at its start).
    A real overflow normally takes vertices first, so it does not match. The case where it is
    read only after the switch, and so does match, is the limit given at
    sh4der_pvrx_ta_opb_switches. */
static inline int sh4der_pvrx_ta_opb_at_switch(const sh4der_pvrx_ta_regs_t *r) {
    const int no_block = (r->opb_pos << SH4DER_PVRX_OPB_POS_SHIFT) == r->opb_init;
    const int no_vertex = r->vtx_pos == r->vtx_start;

    return no_block && no_vertex;
}

/** \brief Counts event `i` (0 to SH4DER_PVRX_TA_EVENTS - 1) in `t`. An OPB event raised at a
    buffer switch (sh4der_pvrx_ta_opb_at_switch on `r`) is counted in `*switches` instead.
    `r` is read only for the OPB event. Returns 1 when the event was counted in `t`, 0 when it
    went to `*switches` or `i` is out of range. */
static inline int sh4der_pvrx_ta_count(sh4der_pvrx_ta_t *t, uint32_t *switches, unsigned i,
                                       const sh4der_pvrx_ta_regs_t *r) {
    if (i >= SH4DER_PVRX_TA_EVENTS)
        return 0;
    if (i == SH4DER_PVRX_TA_OPB && sh4der_pvrx_ta_opb_at_switch(r)) {
        (*switches)++;
        return 0;
    }
    t->n[i]++;
    return 1;
}

/** \brief 1 when the TA ran out of room in these counts: the vertex buffer (PARAM), the bin
    pool (OPB) or the input queue. What was sent last in that frame is lost: KallistiOS drops
    nothing and says nothing. The ISP event is not in it: the render goes on with nothing lost.
    The OPB events that KallistiOS's buffer switch raises are not in the counts at all
    (sh4der_pvrx_ta_opb_switches counts them): wiki/effects/pvrx.md. */
static inline int sh4der_pvrx_ta_overflow(const sh4der_pvrx_ta_t *t) {
    return (t->n[SH4DER_PVRX_TA_PARAM] | t->n[SH4DER_PVRX_TA_OPB] | t->n[SH4DER_PVRX_TA_INPUT_OVERFLOW]) != 0u;
}

/** \brief 1 when any of the six events is in these counts. */
static inline int sh4der_pvrx_ta_any(const sh4der_pvrx_ta_t *t) {
    uint32_t all = 0u;
    unsigned i;

    for (i = 0; i < SH4DER_PVRX_TA_EVENTS; i++) all |= t->n[i];
    return all != 0u;
}

/* ---- 4. the revision: the table ------------------------------------------------------- */

/** \brief Holly's version as text from the two registers' values, by Sega's table (System
    Architecture p.402, Table 9-1;): "1.5", "2.2", "2.3", "2.4 or 2.41" (they read
    the same), "2.42", or "unknown". REVISION alone says only 1.5 or 2.x. */
static inline const char *sh4der_pvrx_revision_name(uint32_t revision, uint32_t sb_revision) {
    const uint32_t core = revision & 0xffffu, sb = sb_revision & 0xffu;

    if (core == 0x0001u && sb == 0x02u) return "1.5";
    if (core != 0x0011u) return "unknown";
    switch (sb) {
    case 0x08u: return "2.2";
    case 0x09u: return "2.3";
    case 0x0au: return "2.4 or 2.41";
    case 0x0bu: return "2.42";
    default: return "unknown";
    }
}

/* ---- 5. the user clip: the words ------------------------------------------------------ */

#define SH4DER_PVRX_CMD_USERCLIP 0x20000000u   /**< \brief The user clip parameter's command word (KallistiOS: PVR_CMD_USERCLIP). */

/** \brief The tiles (32 pixels) that hold the pixels x0 .. x1 - 1 and y0 .. y1 - 1, both
    ends counted, as the clip wants them. 0 when the rectangle is empty. */
static inline int sh4der_pvrx_clip_tiles(unsigned x0, unsigned y0, unsigned x1, unsigned y1, unsigned tile[4]) {
    if (x1 <= x0 || y1 <= y0) return 0;
    tile[0] = x0 >> 5; tile[1] = y0 >> 5; tile[2] = (x1 - 1u) >> 5; tile[3] = (y1 - 1u) >> 5;
    return 1;
}

/** \brief The user clip parameter's eight words for a rectangle in tiles, both ends counted.
    0 (and nothing written) when the rectangle is turned round or leaves a screen of
    tiles_x by tiles_y tiles (20 by 15 at 640 x 480). From demo/psm/ao/ao4_spike.c
    user_clip. */
static inline int sh4der_pvrx_clip_cmd(uint32_t cmd[8], unsigned tx0, unsigned ty0, unsigned tx1, unsigned ty1, unsigned tiles_x, unsigned tiles_y) {
    if (tx0 > tx1 || ty0 > ty1 || tx1 >= tiles_x || ty1 >= tiles_y) return 0;
    cmd[0] = SH4DER_PVRX_CMD_USERCLIP; cmd[1] = cmd[2] = cmd[3] = 0u;
    cmd[4] = tx0; cmd[5] = ty0; cmd[6] = tx1; cmd[7] = ty1;
    return 1;
}

/** \brief The dummy triangle that goes before a change of clip: three screen points
    (x, y, 1 / w) with area, off the screen's left edge, so it draws nothing. A change of
    user clip takes effect one polygon too soon on every revision (Sega's bug list, CORE 18):
    this polygon takes the early change in place of the client's last one. Returns 1 when
    the triangle has area by sh4der_tri_area_ok (a triangle with none is drawn as a line on
    a console and must not be sent). From ao4_spike.c user_clip. */
static inline int sh4der_pvrx_clip_dummy(float v[3][3]) {
    float a[3], b[3], c[3];

    v[0][0] = -64.0f; v[0][1] = 8.0f;  v[0][2] = 0.001f;
    v[1][0] = -64.0f; v[1][1] = 40.0f; v[1][2] = 0.001f;
    v[2][0] = -32.0f; v[2][1] = 8.0f;  v[2][2] = 0.001f;
    a[0] = v[0][0]; a[1] = v[0][1]; a[2] = 1.0f;       /* screen points: the guard's depth is 1, so its area is in pixels */
    b[0] = v[1][0]; b[1] = v[1][1]; b[2] = 1.0f;
    c[0] = v[2][0]; c[1] = v[2][1]; c[2] = 1.0f;
    return sh4der_tri_area_ok(a, b, c, 0.5f, 1.0f);
}

/* ---- the Dreamcast side (src/sh4der_pvrx.c) ------------------------------------------- */

#ifdef _arch_dreamcast

#include <dc/pvr.h>

/** \brief Put this layer's handler on the render-done event, KallistiOS's own kept and
    called first; on = 0 puts KallistiOS's back. Call it after pvr_init, and again after any
    later pvr_init. Any non-zero on (1 or 2 alike): the waits stay KallistiOS's sleeping ones, and
    the handler also calls thd_schedule(true), so the sleeper resumes at once instead of at the next scheduler tick: no
    spinning, other threads keep their time. The same hook point and the same forward to KallistiOS's handler (an
    idea of Falco Girgis, KallistiOS). 1 when the hook is live; 0 when there was no handler to chain
    (the PVR is not started): the waits then fall back to KallistiOS's. */
int sh4der_pvrx_wait_hook(int on);

/** \brief pvr_scene_finish, counted: one finished scene a call while the hook is on (the
    count sh4der_pvrx_wait_behind reads). Use it for EVERY scene (screen and render target)
    while the hook is on, or link the wrap below. */
int sh4der_pvrx_scene_finish(void);

/** \brief OPTIONAL link-time wrap, so a plain pvr_scene_finish is counted too.
    Compile src/sh4der_pvrx_wrap.c into the program and link with -Wl,--wrap=pvr_scene_finish: every
    pvr_scene_finish call in the binary then goes to __wrap_pvr_scene_finish, which calls the real one and counts the
    scene (sh4der_pvrx_scene_noted). With no wrap flag nothing changes and sh4der_pvrx_scene_finish counts as before. A
    program that links the wrap file but not the flag, or the flag but not the file, fails to link: it never half works.
    sh4der_pvrx_wrapped says 1 once the wrap has counted a scene; read it after a scene has finished. */
void sh4der_pvrx_scene_noted(void);
int sh4der_pvrx_wrapped(void);

/** \brief pvr_scene_begin, seen by the wait guard: a scene is open until sh4der_pvrx_scene_finish (or the finish wrap)
    ends it. Use it for every screen scene, or link the begin wrap below. */
void sh4der_pvrx_scene_begin(void);

#ifdef SH4DER_PVRX_HAVE_RTT
/** \brief pvr_scene_begin_rtt, seen by the wait guard (on a KallistiOS that has it: compile with
    -DSH4DER_PVRX_HAVE_RTT). KallistiOS's result: 0 begun, -1 refused (then no scene is open). */
int sh4der_pvrx_scene_begin_rtt(pvr_ptr_t txr, uint32_t render_w, uint32_t render_h, uint32_t stride_px);
#endif

/** \brief Tell the wait guard a scene has begun, after a begin of your own (pvr_scene_begin_txr, or a begin this file
    does not wrap). Does nothing when the begin wrap is linked: the wrap has seen it already. */
void sh4der_pvrx_scene_begun(void);

/** \brief OPTIONAL link-time wrap of the scene begins, so a plain pvr_scene_begin is seen by the guard too.
    Compile src/sh4der_pvrx_wrap_begin.c into the program and link with
    -Wl,--wrap=pvr_scene_begin,--wrap=pvr_scene_begin_txr (and --wrap=pvr_scene_begin_rtt, with the file compiled with
    -DSH4DER_PVRX_HAVE_RTT, on a KallistiOS that has it). Link the finish wrap with it, or end every scene through
    sh4der_pvrx_scene_finish: a scene the guard sees begin but not finish turns the guard off (see section 1b). The
    file without the flags, or the flags without the file, fails to link. sh4der_pvrx_begin_wrapped says 1 once the
    wrap has seen a scene begin. */
void sh4der_pvrx_scene_begin_noted(void);
int sh4der_pvrx_begin_wrapped(void);

/** \brief Call `begun` after every scene begin pvrx sees, and `finished` after every scene
    finish it sees (either may be NULL; NULL, NULL stops the watch). One watcher at a time:
    the DMA queue (sh4der_dmaq.h) opens and closes its gate here. */
void sh4der_pvrx_scene_watch(void (*begun)(void), void (*finished)(void));

/** \brief Wait until the PVR takes a new scene, spinning on pvr_check_ready.
    0 ready, -1 timed out (counted). SH4DER_PVRX_WAIT_MISUSE at once, with no wait, inside an open scene (counted; with
    SH4DER_PVRX_STRICT 1 the program stops with a message): finish the scene first. */
int sh4der_pvrx_wait_ready_poll(uint32_t timeout_us);

/** \brief Wait for the render of the last finished scene: KallistiOS's pvr_wait_render_done and its result, hooked or
    not. With the hook on, the sleeper is woken at once by the render-done handler. 0 done, -1 failed. timeout_us is
    not used by this wait. Allowed inside an open scene: it waits for the scene before. */
int sh4der_pvrx_wait_render_done_poll(uint32_t timeout_us);

/** \brief The whole "no render is reading or writing now" wait in one call: KallistiOS's pvr_wait_ready, then its
    pvr_wait_render_done (a second call returns at once when no render is busy). Use it where code calls
    pvr_wait_ready() + pvr_wait_render_done() (before a texture or tile-table rewrite, before a render target, before a
    level unload or shutdown) and as the wait of a program that waits every frame, always between scenes. With the
    hook on, each sleeping wait is woken at once by the render-done handler; with it off, they are KallistiOS's two
    waits as they are. 0 done, -1 when a wait failed or timed out (the same as `ready = pvr_wait_ready(); ready |=
    pvr_wait_render_done();` shows as < 0). SH4DER_PVRX_WAIT_MISUSE at once, with no wait, inside an open scene, as
    sh4der_pvrx_wait_ready_poll. The client ends its scenes through sh4der_pvrx_scene_finish or the wrap. */
int sh4der_pvrx_wait_idle(void);

/** \brief Waits through pvrx that failed or timed out since the hook. */
unsigned long sh4der_pvrx_wait_timeouts(void);

/** \brief Waits for ready refused inside an open scene since the program started. 0 in a program that is right. */
unsigned long sh4der_pvrx_wait_misuse(void);

/** \brief The frame check for an overlay: what happened to pvrx's waits since the last call (the first call gives a
    frame time of 0), from the program's one guard. No setup: call it once per frame, between scenes. Returns 1 when
    the frame had a refusal, a timeout, a slow wait or a scene ended where the guard could not see it. Draw the result
    with sh4der_pvrx_frame_line, or read the fields. */
int sh4der_pvrx_frame_check(sh4der_pvrx_frame_t *f);

/** \brief The program's guard, to read its totals. */
const sh4der_pvrx_guard_t *sh4der_pvrx_guard(void);

/** \brief Compile the one header a picture is cleared with: untextured, for `list` (PVR_LIST_OP_POLY or
    PVR_LIST_PT_POLY), alpha used (the background plane's is not, which the chip reads as 255), culling off, depth
    compare always, depth write off. Section 1c. */
void sh4der_pvrx_clear_hdr(pvr_poly_hdr_t *hdr, pvr_list_t list);

/** \brief Clear the rectangle x0, y0 .. x1, y1 (pixels of the open scene's target) to `argb`: the header, then one
    quad at SH4DER_PVRX_CLEAR_Z, through the store queues in a run of its own (ksma_sqsend.h).
    Call it outside a store-queue run, first in its list. The header must come from
    sh4der_pvrx_clear_hdr. A debug build (no NDEBUG) refuses it, sending nothing, when the header
    writes depth or was never compiled, and counts the refusal; with SH4DER_PVRX_STRICT 1 a refusal
    also stops the program with a message. A build with NDEBUG does not check the header and sends
    the quad whatever it is, so a header that writes depth is drawn there. 1 sent; 0 refused. */
int sh4der_pvrx_clear(const pvr_poly_hdr_t *hdr, float x0, float y0, float x1, float y1, uint32_t argb);

/** \brief The clear guard's check of a shape drawn over a clear: 1 when depth z (1/w) is at SH4DER_PVRX_OVER_Z or
    nearer; else 0, counted, and with SH4DER_PVRX_STRICT 1 the program stops with a message naming `who` (the calling
    function). Call it through SH4DER_PVRX_OVER, which checks nothing in a build with NDEBUG. */
int sh4der_pvrx_over(float z, const char *who);

#ifndef NDEBUG
#define SH4DER_PVRX_OVER(z, who) ((void)sh4der_pvrx_over((z), (who)))
#else
#define SH4DER_PVRX_OVER(z, who) ((void)0)
#endif

/** \brief Start a PVR-DMA copy of `bytes` from video memory at `vram` to `dst`.
    dst: 32-byte aligned RAM, bytes a multiple of 32 (sh4der_pvrx_dma_ok). 0 started,
    -1 refused, also while a copy runs either way (one channel). Do not read dst until the
    copy ended. The PVR must not be rendering into
    that video memory: wait for the render first. */
int sh4der_pvrx_vram_download_start(void *dst, pvr_ptr_t vram, uint32_t bytes, int area);

/** \brief 1 while the copy runs (the busy bit). Reading it often slows the copy. */
int sh4der_pvrx_vram_download_busy(void);

/** \brief Tell a copy that still runs to stop (the hardware may not halt it at once), switch
    PVR-DMA off, clear its interrupt bit. */
void sh4der_pvrx_vram_download_end(void);

/** \brief The whole copy: start, wait for the end (end_mode: SH4DER_PVRX_END_POLL or
    _END_IRQ), end. 0 copied, -1 refused (also while a copy runs either way) or timed out
    (the copy is told to stop but may run on: do not reuse dst at once). */
int sh4der_pvrx_vram_download(void *dst, pvr_ptr_t vram, uint32_t bytes, int area, int end_mode, uint32_t timeout_us);

/** \brief Start a PVR-DMA copy of `bytes` from RAM at `src` to video memory at `vram`: the
    download's channel runs the other way. src: 32-byte aligned RAM, bytes a multiple of 32
    (sh4der_pvrx_dma_ok). The data cache over src is written back first. 0 started, -1
    refused, also while a copy runs either way (one channel). Do not change src, and do not
    draw from that video memory, until the copy ended. The PVR must not be reading that
    video memory while it is written. */
int sh4der_pvrx_vram_upload_start(pvr_ptr_t vram, const void *src, uint32_t bytes, int area);

/** \brief 1 while a copy runs, upload or download (the channel's busy bit). Reading it
    often slows the copy. */
int sh4der_pvrx_vram_upload_busy(void);

/** \brief Tell a copy that still runs to stop (the hardware may not halt it at once), switch
    PVR-DMA off, clear its interrupt bit. */
void sh4der_pvrx_vram_upload_end(void);

/** \brief The whole upload, for a load: start, wait for the end by its interrupt, end.
    0 copied, -1 refused or timed out (the copy is told to stop but may run on: do not
    reuse src or that video memory at once). */
int sh4der_pvrx_vram_upload(pvr_ptr_t vram, const void *src, uint32_t bytes, int area,
                            uint32_t timeout_us);

/** \brief Rewrite a texture in video memory from RAM, by PVR-DMA, for a texture that is drawn
    every frame. It first waits for the render of the last finished scene, because that scene
    may still draw the texture, then runs sh4der_pvrx_vram_upload through the 64-bit area and
    returns when the copy has ended. The copy is blocking, so no vertex is sent while it runs.
    Call it between scenes, before the next scene begins: its wait is for the last scene's
    render, so it must not run inside an open scene. 0 copied; -1 refused: the
    wait failed, src is not 32-byte aligned or not a whole number of 32-byte units, or the
    transfer queue (sh4der_dmaq.h) holds the channel. Nothing is copied on -1. */
int sh4der_pvrx_txr_upload(pvr_ptr_t dst, const void *src, uint32_t bytes);

/** \brief The texture copies made by sh4der_pvrx_txr_upload since the program started: how many ended, and how many were
    refused. Both count from zero at start-up and wrap. */
void sh4der_pvrx_txr_counts(uint32_t *copied, uint32_t *refused);

/** \brief Fill a texture with zero bytes, for a texture's first picture: call it once after
    pvr_mem_malloc, before the texture is drawn. The fill goes through the store queues, so it
    runs with the transfer queue (sh4der_dmaq.h) on, where sh4der_pvrx_txr_upload is refused; do
    not call it in a frame. 0 filled; -1 for a NULL texture, a texture not on a 32-byte
    boundary, a size that is not a whole number of 32-byte units, or a PVR DMA transfer in
    progress (a store-queue fill must not run beside one). The check is made at the call only.
    With the transfer queue on, call sh4der_dmaq_wait first. It returns 0 when no job is pending
    or running, so no piece can start during the fill. A transfer queue on channel 3 of the
    SH-4's DMA controller is not seen by the check: fill before it starts copying. */
int sh4der_pvrx_txr_clear(pvr_ptr_t dst, uint32_t bytes);

/** \brief 1: the DMA queue (sh4der_dmaq.h) owns the channel and its end interrupt, and the
    blocking copies (sh4der_pvrx_vram_download, sh4der_pvrx_vram_upload) refuse with -1;
    0 gives the channel back. The queue calls it; a program does not. */
void sh4der_pvrx_dma_claim(int on);

/** \brief Count the TA's six error events (0x0200 to 0x0205), KallistiOS's handler for
    each kept and called after the count; on = 0 puts KallistiOS's back. OPT-IN: nothing
    calls this for you. Call it after pvr_init, and again after any later pvr_init. */
void sh4der_pvrx_ta_errors_hook(int on);

/** \brief The counts now. Take one at a frame's start and one at its end, then
    sh4der_pvrx_ta_since and sh4der_pvrx_ta_overflow. OPB events raised by KallistiOS's buffer
    switch are not in them (sh4der_pvrx_ta_opb_switches). */
void sh4der_pvrx_ta_errors(sh4der_pvrx_ta_t *out);

/** \brief The OPB events left out of the counts because KallistiOS's buffer switch raised them
    (sh4der_pvrx_ta_opb_at_switch), since the program started; it wraps. Nothing was lost in
    them. Limit: a real overflow in a frame's last list whose event waits in the same interrupt
    as that list's done event is read after the switch, and is counted here too. */
unsigned long sh4der_pvrx_ta_opb_switches(void);

/** \brief The PVR core's REVISION (0x005F8004) and the system bus's SB_REVISION
    (0x005F689C). Two reads, nothing written; the PVR need not be started. */
void sh4der_pvrx_revision(uint32_t *revision, uint32_t *sb_revision);

/** \brief Change the user clip inside an open list: the dummy triangle through `dummy`
    (a compiled header of that list: untextured, any clip mode), then the clip in tiles,
    both ends counted. Send your own batched vertices first, and hand the store-queue address
    back (ksma_sqsend_end) before the call. 1 sent, 0 refused (the header was never compiled,
    the rectangle is wrong for the screen, or vertex DMA is on): nothing was sent. */
int sh4der_pvrx_clip_set(const pvr_poly_hdr_t *dummy, unsigned tx0, unsigned ty0, unsigned tx1, unsigned ty1);

#endif /* _arch_dreamcast */

/* ---- not in v1: design only -----------------------------------------------------------

   A. A render target pass through a tile list cut to the target.
      What KallistiOS does: pvr_scene_begin_rtt renders through the screen's whole tile
      list, so a target pass costs the same PVR time whatever its size.
      Measured by rewriting KallistiOS's tile tables in video memory for a pass and putting
      them back (the figures are on the wiki page). Open: the cut in the library's passes, and why the floor.
      Why it is not here: it needs KallistiOS's tile tables rewritten every pass, with a
      word-for-word restore; a layer cannot own those tables safely. It is a candidate for a
      KallistiOS patch, and a spike of its own. The call it would be:
        int sh4der_pvrx_rtt_begin(pvr_ptr_t target, unsigned w, unsigned h, unsigned pitch);   // cut list in
        int sh4der_pvrx_rtt_finish(void);                                                      // whole list back
      with the fallback pvr_scene_begin_rtt when the tables are not where the layer expects.
      The spike: include/sh4der_tilecut.h (sh4der_tilecut_find, sh4der_tilecut_begin, sh4der_tilecut_end; the
      table logic host tested by test/tilecut_test.c), scope and risks in
      wiki/effects/tilecut.md. It refuses a table
      that does not read as KallistiOS 568c3404 lays it out, and its end returns the words
      it could not put back (not 0: shut the PVR down and start it again).
      The caller's condition: no rewrite while a render that reads the table is running. A
      program that waits for render-done after every pass holds it; one that overlaps scenes
      does not, and that case needs a change inside KallistiOS.

   B. The 480-row limit. A KallistiOS render target does not render past row 479:
      keep a target at most 480 rows. And render 2 rows taller than the map you need: the
      last 32 bytes of a render arrive one render late. Rules for the caller; a
      later sh4der_pvrx_rtt_begin would refuse the first and add the rows of the second.
*/

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_PVRX_H */
