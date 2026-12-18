/*
   SH4DER-PVR: the tile accelerator feeder

   sh4der_apexfeed.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE). Nothing of KallistiOS is
   copied or changed.
*/

/** \file    sh4der_apexfeed.h
    \brief   Sends vertex records that are already built in RAM to the tile accelerator by
             DMA channel 2, in burst mode, while the CPU does other work.

    The tile accelerator (TA) is the part of the graphics chip that takes polygon headers and
    vertices, 32 bytes each, and sorts them into screen tiles. A game usually writes them to
    the TA through the store queues, which keeps the CPU busy for the whole send. This feeder
    instead has DMA channel 2 read the records from RAM and push them through the TA window
    (the graphics chip's TA DMA). The CPU only starts the send and later asks whether it has
    finished; in between it is free.

    Use it for geometry that is built once and sent many times: static level geometry, or the
    same records sent once per screen band. For vertices made fresh each frame it gains
    nothing: writing them to RAM costs the CPU as much as writing them to the TA directly.

    How to use it:
      1. Start the PVR with `.dma_enabled = 0` in its init parameters, then call
         sh4der_apexfeed_init(). From then on the feeder owns DMA channel 2. Do not call
         KallistiOS's pvr_dma_* functions or dma_transfer on channel 2 while it is on.
      2. Build each polygon header with sh4der_apexfeed_header() and copy it into the records
         with sh4der_apexfeed_put_header(). Write the vertices after it.
      3. Call sh4der_apexfeed_wback() once on the finished buffer. It writes the buffer from
         the CPU's cache to RAM so the DMA reads the right bytes. A buffer that does not change
         needs no write-back the next frame.
      4. Each frame, after pvr_list_begin(): sh4der_apexfeed_send(), then do other work and
         call sh4der_apexfeed_poll() now and then, or block with sh4der_apexfeed_wait().
         A list must not be finished (pvr_list_finish) while a send runs.
      5. At exit: sh4der_apexfeed_shutdown(), then sh4der_pvrx_wait_hook(0) and pvr_shutdown().

    Rules the feeder enforces (a refused call returns a negative SH4DER_APEXFEED_ERR_ code and
    changes nothing):
    - Records are 32-byte aligned and a whole number of 32-byte records long.
    - One send at a time.
    - No send while a store-queue run is open (sh4der_apexfeed_sq_begin until
      sh4der_apexfeed_sq_end), and no store-queue run while a send runs. The TA has one input,
      and records from the two would interleave into a broken list. Wrap every store-queue send
      to the TA made while the feeder is on in these two calls. Store-queue and DMA parts of
      the same list are fine one after the other.
    - No send while paused for a disc read, or while the GD-ROM's DMA is running.

    Disc reads. The GD-ROM drive moves its data by G1 DMA, which runs on DMA channel 0 of the
    same controller. An address error on any channel stops all four channels, a disc read
    included, so the feeder is never run beside a disc read. A game queues the two like this:
    - A loader thread calls sh4der_apexfeed_pause() before each disc read (or file read from
      /cd) and sh4der_apexfeed_resume() after it. The pause waits for a send that is running
      to end, then refuses new sends until the last resume. Pauses nest.
    - The render loop checks what sh4der_apexfeed_send() returns. On SH4DER_APEXFEED_ERR_PAUSED
      or SH4DER_APEXFEED_ERR_GDROM it sends the same records through the store queues instead
      (inside sh4der_apexfeed_sq_begin and _end, with shz_sq_memcpy32), so the frame still
      draws while the disc is read.
    - A game that also uses the PVR DMA transfer queue (sh4der_dmaq.h) pauses both.
    The feeder also reads the G1 DMA's status register before each send and refuses while a
    disc transfer is in flight, in case a read was not wrapped.

    Building records:
    - KallistiOS's pvr_poly_compile() leaves the strip length at one triangle. The TA then
      stores every triangle on its own, about 84 bytes a vertex instead of 34, and long lists
      overflow the vertex buffer. sh4der_apexfeed_header() sets six triangles a strip.
    - A header written through KallistiOS's struct and bitfields and then read as 32-bit words
      can be read stale under GCC's strict aliasing. The feeder reads it through
      sh4der_apexfeed_word_t, which may alias any type.
    - Any struct of 64-bit fields given to shz_memset8 needs 8-byte alignment; the SH-4's ABI
      aligns a uint64_t only to 4. SH4DER_APEXFEED_ALIGN8 marks one.

    Waiting without slowing the DMA. Reading a DMA register and the timer back to back in a
    tight loop slows the DMA controller, because both sit on the CPU's peripheral bus.
    sh4der_apexfeed_wait() spins on CPU registers for about 2.5 us between polls and reads the
    clock only once every SH4DER_APEXFEED_POLLS_PER_CLOCK polls.

    Sends, polls and store-queue runs belong to one thread, the one that builds the frame.
    Pause and resume may come from another thread, such as a loader: every change to the
    feeder's state is made with interrupts off.

    Test: demo/apexfeed/feedtest.c sends a 32,768-vertex list through the feeder, checks
    every refusal, and compares the TA's output with a store-queue send of the same records.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_APEXFEED_H
#define SH4DER_APEXFEED_H

#include <stddef.h>
#include <stdint.h>

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/** \name Settings */
/** @{ */
#define SH4DER_APEXFEED_RECORD          32u     /**< \brief Bytes in one TA record */
#define SH4DER_APEXFEED_RECORD_WORDS    8u      /**< \brief 32-bit words in one TA record */
#define SH4DER_APEXFEED_POLLS_PER_CLOCK 16u     /**< \brief Polls between clock reads in wait */
#define SH4DER_APEXFEED_SPIN            256u    /**< \brief Register-only loops between polls */
#define SH4DER_APEXFEED_TIMEOUT_US      200000u /**< \brief Shutdown's wait for a running send */
/** @} */

/** \name Return codes */
/** @{ */
#define SH4DER_APEXFEED_OK              0   /**< \brief Done, or nothing running */
#define SH4DER_APEXFEED_BUSY            1   /**< \brief poll: the send is still running */
#define SH4DER_APEXFEED_ERR_OFF         -1  /**< \brief Not initialised */
#define SH4DER_APEXFEED_ERR_RUNNING     -2  /**< \brief A send is already running */
#define SH4DER_APEXFEED_ERR_SQ_OPEN     -3  /**< \brief A store-queue run is open */
#define SH4DER_APEXFEED_ERR_PAUSED      -4  /**< \brief Paused for a disc read */
#define SH4DER_APEXFEED_ERR_ALIGN       -5  /**< \brief Not 32-byte aligned, or empty */
#define SH4DER_APEXFEED_ERR_GDROM       -6  /**< \brief The GD-ROM's DMA is running */
#define SH4DER_APEXFEED_ERR_FAILED      -7  /**< \brief The send stopped or timed out */
#define SH4DER_APEXFEED_ERR_CHANNEL     -8  /**< \brief Channel 2 busy or the DMA unit off */
/** @} */

/** \brief Marks a struct of 64-bit counters for shz_memset8. */
#define SH4DER_APEXFEED_ALIGN8 __attribute__((aligned(8)))

/** \brief A 32-bit word that may alias any type, to read a header built through bitfields. */
typedef uint32_t __attribute__((may_alias)) sh4der_apexfeed_word_t;

/** \brief Counts since init. */
typedef struct {
    uint64_t bytes;         /**< \brief Bytes sent by sends that ended well */
    uint32_t sends;         /**< \brief Sends that ended well */
    uint32_t failed;        /**< \brief Sends that stopped or timed out */
    uint32_t refused;       /**< \brief Sends and store-queue runs refused */
    uint32_t pad;           /**< \brief Keeps the size a multiple of 8 */
} SH4DER_APEXFEED_ALIGN8 sh4der_apexfeed_stats_t;

/** \brief 1 when the address and length can be sent: both whole 32-byte records, not empty. */
static inline int sh4der_apexfeed_fits(const void *src, size_t bytes) {
    const uintptr_t mask = SH4DER_APEXFEED_RECORD - 1u;

    return bytes != 0u && ((uintptr_t)src & mask) == 0u && (bytes & mask) == 0u;
}

#ifdef _arch_dreamcast

/** \brief Take DMA channel 2. Saves its registers and end interrupt handler for shutdown.
    Returns OK, or ERR_CHANNEL when channel 2 or the TA DMA is busy or the DMA unit is off or
    stopped. Call after pvr_init (with .dma_enabled = 0). */
int sh4der_apexfeed_init(void);

/** \brief Give channel 2 back. Waits up to SH4DER_APEXFEED_TIMEOUT_US for a running send and
    stops it after that. Returns OK, or ERR_FAILED when a send had to be stopped. */
int sh4der_apexfeed_shutdown(void);

/** \brief Compile a polygon header with six triangles a strip. */
void sh4der_apexfeed_header(pvr_poly_hdr_t *out, const pvr_poly_cxt_t *cxt);

/** \brief Copy a header into one 32-byte record, reading it as aliasing words. */
void sh4der_apexfeed_put_header(uint32_t dst[SH4DER_APEXFEED_RECORD_WORDS],
                                const pvr_poly_hdr_t *hdr);

/** \brief Write a built buffer from the cache to RAM: one OCBWB a 32-byte line, then one
    uncached read that returns only once the writes are in RAM. Call once after building, not
    every frame. Returns OK or ERR_ALIGN. */
int sh4der_apexfeed_wback(const void *buf, size_t bytes);

/** \brief Start sending `bytes` of records at `src` to the TA. Returns at once with OK, or a
    refusal. The list they belong to must be open (pvr_list_begin) and stay open until the send
    has ended. */
int sh4der_apexfeed_send(const void *src, size_t bytes);

/** \brief Whether the running send has ended. Reads two registers, no clock. Returns OK when
    it has ended well or nothing runs, BUSY while it runs, ERR_FAILED when it stopped with an
    address error. */
int sh4der_apexfeed_poll(void);

/** \brief Wait for the running send, spinning on CPU registers between polls. Stops the send
    and returns ERR_FAILED after `timeout_us`; otherwise as poll, never BUSY. */
int sh4der_apexfeed_wait(uint32_t timeout_us);

/** \brief Open a store-queue run to the TA. Returns OK, or ERR_RUNNING while a send runs. */
int sh4der_apexfeed_sq_begin(void);

/** \brief Close the store-queue run. Call after sq_wait() so its last record has left. */
void sh4der_apexfeed_sq_end(void);

/** \brief Pause for a disc read: waits up to `timeout_us` for a running send to end, then
    refuses sends until the matching resume. Returns OK, or ERR_FAILED when the send had to
    be stopped. Every pause needs its own resume. */
int sh4der_apexfeed_pause(uint32_t timeout_us);

/** \brief Undo one pause. */
void sh4der_apexfeed_resume(void);

/** \brief Copy the counts into `out`. */
void sh4der_apexfeed_stats(sh4der_apexfeed_stats_t *out);

#endif /* _arch_dreamcast */

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_APEXFEED_H */
