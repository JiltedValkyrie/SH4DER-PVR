/* SH4DER-PVR

   test/dmaq_test.c
   Copyright (c) 2026 Jilted Valkyrie

   Host check of the PVR DMA queue's inline part (include/sh4der_dmaq.h): the job check,
   the ring's full and empty, tickets across a wrap, and a long run against a made-up
   channel that copies the bytes of each piece. The run opens and shuts the gate at random,
   lets pieces run on across a gate change, and checks that no piece starts while the gate is
   shut or beside a running one, that jobs finish in the order pushed, and that every swap (a
   download, then an upload into the same place) leaves the right bytes on both sides. A short
   check walks a job that is not a whole number of pieces through a piece that ends with the
   gate shut, a refused start and its callback, then halts the queue on an overdue piece.
   Another walks the pauses for a GD-ROM read through scenes and resumes, and another stops
   the queue on an address error, and another walks the byte budget per gap between scenes.
   The Dreamcast side (channel 3's registers and its end
   interrupt) is not run here.
*/

#include <stdio.h>
#include <string.h>
#include "../include/sh4der_dmaq.h"

#define VRAM_SIZE   (1u << 20)
#define BANKS       4u
#define BANK_BYTES  (96u * 1024u)
#define RUNS        80000u

static uint8_t vram[VRAM_SIZE] __attribute__((aligned(32)));
static uint8_t src[BANKS][BANK_BYTES] __attribute__((aligned(32)));
static uint8_t back[BANKS][BANK_BYTES] __attribute__((aligned(32)));
static uint32_t rng = 12345u;

static uint32_t next_rand(void) {
    rng = rng * 1664525u + 1013904223u;
    return rng >> 8;
}

static int fail(const char *msg) {
    fprintf(stderr, "FAIL %s\n", msg);
    return 1;
}

static sh4der_dmaq_job_t job_of(uint32_t dir, uint32_t vram_at, void *ram, uint32_t bytes) {
    sh4der_dmaq_job_t j;

    memset(&j, 0, sizeof j);
    j.dir = dir;
    j.vram = 0xa5000000u + vram_at;
    j.ram = ram;
    j.bytes = bytes;
    return j;
}

static int job_checks(void) {
    sh4der_dmaq_job_t j = job_of(SH4DER_DMAQ_UP, 0x100u, src[0], 64u);

    if (!sh4der_dmaq_job_ok(&j)) return fail("a good job refused");
    j.bytes = 48u;
    if (sh4der_dmaq_job_ok(&j)) return fail("a length off 32 bytes taken");
    j.bytes = 64u;
    j.vram += 8u;
    if (sh4der_dmaq_job_ok(&j)) return fail("video memory off 32 bytes taken");
    j.vram -= 8u;
    j.ram = src[0] + 4;
    if (sh4der_dmaq_job_ok(&j)) return fail("RAM off 32 bytes taken");
    j.ram = src[0];
    j.dir = 7u;
    if (sh4der_dmaq_job_ok(&j)) return fail("an unknown direction taken");
    j = job_of(SH4DER_DMAQ_UP, SH4DER_DMAQ_VRAM_BYTES - 32u, src[0], 64u);
    if (sh4der_dmaq_job_ok(&j)) return fail("a copy past the end of video memory taken");
    return 0;
}

static int ring_checks(void) {
    static sh4der_dmaq_t q;
    sh4der_dmaq_job_t j = job_of(SH4DER_DMAQ_UP, 0u, src[0], 32u);
    sh4der_dmaq_piece_t p;
    unsigned i;
    int t;

    sh4der_dmaq_reset(&q);
    q.pushed = q.finished = 0xfffffff8u;           /* tickets cross the wrap */
    for (i = 0u; i < SH4DER_DMAQ_SLOTS; i++)
        if (sh4der_dmaq_push_job(&q, &j) < 0) return fail("push refused before the ring is full");
    if (sh4der_dmaq_push_job(&q, &j) != SH4DER_DMAQ_FULL) return fail("a full ring took a job");
    t = (int)((q.finished) & SH4DER_DMAQ_TICKET_MASK);
    if (sh4der_dmaq_ticket_done(&q, t)) return fail("a waiting job reads done");
    sh4der_dmaq_gate(&q, 0);
    if (sh4der_dmaq_next(&q, 0u, &p)) return fail("a piece started with the gate shut");
    sh4der_dmaq_gate(&q, 1);
    while (sh4der_dmaq_next(&q, 0u, &p))
        sh4der_dmaq_ended(&q, 1u);
    if (sh4der_dmaq_count(&q) != 0u) return fail("the ring did not empty");
    if (!sh4der_dmaq_ticket_done(&q, t)) return fail("a finished job reads not done");
    return 0;
}

/* Fill one bank of video memory and one RAM picture with different bytes. */
static void fill(uint8_t *p, uint32_t n, uint32_t seed) {
    uint32_t i;

    for (i = 0u; i < n; i++)
        p[i] = (uint8_t)((seed * 2654435761u + i * 40503u) >> 13);
}

static void channel_copy(const sh4der_dmaq_piece_t *p) {
    uint8_t *v = vram + (p->vram - 0xa5000000u);

    if (p->dir == SH4DER_DMAQ_UP)
        memcpy(v, p->ram, p->bytes);
    else
        memcpy(p->ram, v, p->bytes);
}

static int swap_run(void) {
    static sh4der_dmaq_t q;
    static volatile int32_t done[BANKS][2];
    uint32_t seed[BANKS];
    int busy[BANKS];
    uint64_t clock = 0u;
    unsigned i;
    unsigned b;
    unsigned swaps = 0u;
    sh4der_dmaq_piece_t p;
    sh4der_dmaq_piece_t p2;
    int running = 0;
    unsigned ran_on = 0u;

    sh4der_dmaq_reset(&q);
    for (b = 0u; b < BANKS; b++) {
        seed[b] = b + 1u;
        fill(vram + b * BANK_BYTES, BANK_BYTES, seed[b]);
        busy[b] = 0;
    }
    for (i = 0u; i < RUNS; i++) {
        const uint32_t r = next_rand();

        clock += 10u;
        for (b = 0u; b < BANKS; b++) {
            sh4der_dmaq_job_t dn;
            sh4der_dmaq_job_t up;
            const uint32_t n = BANK_BYTES;

            if (busy[b] && done[b][0] && done[b][1]) {
                if (done[b][0] != 1 || done[b][1] != 1) return fail("a swap's job failed");
                fill(src[b], BANK_BYTES, seed[b]);     /* what the download must have brought */
                if (memcmp(back[b], src[b], BANK_BYTES) != 0)
                    return fail("a download's bytes are wrong");
                seed[b] += BANKS;
                fill(src[b], BANK_BYTES, seed[b]);     /* what the upload must have left */
                if (memcmp(vram + b * BANK_BYTES, src[b], BANK_BYTES) != 0)
                    return fail("an upload's bytes are wrong");
                busy[b] = 0;
                swaps++;
            }
            if (busy[b] || sh4der_dmaq_count(&q) + 2u > SH4DER_DMAQ_SLOTS || (r >> b) % 3u)
                continue;
            dn = job_of(SH4DER_DMAQ_DOWN, b * BANK_BYTES, back[b], n);
            dn.done = &done[b][0];
            fill(src[b], BANK_BYTES, seed[b] + BANKS);
            up = job_of(SH4DER_DMAQ_UP, b * BANK_BYTES, src[b], n);
            up.done = &done[b][1];
            if (sh4der_dmaq_push_job(&q, &dn) < 0 || sh4der_dmaq_push_job(&q, &up) < 0)
                return fail("a swap's push refused with room");
            busy[b] = 1;
        }
        sh4der_dmaq_gate(&q, (r & 7u) != 0u);
        if (!running && sh4der_dmaq_next(&q, clock, &p)) {
            if (!q.gate) return fail("a piece started with the gate shut");
            running = 1;
        }
        if (running && sh4der_dmaq_next(&q, clock, &p2))
            return fail("a second piece started beside the running one");
        if (running && (r & 0x30u) == 0x30u) {
            ran_on++;                                   /* a slow piece: it runs on */
        } else if (running) {
            channel_copy(&p);
            running = 0;
            sh4der_dmaq_ended(&q, clock + 5u);
        }
    }
    if (q.failed != 0u) return fail("jobs failed with no halt");
    if (swaps < 1000u) return fail("too few swaps finished");
    printf("dmaq: %u swaps, %u pieces, %u ran on\n", swaps, q.pieces, ran_on);
    return 0;
}

static int cb_calls;
static int cb_sum;

static void count_cb(void *arg, int status) {
    (void)arg;
    cb_calls++;
    cb_sum += status;
}

/* A job of two pieces (the second is short): the first ends; the gate shuts while the second
   runs, and it ends with the gate shut. The next job is refused once, then runs until it is
   overdue, and the queue halts: the jobs left fail and nothing more starts or is pushed. */
static int piece_checks(void) {
    static sh4der_dmaq_t q;
    volatile int32_t d[3] = { 5, 5, 5 };
    sh4der_dmaq_job_t j = job_of(SH4DER_DMAQ_UP, 0u, src[0], SH4DER_DMAQ_CHUNK + 64u);
    sh4der_dmaq_piece_t p;
    unsigned i;

    sh4der_dmaq_reset(&q);
    cb_calls = cb_sum = 0;
    j.cb = count_cb;
    for (i = 0u; i < 3u; i++) {
        j.done = &d[i];
        sh4der_dmaq_push_job(&q, &j);
    }
    if (d[0] != 0 || d[1] != 0 || d[2] != 0)
        return fail("push did not clear the done flags");
    if (!sh4der_dmaq_next(&q, 0u, &p) || p.bytes != SH4DER_DMAQ_CHUNK)
        return fail("the first piece is not one chunk");
    if (sh4der_dmaq_ended(&q, 5u) || q.offset != SH4DER_DMAQ_CHUNK)
        return fail("the first piece did not move the job on");
    if (!sh4der_dmaq_next(&q, 10u, &p) || p.bytes != 64u
        || p.vram != j.vram + SH4DER_DMAQ_CHUNK)
        return fail("the second piece is not the rest");
    sh4der_dmaq_gate(&q, 0);
    if (sh4der_dmaq_next(&q, 20u, &p))
        return fail("a piece started with the gate shut");
    if (!sh4der_dmaq_ended(&q, 30u) || d[0] != 1 || cb_calls != 1 || cb_sum != 1)
        return fail("a piece that ended with the gate shut did not finish its job");
    if (sh4der_dmaq_next(&q, 35u, &p))
        return fail("the next job started with the gate shut");
    sh4der_dmaq_gate(&q, 1);
    if (!sh4der_dmaq_next(&q, 40u, &p))
        return fail("the next job did not start with the gate open");
    sh4der_dmaq_refused(&q);
    if (q.piece != 0u || q.refused != 1u || !sh4der_dmaq_next(&q, 50u, &p))
        return fail("a refused start was not tried again");
    if (sh4der_dmaq_stalled(&q, 50u + SH4DER_DMAQ_STALL_US))
        return fail("overdue too early");
    if (!sh4der_dmaq_stalled(&q, 51u + SH4DER_DMAQ_STALL_US))
        return fail("an overdue piece not seen");
    sh4der_dmaq_halt(&q);
    if (d[1] != -1 || d[2] != -1 || cb_calls != 3 || cb_sum != -1 || q.failed != 2u)
        return fail("a halt did not fail the jobs left");
    if (sh4der_dmaq_count(&q) != 0u || q.piece != 0u || q.overdue != 1u)
        return fail("a halt left the queue busy");
    if (sh4der_dmaq_push_job(&q, &j) != SH4DER_DMAQ_OFF || sh4der_dmaq_next(&q, 60u, &p))
        return fail("a halted queue took a job or started a piece");
    sh4der_dmaq_reset(&q);
    if (sh4der_dmaq_push_job(&q, &j) < 0)
        return fail("a reset did not turn a halted queue on again");
    return 0;
}

/* Pauses for a GD-ROM read: they nest, a scene's hand-off does not open a paused gate, a
   resume inside a scene leaves it shut until the hand-off, pushes are taken and wait, and a
   resume with no pause is refused. */
static int pause_checks(void) {
    static sh4der_dmaq_t q;
    sh4der_dmaq_job_t j = job_of(SH4DER_DMAQ_UP, 0u, src[0], 64u);
    sh4der_dmaq_piece_t p;

    sh4der_dmaq_reset(&q);
    if (sh4der_dmaq_resume_count(&q) != SH4DER_DMAQ_MISUSE || !q.gate)
        return fail("a resume with no pause was taken");
    sh4der_dmaq_pause_count(&q);
    sh4der_dmaq_pause_count(&q);
    if (q.gate || q.pauses != 2u)
        return fail("two pauses did not shut the gate");
    if (sh4der_dmaq_push_job(&q, &j) < 0)
        return fail("a push while paused was refused");
    if (sh4der_dmaq_next(&q, 0u, &p))
        return fail("a piece started while paused");
    sh4der_dmaq_gate(&q, 0);
    sh4der_dmaq_gate(&q, 1);
    if (q.gate || sh4der_dmaq_next(&q, 1u, &p))
        return fail("a scene's hand-off opened a paused gate");
    if (sh4der_dmaq_resume_count(&q) != 0 || q.gate)
        return fail("the first of two resumes opened the gate");
    sh4der_dmaq_gate(&q, 0);
    if (sh4der_dmaq_resume_count(&q) != 0 || q.gate || q.pauses != 0u)
        return fail("a resume inside a scene opened the gate");
    if (sh4der_dmaq_next(&q, 2u, &p))
        return fail("a piece started inside a scene after the resume");
    sh4der_dmaq_gate(&q, 1);
    if (!q.gate || !sh4der_dmaq_next(&q, 3u, &p))
        return fail("the hand-off after the last resume did not start the waiting job");
    if (!sh4der_dmaq_ended(&q, 4u) || sh4der_dmaq_count(&q) != 0u)
        return fail("the job did not finish after the pause");
    sh4der_dmaq_pause_count(&q);
    if (sh4der_dmaq_resume_count(&q) != 1 || !q.gate)
        return fail("a resume between scenes did not open the gate");
    sh4der_dmaq_pause_count(&q);
    sh4der_dmaq_reset(&q);
    if (q.pauses != 0u || !q.gate)
        return fail("a reset kept a pause");
    return 0;
}

/* A piece stopped by an address error: the queue halts, its jobs fail, and nothing more
   starts or is pushed until a reset. */
static int addr_error_checks(void) {
    static sh4der_dmaq_t q;
    volatile int32_t d[2] = { 5, 5 };
    sh4der_dmaq_job_t j = job_of(SH4DER_DMAQ_DOWN, 0u, back[0], 64u);
    sh4der_dmaq_piece_t p;

    sh4der_dmaq_reset(&q);
    j.done = &d[0];
    if (sh4der_dmaq_push_job(&q, &j) < 0)
        return fail("the first job was refused");
    j.done = &d[1];
    if (sh4der_dmaq_push_job(&q, &j) < 0)
        return fail("the second job was refused");
    if (!sh4der_dmaq_next(&q, 0u, &p))
        return fail("the first piece did not start");
    sh4der_dmaq_addr_error(&q);
    if (d[0] != -1 || d[1] != -1 || q.failed != 2u || q.addr_errors != 1u || q.overdue != 0u)
        return fail("an address error did not fail the jobs, or was counted as overdue");
    if (q.piece != 0u || !q.halted || sh4der_dmaq_next(&q, 1u, &p))
        return fail("a piece ran on after an address error");
    if (sh4der_dmaq_push_job(&q, &j) != SH4DER_DMAQ_OFF)
        return fail("a queue stopped by an address error took a job");
    sh4der_dmaq_reset(&q);
    if (q.addr_errors != 0u || sh4der_dmaq_push_job(&q, &j) < 0)
        return fail("a reset did not turn the queue on again");
    return 0;
}

/* Starts one piece and ends it at once. The piece's bytes, or 0 when none started. */
static uint32_t one_piece(sh4der_dmaq_t *q) {
    sh4der_dmaq_piece_t p;

    if (!sh4der_dmaq_next(q, 0u, &p))
        return 0u;
    (void)sh4der_dmaq_ended(q, 1u);
    return p.bytes;
}

/* The budget per gap: none before the first hand-off, the last piece cut to fit, nothing
   more once spent, a new budget at each hand-off, and none after a lift. */
static int budget_checks(void) {
    static sh4der_dmaq_t q;
    const uint32_t budget = 2u * SH4DER_DMAQ_CHUNK + 3584u;
    const sh4der_dmaq_job_t j = job_of(SH4DER_DMAQ_UP, 0u, src[0], BANK_BYTES);

    sh4der_dmaq_reset(&q);
    q.gap_budget = budget + 7u;   /* a caller's odd value, rounded down as the call does */
    q.gap_budget &= ~(SH4DER_DMAQ_UNIT - 1u);
    if (q.gap_budget != budget || sh4der_dmaq_push_job(&q, &j) < 0)
        return fail("the budget's setup failed");
    if (one_piece(&q) != SH4DER_DMAQ_CHUNK)
        return fail("the budget held before the first hand-off");
    sh4der_dmaq_gap_begin(&q);
    if (one_piece(&q) != SH4DER_DMAQ_CHUNK || one_piece(&q) != SH4DER_DMAQ_CHUNK)
        return fail("a gap's first pieces were cut");
    if (one_piece(&q) != 3584u || q.gaps_full != 1u)
        return fail("the last piece was not cut to the budget, or the full gap not counted");
    if (one_piece(&q) != 0u)
        return fail("a piece started after the budget was spent");
    sh4der_dmaq_gap_begin(&q);
    if (one_piece(&q) != SH4DER_DMAQ_CHUNK)
        return fail("a new gap did not get a new budget");
    sh4der_dmaq_gap_begin(&q);
    q.gap_bytes = budget;
    sh4der_dmaq_gap_lift(&q);
    if (one_piece(&q) != SH4DER_DMAQ_CHUNK)
        return fail("a lifted budget still held");
    sh4der_dmaq_gap_begin(&q);
    q.gap_budget = 0u;
    q.gap_bytes = budget;
    if (one_piece(&q) != SH4DER_DMAQ_CHUNK)
        return fail("a budget of 0 held");
    return 0;
}

/* What a sleeping pause does at each look: no piece stops the wait, an idle channel settles
   the piece in both sleeping modes, an overdue piece is settled only with the time limit
   (mode 1), and with no limit (mode 2) the pause sleeps on however old the piece is. The
   longest wait counted only grows. */
static int pause_step_checks(void) {
    static sh4der_dmaq_t q;
    sh4der_dmaq_job_t j = job_of(SH4DER_DMAQ_UP, 0u, src[0], 64u);
    sh4der_dmaq_piece_t p;
    const uint64_t edge = 100u + SH4DER_DMAQ_STALL_US;
    int limit;

    sh4der_dmaq_reset(&q);
    for (limit = 0; limit <= 1; limit++) {
        if (sh4der_dmaq_pause_step_(&q, 0u, 0, limit) != SH4DER_DMAQ_STEP_DONE)
            return fail("a pause with no piece did not stop waiting");
    }
    sh4der_dmaq_push_job(&q, &j);
    if (!sh4der_dmaq_next(&q, 100u, &p))
        return fail("the step piece did not start");
    for (limit = 0; limit <= 1; limit++) {
        if (sh4der_dmaq_pause_step_(&q, 100u, 0, limit) != SH4DER_DMAQ_STEP_SLEEP)
            return fail("a pause on a new piece did not sleep");
        if (sh4der_dmaq_pause_step_(&q, edge, 0, limit) != SH4DER_DMAQ_STEP_SLEEP)
            return fail("a pause at the stall limit did not sleep");
        if (sh4der_dmaq_pause_step_(&q, 100u, 1, limit) != SH4DER_DMAQ_STEP_SETTLE)
            return fail("an idle channel did not settle the piece");
    }
    if (sh4der_dmaq_pause_step_(&q, edge + 1u, 0, 1) != SH4DER_DMAQ_STEP_SETTLE)
        return fail("an overdue piece was not settled with the time limit");
    if (sh4der_dmaq_pause_step_(&q, edge * 100u, 0, 0) != SH4DER_DMAQ_STEP_SLEEP)
        return fail("a pause with no time limit stopped sleeping");
    sh4der_dmaq_pause_waited(&q, 300u);
    sh4der_dmaq_pause_waited(&q, 200u);
    if (q.pause_max_us != 300u)
        return fail("the longest pause wait went down");
    if (!sh4der_dmaq_ended(&q, 200u))
        return fail("the step job did not finish");
    if (sh4der_dmaq_pause_step_(&q, 200u, 0, 1) != SH4DER_DMAQ_STEP_DONE)
        return fail("a pause after the piece ended did not stop waiting");
    return 0;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    if (job_checks() || ring_checks() || piece_checks() || pause_checks()
        || pause_step_checks() || addr_error_checks() || budget_checks() || swap_run())
        return 1;
    printf("dmaq_test: ok\n");
    return 0;
}
